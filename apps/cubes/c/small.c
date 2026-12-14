/* Cube school: the Pyraminx (pyraminx.py) and the Skewb (skewb.py), their models and beginner methods. See small.h. */
#include "small.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const StrRow *strtab_get(const StrTab *t, const char *group, const char *key)
{
    for (int i = 0; i < t->n; i++) if (!strcmp(t->rows[i].group, group) && !strcmp(t->rows[i].key, key)) return &t->rows[i];
    return NULL;
}
char tw_at(const Twisty *t, const int8_t p[3], const int8_t nv[3])
{
    for (int i = 0; i < t->ns; i++) if (!memcmp(t->s[i].p, p, 3) && !memcmp(t->s[i].nv, nv, 3)) return t->s[i].f;
    return 0;
}
bool tw_solved(const Twisty *t)
{
    for (int i = 0; i < t->ns; i++) for (int j = 0; j < i; j++)
        if (!memcmp(t->s[i].nv, t->s[j].nv, 3) && t->s[i].f != t->s[j].f) return false;
    return true;
}
static int dot(const int8_t a[3], const int8_t b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void mul(const int m[3][3], int8_t p[3])
{
    int r[3]; for (int i = 0; i < 3; i++) r[i] = m[i][0] * p[0] + m[i][1] * p[1] + m[i][2] * p[2];
    for (int i = 0; i < 3; i++) p[i] = (int8_t)r[i];
}
/* a third of a turn about the corner s: q = 1 clockwise looking at it, -1 anticlockwise */
static void third(const int8_t s[3], int q, int m[3][3])
{
    static const int m0[3][3] = { {0,0,1}, {1,0,0}, {0,1,0} };
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) m[i][j] = s[i] * m0[i][j] * s[j];
    if (q == 1) for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) { int t = m[i][j]; m[i][j] = m[j][i]; m[j][i] = t; }
}
static int mod(int a, int m) { return ((a % m) + m) % m; }
typedef struct { Stages *out; jmp_buf fail; Twisty c; } Run;
static void fail(Run *r, const char *why) { fprintf(stderr, "cubes: %s\n", why); longjmp(r->fail, 1); }
static Stage *stage(Run *r, const StageText *texts, const char *key)
{
    for (const StageText *t = texts; t->key; t++) if (!strcmp(t->key, key)) return stages_add(r->out, key, t->title, t->body);
    return stages_add(r->out, key, key, "");
}

