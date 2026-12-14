/*
 * Night sky in C: sky.py and astro.py on the kit (kit/), the app on the frame (and a microcontroller's). The stars'
 * twinkling and the lines are fx/skyfx.c; the stars, star pictures and stories are c/skydata.c (made from skydata.py
 * and stories.py by tools/make_sky_c.py). Its functions are sky.py's and astro.py's, under the same names.
 *
 * Not quite the same as sky.py: the Moon's and the planets' little pictures are drawn four times the size and
 * averaged down (Pillow: a Lanczos filter); the kit's Settings pages.
 * Environment as sky.py's: SKY_FB (the screen), APP_SIM, APP_NOW, APP_DATA.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"
#include "skydata.h"

/* fx/skyfx.c */
int sfx_open(const char *fbdev);
void sfx_rotate(int on);
uint32_t *sfx_background(void);
void sfx_show(int x, int y, int w, int h);
void sfx_clip(float x, float y, float r);
void sfx_line(float x0, float y0, float x1, float y1, float width, uint32_t rgb, float alpha, int to_screen);
void sfx_stars_clear(void);
void sfx_star(float x, float y, float r, uint32_t rgb, float amp);
void sfx_twinkle(float t);
void sfx_show_sky(int x, int y, int w, int h, float t);

#define W KIT_W
#define H KIT_H

/* ================================================================ where things are (astro.py)
   Stars (J2000 catalogue places), the Sun, the Moon and the planets, for a time and a place, as altitude and
   azimuth. Planets: JPL's Keplerian elements for 1800-2050 (Standish), Earth's from the same table; no light-time or
   aberration. The Moon: the main terms of its longitude and latitude (about a degree). No precession. */
#define RAD (M_PI / 180)
#define OBLIQUITY (23.43928 * RAD)

enum { MERCURY, VENUS, MARS, JUPITER, SATURN, EARTH };
static const char *const PLANET_NAMES[5] = { "Mercury", "Venus", "Mars", "Jupiter", "Saturn" };   /* (NAKED_EYE) */
/* a, e, i, L, long. perihelion, long. ascending node; and their rates per century (JPL, 1800-2050) */
static const double ELEMENTS[6][2][6] = {
    { { 0.38709927, 0.20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593 },
      { 0.00000037, 0.00001906, -0.00594749, 149472.67411175, 0.16047689, -0.12534081 } },
    { { 0.72333566, 0.00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255 },
      { 0.00000390, -0.00004107, -0.00078890, 58517.81538729, 0.00268329, -0.27769418 } },
    { { 1.52371034, 0.09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891 },
      { 0.00001847, 0.00007882, -0.00813131, 19140.30268499, 0.44441088, -0.29257343 } },
    { { 5.20288700, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909 },
      { -0.00011607, -0.00013253, -0.00183714, 3034.74612775, 0.21252668, 0.20469106 } },
    { { 9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448 },
      { -0.00125060, -0.00050991, 0.00193609, 1222.49362201, -0.41897216, -0.28867794 } },
    { { 1.00000261, 0.01671123, -0.00001531, 100.46457166, 102.93768193, 0.0 },
      { 0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364, 0.0 } },
};

static double pmod(double a, double m) { double r = fmod(a, m); return r < 0 ? r + m : r; }   /* (Python's %) */
static double jd(double t) { return t / 86400.0 + 2440587.5; }                              /* Julian date of a Unix time */
static double lst(double t, double lon) { return pmod(280.46061837 + 360.98564736629 * (jd(t) - 2451545.0) + lon, 360); }

/* (altitude, azimuth) in degrees of a place (ra, dec in degrees); azimuth from north through east */
static void altaz(double ra, double dec, double lst_deg, double lat, double *alt, double *az)
{
    double h = (lst_deg - ra) * RAD, d = dec * RAD, la = lat * RAD;
    double sa = sin(d) * sin(la) + cos(d) * cos(la) * cos(h);
    *alt = asin(fmax(-1.0, fmin(1.0, sa))) / RAD;
    *az = pmod(atan2(-sin(h) * cos(d), cos(la) * sin(d) - sin(la) * cos(d) * cos(h)) / RAD, 360);
}

/* altaz for many places at one time and place, quickly (the trig of the place done once) */
typedef struct { double t, lat, lon, lst, sl, cl; } Sky;
static Sky sky_new(double t, double lat, double lon) { Sky s = { t, lat, lon, lst(t, lon), sin(lat * RAD), cos(lat * RAD) }; return s; }
/* (in single precision: thousands of these a redraw, and a microcontroller's FPU is single precision; a millionth of a
   degree is far less than a pixel) */
static void sky_altaz(const Sky *s, double ra, double dec, double *alt, double *az)
{
    float h = (float)((s->lst - ra) * RAD), dr = (float)(dec * RAD), sd = sinf(dr), cd = cosf(dr), ch = cosf(h);
    float sl = (float)s->sl, cl = (float)s->cl, sa = sd * sl + cd * cl * ch;
    *alt = asinf(fmaxf(-1.0f, fminf(1.0f, sa))) / (float)RAD;
    *az = pmod(atan2f(-sinf(h) * cd, cl * sd - sl * cd * ch) / (float)RAD, 360);
}

