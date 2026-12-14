/*
 * Construction site in C: build.py on the kit (kit/), the app on the frame (and a microcontroller's). A digger knocks
 * the last building down and digs the hole, a mixer pours the foundations, the crane puts the next building up,
 * the workers cheer; a building about every hour (or one a day), where it's at going by the clock. Its functions
 * are build.py's, under the same names, in the same order.
 *
 * build.py's jobs are generators (one step a frame); here each job is a list of steps (Op: move, wait, pose, the
 * crane, and what happens between them), made when the job starts and done one frame at a time, as the
 * generators are: a step already done goes straight on to the next in the same frame.
 *
 * Not the same as build.py: its own random numbers (krng), so the workers wander and the dust flies differently;
 * pictures drawn twice the size are halved by 2x2 averages (Pillow's LANCZOS: sharper).
 * Environment as build.py's: BUILD_FB (the screen), BUILD_AT, BUILD_KIND (with APP_SIM), APP_SIM, APP_NOW,
 * APP_SEED, APP_DATA.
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
#define FPS 20
#define DT (1.0f / FPS)
#define GROUND 410
#define BX0 256                                  /* the building: its left, a bay's width, a floor's height */
#define UW 50
#define FH 36
static const int PIT[3] = { 242, 572, 40 };      /* the hole: x0, x1, depth */
static const int PILE[2] = { 588, 668 };         /* the stack of parts the crane takes from */
static const int TOWER[2] = { 690, 714 };        /* the crane's tower */
#define JY 112                                   /* the crane's jib */
#define EXC_HOME 200
#define TRUCK_PARK 18
#define MIXER_PARK 112
static const int HEAD[4] = { 10, 6, 440, 104 };
static const int CARD[4] = { 450, 10, 790, 100 };
static const int HOLD_BAR[4] = { 18, 100, 178, 103 };
#define YELLOW 0xfac428u
#define YELLOW_TEXT 0x1e1604u
#define STEEL 0xc45430u
#define SHOW_SECS 240                            /* (a finished building stands this long before the next, quick mode) */
#define DAY_START 8.0
#define DAY_END 17.0

/* the buildings: name, floors, bays, wall, window, roof pitched?, extra on the roof, sign, the way it's said */
typedef struct { const char *name; int floors, bays; uint32_t wall, win; bool pitched; const char *extra, *label, *said; } Kind;
static const Kind KINDS[5] = {
    { "house", 2, 4, 0xbe5c46, 0xd2ecf8, true, NULL, "HOME", "a house" },
    { "school", 2, 6, 0xecc46e, 0xd2ecf8, false, "clock", "SCHOOL", "a school" },
    { "fire station", 2, 5, 0xcc382c, 0xd2ecf8, false, "bell", "FIRE STATION", "a fire station" },
    { "flats", 4, 5, 0xe2ded2, 0xbedcf0, false, "tank", "APARTMENTS", "a block of flats" },
    { "tower", 6, 4, 0x78a8ce, 0xaad2ec, false, "antenna", "OFFICES", "an office tower" },
};
#define NKINDS 5
static const char *const FACTS[] = {
    "A tower crane builds itself taller: it lifts new pieces of its own tower into place.",
    "The heavy blocks at the back of the crane balance the load at the front, like a seesaw.",
    "Concrete is made of cement, sand, gravel and water. It goes hard like rock.",
    "A cement mixer's drum keeps turning so the concrete stays runny until it's poured.",
    "Foundations spread a building's weight over the ground, so it doesn't sink.",
    "The tallest building in the world, in Dubai, is 828 metres high: 163 floors.",
    "Builders wear hard hats in case something falls from above.",
    "Steel beams are joined together with bolts and by welding: melting them together.",
    "A big digger can scoop up as much as a car weighs in one go.",
    "Before building starts, surveyors measure the ground so everything is straight and level.",
};
#define NFACTS ((int)(sizeof FACTS / sizeof FACTS[0]))

/* the digger's poses: boom, stick, bucket angles (radians), slew (0 facing the site, pi facing the truck), reach */
enum { HOME, PIT_IN, PIT_CURL, RUBBLE_IN, RUBBLE_CURL, UP, UP_BACK, DUMP };
static const float POSES[8][5] = {
    { 0.9f, -2.0f, -1.2f, 0.0f, 1.0f }, { -0.12f, -1.05f, -0.5f, 0.0f, 1.0f }, { -0.02f, -1.35f, -2.1f, 0.0f, 1.0f },
    { 0.05f, -1.2f, -0.6f, 0.0f, 1.0f }, { 0.15f, -1.45f, -2.1f, 0.0f, 1.0f }, { 0.75f, -1.4f, -2.1f, 0.0f, 1.0f },
    { 0.75f, -1.4f, -2.1f, (float)M_PI, 1.0f }, { 0.6f, -1.0f, -0.1f, (float)M_PI, 1.0f } };

static float lerp(float a, float b, float k) { return a + (b - a) * k; }
static uint32_t mix(uint32_t c, uint32_t d, float k) { return k_rgb((int)lerp(k_r(c), k_r(d), k), (int)lerp(k_g(c), k_g(d), k), (int)lerp(k_b(c), k_b(d), k)); }
static double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static float smooth(float v) { v = (float)clampd(v, 0, 1); return v * v * (3 - 2 * v); }

/* the jobs to put up building ki (after knocking down the one before) */
enum { J_DEMOL, J_HAUL, J_DIG, J_AWAY, J_POUR, J_LIFT, J_FINISH };
enum { L_BEAM, L_WALL, L_ROOF, L_SIGN };
typedef struct { int type, a, what, f, j; float weight; } Job;
static int plan(int ki, Job *jobs)
{
    int n = 0, floors = KINDS[ki].floors, bays = KINDS[ki].bays, oldn = KINDS[(ki + NKINDS - 1) % NKINDS].floors;
    for (int f = oldn - 1; f >= 0; f--) jobs[n++] = (Job){ J_DEMOL, f, 0, 0, 0, 16 };
    for (int i = 0; i < 2; i++) jobs[n++] = (Job){ J_HAUL, i, 0, 0, 0, 42 };
    for (int i = 0; i < 3; i++) jobs[n++] = (Job){ J_DIG, i, 0, 0, 0, 42 };
    jobs[n++] = (Job){ J_AWAY, 0, 0, 0, 0, 8 }; jobs[n++] = (Job){ J_POUR, 0, 0, 0, 0, 40 };
    for (int f = 0; f < floors; f++) {
        jobs[n++] = (Job){ J_LIFT, 0, L_BEAM, f, 0, 30 };
        for (int j = 0; j < bays; j++) jobs[n++] = (Job){ J_LIFT, 0, L_WALL, f, j, 30 };
    }
    jobs[n++] = (Job){ J_LIFT, 0, L_ROOF, floors, 0, 30 }; jobs[n++] = (Job){ J_LIFT, 0, L_ROOF, floors, 1, 30 };
    jobs[n++] = (Job){ J_LIFT, 0, L_SIGN, floors, 0, 30 }; jobs[n++] = (Job){ J_FINISH, 0, 0, 0, 0, 12 };
    return n;
}

static int cycle_secs(int ki)
{
    Job jobs[64]; int n = plan(ki, jobs); double s = 0;
    for (int i = 0; i < n; i++) s += jobs[i].weight;
    return (int)(s * 1.2) + SHOW_SECS;
}

/* ---------------------------------------------------------------- the app */
static kconf conf;
static krng R;
/* base: the scene (the sky, the city, the ground, the crane) in this light. Kept: only it, and what's behind the
   writing at the top; the scene by day and by night, and the site, drawn again a strip at a time when they change */
