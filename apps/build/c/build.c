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
 * Both versions use fx/buildfx.c. The C version uses krng for the workers and dust.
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
#include "../fx/site.h"

#define W KIT_W
#define H KIT_H
#define FPS 20
#define DT (1.0f / FPS)
#define GROUND 410
#define BX0 256                                  /* the building: its left, a bay's width, a floor's height */
#define UW 50
#define FH 36
static const int PILE[2] = { 588, 668 };         /* the stack of parts the crane takes from */
#define JY 112                                   /* the crane's jib */
#define EXC_HOME 200
#define TRUCK_PARK 18
#define MIXER_PARK 112
static const int HEAD[4] = { 10, 6, 312, 104 };
static const int CARD[4] = { 322, 10, 661, 94 };
static const int HOLD_BAR[4] = { 18, 100, 178, 103 };
#define YELLOW 0xfac428u
#define YELLOW_TEXT 0x1e1604u
#define SHOW_SECS 240                            /* (a finished building stands this long before the next, quick mode) */
#define DAY_START 8.0
#define DAY_END 17.0

/* the buildings: name, floors, bays, roof pitched?, sign, the way it's said */
typedef struct { const char *name; int floors, bays; bool pitched; const char *label, *said; } Kind;
static const Kind KINDS[5] = {
    { "house", 2, 4, true, "HOME", "a house" },
    { "school", 2, 6, false, "SCHOOL", "a school" },
    { "fire station", 2, 5, false, "FIRE STATION", "a fire station" },
    { "flats", 4, 5, false, "APARTMENTS", "a block of flats" },
    { "tower", 6, 4, false, "OFFICES", "an office tower" },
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
static const float PARKED[5] = { .46f, -1.79f, -.85f, 0, 1 };
static const float POSES[8][5] = {
    { 0.9f, -2.0f, -1.2f, 0.0f, 1.0f }, { -0.12f, -1.05f, -0.5f, 0.0f, 1.0f }, { -0.02f, -1.35f, -2.1f, 0.0f, 1.0f },
    { 0.37f, -1.55f, -0.6f, 0.0f, 1.0f }, { 0.32f, -1.75f, -1.45f, 0.0f, 1.0f }, { 0.98f, -1.38f, -2.3f, 0.0f, 1.0f },
    { 0.98f, -1.38f, -2.3f, (float)M_PI, 1.0f }, { 0.85f, -1.26f, -0.94f, (float)M_PI, 1.1f } };

static float lerp(float a, float b, float k) { return a + (b - a) * k; }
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
static kimg screen, base, head_bg, card_bg;
static double start_wall;
static struct { float x, pose[5], load, wheel; } exc = { -140.0f, { 0.9f, -2.0f, -1.2f, 0.0f, 1.0f }, 0, 0 };
static struct { float x, load, wheel; } truck = { -170.0f, 0, 0 };
static struct { float x, drum, pour, wheel; } mixer = { -230.0f, 0, 0, 0 };
typedef struct { int kind; float x, w, h, bottom; int side; } Load;
enum { K_BEAM, K_WALL, K_ROOF, K_BOX, K_SIGN };
static struct { float x, y; bool has; Load load; } crane = { 500.0f, JY + 40.0f, false };
static struct { float x, tx, phase; float jump, wait; } workers[3];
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
            op_pose(t == J_DIG ? PIT_IN : RUBBLE_IN, 1.6f);
            op_pose(t == J_DIG ? PIT_CURL : RUBBLE_CURL, 0.9f);
            if (t == J_DIG) {
                float lift = (8 - job->a * 3 - k) * .054f;
                ops[nops - 2].pose[0] += lift;
                ops[nops - 1].pose[0] += lift;
            }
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
        float travel = fminf(JY + 40.0f, top_y() - job_load.h - 39); travel = fmaxf(JY + 22.0f, travel);
        float pick_x = (PILE[0] + PILE[1]) / 2.0f;
        op_crane(pick_x, travel, false); op_crane(pick_x, GROUND - 34 - job_load.h - 25, false);
        op(OP_WAIT, 0, 1.2f, 0); op(OP_HOOK, 0, 0, 0);
        op_crane(pick_x, travel, false); op_crane(lx, travel, false); op_crane(lx, bottom - job_load.h - 25, true);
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
        }
        if (o->ptype == P_FIXED) memcpy(to, o->pose, sizeof to);
        else bfx_reach(to, BX0 + 30 - exc.x - 21, (job->a + 1) * FH - 46, o->ptype == P_BITE);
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
        float ty = GROUND - (job->a + 1) * FH + 8, tx = BX0 + 10;
        for (int i = 0; i < 3 && ndust < MAXDUST; i++) {
            dust[ndust].x = tx + (float)k_uniform(&R, 0, 66); dust[ndust].y = ty + (float)k_uniform(&R, -6, 20);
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
    case OP_HOOK:
        crane.has = true; crane.load = job_load;
        if (job_load.kind == K_WALL) bfx_panel(ki, job->j, job->f, KINDS[ki].bays);
        return false;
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
    if (st.found >= 1) { exc.x = 82; memcpy(exc.pose, PARKED, sizeof PARKED); }
    truck.x = -170; truck.load = 0;
    mixer.x = -230; mixer.pour = 0;
    crane.has = false; crane.y = JY + 40.0f;
    ndust = 0;
}

