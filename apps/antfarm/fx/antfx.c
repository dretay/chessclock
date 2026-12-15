/*
 * antfx: Ant farm's drawing, in C (loaded by antfarm.py with ctypes).
 *
 * The background is the farm without its ants: the sand (with every tunnel dug so far), the sky and
 * the mound above it, the frame. Both apps share the terrain and insect rendering here. A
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
static uint8_t *cut;    /* depth of the deepest excavation stamp at each pixel */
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
    cut = malloc(W*H);
    return bg && out && ov && ova && cut ? 0 : -1;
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
    cut = malloc(W*H);
    return bg && out && ov && ova && cut ? 0 : -1;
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

/* Fixed, world-space detail. A separate generator keeps drawing independent of
   the colony's random choices. The tile is sampled at several scales. */
static uint32_t state;
static float random01(void) {
    state = state * 1664525u + 1013904223u;
    return (state >> 8) * (1.0f / 16777216);
}
static int8_t tile[64][64];
static inline float lerp(float a, float b, float t) {
    return a + t * (b - a);
}
static inline float sat(float v) {
    return v < 0 ? 0 : v > 1 ? 1 : v;
}
static inline float smooth(float t) {
    return t * t * (3 - 2 * t);
}
static inline float noise(float x, float y) {
    int i = (int)floorf(x), j = (int)floorf(y);
    float u = smooth(x - i), v = smooth(y - j);
    int8_t *a = tile[j & 63], *b = tile[(j + 1) & 63];
    return lerp(lerp(a[i & 63], a[(i + 1) & 63], u), lerp(b[i & 63], b[(i + 1) & 63], u), v) / 128;
}
static inline float grit(int x, int y) {
    uint32_t a = (uint32_t)x * 0x9e3779b9u + (uint32_t)y * 0x8da6b343u;
    a ^= a >> 16;
    a *= 0x7feb352du;
    a ^= a >> 15;
    return (a >> 24) / 127.5f - 1;
}
static inline int byte(int n) {
    return n < 0 ? 0 : n > 255 ? 255 : n;
}
static inline uint32_t tone(uint32_t c, float l) {
    return (byte((int)(c >> 16) + l) << 16) | (byte((int)(c >> 8 & 255) + l * .91f) << 8) |
           byte((int)(c & 255) + l * .78f);
}
static inline uint32_t blend(uint32_t a, uint32_t b, float t) {
    return mix(a, b, (int)(256 * sat(t)));
}

static int night, sx0, sy0, sx1 = W, sy1 = H;
static uint32_t tunnel, rim;
void afx_sand(int x0, int y0, int x1, int y1) {
    sx0 = x0;
    sy0 = y0;
    sx1 = x1;
    sy1 = y1;
}

/* ------------------------------------------------------------------ drawing primitives */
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

static float feelers;
void afx_ants_clear(void) {
    na = 0;
    feelers += .18f;
    if (feelers > 6.283185f) feelers -= 6.283185f;
}

/* A thing drawn this frame: where (its middle), heading (radians, 0 = right, y down), phase, size, what
   it carries and that's colour, and kind:
     -1 the guard (a broad head), 0 a worker, 1 the queen (bigger, a long body, a crown): phase is the
        legs' (a step each 2 pi), size 1 is 15 px long; carry 0 nothing, 1 a load of sand, 2 food,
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

/* Independent streaks, starting at a new x each time they reach the ground. */
void afx_rain(double now) {
    for (int i = 0; i < 64; i++) {
        float size = .86f + .27f * grit(i, 31);
        double fall = now * (2.9 * size) + grit(i, 14) + 1;
        int cycle = (int)fall;
        float y = (float)(fall - cycle) * (sy0 - 5) - 4;
        float x = (grit(i, cycle) + 1) * W * .5f;
        afx_ant(x + .19f * y - 8, y, 0, 0, size, 0, 0, 11);
    }
}

/* The last thing added: its job's colour on its body (tint, or the queen’s crown colour), how pale it is
   (0..1: a new ant is pale, and darkens over its first hours), and top: drawn over the words in the sky
   (afx_overlay), not behind them (the ant that's ringed, and its ring). */
void afx_style(uint32_t tint, float pale, int top) {
    if (!na) return;
    ants[na - 1].tint = tint; ants[na - 1].pale = pale < 0 ? 0 : pale > 1 ? 1 : pale; ants[na - 1].top = !!top;
}

