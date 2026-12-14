/*
 * Seed to tree in C: tree.py on the kit (kit/), the app on the frame (and a microcontroller's). The things that move
 * (the sun, clouds, rain, bees, fruit, the worm) are drawn by the same fx/kidfx.c; this is the sky and soil, the tree's
 * picture, the top of the screen, and the tree's life. Its functions are tree.py's, under the same names, in order.
 *
 * Not the same as tree.py:
 *   - its own random numbers (krng): from the same seed the tree grows another shape (a tree.json from tree.py goes
 *     on: the same kind, planted at the same time, as far grown);
 *   - pictures drawn twice the size are halved by 2x2 averages (Pillow's LANCZOS: sharper).
 * The tree is kept in tree.json, as tree.py keeps it: either can carry on the other's.
 * Environment as tree.py's: TREE_FB (the screen), TREE_AGE, APP_SIM, APP_NOW, APP_SEED, APP_DATA.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"
#include "kfx.h"

#define W KIT_W
#define H KIT_H
#define PI_F 3.14159265f
#define FPS 15
#define GROUND 300
#define TX 400                                           /* (where the seed is planted) */
#define SEED_Y 330
static const int HEAD[4] = { 10, 6, 446, 114 };
static const int CARD[4] = { 450, 10, 790, 124 };
#define CLOUD_Y0 128                                     /* (the clouds' tops: below the header and the card, never over their words) */
#define CLOUD_Y1 176
static const int HOLD_BAR[4] = { 18, 108, 178, 111 };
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
static const char *const RIBBON[8] = { "Seed", "Root", "Sprout", "Seedling", "Sapling", "Tree", "Blossom", "Fruit" };

