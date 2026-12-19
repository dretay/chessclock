/*
 * Earth from space in C: earth.py on the kit (kit/), the app on the frame. The globe is the same fx/earthfx.c; this
 * is the rest: the space behind it, the pin at home, the Space Station and its path, the panel beside it. Its
 * functions are earth.py's, under the same names, in the same order.
 *
 * The maps (earth_day.rgb.gz, earth_night.rgb.gz, countries.idx.gz) are read with zlib, from the app's folder (or
 * apps/earth, run from the repository). The countries' names are countries_gen.h (tools/make_earthdata.py).
 * The Space Station's position (https) is fetched by whichever the machine has of curl, wget (with https) and
 * openssl s_client, every 15 s in a thread of its own, as earth.py's urllib did; with none of those (busybox's wget has
 * no https: the boards), open-notify's position over plain http.
 *
 * Not the same as earth.py: its own random numbers (krng), so other stars and the globe starting at another turn.
 * Environment as earth.py's: EARTH_FB (the screen), EARTH_ISS=lat,lon,up (with APP_SIM), APP_SIM, APP_NOW, APP_SEED,
 * APP_DATA.
 */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef KIT_ASSETS
#include <zlib.h>
#endif
#include "kit.h"
#include "kit_port.h"
#include "kfx.h"
#include "countries_gen.h"

/* fx/earthfx.c */
int efx_maps(const uint8_t *day, const uint8_t *night, int w, int h);
int efx_view(int cx, int cy, int r, float lat0);
void efx_turn(float lon0, float sun_lat, float sun_lon);
void efx_keep_space(void);
void efx_render(void);

#define W KIT_W
#define H KIT_H
#define FPS 15
#define GCX 236                                  /* the globe */
#define GCY 246
#define GR 200
#define PX 476                                   /* the panel's left */
#define TURN_SECS 240                            /* (one turn of the globe, when it's turning) */
#define GLOBE_EVERY 3                            /* (the globe drawn every 3rd frame: 5 a second; it moves about a pixel each time) */
#define MW 1024
#define MH 512
#define ISS_URL "https://api.wheretheiss.at/v1/satellites/25544"
#define ISS_URL_PLAIN "http://api.open-notify.org/iss-now.json"
#define ISS_EVERY 15
#define INC (51.64 * M_PI / 180)                 /* the Space Station's orbit: its tilt, its period */
#define PERIOD 5554.0
#define EARTH_TURN 86164.1
#define BLUE 0x5aa0f0u
#define BLUE_TEXT 0x06101eu
static const int HOLD_BAR[4] = { PX + 10, 76, PX + 170, 79 };
#define FACT_SECS 40
#define RAD(d) ((d) * M_PI / 180)
#define DEG(r) ((r) * 180 / M_PI)

typedef struct { const char *name; double lat, lon; } Place;
static const Place PLACES[] = {
    { "New York", 40.71, -74.01 }, { "Chicago", 41.88, -87.63 }, { "Denver", 39.74, -104.99 }, { "Phoenix", 33.45, -112.07 },
    { "Los Angeles", 34.05, -118.24 }, { "Anchorage", 61.22, -149.90 }, { "Honolulu", 21.31, -157.86 }, { "Halifax", 44.65, -63.57 },
    { "San Juan", 18.47, -66.11 }, { "Mexico City", 19.43, -99.13 }, { "Orlando", 28.54, -81.38 }, { "London", 51.51, -0.13 },
    { "Paris", 48.86, 2.35 }, { "Athens", 37.98, 23.73 }, { "Dubai", 25.20, 55.27 }, { "Shanghai", 31.23, 121.47 },
    { "Tokyo", 35.68, 139.69 }, { "Sydney", -33.87, 151.21 } };
#define NPLACES ((int)(sizeof PLACES / sizeof PLACES[0]))
static const char *const ZONE_PLACE[][2] = {
    { "America/New_York", "New York" }, { "America/Chicago", "Chicago" }, { "America/Denver", "Denver" }, { "America/Phoenix", "Phoenix" },
    { "America/Los_Angeles", "Los Angeles" }, { "America/Anchorage", "Anchorage" }, { "Pacific/Honolulu", "Honolulu" },
    { "America/Halifax", "Halifax" }, { "America/Puerto_Rico", "San Juan" }, { "America/Mexico_City", "Mexico City" },
    { "Europe/London", "London" }, { "Europe/Paris", "Paris" }, { "Europe/Athens", "Athens" }, { "Asia/Dubai", "Dubai" },
    { "Asia/Shanghai", "Shanghai" }, { "Asia/Tokyo", "Tokyo" }, { "Australia/Sydney", "Sydney" } };
