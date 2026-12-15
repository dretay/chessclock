/* Small assemblies shared by the native machine and the Python preview.
   Called after kfx_clear, while shapes can still be added to the frame. */
static void button(float x, float y, float r, uint32_t c) {
    kfx_ell(x, y, r, r, 0, c);
}

void wk_axle(float x, float y, float r) {
    button(x, y, r + 1, 0x181e1c);
    button(x, y, r, 0xd09135);
    kfx_ring(x, y, r - .4f, .9f, 0xffdfa0);
    kfx_line(x - r * .48f, y + r * .21f, x + r * .48f, y - r * .21f, 1.2f, 0x332319);
}

/* The ratio of the pitch radii equals the ratio of the tooth counts.
   Each pinion is half a tooth out of phase with its driving wheel. */
static void wheelwork(float x, float y, float r, int teeth, float a) {
    float base = r - 2;
    uint32_t brass = teeth >= 14 ? 0xb67b35 : 0xce9654;
    kfx_group();
    for (int i = 0; i < teeth; i++) {
        float b = a + i * 6.2831853f / teeth, c = cosf(b), s = sinf(b);
#define T(u, v) x + (u) * c - (v) * s, y + (u) * s + (v) * c
        float tooth[] = {T(base - 1, -2.8f), T(r + 1.7f, -1.55f), T(r + 1.7f, 1.55f), T(base - 1, 2.8f)};
        kfx_poly(tooth, 4, brass);
#undef T
    }
    for (int j = 0; j < 3; j++) {
        float b = a + j * 1.04719755f, u = (base - 2) * cosf(b), v = (base - 2) * sinf(b);
        kfx_line(x - u, y - v, x + u, y + v, r > 24 ? 4 : 2.5f, brass);
    }
    kfx_ring(x, y, base - 1.75f, 4.1f, brass);
    kfx_ring(x, y, base - 3.8f, 1.1f, 0x704527);
    kfx_ring(x, y, base - .4f, .85f, 0xffd684);
    kfx_ring(x, y, base - 2, .8f, 0x885625);
    wk_axle(x, y, r > 24 ? 6 : 4);
}

void wk_seconds(double wall) {
    float turns = (float)fmod(wall, 600) / 60;
    wheelwork(221, 332, 32, 21, turns * 12.56637f);
    wheelwork(271, 332, 18, 12, .2617994f - turns * 21.99115f);
    wheelwork(38, 254, 19, 14, -turns * 18.84956f);
    wheelwork(71, 254, 14, 10, .3141593f + turns * 26.38938f);
    float a = (float)fmod(wall, 60) * .104719755f, s = sinf(a), c = cosf(a);
    kfx_group();
    kfx_line(354 - 6 * s, 45 + 6 * c, 354 + 20 * s, 45 - 20 * c, 1.65f, 0xff6539);
    button(354, 45, 3.5f, 0xfcb83d);
    button(354, 45, 1, 0x342419);
}

void wk_domino(float x, float y, int dir, float angle, int number, uint32_t color) {
    /* Once a tile reaches the next one its upper edge rests against
       that tile's back. Work from the last (horizontal) tile. */
    float stop = 1.5707963f;
    for (int i = 6; i > number; i--) stop += asinf((22 * cosf(stop) - 9) / 38);
    angle = fminf(stop, angle);
    float c = cosf(angle), s = sinf(angle);
#define POINT(u, v) x + dir *((u) * c + (v) * s), y + (u) * s - (v) * c
    float slab[] = {POINT(-9, 0), POINT(0, 0), POINT(0, 38), POINT(-9, 38)};
    kfx_poly(slab, 4, color);
    kfx_line(POINT(-8, 19), POINT(-1, 19), .9f, 0x4c2d1b);
    for (int i = 0; i < 2; i++) {
        int count = 1 + (number + 2 * i) % 3;
        float z = 9.5f + 19 * i;
        for (int j = 0; j < count; j++) {
            float height = z + 4.2f * (j - (count - 1) * .5f);
            button(POINT(-4.6f, height), 1.28f, 0xfff0c5);
        }
    }
#undef POINT
}

void wk_wheel(float x, float y, float a) {
    button(x, y, 7.5f, 0x1e2225);
    kfx_ring(x, y, 6.7f, 1, 0x474340);
    button(x, y, 4.6f, 0xc9d0cc);
    for (int i = 0; i < 5; i++) {
        float u = a + i * 1.256637f;
        button(x + 3 * cosf(u), y + 3 * sinf(u), .9f, 0x26211c);
    }
    button(x, y, 1.65f, 0xeeb153);
}

