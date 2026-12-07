/*
 * marblefx: Marble run's physics and its marbles' drawing, in C, with kidfx.c's drawing (included below).
 *
 * The track is line segments (rails, walls: each a capsule, thick) and pins (circles: bumps, bells); the
 * marbles are circles that fall, roll and bounce off them and each other, a few small steps a frame. The
 * lift on the right carries marbles from the trough at the bottom to the top, one at a time, and lets
 * them go onto the first ramp. marble.py builds the track (and tests it here first: mfx_test) and reads
 * where the marbles are.
 */
#define KFX_CUSTOM 1
#include "kidfx.c"

#define MAXSEG 400
#define MAXPIN 200
#define MAXM 32

typedef struct { float x0, y0, x1, y1, th, e; } Seg;
typedef struct { float x, y, r, e; float hit; } Pin;
typedef struct { float x, y, vx, vy, ang; uint32_t rgb; int state; float r; } Marble;   /* state 0 rolling, 1 in the lift, 2 not in play */

static Seg seg[MAXSEG]; static int nseg;
static Pin pin[MAXPIN]; static int npin;
static Marble mb[MAXM]; static int nm;
static float G = 640;
static float LIFT_X = 765, LIFT_BOT = 446, LIFT_TOP = 70, LIFT_V = 70, REL_X = 732, REL_Y = 74;
static float ENTER_X = 712, ENTER_Y = 420;
static int lift_on = 1; static float lift_gap = 0;
static float now_t = 0, cur_h = 1.0f / 150;
#define ROLL_DRAG 0.12f                                     /* (the share of its speed along a rail a marble loses a second) */
static int lapped = 0;

void mfx_clear(void) { nseg = 0; npin = 0; }
void mfx_seg(float x0, float y0, float x1, float y1, float th, float e) {
    if (nseg < MAXSEG) { Seg *s = &seg[nseg++]; s->x0 = x0; s->y0 = y0; s->x1 = x1; s->y1 = y1; s->th = th; s->e = e; }
}
int mfx_pin(float x, float y, float r, float e) {
    if (npin >= MAXPIN) return -1;
    Pin *p = &pin[npin]; p->x = x; p->y = y; p->r = r; p->e = e; p->hit = -100; return npin++;
}
void mfx_lift(float x, float bot, float top, float v, float rel_x, float rel_y, float enter_x, float enter_y) {
    LIFT_X = x; LIFT_BOT = bot; LIFT_TOP = top; LIFT_V = v; REL_X = rel_x; REL_Y = rel_y; ENTER_X = enter_x; ENTER_Y = enter_y;
}
void mfx_lift_on(int on) { lift_on = on; }                   /* (off: marbles wait in the trough; those in the lift still go up) */
void mfx_marbles(int n) { nm = n > MAXM ? MAXM : n; }
void mfx_marble(int i, float x, float y, float r, uint32_t rgb, int state) {
    if (i < 0 || i >= MAXM) return;
    Marble *m = &mb[i]; m->x = x; m->y = y; m->vx = 0; m->vy = 0; m->r = r; m->rgb = rgb; m->state = state; m->ang = 0;
}
float mfx_get(int i, int what) {             /* 0 x, 1 y, 2 state, 3 speed */
    Marble *m = &mb[i];
    return what == 0 ? m->x : what == 1 ? m->y : what == 2 ? (float)m->state : sqrtf(m->vx * m->vx + m->vy * m->vy);
}
float mfx_pin_hit(int i) { return i >= 0 && i < npin ? pin[i].hit : -100; }
int mfx_laps(void) { return lapped; }
float mfx_time(void) { return now_t; }

static void collide_point(Marble *m, float px, float py, float rad, float e, float *hit) {
    float dx = m->x - px, dy = m->y - py, d2 = dx * dx + dy * dy, R = m->r + rad;
    if (d2 >= R * R || d2 < 1e-6f) return;
    float d = sqrtf(d2), nx = dx / d, ny = dy / d;
    m->x = px + nx * R; m->y = py + ny * R;
    float vn = m->vx * nx + m->vy * ny;
    if (vn < 0) {
        float tx = -ny, ty = nx, vt = m->vx * tx + m->vy * ty;
        if (hit && vn < -60) *hit = now_t;
        vn = -vn * e; vt *= 1 - ROLL_DRAG * cur_h;
        m->vx = nx * vn + tx * vt; m->vy = ny * vn + ty * vt;
    }
}

