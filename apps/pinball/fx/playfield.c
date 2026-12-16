/* Pinball Workshop. Included by pinballfx.c. Reuse the marble run's Surface,
   antialiased dab, wood grain and slotted screw, including on transparent sprites. */
#include "playfield.h"

static uint32_t add_light(uint32_t base, uint32_t c, float f) {
    int n = (int)(f * 256);
    return (byteval((base >> 16 & 255) + ((int)(c >> 16 & 255) * n >> 8)) << 16) |
           (byteval((base >> 8 & 255) + ((int)(c >> 8 & 255) * n >> 8)) << 8) |
           byteval((base & 255) + ((int)(c & 255) * n >> 8));
}

static uint32_t steel(float u, int bias) {
    /* Overhead strip, dark horizon and warm reflection from the playfield. */
    uint32_t c = tint(0x141924, 0xacbfcb, .92f - fabsf(u + .24f));
    c = tint(c, 0xffffff, ridge(u + .47f, .31f) + .59f * ridge(u + .89f, .17f));
    c = tint(c, 0xffedcb, .8f * ridge(u - .67f, .24f));
    return grade(c, bias);
}

static void spill(Surface s, float cx, float cy, float r, uint32_t c, float level) {
    for (int y = (int)(cy - r); y < cy + r; y++)
        for (int x = (int)(cx - r); x < cx + r; x++) {
            float t = 1 - (sqr(x + .5f - cx) + sqr(y + .5f - cy)) / (r * r);
            if (t <= 0 || (unsigned)x >= (unsigned)s.w || (unsigned)y >= (unsigned)s.h) continue;
            uint32_t *q = s.px + y * s.w + x;
            *q = add_light(*q, c, t * t * t * level);
        }
}

static void spot(Surface s, float x, float y, float r, uint32_t c, float a) {
    for (int j = (int)(y - r - 1); j <= y + r; j++)
        for (int i = (int)(x - r - 1); i <= x + r; i++)
            dab(s, i, j, c, a * sat(r + .5f - sqrtf(sqr(i + .5f - x) + sqr(j + .5f - y))));
}

static void jewel(Surface s, float cx, float cy, float r, uint32_t c, float power) {
    if (power > 0) spill(s, cx, cy, 6 * r, c, .52f * power);
    for (int y = (int)(cy - r - 2); y < cy + r + 2; y++)
        for (int x = (int)(cx - r - 2); x < cx + r + 2; x++) {
            float u = (x + .5f - cx) / r, v = (y + .5f - cy) / r, d = sqrtf(u * u + v * v);
            if (d > 1 + 2 / r) continue;
            uint32_t q = tint(steel(-v, 0), 0x050712, sat((d - 1) * r - .1f));
            uint32_t lens = tint(0x110b15, c, .94f - .67f * d * d - .13f * v);
            lens = add_light(lens, c, power * (1.4f - .96f * d));
            lens = tint(lens, 0xfffbe6, power * sat(1.42f - 1.8f * d) + sat(1 - 9 * (sqr(u + .27f) + sqr(v + .35f))));
            dab(s, x, y, tint(q, lens, r * (1 - d) + .5f), r * (1 - d) + 2);
        }
}

enum { INK_LINE, CHROME, BRASS, SHADOW_LINE, RUBBER };
/* Closest point on a finite cylinder. Specular bands wrap the end caps. */
static void rod(Surface s, float x0, float y0, float x1, float y1, float r, int material, uint32_t c, float a) {
    float dx = x1 - x0, dy = y1 - y0, inv = 1 / (dx * dx + dy * dy + .0001f);
    int left = (int)(fminf(x0, x1) - r - 1), right = (int)(fmaxf(x0, x1) + r + 1);
    for (int y = (int)(fminf(y0, y1) - r - 1); y <= fmaxf(y0, y1) + r; y++) {
        /* Limit the scan of diagonal rails to a narrow strip. */
        int lo = left, hi = right;
        if (fabsf(dy) > r) {
            float centre = x0 + dx * (y + .5f - y0) / dy, span = (r + 1) * (1 + fabsf(dx / dy));
            if (centre - span > left) lo = (int)(centre - span);
            if (centre + span < right) hi = (int)(centre + span);
        }
        for (int x = lo; x <= hi; x++) {
            float u = x + .5f - x0, v = y + .5f - y0, t = sat((u * dx + v * dy) * inv);
            u -= t * dx;
            v -= t * dy;
            float d = sqrtf(u * u + v * v);
            if (d > r + .5f) continue;
            float h = (u * .72f + v * .92f) / r;
            if (fabsf(dx) < .4f * fabsf(dy)) h = u / r;
            uint32_t col = c;
            if (material == CHROME) col = steel(h, noise2(x, y) / 25);
            if (material == BRASS) col = gold(h, noise2(x, y) / 22);
            if (material == RUBBER)
                col = tint(tint(c, 0x180b16, .72f * sat(h)), 0xffede4, .34f * ridge(h + .45f, .49f));
            float alpha = material == SHADOW_LINE ? sat((r - d) * .24f) : sat(r + .5f - d);
            dab(s, x, y, col, a * alpha);
        }
    }
}

static float inset(float dx, float dy, float w, float h, float r) {
    float a = fabsf(dx) - w + r, b = fabsf(dy) - h + r;
    if (a < 0 || b < 0) return r - fmaxf(a, b);
    return r - sqrtf(a * a + b * b);
}

