/* The kit's platform (kit/kit_port.h) on the STM32F746 board, and the fx libraries' screen (kp_row): time from the RTC,
 * touch from the panel, frames stretched onto it, the heap in SDRAM, the log over RTT.
 *
 * Files (settings, the farm): in internal flash (src/kids/store.c), saved every 10 minutes (kp_autosave) and
 * whenever Settings opens or closes.
 *
 * The clock: the RTC holds UTC; the time zone is device.conf's TIME_ZONE (Device settings), else America/New_York, its
 * rules the kit's (k_zone_offset). Device settings and Apps are the kit's pages (kit/system.c): Apps when the firmware
 * has more than one app (APP=kids), and picking one saves it ("app") and restarts the board into it.
 *
 * Commands over RTT (tools/rtt_send.sh; the log: tools/dump_log.sh or log.sh), read each frame:
 *   now YYYY-MM-DD HH:MM   set the clock (local time, in the time zone)
 *   app NAME               start another of the firmware's apps (the board restarts)
 *   hold                   a press held 2.2 s in the middle of the screen (opens Settings)
 *   tap X Y                a tap at X, Y (800x480)
 *   stats                  the frame timings now */
#include <math.h>
#include <errno.h>
#include <malloc.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include "stm32f7xx_hal.h"
#include "SEGGER_RTT.h"
#include "hw/hw_display.h"
#include "hw/hw_present.h"
#include "hw/hw_rtc.h"
#include "hw/hw_touch.h"
#include "kids_mem.h"
#include "kids_apps.h"
#include "store.h"
#include "kit.h"
#include "kit_port.h"

/* ---- time: the RTC holds UTC; the zone's rules are the kit's */
double kp_mono(void)
{
    uint32_t ms, val;
    do { ms = HAL_GetTick(); val = SysTick->VAL; } while (ms != HAL_GetTick());
    const uint32_t load = SysTick->LOAD + 1;
    return ms / 1000.0 + (double)(load - 1 - val) / load / 1000.0;
}

static char zone[48];
const char *kp_zone(void)
{
    if (!zone[0]) { static kconf c; k_conf_read(&c, "../device.conf"); snprintf(zone, sizeof zone, "%s", k_conf_get(&c, "TIME_ZONE", "America/New_York")); }
    return zone;
}
void kp_set_zone(const char *z)
{
    static kconf c; k_conf_read(&c, "../device.conf"); k_conf_set(&c, "../device.conf", "TIME_ZONE", z);
    snprintf(zone, sizeof zone, "%s", z);
    printf("%s: the time zone is %s\n", kids_app->id, z);
}
int kp_utc_offset(double utc) { int secs; return k_zone_offset(kp_zone(), utc, &secs) ? secs : 0; }
bool kp_zone_offset(const char *z, double utc, int *secs) { return k_zone_offset(z, utc, secs); }

static double rtc_utc0, mono0 = -1;                           /* the RTC's time (Unix seconds) at mono0 */
static void rtc_sync(void)
{
    hw_time_t r; hw_rtc_get(&r);
    rtc_utc0 = (double)k_days_from_civil(r.y, r.mo, r.d) * 86400 + r.h * 3600 + r.mi * 60 + r.s;
    mono0 = kp_mono();
}
double kp_utc(void)
{
    if (mono0 < 0 || kp_mono() - mono0 > 60) rtc_sync();      /* (the RTC read again each minute) */
    return rtc_utc0 + (kp_mono() - mono0);
}
void kp_set_utc(double utc)
{
    int64_t days = (int64_t)(utc / 86400); int secs = (int)(utc - (double)days * 86400);
    /* (civil from days, as k_local; in UTC) */
    int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1;
    unsigned m = mp < 10 ? mp + 3 : mp - 9;
    const hw_time_t r = { (int)(yoe + era * 400) + (m <= 2), (int)m, (int)d, secs / 3600, secs / 60 % 60, secs % 60 };
    hw_rtc_set(&r); rtc_sync();
    printf("%s: the clock set to %04d-%02d-%02d %02d:%02d:%02d UTC\n", kids_app->id, r.y, r.mo, r.d, r.h, r.mi, r.s);
}

