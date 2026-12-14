/*
 * Pinball Workshop in C: pinball.py on the kit (kit/), the app on the frame (and a microcontroller's). The ball, the
 * flippers and what's drawn each frame are fx/pinballfx.c (on the marble run's fx/marblefx.c); this is the tables
 * (made, tested, built piece by piece), their pictures, and the panel. Its functions are pinball.py's, under the same
 * names, in the same order.
 *
 * Not the same as pinball.py: its own random numbers (krng), so other tables; the kit's shapes for Pillow's.
 * Environment as pinball.py's: PINBALL_FB (the screen), APP_SIM, APP_NOW, APP_SEED, APP_THEME, APP_DATA.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "kit.h"
#include "kit_port.h"
#include "kfx.h"

/* fx/pinballfx.c (and the marble run's fx/marblefx.c under it) */
void mfx_seg(float x0, float y0, float x1, float y1, float th, float e);
float mfx_get(int i, int what);
void pfx_table(void);
void pfx_flipper(int side, float x, float y);
void pfx_rollover(float x, float y, int spinner);
void pfx_pin(float x, float y, float radius, float bounce, int points);
void pfx_ramp(float x0, float y0, float cx, float cy, float x1, float y1, float height);
int pfx_rides(void);
void pfx_ball(float speed, int saves);
void pfx_aim(float x, float y);
void pfx_sling(float x, float y, float xx, float yy);
int pfx_flips(void);
int pfx_shot_made(void);
int pfx_test_ball(float speed, int saves, int fps, int seconds);
void pfx_theme(int value);
void pfx_bank(float x, float y);
int pfx_goal(void);
void pfx_color(int slot, int rgb);
void pfx_effect(int style);
int pfx_capture(float speed, int saves);
void pfx_replay(int frame);
int pfx_letters(void);
int pfx_jackpot(void);
void pfx_step(float dt);
void pfx_draw(int ready);

#define W KIT_W
#define H KIT_H
#define NONE 0xffffffffu                                  /* (no fill, no outline) */

#define INK 0x151823
#define PANEL 0x242334
#define WHITE 0xfff5df
#define MUTED 0xc7ccc9
#define GOLD 0xffcf75
#define TEAL 0x84d6ca

enum { LOCK, BANK, SHOWER, SPELL };                       /* (GOALS: fx/pinballfx.c's, in this order) */
enum { STREAKS, CONFETTI, BUBBLES, EMBERS, SNOW };        /* (EFFECTS) */
enum { FLIP_BODY, FLIP_TOP, FLIP_SHINE, FLIP_PIVOT, BUMP_FLASH, BUMP_CORE, HIT_RING, PAD_FLASH, SPIN_BODY, SPIN_BLADE,
       LIT_RING, AIM_ON, AIM_OFF, FX_HEAD, FX_TAIL, GATE, BANK_DOWN, NSLOTS };   /* (COLOR_SLOTS) */

/* the parts */
enum { RAMP, SPINNER, TARGETS, GUIDE, PAD, BUMPER, SLING };
static const char *const KIND_NAME[] = { "Raised ramp", "Spinner", "Targets", "Guide rail", "Bonus pad", "Bumper", "Slingshot" };
typedef struct { int kind, x, y, dir; } Part;

/* The back two shots, midfield banks, and lower bumper area each have their own layout choices. The shooter lane and
   the flipper end stay in place. */
static const Part REAR_SHOTS[3][3] = {
    { { RAMP, 146, 91, -1 }, { RAMP, 368, 94, 1 }, { SPINNER, 254, 126, 1 } },
    { { RAMP, 147, 98, 1 }, { RAMP, 357, 89, -1 }, { TARGETS, 253, 94, 1 } },
    { { RAMP, 157, 94, 1 }, { RAMP, 367, 101, 1 }, { SPINNER, 267, 116, 1 } },
};
static const Part MIDFIELD[3][6] = {
    { { TARGETS, 100, 188, 1 }, { SPINNER, 416, 172, 1 }, { GUIDE, 432, 244, 1 },
      { PAD, 174, 215, 1 }, { PAD, 268, 202, 1 }, { PAD, 359, 216, 1 } },
    { { GUIDE, 112, 222, -1 }, { TARGETS, 401, 191, -1 }, { SPINNER, 161, 165, 1 },
      { PAD, 212, 225, 1 }, { PAD, 282, 201, 1 }, { PAD, 347, 232, 1 } },
    { { TARGETS, 108, 185, 1 }, { SPINNER, 397, 169, -1 }, { GUIDE, 106, 251, -1 },
      { PAD, 169, 207, 1 }, { PAD, 258, 189, 1 }, { PAD, 342, 208, 1 } },
};
static const Part BUMPER_BANKS[3][3] = {
    { { BUMPER, 210, 266, 1 }, { BUMPER, 261, 262, 1 }, { BUMPER, 236, 304, 1 } },
    { { BUMPER, 282, 266, 1 }, { BUMPER, 332, 274, 1 }, { BUMPER, 305, 308, 1 } },
    { { BUMPER, 238, 255, 1 }, { BUMPER, 285, 275, 1 }, { BUMPER, 240, 304, 1 } },
};
static const Part LOWER_FIELD[3] = { { SLING, 178, 323, 1 }, { SLING, 391, 323, -1 }, { PAD, 284, 352, 1 } };

/* Rails are drawn and registered with the solver from the same centerlines. */
static const float RAILS[10][4] = {
    { 25, 72, 72, 23 }, { 72, 23, 443, 23 }, { 443, 23, 544, 89 },
    { 25, 72, 25, 331 }, { 25, 331, 217, 391 },
    { 544, 89, 544, 443 }, { 497, 137, 497, 328 }, { 497, 328, 351, 391 },
    { 67, 253, 72, 303 },
    { 459, 253, 454, 303 },
};
static const float PIVOTS[2][2] = { { 217, 395 }, { 351, 395 } };
#define BUMP_RADIUS 17
#define RAMP_RADIUS 4
#define FPS 30
/* Keep 30 display updates per second while advancing only 0.6 simulation seconds per second. */
#define PHYSICS_HZ 50
#define PLAYBACK_RATE ((float)FPS / PHYSICS_HZ)
#define BALLS_PER_TABLE 3
#define MAX_BALL_TIME 35
#define BUILD_INTERVAL 0.16f
#define MAXPARTS 16

static void raised_ramp(int x, int y, int direction, float *o)
{
    /* A rear shot banks outward around the back wall and spills into its own inlane. */
    bool left = x < 260;
    o[0] = (float)(x + (left ? 20 : -20) + 8 * direction); o[1] = (float)(y + 45);
    o[2] = left ? 34 : 487; o[3] = (float)(y - 118); o[4] = left ? 48 : 480; o[5] = 293; o[6] = 25;
}

static int floordiv(int a, int b) { int q = a / b; return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q; }
static void target_centers(int x, int y, int direction, int c[3][2])
{
    static const int OFF[3] = { -18, 0, 18 };
    for (int i = 0; i < 3; i++) { c[i][0] = x + OFF[i] * direction; c[i][1] = y + floordiv(OFF[i], 3); }
}

/* ---- Pillow's ImageDraw, on the kit */
static void line(kimg *d, float x0, float y0, float x1, float y1, float width, uint32_t c) { float p[4] = { x0, y0, x1, y1 }; k_line(d, p, 2, width, c); }
static void lines(kimg *d, const float *p, int n, float width, uint32_t c, bool curve)   /* (curve: joint="curve") */
{
    k_line(d, p, n, width, c);
    if (curve && width > 2)
        for (int i = 1; i + 1 < n; i++) k_ellipse(d, p[2 * i] - (width - 1) / 2, p[2 * i + 1] - (width - 1) / 2, p[2 * i] + (width - 1) / 2, p[2 * i + 1] + (width - 1) / 2, c);
}
static void disk(kimg *d, float x, float y, float r, uint32_t c) { k_ellipse(d, x - r, y - r, x + r, y + r, c); }
static void ellipse(kimg *d, float x0, float y0, float x1, float y1, uint32_t fill, uint32_t outline, int width)
{
    if (fill != NONE) k_ellipse(d, x0, y0, x1, y1, fill);
    if (outline != NONE) k_ellipse_outline(d, x0, y0, x1, y1, outline, width);
}
static void rrect(kimg *d, float x0, float y0, float x1, float y1, float r, uint32_t fill, uint32_t outline, int width)
{
    if (fill != NONE) k_rrect(d, x0, y0, x1, y1, r, fill);
    if (outline != NONE) k_rrect_outline(d, x0, y0, x1, y1, r, outline, width);
}
static void polygon(kimg *d, const float *p, int n, uint32_t fill, uint32_t outline, int width)
{
    if (fill != NONE) k_poly(d, p, n, fill);
    if (outline == NONE) return;
    if (width <= 1) { k_poly_outline(d, p, n, outline); return; }
    float q[2 * 17]; memcpy(q, p, sizeof(float) * 2 * n); q[2 * n] = p[0]; q[2 * n + 1] = p[1];
    lines(d, q, n + 1, (float)width, outline, true);
}
static void text(kimg *d, float x, float y, const char *s, int size, bool bold, uint32_t c, const char *anchor) { k_text(d, x, y, s, k_font(size, bold), c, anchor); }