static kimg screen, base, head_bg, card_bg;
#ifdef KIT_STRIP_ROWS
#define ROWS KIT_STRIP_ROWS
#else
#define ROWS H
#endif
static double start_wall;
static struct { float x, pose[5], load, wheel; } exc = { -140.0f, { 0.9f, -2.0f, -1.2f, 0.0f, 1.0f }, 0, 0 };
static struct { float x, load, wheel; } truck = { -170.0f, 0, 0 };
static struct { float x, drum, pour, wheel; } mixer = { -230.0f, 0, 0, 0 };
typedef struct { int kind; float x, w, h, bottom; uint32_t rgb, win; int side; } Load;
enum { K_BEAM, K_WALL, K_ROOF, K_BOX, K_SIGN };
static struct { float x, y; bool has; Load load; } crane = { 500.0f, JY + 40.0f, false };
static struct { float x, tx, phase; uint32_t hat; float jump, wait; } workers[3];
#define MAXDUST 64
static struct { float x, y, t, r; } dust[MAXDUST]; static int ndust;
static double light_k = -1; static bool layer_ok; static int layer_key[16];
static bool shown_ok; static int shown_key[8]; static char shown_doing[160];
static khold hold;
static int fact_i; static double fact_at;
static bool have_cycle; static int cycle[3];
static int ki;
static Job jobs[64]; static int njobs, ji; static double job_t;
static struct { int old, old_floors; bool old_roof; float rubble, pit, found; int beams, walls[8], roof; bool sign, done; } st;
static volatile int quit_;
void build_stop(void) { quit_ = 1; }

static bool day_mode(void) { return !strcmp(k_conf_get(&conf, "PACE", "hour"), "day"); }

/* ---- the schedule: which building, and how far it should be */
static void where(int *cid, int *kind, double *start, double *end)
{
    double wall = k_wall(); const char *e;
    if (k_sim && (e = getenv("BUILD_AT")) && *e) {                  /* (tools/snap.py: that far through building BUILD_KIND) */
        const char *k = getenv("BUILD_KIND"); int kk = k && *k ? atoi(k) : 1; double work = cycle_secs(kk) - SHOW_SECS;
        *start = start_wall - atof(e) * work; *end = *start + work;
        cid[0] = 0; cid[1] = kk; cid[2] = 0; *kind = kk; return;
    }
    if (day_mode()) {
        ktm lt; k_local(wall, &lt);
        int day = (int)floor((wall + kp_utc_offset(wall)) / 86400);
        double midnight = wall - (lt.hour * 3600 + lt.min * 60 + lt.sec);
        *start = midnight + DAY_START * 3600; *end = midnight + DAY_END * 3600;
        if (lt.hour + lt.min / 60.0 < DAY_START) { day--; *start -= 86400; *end -= 86400; }
        cid[0] = 1; cid[1] = day; cid[2] = 0; *kind = ((day % NKINDS) + NKINDS) % NKINDS; return;
    }
    double period = 0;
    for (int k = 0; k < NKINDS; k++) period += cycle_secs(k);
    double n = floor(wall / period), pos = wall - n * period;
    for (int k = 0; k < NKINDS; k++) {
        int c = cycle_secs(k);
        if (pos < c) { *start = wall - pos; *end = *start + c - SHOW_SECS; cid[0] = 2; cid[1] = (int)n; cid[2] = k; *kind = k; return; }
        pos -= c;
    }
    cid[0] = 2; cid[1] = (int)n; cid[2] = 0; *kind = 0; *start = wall; *end = wall + 60;
}

static double target(void)
{
    int cid[3], k; double start, end; where(cid, &k, &start, &end);
    return clampd((k_wall() - start) / fmax(1.0, end - start), 0, 1);
}

static double progress(void)
{
    double total = 0, done = 0;
    for (int i = 0; i < njobs; i++) { total += jobs[i].weight; if (i < ji) done += jobs[i].weight; }
    if (ji < njobs) done += jobs[ji].weight * fmin(0.95, job_t / fmax(1.0, jobs[ji].weight));
    return done / total;
}

/* ---- the jobs, as they happen: a list of steps */
enum { OP_MOVE, OP_WAIT, OP_POSE, OP_CRANE, OP_POUR,                 /* (steps that take frames) */
       OP_APPLY, OP_DUST, OP_LOADED, OP_DUMPED, OP_TRUCK0, OP_HOOK, OP_DROP, OP_CHEER, OP_POUR_END };
enum { P_FIXED, P_REACH, P_BITE };
typedef struct { int op, obj, k, ptype; float a, b, pose[5]; bool slow; } Op;
static Op ops[64]; static int nops, opi; static bool running;
static struct { float t, from[5]; bool started; int i; } cur;     /* (the step being done) */
static float job_a1;
static Load job_load;

static void apply(const Job *job);
static Load load_shape(int what, int f, int j);
static float top_y(void);

static void op(int o, int obj, float a, float b) { if (nops < 64) ops[nops++] = (Op){ o, obj, 0, 0, a, b, { 0 }, false }; }
static void op_pose(int p, float secs) { op(OP_POSE, 0, secs, 0); ops[nops - 1].ptype = P_FIXED; memcpy(ops[nops - 1].pose, POSES[p], sizeof POSES[p]); }
static void op_pose_t(int ptype, float secs) { op(OP_POSE, 0, secs, 0); ops[nops - 1].ptype = ptype; }
static void op_crane(float x, float y, bool slow) { op(OP_CRANE, 0, x, y); ops[nops - 1].slow = slow; }
static void op_k(int o, int k) { op(o, 0, 0, 0); ops[nops - 1].k = k; }

static void run_job(const Job *job)                              /* (the steps; what's worked out before the first is worked out now) */
{
    nops = 0; opi = 0; memset(&cur, 0, sizeof cur);
    int t = job->type;
    if ((t == J_DEMOL || t == J_HAUL || t == J_DIG) && exc.x < EXC_HOME - 1) { op_pose(HOME, 0.5f); op(OP_MOVE, 0, EXC_HOME, 40); }
    if (t == J_DEMOL) {
        op_pose_t(P_REACH, 2.0f);
        for (int k = 0; k < 5; k++) { op_pose_t(P_BITE, 0.8f); op(OP_DUST, 0, 0, 0); op_pose_t(P_REACH, 0.8f); }
        op(OP_APPLY, 0, 0, 0);
        op_pose(HOME, 1.5f);
    } else if (t == J_HAUL || t == J_DIG) {
        op(OP_TRUCK0, 0, 0, 0);
        op(OP_MOVE, 1, TRUCK_PARK, 70);
        for (int k = 0; k < 3; k++) {
            op_pose(t == J_DIG ? PIT_IN : RUBBLE_IN, 1.6f); op_pose(t == J_DIG ? PIT_CURL : RUBBLE_CURL, 0.9f);
            op_k(OP_LOADED, k);
            op_pose(UP, 1.0f); op_pose(UP_BACK, 1.6f); op_pose(DUMP, 0.8f);
            op_k(OP_DUMPED, k);
            op(OP_WAIT, 0, 0.4f, 0);
            op_pose(UP_BACK, 0.6f); op_pose(UP, 1.6f);
        }
        op_pose(HOME, 1.0f);
        op(OP_MOVE, 1, -170, 80);
        op(OP_APPLY, 0, 0, 0);
    } else if (t == J_AWAY) {
        op_pose(HOME, 0.6f); op(OP_MOVE, 0, -140, 50);
    } else if (t == J_POUR) {
        op(OP_MOVE, 2, MIXER_PARK, 45); op(OP_WAIT, 0, 1.0f, 0);
        op(OP_POUR, 0, 0, 0); op(OP_POUR_END, 0, 0, 0);
        op(OP_WAIT, 0, 1.0f, 0); op(OP_MOVE, 2, -230, 55);
    } else if (t == J_LIFT) {
        job_load = load_shape(job->what, job->f, job->j);
        float lx = job_load.x, bottom = job_load.bottom;
        float travel = fminf(JY + 40.0f, top_y() - job_load.h - 30); travel = fmaxf(JY + 22.0f, travel);
        float pick_x = (PILE[0] + PILE[1]) / 2.0f;
        op_crane(pick_x, travel, false); op_crane(pick_x, GROUND - 34 - job_load.h - 14, false);
        op(OP_WAIT, 0, 1.2f, 0); op(OP_HOOK, 0, 0, 0);
        op_crane(pick_x, travel, false); op_crane(lx, travel, false); op_crane(lx, bottom - job_load.h - 14, true);
        op(OP_WAIT, 0, 1.5f, 0); op(OP_DROP, 0, 0, 0);
        op_crane(lx, travel, false);
    } else if (t == J_FINISH) {
        op(OP_CHEER, 0, 0, 0); op(OP_WAIT, 0, 8, 0); op(OP_APPLY, 0, 0, 0);
    }
    running = true;
}

