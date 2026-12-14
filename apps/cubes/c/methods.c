/* Cube school: the speedcubers' methods, CFOP (cfop.py), Roux (roux.py) and Ortega (ortega.py); Yau is in big.c (it's the
   4x4's reduction). The distance tables the Python reads from files (cfop_cross.bin, roux.bin) are made here, by
   breadth-first search, when first wanted: the same tables (a placement's distance is its distance). See methods.h. */
#include "methods.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { Stages *out; jmp_buf fail; Big *b; int N; char cols[MAXS]; const Finish4 *fin; } Run;
static void fail(Run *r, const char *why) { fprintf(stderr, "cubes: %s\n", why); longjmp(r->fail, 1); }
static Stage *stage(Run *r, const StageText *texts, const char *key)
{
    for (const StageText *t = texts; t->key; t++) if (!strcmp(t->key, key)) return stages_add(r->out, key, t->title, t->body);
    return stages_add(r->out, key, key, "");
}
static void turn_cols(Run *r, const Seq *m) { char t[MAXS]; big_turned(r->b, r->cols, m, t); memcpy(r->cols, t, (size_t)r->N); }
static void rdo_seq(Run *r, Stage *st, const char *caption, Seq *m, const char *focus)
{
    seq_simplify(m);
    if (!m->n) return;
    turn_cols(r, m);
    if (r->fin) r->fin->moves(r->fin->ctx, m);
    stage_add(st, caption, m, focus ? focus : "");
}
static void rdo(Run *r, Stage *st, const char *caption, const char *moves, const char *focus)
{
    Seq m; m.n = 0; seq_split(&m, moves); rdo_seq(r, st, caption, &m, focus);
}
static void start(Run *r, const Cube *c, Stages *out)
{
    r->out = out; r->fin = NULL; r->b = big_init(c->n); r->N = big_nslots(r->b);
    big_colours(r->b, c, r->cols);
}
static int nslot(Run *r, int x, int y, int z, const int8_t *nv) { int8_t p[3] = { (int8_t)x, (int8_t)y, (int8_t)z }; return big_slot(r->b, p, nv); }
static const int8_t NV_U[3] = { 0, 1, 0 }, NV_D[3] = { 0, -1, 0 }, NV_F[3] = { 0, 0, 1 }, NV_R[3] = { 1, 0, 0 };
static const int8_t *nv_of(char f) { return FACE_NORMAL[face_index(f)]; }
/* the pieces, by the slots of each (in the slots' order, as the Python's dict) */
typedef struct { int n, s[3]; } SPiece;
static int slot_pieces(Big *b, SPiece *out)
{
    int N = big_nslots(b), n = 0;
    for (int i = 0; i < N; i++) {
        int j = 0; while (j < n && memcmp(big_pos(b, out[j].s[0]), big_pos(b, i), 3)) j++;
        if (j == n) { out[n].n = 0; n++; }
        out[j].s[out[j].n++] = i;
    }
    return n;
}
static void sort3(char *c, int n) { for (int i = 1; i < n; i++) for (int j = i; j > 0 && c[j] < c[j - 1]; j--) { char t = c[j]; c[j] = c[j - 1]; c[j - 1] = t; } }
static const uint8_t *where(Big *b, const char *m)                  /* where(m)[s]: the slot the sticker at s goes to */
{
    static struct { Big *b; char m[40]; uint8_t w[MAXS]; } cache[96]; static int n;
    for (int i = 0; i < n; i++) if (cache[i].b == b && !strcmp(cache[i].m, m)) return cache[i].w;
    if (n == 96) { fprintf(stderr, "cubes: where: too many\n"); abort(); }
    const uint8_t *P = big_perm(b, m);
    for (int j = 0; j < big_nslots(b); j++) cache[n].w[P[j]] = (uint8_t)j;
    cache[n].b = b; snprintf(cache[n].m, sizeof cache[n].m, "%s", m);
    return cache[n++].w;
}
static const char *FACE_TURNS[18] = { "U", "U'", "U2", "D", "D'", "D2", "F", "F'", "F2", "B", "B'", "B2", "R", "R'", "R2", "L", "L'", "L2" };
/* a case's algorithms: "name\talg" lines; each(name, alg) */
static int segs_split(const char *s, char names[][64], char algs[][400])
{
    int n = 0;
    while (*s) {
        const char *tab = strchr(s, '\t'), *nl = strchr(s, '\n');
        if (!nl) nl = s + strlen(s);
        snprintf(names[n], 64, "%.*s", (int)(tab - s), s);
        snprintf(algs[n], 400, "%.*s", (int)(nl - tab - 1), tab + 1);
        n++; s = *nl ? nl + 1 : nl;
    }
    return n;
}