static void rail(kimg *d, float x, float y, float xx, float yy, float radius, uint32_t color)
{
    line(d, x, y, xx, yy, radius * 2, color);
    disk(d, x, y, radius, color); disk(d, xx, yy, radius, color);
}

static void screw(kimg *d, float x, float y)
{
    disk(d, x, y + 1, 4, 0x141624);
    disk(d, x, y, 3, 0xd6ae7e);
    line(d, x - 2, y + 1, x + 2, y - 1, 1, 0x4d3431);
}

static void raised_ramp_picture(kimg *d, int x, int y, int direction)
{
    float r[7]; raised_ramp(x, y, direction, r);
    float x0 = r[0], y0 = r[1], cx = r[2], cy = r[3], x1 = r[4], y1 = r[5], height = r[6];
    float deck[17][2], ground[17][2], shade[34];
    for (int i = 0; i < 17; i++) {
        float t = i / 16.0f, u = 1 - t;
        float px = rintf(u * u * x0 + 2 * u * t * cx + t * t * x1), py = rintf(u * u * y0 + 2 * u * t * cy + t * t * y1);
        ground[i][0] = px; ground[i][1] = py;
        deck[i][0] = px; deck[i][1] = py - rintf(4 * height * t * u);
        shade[2 * i] = px + 3; shade[2 * i + 1] = py + 4;
    }
    lines(d, shade, 17, 12, 0x183034, false);
    for (int i = 4; i <= 12; i += 4) {
        float px = deck[i][0], py = deck[i][1], floor = ground[i][1];
        line(d, px, py, px, floor + 3, 7, 0x24313d);
        line(d, px - 1, py, px - 1, floor + 2, 2, 0xc19165);
        disk(d, px, floor + 3, 4, 0x634b48);
    }
    float wires[2][34];
    for (int i = 0; i < 17; i++) {
        float px = deck[i][0], py = deck[i][1];
        int a = i > 0 ? i - 1 : 0, b = i + 1 < 17 ? i + 1 : 16;
        float ax = deck[a][0], ay = deck[a][1], bx = deck[b][0], by = deck[b][1];
        float length = hypotf(bx - ax, by - ay), nx = (ay - by) / length, ny = (bx - ax) / length;
        for (int w = 0; w < 2; w++) {
            float offset = w ? 6 : -6;
            wires[w][2 * i] = rintf(px + nx * offset); wires[w][2 * i + 1] = rintf(py + ny * offset);
        }
        if (i % 2 == 0) line(d, wires[0][2 * i], wires[0][2 * i + 1], wires[1][2 * i], wires[1][2 * i + 1], 3, 0xbd956d);
    }
    for (int w = 0; w < 2; w++) {
        lines(d, wires[w], 17, 5, 0x33464b, true);
        float up[34]; for (int i = 0; i < 17; i++) { up[2 * i] = wires[w][2 * i]; up[2 * i + 1] = wires[w][2 * i + 1] - 1; }
        lines(d, up, 17, 2, 0xe7d3ac, true);
    }
    screw(d, deck[0][0], deck[0][1] + 4); screw(d, deck[16][0], deck[16][1] + 4);
    float arrow[6] = { x0 - 7 * direction, y0 - 4, x0 - 3 * direction, y0, x0 - 7 * direction, y0 + 4 };
    lines(d, arrow, 3, 2, TEAL, false);
}

/* Color a moved fraction t of the way toward b. */
static uint32_t mix(uint32_t a, uint32_t b, double t)
{
    return k_rgb((int)rint(k_r(a) + (k_r(b) - k_r(a)) * t), (int)rint(k_g(a) + (k_g(b) - k_g(a)) * t), (int)rint(k_b(a) + (k_b(b) - k_b(a)) * t));
}
static uint32_t lighter(uint32_t c, double t) { return mix(c, 0xffffff, t); }
static uint32_t darker(uint32_t c, double t) { return mix(c, 0, t); }

typedef struct { uint32_t bumper, pad, spinner, target, sling, guide, flipper, glow, fx_head, fx_tail; } Look;

static void guide_rail(int x, int y, int direction, float *o)
{
    o[0] = (float)(x - 28 * direction); o[1] = (float)(y + 11); o[2] = (float)(x + 28 * direction); o[3] = (float)(y - 11);
}
static void slingshot(int x, int y, int direction, float *p)
{
    p[0] = (float)(x - 25 * direction); p[1] = (float)(y - 15);
    p[2] = (float)(x + 13 * direction); p[3] = (float)(y - 9);
    p[4] = (float)(x + 6 * direction); p[5] = (float)(y + 20);
}

static void part_picture(kimg *d, const Part *pt, const Look *look)
{
    float x = (float)pt->x, y = (float)pt->y;
    if (pt->kind == BUMPER) {
        uint32_t main = look->bumper, glow = look->glow;
        disk(d, x + 3, y + 6, 19, 0x11212b);
        const struct { float offset, radius; uint32_t color; } RINGS[6] = {
            { 2, 18, darker(main, 0.5) }, { 0, 17, main }, { -2, 14, lighter(main, 0.3) }, { -2, 11, darker(main, 0.55) },
            { -3, 9, darker(main, 0.3) }, { -3, 4, glow } };
        for (int i = 0; i < 6; i++) disk(d, x, y + RINGS[i].offset, RINGS[i].radius, RINGS[i].color);
        k_arc(d, x - 15, y - 17, x + 15, y + 13, 195, 325, lighter(glow, 0.5), 2);
        for (int dx = -10; dx <= 10; dx += 20) disk(d, x + dx, y + 6, 2, lighter(glow, 0.5));
    } else if (pt->kind == PAD) {
        uint32_t main = look->pad;
        disk(d, x, y + 1, 19, darker(main, 0.7));
        disk(d, x, y, 17, lighter(main, 0.3));
        disk(d, x, y, 15, main);
        k_arc(d, x - 14, y - 14, x + 14, y + 14, 185, 335, lighter(main, 0.65), 2);
        float a[8] = { x, y - 10, x + 8, y, x, y + 10, x - 8, y }, b[8] = { x, y - 7, x + 4, y, x, y + 4, x - 4, y };
        k_poly(d, a, 4, lighter(main, 0.62)); k_poly(d, b, 4, lighter(main, 0.9));
    } else if (pt->kind == SPINNER) {
        uint32_t main = look->spinner;
        disk(d, x + 2, y + 4, 16, 0x152136);
        disk(d, x, y, 15, main);
        disk(d, x, y, 13, darker(main, 0.55));
        line(d, x - 12, y + 2, x + 12, y + 2, 5, darker(main, 0.75));
        line(d, x - 12, y, x + 12, y, 4, lighter(main, 0.5));
        disk(d, x, y, 3, WHITE);
    } else if (pt->kind == TARGETS) {
        uint32_t main = look->target;
        int c[3][2]; target_centers(pt->x, pt->y, pt->dir, c);
        rail(d, c[0][0], c[0][1], c[2][0], c[2][1], 7, darker(main, 0.7));
        for (int i = 0; i < 3; i++) {
            float cx = c[i][0], cy = c[i][1];
            rrect(d, cx - 7, cy - 6, cx + 7, cy + 10, 3, darker(main, 0.35), NONE, 1);
            rrect(d, cx - 7, cy - 8, cx + 7, cy + 6, 3, main, lighter(main, 0.5), 1);
            line(d, cx - 3, cy + 1, cx + 3, cy + 1, 2, darker(main, 0.25));
        }
    } else if (pt->kind == RAMP) {
        raised_ramp_picture(d, pt->x, pt->y, pt->dir);
    } else if (pt->kind == SLING) {
        uint32_t main = look->sling;
        float p[6], s[6]; slingshot(pt->x, pt->y, pt->dir, p);
        for (int i = 0; i < 3; i++) { s[2 * i] = p[2 * i] + 2; s[2 * i + 1] = p[2 * i + 1] + 4; }
        k_poly(d, s, 3, 0x15232e);
        polygon(d, p, 3, main, mix(main, look->glow, 0.6), 2);
        line(d, p[0], p[1], p[4], p[5], 3, lighter(look->glow, 0.5));
        for (int i = 0; i < 3; i++) screw(d, p[2 * i], p[2 * i + 1]);
    } else {
        uint32_t main = look->guide;
        float g[4]; guide_rail(pt->x, pt->y, pt->dir, g);
        float x0 = g[0], y0 = g[1], x1 = g[2], y1 = g[3];
        rail(d, x0 + 3, y0 + 5, x1 + 3, y1 + 5, 6, 0x0d222c);
        rail(d, x0, y0, x1, y1, RAMP_RADIUS + 1, main);
        rail(d, x0, y0 - 1, x1, y1 - 1, 3, lighter(main, 0.3));
        line(d, x0, y0 - 3, x1, y1 - 3, 2, lighter(main, 0.65));
        screw(d, x0, y0); screw(d, x1, y1);
    }
}

