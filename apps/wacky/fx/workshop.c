/* Wacky Machine's cabinet and surface finishes. Included by the local
   kidfx.c so both the clock and the desktop viewer use the same lighting. */
static inline int clip8(int v) {
    return v < 0 ? 0 : v > 255 ? 255 : v;
}
static inline float unit(float t) {
    return t < 0 ? 0 : t > 1 ? 1 : t;
}
static inline uint32_t tint(uint32_t c, uint32_t b, float t) {
    return blend(c, b, (int)(unit(t) * 256));
}
static inline uint32_t exposure(uint32_t c, int l) {
    return (clip8((c >> 16) + l) << 16) | (clip8((int)(c >> 8 & 255) + l) << 8) | clip8((int)(c & 255) + l);
}
static inline int speck(int x, int y) {
    uint32_t k = (unsigned)x * 0x85ebca6bu + (unsigned)y * 0x93abd571u;
    k = (k ^ (k >> 13)) * 0xc2b2ae35u;
    return (int)((k ^ (k >> 16)) & 255) - 128;
}
static float grain(float x, int y) {
    int i = (int)floorf(x);
    float f = x - i;
    return (1 - f) * speck(i, y) + f * speck(i + 1, y);
}
static uint32_t walnut(int x, int y) {
    float w = grain(.009f * x, y / 22) * .012f;
    int v = y + (int)(grain(.021f * x, y / 16) * .012f + w);
    return exposure(0x85411f,
                    (int)(grain(.017f * x, v) * .161f + grain(.006f * x, v / 5) * .14f + speck(x, y) * .045f));
}
static inline float sq(float u) {
    return u * u;
}

/* Slotted brass fastener with a countersunk lip. */
static void stud(uint32_t *px, int x, int y) {
    for (int j = -5; j <= 5; j++)
        for (int i = -5; i <= 5; i++) {
            float d = sqrtf((float)(i * i + j * j));
            if (d > 5.2f) continue;
            float t = i * .68f + j * .73f;
            uint32_t c = d > 4                        ? (t > 0 ? 0xbe8650 : 0x2b170d)
                         : d > 3                      ? (t > 0 ? 0x71441b : 0xffdb81)
                         : fabsf(j + .55f * i) < .77f ? 0x381e13
                                                      : exposure(0xc58a43, (int)(-t * 18));
            uint32_t *p = px + (y + j) * W + x + i;
            *p = tint(*p, c, 5.1f - d);
        }
}

/* The clockwork sits in two milled openings in the backboard. */
static void housing(uint32_t *px, int cx, int cy, int r, int other) {
    for (int y = -r - 6; y <= r + 6; y++)
        for (int x = -r - 6; x <= r + other * 2 + 6; x++) {
            int u = x - r - other;
            float d = fminf(sqrtf(x * x + y * y) - r, sqrtf(u * u + y * y) - other);
            if (d > 5.5f) continue;
            int glint = (int)((y + .28f * x) * 1.3f);
            uint32_t c = d < 1   ? exposure(0x111d1f, y / 4 + speck(x, y) / 36)
                         : d < 2 ? exposure(0x94724c, glint)
                         : d < 4 ? exposure(0x453324, -glint)
                         : d < 5 ? exposure(0x9d774c, -glint)
                                 : 0x0a1a1c;
            uint32_t *p = px + (cy + y) * W + cx + x;
            *p = tint(*p, c, 5.5f - d);
        }
}

