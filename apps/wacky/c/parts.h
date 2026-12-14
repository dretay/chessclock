/*
 * Wacky machine's parts in C (parts.py and jobs.py): the ball's movement (Motion), a part (Item: its fixed bits,
 * drawn once; its plan; its moving bits, each frame), the parts themselves, the start (the hand), the tube between
 * the rows, and the end (the switch and the job).
 *
 * Coordinates: a part works in its own u (0 where balls come in, SW where they leave) and the screen's y; X(u) turns
 * u into the screen's x (the bottom row runs right to left). A time of NONE (parts.py's None): as it stands before
 * the run.
 */
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "kit.h"

#define NONE (-INFINITY)
#define BR 8                                     /* a ball's radius */
#define SW 240                                   /* a part's width */
#define S1 200                                   /* the shelves (the balls' centres): top row, bottom row */
#define S2 400
#define RGB(r, g, b) ((uint32_t)((r) << 16 | (g) << 8 | (b)))
#define WALL RGB(228, 232, 226)
#define NIGHT RGB(22, 28, 50)

typedef struct Item Item;
/* a piece of a ball's way: rolling, flying, or a part's own path */
typedef void (*PathFn)(const Item *it, const double *p, double tau, double *u, double *y);
typedef struct { double t0, dur; int kind; double p[8]; PathFn f; const Item *it; } Seg;
typedef struct { double t0, t; Seg segs[12]; int n; double u, y, vu, vy; } Motion;

struct Item {
    int type;                                    /* (PARTS' kinds, then the start, the tube, the end) */
    double x0, S; int d;
    uint32_t colour, c_in;
    double t_in, t_out, now;
    const char *title, *say, *build_say, *build_title;
    char build_title_buf[64], build_say_buf[128];
    kimg layer; int layer_box[4];
    Motion inb, out, m, w;
    /* (what each kind works out in its plan, or picks when it's made) */
    double t0, t_land, t_go, t_hit, t_rel, t_fire, t_thunk, t_lit, t_burn, t_press, t_pop, t_gate, t_fill, t_up, t_snap,
           t_push, t_clonk, t_spring, t_sail, t_post, t_bounce, t_on, t_done;
    double rest_u, rest[2], hang[2], bc[2], D, ws, falls[7], hits[6];
    uint32_t body, cols[7];
    double shreds[6][2];
    int job;                                     /* (the end: which job) */
    struct { double vx, vy; uint32_t col; } confetti[26];
    double spots[34][2];
    const char *goal;
};

enum { DOMINOES, SEESAW, BUCKET, HAMMER, CAR, FUNNEL, DARTS, CANDLE, RCCAR, BALLOON, ROCKET, DUCK, MOUSETRAP, CATAPULT,
       XYLOPHONE, SAILBOAT, NPARTS, STARTER = NPARTS, CHUTE, ENDING };
extern const char *const PART_NAMES[NPARTS];      /* (parts.py's PARTS keys, in order) */
#define NJOBS 11
extern const char *const JOB_NAMES[NJOBS];        /* (jobs.py's JOBS keys) */

void item_make(Item *it, int type, double x0, int d, double S, krng *r, int job);
void item_box(const Item *it, int *box);
void item_static(Item *it);                       /* its fixed bits, as a layer (it->layer, it->layer_box) */
void item_sprites(const Item *it);
double item_plan(Item *it, double t, uint32_t *colour);   /* a ball arrives at t: when the next leaves (and its colour) */
void item_draw(Item *it, double t);
uint32_t mixc(uint32_t c, uint32_t d, double k);
double ease(double k);
