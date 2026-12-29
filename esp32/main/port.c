/* The kit's platform (kit/kit_port.h) on the ESP32-P4 board: the clock, touch, files, frames to the panel, the system's
 * pages (the kit's own, kit/system.c), the log.
 *
 * The time is UTC: from the clock chip at the start, else from the last one saved; the zone is device.conf's TIME_ZONE
 * (Device settings), else America/New_York, its rules the kit's.
 *
 * The log and the commands are on both serial ports, USB_UART (115200 baud) and USB_FULL_SPEED (tools/log.sh):
 *   now YYYY-MM-DD HH:MM   set the clock (local time)
 *   app NAME               start another app (the board restarts)
 *   hold                   a press held 2.2 s in the middle of the screen (opens Settings)
 *   tap X Y                a tap there (800x480)
 *   flip                   the picture the other way up (saved; the board restarts)
 *   panel old|new          which of the two panels it has (saved; the board restarts): for a blank or garbled screen
 *   wifi NAME<tab>PASSWORD join a network (no tab: an open one); `wifi` alone: how it is; `wifi forget`
 *   update                 look for a newer version, and install it
 *   web on|off             the web remote (web.h; saved; the board restarts)
 *   c6 update              the C6's firmware, from where tools/flash.sh --c6 put it (c6.h)
 *   stats                  the timings now */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/uart_ll.h"
#include "hal/usb_serial_jtag_ll.h"
#include "apps.h"
#include "assets.h"
#include "c6.h"
#include "display.h"
#include "frame.h"
#include "kit.h"
#include "kit_port.h"
#include "port.h"
#include "remote.h"
#include "rtc.h"
#include "store.h"
#include "touch.h"
#include "light.h"
#include "update.h"
#include "wifi.h"

/* ---- time */
double kp_mono(void) { return (double)esp_timer_get_time() / 1e6; }
double kp_utc(void) { struct timeval t; gettimeofday(&t, NULL); return (double)t.tv_sec + t.tv_usec / 1e6; }

static bool have_rtc;
void port_clock_init(void)
{
    int64_t t = 0;
    const char *from = "the clock chip";
    have_rtc = rtc_get(&t);
    if (!have_rtc) {
        from = "the last time saved (set it: Settings > Device settings, or the command `now`)";
        if (store_load("../clock", &t, sizeof t) != sizeof t) { t = 1797627600; from = "nowhere: it was never set (Settings > Device settings, or the command `now`)"; }
    }
    const struct timeval v = { .tv_sec = (time_t)t };
    settimeofday(&v, NULL);
    ktm k; k_local((double)t, &k);
    printf("clock: %04d-%02d-%02d %02d:%02d (%s), from %s\n", k.year, k.mon, k.mday, k.hour, k.min, kp_zone(), from);
}
void kp_set_utc(double utc)
{
    const int64_t t = (int64_t)utc;
    const struct timeval v = { .tv_sec = (time_t)t };
    settimeofday(&v, NULL);
    have_rtc = rtc_set(t);
    store_save("../clock", &t, sizeof t);
}
/* set from the network: the clock chip too (about hourly). Without a clock chip that keeps it: the time saved every 10 minutes, so it's only behind by how long the power was off */
static volatile bool time_synced;
void port_time_synced(void) { time_synced = true; }
static void clock_keep(void)
{
    if (time_synced) { time_synced = false; kp_set_utc(kp_utc()); }       /* (the clock chip set, from the app's task) */
    static double next;
    if (have_rtc || kp_mono() < next) return;
    if (next > 0) { const int64_t t = (int64_t)kp_utc(); store_save("../clock", &t, sizeof t); }
    next = kp_mono() + 600;
}

static char zone[48];
void port_set_device(const char *key, const char *value)
{
    static kconf c;
    k_conf_read(&c, "../device.conf");
    k_conf_set(&c, "../device.conf", key, value);
}
const char *kp_zone(void)
{
    if (!zone[0]) { static kconf c; k_conf_read(&c, "../device.conf"); snprintf(zone, sizeof zone, "%s", k_conf_get(&c, "TIME_ZONE", "America/New_York")); }
    return zone;
}
void kp_set_zone(const char *z) { port_set_device("TIME_ZONE", z); snprintf(zone, sizeof zone, "%s", z); }
int kp_utc_offset(double utc) { int secs; return k_zone_offset(kp_zone(), utc, &secs) ? secs : 0; }
bool kp_zone_offset(const char *z, double utc, int *secs) { return k_zone_offset(z, utc, secs); }

/* ---- commands: the two ports' receive buffers, read each frame (their drivers aren't needed for that) */
static double inject_until; static int inject_x, inject_y; static bool stats_now;

