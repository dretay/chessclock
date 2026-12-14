/* Cube school: the 3x3's beginner method (solve3.py) and the 2x2's (solve2.py: the 3x3's corner steps). See cube.h. */
#include "cube.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *COLOUR_NAMES[6] = { "white", "yellow", "green", "blue", "red", "orange" };
const char *colour_name(char f) { int i = face_index(f); return i < 0 ? "?" : COLOUR_NAMES[i]; }

/* a white edge's place, relative to its slot held at the front-top: (piece, white sticker's normal) -> the turns */
static const struct { int8_t p[3], nv[3]; const char *alg; } CROSS[] = {
    { {0,2,2}, {0,1,0}, "" }, { {-2,0,2}, {-1,0,0}, "F" }, { {0,-2,2}, {0,-1,0}, "F2" }, { {2,0,2}, {1,0,0}, "F'" },
    { {-2,-2,0}, {0,-1,0}, "D F2" }, { {0,-2,-2}, {0,-1,0}, "D2 F2" }, { {2,-2,0}, {0,-1,0}, "D' F2" },
    { {-2,-2,0}, {-1,0,0}, "L' F L" }, { {-2,0,-2}, {-1,0,0}, "U2 B' U2" }, { {-2,0,-2}, {0,0,-1}, "U L U'" },
    { {-2,0,2}, {0,0,1}, "U L' U'" }, { {2,-2,0}, {1,0,0}, "R F' R'" }, { {2,0,-2}, {0,0,-1}, "U' R' U" },
    { {2,0,-2}, {1,0,0}, "U2 B U2" }, { {2,0,2}, {0,0,1}, "U' R U" }, { {0,-2,-2}, {0,0,-1}, "L D L' F" },
    { {0,-2,2}, {0,0,1}, "F' U' R U" }, { {0,2,2}, {0,0,1}, "F U' R U" },
};
static const char *cross_alg(const int8_t p[3], const int8_t nv[3])
{
    for (size_t i = 0; i < sizeof CROSS / sizeof CROSS[0]; i++) if (!memcmp(CROSS[i].p, p, 3) && !memcmp(CROSS[i].nv, nv, 3)) return CROSS[i].alg;
    return NULL;
}
static int words(const char *s) { int n = 0; Seq q; q.n = 0; seq_split(&q, s); n = q.n; return n; }

#define SEXY_DOWN "R' D' R D"
#define RIGHT_EDGE "U R U' R' U' F' U F"
#define LEFT_EDGE "U' L' U L U F U' F'"
#define YELLOW_CROSS "F R U R' U' F'"
#define SUNE "R U R' U R U2 R' U"
#define CORNER_CYCLE "U R U' L' U R' U' L"

static const StageText STAGES[] = {
    { "cross", "White cross",
      "Hold white on top. Bring each white edge up beside the white centre, its other colour matching "
      "the centre below it." },
    { "corners", "White corners",
      "Turn the bottom until a white corner sits under its slot, then repeat R' D' R D until it pops "
      "into place, white on top." },
    { "middle", "Middle layer",
      "Turn the cube over: yellow on top. Find a top edge with no yellow, line its front colour up with "
      "its centre, then drop it down to the side its top colour matches." },
    { "ycross", "Yellow cross",
      "Make a yellow cross on top: from a dot, an L (held top-left) or a line (held level), F R U R' U' F' "
      "moves it on a shape at a time." },
    { "yedges", "Yellow edges",
      "Turn the top so two edges match their centres, hold them at the back and right, and swap the "
      "other two." },
    { "ycorners", "Place corners",
      "Find a yellow corner already in its right place (twisted is fine), hold it front-right, and cycle "
      "the other three." },
    { "twist", "Twist corners",
      "Repeat R' D' R D until the front-right corner shows yellow on top, then turn the TOP to bring the "
      "next one there. The cube looks broken halfway: trust it." },
    { "layer", "White layer",                                /* (solve2.py adds it to solve3.STAGE_INFO) */
      "A 2×2 has no centres: put any white corner on top, white up, and build around it. "
      "Bring each other white corner under its slot and repeat R' D' R D, as on the 3×3." },
    { NULL, NULL, NULL },
};

