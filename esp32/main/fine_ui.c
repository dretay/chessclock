/* The countdown's Settings pages and the screens between countdowns again at the panel's size (vacfx.h's vfx_ui_fine):
 * each of the engine's calls made on a picture 1.6 times the size (frame.h's frame_fine_hold), which the panel shows
 * instead of the engine's. Its text: the pack's uihi/APP (tools/themegen/build_ui.py --scale 1.6), the same images 1.6
 * times the size; its background: the engine's, scaled as frame.c scales the frame (or, after vfx_ui_bake, what was
 * drawn here). The engine draws its own as well: if anything's missing here (memory, an image), that's shown instead. */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "apps.h"
#include "assets.h"
#include "fine_ui.h"
#include "frame.h"
#include "vacfx.h"

#define S 1.6f
#define W DETAIL_W
#define H DETAIL_H

static uint16_t *px, *baked;       /* the picture; the background at its size, after a bake */
static bool off;                   /* (this page: the engine's shown) */

/* ---- the text: the images by name (a hash table of their places in the blob) */
typedef struct { const char *name; int w, h, ox, oy; const uint8_t *a; } image_t;
static uint8_t *blob; static image_t *images; static int nimages;
#define SLOTS 4096                 /* (8 KB, so malloc puts it in PSRAM: the internal RAM is the WiFi's) */
static int16_t *slot;
static unsigned hash(const char *s) { unsigned h = 2166136261u; while (*s) h = (h ^ (uint8_t)*s++) * 16777619u; return h; }
static bool images_load(void)
{
    if (images) return true;
    char name[40]; snprintf(name, sizeof name, "uihi/%s", app->id);
    size_t n; blob = assets_load(name, &n);
    if (!blob || n < 6 || memcmp(blob, "VUI1", 4)) { free(blob); blob = NULL; return false; }
    uint16_t count; memcpy(&count, blob + 4, 2);
    images = calloc(count, sizeof *images);
    if (!slot) slot = malloc(SLOTS * sizeof *slot);
    if (!images || !slot) { free(images); images = NULL; free(blob); blob = NULL; return false; }
    memset(slot, 0xFF, SLOTS * sizeof *slot);
    size_t o = 6;
    for (int k = 0; k < count && o + 74 <= n; k++) {
        image_t *im = &images[k]; uint16_t wh[2]; int16_t m[3];
        blob[o + 63] = 0; im->name = (const char *)blob + o;
        memcpy(wh, blob + o + 64, 4); memcpy(m, blob + o + 68, 6);
        im->w = wh[0]; im->h = wh[1]; im->ox = m[0]; im->oy = m[1]; im->a = blob + o + 74;
        o += 74 + (size_t)im->w * im->h;
        if (o > n) break;
        unsigned h = hash(im->name) % SLOTS;
        while (slot[h] >= 0) h = (h + 1) % SLOTS;
        slot[h] = (int16_t)k; nimages = k + 1;
    }
    return nimages > 0;
}
static const image_t *image(const char *name)
{
    for (unsigned h = hash(name) % SLOTS; slot[h] >= 0; h = (h + 1) % SLOTS)
        if (!strcmp(images[slot[h]].name, name)) return &images[slot[h]];
    return NULL;
}
static void images_free(void) { free(images); free(blob); images = NULL; blob = NULL; nimages = 0; }

/* (the engine's shown for the rest of this page) */
static void give_up(const char *why)
{
    printf("fine_ui: the engine's page instead (%s)\n", why);
    off = true; frame_fine_release(); px = NULL;
    free(baked); baked = NULL;
}

