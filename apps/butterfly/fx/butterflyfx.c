/* The stage, insects and light are shared by the native timeline and the Python preview. */
#define KFX_CUSTOM
#include "kidfx.c"
#include "butterflyfx.h"
#ifdef KIDS_JPEG
#include "art.h"
#endif
#ifdef KIT_ASSETS
#include "kit_port.h"
#endif
#ifdef BF_ART
extern const uint8_t meadow[], meadow_end[];
__asm__(
#ifdef __APPLE__
    ".section __TEXT,__const\n.balign 4\n_meadow:\n.incbin \"" BF_ART "\"\n_meadow_end:\n.text\n"
#else
    ".section .rodata.meadow,\"a\"\n.balign 4\nmeadow:\n.incbin \"" BF_ART "\"\nmeadow_end:\n.text\n"
#endif
);
#endif
#define PI 3.14159265f
enum { MONARCH, SWALLOWTAIL, PAINTED, WHITE, ADMIRAL, BLUE, SPECIES, TW = 88, TH = 176 };
static const uint8_t *garden;
static int garden_size;
static uint32_t *wing[SPECIES];
static float sunlight;
static float sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float ease(float x) {
    x = sat(x);
    return x * x * (3 - 2 * x);
}
static int byte(int x) { return x < 0 ? 0 : x > 255 ? 255 : x; }
static uint32_t rgb(int r, int g, int b) { return (byte(r) << 16) | (byte(g) << 8) | byte(b); }
static uint32_t tint(uint32_t c, float k) { return rgb((c >> 16) * k, ((c >> 8) & 255) * k, (c & 255) * k); }
static uint32_t color(uint32_t c) { return lit(c, light); }
int bf_assets(const uint8_t *bytes, int n) {
#ifdef BF_ART
    bytes = meadow;
    n = (int)((uintptr_t)meadow_end - (uintptr_t)meadow);
#endif
#ifdef KIT_ASSETS
    size_t asset_size;
    bytes = kp_asset("art/butterfly", &asset_size);
    n = (int)asset_size;
#endif
    int offset = 4 + SPECIES * (768 + 2 * TW * TH);
    if (!bytes || n <= offset || memcmp(bytes, "BF01", 4)) return -1;
    garden = bytes + offset;
    garden_size = n - offset;
    const uint8_t *pal = bytes + 4;
    for (int i = 0; i < SPECIES; i++) {
        if (!wing[i]) wing[i] = malloc(TW * TH * 4);
        if (!wing[i]) return -1;
        const uint8_t *map = pal + 768, *alpha = map + TW * TH;
        for (int j = 0; j < TW * TH; j++) {
            const uint8_t *p = pal + map[j] * 3;
            unsigned a = alpha[j];
            wing[i][j] = (a << 24) | rgb((p[0] * a + 127) / 255, (p[1] * a + 127) / 255, (p[2] * a + 127) / 255);
        }
        pal = alpha + TW * TH;
    }
    return 0;
}

/* Day, warm twilight, then cool directional moonlight. Retain highlights on
   the leaf rims when the green ambient light falls away. */
