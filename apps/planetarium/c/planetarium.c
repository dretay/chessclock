/*
 * Planetarium in C: planetarium.py on the kit (kit/), the app on the frame. The solar system on the left (each
 * planet where it really is, going round, sped up), a card on the right going round the Sun, the planets, Pluto and
 * the comets, each shown close up with its moons. Its functions are planetarium.py's (and orbits.py's), under the
 * same names, in the same order. The tour's words are bodies.py's, made into bodies_gen.h by make_bodies.py; the
 * pictures are art/ (tools/make_art.py), read with zlib.
 *
 * Not the same as planetarium.py: its own random numbers (krng), so other stars, belt and moons' starting places;
 * pictures drawn twice the size are halved by 2x2 averages (Pillow's LANCZOS: sharper).
 * Environment as planetarium.py's: PLANET_FB (the screen), APP_SIM, APP_NOW, APP_SEED, APP_DATA.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef KIT_ASSETS
#include <zlib.h>
#endif
#include "kit.h"
#include "kit_port.h"
#include "kfx.h"
#include "bodies_gen.h"

#define W KIT_W
#define H KIT_H
#define FPS 15
#define LW 476                                   /* the left: the solar system */
#define CX 238                                   /* the Sun; the orbits seen from above at a slant (their height / width) */
#define CY 244
#define TILT 0.70
#define R_IN 24.0                                /* distances squeezed: 0.25 AU at 24 px out, 50 AU at 212 (a logarithm) */
#define R_OUT 212.0
#define AU_IN 0.25
#define AU_OUT 50.0
#define PX0 482                                  /* the card */
#define PY0 14
#define PX1 786
#define PY1 466
#define TX (PX0 + 20)
#define TW (PX1 - PX0 - 40)
static const int HOLD_BAR[4] = { TX, 82, TX + 160, 85 };
static const char *const PLANETS[9] = { "Mercury", "Venus", "Earth", "Mars", "Jupiter", "Saturn", "Uranus", "Neptune", "Pluto" };
#define NPLANETS 9
#define ANGLES 12                                /* (the little planets' pictures: lit from 12 directions) */
#define ASTEROIDS 44

#define BG 0x040610u
#define PANEL 0x101426u
#define TEXT 0xf0f2fau
#define DIM 0xc4cadeu
#define FAINT 0x7882a0u
#define GOLD 0xffce54u
#define GOLD_TEXT 0x18140au
#define ORBIT 0x3a4a78u

static const char *const SPEED_KEYS[3] = { "slow", "normal", "fast" };
static const int SPEEDS[3] = { 60, 20, 8 };      /* seconds for an Earth year */
static const char *const SPEED_LABELS[3] = { "Slow (a year a minute)", "Normal (a year in 20 s)", "Fast (a year in 8 s)" };
static const char *const CARD_KEYS[3] = { "short", "normal", "long" };
static const int CARD_SECS[3] = { 22, 32, 48 };
static const char *const CARD_LABELS[3] = { "Short (22 s)", "Normal (32 s)", "Long (48 s)" };

/* sprite numbers (fx/kidfx.c's): the little planets, the comet's head, names, the close-up's moons and their names */
enum { SPR_PLANET = 0, SPR_COMET = 108, SPR_LABEL = 110, SPR_GOLD = 120, SPR_MOON = 130 };

/* ---------------------------------------------------------------- orbits.py */
#define RAD (M_PI / 180)
typedef struct { const char *name; double el[6], rate[6]; } Elements;  /* a (AU), e, i, L, long. of perihelion, long. of ascending node; per century */
static Elements ELEMENTS[10] = {
    { "Mercury", { 0.38709927, 0.20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593 },
                 { 0.00000037, 0.00001906, -0.00594749, 149472.67411175, 0.16047689, -0.12534081 } },
    { "Venus", { 0.72333566, 0.00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255 },
               { 0.00000390, -0.00004107, -0.00078890, 58517.81538729, 0.00268329, -0.27769418 } },
    { "Earth", { 1.00000261, 0.01671123, -0.00001531, 100.46457166, 102.93768193, 0.0 },
               { 0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364, 0.0 } },
    { "Mars", { 1.52371034, 0.09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891 },
              { 0.00001847, 0.00007882, -0.00813131, 19140.30268499, 0.44441088, -0.29257343 } },
    { "Jupiter", { 5.20288700, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909 },
                 { -0.00011607, -0.00013253, -0.00183714, 3034.74612775, 0.21252668, 0.20469106 } },
    { "Saturn", { 9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448 },
                { -0.00125060, -0.00050991, 0.00193609, 1222.49362201, -0.41897216, -0.28867794 } },
    { "Uranus", { 19.18916464, 0.04725744, 0.77263783, 313.23810451, 170.95427630, 74.01692503 },
                { -0.00196176, -0.00004397, -0.00242939, 428.48202785, 0.40805281, 0.04240589 } },
    { "Neptune", { 30.06992276, 0.00859048, 1.77004347, -55.12002969, 44.96476227, 131.78422574 },
                 { 0.00026291, 0.00005105, 0.00035372, 218.45945325, -0.32241464, -0.00508664 } },
    { "Pluto", { 39.48211675, 0.24882730, 17.14001206, 238.92903833, 224.06891629, 110.30393684 },
               { -0.00031596, 0.00005170, 0.00004818, 145.20780515, -0.04062942, -0.01183482 } },
    { "Encke" },                                                    /* (filled in by comet(): orbits_init) */
};

