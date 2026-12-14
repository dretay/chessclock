/*
 * Wacky machine's parts in C: parts.py and jobs.py, the same parts under the same names, in the same order (see
 * parts.h). The fixed bits are drawn twice the size into a layer round each part, and halved (Pillow's LANCZOS:
 * sharper); the moving bits with fx/kidfx.c's shapes, each frame.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parts.h"
#include "kfx.h"

#define W KIT_W
#define H KIT_H
#define G 800.0                                  /* gravity (pixels a second, a second) */
#define ROLL (5.0 / 7)                           /* (a rolling ball speeds up 5/7 as fast as a sliding one) */
#define V 110.0                                  /* a ball's speed along a shelf */
#define WOOD RGB(196, 146, 92)
#define WOOD_HI RGB(226, 184, 130)
#define WOOD_LO RGB(140, 98, 58)
#define METAL RGB(150, 160, 172)
#define METAL_LO RGB(100, 110, 124)
#define NOFILL 0xffffffffu
#define R2D(d) ((d) * M_PI / 180)
static const uint32_t BALLS[7] = { RGB(220, 50, 50), RGB(40, 110, 220), RGB(40, 170, 80), RGB(250, 190, 30), RGB(160, 70, 200),
                                   RGB(250, 120, 30), RGB(20, 170, 170) };

const char *const PART_NAMES[NPARTS] = { "dominoes", "seesaw", "bucket", "hammer", "car", "funnel", "darts", "candle", "rccar",
                                         "balloon", "rocket", "duck", "mousetrap", "catapult", "xylophone", "sailboat" };
enum { J_LIGHT, J_FLAG, J_FLOWER, J_TOAST, J_CAKE, J_GOLDFISH, J_ROCKET, J_CAT, J_BELL, J_CURTAINS, J_CEREAL };
const char *const JOB_NAMES[NJOBS] = { "light", "flag", "flower", "toast", "cake", "goldfish", "rocket", "cat", "bell", "curtains", "cereal" };

static double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
double ease(double k) { k = clampd(k, 0, 1); return k * k * (3 - 2 * k); }
uint32_t mixc(uint32_t c, uint32_t d, double k)
{
    return k_rgb((int)(k_r(c) + (k_r(d) - k_r(c)) * k), (int)(k_g(c) + (k_g(d) - k_g(c)) * k), (int)(k_b(c) + (k_b(d) - k_b(c)) * k));
}

/* the velocity that throws a ball from u0, y0 up to the height apex and down onto u1, y1 */
static void throw_to(double u0, double y0, double u1, double y1, double apex, double *vu, double *vy)
{
    *vy = -sqrt(2 * G * fmax(1.0, y0 - apex));
    double t = -*vy / G + sqrt(2 * fmax(1.0, y1 - apex) / G);
    *vu = (u1 - u0) / t;
}

/* ---------------------------------------------------------------- Motion */
enum { SEG_ROLL, SEG_FLY, SEG_PATH };
static void m_init(Motion *m, double t0, double u, double y, double vu, double vy)
{
    memset(m, 0, sizeof *m); m->t0 = m->t = t0; m->u = u; m->y = y; m->vu = vu; m->vy = vy;
}
static Seg *m_seg(Motion *m, double dur, int kind)
{
    Seg *s = &m->segs[m->n < 12 ? m->n++ : 11];
    s->t0 = m->t; s->dur = dur; s->kind = kind; m->t += dur;
    return s;
}
static void seg_at(const Seg *s, double t, double *u, double *y)
{
    const double *p = s->p;
    if (s->kind == SEG_ROLL) { double d = p[5] * t + p[6] * t * t / 2; *u = p[0] + (p[2] - p[0]) * d / p[4]; *y = p[1] + (p[3] - p[1]) * d / p[4]; }
    else if (s->kind == SEG_FLY) { *u = p[0] + p[2] * t; *y = p[1] + p[3] * t + G * t * t / 2; }
    else s->f(s->it, p, t, u, y);
}
/* along a straight shelf to u1, y1, speeding up downhill (v0 NAN: as fast as it's going) */
static Motion *roll(Motion *m, double u1, double y1, double v0)
{
    double u0 = m->u, y0 = m->y, L = hypot(u1 - u0, y1 - y0); if (L == 0) L = 1e-6;
    double v = isnan(v0) ? hypot(m->vu, m->vy) : v0, a = G * ROLL * (y1 - y0) / L, T;
    if (a <= 0) v = fmax(v, 50.0);
    if (fabs(a) < 1e-3) T = L / v;
    else {
        double disc = v * v + 2 * a * L;
        if (disc <= 0) { a = -v * v / (2 * L) * 0.95; disc = v * v + 2 * a * L; }
        T = (-v + sqrt(disc)) / a;
    }
    double ve = v + a * T;
    Seg *s = m_seg(m, T, SEG_ROLL);
    double p[7] = { u0, y0, u1, y1, L, v, a }; memcpy(s->p, p, sizeof p);
    m->u = u1; m->y = y1; m->vu = (u1 - u0) / L * ve; m->vy = (y1 - y0) / L * ve;
    return m;
}
/* falling (or thrown: vu, vy, NAN to keep) until u >= umin and y >= c0 + c1 u */
static Motion *fly(Motion *m, double umin, double c0, double c1, double vu, double vy)
{
    if (!isnan(vu)) m->vu = vu;
    if (!isnan(vy)) m->vy = vy;
    double u0 = m->u, y0 = m->y, a = m->vu, b = m->vy, t = 0;
    while (t < 5) {
        t += 1.0 / 480;
        double u = u0 + a * t, y = y0 + b * t + G * t * t / 2;
        if (u >= umin && y >= c0 + c1 * u) break;
    }
    Seg *s = m_seg(m, t, SEG_FLY);
    double p[4] = { u0, y0, a, b }; memcpy(s->p, p, sizeof p);
    seg_at(s, t, &m->u, &m->y); m->vu = a; m->vy = b + G * t;
    return m;
}
#define ANY (-1e9)
static Motion *path(Motion *m, double dur, PathFn f, const Item *it, double p0, double p1)
{
    Seg *s = m_seg(m, dur, SEG_PATH);
    s->f = f; s->it = it; s->p[0] = p0; s->p[1] = p1;
    seg_at(s, dur, &m->u, &m->y); m->vu = m->vy = 0;
    return m;
}
static bool m_at(const Motion *m, double t, double *u, double *y)
{
    if (!(t >= m->t0)) return false;
    for (int i = 0; i < m->n; i++) if (t <= m->segs[i].t0 + m->segs[i].dur) { seg_at(&m->segs[i], fmax(0.0, t - m->segs[i].t0), u, y); return true; }
    *u = m->u; *y = m->y;
    return true;
}

/* ---------------------------------------------------------------- drawing */
static double X(const Item *it, double u) { return it->x0 + it->d * u; }

static void line(double x0, double y0, double x1, double y1, double w, uint32_t c) { kfx_line((float)x0, (float)y0, (float)x1, (float)y1, (float)w, c); }
static void dot(double x, double y, double r, uint32_t c) { kfx_dot((float)x, (float)y, (float)r, c); }
static void ell(double x, double y, double a, double b, uint32_t c, double ang) { kfx_ell((float)x, (float)y, (float)a, (float)b, (float)ang, c); }
static void ring(double x, double y, double r, double w, uint32_t c) { kfx_ring((float)x, (float)y, (float)r, (float)w, c); }
static void polyA(uint32_t c, int n, const double *xy)          /* (screen points) */
{
    float p[32]; for (int i = 0; i < 2 * n && i < 32; i++) p[i] = (float)xy[i];
    kfx_poly(p, n, c);
}
static void polyU(const Item *it, uint32_t c, int n, const double *uy)   /* (points in u, y) */
{
    float p[32]; for (int i = 0; i < n && i < 16; i++) { p[2 * i] = (float)X(it, uy[2 * i]); p[2 * i + 1] = (float)uy[2 * i + 1]; }
    kfx_poly(p, n, c);
}
static void rectq(double w, double h, double *o)                 /* parts.py's rect(w, h): round its middle */
{
    double p[8] = { -w / 2, -h / 2, w / 2, -h / 2, w / 2, h / 2, -w / 2, h / 2 }; memcpy(o, p, sizeof p);
}

static void ball(const Item *it, bool has, double u, double y, uint32_t colour)
{
    if (!has) return;
    double x = X(it, u);
    kfx_group(); dot(x, y, BR, colour); dot(x - 2.5, y - 2.5, 2.6, mixc(colour, RGB(255, 255, 255), 0.6));
}
static void ball_m(const Item *it, const Motion *m, double t, uint32_t colour) { double u, y; ball(it, m_at(m, t, &u, &y), u, y, colour); }
static void ball_or(const Item *it, const Motion *m, double t, double ru, double ry, uint32_t colour)   /* (where it is, or rests) */
{
    double u, y; if (!m_at(m, t, &u, &y)) { u = ru; y = ry; }
    ball(it, true, u, y, colour);
}

/* a shape (points round cu, cy, in u, y) turned by a (radians; plus tips it towards the exit) */
static void rpoly(const Item *it, double cu, double cy, int n, const double *pts, double a, uint32_t colour)
{
    double c = cos(a), s = sin(a), q[32];
    for (int i = 0; i < n; i++) { double pu = pts[2 * i], py = pts[2 * i + 1]; q[2 * i] = cu + pu * c - py * s; q[2 * i + 1] = cy + pu * s + py * c; }
    polyU(it, colour, n, q);
}

/* a point on an arm turning about pu, py: s along it, lift above it */
static void arm_pt(double pu, double py, double s, double a, double lift, double *u, double *y)
{
    *u = pu + s * cos(a) + lift * sin(a); *y = py + s * sin(a) - lift * cos(a);
}

static double ease_inv(double y)
{
    double lo = 0, hi = 1;
    for (int i = 0; i < 30; i++) { double m = (lo + hi) / 2; if (ease(m) < y) lo = m; else hi = m; }
    return lo;
}

/* a candle's flame, its foot at x, y (unlit: it glows in the dark) */
static void flame(double x, double y, double size, double now, double lean)
{
    double f = 1 + 0.12 * sin(now * 23) + 0.08 * sin(now * 37);
    kfx_shade(512);
    kfx_alpha(70); dot(x + lean * 0.5, y - size * 0.9, size * 1.6, RGB(255, 220, 120)); kfx_alpha(256);
    ell(x + lean * 0.5, y - size * f * 0.9, size * 0.55, size * f, RGB(255, 210, 70), lean * 0.04);
    ell(x + lean * 0.3, y - size * 0.6, size * 0.28, size * 0.5, RGB(255, 140, 40), lean * 0.04);
    kfx_shade(256);
}

/* ---- the fixed bits: drawn twice the size (StaticDraw), in screen coordinates, into a layer round the part */
typedef struct { kimg im; double ox, oy; } SD;
static SD *sd;
#define SX(x) ((float)(((x) - sd->ox) * 2))
#define SY(y) ((float)(((y) - sd->oy) * 2))
static void s_line(int n, const double *xy, uint32_t c, double width)
{
    float p[32]; for (int i = 0; i < n; i++) { p[2 * i] = SX(xy[2 * i]); p[2 * i + 1] = SY(xy[2 * i + 1]); }
    k_line(&sd->im, p, n, (float)(width * 2), c);
}
static void s_line2(double x0, double y0, double x1, double y1, uint32_t c, double width) { double p[4] = { x0, y0, x1, y1 }; s_line(2, p, c, width); }
static void s_poly(int n, const double *xy, uint32_t c)
{
    float p[32]; for (int i = 0; i < n; i++) { p[2 * i] = SX(xy[2 * i]); p[2 * i + 1] = SY(xy[2 * i + 1]); }
    k_poly(&sd->im, p, n, c);
}
static void s_ellipse(double x0, double y0, double x1, double y1, uint32_t fill, uint32_t outline, int width)
{
    if (fill != NOFILL) k_ellipse(&sd->im, SX(x0), SY(y0), SX(x1), SY(y1), fill);
    if (outline != NOFILL) k_ellipse_outline(&sd->im, SX(x0), SY(y0), SX(x1), SY(y1), outline, width * 2);
}
static void s_rect(double x0, double y0, double x1, double y1, uint32_t fill, uint32_t outline, int width)
{
    float a = SX(x0), b = SY(y0), c = SX(x1), d = SY(y1); int w = width * 2;
    if (fill != NOFILL) k_rect(&sd->im, a, b, c, d, fill);
    if (outline != NOFILL) {
        k_rect(&sd->im, a, b, c, b + w - 1, outline); k_rect(&sd->im, a, d - w + 1, c, d, outline);
        k_rect(&sd->im, a, b, a + w - 1, d, outline); k_rect(&sd->im, c - w + 1, b, c, d, outline);
    }
}
static void s_rrect(double x0, double y0, double x1, double y1, double r, uint32_t fill, uint32_t outline, int width)
{
    float a = SX(x0), b = SY(y0), c = SX(x1), d = SY(y1), rr = (float)(r * 2); int w = outline != NOFILL ? width * 2 : 0;
    if (outline != NOFILL) k_rrect(&sd->im, a, b, c, d, rr, outline);
    if (fill != NOFILL) k_rrect(&sd->im, a + w, b + w, c - w, d - w, rr - w > 0 ? rr - w : 0, fill);
}
static void s_text(double x, double y, const char *s, int size, bool bold, uint32_t c) { k_text(&sd->im, SX(x), SY(y), s, k_font(size * 2, bold), c, "la"); }
static void s_erase(double x0, double y0, double x1, double y1)   /* (fill (0, 0, 0, 0): clear again) */
{
    for (int y = (int)SY(y0); y <= (int)SY(y1); y++) for (int x = (int)SX(x0); x <= (int)SX(x1); x++)
        if (x >= 0 && y >= 0 && x < sd->im.w && y < sd->im.h) sd->im.a[(size_t)y * sd->im.stride + x] = 0;
}

/* a wooden shelf under a ball's path from u0, y0 to u1, y1 */
static void plank(const Item *it, double u0, double y0, double u1, double y1)
{
    double ax = X(it, u0), ay = y0 + BR + 4, bx = X(it, u1), by = y1 + BR + 4;
    s_line2(ax, ay + 2, ax, ay + 14, METAL_LO, 3); s_line2(bx, by + 2, bx, by + 14, METAL_LO, 3);
    s_line2(ax, ay + 1.5, bx, by + 1.5, WOOD_LO, 7);
    s_line2(ax, ay, bx, by, WOOD, 6);
    s_line2(ax, ay - 2.5, bx, by - 2.5, WOOD_HI, 2);
}
static void pivot(const Item *it, double u, double y, double r) { double x = X(it, u); s_ellipse(x - r, y - r, x + r, y + r, METAL_LO, NOFILL, 1); }
static void sorted2(double a, double b, double *lo, double *hi) { *lo = a < b ? a : b; *hi = a < b ? b : a; }

/* ================================================================ the parts */