/* Stones are irregular domes. Perturb both the outline and the lighting,
   keeping mineral seams in the local coordinates of the stone. */
static void stone(int cx, int cy, float rx, float ry, float tilt, uint32_t base) {
    int w = (int)(1.18f * rx + 3), h = (int)(1.18f * ry + fabsf(tilt) * w + 3);
    float seed = 60 * random01();
    for (int y = cy - h; y <= cy + h; y++)
        for (int x = cx - w; x <= cx + w; x++) {
            if (x < sx0 || x >= sx1 || y < sy0 || y >= sy1) continue;
            float u = (x - cx) / rx, v = (y - cy + tilt * (x - cx)) / ry;
            float coarse = noise(seed + u * 2, v * 2), chips = noise(x * .27f, y * .31f);
            float d = 1 - u * u - v * v + .17f * coarse + .075f * chips;
            float dist = d * ry * .5f;
            if (dist < -2.6f) continue;
            uint32_t *p = &out[y * W + x];
            *p = blend(*p, 0x24130d, sat(.36f + .12f * v + .08f * u) * sat(.88f + dist * .38f));
            if (dist < -.5f) continue;
            float vein = fabsf((v + .28f * u + .08f * coarse + .045f * chips) * ry);
            float light = 46 * sqrtf(fmaxf(d, 0)) - 22 * u - 44 * v - 31 + 14 * coarse + 10 * chips + 12 * grit(x, y);
            if (rx > 7) light += 39 * sat(1.3f - vein) + 12 * sat(1 - fabsf(vein - 2));
            *p = blend(*p, tone(base, light), .5f + dist);
        }
}

/* Each branch gradually bends down under gravity. The dark side disappears
   into the earth before the fine tip does. */
static void root(float x, float y, float dx, float width, int count, int level, const int *clip) {
    for (int i = 0; i < count && y < sy1; i++) {
        float t = 1 - (float)i / count;
        dx = dx * .9f + (random01() - .5f) * .84f;
        float nx = x + dx * 4, ny = y + 2 + 3 * random01(), w = width * t + .28f;
        float l = 32 * noise(x * .058f, y * .13f);
        alpha = (int)(172 * sat(t * 3));
        line(x + .55f, y + .9f, nx + .55f, ny + .9f, w + 1.2f, 0x301708, clip);
        line(x, y, nx, ny, w, tone(0xb08352, l), clip);
        line(x - .2f * w, y, nx - .2f * w, ny, w * .38f, tone(0xf4d49a, l), clip);
        if (level && i > 0 && random01() < .17f)
            root(x, y, dx + (random01() > .5f ? 1.35f : -1.35f), w * .46f, 3 + (int)(count * t * .42f), level - 1,
                 clip);
        x = nx;
        y = ny;
    }
    alpha = 256;
}