int bf_scene(uint32_t *dst, float day) {
    if (!garden || !dst) return -1;
#ifdef KIDS_JPEG
    if (kids_decode(dst, W, W, H, garden, garden_size)) return -1;
#else
    if (garden_size != W * H * 3) return -1;
    for (int i = 0; i < W * H; i++) dst[i] = rgb(garden[3 * i], garden[3 * i + 1], garden[3 * i + 2]);
#endif
    sunlight = day = sat(day);
    float twilight = 4 * day * (1 - day);
    for (int y = 0; y < H; y++) {
        float top = 1 - ease((y - 12) / 122.f);
        for (int x = 0; x < W; x++) {
            uint32_t c = dst[y * W + x];
            float r = c >> 16, g = (c >> 8) & 255, b = c & 255;
            float l = r * .31f + g * .57f + b * .12f, glint = l * l / 255;
            float u = (x - 400) / 410.f, v = (y - 205) / 300.f;
            float vignette = 1 - .075f * u * u - .12f * v * v;
            float veil = top * (.2f + .56f * (1 - ease((x - 188) / 260.f)));
            float exposure = vignette * (1 - veil);
            // Gather cool light in the clearing while the woods recede.
            float haze = (1 - day) * sat(1 - u * u * 2.8f - v * v * 6);
            exposure *= 1 + .16f * haze;
            float rim = glint * glint / 255;
            float red = (.12f * r + .19f * glint + .23f * rim + 2) * (1 - day) + day * r + twilight * r * .26f;
            float green = (.22f * g + .32f * glint + .24f * rim + 8) * (1 - day) + day * g + twilight * r * .025f;
            float blue = (.21f * b + .35f * l + .25f * glint + .18f * rim + 17) * (1 - day) + day * b;
            dst[y * W + x] = rgb(red * exposure + 4 * veil, green * exposure + 23 * veil + 7 * haze,
                                 blue * exposure + 21 * veil + 11 * haze);
        }
    }
    kfx_light((int)(256 * (.43f + day * .57f)));
    kfx_night(0x091934);
    return 0;
}

/* Each rail traces a visible midrib. Three sections on long leaves keep
   the original 42 attachment indices stable in saved gardens. */
typedef struct {
    float x, y, X, Y;
} Rail;
static const Rail leaves[] = {{91, 341, 255, 244},  {86, 267, 4, 179},    {70, 359, 4, 268},    {180, 204, 274, 150},
                              {101, 163, 44, 105},  {88, 421, 169, 382},  {218, 445, 145, 351}, {227, 437, 304, 402},
                              {479, 420, 404, 333}, {485, 337, 406, 231}, {487, 387, 560, 324}, {734, 350, 757, 259},
                              {738, 416, 627, 408}, {711, 309, 662, 291}};
void bf_leaf(int i, float t, float up, float *x, float *y) {
    const Rail *l = leaves + (i % BF_LEAVES) / 3;
    float dx = l->X - l->x, dy = l->Y - l->y;
    float inv = (dx < 0 ? -1 : 1) / sqrtf(dx * dx + dy * dy);
    float k = .21f + .29f * (i % 3) + .66f * (t - .5f);
    float arc = 4 * k * (1 - k) * (i / 3 == 12 ? 22.f : 6.f);
    *x = l->x + dx * k + up * dy * inv;
    *y = l->y + dy * k - up * dx * inv - arc;
}
static const int blooms[BF_FLOWERS][2] = {{118, 162}, {260, 293}, {513, 252}, {686, 180}, {600, 349}, {393, 306},
                                          {191, 393}, {346, 422}, {397, 395}, {645, 327}, {315, 253}, {747, 327}};
void bf_flower(int i, float *x, float *y) {
    *x = blooms[i][0];
    *y = blooms[i][1] - 9;
}

enum { HALO, CASE };
static void halo(float x, float y, float radius, float strength, uint32_t c) {
    Op *o = add(O_CUSTOM, c, x - radius, y - radius, x + radius, y + radius);
    if (!o) return;
    o->n = HALO;
    o->p[0] = x;
    o->p[1] = y;
    o->p[2] = radius;
    o->p[3] = strength;
    o->p[4] = c;
}
void bf_glow(float x, float y, float a) {
    if (a < .015f) return;
    kfx_group();
    halo(x, y, 32, 52 * a, 0x99e54e);
    halo(x, y, 13, 139 * a, 0xeaff51);
    halo(x, y, 4, 246 * a, 0xfff783);
    halo(x, y, 2.5f, 256 * sqrtf(a), 0xfffee5);
}
void bf_air(float time) {
    /* Motes drifting through the sunbeam. Depth controls both speed and focus. */
    for (int i = 0; i < 30; i++) {
        float z = .5f + .5f * cosf(i * 57.f), u = time * (.15f + .1f * z) + i * 8.f;
        float x = fmodf(i * 351.f + time * (2 + 4 * z), 880) - 40 + 18 * sinf(u * .54f);
        float y = 245 + 142 * sinf(i * 7.23f + time * .053f) + 11 * cosf(u);
        float a = (.5f + .5f * sinf(u * 2.3f)) * (.6f + .4f * sunlight);
        kfx_group();
        halo(x, y, 1.1f + z * 1.8f, a * (184 - 74 * z), sunlight > .4f ? 0xffefab : 0x95cbf6);
    }
}

