/* Orthographic miniature renderer. Geometry is shared by recipe icons and
   full models. Material tiles are generated once, entirely offline. */
#include "kidfx.c"
#include "voxelfx.h"
#ifdef KIT_ASSETS
#include "kit_port.h"
#endif
#ifdef VOXEL_ART
extern const uint8_t bench[], bench_end[];
__asm__(
#ifdef __APPLE__
    ".section __TEXT,__const\n.balign 4\n_bench:\n.incbin \"" VOXEL_ART "\"\n_bench_end:\n.text\n"
#else
    ".section .rodata.bench,\"a\"\n.balign 4\nbench:\n.incbin \"" VOXEL_ART "\"\nbench_end:\n.text\n"
#endif
);
#endif
enum { WATER = NMATERIALS, EARTH, CUT_SNOW, CUT_SAND, MATERIAL_COUNT };
#define TEX 48
static uint32_t (*tiles)[TEX][TEX];
static int limit(int c) { return c < 0 ? 0 : c > 255 ? 255 : c; }
static uint32_t rgb(int r, int g, int b) { return (limit(r) << 16) | (limit(g) << 8) | limit(b); }
static float sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static uint32_t mix(uint32_t a, uint32_t b, float f) { return blend(a, b, (int)(sat(f) * 256)) & 0xffffff; }
static uint32_t mul(uint32_t c, float v) { return rgb(((c >> 16) & 255) * v, ((c >> 8) & 255) * v, (c & 255) * v); }
static uint32_t hash(uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352d;
    n ^= n >> 15;
    n *= 0x846ca68b;
    return n ^ (n >> 16);
}
static float randf(uint32_t n) { return (hash(n) >> 8) * (1.f / 16777216); }
static float sq(float a) { return a * a; }
static float fract(float x) { return x - floorf(x); }
static int metal(int m) {
    return m == COPPER_INGOT || m == BLOCK_OF_COPPER || m == GOLD_INGOT || m == BLOCK_OF_GOLD || m == IRON_INGOT ||
           m == BLOCK_OF_IRON;
}
static uint32_t texel(int m, int x, int y) {
    static const uint32_t colors[MATERIAL_COUNT] = {
        0x895436, 0xcb8747, 0x9c9b98, 0x888886, 0xec8d60, 0xd27a4f, 0xbfb79a, 0xe4bb7b, 0x62432e, 0x986038,
        0xaf4f34, 0xbe5236, 0xe9c68a, 0xe1b573, 0xd67d47, 0xc55d32, 0xe4edf4, 0xe2eef7, 0x419c98, 0x91ecdf,
        0x338780, 0xffedab, 0xffffff, 0xe8ded0, 0xb3babd, 0xb0b6bc, 0xf0b53b, 0xe9a534, 0x304fa7, 0x2e5696,
        0x827c78, 0x848786, 0x77932d, 0x239ca3, 0x6f492e, 0xdae9f2, 0xdcac6b};
    uint32_t c = colors[m], seed = y * 173 + x;
    float u = (x + .5f) / TEX, v = (y + .5f) / TEX;
    float n = randf(seed) - .5f, fine = randf(x / 2 + y / 2 * 211) - .5f;
    float l = 1 + .108f * n;
    if (m == OAK_PLANKS || m == BIRCH_PLANKS || m == SPRUCE_PLANKS) {
        int row = y / 16;
        float knot = sqrtf(sq((u - .27f) * 3) + sq((v - .46f) * 6));
        float grain = v * 48 + row * 9 + .63f * sinf(u * 5 + row) + .55f * sinf(knot * 4) / (1 + knot);
        l += .08f * sinf(grain * 1.69f) + .06f * sinf(grain * 4) + .26f * (randf(row + 91) - .5f) -
             .46f * sat(1 - knot * 3);
        if (y % 16 == 0) l *= .65f;
        if (y % 16 == 1) l *= 1.2f;
    } else if (m == OAK_LOG || m == BIRCH_LOG || m == SPRUCE_LOG) {
        l += .16f * sinf(x * 2 + v) + .24f * (randf(x) - .5f);
    } else if (m == BRICKS || m == STONE_BRICKS || m == PRISMARINE) {
        int h = m == BRICKS ? 12 : 24, w = m == BRICKS ? 24 : 48;
        int row = y / h, xx = x + (row % 2) * w / 2;
        l += .33f * (randf(row * 6 + xx / w) - .5f) + fine * .11f;
        if (xx % w == 0 || y % h == 0) c = m == BRICKS ? 0xc19475 : 0x56504a;
        if (xx % w == 1 || y % h == 1) l *= 1.21f;
        if (xx % w == w - 1 || y % h == h - 1) l *= .71f;
    } else if (metal(m)) {
        l = 1 + .06f * n + .062f * (randf(y) - .5f);
    } else if (m == SEA_LANTERN) {
        float r = fmaxf(fabsf(u - .5f), fabsf(v - .5f));
        c = r > .44f ? 0x48635b : r > .39f ? 0xb38743 : mix(0xfffef3, 0xffc34e, r * 1.7f);
    } else if (m == GRASS) {
        l = 1 + .42f * n + .33f * fine + .17f * sinf(v * 12 + cosf(u * 6) * 4);
        if (n > .43f) c = 0xbaae48;
    } else if (m == EARTH) {
        float turf = .18f + .047f * sinf(u * 8) + n * .14f;
        c = v < turf ? 0x688327 : v < turf + .06f ? 0x523920 : 0x805033;
        l = 1 + .47f * n + .34f * fine - .41f * v;
    } else if (m == WATER) {
        float ripple = sinf((v + u) * 37.699f + 1.8f * sinf(u * 12.566f + v * 6.283f) + fine * .65f);
        c = mix(0x0c6877, 0x55c1bd, .5f + .31f * sinf(u * 6.283f + v * 6.283f) + .18f * ripple);
        if (ripple > .92f) c = mix(c, 0xd6fffa, sat((ripple - .88f) * 6) * randf(y + 14));
    } else if (m == BLOCK_OF_LAPIS || m == BLOCK_OF_QUARTZ || m == POLISHED_ANDESITE) {
        float vein = sinf(u * 8 + v * 12 + sinf(u * 11 + v * 7) + fine * .54f);
        l = 1 + n * .09f + .067f * vein;
        if (vein > .978f) c = mix(c, m == BLOCK_OF_LAPIS ? 0xd49f49 : 0x655d52, .23f);
    } else if (m == SANDSTONE || m == RED_SANDSTONE || m == CUT_SAND) {
        l += .11f * sinf(21 * v + 1.1f * sinf(u * 4) + fine * .72f) + .09f * randf(y);
    } else
        l += .12f * fine;
    return mul(c, l);
}
int voxel_bench(uint32_t *dst, const uint8_t *art, int bytes) {
#ifdef VOXEL_ART
    art = bench;
    bytes = (int)((uintptr_t)bench_end - (uintptr_t)bench);
#endif
#ifdef KIT_ASSETS
    size_t asset_size;
    art = kp_asset("art/voxel", &asset_size);
    bytes = (int)asset_size;
#endif
    if (!art || bytes != 768 + 480 * 400) return -1;
    if (!tiles) {
        tiles = malloc(MATERIAL_COUNT * sizeof(*tiles));
        if (!tiles) return -1;
        for (int m = 0; m < MATERIAL_COUNT; m++)
            for (int y = 0; y < TEX; y++)
                for (int x = 0; x < TEX; x++) tiles[m][y][x] = texel(m, x, y);
    }
    uint32_t pal[256];
    for (int i = 0; i < 256; i++) pal[i] = rgb(art[3 * i], art[3 * i + 1], art[3 * i + 2]);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float noise = randf(y * W + x) - .5f;
            uint32_t c;
            if (x < 576) {
                c = pal[art[768 + y * 5 / 6 * 480 + x * 5 / 6]];
                c = mix(c, 0x100e0c, .59f * sat((141 - y) / 83.f) * sat((515 - x) / 237.f));
                c = mul(c, 1 - .36f * sat((x - 540) / 36.f));
            } else {
                c = mul(0x232a2c, 1.06f - y * .0009f + noise * .11f);
                if (x == 576) c = 0x97744c;
                if (x == 577) c = 0x392c21;
                if (x > 596 && x < 779 && (y == 72 || y == 376)) c = 0x495050;
            }
            dst[y * W + x] = c;
        }
    return 0;
}