/* A metal conduit with flanged couplings, and three overhead picture lights. */
static void fittings(uint32_t *px) {
    for (int x = 10; x < W - 10; x++)
        for (int j = -5; j < 13; j++) {
            int sleeve = (x + 8) % 120 < 14;
            int d = abs(j);
            uint32_t *p = px + (284 + j) * W + x;
            if (d > (sleeve ? 5 : 3)) {
                if (j > 0) *p = tint(*p, 0x051216, (12 - j) * .06f);
                continue;
            }
            int shade = (int)(72 * unit(1 - fabsf(j + 1.6f) * .52f) - j * 10 + speck(x, j) / 28);
            *p = exposure(sleeve ? 0xb18447 : 0x824629, shade);
            if (sleeve && ((x + 8) % 120) % 10 == 2) *p = 0x482b1c;
        }
    housing(px, 221, 332, 32, 18);
    housing(px, 38, 254, 19, 14);
    for (int x = 160; x < 760; x += 240) {
        for (int i = -54; i <= 54; i++)
            for (int y = 94; y < 152; y++) {
                uint32_t *p = px + y * W + x + i;
                float f = sq(unit(1 - abs(i) * .019f));
                *p = tint(*p, 0xffc367, f * sq((152 - y) / 58.f) * .62f);
                if (abs(i) < 26 && y < 101) *p = exposure(0x955a2d, y == 96 ? 85 : y >= 99 ? -35 : 0);
                if (abs(i) < 21 && y >= 100 && y < 104) *p = y == 101 ? 0xfff5cb : 0xffcb72;
            }
    }
}

/* Recessed seconds dial in the clock panel. */
static void dial(uint32_t *px) {
    for (int y = -29; y <= 29; y++)
        for (int x = -29; x <= 29; x++) {
            float r = sqrtf(x * x + y * y);
            if (r > 29) continue;
            uint32_t *p = px + (45 + y) * W + 354 + x;
            if (r > 27)
                *p = 0x080b0c;
            else if (r > 23)
                *p = exposure(r > 24 ? 0xdba047 : 0x7e4517, -(x + y) * 2);
            else {
                *p = exposure(0x19262a, (int)(.48f * y));
                float a = atan2f(y, x);
                if ((r > 21 && cosf(60 * a) > .53f) || (r > 17.5f && cosf(12 * a) > .87f)) *p = 0xf7d393;
            }
        }
}

/* A framed panel of painted, perforated hardboard. Soft light falls from
   the lamps above it. Only the fixed scenery needs this pass. */
void wk_wall(uint32_t *px) {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int edge = x < W - 1 - x ? x : W - 1 - x;
            int bottom = H - 1 - y, top = y - 94;
            int e = edge < bottom ? edge : bottom;
            uint32_t c;
            if (y < 94) {
                c = walnut(x, y);
                if (y == 0 || y == 89) c = 0xd59452;
                if (y > 89) c = exposure(0x512615, -(y - 90) * 10);
                /* Recessed clock dial and matching enamel instruction panel. */
                int left = x < 404 ? 10 : 410, right = x < 404 ? 398 : 789;
                int a = (x - left) < (right - x) ? x - left : right - x, b = y < 45 ? y - 6 : 84 - y;
                float dx = fmaxf(0, 8 - a), dy = fmaxf(0, 8 - b);
                float d = 8 - sqrtf(dx * dx + dy * dy);
                if (d >= -2) {
                    if (d < 0)
                        c = 0x281509;
                    else if (d < 3)
                        c = exposure(d < 1 ? 0xffdd8d : d < 2 ? 0xcb8940 : 0x77401b, speck(x, y) / 10);
                    else {
                        c = exposure(x < 404 ? 0x162127 : 0x172b2f, (int)(14 * (1 - y * .012f) + speck(x, y) * .024f));
                        if (d < 6) c = tint(c, 0x050b0e, (6 - d) * .25f);
                    }
                }
            } else if (e < 9) {
                c = bottom < edge ? walnut(x, y) : walnut(y, x);
                if (e == 2 || e == 6) c = 0xd69250;
                if (e == 8) c = 0x300f06;
            } else {
                float v = (y - 93) * .00262f;
                float lamp = 0;
                for (int i = 160; i < 760; i += 240) {
                    float spot = (x - i) / (57 + 165 * v);
                    lamp += 1 / (1 + spot * spot + sq(v * 3.1f));
                }
                c = tint(0x082129, 0x4f8280, lamp * .84f + .04f);
                c = tint(c, 0xffce82, .20f * lamp * lamp);
                c = exposure(c, speck(x, y) / 27 + speck(x / 3, y / 3) / 60);
                int i = (x + 16) % 32 - 16, j = (y - 94) % 32 - 16;
                int r = i * i + j * j;
                if (r < 9) {
                    if (r <= 2)
                        c = tint(c, 0x07151b, .6f);
                    else if (r <= 5)
                        c = exposure(c, j > 0 ? 15 : -12);
                    else if (j > 0)
                        c = exposure(c, 7);
                }
                float ao = unit(1 - (e - 9) * .045f);
                float lintel = unit(1 - top * .041f);
                c = tint(c, 0x030c0e, .58f * ao * ao + .67f * lintel * lintel);
            }
            px[y * W + x] = c;
        }
    fittings(px);
    dial(px);
    for (int x = 20; x < 790; x += 759) {
        stud(px, x, 16);
        stud(px, x, 74);
    }
    stud(px, 388, 16);
    stud(px, 388, 74);
    stud(px, 420, 16);
    stud(px, 420, 74);
}

