/*
 * antfx: Ant farm's drawing, in C (loaded by antfarm.py with ctypes).
 *
 * The background is the farm without its ants: the sand (with every tunnel dug so far), the sky and
 * the mound above it, the frame. antfarm.py draws it with Pillow and changes it with afx_blit; a
 * tunnel being dug is carved into it here (afx_carve), a little at a time. The ants are drawn over it
 * every frame: each ant's box from the last frame is put back from the background, then every ant is
 * drawn where it is now (body, legs stepping, antennae, what it carries), then those boxes go to the
 * screen. Nothing else of the screen is touched in a frame.
 *
 * The screen: XRGB8888, 800x480 (the Linux framebuffer; on a desktop a plain file). Built with AFX_PORT (the
 * C app on a microcontroller: apps/antfarm/c/), there's no screen here: what changes goes to kp_row (kit/kit_port.h), the
 * platform's, row by row. AFX_OV_ROWS: the words drawn over the ants only ever in the top this many rows (the
 * sky): their buffers that tall, not the screen's (memory, on a microcontroller).
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef AFX_PORT
#include <fcntl.h>
#ifdef __linux__
#include <linux/fb.h>
#endif
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

#define W 800
#define H 480
#define MAXA 640
#ifndef AFX_OV_ROWS
#define AFX_OV_ROWS H
#endif

static uint32_t *fb, *bg, *out, *ov; static uint8_t *ova;    /* ov, ova: what's drawn over the ants (words), and how much */
static int ov_y0 = H, ov_y1 = 0;
static int limit = H;                                            /* nothing's drawn from this row down (the app's bar) */                                 /* (the rows it's in) */ static size_t fb_len; static int fb_stride = W;
/* the screen upside down (the device's ROTATE, device.conf: Device settings > Display > Rotate screen): what's
   drawn goes out turned round, so the app draws as always. afx_rotate(1) before drawing anything. */
static int rot;
#ifdef AFX_PORT
void kp_row(int y, int x, const uint32_t *s, int n);              /* the platform's (kit/kit_port.h): n pixels of row y from x */
static void fb_row(int y, int x, const uint32_t *s, int n) { if (n > 0) kp_row(y, x, s, n); }
#define FB_PUT(x, y, p) do { uint32_t p_ = (p); kp_row((y), (x), &p_, 1); } while (0)
void afx_rotate(int on) { rot = !!on; }                           /* (the platform turns the screen round, if it does) */

int afx_open(const char *fbdev) {
    (void)fbdev; (void)fb; (void)fb_len; (void)fb_stride; (void)rot;
    bg = calloc(W * H, 4); out = calloc(W * H, 4); ov = calloc(W * AFX_OV_ROWS, 4); ova = calloc(W * AFX_OV_ROWS, 1);
    return bg && out && ov && ova ? 0 : -1;
}
#else
static inline uint32_t *fbp(int x, int y) { return rot ? fb + (H - 1 - y) * fb_stride + (W - 1 - x) : fb + y * fb_stride + x; }
static void fb_row(int y, int x, const uint32_t *s, int n) {      /* n pixels of row y from x, to the screen */
    if (n <= 0) return;
    if (!rot) { memcpy(fb + y * fb_stride + x, s, (size_t)n * 4); return; }
    uint32_t *d = fbp(x, y); for (int i = 0; i < n; i++) *d-- = s[i];
}
#define FB_PUT(x, y, p) (*fbp((x), (y)) = (p))
void afx_rotate(int on) { rot = !!on; }

int afx_open(const char *fbdev) {
    int fd = open(fbdev, O_RDWR | O_CREAT, 0644);
    if (fd < 0) { perror(fbdev); return -1; }
#ifdef __linux__
    struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0) {
        if (ioctl(fd, FBIOGET_FSCREENINFO, &f)) { perror("fb ioctl"); return -1; }
        if (v.xres != W || v.yres != H || v.bits_per_pixel != 32) { fprintf(stderr, "antfx: need %dx%d at 32 bpp\n", W, H); return -1; }
        fb_stride = (int)(f.line_length / 4); fb_len = f.line_length * H;
    } else