static void star(Surface s, float cx, float cy, float radius, uint32_t ink) {
    for (int y = (int)(cy - radius); y < cy + radius; y++)
        for (int x = (int)(cx - radius); x < cx + radius; x++) {
            float u = x + .5f - cx, v = y + .5f - cy;
            float angle = remainderf(atan2f(u, -v), 1.25663706f);
            float dist = sqrtf(u * u + v * v);
            dab(s, x, y, ink, .5f + .33f * (radius - dist * cosf(angle)) - fabsf(dist * sinf(angle)));
        }
}

/* Lit, screen-printed plywood under a clear coat. Preserve each theme's
   illustration and layer the enamel pinstripes and lamp pools over it. */
static void field(Surface s, uint32_t trim, uint32_t accent) {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < s.w; x++) {
            uint32_t *q = &s.px[y * s.w + x];
            float d = inset(x - 279.5f, y - 239.5f, 276, 236, 20);
            int grit = noise2(x, y);
            if (d < 17) {
                float h = (x < 22 || y < 22) ? -1 : 1;
                uint32_t c = d < 0             ? 0x080911
                             : d < 2           ? 0x27212a
                             : d < 6           ? steel((d - 4) * .45f * h, grit / 16)
                             : d < 7 || d > 15 ? 0x130e16
                             : d > 12.8f && d < 14.4f
                                 ? 0xffbc60
                                 : grade(trim, grain(y, x) * .77f + grit / 34 + 26 * ridge(d - 8, 1.4f));
                *q = c;
                continue;
            }
            float x0 = x - 269, y0 = y - 196;
            float shade = .17f + .36f * (sqr(x0 / 275) + sqr(y0 / 290));
            uint32_t c = tint(*q, 0x060716, shade);
            /* A two-colour sunburst and flecks of aluminium in the ink. */
            /* Fold into the first octant. This atan approximation is accurate
               to a fraction of a degree and avoids a trig call per pixel. */
            float ax = fabsf(x0), ay = fabsf(y0);
            float slope = fminf(ax, ay) / (fmaxf(ax, ay) + .0001f);
            float phase = slope * (3.f + 1.043f * (1 - slope));
            float stripe = fabsf(phase - roundf(phase));
            float rays = .078f * sat((stripe - .13f) * 7) + .085f * ridge(stripe - .46f, .025f);
            c = add_light(c, accent, rays * (.3f + .65f * sat((y - 115) * .008f)));
            float sheen = ridge(x + .43f * y - 196, 91);
            c = add_light(c, 0xabdeff, .087f * sheen * sheen + .047f * ridge(x + .43f * y - 272, 16));
            *q = grade(c, grit / 32 + grain(y, x) / 9);
        }
}

static void apron(Surface s, int side, uint32_t trim, uint32_t accent) {
    int start = side ? 351 : 25, end = side ? 497 : 217;
    for (int y = 328; y < 456; y++)
        for (int x = start; x < end; x++) {
            float u = side ? 497 - x : x - 25, v = y - (side ? 328 : 331);
            float roof = v - u * (side ? .432f : .316f), inside = (side ? 147 : 192) - u - fmaxf(0, (v - 60) * .8f);
            float d = fminf(inside, fminf(roof, fminf(124 - v, u - 1)));
            if (d < 0) continue;
            uint32_t c = tint(0x101421, trim, .52f * sat((v - 32) / 80));
            c = grade(c, noise2(x, y) / 29 + fibre(.014f * x, y) / 24 + 22 * ridge(u - 40, 32));
            float motif = v - .325f * u;
            if (motif > 58 && motif < 83) c = tint(c, accent, .43f);
            if (ridge(motif - 53, 1) + ridge(motif - 88, 1) > 0) c = grade(accent, 28);
            if (d < 4) c = d < 1 ? 0x08091a : steel((d - 2.5f) * .68f, -40);
            dab(s, x, y, c, d + .5f);
        }
    int cx = side ? 439 : 109, cy = 425;
    for (int i = -1; i <= 1; i++) {
        float x = cx + 23 * i;
        spot(s, x, cy, 11, 0x180f19, 1);
        spot(s, x, cy, 10, 0xc28b50, 1);
        spot(s, x, cy, 9, 0x201b2a, 1);
        star(s, x, cy, 7, 0xffdd89);
    }
    screw_head(s, side ? 484 : 39, side ? 370 : 371, 3);
    screw_head(s, side ? 484 : 39, 440, 3);
}

static void launch_lane(Surface s) {
    for (int y = 130; y < 449; y++)
        for (int x = 502; x < 540; x++) {
            float u = x - 520.5f, d = inset(u, y - 289, 17.8f, 158, 13);
            uint32_t c = d < 1.5f ? 0x0c101a
                         : d < 5
                             ? steel((3 - d) * .5f, -17)
                             : grade(0x10121a, (int)(38 * ridge(u + 7, 7) + 14 * ridge(u - 8, 3) + noise2(x, y) / 30));
            dab(s, x, y, c, d + .5f);
        }
    for (int y = 169; y < 210; y += 15) {
        for (int i = -1; i <= 1; i += 2) rod(s, 521, y - 4, 521 + i * 7, y + 2, 1.55f, INK_LINE, 0xabebff, 1);
        spill(s, 521, y, 18, 0x46cbff, .36f);
    }
    rod(s, 521, 423, 521, 445, 5, CHROME, 0, 1);
    for (int y = 425; y < 444; y += 4) rod(s, 513, y, 529, y - 2, 1.65f, BRASS, 0, 1);
    rod(s, 513, 423, 529, 423, 3, RUBBER, 0xc23c28, 1);
    rod(s, 513, 422, 529, 422, 1, CHROME, 0, 1);
}

