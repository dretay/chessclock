/* Origami's tabletop and paper renderer. The timeline supplies the folds,
   original paper coordinates, layer order and finishing strokes.
 * The screen: XRGB8888, 800x480 (the Linux framebuffer; on a desktop a plain file). Built with OFX_PORT (the
 * C app, apps/origami/c/, on a microcontroller) there's no screen here: what changes goes to kp_row
 * (kit/kit_port.h), the platform's. The C app draws the desk and the panel straight into ofx_background().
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
#include "origamifx.h"
#ifdef KIDS_JPEG
#include "art.h"
#endif

#define W 800
#define H 480
#define MAXV 24  /* corners a polygon has */
#define MAXP 400 /* polygons */

static uint32_t *fb, *bg, *out;
static size_t fb_len;
static int fb_stride = W;
/* the screen upside down (the device's ROTATE, device.conf: Device settings > Display > Rotate screen): what's
   drawn goes out turned round, so the app draws as always. ofx_rotate(1) before drawing anything. */
static int rot;
void ofx_rotate(int on) { rot = !!on; }
#ifdef OFX_PORT
void kp_row(int y, int x, const uint32_t *s, int n); /* the platform's (kit/kit_port.h): n pixels of row y from x */
static void fb_row(int y, int x, const uint32_t *s, int n) {
    if (n > 0) kp_row(y, x, s, n);
}
#define FB_PUT(x, y, p)                                                                                                \
    do {                                                                                                               \
        uint32_t p_ = (p);                                                                                             \
        kp_row((y), (x), &p_, 1);                                                                                      \
    } while (0)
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
#endif
#ifdef OFX_PORT
int ofx_open(const char *fbdev) {
    (void)fbdev;
    (void)fb;
    (void)fb_len;
    (void)fb_stride;
    bg = calloc(W * H, 4);
    out = calloc(W * H, 4);
    return bg && out ? 0 : -1;
}
#else
int ofx_open(const char *fbdev) {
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
            fprintf(stderr, "origamifx: need %dx%d at 32 bpp\n", W, H);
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
uint32_t *ofx_background(void) { return bg; } /* (the desk and the panel: the C app draws into it) */

void ofx_blit(int x, int y, int w, int h, const uint8_t *rgb, int to_screen) {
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

void ofx_show(int x, int y, int w, int h) {
    if (w <= 0) {
        x = 0;
        y = 0;
        w = W;
        h = H;
    }
    for (int j = y; j < y + h && j < H; j++) fb_row(j, x, bg + j * W + x, w);
}

#ifdef KIT_ASSETS
#include "kit_port.h"
#endif
#ifdef ORIGAMI_ART
extern const uint8_t desk[], desk_end[];
__asm__(
#ifdef __APPLE__
    ".section __TEXT,__const\n.balign 4\n_desk:\n.incbin \"" ORIGAMI_ART "\"\n_desk_end:\n.text\n"
#else
    ".section .rodata.desk,\"a\"\n.balign 4\ndesk:\n.incbin \"" ORIGAMI_ART "\"\ndesk_end:\n.text\n"
#endif
);
#endif

#define SIDE 480
#define TEX 256
#define MASK 240
#define PAPER 0x01000000u
#define SUB 4
typedef struct {
    float x, y, z;
} Point;
typedef struct {
    float x, y, q, u, v;
} Vertex;
typedef struct {
    int n, layer;
    uint32_t front, back;
    Point v[MAXV];
    Vertex s[MAXV];
    float area, normal, high, low, bend;
    unsigned edges;
} Polygon;
static Polygon *pieces;
static int count;
static int8_t *grain;
static uint8_t *shadow, *temp;
static float cx, cy, scale;
static int proof, guide, opened;
static int8_t waves[32][32];
static int clip[4], last[4];
static float clamp(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
static int cap(int n) { return n < 0 ? 0 : n > 255 ? 255 : n; }
static uint32_t rgb(int r, int g, int b) { return (cap(r) << 16) | (cap(g) << 8) | cap(b); }
static uint32_t combine(uint32_t a, uint32_t b, int k) {
    unsigned v = 256 - k;
    return ((((a & 0xff00ff) * v + (b & 0xff00ff) * k) >> 8) & 0xff00ff) |
           ((((a & 0xff00) * v + (b & 0xff00) * k) >> 8) & 0xff00);
}
static uint32_t hash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    return x ^ (x >> 16);
}
static int noise(int x, int y) { return (int)(hash(x + y * 817u) & 255) - 128; }
static void fibres(void) {
    /* A periodic height/reflectance field for pressed mulberry paper.
       The same field stays attached to the original sheet throughout a fold. */
    for (int y = 0; y < TEX; y++)
        for (int x = 0; x < TEX; x++) {
            int a = noise(x, y), b = noise(x / 2, y / 2), c = noise(x / 6, y / 5);
            grain[y * TEX + x] = (a * 5 + b * 3 + c * 2) / 91;
        }
    /* A quiet seigaiha print. Each overlapping row hides the lower
       part of the arcs above it. */
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            for (int row = 0; row <= 6; row++) {
                int dx = ((x + row * 16) & 31) - 16, dy = row * 8 - y;
                if (dy < 0 || dx * dx + dy * dy > 256) continue;
                float r = sqrtf(dx * dx + dy * dy);
                waves[y][x] = (int)(clamp(1.35f - fabsf(fmodf(r, 4.f) - 3)) * 17 - 5);
            }
        }
    for (unsigned i = 0; i < 2000; i++) {
        unsigned h = hash(i + 1547);
        int x = h & 255, y = (h >> 8) & 255, length = 3 + (h >> 16) % 14;
        float a = (h % 360) * .0174533f, dx = cosf(a), dy = sinf(a);
        int tone = (h >> 31) ? 12 : -9;
        for (int j = 0; j < length; j++) {
            int u = (x + (int)(j * dx)) & 255, v = (y + (int)(j * dy + .015f * j * j)) & 255;
            int8_t *g = grain + v * TEX + u;
            *g = *g / 2 + tone;
        }
    }
}
int ofx_desk(uint32_t *dest, const uint8_t *art, int bytes) {
#ifdef ORIGAMI_ART
    art = desk;
    bytes = (int)((uintptr_t)desk_end - (uintptr_t)desk);
#endif
#ifdef KIT_ASSETS
    size_t asset_size;
    art = kp_asset("art/origami", &asset_size);
    bytes = (int)asset_size;
#endif
#ifdef KIDS_JPEG
    if (kids_decode(dest, W, SIDE, H, art, bytes)) return -1;
#else
    enum { TILE = 96, BLOCK = TILE * TILE + 768 };
    if (!art || bytes != (SIDE / TILE) * (H / TILE) * BLOCK) return -1;
    uint32_t palette[256];
    for (int y = 0; y < H; y += TILE)
        for (int x = 0; x < SIDE; x += TILE) {
            for (int i = 0; i < 256; i++) palette[i] = rgb(art[i * 3], art[i * 3 + 1], art[i * 3 + 2]);
            art += 768;
            for (int j = 0; j < TILE; j++)
                for (int i = 0; i < TILE; i++) dest[(y + j) * W + x + i] = palette[*art++];
        }
#endif
    if (!pieces) pieces = calloc(MAXP, sizeof(*pieces));
    if (!grain) grain = malloc(TEX * TEX);
    if (!shadow) shadow = malloc(MASK * MASK);
    if (!temp) temp = malloc(MASK * MASK);
    if (!pieces || !grain || !shadow || !temp) return -1;
    fibres();
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < SIDE; x++) {
            uint32_t c = dest[y * W + x];
            int shade = 17 + 115 * clamp(1 - (SIDE - x) / 14.f) * clamp(1 - (SIDE - x) / 14.f);
            dest[y * W + x] = combine(c, 0x241713, shade);
        }
        for (int x = SIDE; x < W; x++) {
            int g = grain[(y & 255) * TEX + (x & 255)] / 2 - y / 82;
            if (x == SIDE) g -= 35;
            if (x == SIDE + 1) g += 8;
            if (x > 505 && x < 775 && (y == 85 || y == 366)) g -= 37;
            dest[y * W + x] = rgb(250 + g, 246 + g, 235 + g);
        }
    }
    return 0;
}