void wk_car(float x, float y, int d, float spin, uint32_t paint) {
    kfx_group();
#define P(u, v) x + d *(u), y - (v)
    float body[] = {P(0, 8), P(1, 18), P(6, 21), P(36, 21), P(47, 18), P(50, 15), P(50, 8)};
    float roof[] = {P(8, 20), P(15, 32), P(29, 32), P(39, 20)};
    float glass[] = {P(12, 21), P(17, 30), P(28, 30), P(35, 21)};
    kfx_poly(roof, 4, paint);
    kfx_poly(glass, 4, 0x699ca8);
    kfx_line(P(15, 22), P(20, 29), 1.2f, 0xe3f9f6);
    kfx_line(P(22, 21), P(22, 30), 2, 0x202b32);
    kfx_poly(body, 7, paint);
    kfx_line(P(2, 15), P(48, 15), 1, 0xffedb2);
    kfx_line(P(21, 17.5f), P(24, 17.5f), 1, 0xdcd9d2);
    kfx_line(P(-1, 9), P(51, 9), 2.5f, 0xadb5ba);
    button(P(47, 16), 2.15f, 0xffe6a8);
    button(P(2, 16), 1.8f, 0xde1510);
    wk_wheel(P(11, 7), d * spin);
    wk_wheel(P(39, 7), d * spin);
#undef P
}

static void pulley(float x, float y, float angle) {
    button(x, y, 9, 0x39271c);
    button(x, y, 8.25f, 0xe4b260);
    kfx_ring(x, y, 6.5f, 1.6f, 0x734220);
    for (int i = 0; i < 4; i++) {
        float a = angle + i * 1.5707963f;
        button(x + 4.55f * sinf(a), y + 4.55f * cosf(a), 1.35f, 0x543821);
    }
    wk_axle(x, y, 2.3f);
}

void wk_pail(float x, float y, float gate, float gy, float beam, float travel, int d) {
    kfx_group();
    float left = x + 8 * d, right = gate - 8 * d;
    kfx_line(x, beam, x, y - 9, 2.2f, 0xd1a368);
    kfx_line(gate, beam, gate, gy - 30, 2.2f, 0xd1a368);
    kfx_line(left, beam - 8, right, beam - 8, 2.1f, 0xd1a368);
    pulley(left, beam, d * travel / 8);
    pulley(right, beam, d * travel / 8);
    float stop[] = {gate - 4, gy - 30, gate + 4, gy - 30, gate + 4, gy, gate - 4, gy};
    kfx_poly(stop, 4, 0xe53a22);
    wk_axle(gate, gy - 27, 2);
    kfx_line(x - 14, y + 3, x, y - 10, 1.7f, 0xb4b7b6);
    kfx_line(x + 14, y + 3, x, y - 10, 1.7f, 0xb4b7b6);
    float shell[] = {x - 17, y, x + 17, y, x + 13, y + 25, x - 13, y + 25};
    kfx_poly(shell, 4, 0x2084c4);
    kfx_ell(x, y + 24, 13, 2.7f, 0, 0x24577d);
    kfx_line(x - 11, y + 23, x + 11, y + 23, 1.5f, 0x8bc1dc);
    kfx_line(x - 10, y + 4, x - 7, y + 21, 2.1f, 0x80c5e6);
    kfx_ell(x, y, 17, 3.2f, 0, 0xb7ced8);
    kfx_ell(x, y - .4f, 15, 2, 0, 0x19354a);
    button(x - 13, y + 5, 1.65f, 0xffcb76);
    button(x + 13, y + 5, 1.65f, 0xffcb76);
}

/* Blown glass with a wire stem, tungsten coil and a ribbed brass socket. */
void wk_bulb(float g) {
    kfx_group();
    if (g > 0) {
        kfx_shade(512);
        kfx_alpha((int)(g * 116));
        button(96, 334, 89, 0xff9b24);
        kfx_alpha((int)(g * 140));
        button(96, 334, 45, 0xffd566);
        kfx_alpha(256);
    }
    uint32_t glass = tint(0x8ebdc9, 0xfff798, g);
    kfx_line(96, 310, 96, 327, 19, glass);
    kfx_alpha((int)(162 + 94 * g));
    button(96, 334, 19.5f, glass);
    kfx_alpha(256);
    kfx_ring(96, 334, 19, .95f, tint(0xbcdcde, 0xfff6ba, g));
    for (int i = -1; i <= 1; i += 2) kfx_line(96 + 2 * i, 315, 96 + 6 * i, 337, 1.2f, tint(0x394041, 0xffd259, g));
    for (int j = 0; j < 6; j++)
        kfx_line(90 + 2 * j, 337 - 3 * (j % 2), 92 + 2 * j, 334 + 3 * (j % 2), 1.3f, tint(0x342a21, 0xffffff, g));
    if (g > 0) {
        kfx_alpha((int)(144 * g));
        button(96, 335, 24, 0xffffbb);
        kfx_alpha((int)(145 * g));
        button(96, 335, 14, 0xffffff);
        kfx_alpha(256);
    }
    kfx_shade(256);
    kfx_line(85, 301, 107, 301, 5, 0x382f25);
    for (int y = 304; y < 316; y += 3) kfx_line(87, y, 105, y, 3.2f, 0xca9347);
    kfx_line(85, 315, 107, 315, 3, 0x493226);
}