void afx_soil(uint32_t seed, int rock_x, int rock_y, int part) {
    night = part == 2;
    uint32_t sky_light = night ? 0x102241 : 0x562039;
    int shade = night ? 114 : part == 1 ? 67 : 0;
    tunnel = mix(0xb47c4d, sky_light, shade * 3 / 4);
    rim = mix(0xe29e60, sky_light, shade);
    state = seed;
    for (int j = 0; j < 64; j++)
        for (int i = 0; i < 64; i++) tile[j][i] = (int)(random01() * 256) - 128;
    memset(cut, 0, W * H);
    const int clip[4] = {sx0, sy0, sx1, sy1};
    static const struct {
        float depth;
        uint32_t color;
    } layers[] = {{0, 0x382114},   {16, 0x664127},  {40, 0x925533},  {72, 0xc78b52},  {102, 0xdba864},
                  {120, 0xbc7742}, {171, 0xb3683b}, {182, 0xc28047}, {222, 0xce935a}, {259, 0xb47949},
                  {273, 0xac683d}, {303, 0xa7663b}, {358, 0x77432e}, {500, 0x593621}};
    for (int y = sy0; y < sy1; y++)
        for (int x = sx0; x < sx1; x++) {
            float z = y - sy0, sand = grit(x, y), clod = noise(.36f * x, .39f * y);
            float patch = noise(x * .052f, y * .072f), loam = noise(.013f * x, .023f * y);
            float depth =
                z + (17 * noise(x * .007f, z * .009f) + 9 * loam + 5 * patch + 2 * clod + sand) * sat(.3f + z * .018f);
            size_t i = 1;
            while (i + 1 < sizeof layers / sizeof layers[0] && layers[i].depth < depth) i++;
            float frac = (depth - layers[i - 1].depth) / (layers[i].depth - layers[i - 1].depth);
            uint32_t c = blend(layers[i - 1].color, layers[i].color, smooth(sat(frac)));
            float seam = noise(.023f * x, .29f * depth);
            float grain = 14 * sand + 14 * clod + 11 * patch + 12 * loam + 6 * seam;
            grain += 39 * sat(5 * (clod + sand * .45f - .89f)) - 35 * sat(5 * (-clod - sand * .45f - .78f));
            grain -= 22 * sat(1 - z / 8) + 34 * (x / 400.f - 1) * (x / 400.f - 1) + 25 * smooth(sat((z - 275) / 71));
            out[y * W + x] = tone(c, grain);
        }
    /* Coarse sand, pockets of gravel, and broken shale. */
    static const uint32_t minerals[] = {0x917057, 0xc59665, 0x654431, 0xd8b68a, 0x8a7967, 0x9f613c};
    for (int i = 0; i < 2150; i++) {
        int x = (int)(W * random01()), y = sy0 + (int)((sy1 - sy0) * random01());
        float f = random01(), r = .46f + .94f * f;
        if (i < 155) r = 1.6f + f * f * 6;
        if (i < 9) r = 6 + f * 9;
        if (i < 155 && noise(x * .016f, y * .022f) < -.18f) continue;
        float ry = r * (.42f + .52f * random01()), tilt = random01() * .74f - .37f;
        stone(x, y, r, ry, tilt, minerals[(int)(random01() * 6)]);
    }
    if (rock_y >= sy0) stone(rock_x, rock_y, 34, 18, .18f, 0x786e62);
    for (int i = 0; i < 34; i++) {
        float f = random01(), x = random01() * W;
        root(x, sy0 - 2, random01() * 2 - 1, .55f + f * f * 2.5f, 4 + (int)(f * f * f * 32), 2, clip);
    }
    for (int y = sy0; y < sy1; y++)
        for (int x = sx0; x < sx1; x++) {
            uint32_t c = out[y * W + x];
            bg[y * W + x] = mix(c, sky_light, shade);
        }
}

/* Union of excavation stamps, in eighth-pixels. Re-light the exposed
   wall whenever a deeper cut replaces it, even if the new floor is lighter. */
void afx_carve(float x, float y, float r, int to_screen) {
    r += 2.6f; /* the lip outside the walking surface */
    int x0 = fmaxf(sx0, floorf(x - r - 3)), x1 = fminf(sx1, ceilf(x + r + 3));
    int y0 = fmaxf(sy0, floorf(y - r - 3)), y1 = fminf(sy1, ceilf(y + r + 3));
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
            float dx = xx + .5f - x, dy = yy + .5f - y, d = sqrtf(dx * dx + dy * dy);
            if (d > r + 3) continue;
            float sand = grit(xx, yy), bump = noise(xx * .26f, yy * .26f);
            float depth = r - d + .95f * bump + .55f * sand + 1.15f * noise(xx * .08f, yy * .08f);
            int p = yy * W + xx, level = byte((int)(8 * (depth + 1)));
            if (!level || cut[p] >= level) continue;
            float up = (dy + .38f * dx) / r;
            float wall = sat(1 - depth * .15f), back = smooth(sat((depth - .4f) * .14f));
            float lit = wall * sat(.25f + up * 1.25f);
            uint32_t c = blend(night ? 0x1e1821 : 0x35190e, tunnel, back);
            c = blend(c, rim, lit);
            float detail = 9 * sand + 10 * bump + 9 * noise(xx * .085f, yy * .09f);
            /* Light from the entrance and reflected light at the base of a chamber. */
            detail += back * (18 * sat(1 - (yy - sy0) / 53.f) + 18 * up - 16 * sat((depth - 9) / 13));
            c = tone(c, detail + wall * (15 * sand - 13 + 37 * lit));
            float prev = cut[p] / 12.f;
            cut[p] = level;
            bg[p] = level >= 12 ? c : blend(bg[p], c, (level / 12.f - prev) / (1 - prev));
        }
    if (to_screen && x1 > x0 && y1 > y0) afx_show(x0, y0, x1 - x0, y1 - y0);
}