/* ---------------------------------------------------------------------- the printed playfield art */
/* Each draws the back of the field (above about y 250) in quiet colors: the parts go on top, and the lower half stays
   plain so the chrome ball reads against it. */
#define TAU (2 * M_PI)

static void art_boardwalk(kimg *d)
{
    /* Ferris wheel, distant pier, and water reflections. */
    float cx = 248, cy = 106, radius = 63;
    const float RS[3] = { 63, 57, 18 };
    for (int i = 0; i < 3; i++) ellipse(d, cx - RS[i], cy - RS[i], cx + RS[i], cy + RS[i], NONE, 0xa67d66, 2);
    for (int i = 0; i < 14; i++) {
        double a = TAU * i / 14;
        float x = cx + radius * (float)cos(a), y = cy + radius * (float)sin(a);
        line(d, cx, cy, x, y, 1, 0x846e61);
        rrect(d, x - 4, y, x + 4, y + 6, 2, 0xbc8065, NONE, 1);
    }
    float legs[6] = { 220, 181, cx, cy, 276, 181 }; lines(d, legs, 3, 4, 0xa18b73, false);
    line(d, 62, 182, 449, 182, 3, 0xab8c6b);
    for (int x = 72; x < 450; x += 28) line(d, x, 184, x, 198, 2, 0x706c62);
    for (int i = 0; i < 34; i++) {
        int x = 65 + (i * 83) % 377, y = 201 + (i * 11) % 51;
        line(d, x, y, x + 12 + i % 18, y, 1, 0x467376);
    }
}

static void gear(kimg *d, float cx, float cy, float r, int teeth, uint32_t fill, uint32_t edge, uint32_t hub, uint32_t spoke)
{
    float pts[2 * 64]; int n = 0;
    for (int k = 0; k < teeth * 4; k++) {
        double a = TAU * k / (teeth * 4);
        float radius = (k % 4 == 1 || k % 4 == 2) ? r : r - 5;
        pts[n++] = cx + radius * (float)cos(a); pts[n++] = cy + radius * (float)sin(a);
    }
    k_poly(d, pts, n / 2, fill); k_poly_outline(d, pts, n / 2, edge);
    disk(d, cx, cy, r - 12, hub);
    for (int k = 0; k < 5; k++) {
        double a = TAU * k / 5;
        line(d, cx, cy, cx + (r - 13) * (float)cos(a), cy + (r - 13) * (float)sin(a), 5, spoke);
    }
    disk(d, cx, cy, 7, edge);
}

static void art_copperworks(kimg *d)
{
    const float G[3][4] = { { 198, 110, 54, 14 }, { 283, 137, 42, 12 }, { 340, 83, 30, 10 } };
    for (int i = 0; i < 3; i++) gear(d, G[i][0], G[i][1], G[i][2], (int)G[i][3], 0x765d50, 0xb58a61, 0x384342, 0x796352);
}

static void art_meteor(kimg *d)
{
    for (int i = 0; i < 70; i++) {
        int x = 51 + (i * 113) % 419, y = 37 + (i * i * 7 + i * 13) % 192;
        disk(d, x, y, i % 6 ? 1 : 2, 0x7e8cab);
    }
    ellipse(d, 203, 58, 306, 161, 0x655476, 0xb58ba3, 2);
    const int YW[5][2] = { { 80, 32 }, { 88, 41 }, { 110, 47 }, { 123, 41 }, { 136, 31 } };
    for (int i = 0; i < 5; i++) line(d, 255 - YW[i][1], YW[i][0], 255 + YW[i][1], YW[i][0] + 4, 3, 0x94718a);
    for (int k = 0; k <= 5; k += 5) k_arc(d, 164 - k, 92 - k, 344 + k, 139 + k, 0, 180, 0xcca684, 3);
}

static void art_jade(kimg *d)
{
    /* Layered mountain silhouettes and the tiled roof of a pavilion. */
    disk(d, 304, 87, 34, 0xad936e);
    const float A[18] = { 40, 169, 123, 90, 166, 127, 223, 71, 304, 154, 365, 102, 457, 157, 457, 184, 40, 184 };
    const float B[18] = { 45, 184, 125, 136, 175, 161, 250, 108, 348, 169, 397, 131, 469, 178, 469, 192, 45, 192 };
    k_poly(d, A, 9, 0x486960); k_poly(d, B, 9, 0x365650);
    for (int x = 216; x <= 266; x += 25) k_rect(d, x, 139, x + 4, 176, 0xb48a69);
    const float R[14] = { 193, 142, 216, 132, 243, 107, 267, 131, 290, 142, 274, 147, 208, 147 };
    polygon(d, R, 7, 0x754c4f, 0xd5a575, 1);
    line(d, 205, 177, 278, 177, 4, 0xc69b77);
}

/* A drooping wire of bulbs from (x0, y0) to (x1, y1). */
static void light_string(kimg *d, float x0, float y0, float x1, float y1, float sag, const uint32_t *colors, int ncolors)
{
    float p[34];
    for (int i = 0; i < 17; i++) {
        float t = i / 16.0f;
        p[2 * i] = x0 + (x1 - x0) * t; p[2 * i + 1] = y0 + (y1 - y0) * t + sag * 4 * t * (1 - t);
    }
    k_line(d, p, 17, 1, 0x6a5a5a);
    for (int i = 0, j = 1; j < 16; i++, j += 2) disk(d, p[2 * j], p[2 * j + 1] + 2, 2, colors[i % ncolors]);
}

static const uint32_t BULBS[3] = { 0xd9ad6a, 0xc4676a, 0x86a7c4 };

static void art_circus(kimg *d)
{
    /* The big top: striped canvas under strings of lights. */
    const float ax = 255, ay = 40, left = 150, right = 360, base = 176; const int stripes = 8;
    for (int i = 0; i < stripes; i++) {
        float x0 = left + (right - left) * i / stripes, x1 = left + (right - left) * (i + 1) / stripes;
        float p[6] = { ax, ay, x0, base, x1, base }; k_poly(d, p, 3, i % 2 ? 0x7c3a55 : 0xa8876c);
    }
    for (int i = 0; i < stripes; i++) {
        float x = left + (right - left) * (i + 0.5f) / stripes;
        k_chord(d, x - 14, base - 9, x + 14, base + 11, 0, 180, 0x5e2c48);
    }
    k_rect(d, 236, 150, 274, 186, 0x2c1a2c);
    line(d, 255, 40, 255, 22, 2, 0xc9a37a);
    const float F[6] = { 256, 22, 274, 27, 256, 32 }; k_poly(d, F, 3, 0xb85a60);
    light_string(d, 48, 70, 255, 44, 26, BULBS, 3);
    light_string(d, 255, 44, 472, 70, 26, BULBS, 3);
    light_string(d, 60, 120, 470, 120, 40, BULBS, 3);
    const float T[2][2] = { { 100, 34 }, { 410, 30 } };
    for (int i = 0; i < 2; i++) {
        float x = T[i][0], h = T[i][1], p[6] = { x - 18, 205, x, 205 - h, x + 18, 205 };
        k_poly(d, p, 3, 0x4e2b45);
        line(d, x, 205 - h, x, 205 - h - 10, 1, 0xa58a6a);
    }
}

static void art_reef(kimg *d)
{
    /* A little submarine among kelp and rising bubbles. */
    const int XS[4] = { 110, 200, 330, 420 };
    for (int i = 0; i < 4; i++) { float x = XS[i], p[8] = { x - 16, 30, x + 16, 30, x + 60, 240, x + 22, 240 }; k_poly(d, p, 4, 0x174b57); }
    const int KELP[4][2] = { { 52, 150 }, { 78, 110 }, { 440, 140 }, { 470, 100 } };
    for (int k = 0; k < 4; k++) {
        int base = KELP[k][0], height = KELP[k][1]; float stem[26];
        for (int i = 0; i < 13; i++) { stem[2 * i] = base + 9 * (float)sin(i * 0.7 + base); stem[2 * i + 1] = 250 - height * i / 12.0f; }
        lines(d, stem, 13, 5, 0x2c6a58, true);
        for (int i = 0, j = 2; j < 13; i++, j += 2) {
            float x = stem[2 * j], y = stem[2 * j + 1]; int side = i % 2 ? 1 : -1;
            k_ellipse(d, x + (side > 0 ? 2 : -14), y - 4, x + (side > 0 ? 14 : -2), y + 3, 0x3a7d63);
        }
    }
    ellipse(d, 186, 88, 330, 140, 0x3b6f76, 0x86b6b0, 2);
    rrect(d, 236, 62, 274, 94, 8, 0x3b6f76, 0x86b6b0, 2);
    const float P[6] = { 262, 62, 262, 46, 276, 46 }; lines(d, P, 3, 3, 0x86b6b0, false);
    for (int x = 214; x <= 306; x += x == 278 ? 28 : 32) { disk(d, x, 113, 8, 0x86b6b0); disk(d, x, 113, 6, 0xa9d6c8); }
    line(d, 330, 104, 342, 124, 4, 0x86b6b0);
    line(d, 342, 104, 330, 124, 4, 0x86b6b0);
    for (int i = 0; i < 24; i++) {
        int x = 70 + (i * 97) % 380, y = 40 + (i * 53) % 200, r = 2 + i % 4;
        ellipse(d, x - r, y - r, x + r, y + r, NONE, 0x5aa0a4, 1);
    }
}