/* ---- Dominoes */
#define DOM_N 7
#define DOM_GAP 22
#define DOM_U0 46
#define DOM_DH 38
#define DOM_DT 6
static void dominoes_static(Item *it) { plank(it, 0, it->S, SW, it->S); }
static double dominoes_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, DOM_U0 - BR - 1, S, V);
    for (int i = 0; i < DOM_N; i++) it->falls[i] = it->inb.t + i * 0.14;
    double last = DOM_U0 + (DOM_N - 1) * DOM_GAP + DOM_DT;
    it->rest_u = last + BR + 14;
    double t_hit = it->falls[DOM_N - 1] + 0.3 * sqrt(asin(14.0 / DOM_DH) / R2D(80));
    m_init(&it->out, t_hit, it->rest_u, S, 0, 0); roll(&it->out, SW, S, V);
    return it->out.t;
}
static void dominoes_draw(Item *it, double t)
{
    double S = it->S; kfx_group();
    for (int i = 0; i < DOM_N; i++) {
        double a = 0;
        if (t > it->falls[i]) a = fmin(R2D(i < DOM_N - 1 ? 64 : 84), R2D(80) * pow((t - it->falls[i]) / 0.3, 2));
        double pu = DOM_U0 + i * DOM_GAP + DOM_DT, p[8] = { -DOM_DT, 0, 0, 0, 0, -DOM_DH, -DOM_DT, -DOM_DH };
        rpoly(it, pu, S + BR + 1, 4, p, a, it->cols[i]);
    }
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) ball_or(it, &it->out, t, it->rest_u, S, it->colour);
}

/* ---- Seesaw */
#define SS_PU 126
#define SS_ARM 66
#define SS_A0 R2D(15)
#define SS_TT 0.2
static void seesaw_static(Item *it)
{
    double S = it->S; plank(it, 0, S, 56, S); plank(it, 206, S, SW, S);
    double x = X(it, SS_PU), y = S + 52, p[6] = { x, y, x - 13, y + 22, x + 13, y + 22 };
    s_poly(3, p, METAL); pivot(it, SS_PU, y, 4);
}
static double ss_angle(const Item *it, double t)
{
    if (t < it->t_land) return SS_A0;
    return SS_A0 - 2 * SS_A0 * ease((t - it->t_land) / SS_TT);
}
static void ss_on_arm(const Item *it, double s, double a, double lift, double *u, double *y)
{
    *u = SS_PU + s * cos(a) + lift * sin(a); *y = it->S + 52 + s * sin(a) - lift * cos(a);
}
static void ss_ride(const Item *it, const double *p, double tau, double *u, double *y)
{
    double a = ss_angle(it, it->t_land + tau), s_land = p[0];
    double sv = tau < SS_TT ? s_land : s_land + (-SS_ARM + 6 - s_land) * ease((tau - SS_TT) / 0.5);
    ss_on_arm(it, sv, a, BR + 3, u, y);
}
static double seesaw_plan(Item *it, double t)
{
    double S = it->S, PY = S + 52;
    Motion *m = &it->inb;
    m_init(m, t, 0, S, 0, 0); roll(m, 56, S, V);
    fly(m, SS_PU - SS_ARM, PY - SS_PU * tan(SS_A0) - (BR + 3) / cos(SS_A0), tan(SS_A0), NAN, NAN);
    it->t_land = m->t; double s_land = (m->u - SS_PU) / cos(SS_A0);
    path(m, SS_TT + 0.5, ss_ride, it, s_land, 0);
    double t_go = it->t_land + SS_TT * 0.7, u0, y0, vu, vy;
    ss_on_arm(it, SS_ARM - 6, ss_angle(it, t_go), BR + 3, &u0, &y0);
    throw_to(u0, y0, 224, S, S - 42, &vu, &vy);
    m_init(&it->out, t_go, u0, y0, 0, 0); fly(&it->out, 206, S, 0, vu, vy); roll(&it->out, SW, S, V);
    it->t_go = t_go;
    return it->out.t;
}
static void seesaw_draw(Item *it, double t)
{
    double a = ss_angle(it, t), r[8]; kfx_group();
    rectq(2 * SS_ARM, 5, r); rpoly(it, SS_PU, it->S + 52, 4, r, a, WOOD);
    for (int k = 0; k < 2; k++) {
        double s = k ? SS_ARM : -SS_ARM, p[8] = { s - 2, -2, s + 2, -2, s + 2, -11, s - 2, -11 };
        rpoly(it, SS_PU, it->S + 52, 4, p, a, WOOD_LO);
    }
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    double u, y;
    if (t < it->t_go) { ss_on_arm(it, SS_ARM - 6, a, BR + 3, &u, &y); ball(it, true, u, y, it->colour); }
    else if (t < it->t_out) ball_m(it, &it->out, t, it->colour);
}

/* ---- Bucket */
#define BK_BU 96
#define BK_GU 190
#define BK_TOP 12
#define BK_DROP 36
static void bucket_static(Item *it)
{
    double S = it->S, bx0, bx1; plank(it, 0, S, 66, S); plank(it, 150, S - 14, SW, S);
    sorted2(X(it, 80), X(it, 206), &bx0, &bx1);
    s_line2(X(it, 70), S + 20, X(it, 70), S - 86, RGB(196, 200, 204), 4);
    s_line2(bx0, S - 86, bx1, S - 86, METAL, 5);
    for (int k = 0; k < 2; k++) {
        double x = X(it, k ? BK_GU : BK_BU), y = S - 72;
        s_line2(x, S - 86, x, y, METAL, 2);
        s_ellipse(x - 8, y - 8, x + 8, y + 8, METAL, METAL_LO, 2); s_ellipse(x - 2, y - 2, x + 2, y + 2, METAL_LO, NOFILL, 1);
    }
    s_line2(X(it, BK_BU - 8), S - 80, X(it, BK_GU + 8), S - 80, RGB(120, 96, 70), 2);
}
static double bk_sink(const Item *it, double t) { if (t == NONE) return 0; return BK_DROP * ease((t - it->t_land - 0.05) / 0.9); }
static void bk_path(const Item *it, const double *p, double tau, double *u, double *y) { *u = p[0]; *y = p[1] + bk_sink(it, it->t_land + tau); }
static double bucket_plan(Item *it, double t)
{
    double S = it->S, floor_ = S + BK_TOP + 26 - 3 - BR;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, 66, S, V); fly(&it->inb, ANY, floor_, 0, NAN, NAN);
    it->t_land = it->inb.t; double lu = it->inb.u;
    path(&it->inb, 1.0, bk_path, it, lu, floor_);
    it->rest[0] = 178; it->rest[1] = S - 14 + 28 * 14 / 90.0;
    m_init(&it->out, it->t_land + 0.6, it->rest[0], it->rest[1], 0, 0); roll(&it->out, SW, S, 0.0);
    return it->out.t;
}
static void bucket_draw(Item *it, double t)
{
    double S = it->S, k = bk_sink(it, t), top = S + BK_TOP + k, x = X(it, BK_BU);
    kfx_group();
    line(x, S - 72, x, top - 8, 2, RGB(120, 96, 70)); line(x - 13, top, x, top - 9, 1.5, METAL_LO); line(x + 13, top, x, top - 9, 1.5, METAL_LO);
    double a[8] = { x - 17, top, x + 17, top, x + 13, top + 26, x - 13, top + 26 }; polyA(RGB(90, 140, 200), 4, a);
    double b[8] = { x - 17, top, x + 17, top, x + 16, top + 4, x - 16, top + 4 }; polyA(RGB(120, 170, 226), 4, b);
    double gb = S - 14 + (BK_GU - 150) * 14 / 90.0 + BR + 3 - k, gx = X(it, BK_GU);
    kfx_group(); line(gx, S - 72, gx, gb - 30, 2, RGB(120, 96, 70));
    double g[8] = { gx - 3, gb - 30, gx + 3, gb - 30, gx + 3, gb, gx - 3, gb }; polyA(RGB(200, 70, 60), 4, g);
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) ball_or(it, &it->out, t, it->rest[0], it->rest[1], it->colour);
}

/* ---- Hammer (and the balloon's pin: the same swing) */
#define HM_PU 150
#define HM_L 76
#define HM_TH0 R2D(-65)
#define HM_TRIP 112
#define HM_SWING 0.5
static void hammer_static(Item *it)
{
    double S = it->S, py = S - 82; plank(it, 0, S, SW, S);
    s_line2(X(it, HM_PU), py, X(it, HM_PU), py - 14, METAL, 4);
    s_line2(X(it, HM_PU), py - 14, X(it, 214), py - 14, METAL, 4);
    s_line2(X(it, 214), py - 16, X(it, 214), S + 20, RGB(196, 200, 204), 4);
    pivot(it, HM_PU, py, 5);
}
static double swing(double t, double t_rel, double th0, double sw, double back)
{
    if (t < t_rel) return th0;
    double k = t - t_rel;
    if (k < sw) return th0 * cos(M_PI / 2 * k / sw);
    k -= sw;
    return R2D(back) * sin(M_PI * k / 0.6) * exp(-k * 1.6);
}
static double hammer_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, HM_TRIP - BR - 2, S, V);
    it->t_hit = it->inb.t; it->t_rel = it->t_hit + 0.15;
    it->rest_u = HM_PU + 11 + BR + 1;
    m_init(&it->out, it->t_rel + HM_SWING, it->rest_u, S, 0, 0); roll(&it->out, SW, S, V * 1.3);
    return it->out.t;
}
static void tripper(const Item *it, double t, double tu0, double len, double *trip)   /* (the little red lever a ball trips) */
{
    *trip = t < it->t_hit ? 0.0 : R2D(60) * ease((t - it->t_hit) / 0.15);
    double p[8] = { -2, 0, 2, 0, 2, -len, -2, -len };
    kfx_group(); rpoly(it, tu0, it->S + BR + 3, 4, p, *trip, RGB(200, 70, 60));
}
static void hammer_draw(Item *it, double t)
{
    double S = it->S, th = swing(t, it->t_rel, HM_TH0, HM_SWING, 16), px = X(it, HM_PU), py = S - 82;
    double hu = HM_PU + HM_L * sin(th), hy = py + HM_L * cos(th), r[8];
    kfx_group(); line(px, py, X(it, hu), hy, 4, WOOD_LO);
    rectq(24, 16, r); rpoly(it, hu, hy, 4, r, -th, RGB(90, 96, 110)); rectq(22, 4, r); rpoly(it, hu, hy - 5, 4, r, -th, RGB(150, 156, 170));
    double trip; tripper(it, t, HM_TRIP, 20, &trip);
    if (t < it->t_rel) { double tu = HM_TRIP + 20 * sin(trip), ty = S + BR + 3 - 20 * cos(trip); line(X(it, tu), ty, X(it, hu), hy - 8, 1.2, RGB(110, 96, 80)); }
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) ball_or(it, &it->out, t, it->rest_u, S, it->colour);
}

/* ---- Car */
#define CAR_U0 56
#define CAR_LEN 50
#define CAR_T 1.3
static void car_static(Item *it) { plank(it, 0, it->S, SW, it->S); }
static double car_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, CAR_U0 - BR - 1, S, V);
    it->t_hit = it->inb.t; it->rest_u = 206; it->D = it->rest_u - BR - 1 - (CAR_U0 + CAR_LEN);
    m_init(&it->out, it->t_hit + CAR_T, it->rest_u, S, 0, 0); roll(&it->out, SW, S, V * 1.2);
    return it->out.t;
}
static void car_draw(Item *it, double t)
{
    double S = it->S, k = 0;
    if (t > it->t_hit) k = fmin(1.0, pow((t - it->t_hit) / CAR_T, 2)) * it->D;
    double u0 = CAR_U0 + k, base = S + BR + 4, L = CAR_LEN;
    kfx_group();
    double a[8] = { u0, base - 8, u0 + L, base - 8, u0 + L, base - 20, u0, base - 20 }; polyU(it, it->body, 4, a);
    double b[8] = { u0 + 12, base - 20, u0 + 36, base - 20, u0 + 31, base - 31, u0 + 16, base - 31 }; polyU(it, mixc(it->body, RGB(255, 255, 255), 0.25), 4, b);
    double c[8] = { u0 + 18, base - 21, u0 + 30, base - 21, u0 + 27, base - 29, u0 + 19, base - 29 }; polyU(it, RGB(200, 230, 250), 4, c);
    double spin = k / 6;
    for (int i = 0; i < 2; i++) {
        double x = X(it, i ? u0 + L - 11 : u0 + 11);
        dot(x, base - 6, 6.5, RGB(40, 40, 46)); dot(x, base - 6, 2.5, RGB(200, 200, 206));
        line(x - 5 * cos(spin), base - 6 - 5 * sin(spin), x + 5 * cos(spin), base - 6 + 5 * sin(spin), 1.4, RGB(150, 150, 156));
    }
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) ball_or(it, &it->out, t, it->rest_u, S, it->colour);
}

/* ---- Funnel and trampoline */
#define FN_FU 82
#define FN_TU 158
#define FN_SPIN 2.4
static void funnel_static(Item *it)
{
    double S = it->S, a, b, s0, s1; plank(it, 0, S, 40, S); plank(it, 84, S + 48, 136, S + 58); plank(it, 204, S, SW, S);
    sorted2(X(it, FN_FU - 42), X(it, FN_FU + 42), &a, &b); sorted2(X(it, FN_FU - 6), X(it, FN_FU + 6), &s0, &s1);
    double p[8] = { a, S + 14, b, S + 14, s1, S + 38, s0, S + 38 }; s_poly(4, p, RGB(150, 196, 214));
    s_rect(s0, S + 38, s1, S + 44, RGB(120, 170, 190), NOFILL, 1);
    s_ellipse(a, S + 9, b, S + 19, RGB(120, 170, 190), RGB(90, 140, 160), 2);
    for (int k = 0; k < 2; k++) { double u = FN_TU + (k ? 22 : -22); s_line2(X(it, u), S + 64, X(it, u), S + 80, METAL_LO, 3); }
}
static void fn_spiral(const Item *it, const double *p, double tau, double *u, double *y)
{
    double S = it->S, k = tau / FN_SPIN, yc = S + 12 + 22 * pow(k, 1.5);
    double r = fmax(1.0, (42 - (yc - S - 14) * 36 / 24) - BR - 2) * (1 - 0.15 * k);
    double ph = M_PI + 2 * M_PI * 4 * pow(k, 1.3);
    double pu = FN_FU + r * cos(ph), py = yc + 0.22 * r * sin(ph);
    if (tau < 0.25) { double q = tau / 0.25; pu = p[0] + (pu - p[0]) * q; py = S + 12 + (py - S - 12) * q; }
    *u = pu; *y = py;
}
static void bounce(const Item *it, const double *p, double tau, double *u, double *y) { (void)it; *u = p[0]; *y = p[1] + 6 * sin(M_PI * tau / 0.12); }
static void spring_path(const Item *it, const double *p, double tau, double *u, double *y) { *u = p[0]; *y = it->S + 44 + 8 * sin(M_PI * tau / 0.12); }
static double funnel_plan(Item *it, double t, uint32_t colour)
{
    double S = it->S; Motion *m = &it->m; (void)colour;
    m_init(m, t, 0, S, 0, 0); roll(m, 40, S, V); fly(m, ANY, S + 12, 0, NAN, NAN);
    path(m, FN_SPIN, fn_spiral, it, m->u, 0);
    m->u = FN_FU; m->y = S + 36;
    fly(m, ANY, S + 48, 0, 0.0, 30.0); roll(m, 136, S + 58, NAN);
    double bed = S + 66 - BR - 2;
    fly(m, ANY, bed, 0, NAN, NAN);
    it->t_bounce = m->t; double bu = m->u, vu, vy;
    path(m, 0.12, bounce, it, bu, bed);
    throw_to(bu, bed, 224, S, S - 58, &vu, &vy);
    fly(m, 204, S, 0, vu, vy); roll(m, SW, S, V);
    return m->t;
}
static void funnel_draw(Item *it, double t)
{
    double S = it->S, dip = 0;
    if (t >= it->t_bounce && t < it->t_bounce + 0.12) dip = 6 * sin(M_PI * (t - it->t_bounce) / 0.12);
    kfx_group();
    double a = X(it, FN_TU - 24), b = X(it, FN_TU + 24), m = X(it, FN_TU);
    line(a, S + 64, m, S + 66 + dip, 3, RGB(40, 40, 50)); line(m, S + 66 + dip, b, S + 64, 3, RGB(40, 40, 50));
    dot(a, S + 64, 3, RGB(220, 60, 60)); dot(b, S + 64, 3, RGB(220, 60, 60));
    if (t >= it->t_in && t < it->t_out) ball_m(it, &it->m, t, it->c_in);
}