/* The landscape uses the existing work surface as scratch between frames.
   Draw the distant layers first, then the growing mound and foreground. */
static uint32_t ambient(uint32_t color, int part, int rain) {
    if (part == 2) return mix(mix(color, 0x0a1527, 181), 0x295981, 35);
    if (part == 1) return mix(color, 0x382338, 134);
    return rain ? mix(color, 0x263848, 85) : color;
}

static void meadow(int part, int rain, const float *mound, int cell) {
    const int clip[4] = {0, 0, W, sy0};
    static const uint32_t greens[] = {0x35461b, 0x708421, 0x8ba932, 0xabc83a, 0x536a1d, 0xe3cb68};
    for (int i = 0; i < 165; i++) {
        float x = random01() * W, height = 6 + random01() * 16;
        int buried = mound[(int)x / cell] > 1;
        int flower = i % 11 == 0;
        if (flower) {
            float lean = 16 * random01() - 8, y = sy0 - height - 7 - random01() * 19;
            float tx = x + lean;
            uint32_t petal = ambient(i % 3 ? 0xfffaf0 : 0xffbc26, part, rain);
            if (!buried) {
                line(x, sy0, tx, y, 1.2f, ambient(0x6a8126, part, rain), clip);
                for (int j = -1; j <= 1; j += 2)
                    ellipse((x + tx) * .5f + 3 * j, (sy0 + y) * .5f + j * 3, 4.9f, 1.5f, -j * .65f,
                            ambient(j < 0 ? 0x739329 : 0x93b131, part, rain), clip);
                for (int j = 0; j < 9; j++) {
                    float a = j * .69813f;
                    ellipse(tx + cosf(a) * 3, y + sinf(a) * 2, 2.6f, 1, a, petal, clip);
                }
                ellipse(tx, y, 2.4f, 1.9f, 0, ambient(0xcd7415, part, rain), clip);
                ellipse(tx - .2f, y - .5f, 2, 1, 0, ambient(0xffce36, part, rain), clip);
            }
        }
        for (int j = 0; j < 7; j++) {
            float h = height * (.35f + .8f * random01()), dx = (random01() - .48f) * h;
            float bx = x + random01() * 7 - 3, by = sy0 + 1;
            uint32_t color = ambient(greens[(int)(random01() * 6)], part, rain);
            if (buried) continue;
            for (int k = 1; k <= 4; k++) {
                float t = k * .25f, nx = x + dx * t * t, ny = sy0 - h * (1.5f * t - .5f * t * t);
                line(bx, by, nx, ny, 2.6f - 2 * t, blend(color, 0x19210c, .68f * (1 - t)), clip);
                bx = nx;
                by = ny;
            }
        }
    }
}

