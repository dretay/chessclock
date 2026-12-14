/*
 * Origami in C: origami.py and paper.py on the kit (kit/), the app on the frame (and a microcontroller's). The paper's
 * drawing each frame is fx/origamifx.c; the models are c/models.c. Its functions are origami.py's and paper.py's, under
 * the same names, in the same order.
 *
 * Not the same as origami.py: its own random numbers (krng), so another order of models; the kit's Settings pages.
 * Environment as origami.py's: ORIGAMI_FB (the screen), APP_SIM, APP_NOW, APP_SEED, APP_DATA; and ORIGAMI_MODEL
 * (a model's id: only it, as tools/snap.py's).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"
#include "models.h"

/* fx/origamifx.c */
int ofx_open(const char *fbdev);
void ofx_rotate(int on);
uint32_t *ofx_background(void);
void ofx_show(int x, int y, int w, int h);
void ofx_region(int x0, int y0, int x1, int y1);
void ofx_view(float yaw_r, float pitch_r, float px_per_unit, int cx, int cy, float persp);
void ofx_clear(void);
void ofx_poly(int n, const float *xyz, uint32_t rgb, uint32_t edge, int shadow);
void ofx_draw(void);
void ofx_hide(void);

#define W KIT_W
#define H KIT_H

/* ================================================================ the paper (paper.py)
   A sheet of paper, folded flat, as pieces (facets): the paper's own polygons, each placed on the table by a flat
   transform (a rotation, or a rotation and a turn over) and a layer number (higher: on top). A fold is a line on the
   table, which side of it moves, and how: a valley fold brings that side up towards you and over (it lands on top), a
   mountain fold takes it away and behind (it lands underneath). Every piece the line crosses is cut in two along it
   first; that's the crease. A fold can move every layer on its side, or only the front half of them or the back half. */
#define MAXC 24                                   /* corners a piece has */
#define MAXPIECES 256

typedef struct { int n; double uv[MAXC][2]; double A[4], b[2]; int layer; } Piece;   /* uv: corners (paper); A: 2x2; b: (x, y) */
typedef struct { int n; Piece *p; } Paper;

/* the work of a step (apply's and frame's, one at a time): on the heap, as a microcontroller's RAM is small */
static Piece *work; static bool *work_mv; static int *work_rank;

static double cross(double ax, double ay, double bx, double by) { return ax * by - ay * bx; }

static void world(const Piece *q, double xy[][2])
{
    for (int i = 0; i < q->n; i++) {
        double u = q->uv[i][0], v = q->uv[i][1];
        xy[i][0] = q->A[0] * u + q->A[1] * v + q->b[0]; xy[i][1] = q->A[2] * u + q->A[3] * v + q->b[1];
    }
}
/* Does the paper's front (its coloured side) face you? */
static bool front_up(const Piece *q) { return q->A[0] * q->A[3] - q->A[1] * q->A[2] > 0; }

typedef struct { int n; double uv[MAXC][2], xy[MAXC][2]; } Part;
static bool part_ok(const Part *p)
{
    if (p->n < 3) return false;
    double area = 0;
    for (int k = 0; k < p->n; k++) area += cross(p->xy[k][0], p->xy[k][1], p->xy[(k + 1) % p->n][0], p->xy[(k + 1) % p->n][1]);
    return fabs(area) > 1e-7;
}
/* A convex piece cut by the line through (px, py) along (dx, dy): its left part and its right part (false: none); left
   is where cross(d, point - p) > 0. */
static void cut_piece(const Piece *q, double px, double py, double dx, double dy, Part *L, bool *hl, Part *R, bool *hr)
{
    double xy[MAXC][2], s[MAXC]; world(q, xy);
    const double eps = 1e-9; int n = q->n; bool allL = true, allR = true;
    for (int i = 0; i < n; i++) { s[i] = cross(dx, dy, xy[i][0] - px, xy[i][1] - py); if (s[i] < -eps) allL = false; if (s[i] > eps) allR = false; }
    L->n = R->n = 0;
    if (allL || allR) {
        Part *p = allL ? L : R;
        p->n = n; memcpy(p->uv, q->uv, sizeof(double) * 2 * n); memcpy(p->xy, xy, sizeof(double) * 2 * n);
        *hl = allL; *hr = !allL; return;
    }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n; double si = s[i], sj = s[j];
        #define ADD(P, U, X) do { if ((P)->n < MAXC) { (P)->uv[(P)->n][0] = (U)[0]; (P)->uv[(P)->n][1] = (U)[1]; (P)->xy[(P)->n][0] = (X)[0]; (P)->xy[(P)->n][1] = (X)[1]; (P)->n++; } } while (0)
        if (si >= -eps) ADD(L, q->uv[i], xy[i]);
        if (si <= eps) ADD(R, q->uv[i], xy[i]);
        if ((si > eps && sj < -eps) || (si < -eps && sj > eps)) {
            double t = si / (si - sj);
            double pu[2] = { q->uv[i][0] + (q->uv[j][0] - q->uv[i][0]) * t, q->uv[i][1] + (q->uv[j][1] - q->uv[i][1]) * t };
            double pxy[2] = { xy[i][0] + (xy[j][0] - xy[i][0]) * t, xy[i][1] + (xy[j][1] - xy[i][1]) * t };
            ADD(L, pu, pxy); ADD(R, pu, pxy);
        }
        #undef ADD
    }
    *hl = part_ok(L); *hr = part_ok(R);
}