/* ---------------------------------------------------------------- distance tables, by layers (no queue: a scan a layer) */
static uint8_t *cross4;                                              /* cfop_cross.bin */
const uint8_t *cfop_cross(void)
{
    if (cross4) return cross4;
    Big *b = big_init(3);
    int pos[MAXS]; memset(pos, -1, sizeof pos);
    for (int k = 0; k < 24; k++) pos[CFOP_EDGE_SLOTS[k]] = k;
    uint8_t W[18][24];
    for (int m = 0; m < 18; m++) { const uint8_t *w = where(b, FACE_TURNS[m]); for (int k = 0; k < 24; k++) W[m][k] = (uint8_t)pos[w[CFOP_EDGE_SLOTS[k]]]; }
    int g[4];
    for (int i = 0; i < 4; i++) { const int8_t *nv = nv_of("FRBL"[i]); int8_t p[3] = { (int8_t)(nv[0] * 2), 2, (int8_t)(nv[2] * 2) }; g[i] = pos[big_slot(b, p, NV_U)]; }
    cross4 = malloc(24 * 24 * 24 * 24); memset(cross4, 255, 24 * 24 * 24 * 24);
    cross4[((g[0] * 24 + g[1]) * 24 + g[2]) * 24 + g[3]] = 0;
    for (int d = 0, more = 1; more; d++) {
        more = 0;
        for (int k = 0; k < 24 * 24 * 24 * 24; k++) {
            if (cross4[k] != d) continue;
            int t[4] = { k / 13824, k / 576 % 24, k / 24 % 24, k % 24 };
            for (int m = 0; m < 18; m++) {
                int u = ((W[m][t[0]] * 24 + W[m][t[1]]) * 24 + W[m][t[2]]) * 24 + W[m][t[3]];
                if (cross4[u] == 255) { cross4[u] = (uint8_t)(d + 1); more = 1; }
            }
        }
    }
    return cross4;
}
typedef struct { const RouxTab *def; int radix[5], size; int8_t num[5][MAXS]; uint8_t *d; } Tracked;
static Tracked tracked[4];
static int tr_index(const Tracked *t, const int *slots) { int k = 0; for (int i = 0; i < t->def->nh; i++) k = k * t->radix[i] + t->num[i][slots[i]]; return k; }
static const Tracked *roux_table(int which)
{
    Tracked *t = &tracked[which];
    if (t->d) return t;
    t->def = &ROUX_TABS[which];
    Big *b = big_init(3);
    t->size = 1;
    for (int i = 0; i < t->def->nh; i++) {
        t->radix[i] = t->def->nplaces[i]; t->size *= t->radix[i];
        memset(t->num[i], -1, sizeof t->num[i]);
        for (int j = 0; j < t->radix[i]; j++) t->num[i][t->def->places[i][j]] = (int8_t)j;
    }
    const uint8_t *W[18]; for (int m = 0; m < t->def->nm; m++) W[m] = where(b, t->def->moves[m]);
    t->d = malloc((size_t)t->size); memset(t->d, 255, (size_t)t->size);
    int home[5]; for (int i = 0; i < t->def->nh; i++) home[i] = t->def->home[i];
    t->d[tr_index(t, home)] = 0;
    for (int d = 0, more = 1; more; d++) {
        more = 0;
        for (int k = 0; k < t->size; k++) {
            if (t->d[k] != d) continue;
            int s[5], r = k;
            for (int i = t->def->nh - 1; i >= 0; i--) { s[i] = t->def->places[i][r % t->radix[i]]; r /= t->radix[i]; }
            for (int m = 0; m < t->def->nm; m++) {
                int u[5]; for (int i = 0; i < t->def->nh; i++) u[i] = W[m][s[i]];
                int ku = tr_index(t, u);
                if (t->d[ku] == 255) { t->d[ku] = (uint8_t)(d + 1); more = 1; }
            }
        }
    }
    return t;
}
#define LSE_SIZE (720 * 64 * 16)
static uint8_t *lse_d[3], *lse_reach;
static const int FACT[7] = { 1, 1, 2, 6, 24, 120, 720 };
static const char *LSE_MOVES[6] = { "M", "M'", "M2", "U", "U'", "U2" };
static int lse_place(Big *b, int s) { for (int i = 0; i < 6; i++) if (!memcmp(big_pos(b, ROUX_LSE_EDGES[i]), big_pos(b, s), 3)) return i; return -1; }
static int lse_index(Big *b, const int *slots)
{
    int places[6], flips = 0, k = 0, c = 0, q = 0;
    for (int i = 0; i < 6; i++) { places[i] = lse_place(b, slots[i]); flips = flips * 2 + (big_normal(b, slots[i])[1] != 0 ? 0 : 1); }
    for (int i = 0; i < 6; i++) { int n = 0; for (int j = i + 1; j < 6; j++) n += places[j] < places[i]; k += n * FACT[5 - i]; }
    while (ROUX_LSE_CENTRES[c] != slots[6]) c++;
    while (ROUX_LSE_CORNERS[q] != slots[7]) q++;
    return ((k * 64 + flips) * 4 + c) * 4 + q;
}
static int lse_other[6];                                              /* (each edge place's sticker that isn't up or down) */
static void lse_decode(Big *b, int k, int *slots, int *places, int *flipv, int *centre, int *corner)
{
    *corner = k % 4; k /= 4; *centre = k % 4; k /= 4;
    int flips = k % 64, perm = k / 64;
    bool used[6] = { false };
    for (int i = 0; i < 6; i++) {
        int d = perm / FACT[5 - i]; perm %= FACT[5 - i];
        int p = 0; for (;; p++) if (!used[p] && d-- == 0) break;
        used[p] = true; places[i] = p;
        flipv[i] = flips >> (5 - i) & 1;
        slots[i] = flipv[i] ? lse_other[p] : ROUX_LSE_EDGES[p];
    }
    slots[6] = ROUX_LSE_CENTRES[*centre]; slots[7] = ROUX_LSE_CORNERS[*corner];
    (void)b;
}
static void lse_bfs(Big *b, uint8_t *d, const uint8_t *const W[6])
{
    for (int lv = 0, more = 1; more; lv++) {
        more = 0;
        for (int k = 0; k < LSE_SIZE; k++) {
            if (d[k] != lv) continue;
            int s[8], pl[6], fl[6], c, q; lse_decode(b, k, s, pl, fl, &c, &q);
            for (int m = 0; m < 6; m++) {
                int u[8]; for (int i = 0; i < 8; i++) u[i] = W[m][s[i]];
                int ku = lse_index(b, u);
                if (d[ku] == 255) { d[ku] = (uint8_t)(lv + 1); more = 1; }
            }
        }
    }
}
static const uint8_t *lse_table(int which)                          /* 0 lse_eo, 1 lse_lr, 2 lse */
{
    if (lse_d[which]) return lse_d[which];
    Big *b = big_init(3);
    for (int p = 0; p < 6; p++) for (int s = 0; s < big_nslots(b); s++)
        if (!memcmp(big_pos(b, s), big_pos(b, ROUX_LSE_EDGES[p]), 3) && s != ROUX_LSE_EDGES[p]) lse_other[p] = s;
    const uint8_t *W[6]; for (int m = 0; m < 6; m++) W[m] = where(b, LSE_MOVES[m]);
    int home[8]; for (int i = 0; i < 6; i++) home[i] = ROUX_LSE_EDGES[i];
    home[6] = ROUX_LSE_CENTRES[0]; home[7] = ROUX_LSE_CORNERS[0];
    int hk = lse_index(b, home);
    if (!lse_reach) {                                                /* (the states there are: those the home reaches) */
        lse_reach = malloc(LSE_SIZE); memset(lse_reach, 255, LSE_SIZE);
        lse_reach[hk] = 0; lse_bfs(b, lse_reach, W);
    }
    uint8_t *d = malloc(LSE_SIZE); memset(d, 255, LSE_SIZE);
    for (int k = 0; k < LSE_SIZE; k++) {
        if (lse_reach[k] == 255) continue;
        int s[8], pl[6], fl[6], c, q; lse_decode(b, k, s, pl, fl, &c, &q);
        bool eo = (c == 0 || c == 2); for (int i = 0; i < 6; i++) eo &= fl[i] == 0;
        bool goal = which == 0 ? eo : which == 1 ? eo && pl[2] == 2 && pl[3] == 3 && q == 0 : k == hk;
        if (goal) d[k] = 0;
    }
    lse_bfs(b, d, W);
    return lse_d[which] = d;
}
void methods_free(void)
{
    free(cross4); cross4 = NULL;
    for (int i = 0; i < 4; i++) { free(tracked[i].d); tracked[i].d = NULL; }
    for (int i = 0; i < 3; i++) { free(lse_d[i]); lse_d[i] = NULL; }
    free(lse_reach); lse_reach = NULL;
}

