/*
 * aquafx: Aquarium's per-frame drawing, in C (loaded by aquarium.py with ctypes).
 *
 * The baked reef and animal textures are shared by all targets. The fish have
 * articulated spines and UV-mapped elliptical sections. Each frame the moving
 * objects are redrawn back to front within the union of their old and new bounds.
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
#define MAXI 256

static uint32_t *fb, *bg, *out;
static size_t fb_len;
static int fb_stride = W;
/* the screen upside down (the device's ROTATE, device.conf: Device settings > Display > Rotate screen): what's
   drawn goes out turned round, so the app draws as always. aq_rotate(1) before drawing anything. */
static int rot;
void aq_rotate(int on) { rot = !!on; }
#ifdef AQ_PORT
void kp_row(int y, int x, const uint32_t *s, int n); /* the platform's (kit/kit_port.h): n pixels of row y from x */
static void fb_row(int y, int x, const uint32_t *s, int n) {
    if (n > 0) kp_row(y, x, s, n);
}
#define FB_PUT(x, y, p)                                                                                                \
    do {                                                                                                               \
        uint32_t p_ = (p);                                                                                             \
        kp_row((y), (x), &p_, 1);                                                                                      \
    } while (0)
int aq_open(const char *fbdev) {
    (void)fbdev;
    (void)fb;
    (void)fb_len;
    (void)fb_stride;
    bg = calloc(W * H, 4);
#ifdef AQ_BAND_ROWS
    return bg ? 0 : -1; /* (out: a band at a time, aq_frame) */
#else
    out = calloc(W * H, 4);
    return bg && out ? 0 : -1;
#endif
}
#else
static inline uint32_t *fbp(int x, int y) {
    return rot ? fb + (H - 1 - y) * fb_stride + (W - 1 - x) : fb + y * fb_stride + x;
}
static void fb_row(int y, int x, const uint32_t *s, int n) { /* n pixels of row y from x, to the screen */
    if (n <= 0) return;
    if (!rot) {
        memcpy(fb + y * fb_stride + x, s, (size_t)n * 4);
        return;
    }
    uint32_t *d = fbp(x, y);
    for (int i = 0; i < n; i++) *d-- = s[i];
}
#define FB_PUT(x, y, p) (*fbp((x), (y)) = (p))

int aq_open(const char *fbdev) {
    int fd = open(fbdev, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        perror(fbdev);
        return -1;
    }
#ifdef __linux__
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0) {
        if (ioctl(fd, FBIOGET_FSCREENINFO, &f)) {
            perror("fb ioctl");
            return -1;
        }
        if (v.xres != W || v.yres != H || v.bits_per_pixel != 32) {
            fprintf(stderr, "aquafx: need %dx%d at 32 bpp\n", W, H);
            return -1;
        }
        fb_stride = (int)(f.line_length / 4);
        fb_len = f.line_length * H;
    } else
#endif
    {
        fb_len = W * H * 4;
        if (ftruncate(fd, (off_t)fb_len)) {
            perror("ftruncate");
            return -1;
        }
    }
    fb = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) {
        perror("mmap");
        return -1;
    }
    bg = calloc(W * H, 4);
    out = calloc(W * H, 4);
    return bg && out ? 0 : -1;
}
#endif
uint32_t *aq_background(void) { return bg; } /* (the tank's picture: the C app draws into it) */

void aq_blit(int x, int y, int w, int h, const uint8_t *rgb, int to_screen) {
    for (int j = 0; j < h; j++) {
        int yy = y + j;
        if (yy < 0 || yy >= H) continue;
        const uint8_t *s = rgb + (size_t)j * w * 3;
        for (int i = 0; i < w; i++, s += 3) {
            int xx = x + i;
            if (xx < 0 || xx >= W) continue;
            uint32_t p = ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2];
            bg[yy * W + xx] = p;
            if (to_screen) FB_PUT(xx, yy, p);
        }
    }
}

void aq_show(int x, int y, int w, int h) {
    if (w <= 0) {
        x = 0;
        y = 0;
        w = W;
        h = H;
    }
    for (int j = y; j < y + h && j < H; j++) fb_row(j, x, bg + j * W + x, w);
}

/* ------------------------------------------------------------------ drawing into out */
static inline uint32_t blend(uint32_t a, uint32_t b, int k) {
    unsigned f = k, t = 256 - f, m = 0xff00ff;
    return ((((a & m) * t + (b & m) * f) >> 8) & m) | ((((a & 0xff00) * t + (b & 0xff00) * f) >> 8) & 0xff00);
}

