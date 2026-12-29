/* kit: pictures and Pillow's shapes (see kit.h). A pixel is inside a shape when its middle is. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"

kimg k_new(int w, int h)
{
    kimg im = { w, h, w, calloc((size_t)w * h, 4), NULL };
    return im;
}

kimg k_new_layer(int w, int h)
{
    kimg im = { w, h, w, calloc((size_t)w * h, 4), calloc((size_t)w * h, 1) };
    if (!im.px || !im.a) k_free(&im);
    return im;
}

kimg k_new_mask(int w, int h)
{
    kimg im = { w, h, w, NULL, calloc((size_t)w * h, 1) };
    return im;
}

kimg k_view(uint32_t *px, int w, int h, int stride) { kimg im = { w, h, stride, px, NULL }; return im; }

/* ---- a finer picture (kimg's s): what's given in the coarser one's coordinates, scaled here to its own and drawn on it
   as a plain picture. A pixel there (v, as both corners of a box are) is v * s to (v + 1) * s; a point (a pixel's
   middle at v + 0.5), the same place: (v + 0.5) * s - 0.5. */
#define FINE(im) ((im)->s > 0 && (im)->s != 1)
static inline kimg plain(const kimg *im) { kimg p = *im; p.s = 0; return p; }
static inline float from_(const kimg *im, float v) { return ceilf(v * im->s - 0.5f); }           /* (a box's first pixel) */
static inline float to_(const kimg *im, float v) { return ceilf((v + 1) * im->s - 0.5f) - 1; }   /* (its last) */
static inline float at_(const kimg *im, float v) { return (v + 0.5f) * im->s - 0.5f; }
static inline int width_(const kimg *im, float w) { int v = (int)lroundf(w * im->s); return v < 1 ? 1 : v; }
/* (the box's corners as a rounded box takes them: its edges, x1 + 1, scaled exactly) */
static inline float edge_to_(const kimg *im, float v) { return (v + 1) * im->s - 1; }