static float *obj_x(int o) { return o == 0 ? &exc.x : o == 1 ? &truck.x : &mixer.x; }
static float *obj_wheel(int o) { return o == 0 ? &exc.wheel : o == 1 ? &truck.wheel : &mixer.wheel; }

/* one step's frame: true if it took one (the generator yielded), false if it's done (on to the next) */
static bool op_tick(const Op *o)
{
    const Job *job = &jobs[ji];
    switch (o->op) {
    case OP_MOVE: {
        float *x = obj_x(o->obj);
        if (fabsf(*x - o->a) > 0.5f) { float d = (float)clampd(o->a - *x, -o->b * DT, o->b * DT); *x += d; *obj_wheel(o->obj) += d; return true; }
        return false;
    }
    case OP_WAIT:
        if (cur.t < o->a) { cur.t += DT; return true; }
        return false;
    case OP_POSE: {
        float to[5];
        if (!cur.started) {
            memcpy(cur.from, exc.pose, sizeof cur.from); cur.started = true;
            if (o->ptype == P_REACH && job_a1 == 0) {               /* (the floor it bites: worked out from where the digger is now) */
                float ty = GROUND - (job->a + 1) * FH + 8, tx = BX0 + 30, px = exc.x + 22, py = GROUND - 38;
                job_a1 = atan2f(py - ty, tx - px) + 0.25f;
            }
        }
        if (o->ptype == P_FIXED) memcpy(to, o->pose, sizeof to);
        else if (o->ptype == P_REACH) { float r[5] = { job_a1, -0.45f, -1.1f, 0.0f, 1.75f }; memcpy(to, r, sizeof to); }
        else { float b[5] = { job_a1 + 0.08f, -0.35f, -1.7f, 0.0f, 1.75f }; memcpy(to, b, sizeof to); }
        if (cur.t < o->a) {
            cur.t += DT; float k = smooth(cur.t / o->a);
            for (int i = 0; i < 5; i++) exc.pose[i] = lerp(cur.from[i], to[i], k);
            return true;
        }
        return false;
    }
    case OP_CRANE: {                                              /* (the hook: up first, then across, then down) */
        float sx = 46 * DT, sy = (o->slow ? 22 : 48) * DT, x = o->a, y = o->b;
        if (y < crane.y - 0.5f) { crane.y -= fminf(sy, crane.y - y); return true; }
        if (fabsf(crane.x - x) > 0.5f) { crane.x += (float)clampd(x - crane.x, -sx, sx); return true; }
        if (fabsf(crane.y - y) > 0.5f) { crane.y += (float)clampd(y - crane.y, -sy, sy); return true; }
        return false;
    }
    case OP_POUR:
        if (cur.i < 360) {
            mixer.pour = 1.0f; st.found = (cur.i + 1) * DT / 18; if (cur.i % 10 == 0) layer_ok = false;
            cur.i++; return true;
        }
        return false;
    case OP_POUR_END: mixer.pour = 0; apply(job); return false;
    case OP_APPLY: apply(job); return false;
    case OP_DUST: {
        float ty = GROUND - (job->a + 1) * FH + 8, tx = BX0 + 30;
        for (int i = 0; i < 3 && ndust < MAXDUST; i++) {
            dust[ndust].x = tx + (float)k_uniform(&R, 0, KINDS[st.old].bays * UW); dust[ndust].y = ty + (float)k_uniform(&R, -6, 20);
            dust[ndust].t = 0; dust[ndust].r = (float)k_uniform(&R, 8, 16); ndust++;
        }
        return false;
    }
    case OP_LOADED:
        exc.load = 1.0f;
        if (job->type == J_DIG) st.pit = (job->a + (o->k + 1) / 3.0f) / 3;
        else st.rubble = fmaxf(0, st.rubble - 1.0f / 6);
        layer_ok = false;
        return false;
    case OP_DUMPED: exc.load = 0; truck.load = (o->k + 1) / 3.0f; return false;
    case OP_TRUCK0: truck.load = 0; return false;
    case OP_HOOK: crane.has = true; crane.load = job_load; return false;
    case OP_DROP: crane.has = false; apply(job); return false;
    case OP_CHEER: for (int i = 0; i < 3; i++) workers[i].jump = 6.0f; return false;
    }
    return false;
}

/* the job's next frame: false when it's done */
static bool job_next(void)
{
    while (opi < nops) {
        if (op_tick(&ops[opi])) return true;
        opi++; memset(&cur, 0, sizeof cur);
    }
    return false;
}

/* everyone where they'd be between jobs (after catching up) */
static void park(void)
{
    int nxt = ji < njobs ? jobs[ji].type : -1;
    exc.x = nxt == J_DEMOL || nxt == J_HAUL || nxt == J_DIG || nxt == J_AWAY ? EXC_HOME : -140.0f;
    memcpy(exc.pose, POSES[HOME], sizeof exc.pose); exc.load = 0;
    truck.x = -170; truck.load = 0;
    mixer.x = -230; mixer.pour = 0;
    crane.has = false; crane.y = JY + 40.0f;
    ndust = 0;
}

static void start_cycle(int k)
{
    ki = k;
    njobs = plan(ki, jobs); ji = 0; job_t = 0; running = false; job_a1 = 0;
    int old = (ki + NKINDS - 1) % NKINDS;
    memset(&st, 0, sizeof st);
    st.old = old; st.old_floors = KINDS[old].floors; st.old_roof = true;
    layer_ok = false;
}

/* a new cycle (a new building), or catching up: jobs done at once until it's where the clock says */
static void sync(bool start)
{
    int cid[3], k; double s, e; where(cid, &k, &s, &e);
    if (!have_cycle || memcmp(cid, cycle, sizeof cid)) { memcpy(cycle, cid, sizeof cid); have_cycle = true; start_cycle(k); }
    double tgt = target();
    if (progress() < tgt - 0.03 || start) {
        bool skipped = false;
        while (ji < njobs && progress() < tgt - 0.01) { apply(&jobs[ji]); ji++; job_t = 0; running = false; job_a1 = 0; skipped = true; }
        if (skipped) park();
    }
}