/* The fold's line (a point, a unit direction) and which side of it moves (+1 left, -1 right). */
static int fold_line(const Step *st, double *px, double *py, double *dx, double *dy)
{
    double mx, my;
    if (st->bring) {                              /* (bring point A onto point B: the line half way, square to AB) */
        double ax = st->line[0], ay = st->line[1], bx = st->line[2], by = st->line[3];
        *px = (ax + bx) / 2; *py = (ay + by) / 2; *dx = -(by - ay); *dy = bx - ax; mx = ax; my = ay;
    } else {
        *px = st->line[0]; *py = st->line[1]; *dx = st->line[2] - st->line[0]; *dy = st->line[3] - st->line[1];
        mx = st->moves[0]; my = st->moves[1];
    }
    double n = hypot(*dx, *dy); *dx /= n; *dy /= n;
    return cross(*dx, *dy, mx - *px, my - *py) > 0 ? 1 : -1;
}

static void paper_new(Paper *p, const double *uv, int n, bool fu, double angle)
{
    double c = cos(angle * M_PI / 180), s = sin(angle * M_PI / 180);
    p->p = calloc(1, sizeof(Piece)); p->n = 1;
    Piece *q = &p->p[0];
    q->n = n; for (int i = 0; i < n; i++) { q->uv[i][0] = uv[2 * i]; q->uv[i][1] = uv[2 * i + 1]; }
    if (fu) { q->A[0] = c; q->A[1] = -s; q->A[2] = s; q->A[3] = c; }
    else { q->A[0] = -c; q->A[1] = -s; q->A[2] = -s; q->A[3] = c; }   /* (white side up: turned over left to right) */
}
static void paper_copy(Paper *dst, const Paper *src)
{
    dst->n = src->n; dst->p = malloc(sizeof(Piece) * (src->n ? src->n : 1)); memcpy(dst->p, src->p, sizeof(Piece) * src->n);
}

/* a fold's pieces: cut along its line; which of them move (moving[i]) */
static int cut(const Paper *pp, const Step *st, Piece *out, bool *moving, double *px, double *py, double *dx, double *dy)
{
    int side = fold_line(st, px, py, dx, dy), n = 0;
    for (int i = 0; i < pp->n; i++) {
        const Piece *q = &pp->p[i]; Part L, R; bool hl, hr;
        cut_piece(q, *px, *py, *dx, *dy, &L, &hl, &R, &hr);
        const Part *parts[2] = { &L, &R }; bool has[2] = { hl, hr }; int sides[2] = { 1, -1 };
        for (int k = 0; k < 2; k++) {
            if (!has[k] || n >= MAXPIECES) continue;
            Piece *o = &out[n]; *o = *q; o->n = parts[k]->n; memcpy(o->uv, parts[k]->uv, sizeof(double) * 2 * o->n);
            moving[n++] = sides[k] == side;
        }
    }
    if (st->layers == FRONT || st->layers == BACK) {
        int lo = 0, hi = 0; bool any = false;
        for (int i = 0; i < n; i++) if (moving[i]) { if (!any || out[i].layer < lo) lo = out[i].layer; if (!any || out[i].layer > hi) hi = out[i].layer; any = true; }
        if (any) {
            double mid = (lo + hi) / 2.0;
            for (int i = 0; i < n; i++) moving[i] = moving[i] && (st->layers == FRONT ? out[i].layer > mid : out[i].layer <= mid);
        }
    }
    return n;
}

static void sort_by_layer(Piece **ps, int n)      /* (stable, as Python's sorted) */
{
    for (int i = 1; i < n; i++) { Piece *t = ps[i]; int j = i - 1; while (j >= 0 && ps[j]->layer > t->layer) { ps[j + 1] = ps[j]; j--; } ps[j + 1] = t; }
}

