/* Seed to tree. The native and Python apps share the procedural garden in treefx.c
   and the tree.json save format. TREE_AGE overrides age in simulated time. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"
#include "kfx.h"
#include "../fx/treefx.h"

#define W KIT_W
#define H KIT_H
#define FPS 15
#define GROUND 285
#define TX 400
static const int HEAD[4] = { 10, 6, 322, 96 };
static const int CARD[4] = { 472, 7, 790, 117 };
#define CLOUD_Y0 77
#define CLOUD_Y1 102
static const int HOLD_BAR[4] = { 18, 90, 178, 93 };
#define LEAF_GREEN 0x6ebe5au
#define LEAF_TEXT 0x0c1e0au
static const char *const DAYS_KEYS[3] = { "week", "fortnight", "month" };
static const int DAYS_N[3] = { 7, 14, 30 };
static const char *const DAYS_LABELS[3] = { "A week", "Two weeks", "A month" };
#define REDRAW_SECS 300                                  /* (the tree's picture again: at most this often, unless the stage changes) */
#define FACT_SECS 40

/* the stages: from, name, what's happening */
typedef struct { float from; const char *name, *what; } Stage;
static const Stage STAGES[] = {
    { 0.00f, "Seed", "The seed is in the soil, soaking up water. It swells, and its skin splits." },
    { 0.03f, "Root", "First a root comes out and grows down, to find water and hold the plant in place." },
    { 0.07f, "Sprout", "A shoot pushes up through the soil towards the light, bent like a hook to protect its tip." },
    { 0.11f, "Seedling", "Two seed leaves open first: they carry food from the seed. Then the first real leaves come." },
    { 0.24f, "Sapling", "The stem gets woody and tall. The leaves make food from sunlight, air and water." },
    { 0.42f, "Tree", "Branches spread out to catch as much light as they can. Underground the roots spread just as far." },
    { 0.66f, "Blossom", "Flowers open, and bees come for their nectar, carrying pollen from flower to flower." },
    { 0.76f, "Fruit", "Where each flower was, a fruit grows, with seeds inside. It ripens as it grows." },
    { 0.93f, "Seeds", "The ripe fruit falls. The seeds inside could grow into new trees: one of them will." },
};
#define NSTAGES 9
enum { APPLE, CHERRY, OAK, NKINDS };
static const struct { const char *key, *name; } KINDS[NKINDS] = {
    { "apple", "Apple tree" }, { "cherry", "Cherry tree" }, { "oak", "Oak tree" }
};
static const char *const FACTS[] = {
    "A tree's roots can spread out further than its branches do.",
    "Trees breathe in the air we breathe out, and breathe out the air we breathe in.",
    "You can tell how old a tree is by counting the rings inside its trunk: one ring for each year.",
    "The tallest trees in the world are redwoods: taller than a 30-storey building.",
    "An apple seed takes about 6 to 10 years to grow into a tree that has apples.",
    "An oak tree can make 2,000 acorns in a single year.",
    "Leaves are green because of chlorophyll, which they use to turn sunlight into food.",
    "A big tree drinks hundreds of litres of water on a hot day, through its roots.",
    "Some trees talk to each other underground, through tiny threads of fungus between their roots.",
    "The oldest trees in the world are bristlecone pines: some are nearly 5,000 years old.",
    "Earthworms help trees: their tunnels let air and water into the soil.",
    "Bees carry pollen from flower to flower. Without it, there would be no fruit.",
};
#define NFACTS ((int)(sizeof FACTS / sizeof FACTS[0]))

static int stage_at(double g)
{
    int i = 0;
    for (int k = 0; k < NSTAGES; k++) if (g >= STAGES[k].from) i = k;
    return i;
}