/* Fit the sheet to the work area without zooming in on an edge-on flap. */
static float framing(const float *b, int preview) {
    float w = b[2] - b[0], h = b[3] - b[1], d = fmaxf(w, h);
    if (preview) return fminf(84 / w, 74 / h);
    float pad = clamp((d - 2) * 1.2f);
    return fminf(246, (325 + 76 * pad + 54 * (1 - pad) * clamp((2 - fminf(w, h)) * 1.5f)) / d);
}
void ofx_camera(const float *box, float k, int preview) {
    float t = .5f - .5f * cosf(k * 3.14159265f);
    cx = .5f * ((box[0] + box[2]) * (1 - t) + (box[4] + box[6]) * t);
    cy = .5f * ((box[1] + box[3]) * (1 - t) + (box[5] + box[7]) * t);
    scale = framing(box, preview) * (1 - t) + framing(box + 4, preview) * t;
    if (!preview && memcmp(box, box + 4, 4 * sizeof(float))) scale *= 1 - .052f * 4 * t * (1 - t);
    proof = preview;
}
/* A stack turns over when its normal crosses the line of sight. For
   an oblique view this differs from a 90 degree rotation about the fold. */
int ofx_reverse(float x, float y, float nx, float ny, float nz) {
    return nx * (cx - x + 12 * .09987f * .98384f) + ny * (cy - y + 12 * .17903f) + nz * (12 * .995f * .98384f) < 0;
}
void ofx_clear(void) {
    count = 0;
    guide = 0;
    opened = 0;
}
void ofx_sheet(int n, const float *xyz, const float *uv, uint32_t front, uint32_t back, int layer) {
    if (n < 3 || n > MAXV || count >= MAXP) return;
    Polygon *p = &pieces[count++];
    p->edges = ~0u;
    p->bend = 0;
    p->n = n;
    p->front = front;
    p->back = back;
    p->layer = layer;
    for (int i = 0; i < n; i++) {
        p->v[i] = (Point){xyz[3 * i], xyz[3 * i + 1], xyz[3 * i + 2]};
        p->s[i].u = uv ? uv[2 * i] : 0;
        p->s[i].v = uv ? uv[2 * i + 1] : 0;
    }
}
void ofx_poly(int n, const float *xyz, uint32_t ink) { ofx_sheet(n, xyz, NULL, ink, ink, -1); }