/* ---- the start: a hand comes in from the left and drops the first ball onto a little ramp */
static void starter_static(Item *it)
{
    double S = it->S;
    s_line2(0, S - 14 + BR + 4, 40, S + BR + 4, WOOD, 6);
    s_line2(0, S - 14 + BR + 1.5, 40, S + BR + 1.5, WOOD_HI, 2);
}
static double starter_plan(Item *it, double t)
{
    double S = it->S; it->t0 = t; it->c_in = it->colour;
    m_init(&it->m, t + 1.0, 22, S - 54, 0, 0); fly(&it->m, ANY, S - 14, 14 / 40.0, NAN, NAN); roll(&it->m, 40, S, 60.0);
    return it->m.t;
}
static double hand_x(const Item *it, double t)
{
    if (t == NONE) return -60;
    double k = t - it->t0;
    return -60 + 86 * (ease(k / 0.8) - ease((k - 1.4) / 0.8));
}
static void starter_draw(Item *it, double t)
{
    double S = it->S, hx = hand_x(it, t), y = S - 54;
    if (hx > -50) {
        bool opened = t >= it->t0 + 1.0;
        kfx_group();
        double a[8] = { -10, y - 28, hx - 12, y - 28, hx - 12, y - 10, -10, y - 10 }; polyA(RGB(70, 110, 190), 4, a);
        double b[8] = { hx - 16, y - 30, hx - 10, y - 30, hx - 10, y - 8, hx - 16, y - 8 }; polyA(RGB(240, 240, 240), 4, b);
        ell(hx, y - 17, 14, 10, RGB(250, 250, 250), 0);
        static const int DX[3] = { -9, -1, 7 };
        for (int i = 0; i < 3; i++) ell(hx + DX[i] + (i - 1) * (opened ? 5 : 0), y - 9 + (opened ? 0 : 5), 3.6, 7, RGB(250, 250, 250), 0);
    }
    if (t == NONE) return;
    if (t < it->t0 + 1.0) { if (hx > -50) ball(it, true, hx, y, it->c_in); }      /* (held under the fingers) */
    else if (t < it->t_out) ball_m(it, &it->m, t, it->c_in);
}

/* ---- the tube: down from the top row to the bottom one */
static void chute_static(Item *it)
{
    (void)it;
    s_rect(768, S1 - 14, 794, S2 + 16, RGB(206, 226, 236), RGB(140, 160, 176), 2);
    s_line2(773, S1 - 10, 773, S2 + 6, RGB(250, 252, 255), 2);
    s_line2(756, S1 + BR + 4, 772, S1 + BR + 4, WOOD, 6); s_line2(756, S2 + BR + 4, 772, S2 + BR + 4, WOOD, 6);
}
#define CH_T ((S2 - 8 - S1) / 300.0)
static void chute_f(double tau, double *x, double *y)
{
    if (tau < 0.12) { *x = 760 + 21 * tau / 0.12; *y = S1 + 40 * pow(tau / 0.12, 2) * 0.2; return; }
    if (tau < 0.12 + CH_T) { *x = 781; *y = S1 + 8 + 300 * (tau - 0.12) * (S2 - 8 - S1 - 8) / (300 * CH_T); return; }
    double k = (tau - 0.12 - CH_T) / 0.12; *x = 781 - 21 * k; *y = S2 - 8 + 8 * k;
}
static double chute_plan(Item *it, double t, uint32_t colour) { it->c_in = colour; return t + 0.24 + CH_T; }
static void chute_draw(Item *it, double t)
{
    if (t >= it->t_in && t < it->t_out) {
        double x, y; chute_f(t - it->t_in, &x, &y);
        kfx_group(); dot(x, y, BR, it->c_in); dot(x - 2.5, y - 2.5, 2.6, mixc(it->c_in, RGB(255, 255, 255), 0.6));
    }
}

/* ---- Darts */
#define DA_BU 188
#define DA_HY -62
#define DA_KL 62
static void darts_static(Item *it)
{
    double S = it->S, x0, x1, hy = S + DA_HY; plank(it, 0, S, SW, S);
    sorted2(X(it, 62), X(it, 90), &x0, &x1);
    s_rrect(x0, S - 24, x1, S + 10, 3, RGB(70, 120, 200), RGB(40, 80, 150), 2);
    s_line2(X(it, DA_BU), hy, X(it, DA_BU), hy - 10, METAL, 4);
    s_line2(X(it, DA_BU), hy - 10, X(it, 228), hy - 10, METAL, 4);
    s_line2(X(it, 228), hy - 12, X(it, 228), S + 20, RGB(196, 200, 204), 4);
    pivot(it, DA_BU, hy, 4);
}
static double da_angle(const Item *it, double t)
{
    if (t < it->t_thunk) return 0;
    double k = t - it->t_thunk; return 0.45 * sin(M_PI * k / 0.5) * exp(-k * 1.8);
}
static double darts_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, 62 - BR - 1, S, V);
    it->t_fire = it->inb.t + 0.08; it->t_thunk = it->t_fire + 0.32;
    it->rest_u = DA_BU + 3 + BR;
    m_init(&it->out, it->t_thunk + 0.02, it->rest_u, S, 0, 0); roll(&it->out, SW, S, V * 1.3);
    return it->out.t;
}
static void darts_draw(Item *it, double t)
{
    double S = it->S, a = da_angle(it, t), hy = S + DA_HY;
#define ON(r, U, Y) (U = DA_BU + (r) * sin(a), Y = hy + (r) * cos(a))
    double bu, by, ku, ky, mu, my; ON(26, bu, by); ON(DA_KL, ku, ky); ON(46, mu, my);
#undef ON
    kfx_group();
    line(X(it, DA_BU), hy, X(it, bu), by - 22, 2, RGB(90, 80, 70));
    line(X(it, mu), my, X(it, ku), ky, 4, WOOD_LO);
    static const struct { double r; uint32_t c; } RINGS[6] = { { 22, RGB(30, 30, 34) }, { 18, RGB(236, 224, 190) }, { 13, RGB(200, 50, 50) },
                                                                { 9, RGB(236, 224, 190) }, { 5, RGB(40, 140, 70) }, { 2, RGB(200, 50, 50) } };
    for (int i = 0; i < 6; i++) dot(X(it, bu), by, RINGS[i].r, RINGS[i].c);
    double tu, ty;                                                  /* the dart: on the launcher, flying, or stuck in the board */
    if (t < it->t_fire) { tu = 92; ty = S - 30; }
    else if (t < it->t_thunk) {
        double k = (t - it->t_fire) / (it->t_thunk - it->t_fire);
        tu = 92 + (bu - 2 - 92) * k; ty = S - 30 + (by - S + 30) * k - 14 * sin(M_PI * k);
    } else { tu = bu - 2; ty = by; }
    kfx_group();
    line(X(it, tu - 26), ty, X(it, tu - 4), ty, 2, RGB(230, 200, 60)); line(X(it, tu - 4), ty, X(it, tu), ty, 1.4, RGB(190, 190, 196));
    double f1[6] = { X(it, tu - 26), ty, X(it, tu - 31), ty - 6, X(it, tu - 20), ty }; polyA(RGB(220, 50, 50), 3, f1);
    double f2[6] = { X(it, tu - 26), ty, X(it, tu - 31), ty + 6, X(it, tu - 20), ty }; polyA(RGB(220, 50, 50), 3, f2);
    double push = t < it->inb.t ? 0.0 : 5.0;
    kfx_group(); line(X(it, 55 + push), S - 2, X(it, 62), S - 2, 3, RGB(200, 60, 50));
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) ball_or(it, &it->out, t, it->rest_u, S, it->colour);
}

/* ---- Candle */
#define CN_MU 72
#define CN_CU 100
#define CN_NU 176
static void candle_static(Item *it)
{
    double S = it->S, x = X(it, CN_CU), x0, x1, a, b; plank(it, 0, S, 70, S); plank(it, 150, S - 12, SW, S);
    s_line2(x - 14, S + 37, x + 14, S + 37, WOOD_LO, 4); s_line2(x, S + 39, x, S + 54, METAL_LO, 3);
    sorted2(X(it, CN_CU - 6), X(it, CN_CU + 6), &x0, &x1);
    s_rect(x0, S + 2, x1, S + 35, it->body, NOFILL, 1); s_line2(x0 + 2, S + 4, x0 + 2, S + 33, mixc(it->body, RGB(255, 255, 255), 0.4), 2);
    s_line2(x, S + 2, x, S - 1, RGB(40, 40, 40), 2);
    sorted2(X(it, CN_CU - 12), X(it, CN_NU + 14), &a, &b);
    s_line2(a, S - 98, b, S - 98, METAL, 5);
    for (int k = 0; k < 2; k++) {
        double px = X(it, k ? CN_NU : CN_CU); s_line2(px, S - 98, px, S - 88, METAL, 2);
        s_ellipse(px - 7, S - 95, px + 7, S - 81, METAL, METAL_LO, 2);
    }
    s_line2(X(it, CN_CU), S - 95, X(it, CN_NU), S - 95, RGB(120, 96, 70), 2);
    double hx = X(it, CN_CU); s_ellipse(hx - 3, S - 25, hx + 3, S - 19, METAL_LO, NOFILL, 1);
    double mx0, mx1; sorted2(X(it, 68), X(it, 78), &mx0, &mx1); s_rect(mx0, S + 8, mx1, S + 16, RGB(200, 160, 110), NOFILL, 1);
}
static double candle_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, CN_MU - 3 - BR, S, V);
    it->t_hit = it->inb.t; it->t_lit = it->t_hit + 0.32; it->t_burn = it->t_lit + 1.5;
    it->hang[0] = CN_NU; it->hang[1] = S - 42;
    m_init(&it->out, it->t_burn + 0.05, it->hang[0], it->hang[1], 0, 0);
    fly(&it->out, ANY, S - 12 - 150 * 12 / 90.0, 12 / 90.0, NAN, NAN); roll(&it->out, SW, S, NAN);
    it->t_land = it->out.segs[0].t0 + it->out.segs[0].dur;
    return it->out.t;
}
static void candle_draw(Item *it, double t)
{
    double S = it->S, now = t == NONE ? it->now : t;
    double a = t < it->t_hit ? R2D(-12) : R2D(-12 + 74 * ease((t - it->t_hit) / 0.3)), bx = X(it, CN_MU), by = S + 10;
    double hu = CN_MU + 26 * sin(a), hy = S + 10 - 26 * cos(a);
    kfx_group(); line(bx, by, X(it, hu), hy, 2.4, RGB(236, 206, 150));
    bool burnt = t > it->t_lit + 0.9;
    dot(X(it, hu), hy, 3.2, burnt ? RGB(40, 36, 34) : RGB(210, 40, 40));
    if (t > it->t_hit + 0.12 && t < it->t_lit + 0.9) { kfx_group(); flame(X(it, hu), hy - 2, 5, now, 0); }
    if (t >= it->t_lit) { kfx_group(); flame(X(it, CN_CU), S - 1, t < it->t_burn + 0.3 ? 9 : 7, now, 0); }
    kfx_group(); double cx = X(it, CN_CU), nx = X(it, CN_NU);      /* the string: up from the hook, over the pulleys, down to the net */
    if (t < it->t_burn) {
        line(cx, S - 22, cx, S - 88, 1.6, RGB(120, 96, 70)); line(nx, S - 88, nx, S - 54, 1.6, RGB(120, 96, 70));
        if (t > it->t_lit + 0.8) { kfx_shade(512); dot(cx, S - 22, 2.6, RGB(255, 150, 40)); kfx_shade(256); }
    } else if (t < it->t_burn + 0.15) { double k = (t - it->t_burn) / 0.15; line(cx, S - 22 - 66 * k, cx, S - 88, 1.6, RGB(120, 96, 70)); }
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) {
        double pu, py; if (!m_at(&it->out, t, &pu, &py)) { pu = it->hang[0]; py = it->hang[1]; }
        uint32_t nc = RGB(90, 70, 50); double x = X(it, pu), y = py;
        if (t < it->t_land) { kfx_group(); line(x, y - 12, x - BR, y, 1, nc); line(x, y - 12, x + BR, y, 1, nc); line(x, y - 12, x, y + BR, 1, nc); }
        ball(it, true, pu, py, it->colour);
        if (t < it->t_land) { line(x - BR, y + 2, x + BR, y + 2, 1, nc); line(x - 6, y + 6, x + 6, y + 6, 1, nc); }
    }
}