/* the kinds of tree: key, name, seed (colour, size), leaf colour, leaf shape (w, h), blossom colour, fruit colour (ripe), fruit size, bark */
typedef struct { const char *key, *name; uint32_t seed_c; float seed_r; uint32_t leaf_c; float lw, lh; uint32_t bloom_c, fruit_c; float fruit_r; uint32_t bark; } Kind;
enum { APPLE, CHERRY, OAK, NKINDS };
static const Kind KINDS[NKINDS] = {
    { "apple", "Apple tree", 0x6e4628, 7, 0x50a046, 12, 7, 0xfad2de, 0xd62828, 7, 0x785438 },
    { "cherry", "Cherry tree", 0xdcc8a0, 5, 0x469650, 11, 6, 0xfab4cd, 0xaa1428, 4, 0x6e3e34 },
    { "oak", "Oak tree", 0x966832, 8, 0x5a8c3c, 10, 8, 0xc8d278, 0xa0783c, 6, 0x685440 },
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

static float lerp(float a, float b, float k) { return a + (b - a) * k; }
static uint32_t mix(uint32_t c, uint32_t d, float k)
{
    return k_rgb((int)lerp((float)k_r(c), (float)k_r(d), k), (int)lerp((float)k_g(c), (float)k_g(d), k), (int)lerp((float)k_b(c), (float)k_b(d), k));
}
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float smooth(float v) { v = clamp01(v); return v * v * (3 - 2 * v); }

static int stage_at(double g)
{
    int i = 0;
    for (int k = 0; k < NSTAGES; k++) if (g >= STAGES[k].from) i = k;
    return i;
}

/* ---------------------------------------------------------------- the tree's shape */
/* The tree (and its roots) as branches that appear and grow as g (0..1 of its life) goes on. */
#define MAXB 400
#define MAXL 1600
#define MAXF 300
typedef struct { int parent; float t, ang, length, start; int depth; } Branch;
typedef struct { int b; float t, side, start; int i; } Leaf;
typedef struct { int b; float t; } Flower;
typedef struct { bool on; float x0, y0, x1, y1, w; int depth; float a; } Geo;
static struct {
    Branch br[MAXB]; int nbr; Branch roots[MAXB]; int nroots;
    Leaf leaves[MAXL]; int nleaves; Flower flowers[MAXF]; int nflowers;
    float fit, root_fit;
} sh;

static void grow(krng *r, int parent, float t, float ang, float length, float start, int depth, bool leafy)
{
    Branch *into = leafy ? sh.br : sh.roots; int *n = leafy ? &sh.nbr : &sh.nroots;
    if (*n >= MAXB) return;
    int i = (*n)++;
    into[i] = (Branch){ parent, t, ang, length, start, depth };
    #define RU(a, b) ((float)k_uniform(r, (a), (b)))
    if (leafy && depth >= 2) {
        for (int k = 0; k < (depth >= 3 ? 5 : 3); k++) {
            float tt = RU(0.35, 1.0), side = (k_random(r) < 0.5 ? -1 : 1) * RU(0.5, 1.1), st = start + RU(0.03, 0.08);
            if (sh.nleaves < MAXL) { sh.leaves[sh.nleaves] = (Leaf){ i, tt, side, st, sh.nleaves }; sh.nleaves++; }
        }
        if (depth >= 3 && k_random(r) < 0.8) { float tt = RU(0.6, 1.0); if (sh.nflowers < MAXF) sh.flowers[sh.nflowers++] = (Flower){ i, tt }; }
    }
    if (depth >= (leafy ? 5 : 4)) return;
    static const int CH[3] = { 2, 3, 3 };
    int nc = depth == 0 ? 2 : CH[k_randrange(r, 0, 3)];
    for (int k = 0; k < nc; k++) {
        float tt = depth ? RU(0.55, 0.95) : RU(0.5, 0.75) + k * 0.1f;
        float spread = (leafy ? RU(0.45, 0.95) : RU(0.5, 1.1)) * (k % 2 ? 1 : -1);
        float a = spread + RU(-0.12, 0.12), l = length * RU(0.68, 0.82), st = start + (leafy ? 0.08f : 0.05f) + RU(0, 0.05) + depth * 0.035f;
        grow(r, i, fminf(1.0f, tt), a, l, st, depth + 1, leafy);
    }
    #undef RU
}

/* every branch at g (into geo: on, from, to, width, depth, angle) */
static void geometry(float g, bool roots, Geo *out)
{
    const Branch *into = roots ? sh.roots : sh.br; int n = roots ? sh.nroots : sh.nbr;
    float size = !roots ? 0.25f + 0.75f * smooth((g - 0.1f) / 0.6f) : 0.35f + 0.65f * smooth(g / 0.6f);
    static float ex0[MAXB], ey0[MAXB], ex1[MAXB], ey1[MAXB], egrown[MAXB], ea[MAXB];
    for (int i = 0; i < n; i++) {
        const Branch *b = &into[i];
        float grown = g > b->start ? smooth((g - b->start) / (0.12f + 0.06f * b->depth)) : 0.0f, x0, y0, base;
        if (b->parent < 0) { x0 = TX; y0 = roots ? SEED_Y + 4 : SEED_Y; base = roots ? PI_F / 2 : -PI_F / 2; }
        else { int p = b->parent; x0 = lerp(ex0[p], ex1[p], b->t); y0 = lerp(ey0[p], ey1[p], b->t); base = ea[p]; }
        float a = base + b->ang;
        if (roots) a = a * 0.85f + (PI_F / 2) * 0.15f;                  /* (roots go down, mostly) */
        else if (b->depth) a = a * 0.9f + (-PI_F / 2) * 0.1f;           /* (branches up, mostly) */
        float L = b->length * size * grown * (roots ? sh.root_fit : sh.fit);
        ex0[i] = x0; ey0[i] = y0; ex1[i] = x0 + cosf(a) * L; ey1[i] = y0 + sinf(a) * L; egrown[i] = grown; ea[i] = a;
    }
    for (int i = 0; i < n; i++) {
        if (egrown[i] <= 0) { out[i].on = false; continue; }
        float w = (roots ? 6 : 14) * size * powf(0.62f, (float)into[i].depth) * (0.4f + 0.6f * egrown[i]) + (roots ? 0.8f : 1.0f);
        out[i] = (Geo){ true, ex0[i], ey0[i], ex1[i], ey1[i], w, into[i].depth, ea[i] };
    }
}

static float fit_to(const Geo *geo, int n, float up, float wide)
{
    float hmax = 0, xmin = 1e9f, xmax = -1e9f;
    for (int i = 0; i < n; i++) {
        if (!geo[i].on) continue;
        hmax = fmaxf(hmax, fmaxf(fabsf(geo[i].y0 - SEED_Y), fabsf(geo[i].y1 - SEED_Y)));
        xmin = fminf(xmin, fminf(geo[i].x0, geo[i].x1)); xmax = fmaxf(xmax, fmaxf(geo[i].x0, geo[i].x1));
    }
    float h = hmax + 12, w = xmax - xmin + 24;
    return fminf(up / h, wide / w);
}

static int by_start(const void *a, const void *b)       /* (stable: tree.py's sort) */
{
    const Leaf *p = a, *q = b;
    return p->start < q->start ? -1 : p->start > q->start ? 1 : p->i - q->i;
}

static void shape_new(int seed)
{
    krng r; k_seed(&r, (uint64_t)seed);
    memset(&sh, 0, sizeof sh);
    /* the trunk: from the seed up; its first branches start when it's a sapling */
    grow(&r, -1, 0, 0.0f, 100, 0.07f, 0, true);
    grow(&r, -1, 0, 0.0f, 40, 0.03f, 0, false);
    qsort(sh.leaves, (size_t)sh.nleaves, sizeof sh.leaves[0], by_start);
    /* (sized to fill the space when grown: the tree up to below the card, the roots down to the bottom) */
    static Geo geo[MAXB];
    sh.fit = sh.root_fit = 1.0f;
    geometry(1.0f, false, geo); sh.fit = fit_to(geo, sh.nbr, SEED_Y - 118, 360);
    geometry(1.0f, true, geo); sh.root_fit = fit_to(geo, sh.nroots, H - 8 - SEED_Y, 520);
}

/* ---------------------------------------------------------------- the app */
static krng R;
static double uni(double a, double b) { return k_uniform(&R, a, b); }
static kconf conf;
static struct { int kind; double planted; int seed, trees; } state;
static kimg screen, bgpic;          /* (the sky, the soil and the plant not kept: drawn again into it, a strip at a time) */
#ifdef KIT_STRIP_ROWS
#define ROWS KIT_STRIP_ROWS
#else
#define ROWS H
#endif
static float clouds[3][4];                               /* x, y, speed, width */
static float worm[4];
static float bees[3][3];
static double rain_at, rain_end;
#define MAXDROPS 400
static float drops[MAXDROPS][3]; static int ndrops;
typedef struct { float x, y, vy; uint32_t rgb; float r, ground; } Fruit;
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
    shape_new(state.seed);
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
    shape_new(state.seed); save();
    nfallen = nfalling = 0;
    char body[200]; char lower[32]; int i = 0;
    for (; KINDS[k].name[i] && i < 31; i++) lower[i] = (char)(KINDS[k].name[i] >= 'A' && KINDS[k].name[i] <= 'Z' ? KINDS[k].name[i] + 32 : KINDS[k].name[i]);
    lower[i] = 0;
    snprintf(body, sizeof body, "A seed from the last tree's fruit is in the soil. This time it's %s%s.", k == OAK ? "an " : "a ", lower);
    say("A new seed", body);
    update_plant(true);
}

