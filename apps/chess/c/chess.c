/*
 * The chess clock, in C (fbclock.py, the Python it was ported from, is the reference): a chessboard replaying famous
 * games, one sliding move every 3 seconds, beside a walnut chess-clock case showing the hour and minutes on two
 * clock faces, with the pieces each side has lost in a tray below. Each minute the case's plunger dips and the
 * minute face flips over like a split-flap; on the hour a pawn marches up the hour face and promotes into the new
 * hour. Captured pieces arc off the board into the tray, a promoting pawn gets a gold ring, and a checkmated king
 * topples over.
 *
 * Press and hold for Settings (the plunger sinks and a bar under the tray fills as you hold): Device settings
 * (the time, brightness, rotating the screen) and Apps, the system's. A quick tap shows the game's name again.
 *
 * The screen is fx/chessfx.c's: a picture of the whole screen, drawn into here, and the boxes that change sent on.
 * Environment: CHESS_FB (the screen, default /dev/fb0), CHESS_GAMES (a PGN file, default games.pgn here; without
 * one, the games built in: c/games.c), APP_SIM, APP_NOW, APP_DATA, APP_SEED; for pictures, CHESS_GAME (which game,
 * from 0) and CHESS_PLY (that many moves in, the caption only under 6, as fbclock.py's preview).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"

int cfx_open(const char *fbdev);
void cfx_rotate(int on);
uint32_t *cfx_background(void);
void cfx_show(int x, int y, int w, int h);
extern const char CHESS_GAMES[];

#define W 800
#define H 480
#define MOVE_SECS 3.0
#define SLIDE_SECS 0.8
#define FRAME_SECS (1.0 / 30)
#define FLY_SECS 0.7
#define TOPPLE_SECS 0.9
#define FALLEN_ANGLE (-90.0f)
#define FALLEN_DROP 0.12f
#define BURST_SECS 0.45
#define FADE_SECS 180.0
#define START_HOLD_SECS 4.0
#define CAPTION_SECS 12.0
#define END_HOLD_SECS 20.0
#define MIN_BRIGHTNESS 5
static const double PROMOTE_SECS[4] = { 0.35, 0.9, 0.4, 0.45 };
#define PRESS_SECS 0.12
#define FLIP_SECS 0.45
#define FLIP_FRAMES 14

#define BG 0x161310
#define ACCENT 0xe8b65c
#define CASE_WOOD 0x5c3a22
#define CASE_GRAIN 0x623f26
#define CASE_DARK 0x281e16
#define FACE 0xece2cd
#define FELT 0x5c8864
#define FELT_SHADOW 0x3a5c42
#define HOUR_INK 0x281e16
#define MINUTE_INK 0xb03a2e
#define CAPTION_BG 0x14100c
#define CAPTION_BG_A 205
#define CAPTION_EDGE 0xe8b65c
#define CAPTION_EDGE_A 220
#define LIGHT_SQ 0xf0d9b5
#define DARK_SQ 0xb58863
#define LIGHT_HL 0xd6d678
#define DARK_HL 0xb2a846
#define CHECK_SQ 0xeb6150
#define WHITE_PIECE 0xffffff
#define BLACK_PIECE 0x181818
#define BLACK_DETAIL 0x969696
#define PIECE_EDGE 0x141414
#define TEXT 0xf5eee4
#define PRESSED_TEXT 0x1e1812

static volatile int quit_;
void chess_stop(void) { quit_ = 1; }

/* Pillow's blend of two 8-bit values, m/255 of the way from a to b */
static inline int blend8(int a, int b, int m) { int t = (b - a) * m + 128; return a + ((t + (t >> 8)) >> 8); }
static inline uint32_t mix8(uint32_t a, uint32_t b, int m)
{
    return k_rgb(blend8(k_r(a), k_r(b), m), blend8(k_g(a), k_g(b), m), blend8(k_b(a), k_b(b), m));
}

/* ---------------------------------------------------------------- chess: just enough to replay games in SAN */
typedef struct { char b[64]; bool white; int ep; } Pos;
static const int KNIGHT[8][2] = { {1,2},{2,1},{2,-1},{1,-2},{-1,-2},{-2,-1},{-2,1},{-1,2} };
static bool is_upper(char p) { return p >= 'A' && p <= 'Z'; }
static char upper(char p) { return is_upper(p) ? p : (char)(p - 32); }
static char lower(char p) { return is_upper(p) ? (char)(p + 32) : p; }

static void pos_start(Pos *p)
{
    static const char ROW[] = "RNBQKBNR";
    memset(p->b, 0, 64);
    for (int f = 0; f < 8; f++) { p->b[f] = ROW[f]; p->b[8 + f] = 'P'; p->b[48 + f] = 'p'; p->b[56 + f] = lower(ROW[f]); }
    p->white = true; p->ep = -1;
}
static bool own(const Pos *p, char c) { return c && is_upper(c) == p->white; }
static bool reaches(const Pos *p, int frm, int to, char kind)
{
    int fx = frm % 8, fy = frm / 8, tx = to % 8, ty = to / 8, dx = tx - fx, dy = ty - fy;
    if (kind == 'N') { for (int i = 0; i < 8; i++) if (KNIGHT[i][0] == dx && KNIGHT[i][1] == dy) return true; return false; }
    if (kind == 'K') return (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) == 1;
    static const int D[8][2] = { {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1} };
    int a = kind == 'B' ? 4 : 0, b = kind == 'R' ? 4 : 8;
    for (int i = a; i < b; i++) {
        int x = fx + D[i][0], y = fy + D[i][1];
        while (x >= 0 && x < 8 && y >= 0 && y < 8) {
            if (x == tx && y == ty) return true;
            if (p->b[y * 8 + x]) break;
            x += D[i][0]; y += D[i][1];
        }
    }
    return false;
}
static bool attacked(const Pos *p, int target, bool by_white)
{
    for (int s = 0; s < 64; s++) {
        char c = p->b[s];
        if (!c || is_upper(c) != by_white) continue;
        char kind = upper(c);
        if (kind == 'P') { int dy = by_white ? 1 : -1; if (target / 8 - s / 8 == dy && abs(target % 8 - s % 8) == 1) return true; }
        else if (reaches(p, s, target, kind)) return true;
    }
    return false;
}
static int king_square(const Pos *p, bool white)
{
    for (int s = 0; s < 64; s++) if (p->b[s] == (white ? 'K' : 'k')) return s;
    return -1;
}
static bool leaves_king_safe(const Pos *p, int frm, int to)
{
    Pos q = *p;
    q.b[to] = q.b[frm]; q.b[frm] = 0;
    if (upper(q.b[to]) == 'P' && to == q.ep) q.b[p->white ? to - 8 : to + 8] = 0;
    int k = king_square(&q, q.white);
    return k >= 0 && !attacked(&q, k, !q.white);
}
/* One SAN move: the squares whose contents changed (bits), and from and to. False: it can't be read or played. */
static bool play(Pos *p, const char *san, uint64_t *changed, int *from, int *to_)
{
    char m[16]; int n = 0;
    for (const char *c = san; *c && n < 15; c++) m[n++] = *c;
    while (n && strchr("+#!?", m[n - 1])) n--;
    m[n] = 0;
    *changed = 0;
    int rank1 = p->white ? 0 : 56;
    if (!strcmp(m, "O-O") || !strcmp(m, "0-0") || !strcmp(m, "O-O-O") || !strcmp(m, "0-0-0")) {
        bool lng = n == 5;
        int kf = rank1 + 4, kt = rank1 + (lng ? 2 : 6), rf = rank1 + (lng ? 0 : 7), rt = rank1 + (lng ? 3 : 5);
        p->b[kt] = p->b[kf]; p->b[kf] = 0; p->b[rt] = p->b[rf]; p->b[rf] = 0;
        *changed = 1ull << kf | 1ull << kt | 1ull << rf | 1ull << rt;
        p->ep = -1; p->white = !p->white; *from = kf; *to_ = kt;
        return true;
    }
    /* ^([NBRQK])?([a-h])?([1-8])?x?([a-h][1-8])(?:=?([NBRQ]))?$ */
    char promo = 0, kind = 'P', ffile = 0, frank = 0;
    if (n >= 3 && strchr("NBRQ", m[n - 1]) && (m[n - 2] == '=' || (m[n - 2] >= '1' && m[n - 2] <= '8'))) {
        promo = m[--n]; if (m[n - 1] == '=') n--; m[n] = 0;
    }
    if (n < 2 || m[n - 2] < 'a' || m[n - 2] > 'h' || m[n - 1] < '1' || m[n - 1] > '8') return false;
    int to = (m[n - 2] - 'a') + (m[n - 1] - '1') * 8, i = 0, end = n - 2;
    if (i < end && strchr("NBRQK", m[i])) kind = m[i++];
    if (i < end && m[i] >= 'a' && m[i] <= 'h') ffile = m[i++];
    if (i < end && m[i] >= '1' && m[i] <= '8') frank = m[i++];
    bool capture = strchr(m, 'x') != NULL;
    if (i < end && m[i] == 'x') i++;
    if (i != end) return false;
    int cand[16], nc = 0;
    for (int s = 0; s < 64; s++) {
        char c = p->b[s];
        if (!own(p, c) || upper(c) != kind) continue;
        if (ffile && s % 8 != ffile - 'a') continue;
        if (frank && s / 8 != frank - '1') continue;
        bool ok;
        if (kind == 'P') {
            int fwd = p->white ? 8 : -8;
            if (capture) ok = (to - s == fwd - 1 || to - s == fwd + 1) && abs(to % 8 - s % 8) == 1;
            else {
                int home = p->white ? 1 : 6;
                ok = (to - s == fwd && !p->b[to]) ||
                     (to - s == 2 * fwd && s / 8 == home && !p->b[s + fwd] && !p->b[to]);
            }
        } else ok = reaches(p, s, to, kind) && !own(p, p->b[to]);
        if (ok && nc < 16) cand[nc++] = s;
    }
    if (nc > 1) { int k = 0; for (int j = 0; j < nc; j++) if (leaves_king_safe(p, cand[j], to)) cand[k++] = cand[j]; nc = k; }
    if (nc != 1) return false;
    int frm = cand[0];
    char piece = p->b[frm];
    if (kind == 'P' && to == p->ep && !p->b[to]) { int v = p->white ? to - 8 : to + 8; p->b[v] = 0; *changed |= 1ull << v; }
    if (promo) piece = p->white ? promo : lower(promo);
    p->b[to] = piece; p->b[frm] = 0;
    *changed |= 1ull << frm | 1ull << to;
    p->ep = kind == 'P' && abs(to - frm) == 16 ? (frm + to) / 2 : -1;
    p->white = !p->white; *from = frm; *to_ = to;
    return true;
}

