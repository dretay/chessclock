/*
 * Wacky Machine's local fork of kidfx. Includes the workshop materials and mechanical assemblies
 * used by the native clock and the Python preview. Keep these changes local to this app.
 *
 * The screen is a background (bg: pictures drawn with Pillow, kfx_blit) and the things that move, drawn
 * over it every frame: the app lists them (kfx_clear, then shapes: ellipses, lines, polygons, rings,
 * sprites, its own), in groups (kfx_group: one thing, a butterfly, a truck), back to front; kfx_frame puts
 * the background back where each group was last frame and is now, draws them all off the screen (out), and
 * copies only those boxes to the screen. Nothing is ever wiped on the screen itself: no blinking. A change
 * to the background reaches the screen the same way (kfx_blit, then kfx_dirty: at the next frame).
 *
 * The screen: XRGB8888, 800x480 (the Linux framebuffer; on a desktop a plain file). Built with KFX_PORT (an app's
 * C version, on a microcontroller) there's no screen here: what changes goes to kp_row (kit/kit_port.h), the
 * platform's. The C apps (apps/NAME/c/, kit/kfx.h) draw their pictures straight into kfx_background() and show
 * them with kfx_show or kfx_dirty.
 */
#ifndef KFX_PORT
#include <fcntl.h>
#ifdef __linux__
#include <linux/fb.h>
#endif
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 800
#define H 480
#define MAXV 32                                      /* a polygon's corners */
#define MAXOP 3000
#define MAXG 600
#define POOL 24000
#define MAXSPR 160

static uint32_t *fb, *bg, *out; static size_t fb_len; static int fb_stride = W;
/* where the frame's put together: out holds rows out_y0..out_y1 (the whole screen; on a microcontroller a band of
   KFX_BAND_ROWS at a time: see kfx_frame) */
#if defined(KFX_PORT) && !defined(KFX_BAND_ROWS)
#define KFX_BAND_ROWS 48
#endif
static int out_y0 = 0, out_y1 = H;
#define OUT(x, y) (out + ((y) - out_y0) * W + (x))
/* the screen upside down (the device's ROTATE, device.conf: Device settings > Display > Rotate screen): what's
   drawn goes out turned round, so the app draws as always. kfx_rotate(1) before drawing anything. */
static int rot;
void kfx_rotate(int on) { rot = !!on; }
#ifdef KFX_PORT
void kp_row(int y, int x, const uint32_t *s, int n);              /* the platform's (kit/kit_port.h): n pixels of row y from x */
static void fb_row(int y, int x, const uint32_t *s, int n) { if (n > 0) kp_row(y, x, s, n); }
#define FB_PUT(x, y, p) do { uint32_t p_ = (p); kp_row((y), (x), &p_, 1); } while (0)
#define FB_GET(x, y) bg[(y) * W + (x)]
static int kfx_big(void);
int kfx_open(const char *fbdev) {
    (void)fbdev; (void)fb; (void)fb_len; (void)fb_stride; (void)rot;
    bg = calloc(W * H, 4); out = calloc(W * KFX_BAND_ROWS, 4);
    return bg && out && kfx_big() == 0 ? 0 : -1;
}
#else
static inline uint32_t *fbp(int x, int y) { return rot ? fb + (H - 1 - y) * fb_stride + (W - 1 - x) : fb + y * fb_stride + x; }
static void fb_row(int y, int x, const uint32_t *s, int n) {      /* n pixels of row y from x, to the screen */
    if (n <= 0) return;
    if (!rot) { memcpy(fb + y * fb_stride + x, s, (size_t)n * 4); return; }
    uint32_t *d = fbp(x, y); for (int i = 0; i < n; i++) *d-- = s[i];
}
#define FB_PUT(x, y, p) (*fbp((x), (y)) = (p))
#define FB_GET(x, y) (*fbp((x), (y)))