/* ---- pictures */
/* sky and soil, without the plant (img perhaps a strip of it: its rows from img->oy) */
static void scene(kimg *img, bool night)
{
    uint32_t top = night ? 0x080e24 : 0x6eb4ec, low = night ? 0x1e2c50 : 0xc8e6f6;
    for (int ly = 0; ly < img->h; ly++) {                 /* (bands of 3 rows, as tree.py's rectangles) */
        int y = img->oy + ly, band = y / 3 * 3 < GROUND ? y / 3 * 3 : GROUND - 3;   /* (each band's rectangle 4 rows: the next one over its last) */
        uint32_t c = y <= GROUND ? mix(top, low, (float)band / GROUND) : 0, *p = img->px + (size_t)ly * img->stride;
        for (int x = 0; x < W; x++) p[x] = c;
    }
    krng r; k_seed(&r, 5);
    #define RU(a, b) ((float)k_uniform(&r, (a), (b)))
    if (night) for (int i = 0; i < 90; i++) {
        float x = RU(0, W), y = RU(0, GROUND - 40), rr = RU(0.5, 1.3);
        k_ellipse(img, x - rr, y - rr, x + rr, y + rr, 0xdce0f6);
    }
    uint32_t hill = night ? 0x182a2e : 0x82be6e;
    float pts[2 * (W / 10 + 4)]; int n = 0;
    for (int x = 0; x < W + 10; x += 10) { pts[n++] = (float)x; pts[n++] = GROUND - 26 - 18 * sinf(x / 120.0f + 1) - 8 * sinf(x / 41.0f); }
    pts[n++] = W; pts[n++] = GROUND; pts[n++] = 0; pts[n++] = GROUND;
    k_poly(img, pts, n / 2, hill);
    uint32_t grass = night ? 0x162c20 : 0x60a848;
    k_rect(img, 0, GROUND - 6, W, GROUND + 4, grass);
    for (int x = 0; x < W; x += 3) {
        float h = 6 + 5 * ((x * 37) % 7) / 6.0f, xy[4] = { (float)x, GROUND + 2, (float)(x + ((x * 13) % 5) - 2), GROUND - h };
        k_line(img, xy, 2, 1, mix(grass, night ? 0x0a1812 : 0x286428, ((x * 7) % 5) / 8.0f));
    }
    uint32_t soil[4] = { 0x845e3e, 0x745034, 0x62442e, 0x543a28 };
    if (night) for (int i = 0; i < 4; i++) soil[i] = mix(soil[i], 0x0a0c16, 0.55f);
    for (int i = 0; i < 4; i++) {
        float y0 = GROUND + 4 + i * 44; n = 0;
        for (int x = 0; x < W + 10; x += 10) { pts[n++] = (float)x; pts[n++] = y0 + 6 * sinf(x / 60.0f + i * 2); }
        pts[n++] = W; pts[n++] = H; pts[n++] = 0; pts[n++] = H;
        k_poly(img, pts, n / 2, soil[i]);
    }
    for (int i = 0; i < 260; i++) {
        float x = RU(0, W), y = RU(GROUND + 10, H), rr = RU(1, 4.5);
        int si = (int)((y - GROUND) / 45); if (si > 3) si = 3;
        uint32_t to = k_random(&r) < 0.5 ? 0xc8beaa : 0x281e14;
        uint32_t c = mix(soil[si], to, RU(0.2, 0.5));
        k_ellipse(img, x - rr, y - rr * 0.7f, x + rr, y + rr * 0.7f, c);
    }
    #undef RU
}

