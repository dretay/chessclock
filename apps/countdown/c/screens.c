/* The screens: see screens.h. The arithmetic is done as the Python does it (doubles, in the same order; Python's
 * rounding: half to even; its float // and %; its sum(), compensated), so the pictures come out the same. */
#include "screens.h"
/* (no fused multiply-adds here: Python rounds every step, and so must this to land on the same pixels) */
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(__GNUC__)
#pragma GCC optimize("fp-contract=off")
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cd_port.h"
#include "kit_port.h"
#include "ui.h"
#include "vacfx.h"

#define W UI_W
#define H UI_H
static double pymod(double a, double b) { double m = fmod(a, b); if (m) { if ((b < 0) != (m < 0)) m += b; } else m = copysign(0.0, b); return m; }
static double pyfloordiv(double a, double b)
{
    double m = fmod(a, b), div = (a - m) / b;
    if (m && ((b < 0) != (m < 0))) div -= 1.0;
    if (div) { double f = floor(div); if (div - f > 0.5) f += 1.0; return f; }
    return copysign(0.0, a / b);
}
static long pyround(double v) { return (long)nearbyint(v); }          /* round(): half to even */
static double radians(double d) { return d * (M_PI / 180.0); }
static double degrees(double r) { return r * (180.0 / M_PI); }
typedef struct { double f, c; } psum;                                   /* sum() of floats (Python 3.12 on) */
static void psum_add(psum *s, double x)
{
    const double t = s->f + x;
    if (fabs(s->f) >= fabs(x)) s->c += (s->f - t) + x; else s->c += (x - t) + s->f;
    s->f = t;
}
static double psum_get(const psum *s) { return s->c && isfinite(s->c) ? s->f + s->c : s->f; }

static char *slurp(const char *path) { return cdp_read(path, NULL); }
/* the latest data (the data folder's name), else the app's example (name_example.json); whether it's the example */
typedef struct { char *text; kjson *j; bool example; } loaded;
static loaded load(const char *name)
{
    loaded L = { NULL, NULL, true };
    char path[2][800], stem[64];
    snprintf(stem, sizeof stem, "%.*s", (int)(strrchr(name, '.') - name), name);
    snprintf(path[0], sizeof path[0], "%s/%s", cd.data_dir, name);
    snprintf(path[1], sizeof path[1], "%s/%s_example.json", cd.app_dir, stem);
    for (int i = 0; i < 2; i++) {
        L.text = slurp(path[i]); L.j = L.text ? k_json_parse(L.text) : NULL;
        if (L.j) { L.example = k_json_bool(k_json_get(L.j, "example"), false); return L; }
        free(L.text); L.text = NULL;
    }
    return L;
}
static void unload(loaded *L) { k_json_free(L->j); free(L->text); }
static bool truthy(const kjson *v) { return v && v->type != KJ_NULL && v->type != KJ_FALSE && !(v->type == KJ_NUM && !v->num) && !(v->type == KJ_STR && !*v->str) && !((v->type == KJ_ARR || v->type == KJ_OBJ) && !v->n); }
static bool is_num(const kjson *v) { return v && v->type == KJ_NUM; }
static void num_str(double v, char *out, size_t cap) { if (v == floor(v) && fabs(v) < 1e15) snprintf(out, cap, "%lld", (long long)v); else snprintf(out, cap, "%.17g", v); }
static void replace_all(char *s, size_t cap, const char *from, const char *to)
{
    char out[512]; size_t o = 0, lf = strlen(from), lt = strlen(to);
    for (const char *p = s; *p && o + lt + 1 < sizeof out;) {
        if (!strncmp(p, from, lf)) { memcpy(out + o, to, lt); o += lt; p += lf; } else out[o++] = *p++;
    }
    out[o] = 0; snprintf(s, cap, "%s", out);
}
static int weekday(int y, int m, int d) { const int64_t n = k_days_from_civil(y, m, d); return (int)(((n % 7) + 10) % 7); }   /* Monday 0 */

/* the screen's run: drawn in the dark, faded in, shown for its seconds (until a tap, a hold, the show), faded out */
static bool show_for(double secs, void (*frame)(void *), void *arg)
{
    const double start = cd.now();
    cd.fade(256, frame, arg);
    while (cd.running() && cd.now() - start < secs) {
        if (cd.screen_touch(cd.now())) break;
        if (frame) frame(arg);
        cd.tick(); cd.tick();
    }
    cd.fade(0, frame, arg);
    vfx_ui_close();
    return true;
}

