/*
 * skyfx: Night sky's drawing, in C (loaded by sky.py with ctypes): what has to happen every frame, or
 * is too slow for Pillow on the board.
 *
 * There's a background (what sky.py draws: the dome, the constellations' lines, labels, the planets),
 * kept here and changed with sfx_blit / sfx_blend / sfx_line; and the stars, drawn over it every
 * frame with their brightness wavering (twinkling: more near the horizon, where their light comes
 * through more air). A frame touches only the stars' little boxes: each is put back from the
 * background, then every star is drawn (added on, so overlapping glows add up), then those boxes
 * go to the screen.
 *
 * The screen: XRGB8888, 800x480 (the Linux framebuffer; on a desktop a plain file). Built with SFX_PORT (the
 * C app, apps/sky/c/, on a microcontroller) there's no screen here: what changes goes to kp_row
 * (kit/kit_port.h), the platform's. The C app draws the background straight into sfx_background().
 */
#ifndef SFX_PORT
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
#define MAXS 2400

static uint32_t *fb, *bg, *tw; static size_t fb_len; static int fb_stride = W;
/* the screen upside down (the device's ROTATE, device.conf: Device settings > Display > Rotate screen): what's
   drawn goes out turned round, so the app draws as always. sfx_rotate(1) before drawing anything. */
static int rot;
void sfx_rotate(int on) { rot = !!on; }
#ifdef SFX_PORT
void kp_row(int y, int x, const uint32_t *s, int n);              /* the platform's (kit/kit_port.h): n pixels of row y from x */
static void fb_row(int y, int x, const uint32_t *s, int n) { if (n > 0) kp_row(y, x, s, n); }
#define FB_PUT(x, y, p) do { uint32_t p_ = (p); kp_row((y), (x), &p_, 1); } while (0)
int sfx_open(const char *fbdev) {
    (void)fbdev; (void)fb; (void)fb_len; (void)fb_stride;
    bg = calloc(W * H, 4); tw = calloc(W * H, 4);
    return bg && tw ? 0 : -1;
}
#else
static inline uint32_t *fbp(int x, int y) { return rot ? fb + (H - 1 - y) * fb_stride + (W - 1 - x) : fb + y * fb_stride + x; }
static void fb_row(int y, int x, const uint32_t *s, int n) {      /* n pixels of row y from x, to the screen */
    if (n <= 0) return;
    if (!rot) { memcpy(fb + y * fb_stride + x, s, (size_t)n * 4); return; }
    uint32_t *d = fbp(x, y); for (int i = 0; i < n; i++) *d-- = s[i];
}
#define FB_PUT(x, y, p) (*fbp((x), (y)) = (p))

int sfx_open(const char *fbdev) {
    int fd = open(fbdev, O_RDWR | O_CREAT, 0644);
    if (fd < 0) { perror(fbdev); return -1; }
#ifdef __linux__
    struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0) {
        if (ioctl(fd, FBIOGET_FSCREENINFO, &f)) { perror("fb ioctl"); return -1; }
        if (v.xres != W || v.yres != H || v.bits_per_pixel != 32) { fprintf(stderr, "skyfx: need %dx%d at 32 bpp\n", W, H); return -1; }
        fb_stride = (int)(f.line_length / 4); fb_len = f.line_length * H;
    } else
#endif
    { fb_len = W * H * 4; if (ftruncate(fd, (off_t)fb_len)) { perror("ftruncate"); return -1; } }
    fb = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { perror("mmap"); return -1; }
    bg = calloc(W * H, 4); tw = calloc(W * H, 4);              /* (tw: the stars drawn off the screen first) */
    return bg && tw ? 0 : -1;
}
#endif
uint32_t *sfx_background(void) { return bg; }                  /* (the C app draws the background into it) */

