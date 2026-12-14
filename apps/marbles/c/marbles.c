/*
 * Marble run in C: marbles.py on the kit (kit/), the app on the frame (and a microcontroller's). The physics and the
 * marbles are the same fx/marblefx.c; this is the board, the tracks (made, tested, used, slid in and out), the top of
 * the screen. Its functions are marbles.py's, under the same names, in the same order.
 *
 * Not the same as marbles.py: its own random numbers (krng), so other tracks; pictures drawn twice the size are halved
 * by 2x2 averages (Pillow's LANCZOS: sharper).
 * Environment as marbles.py's: MARBLE_FB (the screen), APP_SIM, APP_NOW, APP_SEED, APP_DATA.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"
#include "kfx.h"

/* fx/marblefx.c */
void mfx_seg(float x0, float y0, float x1, float y1, float th, float e);
int mfx_pin(float x, float y, float r, float e);
void mfx_lift(float x, float bot, float top, float v, float rel_x, float rel_y, float enter_x, float enter_y);
void mfx_lift_on(int on);
void mfx_marbles(int n);
void mfx_marble(int i, float x, float y, float r, uint32_t rgb, int state);
float mfx_get(int i, int what);
float mfx_pin_hit(int id);
void mfx_step(float dt, int sub);
float mfx_test(float x, float y);
int mfx_laps(void);
void mfx_clear(void);
void mfx_draw(void);
float mfx_time(void);

#define W KIT_W
#define H KIT_H
#define FPS 25
#define SUBSTEPS 6
#define RADIUS 9.0f                                      /* a marble's radius */
#define LEFT_WALL 22.0f                                  /* the walls the marbles drop down beside */
#define RIGHT_WALL 746.0f
static const int LIFT[4] = { 752, 778, 52, 460 };        /* the lift's tube: x0, x1, top, bottom */
#define TOP_Y 92.0f                                      /* the first ramp's start */
#define LAST_Y 392.0f                                    /* the last level must end above this */
#define TRACK_TOP 40                                     /* top of the artwork that slides with the track */
static const float TROUGH[2][2] = { { 24, 424 }, { 744, 456 } };
static const int HEAD[4] = { 10, 6, 400, 90 };
static const int CARD[4] = { 408, 6, 744, 82 };          /* (3 lines of text fit: the first ramp starts just below) */
static const int HOLD_BAR[4] = { 18, 84, 178, 87 };
#define WOOD 0xc48c54u
#define WOOD_HI 0xe2b67cu
#define WOOD_LO 0x845832u
#define BRASS 0xd6aa3cu
#define BRASS_HI 0xfade82u
#define ORANGE 0xf09632u
#define ORANGE_TEXT 0x1e1004u
static const char *const EVERY_KEYS[3] = { "3", "5", "10" };
static const int EVERY_SECS[3] = { 180, 300, 600 };
static const char *const EVERY_LABELS[3] = { "Every 3 minutes", "Every 5 minutes", "Every 10 minutes" };
static const uint32_t COLOURS[14] = { 0xdc2828, 0x2864dc, 0x28aa46, 0xfac81e, 0x963cc8, 0xfa7814, 0x14aaaa,
                                      0xf064aa, 0xf0f0f0, 0x3c3c46, 0x8cd23c, 0x643c1e, 0x5ac8f0, 0xc81e6e };
#define NMARBLES 14
static const char *const FACTS[] = {
    "A marble rolling downhill turns its height into speed. The higher it starts, the faster it can go.",
    "Gravity pulls everything down at the same rate: a heavy marble and a light one fall side by side.",
    "Marbles used to be made of clay or stone. Glass marbles came later, and the swirls are coloured glass twisted in.",
    "When one marble hits another head-on, the first can stop dead and the second rolls off at its speed.",
    "The lift is an Archimedes screw: a twisting screw that pushes things up a tube as it turns. It was invented over 2,000 years ago.",
    "A marble on a bumpy ramp hops: its speed carries it up and over the bump, and it flies a little.",
    "Friction slows things down. Without it a marble would roll for ever.",
    "Some marble machines are as big as a room, with thousands of marbles going round at once.",
    "A staircase slows a marble down: every step takes some of its speed away.",
};
#define NFACTS ((int)(sizeof FACTS / sizeof FACTS[0]))