/* ---- RC car */
#define RC_CU0 86
#define RC_LEN 46
#define RC_T 0.9
static void rccar_static(Item *it)
{
    double S = it->S, x0, x1; plank(it, 0, S, 40, S); plank(it, 42, S + 24, 76, S + 24); plank(it, 80, S, SW, S);
    sorted2(X(it, 46), X(it, 72), &x0, &x1);
    s_rrect(x0, S + 24, x1, S + 35, 3, RGB(60, 64, 76), NOFILL, 1);
    s_line2(X(it, 68), S + 24, X(it, 68), S + 2, RGB(40, 40, 46), 2); s_ellipse(X(it, 68) - 2, S, X(it, 68) + 2, S + 4, RGB(40, 40, 46), NOFILL, 1);
}
static double rccar_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, 40, S, V); fly(&it->inb, ANY, S + 23 - BR, 0, NAN, NAN);
    it->t_press = it->inb.t; it->t_go = it->t_press + 0.25;
    it->rest_u = 214; it->D = it->rest_u - BR - 1 - (RC_CU0 + RC_LEN);
    m_init(&it->out, it->t_go + RC_T, it->rest_u, S, 0, 0); roll(&it->out, SW, S, V * 1.4);
    return it->out.t;
}
static void rccar_draw(Item *it, double t)
{
    double S = it->S; bool pressed = t >= it->t_press;
    kfx_group(); ell(X(it, 58), S + 23, 4, pressed ? 1.5 : 3, RGB(220, 40, 40), 0);
    if (pressed && t < it->t_press + 0.9) {
        kfx_group(); kfx_shade(512);
        for (int i = 0; i < 3; i++) { double k = (t - it->t_press) * 2.2 - i * 0.3; if (0 < k && k < 1) { kfx_alpha((int)(200 * (1 - k))); ring(X(it, 68), S + 2, 4 + 26 * k, 1.6, RGB(90, 200, 250)); } }
        kfx_alpha(256); kfx_shade(256);
    }
    double x = 0, p = 0;
    if (t > it->t_go) { double k = (t - it->t_go) / RC_T; x = it->D * fmin(1.0, k * k); p = k < 0.7 ? -0.32 * sin(M_PI * fmin(1.0, k / 0.7)) : 0.0; }
    double ru = RC_CU0 + 9 + x, ay = S + 5;
    kfx_group();
    double body[12] = { -9, -4, 40, -2, 40, -8, 28, -13, 6, -15, -9, -12 }; rpoly(it, ru, ay, 6, body, p, it->body);
    double win[8] = { 10, -14, 24, -13, 19, -20, 13, -20 }; rpoly(it, ru, ay, 4, win, p, RGB(190, 226, 250));
    double back[8] = { -9, -12, -4, -12, -6, -20, -12, -20 }; rpoly(it, ru, ay, 4, back, p, mixc(it->body, 0, 0.3));
    double au, ayy; arm_pt(ru, ay, -6, p, 15, &au, &ayy);
    double wob = x > 0 ? 0.25 * sin((t == NONE || t == 0 ? it->now : t) * 14) : 0.05 * sin(it->now * 2);
    line(X(it, au), ayy, X(it, au - 6 + 20 * sin(wob - 0.3)), ayy - 20, 1.2, RGB(40, 40, 46));
    double spin = x / 7;
    for (int k = 0; k < 2; k++) {
        double wu, wy; arm_pt(ru, ay, k ? 32 : 0, p, 0, &wu, &wy);
        dot(X(it, wu), wy, 7, RGB(34, 34, 40)); dot(X(it, wu), wy, 3, RGB(210, 210, 216));
        line(X(it, wu) - 5 * cos(spin), wy - 5 * sin(spin), X(it, wu) + 5 * cos(spin), wy + 5 * sin(spin), 1.3, RGB(150, 150, 156));
    }
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) ball_or(it, &it->out, t, it->rest_u, S, it->colour);
}

/* ---- Balloon pop */
#define BP_PU 194
#define BP_L 62
#define BP_TH0 R2D(-70)
#define BP_TRIP 100
#define BP_SWING 0.45
#define BP_BU 194
static double bp_yp(const Item *it, double u) { return it->S - 12 + (u - 140) * 12 / 100.0; }
static void balloon_static(Item *it)
{
    double S = it->S, py = S - 84; plank(it, 0, S, 124, S); plank(it, 140, S - 12, SW, S);
    s_line2(X(it, BP_PU), py, X(it, BP_PU), py - 12, METAL, 4);
    s_line2(X(it, BP_PU), py - 12, X(it, 230), py - 12, METAL, 4);
    s_line2(X(it, 230), py - 14, X(it, 230), S + 20, RGB(196, 200, 204), 4);
    pivot(it, BP_PU, py, 5);
}
static double balloon_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, BP_TRIP - BR - 2, S, V);
    it->t_hit = it->inb.t; it->t_rel = it->t_hit + 0.15;
    it->t_pop = it->t_rel + BP_SWING * 2 / M_PI * acos(-0.6 / BP_TH0);
    it->bc[0] = BP_BU; it->bc[1] = bp_yp(it, BP_BU) + BR + 4 - 15;
    it->rest[0] = 172; it->rest[1] = bp_yp(it, 172);
    m_init(&it->out, it->t_pop + 0.05, it->rest[0], it->rest[1], 0, 0); roll(&it->out, SW, S, 0.0);
    return it->out.t;
}
static void balloon_draw(Item *it, double t)
{
    double S = it->S, th = swing(t, it->t_rel, BP_TH0, BP_SWING, 14), px = X(it, BP_PU), py = S - 84;
    double eu = BP_PU + BP_L * sin(th), ey = py + BP_L * cos(th), tu = BP_PU + (BP_L + 12) * sin(th), ty = py + (BP_L + 12) * cos(th);
    kfx_group(); line(px, py, X(it, eu), ey, 4, WOOD_LO); line(X(it, eu), ey, X(it, tu), ty, 1.4, RGB(200, 204, 214)); dot(X(it, eu), ey, 3.4, RGB(230, 60, 60));
    double trip; tripper(it, t, BP_TRIP, 20, &trip);
    if (t < it->t_rel) { double qu = BP_TRIP + 20 * sin(trip), qy = S + BR + 3 - 20 * cos(trip); line(X(it, qu), qy, X(it, eu), ey, 1.2, RGB(110, 96, 80)); }
    double bu = it->bc[0], by = it->bc[1], bx = X(it, bu);
    if (t < it->t_pop) {
        kfx_group(); double wob = 0.6 * sin(it->now * 2.1);
        line(bx, by + 15, X(it, bu - 6), S + 6, 1, RGB(90, 90, 90));
        ell(bx, by + wob, 13, 15, it->body, 0); ell(bx - 4, by - 6 + wob, 3, 5, mixc(it->body, RGB(255, 255, 255), 0.5), -0.4);
        double k[6] = { bx - 3, by + 17 + wob, bx + 3, by + 17 + wob, bx, by + 13 + wob }; polyA(mixc(it->body, 0, 0.2), 3, k);
    } else if (t < it->t_pop + 0.5) {
        double k = (t - it->t_pop) / 0.5; kfx_group(); kfx_shade(512);
        for (int i = 0; i < 8; i++) {
            double a = i * M_PI / 4, r0 = 10 + 14 * k, r1 = 18 + 18 * k;
            kfx_alpha((int)(255 * (1 - k))); line(bx + r0 * cos(a), by + r0 * sin(a), bx + r1 * cos(a), by + r1 * sin(a), 2, RGB(250, 230, 120));
        }
        kfx_alpha(256); kfx_shade(256);
        for (int i = 0; i < 6; i++) dot(bx + it->shreds[i][0] * 40 * k, by + it->shreds[i][1] * 50 * k + 120 * k * k, 2.5, it->body);
    }
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) ball_or(it, &it->out, t, it->rest[0], it->rest[1], it->colour);
}

/* ---- Balloon rocket */
#define RK_GU 204
#define RK_GY -72
#define RK_GL 77
#define RK_B0 92
#define RK_B1 186
#define RK_T 0.7
static double rk_yp(const Item *it, double u) { return it->S - 12 + (u - 150) * 12 / 90.0; }
static void rocket_static(Item *it)
{
    double S = it->S; plank(it, 0, S, 80, S); plank(it, 150, S - 12, SW, S);
    s_line2(X(it, 40), S - 62, X(it, 40), S + 20, RGB(196, 200, 204), 4); s_line2(X(it, 232), S - 62, X(it, 232), S + 20, RGB(196, 200, 204), 4);
    s_line2(X(it, 40), S - 56, X(it, 232), S - 56, RGB(150, 130, 100), 1);
    s_line2(X(it, 232), S + RK_GY, X(it, RK_GU), S + RK_GY, METAL, 4);
    pivot(it, RK_GU, S + RK_GY, 4);
}
static double rocket_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, 58 - BR - 2, S, V);
    it->t_hit = it->inb.t; it->t_go = it->t_hit + 0.2; it->t_gate = it->t_go + RK_T;
    it->rest[0] = 192; it->rest[1] = rk_yp(it, 192);
    m_init(&it->out, it->t_gate + 0.12, it->rest[0], it->rest[1], 0, 0); roll(&it->out, SW, S, 0.0);
    return it->out.t;
}
static void rocket_draw(Item *it, double t)
{
    double S = it->S, a = t < it->t_gate ? 0.0 : R2D(50) * ease((t - it->t_gate) / 0.25), gy = S + RK_GY;
    kfx_group(); line(X(it, RK_GU), gy, X(it, RK_GU + RK_GL * sin(a)), gy + RK_GL * cos(a), 4, RGB(200, 70, 60));
    double trip; tripper(it, t, 58, 18, &trip);
    double k = t < it->t_go ? 0.0 : fmin(1.0, pow((t - it->t_go) / RK_T, 2)), bu = RK_B0 + (RK_B1 - RK_B0) * k;
    double sag = t < it->t_gate ? 0.0 : ease((t - it->t_gate) / 1.0);
    double rx = 22 - 7 * k - 5 * sag, ry = 13 - 3 * k - 3 * sag, by = S - 40 + 4 * sag;
    kfx_group(); double bx = X(it, bu);
    line(X(it, bu - 9), S - 56, X(it, bu + 9), S - 56, 3, RGB(240, 240, 240));
    line(X(it, bu - 5), S - 55, X(it, bu - 5), by - ry + 2, 1, RGB(180, 180, 180)); line(X(it, bu + 5), S - 55, X(it, bu + 5), by - ry + 2, 1, RGB(180, 180, 180));
    ell(bx, by, rx, ry, it->body, 0); ell(X(it, bu + 6), by - 5, 5, 3, mixc(it->body, RGB(255, 255, 255), 0.5), 0);
    double nu = bu - rx, n[6] = { X(it, nu + 2), by - 3, X(it, nu + 2), by + 3, X(it, nu - 5), by };
    polyA(mixc(it->body, 0, 0.2), 3, n);
    if (t < it->t_go) {
        double c[8] = { X(it, nu - 7), by - 5, X(it, nu - 3), by - 5, X(it, nu - 3), by + 5, X(it, nu - 7), by + 5 }; polyA(RGB(60, 60, 70), 4, c);
        double qu = 58 + 18 * sin(trip), qy = S + BR + 3 - 18 * cos(trip);
        line(X(it, qu), qy, X(it, nu - 5), by + 5, 1.1, RGB(110, 96, 80));
    } else if (t < it->t_gate + 0.4) {
        kfx_group(); kfx_shade(512);
        for (int i = 0; i < 4; i++) {
            double q = fmod((t - it->t_go) * 3 + i / 4.0, 1);
            kfx_alpha((int)(150 * (1 - q))); dot(X(it, nu - 6 - 26 * q), by + (i - 1.5) * 3 * q, 2 + 3 * q, RGB(250, 250, 255));
        }
        kfx_alpha(256); kfx_shade(256);
    }
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) ball_or(it, &it->out, t, it->rest[0], it->rest[1], it->colour);
}

/* ---- Duck */
#define DK_JU 80
#define DK_TU0 92
#define DK_TU1 176
#define DK_DU 132
#define DK_LOW 56
#define DK_HIGH 14
static void duck_static(Item *it)
{
    double S = it->S, a = X(it, DK_TU0), b = X(it, DK_TU1); plank(it, 0, S, 80, S); plank(it, 178, S, SW, S);
    double p[8] = { a, S + 12, a, S + 64, b, S + 64, b, S + 12 }; s_line(4, p, RGB(150, 170, 190), 4);
    for (int k = 0; k < 2; k++) { double u = k ? DK_TU1 - 8 : DK_TU0 + 8; s_line2(X(it, u), S + 64, X(it, u), S + 72, METAL_LO, 3); }
}
static double dk_level(const Item *it, double t) { if (t < it->t_fill) return it->S + DK_LOW; return it->S + DK_LOW - (DK_LOW - DK_HIGH) * ease((t - it->t_fill) / 2.4); }
static double duck_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, DK_JU - 24 - BR - 1, S, V);
    it->t_hit = it->inb.t; it->t_fill = it->t_hit + 0.5;
    it->t_up = it->t_fill + 2.4 * ease_inv((DK_LOW - 19.0) / (DK_LOW - DK_HIGH));
    m_init(&it->out, it->t_up, DK_DU + 6, S, 0, 0); roll(&it->out, SW, S, V * 0.9);
    return it->out.t;
}
static void duck_draw(Item *it, double t)
{
    double S = it->S, a = t < it->t_hit ? 0.0 : R2D(100) * ease((t - it->t_hit) / 0.5), lv = dk_level(it, t);
    kfx_group();
    double j1[8] = { -24, 0, 0, 0, 0, -30, -24, -30 }; rpoly(it, DK_JU, S + 12, 4, j1, a, RGB(226, 232, 240));
    double j2[6] = { 0, -30, 6, -34, 0, -24 }; rpoly(it, DK_JU, S + 12, 3, j2, a, RGB(226, 232, 240));
    double j3[8] = { -24, -24, -29, -22, -29, -10, -24, -8 }; rpoly(it, DK_JU, S + 12, 4, j3, a, RGB(200, 206, 216));
    if (a < 0.3) { double j4[8] = { -22, -2, -2, -2, -2, -20, -22, -20 }; rpoly(it, DK_JU, S + 12, 4, j4, a, RGB(110, 170, 235)); }
    if (t > it->t_hit + 0.35 && t < it->t_fill + 2.2) {
        double su = DK_JU + 4 * cos(a) + 32 * sin(a), sy = S + 12 + 4 * sin(a) - 32 * cos(a);
        kfx_alpha(200); line(X(it, su), sy, X(it, su), lv, 3.5, RGB(110, 170, 235)); kfx_alpha(256);
    }
    kfx_group(); kfx_alpha(180);
    double w[8] = { DK_TU0 + 2, lv, DK_TU1 - 2, lv, DK_TU1 - 2, S + 62, DK_TU0 + 2, S + 62 }; polyU(it, RGB(110, 170, 235), 4, w);
    kfx_alpha(256);
    double bob = t > it->t_fill ? 1.2 * sin(it->now * 2.4) : 0.0, dy = lv - 3 + bob, du = DK_DU;
    ell(X(it, du), dy, 17, 9, RGB(250, 214, 60), 0);
    double tl[6] = { du + 14, dy - 4, du + 22, dy - 9, du + 16, dy + 2 }; polyU(it, RGB(250, 214, 60), 3, tl);
    dot(X(it, du - 12), dy - 12, 7.5, RGB(250, 214, 60)); ell(X(it, du - 20), dy - 11, 4.5, 2.4, RGB(240, 130, 30), 0); dot(X(it, du - 14), dy - 14, 1.5, RGB(20, 20, 20));
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) {
        if (t >= it->t_up) ball_m(it, &it->out, t, it->colour);
        else ball(it, true, du + 6, dy - 16, it->colour);
    }
}