/* ================================================================ the wait times (parks/board.py) */
#define GREEN 0x96CDB2
#define CORAL 0xEC846C
#define ROWS 9
#define COL_W 380
typedef struct { char name[96], plain[96]; double wait; bool has_wait; char status[24]; } ride;
static int ride_order(const ride *a, const ride *b)
{
    const int ua = !(!strcmp(a->status, "OPERATING") && a->has_wait), ub = !(!strcmp(b->status, "OPERATING") && b->has_wait);
    if (ua != ub) return ua - ub;
    const double wa = -(a->has_wait ? a->wait : 0), wb = -(b->has_wait ? b->wait : 0);
    if (wa != wb) return wa < wb ? -1 : 1;
    return strcmp(a->plain, b->plain);
}
static void waits_clock(const char *iso, bool minutes, char *out, size_t cap)   /* "9 AM", "8:00 PM": as written */
{
    const char *t = iso ? strchr(iso, 'T') : NULL; int h, m;
    if (!t || sscanf(t + 1, "%d:%d", &h, &m) != 2) { out[0] = 0; return; }
    if (minutes || m) snprintf(out, cap, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h >= 12 ? "PM" : "AM");
    else snprintf(out, cap, "%d %s", h % 12 ? h % 12 : 12, h >= 12 ? "PM" : "AM");
}
static bool waits_run(const cd_screen *sc)
{
    if (vfx_ui_open(cd.ui_dir, cd.theme_dir) != 0) return false;
    vfx_ui_bg(0, 0, W, H, 256);
    loaded L = load("waits.json");
    char s[300], a[32], b[32];
    ui_plain(k_json_str(k_json_get(L.j, "park"), ""), s, sizeof s); replace_all(s, sizeof s, " Park", "");
    ui_draw("label", *s ? s : "Wait times", 36, 52, GOLD, AL);
    const kjson *hours = k_json_get(L.j, "hours");
    const char *h0 = k_json_str(k_json_at(hours, 0), NULL), *h1 = k_json_str(k_json_at(hours, 1), NULL);
    if (truthy(hours) && h0 && *h0 && h1 && *h1) {
        waits_clock(h0, false, a, sizeof a); waits_clock(h1, false, b, sizeof b);
        snprintf(s, sizeof s, "Open %s to %s", a, b); ui_draw("small", s, W - 28, 34, IVORY, AR);
    }
    const double updated = k_json_num(k_json_get(L.j, "updated"), 0);
    if (L.example) ui_draw("small", "Example wait times", W - 28, 58, GOLD, AR);
    else if (updated) {
        const double age = fmax(0.0, kp_utc() - updated) / 60;
        if (age < 2) snprintf(s, sizeof s, "Wait times just in");
        else if (age < 120) snprintf(s, sizeof s, "Wait times from %d min ago", (int)age);
        else snprintf(s, sizeof s, "Wait times from %d h ago", (int)(age / 60));
        ui_draw("small", s, W - 28, 58, DIM, AR);
    }
    const int x0 = 20, y0 = 76, x1 = 780, y1 = 430;
    vfx_ui_round(x0, y0, x1, y1, 16, PANEL_FILL, PANEL_ALPHA, WHITE, PANEL_LINE_ALPHA);
    /* the rides: the ones picked in Settings (RIDES), else every one with a wait; longest first */
    const char *picked = k_conf_get(cd.conf, "RIDES", "");
    bool any_picked = false;
    for (const char *p = picked; *p; p++) if (*p != '|' && *p != ' ') any_picked = true;
    ride *rides = malloc(200 * sizeof *rides); int n = 0;  /* (only while it's drawn: 46 KB) */
    if (!rides) { unload(&L); vfx_ui_close(); return false; }
    const kjson *all = k_json_get(L.j, "rides");
    for (int i = 0; i < k_json_len(all) && n < 200; i++) {
        const kjson *r = k_json_at(all, i); ride *x = &rides[n];
        snprintf(x->name, sizeof x->name, "%s", k_json_str(k_json_get(r, "name"), ""));
        ui_plain(x->name, x->plain, sizeof x->plain);
        const kjson *w = k_json_get(r, "wait"); x->has_wait = is_num(w); x->wait = x->has_wait ? w->num : 0;
        snprintf(x->status, sizeof x->status, "%s", k_json_str(k_json_get(r, "status"), ""));
        bool keep;
        if (any_picked) {
            keep = false;
            for (const char *p = picked; *p && !keep;) {
                const char *bar = strchr(p, '|'); const size_t len = bar ? (size_t)(bar - p) : strlen(p);
                char one[200], pl[200]; snprintf(one, sizeof one, "%.*s", (int)len, p); ui_plain(one, pl, sizeof pl);
                if (one[strspn(one, " ")] && !strcmp(pl, x->plain)) keep = true;
                p += len + (bar ? 1 : 0);
            }
        } else keep = x->has_wait && (!strcmp(x->status, "OPERATING") || !strcmp(x->status, "DOWN"));
        if (keep) n++;
    }
    for (int i = 1; i < n; i++) {                                       /* (stable, as Python's sorted) */
        ride t = rides[i]; int j = i;
        while (j > 0 && ride_order(&rides[j - 1], &t) > 0) { rides[j] = rides[j - 1]; j--; }
        rides[j] = t;
    }
    printf("board: %d rides%s\n", n, L.example ? " (example)" : "");
    bool open = false;
    for (int i = 0; i < n; i++) if (!strcmp(rides[i].status, "OPERATING")) open = true;
    if (!open && !any_picked) {                                         /* nothing open: the park's closed */
        ui_draw("label", k_json_len(all) ? "The park is closed" : "No wait times yet", W / 2, (y0 + y1) / 2 - 4, IVORY, AM);
        if (truthy(hours) && h0 && *h0) { waits_clock(h0, false, a, sizeof a); snprintf(s, sizeof s, "Opens at %s", a); ui_draw("small", s, W / 2, (y0 + y1) / 2 + 30, DIM, AM); }
    }
    const kjson *shorts = k_json_get(cd.meta, "short_names");
    for (int i = 0; i < n && i < 2 * ROWS; i++) {
        const ride *r = &rides[i]; const int c = i / ROWS, row = i % ROWS, cx = x0 + c * COL_W, y = y0 + 34 + row * 37;
        if (row) vfx_ui_line((cx + 20) * 16, (y - 25) * 16, (cx + COL_W - 20) * 16, (y - 25) * 16, 16, 0x3C445C, 160);
        const int right = cx + COL_W - 22; int room;
        const bool up = !strcmp(r->status, "OPERATING");
        if (up && r->has_wait) {
            char ws[32]; num_str(r->wait, ws, sizeof ws);
            const int mw = ui_width("small", "min", true);
            ui_draw("small", "min", right, y, DIM, AR);
            ui_draw("label", ws, right - mw - 8, y + 2, r->wait <= 15 ? GREEN : r->wait <= 40 ? GOLD : CORAL, AR);
            room = COL_W - 44 - mw - 8 - ui_width("label", ws, true) - 14;
        } else {
            const char *word = !strcmp(r->status, "DOWN") ? "Down" : !strcmp(r->status, "CLOSED") ? "Closed" : !strcmp(r->status, "REFURBISHMENT") ? "Refurbishing" : "No wait";
            const int ww = ui_draw("small", word, right, y, !strcmp(r->status, "DOWN") ? CORAL : DIM, AR);
            room = COL_W - 44 - ww - 14;
        }
        /* its name: the one people use (app.json "short_names", keyed by plain names), quotes off */
        const char *nm = r->plain;
        for (const kjson *k = shorts && shorts->type == KJ_OBJ ? shorts->kid : NULL; k; k = k->next) {
            char pk[200]; ui_plain(k->key, pk, sizeof pk);
            if (!strcmp(pk, r->plain)) nm = k_json_str(k, r->plain);
        }
        char name[200]; snprintf(name, sizeof name, "%s", nm);
        char *p = name; size_t len = strlen(p);
        while (*p == '"') p++, len--;
        while (len && p[len - 1] == '"') p[--len] = 0;
        char fitted[200]; ui_fit("small", p, room, fitted, sizeof fitted, NULL);
        ui_draw("small", fitted, cx + 24, y, up ? IVORY : DIM, AL);
    }
    ui_draw("small", "Wait times: ThemeParks.wiki", W - 24, 462, DIM, AR);
    vfx_ui_flush();
    free(rides);
    unload(&L);
    return show_for(sc->secs, NULL, NULL);
}

/* ================================================================ the weather (weather/screen.py) */
#define RAIN 0x78BEFF
#define SUN 0xFFCE5A
#define CLOUD 0xE2E6EC
#define DARKC 0x969CAA
#define SNOWC 0xF0F6FF
static const char *const DAY_NAMES[7] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
static int code_of(const kjson *v) { return v && v->type == KJ_NUM && v->num == floor(v->num) ? (int)v->num : -1; }   /* (an int, as Python's isinstance) */
static const char *words(int c)
{
    if (c == 0) return "Clear";
    if (c == 1) return "Mostly clear";
    if (c == 2) return "Partly cloudy";
    if (c == 3) return "Cloudy";
    if (c == 45 || c == 48) return "Fog";
    if (c >= 51 && c <= 57) return "Drizzle";
    if (c >= 61 && c <= 67) return "Rain";
    if (c >= 71 && c <= 77) return "Snow";
    if (c >= 80 && c <= 82) return "Showers";
    if (c == 85 || c == 86) return "Snow showers";
    if (c >= 95 && c <= 99) return "Thunderstorms";
    return "";
}
enum { K_SUN, K_PART, K_CLOUD, K_FOG, K_RAIN, K_SNOW, K_STORM };
static int kind(int c)
{
    if (c == 0 || c == 1) return K_SUN;
    if (c == 2) return K_PART;
    if (c == 3) return K_CLOUD;
    if (c == 45 || c == 48) return K_FOG;
    if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return K_RAIN;
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) return K_SNOW;
    if (c >= 95 && c <= 99) return K_STORM;
    return K_CLOUD;
}
static double orz(const kjson *d, const char *k) { const kjson *v = k_json_get(d, k); return is_num(v) ? v->num : 0; }   /* d.get(k) or 0 */
static int wet(const kjson *d)                     /* 2 snow, 1 rain, 0 neither */
{
    const double snow = orz(d, "snow"), precip = orz(d, "precip"), chance = orz(d, "rain"); const int k = kind(code_of(k_json_get(d, "code")));
    if (snow > 0 || (k == K_SNOW && chance >= 30)) return 2;
    if (((k == K_RAIN || k == K_STORM) && chance >= 30) || chance >= 40 || precip >= 0.1) return 1;
    return 0;
}
static void deg(const kjson *v, char *out, size_t cap) { if (!is_num(v)) snprintf(out, cap, "\xE2\x80\x93"); else snprintf(out, cap, "%ld", pyround(v->num)); }
static void wclock(const char *iso, char *out, size_t cap)
{
    const char *t = iso ? strchr(iso, 'T') : NULL; int h, m;
    if (!t || sscanf(t + 1, "%d:%d", &h, &m) != 2) { out[0] = 0; return; }
    snprintf(out, cap, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h >= 12 ? "PM" : "AM");
}
static bool date_of(const kjson *d, int *y, int *m, int *dd) { const char *s = k_json_str(k_json_get(d, "date"), NULL); return s && sscanf(s, "%d-%d-%d", y, m, dd) == 3; }
static void day_name(int y, int m, int d, int i, char *out, size_t cap)
{
    if (i >= 7) snprintf(out, cap, "%s %d", DAY_NAMES[weekday(y, m, d)], d); else snprintf(out, cap, "%s", DAY_NAMES[weekday(y, m, d)]);
}

