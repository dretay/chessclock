/* An app as the firmware runs it, on this Mac: host APP SECS OUT.ppm [ASSETS]. Its frames go to a picture of the panel
 * through frame.c, with two buffers in turn as on the board (display.c). Checked:
 *   - each buffer, drawn a change at a time, is the same as one drawn whole from the app's frame (no change missed);
 *   - a touch on the panel lands on the pixel of the frame that's shown there, both ways up.
 * OUT.ppm: the panel at the end, turned to how it hangs (1280x800). */
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "apps.h"
#include "assets.h"
#include "frame.h"
#include "kit.h"
#include "kit_port.h"
#include "remote.h"
#include "update.h"
#include "wifi.h"

const app_t *app;
static uint16_t *fb[2];
static int back = 1, frames, checks;
static double secs, at, tiles;
static const double T0 = 1797627600;          /* (a fixed time: 2026-12-18 in the evening, UTC) */
static const char *out;
static bool flip;

static void fail(const char *what) { fprintf(stderr, "%s: %s (frame %d)\n", app->id, what, frames); exit(1); }

static void check(void)                       /* the frame, scaled whole, against the buffer just drawn a change at a time */
{
    frame_layers l; int plain = 0, lights = 0, carded = 0;
    frame_detail_now(&l);
    const uint16_t *fine = frame_fine_shown();
    for (int Y = 0; fine && Y < 768; Y++)                     /* (a page at the panel's size: its pixels) */
        for (int X = 0; X < 1280; X++)
            if (fb[back][flip ? (1279 - X) * 800 + Y + 16 : X * 800 + 799 - 16 - Y] != fine[Y * 1280 + X]) { fprintf(stderr, "at %d,%d (a page): ", X, Y); fail("the panel isn't the page"); }
    if (fine) { checks++; return; }
    const uint16_t *bg = l.bg; const uint8_t *water = l.water, *detail = l.detail;
    /* (scaled here by its definition, not by frame.c: each of the panel's pixels from the four around it) */
    for (int Y = 0; Y < 768; Y++)
        for (int X = 0; X < 1280; X++) {
            const int fx = 10 * X + 5 - 8, fy = 10 * Y + 5 - 8;                 /* (in 16ths of a pixel) */
            const int x0 = fx < 0 ? -1 : fx / 16, y0 = fy < 0 ? -1 : fy / 16, u = (fx - x0 * 16) * 2, v = (fy - y0 * 16) * 2;
#define AT(x, y) frame_px[((y) < 0 ? 0 : (y) > 479 ? 479 : (y)) * 800 + ((x) < 0 ? 0 : (x) > 799 ? 799 : (x))]
            const uint16_t p = fb[back][flip ? (1279 - X) * 800 + Y + 16 : X * 800 + 799 - 16 - Y];
            const int sh[3] = { 11, 5, 0 }, m[3] = { 31, 63, 31 };
            /* (the plain background, not water, where there's detail: the frame's pixel nearest, then times the detail) */
            const int nx = (10 * X + 5) / 16, ny = (10 * Y + 5) / 16, mul = detail && AT(nx, ny) == bg[ny * 800 + nx] && !(water && water[ny * 800 + nx]) ? detail[Y * 1280 + X] : 0;
            plain += mul > 0;
            /* (and the windows' light: in a tile, the panel's eight by eight, with any plain pixel lit, the light (the frame
               less the unlit, scaled the same) is times the light's own map, and the detail's only on the unlit) */
            bool lit = false;
            for (int r = 0; mul && l.unlit && r < 5 && !lit; r++)
                for (int c = 0; c < 5; c++) {
                    const int i = (Y / 8 * 5 + r) * 800 + X / 8 * 5 + c;
                    lit |= frame_px[i] == bg[i] && !(water && water[i]) && frame_px[i] != l.unlit[i];
                }
            lights += lit;
#define C(x, y) (AT(x, y) >> sh[c] & m[c])
            /* (the cards at the panel's size, where the frame's pixel nearest is still the engine's card) */
            int lc[3], hc[3]; const int la = frame_card_valid(nx, ny) ? frame_card_at(false, nx, ny, lc) : 0;
            if (la) {
                const int ha = frame_card_at(true, X, Y, hc), q = AT(nx, ny), d = (int[4][4]){ { 0, 4, 1, 5 }, { 6, 2, 7, 3 }, { 1, 5, 0, 4 }, { 7, 3, 6, 2 } }[(Y % 8) & 3][(X % 8) & 3];
                carded++;
                for (int c = 0; c < 3; c++) {
                    const int top = (C(x0, y0) * (32 - u) + C(x0 + 1, y0) * u) >> 5, low = (C(x0, y0 + 1) * (32 - u) + C(x0 + 1, y0 + 1) * u) >> 5;
                    const int s = (top * (32 - v) + low * v) >> 5, f8 = m[c] == 63 ? s << 2 | s >> 4 : s << 3 | s >> 2;
                    const int qc = q >> sh[c] & m[c], q8 = m[c] == 63 ? qc << 2 | qc >> 4 : qc << 3 | qc >> 2;
                    const int bg = frame_card_bg(q8, lc[c], la, ha, f8);
                    int want = m[c] == 63 ? (hc[c] + bg + (d >> 1)) >> 2 : (hc[c] + bg + d) >> 3;
                    want = want > m[c] ? m[c] : want;
                    if ((p >> sh[c] & m[c]) != want) { fprintf(stderr, "at %d,%d (a card): ", X, Y); fail("the panel isn't the app's frame"); }
                }
                continue;
            }
            for (int c = 0; c < 3; c++) {
#define C(x, y) (AT(x, y) >> sh[c] & m[c])
#define CU(x, y) (l.unlit[((y) < 0 ? 0 : (y) > 479 ? 479 : (y)) * 800 + ((x) < 0 ? 0 : (x) > 799 ? 799 : (x))] >> sh[c] & m[c])
                const int top = (C(x0, y0) * (32 - u) + C(x0 + 1, y0) * u) >> 5, low = (C(x0, y0 + 1) * (32 - u) + C(x0 + 1, y0 + 1) * u) >> 5;
                int want = mul ? ((top * (32 - v) + low * v) * mul + 1024) >> 11 : (top * (32 - v) + low * v) >> 5;
                if (lit) {
                    const int ut = (CU(x0, y0) * (32 - u) + CU(x0 + 1, y0) * u) >> 5, ul = (CU(x0, y0 + 1) * (32 - u) + CU(x0 + 1, y0 + 1) * u) >> 5;
                    const int vv = top * (32 - v) + low * v, uu = ut * (32 - v) + ul * v;
                    want = (uu * mul + (vv > uu ? vv - uu : 0) * l.light[Y * 1280 + X] + 1024) >> 11;
                }
                want = want > m[c] ? m[c] : want;
                if ((p >> sh[c] & m[c]) != want) { fprintf(stderr, "at %d,%d: ", X, Y); fail("the panel isn't the app's frame"); }
            }
        }
    checks++;
    if (detail && !plain) fail("there's detail, but none of the panel is the plain background");
    if (getenv("CARDS_SEEN")) fprintf(stderr, "checked: %d of the panel's pixels with the cards at its size\n", carded);
    if (getenv("LIGHTS_SEEN")) fprintf(stderr, "checked: %d of the panel's pixels with the windows' light at its size\n", lights);
}
static void touches(void)
{
    for (int f = 0; f < 2; f++)
        for (int Y = 0; Y < 480; Y += 7)
            for (int X = 0; X < 800; X += 7) {
                const int lx = X * 8 / 5 + 1, ly = Y * 8 / 5 + 1 + 16;
                int x, y;
                frame_touch(f ? ly : 799 - ly, f ? 1279 - lx : lx, f, &x, &y);
                if (x != X || y != Y) fail("a touch lands elsewhere");
            }
    int x, y;
    frame_touch(0, 0, false, &x, &y); if (x < 0 || x > 799 || y < 0 || y > 479) fail("a touch off the frame");
    frame_touch(799, 1279, false, &x, &y); if (x < 0 || x > 799 || y < 0 || y > 479) fail("a touch off the frame");
}
static void finish(void)
{
    if (!frames) fail("it drew nothing");
    back = !back; check(); back = !back;       /* (the one shown; back: the last drawn) */
    FILE *f = fopen(out, "wb");
    fprintf(f, "P6 1280 800 255\n");
    const uint16_t *b = fb[!back];
    for (int Y = 0; Y < 800; Y++) for (int X = 0; X < 1280; X++) {
        const uint16_t p = flip ? b[(1279 - X) * 800 + Y] : b[X * 800 + 799 - Y];
        fputc((p >> 11) * 255 / 31, f); fputc((p >> 5 & 63) * 255 / 63, f); fputc((p & 31) * 255 / 31, f);
    }
    fclose(f);
    printf("%s: ok: %d frames, %.0f%% of the screen each, %d checked\n", app->id, frames, tiles * 100 / frames / 15360, checks);
    fflush(stdout);
    _Exit(0);
}

