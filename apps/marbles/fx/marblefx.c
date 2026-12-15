/*
 * marblefx: Marble run's physics and its marbles' drawing, in C, with kidfx.c's drawing (included below).
 *
 * The track is line segments (rails, walls: each a capsule, thick) and pins (circles: bumps, bells); the
 * marbles are circles that fall, roll and bounce off them and each other, a few small steps a frame. The
 * lift on the right carries marbles from the trough at the bottom to the top, one at a time, and lets
 * them go onto the first ramp. marbles.py builds the track (and tests it here first: mfx_test) and reads
 * where the marbles are.
 */
#define KFX_CUSTOM 1
#include "kidfx.c"
#include "cabinet.c"

#define MAXSEG 400
#define MAXPIN 200
#define MAXM 32

typedef struct {
    float x0, y0, x1, y1, th, e;
} Seg;
typedef struct {
    float x, y, r, e;
    float hit;
    int sprung;
} Pin;
typedef struct {
    float x, y, vx, vy, ang;
    uint32_t rgb;
    int state; /* 0 rolling, 1 in the lift, 2 not in play */
    float r, travel, entry_x, entry_y;
} Marble;

static Seg seg[MAXSEG];
static int nseg;
static Pin pin[MAXPIN];
static int npin;
static Marble mb[MAXM];
static int nm;
static float G = 640;
static float LIFT_X = 765, LIFT_BOT = 446, LIFT_TOP = 70, LIFT_V = 70, REL_X = 732, REL_Y = 74;
static float ENTER_X = 712, ENTER_Y = 420;
static int lift_on = 1;
static float now_t = 0, cur_h = 1.0f / 150;
#define ROLL_DRAG 0.12f /* (the share of its speed along a rail a marble loses a second) */
static int lapped = 0;
#define PITCH 32.0f
static float drive, motor; /* upward travel of one flight and reduced drive angle */

void mfx_clear(void) {
    nseg = 0;
    npin = 0;
}
void mfx_seg(float x0, float y0, float x1, float y1, float th, float e) {
    if (nseg < MAXSEG) {
        Seg *s = &seg[nseg++];
        s->x0 = x0;
        s->y0 = y0;
        s->x1 = x1;
        s->y1 = y1;
        s->th = th;
        s->e = e;
    }
}
/* A quarter-round shoe removes the square pocket at a turn. */
void mfx_bend(float x, float y, float dir) {
    float x0 = x, y0 = y - BEND_RADIUS;
    for (int i = 1; i <= 6; i++) {
        float a = i * .26179939f;
        float x1 = x + dir * BEND_RADIUS * (1 - cosf(a));
        float y1 = y + BEND_RADIUS * (sinf(a) - 1);
        mfx_seg(x0, y0, x1, y1, 3.5f, .24f);
        x0 = x1;
        y0 = y1;
    }
}
int mfx_pin(float x, float y, float r, float e) {
    if (npin >= MAXPIN) return -1;
    Pin *p = &pin[npin];
    p->x = x;
    p->y = y;
    p->r = r;
    p->e = e;
    p->hit = -100;
    p->sprung = 0;
    return npin++;
}
void mfx_bump(float x, float y, float r) {
    int id = mfx_pin(x, y, r, .35f);
    if (id >= 0) pin[id].sprung = 1;
}
void mfx_lift(float x, float bot, float top, float v, float rel_x, float rel_y, float enter_x, float enter_y) {
    LIFT_X = x;
    LIFT_BOT = bot;
    LIFT_TOP = top;
    LIFT_V = v;
    REL_X = rel_x;
    REL_Y = rel_y;
    ENTER_X = enter_x;
    ENTER_Y = enter_y;
}
void mfx_lift_on(int on) {
    lift_on = on;
} /* (off: marbles wait in the trough; those in the lift still go up) */
void mfx_marbles(int n) {
    nm = n > MAXM ? MAXM : n;
}
void mfx_marble(int i, float x, float y, float r, uint32_t rgb, int state) {
    if (i < 0 || i >= MAXM) return;
    Marble *m = &mb[i];
    m->x = x;
    m->y = y;
    m->vx = 0;
    m->vy = 0;
    m->r = r;
    m->rgb = rgb;
    m->state = state;
    m->ang = 0;
}
float mfx_get(int i, int what) { /* 0 x, 1 y, 2 state, 3 speed */
    Marble *m = &mb[i];
    return what == 0 ? m->x : what == 1 ? m->y : what == 2 ? (float)m->state : sqrtf(m->vx * m->vx + m->vy * m->vy);
}
float mfx_pin_hit(int i) {
    return i >= 0 && i < npin ? pin[i].hit : -100;
}
int mfx_laps(void) {
    return lapped;
}
float mfx_time(void) {
    return now_t;
}