/* The final step can release the folds into a three-dimensional shape.
   Roll the keel while the wings rotate about their sloped creases.
   Distance to the seam distinguishes wing from body even on folded layers. */
static void plane(float k) {
    float roll = 1.17f * k, turn = .62f * k, c = cosf(roll), s = sinf(roll);
    float a = cosf(turn), b = sinf(turn);
    const float nx = .09950372f, ny = .9950372f;
    float angle = 1.69f * k;
    float ca = cosf(angle), sa = sinf(angle);
    for (int i = 0; i < count; i++) {
        Polygon *p = pieces + i;
        for (int j = 0; j < p->n; j++) {
            Point *v = p->v + j;
            float dist = fminf(0, (v->x - 1) * nx + v->y * ny);
            float x = v->x + nx * dist * (ca - 1);
            float y = v->y + ny * dist * (ca - 1);
            float z = dist * sa * (i < count / 2 ? 1 : -1);
            float h = y * c - z * s + .04f * k;
            v->z = y * s + z * c + .054f * k;
            v->x = a * x - b * h;
            v->y = b * x + a * h;
        }
    }
    cx = cx * (1 - k) - .183f * k;
    cy = cy * (1 - k) - .100f * k;
    if (!proof) scale *= 1 + .075f * k;
    opened = 1;
}

/* Parametric walls of a pinched cup. The seam at the base stays closed.
   Intersect the turned-down triangular lapel with each meridian. */