static void disc(double cx, double cy, double r, int colour, int alpha) { vfx_ui_round((int)(cx - r), (int)(cy - r), (int)(cx + r), (int)(cy + r), (int)r, colour, alpha, 0, 0); }
static void wline(double ax, double ay, double bx, double by, double w, int colour, int alpha) { vfx_ui_line((int)(ax * 16), (int)(ay * 16), (int)(bx * 16), (int)(by * 16), (int)(w * 16), colour, alpha); }
static void sun(double cx, double cy, double s)
{
    for (int k = 0; k < 8; k++) {
        const double a = k * M_PI / 4;
        wline(cx + cos(a) * s * 0.62, cy + sin(a) * s * 0.62, cx + cos(a) * s * 0.9, cy + sin(a) * s * 0.9, fmax(1.5, s * 0.09), SUN, 255);
    }
    disc(cx, cy, s * 0.45, SUN, 255);
}
static void cloud(double cx, double cy, double s, int colour)
{
    disc(cx - s * 0.45, cy + s * 0.05, s * 0.38, colour, 255);
    disc(cx + s * 0.05, cy - s * 0.18, s * 0.5, colour, 255);
    disc(cx + s * 0.5, cy + s * 0.08, s * 0.34, colour, 255);
    vfx_ui_round((int)(cx - s * 0.82), (int)(cy + s * 0.02), (int)(cx + s * 0.84), (int)(cy + s * 0.42), (int)(s * 0.2), colour, 255, 0, 0);
}
static double max2(double a, double b) { return a >= b ? a : b; }   /* (Python's max(2, x): the first if not less) */
static void picture(int code, double cx, double cy, double s)
{
    const int k = kind(code);
    if (k == K_SUN) sun(cx, cy, s);
    else if (k == K_PART) { sun(cx + s * 0.35, cy - s * 0.3, s * 0.75); cloud(cx - s * 0.1, cy + s * 0.15, s * 0.8, CLOUD); }
    else if (k == K_CLOUD) cloud(cx, cy, s * 0.95, CLOUD);
    else if (k == K_FOG) {
        const double ws[3] = { 0.9, 0.7, 0.85 };
        for (int i = 0; i < 3; i++) {
            const double y = cy - s * 0.4 + i * s * 0.4;
            wline(cx - s * ws[i], y, cx + s * ws[i], y, max2(2, s * 0.14), CLOUD, 220);
        }
    } else {
        cloud(cx, cy - s * 0.25, s * 0.85, k == K_STORM ? DARKC : CLOUD);
        if (k == K_RAIN)
            for (int i = -1; i <= 1; i++) { const double x = cx + i * s * 0.42; wline(x, cy + s * 0.35, x - s * 0.15, cy + s * 0.75, fmax(1.5, s * 0.09), RAIN, 255); }
        else if (k == K_SNOW)
            for (int i = -1; i <= 1; i++) disc(cx + i * s * 0.42, cy + s * 0.52 + (i == 0 ? s * 0.12 : 0), max2(2, s * 0.1), SNOWC, 255);
        else {
            const double pts[4][2] = { { cx + s * 0.08, cy + s * 0.25 }, { cx - s * 0.18, cy + s * 0.58 }, { cx + s * 0.1, cy + s * 0.58 }, { cx - s * 0.12, cy + s * 0.92 } };
            for (int i = 0; i < 3; i++) wline(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], max2(2, s * 0.11), SUN, 255);
        }
    }
}
static void wet_days(const kjson *days, int which, char *out, size_t cap)   /* "today, Wed, Fri, +2" */
{
    int found = 0; out[0] = 0;
    for (int i = 0; i < k_json_len(days); i++) {
        const kjson *d = k_json_at(days, i); int y, m, dd;
        if (wet(d) != which) continue;
        char nm[24];
        if (i == 0) snprintf(nm, sizeof nm, "today");
        else if (date_of(d, &y, &m, &dd)) day_name(y, m, dd, i, nm, sizeof nm);
        else continue;
        found++;
        if (found <= 3) { if (found > 1) strncat(out, ", ", cap - strlen(out) - 1); strncat(out, nm, cap - strlen(out) - 1); }
    }
    if (found > 3) { char more[16]; snprintf(more, sizeof more, ", +%d", found - 3); strncat(out, more, cap - strlen(out) - 1); }
}
static bool weather_run(const cd_screen *sc)
{
    if (vfx_ui_open(cd.ui_dir, cd.theme_dir) != 0) return false;
    vfx_ui_bg(0, 0, W, H, 256);
    loaded L = load("weather.json");
    char units[8], s[400], t[400];
    snprintf(units, sizeof units, "\xC2\xB0%s", k_json_str(k_json_get(L.j, "units"), "F"));
    const bool fahrenheit = !strcmp(units, "\xC2\xB0" "F");
    const char *place = k_json_str(k_json_get(L.j, "place"), "");
    if (!*place) place = k_json_str(k_json_get(sc->spec, "place"), "");
    if (!*place) place = "Weather";
    ui_fit("label", place, 560, s, sizeof s, NULL); ui_draw("label", s, 36, 52, GOLD, AL);
    const double updated = k_json_num(k_json_get(L.j, "updated"), 0);
    if (L.example) ui_draw("small", "Example weather", W - 28, 52, GOLD, AR);
    else if (updated) {
        const int mins = (int)fmax(0, (int)((kp_utc() - updated) / 60));
        if (mins < 2) snprintf(s, sizeof s, "Updated just now");
        else if (mins < 120) snprintf(s, sizeof s, "Updated %d min ago", mins);
        else snprintf(s, sizeof s, "Updated %d h ago", mins / 60);
        ui_draw("small", s, W - 28, 52, DIM, AR);
    }
    const kjson *now = k_json_get(L.j, "now"), *days = k_json_get(L.j, "days");
    vfx_ui_round(20, 72, W - 20, 236, 16, 0x080E1E, 190, GOLD, 70);
    picture(code_of(k_json_get(now, "code")), 112, 152, 52);
    deg(k_json_get(now, "temp"), s, sizeof s);
    const int w = ui_draw("value", s, 200, 172, IVORY, AL);
    ui_draw("label", units, 200 + w + 4, 140, IVORY, AL);
    const char *wd = words(code_of(k_json_get(now, "code")));
    ui_draw("label", *wd ? wd : " ", 360, 138, IVORY, AL);
    if (is_num(k_json_get(now, "wind"))) { snprintf(s, sizeof s, "Wind %ld %s", pyround(k_json_get(now, "wind")->num), fahrenheit ? "mph" : "km/h"); ui_draw("small", s, 360, 172, DIM, AL); }
    const int nd = k_json_len(days);
    if (nd) {
        char r[160], sn[160]; wet_days(days, 1, r, sizeof r); wet_days(days, 2, sn, sizeof sn);
        if (*r || *sn) {
            t[0] = 0;
            if (*r) snprintf(t, sizeof t, "Rain: %s", r);
            if (*sn) { size_t o = strlen(t); snprintf(t + o, sizeof t - o, "%sSnow: %s", *r ? " \xC2\xB7 " : "", sn); }
            ui_fit("small", t, W - 380, s, sizeof s, NULL); ui_draw("small", s, 360, 200, GOLD, AL);
        } else { snprintf(s, sizeof s, "No rain or snow in the next %d days", nd); ui_draw("small", s, 360, 200, DIM, AL); }
        const kjson *d0 = k_json_at(days, 0);
        const char *rise = k_json_str(k_json_get(d0, "sunrise"), ""), *set = k_json_str(k_json_get(d0, "sunset"), "");
        if (*rise && *set) {
            char a[24], b[24]; wclock(rise, a, sizeof a); wclock(set, b, sizeof b);
            snprintf(s, sizeof s, "Sunrise %s \xC2\xB7 sunset %s", a, b); ui_draw("small", s, 360, 224, DIM, AL);
        }
    }
    const int shown = nd < 10 ? nd : 10;
    if (shown) {
        const int gap = shown > 7 ? 6 : 8, cw = (W - 40 - gap * (shown - 1)) / shown, s_pic = shown > 7 ? 20 : 24;
        for (int i = 0; i < shown; i++) {
            const kjson *d = k_json_at(days, i);
            const int x0 = 20 + i * (cw + gap), x1 = x0 + cw, cx = (x0 + x1) / 2;
            int y, m, dd; const bool dated = date_of(d, &y, &m, &dd);
            const bool trip = dated && y == cd.trip_y && m == cd.trip_m && dd == cd.trip_d;
            vfx_ui_round(x0, 250, x1, 458, 12, 0x080E1E, 190, GOLD, trip ? 255 : 50);
            if (i == 0) snprintf(s, sizeof s, "Today"); else if (dated) day_name(y, m, dd, i, s, sizeof s); else s[0] = 0;
            ui_draw("small", s, cx, 278, trip ? GOLD : IVORY, AM);
            if (trip) ui_draw("small", "Trip day", cx, 298, GOLD, AM);
            picture(code_of(k_json_get(d, "code")), cx, 334, s_pic);
            deg(k_json_get(d, "hi"), t, sizeof t); snprintf(s, sizeof s, "%s\xC2\xB0", t); ui_draw("label", s, cx, 390, IVORY, AM);
            deg(k_json_get(d, "lo"), t, sizeof t); snprintf(s, sizeof s, "%s\xC2\xB0", t); ui_draw("small", s, cx, 412, DIM, AM);
            const int wt = wet(d);
            if (wt == 2) {
                ui_draw("small", "Snow", cx, 432, SNOWC, AM);
                const double sv = orz(d, "snow");
                if (sv) {
                    if (fahrenheit) { const double r1 = nearbyint(sv * 10) / 10; snprintf(t, sizeof t, "%.1f", r1); size_t L2 = strlen(t); if (L2 > 2 && !strcmp(t + L2 - 2, ".0")) t[L2 - 2] = 0; snprintf(s, sizeof s, "%s in", t); }
                    else snprintf(s, sizeof s, "%ld cm", pyround(sv));
                    ui_draw("small", s, cx, 448, SNOWC, AM);
                }
            } else if (wt == 1 || orz(d, "rain") >= 20) {
                ui_draw("small", "Rain", cx, 432, RAIN, AM);
                snprintf(s, sizeof s, "%d%%", (int)orz(d, "rain")); ui_draw("small", s, cx, 448, RAIN, AM);
            }
        }
    } else ui_draw("label", "No forecast yet", W / 2, 340, DIM, AM);
    ui_draw("small", "Weather: Open-Meteo", W - 24, 476, DIM, AR);
    vfx_ui_flush();
    unload(&L);
    return show_for(sc->secs, NULL, NULL);
}