static void collide_point(Marble *m, float px, float py, float rad, float e, float *hit) {
    float dx = m->x - px, dy = m->y - py, d2 = dx * dx + dy * dy, R = m->r + rad;
    if (d2 >= R * R || d2 < 1e-6f) return;
    float d = sqrtf(d2), nx = dx / d, ny = dy / d;
    m->x = px + nx * R;
    m->y = py + ny * R;
    float vn = m->vx * nx + m->vy * ny;
    if (vn < 0) {
        float tx = -ny, ty = nx, vt = m->vx * tx + m->vy * ty;
        if (hit && vn < -60) *hit = now_t;
        vn = -vn * e;
        vt *= 1 - ROLL_DRAG * cur_h;
        m->vx = nx * vn + tx * vt;
        m->vy = ny * vn + ty * vt;
    }
}

/* A flight of the screw picks up a marble at the bottom and rolls it
   through a short curved guide at the head. Both guides connect exactly
   to the rails, so neither transfer needs a jump in screen position. */
static void convey(Marble *m, float distance) {
    m->travel += distance;
    float t = m->travel, rise = LIFT_BOT - LIFT_TOP;
    if (t < 0) {
        float u = sat(1 + t / 21);
        u = u * u * (3 - 2 * u);
        m->x = m->entry_x + (LIFT_X - m->entry_x) * u;
        m->y = m->entry_y + (LIFT_BOT - m->entry_y) * u;
    } else if (t < rise) {
        m->x = LIFT_X;
        m->y = LIFT_BOT - t;
    } else {
        float u = sat((t - rise) / 18);
        m->x = LIFT_X + (REL_X - LIFT_X) * u * u * (2.6f - 1.6f * u);
        m->y = LIFT_TOP + (REL_Y - LIFT_TOP) * u - 16 * u * (1 - u);
        if (u >= 1) {
            m->state = 0;
            m->vx = -55;
            m->vy = 0;
            lapped++;
        }
    }
    m->ang += distance / m->r * (t > rise ? -1.7f : 1);
}

static void step(float h) {
    now_t += h;
    cur_h = h;
    int moving = lift_on;
    for (int i = 0; !moving && i < nm; i++) moving = mb[i].state == 1;
    if (moving) {
        motor += LIFT_V * h * (6.2831853f / (PITCH * 16));
        if (motor >= 6.2831853f) motor -= 6.2831853f;
        drive += LIFT_V * h;
        if (drive >= PITCH) drive -= PITCH;
    }
    /* Keep queued marbles in contact with one another until the next
       flight reaches the mouth of the lift. Only one can board per turn. */
    float lead = PITCH - drive;
    int boarding = lift_on && lead <= 21 && lead > 21 - LIFT_V * h;
    for (int i = 0; i < nm; i++) {
        Marble *m = &mb[i];
        if (m->state == 1) {
            convey(m, LIFT_V * h);
            continue;
        }
        if (m->state != 0) continue;
        m->vy += G * h;
        float sp = sqrtf(m->vx * m->vx + m->vy * m->vy);
        if (sp > 900) {
            m->vx *= 900 / sp;
            m->vy *= 900 / sp;
        }
        m->x += m->vx * h;
        m->y += m->vy * h;
        m->ang += m->vx * h / m->r;
        for (int k = 0; k < nseg; k++) {
            Seg *s = &seg[k];
            float dx = s->x1 - s->x0, dy = s->y1 - s->y0, l2 = dx * dx + dy * dy;
            float t = l2 > 0 ? ((m->x - s->x0) * dx + (m->y - s->y0) * dy) / l2 : 0;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            collide_point(m, s->x0 + t * dx, s->y0 + t * dy, s->th, s->e, NULL);
        }
        for (int k = 0; k < npin; k++) {
            Pin *p = &pin[k];
            /* A spring-loaded bump sinks flush under a slow marble.
               A fast pass still hops over the full crown. */
            float radius = p->r;
            if (p->sprung) radius -= 1.35f * sat((65 - sp) / 38);
            collide_point(m, p->x, p->y, radius, p->e, &p->hit);
        }
        if (boarding && m->x > ENTER_X && m->y > ENTER_Y) {
            boarding = 0;
            m->entry_x = m->x;
            m->entry_y = m->y;
            m->state = 1;
            m->travel = -lead;
        }
        if (m->y > H + 40 || m->x < -40 || m->x > W + 40) {
            m->x = ENTER_X + 6;
            m->y = ENTER_Y - 30;
            m->vx = 0;
            m->vy = 0;
        } /* (lost: back in the trough) */
    }
    /* marbles against each other */
    for (int i = 0; i < nm; i++)
        for (int j = i + 1; j < nm; j++) {
            Marble *a = &mb[i], *b = &mb[j];
            if (a->state != 0 || b->state != 0) continue;
            float dx = b->x - a->x, dy = b->y - a->y, d2 = dx * dx + dy * dy, R = a->r + b->r;
            if (d2 >= R * R || d2 < 1e-6f) continue;
            float d = sqrtf(d2), nx = dx / d, ny = dy / d, over = (R - d) / 2;
            a->x -= nx * over;
            a->y -= ny * over;
            b->x += nx * over;
            b->y += ny * over;
            float rv = (b->vx - a->vx) * nx + (b->vy - a->vy) * ny;
            if (rv < 0) {
                float j2 = -rv * 0.9f;
                a->vx -= nx * j2;
                a->vy -= ny * j2;
                b->vx += nx * j2;
                b->vy += ny * j2;
            }
        }
}