/* Occupancy includes a border of ground tiles, plus a sentinel for air.
   The light is a broad window to the left. Sample visibility on a face
   lattice, then interpolate it at each pixel. */
static int cells[13][10][12];
static int at(int x, int y, int z) {
    if ((unsigned)(x + 2) >= 13 || (unsigned)(y + 2) >= 10 || (unsigned)(z + 2) >= 12) return 0;
    return cells[x + 2][y + 2][z + 2];
}
enum { TOP, LEFT, RIGHT };
#define GRID 7
static float shade[GRID + 1][GRID + 1];
static void illumination(int x, int y, int z, int face) {
    int ax = x + (face == RIGHT), ay = y + (face == LEFT), az = z + (face == TOP);
    int a = face != RIGHT, b = face == RIGHT;
    int low = !!at(ax - a, ay - b, az), high = !!at(ax + a, ay + b, az);
    int back = face == TOP ? !!at(ax, ay - 1, az) : !!at(ax, ay, az + 1);
    int front = face == TOP ? !!at(ax, ay + 1, az) : !!at(ax, ay, az - 1);
    for (int j = 0; j <= GRID; j++)
        for (int i = 0; i <= GRID; i++) {
            float u = (i + .1f) / (GRID + .2f), v = (j + .1f) / (GRID + .2f);
            float ao = (low * sq(1 - u) + high * sq(u) + back * sq(1 - v) + front * sq(v));
            float f = 1 - .41f * ao;
            if (face != RIGHT) {
                float X = ax + u, Y = ay + (face == TOP ? v : .002f), Z = az + (face == TOP ? .002f : 1 - v);
                /* The ray crosses integer x, y and z planes, visiting each
                   potential blocker once, even at grazing angles. */
                int bx = ax, by = ay, bz = az;
                float tx = X - bx, ty = (by + 1 - Y) * 1.65f, tz = (bz + 1 - Z) * .74f;
                for (int k = 0; k < 18; k++) {
                    if (tx < ty && tx < tz) {
                        bx--;
                        tx += 1;
                    } else if (ty < tz) {
                        by++;
                        ty += 1.65f;
                    } else {
                        bz++;
                        tz += .74f;
                    }
                    if (bx < 0 || by > 5 || bz > 8) break;
                    if (at(bx, by, bz)) {
                        f *= .59f;
                        break;
                    }
                }
            }
            shade[j][i] = fmaxf(.25f, f);
        }
}
static float lighting(float u, float v) {
    u *= GRID;
    v *= GRID;
    int x = (int)u, y = (int)v;
    u -= x;
    v -= y;
    float *a = &shade[y][x], *b = &shade[y + 1][x];
    return (a[0] + (a[1] - a[0]) * u) * (1 - v) + (b[0] + (b[1] - b[0]) * u) * v;
}
static uint32_t *dst;
static int unit, rise, height;
static void face_draw(int X, int Y, int face, int material, uint32_t id, int icon, int terrain, int hot) {
    int m = material;
    if (terrain && face != TOP) m = m == GRASS ? EARTH : m == SAND ? CUT_SAND : m == SNOW_BLOCK ? CUT_SNOW : m;
    int shiny = metal(m), emissive = m == SEA_LANTERN;
    int offset = (int)(randf(id) * TEX), flip = id & 1;
    float value = (.91f + .16f * randf(id + 1)) * (face == TOP ? 1.11f : face == LEFT ? .94f : .60f);
    if (terrain) value = face == TOP ? 1.09f : face == LEFT ? .93f : .69f;
    int lo = face == RIGHT ? 0 : -unit, hi = face == LEFT ? 0 : unit;
    for (int i = lo; i < hi; i++) {
        float dx = (i + .5f) / unit, edge = fabsf(dx) * rise;
        float top = face == TOP ? edge : 2 * rise - edge;
        float end = face == TOP ? 2 * rise - edge : top + height;
        int x = X + i;
        if ((unsigned)x >= W) continue;
        for (int j = (int)floorf(top + .5f); j < (int)floorf(end + .5f); j++) {
            int y = Y + j;
            if ((unsigned)y >= H) continue;
            float u, v;
            if (face == TOP) {
                u = .5f * ((j + .5f) / rise + dx);
                v = u - dx;
            } else {
                u = dx + (face == LEFT);
                v = (j + .5f - top) / height;
            }
            u = fminf(.9999f, sat(u));
            v = fminf(.9999f, sat(v));
            int tx = (int)(u * TEX), ty = (int)(v * TEX);
            if (!emissive && m != WATER) {
                if (flip) tx = TEX - 1 - tx;
                if (terrain || m == OAK_PLANKS || m == SPRUCE_PLANKS || m == BIRCH_PLANKS) tx = (tx + offset) % TEX;
            }
            uint32_t tex = tiles[m][ty][tx];
            float k = icon ? 1 : lighting(u, v);
            float l = value * k;
            if (m == SNOW_BLOCK || m == BLOCK_OF_QUARTZ || m == SNOWBALL) l *= .94f;
            if (shiny) {
                float band = fract(.23f * u + .81f * v + .12f * randf(id) + face * .31f);
                l *= .74f + .65f * sat(1 - fabsf(band - .37f) * 3) + .31f * sat(1 - fabsf(band - .8f) * 11);
            }
            if (terrain && face != TOP) {
                if (m == WATER) l *= .93f - v * .46f;
                if (v > .71f) {
                    tex = v < .77f ? 0x241710 : v < .81f ? 0xe3a754 : v < .96f ? 0x643b22 : 0x26160f;
                    l = value;
                }
            }
            float d = fminf(fminf(u, 1 - u), fminf(v, 1 - v)) * unit;
            if (!terrain && d < 1.3f) {
                float bevel = (v < .05f || u < .05f) ? .25f : -.23f;
                l *= 1 + bevel * sat(1.35f - d) - .42f * sat(1 - 1.42f * d);
            }
            if (hot) l += .08f;
            if (emissive) l = 1;
            int r = tex >> 16, g = (tex >> 8) & 255, b = tex & 255;
            float sky = 1 - sat(l);
            uint32_t c = rgb(r * l * 1.045f + sky * 6, g * l + sky * 11, b * l * .94f + sky * 21);
            if (shiny && d < 1.45f && d > .3f && (u < .055f || v < .055f)) c = mix(c, 0xffeaba, .53f);
            if (hot && d < 1) c = mix(c, 0xffe097, .64f);
            dst[y * W + x] = c;
        }
    }
}
void voxel_icon(uint32_t *pixels, int x, int y, int s, int material) {
    dst = pixels;
    unit = s;
    rise = s / 2;
    height =
        (material == BRICK || material == IRON_INGOT || material == GOLD_INGOT || material == COPPER_INGOT) ? s / 2 : s;
    for (int f = 0; f < 3; f++) face_draw(x, y, f, material, 47, 1, 0, 0);
}
static void spot(int x, int y, int w, int h, uint32_t c, float alpha) {
    for (int j = -h; j <= h; j++)
        for (int i = -w; i <= w; i++) {
            if ((unsigned)(x + i) >= 576 || (unsigned)(y + j) >= H) continue;
            float d = 1 - sq((float)i / w) - sq((float)j / h);
            if (d > 0) {
                uint32_t *p = dst + (y + j) * W + x + i;
                *p = mix(*p, c, d * d * alpha);
            }
        }
}
static void dot(int x, int y, uint32_t c) {
    if ((unsigned)x < 576 && (unsigned)y < H) dst[y * W + x] = c;
}
/* Model railway scale foliage. Draw whorls from bottom to top, grouping
   the dark boughs beneath the sunlit tips. */
