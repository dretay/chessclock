/*
 * Butterfly garden in C: butterfly.py on the kit (kit/), the app on the frame (and a microcontroller's). The things
 * that move are drawn by the same fx/kidfx.c; this is the garden's picture, the top of the screen, and the butterflies'
 * lives. Its functions are butterfly.py's, under the same names, in the same order.
 *
 * Not the same as butterfly.py:
 *   - its own random numbers (krng): the plants and flowers stand a little differently, and so does a garden
 *     saved by butterfly.py (the same leaves by number: the eggs, caterpillars and chrysalises go on);
 *   - the garden's picture is drawn twice the size and halved by 2x2 averages (Pillow's LANCZOS: sharper).
 * The garden is kept in garden.json, as butterfly.py keeps it: either can carry on the other's.
 * Environment as butterfly.py's: BUTTERFLY_FB (the screen), BUTTERFLY_X, APP_SIM, APP_NOW, APP_SEED, APP_DATA.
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
#define FPS 20
#define GROUND 400
static const int CARD[4] = { 450, 10, 790, 112 };
static const int HEAD[4] = { 10, 6, 446, 92 };
static const int HOLD_BAR[4] = { 18, 86, 178, 89 };
#define GREEN 0x78c86eu
#define GREEN_TEXT 0x0e1e0cu
#define EVENT_SECS 16
#define FACT_SECS 30

/* how long each stage lasts, "normal" speed (seconds while the app runs); Settings' speed divides them */
enum { S_EGG, S_CAT, S_CHRYS, S_ADULT };
static const double STAGE[4] = { 2 * 3600, 10 * 3600, 8 * 3600, 20 * 3600 };
static const char *const SPEED_KEYS[3] = { "quick", "normal", "slow" };
static const double SPEED_X[3] = { 8.0, 1.0, 0.3 };
static const char *const SPEED_LABELS[3] = { "Quick (a few hours)", "Normal (a day or two)", "Slow (about a week)" };
#define MAX_ADULTS 12
#define MAX_YOUNG 12
#define DRY_SECS 150                                     /* (a new butterfly drying its wings) */
#define SCALE 1.7f                                       /* (the sizes below, for the screen: big enough to see from across a room) */

/* kind: key, name, wing, edge, spot, size (px), caterpillar stripes, chrysalis colour */
typedef struct { const char *key, *name; uint32_t wing, edge, spot; float size; int nstripes; uint32_t stripes[4], chrys; } Kind;
enum { MONARCH, SWALLOWTAIL, PAINTED, WHITE, ADMIRAL, BLUE, NKINDS };
static const Kind KINDS[NKINDS] = {
    { "monarch", "Monarch", 0xec7a18, 0x221610, 0xfafaf0, 19, 4, { 0xfafaeb, 0x1e1a18, 0xfad228, 0x1e1a18 }, 0x6ebe78 },
    { "swallowtail", "Swallowtail", 0xfad640, 0x1e1a18, 0x5a82e6, 21, 4, { 0x78be50, 0x1e1e1e, 0x78be50, 0xfab428 }, 0x968c5a },
    { "painted", "Painted lady", 0xee9458, 0x281c18, 0xfafaf5, 16, 2, { 0x3c3232, 0xd2be8c }, 0xaa9678 },
    { "white", "Cabbage white", 0xf6f6ec, 0x787878, 0x282828, 15, 2, { 0x8cc85a, 0xe6d250 }, 0xaac88c },
    { "admiral", "Red admiral", 0x302424, 0x181212, 0xfafafa, 17, 2, { 0x322828, 0xdcc878 }, 0x8c7864 },
    { "blue", "Common blue", 0x78a0ec, 0xfafafa, 0x3c50a0, 12, 2, { 0x82be64, 0x64a050 }, 0x96be82 },
};
#define ADMIRAL_BAND 0xdc3c28u
static const char *const FACTS[] = {
    "A butterfly tastes with its feet. When it lands on a leaf it can tell if it's the right plant for its eggs.",
    "A caterpillar grows so fast it splits its skin and wriggles out of it four or five times.",
    "Inside the chrysalis the caterpillar turns almost to soup, then builds itself again as a butterfly.",
    "Butterflies drink through a long tongue that stays curled up like a garden hose when they're not using it.",
    "Butterflies can't fly when they're cold: they sit in the sun with their wings open to warm up.",
    "Butterfly wings are covered in thousands of tiny scales, like the tiles on a roof. That's where the colours are.",
    "A butterfly's eyes are made of thousands of tiny eyes. They can see colours we can't.",
    "Monarch caterpillars eat only milkweed. It makes them taste nasty, so birds leave them alone.",
    "Fireflies make their light with a chemical in their tails. They flash to find each other in the dark.",
    "A caterpillar has twelve eyes, but it can only tell light from dark with them.",
    "Some butterflies live only a week or two; monarchs that fly south can live eight months.",
    "Moths and butterflies are cousins. Most moths fly at night; most butterflies fly by day.",
};
#define NFACTS ((int)(sizeof FACTS / sizeof FACTS[0]))
/* (the kinds' facts, for butterfly.py's KINDS: unused there too, but kept with them) */

static krng R;
static double uni(double a, double b) { return k_uniform(&R, a, b); }
static float lerp(float a, float b, float k) { return a + (b - a) * k; }
static uint32_t mix(uint32_t c, uint32_t d, float k)    /* (int(): towards zero, as butterfly.py's) */
{
    return k_rgb((int)lerp((float)k_r(c), (float)k_r(d), k), (int)lerp((float)k_g(c), (float)k_g(d), k), (int)lerp((float)k_b(c), (float)k_b(d), k));
}

/* ---------------------------------------------------------------- the garden's picture */
#define NPLANTS 3
#define NLEAVES (NPLANTS * 14)
#define NFLOWERS 8
enum { CONE, ZINNIA, DAISY };
typedef struct { float x, y, a, l, w; } Leaf;           /* base on the stem, angle (radians, base to tip), length, width */
typedef struct { float x, y; uint32_t col; int kind; } Flower;
typedef struct { float x, top, lean; } Plant;
static Leaf leaves[NLEAVES];
static Flower flowers[NFLOWERS];
static Plant plants[NPLANTS];
#ifndef KIT_STRIP_ROWS
static kimg day_pic, night_pic;
#endif