void mfx_step(float dt, int sub) {
    for (int i = 0; i < sub; i++) step(dt / sub);
}

/* A test run, off the screen: one marble let go at the top; the seconds until it reaches the trough
   (y > goal_y), or -1 if it doesn't within secs (stuck, or out). The track as it is; the marbles kept. */
float mfx_test(float secs, float goal_y) {
    Marble keep[MAXM];
    int keep_n = nm;
    float keep_t = now_t, keep_motor = motor, keep_drive = drive;
    int keep_l = lapped;
    memcpy(keep, mb, sizeof mb);
    nm = 1;
    mb[0].x = REL_X;
    mb[0].y = REL_Y;
    mb[0].vx = -55;
    mb[0].vy = 0;
    mb[0].state = 0;
    mb[0].r = keep[0].r;
    float t = 0, res = -1, h = 1.0f / 240;
    float lastx = mb[0].x, lasty = mb[0].y, still = 0;
    while (t < secs) {
        step(h);
        t += h;
        if (mb[0].state != 0) {
            res = t;
            break;
        }
        if (mb[0].y > goal_y) {
            res = t;
            break;
        }
        if (fabsf(mb[0].x - lastx) + fabsf(mb[0].y - lasty) < 0.02f) {
            still += h;
            if (still > 2) break;
        } else
            still = 0;
        lastx = mb[0].x;
        lasty = mb[0].y;
    }
    memcpy(mb, keep, sizeof mb);
    nm = keep_n;
    now_t = keep_t;
    motor = keep_motor;
    lapped = keep_l;
    drive = keep_drive;
    for (int k = 0; k < npin; k++) pin[k].hit = -100;
    return res;
}

/* Use an actual test trajectory to fill the first course. Sample the
   rail section at equal time intervals, and the lift at whole flights.
   Rebuilds still start with the collected marbles in the trough. */
void mfx_prime(void) {
    if (!nm) return;
    drive = motor = 0;
    float secs = mfx_test(48, H + 20);
    if (secs <= 0) return;
    int count = nm;
    float cycle = secs + (LIFT_BOT - LIFT_TOP) / LIFT_V;
    Marble samples[MAXM];
    memcpy(samples, mb, sizeof samples);
    float clock = now_t;
    nm = 1;
    mb[0].x = REL_X;
    mb[0].y = REL_Y;
    mb[0].vx = -55;
    mb[0].vy = 0;
    float time = 0;
    for (int i = 0; i < count; i++) {
        float target = (i + .44f) * cycle / count;
        /* On a shallow approach the sample times can fall on either
           side of the same rebound. Advance until the two balls clear. */
        while (mb[0].state == 0 && time < secs) {
            if (time >= target) {
                int clear = 1;
                for (int j = 0; j < i; j++) {
                    float dx = mb[0].x - samples[j].x, dy = mb[0].y - samples[j].y;
                    if (dx * dx + dy * dy < sqr(2 * mb[0].r + 3)) clear = 0;
                }
                if (clear) break;
            }
            step(1.f / 240);
            time += 1.f / 240;
        }
        uint32_t color = samples[i].rgb;
        samples[i] = mb[0];
        samples[i].rgb = color;
        if (samples[i].state == 1) {
            samples[i].travel = PITCH * floorf(fmaxf(0, target - secs) * LIFT_V / PITCH);
            convey(&samples[i], 0);
        }
    }
    memcpy(mb, samples, sizeof samples);
    nm = count;
    now_t = clock;
    motor = 0;
    drive = 0;
    for (int i = 0; i < npin; i++) pin[i].hit = -100;
}

#include "glass.c"