/* The step done: the paper as it is after it. */
static void apply(Paper *pp, const Step *st)
{
    if (st->kind == FOLD) {
        Piece *pieces = work; bool *mv = work_mv;
        double px, py, dx, dy;
        int n = cut(pp, st, pieces, mv, &px, &py, &dx, &dy);
        free(pp->p); pp->p = malloc(sizeof(Piece) * (n ? n : 1)); pp->n = 0;
        if (st->unfold) { memcpy(pp->p, pieces, sizeof(Piece) * n); pp->n = n; }
        else {
            int nm = 0, lo = 0, hi = 0, top = 0, bottom = 0;
            for (int i = 0; i < n; i++) {
                if (!i || pieces[i].layer > top) top = pieces[i].layer;
                if (!i || pieces[i].layer < bottom) bottom = pieces[i].layer;
                if (mv[i]) { if (!nm || pieces[i].layer < lo) lo = pieces[i].layer; if (!nm || pieces[i].layer > hi) hi = pieces[i].layer; nm++; }
            }
            for (int i = 0; i < n; i++) if (!mv[i]) pp->p[pp->n++] = pieces[i];      /* (still, then moving) */
            if (nm) {
                double c2 = dx * dx - dy * dy, s2 = 2 * dx * dy;      /* (reflection across the line: [[c2, s2], [s2, -c2]]) */
                for (int i = 0; i < n; i++) {
                    if (!mv[i]) continue;
                    Piece q = pieces[i]; double a = q.A[0], b_ = q.A[1], c = q.A[2], d = q.A[3], rx = q.b[0] - px, ry = q.b[1] - py;
                    q.A[0] = c2 * a + s2 * c; q.A[1] = c2 * b_ + s2 * d; q.A[2] = s2 * a - c2 * c; q.A[3] = s2 * b_ - c2 * d;
                    q.b[0] = px + c2 * rx + s2 * ry; q.b[1] = py + s2 * rx - c2 * ry;
                    q.layer = !st->mountain ? top + 1 + (hi - q.layer) : bottom - 1 - (q.layer - lo);
                    pp->p[pp->n++] = q;
                }
            }
        }
    } else if (st->kind == TURN) {
        for (int i = 0; i < pp->n; i++) {
            Piece *q = &pp->p[i];
            q->A[0] = -q->A[0]; q->A[1] = -q->A[1]; q->b[0] = -q->b[0]; q->layer = -q->layer;
        }
    } else if (st->kind == ROTATE) {
        double t = st->angle * M_PI / 180, c = cos(t), s = sin(t);
        for (int i = 0; i < pp->n; i++) {
            Piece *q = &pp->p[i]; double a = q->A[0], b_ = q->A[1], cc = q->A[2], d = q->A[3], bx = q->b[0], by = q->b[1];
            q->A[0] = c * a - s * cc; q->A[1] = c * b_ - s * d; q->A[2] = s * a + c * cc; q->A[3] = s * b_ + c * d;
            q->b[0] = c * bx - s * by; q->b[1] = s * bx + c * by;
        }
    }
    /* (renumber the layers 0, 1, 2... keeping their order) */
    int *rank = work_rank;
    for (int i = 0; i < pp->n; i++) {             /* (its rank: how many different layers are under it) */
        rank[i] = 0;
        for (int j = 0; j < pp->n; j++) {
            if (pp->p[j].layer >= pp->p[i].layer) continue;
            bool seen = false;
            for (int k = 0; k < j; k++) if (pp->p[k].layer == pp->p[j].layer) { seen = true; break; }
            if (!seen) rank[i]++;
        }
    }
    for (int i = 0; i < pp->n; i++) pp->p[i].layer = rank[i];
}

/* ---- part way through a step, in 3D: each piece's corners, front facing you, how much it faces you (0..1), in the
   order to draw them (far first), part way (k, 0..1) through step */
typedef struct { int n; float v[MAXC][3]; bool front; float lit; } Facet;