/* Section through the return tube. Behind the moving marble, refraction
   gathers the teal of the cabinet in the glass and darkens the edges. */
static int tube(uint32_t *pixel, uint8_t *a, int x, int y) {
    int u = x - 781;
    if (abs(u) > 16 || y < 186 || y > 417) return 0;
    int band = y < 194                ? y - 186
               : y >= 211 && y <= 218 ? y - 211
               : y >= 382 && y <= 389 ? y - 382
               : y >= 410             ? y - 410
                                      : -1;
    float strip = unit(1 - abs(u + 8) * .27f);
    if (band >= 0) {
        int level = band == 0 ? 67 : band == 1 ? 27 : band == 6 ? -36 : band == 7 ? -76 : 0;
        uint32_t brass = exposure(0xb17a37, level + (int)(strip * 73 - u * 3.6f) + speck(x, y) / 26);
        *pixel = abs(u) == 16 ? 0x472714 : brass;
        *a = 255;
        return 1;
    }
    if (abs(u) > 13) return 0;
    uint32_t glass = tint(0x123139, 0x397487, unit(1 - sq(u / 11.f)));
    glass = tint(glass, 0xb7e8f5, .44f * strip + .38f * unit(1 - abs(u - 11) * .5f));
    if (abs(u) == 13) glass = 0x84b7bc;
    if (u == -9 || u == -7) glass = tint(glass, 0xf6ffff, u == -9 ? .86f : .37f);
    if (y % 8 == 0 && u >= (y % 40 == 0 ? 4 : 8) && u <= 11) glass = 0xadc9bc;
    *pixel = glass;
    *a = abs(u) < 7 ? 175 : 245;
    return 1;
}

/* Bevel and light the fixed cutouts once. Work backwards for the shadow,
   so the samples above each pixel still have their original coverage. */