static void cup(float k) {
    const float rim = .58578644f, foot = .24264069f, h = .82842712f;
    uint32_t blue = pieces[0].front, white = pieces[0].back;
    float pitch = k * .44f, c = cosf(pitch), s = sinf(pitch);
    if (!proof) scale *= 1 + .33f * k;
    cy += .011f * k;
    cx -= .040f * k;
    opened = 1;
    count = 0;
    const int strips = 32;
    for (int band = 0; band < 3; band++) {
        for (int i = 0; i < strips; i++) {
            float xyz[12], uv[8];
            for (int j = 0; j < 4; j++) {
                float t = (i + (j == 1 || j == 2)) * 2.f / strips - 1;
                float split = foot * (1 + fabsf(t)) / (1 - fabsf(t) * (rim - foot) / h);
                float y = j < 2 ? (band == 2 ? split : 0) : (band == 1 ? split : h);
                float x = t * (foot + (rim - foot) * y / h);
                float z = (band == 0 ? -1 : 1) * .29f * k * (1 - t * t) * y / h;
                uv[2 * j] = .707107f * (x + y);
                uv[2 * j + 1] = .707107f * (y - x);
                xyz[3 * j] = x * (1 - .18f * k * y / h);
                xyz[3 * j + 1] = y * c - z * s;
                xyz[3 * j + 2] = y * s + z * c;
            }
            uint32_t color = band == 1 ? blue : white;
            ofx_sheet(4, xyz, uv, color, color, band);
            Polygon *p = &pieces[count - 1];
            p->edges = 5 | (i == 0 ? 8 : 0) | (i == strips - 1 ? 2 : 0);
            p->bend = k;
        }
    }
}

/* Tuck the two points behind the triangular pocket. Bisect each
   double-layered wing at the lip, keeping its original texture coordinates. */
static void tuck(float k) {
    int n = count;
    float lip = .70710678f, angle = k * 3.14159265f;
    for (int i = 0; i < n; i++) {
        Polygon *p = pieces + i;
        if (p->layer < 3) continue;
        Polygon upper = *p;
        int tip = 0, base = 0;
        for (int j = 0; j < p->n; j++) {
            if (p->v[j].y > p->v[tip].y) tip = j;
            if (p->v[j].y < p->v[base].y) base = j;
        }
        if (tip == base) continue;
        p->v[tip] = upper.v[base] = (Point){0, lip, 0};
        p->s[tip].u = upper.s[base].u = .5f * (p->s[base].u + p->s[tip].u);
        p->s[tip].v = upper.s[base].v = .5f * (p->s[base].v + p->s[tip].v);
        upper.v[tip] = (Point){0, lip * (1 + cosf(angle)), lip * sinf(angle)};
        if (k < .55f && count < MAXP) pieces[count++] = upper;
    }
}
void ofx_finish(const char *id, float progress) {
    if (!count || progress <= 0) return;
    float k = .5f - .5f * cosf(progress * 3.14159265f);
    if (!strcmp(id, "plane"))
        plane(k);
    else if (!strcmp(id, "cup"))
        cup(k);
    else if (!strcmp(id, "corner-bookmark"))
        tuck(k);
}

/* A long lens looking down at the desk. Keep the sign of the projected
   winding: the apparent face changes at grazing incidence, not at 90 degrees. */
static void project(Point v, Vertex *s) {
    float x = v.x - cx, y = v.y - cy, z = v.z;
    float a = .995f * x - .09987f * z, b = .09987f * x + .995f * z;
    float h = .98384f * y - .17903f * b;
    s->q = 12 / (12 - .17903f * y - .98384f * b);
    float f = scale * s->q;
    s->x = (proof ? 546 : 240) + f * (a * .9994f - h * .0349f);
    s->y = (proof ? 421 : 240) - f * (h * .9994f + a * .0349f);
}
static void prepare(Polygon *p) {
    float nx = 0, ny = 0, nz = 0;
    p->low = 100;
    p->high = -100;
    p->area = 0;
    for (int i = 0; i < p->n; i++) {
        Point a = p->v[i], b = p->v[(i + 1) % p->n];
        project(a, p->s + i);
        nx += (a.y - b.y) * (a.z + b.z);
        ny += (a.z - b.z) * (a.x + b.x);
        nz += (a.x - b.x) * (a.y + b.y);
        if (a.z < p->low) p->low = a.z;
        if (a.z > p->high) p->high = a.z;
    }
    for (int i = 0; i < p->n; i++) {
        Vertex a = p->s[i], b = p->s[(i + 1) % p->n];
        p->area += (a.x - p->s[0].x) * (b.y - p->s[0].y) - (a.y - p->s[0].y) * (b.x - p->s[0].x);
    }
    float len = sqrtf(nx * nx + ny * ny + nz * nz);
    float d = len > 1e-9f ? (-.51f * nx + .48f * ny + .714f * nz) / len : 0;
    if (p->area > 0) d = -d;
    p->normal = .53f + .65f * fmaxf(0, d) + .1f * fmaxf(0, -d);
}

