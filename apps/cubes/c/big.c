/* Cube school: the 4x4's and 5x5's beginner methods (solve4.py, solve5.py), reduction to a 3x3. See big.h. */
#include "big.h"
#include "methods.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- a cube's slots (every sticker place) */
#define PERM_NAME 40
#define NPERM 256
struct Big {
    const BigTables *T; int n, N, K;
    int8_t p[MAXS][3], nv[MAXS][3];                    /* (the slots: a fresh cube's stickers, in order) */
    uint8_t inv[24][MAXS], first[MAXS], kind[MAXS];
    int16_t index[9 * 9 * 9 * 6];                     /* (position and normal -> slot) */
    int face_slots[6][9], nface[6];                    /* each face's centre pieces' slots */
    int face_all[6][25], nall[6];
    char (*perm_name)[PERM_NAME]; uint8_t (*perm)[MAXS]; int nperm;
};
enum { CENTRE, WING, CORNER, FIXED, MIDGE };
static Big B2, B3, B4, B5;

static int slot_of(const Big *b, const int8_t p[3], const int8_t nv[3])
{
    int f = face_index(normal_face(nv));
    return b->index[(((p[0] + 4) * 9 + p[1] + 4) * 9 + p[2] + 4) * 6 + f];
}
static int slot3(const Big *b, int x, int y, int z, const int8_t nv[3]) { int8_t p[3] = { (int8_t)x, (int8_t)y, (int8_t)z }; return slot_of(b, p, nv); }
Big *big_init(int n)
{
    Big *b = n == 2 ? &B2 : n == 3 ? &B3 : n == 4 ? &B4 : &B5;
    if (b->N) return b;
    b->T = n == 4 ? &T4 : n == 5 ? &T5 : NULL; b->n = n; b->K = n - 1;
    Cube c; cube_init(&c, n); b->N = c.ns;
    memset(b->index, -1, sizeof b->index);
    for (int i = 0; i < c.ns; i++) {
        memcpy(b->p[i], c.s[i].p, 3); memcpy(b->nv[i], c.s[i].nv, 3);
        b->index[(((c.s[i].p[0] + 4) * 9 + c.s[i].p[1] + 4) * 9 + c.s[i].p[2] + 4) * 6 + face_index(c.s[i].f)] = (int16_t)i;
    }
    if (b->T) for (int r = 0; r < 24; r++) for (int i = 0; i < b->N; i++) b->inv[r][b->T->g[r * b->N + i]] = (uint8_t)i;
    for (int i = 0; i < b->N; i++) {
        int ones = 0, zeros = 0;
        for (int a = 0; a < 3; a++) { ones += abs(b->p[i][a]) == b->K; zeros += b->p[i][a] == 0; }
        if (n == 4) b->kind[i] = ones == 1 ? CENTRE : ones == 2 ? WING : CORNER;
        else b->kind[i] = ones == 1 ? (zeros == 2 ? FIXED : CENTRE) : ones == 2 ? (zeros ? MIDGE : WING) : CORNER;
        int f = i; for (int j = 0; j < i; j++) if (!memcmp(b->p[j], b->p[i], 3)) { f = j; break; }
        b->first[i] = (uint8_t)f;
        int fc = face_index(normal_face(b->nv[i]));
        b->face_all[fc][b->nall[fc]++] = i;
        if (b->kind[i] == CENTRE) b->face_slots[fc][b->nface[fc]++] = i;
    }
    b->perm = malloc(sizeof *b->perm * NPERM); b->perm_name = malloc(sizeof *b->perm_name * NPERM);
    return b;
}
/* new[j] = old[P[j]] over the slots, for a turn or a sequence of them (made once) */
const uint8_t *big_perm(Big *b, const char *m)
{
    for (int i = 0; i < b->nperm; i++) if (!strcmp(b->perm_name[i], m)) return b->perm[i];
    if (b->nperm == NPERM || strlen(m) >= PERM_NAME) { fprintf(stderr, "cubes: too many turns\n"); abort(); }
    Cube c; cube_init(&c, b->n);
    for (int i = 0; i < c.ns; i++) c.s[i].f = (char)i;
    Seq q; q.n = 0; seq_split(&q, m);
    for (int k = 0; k < q.n; k++) {
        Move mv; if (!cube_move(&c, q.m[k], &mv)) { fprintf(stderr, "cubes: can't read %s\n", q.m[k]); abort(); }
        cube_apply_move(&c, &mv);
    }
    uint8_t *P = b->perm[b->nperm];
    for (int i = 0; i < c.ns; i++) P[slot_of(b, c.s[i].p, c.s[i].nv)] = (uint8_t)c.s[i].f;
    snprintf(b->perm_name[b->nperm], PERM_NAME, "%s", m);
    return b->perm[b->nperm++];
}
#define perm big_perm
int big_nslots(const Big *b) { return b->N; }
int big_slot(const Big *b, const int8_t p[3], const int8_t nv[3]) { return slot_of(b, p, nv); }
const int8_t *big_pos(const Big *b, int i) { return b->p[i]; }
const int8_t *big_normal(const Big *b, int i) { return b->nv[i]; }
void big_colours(const Big *b, const Cube *c, char *out) { for (int i = 0; i < c->ns; i++) out[slot_of(b, c->s[i].p, c->s[i].nv)] = c->s[i].f; }
void big_turned(Big *b, const char *cols, const Seq *s, char *out)
{
    char t[MAXS]; memcpy(out, cols, (size_t)b->N);
    for (int i = 0; i < s->n; i++) { const uint8_t *P = perm(b, s->m[i]); for (int j = 0; j < b->N; j++) t[j] = out[P[j]]; memcpy(out, t, (size_t)b->N); }
}
static const char *rename_move(const Big *b, int r, const char *m)
{
    for (const char *const *mm = b->T->mm[r]; *mm; mm += 2) if (!strcmp(mm[0], m)) return mm[1];
    fprintf(stderr, "cubes: no renaming for %s\n", m); abort();
}
#define turned big_turned
static void translate(const Big *b, const char *alg, int r, Seq *out)
{
    Seq w; w.n = 0; seq_split(&w, alg); out->n = 0;
    for (int i = 0; i < w.n; i++) seq_push(out, rename_move(b, r, w.m[i]));
}
/* "the sticker at a goes to b": each entry's c (where b's piece goes), its length, the algorithm and its renaming */
typedef struct { int c, len, r; const char *alg; } Found;
static int lookup(const Big *b, bool wing, int a, int bb, Found *out)
{
    int r = b->T->canon[a][0], a0 = b->T->canon[a][1], key = b->inv[r][bb], n = 0;
    const TabKey *keys = wing ? b->T->wing_keys : b->T->centre_keys; int nk = wing ? b->T->nwing : b->T->ncentre;
    const TabEntry *ents = wing ? b->T->wing : b->T->centre;
    const uint8_t *g = b->T->g + r * b->N;
    for (int i = 0; i < nk; i++) {
        if (keys[i].a0 != a0 || keys[i].b != key) continue;
        for (int j = 0; j < keys[i].n; j++) {
            const TabEntry *e = &ents[keys[i].first + j];
            int c = wing ? b->first[g[e->c]] : g[e->c], len = 1;
            for (const char *q = e->alg; *q; q++) len += *q == ' ';
            out[n++] = (Found){ c, len, r, e->alg };
        }
        break;
    }
    return n;
}

