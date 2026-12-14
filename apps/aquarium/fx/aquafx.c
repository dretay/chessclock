/*
 * aquafx: Aquarium's per-frame drawing, in C (loaded by aquarium.py with ctypes).
 *
 * The background is the tank without anything that moves (water, light, sand, rocks; aquarium.py
 * draws it with Pillow). Every frame the things that move are listed (plants swaying, fish, the crab,
 * bubbles, food) in the order to draw them, back to front; each last frame's box and this frame's is
 * put back from the background, everything is drawn, and only those boxes go to the screen.
 *
 * Fish are drawn from their kind's shapes (ellipses and polygons, antialiased; the polygon filler is
 * Cube school's), facing left or right: "dir" goes from -1 to 1 as a fish turns round, squeezing it
 * thin half way. Far-away fish (depth) are drawn dimmer and bluer; at night (aq_light) everything is.
 *
 * The screen: XRGB8888, 800x480 (the Linux framebuffer; on a desktop a plain file). Built with AQ_PORT (the
 * C app, apps/aquarium/c/, on a microcontroller) there's no screen here: what changes goes to kp_row
 * (kit/kit_port.h), the platform's, and the C app draws the tank straight into aq_background().
 */
#ifndef AQ_PORT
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
#define MAXV 24
#define MAXI 256

static uint32_t *fb, *bg, *out; static size_t fb_len; static int fb_stride = W;
/* the screen upside down (the device's ROTATE, device.conf: Device settings > Display > Rotate screen): what's
   drawn goes out turned round, so the app draws as always. aq_rotate(1) before drawing anything. */
static int rot;
void aq_rotate(int on) { rot = !!on; }
#ifdef AQ_PORT
void kp_row(int y, int x, const uint32_t *s, int n);              /* the platform's (kit/kit_port.h): n pixels of row y from x */
static void fb_row(int y, int x, const uint32_t *s, int n) { if (n > 0) kp_row(y, x, s, n); }
#define FB_PUT(x, y, p) do { uint32_t p_ = (p); kp_row((y), (x), &p_, 1); } while (0)
int aq_open(const char *fbdev) {
    (void)fbdev; (void)fb; (void)fb_len; (void)fb_stride;
    bg = calloc(W * H, 4);
#ifdef AQ_BAND_ROWS
    return bg ? 0 : -1;                                       /* (out: a band at a time, aq_frame) */
#else
    out = calloc(W * H, 4);
    return bg && out ? 0 : -1;
#endif
}
#else
static inline uint32_t *fbp(int x, int y) { return rot ? fb + (H - 1 - y) * fb_stride + (W - 1 - x) : fb + y * fb_stride + x; }
static void fb_row(int y, int x, const uint32_t *s, int n) {      /* n pixels of row y from x, to the screen */
    if (n <= 0) return;
    if (!rot) { memcpy(fb + y * fb_stride + x, s, (size_t)n * 4); return; }
    uint32_t *d = fbp(x, y); for (int i = 0; i < n; i++) *d-- = s[i];
}
#define FB_PUT(x, y, p) (*fbp((x), (y)) = (p))

