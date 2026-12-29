/* The apps' frame onto the panel: see frame.h. Bilinear, with constant weights: the panel's pixel k of a tile's eight is
 * at (k + 1/2) * 5/8 - 1/2 of its five, which needs one pixel more on each side. */
#include "frame.h"
#include <string.h>
#include "kit_port.h"

#define TW (SCENE_W / 5)
#define TH (SCENE_H / 5)
#define BAND 8                                  /* rows of tiles done together: 64 of the panel's pixels across, a cache line */

uint16_t *frame_px;
void (*frame_before)(void);
bool frame_detail_off;
static uint16_t *copy;
static frame_layers layers;                     /* (set in frame_take, read in frame_draw: never at once) */
static uint8_t marked[TH][TW], now[TH][TW], before[TH][TW];
static uint8_t dry[TH][(TW + 7) / 8];           /* tiles (bits) with background that isn't water: only they get detail */
static uint8_t again[TH]; static bool whole;     /* all of it, those rows: drawn, changed or not */
#define DRY(t, x) (dry[t][(x) >> 3] >> ((x) & 7) & 1)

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

int frame_take(void)
{
    if (frame_before) frame_before();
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
                if (marked[t][x] && !again[t]) {
                    bool near = false;
                    for (int u = t > 0 ? t - 1 : 0; u <= t + 1 && u < TH && !near; u++)
                        for (int v = x > 0 ? x - 1 : 0; v <= x + 1 && v < TW; v++) near |= changed[u][v];
                    marked[t][x] = near;
                }
        memset(now, 0, sizeof now);
    }
    whole = false; memset(again, 0, sizeof again);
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

static void tile(uint16_t *fb, bool flip, int tx, int ty, const frame_layers *l)
{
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
    /* down: the picture's columns are the panel's rows, so each eight pixels written are side by side */
    const int X = tx * 8, Y = ty * 8 + FRAME_TOP;
    uint16_t *d = flip ? fb + (PANEL_H - 1 - X) * PANEL_W + Y : fb + X * PANEL_W + (PANEL_W - 1 - Y);
    for (int k = 0; k < 8; k++, d += flip ? -PANEL_W : PANEL_W)
        for (int j = 0; j < 8; j++) {
            const uint32_t a = h[from[j]][k], b = h[from[j] + 1][k], f = part[j];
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