/* Wing surfaces. Local coordinates run out from the thorax and aft along
   the body. Both membranes meet at the radial vein. The outer primaries
   flex during the power stroke while the hind wing trails the motion. */
typedef struct {
    float x, y, z, u, v, l;
} Vertex;
typedef struct {
    float x, y, cs, sn, r, angle, twist, st, ct;
    int sign, kind;
} Pose;
enum { WINGS = 16 };
static Vertex vertex(const Pose *p, float u, float v, float lag) {
    float span = u / 240.f, tail = v / 240.f;
    float a = p->angle + p->twist * (span * .48f - tail * .85f) + lag;
    float d = span * p->r;
    float lateral = p->sign * (p->r * .047f + d * cosf(a));
    float h = d * sinf(a) + p->r * .115f * span * (1 - span);
    float aft = p->r * (tail + .045f * span * span * sinf(p->angle));
    float x = -p->sn * lateral - p->cs * aft;
    float y = p->cs * lateral - p->sn * aft;
    float z = y * p->st + h * p->ct;
    float lens = 1 + z * .00083f;
    float nx = p->sign * p->sn * sinf(a), ny = -p->sign * p->cs * sinf(a);
    float dot = -.49f * nx - .67f * (ny * p->ct - cosf(a) * p->st) + .56f * (ny * p->st + cosf(a) * p->ct);
    float l = .69f + .39f * sat(dot) + .16f * sat(-dot) + .126f * span;
    return (Vertex){p->x + x * lens,        p->y + (y * p->ct - h * p->st) * lens, z,
                    u * (TW / 240.f) - .5f, (v + 176) * (TH / 480.f) - .5f,        l};
}
static uint32_t interp(uint32_t a, uint32_t b, unsigned f) {
    unsigned m = 0x00ff00ffu, g = 256 - f;
    return ((((a & m) * g + (b & m) * f) >> 8) & m) | ((((a >> 8) & m) * g + ((b >> 8) & m) * f) & 0xff00ff00u);
}
static uint32_t texel(const uint32_t *tex, float u, float v) {
    if (u < 0) u = 0;
    if (u >= TW - 1 || v < 0 || v >= TH - 1) return 0;
    int x = (int)u, y = (int)v;
    unsigned fu = (int)((u - x) * 256), fv = (int)((v - y) * 256);
    const uint32_t *row = tex + y * TW + x;
    return interp(interp(row[0], row[1], fu), interp(row[TW], row[TW + 1], fu), fv);
}
static void triangle(const Pose *p, Vertex a, Vertex b, Vertex c, const int *box) {
    float dx = b.x - a.x, dy = b.y - a.y, ex = c.x - a.x, ey = c.y - a.y;
    float det = dx * ey - dy * ex;
    if (fabsf(det) < .001f) return;
    int l = fmaxf(box[0], floorf(fminf(a.x, fminf(b.x, c.x))));
    int r = fminf(box[2], ceilf(fmaxf(a.x, fmaxf(b.x, c.x))));
    int top = fmaxf(box[1], floorf(fminf(a.y, fminf(b.y, c.y))));
    int bot = fminf(box[3], ceilf(fmaxf(a.y, fmaxf(b.y, c.y))));
    float du = ey / det, dv = -dy / det;
    int back = det * p->sign * ((b.u - a.u) * (c.v - a.v) - (c.u - a.u) * (b.v - a.v)) < 0;
    float cool = (1 - sunlight);
    float red = 1.055f - .68f * cool, green = 1.f - .49f * cool, blue = .965f - .19f * cool;
    float sheen = p->kind == BLUE ? .1f * (1 + cosf(p->angle * 4)) : 0;
    for (int y = top; y < bot; y++) {
        float u = ((l + .5f - a.x) * ey - (y + .5f - a.y) * ex) / det;
        float v = ((y + .5f - a.y) * dx - (l + .5f - a.x) * dy) / det;
        for (int x = l; x < r; x++, u += du, v += dv) {
            if (u < 0 || v < 0 || u + v >= 1) continue;
            float s = a.u + u * (b.u - a.u) + v * (c.u - a.u), t = a.v + u * (b.v - a.v) + v * (c.v - a.v);
            uint32_t fg = texel(wing[p->kind], s, t);
            unsigned alpha = fg >> 24;
            if (!alpha) continue;
            float gain = a.l + u * (b.l - a.l) + v * (c.l - a.l);
            float R = (fg >> 16) & 255, G = (fg >> 8) & 255, B = fg & 255;
            if (back) {
                float grey = .31f * R + .54f * G + .15f * B;
                R = .64f * R + .35f * grey + .09f * alpha;
                G = .64f * G + .35f * grey + .07f * alpha;
                B = .61f * B + .35f * grey + .04f * alpha;
                gain *= .92f;
            }
            uint32_t *dst = OUT(x, y), old = *dst;
            float uncovered = (255 - alpha) / 255.f;
            *dst = rgb(R * gain * red + ((old >> 16) & 255) * uncovered,
                       (G * gain + sheen * B) * green + ((old >> 8) & 255) * uncovered + cool * alpha * .023f,
                       B * (gain + sheen) * blue + (old & 255) * uncovered + cool * alpha * .085f);
        }
    }
}
static void membrane(int type, const float *args, const int *box) {
    Pose p = {args[0], args[1],       cosf(args[2]), sinf(args[2]),     args[3],           args[4],
              args[5], sinf(args[6]), cosf(args[6]), type & 1 ? 1 : -1, (type - WINGS) / 2};
    enum { SPAN = 7, CHORD = 4 };
    Vertex prev[SPAN + 1], cur[SPAN + 1];
    float seam = p.kind == SWALLOWTAIL ? .33f : .14f;
    for (int fore = 0; fore < 2; fore++) {
        for (int j = 0; j <= CHORD; j++) {
            float f = j / (float)CHORD;
            for (int i = 0; i <= SPAN; i++) {
                float u = 240.f * i / SPAN;
                float join = seam * u;
                // The leading edge begins outside the antenna's UV island.
                float end = fore ? fmaxf(-174, -40 - 1.29f * u) : p.kind == SWALLOWTAIL ? 302 : 228;
                float v = join + f * (end - join);
                cur[i] = vertex(&p, u, v, fore ? 0 : f * args[7]);
                if (i && j) {
                    triangle(&p, prev[i - 1], prev[i], cur[i - 1], box);
                    triangle(&p, cur[i], cur[i - 1], prev[i], box);
                }
            }
            memcpy(prev, cur, sizeof prev);
        }
    }
}
static void wings(int kind, int side, float x, float y, float heading, float r, float a, float twist, float tilt,
                  float lag) {
    float d = r * (kind == SWALLOWTAIL ? 1.54f : 1.32f);
    Op *o = add(O_CUSTOM, 0, x - d, y - d, x + d, y + d);
    if (!o) return;
    o->n = WINGS + 2 * kind + (side > 0);
    float params[] = {x, y, heading, r, a, twist, tilt, lag};
    memcpy(o->p, params, sizeof params);
}