static int by_x(const void *a, const void *b) { float d = ((const Flower *)a)->x - ((const Flower *)b)->x; return (d > 0) - (d < 0); }

/* the garden, day or night, twice the size (k_draw_half: perhaps a strip of it, its rows from oy; the same each time) */
typedef struct { bool night; uint64_t seed; } Pic;
static void picture_draw(kimg *big, void *ctx)
{
    bool night = ((Pic *)ctx)->night;
    krng r; k_seed(&r, ((Pic *)ctx)->seed + 1);
    #define RU(a, b) ((float)k_uniform(&r, (a), (b)))
    const int S = 2;
    kimg img = *big;
    uint32_t top = night ? 0x080e22 : 0x78baec, low = night ? 0x1a2848 : 0xd6ecf8;
    for (int ly = 0; ly < img.h; ly++) {                  /* (bands of 4 rows, as butterfly.py's rectangles) */
        int y = img.oy + ly;
        uint32_t c = mix(top, low, (float)(y / 4 * 4) / (H * S)), *p = img.px + (size_t)ly * img.stride;
        for (int x = 0; x < img.w; x++) p[x] = c;
    }
    if (night) {
        for (int i = 0; i < 140; i++) {
            float x = RU(0, W * S), y = RU(0, 300 * S), rr = RU(0.8, 2.2);
            k_ellipse(&img, x - rr, y - rr, x + rr, y + rr, 0xe6e6fa);
        }
        k_ellipse(&img, 370 * S, 96 * S, 410 * S, 136 * S, 0xf6f2dc);
        k_ellipse(&img, 382 * S, 92 * S, 422 * S, 132 * S, mix(top, low, 0.24f));
    } else {
        static const float CL[3][3] = { { 120, 120, 90 }, { 360, 80, 70 }, { 640, 140, 110 } };
        for (int c = 0; c < 3; c++) for (int k = 0; k < 5; k++) {
            float cx = CL[c][0], cy = CL[c][1], w = CL[c][2];
            float ox = (k - 2) * w * 0.3f, oy = (float)(abs(k - 2) * 9), rr = w * (0.45f - abs(k - 2) * 0.08f);
            k_ellipse(&img, (cx + ox - rr) * S, (cy + oy - rr * 0.7f) * S, (cx + ox + rr) * S, (cy + oy + rr * 0.7f) * S, 0xfafcff);
        }
    }
    uint32_t hill = night ? 0x1c2c32 : 0x96c478;
    float pts[2 * (W / 10 + 4)]; int n = 0;
    for (int x = 0; x < W + 10; x += 10) { pts[n++] = (float)x * S; pts[n++] = (330 + 26 * sinf(x / 140.0f) + 14 * sinf(x / 47.0f + 2)) * S; }
    pts[n++] = W * S; pts[n++] = H * S; pts[n++] = 0; pts[n++] = H * S;
    k_poly(&img, pts, n / 2, hill);
    /* the fence */
    uint32_t wood = night ? 0x36343c : 0xc4a074;
    k_rect(&img, 0, 316 * S, W * S, 324 * S, wood); k_rect(&img, 0, 350 * S, W * S, 358 * S, wood);
    for (int x = 10; x < W; x += 46) {
        float p[10] = { (float)x * S, 380.0f * S, (float)x * S, 300.0f * S, (x + 9.0f) * S, 290.0f * S, (x + 18.0f) * S, 300.0f * S, (x + 18.0f) * S, 380.0f * S };
        k_poly(&img, p, 5, mix(wood, 0xffffff, 0.12f));
    }
    uint32_t grass = night ? 0x162a22 : 0x60a448;
    k_rect(&img, 0, GROUND * S, W * S, H * S, grass);
    for (int i = 0; i < 900; i++) {
        float x = RU(0, W), y = RU(GROUND - 6, H), h = RU(6, 16);
        uint32_t c = mix(grass, night ? 0x0a1612 : 0x285a1e, RU(0, 0.6));
        float xy[4] = { x * S, y * S, (x + RU(-4, 4)) * S, (y - h) * S };
        k_line(&img, xy, 2, S, c);
    }
    /* flowers (stems, leaves, heads) */
    uint32_t stem = night ? 0x183224 : 0x468c3c;
    for (int i = 0; i < NFLOWERS; i++) {
        const Flower *f = &flowers[i];
        float x = f->x, y = f->y;
        uint32_t col = night ? mix(f->col, 0x141e3c, 0.72f) : f->col;
        float xy[4] = { x * S, (GROUND + 8) * S, x * S, y * S };
        k_line(&img, xy, 2, 3 * S, stem);
        for (int k = 0; k < 2; k++) {
            float ly = y + 40 + 40 * k;
            if (ly < GROUND) { k_ellipse(&img, (x - 16) * S, (ly - 4) * S, x * S, (ly + 4) * S, stem); k_ellipse(&img, x * S, (ly + 8) * S, (x + 16) * S, (ly + 16) * S, stem); }
        }
        int np = f->kind == DAISY ? 14 : f->kind == CONE ? 12 : 16; float rr = f->kind == DAISY ? 17 : f->kind == CONE ? 18 : 15;
        for (int k = 0; k < np; k++) {
            float a = k * 2 * PI_F / np, ex = x + cosf(a) * rr * 0.6f, ey = y + sinf(a) * rr * 0.45f;
            k_ellipse(&img, (ex - rr * 0.45f) * S, (ey - rr * 0.22f) * S, (ex + rr * 0.45f) * S, (ey + rr * 0.22f) * S, mix(col, 0, 0.12f * (k % 2)));
        }
        uint32_t centre = f->kind == DAISY ? 0xf0be28 : f->kind == CONE ? 0x82461e : 0xc8a028;
        if (night) centre = mix(centre, 0x141e3c, 0.72f);
        k_ellipse(&img, (x - 6) * S, (y - 5) * S, (x + 6) * S, (y + 5) * S, centre);
    }
    /* the milkweed: stems and leaves */
    uint32_t leaf_c = night ? 0x18342a : 0x589e5c, vein = mix(leaf_c, 0xdcf0c8, 0.35f);
    for (int i = 0; i < NPLANTS; i++) {
        const Plant *p = &plants[i];
        float xy[4] = { p->x * S, (GROUND + 8) * S, (p->x + p->lean) * S, p->top * S };
        k_line(&img, xy, 2, 5 * S, mix(leaf_c, 0x285028, 0.3f));
        uint32_t fc = night ? 0x3c3450 : 0xe696b4;            /* (a cluster of pink milkweed flowers on top) */
        for (int k = 0; k < 9; k++) {
            float a = k * 0.7f, rr = 5 + k * 1.2f, fx = p->x + p->lean + cosf(a) * rr, fy = p->top - 6 + sinf(a) * rr * 0.5f;
            k_ellipse(&img, (fx - 4) * S, (fy - 4) * S, (fx + 4) * S, (fy + 4) * S, fc);
        }
    }
    for (int i = 0; i < NLEAVES; i++) {
        const Leaf *L = &leaves[i];
        float p[2 * 34]; int m = 0;
        for (int k = 0; k <= 16; k++) {
            float t = k / 16.0f, u = t * L->l, v = sinf(t * PI_F) * L->w * 0.5f;
            p[m++] = (L->x + u * cosf(L->a) - v * sinf(L->a)) * S; p[m++] = (L->y + u * sinf(L->a) + v * cosf(L->a)) * S;
        }
        for (int k = 16; k >= 0; k--) {
            float t = k / 16.0f, u = t * L->l, v = -sinf(t * PI_F) * L->w * 0.5f;
            p[m++] = (L->x + u * cosf(L->a) - v * sinf(L->a)) * S; p[m++] = (L->y + u * sinf(L->a) + v * cosf(L->a)) * S;
        }
        k_poly(&img, p, m / 2, leaf_c);
        float xy[4] = { L->x * S, L->y * S, (L->x + L->l * cosf(L->a)) * S, (L->y + L->l * sinf(L->a)) * S };
        k_line(&img, xy, 2, S, vein);
    }
    #undef RU
}
static void picture(kimg *dst, bool night, uint64_t seed)
{
    Pic c = { night, seed };
    if (!k_draw_half(dst, picture_draw, &c)) k_fill(dst, night ? 0x080e22 : 0x78baec);
}