/* a comet's elements in the planets' form, from its orbit and when it was last closest to the Sun */
static void comet(Elements *c, double a, double e, double i, double node, double argp, double perihelion_jd)
{
    double days = 365.25 * pow(a, 1.5), n = 360.0 / days, wbar = node + argp;
    double el[6] = { a, e, i, wbar + n * (2451545.0 - perihelion_jd), wbar, node }, rate[6] = { 0, 0, 0, n * 36525, 0, 0 };
    memcpy(c->el, el, sizeof el); memcpy(c->rate, rate, sizeof rate);
}
static void orbits_init(void) { comet(&ELEMENTS[9], 2.2148, 0.8471, 11.35, 334.2, 187.1, 2460240.5); }   /* (closest to the Sun 22 Oct 2023) */

static double T_of(double unix_) { return (unix_ / 86400.0 + 2440587.5 - 2451545.0) / 36525.0; }   /* Julian centuries from J2000.0 */

static void elements(const char *name, double T, double *o)
{
    for (int k = 0; k < 10; k++) if (!strcmp(ELEMENTS[k].name, name)) { for (int i = 0; i < 6; i++) o[i] = ELEMENTS[k].el[i] + ELEMENTS[k].rate[i] * T; return; }
    memset(o, 0, sizeof(double) * 6);
}

static void place(double xp, double yp, double w, double node, double i, double *x, double *y)
{
    double cw = cos(w), sw = sin(w), cn = cos(node), sn = sin(node), ci = cos(i);
    *x = (cw * cn - sw * sn * ci) * xp + (-sw * cn - cw * sn * ci) * yp;
    *y = (cw * sn + sw * cn * ci) * xp + (-sw * sn + cw * cn * ci) * yp;
}

/* (x, y) in AU of a planet or the comet, round the Sun */
static void helio(const char *name, double T, double *x, double *y)
{
    double el[6]; elements(name, T, el);
    double a = el[0], e = el[1], i = el[2], L = el[3], wbar = el[4], node = el[5];
    double M = fmod(fmod(L - wbar, 360) + 360, 360) * RAD;
    double E = M + e * sin(M) * (1.0 + e * cos(M));
    for (int k = 0; k < (e > 0.5 ? 12 : 6); k++) E -= (E - e * sin(E) - M) / (1 - e * cos(E));
    place(a * (cos(E) - e), a * sqrt(1 - e * e) * sin(E), (wbar - node) * RAD, node * RAD, i * RAD, x, y);
}

/* the whole orbit, n + 1 points round it (spaced evenly in its eccentric anomaly), on the screen */
static int path(const char *name, double T, int n, float *xy);

/* ---------------------------------------------------------------- pictures */
/* a place round the Sun (AU) on the screen: the distance squeezed (a logarithm, so Mercury and Pluto both fit), the
   direction kept, the plane seen at a slant */
static void to_screen(double x, double y, float *sx, float *sy)
{
    double rho = hypot(x, y), th = atan2(y, x);
    double R = R_IN + (R_OUT - R_IN) * log(fmax(rho, AU_IN) / AU_IN) / log(AU_OUT / AU_IN);
    *sx = (float)(CX + R * cos(th)); *sy = (float)(CY - R * sin(th) * TILT);
}

static int path(const char *name, double T, int n, float *xy)
{
    double el[6]; elements(name, T, el);
    double a = el[0], e = el[1], inc = el[2] * RAD, w = (el[4] - el[5]) * RAD, nd = el[5] * RAD, b = a * sqrt(1 - e * e);
    for (int k = 0; k <= n; k++) {
        double E = 2 * M_PI * k / n, x, y;
        place(a * (cos(E) - e), b * sin(E), w, nd, inc, &x, &y);
        to_screen(x, y, &xy[2 * k], &xy[2 * k + 1]);
    }
    return n + 1;
}

/* the pictures tools/make_art.py made: art/index.json, and the files (loaded when first wanted; one close-up's at a time) */
static char *art_text; static kjson *art_index;
static struct { char name[40]; uint8_t *data; size_t n; } art_files[2];   /* (0: mini.rgba.gz; 1: the close-up's) */

#ifndef KIT_ASSETS
static uint8_t *read_all_gz(const char *path, size_t *n)
{
    gzFile f = gzopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 1 << 16, len = 0; uint8_t *b = malloc(cap);
    for (;;) {
        if (!b) break;
        if (len == cap) { uint8_t *nb = realloc(b, cap * 2); if (!nb) { free(b); b = NULL; break; } b = nb; cap *= 2; }
        int got = gzread(f, b + len, (unsigned)(cap - len));
        if (got <= 0) break;
        len += (size_t)got;
    }
    gzclose(f);
    *n = len;
    return b;
}

static const char *art_dir(void)
{
    static char dir[256];
    if (dir[0]) return dir;
    const char *dirs[] = { getenv("PLANET_DIR"), ".", "apps/planetarium" };
    for (int i = 0; i < 3; i++) {
        if (!dirs[i]) continue;
        char p[300]; snprintf(p, sizeof p, "%s/art/index.json", dirs[i]);
        FILE *f = fopen(p, "rb");
        if (f) { fclose(f); snprintf(dir, sizeof dir, "%s/art", dirs[i]); return dir; }
    }
    snprintf(dir, sizeof dir, "art");
    return dir;
}

#else
static const char *art_dir(void) { return "planetarium"; }
static uint8_t *read_all_gz(const char *path, size_t *n)
{
    char asset[64]; snprintf(asset, sizeof asset, "%.*s", (int)(strlen(path) - 3), path);   /* (without its .gz) */
    return kp_asset_load(asset, n);
}
#endif