/* ---------------------------------------------------------------- the solver: a 3x3 view, and the big cube's colours by slot */
typedef struct { Big *b; char cols[MAXS]; } BigState;
static BigState *state(Solver *s) { return s->ext; }
static void on_moves(Solver *s, const Seq *m) { BigState *st = state(s); char t[MAXS]; turned(st->b, st->cols, m, t); memcpy(st->cols, t, (size_t)st->b->N); }
static void to3(Solver *s)
{
    BigState *st = state(s); Big *b = st->b;
    Cube c; cube_init(&c, 3);
    for (int i = 0; i < c.ns; i++) {
        int8_t p[3];
        for (int a = 0; a < 3; a++) p[a] = b->n == 4 ? (int8_t)(c.s[i].p[a] == 2 ? 3 : c.s[i].p[a] == -2 ? -3 : 1) : (int8_t)(2 * c.s[i].p[a]);
        c.s[i].f = st->cols[slot_of(b, p, c.s[i].nv)];
    }
    s->c = c; s->k = c.k2;
}
static const char *FACE_WORDS[6] = { "top", "bottom", "front", "back", "right", "left" };
static const char SINGLE_F[] = "RLUDFBrludfb";
static const char *QS[3] = { "", "'", "2" };

static void centre_face(Solver *s, Stage *st, char face, char colour, bool *locked, int tries)
{
    BigState *bs = state(s); Big *b = bs->b; int fi = face_index(face);
    const int *fs = b->face_slots[fi]; int nf = b->nface[fi];
    for (int it = 0; it < tries; it++) {
        const char *cols = bs->cols;
        bool done[MAXS] = { false }, keep[MAXS]; int here = 0, todo[9], nt = 0;
        for (int i = 0; i < nf; i++) { if (cols[fs[i]] == colour) { done[fs[i]] = true; here++; } else todo[nt++] = fs[i]; }
        if (!nt) break;
        for (int i = 0; i < b->N; i++) keep[i] = locked[i] || done[i];
        int best_n = -1; Seq best; best.n = 0;
        for (int fq = 0; fq < 36 && best_n < 0; fq++) {
            char m[MOVE_LEN]; snprintf(m, sizeof m, "%c%s", SINGLE_F[fq / 3], QS[fq % 3]);
            const uint8_t *P = perm(b, m); bool ok = true; int cnt = 0;
            for (int j = 0; j < b->N && ok; j++) { char nw = cols[P[j]]; if (locked[j] && nw != cols[j]) ok = false; if (done[j] && nw != colour) ok = false; }
            if (!ok) continue;
            for (int i = 0; i < nf; i++) cnt += cols[P[fs[i]]] == colour;
            if (cnt > here) { best_n = 1; seq_push(&best, m); }
        }
        if (best_n < 0) {
            Found f[64];
            for (int t = 0; t < nt; t++) for (int a = 0; a < b->N; a++) {
                if (b->kind[a] != CENTRE || cols[a] != colour || keep[a]) continue;
                int n = lookup(b, false, a, todo[t], f);
                for (int i = 0; i < n; i++) {
                    if (keep[f[i].c]) continue;
                    if (best_n < 0 || f[i].len < best_n) { best_n = f[i].len; translate(b, f[i].alg, f[i].r, &best); }
                }
            }
        }
        if (best_n < 0) { char w[64]; snprintf(w, sizeof w, "no way to the %s centre", colour_name(colour)); solver_fail(s, w); }
        char cap[128]; snprintf(cap, sizeof cap, "A %s piece into the %s: %s", colour_name(colour), FACE_WORDS[fi], best_n == 1 ? "one turn" : "set up, swap three, undo");
        solver_do_seq(s, st, cap, &best, NULL);
    }
    for (int i = 0; i < nf; i++) if (bs->cols[fs[i]] != colour) solver_fail(s, "a centre didn't finish");
    for (int i = 0; i < nf; i++) locked[fs[i]] = true;
}
static void centres(Solver *s, int tries)
{
    bool locked[MAXS] = { false };
    Stage *st = solver_stage(s, "centre_u"); centre_face(s, st, 'U', 'U', locked, tries);
    st = solver_stage(s, "centre_d"); centre_face(s, st, 'D', 'D', locked, tries);
    st = solver_stage(s, "centre_s");
    for (int i = 0; i < 4; i++) centre_face(s, st, "FRBL"[i], "FRBL"[i], locked, tries);
}
static bool all_one_colour(Solver *s)
{
    BigState *bs = state(s); Big *b = bs->b;
    for (int f = 0; f < 6; f++) for (int i = 1; i < b->nall[f]; i++) if (bs->cols[b->face_all[f][i]] != bs->cols[b->face_all[f][0]]) return false;
    return true;
}
static void run_3x3(Solver *s, const char *name)
{
    to3(s); s->live = true;
    solver_cross(s); solver_corners(s, NULL); solver_middle(s); solver_ycross(s); solver_yedges(s); solver_ycorners(s, false); solver_twist(s);
    if (!all_one_colour(s)) { char w[48]; snprintf(w, sizeof w, "%s: not solved", name); solver_fail(s, w); }
}
static void start(Solver *s, BigState *bs, const Cube *mixed, Stages *out, int n)
{
    Cube c3; cube_init(&c3, 3);
    solver_init(s, &c3, out);
    bs->b = big_init(n);
    for (int i = 0; i < mixed->ns; i++) bs->cols[slot_of(bs->b, mixed->s[i].p, mixed->s[i].nv)] = mixed->s[i].f;
    s->ext = bs; s->live = false; s->on_moves = on_moves;
}
static bool edges_matching4(const Cube *c)
{
    static const char S[] = "FRBL"; int n = 0;
    for (int i = 0; i < 4; i++) { const int8_t *nv = FACE_NORMAL[face_index(S[i])]; n += cube_colour_at3(c, nv[0] * 2, 2, nv[2] * 2, nv[0], nv[1], nv[2]) == cube_centre(c, S[i]); }
    return n == 4;
}
static bool top_edges_ok_(Solver *s) { return edges_matching4(&s->c); }
static const char *L2E[9] = { "d R F' U R' F d'", "d' R F' U R' F d", "u' R U R' F R' F' R u", "u R U R' F R' F' R u'",
                              "d F' R U' R' F d'", "d' F' R U' R' F d", "d R L' U2 R' L d'", "d' R L' U2 R' L d", "d2 R L' U2 R' L d2" };
