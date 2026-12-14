/* Origami's models (c/models.c: models.py and catalog.py): each a sheet of paper and its steps, with what to say at
   each. Coordinates are on the table, in paper units (a square sheet is 2 across); y is up. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { FOLD, TURN, ROTATE, FACE };
enum { ALL, FRONT, BACK };                       /* a fold's layers: every one on its side, the front half, the back half */
enum { DOT, TRI, LINE };

typedef struct { int kind; double a[5]; uint32_t rgb; } Mark;   /* dot, tri: x y r; line: x0 y0 x1 y1 w */

typedef struct {
    int kind;
    const char *title, *text;
    /* a fold: its line (two points) and a point on the side that moves, or bring (the point that moves, and where) */
    bool bring; double line[4], moves[2];
    bool mountain, unfold; int layers;
    double angle;                                /* rotate: degrees */
    const Mark *marks; int nmarks;               /* face: what's drawn on it */
} Step;

#define MAXSTEPS 16
typedef struct {
    const char *id, *name, *group, *intro;
    uint32_t colour, back;
    const double *sheet; int nsheet;             /* its corners (anticlockwise) */
    double angle; bool front_up;
    Step steps[MAXSTEPS]; int nsteps;
} Model;

extern Model *MODELS;                            /* (on the heap) */
extern int NMODELS;
void models_init(void);