static bool art_init(void)
{
#ifdef KIT_ASSETS
    size_t size; char *text = kp_asset_load("planetarium/index.json", &size);
    if (!text) return false;
    art_text = malloc(size + 1);
    if (!art_text) { free(text); return false; }
    memcpy(art_text, text, size); art_text[size] = 0; free(text);
#else
    char p[300]; snprintf(p, sizeof p, "%s/index.json", art_dir());
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    art_text = malloc((size_t)n + 1);
    if (!art_text || fread(art_text, 1, (size_t)n, f) != (size_t)n) { fclose(f); return false; }
    fclose(f); art_text[n] = 0;
#endif
    art_index = k_json_parse(art_text);
    return art_index != NULL;
}

/* a picture, as a layer (k_free it); w 0 if it isn't there */
static kimg art_get(const char *name)
{
    kimg img = { 0 };
    const kjson *e = k_json_get(art_index, name);
    if (!e || k_json_len(e) < 4) return img;
    const char *file = k_json_str(k_json_at(e, 0), "");
    size_t off = (size_t)k_json_num(k_json_at(e, 1), 0); int w = (int)k_json_num(k_json_at(e, 2), 0), h = (int)k_json_num(k_json_at(e, 3), 0);
    int slot = !strcmp(file, "mini.rgba.gz") ? 0 : 1;
    if (strcmp(art_files[slot].name, file)) {
        free(art_files[slot].data); art_files[slot].data = NULL; art_files[slot].name[0] = 0;
        char p[300]; snprintf(p, sizeof p, "%s/%s", art_dir(), file);
        art_files[slot].data = read_all_gz(p, &art_files[slot].n);
        if (art_files[slot].data) snprintf(art_files[slot].name, sizeof art_files[slot].name, "%s", file);
    }
    if (!art_files[slot].data || off + (size_t)w * h * 4 > art_files[slot].n) return img;
    img = k_new_layer(w, h);
    if (!img.px) return img;
    const uint8_t *s = art_files[slot].data + off;
    for (int i = 0; i < w * h; i++) { img.px[i] = k_rgb(s[4 * i], s[4 * i + 1], s[4 * i + 2]); img.a[i] = s[4 * i + 3]; }
    return img;
}

/* a name with a soft dark edge (readable over stars and orbits), as a layer */
static kimg label_picture(const char *text, int size, uint32_t rgb, bool bold)
{
    const kfont *f = k_font(size, bold);
    int w = (int)k_textlength(f, text) + 8, h = size + 8;
    kimg a = k_new_mask(w, h), img = k_new_layer(w, h);
    if (!a.a || !img.px) { k_free(&a); return img; }
    k_text(&a, 4, 3, text, f, 255, "la");
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int m = 0;                                                  /* (the halo: MaxFilter(3), 3/4 as strong) */
        for (int j = y - 1; j <= y + 1; j++) for (int i = x - 1; i <= x + 1; i++)
            if (i >= 0 && j >= 0 && i < w && j < h && a.a[j * a.stride + i] > m) m = a.a[j * a.stride + i];
        int halo = m * 3 / 4, t = a.a[y * a.stride + x], under = halo * (255 - t) / 255, out = t + under;
        size_t o = (size_t)y * img.stride + x;
        img.a[o] = (uint8_t)out;
        img.px[o] = out ? k_rgb((k_r(rgb) * t + k_r(BG) * under) / out, (k_g(rgb) * t + k_g(BG) * under) / out, (k_b(rgb) * t + k_b(BG) * under) / out) : 0;
    }
    k_free(&a);
    return img;
}

static kimg stars;
/* the left's black sky: faint stars, a few bright ones, a hint of the Milky Way across it */
static void starfield(void)
{
    krng r; k_seed(&r, 3);
    k_fill(&stars, BG);
    kimg band = k_new_mask(LW / 4, H / 4);                          /* (blurred small, then enlarged) */
    if (band.a) {
        float pg[8] = { 0, 330 / 4, LW / 4, 70 / 4, LW / 4, 170 / 4, 0, 440 / 4 };
        k_poly(&band, pg, 4, 26);
        k_blur(&band, 10);
        kimg big = k_new_mask(LW, H);
        if (big.a) {                                                /* (bilinear, as Pillow's) */
            for (int y = 0; y < H; y++) for (int x = 0; x < LW; x++) {
                float sx = (x + 0.5f) * band.w / LW - 0.5f, sy = (y + 0.5f) * band.h / H - 0.5f;
                int x0 = (int)floorf(sx), y0 = (int)floorf(sy); float fx = sx - x0, fy = sy - y0;
                int xa = x0 < 0 ? 0 : x0, xb = x0 + 1 >= band.w ? band.w - 1 : x0 + 1, ya = y0 < 0 ? 0 : y0, yb = y0 + 1 >= band.h ? band.h - 1 : y0 + 1;
                if (xa >= band.w) xa = band.w - 1;
                if (ya >= band.h) ya = band.h - 1;
                float v = (band.a[ya * band.stride + xa] * (1 - fx) + band.a[ya * band.stride + xb] * fx) * (1 - fy)
                        + (band.a[yb * band.stride + xa] * (1 - fx) + band.a[yb * band.stride + xb] * fx) * fy;
                big.a[y * big.stride + x] = (uint8_t)(v + 0.5f);
            }
            k_paste_color(&stars, 0x465078, &big, 0, 0);
            k_free(&big);
        }
        k_free(&band);
    }
    static const int TINT[3][3] = { { 0, 0, 0 }, { -20, -10, 10 }, { 10, 0, -20 } };
    for (int i = 0; i < 420; i++) {
        float x = (float)k_uniform(&r, 0, LW), y = (float)k_uniform(&r, 0, H); double b = pow(k_random(&r), 3);
        int c = (int)(60 + 190 * b); const int *t = TINT[k_randrange(&r, 0, 3)];
        int cr = c + t[0], cg = c + t[1], cb = c + t[2];
        uint32_t col = k_rgb(cr < 0 ? 0 : cr > 255 ? 255 : cr, cg < 0 ? 0 : cg > 255 ? 255 : cg, cb < 0 ? 0 : cb > 255 ? 255 : cb);
        if (b > 0.7) k_ellipse(&stars, x - 1, y - 1, x + 1, y + 1, col);
        else if ((int)x < LW && (int)y < H) stars.px[(int)y * stars.stride + (int)x] = col;
    }
}