/* Light pencil dashes only while the reader is being shown the next
   crease. Work in screen space so the strokes stay fine at every zoom. */
static float guideLine[4];
void ofx_guide(float px, float py, float dx, float dy) {
    guide = 1;
    guideLine[0] = px;
    guideLine[1] = py;
    guideLine[2] = dx;
    guideLine[3] = dy;
}
static void draw_guide(void) {
    float x = guideLine[0], y = guideLine[1];
    Vertex a, b;
    project((Point){x, y, 0}, &a);
    project((Point){x + guideLine[2], y + guideLine[3], 0}, &b);
    float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy);
    if (len < 1) return;
    dx /= len;
    dy /= len;
    for (int j = clip[1]; j < clip[3]; j++)
        for (int i = clip[0]; i < clip[2]; i++) {
            uint32_t *dst = out + j * W + i;
            if (!(*dst & PAPER)) continue;
            float u = i + .5f - a.x, v = j + .5f - a.y;
            float d = fabsf(u * dy - v * dx);
            if (d > 1.3f) continue;
            float t = fabsf(u * dx + v * dy);
            if (((int)t % 14) < 8) *dst = combine(*dst, 0x38231b, (int)(clamp(1.3f - d) * 150)) | PAPER;
        }
}

/* Orthographic light projection. Union the silhouettes before filtering so
   a folded stack doesn't cast a dozen superimposed shadows. */
static void silhouette(const Polygon *p, float floorZ, int flap) {
    float xx[MAXV], yy[MAXV], top = MASK, bottom = 0;
    for (int i = 0; i < p->n; i++) {
        Point a = p->v[i];
        float h = a.z - floorZ;
        a.x += h * .56f;
        a.y -= h * .58f;
        a.z = floorZ;
        Vertex v;
        project(a, &v);
        float offset = proof ? .7f : flap ? 1 : 3;
        xx[i] = (v.x - (proof ? SIDE : 0) + offset) * .5f;
        yy[i] = (v.y + offset * 1.4f) * .5f;
        top = fminf(top, yy[i]);
        bottom = fmaxf(bottom, yy[i]);
    }
    int y0 = (int)fmaxf(0, top), y1 = (int)fminf(MASK, ceilf(bottom));
    for (int j = y0; j < y1; j++) {
        float l = MASK, r = 0, y = j + .5f;
        for (int i = 0; i < p->n; i++) {
            int k = (i + 1) % p->n;
            if ((yy[i] > y) == (yy[k] > y)) continue;
            float x = xx[i] + (xx[k] - xx[i]) * (y - yy[i]) / (yy[k] - yy[i]);
            l = fminf(x, l);
            r = fmaxf(x, r);
        }
        int a = (int)fmaxf(0, l + .5f), b = (int)fminf(MASK, r + .5f);
        if (b > a) memset(shadow + j * MASK + a, 255, b - a);
    }
}
static void blur(const uint8_t *src, uint8_t *dest, int radius, int stride) {
    int pitch = stride == 1 ? MASK : 1;
    int norm = 65536 / (radius * 2 + 1);
    for (int i = 0; i < MASK; i++) {
        const uint8_t *line = src + i * pitch;
        uint8_t *result = dest + i * pitch;
        int sum = 0;
        for (int j = 0; j < radius; j++) sum += line[j * stride];
        for (int j = 0; j < MASK; j++) {
            if (j + radius < MASK) sum += line[(j + radius) * stride];
            if (j > radius) sum -= line[(j - radius - 1) * stride];
            result[j * stride] = (uint8_t)((sum * norm) >> 16);
        }
    }
}
static void cast_shadow(float floorZ, float height, int flap) {
    memset(shadow, 0, MASK * MASK);
    for (int i = 0; i < count; i++) {
        Polygon *p = &pieces[i];
        if (p->layer >= 0 && (!flap || p->high > .001f)) silhouette(p, floorZ, flap);
    }
    int radius = proof ? 1 : 2 + (int)fminf(14, height * scale * .054f);
    blur(shadow, temp, radius, 1);
    blur(temp, shadow, radius, MASK);
    if (radius > 2) {
        blur(shadow, temp, radius / 2, 1);
        blur(temp, shadow, radius / 2, MASK);
    }
    int strength = flap ? (int)(105 * clamp(height * 25)) : proof ? 98 : 154;
    for (int y = clip[1]; y < clip[3]; y++) {
        int row = y / 2;
        for (int x = clip[0]; x < clip[2]; x++) {
            int u = (x - (proof ? SIDE : 0)) / 2;
            int k = shadow[row * MASK + u];
            if (!k) continue;
            uint32_t *c = &out[y * W + x];
            if (flap && !(*c & PAPER)) continue;
            *c = combine(*c, 0x1c110d, (k * strength) >> 8) | (*c & PAPER);
        }
    }
}
/* A scan line intersects a convex facet in one span. Interpolate u/w,
   v/w and 1/w across it, even when the sheet is nearly edge-on. */