/* Smooth edges there (a finer picture is a finer screen's, where a step shows): how much of each pixel is inside, in
   its coordinates, a pixel x being x to x + 1. (On a picture of its own size each shape stays Pillow's, exactly.) */
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static void cover(kimg *im, int x, int y, uint32_t c, float a)        /* a: 0..1 of the way to c */
{
    y -= im->oy;
    if (x < 0 || y < 0 || x >= im->w || y >= im->h || a <= 0) return;
    const size_t i = (size_t)y * im->stride + x;
    if (!im->px) { im->a[i] = (uint8_t)(im->a[i] + ((int)(c & 255) - im->a[i]) * a + 0.5f); return; }
    im->px[i] = a >= 1 ? c : k_mix(im->px[i], c, a);
    if (im->a) { const int v = (int)(im->a[i] + (255 - im->a[i]) * a + 0.5f); im->a[i] = (uint8_t)(v > 255 ? 255 : v); }
}
/* the rounded box with edges x0..x1, y0..y1 and radius r: inside by how much, at the pixel whose middle is (x, y) */
static float rr_in(float x, float y, float x0, float y0, float x1, float y1, float r)
{
    if (x1 <= x0 || y1 <= y0) return 0;
    const float m = (x1 - x0 < y1 - y0 ? x1 - x0 : y1 - y0) / 2; r = r < 0 ? 0 : r > m ? m : r;
    const float qx = fabsf(x - (x0 + x1) / 2) - ((x1 - x0) / 2 - r), qy = fabsf(y - (y0 + y1) / 2) - ((y1 - y0) / 2 - r);
    return clamp01(0.5f - (qx <= 0 || qy <= 0 ? fmaxf(qx, qy) - r : sqrtf(qx * qx + qy * qy) - r));
}
static void rrect_smooth(kimg *im, float x0, float y0, float x1, float y1, float r, float w, uint32_t c, float alpha)
{                                                                 /* (w > 0: its edge only, w wide) */
    for (int y = (int)floorf(y0); y < (int)ceilf(y1); y++)
        for (int x = (int)floorf(x0); x < (int)ceilf(x1); x++) {
            const float px = x + 0.5f, py = y + 0.5f;
            float a = rr_in(px, py, x0, y0, x1, y1, r);
            if (a > 0 && w > 0) a -= rr_in(px, py, x0 + w, y0 + w, x1 - w, y1 - w, r - w);
            cover(im, x, y, c, a * alpha);
        }
}
/* the ellipse centred on (cx, cy), radii rx, ry: inside by how much (its distance, as near as its gradient says) */
static float ell_in(float x, float y, float cx, float cy, float rx, float ry)
{
    if (rx <= 0 || ry <= 0) return 0;
    const float u = (x - cx) / rx, v = (y - cy) / ry, f = sqrtf(u * u + v * v);
    if (f < 1e-6f) return 1;
    const float g = sqrtf(u * u / (rx * rx) + v * v / (ry * ry)) / f;
    return clamp01(0.5f - (f - 1) / g);
}
static void ellipse_smooth(kimg *im, float x0, float y0, float x1, float y1, float w, uint32_t c)
{
    const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, rx = (x1 - x0) / 2, ry = (y1 - y0) / 2;
    for (int y = (int)floorf(y0); y < (int)ceilf(y1); y++)
        for (int x = (int)floorf(x0); x < (int)ceilf(x1); x++) {
            float a = ell_in(x + 0.5f, y + 0.5f, cx, cy, rx, ry);
            if (a > 0 && w > 0) a -= ell_in(x + 0.5f, y + 0.5f, cx, cy, rx - w, ry - w);
            cover(im, x, y, c, a);
        }
}
/* a polygon (even-odd): each row's cover from four lines through it, each exactly across */
static void poly_smooth(kimg *im, const float *xy, int n, uint32_t c)
{
    float ymin = xy[1], ymax = xy[1], xmin = xy[0], xmax = xy[0];
    for (int i = 1; i < n; i++) { ymin = fminf(ymin, xy[2 * i + 1]); ymax = fmaxf(ymax, xy[2 * i + 1]); xmin = fminf(xmin, xy[2 * i]); xmax = fmaxf(xmax, xy[2 * i]); }
    const int X0 = (int)floorf(xmin) < 0 ? 0 : (int)floorf(xmin), X1 = (int)ceilf(xmax) > im->w ? im->w : (int)ceilf(xmax);
    if (X1 <= X0) return;
    float *acc = calloc((size_t)(X1 - X0), sizeof *acc);
    if (!acc) return;
    for (int y = (int)floorf(ymin); y < (int)ceilf(ymax); y++) {
        memset(acc, 0, sizeof *acc * (size_t)(X1 - X0));
        for (int k = 0; k < 4; k++) {
            const float sy = y + (k + 0.5f) / 4; float xs[64]; int m = 0;
            for (int i = 0; i < n && m < 64; i++) {
                const float ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * ((i + 1) % n)], by = xy[2 * ((i + 1) % n) + 1];
                if ((ay <= sy && by > sy) || (by <= sy && ay > sy)) xs[m++] = ax + (sy - ay) / (by - ay) * (bx - ax);
            }
            for (int i = 1; i < m; i++) { const float v = xs[i]; int j = i - 1; while (j >= 0 && xs[j] > v) { xs[j + 1] = xs[j]; j--; } xs[j + 1] = v; }
            for (int i = 0; i + 1 < m; i += 2)
                for (int x = (int)floorf(xs[i]) < X0 ? X0 : (int)floorf(xs[i]); x < X1 && x < xs[i + 1]; x++)
                    acc[x - X0] += (fminf(xs[i + 1], x + 1) - fmaxf(xs[i], x)) / 4;
        }
        for (int x = X0; x < X1; x++) cover(im, x, y, c, clamp01(acc[x - X0]));
    }
    free(acc);
}

kimg k_sub(const kimg *im, int x, int y, int w, int h)
{
    if (FINE(im)) {
        const int X = (int)lroundf(x * im->s), Y = (int)lroundf(y * im->s);
        kimg p = plain(im), s = k_sub(&p, X, Y, (int)lroundf((x + w) * im->s) - X, (int)lroundf((y + h) * im->s) - Y);
        s.s = im->s; return s;
    }
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > im->w) w = im->w - x;
    if (y + h > im->h) h = im->h - y;
    if (w < 0) w = 0;
    if (h < 0) h = 0;
    kimg s = { w, h, im->stride, im->px ? im->px + (size_t)y * im->stride + x : NULL, im->a ? im->a + (size_t)y * im->stride + x : NULL };
    return s;
}

void k_free(kimg *im) { free(im->px); free(im->a); im->px = NULL; im->a = NULL; }

uint32_t k_mix(uint32_t a, uint32_t b, float t)
{
    int k = (int)(t * 256 + 0.5f);
    if (k < 0) k = 0;
    if (k > 256) k = 256;
    int r = k_r(a) + ((k_r(b) - k_r(a)) * k >> 8), g = k_g(a) + ((k_g(b) - k_g(a)) * k >> 8), bl = k_b(a) + ((k_b(b) - k_b(a)) * k >> 8);
    return k_rgb(r, g, bl);
}