static void fir(int x, int y, int h, int snow, uint32_t seed) {
    spot(x + 8, y, h / 2, 7, 0x1b1e12, .78f);
    for (int j = 0; j < h; j++)
        for (int i = -2; i < 2; i++) dot(x + i, y - j, i < 0 ? 0x775337 : 0x402510);
    for (int layer = 0; layer < 9; layer++) {
        int cy = y - h * (21 + layer * 9) / 100;
        float w = h * (.24f - .022f * layer);
        for (int j = -h / 5; j <= 4; j++) {
            float t = (float)j / (h * .2f);
            for (int i = -w - 2; i < w + 2; i++) {
                float noise = randf(seed + i * 971 + j * 13 + layer * 37);
                float d = fabsf(i / w);
                if (d > 1 + t + noise * .29f || t > .18f * noise - .14f + noise * .19f) continue;
                float l = .88f + noise * .57f - .46f * i / w - .36f * t;
                uint32_t c = t < d - .79f + noise * .19f ? (snow ? 0xd9e8ed : 0x496a2a) : 0x223f23;
                dot(x + i, cy + j, mul(c, l));
            }
        }
    }
}
static void detail(int x, int y, int m, uint32_t id, int tree) {
    if (m == WATER) return;
    for (int j = 0; j < 34; j++) {
        uint32_t n = hash(id + j);
        float u = randf(n), v = randf(n + 1);
        int px = x + (int)((u - v) * unit), py = y + (int)((u + v) * rise);
        if (m == GRASS) {
            int h = 2 + (int)(5 * randf(n + 2));
            for (int k = 0; k < h; k++) {
                dot(px + k / 3, py - k, mix(0x4b581d, 0xbcc53d, (float)k / h));
                dot(px - k / 2, py - k, 0x677922);
            }
            if (randf(n + 3) > .93f) {
                dot(px, py - h, 0xffeda1);
                dot(px + 1, py - h, 0xffc32c);
            }
        } else if (m == SAND && j < 4) {
            spot(px + 2, py, 5, 3, 0x402619, .73f);
            spot(px, py - 1, 4, 3, 0xc58543, 2);
            dot(px - 1, py - 2, 0xffdda1);
        }
    }
    if (tree) fir(x, y + rise, unit * tree / 10, m == SNOW_BLOCK, id);
}
/* Project the structure onto the bench along the window direction.
   The footprint broadens with the height of the caster. */