/* what each job does to the site, when it's done */
static void apply(const Job *job)
{
    switch (job->type) {
    case J_DEMOL: st.old_floors = job->a; st.old_roof = false; st.rubble = fminf(1.0f, st.rubble + 1.0f / KINDS[st.old].floors); break;
    case J_HAUL: st.rubble = job->a == 0 ? fmaxf(0, st.rubble - 0.5f) : 0; break;
    case J_DIG: st.pit = (job->a + 1) / 3.0f; break;
    case J_POUR: st.found = 1.0f; break;
    case J_LIFT:
        if (job->what == L_BEAM) st.beams = job->f + 1;
        else if (job->what == L_WALL) st.walls[job->f] = job->j + 1;
        else if (job->what == L_ROOF) st.roof = job->j + 1;
        else st.sign = true;
        break;
    case J_FINISH: st.done = true; break;
    }
    layer_ok = false;
}

static void describe(const Job *job, char *s, int n)
{
    const char *name = KINDS[ki].said;
    switch (job->type) {
    case J_DEMOL: snprintf(s, (size_t)n, "Knocking down the old %s: the long-armed digger munches it, floor by floor.", KINDS[st.old].name); return;
    case J_HAUL: snprintf(s, (size_t)n, "Clearing up: the digger loads the rubble into a dump truck, to take away."); return;
    case J_DIG: snprintf(s, (size_t)n, "Digging the hole for the foundations: the strong bottom part that holds the building up."); return;
    case J_AWAY: snprintf(s, (size_t)n, "The digger's job is done: off it goes."); return;
    case J_POUR: snprintf(s, (size_t)n, "The cement mixer backs up and pours concrete into the hole. Its drum keeps turning so the concrete doesn't set."); return;
    case J_LIFT:
        if (job->what == L_BEAM) snprintf(s, (size_t)n, "The crane lifts a steel beam for floor %d of %s.", job->f + 1, name);
        else if (job->what == L_WALL) snprintf(s, (size_t)n, "The crane lifts a wall onto floor %d. The workers bolt it in place.", job->f + 1);
        else if (job->what == L_ROOF) snprintf(s, (size_t)n, "Up goes the roof!");
        else snprintf(s, (size_t)n, "And the sign goes up.");
        return;
    case J_FINISH: snprintf(s, (size_t)n, "Finished: %s! The workers cheer.", name); return;
    }
    s[0] = 0;
}

static float top_y(void) { return GROUND - (st.beams > 0 ? st.beams : 0) * FH - (st.roof ? 8 : 0); }

static Load load_shape(int what, int f, int j)
{
    const Kind *k = &KINDS[ki]; int bays = k->bays, floors = k->floors;
    Load l = { 0 };
    if (what == L_BEAM) l = (Load){ K_BEAM, BX0 + bays * UW / 2.0f, bays * UW, 6, GROUND - (f + 1) * FH + 6, STEEL, 0, 0 };
    else if (what == L_WALL) l = (Load){ K_WALL, BX0 + (j + 0.5f) * UW, UW - 4, FH - 6, GROUND - f * FH, k->wall, k->win, 0 };
    else if (what == L_ROOF) {
        if (k->pitched) l = (Load){ K_ROOF, BX0 + (j + 0.5f) * bays * UW / 2.0f, bays * UW / 2.0f + 8, 34, GROUND - floors * FH, 0x604036, 0, j };
        else if (j == 0) l = (Load){ K_BEAM, BX0 + bays * UW / 2.0f, bays * UW + 8, 8, GROUND - floors * FH, 0x969696, 0, 0 };
        else l = (Load){ K_BOX, BX0 + bays * UW / 2.0f, 34, 30, GROUND - floors * FH - 8, 0x82828c, 0, 0 };
    } else l = (Load){ K_SIGN, BX0 + bays * UW / 2.0f, fminf(bays * UW - 10, 150), 16, GROUND - FH * (floors - 1) - 4, 0x2850a0, 0, 0 };
    return l;
}

/* ---- pictures */
static uint32_t dimc(uint32_t c, bool night, float k) { return night ? mix(c, 0x0e1428, k) : c; }

/* ImageDraw.rectangle's outline, width px in from its edges (x1, y1 the last pixels) */
static void outline(kimg *d, int x0, int y0, int x1, int y1, int width, uint32_t c)
{
    k_rect(d, x0, y0, x1, y0 + width - 1, c); k_rect(d, x0, y1 - width + 1, x1, y1, c);   /* (k_rect: x1, y1 the last pixels too) */
    k_rect(d, x0, y0, x0 + width - 1, y1, c); k_rect(d, x1 - width + 1, y0, x1, y1, c);
}

/* the scene by day or night (img perhaps a strip of it: its rows from img->oy) */
static void scene(kimg *img, bool night)
{
    kimg *d = img;
    uint32_t top = night ? 0x080e22 : 0x78b8ec, low = night ? 0x1e2a4a : 0xd6e8f6;
    for (int y = 0; y < GROUND; y += 3) k_rect(d, 0, y, W, y + 3, mix(top, low, (float)y / GROUND));
    krng r; k_seed(&r, 9);
    if (night)
        for (int i = 0; i < 80; i++) { float x = (float)k_uniform(&r, 0, W), y = (float)k_uniform(&r, 0, 260), rr = (float)k_uniform(&r, 0.5, 1.3); k_ellipse(d, x - rr, y - rr, x + rr, y + rr, 0xdce0f6); }
    uint32_t city = night ? 0x1a243c : 0xacc0d6;                     /* the city behind */
    double x = 0;
    while (x < W) {
        double w = k_uniform(&r, 30, 70), h = k_uniform(&r, 40, 150);
        k_rect(d, (float)x, (float)(GROUND - h), (float)(x + w), GROUND, city);
        if (night)
            for (int wy = (int)(GROUND - h + 8); wy < GROUND - 10; wy += 12)
                for (int wx = (int)(x + 5); wx < (int)(x + w - 6); wx += 10)
                    if (k_random(&r) < 0.3) k_rect(d, wx, wy, wx + 4, wy + 5, 0xe6c86e);
        x += w + k_uniform(&r, 2, 10);
    }
    /* the ground; the parts' stack; the crane */
    k_rect(d, 0, GROUND, W, H, night ? 0x2c2622 : 0x967856);
    for (int i = 0; i < 260; i++) {
        float xx = (float)k_uniform(&r, 0, W), y = (float)k_uniform(&r, GROUND + 2, H), rr = (float)k_uniform(&r, 0.8, 2.6);
        k_ellipse(d, xx - rr, y - rr * 0.6f, xx + rr, y + rr * 0.6f, night ? 0x221e1c : 0x765e42);
    }
    k_rect(d, 0, H - 20, W, H, night ? 0x24242a : 0x6e6e72);
    for (int xx = 0; xx < W; xx += 60) k_rect(d, xx + 10, H - 11, xx + 40, H - 8, night ? 0x5a543c : 0xf0dc78);
    for (int i = 0; i < 4; i++) k_rect(d, PILE[0], GROUND - 8 - i * 7, PILE[1], GROUND - 2 - i * 7, dimc(i % 2 ? 0xc85a32 : 0xb4b4b0, night, 0.65f));
    for (int i = 0; i < 3; i++) k_rect(d, PILE[0] + 6 + i * 2, GROUND - 34 - i * 2, PILE[1] - 6 - i * 2, GROUND - 28 - i * 2, dimc(0x969696, night, 0.65f));
    uint32_t cy = dimc(0xfac428, night, 0.65f), cd = dimc(0xc89614, night, 0.65f);
    int x0 = TOWER[0], x1 = TOWER[1];
    outline(d, x0, JY - 30, x1, GROUND, 3, cy);
    for (int y = GROUND; y > JY - 30; y -= 24) {
        float a[4] = { x0, y, x1, y - 24 }, b[4] = { x1, y, x0, y - 24 };
        k_line(d, a, 2, 2, cy); k_line(d, b, 2, 2, cy);
    }
    k_rect(d, x0 - 14, GROUND - 6, x1 + 14, GROUND, dimc(0x78787c, night, 0.65f));
    int jx0 = 150;
    outline(d, jx0, JY - 10, x1 + 80, JY, 2, cy);
    for (int xx = jx0; xx < x1 + 80; xx += 18) {
        float a[4] = { xx, JY, xx + 9, JY - 10 }, b[4] = { xx + 9, JY - 10, xx + 18, JY };
        k_line(d, a, 2, 2, cy); k_line(d, b, 2, 2, cy);
    }
    float tri[6] = { x0 - 2, JY - 10, x1 + 2, JY - 10, (x0 + x1) / 2.0f, JY - 52 }; k_poly_outline(d, tri, 3, cy);
    float l1[4] = { (x0 + x1) / 2.0f, JY - 52, jx0 + 60, JY - 10 }, l2[4] = { (x0 + x1) / 2.0f, JY - 52, x1 + 76, JY - 10 };
    k_line(d, l1, 2, 2, cd); k_line(d, l2, 2, 2, cd);
    k_rect(d, x1 + 46, JY, x1 + 80, JY + 26, dimc(0x78787c, night, 0.65f));
    k_rect(d, x0 - 18, JY + 2, x0 + 4, JY + 22, cy); k_rect(d, x0 - 15, JY + 5, x0 + 1, JY + 14, night ? 0xe6c86e : 0x96c8e6);
}

