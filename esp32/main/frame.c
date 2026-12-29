/* The apps' frame onto the panel: see frame.h. Bilinear, with constant weights: the panel's pixel k of a tile's eight is
 * at (k + 1/2) * 5/8 - 1/2 of its five, which needs one pixel more on each side. */
#include "frame.h"
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"

#define TW (SCENE_W / 5)
#define TH (SCENE_H / 5)
#define BAND 8                                  /* rows of tiles done together: 64 of the panel's pixels across, a cache line */

uint16_t *frame_px;
void (*frame_before)(void);
void (*frame_wait)(void);
bool frame_detail_off, frame_cards_off;
static uint16_t *copy;
static frame_layers layers;                     /* (set in frame_take, read in frame_draw: never at once) */
static uint8_t marked[TH][TW], now[TH][TW], before[TH][TW];
static uint8_t dry[TH][(TW + 7) / 8];           /* tiles (bits) with background that isn't water: only they get detail */
static uint8_t again[TH]; static bool whole;     /* all of it, those rows: drawn, changed or not */
static uint8_t force[TH][(TW + 7) / 8];         /* tiles (bits) drawn, changed or not */
#define DRY(t, x) (dry[t][(x) >> 3] >> ((x) & 7) & 1)
#define FORCED(t, x) (force[t][(x) >> 3] >> ((x) & 7) & 1)

/* the cards (frame_cards): as at the last frame_take, where they are (in the frame: x0 to x1, y0 to y1, exclusive), and
   each op's place on the panel's picture */
static frame_cards_t cards; static int cx0, cy0, cx1, cy1, hx[12], hy[12], hhh[12];

/* pages at the panel's size: what frame_draw shows (fine, as at the last frame_take) and the app's (the kit's, kit_px;
   the countdown's, ui_px, and its tiles marked) */
enum { NONE, KIT, UI };
static uint16_t *fine; static int mode, mode_next;
static uint32_t *kit_px; static bool kit_shown, kit_showing;
/* (ui_marked: the panel's tiles, 8x8, the frame's 5x5. Made when first wanted, as the pictures are: in PSRAM, the
   internal RAM being the WiFi's, whose packets from the C6 need it) */
static uint16_t *ui_px, *ui_old, *ui_drawn; static uint8_t (*ui_marked)[TW];
static kimg fine_im;
static kimg *fine_page(void)
{
    if (mode_next == UI) return NULL;
    if (!kit_px) kit_px = calloc((size_t)DETAIL_W * DETAIL_H, sizeof *kit_px);
    if (!kit_px) return NULL;
    mode_next = KIT;
    fine_im = (kimg){ DETAIL_W, DETAIL_H, DETAIL_W, kit_px, NULL, 0, (float)DETAIL_W / SCENE_W };
    return &fine_im;
}
static void fine_show(void) { kit_shown = true; kit_showing = true; kp_present(); kit_showing = false; }
void frame_fine_pages(void) { k_fine = fine_page; k_fine_show = fine_show; }
void frame_fine_present(void)
{
    if (mode_next != KIT || kit_showing) return;
    free(kit_px); kit_px = NULL; mode_next = NONE;           /* (frame_draw reads only fine) */
}
uint16_t *frame_fine_hold(void)
{
    if (!ui_px && ui_old) { if (frame_wait) frame_wait(); ui_px = ui_old; ui_old = NULL; memset(ui_px, 0, (size_t)DETAIL_W * DETAIL_H * sizeof *ui_px); }
    if (!ui_marked && !(ui_marked = calloc(TH, sizeof *ui_marked))) return NULL;
    if (!ui_px) ui_px = calloc((size_t)DETAIL_W * DETAIL_H, sizeof *ui_px);
    if (ui_px) { mode_next = UI; free(kit_px); kit_px = NULL; }
    return ui_px;
}
void frame_fine_mark(int x0, int y0, int x1, int y1)
{
    x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > DETAIL_W ? DETAIL_W : x1; y1 = y1 > DETAIL_H ? DETAIL_H : y1;
    if (x0 >= x1 || !ui_marked) return;
    for (int t = y0 / 8; t * 8 < y1; t++) memset(&ui_marked[t][x0 / 8], 1, (size_t)((x1 + 7) / 8 - x0 / 8));
}
void frame_fine_release(void)
{
    if (mode_next != UI) return;
    ui_old = ui_px; ui_px = NULL; mode_next = NONE;          /* (frame_draw may be reading it: freed in frame_take) */
}
const uint16_t *frame_fine_shown(void) { return mode == KIT ? fine : mode == UI ? ui_drawn : NULL; }
static inline uint16_t to565(uint32_t p)
{
    return (uint16_t)(((p >> 16 & 255) * 31 + 127) / 255 << 11 | ((p >> 8 & 255) * 63 + 127) / 255 << 5 | ((p & 255) * 31 + 127) / 255);
}
/* (in frame_take: frame_draw isn't running) */
static void fine_take(void)
{
    free(ui_old); ui_old = NULL;
    if (mode_next != mode) {
        if (mode_next != KIT) { free(fine); fine = NULL; }
        else if (!fine && !(fine = malloc((size_t)DETAIL_W * DETAIL_H * sizeof *fine))) { mode = NONE; return; }   /* (no memory: the frame) */
        if (mode_next == UI) memset(ui_marked, 1, (size_t)TH * sizeof *ui_marked);
        if (mode_next == KIT) kit_shown = true;
        mode = mode_next;
        frame_redraw();
    }
    ui_drawn = mode == UI ? ui_px : NULL;
    if (mode == KIT && kit_shown) {
        for (int i = 0; i < DETAIL_W * DETAIL_H; i++) fine[i] = to565(kit_px[i]);
        kit_shown = false; frame_redraw();
    }
    if (mode == UI)
        for (int t = 0; t < TH; t++)
            for (int x = 0; x < TW; x++) {
                if (!ui_marked[t][x]) continue;
                ui_marked[t][x] = 0;
                marked[t][x] = 1; force[t][x >> 3] |= (uint8_t)(1 << (x & 7));      /* (drawn, the frame changed or not) */
            }
}

