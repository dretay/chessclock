/* Butterfly garden. The native and Python timelines share the renderer,
   steering model and garden coordinates, and can read one another's saves.
   For desktop simulation use BUTTERFLY_FB, BUTTERFLY_X, APP_SIM, APP_NOW,
   APP_SEED, APP_DATA. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"
#include "kfx.h"
#include "../fx/butterflyfx.h"

#define W KIT_W
#define H KIT_H
#define PI_F 3.14159265f
#define FPS 30
#define GROUND 400
static const int CARD[4] = { 456, 13, 785, 126 };
static const int HEAD[4] = { 12, 7, 450, 101 };
static const int HOLD_BAR[4] = { 22, 94, 182, 97 };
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
typedef struct { const char *key, *name; } Kind;
enum { MONARCH, SWALLOWTAIL, PAINTED, WHITE, ADMIRAL, BLUE, NKINDS };
static const Kind KINDS[NKINDS] = {
    { "monarch", "Monarch" }, { "swallowtail", "Swallowtail" }, { "painted", "Painted lady" },
    { "white", "Cabbage white" }, { "admiral", "Red admiral" }, { "blue", "Common blue" }
};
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
static krng R;
static double uni(double a, double b) { return k_uniform(&R, a, b); }
#define NLEAVES BF_LEAVES

enum { G_NONE, G_FLOWER, G_LEAF, G_ROOST };
typedef struct {
    int kind; double age, life; bool wild;
    Motion m; int state; float timer, tx, ty; int goal, goal_leaf; float dry, seed; int eggs;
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
        const int starters[] = { MONARCH, BLUE, SWALLOWTAIL, WHITE };
        for (int i = 0; i < 4; i++) new_fly(starters[i], true, false, 0, -1, NULL);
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

/* Reserve separate landing spots, preferring longer flights to unoccupied flowers. */
static void pick_flower(Fly *f)
{
    float best = -1;
    for (int i = 0; i < BF_FLOWERS; i++) {
        float x, y;
        bf_flower(i, &x, &y);
        float room = 132;
        for (int j = 0; j < nflies; j++) {
            const Fly *other = &flies[j];
            if (other != f && other->state != LEAVE)
                room = fminf(room, hypotf(other->tx - x, other->ty - y));
        }
        float dist = hypotf(f->m.x - x, f->m.y - y);
        float score = room + fminf(dist, 260) * .15f + (float)uni(0, 58);
        if (score > best) { best = score; f->tx = x; f->ty = y; }
    }
    f->goal = G_FLOWER;
}

static Fly *new_fly(int kind, bool wild, bool edge, double age, double life, const float *at)
{
    if (nflies >= MAXFLIES) return NULL;
    float x, y;
    if (at) { x = at[0]; y = at[1]; }
    else if (edge) { x = k_random(&R) < 0.5 ? -30 : W + 30; y = (float)uni(150, 300); }
    else {
        static const float start[][2] = {{358,175}, {156,337}, {584,182}, {701,311}};
        int i = nflies % 4;
        x = start[i][0] + (float)uni(-14,14);
        y = start[i][1] + (float)uni(-9,9) + (nflies/4)*32;
    }
    Fly *f = &flies[nflies++];
    memset(f, 0, sizeof *f);
    f->kind = kind; f->age = age; f->wild = wild; f->life = life >= 0 ? life : wild ? uni(900, 2400) : 1.0;
    f->m.x = x; f->m.y = y; f->m.heading = -PI_F / 2; f->seed = (float)uni(0, 100);
    f->state = FLY; f->tx = x; f->ty = y;
    f->m.phase = (float)uni(0, 6);
    if (!edge && !at && nflies <= 4) {
        f->goal = G_FLOWER;
        static const int targets[] = {0, 8, 2, 3};
        bf_flower(targets[nflies-1], &f->tx, &f->ty);
        f->m.phase = (float[]){1.14f, .5f, 2.33f, 1.85f}[nflies-1];
        f->m.heading = (float[]){-2.27f,-.75f,-2.15f,-1.02f}[nflies-1];
    } else pick_flower(f);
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
    if (bf_scene(bgpic.px, k)) k_fill(&bgpic, 0x123e39);
    k_paste(&screen, &bgpic, 0, 0); kfx_dirty(0, 0, W, H);
    shown_ok = false;
}