int kfx_open(const char *fbdev) {
    int fd = open(fbdev, O_RDWR | O_CREAT, 0644);
    if (fd < 0) { perror(fbdev); return -1; }
#ifdef __linux__
    struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0) {
        if (ioctl(fd, FBIOGET_FSCREENINFO, &f)) { perror("fb ioctl"); return -1; }
        if (v.xres != W || v.yres != H || v.bits_per_pixel != 32) { fprintf(stderr, "kidfx: need %dx%d at 32 bpp\n", W, H); return -1; }
        fb_stride = (int)(f.line_length / 4); fb_len = f.line_length * H;
    } else
#endif
    { fb_len = W * H * 4; if (ftruncate(fd, (off_t)fb_len)) { perror("ftruncate"); return -1; } }
    fb = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { perror("mmap"); return -1; }
    bg = calloc(W * H, 4); out = calloc(W * H, 4);
    return bg && out ? 0 : -1;
}
#endif
uint32_t *kfx_background(void) { return bg; }                   /* (the C apps draw into it) */
/* part of the background to the screen at once (w <= 0: all of it): a page, a whole new screen */
void kfx_show(int x, int y, int w, int h) {
    if (w <= 0) { x = 0; y = 0; w = W; h = H; }
    for (int j = y; j < y + h && j < H; j++) fb_row(j, x, bg + j * W + x, w);
}

/* A picture (RGB, packed) into the background at x, y; onto the screen at once too if to_screen (only
   for a whole new screen: else kfx_dirty, so it goes with the next frame). */
void kfx_blit(int x, int y, int w, int h, const uint8_t *rgb, int to_screen) {
    for (int j = 0; j < h; j++) {
        int yy = y + j; if (yy < 0 || yy >= H) continue;
        const uint8_t *s = rgb + (size_t)j * w * 3;
        for (int i = 0; i < w; i++, s += 3) {
            int xx = x + i; if (xx < 0 || xx >= W) continue;
            uint32_t p = ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2];
            bg[yy * W + xx] = p;
            if (to_screen) FB_PUT(xx, yy, p);
        }
    }
}

/* The screen as it is (RGB, packed) into rgb: a page put back after Settings. */
void kfx_read(int x, int y, int w, int h, uint8_t *rgb) {
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        uint32_t p = FB_GET(x + i, y + j); uint8_t *d = rgb + ((size_t)j * w + i) * 3;
        d[0] = p >> 16; d[1] = p >> 8; d[2] = p;
    }
}

/* ------------------------------------------------------------------ colour, filling */
static inline uint32_t blend(uint32_t d, uint32_t s, int a) {        /* a: 0..256 */
    uint32_t rb = d & 0xff00ff, g = d & 0xff00;
    rb += (((s & 0xff00ff) - rb) * (uint32_t)a >> 8) & 0xff00ff;
    g += (((s & 0xff00) - g) * (uint32_t)a >> 8) & 0xff00;
    return rb | g;
}
#include "workshop.h"
#include "workshop.c"

static int casting;
static int reflection;
static int light = 256;                                      /* the scene's light: 256 day, less at night */
static uint32_t night_rgb = 0x0c1830;                        /* what the dark goes towards */
static inline uint32_t lit(uint32_t rgb, int l) {
    if (l >= 256) return rgb;
    return blend(night_rgb, rgb, l);
}
/* Keep only one band of coverage. Combining silhouettes before softening
   them keeps shadows from getting darker at joints and painted details. */
enum { SHADE_ROWS = 48, PAD = 4 };
static uint8_t coverage[SHADE_ROWS + PAD][W];
static int first[SHADE_ROWS + PAD], end[SHADE_ROWS + PAD];

static inline void put(int x, int y, uint32_t c, int a) {
    if (a <= 0) return;
    if (casting) {
        int j = y - out_y0;
        if (x < first[j]) first[j] = x;
        if (x >= end[j]) end[j] = x + 1;
        if (a > coverage[j][x]) coverage[j][x] = a;
    } else {
        uint32_t *p = OUT(x, y);
        *p = a >= 256 ? c : blend(*p, c, a);
    }
}