/* the world's clocks: name, latitude, longitude, zone, its offset from UTC if it has no summer time (for a board whose
   time zone files don't include it; 99: it has) */
static const struct { const char *name; double lat, lon; const char *zone; int fixed; } WORLD[] = {
    { "London", 51.51, -0.13, "Europe/London", 99 }, { "New York", 40.71, -74.01, "America/New_York", 99 },
    { "Rio de Janeiro", -22.91, -43.17, "America/Sao_Paulo", -3 }, { "Nairobi", -1.29, 36.82, "Africa/Nairobi", 3 },
    { "Tokyo", 35.68, 139.69, "Asia/Tokyo", 9 }, { "Sydney", -33.87, 151.21, "Australia/Sydney", 99 },
    { "Los Angeles", 34.05, -118.24, "America/Los_Angeles", 99 } };
static const char *const FACTS[] = {
    "The Earth turns once a day. Where you are, that's faster than a jet plane: over 1,000 km an hour.",
    "The Space Station goes round the Earth every 90 minutes, so the astronauts see 16 sunrises a day.",
    "Seen from space, the lights of cities show where people live. The dark parts are deserts, forests, mountains and ice.",
    "About seven tenths of the Earth is covered by sea.",
    "When it's day on one side of the Earth, it's night on the other.",
    "The line between day and night is called the terminator. Right on it, the Sun is rising or setting.",
    "The Earth leans over a little as it goes round the Sun. That's why we have summer and winter.",
    "The Space Station is as big as a football field, and you can see it from the ground at dusk, like a moving star.",
    "Light from the Sun takes about 8 minutes to reach the Earth.",
    "The Moon goes round the Earth about once a month, and always shows us the same side.",
};
#define NFACTS ((int)(sizeof FACTS / sizeof FACTS[0]))

static double clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static double pmod(double a, double m) { a = fmod(a, m); return a < 0 ? a + m : a; }

/* where the Sun is overhead (latitude, longitude, degrees) at Unix time wall */
static void sun_overhead(double wall, double *lat, double *lon)
{
    double d = wall / 86400.0 - 10957.5;                           /* days since 2000-01-01 12:00 UTC */
    double g = RAD(pmod(357.529 + 0.98560028 * d, 360)), q = pmod(280.459 + 0.98564736 * d, 360);
    double L = RAD(pmod(q + 1.915 * sin(g) + 0.020 * sin(2 * g), 360)), e = RAD(23.439 - 0.00000036 * d);
    double dec = asin(sin(e) * sin(L)), ra = pmod(DEG(atan2(cos(e) * sin(L), cos(L))), 360);
    double gmst = pmod(280.46061837 + 360.98564736629 * d, 360);
    *lon = pmod(ra - gmst + 540, 360) - 180; *lat = DEG(dec);
}

static double sun_height(double lat, double lon, double slat, double slon)
{
    double a = RAD(lat), b = RAD(slat);
    return sin(a) * sin(b) + cos(a) * cos(b) * cos(RAD(lon - slon));
}

static const char *moon_phase(double wall, double *frac)
{
    static const struct { double age; const char *name; } NAMES[] = {
        { 1.0, "New Moon" }, { 6.4, "a crescent Moon, growing" }, { 8.4, "a half Moon, growing" }, { 13.8, "a gibbous Moon, growing" },
        { 15.8, "a full Moon" }, { 21.1, "a gibbous Moon, shrinking" }, { 23.1, "a half Moon, shrinking" }, { 28.5, "a crescent Moon, shrinking" },
        { 30, "New Moon" } };
    double age = pmod((wall - 947182440) / 86400.0, 29.530588);
    *frac = (1 - cos(age / 29.530588 * 2 * M_PI)) / 2;
    for (int i = 0; i < 9; i++) if (age < NAMES[i].age) return NAMES[i].name;
    return "New Moon";
}