static void start_cycle(int k)
{
    ki = k;
    njobs = plan(ki, jobs); ji = 0; job_t = 0; running = false;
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
        while (ji < njobs && progress() < tgt - 0.01) { apply(&jobs[ji]); ji++; job_t = 0; running = false; skipped = true; }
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
    if (what == L_BEAM) l = (Load){ K_BEAM, BX0 + bays * UW / 2.0f, bays * UW, 6, GROUND - (f + 1) * FH + 6, 0 };
    else if (what == L_WALL) l = (Load){ K_WALL, BX0 + (j + 0.5f) * UW, UW, FH, GROUND - f * FH, 0 };
    else if (what == L_ROOF) {
        if (k->pitched) l = (Load){ K_ROOF, BX0 + (j + 0.5f) * bays * UW / 2.0f, bays * UW / 2.0f + 8, 34, GROUND - floors * FH, j };
        else if (j == 0) l = (Load){ K_BEAM, BX0 + bays * UW / 2.0f, bays * UW + 8, 8, GROUND - floors * FH, 0 };
        else l = (Load){ K_BOX, BX0 + bays * UW / 2.0f, 34, 30, GROUND - floors * FH - 8, 0 };
    } else l = (Load){ K_SIGN, BX0 + bays * UW / 2.0f, ki ? 122 : 66, 18, GROUND - FH * floors + (ki ? 5 : -4), 0 };
    return l;
}