/* ---------------------------------------------------------------- the Pyraminx */
static const char PV_NAME[] = "ULRB";
static const int8_t PV[4][3] = { {1,1,1}, {-1,-1,1}, {1,-1,-1}, {-1,1,-1} };
static const char POPP[] = "DRLF";                            /* the face opposite each corner */
static const char PFACES[] = "FLRD";                          /* (NORMAL's order) */
static const int8_t PNORMAL[4][3] = { {1,-1,1}, {-1,1,1}, {1,1,-1}, {-1,-1,-1} };
static const char *PNAMES[4] = { "green", "red", "blue", "yellow" };
static const char *CORNER_WORDS[4] = { "top", "left", "right", "back" };
static int pv(char v) { return (int)(strchr(PV_NAME, v) - PV_NAME); }
static const int8_t *pnormal(char f) { return PNORMAL[strchr(PFACES, f) - PFACES]; }
static const char *pname(char f) { return PNAMES[strchr(PFACES, f) - PFACES]; }
typedef struct { int8_t p[3]; char fs[4]; int n; } PPiece;              /* fs: sorted */
static PPiece ppieces[14]; static int npp;
static int pslot_p[36]; static char pslot_f[36]; static int npslots;     /* (piece, face) */
static int pkind(const int8_t p[3])                                      /* 0 tip, 1 centre, 2 edge */
{
    int n = 0; for (int i = 0; i < 3; i++) if (abs(p[i]) > n) n = abs(p[i]);
    if (n == 2 && abs(p[0]) == abs(p[1]) && abs(p[1]) == abs(p[2])) return 0;
    return n == 1 ? 1 : 2;
}
static void sort_chars(char *s) { int n = (int)strlen(s); for (int i = 1; i < n; i++) for (int j = i; j > 0 && s[j] < s[j - 1]; j--) { char t = s[j]; s[j] = s[j - 1]; s[j - 1] = t; } }
static void pyr_tables(void)
{
    if (npp) return;
    for (int v = 0; v < 4; v++) {
        char fs[4] = ""; int n = 0;
        for (int w = 0; w < 4; w++) if (w != v) fs[n++] = POPP[w];
        fs[n] = 0; sort_chars(fs);
        PPiece tip = { { (int8_t)(2 * PV[v][0]), (int8_t)(2 * PV[v][1]), (int8_t)(2 * PV[v][2]) }, "", 3 }, cen = { { PV[v][0], PV[v][1], PV[v][2] }, "", 3 };
        memcpy(tip.fs, fs, 4); memcpy(cen.fs, fs, 4);
        ppieces[npp++] = tip; ppieces[npp++] = cen;
    }
    for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) {
        PPiece e; e.n = 2;
        for (int a = 0; a < 3; a++) e.p[a] = (int8_t)(PV[i][a] + PV[j][a]);
        int n = 0; for (int x = 0; x < 4; x++) if (x != i && x != j) e.fs[n++] = POPP[x];
        e.fs[n] = 0; sort_chars(e.fs);
        ppieces[npp++] = e;
    }
    for (int i = 0; i < npp; i++) for (int k = 0; k < ppieces[i].n; k++) { pslot_p[npslots] = i; pslot_f[npslots] = ppieces[i].fs[k]; npslots++; }
}
void pyr_init(Twisty *t)
{
    pyr_tables();
    t->ns = 0;
    for (int i = 0; i < npslots; i++) {
        TwSticker *s = &t->s[t->ns++];
        memcpy(s->p, ppieces[pslot_p[i]].p, 3); memcpy(s->nv, pnormal(pslot_f[i]), 3); s->f = pslot_f[i];
    }
}
static bool pyr_move(Twisty *t, const char *name)
{
    char base[MOVE_LEN]; snprintf(base, sizeof base, "%s", name);
    int len = (int)strlen(base), q = 1;
    if (len && base[len - 1] == '\'') { base[--len] = 0; q = -1; }
    if (len != 1) return false;
    char corner; int thr;
    if (base[0] == 'y') { corner = 'U'; thr = -99; }
    else if (base[0] == 'x') { corner = 'R'; thr = -99; q = -q; }
    else {
        corner = (char)(base[0] >= 'a' ? base[0] - 32 : base[0]);
        if (!strchr(PV_NAME, corner)) return false;
        thr = base[0] >= 'a' ? 6 : 2;
    }
    int m[3][3]; const int8_t *v = PV[pv(corner)]; third(v, q, m);
    for (int i = 0; i < t->ns; i++) if (dot(t->s[i].p, v) >= thr) { mul(m, t->s[i].p); mul(m, t->s[i].nv); }
    return true;
}
bool pyr_apply(Twisty *t, const char *text)
{
    Seq s; s.n = 0; seq_split(&s, text);
    for (int i = 0; i < s.n; i++) if (!pyr_move(t, s.m[i])) return false;
    return true;
}
static void strip(const char *m, char *out, const char *chars)
{
    snprintf(out, MOVE_LEN, "%s", m);
    int n = (int)strlen(out); while (n && strchr(chars, out[n - 1])) out[--n] = 0;
}
void pyr_simplify(Seq *s)
{
    Seq out; out.n = 0;
    for (int i = 0; i < s->n; i++) {
        char a[MOVE_LEN], b[MOVE_LEN];
        strip(s->m[i], b, "'");
        if (out.n) {
            const char *last = out.m[out.n - 1]; strip(last, a, "'");
            if (!strcmp(a, b)) {
                int t = mod((last[strlen(last) - 1] == '\'' ? -1 : 1) + (s->m[i][strlen(s->m[i]) - 1] == '\'' ? -1 : 1), 3);
                out.n--;
                if (t) { char m[MOVE_LEN]; snprintf(m, sizeof m, "%s%s", b, t == 1 ? "" : "'"); seq_push(&out, m); }
                continue;
            }
        }
        seq_push(&out, s->m[i]);
    }
    *s = out;
}
void pyr_colours(const Twisty *t, char *out)
{
    for (int i = 0; i < npslots; i++) out[i] = tw_at(t, ppieces[pslot_p[i]].p, pnormal(pslot_f[i]));
    out[npslots] = 0;
}
static int pslot(const int8_t p[3], char f)
{
    for (int i = 0; i < npslots; i++) if (!memcmp(ppieces[pslot_p[i]].p, p, 3) && pslot_f[i] == f) return i;
    return -1;
}
/* colours renamed for how it's held now: each face's colour is the one the centres show there */
static void canonical(const char *cols, char *out)
{
    char name[128] = { 0 };
    for (int f = 0; f < 4; f++)
        for (int i = 0; i < npp; i++) {
            if (pkind(ppieces[i].p) != 1 || !strchr(ppieces[i].fs, PFACES[f])) continue;
            name[(unsigned char)cols[pslot(ppieces[i].p, PFACES[f])]] = PFACES[f]; break;
        }
    for (int i = 0; i < npslots; i++) out[i] = name[(unsigned char)cols[i]];
    out[npslots] = 0;
}
/* the state as the tables see it: the centres, the edges in track (their faces, sorted: "FL"); the rest '.' */
static void pmasked(const char *cols, const char tracks[][3], int nt, char *out)
{
    for (int i = 0; i < npslots; i++) {
        const PPiece *p = &ppieces[pslot_p[i]]; int k = pkind(p->p);
        bool show = k == 1;
        if (k == 2) {
            char ec[3] = { cols[pslot(p->p, p->fs[0])], cols[pslot(p->p, p->fs[1])], 0 }; sort_chars(ec);
            for (int j = 0; j < nt && !show; j++) show = !strcmp(ec, tracks[j]);
        }
        out[i] = show ? cols[i] : '.';
    }
    out[npslots] = 0;
}
static Stages *pout;
static const StageText PSTAGES[] = {
    { "tips", "Tips",
      "The four little tips turn on their own: turn each one to match the centre under it. They're the "
      "easiest pieces, so they come first." },
    { "centres", "Centres",
      "Each corner's centre has three colours. Turn each corner (two layers) until its centre's colours "
      "match the faces: there is only one way they fit." },
    { "face", "Green face", "Now the edges. Put the three green edges in, one at a time, without disturbing the centres." },
    { "over", "Turn it over", "Green goes to the bottom: the three edges left are the ones round the top corner." },
    { "last", "Last three edges",
      "Whatever's left is one of a few cases: two edges flipped, or three swapping round. Each has its "
      "own algorithm." },
    { NULL, NULL, NULL },
};
static void pdo(Run *r, Stage *st, const char *caption, const char *moves, const char *focus)
{
    Seq m; m.n = 0; seq_split(&m, moves); pyr_simplify(&m);
    for (int i = 0; i < m.n; i++) pyr_move(&r->c, m.m[i]);
    stage_add(st, caption, &m, focus ? focus : "");
    (void)pout;
}
static void ptips(Run *r)
{
    Stage *st = stage(r, PSTAGES, "tips");
    for (int v = 0; v < 4; v++) {
        int8_t tip[3], cen[3]; for (int a = 0; a < 3; a++) { tip[a] = (int8_t)(2 * PV[v][a]); cen[a] = PV[v][a]; }
        char f = 0; for (int i = 0; i < npp; i++) if (!memcmp(ppieces[i].p, cen, 3)) f = ppieces[i].fs[0];
        const int8_t *nv = pnormal(f);
        char turns[4][4] = { "", "", "" }; snprintf(turns[1], 4, "%c", PV_NAME[v] + 32); snprintf(turns[2], 4, "%c'", PV_NAME[v] + 32);
        const char *tt = turns[2];
        for (int i = 0; i < 3; i++) {
            Twisty t = r->c; pyr_apply(&t, turns[i]); tt = turns[i];
            if (tw_at(&t, tip, nv) == tw_at(&t, cen, nv)) break;
        }
        if (*tt) { char cap[64]; snprintf(cap, sizeof cap, "Turn the %s tip to match its centre", CORNER_WORDS[v]); pdo(r, st, cap, tt, NULL); }
    }
}
static void pcentres(Run *r)
{
    Stage *st = stage(r, PSTAGES, "centres");
    for (int v = 0; v < 4; v++) {
        const int8_t *cen = PV[v];
        const PPiece *cp = NULL; for (int i = 0; i < npp; i++) if (!memcmp(ppieces[i].p, cen, 3)) cp = &ppieces[i];
        char turns[3][4] = { "", "", "" }; snprintf(turns[1], 4, "%c", PV_NAME[v]); snprintf(turns[2], 4, "%c'", PV_NAME[v]);
        const char *tt = turns[2];
        for (int i = 0; i < 3; i++) {
            Twisty t = r->c; pyr_apply(&t, turns[i]); tt = turns[i];
            bool ok = true;
            for (int k = 0; k < cp->n; k++) {
                char f = cp->fs[k];
                const int8_t *opp = PV[strchr(POPP, f) - POPP];                 /* (the corner opposite face f) */
                char have[8] = ""; int nh = 0;
                for (int s = 0; s < t.ns; s++) if (!memcmp(t.s[s].p, opp, 3)) have[nh++] = t.s[s].f;
                char want = 0; for (int c = 0; c < 4; c++) if (!memchr(have, PFACES[c], (size_t)nh)) want = PFACES[c];
                if (tw_at(&t, cen, pnormal(f)) != want) ok = false;
            }
            if (ok) break;
        }
        if (*tt) { char cap[64]; snprintf(cap, sizeof cap, "Turn the %s corner: its centre matches", CORNER_WORDS[v]); pdo(r, st, cap, tt, NULL); }
    }
}
static bool pedge_home(const char *cols, const char *e)
{
    for (int i = 0; i < npp; i++) if (pkind(ppieces[i].p) == 2 && !strcmp(ppieces[i].fs, e)) {
        for (int k = 0; k < 2; k++) if (cols[pslot(ppieces[i].p, ppieces[i].fs[k])] != ppieces[i].fs[k]) return false;
        return true;
    }
    return false;
}
static char colour_now(Run *r, char face)
{
    char cols[40], can[40]; pyr_colours(&r->c, cols); canonical(cols, can);
    return cols[strchr(can, face) - can];
}
static int cmp_str3(const void *a, const void *b) { return strcmp(a, b); }
static void pfirst_face(Run *r)
{
    Stage *st = stage(r, PSTAGES, "face");
    char want[3][3]; int nw = 0;
    for (int i = 0; i < npp; i++) if (pkind(ppieces[i].p) == 2 && strchr(ppieces[i].fs, 'F')) memcpy(want[nw++], ppieces[i].fs, 3);
    for (int it = 0; it < 3; it++) {
        char cols[40], can[40]; pyr_colours(&r->c, cols); canonical(cols, can);
        char done[3][3]; int nd = 0;
        for (int i = 0; i < nw; i++) if (pedge_home(can, want[i])) memcpy(done[nd++], want[i], 3);
        if (nd == 3) break;
        const char *best = NULL; int bi = -1, blen = 0;
        for (int i = 0; i < nw; i++) {
            bool isdone = false; for (int j = 0; j < nd; j++) isdone |= !strcmp(done[j], want[i]);
            if (isdone) continue;
            char track[3][3]; int nt = 0;
            for (int j = 0; j < nd; j++) memcpy(track[nt++], done[j], 3);
            memcpy(track[nt++], want[i], 3);
            char sorted[3][3]; memcpy(sorted, track, sizeof sorted); qsort(sorted, (size_t)nt, 3, cmp_str3);
            char key[16] = ""; for (int j = 0; j < nt; j++) { if (j) strcat(key, ","); strcat(key, sorted[j]); }
            char m[40]; pmasked(can, track, nt, m);
            const StrRow *row = strtab_get(&PYR_FACE, key, m);
            if (!row) continue;
            int len = 1; for (const char *q = row->alg; *q; q++) len += *q == ' ';
            if (!best || len < blen) { best = row->alg; bi = i; blen = len; }
        }
        if (!best) fail(r, "pyraminx: no first-face case");
        const char *e = want[bi]; char names[2] = { e[0], e[1] };
        if (names[1] == 'F') { names[1] = names[0]; names[0] = 'F'; }
        char c0 = colour_now(r, names[0]), c1 = colour_now(r, names[1]);
        char cap[64]; snprintf(cap, sizeof cap, "Put the %s-%s edge in", pname(c0), pname(c1));
        char focus[3] = { c0, c1, 0 };
        pdo(r, st, cap, best, focus);
    }
    char cols[40], can[40]; pyr_colours(&r->c, cols); canonical(cols, can);
    for (int i = 0; i < nw; i++) if (!pedge_home(can, want[i])) fail(r, "pyraminx: first face");
}
static void plast(Run *r)
{
    Stage *st = stage(r, PSTAGES, "last");
    char all[6][3]; int ne = 0;
    for (int i = 0; i < npp; i++) if (pkind(ppieces[i].p) == 2) memcpy(all[ne++], ppieces[i].fs, 3);
    char cols[40], can[40], key[40], solved[40], sk[40];
    pyr_colours(&r->c, cols); canonical(cols, can); pmasked(can, all, ne, key);
    Twisty s; pyr_init(&s); pyr_colours(&s, solved); pmasked(solved, all, ne, sk);
    if (!strcmp(key, sk)) return;
    const StrRow *row = strtab_get(&PYR_LAST, "", key);
    if (!row) fail(r, "pyraminx: no last-edges case");
    pdo(r, st, row->caption, row->alg, NULL);
}
bool solve_pyraminx(const Twisty *mixed, Stages *out)
{
    pyr_tables();
    Run *r = malloc(sizeof *r); r->out = out; r->c = *mixed;
    bool ok = !setjmp(r->fail);
    if (ok) {
        ptips(r); pcentres(r); pfirst_face(r);
        pdo(r, stage(r, PSTAGES, "over"), "Turn it over: green to the bottom", "x", NULL);
        plast(r);
        if (!tw_solved(&r->c)) fail(r, "pyraminx: not solved");
    }
    free(r);
    return ok;
}

