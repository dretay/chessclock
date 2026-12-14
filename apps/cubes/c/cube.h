/*
 * Cube school's puzzles and lessons, in C (puzzle.py and solve3.py's Stage and Solver, ported): an n-cube as a list of
 * stickers, moves in standard notation, and a lesson (stages of parts: a caption, its turns, the piece in focus).
 *
 * The solvers work exactly as the Python ones do (the same choices in the same order: a piece list in the stickers'
 * order, the tables in the order the Python has them), so a scramble gets the same lesson in both.
 */
#pragma once
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>

/* ---------------------------------------------------------------- moves and sequences */
#define MOVE_LEN 8
#define SEQ_MAX 160
typedef struct { int n; char m[SEQ_MAX][MOVE_LEN]; } Seq;
void seq_clear(Seq *s);
void seq_push(Seq *s, const char *m);
void seq_split(Seq *s, const char *text);           /* (appended: the words of text) */
void seq_cat(Seq *s, const Seq *t);
void seq_join(const Seq *s, char *out, int size);
void seq_simplify(Seq *s);                          /* puzzle.simplify */
void move_invert(const char *m, char *out);          /* puzzle.invert */
void move_base(const char *m, char *out);            /* m.rstrip("'2") */

/* ---------------------------------------------------------------- the n-cube (puzzle.Cube) */
#define CUBE_STICKERS (6 * 25)
typedef struct { int8_t p[3], nv[3]; char f; } Sticker;
typedef struct { int n, k2, ns; Sticker s[CUBE_STICKERS]; char ref[4]; } Cube;   /* ref: an even cube's reference corner ("" none) */
typedef struct { int axis, q; uint8_t layers; } Move;                            /* layers: bit (c + k2) / 2 */
typedef struct { int8_t p[3]; int n; int8_t nv[3][3]; char f[3]; } Piece;

extern const char *FACES;                           /* "UDFBRL" (FACE_NORMAL's order) */
extern const int8_t FACE_NORMAL[6][3];
int face_index(char f);
char normal_face(const int8_t nv[3]);
char opposite_face(char f);
void rot90(int8_t v[3], int axis, int q);

void cube_init(Cube *c, int n);
bool cube_move(const Cube *c, const char *name, Move *m);
void cube_apply_move(Cube *c, const Move *m);
void cube_apply(Cube *c, const char *text);         /* moves separated by spaces */
void cube_apply_seq(Cube *c, const Seq *s);
char cube_colour_at(const Cube *c, const int8_t p[3], const int8_t nv[3]);   /* 0: none */
char cube_colour_at3(const Cube *c, int px, int py, int pz, int nx, int ny, int nz);
int cube_pieces(const Cube *c, Piece *out);         /* in the stickers' order (as the Python dict) */
const Piece *pieces_at(const Piece *ps, int n, int x, int y, int z);
char cube_centre(const Cube *c, char face);
bool cube_solved(const Cube *c);
void piece_sorted(const Piece *p, char *out);       /* its colours, sorted, as a string */
void turn_spec(const Cube *c, const Move *m, float axis[3], float *lo, float *hi, float *angle);

/* ---------------------------------------------------------------- a lesson */
#define FOCUS_LEN 16
typedef struct { char *caption; Seq *moves; char focus[FOCUS_LEN]; } Part;   /* focus: the piece's colours ("" none) */
typedef struct { char key[16]; char *title, *body; Part *parts; int np, cap; } Stage;
typedef struct { Stage *st; int n, cap; } Stages;
Stage *stages_add(Stages *ss, const char *key, const char *title, const char *body);
void stage_add(Stage *st, const char *caption, const Seq *moves, const char *focus);   /* (only if there are moves) */
int stage_moves(const Stage *st);
void stages_free(Stages *ss);
char *str_dup(const char *s);
char *str_fmt(const char *fmt, ...);

/* ---------------------------------------------------------------- the beginner method's solver (solve3.Solver), and its kin */
typedef struct { const char *key, *title, *body; } StageText;
typedef struct Solver Solver;
struct Solver {
    Cube c; int k;
    Stages *out;
    char focus[FOCUS_LEN];
    const StageText *texts;                          /* (a puzzle's own wording for its stages, NULL-key ended) */
    bool adjust_top, live;
    bool (*cross_ok)(Solver *);
    bool (*top_edges_ok)(Solver *);
    void (*oll_parity)(Solver *, Stage *);
    bool (*top_parity_ok)(Solver *);
    void (*pll_parity)(Solver *, Stage *);
    void (*on_moves)(Solver *, const Seq *);         /* (the 4x4 and 5x5: their own model, turned too) */
    void *ext;
    jmp_buf fail;
};
void solver_init(Solver *s, const Cube *c, Stages *out);
Stage *solver_stage(Solver *s, const char *key);
void solver_do(Solver *s, Stage *st, const char *caption, const char *moves, const char *focus);
void solver_do_seq(Solver *s, Stage *st, const char *caption, const Seq *moves, const char *focus);
void solver_fail(Solver *s, const char *why);
bool solver_find(Solver *s, char a, char b, char c, int8_t pos[3], int8_t nvs[3][3], char cols[3]);   /* (c 0: an edge) */
char solver_face_of(Solver *s, char colour);
void solver_front_slot_to(Solver *s, Stage *st, int x, int z, const char *caption);
void solver_turn_to_front(Solver *s, Stage *st, char colour, const char *caption);
bool solver_corners_even(Solver *s, const Cube *c);
void solver_cross(Solver *s);
void solver_corners(Solver *s, Stage *st);
void solver_middle(Solver *s);
void solver_ycross(Solver *s);
void solver_yedges(Solver *s);
void solver_ycorners(Solver *s, bool flip);
void solver_twist(Solver *s);
extern const char *COLOUR_NAMES[6];                 /* solve3.NAMES, by face index */
const char *colour_name(char f);

/* the methods: solve(mixed) -> its stages; false: it couldn't (it never should) */
bool solve3(const Cube *mixed, Stages *out);
bool solve2(const Cube *mixed, Stages *out);