static uint32_t mix(uint32_t c, uint32_t d, float k)
{
    return k_rgb((int)(k_r(c) + (k_r(d) - k_r(c)) * k), (int)(k_g(c) + (k_g(d) - k_g(c)) * k), (int)(k_b(c) + (k_b(d) - k_b(c)) * k));
}

/* ---------------------------------------------------------------- tracks */
enum { P_RAIL, P_WALL, P_BUMP, P_BELL };
enum { K_RAMP, K_BUMPS, K_STEPS, K_JUMP };
typedef struct { int kind; float a, b, c, d; } Part;     /* rail, wall: x0, y0, x1, y1; bump, bell: x, y, r */
#define MAXPARTS 64
typedef struct { Part p[MAXPARTS]; int n; int kinds[8], nkinds; } Track;

static krng R;
static double uni(double a, double b) { return k_uniform(&R, a, b); }
static void add(Track *t, int kind, float a, float b, float c, float d) { if (t->n < MAXPARTS) t->p[t->n++] = (Part){ kind, a, b, c, d }; }

/* A machine: levels down the board, left and right in turn, each a kind of piece; the drops between them beside the
   walls, some with bells in. */
static void make_track(Track *t)
{
    static const int N[3] = { 4, 4, 5 };
    t->n = 0; t->nkinds = 0;
    int n = N[k_randrange(&R, 0, 3)];
    const float drop = 28.0f, share = (LAST_Y - TOP_Y) / n - drop;   /* (each level's own fall) */
    float y = TOP_Y; int d = -1;
    for (int i = 0; i < n; i++) {
        int kind = i ? k_randrange(&R, 0, 4) : k_randrange(&R, 0, 2);
        float xs = d < 0 ? RIGHT_WALL : LEFT_WALL, xe = d < 0 ? 66.0f : 702.0f, span = fabsf(xe - xs), ye;
        if (kind == K_STEPS) {
            int k = (int)(share / 11); k = k < 3 ? 3 : k > 6 ? 6 : k;
            float fall = share / k, run = span / k, tilt = fminf(fall * 0.8f, run * 0.045f);   /* (each step tilted a little, so a marble keeps rolling) */
            for (int j = 0; j < k; j++) { float x0 = xs + d * j * run, x1 = x0 + d * run, y0 = y + j * fall; add(t, P_RAIL, x0, y0, x1, y0 + tilt); }
            ye = y + share;
        } else if (kind == K_JUMP) {
            float g0 = (float)uni(0.45, 0.6), gap = (float)uni(34, 48), slope = (share - 14) / (span - gap);
            float xm = xs + d * span * g0, ym = y + fabsf(xm - xs) * slope;
            add(t, P_RAIL, xs, y, xm, ym);
            float x2 = xm + d * gap, y2 = ym + 14;
            ye = y2 + fabsf(xe - x2) * slope;
            add(t, P_RAIL, x2, y2, xe, ye);
        } else {
            ye = y + share;
            add(t, P_RAIL, xs, y, xe, ye);
            if (kind == K_BUMPS) {
                int nb = k_randrange(&R, 2, 4);
                for (int k = 0; k < nb; k++) {
                    float tt = 0.3f + k * 0.22f + (float)uni(-0.03, 0.03), bx = xs + (xe - xs) * tt, by = y + (ye - y) * tt;
                    add(t, P_BUMP, bx, by - 1.5f, 4.0f, 0);
                }
            }
        }
        t->kinds[t->nkinds++] = kind;
        /* the end: a wall the marble hits, down beside the drop to the next level (or the trough) */
        float wx = d < 0 ? LEFT_WALL : RIGHT_WALL;
        add(t, P_WALL, wx, ye - 46, wx, i < n - 1 ? ye + drop + 2 : TROUGH[0][1] + 6);
        if (k_random(&R) < 0.6) add(t, P_BELL, wx + (d < 0 ? 8.5f : -8.5f), ye - 9, 5.0f, 0);   /* (a bell on the wall, where a marble off the end hits it) */
        y = ye + drop; d = -d;
    }
}