#endif
    { fb_len = W * H * 4; if (ftruncate(fd, (off_t)fb_len)) { perror("ftruncate"); return -1; } }
    fb = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { perror("mmap"); return -1; }
    bg = calloc(W * H, 4); out = calloc(W * H, 4); ov = calloc(W * AFX_OV_ROWS, 4); ova = calloc(W * AFX_OV_ROWS, 1);
    return bg && out && ov && ova ? 0 : -1;
}
#endif

/* The background itself (W x H, 0xRRGGBB), for a C app to draw into (what afx_blit does, without a copy). */
uint32_t *afx_background(void) { return bg; }

/* A picture (RGB, packed) into the background at x, y; and onto the screen too if to_screen. */
void afx_blit(int x, int y, int w, int h, const uint8_t *rgb, int to_screen) {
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

/* The background (RGB, packed) of a box, for Python: what the farm looks like there now (a tunnel
   carved here changes it). */
void afx_read(int x, int y, int w, int h, uint8_t *rgb) {
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        uint32_t p = bg[(y + j) * W + x + i];
        *rgb++ = (p >> 16) & 255; *rgb++ = (p >> 8) & 255; *rgb++ = p & 255;
    }
}

void afx_show(int x, int y, int w, int h) {
    if (w <= 0) { x = 0; y = 0; w = W; h = H; }
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    for (int j = y; j < y + h && j < H; j++) if (w > 0) fb_row(j, x, bg + j * W + x, w);
}

static inline uint32_t mix(uint32_t d, uint32_t s, int a) {      /* a 0..256 */
    int r = (d >> 16) & 255, g = (d >> 8) & 255, b = d & 255;
    r += (((int)(s >> 16) & 255) - r) * a >> 8; g += (((int)(s >> 8) & 255) - g) * a >> 8; b += ((int)(s & 255) - b) * a >> 8;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/* ------------------------------------------------------------------ tunnels */
static uint32_t tunnel = 0x3a2616, rim = 0x7a5634;
static int sx0 = 0, sy0 = 0, sx1 = W, sy1 = H;              /* the sand: carving stays inside it */
void afx_sand(int x0, int y0, int x1, int y1, uint32_t tunnel_rgb, uint32_t rim_rgb) {
    sx0 = x0; sy0 = y0; sx1 = x1; sy1 = y1; tunnel = tunnel_rgb; rim = rim_rgb;
}

/* A round hole r px across dug at (x, y): the tunnel's dark inside, shaded darker towards its
   middle, with a slightly darker rim of packed sand round it; into the background (and the screen,
   if to_screen). Carving where it's already dug changes nothing (it only ever darkens). */
void afx_carve(float x, float y, float r, int to_screen) {
    int x0 = (int)floorf(x - r - 3), x1 = (int)ceilf(x + r + 3), y0 = (int)floorf(y - r - 3), y1 = (int)ceilf(y + r + 3);
    if (x0 < sx0) x0 = sx0;
    if (y0 < sy0) y0 = sy0;
    if (x1 > sx1) x1 = sx1;
    if (y1 > sy1) y1 = sy1;
    for (int yy = y0; yy < y1; yy++) for (int xx = x0; xx < x1; xx++) {
        float dx = xx + 0.5f - x, dy = yy + 0.5f - y, d = sqrtf(dx * dx + dy * dy);
        uint32_t *p = &bg[yy * W + xx], o = *p;
        if (d < r + 2.5f && d > r - 0.5f) {                     /* the rim: packed sand, a shade darker */
            uint32_t c = mix(o, rim, 70);
            int lum = (int)((o >> 16) & 255) + (int)((o >> 8) & 255), lc = (int)((c >> 16) & 255) + (int)((c >> 8) & 255);
            if (lc < lum) *p = c;
        }
        float cov = r + 0.5f - d;
        if (cov > 0) {
            if (cov > 1) cov = 1;
            float depth = d / r; if (depth > 1) depth = 1;
            float height = dy / r;
            uint32_t inside = height < 0
                ? mix(tunnel, 0x21180f, (int)(-height * 100))
                : mix(tunnel, rim, (int)(height * 180));
            inside = mix(inside, 0x000000, (int)((1 - depth) * 32));
            uint32_t c = mix(*p, inside, (int)(cov * 256));
            int lum = (int)((*p >> 16) & 255) + (int)((*p >> 8) & 255), lc = (int)((c >> 16) & 255) + (int)((c >> 8) & 255);
            if (lc < lum) *p = c;
        }
        if (to_screen) FB_PUT(xx, yy, *p);
    }
}

/* ------------------------------------------------------------------ the ants */
/* Everything drawn over the background each frame, ants or not (kind says which: see afx_ant). */
typedef struct { float x, y, ang, phase, size; int carry; uint32_t carry_rgb; int kind; uint32_t tint; float pale; int top; } Ant;
static Ant ants[MAXA]; static int na;
static int box[MAXA][4], nbox;                              /* last frame's boxes */
static int alpha = 256;                                     /* how much of what's drawn shows (0..256): faint things */

/* A filled ellipse (centre, half-axes a along angle, b across), antialiased, into out within clip. */
static void ellipse(float cx, float cy, float a, float b, float ang, uint32_t rgb, const int *clip) {
    float c = cosf(ang), s = sinf(ang), R = (a > b ? a : b) + 1;
    int x0 = (int)floorf(cx - R), x1 = (int)ceilf(cx + R), y0 = (int)floorf(cy - R), y1 = (int)ceilf(cy + R);
    if (x0 < clip[0]) x0 = clip[0];
    if (y0 < clip[1]) y0 = clip[1];
    if (x1 > clip[2]) x1 = clip[2];
    if (y1 > clip[3]) y1 = clip[3];
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        float u = (dx * c + dy * s) / a, v = (-dx * s + dy * c) / b;
        float d = sqrtf(u * u + v * v);                          /* 1 on the edge */
        float px = (d - 1) * (a < b ? a : b);                    /* about how many px outside */
        float cov = 0.5f - px;
        if (cov <= 0) continue;
        if (cov > 1) cov = 1;
        out[y * W + x] = mix(out[y * W + x], rgb, (int)(cov * alpha));
    }
}

