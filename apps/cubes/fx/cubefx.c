/*
 * cubefx: the puzzle app's per-frame drawing, in C (the board's ARM9 is far too slow to draw a turning
 * puzzle in Python). Loaded by cubes.py with ctypes.
 *
 * A puzzle is pieces, each a convex solid given as flat faces (its plastic body's, and its stickers',
 * slightly raised), in the solved puzzle's frame. Each piece keeps a rotation: where turns have taken
 * it. A turn is an axis, the band of the puzzle it moves (the pieces whose centres lie between two
 * planes across that axis) and an angle; committing it adds it to those pieces' rotations. So the
 * same code draws cubes, the Pyraminx and the Skewb: puzzle.py builds the pieces, this only turns and
 * draws them.
 *
 * Drawing: painter's order. The band turning and the rest are separate slabs along the turn's axis,
 * drawn the far one first; in a slab, pieces far to near; in a piece, its faces that face the viewer,
 * body then stickers. Polygons are filled with antialiased edges (4 sub-rows per row, exact cover
 * across), in fixed point. Only the box the puzzle covers (this frame's and the last's) is redrawn,
 * from a copy of the background, and copied to the screen.
 *
 * The screen: XRGB8888, 800x480 (the Linux framebuffer; on a desktop a plain file, for the previewer). Built
 * with CFX_PORT (a microcontroller) there's no screen here: what changes goes to kp_row (kit/kit_port.h).
 * The C app (c/cubes.c) draws its own parts into cfx_background() and puts them up with cfx_show.
 */
#ifndef CFX_PORT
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
#define MAXP 128                    /* pieces (a 4x4 has 56) */
#define MAXF 16                     /* faces a piece has (body + stickers) */
#define MAXV 16                     /* corners a face has (rounded stickers) */

typedef struct { int nv; float v[MAXV][3]; uint32_t rgb; uint8_t sticker, outer; float cen[3]; float n[3]; } Face;
/* (outer: on the puzzle's outside (a sticker, or the body round one); n: its unit normal at rest, out of the piece) */
typedef struct { float c[3]; int nf; Face f[MAXF]; float m[9]; uint8_t moving; } Piece;

static Piece *pc; static int np;                  /* (MAXP of them, from cfx_open: the heap, the STM32's SDRAM) */
#ifndef CFX_PORT
static uint32_t *fb; static size_t fb_len; static int fb_stride = W; static int fb_fd = -1;
#endif
/* the screen upside down (the device's ROTATE, device.conf: Device settings > Display > Rotate screen): what's
   drawn goes out turned round, so the app draws as always. cfx_rotate(1) before drawing anything. */
static int rot;
#ifdef CFX_PORT
void kp_row(int y, int x, const uint32_t *s, int n);
static void fb_row(int y, int x, const uint32_t *s, int n) { if (n > 0) kp_row(y, x, s, n); }
#else
static inline uint32_t *fbp(int x, int y) { return rot ? fb + (H - 1 - y) * fb_stride + (W - 1 - x) : fb + y * fb_stride + x; }
static void fb_row(int y, int x, const uint32_t *s, int n) {      /* n pixels of row y from x, to the screen */
    if (n <= 0) return;
    if (!rot) { memcpy(fb + y * fb_stride + x, s, (size_t)n * 4); return; }
    uint32_t *d = fbp(x, y); for (int i = 0; i < n; i++) *d-- = s[i];
}
#endif
void cfx_rotate(int on) { rot = !!on; }
static uint32_t *bg, *out;
static float yaw = -0.62f, pitch = 0.5f, scale = 60, dist = 16; static int ox = 240, oy = 236;
static float vm[9];                 /* the view: pitch x yaw */
static float tax[3] = {1, 0, 0}, tlo = 1, thi = 0, tang;   /* the turn being shown (none: lo > hi) */
static int rx0 = 0, ry0 = 0, rx1 = W, ry1 = H;             /* where the puzzle may draw */
static int px0 = 1, py0 = 1, px1 = 0, py1 = 0;             /* last frame's box (empty) */
static float light[3] = {-0.35f, 0.62f, 0.70f};
static int hl_piece = -1;           /* a piece to pick out (ringed), or -1 */