/* ---------------------------------------------------------------- the solver's parts */
static bool true_(Solver *s) { (void)s; return true; }
static bool cross_ok_(Solver *s);
static void no_oll_parity(Solver *s, Stage *st) { (void)st; solver_fail(s, "an odd yellow cross (a 3x3 can't have one)"); }
static void no_pll_parity(Solver *s, Stage *st) { (void)st; solver_fail(s, "parity"); }

void solver_init(Solver *s, const Cube *c, Stages *out)
{
    memset(s, 0, sizeof *s);
    s->c = *c; s->k = c->k2; s->out = out; s->live = true;
    s->cross_ok = cross_ok_; s->top_edges_ok = NULL; s->top_parity_ok = true_;
    s->oll_parity = no_oll_parity; s->pll_parity = no_pll_parity;
}
void solver_fail(Solver *s, const char *why)
{
    fprintf(stderr, "cubes: %s\n", why);
    longjmp(s->fail, 1);
}
Stage *solver_stage(Solver *s, const char *key)
{
    const char *title = key, *body = "";
    for (const StageText *t = STAGES; t->key; t++) if (!strcmp(t->key, key)) { title = t->title; body = t->body; }
    if (s->texts) for (const StageText *t = s->texts; t->key; t++) if (!strcmp(t->key, key)) { title = t->title; body = t->body; }
    return stages_add(s->out, key, title, body);
}
void solver_do_seq(Solver *s, Stage *st, const char *caption, const Seq *moves, const char *focus)
{
    Seq m = *moves; seq_simplify(&m);
    if (s->on_moves) s->on_moves(s, &m);
    if (s->live) cube_apply_seq(&s->c, &m);
    stage_add(st, caption, &m, focus && *focus ? focus : s->live ? s->focus : "");
}
void solver_do(Solver *s, Stage *st, const char *caption, const char *moves, const char *focus)
{
    Seq m; m.n = 0; seq_split(&m, moves); solver_do_seq(s, st, caption, &m, focus);
}
static void set_focus(Solver *s, const char *f) { snprintf(s->focus, sizeof s->focus, "%s", f ? f : ""); }

/* the piece with exactly these colours: its position, and each colour's normal (in a, b, c's order) */
bool solver_find(Solver *s, char a, char b, char c, int8_t pos[3], int8_t nvs[3][3], char cols[3])
{
    char want[4] = { a, b, c, 0 }; int n = c ? 3 : 2; want[n] = 0;
    char sw[4]; memcpy(sw, want, 4);
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (sw[j] < sw[i]) { char t = sw[i]; sw[i] = sw[j]; sw[j] = t; }
    Piece ps[CUBE_STICKERS]; int np = cube_pieces(&s->c, ps);
    for (int i = 0; i < np; i++) {
        char got[4]; if (ps[i].n != n) continue;
        piece_sorted(&ps[i], got);
        if (strcmp(got, sw)) continue;
        memcpy(pos, ps[i].p, 3);
        for (int w = 0; w < n; w++) for (int j = 0; j < n; j++) if (ps[i].f[j] == want[w]) memcpy(nvs[w], ps[i].nv[j], 3);
        if (cols) memcpy(cols, want, 3);
        return true;
    }
    solver_fail(s, "no such piece");
    return false;
}
char solver_face_of(Solver *s, char colour)
{
    for (int i = 0; i < 6; i++) if (cube_centre(&s->c, FACES[i]) == colour) return FACES[i];
    return 0;
}
void solver_turn_to_front(Solver *s, Stage *st, char colour, const char *caption)
{
    char f = solver_face_of(s, colour);
    const char *m = f == 'F' ? "" : f == 'R' ? "y" : f == 'B' ? "y2" : f == 'L' ? "y'" : NULL;
    if (!m) solver_fail(s, "turn_to_front: not a side");
    if (*m) {
        char cap[96];
        if (caption) snprintf(cap, sizeof cap, "%s", caption); else snprintf(cap, sizeof cap, "Turn the cube: %s in front", colour_name(colour));
        solver_do(s, st, cap, m, NULL);
    }
}
static int sgn(int v) { return (v > 0) - (v < 0); }
void solver_front_slot_to(Solver *s, Stage *st, int px, int pz, const char *caption)
{
    int x = sgn(px), z = sgn(pz);
    const char *m;
    if (x && z) m = x == 1 && z == 1 ? "" : x == 1 ? "y" : z == -1 ? "y2" : "y'";
    else m = z == 1 ? "" : x == 1 ? "y" : z == -1 ? "y2" : "y'";
    if (*m) solver_do(s, st, caption, m, NULL);
}
static void check(Solver *s, bool ok, const char *name) { if (!ok) { char w[64]; snprintf(w, sizeof w, "stage %s didn't finish", name); solver_fail(s, w); } }
static bool piece_at(const Cube *c, int x, int y, int z, const char *colours)
{
    Piece ps[CUBE_STICKERS]; int n = cube_pieces(c, ps);
    const Piece *p = pieces_at(ps, n, x, y, z);
    char want[4]; snprintf(want, sizeof want, "%s", colours); int wn = (int)strlen(want);
    for (int i = 0; i < wn; i++) for (int j = i + 1; j < wn; j++) if (want[j] < want[i]) { char t = want[i]; want[i] = want[j]; want[j] = t; }
    char got[4] = ""; if (p) piece_sorted(p, got);
    return !strcmp(got, want);
}