static krng R;
static double uni(double a, double b) { return k_uniform(&R, a, b); }
static kconf conf;
static struct { int kind; double planted; int seed, trees; } state;
static kimg screen, bgpic;
static float clouds[3][4];                               /* x, y, speed, width */
static float worm[4];
static float bees[3][3];
static double rain_at, rain_end;
#define MAXDROPS 400
static float drops[MAXDROPS][3]; static int ndrops;
typedef struct { float x, y, vy; float ground; } Fruit;
static Fruit falling[16], fallen[12]; static int nfalling, nfallen;
static float light_k = -1; static double plant_g = -1, plant_at = -1e9; static int plant_stage = -1;
static bool shown_ok; static int fact_i; static double fact_at;
static char event_head[48], event_body[200]; static bool event_on; static double event_at = -1e9;
static khold hold;
static volatile int quit_;
void tree_stop(void) { quit_ = 1; }

static double cycle_secs(void)
{
    const char *v = k_conf_get(&conf, "DAYS", "fortnight");
    for (int i = 0; i < 3; i++) if (!strcmp(v, DAYS_KEYS[i])) return DAYS_N[i] * 86400.0;
    return 14 * 86400.0;
}
static int total_days(void) { return (int)(cycle_secs() / 86400); }
static double g_(void) { return (k_wall() - state.planted) / cycle_secs(); }
static bool facts_on(void) { return strcmp(k_conf_get(&conf, "FACTS", "1"), "0") != 0; }

/* ---- keeping it: tree.json, as tree.py's */
static void save(void)
{
    if (k_sim > 0) return;
    char b[200];
    int n = snprintf(b, sizeof b, "{\"kind\": \"%s\", \"planted\": %.17g, \"seed\": %d, \"trees\": %d}", KINDS[state.kind].key, state.planted, state.seed, state.trees);
    kp_save("tree.json", b, n);
}

static void load(void)
{
    char text[1024]; int len = kp_load("tree.json", text, sizeof text - 1);
    kjson *s = NULL;
    if (len > 0) { text[len] = 0; s = k_json_parse(text); }
    int kind = -1;
    const char *ks = s ? k_json_str(k_json_get(s, "kind"), "") : "";
    for (int i = 0; i < NKINDS; i++) if (!strcmp(ks, KINDS[i].key)) kind = i;
    if (kind < 0) { state.kind = APPLE; state.planted = k_wall(); state.seed = k_randrange(&R, 0, 1 << 30); state.trees = 0; }
    else {
        state.kind = kind; state.planted = k_json_num(k_json_get(s, "planted"), k_wall());
        state.seed = (int)k_json_num(k_json_get(s, "seed"), 1); state.trees = (int)k_json_num(k_json_get(s, "trees"), 0);
    }
    k_json_free(s);
    const char *e = getenv("TREE_AGE");
    if (k_sim > 0 && e && *e) state.planted = k_wall() - atof(e) * cycle_secs();
    save();
}

static void update_plant(bool force);
static void say(const char *head, const char *body)
{
    snprintf(event_head, sizeof event_head, "%s", head); snprintf(event_body, sizeof event_body, "%s", body);
    event_on = true; event_at = k_now(); shown_ok = false;
}

static void next_tree(void)
{
    int k = (state.kind + 1) % NKINDS;
    state.kind = k; state.planted = k_wall(); state.seed = k_randrange(&R, 0, 1 << 30); state.trees++;
    save();
    nfallen = nfalling = 0;
    char body[200]; char lower[32]; int i = 0;
    for (; KINDS[k].name[i] && i < 31; i++) lower[i] = (char)(KINDS[k].name[i] >= 'A' && KINDS[k].name[i] <= 'Z' ? KINDS[k].name[i] + 32 : KINDS[k].name[i]);
    lower[i] = 0;
    snprintf(body, sizeof body, "A seed from the last tree's fruit is in the soil. This time it's %s%s.", k == OAK ? "an " : "a ", lower);
    say("A new seed", body);
    update_plant(true);
}