/* ---------------------------------------------------------------- games (PGN, as fbclock.load_games) */
typedef struct { char event[80], date[16], white[64], black[64]; int first, n; } Game;
static Game *games; static int ngames;
static char (*moves)[12]; static int nmoves, cap_moves;

static void add_move(const char *t, int len)
{
    if (nmoves == cap_moves) { cap_moves = cap_moves ? cap_moves * 2 : 1024; moves = realloc(moves, sizeof *moves * cap_moves); }
    if (len > 11) len = 11;
    memcpy(moves[nmoves], t, (size_t)len); moves[nmoves][len] = 0; nmoves++;
}
static void header(Game *g, char *line)
{
    /* ^\[(\w+)\s+"(.*)"\]\s*$ */
    char *e = line + strlen(line);
    while (e > line && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    if (e - line < 4 || e[-1] != ']' || e[-2] != '"') return;
    char *k = line + 1, *q = k;
    while ((*q >= 'A' && *q <= 'Z') || (*q >= 'a' && *q <= 'z') || (*q >= '0' && *q <= '9') || *q == '_') q++;
    if (q == k || (*q != ' ' && *q != '\t')) return;
    char key[24]; snprintf(key, sizeof key, "%.*s", (int)(q - k), k);
    while (*q == ' ' || *q == '\t') q++;
    if (*q != '"' || q + 1 > e - 2) return;
    int vn = (int)(e - 2 - (q + 1));
    char *dst = !strcmp(key, "Event") ? g->event : !strcmp(key, "Date") ? g->date : !strcmp(key, "White") ? g->white
              : !strcmp(key, "Black") ? g->black : NULL;
    size_t size = dst == g->event ? sizeof g->event : dst == g->date ? sizeof g->date : sizeof g->white;
    if (dst) snprintf(dst, size, "%.*s", vn, q + 1);
}
static void finish_game(Game *g, char *body)
{
    /* comments, then variations (innermost out), NAGs and move numbers: spaces */
    for (char *c = body; *c; c++) {
        if (*c == '{') { while (*c && *c != '}') *c++ = ' '; if (*c) *c = ' '; else break; }
        else if (*c == ';') { while (*c && *c != '\n') *c++ = ' '; if (!*c) break; }
    }
    int depth = 0;
    for (char *c = body; *c; c++) {
        if (*c == '(') { depth++; *c = ' '; } else if (*c == ')' && depth) { depth--; *c = ' '; } else if (depth) *c = ' ';
    }
    for (char *c = body; *c; c++) {
        if (*c == '$' && c[1] >= '0' && c[1] <= '9') { *c++ = ' '; while (*c >= '0' && *c <= '9') *c++ = ' '; c--; }
        else if (*c >= '0' && *c <= '9') {
            char *d = c; while (*d >= '0' && *d <= '9') d++;
            if (*d == '.') { while (c <= d) *c++ = ' '; if (c[0] == '.' && c[1] == '.') { c[0] = c[1] = ' '; c += 2; } c--; }
            else c = d - 1;
        }
    }
    g->first = nmoves;
    for (char *c = body; *c;) {
        while (*c == ' ' || *c == '\n' || *c == '\t' || *c == '\r') c++;
        if (!*c) break;
        char *t = c; while (*c && *c != ' ' && *c != '\n' && *c != '\t' && *c != '\r') c++;
        int len = (int)(c - t);
        if ((len == 3 && (!strncmp(t, "1-0", 3) || !strncmp(t, "0-1", 3))) || (len == 7 && !strncmp(t, "1/2-1/2", 7)) || (len == 1 && *t == '*')) continue;
        add_move(t, len);
    }
    g->n = nmoves - g->first;
    if (g->n) ngames++;
}
static void load_games(const char *text)
{
    size_t len = strlen(text);
    char *body = malloc(len + 1), *line = malloc(len + 1);
    games = calloc(len / 64 + 2, sizeof *games);
    int nb = 0; bool blank = true;
    Game *g = &games[0];
    for (const char *s = text; *s;) {
        const char *e = strchr(s, '\n'); if (!e) e = s + strlen(s);
        int n = (int)(e - s); memcpy(line, s, (size_t)n); line[n] = 0;
        s = *e ? e + 1 : e;
        char *t = line; while (*t == ' ' || *t == '\t') t++;
        bool is_blank = !*t || *t == '\r';
        char *end = line + n; while (end > line && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) end--;
        bool is_header = line[0] == '[' && end > line && end[-1] == ']';
        if (is_header && blank && nb) {                     /* (a new game: a header after a blank line) */
            body[nb] = 0; finish_game(g, body); nb = 0;
            g = &games[ngames]; memset(g, 0, sizeof *g);
        }
        if (is_header) header(g, line);
        else { memcpy(body + nb, line, (size_t)n); nb += n; body[nb++] = '\n'; }
        blank = is_blank;
    }
    body[nb] = 0; finish_game(g, body);
    free(body); free(line);
}

/* ---------------------------------------------------------------- the game being replayed */
static krng R;
static kshuffle order;
static Game *game;
static Pos pos;
static int ply, last_from = -1, last_to = -1, check_sq = -1;
static bool mated;
static bool finished(void) { return ply >= game->n; }
static void new_game(int which)
{
    game = &games[which >= 0 ? which : k_shuffle_next(&order)];
    pos_start(&pos); ply = 0; last_from = last_to = check_sq = -1; mated = false;
}
static uint64_t bit(int s) { return s >= 0 ? 1ull << s : 0; }
/* the next move: the squares that need drawing again */
static uint64_t step_game(void)
{
    uint64_t dirty = bit(last_from) | bit(last_to) | bit(check_sq), changed;
    const char *san = moves[game->first + ply];
    if (!play(&pos, san, &changed, &last_from, &last_to)) {
        printf("chess: skipping rest of %s: can't play %s\n", game->event[0] ? game->event : "game", san);
        ply = game->n;
        return dirty;
    }
    ply++;
    char lastc = san[strlen(san) - 1];
    check_sq = lastc == '+' || lastc == '#' ? king_square(&pos, pos.white) : -1;
    mated = lastc == '#';
    return dirty | changed | bit(last_from) | bit(last_to) | bit(check_sq);
}

/* pieces each side has lost, most valuable first: [0] black's, [1] white's (a promoted pawn isn't a lost pawn) */
typedef struct { char p[2][16]; int n[2]; } Captured;
static Captured captured_pieces(const char *b)
{
    static const char ORDER[] = "QRBNP"; static const int START[5] = { 1, 2, 2, 2, 8 };
    Captured c; memset(&c, 0, sizeof c);
    for (int w = 0; w < 2; w++) {
        int on[5] = { 0 };
        for (int s = 0; s < 64; s++) for (int k = 0; k < 5; k++) if (b[s] == (w ? ORDER[k] : lower(ORDER[k]))) on[k]++;
        int promoted = 0;
        for (int k = 0; k < 4; k++) if (on[k] > START[k]) promoted += on[k] - START[k];
        for (int k = 0; k < 5; k++) {
            int lost = START[k] - on[k] - (k == 4 ? promoted : 0);
            for (int i = 0; i < lost && c.n[w] < 15; i++) c.p[w][c.n[w]++] = w ? ORDER[k] : lower(ORDER[k]);
        }
    }
    return c;
}

/* ---------------------------------------------------------------- pieces: drawn from the font's chess glyphs */
static const char *GLYPH_OUTLINE[6] = { "\xE2\x99\x94", "\xE2\x99\x95", "\xE2\x99\x96", "\xE2\x99\x97", "\xE2\x99\x98", "\xE2\x99\x99" };
static int kind_index(char p) { const char *k = strchr("KQRBNP", upper(p)); return k ? (int)(k - "KQRBNP") : 5; }
typedef struct { int cell; kfont *font, *coord; kimg sprite[12]; bool made[12]; } Pieces;
static Pieces board_pieces, tray_pieces, promo_pieces;
static void pieces_init(Pieces *ps, int cell) { memset(ps, 0, sizeof *ps); ps->cell = cell; ps->font = k_font((int)(cell * 0.90), false); ps->coord = k_font(cell / 6 > 9 ? cell / 6 : 9, true); }

/* the inside of an outline glyph: everything "outside" can't reach from the edges (a flood fill) */
static void silhouette(const kimg *outline, kimg *solid)
{
    int w = outline->w, h = outline->h, *stack = malloc(sizeof(int) * w * h), n = 0;
    uint8_t *reach = calloc((size_t)w * h, 1);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
        if ((x == 0 || y == 0 || x == w - 1 || y == h - 1) && outline->a[y * outline->stride + x] <= 60) { reach[y * w + x] = 1; stack[n++] = y * w + x; }
    while (n) {
        int i = stack[--n], x = i % w, y = i / w;
        static const int D[4][2] = { {1,0},{-1,0},{0,1},{0,-1} };
        for (int d = 0; d < 4; d++) {
            int xx = x + D[d][0], yy = y + D[d][1];
            if (xx < 0 || yy < 0 || xx >= w || yy >= h || reach[yy * w + xx] || outline->a[yy * outline->stride + xx] > 60) continue;
            reach[yy * w + xx] = 1; stack[n++] = yy * w + xx;
        }
    }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) solid->a[y * solid->stride + x] = reach[y * w + x] ? 0 : 255;
    free(stack); free(reach);
}
/* a piece, cell-sized and centred: a layer (colour and how much of it covers) */
static const kimg *sprite(Pieces *ps, char piece)
{
    int i = kind_index(piece) + (is_upper(piece) ? 0 : 6), c = ps->cell;
    if (!ps->made[i]) {
        kimg outline = k_new_mask(c, c), solid = k_new_mask(c, c), sp = k_new_layer(c, c);
        k_text(&outline, c / 2.0f, c * 0.53f, GLYPH_OUTLINE[kind_index(piece)], ps->font, 255, "mm");
        silhouette(&outline, &solid);
        for (int y = 0; y < c; y++) for (int x = 0; x < c; x++) {
            int o = outline.a[y * c + x], s = solid.a[y * c + x];
            sp.px[y * c + x] = is_upper(piece) ? mix8(WHITE_PIECE, PIECE_EDGE, o) : mix8(BLACK_PIECE, BLACK_DETAIL, o * 2 / 5);
            sp.a[y * c + x] = (uint8_t)(o > s ? o : s);
        }
        k_free(&outline); k_free(&solid);
        ps->sprite[i] = sp; ps->made[i] = true;
    }
    return &ps->sprite[i];
}