/* ------------------------------------------------------------------ maths */
static void mat_axis(float *m, const float *a, float ang) {          /* rotation about a unit axis */
    float c = cosf(ang), s = sinf(ang), t = 1 - c, x = a[0], y = a[1], z = a[2];
    m[0] = t * x * x + c;     m[1] = t * x * y - s * z; m[2] = t * x * z + s * y;
    m[3] = t * x * y + s * z; m[4] = t * y * y + c;     m[5] = t * y * z - s * x;
    m[6] = t * x * z - s * y; m[7] = t * y * z + s * x; m[8] = t * z * z + c;
}
static void mat_mul(float *r, const float *a, const float *b) {      /* r = a b */
    float t[9];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++)
        t[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
    memcpy(r, t, sizeof t);
}
static void mat_vec(float *r, const float *m, const float *v) {
    float x = v[0], y = v[1], z = v[2];
    r[0] = m[0] * x + m[1] * y + m[2] * z; r[1] = m[3] * x + m[4] * y + m[5] * z; r[2] = m[6] * x + m[7] * y + m[8] * z;
}
static void orthonormalise(float *m) {                               /* (turns add up rounding: keep it a rotation) */
    float *a = m, *b = m + 3, c[3];
    float n = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); for (int i = 0; i < 3; i++) a[i] /= n;
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; for (int i = 0; i < 3; i++) b[i] -= d * a[i];
    n = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]); for (int i = 0; i < 3; i++) b[i] /= n;
    c[0] = a[1] * b[2] - a[2] * b[1]; c[1] = a[2] * b[0] - a[0] * b[2]; c[2] = a[0] * b[1] - a[1] * b[0];
    memcpy(m + 6, c, sizeof c);
    for (int i = 0; i < 9; i++) { float r = roundf(m[i]); if (fabsf(m[i] - r) < 1e-4f) m[i] = r; }
}
static void update_view(void) {
    float ay[3] = {0, 1, 0}, ax[3] = {1, 0, 0}, my[9], mx[9];
    mat_axis(my, ay, yaw); mat_axis(mx, ax, pitch); mat_mul(vm, mx, my);
}

/* ------------------------------------------------------------------ screen */
uint32_t *cfx_background(void) { return bg; }
#ifdef CFX_PORT
int cfx_open(const char *fbdev) {
    (void)fbdev; (void)rot;
    bg = calloc(W * H, 4); out = calloc(W * H, 4); pc = calloc(MAXP, sizeof *pc);
    if (!bg || !out || !pc) { fprintf(stderr, "cubefx: out of memory\n"); return -1; }
    update_view();
    return 0;
}
#else
int cfx_open(const char *fbdev) {
    fb_fd = open(fbdev, O_RDWR | O_CREAT, 0644);
    if (fb_fd < 0) { perror(fbdev); return -1; }
#ifdef __linux__
    struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
    if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &v) == 0) {
        if (ioctl(fb_fd, FBIOGET_FSCREENINFO, &f)) { perror("fb ioctl"); return -1; }
        if (v.xres != W || v.yres != H || v.bits_per_pixel != 32) { fprintf(stderr, "cubefx: need %dx%d at 32 bpp, have %ux%u at %u\n", W, H, v.xres, v.yres, v.bits_per_pixel); return -1; }
        fb_stride = (int)(f.line_length / 4); fb_len = f.line_length * H;
    } else
#endif
    { fb_len = W * H * 4; if (ftruncate(fb_fd, (off_t)fb_len)) { perror("ftruncate"); return -1; } }
    fb = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb == MAP_FAILED) { perror("mmap"); return -1; }
    bg = calloc(W * H, 4); out = calloc(W * H, 4); pc = calloc(MAXP, sizeof *pc);
    if (!bg || !out || !pc) { fprintf(stderr, "cubefx: out of memory\n"); return -1; }
    update_view();
    return 0;
}

