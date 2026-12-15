/* Fixed scenery for both targets. Included by marblefx.c. The geometry
   comes directly from the track generator, including the sliding layers. */
#include "cabinet.h"

typedef struct {
    uint32_t *px;
    uint8_t *alpha;
    int w, h, top;
} Surface;

static inline int byteval(int n) {
    return n < 0 ? 0 : n > 255 ? 255 : n;
}
static inline float sat(float v) {
    return v < 0 ? 0 : v > 1 ? 1 : v;
}
static inline float sqr(float v) {
    return v * v;
}
static inline float ridge(float x, float width) {
    return sat(1 - fabsf(x) / width);
}
static inline uint32_t tint(uint32_t a, uint32_t b, float v) {
    return blend(a, b, (int)(256 * sat(v)));
}
static inline uint32_t grade(uint32_t rgb, int l) {
    return (byteval((int)(rgb >> 16 & 255) + l) << 16) | (byteval((int)(rgb >> 8 & 255) + l) << 8) |
           byteval((int)(rgb & 255) + l);
}

/* Straight-alpha over. Keep a soft edge around even the smallest screws
   when the machine is lifted off the board to change courses. */
static void dab(Surface s, int x, int y, uint32_t c, float opacity) {
    y -= s.top;
    if ((unsigned)x >= (unsigned)s.w || (unsigned)y >= (unsigned)s.h || opacity <= 0) return;
    int i = y * s.w + x;
    if (opacity >= 1) {
        if (s.alpha) s.alpha[i] = 255;
        s.px[i] = c;
        return;
    }
    if (s.alpha) {
        int a = (int)(255 * opacity + .5f);
        if (!a) return;
        int total = a + ((255 - a) * s.alpha[i] + 127) / 255;
        s.alpha[i] = total;
        s.px[i] = blend(s.px[i], c, 256 * a / total);
    } else
        s.px[i] = tint(s.px[i], c, opacity);
}

static int noise2(int x, int y) {
    uint32_t h = (uint32_t)x * 0x9e3779b1u + (uint32_t)y * 0x21f0aaadu;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    return (int)((h ^ (h >> 15)) & 255) - 128;
}

static float fibre(float x, int y) {
    int i = (int)floorf(x);
    float t = x - i;
    return noise2(i, y) * (1 - t) + noise2(i + 1, y) * t;
}

/* Ripple the grain along the timber, in the local frame of each board. */
static int grain(float x, float y) {
    float v = y + fibre(.014f * x, 37) * .008f + fibre(.004f * x, 19) * .022f;
    int i = (int)floorf(v);
    float t = v - i;
    return (int)(.24f * (fibre(.018f * x, i) * (1 - t) + fibre(.018f * x, i + 1) * t) +
                 .16f * fibre(.005f * x, (int)floorf(v * .23f)) + .045f * noise2((int)x, (int)y));
}

static uint32_t gold(float u, int bias) {
    float spec = ridge(u + .42f, .24f);
    uint32_t c = tint(0x623317, 0xe2a94c, .93f - .63f * sqr(u + .13f));
    c = tint(c, 0xfff7c0, .79f * spec + .44f * ridge(u - .77f, .17f));
    return grade(c, bias);
}

/* Circular, slotted machine screw seated in a countersink. */
static void screw_head(Surface s, float cx, float cy, float r) {
    float a = .6f + .009f * cx + .07f * cy, co = cosf(a), si = sinf(a);
    for (int y = (int)(cy - r - 2); y <= cy + r + 1; y++)
        for (int x = (int)(cx - r - 2); x <= cx + r + 1; x++) {
            float u = x + .5f - cx, v = y + .5f - cy, d = sqrtf(u * u + v * v);
            if (d > r + 1.5f) continue;
            float h = (u * .44f + v * .9f) / r;
            uint32_t c = d > r ? (h > 0 ? 0xbd8446 : 0x301708) : gold(h, -5);
            if (d < r - .45f) c = tint(c, 0x28190e, sat(1.25f - fabsf(u * si + v * co)));
            dab(s, x, y, c, r + 1.35f - d);
        }
}