void afx_sky(uint32_t seed, int part, int rain, float sx, float sy, float mx, float my, float lit, int right,
             const float *mound, int cell) {
    static const uint32_t sky[][2] = {{0x408cbe, 0xfff1cb}, {0x504576, 0xffab57}, {0x08112c, 0x466893}};
    static const uint32_t hills[][3] = {
        {0x83a4a6, 0x4b8080, 0x395f42}, {0xbb6964, 0x73445a, 0x362c44}, {0x30496b, 0x1f3355, 0x0f1e36}};
    state = seed ^ 0xcb50e5u;
    float ridge[3][W];
    for (int j = 0; j < 3; j++)
        for (int x = 0; x < W; x++) {
            float h = 25 - 8 * j + 9 * noise(x * .008f, 19 * j) + 4 * noise(x * .032f, 13 * j);
            ridge[j][x] = sy0 - h - (1 + j) * noise(.23f * x, 7 * j) - j * grit(x, j);
        }
    for (int y = 0; y < sy0; y++)
        for (int x = 0; x < W; x++) {
            float t = (float)y / sy0;
            uint32_t c = blend(sky[part][0], sky[part][1], t);
            float haze =
                noise(x * .013f, y * .065f) + .47f * noise(x * .037f, y * .18f) + .21f * noise(x * .12f, y * .4f);
            if (rain) {
                c = tone(blend(0x435467, 0xd1d8db, t), 22 * haze);
                if (part != 0) c = mix(c, 0x0d1526, 179);
            } else {
                float dx = x - sx, dy = y - sy, ds = dx * dx + dy * dy;
                float u = x - mx, v = y - my, dm = u * u + v * v;
                if (part == 2) {
                    if (grit(x, y) > .996f && y < 55) c = blend(c, 0xf7faff, .62f + .32f * grit(y, x));
                    c = blend(c, 0xc0defd, lit * .42f / (1 + dm * .0025f));
                } else {
                    c = blend(c, 0xffe1a0, .72f / (1 + ds * .00023f));
                    c = blend(c, 0xfff6cc, 1.15f / (1 + ds * .0011f));
                }
                if (dm < 111) {
                    float chord = sqrtf(fmaxf(0, 100 - v * v));
                    float phase = sat((right ? u : -u) + (2 * lit - 1) * chord + .5f);
                    uint32_t shadow = part == 2 ? 0x252c46 : c;
                    uint32_t moon = tone(0xfff8dc, noise(u * .3f, v * .3f) * 16 - 10);
                    c = blend(c, blend(shadow, moon, phase), sat(10.5f - sqrtf(dm)) * (part == 0 ? .53f : 1));
                }
                if (ds < 157) c = blend(c, sy > 60 ? 0xffdc75 : 0xfffef0, 12.5f - sqrtf(ds));
                c = blend(c,
                          part == 0   ? 0xfffdf6
                          : part == 1 ? 0xffad94
                                      : 0x8093ad,
                          sat((haze - .28f) * 1.13f) * (part == 2 ? .16f : .69f));
            }
            for (int j = 0; j < 3; j++) {
                float d = y - ridge[j][x];
                if (d < -1) continue;
                uint32_t col =
                    tone(hills[part][j], (part == 2 ? .4f : 1) * (haze * 8 + 14 * noise(x * .15f, y * .16f)));
                c = blend(c, col, sat(.5f + d * .57f) * (.94f - .32f * sat(d / 18)));
            }
            out[y * W + x] = c;
        }
    meadow(part, rain, mound, cell);
    for (int x = 0; x < W; x++) {
        float h = fminf(sy0 - 16, lerp(mound[x / cell], mound[x / cell + 1], (float)(x % cell) / cell));
        /* A low band of sunlit litter separates passing ants from the grass. */
        float top = sy0 - 1.2f - h - .78f * grit(x, 0) - noise(x * .25f, 0);
        for (int y = (int)top - 11; y < top; y++) {
            float t = sat(1 - (top - y) * .092f);
            uint32_t litter = ambient(tone(0xf4d580, 21 * noise(x * .34f, y * .46f) + 19 * grit(x, y)), part, rain);
            out[y * W + x] = blend(out[y * W + x], litter, t * .88f);
        }
        for (int y = (int)top; y < sy0; y++) {
            float d = y - top;
            uint32_t color = blend(0xe6b574, 0x422517, d * .18f);
            out[y * W + x] = ambient(tone(color, 32 * grit(x, y) + 19 * noise(x * .36f, y * .4f)), part, rain);
        }
    }
    memcpy(bg, out, W * sy0 * sizeof(*bg));
}

/* A small ellipsoid. Project its surface normal into screen space so the
   reflection of the light stays put when the insect turns. */
static void shell(float cx, float cy, float a, float b, float angle, uint32_t base, int plates, const int *clip) {
    float c = cosf(angle), s = sinf(angle), r = fmaxf(a, b) + 1;
    int x0 = fmaxf(clip[0], floorf(cx - r)), x1 = fminf(clip[2], ceilf(cx + r));
    int y0 = fmaxf(clip[1], floorf(cy - r)), y1 = fminf(clip[3], ceilf(cy + r));
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            float dx = x + .5f - cx, dy = y + .5f - cy;
            float u = (dx * c + dy * s) / a, v = (dy * c - dx * s) / b, d = u * u + v * v;
            float cov = sat(.5f + (1 - sqrtf(d)) * b);
            if (!cov) continue;
            float z = sqrtf(sat(1 - d)), nx = u * c - v * s, ny = u * s + v * c;
            float diffuse = sat(z * .86f - .5f * ny - .27f * nx);
            float shine = sat(z * .83f - .47f * ny - .28f * nx);
            shine *= shine;
            shine *= shine;
            shine *= shine;
            float border = sat(1.32f - 2.3f * z);
            float band = 0;
            if (plates) {
                float t = (u - .19f * z) * plates + .44f;
                band = sat(1 - 4 * fabsf(t - floorf(t) - .5f));
            }
            uint32_t color = blend(0x110a09, base, sat(diffuse * 1.12f) * (1 - .44f * band));
            color = blend(color, night ? 0xd0e4ff : 0xffefd7, shine * shine * (.73f - .41f * band));
            color = blend(color, night ? 0xacc1d9 : 0xffcc86, border * sat(.32f - .54f * ny - .21f * nx));
            out[y * W + x] = blend(out[y * W + x], color, cov);
        }
}