int aq_open(const char *fbdev) {
    int fd = open(fbdev, O_RDWR | O_CREAT, 0644);
    if (fd < 0) { perror(fbdev); return -1; }
#ifdef __linux__
    struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0) {
        if (ioctl(fd, FBIOGET_FSCREENINFO, &f)) { perror("fb ioctl"); return -1; }
        if (v.xres != W || v.yres != H || v.bits_per_pixel != 32) { fprintf(stderr, "aquafx: need %dx%d at 32 bpp\n", W, H); return -1; }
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
uint32_t *aq_background(void) { return bg; }                    /* (the tank's picture: the C app draws into it) */

void aq_blit(int x, int y, int w, int h, const uint8_t *rgb, int to_screen) {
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

void aq_show(int x, int y, int w, int h) {
    if (w <= 0) { x = 0; y = 0; w = W; h = H; }
    for (int j = y; j < y + h && j < H; j++) fb_row(j, x, bg + j * W + x, w);
}

/* ------------------------------------------------------------------ drawing into out */
#define SUB 4
static uint16_t cov[W + 2];
static inline uint32_t blend(uint32_t d, uint32_t s, int a) {        /* a: 0..256 */
    uint32_t rb = d & 0xff00ff, g = d & 0xff00;
    rb += (((s & 0xff00ff) - rb) * (uint32_t)a >> 8) & 0xff00ff;
    g += (((s & 0xff00) - g) * (uint32_t)a >> 8) & 0xff00;
    return rb | g;
}
/* Fixed point: 1/256 px. A convex polygon (screen corners, 24.8) in a colour, clipped to the box. */
static void fill(const int32_t *xs, const int32_t *ys, int n, uint32_t col, int cx0, int cy0, int cx1, int cy1) {
    int32_t ymin = ys[0], ymax = ys[0];
    for (int k = 1; k < n; k++) { if (ys[k] < ymin) ymin = ys[k]; if (ys[k] > ymax) ymax = ys[k]; }
    int r0 = ymin >> 8, r1 = (ymax + 255) >> 8;
    if (r0 < cy0) r0 = cy0;
    if (r1 > cy1) r1 = cy1;
    int32_t slope[MAXV];                                     /* dx/dy per edge, 16.16 */
    for (int k = 0; k < n; k++) {
        int j = (k + 1) % n; int32_t dy = ys[j] - ys[k];
        slope[k] = dy ? (int32_t)(((int64_t)(xs[j] - xs[k]) << 16) / dy) : 0;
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
            if (l < (cx0 << 8)) l = cx0 << 8;
            if (r > (cx1 << 8)) r = cx1 << 8;
            if (l >= r) { lx[s] = 1; rxs[s] = 0; inl = INT32_MAX; continue; }
            lx[s] = l; rxs[s] = r; any = 1;
            if (l > inl) inl = l;
            if (r < inr) inr = r;
            if (l < outl) outl = l;
            if (r > outr) outr = r;
        }
        if (!any) continue;
        uint32_t *o = out + row * W;
        int a0 = outl >> 8, a1 = (outr + 255) >> 8;           /* every pixel touched */
        int b0, b1;                                           /* the ones fully inside */
        if (inl == INT32_MAX || inl >= inr) { b0 = a1; b1 = a1; }
        else { b0 = (inl + 255) >> 8; b1 = inr >> 8; if (b1 < b0) b1 = b0; }
        /* the fringes: coverage per pixel, summed over the sub-rows */
        for (int px = a0; px < a1; px++) {
            if (px == b0 && b1 > b0) { for (; px < b1; px++) o[px] = col; px = b1 - 1; continue; }
            int32_t p0 = px << 8, p1 = p0 + 256, c = 0;
            for (int s = 0; s < SUB; s++) {
                if (lx[s] >= rxs[s]) continue;
                int32_t a = lx[s] > p0 ? lx[s] : p0, b = rxs[s] < p1 ? rxs[s] : p1;
                if (b > a) c += b - a;
            }
            c /= SUB;                                         /* 0..256 */
            if (c >= 255) o[px] = col; else if (c > 0) o[px] = blend(o[px], col, c);
        }
    }
    (void)cov;
}

static int CX0 = 0, CY0 = 0, CX1 = W, CY1 = H;               /* the clip: the screen */
static int light = 256;                                      /* the tank's light: 256 day, less at night */
static int haze = 0;                                         /* this thing's distance: 0 near .. 256 far */
static uint32_t C(uint32_t rgb) {                            /* a colour as seen: dimmed and blued by the night and the distance */
    int r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    int k = light * (256 - haze * 2 / 5) >> 8;
    r = r * k >> 8; g = g * k >> 8; b = b * k >> 8;
    int f = 256 - k;                                         /* (towards the water's own blue) */
    r += 12 * f >> 8; g += 40 * f >> 8; b += 70 * f >> 8;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void ell(float cx, float cy, float a, float b, uint32_t rgb, int alpha) {
    if (a < 0.3f) a = 0.3f;
    if (b < 0.3f) b = 0.3f;
    int x0 = (int)floorf(cx - a - 1), x1 = (int)ceilf(cx + a + 1), y0 = (int)floorf(cy - b - 1), y1 = (int)ceilf(cy + b + 1);
    if (x0 < CX0) x0 = CX0;
    if (y0 < CY0) y0 = CY0;
    if (x1 > CX1) x1 = CX1;
    if (y1 > CY1) y1 = CY1;
    uint32_t c = C(rgb); float m = a < b ? a : b;
    float in = 1 - 0.5f / m, outr = 1 + 0.5f / m; in = in > 0 ? in * in : 0; outr *= outr;   /* (squared: inside all, outside all) */
    float ia = 1 / a, ib = 1 / b;
    for (int y = y0; y < y1; y++) {
        float v = (y + 0.5f - cy) * ib, v2 = v * v;
        if (v2 > outr) continue;
        /* this row's span: the pixels surely inside (filled straight), within those that may be touched; the edges
           pixel by pixel. (Both a little cautious: a pixel at the line goes the slow way, which says the same.) */
        const float uo = sqrtf(outr - v2) * a, ui = in > v2 ? sqrtf(in - v2) * a * 0.999f - 0.01f : -1;
        int xa = (int)floorf(cx - uo - 1.5f), xb = (int)ceilf(cx + uo + 1.5f);
        if (xa < x0) xa = x0;
        if (xb > x1) xb = x1;
        int fa = xb, fb = xb;                            /* (the filled part: fa..fb-1) */
        if (ui > 0) {
            fa = (int)ceilf(cx - ui - 0.5f); fb = (int)floorf(cx + ui - 0.5f) + 1;
            if (fa < xa) fa = xa;
            if (fb > xb) fb = xb;
            if (fb < fa) fb = fa;
        }
        uint32_t *row = out + y * W;
        for (int x = xa; x < xb; x++) {
        if (x == fa) {
            if (alpha >= 256) for (; x < fb; x++) row[x] = c; else for (; x < fb; x++) row[x] = blend(row[x], c, alpha);
            if (x >= xb) break;
        }
        float u = (x + 0.5f - cx) * ia, d2 = u * u + v2;
        if (d2 > outr) continue;
        if (d2 < in) { row[x] = alpha >= 256 ? c : blend(row[x], c, alpha); continue; }
        float d = sqrtf(d2), cv = 0.5f - (d - 1) * m;
        if (cv <= 0) continue;
        if (cv > 1) cv = 1;
        row[x] = blend(row[x], c, (int)(cv * alpha));
        }
    }
}

static void ring(float cx, float cy, float r, float w, uint32_t rgb, int alpha) {
    int x0 = (int)floorf(cx - r - w - 1), x1 = (int)ceilf(cx + r + w + 1), y0 = (int)floorf(cy - r - w - 1), y1 = (int)ceilf(cy + r + w + 1);
    if (x0 < CX0) x0 = CX0;
    if (y0 < CY0) y0 = CY0;
    if (x1 > CX1) x1 = CX1;
    if (y1 > CY1) y1 = CY1;
    uint32_t c = C(rgb);
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d = fabsf(sqrtf(dx * dx + dy * dy) - r);
        float cv = w / 2 + 0.5f - d;
        if (cv <= 0) continue;
        if (cv > 1) cv = 1;
        out[y * W + x] = blend(out[y * W + x], c, (int)(cv * alpha));
    }
}

static void line(float x0, float y0, float x1, float y1, float w, uint32_t rgb, int alpha) {
    float hw = w / 2, dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    int bx0 = (int)floorf(fminf(x0, x1) - hw - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + hw + 1);
    int by0 = (int)floorf(fminf(y0, y1) - hw - 1), by1 = (int)ceilf(fmaxf(y0, y1) + hw + 1);
    if (bx0 < CX0) bx0 = CX0;
    if (by0 < CY0) by0 = CY0;
    if (bx1 > CX1) bx1 = CX1;
    if (by1 > CY1) by1 = CY1;
    uint32_t c = C(rgb);
    const float out2 = (hw + 0.5f) * (hw + 0.5f), in2 = hw >= 0.5f ? (hw - 0.5f) * (hw - 0.5f) : -1;   /* (inside in2: all of it) */
    const float il2 = l2 > 0 ? 1 / l2 : 0, reach = (hw + 0.5f) * sqrtf(l2);
    for (int y = by0; y < by1; y++) {
        float py = y + 0.5f - y0;
        /* (this row's pixels near the line through the two ends: the rest are farther still from the segment) */
        int xa = bx0, xb = bx1;
        if (fabsf(dy) > 1e-4f) {
            float u0 = (py * dx - reach) / dy + x0 - 0.5f, u1 = (py * dx + reach) / dy + x0 - 0.5f;
            if (u0 > u1) { float tmp = u0; u0 = u1; u1 = tmp; }
            if (u0 - 1 > xa) xa = (int)floorf(u0 - 1);
            if (u1 + 2 < xb) xb = (int)ceilf(u1 + 2);
        } else if (fabsf(py * dx) > reach + 1) continue;
        for (int x = xa; x < xb; x++) {
        float px = x + 0.5f - x0;
        float t = (px * dx + py * dy) * il2; if (t < 0) t = 0; if (t > 1) t = 1;
        float ex = px - t * dx, ey = py - t * dy, e2 = ex * ex + ey * ey;
        if (e2 > out2) continue;
        if (e2 <= in2) { out[y * W + x] = alpha >= 256 ? c : blend(out[y * W + x], c, alpha); continue; }
        float cv = hw + 0.5f - sqrtf(e2);
        if (cv > 1) cv = 1;
        out[y * W + x] = blend(out[y * W + x], c, (int)(cv * alpha));
        }
    }
}

/* a fish's frame: where, its size (px for 1 unit: half its body's length), which way (-1..1) */
static float FX, FY, FL, FD;
static float X(float u) { return FX + u * FL * FD; }
static float Y(float v) { return FY + v * FL; }
static void fell(float u, float v, float a, float b, uint32_t rgb) { ell(X(u), Y(v), a * FL * fabsf(FD), b * FL, rgb, 256); }
static void fpoly(const float *uv, int n, uint32_t rgb) {     /* a polygon in the fish's units (convex) */
    int32_t xs[MAXV], ys[MAXV];
    for (int i = 0; i < n; i++) { xs[i] = (int32_t)(X(uv[2 * i]) * 256); ys[i] = (int32_t)(Y(uv[2 * i + 1]) * 256); }
    fill(xs, ys, n, C(rgb), CX0, CY0, CX1, CY1);
}
static void fline(float u0, float v0, float u1, float v1, float w, uint32_t rgb) { line(X(u0), Y(v0), X(u1), Y(v1), w * FL, rgb, 230); }
static void eye(float u, float v, float r) {
    if (fabsf(FD) < 0.35f) return;
    ell(X(u), Y(v), r * FL, r * FL, 0xffffff, 256); ell(X(u + 0.03f), Y(v), r * 0.55f * FL, r * 0.55f * FL, 0x101018, 256);
}
static float body_h(float u, float b) { float k = 1 - u * u; return k > 0 ? b * sqrtf(k) : 0; }
static void tail(float u0, float len, float spread, float wag, uint32_t rgb, int forked) {
    float c = cosf(wag), s = sinf(wag);
    float tip_u = u0 - len * c, tip_v1 = -spread + len * s, tip_v2 = spread + len * s;
    if (forked) {
        float a[] = {u0 + 0.05f, -0.06f, tip_u, tip_v1 - len * s * 0.2f, u0 - len * 0.55f * c, len * s * 0.6f};
        float b[] = {u0 + 0.05f, 0.06f, u0 - len * 0.55f * c, len * s * 0.6f, tip_u, tip_v2};
        fpoly(a, 3, rgb); fpoly(b, 3, rgb);
    } else {
        float p[] = {u0 + 0.05f, -0.1f, tip_u, tip_v1, tip_u - 0.08f * len, (tip_v1 + tip_v2) / 2, tip_u, tip_v2, u0 + 0.05f, 0.1f};
        fpoly(p, 5, rgb);
    }
}

/* the kinds: 0 clownfish, 1 neon tetra, 2 angelfish, 3 goldfish, 4 betta, 5 pufferfish, 6 blue tang */
static void fish(int kind, float x, float y, float L, float dir, float phase, float puff) {
    FX = x; FY = y; FL = L; FD = dir;
    if (FD > -0.12f && FD < 0.12f) FD = FD < 0 ? -0.12f : 0.12f;
    float wag = sinf(phase) * 0.35f;
    switch (kind) {
    case 0: {                                                 /* clownfish: orange, three white bands edged black */
        tail(-0.82f, 0.5f, 0.38f, wag, 0xff7a1a, 0);
        fell(0.0f, -0.5f, 0.42f, 0.2f, 0xff7a1a); fell(0.05f, 0.45f, 0.3f, 0.16f, 0xff7a1a);
        fell(0, 0, 1.0f, 0.55f, 0xff7a1a);
        float us[3] = {0.5f, -0.05f, -0.62f}, ws[3] = {0.13f, 0.15f, 0.09f};
        for (int i = 0; i < 3; i++) {
            float h = body_h(us[i], 0.55f) * 0.97f;
            fell(us[i], 0, ws[i] + 0.05f, h, 0x1a1414); fell(us[i], 0, ws[i], h * 0.95f, 0xfaf8f2);
        }
        eye(0.66f, -0.12f, 0.12f);
        break; }
    case 1: {                                                 /* neon tetra: slim, a glowing blue line, red at the back */
        tail(-0.85f, 0.4f, 0.22f, wag, 0xb8c4d0, 1);
        fell(0, 0, 1.0f, 0.3f, 0xc8d2dc);
        fell(-0.38f, 0.1f, 0.5f, 0.15f, 0xe0283a);
        fell(0.05f, -0.06f, 0.85f, 0.085f, 0x30d8ff);
        eye(0.7f, -0.05f, 0.11f);
        break; }
    case 2: {                                                 /* angelfish: tall, silver, dark stripes, long fins */
        float d[] = {0.25f, -0.55f, -0.75f, -1.55f, -0.45f, -0.3f};
        float a[] = {0.25f, 0.55f, -0.75f, 1.55f, -0.45f, 0.3f};
        fpoly(d, 3, 0xd8d8c8); fpoly(a, 3, 0xd8d8c8);
        tail(-0.62f, 0.45f, 0.35f, wag * 0.6f, 0xd0d0c0, 0);
        fell(0.05f, 0, 0.75f, 0.68f, 0xe8e8dc);
        float us[3] = {0.35f, -0.05f, -0.42f};
        for (int i = 0; i < 3; i++) fell(us[i], 0, 0.055f, body_h((us[i] - 0.05f) / 0.75f, 0.66f), 0x3a3a3a);
        fline(-0.1f, 0.6f, -0.2f, 1.5f + 0.1f * sinf(phase * 0.5f), 0.04f, 0xd8d8c8);
        eye(0.55f, -0.12f, 0.11f);
        break; }
    case 3: {                                                 /* goldfish: round, a big flowing double tail */
        float s = sinf(phase * 0.8f) * 0.25f;
        float t1[] = {-0.6f, -0.1f, -1.5f, -0.75f + s, -1.25f, -0.1f + s * 0.5f};
        float t2[] = {-0.6f, 0.1f, -1.25f, 0.1f + s * 0.5f, -1.5f, 0.75f + s};
        fpoly(t1, 3, 0xffb050); fpoly(t2, 3, 0xffb050);
        fell(-0.1f, -0.6f, 0.4f, 0.2f, 0xffa030);
        fell(0, 0, 0.85f, 0.62f, 0xff9420);
        fell(0.1f, 0.25f, 0.5f, 0.25f, 0xffb848);
        eye(0.55f, -0.15f, 0.13f);
        break; }
    case 4: {                                                 /* betta: dark blue, huge flowing fins */
        float s = sinf(phase * 0.7f) * 0.2f;
        float tl[] = {-0.6f, 0, -1.2f, -0.9f + s, -1.7f, -0.4f + s, -1.8f, 0.3f + s, -1.3f, 0.95f + s};
        fpoly(tl, 5, 0x6a2ad0);
        for (int i = 0; i < 5; i++) fline(-0.65f, 0, -1.2f - 0.15f * (i % 3), -0.8f + i * 0.4f + s, 0.03f, 0x40209a);
        float d[] = {0.2f, -0.3f, -0.5f, -0.95f + s, -0.65f, -0.2f};
        float a[] = {0.3f, 0.3f, -0.55f, 1.0f + s, -0.65f, 0.2f};
        fpoly(d, 3, 0x5030c0); fpoly(a, 3, 0x5a34c8);
        fell(0, 0, 0.85f, 0.32f, 0x2a3cc0);
        fell(0.45f, -0.05f, 0.35f, 0.2f, 0x3048d0);
        eye(0.65f, -0.08f, 0.11f);
        break; }
    case 5: {                                                 /* pufferfish: round and spotty; puffs up (puff 0..1) */
        float r = 0.62f + 0.45f * puff;
        tail(-r - 0.05f, 0.35f, 0.22f, wag, 0xc8b070, 0);
        if (puff > 0.05f) for (int i = 0; i < 16; i++) {
            float a = i * 6.2832f / 16; fline(cosf(a) * r, sinf(a) * r, cosf(a) * (r + 0.2f * puff), sinf(a) * (r + 0.2f * puff), 0.04f, 0x8a7440);
        }
        fell(0, 0, r, r, 0xe0c878);
        fell(0.05f, r * 0.35f, r * 0.8f, r * 0.55f, 0xf6f0dc);
        for (int i = 0; i < 7; i++) fell(-0.4f * r + (i % 4) * 0.25f * r, -0.5f * r + (i / 4) * 0.3f * r, 0.07f, 0.07f, 0x6a5428);
        fell(0.1f, 0.05f, 0.18f, 0.12f + 0.05f * sinf(phase * 2), 0xd8c070);
        eye(r * 0.55f, -r * 0.3f, 0.16f);
        break; }
    case 6: {                                                 /* blue tang: blue, a black sweep, a yellow tail */
        tail(-0.82f, 0.5f, 0.42f, wag, 0xffd020, 1);
        fell(0, -0.52f, 0.7f, 0.16f, 0x2050d0); fell(0, 0.5f, 0.6f, 0.14f, 0x2050d0);
        fell(0, 0, 1.0f, 0.58f, 0x2e74e8);
        fell(-0.05f, -0.12f, 0.6f, 0.2f, 0x141828); fell(-0.45f, 0.05f, 0.3f, 0.14f, 0x2e74e8);
        eye(0.68f, -0.12f, 0.11f);
        break; }
    }
}

static void crab(float x, float y, float L, float phase, float claw) {
    FX = x; FY = y; FL = L; FD = 1;
    for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 3; i++) {
        float w = sinf(phase + i * 2.1f + (s > 0 ? 1.0f : 0)) * 0.15f;
        float bx = s * (0.45f + i * 0.12f), ex = s * (0.95f + i * 0.15f);
        fline(bx, 0.1f, s * (0.8f + i * 0.12f), -0.15f + w, 0.09f, 0xb83a24);
        fline(s * (0.8f + i * 0.12f), -0.15f + w, ex, 0.45f, 0.08f, 0xb83a24);
    }
    for (int s = -1; s <= 1; s += 2) {
        fline(s * 0.5f, -0.2f, s * 0.75f, -0.6f, 0.12f, 0xc84630);
        fell(s * 0.85f, -0.72f, 0.28f, 0.2f, 0xd85038);
        fline(s * 0.95f, -0.8f, s * (1.15f + 0.1f * claw), -0.95f - 0.1f * claw, 0.08f, 0xd85038);
        fline(s * 0.15f, -0.4f, s * 0.2f, -0.7f, 0.05f, 0xc84630); fell(s * 0.2f, -0.72f, 0.07f, 0.07f, 0x141414);
    }
    fell(0, 0, 0.7f, 0.42f, 0xd04a30); fell(-0.05f, -0.12f, 0.45f, 0.18f, 0xe06a48);
}