/* Fixed point: 1/256 px. A convex polygon (24.8 corners) in a colour (alpha 0..256), clipped to the screen. */
#define SUB 4
static void fill(const int32_t *xs, const int32_t *ys, int n, uint32_t col, int alpha) {
    if (n < 3) return;
    int32_t ymin = ys[0], ymax = ys[0];
    for (int k = 1; k < n; k++) { if (ys[k] < ymin) ymin = ys[k]; if (ys[k] > ymax) ymax = ys[k]; }
    int r0 = ymin >> 8, r1 = (ymax + 255) >> 8;
    if (r0 < out_y0) r0 = out_y0;
    if (r1 > out_y1) r1 = out_y1;
    int32_t slope[MAXV];
    for (int k = 0; k < n; k++) {
        int j = (k + 1) % n; int32_t dy = ys[j] - ys[k];
        slope[k] = dy ? (int32_t)(((int64_t)(xs[j] - xs[k]) * 65536) / dy) : 0;
    }
    Edge edges[MAXV];
    int xmin = xs[0], xmax = xs[0];
    int bevel = !casting && alpha >= 145 && ymax - ymin >= 4 * 256;
    if (bevel) {
        float cx = 0, cy = 0;
        for (int i = 0; i < n; i++) {
            cx += xs[i];
            cy += ys[i];
            if (xs[i] < xmin) xmin = xs[i];
            if (xs[i] > xmax) xmax = xs[i];
        }
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            float nx = ys[i] - ys[j], ny = xs[j] - xs[i];
            float norm = sqrtf(nx * nx + ny * ny);
            if (norm < 1) {
                bevel = 0;
                break;
            }
            if ((cx / n - xs[i]) * nx + (cy / n - ys[i]) * ny < 0) norm = -norm;
            edges[i] = (Edge){xs[i] / 256.f, ys[i] / 256.f, nx / norm, ny / norm};
        }
    }
    for (int row = r0; row < r1; row++) {
        int32_t lx[SUB], rxs[SUB]; int any = 0;
        int32_t inl = INT32_MIN, inr = INT32_MAX, outl = INT32_MAX, outr = INT32_MIN;
        for (int s = 0; s < SUB; s++) {
            int32_t y = (row << 8) + (s * 256 + 128) / SUB;
            int32_t l = INT32_MAX, r = INT32_MIN;
            for (int k = 0; k < n; k++) {
                int j = (k + 1) % n; int32_t ya = ys[k], yb = ys[j];
                if ((y >= ya && y < yb) || (y >= yb && y < ya)) {
                    int32_t x = xs[k] + (int32_t)(((int64_t)(y - ya) * slope[k]) >> 16);
                    if (x < l) l = x;
                    if (x > r) r = x;
                }
            }
            if (l < 0) l = 0;
            if (r > (W << 8)) r = W << 8;
            if (l >= r) { lx[s] = 1; rxs[s] = 0; inl = INT32_MAX; continue; }
            lx[s] = l; rxs[s] = r; any = 1;
            if (l > inl) inl = l;
            if (r < inr) inr = r;
            if (l < outl) outl = l;
            if (r > outr) outr = r;
        }
        if (!any) continue;
        int a0 = outl >> 8, a1 = (outr + 255) >> 8, b0, b1;
        if (inl == INT32_MAX || inl >= inr) { b0 = a1; b1 = a1; }
        else { b0 = (inl + 255) >> 8; b1 = inr >> 8; if (b1 < b0) b1 = b0; }
        for (int px = a0; px < a1; px++) {
            if (!bevel && px == b0 && b1 > b0) { for (; px < b1; px++) put(px, row, col, alpha); px = b1 - 1; continue; }
            int32_t p0 = px << 8, p1 = p0 + 256, c = 0;
            for (int s = 0; s < SUB; s++) {
                if (lx[s] >= rxs[s]) continue;
                int32_t a = lx[s] > p0 ? lx[s] : p0, b = rxs[s] < p1 ? rxs[s] : p1;
                if (b > a) c += b - a;
            }
            c = c / SUB * alpha >> 8;
            uint32_t face = col;
            if (bevel && xmax > xmin)
                face = enamel(col, edges, n, px + .5f, row + .5f, (float)(p0 + 128 - xmin) / (xmax - xmin),
                              (float)(row * 256 + 128 - ymin) / (ymax - ymin), reflection);
            put(px, row, face, c);
        }
    }
}