/* a layer sampled through an affine map (Pillow's transform, at pixel centres), bilinear; outside it: clear */
static float tap(const kimg *s, int x, int y, int ch)
{
    if (x < 0 || y < 0 || x >= s->w || y >= s->h) return 0;
    if (ch == 3) return s->a[y * s->stride + x];
    return (float)((s->px[y * s->stride + x] >> (16 - 8 * ch)) & 255);
}
/* a piece turned angle degrees (anticlockwise, as Image.rotate) about its middle and lowered by drop of a square */
static void tilted(const kimg *src, kimg *dst, float angle, float drop)
{
    float a = -angle * (float)M_PI / 180, c = cosf(a), s = sinf(a), cx = src->w / 2.0f, cy = src->h / 2.0f, tx = 0, ty = (float)(int)(drop * src->h);
    float m2 = c * (-cx - tx) + s * (-cy - ty) + cx, m5 = -s * (-cx - tx) + c * (-cy - ty) + cy;
    for (int y = 0; y < dst->h; y++) for (int x = 0; x < dst->w; x++) {
        float X = x + 0.5f, Y = y + 0.5f, sx = c * X + s * Y + m2 - 0.5f, sy = -s * X + c * Y + m5 - 0.5f;
        int x0 = (int)floorf(sx), y0 = (int)floorf(sy); float fx = sx - x0, fy = sy - y0, v[4];
        for (int ch = 0; ch < 4; ch++)
            v[ch] = (tap(src, x0, y0, ch) * (1 - fx) + tap(src, x0 + 1, y0, ch) * fx) * (1 - fy)
                  + (tap(src, x0, y0 + 1, ch) * (1 - fx) + tap(src, x0 + 1, y0 + 1, ch) * fx) * fy;
        dst->px[y * dst->stride + x] = k_rgb((int)(v[0] + 0.5f), (int)(v[1] + 0.5f), (int)(v[2] + 0.5f));
        dst->a[y * dst->stride + x] = (uint8_t)(v[3] + 0.5f);
    }
}
/* src resized to dst's size (each channel on its own, as Pillow's resize of a picture and its mask): a triangle filter
   widened when shrinking. Only the rows y0..y1 of dst (a box of the source: sx0, sy0, sw, sh). */
static void resample(const kimg *src, int sx0, int sy0, int sw, int sh, kimg *dst)
{
    float scx = (float)sw / dst->w, scy = (float)sh / dst->h, fx = scx > 1 ? scx : 1, fy = scy > 1 ? scy : 1;
    for (int y = 0; y < dst->h; y++) {
        float cy = (y + 0.5f) * scy;
        int j0 = (int)floorf(cy - fy), j1 = (int)ceilf(cy + fy);
        for (int x = 0; x < dst->w; x++) {
            float cx = (x + 0.5f) * scx, acc[4] = { 0 }, wsum = 0;
            int i0 = (int)floorf(cx - fx), i1 = (int)ceilf(cx + fx);
            for (int j = j0 < 0 ? 0 : j0; j <= j1 && j < sh; j++) {
                float wy = 1 - fabsf((j + 0.5f - cy) / fy); if (wy <= 0) continue;
                for (int i = i0 < 0 ? 0 : i0; i <= i1 && i < sw; i++) {
                    float wx = 1 - fabsf((i + 0.5f - cx) / fx); if (wx <= 0) continue;
                    float wt = wx * wy; uint32_t p = src->px[(sy0 + j) * src->stride + sx0 + i];
                    acc[0] += k_r(p) * wt; acc[1] += k_g(p) * wt; acc[2] += k_b(p) * wt;
                    if (src->a && dst->a) acc[3] += src->a[(sy0 + j) * src->stride + sx0 + i] * wt;
                    wsum += wt;
                }
            }
            if (wsum <= 0) wsum = 1;
            dst->px[y * dst->stride + x] = k_rgb((int)(acc[0] / wsum + 0.5f), (int)(acc[1] / wsum + 0.5f), (int)(acc[2] / wsum + 0.5f));
            if (dst->a) dst->a[y * dst->stride + x] = src->a ? (uint8_t)(acc[3] / wsum + 0.5f) : 255;
        }
    }
}