static void cast(const Block *p, int X, int Y) {
    float level = p->z + 1.25f;
    int x = X + (int)(level * unit * 1.19f), y = Y + rise + (int)(level * rise * .29f);
    if (x < 274 || x > 730) return;
    spot(x, y, (int)(unit * (2 + level * .35f)), (int)(rise * (2 + level * .36f)), 0x140c08, .115f);
}

/* A small separable reconstruction filter softens the one-pixel bevels
   and fine grass without touching the clock or ingredient text. */
static uint32_t smooth3(uint32_t a, uint32_t b, uint32_t c) { return blend(b, blend(a, c, 128), 78) & 0xffffff; }
static void finish(int x0, int y0, int x1, int y1) {
    for (int y = y0; y < y1; y++) {
        uint32_t *p = dst + y * W + x0, prev = p[-1];
        for (int x = x0; x < x1; x++, p++) {
            uint32_t center = *p;
            *p = smooth3(prev, center, p[1]);
            prev = center;
        }
    }
    uint32_t line[576];
    memcpy(line, dst + (y0 - 1) * W, 576 * sizeof *line);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            uint32_t *p = dst + y * W + x, center = *p;
            *p = smooth3(line[x], center, p[W]);
            line[x] = center;
        }
}
static struct {
    Block block;
    int x, y, unit, rise, height;
} movingBlock;
void voxel_model(uint32_t *pixels, int terrain, const Block *blocks, int total, int count, int moving) {
    dst = pixels;
    int x0 = 9, y0 = 6, x1 = 0, y1 = 0;
    memset(cells, 0, sizeof cells);
    for (int i = 0; i < total; i++) {
        const Block *p = &blocks[i];
        if (p->x < x0) x0 = p->x;
        if (p->y < y0) y0 = p->y;
        if (p->x > x1) x1 = p->x;
        if (p->y > y1) y1 = p->y;
        if (i < count) cells[p->x + 2][p->y + 2][p->z + 2] = p->m + 1;
    }
    --x0;
    --y0;
    ++x1;
    ++y1;
    int nx = x1 - x0 + 1, ny = y1 - y0 + 1;
    int top, bottom, slab;
    /* Frame once from the entire plan. Keep the camera still during assembly. */
    unit = 536 / (nx + ny);
    if (unit > 41) unit = 41;
    for (;; unit--) {
        rise = (int)(unit * .41f + .5f);
        height = (int)(unit * 1.22f + .5f);
        slab = unit * 3 / 4;
        bottom = (nx + ny) * rise + slab;
        top = 0;
        for (int i = 0; i < total; i++) {
            const Block *p = blocks + i;
            int t = (p->x - x0 + p->y - y0) * rise - (p->z + 1) * height;
            if (t < top) top = t;
        }
        if (bottom - top <= 348 || unit <= 18) break;
    }
    int X = 288 - (nx - ny) * unit / 2, Y = 270 - (bottom + top) / 2;
    for (int j = Y; j < Y + bottom + 29 && j < H; j++)
        for (int i = 0; i < 576; i++) {
            float u = (i - X) / (float)unit, v = (j - Y - slab) / (float)rise;
            float dx = fabsf((v + u) * .5f - nx * .5f) - nx * .5f, dy = fabsf((v - u) * .5f - ny * .5f) - ny * .5f;
            float d = fmaxf(dx, dy);
            float shadow = .6f * sat(1 - d * 2.8f) + .43f * sat(1 - d * .83f);
            shadow += .31f * sat(1 - fmaxf(dx - .48f, dy + .12f) * .62f);
            dst[j * W + i] = mix(dst[j * W + i], 0x180f09, shadow);
        }
    for (int i = 0; i < count; i++) {
        const Block *p = &blocks[i];
        cast(p, X + (p->x - x0 - p->y + y0) * unit, Y + (p->x - x0 + p->y - y0) * rise + slab);
    }
    const Block *falling = moving && count ? blocks + count - 1 : NULL;
    int full = height;
    height = slab;
    for (int x = x0; x <= x1; x++)
        for (int y = y0; y <= y1; y++) cells[x + 2][y + 2][1] = 1;
    for (int x = x0; x <= x1; x++)
        for (int y = y0; y <= y1; y++) {
            int water = terrain == T_WATER || (terrain == T_CREEK && x >= 2 && x <= 6);
            int m = water ? WATER : terrain == T_SNOW ? SNOW_BLOCK : terrain == T_DESERT ? SAND : GRASS;
            int px = X + (x - x0 - y + y0) * unit, py = Y + (x - x0 + y - y0) * rise;
            uint32_t id = hash((x + 4) * 29 + y);
            for (int f = 0; f < 3; f++) {
                if (f == LEFT && y != y1) continue;
                if (f == RIGHT && x != x1) continue;
                if (f == TOP && at(x, y, 0) && (!falling || falling->x != x || falling->y != y || falling->z != 0))
                    continue;
                illumination(x, y, -1, f);
                face_draw(px, py, f, m, id, 0, 1, 0);
            }
            if (!at(x, y, 0)) {
                int tree = 0;
                if (m == GRASS || m == SNOW_BLOCK) {
                    if (x == x0 && y == y1 - 1) tree = 22;
                    if (x == x0 && y == y1) tree = 13;
                    if (x == x1 && y == y0) tree = 19;
                }
                detail(px, py, m, id, tree);
            }
        }
    height = full;
    for (int i = 0; i < count; i++) {
        const Block *p = blocks + i;
        int x = p->x, y = p->y, z = p->z;
        int px = X + (x - x0 - y + y0) * unit, py = Y + (x - x0 + y - y0) * rise - (z + 1) * height;
        if (p == falling) {
            movingBlock.block = *p;
            movingBlock.x = px;
            movingBlock.y = py;
            movingBlock.unit = unit;
            movingBlock.rise = rise;
            movingBlock.height = height;
            break;
        }
        for (int f = 0; f < 3; f++) {
            int a = x + (f == RIGHT), b = y + (f == LEFT), c = z + (f == TOP);
            if (at(a, b, c) && (!falling || falling->x != a || falling->y != b || falling->z != c)) continue;
            illumination(x, y, z, f);
            face_draw(px, py, f, p->m, hash(x + 97 * y + 2789 * z), 0, 0, 0);
        }
        if (p->m == SEA_LANTERN) spot(px, py + rise, unit + 10, height + 12, 0xffdc66, .29f);
    }
    finish(8, 85, 574, 466);
}