static void art_gold_rush(kimg *d)
{
    /* Mesas at sunset and a train crossing a timber trestle. */
    disk(d, 330, 92, 30, 0xc28a55);
    const float A[8] = { 40, 150, 70, 96, 150, 96, 178, 150 }, B[8] = { 300, 150, 322, 112, 420, 112, 470, 150 },
                C[8] = { 150, 150, 170, 124, 226, 124, 246, 150 };
    k_poly(d, A, 4, 0x7c4f37); k_poly(d, B, 4, 0x6e4532); k_poly(d, C, 4, 0x8c5c3d);
    k_rect(d, 40, 150, 470, 158, 0x5c3c2c);
    const float deck = 172;
    line(d, 50, deck, 460, deck, 4, 0xa07850);
    for (int x = 60; x < 460; x += 40) {
        line(d, x, deck, x - 14, 236, 3, 0x6a4a36);
        line(d, x, deck, x + 14, 236, 3, 0x6a4a36);
        line(d, x - 10, 214, x + 10, 214, 2, 0x6a4a36);
    }
    const float x = 170;
    k_rect(d, x, deck - 24, x + 54, deck - 4, 0x3a2a24);
    k_rect(d, x + 34, deck - 38, x + 54, deck - 24, 0x3a2a24);
    k_rect(d, x + 6, deck - 36, x + 14, deck - 24, 0x3a2a24);
    const float cow[6] = { x - 10, deck - 4, x, deck - 14, x, deck - 4 }; k_poly(d, cow, 3, 0x3a2a24);
    for (int k = 0; k < 3; k++) k_rect(d, x + 62 + 46 * k, deck - 20, x + 100 + 46 * k, deck - 4, 0x4a342a);
    for (int k = 0; k < 9; k++) disk(d, x + 6 + 22 * k, deck - 3, 4, 0xb07a46);
    const float S[4][2] = { { 180, 120 }, { 166, 104 }, { 150, 92 }, { 132, 84 } };
    for (int k = 0; k < 4; k++) disk(d, S[k][0], S[k][1], 7 + 2 * k, 0x7a6658);
}

static void art_volcano(kimg *d)
{
    /* An island volcano glowing at the crater, with palms on the shore. */
    const float SM[4][3] = { { 268, 52, 16 }, { 284, 36, 20 }, { 306, 26, 14 }, { 246, 40, 12 } };
    for (int k = 0; k < 4; k++) disk(d, SM[k][0], SM[k][1], SM[k][2], k % 2 ? 0x4c4042 : 0x564648);
    const float A[8] = { 130, 210, 226, 72, 290, 72, 390, 210 }, B[8] = { 160, 210, 232, 96, 284, 96, 360, 210 };
    k_poly(d, A, 4, 0x3e3234); k_poly(d, B, 4, 0x4a3a3a);
    k_ellipse(d, 222, 64, 294, 82, 0xb4532c);
    k_ellipse(d, 234, 67, 282, 78, 0xe08a3a);
    const float L1[8] = { 238, 80, 222, 104, 214, 128, 196, 156 }, L2[8] = { 278, 80, 292, 102, 298, 124, 318, 150 };
    lines(d, L1, 4, 3, 0x8a3e26, true); lines(d, L2, 4, 3, 0x8a3e26, true);
    line(d, 40, 210, 470, 210, 3, 0x3c5c60);
    const int PALM[2][2] = { { 80, 1 }, { 430, -1 } };
    for (int p = 0; p < 2; p++) {
        int x = PALM[p][0], lean = PALM[p][1]; float trunk[14];
        for (int i = 0; i < 7; i++) { trunk[2 * i] = x + lean * 10 * powf(i / 6.0f, 2); trunk[2 * i + 1] = 230 - 70 * i / 6.0f; }
        lines(d, trunk, 7, 5, 0x5a4636, true);
        float tx = trunk[12], ty = trunk[13];
        const int AS[5] = { -150, -110, -60, -20, 200 };
        for (int k = 0; k < 5; k++) {
            double r = AS[k] * M_PI / 180;
            line(d, tx, ty, tx + 30 * (float)cos(r), ty + 16 * (float)sin(r) + 8, 4, 0x3c5a3a);
        }
    }
}

static void art_alpine(kimg *d)
{
    /* Snowy peaks, a chairlift and the pine line. */
    const float PK[3][6] = { { 60, 200, 160, 70, 260, 200 }, { 200, 200, 320, 52, 450, 200 }, { 330, 200, 420, 100, 480, 200 } };
    const uint32_t PC[3] = { 0x3e526a, 0x4a607a, 0x3a4c62 };
    for (int i = 0; i < 3; i++) {
        float x0 = PK[i][0], y0 = PK[i][1], px = PK[i][2], py = PK[i][3], x1 = PK[i][4], y1 = PK[i][5];
        float m[6] = { x0, y0, px, py, x1, y1 }; k_poly(d, m, 3, PC[i]);
        float s[10] = { px - (px - x0) * 0.3f, py + (y0 - py) * 0.3f, px, py, px + (x1 - px) * 0.3f, py + (y1 - py) * 0.3f,
                        px + 6, py + (y0 - py) * 0.24f, px - 8, py + (y0 - py) * 0.27f };
        k_poly(d, s, 5, 0xb4c4cc);
    }
    line(d, 80, 196, 430, 70, 2, 0x8c8478);
    for (int k = 1; k < 8; k++) {
        float t = k / 8.0f, x = 80 + 350 * t, y = 196 - 126 * t;
        line(d, x, y, x, y + 12, 1, 0x8c8478);
        rrect(d, x - 6, y + 12, x + 6, y + 18, 2, 0xa86a50, NONE, 1);
    }
    for (int x = 48; x < 470; x += 22) {
        int h = 22 + (x * 7) % 16; float p[6] = { x - 10, 236, x, 236 - h, x + 10, 236 };
        k_poly(d, p, 3, 0x2c4a3e);
    }
    k_rect(d, 214, 206, 262, 232, 0x5a4436);
    const float R[6] = { 206, 208, 238, 188, 270, 208 }; k_poly(d, R, 3, 0xb4c4cc);
    for (int x = 224; x <= 246; x += 22) k_rect(d, x, 214, x + 8, 222, 0xd6a85c);
}

static void art_holiday(kimg *d)
{
    /* A snowy village at night around a lit tree. */
    disk(d, 400, 64, 18, 0xc9c2a4);
    disk(d, 408, 58, 15, 0x26384a);
    for (int i = 0; i < 40; i++) disk(d, 50 + (i * 89) % 410, 34 + (i * 37) % 170, 1, 0x9aaab8);
    const int HS[4][3] = { { 60, 60, 44 }, { 126, 52, 54 }, { 330, 56, 50 }, { 394, 64, 40 } };
    for (int i = 0; i < 4; i++) {
        int x = HS[i][0], w = HS[i][1], top = 222 - HS[i][2];
        k_rect(d, x, top, x + w, 222, 0x3a3640);
        float roof[6] = { x - 6, top + 2, x + w / 2, top - 22, x + w + 6, top + 2 }; k_poly(d, roof, 3, 0xc6ccd2);
        const int WX[2] = { x + 10, x + w - 20 };
        for (int j = 0; j < 2; j++) k_rect(d, WX[j], top + 12, WX[j] + 10, top + 22, 0xd6a85c);
    }
    const int TR[4][2] = { { 70, 200 }, { 56, 168 }, { 42, 138 }, { 28, 110 } };
    for (int k = 0; k < 4; k++) { float w = TR[k][0], y = TR[k][1], p[6] = { 255 - w, y, 255, y - 46, 255 + w, y }; k_poly(d, p, 3, k % 2 ? 0x25493a : 0x2b5240); }
    k_rect(d, 248, 200, 262, 222, 0x4a3428);
    const int BL[3][2] = { { 60, 190 }, { 46, 158 }, { 32, 128 } };
    for (int k = 0; k < 3; k++) for (int i = 0; i < 5; i++) {
        float w = BL[k][0], y = BL[k][1], x = 255 - w + 2 * w * i / 4;
        disk(d, x, y - 4 - 6 * (float)sin(M_PI * i / 4), 2, BULBS[(i + k) % 3]);
    }
    float star[20];
    for (int k = 0; k < 10; k++) {
        double a = TAU * k / 10 - M_PI / 2, s = k % 2 == 0 ? 1 : 0.45;
        star[2 * k] = 255 + 9 * (float)(cos(a) * s); star[2 * k + 1] = 64 + 9 * (float)(sin(a) * s);
    }
    k_poly(d, star, 10, 0xe8c86a);
    line(d, 40, 224, 470, 224, 3, 0xc6ccd2);
}