static void tray(Surface s) {
    /* Raised walnut moulding, a recessed textile back, and the two
       instrument panels let into the rail along the top. */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int side = x < W - 1 - x ? x : W - 1 - x;
            int edge = side < H - 1 - y ? side : H - 1 - y;
            uint32_t c;
            if (y < 85 || edge < 13) {
                int g = y >= 85 && side == edge ? grain(y, x) : grain(x, y);
                c = grade(0x78381c, g);
                int e = y < 85 ? (y < 42 ? y : 84 - y) : edge;
                if (e == 0 || e == 12) c = grade(c, -47);
                if (e == 1 || e == 2 || e == 10) c = grade(c, 32);
                if (e == 4 || e == 5) c = e == 4 ? 0xf1b765 : 0x713813;
                if (y < 80) {
                    int left = x < 397 ? 12 : 401, right = x < 397 ? 392 : 736;
                    int dx = x - left < right - x ? x - left : right - x, dy = y < 42 ? y - 6 : 77 - y;
                    float round =
                        fminf(dx, dy) > 8 ? fminf(dx, dy) : 8 - sqrtf(sqr(fmaxf(0, 8 - dx)) + sqr(fmaxf(0, 8 - dy)));
                    if (round >= -2) {
                        int fleck = noise2(x, y) / 29;
                        c = 0x24120b;
                        if (round >= 0) c = gold((round - 1.6f) * .64f, fleck);
                        if (round >= 3) {
                            c = grade(x < 397 ? 0xeee0bd : 0x132633, fleck + (int)(11 * (1 - y * .027f)));
                            c = tint(c, 0x210f08, .66f * sat(1 - (round - 3) * .24f));
                            if (round == 7) c = tint(c, x < 397 ? 0x996022 : 0xd6984d, .45f);
                        }
                    }
                }
            } else {
                float u = (x - 383) * .00268f, v = (y - 85) * .0026f;
                float glow = 1 / (1 + sqr(1.5f * u + .6f) + sqr(2.4f * v)) +
                             .68f / (1 + sqr(2.4f * u - 1.45f) + sqr(2.1f * v - .65f));
                c = tint(0x081928, 0x266775, .12f + .76f * glow);
                /* Soft daylight grazing the cloth through a divided window. */
                float ray = x + .62f * (y - 85);
                float sun = sqr(ridge(ray - 311, 220)) + .6f * sqr(ridge(ray - 579, 112));
                c = tint(c, 0x94b9a1, .23f * sun * (1 - v * .67f));
                /* Narrow diagonal ribbing and fine fibres on the dark cloth. */
                c = grade(c, noise2(x, y) / 24 + noise2(x / 3, y / 3) / 48 + ((x + 2 * y) % 5 == 0 ? 3 : -1));
                float bevel = sat(1 - (edge - 13) / 24.f), shade = sat(1 - (y - 85) / 31.f);
                c = tint(c, 0x02060c, .79f * (sqr(bevel) + sqr(shade)));
            }
            s.px[y * W + x] = c;
        }
    for (int i = 0; i < 4; i++) {
        int x = (int[]){24, 380, 413, 724}[i];
        screw_head(s, x, 18, 3.45f);
        screw_head(s, x, 65, 3.45f);
    }
}

