/*
 * Aquarium in C: aquarium.py on the kit (kit/), for the builds without Python (the Mac's native build, a
 * microcontroller's firmware). The fish, plants, crab, bubbles and food are drawn by the same fx/aquafx.c;
 * this file handles behaviour, the clock and the card. The native app uses
 * krng, so a seed gives a different set of starting positions from Python.
 * Environment as aquarium.py's: AQUA_FB (the screen), APP_SIM, APP_NOW, APP_SEED, APP_DATA.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"

/* fx/aquafx.c */
void aq_layout(float (*p)[3], int n);
int aq_assets(const uint8_t *bytes, int n);
void aq_tank(uint32_t *dst, int night);
void aq_swim(int kind, float x, float y, float size, float dir, float phase, float puff, int hz, float vy);
void aq_panels(int width, int height);
int aq_open(const char *fbdev);
void aq_rotate(int on);
uint32_t *aq_background(void);
void aq_show(int x, int y, int w, int h);
void aq_clear(void);
void aq_light(int l);
void aq_item(int type, int kind, float x, float y, float s, float d, float p, float e, uint32_t rgb, int hz);
void aq_frame(float t);
void aq_forget(void);

#define W KIT_W
#define H KIT_H
#define SURFACE 34                                    /* the water's top */
#define SAND 418                                      /* the sand's top (about: it's wavy) */
#define FPS 20
static const int CARD[4] = { 446, 10, 790, 104 };     /* the card: top right */
static const int CLOCK_BOX[4] = { 10, 6, 300, 78 };
static const int HOLD_BAR[4] = { 18, 70, 178, 73 };
#define INFO_SECS 12
#define CARD_EVERY 30
static const double FEED_EVERY[2] = { 150, 330 }, PUFF_EVERY[2] = { 60, 180 };
#define GOLD 0xffc850u
#define GOLD_TEXT 0x1e1408u
#define FISH_SCALE 1.86f

/* the fish: name, size px, speed px/s, depth band, how many, the fact */
typedef struct { const char *name; float size, speed, lo, hi; int n; const char *fact; } Kind;
static const Kind KINDS[7] = {
    { "Clownfish", 19, 34, 150, 380, 2, "Clownfish live among the stinging arms of sea anemones, which don't sting them: they're coated in slime." },
    { "Neon tetra", 9, 46, 120, 330, 9, "Neon tetras swim in a school, all together. Their blue stripe glows so they can find each other in dark rivers." },
    { "Angelfish", 22, 24, 90, 300, 1, "Angelfish are tall and thin, so they can slip between the reeds of the Amazon river where they come from." },
    { "Goldfish", 20, 28, 90, 380, 2, "Goldfish can live for more than 20 years, and they can learn to know the person who feeds them." },
    { "Betta", 17, 22, 70, 220, 1, "A betta can breathe air from the surface, as well as with its gills. Its long fins are for showing off." },
    { "Pufferfish", 18, 18, 260, 395, 1, "When a pufferfish is scared it gulps water and blows up like a spiky ball, too big to swallow." },
    { "Blue tang", 21, 38, 110, 330, 1, "Blue tangs live on coral reefs. They have a sharp spine by the tail, like a little scalpel." },
};
static const char *CRAB_NAME = "Crab", *CRAB_FACT = "Crabs walk sideways, and they have ten legs: eight for walking and two big claws for food (and for waving).";
static const uint32_t FOODS[4] = { 0xd68c46, 0xb45a3c, 0xe2be64, 0x78963c };

static krng R;
static double uni(double a, double b) { return k_uniform(&R, a, b); }
static float sand_y(float x) { return SAND + 6 * sinf(x / 70.0f) + 3 * sinf(x / 23.0f + 1); }