typedef struct {
    float x, u, v, q;
} End;
static int span(const Polygon *p, float y, End *left, End *right) {
    left->x = 10000;
    right->x = -10000;
    for (int i = 0; i < p->n; i++) {
        Vertex a = p->s[i], b = p->s[(i + 1) % p->n];
        if ((a.y > y) == (b.y > y)) continue;
        float k = (y - a.y) / (b.y - a.y), x = a.x + k * (b.x - a.x);
        float ka = a.q * (1 - k), kb = b.q * k;
        End e = {x, (a.u * ka + b.u * kb) * 184, (a.v * ka + b.v * kb) * 184, ka + kb};
        if (x < left->x) *left = e;
        if (x > right->x) *right = e;
    }
    return right->x > left->x;
}

/* Soft roll along cut edges. Narrow high spots catch the window, while
   overlapped edges cast a dark fillet on the sheet below. Walk along the
   major axis to avoid visiting an entire polygon for a diagonal crease. */
static void rim(const Polygon *p, int i, int under) {
    if (!(p->edges & (1u << i))) return;
    Vertex a = p->s[i], b = p->s[(i + 1) % p->n];
    float dx = b.x - a.x, dy = b.y - a.y;
    int swap = fabsf(dy) > fabsf(dx);
    float len = sqrtf(dx * dx + dy * dy);
    if (len < .2f) return;
    float nx = dy / len, ny = -dx / len;
    if (p->area < 0) {
        nx = -nx;
        ny = -ny;
    }
    float facing = nx * .68f + ny * .73f;
    float x0 = swap ? a.y : a.x, y0 = swap ? a.x : a.y;
    float x1 = swap ? b.y : b.x, y1 = swap ? b.x : b.y;
    float slope = (y1 - y0) / (x1 - x0), factor = swap ? nx : ny;
    float width = proof ? 1.7f : under ? 11 + 6 * facing : 7;
    float contact = 1 - clamp(fmaxf(fabsf(p->low), fabsf(p->high)) * 3);
    if (under && opened && !p->bend) {
        contact = .75f * clamp(1 - (fabsf(p->v[i].z) + fabsf(p->v[(i + 1) % p->n].z)) * 2);
    }
    if (p->bend > 0) {
        if (under && (!p->layer || i != 0)) return;
        width = proof ? 1.7f : under ? 8 : 4;
        contact = 1;
    }
    if (under && contact <= 0) return;
    int radius = (int)(width * 1.45f) + 2;
    int lo = (int)fmaxf(clip[swap], floorf(fminf(x0, x1))), hi = (int)fminf(clip[swap + 2], ceilf(fmaxf(x0, x1)));
    for (int k = lo; k < hi; k++) {
        float m = y0 + (k + .5f - x0) * slope;
        int j0 = (int)fmaxf(clip[1 - swap], m - radius), j1 = (int)fminf(clip[3 - swap], m + radius + 1);
        for (int j = j0; j < j1; j++) {
            float d = (j + .5f - m) * factor;
            int x = swap ? j : k, y = swap ? k : j;
            uint32_t *v = out + y * W + x;
            if (under) {
                if (d < -.5f || d > width) continue;
                float alpha = 1 - d / width;
                if (p->bend > 0) alpha *= clamp(fminf(k - lo + 1, hi - k) / 2.f);
                float strength = *v & PAPER ? (.33f + .18f * facing) : .21f;
                *v = combine(*v, 0x251313, (int)(220 * strength * contact * alpha * alpha)) | (*v & PAPER);
            } else {
                if (d > 1.23f || d < -width || !(*v & PAPER)) continue;
                float light = clamp(1 - fabsf(d + .61f) * 1.19f);
                float crease = clamp(1 + d / width);
                uint32_t c = combine(*v, 0x3f2413, (int)(crease * crease * (24 + facing * 19)));
                int a = (int)(light * (94 - 58 * facing));
                if (d > .1f) c = combine(c, 0x502b1e, (int)(clamp(1 - d) * 62));
                *v = combine(c, 0xfff6dc, a) | PAPER;
            }
        }
    }
}