static void rect2(kimg *d, int a, int b, int c, int e, uint32_t col) { k_rect(d, a * 2, b * 2, c * 2, e * 2, col); }

static void dump_truck(void)
{
    kimg big = k_new_layer(260, 128), img = k_new_layer(130, 64);
    if (!big.px || !img.px) { k_free(&big); k_free(&img); return; }
    rect2(&big, 4, 44, 124, 50, 0x3c3c40);
    float body[8] = { 4, 28, 172, 28, 164, 88, 16, 88 }; k_poly(&big, body, 4, 0xee961e);
    rect2(&big, 90, 16, 124, 46, 0xee961e); rect2(&big, 98, 20, 120, 32, 0xaad6ec); rect2(&big, 88, 10, 92, 46, 0x3c3c40);
    static const int XS[3] = { 22, 62, 108 };
    for (int i = 0; i < 3; i++) { int x = XS[i]; k_ellipse(&big, (x - 10) * 2, 84, (x + 10) * 2, 124, 0x242428); k_ellipse(&big, (x - 4) * 2, 96, (x + 4) * 2, 112, 0x969696); }
    k_half(&big, &img); kfx_sprite_img(0, &img);
    k_free(&big); k_free(&img);
}

static void mixer_truck(void)
{
    kimg big = k_new_layer(280, 140), img = k_new_layer(140, 70);
    if (!big.px || !img.px) { k_free(&big); k_free(&img); return; }
    rect2(&big, 6, 50, 134, 56, 0x3c3c40);
    rect2(&big, 4, 22, 38, 52, 0xf0f0ec); rect2(&big, 8, 26, 30, 38, 0xaad6ec); rect2(&big, 38, 18, 42, 52, 0x3c3c40);
    float chute[8] = { 236, 60, 276, 88, 268, 96, 232, 76 }; k_poly(&big, chute, 4, 0x5a5a60);
    static const int XS[3] = { 20, 84, 112 };
    for (int i = 0; i < 3; i++) { int x = XS[i]; k_ellipse(&big, (x - 10) * 2, 96, (x + 10) * 2, 136, 0x242428); k_ellipse(&big, (x - 4) * 2, 108, (x + 4) * 2, 124, 0x969696); }
    k_half(&big, &img); kfx_sprite_img(1, &img);
    k_free(&big); k_free(&img);
}

static void draw_building(kimg *d, int k, int nfloors, int beams, const int *walls, int nwalls, int roof, bool sign, bool done, bool night)
{
    const Kind *K = &KINDS[k];
    int floors = K->floors, bays = K->bays, w = bays * UW;
    const char *name = K->name;
#define DIM(c) dimc((c), night, 0.6f)
    for (int f = 0; f < (floors < nfloors ? floors : nfloors); f++) {
        int yb = GROUND - f * FH, yt = GROUND - (f + 1) * FH;
        for (int j = 0; j < (f < nwalls ? walls[f] : 0); j++) {
            int x = BX0 + j * UW;
            k_rect(d, x + 1, yt + 4, x + UW - 1, yb, DIM(K->wall));
            bool lit = done && night;
            uint32_t wc = lit ? 0xfad678 : DIM(K->win);
            if (!strcmp(name, "fire station") && f == 0) {
                k_rect(d, x + 6, yt + 9, x + UW - 6, yb, DIM(0xececec));
                for (int yy = yt + 13; yy < yb; yy += 4) { float l[4] = { x + 6, yy, x + UW - 6, yy }; k_line(d, l, 2, 1, DIM(0xb4b4b4)); }
            } else if (!strcmp(name, "house") && f == 0 && j == 1) {
                k_rect(d, x + 14, yt + 10, x + 30, yb, DIM(0x6e4632)); k_ellipse(d, x + 25, yt + 18, x + 28, yt + 21, DIM(0xf0c83c));
            } else if (!strcmp(name, "tower")) {
                k_rect(d, x + 3, yt + 7, x + UW - 3, yb - 3, wc); float l[4] = { x + UW / 2.0f, yt + 7, x + UW / 2.0f, yb - 3 }; k_line(d, l, 2, 1, DIM(0x5a7896));
            } else if (!strcmp(name, "school")) {
                k_rect(d, x + 5, yt + 9, x + UW - 5, yb - 6, wc); float l[4] = { x + 5, (yt + yb) / 2.0f + 1, x + UW - 5, (yt + yb) / 2.0f + 1 }; k_line(d, l, 2, 1, DIM(0xffffff));
            } else {
                k_rect(d, x + 11, yt + 9, x + UW - 11, yb - 7, wc); float l[4] = { x + UW / 2.0f, yt + 9, x + UW / 2.0f, yb - 7 }; k_line(d, l, 2, 1, DIM(0xffffff));
                if (!strcmp(name, "flats") && f > 0) k_rect(d, x + 7, yb - 7, x + UW - 7, yb - 4, DIM(0x5a5a60));
            }
        }
        if (f < beams) {
            k_rect(d, BX0, yt, BX0 + w, yt + 4, DIM(STEEL));
            for (int j = 0; j <= bays; j++) k_rect(d, BX0 + j * UW - 2, yt, BX0 + j * UW + 1, yb, DIM(STEEL));
        }
    }
    float top = GROUND - (floors < nfloors ? floors : nfloors) * FH;
    if (roof >= 1 && nfloors >= floors) {
        if (K->pitched) {
            for (int side = 0; side < (roof < 2 ? roof : 2); side++) {
                float xa = side == 0 ? BX0 - 6 : BX0 + w / 2.0f, xb = side == 0 ? BX0 + w / 2.0f : BX0 + w + 6;
                if (side == 0) { float p[6] = { xa, top, xb, top, BX0 + w / 2.0f, top - 34 }; k_poly(d, p, 3, DIM(0x6e463a)); }
                else { float p[6] = { xa, top - 34, xb, top, xa, top }; k_poly(d, p, 3, DIM(0x6e463a)); }
            }
            if (roof >= 2) k_rect(d, BX0 + w * 0.7f, top - 30, BX0 + w * 0.7f + 10, top - 14, DIM(0x96503c));
        } else {
            k_rect(d, BX0 - 4, top - 8, BX0 + w + 4, top, DIM(0x969696));
            if (roof >= 2 && K->extra) {
                float cx = BX0 + w / 2.0f;
                if (!strcmp(K->extra, "clock")) {
                    k_rect(d, cx - 17, top - 38, cx + 17, top - 8, DIM(K->wall)); k_ellipse(d, cx - 11, top - 33, cx + 11, top - 11, DIM(0xfafaf0));
                    float a[4] = { cx, top - 22, cx, top - 30 }, b[4] = { cx, top - 22, cx + 6, top - 22 }; k_line(d, a, 2, 2, 0x1e1e1e); k_line(d, b, 2, 2, 0x1e1e1e);
                } else if (!strcmp(K->extra, "bell")) {
                    k_rect(d, cx - 12, top - 30, cx + 12, top - 8, DIM(K->wall)); k_ellipse(d, cx - 6, top - 26, cx + 6, top - 14, DIM(0xe6b428));
                } else if (!strcmp(K->extra, "tank")) {
                    k_rect(d, cx - 14, top - 32, cx + 14, top - 12, DIM(0x96785a));
                    float a[4] = { cx - 10, top - 12, cx - 12, top - 8 }, b[4] = { cx + 10, top - 12, cx + 12, top - 8 }; k_line(d, a, 2, 2, DIM(0x505050)); k_line(d, b, 2, 2, DIM(0x505050));
                } else if (!strcmp(K->extra, "antenna")) {
                    float a[4] = { cx, top - 8, cx, top - 50 }; k_line(d, a, 2, 3, DIM(0x5a5a60)); k_ellipse(d, cx - 3, top - 54, cx + 3, top - 48, 0xe62828);
                }
            }
        }
    }
    if (sign) {
        float sw = fminf(bays * UW - 10, 150), sx = BX0 + w / 2.0f - sw / 2, sy = GROUND - FH * (floors - 1) - 20;
        if (!strcmp(name, "house")) {
            k_rrect(d, BX0 + 8, GROUND - 22, BX0 + 34, GROUND - 10, 3, DIM(0x2850a0));
            k_text(d, BX0 + 21, GROUND - 16, K->label, k_font(8, true), 0xffffff, "mm");
        } else {
            k_rect(d, sx, sy, sx + sw, sy + 16, DIM(0x2850a0));
            k_text(d, sx + sw / 2, sy + 8, K->label, k_font(11, true), !night || done ? 0xffffff : DIM(0xffffff), "mm");
        }
    }
#undef DIM
}