/* ---------------------------------------------------------------- the app */
static kconf conf;
static kimg screen, bgpic;                       /* (the pegboard not kept: drawn again into bgpic when it's wanted) */
static Track track, next_t;
static int track_no;
enum { RUN, DRAIN, OUT, IN };
static int phase; static double phase_at;
static bool shown_ok; static int shown_key[6];
static int fact_i, fact_no; static double fact_at;
static kshuffle facts;
static float screw;
static struct { int pid; float x, y; } bells[16]; static int nbells;
static khold hold;
static volatile int quit_;
void marbles_stop(void) { quit_ = 1; }

static int every_i(void) { const char *v = k_conf_get(&conf, "EVERY", "5"); for (int i = 0; i < 3; i++) if (!strcmp(v, EVERY_KEYS[i])) return i; return 1; }
static bool facts_on(void) { return strcmp(k_conf_get(&conf, "FACTS", "1"), "0") != 0; }

/* the parts that are always there: the trough, its ends, the guard at the top of the lift */
static void fixed(Track *t)
{
    t->n = 0;
    float x0 = TROUGH[0][0], y0 = TROUGH[0][1], x1 = TROUGH[1][0], y1 = TROUGH[1][1];
    add(t, P_RAIL, x0, y0, x1, y1); add(t, P_WALL, x0, y0 - 60, x0, y0 + 4); add(t, P_WALL, x1, y1 - 46, x1, y1 + 4);
    add(t, P_WALL, RIGHT_WALL, 58, RIGHT_WALL, TOP_Y + 2);
}

static void load_colliders(const Track *parts)
{
    mfx_clear();
    nbells = 0;
    Track f; fixed(&f);
    for (int k = 0; k < 2; k++) {
        const Track *t = k ? parts : &f;
        if (!t) continue;
        for (int i = 0; i < t->n; i++) {
            const Part *p = &t->p[i];
            if (p->kind == P_RAIL || p->kind == P_WALL) mfx_seg(p->a, p->b, p->c, p->d, 3.5f, p->kind == P_RAIL ? 0.2f : 0.35f);
            else if (p->kind == P_BUMP) mfx_pin(p->a, p->b, p->c, 0.35f);
            else if (nbells < 16) { bells[nbells].pid = mfx_pin(p->a, p->b, p->c, 0.55f); bells[nbells].x = p->a; bells[nbells].y = p->b; nbells++; }
        }
    }
}

/* a new machine, tested: the first of up to 12 tries a marble gets down in good time */
static void new_track(void)
{
    for (int i = 0; i < 12; i++) {
        make_track(&next_t);
        load_colliders(&next_t);
        float secs = mfx_test(40.0f, TROUGH[0][1] - 20);
        if (4 < secs && secs < 32) return;
    }
    next_t.n = 0; next_t.nkinds = 0;                          /* (all plain ramps: always works) */
    float y = TOP_Y; int d = -1;
    for (int i = 0; i < 4; i++) {
        float xs = d < 0 ? RIGHT_WALL : LEFT_WALL, xe = d < 0 ? 66.0f : 702.0f, ye = y + fabsf(xe - xs) * 0.06f;
        add(&next_t, P_RAIL, xs, y, xe, ye);
        float wx = d < 0 ? LEFT_WALL : RIGHT_WALL; add(&next_t, P_WALL, wx, ye - 46, wx, ye + 4);
        next_t.kinds[next_t.nkinds++] = K_RAMP;
        y = ye + 36; d = -d;
    }
}