/* ---------------------------------------------------------------- layout: a square board on the left, the case beside it */
#define CELL 60                                           /* min(480, 800 * 3 // 5) // 8 */
#define BOARD_Y 0
#define PX0 (8 * CELL)                                     /* the case: PX0..W, the whole height */
#define PW (W - PX0)
static void square_pos(int s, int *x, int *y) { *x = (s % 8) * CELL; *y = BOARD_Y + (7 - s / 8) * CELL; }

static kimg screen;

/* ---------------------------------------------------------------- the caption: the game's name, briefly */
static struct { kimg layer; int x, y; bool on; double until; } cap;

static int fit_size(float width_at_ref, float max_width, int start)
{
    int size = (int)(100 * max_width / (width_at_ref > 1 ? width_at_ref : 1)) - 1;
    return (size < start ? (size > 8 ? size : 8) : start) & ~1;
}
static int fit(const char *text, float max_width, int start, bool bold)   /* fit_font's size */
{
    return fit_size(k_textlength(k_font(100, bold), text), max_width, start);
}
/* a rounded label: title over a smaller second line, near the bottom of the board (or the top). As Pillow draws it on
   a clear RGBA picture, pasted through its own alpha. */
static void make_caption(const char *title, const char *players, bool top)
{
    k_free(&cap.layer); cap.on = false;
    const int w = 8 * CELL, h = H, max_w = (int)(w * 0.90);
    int ts = fit(title, (float)max_w, 14 > h / 18 ? 14 : h / 18, true), ps = fit(players, (float)max_w, 12 > h / 24 ? 12 : h / 24, false);
    kfont *tf = k_font(ts, true), *pf = k_font(ps, false);
    int pad_x = h / 30, pad_y = h / 50, gap = h / 90;
    float tw = k_textlength(tf, title), pw = k_textlength(pf, players);
    int text_w = (int)(tw > pw ? tw : pw), cw = text_w + 2 * pad_x, ch = ts + gap + ps + 2 * pad_y + 4;
    kimg fill = k_new_mask(cw, ch), edge = k_new_mask(cw, ch), t1 = k_new_mask(cw, ch), t2 = k_new_mask(cw, ch);
    cap.layer = k_new_layer(cw, ch);
    if (!cap.layer.px || !fill.a || !edge.a || !t1.a || !t2.a) { k_free(&fill); k_free(&edge); k_free(&t1); k_free(&t2); k_free(&cap.layer); return; }
    k_rrect(&fill, 0, 0, cw - 1, ch - 1, ch / 4, 255);
    k_rrect_outline(&edge, 0, 0, cw - 1, ch - 1, ch / 4, 255, 2);
    k_text(&t1, cw / 2.0f, pad_y, title, tf, 255, "mt");
    k_text(&t2, cw / 2.0f, pad_y + ts + gap, players, pf, 255, "mt");
    for (int i = 0; i < cw * ch; i++) {
        uint32_t c = 0; int a = 0;
        if (edge.a[i]) { c = CAPTION_EDGE; a = CAPTION_EDGE_A; } else if (fill.a[i]) { c = CAPTION_BG; a = CAPTION_BG_A; }
        if (t1.a[i]) { c = mix8(c, ACCENT, t1.a[i]); a = blend8(a, 255, t1.a[i]); }
        if (t2.a[i]) { c = mix8(c, TEXT, t2.a[i]); a = blend8(a, 255, t2.a[i]); }
        cap.layer.px[i] = c; cap.layer.a[i] = (uint8_t)a;
    }
    k_free(&fill); k_free(&edge); k_free(&t1); k_free(&t2);
    cap.x = (w - cw) / 2; cap.y = top ? BOARD_Y + h / 40 : BOARD_Y + 8 * CELL - ch - h / 40;
    cap.on = true; cap.until = k_now() + CAPTION_SECS;
}
static void strip(char *s, const char *chars)               /* (str.strip(chars)) */
{
    char *t = s; while (*t && strchr(chars, *t)) t++;
    memmove(s, t, strlen(t) + 1);
    for (size_t e = strlen(s); e > 0 && strchr(chars, s[e - 1]); e--) s[e - 1] = 0;
}
static void game_caption(void)
{
    char title[128], year[8], players[160];
    snprintf(title, sizeof title, "%s", game->event); strip(title, " \t");
    snprintf(year, sizeof year, "%.4s", game->date); strip(year, "?."); strip(year, " \t");
    if (year[0]) { char t[128]; snprintf(t, sizeof t, title[0] ? "%s, %s" : "%s%s", title, year); memcpy(title, t, sizeof t); }
    snprintf(players, sizeof players, "%s vs %s", game->white[0] ? game->white : "?", game->black[0] ? game->black : "?");
    k_free(&cap.layer); cap.on = false;
    if (title[0]) make_caption(title, players, false);
}

/* ---------------------------------------------------------------- the board */
typedef struct { const char *b; int hl1, hl2, check, fallen; float angle, drop; } View;   /* what the squares show */
typedef struct { char piece; int x, y; } Moving;

static void tile(kimg *dst, int x, int y, int s, const View *v)
{
    int f = s % 8, r = s / 8; bool light = (f + r) % 2 == 1;
    uint32_t bg = s == v->check ? CHECK_SQ : (s == v->hl1 || s == v->hl2) ? (light ? LIGHT_HL : DARK_HL) : (light ? LIGHT_SQ : DARK_SQ);
    k_rect(dst, x, y, x + CELL - 1, y + CELL - 1, bg);
    uint32_t coord = light ? DARK_SQ : LIGHT_SQ; int pad = CELL / 20 > 2 ? CELL / 20 : 2;
    char t[2] = { 0, 0 };
    if (f == 0) { t[0] = (char)('1' + r); k_text(dst, x + pad, y + pad, t, board_pieces.coord, coord, "lt"); }
    if (r == 0) { t[0] = (char)('a' + f); k_text(dst, x + CELL - pad, y + CELL - pad, t, board_pieces.coord, coord, "rs"); }
    char piece = v->b[s];
    if (!piece) return;
    const kimg *sp = sprite(&board_pieces, piece);
    if (s == v->fallen && v->angle != 0) {
        static kimg turned;
        if (!turned.px) turned = k_new_layer(CELL, CELL);
        tilted(sp, &turned, v->angle, v->drop);
        k_paste_layer(dst, &turned, x, y);
    } else k_paste_layer(dst, sp, x, y);
}
/* a box of the screen drawn afresh (not shown yet): board squares as v says, pieces sliding over them, the caption on top */
static void region(int x0, int y0, int x1, int y1, const View *v, const Moving *mv, int nmv)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    if (x1 <= x0 || y1 <= y0) return;
    kimg sub = k_sub(&screen, x0, y0, x1 - x0, y1 - y0);
    k_fill(&sub, BG);
    for (int s = 0; s < 64; s++) {
        int sx, sy; square_pos(s, &sx, &sy);
        if (sx < x1 && sx + CELL > x0 && sy < y1 && sy + CELL > y0) tile(&sub, sx - x0, sy - y0, s, v);
    }
    for (int i = 0; i < nmv; i++) k_paste_layer(&sub, sprite(&board_pieces, mv[i].piece), mv[i].x - x0, mv[i].y - y0);
    if (cap.on && cap.x < x1 && cap.x + cap.layer.w > x0 && cap.y < y1 && cap.y + cap.layer.h > y0)
        k_paste_layer(&sub, &cap.layer, cap.x - x0, cap.y - y0);
}
static void show(int x0, int y0, int x1, int y1) { cfx_show(x0, y0, x1 - x0, y1 - y0); }