/* a planet's heliocentric ecliptic x, y, z (AU) at T Julian centuries from J2000 */
static void helio(int p, double T, double *x, double *y, double *z)
{
    double el[6];
    for (int k = 0; k < 6; k++) el[k] = ELEMENTS[p][0][k] + ELEMENTS[p][1][k] * T;
    double a = el[0], e = el[1], i = el[2], L = el[3], wbar = el[4], node = el[5];
    double M = pmod(L - wbar, 360), w = wbar - node, Mr = M * RAD, E = Mr + e * sin(Mr);
    for (int k = 0; k < 6; k++) E -= (E - e * sin(E) - Mr) / (1 - e * cos(E));
    double xp = a * (cos(E) - e), yp = a * sqrt(1 - e * e) * sin(E);
    w *= RAD; node *= RAD; i *= RAD;
    double cw = cos(w), sw = sin(w), cn = cos(node), sn = sin(node), ci = cos(i), si = sin(i);
    *x = (cw * cn - sw * sn * ci) * xp + (-sw * cn - cw * sn * ci) * yp;
    *y = (cw * sn + sw * cn * ci) * xp + (-sw * sn + cw * cn * ci) * yp;
    *z = (sw * si) * xp + (cw * si) * yp;
}
static void ecl_to_radec(double x, double y, double z, double *ra, double *dec)
{
    double ye = y * cos(OBLIQUITY) - z * sin(OBLIQUITY), ze = y * sin(OBLIQUITY) + z * cos(OBLIQUITY);
    *ra = pmod(atan2(ye, x) / RAD, 360);
    *dec = atan2(ze, hypot(x, ye)) / RAD;
}
/* (ra, dec) of a planet seen from Earth */
static void planet(int p, double t, double *ra, double *dec)
{
    double T = (jd(t) - 2451545.0) / 36525, ex, ey, ez, px, py, pz;
    helio(EARTH, T, &ex, &ey, &ez); helio(p, T, &px, &py, &pz);
    ecl_to_radec(px - ex, py - ey, pz - ez, ra, dec);
}
/* (ra, dec, ecliptic longitude) of the Sun */
static void sun(double t, double *ra, double *dec, double *lon)
{
    double T = (jd(t) - 2451545.0) / 36525, ex, ey, ez;
    helio(EARTH, T, &ex, &ey, &ez);
    ecl_to_radec(-ex, -ey, -ez, ra, dec);
    *lon = pmod(atan2(-ey, -ex) / RAD, 360);
}
/* (ra, dec, ecliptic longitude) of the Moon (its main terms: about a degree) */
static void moon(double t, double *ra, double *dec, double *lon)
{
    double d = jd(t) - 2451545.0;
    double L = 218.316 + 13.176396 * d, M = (134.963 + 13.064993 * d) * RAD, F = (93.272 + 13.229350 * d) * RAD;
    double D = (297.850 + 12.190749 * d) * RAD, Ms = (357.529 + 0.98560028 * d) * RAD;
    double lo = L + 6.289 * sin(M) + 1.274 * sin(2 * D - M) + 0.658 * sin(2 * D) + 0.214 * sin(2 * M) - 0.186 * sin(Ms) - 0.114 * sin(2 * F);
    double la = 5.128 * sin(F) + 0.281 * sin(M + F) + 0.278 * sin(M - F) + 0.173 * sin(2 * D - F);
    double lr = lo * RAD, br = la * RAD;
    ecl_to_radec(cos(br) * cos(lr), cos(br) * sin(lr), sin(br), ra, dec);
    *lon = pmod(lo, 360);
}
/* the Moon's lit fraction (0..1), waxing?, age in days (0..29.5) */
static void moon_phase(double t, double *frac, bool *waxing, double *age)
{
    double ra, dec, ls, lm;
    sun(t, &ra, &dec, &ls); moon(t, &ra, &dec, &lm);
    double el = pmod(lm - ls, 360);
    *frac = (1 - cos(el * RAD)) / 2; *waxing = el < 180; *age = el / 360 * 29.530589;
}
static const char *phase_name(double frac, bool waxing)
{
    if (frac < 0.03) return "New Moon";
    if (frac > 0.97) return "Full Moon";
    if (0.4 < frac && frac < 0.6) return waxing ? "First quarter" : "Last quarter";
    if (frac < 0.5) return waxing ? "Waxing crescent" : "Waning crescent";
    return waxing ? "Waxing gibbous" : "Waning gibbous";
}
/* the direction of an azimuth, in words */
static const char *compass(double az)
{
    static const char *const N[8] = { "north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest" };
    return N[(int)floor(pmod(az + 22.5, 360) / 45)];
}
static const char *height_words(double alt)
{
    if (alt > 70) return "almost straight up";
    if (alt > 45) return "high up";
    if (alt > 20) return "halfway up";
    return "low down";
}
/* The next time after t that the Sun is below alt (civil dusk at -6): searched in 5-minute steps (false if it doesn't
   happen in a day: the far north in summer). */
static bool sun_down_at(double t, double lat, double lon, double alt_below, double *when)
{
    for (int k = 0; k <= 24 * 12; k++) {
        double tt = t + k * 300, ra, dec, l, alt, az;
        sun(tt, &ra, &dec, &l); altaz(ra, dec, lst(tt, lon), lat, &alt, &az);
        if (alt < alt_below) { *when = tt; return true; }
    }
    return false;
}

/* ================================================================ the app (sky.py) */
/* the layout: the dome (the sky) on the left, the card on the right */
#define DCX 240
#define DCY 240
#define DR 214                                  /* the dome: centre and radius (the horizon) */
#define PX0 482
#define PY0 14
#define PX1 786
#define PY1 466                                 /* the card's panel */
#define TX (PX0 + 20)
#define TW (PX1 - PX0 - 40)                     /* its text */
static const int HOLD_BAR[4] = { TX, 92, TX + 120, 95 };   /* press and hold: a bar fills (as in the other apps) */

/* colours */
#define BG 0x050814
#define SKY_TOP 0x060a1e
#define SKY_EDGE 0x142042
#define PANEL 0x101426
#define TEXT 0xf0f2fa
#define DIM 0xc4cade
#define FAINT 0x7882a0
#define GOLD 0xffce54
#define GOLD_TEXT 0x18140a
#define LINE_DIM 0x3e568c
#define LINE_ON 0xffce54

