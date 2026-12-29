/* kit: time, randomness, settings files, touch, Settings' pages, the Sun and the Moon (see kit.h). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"

/* ================================================================ time */
double k_sim;                                   /* APP_SIM's seconds (0: real time); set by the platform at start */
static double sim_t, start_wall, start_mono;
static bool started;

static void start(void)
{
    if (started) return;
    started = true;
    const char *now = getenv("APP_NOW");
    start_wall = now && *now ? atof(now) : kp_utc();
    start_mono = kp_mono();
}

double k_now(void) { start(); return k_sim > 0 ? sim_t : kp_mono(); }
double k_wall(void)
{
    start();
    if (k_sim > 0) return start_wall + sim_t;
    const char *now = getenv("APP_NOW");
    if (now && *now) return start_wall + (kp_mono() - start_mono);
    return kp_utc();
}
void k_advance(double dt) { sim_t += dt; }

int64_t k_days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153u * (unsigned)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (unsigned)d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

void k_local(double wall, ktm *t)
{
    double local = wall + kp_utc_offset(wall);
    int64_t days = (int64_t)floor(local / 86400.0);
    double secs = local - (double)days * 86400.0;
    /* civil_from_days (Howard Hinnant) */
    int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int y = (int)(yoe + era * 400);
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    unsigned d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    y += m <= 2;
    t->year = y; t->mon = (int)m; t->mday = (int)d;
    int s = (int)secs;
    t->hour = s / 3600; t->min = s / 60 % 60; t->sec = s % 60;
    t->yday = (int)(days - k_days_from_civil(y, 1, 1));
    t->wday = (int)((days % 7 + 10) % 7);         /* 0 Monday (Python's tm_wday) */
}

