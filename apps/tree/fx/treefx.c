/* The garden is regenerated only when the tree or light changes. All
   geometry uses local random streams so growth never reshuffles the crown. */
#define KFX_CUSTOM
#include "kidfx.c"
#include "treefx.h"
#ifdef KIT_ASSETS
#include "kit_port.h"
#endif
#ifdef TREE_ART
extern const uint8_t meadow[], meadow_end[];
__asm__(
#ifdef __APPLE__
    ".section __TEXT,__const\n.balign 4\n_meadow:\n.incbin \"" TREE_ART "\"\n_meadow_end:\n.text\n"
#else
    ".section .rodata.meadow,\"a\"\n.balign 4\nmeadow:\n.incbin \"" TREE_ART "\"\nmeadow_end:\n.text\n"
#endif
);
#endif

enum { APPLE, CHERRY, OAK };
#define TAU 6.2831853f
#define SOIL 287
#define PIT 325
static uint32_t *canvas;
static float age, sun;
static int kind;
static uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    return x ^ (x >> 16);
}
static float randf(uint32_t x) { return (hash32(x) >> 8) * (1.f / 16777216); }
static float sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float ramp(float a, float b, float x) {
    float t = sat((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}
static float grow(float a, float b) { return ramp(a, b, age); }
static int byte(int a) { return a < 0 ? 0 : a > 255 ? 255 : a; }
static uint32_t rgb(int r, int g, int b) { return (byte(r) << 16) | (byte(g) << 8) | byte(b); }
static uint32_t tint(uint32_t c, float k) { return rgb(((c >> 16) & 255) * k, ((c >> 8) & 255) * k, (c & 255) * k); }
static uint32_t mix(uint32_t a, uint32_t b, float t) { return blend(a, b, (int)(256 * sat(t))); }
static void pixel(int x, int y, uint32_t c, float opacity) {
    if ((unsigned)x >= W || (unsigned)y >= H || opacity <= 0) return;
    uint32_t *p = canvas + y * W + x;
    *p = opacity >= 1 ? c : blend(*p, c, (int)(opacity * 256));
}
/* Smooth elliptical footprint for shadows and reflected light. */
static void haze(float x, float y, float w, float h, uint32_t col, float amount) {
    if (w < .1f || h < .1f) return;
    for (int j = y - h; j <= y + h; j++) {
        float v = (j - y) / h;
        for (int i = x - w; i <= x + w; i++) {
            float u = (i - x) / w, f = 1 - u * u - v * v;
            if (f > 0) pixel(i, j, col, f * f * amount);
        }
    }
}
static void ball(float x, float y, float w, float h, uint32_t c, float shine) {
    if (w < .3f || h < .3f) return;
    for (int j = y - h - 1; j <= y + h + 1; j++)
        for (int i = x - w - 1; i <= x + w + 1; i++) {
            float u = (i - x) / w, v = (j - y) / h, r = 1 - u * u - v * v;
            if (r < -.5f) continue;
            float z = sqrtf(fmaxf(0, r)), e = sat(.62f * z - .51f * u - .61f * v);
            float l = .5f + .62f * e + .15f * sat(-u - v);
            float spec = sat(1 - 9 * ((u + .37f) * (u + .37f) + (v + .48f) * (v + .48f)));
            pixel(i, j, mix(tint(c, l), 0xfffce5, shine * spec * spec), .5f + r * w * .54f);
        }
}
/* A tapered swept section. Across the axis, approximate round diffuse
   shading and longitudinal bark ridges. Thin root hairs use area coverage. */
static void tube(float x, float y, float X, float Y, float a, float b, uint32_t c, float grain) {
    float dx = X - x, dy = Y - y, len = sqrtf(dx * dx + dy * dy);
    if (len < .01f) return;
    dx /= len;
    dy /= len;
    float R = fmaxf(a, b) + 1;
    for (int j = fminf(y, Y) - R; j <= fmaxf(y, Y) + R; j++) {
        for (int i = fminf(x, X) - R; i <= fmaxf(x, X) + R; i++) {
            float s = (i - x) * dx + (j - y) * dy, t = fminf(len, fmaxf(0, s));
            float u = (i - x) * dy - (j - y) * dx;
            float radius = a + (b - a) * (t / len);
            float mask = radius + .5f - sqrtf(u * u + (s - t) * (s - t));
            if (mask <= 0) continue;
            float z = u / (radius + .2f);
            float value = .91f + .35f * z * (dx - dy) - .29f * z * z;
            if (grain > 0) value += grain * (.18f * sinf(u * 2.8f + .3f * s) + .34f * (randf(i + j * W) - .5f));
            pixel(i, j, tint(c, value), fminf(mask, 2 * radius));
        }
    }
}
static void limb(float x, float y, float X, float Y, float a, float b, float bend, uint32_t c, uint32_t id,
                 float rough) {
    int steps = 4 + (int)((fabsf(X - x) + fabsf(Y - y)) * .12f);
    float px = x, py = y, r = a;
    for (int i = 1; i <= steps; i++) {
        float t = (float)i / steps, arc = 4 * t * (1 - t);
        float xx = x + t * (X - x) + arc * (bend + (randf(id + i) - .5f) * rough);
        float yy = y + t * (Y - y) + arc * ((randf(id + 20 + i) - .5f) * rough + .16f * bend);
        if (y >= SOIL)
            yy += arc * (.064f * fabsf(X - x) * sinf(t * 7 + id % 7) + .032f * fabsf(X - x) * sinf(t * 15 + id % 5));
        float rr = b + (a - b) * (1 - t) * (1 - .25f * t);
        if (y >= SOIL && a < 2 && fabsf(x - 400) > 9)
            tube(px + 1, py + 1.6f, xx + 1, yy + 1.6f, r + .55f, rr + .55f, 0x211309, 0);
        tube(px, py, xx, yy, r, rr, c, a > 1.8f ? .92f : .15f);
        px = xx;
        py = yy;
        r = rr;
    }
}
static void roots(uint32_t id, float x, float y, float dx, float dy, float r, int depth) {
    float X = x + dx, Y = y + dy;
    if (Y > 449) Y = 449;
    float bend = (randf(id) - .5f) * .25f * dy;
    uint32_t col = mix(0xe4c593, 0x92603a, sat((r - 1) * .25f));
    limb(x, y, X, Y, r, r * .14f, bend, col, id, fminf(5, r + .62f));
    if (depth == 0 || r < .18f) return;
    for (int j = 0; j < 5; j++) {
        uint32_t n = hash32(id + j);
        float t = .17f + .185f * j, xx = x + t * dx + 4 * t * (1 - t) * bend,
              yy = y + t * (Y - y) + .64f * t * (1 - t) * bend;
        yy += 4 * t * (1 - t) * fabsf(dx) * (.064f * sinf(t * 7 + id % 7) + .032f * sinf(t * 15 + id % 5));
        float len = (fabsf(dx) + dy) * (.12f + .24f * randf(n + 1));
        float xxv = dx * .13f + len * (j % 2 ? 1 : -1) * (.4f + randf(n + 3));
        roots(n, xx, yy, xxv, len * (.4f + randf(n + 4)), r * (.32f + .12f * randf(n + 2)), depth - 1);
    }
}

static void kernel(void) {
    float k = (1 + .26f * grow(0, .033f)) * (1 - grow(.095f, .22f)), w = 22 * k, h = (kind == CHERRY ? 19 : 13) * k;
    if (w < .5f) return;

    float gap = 2.8f * grow(.018f, .045f) * sat(k);
    for (int y = PIT - 28; y <= PIT + 28; y++)
        for (int x = 364; x <= 436; x++) {
            float u = (x - 400 + .34f * (y - PIT)) / w, v = (y - PIT - .25f * (x - 400)) / h;
            if (fabsf(u) > 1) continue;
            float split = .09f * sinf(10 * u) + .04f * sinf(25 * u) + u * .18f;
            float side = v < split ? -1 : 1;
            float z2 = 1 - u * u - v * v * (kind == APPLE ? 1.25f + .69f * u : 1);
            if (z2 < 0) continue;
            float z = sqrtf(z2), q = sat(.62f * z - .61f * v - .42f * u);
            float grain = randf(x + y * W) * .094f + .032f * sinf(35 * v + u * 3 + z * 3);
            uint32_t col = kind == CHERRY ? 0xe3b674 : kind == OAK ? 0xb26a2a : 0xb95923;
            if (kind == OAK && u < -.44f + .07f * v) col = 0x715134;

            uint32_t c = tint(col, .37f + .8f * q + grain);
            c = mix(c, 0xffdfae, .86f * powf(q, 12));
            if (z < .35f && v < 0) c = mix(c, 0xffbc66, .6f);
            float edge = fabsf(v - split) * h;
            if (edge < gap) {
                c = mix(0x7d4120, 0xf3ce85, sat(.7f + side * .29f + grain));
                c = tint(c, .48f + .52f * z);
            }
            pixel(x, y, c, .5f + z2 * w);
        }
}
/* A curved, folded blade in local coordinates. Large young leaves show
   lateral veins. Oaks have rounded lobes and cherry leaves are narrower. */
static void leaf(float x, float y, float a, float len, float width, float lightness) {
    if (len < 1 || width < .25f) return;
    float dx = cosf(a), dy = sinf(a);
    float cx = x + .5f * len * dx, cy = y + .5f * len * dy;
    int rx = (int)(fabsf(dx) * len * .5f + width + 2), ry = (int)(fabsf(dy) * len * .5f + width + 2);
    uint32_t shade = kind == CHERRY ? 0x0b3121 : 0x102c16;
    uint32_t mid = kind == OAK ? 0x64852e : kind == CHERRY ? 0x39803a : 0x50891b;
    uint32_t c = lightness < .5f ? mix(shade, mid, 2 * lightness) : mix(mid, 0xc6dc38, 2 * lightness - 1);
    for (int j = cy - ry; j <= cy + ry; j++)
        for (int i = cx - rx; i <= cx + rx; i++) {
            float t = ((i - x) * dx + (j - y) * dy) / len;
            if (t < 0 || t > 1) continue;
            float v = (j - y) * dx - (i - x) * dy - .4f * width * 4 * t * (1 - t);
            float r = 4 * t * (1 - t) * width * (1.15f - .34f * t);
            if (kind == OAK) r *= 1 + .23f * cosf(t * 26);
            if (fabsf(v) > r + .5f) continue;
            float l = .82f + .22f * t + (v * dx < 0 ? .17f : -.11f);
            if (width > 4) {
                float vein = fabsf(sinf((t - .43f * fabsf(v) / len) * 19));
                l += .25f * sat(1 - vein * 4);
            }
            uint32_t col = tint(c, l);
            if (width > 1.6f) col = mix(col, 0xe0e983, sat(.78f - fabsf(v)) * .61f);
            pixel(i, j, col, r + .5f - fabsf(v));
        }
}
static void blossom(float x, float y, float r, uint32_t id) {
    if (r < .4f) return;
    float turn = randf(id) * TAU;
    for (int i = 0; i < 5; i++) {
        float a = turn + i * (TAU / 5);
        uint32_t c = kind == CHERRY ? 0xffa3c4 : 0xffdfeb;
        ball(x + cosf(a) * r, y + sinf(a) * r, r * .91f, r * .96f, mix(c, 0xfff8ed, randf(id + i) * .75f), 0);
    }
    ball(x, y, .54f * r, .54f * r, 0xffb434, .5f);
}
static void fruit(float x, float y, float r, float ripe) {
    tube(x + 1, y - r - 3, x, y, .66f, .48f, 0x634129, 0);
    uint32_t c = mix(0xbad143, kind == OAK ? 0xd89242 : kind == CHERRY ? 0xb4112f : 0xf12912, ripe);
    if (kind == OAK) {
        ball(x, y, .78f * r, r, c, .3f);
        ball(x, y - r * .58f, .87f * r, r * .46f, 0x956134, .1f);
    } else {
        ball(x, y, r, .97f * r, c, .8f);
        haze(x, y - r * .77f, r * .44f, r * .29f, 0x451d0c, .85f);
    }
}
static float crown, spread;
typedef struct {
    float x, y, a, length;
} Shoot;
static Shoot shoots[96];
static int nshoots;

static uint32_t bark;
static void cluster(float x, float y, uint32_t id, int layer, float size) {
    float brightness = .30f + (170 - y) * .0026f + (400 - x) * .0009f + .25f * (randf(id) - .5f) + layer * .05f;
    float r = (15 + randf(id + 8) * 13) * size;
    for (int i = 0; i < 50; i++) {
        uint32_t n = hash32(id + i);
        float a = randf(n) * TAU, dist = sqrtf(randf(n + 1));
        float u = cosf(a) * dist, v = sinf(a) * dist;
        float len = (4 + 7 * randf(n + 5)) * size;
        float l = brightness + .46f * (randf(n + 2) - .5f) - v * .29f - u * .13f;
        leaf(x + u * r, y + v * r * .82f, a + randf(n + 3) * 2 - 1, len, len * (.13f + .14f * randf(n + 4)), l);
    }
    if (size > .6f && nshoots < 96) {
        float a = TAU * randf(id + 461);
        shoots[nshoots++] = (Shoot){x + cosf(a) * r * .89f, y + sinf(a) * r * .7f, a, 10 * size};
    }
    float bloom = grow(.66f, .70f) * (1 - grow(.76f, .81f));
    if (kind != OAK) {
        for (int i = 0; i < (kind == CHERRY ? 16 : 5); i++) {
            float dx = randf(id + 60 + 2 * i) - .5f, dy = randf(id + 61 + 2 * i) - .5f;
            blossom(x + dx * r * 1.45f, y + dy * r, bloom * (1.2f + randf(id + 40 + i) * 1.8f), id + i);
        }
    } else if (bloom > .01f) {
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 7; j++)
                ball(x + i * 4 + sinf(j * .5f), y + 1.6f * j, bloom, bloom * 1.5f, 0xded060, .1f);
    }
    if (layer && age > .76f && randf(id + 71) > .48f + .52f * grow(.93f, .995f)) {
        float r = grow(.76f, .82f) * (kind == APPLE ? 7 : 4);
        if (r < .4f) return;
        fruit(x, y + 8, r, grow(.8f, .92f));
        if (kind == CHERRY) fruit(x + 7, y + 5, r, grow(.8f, .92f));
    }
}
/* Fan out from the trunk into scaffolds, laterals and clusters on short
   fruiting spurs. Depth layers interleave the twigs with their leaves. */
static void scaffold(float x, float y, float dx, float dy, float r, int layer, uint32_t id) {
    float X = x + dx, Y = y + dy;
    float jointX = x + dx * .42f + (randf(id) - .5f) * spread * 17, jointY = y + dy * .60f;
    limb(x, y, jointX, jointY, r, r * .64f, -dx * .08f, bark, id, 3 * spread);
    limb(jointX, jointY, X, Y, r * .64f, .65f, dx * .1f, bark, id + 1, 3 * spread);
    for (int i = 0; i < 8; i++) {
        uint32_t n = hash32(id + 18 + i);
        float a = (i + randf(n) * .65f) * TAU / 8, t = i < 2 ? .56f : 1;
        float px = jointX + (X - jointX) * t, py = jointY + (Y - jointY) * t;
        float x1 = px + cosf(a) * (14 + randf(n + 3) * 25) * spread, y1 = py + (sinf(a) * 24 - 7) * spread;
        limb(px, py, x1, y1, 1.6f * spread, .52f * spread, 4 * spread, bark, n, 2 * spread);
        cluster(x1, y1, n, layer, spread * (.78f + .42f * randf(n + 1)));
    }
}
static void plant(uint32_t seed) {
    float girth = grow(.2f, .73f), young = grow(.073f, .117f);
    crown = grow(.113f, .655f);
    spread = grow(.22f, .69f);
    float root = grow(.03f, .076f);
    float husk = (1 - grow(.095f, .22f));
    haze(400, PIT + 6, husk * 49, husk * 36, 0x100800, .88f);
    float radius = 2 + 9 * girth;
    bark = mix(0x95cf3b, kind == CHERRY ? 0x763d29 : 0x82512d, grow(.21f, .43f));
    haze(400, SOIL - 4, 35 + 174 * crown, 4 + 16 * crown, 0x17210b, .69f * young);
    haze(400 + 72 * crown, SOIL - 14, 166 * crown, 30 * crown, 0x162410, .36f);
    roots(seed, 400, PIT, 9 * root, root * (51 + 65 * crown), root * (3 + 2 * girth), 3);
    for (int i = 0; i < 10; i++) {
        uint32_t id = hash32(seed + i);
        float k = grow(.071f + i * .016f, .53f + i * .019f), d = i / 2;
        if (k <= 0) continue;
        float dx = (i % 2 ? 1 : -1) * (181 - 32 * d + randf(id) * 38), dy = 33 + d * 18 + randf(id + 1) * 22;
        roots(id, 400, PIT - (21 - d * 4) * young, dx * k, dy * k, (5.4f - d * .39f) * k, 3);
    }
    if (young > 0) {
        limb(400, PIT, 400, PIT - (PIT - SOIL) * grow(.073f, .093f), radius * .54f, radius, -6 * (1 - crown),
             mix(0xc7e878, 0x966340, girth), seed, 1);
    }
    kernel();
    if (age < .09f) return;
    /* The hypocotyl arches up before the cotyledons unfold. */
    float arch = grow(.09f, .104f) * (1 - grow(.105f, .126f));
    if (arch > 0) {
        float tip = SOIL - 32 * grow(.09f, .135f);
        limb(400, tip, 400 + 13 * arch, tip + 4 * arch, 1.9f, 1.28f, 2, 0xc6e660, seed, 0);
        ball(400 + 13 * arch, tip + 7 * arch, 2.5f * arch, 5 * arch, 0xa3d136, .5f);
    }
    float start = grow(.09f, .135f), height = start * 32 + crown * 104 + 35 * grow(.13f, .31f);
    float x = 400 + 10 * (randf(seed) - .5f), y = SOIL - height;
    float fork = SOIL - height * .35f;
    if (spread > 0)
        for (int j = 0; j < 5; j++) {
            uint32_t id = hash32(seed + j + 19);
            float dx = (j - 2) * 49 + (randf(id) - .5f) * 20;
            scaffold(400, fork, dx * spread, (y - fork) + (fabsf(dx) * .57f - 15 + 17 * randf(id + 7)) * spread,
                     radius * .5f, 0, id);
        }
    limb(400, SOIL, 400, fork, radius * 1.25f, radius * .81f, -4 * crown, bark, seed + 5, 3 * crown);
    limb(400, fork, x, y, radius * .81f, radius * .21f, 6 * crown, bark, seed, 3 * crown);
    for (int i = 0; i < 5; i++) {
        float dir = (i - 2) * 9 * girth;
        limb(400 + dir * .3f, SOIL - 16 * girth, 400 + dir, SOIL + 10 * girth, 3 * girth, .5f, 2 * girth, bark,
             seed + i, 1);
    }
    if (spread > 0)
        for (int j = 0; j < 6; j++) {
            uint32_t id = hash32(seed + j + 476);
            float dx = (j - 2.5f) * 39 + (randf(id) - .5f) * 20;
            scaffold(400, fork, dx * spread, (y - fork) + (fabsf(dx) * .4f + 17 + randf(id + 1) * 24) * spread,
                     radius * .54f, 1, id);
        }
    if (age < .54f) {
        float k = start * (1 - grow(.29f, .54f));
        for (int i = 0; i < 12; i++) {
            float z = grow(.091f + i * .014f, .137f + i * .014f) * k;
            float t = .063f * i;
            float px = x + (400 - x) * t, py = y + t * height;
            float a = -.79f + randf(seed + 14 + i) * 1.06f;
            if (i % 2) a = TAU * .5f - a;
            float l = (i < 2 ? 41 : 37) * z;
            tube(px, py, px + l * .22f * cosf(a), py + l * .22f * sinf(a), z, z * .6f, 0x76ae28, 0);
            leaf(px + l * .18f * cosf(a), py + l * .18f * sinf(a), a, l, l * .27f, .8f - .029f * i);
        }
    }
    for (int i = 0; i < 52; i++) {
        float dx = (randf(seed + i) - .5f) * 52;
        tube(400 + dx, SOIL - 1, 400 + dx + randf(seed + i + 111) * 9 - 5, SOIL - 4 - 12 * randf(seed + i + 18), .82f,
             .08f, mix(0x4a6407, 0xc3cd28, randf(seed + i + 519)), 0);
    }
}
static uint32_t read_rgb(const uint8_t *p) { return (p[0] << 16) | (p[1] << 8) | p[2]; }
int tree_scene(uint32_t *dst, const uint8_t *p, int bytes, int species, uint32_t seed, float g, float day, float hour) {
#ifdef TREE_ART
    p = meadow;
    bytes = (int)((uintptr_t)meadow_end - (uintptr_t)meadow);
#endif
#ifdef KIT_ASSETS
    size_t asset_size;
    p = kp_asset("art/tree", &asset_size);
    bytes = (int)asset_size;
#endif
    if (!p || bytes != W * H / 16 * 10) return -1;
    nshoots = 0;
    canvas = dst;
    kind = species;
    sun = day;
    age = g;
    for (int j = 0; j < H; j += 4)
        for (int i = 0; i < W; i += 4) {
            uint32_t a = read_rgb(p), b = read_rgb(p + 3), pal[4] = {a, blend(a, b, 85), blend(a, b, 171), b};
            for (int y = 0; y < 4; y++)
                for (int x = 0; x < 4; x++) dst[(y + j) * W + x + i] = pal[(p[6 + y] >> (2 * x)) & 3];
            p += 10;
        }
    if (day < .5f)
        for (int i = 0; i < 140; i++) {
            float x = randf(i) * W, y = randf(i + 231) * 113;
            haze(x, y, 1.4f, 1.4f, 0xffffff, 1 - 2 * day);
        }
    float t = day > .1f ? sat((hour - 5.5f) / 15) : sat(fmodf(hour + 4, 24) / 10);
    float x = 103 + 592 * t, y = 141 - 99 * sinf(t * TAU * .5f);
    float arc = ramp(284, 359, x) * (1 - ramp(432, 512, x));
    y = y * arc + (1 - arc) * (101 + 38 * fabsf(t - .5f));
    if (day <= .1f) {
        haze(x, y, 49, 49, 0xd2ebff, .31f);
    }
    if (day > .1f) {
        haze(x, y, 121, 121, 0xffefb0, .33f);
        haze(x, y, 54, 54, 0xffefb8, .78f);
        haze(x, y, 26, 26, 0xffffdc, 1.67f);
        haze(x, y, 14, 14, 0xfffee2, 8);
    }
    if (day <= .1f) {
        ball(x, y, 13, 13, 0xf3ffff, .13f);
        for (int i = 0; i < 21; i++) haze(x + randf(i) * 16 - 8, y + randf(i + 43) * 16 - 8, 2, 2, 0x8997ac, .34f);
    }
    plant(seed);
    /* Cool skylight, a warm low sun, and a softer falloff underground. */
    for (int j = 0; j < H; j++) {
        float dusk = 4 * day * (1 - day) * sat(1 - abs(j - 132) * .007f);
        float shade = .81f * (1 - ramp(39, 127, j)) + .78f * ramp(421, 485, j);
        for (int i = 0; i < W; i++) {
            uint32_t c = dst[j * W + i];
            float r = (c >> 16) & 255, l = (c >> 8) & 255, b = c & 255;
            float f = 1 - .43f * ramp(260, 320, j);
            if (j < SOIL) f *= 1 - .17f * ramp(0, 55, l - b);
            c = rgb(r * (1 - .84f * (1 - day) * f) + dusk * 99, l * (1 - .72f * (1 - day) * f) + dusk * 29,
                    b * (1 - .52f * (1 - day) * f) + (1 - day) * f * 10 - dusk * 19);
            if (day <= .1f && (i - x) * (i - x) + (j - y) * (j - y) < 13 * 13 && b > 96 && l > 91)
                c = mix(c, rgb(r, l, b), .91f);
            float edge = .93f * (1 - ramp(257, 384, i));
            dst[j * W + i] = mix(c, 0x071526, shade * (j > 300 ? 1 : edge));
        }
    }
    return 0;
}
/* Moving fruit use the same lighting and profile as fruit on the branch.
   The compositor may replay this operation in several horizontal bands. */
static void kfx_custom_draw(int type, const float *p, const int *box) {
    if (type == 1) {
        float x = p[0], y = p[1], r = p[2];
        uint32_t c = lit(kind == APPLE ? 0xf12912 : kind == CHERRY ? 0xb4112f : 0xd89242, light);
        for (int j = box[1]; j < box[3]; j++) {
            if (j < out_y0 || j >= out_y1) continue;
            for (int i = box[0]; i < box[2]; i++) {
                float u = (i - x) / r, v = (j - y) / r, s = 1 - u * u - v * v;
                if (s < 0) continue;
                float k = .53f + .66f * sat(.64f * sqrtf(s) - .54f * u - .55f * v);
                uint32_t color = tint(c, k);
                if (kind == OAK && v < -.35f) color = lit(0x855634, light);
                float spec = sat(1 - 12 * ((u + .37f) * (u + .37f) + (v + .48f) * (v + .48f)));
                *OUT(i, j) = mix(color, 0xffecce, spec * .77f);
            }
        }
        return;
    }
    for (int j = box[1]; j < box[3]; j++) {
        if (j < out_y0 || j >= out_y1 || j < 80 || j > 140) continue;
        for (int i = box[0]; i < box[2]; i++) {
            uint32_t *d = OUT(i, j);
            if ((*d & 255) < ((*d >> 8) & 255) || ((*d >> 16) & 255) > 217 || i < 65 || i > 740) continue;
            float u = (i - p[0]) / p[2], v = (j - p[1]) * .06f;
            float f = 1 - u * u - v * v;
            if (f <= 0) continue;
            *d = mix(*d, lit(type ? 0x455769 : 0xfffdf0, light),
                     f * f * (type ? .73f : .24f) * ramp(79, 106, j) * (1 - ramp(118, 140, j)) * ramp(65, 100, i) *
                         (1 - ramp(700, 740, i)));
        }
    }
}
/* Articulated wings, a brief glide, then a climb over the flowers. */
static void butterfly(float t) {
    float x = 394 - 315 * cosf(.21f * t) + 21 * sinf(1.8f * t);
    float y = 210 + 28 * cosf(.71f * t) + 9 * sinf(2.59f * t) + 3 * cosf(t * 3.74f);
    float flap = .53f + .47f * sinf(t * 16 + 2 * sinf(t * 4));
    float span = 1.2f + flap * 7;
    kfx_group();
    for (int s = -1; s <= 1; s += 2) {
        float a = s * .42f;
        kfx_ell(x + s * .6f * span, y + 1, .52f * span, 4, a, 0x231a18);
        kfx_ell(x + s * .6f * span, y + .8f, .38f * span, 3, a, 0xf39619);
        kfx_ell(x + s * .72f * span, y - 3, .59f * span, 6.3f, a, 0x271b16);
        kfx_ell(x + s * .64f * span, y - 3, .41f * span, 4.9f, a, 0xffab22);
        kfx_line(x, y, x + s * span, y - 6, .65f, 0x462213);
        kfx_ell(x + s * span, y - 7, .81f, .9f, a, 0xfffadb);
        kfx_line(x, y - 2, x + s * 2, y - 6, .48f, 0x281912);
    }
    kfx_ell(x, y, 1.05f, 3.7f, 0, 0x211813);
}
static void breeze(float seconds) {
    for (int i = 0; i < nshoots; i++) {
        const Shoot *s = &shoots[i];
        float a = s->a + .21f * sinf(seconds * 2.5f + s->x * .045f) + .13f * sinf(seconds * 5.4f + i);
        float dx = cosf(a), dy = sinf(a);
        float len = s->length;
        uint32_t col = mix(0x386214, 0xa1ba32, sat(.61f + .33f * cosf(a) + .13f * sinf(seconds * 2 + i)));
        kfx_group();
        float points[12];
        for (int j = 0; j < 6; j++) {
            float u = len * .5f * (1 + cosf(j * TAU / 6));
            float v = len * .19f * sinf(j * TAU / 6);
            points[j * 2] = s->x + u * dx - v * dy;
            points[j * 2 + 1] = s->y + u * dy + v * dx;
        }
        kfx_poly(points, 6, col);
        kfx_line(s->x, s->y, s->x + len * dx, s->y + len * dy, .51f, mix(col, 0xffff9f, .53f));
    }
}

void tree_air(float seconds, const float *clouds, int rain) {
    for (int i = 0; i < 3 + rain * 2; i++) {
        int storm = i >= 3;
        float w = storm ? 290 : clouds[4 * i + 3], x = storm ? 180 + (i - 3) * 244 : clouds[4 * i],
              y = storm ? 114 : clouds[4 * i + 1];
        kfx_group();
        for (int j = 0; j < 11; j++) {
            float cx = x + j * w * .09f, cy = y + 12 * randf(68 * i + j) + abs(j - 5) * 1.5f;
            kfx_custom(storm ? 2 : 0, cx - w * .22f, cy - 18, cx + w * .22f, cy + 18, cx, cy, w * .22f, 0);
        }
    }
    breeze(seconds);
    if (rain) return;
    if (sun > .54f) butterfly(seconds);
    if (sun > .35f)
        for (int i = 0; i < 4; i++) {
            float x = fmodf(seconds * 23, 1460) - 120 - i * 21, y = 127 + 6 * sinf(x * .012f) + 7 * sinf(i * 6.83f);
            if (x < 1 || x >= 799 || (age > .315f && fabsf(x - 400) < 185 * spread + 45)) continue;
            kfx_group();
            for (int s = -1; s <= 1; s += 2) {
                float h = 2 * sinf(seconds * 7 + i * 2);
                kfx_line(x, y, x + s * 2, y - 1 + h * .5f, .95f, 0x273c46);
                kfx_line(x + s * 2, y - 1 + h * .5f, x + s * 4.7f, y + h, .76f, 0x273c46);
            }
        }
    for (int i = 0; i < 27; i++) {
        float x = fmodf(800 * randf(i) + seconds * (1 + randf(i + 527) * 3), 800) + 6 * sinf(seconds * .66f + i);
        float y = 182 + 90 * randf(i + 201) + 6 * sinf(seconds * .93f + i);
        float a = sat(.4f + .59f * sinf(i + seconds * .88f));
        kfx_group();
        kfx_shade(512);
        kfx_alpha(a * 46);
        kfx_ell(x, y, 3.8f, 3.8f, 0, 0xffdb51);
        kfx_alpha(a * 223);
        kfx_ell(x, y, sun < .4f ? 1.45f : .8f, 1, 0, 0xfff6af);
    }
    kfx_alpha(256);
    kfx_shade(256);
}
void tree_drop(int species, float x, float y, int grounded) {
    float r = species == APPLE ? 7 : 4;
    kfx_group();
    if (grounded) {
        kfx_alpha(114);
        kfx_ell(x + 1, y + r, r * 1.3f, 2, 0, 0x211304);
        kfx_alpha(256);
    }
    kfx_line(x, y, x + 2, y - r - 3, 1, 0x462311);
    kfx_custom(1, x - r, y - r, x + r + 1, y + r + 1, x, y, r, 0);
}
void tree_bee(float x, float y, float phase) {
    kfx_group();
    kfx_ell(x, y, 5, 3.2f, 0, 0x341a09);
    for (int i = -2; i <= 2; i += 3) kfx_ell(x + i, y - .2f, 1, 2.9f, 0, 0xffb723);
    kfx_ell(x + 4, y, 2.1f, 2.4f, 0, 0x20190d);
    kfx_alpha(177);
    kfx_ell(x - 1, y - 3, 2, 3.4f + sinf(phase * 37), -.8f, 0xfffefd);
    kfx_ell(x + 1, y - 3, 1.6f, 3.3f + cosf(phase * 37), .4f, 0xe0f7ff);
    kfx_alpha(256);
}
void tree_worm(float x, float y, float phase, float dir) {
    kfx_group();
    for (int j = 0; j < 2; j++)
        for (int i = 27; i >= 0; i--) {
            float xx = x - dir * i * 1.58f, yy = y + sinf(phase * 3 - i * .32f) * 3.5f;
            float r = 1.4f + 1.67f * sinf(1.2f + i * .06f) + (i >= 6 && i <= 9 ? .66f : 0);
            if (!j) {
                kfx_alpha(142);
                kfx_ell(xx, yy + 1.3f, r + 1, r + 1, 0, 0x140a06);
                kfx_alpha(256);
                continue;
            }
            kfx_ell(xx, yy, 2, r, 0, 0x703427);
            kfx_ell(xx, yy - .57f, 1.62f, r * .74f, 0, i >= 6 && i <= 9 ? 0xe09877 : 0xc57261);
            kfx_ell(xx - .3f, yy - r * .53f, .61f, .64f, 0, 0xffc199);
        }
}