static void dot(float x, float y, float r, uint32_t c) { kfx_ell(x, y, r, r, 0, c); }
typedef struct {
    float x, y;
} Point;
static Point body(float x, float y, float cs, float sn, float ct, float u, float v) {
    return (Point){x + cs * u - sn * v, y + (sn * u + cs * v) * ct};
}
static void segment(Point a, Point b, float w, uint32_t c) { kfx_line(a.x, a.y, b.x, b.y, w, c); }

void bf_adult(int kind, int state, float x, float y, float heading, float phase, float bank, float land, float dry,
              float seed) {
    static const float span[] = {60, 65, 51, 44, 54, 38};
    static const uint32_t fur[] = {0x543325, 0x8e6c30, 0x794d2e, 0x91895f, 0x48312a, 0x426698};
    float r = span[kind] * (.97f + .04f * sinf(seed));
    float cs = cosf(heading), sn = sinf(heading);
    float beat = sinf(phase), drive = cosf(phase);
    float glide = ease((sinf(phase * .108f + seed) - .48f) * 2.8f);
    float flight = .45f - .65f * beat + .11f * drive * drive;
    flight += (.105f - flight) * glide;
    float perch = .57f + .49f * sinf(phase);
    if (state == ROOST) perch = 1.46f + .025f * beat;
    if (state == LAY) perch = .83f + .23f * beat;
    float angle = flight + (perch - flight) * land;
    float tilt = .43f + .26f * land;
    if (state == DRY) {
        angle = 1.41f - .8f * dry + .09f * beat;
        r *= .41f + .59f * sqrtf(dry);
        tilt = .61f;
    }
    float twist = .19f * drive * (1 - glide) * (1 - land) + .065f;
    float lag = .13f * drive * (1 - glide) * (1 - land);
    float ct = cosf(tilt), body_angle = atan2f(sn * ct, cs);
    float len = sqrtf(cs * cs + sn * sn * ct * ct);
    int near = cs > 0 ? 1 : -1;
    float w = r * .069f;
    y += 1.75f * (1 - land) * drive;
    kfx_group();
    /* Contact under the tarsi and diffuse shadow on the flower head. */
    if (land > 0) {
        halo(x + 6, y + 13, r * .62f, 95 * land, 0x191320);
        halo(x + 3, y + 10, r * .34f, 112 * land, 0x190e0b);
    }
    uint32_t black = 0x211b18;
    for (int side = -1; side <= 1; side += 2)
        for (int j = -1; j <= 1; j++) {
            Point base = body(x, y, cs, sn, ct, j * .1f * r, side * .02f * r);
            Point knee = body(x, y, cs, sn, ct, j * .23f * r, side * .14f * r);
            Point foot = body(x, y, cs, sn, ct, j * .28f * r, side * (.19f + .04f * land) * r);
            knee.y += land * r * .08f;
            foot.y += r * (.065f + .17f * land);
            segment(base, knee, 1, black);
            segment(knee, foot, .8f, black);
        }
    wings(kind, -near, x, y, heading, r, angle - near * bank, twist, tilt, lag);
    Point tip = body(x, y, cs, sn, ct, -.56f * r, 0);
    Point head = body(x, y, cs, sn, ct, .17f * r, 0);
    if (state == SIP) {
        Point mid = {head.x + cs * 5, head.y + 8}, end = {x + cs * 6, y + 13};
        segment(head, mid, .8f, black);
        segment(mid, end, .7f, black);
    }
    // Overlapping abdominal segments taper to a point behind the thorax.
    for (int i = 8; i >= 1; i--) {
        float k = i * .12f;
        float ax = x + (tip.x - x) * k, ay = y + (tip.y - y) * k;
        float radius = w * (.97f - .47f * k * k);
        kfx_ell(ax, ay, r * .09f * len, radius, body_angle, black);
        kfx_ell(ax - .4f, ay - radius * .28f, r * .049f * len, radius * .53f, body_angle, tint(fur[kind], .83f));
    }

    kfx_ell(x, y, r * .18f * len, w * 1.21f, body_angle, black);
    kfx_ell(x - .7f, y - .8f, r * .13f * len, w * .8f, body_angle, fur[kind]);
    kfx_ell(x - .8f, y - 1.4f, r * .103f * len, w * .5f, body_angle, 0x342d27);
    dot(head.x, head.y, w * .93f, black);
    for (int side = -1; side <= 1; side += 2) {
        Point eye = body(head.x, head.y, cs, sn, ct, r * .026f, r * .06f * side);
        dot(eye.x, eye.y, w * .54f, 0x141616);
        dot(eye.x - .35f, eye.y - .6f, .56f, 0xd9e8ce);
        Point prev = eye;
        for (int i = 1; i <= 4; i++) {
            float k = i * .25f;
            Point end =
                body(eye.x, eye.y, cs, sn, ct, r * (.43f * k - .071f * k * k), side * r * (.092f * k + .122f * k * k));
            segment(prev, end, .9f, 0x211812);
            prev = end;
        }
        dot(prev.x, prev.y, r * .023f, black);
        dot(prev.x - .33f, prev.y - .57f, .52f, 0xe6bc78);
        if (kind == MONARCH || kind == SWALLOWTAIL) {
            for (int i = 0; i < 3; i++) {
                Point speck = body(x, y, cs, sn, ct, (i - 1) * r * .09f, r * .064f * side);
                dot(speck.x, speck.y, .75f, 0xffedbf);
            }
        }
    }
    wings(kind, near, x, y, heading, r, angle + near * bank, twist, tilt, lag);
}