/* ---- pictures */
static void compose(bool force)
{
    double k = round(k_daylight(k_wall()) * 20) / 20;
    bool night = k < 0.5;
    int key[16] = { cycle[0], cycle[1], cycle[2], st.old_floors, (int)lround(st.rubble * 100), (int)lround(st.pit * 100), (int)lround(st.found * 10), st.beams,
                    st.walls[0] | st.walls[1] << 4 | st.walls[2] << 8 | st.walls[3] << 12 | st.walls[4] << 16 | st.walls[5] << 20, st.roof, st.sign, st.done, night };
    bool same = layer_ok && !memcmp(key, layer_key, sizeof key);
    if (!force && k == light_k && same) return;
    memcpy(layer_key, key, sizeof key); layer_ok = true;
    if (k != light_k) bfx_scene(base.px, (float)k);
    light_k = k;
    k_paste(&screen, &base, 0, 0);
    bool old = st.old_floors > 0 || st.old_roof;
    int kind = old ? st.old : ki, floors = old ? st.old_floors : st.beams;
    bool sign = old ? st.old_roof : st.sign;
    bfx_site(screen.px, (float)k, kind, KINDS[kind].bays, floors, old ? NULL : st.walls,
             old ? 2 * st.old_roof : st.roof, sign, st.rubble, st.pit, st.found);
    if (sign) k_text(&screen, BX0 + KINDS[kind].bays * UW / 2, GROUND - FH * floors - (kind ? 4 : 13),
                     KINDS[kind].label, k_font(11, true), 0xfff5d9, "mm");
    kimg hb = k_sub(&screen, HEAD[0], HEAD[1], head_bg.w, head_bg.h), cb = k_sub(&screen, CARD[0], CARD[1], card_bg.w, card_bg.h);
    k_paste(&head_bg, &hb, 0, 0); k_paste(&card_bg, &cb, 0, 0);   /* (what's behind the writing at the top) */
    kfx_light_k((float)(0.62 + 0.38 * k), 0x0e142a);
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
    kimg d = k_sub(&screen, HEAD[0], HEAD[1], HEAD[2] - HEAD[0], HEAD[3] - HEAD[1]), src = head_bg;
    k_paste(&d, &src, 0, 0);
    uint32_t ink = 0xfffdf6, sub = 0xe9f5ff;
    k_rrect_blend(&d, 0, 4, 289, 91, 10, 0x0d2034, 233);
    char s[200]; snprintf(s, sizeof s, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
    k_text(&d, 9, 0, s, k_font(46, true), ink, "la");
    snprintf(s, sizeof s, "%s %s", pct < 100 ? "Building" : "Finished:", KINDS[ki].said);
    k_text(&d, 12, 54, s, k_font(13, true), sub, "la");
    k_rrect_blend(&d, 12, 76, 212, 82, 4, 0, 60);
    if (pct) k_rrect(&d, 12, 76, 12 + 2 * pct, 82, 4, YELLOW);
    snprintf(s, sizeof s, "%d%%", pct); k_text(&d, 222, 71, s, k_font(11, true), sub, "la");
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
        k_rrect_blend(&d, 0, 0, d.w - 1, 30 + 17 * n, 10, 0x0d2034, 233);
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
        if (!running && progress() <= target() + 0.002) { job_t = 0; run_job(&jobs[ji]); }
        if (running) {
            if (job_next()) job_t += dt;
            else { running = false; ji++; job_t = 0; }
        }
    }
    int n = 0;
    for (int i = 0; i < ndust; i++) { dust[i].t += dt; dust[i].y -= dt * 8; if (dust[i].t < 3) dust[n++] = dust[i]; }
    ndust = n;
    mixer.drum += dt * 2.2f;
    if (st.found >= 1 && mixer.x <= -220 && exc.x < 82) {
        float dx = fminf(dt * 45, 82 - exc.x);
        exc.x += dx; exc.wheel += dx;
        memcpy(exc.pose, PARKED, sizeof PARKED);
    }
    for (int i = 0; i < 3; i++) {
        __typeof__(workers[0]) *w = &workers[i];
        w->phase += dt;
        if (w->jump > 0) { w->jump -= dt; continue; }
        if (fabsf(w->x - w->tx) < 2) {
            w->wait -= dt;
            if (w->wait <= 0) { w->tx = (float)k_uniform(&R, 254 + i * 94, 337 + i * 94); w->wait = (float)(running ? k_uniform(&R, 2, 8) : k_uniform(&R, 8, 30)); }
        } else w->x += (float)clampd(w->tx - w->x, -dt * 22, dt * 22);
    }
    compose(false); draw_top(); draw();
}

static void draw(void)
{
    kfx_clear();
    bfx_wind((float)fmod(k_now(), 300));
    const Load *l = &crane.load;
    bfx_crane(crane.x, crane.y, crane.has ? l->kind : -1, l->w, l->h, l->side, ki);
    bfx_trucks(truck.x, truck.load, truck.wheel, mixer.x, mixer.drum, mixer.pour, mixer.wheel);
    bfx_digger(exc.x, exc.pose, exc.load, exc.wheel);
    for (int i = 0; i < ndust; i++) bfx_dust(dust[i].x, dust[i].y, dust[i].t, dust[i].r);
    for (int i = 0; i < 3; i++)
        bfx_worker(i, workers[i].x, workers[i].tx, workers[i].phase, workers[i].jump, 427 + 22 * st.pit * (1 - st.found * st.found));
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
    if (bfx_init(NULL, 0)) { printf("build: couldn't load vehicles\n"); return 1; }
    for (int kind = 0; kind < NKINDS; kind++) {
        kimg sign = k_new_layer(kind ? 122 : 66, 18);
        if (!sign.px || !sign.a) return 1;
        k_text(&sign, sign.w / 2, 9, KINDS[kind].label, k_font(11, true), 0xfff5d9, "mm");
        kfx_sprite_take(31 + kind, &sign);
    }
    for (int i = 0; i < 3; i++) { workers[i].x = (float)k_uniform(&R, 254 + i * 94, 337 + i * 94); workers[i].tx = 302 + i * 94; workers[i].phase = (float)k_uniform(&R, 0, 6); }
    hold.shown = -1;
    fact_i = k_randrange(&R, 0, NFACTS); fact_at = k_now();
    sync(true);
    compose(true);
    kfx_show(0, 0, 0, 0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