static kimg screen;
/* ---- the things that move */
typedef struct {
    int kind; float x, y, vx, vy, dir, heading, phase, size, speed, tx, ty, rest, z, puff, offx, offy, full;
    float travel;
    int leader;                                                      /* (a school's leader: an index, or -1) */
} Fish;
#define MAXFISH 32
static Fish fish[MAXFISH]; static int nfish, order[MAXFISH];           /* (order: back to front) */
typedef struct { int kind; float x, h, ph; uint32_t col; bool front; } Plant;
static Plant plants[9]; static int nplants;
static struct { float x, vx, tx, phase, rest, claw; } crab = { 520, 0, 520, 0, 3, 0 };
typedef struct { float x, y, r, w; } Bubble;
#define MAXBUB 160
static Bubble bubbles[MAXBUB]; static int nbub; static float bubble_at;
typedef struct { float x, y, fl, w, age; uint32_t rgb; } Food;
#define MAXFOOD 49
static Food food[MAXFOOD]; static int nfood;

static kconf conf, device;
static bool night_, info_on; static char info_head[48], info_body[200]; static double info_at = -1e9;
static int hold_shown = -1, shown_min = -1;
static double scene_start, feed_at, card_at, puff_at; static int card_i;
static kpresses presses;
static volatile int quit_;
void aquarium_stop(void) { quit_ = 1; }

static bool facts_on(void) { return strcmp(k_conf_get(&conf, "FACTS", "1"), "0") != 0; }
static bool light_on(void) { return !strcmp(k_conf_get(&conf, "LIGHT", "auto"), "on"); }
static bool is_night(void)
{
    if (light_on()) return false;
    ktm t; k_local(k_wall(), &t);
    return t.hour >= 21 || t.hour < 7;
}

static void new_fish(Fish *f, int kind)
{
    const Kind *k = &KINDS[kind];
    memset(f, 0, sizeof *f);
    f->kind = kind; f->size = k->size * FISH_SCALE * (float)uni(0.9, 1.1); f->speed = k->speed * (float)uni(0.85, 1.15);
    f->x = (float)uni(95, W - 95); f->y = (float)uni(fmaxf(k->lo, 123), k->hi);
    f->vx = (k_random(&R) < 0.5 ? -1 : 1) * f->speed * 0.5f;
    f->heading = f->dir = f->vx > 0 ? 1.0f : -1.0f;
    f->phase = (float)uni(0, 6.28);
    f->tx = f->x; f->ty = f->y;
    f->z = (float)uni(0, 1);                                         /* (0 near the glass .. 1 at the back) */
    f->leader = -1;
}

static int by_depth(const void *a, const void *b)                   /* (back to front; as it was on a tie) */
{
    const int i = *(const int *)a, j = *(const int *)b;
    return fish[i].z > fish[j].z ? -1 : fish[i].z < fish[j].z ? 1 : i - j;
}

/* ---- the clock and the card, over the tank's picture */
static uint32_t *under_clock, *under_card;                            /* (the heap: on the board, SDRAM) */
static void keep(uint32_t *buf, const int *b, bool put)              /* (the tank under a box: kept, or put back) */
{
    const int w = b[2] - b[0];
    for (int y = b[1]; y < b[3]; y++) {
        uint32_t *s = screen.px + (size_t)y * screen.stride + b[0], *k = buf + (size_t)(y - b[1]) * w;
        if (put) memcpy(s, k, (size_t)w * 4); else memcpy(k, s, (size_t)w * 4);
    }
}