static void art_haunted(kimg *d)
{
    /* The manor against a full moon, bats, and a crooked fence. */
    disk(d, 330, 96, 52, 0xa89a74);
    disk(d, 330, 96, 46, 0xb6a77e);
    k_rect(d, 150, 120, 330, 210, 0x1e1a2a);
    const float R[6] = { 140, 122, 240, 70, 340, 122 }; k_poly(d, R, 3, 0x1e1a2a);
    const int TW[2][2] = { { 150, 64 }, { 300, 80 } };
    for (int i = 0; i < 2; i++) {
        int x = TW[i][0], top = TW[i][1];
        k_rect(d, x, top, x + 30, 210, 0x1e1a2a);
        float p[6] = { x - 6, top, x + 15, top - 34, x + 36, top }; k_poly(d, p, 3, 0x1e1a2a);
    }
    const int WN[8][2] = { { 176, 140 }, { 212, 140 }, { 248, 140 }, { 284, 140 }, { 212, 176 }, { 284, 176 }, { 160, 96 }, { 310, 110 } };
    for (int i = 0; i < 8; i++) { int wx = WN[i][0], wy = WN[i][1]; k_rect(d, wx, wy, wx + 12, wy + 16, (wx + wy) % 3 ? 0xc08a3c : 0x3a3046); }
    k_rect(d, 236, 180, 256, 210, 0x3a3046);
    const int BATS[5][2] = { { 110, 70 }, { 140, 52 }, { 400, 150 }, { 380, 60 }, { 430, 90 } };
    for (int i = 0; i < 5; i++) {
        float x = BATS[i][0], y = BATS[i][1], s = 6 + i % 3;
        float p[10] = { x - 2 * s, y - s, x - s, y, x, y - s * 0.4f, x + s, y, x + 2 * s, y - s };
        lines(d, p, 5, 3, 0x2a2234, false);
    }
    const float B1[6] = { 70, 230, 74, 160, 60, 120 }, B2[6] = { 74, 170, 100, 140, 118, 132 }, B3[4] = { 72, 150, 48, 128 },
                B4[6] = { 440, 230, 436, 150, 452, 112 }, B5[4] = { 438, 170, 410, 144 };
    lines(d, B1, 3, 4, 0x2a2234, true); lines(d, B2, 3, 4, 0x2a2234, true); lines(d, B3, 2, 4, 0x2a2234, true);
    lines(d, B4, 3, 4, 0x2a2234, true); lines(d, B5, 2, 4, 0x2a2234, true);
    for (int x = 48; x < 470; x += 14) {
        line(d, x, 216, x, 232 - (x * 3) % 5, 3, 0x3c3446);
        float p[6] = { x - 3, 216, x, 209, x + 3, 216 }; k_poly(d, p, 3, 0x3c3446);
    }
    line(d, 44, 222, 470, 222, 2, 0x3c3446);
}

/* ---------------------------------------------------------------------- the themes */
typedef struct {
    const char *name;
    uint32_t felt, trim;          /* the playfield (lit from the back); the cabinet's frame and the panel's sign */
    int goal;                     /* one of GOALS */
    const char *word;             /* four letters on the bonus pads, for the lock and spell goals */
    int shot_kind; const char *shot_name; const Part *shot_group; int shot_n;   /* the featured shot */
    int plans[2][3];              /* (rear, middle, front) arrangements that keep the shot open */
    void (*art)(kimg *d);         /* draws the printed art at the back of the field */
    Look look;                    /* the parts' colors */
    int effect;                   /* one of EFFECTS, played when the goal is made */
    const char *counter, *task;   /* bank and shower: what the panel counts; the goal on the panel (%d: hits to go) */
    int month;                    /* only in this month (1-12); 0: all year */
} Theme;

#define ORIGINAL(...) { .bumper = 0xee7765, .pad = 0x23767a, .spinner = 0xad8acc, .target = 0xffbc71, .sling = 0x9d4d60, \
                        .guide = 0x416c78, .flipper = 0x9b4656, .glow = 0xffdf80, .fx_head = 0xffe2ab, .fx_tail = 0xd19b85, __VA_ARGS__ }
#define RAMP_PLANS { { 0, 0, 0 }, { 0, 2, 0 } }
#define BANK_PLANS { { 1, 1, 0 }, { 2, 1, 2 } }
#define BUMPER_PLANS { { 1, 0, 1 }, { 2, 2, 1 } }
#define SPINNER_PLANS { { 0, 2, 0 }, { 2, 2, 2 } }
#define RAMP_SHOT RAMP, "Cross-table ramp", REAR_SHOTS[0], 3
#define BANK_SHOT TARGETS, "Target bank", MIDFIELD[1], 6
#define BUMPER_SHOT BUMPER, "Bumper cluster", BUMPER_BANKS[1], 3
#define SPINNER_SHOT SPINNER, "Spinner lane", MIDFIELD[2], 6

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"
static const Theme THEMES[] = {
    { "Boardwalk", 0x163642, 0x572e47, LOCK, "PIER", RAMP_SHOT, RAMP_PLANS, art_boardwalk, ORIGINAL(), CONFETTI, "", "", 0 },
    { "Copperworks", 0x363d3c, 0x60412f, BANK, "", BANK_SHOT, BANK_PLANS, art_copperworks,
      ORIGINAL(.bumper = 0xe0884f, .spinner = 0xb98d6a, .target = 0xffb35c, .sling = 0x7c4a32, .guide = 0x6d7a70,
               .flipper = 0x8a4b35, .glow = 0xffc977, .fx_head = 0xffd28a, .fx_tail = 0xc07a48),
      EMBERS, "Targets down", "Drop all three targets", 0 },
    { "Meteor Field", 0x252c4c, 0x513458, SHOWER, "", BUMPER_SHOT, BUMPER_PLANS, art_meteor,
      ORIGINAL(.pad = 0x3b6aa0, .sling = 0x6a4a8a, .flipper = 0x5a4a8a, .guide = 0x5a6a9a, .glow = 0xffe2ab),
      STREAKS, "Bumper hits", "Next shower in %d hits", 0 },
    { "Jade Arcade", 0x254238, 0x4a4230, SPELL, "JADE", SPINNER_SHOT, SPINNER_PLANS, art_jade,
      ORIGINAL(.bumper = 0x4fb08a, .pad = 0xb5473a, .spinner = 0xd4b067, .target = 0xe9c27a, .sling = 0xa33a34,
               .guide = 0x7a8a5a, .flipper = 0x2f7a5a, .glow = 0xf3e0a0, .fx_head = 0xf3e0a0, .fx_tail = 0xc04a3a),
      CONFETTI, "", "", 0 },
    { "Night Circus", 0x33203c, 0x5c2a3a, SPELL, "RING", BUMPER_SHOT, BUMPER_PLANS, art_circus,
      ORIGINAL(.bumper = 0xe8505b, .pad = 0x3a62b0, .spinner = 0xe7b33d, .target = 0xf6d06a, .sling = 0x2f6d9a,
               .guide = 0xb08840, .flipper = 0xc43c4a, .glow = 0xffe08a, .fx_head = 0xff6b6b, .fx_tail = 0x6bb7ff),
      CONFETTI, "", "", 0 },
    { "Deep Reef", 0x103844, 0x4e4a2e, SPELL, "DIVE", SPINNER_SHOT, SPINNER_PLANS, art_reef,
      ORIGINAL(.bumper = 0xff8a5c, .pad = 0xc99a3a, .spinner = 0x7fd0e0, .target = 0xf08a9a, .sling = 0x2f6c8a,
               .guide = 0x5b9aa8, .flipper = 0xc8902c, .glow = 0xbff3ff, .fx_head = 0xd8f4ff, .fx_tail = 0x7fc6d8),
      BUBBLES, "", "", 0 },
    { "Gold Rush", 0x3a2c24, 0x6b3b24, LOCK, "GOLD", RAMP_SHOT, RAMP_PLANS, art_gold_rush,
      ORIGINAL(.bumper = 0xd9a03a, .pad = 0x3f8aa0, .spinner = 0xc06a3a, .target = 0xf0c45a, .sling = 0x7a3c26,
               .guide = 0x8a7a6a, .flipper = 0x9a5a2c, .glow = 0xffd36a, .fx_head = 0xffd36a, .fx_tail = 0xe8a03a),
      CONFETTI, "", "", 0 },
    { "Volcano Isle", 0x2a2224, 0x5e2a1c, SHOWER, "", BUMPER_SHOT, BUMPER_PLANS, art_volcano,
      ORIGINAL(.bumper = 0xff6a2a, .pad = 0x2f8a86, .spinner = 0xe0a040, .target = 0xffb050, .sling = 0x7a2a22,
               .guide = 0x6a5a5a, .flipper = 0x8a2e22, .glow = 0xffc060, .fx_head = 0xffcf6a, .fx_tail = 0xff6a2a),
      EMBERS, "Lava hits", "Next eruption in %d hits", 0 },
    { "Alpine Lodge", 0x22344a, 0x3a4a34, BANK, "", BANK_SHOT, BANK_PLANS, art_alpine,
      ORIGINAL(.bumper = 0xd9463e, .pad = 0x3f8a6a, .spinner = 0xd8e2e6, .target = 0xe0574a, .sling = 0x3a5a7a,
               .guide = 0x8aa0b0, .flipper = 0xc23a32, .glow = 0xfff4d0, .fx_head = 0xffffff, .fx_tail = 0xcfe2ee),
      SNOW, "Gates down", "Clear all three gates", 0 },
    { "Snowy Village", 0x1c2c3c, 0x6a2430, SPELL, "SNOW", RAMP_SHOT, RAMP_PLANS, art_holiday,
      ORIGINAL(.bumper = 0xd63a3a, .pad = 0x2f7a4a, .spinner = 0xe8c35a, .target = 0xf2e0b0, .sling = 0x2f5a3a,
               .guide = 0xc9b38a, .flipper = 0xb02a30, .glow = 0xfff0b0, .fx_head = 0xffffff, .fx_tail = 0xd8e6f0),
      SNOW, "", "", 12 },
    { "Haunted Manor", 0x262034, 0x3e2a4a, BANK, "", BANK_SHOT, BANK_PLANS, art_haunted,
      ORIGINAL(.bumper = 0xe8853a, .pad = 0x6a4a9a, .spinner = 0x8ac04a, .target = 0xc8c0b0, .sling = 0x4a2a5a,
               .guide = 0x6a6a7a, .flipper = 0xd9762a, .glow = 0xf0d070, .fx_head = 0xb8f070, .fx_tail = 0xa070e0),
      EMBERS, "Graves down", "Topple all three graves", 10 },
};
#pragma GCC diagnostic pop
#define NTHEMES (int)(sizeof THEMES / sizeof THEMES[0])
#define SEASONAL_SHARE 0.4    /* in its month, how often a seasonal theme is picked */