/* Selective backlighting behind the original screen print. These positions
   correspond to the eleven artwork functions in the two front ends. */
static void lamp(Surface s, float x, float y, uint32_t c) {
    spill(s, x, y, 16, c, .47f);
    spot(s, x, y, 2.2f, c, 1);
    spot(s, x, y - .3f, 1.2f, 0xfffbc8, .91f);
}

static void themed_lights(Surface s, int id) {
    static const uint32_t bulbs[] = {0xffae38, 0xff3852, 0x43ceff};
    switch (id) {
    case 0: /* Pier and Ferris wheel */
        for (int i = 0; i < 28; i++) {
            float a = i * .224399475f;
            float x = 248 + 63 * cosf(a), y = 106 + 63 * sinf(a);
            if (i % 2 == 0) {
                rod(s, 248, 106, x, y, .67f, INK_LINE, 0xfbb572, .74f);
                lamp(s, x, y + 2, bulbs[i % 3]);
            } else
                spot(s, x, y, 1.5f, 0xffdd93, 1);
        }
        for (int i = 0; i < 14; i++) {
            float x = 74 + 28 * i;
            lamp(s, x, 182, 0xffb338);
            for (int j = 0; j < 6; j++) {
                float u = x + noise2(i, j) * .053f, v = 200 + 7 * j + noise2(j, i) * .018f;
                rod(s, u - 3, v, u + 4, v, .62f, INK_LINE, 0xffc167, .53f - .067f * j);
            }
        }
        spill(s, 248, 106, 62, 0xff893c, .42f);
        break;
    case 1: { /* Brass wheels */
        const int gears[][3] = {{198, 110, 54}, {283, 137, 42}, {340, 83, 30}};
        for (int i = 0; i < 3; i++) {
            int x = gears[i][0], y = gears[i][1], r = gears[i][2];
            for (int v = -r; v <= r; v++)
                for (int u = -r; u <= r; u++) {
                    float d = sqrtf(u * u + v * v);
                    if (d > r || d < r - 12) continue;
                    float band = ridge(d - r + 10, 1.4f) + ridge(d - r + 7, 1.1f);
                    dab(s, x + u, y + v, gold((u + v) * .78f / r, 0), band * .88f);
                }
            for (int k = 0; k < 10; k++) {
                float t = k * .628319f;
                spot(s, x + (r - 8) * cosf(t), y + (r - 8) * sinf(t), 1.6f, 0x2e1420, .86f);
            }
            screw_head(s, x, y, 6);
            spill(s, x - 12, y - 8, r, 0xff851b, .27f);
        }
        break;
    }
    case 2: /* Gas giant with a curved terminator and rings */
        spill(s, 237, 84, 87, 0xd254ea, .32f);
        for (int y = 57; y <= 162; y++)
            for (int x = 202; x <= 307; x++) {
                float u = (x - 255) / 52.f, v = (y - 110) / 52.f, r = u * u + v * v;
                if (r > 1) continue;
                float z = sqrtf(1 - r), lat = y - z * 10 + 4 * u;
                float l = sat(.55f * z - .67f * u - .51f * v);
                uint32_t base = tint(0x603d97, 0xff9971, .51f + .34f * sinf(lat * .35f) + .13f * sinf(lat * 1.7f));
                uint32_t c = tint(0x1b153c, base, l);
                c = add_light(c, 0xe0aeff, .94f * sat((r - .82f) * 6));
                dab(s, x, y, c, .96f);
            }
        for (int j = 0; j < 3; j++)
            for (int i = 0; i < 110; i++) {
                float a = i * .02856f, x = 255 + (89 + 4 * j) * cosf(a), y = 115 + (23 + 3 * j) * sinf(a);
                spot(s, x, y, j == 1 ? 1.9f : 1.2f, j == 1 ? 0xffc988 : 0xf8b39a, .89f);
            }
        for (int i = 0; i < 8; i++) lamp(s, 51 + (i * 678) % 419, 37 + ((36 * i * i * 7 + 78 * i) % 192), 0x739aff);
        break;
    case 3: /* Lanterns under the eaves */
        spill(s, 305, 84, 54, 0xffbc6f, .55f);
        for (int i = 0; i < 3; i++) {
            int x = 207 + 36 * i;
            rod(s, x, 146, x, 153, 1, INK_LINE, 0xffd88b, 1);
            jewel(s, x, 155, 4.5f, 0xff3014, .96f);
        }
        break;
    case 4:
        for (int k = 0; k < 3; k++)
            for (int i = 1; i < 16; i += 2) {
                float t = i / 16.f, x = k == 0 ? 48 + 207 * t : k == 1 ? 255 + 217 * t : 60 + 410 * t;
                float y = k == 0 ? 70 - 26 * t : k == 1 ? 44 + 26 * t : 120;
                lamp(s, x, y + (k < 2 ? 104 : 160) * t * (1 - t) + 2, bulbs[(i / 2) % 3]);
            }
        for (int i = 0; i <= 8; i++) rod(s, 255, 40, 150 + 26.25f * i, 176, .78f, INK_LINE, 0xffac53, .73f);
        for (int i = 0; i < 8; i++) lamp(s, 163 + i * 26.25f, 181, 0xff9524);
        break;
    case 5:
        for (int y = 88; y < 141; y++)
            for (int x = 186; x < 331; x++) {
                float d = sqr((x - 258) / 72.f) + sqr((y - 114) / 26.f);
                if (d < 1) dab(s, x, y, steel((y - 114) / 26.f, 0), .58f);
            }
        for (int i = 0; i < 4; i++) jewel(s, i < 3 ? 214 + i * 32 : 306, 113, 6, 0x31c5ff, .95f);
        for (int i = 0; i < 24; i++) spot(s, 69 + (i * 97) % 380, 39 + (i * 53) % 200, 1.4f, 0xc7f5ff, .83f);
        spill(s, 254, 112, 103, 0x00b7ee, .22f);
        break;
    case 6:
        spill(s, 330, 92, 76, 0xff811f, .5f);
        lamp(s, 172, 154, 0xffb13e);
        for (int i = 0; i < 9; i++) {
            int x = 176 + 22 * i;
            spot(s, x, 169, 4, 0x412536, .9f);
            spot(s, x, 169, 2.5f, 0xffb153, .86f);
            lamp(s, x, 193, 0xff7c20);
        }
        break;
    case 7:
        spill(s, 258, 73, 88, 0xff3505, .72f);
        for (int i = 0; i < 26; i++) {
            float x = 258 + noise2(i, 34) * .43f, y = 48 + (i * 37) % 24;
            spot(s, x, y, i % 3 ? .84f : 1.43f, 0xffdf7c, .85f);
        }
        for (int j = -1; j < 2; j += 2)
            for (int i = 0; i < 9; i++) lamp(s, 258 + j * (20 + i * 5) + noise2(j, i) * .025f, 80 + i * 9, 0xff5115);
        break;
    case 8:
        for (int i = 1; i < 8; i++) lamp(s, 80 + 350 * i / 8.f, 211 - 126 * i / 8.f, 0xff9b32);
        spill(s, 240, 219, 61, 0xff8b24, .42f);
        break;
    case 9:
        for (int k = 0; k < 3; k++)
            for (int i = 0; i < 5; i++)
                lamp(s, 255 + (i - 2) * (30 - k * 7), 186 - k * 31 - 6 * sinf(.7854f * i), bulbs[(i + k) % 3]);
        spill(s, 255, 64, 48, 0xffbf3d, .71f);
        for (int i = 0; i < 4; i++) spill(s, 90 + 84 * i, 199, 51, 0xff912c, .34f);
        break;
    case 10:
        spill(s, 331, 79, 79, 0xffb34d, .43f);
        for (int i = 0; i < 4; i++) spill(s, 182 + 36 * i, 148, 29, 0xff9b16, .63f);
        spill(s, 246, 184, 39, 0x89af21, .56f);
        break;
    }
}