static void setup(int i, Seq *S, Seq *Si)                 /* SETUPS[i]: none, then each outer turn */
{
    S->n = Si->n = 0;
    if (!i) return;
    char m[MOVE_LEN], inv[MOVE_LEN]; snprintf(m, sizeof m, "%c%s", "RLUDFB"[(i - 1) / 3], QS[(i - 1) % 3]);
    seq_push(S, m); move_invert(m, inv); seq_push(Si, inv);
}

/* ---------------------------------------------------------------- the 4x4 */
static const StageText TEXTS4[] = {
    { "centre_u", "White centre",
      "A 4×4 has no fixed centres: build them first. Bring the four white centre pieces to the "
      "top, a few at a time: a turn or two, or set up, swap three pieces, undo." },
    { "centre_d", "Yellow centre", "Opposite white: the four yellow pieces to the bottom, without disturbing the white ones." },
    { "centre_s", "Side centres",
      "Green in front, then red to its right, blue at the back and orange on the left: the order "
      "they have on a solved cube." },
    { "edges", "Pair the edges",
      "Each edge is two pieces: bring every piece next to its twin, three at a time. The swaps leave "
      "the centres alone." },
    { "cross", "White cross",
      "Now it's a 3×3: turn only the outer layers. Hold white on top and bring each white edge up "
      "beside the white centre." },
    { NULL, NULL, NULL },
};
#define OLL_PARITY "r2 B2 U2 l U2 r' U2 r U2 F2 r F2 l' B2 r2"
#define PLL_PARITY "r2 U2 r2 Uw2 r2 u2"
typedef struct { int8_t p[2][3]; } Edge4;
static Edge4 edges4[12]; static int nedges4;
static void edges4_init(Big *b)
{
    if (nedges4) return;
    for (int i = 0; i < b->N; i++) {
        if (b->kind[i] != WING || b->first[i] != i) continue;
        int8_t e[3]; for (int a = 0; a < 3; a++) e[a] = abs(b->p[i][a]) == 1 ? 0 : b->p[i][a];
        int j = 0;
        for (; j < nedges4; j++) {
            int8_t f[3]; for (int a = 0; a < 3; a++) f[a] = abs(edges4[j].p[0][a]) == 1 ? 0 : edges4[j].p[0][a];
            if (!memcmp(e, f, 3)) break;
        }
        if (j == nedges4) { memcpy(edges4[nedges4].p[0], b->p[i], 3); nedges4++; } else memcpy(edges4[j].p[1], b->p[i], 3);
    }
}
/* a wing's stickers: (normal, colour), in slot order */
static int wings(const Big *b, const char *cols, const int8_t p[3], int slots[2])
{
    int n = 0;
    for (int i = 0; i < b->N && n < 2; i++) if (!memcmp(b->p[i], p, 3)) slots[n++] = i;
    (void)cols; return n;
}
static bool paired4(const Big *b, const char *cols, int e)
{
    int s1[2], s2[2]; wings(b, cols, edges4[e].p[0], s1); wings(b, cols, edges4[e].p[1], s2);
    for (int i = 0; i < 2; i++) {
        int j = !memcmp(b->nv[s1[i]], b->nv[s2[0]], 3) ? 0 : 1;
        if (cols[s1[i]] != cols[s2[j]]) return false;
    }
    return true;
}
static int paired_count4(const Big *b, const char *cols) { int n = 0; for (int e = 0; e < nedges4; e++) n += paired4(b, cols, e); return n; }
static bool centres_done(const Big *b, const char *cols)
{
    for (int f = 0; f < 6; f++) for (int i = 0; i < b->nface[f]; i++) if (cols[b->face_slots[f][i]] != FACES[f]) return false;
    return true;
}
static void last_two4(Solver *s, Seq *out)
{
    BigState *bs = state(s); Big *b = bs->b;
    int here = paired_count4(b, bs->cols);
    for (int si = 0; si < 19; si++) {
        Seq S, Si; setup(si, &S, &Si);
        char c0[MAXS], c[MAXS]; turned(b, bs->cols, &S, c0);
        for (int l = 0; l < 9; l++) for (int r = 0; r < 24; r++) {
            Seq alg; translate(b, L2E[l], r, &alg);
            turned(b, c0, &alg, c);
            if (paired_count4(b, c) > here && centres_done(b, c)) {
                out->n = 0; seq_cat(out, &S); seq_cat(out, &alg); seq_cat(out, &Si); seq_simplify(out);
                return;
            }
        }
    }
    solver_fail(s, "solve4: last two edges");
}
static void pair_edges4(Solver *s, void (*last_two)(Solver *, Seq *), const char *l2e_caption)
{
    BigState *bs = state(s); Big *b = bs->b;
    Stage *st = solver_stage(s, "edges");
    edges4_init(b);
    for (int it = 0; it < 30; it++) {
        int todo[12], nt = 0;
        for (int e = 0; e < nedges4; e++) if (!paired4(b, bs->cols, e)) todo[nt++] = e;
        if (!nt) break;
        bool locked[MAXS] = { false };
        for (int e = 0; e < nedges4; e++) if (paired4(b, bs->cols, e))
            for (int k = 0; k < 2; k++) { int sl[2]; wings(b, bs->cols, edges4[e].p[k], sl); locked[b->first[sl[0]]] = locked[b->first[sl[1]]] = true; }
        int best_n = -1; Seq best; best.n = 0; char bx = 0, by = 0;
        for (int t = 0; t < nt; t++) {
            int e = todo[t];
            for (int w = 0; w < 2; w++) {
                const int8_t *keep = edges4[e].p[w], *other = edges4[e].p[1 - w];
                int ks[2]; wings(b, bs->cols, keep, ks);
                char x = bs->cols[ks[0]], y = bs->cols[ks[1]];
                /* its twin: the other piece with these colours (by_colours: the edges' pieces in order) */
                const int8_t *twin = NULL;
                for (int e2 = 0; e2 < nedges4 && !twin; e2++) for (int k = 0; k < 2 && !twin; k++) {
                    const int8_t *q = edges4[e2].p[k]; if (!memcmp(q, keep, 3)) continue;
                    int qs[2]; wings(b, bs->cols, q, qs);
                    if ((bs->cols[qs[0]] == x && bs->cols[qs[1]] == y) || (bs->cols[qs[0]] == y && bs->cols[qs[1]] == x)) twin = q;
                }
                if (!twin) continue;
                int ts[2]; wings(b, bs->cols, twin, ts);
                int a = bs->cols[ts[0]] == x ? ts[0] : ts[1];
                int bb = slot_of(b, other, b->nv[ks[0]]);
                Found f[64]; int n = lookup(b, true, a, bb, f);
                for (int i = 0; i < n; i++) {
                    if (locked[f[i].c] || f[i].c == b->first[ks[0]]) continue;
                    if (best_n < 0 || f[i].len < best_n) { best_n = f[i].len; translate(b, f[i].alg, f[i].r, &best); bx = x; by = y; }
                }
            }
        }
        if (best_n < 0) {
            Seq alg; last_two(s, &alg);
            solver_do_seq(s, st, l2e_caption, &alg, NULL);
            continue;
        }
        char cap[128]; snprintf(cap, sizeof cap, "Pair the %s-%s edge: set up, swap three, undo", colour_name(bx), colour_name(by));
        solver_do_seq(s, st, cap, &best, NULL);
    }
    for (int e = 0; e < nedges4; e++) if (!paired4(b, bs->cols, e)) solver_fail(s, "solve4: edges");
}
static void oll_parity4(Solver *s, Stage *st)
{
    static const char *U4[4] = { "", "U", "U2", "U'" };
    const char *u = U4[3];
    for (int i = 0; i < 4; i++) { Cube t = s->c; if (*U4[i]) cube_apply(&t, U4[i]); u = U4[i]; if (cube_colour_at3(&t, 0, 2, 2, 0, 1, 0) != 'D') break; }
    if (*u) solver_do(s, st, "Turn the top: a flipped edge in front", u, NULL);
    s->live = false;
    solver_do(s, st, "Parity: one edge flipped (only on a 4×4): the flip fix", OLL_PARITY, NULL);
    to3(s); s->live = true;
}
static bool top_parity_ok4(Solver *s)
{
    static const char S[] = "FRBL";
    int k = s->k, home[4];
    for (int i = 0; i < 4; i++) {
        const int8_t *nv = FACE_NORMAL[face_index(S[i])];
        char side = cube_colour_at3(&s->c, nv[0] * k, k, nv[2] * k, nv[0], nv[1], nv[2]);
        home[i] = -1;
        for (int j = 0; j < 4 && home[i] < 0; j++) if (cube_centre(&s->c, S[j]) == side) home[i] = j;
        if (home[i] < 0) solver_fail(s, "solve4: an edge with no home");
    }
    bool seen[4] = { false }; int swaps = 0;
    for (int i = 0; i < 4; i++) { int n = 0, p = i; while (!seen[p]) { seen[p] = true; p = home[p]; n++; } if (n) swaps += n - 1; }
    return (swaps % 2 == 0) == solver_corners_even(s, &s->c);
}
static void pll_parity4(Solver *s, Stage *st)
{
    s->live = false;
    solver_do(s, st, "Parity: two edges swapped (only on a 4×4): the swap fix", PLL_PARITY, NULL);
    to3(s); s->live = true;
}
bool solve4(const Cube *mixed, Stages *out)
{
    Solver *s = malloc(sizeof *s); BigState *bs = malloc(sizeof *bs);
    start(s, bs, mixed, out, 4);
    s->texts = TEXTS4; s->top_edges_ok = top_edges_ok_;
    s->oll_parity = oll_parity4; s->top_parity_ok = top_parity_ok4; s->pll_parity = pll_parity4;
    bool ok = !setjmp(s->fail);
    if (ok) { centres(s, 12); pair_edges4(s, last_two4, "The last two edges: slice, swap them over, slice back"); run_3x3(s, "solve4"); }
    free(bs); free(s);
    return ok;
}

