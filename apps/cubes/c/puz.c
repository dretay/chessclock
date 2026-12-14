/* Cube school: the puzzles as the app sees them, their pieces for drawing, the scrambles, and lessons. See puz.h. */
#include "puz.h"
/* CUBES_ONLY3: the 3x3 (and 2x2) beginner methods only, none of the other puzzles' code and tables (the STM32: its
   flash; cubes.c's Settings then offers no puzzles or methods) */
#include "../fx/cubefx.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const GeomPiece MGX_PIECES[], FTO_PIECES[];
extern const int MGX_NPIECES, FTO_NPIECES;
extern const GeomFace MGX_FACES[], FTO_FACES[];
extern const float MGX_V[], FTO_V[], MGX_NORMALS[12][3], FTO_NORMALS[8][3], MGX_CUT, FTO_CUT;
extern const uint32_t MGX_RGB[12], FTO_RGB[8];

static const uint32_t BODY = 0x16161a;
static uint32_t cube_rgb(char f)                            /* puzzle.COLOURS */
{
    switch (f) { case 'U': return 0xf5f5f0; case 'D': return 0xffd200; case 'F': return 0x009b48; case 'B': return 0x0046ad; case 'R': return 0xcd1630; default: return 0xff5800; }
}

bool puz_of_code(const char *code, PuzType *type, int *n)
{
    *n = 0;
    switch (code[0]) {
    case '2': case '3': case '4': case '5': *type = P_CUBE; *n = code[0] - '0'; return true;
    case 'P': *type = P_PYR; return true;
    case 'S': *type = P_SKB; return true;
    case 'M': *type = P_MGX; return true;
    case 'O': *type = P_FTO; return true;
    case 'Q': *type = P_SQ1; return true;
    }
    return false;
}
void puz_new(Puz *p, PuzType type, int n)
{
    memset(p, 0, sizeof *p); p->type = type; p->n = n;
    switch (type) {
    case P_CUBE: cube_init(&p->m.cube, n); if (n % 2 == 0) strcpy(p->m.cube.ref, "UFR"); break;   /* (no centres: which way up it is) */
#ifndef CUBES_ONLY3
    case P_PYR: pyr_init(&p->m.tw); break;
    case P_SKB: skb_init(&p->m.tw); break;
    case P_MGX: mgx_init(&p->m.mgx); break;
    case P_FTO: fto_init(&p->m.fto); break;
    case P_SQ1: sq1_init(&p->m.sq1); break;
#else
    default: break;
#endif
    }
}
bool puz_apply(Puz *p, const char *moves)
{
    switch (p->type) {
    case P_CUBE: {
        Seq s; s.n = 0; seq_split(&s, moves);
        for (int i = 0; i < s.n; i++) { Move m; if (!cube_move(&p->m.cube, s.m[i], &m)) return false; cube_apply_move(&p->m.cube, &m); }
        return true;
    }
#ifndef CUBES_ONLY3
    case P_PYR: return pyr_apply(&p->m.tw, moves);
    case P_SKB: return skb_apply(&p->m.tw, moves);
    case P_MGX: return mgx_apply(&p->m.mgx, moves);
    case P_FTO: return fto_apply(&p->m.fto, moves);
    case P_SQ1: return sq1_apply(&p->m.sq1, moves);
#else
    default: break;
#endif
    }
    return false;
}