void bf_egg(int i, float progress) {
    float x, y;
    bf_leaf(i, .59f, 2, &x, &y);
    kfx_group();
    halo(x + 2, y + 2, 7, 130, 0x132411);
    kfx_ell(x, y, 3.1f, 4.2f, 0, 0x97855b);
    kfx_ell(x - .45f, y - .5f, 2.65f, 3.55f, 0, blend(0xfff8bd, 0xb89e5b, progress * 134));
    for (int k = -1; k < 2; k++) kfx_ell(x + k * 1.38f, y - .5f, .35f, 2.76f, .05f * k, 0xe3d298);
    dot(x - 1.1f, y - 1.68f, .95f, 0xfffee6);
}
void bf_larva(int i, int kind, float grow, float pos, float time) {
    float ax, ay, bx, by;
    bf_leaf(i, .1f, 0, &ax, &ay);
    bf_leaf(i, .9f, 0, &bx, &by);
    float ang = atan2f(by - ay, bx - ax), cs = cosf(ang), sn = sinf(ang);
    int side = cs < 0 ? -1 : 1;
    float nx = side * sn, ny = -side * cs;
    float r = 2 + grow * 3.8f, step = r * .73f, t = time * 2.1f + i;
    float x, y;
    bf_leaf(i, .5f + .48f * (pos - .5f), r * .55f, &x, &y);
    kfx_group();
    static const uint32_t coat[] = {0xffda4a, 0x93c752, 0x795032, 0x89b343, 0x483225, 0x73a348};
    for (int j = 0; j <= 11; j++) {
        float k = j / 11.f, bend = sinf(k * PI);
        float dist = (j - 5.5f) * step + .1f * r * sinf(t - 5 * k);
        float arch = bend * (.61f + .34f * cosf(t - 6 * k)) * r;
        float u = x + cs * dist + nx * arch, v = y + sn * dist + ny * arch;
        float w = r * (.74f + .28f * bend);
        halo(u + 1.5f, v + 2, w * 1.64f, 82, 0x0d1c0e);
        if (j < 2 || j == 4 || j == 5 || j >= 8)
            kfx_line(u, v, u - nx * (w + 1) - cs, v - ny * (w + 1) - sn, 1.2f, 0x312719);
        uint32_t base = coat[kind];
        kfx_ell(u, v, w * .85f, w, ang, tint(base, .48f));
        kfx_ell(u + nx * w * .16f, v + ny * w * .16f, w * .75f, w * .83f, ang, base);
        if (kind == MONARCH || kind == SWALLOWTAIL) {
            kfx_ell(u, v, w * .26f, w, ang, 0x211c1f);
            if (kind == SWALLOWTAIL)
                dot(u + nx * w * .48f, v + ny * w * .48f, w * .19f, 0xffb63b);
            else
                kfx_ell(u - cs * w * .33f, v - sn * w * .33f, w * .13f, w * .93f, ang, 0xfff0da);
        } else if (kind == ADMIRAL || kind == PAINTED) {
            kfx_line(u, v, u + nx * w * 1.48f - cs * 1.5f, v + ny * w * 1.48f - sn * 1.5f, .86f, 0x231b1b);
        }
        dot(u + nx * w * .67f, v + ny * w * .67f, w * .16f, 0xffe7a1);
        if (kind == MONARCH && (j == 1 || j == 10)) {
            float z = (j == 10 ? 1 : -1);
            for (int a = -1; a <= 1; a += 2) {
                Point root = {u, v},
                      mid = {u + nx * 1.5f * r + cs * z * r * .48f, v + ny * 1.5f * r + sn * z * r * .48f};
                Point end = {mid.x + nx * r + cs * (a + .28f * sinf(t)) * r,
                             mid.y + ny * r + sn * (a + .28f * sinf(t)) * r};
                segment(root, mid, 1, 0x1c1815);
                segment(mid, end, .8f, 0x1c1815);
            }
        }
        if (j == 11) {
            dot(u, v, w, kind == WHITE ? 0x405923 : 0x261b14);
            dot(u - .7f, v - w * .4f, w * .28f, 0x99846b);
        }
    }
}
static void shell(const float *p, const int *box) {
    int kind = (int)p[2];
    static const uint32_t base[] = {0x80d69a, 0xacb866, 0xb08558, 0xacc782, 0x957357, 0x7ba272};
    static const uint32_t mature[] = {0xbe611b, 0xeabc49, 0xcc7635, 0xd6dcbc, 0x923d27, 0x597eb9};
    float age = ease((p[3] - .78f) / .22f);
    uint32_t c = blend(base[kind], mature[kind], (int)(age * 205));
    for (int y = box[1]; y < box[3]; y++) {
        float k = (y + .5f - p[1]) / 28;
        if (k < 0 || k >= 1) continue;
        float radius = 8.7f * sqrtf(sat(1 - (k - .54f) * (k - .54f) * 4.19f)) * (.65f + .5f * k);
        if (kind != MONARCH) radius *= .86f + .07f * cosf(34 * k);
        float mid = p[0] + k * p[4];
        for (int x = box[0]; x < box[2]; x++) {
            float d = x + .5f - mid, alpha = sat(radius - fabsf(d) + .5f);
            if (!alpha) continue;
            float s = d / fmaxf(radius, .5f), h = sqrtf(sat(1 - s * s));
            float key = sat(-.57f * s + .7f * h + .4f - k * .81f);
            float gain = .44f + .72f * key + .14f * (1 - h);
            if (k < .43f) gain *= .9f + .1f * sinf(85 * k + 2 * h);
            if (k > .42f) gain *= 1 - .21f * sat(1 - fabsf(s + .43f - (k - .42f) * 1.7f) * 7);
            uint32_t pixel = tint(c, gain);
            if (fabsf(k - .307f - .044f * h) < .032f) pixel = 0x46372a;
            if (fabsf(k - .282f - .044f * h) < .022f && cosf(16 * s) > -.22f) pixel = 0xffda75;
            float shine = sat(1 - 5 * fabsf(s + .51f)) * sat(1 - 2.6f * fabsf(k - .52f));
            pixel = blend(pixel, 0xfffee3, shine * 140);
            PUT(OUT(x, y), color(pixel), (int)(alpha * 256));
        }
    }
}
void bf_pupa(int i, int kind, float progress, float time) {
    float x, y;
    bf_leaf(i, .5f, -3, &x, &y);
    float sway = 1.7f * sinf(.86f * time + i);
    kfx_group();
    kfx_line(x, y, x, y + 6, 1.6f, 0x392d1e);
    kfx_ell(x, y, 2.5f, 1.4f, 0, 0xd9d6b5);
    halo(x + 4, y + 17, 15, 106, 0x102018);
    Op *o = add(O_CUSTOM, 0, x - 12, y + 4, x + 12, y + 34);
    if (o) {
        o->n = CASE;
        o->p[0] = x;
        o->p[1] = y + 5;
        o->p[2] = kind;
        o->p[3] = progress;
        o->p[4] = sway;
    }
}
static void kfx_custom_draw(int type, const float *p, const int *box) {
    if (type >= WINGS)
        membrane(type, p, box);
    else if (type == CASE)
        shell(p, box);
    else if (type == HALO) {
        float inv = 1 / (p[2] * p[2]);
        for (int y = box[1]; y < box[3]; y++) {
            float dy = y + .5f - p[1];
            for (int x = box[0]; x < box[2]; x++) {
                float dx = x + .5f - p[0];
                float h = 1 - (dx * dx + dy * dy) * inv;
                if (h > 0) {
                    int alpha = (int)(p[3] * h * h * h);
                    PUT(OUT(x, y), (uint32_t)p[4], alpha);
                }
            }
        }
    }
}