/* An image (RGB, w x h, packed) at x, y: into the background (what the puzzle is drawn over), and
   onto the screen unless it's under the puzzle (the next frame shows it there). */
void cfx_blit(int x, int y, int w, int h, const uint8_t *rgb, int to_screen) {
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
#endif

/* The puzzle's area (it's clipped to it), and the view. */
void cfx_region(int x0, int y0, int x1, int y1) { rx0 = x0; ry0 = y0; rx1 = x1; ry1 = y1; }
void cfx_view(float yaw_r, float pitch_r, float px_per_unit, int cx, int cy, float persp) {
    yaw = yaw_r; pitch = pitch_r; scale = px_per_unit; ox = cx; oy = cy; dist = persp; update_view();
}
void cfx_highlight(int piece) { hl_piece = piece; }

/* ------------------------------------------------------------------ the puzzle */
static float rax[3] = {0, 1, 0}, rcut[2]; static int nrcut;      /* the puzzle's resting layers (none: 0) */
void cfx_clear(void) { np = 0; tlo = 1; thi = 0; hl_piece = -1; nrcut = 0; }
/* Layers the puzzle is stacked in (the Square-1's), cut at c0 < c1 along the axis: pieces are drawn
   layer by layer, the far one first (within the turn's slabs), as well as far to near. */
void cfx_layers(float ax, float ay, float az, float c0, float c1) {
    float n = sqrtf(ax * ax + ay * ay + az * az);
    rax[0] = ax / n; rax[1] = ay / n; rax[2] = az / n; rcut[0] = c0; rcut[1] = c1; nrcut = 2;
}
int cfx_piece(float x, float y, float z) {
    if (np >= MAXP) return -1;
    Piece *p = &pc[np]; memset(p, 0, sizeof *p);
    p->c[0] = x; p->c[1] = y; p->c[2] = z; p->m[0] = p->m[4] = p->m[8] = 1;
    return np++;
}
/* A face of piece i: n corners (x, y, z each), its colour, and what it is: 1 a sticker, 2 the body on the
   puzzle's outside, 0 the body inside (drawn only on the cut a turn opens). */
int cfx_face(int i, int n, const float *xyz, uint32_t rgb, int sticker) {
    if (i < 0 || i >= np || n < 3 || n > MAXV || pc[i].nf >= MAXF) return -1;
    Face *f = &pc[i].f[pc[i].nf++];
    f->nv = n; f->rgb = rgb; f->sticker = sticker == 1; f->outer = sticker != 0; f->cen[0] = f->cen[1] = f->cen[2] = 0;
    for (int k = 0; k < n; k++) for (int d = 0; d < 3; d++) { f->v[k][d] = xyz[k * 3 + d]; f->cen[d] += xyz[k * 3 + d] / n; }
    float a[3], b[3], *nn = f->n;
    for (int d = 0; d < 3; d++) { a[d] = f->v[1][d] - f->v[0][d]; b[d] = f->v[2][d] - f->v[0][d]; }
    nn[0] = a[1] * b[2] - a[2] * b[1]; nn[1] = a[2] * b[0] - a[0] * b[2]; nn[2] = a[0] * b[1] - a[1] * b[0];
    float o = 0, l = 0;
    for (int d = 0; d < 3; d++) { o += nn[d] * (f->cen[d] - pc[i].c[d]); l += nn[d] * nn[d]; }
    l = sqrtf(l) * (o < 0 ? -1 : 1);
    for (int d = 0; d < 3; d++) nn[d] /= l;
    return 0;
}
/* Recolour a piece's stickers (a new puzzle state without rebuilding): the k-th sticker. */
void cfx_sticker_rgb(int i, int k, uint32_t rgb) {
    if (i < 0 || i >= np) return;
    for (int j = 0; j < pc[i].nf; j++) if (pc[i].f[j].sticker && k-- == 0) { pc[i].f[j].rgb = rgb; return; }
}
void cfx_reset(void) { for (int i = 0; i < np; i++) { memset(pc[i].m, 0, sizeof pc[i].m); pc[i].m[0] = pc[i].m[4] = pc[i].m[8] = 1; } }

static float piece_axial(int i, const float *a) {
    float c[3]; mat_vec(c, pc[i].m, pc[i].c); return c[0] * a[0] + c[1] * a[1] + c[2] * a[2];
}
/* The turn being shown: the pieces whose centres are lo..hi along the (unit) axis, turned by angle
   (radians, anticlockwise looking down the axis). lo > hi: none. */
/* The planes a turn opens: where a turning piece's inner face meets a still piece's (across the axis).
   Only inner faces on these are drawn while it turns: a Megaminx has others parallel to them, deep
   inside (its opposite face's cut), and a whole-puzzle turn opens none; drawn, they showed through as
   black bars. */
#define MAXCUT 8
static void piece_matrix(int i, float *m);
static float cuts[MAXCUT]; static int ncut;
static int planes(int moving, float *out) {
    int n = 0;
    for (int i = 0; i < np; i++) {
        if (pc[i].moving != moving) continue;
        float m[9]; piece_matrix(i, m);
        for (int k = 0; k < pc[i].nf; k++) {
            Face *f = &pc[i].f[k];
            if (f->outer) continue;
            float wn[3], fc[3]; mat_vec(wn, m, f->n); mat_vec(fc, m, f->cen);
            float t = wn[0] * tax[0] + wn[1] * tax[1] + wn[2] * tax[2];
            if (t < 0.99f && t > -0.99f) continue;
            float a = fc[0] * tax[0] + fc[1] * tax[1] + fc[2] * tax[2];
            int seen = 0;
            for (int j = 0; j < n; j++) if (fabsf(out[j] - a) < 0.01f) seen = 1;
            if (!seen && n < 4 * MAXCUT) out[n++] = a;
        }
    }
    return n;
}
void cfx_turn(float ax, float ay, float az, float lo, float hi, float angle) {
    float n = sqrtf(ax * ax + ay * ay + az * az);
    tax[0] = ax / n; tax[1] = ay / n; tax[2] = az / n; tlo = lo; thi = hi; tang = angle;
    for (int i = 0; i < np; i++) { float d = piece_axial(i, tax); pc[i].moving = d >= lo && d <= hi; }
    float mv[4 * MAXCUT], st[4 * MAXCUT]; int nm = planes(1, mv), ns = planes(0, st);
    ncut = 0;
    for (int j = 0; j < nm; j++) for (int k = 0; k < ns; k++)
        if (fabsf(mv[j] - st[k]) < 0.01f && ncut < MAXCUT) { cuts[ncut++] = mv[j]; break; }
}
void cfx_turn_angle(float angle) { tang = angle; }
/* Make the turn part of the puzzle (at its angle now), and show none. */
void cfx_commit(void) {
    if (tlo > thi) return;
    float r[9]; mat_axis(r, tax, tang);
    for (int i = 0; i < np; i++) if (pc[i].moving) { mat_mul(pc[i].m, r, pc[i].m); orthonormalise(pc[i].m); pc[i].moving = 0; }
    tlo = 1; thi = 0; tang = 0;
}

/* ------------------------------------------------------------------ filling */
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
        slope[k] = dy ? (int32_t)((int64_t)(xs[j] - xs[k]) * 65536 / dy) : 0;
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

/* ------------------------------------------------------------------ drawing */
typedef struct { int i; double key; } Order;
static int by_key(const void *a, const void *b) { double d = ((const Order *)b)->key - ((const Order *)a)->key; return d > 0 ? 1 : d < 0 ? -1 : 0; }

static float cam[3];                                          /* the eye, in the puzzle's frame */
static void piece_matrix(int i, float *m) {
    if (pc[i].moving && tlo <= thi) { float r[9]; mat_axis(r, tax, tang); mat_mul(m, r, pc[i].m); }
    else memcpy(m, pc[i].m, sizeof pc[i].m);
}
static void project(const float *v, int32_t *sx, int32_t *sy, float *vz) {
    float e[3]; mat_vec(e, vm, v);
    float f = dist / (dist - e[2]);
    *sx = (int32_t)((ox + e[0] * scale * f) * 256); *sy = (int32_t)((oy - e[1] * scale * f) * 256);
    if (vz) *vz = e[2];
}

static int bx0, by0, bx1, by1;                                /* this frame's box */
static void grow(int32_t sx, int32_t sy) {
    int x = sx >> 8, y = sy >> 8;
    if (x < bx0) bx0 = x;
    if (x + 2 > bx1) bx1 = x + 2;
    if (y < by0) by0 = y;
    if (y + 2 > by1) by1 = y + 2;
}

static uint32_t shade(uint32_t rgb, const float *n, int sticker) {
    float l = n[0] * light[0] + n[1] * light[1] + n[2] * light[2];
    if (l < 0) l = 0;
    float k = sticker ? 0.70f + 0.38f * l : 0.75f + 0.5f * l;
    int r = (int)(((rgb >> 16) & 255) * k), g = (int)(((rgb >> 8) & 255) * k), b = (int)((rgb & 255) * k);
    if (sticker) {                                            /* a little sheen facing the light */
        float sp = l * l * l * l * 40; r += (int)sp; g += (int)sp; b += (int)sp;
    }
    r = r > 255 ? 255 : r; g = g > 255 ? 255 : g; b = b > 255 ? 255 : b;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void draw_piece(int i, const int *clip) {
    float m[9]; piece_matrix(i, m);
    float pcen[3]; mat_vec(pcen, m, pc[i].c);
    for (int k = 0; k < pc[i].nf; k++) {
        Face *f = &pc[i].f[k];
        /* a body face inside the puzzle is always covered, except on the cut a turn opens: skip the rest */
        if (!f->outer) {
            if (tlo > thi) continue;
            float wn[3]; mat_vec(wn, m, f->n);
            float t = wn[0] * tax[0] + wn[1] * tax[1] + wn[2] * tax[2];
            if (t < 0.99f && t > -0.99f) continue;
        }
        float v[MAXV][3], fc[3];
        for (int j = 0; j < f->nv; j++) mat_vec(v[j], m, f->v[j]);
        mat_vec(fc, m, f->cen);
        if (!f->outer) {                                        /* (and only on a plane the turn opens) */
            float a = fc[0] * tax[0] + fc[1] * tax[1] + fc[2] * tax[2]; int on = 0;
            for (int j = 0; j < ncut; j++) if (fabsf(a - cuts[j]) < 0.01f) on = 1;
            if (!on) continue;
        }
        /* its normal, pointing out of the piece */
        float a[3] = {v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]};
        float b[3] = {v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]};
        float nn[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        float out_d = nn[0] * (fc[0] - pcen[0]) + nn[1] * (fc[1] - pcen[1]) + nn[2] * (fc[2] - pcen[2]);
        if (out_d < 0) { nn[0] = -nn[0]; nn[1] = -nn[1]; nn[2] = -nn[2]; }
        float see = nn[0] * (cam[0] - fc[0]) + nn[1] * (cam[1] - fc[1]) + nn[2] * (cam[2] - fc[2]);
        if (see <= 0) continue;
        float ln = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]); for (int d = 0; d < 3; d++) nn[d] /= ln;
        float vn[3]; mat_vec(vn, vm, nn);                     /* (lit in the view's frame: the light stays put) */
        int32_t xs[MAXV], ys[MAXV];
        for (int j = 0; j < f->nv; j++) { project(v[j], &xs[j], &ys[j], NULL); grow(xs[j], ys[j]); }
        uint32_t col = shade(f->rgb, vn, f->sticker);
        if (f->sticker && i == hl_piece) col = blend(col, 0xffffff, 70);
        fill(xs, ys, f->nv, col, clip[0], clip[1], clip[2], clip[3]);
    }
}