static void step(float h) {
    now_t += h; cur_h = h;
    for (int i = 0; i < nm; i++) {
        Marble *m = &mb[i];
        if (m->state == 1) {                                     /* in the lift: up, then let go */
            m->y -= LIFT_V * h; m->x = LIFT_X; m->ang += LIFT_V * h / m->r;
            if (m->y <= LIFT_TOP) {
                m->state = 0; m->x = REL_X; m->y = REL_Y; m->vx = -55; m->vy = 0; lapped++;
            }
            continue;
        }
        if (m->state != 0) continue;
        m->vy += G * h;
        float sp = sqrtf(m->vx * m->vx + m->vy * m->vy);
        if (sp > 900) { m->vx *= 900 / sp; m->vy *= 900 / sp; }
        m->x += m->vx * h; m->y += m->vy * h;
        m->ang += m->vx * h / m->r;
        for (int k = 0; k < nseg; k++) {
            Seg *s = &seg[k];
            float dx = s->x1 - s->x0, dy = s->y1 - s->y0, l2 = dx * dx + dy * dy;
            float t = l2 > 0 ? ((m->x - s->x0) * dx + (m->y - s->y0) * dy) / l2 : 0;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            collide_point(m, s->x0 + t * dx, s->y0 + t * dy, s->th, s->e, NULL);
        }
        for (int k = 0; k < npin; k++) collide_point(m, pin[k].x, pin[k].y, pin[k].r, pin[k].e, &pin[k].hit);
        /* into the lift: at the bottom right, when the one before has gone up a marble's height */
        if (lift_on && m->x > ENTER_X && m->y > ENTER_Y && lift_gap <= 0) { m->state = 1; m->x = LIFT_X; m->y = LIFT_BOT; lift_gap = 2.6f * m->r + 4; }
        if (m->y > H + 40 || m->x < -40 || m->x > W + 40) { m->x = ENTER_X + 6; m->y = ENTER_Y - 30; m->vx = 0; m->vy = 0; }   /* (lost: back in the trough) */
    }
    lift_gap -= LIFT_V * h;
    /* marbles against each other */
    for (int i = 0; i < nm; i++) for (int j = i + 1; j < nm; j++) {
        Marble *a = &mb[i], *b = &mb[j];
        if (a->state != 0 || b->state != 0) continue;
        float dx = b->x - a->x, dy = b->y - a->y, d2 = dx * dx + dy * dy, R = a->r + b->r;
        if (d2 >= R * R || d2 < 1e-6f) continue;
        float d = sqrtf(d2), nx = dx / d, ny = dy / d, over = (R - d) / 2;
        a->x -= nx * over; a->y -= ny * over; b->x += nx * over; b->y += ny * over;
        float rv = (b->vx - a->vx) * nx + (b->vy - a->vy) * ny;
        if (rv < 0) { float j2 = -rv * 0.9f; a->vx -= nx * j2; a->vy -= ny * j2; b->vx += nx * j2; b->vy += ny * j2; }
    }
}

void mfx_step(float dt, int sub) { for (int i = 0; i < sub; i++) step(dt / sub); }

/* A test run, off the screen: one marble let go at the top; the seconds until it reaches the trough
   (y > goal_y), or -1 if it doesn't within secs (stuck, or out). The track as it is; the marbles kept. */
float mfx_test(float secs, float goal_y) {
    Marble keep[MAXM]; int keep_n = nm; float keep_t = now_t, keep_gap = lift_gap; int keep_l = lapped;
    memcpy(keep, mb, sizeof mb);
    nm = 1; mb[0].x = REL_X; mb[0].y = REL_Y; mb[0].vx = -55; mb[0].vy = 0; mb[0].state = 0; mb[0].r = 9;
    float t = 0, res = -1, h = 1.0f / 240;
    float lastx = mb[0].x, lasty = mb[0].y, still = 0;
    while (t < secs) {
        step(h); t += h;
        if (mb[0].state != 0) { res = t; break; }
        if (mb[0].y > goal_y) { res = t; break; }
        if (fabsf(mb[0].x - lastx) + fabsf(mb[0].y - lasty) < 0.02f) { still += h; if (still > 2) break; } else still = 0;
        lastx = mb[0].x; lasty = mb[0].y;
    }
    memcpy(mb, keep, sizeof mb); nm = keep_n; now_t = keep_t; lift_gap = keep_gap; lapped = keep_l;
    for (int k = 0; k < npin; k++) pin[k].hit = -100;
    return res;
}

/* ------------------------------------------------------------------ drawing: a marble (kfx_custom kind 1) */
static void kfx_custom_draw(int kind, const float *p, const int *box) {
    if (kind != 1) return;
    Marble *m = &mb[(int)p[0]];
    float cx = m->x, cy = m->y, r = m->r, ca = cosf(m->ang), sa = sinf(m->ang);
    uint32_t base = lit(m->rgb, light);
    int br = (base >> 16) & 255, bg2 = (base >> 8) & 255, bb = base & 255;
    for (int y = box[1]; y < box[3]; y++) for (int x = box[0]; x < box[2]; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d2 = dx * dx + dy * dy;
        if (d2 > (r + 0.7f) * (r + 0.7f)) continue;
        float d = sqrtf(d2), cov = r + 0.5f - d; if (cov > 1) cov = 1;
        float k = d / r, shade = 1.05f - 0.45f * k * k;
        /* the swirl inside, turning as it rolls */
        float u = (dx * ca + dy * sa) / r, v = (-dx * sa + dy * ca) / r;
        float sw = fabsf(v - 0.45f * sinf(u * 2.6f));
        int rr = br, gg = bg2, bb2 = bb;
        if (sw < 0.22f) { rr = 255 - (255 - br) / 3; gg = 255 - (255 - bg2) / 3; bb2 = 255 - (255 - bb) / 3; }
        rr = (int)(rr * shade); gg = (int)(gg * shade); bb2 = (int)(bb2 * shade);
        /* the shine */
        float hx = dx + 0.38f * r, hy = dy + 0.4f * r, hd = (hx * hx + hy * hy) / (r * r * 0.07f);
        if (hd < 1) { float s = (1 - hd) * 0.85f; rr += (int)((255 - rr) * s); gg += (int)((255 - gg) * s); bb2 += (int)((255 - bb2) * s); }
        if (rr > 255) rr = 255;
        if (gg > 255) gg = 255;
        if (bb2 > 255) bb2 = 255;
        uint32_t c = ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb2;
        int a = (int)(cov * 256); PUT(out + y * W + x, c, a);
    }
}

/* every marble into the frame's list (one group each) */
void mfx_draw(void) {
    for (int i = 0; i < nm; i++) {
        Marble *m = &mb[i];
        if (m->state == 2) continue;
        kfx_group();
        kfx_custom(1, m->x - m->r - 1, m->y - m->r - 1, m->x + m->r + 1, m->y + m->r + 1, (float)i, 0, 0, 0);
    }
}