/* ---- Mousetrap */
#define MT_PU 106
#define MT_BL 26
static void mousetrap_static(Item *it)
{
    double S = it->S, x0, x1; plank(it, 0, S, SW, S);
    sorted2(X(it, 58), X(it, 132), &x0, &x1); s_rect(x0, S + 4, x1, S + 10, RGB(214, 176, 120), RGB(170, 130, 80), 1);
    sorted2(X(it, 62), X(it, 76), &x0, &x1); s_rect(x0, S + 2, x1, S + 4, METAL, NOFILL, 1);
    double x = X(it, MT_PU); s_ellipse(x - 5, S - 2, x + 5, S + 8, NOFILL, RGB(140, 146, 156), 2);
}
static double mousetrap_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, 63 - BR, S, V);
    it->t_snap = it->inb.t + 0.05; it->rest_u = 136;
    m_init(&it->out, it->t_snap + 0.091, it->rest_u, S, 0, 0); roll(&it->out, SW, S, V * 1.6);
    return it->out.t;
}
static void mousetrap_draw(Item *it, double t)
{
    double S = it->S, f = t < it->t_snap ? M_PI : M_PI * (1 - fmin(1.0, pow((t - it->t_snap) / 0.1, 1.5)));
    double eu = MT_PU + MT_BL * cos(f), ey = S + 3 - MT_BL * sin(f);
    kfx_group(); line(X(it, MT_PU), S + 3, X(it, eu), ey, 2.6, RGB(190, 196, 206));
    line(X(it, eu), ey - 2, X(it, eu), ey + 2, 2.6, RGB(190, 196, 206));
    double hop = 0;
    if (t > it->t_snap) { double k = (t - it->t_snap) / 0.45; hop = k < 1 ? 26 * sin(M_PI * k) : 0.0; }
    kfx_group();
    double c[6] = { X(it, 64), S + 2 - hop, X(it, 76), S + 2 - hop, X(it, 76), S - 7 - hop }; polyA(RGB(250, 210, 60), 3, c);
    dot(X(it, 72), S - 1 - hop, 1.3, RGB(220, 170, 40));
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) ball_or(it, &it->out, t, it->rest_u, S, it->colour);
}

/* ---- Catapult */
#define CP_PU 130
#define CP_PY 44
#define CP_SA 30
#define CP_LA 74
#define CP_A0 R2D(15)
#define CP_A1 R2D(-38)
static void catapult_static(Item *it)
{
    double S = it->S, x = X(it, CP_PU), y = S + CP_PY, su, sy; plank(it, 0, S, 92, S); plank(it, 210, S, SW, S);
    double p[6] = { x, y, x - 12, S + 68, x + 12, S + 68 }; s_poly(3, p, METAL);
    arm_pt(CP_PU, S + CP_PY, 46, CP_A1, 8, &su, &sy);
    s_line2(x, y, X(it, su), sy - 4, METAL_LO, 3);
    s_ellipse(X(it, su) - 5, sy - 9, X(it, su) + 5, sy + 1, RGB(60, 60, 66), NOFILL, 1);
    pivot(it, CP_PU, y, 4);
}
static double cp_angle(const Item *it, double t) { if (t < it->t_clonk) return CP_A0; return CP_A0 + (CP_A1 - CP_A0) * fmin(1.0, pow((t - it->t_clonk) / 0.12, 1.5)); }
static void cp_push(const Item *it, const double *p, double tau, double *u, double *y) { *u = p[0] + 13 * tau / 0.3; *y = it->S; }
static double catapult_plan(Item *it, double t)
{
    double S = it->S, PY = S + CP_PY;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, 70 - BR - 1, S, V);
    it->t_push = it->inb.t;
    path(&it->inb, 0.3, cp_push, it, it->inb.u, 0);
    m_init(&it->w, it->t_push + 0.3, 94, S + 1, 45.0, 0.0);
    fly(&it->w, ANY, PY - CP_PU * tan(CP_A0) - 3 / cos(CP_A0) - 11, tan(CP_A0), NAN, NAN);
    it->t_clonk = it->w.t; it->ws = (it->w.u - CP_PU) / cos(CP_A0);
    it->t_go = it->t_clonk + 0.08;
    double u0, y0, vu, vy; arm_pt(CP_PU, PY, CP_LA - 5, cp_angle(it, it->t_go), BR + 4, &u0, &y0);
    throw_to(u0, y0, 226, S, S - 96, &vu, &vy);
    m_init(&it->out, it->t_go, u0, y0, 0, 0); fly(&it->out, 210, S, 0, vu, vy); roll(&it->out, SW, S, V);
    return it->out.t;
}
static void catapult_draw(Item *it, double t)
{
    double S = it->S, PY = S + CP_PY, a = cp_angle(it, t);
    kfx_group();
    double arm[8] = { -CP_SA, -3, CP_LA, -3, CP_LA, 2, -CP_SA, 2 }; rpoly(it, CP_PU, PY, 4, arm, a, WOOD);
    for (int k = 0; k < 2; k++) { double s = k ? CP_LA : CP_LA - 14, p[8] = { s - 2, -2, s + 2, -2, s + 2, -10, s - 2, -10 }; rpoly(it, CP_PU, PY, 4, p, a, WOOD_LO); }
    double wu, wy, wa = 0;                                          /* the weight: on its shelf, pushed, falling, then riding the arm down */
    if (t < it->t_push) { wu = 81; wy = S + 1; }
    else if (t < it->t_push + 0.3) { wu = 81 + 13 * (t - it->t_push) / 0.3; wy = S + 1; }
    else if (t < it->t_clonk) m_at(&it->w, t, &wu, &wy);
    else { arm_pt(CP_PU, PY, it->ws, a, 14, &wu, &wy); wa = a - CP_A0; }
    kfx_group(); double r[8];
    rectq(22, 22, r); rpoly(it, wu, wy, 4, r, wa, RGB(70, 74, 84)); rectq(16, 5, r); rpoly(it, wu, wy, 4, r, wa, RGB(230, 230, 236));
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_go) { double u, y; arm_pt(CP_PU, PY, CP_LA - 5, a, BR + 4, &u, &y); ball(it, true, u, y, it->colour); }
    else if (t < it->t_out) ball_m(it, &it->out, t, it->colour);
}

/* ---- Xylophone */
#define XY_KEYS 6
#define XY_SU 180
static const uint32_t XY_COLS[6] = { RGB(230, 60, 60), RGB(250, 140, 40), RGB(250, 210, 40), RGB(70, 180, 80), RGB(60, 130, 230), RGB(150, 80, 210) };
static double xy_ku(int i) { return 46 + 19 * i; }
static double xy_ky(const Item *it, int i) { return it->S + 9 * (i + 1); }
static void xylophone_static(Item *it)
{
    double S = it->S; plank(it, 0, S, 30, S); plank(it, 206, S, SW, S);
    s_line2(X(it, xy_ku(0) - 10), xy_ky(it, 0) + BR + 9, X(it, xy_ku(5) + 10), xy_ky(it, 5) + BR + 9, WOOD_LO, 4);
    double x = X(it, XY_SU); s_rect(x - 12, S + 68, x + 12, S + 72, METAL_LO, NOFILL, 1);
}
static double xylophone_plan(Item *it, double t)
{
    double S = it->S, vu, vy; Motion *m = &it->m;
    m_init(m, t, 0, S, 0, 0); roll(m, 30, S, V); fly(m, xy_ku(0) - 9, xy_ky(it, 0), 0, NAN, NAN);
    it->hits[0] = m->t;
    for (int i = 1; i < XY_KEYS; i++) {
        throw_to(m->u, m->y, xy_ku(i), xy_ky(it, i), m->y - 10, &vu, &vy);
        fly(m, xy_ku(i) - 3, xy_ky(it, i), 0, vu, vy); it->hits[i] = m->t;
    }
    throw_to(m->u, m->y, XY_SU, S + 44, m->y - 12, &vu, &vy);
    fly(m, XY_SU - 2, S + 44, 0, vu, vy);
    it->t_spring = m->t; double su = m->u;
    path(m, 0.12, spring_path, it, su, 0);
    throw_to(su, S + 44, 226, S, S - 56, &vu, &vy);
    fly(m, 206, S, 0, vu, vy); roll(m, SW, S, V);
    return m->t;
}
static void xylophone_draw(Item *it, double t)
{
    double S = it->S;
    for (int i = 0; i < XY_KEYS; i++) {
        double since = t == NONE ? -1 : t - it->hits[i], dip = since >= 0 && since < 0.12 ? 2.5 : 0.0; uint32_t c = XY_COLS[i];
        if (since >= 0 && since < 0.4) c = mixc(c, RGB(255, 255, 255), 0.5 * (1 - since / 0.4));
        double u = xy_ku(i), y = xy_ky(it, i) + BR + 1 + dip, w = 9 - i * 0.6;
        kfx_group(); double p[8] = { u - w, y, u + w, y, u + w, y + 5, u - w, y + 5 }; polyU(it, c, 4, p);
        dot(X(it, u - w + 3), y + 2.5, 1.2, RGB(240, 240, 240)); dot(X(it, u + w - 3), y + 2.5, 1.2, RGB(240, 240, 240));
        if (since >= 0 && since < 0.9) {
            double k = since / 0.9, nx = X(it, u + 4), ny = y - 18 - 34 * k; uint32_t nc = mixc(XY_COLS[i], 0, 0.2);
            kfx_group(); kfx_alpha((int)(255 * (1 - k)));
            ell(nx, ny, 3.6, 2.6, nc, -0.4); line(nx + 3, ny, nx + 3, ny - 11, 1.4, nc);
            kfx_alpha(256);
        }
    }
    double comp = t >= it->t_spring && t < it->t_spring + 0.12 ? 8 * sin(M_PI * (t - it->t_spring) / 0.12) : 0.0;
    double top = S + 53 + comp, x = X(it, XY_SU); int n = 6;
    kfx_group();
    for (int i = 0; i < n; i++) {
        double y0 = S + 68 - (S + 68 - top) * i / n, y1 = S + 68 - (S + 68 - top) * (i + 1) / n;
        line(i % 2 == 0 ? x - 9 : x + 9, y0, i % 2 == 0 ? x + 9 : x - 9, y1, 2, RGB(130, 140, 154));
    }
    double p[8] = { x - 11, top - 3, x + 11, top - 3, x + 11, top + 1, x - 11, top + 1 }; polyA(RGB(200, 60, 60), 4, p);
    if (t >= it->t_in && t < it->t_out) ball_m(it, &it->m, t, it->c_in);
}

/* ---- Sailboat */
#define SB_FU 74
#define SB_B0 112
#define SB_B1 177
#define SB_T 2.0
#define SB_PU 203
static void sailboat_static(Item *it)
{
    double S = it->S, x0, x1, fx = X(it, SB_FU), a, b; plank(it, 0, S, 64, S); plank(it, 196, S, SW, S);
    sorted2(X(it, 50), X(it, 62), &x0, &x1); s_rrect(x0, S - 10, x1, S + 10, 2, RGB(236, 236, 230), RGB(150, 150, 150), 1);
    s_line2(fx, S + 26, fx, S + 50, METAL_LO, 3); s_line2(fx - 8, S + 50, fx + 8, S + 50, METAL_LO, 3);
    s_ellipse(fx - 14, S, fx + 14, S + 28, NOFILL, RGB(110, 116, 130), 2);
    double w[6] = { X(it, 56), S + 10, X(it, 56), S + 40, fx, S + 40 }; s_line(3, w, RGB(60, 60, 70), 2);
    sorted2(X(it, 84), X(it, 196), &a, &b);
    s_rect(a, S + 30, b, S + 47, RGB(150, 200, 236), NOFILL, 1);
    double tr[8] = { a, S + 20, a, S + 48, b, S + 48, b, S + 20 }; s_line(4, tr, RGB(150, 170, 190), 4);
}
static double sailboat_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, 47 - BR, S, V);
    it->t_press = it->inb.t; it->t_sail = it->t_press + 0.5; it->t_post = it->t_sail + SB_T;
    it->rest_u = 222;
    m_init(&it->out, it->t_post + 0.13, it->rest_u, S, 0, 0); roll(&it->out, SW, S, V * 1.2);
    return it->out.t;
}
static void sailboat_draw(Item *it, double t)
{
    double S = it->S; bool pressed = t >= it->t_press;
    kfx_group(); ell(X(it, pressed ? 48 : 46.5), S, 2, 3.5, RGB(220, 40, 40), 0);
    double spin = pressed ? (t - it->t_press) * 25 : 0.4, x = X(it, SB_FU);
    kfx_group();
    ell(x, S + 14, 2.6, 11, RGB(150, 160, 176), spin); ell(x, S + 14, 2.6, 11, RGB(150, 160, 176), spin + M_PI / 2); dot(x, S + 14, 2.5, RGB(90, 96, 110));
    if (pressed && t < it->t_post + 1) {
        kfx_group(); kfx_alpha(110);
        for (int i = 0; i < 3; i++) {
            double y = S + 4 + 9 * i, q = fmod((t - it->t_press) * 1.4 + i * 0.33, 1), u = 92 + 70 * q;
            line(X(it, u), y, X(it, u + 16), y, 1.4, RGB(255, 255, 255));
        }
        kfx_alpha(256);
    }
    double k = t < it->t_sail ? 0.0 : fmin(1.0, pow((t - it->t_sail) / SB_T, 2)), bc = SB_B0 + (SB_B1 - SB_B0) * k, by = 1.2 * sin(it->now * 2.2);
    kfx_group();
    double h[8] = { bc - 18, S + 26 + by, bc + 18, S + 26 + by, bc + 12, S + 34 + by, bc - 12, S + 34 + by }; polyU(it, it->body, 4, h);
    line(X(it, bc + 8), S + 26 + by, X(it, bc + 8), S - 10 + by, 1.6, RGB(110, 80, 50));
    double s1[6] = { bc + 7, S - 8 + by, bc + 7, S + 23 + by, bc - 14, S + 23 + by }; polyU(it, RGB(250, 250, 246), 3, s1);
    double fl[6] = { bc + 8, S - 10 + by, bc + 20, S - 7 + by, bc + 8, S - 4 + by }; polyU(it, RGB(230, 60, 60), 3, fl);
    double pa = t > it->t_post ? fmin(R2D(80), 1.4 * pow((t - it->t_post) / 0.3, 2)) : 0.0;
    kfx_group(); double p[8] = { -6, 0, 0, 0, 0, -42, -6, -42 }; rpoly(it, SB_PU, S + 9, 4, p, pa, RGB(90, 150, 90));
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    if (t < it->t_out) ball_or(it, &it->out, t, it->rest_u, S, it->colour);
}

/* ================================================================ the jobs (jobs.py): the switch, and what it does */
typedef struct { const char *title, *goal, *say; double cx, cy, secs; } JobInfo;
static const JobInfo JOBS[NJOBS] = {
    { "THE LIGHT", "turn on a light", "The ball flicks the switch, and\xE2\x80\xA6 the light comes on!", 96, 330, 3.2 },
    { "THE FLAG", "raise a flag", "The ball flicks the switch, and up goes the flag. Hooray!", 100, 320, 3.2 },
    { "THE FLOWER", "water a flower", "The ball flicks the switch, the watering can tips, and the flower grows!", 65, 380, 3.2 },
    { "THE TOASTER", "make toast", "The ball flicks the switch, and\xE2\x80\xA6 POP! The toast is ready.", 96, 400, 3.2 },
    { "THE BIRTHDAY CAKE", "blow out candles", "The ball flicks the switch, the fan blows, and\xE2\x80\xA6 out go the candles! Happy birthday!", 90, 370, 3.2 },
    { "THE GOLDFISH", "feed the goldfish", "The ball flicks the switch, the food tips out, and the goldfish swims up for its dinner. Yum!", 80, 400, 3.8 },
    { "THE ROCKET", "launch a rocket", "The ball flicks the switch: 3, 2, 1\xE2\x80\xA6 blast off! Up goes the rocket!", 90, 440, 3.2 },
    { "THE SLEEPING CAT", "wake up the cat", "The ball flicks the switch, the alarm clock rings\xE2\x80\xA6 and the cat jumps up! Good morning, cat!", 92, 420, 3.2 },
    { "THE SCHOOL BELL", "ring the school bell", "The ball flicks the switch, and\xE2\x80\xA6 DING-A-LING! School's out!", 96, 340, 3.2 },
    { "THE CURTAINS", "open the curtains", "The ball flicks the switch, the curtains open, and\xE2\x80\xA6 good morning, sun!", 95, 360, 3.6 },
    { "THE CEREAL", "pour the cereal", "The ball flicks the switch, the box tips, and\xE2\x80\xA6 crunch! Breakfast is served.", 80, 420, 3.8 },
};