/* ---------------------------------------------------------------- the Pyraminx's frame (pyraminx.py: drawn with U up, B behind) */
static const int8_t PV[4][3] = { {1,1,1}, {-1,-1,1}, {1,-1,-1}, {-1,1,-1} };     /* U L R B */
static const char PV_NAME[] = "ULRB";
static double FRAME[3][3];
static void unit(double *v) { double n = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); for (int i = 0; i < 3; i++) v[i] /= n; }
static double dot3(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void frame_init(void)
{
    if (FRAME[1][0] != 0) return;
    double ey[3] = { 1, 1, 1 }, b[3] = { -1, 1, -1 }; unit(ey); unit(b);
    double d = dot3(b, ey); for (int i = 0; i < 3; i++) b[i] -= d * ey[i];
    unit(b);
    double ez[3] = { -b[0], -b[1], -b[2] };
    double ex[3] = { ey[1] * ez[2] - ey[2] * ez[1], ey[2] * ez[0] - ey[0] * ez[2], ey[0] * ez[1] - ey[1] * ez[0] };
    memcpy(FRAME[0], ex, sizeof ex); memcpy(FRAME[1], ey, sizeof ey); memcpy(FRAME[2], ez, sizeof ez);
}
static void to_render(const double *v, double *out) { double t[3]; for (int i = 0; i < 3; i++) t[i] = dot3(FRAME[i], v); memcpy(out, t, sizeof t); }
#ifndef CUBES_ONLY3
/* the FTO's: tilted back about x, white's face to the upper front */
static void tilt(const double *p, double *out)
{
    double A = -atan(sqrt(2.0)), c = cos(A), s = sin(A);
    double t[3] = { p[0], c * p[1] + s * p[2], -s * p[1] + c * p[2] };
    memcpy(out, t, sizeof t);
}
#endif

/* ---------------------------------------------------------------- turns */
static int mgx_amount(const char *s) { return !strcmp(s, "2") ? 2 : !strcmp(s, "2'") ? -2 : !strcmp(s, "'") ? -1 : 1; }
static void split_suffix(const char *m, const char *chars, char *b, char *s)
{
    int n = (int)strlen(m), k = n;
    while (k && strchr(chars, m[k - 1])) k--;
    memcpy(b, m, (size_t)k); b[k] = 0; strcpy(s, m + k);
}
static int face_of(const char *const *names, int n, const char *b) { for (int i = 0; i < n; i++) if (!strcmp(names[i], b)) return i; return -1; }
void puz_turn_spec(const Puz *p, const char *move, float axis[3], float *lo, float *hi, float *angle)
{
    axis[0] = axis[1] = axis[2] = 0; *lo = -9; *hi = 9; *angle = 0;
    char b[MOVE_LEN], s[MOVE_LEN];
    switch (p->type) {
    case P_CUBE: { Move m; if (cube_move(&p->m.cube, move, &m)) turn_spec(&p->m.cube, &m, axis, lo, hi, angle); return; }
    case P_PYR: {
        frame_init();
        split_suffix(move, "'", b, s); int q = *s ? -1 : 1, thr; char corner;
        if (!strcmp(b, "y")) { corner = 'U'; thr = -99; }
        else if (!strcmp(b, "x")) { corner = 'R'; thr = -99; q = -q; }
        else { corner = (char)(b[0] >= 'a' ? b[0] - 32 : b[0]); thr = b[0] >= 'a' ? 6 : 2; }
        const char *c = strchr(PV_NAME, corner); if (!c) return;
        const int8_t *v = PV[c - PV_NAME]; double u[3] = { v[0], v[1], v[2] }, r[3]; unit(u); to_render(u, r);
        for (int i = 0; i < 3; i++) axis[i] = (float)r[i];
        *lo = thr == 6 ? 0.9f : thr == 2 ? 0.3f : -9.0f; *angle = (float)(-q * 2 * M_PI / 3);
        return;
    }
    case P_SKB: {
        split_suffix(move, "'2", b, s); int q = !strcmp(s, "2") ? 2 : !strcmp(s, "'") ? -1 : 1;
        if (strlen(b) == 1 && strchr("xyz", b[0])) { axis[b[0] - 'x'] = 1; *angle = (float)(-q * M_PI / 2); return; }
        static const char *AX[8] = { "UFR", "UFL", "UBR", "UBL", "DFR", "DFL", "DBR", "DBL" };
        int k = face_of(AX, 8, b); if (k < 0) return;
        float x = k % 2 ? -1.0f : 1.0f, y = k < 4 ? 1.0f : -1.0f, z = k % 4 < 2 ? 1.0f : -1.0f, n = sqrtf(3);
        axis[0] = x / n; axis[1] = y / n; axis[2] = z / n; *lo = 0.01f; *angle = (float)(-q * 2 * M_PI / 3);
        return;
    }
#ifndef CUBES_ONLY3
    case P_MGX: {
        split_suffix(move, "'2", b, s); int q = mgx_amount(s);
        if (!strcmp(b, "x")) { axis[0] = 1; *angle = (float)M_PI; return; }
        int f = !strcmp(b, "y") ? face_of(MGX_FACE_NAMES, 12, "U") : face_of(MGX_FACE_NAMES, 12, b); if (f < 0) return;
        memcpy(axis, MGX_NORMALS[f], sizeof(float) * 3);
        if (strcmp(b, "y")) *lo = MGX_CUT;
        *angle = (float)(-q * 2 * M_PI / 5);
        return;
    }
    case P_FTO: {
        if (!strcmp(move, "x2")) { axis[0] = 1; *angle = (float)M_PI; return; }
        split_suffix(move, "'", b, s); int q = *s ? -1 : 1;
        int f = face_of(FTO_FACE_NAMES, 8, b); if (f < 0) return;
        double nv[3] = { FTO_NORMALS[f][0], FTO_NORMALS[f][1], FTO_NORMALS[f][2] }, t[3]; tilt(nv, t);
        for (int i = 0; i < 3; i++) axis[i] = (float)t[i];
        *lo = FTO_CUT; *angle = (float)(-q * 2 * M_PI / 3);
        return;
    }
#else
    default: break;
#endif
    case P_SQ1: {
        const double H = 1.0 / 3;
        if (!strcmp(move, "/")) { double t = 105 * M_PI / 180; axis[0] = (float)sin(t); axis[2] = (float)-cos(t); *lo = 0.02f; *angle = (float)M_PI; return; }
        int a = 0, c = 0; sscanf(move, "(%d,%d)", &a, &c);
        *lo = (float)(0.5 * H + 0.2);
        if (c == 0) { axis[1] = 1; *angle = (float)(-a * M_PI / 6); }
        else { axis[1] = -1; *angle = (float)(-c * M_PI / 6); }
        return;
    }
    }
}
int puz_parts(const Puz *p, const char *move, char parts[2][MOVE_LEN])
{
    int a = 0, b = 0;
    if (p->type == P_SQ1 && strcmp(move, "/") && sscanf(move, "(%d,%d)", &a, &b) == 2 && a && b) {
        snprintf(parts[0], MOVE_LEN, "(%d,0)", a); snprintf(parts[1], MOVE_LEN, "(0,%d)", b);
        return 2;
    }
    snprintf(parts[0], MOVE_LEN, "%s", move);
    return 1;
}
void puz_invert(const Puz *p, const char *m, char *out)
{
    char b[MOVE_LEN], s[MOVE_LEN];
    switch (p->type) {
    case P_MGX:
        split_suffix(m, "'2", b, s);
        snprintf(out, MOVE_LEN, "%s%s", b, !*s ? "'" : !strcmp(s, "'") ? "" : !strcmp(s, "2") ? "2'" : "2");
        return;
    case P_SQ1: {
        int a, c;
        if (!strcmp(m, "/") || sscanf(m, "(%d,%d)", &a, &c) != 2) { snprintf(out, MOVE_LEN, "%s", m); return; }
        int wa = ((-a % 12) + 12) % 12, wc = ((-c % 12) + 12) % 12;
        snprintf(out, MOVE_LEN, "(%d,%d)", wa > 6 ? wa - 12 : wa, wc > 6 ? wc - 12 : wc);
        return;
    }
    case P_FTO: if (!strcmp(m, "x2")) { snprintf(out, MOVE_LEN, "%s", m); return; } break;
    case P_PYR: break;
    default: move_invert(m, out); return;                   /* (puzzle.invert: a half turn is its own) */
    }
    int n = (int)strlen(m);
    if (n && m[n - 1] == '\'') snprintf(out, MOVE_LEN, "%.*s", n - 1, m); else snprintf(out, MOVE_LEN, "%s'", m);
}
bool puz_is_rotation(const Puz *p, const char *m)
{
    char b[MOVE_LEN], s[MOVE_LEN];
    switch (p->type) {
    case P_CUBE: return strchr("xyz", m[0]) != NULL;
    case P_PYR: split_suffix(m, "'", b, s); return !strcmp(b, "x") || !strcmp(b, "y");
    case P_SKB: split_suffix(m, "'2", b, s); return strlen(b) == 1 && strchr("xyz", b[0]);
    case P_MGX: split_suffix(m, "'2", b, s); return !strcmp(b, "x") || !strcmp(b, "y");
    case P_FTO: return !strcmp(m, "x2");
    case P_SQ1: return false;
    }
    return false;
}

/* ---------------------------------------------------------------- in words */
static const char *cube_face_word(char f)
{
    switch (f) { case 'R': return "right"; case 'L': return "left"; case 'U': return "top"; case 'D': return "bottom"; case 'F': return "front"; case 'B': return "back"; }
    return NULL;
}
static void describe_cube(const char *m, char *out, int size)
{
    char b[MOVE_LEN], q[MOVE_LEN];
    int n = (int)strlen(m); snprintf(b, sizeof b, "%s", m);
    while (n && (b[n - 1] == '\'' || b[n - 1] == '2')) b[--n] = 0;
    strcpy(q, m[strlen(m) - 1] == '2' ? "2" : m[strlen(m) - 1] == '\'' ? "'" : "");
    int qi = !strcmp(q, "") ? 0 : !strcmp(q, "'") ? 1 : 2;
    if (strlen(b) == 1 && strchr("xyz", b[0])) {
        static const char *W[3][3] = {
            { "whole cube: tip the front up", "whole cube: tip the front down", "whole cube: turn it over" },
            { "whole cube: turn it left", "whole cube: turn it right", "whole cube: turn it around" },
            { "whole cube: roll it right", "whole cube: roll it left", "whole cube: roll it over" } };
        snprintf(out, (size_t)size, "%s", W[b[0] - 'x'][qi]); return;
    }
    if (strlen(b) == 1 && strchr("MES", b[0])) {
        static const char *W[3][3] = {
            { "middle slice: the front goes down", "middle slice: the front goes up", "middle slice, half turn" },
            { "equator slice: the front goes right", "equator slice: the front goes left", "equator slice, half turn" },
            { "standing slice, clockwise", "standing slice, counter-clockwise", "standing slice, half turn" } };
        snprintf(out, (size_t)size, "%s", W[strchr("MES", b[0]) - "MES"][qi]); return;
    }
    static const char *WAY[3] = { ", clockwise", ", counter-clockwise", ", half turn" };
    if (b[0] >= '0' && b[0] <= '9') {
        char layers[16]; if (b[0] == '3') strcpy(layers, "three"); else snprintf(layers, sizeof layers, "%c", b[0]);
        snprintf(out, (size_t)size, "%s %s layers%s", cube_face_word(b[1]) ? cube_face_word(b[1]) : "", layers, WAY[qi]); return;
    }
    char up = (char)(b[0] >= 'a' && b[0] <= 'z' ? b[0] - 32 : b[0]);
    const char *w = cube_face_word(up);
    char face[48];
    if (!w) snprintf(face, sizeof face, "%s", b);
    else if (b[strlen(b) - 1] == 'w') snprintf(face, sizeof face, "%s two layers", w);
    else if (b[0] >= 'a' && b[0] <= 'z') snprintf(face, sizeof face, "%s inner slice", w);
    else snprintf(face, sizeof face, "%s face", w);
    snprintf(out, (size_t)size, "%s%s", face, WAY[qi]);
}
void puz_describe(const Puz *p, const char *m, char *out, int size)
{
    char b[MOVE_LEN], s[MOVE_LEN];
    switch (p->type) {
    case P_CUBE: describe_cube(m, out, size); return;
    case P_PYR: {
        split_suffix(m, "'", b, s); bool ccw = *s;
        if (!strcmp(b, "y")) { snprintf(out, (size_t)size, "whole puzzle: turn it %s", ccw ? "right" : "left"); return; }
        if (!strcmp(b, "x")) { snprintf(out, (size_t)size, "whole puzzle: back corner %s", ccw ? "down" : "up to the top"); return; }
        static const char *W[4] = { "top", "left", "right", "back" };
        char up = (char)(b[0] >= 'a' ? b[0] - 32 : b[0]); const char *c = strchr(PV_NAME, up);
        snprintf(out, (size_t)size, "%s %s, %s", c ? W[c - PV_NAME] : b, b[0] >= 'a' ? "tip" : "corner", ccw ? "anticlockwise" : "clockwise");
        return;
    }
    case P_SKB: {
        split_suffix(m, "'2", b, s);
        if (strlen(b) == 1 && strchr("xyz", b[0])) {
            int qi = !*s ? 0 : !strcmp(s, "'") ? 1 : 2;
            static const char *W[3][3] = {
                { "whole puzzle: tip the front up", "whole puzzle: tip the front down", "whole puzzle: turn it over" },
                { "whole puzzle: turn it left", "whole puzzle: turn it right", "whole puzzle: turn it around" },
                { "whole puzzle: roll it right", "whole puzzle: roll it left", "whole puzzle: roll it over" } };
            snprintf(out, (size_t)size, "%s", W[b[0] - 'x'][qi]); return;
        }
        char words[64] = "";
        for (const char *c = b; *c; c++) { if (c != b) strcat(words, "-"); strcat(words, cube_face_word(*c) ? cube_face_word(*c) : "?"); }
        snprintf(out, (size_t)size, "%s corner, %s", words, m[strlen(m) - 1] == '\'' ? "anticlockwise" : "clockwise");
        return;
    }
    case P_MGX: {
        split_suffix(m, "'2", b, s); int q = mgx_amount(s); bool two = strchr(s, '2') != NULL;
        if (!strcmp(b, "x")) { snprintf(out, (size_t)size, "whole puzzle: turn it over"); return; }
        if (!strcmp(b, "y")) { snprintf(out, (size_t)size, "whole puzzle: turn it %s%s", q > 0 ? "left" : "right", two ? ", two fifths" : ""); return; }
        static const char *N[12] = { "U", "F", "R", "BR", "BL", "L", "DR", "DL", "DBR", "DBL", "B", "D" };
        static const char *W[12] = { "top", "front", "right", "back-right", "back-left", "left", "down-right", "down-left", "down-back-right",
                                     "down-back-left", "back", "bottom" };
        int f = face_of(N, 12, b);
        snprintf(out, (size_t)size, "%s face, %s%s", f >= 0 ? W[f] : b, two ? "two fifths " : "", q > 0 ? "clockwise" : "anticlockwise");
        return;
    }
    case P_FTO: {
        if (!strcmp(m, "x2")) { snprintf(out, (size_t)size, "whole puzzle: turn it over"); return; }
        split_suffix(m, "'", b, s);
        static const char *N[8] = { "U", "F", "BR", "BL", "R", "L", "B", "D" };
        static const char *W[8] = { "upper front", "lower front", "upper right", "upper left", "lower right", "lower left", "lower back", "upper back" };
        int f = face_of(N, 8, b);
        snprintf(out, (size_t)size, "%s face, %s", f >= 0 ? W[f] : b, *s ? "anticlockwise" : "clockwise");
        return;
    }
    case P_SQ1: {
        if (!strcmp(m, "/")) { snprintf(out, (size_t)size, "slice: turn the right half over"); return; }
        int a = 0, c = 0; sscanf(m, "(%d,%d)", &a, &c);
        out[0] = 0; char bit[64];
        if (a) { snprintf(bit, sizeof bit, "top %d\xC2\xB0 %s", abs(a) * 30, a > 0 ? "clockwise" : "anticlockwise"); strncat(out, bit, (size_t)size - strlen(out) - 1); }
        if (c) { snprintf(bit, sizeof bit, "%sbottom %d\xC2\xB0 %s", a ? ", " : "", abs(c) * 30, c > 0 ? "clockwise" : "anticlockwise"); strncat(out, bit, (size_t)size - strlen(out) - 1); }
        return;
    }
    }
}

/* ---------------------------------------------------------------- home: the shortest whole-puzzle turns back to how it's held */
#ifndef CUBES_ONLY3
static bool twisty_same(const Twisty *a, const Twisty *b, bool pyr)
{
    char x[64], y[64];
    if (pyr) { pyr_colours(a, x); pyr_colours(b, y); return !strcmp(x, y); }
    return false;
}
#endif
void puz_home(const Puz *p, Seq *out)
{
    out->n = 0;
    Seq best; bool have = false;
    #define TRY(seq_) do { Seq q_ = (seq_); if (!have || q_.n < best.n) { have = true; best = q_; } } while (0)
    switch (p->type) {
    case P_CUBE: case P_SKB: {
        static const char *A[6] = { "", "x", "x'", "x2", "z", "z'" }, *B[4] = { "", "y", "y'", "y2" };
        for (int a = 0; a < 6; a++) for (int b = 0; b < 4; b++) {
            Puz t = *p; Seq q; q.n = 0;
            if (*A[a]) seq_push(&q, A[a]);
            if (*B[b]) seq_push(&q, B[b]);
            for (int i = 0; i < q.n; i++) puz_apply(&t, q.m[i]);
            bool ok;
            if (p->type == P_CUBE) ok = cube_centre(&t.m.cube, 'U') == 'U' && cube_centre(&t.m.cube, 'F') == 'F';
#ifndef CUBES_ONLY3
            else { static const int8_t U[3] = { 0, 1, 0 }, F[3] = { 0, 0, 1 }; ok = tw_at(&t.m.tw, U, U) == 'U' && tw_at(&t.m.tw, F, F) == 'F'; }
#else
            else ok = false;
#endif
            if (ok) TRY(q);
        }
        break;
    }
#ifndef CUBES_ONLY3
    case P_PYR: {
        static const char *A[3] = { "", "x", "x'" }, *B[3] = { "", "y", "y'" };
        Puz s; puz_new(&s, P_PYR, 0);
        for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) for (int c = 0; c < 3; c++) {
            Puz t = *p; Seq q; q.n = 0;
            if (*A[a]) seq_push(&q, A[a]);
            if (*B[b]) seq_push(&q, B[b]);
            if (*A[c]) seq_push(&q, A[c]);
            for (int i = 0; i < q.n; i++) puz_apply(&t, q.m[i]);
            if (twisty_same(&t.m.tw, &s.m.tw, true)) TRY(q);
        }
        break;
    }
    case P_MGX: {
        static const char *A[2] = { "", "x2" }, *B[5] = { "", "y", "y2", "y2'", "y'" };
        for (int a = 0; a < 2; a++) for (int b = 0; b < 5; b++) {
            Puz t = *p; Seq q; q.n = 0;
            if (*A[a]) seq_push(&q, A[a]);
            if (*B[b]) seq_push(&q, B[b]);
            for (int i = 0; i < q.n; i++) puz_apply(&t, q.m[i]);
            if (!memcmp(t.m.mgx.c, MGX_SOLVED, MGX_NSLOT)) TRY(q);
        }
        break;
    }
    case P_FTO: {
        for (int a = 0; a < 2 && !have; a++) {
            Puz t = *p; Seq q; q.n = 0;
            if (a) { seq_push(&q, "x2"); puz_apply(&t, "x2"); }
            bool same = true;
            for (int k = 0; k < FTO_NSLOT && same; k++) same = FTO_SOLVED[t.m.fto.ids[k]] == FTO_SOLVED[k];
            if (same) TRY(q);
        }
        break;
    }
    case P_SQ1: break;                                       /* (its solve leaves it the way it's held) */
#else
    default: break;
#endif
    }
    #undef TRY
    if (have) *out = best;
}