static uint64_t garden_seed;
static void garden_new(uint64_t seed)
{
    krng r; k_seed(&r, seed);
    #define RU(a, b) ((float)k_uniform(&r, (a), (b)))
    static const float PX[NPLANTS] = { 150, 425, 690 };
    int nl = 0;
    for (int i = 0; i < NPLANTS; i++) {
        float px = PX[i], top = RU(170, 200), lean = RU(-14, 14);
        plants[i] = (Plant){ px, top, lean };
        const int n = 7;
        for (int j = 0; j < n; j++) {
            float k = (j + 1.0f) / (n + 1), x = px + lean * k, y = GROUND - (GROUND - top) * k;
            for (int side = -1; side <= 1; side += 2) {
                float a = (-PI_F / 2 + side * (0.95f - 0.35f * k)) + RU(-0.1, 0.1);
                float l = RU(40, 52) * (1 - 0.3f * k), w = RU(15, 19) * (1 - 0.25f * k);
                leaves[nl++] = (Leaf){ x, y, a, l, w };
            }
        }
    }
    static const struct { int kind; uint32_t col; } FK[8] = {
        { CONE, 0xe86ea0 }, { ZINNIA, 0xfa7832 }, { DAISY, 0xfafaf5 }, { ZINNIA, 0xe63c46 },
        { CONE, 0xbe6edc }, { DAISY, 0xfadc46 }, { ZINNIA, 0xfaaa28 }, { CONE, 0xf08caa } };
    static const float XS[NFLOWERS] = { 55, 255, 300, 345, 535, 580, 790 - 30, 620 };
    for (int i = 0; i < NFLOWERS; i++) {
        float y = RU(230, 330);
        flowers[i] = (Flower){ XS[i] + RU(-10, 10), y, FK[i % 8].col, FK[i % 8].kind };
    }
    qsort(flowers, NFLOWERS, sizeof flowers[0], by_x);
    #undef RU
    garden_seed = seed;
#ifndef KIT_STRIP_ROWS
    picture(&day_pic, false, seed);
    picture(&night_pic, true, seed);
#endif
}

/* a point along leaf i (t 0 base .. 1 tip), up px above its middle line (negative: below) */
static void leaf_point(int i, float t, float up, float *px, float *py)
{
    const Leaf *L = &leaves[i];
    float u = t * L->l, nx = -sinf(L->a), ny = cosf(L->a);  /* ("above": the side away from the ground) */
    if (ny > 0) { nx = -nx; ny = -ny; }
    *px = L->x + u * cosf(L->a) + nx * up; *py = L->y + u * sinf(L->a) + ny * up;
}

/* ---------------------------------------------------------------- the butterflies */
enum { FLY, LEAVE, DRY, SIP, LAY, ROOST };
enum { G_NONE, G_FLOWER, G_LEAF, G_ROOST };
typedef struct {
    int kind; double age, life; bool wild;
    float x, y, vx, vy, heading, phase; int state; float timer, tx, ty; int goal, goal_leaf; float dry, seed; int eggs;
} Fly;
#define MAXFLIES 24
#define MAXYOUNG 64
typedef struct { int leaf, kind; double prog; } Egg;     /* (an egg, a chrysalis: prog 0..1) */
typedef struct { int leaf, kind; double grow, pos; } Cat;

static Fly flies[MAXFLIES]; static int nflies;
static Egg eggs[MAXYOUNG], chrys[MAXYOUNG]; static int neggs, nchrys;
static Cat cats[MAXYOUNG]; static int ncats;
static double created;
static float fireflies[9][4];
static char event_head[48], event_body[200]; static bool event_on; static double event_at = -1e9;
static int fact_i; static double fact_at;
static float light_k = -1; static bool shown_ok; static double saved_at, visit_at;
static kconf conf;
static kimg screen, bgpic;                               /* the background as fx has it; the garden in this light */
static khold hold;
static volatile int quit_;
void butterfly_stop(void) { quit_ = 1; }

static int kind_of(const char *s) { for (int i = 0; i < NKINDS; i++) if (!strcmp(s, KINDS[i].key)) return i; return -1; }