void frame_init(uint16_t *px, uint16_t *second) { frame_px = px; copy = second; frame_redraw(); }
const uint16_t *frame_shown(void) { return copy; }
void frame_redraw(void) { memset(marked, 1, sizeof marked); whole = true; }
void frame_redraw_detail(int y0, int y1)
{
    for (int t = y0 / 8; t <= (y1 - 1) / 8 && t < TH; t++) { memset(marked[t], 1, TW); again[t] = 1; }
}

static inline int floor5(int v) { return (v + 5) / 5 - 1; }        /* floor(v / 5), v >= -5 */

void frame_mark(int y, int x0, int x1)
{
    if (y < 0 || y >= SCENE_H) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= SCENE_W) x1 = SCENE_W - 1;
    if (x0 > x1) return;
    /* (a tile is drawn from its own five and one more each side, so a pixel at its edge is in two) */
    int a = floor5(x0 - 1), b = floor5(x1 + 1), c = floor5(y - 1), d = floor5(y + 1);
    if (a < 0) a = 0;
    if (b >= TW) b = TW - 1;
    if (c < 0) c = 0;
    if (d >= TH) d = TH - 1;
    for (int t = c; t <= d; t++) memset(&marked[t][a], 1, (size_t)(b - a + 1));
}

/* the fx libraries' screen (kit_port.h): what they change, as RGB565 */
void kp_row(int y, int x, const uint32_t *s, int n)
{
    if (y < 0 || y >= SCENE_H) return;
    if (x < 0) { s -= x; n += x; x = 0; }
    if (x + n > SCENE_W) n = SCENE_W - x;
    if (n <= 0) return;
    uint16_t *d = frame_px + y * SCENE_W + x;
    for (int i = 0; i < n; i++) { const uint32_t p = s[i]; d[i] = (uint16_t)((p >> 8 & 0xF800) | (p >> 5 & 0x07E0) | (p >> 3 & 0x001F)); }
    frame_mark(y, x, x + n - 1);
}

void frame_detail(const frame_layers *l)
{
    static const frame_layers none;
    if (!l || !l->bg || !l->detail || frame_detail_off) l = &none;
    frame_layers n = *l;
    if (!n.unlit || !n.light) n.unlit = NULL, n.light = NULL;
    if (!memcmp(&n, &layers, sizeof n)) return;
    const uint8_t *w = n.water;
    for (int t = 0; t < TH; t++)
        for (int x = 0; x < TW; x++) {
            bool any = !w;
            for (int r = 0; r < 5 && !any; r++)
                for (int c = 0; c < 5; c++) any |= !w[(t * 5 + r) * SCENE_W + x * 5 + c];
            if (any) dry[t][x >> 3] |= (uint8_t)(1 << (x & 7)); else dry[t][x >> 3] &= (uint8_t)~(1 << (x & 7));
        }
    layers = n;
    frame_redraw();
}