/* A spring-loaded brass hand with a sliding steel push rod. */
void wk_hand(float x, float y, float opening) {
    kfx_group();
    kfx_line(x - 60, y - 22, x - 8, y - 22, 13, 0x8c979c);
    kfx_line(x - 60, y - 25, x - 8, y - 25, 1.7f, 0xffebc7);
    kfx_line(x - 13, y - 30, x - 13, y - 14, 5, 0xbb7629);
    kfx_line(x - 7, y - 18, x + 7, y - 18, 12, 0xb5813d);
    for (int i = -1; i <= 1; i += 2) {
        float ex = x + i * (13 + 5 * opening), ey = y - 7 - 6 * opening;
        float tip = x + i * (9 + 11 * opening), ty = y + 3 - 10 * opening;
        kfx_line(x + i * 6, y - 18, ex, ey, 6, 0xdba447);
        kfx_line(ex, ey, tip, ty, 5.5f, 0xbd792e);
        kfx_line(tip, ty, tip - i * 2, ty - 1, 4, 0x232021);
        wk_axle(ex, ey, 2.6f);
    }
    wk_axle(x, y - 19, 5);
}

void wk_switch(float x, float y, float tilt) {
    kfx_group();
    float plate[] = {x - 12, y - 18, x + 12, y - 18, x + 12, y + 8, x - 12, y + 8};
    kfx_poly(plate, 4, 0x455058);
    for (int i = -1; i <= 1; i += 2) {
        wk_axle(x + i * 8, y + 4, 1.6f);
        wk_axle(x + i * 8, y - 14, 1.6f);
    }
    button(x, y - 6, 7, 0xe4a342);
    button(x, y - 6, 5, 0x251f19);
    float u = x + 10 * tilt, v = y - 25 + 3 * tilt * tilt;
    kfx_line(x, y - 6, u, v, 4.4f, 0xb0b7bb);
    button(u, v, 5, 0xf23a20);
    kfx_line(x - 5, y + 4, x + 5, y + 4, 2.5f, tilt < 0 ? 0x6ef394 : 0x211c19);
}

/* A mallet head is built in the handle's local frame, including both
   striking faces, so the polished bands follow the swing. */
void wk_hammer(float x, float y, float hx, float hy) {
    float s = (hx - x) / 76, c = (hy - y) / 76;
    kfx_group();
    kfx_line(x, y, hx, hy, 6.5f, 0xad6429);
#define P(u, v) hx + c *(u) + s *(v), hy - s *(u) + c *(v)
    float head[] = {P(-11, -8), P(11, -8), P(11, 8), P(-11, 8)};
    kfx_poly(head, 4, 0x65717d);
    kfx_line(P(-8, -5), P(8, -5), 2, 0xc4ced1);
    for (int j = -1; j <= 1; j += 2) {
        kfx_line(P(j * 10, -8), P(j * 10, 8), 4.5f, 0xb3b9bc);
        kfx_line(P(j * 7, -7), P(j * 7, 7), 1.45f, 0x352f2b);
    }
    kfx_line(P(-4, -11), P(4, -11), 4, 0xd3a042);
#undef P
    wk_axle(hx, hy, 3);
    wk_axle(x, y, 5.5f);
}

/* Foreground water occludes the hull and the bottom of the floating
   duck. The little ripples and glints move independently of the bob. */
void wk_water(float x0, float x1, float level, float bottom, double now) {
    float l = fminf(x0, x1) + 2, r = fmaxf(x0, x1) - 2, t = (float)fmod(now, 60) * 3.14159265f;
    float water[] = {l, level, r, level, r, bottom, l, bottom};
    kfx_group();
    kfx_alpha(103);
    kfx_poly(water, 4, 0x037fa1);
    kfx_alpha(135);
    float py = level;
    for (int i = 1; i <= 12; i++) {
        float x = l + (r - l) * i / 12;
        float y = level + .85f * sinf(i * 1.89f + t) + .6f * cosf(i * 1.08f - t * 2);
        kfx_line(x - (r - l) / 12, py, x, y, 1.5f, 0xe0ffff);
        py = y;
    }
    for (int j = 0; j < 5; j++) {
        float x = l + (r - l) * (.12f + .18f * j) + 2 * sinf(t + 2 * j);
        float y = level + (bottom - level) * (.37f + .17f * cosf(j * 3 + t));
        kfx_line(x - 3, y, x + 3, y, 1.1f, 0xc0f0ff);
    }
    kfx_line(l + 4, level + 1, l + 4, bottom - 1, 2, 0xf5ffff);
    kfx_line(r - 6, level + 1, r - 6, bottom - 1, 1.1f, 0xd7fffc);
    kfx_alpha(256);
}