/* ---- pixels: RGB565, blended in 8 bits */
static inline int div255(int x) { return (x + 128 + ((x + 128) >> 8)) >> 8; }       /* x / 255, rounded */
static inline uint16_t pack(int r, int g, int b) { return (uint16_t)(div255(r * 31) << 11 | div255(g * 63) << 5 | div255(b * 31)); }
static inline void blend(uint16_t *d, int rgb, int a)              /* a: 0..256 */
{
    if (a <= 0) return;
    const uint16_t p = *d;
    const int r = (p >> 11) << 3 | p >> 13, g = (p >> 5 & 63) << 2 | (p >> 9 & 3), b = (p & 31) << 3 | (p >> 2 & 7);
    *d = pack(r + ((((rgb >> 16) & 255) - r) * a >> 8), g + ((((rgb >> 8) & 255) - g) * a >> 8), b + (((rgb & 255) - b) * a >> 8));
}
static inline int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
/* a box of the engine's pixels (exclusive), at this size: the pixels whose middles are in it */
static void box(int x0, int y0, int x1, int y1, int *X0, int *Y0, int *X1, int *Y1)
{
    *X0 = clampi((int)ceilf(x0 * S - 0.5f), 0, W); *X1 = clampi((int)ceilf(x1 * S - 0.5f), 0, W);
    *Y0 = clampi((int)ceilf(y0 * S - 0.5f), 0, H); *Y1 = clampi((int)ceilf(y1 * S - 0.5f), 0, H);
}

/* ---- the calls (frame_draw reads the picture as it is: each waits till it isn't) */
static inline bool ready(void) { if (off || !px) return false; if (frame_wait) frame_wait(); return true; }
static void ui_open(void)
{
    off = false; free(baked); baked = NULL;
    if (!images_load()) { give_up("no uihi in the assets"); return; }
    px = frame_fine_hold();
    if (!px) give_up("no memory");
}
static void bg_changed(void) { free(baked); baked = NULL; }
static void bake(void)
{
    if (off || !px) return;
    if (!baked) baked = malloc((size_t)W * H * sizeof *baked);
    if (!baked) { give_up("no memory to bake"); return; }
    memcpy(baked, px, (size_t)W * H * sizeof *baked);
}
/* the background, scaled as frame.c scales the frame: each pixel from the four around it, in 32nds, the three channels
   at once (RGB565 with its green moved up) */
