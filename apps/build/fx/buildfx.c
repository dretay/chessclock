/* Construction site renderer shared by the simulator, frame and Python preview. */
#include "kidfx.c"
#include "site.h"

#ifdef KIT_ASSETS
#include "kit_port.h"
#endif
#ifdef BUILD_ART
extern const uint8_t fleet[], fleet_end[];
__asm__(
#ifdef __APPLE__
    ".section __TEXT,__const\n.balign 4\n_fleet:\n.incbin \"" BUILD_ART "\"\n_fleet_end:\n.text\n"
#else
    ".section .rodata.fleet,\"a\"\n.balign 4\nfleet:\n.incbin \"" BUILD_ART "\"\nfleet_end:\n.text\n"
#endif
);
#endif

int bfx_init(const uint8_t *data, int size) {
#ifdef BUILD_ART
    data = fleet;
    size = (int)((uintptr_t)fleet_end - (uintptr_t)fleet);
#endif
#ifdef KIT_ASSETS
    size_t asset_size;
    data = kp_asset("art/build", &asset_size);
    size = (int)asset_size;
#endif
    if (!data || size < 1024) return -1;
    int pos = 1024;
    for (int id = 0; id < 30; id++) {
        if (pos + 2 > size) return -1;
        int w = data[pos++], h = data[pos++], n = w * h;
        uint32_t *rgb = calloc(n, sizeof(*rgb));
        uint8_t *alpha = calloc(n, 1);
        int p = 0;
        if (rgb && alpha)
            while (p < n && pos + 2 <= size) {
                int idx = data[pos++], a = data[pos++];
                if (a) {
                    memcpy(rgb + p, data + idx * 4, 4);
                    alpha[p++] = a;
                } else if (idx)
                    p += idx;
                else
                    break;
            }
        if (p != n || !n) {
            free(rgb);
            free(alpha);
            return -1;
        }
        if (kfx_sprite_own(id, w, h, rgb, alpha)) return -1;
    }
    return 0;
}

typedef uint32_t Color;
static float sat(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
static int bytec(int c) { return c < 0 ? 0 : c > 255 ? 255 : c; }
static Color tint(Color c, int d) {
    return bytec((c >> 16) + d) * 65536 + bytec(((c >> 8) & 255) + d) * 256 + bytec((c & 255) + d);
}
static Color grad(Color a, Color b, float k) {
    unsigned v = (unsigned)(sat(k) * 256), u = 256 - v;
    return ((((a & 0xff00ff) * u + (b & 0xff00ff) * v) >> 8) & 0xff00ff) |
           ((((a & 0xff00) * u + (b & 0xff00) * v) >> 8) & 0xff00);
}
static unsigned hash2(int x, int y) {
    unsigned n = x * 0x9e3779b1u + y * 0x85ebca77u;
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    return n;
}
static int grain(int x, int y, int bits) { return (int)(hash2(x, y) >> (32 - bits)) - (1 << (bits - 1)); }
static float noise(float x, float y) {
    int a = floorf(x), b = floorf(y);
    x -= a;
    y -= b;
    x *= x * (3 - 2 * x);
    y *= y * (3 - 2 * y);
    return ((grain(a, b, 12) * (1 - x) + grain(a + 1, b, 12) * x) * (1 - y) +
            (grain(a, b + 1, 12) * (1 - x) + grain(a + 1, b + 1, 12) * x) * y) /
           2048;
}

/* Static scenery is rendered into the existing background only at a change of light or construction stage. */
static Color *canvas;
static int cw = W, ch = H;
static float daylight_k;
static Color env(Color night, Color day) { return grad(night, day, daylight_k); }
static Color paint(Color c) { return grad(grad(0x142442, c, .43f), c, daylight_k); }
static void pixel(int x, int y, Color c) {
    if ((unsigned)x < (unsigned)cw && (unsigned)y < (unsigned)ch) canvas[y * cw + x] = c;
}
static void veil(int x, int y, Color c, float a) {
    if ((unsigned)x < (unsigned)cw && (unsigned)y < (unsigned)ch) {
        Color *p = &canvas[y * cw + x];
        *p = grad(*p, c, a);
    }
}
static void rect(int x, int y, int w, int h, Color c) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) pixel(i, j, c);
}
static void wash(int x, int y, int w, int h, Color c, float a) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) veil(i, j, c, a);
}
static void stroke(float x, float y, float u, float v, float width, Color color) {
    float dx = u - x, dy = v - y, n = fmaxf(fabsf(dx), fabsf(dy));
    int steps = (int)ceilf(n);
    if (!steps) return;
    float r = .5f * width * sqrtf(dx * dx + dy * dy) / n + .5f;
    for (int i = 0; i <= steps; i++) {
        float a = x + dx * i / steps, b = y + dy * i / steps, t = fabsf(dx) > fabsf(dy) ? b : a;
        for (int j = (int)(t - r); j <= t + r; j++) {
            if (fabsf(dx) > fabsf(dy))
                veil((int)(a + .5f), j, color, r - fabsf(t - j));
            else
                veil(j, (int)(b + .5f), color, r - fabsf(t - j));
        }
    }
}
static void disk(int x, int y, int r, Color c) {
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++) veil(x + i, y + j, c, r + .4f - sqrtf(i * i + j * j));
}
static void spot(int x, int y, int w, int h, Color c, float a) {
    for (int j = -h; j <= h; j++)
        for (int i = -w; i <= w; i++) {
            float s = 1 - (float)(i * i) / (w * w) - (float)(j * j) / (h * h);
            if (s > 0) veil(x + i, y + j, c, s * s * a);
        }
}

#include "landscape.c"
#include "building.c"
#include "motion.c"