static void line(float x0, float y0, float x1, float y1, float w, uint32_t rgb, const int *clip) {
    float hw = w / 2, dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    int bx0 = (int)floorf(fminf(x0, x1) - hw - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + hw + 1);
    int by0 = (int)floorf(fminf(y0, y1) - hw - 1), by1 = (int)ceilf(fmaxf(y0, y1) + hw + 1);
    if (bx0 < clip[0]) bx0 = clip[0];
    if (by0 < clip[1]) by0 = clip[1];
    if (bx1 > clip[2]) bx1 = clip[2];
    if (by1 > clip[3]) by1 = clip[3];
    for (int y = by0; y < by1; y++) for (int x = bx0; x < bx1; x++) {
        float px = x + 0.5f - x0, py = y + 0.5f - y0;
        float t = l2 > 0 ? (px * dx + py * dy) / l2 : 0; if (t < 0) t = 0; if (t > 1) t = 1;
        float ex = px - t * dx, ey = py - t * dy, cov = hw + 0.5f - sqrtf(ex * ex + ey * ey);
        if (cov <= 0) continue;
        if (cov > 1) cov = 1;
        out[y * W + x] = mix(out[y * W + x], rgb, (int)(cov * alpha * 220 / 256));
    }
}

static void ring(float cx, float cy, float r, float w, uint32_t rgb, const int *clip) {
    for (int i = 0; i < 28; i++) {
        float a0 = i * 6.28318f / 28, a1 = (i + 1) * 6.28318f / 28;
        line(cx + r * cosf(a0), cy + r * sinf(a0), cx + r * cosf(a1), cy + r * sinf(a1), w, rgb, clip);
    }
}

void afx_ants_clear(void) { na = 0; }

/* A thing drawn this frame: where (its middle), heading (radians, 0 = right, y down), phase, size, what
   it carries and that's colour, and kind:
     -1 the guard (a broad head), 0 a worker, 1 the queen (bigger, a long body, a crown): phase is the
        legs' (a step each 2 pi), size 1 is 12 px long; carry 0 nothing, 1 a load of sand, 2 food,
        3 an egg (in carry_rgb's colour)
     2 an egg, 3 a larva, 4 a pupa, 5 a bit of food (carry_rgb), 6 freshly dug grains (phase: seconds old)
     7 two glints (antennae touching; phase 1..0)
     8 a ring round a chosen ant (size: its radius; phase: seconds, for the pulse; carry_rgb its colour)
     9 a dot of scent trail (phase: how strong, 0..1)
     10 a sparkle (a new ant; phase 0..1 through it, size how big)
     11 a raindrop
     12 a beetle (like an ant: ang, phase for its legs, size)
     13 a heap of fallen sand in a tunnel (size: how much is left, 0..1)
   afx_style() then gives the ant just added a colour and paleness. */