void pfx_cabinet(uint32_t *px, const float rails[10][4], uint32_t trim, uint32_t accent, int art) {
    Surface s = {px, NULL, 556, H, 0};
    field(s, trim, accent);
    themed_lights(s, art);
    apron(s, 0, trim, accent);
    apron(s, 1, trim, accent);
    launch_lane(s);
    /* Drain chute. */
    for (int y = 416; y < 457; y++)
        for (int x = 244; x < 324; x++) {
            float u = x - 284, v = y - 433;
            float d = inset(u, v, 33, 18, 14);
            uint32_t c = d < 2   ? 0x0b0b17
                         : d < 6 ? steel((4 - d) * .49f, -30)
                                 : grade(0x03030a, 24 * ridge(v - 9, 3) + 42 * ridge(u + 24, 3));
            dab(s, x, y, c, d + .5f);
        }
    for (int i = 0; i < 5; i++) {
        int x = 268 + i * 8;
        rod(s, x, 436, x, 442, 1, INK_LINE, 0x522d1b, .9f);
    }
    for (int i = 0; i < 10; i++) {
        const float *p = rails[i];
        rod(s, p[0] + 3, p[1] + 6, p[2] + 3, p[3] + 6, 11, SHADOW_LINE, 0x040415, .81f);
        rod(s, p[0], p[1] + 3, p[2], p[3] + 3, 6, RUBBER, 0x343243, 1);
        rod(s, p[0], p[1], p[2], p[3], 5.4f, CHROME, 0, 1);
        if (i < 8) rod(s, p[0], p[1], p[2], p[3], 1.4f, BRASS, 0, .8f);
        screw_head(s, p[0], p[1], 3.65f);
        screw_head(s, p[2], p[3], 3.65f);
    }
    /* Small general illumination lamps under the rail. */
    for (int i = 0; i < 13; i++) {
        int x = 91 + i * 28;
        spill(s, x, 42, 48, i % 2 ? 0xff9950 : 0x39acff, .32f);
        jewel(s, x, 34, 2.65f, i % 2 ? 0xff8828 : 0x47bfff, 1);
    }
    for (int j = 0; j < 2; j++) {
        int side = j ? -1 : 1, cx = j ? 487 : 35;
        for (int i = 0; i < 5; i++) {
            float x = cx, y = 123 + 47 * i;
            spill(s, x, y, 60, 0x459bff, .34f);
            jewel(s, x, y, 2.6f, 0x3cafff, .9f);
        }
        /* Pinstriped inserts behind the slingshots. */
        for (int i = 0; i < 4; i++) {
            float px0 = j ? 450 : 82, py0 = j ? 325 : 330;
            rod(s, px0, py0 - 6 * i, j ? 353 : 213, 374 - 6 * i, i == 1 ? 2.5f : .7f, INK_LINE,
                i == 1 ? accent : 0xffde99, .64f);
        }
        for (int i = 0; i < 4; i++) {
            float x = (j ? 472 : 51) + side * (j ? 25 : 36) * i;
            float y = (j ? 330 : 328) + 11 * i;
            spill(s, x, y, 27, 0xff933d, .43f);
            jewel(s, x, y, 3.1f, 0xff9431, .84f);
        }
    }
}