/* ================================================================ the fleet map (ships/screen.py) */
#define HALO 0x040A16
#define FUNNEL 0xC82C24
#define CARD_X0 470
#define CARD_X1 788
#define CARD_Y0 12
#define CX 380
#define CY 250
#define MAXPTS 600
#define MAXSHIPS 16
typedef struct { double lat, lon; } ll;
typedef struct {
    char name[48];
    double lat, lon, heading, speed;
    ll trail[MAXPTS], ahead[MAXPTS], ports[64]; int ntrail, nahead, nports;
    bool next_port;
    char where[160], lines[4][200]; int nlines;
} ship;
static ship *ships; static int nships;                 /* (only while the map's up: 340 KB) */

static double nm(double lat1, double lon1, double lat2, double lon2)
{
    const double p1 = radians(lat1), p2 = radians(lat2);
    const double s1 = sin((p2 - p1) / 2), s2 = sin(radians(lon2 - lon1) / 2);
    const double a = s1 * s1 + cos(p1) * cos(p2) * (s2 * s2);
    return 2 * 3440.065 * asin(fmin(1.0, sqrt(a)));
}
static double bearing(ll a, ll b)
{
    const double p1 = radians(a.lat), p2 = radians(b.lat), dl = radians(b.lon - a.lon);
    return pymod(degrees(atan2(sin(dl) * cos(p2), cos(p1) * sin(p2) - sin(p1) * cos(p2) * cos(dl))), 360);
}
static void sclock(const char *hhmm, char *out, size_t cap)              /* "15:00" -> "3:00 PM" */
{
    int h, m; char extra;
    if (!hhmm || sscanf(hhmm, "%d:%d%c", &h, &m, &extra) != 2) { out[0] = 0; return; }
    snprintf(out, cap, "%d:%02d %s", ((h % 12) + 12) % 12 ? ((h % 12) + 12) % 12 : 12, m, h >= 12 ? "PM" : "AM");
}
static void sailing_name(const char *title, char *t, size_t cap)
{
    snprintf(t, cap, "%s", title);
    replace_all(t, cap, ", USA", ""); replace_all(t, cap, ", round-trip from ", " from "); replace_all(t, cap, "round-trip from ", "from ");
    size_t a = strspn(t, " \t\n"), n = strlen(t); while (n > a && strchr(" \t\n", t[n - 1])) n--;
    memmove(t, t + a, n - a); t[n - a] = 0;
    char *from = strstr(t, " from ");
    if (from) {                                                       /* ("Singapore, Singapore": the city once) */
        const char *rest = from + 6, *comma = strchr(rest, ',');
        if (comma) {
            char c1[160], c2[160]; snprintf(c1, sizeof c1, "%.*s", (int)(comma - rest), rest);
            const char *after = comma + 1, *comma2 = strchr(after, ',');
            snprintf(c2, sizeof c2, "%.*s", comma2 ? (int)(comma2 - after) : (int)strlen(after), after);
            char *p1 = c1 + strspn(c1, " "), *p2 = c2 + strspn(c2, " "); size_t l1 = strlen(p1), l2 = strlen(p2);
            while (l1 && p1[l1 - 1] == ' ') p1[--l1] = 0;
            while (l2 && p2[l2 - 1] == ' ') p2[--l2] = 0;
            if (!strcmp(p1, p2)) { char out[400]; snprintf(out, sizeof out, "%.*s from %s", (int)(from - t), t, c1); snprintf(t, cap, "%s", out); }
        }
    }
}
static ll pt(const kjson *p) { return (ll){ k_json_num(k_json_at(p, 0), 0), k_json_num(k_json_at(p, 1), 0) }; }
static ll along(const ll *pts, int n, double f, int *piece)
{
    double lens[MAXPTS]; psum total = { 0, 0 };
    for (int i = 0; i + 1 < n; i++) { lens[i] = nm(pts[i].lat, pts[i].lon, pts[i + 1].lat, pts[i + 1].lon); psum_add(&total, lens[i]); }
    double goal = fmax(0.0, fmin(1.0, f)) * psum_get(&total);
    for (int i = 0; i + 1 < n; i++) {
        const double d = lens[i];
        if (goal <= d || i == n - 2) {
            const double t = d ? goal / d : 0.0;
            *piece = i;
            return (ll){ pts[i].lat + (pts[i + 1].lat - pts[i].lat) * t, pts[i].lon + (pts[i + 1].lon - pts[i].lon) * t };
        }
        goal -= d;
    }
    *piece = 0;
    return pts[0];
}
static bool missing;                                                  /* (a key Python would have raised on) */
static const kjson *need(const kjson *o, const char *k) { const kjson *v = k_json_get(o, k); if (!v) missing = true; return v; }
static double stop_at(const kjson *st, const char *k)
{
    const kjson *v = k_json_get(st, k);
    if (truthy(v)) return k_json_num(v, 0);
    v = k_json_get(st, !strcmp(k, "arrive") ? "depart" : "arrive");
    return truthy(v) ? k_json_num(v, 0) : 0;
}
static void add_legs(ship *s, const kjson *legs, int upto)
{
    for (int i = 0; i < upto && i < k_json_len(legs); i++) {
        const kjson *leg = k_json_at(legs, i);
        for (int j = 0; j < k_json_len(leg) && s->ntrail < MAXPTS; j++) s->trail[s->ntrail++] = pt(k_json_at(leg, j));
    }
}
static void add_ports(ship *s, const kjson *stops, int upto)
{
    for (int i = 0; i < upto && s->nports < 64; i++) { const kjson *st = k_json_at(stops, i); s->ports[s->nports++] = (ll){ k_json_num(need(st, "lat"), 0), k_json_num(need(st, "lon"), 0) }; }
}
static bool make_ship(ship *s, const char *name, const kjson *entry, double now)
{
    memset(s, 0, sizeof *s); missing = false;
    snprintf(s->name, sizeof s->name, "%s", name);
    const kjson *stops = k_json_get(entry, "stops"), *legs = k_json_get(entry, "legs"), *later = k_json_get(entry, "upcoming");
    char title[200], a[24];
    sailing_name(k_json_str(k_json_get(entry, "title"), ""), title, sizeof title);
    const int n = k_json_len(stops);
    if (!n) return false;
    const kjson *first = k_json_at(stops, 0), *last = k_json_at(stops, n - 1);
    if (now < stop_at(first, "depart")) {                              /* not sailed yet: in its home port */
        s->lat = k_json_num(need(first, "lat"), 0); s->lon = k_json_num(need(first, "lon"), 0);
        sclock(k_json_str(need(first, "depart_at"), NULL), a, sizeof a);
        char when[64];
        if (stop_at(first, "depart") - now < 18 * 3600) snprintf(when, sizeof when, "today ");
        else snprintf(when, sizeof when, "%s ", k_json_str(need(first, "day"), ""));
        snprintf(s->where, sizeof s->where, "At %s, sails %s%s", k_json_str(need(first, "name"), ""), when, a);
        if (*title) snprintf(s->lines[s->nlines++], sizeof s->lines[0], "%s", title);
        return !missing;
    }
    if (now >= stop_at(last, "arrive")) {                              /* the sailing's over: back in port */
        s->lat = k_json_num(need(last, "lat"), 0); s->lon = k_json_num(need(last, "lon"), 0);
        add_ports(s, stops, n - 1);
        sclock(k_json_str(need(last, "arrive_at"), NULL), a, sizeof a);
        snprintf(s->where, sizeof s->where, "At %s since %s %s", k_json_str(need(last, "name"), ""), k_json_str(need(last, "day"), ""), a);
        if (truthy(later)) {
            const kjson *nx = k_json_at(later, 0);
            char words[160], out[160] = "", sn[200]; snprintf(words, sizeof words, "%s", k_json_str(k_json_at(nx, 0), ""));
            char *w[16]; int nw = 0;
            for (char *p = strtok(words, " \t\n"); p && nw < 16; p = strtok(NULL, " \t\n")) w[nw++] = p;
            for (int i = nw - 1; i >= 1; i--) { if (i < nw - 1) strcat(out, " "); strcat(out, w[i]); }
            sailing_name(k_json_str(k_json_at(nx, 1), ""), sn, sizeof sn);
            snprintf(s->lines[s->nlines++], sizeof s->lines[0], "Next: %s, %s", out, sn);
        }
        return !missing;
    }
    for (int i = 0; i < n; i++) {
        const kjson *st = k_json_at(stops, i);
        if (stop_at(st, "arrive") <= now && now < stop_at(st, "depart")) {     /* in port */
            s->lat = k_json_num(need(st, "lat"), 0); s->lon = k_json_num(need(st, "lon"), 0);
            add_ports(s, stops, i); add_legs(s, legs, i);
            sclock(k_json_str(need(st, "depart_at"), NULL), a, sizeof a);
            snprintf(s->where, sizeof s->where, "At %s until %s", k_json_str(need(st, "name"), ""), a);
            if (*title) snprintf(s->lines[s->nlines++], sizeof s->lines[0], "%s", title);
            return !missing;
        }
        if (i + 1 < n && stop_at(st, "depart") <= now && now < stop_at(k_json_at(stops, i + 1), "arrive")) {   /* at sea */
            const kjson *b = k_json_at(stops, i + 1);
            static ll route[MAXPTS]; int nr = 0;
            const kjson *leg = i < k_json_len(legs) ? k_json_at(legs, i) : NULL;
            if (k_json_len(leg) >= 2) for (int j = 0; j < k_json_len(leg) && nr < MAXPTS; j++) route[nr++] = pt(k_json_at(leg, j));
            else { route[0] = (ll){ k_json_num(need(st, "lat"), 0), k_json_num(need(st, "lon"), 0) }; route[1] = (ll){ k_json_num(need(b, "lat"), 0), k_json_num(need(b, "lon"), 0) }; nr = 2; }
            const double t0 = stop_at(st, "depart"), t1 = stop_at(b, "arrive");
            const double f = (now - t0) / fmax(1, t1 - t0);
            int k; const ll here = along(route, nr, f, &k);
            s->lat = here.lat; s->lon = here.lon;
            s->heading = bearing(route[k], route[k + 1]);
            psum len = { 0, 0 };
            for (int j = 0; j + 1 < nr; j++) psum_add(&len, nm(route[j].lat, route[j].lon, route[j + 1].lat, route[j + 1].lon));
            const double length = psum_get(&len);
            s->speed = length / fmax(0.1, (t1 - t0) / 3600);
            add_legs(s, legs, i);
            for (int j = 0; j <= k && s->ntrail < MAXPTS; j++) s->trail[s->ntrail++] = route[j];
            for (int j = k + 1; j < nr && s->nahead < MAXPTS; j++) s->ahead[s->nahead++] = route[j];
            add_ports(s, stops, i + 1);
            s->next_port = true; (void)need(b, "name");
            const double togo = length * (1 - f);
            snprintf(s->where, sizeof s->where, "At sea, bound for %s", k_json_str(need(b, "name"), ""));
            if (truthy(k_json_get(b, "arrive_at"))) { sclock(k_json_str(k_json_get(b, "arrive_at"), NULL), a, sizeof a); snprintf(s->lines[s->nlines++], sizeof s->lines[0], "Arriving %s %s", k_json_str(need(b, "day"), ""), a); }
            if (togo >= 1) snprintf(s->lines[s->nlines++], sizeof s->lines[0], "%.0f nm to go", togo);
            if (*title) snprintf(s->lines[s->nlines++], sizeof s->lines[0], "%s", title);
            return !missing;
        }
    }
    return false;
}