static const char *ocean(double lat, double lon)
{
    if (lat > 66) return "the Arctic Ocean";
    if (lat < -58) return "the Southern Ocean";
    if (30 < lat && lat < 46 && -6 < lon && lon < 36) return "the Mediterranean Sea";
    if (8 < lat && lat < 31 && -98 < lon && lon < -60) return lat < 22 ? "the Caribbean Sea" : "the Gulf of Mexico";
    if (20 <= lon && lon <= 120 && lat < 30) return "the Indian Ocean";
    if (-70 <= lon && lon < 20) return "the Atlantic Ocean";
    if (-100 < lon && lon < -70 && lat > 8) return "the Atlantic Ocean";
    return "the Pacific Ocean";
}

/* ---------------------------------------------------------------- the Space Station: the last fixes from the internet, and its orbit worked out from them */
static struct {
    pthread_mutex_t lock;
    double fix[2][3]; int nfix;                                    /* (time, lat, lon): the older, the newer */
    double alt, speed; bool ok; volatile bool tried; bool running;
} iss = { PTHREAD_MUTEX_INITIALIZER, { { 0 } }, 0, 420.0, 27600.0, false, false, false };

/* the page, by whichever of curl, wget (with https) or openssl s_client is here; into buf. false: none got it.
   Last, where there's no https at all (busybox's wget, as on the boards): open-notify's, over plain http (where it is,
   but not how high or how fast: those as usual) */
static bool fetch(char *buf, int size)
{
#if defined(KIT_NET)
    char err[96];
    char *body = kp_http_get(ISS_URL, "desktop-clock", NULL, err, sizeof err);
    if (!body) { printf("earth: the Space Station: %s\n", err); return false; }
    snprintf(buf, (size_t)size, "%s", body);
    free(body);
    return true;
#elif defined(__linux__) || defined(__APPLE__)
    static const char CMD[] =
        "{ curl -s -m 10 '" ISS_URL "' || wget -q -T 10 -O - '" ISS_URL "' || "
        "printf 'GET /v1/satellites/25544 HTTP/1.0\\r\\nHost: api.wheretheiss.at\\r\\n\\r\\n' | "
        "timeout 10 openssl s_client -quiet -connect api.wheretheiss.at:443 -servername api.wheretheiss.at || "
        "wget -q -T 10 -O - '" ISS_URL_PLAIN "'; } 2>/dev/null";
    FILE *p = popen(CMD, "r");
    if (!p) return false;
    int n = (int)fread(buf, 1, (size_t)size - 1, p);
    pclose(p);
    buf[n > 0 ? n : 0] = 0;
    return n > 0;
#else
    (void)buf; (void)size; return false;
#endif
}

static double num(const kjson *v)                                  /* (a number, or one written as a string) */
{
    const char *s = k_json_str(v, NULL);
    return s ? atof(s) : k_json_num(v, 0);
}

static void *iss_loop(void *arg)
{
    (void)arg;
    for (;;) {
        char buf[4096];
        kjson *j = NULL; char *body;
        if (fetch(buf, sizeof buf) && (body = strchr(buf, '{')) && (j = k_json_parse(body))) {
            const kjson *t = k_json_get(j, "timestamp"), *pos = k_json_get(j, "iss_position"), *at = pos ? pos : j;   /* (open-notify's: in iss_position) */
            const kjson *la = k_json_get(at, "latitude"), *lo = k_json_get(at, "longitude");
            if (t && la && lo) {
                pthread_mutex_lock(&iss.lock);
                if (iss.nfix == 2) memcpy(iss.fix[0], iss.fix[1], sizeof iss.fix[0]);
                double *f = iss.fix[iss.nfix == 2 ? 1 : iss.nfix];
                f[0] = k_json_num(t, 0); f[1] = num(la); f[2] = num(lo);
                if (iss.nfix < 2) iss.nfix++;
                iss.alt = k_json_num(k_json_get(j, "altitude"), 420); iss.speed = k_json_num(k_json_get(j, "velocity"), 27600);
                iss.ok = iss.nfix == 2;
                pthread_mutex_unlock(&iss.lock);
            }
            k_json_free(j);
        } else {
            pthread_mutex_lock(&iss.lock);
            if (iss.nfix && kp_utc() - iss.fix[iss.nfix - 1][0] > 600) iss.ok = false;
            pthread_mutex_unlock(&iss.lock);
        }
        pthread_mutex_lock(&iss.lock); int n = iss.nfix; pthread_mutex_unlock(&iss.lock);
        iss.tried = n != 1;                                         /* (one fix: its way still unknown; another in 3 s) */
        kp_sleep(n == 1 ? 3 : ISS_EVERY);
    }
    return NULL;
}