/* the wire from the switch to the job (after its first point, 36, 462: Job.wire's default) */
static int job_wire(int job, double *p)
{
    static const double LIGHT[] = { 36, 462, 36, 286, 96, 286, 96, 300 }, FLOWER[] = { 36, 462, 36, 300, 150, 300, 150, 318 },
                        TOAST[] = { 36, 462, 36, 448, 54, 448 }, CAKE[] = { 166, 462 }, FISH[] = { 150, 462, 150, 300, 130, 300 },
                        ROCKET[] = { 60, 462 }, CAT[] = { 154, 462 }, BELL[] = { 36, 462, 36, 300, 86, 300 },
                        CURTAINS[] = { 170, 462, 170, 292, 164, 292 }, CEREAL[] = { 170, 462, 170, 384, 152, 384 }, DEFAULT[] = { 36, 462 };
    const double *w; int n;
#define USE(a) (w = a, n = (int)(sizeof a / sizeof a[0]) / 2)
    switch (job) {
    case J_LIGHT: USE(LIGHT); break; case J_FLOWER: USE(FLOWER); break; case J_TOAST: USE(TOAST); break; case J_CAKE: USE(CAKE); break;
    case J_GOLDFISH: USE(FISH); break; case J_ROCKET: USE(ROCKET); break; case J_CAT: USE(CAT); break; case J_BELL: USE(BELL); break;
    case J_CURTAINS: USE(CURTAINS); break; case J_CEREAL: USE(CEREAL); break; default: USE(DEFAULT); break;
    }
#undef USE
    memcpy(p, w, sizeof(double) * 2 * (size_t)n);
    return n;
}

static const int CAKE_CANDLES[4] = { 62, 78, 94, 110 };
#define CUR_NIGHT RGB(24, 34, 80)
#define CUR_DAWN RGB(250, 170, 130)
#define CUR_DAY RGB(150, 204, 244)

static void job_static(const Item *it)
{
    switch (it->job) {
    case J_LIGHT: s_rect(90, 300, 102, 314, RGB(110, 110, 120), NOFILL, 1); break;
    case J_FLAG:
        s_rect(58, 458, 82, 472, RGB(110, 110, 120), NOFILL, 1); s_line2(70, 458, 70, 300, RGB(200, 200, 206), 4);
        s_ellipse(65, 293, 75, 303, RGB(230, 190, 60), NOFILL, 1); break;
    case J_FLOWER: {
        double p[8] = { 44, 438, 86, 438, 80, 470, 50, 470 }; s_poly(4, p, RGB(200, 110, 70)); s_rect(42, 434, 88, 442, RGB(180, 96, 60), NOFILL, 1);
        s_ellipse(47, 432, 83, 440, RGB(110, 80, 56), NOFILL, 1); s_line2(150, 300, 150, 318, METAL, 3); break;
    }
    case J_TOAST:
        s_rrect(54, 426, 140, 470, 10, RGB(196, 200, 210), RGB(140, 146, 160), 2);
        s_rect(70, 424, 92, 429, RGB(60, 60, 66), NOFILL, 1); s_rect(100, 424, 122, 429, RGB(60, 60, 66), NOFILL, 1);
        s_rect(140, 444, 148, 452, RGB(60, 60, 66), NOFILL, 1); break;
    case J_CAKE:
        s_line2(28, 468, 140, 468, RGB(220, 220, 230), 4);
        s_rrect(36, 430, 132, 466, 4, RGB(240, 170, 190), NOFILL, 1); s_rect(36, 430, 132, 438, RGB(255, 240, 245), NOFILL, 1);
        s_rrect(52, 404, 116, 430, 4, RGB(150, 100, 70), NOFILL, 1); s_rect(52, 404, 116, 411, RGB(255, 240, 245), NOFILL, 1);
        for (int i = 0, x = 40; x < 130; x += 12, i++) s_ellipse(x, 434 + (i % 2) * 3, x + 7, 440 + (i % 2) * 3, RGB(255, 240, 245), NOFILL, 1);
        for (int i = 0; i < 4; i++) {
            int x = CAKE_CANDLES[i]; s_rect(x - 3, 384, x + 3, 404, BALLS[i % 7], NOFILL, 1); s_line2(x - 3, 390, x + 3, 386, RGB(255, 255, 255), 2);
            s_line2(x, 384, x, 380, RGB(40, 40, 40), 1);
        }
        s_line2(166, 438, 166, 466, METAL_LO, 3); s_line2(156, 466, 176, 466, METAL_LO, 3);
        s_ellipse(152, 410, 180, 438, NOFILL, RGB(110, 116, 130), 2); break;
    case J_GOLDFISH:
        s_line2(24, 470, 140, 470, WOOD_LO, 4);
        s_ellipse(40, 392, 120, 470, RGB(206, 232, 246), NOFILL, 1);
        s_erase(40, 392, 120, 404);
        s_ellipse(40, 392, 120, 470, NOFILL, RGB(160, 196, 214), 2);
        s_erase(38, 390, 122, 403); s_ellipse(54, 398, 106, 408, NOFILL, RGB(160, 196, 214), 2);
        for (int i = 0; i < 14; i++) { int x = 54 + i * 4; s_ellipse(x, 458 - (i % 3), x + 5, 463 - (i % 3), BALLS[i % 7], NOFILL, 1); }
        s_line2(130, 300, 130, 312, METAL, 3); break;
    case J_ROCKET:
        s_rect(56, 460, 124, 470, RGB(110, 110, 120), NOFILL, 1);
        for (int y = 380; y < 460; y += 12) { s_line2(132, y, 140, y + 12, RGB(196, 90, 70), 2); s_line2(140, y, 132, y + 12, RGB(196, 90, 70), 2); }
        s_line2(132, 376, 132, 460, RGB(196, 90, 70), 2); s_line2(140, 376, 140, 460, RGB(196, 90, 70), 2); break;
    case J_CAT:
        s_ellipse(36, 452, 148, 474, RGB(150, 100, 190), NOFILL, 1); s_ellipse(44, 452, 140, 466, RGB(176, 130, 210), NOFILL, 1);
        s_line2(146, 458, 142, 466, RGB(60, 60, 66), 3); s_line2(162, 458, 166, 466, RGB(60, 60, 66), 3); break;
    case J_BELL:
        s_rect(86, 296, 106, 310, METAL_LO, NOFILL, 1);
        s_rrect(28, 398, 162, 458, 3, RGB(52, 96, 70), WOOD, 4);
        s_text(40, 406, "ABC", 18, true, RGB(236, 240, 236)); s_text(40, 430, "1 2 3", 16, true, RGB(236, 240, 236));
        s_text(112, 412, "\xE2\x98\xBA", 22, false, RGB(236, 240, 236)); break;
    case J_CURTAINS: {
        s_rect(30, 300, 160, 440, CUR_NIGHT, NOFILL, 1);
        static const int ST[6][2] = { { 50, 316 }, { 92, 330 }, { 130, 312 }, { 70, 350 }, { 146, 352 }, { 112, 344 } };
        for (int i = 0; i < 6; i++) s_ellipse(ST[i][0] - 1, ST[i][1] - 1, ST[i][0] + 1, ST[i][1] + 1, RGB(240, 240, 220), NOFILL, 1);
        s_rect(26, 296, 164, 444, NOFILL, WOOD, 5); s_rect(20, 440, 170, 448, WOOD_LO, NOFILL, 1);
        s_line2(22, 292, 168, 292, RGB(120, 90, 60), 3); s_ellipse(18, 288, 26, 296, RGB(120, 90, 60), NOFILL, 1); s_ellipse(164, 288, 172, 296, RGB(120, 90, 60), NOFILL, 1);
        break;
    }
    case J_CEREAL:
        s_line2(24, 470, 150, 470, WOOD_LO, 4);
        s_line2(118, 380, 160, 380, WOOD_LO, 4); s_line2(156, 382, 168, 394, METAL_LO, 3);
        s_line2(112, 446, 130, 420, RGB(200, 200, 210), 3); s_ellipse(126, 414, 136, 424, RGB(200, 200, 210), NOFILL, 1); break;
    }
}

static void rotp(double cx, double cy, double a, double px, double py, double *x, double *y) { *x = cx + px * cos(a) - py * sin(a); *y = cy + px * sin(a) + py * cos(a); }
static void rpolyA(double cx, double cy, double a, int n, const double *pts, uint32_t c)   /* (points round cx, cy, turned by a) */
{
    double q[32]; for (int i = 0; i < n; i++) rotp(cx, cy, a, pts[2 * i], pts[2 * i + 1], &q[2 * i], &q[2 * i + 1]);
    polyA(c, n, q);
}