/* a plant: kelp (a long strand with leaves) or grass (a tuft), swaying */
static void plant(int kind, float x, float y, float h, float t, float ph, uint32_t rgb) {
    if (kind == 0) {
        int n = 9; float px = x, py = y, ang = -1.5708f;
        for (int i = 0; i < n; i++) {
            float sway = sinf(t * 0.9f + ph + i * 0.45f) * 0.09f * (i + 1) / n;
            ang = -1.5708f + sway * 3;
            float sl = h / n, nx = px + cosf(ang) * sl, ny = py + sinf(ang) * sl;
            float w = 5.0f * (1 - 0.6f * i / n);
            line(px, py, nx, ny, w, rgb, 256);
            float side = (i % 2) ? 1 : -1, lx = nx + side * 7, ly = ny + 2;
            line(nx, ny, lx + sinf(t + i) * 1.5f, ly - 6, 4.5f - i * 0.3f, rgb + 0x061006, 256);
            px = nx; py = ny;
        }
    } else {
        for (int i = 0; i < 7; i++) {
            float a = -1.5708f + (i - 3) * 0.2f + sinf(t * 1.1f + ph + i) * 0.08f;
            float l = h * (0.6f + 0.4f * ((i * 37) % 7) / 6.0f);
            float mx = x + cosf(a) * l * 0.5f, my = y + sinf(a) * l * 0.5f;
            float a2 = a + sinf(t * 1.1f + ph + i) * 0.15f;
            line(x + (i - 3) * 1.5f, y, mx, my, 3.0f, rgb, 256);
            line(mx, my, mx + cosf(a2) * l * 0.5f, my + sinf(a2) * l * 0.5f, 2.2f, rgb, 256);
        }
    }
}

