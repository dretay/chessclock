/* Cube school: the small puzzles with their own shapes, the Pyraminx (pyraminx.py) and the Skewb (skewb.py): models and methods. */
#pragma once
#include <stdint.h>
#include "cube.h"

typedef struct { const char *group, *key, *alg, *caption; } StrRow;     /* a table's case: (group, key) -> alg, caption */
typedef struct { int n; const StrRow *rows; } StrTab;
const StrRow *strtab_get(const StrTab *t, const char *group, const char *key);
extern const StrTab PYR_FACE, PYR_LAST, SKB_LAYER, SKB_CORNERS, SKB_CENTRES;

/* a puzzle as its stickers: position, outward normal, colour (each puzzle in its Python model's order) */
#define TW_MAX 40
typedef struct { int8_t p[3], nv[3]; char f; } TwSticker;
typedef struct { int ns; TwSticker s[TW_MAX]; } Twisty;
char tw_at(const Twisty *t, const int8_t p[3], const int8_t nv[3]);
bool tw_solved(const Twisty *t);

void pyr_init(Twisty *t);
bool pyr_apply(Twisty *t, const char *text);          /* (false: a turn it can't read) */
void pyr_simplify(Seq *s);
void pyr_colours(const Twisty *t, char *out);          /* by slot (pyraminx.SLOTS) */
bool solve_pyraminx(const Twisty *mixed, Stages *out);

void skb_init(Twisty *t);
bool skb_apply(Twisty *t, const char *text);
void skb_simplify(Seq *s);
bool solve_skewb(const Twisty *mixed, Stages *out);

/* the puzzles whose stickers don't sit on a grid (worked out in Python, tools/make_megaminx.py, make_fto.py): a turn is a
   permutation of sticker slots, new[i] = old[perm[i]]; and the Square-1 */
typedef struct { int n, nslots; const char *const *names; const uint8_t *data; } PuzPerms;
const uint8_t *puz_perm(const PuzPerms *p, const char *name);       /* NULL: no such turn */
typedef struct { char frame; const char *key; int nt; uint8_t target[4]; const StrTab *table; const char *goal; } PuzStep;

#define MGX_NSLOT 132
typedef struct { uint8_t c[MGX_NSLOT]; } Mgx;                         /* each slot's colour (a face index) */
extern const char *const MGX_FACE_NAMES[12], *const MGX_WORDS[12];
extern const uint8_t MGX_SOLVED[MGX_NSLOT], MGX_SLOT_PIECE[MGX_NSLOT], MGX_LL_EDGES[10], MGX_LL_CORNERS[5][3];
extern const int MGX_TOP;
extern const PuzPerms MGX_PERMS;
extern const PuzStep MGX_STEPS[40];
extern const StrTab MGX_EO, MGX_EP, MGX_CP, MGX_CO;
void mgx_init(Mgx *p);
bool mgx_apply(Mgx *p, const char *text);
void mgx_simplify(Seq *s);
bool solve_megaminx(const Mgx *mixed, Stages *out);

#define FTO_NSLOT 72
typedef struct { uint8_t ids[FTO_NSLOT]; } Fto;                       /* the sticker at each slot (its home slot) */
extern const char *const FTO_FACE_NAMES[8], *const FTO_WORDS[8];
extern const uint8_t FTO_SOLVED[FTO_NSLOT], FTO_SLOT_PIECE[FTO_NSLOT];
extern const PuzPerms FTO_PERMS;
extern const PuzStep FTO_STEPS[42];
void fto_init(Fto *p);
bool fto_apply(Fto *p, const char *text);
void fto_simplify(Seq *s);
bool solve_fto(const Fto *mixed, Stages *out);

typedef struct { uint8_t s[24]; int mid; } Sq1;                       /* the piece in each 30-degree slot; the middle flipped */
extern const StrTab SQ1_SHAPE, SQ1_CO, SQ1_EO, SQ1_CP, SQ1_EP;
void sq1_init(Sq1 *p);
bool sq1_apply(Sq1 *p, const char *text);                            /* (false: a turn it can't read, or / across a piece) */
void sq1_simplify(Seq *s);
bool solve_square1(const Sq1 *mixed, Stages *out);