/* Damped steering with a climbing departure, fluttering traversal, then
   a slow approach. Heading and wing bank respond to lateral acceleration. */
void bf_motion(Motion *m, int state, float seed, float tx, float ty, float dt, float push_x, float push_y) {
    float dir = cosf(seed) > 0 ? 1 : -1;
    int flying = state == FLY || state == LEAVE;
    float dx = tx - m->x, dy = ty - m->y, dist = hypotf(dx, dy);
    float perch = state == LEAVE ? 0 : flying ? 1 - ease(dist / 37) : 1;
    m->land += (perch - m->land) * sat(dt * 6);
    float speed = 20.6f + 2.3f * cosf(seed) + 1.55f * sinf(m->phase * .23f);
    m->phase += dt * (speed + (1.34f + .37f * sinf(seed) - speed) * m->land);
    if (m->phase > 1000 * PI) m->phase -= 1000 * PI;
    if (state == DRY) {
        m->heading = PI / 2;
        return;
    }
    float angle = dir > 0 ? .21f : PI - .21f;
    angle += .29f * sinf(seed * 2);
    float bank = dir * .08f;
    if (flying) {
        float t = (m->air += dt), q = t + seed;
        float k = sat(dist / 37), lift = sat((dist - 40) / 94);
        float pace = state == LEAVE ? 78 : 50 + 12 * sinf(q * 1.96f);
        float wx = 21 * sinf(q * 2.42f) + 16 * sinf(q * 4.25f);
        float wy = 32 * cosf(q * 2.16f) + 24 * sinf(q * 5.1f);
        float eps = fmaxf(dist, .1f);
        float approach = ease(dist / 74) * (1 - ease((t - 12) / 6));
        float vx = pace * dx / eps + (wx + push_x) * approach;
        float vy = pace * dy / eps + (wy + push_y) * approach;
        if (state != LEAVE) {
            vy -= lift * (.67f * ease((m->y - 159) / 40) * ease((m->y - ty + 92) / 57) * pace + 48 * sat(1 - t * .68f));
            float ceiling = 158 + 10 * cosf(q) + 23 * ease((m->x - 405) / 130.f);
            vy += sat((ceiling + 10 - m->y) / 26) * 90 * approach;
            vx += 90 * approach * (sat((63 - m->x) / 42) - sat((m->x - 737) / 42));
        }
        m->vx += (vx * k - m->vx) * sat(4 * dt);
        m->vy += (vy * k - m->vy) * sat(4 * dt);
        m->x += m->vx * dt;
        m->y += m->vy * dt;
        if (state != LEAVE) m->y = fminf(426, fmaxf(fminf(ty, 146), m->y));
        if (fabsf(m->vx) + fabsf(m->vy) > 3) {
            float h = atan2f(m->vy, m->vx);
            float diff = h - m->heading;
            float turn = atan2f(sinf(diff), cosf(diff));
            float distance = angle - h;
            angle = h + perch * atan2f(sinf(distance), cosf(distance));
            bank = .34f * sinf(turn) + .13f * cosf(q * 2.1f);
        }
    } else {
        m->air = 0;
        m->vx = m->vy = 0;
    }
    float delta = angle - m->heading;
    m->heading += atan2f(sinf(delta), cosf(delta)) * sat(dt * 4.8f);
    m->bank += (bank - m->bank) * sat(dt * 5.1f);
}