/* Two wire runners and an acrylic trough following the ball's elevated
   quadratic path. The support feet sit on its ground projection. */
static void wireform(Surface s, const float *p, uint32_t accent) {
    enum { N = 46 };
    float x[N + 1], y[N + 1], nx[N + 1], ny[N + 1], z[N + 1];
    for (int i = 0; i <= N; i++) {
        float t = (float)i / N, u = 1 - t;
        z[i] = 4 * p[6] * u * t;
        x[i] = u * u * p[0] + 2 * u * t * p[2] + t * t * p[4];
        y[i] = u * u * p[1] + 2 * u * t * p[3] + t * t * p[5] - z[i];
        float dx = u * (p[2] - p[0]) + t * (p[4] - p[2]),
              dy = u * (p[3] - p[1]) + t * (p[5] - p[3]) - 2 * p[6] * (u - t);
        float inv = 1 / sqrtf(dx * dx + dy * dy);
        nx[i] = -dy * inv;
        ny[i] = dx * inv;
        if (i)
            rod(s, x[i - 1] + 5, y[i - 1] + z[i - 1] + 6, x[i] + 5, y[i] + z[i] + 6, 13, SHADOW_LINE, 0x030511, .31f);
    }
    for (int i = 6; i < N; i += 9) {
        float foot = y[i] + z[i];
        spot(s, x[i] + 2, foot + 2, 6, 0x050618, .7f);
        screw_head(s, x[i], foot, 4.5f);
        rod(s, x[i], y[i], x[i], foot, 3.25f, CHROME, 0, 1);
        rod(s, x[i] - 3, foot - 2, x[i] + 3, foot - 2, 1.5f, BRASS, 0, 1);
    }
    for (int i = 1; i <= N; i++) rod(s, x[i - 1], y[i - 1] + 1, x[i], y[i] + 1, 10, INK_LINE, 0x193848, .39f);
    const float offsets[] = {-10, 10, -5.7f, 5.7f};
    for (int i = 0; i <= N; i += 3)
        rod(s, x[i] - 10 * nx[i], y[i] - 10 * ny[i], x[i] + 10 * nx[i], y[i] + 10 * ny[i], 1.6f, BRASS, 0, 1);
    for (int k = 0; k < 4; k++) {
        float a = offsets[k];
        for (int pass = 0; pass < 2; pass++)
            for (int i = 1; i <= N; i++) {
                float h = pass ? -1 : 1, r = k < 2 ? 2.2f : 1.15f;
                float x0 = x[i - 1] + a * nx[i - 1], y0 = y[i - 1] + a * ny[i - 1] + h;
                float x1 = x[i] + a * nx[i], y1 = y[i] + a * ny[i] + h;
                rod(s, x0, y0, x1, y1, r, pass ? CHROME : INK_LINE, 0x080e19, 1);
                if (pass && k < 2) rod(s, x0 - .65f, y0 - .8f, x1 - .65f, y1 - .8f, .54f, INK_LINE, 0xe4fbff, .86f);
            }
    }
    for (int i = 0; i <= N; i += N)
        for (int j = -1; j <= 1; j += 2) screw_head(s, x[i] + j * nx[i] * 10, y[i] + j * ny[i] * 10 - 1, 2.7f);
    for (int i = 2; i < N; i += 6) {
        float a = p[0] < 260 ? 9 : -9;
        jewel(s, x[i] + a * nx[i], y[i] + a * ny[i] - 1, 1.8f, accent, .82f);
    }
}

static void pop_cap(Surface s, float cx, float cy, uint32_t c, float power) {
    /* Chrome collar, translucent fluted lens and double printed cap. */
    for (int y = (int)cy - 19; y <= cy + 19; y++)
        for (int x = (int)cx - 20; x <= cx + 20; x++) {
            float u = x + .5f - cx, v = (y + .5f - cy) * 1.07f, r = sqrtf(u * u + v * v);
            if (r > 19) continue;
            float h = (.65f * u + .83f * v) / fmaxf(r, 1);
            float a = atan2f(v, u);
            float flutes = cosf(a * 24);
            uint32_t m = steel(h * 1.1f, 19 * flutes);
            if (r < 16.8f) {
                m = tint(0x270a18, c, .66f - .3f * h + .18f * flutes);
                m = add_light(m, c, power * (.22f + .57f * ridge(r - 14.4f, 2)));
                m = tint(m, 0xffefe7, .84f * ridge(r - 16, 1.1f) * sat(-h + .24f));
            }
            if (r < 12.4f) m = gold(h, 0);
            if (r < 10.7f) m = tint(c, 0x280619, .32f + .35f * h);
            if (r < 9.1f) m = add_light(m, c, .3f * power);
            m = tint(m, 0xfff4f0, .51f * ridge(u + .34f * v + 7, 3) * sat((-v + 6) * .11f));
            dab(s, x, y, m, 18.8f - r);
        }
    star(s, cx, cy, 8, 0xffeeb6);
    spot(s, cx - 8, cy - 8, 1.45f, 0xffffff, .97f);
    spot(s, cx - 5, cy - 10, .9f, 0xffffff, .9f);
}

