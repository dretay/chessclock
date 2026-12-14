/* The kit's platform (kit/kit_port.h) on the STM32F746 board, and the fx libraries' screen (kp_row): time from the RTC,
 * touch from the panel, frames stretched onto it, the heap in SDRAM, the log over RTT.
 *
 * Files (settings, the farm): in internal flash (src/kids/store.c), saved every 10 minutes (kp_autosave) and
 * whenever Settings opens or closes.
 *
 * Commands over RTT (tools/rtt_send.sh; the log: tools/dump_log.sh or log.sh), read each frame:
 *   now YYYY-MM-DD HH:MM   set the clock (local time: America/New_York, with US daylight saving)
 *   hold                   a press held 2.2 s in the middle of the screen (opens Settings)
 *   tap X Y                a tap at X, Y (800x480)
 *   stats                  the frame timings now */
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
#include "store.h"
#include "kit.h"
#include "kit_port.h"

/* ---- time: the RTC holds local time (as the cruise's: set over RTT, or in its Settings) */
double kp_mono(void)
{
    uint32_t ms, val;
    do { ms = HAL_GetTick(); val = SysTick->VAL; } while (ms != HAL_GetTick());
    const uint32_t load = SysTick->LOAD + 1;
    return ms / 1000.0 + (double)(load - 1 - val) / load / 1000.0;
}

/* US daylight saving: from the second Sunday of March, 2:00 standard (7:00 UTC), to the first Sunday of November,
 * 2:00 daylight (6:00 UTC) */
static int64_t nth_sunday(int y, int m, int n)
{
    int64_t d = k_days_from_civil(y, m, 1);
    int wd = (int)((d % 7 + 11) % 7);                         /* 0 Monday */
    return d + (6 - wd + 7) % 7 + 7 * (n - 1);
}
int kp_utc_offset(double utc)
{
    const int std = -5 * 3600;
    int64_t day = (int64_t)(utc / 86400);
    int64_t z = day + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153, m = mp < 10 ? mp + 3 : mp - 9;
    int y = (int)(yoe + era * 400) + (m <= 2);
    double start = (double)nth_sunday(y, 3, 2) * 86400 + 7 * 3600, end = (double)nth_sunday(y, 11, 1) * 86400 + 6 * 3600;
    return utc >= start && utc < end ? std + 3600 : std;
}
const char *kp_zone(void) { return "America/New_York"; }

static double rtc_local0, mono0 = -1;                         /* the RTC's local time (as Unix seconds) at mono0 */
static void rtc_sync(void)
{
    hw_time_t r; hw_rtc_get(&r);
    rtc_local0 = (double)k_days_from_civil(r.y, r.mo, r.d) * 86400 + r.h * 3600 + r.mi * 60 + r.s;
    mono0 = kp_mono();
}
double kp_utc(void)
{
    if (mono0 < 0 || kp_mono() - mono0 > 60) rtc_sync();      /* (the RTC read again each minute) */
    double local = rtc_local0 + (kp_mono() - mono0), utc = local + 5 * 3600;
    return local - kp_utc_offset(utc);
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
        printf(KIDS_APP ": %d.%d fps, busy %d%%, heap %u KB (in use %u KB)\n", (int)(frames / secs), (int)(frames * 10 / secs) % 10,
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
        if (sscanf(line, "now %d-%d-%d %d:%d", &Y, &M, &D, &h, &m) == 5) { const hw_time_t r = { Y, M, D, h, m, 0 }; hw_rtc_set(&r); rtc_sync(); }
        else if (!strcmp(line, "hold")) { inject_x = SCENE_W / 2; inject_y = SCENE_H / 2; inject_until = (float)kp_mono() + 2.2f; }
        else if (sscanf(line, "tap %d %d", &x, &y) == 2) { inject_x = x; inject_y = y; inject_until = (float)kp_mono() + 0.15f; }
        else if (!strcmp(line, "stats")) force_stats = true;
        else printf("commands: now YYYY-MM-DD HH:MM, hold, tap X Y, stats\n");
        printf("> %s\n", line);
    }
}

/* ---- files: in internal flash (src/kids/store.c) */
int kp_load(const char *name, void *buf, int max) { return store_load(name, buf, max); }
bool kp_save(const char *name, const void *buf, int len) { return store_save(name, buf, len); }
double kp_autosave(void) { return 600; }      /* (each save is flash written: every 10 minutes, not each minute) */
void kp_backlight(int percent) { (void)percent; }
void kp_start(void) {}
bool kp_rotated(void) { return false; }
bool kp_zone_offset(const char *zone, double utc, int *secs) { (void)zone; (void)utc; (void)secs; return false; }                               /* (the panel's the right way up) */
bool kp_has_page(const char *which) { (void)which; return false; }      /* (no system pages on the board yet) */
void kp_open_page(const char *which) { (void)which; }

/* ---- heap: newlib's malloc grows into the SDRAM between the frame and the panel's buffer */
void *_sbrk(ptrdiff_t incr)
{
    static uintptr_t brk = KIDS_HEAP_START;
    if (incr < 0 ? brk + incr < KIDS_HEAP_START : brk + incr > KIDS_HEAP_END) { errno = ENOMEM; return (void *)-1; }
    uintptr_t old = brk;
    brk += incr;
    return (void *)old;
}
uint32_t heap_used(void) { return (uint32_t)((uintptr_t)_sbrk(0) - KIDS_HEAP_START); }

/* ---- printf -> RTT channel 0 */
int _write(int fd, const char *buf, int len) { (void)fd; SEGGER_RTT_Write(0, buf, (unsigned)len); return len; }
