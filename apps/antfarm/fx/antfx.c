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
 * The screen: XRGB8888, 800x480 (the Linux framebuffer; on a desktop a plain file).
 */
#include <fcntl.h>
#ifdef __linux__
#include <linux/fb.h>
#endif
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define W 800
#define H 480
#define MAXA 192

static uint32_t *fb, *bg, *out; static size_t fb_len; static int fb_stride = W;
/* the screen upside down (the device's ROTATE, device.conf: Device settings > Display > Rotate screen): what's
   drawn goes out turned round, so the app draws as always. afx_rotate(1) before drawing anything. */
static int rot;
static inline uint32_t *fbp(int x, int y) { return rot ? fb + (H - 1 - y) * fb_stride + (W - 1 - x) : fb + y * fb_stride + x; }
static void fb_row(int y, int x, const uint32_t *s, int n) {      /* n pixels of row y from x, to the screen */
    if (n <= 0) return;
    if (!rot) { memcpy(fb + y * fb_stride + x, s, (size_t)n * 4); return; }
    uint32_t *d = fbp(x, y); for (int i = 0; i < n; i++) *d-- = s[i];
}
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
    bg = calloc(W * H, 4); out = calloc(W * H, 4);
    return bg && out ? 0 : -1;
}

/* A picture (RGB, packed) into the background at x, y; and onto the screen too if to_screen. */
void afx_blit(int x, int y, int w, int h, const uint8_t *rgb, int to_screen) {
    for (int j = 0; j < h; j++) {
        int yy = y + j; if (yy < 0 || yy >= H) continue;
        const uint8_t *s = rgb + (size_t)j * w * 3;
        for (int i = 0; i < w; i++, s += 3) {
            int xx = x + i; if (xx < 0 || xx >= W) continue;
            uint32_t p = ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2];
            bg[yy * W + xx] = p;
            if (to_screen) *fbp(xx, yy) = p;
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
        if (to_screen) *fbp(xx, yy) = *p;
    }
}

/* ------------------------------------------------------------------ the ants */
typedef struct { float x, y, ang, phase, size; int carry; uint32_t carry_rgb; int kind; } Ant;
static Ant ants[MAXA]; static int na;
static int box[MAXA][4], nbox;                              /* last frame's boxes */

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
        out[y * W + x] = mix(out[y * W + x], rgb, (int)(cov * 256));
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
        out[y * W + x] = mix(out[y * W + x], rgb, (int)(cov * 220));
    }
}

void afx_ants_clear(void) { na = 0; }

/* An ant this frame: where (its middle), heading (radians, 0 = right, y down), its legs' phase
   (radians: a step each 2 pi), size (1 = a worker, 12 px long), what it carries (0 nothing, 1 a
   grain of sand, 2 food, 3 an egg) and its colour, kind (0 worker, 1 queen: bigger, with a long body). */
void afx_ant(float x, float y, float ang, float phase, float size, int carry, uint32_t carry_rgb, int kind) {
    if (na >= MAXA) return;
    Ant *a = &ants[na++];
    a->x = x; a->y = y; a->ang = ang; a->phase = phase; a->size = size; a->carry = carry; a->carry_rgb = carry_rgb; a->kind = kind;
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
    } else {
        ellipse(x, y, 2.6f*k, 1.9f*k, angle, color, clip);
        ellipse(x+k, y-k, 1.2f*k, k, angle, 0xeccc91, clip);
    }
}

