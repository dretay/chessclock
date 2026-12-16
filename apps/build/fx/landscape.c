/* A cool distant valley in morning haze. Clouds use a broad envelope broken
   up by turbulent edges, with a slightly offset field for self-shadow. */
static float cloud(float x, float y) {
    return noise(x * .011f, y * .018f) + .48f * noise(x * .021f + 73, y * .036f) + .24f * noise(x * .049f, y * .071f) +
           .12f * noise(x * .092f, y * .14f) + .056f * noise(x * .19f, y * .24f);
}

static void sky(void) {
    float dusk = 4 * daylight_k * (1 - daylight_k);
    int sun_y = 169 + 120 * (1 - daylight_k) * (1 - daylight_k);
    float glow = sat((daylight_k - .18f) * 2);
    for (int y = 0; y < 360; y++) {
        float k = sat(y / 303.f);
        Color c = grad(env(0x070f28, 0x1660a9), env(0x55668a, 0xffeed1), k * k * .52f + k * .48f);
        c = grad(c, 0xff8a51, dusk * k * k);
        Color tops = grad(env(0x374269, 0xfff8e8), 0xffc6a1, dusk);
        Color basec = env(0x192748, 0x96b4d3);
        for (int x = 0; x < W; x++) {
            float d = (x - 95) * (x - 95) + (y - sun_y) * (y - sun_y);
            Color p = grad(c, env(0xa5d3ff, 0xfff9d5), (.16f + daylight_k * .5f) / (1 + .000067f * d));
            if ((hash2(x, y) & 2047) == 0) p = grad(p, 0xfffffc, (1 - daylight_k) * (.6f + grain(x, y, 5) * .02f));
            float f = cloud(x + 26, y + 87) + .0024f * y - .79f;
            if (f > -.12f) {
                float shade = cloud(x + 21, y + 79) + .0024f * y - .79f;
                Color billow = grad(tops, basec, .64f * sat(shade * 2.2f) + .26f * sat(f));
                p = grad(p, billow, sat((f + .12f) * 4) * (.55f + daylight_k * .4f));
            }
            pixel(x, y, tint(p, grain(x, y, 2)));
        }
    }
    if (glow > 0) {
        spot(95, sun_y, 146, 146, 0xffb661, .45f * glow);
        spot(95, sun_y, 63, 63, 0xffedbb, .7f * glow);
        spot(95, sun_y, 27, 27, 0xfff5d1, .96f * glow);
        for (int j = -13; j <= 13; j++)
            for (int i = -13; i <= 13; i++)
                veil(95 + i, sun_y + j, grad(0xffac65, 0xfffeed, daylight_k), glow * sat(12.5f - sqrtf(i * i + j * j)));
    }
    if (daylight_k < .36f) {
        float moon = 1 - daylight_k / .36f;
        spot(95, 169, 64, 64, 0xa5dfff, .32f * moon);
        for (int j = -17; j <= 17; j++)
            for (int i = -17; i <= 17; i++)
                if ((i - 7) * (i - 7) + (j + 6) * (j + 6) > 235)
                    veil(95 + i, 169 + j, 0xfffbe3, moon * sat(16 - sqrtf(i * i + j * j)));
    }
    for (int l = 0; l < 3; l++) {
        Color m = grad(env(0x38496b, 0x94abc7), env(0x192e50, 0x537b85), l * .5f);
        for (int x = 0; x < W; x++) {
            int top = 247 + l * 30 + 29 * noise(x * .009f, 13 + l) + 13 * noise(x * .031f, l + 4) +
                      4 * noise(x * .09f, l) + grain(x, l, 2);
            for (int y = top; y < 380; y++) {
                float glint = noise((x + y * .6f) * .048f, y * .01f) * 6 + grain(x, y, 3);
                pixel(x, y, grad(tint(m, (int)glint), env(0x465d81, 0xfde5c4), (y - top) * .008f));
            }
        }
    }
}