/* the site's own state: the hole, the foundations, rubble, the old building or the new one (d a clear layer, perhaps
   a strip of it) */
static void layer(kimg *d, bool night)
{
#define DIM(c) dimc((c), night, 0.6f)
    int x0 = PIT[0], x1 = PIT[1], depth = PIT[2];
    if (st.pit > 0) k_rect(d, x0, GROUND, x1, GROUND + depth * st.pit, DIM(0x604832));
    if (st.found > 0) { float dep = depth * st.pit, lvl = dep * st.found; k_rect(d, x0, GROUND + dep - lvl, x1, GROUND + dep, DIM(0xb0b0ac)); }
    if (st.old_floors > 0 || st.old_roof) {
        int walls[8]; for (int i = 0; i < 8; i++) walls[i] = KINDS[st.old].bays;
        draw_building(d, st.old, st.old_floors, st.old_floors, walls, st.old_floors, st.old_roof ? 2 : 0, st.old_roof, true, night);
    }
    if (st.rubble > 0) {
        float h = 34 * st.rubble;
        krng r; k_seed(&r, 4);
        static const uint32_t COLS[3] = { 0xa0968c, 0x82786e, 0xb46e5a };
        for (int i = 0; i < (int)(60 * st.rubble) + 4; i++) {
            float x = (float)k_uniform(&r, x0 + 20, x1 - 20), y = GROUND - (float)k_uniform(&r, 0, h) * (1 - fabsf(x - (x0 + x1) / 2.0f) / ((x1 - x0) / 2.0f));
            float rr = (float)k_uniform(&r, 4, 10);
            float p[8] = { x - rr, y + rr * 0.5f, x - rr * 0.3f, y - rr * 0.6f, x + rr, y - rr * 0.2f, x + rr * 0.6f, y + rr * 0.7f };
            k_poly(d, p, 4, DIM(COLS[k_randrange(&r, 0, 3)]));
        }
    }
    if (st.beams || st.roof) draw_building(d, ki, st.beams, st.beams, st.walls, 8, st.roof, st.sign, st.done, night);
#undef DIM
}

static void compose(bool force)
{
    double k = round(k_daylight(k_wall()) * 20) / 20;
    bool night = k < 0.5;
    int key[16] = { cycle[0], cycle[1], cycle[2], st.old_floors, (int)lround(st.rubble * 100), (int)lround(st.pit * 100), (int)lround(st.found * 10), st.beams,
                    st.walls[0] | st.walls[1] << 4 | st.walls[2] << 8 | st.walls[3] << 12 | st.walls[4] << 16 | st.walls[5] << 20, st.roof, st.sign, st.done, night };
    bool same = layer_ok && !memcmp(key, layer_key, sizeof key);
    if (!force && k == light_k && same) return;
    memcpy(layer_key, key, sizeof key); layer_ok = true;
    if (k != light_k || force) {                          /* (the scene by day and by night, blended: a strip at a time) */
        kimg dd = k_new(W, ROWS), n = k_new(W, ROWS);
        for (int y = 0; y < H; y += ROWS) {
            int rows = H - y < ROWS ? H - y : ROWS;
            kimg b = k_sub(&base, 0, y, W, rows);
            if (!dd.px || !n.px) { k_fill(&b, k >= 0.5 ? 0x78b8ec : 0x080e22); continue; }
            dd.h = n.h = rows; dd.oy = n.oy = y;
            scene(&dd, false); scene(&n, true);
            k_blend(&b, &n, &dd, (float)k);
        }
        dd.h = n.h = ROWS; k_free(&dd); k_free(&n);
    }
    light_k = k;
    kimg L = k_new_layer(W, ROWS);                        /* (the site on it, a strip at a time) */
    for (int y = 0; y < H; y += ROWS) {
        int rows = H - y < ROWS ? H - y : ROWS;
        kimg b = k_sub(&screen, 0, y, W, rows), from = k_sub(&base, 0, y, W, rows);
        k_paste(&b, &from, 0, 0);
        if (!L.px) continue;
        L.h = rows; L.oy = y;
        memset(L.px, 0, (size_t)W * rows * 4); memset(L.a, 0, (size_t)W * rows);
        layer(&L, night);
        kimg q = L; q.oy = 0; k_paste_layer(&b, &q, 0, 0);
    }
    L.h = ROWS; k_free(&L);
    kimg hb = k_sub(&screen, HEAD[0], HEAD[1], head_bg.w, head_bg.h), cb = k_sub(&screen, CARD[0], CARD[1], card_bg.w, card_bg.h);
    k_paste(&head_bg, &hb, 0, 0); k_paste(&card_bg, &cb, 0, 0);   /* (what's behind the writing at the top) */
    kfx_light_k((float)(0.4 + 0.6 * k), 0x0e142a);
    kfx_dirty(0, 0, W, H);
    shown_ok = false;
}