/* Draw the puzzle as it is now (with the turn at its angle) and put it on the screen. */
void cfx_draw(void) {
    /* the eye in the puzzle's frame: the view's inverse (its transpose) on (0, 0, dist) */
    cam[0] = vm[6] * dist; cam[1] = vm[7] * dist; cam[2] = vm[8] * dist;
    /* the box to redraw: the last frame's, and this one's (worked out as it's drawn: draw into a box
       from the last frame first, then widen if the puzzle went outside it, which is rare) */
    bx0 = W; by0 = H; bx1 = 0; by1 = 0;
    /* where it is this frame: every piece's corners */
    for (int i = 0; i < np; i++) {
        float m[9]; piece_matrix(i, m);
        for (int k = 0; k < pc[i].nf; k++) if (!pc[i].f[k].sticker)
            for (int j = 0; j < pc[i].f[k].nv; j++) { float v[3]; int32_t sx, sy; mat_vec(v, m, pc[i].f[k].v[j]); project(v, &sx, &sy, NULL); grow(sx, sy); }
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
    /* the order: slabs along the turn's axis (the turning band, and the rest either side of it), the
       far one first; pieces in a slab far to near */
    Order ord[MAXP]; int n = 0;
    float ca = cam[0] * tax[0] + cam[1] * tax[1] + cam[2] * tax[2];
    for (int i = 0; i < np; i++) {
        float m[9], c[3]; piece_matrix(i, m); mat_vec(c, m, pc[i].c);
        float d2 = (c[0] - cam[0]) * (c[0] - cam[0]) + (c[1] - cam[1]) * (c[1] - cam[1]) + (c[2] - cam[2]) * (c[2] - cam[2]);
        float slab = 0;
        if (tlo <= thi) {
            float ax = piece_axial(i, tax);                   /* (unchanged by turning about tax) */
            int band = pc[i].moving ? 1 : (ax < tlo ? 0 : 2);
            float s0 = band == 0 ? -1e9f : band == 1 ? tlo : thi, s1 = band == 0 ? tlo : band == 1 ? thi : 1e9f;
            slab = ca < s0 ? s0 - ca : ca > s1 ? ca - s1 : 0;  /* how far the slab is from the eye, along the axis */
        }
        float rs = 0;
        if (nrcut) {
            float a = c[0] * rax[0] + c[1] * rax[1] + c[2] * rax[2], ce = cam[0] * rax[0] + cam[1] * rax[1] + cam[2] * rax[2];
            float lo = a < rcut[0] ? -1e9f : a < rcut[1] ? rcut[0] : rcut[1], hi = a < rcut[0] ? rcut[0] : a < rcut[1] ? rcut[1] : 1e9f;
            rs = ce < lo ? lo - ce : ce > hi ? ce - hi : 0;
        }
        ord[n].i = i; ord[n].key = (double)slab * 1e8 + (double)rs * 1e4 + d2; n++;
    }
    qsort(ord, (size_t)n, sizeof *ord, by_key);
    for (int k = 0; k < n; k++) draw_piece(ord[k].i, clip);
    for (int y = y0; y < y1; y++) fb_row(y, x0, out + y * W + x0, (x1 - x0));
    px0 = bx0; py0 = by0; px1 = bx1; py1 = by1;
}

/* Put the background back over where the puzzle was (before showing something else there). */
void cfx_hide(void) {
    if (px0 >= px1) return;
    int x0 = px0 < rx0 ? rx0 : px0, y0 = py0 < ry0 ? ry0 : py0, x1 = px1 > rx1 ? rx1 : px1, y1 = py1 > ry1 ? ry1 : py1;
    for (int y = y0; y < y1; y++) fb_row(y, x0, bg + y * W + x0, (x1 - x0));
    px0 = 1; px1 = 0;
}

/* Copy the background to the screen: a box of it (after cfx_blit(..., 0)), or all of it (w = 0). */
void cfx_show(int x, int y, int w, int h) {
    if (w <= 0) { x = 0; y = 0; w = W; h = H; }
    for (int j = y; j < y + h && j < H; j++) fb_row(j, x, bg + j * W + x, w);
}