/* A picture (RGB, packed) into the background at x, y; and onto the screen too if to_screen. */
void sfx_blit(int x, int y, int w, int h, const uint8_t *rgb, int to_screen) {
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

/* A picture with transparency (RGBA, packed) over the background (a label, a planet). */
void sfx_blend(int x, int y, int w, int h, const uint8_t *rgba) {
    for (int j = 0; j < h; j++) {
        int yy = y + j; if (yy < 0 || yy >= H) continue;
        const uint8_t *s = rgba + (size_t)j * w * 4;
        for (int i = 0; i < w; i++, s += 4) {
            int xx = x + i, a = s[3]; if (xx < 0 || xx >= W || !a) continue;
            uint32_t d = bg[yy * W + xx];
            int r = (d >> 16) & 255, g = (d >> 8) & 255, b = d & 255;
            r += (s[0] - r) * a / 255; g += (s[1] - g) * a / 255; b += (s[2] - b) * a / 255;
            bg[yy * W + xx] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
    }
}

/* The background onto the screen: a box of it, or all of it (w 0). */
void sfx_show(int x, int y, int w, int h) {
    if (w <= 0) { x = 0; y = 0; w = W; h = H; }
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    for (int j = y; j < y + h && j < H; j++) if (w > 0) fb_row(j, x, bg + j * W + x, w);
}

/* Only inside a circle (the dome): lines and stars stop at the horizon. */
static float cx = 240, cy = 240, cr = 1e9f;
void sfx_clip(float x, float y, float r) { cx = x; cy = y; cr = r; }
static inline int inside(int x, int y) { float dx = x + 0.5f - cx, dy = y + 0.5f - cy; return dx * dx + dy * dy <= cr * cr; }

static inline uint32_t mix(uint32_t d, uint32_t s, int a) {      /* a 0..256 */
    int r = (d >> 16) & 255, g = (d >> 8) & 255, b = d & 255;
    r += (((int)(s >> 16) & 255) - r) * a >> 8; g += (((int)(s >> 8) & 255) - g) * a >> 8; b += ((int)(s & 255) - b) * a >> 8;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/* A line from (x0, y0) to (x1, y1), width px wide with round ends, antialiased, in rgb at opacity
   alpha (0..1), into the background (and the screen, if to_screen), clipped to the dome. */
void sfx_line(float x0, float y0, float x1, float y1, float width, uint32_t rgb, float alpha, int to_screen) {
    float hw = width / 2, dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
    int bx0 = (int)floorf(fminf(x0, x1) - hw - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + hw + 1);
    int by0 = (int)floorf(fminf(y0, y1) - hw - 1), by1 = (int)ceilf(fmaxf(y0, y1) + hw + 1);
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 > W) bx1 = W;
    if (by1 > H) by1 = H;
    for (int y = by0; y < by1; y++) for (int x = bx0; x < bx1; x++) {
        if (!inside(x, y)) continue;
        float px = x + 0.5f - x0, py = y + 0.5f - y0;
        float t = len2 > 0 ? (px * dx + py * dy) / len2 : 0;
        if (t < 0) t = 0;
        if (t > 1) t = 1;
        float ex = px - t * dx, ey = py - t * dy, d = sqrtf(ex * ex + ey * ey);
        float cov = hw + 0.5f - d;
        if (cov <= 0) continue;
        if (cov > 1) cov = 1;
        int a = (int)(cov * alpha * 256);
        bg[y * W + x] = mix(bg[y * W + x], rgb, a);
        if (to_screen) FB_PUT(x, y, bg[y * W + x]);
    }
}

/* ------------------------------------------------------------------ the stars */
typedef struct { float x, y, r, amp, f1, f2, p1, p2; uint8_t rgb[3]; int16_t bx0, by0, bx1, by1; } Star;
static Star st[MAXS]; static int ns;
static uint32_t seed = 12345;
static float rnd(void) { seed = seed * 1103515245u + 12345u; return (float)((seed >> 8) & 0xffff) / 65536.0f; }

void sfx_stars_clear(void) { ns = 0; }

/* A star at x, y: r its size in px (its core; bright ones get a glow too), its colour, and how much it
   twinkles (0..1). */
void sfx_star(float x, float y, float r, uint32_t rgb, float amp) {
    if (ns >= MAXS || !inside((int)x, (int)y)) return;
    Star *s = &st[ns++];
    s->x = x; s->y = y; s->r = r; s->amp = amp;
    s->f1 = 0.8f + rnd() * 1.6f; s->f2 = 2.0f + rnd() * 2.5f;   /* (slow: a gentle shimmer, not a flicker) */
    s->p1 = rnd() * 6.283f; s->p2 = rnd() * 6.283f;
    s->rgb[0] = (rgb >> 16) & 255; s->rgb[1] = (rgb >> 8) & 255; s->rgb[2] = rgb & 255;
    float reach = r * (r > 1.6f ? 3.2f : 1.0f) + 1.5f;
    s->bx0 = (int16_t)fmaxf(0, floorf(x - reach)); s->bx1 = (int16_t)fminf(W, ceilf(x + reach));
    s->by0 = (int16_t)fmaxf(0, floorf(y - reach)); s->by1 = (int16_t)fminf(H, ceilf(y + reach));
}

static inline uint32_t add(uint32_t d, int r, int g, int b) {
    r += (d >> 16) & 255; g += (d >> 8) & 255; b += d & 255;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/* The stars as they are at time t (seconds), drawn over the background off the screen (in tw). */
static void stars_at(float t) {
    for (int i = 0; i < ns; i++) {
        Star *s = &st[i];
        for (int y = s->by0; y < s->by1; y++) memcpy(tw + y * W + s->bx0, bg + y * W + s->bx0, (size_t)(s->bx1 - s->bx0) * 4);
    }
    for (int i = 0; i < ns; i++) {
        Star *s = &st[i];
        float k = 1 + s->amp * (0.6f * sinf(t * s->f1 + s->p1) + 0.4f * sinf(t * s->f2 + s->p2));
        if (k < 0.15f) k = 0.15f;
        float core = s->r, glow = s->r > 1.6f ? s->r * 3.2f : 0;
        float lum = core < 1 ? core : 1;                         /* (a faint star: a dim dot, not a smaller one) */
        for (int y = s->by0; y < s->by1; y++) for (int x = s->bx0; x < s->bx1; x++) {
            float dx = x + 0.5f - s->x, dy = y + 0.5f - s->y, d = sqrtf(dx * dx + dy * dy);
            float c = (core < 1 ? 1.0f : core) + 0.5f - d;       /* the core: a disc */
            float a = c > 1 ? 1 : c > 0 ? c : 0;
            a *= lum;
            if (glow > 0 && d < glow) { float g = 1 - d / glow; a += 0.35f * g * g; }
            a *= k;
            if (a <= 0.004f) continue;
            if (a > 1.4f) a = 1.4f;
            int idx = y * W + x;
            tw[idx] = add(tw[idx], (int)(s->rgb[0] * a), (int)(s->rgb[1] * a), (int)(s->rgb[2] * a));
        }
    }
}

/* Every star as it is at time t: each star's box copied to the screen whole (wiping them off the screen
   and drawing them there showed the bare sky for a moment: a blink). */
void sfx_twinkle(float t) {
    stars_at(t);
    for (int i = 0; i < ns; i++) {
        Star *s = &st[i];
        for (int y = s->by0; y < s->by1; y++) fb_row(y, s->bx0, tw + y * W + s->bx0, (s->bx1 - s->bx0));
    }
}

/* A part of the background onto the screen with the stars on it already (the sky redrawn). */
void sfx_show_sky(int x, int y, int w, int h, float t) {
    for (int j = y; j < y + h && j < H; j++) memcpy(tw + j * W + x, bg + j * W + x, (size_t)w * 4);
    stars_at(t);
    for (int j = y; j < y + h && j < H; j++) fb_row(j, x, tw + j * W + x, w);
}

/* The stars off the screen (the background back where they were), before a full-screen page. */
void sfx_hide_stars(void) {
    for (int i = 0; i < ns; i++) {
        Star *s = &st[i];
        for (int y = s->by0; y < s->by1; y++) fb_row(y, s->bx0, bg + y * W + s->bx0, (s->bx1 - s->bx0));
    }
}