/* a run of pixels on row y, x0..x1-1, in colour c (a value, for a mask) */
static inline void span(kimg *im, int y, int x0, int x1, uint32_t c)
{
    y -= im->oy;                                                  /* (a strip: its own rows) */
    if (y < 0 || y >= im->h) return;
    if (x0 < 0) x0 = 0;
    if (x1 > im->w) x1 = im->w;
    if (x0 >= x1) return;
    if (im->px) {
        uint32_t *p = im->px + (size_t)y * im->stride; for (int x = x0; x < x1; x++) p[x] = c;
        if (im->a) memset(im->a + (size_t)y * im->stride + x0, 255, (size_t)(x1 - x0));   /* (a layer: opaque there now) */
    } else memset(im->a + (size_t)y * im->stride + x0, (int)(c & 255), (size_t)(x1 - x0));
}

static inline void plot(kimg *im, int x, int y, uint32_t c)
{
    y -= im->oy;
    if (x < 0 || y < 0 || x >= im->w || y >= im->h) return;
    if (im->px) { im->px[(size_t)y * im->stride + x] = c; if (im->a) im->a[(size_t)y * im->stride + x] = 255; }
    else im->a[(size_t)y * im->stride + x] = (uint8_t)c;
}

void k_fill(kimg *im, uint32_t c) { for (int y = 0; y < im->h; y++) span(im, im->oy + y, 0, im->w, c); }

void k_vgradient(kimg *im, uint32_t top, uint32_t low)
{
    /* (the Python apps: a 32-row gradient stretched, bilinear, to the height) */
    for (int y = 0; y < im->h; y++) {
        float s = (y + 0.5f) * 32 / im->h - 0.5f;
        if (s < 0) s = 0;
        if (s > 31) s = 31;
        int r0 = (int)s; float f = s - r0;
        float t0 = r0 / 31.0f, t1 = (r0 < 31 ? r0 + 1 : 31) / 31.0f, t = t0 + (t1 - t0) * f;
        uint32_t c = k_rgb((int)(k_r(top) + (k_r(low) - k_r(top)) * t), (int)(k_g(top) + (k_g(low) - k_g(top)) * t),
                           (int)(k_b(top) + (k_b(low) - k_b(top)) * t));
        span(im, im->oy + y, 0, im->w, c);
    }
}

void k_rect(kimg *im, float x0, float y0, float x1, float y1, uint32_t c)
{
    if (FINE(im)) { kimg p = plain(im); x0 = roundf(x0); y0 = roundf(y0); x1 = roundf(x1); y1 = roundf(y1); k_rect(&p, from_(im, x0), from_(im, y0), to_(im, x1), to_(im, y1), c); return; }
    int a = (int)lroundf(x0), b = (int)lroundf(x1), t = (int)lroundf(y0), u = (int)lroundf(y1);
    for (int y = t; y <= u; y++) span(im, y, a, b + 1, c);
}

/* ---- polygons: scanlines through the pixels' middles, even-odd */
#define MAXX 64
void k_poly(kimg *im, const float *xy, int n, uint32_t c)
{
    if (n < 3) return;
    if (FINE(im)) {
        float q[2 * MAXX]; if (n > MAXX) n = MAXX;
        for (int i = 0; i < 2 * n; i++) q[i] = (xy[i] + 0.5f) * im->s;      /* (a corner at a pixel's middle) */
        kimg p = plain(im); poly_smooth(&p, q, n, c); return;
    }
    float ymin = xy[1], ymax = xy[1];
    for (int i = 1; i < n; i++) { if (xy[2 * i + 1] < ymin) ymin = xy[2 * i + 1]; if (xy[2 * i + 1] > ymax) ymax = xy[2 * i + 1]; }
    int y0 = (int)floorf(ymin), y1 = (int)ceilf(ymax);
    if (y0 < im->oy) y0 = im->oy;
    if (y1 > im->oy + im->h - 1) y1 = im->oy + im->h - 1;
    for (int y = y0; y <= y1; y++) {
        float sy = y + 0.5f, xs[MAXX]; int m = 0;
        for (int i = 0; i < n && m < MAXX; i++) {
            float ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * ((i + 1) % n)], by = xy[2 * ((i + 1) % n) + 1];
            if ((ay <= sy && by > sy) || (by <= sy && ay > sy)) xs[m++] = ax + (sy - ay) / (by - ay) * (bx - ax);
        }
        for (int i = 1; i < m; i++) { float v = xs[i]; int j = i - 1; while (j >= 0 && xs[j] > v) { xs[j + 1] = xs[j]; j--; } xs[j + 1] = v; }
        for (int i = 0; i + 1 < m; i += 2) span(im, y, (int)ceilf(xs[i] - 0.5f), (int)ceilf(xs[i + 1] - 0.5f), c);
    }
    /* (Pillow fills the edges too: a thin sliver still shows) */
    k_poly_outline(im, xy, n, c);
}