/* an ellipse, turned by ang (radians), antialiased */
static void ell(float cx, float cy, float a, float b, float ang, uint32_t c, int alpha, const int *bx) {
    if (a < 0.3f) a = 0.3f;
    if (b < 0.3f) b = 0.3f;
    float cs = cosf(ang), sn = sinf(ang), m = a < b ? a : b;
    float in = 1 - 0.5f / m, outr = 1 + 0.5f / m; in = in > 0 ? in * in : 0; outr *= outr;
    float ia = 1 / a, ib = 1 / b;
    for (int y = bx[1]; y < bx[3]; y++) {
        float dy = y + 0.5f - cy;
        for (int x = bx[0]; x < bx[2]; x++) {
            float dx = x + 0.5f - cx, u = (dx * cs + dy * sn) * ia, v = (-dx * sn + dy * cs) * ib, d2 = u * u + v * v;
            if (d2 > outr) continue;
            uint32_t face = c;
            if (!casting && m >= 2.4f && alpha >= 150) {
                face = lacquer(c, u * cs - v * sn, u * sn + v * cs, sqrtf(unit(1 - d2)), reflection);
            }
            if (!casting && alpha < 150 && m >= 6) {
                int k = (int)(alpha * sq(unit(1 - d2)));
                put(x, y, face, k);
                continue;
            }
            if (d2 < in) { put(x, y, face, alpha); continue; }
            float cv = 0.5f - (sqrtf(d2) - 1) * m;
            if (cv <= 0) continue;
            if (cv > 1) cv = 1;
            int k = (int)(cv * alpha); put(x, y, face, k);
        }
    }
}

static void line(float x0, float y0, float x1, float y1, float w, uint32_t c, int alpha, const int *bx) {
    float hw = w / 2, dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy, lim = (hw + 0.5f) * (hw + 0.5f);
    for (int y = bx[1]; y < bx[3]; y++) for (int x = bx[0]; x < bx[2]; x++) {
        float px = x + 0.5f - x0, py = y + 0.5f - y0;
        float t = l2 > 0 ? (px * dx + py * dy) / l2 : 0; if (t < 0) t = 0; if (t > 1) t = 1;
        float ex = px - t * dx, ey = py - t * dy, e2 = ex * ex + ey * ey;
        if (e2 > lim) continue;
        uint32_t face = c;
        if (!casting && w >= 2.4f && alpha > 145) {
            float f = (ex * .61f + ey * .79f) / hw;
            face = tint(c, 0x130e0e, .13f + .62f * f);
            face = tint(face, 0xfff1d0, unit(1 - fabsf(f + .47f) * 2.6f) * .52f * reflection / 256);
        }
        float cv = hw + 0.5f - sqrtf(e2);
        if (cv > 1) cv = 1;
        int k = (int)(cv * alpha); put(x, y, face, k);
    }
}

static void ring(float cx, float cy, float r, float w, uint32_t c, int alpha, const int *bx) {
    for (int y = bx[1]; y < bx[3]; y++) for (int x = bx[0]; x < bx[2]; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d = fabsf(sqrtf(dx * dx + dy * dy) - r);
        float cv = w / 2 + 0.5f - d;
        if (cv <= 0) continue;
        if (cv > 1) cv = 1;
        int k = (int)(cv * alpha); put(x, y, c, k);
    }
}