/* Food colours are also kept in older farm saves. */
static void draw_food(float x, float y, float k, float angle, uint32_t color, const int *clip) {
    if (color == 0xfafaf4) { /* sugar, with a bright crystal face */
        line(x - k, y + k, x + k, y - k, 3 * k, 0xc8d7dc, clip);
        line(x - k, y, x + k, y - 2 * k, k, color, clip);
    } else if (color == 0xdc463c) { /* apple flesh and peel */
        shell(x, y, 3 * k, 2 * k, angle, color, 0, clip);
        ellipse(x, y - k, 2.6f * k, 1.3f * k, angle, 0xffdeb1, clip);
    } else if (color == 0xc4a05c) {
        shell(x, y, 3.4f * k, 1.8f * k, angle, color, 0, clip);
        float dx = cosf(angle) * 2 * k, dy = sinf(angle) * 2 * k;
        line(x - dx, y - dy, x + dx, y + dy, k, 0x86613a, clip);
    } else if (color == 0xe6283c) { /* strawberry, with its seeds */
        shell(x, y, 2.8f * k, 2.3f * k, angle, color, 0, clip);
        ellipse(x - 0.8f * k, y - 0.6f * k, 0.4f * k, 0.3f * k, 0, 0xffe68c, clip);
        ellipse(x + 0.9f * k, y + 0.4f * k, 0.4f * k, 0.3f * k, 0, 0xffe68c, clip);
    } else {
        shell(x, y, 2.6f * k, 1.9f * k, angle, color, 0, clip);
        ellipse(x + k, y - k, 1.2f * k, k, angle, 0xeccc91, clip);
    }
}

/* The surface objects are part of the static strip. */
void afx_surface(float x, float y, float r, uint32_t color, int door) {
    int clip[4] = {0, 0, W, sy0};
    if (door) {
        ellipse(x, y - 1, 8, 3, 0, 0x29160f, clip);
        if (door == 2) {
            ellipse(x, y - 1, 7, 3, 0, night ? 0x835c43 : 0xad7343, clip);
            for (int i = 0; i < 12; i++)
                ellipse(x + 5 * grit(i, 1), y - 2 + grit(i, 2), 1, .8f, 0, night ? 0x9a7755 : 0xdba66d, clip);
        }
    } else {
        alpha = 145;
        ellipse(x, y - 1, r + 1, 2.7f, 0, 0x24150d, clip);
        alpha = 256;
        draw_food(x, y - r * .52f, r / 2.8f, -.22f, color, clip);
        if (color == 0xe6283c) {
            for (int j = -1; j <= 1; j++)
                ellipse(x + j * r * .33f, y - r * 1.28f, r * .44f, 1.55f, j * .48f, 0x517229, clip);
        }
    }
    int left = fmaxf(0, x - 2 * r - 4), w = fminf(W, ceilf(x + 2 * r + 4)) - left;
    for (int j = fmaxf(0, y - 2 * r - 3); j < sy0 && w > 0; j++)
        memcpy(bg + j * W + left, out + j * W + left, (size_t)w * 4);
}