static void job_draw(const Item *it, double e, double now)
{
    bool on = e >= 0;
    switch (it->job) {
    case J_LIGHT:
        kfx_group(); kfx_shade(on ? 512 : 256);
        if (on) { double g = ease(e / 0.3); kfx_alpha((int)(70 * g)); dot(96, 330, 60, RGB(255, 236, 150)); kfx_alpha((int)(110 * g)); dot(96, 330, 34, RGB(255, 240, 170)); kfx_alpha(256); }
        dot(96, 330, 17, on ? RGB(255, 238, 140) : RGB(200, 206, 214)); dot(91, 325, 4, on ? RGB(255, 255, 240) : RGB(236, 240, 244));
        kfx_shade(256); break;
    case J_FLAG: {
        double top = on ? 444 - 136 * ease(e / 2.4) : 444, pts[20];
        kfx_group();
        for (int i = 0; i < 5; i++) { pts[2 * i] = 72 + i * 11; pts[2 * i + 1] = top + 2 * sin(i * 1.3 - now * 6) * (i / 4.0); }
        for (int i = 4, j = 5; i >= 0; i--, j++) { pts[2 * j] = 72 + i * 11; pts[2 * j + 1] = top + 28 + 2 * sin(i * 1.3 - now * 6) * (i / 4.0); }
        for (int i = 0; i < 4; i++) {
            double q[8] = { pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], pts[2 * (8 - i)], pts[2 * (8 - i) + 1], pts[2 * (9 - i)], pts[2 * (9 - i) + 1] };
            polyA(i % 2 == 0 ? RGB(220, 50, 50) : RGB(250, 250, 250), 4, q);
        }
        break;
    }
    case J_FLOWER: {
        double tip = on ? R2D(-35) * ease(e / 0.5) : 0.0, a, b, c, d;
        kfx_group();
        double can[8] = { -20, -14, 20, -14, 20, 14, -20, 14 }; rpolyA(150, 330, tip, 4, can, RGB(90, 150, 210));
        double sp[8] = { -20, -6, -50, -18, -50, -13, -20, 2 }; rpolyA(150, 330, tip, 4, sp, RGB(90, 150, 210));
        rotp(150, 330, tip, -14, -14, &a, &b); rotp(150, 330, tip, 14, -14, &c, &d); line(a, b, c, d, 3, RGB(70, 120, 180));
        if (on && e > 0.5 && e < 2.8) {
            double sx, sy; rotp(150, 330, tip, -50, -16, &sx, &sy); kfx_group();
            for (int i = 0; i < 6; i++) { double ph = fmod(e * 3 + i / 6.0, 1); dot(sx + (65 - sx) * ph * 0.95, sy + (436 - sy) * ph, 2.2, RGB(90, 160, 240)); }
        }
        double g = on ? ease((e - 0.8) / 1.6) : 0.0;
        kfx_group();
        if (g > 0) {
            double top = 436 - 62 * g;
            line(65, 436, 65, top, 3, RGB(60, 150, 60)); ell(57, 436 - 26 * g, 8 * g, 3.5 * g, RGB(70, 170, 70), -0.4);
            double bl = ease((e - 2.2) / 0.8);
            if (bl > 0) {
                for (int i = 0; i < 6; i++) { double an = i * M_PI / 3; dot(65 + 9 * bl * cos(an), top + 9 * bl * sin(an), 6 * bl, RGB(240, 110, 170)); }
                dot(65, top, 5 * bl, RGB(250, 210, 60));
            }
        }
        break;
    }
    case J_TOAST: {
        kfx_group();
        double lift = !on ? 0.0 : e < 0.9 ? 60 * sin(M_PI * e / 0.9) : 24 + 6 * exp(-(e - 0.9) * 4) * cos((e - 0.9) * 18);
        for (int k = 0; k < 2; k++) {
            double x0 = k ? 102 : 72, top = 418 - lift;
            double a[12] = { x0, 428, x0 + 18, 428, x0 + 18, top + 6, x0 + 14, top, x0 + 4, top, x0, top + 6 }; polyA(RGB(222, 170, 100), 6, a);
            double b[12] = { x0 + 2, 428, x0 + 16, 428, x0 + 16, top + 7, x0 + 13, top + 3, x0 + 5, top + 3, x0 + 2, top + 7 }; polyA(RGB(240, 208, 150), 6, b);
        }
        break;
    }
    case J_CAKE: {
        double spin = on ? e * 25 : 0.4;
        kfx_group(); ell(166, 424, 2.6, 11, RGB(150, 160, 176), spin); ell(166, 424, 2.6, 11, RGB(150, 160, 176), spin + M_PI / 2); dot(166, 424, 2.5, RGB(90, 96, 110));
        for (int i = 0; i < 4; i++) {
            double x = CAKE_CANDLES[i], out_at = 0.5 + 0.35 * (4 - 1 - i);
            kfx_group();
            if (!on || e < out_at) flame(x, 380, 6, now + i, on ? -6 * ease(e / 0.4) : 0.0);
            else if (e < out_at + 1.4) {
                double k = (e - out_at) / 1.4; kfx_alpha((int)(160 * (1 - k)));
                for (int j = 0; j < 3; j++) dot(x - 4 * k + 2 * sin(k * 9 + j), 376 - 30 * k - j * 6, 2 + 2 * k, RGB(170, 170, 176));
                kfx_alpha(256);
            }
        }
        if (on && e < 2.4) {
            kfx_group(); kfx_alpha(110);
            for (int j = 0; j < 3; j++) { double y = 372 + 10 * j, q = fmod(e * 1.6 + j * 0.33, 1), x = 146 - 80 * q; line(x, y, x - 14, y, 1.4, RGB(255, 255, 255)); }
            kfx_alpha(256);
        }
        break;
    }
    case J_GOLDFISH: {
        double a = on ? R2D(125) * ease(e / 0.5) : 0.0, mx, my;
        kfx_group();
        double b1[8] = { -8, 0, 8, 0, 8, 26, -8, 26 }; rpolyA(130, 314, a, 4, b1, RGB(240, 200, 60));
        double b2[8] = { -8, 8, 8, 8, 8, 16, -8, 16 }; rpolyA(130, 314, a, 4, b2, RGB(220, 70, 50));
        rotp(130, 314, a, 0, 27, &mx, &my);
        if (on && e > 0.4 && e < 3.2) {
            kfx_group();
            for (int i = 0; i < 10; i++) {
                double ph = fmod(e * 1.2 + i / 10.0, 1);
                dot(mx + (i - 5) * 1.6 * ph + 8 * sin(i * 3.1) * ph, my + (404 - my) * fmin(1.0, ph * 1.3) + (ph > 0.77 ? 12 * (ph - 0.77) : 0), 1.6, RGB(200, 120, 60));
            }
        }
        bool eat = on && e > 1.0 && e < 3.4; double fxp, fyp; int d;      /* the fish */
        if (eat) { fxp = 94 + 5 * sin(now * 3); fyp = 412 + 3 * sin(now * 5); d = cos(now * 3) > 0 ? 1 : -1; }
        else { fxp = 80 + 22 * sin(now * 0.8); fyp = 438 + 6 * sin(now * 1.3); d = cos(now * 0.8) > 0 ? 1 : -1; }
        kfx_group(); ell(fxp, fyp, 10, 6, RGB(250, 130, 30), 0);
        double tl[6] = { fxp - d * 8, fyp, fxp - d * 17, fyp - 6, fxp - d * 17, fyp + 6 }; polyA(RGB(250, 150, 50), 3, tl);
        dot(fxp + d * 5, fyp - 2, 1.5, RGB(20, 20, 20));
        if (eat || (on && e > 3.4)) {
            kfx_group(); kfx_alpha(160);
            for (int i = 0; i < 3; i++) { double q = fmod(now * 0.9 + i / 3.0, 1); ring(fxp + d * 10 + 2 * sin(q * 9), fyp - 6 - 22 * q, 1.5 + q, 1, RGB(240, 250, 255)); }
            kfx_alpha(256);
        }
        break;
    }
    case J_ROCKET: {
        double rise = !on || e < 0.9 ? 0.0 : 260 * pow(e - 0.9, 2), shake = on && e > 0.2 && e < 0.9 ? 1.2 * sin(now * 60) : 0.0;
        if (on && e > 0.1) {
            kfx_group(); kfx_alpha(150);
            for (int i = 0; i < 8; i++) { double q = fmod(e * 1.1 + i / 8.0, 1); int side = i % 2 ? 1 : -1; dot(90 + side * (6 + 34 * q), 458 - 10 * q, 4 + 9 * q, RGB(226, 226, 230)); }
            kfx_alpha(256);
        }
        double y = 380 - rise, x = 90 + shake;
        if (y < -80) break;
        kfx_group();
        if (on && e > 0.5) {
            kfx_shade(512); double fl = 12 + 6 * sin(now * 40) + fmin(20.0, rise * 0.1);
            ell(x, y + 82 + fl / 2, 6, fl, RGB(255, 180, 50), 0); ell(x, y + 80 + fl / 3, 3, fl * 0.6, RGB(255, 250, 200), 0); kfx_shade(256);
        }
        double a[8] = { x - 10, y + 16, x + 10, y + 16, x + 10, y + 74, x - 10, y + 74 }; polyA(RGB(240, 240, 246), 4, a);
        double b[6] = { x - 10, y + 16, x + 10, y + 16, x, y - 4 }; polyA(RGB(220, 50, 50), 3, b);
        double c[8] = { x - 10, y + 54, x - 10, y + 76, x - 20, y + 80, x - 20, y + 66 }; polyA(RGB(220, 50, 50), 4, c);
        double d[8] = { x + 10, y + 54, x + 10, y + 76, x + 20, y + 80, x + 20, y + 66 }; polyA(RGB(220, 50, 50), 4, d);
        double f[8] = { x - 6, y + 74, x + 6, y + 74, x + 4, y + 80, x - 4, y + 80 }; polyA(RGB(90, 90, 100), 4, f);
        dot(x, y + 34, 5, RGB(90, 150, 220)); dot(x - 1.5, y + 32.5, 1.8, RGB(220, 240, 255));
        break;
    }
    case J_CAT: {
        const uint32_t FUR = RGB(236, 150, 70), DARK = RGB(200, 110, 40);
        bool ringing = on && e < 2.6; double sx = 154 + (ringing ? 2 * sin(now * 60) : 0);
        kfx_group();
        dot(sx - 9, 432, 5, RGB(220, 180, 60)); dot(sx + 9, 432, 5, RGB(220, 180, 60));
        dot(sx, 446, 13, RGB(220, 50, 50)); dot(sx, 446, 10, RGB(250, 250, 246));
        line(sx, 446, sx, 439, 1.6, RGB(30, 30, 30)); line(sx, 446, sx + 5, 446, 1.6, RGB(30, 30, 30));
        if (ringing) {
            kfx_group(); kfx_shade(512);
            for (int i = 0; i < 2; i++) { double q = fmod(e * 2 + i / 2.0, 1); kfx_alpha((int)(200 * (1 - q))); ring(sx, 440, 16 + 18 * q, 1.6, RGB(250, 200, 60)); }
            kfx_alpha(256); kfx_shade(256);
        }
        kfx_group();
        if (e < 0.25) {                                             /* asleep, curled up */
            ell(118, 452, 14, 4, DARK, -0.2);
            ell(94, 446, 30, 13, FUR, 0); ell(98, 442, 12, 5, DARK, 0);
            dot(66, 447, 11, FUR);
            double e1[6] = { 57, 440, 60, 430, 66, 438 }, e2[6] = { 66, 437, 72, 428, 74, 439 }; polyA(FUR, 3, e1); polyA(FUR, 3, e2);
            line(60, 447, 64, 448, 1.3, RGB(60, 40, 30)); line(68, 448, 72, 447, 1.3, RGB(60, 40, 30));
            double q = fmod(now * 0.4, 1), q2 = fmod(q + 0.5, 1);
            kfx_group(); kfx_spr(101, (float)(74 + 12 * q), (float)(412 - 26 * q), 0); kfx_spr(101, (float)(80 + 12 * q2), (float)(412 - 26 * q2), 0);
            break;
        }
        double j = fmin(1.0, (e - 0.25) / 0.6), up = j < 1 ? 58 * sin(M_PI * j) : 0.0;
        if (j < 1) {                                                /* jumping: stretched out, eyes wide */
            double y = 440 - up;
            ell(94, y, 32, 10, FUR, 0); line(124, y - 2, 140, y - 14, 4, FUR);
            dot(64, y - 4, 11, FUR);
            double e1[6] = { 55, y - 11, 57, y - 24, 64, y - 13 }, e2[6] = { 64, y - 13, 71, y - 24, 73, y - 11 }; polyA(FUR, 3, e1); polyA(FUR, 3, e2);
            for (int x = 60; x <= 68; x += 8) { dot(x, y - 6, 3, RGB(255, 255, 255)); dot(x, y - 6, 1.6, RGB(20, 20, 20)); }
            for (int x = 74; x <= 106; x += 32) { line(x, y + 6, x - 4, y + 16, 3, FUR); line(x + 8, y + 6, x + 12, y + 16, 3, FUR); }
            if (e < 1.4) { line(64, y - 40, 64, y - 30, 3, RGB(220, 50, 50)); dot(64, y - 25, 2, RGB(220, 50, 50)); }
            break;
        }
        line(108, 452, 126, 424 + 3 * sin(now * 2), 4, FUR);        /* awake, sitting up */
        ell(96, 440, 20, 16, FUR, 0); ell(96, 446, 10, 8, RGB(250, 220, 180), 0);
        dot(84, 418, 12, FUR);
        double e1[6] = { 75, 411, 77, 398, 84, 408 }, e2[6] = { 84, 408, 91, 398, 93, 411 }; polyA(FUR, 3, e1); polyA(FUR, 3, e2);
        for (int x = 80; x <= 88; x += 8) { dot(x, 416, 3, RGB(255, 255, 255)); dot(x, 416, 1.6, RGB(20, 20, 20)); }
        dot(84, 422, 1.6, RGB(220, 110, 120));
        for (int dy = -1; dy <= 2; dy += 3) { line(70, 421 + dy, 78, 421, 0.8, RGB(90, 70, 60)); line(90, 421, 98, 421 + dy, 0.8, RGB(90, 70, 60)); }
        break;
    }
    case J_BELL: {
        bool ringing = on && e < 3.0; double a = ringing ? 0.35 * sin(e * 16) * (1 - e / 3.0) : 0.0, x0, y0;
        kfx_group();
        double b1[12] = { -6, 2, 6, 2, 12, 20, 20, 34, -20, 34, -12, 20 }; rpolyA(96, 312, a, 6, b1, RGB(220, 170, 60));
        double b2[8] = { -20, 32, 20, 32, 20, 36, -20, 36 }; rpolyA(96, 312, a, 4, b2, RGB(190, 140, 40));
        double b3[8] = { -4, 6, 0, 6, -8, 26, -11, 26 }; rpolyA(96, 312, a, 4, b3, RGB(250, 214, 120));
        double cl = -a * 1.6; rotp(96, 312, a, 0, 6, &x0, &y0);
        line(x0, y0, 96 + 30 * sin(cl), 312 + 30 * cos(cl), 1.6, RGB(90, 80, 60)); dot(96 + 32 * sin(cl), 312 + 32 * cos(cl), 4, RGB(90, 80, 60));
        if (ringing) {
            kfx_group(); kfx_shade(512);
            for (int i = 0; i < 3; i++) { double q = fmod(e * 1.6 + i / 3.0, 1); kfx_alpha((int)(200 * (1 - q))); ring(96, 326, 26 + 40 * q, 2, RGB(250, 210, 90)); }
            kfx_alpha(256); kfx_shade(256);
        }
        break;
    }
    case J_CURTAINS: {
        double o = on ? ease(e / 0.9) : 0.0;
        if (on && e > 0.3) {
            double k = ease((e - 0.3) / 2.8);
            uint32_t sky = k < 0.5 ? mixc(CUR_NIGHT, CUR_DAWN, fmin(1.0, k * 2)) : mixc(CUR_DAWN, CUR_DAY, (k - 0.5) * 2);
            kfx_group(); double s[8] = { 31, 301, 159, 301, 159, 439, 31, 439 }; polyA(sky, 4, s);
            double sy = 420 - 80 * k; kfx_shade(512); kfx_alpha((int)(90 * fmin(1.0, k * 3))); dot(116, sy, fmin(26.0, 14 + 60 * k), RGB(255, 230, 150)); kfx_alpha(256);
            dot(116, sy, 15, mixc(RGB(250, 120, 60), RGB(255, 220, 90), k)); kfx_shade(256);
            double hl[10] = { 31, 439, 31, 414, 90, 402, 159, 412, 159, 439 }; polyA(mixc(RGB(20, 40, 30), RGB(80, 150, 80), k), 5, hl);
        }
        kfx_group();
        for (int side = 0; side < 2; side++) {
            double x0 = side == 0 ? 30 : 94 + 52 * o, x1 = side == 0 ? 96 - 52 * o : 160, w = (x1 - x0) / 4;
            for (int i = 0; i < 4; i++) {
                double p[8] = { x0 + i * w, 296, x0 + (i + 1) * w, 296, x0 + (i + 1) * w, 442, x0 + i * w, 442 };
                polyA(i % 2 == 0 ? RGB(180, 40, 60) : RGB(150, 30, 50), 4, p);
            }
            dot(side == 0 ? x0 : x1, 296, 3, RGB(220, 180, 60));
        }
        break;
    }
    case J_CEREAL: {
        double a = on ? -1.75 * ease(e / 0.5) : 0.0, mx, my, ox, oy;
        if (on && e > 0.5 && e < 2.8) a += 0.05 * sin(now * 30);
        kfx_group();
        double b1[8] = { 0, 0, 30, 0, 30, -44, 0, -44 }; rpolyA(122, 378, a, 4, b1, RGB(220, 60, 50));
        double b2[8] = { 0, -30, 30, -30, 30, -22, 0, -22 }; rpolyA(122, 378, a, 4, b2, RGB(250, 210, 60));
        rotp(122, 378, a, 15, -10, &mx, &my); dot(mx, my, 6, RGB(250, 240, 220)); dot(mx, my, 3, RGB(230, 160, 70));
        rotp(122, 378, a, 15, -44, &ox, &oy);
        kfx_group();
        for (int i = 0; i < 34; i++) {
            double s0 = 0.55 + i * 0.06;
            if (!on || e < s0) continue;
            double k = fmin(1.0, (e - s0) / 0.35), x = ox + (it->spots[i][0] - ox) * k, y = oy + (it->spots[i][1] - oy) * k * k;
            dot(x, y, 3.4, RGB(226, 170, 80)); dot(x, y, 1.2, RGB(170, 110, 40));
        }
        kfx_group();
        double bw[12] = { 44, 440, 116, 440, 108, 456, 94, 466, 66, 466, 52, 456 }; polyA(RGB(246, 246, 252), 6, bw);
        double st[8] = { 47, 446, 113, 446, 111, 450, 49, 450 }; polyA(RGB(90, 140, 220), 4, st);
        break;
    }
    }
}

/* ---- the end: the bottom row's end, on the left: the switch, and the job */
#define EN_SWU 84
static void ending_static(Item *it)
{
    double S = it->S, x = X(it, EN_SWU), w[24]; plank(it, 0, S, 96, S);
    w[0] = x - 5; w[1] = S + BR + 1; w[2] = x - 5; w[3] = 462;
    int n = 2 + job_wire(it->job, w + 4);
    s_line(n, w, RGB(60, 60, 70), 2);
    s_rrect(x - 16, S - 18, x + 6, S + BR + 1, 3, RGB(240, 240, 236), RGB(150, 150, 150), 2);
    job_static(it);
}
static double ending_plan(Item *it, double t)
{
    double S = it->S;
    m_init(&it->inb, t, 0, S, 0, 0); roll(&it->inb, EN_SWU - BR - 17, S, V);
    it->t_on = it->inb.t + 0.25; it->t_done = it->t_on + JOBS[it->job].secs;
    return it->t_done;
}
static void ending_draw(Item *it, double t)
{
    double S = it->S, x = X(it, EN_SWU); bool on = t >= it->t_on;
    double k = t == NONE ? 0.0 : ease((t - it->t_on + 0.25) / 0.2);
    kfx_group(); line(x - 5, S - 10, x - 5 + it->d * (-9 + 18 * k), S - 24, 3, RGB(200, 60, 50));
    if (t >= it->t_in) ball_m(it, &it->inb, t, it->c_in);
    double e = on ? t - it->t_on : -1.0;
    job_draw(it, e, it->now);
    if (on) {
        double q = e - 0.4;
        if (q > 0 && q < 2.6) {
            kfx_group(); double cx = JOBS[it->job].cx, cy = JOBS[it->job].cy;
            for (int i = 0; i < 26; i++) {
                double px = cx + it->confetti[i].vx * 160 * q, py = cy + it->confetti[i].vy * 260 * q + 140 * q * q;
                if (px > 0 && px < 290 && py > 284 && py < H) { double p[8] = { px - 2.5, py - 1.5, px + 2.5, py - 1.5, px + 2.5, py + 1.5, px - 2.5, py + 1.5 }; polyA(it->confetti[i].col, 4, p); }
            }
        }
    }
}