/* the map's imagery and where it is */
static kjson *mapj; static char *map_text, map_dir[700];
static int T, WW, WH, cols, rows;
static double K, merc_top, ox, oy;
static char follow[64], mine[64], credit[128];
static double merc(double lat) { return log(tan(M_PI / 4 + radians(fmax(-85.0, fmin(85.0, lat))) / 2)); }
static void world(double lat, double lon, double *wx, double *wy) { *wx = (lon + 180) / 360 * WW; *wy = (merc_top - merc(lat)) * K; }
static void scr(double wx, double wy, double *x, double *y)
{
    double v = wx - ox;
    while (v < CX - WW / 2.0) v += WW;
    while (v > CX + WW / 2.0) v -= WW;
    *x = v; *y = wy - oy;
}
static void proj(double lat, double lon, double *x, double *y) { double wx, wy; world(lat, lon, &wx, &wy); scr(wx, wy, x, y); }
static bool on_screen(double x, double y) { return 6 < x && x < W - 6 && 6 < y && y < H - 26; }

static void dms(double v, const char *pos, const char *neg, char *out, size_t cap)
{
    const char *h = v >= 0 ? pos : neg; v = fabs(v); long d = (long)v; long m = pyround((v - d) * 60);
    if (m == 60) { d++; m = 0; }
    snprintf(out, cap, "%ld\xC2\xB0%02ld\xE2\x80\xB2%s", d, m, h);
}
/* text with a dark halo, so it reads over the imagery; its width */
static int mtext(const char *font, const char *s, int x, int base, int color, bool halo)
{
    int ids[200], xs[200], n = 0, w;
    int k = ui_sid(font, s, -1);
    if (k >= 0) { ids[0] = k; xs[0] = x; n = 1; w = vfx_ui_metric(k, 4); }
    else {
        int xx = x;
        for (const char *p = s; *p && n < 200; p += ui_u8len(p)) {
            int kk = ui_sid(font, p, ui_u8len(p)); if (kk < 0) kk = ui_sid(font, "?", -1);
            ids[n] = kk; xs[n++] = xx; xx += vfx_ui_metric(kk, 4);
        }
        w = xx - x;
    }
    if (halo) {
        static const int off[6][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { -1, -1 }, { 1, 1 } };
        for (int o = 0; o < 6; o++) for (int i = 0; i < n; i++) vfx_ui_text(ids[i], xs[i] + off[o][0], base + off[o][1], HALO, 150);
    }
    for (int i = 0; i < n; i++) vfx_ui_text(ids[i], xs[i], base, color, 255);
    return w;
}