static int frame(const Paper *pp, const Step *st, double k, Facet *out)
{
    double e = 0.5 - 0.5 * cos(M_PI * fmax(0.0, fmin(1.0, k)));   /* (eased in and out) */
    Piece *pieces = work; bool *mv = work_mv; Piece *ord[MAXPIECES];
    int n = 0;
    if (st && st->kind == FOLD) {
        double px, py, dx, dy;
        int np = cut(pp, st, pieces, mv, &px, &py, &dx, &dy);
        double th = M_PI * (st->unfold ? sin(M_PI * e) : e) * (st->unfold ? 0.9 : 1.0);
        int zs = st->mountain ? -1 : 1;
        Piece *moving[MAXPIECES], *still[MAXPIECES]; int nm = 0, ns = 0;
        for (int i = 0; i < np; i++) { if (mv[i]) moving[nm++] = &pieces[i]; else still[ns++] = &pieces[i]; }
        sort_by_layer(moving, nm); sort_by_layer(still, ns);
        if (th > M_PI / 2) for (int i = 0; i < nm / 2; i++) { Piece *t = moving[i]; moving[i] = moving[nm - 1 - i]; moving[nm - 1 - i] = t; }
        #define LAY(q, rot) do { \
            Facet *f = &out[n++]; double xy_[MAXC][2]; world(q, xy_); f->n = (q)->n; \
            for (int c_ = 0; c_ < (q)->n; c_++) { \
                double x = xy_[c_][0], y = xy_[c_][1]; \
                if (rot) { \
                    double along = (x - px) * dx + (y - py) * dy, nx_ = x - px - along * dx, ny_ = y - py - along * dy, r = hypot(nx_, ny_); \
                    double ux = r > 1e-9 ? nx_ / r : 0, uy = r > 1e-9 ? ny_ / r : 0; \
                    f->v[c_][0] = (float)(px + along * dx + r * cos(th) * ux); f->v[c_][1] = (float)(py + along * dy + r * cos(th) * uy); \
                    f->v[c_][2] = (float)(zs * r * sin(th)); \
                } else { f->v[c_][0] = (float)x; f->v[c_][1] = (float)y; f->v[c_][2] = 0; } \
            } \
            f->front = front_up(q); if ((rot) && th > M_PI / 2) f->front = !f->front; \
            f->lit = (rot) ? (float)fabs(cos(th)) : 1.0f; } while (0)
        if (zs < 0) { for (int i = 0; i < nm; i++) LAY(moving[i], true); for (int i = 0; i < ns; i++) LAY(still[i], false); }
        else { for (int i = 0; i < ns; i++) LAY(still[i], false); for (int i = 0; i < nm; i++) LAY(moving[i], true); }
        #undef LAY
        return n;
    }
    for (int i = 0; i < pp->n; i++) ord[i] = (Piece *)&pp->p[i];
    sort_by_layer(ord, pp->n);
    if (st && st->kind == TURN) {
        double th = M_PI * e;
        if (th > M_PI / 2) for (int i = 0; i < pp->n / 2; i++) { Piece *t = ord[i]; ord[i] = ord[pp->n - 1 - i]; ord[pp->n - 1 - i] = t; }
        for (int i = 0; i < pp->n; i++) {
            Facet *f = &out[n++]; double xy[MAXC][2]; world(ord[i], xy); f->n = ord[i]->n;
            for (int c = 0; c < f->n; c++) { f->v[c][0] = (float)(xy[c][0] * cos(th)); f->v[c][1] = (float)xy[c][1]; f->v[c][2] = (float)(xy[c][0] * sin(th)); }
            f->front = th <= M_PI / 2 ? front_up(ord[i]) : !front_up(ord[i]); f->lit = (float)fabs(cos(th));
        }
        return n;
    }
    double t = st && st->kind == ROTATE ? st->angle * M_PI / 180 * e : 0, c = cos(t), s = sin(t);
    for (int i = 0; i < pp->n; i++) {
        Facet *f = &out[n++]; double xy[MAXC][2]; world(ord[i], xy); f->n = ord[i]->n;
        for (int k2 = 0; k2 < f->n; k2++) { f->v[k2][0] = (float)(c * xy[k2][0] - s * xy[k2][1]); f->v[k2][1] = (float)(s * xy[k2][0] + c * xy[k2][1]); f->v[k2][2] = 0; }
        f->front = front_up(ord[i]); f->lit = 1;
    }
    return n;
}

static void bounds(const Paper *pp, double *b)
{
    b[0] = b[1] = 1e9; b[2] = b[3] = -1e9;
    for (int i = 0; i < pp->n; i++) {
        double xy[MAXC][2]; world(&pp->p[i], xy);
        for (int k = 0; k < pp->p[i].n; k++) {
            if (xy[k][0] < b[0]) b[0] = xy[k][0];
            if (xy[k][1] < b[1]) b[1] = xy[k][1];
            if (xy[k][0] > b[2]) b[2] = xy[k][0];
            if (xy[k][1] > b[3]) b[3] = xy[k][1];
        }
    }
}

/* ================================================================ the app (origami.py) */
/* the layout: the mat and the paper on the left, the step's panel on the right */
static const int MAT[4] = { 14, 14, 466, 466 };
#define PAPER_CX 240
#define PAPER_CY 252
#define SCALE 148.0
static const int CLOCK_AT[2] = { 480 + 22, 22 };              /* (the time: top of the card, above the step) */
static const int HOLD_BAR[4] = { 480 + 22, 76, 480 + 182, 79 };
#define PX0 480
#define PY0 14
#define PX1 786
#define PY1 466
#define TX (PX0 + 22)
#define TW (PX1 - PX0 - 44)
static const int AREA_HEAD[4] = { PX0 + 6, 84, PX1 - 6, 330 };
static const int AREA_DOTS[4] = { PX0 + 6, 334, PX1 - 6, 404 };
static const int AREA_CONTROLS[4] = { PX0 + 6, 406, PX1 - 6, 462 };

#define BG 0x222630
#define PANEL 0xfaf6ec
#define INK 0x282834
#define INK_DIM 0x505464
#define INK_FAINT 0x9696a2
#define MAT_GREEN 0x2e7660
#define MAT_LINE 0x4a947c
#define MAT_LINE_BOLD 0x64aa92
#define RED 0xe24c40
#define RED_TEXT 0xffffff

/* reading a step before it moves, the fold, looking at it after */
static const char *const SPEED_KEYS[3] = { "slow", "normal", "fast" };
static const char *const SPEED_LABELS[3] = { "Slow", "Normal", "Fast" };
static const double SPEEDS[3][3] = { { 4.0, 4.0, 5.0 }, { 3.0, 2.8, 3.5 }, { 1.8, 1.8, 2.0 } };
#define INTRO_SECS 4.0
#define DONE_SECS 9.0
#define FPS 25