/* ---------------------------------------------------------------- CFOP */
static const StageText CTEXTS[] = {
    { "cross", "Cross", "CFOP, the speedcubers' method. First the white cross, all four edges at once and in "
      "as few turns as it takes. (Speedcubers build it underneath; it's on top here, to be seen.)" },
    { "over", "Turn it over", "White underneath, for the rest." },
    { "f2l", "F2L: pair %d", "First two layers: each white corner goes in with the edge above it, as a pair: "
      "join them in the top, then put them in their slot, the way a speedcuber does." },
    { "oll", "OLL", "Orient the last layer: the whole top yellow, with one algorithm for this case (there "
      "are 57), after lining the top up." },
    { "pll", "PLL", "Permute the last layer: its pieces round to their places, one algorithm (21 cases), "
      "and a last turn of the top. Solved." },
    { NULL, NULL, NULL },
};
typedef struct { Run r; SPiece pieces[27]; int np, centre[6]; char focus_override[FOCUS_LEN]; } CRun;
static char ccentre(const CRun *c, const char *cols, char f) { return cols[c->centre[face_index(f)]]; }
static void cinit(CRun *c, const Cube *cube, Stages *out)
{
    start(&c->r, cube, out);
    c->np = slot_pieces(c->r.b, c->pieces);
    for (int f = 0; f < 6; f++) { const int8_t *nv = FACE_NORMAL[f]; c->centre[f] = nslot(&c->r, nv[0] * 2, nv[1] * 2, nv[2] * 2, nv); }
}
static void ccross(CRun *c)
{
    Run *r = &c->r; Big *b = r->b;
    Stage *st = stage(r, CTEXTS, "cross");
    const uint8_t *D = cfop_cross();
    char white = ccentre(c, r->cols, 'U');
    int pos[MAXS]; memset(pos, -1, sizeof pos); for (int k = 0; k < 24; k++) pos[CFOP_EDGE_SLOTS[k]] = k;
    int t[4], n = 0;
    for (int i = 0; i < 4; i++) {
        char col = ccentre(c, r->cols, "FRBL"[i]);
        for (int p = 0; p < c->np; p++) {
            const SPiece *pc = &c->pieces[p]; if (pc->n != 2) continue;
            char a = r->cols[pc->s[0]], bb = r->cols[pc->s[1]];
            if (!((a == white && bb == col) || (a == col && bb == white))) continue;
            t[n++] = pos[a == white ? pc->s[0] : pc->s[1]];
        }
    }
    if (n != 4) fail(r, "cfop: cross edges");
    Seq moves; moves.n = 0;
    int d = D[((t[0] * 24 + t[1]) * 24 + t[2]) * 24 + t[3]];
    if (d == 255) fail(r, "cfop: cross");
    while (d) {
        for (int m = 0; m < 18; m++) {
            const uint8_t *w = where(b, FACE_TURNS[m]); int u[4];
            for (int i = 0; i < 4; i++) u[i] = pos[w[CFOP_EDGE_SLOTS[t[i]]]];
            if (D[((u[0] * 24 + u[1]) * 24 + u[2]) * 24 + u[3]] == d - 1) { seq_push(&moves, FACE_TURNS[m]); memcpy(t, u, sizeof t); d--; break; }
        }
    }
    char cap[64]; snprintf(cap, sizeof cap, "The cross in %d turns: all four white edges", moves.n);
    rdo_seq(r, st, cap, &moves, NULL);
}
/* F2L's moves, about the front-right slot: the top, and "out, turn the top, back" for each side face */
#define NF2L 27
static char f2l_moves[NF2L][16]; static int f2l_cost[NF2L], f2l_len[NF2L];
static void f2l_init(void)
{
    if (f2l_moves[0][0]) return;
    static const char *U3[3] = { "U", "U'", "U2" }, *X[8] = { "R", "R'", "F", "F'", "L", "L'", "B", "B'" };
    int n = 0;
    for (int i = 0; i < 3; i++) { snprintf(f2l_moves[n], 16, "%s", U3[i]); f2l_len[n] = 1; f2l_cost[n++] = 1; }
    for (int x = 0; x < 8; x++) for (int u = 0; u < 3; u++) {
        char inv[4]; snprintf(inv, sizeof inv, "%c%s", X[x][0], X[x][1] ? "" : "'");
        snprintf(f2l_moves[n], 16, "%s %s %s", X[x], U3[u], inv); f2l_len[n] = 3;
        f2l_cost[n++] = 3 + 2 * (X[x][0] == 'L' || X[x][0] == 'B');
    }
}
static const int8_t SLOT_CP[4][3] = { {2,-2,2}, {-2,-2,2}, {2,-2,-2}, {-2,-2,-2} }, SLOT_EP[4][3] = { {2,0,2}, {-2,0,2}, {2,0,-2}, {-2,0,-2} };
static const SPiece *piece_at(const CRun *c, const int8_t p[3]) { for (int i = 0; i < c->np; i++) if (!memcmp(big_pos(c->r.b, c->pieces[i].s[0]), p, 3)) return &c->pieces[i]; return NULL; }
static int solved_slots(const CRun *c, const char *cols)               /* a bit each, in SLOT_NAMES' order */
{
    int out = 0;
    for (int i = 0; i < 4; i++) {
        bool ok = true;
        const SPiece *ps[2] = { piece_at(c, SLOT_CP[i]), piece_at(c, SLOT_EP[i]) };
        for (int j = 0; j < 2 && ok; j++) for (int k = 0; k < ps[j]->n && ok; k++) {
            int s = ps[j]->s[k];
            ok = cols[s] == cols[c->centre[face_index(normal_face(big_normal(c->r.b, s)))]];
        }
        if (ok) out |= 1 << i;
    }
    return out;
}
/* Dijkstra over where the pair's five stickers are, as the Python's heap pops: by (cost, the five slots) */
typedef struct { uint64_t key; int16_t cost, k; uint64_t prev; } Node;
typedef struct { Node *t; int cap, n; } Map;
static uint64_t hash64(uint64_t x) { x ^= x >> 31; x *= 0x7fb5d329728ea185ULL; x ^= x >> 27; x *= 0x81dadef4bc2dd44dULL; return x ^ (x >> 33); }
static void map_alloc(Map *m, int cap) { m->cap = cap; m->n = 0; m->t = malloc(sizeof *m->t * (size_t)cap); for (int i = 0; i < cap; i++) m->t[i].k = -2; }
static Node *map_find(Map *m, uint64_t key, bool add)
{
    if (add && m->n * 2 >= m->cap) {
        Node *old = m->t; int oc = m->cap;
        map_alloc(m, oc * 2);
        for (int i = 0; i < oc; i++) if (old[i].k != -2) { Node *n = map_find(m, old[i].key, true); *n = old[i]; }
        free(old);
    }
    for (uint64_t h = hash64(key) & (uint64_t)(m->cap - 1);; h = (h + 1) & (uint64_t)(m->cap - 1)) {
        Node *n = &m->t[h];
        if (n->k == -2) { if (!add) return NULL; n->key = key; m->n++; return n; }
        if (n->key == key) return n;
    }
}
typedef struct { int cost; uint64_t key; } HeapE;
static bool he_less(HeapE a, HeapE b) { return a.cost != b.cost ? a.cost < b.cost : a.key < b.key; }
static void heap_push(HeapE **h, int *n, int *cap, HeapE e)
{
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 1024; *h = realloc(*h, sizeof **h * (size_t)*cap); }
    int i = (*n)++;
    while (i && he_less(e, (*h)[(i - 1) / 2])) { (*h)[i] = (*h)[(i - 1) / 2]; i = (i - 1) / 2; }
    (*h)[i] = e;
}
static HeapE heap_pop(HeapE *h, int *n)
{
    HeapE top = h[0], e = h[--*n]; int i = 0;
    for (;;) {
        int l = 2 * i + 1, r = l + 1, m = i; HeapE x = e;
        if (l < *n && he_less(h[l], x)) { m = l; x = h[l]; }
        if (r < *n && he_less(h[r], x)) m = r;
        if (m == i) break;
        h[i] = h[m]; i = m;
    }
    if (*n) h[i] = e;
    return top;
}
static uint64_t pack5(const int *s) { uint64_t k = 0; for (int i = 0; i < 5; i++) k = k << 8 | (uint64_t)s[i]; return k; }
static void unpack5(uint64_t k, int *s) { for (int i = 4; i >= 0; i--) { s[i] = (int)(k & 255); k >>= 8; } }
static bool find_piece(const CRun *c, const char *cols, const char *colours, int n, int *out)
{
    char want[4]; memcpy(want, colours, (size_t)n); sort3(want, n);
    for (int p = 0; p < c->np; p++) {
        const SPiece *pc = &c->pieces[p]; if (pc->n != n) continue;
        char have[4]; for (int j = 0; j < n; j++) have[j] = cols[pc->s[j]];
        sort3(have, n);
        if (memcmp(have, want, (size_t)n)) continue;
        for (int j = 0; j < n; j++) for (int q = 0; q < n; q++) if (cols[pc->s[q]] == colours[j]) { out[j] = pc->s[q]; break; }
        return true;
    }
    return false;
}
static bool pair_search(CRun *c, const char *cols, int *cost, Seq *seq, char dfr[3])
{
    Big *b = c->r.b; int N = c->r.N;
    char D = ccentre(c, cols, 'D'), Fc = ccentre(c, cols, 'F'), Rc = ccentre(c, cols, 'R');
    bool protect[MAXS] = { false };
    for (int s = 0; s < N; s++) { const int8_t *p = big_pos(b, s); if (p[1] == -2 && abs(p[0]) + abs(p[1]) + abs(p[2]) == 4) protect[s] = true; }
    int ss = solved_slots(c, cols);
    for (int i = 1; i < 4; i++) if (ss >> i & 1) {
        const SPiece *ps[2] = { piece_at(c, SLOT_CP[i]), piece_at(c, SLOT_EP[i]) };
        for (int j = 0; j < 2; j++) for (int k = 0; k < ps[j]->n; k++) protect[ps[j]->s[k]] = true;
    }
    int ok[NF2L], nok = 0;
    for (int k = 0; k < NF2L; k++) {
        const uint8_t *P = big_perm(b, f2l_moves[k]); bool hit = false;
        for (int j = 0; j < N && !hit; j++) hit = P[j] != j && protect[j];
        if (!hit) ok[nok++] = k;
    }
    int st[5]; char cc[3] = { D, Fc, Rc }, ce[2] = { Fc, Rc };
    if (!find_piece(c, cols, cc, 3, st) || !find_piece(c, cols, ce, 2, st + 3)) return false;
    int goal[5] = { big_slot(b, SLOT_CP[0], NV_D), big_slot(b, SLOT_CP[0], NV_F), big_slot(b, SLOT_CP[0], NV_R), big_slot(b, SLOT_EP[0], NV_F), big_slot(b, SLOT_EP[0], NV_R) };
    uint64_t start = pack5(st), g = pack5(goal);
    Map m = { 0 }; HeapE *h = NULL; int hn = 0, hcap = 0;
    map_alloc(&m, 4096);                                                /* (an empty place: k == -2) */
    Node *s0 = map_find(&m, start, true); s0->cost = 0; s0->k = -1; s0->prev = 0;
    heap_push(&h, &hn, &hcap, (HeapE){ 0, start });
    const uint8_t *W[NF2L]; for (int i = 0; i < nok; i++) W[ok[i]] = where(b, f2l_moves[ok[i]]);
    while (hn) {
        HeapE e = heap_pop(h, &hn);
        if (e.key == g) break;
        Node *cur = map_find(&m, e.key, false);
        if (cur->cost < e.cost || e.cost > 40) continue;
        int s[5]; unpack5(e.key, s);
        for (int i = 0; i < nok; i++) {
            int k = ok[i], u[5]; for (int j = 0; j < 5; j++) u[j] = W[k][s[j]];
            uint64_t uk = pack5(u); int nc = e.cost + f2l_cost[k];
            Node *nn = map_find(&m, uk, false);
            if (!nn || nc < nn->cost) {
                if (!nn) { nn = map_find(&m, uk, true); }
                nn->cost = (int16_t)nc; nn->k = (int16_t)k; nn->prev = e.key;
                heap_push(&h, &hn, &hcap, (HeapE){ nc, uk });
            }
        }
    }
    Node *gn = map_find(&m, g, false);
    bool found = gn != NULL;
    if (found) {
        *cost = gn->cost;
        int ks[64], nk = 0; uint64_t cur = g;
        for (Node *n = gn; n->k >= 0; n = map_find(&m, cur, false)) { ks[nk++] = n->k; cur = n->prev; }
        seq->n = 0;
        for (int i = nk - 1; i >= 0; i--) seq_split(seq, f2l_moves[ks[i]]);
        seq_simplify(seq);
        dfr[0] = D; dfr[1] = Fc; dfr[2] = Rc;
    }
    free(m.t); free(h);
    return found;
}
static void cf2l(CRun *c)
{
    Run *r = &c->r; f2l_init();
    static const char *R4[4] = { "", "y", "y'", "y2" };
    for (int n = 1; n <= 4; n++) {
        int done = solved_slots(c, r->cols), nd = 0; for (int i = 0; i < 4; i++) nd += done >> i & 1;
        if (nd == 4) break;
        bool have = false; int bc = 0, br = 0; Seq bseq; char bdfr[3];
        for (int ri = 0; ri < 4; ri++) {
            char cols[MAXS]; Seq rs; rs.n = 0; seq_split(&rs, R4[ri]); big_turned(r->b, r->cols, &rs, cols);
            if (solved_slots(c, cols) & 1) continue;
            int cost; Seq seq; char dfr[3];
            if (!pair_search(c, cols, &cost, &seq, dfr)) continue;
            int tot = cost + (ri ? 1 : 0);
            if (!have || tot < bc) { have = true; bc = tot; br = ri; bseq = seq; memcpy(bdfr, dfr, 3); }
        }
        if (!have) fail(r, "cfop: no F2L pair");
        const StageText *t = CTEXTS; while (strcmp(t->key, "f2l")) t++;
        char key[16], title[64]; snprintf(key, sizeof key, "f2l%d", nd + 1); snprintf(title, sizeof title, t->title, nd + 1);
        Stage *st = stages_add(r->out, key, title, t->body);
        char cap[96];
        if (*R4[br]) { snprintf(cap, sizeof cap, "Turn the cube: the %s-%s slot to the front right", colour_name(bdfr[1]), colour_name(bdfr[2])); rdo(r, st, cap, R4[br], NULL); }
        char focus[4] = { bdfr[0], bdfr[1], bdfr[2], 0 }; sort3(focus, 3);
        snprintf(cap, sizeof cap, "The %s-%s pair: join them, then in", colour_name(bdfr[1]), colour_name(bdfr[2]));
        rdo_seq(r, st, cap, &bseq, focus);
    }
    if (solved_slots(c, r->cols) != 15) fail(r, "cfop: F2L");
}
static void p_oll(const CRun *c, const char *cols, char *out)
{
    char top = ccentre(c, cols, 'U');
    for (int i = 0; i < 21; i++) out[i] = cols[CFOP_LL[i]] == top ? '1' : '0';
    out[21] = 0;
}
static void p_pll(const CRun *c, const char *cols, char *out)
{
    char cyc[4]; for (int i = 0; i < 4; i++) cyc[i] = ccentre(c, cols, "FRBL"[i]);
    int n = 0;
    for (int i = 0; i < 21; i++) {
        const int8_t *nv = big_normal(c->r.b, CFOP_LL[i]);
        if (nv[1] == 1) continue;
        int f = (int)(strchr("FRBL", normal_face(nv)) - "FRBL");
        const char *q = memchr(cyc, cols[CFOP_LL[i]], 4);
        out[n++] = q ? (char)('0' + ((int)(q - cyc) - f + 4) % 4) : 'x';
    }
    out[n] = 0;
}
typedef void (*Proj)(const CRun *, const char *, char *);
/* (Yau's last steps: a case no 3x3 has is mended first, by parity) */
typedef bool (*Mend)(void *ctx, CRun *c, Stage *st, const char *key);
static void clast(CRun *c, const char *key, const StrTab *table, Proj proj, Mend mend, void *ctx)
{
    Run *r = &c->r;
    Stage *st = stage(r, CTEXTS, key);
    char k[64]; proj(c, r->cols, k);
    const StrRow *row = strtab_get(table, "", k);
    if (!row && mend && mend(ctx, c, st, key)) { proj(c, r->cols, k); row = strtab_get(table, "", k); }
    if (!row) { char w[48]; snprintf(w, sizeof w, "cfop: %s case missing", key); fail(r, w); }
    static char names[8][64], algs[8][400];
    int n = segs_split(row->alg, names, algs);
    for (int i = 0; i < n; i++) {
        if (!strcmp(names[i], "AUF")) rdo(r, st, "Line the top up", algs[i], NULL);
        else { char cap[64]; snprintf(cap, sizeof cap, "%s: this case's algorithm", names[i]); rdo(r, st, cap, algs[i], NULL); }
    }
}
static bool all_faces_one(const Run *r)
{
    char seen[6] = { 0 };
    for (int i = 0; i < r->N; i++) {
        int f = face_index(normal_face(big_normal(r->b, i)));
        if (!seen[f]) seen[f] = r->cols[i]; else if (seen[f] != r->cols[i]) return false;
    }
    return true;
}
bool solve_cfop(const Cube *mixed, Stages *out)
{
    CRun *c = malloc(sizeof *c); cinit(c, mixed, out);
    bool ok = !setjmp(c->r.fail);
    if (ok) {
        ccross(c);
        rdo(&c->r, stage(&c->r, CTEXTS, "over"), "Turn it over: white underneath", "x2", NULL);
        cf2l(c);
        clast(c, "oll", &CFOP_OLL, p_oll, NULL, NULL);
        clast(c, "pll", &CFOP_PLL, p_pll, NULL, NULL);
        if (!all_faces_one(&c->r)) fail(&c->r, "cfop: not solved");
    }
    free(c);
    return ok;
}