/* ---------------------------------------------------------------- the pieces, for drawing */
static int16_t gindex[9 * 9 * 9];                            /* a piece's solved position (doubled, thirds...) -> its drawing */
static int gidx(int x, int y, int z) { return ((x + 4) * 9 + y + 4) * 9 + z + 4; }
static void face_d(int piece, int n, const double (*v)[3], uint32_t rgb, int kind)
{
    float xyz[16 * 3];
    for (int i = 0; i < n && i < 16; i++) for (int d = 0; d < 3; d++) xyz[i * 3 + d] = (float)v[i][d];
    cfx_face(piece, n < 16 ? n : 16, xyz, rgb, kind);
}
/* puzzle._rounded_square: a rounded square's corners */
static int rounded_square(const double *c, const double *u, const double *v, double half, double radius, double (*out)[3])
{
    static const int CS[4][3] = { {1,1,0}, {-1,1,90}, {-1,-1,180}, {1,-1,270} };
    int n = 0;
    for (int q = 0; q < 4; q++) for (int k = 0; k < 3; k++) {
        double a = (CS[q][2] + 90.0 * k / 2) * M_PI / 180;
        double px = CS[q][0] * (half - radius) + radius * cos(a), py = CS[q][1] * (half - radius) + radius * sin(a);
        for (int i = 0; i < 3; i++) out[n][i] = c[i] + u[i] * px + v[i] * py;
        n++;
    }
    return n;
}
static void cube_geometry(int n)
{
    int k2 = n - 1;
    for (int x = -k2; x <= k2; x += 2) for (int y = -k2; y <= k2; y += 2) for (int z = -k2; z <= k2; z += 2) {
        int p[3] = { x, y, z }, mx = abs(x) > abs(y) ? abs(x) : abs(y); if (abs(z) > mx) mx = abs(z);
        if (mx != k2) continue;
        double c[3] = { x / 2.0, y / 2.0, z / 2.0 };
        int pi = cfx_piece((float)c[0], (float)c[1], (float)c[2]);
        gindex[gidx(x, y, z)] = (int16_t)pi;
        for (int f = 0; f < 6; f++) {
            const int8_t *nv = FACE_NORMAL[f];
            int ax = nv[0] ? 0 : nv[1] ? 1 : 2, o0 = ax == 0 ? 1 : 0, o1 = ax == 2 ? 1 : 2;
            double u[3] = { 0, 0, 0 }, v[3] = { 0, 0, 0 }; u[o0] = 1; v[o1] = 1;
            bool outer = p[ax] * nv[ax] == k2;
            double fc[3]; for (int i = 0; i < 3; i++) fc[i] = c[i] + nv[i] * 0.5;
            double h = outer ? 0.506 : 0.5, body[4][3];
            static const int AB[4][2] = { {1,1}, {-1,1}, {-1,-1}, {1,-1} };
            for (int k = 0; k < 4; k++) for (int i = 0; i < 3; i++) body[k][i] = fc[i] + u[i] * h * AB[k][0] + v[i] * h * AB[k][1];
            face_d(pi, 4, body, BODY, outer ? 2 : 0);
            if (outer) {
                double sc[3], st[12][3]; for (int i = 0; i < 3; i++) sc[i] = c[i] + nv[i] * 0.506;
                int m = rounded_square(sc, u, v, 0.44, 0.11, st);
                face_d(pi, m, st, cube_rgb(FACES[f]), 1);
            }
        }
    }
}
#ifndef CUBES_ONLY3
/* pyraminx._hull_faces: a convex solid's faces from its corners, each in order round it */
static int hull_faces(const double (*pts)[3], int n, int faces[][12], int *fn)
{
    int nf = 0;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) for (int k = j + 1; k < n; k++) {
        const double *a = pts[i], *b = pts[j], *c = pts[k];
        double u[3], w[3]; for (int d = 0; d < 3; d++) { u[d] = b[d] - a[d]; w[d] = c[d] - a[d]; }
        double nn[3] = { u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0] };
        if (dot3(nn, nn) < 1e-12) continue;
        double side[24]; bool le = true, ge = true;
        for (int q = 0; q < n; q++) {
            double t[3] = { pts[q][0] - a[0], pts[q][1] - a[1], pts[q][2] - a[2] };
            side[q] = dot3(nn, t); if (side[q] > 1e-9) le = false; if (side[q] < -1e-9) ge = false;
        }
        if (!le && !ge) continue;
        int on[12], no = 0; for (int q = 0; q < n; q++) if (fabs(side[q]) <= 1e-9 && no < 12) on[no++] = q;
        bool seen = false;
        for (int f = 0; f < nf && !seen; f++) {
            if (fn[f] != no) continue;
            int sorted_f[12]; memcpy(sorted_f, faces[f], sizeof(int) * (size_t)no);
            for (int x = 1; x < no; x++) for (int y = x; y > 0 && sorted_f[y] < sorted_f[y - 1]; y--) { int t = sorted_f[y]; sorted_f[y] = sorted_f[y - 1]; sorted_f[y - 1] = t; }
            seen = !memcmp(sorted_f, on, sizeof(int) * (size_t)no);
        }
        if (seen) continue;
        double cen[3] = { 0, 0, 0 };
        for (int q = 0; q < no; q++) for (int d = 0; d < 3; d++) cen[d] += pts[on[q]][d] / no;
        double e1[3], e2[3]; for (int d = 0; d < 3; d++) e1[d] = pts[on[0]][d] - cen[d];
        e2[0] = nn[1] * e1[2] - nn[2] * e1[1]; e2[1] = nn[2] * e1[0] - nn[0] * e1[2]; e2[2] = nn[0] * e1[1] - nn[1] * e1[0];
        double ang[12];
        for (int q = 0; q < no; q++) { double t[3]; for (int d = 0; d < 3; d++) t[d] = pts[on[q]][d] - cen[d]; ang[q] = atan2(dot3(e2, t), dot3(e1, t)); }
        int ord[12]; for (int q = 0; q < no; q++) ord[q] = on[q];
        for (int x = 1; x < no; x++) for (int y = x; y > 0 && ang[y] < ang[y - 1]; y--) {       /* (stable) */
            double t = ang[y]; ang[y] = ang[y - 1]; ang[y - 1] = t; int o = ord[y]; ord[y] = ord[y - 1]; ord[y - 1] = o;
        }
        memcpy(faces[nf], ord, sizeof(int) * (size_t)no); fn[nf++] = no;
    }
    return nf;
}
static double dist3(const double *a, const double *b) { double s = 0; for (int d = 0; d < 3; d++) s += (a[d] - b[d]) * (a[d] - b[d]); return sqrt(s); }
/* pyraminx._rounded: a polygon pulled in towards its middle, its corners rounded (three points each) */
static int rounded(const double (*poly)[3], int n, double inset, double radius, double (*out)[3])
{
    double cen[3] = { 0, 0, 0 }, pts[16][3], merged[16][3];
    for (int i = 0; i < n; i++) for (int d = 0; d < 3; d++) cen[d] += poly[i][d] / n;
    for (int i = 0; i < n; i++) for (int d = 0; d < 3; d++) pts[i][d] = cen[d] + (poly[i][d] - cen[d]) * inset;
    int m = 0;
    for (int i = 0; i < n; i++) {
        if (m && !(dist3(pts[i], merged[m - 1]) > radius)) for (int d = 0; d < 3; d++) merged[m - 1][d] = (merged[m - 1][d] + pts[i][d]) / 2;
        else { memcpy(merged[m], pts[i], sizeof pts[i]); m++; }
    }
    if (m > 3 && !(dist3(merged[0], merged[m - 1]) > radius)) { for (int d = 0; d < 3; d++) merged[0][d] = (merged[0][d] + merged[m - 1][d]) / 2; m--; }
    double side = 1e9;
    for (int i = 0; i < m; i++) { double s = dist3(merged[i], merged[(i + m - 1) % m]); if (s < side) side = s; }
    if (radius > side * 0.45) radius = side * 0.45;
    int k = 0;
    for (int i = 0; i < m && k + 3 <= 16; i++) {
        const double *p = merged[i], *a = merged[(i + m - 1) % m], *b = merged[(i + 1) % m];
        double da[3], db[3]; for (int d = 0; d < 3; d++) { da[d] = a[d] - p[d]; db[d] = b[d] - p[d]; }
        double la = sqrt(dot3(da, da)), lb = sqrt(dot3(db, db));
        for (int d = 0; d < 3; d++) {
            out[k][d] = p[d] + da[d] / la * radius;
            out[k + 1][d] = p[d] + (da[d] / la + db[d] / lb) * radius * 0.42;
            out[k + 2][d] = p[d] + db[d] / lb * radius;
        }
        k += 3;
    }
    return k;
}
/* a solid's faces, by its hull: on a face of the puzzle's outside (outer: that face's unit normal and its distance, and
   its colour), the body a little bigger and a raised sticker; else the body inside */