void frame_detail_now(frame_layers *l) { *l = layers; }

static void redraw_area(int x0, int y0, int x1, int y1)       /* (the frame's pixels, exclusive) */
{
    for (int t = (y0 - 1) / 5 < 0 ? 0 : (y0 - 1) / 5; t < TH && t * 5 <= y1; t++)
        for (int x = (x0 - 1) / 5 < 0 ? 0 : (x0 - 1) / 5; x < TW && x * 5 <= x1; x++) { marked[t][x] = 1; force[t][x >> 3] |= (uint8_t)(1 << (x & 7)); }
}
void frame_cards(const frame_cards_t *c)
{
    frame_cards_t n; memset(&n, 0, sizeof n);
    if (c && c->n > 0 && c->hw > 0 && !frame_cards_off) {
        n.n = c->n < 12 ? c->n : 12; memcpy(n.op, c->op, sizeof *n.op * (size_t)n.n);
        memcpy(n.lo, c->lo, sizeof n.lo); memcpy(n.hi, c->hi, sizeof n.hi);
        n.lw = c->lw; n.lh = c->lh; n.hw = c->hw; n.hh = c->hh;
    }
    if (!memcmp(&n, &cards, sizeof n)) return;
    if (cards.n) redraw_area(cx0, cy0, cx1, cy1);
    cards = n;
    cx0 = SCENE_W; cy0 = SCENE_H; cx1 = cy1 = 0;
    for (int i = 0; i < n.n; i++) {
        const frame_card_op *o = &n.op[i];
        const int top = o->flap ? (o->from_bottom ? o->y - o->hh : o->y) : o->y, bot = o->flap ? top + o->hh : o->y + n.lh;
        cx0 = o->x < cx0 ? o->x : cx0; cx1 = o->x + n.lw > cx1 ? o->x + n.lw : cx1;
        cy0 = top < cy0 ? top : cy0; cy1 = bot > cy1 ? bot : cy1;
        hx[i] = frame_up(o->x); hy[i] = frame_up(o->y); hhh[i] = frame_up(o->hh);
    }
    cx0 = cx0 < 0 ? 0 : cx0; cy0 = cy0 < 0 ? 0 : cy0; cx1 = cx1 > SCENE_W ? SCENE_W : cx1; cy1 = cy1 > SCENE_H ? SCENE_H : cy1;
    if (!n.n || cx1 <= cx0 || cy1 <= cy0) { cards.n = 0; return; }
    redraw_area(cx0, cy0, cx1, cy1);
}

/* the cards' ops composited at the pixel (x, y), of the frame's (hi false) or the panel's picture: premultiplied */
int frame_card_at(bool hi, int x, int y, int c[3]);
bool frame_card_valid(int x, int y)
{
    return cards.n && x >= cx0 && x < cx1 && y >= cy0 && y < cy1;
}
static int card_at(bool hi, int x, int y, int c[3], const uint8_t *ops, int nops)     /* (ops: which of them, in order) */
{
    const int w = hi ? cards.hw : cards.lw, h = hi ? cards.hh : cards.lh;
    int A = 0; c[0] = c[1] = c[2] = 0;
    for (int j = 0; j < nops; j++) {
        const int i = ops[j]; const frame_card_op *o = &cards.op[i];
        const uint8_t *im = hi ? cards.hi[o->img] : cards.lo[o->img];
        const int ox = hi ? hx[i] : o->x, oy = hi ? hy[i] : o->y, u = x - ox;
        if (!im || u < 0 || u >= w) continue;
        const uint8_t *s; int a;
        if (!o->flap) {
            const int v = y - oy; if (v < 0 || v >= h) continue;
            s = im + ((size_t)v * w + u) * 4; a = s[3] * o->level >> 8;
        } else {
            const int hh = hi ? hhh[i] : o->hh; if (hh <= 0) continue;
            const int v = o->from_bottom ? y - (oy - hh) : y - oy; if (v < 0 || v >= hh) continue;
            int sr = v * h / hh; sr = sr >= h ? h - 1 : sr;
            s = im + ((size_t)sr * w + u) * 4; a = s[3];
        }
        if (!a) continue;
        const int ia = 255 - a;
        for (int k = 0; k < 3; k++) c[k] = (s[k] * o->level >> 8) + frame_div255(c[k] * ia);
        A = a + frame_div255(A * ia);
    }
    return A;
}
static const uint8_t ALL[12] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
int frame_card_at(bool hi, int x, int y, int c[3]) { return card_at(hi, x, y, c, ALL, cards.n); }
/* the ops that may draw on a tile (its five by five, and a pixel more: the panel's rounding) */
static int card_ops(int tx, int ty, uint8_t *ops)
{
    int n = 0;
    for (int i = 0; i < cards.n; i++) {
        const frame_card_op *o = &cards.op[i];
        const int top = o->flap ? (o->from_bottom ? o->y - o->hh : o->y) : o->y, bot = o->flap ? top + o->hh : o->y + cards.lh;
        if (o->x - 1 < tx * 5 + 5 && o->x + cards.lw + 1 > tx * 5 && top - 1 < ty * 5 + 5 && bot + 1 > ty * 5) ops[n++] = (uint8_t)i;
    }
    return n;
}