/* An enamel seconds register and a recess for the lift's drive wheel. */
static void instrument(Surface s, int cx, int cy, int r, int dial) {
    for (int j = -r - 3; j <= r + 3; j++)
        for (int i = -r - 3; i <= r + 3; i++) {
            float d = sqrtf(i * i + j * j), t = r - d;
            if (t < -2) continue;
            float h = (i * .61f + j * .79f) / r;
            uint32_t c = t < 0 ? 0x392112 : gold(h, (int)(t < 1 ? 50 : t < 3 ? 0 : -42));
            if (t > 4) {
                c = grade(dial ? 0x122433 : 0x111518, (int)(7 * h));
                if (dial && t < 10) {
                    float a = atan2f(j, i);
                    if (cosf(12 * a) > .926f || (t < 7 && cosf(60 * a) > .37f)) c = 0xffd58a;
                }
                if (t < 5) c = 0x21180e;
            }
            dab(s, cx + i, cy + j, c, t + 2);
        }
}

static void shaft(Surface s) {
    for (int y = 53; y < 475; y++)
        for (int x = 744; x <= 789; x++) {
            int u = x - 765;
            float f = u / 17.f;
            int collar = y < 66 || y >= 456;
            if (abs(u) > (collar ? 20 : 17)) {
                dab(s, x, y, 0x05070a, .58f * sat((790 - x) / 5.f));
                continue;
            }
            uint32_t c = gold(f, 0);
            if (collar) {
                int v = y < 66 ? y - 53 : y - 456;
                c = grade(c, v == 1 || v == 8 ? 62 : v == 0 || v == 3 || v == 9 ? -75 : -8);
                if (y > 468) c = grade(0x321b10, y == 470 ? 50 : 0);
            } else {
                c = abs(u) > 14 ? gold(f, -21) : grade(0x0b2230, noise2(x, y) / 30);
                if (abs(u) == 14) c = 0x587779;
                if (abs(u) == 17) c = 0x27170d;
            }
            dab(s, x, y, c, 1);
        }
    /* Brass lips of the two curved guides into the glass column. */
    for (int j = 0; j < 2; j++) {
        for (int x = 732; x < 756; x++) {
            float k = (x - 732) / 24.f;
            float base = j ? 455 + 5 * k : 98 - 7 * k;
            for (int y = (int)base - 3; y < base + 9; y++) {
                float v = y - base;
                dab(s, x, y, 0x060a10, .8f * sat(1 - fabsf(v - 4) / 6));
                dab(s, x, y, gold(v * .42f, -7), sat(3.3f - fabsf(v)));
            }
        }
    }
    instrument(s, 765, 31, 26, 0);
    screw_head(s, 751, 463, 2.6f);
    screw_head(s, 779, 463, 2.6f);
}

/* Cast brass shelf bracket with a flared shoulder under the wood. */
static void cleat(Surface s, float cx, float cy, int short_leg) {
    int h = short_leg ? 10 : 18;
    for (int y = (int)cy; y <= cy + h + 14; y++)
        for (int x = (int)cx - 15; x <= cx + 25; x++) {
            float u = x + .5f - cx, v = y + .5f - cy;
            float hw = 5 + 9 * sqr(sat(1 - v / 10));
            float d = fminf(hw - fabsf(u), h - v);
            float shadow = sat((hw + 7 - fabsf(u - 4)) * .13f) * sat((h + 13 - v) * .13f);
            dab(s, x, y, 0x03080a, .64f * shadow);
            if (d < -.5f) continue;
            uint32_t c = gold(u / hw, (int)(-70 * sat(1 - v * .12f) - 23));
            if (d < 1) c = grade(c, -47);
            dab(s, x, y, c, .5f + d);
        }
    screw_head(s, cx, cy + h - 5, 2.7f);
}

/* A section through a rail. The polished lip at -3.5 is the top of the
   capsule used by the solver. A thin brass runner protects the hardwood. */