static krng R;

/* A theme for the next table: APP_THEME names one (preview); else any but the last, and in October or December, often
   that month's own. -1: APP_THEME names none. */
static int pick_theme(int previous, int month)
{
    const char *wanted = getenv("APP_THEME");
    if (wanted && *wanted) {
        for (int i = 0; i < NTHEMES; i++) if (!strcasecmp(THEMES[i].name, wanted)) return i;
        return -1;
    }
    int seasonal[NTHEMES], regular[NTHEMES], ns = 0, nr = 0;
    for (int i = 0; i < NTHEMES; i++) {
        if (i == previous) continue;
        if (THEMES[i].month == month) seasonal[ns++] = i;
        else if (!THEMES[i].month) regular[nr++] = i;
    }
    if (ns && k_random(&R) < SEASONAL_SHARE) return seasonal[k_randrange(&R, 0, ns)];
    return regular[k_randrange(&R, 0, nr)];
}

static int make_table(int previous, int month, Part *parts)
{
    int theme = pick_theme(previous, month);
    if (theme < 0) return -1;
    /* Keep the approach to the featured shot open. Each variation pairs the midfield with a compatible bumper bank
       instead of sampling them separately. */
    const int *plan = THEMES[theme].plans[k_randrange(&R, 0, 2)];
    const Part *groups[3] = { REAR_SHOTS[plan[0]], MIDFIELD[plan[1]], BUMPER_BANKS[plan[2]] };
    const int sizes[3] = { 3, 6, 3 };
    int n = 0;
    for (int g = 0; g < 3; g++) {
        int dx = k_randint(&R, -6, 6), dy = k_randint(&R, -4, 4);
        for (int i = 0; i < sizes[g]; i++) { parts[n] = groups[g][i]; parts[n].x += dx; parts[n].y += dy; n++; }
    }
    for (int i = 0; i < 3; i++) parts[n++] = LOWER_FIELD[i];
    return theme;
}

/* The part the flippers aim for: the theme's kind of shot, nearest where its arrangement puts it. */
static Part featured(const Theme *theme, const Part *parts, int n)
{
    int ref_x = 0, ref_y = 0;
    for (int i = 0; i < theme->shot_n; i++) if (theme->shot_group[i].kind == theme->shot_kind) { ref_x = theme->shot_group[i].x; ref_y = theme->shot_group[i].y; break; }
    int best = -1, bd = 0;
    for (int i = 0; i < n; i++) {
        if (parts[i].kind != theme->shot_kind) continue;
        int dd = abs(parts[i].x - ref_x) + abs(parts[i].y - ref_y);
        if (best < 0 || dd < bd) { best = i; bd = dd; }
    }
    return parts[best < 0 ? 0 : best];
}

/* fx/pinballfx.c's colors (COLOR_SLOTS) for this theme. */
static void c_colors(const Theme *theme, uint32_t *c)
{
    const Look *lk = &theme->look;
    uint32_t flipper = lk->flipper, glow = lk->glow;
    c[FLIP_BODY] = flipper; c[FLIP_TOP] = lighter(flipper, 0.3); c[FLIP_SHINE] = lighter(glow, 0.3);
    c[FLIP_PIVOT] = darker(flipper, 0.35); c[BUMP_FLASH] = lighter(lk->bumper, 0.25); c[BUMP_CORE] = glow;
    c[HIT_RING] = glow; c[PAD_FLASH] = lighter(lk->pad, 0.7); c[SPIN_BODY] = darker(lk->spinner, 0.5);
    c[SPIN_BLADE] = lighter(lk->spinner, 0.55); c[LIT_RING] = glow; c[AIM_ON] = lighter(glow, 0.2);
    c[AIM_OFF] = darker(glow, 0.45); c[FX_HEAD] = lk->fx_head; c[FX_TAIL] = lk->fx_tail; c[GATE] = glow;
    c[BANK_DOWN] = darker(lk->target, 0.2);
}

#define CAB_W 556
static kimg cab;                  /* (the cabinet: kept for its theme, as pinball.py's lru_cache) */
static int cab_theme = -1;
static const kimg *cabinet(int ti)
{
    if (cab_theme == ti && cab.px) return &cab;
    const Theme *theme = &THEMES[ti];
    if (!cab.px) cab = k_new(CAB_W, H);
    if (!cab.px) return &cab;
    cab_theme = ti;
    kimg *d = &cab;
    uint32_t felt = theme->felt, trim = theme->trim;
    k_fill(d, INK);
    rrect(d, 9, 8, 552, 472, 27, 0x111822, 0x795040, 2);
    rrect(d, 12, 10, 549, 467, 24, trim, 0xd79a68, 2);
    rrect(d, 17, 14, 544, 462, 20, NONE, 0xf0c487, 1);
    rrect(d, 21, 18, 540, 457, 17, 0x272230, 0x7a4d45, 2);

    /* the playfield, through its outline: lit from the back, the printed art on it */
    const float outline[16] = { 25, 72, 72, 23, 443, 23, 544, 89, 544, 443, 515, 458, 55, 458, 25, 420 };
    kimg surface = k_new_layer(CAB_W, H), mask = k_new_mask(CAB_W, H);
    if (surface.px && mask.a) {
        for (int y = 0; y < H; y++) {
            double light = 1.44 - 0.76 * y / H;
            line(&surface, 0, y, CAB_W - 1, y, 1, k_rgb((int)(k_r(felt) * light), (int)(k_g(felt) * light), (int)(k_b(felt) * light)));
        }
        /* The printed back of the field establishes the theme before assembly. Keep the lower half quiet so the chrome
           ball reads against it. */
        theme->art(&surface);
        k_poly(&mask, outline, 8, 255);
        memcpy(surface.a, mask.a, (size_t)CAB_W * H);
        k_paste_layer(d, &surface, 0, 0);
    }
    k_free(&surface); k_free(&mask);

    const float AP1[10] = { 26, 332, 217, 395, 166, 451, 52, 448, 26, 416 }, AP2[8] = { 497, 328, 351, 395, 395, 451, 487, 448 };
    polygon(d, AP1, 5, 0x262738, 0x6a5863, 2); polygon(d, AP2, 4, 0x262738, 0x6a5863, 2);
    for (int s = 0; s < 2; s++) {
        int side = s ? -1 : 1, pivot = s ? 351 : 217;
        for (int offset = 0; offset <= 16; offset += 8) {
            float p[6] = { pivot - side * 139, 387 + offset, pivot - side * 43, 412 + offset, pivot - side * 57, 441 + offset / 3 };
            lines(d, p, 3, 2, offset == 0 ? 0xbb855e : 0x705053, false);
        }
    }
    rrect(d, 504, 131, 537, 449, 12, 0x101e27, 0x887166, 2);
    rrect(d, 509, 136, 533, 445, 9, 0x2a4249, 0x4f6268, 1);
    line(d, 513, 149, 513, 429, 2, 0x6e8381);
    line(d, 529, 149, 529, 429, 2, 0x18282d);
    for (int y = 169; y <= 197; y += 14) { float p[6] = { 516, y + 3, 521, y, 526, y + 3 }; lines(d, p, 3, 2, TEAL, false); }
    for (int y = 421; y < 442; y += 4) line(d, 516, y, 526, y, 2, 0xca9a6c);

    for (int i = 0; i < 10; i++) { const float *c = RAILS[i]; rail(d, c[0] + 2, c[1] + 4, c[2] + 2, c[3] + 4, 7, 0x151c26); }
    for (int i = 0; i < 10; i++) {
        const float *c = RAILS[i];
        rail(d, c[0], c[1], c[2], c[3], 5, 0x9c6954);
        line(d, c[0], c[1] - 2, c[2], c[3] - 2, 3, 0xe6b581);
        line(d, c[0], c[1] - 3, c[2], c[3] - 3, 1, 0xffdbac);
    }
    const int SC[7][2] = { { 25, 72 }, { 72, 23 }, { 443, 23 }, { 544, 89 }, { 25, 331 }, { 497, 328 }, { 497, 137 } };
    for (int i = 0; i < 7; i++) screw(d, SC[i][0], SC[i][1]);

    const float DR[8] = { 271, 422, 296, 422, 306, 455, 260, 455 };
    polygon(d, DR, 4, 0x101823, 0x66505c, 1);
    k_arc(d, 260, 410, 305, 444, 295, 245, 0xbd8e68, 2);
    line(d, 253, 451, 313, 451, 3, 0x4d3441);
    return &cab;
}

