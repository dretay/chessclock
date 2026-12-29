/*
 * The countdown (apps/countdown/vacation.py) in C, on the kit: one program for the frame (Linux), the Mac (the
 * previewer, pictures) and the microcontrollers. The drawing is the engine's (apps/system/fx/vacfx.c), as from
 * Python; this decides what to show: the days left, the time of day, when fireworks go off.
 *
 * As vacation.py: the scene set up from its theme.json, the light from the hour, the cards (days; the last day's
 * hours and minutes; "Bon voyage!" after), fireworks at night (random bursts, the nightly show), press and hold for
 * Settings, the backlight eased to the day's or the night's brightness, MagicBand+ cues during a show (the frame: its
 * magicband.py). Not yet: Settings' pages and the screens between countdowns (the Python's, for now).
 *
 * Its settings: countdown.conf in APP_DATA (made the first time, from the runtime's and the app's defaults), with the
 * device's (../device.conf) in place of its own copies of those. The same VACATION_* variables as vacation.py, for the
 * previewer and for trying it: VACATION_APP, VACATION_THEME_DIR, VACATION_FB, VACATION_HOUR, VACATION_DAYLAPSE,
 * VACATION_FRAMES, VACATION_FIREWORKS, VACATION_SHOW, VACATION_LOG_SECS, VACATION_SIM_CLOCK, VACATION_SIM_END,
 * VACATION_RECORD, VACATION_NOW, VACATION_DEMO; the live controls (PREVIEW_DIR's live.json, the board's
 * /tmp/countdown-live.json: the hour, fireworks, the show, birds, dolphins, fireflies, the lights' pattern).
 */
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cd_port.h"
#include "kit.h"
#include "kit_port.h"
#include "vacfx.h"
#include "settings.h"
#include "screens.h"

#define FPS 25
#define HOLD_SECS 2.0         /* press and hold this long for Settings */
#define TAP_SECS 0.3          /* (the bar only appears after this) */
#define SHOW_DURATION 58      /* includes the finale's launches, flight and fading sparks */
#define SWITCH_SECS 0.8       /* a press let go sooner than this is a tap: the next screen */
#define FADE_SECS 0.6         /* the countdown <-> a screen */
#define STILL_LEASE 20        /* seconds the Mac's mirror's "still" lasts without it renewing it */

cd_app cd;                    /* (what the pages and screens see: countdown.h) */