static void draw_top(void)
{
    ktm lt; k_local(k_wall(), &lt);
    keep(under_clock, CLOCK_BOX, true);
    kimg c = k_sub(&screen, CLOCK_BOX[0], CLOCK_BOX[1], CLOCK_BOX[2] - CLOCK_BOX[0], CLOCK_BOX[3] - CLOCK_BOX[1]);
    char s[16]; snprintf(s, sizeof s, "%d:%02d", lt.hour % 12 ? lt.hour % 12 : 12, lt.min);
    const kfont *digits = k_font(46, true);
    int units = 19 + (int)k_textlength(digits, s), height = 0;
    k_rrect_blend(&c, 0, 3, units + 43, 60, 12, 0x02172a, 153);
    k_text(&c, 10, 3, s, digits, night_ ? 0xc8d6f0 : 0xf1fcff, "la");
    k_text(&c, units, 29, lt.hour >= 12 ? "PM" : "AM", k_font(17, true), 0xb6edfc, "la");
    aq_show(CLOCK_BOX[0], CLOCK_BOX[1], c.w, c.h);
    keep(under_card, CARD, true);
    kimg d = k_sub(&screen, CARD[0], CARD[1], CARD[2] - CARD[0], CARD[3] - CARD[1]);
    if (info_on && k_now() - info_at < INFO_SECS) {
        char lines[4][96]; const kfont *f = k_font(13, false);
        int n = info_body[0] ? k_wrap(info_body, f, d.w - 24, lines, 4) : 0;
        height = 29 + 17 * n;
        k_rrect_blend(&d, 0, 0, d.w - 1, height - 1, 10, 0x031729, 216);
        char head[48]; int i = 0;
        for (; info_head[i] && i < 47; i++) head[i] = (char)(info_head[i] >= 'a' && info_head[i] <= 'z' ? info_head[i] - 32 : info_head[i]);
        head[i] = 0;
        k_text(&d, 12, 6, head, k_font(13, true), GOLD, "la");
        for (int j = 0; j < n; j++) k_text(&d, 12, 25 + j * 17, lines[j], f, 0xf0f6fa, "la");
    }
    aq_panels(units + 44, height > d.h ? d.h : height);
    aq_show(CARD[0], CARD[1], d.w, d.h);
}

static void draw_tank(void)
{
    night_ = is_night();
    aq_tank(screen.px, night_);
    keep(under_clock, CLOCK_BOX, false); keep(under_card, CARD, false);
    aq_light(night_ ? 110 : 256);
    aq_show(0, 0, 0, 0);
    aq_forget();
    shown_min = -1; hold_shown = -1; draw_top();
}

/* the hold bar (press and hold for Settings), k of it filled, over the clock */
static void draw_hold(float k)
{
    static uint32_t under[160 * 3]; static bool kept;
    const int x0 = HOLD_BAR[0], y0 = HOLD_BAR[1], w = HOLD_BAR[2] - HOLD_BAR[0], h = HOLD_BAR[3] - HOLD_BAR[1];
    int fill = k > 0 ? (int)lroundf(w * k) : -1;
    if (fill == hold_shown) return;
    if (hold_shown < 0 && !kept) {
        for (int y = 0; y < h; y++) memcpy(under + y * w, screen.px + (size_t)(y0 + y) * screen.stride + x0, (size_t)w * 4);
        kept = true;
    }
    hold_shown = fill;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        uint32_t p = under[y * w + x];
        if (fill >= 0) p = x < fill ? 0xf4eedeu : k_rgb(k_r(p) * 140 >> 8, k_g(p) * 140 >> 8, k_b(p) * 140 >> 8);
        screen.px[(size_t)(y0 + y) * screen.stride + x0 + x] = p;
    }
    if (fill < 0) kept = false;
    aq_show(x0, y0, w, h);
}

/* ---- the fish */
static void pick_target(Fish *f)
{
    float lo = KINDS[f->kind].lo, hi = KINDS[f->kind].hi;
    if (night_) { lo = fmaxf(lo, SAND - 120); hi = SAND - 30; }
    f->travel = 0;
    float pad = f->kind == 1 ? 156 : 85;
    f->tx = (float)uni(pad, W - pad); f->ty = (float)uni(fmaxf(lo, 117), hi);
    if (k_random(&R) < 0.25) f->rest = (float)uni(1, 4) * (night_ ? 2 : 1);
}