/* ---------------------------------------------------------------- the 5x5 */
static const StageText TEXTS5[] = {
    { "centre_u", "White centre",
      "A 5×5's middle stickers never move: they say each face's colour. Round the white one, bring "
      "up the eight white pieces: a turn or two, or set up, swap three pieces, undo." },
    { "centre_d", "Yellow centre", "Opposite white: the eight yellow pieces round the yellow middle, keeping the white ones." },
    { "centre_s", "Side centres", "Then green, red, blue and orange round the sides, the same way." },
    { "edges", "Pair the edges",
      "Each edge is three pieces: a middle one that stays put and two wings. Bring each wing next to "
      "its middle piece, three at a time, without touching the centres." },
    { "cross", "White cross",
      "Now it's a 3×3: turn only the outer layers. Hold white on top and bring each white edge up "
      "beside the white centre." },
    { NULL, NULL, NULL },
};
#define PARITY5 "r2 B2 U2 l U2 r' U2 r U2 F2 r F2 l' B2 r2"
typedef struct { int8_t p[3]; int s[2], m[2], first; } Wing5;     /* a wing: its two slots, its midge's, its first slot */
static Wing5 wings5[24]; static int nwings5;
static int cchk[48][2], ncchk;
static void wings5_init(Big *b)
{
    if (nwings5) return;
    int8_t mids[12][3]; int nm = 0, members[12][2], nmem[12] = { 0 };
    for (int i = 0; i < b->N; i++) {
        if (b->kind[i] != WING) continue;
        int8_t e[3]; for (int a = 0; a < 3; a++) e[a] = abs(b->p[i][a]) == 2 ? 0 : b->p[i][a];
        int j = 0; while (j < nm && memcmp(mids[j], e, 3)) j++;
        if (j == nm) { memcpy(mids[nm], e, 3); nm++; }
        bool have = false;
        for (int k = 0; k < nmem[j]; k++) if (!memcmp(b->p[members[j][k]], b->p[i], 3)) have = true;
        if (!have) members[j][nmem[j]++] = i;
    }
    for (int j = 0; j < nm; j++) for (int k = 0; k < nmem[j]; k++) {
        Wing5 *w = &wings5[nwings5++]; int i = members[j][k];
        memcpy(w->p, b->p[i], 3);
        int n = 0; for (int q = 0; q < b->N && n < 2; q++) if (!memcmp(b->p[q], w->p, 3)) w->s[n++] = q;
        for (int a = 0; a < 2; a++) w->m[a] = slot_of(b, mids[j], b->nv[w->s[a]]);
        w->first = b->first[w->s[0]];
    }
    for (int f = 0; f < 6; f++) {
        const int8_t *nv = FACE_NORMAL[f];
        int fixed = slot3(b, 4 * nv[0], 4 * nv[1], 4 * nv[2], nv);
        for (int i = 0; i < b->nface[f]; i++) { cchk[ncchk][0] = b->face_slots[f][i]; cchk[ncchk][1] = fixed; ncchk++; }
    }
}
static bool wing_ok5(const char *cols, const Wing5 *w) { return cols[w->s[0]] == cols[w->m[0]] && cols[w->s[1]] == cols[w->m[1]]; }
static int wings_ok5(const char *cols, const uint8_t *Q)
{
    int n = 0;
    for (int i = 0; i < nwings5; i++) {
        const Wing5 *w = &wings5[i];
        if (!Q) n += wing_ok5(cols, w);
        else n += cols[Q[w->s[0]]] == cols[Q[w->m[0]]] && cols[Q[w->s[1]]] == cols[Q[w->m[1]]];
    }
    return n;
}
static bool centres_ok5(const char *cols, const uint8_t *Q)
{
    for (int i = 0; i < ncchk; i++) { int b = cchk[i][0], f = cchk[i][1]; if ((Q ? cols[Q[b]] : cols[b]) != (Q ? cols[Q[f]] : cols[f])) return false; }
    return true;
}
/* the shortest 3-cycle that puts a wing by its edge's middle and moves no wing that's right */
static bool cycle5(Big *b, const char *cols, int *best_n, Seq *best, char *bx, char *by)
{
    bool locked[MAXS] = { false };
    for (int i = 0; i < nwings5; i++) if (wing_ok5(cols, &wings5[i])) locked[wings5[i].first] = true;
    *best_n = -1;
    for (int i = 0; i < nwings5; i++) {
        const Wing5 *p = &wings5[i]; if (wing_ok5(cols, p)) continue;
        char x = cols[p->m[0]], y = cols[p->m[1]]; int bb = p->s[0];
        for (int j = 0; j < nwings5; j++) {
            const Wing5 *q = &wings5[j];
            if (locked[q->first] || j == i) continue;
            for (int na = 0; na < 2; na++) {
                int a = q->s[na], other = q->s[1 - na];
                if (cols[a] != x || cols[other] != y) continue;
                Found f[64]; int n = lookup(b, true, a, bb, f);
                for (int k = 0; k < n; k++) {
                    if (locked[f[k].c]) continue;
                    if (*best_n < 0 || f[k].len < *best_n) { *best_n = f[k].len; translate(b, f[k].alg, f[k].r, best); *bx = x; *by = y; }
                }
            }
        }
    }
    return *best_n >= 0;
}
/* base held each of the 24 ways (the same turns only once), with one permutation for them all */
typedef struct { Seq alg; uint8_t P[MAXS]; } Held;
static int algs5(Big *b, const char *base, Held *out)
{
    int n = 0;
    for (int r = 0; r < 24; r++) {
        Seq a; translate(b, base, r, &a);
        bool seen = false;
        for (int i = 0; i < n && !seen; i++) {
            if (out[i].alg.n != a.n) continue;
            bool same = true; for (int k = 0; k < a.n && same; k++) same = !strcmp(out[i].alg.m[k], a.m[k]);
            seen = same;
        }
        if (seen) continue;
        out[n].alg = a;
        uint8_t P[MAXS], T[MAXS]; for (int i = 0; i < b->N; i++) P[i] = (uint8_t)i;
        for (int k = 0; k < a.n; k++) { const uint8_t *Q = perm(b, a.m[k]); for (int i = 0; i < b->N; i++) T[i] = P[Q[i]]; memcpy(P, T, (size_t)b->N); }
        memcpy(out[n].P, P, (size_t)b->N);
        n++;
    }
    return n;
}
typedef struct { int negk, slen, si, ai; } Cand;
static void last_edges5(Solver *s, Seq *out, const char **what)
{
    BigState *bs = state(s); Big *b = bs->b;
    int here = wings_ok5(bs->cols, NULL);
    static Held *held; static int nheld[9], npar; static Held *par;
    if (!held) {
        held = malloc(sizeof *held * 24 * 9); par = malloc(sizeof *par * 24);
        for (int l = 0; l < 9; l++) nheld[l] = algs5(b, L2E[l], held + 24 * l);
        npar = algs5(b, PARITY5, par);
    }
    for (int si = 0; si < 19; si++) {
        Seq S, Si; setup(si, &S, &Si);
        char c0[MAXS]; turned(b, bs->cols, &S, c0);
        for (int l = 0; l < 9; l++) for (int k = 0; k < nheld[l]; k++) {
            const Held *h = &held[24 * l + k];
            if (wings_ok5(c0, h->P) > here && centres_ok5(c0, h->P)) {
                out->n = 0; seq_cat(out, &S); seq_cat(out, &h->alg); seq_cat(out, &Si); seq_simplify(out);
                *what = "The last edges: slice, swap them over, slice back";
                return;
            }
        }
    }
    Cand *cands = malloc(sizeof *cands * 19 * 24); int nc = 0;
    for (int si = 0; si < 19; si++) {
        Seq S, Si; setup(si, &S, &Si);
        char c0[MAXS]; turned(b, bs->cols, &S, c0);
        for (int k = 0; k < npar; k++) if (centres_ok5(c0, par[k].P)) cands[nc++] = (Cand){ -wings_ok5(c0, par[k].P), S.n, si, k };
    }
    for (int i = 1; i < nc; i++) for (int j = i; j > 0; j--) {          /* (stable, by (negk, len(S))) */
        Cand *a = &cands[j - 1], *c = &cands[j];
        if (a->negk < c->negk || (a->negk == c->negk && a->slen <= c->slen)) break;
        Cand t = *a; *a = *c; *c = t;
    }
    for (int i = 0; i < nc; i++) {
        Seq S, Si; setup(cands[i].si, &S, &Si);
        char c0[MAXS], c1[MAXS], c2[MAXS]; turned(b, bs->cols, &S, c0);
        const Held *h = &par[cands[i].ai];
        for (int j = 0; j < b->N; j++) c1[j] = c0[h->P[j]];
        turned(b, c1, &Si, c2);
        int bn; Seq bs2; char x, y;
        if (cands[i].negk == -24 || cycle5(b, c2, &bn, &bs2, &x, &y)) {
            out->n = 0; seq_cat(out, &S); seq_cat(out, &h->alg); seq_cat(out, &Si); seq_simplify(out);
            *what = "Parity: two wings swapped (only on big cubes): the fix, then on as before";
            free(cands); return;
        }
    }
    free(cands);
    solver_fail(s, "solve5: last edges");
}
static void edges5(Solver *s)
{
    BigState *bs = state(s); Big *b = bs->b;
    Stage *st = solver_stage(s, "edges");
    wings5_init(b);
    for (int it = 0; it < 60; it++) {
        if (wings_ok5(bs->cols, NULL) == 24) break;
        int bn; Seq best; char x, y;
        if (!cycle5(b, bs->cols, &bn, &best, &x, &y)) {
            Seq alg; const char *what = ""; last_edges5(s, &alg, &what);
            solver_do_seq(s, st, what, &alg, NULL);
            continue;
        }
        char cap[128]; snprintf(cap, sizeof cap, "A %s-%s wing to its edge: set up, swap three, undo", colour_name(x), colour_name(y));
        solver_do_seq(s, st, cap, &best, NULL);
    }
    if (wings_ok5(bs->cols, NULL) != 24) solver_fail(s, "solve5: edges");
}
bool solve5(const Cube *mixed, Stages *out)
{
    Solver *s = malloc(sizeof *s); BigState *bs = malloc(sizeof *bs);
    start(s, bs, mixed, out, 5);
    s->texts = TEXTS5; s->top_edges_ok = top_edges_ok_;
    bool ok = !setjmp(s->fail);
    if (ok) { centres(s, 24); edges5(s); run_3x3(s, "solve5"); }
    free(bs); free(s);
    return ok;
}