/* ------------------------------------------------------------------ the frame's list */
typedef struct { int type, kind; float x, y, s, d, p, e; uint32_t rgb; int haze; } Item;
static Item it[MAXI]; static int ni;
static int box[MAXI][4], nbox;
#define CELL 32
#define NCELL (W / CELL)                                     /* (25: a row's cells fit a word) */
static uint32_t cells[H];                                    /* this frame's: which cells of each row to put back and show */
#ifdef AQ_BAND_ROWS
static uint32_t band[W * AQ_BAND_ROWS];                      /* (the frame put together a band at a time: see aq_frame) */
#endif
void aq_clear(void) { ni = 0; }
void aq_light(int l) { light = l; }
/* type 0 fish (kind, x, y, size, dir, phase, puff), 1 plant (kind, x, y, height, -, phase, -, rgb),
   2 crab (x, y, size, -, phase, claw), 3 bubble (x, y, radius), 4 food (x, y, size, rgb); haze 0..256 */
void aq_item(int type, int kind, float x, float y, float s, float d, float p, float e, uint32_t rgb, int hz) {
    if (ni >= MAXI) return;
    Item *a = &it[ni++];
    a->type = type; a->kind = kind; a->x = x; a->y = y; a->s = s; a->d = d; a->p = p; a->e = e; a->rgb = rgb; a->haze = hz;
}