void afx_ant(float x, float y, float ang, float phase, float size, int carry, uint32_t carry_rgb, int kind) {
    if (na >= MAXA) return;
    Ant *a = &ants[na++];
    a->x = x; a->y = y; a->ang = ang; a->phase = phase; a->size = size; a->carry = carry; a->carry_rgb = carry_rgb; a->kind = kind;
    a->tint = 0; a->pale = 0; a->top = 0;
}

/* The last thing added: its job's colour on its body (tint; 0: a plain ant's dark brown), how pale it is
   (0..1: a new ant is pale, and darkens over its first hours), and top: drawn over the words in the sky
   (afx_overlay), not behind them (the ant that's ringed, and its ring). */
void afx_style(uint32_t tint, float pale, int top) {
    if (!na) return;
    ants[na - 1].tint = tint; ants[na - 1].pale = pale < 0 ? 0 : pale > 1 ? 1 : pale; ants[na - 1].top = !!top;
}

/* At night, pick out the upper body and antennae in warm reflected light. */
static int night;
void afx_night(int on) { night = !!on; }

/* Food colours are also kept in older farm saves. */
static void draw_food(float x, float y, float k, float angle, uint32_t color, const int *clip) {
    if (color == 0xfafaf4) {  /* sugar, with a bright crystal face */
        line(x - k, y + k, x + k, y - k, 3 * k, 0xc8d7dc, clip);
        line(x - k, y, x + k, y - 2*k, k, color, clip);
    } else if (color == 0xdc463c) {  /* apple flesh and peel */
        ellipse(x, y, 3*k, 2*k, angle, color, clip);
        ellipse(x, y - k, 2.6f*k, 1.3f*k, angle, 0xffdeb1, clip);
    } else if (color == 0xc4a05c) {
        ellipse(x, y, 3.4f*k, 1.8f*k, angle, color, clip);
        float dx = cosf(angle)*2*k, dy = sinf(angle)*2*k;
        line(x-dx, y-dy, x+dx, y+dy, k, 0x86613a, clip);
    } else if (color == 0xe6283c) {  /* strawberry, with its seeds */
        ellipse(x, y, 2.8f*k, 2.3f*k, angle, color, clip);
        ellipse(x - 0.8f*k, y - 0.6f*k, 0.4f*k, 0.3f*k, 0, 0xffe68c, clip);
        ellipse(x + 0.9f*k, y + 0.4f*k, 0.4f*k, 0.3f*k, 0, 0xffe68c, clip);
    } else {
        ellipse(x, y, 2.6f*k, 1.9f*k, angle, color, clip);
        ellipse(x+k, y-k, 1.2f*k, k, angle, 0xeccc91, clip);
    }
}