/* ---------------------------------------------------------------- Yau (yau.py): the 4x4 with the cross built during reduction */
static const StageText YTEXTS[] = {
    { "yc2", "White & yellow centres", "Yau, the speedcubers' 4×4 method. First the white centre on top and "
      "yellow opposite it. The cross comes next, before the other centres." },
    { "ycross3", "Three cross edges", "Pair three of the white edges, each with its twin, then put them round "
      "the white centre. Only outer turns to place them: they keep the centres." },
    { "yc4", "The other centres", "Green, red, blue, orange: each between its cross edge's colour and the "
      "yellow, without disturbing those three edges." },
    { "ycross4", "Last cross edge", "Pair the last white edge and put it in: the white cross is done." },
    { "edges", "The other edges", "The eight edges left, each piece paired with its twin, three at a time, "
      "keeping the centres and the cross." },
    { NULL, NULL, NULL },
};
static int pos3[MAXS];                                       /* a 3x3 edge sticker's slot -> its EDGE_SLOTS number */
static uint8_t *cross3[4];                                   /* yau_cross.bin: three white edges' distances, a table each left out */
static const char *OUTER[18] = { "U", "U'", "U2", "D", "D'", "D2", "F", "F'", "F2", "B", "B'", "B2", "R", "R'", "R2", "L", "L'", "L2" };
static uint8_t where3[18][24];
static void yau_tables(void)
{
    if (cross3[0]) return;
    Big *b3 = big_init(3);
    memset(pos3, -1, sizeof pos3);
    for (int k = 0; k < 24; k++) pos3[CFOP_EDGE_SLOTS[k]] = k;
    for (int m = 0; m < 18; m++) {
        const uint8_t *P = big_perm(b3, OUTER[m]); uint8_t w[MAXS];
        for (int j = 0; j < big_nslots(b3); j++) w[P[j]] = (uint8_t)j;
        for (int k = 0; k < 24; k++) where3[m][k] = (uint8_t)pos3[w[CFOP_EDGE_SLOTS[k]]];
    }
    int goal[4];
    for (int i = 0; i < 4; i++) { const int8_t *nv = FACE_NORMAL[face_index("FRBL"[i])]; static const int8_t up[3] = { 0, 1, 0 };
        int8_t p[3] = { (int8_t)(nv[0] * 2), 2, (int8_t)(nv[2] * 2) }; goal[i] = pos3[big_slot(b3, p, up)]; }
    for (int leave = 0; leave < 4; leave++) {
        int g[3], n = 0; for (int i = 0; i < 4; i++) if (i != leave) g[n++] = goal[i];
        uint8_t *d = cross3[leave] = malloc(24 * 24 * 24); memset(d, 255, 24 * 24 * 24);
        d[(g[0] * 24 + g[1]) * 24 + g[2]] = 0;
        for (int lv = 0, more = 1; more; lv++) {
            more = 0;
            for (int k = 0; k < 24 * 24 * 24; k++) {
                if (d[k] != lv) continue;
                int t[3] = { k / 576, k / 24 % 24, k % 24 };
                for (int m = 0; m < 18; m++) { int u = (where3[m][t[0]] * 24 + where3[m][t[1]]) * 24 + where3[m][t[2]]; if (d[u] == 255) { d[u] = (uint8_t)(lv + 1); more = 1; } }
            }
        }
    }
}
static int edge_by_key(int x, int z)                         /* the 4x4 edge (of edges4) at the top's (x*3, 3, z*3) */
{
    for (int e = 0; e < nedges4; e++) {
        const int8_t *p = edges4[e].p[0];
        if ((abs(p[0]) == 1 ? 0 : p[0]) == x * 3 && p[1] == 3 && (abs(p[2]) == 1 ? 0 : p[2]) == z * 3) return e;
    }
    return -1;
}
/* {side colour: its white sticker's place (EDGE_SLOTS numbering)} for the paired white edges; -1 not paired */
static void white_edges(Solver *s, int out[4])
{
    BigState *bs = state(s); Big *b = bs->b; Big *b3 = big_init(3);
    for (int i = 0; i < 4; i++) out[i] = -1;
    for (int e = 0; e < nedges4; e++) {
        if (!paired4(b, bs->cols, e)) continue;
        int sl[2]; wings(b, bs->cols, edges4[e].p[0], sl);
        int w = bs->cols[sl[0]] == 'U' ? 0 : bs->cols[sl[1]] == 'U' ? 1 : -1;
        if (w < 0) continue;
        char side = bs->cols[sl[1 - w]];
        const int8_t *q = edges4[e].p[0]; int8_t p3[3];
        for (int a = 0; a < 3; a++) p3[a] = (int8_t)(abs(q[a]) == 1 ? 0 : q[a] > 0 ? 2 : -2);
        const char *f = strchr("FRBL", side);
        if (f) out[f - "FRBL"] = pos3[big_slot(b3, p3, b->nv[sl[w]])];
    }
}
static void pair_white(Solver *s, Stage *st, int need)
{
    BigState *bs = state(s); Big *b = bs->b;
    for (int it = 0; it < 30; it++) {
        bool locked[MAXS] = { false }; int nd = 0;
        for (int e = 0; e < nedges4; e++) {
            int sl[2]; wings(b, bs->cols, edges4[e].p[0], sl);
            if (!paired4(b, bs->cols, e) || (bs->cols[sl[0]] != 'U' && bs->cols[sl[1]] != 'U')) continue;
            nd++;
            for (int k = 0; k < 2; k++) { int w[2]; wings(b, bs->cols, edges4[e].p[k], w); locked[b->first[w[0]]] = locked[b->first[w[1]]] = true; }
        }
        if (nd >= need) return;
        int best_n = -1; Seq best; best.n = 0; char bx = 0, by = 0;
        for (int e = 0; e < nedges4; e++) {
            if (paired4(b, bs->cols, e)) continue;
            for (int w = 0; w < 2; w++) {
                const int8_t *keep = edges4[e].p[w], *other = edges4[e].p[1 - w];
                int ks[2]; wings(b, bs->cols, keep, ks);
                char x = bs->cols[ks[0]], y = bs->cols[ks[1]];
                if (x != 'U' && y != 'U') continue;
                const int8_t *twin = NULL;
                for (int e2 = 0; e2 < nedges4 && !twin; e2++) for (int k = 0; k < 2 && !twin; k++) {
                    const int8_t *q = edges4[e2].p[k]; if (!memcmp(q, keep, 3)) continue;
                    int qs[2]; wings(b, bs->cols, q, qs);
                    if ((bs->cols[qs[0]] == x && bs->cols[qs[1]] == y) || (bs->cols[qs[0]] == y && bs->cols[qs[1]] == x)) twin = q;
                }
                if (!twin) continue;
                int ts[2]; wings(b, bs->cols, twin, ts);
                int a = bs->cols[ts[0]] == x ? ts[0] : ts[1], bb = slot_of(b, other, b->nv[ks[0]]);
                Found f[64]; int n = lookup(b, true, a, bb, f);
                for (int i = 0; i < n; i++) {
                    if (locked[f[i].c] || f[i].c == b->first[ks[0]]) continue;
                    if (best_n < 0 || f[i].len < best_n) { best_n = f[i].len; translate(b, f[i].alg, f[i].r, &best); bx = x; by = y; }
                }
            }
        }
        if (best_n < 0) solver_fail(s, "yau: no way to pair a white edge");
        char side = bx == 'U' ? by : bx, cap[96];
        snprintf(cap, sizeof cap, "Pair the white-%s edge: set up, swap three, undo", colour_name(side));
        solver_do_seq(s, st, cap, &best, NULL);
    }
    solver_fail(s, "yau: white edges");
}
static void place(Solver *s, Stage *st, const int *sides, int ns, const uint8_t *d, const char *caption)
{
    int we[4]; white_edges(s, we);
    int t[4]; for (int i = 0; i < ns; i++) t[i] = we[sides[i]];
    #define IDX(t) (ns == 3 ? ((t)[0] * 24 + (t)[1]) * 24 + (t)[2] : (((t)[0] * 24 + (t)[1]) * 24 + (t)[2]) * 24 + (t)[3])
    int k = d[IDX(t)];
    if (k == 255) solver_fail(s, "yau: cross");
    Seq out; out.n = 0;
    while (k) {
        for (int m = 0; m < 18; m++) {
            int u[4]; for (int i = 0; i < ns; i++) u[i] = where3[m][t[i]];
            if (d[IDX(u)] == k - 1) { seq_push(&out, OUTER[m]); memcpy(t, u, sizeof t); k--; break; }
        }
    }
    #undef IDX
    solver_do_seq(s, st, caption, &out, NULL);
}
static int white_edges_home(Solver *s)
{
    int we[4], n = 0; white_edges(s, we);
    Big *b3 = big_init(3); static const int8_t up[3] = { 0, 1, 0 };
    for (int i = 0; i < 4; i++) {
        const int8_t *nv = FACE_NORMAL[face_index("FRBL"[i])]; int8_t p[3] = { (int8_t)(nv[0] * 2), 2, (int8_t)(nv[2] * 2) };
        n += we[i] >= 0 && we[i] == pos3[big_slot(b3, p, up)];
    }
    return n;
}
/* the last two edges, each holding one of the other's pieces: swap one's two (the flip fix, moving nothing else), then a
   3-cycle among their pieces, set up with an outer turn and undone */