static void step_fish(Fish *f, float dt)
{
    float sp = f->speed * (night_ ? 0.35f : 1.0f), tx, ty;
    int target = -1;                                                 /* food: the nearest bit, not too far, if not full */
    if (nfood && f->full <= 0) {
        float best = 1e30f; int bi = -1;
        for (int i = 0; i < nfood; i++) { float d = (food[i].x - f->x) * (food[i].x - f->x) + (food[i].y - f->y) * (food[i].y - f->y); if (d < best) { best = d; bi = i; } }
        if (sqrtf(best) < 420) target = bi;
    }
    if (target >= 0) {
        tx = food[target].x; ty = food[target].y; sp *= 1.8f; f->rest = 0;
        float mouth = f->x + f->size * 0.9f * (f->dir > 0 ? 1 : -1);
        if (fabsf(mouth - tx) < f->size * 0.6f && fabsf(f->y - ty) < f->size * 0.5f) {
            memmove(&food[target], &food[target + 1], sizeof(Food) * (size_t)(nfood - target - 1)); nfood--;
            f->full = (float)uni(2, 6);
        }
    } else if (f->leader >= 0) {
        const Fish *L = &fish[f->leader];
        tx = L->x + f->offx + L->vx * .36f + 6 * sinf(f->phase * .26f);
        ty = L->y + f->offy + L->vy * .24f + 3 * sinf(f->phase * .31f);
        sp *= 1.25f;
    } else if (f->rest > 0) {
        f->rest -= dt; f->vx *= 0.95f; f->vy *= 0.95f; tx = f->x; ty = f->y;
    } else {
        tx = f->tx; ty = f->ty;
        f->travel += dt;
        if (hypotf(tx - f->x, ty - f->y) < 20 || f->travel > (night_ ? 22 : 12)) pick_target(f);
    }
    f->full -= dt;
    float dx = tx - f->x, dy = ty - f->y, dist = hypotf(dx, dy);
    if (dist > 1 && !(f->rest > 0 && f->leader < 0 && target < 0)) {
        float want = fminf(sp, dist * 1.5f), wx = dx / dist * want, wy = dy / dist * want * 0.7f;
        float k = fminf(1.0f, dt * (target >= 0 ? 3.0f : 1.6f));
        f->vx += (wx - f->vx) * k; f->vy += (wy - f->vy) * k;
    }
    /* Soft separation in the projected space of the tank. Give neighbours
       at similar depths room to pass. Different depths can still cross. */
    for (int i = 0; i < nfish; i++) {
        const Fish *g = &fish[order[i]];
        float ax = f->x - g->x, ay = f->y - g->y;
        if (g == f || fabsf(ax) > 152 || fabsf(ay) > 119) continue;
        bool school = f->kind == 1 && g->kind == 1;
        float space = (f->size + g->size) * (school ? 1.16f : 1.61f);
        float height = school ? .42f : (f->kind == 2 || g->kind == 2) ? .92f : .70f;
        float d = hypotf(ax, ay / height) / space;
        if (d >= 1 || d < .0001f) continue;
        float force = (1 - d) * (1 - .65f * fabsf(f->z - g->z)) * (school ? 8 : 3.4f) / d;
        if (target >= 0) force *= .28f;
        if (f->kind != 1 && g->kind == 1) force *= .22f;
        f->vx += ax * force * dt;
        f->vy += ay * force * dt;
    }
    /* Leave room for the clock and intermittent fact card. Keep a
       clear channel to the surface where the food falls. */
    float edge = fminf(1, fmaxf(0, fmaxf(294 - f->x, f->x - 389) / 69));
    float ceiling = 54 + edge * (54 + f->size * (f->kind == 2 ? 1.14f : .7f));
    if (target < 0) ceiling = fmaxf(ceiling, 98);
    if (f->y < ceiling) f->vy += (ceiling - f->y) * dt * 3.5f;
    f->x += f->vx * dt; f->y += f->vy * dt;
    float pad = f->kind == 1 ? 26 : 61;
    f->x = fmaxf(pad, fminf(W - pad, f->x));
    f->y = fmaxf(SURFACE + 20, fminf(SAND - 16 - f->size * (f->kind == 2 ? 1.22f : .53f), f->y));
    if (fabsf(f->vx) > 3) f->heading = f->vx > 0 ? 1 : -1;
    float turn = dt * (f->kind == 1 ? 4.8f : 3.0f);
    f->dir += fminf(turn, fmaxf(-turn, f->heading - f->dir));
    f->phase += dt * (2.6f + fabsf(f->vx) * .15f + fabsf(f->vy) * .09f);
    f->puff = fmaxf(0.0f, f->puff - dt * 0.2f);                      /* (a puffed-up pufferfish goes down again over 5 s) */
}