static void skyline(void) {
    for (int l = 0; l < 3; l++) {
        for (int x = -18; x < W;) {
            unsigned seed = hash2(x, 67 + l);
            int w = 12 + seed % 28 + l * 6, top = 262 + l * 29 + (seed >> 8) % 56;
            if ((seed & 7) == 1) top -= 48;
            Color wall = tint(env(0x223455, 0xb3bec6), grain(x, l, 5) - l * 12);
            Color glass = grad(wall, env(0x020f25, 0x457087), .49f);
            rect(x, top, w, 390 - top, wall);
            rect(x + w * 3 / 4, top, w / 4, 390 - top, tint(glass, -13));
            rect(x + 3, top - 4, w / 2, 4, tint(wall, -7));
            if (seed % 3 == 1) {
                rect(x + 7, top - 14, 1, 11, glass);
                if (daylight_k < .5f) pixel(x + 7, top - 14, 0xff6951);
            }
            rect(x, top, w * 3 / 4, 1, tint(wall, 18));
            for (int y = top + 4; y < 380; y += 5 + l)
                for (int i = x + 2; i < x + w - 3; i += 4 + l) {
                    Color p = tint(glass, grain(i, y, 4) - (i > x + w * 3 / 4 ? 13 : 0));
                    if (hash2(i, y) % 7 < 2) p = grad(p, 0xffca83, (1 - daylight_k) * .81f);
                    rect(i, y, seed & 1 ? 3 : 2, l + 2, p);
                }
            x += w + 3 + seed % 15;
        }
    }
    for (int y = 220; y < 383; y++)
        for (int x = 0; x < W; x++) {
            float sun = 1.f / (1 + .00002f * ((x - 95) * (x - 95) + (y - 169) * (y - 169)));
            veil(x, y, env(0x405778, 0xffe2bc), (.11f + sun * .53f) * sat((y - 220) * .012f));
        }
    for (int x = 0; x < W; x += 8) {
        int y = 360 + grain(x, 51, 5);
        for (int t = 0; t < 14; t++) {
            int u = x + grain(x, t, 5), v = y + grain(t, x, 5) + 16;
            Color c = paint(grad(0x193d46, 0x9ea94b, .47f + grain(x, t + 55, 5) * .026f));
            disk(u, v, 7, c);
            for (int j = 0; j < 42; j++) {
                int a = grain(u, j, 4), b = grain(v, j + 57, 4);
                if (a * a + b * b < 68) rect(u + a, v + b, 2, 2, tint(c, grain(u, j + 7, 5) - b * 3 - a));
            }
        }
    }
}

static void yard(void) {
    for (int y = 389; y < H; y++)
        for (int x = 0; x < W; x++) {
            float v = noise(x * .045f, y * .34f);
            int n = grain(x, y, 5) + v * 14 + grain(x / 3, y, 4);
            Color c = env(0x514957, 0xbf9363);
            if (y < 396) c = tint(c, -30);
            if (y >= 457) c = env(0x242738, 0x5c6063);
            if (y == 457 || y == 458) c = 0x272938;
            if (y == 459) c = paint(0x928b7c);
            if ((y == 463 || y == 464 || (y >= 475 && x % 120 < 68)) && n > -22)
                c = paint(y > 470 ? 0xf8c25a : 0xe3decb);
            if ((y >= 420 && y < 426) || (y >= 439 && y < 445)) n -= ((x + y * 2) % 11 < 7 ? 22 : 7);
            pixel(x, y, tint(c, n * (.38f + daylight_k * .29f)));
        }
    for (int i = 0; i < 425; i++) {
        int x = hash2(i, 1) % 800, y = 396 + hash2(i, 14) % 61, w = 1 + hash2(i, 71) % 5;
        rect(x, y, w, 1, paint(tint(0x795c44, grain(x, y, 5))));
        rect(x, y - 1, (w + 1) / 2, 1, paint(tint(0xd3ad84, grain(x, y, 6))));
    }
    for (int x = 0; x < W; x += 5)
        for (int y = 365; y < 390; y++) {
            int t = (y - 365) % 10;
            veil(x + (t > 5 ? 10 - t : t), y, 0x152029, .58f);
            veil(x + 5 - (t > 5 ? 10 - t : t), y, 0xb6c2be, .44f);
        }
    for (int x = 9; x < W; x += 63) {
        rect(x, 362, 3, 30, paint(0x354448));
        rect(x, 362, 1, 29, paint(0xb1bac0));
    }
    rect(0, 364, W, 2, paint(0x5c6667));
    rect(0, 364, W, 1, paint(0xc2c3b4));
    for (int x = 600; x < 668; x += 60) {
        rect(x, 370, 3, 38, paint(0x603922));
        rect(x, 370, 1, 38, paint(0xeec185));
    }
    spot(645, 411, 73, 7, 0x291b16, .72f);
    for (int j = 0; j < 5; j++) {
        int x = 587 + j * 2, y = 402 - 7 * j;
        Color c = j % 2 ? 0xbe5025 : 0xb4a18b;
        rect(x, y, 80 - j * 4, 7, paint(tint(c, -59)));
        rect(x, y, 79 - j * 4, 5, paint(c));
        rect(x, y, 80 - j * 4, 1, paint(tint(c, 64)));
        rect(x + 3, y + 2, 74 - j * 4, 1, paint(tint(c, -24)));
        for (int i = 603; i <= 656; i += 52) rect(i, y, 3, 7, paint(0x4c5153));
    }
}