static void extent(const Item *a, int *b) {
    float r;
    switch (a->type) {
    case 0: {                                                /* (how far each kind reaches from its middle, in its sizes) */
        static const float reach[7] = {1.45f, 1.35f, 1.7f, 1.6f, 1.9f, 1.2f, 1.45f};
        r = a->s * (reach[a->kind % 7] + (a->kind == 5 ? 0.7f * a->e : 0)) + 3; break; }
    case 1: r = a->s + 14; break;
    case 2: r = a->s * 1.4f + 3; break;
    case 3: r = a->s + 3; break;
    default: r = a->s + 3;
    }
    if (a->type == 1) {                                      /* (a kelp's tip sways a fifth of its height; grass leans out) */
        float wx = a->kind == 0 ? a->s * 0.2f + 18 : a->s * 0.75f + 10;
        b[0] = (int)(a->x - wx); b[2] = (int)(a->x + wx); b[1] = (int)(a->y - a->s - 10); b[3] = (int)(a->y + 4);
    }
    else { b[0] = (int)floorf(a->x - r); b[1] = (int)floorf(a->y - r); b[2] = (int)ceilf(a->x + r); b[3] = (int)ceilf(a->y + r); }
    if (b[0] < 0) b[0] = 0;
    if (b[1] < 0) b[1] = 0;
    if (b[2] > W) b[2] = W;
    if (b[3] > H) b[3] = H;
}