typedef bool (*OuterFn)(const double (*poly)[3], int n, double nv[3], uint32_t *rgb, double *inset, double *radius);
static void solid(const double *pos_c, const double (*pts)[3], int n, OuterFn outer, bool render, int *piece_out)
{
    double cen[3] = { 0, 0, 0 }; for (int i = 0; i < n; i++) for (int d = 0; d < 3; d++) cen[d] += pts[i][d] / n;
    double rc[3]; if (render) to_render(cen, rc); else memcpy(rc, cen, sizeof cen);
    int pi = cfx_piece((float)rc[0], (float)rc[1], (float)rc[2]);
    *piece_out = pi; (void)pos_c;
    int faces[24][12], fn[24]; int nf = hull_faces(pts, n, faces, fn);
    for (int f = 0; f < nf; f++) {
        double poly[12][3], fc[3] = { 0, 0, 0 };
        for (int q = 0; q < fn[f]; q++) { memcpy(poly[q], pts[faces[f][q]], sizeof poly[q]); for (int d = 0; d < 3; d++) fc[d] += poly[q][d] / fn[f]; }
        double nv[3]; uint32_t rgb; double inset, radius;
        if (outer(poly, fn[f], nv, &rgb, &inset, &radius)) {
            double big[12][3], lift[16][3];
            for (int q = 0; q < fn[f]; q++) for (int d = 0; d < 3; d++) big[q][d] = fc[d] + (poly[q][d] - fc[d]) * 1.012;
            int m = rounded(poly, fn[f], inset, radius, lift);
            for (int q = 0; q < m; q++) for (int d = 0; d < 3; d++) lift[q][d] += nv[d] * 0.006;
            if (render) { for (int q = 0; q < fn[f]; q++) to_render(big[q], big[q]); for (int q = 0; q < m; q++) to_render(lift[q], lift[q]); }
            face_d(pi, fn[f], big, BODY, 2);
            face_d(pi, m, lift, rgb, 1);
        } else {
            if (render) for (int q = 0; q < fn[f]; q++) to_render(poly[q], poly[q]);
            face_d(pi, fn[f], poly, BODY, 0);
        }
    }
}
static const char PFACES[] = "FLRD";                       /* (pyraminx.NORMAL's order: the faces opposite B, R, L, U) */
static const int8_t PNORMAL[4][3] = { {1,-1,1}, {-1,1,1}, {1,1,-1}, {-1,-1,-1} };
static uint32_t pyr_rgb(char f) { switch (f) { case 'F': return 0x009b48; case 'L': return 0xcd1630; case 'R': return 0x0046ad; default: return 0xffd200; } }
static bool pyr_outer(const double (*poly)[3], int n, double nv[3], uint32_t *rgb, double *inset, double *radius)
{
    double ext = 1 / sqrt(3.0);
    for (int f = 0; f < 4; f++) {
        double u[3] = { PNORMAL[f][0] / sqrt(3.0), PNORMAL[f][1] / sqrt(3.0), PNORMAL[f][2] / sqrt(3.0) };
        bool all = true; for (int q = 0; q < n && all; q++) all = fabs(dot3(poly[q], u) - ext) < 1e-6;
        if (all) { memcpy(nv, u, sizeof u); *rgb = pyr_rgb(PFACES[f]); *inset = 0.86; *radius = 0.06; }
        if (all) return true;
    }
    return false;
}
static void pyr_geometry(void)
{
    frame_init();
    #define PT(a, b, c) do { for (int d_ = 0; d_ < 3; d_++) pts[np][d_] = (PV[a][d_] + PV[b][d_] + PV[c][d_]) / 3.0; np++; } while (0)
    int piece;
    for (int v = 0; v < 4; v++) {
        int others[3], no = 0; for (int w = 0; w < 4; w++) if (w != v) others[no++] = w;
        double pts[12][3]; int np = 0;
        for (int d = 0; d < 3; d++) pts[np][d] = PV[v][d];
        np++;
        for (int i = 0; i < 3; i++) PT(v, v, others[i]);
        solid(NULL, (const double (*)[3])pts, np, pyr_outer, true, &piece);
        gindex[gidx(2 * PV[v][0], 2 * PV[v][1], 2 * PV[v][2])] = (int16_t)piece;
        np = 0;
        for (int i = 0; i < 3; i++) PT(v, v, others[i]);
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) if (PV_NAME[others[i]] < PV_NAME[others[j]]) PT(v, others[i], others[j]);
        solid(NULL, (const double (*)[3])pts, np, pyr_outer, true, &piece);
        gindex[gidx(PV[v][0], PV[v][1], PV[v][2])] = (int16_t)piece;
    }
    for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) {
        double pts[12][3]; int np = 0;
        PT(i, i, j); PT(i, j, j);
        for (int x = 0; x < 4; x++) if (x != i && x != j) PT(i, j, x);
        solid(NULL, (const double (*)[3])pts, np, pyr_outer, true, &piece);
        gindex[gidx(PV[i][0] + PV[j][0], PV[i][1] + PV[j][1], PV[i][2] + PV[j][2])] = (int16_t)piece;
    }
    {
        double pts[12][3]; int np = 0;
        for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++) for (int c = 0; c < 4; c++)
            if (PV_NAME[a] < PV_NAME[b] && PV_NAME[b] < PV_NAME[c]) PT(a, b, c);
        solid(NULL, (const double (*)[3])pts, np, pyr_outer, true, &piece);
    }
    #undef PT
}
static double skb_ext;
static bool skb_outer(const double (*poly)[3], int n, double nv[3], uint32_t *rgb, double *inset, double *radius)
{
    for (int d = 0; d < 3; d++) {
        bool all = true; for (int q = 0; q < n && all; q++) all = fabs(fabs(poly[q][d]) - 1) < 1e-9 && poly[q][d] * poly[0][d] > 0;
        if (all) {
            int8_t v[3] = { 0, 0, 0 }; v[d] = poly[0][d] > 0 ? 1 : -1;
            nv[0] = v[0]; nv[1] = v[1]; nv[2] = v[2];
            *rgb = cube_rgb(normal_face(v));
            *inset = skb_ext > 0 ? 0.84 : 0.86; *radius = skb_ext > 0 ? 0.10 : 0.12;
            return true;
        }
    }
    return false;
}
static void skb_geometry(void)
{
    /* skewb.PIECES: the corners (x, y, z each -1, 1), then the centres (FACE_NORMAL's order) */
    int piece;
    for (int x = -1; x <= 1; x += 2) for (int y = -1; y <= 1; y += 2) for (int z = -1; z <= 1; z += 2) {
        double pts[5][3] = { {0, 0, 0}, {x, y, z}, {0, y, z}, {x, 0, z}, {x, y, 0} };
        skb_ext = 1;
        solid(NULL, (const double (*)[3])pts, 5, skb_outer, false, &piece);
        gindex[gidx(x, y, z)] = (int16_t)piece;
    }
    for (int f = 0; f < 6; f++) {
        const int8_t *pos = FACE_NORMAL[f];
        int ax = pos[0] ? 0 : pos[1] ? 1 : 2, o0 = ax == 0 ? 1 : 0, o1 = ax == 2 ? 1 : 2;
        double pts[5][3] = { {0, 0, 0} };
        static const int AB[4][2] = { {1,0}, {0,1}, {-1,0}, {0,-1} };
        for (int k = 0; k < 4; k++) { pts[k + 1][0] = pts[k + 1][1] = pts[k + 1][2] = 0; pts[k + 1][ax] = pos[ax]; pts[k + 1][o0] = AB[k][0]; pts[k + 1][o1] = AB[k][1]; }
        skb_ext = 0;
        solid(NULL, (const double (*)[3])pts, 5, skb_outer, false, &piece);
        gindex[gidx(pos[0], pos[1], pos[2])] = (int16_t)piece;
    }
}
static void table_geometry(const GeomPiece *P, int np, const GeomFace *F, const float *V, const uint32_t *rgb, bool tilted)
{
    for (int i = 0; i < np; i++) {
        double c[3] = { P[i].c[0], P[i].c[1], P[i].c[2] }; if (tilted) tilt(c, c);
        int pi = cfx_piece((float)c[0], (float)c[1], (float)c[2]);
        for (int k = 0; k < P[i].n; k++) {
            const GeomFace *f = &F[P[i].first + k];
            double v[16][3];
            for (int q = 0; q < f->nv && q < 16; q++) { for (int d = 0; d < 3; d++) v[q][d] = V[(f->first + q) * 3 + d]; if (tilted) tilt(v[q], v[q]); }
            face_d(pi, f->nv, v, f->kind == 1 ? rgb[f->col] : BODY, f->kind);
        }
    }
}
/* square1.geometry */
static const double SQ_H = 1.0 / 3;
static void edge_pt(double az, double *x, double *z)
{
    double t = az * M_PI / 180, dx = sin(t), dz = -cos(t), k = 1 / (fabs(dx) > fabs(dz) ? fabs(dx) : fabs(dz));
    *x = dx * k; *z = dz * k;
}
static uint32_t sq_rgb(double az)
{
    az = fmod(az, 360); if (az < 0) az += 360;
    return az >= 315 || az < 45 ? 0x0046ad : az < 135 ? 0xcd1630 : az < 225 ? 0x009b48 : 0xff7800;
}
static int prism(const double (*outline)[2], int n, double y0, double y1, const uint32_t *cols, const uint32_t *cap, bool cap_top)
{
    double top[8][3], bot[8][3], cen[3] = { 0, 0, 0 };
    for (int i = 0; i < n; i++) {
        top[i][0] = outline[i][0]; top[i][1] = y1; top[i][2] = outline[i][1];
        bot[i][0] = outline[n - 1 - i][0]; bot[i][1] = y0; bot[i][2] = outline[n - 1 - i][1];
    }
    for (int i = 0; i < n; i++) for (int d = 0; d < 3; d++) cen[d] += (top[i][d] + bot[i][d]) / (2 * n);
    int pi = cfx_piece((float)cen[0], (float)cen[1], (float)cen[2]);
    for (int w = 0; w < 2; w++) {
        double (*poly)[3] = w ? bot : top; bool out = w ? !cap_top : cap_top;
        face_d(pi, n, (const double (*)[3])poly, BODY, 2);
        if (out && cap) {
            double r[16][3]; int m = rounded((const double (*)[3])poly, n, 0.86, 0.05, r);
            for (int q = 0; q < m; q++) r[q][1] += w ? -0.006 : 0.006;
            face_d(pi, m, (const double (*)[3])r, *cap, 1);
        }
    }
    for (int i = 0; i < n; i++) {
        double x0 = outline[i][0], z0 = outline[i][1], x1 = outline[(i + 1) % n][0], z1 = outline[(i + 1) % n][1];
        double quad[4][3] = { {x0, y1, z0}, {x1, y1, z1}, {x1, y0, z1}, {x0, y0, z0} };
        if (!cols[i]) { face_d(pi, 4, (const double (*)[3])quad, BODY, 0); continue; }
        face_d(pi, 4, (const double (*)[3])quad, BODY, 2);
        double mx = (x0 + x1) / 2, mz = (z0 + z1) / 2, nx = fabs(mx) > fabs(mz) ? 1 : 0, nz = fabs(mx) > fabs(mz) ? 0 : 1;
        nx = copysign(nx, mx); nz = copysign(nz, mz);
        double r[16][3]; int m = rounded((const double (*)[3])quad, 4, 0.86, 0.05, r);
        for (int q = 0; q < m; q++) { r[q][0] += nx * 0.006; r[q][2] += nz * 0.006; }
        face_d(pi, m, (const double (*)[3])r, cols[i], 1);
    }
    return pi;
}
static void sq1_geometry(void)
{
    static const uint8_t IDS[2][12] = { {0,0,8,1,1,9,2,2,10,3,3,11}, {4,4,12,5,5,13,6,6,14,7,7,15} };
    for (int layer = 0; layer < 2; layer++) {
        double y0 = layer ? -1.0 : SQ_H, y1 = layer ? -SQ_H : 1.0; uint32_t cap = layer ? 0xffd200 : 0xf5f5f0;
        for (int k = 0; k < 12;) {
            int p = IDS[layer][k]; double a0 = 30.0 * k + 15, pts[4][2] = { {0, 0} }; uint32_t cols[4] = { 0 };
            int n;
            if (p < 8) {
                for (int j = 0; j < 3; j++) edge_pt(a0 + 30 * j, &pts[j + 1][0], &pts[j + 1][1]);
                cols[1] = sq_rgb(a0 + 15); cols[2] = sq_rgb(a0 + 45); n = 4; k += 2;
            } else {
                for (int j = 0; j < 2; j++) edge_pt(a0 + 30 * j, &pts[j + 1][0], &pts[j + 1][1]);
                cols[1] = sq_rgb(a0 + 15); n = 3; k += 1;
            }
            gindex[p] = (int16_t)prism((const double (*)[2])pts, n, y0, y1, cols, &cap, !layer);
        }
    }
    for (int h = 0; h < 2; h++) {                               /* the middle: its halves either side of the slice */
        double a0 = h ? 105.0 + 90 : 105.0 - 90, azs[8]; int na = 0;
        azs[na++] = a0;
        for (int c = 45; c < 720; c += 90) if (a0 < c && c < a0 + 180) azs[na++] = c;
        azs[na++] = a0 + 180;
        double pts[8][2]; uint32_t cols[8];
        for (int i = 0; i < na; i++) edge_pt(azs[i], &pts[i][0], &pts[i][1]);
        for (int i = 0; i < na - 1; i++) cols[i] = sq_rgb((azs[i] + azs[i + 1]) / 2);
        cols[na - 1] = 0;
        prism((const double (*)[2])pts, na, -SQ_H, SQ_H, cols, NULL, true);
    }
}
#endif
void puz_load(const Puz *p)
{
    cfx_clear();
    for (int i = 0; i < 9 * 9 * 9; i++) gindex[i] = -1;
    switch (p->type) {
    case P_CUBE: cube_geometry(p->n); break;
#ifndef CUBES_ONLY3
    case P_PYR: pyr_geometry(); break;
    case P_SKB: skb_geometry(); break;
    case P_MGX: table_geometry(MGX_PIECES, MGX_NPIECES, MGX_FACES, MGX_V, MGX_RGB, false); break;
    case P_FTO: table_geometry(FTO_PIECES, FTO_NPIECES, FTO_FACES, FTO_V, FTO_RGB, true); break;
    case P_SQ1: sq1_geometry(); cfx_layers(0, 1, 0, (float)-SQ_H, (float)SQ_H); break;
#else
    default: break;
#endif
    }
}
int puz_piece_for(const Puz *p, const char *focus)
{
    if (!focus || !*focus) return -1;
    switch (p->type) {
    case P_CUBE: {
        int k2 = p->n - 1, v[3] = { 0, 0, 0 };
        for (const char *c = focus; *c; c++) { int f = face_index(*c); if (f < 0) return -1; for (int i = 0; i < 3; i++) v[i] += FACE_NORMAL[f][i]; }
        for (int i = 0; i < 3; i++) { v[i] *= k2; if (v[i] < -4 || v[i] > 4) return -1; }
        return gindex[gidx(v[0], v[1], v[2])];
    }
    case P_PYR: {
        if (strlen(focus) != 2) return -1;
        for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) {
            char fs[3] = { 0 }; int n = 0;                       /* (an edge's faces: those opposite the other two corners) */
            static const char OPP[] = "DRLF";
            for (int x = 0; x < 4; x++) if (x != i && x != j) fs[n++] = OPP[x];
            if ((fs[0] == focus[0] && fs[1] == focus[1]) || (fs[0] == focus[1] && fs[1] == focus[0]))
                return gindex[gidx(PV[i][0] + PV[j][0], PV[i][1] + PV[j][1], PV[i][2] + PV[j][2])];
        }
        return -1;
    }
    case P_SKB: {
        int n = (int)strlen(focus);
        if (n == 1) { int f = face_index(focus[0]); return f < 0 ? -1 : gindex[gidx(FACE_NORMAL[f][0], FACE_NORMAL[f][1], FACE_NORMAL[f][2])]; }
        int v[3] = { 0, 0, 0 };
        for (const char *c = focus; *c; c++) { int f = face_index(*c); if (f < 0) return -1; for (int i = 0; i < 3; i++) v[i] += FACE_NORMAL[f][i]; }
        return n == 3 ? gindex[gidx(v[0], v[1], v[2])] : -1;
    }
#ifndef CUBES_ONLY3
    case P_MGX: {
        uint8_t want[3]; int nw = 0; char buf[FOCUS_LEN]; snprintf(buf, sizeof buf, "%s", focus);
        for (char *t = strtok(buf, ","); t && nw < 3; t = strtok(NULL, ",")) { int f = face_of(MGX_FACE_NAMES, 12, t); if (f < 0) return -1; want[nw++] = (uint8_t)f; }
        for (int pc = 0; pc < 64; pc++) {
            uint8_t have[3]; int n = 0;
            for (int k = 0; k < MGX_NSLOT; k++) if (MGX_SLOT_PIECE[k] == pc && n < 3) have[n++] = MGX_SOLVED[k];
            if (n != nw || !n) continue;
            int cnt[12] = { 0 }; for (int i = 0; i < n; i++) { cnt[have[i]]++; cnt[want[i]]--; }
            bool same = true; for (int i = 0; i < 12; i++) same &= cnt[i] == 0;
            if (same) return pc;
        }
        return -1;
    }
    case P_FTO: { int k = atoi(focus); return k >= 0 && k < FTO_NSLOT ? FTO_SLOT_PIECE[k] : -1; }
#else
    default: break;
#endif
    case P_SQ1: return -1;
    }
    return -1;
}
void puz_look(PuzType type, int n, PuzLook *o)
{
    static const char *const NAMES[6] = { "", "", "2\xC3\x97" "2", "3\xC3\x97" "3", "4\xC3\x97" "4", "5\xC3\x97" "5" };
    memset(o, 0, sizeof *o); o->intro = "";
    const float SPAN = 186;
    switch (type) {
    case P_CUBE:
        o->name = NAMES[n >= 2 && n <= 5 ? n : 3];
        o->scale = SPAN / n; o->persp = 9.0f + 2 * n;
        o->intro = n == 2 ? " A 2\xC3\x97" "2 is a 3\xC3\x97" "3 with only its corners: the same steps, fewer of them."
                 : n == 4 ? " A 4\xC3\x97" "4: build its centres, pair its edges, then it's a 3\xC3\x97" "3."
                 : n == 5 ? " A 5\xC3\x97" "5: build its centres, pair its edges, then it's a 3\xC3\x97" "3." : "";
        break;
    case P_PYR: o->name = "Pyraminx"; o->scale = 100; o->persp = 15; o->own_view = true; o->yaw = -0.85f; o->pitch = 0.42f; o->dy = 40;
        o->intro = " A Pyraminx: four tips, four centres, six edges, and only a few steps."; break;
    case P_SKB: o->name = "Skewb"; o->scale = SPAN / 2; o->persp = 10; o->intro = " A Skewb: a cube cut through its corners. Every turn moves half of it."; break;
    case P_MGX: o->name = "Megaminx"; o->scale = 110; o->persp = 14; o->own_view = true; o->yaw = -0.3f; o->pitch = 0.45f; o->dy = 10;
        o->intro = " A Megaminx: twelve faces, each turning a fifth."; break;
    case P_FTO: o->name = "Octahedron"; o->scale = 78; o->persp = 14; o->own_view = true; o->yaw = -0.5f; o->pitch = 0.3f; o->dy = 10;
        o->intro = " A Face Turning Octahedron: eight faces, each turning a third."; break;
    case P_SQ1: o->name = "Square-1"; o->scale = SPAN / 2; o->persp = 10; o->layers = true; o->intro = " A Square-1: the slash (/) turns half of it over."; break;
    }
}