/* places: (name, latitude, longitude); "auto" is the time zone's city */
typedef struct { const char *name; double lat, lon; } Place;
static const Place PLACES[] = {
    { "New York", 40.71, -74.01 }, { "Chicago", 41.88, -87.63 }, { "Denver", 39.74, -104.99 }, { "Phoenix", 33.45, -112.07 },
    { "Los Angeles", 34.05, -118.24 }, { "Anchorage", 61.22, -149.90 }, { "Honolulu", 21.31, -157.86 }, { "Halifax", 44.65, -63.57 },
    { "San Juan", 18.47, -66.11 }, { "Mexico City", 19.43, -99.13 }, { "Orlando", 28.54, -81.38 }, { "London", 51.51, -0.13 },
    { "Paris", 48.86, 2.35 }, { "Athens", 37.98, 23.73 }, { "Dubai", 25.20, 55.27 }, { "Shanghai", 31.23, 121.47 },
    { "Tokyo", 35.68, 139.69 }, { "Sydney", -33.87, 151.21 },
};
#define NPLACES ((int)(sizeof PLACES / sizeof PLACES[0]))
static const char *const ZONE_PLACE[][2] = {
    { "America/New_York", "New York" }, { "America/Chicago", "Chicago" }, { "America/Denver", "Denver" }, { "America/Phoenix", "Phoenix" },
    { "America/Los_Angeles", "Los Angeles" }, { "America/Anchorage", "Anchorage" }, { "Pacific/Honolulu", "Honolulu" },
    { "America/Halifax", "Halifax" }, { "America/Puerto_Rico", "San Juan" }, { "America/Mexico_City", "Mexico City" },
    { "Europe/London", "London" }, { "Europe/Paris", "Paris" }, { "Europe/Athens", "Athens" }, { "Asia/Dubai", "Dubai" },
    { "Asia/Shanghai", "Shanghai" }, { "Asia/Tokyo", "Tokyo" }, { "Australia/Sydney", "Sydney" },
};
static const char *const CARD_KEYS[3] = { "short", "normal", "long" };
static const int CARD_SECS[3] = { 15, 25, 40 };
static const char *const CARD_LABELS[3] = { "Short (15 s)", "Normal (25 s)", "Long (40 s)" };
static const char *const NAMES_KEYS[3] = { "on", "bright", "off" };
static const char *const NAMES_LABELS[3] = { "On", "Bright stars only", "Off" };
#define DRAW_IN 3.0                             /* seconds to draw a star picture's lines, dot to dot */
static const uint32_t PLANET_RGB[5] = { 0xc8beaf, 0xfff6d6, 0xff7850, 0xfadeb4, 0xeed696 };
#define FPS 12                                  /* (the twinkling: plenty, and light on the board) */

/* A star's colour from its colour index: blue-white to orange-red. */
static uint32_t star_rgb(double bv)
{
    double t = fmax(-0.3, fmin(1.8, bv));
    if (t < 0.4) { double k = (t + 0.3) / 0.7; return k_rgb((int)(170 + 85 * k), (int)(196 + 59 * k), 255); }
    double k = (t - 0.4) / 1.4; return k_rgb(255, (int)(255 - 95 * k), (int)(255 - 170 * k));
}

/* A place in the sky on the dome (stereographic: shapes stay right): false well below the horizon. */
static bool project(double alt, double az, double *x, double *y)
{
    if (alt < -25) return false;
    double z = (90 - alt) * RAD, r = DR * tan(z / 2), a = az * RAD;
    *x = DCX - r * sin(a); *y = DCY - r * cos(a);
    return true;
}

static kimg screen, left_bg, card_bg;           /* (base_picture's left half and card: kept for drawing over again) */
#define DOME_X (DCX - DR - 2)
#define DOME_Y (DCY - DR - 2)
#define DOME_S (2 * DR + 4)

/* What never changes: the background, the dome's sky (darkest straight up), the ground round it with the compass,
   the card's panel. */
static void base_picture(kimg *img)
{
    k_fill(img, BG);
    /* the sky: Pillow's radial gradient (0 in the middle, 255 at the edge: the distance times root 2, of 256 px), made
       2 DR across, brightened towards the edge; inside the circle (drawn at 4 times and averaged: its edge smooth) */
    const int S = 2 * DR;
    for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
        /* (in floats, and the 16 samples only on the circle's edge: a microcontroller's FPU is single precision) */
        float cx = (i + 0.5f) * 4 - 2.0f * S, cy = (j + 0.5f) * 4 - 2.0f * S, r2 = cx * cx + cy * cy, R = 2.0f * S;
        int cov = 0;
        if (r2 <= (R - 3) * (R - 3)) cov = 16;
        else if (r2 <= (R + 3) * (R + 3))
            for (int sj = 0; sj < 4; sj++) for (int si = 0; si < 4; si++) {
                float dx = i * 4 + si + 0.5f - R, dy = j * 4 + sj + 0.5f - R;
                if (dx * dx + dy * dy <= R * R) cov++;
            }
        if (!cov) continue;
        float u = (i + 0.5f) * 256.0f / S - 128, v = (j + 0.5f) * 256.0f / S - 128;
        float g = fminf(255.0f, sqrtf(u * u + v * v) * (float)M_SQRT2);
        int m = (int)fminf(255.0f, powf(g / 255, 2.2f) * 330);
        uint32_t c = k_mix(SKY_TOP, SKY_EDGE, m / 255.0f);
        uint32_t *d = &img->px[(size_t)(DCY - DR + j) * img->stride + DCX - DR + i];
        *d = cov == 16 ? c : k_mix(*d, c, cov / 16.0f);
    }
    /* the horizon's glow (a city's light, a little) and the ring of ground round it */
    const int pad = 14, rs = 2 * DR + 4 + 2 * pad, r0 = DCX - DR - 2 - pad, q0 = DCY - DR - 2 - pad;
    kimg ring = k_new_mask(rs, rs);
    if (ring.a) {
        k_ellipse_outline(&ring, pad, pad, pad + 2 * DR + 4, pad + 2 * DR + 4, 255, 3);
        k_blur(&ring, 3);
        for (int k = 0; k < rs * rs; k++) ring.a[k] /= 2;
        k_paste_color(img, k_rgb(70, 90, 140), &ring, r0, q0);
        k_free(&ring);
    }
    static const struct { const char *label; double az; } NESW[4] = { { "N", 0 }, { "E", 90 }, { "S", 180 }, { "W", 270 } };
    for (int k = 0; k < 4; k++) {
        double a = NESW[k].az * RAD, x = DCX - (DR + 9) * sin(a), y = DCY - (DR + 9) * cos(a);
        if (k == 1) x -= 6;
        if (k == 3) x += 6;
        k_text(img, (float)x, (float)y, NESW[k].label, k_font(15, true), k_rgb(150, 165, 205), "mm");
    }
    k_rrect(img, PX0, PY0, PX1, PY1, 18, PANEL);
}