void voxel_place(uint32_t *pixels, const uint32_t *base, int lift, int rect[4]) {
    dst = pixels;
    const Block *p = &movingBlock.block;
    unit = movingBlock.unit;
    rise = movingBlock.rise;
    height = movingBlock.height;
    int px = movingBlock.x, py = movingBlock.y;
    int left = px - unit - 12, right = px + unit + 12, top = py - 18, bottom = py + height + 2 * rise + 6;
    if (top < 1) top = 1;
    if (left < 1) left = 1;
    if (right > 575) right = 575;
    if (bottom >= H) bottom = H - 1;
    if (rect) {
        rect[0] = left;
        rect[1] = top;
        rect[2] = right - left;
        rect[3] = bottom - top;
    }
    if (base)
        for (int j = top; j < bottom; j++)
            memcpy(dst + j * W + left, base + j * W + left, (right - left) * sizeof(*dst));
    spot(px, py + height + rise, unit + 5, rise + 6, 0x170c07, .68f);
    py -= lift;
    for (int f = 0; f < 3; f++) {
        illumination(p->x, p->y, p->z, f);
        face_draw(px, py, f, p->m, hash(p->x + 97 * p->y + 2789 * p->z), 0, 0, 1);
    }
    if (p->m == SEA_LANTERN) spot(px, py + rise, unit + 9, rise + 5, 0xffdc66, .29f);
    finish(px - unit - 1, py - 1, px + unit + 1, py + height + 2 * rise + 1);
}