/* ---------------------------------------------------------------- the stages */
static bool cross_ok_(Solver *s)
{
    for (int i = 2; i < 6; i++) {
        char f = FACES[i], col = cube_centre(&s->c, f); const int8_t *nv = FACE_NORMAL[i];
        if (cube_colour_at3(&s->c, nv[0] * 2, 2, nv[2] * 2, 0, 1, 0) != 'U' || cube_colour_at3(&s->c, nv[0] * 2, 2, nv[2] * 2, nv[0], nv[1], nv[2]) != col) return false;
    }
    return true;
}
static const char SIDES[] = "FRBL";
void solver_cross(Solver *s)
{
    Stage *st = solver_stage(s, "cross");
    char done[5] = ""; int nd = 0;
    while (nd < 4) {
        int best_cost = -1; char best_col = 0;
        for (int i = 0; i < 4; i++) {
            char col = SIDES[i]; if (strchr(done, col)) continue;
            int8_t p[3], nvs[3][3]; solver_find(s, 'U', col, 0, p, nvs, NULL);
            char f = solver_face_of(s, col); int q = (int)(strchr(SIDES, f) - SIDES);
            int8_t rp[3], rn[3]; memcpy(rp, p, 3); memcpy(rn, nvs[0], 3);
            for (int j = 0; j < q; j++) { rot90(rp, 1, -1); rot90(rn, 1, -1); }
            const char *alg = cross_alg(rp, rn);
            int cost = alg ? words(alg) : 9;
            if (best_cost < 0 || cost < best_cost) { best_cost = cost; best_col = col; }
        }
        char col = best_col, fo[3] = { 'U', col, 0 }; set_focus(s, fo);
        int8_t pos[3], nvs[3][3]; solver_find(s, 'U', col, 0, pos, nvs, NULL);
        if (pos[1] == 2) {
            int8_t n[3] = { 0, 0, 0 };
            if (pos[2] > 0) n[2] = 1; else if (pos[2] < 0) n[2] = -1; else if (pos[0] > 0) n[0] = 1; else n[0] = -1;
            if (solver_face_of(s, col) != normal_face(n)) {
                solver_front_slot_to(s, st, pos[0], pos[2], "Turn the cube: the stray white edge in front");
                char cap[96]; snprintf(cap, sizeof cap, "Lift the %s edge out of the top", colour_name(col));
                solver_do(s, st, cap, "F2", NULL);
            }
        }
        char cap[96]; snprintf(cap, sizeof cap, "Turn the cube: %s centre in front", colour_name(col));
        solver_turn_to_front(s, st, col, cap);
        solver_find(s, 'U', col, 0, pos, nvs, NULL);
        const char *alg = cross_alg(pos, nvs[0]);
        if (!alg) solver_fail(s, "cross: no case");
        snprintf(cap, sizeof cap, "Bring the white-%s edge up beside its centre", colour_name(col));
        solver_do(s, st, cap, alg, NULL);
        done[nd++] = col; done[nd] = 0;
    }
    check(s, s->cross_ok(s), "cross");
}
static bool corner_ok(Solver *s, char a, char b)
{
    int8_t p[3], nvs[3][3]; solver_find(s, 'U', a, b, p, nvs, NULL);
    const int8_t *fa = FACE_NORMAL[face_index(solver_face_of(s, a))], *fb = FACE_NORMAL[face_index(solver_face_of(s, b))];
    return nvs[0][0] == 0 && nvs[0][1] == 1 && nvs[0][2] == 0 && !memcmp(nvs[1], fa, 3) && !memcmp(nvs[2], fb, 3);
}
static const char PAIRS[4][2] = { {'F','R'}, {'R','B'}, {'B','L'}, {'L','F'} };
void solver_corners(Solver *s, Stage *st)
{
    if (!st) st = solver_stage(s, "corners");
    int k = s->k;
    for (int it = 0; it < 8; it++) {
        int todo[4], nt = 0, y[4];
        for (int i = 0; i < 4; i++) if (!corner_ok(s, PAIRS[i][0], PAIRS[i][1])) todo[nt++] = i;
        if (!nt) break;
        for (int i = 0; i < nt; i++) { int8_t p[3], nv[3][3]; solver_find(s, 'U', PAIRS[todo[i]][0], PAIRS[todo[i]][1], p, nv, NULL); y[i] = p[1]; }
        for (int i = 1; i < nt; i++) for (int j = i; j > 0 && y[j] < y[j - 1]; j--) {     /* (stable, by height) */
            int t = y[j]; y[j] = y[j - 1]; y[j - 1] = t; t = todo[j]; todo[j] = todo[j - 1]; todo[j - 1] = t;
        }
        char a = PAIRS[todo[0]][0], b = PAIRS[todo[0]][1], fo[4] = { 'U', a, b, 0 }; set_focus(s, fo);
        int8_t p[3], nv[3][3]; solver_find(s, 'U', a, b, p, nv, NULL);
        if (p[1] > 0) {
            solver_front_slot_to(s, st, p[0], p[2], "Turn the cube: the stuck corner front-right");
            solver_do(s, st, "Pop it down into the bottom layer", SEXY_DOWN, NULL);
        }
        const int8_t *na = FACE_NORMAL[face_index(solver_face_of(s, a))], *nb = FACE_NORMAL[face_index(solver_face_of(s, b))];
        int slot[3]; for (int i = 0; i < 3; i++) slot[i] = na[i] * k + nb[i] * k;
        char cap[96]; snprintf(cap, sizeof cap, "Turn the cube: the %s-%s slot front-right", colour_name(a), colour_name(b));
        solver_front_slot_to(s, st, slot[0], slot[2], cap);
        static const char *DS[4] = { "", "D", "D2", "D'" };
        for (int i = 0; i < 4; i++) {
            Cube t = s->c; if (*DS[i]) cube_apply(&t, DS[i]);
            if (piece_at(&t, k, -k, k, fo)) { if (*DS[i]) solver_do(s, st, "Turn the bottom: the corner under its slot", DS[i], NULL); break; }
        }
        for (int n = 0; !corner_ok(s, a, b) && n < 6; n++) { snprintf(cap, sizeof cap, "R' D' R D  (%d)", n + 1); solver_do(s, st, cap, SEXY_DOWN, NULL); }
    }
    bool ok = s->cross_ok(s);
    for (int i = 0; i < 4 && ok; i++) ok = corner_ok(s, PAIRS[i][0], PAIRS[i][1]);
    check(s, ok, s->out->st[s->out->n - 1].key);
}
static bool middle_ok(Solver *s)
{
    for (int i = 0; i < 4; i++) {
        char f = PAIRS[i][0], g = PAIRS[i][1];
        const int8_t *nf = FACE_NORMAL[face_index(f)], *ng = FACE_NORMAL[face_index(g)];
        int px = 2 * (nf[0] + ng[0]), pz = 2 * (nf[2] + ng[2]);
        if (cube_colour_at3(&s->c, px, 0, pz, nf[0], nf[1], nf[2]) != cube_centre(&s->c, f) ||
            cube_colour_at3(&s->c, px, 0, pz, ng[0], ng[1], ng[2]) != cube_centre(&s->c, g)) return false;
    }
    return true;
}
static bool bottom_ok(Solver *s)
{
    for (int i = 0; i < s->c.ns; i++) {
        const Sticker *t = &s->c.s[i];
        if (t->p[1] == -2 && t->f != cube_colour_at3(&s->c, t->nv[0] * 2, t->nv[1] * 2, t->nv[2] * 2, t->nv[0], t->nv[1], t->nv[2])) return false;
    }
    return true;
}
static const char *U4[4] = { "", "U", "U2", "U'" };
void solver_middle(Solver *s)
{
    Stage *st = solver_stage(s, "middle");
    set_focus(s, NULL);
    solver_do(s, st, "Turn the cube over: yellow on top", "x2", NULL);
    for (int it = 0; it < 12; it++) {
        if (middle_ok(s)) break;
        Piece ps[CUBE_STICKERS]; int np = cube_pieces(&s->c, ps), cand = -1;
        for (int i = 0; i < np && cand < 0; i++)
            if (ps[i].p[1] == 2 && ps[i].n == 2 && ps[i].f[0] != 'D' && ps[i].f[1] != 'D') cand = i;
        if (cand < 0) {
            for (int i = 0; i < 4; i++) {
                char f = PAIRS[i][0], g = PAIRS[i][1];
                const int8_t *nf = FACE_NORMAL[face_index(f)], *ng = FACE_NORMAL[face_index(g)];
                int px = 2 * (nf[0] + ng[0]), pz = 2 * (nf[2] + ng[2]);
                char cf = cube_colour_at3(&s->c, px, 0, pz, nf[0], nf[1], nf[2]), cg = cube_colour_at3(&s->c, px, 0, pz, ng[0], ng[1], ng[2]);
                if (cf != cube_centre(&s->c, f) || cg != cube_centre(&s->c, g)) {
                    char fo[3] = { cf, cg, 0 }; set_focus(s, fo);
                    solver_front_slot_to(s, st, px, pz, "Turn the cube: the wrong middle edge front-right");
                    solver_do(s, st, "Pop it out: the right-hand algorithm", RIGHT_EDGE, NULL);
                    break;
                }
            }
            continue;
        }
        char side = 0, top = 0;
        for (int j = 0; j < 2; j++) { if (!side && ps[cand].nv[j][1] == 0) side = ps[cand].f[j]; if (!top && ps[cand].nv[j][1] == 1) top = ps[cand].f[j]; }
        char fo[3] = { side, top, 0 }; set_focus(s, fo);
        char cap[96]; snprintf(cap, sizeof cap, "Turn the cube: %s centre in front", colour_name(side));
        solver_turn_to_front(s, st, side, cap);
        const char *u = U4[3];
        for (int i = 0; i < 4; i++) {
            Cube t = s->c; if (*U4[i]) cube_apply(&t, U4[i]);
            u = U4[i];
            if (piece_at(&t, 0, 2, 2, fo)) break;
        }
        if (*u) { snprintf(cap, sizeof cap, "Turn the top: %s on %s", colour_name(side), colour_name(side)); solver_do(s, st, cap, u, NULL); }
        if (cube_centre(&s->c, 'R') == top) solver_do(s, st, "It goes right: the right-hand algorithm", RIGHT_EDGE, NULL);
        else solver_do(s, st, "It goes left: the left-hand algorithm", LEFT_EDGE, NULL);
    }
    check(s, middle_ok(s) && bottom_ok(s), "middle");
}
/* the sides (of FRBL) whose top edge shows yellow up: a bit each */
static int top_yellow(const Cube *c)
{
    int m = 0;
    for (int i = 0; i < 4; i++) { const int8_t *nv = FACE_NORMAL[face_index(SIDES[i])]; if (cube_colour_at3(c, nv[0] * 2, 2, nv[2] * 2, 0, 1, 0) == 'D') m |= 1 << i; }
    return m;
}
static int bits(int m) { int n = 0; while (m) { n += m & 1; m >>= 1; } return n; }
#define F_ 1
#define R_ 2
#define B_ 4
#define L_ 8
void solver_ycross(Solver *s)
{
    set_focus(s, NULL);
    Stage *st = solver_stage(s, "ycross");
    for (int it = 0; it < 5; it++) {
        int y = top_yellow(&s->c);
        if (bits(y) == 4) break;
        if (bits(y) % 2) { s->oll_parity(s, st); continue; }
        if (bits(y) == 2) {
            if (y == (F_ | B_) || y == (L_ | R_)) {
                if (y == (F_ | B_)) solver_do(s, st, "A line: turn the top to hold it level", "U", NULL);
                solver_do(s, st, "Line: F R U R' U' F'", YELLOW_CROSS, NULL);
            } else {
                const char *u = U4[3];
                for (int i = 0; i < 4; i++) { Cube t = s->c; if (*U4[i]) cube_apply(&t, U4[i]); u = U4[i]; if (top_yellow(&t) == (B_ | L_)) break; }
                if (*u) solver_do(s, st, "An L: turn the top so it points back and left", u, NULL);
                solver_do(s, st, "L shape: F R U R' U' F'", YELLOW_CROSS, NULL);
            }
        } else solver_do(s, st, "A dot: F R U R' U' F'", YELLOW_CROSS, NULL);
    }
    check(s, bits(top_yellow(&s->c)) == 4 && middle_ok(s) && bottom_ok(s), "ycross");
}
static int edges_matching(const Cube *c)
{
    int m = 0;
    for (int i = 0; i < 4; i++) {
        const int8_t *nv = FACE_NORMAL[face_index(SIDES[i])];
        if (cube_colour_at3(c, nv[0] * 2, 2, nv[2] * 2, nv[0], nv[1], nv[2]) == cube_centre(c, SIDES[i])) m |= 1 << i;
    }
    return m;
}
void solver_yedges(Solver *s)
{
    Stage *st = solver_stage(s, "yedges");
    if (!s->top_parity_ok(s)) s->pll_parity(s, st);
    for (int it = 0; it < 4; it++) {
        int bi = 0, bm = -1;
        for (int i = 0; i < 4; i++) { Cube t = s->c; if (*U4[i]) cube_apply(&t, U4[i]); int m = bits(edges_matching(&t)); if (m > bm) { bm = m; bi = i; } }
        if (*U4[bi]) { char cap[64]; snprintf(cap, sizeof cap, "Turn the top: %d edges match", bm); solver_do(s, st, cap, U4[bi], NULL); }
        if (bm == 4) break;
        static const char *Y4[4] = { "", "y", "y2", "y'" };
        int hold = -1;
        for (int i = 0; i < 4 && hold < 0; i++) { Cube t = s->c; if (*Y4[i]) cube_apply(&t, Y4[i]); if (edges_matching(&t) == (B_ | R_)) hold = i; }
        if (hold >= 0) {
            if (*Y4[hold]) solver_do(s, st, "Turn the cube: matched edges back and right", Y4[hold], NULL);
            solver_do(s, st, "Swap the front and left edges", SUNE, NULL);
        } else solver_do(s, st, "Opposite pair: once, from anywhere", SUNE, NULL);
    }
    check(s, bits(edges_matching(&s->c)) == 4 && middle_ok(s) && bottom_ok(s), "yedges");
}
static bool corner_placed(Solver *s, const Cube *c, int x, int z)
{
    int8_t nx[3] = { (int8_t)(x > 0 ? 1 : -1), 0, 0 }, nz[3] = { 0, 0, (int8_t)(z > 0 ? 1 : -1) };
    char want[4] = { 'D', cube_centre(c, normal_face(nx)), cube_centre(c, normal_face(nz)), 0 };
    return piece_at(c, x, s->k, z, want);
}
bool solver_corners_even(Solver *s, const Cube *c)
{
    int k = s->k, cs[4][2] = { {k,k}, {k,-k}, {-k,-k}, {-k,k} }, home[4];
    Piece ps[CUBE_STICKERS]; int np = cube_pieces(c, ps), found = 0;
    for (int i = 0; i < 4; i++) {
        home[i] = -1;
        const Piece *p = pieces_at(ps, np, cs[i][0], k, cs[i][1]); if (!p) continue;
        char cols[4]; piece_sorted(p, cols);
        for (int j = 0; j < 4; j++) {
            int8_t nx[3] = { (int8_t)(cs[j][0] > 0 ? 1 : -1), 0, 0 }, nz[3] = { 0, 0, (int8_t)(cs[j][1] > 0 ? 1 : -1) };
            char w[4] = { 'D', cube_centre(c, normal_face(nx)), cube_centre(c, normal_face(nz)), 0 };
            for (int a = 0; a < 3; a++) for (int b = a + 1; b < 3; b++) if (w[b] < w[a]) { char t = w[a]; w[a] = w[b]; w[b] = t; }
            if (!strcmp(cols, w)) home[i] = j;
        }
        if (home[i] >= 0) found++;
    }
    if (found != 4) return false;
    bool seen[4] = { false }; int swaps = 0;
    for (int i = 0; i < 4; i++) { int n = 0, p = i; while (!seen[p]) { seen[p] = true; p = home[p]; n++; } if (n) swaps += n - 1; }
    return swaps % 2 == 0;
}
void solver_ycorners(Solver *s, bool flip)
{
    Stage *st = solver_stage(s, "ycorners");
    if (flip) { set_focus(s, NULL); solver_do(s, st, "Turn the cube over: yellow on top", "x2", NULL); }
    int k = s->k, cs[4][2] = { {k,k}, {k,-k}, {-k,-k}, {-k,k} };
    if (s->adjust_top) {
        static const char *UA[4] = { "", "U", "U'", "U2" };
        int bn = -1, bi = -1;
        for (int i = 0; i < 4; i++) {
            Cube t = s->c; if (*UA[i]) cube_apply(&t, UA[i]);
            if (!solver_corners_even(s, &t)) continue;
            int n = 0; for (int j = 0; j < 4; j++) n += corner_placed(s, &t, cs[j][0], cs[j][1]);
            if (bn < 0 || n > bn) { bn = n; bi = i; }
        }
        if (bi < 0) solver_fail(s, "ycorners: no even turn");
        if (*UA[bi]) solver_do(s, st, "Turn the top: as many corners home as can be", UA[bi], NULL);
    }
    for (int it = 0; it < 5; it++) {
        int placed = -1, n = 0;
        for (int j = 0; j < 4; j++) if (corner_placed(s, &s->c, cs[j][0], cs[j][1])) { if (placed < 0) placed = j; n++; }
        if (n == 4) break;
        if (placed >= 0) {
            solver_front_slot_to(s, st, cs[placed][0], cs[placed][1], "Turn the cube: the right corner front-right");
            solver_do(s, st, "Cycle the other three", CORNER_CYCLE, NULL);
        } else solver_do(s, st, "None placed yet: cycle once from anywhere", CORNER_CYCLE, NULL);
    }
    bool ok = !s->top_edges_ok || s->top_edges_ok(s);
    for (int j = 0; j < 4 && ok; j++) ok = corner_placed(s, &s->c, cs[j][0], cs[j][1]);
    check(s, ok, "ycorners");
}
static bool twisted(const Cube *c, int k) { return cube_colour_at3(c, k, k, k, 0, 1, 0) != 'D'; }
void solver_twist(Solver *s)
{
    Stage *st = solver_stage(s, "twist");
    int k = s->k;
    static const char *UT[4] = { "", "U", "U'", "U2" };
    for (int i = 0; i < 4; i++) {
        int u = -1;
        for (int j = 0; j < 4 && u < 0; j++) { Cube t = s->c; if (*UT[j]) cube_apply(&t, UT[j]); if (twisted(&t, k)) u = j; }
        if (u < 0) break;
        if (*UT[u]) solver_do(s, st, "Turn the TOP (not the cube): a twisted corner front-right", UT[u], NULL);
        for (int n = 0; twisted(&s->c, k) && n < 6; n++) { char cap[32]; snprintf(cap, sizeof cap, "R' D' R D  (%d)", n + 1); solver_do(s, st, cap, SEXY_DOWN, NULL); }
    }
    const char *u = U4[3];
    for (int j = 0; j < 4; j++) { Cube t = s->c; if (*U4[j]) cube_apply(&t, U4[j]); u = U4[j]; if (cube_solved(&t)) break; }
    if (*u) solver_do(s, st, "Turn the top: solved!", u, NULL);
    check(s, cube_solved(&s->c), "twist");
}
static bool top_edges_ok_(Solver *s) { return bits(edges_matching(&s->c)) == 4; }