/* a label with a soft dark edge (readable over stars and lines), over the sky at x, y: its size first */
static void label_size(const char *text, int size, bool bold, int *w, int *h)
{
    *w = (int)k_textlength(k_font(size, bold), text) + 8; *h = size + 8;
}
static void label_draw(kimg *dst, const char *text, int size, uint32_t rgb, bool bold, int x, int y)
{
    int w, h; label_size(text, size, bold, &w, &h);
    kimg a = k_new_mask(w, h), halo = k_new_mask(w, h);
    if (a.a && halo.a) {
        k_text(&a, 4, 3, text, k_font(size, bold), 255, "la");
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {     /* (MaxFilter(3), then 3/5 of it) */
            int m = 0;
            for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) {
                int jj = j + dj < 0 ? 0 : j + dj >= h ? h - 1 : j + dj, ii = i + di < 0 ? 0 : i + di >= w ? w - 1 : i + di;
                if (a.a[jj * w + ii] > m) m = a.a[jj * w + ii];
            }
            halo.a[j * w + i] = (uint8_t)(m * 3 / 5);
        }
        k_paste_color(dst, BG, &halo, x, y);    /* (the dark edge under, then the letters: Image.alpha_composite's sum) */
        k_paste_color(dst, rgb, &a, x, y);
    }
    k_free(&a); k_free(&halo);
}

/* The Moon with its phase (lit side on the right when waxing, as seen from the north), over the sky at x, y. */
static void moon_draw(kimg *dst, double frac, bool waxing, int x, int y)
{
    enum { SIZE = 26, S = SIZE * 4 };
    kimg lit = k_new_mask(S, S), dark = k_new_mask(S, S), pic = k_new_layer(S, S);
    if (lit.a && dark.a && pic.px) {
        k_ellipse(&lit, 0, 0, S - 1, S - 1, 255);
        /* the terminator: an ellipse of half-width |1 - 2 frac| across the middle */
        float tw = (float)(fabs(1 - 2 * frac) * S / 2);
        if (waxing) k_rect(&dark, 0, 0, S / 2, S, 255); else k_rect(&dark, S / 2, 0, S, S, 255);
        k_ellipse(&dark, S / 2.0f - tw, 0, S / 2.0f + tw, S - 1, frac < 0.5 ? 255 : 0);
        for (int k = 0; k < S * S; k++) {
            int l = lit.a[k] - dark.a[k]; if (l < 0) l = 0;
            pic.px[k] = k_mix(k_rgb(46, 50, 66), k_rgb(250, 246, 228), l / 255.0f);
            pic.a[k] = lit.a[k];                  /* (the disc) */
        }
        kimg h1 = k_new_layer(S / 2, S / 2), h2 = k_new_layer(SIZE, SIZE);
        if (h1.px && h2.px) { k_half(&pic, &h1); k_half(&h1, &h2); k_paste_layer(dst, &h2, x, y); }
        k_free(&h1); k_free(&h2);
    }
    k_free(&lit); k_free(&dark); k_free(&pic);
}

/* A planet's little picture (Saturn with its rings, Jupiter with its bands), over the sky at x, y. */
static void planet_draw(kimg *dst, int p, int x, int y)
{
    enum { SIZE = 11, K = 4, S = SIZE * K };
    kimg img = k_new_layer(S, S);
    if (!img.px) return;
    uint32_t rgb = PLANET_RGB[p];
    if (p == SATURN) {
        k_ellipse(&img, S * 0.18f, S * 0.18f, S * 0.82f, S * 0.82f, rgb);
        k_arc(&img, 0, S * 0.34f, S - 1, S * 0.66f, 160, 380, k_rgb(255, 240, 200), K * 2);
    } else {
        k_ellipse(&img, S * 0.1f, S * 0.1f, S * 0.9f, S * 0.9f, rgb);
        if (p == JUPITER) for (int k = 0; k < 2; k++) {
            float yy = k ? 0.58f : 0.4f, l[4] = { S * 0.15f, S * yy, S * 0.85f, S * yy };
            k_line(&img, l, 2, K, k_rgb(196, 150, 110));
        }
    }
    kimg h1 = k_new_layer(S / 2, S / 2), h2 = k_new_layer(SIZE, SIZE);
    if (h1.px && h2.px) { k_half(&img, &h1); k_half(&h1, &h2); k_paste_layer(dst, &h2, x, y); }
    k_free(&h1); k_free(&h2); k_free(&img);
}