/* ---- pictures */
static void compose(bool force);
static void update_plant(bool force)
{
    double g = g_();
    if (g >= 1.0 && k_sim <= 0) { next_tree(); return; }
    int st = stage_at(g);
    if (!force && st == plant_stage && k_now() - plant_at < REDRAW_SECS) return;
    if (st != plant_stage && plant_stage >= 0) say(STAGES[st].name, STAGES[st].what);
    plant_stage = st; plant_g = g; plant_at = k_now();
    compose(true);
}

static void compose(bool force)
{
    float k = rintf((float)k_daylight(k_wall()) * 20) / 20;
    if (!force && k == light_k) return;
    light_k = k;
    ktm lt; k_local(k_wall(), &lt);
    tree_scene(bgpic.px, NULL, 0, state.kind, state.seed, (float)plant_g, k, lt.hour + lt.min / 60.f);
    for (int i = 0; i < NSTAGES; i++) {
        int x = 68 + 83 * i;
        bool on = i == plant_stage;
        k_rrect(&bgpic, x-37, 446, x+37, 448, 1, on ? 0xffd674 : i < plant_stage ? 0x9fb97c : 0x67574a);
        k_text(&bgpic, x, 453, STAGES[i].name, k_font(13, on), on ? 0xffda86 : 0xf2eade, "ma");
    }
    kfx_light_k(0.35f + 0.65f * k, 0x0c142c);
    k_paste(&screen, &bgpic, 0, 0); kfx_dirty(0, 0, W, H);
    shown_ok = false;
}