static void line1(kimg *im, float x0, float y0, float x1, float y1, uint32_t c)
{
    int ax = (int)lroundf(x0), ay = (int)lroundf(y0), bx = (int)lroundf(x1), by = (int)lroundf(y1);
    int dx = abs(bx - ax), dy = -abs(by - ay), sx = ax < bx ? 1 : -1, sy = ay < by ? 1 : -1, e = dx + dy;
    for (;;) {
        plot(im, ax, ay, c);
        if (ax == bx && ay == by) break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; ax += sx; }
        if (e2 <= dx) { e += dx; ay += sy; }
    }
}

void k_poly_outline(kimg *im, const float *xy, int n, uint32_t c)
{
    if (FINE(im)) {                                               /* (1 px of the coarser picture: s wide) */
        float q[2 * MAXX + 2]; if (n > MAXX) n = MAXX;
        memcpy(q, xy, sizeof *q * 2 * (size_t)n); q[2 * n] = xy[0]; q[2 * n + 1] = xy[1];
        k_line(im, q, n + 1, 1, c); return;
    }
    for (int i = 0; i < n; i++) line1(im, xy[2 * i], xy[2 * i + 1], xy[2 * ((i + 1) % n)], xy[2 * ((i + 1) % n) + 1], c);
}

void k_line(kimg *im, const float *xy, int n, float width, uint32_t c)
{
    if (FINE(im)) {
        kimg p = plain(im); const float w = width * im->s;
        for (int i = 0; i + 1 < n; i++) { const float q[4] = { at_(im, xy[2 * i]), at_(im, xy[2 * i + 1]), at_(im, xy[2 * i + 2]), at_(im, xy[2 * i + 3]) }; k_line(&p, q, 2, w, c); }
        return;
    }
    for (int i = 0; i + 1 < n; i++) {
        float x0 = xy[2 * i], y0 = xy[2 * i + 1], x1 = xy[2 * i + 2], y1 = xy[2 * i + 3];
        if (width <= 1.5f) { line1(im, x0, y0, x1, y1, c); continue; }
        float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
        if (l < 1e-3f) { k_ellipse(im, x0 - width / 2, y0 - width / 2, x0 + width / 2 - 1, y0 + width / 2 - 1, c); continue; }
        /* (Pillow: a box width wide along the segment, through the pixels' middles) */
        float nx = -dy / l * (width - 1) / 2, ny = dx / l * (width - 1) / 2;
        const float q[8] = { x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny };
        k_poly(im, q, 4, c);
    }
}

/* ---- ellipses: the box (both corners inside, as Pillow) */
static bool in_ellipse(float x, float y, float cx, float cy, float rx, float ry)
{
    if (rx <= 0 || ry <= 0) return false;
    float u = (x - cx) / rx, v = (y - cy) / ry;
    return u * u + v * v <= 1.0f;
}

void k_ellipse(kimg *im, float x0, float y0, float x1, float y1, uint32_t c)
{
    if (FINE(im)) { kimg p = plain(im); ellipse_smooth(&p, x0 * im->s, y0 * im->s, (x1 + 1) * im->s, (y1 + 1) * im->s, 0, c); return; }
    float cx = (x0 + x1 + 1) / 2, cy = (y0 + y1 + 1) / 2, rx = (x1 - x0 + 1) / 2, ry = (y1 - y0 + 1) / 2;
    if (rx < 0.5f || ry < 0.5f) { k_rect(im, x0, y0, x1 < x0 ? x0 : x1, y1 < y0 ? y0 : y1, c); return; }
    int ya = (int)floorf(y0), yb = (int)ceilf(y1);
    for (int y = ya; y <= yb; y++) {
        float v = (y + 0.5f - cy) / ry;
        if (v * v > 1) continue;
        float hw = rx * sqrtf(1 - v * v);
        span(im, y, (int)ceilf(cx - hw - 0.5f), (int)ceilf(cx + hw - 0.5f), c);
    }
}

void k_ellipse_outline(kimg *im, float x0, float y0, float x1, float y1, uint32_t c, int width)
{
    if (FINE(im)) { kimg p = plain(im); ellipse_smooth(&p, x0 * im->s, y0 * im->s, (x1 + 1) * im->s, (y1 + 1) * im->s, width * im->s, c); return; }
    float cx = (x0 + x1 + 1) / 2, cy = (y0 + y1 + 1) / 2, rx = (x1 - x0 + 1) / 2, ry = (y1 - y0 + 1) / 2;
    for (int y = (int)floorf(y0); y <= (int)ceilf(y1); y++)
        for (int x = (int)floorf(x0); x <= (int)ceilf(x1); x++) {
            float px = x + 0.5f, py = y + 0.5f;
            if (in_ellipse(px, py, cx, cy, rx, ry) && !in_ellipse(px, py, cx, cy, rx - width, ry - width)) plot(im, x, y, c);
        }
}