/* an orbit (screen points) drawn smooth: on a twice-size mask over its box, halved; dash: every other dash points */
static void draw_path(kimg *img, const float *pts, int n, uint32_t rgb, float width, int alpha, int dash)
{
    float mnx = 1e9f, mny = 1e9f, mxx = -1e9f, mxy = -1e9f;
    for (int i = 0; i < n; i++) { mnx = fminf(mnx, pts[2 * i]); mxx = fmaxf(mxx, pts[2 * i]); mny = fminf(mny, pts[2 * i + 1]); mxy = fmaxf(mxy, pts[2 * i + 1]); }
    int x0 = (int)mnx - 4, y0 = (int)mny - 4, x1 = (int)mxx + 5, y1 = (int)mxy + 5;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > img->w) x1 = img->w;
    if (y1 > img->h) y1 = img->h;
    if (x1 <= x0 || y1 <= y0) return;
    kimg big = k_new_mask((x1 - x0) * 2, (y1 - y0) * 2), m = k_new_mask(x1 - x0, y1 - y0);
    float *q = malloc(sizeof(float) * 2 * (size_t)n);
    if (big.a && m.a && q) {
        for (int i = 0; i < n; i++) { q[2 * i] = (pts[2 * i] - x0) * 2; q[2 * i + 1] = (pts[2 * i + 1] - y0) * 2; }
        if (dash) { for (int i = 0; i < n - 1; i += dash * 2) k_line(&big, q + 2 * i, i + dash + 1 <= n ? dash + 1 : n - i, (float)(int)(width * 2), (uint32_t)alpha); }
        else k_line(&big, q, n, (float)(int)(width * 2), (uint32_t)alpha);
        k_half(&big, &m);
        k_paste_color(img, rgb, &m, x0, y0);
    }
    free(q); k_free(&big); k_free(&m);
}

static void paste_layer_at(kimg *dst, const kimg *l, int x, int y) { if (l->px) k_paste_layer(dst, l, x, y); }

/* ---------------------------------------------------------------- the app */
static kconf conf;
static krng R;
static kimg screen, overview_base, left, card_img;
static bool card_ok;
static int planet_wh[NPLANETS][2], head_wh[2], label_wh[NPLANETS + 1][2][2];
static double base_unix, days;
static struct { double a, ph; uint32_t col; } asteroids[ASTEROIDS];
static int card_i = -1;
static const Body *body;
static double card_at, close_at;
enum { OVERVIEW, CLOSE };
static int phase;
static long card_min = -1;
static char footer[96];
static int moon_wh[5][2][2]; static double moon_secs[5], moon_start[5];
static struct { bool ion; double ph, speed, off; } bits[46];
static khold hold;
static volatile int quit_;
void planetarium_stop(void) { quit_ = 1; }

static int pick(const char *key, const char *dflt, const char *const *keys) { const char *v = k_conf_get(&conf, key, dflt); for (int i = 0; i < 3; i++) if (!strcmp(v, keys[i])) return i; return 1; }
static int year_secs(void) { return SPEEDS[pick("SPEED", "normal", SPEED_KEYS)]; }
static int card_secs(void) { return CARD_SECS[pick("CARD", "normal", CARD_KEYS)]; }

static void sprite_of(int id, kimg *im, int *wh) { if (im->px) { kfx_sprite_img(id, im); if (wh) { wh[0] = im->w; wh[1] = im->h; } } k_free(im); }