static int fallen = -1;                                    /* a king toppled by checkmate, until the next game */
static View position_view(void)
{
    return (View){ pos.b, last_from, last_to, check_sq, fallen, fallen >= 0 ? FALLEN_ANGLE : 0, fallen >= 0 ? FALLEN_DROP : 0 };
}
static void draw_region(int x0, int y0, int x1, int y1) { View v = position_view(); region(x0, y0, x1, y1, &v, NULL, 0); show(x0, y0, x1, y1); }
static void draw_squares(uint64_t squares)
{
    for (int s = 0; s < 64; s++) if (squares >> s & 1) { int x, y; square_pos(s, &x, &y); draw_region(x, y, x + CELL, y + CELL); }
}
static void draw_board(void) { draw_region(0, BOARD_Y, 8 * CELL, BOARD_Y + 8 * CELL); }
static void show_caption(bool draw) { game_caption(); if (draw && cap.on) draw_region(cap.x, cap.y, cap.x + cap.layer.w, cap.y + cap.layer.h); }
static void hide_caption(void)
{
    if (!cap.on) return;
    cap.on = false;
    draw_region(cap.x, cap.y, cap.x + cap.layer.w, cap.y + cap.layer.h);
}

/* ---------------------------------------------------------------- the clock case */
static kimg case_img, snap;                                 /* (snap: the case as it's on screen, behind a flying piece) */
static int faces[2][4], tray[4], hold_rect[4], plunger_rect[4], border, bar_h, bar_y, press_depth, tray_piece;
static kfont *digit_font; static float cap_h;
enum { HOUR, MINUTE };

static void panel_init(void)
{
    int w = PW, h = H, m = 12 > w / 13 ? 12 : w / 13;
    int top = (int)(h * 0.09), fh = (int)(h * 0.335), gap = (int)(h * 0.025), h3 = (int)(h * 0.03);
    int f0[4] = { m, top, w - m, top + fh }, f1[4] = { m, top + fh + gap, w - m, top + 2 * fh + gap };
    memcpy(faces[HOUR], f0, sizeof f0); memcpy(faces[MINUTE], f1, sizeof f1);
    int t[4] = { m, top + 2 * fh + gap + h3, w - m, h - h3 }; memcpy(tray, t, sizeof t);
    int bar = 4 > h / 80 ? 4 : h / 80;
    int hr[4] = { m, h - (h3 + bar) / 2 - 1, w - m, h - (h3 - bar) / 2 - 1 }; memcpy(hold_rect, hr, sizeof hr);
    border = 4 > w / 55 ? 4 : w / 55;
    float fw = (float)(w - 2 * m - 2 * border);
    const float cap_ratio = 0.75f;               /* ('0' stands 75 px tall in DejaVu Sans Bold at 100 px, as FreeType draws it) */
    int a = fit_size(k_textlength(k_font(100, true), "88"), fw * 0.80f, 300), b = (int)(fh * 0.66 / cap_ratio);
    int size = (a < b ? a : b) & ~1;
    digit_font = k_font(size, true); cap_h = cap_ratio * size;
    int tray_h = tray[3] - tray[1]; tray_piece = 16 > (tray_h - 6) / 2 ? 16 : (tray_h - 6) / 2;
    /* the case: walnut, a faint grain, a dark edge against the board (the plunger drawn on whenever it's shown) */
    case_img = k_new(w, h);
    k_fill(&case_img, CASE_WOOD);
    for (int y = 0; y < h; y += 6) { float l[4] = { 0, (float)y, (float)w, (float)(y + 3) }; k_line(&case_img, l, 2, 1, CASE_GRAIN); }
    { float l[4] = { 0, 0, 0, (float)h }; k_line(&case_img, l, 2, 3, CASE_DARK); }
    bar_h = 8 > h / 30 ? 8 : h / 30;
    bar_y = 4 > top - bar_h - h / 40 ? 4 : top - bar_h - h / 40;
    press_depth = top - bar_y - bar_h - 2;
    int pr_[4] = { (int)(w * 0.36), bar_y, (int)(w * 0.64) + 1, top }; memcpy(plunger_rect, pr_, sizeof pr_);
}
static int face_w(void) { return faces[0][2] - faces[0][0]; }
static int face_h(void) { return faces[0][3] - faces[0][1]; }
/* a box of the case (case coordinates) into dst at x, y */
static void case_crop(kimg *dst, const int r[4], int x, int y)
{
    kimg c = k_sub(&case_img, r[0], r[1], r[2] - r[0], r[3] - r[1]);
    k_paste(dst, &c, x, y);
}
/* the plunger pushed down offset pixels, into dst whose top left is (ox, oy) in the case */
static void draw_plunger(kimg *dst, int offset, float ox, float oy)
{
    float w = PW, top = (float)faces[HOUR][1], cx = w / 2 - ox, y = bar_y + offset - oy;
    k_rrect(dst, cx - w * 0.12f, y, cx + w * 0.12f, y + bar_h, (float)(bar_h / 2), CASE_DARK);
    k_rect(dst, cx - w * 0.03f, y + bar_h - 2, cx + w * 0.03f, top - oy, CASE_DARK);
}
/* the plunger pressed (0..1) of the way in, onto the screen */
static void plunger(float pressed)
{
    const int *r = plunger_rect;
    kimg sub = k_sub(&screen, PX0 + r[0], r[1], r[2] - r[0], r[3] - r[1]);
    case_crop(&sub, r, 0, 0);
    draw_plunger(&sub, (int)(press_depth * pressed), (float)r[0], (float)r[1]);
    show(PX0 + r[0], r[1], PX0 + r[2], r[3]);
}
/* the hold bar k of the way full (k < 0: just the case, as it was), onto the screen */
static void hold_bar(float k)
{
    const int *r = hold_rect;
    kimg sub = k_sub(&screen, PX0 + r[0], r[1], r[2] - r[0], r[3] - r[1]);
    case_crop(&sub, r, 0, 0);
    if (k >= 0) {
        for (int y = 0; y < sub.h; y++) for (int x = 0; x < sub.w; x++) {
            uint32_t p = sub.px[y * sub.stride + x];
            sub.px[y * sub.stride + x] = k_rgb(k_r(p) * 140 >> 8, k_g(p) * 140 >> 8, k_b(p) * 140 >> 8);
        }
        int fill = (int)lroundf(sub.w * k);
        if (fill) k_rect(&sub, 0, 0, fill - 1, sub.h - 1, FACE);
    }
    show(PX0 + r[0], r[1], PX0 + r[2], r[3]);
}
/* the case behind a face, with an empty cream face on it: into dst (face-sized) */
static void face_base(kimg *dst, int key)
{
    case_crop(dst, faces[key], 0, 0);
    float r = (float)((dst->w < dst->h ? dst->w : dst->h) / 6);
    k_rrect(dst, 0, 0, dst->w - 1, dst->h - 1, r, FACE);
    k_rrect_outline(dst, 0, 0, dst->w - 1, dst->h - 1, r, CASE_DARK, border);
}
static void face(kimg *dst, int key, const char *text)
{
    face_base(dst, key);
    k_text(dst, dst->w / 2.0f, dst->h / 2.0f + cap_h / 2, text, digit_font, key == HOUR ? HOUR_INK : MINUTE_INK, "ms");
}
static void face_show(int key, const kimg *img)
{
    kimg sub = k_sub(&screen, PX0 + faces[key][0], faces[key][1], face_w(), face_h());
    k_paste(&sub, img, 0, 0);
    show(PX0 + faces[key][0], faces[key][1], PX0 + faces[key][2], faces[key][3]);
}
static void face_to_screen(int key, const char *text)
{
    kimg sub = k_sub(&screen, PX0 + faces[key][0], faces[key][1], face_w(), face_h());
    face(&sub, key, text);
    show(PX0 + faces[key][0], faces[key][1], PX0 + faces[key][2], faces[key][3]);
}
/* where each lost piece sits in the tray, per row */
static void tray_slots(const Captured *c, int xy[2][16][2])
{
    int size = tray_piece, pad = border + 2, tw = tray[2] - tray[0], th = tray[3] - tray[1];
    for (int row = 0; row < 2; row++) {
        int n = c->n[row]; if (!n) continue;
        float st = (float)(tw - 2 * pad - size) / (n - 1 > 1 ? n - 1 : 1), step = size * 0.8f < st ? size * 0.8f : st;
        float x = (tw - (step * (n - 1) + size)) / 2;
        int y = (th - 2 * size) / 2 + row * size;
        for (int i = 0; i < n; i++) { xy[row][i][0] = (int)x; xy[row][i][1] = y; x += step; }
    }
}
static Captured shown_captured; static bool tray_shown;
static void draw_tray(const Captured *c)
{
    int tw = tray[2] - tray[0], th = tray[3] - tray[1], mn = tw < th ? tw : th;
    kimg sub = k_sub(&screen, PX0 + tray[0], tray[1], tw, th);
    case_crop(&sub, tray, 0, 0);
    int r = 3 > mn / 14 ? 3 : mn / 14, ew = 2 > border / 2 ? 2 : border / 2, inset = ew;
    k_rrect(&sub, 0, 0, tw - 1, th - 1, (float)r, FELT);
    k_rrect_outline(&sub, 0, 0, tw - 1, th - 1, (float)r, CASE_DARK, ew);
    float l1[4] = { inset + r, inset, tw - inset - r, inset }, l2[4] = { inset, inset + r, inset, th - inset - r };
    k_line(&sub, l1, 2, 3, FELT_SHADOW); k_line(&sub, l2, 2, 3, FELT_SHADOW);
    int xy[2][16][2]; tray_slots(c, xy);
    for (int row = 0; row < 2; row++) for (int i = 0; i < c->n[row]; i++) k_paste_layer(&sub, sprite(&tray_pieces, c->p[row][i]), xy[row][i][0], xy[row][i][1]);
    show(PX0 + tray[0], tray[1], PX0 + tray[2], tray[3]);
    shown_captured = *c; tray_shown = true;
}
static void update_tray(void)
{
    Captured c = captured_pieces(pos.b);
    if (!tray_shown || memcmp(&c, &shown_captured, sizeof c)) draw_tray(&c);
}
static int shown_hour = -1, shown_min = -1;
static void hour_text(int hour, char *buf) { snprintf(buf, 4, "%d", hour % 12 ? hour % 12 : 12); }
static void minute_text(int min, char *buf) { snprintf(buf, 4, "%02d", min); }
static void draw_panel(void)
{
    ktm t; k_local(k_wall(), &t);
    shown_hour = t.hour; shown_min = t.min;
    kimg sub = k_sub(&screen, PX0, 0, PW, H);
    k_paste(&sub, &case_img, 0, 0);
    draw_plunger(&sub, 0, 0, 0);
    char hs[4], ms[4]; hour_text(t.hour, hs); minute_text(t.min, ms);
    face_to_screen(HOUR, hs); face_to_screen(MINUTE, ms);
    Captured c = captured_pieces(pos.b); draw_tray(&c);
    show(PX0, 0, W, H);
}