static int CX0 = 0, CY0 = 0, CX1 = W, CY1 = H; /* the clip: the screen */
static int light = 256;                        /* the tank's light: 256 day, less at night */
static int haze = 0;                           /* this thing's distance: 0 near .. 256 far */
static uint32_t C(uint32_t rgb) {              /* a colour as seen: dimmed and blued by the night and the distance */
    int r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    int k = light * (256 - haze * 2 / 5) >> 8;
    r = r * k >> 8;
    g = g * k >> 8;
    b = b * k >> 8;
    int f = 256 - k; /* (towards the water's own blue) */
    r += 12 * f >> 8;
    g += 40 * f >> 8;
    b += 70 * f >> 8;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void ell(float cx, float cy, float a, float b, uint32_t rgb, int alpha) {
    if (a < 0.3f) a = 0.3f;
    if (b < 0.3f) b = 0.3f;
    int x0 = (int)floorf(cx - a - 1), x1 = (int)ceilf(cx + a + 1), y0 = (int)floorf(cy - b - 1),
        y1 = (int)ceilf(cy + b + 1);
    if (x0 < CX0) x0 = CX0;
    if (y0 < CY0) y0 = CY0;
    if (x1 > CX1) x1 = CX1;
    if (y1 > CY1) y1 = CY1;
    uint32_t c = C(rgb);
    float m = a < b ? a : b;
    float in = 1 - 0.5f / m, outr = 1 + 0.5f / m;
    in = in > 0 ? in * in : 0;
    outr *= outr; /* (squared: inside all, outside all) */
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
        int fa = xb, fb = xb; /* (the filled part: fa..fb-1) */
        if (ui > 0) {
            fa = (int)ceilf(cx - ui - 0.5f);
            fb = (int)floorf(cx + ui - 0.5f) + 1;
            if (fa < xa) fa = xa;
            if (fb > xb) fb = xb;
            if (fb < fa) fb = fa;
        }
        uint32_t *row = out + y * W;
        for (int x = xa; x < xb; x++) {
            if (x == fa) {
                if (alpha >= 256)
                    for (; x < fb; x++) row[x] = c;
                else
                    for (; x < fb; x++) row[x] = blend(row[x], c, alpha);
                if (x >= xb) break;
            }
            float u = (x + 0.5f - cx) * ia, d2 = u * u + v2;
            if (d2 > outr) continue;
            if (d2 < in) {
                row[x] = alpha >= 256 ? c : blend(row[x], c, alpha);
                continue;
            }
            float d = sqrtf(d2), cv = 0.5f - (d - 1) * m;
            if (cv <= 0) continue;
            if (cv > 1) cv = 1;
            row[x] = blend(row[x], c, (int)(cv * alpha));
        }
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
    const float out2 = (hw + 0.5f) * (hw + 0.5f),
                in2 = hw >= 0.5f ? (hw - 0.5f) * (hw - 0.5f) : -1; /* (inside in2: all of it) */
    const float il2 = l2 > 0 ? 1 / l2 : 0, reach = (hw + 0.5f) * sqrtf(l2);
    for (int y = by0; y < by1; y++) {
        float py = y + 0.5f - y0;
        /* (this row's pixels near the line through the two ends: the rest are farther still from the segment) */
        int xa = bx0, xb = bx1;
        if (fabsf(dy) > 1e-4f) {
            float u0 = (py * dx - reach) / dy + x0 - 0.5f, u1 = (py * dx + reach) / dy + x0 - 0.5f;
            if (u0 > u1) {
                float tmp = u0;
                u0 = u1;
                u1 = tmp;
            }
            if (u0 - 1 > xa) xa = (int)floorf(u0 - 1);
            if (u1 + 2 < xb) xb = (int)ceilf(u1 + 2);
        } else if (fabsf(py * dx) > reach + 1)
            continue;
        for (int x = xa; x < xb; x++) {
            float px = x + 0.5f - x0;
            float t = (px * dx + py * dy) * il2;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            float ex = px - t * dx, ey = py - t * dy, e2 = ex * ex + ey * ey;
            if (e2 > out2) continue;
            if (e2 <= in2) {
                out[y * W + x] = alpha >= 256 ? c : blend(out[y * W + x], c, alpha);
                continue;
            }
            float cv = hw + 0.5f - sqrtf(e2);
            if (cv > 1) cv = 1;
            out[y * W + x] = blend(out[y * W + x], c, (int)(cv * alpha));
        }
    }
}

#include "lagoon.c"
#include "swimmers.c"
#include "life.c"

/* ------------------------------------------------------------------ the frame's list */
typedef struct {
    int type, kind;
    float x, y, s, d, p, e;
    uint32_t rgb;
    int haze;
    float tilt;
} Item;
static Item it[MAXI];
static int ni;
static int box[MAXI][4], nbox;
#define CELL 32
#define NCELL (W / CELL)  /* (25: a row's cells fit a word) */
static uint32_t cells[H]; /* this frame's: which cells of each row to put back and show */
#ifdef AQ_BAND_ROWS
static uint32_t band[W * AQ_BAND_ROWS]; /* (the frame put together a band at a time: see aq_frame) */
#endif
#include "water.c"

void aq_clear(void) { ni = 0; }
void aq_light(int l) { light = l; }
/* type 0 fish (kind, x, y, size, dir, phase, puff), 1 plant (kind, x, y, height, -, phase, -, rgb),
   2 crab (x, y, size, -, phase, claw), 3 bubble (x, y, radius), 4 food (x, y, size, rgb); haze 0..256 */
void aq_item(int type, int kind, float x, float y, float s, float d, float p, float e, uint32_t rgb, int hz) {
    if (ni >= MAXI) return;
    Item *a = &it[ni++];
    a->type = type;
    a->kind = kind;
    a->x = x;
    a->y = y;
    a->s = s;
    a->d = d;
    a->p = p;
    a->e = e;
    a->rgb = rgb;
    a->haze = hz;
    a->tilt = 0;
}

void aq_swim(int kind, float x, float y, float size, float dir, float phase, float puff, int hz, float vy) {
    if (ni >= MAXI) return;
    aq_item(0, kind, x, y, size, dir, phase, puff, 0, hz);
    it[ni - 1].tilt = fminf(.38f, fmaxf(-.38f, vy * .013f));
}

static void extent(const Item *a, int *b) {
    float r;
    switch (a->type) {
    case 0: {
        /* UV bounds plus the pitch and tail sweep, in body units. */
        static const float sx[] = {1.83f, 1.67f, 2.08f, 2.02f, 2.60f, 2.01f, 1.89f};
        static const float sy[] = {1.24f, .99f, 2.11f, 1.74f, 2.21f, 1.18f, 1.28f};
        int k = a->kind;
        float inflate = k == 5 && a->e > 0 ? .54f : 0;
        float dx = a->s * (sx[k] + inflate) + 3, dy = a->s * (sy[k] + inflate) + 3;
        b[0] = floorf(a->x - dx);
        b[2] = ceilf(a->x + dx);
        b[1] = floorf(a->y - dy);
        b[3] = ceilf(a->y + dy);
        r = 0;
        break;
    }
    case 1:
        r = a->s + 14;
        break;
    case 2:
        r = a->s * 2.75f + 3;
        break;
    case 3:
        r = a->s + 3;
        break;
    default:
        r = a->s + 3;
    }
    if (a->type == 1) { /* (the ribbon blades lean and sway) */
        float wx = a->kind == 0 ? a->s * 0.39f + 18 : a->s * 0.75f + 10;
        b[0] = (int)(a->x - wx);
        b[2] = (int)(a->x + wx);
        b[1] = (int)(a->y - a->s - 10);
        b[3] = (int)(a->y + 6);
    } else if (a->type != 0) {
        b[0] = (int)floorf(a->x - r);
        b[1] = (int)floorf(a->y - r);
        b[2] = (int)ceilf(a->x + r);
        b[3] = (int)ceilf(a->y + r);
    }
    if (b[0] < 0) b[0] = 0;
    if (b[1] < 0) b[1] = 0;
    if (b[2] > W) b[2] = W;
    if (b[3] > H) b[3] = H;
}

static void put_back(int y0, int y1) { /* the cells of rows y0..y1-1, the background in out */
    for (int y = y0; y < y1; y++)
        for (uint32_t m = cells[y]; m;) {
            int a = __builtin_ctz(m), b = a;
            while (b < NCELL && (m >> b & 1)) b++;
            memcpy(out + y * W + a * CELL, bg + y * W + a * CELL, (size_t)(b - a) * CELL * 4);
            m &= ~(b - a >= 32 ? ~0u : ((1u << (b - a)) - 1) << a);
        }
}
static void draw_items(int nb[][4], float t, int y0,
                       int y1) { /* the frame's things that reach rows y0..y1-1, in order */
    shimmer(t, y0, y1);
    shadows(y0, y1);
    particles(t, y0, y1);
    for (int i = 0; i < ni; i++) {
        if (nb[i][1] >= y1 || nb[i][3] <= y0) continue;
        Item *a = &it[i];
        haze = a->haze;
        if (a->type == 0)
            fish(a->kind, a->x, a->y, a->s, a->d, a->p, a->e, a->tilt, t);
        else if (a->type == 1)
            plant(a->kind, a->x, a->y, a->s, t, a->p, a->rgb);
        else if (a->type == 2)
            crab(a->x, a->y, a->s, a->p, a->e);
        else if (a->type == 3)
            bubble(a->x, a->y, a->s);
        else
            ell(a->x, a->y, a->s, a->s * 0.7f, a->rgb, 256);
    }
    haze = 0;
    protect_panel(10, 9, clock_width, 58, 12, y0, y1);
    protect_panel(446, 10, 344, card_height, 10, y0, y1);
}
static void show(int y0, int y1) { /* the cells of rows y0..y1-1, to the screen; done with */
    for (int y = y0; y < y1; y++) {
        for (uint32_t m = cells[y]; m;) {
            int a = __builtin_ctz(m), b = a;
            while (b < NCELL && (m >> b & 1)) b++;
            fb_row(y, a * CELL, out + y * W + a * CELL, (b - a) * CELL);
            m &= ~(b - a >= 32 ? ~0u : ((1u << (b - a)) - 1) << a);
        }
        cells[y] = 0;
    }
}

void aq_frame(float t) {
    if (wave[256] == 0)
        for (int i = 0; i < 1024; i++) wave[i] = sinf(i * .00613592315f);
    for (int y = 0; y < 76; y++) cells[y] |= 0x007fffc0;
    for (int y = 382; y < H; y++) cells[y] |= 0x003ffffc;
    /* Include the previous locations of the slow drifting particles. */
    for (int i = 0; i < 103; i++) {
        float s = (i * 71 % 103) / 103.f;
        int y = (int)(424 - fmodf(i * 41.57f + t * (2 + s * 4), 362));
        int cell = (68 + (i * 131 % 662)) / CELL;
        for (int j = y - 4; j <= y + 4; j++) cells[j] |= 7u << (cell - 1);
    }
    int nb[MAXI][4], u[2 * MAXI][4], nu = 0;
    for (int i = 0; i < ni; i++) extent(&it[i], nb[i]);
    /* the boxes to redraw: each item's this frame and last (the same item, nearly the same place: one box
       round both), and last frame's items that are gone */
    for (int i = 0; i < ni || i < nbox; i++) {
        int *b = u[nu++];
        if (i < ni && i < nbox) {
            b[0] = nb[i][0] < box[i][0] ? nb[i][0] : box[i][0];
            b[1] = nb[i][1] < box[i][1] ? nb[i][1] : box[i][1];
            b[2] = nb[i][2] > box[i][2] ? nb[i][2] : box[i][2];
            b[3] = nb[i][3] > box[i][3] ? nb[i][3] : box[i][3];
            if ((b[2] - b[0]) * (b[3] - b[1]) >
                (nb[i][2] - nb[i][0]) * (nb[i][3] - nb[i][1]) + (box[i][2] - box[i][0]) * (box[i][3] - box[i][1])) {
                memcpy(b, nb[i], sizeof nb[i]);
                memcpy(u[nu++], box[i], sizeof box[i]); /* (far apart: two boxes) */
            }
        } else
            memcpy(b, i < ni ? nb[i] : box[i], sizeof nb[0]);
    }
    /* the boxes merged, in cells of 32 px a row: each piece put back (and shown, below) once, however many boxes
       overlap it (a school of fish, the bubbles' column, the kelp) */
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
        out = (uint32_t *)((uintptr_t)band - (uintptr_t)y0 * W * 4); /* (out's rows y0..y1-1: the band) */
        CY0 = y0;
        CY1 = y1;
        put_back(y0, y1);
        draw_items(nb, t, y0, y1);
        show(y0, y1);
    }
    CY0 = 0;
    CY1 = H;
#else
    put_back(0, H);
    draw_items(nb, t, 0, H);
    show(0, H);
#endif
    memcpy(box, nb, sizeof(int) * 4 * (size_t)ni);
    nbox = ni;
}
void aq_forget(void) { nbox = 0; }