/* ---- pictures */
static void draw_parts(kimg *d, const Track *t, int top)  /* (into a 2x picture, from logical row top) */
{
    for (int i = 0; i < t->n; i++) {
        const Part *p = &t->p[i];
        if (p->kind == P_RAIL || p->kind == P_WALL) {
            float x0 = p->a * 2, y0 = (p->b - top) * 2, x1 = p->c * 2, y1 = (p->d - top) * 2;
            if (p->kind == P_RAIL) {                          /* (a post under a rail's ends, for the look) */
                float e[2][2] = { { x0, y0 }, { x1, y1 } };
                for (int k = 0; k < 2; k++) { float xy[4] = { e[k][0], e[k][1] + 8, e[k][0], e[k][1] + 52 }; k_line(d, xy, 2, 6, 0xa0784c); }
            }
            float a[4] = { x0, y0 + 3, x1, y1 + 3 }; k_line(d, a, 2, 16, WOOD_LO);
            float b[4] = { x0, y0, x1, y1 }; k_line(d, b, 2, 14, WOOD);
            float c[4] = { x0, y0 - 5, x1, y1 - 5 }; k_line(d, c, 2, 4, WOOD_HI);
        } else if (p->kind == P_BUMP) {
            float x = p->a * 2, y = (p->b - top) * 2, r = p->c * 2;
            k_ellipse(d, x - r, y - r, x + r, y + r, WOOD_LO);
            k_ellipse(d, x - r + 3, y - r + 2, x + r - 4, y + r - 6, WOOD_HI);
        } else {
            float x = p->a * 2, y = (p->b - top) * 2, r = p->c * 2;
            float xy[4] = { x, y - r - 12, x, y - r }; k_line(d, xy, 2, 4, 0x786e5a);
            k_ellipse(d, x - r - 4, y - r - 4, x + r + 4, y + r + 4, 0x967428);
            k_ellipse(d, x - r, y - r, x + r, y + r, BRASS); k_ellipse(d, x - r * 0.6f, y - r * 0.7f, x, y - r * 0.1f, BRASS_HI);
        }
    }
}

/* the pegboard, the trough, the lift's tube */
static void board_draw(kimg *big, void *ctx)
{
    (void)ctx;
    k_fill(big, 0xd6be96);
    for (int y = 0; y < H; y += 4) { float xy[4] = { 0, y * 2.0f, W * 2, y * 2.0f }; k_line(big, xy, 2, 2, mix(0xdec8a2, 0xc4aa82, (float)y / H)); }
    for (int y = 14; y < H; y += 28) for (int x = 14 + (y / 28 % 2) * 14; x < W; x += 28) k_ellipse(big, x * 2 - 4, y * 2 - 4, x * 2 + 4, y * 2 + 4, 0xaa926c);
    Track f; fixed(&f); draw_parts(big, &f, 0);
    float x0 = LIFT[0] * 2, x1 = LIFT[1] * 2, t = LIFT[2] * 2, b = LIFT[3] * 2;
    k_rrect(big, x0 - 6, t - 12, x1 + 6, b + 8, 20, 0x6e8092);            /* (its outline, 4 px) */
    k_rrect(big, x0 - 2, t - 8, x1 + 2, b + 4, 16, 0x96aaba);
    k_rrect(big, x0, t, x1, b, 16, 0xcee2ee);
    float xy[4] = { x0 + 8, t + 16, x0 + 8, b - 16 }; k_line(big, xy, 2, 4, 0xfafcff);
    k_rect(big, x0 - 16, b + 4, x1 + 16, H * 2, 0x6e6e74);
    float pg[8] = { x0 - 4, t + 12, x0 - 4, t + 60, RIGHT_WALL * 2 - 4, 168, RIGHT_WALL * 2 - 4, 132 };
    k_poly(big, pg, 4, 0x96aaba);
}
static void board_picture(kimg *dst) { if (!k_draw_half(dst, board_draw, NULL)) k_fill(dst, 0xd6be96); }

static void track_draw(kimg *big, void *t) { draw_parts(big, (const Track *)t, TRACK_TOP); }
static kimg track_layer(const Track *t)
{
    int w = (int)RIGHT_WALL + 8, h = (int)LAST_Y + 70 - TRACK_TOP;
    kimg img = k_new_layer(w, h);
    if (img.px) k_draw_half(&img, track_draw, (void *)t);
    return img;
}

static void use_track(void)
{
    track = next_t; next_t.n = 0;
    track_no++;
    load_colliders(&track);
    kfx_sprite_free(0);                                           /* (the track that slid in: its memory first) */
    board_picture(&bgpic);
    kimg layer = track_layer(&track);
    if (layer.px) k_paste_layer(&bgpic, &layer, 0, TRACK_TOP);
    k_free(&layer);
    k_paste(&screen, &bgpic, 0, 0); kfx_dirty(0, 0, W, H); shown_ok = false;
}