/* ---------------------------------------------------------------- the app's state */
enum { NONE, CON, PLANET, MOON };
typedef struct { int kind, i; } Card;           /* what the card shows: a star picture (SKY_STORIES' i), a planet (i), the Moon */
static bool same(Card a, Card b) { return a.kind == b.kind && (a.kind == MOON || a.kind == NONE || a.i == b.i); }

static kconf conf;
static Card card = { NONE, 0 };
static double card_at = -1e9, lit_done, t_sky;
static int tour_i = -1;
static long drawn_at = -1;
static bool drawn, live;
static Place where;
static Sky sk;
static khold hold;
static int last_min = -1;
static volatile int quit_;
void sky_stop(void) { quit_ = 1; }

/* the star pictures' lines, as they're drawn now: each figure's segments */
#define MAXSEG 900
static float segs[MAXSEG][4];
static int fig_first[100], fig_n[100];
/* the Moon's and the planets' places (the bodies: for the tour and the card's direction) */
typedef struct { Card c; double x, y, alt, az; } Body;
static Body bodies[6]; static int nbodies;
static const char **star_name;                  /* (by star: its name, or NULL) */

static int story_of(const char *abbr) { for (int i = 0; i < SKY_NSTORIES; i++) if (!strcmp(SKY_STORIES[i].abbr, abbr)) return i; return -1; }
static int con_of(const char *abbr) { for (int i = 0; i < SKY_NCONS; i++) if (!strcmp(SKY_CONS[i].abbr, abbr)) return i; return -1; }
static int fig_of(const char *abbr) { for (int i = 0; i < SKY_NFIGS; i++) if (!strcmp(SKY_FIGS[i].abbr, abbr)) return i; return -1; }

/* -- settings */
static bool place(Place *out)                   /* (true: the time zone's city, "auto") */
{
    const char *p = k_conf_get(&conf, "PLACE", "auto");
    for (int i = 0; i < NPLACES; i++) if (!strcmp(PLACES[i].name, p)) { *out = PLACES[i]; return false; }
    const char *zone = kp_zone(), *name = "New York";
    for (size_t i = 0; i < sizeof ZONE_PLACE / sizeof ZONE_PLACE[0]; i++) if (zone && !strcmp(ZONE_PLACE[i][0], zone)) name = ZONE_PLACE[i][1];
    for (int i = 0; i < NPLACES; i++) if (!strcmp(PLACES[i].name, name)) *out = PLACES[i];
    return true;
}
static int card_mode(void) { const char *v = k_conf_get(&conf, "CARD", "normal"); for (int i = 0; i < 3; i++) if (!strcmp(v, CARD_KEYS[i])) return i; return 1; }
static int card_secs(void) { return CARD_SECS[card_mode()]; }
static int names_mode(void) { const char *v = k_conf_get(&conf, "NAMES", "bright"); for (int i = 0; i < 3; i++) if (!strcmp(v, NAMES_KEYS[i])) return i; return 1; }

/* -- the sky */
/* The time the sky is shown for: now when it's dark (the Sun 6 degrees down), else tonight (an hour after dusk); and
   whether that's now. */
static double sky_time(bool *now)
{
    double t = k_wall(), ra, dec, l, alt, az, dusk;
    Place p; place(&p);
    sun(t, &ra, &dec, &l); altaz(ra, dec, lst(t, p.lon), p.lat, &alt, &az);
    if (alt < -6) { *now = true; return t; }
    *now = false;
    return sun_down_at(t, p.lat, p.lon, -6.0, &dusk) ? dusk + 3600 : t;
}

/* The card's star picture's lines, from frm to upto of the way through them (0..1), in gold. */
static void draw_lit(double upto, bool to_screen, double frm)
{
    if (card.kind != CON || !drawn) return;
    int f = fig_of(SKY_STORIES[card.i].abbr);
    if (f < 0) return;
    int n = fig_n[f];
    for (int k = 0; k < n; k++) {
        const float *s = segs[fig_first[f] + k];
        double s0 = (double)k / n, s1 = (double)(k + 1) / n;     /* (this line's share of the drawing) */
        double lo = fmax(frm, s0), hi = fmin(upto, s1);
        if (hi <= lo) continue;
        double u0 = (lo - s0) * n, u1 = (hi - s0) * n;
        sfx_line((float)(s[0] + (s[2] - s[0]) * u0), (float)(s[1] + (s[3] - s[1]) * u0),
                 (float)(s[0] + (s[2] - s[0]) * u1), (float)(s[1] + (s[3] - s[1]) * u1), 2.4f, LINE_ON, 0.95f, to_screen);
    }
}

/* names: each only where it doesn't cover one already placed */
#define MAXPLACED 300
static double placed[MAXPLACED][4]; static int nplaced;
static bool put(const char *text, int size, uint32_t rgb, bool bold, double x, double y)
{
    int w, h; label_size(text, size, bold, &w, &h);
    double b[4] = { x, y, x + w - 6, y + h - 6 };
    for (int i = 0; i < nplaced; i++)
        if (b[0] < placed[i][2] && placed[i][0] < b[2] && b[1] < placed[i][3] && placed[i][1] < b[3]) return false;
    if (hypot((b[0] + b[2]) / 2 - DCX, (b[1] + b[3]) / 2 - DCY) > DR - 12) return false;
    if (nplaced < MAXPLACED) memcpy(placed[nplaced++], b, sizeof b);
    label_draw(&screen, text, size, rgb, bold, (int)x, (int)y);
    return true;
}

static void paint_card(void);

/* The whole sky again, for the time it's showing (once a minute: it turns a quarter of a degree a minute), with the
   card's star picture lit. */