/* ---- rounded boxes */
static bool in_rrect(float px, float py, float x0, float y0, float x1, float y1, float r)
{
    if (px < x0 || px > x1 || py < y0 || py > y1) return false;
    float cx = px < x0 + r ? x0 + r : px > x1 - r ? x1 - r : px, cy = py < y0 + r ? y0 + r : py > y1 - r ? y1 - r : py;
    return (px - cx) * (px - cx) + (py - cy) * (py - cy) <= r * r;
}

static void rrect(kimg *im, float x0, float y0, float x1, float y1, float r, uint32_t c, int alpha)
{
    if (FINE(im)) { kimg p = plain(im); rrect_smooth(&p, x0 * im->s, y0 * im->s, (x1 + 1) * im->s, (y1 + 1) * im->s, r * im->s, 0, c, alpha / 255.0f); return; }
    /* (in pixel edges: the box's corners are pixels inside) */
    float ex0 = x0, ey0 = y0, ex1 = x1 + 1, ey1 = y1 + 1;
    for (int y = (int)floorf(y0); y <= (int)ceilf(y1); y++) {
        int ly = y - im->oy;                                      /* (a strip: its own rows) */
        if (ly < 0 || ly >= im->h) continue;
        for (int x = (int)floorf(x0); x <= (int)ceilf(x1); x++) {
            if (x < 0 || x >= im->w || !in_rrect(x + 0.5f, y + 0.5f, ex0, ey0, ex1, ey1, r)) continue;
            if (alpha >= 255) { plot(im, x, y, c); continue; }
            if (im->px) { uint32_t *p = &im->px[(size_t)ly * im->stride + x]; *p = k_mix(*p, c, alpha / 255.0f); }
            else { uint8_t *p = &im->a[(size_t)ly * im->stride + x]; *p = (uint8_t)(*p + ((int)(c & 255) - *p) * alpha / 255); }
        }
    }
}
void k_rrect(kimg *im, float x0, float y0, float x1, float y1, float r, uint32_t c) { rrect(im, x0, y0, x1, y1, r, c, 255); }
void k_rrect_blend(kimg *im, float x0, float y0, float x1, float y1, float r, uint32_t c, int alpha) { rrect(im, x0, y0, x1, y1, r, c, alpha); }

/* ---- whole pictures */
void k_toward(kimg *im, uint32_t c, float t)
{
    int k = (int)(t * 256 + 0.5f), r = k_r(c), g = k_g(c), b = k_b(c);
    for (int y = 0; y < im->h; y++) {
        uint32_t *p = im->px + (size_t)y * im->stride;
        for (int x = 0; x < im->w; x++) {
            uint32_t v = p[x];
            p[x] = k_rgb(k_r(v) + ((r - k_r(v)) * k >> 8), k_g(v) + ((g - k_g(v)) * k >> 8), k_b(v) + ((b - k_b(v)) * k >> 8));
        }
    }
}

void k_half(const kimg *src, kimg *dst)
{
    if (!src->px && !dst->px) {                           /* (a mask: averaged) */
        for (int y = 0; y < dst->h && 2 * y + 1 < src->h; y++) for (int x = 0; x < dst->w && 2 * x + 1 < src->w; x++) {
            const uint8_t *p = src->a + (size_t)(2 * y) * src->stride + 2 * x;
            dst->a[(size_t)y * dst->stride + x] = (uint8_t)((p[0] + p[1] + p[src->stride] + p[src->stride + 1] + 2) >> 2);
        }
        return;
    }
    if (src->a && dst->a) {                               /* (a layer: averaged premultiplied, as Pillow resizes RGBA) */
        for (int y = 0; y < dst->h && 2 * y + 1 < src->h; y++) for (int x = 0; x < dst->w && 2 * x + 1 < src->w; x++) {
            int r = 0, g = 0, b = 0, a = 0;
            for (int k = 0; k < 4; k++) {
                size_t i = (size_t)(2 * y + (k >> 1)) * src->stride + 2 * x + (k & 1);
                int al = src->a[i]; uint32_t p = src->px[i];
                r += k_r(p) * al; g += k_g(p) * al; b += k_b(p) * al; a += al;
            }
            size_t o = (size_t)y * dst->stride + x;
            dst->a[o] = (uint8_t)((a + 2) >> 2);
            dst->px[o] = a ? k_rgb((r + a / 2) / a, (g + a / 2) / a, (b + a / 2) / a) : 0;
        }
        return;
    }
    for (int y = 0; y < dst->h && 2 * y + 1 < src->h; y++) {
        const uint32_t *a = src->px + (size_t)(2 * y) * src->stride, *b = a + src->stride;
        uint32_t *d = dst->px + (size_t)y * dst->stride;
        for (int x = 0; x < dst->w && 2 * x + 1 < src->w; x++) {
            uint32_t p = a[2 * x], q = a[2 * x + 1], r = b[2 * x], s = b[2 * x + 1];
            d[x] = k_rgb((k_r(p) + k_r(q) + k_r(r) + k_r(s) + 2) >> 2, (k_g(p) + k_g(q) + k_g(r) + k_g(s) + 2) >> 2,
                         (k_b(p) + k_b(q) + k_b(r) + k_b(s) + 2) >> 2);
        }
    }
}