/* ---------------------------------------------------------------- presses, and animations' frames */
static kpresses pr;
static bool want_caption, want_settings;
static void poll(void)
{
    kpress ev[4]; int n = k_presses(&pr, ev, 4);
    for (int i = 0; i < n; i++) { if (ev[i].kind == K_TAP) want_caption = true; else if (ev[i].kind == K_HOLD) want_settings = true; }
}
static void wait_until(double t)
{
    kp_present();
    if (k_sim > 0) { if (t > k_now()) k_advance(t - k_now()); }
    else for (double now; (now = k_now()) < t;) { kp_sleep(t - now < 0.02 ? t - now : 0.02); poll(); }
    poll();
}
/* an animation lasting secs: k from 0 to 1, a frame at most every FRAME_SECS, always ending on exactly 1.
   Anim a; anim_start(&a, secs); for (float k; anim_frame(&a, &k);) ... */
typedef struct { double t0, next, secs; bool done; } Anim;
static void anim_start(Anim *a, double secs) { a->t0 = a->next = k_now(); a->secs = secs; a->done = false; }
static bool anim_frame(Anim *a, float *k)
{
    if (a->done) { kp_present(); return false; }
    wait_until(a->next);
    double now = k_now(), kk = (now - a->t0) / a->secs;
    a->next = a->next + FRAME_SECS > now ? a->next + FRAME_SECS : now;
    if (kk >= 1) { kk = 1; a->done = true; }
    *k = (float)kk;
    return true;
}
static float ease(float t) { return t * t * (3 - 2 * t); }