static void insert(Surface s, float cx, float cy, uint32_t c, int letter) {
    for (int y = (int)cy - 20; y <= cy + 20; y++)
        for (int x = (int)cx - 20; x <= cx + 20; x++) {
            float u = x + .5f - cx, v = y + .5f - cy, d = sqrtf(u * u + v * v);
            if (d >= 20) continue;
            uint32_t q = 0x070b19;
            if (d < 18) q = steel((v + .4f * u) / 18, -20);
            if (d < 16) q = 0x071324;
            if (d < 14.4f) {
                q = tint(0x07101a, c, .72f + .15f * cosf(20 * atan2f(v, u)));
                q = add_light(q, c, .55f * sat(1 - d / 14));
                q = tint(q, 0xbce8fa, .47f * ridge(d - 13.5f, 1.5f) + .17f * sat((-v - u * .42f - 3) * 2));
            }
            dab(s, x, y, q, 19.6f - d);
        }
    if (!letter) star(s, cx, cy, 10, 0xfff6c5);
}

static void spinner_blade(Surface s, float x, float y, float a, uint32_t c) {
    float u = cosf(a) * 11, v = sinf(a) * 11;
    rod(s, x - u, y - v + 2, x + u, y + v + 2, 3.6f, INK_LINE, 0x100f24, .9f);
    rod(s, x - u, y - v, x + u, y + v, 3.1f, CHROME, 0, 1);
    rod(s, x - u, y - v, x + u, y + v, 1.45f, INK_LINE, c, 1);
    screw_head(s, x, y, 3);
}

static void sling_cover(Surface s, const float *p, uint32_t c, uint32_t glow) {
    float cx = (p[0] + p[2] + p[4]) / 3, cy = (p[1] + p[3] + p[5]) / 3;
    spill(s, cx, cy, 46, c, .46f);
    for (int i = 0; i < 3; i++) {
        int a = 2 * i, b = (a + 2) % 6;
        rod(s, p[a] + 3, p[a + 1] + 6, p[b] + 3, p[b + 1] + 6, 7, SHADOW_LINE, 0x080313, .77f);
    }
    for (int y = (int)cy - 21; y <= cy + 25; y++)
        for (int x = (int)cx - 28; x <= cx + 28; x++) {
            float d = 99;
            for (int i = 0; i < 3; i++) {
                int a = 2 * i, b = (a + 2) % 6;
                float u = p[b] - p[a], v = p[b + 1] - p[a + 1];
                float z = (x + .5f - p[a]) * v - (y + .5f - p[a + 1]) * u;
                d = fminf(d, (p[0] < p[2] ? -z : z) / sqrtf(u * u + v * v));
            }
            if (d < 0) continue;
            uint32_t paint = add_light(c, glow, .41f * sat(d * .13f) + .19f * ridge(x + .43f * y - cx - .43f * cy, 6));
            if (d < 5) paint = d < 3 ? tint(c, 0x170c17, .6f) : 0xfedb82;
            dab(s, x, y, paint, 1);
        }
    for (int i = 0; i < 3; i++) {
        int a = 2 * i, b = (a + 2) % 6;
        rod(s, p[a], p[a + 1], p[b], p[b + 1], 3.7f, RUBBER, i == 1 ? 0xd9d5b6 : 0x952423, 1);
        rod(s, p[a], p[a + 1] - 2, p[b], p[b + 1] - 2, 1.15f, CHROME, 0, 1);
    }
    for (int i = 0; i < 6; i += 2) screw_head(s, p[i], p[i + 1] - 1, 3.8f);
    jewel(s, cx, cy, 3.5f, glow, .95f);
}

static void drop_target(Surface s, float cx, float cy, uint32_t c) {
    for (int y = (int)cy - 13; y <= cy + 10; y++)
        for (int x = (int)cx - 8; x <= cx + 8; x++) {
            float u = x + .5f - cx, v = y + .5f - cy, d = inset(u, v + 2, 7.8f, 10, 2);
            uint32_t q = steel(u / 8, -31);
            if (d > 1) q = grade(c, (int)(36 * ridge(u + 4, 3) + 65 * ridge(v + 9, 1.5f) - 99 * sat(v * .25f)));
            if (d > 2.6f && d < 3.5f) q = 0xffefba;
            dab(s, x, y, q, d + .5f);
        }
    spot(s, cx, cy - 2, 3.4f, tint(c, 0x310d1a, .69f), 1);
    spot(s, cx, cy - 2, 1.95f, 0xfff6d8, 1);
}

