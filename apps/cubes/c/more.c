/* Cube school: the Megaminx (megaminx.py), the Face Turning Octahedron (fto.py) and the Square-1 (square1.py), their models
   and methods. See small.h. */
#include "small.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const uint8_t *puz_perm(const PuzPerms *p, const char *name)
{
    for (int i = 0; i < p->n; i++) if (!strcmp(p->names[i], name)) return p->data + i * p->nslots;
    return NULL;
}
static bool permute(uint8_t *c, int n, const PuzPerms *pp, const char *text)
{
    Seq s; s.n = 0; seq_split(&s, text);
    uint8_t t[MGX_NSLOT];
    for (int i = 0; i < s.n; i++) {
        const uint8_t *P = puz_perm(pp, s.m[i]); if (!P) return false;
        for (int k = 0; k < n; k++) t[k] = c[P[k]];
        memcpy(c, t, (size_t)n);
    }
    return true;
}
typedef struct { Stages *out; jmp_buf fail; } Run;
static void fail(Run *r, const char *why) { fprintf(stderr, "cubes: %s\n", why); longjmp(r->fail, 1); }
static int mod(int a, int m) { return ((a % m) + m) % m; }
static int words_in(const char *s) { Seq q; q.n = 0; seq_split(&q, s); return q.n; }
static Stage *add_stage(Stages *out, const StageText *texts, const char *key)
{
    for (const StageText *t = texts; t->key; t++) if (!strcmp(t->key, key)) return stages_add(out, key, t->title, t->body);
    return stages_add(out, key, key, "");
}
/* the same colours (face indices), in any order */
static bool same_set(const uint8_t *a, const uint8_t *b, int n)
{
    int ca[16] = { 0 };
    for (int i = 0; i < n; i++) { ca[a[i]]++; ca[b[i]]--; }
    for (int i = 0; i < 16; i++) if (ca[i]) return false;
    return true;
}

