/*
 * origamifx: Origami's per-frame drawing, in C (loaded by origami.py with ctypes): the paper, as flat
 * polygons in 3D (origami.py works out where every piece is, part way through a fold, and the order
 * to draw them in, far first), seen from a little above and to the side, each filled antialiased
 * with its crease lines along its edges and a soft shadow under it. Only the box the paper covers
 * (this frame's and the last's) is redrawn, from the background, and copied to the screen.
 * (The polygon filler is Cube school's, fx/cubefx.c.)
 *
 * The screen: XRGB8888, 800x480 (the Linux framebuffer; on a desktop a plain file). Built with OFX_PORT (the
 * C app, apps/origami/c/, on a microcontroller) there's no screen here: what changes goes to kp_row
 * (kit/kit_port.h), the platform's. The C app draws the mat and the panel straight into ofx_background().
 */
#ifndef OFX_PORT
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
#define MAXV 24                     /* corners a polygon has */
#define MAXP 400                    /* polygons */

static uint32_t *fb, *bg, *out; static size_t fb_len; static int fb_stride = W;
/* the screen upside down (the device's ROTATE, device.conf: Device settings > Display > Rotate screen): what's
   drawn goes out turned round, so the app draws as always. ofx_rotate(1) before drawing anything. */
static int rot;
void ofx_rotate(int on) { rot = !!on; }
#ifdef OFX_PORT
void kp_row(int y, int x, const uint32_t *s, int n);              /* the platform's (kit/kit_port.h): n pixels of row y from x */
static void fb_row(int y, int x, const uint32_t *s, int n) { if (n > 0) kp_row(y, x, s, n); }
#define FB_PUT(x, y, p) do { uint32_t p_ = (p); kp_row((y), (x), &p_, 1); } while (0)
#else
static inline uint32_t *fbp(int x, int y) { return rot ? fb + (H - 1 - y) * fb_stride + (W - 1 - x) : fb + y * fb_stride + x; }
static void fb_row(int y, int x, const uint32_t *s, int n) {      /* n pixels of row y from x, to the screen */
    if (n <= 0) return;
    if (!rot) { memcpy(fb + y * fb_stride + x, s, (size_t)n * 4); return; }
    uint32_t *d = fbp(x, y); for (int i = 0; i < n; i++) *d-- = s[i];
}
#define FB_PUT(x, y, p) (*fbp((x), (y)) = (p))
#endif
static float yaw = 0.0f, pitch = 0.0f, scale = 100, dist = 12; static int ox = 240, oy = 240;
static float vm[9];
static int rx0 = 0, ry0 = 0, rx1 = W, ry1 = H;
static int px0 = 1, py0 = 1, px1 = 0, py1 = 0;