/* ---- the frame: what antfx changes, as RGB565, then stretched onto the panel each frame */
void kp_row(int y, int x, const uint32_t *s, int n)
{
    if (y < 0 || y >= SCENE_H || x < 0) return;
    if (x + n > SCENE_W) n = SCENE_W - x;
    if (n <= 0) return;
    uint16_t *d = (uint16_t *)KIDS_OUT + y * SCENE_W + x;
    for (int i = 0; i < n; i++) { uint32_t p = s[i]; d[i] = (uint16_t)((p >> 8 & 0xF800) | (p >> 5 & 0x07E0) | (p >> 3 & 0x001F)); }
    hw_present_span(y, x, x + n - 1);
}

static present_stats_t ps; static uint32_t underruns;
static uint32_t frames, t_log, slept_ms;
static float inject_until; static int inject_x, inject_y; static bool force_stats;
static void commands(void);

void kp_present(void)
{
    hw_present((const uint16_t *)KIDS_OUT, KIDS_FB, &ps);
    frames++;
    if (LTDC->ISR & LTDC_ISR_FUIF) { LTDC->ICR = LTDC_ICR_CFUIF; underruns++; }   /* (the LTDC short of pixels: a line torn) */
    commands();
    const uint32_t now = HAL_GetTick();
    if (now - t_log >= 10000 || (force_stats && now > t_log)) {
        force_stats = false;
        const float secs = (now - t_log) / 1000.0f;
        extern uint32_t heap_used(void);
        struct mallinfo mi = mallinfo();                       /* (heap: as far as it's grown, of 6144 KB; in use: of that) */
        printf("%s: %d.%d fps, busy %d%%, heap %u KB (in use %u KB)\n", kids_app->id, (int)(frames / secs), (int)(frames * 10 / secs) % 10,
               100 - (int)(slept_ms * 100 / (now - t_log)), (unsigned)(heap_used() / 1024), (unsigned)(mi.uordblks / 1024));
        if (frames) printf("  to the panel: %u rows, %u px a frame; waiting for the scan %u us, copying %u us\n", (unsigned)(ps.rows / frames),
                           (unsigned)(ps.px / frames), (unsigned)(ps.wait_us / frames), (unsigned)(ps.copy_us / frames));
        if (ps.tears) printf("  TORN: %u present(s); the last rows %u-%u, copied in %u us\n", (unsigned)ps.tears, (unsigned)ps.tear_y0,
                             (unsigned)ps.tear_y1, (unsigned)ps.tear_us);
        if (underruns) printf("  LTDC UNDERRUNS: %u (the panel short of pixels: lines torn)\n", (unsigned)underruns);
        memset(&ps, 0, sizeof ps); frames = 0; slept_ms = 0; t_log = now; underruns = 0;
    }
}

void kp_sleep(double secs)
{
    commands();                                   /* (also while a page waits for a tap: no frames then) */
    if (secs <= 0) return;
    uint32_t ms = (uint32_t)(secs * 1000);
    slept_ms += ms;
    HAL_Delay(ms ? ms : 1);
}

/* ---- touch: the panel's, in the frame's pixels (or a press from a command) */
bool kp_touch(int *x, int *y)
{
    if (kp_mono() < inject_until) { *x = inject_x; *y = inject_y; return true; }
    int px, py;
    if (!hw_touch_read(&px, &py)) return false;
    *x = px * SCENE_W / PANEL_W; *y = py * SCENE_H / PANEL_H;
    return true;
}