static void draw_ant(const Ant *a, const int *clip) {
    if (a->kind >= 2) {                                          /* not an ant: 2 egg, 3 larva, 4 pupa, 5 a bit of food */
        float k = a->size;
        if (a->kind == 2) { ellipse(a->x, a->y, 2.4f * k, 1.6f * k, a->ang, 0xf4f0e2, clip); ellipse(a->x - 0.6f, a->y - 0.5f, 0.9f * k, 0.5f * k, a->ang, 0xffffff, clip); }
        else if (a->kind == 3) {
            float c = cosf(a->ang), s = sinf(a->ang);
            for (int i = 0; i < 4; i++) { float f = (i - 1.5f) * 1.5f * k, l = (i == 0 || i == 3 ? 0.8f : 0) * k;
                ellipse(a->x + c * f - s * l, a->y + s * f + c * l, 1.9f * k, 1.9f * k, a->ang, i == 3 ? 0xe8d8b8 : 0xf2ead6, clip); }
        }
        else if (a->kind == 4) { ellipse(a->x, a->y, 4.2f * k, 2.2f * k, a->ang, 0xc8a878, clip); ellipse(a->x - 0.8f, a->y - 0.6f, 2.4f * k, 1.0f * k, a->ang, 0xdcc49a, clip); }
        else if (a->kind == 5) draw_food(a->x, a->y, k, a->ang, a->carry_rgb, clip);
        else if (a->kind == 7) {
            float pulse = sinf(a->phase * 3.14159f);
            if (pulse > 0.15f) {
                uint32_t glint = night ? 0xffe4a1 : 0xffedbd;
                for (int side = -1; side <= 1; side += 2) {
                    float x = a->x + side * 2;
                    line(x, a->y, x + side * pulse * 2, a->y - pulse * 3,
                         pulse * 1.3f, glint, clip);
                }
            }
        }
        else {  /* freshly exposed grains settle, then fade back into the floor */
            for (int i = 0; i < 3; i++) {
                float x = a->x + (i - 1) * 1.8f;
                float y = a->y + i % 2 - fmaxf(0, 1 - a->phase * (1.4f + i)) * (3 + i);
                int px = (int)x, py = (int)y;
                if (px < sx0 || px >= sx1 || py < sy0 || py >= sy1) continue;
                uint32_t base = bg[py * W + px];
                uint32_t color = mix(base, night ? 0xac967e : 0xf1d2a0, (int)(225 * (1 - a->phase/60)));
                ellipse(x, y, 1.2f, 0.9f, 0, color, clip);
            }
        }
        return;
    }
    float c = cosf(a->ang), s = sinf(a->ang), k = a->size;
    uint32_t body = a->kind == 1 ? 0x5a2412 : 0x2a140c, shine = a->kind == 1 ? 0x8a4a2e : 0x5a3424, leg = 0x1e0e08;
    /* legs: three a side, from the thorax, swinging in two sets of three (a tripod gait) */
    for (int side = -1; side <= 1; side += 2) for (int i = 0; i < 3; i++) {
        float sw = sinf(a->phase + (i % 2 ? 3.14159f : 0) + (side > 0 ? 3.14159f : 0)) * 1.6f;
        float bx = (1.0f - i * 1.0f), fx = (1 - i) * 3.1f + sw * 0.55f, fy = side * (4.0f + (i == 1 ? 0.8f : 0));
        float kx = bx + (i - 1) * 0.6f + sw * 0.5f, ky = side * 3.2f;
        float hx, hy, mx, my, ex, ey;
        { float X = a->x + c * bx * k, Y = a->y + s * bx * k; hx = X; hy = Y; }
        mx = a->x + c * kx * k - s * ky * k; my = a->y + s * kx * k + c * ky * k;
        ex = a->x + c * fx * k - s * fy * k; ey = a->y + s * fx * k + c * fy * k;
        line(hx, hy, mx, my, 0.78f * k, leg, clip); line(mx, my, ex, ey, 0.65f * k, leg, clip);
    }
    float gl = a->kind == 1 ? 1.85f : 1.0f;                       /* (the queen's long abdomen) */
    float ax_, ay_, tx, ty, hx, hy;
    { float f = -4.2f * gl; ax_ = a->x + c * f * k; ay_ = a->y + s * f * k; }
    tx = a->x + c * 0.6f * k; ty = a->y + s * 0.6f * k;
    hx = a->x + c * 4.2f * k; hy = a->y + s * 4.2f * k;
    ellipse(ax_, ay_, 3.2f * k * gl, 2.5f * k * (a->kind == 1 ? 1.15f : 1), a->ang, body, clip);
    if (night) {
        ellipse(ax_, ay_ - 1.4f*k, 2.5f*k*gl, 0.85f*k, a->ang, 0xc89b79, clip);
        leg = 0xa78569;
    }
    ellipse(ax_ + c * 0.8f * k - s * -0.8f * k, ay_ + s * 0.8f * k + c * -0.8f * k, 1.1f * k * gl, 0.7f * k, a->ang, shine, clip);
    ellipse(tx, ty, 1.9f * k, 1.2f * k, a->ang, body, clip);
    float head_width = a->kind == -1 ? 3.0f : 1.7f;
    float head_length = a->kind == -1 ? 2.5f : 1.8f;
    uint32_t head = a->kind == -1 ? 0x793c24 : body;
    ellipse(hx, hy, head_length * k, head_width * k, a->ang, head, clip);
    ellipse(hx - 0.3f*k, hy - 0.7f*k, head_length*k*0.63f, 0.55f*k,
            a->ang, night ? 0xd9aa81 : shine, clip);
    /* antennae: elbowed, waving a little */
    for (int side = -1; side <= 1; side += 2) {
        float w = sinf(a->phase * 0.7f + side) * 0.5f;
        float x1 = a->x + c * 5.6f * k - s * side * 1.2f * k, y1 = a->y + s * 5.6f * k + c * side * 1.2f * k;
        float x2 = a->x + c * (7.2f + w) * k - s * side * (2.6f + w) * k, y2 = a->y + s * (7.2f + w) * k + c * side * (2.6f + w) * k;
        line(hx, hy, x1, y1, 0.7f * k, leg, clip); line(x1, y1, x2, y2, 0.6f * k, leg, clip);
    }
    if (a->carry) {                                              /* held in its jaws */
        float px = a->x + c * 6.9f * k, py = a->y + s * 6.9f * k;
        float r = a->carry == 3 ? 1.6f : a->carry == 2 ? 2.2f : 1.9f;
        if (a->carry == 3) ellipse(px, py, 2.2f * k, 1.4f * k, a->ang, a->carry_rgb, clip);
        else if (a->carry == 2) draw_food(px, py, k, a->ang, a->carry_rgb, clip);
        else ellipse(px, py, r * k, r * k * 0.9f, a->ang, a->carry_rgb, clip);
    }
}