/* ---------------------------------------------------------------- the Megaminx */
void mgx_init(Mgx *p) { memcpy(p->c, MGX_SOLVED, MGX_NSLOT); }
bool mgx_apply(Mgx *p, const char *text) { return permute(p->c, MGX_NSLOT, &MGX_PERMS, text); }
static void msplit(const char *m, char *b, char *s)
{
    int n = (int)strlen(m), k = n;
    while (k && (m[k - 1] == '\'' || m[k - 1] == '2')) k--;
    memcpy(b, m, (size_t)k); b[k] = 0; strcpy(s, m + k);
}
static int amount(const char *s) { return !strcmp(s, "2") ? 2 : !strcmp(s, "2'") ? -2 : !strcmp(s, "'") ? -1 : 1; }
void mgx_simplify(Seq *s)
{
    Seq out; out.n = 0;
    for (int i = 0; i < s->n; i++) {
        char b[MOVE_LEN], sx[MOVE_LEN], b0[MOVE_LEN], s0[MOVE_LEN];
        msplit(s->m[i], b, sx);
        if (out.n) {
            msplit(out.m[out.n - 1], b0, s0);
            if (!strcmp(b0, b)) {
                bool x = !strcmp(b, "x");
                int t = mod(x ? 2 : amount(s0) + amount(sx), x ? 2 : 5);
                out.n--;
                if (t) {
                    static const char *SUF[5] = { "", "", "2", "2'", "'" };
                    char m[MOVE_LEN]; snprintf(m, sizeof m, "%s%s", b, x ? "2" : SUF[t]); seq_push(&out, m);
                }
                continue;
            }
        }
        seq_push(&out, s->m[i]);
    }
    *s = out;
}
static bool mgx_solved(const Mgx *p)
{
    uint8_t seen[12]; memset(seen, 0xff, sizeof seen);
    for (int k = 0; k < MGX_NSLOT; k++) {
        uint8_t f = MGX_SOLVED[k];
        if (seen[f] == 0xff) seen[f] = p->c[k]; else if (seen[f] != p->c[k]) return false;
    }
    return true;
}
static const StageText MSTAGES[] = {
    { "star", "White star", "Hold white on top. Bring the five white edges up round the white centre, each "
      "with its other colour matching the face below it." },
    { "corners", "White corners", "Now the five white corners, between the edges. Turns of faces with "
      "nothing white on them are free; to use one that has, move it out of the way and back." },
    { "over", "Turn it over", "White goes underneath: the rest is built up from it, a layer at a time." },
    { "layer", "Layer %d", "The next ring of pieces up the sides, one at a time. Pieces come up to the "
      "top, where turns are free, then go down into their places." },
    { "eo", "Last face: edges up", "The last face, in four steps. First turn every edge so its top colour "
      "faces up: one algorithm for whichever case it is." },
    { "ep", "Last face: edges", "Put the top edges in their places." },
    { "cp", "Last face: corners", "Put the top corners in their places (twisted, maybe)." },
    { "co", "Last face: twists", "Twist the corners round. Then it's done." },
    { NULL, NULL, NULL },
};
typedef struct { Run r; Mgx c; } MRun;
static void mdo(MRun *m, Stage *st, const char *caption, const char *moves, const char *focus)
{
    Seq s; s.n = 0; seq_split(&s, moves); mgx_simplify(&s);
    for (int i = 0; i < s.n; i++) mgx_apply(&m->c, s.m[i]);
    stage_add(st, caption, &s, focus ? focus : "");
}
static Stage *mstage(MRun *m, const char *key, int n)
{
    const StageText *t = MSTAGES; while (strcmp(t->key, key)) t++;
    if (n < 0) return stages_add(m->r.out, key, t->title, t->body);
    char k[16], title[32]; snprintf(k, sizeof k, "%s%d", key, n); snprintf(title, sizeof title, t->title, n);
    return stages_add(m->r.out, k, title, t->body);
}
static void name_join(char *out, int size, const uint8_t *c, int n, const char *sep)
{
    out[0] = 0;
    for (int i = 0; i < n; i++) { if (i && sep) strncat(out, sep, size - strlen(out) - 1); strncat(out, MGX_FACE_NAMES[c[i]], size - strlen(out) - 1); }
}
static int cmp_names(const void *a, const void *b) { return strcmp(MGX_FACE_NAMES[*(const uint8_t *)a], MGX_FACE_NAMES[*(const uint8_t *)b]); }
static void mpieces(MRun *m)
{
    Stage *st = NULL; bool turned = false;
    for (int i = 0; i < 40; i++) {
        const PuzStep *S = &MGX_STEPS[i];
        if (S->frame == 'B' && !turned) { mdo(m, mstage(m, "over", -1), "Turn it over: white underneath", "x2", NULL); turned = true; }
        bool layer = !strncmp(S->key, "layer", 5);
        char want[16]; if (layer) snprintf(want, sizeof want, "layer%d", atoi(S->key + 5)); else snprintf(want, sizeof want, "%s", S->key);
        if (!st || strcmp(st->key, want)) st = layer ? mstage(m, "layer", atoi(S->key + 5)) : mstage(m, S->key, -1);
        /* where the piece with these colours is: its slots, in its colours' order */
        int slots[3] = { -1, -1, -1 }; bool found = false;
        for (int p = 0; p < 64 && !found; p++) {
            int ks[3], n = 0;
            for (int k = 0; k < MGX_NSLOT && n < 3; k++) if (MGX_SLOT_PIECE[k] == p) ks[n++] = k;
            if (n != S->nt) continue;
            uint8_t here[3]; for (int j = 0; j < n; j++) here[j] = m->c.c[ks[j]];
            if (!same_set(here, S->target, n)) continue;
            for (int j = 0; j < n; j++) for (int q = 0; q < n; q++) if (here[q] == S->target[j]) { slots[j] = ks[q]; break; }
            found = true;
        }
        if (!found) fail(&m->r, "megaminx: no piece");
        char state[16] = ""; for (int j = 0; j < S->nt; j++) { char b[8]; snprintf(b, sizeof b, "%03d", slots[j]); strcat(state, b); }
        const StrRow *row = strtab_get(S->table, "", state);
        if (!row) fail(&m->r, "megaminx: no way for a piece");
        char words[64] = ""; for (int j = 0; j < S->nt; j++) { if (j) strcat(words, "-"); strcat(words, MGX_WORDS[S->target[j]]); }
        char cap[96]; snprintf(cap, sizeof cap, "The %s %s", words, S->nt == 3 ? "corner" : "edge");
        char focus[FOCUS_LEN]; name_join(focus, sizeof focus, S->target, S->nt, ",");
        if (*row->alg) mdo(m, st, cap, row->alg, focus);
    }
}
static void mlast(MRun *m)
{
    static const char *KEYS[4] = { "eo", "ep", "cp", "co" };
    static const char *CAPS[4] = { "Flip the top edges up: this case's algorithm", "Swap the top edges round: this case's algorithm",
                                   "Swap the top corners round: this case's algorithm", "Twist the top corners: this case's algorithm" };
    const StrTab *tabs[4] = { &MGX_EO, &MGX_EP, &MGX_CP, &MGX_CO };
    for (int s = 0; s < 4; s++) {
        Stage *st = mstage(m, KEYS[s], -1);
        const uint8_t *c = m->c.c; char key[128] = "";
        if (s == 0) for (int i = 0; i < 10; i++) strcat(key, c[MGX_LL_EDGES[i]] == MGX_TOP ? "1" : "0");
        else if (s == 1) for (int i = 0; i < 10; i++) strcat(key, MGX_FACE_NAMES[c[MGX_LL_EDGES[i]]]);
        else if (s == 2) for (int i = 0; i < 5; i++) {
            uint8_t t[3]; for (int j = 0; j < 3; j++) t[j] = c[MGX_LL_CORNERS[i][j]];
            qsort(t, 3, 1, cmp_names);
            if (i) strcat(key, "|");
            for (int j = 0; j < 3; j++) strcat(key, MGX_FACE_NAMES[t[j]]);
        } else {
            int ks[15], n = 0;
            for (int i = 0; i < 5; i++) for (int j = 0; j < 3; j++) ks[n++] = MGX_LL_CORNERS[i][j];
            for (int i = 1; i < n; i++) for (int j = i; j > 0 && ks[j] < ks[j - 1]; j--) { int t = ks[j]; ks[j] = ks[j - 1]; ks[j - 1] = t; }
            for (int i = 0; i < n; i++) strcat(key, MGX_FACE_NAMES[c[ks[i]]]);
        }
        const StrRow *row = strtab_get(tabs[s], "", key);
        if (!row) fail(&m->r, "megaminx: last face case missing");
        if (*row->alg) mdo(m, st, CAPS[s], row->alg, NULL);
    }
}
bool solve_megaminx(const Mgx *mixed, Stages *out)
{
    MRun *m = malloc(sizeof *m); m->r.out = out; m->c = *mixed;
    bool ok = !setjmp(m->r.fail);
    if (ok) { mpieces(m); mlast(m); if (!mgx_solved(&m->c)) fail(&m->r, "megaminx: not solved"); }
    free(m);
    return ok;
}