static uint32_t mix(uint32_t a, uint32_t b, double t)
{
    return k_rgb((int)(k_r(a) + (k_r(b) - k_r(a)) * t), (int)(k_g(a) + (k_g(b) - k_g(a)) * t), (int)(k_b(a) + (k_b(b) - k_b(a)) * t));
}

static kimg screen, panel_bg;                  /* (panel_bg: the panel as it is under the writing: origami.py's self.bg there) */

/* The cutting mat (a grid, every fifth line bolder, a ruler's numbers) and the panel. */
static void background(kimg *d)
{
    k_fill(d, BG);
    int x0 = MAT[0], y0 = MAT[1], x1 = MAT[2], y1 = MAT[3], step = 22;
    k_rrect(d, x0, y0, x1, y1, 16, MAT_GREEN);
    for (int i = 0, x = x0 + 16; x < x1 - 8; i++, x += step) { float l[4] = { x, y0 + 8, x, y1 - 8 }; k_line(d, l, 2, 1, i % 5 == 0 ? MAT_LINE_BOLD : MAT_LINE); }
    for (int i = 0, y = y0 + 16; y < y1 - 8; i++, y += step) { float l[4] = { x0 + 8, y, x1 - 8, y }; k_line(d, l, 2, 1, i % 5 == 0 ? MAT_LINE_BOLD : MAT_LINE); }
    for (int i = 0, x = x0 + 16; x < x1 - 8; i++, x += step * 5) { char s[8]; snprintf(s, sizeof s, "%d", i * 5); k_text(d, x + 3, y1 - 22, s, k_font(10, false), MAT_LINE_BOLD, "la"); }
    float g[4] = { x0 + 16, y1 - 30, x1 - 30, y0 + 16 }; k_line(d, g, 2, 1, MAT_LINE);   /* (the mat's 45-degree guide) */
    k_rrect(d, PX0, PY0, PX1, PY1, 18, PANEL);
}

static kconf conf;
static krng R;
static kshuffle order;
static int model_i = -1, si, phase;
static double phase_at;
static const Model *mdl;
static Paper states[MAXSTEPS + 1]; static int nstates;
enum { INTRO, READ, ANIM, HOLD, DONE };
static int shown_head[3], shown_dots[3]; static bool head_ok, dots_ok, controls_ok;
static int shown_min = -1;
static khold hold;
static volatile int quit_;
void origami_stop(void) { quit_ = 1; }

/* -- settings */
static int speed(void)
{
    const char *v = k_conf_get(&conf, "SPEED", "normal");
    for (int i = 0; i < 3; i++) if (!strcmp(v, SPEED_KEYS[i])) return i;
    return 1;
}
static int model_choice(void)                     /* (-1: all) */
{
    const char *v = k_conf_get(&conf, "MODELS", "all");
    for (int i = 0; i < NMODELS; i++) if (!strcmp(MODELS[i].id, v)) return i;
    return -1;
}

/* -- the model and its steps */
static void go(int s, int ph);
static void start_model(void)
{
    mdl = &MODELS[model_i];
    for (int i = 0; i < nstates; i++) free(states[i].p);
    paper_new(&states[0], mdl->sheet, mdl->nsheet, mdl->front_up, mdl->angle);   /* the paper before each step (and after the last) */
    nstates = 1;
    for (int i = 0; i < mdl->nsteps; i++) { paper_copy(&states[nstates], &states[nstates - 1]); apply(&states[nstates], &mdl->steps[i]); nstates++; }
    go(-1, INTRO);
}
static void next_model(void)
{
    int ch = model_choice();
    const char *only = getenv("ORIGAMI_MODEL");
    if (only && *only) for (int i = 0; i < NMODELS; i++) if (!strcmp(MODELS[i].id, only)) ch = i;
    model_i = ch < 0 ? k_shuffle_next(&order) : ch;   /* (all of them, in a random order) */
    start_model();
}

static const Step *cur_step(void) { return si >= 0 && si < mdl->nsteps ? &mdl->steps[si] : NULL; }

static double phase_len(void)
{
    const double *sp = SPEEDS[speed()];
    const Step *st = cur_step();
    if (phase == INTRO) return INTRO_SECS;
    if (phase == READ) return sp[0];
    if (phase == ANIM) {
        if (st->kind == FACE) return 1.4;
        if (st->kind == ROTATE) return sp[1] * 0.7;
        return sp[1] * (st->unfold ? 1.6 : 1.0);
    }
    if (phase == HOLD) return sp[2];
    return DONE_SECS;
}

/* -- drawing the paper */
static void poly3(int n, const float *xyz, uint32_t rgb, uint32_t edge, int shadow) { ofx_poly(n, xyz, rgb, edge, shadow); }