static void draw_thing(const Ant *a, const int *clip) {      /* not an ant: kind 2 and up */
    float k = a->size;
    switch (a->kind) {
    case 2: ellipse(a->x, a->y, 2.4f * k, 1.6f * k, a->ang, 0xf4f0e2, clip); ellipse(a->x - 0.6f, a->y - 0.5f, 0.9f * k, 0.5f * k, a->ang, 0xffffff, clip); break;
    case 3: {
        float c = cosf(a->ang), s = sinf(a->ang);
        for (int i = 0; i < 4; i++) { float f = (i - 1.5f) * 1.5f * k, l = (i == 0 || i == 3 ? 0.8f : 0) * k;
            ellipse(a->x + c * f - s * l, a->y + s * f + c * l, 1.9f * k, 1.9f * k, a->ang, i == 3 ? 0xe8d8b8 : 0xf2ead6, clip); }
        break; }
    case 4: ellipse(a->x, a->y, 4.2f * k, 2.2f * k, a->ang, 0xc8a878, clip); ellipse(a->x - 0.8f, a->y - 0.6f, 2.4f * k, 1.0f * k, a->ang, 0xdcc49a, clip); break;
    case 5: draw_food(a->x, a->y, k, a->ang, a->carry_rgb, clip); break;
    case 7: {
        float pulse = sinf(a->phase * 3.14159f);
        if (pulse > 0.15f) {
            uint32_t glint = night ? 0xffe4a1 : 0xffedbd;
            for (int side = -1; side <= 1; side += 2) {
                float x = a->x + side * 2;
                line(x, a->y, x + side * pulse * 2, a->y - pulse * 3, pulse * 1.3f, glint, clip);
            }
        }
        break; }
    case 8: {                                                /* gold, round a dark line so it shows on sand and sky */
        float r = k * (1 + 0.08f * sinf(a->phase * 5));
        ring(a->x, a->y, r, 3.6f, 0x2a1a08, clip);
        ring(a->x, a->y, r, 2.0f, a->carry_rgb ? a->carry_rgb : 0xffc850, clip);
        break; }
    case 9:
        alpha = (int)(200 * a->phase);
        ellipse(a->x, a->y, 1.6f, 1.6f, 0, night ? 0xbfe8ff : 0xfff2a0, clip);
        alpha = 256;
        break;
    case 10: {                                               /* rays that grow, then fade */
        float t = a->phase, r = k * (4 + 10 * t);
        alpha = (int)(256 * (1 - t));
        for (int i = 0; i < 8; i++) {
            float ang = i * 0.785398f + t * 1.2f, l = i % 2 ? 0.55f : 1;
            line(a->x + cosf(ang) * r * 0.35f, a->y + sinf(ang) * r * 0.35f, a->x + cosf(ang) * r * l, a->y + sinf(ang) * r * l, 1.8f, i % 2 ? 0xffffff : 0xffd24a, clip);
        }
        ellipse(a->x, a->y, 2.2f, 2.2f, 0, 0xfffbe6, clip);
        alpha = 256;
        break; }
    case 11: line(a->x, a->y, a->x - 1.5f, a->y + 7, 1.3f, 0xd2e6fa, clip); break;
    case 12: {                                               /* a beetle: round and shiny, six legs */
        float c = cosf(a->ang), s = sinf(a->ang);
        for (int side = -1; side <= 1; side += 2) for (int i = 0; i < 3; i++) {
            float sw = sinf(a->phase + (i % 2 ? 3.14159f : 0) + (side > 0 ? 3.14159f : 0)) * 1.4f;
            float bx = (1.5f - i * 1.5f) * k, fx = ((1.5f - i * 1.5f) * 1.6f + sw) * k, fy = side * 7.5f * k;
            line(a->x + c * bx, a->y + s * bx, a->x + c * fx - s * fy, a->y + s * fx + c * fy, 1.1f * k, 0x101418, clip);
        }
        ellipse(a->x - c * k, a->y - s * k, 6.2f * k, 4.8f * k, a->ang, 0x1b3d4f, clip);
        line(a->x - c * 6.5f * k, a->y - s * 6.5f * k, a->x + c * 3.8f * k, a->y + s * 3.8f * k, 0.8f * k, 0x0c1a22, clip);
        ellipse(a->x - c * 2 * k + s * 2 * k, a->y - s * 2 * k - c * 2 * k, 2.4f * k, 1.0f * k, a->ang, 0x5f9fb4, clip);
        ellipse(a->x + c * 5.6f * k, a->y + s * 5.6f * k, 2.2f * k, 2.6f * k, a->ang, 0x10232c, clip);
        for (int side = -1; side <= 1; side += 2)
            line(a->x + c * 7 * k, a->y + s * 7 * k, a->x + c * 9.5f * k - s * side * 2.5f * k, a->y + s * 9.5f * k + c * side * 2.5f * k, 0.8f * k, 0x101418, clip);
        break; }
    case 13: {                                               /* fallen sand: a heap on the tunnel's floor */
        float m = 0.5f + 0.9f * k;
        ellipse(a->x, a->y - 3 * m, 10 * m + 1.2f, 5 * m + 1.2f, 0, 0x5a3c20, clip);
        ellipse(a->x, a->y - 3 * m, 10 * m, 5 * m, 0, 0xb08a5c, clip);
        ellipse(a->x - 1, a->y - 4 * m, 8 * m, 3.6f * m, 0, 0xcaa474, clip);
        for (int i = 0; i < 6; i++) ellipse(a->x + (i - 2.5f) * 2.6f * m, a->y - 3 * m - (i % 3) * 1.4f * m, 1.1f, 0.9f, 0, i % 2 ? 0xe2c08e : 0x9a7650, clip);
        break; }
    default: {  /* 6: freshly exposed grains settle, then fade back into the floor */
        for (int i = 0; i < 3; i++) {
            float x = a->x + (i - 1) * 1.8f;
            float y = a->y + i % 2 - fmaxf(0, 1 - a->phase * (1.4f + i)) * (3 + i);
            int px = (int)x, py = (int)y;
            if (px < sx0 || px >= sx1 || py < sy0 || py >= sy1) continue;
            uint32_t base = bg[py * W + px];
            uint32_t color = mix(base, night ? 0xac967e : 0xf1d2a0, (int)(225 * (1 - a->phase/60)));
            ellipse(x, y, 1.2f, 0.9f, 0, color, clip);
        }
        break; }
    }
}