static int adults_here(void)
{
    int b = 0;
    for (int i = 0; i < nflies; i++) if (flies[i].state != LEAVE && flies[i].m.x > -20 && flies[i].m.x < W + 20) b++;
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
    kimg img = k_sub(&screen, HEAD[0], HEAD[1], HEAD[2] - HEAD[0], HEAD[3] - HEAD[1]);
    kimg pic = k_sub(&bgpic, HEAD[0], HEAD[1], img.w, img.h);
    k_paste(&img, &pic, 0, 0);
    char s[200]; snprintf(s, sizeof s, "%d:%02d", lt.hour % 12 ? lt.hour % 12 : 12, lt.min);
    const kfont *clock = k_font(55, true);
    int edge = k_textlength(clock, s) + 15;
    k_text(&img, 6, -8, s, clock, 0xfffdf4, "la");
    k_text(&img, edge, 23, lt.hour >= 12 ? "PM" : "AM", k_font(21, true), 0xfffdf4, "la");
    int e = neggs, c = ncats, p = nchrys, b = adults_here(), day = (int)floor((k_wall() - created) / 86400) + 1;
    snprintf(s, sizeof s, "DAY %d", day);
    k_text(&img, edge+59, 28, s, k_font(14, true), 0xffdf94, "la");
    snprintf(s, sizeof s, "%d egg%s  ·  %d caterpillar%s  ·  %d chrysalis%s  ·  %d butterfl%s",
             e, e == 1 ? "" : "s", c, c == 1 ? "" : "s", p, p == 1 ? "" : "es", b, b == 1 ? "y" : "ies");
    int pt=14;
    while (pt>11 && k_textlength(k_font(pt,true),s)>img.w-14) pt--;
    k_text(&img, 10, 59, s, k_font(pt,true), 0x142d20, "la");
    k_text(&img, 10, 58, s, k_font(pt,true), 0xfaf8ed, "la");
    hold.kept = false; hold.shown = -1;                    /* (the bar's drawn again over the new picture) */
    kfx_dirty(HEAD[0], HEAD[1], img.w, img.h);
    kimg d = k_sub(&screen, CARD[0], CARD[1], CARD[2] - CARD[0], CARD[3] - CARD[1]); pic = k_sub(&bgpic, CARD[0], CARD[1], d.w, d.h);
    k_paste(&d, &pic, 0, 0);
    const char *head = NULL, *body = NULL;
    if (event_on) { head = event_head; body = event_body; }
    else if (facts_on()) { head = "BUTTERFLY FACT"; body = FACTS[fact_i % NFACTS]; }
    if (head) {
        char lines[4][96]; const kfont *f = k_font(13, false);
        int n = k_wrap(body, f, d.w - 34, lines, 4);
        k_rrect_blend(&d, 0, 0, d.w - 1, 38 + 18 * n, 15, 0x061e1b, 187);
        char up[48]; int i = 0;
        for (; head[i] && i < 47; i++) up[i] = (char)(head[i] >= 'a' && head[i] <= 'z' ? head[i] - 32 : head[i]);
        up[i] = 0;
        k_text(&d, 16, 10, up, k_font(12, true), 0xffda87, "la");
        for (int j = 0; j < n; j++) k_text(&d, 16, 29 + j * 18, lines[j], f, 0xf0f8f0, "la");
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
            float at[2]; bf_leaf(p->leaf, 0.5f, -14, &at[0], &at[1]); at[1] += 10;
            Fly *f = new_fly(p->kind, false, false, 0, -1, at);
            if (f) { f->state = DRY; f->dry = 0; f->m.heading = PI_F / 2; }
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
                    int l = fr[k_randrange(&R, 0, n)]; float x, y; bf_leaf(l, 0.55f, 3, &x, &y);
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

    float light = light_k;
    if (f->state == DRY) {
        bf_motion(&f->m, f->state, f->seed, f->tx, f->ty, dt, 0, 0);
        f->dry += dt / DRY_SECS;
        if (f->dry >= 1) { f->state = FLY; pick_flower(f); }
        return true;
    }
    if (f->state == SIP || f->state == LAY || f->state == ROOST) {
        bf_motion(&f->m, f->state, f->seed, f->tx, f->ty, dt, 0, 0);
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
        f->goal = G_ROOST;
    }
    float dx = f->tx - f->m.x, dy = f->ty - f->m.y, dist = hypotf(dx, dy);
    if (dist < 4 && f->state == FLY) {
        int g = f->goal ? f->goal : G_FLOWER;
        f->m.x = f->tx; f->m.y = f->ty; f->m.vx = f->m.vy = 0;
        if (g == G_LEAF) { f->state = LAY; f->timer = (float)uni(5, 9); }
        else if (g == G_ROOST) { f->state = ROOST; f->timer = 1e9f; }
        else { f->state = SIP; f->timer = (float)uni(5, 15); }

        return true;
    }
    if (f->state == LEAVE && (f->m.x < -50 || f->m.x > W + 50)) return false;
    float px=0,py=0;
    for(int j=0;j<nflies;j++){
        Fly *g=&flies[j];
        if(g==f)continue;
        float x=f->m.x-g->m.x, y=f->m.y-g->m.y, d=hypotf(x,y);
        if(d<102 && d>0){
            float a=(102-d)*.89f/d;
            px+=x*a; py+=y*a;
        }
    }
    bf_motion(&f->m, f->state, f->seed, f->tx, f->ty, dt, px, py);
    return true;
}

static void draw(void)
{
    float time=(float)k_now();
    kfx_clear();
    bf_air(time);
    for (int i = 0; i < neggs; i++) bf_egg(eggs[i].leaf, eggs[i].prog);
    for (int i = 0; i < ncats; i++) bf_larva(cats[i].leaf,cats[i].kind,cats[i].grow,cats[i].pos,time);
    for (int i = 0; i < nchrys; i++) bf_pupa(chrys[i].leaf,chrys[i].kind,chrys[i].prog,time);
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < nflies; i++) {
            Fly *f = &flies[i];
            if ((f->state == FLY || f->state == LEAVE) != (pass == 1)) continue;
            bf_adult(f->kind,f->state,f->m.x,f->m.y,f->m.heading,f->m.phase,f->m.bank,f->m.land,f->dry,f->seed);
        }
    }
    if (light_k < .4f) for (int i=0; i<9; i++) {
        float *ff=fireflies[i];
        float glow=fmaxf(0,sinf(time*(.82f+.04f*i)+ff[2]));
        bf_glow(ff[0],ff[1],glow*sqrtf(glow)*(1-light_k/.4f));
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
    bgpic = k_new(W, H);
    if (!bgpic.px || bf_assets(NULL,0)) { printf("butterfly: cannot load garden\n"); return 1; }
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