/* ---------------------------------------------------------------- moves */
static void promotion_burst(int square)
{
    int sx, sy; square_pos(square, &sx, &sy);
    int c = CELL, reach = (int)(CELL * 0.8);
    int x0 = sx - reach > 0 ? sx - reach : 0, y0 = sy - reach > BOARD_Y ? sy - reach : BOARD_Y;
    int x1 = sx + c + reach < 8 * CELL ? sx + c + reach : 8 * CELL, y1 = sy + c + reach < BOARD_Y + 8 * CELL ? sy + c + reach : BOARD_Y + 8 * CELL;
    View v = position_view();
    const kimg *sp = sprite(&board_pieces, pos.b[square]);
    Anim a; anim_start(&a, BURST_SECS);
    for (float k; anim_frame(&a, &k);) {
        region(x0, y0, x1, y1, &v, NULL, 0);
        float r = c * (0.35f + 0.75f * k), cx = sx + c / 2.0f, cy = sy + c / 2.0f;
        kimg sub = k_sub(&screen, x0, y0, x1 - x0, y1 - y0);
        k_ellipse_outline(&sub, cx - r - x0, cy - r - y0, cx + r - x0, cy + r - y0, ACCENT, (int)(7 * (1 - k)) + 1 > 2 ? (int)(7 * (1 - k)) + 1 : 2);
        k_paste_layer(&sub, sp, sx - x0, sy - y0);
        show(x0, y0, x1, y1);
    }
    draw_region(x0, y0, x1, y1);
}
/* a captured piece arcs off the board into its place in the tray, shrinking on the way */
static void fly_to_tray(char piece, int square)
{
    Captured c = captured_pieces(pos.b);
    int row = is_upper(piece) ? 1 : 0, i = -1;               /* (black's losses are the top row) */
    for (int j = c.n[row] - 1; j >= 0; j--) if (c.p[row][j] == piece) { i = j; break; }
    if (i < 0) return;
    int xy[2][16][2]; tray_slots(&c, xy);
    int end_size = tray_piece, start_size = CELL, sx, sy; square_pos(square, &sx, &sy);
    float ex = PX0 + tray[0] + xy[row][i][0] + end_size / 2.0f, ey = (float)tray[1] + xy[row][i][1] + end_size / 2.0f;
    float bx = sx + start_size / 2.0f, by = sy + start_size / 2.0f, lift = H * 0.22f;
    if (!snap.px) snap = k_new(PW, H);
    kimg from = k_sub(&screen, PX0, 0, PW, H); k_paste(&snap, &from, 0, 0);   /* (the case as it is on screen) */
    View v = position_view();
    const kimg *sp = sprite(&board_pieces, piece);
    kimg small = k_new_layer(CELL, CELL);
    int prev[4] = { 0 }; bool have_prev = false;
    Anim a; anim_start(&a, FLY_SECS);
    for (float k; anim_frame(&a, &k);) {
        float e = ease(k);
        int size = (int)lroundf(start_size + (end_size - start_size) * e); if (size < 4) size = 4;
        int x = (int)lroundf(bx + (ex - bx) * e - size / 2.0f), y = (int)lroundf(by + (ey - by) * e - sinf((float)M_PI * e) * lift - size / 2.0f);
        int box[4] = { x, y, x + size, y + size }, r[4];
        memcpy(r, box, sizeof r);
        if (have_prev) for (int j = 0; j < 2; j++) { if (prev[j] < r[j]) r[j] = prev[j]; if (prev[j + 2] > r[j + 2]) r[j + 2] = prev[j + 2]; }
        region(r[0], r[1], r[2], r[3], &v, NULL, 0);
        int x0 = r[0] < 0 ? 0 : r[0], y0 = r[1] < 0 ? 0 : r[1], x1 = r[2] > W ? W : r[2], y1 = r[3] > H ? H : r[3];
        kimg sub = k_sub(&screen, x0, y0, x1 - x0, y1 - y0);
        if (x1 > PX0) k_paste(&sub, &snap, PX0 - x0, -y0);
        kimg s2 = small; s2.w = s2.h = size;
        resample(sp, 0, 0, CELL, CELL, &s2);
        k_paste_layer(&sub, &s2, x - x0, y - y0);
        show(x0, y0, x1, y1);
        memcpy(prev, box, sizeof prev); have_prev = true;
    }
    k_free(&small);
}
/* checkmate: the beaten king tips over onto its side, and stays down until the next game; a caption names the winner */
static void topple_king(void)
{
    int s = king_square(&pos, pos.white), sx, sy; square_pos(s, &sx, &sy);
    View v = position_view(); v.fallen = s;
    Anim a; anim_start(&a, TOPPLE_SECS);
    for (float k; anim_frame(&a, &k);) {
        float e = k < 0.75f ? (k / 0.75f) * (k / 0.75f) : 1 - 0.08f * sinf((k - 0.75f) / 0.25f * (float)M_PI);
        v.angle = FALLEN_ANGLE * e; v.drop = FALLEN_DROP * e;
        if (v.angle == 0) v.angle = -1e-6f;
        bool was = cap.on; cap.on = false;                 /* (the square alone, as fbclock.py's tile) */
        region(sx, sy, sx + CELL, sy + CELL, &v, NULL, 0);
        cap.on = was;
        show(sx, sy, sx + CELL, sy + CELL);
    }
    fallen = s;
    draw_region(sx, sy, sx + CELL, sy + CELL);
    const char *winner = pos.white ? game->black : game->white;
    char w[80], line[100]; snprintf(w, sizeof w, "%s", winner); strip(w, " \t");
    if (w[0]) snprintf(line, sizeof line, "%s wins", w); else line[0] = 0;
    hide_caption();
    make_caption("Checkmate!", line, sy >= H / 2);
    if (cap.on) draw_region(cap.x, cap.y, cap.x + cap.layer.w, cap.y + cap.layer.h);
}
/* the next move, the piece (and the rook, castling) sliding across rather than jumping */
static void play_move(void)
{
    char before[64]; memcpy(before, pos.b, 64);
    uint64_t old_marks = bit(last_from) | bit(last_to) | bit(check_sq), dirty = step_game();
    if (last_from < 0 || !memcmp(before, pos.b, 64)) { draw_squares(dirty); return; }
    int frm = last_from, to = last_to;
    Moving mv[2]; int from_sq[2], to_sq[2], n = 1;
    mv[0].piece = before[frm]; from_sq[0] = frm; to_sq[0] = to;
    if ((before[frm] == 'K' || before[frm] == 'k') && abs(to - frm) == 2) {
        int rf = to > frm ? frm + 3 : frm - 4, rt = to > frm ? frm + 1 : frm - 1;
        mv[1].piece = before[rf]; from_sq[1] = rf; to_sq[1] = rt; n = 2;
    }
    /* while they slide: the old position less the moving pieces (a captured piece stays until it's landed on), the
       move's squares lit */
    char board[64]; memcpy(board, before, 64);
    for (int i = 0; i < n; i++) board[from_sq[i]] = 0;
    View v = { board, frm, to, -1, -1, 0, 0 };
    uint64_t first = old_marks | bit(frm) | bit(to);
    for (int i = 0; i < n; i++) first |= bit(from_sq[i]);
    for (int s = 0; s < 64; s++) if (first >> s & 1) { int x, y; square_pos(s, &x, &y); region(x, y, x + CELL, y + CELL, &v, NULL, 0); show(x, y, x + CELL, y + CELL); }
    int start[2][2], end[2][2], shown[2][2];
    for (int i = 0; i < n; i++) { square_pos(from_sq[i], &start[i][0], &start[i][1]); square_pos(to_sq[i], &end[i][0], &end[i][1]); shown[i][0] = start[i][0]; shown[i][1] = start[i][1]; }
    Anim a; anim_start(&a, SLIDE_SECS);
    for (float k; anim_frame(&a, &k);) {
        float e = ease(k);
        for (int i = 0; i < n; i++) {
            mv[i].x = (int)lroundf(start[i][0] + (end[i][0] - start[i][0]) * e);   /* (Python's round: halves to even; a pixel) */
            mv[i].y = (int)lroundf(start[i][1] + (end[i][1] - start[i][1]) * e);
        }
        for (int i = 0; i < n; i++) {                   /* where the piece was and where it is now, in one go */
            int ax = shown[i][0], ay = shown[i][1], bx = mv[i].x, by = mv[i].y;
            int r0 = ax < bx ? ax : bx, r1 = ay < by ? ay : by, r2 = (ax > bx ? ax : bx) + CELL, r3 = (ay > by ? ay : by) + CELL;
            region(r0, r1, r2, r3, &v, mv, n); show(r0, r1, r2, r3);
        }
        for (int i = 0; i < n; i++) { shown[i][0] = mv[i].x; shown[i][1] = mv[i].y; }
    }
    draw_squares(dirty | old_marks | bit(frm) | bit(to));     /* settle: captures gone, check shown */
    if ((before[frm] == 'P' || before[frm] == 'p') && pos.b[to] != 'P' && pos.b[to] != 'p') promotion_burst(to);
    for (int s = 0; s < 64; s++) {                            /* a captured piece goes to the tray */
        bool mover = false; for (int i = 0; i < n; i++) if (from_sq[i] == s) mover = true;
        if (before[s] && !mover && pos.b[s] != before[s]) fly_to_tray(before[s], s);
    }
    update_tray();
}

/* ---------------------------------------------------------------- the clock faces changing */
static kimg face_a, face_b, face_c, face_d;                 /* face-sized: old, new, a frame, the base */
/* a minute changes, as a chess clock pressed: the plunger dips, and the minute face flips over like a split-flap */
static void flip_minute(const char *old, const char *new_)
{
    face(&face_a, MINUTE, old); face(&face_b, MINUTE, new_);
    int w = face_w(), h = face_h(), mid = h / 2, seam = 2 > border / 2 ? 2 : border / 2;
    double t0 = k_now();
    for (int i = 1; i <= 3; i++) { wait_until(t0 + PRESS_SECS * i / 3); plunger(i / 3.0f); }
    kimg flap = k_new(w, h);
    for (int i = 1; i <= FLIP_FRAMES; i++) {
        wait_until(t0 + PRESS_SECS + FLIP_SECS * i / FLIP_FRAMES);
        if (i == FLIP_FRAMES) { face_show(MINUTE, &face_b); break; }
        float k = (float)i / FLIP_FRAMES;
        k_paste(&face_c, &face_a, 0, 0);                    /* behind the flap: the new number on top, the old below */
        kimg top = k_sub(&face_b, 0, 0, w, mid); k_paste(&face_c, &top, 0, 0);
        int fh, y, sy0, sh; float shade; const kimg *from;
        if (k < 0.5f) { fh = (int)(mid * (1 - 2 * k)); if (fh < 1) fh = 1; shade = 0.5f * k; y = mid - fh; from = &face_a; sy0 = 0; sh = mid; }
        else { fh = (int)((h - mid) * (2 * k - 1)); if (fh < 1) fh = 1; shade = 0.5f * (1 - k); y = mid; from = &face_b; sy0 = mid; sh = h - mid; }
        kimg f = flap; f.h = fh;
        resample(from, 0, sy0, w, sh, &f);
        k_toward(&f, CASE_DARK, shade);
        k_paste(&face_c, &f, 0, y);
        k_rect(&face_c, 0, mid - seam / 2, w, mid + seam / 2, CASE_DARK);
        face_show(MINUTE, &face_c);
    }
    k_free(&flap);
    for (int i = 1; i <= 3; i++) { wait_until(t0 + PRESS_SECS + FLIP_SECS + PRESS_SECS * i / 3); plunger(1 - i / 3.0f); }
    kp_present();
}
/* the hour changes: the old hour fades, a pawn marches up the face, promotes to a queen in a gold ring, and the queen
   becomes the new hour */