static void girder(int x, int y, int u, int v, int w) {
    stroke(x + 1, y + 1, u + 1, v + 1, w + 1, paint(0x583328));
    stroke(x, y, u, v, w, paint(0xe79214));
    stroke(x - 1, y - 1, u - 1, v - 1, .9f, paint(0xffdf64));
}
static void tower(void) {
    Color deep = paint(0x834216), gold = paint(0xffb321), iron = paint(0x29333b);
    spot(725, 411, 72, 9, 0x28161b, .85f);
    for (int x = 699; x <= 721; x += 22) rect(x, 113, 3, 293, deep);
    for (int y = 120; y < 400; y += 28) {
        stroke(700, y, 722, y + 28, 2, deep);
        stroke(722, y, 700, y + 28, 2, deep);
        stroke(713, y + 5, 722, y, 2, deep);
        stroke(722, y, 713, y + 33, 2, deep);
    }
    for (int x = 698; x <= 705; x += 7) rect(x, 123, 1, 281, iron);
    for (int y = 125; y < 404; y += 5) rect(698, y, 7, 1, iron);
    for (int y = 124; y < 403; y += 28) {
        girder(691, y, 712, y + 28, 2);
        girder(712, y, 691, y + 28, 2);
        girder(690, y, 712, y, 2);
    }
    for (int x = 690; x <= 713; x += 23) {
        girder(x, 114, x, 405, 4);
        for (int y = 123; y < 400; y += 56) {
            rect(x - 3, y - 2, 7, 7, deep);
            rect(x - 3, y - 2, 6, 5, gold);
            pixel(x, y, iron);
        }
    }
    rect(673, 398, 59, 12, paint(0x66615f));
    rect(673, 398, 51, 10, paint(0xa49c8b));
    rect(673, 398, 51, 2, paint(0xe7d3b4));
    for (int x = 680; x < 720; x += 8) rect(x, 396, 3, 4, iron);
    for (int x = 158; x < 784; x += 26) stroke(x, 101, x + 13, 109, 2, deep);
    for (int x = 152; x < 776; x += 26) {
        girder(x, 110, x + 13, 98, 2);
        girder(x + 13, 98, x + 26, 110, 2);
    }
    girder(776, 110, 789, 98, 2);
    for (int y = 98; y <= 110; y += 12) girder(151, y, 790, y, 3);
    rect(150, 112, 644, 2, iron);
    for (int x = 157; x < 770; x += 104) rect(x, 108, 4, 6, deep);
    for (int x = 736; x <= 790; x += 13) rect(x, 85, 1, 13, iron);
    rect(736, 85, 55, 1, iron);
    rect(736, 89, 55, 1, iron);
    for (int x = 753; x <= 789; x += 9) {
        rect(x, 111, 9, 28, iron);
        rect(x, 114, 8, 23, paint(0x837c72));
        rect(x, 114, 2, 23, paint(0xb3a894));
        rect(x + 3, 117, 2, 3, iron);
    }
    for (int j = 0; j < 3; j++) {
        int x = j == 0 ? 176 : j == 1 ? 438 : 779;
        stroke(x, 97, 702, 48, 1.6f, iron);
        stroke(x, 97, 702, 45, .7f, paint(0x737168));
    }
    girder(688, 98, 702, 46, 4);
    girder(702, 46, 716, 98, 4);
    for (int y = 60; y < 99; y += 9) girder(702 - (y - 46) / 4, y, 702 + (y - 46) / 4 + 2, y + 8, 2);
    rect(693, 44, 19, 5, iron);
    rect(700, 39, 5, 5, 0xdd3724);
    spot(702, 40, 13, 13, 0xff301b, 1 - daylight_k);
    rect(701, 39, 3, 2, 0xffecad);
    rect(681, 112, 41, 8, iron);
    rect(681, 113, 41, 3, gold);
    rect(660, 114, 28, 26, deep);
    rect(659, 113, 25, 25, gold);
    rect(657, 113, 29, 3, iron);
    rect(661, 117, 21, 16, env(0xffc46b, 0x18394f));
    rect(662, 117, 19, 6, env(0xffdd90, 0x7da8b9));
    rect(670, 117, 2, 16, iron);
    stroke(682, 118, 675, 126, 1, paint(0xf6e2bd));
    rect(657, 138, 31, 3, iron);
    for (int x = 165; x <= 750; x += 195) {
        rect(x - 5, 114, 11, 4, iron);
        rect(x - 4, 117, 8, 2, env(0xfff9d4, 0x979383));
        spot(x, 118, 32, 28, 0xffd986, (1 - daylight_k) * .55f);
    }
}
void bfx_scene(Color *pixels, float day) {
    canvas = pixels;
    daylight_k = day;
    sky();
    skyline();
    yard();
    tower();
    // Access lights and spill along the inside of the fence.
    for (int x = 53; x < W; x += 553) {
        rect(x, 309, 3, 84, paint(0x374049));
        rect(x, 309, 1, 83, paint(0xaeb9be));
        rect(x - 13, 315, 29, 3, paint(0x232e38));
        for (int i = -10; i < 19; i += 10) {
            rect(x + i - 4, 305, 10, 10, paint(0x1f2731));
            rect(x + i - 3, 306, 8, 7, env(0xffede0, 0xbcc7c3));
            rect(x + i - 3, 306, 8, 1, paint(0x727678));
        }
        spot(x, 309, 58, 56, 0xffdf95, .66f * (1 - day));
        spot(x, 309, 23, 20, 0xffedd2, .89f * (1 - day));
        spot(x + 10, 395, 147, 44, 0xffbd6f, .46f * (1 - day));
    }
}