static void load_world(double cx, double cy, const char *layer)
{
    ox = cx - CX; oy = fmax(0, fmin(WH - H, cy - CY));
    const kjson *layers = k_json_get(mapj, "layers"), *info = k_json_get(layers, layer);
    if (!truthy(info)) info = layers ? layers->kid : NULL;
    const kjson *flat = k_json_get(info, "flat"), *sea = k_json_get(info, "sea");
    const int sea_rgb = ((int)k_json_num(k_json_at(sea, 0), 0) << 16) | ((int)k_json_num(k_json_at(sea, 1), 0) << 8) | (int)k_json_num(k_json_at(sea, 2), 0);
    vfx_ui_bg_fill(0, 0, W, H, sea_rgb);
    char dir[800]; snprintf(dir, sizeof dir, "%s/tiles/%s", map_dir, layer);
    for (long ty = (long)pyfloordiv(oy, T); ty < (long)pyfloordiv(oy + H - 1, T) + 1; ty++) {
        if (!(0 <= ty && ty < rows)) continue;
        for (long tx = (long)floor(ox / T); tx < (long)floor((ox + W - 1) / T) + 1; tx++) {
            char key[32], file[900]; snprintf(key, sizeof key, "%ld_%ld", ((tx % cols) + cols) % cols, ty);
            const int x = (int)pyround(tx * T - ox), y = (int)pyround(ty * T - oy);
            const kjson *f = k_json_get(flat, key);
            snprintf(file, sizeof file, "%s/%s.rgb.gz", dir, key);
            if (f) vfx_ui_bg_fill(x, y, x + T, y + T, ((int)k_json_num(k_json_at(f, 0), 0) << 16) | ((int)k_json_num(k_json_at(f, 1), 0) << 8) | (int)k_json_num(k_json_at(f, 2), 0));
            else if (cdp_exists(file)) { snprintf(file, sizeof file, "%s.rgb.gz", key); vfx_ui_bg_tile(dir, file, x, y, T, T); }
        }
    }
    vfx_ui_bg_band(H - 64, H, HALO, 0, 150);
    snprintf(credit, sizeof credit, "%s", k_json_str(k_json_get(info, "credit"), ""));
}

static void polyline(const double (*p)[2], int n, int width, int color, int alpha, const int *dash)
{
    double carry = 0.0;
    for (int i = 0; i + 1 < n; i++) {
        const double ax = p[i][0], ay = p[i][1], bx = p[i + 1][0], by = p[i + 1][1], dist = hypot(bx - ax, by - ay);
        if (!dash) { vfx_ui_line((int)(ax * 16), (int)(ay * 16), (int)(bx * 16), (int)(by * 16), width, color, alpha); continue; }
        if (dist < 0.5) continue;
        const double ux = (bx - ax) / dist, uy = (by - ay) / dist; double d = carry;
        while (d < dist) {
            const double e = fmin(d + dash[0], dist);
            vfx_ui_line((int)((ax + ux * d) * 16), (int)((ay + uy * d) * 16), (int)((ax + ux * e) * 16), (int)((ay + uy * e) * 16), width, color, alpha);
            d += dash[0] + dash[1];
        }
        carry = d - dist;
    }
}
static void trail_and_route(const ship *s)
{
    static double past[MAXPTS + 1][2]; int n = 0;
    double x, y; proj(s->lat, s->lon, &x, &y);
    for (int i = 0; i < s->ntrail; i++, n++) proj(s->trail[i].lat, s->trail[i].lon, &past[n][0], &past[n][1]);
    past[n][0] = x; past[n][1] = y; n++;
    if (n > 1) { polyline(past, n, 60, HALO, 70, NULL); polyline(past, n, 26, IVORY, 170, NULL); }
    for (int i = 0; i < s->nports; i++) {
        double px, py; proj(s->ports[i].lat, s->ports[i].lon, &px, &py);
        vfx_ui_line((int)(px * 16), (int)(py * 16), (int)(px * 16), (int)(py * 16), 120, HALO, 150);
        vfx_ui_line((int)(px * 16), (int)(py * 16), (int)(px * 16), (int)(py * 16), 76, IVORY, 230);
    }
    if (s->next_port) {
        n = 0; past[n][0] = x; past[n][1] = y; n++;
        for (int i = 0; i < s->nahead && n < MAXPTS; i++, n++) proj(s->ahead[i].lat, s->ahead[i].lon, &past[n][0], &past[n][1]);
        if (hypot(past[n - 1][0] - x, past[n - 1][1] - y) > 30) {
            static const int dash[2] = { 9, 7 };
            polyline(past, n, 56, HALO, 90, dash); polyline(past, n, 30, GOLD, 210, dash);
            vfx_ui_ring((int)(past[n - 1][0] * 16), (int)(past[n - 1][1] * 16), 7 * 16, 30, GOLD, 220);
        }
    }
}

typedef struct { int x0, y0, x1, y1; } ibox;
typedef struct { double x0, y0, x1, y1, weight; } taken_t;
typedef struct { const ship *s; double x, y; bool mine; char shortn[48]; int lx, base; ibox box; bool far; } item;
static item items[MAXSHIPS]; static int nitems;
static ibox card_box;
static const ship *find(const char *name) { for (int i = 0; i < nships; i++) if (!strcmp(ships[i].name, name)) return &ships[i]; return NULL; }

static void draw_card(void)
{
    const ship *s = find(follow);
    char lines[8][200]; int colors[8], n = 0;
    if (!s) { snprintf(lines[0], sizeof lines[0], "No sailing listed for it now"); colors[0] = DIM; n = 1; }
    else {
        char a[48], b[48]; dms(s->lat, "N", "S", a, sizeof a); dms(s->lon, "E", "W", b, sizeof b);
        snprintf(lines[n], sizeof lines[0], "%s   %s", a, b); colors[n++] = IVORY;
        snprintf(lines[n], sizeof lines[0], "%s", s->where); colors[n++] = IVORY;
        for (int i = 0; i < s->nlines && n < 8; i++) { snprintf(lines[n], sizeof lines[0], "%s", s->lines[i]); colors[n++] = DIM; }
    }
    int w = ui_width("label", follow, true);
    for (int i = 0; i < n; i++) {
        char f[200]; ui_fit("small", lines[i], CARD_X1 - CARD_X0 - 32, f, sizeof f, " ,"); snprintf(lines[i], sizeof lines[i], "%s", f);
        const int lw = ui_width("small", lines[i], true); if (lw > w) w = lw;
    }
    w += 32;
    const int x0 = CARD_X1 - w > CARD_X0 ? CARD_X1 - w : CARD_X0, y1 = CARD_Y0 + 50 + 22 * n;
    card_box = (ibox){ x0, CARD_Y0, CARD_X1, y1 };
    vfx_ui_round(x0, CARD_Y0, CARD_X1, y1, 12, 0x060E1E, 225, GOLD, 120);
    mtext("label", follow, x0 + 16, CARD_Y0 + 34, !strcmp(follow, mine) ? GOLD : IVORY, false);
    int y = CARD_Y0 + 58;
    for (int i = 0; i < n; i++) { mtext("small", lines[i], x0 + 16, y, colors[i], false); y += 22; }
}