static void draw_thing(const Ant *a, const int *clip) {      /* not an ant: kind 2 and up */
    float k = a->size;
    switch (a->kind) {
    case 2: shell(a->x, a->y, 2.4f * k, 1.6f * k, a->ang, 0xfff5e2, 0, clip); ellipse(a->x - 0.6f, a->y - 0.5f, 0.9f * k, 0.5f * k, a->ang, 0xffffff, clip); break;
    case 3: {
        float c = cosf(a->ang), s = sinf(a->ang);
        for (int i = 0; i < 4; i++) { float f = (i - 1.5f) * 1.5f * k, l = (i == 0 || i == 3 ? 0.8f : 0) * k;
            shell(a->x + c * f - s * l, a->y + s * f + c * l, 1.9f * k, 1.9f * k, a->ang, i == 3 ? 0xe8d8b8 : 0xfff5dc, 0, clip); }
        break; }
    case 4: shell(a->x, a->y, 4.2f * k, 2.2f * k, a->ang, 0xe2bb80, 3, clip); ellipse(a->x - 0.8f, a->y - 0.6f, 2.4f * k, 1.0f * k, a->ang, 0xdcc49a, clip); break;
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
        alpha = 155;
        ring(a->x, a->y, r, 2.7f, 0x2a1a08, clip);
        alpha = 240;
        ring(a->x, a->y, r, 1.4f, a->carry_rgb ? a->carry_rgb : 0xffc850, clip);
        alpha = 256;
        break; }
    case 9:
        alpha = (int)(170 * a->phase);
        ellipse(a->x, a->y, 1.25f, 1.25f, 0, night ? 0xbfe8ff : 0xfff2a0, clip);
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
    case 11:
        alpha = (int)(75 + 92*k);
        line(a->x, a->y, a->x + 1.3f*k, a->y + 7*k, k, 0xdceffa, clip);
        alpha = 256;
        break;
    case 12: {                                               /* a beetle: round and shiny, six legs */
        float c = cosf(a->ang), s = sinf(a->ang);
        for (int side = -1; side <= 1; side += 2) for (int i = 0; i < 3; i++) {
            float sw = sinf(a->phase + (i % 2 ? 3.14159f : 0) + (side > 0 ? 3.14159f : 0)) * 1.4f;
            float bx = (1.5f - i * 1.5f) * k, fx = ((1.5f - i * 1.5f) * 1.6f + sw) * k, fy = side * 7.5f * k;
            line(a->x + c * bx, a->y + s * bx, a->x + c * fx - s * fy, a->y + s * fx + c * fy, 1.1f * k, 0x101418, clip);
        }
        shell(a->x - c * k, a->y - s * k, 6.2f * k, 4.8f * k, a->ang, 0x16758a, 0, clip);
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

/* The local x axis runs from the petiole towards the mandibles. As workers
   reach daylight, see them in profile, with both sets of feet on the ground. */
static void draw_ant(const Ant *a, const int *clip) {
    if (a->kind >= 2) {
        draw_thing(a, clip);
        return;
    }
    int queen = a->kind == 1, guard = a->kind == -1;
    float k = a->size, c = cosf(a->ang), s = sinf(a->ang);
    float sideview = sat((sy0 + 1 - a->y) / 5) * sat((fabsf(c) - .4f) * 2);
    float down = c < 0 ? -1 : 1;
    float roll = sideview * down;
    uint32_t leg = blend(0x1b0e09, 0xae7b48, a->pale);
    uint32_t chest = blend(queen ? 0x9e3721 : 0x67301b, 0xe5b776, a->pale);
    uint32_t gaster = blend(queen ? 0x792713 : a->tint ? a->tint : 0x382129, 0xebc891, a->pale);
    uint32_t head = blend(guard ? 0x81301d : 0x3c1912, 0xc18c52, a->pale);
    float rear = queen ? -6.35f : -4.9f, length = queen ? 5.45f : 3.05f;
    float breadth = queen ? 3.25f : 2.23f;
    float hw = guard ? 2.6f : 1.85f;
#define POS(u, v) a->x + k *(c * (u) - s * (v)), a->y + k *(s * (u) + c * (v))
    /* Offset the shadow onto the back wall or the ground under the feet. */
    alpha = 96;
    ellipse(a->x + 1.3f - c * k * 2.4f, a->y + 2.3f - s * k * 2.4f + sideview * 2, 7.8f * k, 2.55f * k, a->ang,
            0x1c0d09, clip);
    alpha = 256;
    float stride = sinf(a->phase), lift = cosf(a->phase);
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < 3; i++) {
            float hip = 1.45f - i * 1.1f, tripod = (i == 1 ? -side : side);
            float swing = stride * tripod, raised = sat(lift * tripod);
            float knee = hip + (1 - i) * .85f + swing * .64f;
            float reach = lerp(side * (3.25f - .35f * raised), -down * (.7f + .6f * raised), sideview);
            float foot = (1 - i) * 4.28f + swing * 1.36f - .25f;
            float ground = lerp(side * ((i == 1 ? 5.1f : 4.25f) - .65f * raised), down * (5 / k - raised), sideview);
            float ankle = foot + (i - 1) * .85f;
            line(POS(hip, 0), POS(knee, reach), .82f * k, leg, clip);
            line(POS(knee, reach), POS(ankle, ground * .94f), .64f * k, leg, clip);
            line(POS(ankle, ground * .94f), POS(foot, ground), .47f * k, leg, clip);
            line(POS(knee, reach), POS(lerp(knee, ankle, .42f), lerp(reach, ground, .37f)), .31f * k,
                 night ? 0xc3a084 : 0xca8147, clip);
        }
    /* Narrow waist and raised, overlapping thoracic segments. */
    line(POS(-3, -roll * .45f), POS(3, 0), k, leg, clip);
    shell(POS(rear, -roll * .62f), length * k, breadth * k, a->ang, gaster, queen ? 3 : 2, clip);
    shell(POS(-1.68f, -roll * .5f), .84f * k, .84f * k, a->ang, chest, 0, clip);
    shell(POS(.12f, 0), 1.48f * k, 1.23f * k, a->ang, chest, 0, clip);
    shell(POS(1.52f, -roll * .27f), 1.39f * k, (queen ? 1.79f : 1.47f) * k, a->ang, chest, 0, clip);
    shell(POS(4.55f, .1f * roll), (guard ? 2.25f : 1.94f) * k, hw * k, a->ang, head, 0, clip);
    for (int side = -1; side <= 1; side += 2) {
        float w = sinf(a->phase * .53f + side + feelers) * .56f;
        float ey = lerp(side * hw * .69f, -down * .31f, sideview);
        ellipse(POS(4.88f, ey), .65f * k, .53f * k, a->ang, 0x0b0706, clip);
        ellipse(POS(4.97f, ey - .18f), .21f * k, .21f * k, 0, 0xffde99, clip);
        float elbow = lerp(side * (2.46f + w), -down * (2.63f + w + side * .7f), sideview);
        float tip = lerp(side * (2.13f - w), -down * (1.48f - w + side * .89f), sideview);
        line(POS(5.54f, side * .67f), POS(6.89f, elbow), .54f * k, leg, clip);
        line(POS(6.89f, elbow), POS(9.4f + w, tip), .46f * k, leg, clip);
        float jaw = guard ? 7.96f : 7.07f;
        line(POS(5.79f, side * .88f), POS(jaw, side * .28f), .62f * k, leg, clip);
    }
    if (a->carry) {
        float px = a->x + c * 8.35f * k, py = a->y + s * 8.35f * k;
        if (a->carry == 3)
            shell(px, py, 2.4f * k, 1.6f * k, a->ang, a->carry_rgb, 0, clip);
        else if (a->carry == 2)
            draw_food(px, py, k, a->ang, a->carry_rgb, clip);
        else {
            shell(px, py, 2 * k, 1.75f * k, a->ang, a->carry_rgb, 0, clip);
            for (int i = 0; i < 7; i++)
                ellipse(px + 1.8f * k * grit(i, 0), py + 1.35f * k * grit(0, i), .68f * k, .54f * k, 0,
                        tone(a->carry_rgb, 45 * grit(i, 3)), clip);
        }
    }
    if (queen && a->tint) {
        float x = a->x + c * 4.55f * k, y = a->y + s * 4.55f * k - 3.8f * k;
        for (int i = -1; i <= 1; i++) {
            float tx = x + i * 2.23f * k, ty = y - (i ? 1.5f : 2.3f) * k;
            line(x + i * 1.51f * k, y, tx, ty, 1.41f * k, 0xf7ad21, clip);
            ellipse(tx, ty, .58f * k, .58f * k, 0, 0xffef90, clip);
        }
        line(x - 1.9f * k, y, x + 1.9f * k, y, 1.24f * k, a->tint, clip);
        ellipse(x, y, .61f * k, .61f * k, 0, 0xad2115, clip);
    }
#undef POS
}

static float reach(const Ant *a) {                            /* how far from its middle a thing can be drawn */
    float k = a->size;
    switch (a->kind) {
    case -1: case 0: return 12.0f * k + 3;                   /* (antennae, or what it carries, in front; legs at the sides) */
    case 1: return 15 * k + 3;                               /* (the long abdomen behind, the crown above) */
    case 8: return 1.08f*k + 4;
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