static void restart(const char *why)
{
    printf("%s: the board restarts\n", why);
    update_restarting();
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
}
static void command(const char *line)
{
    int Y, M, D, h, m, x, y; char name[32];
    printf("> %.*s\n", (int)strcspn(line, "\t"), line);                 /* (not a WiFi password) */
    if (sscanf(line, "now %d-%d-%d %d:%d", &Y, &M, &D, &h, &m) == 5) {
        const double local = (double)k_days_from_civil(Y, M, D) * 86400 + h * 3600 + m * 60;
        int off = kp_utc_offset(local); off = kp_utc_offset(local - off);
        kp_set_utc(local - off);
    }
    else if (sscanf(line, "app %31s", name) == 1) kp_run_app(name);
    else if (!strcmp(line, "hold")) { inject_x = SCENE_W / 2; inject_y = SCENE_H / 2; inject_until = kp_mono() + 2.2; }
    else if (sscanf(line, "tap %d %d", &x, &y) == 2) { inject_x = x; inject_y = y; inject_until = kp_mono() + 0.15; }
    else if (!strcmp(line, "flip")) {
        static kconf c; k_conf_read(&c, "../device.conf");
        port_set_device("ROTATE", strcmp(k_conf_get(&c, "ROTATE", "0"), "1") ? "1" : "0");
        restart("flip");
    }
    else if (!strcmp(line, "panel old") || !strcmp(line, "panel new")) { store_save("../panel", line + 6, 3); restart(line); }
    else if (!strncmp(line, "wifi", 4) && (!line[4] || line[4] == ' ')) {
        char ssid[64] = "", ip[16]; const char *tab = strchr(line, '\t');
        if (!strcmp(line, "wifi forget")) wifi_forget();
        else if (line[4] && line[5]) { snprintf(ssid, sizeof ssid, "%.*s", tab ? (int)(tab - line - 5) : 32, line + 5); wifi_join(ssid, tab ? tab + 1 : ""); }
        static const char *const HOW[] = { "starting", "the C6 doesn't answer", "not connected", "connecting", "connected", "refused (the password?)" };
        const int st = wifi_status(ssid, ip); printf("wifi: %s %s %s, signal %d dBm\n", HOW[st], ssid, ip, wifi_rssi());
    }
    else if (!strcmp(line, "update")) { upd_status_t u; update_status(&u); if (u.state == UPD_THERE) update_install(); else { update_check(); printf("update: looking (`update` again installs it, if there's one)\n"); } }
    else if (!strcmp(line, "web on") || !strcmp(line, "web off")) { store_save("../web", line[5] == 'n' ? NULL : "off", line[5] == 'n' ? 0 : 3); restart(line); }
    else if (!strcmp(line, "c6 update")) c6_update();
    else if (!strcmp(line, "cards on") || !strcmp(line, "cards off")) { frame_cards_off = line[7] == 'f'; printf("cards: %s\n", frame_cards_off ? "off (the engine's, enlarged)" : "on, at the panel's size"); }
    else if (!strcmp(line, "detail on") || !strcmp(line, "detail off")) { frame_detail_off = line[8] == 'f'; printf("detail: %s\n", frame_detail_off ? "off (800x480, enlarged)" : "on, where there is some"); }
    else if (!strncmp(line, "pictures ", 9)) { port_set_device("PACKS_URL", strcmp(line + 9, "off") ? line + 9 : ""); printf("pictures: from %s\n", strcmp(line + 9, "off") ? line + 9 : "the catalog"); }
    else if (!strcmp(line, "stats")) stats_now = true;
    else if (!strncmp(line, "conf ", 5)) {                  /* (one of the app's settings files, as saved: conf countdown.conf) */
        char *b = malloc(4097); const int n = b ? store_load(line + 5, b, 4096) : -1;
        if (n >= 0) { b[n] = 0; printf("conf: %s\n%s\n", line + 5, b); } else printf("conf: no %s\n", line + 5);
        free(b);
    }
    else if (!strcmp(line, "touch")) touch_report();
    else if (!strcmp(line, "light")) { light_level(); light_report(); printf("backlight: %d%%\n", display_backlight_now()); }      /* (and measuring, for 3 minutes) */
    else if (!strcmp(line, "light grid")) light_grid();
    else if (!strcmp(line, "calibrate")) { touch_forget_calibration(); restart(line); }
    else printf("commands: now YYYY-MM-DD HH:MM, app NAME, hold, tap X Y, flip, panel old|new, touch, calibrate, light, wifi [NAME<tab>PASSWORD], update, web on|off, c6 update, detail on|off, cards on|off, pictures URL|off, stats\n");
}
static TaskHandle_t app_task;
void port_app_task(void) { app_task = xTaskGetCurrentTaskHandle(); frame_fine_pages(); }
static volatile int app_wanted = -1;
bool port_app_wanted(const char *id)
{
    for (int i = 0; i < NAPPS; i++) if (!strcmp(APPS[i].id, id)) { app_wanted = i; return true; }
    return false;
}
static void commands(void)
{
    if (app_wanted >= 0) { const app_t *a = &APPS[app_wanted]; app_wanted = -1; if (a != app) kp_run_app(a->id); }
    static char line[2][128]; static unsigned n[2];
    for (int port = 0; port < 2; port++)
        for (;;) {
            uint8_t c;
            if (port == 0) {
                if (!uart_ll_get_rxfifo_len(&UART0)) break;
                uart_ll_read_rxfifo(&UART0, &c, 1);
            } else if (!usb_serial_jtag_ll_read_rxfifo(&c, 1)) break;
            if (c != '\n' && c != '\r') { if (n[port] < sizeof line[0] - 1) line[port][n[port]++] = (char)c; continue; }
            line[port][n[port]] = 0;
            if (n[port]) { n[port] = 0; command(line[port]); }
        }
}