/* ---- keeping it: garden.json, as butterfly.py's */
static Fly *new_fly(int kind, bool wild, bool edge, double age, double life, const float *at);
static void load(void)
{
    nflies = neggs = ncats = nchrys = 0;
    enum { MAXJ = 32768 };
    char *text = malloc(MAXJ + 1);
    int len = text ? kp_load("garden.json", text, MAXJ) : -1;
    kjson *s = NULL;
    if (len > 0 && len < MAXJ) { text[len] = 0; s = k_json_parse(text); }
    if (!s || s->type != KJ_OBJ || !s->n) {
        k_json_free(s); free(text);
        created = k_wall();
        int free_[NLEAVES]; for (int i = 0; i < NLEAVES; i++) free_[i] = i;   /* (a garden to start with: something at every stage) */
        for (int i = NLEAVES - 1; i > 0; i--) { int j = k_randrange(&R, 0, i + 1), t = free_[i]; free_[i] = free_[j]; free_[j] = t; }
        int nf = NLEAVES;
        eggs[neggs++] = (Egg){ free_[--nf], MONARCH, 0.5 }; eggs[neggs++] = (Egg){ free_[--nf], BLUE, 0.2 };
        cats[ncats++] = (Cat){ free_[--nf], MONARCH, 0.35, uni(0.2, 0.8) }; cats[ncats++] = (Cat){ free_[--nf], SWALLOWTAIL, 0.7, uni(0.2, 0.8) };
        chrys[nchrys++] = (Egg){ free_[--nf], PAINTED, 0.8 };
        new_fly(MONARCH, true, false, 0, -1, NULL); new_fly(WHITE, true, false, 0, -1, NULL);
        return;
    }
    created = k_json_num(k_json_get(s, "created"), k_wall());
    const char *names[3] = { "eggs", "cats", "chrys" };
    for (int l = 0; l < 3; l++) {
        const kjson *a = k_json_get(s, names[l]);
        for (const kjson *e = a ? a->kid : NULL; e; e = e->next) {
            int leaf = (int)k_json_num(k_json_at(e, 0), -1), kind = kind_of(k_json_str(k_json_at(e, 1), ""));
            if (leaf < 0 || leaf >= NLEAVES || kind < 0) continue;
            double p = k_json_num(k_json_at(e, 2), 0);
            if (l == 0 && neggs < MAXYOUNG) eggs[neggs++] = (Egg){ leaf, kind, p };
            if (l == 1 && ncats < MAXYOUNG) cats[ncats++] = (Cat){ leaf, kind, p, k_json_num(k_json_at(e, 3), 0.5) };
            if (l == 2 && nchrys < MAXYOUNG) chrys[nchrys++] = (Egg){ leaf, kind, p };
        }
    }
    const kjson *fl = k_json_get(s, "flies");
    for (const kjson *f = fl ? fl->kid : NULL; f; f = f->next) {
        int kind = kind_of(k_json_str(k_json_at(f, 0), ""));
        if (kind >= 0) new_fly(kind, k_json_bool(k_json_at(f, 2), false), false, k_json_num(k_json_at(f, 1), 0), k_json_num(k_json_at(f, 3), 1), NULL);
    }
    k_json_free(s); free(text);
}

static void save(void)
{
    enum { MAXJ = 32768 };
    char *b = malloc(MAXJ); int n = 0;
    if (!b) return;
    #define OUT(...) do { if (n < MAXJ) n += snprintf(b + n, (size_t)(MAXJ - n), __VA_ARGS__); } while (0)
    OUT("{\"created\": %.17g, \"eggs\": [", created);
    for (int i = 0; i < neggs; i++) OUT("%s[%d, \"%s\", %.17g]", i ? ", " : "", eggs[i].leaf, KINDS[eggs[i].kind].key, eggs[i].prog);
    OUT("], \"cats\": [");
    for (int i = 0; i < ncats; i++) OUT("%s[%d, \"%s\", %.17g, %.17g]", i ? ", " : "", cats[i].leaf, KINDS[cats[i].kind].key, cats[i].grow, cats[i].pos);
    OUT("], \"chrys\": [");
    for (int i = 0; i < nchrys; i++) OUT("%s[%d, \"%s\", %.17g]", i ? ", " : "", chrys[i].leaf, KINDS[chrys[i].kind].key, chrys[i].prog);
    OUT("], \"flies\": [");
    for (int i = 0, k = 0; i < nflies; i++) if (flies[i].state != LEAVE)
        OUT("%s[\"%s\", %.17g, %s, %.17g]", k++ ? ", " : "", KINDS[flies[i].kind].key, flies[i].age, flies[i].wild ? "true" : "false", flies[i].life);
    OUT("]}");
    #undef OUT
    if (n < MAXJ) kp_save("garden.json", b, n);
    free(b);
}

static double speed(void)
{
    const char *e = getenv("BUTTERFLY_X");                /* (tools/snap.py: life faster, to test it) */
    double x = k_sim > 0 && e && *e ? atof(e) : 1.0;
    const char *v = k_conf_get(&conf, "SPEED", "normal");
    for (int i = 0; i < 3; i++) if (!strcmp(v, SPEED_KEYS[i])) return SPEED_X[i] * x;
    return x;
}
static bool facts_on(void) { return strcmp(k_conf_get(&conf, "FACTS", "1"), "0") != 0; }

static void pick_flower(Fly *f)
{
    int i = k_randrange(&R, 0, NFLOWERS + NPLANTS);
    float x, y;
    if (i < NFLOWERS) { x = flowers[i].x; y = flowers[i].y; }
    else { const Plant *p = &plants[i - NFLOWERS]; x = p->x + p->lean; y = p->top - 6; }
    f->tx = x; f->ty = y - 4; f->goal = G_FLOWER;
}