void k_paste(kimg *dst, const kimg *src, int x, int y)
{
    if (FINE(dst)) {                                              /* (src made finer: bilinear) */
        const int X0 = (int)lroundf(x * dst->s), Y0 = (int)lroundf(y * dst->s);
        const int W = (int)lroundf((x + src->w) * dst->s) - X0, H = (int)lroundf((y + src->h) * dst->s) - Y0;
        if (W <= 0 || H <= 0) return;
        for (int j = 0; j < H; j++) {
            const int yy = Y0 + j - dst->oy; if (yy < 0 || yy >= dst->h) continue;
            float fy = (j + 0.5f) * src->h / H - 0.5f; fy = fy < 0 ? 0 : fy;
            const int r0 = (int)fy, r1 = r0 + 1 < src->h ? r0 + 1 : r0; const int ty = (int)((fy - r0) * 256);
            for (int i = 0; i < W; i++) {
                const int xx = X0 + i; if (xx < 0 || xx >= dst->w) continue;
                float fx = (i + 0.5f) * src->w / W - 0.5f; fx = fx < 0 ? 0 : fx;
                const int c0 = (int)fx, c1 = c0 + 1 < src->w ? c0 + 1 : c0; const int tx = (int)((fx - c0) * 256);
                const uint32_t *a = src->px + (size_t)r0 * src->stride, *b = src->px + (size_t)r1 * src->stride;
                #define CH(s) ((((((a[c0] >> s) & 255) * (256 - tx) + ((a[c1] >> s) & 255) * tx) * (256 - ty) + \
                               (((b[c0] >> s) & 255) * (256 - tx) + ((b[c1] >> s) & 255) * tx) * ty) + 32768) >> 16)
                dst->px[(size_t)yy * dst->stride + xx] = (uint32_t)(CH(16) << 16 | CH(8) << 8 | CH(0));
                #undef CH
            }
        }
        return;
    }
    for (int j = 0; j < src->h; j++) {
        int yy = y + j - dst->oy; if (yy < 0 || yy >= dst->h) continue;
        for (int i = 0; i < src->w; i++) {
            int xx = x + i; if (xx < 0 || xx >= dst->w) continue;
            dst->px[(size_t)yy * dst->stride + xx] = src->px[(size_t)j * src->stride + i];
        }
    }
}

/* Pillow's pieslice: the wedge of the ellipse in the box from angle a0 to a1 (degrees, clockwise from 3 o'clock) */
void k_pieslice(kimg *im, float x0, float y0, float x1, float y1, float a0, float a1, uint32_t c)
{
    if (FINE(im)) { kimg p = plain(im); k_pieslice(&p, at_(im, x0), at_(im, y0), at_(im, x1), at_(im, y1), a0, a1, c); return; }
    float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, rx = (x1 - x0) / 2, ry = (y1 - y0) / 2, xy[2 * 64];
    int n = 0;
    xy[n++] = cx; xy[n++] = cy;
    for (int i = 0; i <= 30; i++) {
        float a = (a0 + (a1 - a0) * i / 30) * 3.14159265f / 180;
        xy[n++] = cx + rx * cosf(a); xy[n++] = cy + ry * sinf(a);
    }
    k_poly(im, xy, n / 2, c);
}

void k_chord(kimg *im, float x0, float y0, float x1, float y1, float a0, float a1, uint32_t c)
{
    if (FINE(im)) { kimg p = plain(im); k_chord(&p, at_(im, x0), at_(im, y0), at_(im, x1), at_(im, y1), a0, a1, c); return; }
    float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, rx = (x1 - x0) / 2, ry = (y1 - y0) / 2, xy[2 * 31];
    while (a1 < a0) a1 += 360;
    for (int i = 0; i <= 30; i++) {
        float a = (a0 + (a1 - a0) * i / 30) * 3.14159265f / 180;
        xy[2 * i] = cx + rx * cosf(a); xy[2 * i + 1] = cy + ry * sinf(a);
    }
    k_poly(im, xy, 31, c);
}