/* A drawn mark (a face's): dot, tri or line, g of its full size. */
static void mark(const Mark *mk, double g)
{
    if (g <= 0) return;
    float p[16 * 3];
    if (mk->kind == DOT) {
        double x = mk->a[0], y = mk->a[1], r = mk->a[2] * g;
        for (int a = 0; a < 16; a++) { p[3 * a] = (float)(x + r * cos(a * M_PI / 8)); p[3 * a + 1] = (float)(y + r * sin(a * M_PI / 8)); p[3 * a + 2] = 0.002f; }
        poly3(16, p, mk->rgb, mk->rgb, 0);
    } else if (mk->kind == TRI) {
        double x = mk->a[0], y = mk->a[1], r = mk->a[2] * g;
        float t[9] = { (float)(x - r), (float)(y + r * 0.6), 0.002f, (float)x, (float)(y - r * 0.7), 0.002f, (float)(x + r), (float)(y + r * 0.6), 0.002f };
        poly3(3, t, mk->rgb, mk->rgb, 0);
    } else {
        double x0 = mk->a[0], y0 = mk->a[1], x1 = mk->a[2], y1 = mk->a[3], w = mk->a[4];
        x1 = x0 + (x1 - x0) * g; y1 = y0 + (y1 - y0) * g;
        double dx = x1 - x0, dy = y1 - y0, n = hypot(dx, dy); if (n == 0) n = 1;
        double ox = -dy / n * w / 2, oy = dx / n * w / 2;
        float q[12] = { (float)(x0 + ox), (float)(y0 + oy), 0.002f, (float)(x1 + ox), (float)(y1 + oy), 0.002f,
                        (float)(x1 - ox), (float)(y1 - oy), 0.002f, (float)(x0 - ox), (float)(y0 - oy), 0.002f };
        poly3(4, q, mk->rgb, mk->rgb, 0);
    }
}

static void mid(int i, double *cx, double *cy)
{
    double b[4]; bounds(&states[i < 0 ? 0 : i > nstates - 1 ? nstates - 1 : i], b);
    *cx = (b[0] + b[2]) / 2; *cy = (b[1] + b[3]) / 2;
}

static void draw_paper(void)
{
    static Facet *facets;
    if (!facets && !(facets = malloc(sizeof(Facet) * MAXPIECES))) return;
    const Step *st = cur_step();
    double k; int done, n;
    if (phase == ANIM && st) {
        k = fmin(1.0, (k_now() - phase_at) / phase_len());
        n = frame(&states[si], st, k, facets);
        done = si;
    } else {
        k = 1.0;
        done = (si > 0 ? si : 0) + (phase == HOLD ? 1 : 0);
        if (phase == DONE) done = mdl->nsteps;
        int i = done < 0 ? 0 : done > nstates - 1 ? nstates - 1 : done;
        n = frame(&states[i], NULL, 1, facets);
    }
    /* (the view follows the paper's middle, easing from where it was to where it'll be during a fold) */
    double cx, cy;
    if (phase == ANIM && st && st->kind != ROTATE) {
        double e = 0.5 - 0.5 * cos(M_PI * k), ax, ay, bx, by;
        mid(si, &ax, &ay); mid(si + 1, &bx, &by); cx = ax + (bx - ax) * e; cy = ay + (by - ay) * e;
    } else if (phase == ANIM && st) mid(si, &cx, &cy);
    else mid(done, &cx, &cy);
    /* (to whole pixels as int() does; the 1e-6: a centre that is a whole pixel stays it, whatever the rounding on the way) */
    ofx_view(-0.07f, 0.12f, (float)SCALE, (int)(PAPER_CX - cx * SCALE + 1e-6), (int)(PAPER_CY + cy * SCALE + 1e-6), 14.0f);
    ofx_clear();
    for (int i = 0; i < n; i++) {
        uint32_t base = facets[i].front ? mdl->colour : mdl->back;
        poly3(facets[i].n, &facets[i].v[0][0], mix(0, base, 0.80 + 0.20 * facets[i].lit), mix(0, base, 0.55), 1);
    }
    /* marks drawn on it (a face): grown in during their step, kept after */
    for (int i = 0; i < mdl->nsteps; i++) {
        const Step *s = &mdl->steps[i];
        if (s->kind != FACE || !(i < si || (i == si && phase != READ))) continue;
        double g = (s == st && phase == ANIM) ? k : 1.0;
        for (int m = 0; m < s->nmarks; m++) mark(&s->marks[m], g);
    }
    ofx_draw();
}

/* -- the panel */
static kimg area(const int *box)                  /* (the box, as it is under the writing) */
{
    kimg d = k_sub(&screen, box[0], box[1], box[2] - box[0], box[3] - box[1]), from = k_sub(&panel_bg, box[0] - PX0 + 6 - 6, box[1], d.w, d.h);
    k_paste(&d, &from, 0, 0);
    return d;
}
static void shown(const int *box) { ofx_show(box[0], box[1], box[2] - box[0], box[3] - box[1]); }