static void iss_start(bool enabled)
{
    const char *f;
    if (k_sim) {
        if ((f = getenv("EARTH_ISS")) && *f) {
            double la, lo, up; const char *now = getenv("APP_NOW");
            if (sscanf(f, "%lf,%lf,%lf", &la, &lo, &up) == 3) {
                double t = now && *now ? atof(now) : kp_utc();
                double a[3] = { t - 10, la - (up ? 0.6 : -0.6), lo - 0.6 }, b[3] = { t, la, lo };
                memcpy(iss.fix[0], a, sizeof a); memcpy(iss.fix[1], b, sizeof b); iss.nfix = 2; iss.ok = true;
            }
        }
        return;
    }
    if (enabled && !iss.running) {
        pthread_t t;
        if (pthread_create(&t, NULL, iss_loop, NULL) == 0) { pthread_detach(t); iss.running = true; }
    }
}

/* where it is at wall + ahead seconds, from the last fix and its orbit; false if not known */
static bool iss_where(double wall, double ahead, double *lat, double *lon)
{
    pthread_mutex_lock(&iss.lock);
    if (!iss.ok || iss.nfix < 2) { pthread_mutex_unlock(&iss.lock); return false; }
    double la1 = iss.fix[0][1], t0 = iss.fix[1][0], la0 = iss.fix[1][1], lo0 = iss.fix[1][2];
    pthread_mutex_unlock(&iss.lock);
    bool up = la0 >= la1;
    double su = clamp(sin(RAD(la0)) / sin(INC), -1, 1);
    double u = up ? asin(su) : M_PI - asin(su);
    double node = RAD(lo0) - atan2(cos(INC) * sin(u), cos(u));
    double dt = wall + ahead - t0, uu = u + 2 * M_PI * dt / PERIOD;
    *lat = DEG(asin(sin(INC) * sin(uu)));
    *lon = pmod(DEG(node + atan2(cos(INC) * sin(uu), cos(uu)) - 2 * M_PI * dt / EARTH_TURN) + 540, 360) - 180;
    return true;
}

/* ---------------------------------------------------------------- the app */
static kconf conf;
static krng R;
static kimg screen, space;
static uint8_t *countries;
static double tilt, spin0, shown_lon0;
static int frame_n;
static int label_w[2];
static bool panel_ok; static int panel_key[4]; static char panel_place[64];
static khold hold;
static int fact_i; static double fact_at;
static double track_at = -1; static double track[45][2]; static bool track_ok[45];
static volatile int quit_;
void earth_stop(void) { quit_ = 1; }

static bool on(const char *key) { return strcmp(k_conf_get(&conf, key, "1"), "0") != 0; }

static Place home(void)
{
    const char *p = k_conf_get(&conf, "PLACE", "auto"), *zone = kp_zone();
    for (int i = 0; i < NPLACES; i++) if (!strcmp(p, PLACES[i].name)) return PLACES[i];
    for (size_t i = 0; i < sizeof ZONE_PLACE / sizeof ZONE_PLACE[0]; i++)
        if (!strcmp(zone, ZONE_PLACE[i][0])) for (int k = 0; k < NPLACES; k++) if (!strcmp(PLACES[k].name, ZONE_PLACE[i][1])) return PLACES[k];
    return PLACES[0];                                              /* (New York) */
}

static void set_view(void)
{
    tilt = clamp(home().lat * 0.6, -28, 28);
    efx_view(GCX, GCY, GR, (float)RAD(tilt));
}

static double lon0(void)
{
    if (!strcmp(k_conf_get(&conf, "GLOBE", "turn"), "still")) return home().lon;
    return pmod(home().lon + spin0 + k_now() / TURN_SECS * 360, 360);
}