/* The frame: last frame's ants off (the background back), this frame's on, to the screen. */
void afx_frame(void) {
    int nb[MAXA][4];
    for (int i = 0; i < na; i++) {
        float R = (ants[i].kind >= 2 ? 7 : 11) * ants[i].size * (ants[i].kind == 1 ? 1.6f : 1) + 2;
        nb[i][0] = (int)floorf(ants[i].x - R); nb[i][1] = (int)floorf(ants[i].y - R);
        nb[i][2] = (int)ceilf(ants[i].x + R); nb[i][3] = (int)ceilf(ants[i].y + R);
        if (nb[i][0] < 0) nb[i][0] = 0;
        if (nb[i][1] < 0) nb[i][1] = 0;
        if (nb[i][2] > W) nb[i][2] = W;
        if (nb[i][3] > H) nb[i][3] = H;
    }
    /* the work area: this frame's boxes and last frame's, from the background */
    for (int i = 0; i < na; i++) for (int y = nb[i][1]; y < nb[i][3]; y++)
        memcpy(out + y * W + nb[i][0], bg + y * W + nb[i][0], (size_t)(nb[i][2] - nb[i][0]) * 4);
    for (int i = 0; i < nbox; i++) for (int y = box[i][1]; y < box[i][3]; y++)
        memcpy(out + y * W + box[i][0], bg + y * W + box[i][0], (size_t)(box[i][2] - box[i][0]) * 4);
    for (int i = 0; i < na; i++) {
        /* (an ant is drawn into every box it overlaps: neighbours' boxes are drawn whole) */
        int clip[4] = {0, 0, W, H};
        draw_ant(&ants[i], clip);
    }
    for (int i = 0; i < nbox; i++) for (int y = box[i][1]; y < box[i][3]; y++)
        fb_row(y, box[i][0], out + y * W + box[i][0], (box[i][2] - box[i][0]));
    for (int i = 0; i < na; i++) for (int y = nb[i][1]; y < nb[i][3]; y++)
        fb_row(y, nb[i][0], out + y * W + nb[i][0], (nb[i][2] - nb[i][0]));
    memcpy(box, nb, sizeof(int) * 4 * (size_t)na); nbox = na;
}

/* Forget last frame's boxes (after the whole screen was drawn again). */
void afx_forget(void) { nbox = 0; }