/* ================================================================ Item */
static const struct { const char *title, *say, *build_say; } INFO[NPARTS + 3] = {
    { "DOMINOES", "The ball knocks over the first domino, and down they all go, one after another\xE2\x80\xA6", "A row of dominoes. Push the first, and each one knocks over the next." },
    { "THE SEESAW", "The ball drops onto the seesaw: down goes one end, and up flies the ball on the other!", "A seesaw. When a ball drops on the high end, the other end flings its ball up." },
    { "THE BUCKET", "The ball drops into the bucket. Down it goes, the rope pulls the gate up, and away goes the next ball.", "A bucket on a rope, over two pulleys. When the bucket goes down, the gate on the other end goes up." },
    { "THE HAMMER", "The ball trips the lever, the hammer swings down\xE2\x80\xA6 BONK! and knocks the next ball on its way.", "A hammer, held back by a string to a little lever. Trip the lever, and the hammer swings." },
    { "THE TOY CAR", "The ball bumps the toy car. Off it zooms, and knocks the next ball along!", "A wind-up toy car. Give it a bump, and off it goes." },
    { "FUNNEL AND TRAMPOLINE", "Round and round the funnel goes the ball, down the chute, and\xE2\x80\xA6 BOING! off the trampoline.", "A funnel, a chute and a trampoline: round and round, down, and up again." },
    { "THE DART BOARD", "The ball pushes the launcher, the dart flies\xE2\x80\xA6 THUNK! The board swings and knocks the next ball off.", "A dart launcher, and a dart board hanging on a hinge." },
    { "THE CANDLE", "The ball knocks the match, which lights the candle. The flame burns through the string, and down drops the ball!", "A match, a candle, and a ball in a net held up by a string. What if the string burns?" },
    { "THE RC CAR", "The ball lands on the remote's button. The radio car zooms off, pops a wheelie, and bumps the next ball!", "A remote control on a ledge, and a radio-controlled car waiting for it." },
    { "THE BALLOON", "The ball trips the lever, the pin swings down\xE2\x80\xA6 POP! goes the balloon, and the next ball rolls free.", "A balloon holding back a ball, and a pin on a swinging arm. Uh-oh\xE2\x80\xA6" },
    { "THE BALLOON ROCKET", "The ball opens the clip, and WHOOSH! The balloon rockets along its string and knocks the gate open.", "A blown-up balloon on a string, held shut by a clip, and a gate." },
    { "THE RUBBER DUCK", "The ball tips the jug, water fills the tub, and up floats the duck, lifting the next ball to the top!", "A jug of water, an empty tub, and a rubber duck with a ball on its back." },
    { "THE MOUSETRAP", "The ball nudges the cheese, and SNAP! The mousetrap flips over and flicks the next ball away.", "A mousetrap, all set, with a bit of cheese on it. Careful!" },
    { "THE CATAPULT", "The ball pushes the heavy weight off its shelf. CLONK! It lands on the catapult, and the next ball flies!", "A heavy weight on a shelf, and a catapult with a ball in its spoon." },
    { "THE XYLOPHONE", "Ding, dong, ding! The ball bounces down the xylophone, lands on the spring, and\xE2\x80\xA6 BOING! Up it goes.", "A xylophone like a staircase, and a big spring at the bottom." },
    { "THE SAILBOAT", "The ball presses the button, the fan blows, and the little boat sails across and knocks over the post!", "A fan, a boat on a trough of water, and a post standing next to the ball." },
    { "HERE WE GO!", "The hand drops the first ball\xE2\x80\xA6", "A new machine! Here's where a hand will drop the first ball. What will it do?" },
    { "DOWN THE TUBE", "Down the tube it goes, to the bottom row\xE2\x80\xA6", "A tube, to take the ball down to the bottom row." },
    { "", "", "" },
};

static uint32_t choice(krng *r, const uint32_t *c, int n) { return c[k_randrange(r, 0, n)]; }

void item_make(Item *it, int type, double x0, int d, double S, krng *r, int job)
{
    memset(it, 0, sizeof *it);
    it->type = type; it->x0 = x0; it->d = d; it->S = S;
    it->t_in = it->t_out = 1e9;
    it->colour = choice(r, BALLS, 7);
    it->title = INFO[type].title; it->say = INFO[type].say; it->build_say = INFO[type].build_say; it->build_title = NULL;
    /* (times not reached before the run: far off) */
    double far = 1e9;
    it->t_land = it->t_go = it->t_hit = it->t_rel = it->t_fire = it->t_thunk = it->t_lit = it->t_burn = it->t_press = it->t_pop = it->t_gate =
        it->t_fill = it->t_up = it->t_snap = it->t_push = it->t_clonk = it->t_spring = it->t_sail = it->t_post = it->t_bounce = it->t_on = far;
    for (int i = 0; i < 7; i++) it->falls[i] = far;
    for (int i = 0; i < 6; i++) it->hits[i] = far;
    switch (type) {
    case DOMINOES: for (int i = 0; i < DOM_N; i++) it->cols[i] = mixc(choice(r, BALLS, 7), RGB(255, 255, 255), 0.25); break;
    case CAR: { static const uint32_t C[4] = { RGB(220, 60, 50), RGB(40, 120, 220), RGB(250, 180, 30), RGB(60, 170, 90) }; it->body = choice(r, C, 4); break; }
    case CANDLE: { static const uint32_t C[4] = { RGB(240, 120, 160), RGB(120, 170, 240), RGB(250, 230, 120), RGB(150, 220, 160) }; it->body = choice(r, C, 4); break; }
    case RCCAR: { static const uint32_t C[4] = { RGB(40, 180, 90), RGB(230, 70, 160), RGB(250, 140, 20), RGB(60, 90, 220) }; it->body = choice(r, C, 4); break; }
    case BALLOON: {
        static const uint32_t C[4] = { RGB(230, 50, 70), RGB(60, 140, 230), RGB(250, 170, 30), RGB(150, 80, 210) }; it->body = choice(r, C, 4);
        for (int i = 0; i < 6; i++) { it->shreds[i][0] = k_uniform(r, -1, 1); it->shreds[i][1] = k_uniform(r, -1.4, -0.4); }
        break;
    }
    case ROCKET: { static const uint32_t C[4] = { RGB(240, 90, 150), RGB(90, 200, 120), RGB(250, 200, 40), RGB(90, 160, 240) }; it->body = choice(r, C, 4); break; }
    case SAILBOAT: { static const uint32_t C[3] = { RGB(200, 60, 50), RGB(40, 110, 200), RGB(240, 170, 40) }; it->body = choice(r, C, 3); break; }
    case STARTER: it->build_title = "THE START"; break;
    case CHUTE: it->build_title = "THE TUBE"; break;
    case ENDING:
        it->job = job;
        it->title = JOBS[job].title; it->goal = JOBS[job].goal; it->say = JOBS[job].say;
        snprintf(it->build_title_buf, sizeof it->build_title_buf, "THE SWITCH AND %s", it->title); it->build_title = it->build_title_buf;
        snprintf(it->build_say_buf, sizeof it->build_say_buf, "And at the end, a switch. The machine's job: to %s!", it->goal); it->build_say = it->build_say_buf;
        if (job == J_CEREAL) {
            double xs[34];
            for (int i = 0; i < 34; i++) xs[i] = k_uniform(r, 56, 104);
            for (int i = 0; i < 34; i++) {
                it->spots[i][0] = k_uniform(r, 56, 104); it->spots[i][1] = k_uniform(r, 430, 446) - fmax(0.0, 8 - fabs(80 - xs[i]) * 0.3);
            }
        }
        for (int i = 0; i < 26; i++) { it->confetti[i].vx = k_uniform(r, -1, 1); it->confetti[i].vy = k_uniform(r, -1.2, -0.4); it->confetti[i].col = choice(r, BALLS, 7); }
        break;
    }
}

void item_box(const Item *it, int *box)
{
    if (it->type == STARTER) { int b[4] = { 0, (int)it->S - 80, 44, (int)it->S + 30 }; memcpy(box, b, sizeof b); return; }
    if (it->type == CHUTE) { int b[4] = { 756, S1 - 20, 800, S2 + 24 }; memcpy(box, b, sizeof b); return; }
    if (it->type == ENDING) { int b[4] = { 0, S2 - 120, (int)it->x0 + 4, H }; memcpy(box, b, sizeof b); return; }
    double a = X(it, -4), b = X(it, SW + 4);
    box[0] = (int)fmin(a, b); box[1] = (int)it->S - 112; box[2] = (int)fmax(a, b) + 1; box[3] = (int)it->S + 80;
}

/* the canvas the fixed bits are drawn on (twice the size): made once, the biggest any part needs, and used for each in
   turn (made and freed for each, the memory gets in pieces: on a microcontroller the next machine's might not fit) */
#define MARGIN 16                                /* (room round a part's box for what's drawn past it: a few px at most) */
#define CANVAS_PX ((2 * 300) * (2 * (192 + 2 * MARGIN)))   /* (the biggest: the end, 300 x 216; a part, 281 x 224) */
static kimg canvas(int w, int h)
{
    static uint32_t *px; static uint8_t *a;
    if (!px) { px = malloc(sizeof *px * CANVAS_PX); a = malloc(CANVAS_PX); }
    if (!px || !a || w * h > CANVAS_PX) return (kimg){ 0 };
    memset(px, 0, sizeof *px * (size_t)w * h); memset(a, 0, (size_t)w * h);
    kimg im = { w, h, w, px, a };
    return im;
}

void item_static(Item *it)
{
    int box[4]; item_box(it, box);
    int x0 = box[0] - MARGIN, y0 = box[1] - MARGIN, x1 = box[2] + MARGIN, y1 = box[3] + MARGIN;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    k_free(&it->layer); memcpy(it->layer_box, box, sizeof it->layer_box);
    SD s = { canvas((x1 - x0) * 2, (y1 - y0) * 2), x0, y0 };
    if (!s.im.px) return;
    sd = &s;
    switch (it->type) {
    case DOMINOES: dominoes_static(it); break; case SEESAW: seesaw_static(it); break; case BUCKET: bucket_static(it); break;
    case HAMMER: hammer_static(it); break; case CAR: car_static(it); break; case FUNNEL: funnel_static(it); break;
    case DARTS: darts_static(it); break; case CANDLE: candle_static(it); break; case RCCAR: rccar_static(it); break;
    case BALLOON: balloon_static(it); break; case ROCKET: rocket_static(it); break; case DUCK: duck_static(it); break;
    case MOUSETRAP: mousetrap_static(it); break; case CATAPULT: catapult_static(it); break; case XYLOPHONE: xylophone_static(it); break;
    case SAILBOAT: sailboat_static(it); break; case STARTER: starter_static(it); break; case CHUTE: chute_static(it); break;
    case ENDING: ending_static(it); break;
    }
    sd = NULL;
    int l = s.im.w, t = s.im.h, r = -1, b = -1;                       /* (what's drawn, at twice the size: getbbox) */
    for (int y = 0; y < s.im.h; y++) for (int x = 0; x < s.im.w; x++)
        if (s.im.a[(size_t)y * s.im.stride + x]) { if (x < l) l = x; if (x > r) r = x; if (y < t) t = y; if (y > b) b = y; }
    if (r < 0) return;
    r++; b++;
    /* (3 px round it, for the filter) */
    int lx0 = x0 + l / 2 - 3, ly0 = y0 + t / 2 - 3, lx1 = x0 + (r + 1) / 2 + 3, ly1 = y0 + (b + 1) / 2 + 3;
    if (lx0 < 0) lx0 = 0;
    if (ly0 < 0) ly0 = 0;
    if (lx1 > W) lx1 = W;
    if (ly1 > H) ly1 = H;
    kimg sub = k_sub(&s.im, (lx0 - x0) * 2, (ly0 - y0) * 2, (lx1 - lx0) * 2, (ly1 - ly0) * 2);
    it->layer = k_new_layer(lx1 - lx0, ly1 - ly0);
    if (it->layer.px) k_half(&sub, &it->layer);
    int lb[4] = { lx0, ly0, lx1, ly1 }; memcpy(it->layer_box, lb, sizeof lb);
}

void item_sprites(const Item *it)
{
    if (it->type != ENDING || it->job != J_CAT) return;
    kimg m = k_new_mask(16, 18), img = k_new_layer(16, 18);            /* (the sleeping cat's z) */
    if (m.a && img.px) {
        k_text(&m, 2, 0, "z", k_font(15, true), 255, "la");
        for (int i = 0; i < 16 * 18; i++) { img.px[i] = RGB(90, 100, 150); img.a[i] = m.a[i]; }
        kfx_sprite_img(101, &img);
    }
    k_free(&m); k_free(&img);
}

double item_plan(Item *it, double t, uint32_t *colour)
{
    it->t_in = t; it->c_in = *colour;
    double out;
    switch (it->type) {
    case DOMINOES: out = dominoes_plan(it, t); break; case SEESAW: out = seesaw_plan(it, t); break; case BUCKET: out = bucket_plan(it, t); break;
    case HAMMER: out = hammer_plan(it, t); break; case CAR: out = car_plan(it, t); break;
    case FUNNEL: out = funnel_plan(it, t, *colour); it->t_out = out; return out;     /* (the same ball goes on) */
    case DARTS: out = darts_plan(it, t); break; case CANDLE: out = candle_plan(it, t); break; case RCCAR: out = rccar_plan(it, t); break;
    case BALLOON: out = balloon_plan(it, t); break; case ROCKET: out = rocket_plan(it, t); break; case DUCK: out = duck_plan(it, t); break;
    case MOUSETRAP: out = mousetrap_plan(it, t); break; case CATAPULT: out = catapult_plan(it, t); break;
    case XYLOPHONE: out = xylophone_plan(it, t); it->t_out = out; return out;          /* (the same ball goes on) */
    case SAILBOAT: out = sailboat_plan(it, t); break;
    case STARTER: out = starter_plan(it, t); it->t_out = out; *colour = it->colour; return out;
    case CHUTE: out = chute_plan(it, t, *colour); it->t_out = out; return out;
    default: out = ending_plan(it, t); it->t_out = out; return out;
    }
    it->t_out = out; *colour = it->colour;
    return out;
}

void item_draw(Item *it, double t)
{
    switch (it->type) {
    case DOMINOES: dominoes_draw(it, t); break; case SEESAW: seesaw_draw(it, t); break; case BUCKET: bucket_draw(it, t); break;
    case HAMMER: hammer_draw(it, t); break; case CAR: car_draw(it, t); break; case FUNNEL: funnel_draw(it, t); break;
    case DARTS: darts_draw(it, t); break; case CANDLE: candle_draw(it, t); break; case RCCAR: rccar_draw(it, t); break;
    case BALLOON: balloon_draw(it, t); break; case ROCKET: rocket_draw(it, t); break; case DUCK: duck_draw(it, t); break;
    case MOUSETRAP: mousetrap_draw(it, t); break; case CATAPULT: catapult_draw(it, t); break; case XYLOPHONE: xylophone_draw(it, t); break;
    case SAILBOAT: sailboat_draw(it, t); break; case STARTER: starter_draw(it, t); break; case CHUTE: chute_draw(it, t); break;
    case ENDING: ending_draw(it, t); break;
    }
}