static void load_sprites(void)
{
    char name[40];
    for (int pi = 0; pi < NPLANETS; pi++) for (int k = 0; k < ANGLES; k++) {
        snprintf(name, sizeof name, "%s_%d", PLANETS[pi], k);
        for (char *c = name; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
        kimg im = art_get(name); sprite_of(SPR_PLANET + pi * ANGLES + k, &im, k ? NULL : planet_wh[pi]);
    }
    kimg head = art_get("comet_head"); sprite_of(SPR_COMET, &head, head_wh);
    for (int i = 0; i <= NPLANETS; i++) {
        const char *n = i < NPLANETS ? PLANETS[i] : "Comet Encke";
        kimg lab = label_picture(n, 11, 0x96a4cd, false); sprite_of(SPR_LABEL + i, &lab, label_wh[i][0]);
        kimg gold = label_picture(n, 13, GOLD, true); sprite_of(SPR_GOLD + i, &gold, label_wh[i][1]);
    }
}

static double T(void) { return T_of(base_unix + days * 86400); }

/* the solar system's background: the stars, every orbit (faint), the belt's dust, the Sun, the words */
static void make_overview_base(void)
{
    kimg *img = &overview_base;
    k_paste(img, &stars, 0, 0);
    double t = T_of(base_unix);
    krng rr; k_seed(&rr, 5);
    for (int i = 0; i < 700; i++) {
        double a = k_uniform(&rr, 2.1, 3.35), th = k_uniform(&rr, 0, 2 * M_PI);
        float x, y; to_screen(a * cos(th), a * sin(th), &x, &y);
        int v = k_randrange(&rr, 70, 131), al = k_randrange(&rr, 90, 201);
        int xi = (int)x, yi = (int)y;
        if (xi < 0 || yi < 0 || xi >= LW || yi >= H) continue;
        uint32_t *p = &img->px[yi * img->stride + xi]; int q = (int)*p;
        *p = k_rgb(k_r(q) + (v - k_r(q)) * al / 255, k_g(q) + (v - 8 - k_g(q)) * al / 255, k_b(q) + (v - 16 - k_b(q)) * al / 255);
    }
    static float pts[2 * 362];
    for (int i = 0; i < NPLANETS; i++) { int n = path(PLANETS[i], t, 360, pts); draw_path(img, pts, n, ORBIT, 1.0f, 200, 0); }
    int n = path("Encke", t, 360, pts); draw_path(img, pts, n, 0x3c6482, 1.0f, 150, 4);
    kimg sun = art_get("sun_small"); paste_layer_at(img, &sun, CX - sun.w / 2, CY - sun.h / 2); k_free(&sun);
    k_text(img, 18, 14, "THE SOLAR SYSTEM", k_font(13, true), GOLD, "la");
    k_text(img, 18, 32, "Seen from above, sped up", k_font(12, false), FAINT, "la");
}

/* the background with this card's orbit lit */
static void overview_picture(void)
{
    k_paste(&left, &overview_base, 0, 0);
    if (body->orbit) { static float pts[2 * 362]; int n = path(body->orbit, T(), 360, pts); draw_path(&left, pts, n, GOLD, 2.0f, 230, 0); }
}

/* this card's close-up: its picture on the stars, its moons' paths, the Earth beside it to scale */
static void closeup_picture(void)
{
    const Body *b = body;
    k_paste(&left, &stars, 0, 0);
    kimg pic = art_get(b->art);
    if (!strcmp(b->key, "comet")) paste_layer_at(&left, &pic, 3, 5);
    else paste_layer_at(&left, &pic, CX - pic.w / 2, CY - pic.h / 2);
    k_free(&pic);
    for (int j = 0; j < b->nmoons; j++) {
        double rx = b->moons[j].rx, ry = rx * b->k;
        static float seg[2 * 182]; int ns = 0;                     /* (the path, faint; not across the planet's face where it goes behind) */
        for (int i = 0; i <= 180; i++) {
            double a = 2 * M_PI * i / 180, x = CX + rx * cos(a), y = CY - ry * sin(a);
            if (y < CY && hypot(x - CX, y - CY) < b->R) { if (ns > 1) draw_path(&left, seg, ns, 0x5a6896, 1.0f, 120, 0); ns = 0; }
            else { seg[2 * ns] = (float)x; seg[2 * ns + 1] = (float)y; ns++; }
        }
        if (ns > 1) draw_path(&left, seg, ns, 0x5a6896, 1.0f, 120, 0);
    }
    if (b->scale) {
        int x = b->scale_x, y = b->scale_y;
        kimg e = art_get(b->scale);
        paste_layer_at(&left, &e, x - e.w / 2, y - e.h / 2);
        if (e.w < 8) { k_ellipse_outline(&left, x - 7, y - 7, x + 7, y + 7, 0x6e7caa, 1); y += 5; }   /* (a speck: a ring round it, to find it by) */
        kimg lab = label_picture("Earth, to scale", 11, 0xaab8dc, false);
        int lx = x - lab.w / 2; if (lx < 4) lx = 4;
        if (lx > LW - lab.w - 4) lx = LW - lab.w - 4;
        paste_layer_at(&left, &lab, lx, y + e.h / 2 + 2);
        k_free(&lab); k_free(&e);
    }
    char up[64]; snprintf(up, sizeof up, "%s", b->name); for (char *c = up; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    k_text(&left, 18, 14, up, k_font(13, true), GOLD, "la");
    k_text(&left, 18, 32, b->caption, k_font(12, false), FAINT, "la");
    if (b->nmoons) k_text(&left, LW - 14, H - 24, "Moons drawn bigger, and closer in, than they are", k_font(11, false), 0x606888, "ra");
}

/* the new left picture: the whole screen drawn again */
static void show_left(void)
{
    k_fill(&screen, BG);
    kimg l = k_sub(&screen, 0, 0, LW, H); k_paste(&l, &left, 0, 0);
    if (card_ok) k_paste(&screen, &card_img, PX0, PY0);
    kfx_show(0, 0, 0, 0); kfx_forget();
    footer[0] = 0;
}

/* ---- the card */
static void paint_card(void)
{
    const Body *b = body;
    kimg *d = &card_img;
    k_fill(d, BG);
    k_rrect(d, 0, 0, d->w - 1, d->h - 1, 18, PANEL);
    int x = TX - PX0;
    ktm lt; k_local(k_wall(), &lt);
    char s[64]; snprintf(s, sizeof s, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
    k_text(d, x - 2, 2, s, k_font(48, true), TEXT, "la");
    int y = 80;
    k_text(d, x, y, b->kicker, k_font(13, true), GOLD, "la"); y += 18;
    k_text(d, x, y, b->name, k_font(28, true), TEXT, "la"); y += 36;
    k_text(d, x, y, b->tagline, k_font(14, false), FAINT, "la"); y += 26;
    for (int i = 0; i < 4; i++) {
        k_text(d, x, y, b->facts[i][0], k_font(13, false), FAINT, "la");
        k_text(d, x + TW, y, b->facts[i][1], k_font(13, true), TEXT, "ra"); y += 21;
    }
    y += 6; float ln[4] = { x, y, x + TW, y }; k_line(d, ln, 2, 1, 0x2c3454); y += 10;
    char lines[7][96]; int n = k_wrap(b->story, k_font(14, false), TW, lines, 7);
    for (int i = 0; i < n; i++) { k_text(d, x, y, lines[i], k_font(14, false), DIM, "la"); y += 19; }
    float gap = (float)TW / (NTOUR - 1); int cy = d->h - 22;            /* where the tour is: a dot each, this one gold */
    for (int i = 0; i < NTOUR; i++) { float cx = x + i * gap; k_ellipse(d, cx - 4, cy - 4, cx + 4, cy + 4, i == card_i ? GOLD : 0x3c4668); }
    card_ok = true;
    k_paste(&screen, d, PX0, PY0); kfx_dirty(PX0, PY0, d->w, d->h);
    hold.kept = false; hold.shown = -1;
}

static void next_card(void)
{
    card_i = (card_i + 1) % NTOUR;
    if (card_i == 0) { base_unix = k_wall(); days = 0; }           /* (back to today, each time round) */
    body = &TOUR[card_i];
    card_at = k_now(); phase = OVERVIEW;
    overview_picture(); show_left();
    paint_card();
}

static void start_closeup(void)
{
    const Body *b = body;
    phase = CLOSE;
    double quickest = 1;
    for (int j = 0; j < b->nmoons; j++) {
        char n[40]; snprintf(n, sizeof n, "moon_%s", b->moons[j].pic);
        kimg m = art_get(n); sprite_of(SPR_MOON + 2 * j, &m, moon_wh[j][0]);
        kimg l = label_picture(b->moons[j].name, 11, 0xb0bcde, false); sprite_of(SPR_MOON + 2 * j + 1, &l, moon_wh[j][1]);
        if (j == 0 || b->moons[j].period < quickest) quickest = b->moons[j].period;
    }
    for (int j = 0; j < b->nmoons; j++) {                          /* (the quickest round in 6 s; the others slower, in turn) */
        moon_secs[j] = 6.0 * pow(b->moons[j].period / quickest, 0.55);
        moon_start[j] = k_uniform(&R, 0, 2 * M_PI);
    }
    close_at = k_now();
    if (!strcmp(b->key, "comet"))
        for (int i = 0; i < 46; i++) { bits[i].ion = k_random(&R) < 0.45; bits[i].ph = k_random(&R); bits[i].speed = k_uniform(&R, 0.05, 0.11); bits[i].off = k_uniform(&R, -1, 1); }
    closeup_picture(); show_left();
}

/* the overview's date (sped up: the month it's showing), redrawn when it changes */
static void draw_footer(void)
{
    static const char *const MONTHS[12] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
    int64_t z = (int64_t)floor((base_unix + days * 86400) / 86400) + 719468, era = (z >= 0 ? z : z - 146096) / 146097;   /* (civil_from_days) */
    unsigned doe = (unsigned)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153, m = mp < 10 ? mp + 3 : mp - 9;
    int year = (int)(yoe + era * 400) + (m <= 2);
    char text[96]; snprintf(text, sizeof text, "%s %d  \xC2\xB7  a year every %d seconds", MONTHS[m - 1], year, year_secs());
    if (!strcmp(text, footer)) return;
    snprintf(footer, sizeof footer, "%s", text);
    kimg d = k_sub(&screen, 0, H - 30, LW, 30), src = k_sub(&left, 0, H - 30, LW, 30);
    k_paste(&d, &src, 0, 0);
    k_text(&d, 18, 6, text, k_font(13, false), 0x96a0c4, "la");
    kfx_dirty(0, H - 30, LW, 30);
}

static void draw_hold(float k)
{
    if (card_ok && k_hold_bar(&screen, HOLD_BAR, k, &hold)) kfx_show(HOLD_BAR[0], HOLD_BAR[1], HOLD_BAR[2] - HOLD_BAR[0], HOLD_BAR[3] - HOLD_BAR[1]);
}

/* ---- each frame */
static void put_label(int sid, int lw, int lh, float x, float y, float gap)   /* (right of it, or left where the right would run off) */
{
    float lx = x + gap + lw <= LW - 2 ? x + gap : x - gap - lw;
    kfx_spr(sid, lx, y - lh / 2.0f - 1, 0);
}

/* comet Encke: its head, and its tail (longer the nearer it is to the Sun) pointing away from the Sun */
static void draw_comet_small(double now, double t)
{
    double x, y; helio("Encke", t, &x, &y);
    double r = hypot(x, y);
    float hx, hy; to_screen(x, y, &hx, &hy);
    double dx = hx - CX, dy = hy - CY, dl = hypot(dx, dy); if (dl == 0) dl = 1;
    dx /= dl; dy /= dl;
    if (r < 2.8) {
        double L = fmin(80.0, 30.0 / pow(r, 1.3)), px = -dy, py = dx;
        static const double LAYERS[4][3] = { { 1.0, 0.13, 18 }, { 0.8, 0.09, 26 }, { 0.55, 0.055, 40 }, { 0.3, 0.03, 60 } };
        kfx_group();
        for (int k = 0; k < 4; k++) {                              /* (layers, fainter as they go out: the tail fades away) */
            double tl = L * LAYERS[k][0], tw = L * LAYERS[k][1];
            float pts[12] = { (float)(hx + px * 1.2), (float)(hy + py * 1.2),
                              (float)(hx + dx * tl * 0.5 + px * tw * 0.8), (float)(hy + dy * tl * 0.5 + py * tw * 0.8),
                              (float)(hx + dx * tl + px * tw), (float)(hy + dy * tl + py * tw), (float)(hx + dx * tl - px * tw), (float)(hy + dy * tl - py * tw),
                              (float)(hx + dx * tl * 0.5 - px * tw * 0.8), (float)(hy + dy * tl * 0.5 - py * tw * 0.8),
                              (float)(hx - px * 1.2), (float)(hy - py * 1.2) };
            kfx_alpha((int)LAYERS[k][2]); kfx_poly(pts, 6, 0xc8e2ff);
        }
        kfx_alpha(256);
    }
    kfx_group(); kfx_spr(SPR_COMET, hx - head_wh[0] / 2.0f, hy - head_wh[1] / 2.0f, 0);
    kfx_group();
    if (body->orbit && !strcmp(body->orbit, "Encke")) {
        kfx_alpha((int)(170 + 80 * sin(now * 4))); kfx_ring(hx, hy, 8, 1.6f, GOLD); kfx_alpha(256);
        put_label(SPR_GOLD + NPLANETS, label_wh[NPLANETS][1][0], label_wh[NPLANETS][1][1], hx, hy, 10);
    } else put_label(SPR_LABEL + NPLANETS, label_wh[NPLANETS][0][0], label_wh[NPLANETS][0][1], hx, hy, 5);
}

static void draw_overview(double now)
{
    kfx_clear();
    double t = T();
    for (int i = 0; i < ASTEROIDS; i++) {                          /* (the belt: each at its own pace, slower further out) */
        double a = asteroids[i].a, ang = asteroids[i].ph + 2 * M_PI * days / (365.25 * pow(a, 1.5));
        float x, y; to_screen(a * cos(ang), a * sin(ang), &x, &y);
        kfx_group(); kfx_dot(x, y, 1.1f, asteroids[i].col);
    }
    kfx_group(); kfx_alpha(46); kfx_dot(CX, CY, 17 + 1.6f * (float)sin(now * 1.7), 0xffbe5a); kfx_alpha(256);
    if (!strcmp(body->key, "sun")) { kfx_group(); kfx_alpha((int)(150 + 90 * sin(now * 3))); kfx_ring(CX, CY, 24 + 2 * (float)sin(now * 3), 2, GOLD); kfx_alpha(256); }
    struct { float x, y; int pi; } where[NPLANETS];
    for (int pi = 0; pi < NPLANETS; pi++) { double x, y; helio(PLANETS[pi], t, &x, &y); to_screen(x, y, &where[pi].x, &where[pi].y); where[pi].pi = pi; }
    for (int i = 1; i < NPLANETS; i++) for (int j = i; j > 0 && where[j].y < where[j - 1].y; j--) {   /* (back to front) */
        __typeof__(where[0]) tmp = where[j]; where[j] = where[j - 1]; where[j - 1] = tmp;
    }
    for (int i = 0; i < NPLANETS; i++) {
        float sx = where[i].x, sy = where[i].y; int pi = where[i].pi;
        int k = ((int)lround(atan2(CY - sy, CX - sx) / (2 * M_PI) * ANGLES) % ANGLES + ANGLES) % ANGLES;   /* (lit from the Sun's side) */
        int w = planet_wh[pi][0], h = planet_wh[pi][1];
        kfx_group(); kfx_spr(SPR_PLANET + pi * ANGLES + k, sx - w / 2.0f, sy - h / 2.0f, 0);
        bool on = body->orbit && !strcmp(body->orbit, PLANETS[pi]);
        if (on) { kfx_alpha((int)(170 + 80 * sin(now * 4))); kfx_ring(sx, sy, (w > h ? w : h) / 2.0f + 5, 1.6f, GOLD); kfx_alpha(256); }
        kfx_group();
        if (on) put_label(SPR_GOLD + pi, label_wh[pi][1][0], label_wh[pi][1][1], sx, sy, w / 2.0f + 4);
        else put_label(SPR_LABEL + pi, label_wh[pi][0][0], label_wh[pi][0][1], sx, sy, w / 2.0f + 1);
    }
    draw_comet_small(now, t);
    kfx_frame();
}

/* loops of glowing gas rising off the Sun's edge, and sinking back */
static void draw_prominences(double t)
{
    double R0 = body->R - 3;
    static const double BASE[4] = { 2.5, 0.55, 4.3, 5.6 };
    for (int i = 0; i < 4; i++) {
        double h = 14 + 10 * (0.5 + 0.5 * sin(t * 0.5 + i * 1.9)), span = 0.07 + 0.015 * (i % 3);
        kfx_group();
        for (int layer = 0; layer < 2; layer++) {
            float rad = layer ? 2.2f : 4.2f; uint32_t col = layer ? 0xffaa5a : 0xff6028;
            kfx_alpha(layer ? 150 : 70);
            for (int k = 0; k < 15; k++) {
                double u = k / 14.0, ang = BASE[i] - span + 2 * span * u, rr = R0 + h * sin(M_PI * u);
                kfx_dot((float)(CX + rr * cos(ang)), (float)(CY - rr * sin(ang)), rad, col);
            }
        }
        kfx_alpha(256);
    }
}

/* gas and dust streaming off the comet down its tails */
static void draw_comet_bits(double t)
{
    double nx = 3 + 112, ny = 5 + 330, th = -30 * RAD;
    for (int i = 0; i < 46; i++) {
        double u = fmod(bits[i].ph + t * bits[i].speed, 1.0), s = 14 + u * 250, x, y, off = bits[i].off; uint32_t col;
        if (bits[i].ion) {
            x = nx + s * cos(th) - off * (3 + 0.045 * s) * sin(th); y = ny + s * sin(th) + off * (3 + 0.045 * s) * cos(th);
            col = 0xaad2ff;
        } else {
            double ang = th + 0.32 + 0.0011 * s + off * (0.09 + 0.0011 * s) * 0.8;
            x = nx + s * cos(ang); y = ny + s * sin(ang); col = 0xffecc8;
        }
        if (x > LW - 4 || y < 4) continue;
        kfx_group(); kfx_alpha((int)(220 * (1 - u))); kfx_dot((float)x, (float)y, 1.4f, col);
    }
    kfx_alpha(256);
}

static void draw_closeup(double now)
{
    const Body *b = body; double t = now - close_at;
    kfx_clear();
    if (!strcmp(b->key, "sun")) draw_prominences(t);
    if (!strcmp(b->key, "comet")) draw_comet_bits(t);
    if (b->iss) {
        double a = t * 2 * M_PI / 4.5, rx = b->R * 1.13, x = CX + rx * cos(a), y = CY - rx * b->k * 1.6 * sin(a);
        if (!(sin(a) > 0 && hypot(x - CX, y - CY) < b->R)) {
            kfx_group(); kfx_alpha(90); kfx_dot((float)x, (float)y, 4, 0xdcecff); kfx_alpha(256); kfx_dot((float)x, (float)y, 1.6f, 0xffffff);
        }
    }
    struct { float y, x; int j; } order[5]; int n = 0;
    for (int j = 0; j < b->nmoons; j++) {
        double a = moon_start[j] + (b->moons[j].backwards ? -1 : 1) * 2 * M_PI * t / moon_secs[j];
        double rx = b->moons[j].rx, x = CX + rx * cos(a), y = CY - rx * b->k * sin(a);
        if (sin(a) > 0 && hypot(x - CX, y - CY) < b->R + moon_wh[j][0][0] / 2.0 - 2) continue;   /* (behind the planet: hidden) */
        order[n].y = (float)y; order[n].x = (float)x; order[n].j = j; n++;
    }
    for (int i = 1; i < n; i++) for (int k = i; k > 0 && order[k].y < order[k - 1].y; k--) { __typeof__(order[0]) tmp = order[k]; order[k] = order[k - 1]; order[k - 1] = tmp; }
    for (int i = 0; i < n; i++) {
        int j = order[i].j, mw = moon_wh[j][0][0], mh = moon_wh[j][0][1], lw = moon_wh[j][1][0];
        float x = order[i].x, y = order[i].y, lx = x - lw / 2.0f;
        if (lx < 2) lx = 2;
        if (lx > LW - lw - 2) lx = LW - lw - 2;
        kfx_group(); kfx_spr(SPR_MOON + 2 * j, x - mw / 2.0f, y - mh / 2.0f, 0);
        kfx_group(); kfx_spr(SPR_MOON + 2 * j + 1, lx, y + mh / 2.0f + 1, 0);
    }
    kfx_frame();
}

static void step(float dt)
{
    double now = k_now();
    days += dt * 365.25 / year_secs();
    double el = now - card_at;
    if (el >= card_secs()) { next_card(); el = 0; }
    else if (phase == OVERVIEW && el >= fmax(9.0, card_secs() * 0.34)) start_closeup();
    long m = (long)floor(k_wall() / 60);
    if (m != card_min) { card_min = m; paint_card(); }
    if (phase == OVERVIEW) { draw_footer(); draw_overview(now); }
    else draw_closeup(now);
}

/* ---- Settings: how fast, how long each card */
static void speed_label(char *b, int n) { snprintf(b, (size_t)n, "Planets go round: %s", SPEED_LABELS[pick("SPEED", "normal", SPEED_KEYS)]); }
static void speed_tap(void) { k_conf_set(&conf, "planetarium.conf", "SPEED", SPEED_KEYS[(pick("SPEED", "normal", SPEED_KEYS) + 1) % 3]); }
static void card_label(char *b, int n) { snprintf(b, (size_t)n, "Each card: %s", CARD_LABELS[pick("CARD", "normal", CARD_KEYS)]); }
static void card_tap(void) { k_conf_set(&conf, "planetarium.conf", "CARD", CARD_KEYS[(pick("CARD", "normal", CARD_KEYS) + 1) % 3]); }
static void show_page(void) { kfx_show(0, 0, 0, 0); kfx_forget(); kp_present(); }
static void settings(void)
{
    static const koption opts[] = { { "speed", speed_label, speed_tap }, { "card", card_label, card_tap } };
    k_settings(&screen, show_page, opts, 2, GOLD, GOLD_TEXT);
    show_left(); paint_card(); kfx_show(PX0, PY0, card_img.w, card_img.h);
}

int planetarium_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_conf_read(&conf, "planetarium.conf");
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    if (kfx_open((e = getenv("PLANET_FB")) && *e ? e : "/dev/fb0") != 0) { printf("planetarium: couldn't open the screen\n"); return 1; }
    kfx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    screen = kfx_screen();
    if (!art_init()) { printf("planetarium: couldn't read art/index.json\n"); return 1; }
    orbits_init();
    stars = k_new(LW, H); overview_base = k_new(LW, H); left = k_new(LW, H); card_img = k_new(PX1 - PX0, PY1 - PY0);
    if (!stars.px || !overview_base.px || !left.px || !card_img.px) { printf("planetarium: no memory\n"); return 1; }
    starfield();
    load_sprites();
    base_unix = k_wall(); days = 0;
    krng rr; k_seed(&rr, 11);
    static const uint32_t ACOL[3] = { 0x968c80, 0x78746e, 0xb0a08c };
    for (int i = 0; i < ASTEROIDS; i++) { asteroids[i].a = k_uniform(&rr, 2.15, 3.3); asteroids[i].ph = k_uniform(&rr, 0, 2 * M_PI); asteroids[i].col = ACOL[k_randrange(&rr, 0, 3)]; }
    make_overview_base();
    hold.shown = -1;
    next_card();
    kfx_show(0, 0, 0, 0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