/* ---------------------------------------------------------------- scrambles (random turns: the Python's rules, the kit's random numbers) */
static const char *Q3[3] = { "", "'", "2" };
static void scramble_cube3(krng *r, int n, Seq *out)          /* solve3.scramble: no face twice running, no X Y X on opposite faces */
{
    static const char *F = "UDFBRL", *OPP = "DUBFLR";
    out->n = 0;
    while (out->n < n) {
        char f = F[k_randrange(r, 0, 6)];
        if (out->n && out->m[out->n - 1][0] == f) continue;
        if (out->n >= 2 && out->m[out->n - 1][0] == OPP[strchr(F, f) - F] && out->m[out->n - 2][0] == f) continue;
        char m[MOVE_LEN]; snprintf(m, sizeof m, "%c%s", f, Q3[k_randrange(r, 0, 3)]); seq_push(out, m);
    }
}
static void scramble_big(krng *r, int n, Seq *out)            /* solve4/solve5.scramble */
{
    static const char *F = "UDFBRLudfbrl";
    out->n = 0;
    while (out->n < n) {
        char f = F[k_randrange(r, 0, 12)];
        if (out->n && (out->m[out->n - 1][0] | 32) == (f | 32)) continue;
        char m[MOVE_LEN]; snprintf(m, sizeof m, "%c%s", f, Q3[k_randrange(r, 0, 3)]); seq_push(out, m);
    }
}
void puz_scramble(const char *code, krng *r, Seq *out)
{
    out->n = 0;
    if (!strcmp(code, "3") || !strcmp(code, "3C") || !strcmp(code, "3R")) { scramble_cube3(r, 22, out); return; }
    if (!strcmp(code, "2") || !strcmp(code, "2O")) { scramble_cube3(r, 11, out); return; }
    if (!strcmp(code, "4") || !strcmp(code, "4Y")) { scramble_big(r, 40, out); return; }
    if (!strcmp(code, "5")) { scramble_big(r, 60, out); return; }
#ifndef CUBES_ONLY3
    char m[MOVE_LEN];
    switch (code[0]) {
    case 'P':
        while (out->n < 11) {
            char v = "ULRB"[k_randrange(r, 0, 4)];
            if (out->n && out->m[out->n - 1][0] == v) continue;
            snprintf(m, sizeof m, "%c%s", v, k_randrange(r, 0, 2) ? "'" : ""); seq_push(out, m);
        }
        for (const char *t = "ulrb"; *t; t++) { int k = k_randrange(r, 0, 3); if (k) { snprintf(m, sizeof m, "%c%s", *t, k == 1 ? "" : "'"); seq_push(out, m); } }
        return;
    case 'S': {
        static const char *WCA[4] = { "DBR", "UBL", "DFL", "DBL" };          /* (R U L B) */
        while (out->n < 11) {
            const char *v = WCA[k_randrange(r, 0, 4)];
            if (out->n) { char b[MOVE_LEN]; snprintf(b, sizeof b, "%s", out->m[out->n - 1]); int l = (int)strlen(b); if (l && b[l - 1] == '\'') b[l - 1] = 0; if (!strcmp(b, v)) continue; }
            snprintf(m, sizeof m, "%s%s", v, k_randrange(r, 0, 2) ? "'" : ""); seq_push(out, m);
        }
        return;
    }
    case 'M': {
        static const char *SUF[4] = { "", "'", "2", "2'" };
        while (out->n < 45) {
            int f = k_randrange(r, 0, 12);
            if (out->n) { char b[MOVE_LEN], s[MOVE_LEN]; split_suffix(out->m[out->n - 1], "'2", b, s); if (!strcmp(b, MGX_FACE_NAMES[f])) continue; }
            snprintf(m, sizeof m, "%s%s", MGX_FACE_NAMES[f], SUF[k_randrange(r, 0, 4)]); seq_push(out, m);
        }
        return;
    }
    case 'O':
        while (out->n < 30) {
            int f = k_randrange(r, 0, 8);
            if (out->n) { char b[MOVE_LEN], s[MOVE_LEN]; split_suffix(out->m[out->n - 1], "'", b, s); if (!strcmp(b, FTO_FACE_NAMES[f])) continue; }
            snprintf(m, sizeof m, "%s%s", FTO_FACE_NAMES[f], k_randrange(r, 0, 2) ? "'" : ""); seq_push(out, m);
        }
        return;
    case 'Q': {
        Sq1 p; sq1_init(&p);
        while (out->n < 24) {
            int a = k_randrange(r, -5, 7), b = k_randrange(r, -5, 7);
            if (!a && !b) continue;
            Sq1 t = p; snprintf(m, sizeof m, "(%d,%d)", a, b);
            if (!sq1_apply(&t, m) || !sq1_apply(&t, "/")) continue;          /* (a turn that lets the slash go) */
            p = t; seq_push(out, m); seq_push(out, "/");
        }
        return;
    }
    }
#endif
}
bool puz_solve(const char *code, const Puz *mixed, Stages *out)
{
    switch (mixed->type) {
    case P_CUBE:
#ifndef CUBES_ONLY3
        if (!strcmp(code, "3C")) return solve_cfop(&mixed->m.cube, out);
        if (!strcmp(code, "3R")) return solve_roux(&mixed->m.cube, out);
        if (!strcmp(code, "2O")) return solve_ortega(&mixed->m.cube, out);
        if (!strcmp(code, "4Y")) return solve_yau(&mixed->m.cube, out);
#endif
#ifdef CUBES_ONLY3
        return mixed->n == 2 ? solve2(&mixed->m.cube, out) : solve3(&mixed->m.cube, out);
#else
        switch (mixed->n) { case 2: return solve2(&mixed->m.cube, out); case 3: return solve3(&mixed->m.cube, out); case 4: return solve4(&mixed->m.cube, out); default: return solve5(&mixed->m.cube, out); }
#endif
#ifndef CUBES_ONLY3
    case P_PYR: return solve_pyraminx(&mixed->m.tw, out);
    case P_SKB: return solve_skewb(&mixed->m.tw, out);
    case P_MGX: return solve_megaminx(&mixed->m.mgx, out);
    case P_FTO: return solve_fto(&mixed->m.fto, out);
    case P_SQ1: return solve_square1(&mixed->m.sq1, out);
#else
    default: break;
#endif
    }
    return false;
}