/* screen x, y and whether it's on the side facing us (lift: above the ground, in Earth radii) */
static bool project(double lat, double lon, double l0, double lift, float *sx, float *sy)
{
    double a = RAD(lat), b = RAD(lon - l0);
    double x = cos(a) * sin(b), yy = sin(a), zz = cos(a) * cos(b);
    double t = RAD(tilt), c0 = cos(t), s0 = sin(t);
    double y = yy * c0 - zz * s0, z = yy * s0 + zz * c0;
    *sx = (float)(GCX + x * GR * lift); *sy = (float)(GCY - y * GR * lift);
    return z > -0.02;
}

static const char *place_name(double lat, double lon)
{
    int x = ((int)((lon + 180) / 360 * MW) % MW + MW) % MW, y = (int)clamp((90 - lat) / 180 * MH, 0, MH - 1);
    int i = countries ? countries[y * MW + x] : 0;
    return i && i <= NCOUNTRIES ? COUNTRIES[i - 1] : ocean(lat, lon);
}

/* ---- pictures */
static void space_picture(void)
{
    kimg *d = &space;
    k_fill(d, 0x040610);
    krng r; k_seed(&r, 3);
    static const float RS[4] = { 0.5f, 0.6f, 0.8f, 1.1f };
    for (int i = 0; i < 260; i++) {
        float x = (float)k_uniform(&r, 0, W), y = (float)k_uniform(&r, 0, H), rr = RS[k_randrange(&r, 0, 4)];
        int c = k_randrange(&r, 120, 240);
        k_ellipse(d, x - rr, y - rr, x + rr, y + rr, k_rgb(c, c, c + 20 > 255 ? 255 : c + 20));
    }
    /* the glow round the globe: rings 18 px out to 1, brighter in */
    for (int y = GCY - GR - 19; y <= GCY + GR + 19; y++) for (int x = GCX - GR - 19; x <= GCX + GR + 19; x++) {
        if (x < 0 || y < 0 || x >= W || y >= H) continue;
        double dist = hypot(x - GCX, y - GCY) - GR;
        if (dist > 18.5) continue;
        int k = (int)ceil(dist - 0.5); if (k < 1) k = 1;
        double g = 140 * pow(1 - k / 18.0, 2);
        uint32_t *p = &d->px[(size_t)y * d->stride + x];
        int al = (int)g, q = (int)*p;                              /* (90, 150, 255) over it, g of 255 */
        *p = k_rgb(k_r(q) + (90 - k_r(q)) * al / 255, k_g(q) + (150 - k_g(q)) * al / 255, k_b(q) + (255 - k_b(q)) * al / 255);
    }
    k_ellipse(d, GCX - GR, GCY - GR, GCX + GR, GCY + GR, 0x040610);
    k_rect(d, PX - 8, 0, W, H, 0x080c1a);
}

static void label_picture(int sid, const char *text, uint32_t col)
{
    const kfont *f = k_font(12, true);
    int w = (int)k_textlength(f, text) + 12;
    kimg img = k_new_layer(w, 18);
    if (!img.px) return;
    k_rrect(&img, 0, 0, w - 1, 17, 8, 0);
    for (int i = 0; i < w * 18; i++) if (img.a[i]) img.a[i] = (uint8_t)(img.a[i] * 150 / 255);
    k_text(&img, 6, 2, text, f, col, "la");
    kfx_sprite_img(sid, &img);
    label_w[sid] = w;
    k_free(&img);
}

static int card_y;
static void card(kimg *d, const char *head, const char *body, int lines)
{
    int x = 10, wdt = W - PX - 20;
    k_text(d, x, card_y, head, k_font(12, true), 0xfacc5a, "la"); card_y += 17;
    char l[12][96]; if (lines > 12) lines = 12;
    int n = k_wrap(body, k_font(13, false), wdt, l, lines);
    for (int i = 0; i < n; i++) { k_text(d, x, card_y, l[i], k_font(13, false), 0xe2eaf8, "la"); card_y += 17; }
    card_y += 8;
}

static void hm(char *s, int n, int hour, int min) { snprintf(s, (size_t)n, "%d:%02d %s", hour % 12 ? hour % 12 : 12, min, hour >= 12 ? "PM" : "AM"); }