int frame_take(void)
{
    if (frame_before) frame_before();
    fine_take();
    /* what's marked, but the same as before (the engine marks each row from its first water to its last, the land
       between too): not drawn, unless a tile next to it changed (a tile's drawn from one pixel more each side) */
    if (!whole) {
        uint8_t (*changed)[TW] = now;              /* (now is free till it's set below: frame_draw has finished with it) */
        for (int t = 0; t < TH; t++)
            for (int x = 0; x < TW; x++) {
                bool c = false;
                for (int r = 0; marked[t][x] && r < 5 && !c; r++) c = memcmp(copy + (t * 5 + r) * SCENE_W + x * 5, frame_px + (t * 5 + r) * SCENE_W + x * 5, 10) != 0;
                changed[t][x] = c;
            }
        for (int t = 0; t < TH; t++)
            for (int x = 0; x < TW; x++)
                if (marked[t][x] && !again[t] && !FORCED(t, x)) {
                    bool near = false;
                    for (int u = t > 0 ? t - 1 : 0; u <= t + 1 && u < TH && !near; u++)
                        for (int v = x > 0 ? x - 1 : 0; v <= x + 1 && v < TW; v++) near |= changed[u][v];
                    marked[t][x] = near;
                }
        memset(now, 0, sizeof now);
    }
    whole = false; memset(again, 0, sizeof again); memset(force, 0, sizeof force);
    int tiles = 0;
    for (int t = 0; t < TH; t++) {
        int a = TW, b = -1;
        for (int x = 0; x < TW; x++) if (marked[t][x]) { if (x < a) a = x; b = x; tiles++; }
        for (int y = t * 5; b >= 0 && y < t * 5 + 5; y++)
            memcpy(copy + y * SCENE_W + a * 5, frame_px + y * SCENE_W + a * 5, (size_t)(b - a + 1) * 5 * 2);
    }
    if (!tiles) return 0;
    memcpy(now, marked, sizeof now);
    memset(marked, 0, sizeof marked);
    return tiles;
}

/* RGB565 with its green moved up, so all three channels blend in one multiplication (weights in 32nds) */
#define SPREAD 0x07E0F81Fu
static inline uint32_t spread(uint32_t p) { return (p | p << 16) & SPREAD; }
static inline uint32_t lerp(uint32_t a, uint32_t b, uint32_t f) { return (a * (32 - f) + b * f) >> 5 & SPREAD; }

static const uint8_t from[8] = { 0, 1, 2, 2, 3, 3, 4, 5 };          /* of the seven: one before, five, one after */
static const uint8_t part[8] = { 26, 14, 2, 22, 10, 30, 18, 6 };    /* ... and how far to the next, in 32nds */
static const uint8_t nearest[8] = { 0, 0, 1, 2, 2, 3, 4, 4 };       /* the five's pixel nearest each of the eight */

static void across(uint32_t h[7][8], const uint16_t *src, int tx, int ty)    /* seven rows of five, to eight */
{
    for (int r = 0; r < 7; r++) {
        int y = ty * 5 + r - 1; y = y < 0 ? 0 : y >= SCENE_H ? SCENE_H - 1 : y;
        const uint16_t *s = src + y * SCENE_W + tx * 5;
        uint32_t e[7];
        e[0] = spread(tx ? s[-1] : s[0]);
        for (int i = 0; i < 5; i++) e[i + 1] = spread(s[i]);
        e[6] = spread(tx < TW - 1 ? s[5] : s[4]);
        for (int k = 0; k < 8; k++) h[r][k] = lerp(e[from[k]], e[from[k] + 1], part[k]);
    }
}