static void step_crab(float dt)
{
    if (crab.rest > 0) {
        crab.rest -= dt;
        crab.claw = crab.rest < 1.5f ? 0.5f + 0.5f * sinf((float)k_now() * 3) : 0.0f;
        if (crab.rest <= 0) crab.tx = (float)uni(160, W - 160);
        return;
    }
    float d = crab.tx - crab.x;
    if (fabsf(d) < 3) { crab.rest = (float)uni(3, 9); return; }
    crab.x += (d > 0 ? 1 : -1) * (night_ ? 9 : 22) * dt; crab.phase += dt * 9;
}

static void step_bubbles(float dt)
{
    bubble_at += dt;
    while (bubble_at > 0.16f) {
        bubble_at -= 0.16f;
        if (nbub < MAXBUB) bubbles[nbub++] = (Bubble){ 111 + (float)uni(-4, 4), sand_y(110) - 8, (float)uni(1.8, 4.5), (float)uni(0, 6) };
    }
    int keep_n = 0;
    for (int i = 0; i < nbub; i++) {
        Bubble *b = &bubbles[i];
        b->y -= dt * (50 + b->r * 8); b->w += dt * 5; b->x += sinf(b->w) * dt * 12;
        if (b->y > SURFACE + 2) bubbles[keep_n++] = *b;
    }
    nbub = keep_n;
}

static void step_food(float dt)
{
    const float now = (float)k_now();
    int keep_n = 0;
    for (int i = 0; i < nfood; i++) {
        Food *p = &food[i];
        if (p->fl > 0) { p->fl -= dt; p->x += sinf(now * 2 + p->w) * dt * 3; }
        else if (p->y < sand_y(p->x) - 3) { p->y += dt * 16; p->x += sinf(now * 1.7f + p->w) * dt * 8; }
        else p->age += dt;
        if (p->age < 25) food[keep_n++] = *p;
    }
    nfood = keep_n;
}

/* ---- what happens by itself: feeding time, a fish's card, the pufferfish puffing up */
static void card(const char *head, const char *body)
{
    snprintf(info_head, sizeof info_head, "%s", head); snprintf(info_body, sizeof info_body, "%s", body);
    info_on = true; info_at = k_now();
}

static void happenings(void)
{
    double now = k_now();
    if (now >= feed_at) {
        feed_at = now + uni(FEED_EVERY[0], FEED_EVERY[1]);
        float x = (float)uni(317, CARD[0] - 67);                     /* (clear of the card: food floats at the top) */
        for (int i = 0; i < 9; i++) {                                /* (a pinch of food, sprinkled on the water) */
            Food p = { x + (float)uni(-48, 48), SURFACE + (float)uni(0, 5), (float)uni(0.6, 2.0), (float)uni(0, 6), 0, FOODS[k_randrange(&R, 0, 4)] };
            if (nfood == MAXFOOD) { memmove(food, food + 1, sizeof(Food) * (MAXFOOD - 1)); nfood--; }
            food[nfood++] = p;
        }
        if (nfood > 40) { memmove(food, food + nfood - 40, sizeof(Food) * 40); nfood = 40; }
        card("Feeding time", facts_on() ? "A pinch of food on the water: watch the fish race for it." : "");
        card_at = now + CARD_EVERY; draw_top();
    } else if (now >= card_at) {
        card_at = now + CARD_EVERY;
        int k = card_i++ % 8;                                        /* (the seven kinds, then the crab) */
        if (k == 7) card(CRAB_NAME, facts_on() ? CRAB_FACT : "Look for it in the tank.");
        else card(KINDS[k].name, facts_on() ? KINDS[k].fact : "Look for it in the tank.");
        draw_top();
    }
    if (now >= puff_at) {
        puff_at = now + uni(PUFF_EVERY[0], PUFF_EVERY[1]);
        for (int i = 0; i < nfish; i++) if (fish[i].kind == 5) fish[i].puff = 1.0f;
    }
}