/* ---------------------------------------------------------------- lessons */
void lesson_scramble(Lesson *L, const char *code, krng *r, Seq *scr)
{
    memset(L, 0, sizeof *L);
    snprintf(L->code, sizeof L->code, "%s", code);
    puz_of_code(code, &L->type, &L->n);
    puz_scramble(code, r, scr);
}
bool lesson_make(Lesson *L, const Seq *scr)
{
    PuzLook look; puz_look(L->type, L->n, &look);
    L->name = look.name;
    bool advanced = strlen(L->code) == 2;
    const char *mname = !advanced ? "Beginner" : L->code[1] == 'C' ? "CFOP" : L->code[1] == 'R' ? "Roux" : L->code[1] == 'O' ? "Ortega" : "Yau";
    snprintf(L->method, sizeof L->method, "%s method", mname);
    Puz mixed; puz_new(&mixed, L->type, L->n);
    for (int i = 0; i < scr->n; i++) puz_apply(&mixed, scr->m[i]);
    char body[400];
    if (advanced)
        snprintf(body, sizeof body, "A fresh random mix: %d turns. Then it's solved the way speedcubers do it: %s, in far "
                 "fewer turns, with an algorithm learned for each case.", scr->n, mname);
    else snprintf(body, sizeof body, "A fresh random mix: %d turns. Then it's solved one step at a time, the way a beginner learns it.%s", scr->n, look.intro);
    Stage *sc = stages_add(&L->st, "scramble", "Scrambling", body);
    char cap[32]; snprintf(cap, sizeof cap, "%d random turns", scr->n);
    stage_add(sc, cap, scr, "");
    L->ok = puz_solve(L->code, &mixed, &L->st);
    if (!L->ok) return false;
    int n = 1;
    for (int si = 0; si < L->st.n; si++) { n++; for (int pi = 0; pi < L->st.st[si].np; pi++) n += 1 + L->st.st[si].parts[pi].moves->n; }
    L->items = malloc(sizeof *L->items * (size_t)n); L->nitems = 0; L->total = 0;
    for (int si = 0; si < L->st.n; si++) {
        L->items[L->nitems++] = (Item){ IT_STAGE, (int16_t)si, -1, -1 };
        for (int pi = 0; pi < L->st.st[si].np; pi++) {
            L->items[L->nitems++] = (Item){ IT_PART, (int16_t)si, (int16_t)pi, 0 };
            const Seq *ms = L->st.st[si].parts[pi].moves;
            for (int mi = 0; mi < ms->n; mi++) L->items[L->nitems++] = (Item){ IT_MOVE, (int16_t)si, (int16_t)pi, (int16_t)mi };
            if (si) L->total += ms->n;
        }
    }
    L->items[L->nitems++] = (Item){ IT_END, -1, -1, -1 };
    return true;
}
void lesson_free(Lesson *L)
{
    stages_free(&L->st);
    free(L->items);
    memset(L, 0, sizeof *L);
}