static uint32_t timber(float u, float v, int id, float end, float key) {
    int g = grain(u + id * 93, v + id * 29);
    uint32_t c = grade(0xb86527, g);
    c = tint(c, 0x4b1708, .42f * sat((v - 3) / 6));
    c = tint(c, 0xf3b65e, .4f * ridge(v - 1, 3));
    uint32_t lip = grade(gold((v + 2) * .53f, g / 4), (int)(22 - 40 * sat(v + 2.5f)));
    c = tint(c, lip, sat(.35f - v));
    c = tint(c, 0xffdb91, .57f * ridge(v - .4f, .78f));
    c = tint(c, 0x35180c, .74f * ridge(v - 6.7f, .82f));
    c = tint(c, 0xf4ae56, .52f * ridge(v - 7.6f, .74f));
    c = tint(c, grade(0x48210f, g / 3), sat(v - 7.8f));
    if (end < 9) {
        c = gold((v - 2.8f) / 7, noise2((int)u, (int)v) / 28);
        if (end < 1 || (end > 6 && end < 7)) c = grade(c, -70);
        if (end > 8) c = grade(c, 33);
    }
    return grade(c, (int)(key - 13 * sat(1 - end * .5f)));
}

static void beam(Surface s, const Part *p, int id) {
    float dx = p->c - p->a, dy = p->d - p->b;
    float len = sqrtf(dx * dx + dy * dy), co = dx / len, si = dy / len;
    int wall = p->kind == P_WALL;
    float nx = wall ? (p->a < W / 2 ? -1 : 1) : (dx < 0 ? si : -si), ny = wall ? 0 : fabsf(co);
    int bx = (int)fminf(p->a, p->c) - 17, ex = (int)fmaxf(p->a, p->c) + 27;
    if (!wall) {
        int n = 2 + (int)(len / 245);
        for (int j = 0; j < n; j++) {
            float k = (20 + (len - 40) * j / (n - 1)) / len;
            float y = p->b + k * dy;
            cleat(s, p->a + k * dx, y + 8, y > 416 || (j == n - 1 && p->b < 410));
        }
    }
    for (int x = bx; x <= ex; x++) {
        float base = wall ? p->b : p->b + dy * (x - p->a) / dx;
        int ey = wall ? (int)p->d + 23 : (int)base + 33;
        float key = 4 - 18 * sqr((x - 320) * .0022f) + 5 * fibre(x * .008f, id) / 128;
        key += 19 * sqr(ridge(x + .62f * (base - 85) - 311, 220));
        for (int y = (int)base - 9; y <= ey; y++) {
            float xx = x + .5f - p->a, yy = y + .5f - p->b;
            float u = xx * co + yy * si, v = xx * nx + yy * ny;
            float end = fminf(u, len - u) + 2;
            float d = fminf(end, fminf(v + 3.5f, 10 - v));
            float su = u - 4 * co - 9 * si, sv = v - 4 * nx - 9 * ny;
            float distance = fminf(fminf(su, len - su) + 2, fminf(sv + 3.5f, 10 - sv));
            float ao = .39f * sat((d + 5) * .21f) + .63f * sat((distance + 6) * .091f);
            if (ao > 0) dab(s, x, y, 0x04080e, ao);
            if (d < -.5f) continue;
            uint32_t c = timber(u, v, id, end, key);
            if (wall) c = grade(c, -19);
            dab(s, x, y, c, d + .5f);
        }
    }
    for (int j = 0; j < 2; j++) {
        float u = j ? len - 2 : 2;
        screw_head(s, p->a + co * u + 2.9f * nx, p->b + si * u + 2.9f * ny, 2.25f);
    }
}