/* ------------------------------------------------------------------ sprites: pictures with alpha (Pillow's) */
typedef struct { int w, h; uint32_t *px; uint8_t *a; } Sprite;
static Sprite spr[MAXSPR];
/* Sprite id: w x h RGBA (packed). */
int kfx_sprite(int id, int w, int h, const uint8_t *rgba) {
    if (id < 0 || id >= MAXSPR) return -1;
    Sprite *s = &spr[id]; free(s->px); free(s->a);
    s->px = malloc((size_t)w * h * 4); s->a = malloc((size_t)w * h);
    if (!s->px || !s->a) return -1;
    s->w = w; s->h = h;
    for (int i = 0; i < w * h; i++) { s->px[i] = ((uint32_t)rgba[4 * i] << 16) | ((uint32_t)rgba[4 * i + 1] << 8) | rgba[4 * i + 2]; s->a[i] = rgba[4 * i + 3]; }
    return 0;
}
/* Sprite id: w x h pixels and their alpha, as they are (no copy: the sprite's now, freed with it; NULL px: none) */
int kfx_sprite_own(int id, int w, int h, uint32_t *px, uint8_t *a) {
    if (id < 0 || id >= MAXSPR) { free(px); free(a); return -1; }
    Sprite *s = &spr[id]; free(s->px); free(s->a);
    s->px = px; s->a = a; s->w = w; s->h = h;
    return px && a ? 0 : -1;
}
static void sprite(int id, int x0, int y0, int flip, int alpha, int l, const int *bx) {
    if (id < 0 || id >= MAXSPR || !spr[id].px) return;
    Sprite *s = &spr[id];
    for (int y = bx[1]; y < bx[3]; y++) {
        int sy = y - y0; if (sy < 0 || sy >= s->h) continue;
        for (int x = bx[0]; x < bx[2]; x++) {
            int sx = x - x0; if (sx < 0 || sx >= s->w) continue;
            if (flip) sx = s->w - 1 - sx;
            int a = s->a[sy * s->w + sx]; if (!a) continue;
            a = (a + (a >> 7)) * alpha >> 8;
            uint32_t c = lit(s->px[sy * s->w + sx], l);
            put(x, y, c, a);
        }
    }
}

/* ------------------------------------------------------------------ the frame's list */
enum { O_ELL, O_LINE, O_POLY, O_RING, O_SPR, O_CUSTOM };
typedef struct { int type, g, alpha, light, n, pool; float p[8]; uint32_t rgb; int box[4]; } Op;
#ifdef KFX_PORT                                    /* (on a microcontroller: from the heap, in its SDRAM: too big for its RAM) */
static Op *ops; static int nop;
static float *pool; static int npool;
static int kfx_big(void) { ops = calloc(MAXOP, sizeof *ops); pool = calloc(POOL, sizeof *pool); return ops && pool ? 0 : -1; }
#else
static Op ops[MAXOP]; static int nop;
static float pool[POOL]; static int npool;
#endif
static int gbox[MAXG][4], ng;                     /* this frame's groups' boxes */
static int last[MAXG][4], nlast;                  /* last frame's */
static int extra[64][4], nextra;                  /* background changed: to the screen with the next frame */
static int cur_alpha = 256, cur_light_k = 256;

#ifdef KFX_CUSTOM
static void kfx_custom_draw(int kind, const float *p, const int *box);   /* (the app's own file) */
#endif

void kfx_light(int l) { light = l < 0 ? 0 : l > 256 ? 256 : l; }
void kfx_night(uint32_t rgb) { night_rgb = rgb; }
/* how far the light reaches the next shapes: 256 the scene's light, less: dimmer still (far away), 512: unlit (a lamp) */
void kfx_shade(int k) { cur_light_k = k; }
void kfx_alpha(int a) { cur_alpha = a < 0 ? 0 : a > 256 ? 256 : a; }
void kfx_clear(void) { nop = 0; npool = 0; ng = 0; cur_alpha = 256; cur_light_k = 256; }
void kfx_group(void) { if (ng < MAXG) { gbox[ng][0] = W; gbox[ng][1] = H; gbox[ng][2] = 0; gbox[ng][3] = 0; ng++; } }