/* An ant's shapes, in its colours, or (outline) every shape a little bigger in one pale colour: drawn
   first, that's a light rim round the whole ant, so it shows against dark tunnels. */
static void draw_ant_shapes(const Ant *a, const int *clip, int outline) {
    float c = cosf(a->ang), s = sinf(a->ang), k = a->size;
    float o = outline ? 1.1f : 0, ow = outline ? 2.2f : 0;  /* (half-axes and widths grow by this) */
    uint32_t rimc = night ? 0xcdbb98 : 0xfff3d6;
    uint32_t body = a->kind == 1 ? 0x5a2412 : 0x2a140c, shine = a->kind == 1 ? 0x8a4a2e : 0x5a3424, leg = 0x1e0e08;
    uint32_t abdomen = body, ashine = shine, front = body;
    if (a->tint) {                                           /* its job's colour: bright behind, darker in front */
        abdomen = a->tint; ashine = mix(a->tint, 0xffffff, 110); front = mix(a->tint, body, 150);
    }
    if (a->pale > 0) {                                       /* a new ant: pale all over */
        int p = (int)(a->pale * 200);
        abdomen = mix(abdomen, 0xe6cfa6, p); front = mix(front, 0xe6cfa6, p); ashine = mix(ashine, 0xfff0d8, p);
        leg = mix(leg, 0xb89870, p); shine = mix(shine, 0xfff0d8, p);
    }
    if (night && !outline) leg = mix(leg, 0xa78569, 160);
    if (outline) abdomen = ashine = front = shine = leg = rimc;
    /* legs: three a side, from the thorax, swinging in two sets of three (a tripod gait) */
    for (int side = -1; side <= 1; side += 2) for (int i = 0; i < 3; i++) {
        float sw = sinf(a->phase + (i % 2 ? 3.14159f : 0) + (side > 0 ? 3.14159f : 0)) * 1.6f;
        float bx = (1.0f - i * 1.0f), fx = (1 - i) * 3.1f + sw * 0.55f, fy = side * (4.0f + (i == 1 ? 0.8f : 0));
        float kx = bx + (i - 1) * 0.6f + sw * 0.5f, ky = side * 3.2f;
        float hx = a->x + c * bx * k, hy = a->y + s * bx * k;
        float mx = a->x + c * kx * k - s * ky * k, my = a->y + s * kx * k + c * ky * k;
        float ex = a->x + c * fx * k - s * fy * k, ey = a->y + s * fx * k + c * fy * k;
        line(hx, hy, mx, my, 0.78f * k + ow, leg, clip); line(mx, my, ex, ey, 0.65f * k + ow, leg, clip);
    }
    float gl = a->kind == 1 ? 1.85f : 1.0f;                       /* (the queen's long abdomen) */
    float ax_ = a->x - c * 4.2f * gl * k, ay_ = a->y - s * 4.2f * gl * k;
    float tx = a->x + c * 0.6f * k, ty = a->y + s * 0.6f * k;
    float hx = a->x + c * 4.2f * k, hy = a->y + s * 4.2f * k;
    ellipse(ax_, ay_, 3.2f * k * gl + o, 2.5f * k * (a->kind == 1 ? 1.15f : 1) + o, a->ang, abdomen, clip);
    if (!outline) {
        if (night && !a->tint) ellipse(ax_, ay_ - 1.4f*k, 2.5f*k*gl, 0.85f*k, a->ang, 0xc89b79, clip);
        ellipse(ax_ + c * 0.8f * k + s * 0.8f * k, ay_ + s * 0.8f * k - c * 0.8f * k, 1.1f * k * gl, 0.7f * k, a->ang, ashine, clip);
    }
    ellipse(tx, ty, 1.9f * k + o, 1.2f * k + o, a->ang, front, clip);
    float head_width = a->kind == -1 ? 3.0f : 1.7f, head_length = a->kind == -1 ? 2.5f : 1.8f;
    uint32_t head = outline ? rimc : a->kind == -1 && !a->tint ? 0x793c24 : front;
    ellipse(hx, hy, head_length * k + o, head_width * k + o, a->ang, head, clip);
    if (!outline)
        ellipse(hx - 0.3f*k, hy - 0.7f*k, head_length*k*0.63f, 0.55f*k, a->ang, night ? 0xd9aa81 : shine, clip);
    /* antennae: elbowed, waving a little */
    for (int side = -1; side <= 1; side += 2) {
        float w = sinf(a->phase * 0.7f + side) * 0.5f;
        float x1 = a->x + c * 5.6f * k - s * side * 1.2f * k, y1 = a->y + s * 5.6f * k + c * side * 1.2f * k;
        float x2 = a->x + c * (7.2f + w) * k - s * side * (2.6f + w) * k, y2 = a->y + s * (7.2f + w) * k + c * side * (2.6f + w) * k;
        line(hx, hy, x1, y1, 0.7f * k + ow, leg, clip); line(x1, y1, x2, y2, 0.6f * k + ow, leg, clip);
    }
    if (a->carry) {                                              /* held in its jaws: big enough to see */
        float px = a->x + c * 7.4f * k, py = a->y + s * 7.4f * k;
        if (outline) ellipse(px, py, 2.6f * k + o, 2.2f * k + o, a->ang, rimc, clip);
        else if (a->carry == 3) ellipse(px, py, 2.4f * k, 1.6f * k, a->ang, a->carry_rgb, clip);
        else if (a->carry == 2) draw_food(px, py, k, a->ang, a->carry_rgb, clip);
        else {                                                   /* a load of sand: a clump of grains */
            uint32_t dark = mix(a->carry_rgb, 0x5a3c20, 90);
            ellipse(px, py, 2.4f * k, 2.0f * k, a->ang, dark, clip);
            ellipse(px - 0.6f * k, py - 0.6f * k, 1.4f * k, 1.1f * k, 0, a->carry_rgb, clip);
            ellipse(px + 0.9f * k, py + 0.2f * k, 1.0f * k, 0.9f * k, 0, mix(a->carry_rgb, 0xffffff, 60), clip);
        }
    }
    if (a->kind == 1) {                                          /* the queen's crown, upright above her head */
        float cx = hx, cy = hy - 3.6f * k, cw = 2.6f * k, ch = 2.4f * k;
        uint32_t gold = outline ? rimc : 0xffc83c; float ww = outline ? 2.4f : 0;
        line(cx - cw, cy, cx + cw, cy, 1.4f * k + ww, gold, clip);
        for (int i = -1; i <= 1; i++) {
            line(cx + i * cw * 0.9f, cy, cx + i * cw * 1.0f, cy - ch, 0.9f * k + ww, gold, clip);
            line(cx + i * cw * 1.0f, cy - ch, cx + i * cw * 0.5f - (i == 0 ? 0.7f*k : 0), cy - 0.6f * ch, 0.7f * k + ww, gold, clip);
        }
        if (!outline) ellipse(cx, cy - 0.4f * k, 0.6f * k, 0.6f * k, 0, 0xe0303c, clip);
    }
}