static krng rng;
static double uniform(double a, double b) { return k_uniform(&rng, a, b); }
static int randint(int a, int b) { return k_randint(&rng, a, b); }
static double smooth(double a, double b, double v) { double t = (v - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static const char *env(const char *k) { const char *v = getenv(k); return v && *v ? v : NULL; }

/* ================================================================ files: the app's, its scene's */
static char app_dir[512], runtime_dir[512], theme_dir[700];

static char *slurp(const char *path, long *len) { return cdp_read(path, len); }
static kjson *load_json(const char *path, char **text)
{
    *text = slurp(path, NULL);
    kjson *j = *text ? k_json_parse(*text) : NULL;
    if (!j) fprintf(stderr, "countdown: can't read %s\n", path);
    return j;
}
static double num(const kjson *o, const char *k, double dflt) { return k_json_num(k_json_get(o, k), dflt); }
static const kjson *obj(const kjson *o, const char *k) { const kjson *v = k_json_get(o, k); return v && v->type == KJ_OBJ ? v : NULL; }

/* ================================================================ settings */
static kconf conf;
static const char *DEVICE_KEYS[] = { "TOUCH_X_MIN", "TOUCH_X_MAX", "TOUCH_Y_MIN", "TOUCH_Y_MAX", "TOUCH_SWAP_XY", "DAY_BRIGHTNESS",
                                     "NIGHT_BRIGHTNESS", "NIGHT_START", "NIGHT_END", "CPU_MHZ", "CATALOG_URL", "ROTATE", "ROOM_LIGHT" };
/* countdown.conf the first time: the runtime's (apps/countdown/countdown.conf), then the app's defaults.conf's keys
   it lacks (as apps.settings_file, but for the settings from before apps and another app's, which the frame's Python
   has long since moved) */
static void first_settings(const char *app_name)
{
    static char probe[8];
    if (kp_load("countdown.conf", probe, sizeof probe) >= 0) return;
    char path[800]; long n1 = 0, n2 = 0;
    snprintf(path, sizeof path, "%s/countdown.conf", runtime_dir); char *base = slurp(path, &n1);
    snprintf(path, sizeof path, "%s/defaults.conf", app_dir); char *mine = slurp(path, &n2);
    char *out = malloc((size_t)(n1 + n2 + 64)); int len = 0;
    if (!out) return;
    if (base) { memcpy(out, base, (size_t)n1); len = (int)n1; if (len && out[len - 1] != '\n') out[len++] = '\n'; }
    if (mine) {
        len += sprintf(out + len, "\n# %s's own\n", app_name);
        for (char *line = strtok(mine, "\n"); line; line = strtok(NULL, "\n")) {
            char key[64]; const char *eq = strchr(line, '=');
            bool have = false;
            if (eq && line[0] != '#') {
                snprintf(key, sizeof key, "%.*s=", (int)(eq - line), line);
                for (const char *p = base; p && (p = strstr(p, key)); p++) if (p == base || p[-1] == '\n') { have = true; break; }
            }
            if (!have) len += sprintf(out + len, "%s\n", line);
        }
    }
    kp_save("countdown.conf", out, len);
    printf("countdown: settings for %s started from the defaults\n", app_name);
    free(out); free(base); free(mine);
}
static void read_settings(void)
{
    static kconf device;
    k_conf_read(&conf, "countdown.conf");
    k_conf_read(&device, "../device.conf");
    for (size_t i = 0; i < sizeof DEVICE_KEYS / sizeof *DEVICE_KEYS; i++) {
        const char *v = k_conf_get(&device, DEVICE_KEYS[i], NULL);
        if (v) k_conf_put(&conf, DEVICE_KEYS[i], v);
    }
}
static int minutes(const char *t, int dflt) { int h, m; return t && sscanf(t, "%d:%d", &h, &m) == 2 ? h * 60 + m : dflt; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* what load_conf reads (the settings Settings can change) */
static struct {
    int sail_y, sail_m, sail_d, sail_minutes;
    bool rotated;
    int fw_mode;                         /* 0 random, 1 show, 2 both, 3 off */
    double fw_every, show_at;            /* seconds; hours */
    int day_bright, night_bright, night_start, night_end;
} st;
static const char *app_countdown_time = "16:00";
static double countdown_secs = 60;                   /* the countdown's turn, between the screens' */
static cd_screen playlist[8]; static int nplay, next_screen;
static bool drawn;                                   /* (the first picture's up: the app's service can start fetching) */
static void write_fetch_plan(void);

static void load_conf(void)
{
    const char *trip = k_conf_get(&conf, "TRIP_DATE", NULL);
    if (!trip || !*trip) trip = k_conf_get(&conf, "SAIL_DATE", NULL);
    if (!trip || !*trip) trip = "2027-02-16";
    if (sscanf(trip, "%d-%d-%d", &st.sail_y, &st.sail_m, &st.sail_d) != 3) {
        printf("vacation: TRIP_DATE should look like 2027-02-16; got %s\n", trip);
        ktm t; k_local(k_wall(), &t); st.sail_y = t.year; st.sail_m = t.mon; st.sail_d = t.mday;
    }
    const char *at = k_conf_get(&conf, "TRIP_TIME", NULL);
    if (!at || !*at) at = k_conf_get(&conf, "SAIL_TIME", NULL);
    if (!at || !*at) at = app_countdown_time;
    st.sail_minutes = minutes(at, 16 * 60);
    vfx_lights_rate(atoi(k_conf_get(&conf, "LIGHTS_PER_MIN", "90")));
    const char *d = k_conf_get(&conf, "DITHER", "1");
    vfx_dither(*d && atoi(d) ? atoi(d) : 1);
    st.rotated = !strcmp(k_conf_get(&conf, "ROTATE", "0"), "1");
    vfx_rotate(st.rotated);
    const char *mode = k_conf_get(&conf, "FIREWORKS_MODE", "random");
    st.fw_mode = !strcmp(mode, "show") ? 1 : !strcmp(mode, "both") ? 2 : !strcmp(mode, "off") ? 3 : 0;
    st.fw_every = atof(k_conf_get(&conf, "FIREWORKS_EVERY_MIN", "15")) * 60; if (st.fw_every <= 0) st.fw_every = 900;
    st.show_at = minutes(k_conf_get(&conf, "FIREWORKS_SHOW_TIME", "21:00"), 21 * 60) / 60.0;
    st.day_bright = clampi(atoi(k_conf_get(&conf, "DAY_BRIGHTNESS", "100")), 5, 100);
    st.night_bright = clampi(atoi(k_conf_get(&conf, "NIGHT_BRIGHTNESS", "25")), 5, 100);
    st.night_start = minutes(k_conf_get(&conf, "NIGHT_START", NULL), 21 * 60);
    st.night_end = minutes(k_conf_get(&conf, "NIGHT_END", NULL), 7 * 60);
    /* the app's screens, in turn with the countdown: each for its seconds, while its on/off setting isn't 0 */
    char *end; const char *cs = k_conf_get(&conf, "COUNTDOWN_SECS", "60");
    countdown_secs = strtod(cs, &end); if (end == cs) countdown_secs = 60;
    nplay = cd_screens(playlist, 8); next_screen = 0;
    cd.trip_y = st.sail_y; cd.trip_m = st.sail_m; cd.trip_d = st.sail_d;
    if (drawn) write_fetch_plan();                   /* (a screen switched on or off in Settings) */
}

/* ================================================================ the scene (App.__init__'s vfx calls, in its order) */
static bool fireworks_on = true;
static const struct { const char *name; int bit; } EFFECTS[] = {
    { "water", 1 }, { "wake", 2 }, { "smoke", 4 }, { "gulls", 8 }, { "birds", 8 }, { "dolphins", 16 }, { "raft", 32 },
    { "twinkle", 64 }, { "foam", 128 }, { "fireflies", 256 }, { "mist", 512 } };

/* the points of a list ([[x, y, r], ...]: up to max of them, r as dflt where a point has none) into xyr; how many */
static int points(const kjson *list, int max, int per, int dflt, int *out)
{
    int n = 0;
    for (int i = 0; i < k_json_len(list) && n < max; i++, n++) {
        const kjson *p = k_json_at(list, i);
        for (int j = 0; j < per; j++) out[n * per + j] = j < k_json_len(p) ? (int)k_json_num(k_json_at(p, j), 0) : dflt;
    }
    return n;
}

static void setup_scene(const kjson *s)
{
    const kjson *c = obj(s, "cards");
    fireworks_on = !(k_json_get(s, "fireworks") && k_json_get(s, "fireworks")->type == KJ_FALSE);
    const kjson *eff = k_json_get(s, "effects");
    if (eff) {
        int mask = 0;
        for (int i = 0; i < k_json_len(eff); i++)
            for (size_t j = 0; j < sizeof EFFECTS / sizeof *EFFECTS; j++)
                if (!strcmp(k_json_str(k_json_at(eff, i), ""), EFFECTS[j].name)) mask += EFFECTS[j].bit;
        vfx_effects(mask);
    }
    const kjson *dol = obj(s, "dolphins");
    { int pt[2] = { -1, 0 }; const kjson *ps = k_json_get(dol, "points");
      if (k_json_len(ps)) points(ps, 1, 2, 0, pt);
      vfx_dolphins(pt[0], pt[1], !strcmp(k_json_str(k_json_get(dol, "dir"), ""), "left") ? -1 : 1); }
    const kjson *ff = obj(s, "fireflies");
    if (k_json_len(k_json_get(ff, "points"))) {
        int xyr[48]; int n = points(k_json_get(ff, "points"), 16, 3, 30, xyr);
        vfx_fireflies(n, xyr, (int)(num(ff, "amount", 1.0) * 256));
    }
    const kjson *mi = obj(s, "mist");
    if (k_json_len(k_json_get(mi, "box")) == 4) {
        const kjson *b = k_json_get(mi, "box");
        vfx_mist((int)k_json_num(k_json_at(b, 0), 0), (int)k_json_num(k_json_at(b, 1), 0), (int)k_json_num(k_json_at(b, 2), 0),
                 (int)k_json_num(k_json_at(b, 3), 0), (int)(num(mi, "amount", 1.0) * 256), !strcmp(k_json_str(k_json_get(mi, "when"), ""), "always"));
    }
    const kjson *fo = obj(s, "foam");
    if (k_json_len(k_json_get(fo, "points"))) {
        int xyr[48]; int n = points(k_json_get(fo, "points"), 16, 3, 12, xyr);
        const char *flow = k_json_str(k_json_get(fo, "flow"), "still");
        int f = !strcmp(flow, "left") ? 1 : !strcmp(flow, "right") ? 2 : !strcmp(flow, "falling") ? 3 : !strcmp(flow, "toward") ? 4 : 0;
        vfx_foam(n, xyr, (int)(num(fo, "amount", 1.0) * 256), f);
    }
    const kjson *wa = obj(s, "water");
    vfx_water((int)(num(wa, "strength", 1.0) * 256), (int)(num(wa, "speed", 1.0) * 256));
    const kjson *lo = k_json_get(s, "lights_on");
    vfx_lights_on(lo && lo->type == KJ_NUM ? (int)(lo->num * 1000) : -1);
    const kjson *show = obj(s, "show"), *prog = k_json_get(show, "program");
    { int ids[64]; int n = 0;
      for (; n < k_json_len(prog) && n < 64; n++) ids[n] = (int)k_json_num(k_json_at(prog, n), 0);
      vfx_twinkle_program(ids, n, (int)(num(show, "secs", 12) * 1000)); }
    int stacks[4] = { -50, -50, -50, -50 }, bow[2] = { 799, 479 }, stern[2] = { 0, 479 };
    if (k_json_len(k_json_get(s, "stacks")) >= 2) points(k_json_get(s, "stacks"), 2, 2, 0, stacks);
    if (k_json_len(k_json_get(s, "bow")) == 2) { bow[0] = (int)k_json_num(k_json_at(k_json_get(s, "bow"), 0), 799); bow[1] = (int)k_json_num(k_json_at(k_json_get(s, "bow"), 1), 479); }
    if (k_json_len(k_json_get(s, "stern")) == 2) { stern[0] = (int)k_json_num(k_json_at(k_json_get(s, "stern"), 0), 0); stern[1] = (int)k_json_num(k_json_at(k_json_get(s, "stern"), 1), 479); }
    vfx_scene((int)num(s, "horizon", 0), stacks[0], stacks[1], stacks[2], stacks[3], (int)(num(s, "smoke_scale", 0.8) * 256),
              (int)(num(s, "fireworks_scale", 0.85) * 256), bow[0], bow[1], stern[0], stern[1],
              (int)num(c, "center_x", 400), (int)num(c, "top", 0), (int)num(c, "gap", 0), (int)num(c, "label_gap", 0));
    vfx_cards_scale((int)(num(c, "scale", 1.0) * 256));
    if (num(c, "scale3", 0)) vfx_cards_scale3((int)(num(c, "scale3", 0) * 256));
    int tube[64]; int nt = points(k_json_get(s, "tube"), 32, 2, 0, tube);
    int mast[2] = { -1, 0 };
    const kjson *ma = k_json_get(s, "mast");
    if (k_json_len(ma) == 2) { mast[0] = (int)k_json_num(k_json_at(ma, 0), -1); mast[1] = (int)k_json_num(k_json_at(ma, 1), 0); }
    vfx_ambient(mast[0], mast[1], (int)(num(s, "ambient_scale", 1.0) * 256), nt, tube);
    const kjson *sm = obj(s, "smoke");
    if (k_json_len(k_json_get(sm, "points"))) {
        int xy[16]; int n = points(k_json_get(sm, "points"), 8, 2, 0, xy);
        int rate = (int)num(sm, "rate", 4);
        double dense = num(sm, "density", 1.2 + rate * 0.2);
        vfx_smoke(n, xy, (int)(num(sm, "scale", 0.8) * 256), (int)(num(sm, "wind", 0) * 256), rate, (int)(dense * 256));
    }
    { int bx[64]; int n = points(k_json_get(sm, "behind"), 16, 4, 0, bx); vfx_smoke_behind(n, bx); }
}

/* ================================================================ time: real, a preview's, a pretend hour */
static bool sim;                 /* VACATION_SIM_CLOCK: time steps one frame per frame */
static double sim_clock, wall_base = -1, start_wall, start_mono, fixed_hour = -1, daylapse;
static FILE *record; static const char *fb_path;

static double now_s(void) { return sim ? sim_clock : kp_mono(); }
/* the wall clock (local seconds since 1970: what datetime.now() is), a preview's own from VACATION_NOW */
static double wall_local(void)
{
    double utc = sim || wall_base >= 0 ? (wall_base >= 0 ? wall_base : start_wall) + (sim ? sim_clock : kp_mono() - start_mono) : k_wall();
    return wall_base >= 0 ? utc : utc + kp_utc_offset(utc);   /* (VACATION_NOW is a local time already) */
}

static struct { bool have, hour_set; double hour, fireworks, show, birds, fireflies, dolphins, settings, screen_go; int pattern;   /* (the counters: times in ms, too big for an int) */
                bool windows_hold, stay, still; int screen; double screen_at; } live, live_was;
static double live_mtime_s;           /* (when live.json last changed: the mirror's "still" lasts STILL_LEASE after) */
static double still_until;            /* the mirror's still scene: drawn until then all the same */
static bool go_screen;
static const char *live_path;
static double live_looked = -1e9, live_every = 0.3; static long long live_mtime;

static double hour_at(double t)
{
    if (live.hour_set) return fmod(live.hour, 24);
    if (fixed_hour >= 0) return fmod(fixed_hour + (daylapse ? t / daylapse * 24 : 0), 24);
    double w = wall_local(); return fmod(w, 86400) / 3600;
}

static double set_light(double h)
{
    const double e = -cos(h / 24 * 2 * M_PI), night = smooth(0.22, -0.2, e), dusk = exp(-((e - 0.02) / 0.2) * ((e - 0.02) / 0.2));
    const double wn = night, wu = dusk * (1 - night), wd = fmax(0.0, 1 - wn - wu);
    int q[3] = { (int)nearbyint(wd * 256), (int)nearbyint(wu * 256), (int)nearbyint(wn * 256) };   /* (Python's round: half to even) */
    q[0] += 256 - (q[0] + q[1] + q[2]);
    vfx_light(q[0], q[1], q[2], (int)(smooth(0.35, 0.75, night) * 256), (int)(night * 256), (int)(dusk * 256));
    return night;
}

/* ================================================================ fireworks, the nightly show, MagicBand+ */
#define GOLD 0xFFD278u
#define WHITE 0xFFFFF0u
#define BLUE 0x8CC8FFu
#define LAVENDER 0xDCC2FFu
#define RED 0xFF4659u
#define GREEN 0xA0FF84u
#define PURPLE 0xDC96FFu
static const uint32_t CUE_OPENING[] = { GOLD, WHITE }, CUE_BLUE[] = { BLUE, LAVENDER }, CUE_RED[] = { RED, GOLD },
                      CUE_RAINBOW[] = { GOLD, RED, GREEN, BLUE, PURPLE };
typedef struct { double at; int n, gmin, gmax; const uint32_t *pal; int npal; const char *cue; } volley;
static volley show[48]; static int show_n, show_i;
static struct { double at; char effect[24]; const char *slot; } band[2]; static int band_n, band_i;
static double show_until;

static void magicband(const char *cue, const char *slot) { cdp_band(cue, slot); }

static bool show_active(double t)
{
    if (!show_until) return false;
    if (t < show_until || show_i < show_n || vfx_fireworks_active()) return true;
    show_until = 0;
    return false;
}
static void fireworks(double t, int rockets) { vfx_fireworks(rockets); if (!show_active(t)) magicband("rainbow", NULL); }

static const char *band_effect(const char *key, const char *dflt, char *out, size_t size)
{
    static const char *KNOWN[] = { "opening", "blue", "red", "rainbow", "finale", "green-comet", "crossfade", "off" };
    const char *e = k_conf_get(&conf, key, dflt);
    if (!strcmp(e, "rainbow-cycle")) e = "crossfade";
    bool ok = false;
    for (size_t i = 0; i < sizeof KNOWN / sizeof *KNOWN; i++) if (!strcmp(e, KNOWN[i])) ok = true;
    snprintf(out, size, "%s", ok ? e : dflt);
    return out;
}

static void start_show(double t)
{
    show_until = t + SHOW_DURATION; show_n = show_i = 0; band_n = band_i = 0;
    char opening[24], finale[24];
    band_effect("FIREWORKS_BAND_OPENING", "opening", opening, sizeof opening);
    band_effect("FIREWORKS_BAND_FINALE", "finale", finale, sizeof finale);
    if (strcmp(opening, "off")) { band[band_n].at = t; snprintf(band[band_n].effect, sizeof band[0].effect, "%s", opening); band[band_n++].slot = "opening"; }
    if (strcmp(finale, "off")) { band[band_n].at = t + 38; snprintf(band[band_n].effect, sizeof band[0].effect, "%s", finale); band[band_n++].slot = "finale"; }
    const struct { int start, end; const uint32_t *pal; const char *cue; } parts[] = {
        { 0, 14, CUE_OPENING, "opening" }, { 14, 30, CUE_BLUE, "blue" }, { 30, 48, CUE_RED, "red" } };
    for (int p = 0; p < 3; p++) {
        show[show_n++] = (volley){ t + parts[p].start, 4, 300, 550, parts[p].pal, 2, parts[p].cue };
        for (double at = parts[p].start + uniform(3.5, 6.0); at <= parts[p].end - 3 && show_n < 46; at += uniform(3.5, 6.0))
            show[show_n++] = (volley){ t + at, randint(3, 5), 300, 550, NULL, 0, NULL };
    }
    show[show_n++] = (volley){ t + 48, 30, 90, 170, CUE_RAINBOW, 5, "finale" };
    printf("vacation: fireworks show\n");
}

static void show_step(double t)
{
    while (show_i < show_n && show[show_i].at <= t) {
        const volley *v = &show[show_i++];
        if (v->pal) vfx_fireworks_palette(v->n, v->gmin, v->gmax, v->pal, v->npal);
        else vfx_fireworks_gap(v->n, v->gmin, v->gmax);
    }
    while (band_i < band_n && band[band_i].at <= t) { magicband(band[band_i].effect, band[band_i].slot); band_i++; }
}

/* ================================================================ the live controls (the previewer's, the Mac's Remote) */
static bool want_settings;
static bool jtrue(const kjson *v) { return v && (v->type == KJ_TRUE || (v->type == KJ_NUM && v->num) || (v->type == KJ_STR && *v->str)); }
/* live.json when it's changed: {"hour": h or null, "fireworks": n, "show": n, ...} (counters: each larger value fires
   once). True if the hour changed. */
static bool live_controls(double t)
{
    if (!live_path || (t - live_looked < live_every && t >= live_looked)) return false;
    live_looked = t;
    long long m;
    if (!cdp_changed_at(live_path, &m)) return false;
    live_mtime_s = (double)m / 1e9;
    if (m == live_mtime) return false;
    live_mtime = m;
    char *text = slurp(live_path, NULL); kjson *j = text ? k_json_parse(text) : NULL;
    if (!j) { free(text); return false; }
    live_was = live;
    const kjson *h = k_json_get(j, "hour");
    live.hour_set = h && h->type == KJ_NUM; live.hour = live.hour_set ? h->num : 0;
#define COUNTER(k) live.k = num(j, #k, 0)
    COUNTER(fireworks); COUNTER(show); COUNTER(birds); COUNTER(fireflies); COUNTER(dolphins); COUNTER(settings);
    live.pattern = (int)num(j, "pattern", -1);
    live.windows_hold = jtrue(k_json_get(j, "windows_hold"));
    live.stay = jtrue(k_json_get(j, "stay")); live.still = jtrue(k_json_get(j, "still"));
    live.screen_go = num(j, "screen_go", 0); live.screen = (int)num(j, "screen", 0); live.screen_at = num(j, "screen_at", 0);
    bool old = live.have; live.have = true;
#define FIRED(k) (old && live.k > live_was.k)
    if (FIRED(fireworks)) fireworks(t, randint(4, 7));
    if (FIRED(show)) start_show(t);
    if (FIRED(birds)) vfx_demo(1);
    if (FIRED(fireflies)) vfx_demo(4);
    if (FIRED(dolphins)) vfx_demo(2);
    if (FIRED(fireworks) || FIRED(show) || FIRED(birds) || FIRED(fireflies) || FIRED(dolphins)) still_until = now_s() + 10;   /* (moving: shown) */
    if (FIRED(settings)) want_settings = true;
    if (live.still != live_was.still) still_until = now_s() + 1.5;          /* (and once more, either way) */
    /* show a screen now: app.json's nth (just asked, if the app has only now started) */
    if (live.screen_go && ((old && live.screen_go > live_was.screen_go) || (!old && kp_utc() - live.screen_at < 20))) {
        int hit = -1;
        for (int i = 0; i < nplay && hit < 0; i++) if (playlist[i].at == live.screen) hit = i;
        if (hit >= 0) { next_screen = hit; go_screen = true; }
        else printf("countdown: screen %d isn't showing (turned off in the settings, or it didn't load)\n", live.screen + 1);
    }
    if (live.windows_hold != live_was.windows_hold) vfx_windows_hold(live.windows_hold);
    if (live.pattern != (old ? live_was.pattern : -1)) vfx_twinkle_pin(live.pattern);
    bool moved = !old || live.hour_set != live_was.hour_set || live.hour != live_was.hour;
    k_json_free(j); free(text);
    return moved;
}

/* ================================================================ the backlight: eased to the day's or the night's */
static double bl_shown = -1, bl_at, bl_fade = 1;    /* (bl_fade: 0..1 on top, fading the screen: cd_fade) */
static int bl_percent = 100;
static void apply_backlight(void) { if (!sim) kp_backlight((int)nearbyint(bl_percent * bl_fade)); }
static bool is_night(double t)
{
    int m = (int)(hour_at(t) * 60), a = st.night_start, b = st.night_end;
    return a <= b ? (a <= m && m < b) : (m >= a || m < b);
}
static void update_backlight(double t)
{
    double now = kp_mono();
    if (now - bl_at < 0.25) return;
    double dt = now - bl_at; bl_at = now;
    /* (by the room's light, unless it's a preview, or the Mac's controls have set the hour) */
    const bool room = !sim && !live.hour_set && k_by_room(&conf);
    double target = room ? k_brightness(&conf, k_wall(), st.day_bright, st.night_bright) : is_night(t) ? st.night_bright : st.day_bright;
    /* (eased over a minute by the clock, as the evening comes; by the room at once, as the lights go off: half a second) */
    if (bl_shown < 0) bl_shown = target;
    else { double step = 100.0 / (room ? 0.5 : 60) * fmin(dt, 1.0); bl_shown += fmax(-step, fmin(step, target - bl_shown)); }
    bl_percent = (int)nearbyint(bl_shown); apply_backlight();
}

static void update_backlight(double t);
static double run_start;
static void tick(void)                 /* one step of waiting (in a preview: one recorded frame) */
{
    update_backlight(now_s() - (sim ? 0 : run_start));
    if (sim) {
        if (record) { long n; char *f = slurp(fb_path, &n); if (f) { fwrite(f, 1, (size_t)n, record); fflush(record); free(f); } }
        sim_clock += 1.0 / FPS;
    } else { kp_present(); kp_sleep(0.02); }      /* (a page or a screen, drawn since: a microcontroller's panel is sent it here) */
}

static volatile sig_atomic_t running = 1;
static void on_term(int s) { (void)s; running = 0; }
static bool is_running(void) { return running; }

/* The screen faded to `to` (0 black .. 256), frame(arg) each step keeping what shows moving. With a backlight (the
   frame), the light fades, smoothly, and the picture only twice: black once the light is out (the next screen is drawn
   in the dark), whole again before it comes back; without (a desktop), the picture fades. */
static int fade_lvl = 256;
static void cd_fade(int to, void (*frame)(void *), void *arg)
{
    const int frm = fade_lvl; const double t0 = now_s();
    const bool hw = kp_has_backlight() && !sim;
    if (hw && to > frm) vfx_fade(256);
    while (running) {
        const double k = fmin(1.0, (now_s() - t0) / FADE_SECS);
        if (frame) frame(arg);
        const double lvl = frm + (to - frm) * k;
        if (hw) { bl_fade = lvl / 256; apply_backlight(); } else vfx_fade((int)lvl);
        tick();
        if (k >= 1) break;
    }
    if (hw && to <= 0) vfx_fade(0);
    fade_lvl = to;
}

/* touches as changes: 1 down, 2 up (let go), 0 neither; where */
static bool touch_was;
static int touch_edge(int *x, int *y)
{
    const bool d = kp_touch(x, y);
    if (d == touch_was) return 0;
    touch_was = d;
    return d ? 1 : 2;
}

/* for a screen: a tap let go (1: the next screen, or back to the countdown), held (2: Settings, as on the countdown),
   the fireworks show (3: back to it); the live controls too, while a screen shows */
static double run_t0, screen_press = -1;
static bool screen_tapped;
static int cd_screen_touch(double now)
{
    if (live_path) {
        live_controls(now - run_t0);
        if (show_active(now - run_t0)) { screen_press = -1; screen_tapped = false; return 3; }
        if (want_settings) { screen_press = -1; return 2; }
    }
    int x, y;
    for (int e; (e = touch_edge(&x, &y));) {
        if (e == 1) screen_press = now;
        else { const double was = screen_press; screen_press = -1; if (was >= 0) { screen_tapped = true; return 1; } }
    }
    if (screen_press >= 0 && now - screen_press >= HOLD_SECS) { screen_press = -1; want_settings = true; return 2; }
    return 0;
}

/* the screens' fetchers the switched-on screens need, for the app's service (screens.sh): "name every path" lines.
   It waits for this before fetching anything, so the first fetch (a Python with TLS: several MB) doesn't land while
   the countdown is still loading. */
static void write_fetch_plan(void)
{
    char lines[1024]; int n = 0;
    lines[0] = 0;
    for (int i = 0; i < nplay; i++) {
        bool seen = false;
        for (int j = 0; j < i; j++) if (!strcmp(playlist[j].fetch, playlist[i].fetch)) seen = true;
        if (!seen && n < (int)sizeof lines)
            n += snprintf(lines + n, sizeof lines - (size_t)n, "%s %d %s\n", k_json_str(k_json_get(playlist[i].spec, "type"), ""), playlist[i].every, playlist[i].fetch);
    }
    cdp_fetch_plan(lines);
}


/* the countdown, still moving, while it fades out or in */
static void countdown_frame(void *arg) { const double c0 = *(double *)arg; vfx_frame((int)((long long)((now_s() - c0) * 1000) & 0x3fffffff)); }

/* ================================================================ main */
int countdown_main(void)
{
    const char *a = env("VACATION_APP");
    snprintf(app_dir, sizeof app_dir, "%s", a ? a : ".");                      /* (else the folder it was started in) */
    const char *rt = env("COUNTDOWN_DIR");
    if (rt) snprintf(runtime_dir, sizeof runtime_dir, "%s", rt);
    else { snprintf(runtime_dir, sizeof runtime_dir, "%s/../countdown", app_dir); }
    char path[800], *meta_text, *theme_text;
    snprintf(path, sizeof path, "%s/app.json", app_dir);
    kjson *meta = load_json(path, &meta_text);
    if (!meta) return 1;
    const char *app_name = k_json_str(k_json_get(meta, "name"), k_json_str(k_json_get(meta, "id"), "the app"));
    app_countdown_time = k_json_str(k_json_get(obj(meta, "countdown"), "time"), "16:00");
    first_settings(app_name);
    read_settings();
    const char *mhz = k_conf_get(&conf, "CPU_MHZ", "");
    if (*mhz && !env("VACATION_SIM_CLOCK")) cdp_cpu_mhz(atoi(mhz));

    /* the scene: VACATION_THEME_DIR, or a scene being tried (VACATION_SCENE_DIR), or THEME, else the app's default */
    const kjson *sc = obj(meta, "scene");
    const char *trial = env("VACATION_THEME_DIR") ? env("VACATION_THEME_DIR") : env("VACATION_SCENE_DIR");
    if (trial && cdp_exists(trial)) snprintf(theme_dir, sizeof theme_dir, "%s", trial);
    else {
        const char *dflt = k_json_str(k_json_get(sc, "default"), ""), *name = k_conf_get(&conf, "THEME", "");
        if (!*name) name = dflt;
        snprintf(theme_dir, sizeof theme_dir, "%s/%s/%s", app_dir, k_json_str(k_json_get(sc, "dir"), "scenes"), name);
        if (!cdp_exists(theme_dir)) snprintf(theme_dir, sizeof theme_dir, "%s/%s/%s", app_dir, k_json_str(k_json_get(sc, "dir"), "scenes"), dflt);
    }
    snprintf(path, sizeof path, "%s/theme.json", theme_dir);
    kjson *scene = load_json(path, &theme_text);
    if (!scene) return 1;

    fb_path = env("VACATION_FB") ? env("VACATION_FB") : "/dev/fb0";
    sim = env("VACATION_SIM_CLOCK") != NULL; sim_clock = sim ? atof(env("VACATION_SIM_CLOCK")) : 0;
    /* what the pages and screens see */
    static char ui_dir[600], data_dir[600];
    if (env("VACATION_UI_DIR")) snprintf(ui_dir, sizeof ui_dir, "%s", env("VACATION_UI_DIR"));
    else if (env("SYSTEM_DIR")) snprintf(ui_dir, sizeof ui_dir, "%s/ui", env("SYSTEM_DIR"));
    else snprintf(ui_dir, sizeof ui_dir, "%s/../system/ui", runtime_dir);
    if (env("APP_DATA")) snprintf(data_dir, sizeof data_dir, "%s", env("APP_DATA"));
    else snprintf(data_dir, sizeof data_dir, "/apps/data/%s", k_json_str(k_json_get(meta, "id"), "countdown"));
    cd = (cd_app){ &conf, meta, app_dir, data_dir, ui_dir, theme_dir, runtime_dir, sim, 0, 0, 0, 0, now_s, tick, cd_fade, cd_screen_touch, is_running };
    if (!sim) cdp_clock_restore();
    kp_start();                                            /* (the boot splash stopped) */
    if (vfx_open(fb_path, theme_dir) != 0) { fprintf(stderr, "vacation: couldn't start the display (see above)\n"); return 1; }
    setup_scene(scene);
    load_conf();

    fixed_hour = env("VACATION_HOUR") ? atof(env("VACATION_HOUR")) : -1;
    if (env("PREVIEW_DIR")) { static char lp[600]; snprintf(lp, sizeof lp, "%s/live.json", env("PREVIEW_DIR")); live_path = lp; live_every = 0; }
    else if (env("VACATION_LIVE")) live_path = env("VACATION_LIVE");
    else live_path = cdp_live_file();
    daylapse = env("VACATION_DAYLAPSE") ? atof(env("VACATION_DAYLAPSE")) : 0;
    double log_every = env("VACATION_LOG_SECS") ? atof(env("VACATION_LOG_SECS")) : 60;
    if (env("VACATION_RECORD")) record = fopen(env("VACATION_RECORD"), "ab");
    if (env("VACATION_NOW")) {                              /* (2026-12-16T15:58[:SS]: local) */
        int y, mo, d, h = 0, mi = 0, s = 0;
        if (sscanf(env("VACATION_NOW"), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &s) >= 3)
            wall_base = (double)k_days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
    }
    start_wall = k_wall(); start_mono = kp_mono();
    k_seed(&rng, (uint64_t)(k_wall() * 1000));
    cdp_on_stop(on_term);

    double sim_end = env("VACATION_SIM_END") ? atof(env("VACATION_SIM_END")) : 1e9;
    struct { double at; int what; } demo[16]; int ndemo = 0, idemo = 0;
    if (env("VACATION_DEMO")) {                             /* gulls@2,dolphins@5,raft@8 */
        char buf[256]; snprintf(buf, sizeof buf, "%s", env("VACATION_DEMO"));
        for (char *item = strtok(buf, ","); item && ndemo < 16; item = strtok(NULL, ",")) {
            char *at = strchr(item, '@'); if (!at) continue; *at = 0;
            int w = !strcmp(item, "gulls") ? 1 : !strcmp(item, "dolphins") ? 2 : !strcmp(item, "raft") ? 3 : 0;
            if (w) { demo[ndemo].at = atof(at + 1); demo[ndemo++].what = w; }
        }
    }

    double start = now_s(); run_start = start;
    double hold_start = -1, last_check = -1e9, last_log = start, next_party = 0, next_clock_save = 0;
    int frames = 0, total_frames = 0, errors = 0, days = 0;
    double busy = 0;
    unsigned reference = vfx_selftest();
    int cards_kind = -1, cards_a = -1, cards_b = -1;          /* (0 days, 1 the clock, 2 sailed) */
    double night = cd.night = set_light(hour_at(0));
    double next_fw = uniform(0.3, 1.0) * st.fw_every;
    if (env("VACATION_FIREWORKS")) next_fw = 1.0;
    int shown_on = -1;                                        /* (the day the nightly show last went off) */
    if (env("VACATION_SHOW")) start_show(0.5);
    int stop_after = env("VACATION_FRAMES") ? atoi(env("VACATION_FRAMES")) : 0;
    double next_map = env("VACATION_MAP_AFTER") ? atof(env("VACATION_MAP_AFTER")) : countdown_secs;
    run_t0 = sim ? 0 : start;                                 /* (t = now - run_t0: for the screens' look at the live controls) */
    int still_key[4] = { -9, -9, -9, -9 };

    while (running) {
        double now = now_s(), t = now - (sim ? 0 : start);
        int t_ms = (int)((long long)(t * 1000) & 0x3fffffff);   /* wraps every 12 days; the drawing copes with one odd frame */
        bool moved = live_controls(t);
        if (moved || t - last_check >= (daylapse ? 0.2 : 2.0)) {
            last_check = t;
            double h = hour_at(t); night = cd.night = set_light(h);
            double wall = wall_local();
            int64_t today = (int64_t)floor(wall / 86400), sail_day = k_days_from_civil(st.sail_y, st.sail_m, st.sail_d);
            double left = (double)sail_day * 86400 + st.sail_minutes * 60 - wall;
            int d = today < sail_day ? (int)(sail_day - today) : 0;
            if (left > 24 * 3600) {                               /* days */
                if (cards_kind != 0 || cards_a != d) { vfx_days(d, 1, t_ms + 600); cards_kind = 0; cards_a = d; }
            } else if (left > 0) {                                /* the last day: HH:MM to sailing */
                int mins = (int)ceil(left / 60);
                if (cards_kind != 1 || cards_a != mins / 60 || cards_b != mins % 60) { vfx_clock(mins / 60, mins % 60, 1, t_ms + 600); cards_kind = 1; cards_a = mins / 60; cards_b = mins % 60; }
            } else {                                              /* sailed: "Bon voyage!" */
                if (cards_kind != 2) {
                    vfx_banner(1);
                    if (cards_kind >= 0 && left > -3600 && fireworks_on) start_show(t);   /* just now: a fireworks show */
                    cards_kind = 2;
                }
                if (today == sail_day && t >= next_party && fireworks_on && !show_active(t)) { next_party = t + uniform(120, 300); fireworks(t, randint(4, 7)); }
            }
            days = d;
            if (t >= next_fw) {                                   /* random bursts at night */
                next_fw = t + uniform(0.5, 1.5) * st.fw_every;
                if (night > 0.6 && (st.fw_mode == 0 || st.fw_mode == 2) && fireworks_on && !show_active(t)) fireworks(t, randint(3, 6));
            }
            if (fireworks_on && (st.fw_mode == 1 || st.fw_mode == 2) && shown_on != (int)today && fmod(fmod(h - st.show_at, 24) + 24, 24) < 0.05) {
                shown_on = (int)today; start_show(t);             /* the nightly show */
            }
            if (!sim && t >= next_clock_save) { next_clock_save = t + 300; cdp_clock_save(); }
        }
        show_step(t);
        while (idemo < ndemo && demo[idemo].at <= t) vfx_demo(demo[idemo++].what);
        /* press and hold for Settings: a bar fills under the cards; a tap: the app's screen, now */
        if (sim || total_frames % 2 == 0) {
            int tx, ty;
            for (int e; (e = touch_edge(&tx, &ty));) {
                if (e == 1) { hold_start = now; printf("vacation: press at (%d, %d)\n", tx, ty); }
                else {
                    if (hold_start >= 0 && now - hold_start < SWITCH_SECS && nplay && !show_active(t)) next_map = -1;
                    hold_start = -1; vfx_hold(0);
                }
            }
        }
        if (hold_start >= 0) {
            double k = (now - hold_start - TAP_SECS) / (HOLD_SECS - TAP_SECS);
            int lv = (int)(fmax(0.0, fmin(1.0, k)) * 256);
            vfx_hold(lv ? lv : k > 0 ? 1 : 0);
            if (k >= 1) { hold_start = -1; vfx_hold(0); want_settings = true; }
        }
        if (want_settings) {                                      /* (held on the countdown, or on a screen) */
            want_settings = false;
            bool demo_show = false;
            const int r = cd_settings(&demo_show);
            if (!running) break;
            if (r == CD_SAVED) { read_settings(); load_conf(); cards_kind = -1; last_check = -1e9; }
            if (demo_show) start_show(now_s() - (sim ? 0 : start) + 0.5);       /* the demo show */
            still_until = now_s() + 1.5;                                        /* (the scene again, after Settings) */
            /* (the countdown's time on screen starts again: time in Settings doesn't count, or a screen would come
               straight away) */
            next_map = fmax(next_map, now_s() - (sim ? 0 : start) + countdown_secs);
            int tx, ty; touch_was = kp_touch(&tx, &ty); hold_start = -1;
            continue;
        }
        /* (kept on the countdown through the finale's last sparks, after all volleys are queued) */
        const bool showing = show_active(t);
        if (go_screen && !showing) { go_screen = false; next_map = -1; }
        /* the screens, in turn: (the previewer's "Stay on the scene": none by themselves, a tap still brings one) */
        const bool still = live.still && k_wall() - live_mtime_s < STILL_LEASE;
        if (nplay && t >= next_map && !showing && hold_start < 0 && (next_map < 0 || !(live.stay || still))) {
            double c0 = sim ? 0 : start;
            cd_fade(0, countdown_frame, &c0);                    /* the countdown fades out, */
            for (int i = 0; i < nplay && running; i++) {         /* the screens: each fades in and out by itself; */
                const cd_screen *sc = &playlist[next_screen % nplay]; next_screen++;
                screen_tapped = false;
                cd_screen_run(sc);                               /* a tap on one goes to the next, and from the */
                if (!screen_tapped || want_settings) break;      /* last back to the countdown */
            }
            cd_fade(256, countdown_frame, &c0);                  /* and the countdown comes back */
            next_map = now_s() - (sim ? 0 : start) + countdown_secs;
            frames = 0; busy = 0; last_log = now_s();            /* (the frame-rate log is about the countdown only) */
            still_until = now_s() + 1.5;
            continue;
        }
        if (still && !sim) {                                      /* (Remote mirror: drawn only when something changes) */
            const int key[4] = { cards_kind, cards_a, cards_b, (int)nearbyint(night * 100) };
            if (memcmp(key, still_key, sizeof key)) { memcpy(still_key, key, sizeof key); still_until = now + 1.5; }   /* (a card's flip, the light) */
            if (hold_start < 0 && !showing && now >= still_until) {
                total_frames++;                                   /* (counted all the same: touches are read every other frame) */
                kp_sleep(0.05); frames = 0; busy = 0; last_log = now;
                continue;
            }
        }
        busy += vfx_frame(t_ms); frames++; total_frames++;
        kp_present();
        if (!drawn) { drawn = true; write_fetch_plan(); }         /* (the first picture's up: the service can start fetching) */
        if (stop_after && total_frames >= stop_after) break;
        if (sim) { tick(); if (sim_clock >= sim_end) break; continue; }
        if (now - last_log >= log_every) {
            bool ok = vfx_selftest() == reference; errors += !ok;
            char check[96];
            if (ok) snprintf(check, sizeof check, "self-check ok");
            else snprintf(check, sizeof check, "SELF-CHECK FAILED (%d so far): the CPU is making mistakes", errors);
            printf("vacation: %.1f fps, drawing %.0f%% of the time, %d days, %s\n", frames / (now - last_log), busy / 1e6 / (now - last_log) * 100, days, check);
            if (env("VACATION_STATS")) printf("    %s\n", vfx_stats());
            fflush(stdout);
            frames = 0; busy = 0; last_log = now;
        }
        update_backlight(t);
        double spare = 1.0 / FPS - (kp_mono() - now);
        if (spare > 0) kp_sleep(spare);
    }
    vfx_close();
    if (record) fclose(record);
    k_json_free(scene); free(theme_text); k_json_free(meta); free(meta_text);
    return 0;
}