/* ---- the top */
static void draw_top(void)
{
    ktm lt; k_local(k_wall(), &lt); double now = k_now();
    if (now - fact_at > 40) { fact_i++; fact_at = now; }
    char doing[160] = "";
    if (ji < njobs && running) describe(&jobs[ji], doing, sizeof doing);
    int pct = ji < njobs ? (int)(progress() * 100) : 100;
    int key[8] = { lt.hour, lt.min, ki, pct / 2, doing[0] ? 0 : fact_i, (int)(light_k * 20) };
    if (shown_ok && !memcmp(key, shown_key, sizeof key) && !strcmp(doing, shown_doing)) return;
    memcpy(shown_key, key, sizeof key); snprintf(shown_doing, sizeof shown_doing, "%s", doing); shown_ok = true;
    bool dark = light_k < 0.5;
    kimg d = k_sub(&screen, HEAD[0], HEAD[1], HEAD[2] - HEAD[0], HEAD[3] - HEAD[1]), src = head_bg;
    k_paste(&d, &src, 0, 0);
    uint32_t ink = dark ? 0xe6ecfa : 0x14243c, sub = dark ? 0xb4bedc : 0x283c50;
    char s[200]; snprintf(s, sizeof s, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
    k_text(&d, 6, -6, s, k_font(54, true), ink, "la");
    snprintf(s, sizeof s, "%s %s", pct < 100 ? "Building" : "Finished:", KINDS[ki].said);
    k_text(&d, 9, 60, s, k_font(13, true), sub, "la");
    k_rrect_blend(&d, 9, 82, 209, 90, 4, 0, 60);
    if (pct) k_rrect(&d, 9, 82, 9 + 2 * pct, 90, 4, YELLOW);
    snprintf(s, sizeof s, "%d%%", pct); k_text(&d, 216, 78, s, k_font(11, true), sub, "la");
    hold.kept = false; hold.shown = -1;
    kfx_dirty(HEAD[0], HEAD[1], d.w, d.h);
    d = k_sub(&screen, CARD[0], CARD[1], CARD[2] - CARD[0], CARD[3] - CARD[1]); src = card_bg;
    k_paste(&d, &src, 0, 0);
    const char *head = NULL, *body = NULL;
    if (doing[0]) { head = "ON SITE"; body = doing; }
    else if (strcmp(k_conf_get(&conf, "FACTS", "1"), "0")) { head = "BUILDING FACT"; body = FACTS[fact_i % NFACTS]; }
    if (head) {
        char lines[3][96]; const kfont *f = k_font(13, false);
        int n = k_wrap(body, f, d.w - 24, lines, 3);
        k_rrect_blend(&d, 0, 0, d.w - 1, 30 + 17 * n, 10, 0x1e1c14, 205);
        k_text(&d, 12, 7, head, k_font(13, true), YELLOW, "la");
        for (int i = 0; i < n; i++) k_text(&d, 12, 26 + i * 17, lines[i], f, 0xf6f4ec, "la");
    }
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
    sync(false);
    if (ji < njobs) {
        if (!running && progress() <= target() + 0.002) { job_t = 0; job_a1 = 0; run_job(&jobs[ji]); }
        if (running) {
            if (job_next()) job_t += dt;
            else { running = false; ji++; job_t = 0; job_a1 = 0; }
        }
    }
    int n = 0;
    for (int i = 0; i < ndust; i++) { dust[i].t += dt; dust[i].y -= dt * 8; if (dust[i].t < 3) dust[n++] = dust[i]; }
    ndust = n;
    mixer.drum += dt * 2.2f;
    for (int i = 0; i < 3; i++) {
        __typeof__(workers[0]) *w = &workers[i];
        w->phase += dt;
        if (w->jump > 0) { w->jump -= dt; continue; }
        if (fabsf(w->x - w->tx) < 2) {
            w->wait -= dt;
            if (w->wait <= 0) { w->tx = (float)k_uniform(&R, 250, 560); w->wait = (float)(running ? k_uniform(&R, 2, 8) : k_uniform(&R, 8, 30)); }
        } else w->x += (float)clampd(w->tx - w->x, -dt * 22, dt * 22);
    }
    compose(false); draw_top(); draw();
}

static void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c) { float p[8] = { x0, y0, x1, y1, x2, y2, x3, y3 }; kfx_poly(p, 4, c); }

static void draw_digger(void)
{
    float a1 = exc.pose[0], a2 = exc.pose[1], a3 = exc.pose[2], slew = exc.pose[3], reach = exc.pose[4];
    float s = cosf(slew), X = exc.x;
#define PX(u) (X + (u) * s)
#define PY(v) (GROUND + (v))
    kfx_group();
    float tr[12] = { X - 44, GROUND - 14, X + 44, GROUND - 14, X + 50, GROUND - 6, X + 44, GROUND, X - 44, GROUND, X - 50, GROUND - 6 };   /* tracks */
    kfx_poly(tr, 6, 0x323236);
    for (int i = 0; i < 5; i++) kfx_dot(X - 36 + i * 18, GROUND - 7, 4.2f, 0x6e6e72);
    if (fabsf(s) > 0.05f) {                                        /* (the body and cab, turned (squeezed) by the slew; reversed when it faces back) */
        static const float SH[4][4] = { { -40, -14, 40, -38 }, { -2, -38, 30, -72 }, { 8, -44, 26, -67 }, { -44, -16, -34, -36 } };
        static const uint32_t COL[4] = { 0xf4ba24, 0xf4ba24, 0xaad6ec, 0x46464a };
        for (int k = 0; k < 4; k++) {
            float u0 = SH[k][0], v0 = SH[k][1], u1 = SH[k][2], v1 = SH[k][3], p[8];
            float uu[4] = { u0, u1, u1, u0 }, vv[4] = { v0, v0, v1, v1 };
            if (k == 1) { uu[3] = 4; }                              /* (the cab leans in at the top) */
            if (k == 2) { uu[3] = 10; }
            for (int i = 0; i < 4; i++) { int m = s < 0 ? 3 - i : i; p[2 * i] = PX(uu[m]); p[2 * i + 1] = PY(vv[m]); }
            kfx_poly(p, 4, COL[k]);
        }
    } else {
        quad(X - 20, GROUND - 14, X + 20, GROUND - 14, X + 20, GROUND - 72, X - 20, GROUND - 72, 0xf4ba24);
        quad(X - 12, GROUND - 44, X + 12, GROUND - 44, X + 12, GROUND - 66, X - 12, GROUND - 66, 0xaad6ec);
    }
    float L1 = 70 * reach, L2 = 55 * reach, L3 = 20;                /* the arm: boom, stick, bucket */
    float u0 = 22, v0 = -38, u1 = u0 + L1 * cosf(a1), v1 = v0 - L1 * sinf(a1);
    float u2 = u1 + L2 * cosf(a1 + a2), v2 = v1 - L2 * sinf(a1 + a2);
    float u3 = u2 + L3 * cosf(a1 + a2 + a3), v3 = v2 - L3 * sinf(a1 + a2 + a3);
    kfx_line(PX(u0), PY(v0), PX(u1), PY(v1), 10, 0xeaac1e); kfx_line(PX(u1), PY(v1), PX(u2), PY(v2), 7, 0xeaac1e);
    kfx_dot(PX(u1), PY(v1), 4, 0x5a5a5a);
    float bk = a1 + a2 + a3 + 1.2f, u4 = u2 + 12 * cosf(bk), v4 = v2 - 12 * sinf(bk);
    if (s >= 0) { float p[6] = { PX(u2), PY(v2), PX(u3), PY(v3), PX(u4), PY(v4) }; kfx_poly(p, 3, 0x404044); }
    else { float p[6] = { PX(u4), PY(v4), PX(u3), PY(v3), PX(u2), PY(v2) }; kfx_poly(p, 3, 0x404044); }
    if (exc.load > 0) kfx_dot((PX(u2) + PX(u3) + PX(u4)) / 3, (PY(v2) + PY(v3) + PY(v4)) / 3 - 3, 7, 0x785c40);
#undef PX
#undef PY
}