static Op *add(int type, uint32_t rgb, float x0, float y0, float x1, float y1) {
    if (nop >= MAXOP) return NULL;
    if (!ng) kfx_group();
    Op *o = &ops[nop++];
    o->type = type; o->g = ng - 1; o->alpha = cur_alpha; o->rgb = rgb; o->n = 0; o->pool = 0;
    o->light = cur_light_k >= 512 ? 256 : light * cur_light_k >> 8;
    int b[4] = {(int)floorf(x0) - 1, (int)floorf(y0) - 1, (int)ceilf(x1) + 1, (int)ceilf(y1) + 1};
    if (b[0] < 0) b[0] = 0;
    if (b[1] < 0) b[1] = 0;
    if (b[2] > W) b[2] = W;
    if (b[3] > H) b[3] = H;
    if (b[2] <= b[0] || b[3] <= b[1]) { nop--; return NULL; }
    /* The penumbra moves with the object and must be restored with it. */
    if (b[2]<W-6) b[2]+=6; else b[2]=W;
    if (b[3]<H-9) b[3]+=9; else b[3]=H;
    memcpy(o->box, b, sizeof b);
    int *g = gbox[o->g];
    if (b[0] < g[0]) g[0] = b[0];
    if (b[1] < g[1]) g[1] = b[1];
    if (b[2] > g[2]) g[2] = b[2];
    if (b[3] > g[3]) g[3] = b[3];
    return o;
}

void kfx_ell(float cx, float cy, float a, float b, float ang, uint32_t rgb) {
    float cs = cosf(ang), sn = sinf(ang), ex = sqrtf(a * a * cs * cs + b * b * sn * sn), ey = sqrtf(a * a * sn * sn + b * b * cs * cs);
    Op *o = add(O_ELL, rgb, cx - ex, cy - ey, cx + ex, cy + ey);
    if (o) { o->p[0] = cx; o->p[1] = cy; o->p[2] = a; o->p[3] = b; o->p[4] = ang; }
}
void kfx_line(float x0, float y0, float x1, float y1, float w, uint32_t rgb) {
    float r = w / 2 + 1;
    Op *o = add(O_LINE, rgb, fminf(x0, x1) - r, fminf(y0, y1) - r, fmaxf(x0, x1) + r, fmaxf(y0, y1) + r);
    if (o) { o->p[0] = x0; o->p[1] = y0; o->p[2] = x1; o->p[3] = y1; o->p[4] = w; }
}
void kfx_ring(float cx, float cy, float r, float w, uint32_t rgb) {
    float e = r + w / 2 + 1;
    Op *o = add(O_RING, rgb, cx - e, cy - e, cx + e, cy + e);
    if (o) { o->p[0] = cx; o->p[1] = cy; o->p[2] = r; o->p[3] = w; }
}
/* a convex polygon: n corners, xy packed */
void kfx_poly(const float *xy, int n, uint32_t rgb) {
    if (n < 3 || n > MAXV || npool + 2 * n > POOL) return;
    float x0 = xy[0], x1 = xy[0], y0 = xy[1], y1 = xy[1];
    for (int i = 1; i < n; i++) { x0 = fminf(x0, xy[2 * i]); x1 = fmaxf(x1, xy[2 * i]); y0 = fminf(y0, xy[2 * i + 1]); y1 = fmaxf(y1, xy[2 * i + 1]); }
    Op *o = add(O_POLY, rgb, x0, y0, x1, y1);
    if (!o) return;
    o->n = n; o->pool = npool; memcpy(pool + npool, xy, sizeof(float) * 2 * (size_t)n); npool += 2 * n;
}
void kfx_spr(int id, float x, float y, int flip) {
    if (id < 0 || id >= MAXSPR || !spr[id].px) return;
    int x0 = (int)lrintf(x), y0 = (int)lrintf(y);
    Op *o = add(O_SPR, 0, x0, y0, x0 + spr[id].w, y0 + spr[id].h);
    if (o) { o->n = id; o->p[0] = x0; o->p[1] = y0; o->p[2] = flip; }
}
/* the app's own shape (kfx_custom_draw), in the box given */
void kfx_custom(int kind, float x0, float y0, float x1, float y1, float a, float b, float c, float d) {
    Op *o = add(O_CUSTOM, 0, x0, y0, x1, y1);
    if (o) { o->n = kind; o->p[0] = a; o->p[1] = b; o->p[2] = c; o->p[3] = d; o->p[4] = x0; o->p[5] = y0; o->p[6] = x1; o->p[7] = y1; }
}
/* a part of the background changed: to the screen with the next frame */
void kfx_dirty(int x, int y, int w, int h) {
    if (nextra >= 64) { x = 0; y = 0; w = W; h = H; nextra = 0; }
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0) return;
    int *b = extra[nextra++]; b[0] = x; b[1] = y; b[2] = x + w; b[3] = y + h;
}
void kfx_forget(void) { nlast = 0; nextra = 0; }      /* (a new whole screen: nothing of last frame's to put back) */