static Fly *new_fly(int kind, bool wild, bool edge, double age, double life, const float *at)
{
    if (nflies >= MAXFLIES) return NULL;
    float x, y;
    if (at) { x = at[0]; y = at[1]; }
    else if (edge) { x = k_random(&R) < 0.5 ? -30 : W + 30; y = (float)uni(150, 300); }
    else { x = (float)uni(100, W - 100); y = (float)uni(160, 300); }
    Fly *f = &flies[nflies++];
    memset(f, 0, sizeof *f);
    f->kind = kind; f->age = age; f->wild = wild; f->life = life >= 0 ? life : wild ? uni(900, 2400) : 1.0;
    f->x = x; f->y = y; f->heading = -PI_F / 2; f->seed = (float)uni(0, 100);
    f->state = FLY; f->tx = x; f->ty = y;
    f->phase = (float)uni(0, 6);
    pick_flower(f);
    return f;
}

static void say(const char *head, const char *fmt, const char *what)
{
    snprintf(event_head, sizeof event_head, "%s", head);
    char lower[32]; int i = 0;
    for (; what && what[i] && i < 31; i++) lower[i] = (char)(what[i] >= 'A' && what[i] <= 'Z' ? what[i] + 32 : what[i]);
    lower[i] = 0;
    snprintf(event_body, sizeof event_body, fmt, lower);
    event_on = true; event_at = k_now(); shown_ok = false;
}

/* ---- the light, the top of the screen */
static void set_light(bool force)
{
    float k = (float)k_daylight(k_wall());
    k = rintf(k * 20) / 20;
    if (!force && k == light_k) return;
    light_k = k;
#ifndef KIT_STRIP_ROWS
    k_blend(&bgpic, &night_pic, &day_pic, k);
#else
    /* (no room to keep the garden by day and by night: both drawn again a strip at a time, and blended) */
    kimg d = k_new(W, KIT_STRIP_ROWS), n = k_new(W, KIT_STRIP_ROWS);
    for (int y = 0; y < H; y += KIT_STRIP_ROWS) {
        int rows = H - y < KIT_STRIP_ROWS ? H - y : KIT_STRIP_ROWS;
        kimg b = k_sub(&bgpic, 0, y, W, rows);
        if (!d.px || !n.px) { k_fill(&b, k > 0.5f ? 0x78baec : 0x080e22); continue; }
        d.h = n.h = rows; d.oy = n.oy = y;
        picture(&d, false, garden_seed); picture(&n, true, garden_seed);
        k_blend(&b, &n, &d, k);
    }
    d.h = n.h = KIT_STRIP_ROWS; k_free(&d); k_free(&n);
#endif
    kfx_light_k(0.35f + 0.65f * k, 0x0e162e);
    k_paste(&screen, &bgpic, 0, 0); kfx_dirty(0, 0, W, H);
    shown_ok = false;
}

static int adults_here(void)
{
    int b = 0;
    for (int i = 0; i < nflies; i++) if (flies[i].state != LEAVE && flies[i].x > -20 && flies[i].x < W + 20) b++;
    return b;
}