static void paint_head(void)
{
    const Model *m = mdl; kimg im = area(AREA_HEAD), *d = &im; int ox = AREA_HEAD[0], oy = AREA_HEAD[1], x = TX - ox, n = m->nsteps;
    char kicker[48], title[96], text[400];
    if (si < 0) { snprintf(kicker, sizeof kicker, "LET'S FOLD"); snprintf(title, sizeof title, "%s", m->name); snprintf(text, sizeof text, "%s", m->intro); }
    else if (si >= n) { snprintf(kicker, sizeof kicker, "DONE!"); snprintf(title, sizeof title, "%s!", m->name); snprintf(text, sizeof text, "You made it! The next one starts in a moment."); }
    else {
        const Step *st = &m->steps[si];
        snprintf(kicker, sizeof kicker, "STEP %d OF %d", si + 1, n); snprintf(title, sizeof title, "%s", st->title);
        snprintf(text, sizeof text, "%s%s", st->text, st->kind == FOLD && st->mountain ? " (a mountain fold: away, behind)" : "");
    }
    const kfont *kf = k_font(15, true);
    k_text(d, x, 90 - oy, kicker, kf, RED, "la");
    float kw = k_textlength(kf, kicker);
    if (si >= 0) {
        char up[96]; snprintf(up, sizeof up, "  \xC2\xB7  %s", m->name);
        for (char *c = up; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
        k_text(d, x + kw, 92 - oy, up, k_font(13, true), INK_FAINT, "la");
    }
    const kfont *f = k_font(18, true);
    const int SIZES[4] = { 30, 26, 24, 20 };
    for (int i = 0; i < 4; i++) if (k_textlength(k_font(SIZES[i], true), title) <= TW) { f = k_font(SIZES[i], true); break; }
    k_text(d, x, 112 - oy, title, f, INK, "la");
    char lines[6][96]; const kfont *body = k_font(19, false);
    int nl = k_wrap(text, body, TW, lines, 6);
    for (int i = 0, y = 158 - oy; i < nl; i++, y += 27) k_text(d, x, y, lines[i], body, INK_DIM, "la");
    shown(AREA_HEAD);
}

static void paint_dots(void)
{
    const Model *m = mdl; kimg im = area(AREA_DOTS), *d = &im; int ox = AREA_DOTS[0], oy = AREA_DOTS[1], n = m->nsteps;
    int gap = (TW - 16) / (n - 1 > 1 ? n - 1 : 1); if (gap > 40) gap = 40;
    int cy = 368 - oy;
    for (int i = 0; i < n; i++) {
        int cx = TX - ox + 9 + i * gap;
        uint32_t col = i == si ? RED : i < si ? 0x78b478 : 0xd6d2c8;
        if (i < n - 1) { float l[4] = { cx + 9, cy, cx + gap - 9, cy }; k_line(d, l, 2, 2, 0xd6d2c8); }
        k_ellipse(d, cx - 8, cy - 8, cx + 8, cy + 8, col);
    }
    shown(AREA_DOTS);
}

static void paint_controls(void)
{
    kimg im = area(AREA_CONTROLS);
    k_text(&im, TX - AREA_CONTROLS[0], 434 - AREA_CONTROLS[1], "Get a square of paper and fold along", k_font(15, false), INK_FAINT, "lm");
    shown(AREA_CONTROLS);
}

static void redraw_panel(void)
{
    int hk[3] = { model_i, si, phase == DONE }, dk[3] = { model_i, si, phase };
    if (!head_ok || memcmp(hk, shown_head, sizeof hk)) { memcpy(shown_head, hk, sizeof hk); head_ok = true; paint_head(); }
    if (!dots_ok || memcmp(dk, shown_dots, sizeof dk)) { memcpy(shown_dots, dk, sizeof dk); dots_ok = true; paint_dots(); }
    if (!controls_ok) { controls_ok = true; paint_controls(); }
}

/* To step s (-1: the model's introduction; nsteps: done), at phase INTRO, READ (its words, before it moves), ANIM
   (moving), HOLD (looking at the result) or DONE. */
static void go(int s, int ph)
{
    si = s; phase = ph; phase_at = k_now();
    head_ok = dots_ok = false;
    redraw_panel();
    draw_paper();
}

static void advance(void)
{
    if (phase == INTRO) go(0, READ);
    else if (phase == READ) go(si, ANIM);
    else if (phase == ANIM) go(si, HOLD);
    else if (phase == HOLD) { if (si + 1 < mdl->nsteps) go(si + 1, READ); else go(mdl->nsteps, DONE); }
    else next_model();
}

static void draw_clock(void)
{
    ktm lt; k_local(k_wall(), &lt);
    if (lt.hour * 60 + lt.min == shown_min) return;
    shown_min = lt.hour * 60 + lt.min;
    const int box[4] = { CLOCK_AT[0] - 4, CLOCK_AT[1] - 4, CLOCK_AT[0] + 260, CLOCK_AT[1] + 52 };
    kimg im = area(box);
    char s[24]; snprintf(s, sizeof s, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
    k_text(&im, 2, -6, s, k_font(50, true), INK, "la");
    shown(box);
    hold.kept = false; hold.shown = -1;            /* (the hold bar is under the clock's box: drawn again) */
}

/* -- Settings */
static void show_page(void) { ofx_hide(); ofx_show(0, 0, 0, 0); kp_present(); }
static void models_label(char *buf, int size)
{
    int c = model_choice();
    if (c < 0) snprintf(buf, (size_t)size, "Models: All, in turn");
    else snprintf(buf, (size_t)size, "Models: %s only", MODELS[c].name);
}
static int groups(const char **out)                /* (the collections, in the models' order) */
{
    int n = 0;
    for (int i = 0; i < NMODELS; i++) {
        bool seen = false;
        for (int g = 0; g < n; g++) if (!strcmp(out[g], MODELS[i].group)) seen = true;
        if (!seen) out[n++] = MODELS[i].group;
    }
    return n;
}
static void models_tap(void)
{
    const char *gs[24]; int ng = groups(gs);
    const char *group = NULL;
    for (;;) {
        kbutton b[24]; int boxes[24][4], m = 0, which[24];
        if (!group) {
            b[m].key = "all"; snprintf(b[m].label, sizeof b[m].label, "All, in turn"); which[m++] = -1;
            for (int g = 0; g < ng && m < 22; g++) { b[m].key = gs[g]; snprintf(b[m].label, sizeof b[m].label, "%s", gs[g]); which[m++] = g; }
        } else
            for (int i = 0; i < NMODELS && m < 22; i++) if (!strcmp(MODELS[i].group, group)) { b[m].key = MODELS[i].id; snprintf(b[m].label, sizeof b[m].label, "%s", MODELS[i].name); which[m++] = i; }
        b[m].key = "close"; snprintf(b[m].label, sizeof b[m].label, "Back"); which[m++] = -2;
        k_page(&screen, group ? group : "Choose a collection", NULL, b, m, RED, RED_TEXT, 2, boxes);
        show_page();
        double opened = k_now(); ktaps t; k_taps_start(&t);
        int k = -1;
        while (k < 0) {
            if (k_sim > 0 || k_now() - opened >= 60) return;
            k = k_taps_poll(&t, boxes, m);
            if (k < 0) kp_sleep(0.03);
        }
        if (which[k] == -2) { if (!group) return; group = NULL; }
        else if (!group && which[k] >= 0) group = gs[which[k]];
        else { k_conf_set(&conf, "origami.conf", "MODELS", b[k].key); return; }
    }
}
static void speed_label(char *buf, int size) { snprintf(buf, (size_t)size, "Speed: %s", SPEED_LABELS[speed()]); }
static void speed_tap(void) { k_conf_set(&conf, "origami.conf", "SPEED", SPEED_KEYS[(speed() + 1) % 3]); }

static void settings(void)
{
    static const koption opts[2] = { { "models", models_label, models_tap }, { "speed", speed_label, speed_tap } };
    int before = model_choice();
    k_settings(&screen, show_page, opts, 2, RED, RED_TEXT);
    background(&screen); ofx_show(0, 0, 0, 0);
    head_ok = dots_ok = controls_ok = false; shown_min = -1; hold.kept = false; hold.shown = -1;
    if (model_choice() != before && model_choice() >= 0) { model_i = -1; next_model(); }
    else { redraw_panel(); draw_paper(); }
    draw_clock();
}

static void draw_hold(float k)
{
    if (k_hold_bar(&screen, HOLD_BAR, k, &hold)) ofx_show(HOLD_BAR[0], HOLD_BAR[1], HOLD_BAR[2] - HOLD_BAR[0], HOLD_BAR[3] - HOLD_BAR[1]);
}

/* -- running */
static void step(float dt)
{
    (void)dt;
    bool moving = phase == ANIM;
    if (moving) draw_paper();
    if (k_now() - phase_at >= phase_len()) {
        if (moving) draw_paper();
        advance();
    }
    draw_clock();
}

int origami_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_conf_read(&conf, "origami.conf");
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    models_init();
    work = malloc(sizeof(Piece) * MAXPIECES); work_mv = malloc(MAXPIECES); work_rank = malloc(sizeof(int) * MAXPIECES);
    if (!work || !work_mv || !work_rank) { printf("origami: no memory\n"); return 1; }
    if (ofx_open((e = getenv("ORIGAMI_FB")) && *e ? e : "/dev/fb0") != 0) { printf("origami: couldn't open the screen\n"); return 1; }
    ofx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    ofx_region(MAT[0] + 4, MAT[1] + 4, MAT[2] - 4, MAT[3] - 4);
    ofx_view(-0.07f, 0.12f, (float)SCALE, PAPER_CX, PAPER_CY, 14.0f);
    screen = k_view(ofx_background(), W, H, W);
    background(&screen);
    panel_bg = k_new(W - PX0, H);
    if (!panel_bg.px) { printf("origami: no memory\n"); return 1; }
    kimg from = k_sub(&screen, PX0, 0, W - PX0, H); k_paste(&panel_bg, &from, 0, 0);
    ofx_show(0, 0, 0, 0);
    hold.shown = -1;
    k_shuffle_init(&order, NMODELS, &R);
    next_model();
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