static void yau_last_two(Solver *s, Seq *out)
{
    BigState *bs = state(s); Big *b = bs->b; int N = b->N;
    const char *cols = bs->cols;
    bool loose[MAXS] = { false }; int lo[32], nl = 0;
    for (int e = 0; e < nedges4; e++) if (!paired4(b, cols, e))
        for (int k = 0; k < 2; k++) { int sl[2]; wings(b, cols, edges4[e].p[k], sl); for (int j = 0; j < 2; j++) { loose[sl[j]] = true; lo[nl++] = sl[j]; } }
    typedef struct { bool ch[MAXS]; Seq seq; } Flip;
    Flip *flips = malloc(sizeof *flips * 64); int nf = 0;
    for (int si = 0; si < 19; si++) {
        Seq S, Si; setup(si, &S, &Si);
        for (int r = 0; r < 24; r++) {
            Seq alg; translate(b, OLL_PARITY, r, &alg);
            Seq seq; seq.n = 0; seq_cat(&seq, &S); seq_cat(&seq, &alg); seq_cat(&seq, &Si); seq_simplify(&seq);
            char c[MAXS]; turned(b, cols, &seq, c);
            bool ch[MAXS] = { false }, any = false, inside = true;
            for (int i = 0; i < N; i++) if (c[i] != cols[i]) { ch[i] = any = true; if (!loose[i]) inside = false; }
            if (!any || !inside) continue;
            int j = 0; while (j < nf && memcmp(flips[j].ch, ch, (size_t)N)) j++;
            if (j == nf) { if (nf == 64) continue; memcpy(flips[nf].ch, ch, sizeof ch); flips[nf].seq = seq; nf++; }
            else if (seq.n < flips[j].seq.n) flips[j].seq = seq;
        }
    }
    bool have = false; Seq best; best.n = 0;
    for (int fi = 0; fi < nf; fi++) {
        for (int si = 0; si < 19; si++) {
            Seq S, Si; setup(si, &S, &Si);
            uint8_t inv[MAXS];
            if (si) { const uint8_t *w = perm(b, S.m[0]); for (int j = 0; j < N; j++) inv[w[j]] = (uint8_t)j; }
            for (int ia = 0; ia < nl; ia++) for (int ib = 0; ib < nl; ib++) {
                int a = lo[ia], bb = lo[ib]; if (a == bb) continue;
                int a2 = si ? inv[a] : a, b2 = si ? inv[bb] : bb;
                Found f[64]; int n = lookup(b, true, a2, b2, f);
                for (int i = 0; i < n; i++) {
                    Seq tail; tail.n = 0; seq_cat(&tail, &S);
                    Seq tr; translate(b, f[i].alg, f[i].r, &tr); seq_cat(&tail, &tr); seq_cat(&tail, &Si); seq_simplify(&tail);
                    Seq full = flips[fi].seq; seq_cat(&full, &tail);
                    if (have && full.n >= best.n) continue;
                    char c[MAXS]; turned(b, cols, &full, c);
                    bool same = paired_count4(b, c) == 12;
                    for (int j = 0; j < N && same; j++) if (!loose[j] && c[j] != cols[j]) same = false;
                    if (same) { have = true; best = full; }
                }
            }
        }
    }
    free(flips);
    if (!have) solver_fail(s, "yau: last two edges");
    *out = best;
}
static void yau_moves(void *ctx, Seq *m)                      /* (CFOP's moves, made on the 4x4: a 3x3's wide turn is 3Rw here) */
{
    BigState *bs = ctx; Seq m4; m4.n = 0;
    for (int i = 0; i < m->n; i++) { char t[MOVE_LEN]; if (strchr(m->m[i], 'w')) snprintf(t, sizeof t, "3%s", m->m[i]); else snprintf(t, sizeof t, "%s", m->m[i]); seq_push(&m4, t); }
    char c[MAXS]; turned(bs->b, bs->cols, &m4, c); memcpy(bs->cols, c, (size_t)bs->b->N);
    *m = m4;
}
static void yau_cols3(BigState *bs, char *cols3)
{
    Solver t; t.ext = bs; to3(&t);
    big_colours(big_init(3), &t.c, cols3);
}
static void yau_parity(void *ctx, int which, Seq *m, char *cols3)
{
    BigState *bs = ctx; m->n = 0; seq_split(m, which ? PLL_PARITY : OLL_PARITY);
    char c[MAXS]; turned(bs->b, bs->cols, m, c); memcpy(bs->cols, c, (size_t)bs->b->N);
    yau_cols3(bs, cols3);
}
bool solve_yau(const Cube *mixed, Stages *out)
{
    Solver *s = malloc(sizeof *s); BigState *bs = malloc(sizeof *bs);
    start(s, bs, mixed, out, 4);
    s->texts = YTEXTS;
    yau_tables(); edges4_init(bs->b);
    bool ok = !setjmp(s->fail);
    if (ok) {
        bool locked[MAXS] = { false };
        Stage *st = solver_stage(s, "yc2");
        centre_face(s, st, 'U', 'U', locked, 12); centre_face(s, st, 'D', 'D', locked, 12);
        st = solver_stage(s, "ycross3");
        pair_white(s, st, 3);
        int we[4]; white_edges(s, we);
        int bk = -1, leave = 0, keep[3];
        for (int l = 0; l < 4; l++) {
            int kp[3], n = 0; bool all = true;
            for (int i = 0; i < 4; i++) if (i != l) { kp[n++] = i; all &= we[i] >= 0; }
            if (!all) continue;
            int k = cross3[l][(we[kp[0]] * 24 + we[kp[1]]) * 24 + we[kp[2]]];
            if (bk < 0 || k < bk) { bk = k; leave = l; memcpy(keep, kp, sizeof kp); }
        }
        if (bk < 0) solver_fail(s, "yau: three cross edges");
        char cap[64]; snprintf(cap, sizeof cap, "Put them round the white centre: %d outer turns", bk);
        place(s, st, keep, 3, cross3[leave], cap);
        st = solver_stage(s, "yc4");
        for (int i = 0; i < 3; i++) {                          /* (the cross edges in place: the centres keep them) */
            const int8_t *nv = FACE_NORMAL[face_index("FRBL"[keep[i]])];
            int e = edge_by_key(nv[0], nv[2]);
            for (int k = 0; k < 2; k++) { int sl[2]; wings(bs->b, bs->cols, edges4[e].p[k], sl); locked[sl[0]] = locked[sl[1]] = true; }
        }
        for (int i = 0; i < 4; i++) centre_face(s, st, "FRBL"[i], "FRBL"[i], locked, 12);
        st = solver_stage(s, "ycross4");
        pair_white(s, st, 4);
        static const int ALL4[4] = { 0, 1, 2, 3 };
        place(s, st, ALL4, 4, cfop_cross(), "Put it in: the white cross");
        pair_edges4(s, yau_last_two, "Two edges hold each other's pieces: swap one's two (the flip fix), then swap three");
        if (white_edges_home(s) != 4) solver_fail(s, "yau: the cross came apart");
        char cols3[MAXS]; yau_cols3(bs, cols3);
        Finish4 f = { bs, yau_moves, yau_parity };
        if (!cfop_finish(cols3, out, &f)) solver_fail(s, "yau: CFOP");
        if (!all_one_colour(s)) solver_fail(s, "yau: not solved");
    }
    free(bs); free(s);
    return ok;
}