static void surface(const Polygon *p) {
    int ink = p->layer < 0;
    uint32_t c = p->area < 0 ? p->front : p->back;
    /* Blue, teal, plum, vermilion, envelope, cup and pink stocks carry the print. */
    int printed = !ink && !proof &&
                  (c == 0x74a9dc || c == 0x69bfb4 || c == 0xb693cd || c == 0xe15a5b || c == 0x68a8c9 || c == 0x4696dc ||
                   c == 0xeb9bb8);
    int red = c >> 16, green = (c >> 8) & 255, blue = c & 255;
    float xcenter = 0, ycenter = 0, top = H, bottom = 0;
    for (int i = 0; i < p->n; i++) {
        Vertex a = p->s[i];
        xcenter += a.x;
        ycenter += a.y;
        top = fminf(top, a.y);
        bottom = fmaxf(bottom, a.y);
        if (!ink) rim(p, i, 1);
    }
    xcenter /= p->n;
    ycenter /= p->n;
    float norm = proof ? 4.3f : 1;
    /* The loose ends of folds spring up a little. Model their change
       in irradiance across each flap, in addition to the 3D normal. */
    float tilt = clamp((p - pieces + 1) * .26f);
    float bias = (xcenter - (proof ? 546 : 240)) * norm;
    float gain = p->normal * (1 + tilt * clamp(fabsf(bias) / 130) * .09f);

    float chroma = ink ? 1 : 1.07f, mid = (red + green + blue) / 3.f;
    red = cap((red - mid) * chroma + mid);
    green = cap((green - mid) * chroma + mid);
    blue = cap((blue - mid) * chroma + mid);
    int y0 = (int)fmaxf(clip[1], floorf(top)), y1 = (int)fminf(clip[3], ceilf(bottom));
    for (int y = y0; y < y1; y++) {
        End a[SUB], b[SUB];
        float l = W, r = 0, insideL = 0, insideR = W;
        int sample = -1;
        for (int j = 0; j < SUB; j++) {
            if (!span(p, y + (j + .5f) / SUB, a + j, b + j)) {
                insideR = 0;
                continue;
            }
            if (sample < 0 || j == SUB / 2) sample = j;
            l = fminf(l, a[j].x);
            r = fmaxf(r, b[j].x);
            insideL = fmaxf(insideL, a[j].x);
            insideR = fminf(insideR, b[j].x);
        }
        if (sample < 0) continue;
        if (p->bend > 0 && !(p->edges & 2)) {
            // Overdraw the internal join. The next strip covers it.
            for (int j = 0; j < SUB; j++)
                if (b[j].x > a[j].x) b[j].x += 1.2f;
            r += 1.2f;
        }
        End A = a[sample], B = b[sample];
        int x0 = (int)fmaxf(clip[0], floorf(l)), x1 = (int)fminf(clip[2], ceilf(r));
        float spanWidth = B.x - A.x;
        if (spanWidth < .0001f) continue;
        float du = (B.u - A.u) / spanWidth, dv = (B.v - A.v) / spanWidth, dq = (B.q - A.q) / spanWidth;
        float dy = (y - ycenter) * norm;
        float grad = 1 - (y - (proof ? 421 : 240)) * norm * .00036f;
        int begin = (int)ceilf(insideL), end = (int)floorf(insideR);
        for (int x = x0; x < x1; x++) {
            uint32_t *dst = out + y * W + x;
            if (ink && !(*dst & PAPER)) continue;
            int cover = 256;
            if (x < begin || x >= end) {
                float sum = 0;
                for (int j = 0; j < SUB; j++) sum += clamp(fminf(b[j].x, x + 1) - fmaxf(a[j].x, x));
                cover = (int)(sum * (256 / SUB));
                if (!cover) continue;
            }
            uint32_t color;
            if (ink) {
                int speck = noise(x, y) / 24;
                color = rgb(red + speck, green + speck, blue + speck);
                cover = cover * 239 / 256;
            } else {
                float t = fminf(spanWidth, fmaxf(0, x + .5f - A.x));
                float q = 1 / (A.q + dq * t);
                int u = (int)((A.u + du * t) * q + 512), v = (int)((A.v + dv * t) * q + 512);
                int grainValue = proof ? 0 : grain[(v & 255) * TEX + (u & 255)];
                float dx = (x - xcenter) * norm;
                float k = gain * (grad - (x - (proof ? 546 : 240)) * norm * .00050f -
                                  tilt * (dy * .00042f + dx * .00028f) - .0000017f * (dx * dx + dy * dy));
                if (p->bend > 0) {
                    // Soft skylight inside and raking light on the curved outside.
                    float sx = (x - (proof ? 546 : 240)) * norm / 160.f;
                    float sy = (y - (proof ? 421 : 240)) * norm;
                    k = p->layer == 0 ? .5f + clamp((-sy - 54) / 106) * .28f + .12f * sx
                                      : .92f - .05f * sy / 100 + p->bend * (.065f - .25f * sx - .19f * sx * sx);
                }
                int g = grainValue * 3 / 4 + noise(u / 11, v / 14) / 64;
                if (printed) g += waves[v & 31][u & 31];
                // Roll off highlights to preserve fibre detail in ivory paper.
                if (mid > 204 && k > .90f) k = .9f + .115f * (k - .9f) / (k - .785f);
                color = rgb(red * k * 1.017f + g, green * k + g, blue * k * .967f + g + 3);
            }
            if (cover < 256) color = combine(*dst, color, cover);
            *dst = color | PAPER;
        }
    }
    if (!ink)
        for (int i = 0; i < p->n; i++) rim(p, i, 0);
}
void ofx_draw(void) {
    if (!count) return;
    float floorZ = 0, height = 0;
    float l = W, t = H, r = 0, b = 0;
    for (int i = 0; i < count; i++) {
        Polygon *p = pieces + i;
        prepare(p);
        if (p->layer < 0) continue;
        height = fmaxf(height, p->high);
        floorZ = fminf(floorZ, p->low);
        for (int j = 0; j < p->n; j++) {
            Vertex a = p->s[j];
            l = fminf(l, a.x);
            r = fmaxf(r, a.x);
            t = fminf(t, a.y);
            b = fmaxf(b, a.y);
        }
    }
    /* Include penumbra, plus the old silhouette for a clean restoration. */
    float pad = 23 + (height - floorZ) * scale;
    int bounds[4] = {(int)fmaxf(0, l - pad), (int)fmaxf(0, t - pad), (int)fminf(SIDE, r + pad), (int)fminf(H, b + pad)};
    if (proof) {
        clip[0] = 485;
        clip[1] = 372;
        clip[2] = 603;
        clip[3] = 475;
    } else {
        for (int k = 0; k < 4; k++) {
            clip[k] = !last[2] ? bounds[k] : k < 2 ? (int)fminf(last[k], bounds[k]) : (int)fmaxf(last[k], bounds[k]);
            last[k] = bounds[k];
        }
    }
    int bytes = (clip[2] - clip[0]) * 4;
    if (bytes <= 0) return;
    for (int y = clip[1]; y < clip[3]; y++) {
        int offset = y * W + clip[0];
        memcpy(out + offset, bg + offset, bytes);
    }
    cast_shadow(floorZ, height - floorZ, 0);
    int cast = 0;
    for (int i = 0; i < count; i++) {
        Polygon *p = pieces + i;
        if (fabsf(p->area) < .012f) continue;
        if (!cast && !opened && p->layer >= 0 && p->high > .005f && floorZ >= -.0001f && i > 0) {
            cast_shadow(0, height, 1);
            cast = 1;
        }
        surface(p);
    }
    if (guide) draw_guide();
    for (int y = clip[1]; y < clip[3]; y++) {
        uint32_t *row = out + y * W;
        for (int x = clip[0]; x < clip[2]; x++) row[x] &= 0xffffff;
        fb_row(y, clip[0], row + clip[0], bytes / 4);
    }
}
void ofx_hide(void) {
    for (int y = last[1]; y < last[3]; y++) fb_row(y, last[0], bg + y * W + last[0], last[2] - last[0]);
    memset(last, 0, sizeof last);
}