static void draw(const Op *op) {
    Op clipped = *op; const Op *o = &clipped;                    /* (its box: only the rows being put together) */
    if (clipped.box[1] < out_y0) clipped.box[1] = out_y0;
    if (clipped.box[3] > out_y1) clipped.box[3] = out_y1;
    if (clipped.box[1] >= clipped.box[3]) return;
    reflection=o->light;
    int shift=0;
    if (casting) {
        if(o->alpha<150 || o->type==O_SPR || o->type==O_CUSTOM || o->type==O_RING) return;
        if ((o->type == O_LINE && o->p[4] < 2) || (o->type == O_ELL && o->p[2] < 3)) return;
        clipped.alpha = o->alpha * 114 / 256;
        clipped.p[0] += 1;
        clipped.p[1] += 4;
        shift = 1;
        if (o->type == O_LINE) {
            clipped.p[2] += 1;
            clipped.p[3] += 4;
        }
    }
    uint32_t c = casting ? 0x04080b : lit(o->rgb, o->light);
    switch (o->type) {
    case O_ELL:
        ell(o->p[0], o->p[1], o->p[2], o->p[3], o->p[4], c, o->alpha, o->box);
        break;
    case O_LINE: line(o->p[0], o->p[1], o->p[2], o->p[3], o->p[4], c, o->alpha, o->box); break;
    case O_RING: ring(o->p[0], o->p[1], o->p[2], o->p[3], c, o->alpha, o->box); break;
    case O_POLY: {
        int32_t xs[MAXV], ys[MAXV]; const float *q = pool + o->pool;
        for (int i = 0; i < o->n; i++) { xs[i] = (int32_t)lrintf((q[2 * i]+shift) * 256); ys[i] = (int32_t)lrintf((q[2 * i + 1]+4*shift) * 256); }
        fill(xs, ys, o->n, c, o->alpha); break; }
    case O_SPR: sprite(o->n, (int)o->p[0], (int)o->p[1], (int)o->p[2], o->alpha, o->light, o->box); break;
#ifdef KFX_CUSTOM
    case O_CUSTOM: kfx_custom_draw(o->n, o->p, o->box); break;
#endif
    }
}

#ifndef KFX_BAND_ROWS
static void copy_box(uint32_t *dst, int ds, const uint32_t *src, const int *b) {
    for (int y = b[1]; y < b[3]; y++) memcpy(dst + y * ds + b[0], src + y * W + b[0], (size_t)(b[2] - b[0]) * 4);
}
#endif

/* A separable five-pixel penumbra, including shadows crossing a band
   boundary. The filter itself adds two pixels to the projected offset. */
static void shadow_band(int y0, int y1) {
    int top = out_y0, bottom = out_y1;
    int base = y0 >= PAD ? y0 - PAD : 0;
    out_y0 = base;
    out_y1 = y1;
    int rows = y1 - base;
    memset(coverage, 0, (size_t)rows * W);
    for (int j = 0; j < rows; j++) {
        first[j] = W;
        end[j] = 0;
    }
    for (int i = 0; i < nop; i++)
        if (ops[i].box[1] < y1 && ops[i].box[3] > base) draw(&ops[i]);
    out_y0 = top;
    out_y1 = bottom;
    for (int j = 0; j < rows; j++) {
        if (!end[j]) continue;
        uint8_t *row = coverage[j];
        end[j] = end[j] < W - PAD ? end[j] + PAD : W;
        int sum = 0;
        for (int x = end[j] - 1; x >= first[j]; x--) {
            if (x == end[j] - 1) {
                for (int i = 0; i < PAD && x - i >= 0; i++) sum += row[x - i];
            }
            if (x >= PAD) sum += row[x - PAD];
            int v = row[x];
            row[x] = (sum + 2) / 5;
            sum -= v;
        }
    }
    for (int j = y0 - base; j < rows; j++) {
        int a = W, b = 0, start = j > PAD ? j - PAD : 0;
        for (int k = start; k <= j; k++) {
            if (first[k] < a) a = first[k];
            if (end[k] > b) b = end[k];
        }
        for (int x = a; x < b; x++) {
            int sum = 0;
            for (int k = start; k <= j; k++) sum += coverage[k][x];
            if (sum) {
                uint32_t *p = OUT(x, base + j);
                *p = blend(*p, 0x04080b, (sum + 2) / 5);
            }
        }
    }
}