/* ---------------------------------------------------------------- the FTO */
void fto_init(Fto *p) { for (int i = 0; i < FTO_NSLOT; i++) p->ids[i] = (uint8_t)i; }
bool fto_apply(Fto *p, const char *text) { return permute(p->ids, FTO_NSLOT, &FTO_PERMS, text); }
void fto_simplify(Seq *s)
{
    Seq out; out.n = 0;
    for (int i = 0; i < s->n; i++) {
        const char *m = s->m[i]; bool x2 = !strcmp(m, "x2");
        if (out.n && !x2) {
            const char *l = out.m[out.n - 1]; char a[MOVE_LEN], b[MOVE_LEN];
            snprintf(a, sizeof a, "%s", l); snprintf(b, sizeof b, "%s", m);
            int la = (int)strlen(a), lb = (int)strlen(b);
            bool pa = la && a[la - 1] == '\'', pb = lb && b[lb - 1] == '\'';
            if (pa) a[--la] = 0;
            if (pb) b[--lb] = 0;
            if (!strcmp(a, b)) {
                int t = mod((pa ? -1 : 1) + (pb ? -1 : 1), 3);
                out.n--;
                if (t) { char n[MOVE_LEN]; snprintf(n, sizeof n, "%s%s", b, t == 1 ? "" : "'"); seq_push(&out, n); }
                continue;
            }
        } else if (out.n && x2 && !strcmp(out.m[out.n - 1], "x2")) { out.n--; continue; }
        seq_push(&out, m);
    }
    *s = out;
}
static bool fto_solved(const Fto *p)
{
    uint8_t seen[8]; memset(seen, 0xff, sizeof seen);
    for (int k = 0; k < FTO_NSLOT; k++) {
        uint8_t f = FTO_SOLVED[k], c = FTO_SOLVED[p->ids[k]];
        if (seen[f] == 0xff) seen[f] = c; else if (seen[f] != c) return false;
    }
    return true;
}
static const StageText FSTAGES[] = {
    { "corners", "White corners", "White at the upper front. First its three corners: each has four colours, and "
      "goes where they all match." },
    { "edges", "White edges", "Then the three white edges, between the corners." },
    { "whites", "White triangles", "The three white triangles in the middle of the white face. Triangles of "
      "a colour are all alike: any one will do." },
    { "sides", "The top layer", "Finish the top layer: the triangles round it, just under the white. Pieces "
      "are moved three at a time now, with commutators (A B A' B'), so nothing done comes undone." },
    { "over", "Turn it over", "White goes round to the back: the rest is built from it." },
    { "midedges", "Middle edges", "The six edges round the middle." },
    { "midtris", "Middle triangles", "Then the middle's triangles." },
    { "llcorners", "Last corners", "The last layer: its three corners first, with a commutator each." },
    { "lledges", "Last edges", "Its edges: these go round three at a time, so the last falls into place." },
    { "lltris", "Last triangles", "And the last triangles, three at a time. Then it's done." },
    { NULL, NULL, NULL },
};
typedef struct { Run r; Fto c; } FRun;
static void fdo(FRun *f, Stage *st, const char *caption, const char *moves, const char *focus)
{
    Seq s; s.n = 0; seq_split(&s, moves); fto_simplify(&s);
    for (int i = 0; i < s.n; i++) fto_apply(&f->c, s.m[i]);
    stage_add(st, caption, &s, focus ? focus : "");
}
bool solve_fto(const Fto *mixed, Stages *out)
{
    FRun *f = malloc(sizeof *f); f->r.out = out; f->c = *mixed;
    bool ok = !setjmp(f->r.fail);
    if (ok) {
        Stage *st = NULL; bool solved[FTO_NSLOT] = { false }; char frame = 'A';
        /* the pieces, in the Python's order (by their first slot) */
        int order[FTO_NSLOT], np = 0; bool seen[FTO_NSLOT] = { false };
        for (int k = 0; k < FTO_NSLOT; k++) if (!seen[FTO_SLOT_PIECE[k]]) { seen[FTO_SLOT_PIECE[k]] = true; order[np++] = FTO_SLOT_PIECE[k]; }
        for (int i = 0; i < 42; i++) {
            const PuzStep *S = &FTO_STEPS[i];
            if (S->frame == 'B' && frame == 'A') {
                fdo(f, add_stage(out, FSTAGES, "over"), "Turn it over: white to the back", "x2", NULL); frame = 'B';
                const uint8_t *xp = puz_perm(&FTO_PERMS, "x2"); bool nb[FTO_NSLOT] = { false };
                for (int k = 0; k < FTO_NSLOT; k++) if (solved[xp[k]]) nb[k] = true;   /* back[xp[k]] = k */
                memcpy(solved, nb, sizeof nb);
            }
            if (!st || strcmp(st->key, S->key)) st = add_stage(out, FSTAGES, S->key);
            int where[FTO_NSLOT]; for (int k = 0; k < FTO_NSLOT; k++) where[f->c.ids[k]] = k;
            const char *best = NULL; int bfocus = 0, blen = 0;
            for (int pi = 0; pi < np; pi++) {
                int hs[4], n = 0;
                for (int k = 0; k < FTO_NSLOT && n < 4; k++) if (FTO_SLOT_PIECE[k] == order[pi]) hs[n++] = k;
                if (n != S->nt) continue;
                uint8_t cols[4]; for (int j = 0; j < n; j++) cols[j] = FTO_SOLVED[hs[j]];
                if (!same_set(cols, S->target, n)) continue;
                bool clash = false; for (int j = 0; j < n; j++) clash |= solved[where[hs[j]]];
                if (clash) continue;
                char state[16] = "";
                for (int j = 0; j < n; j++) {
                    int q = 0; while (cols[q] != S->target[j]) q++;
                    char b[4]; snprintf(b, sizeof b, "%02d", where[hs[q]]); strcat(state, b);
                }
                const StrRow *row = strtab_get(S->table, "", state);
                if (row && (!best || words_in(row->alg) < blen)) { best = row->alg; bfocus = hs[0]; blen = words_in(row->alg); }
            }
            if (!best) fail(&f->r, "fto: no way for a piece");
            char words[64] = ""; for (int j = 0; j < S->nt; j++) { if (j) strcat(words, "-"); strcat(words, FTO_WORDS[S->target[j]]); }
            const char *what = S->nt == 4 ? "corner" : S->nt == 2 ? "edge" : "triangle";
            char cap[96]; snprintf(cap, sizeof cap, S->nt > 1 ? "The %s %s" : "A %s %s", words, what);
            char focus[8]; snprintf(focus, sizeof focus, "%d", bfocus);
            if (*best) fdo(f, st, cap, best, focus);
            for (const char *g = S->goal; g[0] && g[1]; g += 2) solved[(g[0] - '0') * 10 + g[1] - '0'] = true;
        }
        if (!fto_solved(&f->c)) fail(&f->r, "fto: not solved");
    }
    free(f);
    return ok;
}