static int insert_gap(int kind) { return kind == BUMPER ? 25 : kind == TARGETS ? 19 : kind == SPINNER ? 21 : 13; }

/* Lit arrows on the playfield pointing up at the featured shot (drawn under the parts). */
static void shot_insert(kimg *d, const Theme *theme, const Part *part)
{
    float x = part->x, y = part->y;
    if (part->kind == RAMP) { float r[7]; raised_ramp(part->x, part->y, part->dir, r); x = r[0]; y = r[1]; }
    if (part->kind == TARGETS) {
        int c[3][2]; target_centers(part->x, part->y, part->dir, c);
        int x0 = c[0][0], x1 = c[0][0], y0 = c[0][1], y1 = c[0][1];
        for (int i = 1; i < 3; i++) {
            if (c[i][0] < x0) x0 = c[i][0];
            if (c[i][0] > x1) x1 = c[i][0];
            if (c[i][1] < y0) y0 = c[i][1];
            if (c[i][1] > y1) y1 = c[i][1];
        }
        rrect(d, x0 - 13, y0 - 13, x1 + 13, y1 + 15, 8, darker(theme->look.glow, 0.62), NONE, 1);
    }
    uint32_t glow = theme->look.glow;
    float top = y + insert_gap(part->kind);
    for (int k = 0; k < 3; k++) {
        float cy = top + 11 * k, p[12] = { x, cy, x + 9, cy + 9, x + 5, cy + 9, x, cy + 4, x - 5, cy + 9, x - 9, cy + 9 };
        k_poly(d, p, 6, mix(glow, theme->felt, 0.25 + 0.25 * k));
    }
}

static void board_picture(kimg *d, int ti, const Part *parts, int n, const Part *shot)
{
    const Theme *theme = &THEMES[ti];
    const kimg *c = cabinet(ti);
    if (c->px) k_paste(d, c, 0, 0);
    bool has_shot = false;
    for (int i = 0; i < n; i++) if (shot && !memcmp(&parts[i], shot, sizeof *shot)) has_shot = true;
    if (has_shot) shot_insert(d, theme, shot);
    int letter = 0, wl = (int)strlen(theme->word);
    for (int ramps = 0; ramps < 2; ramps++)               /* (the raised ramps last: over the rest) */
        for (int i = 0; i < n; i++) {
            const Part *part = &parts[i];
            if ((part->kind == RAMP) != ramps) continue;
            part_picture(d, part, &theme->look);
            if (part->kind == PAD && wl && letter < wl) {
                disk(d, part->x, part->y, 12, darker(theme->look.pad, 0.25));
                char s[2] = { theme->word[letter++], 0 };
                text(d, part->x, part->y, s, 17, true, WHITE, "mm");
            }
        }
}

static const int SEGMENTS[7][4] = {
    { 4, 0, 17, 0 }, { 20, 3, 20, 16 }, { 20, 22, 20, 35 },
    { 4, 38, 17, 38 }, { 1, 22, 1, 35 }, { 1, 3, 1, 16 }, { 4, 19, 17, 19 },
};
static const char *const DIGITS[10] = { "012345", "12", "01346", "01236", "1256", "02356", "023456", "012", "0123456", "012356" };

static void time_display(kimg *d, const ktm *clock)
{
    int hour = clock->hour % 12 ? clock->hour % 12 : 12;
    char digits[8]; snprintf(digits, sizeof digits, "%2d%02d", hour, clock->min);
    const int XS[4] = { 47, 74, 116, 143 };
    for (int k = 0; k < 4; k++) {
        int x = XS[k], y = 182;
        const char *lit = digits[k] != ' ' ? DIGITS[digits[k] - '0'] : "";
        for (int j = 0; j < 7; j++) {
            const int *s = SEGMENTS[j];
            bool on = strchr(lit, '0' + j) != NULL;
            rail(d, x + s[0], y + s[1], x + s[2], y + s[3], 2, on ? 0xffbd69 : 0x432d29);
            if (on) line(d, x + s[0], y + s[1], x + s[2], y + s[3], 1, 0xffdfa2);
        }
    }
    disk(d, 104, 194, 2, 0xffbd69); disk(d, 104, 209, 2, 0xffbd69);
    text(d, 203, 216, clock->hour < 12 ? "AM" : "PM", 13, true, GOLD, "rs");
}

/* ---- the app */
static kimg screen;
static int theme_i = -1;
static Part parts[MAXPARTS]; static int nparts;
static float launches[BALLS_PER_TABLE][2];
static Part shot;
static int replay_frames, balls, installed;
static float replay_time, replay_duration, wait_, elapsed, still, hold;
static bool replaying, active;
static int panel_key[10]; static bool panel_ok;
static volatile int quit_;
void pinball_stop(void) { quit_ = 1; }

static void set_physics(int ti, const Part *ps, int n)
{
    const Theme *theme = &THEMES[ti];
    pfx_table();
    pfx_theme(theme->goal);
    uint32_t c[NSLOTS]; c_colors(theme, c);
    for (int slot = 0; slot < NSLOTS; slot++) pfx_color(slot, (int)c[slot]);
    pfx_effect(theme->effect);
    for (int i = 0; i < 10; i++) mfx_seg(RAILS[i][0], RAILS[i][1], RAILS[i][2], RAILS[i][3], 5, 0.8f);
    for (int i = 0; i < 2; i++) pfx_flipper(i, PIVOTS[i][0], PIVOTS[i][1]);
    for (int i = 0; i < n; i++) {
        const Part *p = &ps[i];
        if (p->kind == BUMPER) pfx_pin(p->x, p->y, BUMP_RADIUS, 1.48f, 100);
        else if (p->kind == TARGETS) {
            int cs[3][2]; target_centers(p->x, p->y, p->dir, cs);
            for (int k = 0; k < 3; k++) pfx_pin(cs[k][0], cs[k][1], 7, 1.05f, 200);
        } else if (p->kind == PAD || p->kind == SPINNER) pfx_rollover(p->x, p->y, p->kind == SPINNER);
        else if (p->kind == RAMP) { float r[7]; raised_ramp(p->x, p->y, p->dir, r); pfx_ramp(r[0], r[1], r[2], r[3], r[4], r[5], r[6]); }
        else if (p->kind == SLING) {
            float s[6]; slingshot(p->x, p->y, p->dir, s);
            mfx_seg(s[0], s[1], s[2], s[3], 3, 0.76f);
            pfx_sling(s[2], s[3], s[4], s[5]);
            mfx_seg(s[4], s[5], s[0], s[1], 3, 0.76f);
        } else { float g[4]; guide_rail(p->x, p->y, p->dir, g); mfx_seg(g[0], g[1], g[2], g[3], RAMP_RADIUS, 0.8f); }
    }
    /* Select the shot from its signature group, even if another group uses the same part. */
    Part f = featured(theme, ps, n);
    float x = f.x, y = f.y;
    if (f.kind == RAMP) { float r[7]; raised_ramp(f.x, f.y, f.dir, r); x = r[0]; y = r[1]; }
    pfx_aim(x, y);
    if (theme->goal == BANK) pfx_bank(x, y);
}

static void draw_board(void)
{
    kimg d = k_sub(&screen, 0, 0, CAB_W, H);
    board_picture(&d, theme_i, parts, installed, &shot);
    kfx_dirty(0, 0, CAB_W, H);
}

static int popcount(int v) { int n = 0; for (; v; v &= v - 1) n++; return n; }