static void pin_face(Surface s, const Part *p) {
    float cx = p->a, cy = p->b, r = p->c;
    int bell = p->kind == P_BELL;
    if (bell) {
        /* A spun dome, the striking rim and a short suspension strap. */
        for (int y = (int)cy - 19; y < cy; y++)
            for (int x = (int)cx - 4; x <= cx + 4; x++) {
                float f = (x + .5f - cx) / 3;
                dab(s, x + 2, y + 4, 0x050a10, .45f);
                dab(s, x, y, gold(f, -49), 3.5f - 3 * fabsf(f));
            }
        screw_head(s, cx, cy - 16, 2.7f);
    }
    for (int y = (int)cy - 11; y <= cy + 17; y++)
        for (int x = (int)cx - 10; x <= cx + 14; x++) {
            float dx = x + .5f - cx, dy = y + .5f - cy;
            float d = sqrtf(dx * dx + dy * dy);
            dab(s, x, y, 0x120e0a, .6f * sat((r + 5 - sqrtf(sqr(dx - 3) + sqr(dy - 5))) * .23f));
            if (!bell) {
                uint32_t c = gold((dx * .62f + dy * .78f) / r, -16);
                c = tint(c, 0x321c0a, sat(d - r + 1));
                dab(s, x, y, c, r + .5f - d);
                continue;
            }
            /* Spun brass flares out into a rolled rim. The dark opening
               leaves room for the clapper to swing below it. */
            float width = 5.6f + 2.6f * sqr(sat((dy + 4) / 6));
            float height = dy + 11 - 5 * sqr(dx / 6);
            float edge = fminf(width - fabsf(dx), fminf(height, 4 - dy));
            uint32_t c = gold(dx / width, (int)(-23 + 31 * ridge(dy + 8, 2) - 12 * ridge(dy + 2, 1)));
            if (dy > 1) c = grade(c, dy < 2.5f ? 38 : -26);
            dab(s, x, y, c, .5f + edge);
            float bowl = sqrtf(sqr(dx / 8) + sqr((dy - 4) / 2.3f));
            dab(s, x, y, bowl < .71f ? 0x472313 : 0xe1ac56, sat(3 * (1.1f - bowl)));
        }
    if (bell)
        screw_head(s, cx, cy - 10.5f, 1.7f);
    else
        screw_head(s, cx, cy, 1.3f);
}

/* A pressed bronze quarter-round joins the wall to the next rail.
   Its inner lip follows the same arc as the six collision segments. */
static void return_guide(Surface s, const Part *p) {
    float r = BEND_RADIUS;
    for (int j = -2; j <= r + 1; j++)
        for (int i = -2; i <= r + 1; i++) {
            int x = (int)p->a + (int)p->c * i, y = (int)p->b - j;
            float u = (x + .5f - p->a) * p->c, v = p->b - y - .5f;
            float d = sqrtf(sqr(r - u) + sqr(r - v)) - r;
            float fade = sat(fminf(r - u, r - v) * .18f) * sat(fminf(u, v) * .45f + 1);
            uint32_t c = grade(0x652d11, noise2(x, y) / 14);
            c = tint(c, gold(d * .24f, 7), sat(4 - d));
            c = tint(c, 0xffdd84, .7f * ridge(d + 2.8f, .8f));
            dab(s, x, y, c, fade * sat(d + 4));
        }
    screw_head(s, p->a + p->c * 2.4f, p->b - 2.4f, 2.6f);
}

/* The order is shared by the installed clock and Python's preview. */
void mfx_art(uint32_t *px, uint8_t *alpha, int w, int h, int top, const Part *parts, int n) {
    Surface s = {px, alpha, w, h, top};
    if (!alpha) {
        if (w != W || h != H || top != 0) return;
        tray(s);
        instrument(s, 345, 42, 29, 1);
        shaft(s);
    }
    for (int i = 0; i < n; i++) {
        Part p = parts[i];
        /* Leave the upper and lower transfer mouths open in the front
           plate. The full guard is still present behind the glass. */
        if (!alpha && p.kind == P_WALL && p.a > 700) {
            if (p.b < 100)
                p.b = p.d - 11;
            else
                p.d = p.b + 16;
        }
        if (p.kind == P_RAIL || p.kind == P_WALL)
            beam(s, &p, i);
        else if (p.kind != P_BEND)
            pin_face(s, &p);
    }
    for (int i = 0; i < n; i++)
        if (parts[i].kind == P_BEND) return_guide(s, parts + i);
}