/* ---- Settings: the light, fish facts */
static void light_label(char *b, int n) { snprintf(b, (size_t)n, "Light: %s", light_on() ? "Always on" : "By the time of day"); }
static void light_tap(void) { k_conf_set(&conf, "aquarium.conf", "LIGHT", light_on() ? "auto" : "on"); }
static void facts_label(char *b, int n) { snprintf(b, (size_t)n, "Fish facts: %s", facts_on() ? "On" : "Off"); }
static void facts_tap(void) { k_conf_set(&conf, "aquarium.conf", "FACTS", facts_on() ? "0" : "1"); }
static void show_page(void) { aq_show(0, 0, 0, 0); aq_forget(); kp_present(); }

static void settings(void)
{
    static const koption opts[] = { { "light", light_label, light_tap }, { "facts", facts_label, facts_tap } };
    k_settings(&screen, show_page, opts, 2, GOLD, GOLD_TEXT);
    draw_tank();
}

/* ---- running */
static void draw_frame(void)
{
    aq_clear();
    for (int i = 0; i < nplants; i++) { Plant *p = &plants[i]; if (!p->front) aq_item(1, p->kind, p->x, sand_y(p->x) + 4, p->h, 0, p->ph, 0, p->col, 40); }
    aq_item(2, 0, crab.x, sand_y(crab.x) + 8, 16, 0, crab.phase, crab.claw, 0, 0);
    for (int i = 0; i < nfish; i++) { Fish *f = &fish[order[i]]; aq_swim(f->kind, f->x, f->y, f->size * (1.0f - 0.18f * f->z), f->dir, f->phase, f->puff, (int)(f->z * 200), f->vy); }
    for (int i = 0; i < nfood; i++) aq_item(4, 0, food[i].x, food[i].y, 2.2f, 0, 0, 0, food[i].rgb, 0);
    for (int i = 0; i < nbub; i++) aq_item(3, 0, bubbles[i].x, bubbles[i].y, bubbles[i].r, 0, 0, 0, 0, 0);
    for (int i = 0; i < nplants; i++) { Plant *p = &plants[i]; if (p->front) aq_item(1, p->kind, p->x, sand_y(p->x) + 6, p->h, 0, p->ph, 0, p->col, 0); }
    aq_frame((float)(k_now() - scene_start));
}

