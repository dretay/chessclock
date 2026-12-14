/* Cube school: the puzzles as the app sees them (cubes.py's CubeKind, PyraminxKind...): each one's model, its turns for
   the drawing, its notation in words, its way home; the pieces for drawing (puzzle.cube_geometry, pyraminx.geometry...);
   the scrambles; and a lesson: a scramble and a method's stages, as a timeline. */
#pragma once
#include "big.h"
#include "kit.h"
#include "methods.h"
#include "small.h"

typedef enum { P_CUBE, P_PYR, P_SKB, P_MGX, P_FTO, P_SQ1 } PuzType;
typedef struct {
    PuzType type; int n;                                   /* (n: a cube's size) */
    union { Cube cube; Twisty tw; Mgx mgx; Fto fto; Sq1 sq1; } m;
} Puz;
/* a play-order code ("3", "4Y": a 4x4 by Yau, "P"...) -> the puzzle it is */
bool puz_of_code(const char *code, PuzType *type, int *n);
void puz_new(Puz *p, PuzType type, int n);
bool puz_apply(Puz *p, const char *moves);                 /* (false: a turn it can't make) */
void puz_turn_spec(const Puz *p, const char *move, float axis[3], float *lo, float *hi, float *angle);
int puz_parts(const Puz *p, const char *move, char parts[2][MOVE_LEN]);   /* shown as turns one after another (the Square-1's (a,b)) */
void puz_invert(const Puz *p, const char *m, char *out);
bool puz_is_rotation(const Puz *p, const char *m);
void puz_describe(const Puz *p, const char *m, char *out, int size);
void puz_home(const Puz *p, Seq *out);                     /* whole-puzzle turns back to how it's held */
/* the pieces into the drawing (cfx_clear first), and the view; the piece a part's focus picks out (-1 none) */
void puz_load(const Puz *p);
int puz_piece_for(const Puz *p, const char *focus);
typedef struct { const char *name, *intro; float scale, persp, yaw, pitch; int dy; bool own_view, layers; } PuzLook;
void puz_look(PuzType type, int n, PuzLook *out);
/* (the Megaminx's and FTO's pieces, from tables_geom.c: a piece's centre and faces; a face's corners, kind, colour) */
typedef struct { float c[3]; int first, n; } GeomPiece;
typedef struct { int first, nv, kind, col; } GeomFace;

/* the scramble a code's method makes (random turns), and the method's lesson for the puzzle so mixed */
void puz_scramble(const char *code, krng *r, Seq *out);
bool puz_solve(const char *code, const Puz *mixed, Stages *out);

/* a lesson: the scramble's stage, then the method's; items: the timeline the player steps through */
enum { IT_STAGE, IT_PART, IT_MOVE, IT_END };
typedef struct { uint8_t kind; int16_t si, pi, mi; } Item;
typedef struct {
    char code[4]; PuzType type; int n;
    const char *name; char method[24];
    Stages st;                                             /* st.st[0]: the scramble; the rest the method's (the dots) */
    Item *items; int nitems, total;
    bool ok;
} Lesson;
void lesson_scramble(Lesson *L, const char *code, krng *r, Seq *scr);    /* (the random part: the caller's thread) */
bool lesson_make(Lesson *L, const Seq *scr);                             /* (the solving: any thread, one at a time) */
void lesson_free(Lesson *L);