/* ---------------------------------------------------------------- the Square-1 */
static const uint8_t SQ_SOLVED[24] = { 0,0,8,1,1,9,2,2,10,3,3,11, 4,4,12,5,5,13,6,6,14,7,7,15 };
void sq1_init(Sq1 *p) { memcpy(p->s, SQ_SOLVED, 24); p->mid = 0; }
static bool is_top_piece(int p) { return p < 4 || (p >= 8 && p < 12); }
static bool is_corner(int p) { return p < 8; }
static int wrap(int n) { n = mod(n, 12); return n > 6 ? n - 12 : n; }
static bool parse(const char *name, int *a, int *b) { return sscanf(name, "(%d,%d)", a, b) == 2; }
static void fmt(char *out, int a, int b) { snprintf(out, MOVE_LEN, "(%d,%d)", wrap(a), wrap(b)); }
static void rot(const uint8_t *in, int r, uint8_t *out)               /* a layer turned r twelfths clockwise */
{
    r = mod(r, 12);
    for (int k = 0; k < 12; k++) out[(k + r) % 12] = in[k];
}
static void rot_str(const char *in, int r, char *out) { r = mod(r, 12); for (int k = 0; k < 12; k++) out[(k + r) % 12] = in[k]; out[12] = 0; }
static bool slash_ok(const uint8_t *top, const uint8_t *bot)
{
    return top[11] != top[0] && top[5] != top[6] && bot[11] != bot[0] && bot[5] != bot[6];
}
static bool sq1_move(Sq1 *p, const char *m)
{
    uint8_t *top = p->s, *bot = p->s + 12, nt[12], nb[12];
    if (!strcmp(m, "/")) {
        if (!slash_ok(top, bot)) return false;
        for (int k = 0; k < 6; k++) { nt[k] = bot[5 - k]; nb[k] = top[5 - k]; }
        for (int k = 6; k < 12; k++) { nt[k] = top[k]; nb[k] = bot[k]; }
        p->mid ^= 1;
    } else {
        int a, b; if (!parse(m, &a, &b)) return false;
        rot(top, a, nt); rot(bot, -b, nb);
    }
    memcpy(top, nt, 12); memcpy(bot, nb, 12);
    return true;
}
bool sq1_apply(Sq1 *p, const char *text)
{
    Seq s; s.n = 0; seq_split(&s, text);
    for (int i = 0; i < s.n; i++) if (!sq1_move(p, s.m[i])) return false;
    return true;
}
void sq1_simplify(Seq *s)
{
    Seq out; out.n = 0;
    for (int i = 0; i < s->n; i++) {
        const char *m = s->m[i];
        if (!strcmp(m, "/")) { if (out.n && !strcmp(out.m[out.n - 1], "/")) out.n--; else seq_push(&out, m); continue; }
        int a, b; parse(m, &a, &b);
        if (out.n && strcmp(out.m[out.n - 1], "/")) { int a0, b0; parse(out.m[--out.n], &a0, &b0); a += a0; b += b0; }
        if (wrap(a) || wrap(b)) { char f[MOVE_LEN]; fmt(f, a, b); seq_push(&out, f); }
    }
    *s = out;
}
static void kinds(const uint8_t *layer, char *out)
{
    for (int k = 0; k < 12; k++) out[k] = !is_corner(layer[k]) ? 'e' : layer[(k + 1) % 12] == layer[k] ? 'C' : 'c';
    out[12] = 0;
}
static const char CUBE_SHAPE[] = "CceCceCceCce";
static int least_rot(const char *k)
{
    int best = 0; char b[13], t[13]; rot_str(k, 0, b);
    for (int r = 1; r < 12; r++) { rot_str(k, r, t); if (strcmp(t, b) < 0) { best = r; memcpy(b, t, 13); } }
    return best;
}
static const StageText QSTAGES[] = {
    { "shape", "Cube shape", "First make it a cube again, middle square too: a turn of the layers to line "
      "a slice up, then a slash (/), each nearer the cube. The colours don't matter yet." },
    { "co", "Corners apart", "White corners up, yellow corners down: one algorithm for the case." },
    { "eo", "Edges apart", "The same for the edges, keeping the corners where they are." },
    { "cp", "Corners in place", "Swap the corners round, top and bottom, till each is in its place." },
    { "ep", "Edges in place", "And the edges, with the middle squared up at the same time. Then it's done." },
    { NULL, NULL, NULL },
};
typedef struct { Run r; Sq1 c; } QRun;
static void qdo_seq(QRun *q, Stage *st, const char *caption, Seq *s)
{
    sq1_simplify(s);
    for (int i = 0; i < s->n; i++) if (!sq1_move(&q->c, s->m[i])) fail(&q->r, "square1: / across a piece");
    stage_add(st, caption, s, "");
}
static void qdo(QRun *q, Stage *st, const char *caption, const char *moves) { Seq s; s.n = 0; seq_split(&s, moves); qdo_seq(q, st, caption, &s); }
static void project(const Sq1 *p, int which, char *out)
{
    out[0] = 0;
    if (which == 3) { for (int k = 0; k < 24; k++) { char b[4]; snprintf(b, sizeof b, "%x", p->s[k]); strcat(out, b); } }
    else {
        for (int k = 0; k < 24; k++) if (is_corner(SQ_SOLVED[k])) strcat(out, is_top_piece(p->s[k]) ? "1" : "0");
        if (which >= 1) for (int k = 0; k < 24; k++) if (!is_corner(SQ_SOLVED[k])) strcat(out, is_top_piece(p->s[k]) ? "1" : "0");
        if (which == 2) for (int k = 0; k < 24; k++) if (is_corner(SQ_SOLVED[k])) { char b[4]; snprintf(b, sizeof b, "%x", p->s[k]); strcat(out, b); }
    }
    strcat(out, p->mid ? "1" : "0");
}
bool solve_square1(const Sq1 *mixed, Stages *out)
{
    QRun *q = malloc(sizeof *q); q->r.out = out; q->c = *mixed;
    bool ok = !setjmp(q->r.fail);
    if (ok) {
        Stage *st = add_stage(out, QSTAGES, "shape");
        for (int it = 0; it < 20; it++) {
            char kt[13], kb[13], a[13], b[13], key[40];
            kinds(q->c.s, kt); kinds(q->c.s + 12, kb);
            int rt = least_rot(kt), rb = least_rot(kb);
            rot_str(kt, rt, a); rot_str(kb, rb, b);
            snprintf(key, sizeof key, "%s|%s|%d", a, b, q->c.mid);
            const StrRow *row = strtab_get(&SQ1_SHAPE, "", key);
            if (!row) fail(&q->r, "square1: no shape");
            if (!strcmp(row->alg, "done")) break;
            int i, j; sscanf(row->alg, "%d %d", &i, &j);
            Seq s; s.n = 0; char f[MOVE_LEN]; fmt(f, rt + i, -(rb + j)); seq_push(&s, f); seq_push(&s, "/");
            qdo_seq(q, st, "Turn, then slash: a step nearer the cube", &s);
        }
        char kt[13], kb[13], t[13]; kinds(q->c.s, kt); kinds(q->c.s + 12, kb);
        int a = 99, b = 99;
        for (int r = -5; r < 7; r++) { rot_str(kt, r, t); if (!strcmp(t, CUBE_SHAPE) && (a == 99 || abs(r) < abs(a))) a = r; }
        for (int r = -5; r < 7; r++) { rot_str(kb, -r, t); if (!strcmp(t, CUBE_SHAPE) && (b == 99 || abs(r) < abs(b))) b = r; }
        if (a == 99 || b == 99) fail(&q->r, "square1: not a cube");
        if (a || b) { Seq s; s.n = 0; char f[MOVE_LEN]; fmt(f, a, b); seq_push(&s, f); qdo_seq(q, st, "Line the layers up", &s); }
        kinds(q->c.s, kt); kinds(q->c.s + 12, kb);
        if (strcmp(kt, CUBE_SHAPE) || strcmp(kb, CUBE_SHAPE)) fail(&q->r, "square1: not a cube");
        static const char *KEYS[4] = { "co", "eo", "cp", "ep" };
        static const char *CAPS[4] = { "Corners apart: this case's algorithm", "Edges apart: this case's algorithm",
                                       "Corners round: this case's algorithm", "Edges round: this case's algorithm" };
        const StrTab *tabs[4] = { &SQ1_CO, &SQ1_EO, &SQ1_CP, &SQ1_EP };
        for (int s = 0; s < 4; s++) {
            Stage *sg = add_stage(out, QSTAGES, KEYS[s]);
            char key[64]; project(&q->c, s, key);
            const StrRow *row = strtab_get(tabs[s], "", key);
            if (!row) fail(&q->r, "square1: case missing");
            if (*row->alg) qdo(q, sg, CAPS[s], row->alg);
        }
        if (memcmp(q->c.s, SQ_SOLVED, 24) || q->c.mid) fail(&q->r, "square1: not solved");
    }
    free(q);
    return ok;
}