static void draw_ant(const Ant *a, const int *clip) {
    if (a->kind >= 2) { draw_thing(a, clip); return; }
    draw_ant_shapes(a, clip, 1);
    draw_ant_shapes(a, clip, 0);
}

static float reach(const Ant *a) {                            /* how far from its middle a thing can be drawn */
    float k = a->size;
    switch (a->kind) {
    case -1: case 0: return 10.6f * k + 2;                   /* (antennae, or what it carries, in front; legs at the sides) */
    case 1: return 15 * k + 3;                               /* (the long abdomen behind, the crown above) */
    case 8: return k + 4;
    case 9: return 4;
    case 10: return 15 * k + 3;
    case 11: return 9;
    case 12: return 12 * k + 3;
    case 13: return 18;
    default: return 7 * k + 2;
    }
}

void afx_limit(int y) { limit = y < 0 ? 0 : y > H ? H : y; }

/* Words over the ants (RGBA, packed: the sky's words and panel, already in the background too), in place of
   any there were: an ant walking behind them doesn't hide them. w 0: none. */
void afx_overlay(int x, int y, int w, int h, const uint8_t *rgba) {
    for (int j = ov_y0; j < ov_y1; j++) memset(ova + j * W, 0, W);
    ov_y0 = H; ov_y1 = 0;
    for (int j = 0; j < h; j++) {
        int yy = y + j; if (yy < 0 || yy >= H) continue;
        const uint8_t *s = rgba + (size_t)j * w * 4;
        for (int i = 0; i < w; i++, s += 4) {
            int xx = x + i; if (xx < 0 || xx >= W || yy >= AFX_OV_ROWS || !s[3]) continue;
            ov[yy * W + xx] = ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2]; ova[yy * W + xx] = s[3];
            if (yy < ov_y0) ov_y0 = yy;
            if (yy >= ov_y1) ov_y1 = yy + 1;
        }
    }
}