static void draw_panel(void)
{
    double now = k_now(), wall = k_wall();
    if (now - fact_at > FACT_SECS) { fact_i++; fact_at = now; }
    ktm lt; k_local(wall, &lt);
    double pla = 0, plo = 0;
    bool p = on("ISS") && iss_where(wall, 0, &pla, &plo);
    const char *where = p ? place_name(pla, plo) : "";
    int key[4] = { lt.hour, lt.min, fact_i, p ? -1 : (int)iss.tried };    /* (redrawn only when its words change) */
    if (panel_ok && !memcmp(key, panel_key, sizeof key) && !strcmp(where, panel_place)) return;
    memcpy(panel_key, key, sizeof key); snprintf(panel_place, sizeof panel_place, "%s", where); panel_ok = true;
    kimg d = k_sub(&screen, PX, 0, W - PX, H), sp = k_sub(&space, PX, 0, W - PX, H);
    k_paste(&d, &sp, 0, 0);
    int x = 10, wdt = W - PX - 20;
    Place h = home();
    double slat, slon; sun_overhead(wall, &slat, &slon);
    bool dark = sun_height(h.lat, h.lon, slat, slon) < -0.05;
    char s[400];
    hm(s, sizeof s, lt.hour, lt.min); k_text(&d, x - 2, -4, s, k_font(50, true), 0xf0f6ff, "la");
    snprintf(s, sizeof s, "%s \xC2\xB7 %s", h.name, dark ? "night" : "day"); k_text(&d, x, 56, s, k_font(12, true), 0x96aad2, "la");
    hold.kept = false; hold.shown = -1;
    card_y = 88;
    snprintf(s, sizeof s, "is right overhead above %s. Where it's light on the globe it's day; on the dark side, night.", place_name(slat, slon));
    card(&d, "THE SUN", s, 3);
    double frac; const char *ph = moon_phase(wall, &frac);
    snprintf(s, sizeof s, "Tonight it's %s (%d%% lit).", ph, (int)rint(frac * 100)); card(&d, "THE MOON", s, 2);
    k_text(&d, x, card_y, "ROUND THE WORLD", k_font(12, true), 0xfacc5a, "la"); card_y += 18;
    for (size_t i = 0; i < sizeof WORLD / sizeof WORLD[0]; i++) {
        if (!strcmp(WORLD[i].name, h.name)) continue;
        int off;
        if (!kp_zone_offset(WORLD[i].zone, wall, &off)) off = (WORLD[i].fixed != 99 ? WORLD[i].fixed : (int)rint(WORLD[i].lon / 15)) * 3600;
        double t = pmod(wall + off, 86400);
        bool up = sun_height(WORLD[i].lat, WORLD[i].lon, slat, slon) > -0.05;
        float cx = x + 7, cy = card_y + 8;
        if (up) k_ellipse(&d, cx - 5, cy - 5, cx + 5, cy + 5, 0xffd250);
        else { k_ellipse(&d, cx - 5, cy - 5, cx + 5, cy + 5, 0xdce2f0); k_ellipse(&d, cx - 2, cy - 7, cx + 8, cy + 3, 0x080c1a); }
        k_text(&d, x + 20, card_y, WORLD[i].name, k_font(13, false), 0xe2eaf8, "la");
        hm(s, sizeof s, (int)(t / 3600), (int)(t / 60) % 60); k_text(&d, x + wdt, card_y, s, k_font(13, true), 0xe2eaf8, "ra");
        card_y += 19;
        if (card_y > 330) break;
    }
    card_y += 8;
    if (on("ISS")) {
        if (p) {
            int v = (int)(rint(iss.speed / 100) * 100);
            snprintf(s, sizeof s, "is over %s, %d km up, going %d,%03d km an hour. Its path is the dotted line.", where, (int)rint(iss.alt), v / 1000, v % 1000);
            card(&d, "THE SPACE STATION", s, 3);
        } else if (iss.tried || k_sim) card(&d, "THE SPACE STATION", "can't be found just now: it needs the internet to know where it is.", 2);
        else card(&d, "THE SPACE STATION", "Looking for it\xE2\x80\xA6", 1);
    }
    if (on("FACTS") && card_y < 420) { int n = (H - 10 - card_y - 17) / 17; card(&d, "DID YOU KNOW?", FACTS[fact_i % NFACTS], n > 1 ? n : 1); }
    kfx_dirty(PX, 0, W - PX, H);
}