static void draw_scene(void) {
    casting = 1;
    for (int y = out_y0; y < out_y1; y += SHADE_ROWS) shadow_band(y, y + SHADE_ROWS < out_y1 ? y + SHADE_ROWS : out_y1);
    casting = 0;
    for (int i = 0; i < nop; i++)
        if (ops[i].box[1] < out_y1 && ops[i].box[3] > out_y0) draw(&ops[i]);
}

void kfx_frame(void) {
    static int u[2 * MAXG + 64][4]; int nu = 0;
    for (int i = 0; i < ng || i < nlast; i++) {
        int have = i < ng && gbox[i][2] > gbox[i][0], had = i < nlast && last[i][2] > last[i][0];
        if (have && had) {
            int *b = u[nu++], *n = gbox[i], *l = last[i];
            b[0] = n[0] < l[0] ? n[0] : l[0]; b[1] = n[1] < l[1] ? n[1] : l[1];
            b[2] = n[2] > l[2] ? n[2] : l[2]; b[3] = n[3] > l[3] ? n[3] : l[3];
            if ((b[2] - b[0]) * (b[3] - b[1]) > (n[2] - n[0]) * (n[3] - n[1]) + (l[2] - l[0]) * (l[3] - l[1])) {
                memcpy(b, n, sizeof gbox[0]); memcpy(u[nu++], l, sizeof gbox[0]);
            }
        } else if (have) memcpy(u[nu++], gbox[i], sizeof gbox[0]);
        else if (had) memcpy(u[nu++], last[i], sizeof gbox[0]);
    }
    for (int i = 0; i < nextra; i++) memcpy(u[nu++], extra[i], sizeof extra[0]);
#ifdef KFX_BAND_ROWS
    for (int y0 = 0; y0 < H; y0 += KFX_BAND_ROWS) {                /* (a band at a time: all of it doesn't fit) */
        out_y0 = y0; out_y1 = y0 + KFX_BAND_ROWS < H ? y0 + KFX_BAND_ROWS : H;
        int any = 0;
        for (int k = 0; k < nu; k++) {
            int a = u[k][1] > out_y0 ? u[k][1] : out_y0, b = u[k][3] < out_y1 ? u[k][3] : out_y1;
            for (int y = a; y < b; y++) { memcpy(OUT(u[k][0], y), bg + y * W + u[k][0], (size_t)(u[k][2] - u[k][0]) * 4); any = 1; }
        }
        if (!any) continue;
        draw_scene();
        for (int k = 0; k < nu; k++) {
            int a = u[k][1] > out_y0 ? u[k][1] : out_y0, b = u[k][3] < out_y1 ? u[k][3] : out_y1;
            for (int y = a; y < b; y++) fb_row(y, u[k][0], OUT(u[k][0], y), u[k][2] - u[k][0]);
        }
    }
    out_y0 = 0; out_y1 = H;
#else
    for (int k = 0; k < nu; k++) copy_box(out, W, bg, u[k]);
    draw_scene();
    for (int k = 0; k < nu; k++) for (int y = u[k][1]; y < u[k][3]; y++) fb_row(y, u[k][0], OUT(u[k][0], y), u[k][2] - u[k][0]);
#endif
    memcpy(last, gbox, sizeof(int) * 4 * (size_t)ng); nlast = ng; nextra = 0;
}

#include "models.c"