void kp_present(void)
{
    frame_fine_present();
    const int n = frame_take();
    int y0 = 0, y1 = 0;
    if (n) {
        frame_draw(fb[back], flip, &y0, &y1);
        if (y0 < 0 || y1 > PANEL_H || y0 >= y1) fail("the rows drawn are wrong");
        static int every = -1; if (every < 0) every = getenv("CHECK_EVERY") ? atoi(getenv("CHECK_EVERY")) : 25;    /* (CHECK_EVERY: more often) */
        if (frames % (every > 0 ? every : 25) == 0) check();
        back = !back;
        tiles += n; frames++;
    }
    at += 0.005;
    if (at >= secs) finish();
}
/* time goes by as it's slept, a little with each frame: the same every run */
double kp_mono(void) { return at; }
double kp_utc(void) { static double h = -1; if (h < 0) h = getenv("HOURS") ? atof(getenv("HOURS")) : 0; return T0 + h * 3600 + at; }   /* (HOURS: later) */
void kp_sleep(double s)
{
    if (!pthread_main_np()) { struct timespec t = { (time_t)s, (long)((s - (time_t)s) * 1e9) }; nanosleep(&t, NULL); return; }   /* (an app's thread) */
    at += s > 0 ? s : 0.001; if (at >= secs) finish();
}
int kp_utc_offset(double utc) { int s; return k_zone_offset("America/New_York", utc, &s) ? s : 0; }
const char *kp_zone(void) { return "America/New_York"; }
bool kp_zone_offset(const char *z, double utc, int *s) { return k_zone_offset(z, utc, s); }
/* REMOTE="T down X Y;T live JSON;...": what the web remote and the Mac send, when */
static void remote(void)
{
    static const char *p; static bool begun;
    if (!begun) { begun = true; p = getenv("REMOTE"); }
    double t; int n;
    while (p && sscanf(p, "%lf %n", &t, &n) == 1 && at >= t) {
        char s[400]; const size_t len = strcspn(p + n, ";"); snprintf(s, sizeof s, "%.*s", (int)len, p + n);
        if (!strncmp(s, "live ", 5)) live_set(s + 5, strlen(s + 5), T0 + at);
        else if (!remote_lines(s, at)) printf("remote: refused '%s'\n", s);
        p += n + len; if (*p) p++;
    }
}
/* HOLD=T: a press held from T, for Settings; TAPS="T,X,Y T,X,Y...": taps */
bool kp_touch(int *x, int *y)
{
    const char *h = getenv("HOLD"), *t = getenv("TAPS"); double w; int n;
    remote();
    if (remote_touch(x, y, at)) return true;
    if (h && at >= atof(h) && at < atof(h) + 2.3) { *x = 400; *y = 240; return true; }
    for (; t && sscanf(t, "%lf,%d,%d%n", &w, x, y, &n) == 3; t += n) if (at >= w && at < w + 0.15) return true;
    return false;
}
/* a pretend WiFi (wifi.h): any password joins, in two seconds, but "wrongwrong" */
static char joined[33]; static double joined_at, scanned_at = -9; static bool refused;
int wifi_status(char ssid[33], char ip[16])
{
    const int st = !joined[0] ? WIFI_OFF : at - joined_at < 2 ? WIFI_JOINING : refused ? WIFI_REFUSED : WIFI_ON;
    if (ssid) snprintf(ssid, 33, "%s", joined);
    if (ip) snprintf(ip, 16, "%s", st == WIFI_ON ? "192.168.1.42" : "");
    return st;
}
void wifi_scan(void) { scanned_at = at; }
int wifi_networks(wifi_net_t *out, int max)
{
    static const wifi_net_t N[] = { { "Home network", 4, true }, { "Guests", 3, true }, { "Coffee shop", 2, false }, { "NETGEAR42", 1, true },
                                    { "A name as long as they can be 32", 1, true }, { "Next door 5G", 0, true } };
    if (at - scanned_at < 1) return -1;
    for (int i = 0; i < 6 && i < max; i++) out[i] = N[i];
    return 6;
}
void wifi_join(const char *ssid, const char *pw) { snprintf(joined, sizeof joined, "%s", ssid); joined_at = at; refused = !strcmp(pw, "wrongwrong"); printf("joins %s with '%s'\n", ssid, pw); }
void wifi_forget(void) { joined[0] = 0; }
/* pretend updates: UPDATE=1.2.3 is the version there is; UNFINISHED=1: the app's pictures are still to come (INSTALLED: whose are) */
static double upd_at = -1; static int upd_step; static bool upd_auto = true;
static upd_status_t upd(void)
{
    const double t = upd_at < 0 ? 0 : at - upd_at; const char *v = getenv("UPDATE");
    upd_status_t s = { UPD_IDLE, 0, "0.1.0", "", "" };
    if (getenv("UNFINISHED")) { s.state = UPD_PICTURES; s.percent = wifi_status(NULL, NULL) == WIFI_ON ? 40 : 0; }
    else if (upd_step == 1) { s.state = t < 1 ? UPD_CHECKING : v ? UPD_THERE : UPD_NEWEST; snprintf(s.next, sizeof s.next, "%s", v ? v : "0.1.0"); }
    else if (upd_step == 2) { s.state = t < 5 ? UPD_LOADING : UPD_RESTARTS; s.percent = (int)(t * 20); snprintf(s.next, sizeof s.next, "%s", v); }
    return s;
}
void update_status(upd_status_t *s) { *s = upd(); }
void update_check(void) { upd_step = 1; upd_at = at; }
void update_install(void) { upd_step = 2; upd_at = at; printf("installs %s\n", getenv("UPDATE")); }
void update_auto(bool on) { upd_auto = on; }
bool update_is_auto(void) { return upd_auto; }
bool update_unfinished(void) { return getenv("UNFINISHED") != NULL; }
const char *update_installed(void) { const char *v = getenv("INSTALLED"); return v && *v ? v : NULL; }   /* (pretend: the app whose pictures are there) */
void port_set_device(const char *key, const char *value) { printf("device: %s=%s\n", key, value); }
void band_cue(const char *cue, const char *slot) { printf("band: %s, %s\n", cue, slot ? slot : "a burst"); }
void band_preview(const char *cue) { printf("band: preview of %s\n", cue ? cue : "none"); }
int kp_load(const char *name, void *buf, int max) { return -1; }
bool kp_save(const char *name, const void *buf, int len) { return true; }
double kp_autosave(void) { return 600; }
void kp_start(void) {}
bool kp_rotated(void) { return false; }
void kp_backlight(int p) {}
bool kp_has_backlight(void) { return true; }
/* (not while a new firmware's pictures are still to come: that page is the one that's shown) */
bool kp_updates_page(kimg *screen, void (*show)(void), uint32_t accent, uint32_t accent_text, bool open)
{
    if (update_unfinished()) return false;
    if (open) update_page(screen, show, accent, accent_text);
    return true;
}
bool kp_has_room_light(void) { return true; }
float kp_room_light(void) { const char *v = getenv("ROOM_LIGHT"); return v && *v ? strtof(v, NULL) : NAN; }   /* (pretend: in stops) */
void (*app_open_page)(const char *which);
int kp_page(const char *which)
{
    if (!strcmp(which, "apps") && NAPPS < 2) return K_PAGE_NONE;
    return app_open_page ? K_PAGE_SYSTEM : K_PAGE_KIT;
}
void kp_open_page(const char *which) { if (app_open_page) app_open_page(which); }
void kp_set_utc(double u) {}
void kp_set_zone(const char *z) {}
int kp_apps(kpapp *o, int max)
{
    int n = 0;
    for (; n < NAPPS && n < max; n++) { snprintf(o[n].id, sizeof o[n].id, "%s", APPS[n].id); snprintf(o[n].name, sizeof o[n].name, "%s", APPS[n].name); }
    return n;
}
const char *kp_current_app(void) { return app->id; }
bool kp_app_icon(const char *id, uint32_t *px)
{
    char name[40]; size_t n; snprintf(name, sizeof name, "icon/%s", id);
    uint8_t *rgb = assets_load(name, &n);
    for (int i = 0; rgb && i < 240 * 144; i++) px[i] = k_rgb(rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2]);
    free(rgb);
    return rgb != NULL;
}
void kp_run_app(const char *id) { printf("%s: starts %s\n", app->id, id); finish(); }

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc < 4) return 2;
    for (int i = 0; i < NAPPS; i++) if (!strcmp(APPS[i].id, argv[1])) app = &APPS[i];
    if (!app) { fprintf(stderr, "no app %s\n", argv[1]); return 2; }
    secs = atof(argv[2]); out = argv[3]; flip = getenv("FLIP") != NULL; frame_detail_off = getenv("NO_DETAIL") != NULL; frame_cards_off = getenv("NO_CARDS") != NULL;   /* (NO_DETAIL: as the log's "detail off") */
    void *all = NULL; long n = 0;
    FILE *f = argc > 4 ? fopen(argv[4], "rb") : NULL;
    if (f) { fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); all = malloc((size_t)n); fread(all, 1, (size_t)n, f); fclose(f); }
    assets_init(all, (size_t)n);
    fb[0] = calloc(PANEL_W * PANEL_H, 2); fb[1] = calloc(PANEL_W * PANEL_H, 2);
    frame_init(calloc(SCENE_W * SCENE_H, 2), calloc(SCENE_W * SCENE_H, 2));
    touches();
    k_device_more = (kpage){ "WiFi", wifi_label, wifi_page };
    remote_begin();
    frame_fine_pages();
    if (update_unfinished()) update_finish_page(k_fine(), k_fine_show);
    const int r = app->main();
    fprintf(stderr, "%s: it stopped (%d)\n", app->id, r);
    return 1;
}