bool solve3(const Cube *mixed, Stages *out)
{
    Solver *s = malloc(sizeof *s);
    solver_init(s, mixed, out); s->top_edges_ok = top_edges_ok_;
    bool ok = !setjmp(s->fail);
    if (ok) { solver_cross(s); solver_corners(s, NULL); solver_middle(s); solver_ycross(s); solver_yedges(s); solver_ycorners(s, false); solver_twist(s); }
    free(s);
    return ok;
}

/* ---------------------------------------------------------------- the 2x2 (solve2.py) */
static const StageText TEXTS2[] = {
    { "layer", "White layer",
      "A 2×2 has no centres: put any white corner on top, white up, and build around it. "
      "Bring each other white corner under its slot and repeat R' D' R D, as on the 3×3." },
    { "ycorners", "Place corners",
      "Turn it over: yellow on top. Find a corner already in its right place (twisted is "
      "fine), hold it front-right, and cycle the other three." },
    { "twist", "Twist corners",
      "Repeat R' D' R D until the front-right corner shows yellow on top, then turn the TOP to "
      "bring the next one there. The bottom looks broken halfway: trust it." },
    { NULL, NULL, NULL },
};
static int white_corners(const Cube *c, Piece *ps, int *idx)
{
    Piece all[CUBE_STICKERS]; int n = cube_pieces(c, all), m = 0;
    for (int i = 0; i < n; i++) if (memchr(all[i].f, 'U', (size_t)all[i].n)) { ps[m] = all[i]; if (idx) idx[m] = i; m++; }
    return m;
}
static int cmp_pos(const void *a, const void *b) { return memcmp(((const Piece *)a)->p, ((const Piece *)b)->p, 0) ; }
static void first_corner(Solver *s, Stage *st)
{
    int k = s->k;
    Piece ps[CUBE_STICKERS]; int n = cube_pieces(&s->c, ps);
    (void)cmp_pos;
    for (int i = 1; i < n; i++) for (int j = i; j > 0; j--) {          /* (sorted by position, as Python sorts tuples) */
        const int8_t *a = ps[j - 1].p, *b = ps[j].p;
        int c = a[0] != b[0] ? a[0] - b[0] : a[1] != b[1] ? a[1] - b[1] : a[2] - b[2];
        if (c <= 0) break;
        Piece t = ps[j]; ps[j] = ps[j - 1]; ps[j - 1] = t;
    }
    for (int i = 0; i < n; i++) {
        if (ps[i].p[1] <= 0) continue;
        for (int j = 0; j < ps[i].n; j++) if (ps[i].f[j] == 'U' && ps[i].nv[j][0] == 0 && ps[i].nv[j][1] == 1 && ps[i].nv[j][2] == 0) {
            memcpy(s->c.ref, ps[i].f, 3); s->c.ref[3] = 0; set_focus(s, s->c.ref);
            return;                                            /* (do(st, ..., []): adds nothing) */
        }
    }
    Piece w[8]; int nw = white_corners(&s->c, w, NULL), down = -1;
    for (int i = 0; i < nw && down < 0; i++) if (w[i].p[1] < 0) down = i;
    if (down < 0) {
        char fo[4]; memcpy(fo, w[0].f, 3); fo[3] = 0; set_focus(s, fo);
        solver_front_slot_to(s, st, w[0].p[0], w[0].p[2], "Turn the cube: a white corner front-right");
        solver_do(s, st, "Pop it down into the bottom layer", SEXY_DOWN, NULL);
        nw = white_corners(&s->c, w, NULL);
        for (int i = 0; i < nw && down < 0; i++) if (w[i].p[1] < 0) down = i;
        if (down < 0) solver_fail(s, "solve2: no corner down");
    }
    char cols[4]; memcpy(cols, w[down].f, 3); cols[3] = 0; set_focus(s, cols);
    static const char *DS[4] = { "", "D", "D2", "D'" };
    for (int i = 0; i < 4; i++) {
        Cube t = s->c; if (*DS[i]) cube_apply(&t, DS[i]);
        if (piece_at(&t, k, -k, k, cols)) { if (*DS[i]) solver_do(s, st, "Turn the bottom: a white corner front-right", DS[i], NULL); break; }
    }
    for (int i = 0; cube_colour_at3(&s->c, k, k, k, 0, 1, 0) != 'U' && i < 6; i++) {
        char cap[64]; snprintf(cap, sizeof cap, "Any corner will do: R' D' R D  (%d)", i + 1);
        solver_do(s, st, cap, SEXY_DOWN, NULL);
    }
    Piece all[CUBE_STICKERS]; int na = cube_pieces(&s->c, all);
    const Piece *p = pieces_at(all, na, k, k, k);
    memcpy(s->c.ref, p->f, 3); s->c.ref[3] = 0;
    Stage *last = &s->out->st[s->out->n - 1];
    if (last->np) snprintf(last->parts[last->np - 1].focus, FOCUS_LEN, "%s", s->c.ref);
}
bool solve2(const Cube *mixed, Stages *out)
{
    Solver *s = malloc(sizeof *s);
    solver_init(s, mixed, out);
    s->texts = TEXTS2; s->adjust_top = true; s->cross_ok = true_; s->top_edges_ok = true_;
    bool ok = !setjmp(s->fail);
    if (ok) { Stage *st = solver_stage(s, "layer"); first_corner(s, st); solver_corners(s, st); solver_ycorners(s, true); solver_twist(s); }
    free(s);
    return ok;
}