static void draw(void)
{
    kfx_clear();
    float cx = crane.x, cy = crane.y;                              /* the crane's trolley, cable, hook and load */
    kfx_group();
    quad(cx - 10, JY - 2, cx + 10, JY - 2, cx + 10, JY + 6, cx - 10, JY + 6, 0x5a5a60);
    kfx_line(cx - 2, JY + 6, cx - 2, cy, 1.2f, 0x323236); kfx_line(cx + 2, JY + 6, cx + 2, cy, 1.2f, 0x323236);
    quad(cx - 6, cy, cx + 6, cy, cx + 5, cy + 8, cx - 5, cy + 8, 0xfac428);
    kfx_line(cx, cy + 8, cx, cy + 13, 2, 0x3c3c3c);
    if (crane.has) {
        const Load *L = &crane.load; float top = cy + 14, x0 = cx - L->w / 2, x1 = cx + L->w / 2;
        kfx_line(cx, cy + 13, x0 + 3, top, 1, 0x3c3c3c); kfx_line(cx, cy + 13, x1 - 3, top, 1, 0x3c3c3c);
        if (L->kind == K_ROOF) { float p[6] = { x0, top + L->h, x1, top + L->h, L->side == 0 ? x1 : x0, top }; kfx_poly(p, 3, L->rgb); }
        else {
            quad(x0, top, x1, top, x1, top + L->h, x0, top + L->h, L->rgb);
            if (L->kind == K_WALL) quad(cx - 9, top + 5, cx + 9, top + 5, cx + 9, top + L->h - 5, cx - 9, top + L->h - 5, L->win);
            if (L->kind == K_SIGN) kfx_line(x0 + 10, top + 8, x1 - 10, top + 8, 3, 0xf0f0f0);
        }
    }
    if (truck.x > -160) {                                          /* the trucks */
        kfx_group(); kfx_spr(0, truck.x, GROUND - 60, 0);
        if (truck.load > 0) { float h = 16 * truck.load; quad(truck.x + 10, GROUND - 46, truck.x + 80, GROUND - 46, truck.x + 66, GROUND - 46 - h, truck.x + 22, GROUND - 46 - h, 0x785c40); }
    }
    if (mixer.x > -220) {
        kfx_group(); kfx_spr(1, mixer.x, GROUND - 66, 0);
        float mx = mixer.x + 82, my = GROUND - 42;
        kfx_ell(mx, my, 38, 18, -0.18f, 0xec7828);
        for (int i = 0; i < 4; i++) {
            float a = mixer.drum + i * (float)M_PI / 2, u = cosf(a) * 30;
            if (sinf(a) > -0.2f) kfx_line(mx + u - 6, my - 14 * sinf(a) * 0.3f - 9, mx + u + 6, my + 9, 3, 0xc85a1e);
        }
        if (mixer.pour > 0) kfx_line(mixer.x + 136, GROUND - 22, PIT[0] + 26, GROUND + 4, 4, 0xaaaaa6);
    }
    if (exc.x > -130) draw_digger();                               /* the digger */
    for (int i = 0; i < ndust; i++) {                              /* dust */
        kfx_group(); kfx_alpha((int)(150 * (1 - dust[i].t / 3))); kfx_dot(dust[i].x, dust[i].y, dust[i].r * (1 + dust[i].t * 0.6f), 0xc8beb0); kfx_alpha(256);
    }
    for (int i = 0; i < 3; i++) {                                  /* the workers */
        __typeof__(workers[0]) *w = &workers[i];
        kfx_group();
        float y = GROUND - 2 - (w->jump > 0 ? fabsf(sinf(w->phase * 9)) * 10 : 0);
        float stp = fabsf(w->x - w->tx) >= 2 && w->jump <= 0 ? sinf(w->phase * 8) * 3 : 0, x = w->x;
        kfx_line(x - 2, y - 10, x - 2 + stp, y, 2.4f, 0x323c5a); kfx_line(x + 2, y - 10, x + 2 - stp, y, 2.4f, 0x323c5a);
        quad(x - 5, y - 22, x + 5, y - 22, x + 4, y - 10, x - 4, y - 10, 0xfa8c1e);
        float arm = w->jump > 0 ? -8 : 0;
        kfx_line(x - 5, y - 20, x - 8, y - 13 + arm * 1.5f, 2, 0xfa8c1e); kfx_line(x + 5, y - 20, x + 8, y - 13 + arm * 1.5f, 2, 0xfa8c1e);
        kfx_dot(x, y - 26, 3.6f, 0xecbe96); kfx_ell(x, y - 29, 4.8f, 2.6f, 0, w->hat);
    }
    kfx_frame();
}

/* ---- Settings: how often, facts */
static void pace_label(char *b, int n) { snprintf(b, (size_t)n, "A new building: %s", day_mode() ? "Every day (8:00 to 17:00)" : "About every hour"); }
static void pace_tap(void) { k_conf_set(&conf, "build.conf", "PACE", day_mode() ? "hour" : "day"); have_cycle = false; }
static void facts_label(char *b, int n) { snprintf(b, (size_t)n, "Building facts: %s", strcmp(k_conf_get(&conf, "FACTS", "1"), "0") ? "On" : "Off"); }
static void facts_tap(void) { k_conf_set(&conf, "build.conf", "FACTS", strcmp(k_conf_get(&conf, "FACTS", "1"), "0") ? "0" : "1"); }
static void show_page(void) { kfx_show(0, 0, 0, 0); kfx_forget(); kp_present(); }
static void settings(void)
{
    static const koption opts[] = { { "pace", pace_label, pace_tap }, { "facts", facts_label, facts_tap } };
    k_settings(&screen, show_page, opts, 2, YELLOW, YELLOW_TEXT);
    sync(true); compose(true);
    kfx_show(0, 0, 0, 0); kfx_forget(); shown_ok = false;
}

int build_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_conf_read(&conf, "build.conf");
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    start_wall = k_wall();
    if (kfx_open((e = getenv("BUILD_FB")) && *e ? e : "/dev/fb0") != 0) { printf("build: couldn't open the screen\n"); return 1; }
    kfx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    screen = kfx_screen();
    base = k_new(W, H); head_bg = k_new(HEAD[2] - HEAD[0], HEAD[3] - HEAD[1]); card_bg = k_new(CARD[2] - CARD[0], CARD[3] - CARD[1]);
    if (!base.px || !head_bg.px || !card_bg.px) { printf("build: no memory\n"); return 1; }
    dump_truck(); mixer_truck();
    static const uint32_t HATS[3] = { 0xfac828, 0xfa781e, 0xf0f0f0 };
    for (int i = 0; i < 3; i++) { workers[i].x = (float)k_uniform(&R, 300, 520); workers[i].tx = 400; workers[i].phase = (float)k_uniform(&R, 0, 6); workers[i].hat = HATS[i]; }
    hold.shown = -1;
    fact_i = k_randrange(&R, 0, NFACTS); fact_at = k_now();
    sync(true);
    compose(true);
    kfx_show(0, 0, 0, 0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