/* ---------------------------------------------------------------- the Skewb */
static const char *SAX_NAME[8] = { "UFR", "UFL", "UBR", "UBL", "DFR", "DFL", "DBR", "DBL" };
static const int8_t SAX[8][3] = { {1,1,1}, {-1,1,1}, {1,1,-1}, {-1,1,-1}, {1,-1,1}, {-1,-1,1}, {1,-1,-1}, {-1,-1,-1} };
typedef struct { int8_t p[3]; char fs[4]; int n; char sorted[4]; } SPiece;
static SPiece spieces[14]; static int nsp;
static int sslot_p[30]; static char sslot_f[30]; static int nsslots;
static void skb_tables(void)
{
    if (nsp) return;
    for (int x = -1; x <= 1; x += 2) for (int y = -1; y <= 1; y += 2) for (int z = -1; z <= 1; z += 2) {
        SPiece *p = &spieces[nsp++]; p->p[0] = (int8_t)x; p->p[1] = (int8_t)y; p->p[2] = (int8_t)z; p->n = 3;
        p->fs[0] = x > 0 ? 'R' : 'L'; p->fs[1] = y > 0 ? 'U' : 'D'; p->fs[2] = z > 0 ? 'F' : 'B'; p->fs[3] = 0;
    }
    for (int f = 0; f < 6; f++) { SPiece *p = &spieces[nsp++]; memcpy(p->p, FACE_NORMAL[f], 3); p->fs[0] = FACES[f]; p->fs[1] = 0; p->n = 1; }
    for (int i = 0; i < nsp; i++) {
        memcpy(spieces[i].sorted, spieces[i].fs, 4); sort_chars(spieces[i].sorted);
        for (int k = 0; k < spieces[i].n; k++) { sslot_p[nsslots] = i; sslot_f[nsslots] = spieces[i].fs[k]; nsslots++; }
    }
}
static const int8_t *fnormal(char f) { return FACE_NORMAL[face_index(f)]; }
void skb_init(Twisty *t)
{
    skb_tables();
    t->ns = 0;
    for (int i = 0; i < nsslots; i++) {
        TwSticker *s = &t->s[t->ns++];
        memcpy(s->p, spieces[sslot_p[i]].p, 3); memcpy(s->nv, fnormal(sslot_f[i]), 3); s->f = sslot_f[i];
    }
}
static bool skb_move(Twisty *t, const char *name)
{
    char b[MOVE_LEN]; strip(name, b, "'2");
    int n = (int)strlen(name), q = name[n - 1] == '2' ? 2 : name[n - 1] == '\'' ? -1 : 1;
    if (!strcmp(b, "x") || !strcmp(b, "y") || !strcmp(b, "z")) {
        int ax = b[0] - 'x';
        for (int i = 0; i < t->ns; i++) { rot90(t->s[i].p, ax, -q); rot90(t->s[i].nv, ax, -q); }
        return true;
    }
    int c = -1; for (int i = 0; i < 8; i++) if (!strcmp(SAX_NAME[i], b)) c = i;
    if (c < 0) return false;
    const int8_t *v = SAX[c];
    if (v[0] * v[1] * v[2] < 0) q = -q;
    int m[3][3]; third(v, q, m);
    for (int i = 0; i < t->ns; i++) if (dot(t->s[i].p, v) > 0) { mul(m, t->s[i].p); mul(m, t->s[i].nv); }
    return true;
}
bool skb_apply(Twisty *t, const char *text)
{
    Seq s; s.n = 0; seq_split(&s, text);
    for (int i = 0; i < s.n; i++) if (!skb_move(t, s.m[i])) return false;
    return true;
}
static int amt(const char *m) { int n = (int)strlen(m); return m[n - 1] == '2' ? 2 : m[n - 1] == '\'' ? -1 : 1; }
void skb_simplify(Seq *s)
{
    Seq out; out.n = 0;
    for (int i = 0; i < s->n; i++) {
        char a[MOVE_LEN], b[MOVE_LEN]; strip(s->m[i], b, "'2");
        if (out.n) {
            strip(out.m[out.n - 1], a, "'2");
            if (!strcmp(a, b)) {
                int md = strlen(b) == 1 && strchr("xyz", b[0]) ? 4 : 3, t = mod(amt(out.m[out.n - 1]) + amt(s->m[i]), md);
                out.n--;
                if (t) { char m[MOVE_LEN]; snprintf(m, sizeof m, "%s%s", b, t == 1 ? "" : t == 2 ? (md == 4 ? "2" : "'") : "'"); seq_push(&out, m); }
                continue;
            }
        }
        seq_push(&out, s->m[i]);
    }
    *s = out;
}
static void skb_colours(const Twisty *t, char *out)
{
    for (int i = 0; i < nsslots; i++) out[i] = tw_at(t, spieces[sslot_p[i]].p, fnormal(sslot_f[i]));
    out[nsslots] = 0;
}
static char skb_centre(const Twisty *t, char f) { return tw_at(t, fnormal(f), fnormal(f)); }
/* colour -> face letter: held with colour top up (U or D), its sides turned by k */
static void scheme(char top, int k, char m[128])
{
    memset(m, 0, 128);
    const char *sides = top == 'U' ? "FRBL" : "FLBR";
    if (top == 'U') { m['U'] = 'U'; m['D'] = 'D'; } else { m['D'] = 'U'; m['U'] = 'D'; }
    for (int i = 0; i < 4; i++) m[(unsigned char)"FRBL"[i]] = sides[(i + k) % 4];
}
static void renamed(const Twisty *t, const char m[128], char *out)
{
    char cols[32]; skb_colours(t, cols);
    for (int i = 0; i < nsslots; i++) out[i] = m[(unsigned char)cols[i]];
    out[nsslots] = 0;
}
static int sslot(int piece, char f) { for (int i = 0; i < nsslots; i++) if (sslot_p[i] == piece && sslot_f[i] == f) return i; return -1; }
static bool shome(const char *cols, const char *piece)
{
    for (int i = 0; i < nsp; i++) if (!strcmp(spieces[i].sorted, piece)) {
        for (int k = 0; k < spieces[i].n; k++) if (cols[sslot(i, spieces[i].fs[k])] != spieces[i].fs[k]) return false;
        return true;
    }
    return false;
}
/* track: pieces by their sorted colours */
static void smasked(const char *cols, const char (*track)[4], int nt, char *out)
{
    for (int i = 0; i < nsslots; i++) {
        const SPiece *p = &spieces[sslot_p[i]];
        char pc[4] = ""; for (int k = 0; k < p->n; k++) pc[k] = cols[sslot(sslot_p[i], p->fs[k])];
        pc[p->n] = 0; sort_chars(pc);
        bool show = false; for (int j = 0; j < nt && !show; j++) show = !strcmp(pc, track[j]);
        out[i] = show ? cols[i] : '.';
    }
    out[nsslots] = 0;
}
static int cmp_str4(const void *a, const void *b) { return strcmp(a, b); }
static void track_key(const char (*track)[4], int nt, char *out)
{
    char s[8][4]; memcpy(s, track, (size_t)nt * 4); qsort(s, (size_t)nt, 4, cmp_str4);
    out[0] = 0; for (int j = 0; j < nt; j++) { if (j) strcat(out, ","); strcat(out, s[j]); }
}
static const StageText SSTAGES[] = {
    { "hold", "Hold it white up", "A Skewb's centres move too: find the white one and hold the puzzle with it on top." },
    { "layer", "White layer",
      "Put the four white corners in round the white centre, one at a time, so their sides match each "
      "other. Each turn moves half the puzzle: watch the corner you're placing." },
    { "over", "Turn it over", "The white layer goes to the bottom; yellow comes up." },
    { "corners", "Yellow corners", "The top corners, all four at once: one algorithm for whichever case it is." },
    { "centres", "Last centres", "Only centres are left to swap: one last algorithm." },
    { NULL, NULL, NULL },
};
static void sdo(Run *r, Stage *st, const char *caption, const char *moves, const char *focus)
{
    Seq m; m.n = 0; seq_split(&m, moves); skb_simplify(&m);
    for (int i = 0; i < m.n; i++) skb_move(&r->c, m.m[i]);
    stage_add(st, caption, &m, focus ? focus : "");
}
static int words_in(const char *s) { Seq q; q.n = 0; seq_split(&q, s); return q.n; }
static const char *R4[4] = { "", "y", "y'", "y2" };
static void layer_pieces(char lp[5][4])
{
    strcpy(lp[0], "U"); int n = 1;
    for (int i = 0; i < nsp; i++) if (spieces[i].n == 3 && spieces[i].p[1] > 0) strcpy(lp[n++], spieces[i].sorted);
}
static void slayer(Run *r)
{
    Stage *st = stage(r, SSTAGES, "layer");
    char lp[5][4]; layer_pieces(lp);
    for (int it = 0; it < 5; it++) {
        bool have = false; int br = 0, bk = 0, bcost = 0; const char *balg = NULL; const char *bpiece = NULL;
        for (int ri = 0; ri < 4; ri++) {
            Twisty t = r->c; skb_apply(&t, R4[ri]);
            for (int k = 0; k < 4; k++) {
                char m[128], cols[32]; scheme('U', k, m); renamed(&t, m, cols);
                if (!shome(cols, "U")) continue;
                char done[4][4]; int nd = 0;
                for (int i = 1; i < 5; i++) if (shome(cols, lp[i])) strcpy(done[nd++], lp[i]);
                if (nd == 4) { have = true; br = 0; balg = ""; bpiece = NULL; bk = k; bcost = 4; break; }
                for (int i = 1; i < 5; i++) {
                    bool isdone = false; for (int j = 0; j < nd; j++) isdone |= !strcmp(done[j], lp[i]);
                    if (isdone) continue;
                    char track[6][4]; int nt = 0; strcpy(track[nt++], "U");
                    for (int j = 0; j < nd; j++) strcpy(track[nt++], done[j]);
                    strcpy(track[nt++], lp[i]);
                    char key[32], mk[32]; track_key(track, nt, key); smasked(cols, track, nt, mk);
                    const StrRow *row = strtab_get(&SKB_LAYER, key, mk);
                    if (!row) continue;
                    int cost = words_in(row->alg) + (ri ? 1 : 0) - 10 * nd;
                    if (!have || cost < bcost) { have = true; br = ri; balg = row->alg; bpiece = lp[i]; bk = k; bcost = cost; }
                }
            }
            if (have && !bpiece) break;
        }
        if (!have) fail(r, "skewb: white layer");
        if (!bpiece) break;
        char m[128], inv[128] = { 0 }; scheme('U', bk, m);
        for (int c = 0; c < 128; c++) if (m[c]) inv[(unsigned char)m[c]] = (char)c;
        char order[4]; int n = 0;
        for (const char *q = bpiece; *q; q++) if (*q == 'U') order[n++] = *q;
        for (const char *q = bpiece; *q; q++) if (*q != 'U') order[n++] = *q;
        char colours[4]; for (int i = 0; i < n; i++) colours[i] = inv[(unsigned char)order[i]];
        colours[n] = 0;
        if (*R4[br]) sdo(r, st, "Turn it round: the corner to place comes to the front", R4[br], NULL);
        char cap[96] = "Put the ";
        for (int i = 0; i < n; i++) { if (i) strcat(cap, "-"); strcat(cap, colour_name(colours[i])); }
        strcat(cap, " corner in");
        sdo(r, st, cap, balg, colours);
    }
    bool ok = false;
    for (int k = 0; k < 4 && !ok; k++) {
        char m[128], cols[32]; scheme('U', k, m); renamed(&r->c, m, cols);
        ok = true; for (int i = 0; i < 5; i++) ok &= shome(cols, lp[i]);
    }
    if (!ok) fail(r, "skewb: white layer");
}
static bool last_scheme(Run *r, const Twisty *p, char m[128])
{
    for (int k = 0; k < 4; k++) {
        char cols[32]; scheme('D', k, m); renamed(p, m, cols);
        bool ok = shome(cols, "D");
        for (int i = 0; i < nsp && ok; i++) if (spieces[i].n == 3 && strchr(spieces[i].sorted, 'D')) ok = shome(cols, spieces[i].sorted);
        if (ok) return true;
    }
    fail(r, "skewb: no white layer underneath");
    return false;
}
static void last_step(Run *r, const char *key, const StrTab *table, const char (*track)[4], int nt)
{
    Stage *st = stage(r, SSTAGES, key);
    const StrRow *best = NULL; int bcost = 0, br = 0;
    for (int ri = 0; ri < 4; ri++) {
        Twisty t = r->c; skb_apply(&t, R4[ri]);
        char m[128], cols[32], mk[32]; last_scheme(r, &t, m); renamed(&t, m, cols); smasked(cols, track, nt, mk);
        const StrRow *row = strtab_get(table, "", mk);
        if (!row) continue;
        int cost = words_in(row->alg) + (ri ? 1 : 0);
        if (!best || cost < bcost) { best = row; bcost = cost; br = ri; }
    }
    if (!best) { char w[64]; snprintf(w, sizeof w, "skewb: %s case missing", key); fail(r, w); }
    if (!*best->alg) return;
    if (*R4[br]) sdo(r, st, "Turn it round: this case's way of holding it", R4[br], NULL);
    sdo(r, st, best->caption, best->alg, NULL);
}
bool solve_skewb(const Twisty *mixed, Stages *out)
{
    skb_tables();
    Run *r = malloc(sizeof *r); r->out = out; r->c = *mixed;
    bool ok = !setjmp(r->fail);
    if (ok) {
        Stage *st = stage(r, SSTAGES, "hold");
        static const char *HOLD[6] = { "", "x", "x'", "z", "z'", "x2" };
        const char *h = HOLD[5];
        for (int i = 0; i < 6; i++) { Twisty t = r->c; skb_apply(&t, HOLD[i]); h = HOLD[i]; if (skb_centre(&t, 'U') == 'U') break; }
        if (*h) sdo(r, st, "Turn it: white on top", h, NULL);
        slayer(r);
        sdo(r, stage(r, SSTAGES, "over"), "Turn it over: yellow on top", "x2", NULL);
        char all[14][4]; int na = 0, nc = 0; char corners[9][4];
        for (int i = 0; i < nsp; i++) strcpy(all[na++], spieces[i].sorted);
        for (int i = 0; i < na; i++) if (strlen(all[i]) == 3) strcpy(corners[nc++], all[i]);
        strcpy(corners[nc++], "D");
        last_step(r, "corners", &SKB_CORNERS, corners, nc);
        last_step(r, "centres", &SKB_CENTRES, all, na);
        if (!tw_solved(&r->c)) fail(r, "skewb: not solved");
    }
    free(r);
    return ok;
}