static void draw_hold(float k)
{
    if (k_hold_bar(&screen, HOLD_BAR, k, &hold)) kfx_show(HOLD_BAR[0], HOLD_BAR[1], HOLD_BAR[2] - HOLD_BAR[0], HOLD_BAR[3] - HOLD_BAR[1]);
}

/* ---- each frame */
static void label(int sid, float x, float y, float gap)       /* (a name beside what it names: right, or left if it'd run into the panel) */
{
    int w = label_w[sid];
    kfx_spr(sid, x + gap + w < PX - 12 ? x + gap : x - gap - w, y, 0);
}

static void step(float dt)
{
    double wall = k_wall();
    draw_panel();
    double slat, slon; sun_overhead(wall, &slat, &slon);
    double l0 = lon0();
    if (frame_n % GLOBE_EVERY == 0) { efx_turn((float)RAD(l0), (float)RAD(slat), (float)RAD(slon)); efx_render(); }
    else l0 = shown_lon0;                                          /* (what's drawn over it goes with the globe as drawn) */
    shown_lon0 = l0; frame_n++;
    kfx_clear();
    Place h = home(); float x, y;
    if (project(h.lat, h.lon, l0, 1.0, &x, &y)) {                 /* home */
        kfx_group(); kfx_shade(512);
        kfx_line(x, y, x, y - 14, 2, 0xf0f0f0); kfx_dot(x, y - 16, 5, 0xe63232); kfx_dot(x - 1.5f, y - 17.5f, 1.6f, 0xffaaaa);
        label(0, x, y - 26, 8);
        kfx_shade(256);
    }
    double pla, plo;                                               /* the Space Station: its path ahead, dotted, and where it is */
    if (on("ISS") && iss_where(wall, 0, &pla, &plo)) {
        if (track_at < 0 || wall - track_at > 20) {                /* (its path ahead: worked out every 20 s) */
            track_at = wall;
            for (int k = 0; k < 45; k++) track_ok[k] = iss_where(wall, (k + 1) * 60.0, &track[k][0], &track[k][1]);
        }
        kfx_group(); kfx_shade(512);
        for (int k = 0; k < 45; k++) { float qx, qy; if (track_ok[k] && project(track[k][0], track[k][1], l0, 1.06, &qx, &qy)) kfx_dot(qx, qy, 1.3f, 0xffeca0); }
        kfx_shade(256);
        float sx, sy;
        if (project(pla, plo, l0, 1.06, &sx, &sy)) {
            kfx_group(); kfx_shade(512);
            kfx_alpha(80); kfx_dot(sx, sy, 9, 0xfff0b4); kfx_alpha(256);
            float a[8] = { sx - 11, sy - 3, sx - 4, sy - 3, sx - 4, sy + 3, sx - 11, sy + 3 }; kfx_poly(a, 4, 0x5a78c8);
            float b[8] = { sx + 4, sy - 3, sx + 11, sy - 3, sx + 11, sy + 3, sx + 4, sy + 3 }; kfx_poly(b, 4, 0x5a78c8);
            kfx_line(sx - 4, sy, sx + 4, sy, 2.2f, 0xe6e6e6); kfx_dot(sx, sy, 2.4f, 0xffffff);
            label(1, sx, sy - 22, 12);
            kfx_shade(256);
        }
    }
    kfx_frame();
}