void pfx_fixture(uint32_t *px, int stride, int kind, const float *p, uint32_t c, uint32_t glow, int letter) {
    Surface s = {px, NULL, stride, H, 0};
    float x = p[0], y = p[1];
    switch (kind) {
    case RAMP:
        wireform(s, p, glow);
        break;
    case SPINNER:
        rod(s, x + 2, y + 5, x + 5, y + 7, 18, SHADOW_LINE, 0x03061a, .78f);
        insert(s, x, y, c, 1);
        spinner_blade(s, x, y, 0, glow);
        break;
    case TARGETS:
        rod(s, x + 2, y + 3, p[4] + 2, p[5] + 3, 12, SHADOW_LINE, 0x010414, .9f);
        rod(s, x, y, p[4], p[5], 10, CHROME, 0, 1);
        rod(s, x, y, p[4], p[5], 8.4f, INK_LINE, 0x0a0713, 1);
        for (int i = 0; i < 6; i += 2) drop_target(s, p[i], p[i + 1], c);
        break;
    case GUIDE:
        rod(s, x + 3, y + 6, p[2] + 3, p[3] + 6, 9, SHADOW_LINE, 0x07051a, .91f);
        rod(s, x, y, p[2], p[3], 6.3f, CHROME, 0, 1);
        rod(s, x, y, p[2], p[3], 3.9f, RUBBER, c, 1);
        screw_head(s, x, y, 4);
        screw_head(s, p[2], p[3], 4);
        break;
    case PAD:
        insert(s, x, y, c, letter);
        break;
    case BUMPER:
        spill(s, x, y, 49, c, .54f);
        rod(s, x + 2, y + 5, x + 5, y + 7, 23, SHADOW_LINE, 0x030513, .86f);
        spot(s, x, y + 2, 19.6f, 0x070915, 1);
        for (int i = -1; i <= 1; i += 2) rod(s, x + i * 10, y + 10, x + i * 10, y + 14, 2.25f, CHROME, 0, 1);
        pop_cap(s, x, y - 4, c, 1);
        break;
    case SLING:
        sling_cover(s, p, c, glow);
        break;
    case ARROWS: /* Flush arrow inserts at the featured entrance */
        for (int j = 0; j < 3; j++) {
            float v = y + 11 * j;
            spill(s, x, v + 5, 18, glow, .16f);
            for (int k = -1; k <= 1; k += 2) {
                rod(s, x, v + 2, x + 7 * k, v + 8, 3.05f, INK_LINE, 0x0b1423, 1);
                rod(s, x, v + 2, x + 7 * k, v + 8, 1.86f, INK_LINE, grade(glow, 16 - 45 * j), 1);
            }
        }
        break;
    }
}

/* Backglass. The gold lettering is painted in perspective on the reverse
   of the glass. Stroke coordinates are in the sign's local frame. */
static void marquee(Surface s, uint32_t trim) {
    for (int y = 20; y < 124; y++)
        for (int x = 18; x < 226; x++) {
            float u = x - 122, v = y - 72, d = inset(u, v, 101, 51, 13);
            if (d < 0) continue;
            float angle = atan2f(u, 64 - v);
            float ray = .5f + .5f * cosf(32 * angle);
            uint32_t q = add_light(trim, 0xf85b23, .25f * ray + .6f * sat(1 - fabsf(u) / 110));
            if (y >= 82) q = tint(trim, 0x080719, .65f);
            if (y == 82 || y == 83) q = 0xf6be64;
            if (d < 6) q = d < 2 ? 0x0a0910 : d < 5 ? gold((d - 3.5f) * .61f, 0) : 0x281321;
            dab(s, x, y, grade(q, noise2(x, y) / 24), d);
        }
    static const uint8_t strokes[][4] = {{0, 31, 0, 1},     {0, 1, 14, 1},      {14, 1, 17, 4},    {17, 4, 17, 14},
                                         {17, 14, 14, 17},  {14, 17, 0, 17},    {29, 1, 29, 31},   {41, 31, 41, 1},
                                         {41, 1, 59, 31},   {59, 31, 59, 1},    {71, 1, 71, 31},   {71, 1, 85, 1},
                                         {85, 1, 88, 4},    {88, 4, 88, 12},    {88, 12, 85, 16},  {85, 16, 71, 16},
                                         {85, 16, 89, 19},  {89, 19, 89, 28},   {89, 28, 86, 31},  {86, 31, 71, 31},
                                         {100, 31, 108, 1}, {108, 1, 112, 1},   {112, 1, 120, 31}, {103, 21, 117, 21},
                                         {131, 1, 131, 31}, {131, 31, 146, 31}, {157, 1, 157, 31}, {157, 31, 172, 31}};
    for (int pass = 0; pass < 4; pass++)
        for (unsigned i = 0; i < sizeof strokes / sizeof *strokes; i++) {
            float x0 = strokes[i][0], y0 = strokes[i][1], x1 = strokes[i][2], y1 = strokes[i][3];
            float dy = pass == 0 ? 5 : pass == 1 ? 3 : 0;
            float ax = 36 + x0 + .19f * (15 - y0), ay = 36 + y0 + dy + 5 * sqr((x0 - 86) / 86);
            float bx = 36 + x1 + .19f * (15 - y1), by = 36 + y1 + dy + 5 * sqr((x1 - 86) / 86);
            const uint32_t ink[] = {0x17071c, 0xe03617, 0x2a0e1a, 0xffe99c};
            const float weight[] = {5.9f, 5, 5, 3.6f};
            rod(s, ax, ay, bx, by, weight[pass], INK_LINE, ink[pass], 1);
        }
    for (int y = 30; y < 79; y++)
        for (int x = 26; x < 218; x++) {
            uint32_t *q = s.px + y * s.w + x;
            if (*q == 0xffe99c) *q = tint(0xffb42b, 0xfffde5, sat((67 - y) / 20.f) + .42f * ridge(y - 66, 3));
        }
    for (int i = 0; i < 10; i++) jewel(s, 41 + 18 * i, 30, 1.65f, 0xff8c29, 1);
}

static void led(Surface s, float x, float y, int vertical, int on) {
    for (int v = -4; v < 25; v++)
        for (int u = -4; u < 5; u++) {
            float d = fminf(2.65f - abs(u), 10.7f - abs(v - 10) - abs(u));
            int i = (int)x + (vertical ? u : v), j = (int)y + (vertical ? v : u);
            uint32_t c = on ? tint(0xff5c0a, 0xffec91, 1 - .32f * abs(u)) : 0x381e1a;
            dab(s, i, j, c, d + .5f);
            if (on) {
                uint32_t *q = s.px + j * s.w + i;
                *q = add_light(*q, 0xff4812, .27f * sat(1 + d * .29f));
            }
        }
}

