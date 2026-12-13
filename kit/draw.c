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

kimg k_new_mask(int w, int h)
{
    kimg im = { w, h, w, NULL, calloc((size_t)w * h, 1) };
    return im;
}

kimg k_view(uint32_t *px, int w, int h, int stride) { kimg im = { w, h, stride, px, NULL }; return im; }

kimg k_sub(const kimg *im, int x, int y, int w, int h)
{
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
    if (y < 0 || y >= im->h) return;
    if (x0 < 0) x0 = 0;
    if (x1 > im->w) x1 = im->w;
    if (x0 >= x1) return;
    if (im->px) { uint32_t *p = im->px + (size_t)y * im->stride; for (int x = x0; x < x1; x++) p[x] = c; }
    else memset(im->a + (size_t)y * im->stride + x0, (int)(c & 255), (size_t)(x1 - x0));
}

static inline void plot(kimg *im, int x, int y, uint32_t c)
{
    if (x < 0 || y < 0 || x >= im->w || y >= im->h) return;
    if (im->px) im->px[(size_t)y * im->stride + x] = c;
    else im->a[(size_t)y * im->stride + x] = (uint8_t)c;
}

void k_fill(kimg *im, uint32_t c) { for (int y = 0; y < im->h; y++) span(im, y, 0, im->w, c); }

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
        span(im, y, 0, im->w, c);
    }
}

void k_rect(kimg *im, float x0, float y0, float x1, float y1, uint32_t c)
{
    int a = (int)lroundf(x0), b = (int)lroundf(x1), t = (int)lroundf(y0), u = (int)lroundf(y1);
    for (int y = t; y <= u; y++) span(im, y, a, b + 1, c);
}

/* ---- polygons: scanlines through the pixels' middles, even-odd */
#define MAXX 64
void k_poly(kimg *im, const float *xy, int n, uint32_t c)
{
    if (n < 3) return;
    float ymin = xy[1], ymax = xy[1];
    for (int i = 1; i < n; i++) { if (xy[2 * i + 1] < ymin) ymin = xy[2 * i + 1]; if (xy[2 * i + 1] > ymax) ymax = xy[2 * i + 1]; }
    int y0 = (int)floorf(ymin), y1 = (int)ceilf(ymax);
    if (y0 < 0) y0 = 0;
    if (y1 > im->h - 1) y1 = im->h - 1;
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
    for (int i = 0; i < n; i++) line1(im, xy[2 * i], xy[2 * i + 1], xy[2 * ((i + 1) % n)], xy[2 * ((i + 1) % n) + 1], c);
}

void k_line(kimg *im, const float *xy, int n, float width, uint32_t c)
{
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
    /* (in pixel edges: the box's corners are pixels inside) */
    float ex0 = x0, ey0 = y0, ex1 = x1 + 1, ey1 = y1 + 1;
    for (int y = (int)floorf(y0); y <= (int)ceilf(y1); y++) {
        if (y < 0 || y >= im->h) continue;
        for (int x = (int)floorf(x0); x <= (int)ceilf(x1); x++) {
            if (x < 0 || x >= im->w || !in_rrect(x + 0.5f, y + 0.5f, ex0, ey0, ex1, ey1, r)) continue;
            if (alpha >= 255) { plot(im, x, y, c); continue; }
            if (im->px) { uint32_t *p = &im->px[(size_t)y * im->stride + x]; *p = k_mix(*p, c, alpha / 255.0f); }
            else { uint8_t *p = &im->a[(size_t)y * im->stride + x]; *p = (uint8_t)(*p + ((int)(c & 255) - *p) * alpha / 255); }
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
    for (int j = 0; j < src->h; j++) {
        int yy = y + j; if (yy < 0 || yy >= dst->h) continue;
        for (int i = 0; i < src->w; i++) {
            int xx = x + i; if (xx < 0 || xx >= dst->w) continue;
            dst->px[(size_t)yy * dst->stride + xx] = src->px[(size_t)j * src->stride + i];
        }
    }
}