/* Pillow's arc: the ellipse's edge, width wide inside it, from a0 to a1 degrees (clockwise from 3 o'clock) */
void k_arc(kimg *im, float x0, float y0, float x1, float y1, float a0, float a1, uint32_t c, int width)
{
    if (FINE(im)) { kimg p = plain(im); k_arc(&p, x0 * im->s, y0 * im->s, edge_to_(im, x1), edge_to_(im, y1), a0, a1, c, width_(im, width)); return; }
    float cx = (x0 + x1 + 1) / 2, cy = (y0 + y1 + 1) / 2, rx = (x1 - x0 + 1) / 2, ry = (y1 - y0 + 1) / 2;
    while (a1 < a0) a1 += 360;
    float span = a1 - a0;
    if (span >= 360) { k_ellipse_outline(im, x0, y0, x1, y1, c, width); return; }
    a0 = fmodf(a0, 360); if (a0 < 0) a0 += 360;
    for (int y = (int)floorf(y0); y <= (int)ceilf(y1); y++)
        for (int x = (int)floorf(x0); x <= (int)ceilf(x1); x++) {
            float px = x + 0.5f, py = y + 0.5f;
            if (!in_ellipse(px, py, cx, cy, rx, ry) || in_ellipse(px, py, cx, cy, rx - width, ry - width)) continue;
            float d = atan2f(py - cy, px - cx) * 180 / 3.14159265f - a0;   /* (from a0, clockwise: y is down) */
            while (d < 0) d += 360;
            if (d <= span) plot(im, x, y, c);
        }
}

void k_rrect_outline(kimg *im, float x0, float y0, float x1, float y1, float r, uint32_t c, int width)
{
    if (FINE(im)) { kimg p = plain(im); rrect_smooth(&p, x0 * im->s, y0 * im->s, (x1 + 1) * im->s, (y1 + 1) * im->s, r * im->s, width * im->s, c, 1); return; }
    float ex0 = x0, ey0 = y0, ex1 = x1 + 1, ey1 = y1 + 1, ri = r - width > 0 ? r - width : 0;
    for (int y = (int)floorf(y0); y <= (int)ceilf(y1); y++)
        for (int x = (int)floorf(x0); x <= (int)ceilf(x1); x++) {
            float px = x + 0.5f, py = y + 0.5f;
            if (in_rrect(px, py, ex0, ey0, ex1, ey1, r) && !in_rrect(px, py, ex0 + width, ey0 + width, ex1 - width, ey1 - width, ri)) plot(im, x, y, c);
        }
}

/* Pillow's GaussianBlur(radius) on a mask: three box blurs each way, the box's width a fraction (as Pillow's
   _gaussian_blur_radius), the edges carried on */
static void box_line(const uint8_t *src, int step, int n, float r, float *tmp, uint8_t *dst)
{
    const int l = (int)r; const float a = r - l, norm = 1 / (2 * r + 1);
    #define AT(i) (float)src[(size_t)((i) < 0 ? 0 : (i) >= n ? n - 1 : (i)) * step]
    float sum = 0;
    for (int i = -l; i <= l; i++) sum += AT(i);
    for (int i = 0; i < n; i++) {
        tmp[i] = (sum + a * (AT(i - l - 1) + AT(i + l + 1))) * norm;
        sum += AT(i + l + 1) - AT(i - l);
    }
    #undef AT
    for (int i = 0; i < n; i++) dst[(size_t)i * step] = (uint8_t)(tmp[i] + 0.5f);
}
void k_blur(kimg *m, float radius)
{
    if (!m->a || radius <= 0) return;
    const float s2 = radius * radius / 3, L = sqrtf(s2 * 12 + 1), l = floorf((L - 1) / 2);
    const float r = l + (2 * l + 1) * (l * (l + 1) - 3 * s2) / (6 * (s2 - (l + 1) * (l + 1)));
    const int big = m->w > m->h ? m->w : m->h;
    float *tmp = malloc(sizeof(float) * (size_t)big); uint8_t *line = malloc((size_t)big);
    if (!tmp || !line) { free(tmp); free(line); return; }
    for (int pass = 0; pass < 3; pass++)
        for (int y = 0; y < m->h; y++) { memcpy(line, m->a + (size_t)y * m->stride, (size_t)m->w); box_line(line, 1, m->w, r, tmp, m->a + (size_t)y * m->stride); }
    for (int pass = 0; pass < 3; pass++)
        for (int x = 0; x < m->w; x++) {
            for (int y = 0; y < m->h; y++) line[y] = m->a[(size_t)y * m->stride + x];
            box_line(line, 1, m->h, r, tmp, line);
            for (int y = 0; y < m->h; y++) m->a[(size_t)y * m->stride + x] = line[y];
        }
    free(tmp); free(line);
}

/* Image.paste(colour, (x, y), mask): each pixel mask/255 of the way to c */
void k_paste_color(kimg *dst, uint32_t c, const kimg *mask, int x, int y)
{
    for (int j = 0; j < mask->h; j++) {
        int yy = y + j - dst->oy; if (yy < 0 || yy >= dst->h) continue;
        const uint8_t *m = mask->a + (size_t)j * mask->stride;
        uint32_t *d = dst->px + (size_t)yy * dst->stride;
        for (int i = 0; i < mask->w; i++) {
            int xx = x + i, k = m[i]; if (xx < 0 || xx >= dst->w || !k) continue;
            uint32_t p = d[xx];
            #define CH(s) ((((p >> s) & 255) * (255 - k) + ((c >> s) & 255) * k + 127) / 255)
            d[xx] = (CH(16) << 16) | (CH(8) << 8) | CH(0);
            #undef CH
        }
    }
}