#ifdef OFX_PORT
int ofx_open(const char *fbdev) {
    (void)fbdev; (void)fb; (void)fb_len; (void)fb_stride;
    bg = calloc(W * H, 4); out = calloc(W * H, 4);
    return bg && out ? 0 : -1;
}
#else
int ofx_open(const char *fbdev) {
    int fd = open(fbdev, O_RDWR | O_CREAT, 0644);
    if (fd < 0) { perror(fbdev); return -1; }
#ifdef __linux__
    struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0) {
        if (ioctl(fd, FBIOGET_FSCREENINFO, &f)) { perror("fb ioctl"); return -1; }
        if (v.xres != W || v.yres != H || v.bits_per_pixel != 32) { fprintf(stderr, "origamifx: need %dx%d at 32 bpp\n", W, H); return -1; }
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
uint32_t *ofx_background(void) { return bg; }                   /* (the mat and the panel: the C app draws into it) */

void ofx_blit(int x, int y, int w, int h, const uint8_t *rgb, int to_screen) {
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

void ofx_show(int x, int y, int w, int h) {
    if (w <= 0) { x = 0; y = 0; w = W; h = H; }
    for (int j = y; j < y + h && j < H; j++) fb_row(j, x, bg + j * W + x, w);
}

void ofx_region(int x0, int y0, int x1, int y1) { rx0 = x0; ry0 = y0; rx1 = x1; ry1 = y1; }

static void mat_axis(float *m, const float *a, float ang) {
    float c = cosf(ang), s = sinf(ang), t = 1 - c, x = a[0], y = a[1], z = a[2];
    m[0] = t * x * x + c;     m[1] = t * x * y - s * z; m[2] = t * x * z + s * y;
    m[3] = t * x * y + s * z; m[4] = t * y * y + c;     m[5] = t * y * z - s * x;
    m[6] = t * x * z - s * y; m[7] = t * y * z + s * x; m[8] = t * z * z + c;
}
void ofx_view(float yaw_r, float pitch_r, float px_per_unit, int cx, int cy, float persp) {
    yaw = yaw_r; pitch = pitch_r; scale = px_per_unit; ox = cx; oy = cy; dist = persp;
    float ay[3] = {0, 1, 0}, ax[3] = {1, 0, 0}, my[9], mx[9];
    mat_axis(my, ay, yaw); mat_axis(mx, ax, pitch);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++)
        vm[i * 3 + j] = mx[i * 3] * my[j] + mx[i * 3 + 1] * my[3 + j] + mx[i * 3 + 2] * my[6 + j];
}

/* ------------------------------------------------------------------ filling */
static inline uint32_t darken(uint32_t d, int a) {          /* a: 0..256, how much darker */
    uint32_t rb = d & 0xff00ff, g = d & 0xff00;
    rb = (rb * (uint32_t)(256 - a) >> 8) & 0xff00ff; g = (g * (uint32_t)(256 - a) >> 8) & 0xff00;
    return rb | g;
}

#define SUB 4
static uint16_t cov[W + 2];
static inline uint32_t blend(uint32_t d, uint32_t s, int a) {        /* a: 0..256 */
    uint32_t rb = d & 0xff00ff, g = d & 0xff00;
    rb += (((s & 0xff00ff) - rb) * (uint32_t)a >> 8) & 0xff00ff;
    g += (((s & 0xff00) - g) * (uint32_t)a >> 8) & 0xff00;
    return rb | g;
}
/* Fixed point: 1/256 px. A convex polygon (screen corners, 24.8) in a colour, clipped to the box. */
static void fill(const int32_t *xs, const int32_t *ys, int n, uint32_t col, int cx0, int cy0, int cx1, int cy1, int dark) {
    int32_t ymin = ys[0], ymax = ys[0];
    for (int k = 1; k < n; k++) { if (ys[k] < ymin) ymin = ys[k]; if (ys[k] > ymax) ymax = ys[k]; }
    int r0 = ymin >> 8, r1 = (ymax + 255) >> 8;
    if (r0 < cy0) r0 = cy0;
    if (r1 > cy1) r1 = cy1;
    int32_t slope[MAXV];                                     /* dx/dy per edge, 16.16 */
    for (int k = 0; k < n; k++) {
        int j = (k + 1) % n; int32_t dy = ys[j] - ys[k];
        slope[k] = dy ? (int32_t)(((int64_t)(xs[j] - xs[k]) * 65536) / dy) : 0;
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
            if (px == b0 && b1 > b0) { for (; px < b1; px++) o[px] = dark ? darken(o[px], dark) : col; px = b1 - 1; continue; }
            int32_t p0 = px << 8, p1 = p0 + 256, c = 0;
            for (int s = 0; s < SUB; s++) {
                if (lx[s] >= rxs[s]) continue;
                int32_t a = lx[s] > p0 ? lx[s] : p0, b = rxs[s] < p1 ? rxs[s] : p1;
                if (b > a) c += b - a;
            }
            c /= SUB;                                         /* 0..256 */
            if (dark) { if (c > 0) o[px] = darken(o[px], dark * c >> 8); }
            else if (c >= 255) o[px] = col; else if (c > 0) o[px] = blend(o[px], col, c);
        }
    }
    (void)cov;
}

/* ------------------------------------------------------------------ the paper */
typedef struct { int n; float v[MAXV][3]; uint32_t rgb, edge; int shadow; } Poly;
static Poly *pl; static int npl;                            /* (on the heap: a microcontroller's RAM is small) */
static float (*sx)[MAXV], (*sy)[MAXV];

void ofx_clear(void) { npl = 0; }
/* A polygon (n corners, x y z each), its colour, its edges' colour, and whether it casts a shadow. */
void ofx_poly(int n, const float *xyz, uint32_t rgb, uint32_t edge, int shadow) {
    if (!pl) { pl = malloc(sizeof(Poly) * MAXP); sx = malloc(sizeof(*sx) * MAXP); sy = malloc(sizeof(*sy) * MAXP); if (!pl || !sx || !sy) return; }
    if (npl >= MAXP || n < 3) return;
    Poly *p = &pl[npl++]; if (n > MAXV) n = MAXV;
    p->n = n; p->rgb = rgb; p->edge = edge; p->shadow = shadow;
    for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) p->v[i][k] = xyz[i * 3 + k];
}

