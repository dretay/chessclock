/* Cube school: the 4x4's and 5x5's methods (solve4.py, solve5.py): reduction, with 3-cycles from tables (c/tables45.c). */
#pragma once
#include <stdint.h>
#include "cube.h"

typedef struct { int16_t a0, b, first, n; } TabKey;              /* (a0, b): its entries[first .. first + n) */
typedef struct { int16_t c; const char *alg; } TabEntry;
typedef struct {
    int nslots;
    const uint8_t (*canon)[2];                                    /* slot -> (rotation, canonical slot) */
    const uint8_t *g;                                             /* [24][nslots]: where each slot goes, held each way */
    const char *const *const *mm;                                 /* [24]: how each move is renamed (pairs, NULL ended) */
    const TabKey *centre_keys; int ncentre; const TabEntry *centre;
    const TabKey *wing_keys; int nwing; const TabEntry *wing;
} BigTables;
extern const BigTables T4, T5;

/* a cube's sticker places (slots: a fresh cube's stickers, in order), and turns as permutations of them */
#define MAXS 150
typedef struct Big Big;
Big *big_init(int n);                                             /* (made once a size) */
int big_nslots(const Big *b);
int big_slot(const Big *b, const int8_t p[3], const int8_t nv[3]);
const int8_t *big_pos(const Big *b, int i);
const int8_t *big_normal(const Big *b, int i);
const uint8_t *big_perm(Big *b, const char *seq);                 /* new[j] = old[P[j]]: a turn, or turns separated by spaces */
void big_turned(Big *b, const char *cols, const Seq *s, char *out);
void big_colours(const Big *b, const Cube *c, char *out);         /* the colour at each slot */

bool solve4(const Cube *mixed, Stages *out);
bool solve5(const Cube *mixed, Stages *out);