/* ---------------------------------------------------------------- Roux */
static const StageText RTEXTS[] = {
    { "fb", "First block", "Roux, the other speedcubers' method. First a 1×2×3 block on the left: orange, with "
      "yellow underneath. Its front square, then the back pair: few turns, but only by looking ahead." },
    { "sb", "Second block", "The same block on the right, red, using only R, U and the middle slice M: they "
      "leave the first block alone." },
    { "cmll", "CMLL", "The top corners, in their places and white up, with one or two algorithms. The middle "
      "slice can be anything for now: the edges are last." },
    { "eo", "Last six edges: orient", "Six edges left, and only M and U from here. First every one good: its "
      "white or yellow facing up or down." },
    { "lr", "Last six edges: left & right", "The top's left and right edges into their places." },
    { "l4e", "Last six edges: the middle", "The last four, all in the middle slice: M and U2. Solved." },
    { NULL, NULL, NULL },
};
typedef struct { Run r; SPiece pieces[27]; int np; char solved[MAXS]; } RRun;
static int locate(const RRun *x, const char *cols, int home)
{
    const SPiece *hp = NULL;
    for (int p = 0; p < x->np && !hp; p++) for (int j = 0; j < x->pieces[p].n; j++) if (x->pieces[p].s[j] == home) hp = &x->pieces[p];
    char want[4]; int n = hp->n; for (int j = 0; j < n; j++) want[j] = x->solved[hp->s[j]];
    sort3(want, n);
    char colour = x->solved[home];
    for (int p = 0; p < x->np; p++) {
        const SPiece *pc = &x->pieces[p]; if (pc->n != n) continue;
        char have[4]; for (int j = 0; j < n; j++) have[j] = cols[pc->s[j]];
        sort3(have, n);
        if (memcmp(have, want, (size_t)n)) continue;
        for (int j = 0; j < n; j++) if (cols[pc->s[j]] == colour) return pc->s[j];
    }
    return -1;
}
static void rblock(RRun *x, Stage *st, int which, const char *caption, const char *focus)
{
    Run *r = &x->r;
    const Tracked *t = roux_table(which);
    int s[5]; for (int i = 0; i < t->def->nh; i++) s[i] = locate(x, r->cols, t->def->home[i]);
    int d = t->d[tr_index(t, s)];
    if (d == 255) fail(r, "roux: a block can't be reached");
    Seq out; out.n = 0;
    while (d) {
        for (int m = 0; m < t->def->nm; m++) {
            const uint8_t *w = where(r->b, t->def->moves[m]); int u[5];
            for (int i = 0; i < t->def->nh; i++) u[i] = w[s[i]];
            if (t->d[tr_index(t, u)] == d - 1) { seq_push(&out, t->def->moves[m]); memcpy(s, u, sizeof s); d--; break; }
        }
    }
    rdo_seq(r, st, caption, &out, focus);
}
bool solve_roux(const Cube *mixed, Stages *out)
{
    RRun *x = malloc(sizeof *x); start(&x->r, mixed, out);
    Run *r = &x->r;
    x->np = slot_pieces(r->b, x->pieces);
    Cube c0; cube_init(&c0, 3); big_colours(r->b, &c0, x->solved);
    bool ok = !setjmp(r->fail);
    if (ok) {
        Stage *st = stage(r, RTEXTS, "fb");
        rblock(x, st, 0, "The front square: the bottom-left edge, a corner and an edge", "DFL");
        rblock(x, st, 1, "The back pair: in with R, U, B and M", "DBL");
        st = stage(r, RTEXTS, "sb");
        rblock(x, st, 2, "The front square, with R, U and M", "DFR");
        rblock(x, st, 3, "The back pair, still R, U and M", "DBR");
        st = stage(r, RTEXTS, "cmll");
        char key[16]; for (int i = 0; i < 12; i++) key[i] = r->cols[ROUX_U_CORNERS[i]];
        key[12] = 0;
        const StrRow *row = strtab_get(&ROUX_CMLL, "", key);
        if (!row) fail(r, "roux: CMLL case missing");
        static char names[8][64], algs[8][400];
        int n = segs_split(row->alg, names, algs);
        for (int i = 0; i < n; i++) {
            if (!strcmp(names[i], "AUF")) { rdo(r, st, "Line the corners up", algs[i], NULL); continue; }
            char nm[136] = ""; const char *p = strstr(names[i], " perm");
            if (p) snprintf(nm, sizeof nm, "%.*s-perm%.60s", (int)(p - names[i]), names[i], p + 5); else snprintf(nm, sizeof nm, "%s", names[i]);
            char cap[200]; snprintf(cap, sizeof cap, "The corners: %s's algorithm", nm);
            rdo(r, st, cap, algs[i], NULL);
        }
        static const char *KEYS[3] = { "eo", "lr", "l4e" }, *CAPS[3] = { "Every edge good", "Left and right edges in", "The middle four, and done" };
        for (int s = 0; s < 3; s++) {
            st = stage(r, RTEXTS, KEYS[s]);
            const uint8_t *d = lse_table(s);
            int t[8]; for (int i = 0; i < 6; i++) t[i] = locate(x, r->cols, ROUX_LSE_EDGES[i]);
            t[6] = -1; for (int i = 0; i < 4 && t[6] < 0; i++) if (r->cols[ROUX_LSE_CENTRES[i]] == x->solved[ROUX_LSE_CENTRES[0]]) t[6] = ROUX_LSE_CENTRES[i];
            t[7] = locate(x, r->cols, ROUX_LSE_CORNERS[0]);
            int k = d[lse_index(r->b, t)];
            if (k == 255) fail(r, "roux: the last six edges");
            Seq mv; mv.n = 0;
            while (k) {
                for (int m = 0; m < 6; m++) {
                    const uint8_t *w = where(r->b, LSE_MOVES[m]); int u[8];
                    for (int i = 0; i < 8; i++) u[i] = w[t[i]];
                    if (d[lse_index(r->b, u)] == k - 1) { seq_push(&mv, LSE_MOVES[m]); memcpy(t, u, sizeof t); k--; break; }
                }
            }
            rdo_seq(r, st, CAPS[s], &mv, NULL);
        }
        if (memcmp(r->cols, x->solved, (size_t)r->N)) fail(r, "roux: not solved");
    }
    free(x);
    return ok;
}