static void fine_tile(uint16_t *fb, bool flip, int tx, int ty)
{
    const uint16_t *src = mode == KIT ? fine : ui_drawn;
    const int X = tx * 8, Y = ty * 8 + FRAME_TOP;
    uint16_t *d = flip ? fb + (PANEL_H - 1 - X) * PANEL_W + Y : fb + X * PANEL_W + (PANEL_W - 1 - Y);
    for (int k = 0; k < 8; k++, d += flip ? -PANEL_W : PANEL_W)
        for (int j = 0; j < 8; j++) {
            d[flip ? j : -j] = src[(ty * 8 + j) * DETAIL_W + X + k];
        }
}

static void tile(uint16_t *fb, bool flip, int tx, int ty, const frame_layers *l)
{
    if (mode) { fine_tile(fb, flip, tx, ty); return; }
    uint32_t h[7][8], hu[7][8];
    across(h, copy, tx, ty);
    /* which of the five by five are the plain background, if there's detail for it; and whether any has window light */
    uint8_t plain[5][5]; bool any = false, lit = false;
    const uint8_t *dt = l->detail, *lt = l->light;
    if (l->bg && dt && DRY(ty, tx))
        for (int r = 0; r < 5; r++)
            for (int c = 0; c < 5; c++) {
                const int i = (ty * 5 + r) * SCENE_W + tx * 5 + c;
                any |= plain[r][c] = copy[i] == l->bg[i] && !(l->water && l->water[i]);
                lit |= plain[r][c] && l->unlit && copy[i] != l->unlit[i];
            }
    if (lit) across(hu, l->unlit, tx, ty);
    /* the cards' pixels (of the five by five) that are still the engine's, and how much of each is card */
    uint8_t ca[5][5], cc[5][5][3]; bool card = false; uint8_t ops[12]; int nops = 0;
    if (cards.n && tx * 5 + 5 > cx0 && tx * 5 < cx1 && ty * 5 + 5 > cy0 && ty * 5 < cy1 && (nops = card_ops(tx, ty, ops)) > 0)
        for (int r = 0; r < 5; r++)
            for (int c = 0; c < 5; c++) {
                const int x = tx * 5 + c, y = ty * 5 + r;
                int v[3] = { 0, 0, 0 };
                ca[r][c] = (uint8_t)(x >= cx0 && x < cx1 && y >= cy0 && y < cy1 ? card_at(false, x, y, v, ops, nops) : 0);
                cc[r][c][0] = (uint8_t)v[0]; cc[r][c][1] = (uint8_t)v[1]; cc[r][c][2] = (uint8_t)v[2];
                card |= ca[r][c] > 0;
            }
    /* the cards at the panel's size, by rows (as their pictures are kept: the panel's columns would miss the cache) */
    uint8_t ha[8][8], hc[8][8][3];       /* (bytes: the draw task's stack is small) */
    for (int j = 0; card && j < 8; j++)
        for (int k = 0; k < 8; k++) {
            int v[3] = { 0, 0, 0 };
            ha[j][k] = (uint8_t)(ca[nearest[j]][nearest[k]] ? card_at(true, tx * 8 + k, ty * 8 + j, v, ops, nops) : 0);
            hc[j][k][0] = (uint8_t)v[0]; hc[j][k][1] = (uint8_t)v[1]; hc[j][k][2] = (uint8_t)v[2];
        }
    /* down: the picture's columns are the panel's rows, so each eight pixels written are side by side */
    const int X = tx * 8, Y = ty * 8 + FRAME_TOP;
    uint16_t *d = flip ? fb + (PANEL_H - 1 - X) * PANEL_W + Y : fb + X * PANEL_W + (PANEL_W - 1 - Y);
    for (int k = 0; k < 8; k++, d += flip ? -PANEL_W : PANEL_W)
        for (int j = 0; j < 8; j++) {
            const uint32_t a = h[from[j]][k], b = h[from[j] + 1][k], f = part[j];
            if (card && ca[nearest[j]][nearest[k]]) {
                /* the card at the panel's size, over what the engine's card lets through of the scene there */
                const int la = ca[nearest[j]][nearest[k]]; const uint8_t *lc = cc[nearest[j]][nearest[k]];
                const uint16_t q = copy[(ty * 5 + nearest[j]) * SCENE_W + tx * 5 + nearest[k]];
                const uint32_t p0 = lerp(a, b, f), p = (p0 | p0 >> 16) & 0xFFFF;
                const int fq[3] = { (q >> 11) << 3 | q >> 13, (q >> 5 & 63) << 2 | (q >> 9 & 3), (q & 31) << 3 | (q >> 2 & 7) };
                const int fp[3] = { (int)(p >> 11) << 3 | (int)(p >> 13), (int)(p >> 5 & 63) << 2 | (int)(p >> 9 & 3), (int)(p & 31) << 3 | (int)(p >> 2 & 7) };
                static const uint8_t bayer[4][4] = { { 0, 4, 1, 5 }, { 6, 2, 7, 3 }, { 1, 5, 0, 4 }, { 7, 3, 6, 2 } };
                const int dz = bayer[j & 3][k & 3];
                int o[3];
                for (int m = 0; m < 3; m++) o[m] = hc[j][k][m] + frame_card_bg(fq[m], lc[m], la, ha[j][k], fp[m]);
                int rd = (o[0] + dz) >> 3, gr = (o[1] + (dz >> 1)) >> 2, bl = (o[2] + dz) >> 3;
                rd = rd > 31 ? 31 : rd; gr = gr > 63 ? 63 : gr; bl = bl > 31 ? 31 : bl;
                d[flip ? j : -j] = (uint16_t)(rd << 11 | gr << 5 | bl);
                continue;
            }
            if (any && plain[nearest[j]][nearest[k]]) {
                /* (before it's rounded: each channel with five bits more, then times the detail, in 64ths) */
                const int at = (ty * 8 + j) * DETAIL_W + X + k;
                const uint32_t v = a * (32 - f) + b * f, m = dt[at];
                uint32_t bl, rd, gr;
                if (lit) {                               /* (the light, what's above the unlit, where the glass is) */
                    const uint32_t u = hu[from[j]][k] * (32 - f) + hu[from[j] + 1][k] * f, s = lt[at];
                    const uint32_t ub = u & 0x3FF, ur = u >> 11 & 0x3FF, ug = u >> 21, vb = v & 0x3FF, vr = v >> 11 & 0x3FF, vg = v >> 21;
                    bl = (ub * m + (vb > ub ? vb - ub : 0) * s + 1024) >> 11;
                    rd = (ur * m + (vr > ur ? vr - ur : 0) * s + 1024) >> 11;
                    gr = (ug * m + (vg > ug ? vg - ug : 0) * s + 1024) >> 11;
                } else bl = ((v & 0x3FF) * m + 1024) >> 11, rd = ((v >> 11 & 0x3FF) * m + 1024) >> 11, gr = ((v >> 21) * m + 1024) >> 11;
                bl = bl > 31 ? 31 : bl; rd = rd > 31 ? 31 : rd; gr = gr > 63 ? 63 : gr;
                d[flip ? j : -j] = (uint16_t)(rd << 11 | gr << 5 | bl);
                continue;
            }
            const uint32_t p = lerp(a, b, f);
            d[flip ? j : -j] = (uint16_t)(p | p >> 16);
        }
}

void frame_draw(uint16_t *fb, bool flip, int *y0, int *y1)
{
    int a = TW, b = -1;
    const frame_layers l = layers;
    for (int t = 0; t < TH; t += BAND)
        for (int x = 0; x < TW; x++)
            for (int r = t; r < t + BAND; r++)
                if (now[r][x] | before[r][x]) { tile(fb, flip, x, r, &l); if (x < a) a = x; if (x > b) b = x; }
    memcpy(before, now, sizeof before);
    memset(now, 0, sizeof now);
    if (b < 0) { *y0 = *y1 = 0; return; }
    *y0 = flip ? PANEL_H - (b + 1) * 8 : a * 8;
    *y1 = flip ? PANEL_H - a * 8 : (b + 1) * 8;
}

void frame_touch(int px, int py, bool flip, int *x, int *y)
{
    int X = flip ? PANEL_H - 1 - py : py, Y = (flip ? px : PANEL_W - 1 - px) - FRAME_TOP;
    X = X * 5 / 8; Y = Y < 0 ? 0 : Y * 5 / 8;
    *x = X < 0 ? 0 : X >= SCENE_W ? SCENE_W - 1 : X;
    *y = Y >= SCENE_H ? SCENE_H - 1 : Y;
}