/* Image.blend(a, b, t): a to b, t of the way, every pixel (the same size; dst may be either) */
void k_blend(kimg *dst, const kimg *a, const kimg *b, float t)
{
    int k = (int)(t * 256 + 0.5f);
    for (int y = 0; y < dst->h; y++) {
        const uint32_t *p = a->px + (size_t)y * a->stride, *q = b->px + (size_t)y * b->stride;
        uint32_t *d = dst->px + (size_t)y * dst->stride;
        for (int x = 0; x < dst->w; x++) {
            uint32_t u = p[x], v = q[x];
            d[x] = k_rgb(k_r(u) + ((k_r(v) - k_r(u)) * k >> 8), k_g(u) + ((k_g(v) - k_g(u)) * k >> 8), k_b(u) + ((k_b(v) - k_b(u)) * k >> 8));
        }
    }
}

/* appkit.hold_bar: the hold bar k filled over im's box (box: x0, y0, x1, y1; at most 4 rows of 200 px), what was
   under it kept the first time. Whether it changed (then show the box). */
bool k_hold_bar(kimg *im, const int box[4], float k, khold *h)
{
    const int x0 = box[0], y0 = box[1], w = box[2] - box[0], hh = box[3] - box[1];
    int fill = k > 0 ? (int)lroundf(w * k) : -1;
    if (h->shown == 0 && !h->kept && fill < 0) { h->shown = -1; return false; }   /* (zeroed: nothing shown) */
    if (fill == h->shown || w > 200 || hh > 4) return false;
    if (!h->kept) { for (int y = 0; y < hh; y++) memcpy(h->under + y * w, im->px + (size_t)(y0 + y) * im->stride + x0, (size_t)w * 4); h->kept = true; }
    h->shown = fill;
    for (int y = 0; y < hh; y++) for (int x = 0; x < w; x++) {
        uint32_t p = h->under[y * w + x];
        if (fill >= 0) p = x < fill ? 0xf4eedeu : k_rgb(k_r(p) * 140 >> 8, k_g(p) * 140 >> 8, k_b(p) * 140 >> 8);
        im->px[(size_t)(y0 + y) * im->stride + x0 + x] = p;
    }
    if (fill < 0) h->kept = false;
    return true;
}

/* paste(layer, (x, y), layer): the layer's pixels over dst's, through its alpha */
void k_paste_layer(kimg *dst, const kimg *src, int x, int y)
{
    for (int j = 0; j < src->h; j++) {
        int yy = y + j - dst->oy; if (yy < 0 || yy >= dst->h) continue;
        for (int i = 0; i < src->w; i++) {
            int xx = x + i; if (xx < 0 || xx >= dst->w) continue;
            int a = src->a[(size_t)j * src->stride + i];
            if (!a) continue;
            uint32_t *d = &dst->px[(size_t)yy * dst->stride + xx], v = src->px[(size_t)j * src->stride + i];
            if (a == 255) { *d = v; continue; }
            *d = k_rgb(k_r(*d) + ((k_r(v) - k_r(*d)) * a + 127) / 255, k_g(*d) + ((k_g(v) - k_g(*d)) * a + 127) / 255, k_b(*d) + ((k_b(v) - k_b(*d)) * a + 127) / 255);
        }
    }
}

bool k_draw_half(kimg *dst, void (*draw)(kimg *big, void *ctx), void *ctx)
{
#ifndef KIT_STRIP_ROWS
#define KIT_STRIP_ROWS 0
#endif
    int rows = KIT_STRIP_ROWS > 0 && KIT_STRIP_ROWS < dst->h ? KIT_STRIP_ROWS : dst->h;
    kimg big = !dst->px ? k_new_mask(dst->w * 2, rows * 2) : dst->a ? k_new_layer(dst->w * 2, rows * 2) : k_new(dst->w * 2, rows * 2);
    if (!(big.px || big.a)) return false;
    for (int y = 0; y < dst->h; y += rows) {
        int n = rows < dst->h - y ? rows : dst->h - y;
        big.h = n * 2; big.oy = (dst->oy + y) * 2;
        if (big.px) memset(big.px, 0, sizeof *big.px * (size_t)big.stride * big.h);    /* (as new: black, clear) */
        if (big.a) memset(big.a, 0, (size_t)big.stride * big.h);
        draw(&big, ctx);
        kimg d = k_sub(dst, 0, y, dst->w, n);
        k_half(&big, &d);
    }
    big.h = rows * 2; k_free(&big);
    return true;
}
