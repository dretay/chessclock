/* Read-only textures packed by tools/pack.py. Firmware and Linux link the
   same bytes that the Python preview passes into aq_assets. */
#ifdef KIDS_JPEG
#include "art.h"
static int reef_size;
#define PALETTE_BYTES 189
#define ASSET_VERSION "AQ02"
#else
#define PALETTE_BYTES 765
#define ASSET_VERSION "AQ01"
#endif
#ifdef KIT_ASSETS
#include "kit_port.h"
#endif
#ifdef AQ_ART
extern const uint8_t lagoon[], lagoon_end[];
__asm__(
#ifdef __APPLE__
    ".section __TEXT,__const\n.balign 4\n_lagoon:\n.incbin \"" AQ_ART "\"\n_lagoon_end:\n.text\n"
#else
    ".section .rodata.lagoon,\"a\"\n.balign 4\nlagoon:\n.incbin \"" AQ_ART "\"\nlagoon_end:\n.text\n"
#endif
);
#endif
typedef struct {
    int w, h;
    uint32_t *px;
} Skin;
static Skin skin[8];
static const uint8_t *reef;

static uint32_t rgb_at(const uint8_t *p) { return (p[0] << 16) | (p[1] << 8) | p[2]; }
static float unit(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static int channel(int c) { return c < 0 ? 0 : c > 255 ? 255 : c; }
static uint32_t rgb(int r, int g, int b) { return (channel(r) << 16) | (channel(g) << 8) | channel(b); }
static int red(uint32_t c) { return (c >> 16) & 255; }
static int green(uint32_t c) { return (c >> 8) & 255; }
static int blue(uint32_t c) { return c & 255; }

int aq_assets(const uint8_t *bytes, int n) {
#ifdef AQ_ART
    bytes = lagoon;
    n = (int)((uintptr_t)lagoon_end - (uintptr_t)lagoon);
#endif
#ifdef KIT_ASSETS
    size_t asset_size;
    bytes = kp_asset("art/aquarium", &asset_size);
    n = (int)asset_size;
#endif
    if (!bytes || n < 4 || memcmp(bytes, ASSET_VERSION, 4)) return -1;
    int pos = 4;
    for (int i = 0; i < 8; i++) {
        if (n - pos < PALETTE_BYTES + 2) return -1;
        Skin *tex = skin + i;
        tex->w = bytes[pos++];
        tex->h = bytes[pos++];
        const uint8_t *table = bytes + pos;
        pos += PALETTE_BYTES;
        int count = tex->w * tex->h;
        if (count > n - pos || tex->w < 2 || tex->h < 2) return -1;
        free(tex->px);
        tex->px = calloc(count, sizeof(uint32_t));
        if (!tex->px) return -1;
        for (int j = 0; j < count; j++) {
            int k = bytes[pos++];
            if (k > PALETTE_BYTES / 3) return -1;
            if (k) tex->px[j] = 0xff000000 | rgb_at(table + 3 * (k - 1));
        }
        for (;;) {
            if (n - pos < 2) return -1;
            int idx = bytes[pos] | (bytes[pos + 1] << 8);
            pos += 2;
            if (idx == 65535) break;
            if (idx >= count || pos >= n) return -1;
            uint32_t c = tex->px[idx];
            int a = bytes[pos++];
            tex->px[idx] = ((uint32_t)a << 24) | rgb(red(c) * a / 255, green(c) * a / 255, blue(c) * a / 255);
        }
    }
    reef = bytes + pos;
#ifdef KIDS_JPEG
    reef_size = n - pos;
    return reef_size > 0 ? 0 : -1;
#else
    for (int i = 0; i < W * H / 16; i++) {
        if (pos >= n) return -1;
        pos += bytes[pos] == 255 ? 4 : 10;
    }
    return pos == n ? 0 : -1;
#endif
}

void aq_tank(uint32_t *dst, int night) {
#ifdef KIDS_JPEG
    if (kids_decode(dst, W, W, H, reef, reef_size)) {
        memset(dst, 0, W * H * sizeof(*dst));
        return;
    }
#else
    const uint8_t *p = reef;
    for (int y = 0; y < H; y += 4)
        for (int x = 0; x < W; x += 4) {
            uint32_t pal[4];
            int flat = p[0] == 255;
            if (flat) {
                pal[0] = rgb_at(p + 1);
                p += 4;
            } else {
                pal[0] = rgb_at(p);
                pal[3] = rgb_at(p + 3);
                pal[1] = blend(pal[0], pal[3], 85);
                pal[2] = blend(pal[0], pal[3], 171);
                p += 6;
            }
            for (int j = 0; j < 4; j++) {
                unsigned indices = flat ? 0 : *p++;
                for (int i = 0; i < 4; i++) {
                    uint32_t col = pal[indices & 3];
                    indices >>= 2;
                    dst[(y + j) * W + x + i] = col;
                }
            }
        }
#endif
    if (night) for (int i = 0; i < W * H; i++) {
        int r = red(dst[i]), g = green(dst[i]), b = blue(dst[i]);
        dst[i] = rgb((r * 48 + b * 8) / 256, (g * 52 + b * 15) / 256, (b * 119 + g * 10) / 256 + 6);
    }
}

/* Directly interpolate premultiplied samples. Keep alternating bytes in
   independent lanes so dark colours and transparent edges stay neutral. */
static inline uint32_t mix4(uint32_t a, uint32_t b, unsigned f) {
    unsigned m = 0x00ff00ff, t = 256 - f;
    return ((((a & m) * t + (b & m) * f) >> 8) & m) | ((((a >> 8) & m) * t + ((b >> 8) & m) * f) & 0xff00ff00);
}
static inline uint32_t sample(const Skin *tex, int u, int v) {
    if (u < 0 || v < 0 || u >= ((tex->w - 1) << 8) || v >= ((tex->h - 1) << 8)) return 0;
    const uint32_t *p = tex->px + (v >> 8) * tex->w + (u >> 8), *q = p + tex->w;
    return mix4(mix4(p[0], p[1], u & 255), mix4(q[0], q[1], u & 255), v & 255);
}

/* Orthographic triangle rasterizer. Pixel centers on shared edges belong
   to just one face. U,V and the moving illumination are affine per face. */
typedef struct {
    float x, y, u, v, l;
} Vertex;
typedef struct {
    const Skin *tex;
    int r, g, b, fog;
    uint32_t water;
} Material;
static Material material(int i) {
    int dist = 7 + haze * 3 / 10;
    int k = 256 - dist;
    return (Material){skin + i,
                      k * (light == 256 ? 258 : 136) >> 8,
                      k * (light == 256 ? 262 : 158) >> 8,
                      k * (light == 256 ? 277 : 230) >> 8,
                      dist,
                      light == 256 ? 0x047e9a : 0x0b295e};
}
static void face(const Material *m, Vertex a, Vertex b, Vertex c, int side) {
    float det = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (fabsf(det) < .0005f || (side && det * side <= 0)) return;
    if (a.y > b.y) {
        Vertex p = a;
        a = b;
        b = p;
    }
    if (a.y > c.y) {
        Vertex p = a;
        a = c;
        c = p;
    }
    if (b.y > c.y) {
        Vertex p = b;
        b = c;
        c = p;
    }
    int y0 = (int)ceilf(a.y - .5f), y1 = (int)ceilf(c.y - .5f);
    if (y0 < CY0) y0 = CY0;
    if (y1 > CY1) y1 = CY1;
    if (y0 >= y1) return;
    float inv = 1 / (c.y - a.y), t = (b.y - a.y) * inv, dx = b.x - a.x - (c.x - a.x) * t;
    if (fabsf(dx) < .0001f) return;
    float du = (b.u - a.u - (c.u - a.u) * t) / dx, dv = (b.v - a.v - (c.v - a.v) * t) / dx;
    float dl = (b.l - a.l - (c.l - a.l) * t) / dx;
    int iu = (int)(du * 256), iv = (int)(dv * 256), il = (int)(dl * 256);
    for (int y = y0; y < y1; y++) {
        float py = y + .5f, k = (py - a.y) * inv, p = a.x + (c.x - a.x) * k;
        float q =
            py < b.y ? a.x + (b.x - a.x) * (py - a.y) / (b.y - a.y) : b.x + (c.x - b.x) * (py - b.y) / (c.y - b.y);
        int x0 = ceilf(fminf(p, q) - .5f), x1 = ceilf(fmaxf(p, q) - .5f);
        if (x0 < CX0) x0 = CX0;
        if (x1 > CX1) x1 = CX1;
        if (x1 <= x0) continue;
        float d = x0 + .5f - p;
        int u = (int)((a.u + (c.u - a.u) * k + du * d) * 256), v = (int)((a.v + (c.v - a.v) * k + dv * d) * 256);
        int l = (int)((a.l + (c.l - a.l) * k + dl * d) * 256);
        for (int x = x0; x < x1; x++, u += iu, v += iv, l += il) {
            uint32_t col = sample(m->tex, u, v);
            int alpha = col >> 24;
            if (alpha < 3) continue;
            int br = l >> 8, fog = alpha * m->fog >> 8;
            uint32_t *o = out + y * W + x;
            int r = (red(col) * m->r * br >> 16) + (red(m->water) * fog >> 8);
            int g = (green(col) * m->g * br >> 16) + (green(m->water) * fog >> 8);
            int bl = (blue(col) * m->b * br >> 16) + (blue(m->water) * fog >> 8);
            if (alpha < 255) {
                r += red(*o) * (256 - alpha) >> 8;
                g += green(*o) * (256 - alpha) >> 8;
                bl += blue(*o) * (256 - alpha) >> 8;
            }
            *o = rgb(r, g, bl);
        }
    }
}
static void patch(const Material *m, Vertex a, Vertex b, Vertex c, Vertex d, int side) {
    face(m, a, b, c, side);
    face(m, a, c, d, side);
}