static bool next_table(void)
{
    int best[6] = { -1 }, best_theme = -1, best_n = 0; Part best_parts[MAXPARTS]; float best_launches[BALLS_PER_TABLE][2];
    ktm lt; k_local(k_wall(), &lt);
    double t0 = (kp_mono() * 1000);
    int tries = 0;
    for (; tries < 6; tries++) {
        Part ps[MAXPARTS];
        int ti = make_table(theme_i, lt.mon, ps), n = 15;
        if (ti < 0) return false;
        float ls[BALLS_PER_TABLE][2];
        for (int b = 0; b < BALLS_PER_TABLE; b++) { ls[b][0] = (float)k_uniform(&R, 755, 860); ls[b][1] = (float)k_randint(&R, 1, 4); }
        set_physics(ti, ps, n);
        int drains = 0;
        for (int b = 0; b < BALLS_PER_TABLE; b++) drains += pfx_test_ball(ls[b][0], (int)ls[b][1], PHYSICS_HZ, MAX_BALL_TIME);
        int rank[6] = { drains, pfx_jackpot(), popcount(pfx_letters()), pfx_shot_made() != 0, pfx_rides() != 0, pfx_flips() != 0 };
        bool better = best_theme < 0;
        for (int k = 0; !better && k < 6; k++) { if (rank[k] != best[k]) { better = rank[k] > best[k]; break; } }
        if (better) { memcpy(best, rank, sizeof rank); best_theme = ti; best_n = n; memcpy(best_parts, ps, sizeof ps); memcpy(best_launches, ls, sizeof ls); }
        bool all = true; for (int k = 0; k < 6; k++) if (!rank[k]) all = false;
        if (all && drains == BALLS_PER_TABLE) break;
    }
    double t1 = (kp_mono() * 1000);
    theme_i = best_theme; nparts = best_n; memcpy(parts, best_parts, sizeof parts); memcpy(launches, best_launches, sizeof launches);
    shot = featured(&THEMES[theme_i], parts, nparts);
    for (int b = 0; b < BALLS_PER_TABLE; b++) {
        set_physics(theme_i, parts, nparts);
        replay_frames = pfx_capture(launches[b][0], (int)launches[b][1]);
        if (pfx_flips()) break;
    }
    printf("pinball: %s (of %d tables tried: %.0f ms; the replay: %.0f ms)\n", THEMES[theme_i].name, tries < 6 ? tries + 1 : 6, t1 - t0, (kp_mono() * 1000) - t1);
    replay_time = 0; replaying = false;
    set_physics(theme_i, parts, nparts);
    balls = 0; active = false; wait_ = BUILD_INTERVAL; installed = 0;
    pfx_ball(0, 0);
    draw_board();
    panel_ok = false;
    return true;
}

static void advance(float dt)
{
    if (replaying) {
        replay_time += dt;
        if (replay_time < replay_duration) return;
        replaying = false;
    }
    float physics_dt = dt * PLAYBACK_RATE;
    pfx_step(physics_dt);
    if (!active) {
        wait_ -= dt;
        if (wait_ > 0) return;
        if (installed < nparts) {
            installed++;
            wait_ += BUILD_INTERVAL;
            draw_board();
            if (installed == nparts && replay_frames) { replaying = true; replay_duration = replay_frames / (FPS * PLAYBACK_RATE); }
            return;
        }
        if (balls == BALLS_PER_TABLE) { next_table(); return; }
        balls++;
        active = true;
        elapsed = still = 0;
        pfx_ball(launches[balls - 1][0], (int)launches[balls - 1][1]);
        return;
    }
    elapsed += physics_dt;
    still = mfx_get(0, 3) < 23 ? still + physics_dt : 0;
    if (mfx_get(0, 2) != 0 || still >= 1.5f || elapsed >= MAX_BALL_TIME) {
        active = false;
        wait_ = balls == BALLS_PER_TABLE ? 2.5f : 1.3f;
        pfx_ball(0, 0);
    }
}

static void show_page(void) { kfx_show(0, 0, 0, 0); kfx_forget(); kp_present(); }
static void settings(void)
{
    k_settings(&screen, show_page, NULL, 0, 0xffcf75, 0x151628);
    draw_board();
    panel_ok = false;
    kfx_show(0, 0, 0, 0); kfx_forget();
}

static void draw_panel(void)
{
    ktm clock; k_local(k_wall(), &clock);
    int letters = pfx_letters(), jackpot = pfx_jackpot(), goal = pfx_goal();
    const Theme *theme = &THEMES[theme_i];
    int key[10] = { replaying, goal, clock.hour, clock.min, letters, jackpot, balls, active, installed, theme_i };
    if (panel_ok && !memcmp(key, panel_key, sizeof key)) return;
    memcpy(panel_key, key, sizeof key); panel_ok = true;
    kimg img = k_sub(&screen, CAB_W, 0, W - CAB_W, H), *d = &img;
    k_fill(d, INK);
    #define label(x, y, s, size, fill, bold, anchor) text(d, x, y, s, size, bold, fill, anchor)
    rrect(d, 10, 10, 231, 467, 23, 0x342937, 0x9a6b55, 2);
    rrect(d, 15, 15, 226, 462, 18, PANEL, 0x573e49, 2);
    rrect(d, 24, 24, 217, 122, 10, lighter(theme->trim, 0.12), 0xd5966b, 2);
    line(d, 32, 29, 209, 29, 1, 0xf1b882);
    label(120, 51, "Pinball", 34, darker(theme->trim, 0.4), true, "mm");
    label(120, 48, "Pinball", 34, 0xffe2a5, true, "mm");
    line(d, 49, 79, 191, 79, 1, 0xb87262);
    label(120, 99, theme->name, strlen(theme->name) < 14 ? 20 : 18, WHITE, true, "mm");
    rrect(d, 24, 134, 217, 237, 9, 0x3c2b34, 0x946350, 2);
    rrect(d, 30, 140, 211, 231, 6, 0x211a22, 0x120f17, 2);
    label(42, 153, "Local time", 16, GOLD, false, "lt");
    time_display(d, &clock);
    line(d, 31, 283, 210, 283, 1, 0x6b4f57);
    char s[96];
    if (theme->goal == BANK) { snprintf(s, sizeof s, "%s  %d/3", theme->counter, goal); label(120, 260, s, 18, GOLD, true, "mm"); }
    else if (theme->goal == SHOWER) { snprintf(s, sizeof s, "%s  %d", theme->counter, goal); label(120, 260, s, 18, GOLD, true, "mm"); }
    for (int i = 0; theme->word[i]; i++) {
        int x = 43 + 44 * i; bool lit = letters & (1 << i);
        rrect(d, x - 11, 245, x + 21, 275, 5, lit ? 0x935c38 : 0x253a40, NONE, 1);
        char l[2] = { theme->word[i], 0 };
        label(x + 5, 260, l, 20, lit ? GOLD : MUTED, true, "mm");
    }
    label(31, 303, "Balls", 17, MUTED, false, "lt");
    for (int i = 0; i < BALLS_PER_TABLE; i++) {
        int x = 109 + i * 32; bool live = active && i == balls - 1;
        disk(d, x, 311, 11, 0x181a24);
        disk(d, x, 310, 9, 0xb77659);
        disk(d, x, 310, 7, live ? GOLD : i >= balls ? 0x4c535b : 0x302830);
        if (live || i >= balls) disk(d, x - 2, 308, 2, live ? 0xfff0c3 : 0x9bb0aa);
    }
    if (installed < nparts) {
        label(31, 350, "Building table", 17, WHITE, true, "lt");
        if (installed) label(31, 377, KIND_NAME[parts[installed - 1].kind], 16, MUTED, false, "lt");
    } else if (replaying) label(31, 350, "Shot replay", 17, GOLD, true, "lt");
    else if (!active) label(31, 350, balls == BALLS_PER_TABLE ? "Changing tables" : "Launching next ball", 17, WHITE, false, "lt");
    if (active) {
        static const char *const LOCKS[3] = { "Locking ball", "Ramp releases lock", "Multiball awarded!" };
        const char *message;
        if (theme->goal == BANK) message = goal == 3 ? "Bank cleared!" : theme->task;
        else if (theme->goal == SHOWER) { snprintf(s, sizeof s, theme->task, 5 - goal % 5); message = s; }
        else if (theme->goal == LOCK && goal) message = LOCKS[(goal - 1) % 3];
        else if (letters == 15) message = jackpot ? "Jackpot collected!" : theme->shot_name;
        else message = "Light all four letters";
        label(31, 350, message, 16, GOLD, false, "lt");
    }
    label(120, 446, "Hold for Settings", 15, MUTED, false, "mm");
    #undef label
    kfx_dirty(CAB_W, 0, W - CAB_W, H);
}

static void step(float dt)
{
    advance(dt);
    draw_panel();
    kfx_clear();
    if (replaying) pfx_replay((int)(replay_frames * replay_time / replay_duration));
    else pfx_draw(!active && balls < BALLS_PER_TABLE);
    if (hold > 0) { kfx_group(); kfx_line(585, 459, 585 + hold * 181, 459, 2, 0xffcf75); }
    kfx_frame();
}

static void draw_hold(float fraction) { hold = fraction; }

int pinball_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    if (kfx_open((e = getenv("PINBALL_FB")) && *e ? e : "/dev/fb0") != 0) { printf("pinball: couldn't open the screen\n"); return 1; }
    kfx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    screen = kfx_screen();
    if (!next_table()) {
        printf("pinball: APP_THEME: no theme %s (have:", getenv("APP_THEME"));
        for (int i = 0; i < NTHEMES; i++) printf("%s %s", i ? "," : "", THEMES[i].name);
        printf(")\n");
        return 1;
    }
    kfx_show(0, 0, 0, 0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