static void draw_ship(double x, double y, double heading, double speed, bool big, int glow)
{
    const char *size = big ? "l" : "s"; const int k = (int)(pyround(pymod(heading, 360) / 15) % 24);
    if (speed > 0.5) {
        const double hx = sin(radians(heading)), hy = -cos(radians(heading));
        const double back = (big ? 8 : 6) + fmin(26, speed * 1.2);
        vfx_ui_line((int)((x - hx * 6) * 16), (int)((y - hy * 6) * 16), (int)((x - hx * (6 + back)) * 16), (int)((y - hy * (6 + back)) * 16),
                    big ? 40 : 30, 0xDCE8F0, 70);
    }
    char key[32];
    snprintf(key, sizeof key, "boath|%s|%d", size, k); vfx_ui_text(vfx_ui_find(key), (int)x, (int)y, glow >= 0 ? glow : HALO, glow >= 0 ? 170 : 200);
    snprintf(key, sizeof key, "boat|%s|%d", size, k); vfx_ui_text(vfx_ui_find(key), (int)x, (int)y, 0xF6F4EE, 255);
    snprintf(key, sizeof key, "boatf|%s|%d", size, k); vfx_ui_text(vfx_ui_find(key), (int)x, (int)y, FUNNEL, 255);
}
static ibox tag_box(double lx, double base, int w) { const int x = (int)lx, b = (int)base; return (ibox){ x - 8, b - 17, x + w + 8, b + 6 }; }
static void place_label(double x, double y, int w, const taken_t *taken, int nt, item *it)
{
    const double spots[12][2] = { { 16, 6 }, { -16 - w, 6 }, { -w / 2.0, -16 }, { -w / 2.0, 30 }, { 14, -12 }, { -14 - w, -12 }, { 14, 24 }, { -14 - w, 24 },
                                  { 20, -30 }, { -20 - w, -30 }, { 20, 42 }, { -20 - w, 42 } };
    bool found = false; double best = 0;
    for (int i = 0; i < 12; i++) {
        const double lx = x + spots[i][0], base = y + spots[i][1]; const ibox box = tag_box(lx, base, w);
        if (box.x0 < 4 || box.x1 > W - 4 || box.y0 < 4 || box.y1 > H - 28) continue;
        double cost = i * 2;
        for (int j = 0; j < nt; j++) {
            const taken_t *b = &taken[j];
            const double ox_ = fmin(box.x1, b->x1) - fmax(box.x0, b->x0), oy_ = fmin(box.y1, b->y1) - fmax(box.y0, b->y0);
            if (ox_ > 0 && oy_ > 0) cost += ox_ * oy_ * b->weight;
        }
        if (!found || cost < best) { found = true; best = cost; it->lx = (int)lx; it->base = (int)base; it->box = box; it->far = i >= 8; }
    }
    if (!found) { it->lx = (int)(x + 16); it->base = (int)(y + 6); it->box = tag_box(it->lx, it->base, w); it->far = false; }
}
static double pmin(double a, double b) { return b < a ? b : a; }       /* (Python's min/max: the first on a tie) */
static double pmax(double a, double b) { return b > a ? b : a; }
static void draw_item(const item *it)
{
    const bool fol = !strcmp(it->s->name, follow);
    if (it->far) {
        const double tx = pmin(pmax(it->x, it->box.x0), it->box.x1), ty = pmin(pmax(it->y, it->box.y0), it->box.y1);
        vfx_ui_line((int)(it->x * 16), (int)(it->y * 16), (int)(tx * 16), (int)(ty * 16), 16, IVORY, 120);
    }
    draw_ship(it->x, it->y, it->s->heading, it->s->speed, fol, fol ? GOLD : -1);
    if (!fol) {
        vfx_ui_round(it->box.x0, it->box.y0, it->box.x1, it->box.y1, 8, 0x060E1E, 215, IVORY, 90);
        mtext("ship", it->shortn, it->lx, it->base, IVORY, false);
    }
}
static void map_draw(bool example, const char *layer)
{
    const ship *s = find(follow);
    double cx, cy;
    if (s) world(s->lat, s->lon, &cx, &cy); else world(26.5, -79.0, &cx, &cy);   /* (no position: Florida) */
    load_world(cx, cy, layer);
    vfx_ui_bg(0, 0, W, H, 256);
    if (s) { trail_and_route(s); vfx_ui_bake(); }
    nitems = 0;
    draw_card();
    static taken_t taken[200]; int nt = 0;
    taken[nt++] = (taken_t){ card_box.x0, card_box.y0, card_box.x1, card_box.y1, 50 };
    const kjson *labels = k_json_get(mapj, "port_labels");
    for (int i = 0; i < k_json_len(labels) && nt < 150; i++) {
        const kjson *b = k_json_at(labels, i); double x0, y0;
        const double b0 = k_json_num(k_json_at(b, 0), 0), b1 = k_json_num(k_json_at(b, 1), 0), b2 = k_json_num(k_json_at(b, 2), 0), b3 = k_json_num(k_json_at(b, 3), 0);
        scr(b0, b1, &x0, &y0);
        taken[nt++] = (taken_t){ x0, y0, x0 + (b2 - b0), y0 + (b3 - b1), 3 };
    }
    item here[MAXSHIPS]; int nh = 0;
    for (int i = 0; i < nships; i++) {
        double x, y; proj(ships[i].lat, ships[i].lon, &x, &y);
        const ibox cb = card_box; const bool fol = !strcmp(ships[i].name, follow);
        const bool under = cb.x0 - 12 < x && x < cb.x1 + 12 && cb.y0 - 12 < y && y < cb.y1 + 12 && !fol;
        if (on_screen(x, y) && !under) {
            here[nh] = (item){ .s = &ships[i], .x = x, .y = y }; nh++;
            const double r = fol ? 14 : 10;
            taken[nt++] = (taken_t){ x - r, y - r, x + r, y + r, 8 };
        }
    }
    item sorted[MAXSHIPS]; int ns;
    /* (Python's key: (not followed, not mine): (F,F) < (F,T) < (T,F) < (T,T)) */
    ns = 0;
    const int order[4][2] = { { 1, 1 }, { 1, 0 }, { 0, 1 }, { 0, 0 } };
    for (int o = 0; o < 4; o++)
        for (int i = 0; i < nh; i++)
            if ((!strcmp(here[i].s->name, follow)) == order[o][0] && (!strcmp(here[i].s->name, mine)) == order[o][1]) sorted[ns++] = here[i];
    for (int i = 0; i < ns; i++) {
        item *it = &sorted[i];
        snprintf(it->shortn, sizeof it->shortn, "%s", it->s->name); replace_all(it->shortn, sizeof it->shortn, "Disney ", "");
        it->mine = !strcmp(it->s->name, mine);
        if (!strcmp(it->s->name, follow)) { it->lx = it->base = 0; it->box = (ibox){ (int)it->x - 14, (int)it->y - 14, (int)it->x + 14, (int)it->y + 14 }; it->far = false; }
        else {
            place_label(it->x, it->y, ui_width("ship", it->shortn, true), taken, nt, it);
            taken[nt++] = (taken_t){ it->box.x0, it->box.y0, it->box.x1, it->box.y1, 4 };
        }
        items[nitems++] = *it;
    }
    for (int i = nitems - 1; i >= 0; i--) draw_item(&items[i]);              /* the followed ship last, on top */
    draw_card();
    const kjson *r = k_json_get(mapj, "region");
    if (s && k_json_len(r) == 4) {
        const double r0 = k_json_num(k_json_at(r, 0), 0), r1 = k_json_num(k_json_at(r, 1), 0), r2 = k_json_num(k_json_at(r, 2), 0), r3 = k_json_num(k_json_at(r, 3), 0);
        if (!(r0 + 4 < s->lon && s->lon < r2 - 4 && r1 + 2 < s->lat && s->lat < r3 - 2))
            mtext("small", "Beyond the Caribbean map", W / 2 - ui_width("small", "Beyond the Caribbean map", true) / 2, 300, IVORY, true);
    }
    if (example) mtext("small", "Example schedules", 24, 466, GOLD, true);
    if (*credit) {
        char key[160]; snprintf(key, sizeof key, "tiny|%s", credit);
        const int k = vfx_ui_find(key);
        if (k >= 0) vfx_ui_text(k, W - 12 - vfx_ui_metric(k, 4), 468, 0x969CA6, 255);
    }
    vfx_ui_flush();
}
static void pulse(void *arg)
{
    const double phase = pymod(cd.now() - *(double *)arg, 2.0) / 2.0;
    const item *it = NULL;
    for (int i = 0; i < nitems; i++) if (!strcmp(items[i].s->name, follow)) { it = &items[i]; break; }
    if (!it) return;                                                    /* (no position: just the card) */
    const double x = it->x, y = it->y; const int R = 34;
    const ibox box = { (int)(x - R - 2), (int)(y - R - 2), (int)(x + R + 3), (int)(y + R + 3) };
    vfx_ui_bg(box.x0, box.y0, box.x1, box.y1, 256);
    for (int i = 0; i < nitems; i++) {
        const item *o = &items[i]; const ibox b = o->box;
        if (o != it && (!(b.x1 < box.x0 || b.x0 > box.x1 || b.y1 < box.y0 || b.y0 > box.y1) || (fabs(o->x - x) < R + 14 && fabs(o->y - y) < R + 14))) draw_item(o);
    }
    const double r = 12 + 20 * phase; const int a = (int)(220 * pow(1 - phase, 1.5));
    if (a > 4) vfx_ui_ring((int)(x * 16), (int)(y * 16), (int)(r * 16), 26, GOLD, a);
    draw_item(it);
    const ibox cb = card_box;
    if (!(box.x1 < cb.x0 || box.x0 > cb.x1 || box.y1 < cb.y0 || box.y0 > cb.y1)) draw_card();
    vfx_ui_flush();
}
static bool map_run(const cd_screen *sc)
{
    const char *md = getenv("VACATION_MAP_DIR");
    if (md && *md) snprintf(map_dir, sizeof map_dir, "%s", md); else snprintf(map_dir, sizeof map_dir, "%s/map", cd.app_dir);
    char path[900]; snprintf(path, sizeof path, "%s/map.json", map_dir);
    map_text = slurp(path); mapj = map_text ? k_json_parse(map_text) : NULL;
    if (!mapj) { printf("map: no map.json in %s\n", map_dir); free(map_text); return false; }
    T = (int)k_json_num(k_json_get(mapj, "tile"), 256); cols = (int)k_json_num(k_json_get(mapj, "cols"), 1); rows = (int)k_json_num(k_json_get(mapj, "rows"), 1);
    WW = T * cols; WH = T * rows; K = WW / (2 * M_PI); merc_top = merc(k_json_num(k_json_get(mapj, "lat_top"), 0));
    snprintf(mine, sizeof mine, "%s", k_conf_get(cd.conf, "SHIP", "Disney Dream"));
    const char *f = k_conf_get(cd.conf, "MAP_SHIP", ""); if (!*f) f = mine;
    snprintf(follow, sizeof follow, "%s%s", strncmp(f, "Disney ", 7) ? "Disney " : "", f);
    /* where each ship is now, by its schedule (the example's times moved to now) */
    char live[800]; const char *vs = getenv("VACATION_SCHEDULE");
    if (vs && *vs) snprintf(live, sizeof live, "%s", vs); else snprintf(live, sizeof live, "%s/schedule.json", cd.data_dir);
    const bool example = !cdp_exists(live);
    if (example) snprintf(path, sizeof path, "%s/schedule_example.json", cd.app_dir); else snprintf(path, sizeof path, "%s", live);
    const double now = kp_utc();
    char *st = slurp(path); kjson *sj = st ? k_json_parse(st) : NULL;
    nships = 0;
    ships = calloc(MAXSHIPS, sizeof *ships);
    if (!ships) { k_json_free(sj); free(st); k_json_free(mapj); free(map_text); return false; }
    if (sj) {
        const double shift = example ? now - k_json_num(k_json_get(sj, "now"), now) : 0;
        const kjson *all = k_json_get(sj, "ships");
        for (const kjson *e = all && all->type == KJ_OBJ ? all->kid : NULL; e && nships < MAXSHIPS; e = e->next)
            if (make_ship(&ships[nships], e->key, e, now - shift)) nships++;
    }
    k_json_free(sj); free(st);
    if (vfx_ui_open_blank(cd.ui_dir) != 0) { k_json_free(mapj); free(map_text); free(ships); ships = NULL; return false; }
    const double t0 = kp_mono();
    map_draw(example, cd.night > 0.5 ? "night" : "day");
    printf("map: following %s, drawn in %.2f s\n", follow, kp_mono() - t0);
    double start = cd.now();
    const bool shown = show_for(sc->secs, pulse, &start);
    k_json_free(mapj); free(map_text); mapj = NULL; map_text = NULL;
    free(ships); ships = NULL; nships = 0;
    return shown;
}