/* ---------------------------------------------------------------- Ortega */
static const StageText OTEXTS[] = {
    { "face", "White face", "Ortega, the speedcubers' 2×2 method. First a white face: the four white "
      "stickers on top, in a few turns. The corners under it can be in any order: that's left for last." },
    { "over", "Turn it over", "White underneath." },
    { "oll", "OLL", "The top all yellow, in one algorithm for this case (there are 7), after lining the top up." },
    { "pbl", "PBL", "Permute both layers: the corners of the top and the bottom into place at once, with one "
      "algorithm, and a turn to line them up. Solved." },
    { NULL, NULL, NULL },
};
static void pattern(const char *cols, int n, char *out)
{
    char lab[128] = { 0 }; int k = 0;
    for (int i = 0; i < n; i++) { if (!lab[(unsigned char)cols[i]]) lab[(unsigned char)cols[i]] = "abcdef"[k++]; out[i] = lab[(unsigned char)cols[i]]; }
    out[n] = 0;
}
static int ort_cmp(const void *a, const void *b) { return memcmp(((const OrtRow *)a)->k, ((const OrtRow *)b)->k, 4); }
static void olast(Run *r, const char *key, const StrTab *table, const char *k, const char *word)
{
    Stage *st = stage(r, OTEXTS, key);
    const StrRow *row = strtab_get(table, "", k);
    if (!row) { char w[48]; snprintf(w, sizeof w, "ortega: %s case missing", key); fail(r, w); }
    static char names[8][64], algs[8][400];
    int n = segs_split(row->alg, names, algs);
    for (int i = 0; i < n; i++) {
        char cap[96];
        if (!strcmp(names[i], "AUF")) snprintf(cap, sizeof cap, "Line the top up");
        else if (!strcmp(names[i], "ADF")) snprintf(cap, sizeof cap, "Line the bottom up");
        else if (!strncmp(names[i], "bottom", 6)) snprintf(cap, sizeof cap, "PBL, %s: turn over, the top's algorithm, back", names[i]);
        else snprintf(cap, sizeof cap, "%s: the %s case", word, !strncmp(names[i], "OLL ", 4) ? names[i] + 4 : names[i]);
        rdo(r, st, cap, algs[i], NULL);
    }
}
bool solve_ortega(const Cube *mixed, Stages *out)
{
    Run *r = malloc(sizeof *r); start(r, mixed, out);
    bool ok = !setjmp(r->fail);
    if (ok) {
        Stage *st = stage(r, OTEXTS, "face");
        Seq moves; moves.n = 0;
        for (int it = 0; it < 8; it++) {
            OrtRow want = { { 0 }, NULL }; int n = 0;
            for (int i = 0; i < r->N; i++) if (r->cols[i] == 'U' && n < 4) want.k[n++] = (uint8_t)i;
            const OrtRow *row = n == 4 ? bsearch(&want, ORT_FACE, (size_t)ORT_NFACE, sizeof *ORT_FACE, ort_cmp) : NULL;
            if (!row) fail(r, "ortega: no white-face case");
            if (!*row->m) break;
            seq_push(&moves, row->m);
            Seq one; one.n = 0; seq_push(&one, row->m); turn_cols(r, &one);
        }
        char cap[48]; snprintf(cap, sizeof cap, "The white face in %d turns", moves.n);
        stage_add(st, cap, &moves, "");
        rdo(r, stage(r, OTEXTS, "over"), "Turn it over: white underneath", "x2", NULL);
        char k[32]; for (int i = 0; i < 12; i++) k[i] = r->cols[ORT_TOPL[i]] == 'D' ? '1' : '0';
        k[12] = 0;
        olast(r, "oll", &ORT_OLL, k, "OLL");
        pattern(r->cols, r->N, k);
        olast(r, "pbl", &ORT_PBL, k, "PBL");
        Cube c0; cube_init(&c0, 2); char sc[MAXS], sp[32]; big_colours(r->b, &c0, sc); pattern(sc, r->N, sp); pattern(r->cols, r->N, k);
        if (strcmp(sp, k)) fail(r, "ortega: not solved");
    }
    free(r);
    return ok;
}
/* Yau's last steps (yau.py's Finish.last4): a case no 3x3 has is mended first, by the 4x4's parity fix */
static bool yau_mend(void *ctx, CRun *c, Stage *st, const char *key)
{
    (void)ctx; Run *r = &c->r;
    if (!strcmp(key, "oll")) {
        char top = ccentre(c, r->cols, 'U'); static const int8_t p[3] = { 0, 2, 2 };
        int uf = big_slot(r->b, p, NV_U);
        static const char *UU[4] = { "", "U", "U2", "U'" }; const char *u = UU[3];
        for (int i = 0; i < 4; i++) { char t[MAXS]; Seq q; q.n = 0; seq_split(&q, UU[i]); big_turned(r->b, r->cols, &q, t); u = UU[i]; if (t[uf] != top) break; }
        if (*u) rdo(r, st, "Turn the top: a flipped edge in front", u, NULL);
    }
    bool oll = !strcmp(key, "oll");
    Seq m; r->fin->parity(r->fin->ctx, oll ? 0 : 1, &m, r->cols);
    stage_add(st, oll ? "Parity: one edge flipped (only on a 4×4): the flip fix" : "Parity: two edges swapped (only on a 4×4): the swap fix", &m, "");
    return true;
}
bool cfop_finish(const char *cols3, Stages *out, const Finish4 *f)
{
    CRun *c = malloc(sizeof *c); Cube c3; cube_init(&c3, 3); cinit(c, &c3, out);
    memcpy(c->r.cols, cols3, (size_t)c->r.N); c->r.fin = f;
    bool ok = !setjmp(c->r.fail);
    if (ok) {
        rdo(&c->r, stage(&c->r, CTEXTS, "over"), "Turn it over: white underneath", "x2", NULL);
        cf2l(c);
        clast(c, "oll", &CFOP_OLL, p_oll, yau_mend, NULL);
        clast(c, "pll", &CFOP_PLL, p_pll, yau_mend, NULL);
    }
    free(c);
    return ok;
}