static void project(const float *v, float *sx, float *sy) {
    float e[3] = {vm[0] * v[0] + vm[1] * v[1] + vm[2] * v[2], vm[3] * v[0] + vm[4] * v[1] + vm[5] * v[2], vm[6] * v[0] + vm[7] * v[1] + vm[8] * v[2]};
    float f = dist / (dist - e[2]);
    *sx = ox + e[0] * scale * f; *sy = oy - e[1] * scale * f;
}

/* A line from a to b (screen px), w wide, antialiased, into out within the clip. */
static void line(float x0, float y0, float x1, float y1, float w, uint32_t rgb, int a256, const int *clip) {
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
        float ex = px - t * dx, ey = py - t * dy, c = hw + 0.5f - sqrtf(ex * ex + ey * ey);
        if (c <= 0) continue;
        if (c > 1) c = 1;
        out[y * W + x] = blend(out[y * W + x], rgb, (int)(c * a256));
    }
}

/* The paper as it is now (ofx_poly's, in their order) onto the screen. */
void ofx_draw(void) {
    if (!pl) npl = 0;
    int bx0 = W, by0 = H, bx1 = 0, by1 = 0;
    for (int i = 0; i < npl; i++) for (int k = 0; k < pl[i].n; k++) {
        project(pl[i].v[k], &sx[i][k], &sy[i][k]);
        int x = (int)sx[i][k], y = (int)sy[i][k];
        if (x - 6 < bx0) bx0 = x - 6;
        if (y - 6 < by0) by0 = y - 6;
        if (x + 10 > bx1) bx1 = x + 10;
        if (y + 10 > by1) by1 = y + 10;
    }
    int x0 = bx0, y0 = by0, x1 = bx1, y1 = by1;
    if (px0 < px1) { if (px0 < x0) x0 = px0; if (py0 < y0) y0 = py0; if (px1 > x1) x1 = px1; if (py1 > y1) y1 = py1; }
    if (x0 < rx0) x0 = rx0;
    if (y0 < ry0) y0 = ry0;
    if (x1 > rx1) x1 = rx1;
    if (y1 > ry1) y1 = ry1;
    if (x0 >= x1 || y0 >= y1) return;
    for (int y = y0; y < y1; y++) memcpy(out + y * W + x0, bg + y * W + x0, (size_t)(x1 - x0) * 4);
    int clip[4] = {x0, y0, x1, y1};
    for (int i = 0; i < npl; i++) {
        int32_t xs[MAXV], ys[MAXV];
        if (pl[i].shadow) {                                   /* a soft shadow down and to the right */
            for (int k = 0; k < pl[i].n; k++) { xs[k] = (int32_t)((sx[i][k] + 3) * 256); ys[k] = (int32_t)((sy[i][k] + 4) * 256); }
            fill(xs, ys, pl[i].n, 0, x0, y0, x1, y1, 46);
        }
        for (int k = 0; k < pl[i].n; k++) { xs[k] = (int32_t)(sx[i][k] * 256); ys[k] = (int32_t)(sy[i][k] * 256); }
        fill(xs, ys, pl[i].n, pl[i].rgb, x0, y0, x1, y1, 0);
        for (int k = 0; k < pl[i].n; k++) {
            int j = (k + 1) % pl[i].n;
            line(sx[i][k], sy[i][k], sx[i][j], sy[i][j], 1.0f, pl[i].edge, 200, clip);
        }
    }
    for (int y = y0; y < y1; y++) fb_row(y, x0, out + y * W + x0, (x1 - x0));
    px0 = bx0; py0 = by0; px1 = bx1; py1 = by1;
}

/* Put the background back where the paper was (before a full-screen page). */
void ofx_hide(void) {
    if (px0 >= px1) return;
    int x0 = px0 < rx0 ? rx0 : px0, y0 = py0 < ry0 ? ry0 : py0, x1 = px1 > rx1 ? rx1 : px1, y1 = py1 > ry1 ? ry1 : py1;
    for (int y = y0; y < y1; y++) fb_row(y, x0, bg + y * W + x0, (x1 - x0));
    px0 = 1; px1 = 0;
}