/* ================================================================ randomness: SplitMix64 */
void k_seed(krng *r, uint64_t seed) { r->s = seed; }
static uint64_t next64(krng *r)
{
    uint64_t z = (r->s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
uint32_t k_u32(krng *r) { return (uint32_t)(next64(r) >> 32); }
double k_random(krng *r) { return (double)(next64(r) >> 11) * (1.0 / 9007199254740992.0); }
double k_uniform(krng *r, double a, double b) { return a + (b - a) * k_random(r); }
int k_randrange(krng *r, int a, int b) { return b <= a ? a : a + (int)(k_random(r) * (b - a)); }
int k_randint(krng *r, int a, int b) { return k_randrange(r, a, b + 1); }

/* ================================================================ settings files */
#define KCONF_FILE 4096
/* text into the pool: its place (0, an empty string, if it's full) */
static uint16_t conf_text(kconf *c, const char *s)
{
    const size_t n = strlen(s) + 1;
    if (c->used == 0) { c->pool[0] = 0; c->used = 1; }               /* (place 0: "") */
    if ((size_t)c->used + n > sizeof c->pool) return 0;
    memcpy(c->pool + c->used, s, n);
    const uint16_t at = (uint16_t)c->used; c->used += (int)n;
    return at;
}
void k_conf_put(kconf *c, const char *key, const char *val)
{
    int i = 0;
    while (i < c->n && strcmp(c->pool + c->key[i], key)) i++;
    if (i == c->n) { if (c->n == KCONF_MAX) return; c->key[i] = conf_text(c, key); c->n++; }
    else if (!strcmp(c->pool + c->val[i], val)) return;
    /* (only a key it has: a new one's val[i] is still the last reading's, which can point at this very text, not yet
       overwritten, and then at the next key's: TRIP_DATE=THEME after saving the same date) */
    c->val[i] = conf_text(c, val);                                   /* (the old value's room isn't reused: rarely matters) */
}

void k_conf_read(kconf *c, const char *name)
{
    /* (its own buffer each time, not a static one: on the ESP32 several tasks read their settings at once, and one would
       parse another's file: TRIP_DATE=THEME. Not on the stack: a microcontroller's task's is small) */
    c->n = 0; c->used = 0;
    char *buf = malloc(KCONF_FILE);
    if (!buf) return;
    int len = kp_load(name, buf, KCONF_FILE - 1);
    if (len <= 0) { free(buf); return; }
    buf[len] = 0;
    for (char *line = buf, *nl; line; line = nl) {
        nl = strchr(line, '\n'); if (nl) *nl++ = 0;
        char *hash = strchr(line, '#'); if (hash) *hash = 0;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = line, *v = eq + 1;
        while (*k == ' ' || *k == '\t') k++;
        while (*v == ' ' || *v == '\t') v++;
        for (char *e = k + strlen(k); e > k && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r'); ) *--e = 0;
        for (char *e = v + strlen(v); e > v && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r'); ) *--e = 0;
        k_conf_put(c, k, v);
    }
    free(buf);
}

const char *k_conf_get(const kconf *c, const char *key, const char *dflt)
{
    for (int i = 0; i < c->n; i++) if (!strcmp(c->pool + c->key[i], key)) return c->pool + c->val[i];
    return dflt;
}

void k_conf_set(kconf *c, const char *name, const char *key, const char *val)
{
    k_conf_put(c, key, val);
    /* the file with that key's line changed (or added at the end), the rest as it was: its comments, its order */
    char *was = malloc(KCONF_FILE), *out = malloc(KCONF_FILE + 128);   /* (its own, as k_conf_read's) */
    if (!was || !out) { free(was); free(out); return; }
    const size_t OUT = KCONF_FILE + 128;
    int len = kp_load(name, was, KCONF_FILE - 1), n = 0;
    bool done = false;
    if (len < 0) len = 0;
    was[len] = 0;
    for (char *line = was; *line; ) {
        char *nl = strchr(line, '\n'), *next = nl ? nl + 1 : line + strlen(line);
        const char *k = line; while (*k == ' ') k++;
        size_t kl = strlen(key);
        bool mine = !strncmp(k, key, kl) && (k[kl] == '=' || k[kl] == ' ');
        if (mine && !done) { n += snprintf(out + n, OUT - (size_t)n, "%s=%s\n", key, val); done = true; }
        else if (!mine && n + (next - line) < (int)OUT) { memcpy(out + n, line, (size_t)(next - line)); n += (int)(next - line); }
        if (!nl && n && out[n - 1] != '\n' && n < (int)OUT - 1) out[n++] = '\n';
        line = next;
    }
    if (!done) n += snprintf(out + n, OUT - (size_t)n, "%s=%s\n", key, val);
    kp_save(name, out, n);
    free(was); free(out);
}

static int minutes(const char *t, int dflt)
{
    int h, m;
    return t && sscanf(t, "%d:%d", &h, &m) == 2 ? h * 60 + m : dflt;
}

/* the room's light (kp_room_light, in stops) as measured on the ESP32 board (28 Dec 2026): all the lights on +3.6, a dim
   evening room -0.4, a finger over the camera -2.0, the lights off -2.8 */
#define ROOM_DARK (-1.8f)                  /* below: dark (night) ... */
#define ROOM_LIT (-1.0f)                   /* ... above: lit again (between: as it was, so it doesn't flicker) */
#define ROOM_DIM (-2.5f)                   /* the brightness from the night's here ... */
#define ROOM_BRIGHT (2.5f)                 /* ... to the day's here */
#define ROOM_HOLD 4                        /* seconds a change has to last: two of the camera's measurements (someone passing isn't night) */
bool k_by_room(const kconf *device)
{
    return kp_has_room_light() && !strcmp(k_conf_get(device, "ROOM_LIGHT", "off"), "on") && !isnan(kp_room_light());
}
static bool room_dark(float l)
{
    static int dark = -1; static double since = -1;       /* (dark: -1 not known yet, so the first reading counts at once) */
    const bool want = dark == 1 ? !(l > ROOM_LIT) : l < ROOM_DARK;
    if (dark < 0) { dark = want; return want; }
    if (want == (dark == 1)) { since = -1; return dark == 1; }
    const double now = kp_mono();
    if (since < 0) since = now;
    if (now - since >= ROOM_HOLD) { dark = want; since = -1; printf("kit: the room is %s now\n", want ? "dark: night" : "lit: day"); }
    return dark == 1;
}
int k_brightness(const kconf *device, double wall, int day, int night)
{
    if (!k_by_room(device)) return k_is_night(device, wall) ? night : day;
    const float l = kp_room_light();
    if (room_dark(l)) return night;
    const float f = fminf(1, fmaxf(0, (l - ROOM_DIM) / (ROOM_BRIGHT - ROOM_DIM)));
    return (int)lroundf(night + (day - night) * f);
}
bool k_is_night(const kconf *device, double wall)
{
    if (k_by_room(device)) return room_dark(kp_room_light());
    ktm t; k_local(wall, &t);
    int m = t.hour * 60 + t.min;
    int s = minutes(k_conf_get(device, "NIGHT_START", NULL), 21 * 60), e = minutes(k_conf_get(device, "NIGHT_END", NULL), 7 * 60);
    return s > e ? (m >= s || m < e) : (s <= m && m < e);
}

/* ================================================================ touch (appkit.Presses) */
int k_presses(kpresses *p, kpress *out, int max)
{
    int n = 0, x, y;
    double now = k_now();
    bool down = kp_touch(&x, &y);
    if (down && !p->was) { p->down = true; p->moved = false; p->t0 = now; p->x0 = p->lx = x; p->y0 = p->ly = y; }
    else if (down && p->down) {
        if (abs(x - p->x0) + abs(y - p->y0) > 12) p->moved = true;
        if (p->moved && (x != p->lx || y != p->ly) && n < max) out[n++] = (kpress){ K_DRAG, x, y, x - p->lx, y - p->ly };
        p->lx = x; p->ly = y;
    } else if (!down && p->was && p->down) {
        double held = now - p->t0;
        p->down = false;
        if (held < 0.8 && !p->moved && n < max) out[n++] = (kpress){ K_TAP, p->lx, p->ly, 0, 0 };
    }
    p->was = down;
    if (p->down && !p->moved && now - p->t0 >= K_HOLD_SECS) { p->down = false; if (n < max) out[n++] = (kpress){ K_HOLD, 0, 0, 0, 0 }; }
    return n;
}

float k_hold_frac(const kpresses *p)
{
    if (!p->down || p->moved) return 0;
    float k = (float)((k_now() - p->t0 - K_TAP_SECS) / (K_HOLD_SECS - K_TAP_SECS));
    return k < 0 ? 0 : k > 1 ? 1 : k;
}

/* ================================================================ pages (appkit.page_of_buttons, fit_label, ButtonTaps) */
#define PAGE_BG 0x12151Cu
#define BUTTON_LOW 0x303848u
#define TEXT 0xF5F7FAu
#define FAINT 0x828C9Eu

/* label on one line at the largest size from 22 down to 14 that fits, else two lines, else cut short with "…" */
static int fit_label(const char *label, float width, float height, char lines[2][96], const kfont **font)
{
    static const int one[] = { 22, 20, 18, 16, 14 }, two[] = { 18, 16, 14 };
    for (int i = 0; i < 5; i++) {
        const kfont *f = k_font(one[i], true);
        if (k_textlength(f, label) <= width && one[i] * 1.2f <= height) { *font = f; snprintf(lines[0], 96, "%s", label); return 1; }
    }
    for (int i = 0; i < 3; i++) {
        const kfont *f = k_font(two[i], true);
        if (two[i] * 2.4f + 2 > height) continue;
        char l[4][96]; int n = k_wrap(label, f, width, l, 4);
        if (n <= 2 && k_textlength(f, l[0]) <= width && (n < 2 || k_textlength(f, l[1]) <= width)) {
            *font = f; for (int j = 0; j < n; j++) strcpy(lines[j], l[j]);
            return n;
        }
    }
    const kfont *f = k_font(14, true);
    char s[96]; snprintf(s, sizeof s, "%s", label);
    size_t len = strlen(s);
    char t[100];
    for (;;) { snprintf(t, sizeof t, "%s\xE2\x80\xA6", s); if (!len || k_textlength(f, t) <= width) break; s[--len] = 0; while (len && (s[len - 1] & 0xC0) == 0x80) s[--len] = 0; }
    if (len < strlen(label)) { while (len && s[len - 1] == ' ') s[--len] = 0; snprintf(lines[0], 96, "%s\xE2\x80\xA6", s); }
    else snprintf(lines[0], 96, "%s", s);
    *font = f;
    return 1;
}

void k_page(kimg *im, const char *title, const char *sub, const kbutton *b, int n, uint32_t accent, uint32_t accent_text,
            int cols, int boxes[][4])
{
    k_fill(im, PAGE_BG);
    k_text(im, KIT_W / 2, 40, title, k_font(30, true), TEXT, "mm");
    if (sub) k_text(im, KIT_W / 2, 74, sub, k_font(16, false), FAINT, "mm");
    int top = sub ? 96 : 84, rows = (n + cols - 1) / cols;
    int pitch = (KIT_H - top - 8) / (rows > 1 ? rows : 1); if (pitch > 66) pitch = 66;
    int bw = cols == 1 ? 440 : (KIT_W - 40 - (cols - 1) * 14) / cols; if (cols > 1 && bw > 230) bw = 230;
    int gap = 14, x0 = (KIT_W - cols * bw - (cols - 1) * gap) / 2;
    for (int i = 0; i < n; i++) {
        int r = i / cols, c = i % cols;
        int *bx = boxes[i];
        bx[0] = x0 + c * (bw + gap); bx[1] = top + r * pitch; bx[2] = bx[0] + bw; bx[3] = bx[1] + pitch - 10;
        bool gold = !strcmp(b[i].key, "close");
        k_rrect(im, bx[0], bx[1], bx[2], bx[3], 14, gold ? accent : BUTTON_LOW);
        char lines[2][96]; const kfont *f;
        int nl = fit_label(b[i].label, bw - 28, bx[3] - bx[1] - 6, lines, &f);
        k_text_lines(im, (bx[0] + bx[2]) / 2.0f, (bx[1] + bx[3]) / 2.0f, lines, nl, f, gold ? accent_text : TEXT, 2);
    }
}

void k_taps_start(ktaps *t) { t->quiet_until = k_now() + 0.5; t->down_on = -2; int x, y; t->was = kp_touch(&x, &y); }

static int hit(int boxes[][4], int n, int x, int y)
{
    for (int i = 0; i < n; i++)
        if (boxes[i][0] - 8 <= x && x <= boxes[i][2] + 8 && boxes[i][1] - 8 <= y && y <= boxes[i][3] + 8) return i;
    return -1;
}

int k_taps_poll(ktaps *t, int boxes[][4], int n)
{
    int x, y, out = -1;
    bool down = kp_touch(&x, &y);
    double now = k_now();
    static int lx, ly;
    if (down) { lx = x; ly = y; }
    if (down && !t->was) t->down_on = now >= t->quiet_until ? hit(boxes, n, x, y) : -2;     /* (-2: not a press that counts) */
    else if (!down && t->was) {
        int was = t->down_on; t->down_on = -2;
        if (t->quiet_until < now + 0.3) t->quiet_until = now + 0.3;
        if (was >= 0 && hit(boxes, n, lx, ly) == was) out = was;
    }
    t->was = down;
    return out;
}

/* Settings (appkit.settings_loop): the app's options, then Device settings and Apps (where the system has them),
   then Close. The page drawn again after each tap; closed by Close or a minute untouched. */
bool k_settings_close;
kimg *(*k_fine)(void);
void (*k_fine_show)(void);
bool k_settings(kimg *screen, void (*show)(void), const koption *o, int n, uint32_t accent, uint32_t accent_text)
{
    kimg *fine = k_fine ? k_fine() : NULL;
    if (fine) { screen = fine; show = k_fine_show; }
    kbutton b[K_PAGE_MAX]; int boxes[K_PAGE_MAX][4], keys[K_PAGE_MAX], m;
    for (;;) {
        m = 0;
        for (int i = 0; i < n && m < K_PAGE_MAX - 3; i++) { b[m].key = o[i].key; o[i].label(b[m].label, sizeof b[m].label); keys[m++] = i; }
        if (kp_page("device")) { b[m].key = "device"; snprintf(b[m].label, sizeof b[m].label, "Device settings \xE2\x80\xBA"); keys[m++] = -1; }
        if (kp_page("apps")) { b[m].key = "apps"; snprintf(b[m].label, sizeof b[m].label, "Apps \xE2\x80\xBA"); keys[m++] = -2; }
        b[m].key = "close"; snprintf(b[m].label, sizeof b[m].label, "Close"); keys[m++] = -3;
        k_page(screen, "Settings", NULL, b, m, accent, accent_text, 1, boxes);
        show();
        double opened = k_now(); ktaps t; k_taps_start(&t);
        int k = -1;
        while (k < 0 && k_now() - opened < 60) {
            if (k_sim > 0) return true;
            k = k_taps_poll(&t, boxes, m);
            if (k < 0) kp_sleep(0.03);
        }
        if (k < 0 || keys[k] == -3) return true;
        if (keys[k] < 0) {
            const char *which = keys[k] == -1 ? "device" : "apps";
            if (kp_page(which) == K_PAGE_SYSTEM) { kp_open_page(which); return false; }   /* (it stops this app) */
            if (keys[k] == -1) k_device_page(screen, show, accent, accent_text);            /* (the kit's: then Settings again) */
            else k_apps_page(screen, show, accent, accent_text);
            continue;
        }
        o[keys[k]].tap();
        if (k_settings_close) { k_settings_close = false; return true; }
    }
}

void k_shuffle_init(kshuffle *s, int n, krng *r)
{
    s->n = n; s->nbag = 0; s->last = -1; s->r = r;
    s->bag = malloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
}

int k_shuffle_next(kshuffle *s)
{
    if (!s->bag || s->n <= 0) return 0;
    if (!s->nbag) {
        for (int i = 0; i < s->n; i++) s->bag[i] = i;
        for (int i = s->n - 1; i > 0; i--) { int j = k_randrange(s->r, 0, i + 1), t = s->bag[i]; s->bag[i] = s->bag[j]; s->bag[j] = t; }
        s->nbag = s->n;
        if (s->n > 1 && s->bag[s->n - 1] == s->last) { int t = s->bag[0]; s->bag[0] = s->bag[s->n - 1]; s->bag[s->n - 1] = t; }
    }
    s->last = s->bag[--s->nbag];
    return s->last;
}

double k_daylight(double wall)
{
    ktm lt; k_local(wall, &lt);
    double h = lt.hour + lt.min / 60.0 + lt.sec / 3600.0;
    double shift = cos((lt.yday + 1 - 172) / 365.25 * 2 * M_PI);   /* (+1 h at midsummer, -1 h at midwinter: northern) */
    double up = 6.0 - shift * 0.5, down = 18.0 + shift;
    if (h < up || h > down + 1.5) return 0.0;
    if (h < up + 1.5) return (h - up) / 1.5;
    if (h > down) return 1 - (h - down) / 1.5;
    return 1.0;
}

void k_hands_off(int fps, void (*step)(float dt), void (*on_hold)(void), void (*draw_hold)(float k), volatile int *stop)
{
    const float frame = 1.0f / fps;
    kpresses pr = { 0 };
    static kconf device;
    double light_at = -1e9;
    while (!*stop) {
        double t0 = k_now();
        if (k_sim > 0 && t0 >= k_sim) break;
        kpress ev[4]; int nev = k_presses(&pr, ev, 4);
        bool hold = false;
        for (int i = 0; i < nev; i++) if (ev[i].kind == K_HOLD) hold = true;
        if (hold) { draw_hold(0); on_hold(); continue; }
        draw_hold(k_hold_frac(&pr));
        step(frame);
        kp_present();
        if (k_sim <= 0 && k_now() - light_at >= 60) {        /* (the backlight: the device's day and night brightness) */
            light_at = k_now();
            k_conf_read(&device, "../device.conf");
            kp_backlight(k_brightness(&device, k_wall(), atoi(k_conf_get(&device, "DAY_BRIGHTNESS", "100")), atoi(k_conf_get(&device, "NIGHT_BRIGHTNESS", "30"))));
        }
        if (k_sim > 0) k_advance(frame);
        else kp_sleep(frame - (k_now() - t0));
    }
}

/* ================================================================ the sky (astro.py) */
#define RAD (M_PI / 180)
#define OBLIQUITY (23.43928 * RAD)
static double jd(double t) { return t / 86400.0 + 2440587.5; }

static void earth(double T, double *x, double *y, double *z)
{
    /* JPL's elements for 1800-2050, the Earth-Moon barycentre */
    double a = 1.00000261 + 0.00000562 * T, e = 0.01671123 - 0.00004392 * T, i = (-0.00001531 - 0.01294668 * T) * RAD;
    double L = 100.46457166 + 35999.37244981 * T, wbar = 102.93768193 + 0.32327364 * T, node = 0;
    double M = fmod(L - wbar, 360) * RAD, w = (wbar - node) * RAD, E = M + e * sin(M);
    for (int k = 0; k < 6; k++) E -= (E - e * sin(E) - M) / (1 - e * cos(E));
    double xp = a * (cos(E) - e), yp = a * sqrt(1 - e * e) * sin(E);
    double cw = cos(w), sw = sin(w), cn = cos(node), sn = sin(node), ci = cos(i), si = sin(i);
    *x = (cw * cn - sw * sn * ci) * xp + (-sw * cn - cw * sn * ci) * yp;
    *y = (cw * sn + sw * cn * ci) * xp + (-sw * sn + cw * cn * ci) * yp;
    *z = (sw * si) * xp + (cw * si) * yp;
}

static void ecl_to_radec(double x, double y, double z, double *ra, double *dec)
{
    double ye = y * cos(OBLIQUITY) - z * sin(OBLIQUITY), ze = y * sin(OBLIQUITY) + z * cos(OBLIQUITY);
    *ra = fmod(atan2(ye, x) / RAD + 360, 360);
    *dec = atan2(ze, hypot(x, ye)) / RAD;
}

void k_sun(double t, double *ra, double *dec, double *lon)
{
    double x, y, z, T = (jd(t) - 2451545.0) / 36525;
    earth(T, &x, &y, &z);
    ecl_to_radec(-x, -y, -z, ra, dec);
    *lon = fmod(atan2(-y, -x) / RAD + 360, 360);
}

void k_moon(double t, double *ra, double *dec, double *lon)
{
    double d = jd(t) - 2451545.0;
    double L = 218.316 + 13.176396 * d, M = (134.963 + 13.064993 * d) * RAD, F = (93.272 + 13.229350 * d) * RAD;
    double D = (297.850 + 12.190749 * d) * RAD, Ms = (357.529 + 0.98560028 * d) * RAD;
    double lo = L + 6.289 * sin(M) + 1.274 * sin(2 * D - M) + 0.658 * sin(2 * D) + 0.214 * sin(2 * M) - 0.186 * sin(Ms) - 0.114 * sin(2 * F);
    double la = 5.128 * sin(F) + 0.281 * sin(M + F) + 0.278 * sin(M - F) + 0.173 * sin(2 * D - F);
    double lr = lo * RAD, br = la * RAD;
    ecl_to_radec(cos(br) * cos(lr), cos(br) * sin(lr), sin(br), ra, dec);
    *lon = fmod(fmod(lo, 360) + 360, 360);
}

void k_moon_phase(double t, double *lit, bool *waxing)
{
    double ra, dec, ls, lm;
    k_sun(t, &ra, &dec, &ls); k_moon(t, &ra, &dec, &lm);
    double el = fmod(lm - ls + 360, 360);
    *lit = (1 - cos(el * RAD)) / 2; *waxing = el < 180;
}

void k_altaz(double t, double lat, double lon, double ra, double dec, double *alt, double *az)
{
    double lst = fmod(280.46061837 + 360.98564736629 * (jd(t) - 2451545.0) + lon, 360);
    double h = (lst - ra) * RAD, dr = dec * RAD, la = lat * RAD;
    double sa = sin(dr) * sin(la) + cos(dr) * cos(la) * cos(h);
    *alt = asin(sa < -1 ? -1 : sa > 1 ? 1 : sa) / RAD;
    *az = fmod(atan2(-sin(h) * cos(dr), cos(la) * sin(dr) - sin(la) * cos(dr) * cos(h)) / RAD + 360, 360);
}