void wk_finish(uint32_t *px, uint8_t *alpha, int w, int h, int x0, int y0, int chute) {
    for (int y = 1; y < h - 1; y++)
        for (int x = 1; x < w - 1; x++) {
            int p = y * w + x;
            if (chute && tube(px + p, alpha + p, x + x0, y + y0)) continue;
            if (!alpha[p]) continue;
            int X = x + x0, Y = y + y0;
            uint32_t c = px[p] & 0xffffff;
            int grain = speck(X, Y) / 18;
            int slope = (alpha[p + w] - alpha[p - w]) * 2 + alpha[p + 1] - alpha[p - 1];
            int r = c >> 16, g = c >> 8 & 255, b = c & 255;
            /* Match the range between the three wood tones. Resampling
               a slope blends the oak edge into the darker end grain. */
            if (r >= 132 && r <= 235 && abs(r - g - 45) < 10 && abs(g - b - 47) < 12) {
                float edge = unit((g - 146) / 38.f);
                c = exposure(walnut(X, Y), (int)(23 + (g - 146) * 1.25f));
                c = tint(c, 0xeaa136, .1f + .32f * edge);
            } else if (c == 0x96a0ac || c == 0x646e7c || c == 0xc4c8cc) {
                /* Brushed steel catches a narrow reflection along each post. */
                c = exposure(c == 0x646e7c ? 0x807263 : 0xabb5ba, grain / 2 + (X % 5 == 1 ? 20 : -8));
            } else if (c == 0x786046 || (abs(r - 60) <= 4 && abs(g - 60) <= 4 && abs(b - 70) <= 4)) {
                c = exposure(0xc4833b, grain * 2);
            } else if (c == 0x96c4d6 || c == 0x78aabe || c == 0xcee8f6 || c == 0x96c8ec) {
                float u = (float)(x - w * .5f);
                c = tint(c, 0x23728c, .35f + .21f * sinf(.13f * u));
                c = tint(c, 0xe4feff, .55f * unit(1 - fabsf(u + 21) * .25f));
            } else if (r > 35 || g > 35 || b > 35)
                c = exposure(c, grain);
            if (slope > 0)
                c = blend(c, 0xffffdd, slope * 115 / 765);
            else if (slope < 0)
                c = blend(c, 0x120f16, -slope * 165 / 765);
            px[p] = c;
        }
    for (int y = h - 1; y >= 3; y--)
        for (int x = w - 1; x >= 1; x--) {
            int p = y * w + x;
            if (alpha[p] == 255) continue;
            int density = alpha[p - 3 * w - 1] * 2;
            if (y >= 10 && x >= 7) {
                for (int j = 4; j <= 10; j += 2)
                    for (int i = 1; i <= 7; i += 2) density += alpha[p - j * w - i];
            }
            int a = (density / 34) * (255 - alpha[p]) / 255;
            if (!a) continue;
            alpha[p] += a;
            px[p] = blend(px[p], 0x070b0d, 256 * a / alpha[p]);
        }
}

/* The reflection of a long window moves across an ellipsoid as it turns.
   Keep a cool fill along the underside, even on dark lacquer. */
static uint32_t lacquer(uint32_t c, float nx, float ny, float z, int l) {
    float ndl = unit(.79f * z - .51f * ny - .34f * nx);
    float spec = unit(.84f * z - .44f * ny - .31f * nx);
    spec *= spec;
    spec *= spec;
    spec *= spec;
    spec *= spec;
    float rim = unit(1 - 1.8f * z);
    uint32_t albedo = tint(0x0c0c19, c, .36f + .81f * ndl);
    albedo = tint(albedo, 0xb5ebff, rim * (.17f + .21f * unit(ny)));
    float bounce = unit(1 - fabsf(ny - .6f) * 6) * unit(1 - fabsf(nx - .17f) * 1.7f);
    albedo = tint(albedo, 0x9ed4e6, bounce * .24f * l / 256);
    float window = unit(4 - 12 * fabsf(nx + .34f)) * unit(2.2f - 12 * fabsf(ny + .47f));
    return tint(albedo, 0xfff9e4, (spec * .48f + window * .64f) * l / 256);
}

/* Polygons are mostly milled bars and enamelled sheet. Evaluate the
   bevel in the polygon's local frame so it follows a turning lever. */
typedef struct {
    float x, y, nx, ny;
} Edge;
static uint32_t enamel(uint32_t c, const Edge *edges, int n, float x, float y, float u, float v, int l) {
    float d = 2, light = 0;
    for (int i = 0; i < n; i++) {
        const Edge *e = edges + i;
        float f = (x - e->x) * e->nx + (y - e->y) * e->ny;
        if (f < d) {
            d = f;
            light = e->nx * .57f + e->ny * .86f;
        }
    }
    float gloss = unit(1 - fabsf(.25f - v) * 6);
    float roll = unit(1 - 3 * fabsf(.23f - u));
    uint32_t col = tint(c, 0x0a1016, .08f + .29f * v + .14f * u);
    col = tint(col, 0xffeed2, (.18f * gloss + .16f * roll) * l / 256);
    float bevel = unit(1.24f - d * .67f) * light;
    return bevel > 0 ? tint(col, 0xffefcc, .65f * bevel * l / 256) : tint(col, 0x181017, -.79f * bevel);
}