/* ---- Time, day and the fact card */
static void draw_top(void)
{
    ktm lt; k_local(k_wall(), &lt);
    double now = k_now();
    if (event_on && now - event_at > 20) { event_on = false; shown_ok = false; }
    if (!event_on && now - fact_at > FACT_SECS) { fact_i++; fact_at = now; shown_ok = false; }
    int day = (int)floor((k_wall() - state.planted) / 86400) + 1, total = total_days();
    static int key[7];
    int k2[7] = { lt.hour, lt.min, day, plant_stage, (int)(light_k * 20), state.kind, ((int)(now / 20)) % 2 };
    if (shown_ok && !memcmp(key, k2, sizeof key)) return;
    memcpy(key, k2, sizeof key); shown_ok = true;

    kimg img = k_sub(&screen, HEAD[0], HEAD[1], HEAD[2] - HEAD[0], HEAD[3] - HEAD[1]), pic = k_sub(&bgpic, HEAD[0], HEAD[1], img.w, img.h);
    k_paste(&img, &pic, 0, 0);
    uint32_t ink = 0xfffdf5, sub = 0xfff5dc;
    char s[160]; snprintf(s, sizeof s, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
    k_text(&img, 6, -6, s, k_font(54, true), ink, "la");
    snprintf(s, sizeof s, "%s  \xC2\xB7  day %d of %d", KINDS[state.kind].name, day < total ? day : total, total);
    k_text(&img, 9, 60, s, k_font(13, true), sub, "la");
    hold.kept = false; hold.shown = -1;
    kfx_dirty(HEAD[0], HEAD[1], img.w, img.h);
    kimg d = k_sub(&screen, CARD[0], CARD[1], CARD[2] - CARD[0], CARD[3] - CARD[1]); pic = k_sub(&bgpic, CARD[0], CARD[1], d.w, d.h);
    k_paste(&d, &pic, 0, 0);
    const char *head, *body;
    if (event_on) { head = event_head; body = event_body; }
    else if (facts_on() && ((long)(now / 20)) % 2) { head = "TREE FACT"; body = FACTS[fact_i % NFACTS]; }
    else { head = STAGES[plant_stage].name; body = STAGES[plant_stage].what; }
    char lines[5][96]; const kfont *f = k_font(13, false);
    int n = k_wrap(body, f, d.w - 24, lines, 5);
    k_rrect_blend(&d, 0, 0, d.w - 1, 30 + 17 * n, 10, 0x0c2230, 172);
    char up[48]; int i = 0;
    for (; head[i] && i < 47; i++) up[i] = (char)(head[i] >= 'a' && head[i] <= 'z' ? head[i] - 32 : head[i]);
    up[i] = 0;
    k_text(&d, 12, 7, up, k_font(13, true), 0xffda86, "la");
    for (int j = 0; j < n; j++) k_text(&d, 12, 26 + j * 17, lines[j], f, 0xf0f8f0, "la");
    kfx_dirty(CARD[0], CARD[1], d.w, d.h);
}

static void draw_hold(float k)
{
    if (k_hold_bar(&screen, HOLD_BAR, k, &hold)) kfx_show(HOLD_BAR[0], HOLD_BAR[1], HOLD_BAR[2] - HOLD_BAR[0], HOLD_BAR[3] - HOLD_BAR[1]);
}

/* ---- what moves */
static void draw(bool raining, bool bloom);
static void step(float dt)
{
    double now = k_now(), g = g_();
    update_plant(false); compose(false); draw_top();
    for (int i = 0; i < 3; i++) {
        float *c = clouds[i];
        c[0] += c[2] * dt;
        if (c[0] > W + 10) { c[0] = -c[3] - (float)uni(0, 200); c[1] = (float)uni(CLOUD_Y0, CLOUD_Y1); }
    }
    bool raining = now < rain_end;
    if (now >= rain_at) {
        rain_end = now + uni(60, 150); rain_at = rain_end + uni(1800, 4800);
        say("Rain!", "The roots drink the rain soaking into the soil, and carry it all the way up to the leaves.");
    }
    if (raining) for (int i = 0; i < (int)(dt * 90) && ndrops < MAXDROPS; i++) { drops[ndrops][0] = (float)uni(170, 660); drops[ndrops][1] = (float)uni(168, 190); drops[ndrops][2] = (float)uni(320, 420); ndrops++; }
    int keep = 0;
    for (int i = 0; i < ndrops; i++) { drops[i][1] += drops[i][2] * dt; if (drops[i][1] < GROUND + 2) memmove(drops[keep++], drops[i], sizeof drops[0]); }
    ndrops = keep;
    float *w = worm;
    w[2] += dt * 0.8f; w[0] += w[3] * dt * 4;
    if (w[0] < 40 || w[0] > W - 40 || k_random(&R) < dt / 60.0) w[3] = -w[3];
    w[1] = fmaxf(360, fminf(434, w[1] + sinf(w[2] * 0.3f) * dt * 2));
    bool bloom = 0.67 < g && g < 0.79;
    for (int i = 0; i < 3; i++) {
        float *b = bees[i];
        b[2] += dt;
        if (bloom && light_k > 0.5f) {
            b[0] += cosf(b[2] * 1.3f) * dt * 60 + sinf(b[2] * 5.1f) * dt * 30;
            b[1] += sinf(b[2] * 1.7f) * dt * 40 + cosf(b[2] * 4.3f) * dt * 25;
            b[0] = fmaxf(TX - 170, fminf(TX + 170, b[0])); b[1] = fmaxf(110, fminf(250, b[1]));
        }
    }
    /* (ripe fruit falling, near the end) */
    if (0.93 < g && g < 1.0 && k_random(&R) < dt / 90.0 && nfallen < 12 && nfalling < 16) {
        float x = TX + (float)uni(-120, 120), y = (float)uni(140, 220), gr = GROUND + (float)uni(-7, -3);
        falling[nfalling++] = (Fruit){ x, y, 0, gr };
    }
    keep = 0;
    for (int i = 0; i < nfalling; i++) {
        Fruit *f = &falling[i];
        f->vy += 400 * dt; f->y += f->vy * dt;
        if (f->y >= f->ground) { f->y = f->ground; if (nfallen < 12) fallen[nfallen++] = *f; }
        else falling[keep++] = *f;
    }
    nfalling = keep;
    draw(raining, bloom);
}

static void draw(bool raining, bool bloom)
{
    float now = (float)k_now();
    kfx_clear();
    tree_air(now, &clouds[0][0], raining);
    if (raining) {
        kfx_alpha(136);
        kfx_group();
        for (int i = 0; i < ndrops; i++) kfx_line(drops[i][0], drops[i][1], drops[i][0] - 1.5f, drops[i][1] + 9, 1.5f, 0x96beec);
    }
    kfx_alpha(256);
    if (bloom && light_k > 0.5f) for (int i = 0; i < 3; i++)
        tree_bee(bees[i][0], bees[i][1], now + i);
    for (int i = 0; i < nfalling + nfallen; i++) {
        const Fruit *f = i < nfalling ? &falling[i] : &fallen[i - nfalling];
        tree_drop(state.kind, f->x, f->y, i >= nfalling);
    }
    tree_worm(worm[0], worm[1], worm[2], worm[3]);
    kfx_frame();
}

/* ---- Settings: how long a tree takes, facts, a new seed */
static int days_i(void) { const char *v = k_conf_get(&conf, "DAYS", "fortnight"); for (int i = 0; i < 3; i++) if (!strcmp(v, DAYS_KEYS[i])) return i; return 1; }
static void days_label(char *b, int n) { snprintf(b, (size_t)n, "A tree takes: %s", DAYS_LABELS[days_i()]); }
static void days_tap(void)
{
    double g = g_();
    k_conf_set(&conf, "tree.conf", "DAYS", DAYS_KEYS[(days_i() + 1) % 3]);
    state.planted = k_wall() - g * cycle_secs(); save();         /* (the tree stays as grown) */
}
static void facts_label(char *b, int n) { snprintf(b, (size_t)n, "Tree facts: %s", facts_on() ? "On" : "Off"); }
static void facts_tap(void) { k_conf_set(&conf, "tree.conf", "FACTS", facts_on() ? "0" : "1"); }
static void new_label(char *b, int n) { snprintf(b, (size_t)n, "Plant a new seed\xE2\x80\xA6"); }
static void new_tap(void) { state.kind = (state.kind + NKINDS - 1) % NKINDS; next_tree(); }
static void show_page(void) { kfx_show(0, 0, 0, 0); kfx_forget(); kp_present(); }

static void settings(void)
{
    static const koption opts[] = { { "days", days_label, days_tap }, { "facts", facts_label, facts_tap }, { "new", new_label, new_tap } };
    k_settings(&screen, show_page, opts, 3, LEAF_GREEN, LEAF_TEXT);
    update_plant(true);
    kfx_show(0, 0, 0, 0); kfx_forget(); shown_ok = false;
}

int tree_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_conf_read(&conf, "tree.conf");
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    if (kfx_open((e = getenv("TREE_FB")) && *e ? e : "/dev/fb0") != 0) { printf("tree: couldn't open the screen\n"); return 1; }
    kfx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    screen = kfx_screen();
    bgpic = k_new(W, H);
    if (!bgpic.px) { printf("tree: no memory\n"); return 1; }
    load();
    for (int i = 0; i < 3; i++) {
        clouds[i][3] = (float)uni(90, 150);
        clouds[i][0] = (float)uni(-100, W); clouds[i][1] = (float)uni(CLOUD_Y0, CLOUD_Y1); clouds[i][2] = (float)uni(4, 9);
    }
    worm[0] = (float)uni(100, 700); worm[1] = (float)uni(368, 434); worm[2] = 0; worm[3] = 1;
    for (int i = 0; i < 3; i++) { bees[i][0] = TX + (float)uni(-80, 80); bees[i][1] = 180 + (float)uni(-40, 40); bees[i][2] = (float)uni(0, 6); }
    rain_at = k_now() + uni(600, 1800); rain_end = 0;
    hold.shown = -1;
    fact_i = k_randrange(&R, 0, NFACTS); fact_at = k_now();
    update_plant(true);
    kfx_show(0, 0, 0, 0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