static void promote(const char *old, const char *new_)
{
    face(&face_a, HOUR, old); face(&face_b, HOUR, new_); face_base(&face_d, HOUR);
    int size = promo_pieces.cell, cx = (face_d.w - size) / 2, cy = (face_d.h - size) / 2;
    double fade = PROMOTE_SECS[0], march = PROMOTE_SECS[1], crown = PROMOTE_SECS[2], reveal = PROMOTE_SECS[3], total = fade + march + crown + reveal;
    Anim a; anim_start(&a, total);
    for (float k; anim_frame(&a, &k);) {
        double t = k * total;
        if (t < fade) k_blend(&face_c, &face_a, &face_d, (float)(t / fade));
        else if (t < fade + march) {
            float q = (float)((t - fade) / march), e = ease(q);
            float y = face_d.h + (cy - face_d.h) * e - fabsf(sinf(q * (float)M_PI * 3)) * size * 0.12f;
            k_paste(&face_c, &face_d, 0, 0);
            k_paste_layer(&face_c, sprite(&promo_pieces, 'P'), cx, (int)y);
        } else if (t < fade + march + crown) {
            float q = (float)((t - fade - march) / crown), r = size * (0.45f + 0.35f * q), mx = face_d.w / 2.0f, my = face_d.h / 2.0f;
            k_paste(&face_c, &face_d, 0, 0);
            int wd = (int)(6 * (1 - q)) + 1; if (wd < 2) wd = 2;
            k_ellipse_outline(&face_c, mx - r, my - r, mx + r, my + r, ACCENT, wd);
            k_paste_layer(&face_c, sprite(&promo_pieces, 'Q'), cx, cy);
        } else if (t < total) {
            float q = (float)((t - fade - march - crown) / reveal);
            k_paste(&face_c, &face_d, 0, 0);
            k_paste_layer(&face_c, sprite(&promo_pieces, 'Q'), cx, cy);
            k_blend(&face_c, &face_c, &face_b, q);
        } else break;
        face_show(HOUR, &face_c);
    }
    face_show(HOUR, &face_b);
    kp_present();
}

/* ---------------------------------------------------------------- pressing and holding */
static float hold_shown = -1;                               /* how full the hold bar is drawn (-1: not shown) */
static void lift_plunger(void)
{
    if (hold_shown < 0) return;
    plunger(0); hold_bar(-1); hold_shown = -1;
}
/* while the clock is pressed the plunger sinks, and a bar under the tray fills */
static void update_hold(void)
{
    double held = k_now() - pr.t0;
    if (!pr.down || pr.moved || held < K_TAP_SECS) { lift_plunger(); return; }
    float bar = (float)((held - K_TAP_SECS) / (K_HOLD_SECS - K_TAP_SECS)), level = roundf((bar < 1 ? bar : 1) * 24) / 24;
    if (level == hold_shown) return;
    float k = (float)(held / K_HOLD_SECS);
    plunger(k < 1 ? k : 1); hold_bar(level); hold_shown = level;
}

/* ---------------------------------------------------------------- brightness: the device's day and night levels,
   eased between over three minutes like a lamp dimming */
static kconf device, mine;
static int day_level = 100, night_level = 30;
static double shown_level = -1;
static struct { bool on; double from, to, t0; } fade;
static int level_setting(const char *key, int dflt)
{
    const char *v = k_conf_get(&device, key, NULL);         /* (the device's, else the clock's own from before) */
    if (!v || !*v) v = k_conf_get(&mine, key, NULL);
    if (!v || !*v || (*v != '-' && (*v < '0' || *v > '9'))) return dflt;
    int n = atoi(v);
    return n < MIN_BRIGHTNESS ? MIN_BRIGHTNESS : n > 100 ? 100 : n;
}
static void load_brightness(void)
{
    k_conf_read(&device, "../device.conf"); k_conf_read(&mine, "fbclock.conf");
    day_level = level_setting("DAY_BRIGHTNESS", 100); night_level = level_setting("NIGHT_BRIGHTNESS", 30);
}
static void set_level(double p)
{
    if ((int)lround(p) != (int)lround(shown_level) || shown_level < 0) kp_backlight((int)lround(p));
    shown_level = p;
}
static void apply_brightness(bool ease_there)
{
    if (k_sim > 0) return;
    double target = k_is_night(&device, k_wall()) ? night_level : day_level;
    if (ease_there && shown_level >= 0 && target != shown_level) {
        if (!(fade.on && fade.to == target)) { fade.on = true; fade.from = shown_level; fade.to = target; fade.t0 = k_now(); }
        return;
    }
    fade.on = false; set_level(target);
}
static void update_fade(void)
{
    if (!fade.on) return;
    double k = (k_now() - fade.t0) / FADE_SECS; if (k > 1) k = 1;
    set_level(fade.from + (fade.to - fade.from) * k);
    if (k >= 1) fade.on = false;
}

/* ---------------------------------------------------------------- the clock */
static void tick(void)
{
    ktm t; k_local(k_wall(), &t);
    if (t.hour == shown_hour && t.min == shown_min) return;
    load_brightness(); apply_brightness(true);              /* (day or night may have changed) */
    char oh[4] = "", om[4] = "", hs[4], ms[4];
    if (shown_min >= 0) { hour_text(shown_hour, oh); minute_text(shown_min, om); }
    shown_hour = t.hour; shown_min = t.min;
    hour_text(t.hour, hs); minute_text(t.min, ms);
    if (om[0]) { lift_plunger(); flip_minute(om, ms); } else face_to_screen(MINUTE, ms);
    if (oh[0] && strcmp(oh, hs)) promote(oh, hs); else face_to_screen(HOUR, hs);
    kp_present();
}
static void draw_all(void)
{
    if (BOARD_Y > 0) { k_fill(&screen, BG); show(0, 0, W, H); }
    draw_board(); draw_panel();
    kp_present();
}
static void show_page(void) { cfx_show(0, 0, 0, 0); kp_present(); }
static void settings(void)
{
    k_settings(&screen, show_page, NULL, 0, ACCENT, PRESSED_TEXT);
    hold_shown = -1; tray_shown = false;
    load_brightness(); apply_brightness(false);
    draw_all();
}

int chess_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    const char *text = CHESS_GAMES;
#ifndef KIDS_APP                                            /* (not on a microcontroller: KIDS_APP is its firmware's) */
    char *file = NULL;                                       /* (games.pgn beside the program, when it's there: add your own) */
    FILE *f = fopen((e = getenv("CHESS_GAMES")) && *e ? e : "games.pgn", "rb");
    if (f) {
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        file = malloc((size_t)n + 1);
        if (file && fread(file, 1, (size_t)n, f) == (size_t)n) { file[n] = 0; text = file; }
        fclose(f);
    }
#endif
    load_games(text);
    if (!ngames) { printf("chess: no games\n"); return 1; }
    k_shuffle_init(&order, ngames, &R);
    if (cfx_open((e = getenv("CHESS_FB")) && *e ? e : "/dev/fb0") != 0) { printf("chess: couldn't open the screen\n"); return 1; }
    cfx_rotate(kp_rotated());                                /* (the screen upside down: Device settings > Display) */
    screen = k_view(cfx_background(), W, H, W);
    panel_init();
    pieces_init(&board_pieces, CELL); pieces_init(&tray_pieces, tray_piece); pieces_init(&promo_pieces, (int)(face_h() * 0.62));
    face_a = k_new(face_w(), face_h()); face_b = k_new(face_w(), face_h()); face_c = k_new(face_w(), face_h()); face_d = k_new(face_w(), face_h());
    if (!case_img.px || !face_a.px || !face_b.px || !face_c.px || !face_d.px) { printf("chess: no memory\n"); return 1; }
    printf("chess: %d games\n", ngames);
    load_brightness(); apply_brightness(false);
    int which = (e = getenv("CHESS_GAME")) && *e ? atoi(e) % ngames : -1, plies = (e = getenv("CHESS_PLY")) && *e ? atoi(e) : -1;
    new_game(which);
    for (int i = 0; i < plies && !finished(); i++) step_game();
    if (plies < 6) show_caption(false);
    draw_all();
    double next_move = k_now() + START_HOLD_SECS;
    while (!quit_) {
        if (k_sim > 0 && k_now() >= k_sim) break;
        poll();
        if (want_settings) { want_settings = want_caption = false; settings(); continue; }
        if (want_caption) { want_caption = false; lift_plunger(); hide_caption(); show_caption(true); }
        update_hold();
        if (k_now() >= next_move && !pr.down) {               /* (not while being pressed) */
            if (finished()) {
                new_game(-1); fallen = -1;
                show_caption(false); draw_board(); update_tray();
                next_move = k_now() + START_HOLD_SECS;
            } else {
                play_move();
                if (finished() && mated) topple_king();
                next_move = k_now() + (finished() ? END_HOLD_SECS : MOVE_SECS - SLIDE_SECS);
            }
        }
        if (cap.on && k_now() >= cap.until) hide_caption();
        update_fade();
        tick();
        wait_until(k_now() + FRAME_SECS);
    }
    return 0;
}