/* ---- frames */
static uint32_t frames; static double log_at, slept;

void kp_present(void)
{
    frame_fine_present();
    display_present();
    frames++;
    commands();
    clock_keep();
    const double now = kp_mono(), secs = now - log_at;
    if (secs < 10 && !(stats_now && secs > 0.5)) return;
    stats_now = false;
    display_stats_t s; display_stats(&s);
    const uint32_t n = s.shown ? s.shown : 1;
    printf("%s: %.1f fps, busy %d%%; %u shown, %u%% of the screen each, drawn in %.1f ms", app->id, frames / secs, (int)(100 - slept * 100 / secs),
           (unsigned)s.shown, (unsigned)(s.tiles * 100 / n / (SCENE_W * SCENE_H / 25)), s.draw_us / 1000.0 / n);
    if (s.late) printf(", THE PANEL NOT SCANNING %u times", (unsigned)s.late);
    extern unsigned draw_spare;
    printf("; free: %u KB inside, %u KB of PSRAM; stack %u, the draw task's %u\n", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
           (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024), (unsigned)uxTaskGetStackHighWaterMark(NULL), draw_spare);
    frames = 0; slept = 0; log_at = now;
}
void kp_sleep(double secs)
{
    const bool mine = xTaskGetCurrentTaskHandle() == app_task;             /* (an app's threads sleep too) */
    if (mine) commands();                         /* (also while a page waits for a tap: no frames then) */
    if (secs <= 0) return;
    const double t0 = kp_mono();
    const TickType_t t = pdMS_TO_TICKS((uint32_t)(secs * 1000));
    vTaskDelay(t ? t : 1);
    if (mine) slept += kp_mono() - t0;
}

static volatile double touched;
double port_idle(void) { return kp_mono() - touched; }
bool kp_touch(int *x, int *y)
{
    const double now = kp_mono(); bool on = true;
    if (now < inject_until) { *x = inject_x; *y = inject_y; }
    else on = touch_read(x, y) || remote_touch(x, y, now);
    if (on) touched = now;
    return on;
}

/* ---- files, the light, the rest */
int kp_load(const char *name, void *buf, int max) { return store_load(name, buf, max); }
bool kp_save(const char *name, const void *buf, int len) { return store_save(name, buf, len); }
double kp_autosave(void) { return 600; }          /* (each save is flash written) */
void kp_backlight(int percent) { display_backlight(percent); }
bool kp_has_backlight(void) { return true; }
/* (not while a new firmware's pictures are still to come: that page is the one that's shown) */
bool kp_updates_page(kimg *screen, void (*show)(void), uint32_t accent, uint32_t accent_text, bool open)
{
    if (update_unfinished()) return false;
    if (open) update_page(screen, show, accent, accent_text);
    return true;
}
bool kp_has_room_light(void) { return true; }
float kp_room_light(void) { return light_level(); }        /* (asking keeps the camera measuring: light.c) */
void kp_start(void) {}
bool kp_rotated(void) { return false; }           /* (upside down is the display's and the touch's here, not the app's) */

/* ---- the system's pages: the kit's */
void (*app_open_page)(const char *which);
int kp_page(const char *which)
{
    if (!strcmp(which, "apps") && NAPPS < 2) return K_PAGE_NONE;
    return app_open_page ? K_PAGE_SYSTEM : K_PAGE_KIT;
}
void kp_open_page(const char *which) { if (app_open_page) app_open_page(which); }
int kp_apps(kpapp *out, int max)
{
    int n = 0;
    for (; n < NAPPS && n < max; n++) {
        snprintf(out[n].id, sizeof out[n].id, "%s", APPS[n].id);
        snprintf(out[n].name, sizeof out[n].name, "%s", APPS[n].name);
    }
    return n;
}
const char *kp_current_app(void) { return app->id; }
bool kp_app_icon(const char *id, uint32_t *px)
{
    char name[40]; size_t n;
    snprintf(name, sizeof name, "icon/%s", id);
    uint8_t *rgb = assets_load(name, &n);
    const bool ok = rgb && n == 240 * 144 * 3;
    for (int i = 0; ok && i < 240 * 144; i++) px[i] = k_rgb(rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2]);
    free(rgb);
    return ok;
}
void kp_run_app(const char *id)
{
    for (int i = 0; i < NAPPS; i++)
        if (!strcmp(APPS[i].id, id)) { store_save("../app", id, (int)strlen(id)); restart(id); }
    printf("no app %s here\n", id);
}