/* ---- the top */
static void draw_top(void)
{
    ktm lt; k_local(k_wall(), &lt);
    double now = k_now();
    if (now - fact_at > 30) { fact_i++; fact_at = now; if (fact_i % 2) fact_no = k_shuffle_next(&facts); }
    int laps = mfx_laps();
    int key[6] = { lt.hour, lt.min, track_no, laps / 10, fact_i, phase };
    if (shown_ok && !memcmp(key, shown_key, sizeof key)) return;
    memcpy(shown_key, key, sizeof key); shown_ok = true;
    kimg img = k_sub(&screen, HEAD[0], HEAD[1], HEAD[2] - HEAD[0], HEAD[3] - HEAD[1]), pic = k_sub(&bgpic, HEAD[0], HEAD[1], img.w, img.h);
    k_paste(&img, &pic, 0, 0);
    char s[400]; snprintf(s, sizeof s, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
    k_text(&img, 6, -6, s, k_font(54, true), 0x3c2410, "la");
    snprintf(s, sizeof s, "Track no. %d  \xC2\xB7  %d trips round", track_no, laps);
    k_text(&img, 9, 60, s, k_font(13, true), 0x644224, "la");
    hold.kept = false; hold.shown = -1;
    kfx_dirty(HEAD[0], HEAD[1], img.w, img.h);
    kimg d = k_sub(&screen, CARD[0], CARD[1], CARD[2] - CARD[0], CARD[3] - CARD[1]); pic = k_sub(&bgpic, CARD[0], CARD[1], d.w, d.h);
    k_paste(&d, &pic, 0, 0);
    char head[48]; const char *body; char b[400];
    if (phase != RUN) { snprintf(head, sizeof head, "NEW TRACK"); body = "The lift stops, the marbles gather at the bottom, and the machine builds itself a new track."; }
    else if (facts_on() && fact_i % 2) { snprintf(head, sizeof head, "MARBLE FACT"); body = FACTS[fact_no]; }
    else {
        static const char *const NAMES[4] = { "a ramp", "a bumpy ramp", "a staircase", "a jump" };
        snprintf(head, sizeof head, "TRACK NO. %d", track_no);
        int n = snprintf(b, sizeof b, "Top to bottom: ");
        for (int i = 0; i < track.nkinds; i++) n += snprintf(b + n, sizeof b - (size_t)n, "%s%s", i ? ", " : "", NAMES[track.kinds[i]]);
        if (nbells) snprintf(b + n, sizeof b - (size_t)n, ", and %d bell%s to ring.", nbells, nbells == 1 ? "" : "s");
        else snprintf(b + n, sizeof b - (size_t)n, ".");
        body = b;
    }
    char lines[3][96]; const kfont *f = k_font(13, false);
    int n = k_wrap(body, f, d.w - 24, lines, 3);
    int bot = 26 + 16 * n; if (bot > d.h - 1) bot = d.h - 1;
    k_rrect_blend(&d, 0, 0, d.w - 1, bot, 10, 0x3c2410, 210);
    k_text(&d, 12, 5, head, k_font(13, true), 0xfac86e, "la");
    for (int i = 0; i < n; i++) k_text(&d, 12, 22 + i * 16, lines[i], f, 0xfaf4e8, "la");
    kfx_dirty(CARD[0], CARD[1], d.w, d.h);
}

static void draw_hold(float k)
{
    if (k_hold_bar(&screen, HOLD_BAR, k, &hold)) kfx_show(HOLD_BAR[0], HOLD_BAR[1], HOLD_BAR[2] - HOLD_BAR[0], HOLD_BAR[3] - HOLD_BAR[1]);
}

/* ---- each frame */
static void draw(void);
static void step(float dt)
{
    double now = k_now(), el = now - phase_at;
    if (phase == RUN && el > EVERY_SECS[every_i()]) {
        phase = DRAIN; phase_at = now; mfx_lift_on(0); new_track(); load_colliders(&track);
    } else if (phase == DRAIN) {
        bool gathered = true;
        for (int i = 0; i < NMARBLES; i++) if (!(mfx_get(i, 1) > 380 && mfx_get(i, 2) == 0)) gathered = false;
        if (gathered || el > 40) {
            phase = OUT; phase_at = now;
            kimg slide = track_layer(&track);
            load_colliders(NULL);
            board_picture(&bgpic); k_paste(&screen, &bgpic, 0, 0); kfx_dirty(0, 0, W, H); shown_ok = false;
            kfx_sprite_take(0, &slide);
        }
    } else if (phase == OUT && el > 1.6) {
        phase = IN; phase_at = now;
        kfx_sprite_free(0);                                       /* (the old one's memory first) */
        kimg slide = track_layer(&next_t); kfx_sprite_take(0, &slide);
    } else if (phase == IN && el > 1.8) {
        phase = RUN; phase_at = now; use_track(); mfx_lift_on(1);
    }
    mfx_step(dt, SUBSTEPS);
    screw += dt;
    draw_top();
    draw();
}

static void draw(void)
{
    double now = k_now();
    kfx_clear();
    if (phase == OUT || phase == IN) {
        float k = (float)fmin(1.0, (now - phase_at) / (phase == OUT ? 1.6 : 1.8)); k = k * k * (3 - 2 * k);
        float dx = phase == OUT ? -k * (RIGHT_WALL + 20) : (1 - k) * (W + 20);
        kfx_group(); kfx_spr(0, dx, TRACK_TOP, 0);
    }
    /* the lift's screw, turning */
    float x0 = LIFT[0], x1 = LIFT[1], t = LIFT[2], b = LIFT[3];
    kfx_group();
    float off = fmodf(screw * 70, 22), y = b - 6 - off;
    while (y > t + 4) { kfx_line(x0 + 3, y + 5, x1 - 3, y - 5, 2.2f, 0x7896b0); y -= 22; }
    mfx_draw();
    /* bells: they ring when hit (a flash and a ring going out) */
    float tnow = mfx_time();
    for (int i = 0; i < nbells; i++) {
        float age = tnow - mfx_pin_hit(bells[i].pid);
        if (age < 0.6f) {
            kfx_group(); float k = age / 0.6f;
            kfx_shade(512); kfx_alpha((int)(200 * (1 - k))); kfx_ring(bells[i].x, bells[i].y, 7 + 16 * k, 2.4f, 0xffec96);
            kfx_alpha((int)(160 * (1 - k))); kfx_dot(bells[i].x, bells[i].y, 6, 0xfffadc); kfx_alpha(256); kfx_shade(256);
        }
    }
    kfx_frame();
}

/* ---- Settings: how often a new track, facts */
static void every_label(char *b, int n) { snprintf(b, (size_t)n, "A new track: %s", EVERY_LABELS[every_i()]); }
static void every_tap(void) { k_conf_set(&conf, "marbles.conf", "EVERY", EVERY_KEYS[(every_i() + 1) % 3]); }
static void facts_label(char *b, int n) { snprintf(b, (size_t)n, "Marble facts: %s", facts_on() ? "On" : "Off"); }
static void facts_tap(void) { k_conf_set(&conf, "marbles.conf", "FACTS", facts_on() ? "0" : "1"); }
static void show_page(void) { kfx_show(0, 0, 0, 0); kfx_forget(); kp_present(); }
static void settings(void)
{
    static const koption opts[] = { { "every", every_label, every_tap }, { "facts", facts_label, facts_tap } };
    k_settings(&screen, show_page, opts, 2, ORANGE, ORANGE_TEXT);
    k_paste(&screen, &bgpic, 0, 0); kfx_show(0, 0, 0, 0); kfx_forget(); shown_ok = false;
}

int marbles_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_conf_read(&conf, "marbles.conf");
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    if (kfx_open((e = getenv("MARBLE_FB")) && *e ? e : "/dev/fb0") != 0) { printf("marbles: couldn't open the screen\n"); return 1; }
    kfx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    screen = kfx_screen();
    bgpic = k_new(W, H);
    if (!bgpic.px) { printf("marbles: no memory\n"); return 1; }
    mfx_lift(LIFT[0] + 13, LIFT[3] - 14, LIFT[2] + 18, 70, 732, 74, 712, 420);
    mfx_marbles(NMARBLES);
    for (int i = 0; i < NMARBLES; i++) mfx_marble(i, 120 + i * 40, 400 - i * 2, RADIUS, COLOURS[i], 0);
    phase = RUN; phase_at = k_now();
    hold.shown = -1;
    fact_at = k_now();
    k_shuffle_init(&facts, NFACTS, &R); fact_no = k_shuffle_next(&facts);   /* (in a random order) */
    new_track(); use_track();
    mfx_lift_on(1);
    kfx_show(0, 0, 0, 0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