/* ---- Settings: the globe, home, the Space Station, facts */
static void globe_label(char *b, int n) { snprintf(b, (size_t)n, "Globe: %s", strcmp(k_conf_get(&conf, "GLOBE", "turn"), "turn") ? "Still, over home" : "Turning"); }
static void globe_tap(void) { k_conf_set(&conf, "earth.conf", "GLOBE", strcmp(k_conf_get(&conf, "GLOBE", "turn"), "turn") ? "turn" : "still"); }
static void place_label(char *b, int n)
{
    const char *p = k_conf_get(&conf, "PLACE", "auto");
    if (strcmp(p, "auto")) snprintf(b, (size_t)n, "Home: %s", p); else snprintf(b, (size_t)n, "Home: By the time zone (%s)", home().name);
}
static void place_tap(void)
{
    const char *p = k_conf_get(&conf, "PLACE", "auto"); int i = 0;     /* (auto, then each place) */
    for (int k = 0; k < NPLACES; k++) if (!strcmp(p, PLACES[k].name)) i = k + 1;
    i = (i + 1) % (NPLACES + 1);
    k_conf_set(&conf, "earth.conf", "PLACE", i ? PLACES[i - 1].name : "auto");
}
static void iss_label(char *b, int n) { snprintf(b, (size_t)n, "Space Station: %s", on("ISS") ? "On (uses the internet)" : "Off"); }
static void iss_tap(void) { k_conf_set(&conf, "earth.conf", "ISS", on("ISS") ? "0" : "1"); if (on("ISS")) iss_start(true); }
static void facts_label(char *b, int n) { snprintf(b, (size_t)n, "Facts: %s", on("FACTS") ? "On" : "Off"); }
static void facts_tap(void) { k_conf_set(&conf, "earth.conf", "FACTS", on("FACTS") ? "0" : "1"); }
static void show_page(void) { kfx_show(0, 0, 0, 0); kfx_forget(); kp_present(); }
static void settings(void)
{
    static const koption opts[] = { { "globe", globe_label, globe_tap }, { "place", place_label, place_tap },
                                    { "iss", iss_label, iss_tap }, { "facts", facts_label, facts_tap } };
    k_settings(&screen, show_page, opts, 4, BLUE, BLUE_TEXT);
    set_view();
    k_paste(&screen, &space, 0, 0); kfx_show(0, 0, 0, 0); kfx_forget(); panel_ok = false;
    efx_keep_space(); frame_n = 0;
}

/* a .gz map, all of it (n bytes), from the app's folder or apps/earth */
#ifdef KIT_ASSETS
static uint8_t *read_gz(const char *name, size_t n)
{
    char asset[64]; size_t got;
    snprintf(asset, sizeof asset, "earth/%.*s", (int)(strlen(name) - 3), name);      /* (without its .gz) */
    uint8_t *b = kp_asset_load(asset, &got);
    if (b && got != n) { free(b); b = NULL; }
    return b;
}
#else
static uint8_t *read_gz(const char *name, size_t n)
{
    char path[512]; const char *dirs[] = { getenv("EARTH_DIR"), ".", "apps/earth" };
    for (int i = 0; i < 3; i++) {
        if (!dirs[i]) continue;
        snprintf(path, sizeof path, "%s/%s", dirs[i], name);
        gzFile f = gzopen(path, "rb");
        if (!f) continue;
        uint8_t *b = malloc(n);
        int got = b ? gzread(f, b, (unsigned)n) : 0;
        gzclose(f);
        if (b && got == (int)n) return b;
        free(b);
    }
    return NULL;
}
#endif

int earth_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_conf_read(&conf, "earth.conf");
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    if (kfx_open((e = getenv("EARTH_FB")) && *e ? e : "/dev/fb0") != 0) { printf("earth: couldn't open the screen\n"); return 1; }
    kfx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    screen = kfx_screen();
    uint8_t *day = read_gz("earth_day.rgb.gz", (size_t)MW * MH * 3), *night = read_gz("earth_night.rgb.gz", (size_t)MW * MH * 3);
    if (!day || !night || efx_maps(day, night, MW, MH) != 0) { printf("earth: couldn't read the maps (or no memory for them)\n"); return 1; }
    free(day); free(night);
    countries = read_gz("countries.idx.gz", (size_t)MW * MH);
    iss_start(on("ISS"));
    set_view();
    space = k_new(W, H);
    if (!space.px) { printf("earth: no memory\n"); return 1; }
    space_picture();
    k_paste(&screen, &space, 0, 0); kfx_show(0, 0, 0, 0); efx_keep_space();
    label_picture(0, "Home", 0xf0f6ff); label_picture(1, "Space Station", 0xffeca0);
    hold.shown = -1;
    fact_i = k_randrange(&R, 0, NFACTS); fact_at = k_now();
    spin0 = k_uniform(&R, 0, 360);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