static void draw_top(void)
{
    ktm lt; k_local(k_wall(), &lt);
    double now = k_now();
    if (event_on && now - event_at > EVENT_SECS) { event_on = false; shown_ok = false; }
    if (!event_on && now - fact_at > FACT_SECS) { fact_i++; fact_at = now; shown_ok = false; }
    static int key[8];
    int k2[8] = { lt.hour, lt.min, neggs, ncats, nchrys, adults_here(), (int)(light_k * 20), 0 };
    if (shown_ok && !memcmp(key, k2, sizeof key)) return;
    memcpy(key, k2, sizeof key); shown_ok = true;
    bool dark = light_k < 0.5f;
    kimg img = k_sub(&screen, HEAD[0], HEAD[1], HEAD[2] - HEAD[0], HEAD[3] - HEAD[1]), pic = k_sub(&bgpic, HEAD[0], HEAD[1], img.w, img.h);
    k_paste(&img, &pic, 0, 0);
    uint32_t ink = dark ? 0xe6ecfa : 0x14243c, sub = dark ? 0xb4bedc : 0x283c50;
    char s[200]; snprintf(s, sizeof s, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
    k_text(&img, 6, -6, s, k_font(54, true), ink, "la");
    int e = neggs, c = ncats, p = nchrys, b = adults_here(), day = (int)floor((k_wall() - created) / 86400) + 1;
    snprintf(s, sizeof s, "Day %d  \xC2\xB7  %d egg%s \xC2\xB7 %d caterpillar%s \xC2\xB7 %d chrysalis%s \xC2\xB7 %d butterfl%s",
             day, e, e == 1 ? "" : "s", c, c == 1 ? "" : "s", p, p == 1 ? "" : "es", b, b == 1 ? "y" : "ies");
    k_text(&img, 9, 62, s, k_font(12, true), sub, "la");
    hold.kept = false; hold.shown = -1;                    /* (the bar's drawn again over the new picture) */
    kfx_dirty(HEAD[0], HEAD[1], img.w, img.h);
    kimg d = k_sub(&screen, CARD[0], CARD[1], CARD[2] - CARD[0], CARD[3] - CARD[1]); pic = k_sub(&bgpic, CARD[0], CARD[1], d.w, d.h);
    k_paste(&d, &pic, 0, 0);
    const char *head = NULL, *body = NULL;
    if (event_on) { head = event_head; body = event_body; }
    else if (facts_on()) { head = "BUTTERFLY FACT"; body = FACTS[fact_i % NFACTS]; }
    if (head) {
        char lines[4][96]; const kfont *f = k_font(13, false);
        int n = k_wrap(body, f, d.w - 24, lines, 4);
        k_rrect_blend(&d, 0, 0, d.w - 1, 30 + 17 * n, 10, 0x102216, 200);
        char up[48]; int i = 0;
        for (; head[i] && i < 47; i++) up[i] = (char)(head[i] >= 'a' && head[i] <= 'z' ? head[i] - 32 : head[i]);
        up[i] = 0;
        k_text(&d, 12, 7, up, k_font(13, true), 0xfad65a, "la");
        for (int j = 0; j < n; j++) k_text(&d, 12, 26 + j * 17, lines[j], f, 0xf0f8f0, "la");
    }
    kfx_dirty(CARD[0], CARD[1], d.w, d.h);
}

static void draw_hold(float k)
{
    if (k_hold_bar(&screen, HOLD_BAR, k, &hold)) kfx_show(HOLD_BAR[0], HOLD_BAR[1], HOLD_BAR[2] - HOLD_BAR[0], HOLD_BAR[3] - HOLD_BAR[1]);
}

/* ---- life */
static int free_leaves(int *out)
{
    bool used[NLEAVES] = { 0 };
    for (int i = 0; i < neggs; i++) used[eggs[i].leaf] = true;
    for (int i = 0; i < ncats; i++) used[cats[i].leaf] = true;
    for (int i = 0; i < nchrys; i++) used[chrys[i].leaf] = true;
    for (int i = 0; i < nflies; i++) if (flies[i].goal == G_LEAF) used[flies[i].goal_leaf] = true;
    int n = 0;
    for (int i = 0; i < NLEAVES; i++) if (!used[i]) out[n++] = i;
    return n;
}

static void life_step(float dt)
{
    double sp = speed() * dt;
    for (int i = 0; i < neggs; i++) {
        Egg *e = &eggs[i];
        e->prog += sp / STAGE[S_EGG];
        if (e->prog >= 1) {
            if (ncats < MAXYOUNG) cats[ncats++] = (Cat){ e->leaf, e->kind, 0.0, 0.3 };
            say("Hatched!", "A tiny %s caterpillar came out of its egg. Its first meal: the eggshell.", KINDS[e->kind].name);
            eggs[i--] = eggs[--neggs];
        }
    }
    for (int i = 0; i < ncats; i++) {
        Cat *c = &cats[i];
        c->grow += sp / STAGE[S_CAT];
        c->pos = fmax(0.15, fmin(0.85, c->pos + sin(k_now() * 0.05 + c->leaf) * dt * 0.004));
        if (c->grow >= 1) {
            if (nchrys < MAXYOUNG) chrys[nchrys++] = (Egg){ c->leaf, c->kind, 0.0 };
            say("A chrysalis!", "The %s caterpillar has hung itself up and made a chrysalis. Inside, it's turning into a butterfly.", KINDS[c->kind].name);
            cats[i--] = cats[--ncats];
        }
    }
    for (int i = 0; i < nchrys; i++) {
        Egg *p = &chrys[i];
        p->prog += sp / STAGE[S_CHRYS];
        if (p->prog >= 1) {
            float at[2]; leaf_point(p->leaf, 0.5f, -14, &at[0], &at[1]); at[1] += 10;
            Fly *f = new_fly(p->kind, false, false, 0, -1, at);
            if (f) { f->state = DRY; f->dry = 0; f->heading = PI_F / 2; }
            say("A new butterfly!", "A %s came out of its chrysalis. Its wings are crumpled and wet: it hangs still until they dry.", KINDS[p->kind].name);
            chrys[i--] = chrys[--nchrys];
        }
    }
    float light = light_k;
    for (int i = 0; i < nflies; i++) {
        Fly *f = &flies[i];
        if (f->wild) f->age += dt; else f->age += sp / STAGE[S_ADULT];
        bool done = f->wild ? f->age >= f->life : f->age >= 1;
        if (done && f->state != LEAVE && f->state != DRY) {
            f->state = LEAVE; f->tx = k_random(&R) < 0.5 ? -60 : W + 60; f->ty = (float)uni(60, 200); f->goal = G_NONE;
        }
        /* (a grown-up one lays an egg now and then, by day) */
        if (f->state == FLY && light > 0.6f && f->eggs < 3 && (f->wild || f->age > 0.1) && k_random(&R) < dt / 240.0) {
            if (neggs + ncats + nchrys < MAX_YOUNG) {
                int fr[NLEAVES], n = free_leaves(fr);
                if (n) {
                    int l = fr[k_randrange(&R, 0, n)]; float x, y; leaf_point(l, 0.55f, 3, &x, &y);
                    f->tx = x; f->ty = y; f->goal = G_LEAF; f->goal_leaf = l;
                }
            }
        }
    }
    /* visitors */
    int adults = 0;
    for (int i = 0; i < nflies; i++) if (flies[i].state != LEAVE) adults++;
    if (light > 0.6f && k_now() >= visit_at) {
        visit_at = k_now() + uni(120, 360);
        if (adults < 3 || (adults < MAX_ADULTS && k_random(&R) < 0.3)) {
            int kind = k_randrange(&R, 0, NKINDS);
            if (new_fly(kind, true, true, 0, -1, NULL)) say("A visitor", "A wild %s flew in for the flowers.", KINDS[kind].name);
        }
    }
}

static bool fly_step(Fly *f, float dt)                   /* (false: it's gone) */
{
    f->phase += dt * (f->state == FLY || f->state == LEAVE ? 16 : 1.2f);
    float light = light_k;
    if (f->state == DRY) {
        f->dry += dt / DRY_SECS;
        if (f->dry >= 1) { f->state = FLY; pick_flower(f); }
        return true;
    }
    if (f->state == SIP || f->state == LAY || f->state == ROOST) {
        f->timer -= dt;
        if (f->state == ROOST && light > 0.5f) f->timer = fminf(f->timer, (float)uni(0, 20));
        if (f->timer <= 0) {
            if (f->state == LAY && f->goal == G_LEAF) {
                if (neggs < MAXYOUNG) eggs[neggs++] = (Egg){ f->goal_leaf, f->kind, 0.0 };
                f->eggs++;
                say("An egg!", "A %s laid an egg on a milkweed leaf. It's as small as a pinhead.", KINDS[f->kind].name);
            }
            f->state = FLY; f->goal = G_NONE; pick_flower(f);
        }
        return true;
    }
    if (f->state == FLY && light < 0.3f && f->goal != G_ROOST) {
        const Flower *fl = &flowers[k_randrange(&R, 0, NFLOWERS)];
        f->tx = fl->x; f->ty = fl->y - 4; f->goal = G_ROOST;
    }
    float dx = f->tx - f->x, dy = f->ty - f->y, dist = hypotf(dx, dy);
    if (dist < 4 && f->state == FLY) {
        int g = f->goal ? f->goal : G_FLOWER;
        f->x = f->tx; f->y = f->ty; f->vx = f->vy = 0;
        if (g == G_LEAF) { f->state = LAY; f->timer = (float)uni(5, 9); }
        else if (g == G_ROOST) { f->state = ROOST; f->timer = 1e9f; }
        else { f->state = SIP; f->timer = (float)uni(8, 30); }
        f->heading = -PI_F / 2 + (float)uni(-0.6, 0.6);
        return true;
    }
    if (f->state == LEAVE && (f->x < -50 || f->x > W + 50)) return false;
    float sp = f->state == LEAVE ? 70 : 52, t = (float)k_now() + f->seed;
    float wx = sinf(t * 1.7f) * 40 + sinf(t * 4.3f) * 18, wy = cosf(t * 2.1f) * 30 + sinf(t * 6.1f) * 22, want_x = 0, want_y = 0;
    if (dist > 0.1f) { float k = fminf(1.0f, dist / 30); want_x = dx / dist * sp * k + wx * k; want_y = dy / dist * sp * k + wy * k; }
    f->vx += (want_x - f->vx) * fminf(1, dt * 3); f->vy += (want_y - f->vy) * fminf(1, dt * 3);
    f->x += f->vx * dt; f->y += f->vy * dt;
    f->y = fminf(f->y, GROUND - 6);
    if (fabsf(f->vx) + fabsf(f->vy) > 5) {
        float h = atan2f(f->vy, f->vx), dh = fmodf(h - f->heading + PI_F, 2 * PI_F);
        if (dh < 0) dh += 2 * PI_F;
        f->heading += (dh - PI_F) * fminf(1, dt * 5);
    }
    return true;
}

/* ---- drawing */
static void draw_fly(const Fly *f)
{
    const Kind *K = &KINDS[f->kind];
    float open_k;
    if (f->state == FLY || f->state == LEAVE) open_k = 0.25f + 0.75f * fabsf(sinf(f->phase));
    else if (f->state == DRY) open_k = 0.12f + 0.3f * f->dry;
    else if (f->state == ROOST) open_k = 0.1f;
    else open_k = 0.55f + 0.4f * sinf(f->phase);
    float size = K->size * SCALE * (f->state == DRY ? 0.55f + 0.45f * f->dry : 1.0f);
    float th = f->heading, c = cosf(th), s = sinf(th);
    #define AT(u, v, X, Y) do { float u_ = (u), v_ = (v); X = f->x + u_ * c - v_ * s; Y = f->y + u_ * s + v_ * c; } while (0)
    float cx, cy;
    kfx_group();
    for (int side = -1; side <= 1; side += 2) {
        /* (hind wing, then fore wing; an edge round each) */
        static const float WG[2][4] = { { -0.22f, 0.42f, 0.44f, 0.32f }, { 0.14f, 0.55f, 0.58f, 0.38f } };
        for (int w = 0; w < 2; w++) {
            AT(WG[w][0] * size, side * WG[w][1] * size * open_k, cx, cy);
            float ang = th + PI_F / 2 + side * 0.25f;
            kfx_ell(cx, cy, WG[w][2] * size * open_k + 1.6f, WG[w][3] * size + 1.6f, ang, K->edge);
            kfx_ell(cx, cy, WG[w][2] * size * open_k, WG[w][3] * size, ang, K->wing);
        }
        if (open_k > 0.3f) {
            if (f->kind == ADMIRAL) {
                AT(0.2f * size, side * 0.62f * size * open_k, cx, cy);
                kfx_ell(cx, cy, 0.12f * size * open_k + 1, 0.3f * size, th + PI_F / 2 + side * 1.1f, ADMIRAL_BAND);
            }
            AT(0.3f * size, side * 0.92f * size * open_k, cx, cy);
            kfx_dot(cx, cy, fmaxf(1.2f, 0.07f * size), K->spot);
            if (f->kind == MONARCH) {
                static const float KS[2] = { 0.75f, 0.5f };
                for (int k = 0; k < 2; k++) { AT((0.3f - KS[k] * 0.2f) * size, side * KS[k] * 1.1f * size * open_k, cx, cy); kfx_dot(cx, cy, 1.1f, K->spot); }
            }
            if (f->kind == SWALLOWTAIL) {
                float a0x, a0y, a1x, a1y;
                AT(-0.5f * size, side * 0.3f * size * open_k, a0x, a0y); AT(-0.85f * size, side * 0.38f * size * open_k, a1x, a1y);
                kfx_line(a0x, a0y, a1x, a1y, 2.2f, K->edge);
                AT(-0.42f * size, side * 0.35f * size * open_k, cx, cy); kfx_dot(cx, cy, 1.6f, K->spot);
            }
        }
    }
    float bx, by, hx, hy, ex, ey;
    AT(0, 0, bx, by);
    kfx_ell(bx, by, 0.5f * size, 0.1f * size + 0.6f, th, 0x241c18);
    AT(0.46f * size, 0, hx, hy);
    for (int side = -1; side <= 1; side += 2) {
        AT(0.85f * size, side * 0.22f * size, ex, ey);
        kfx_line(hx, hy, ex, ey, 1.0f, 0x28201c); kfx_dot(ex, ey, 1.3f, 0x28201c);
    }
    #undef AT
}

static void draw_cat(const Cat *c)
{
    const Kind *K = &KINDS[c->kind];
    const int n = 8;
    float grow = (float)c->grow, pos = (float)c->pos, seg = 2.4f + 4.4f * grow, r = 2.4f + 4.2f * grow, t = (float)k_now() * 1.3f + c->leaf, L = leaves[c->leaf].l;
    kfx_group();
    for (int k = 0; k < n; k++) {
        float tt = pos - (k - n / 2.0f) * seg / L * 0.9f, hump = fmaxf(0.0f, sinf(t - k * 0.7f)) * r * 0.5f, x, y;
        leaf_point(c->leaf, fmaxf(0.05f, fminf(0.98f, tt)), r + 1 + hump, &x, &y);
        kfx_dot(x, y, r, K->stripes[k % K->nstripes]);
    }
    float hx, hy;
    leaf_point(c->leaf, fmaxf(0.05f, fminf(0.98f, pos + n / 2.0f * seg / L * 0.9f)), r + 1, &hx, &hy);
    kfx_dot(hx, hy, r * 1.05f, 0x221e1e);
}

static void draw_egg(const Egg *e)
{
    float x, y; leaf_point(e->leaf, 0.6f, 2.5f, &x, &y);
    kfx_group();
    kfx_ell(x, y, 3.0f, 3.8f, 0, 0xfaf6dc); kfx_dot(x - 0.8f, y - 1.2f, 1.0f, 0xffffff);
}

static void draw_chrys(const Egg *p)
{
    float x, y; leaf_point(p->leaf, 0.5f, -3, &x, &y);
    const float z = 1.35f;
    uint32_t col = KINDS[p->kind].chrys;
    if (p->prog > 0.8) col = mix(col, p->kind != WHITE ? KINDS[p->kind].wing : 0xe6e6dc, (float)((p->prog - 0.8) / 0.2 * 0.8));
    float sway = sinf((float)k_now() * 0.8f + p->leaf) * 1.5f;
    kfx_group();
    kfx_line(x, y, x + sway * 0.3f, y + 6 * z, 1.2f, 0x3c3c32);
    kfx_ell(x + sway, y + 15 * z, 6.5f * z, 10 * z, 0, col);
    kfx_ell(x + sway - 1.8f * z, y + 12 * z, 1.8f * z, 5 * z, 0, mix(col, 0xffffff, 0.35f));
    for (int k = 0; k < 3; k++) kfx_dot(x + sway + (k - 1) * 3 * z, y + 8 * z, 1.1f, 0xdcb43c);
}

static void draw(void)
{
    kfx_clear();
    for (int i = 0; i < neggs; i++) draw_egg(&eggs[i]);
    for (int i = 0; i < ncats; i++) draw_cat(&cats[i]);
    for (int i = 0; i < nchrys; i++) draw_chrys(&chrys[i]);
    for (int pass = 0; pass < 2; pass++)                   /* (the ones flying over those sitting) */
        for (int i = 0; i < nflies; i++) if ((flies[i].state == FLY || flies[i].state == LEAVE) == (pass == 1)) draw_fly(&flies[i]);
    if (light_k < 0.4f) {
        kfx_shade(512);
        float t = (float)k_now();
        for (int i = 0; i < 9; i++) {
            float *ff = fireflies[i], glow = powf(fmaxf(0.0f, sinf(t * 0.9f + ff[2])), 3);
            kfx_group();
            if (glow > 0.05f) {
                kfx_alpha((int)(110 * glow)); kfx_dot(ff[0], ff[1], 7, 0xdcff78);
                kfx_alpha(256); kfx_dot(ff[0], ff[1], 1.8f, mix(0x3c4628, 0xfaffbe, glow));
            }
        }
        kfx_shade(256); kfx_alpha(256);
    }
    kfx_frame();
}

static void step(float dt)
{
    set_light(false);
    life_step(dt);
    for (int i = 0; i < nflies; i++) if (!fly_step(&flies[i], dt)) { memmove(&flies[i], &flies[i + 1], sizeof(Fly) * (size_t)(nflies - i - 1)); nflies--; i--; }
    if (light_k < 0.4f) {
        for (int i = 0; i < 9; i++) {
            float *ff = fireflies[i];
            ff[3] += dt * 0.4f;
            ff[0] = fminf(W - 20, fmaxf(20, ff[0] + cosf(ff[3]) * dt * 14)); ff[1] = fminf(GROUND + 20, fmaxf(180, ff[1] + sinf(ff[3] * 1.3f) * dt * 9));
        }
    }
    draw_top();
    draw();
    if (k_now() - saved_at > kp_autosave() && k_sim <= 0) { save(); saved_at = k_now(); }
}

/* ---- Settings: how fast life goes, facts, a new garden */
static int speed_i(void) { const char *v = k_conf_get(&conf, "SPEED", "normal"); for (int i = 0; i < 3; i++) if (!strcmp(v, SPEED_KEYS[i])) return i; return 1; }
static void speed_label(char *b, int n) { snprintf(b, (size_t)n, "Life goes: %s", SPEED_LABELS[speed_i()]); }
static void speed_tap(void) { k_conf_set(&conf, "butterfly.conf", "SPEED", SPEED_KEYS[(speed_i() + 1) % 3]); }
static void facts_label(char *b, int n) { snprintf(b, (size_t)n, "Butterfly facts: %s", facts_on() ? "On" : "Off"); }
static void facts_tap(void) { k_conf_set(&conf, "butterfly.conf", "FACTS", facts_on() ? "0" : "1"); }
static void new_label(char *b, int n) { snprintf(b, (size_t)n, "Start a new garden\xE2\x80\xA6"); }
static void new_tap(void) { kp_save("garden.json", "", 0); load(); }
static void show_page(void) { kfx_show(0, 0, 0, 0); kfx_forget(); kp_present(); }

static void settings(void)
{
    static const koption opts[] = { { "speed", speed_label, speed_tap }, { "facts", facts_label, facts_tap }, { "new", new_label, new_tap } };
    save();
    k_settings(&screen, show_page, opts, 3, GREEN, GREEN_TEXT);
    k_paste(&screen, &bgpic, 0, 0); kfx_show(0, 0, 0, 0); kfx_forget(); shown_ok = false;
}

int butterfly_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_conf_read(&conf, "butterfly.conf");
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    if (kfx_open((e = getenv("BUTTERFLY_FB")) && *e ? e : "/dev/fb0") != 0) { printf("butterfly: couldn't open the screen\n"); return 1; }
    kfx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    screen = kfx_screen();
#ifndef KIT_STRIP_ROWS
    day_pic = k_new(W, H); night_pic = k_new(W, H);
    if (!day_pic.px || !night_pic.px) { printf("butterfly: no memory\n"); return 1; }
#endif
    bgpic = k_new(W, H);
    if (!bgpic.px) { printf("butterfly: no memory\n"); return 1; }
    garden_new(7);
    load();
    for (int i = 0; i < 9; i++) { fireflies[i][0] = (float)uni(40, W - 40); fireflies[i][1] = (float)uni(200, GROUND); fireflies[i][2] = (float)uni(0, 6); fireflies[i][3] = (float)uni(0, 6); }
    fact_i = k_randrange(&R, 0, NFACTS); fact_at = k_now();
    hold.shown = -1;
    saved_at = k_now(); visit_at = k_now() + 20;
    set_light(true);
    kfx_show(0, 0, 0, 0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    if (k_sim <= 0) save();
    return 0;
}