static kimg cloud_picture(float w, bool grey)
{
    int h = (int)(w * 0.5f), iw = (int)w; const int S = 2;
    kimg big = k_new_layer(iw * S, h * S), img = k_new_layer(iw, h);
    if (!big.px || !img.px) { k_free(&big); return img; }
    uint32_t col = grey ? 0x969caa : 0xfafcff;
    for (int k = 0; k < 5; k++) {
        float cx = (0.2f + k * 0.15f) * w, rr = w * (0.2f - abs(k - 2) * 0.03f), cy = h * 0.62f - (0 < k && k < 4 ? rr * 0.5f : 0);
        k_ellipse(&big, (cx - rr) * S, (cy - rr * 0.8f) * S, (cx + rr) * S, (cy + rr * 0.8f) * S, col);
    }
    k_rect(&big, 0.2f * w * S, h * 0.62f * S, 0.8f * w * S, h * 0.85f * S, col);
    k_half(&big, &img);
    k_free(&big);
    return img;
}

/* the plant at g (stem, branches, leaves, flowers, fruit, roots, the seed) on a clear layer, twice the size (k_draw_half: perhaps
   a strip of it; the same each time) */
static void plant_draw(kimg *big, void *ctx)
{
    float g = *(float *)ctx;
    const Kind *K = &KINDS[state.kind];
    const float lw = K->lw * 1.35f, lh = K->lh * 1.35f, S = 2;
    kimg img = *big;
    krng rng; k_seed(&rng, (uint64_t)state.seed);
    static Geo geo[MAXB];
    #define LINE(x0, y0, x1, y1, c, w) do { float xy_[4] = { (x0) * S, (y0) * S, (x1) * S, (y1) * S }; k_line(&img, xy_, 2, (w), (c)); } while (0)
    #define ELL(x0, y0, x1, y1, c) k_ellipse(&img, (x0) * S, (y0) * S, (x1) * S, (y1) * S, (c))
    /* roots (behind the soil line: underground only) */
    geometry(g, true, geo);
    for (int i = 0; i < sh.nroots; i++) if (geo[i].on) LINE(geo[i].x0, geo[i].y0, geo[i].x1, geo[i].y1, 0xecdec4, fmaxf(1, (float)(int)(geo[i].w * S)));
    /* the seed: whole, then split, then a husk, then gone */
    if (g < 0.3f) {
        float k = clamp01(g / 0.03f), r = K->seed_r * 1.5f * (1 + 0.35f * k);
        uint32_t c = mix(K->seed_c, 0x463228, clamp01((g - 0.1f) / 0.2f) * 0.6f);
        ELL(TX - r * 1.3f, SEED_Y - r, TX + r * 1.3f, SEED_Y + r, c);
        if (g > 0.02f) LINE(TX - r * 0.8f, SEED_Y - r * 0.2f, TX + r * 0.9f, SEED_Y + r * 0.1f, 0x3c281e, S);
    }
    geometry(g, false, geo);
    /* the stem and branches (a hook while it's coming up through the soil) */
    for (int i = 0; i < sh.nbr; i++) {
        const Geo *b = &geo[i];
        if (!b->on) continue;
        uint32_t col = b->depth == 0 ? mix(0x78b45a, K->bark, clamp01((g - 0.2f) / 0.25f)) : mix(0x6eaa5a, K->bark, clamp01((g - 0.35f) / 0.25f));
        LINE(b->x0, b->y0, b->x1, b->y1, col, fmaxf(1, (float)(int)(b->w * S)));
        float r = b->w / 2; ELL(b->x1 - r, b->y1 - r, b->x1 + r, b->y1 + r, col);
    }
    /* seed leaves, on top of the first shoot, while it's young */
    if (sh.nbr && geo[0].on && 0.08f < g && g < 0.4f) {
        float x = geo[0].x1, y = geo[0].y1, k = smooth((g - 0.08f) / 0.04f) * (1 - smooth((g - 0.3f) / 0.1f));
        for (int s = -1; s <= 1; s += 2) ELL(x + s * 13 * k - 10 * k, y - 6 * k, x + s * 13 * k + 10 * k, y + 5 * k, 0x8cc864);
    }
    /* leaves; then blossom; then fruit */
    uint32_t leaf_dark = mix(K->leaf_c, 0x1e461e, 0.35f);
    float bloom = smooth((g - 0.66f) / 0.04f) * (1 - smooth((g - 0.78f) / 0.04f)), fruit = smooth((g - 0.76f) / 0.04f);
    float ripe = smooth((g - 0.8f) / 0.12f), fall = clamp01((g - 0.93f) / 0.06f);
    for (int i = 0; i < sh.nleaves; i++) {
        const Leaf *L = &sh.leaves[i];
        const Geo *b = L->b < sh.nbr ? &geo[L->b] : NULL;
        if (!b || !b->on || g < L->start) continue;
        float x = lerp(b->x0, b->x1, L->t), y = lerp(b->y0, b->y1, L->t), k = smooth((g - L->start) / 0.06f), la = b->a + L->side;
        float cx = x + cosf(la) * lw * 0.9f * k, cy = y + sinf(la) * lw * 0.9f * k, pts[40]; int m = 0;
        for (int j = 0; j < 10; j++) {
            float u = j / 9.0f * 2 - 1, px = cx + cosf(la) * u * lw * k, py = cy + sinf(la) * u * lw * k, v = sqrtf(fmaxf(0, 1 - u * u)) * lh * k * 0.5f;
            pts[m++] = (px - sinf(la) * v) * S; pts[m++] = (py + cosf(la) * v) * S;
        }
        for (int j = 9; j >= 0; j--) {
            float u = j / 9.0f * 2 - 1, px = cx + cosf(la) * u * lw * k, py = cy + sinf(la) * u * lw * k, v = sqrtf(fmaxf(0, 1 - u * u)) * lh * k * 0.5f;
            pts[m++] = (px + sinf(la) * v) * S; pts[m++] = (py - cosf(la) * v) * S;
        }
        k_poly(&img, pts, m / 2, i % 3 ? K->leaf_c : leaf_dark);
    }
    for (int fi = 0; fi < sh.nflowers; fi++) {
        const Flower *f = &sh.flowers[fi];
        const Geo *b = f->b < sh.nbr ? &geo[f->b] : NULL;
        if (!b || !b->on) continue;
        float x = lerp(b->x0, b->x1, f->t), y = lerp(b->y0, b->y1, f->t);
        if (bloom > 0.02f) {
            float r = 5 * bloom;
            for (int j = 0; j < 5; j++) { float pa = j * 2 * PI_F / 5, px = x + cosf(pa) * r, py = y + sinf(pa) * r; ELL(px - r * 0.75f, py - r * 0.75f, px + r * 0.75f, py + r * 0.75f, K->bloom_c); }
            ELL(x - 1.8f, y - 1.8f, x + 1.8f, y + 1.8f, 0xf0c83c);
        }
        if (fruit > 0.02f && fall < 0.98f && fi % 2 == 0 && k_random(&rng) > fall) {
            float r = K->fruit_r * (0.35f + 0.65f * fruit);
            uint32_t c = mix(0x96be46, K->fruit_c, ripe);
            if (state.kind == OAK) {
                ELL(x - r * 0.7f, y - r * 0.2f, x + r * 0.7f, y + r * 1.3f, c);
                ELL(x - r * 0.8f, y - r * 0.4f, x + r * 0.8f, y + r * 0.3f, 0x6e5432);
            } else {
                LINE(x, y - r, x + 1, y - r - 4, 0x5a4628, S);
                ELL(x - r, y - r, x + r, y + r, c);
                ELL(x - r * 0.5f, y - r * 0.6f, x - r * 0.1f, y - r * 0.2f, mix(c, 0xffffff, 0.4f));
            }
        }
    }
    #undef LINE
    #undef ELL
}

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
    kimg d = k_new(W, ROWS), n = k_new(W, ROWS), p = k_new_layer(W, ROWS);
    float g = (float)plant_g;
    for (int y = 0; y < H; y += ROWS) {   /* (a strip at a time: the scene by day and by night, blended; the plant on it) */
        int rows = H - y < ROWS ? H - y : ROWS;
        kimg b = k_sub(&bgpic, 0, y, W, rows);
        if (!d.px || !n.px) { k_fill(&b, k > 0.5f ? 0x6eb4ec : 0x080e24); continue; }
        d.h = n.h = rows; d.oy = n.oy = y;
        scene(&d, false); scene(&n, true);
        k_blend(&b, &n, &d, k);
        if (g < 0 || !p.px) continue;
        p.h = rows; p.oy = y;
        if (!k_draw_half(&p, plant_draw, &g)) continue;
        if (k < 1) { kimg v = p; v.a = NULL; k_toward(&v, 0, 1 - (0.35f + 0.65f * k)); }   /* (the plant darker too: ImageEnhance.Brightness) */
        kimg q = p; q.oy = 0; k_paste_layer(&b, &q, 0, 0);
    }
    d.h = n.h = p.h = ROWS; k_free(&d); k_free(&n); k_free(&p);
    kfx_light_k(0.35f + 0.65f * k, 0x0c142c);
    k_paste(&screen, &bgpic, 0, 0); kfx_dirty(0, 0, W, H);
    shown_ok = false;
}