/* ================================================================ the list */
static const struct { const char *type, *fetch; int every; } TYPES[] = {
    { "waits", "parks/waits.py", 300 }, { "weather", "weather/fetch.py", 3600 }, { "ships", "ships/fetch.py", 1800 } };

int cd_screens(cd_screen *list, int max)
{
    const kjson *all = cdp_screens() ? k_json_get(cd.meta, "screens") : NULL;   /* (none where nothing fetches their data) */
    int n = 0;
    for (int i = 0; i < k_json_len(all) && n < max; i++) {
        const kjson *sp = k_json_at(all, i);
        const char *type = k_json_str(k_json_get(sp, "type"), "");
        int t = -1;
        for (int j = 0; j < 3; j++) if (!strcmp(type, TYPES[j].type)) t = j;
        if (t < 0) { printf("countdown: screen %d (%s) isn't one the C countdown has\n", i + 1, *type ? type : k_json_str(k_json_get(sp, "class"), "?")); continue; }
        const char *en = k_json_str(k_json_get(sp, "enabled"), NULL);
        if (en && *en) { const char *v = k_conf_get(cd.conf, en, "1"); if (!strcmp(v, "0") || !*v) continue; }
        const kjson *secs = k_json_get(sp, "secs");
        double s = 60;
        if (is_num(secs)) s = secs->num;
        else if (secs && secs->type == KJ_STR) { char *end; const char *v = k_conf_get(cd.conf, secs->str, "60"); s = strtod(v, &end); if (end == v) s = 60; }
        list[n++] = (cd_screen){ t, s, sp, i, TYPES[t].fetch, (int)k_json_num(k_json_get(sp, "every"), TYPES[t].every) };
    }
    return n;
}

bool cd_screen_run(const cd_screen *s)
{
    switch (s->type) {
    case SCREEN_WAITS: return waits_run(s);
    case SCREEN_WEATHER: return weather_run(s);
    default: return map_run(s);
    }
}