static void readout(Surface s, int hour, int minute) {
    int hh = hour % 12 ? hour % 12 : 12;
    const int digit[] = {hh >= 10 ? 1 : 10, hh % 10, minute / 10, minute % 10};
    static const uint8_t segments[] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111, 0};
    for (int i = 0; i < 4; i++) {
        int mask = segments[digit[i]], x = 39 + i * 35 + (i >= 2 ? 12 : 0), y = 169;
        static const int pos[][3] = {{2, 0, 0}, {24, 2, 1}, {24, 26, 1}, {2, 48, 0}, {0, 26, 1}, {0, 2, 1}, {2, 24, 0}};
        for (int j = 0; j < 7; j++) {
            const int *p = pos[j];
            if (mask & (1 << j)) spill(s, x + p[0] + (p[2] ? 0 : 10), y + p[1] + 10 * p[2], 22, 0xff3904, .19f);
            led(s, x + p[0], y + p[1], p[2], mask & (1 << j));
        }
    }
    for (int y = 182; y < 210; y += 23) {
        spill(s, 109, y, 14, 0xff5609, .46f);
        spot(s, 109, y, 3.1f, 0xffad3f, 1);
        spot(s, 109, y, 1.85f, 0xffe68b, 1);
    }
    for (int y = 144; y < 226; y++)
        for (int x = 30; x < 214; x++) {
            float a = ridge(x + .52f * y - 152, 25);
            dab(s, x, y, 0xffcabb, .056f * a);
        }
}

void pfx_console(uint32_t *px, int stride, uint32_t trim, uint32_t accent, int hour, int minute, int letters, int balls,
                 int active) {
    Surface s = {px, NULL, stride, H, 0};
    for (int y = 0; y < H; y++)
        for (int x = 0; x < 244; x++) {
            float u = x - 121.5f, v = y - 239.5f, d = inset(u, v, 118, 236, 19);
            float h = (x < 22 || y < 22) ? -1 : 1;
            int grit = noise2(x, y);
            uint32_t q = 0x080911;
            if (d >= 0) {
                q = grade(0x1a1c26, grit / 27 + fibre(x * .009f, y) / 30 + (int)(12 * ridge(x + .18f * y - 100, 79)));
                if (d < 16)
                    q = d < 2             ? 0x251b21
                        : d < 6           ? steel((d - 4) * .45f * h, grit / 16)
                        : d < 7 || d > 15 ? 0x130e16
                        : d > 12.8f && d < 14.4f
                            ? 0xffbc60
                            : grade(trim, grain(y, x) * .77f + grit / 34 + 26 * ridge(d - 8, 1.4f));
            }
            float b = inset(u, y - 181, 100, 53, 11);
            if (b >= 0) {
                q = b < 2   ? 0x0c090d
                    : b < 5 ? steel((b - 3) * .56f, -43)
                    : b < 8 ? 0x0a070a
                            : grade(0x200e10, grit / 58 + 10 * ridge(x + .37f * y - 109, 18));
            }
            b = inset(u, y - 365, 100, 29, 7);
            if (b >= 0)
                q = b < 1.5f   ? 0x080914
                    : b < 3.5f ? gold(b - 2.6f, -40)
                               : grade(0x130d14, grit / 54 + (x % 3 == 0 && y % 3 == 0 ? 11 : 0));
            if (y > 399 && y < 429 && fabsf(u) < 93) {
                int dy = y % 6, dx = (x + 3 * ((y / 6) & 1)) % 6;
                float r = sqr(dx - 3) + sqr(dy - 3);
                if (r < 6) q = r <= 3 ? 0x03040a : dy > 3 ? 0x4b4751 : 0x11101c;
            }
            px[y * stride + x] = q;
        }
    marquee(s, trim);
    readout(s, hour, minute);
    for (int y = 239; y <= 284; y++)
        for (int x = 24; x <= 219; x++) {
            float d = inset(x - 122, y - 262, 98, 21, 7);
            if (d >= 0) px[y * stride + x] = d < 2 ? 0x514441 : 0x0e0d15;
        }
    if (letters >= 0)
        for (int i = 0; i < 4; i++) {
            int x0 = 53 + 46 * i, lit = letters & (1 << i);
            for (int y = 244; y <= 280; y++)
                for (int x = x0 - 20; x <= x0 + 20; x++) {
                    float d = inset(x - x0, y - 262, 18, 17, 5);
                    if (d < 0) continue;
                    uint32_t q = lit ? 0xff991e : 0x183240;
                    q = grade(q, 13 * ridge(x - x0 + 6, 9) + 23 * ridge(y - 250, 4) - 20 * ridge(y - 275, 3));
                    if (d < 2) q = steel((d - 1) * .8f, -41);
                    dab(s, x, y, q, d + .5f);
                }
            if (lit) spill(s, x0, 262, 33, 0xffb732, .46f);
        }
    for (int i = 0; i < 3; i++) {
        int x = 119 + 34 * i;
        int live = active && i == balls - 1;
        spot(s, x, 311, 13, 0x080711, 1);
        spot(s, x, 310, 11.8f, 0xba8044, 1);
        jewel(s, x, 310, 9.7f, live ? 0xff9229 : i >= balls ? 0x6699ba : 0x422b2a, live ? .98f : 0);
    }
    for (int i = 0; i < 2; i++) {
        int x = i ? 211 : 33;
        screw_head(s, x, 443, 3.4f);
        rod(s, x, 329, x + (i ? -79 : 79), 329, .75f, INK_LINE, 0xa6845d, .87f);
    }
    star(s, 122, 329, 5, accent);
}