static void redraw_sky(bool force)
{
    bool now_live; double t = sky_time(&now_live);
    long minute = (long)floor(t / 60);
    if (!force && minute == drawn_at) return;
    drawn_at = minute;
    Place p; place(&p);
    live = now_live; t_sky = t; where = p;
    sk = sky_new(t, p.lat, p.lon);
    kimg dome = k_sub(&left_bg, DOME_X, DOME_Y, DOME_S, DOME_S);
    k_paste(&screen, &dome, DOME_X, DOME_Y);
    /* the star pictures' lines, and where each is */
    int ns = 0;
    for (int f = 0; f < SKY_NFIGS; f++) {
        fig_first[f] = ns; fig_n[f] = 0;
        bool lit = card.kind == CON && !strcmp(SKY_STORIES[card.i].abbr, SKY_FIGS[f].abbr);
        bool story = story_of(SKY_FIGS[f].abbr) >= 0;
        for (int pl = SKY_FIGS[f].first; pl < SKY_FIGS[f].first + SKY_FIGS[f].n; pl++) {
            bool have_prev = false; double px = 0, py = 0;
            for (int k = SKY_POLYS[pl].first; k < SKY_POLYS[pl].first + SKY_POLYS[pl].n; k++) {
                double alt, az, x = 0, y = 0;
                sky_altaz(&sk, SKY_LINE_PTS[k][0], SKY_LINE_PTS[k][1], &alt, &az);
                bool ok = project(alt, az, &x, &y);
                if (ok && have_prev && ns < MAXSEG) { segs[ns][0] = (float)px; segs[ns][1] = (float)py; segs[ns][2] = (float)x; segs[ns][3] = (float)y; ns++; fig_n[f]++; }
                have_prev = ok; px = x; py = y;
            }
        }
        if (!lit && story)                        /* (only the pictures with stories: the rest is clutter) */
            for (int k = fig_first[f]; k < fig_first[f] + fig_n[f]; k++) sfx_line(segs[k][0], segs[k][1], segs[k][2], segs[k][3], 1.2f, LINE_DIM, 0.75f, 0);
    }
    drawn = true;
    /* the stars */
    sfx_stars_clear();
    static struct { double x, y, mag; const char *name; } named[120]; int nnamed = 0;
    for (int i = 0; i < SKY_NSTARS; i++) {
        double ra = SKY_STARS[4 * i] / 100.0, dec = SKY_STARS[4 * i + 1] / 100.0, mag = SKY_STARS[4 * i + 2] / 100.0, bv = SKY_STARS[4 * i + 3] / 100.0;
        double alt, az, x, y;
        sky_altaz(&sk, ra, dec, &alt, &az);
        if (alt < -1) continue;
        project(alt, az, &x, &y);
        double r = fmax(0.35, 3.0 - 0.55 * (mag + 0.5));          /* (Sirius ~3.5 px, a 5th-magnitude star a dim dot) */
        double amp = 0.08 + 0.3 * fmax(0.0, 1 - alt / 35);        /* (twinkling: more near the horizon) */
        sfx_star((float)x, (float)y, (float)r, star_rgb(bv), (float)amp);
        if (star_name[i] && alt > 5 && mag < (names_mode() == 1 ? 1.3 : 2.1) && nnamed < 120) {
            named[nnamed].x = x; named[nnamed].y = y; named[nnamed].mag = mag; named[nnamed].name = star_name[i]; nnamed++;
        }
    }
    /* the lit star picture (drawn over everything, dot to dot when it's new) */
    draw_lit(lit_done, false, 0);
    /* names: the bright stars', then the star pictures' (in capitals, as on a star chart) */
    nplaced = 0;
    /* the Moon, the planets: their dots (no label over them) */
    for (int b = 0; b < 6; b++) {
        double ra, dec, l, alt, az, x, y;
        if (b == 5) moon(t, &ra, &dec, &l); else planet(b, t, &ra, &dec);
        sky_altaz(&sk, ra, dec, &alt, &az);
        if (alt > -2) {
            project(alt, az, &x, &y); double r = b == 5 ? 13 : 6;
            double box[4] = { x - r, y - r, x + r, y + r };
            if (nplaced < MAXPLACED) memcpy(placed[nplaced++], box, sizeof box);
        }
    }
    nbodies = 0;
    {
        double ra, dec, l, alt, az, x, y, frac, age; bool waxing;
        moon(t, &ra, &dec, &l); sky_altaz(&sk, ra, dec, &alt, &az);
        moon_phase(t, &frac, &waxing, &age);
        if (alt > -2) {
            project(alt, az, &x, &y);
            moon_draw(&screen, frac, waxing, (int)(x - 13), (int)(y - 13));
            put("Moon", 12, k_rgb(235, 232, 215), true, x + 14, y - 8);
            bodies[nbodies++] = (Body){ { MOON, 0 }, x, y, alt, az };
        }
    }
    for (int p = 0; p < 5; p++) {
        double ra, dec, alt, az, x, y;
        planet(p, t, &ra, &dec); sky_altaz(&sk, ra, dec, &alt, &az);
        if (alt < 0) continue;
        project(alt, az, &x, &y);
        planet_draw(&screen, p, (int)(x - 5.5), (int)(y - 5.5));
        int lw, lh; label_size(PLANET_NAMES[p], 12, true, &lw, &lh);
        const double at[4][2] = { { 8, -8 }, { 8, 2 }, { -lw - 2, -8 }, { -lw - 2, 2 } };   /* (beside it, wherever there's room) */
        for (int k = 0; k < 4; k++) if (put(PLANET_NAMES[p], 12, PLANET_RGB[p], true, x + at[k][0], y + at[k][1])) break;
        bodies[nbodies++] = (Body){ { PLANET, p }, x, y, alt, az };
    }
    if (names_mode() != 2) {
        for (int i = 0; i < nnamed; i++)
            put(named[i].name, 11, named[i].mag < 1 ? k_rgb(200, 205, 225) : k_rgb(150, 160, 190), false, named[i].x + 4, named[i].y - 3);
        for (int c = 0; c < SKY_NCONS; c++) {
            double alt, az, x, y;
            sky_altaz(&sk, SKY_CONS[c].ra, SKY_CONS[c].dec, &alt, &az);
            int s = story_of(SKY_CONS[c].abbr);
            if (alt < 8 || s < 0 || (card.kind == CON && card.i == s)) continue;
            project(alt, az, &x, &y);
            char up[64]; snprintf(up, sizeof up, "%s", SKY_CONS[c].name);
            for (char *q = up; *q; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
            int lw, lh; label_size(up, 10, false, &lw, &lh);
            put(up, 10, k_rgb(100, 120, 170), false, x - lw / 2.0, y - lh / 2.0);
        }
    }
    sfx_show_sky(DOME_X, DOME_Y, DOME_S, DOME_S, (float)k_now());
    paint_card();
}

/* -- the card */
/* What the tour goes round: the star pictures with stories that are well up, the Moon and the planets that are up, in
   an order that mixes them. */
static int candidates(Card *out)
{
    Card cons[64], others[6]; int nc = 0, no = 0, n = 0;
    for (int s = 0; s < SKY_NSTORIES; s++) {
        int c = con_of(SKY_STORIES[s].abbr); double ra = c >= 0 ? SKY_CONS[c].ra : 0, dec = c >= 0 ? SKY_CONS[c].dec : 0, alt, az;
        sky_altaz(&sk, ra, dec, &alt, &az);
        if (alt > 22) cons[nc++] = (Card){ CON, s };               /* (in STORIES' order: the best known first) */
    }
    for (int b = 0; b < nbodies; b++) if (bodies[b].alt > 4) others[no++] = bodies[b].c;
    int ci = 0, oi = 0;
    while (ci < nc || oi < no) {
        for (int k = 0; k < 2 && ci < nc; k++) out[n++] = cons[ci++];
        if (oi < no) out[n++] = others[oi++];
    }
    if (!n) out[n++] = (Card){ MOON, 0 };
    return n;
}

static void next_card(const Card *pick)
{
    Card c;
    if (!pick) { Card cs[80]; int n = candidates(cs); tour_i = (tour_i + 1) % n; c = cs[tour_i]; }
    else c = *pick;
    Card old = card;
    card = c; card_at = k_now(); lit_done = 0.0;
    if (!same(old, c) && (old.kind == CON || c.kind == CON)) redraw_sky(true);   /* (the old picture back to plain, the new one from nothing) */
    else paint_card();
}

/* the altitude and azimuth of what the card shows */
static bool direction(double *alt, double *az)
{
    if (card.kind == CON) {
        int c = con_of(SKY_STORIES[card.i].abbr);
        if (c < 0) return false;
        sky_altaz(&sk, SKY_CONS[c].ra, SKY_CONS[c].dec, alt, az); return true;
    }
    for (int b = 0; b < nbodies; b++) if (same(bodies[b].c, card)) { *alt = bodies[b].alt; *az = bodies[b].az; return true; }
    return false;
}

static void clock_words(double t, char *buf, size_t n)
{
    ktm lt; k_local(t, &lt);
    snprintf(buf, n, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
}

static void paint_card(void)
{
    if (card.kind == NONE) return;
    k_paste(&screen, &card_bg, PX0, PY0);
    kimg *d = &screen; int x = TX;
    char s[160], lines[8][96];
    /* the time and the place, at the top */
    clock_words(k_wall(), s, sizeof s);
    k_text(d, x, 30, s, k_font(30, true), TEXT, "la");
    char when[48];
    if (live) snprintf(when, sizeof when, "Right now");
    else { char c[24]; clock_words(t_sky, c, sizeof c); snprintf(when, sizeof when, "Tonight at %s", c); }
    snprintf(s, sizeof s, "%s  \xC2\xB7  %s", when, where.name);
    k_text(d, x, 70, s, k_font(13, false), FAINT, "la");
    int y = 112;
    if (!live) {
        int n = k_wrap(SKY_SUN_UP, k_font(13, false), TW, lines, 3);
        for (int i = 0; i < n; i++, y += 17) k_text(d, x, y, lines[i], k_font(13, false), k_rgb(150, 170, 210), "la");
        y += 8;
    }
    const char *kicker, *name, *sub = NULL, *story, *find = NULL; char subbuf[48];
    if (card.kind == CON) {
        const SkyStory *st = &SKY_STORIES[card.i];
        int c = con_of(st->abbr);
        kicker = "STAR PICTURE"; name = st->title; story = st->story; find = st->find;
        if (c >= 0 && !strstr(st->title, SKY_CONS[c].name)) sub = SKY_CONS[c].name;
    } else if (card.kind == PLANET) {
        kicker = "PLANET"; name = PLANET_NAMES[card.i]; story = SKY_PLANET_STORIES[card.i][1];
    } else {
        double f, age; bool wax; moon_phase(t_sky, &f, &wax, &age);
        kicker = "THE MOON"; name = phase_name(f, wax); story = SKY_MOON_STORY;
        snprintf(subbuf, sizeof subbuf, "%d%% lit, %d days old", (int)lround(f * 100), (int)lround(age)); sub = subbuf;
    }
    k_text(d, x, y, kicker, k_font(13, true), GOLD, "la"); y += 20;
    k_text(d, x, y, name, k_font(k_textlength(k_font(24, true), name) <= TW ? 24 : 19, true), TEXT, "la"); y += 32;
    if (sub) { k_text(d, x, y, sub, k_font(13, false), FAINT, "la"); y += 20; }
    y += 4;
    int n = k_wrap(story, k_font(15, false), TW, lines, 8);
    for (int i = 0; i < n; i++, y += 21) k_text(d, x, y, lines[i], k_font(15, false), DIM, "la");
    int bottom = PY1 - 14;
    double alt, az; char look[96]; bool has_look = direction(&alt, &az);
    if (has_look) {
        char where_[32]; if (alt < 75) snprintf(where_, sizeof where_, "in the %s", compass(az)); else snprintf(where_, sizeof where_, "overhead");
        snprintf(look, sizeof look, "Look %s, %s.", height_words(alt), where_);
    }
    int nf = find ? k_wrap(find, k_font(14, false), TW, lines, 3) : 0, nl = nf + (has_look ? 1 : 0);
    int yy = bottom - 19 * nl;
    if (yy > y + 6) {
        for (int i = 0; i < nf; i++, yy += 19) k_text(d, x, yy, lines[i], k_font(14, false), k_rgb(200, 220, 255), "la");
        if (has_look) k_text(d, x, yy, look, k_font(14, true), GOLD, "la");
    }
    sfx_show(PX0, PY0, PX1 - PX0, PY1 - PY0);
    hold.kept = false; hold.shown = -1;          /* (the hold bar is on the card: drawn again) */
}

/* -- Settings */
static void show_page(void) { sfx_show(0, 0, 0, 0); kp_present(); }
static void place_label(char *buf, int size) { Place p; bool a = place(&p); snprintf(buf, (size_t)size, "Place: %s%s", p.name, a ? " (auto)" : ""); }
static void place_tap(void)
{
    const char *cur = k_conf_get(&conf, "PLACE", "auto");
    int i = -1;                                   /* (-1: auto, then the places in turn) */
    for (int k = 0; k < NPLACES; k++) if (!strcmp(PLACES[k].name, cur)) i = k;
    i = i + 1 >= NPLACES ? -1 : i + 1;
    k_conf_set(&conf, "sky.conf", "PLACE", i < 0 ? "auto" : PLACES[i].name);
}
static void names_label(char *buf, int size) { snprintf(buf, (size_t)size, "Star names: %s", NAMES_LABELS[names_mode()]); }
static void names_tap(void) { k_conf_set(&conf, "sky.conf", "NAMES", NAMES_KEYS[(names_mode() + 1) % 3]); }
static void card_label(char *buf, int size) { snprintf(buf, (size_t)size, "Each card: %s", CARD_LABELS[card_mode()]); }
static void card_tap(void) { k_conf_set(&conf, "sky.conf", "CARD", CARD_KEYS[(card_mode() + 1) % 3]); }

static void settings(void)
{
    static const koption opts[3] = { { "place", place_label, place_tap }, { "names", names_label, names_tap }, { "card", card_label, card_tap } };
    sfx_stars_clear();
    k_settings(&screen, show_page, opts, 3, GOLD, GOLD_TEXT);
    k_fill(&screen, BG); k_paste(&screen, &left_bg, 0, 0); k_paste(&screen, &card_bg, PX0, PY0);   /* (base_picture, as kept) */
    sfx_show(0, 0, 0, 0);
    hold.kept = false; hold.shown = -1;
    tour_i = -1;
    redraw_sky(true);
}

static void draw_hold(float k)
{
    if (k_hold_bar(&screen, HOLD_BAR, k, &hold)) sfx_show(HOLD_BAR[0], HOLD_BAR[1], HOLD_BAR[2] - HOLD_BAR[0], HOLD_BAR[3] - HOLD_BAR[1]);
}

/* -- running */
static void step(float dt)
{
    (void)dt;
    /* the lit picture, drawing in */
    double k = fmin(1.0, (k_now() - card_at) / DRAW_IN);
    if (k > lit_done) { draw_lit(k, true, lit_done); lit_done = k; }
    if (k_now() - card_at >= card_secs()) next_card(NULL);
    redraw_sky(false);
    int m = (int)floor(k_wall() / 60);
    if (m != last_min) { last_min = m; paint_card(); }   /* (the time on the card) */
    sfx_twinkle((float)k_now());
}

int sky_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_conf_read(&conf, "sky.conf");
    if (sfx_open((e = getenv("SKY_FB")) && *e ? e : "/dev/fb0") != 0) { printf("sky: couldn't open the screen\n"); return 1; }
    sfx_rotate(kp_rotated());                                  /* (the screen upside down: Device settings > Display) */
    screen = k_view(sfx_background(), W, H, W);
    star_name = calloc((size_t)SKY_NSTARS, sizeof *star_name);
    left_bg = k_new(PX0, H); card_bg = k_new(PX1 - PX0, PY1 - PY0);
    if (!star_name || !left_bg.px || !card_bg.px) { printf("sky: no memory\n"); return 1; }
    for (int i = 0; i < SKY_NNAMES; i++) if (SKY_NAMES[i].i < SKY_NSTARS) star_name[SKY_NAMES[i].i] = SKY_NAMES[i].name;
    double t0 = kp_mono();
    base_picture(&screen);
    double t1 = kp_mono();
    kimg a = k_sub(&screen, 0, 0, PX0, H), b = k_sub(&screen, PX0, PY0, PX1 - PX0, PY1 - PY0);
    k_paste(&left_bg, &a, 0, 0); k_paste(&card_bg, &b, 0, 0);
    sfx_show(0, 0, 0, 0);
    sfx_clip(DCX, DCY, DR - 0.5f);
    hold.shown = -1;
    redraw_sky(true);
    next_card(NULL);
    printf("sky: the background drawn in %d ms, the sky in %d ms\n", (int)((t1 - t0) * 1000), (int)((kp_mono() - t1) * 1000));
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