static void put_back(int y0, int y1) {                       /* the cells of rows y0..y1-1, the background in out */
    for (int y = y0; y < y1; y++) for (uint32_t m = cells[y]; m;) {
        int a = __builtin_ctz(m), b = a; while (b < NCELL && (m >> b & 1)) b++;
        memcpy(out + y * W + a * CELL, bg + y * W + a * CELL, (size_t)(b - a) * CELL * 4);
        m &= ~(b - a >= 32 ? ~0u : ((1u << (b - a)) - 1) << a);
    }
}
static void draw_items(int nb[][4], float t, int y0, int y1) {   /* the frame's things that reach rows y0..y1-1, in order */
    for (int i = 0; i < ni; i++) {
        if (nb[i][1] >= y1 || nb[i][3] <= y0) continue;
        Item *a = &it[i]; haze = a->haze;
        if (a->type == 0) fish(a->kind, a->x, a->y, a->s, a->d, a->p, a->e);
        else if (a->type == 1) plant(a->kind, a->x, a->y, a->s, t, a->p, a->rgb);
        else if (a->type == 2) crab(a->x, a->y, a->s, a->p, a->e);
        else if (a->type == 3) { ring(a->x, a->y, a->s, 1.2f, 0xd8f4ff, 190); ell(a->x - a->s * 0.35f, a->y - a->s * 0.35f, a->s * 0.25f, a->s * 0.25f, 0xffffff, 200); }
        else ell(a->x, a->y, a->s, a->s * 0.7f, a->rgb, 256);
    }
    haze = 0;
}
static void show(int y0, int y1) {                            /* the cells of rows y0..y1-1, to the screen; done with */
    for (int y = y0; y < y1; y++) {
        for (uint32_t m = cells[y]; m;) {
            int a = __builtin_ctz(m), b = a; while (b < NCELL && (m >> b & 1)) b++;
            fb_row(y, a * CELL, out + y * W + a * CELL, (b - a) * CELL);
            m &= ~(b - a >= 32 ? ~0u : ((1u << (b - a)) - 1) << a);
        }
        cells[y] = 0;
    }
}