/* The frame: last frame's ants off (the background back), this frame's on, to the screen. */
void afx_frame(void) {
    int nb[MAXA][4];
    for (int i = 0; i < na; i++) {
        float R = reach(&ants[i]);
        nb[i][0] = (int)floorf(ants[i].x - R); nb[i][1] = (int)floorf(ants[i].y - R);
        nb[i][2] = (int)ceilf(ants[i].x + R); nb[i][3] = (int)ceilf(ants[i].y + R);
        if (nb[i][0] < 0) nb[i][0] = 0;
        if (nb[i][1] < 0) nb[i][1] = 0;
        if (nb[i][2] > W) nb[i][2] = W;
        if (nb[i][3] > limit) nb[i][3] = limit;
        if (nb[i][2] < nb[i][0]) nb[i][2] = nb[i][0];
        if (nb[i][3] < nb[i][1]) nb[i][3] = nb[i][1];
    }
    /* the work area: this frame's boxes and last frame's, from the background */
    for (int i = 0; i < na; i++) for (int y = nb[i][1]; y < nb[i][3]; y++)
        memcpy(out + y * W + nb[i][0], bg + y * W + nb[i][0], (size_t)(nb[i][2] - nb[i][0]) * 4);
    for (int i = 0; i < nbox; i++) for (int y = box[i][1]; y < box[i][3]; y++)
        memcpy(out + y * W + box[i][0], bg + y * W + box[i][0], (size_t)(box[i][2] - box[i][0]) * 4);
    int clip[4] = {0, 0, W, limit};
    for (int i = 0; i < na; i++)                            /* (an ant is drawn into every box it overlaps: neighbours' boxes are drawn whole) */
        if (!ants[i].top) draw_ant(&ants[i], clip);
    for (int i = 0; i < na; i++) {                          /* the words back over them */
        int y0 = nb[i][1] > ov_y0 ? nb[i][1] : ov_y0, y1 = nb[i][3] < ov_y1 ? nb[i][3] : ov_y1;
        for (int y = y0; y < y1; y++) for (int x = nb[i][0]; x < nb[i][2]; x++) {
            int p = y * W + x;
            if (ova[p]) out[p] = mix(out[p], ov[p], ova[p] + (ova[p] >> 7));
        }
    }
    for (int i = 0; i < na; i++) if (ants[i].top) draw_ant(&ants[i], clip);
    for (int i = 0; i < nbox; i++) for (int y = box[i][1]; y < box[i][3]; y++)
        fb_row(y, box[i][0], out + y * W + box[i][0], (box[i][2] - box[i][0]));
    for (int i = 0; i < na; i++) for (int y = nb[i][1]; y < nb[i][3]; y++)
        fb_row(y, nb[i][0], out + y * W + nb[i][0], (nb[i][2] - nb[i][0]));
    memcpy(box, nb, sizeof(int) * 4 * (size_t)na); nbox = na;
}

/* Forget last frame's boxes (after the whole screen was drawn again). */
void afx_forget(void) { nbox = 0; }