int aquarium_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_conf_read(&conf, "aquarium.conf");
    k_conf_read(&device, "../device.conf");
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    if (aq_open((e = getenv("AQUA_FB")) && *e ? e : "/dev/fb0") != 0) { printf("aquarium: couldn't open the screen\n"); return 1; }
    aq_rotate(kp_rotated());                                    /* (the screen upside down: Device settings > Display) */
    if (aq_assets(NULL, 0)) { printf("aquarium: could not load textures\n"); return 1; }
    screen = k_view(aq_background(), W, H, W);
    under_clock = malloc(sizeof(uint32_t) * (size_t)(CLOCK_BOX[2] - CLOCK_BOX[0]) * (size_t)(CLOCK_BOX[3] - CLOCK_BOX[1]));
    under_card = malloc(sizeof(uint32_t) * (size_t)(CARD[2] - CARD[0]) * (size_t)(CARD[3] - CARD[1]));
    if (!under_clock || !under_card) { printf("aquarium: no memory\n"); return 1; }

    for (int k = 0; k < 7; k++) for (int i = 0; i < KINDS[k].n && nfish < MAXFISH; i++) new_fish(&fish[nfish++], k);
    float positions[MAXFISH][3]; int leaders[MAXFISH], groups = 0;
    for (int i = 0; i < nfish; i++) {
        if (i && fish[i].kind == 1 && fish[i-1].kind == 1) continue;
        positions[groups][0] = fish[i].x;
        positions[groups][1] = fish[i].y;
        positions[groups][2] = fish[i].kind;
        leaders[groups++] = i;
    }
    aq_layout(positions, groups);
    for (int i = 0; i < groups; i++) {
        Fish *f = fish + leaders[i];
        f->tx = f->x = positions[i][0];
        f->ty = f->y = positions[i][1];
    }
    int first_tetra = -1;
    for (int i = 0; i < nfish; i++) {
        if (fish[i].kind != 1) continue;
        if (first_tetra < 0) { first_tetra = i; continue; }
        Fish *f = &fish[i], *L = &fish[first_tetra];
        f->leader = first_tetra; int j = i - first_tetra;
        float angle = j * 2.4f, spread = sqrtf(j);
        f->offx = 32 * spread * cosf(angle) + (float)uni(-5, 5);
        f->offy = 15 * spread * sinf(angle) + (float)uni(-3, 3);
        f->x = L->x + f->offx; f->y = L->y + f->offy; f->z = L->z; f->heading = f->dir = L->dir; f->vx = L->vx;
    }
    for (int i = 0; i < nfish; i++) order[i] = i;
    qsort(order, (size_t)nfish, sizeof order[0], by_depth);
    static const uint32_t GREENS[3] = { 0x427523, 0x507e26, 0x267b50 };
    for (int i = 0; i < 7; i++) {
        static const float roots[] = { 27, 146, 87, 567, 671, 626, 768 };
        float x = roots[i] + (float)uni(-8, 8);
        float h = i % 2 == 0 ? (float)uni(86, 159) : (float)uni(25, 39);
        float ph = (float)uni(0, 6);
        plants[nplants++] = (Plant){ i % 2 == 0 ? 0 : 1, x, h, ph, GREENS[k_randrange(&R, 0, 3)], false };
    }
    for (int i = 0; i < 2; i++) {
        float x = (i ? 660 : 141) + (float)uni(-20, 20), h = (float)uni(34, 52), ph = (float)uni(0, 6);
        plants[nplants++] = (Plant){ 1, x, h, ph, 0x548229, true };
    }
    scene_start = k_now();
    feed_at = k_now() + uni(15, 40);
    card_at = k_now() + 4; card_i = k_randrange(&R, 0, 8);
    puff_at = k_now() + uni(PUFF_EVERY[0], PUFF_EVERY[1]);
    draw_tank();

    const float frame = 1.0f / FPS;
    double light_at = -1e9;
    while (!quit_) {
        double t0 = k_now();
        if (k_sim > 0 && t0 >= k_sim) break;
        kpress ev[4]; int nev = k_presses(&presses, ev, 4);
        bool hold = false;
        for (int i = 0; i < nev; i++) if (ev[i].kind == K_HOLD) hold = true;
        if (hold) { draw_hold(0); settings(); continue; }
        draw_hold(k_hold_frac(&presses));
        for (int i = 0; i < nfish; i++) step_fish(&fish[order[i]], frame);
        step_crab(frame); step_bubbles(frame); step_food(frame);
        happenings();
        ktm lt; k_local(k_wall(), &lt);
        if (is_night() != night_) draw_tank();
        if (lt.hour * 60 + lt.min != shown_min) { shown_min = lt.hour * 60 + lt.min; draw_top(); }
        if (info_on && k_now() - info_at >= INFO_SECS) { info_on = false; draw_top(); }
        draw_frame();
        kp_present();
        if (k_sim <= 0 && k_now() - light_at >= 60) {              /* (the backlight: the device's day and night brightness) */
            light_at = k_now();
            k_conf_read(&device, "../device.conf");
            bool dim = k_is_night(&device, k_wall());
            kp_backlight(atoi(k_conf_get(&device, dim ? "NIGHT_BRIGHTNESS" : "DAY_BRIGHTNESS", dim ? "30" : "100")));
        }
        if (k_sim > 0) k_advance(frame);
        else kp_sleep(frame - (k_now() - t0));
    }
    return 0;
}