static const uint8_t from[8] = { 0, 1, 2, 2, 3, 3, 4, 5 }, part[8] = { 26, 14, 2, 22, 10, 30, 18, 6 };
#define SPREAD 0x07E0F81Fu
static inline uint32_t spread(uint32_t p) { return (p | p << 16) & SPREAD; }
static inline uint32_t lerp(uint32_t a, uint32_t b, uint32_t f) { return (a * (32 - f) + b * f) >> 5 & SPREAD; }
static void bg(int x0, int y0, int x1, int y1, int shade)
{
    if (!ready()) return;
    int X0, Y0, X1, Y1; box(x0, y0, x1, y1, &X0, &Y0, &X1, &Y1);
    const uint16_t *lo = vfx_ui_bg_pixels();
    /* (each of the engine's rows scaled across once, for the two or three of these that need it; made when first wanted,
       in PSRAM: the internal RAM is the WiFi's) */
    static struct { uint16_t xa[W], xb[W]; uint8_t xu[W]; uint32_t across[2][W]; } *t;
    if (!t && !(t = malloc(sizeof *t))) { give_up("no memory"); return; }
    uint16_t *xa = t->xa, *xb = t->xb; uint8_t *xu = t->xu; uint32_t (*across)[W] = t->across; int have[2] = { -1, -1 };
    static bool tables;
    if (!tables) {
        for (int X = 0; X < W; X++) { xa[X] = (uint16_t)clampi(X / 8 * 5 + from[X & 7] - 1, 0, SCENE_W - 1); xb[X] = (uint16_t)clampi(X / 8 * 5 + from[X & 7], 0, SCENE_W - 1); xu[X] = part[X & 7]; }
        tables = true;
    }
    for (int Y = Y0; Y < Y1; Y++) {
        uint16_t *d = px + Y * W;
        if (baked) memcpy(d + X0, baked + Y * W + X0, (size_t)(X1 - X0) * 2);
        else {
            const int ya = clampi(Y / 8 * 5 + from[Y & 7] - 1, 0, SCENE_H - 1), yb = clampi(Y / 8 * 5 + from[Y & 7], 0, SCENE_H - 1), v = part[Y & 7];
            const uint32_t *h[2];
            for (int k = 0; k < 2; k++) {
                const int y = k ? yb : ya;
                int slot = have[0] == y ? 0 : have[1] == y ? 1 : -1;
                if (slot < 0) {
                    slot = have[0] == ya || have[0] == yb ? 1 : 0;           /* (keep the one still needed) */
                    const uint16_t *r = lo + y * SCENE_W; uint32_t *o = across[slot];
                    for (int X = X0; X < X1; X++) o[X] = lerp(spread(r[xa[X]]), spread(r[xb[X]]), xu[X]);
                    have[slot] = y;
                }
                h[k] = across[slot];
            }
            for (int X = X0; X < X1; X++) { const uint32_t p = lerp(h[0][X], h[1][X], v); d[X] = (uint16_t)(p | p >> 16); }
        }
        if (shade != 256)
            for (int X = X0; X < X1; X++) {
                const uint16_t p = d[X];
                d[X] = (uint16_t)(((p >> 11) * shade >> 8) << 11 | ((p >> 5 & 63) * shade >> 8) << 5 | ((p & 31) * shade >> 8));
            }
    }
    frame_fine_mark(X0, Y0, X1, Y1);
}
/* how much of the pixel whose middle is (x, y) is inside the rounded box (edges x0..x1, y0..y1; radius r): 0..1 */
static float rr_cover(float x, float y, float x0, float y0, float x1, float y1, float r)
{
    if (x1 <= x0 || y1 <= y0) return 0;
    r = clampf(r, 0, fminf(x1 - x0, y1 - y0) / 2);
    const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, qx = fabsf(x - cx) - ((x1 - x0) / 2 - r), qy = fabsf(y - cy) - ((y1 - y0) / 2 - r);
    const float d = qx <= 0 || qy <= 0 ? fmaxf(qx, qy) - r : sqrtf(qx * qx + qy * qy) - r;     /* (the corners: a curve) */
    return clampf(0.5f - d, 0, 1);
}
static void round_(int x0, int y0, int x1, int y1, int r, int rgb, int alpha, int line_rgb, int line_alpha)
{
    if (!ready()) return;
    int X0, Y0, X1, Y1; box(x0, y0, x1, y1, &X0, &Y0, &X1, &Y1);
    X0 = clampi(X0 - 1, 0, W); Y0 = clampi(Y0 - 1, 0, H); X1 = clampi(X1 + 1, 0, W); Y1 = clampi(Y1 + 1, 0, H);
    const float a = x0 * S, b = y0 * S, c = x1 * S, e = y1 * S, R = r * S;
    /* (inside the fill all the way, of the box less its outline, by more than half a pixel: no edge to work out) */
    const float l = line_alpha ? S : 0, a2 = a + l, b2 = b + l, c2 = c - l, e2 = e - l;
    const float r2 = clampf(R - l, 0.5f, fminf(c2 - a2, e2 - b2) / 2);
    for (int Y = Y0; Y < Y1; Y++) {
        const float py = Y + 0.5f;
        float fx0 = 1, fx1 = 0;
        if (py >= b2 + r2 && py <= e2 - r2) fx0 = a2 + 0.5f, fx1 = c2 - 0.5f;
        else if (py >= b2 + 0.5f && py <= e2 - 0.5f) fx0 = a2 + r2, fx1 = c2 - r2;
        const int F0 = clampi((int)ceilf(fx0 - 0.5f), X0, X1), F1 = clampi((int)floorf(fx1 - 0.5f) + 1, F0, X1);
        if (alpha) for (int X = F0; X < F1; X++) blend(px + Y * W + X, rgb, alpha);
        for (int X = X0; X < X1; X++) {
            if (X == F0 && F1 > F0) { X = F1 - 1; continue; }
            const float outer = rr_cover(X + 0.5f, Y + 0.5f, a, b, c, e, R);
            if (outer <= 0) continue;
            const float inner = line_alpha ? rr_cover(X + 0.5f, Y + 0.5f, a + S, b + S, c - S, e - S, R - S) : outer;
            if (inner > 0 && alpha) blend(px + Y * W + X, rgb, (int)(inner * alpha + 0.5f));
            if (outer > inner) blend(px + Y * W + X, line_rgb, (int)((outer - inner) * line_alpha + 0.5f));
        }
    }
    frame_fine_mark(X0, Y0, X1, Y1);
}
static void text(const char *name, int pen_x, int base_y, int rgb, int alpha)
{
    if (!ready()) return;
    const image_t *im = image(name);
    if (!im) { char why[96]; snprintf(why, sizeof why, "no image \"%.60s\"", name); give_up(why); return; }
    const int X0 = (int)lroundf(pen_x * S) + im->ox, Y0 = (int)lroundf(base_y * S) + im->oy;
    for (int r = 0; r < im->h; r++) {
        const int Y = Y0 + r; if (Y < 0 || Y >= H) continue;
        for (int c = 0; c < im->w; c++) {
            const int X = X0 + c; if (X < 0 || X >= W) continue;
            const int v = im->a[r * im->w + c]; if (v) blend(px + Y * W + X, rgb, v * alpha / 255);
        }
    }
    frame_fine_mark(X0, Y0, X0 + im->w, Y0 + im->h);
}
/* (the engine's: coordinates in 16ths of its pixels; here in this picture's pixels) */
static void line(int ax, int ay, int bx, int by, int w, int rgb, int alpha)
{
    if (!ready()) return;
    const float Ax = ax / 16.f * S, Ay = ay / 16.f * S, Bx = bx / 16.f * S, By = by / 16.f * S, r = w / 32.f * S;
    const int X0 = clampi((int)floorf(fminf(Ax, Bx) - r - 1), 0, W), X1 = clampi((int)ceilf(fmaxf(Ax, Bx) + r + 1), 0, W);
    const int Y0 = clampi((int)floorf(fminf(Ay, By) - r - 1), 0, H), Y1 = clampi((int)ceilf(fmaxf(Ay, By) + r + 1), 0, H);
    const float dx = Bx - Ax, dy = By - Ay, len2 = dx * dx + dy * dy;
    for (int Y = Y0; Y < Y1; Y++)
        for (int X = X0; X < X1; X++) {
            const float qx = X + 0.5f - Ax, qy = Y + 0.5f - Ay, t = len2 > 0 ? clampf((qx * dx + qy * dy) / len2, 0, 1) : 0;
            const float ex = qx - dx * t, ey = qy - dy * t, cov = clampf(r - sqrtf(ex * ex + ey * ey) + 0.5f, 0, 1);
            if (cov > 0) blend(px + Y * W + X, rgb, (int)(cov * alpha + 0.5f));
        }
    frame_fine_mark(X0, Y0, X1, Y1);
}
static void ring(int cx, int cy, int r, int w, int rgb, int alpha)
{
    if (!ready()) return;
    const float Cx = cx / 16.f * S, Cy = cy / 16.f * S, R = r / 16.f * S, hw = w / 32.f * S;
    const int X0 = clampi((int)floorf(Cx - R - hw - 1), 0, W), X1 = clampi((int)ceilf(Cx + R + hw + 1), 0, W);
    const int Y0 = clampi((int)floorf(Cy - R - hw - 1), 0, H), Y1 = clampi((int)ceilf(Cy + R + hw + 1), 0, H);
    for (int Y = Y0; Y < Y1; Y++)
        for (int X = X0; X < X1; X++) {
            const float qx = X + 0.5f - Cx, qy = Y + 0.5f - Cy, cov = clampf(hw - fabsf(sqrtf(qx * qx + qy * qy) - R) + 0.5f, 0, 1);
            if (cov > 0) blend(px + Y * W + X, rgb, (int)(cov * alpha + 0.5f));
        }
    frame_fine_mark(X0, Y0, X1, Y1);
}
static void flush(void) {}
static void ui_close(void)
{
    frame_fine_release(); px = NULL; off = false;
    free(baked); baked = NULL;
    images_free();
}

static const vfx_ui_fine_t fine = { ui_open, bg_changed, bake, bg, round_, text, line, ring, flush, ui_close };
void fine_ui_start(void) { vfx_ui_fine = &fine; }