static void commands(void)
{
    static char line[64]; static unsigned n;
    char c;
    while (SEGGER_RTT_Read(0, &c, 1) == 1) {
        if (c != '\n' && c != '\r') { if (n < sizeof line - 1) line[n++] = c; continue; }
        line[n] = 0; n = 0;
        if (!line[0]) continue;
        int Y, M, D, h, m, x, y;
        char name[32];
        if (sscanf(line, "now %d-%d-%d %d:%d", &Y, &M, &D, &h, &m) == 5) {    /* (local time: in the zone) */
            double local = (double)k_days_from_civil(Y, M, D) * 86400 + h * 3600 + m * 60;
            int off = kp_utc_offset(local); off = kp_utc_offset(local - off);
            kp_set_utc(local - off);
        }
        else if (sscanf(line, "app %31s", name) == 1) kp_run_app(name);
        else if (!strcmp(line, "hold")) { inject_x = SCENE_W / 2; inject_y = SCENE_H / 2; inject_until = (float)kp_mono() + 2.2f; }
        else if (sscanf(line, "tap %d %d", &x, &y) == 2) { inject_x = x; inject_y = y; inject_until = (float)kp_mono() + 0.15f; }
        else if (!strcmp(line, "stats")) force_stats = true;
        else printf("commands: now YYYY-MM-DD HH:MM, app NAME, hold, tap X Y, stats\n");
        printf("> %s\n", line);
    }
}

/* ---- files: in internal flash (src/kids/store.c) */
int kp_load(const char *name, void *buf, int max) { return store_load(name, buf, max); }
bool kp_save(const char *name, const void *buf, int len) { return store_save(name, buf, len); }
double kp_autosave(void) { return 600; }      /* (each save is flash written: every 10 minutes, not each minute) */
void kp_backlight(int percent) { (void)percent; }
bool kp_updates_page(kimg *s, void (*show)(void), uint32_t a, uint32_t at, bool open) { (void)s; (void)show; (void)a; (void)at; (void)open; return false; }
bool kp_has_room_light(void) { return false; }
float kp_room_light(void) { return NAN; }
bool kp_has_backlight(void) { return false; }
void kp_start(void) {}
bool kp_rotated(void) { return false; }

/* ---- the system's pages: the kit's (kit/system.c). Apps: the firmware's (kids_apps.c), when there's more than one */
int kp_page(const char *which) { return strcmp(which, "apps") || KIDS_NAPPS > 1 ? K_PAGE_KIT : K_PAGE_NONE; }
void kp_open_page(const char *which) { (void)which; }
int kp_apps(kpapp *out, int max)
{
    int n = 0;
    for (; n < KIDS_NAPPS && n < max; n++) {
        snprintf(out[n].id, sizeof out[n].id, "%s", KIDS_APPS[n].id);
        snprintf(out[n].name, sizeof out[n].name, "%s", KIDS_APPS[n].name);
    }
    return n;
}
const char *kp_current_app(void) { return kids_app->id; }
bool kp_app_icon(const char *id, uint32_t *px) { (void)id; (void)px; return false; }   /* (no pictures: the flash is short) */
void kp_run_app(const char *id)                       /* (saved, then the board restarts into it: src/kids/kids_main.c) */
{
    int i = 0;
    while (i < KIDS_NAPPS && strcmp(KIDS_APPS[i].id, id)) i++;
    if (i == KIDS_NAPPS) { printf("%s: no app %s here\n", kids_app->id, id); return; }
    printf("%s: starting %s (the board restarts)\n", kids_app->id, id);
    store_save("app", id, (int)strlen(id));
    HAL_Delay(50);                                    /* (the log out over RTT first) */
    NVIC_SystemReset();
}

/* ---- heap: newlib's malloc grows into the SDRAM between the frame and the panel's buffer */
void *_sbrk(ptrdiff_t incr)
{
    extern char __kids_apps_end[];                   /* (after the apps' variables: ld/stm32f746ig.ld) */
    static uintptr_t brk;
    if (!brk) brk = (uintptr_t)__kids_apps_end;
    if (incr < 0 ? brk + incr < (uintptr_t)__kids_apps_end : brk + incr > KIDS_HEAP_END) { errno = ENOMEM; return (void *)-1; }
    uintptr_t old = brk;
    brk += incr;
    return (void *)old;
}
uint32_t heap_used(void) { return (uint32_t)((uintptr_t)_sbrk(0) - KIDS_HEAP_START); }   /* (the apps' variables counted in) */

/* ---- printf -> RTT channel 0 */
int _write(int fd, const char *buf, int len) { (void)fd; SEGGER_RTT_Write(0, buf, (unsigned)len); return len; }