void aq_frame(float t) {
    int nb[MAXI][4], u[2 * MAXI][4], nu = 0;
    for (int i = 0; i < ni; i++) extent(&it[i], nb[i]);
    /* the boxes to redraw: each item's this frame and last (the same item, nearly the same place: one box
       round both), and last frame's items that are gone */
    for (int i = 0; i < ni || i < nbox; i++) {
        int *b = u[nu++];
        if (i < ni && i < nbox) {
            b[0] = nb[i][0] < box[i][0] ? nb[i][0] : box[i][0]; b[1] = nb[i][1] < box[i][1] ? nb[i][1] : box[i][1];
            b[2] = nb[i][2] > box[i][2] ? nb[i][2] : box[i][2]; b[3] = nb[i][3] > box[i][3] ? nb[i][3] : box[i][3];
            if ((b[2] - b[0]) * (b[3] - b[1]) > (nb[i][2] - nb[i][0]) * (nb[i][3] - nb[i][1]) + (box[i][2] - box[i][0]) * (box[i][3] - box[i][1])) {
                memcpy(b, nb[i], sizeof nb[i]); memcpy(u[nu++], box[i], sizeof box[i]);     /* (far apart: two boxes) */
            }
        } else memcpy(b, i < ni ? nb[i] : box[i], sizeof nb[0]);
    }
    /* the boxes merged, in cells of 32 px a row: each piece put back (and shown, below) once, however many boxes overlap
       it (a school of fish, the bubbles' column, the kelp) */
    for (int k = 0; k < nu; k++) {
        int c0 = u[k][0] / CELL, c1 = (u[k][2] + CELL - 1) / CELL;
        if (c0 < 0) c0 = 0;
        if (c1 > NCELL) c1 = NCELL;
        if (c0 >= c1) continue;
        const uint32_t m = (c1 - c0 >= 32 ? ~0u : ((1u << (c1 - c0)) - 1)) << c0;
        for (int y = u[k][1] < 0 ? 0 : u[k][1]; y < u[k][3] && y < H; y++) cells[y] |= m;
    }
#ifdef AQ_BAND_ROWS
    /* in bands of rows, each put together in internal RAM (band): the background put back there, what crosses it drawn
       (clipped to it), and the band shown. A microcontroller's SDRAM is slow, and it's feeding the display meanwhile:
       a whole frame put together there took it twice as long */
    for (int y0 = 0; y0 < H; y0 += AQ_BAND_ROWS) {
        const int y1 = y0 + AQ_BAND_ROWS < H ? y0 + AQ_BAND_ROWS : H;
        int any = 0;
        for (int y = y0; y < y1 && !any; y++) any = cells[y] != 0;
        if (!any) continue;
        out = (uint32_t *)((uintptr_t)band - (uintptr_t)y0 * W * 4);   /* (out's rows y0..y1-1: the band) */
        CY0 = y0; CY1 = y1;
        put_back(y0, y1); draw_items(nb, t, y0, y1); show(y0, y1);
    }
    CY0 = 0; CY1 = H;
#else
    put_back(0, H); draw_items(nb, t, 0, H); show(0, H);
#endif
    memcpy(box, nb, sizeof(int) * 4 * (size_t)ni); nbox = ni;
}
void aq_forget(void) { nbox = 0; }
