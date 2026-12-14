/* Cube school: the speedcubers' methods (cfop.py, roux.py, ortega.py, yau.py), on the 3x3, 2x2 and 4x4. */
#pragma once
#include <stdint.h>
#include "big.h"
#include "small.h"

extern const uint8_t CFOP_EDGE_SLOTS[24], CFOP_LL[21];
extern const StrTab CFOP_OLL, CFOP_PLL;                    /* a case -> its algorithms, "name\talg" lines */

/* a Roux distance table's definition (tools/make_roux.py's tracked_table): the stickers followed, the turns, where each can be */
typedef struct { const char *name; int nh; uint8_t home[5]; int nm; const char *const *moves; const uint8_t *places[5]; uint8_t nplaces[5]; } RouxTab;
extern const RouxTab ROUX_TABS[4];                         /* fb_a fb_b sb_a sb */
extern const uint8_t ROUX_U_CORNERS[12], ROUX_LSE_EDGES[6], ROUX_LSE_CENTRES[4], ROUX_LSE_CORNERS[4];
extern const StrTab ROUX_CMLL;

typedef struct { uint8_t k[4]; const char *m; } OrtRow;    /* the white stickers' slots, sorted -> the next turn */
extern const OrtRow ORT_FACE[];
extern const int ORT_NFACE;
extern const uint8_t ORT_TOPL[12];
extern const StrTab ORT_OLL, ORT_PBL;

bool solve_cfop(const Cube *mixed, Stages *out);
bool solve_roux(const Cube *mixed, Stages *out);
bool solve_ortega(const Cube *mixed, Stages *out);
bool solve_yau(const Cube *mixed, Stages *out);
void methods_free(void);
const uint8_t *cfop_cross(void);                           /* (cfop_cross.bin) */
/* Yau's end: the reduced 4x4 (cols3: as a 3x3, by slot) by CFOP from F2L; moves: each step's moves, made on the 4x4 too (it
   may rename them); parity (0 the flip, 1 the swap): its moves, made on the 4x4, and the 3x3 it is then */
typedef struct { void *ctx; void (*moves)(void *ctx, Seq *m); void (*parity)(void *ctx, int which, Seq *m, char *cols3); } Finish4;
bool cfop_finish(const char *cols3, Stages *out, const Finish4 *f);                                   /* (the distance tables, made when first wanted: 0.3 to 2 MB each) */