/* ---- the top: time, day, the stages; the card */
static void draw_top(void)
{
    ktm lt; k_local(k_wall(), &lt);
    double now = k_now();
    if (event_on && now - event_at > 20) { event_on = false; shown_ok = false; }
    if (!event_on && now - fact_at > FACT_SECS) { fact_i++; fact_at = now; shown_ok = false; }
    int day = (int)floor((k_wall() - state.planted) / 86400) + 1, total = total_days();
    static int key[6];
    int k2[6] = { lt.hour, lt.min, day, plant_stage, (int)(light_k * 20), state.kind };
    if (shown_ok && !memcmp(key, k2, sizeof key)) return;
    memcpy(key, k2, sizeof key); shown_ok = true;
    bool dark = light_k < 0.5f;
    kimg img = k_sub(&screen, HEAD[0], HEAD[1], HEAD[2] - HEAD[0], HEAD[3] - HEAD[1]), pic = k_sub(&bgpic, HEAD[0], HEAD[1], img.w, img.h);
    k_paste(&img, &pic, 0, 0);
    uint32_t ink = dark ? 0xe6ecfa : 0x14243c, sub = dark ? 0xb4bedc : 0x283c50;
    char s[160]; snprintf(s, sizeof s, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
    k_text(&img, 6, -6, s, k_font(54, true), ink, "la");
    snprintf(s, sizeof s, "%s  \xC2\xB7  day %d of %d", KINDS[state.kind].name, day < total ? day : total, total);
    k_text(&img, 9, 60, s, k_font(13, true), sub, "la");
    float x = 9; const char *cur = plant_stage < 8 ? STAGES[plant_stage].name : "Fruit";
    if (!strcmp(cur, "Seeds")) cur = "Fruit";
    for (int i = 0; i < 8; i++) {
        bool on = !strcmp(RIBBON[i], cur);
        const kfont *f = k_font(11, on); float w = k_textlength(f, RIBBON[i]);
        if (on) k_rrect(&img, x - 4, 82, x + w + 4, 98, 8, 0xfad65a);
        k_text(&img, x, 84, RIBBON[i], f, on ? 0x1e1a0a : sub, "la");
        x += w + 9;
        if (i < 7) { k_text(&img, x - 6, 84, "\xE2\x80\xBA", k_font(11, false), sub, "la"); x += 4; }
    }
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
    k_rrect_blend(&d, 0, 0, d.w - 1, 30 + 17 * n, 10, 0x142818, 200);
    char up[48]; int i = 0;
    for (; head[i] && i < 47; i++) up[i] = (char)(head[i] >= 'a' && head[i] <= 'z' ? head[i] - 32 : head[i]);
    up[i] = 0;
    k_text(&d, 12, 7, up, k_font(13, true), 0xfad65a, "la");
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
    for (int i = 0; i < ndrops; i++) { drops[i][1] += drops[i][2] * dt; if (drops[i][1] < GROUND + 2) memcpy(drops[keep++], drops[i], sizeof drops[0]); }
    ndrops = keep;
    float *w = worm;
    w[2] += dt * 0.8f; w[0] += w[3] * dt * 4;
    if (w[0] < 40 || w[0] > W - 40 || k_random(&R) < dt / 60.0) w[3] = -w[3];
    w[1] = fmaxf(360, fminf(460, w[1] + sinf(w[2] * 0.3f) * dt * 2));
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
        const Kind *K = &KINDS[state.kind];
        float x = TX + (float)uni(-120, 120), y = (float)uni(140, 220), gr = GROUND + (float)uni(-2, 6);
        falling[nfalling++] = (Fruit){ x, y, 0, K->fruit_c, K->fruit_r, gr };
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
    /* the sun or the moon, crossing the sky with the time of day */
    ktm lt; k_local(k_wall(), &lt);
    float h = lt.hour + lt.min / 60.0f;
    kfx_group();
    if (6 <= h && h <= 20) {
        float k = (h - 6) / 14, x = 60 + k * (W - 120), y = 250 - sinf(k * PI_F) * 105;
        kfx_shade(512); kfx_alpha(70); kfx_dot(x, y, 34, 0xffec96); kfx_alpha(256); kfx_dot(x, y, 22, 0xffdc5a); kfx_shade(256);
    } else {
        float k = fmodf(h - 20 + 24, 24) / 10, x = 60 + k * (W - 120), y = 250 - sinf(clamp01(k) * PI_F) * 105;
        kfx_shade(512); kfx_dot(x, y, 16, 0xf0eedc); kfx_shade(256);
    }
    for (int i = 0; i < 3; i++) { kfx_group(); kfx_spr(i, clouds[i][0], clouds[i][1], 0); }
    if (raining) {
        kfx_group(); kfx_spr(10, 160, 132, 0); kfx_group(); kfx_spr(11, 470, 140, 0);
        kfx_group();
        for (int i = 0; i < ndrops; i++) kfx_line(drops[i][0], drops[i][1], drops[i][0] - 1.5f, drops[i][1] + 9, 1.5f, 0x96beec);
    }
    if (bloom && light_k > 0.5f) for (int i = 0; i < 3; i++) {
        float *b = bees[i];
        kfx_group();
        float wing = 2.6f + 1.2f * sinf(now * 40);
        kfx_ell(b[0] - 1, b[1] - 3.5f, 2.6f, wing, 0, 0xecf4fa);
        kfx_ell(b[0], b[1], 4.6f, 3.2f, 0, 0xf0be28); kfx_line(b[0] - 0.5f, b[1] - 3, b[0] - 0.5f, b[1] + 3, 1.6f, 0x281e14); kfx_dot(b[0] + 4, b[1], 1.8f, 0x281e14);
    }
    for (int i = 0; i < nfalling + nfallen; i++) {
        const Fruit *f = i < nfalling ? &falling[i] : &fallen[i - nfalling];
        kfx_group(); kfx_dot(f->x, f->y, f->r, f->rgb); kfx_dot(f->x - f->r * 0.3f, f->y - f->r * 0.3f, f->r * 0.3f, mix(f->rgb, 0xffffff, 0.4f));
    }
    kfx_group();
    for (int i = 0; i < 9; i++) {
        float x = worm[0] - worm[3] * i * 4.2f, y = worm[1] + sinf(worm[2] * 3 - i * 0.7f) * 2.2f;
        kfx_dot(x, y, 3.6f - i * 0.12f, i != 2 ? 0xd68282 : 0xe69696);
    }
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
        kimg img = cloud_picture((float)uni(90, 150), false); kfx_sprite_img(i, &img);
        clouds[i][0] = (float)uni(-100, W); clouds[i][1] = (float)uni(CLOUD_Y0, CLOUD_Y1); clouds[i][2] = (float)uni(4, 9); clouds[i][3] = (float)img.w;
        k_free(&img);
    }
    kimg c = cloud_picture(170, true); kfx_sprite_img(10, &c); k_free(&c);
    c = cloud_picture(140, true); kfx_sprite_img(11, &c); k_free(&c);
    worm[0] = (float)uni(100, 700); worm[1] = (float)uni(380, 450); worm[2] = 0; worm[3] = 1;
    for (int i = 0; i < 3; i++) { bees[i][0] = TX + (float)uni(-80, 80); bees[i][1] = 180 + (float)uni(-40, 40); bees[i][2] = (float)uni(0, 6); }
    rain_at = k_now() + uni(600, 1800); rain_end = 0;
    hold.shown = -1;
    fact_i = k_randrange(&R, 0, NFACTS); fact_at = k_now();
    update_plant(true);
    kfx_show(0, 0, 0, 0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
