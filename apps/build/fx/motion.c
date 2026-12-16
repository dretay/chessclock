/* Foreground mechanisms and people. All dimensions are in display pixels. */
static void box(float x, float y, float w, float h, Color c) {
    float p[] = {x, y, x + w, y, x + w, y + h, x, y + h};
    kfx_poly(p, 4, c);
}
static void dot(float x, float y, float r, Color c) { kfx_ell(x, y, r, r, 0, c); }
static void shadow(float x, float y, float w, float h) {
    kfx_alpha(44);
    for (int i = 0; i < 5; i++)
        kfx_ell(x + i * w * .045f, y, w * (.69f + i * .095f), h * (.46f + i * .18f), 0, 0x271b19);
    kfx_alpha(256);
}
/* A fabric windsock at the masthead, with a travelling ripple that
   increases towards the open end. Keep it clear of the text panels. */
static float flash;
void bfx_wind(float time) {
    kfx_group();
    flash = sinf(time * 7.1f);
    float gust = .5f + .5f * sinf(1.45f * time);
    kfx_line(708, 45, 708, 16, 1.5, 0x403438);
    kfx_line(708, 18, 716, 15, 1, 0x363438);
    kfx_line(708, 18, 716, 24, 1, 0x363438);
    float y = 19, r = 5;
    for (int i = 0; i < 8; i++) {
        float k = (i + 1) * .125f;
        float v = 19 + k * (3 + gust * 6 + 2.4f * sinf(4.2f * time - k * 5)), q = 5 - 2.6f * k;
        float x = 716 + 5 * i;
        float p[] = {x, y - r, x + 5, v - q, x + 5, v + q, x, y + r};
        kfx_poly(p, 4, i % 2 ? 0xffefd8 : 0xf55711);
        kfx_line(x, y + r - 1, x + 5, v + q - 1, 1.6f, i % 2 ? 0xc6ad93 : 0xad3513);
        y = v;
        r = q;
    }
    kfx_shade(512);
    kfx_alpha((int)(130 + 125 * flash));
    dot(702, 40, 2.7f, 0xff5720);
    kfx_alpha(256);
    kfx_shade(256);
}
static void beacon(float x, float y) {
    kfx_shade(512);
    kfx_alpha((int)(21 + 17 * flash));
    for (int i = 3; i < 10; i += 2) dot(x, y, i, 0xff710e);
    kfx_alpha(256);
    dot(x, y, 1.6f, 0xffce62);
    kfx_shade(256);
}
/* Cache the panel once on pickup. Use the same masonry, trim and
   glazing as the corresponding bay, including the entrance and garage. */
void bfx_panel(int kind, int bay, int floor, int bays) {
    kfx_sprite_own(30, 0, 0, NULL, NULL);
    Color *panel = calloc(50 * 36, 4);
    uint8_t *alpha = malloc(50 * 36);
    if (!panel || !alpha) {
        free(panel);
        free(alpha);
        return;
    }
    memset(alpha, 255, 50 * 36);
    Color *saved = canvas;
    float daylight = daylight_k;
    canvas = panel;
    cw = 50;
    ch = 36;
    daylight_k = 1;
    facade(0, 0, kind, bay, floor, bays);
    canvas = saved;
    cw = W;
    ch = H;
    daylight_k = daylight;
    kfx_sprite_own(30, 50, 36, panel, alpha);
}
void bfx_crane(float x, float y, int type, float w, float h, int side, int kind) {
    kfx_group();
    for (int s = -1; s <= 1; s += 2) {
        kfx_line(x + 3 * s, 115, x + 2 * s, y + 1, 1.4f, 0x252734);
        dot(x + 8 * s, 111, 4, 0x342d28);
        dot(x + 8 * s, 111, 2, 0x9e9185);
    }
    box(x - 12, 113, 24, 7, 0x47393a);
    box(x - 12, 113, 24, 4, 0xffad1b);
    box(x - 12, 113, 24, 1, 0xffeb99);
    box(x - 7, y, 14, 8, 0x342b25);
    box(x - 7, y, 14, 1.5, 0xffcd51);
    for (int i = -6; i <= 3; i += 5) kfx_line(x + i, y + 6, x + i + 2, y + 2, 2, 0xffae0e);
    kfx_line(x, y + 8, x, y + 11, 2.5, 0x4f3d30);
    kfx_line(x, y + 11, x + 2, y + 13, 2, 0x232332);
    kfx_line(x + 2, y + 13, x + 4, y + 11, 1.8, 0x232332);
    if (type < 0) return;
    float top = y + 25, l = x - w * .5f;
    for (int s = -1; s <= 1; s += 2) {
        float u = x + s * w * .34f;
        kfx_line(x + 1, y + 13, u, top + 1, 1.6, 0x34353b);
        kfx_line(u - 1, top - 1, u + 1, top + 3, 3, 0x786a52);
    }
    if (type == 2) {
        float p[] = {l, top + h, l + w, top + h, side ? l : l + w, top};
        kfx_poly(p, 3, 0xd6a471);
        kfx_line(l, top + (side ? 0 : h), l + w, top + (side ? h : 0), 5, 0x9c3825);
        kfx_line(l, top + (side ? 0 : h) - 2, l + w, top + (side ? h : 0) - 2, 1, 0xff9e69);
        return;
    }
    Color color = type == 1 ? masonry[kind] : type == 4 ? 0x17354d : h == 6 ? 0xad4420 : 0x928982;
    box(l + 2, top - 2, w + 2, h, 0x493733);
    box(l, top, w, h, color);
    box(l, top, w, 1.5, tint(color, 69));
    box(l, top + h - 2, w, 2, tint(color, -49));
    if (type == 1) {
        kfx_spr(30, l, top, 0);
    } else if (type == 3) {
        for (int i = 5; i < 26; i += 4) box(x - 13, top + i, 26, 2, 0x564744);
    } else if (type == 4) {
        box(l, top, w, h, 0xffdfa3);
        box(l + 1, top + 1, w - 2, h - 2, kind == 2 ? 0x8b1d17 : 0x163247);
        kfx_spr(31 + kind, l, top, 0);
    } else {
        for (int s = -1; s <= 1; s += 2) box(x + s * w * .34f - 2, top - 1, 4, h + 2, 0x393442);
    }
}
static void hubs(float x, float wheel, int mixer) {
    for (int i = 0; i < 3; i++) {
        float u = x + (i == 0 ? 20 : i == 2 ? 110 : mixer ? 84 : 46);
        for (int j = 0; j < 6; j++) {
            float a = wheel / 11 + j * 1.0472f;
            dot(u + 4.6f * cosf(a), 400 + 4.6f * sinf(a), .76f, 0xc8bb9d);
        }
    }
}
void bfx_trucks(float x, float load, float wheel, float mx, float angle, float pour, float mw) {
    if (x > -160) {
        kfx_group();
        shadow(x + 65, 410, 76, 6);
        if (load > 0) {
            float h = 19 * load;
            for (int i = 0; i <= 68; i += 2) {
                float m = h * (1 - fabsf(i - 34.f) / 39) + grain(i, 67, 2);
                box(x + 9 + i, 360 - m, 3, m + 6, tint(0x69432d, grain(i, 1, 5)));
                dot(x + 10 + i, 360 - m, 2.4f, tint(0x9a6842, grain(i, 11, 6)));
            }
        }
        kfx_spr(0, x - 7, 340, 0);
        hubs(x, wheel, 0);
        beacon(x + 107, 356);
    }
    if (mx > -220) {
        kfx_group();
        shadow(mx + 64, 410, 76, 6);
        kfx_spr(1, mx - 10, 336, 0);
        kfx_spr(20 + ((int)(angle * 3.183099f + .5f) % 10), mx + 40, 343, 0);
        hubs(mx, mw, 1);
        beacon(mx + 23, 356);
        if (pour > 0) {
            kfx_line(mx + 145, 386, 268, 415, 6, 0x645a52);
            kfx_line(mx + 145, 386, 267, 415, 3.7, 0xbfb6a6);
            for (int i = 0; i < 9; i++) {
                float t = fmodf(angle * 1.7f + i * .11f, 1);
                dot(mx + 145 + (268 - mx - 145) * t, 386 + t * 29, 1.5f, 0x948b80);
            }
            kfx_ell(268, 415, 9, 2, 0, 0xd3c8af);
        }
    }
}

/* The linkage is solved in its local vertical plane. Project the entire
   plane as the turntable slews, keeping the ram and pin diameters intact. */
typedef struct {
    float x, y;
} Joint;
static Joint along(Joint a, Joint b, float k, float lift) {
    return (Joint){a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k - lift};
}
static void rod(Joint a, Joint b, float w, Color c) { kfx_line(a.x, a.y, b.x, b.y, w, c); }
static void pin(Joint a, float r) {
    dot(a.x, a.y, r, 0x513420);
    dot(a.x, a.y, r * .74f, 0xaa8f65);
    dot(a.x, a.y, r * .48f, 0x362d28);
    dot(a.x - .6f, a.y - .6f, r * .26f, 0xfceac7);
}
static void boom(Joint a, Joint b, float w) {
    rod(a, b, w + 2, 0x562f18);
    rod(a, b, w, 0xd78011);
    a.y -= 1;
    b.y -= 1;
    rod(a, b, w * .72f, 0xf4a320);
    a.y -= w * .24f;
    b.y -= w * .24f;
    rod(a, b, 1.4f, 0xffdb69);
}
static void ram(Joint a, Joint b) {
    Joint q = along(a, b, .57f, 0);
    rod(a, b, 3.6f, 0x282227);
    rod(a, b, 2, 0xdce2de);
    rod(a, q, 5.5f, 0x513121);
    rod(a, q, 4, 0xe79114);
    a.y--;
    q.y--;
    rod(a, q, 1.2f, 0xffdc76);
    pin(q, 2.6f);
    pin(b, 2.1f);
}
/* Inverse kinematics at the demolition face. Extend only for floors that
   are beyond the folded arm's reach. The bucket curls into the masonry. */
void bfx_reach(float *pose, float dx, float dy, int curl) {
    dy += curl ? 7 : 24;
    float d = sqrtf(dx * dx + dy * dy), r = fminf(1.75f, fmaxf(1, d / 112));
    float a = atan2f(dy, dx) + acosf((d * d + 1875 * r * r) / (140 * r * d));
    float b = -acosf((d * d - 7925 * r * r) / (7700 * r * r));
    pose[0] = a;
    pose[1] = b;
    pose[2] = (curl ? -2.35f : -1.34f) - a - b;
    pose[3] = 0;
    pose[4] = r;
}
void bfx_digger(float x, const float *pose, float load, float wheel) {
    if (x <= -138) return;
    float a = pose[0], b = a + pose[1], c = b + pose[2], s = cosf(pose[3]), t = sinf(pose[3]), r = pose[4];
    kfx_group();
    shadow(x, 410, 60, 6);
    kfx_alpha(44);
    for (int i = 0; i < 3; i++) kfx_ell(x + s * 60 + 22, 409, 46 + i * 5, 2 + i, 0, 0x2b1913);
    kfx_alpha(256);
    kfx_spr(2, x - 54, 384, 0);
    for (int j = -36; j < 40; j += 4) box(x + j + fmodf(wheel, 4), 391, 2, 1, 0x9e9584);
    kfx_spr(3 + (int)(sat(pose[3] / 3.141593f) * 16 + .5f), x - 56, 330, 0);
    beacon(x + 4 * s - 10 * t, 337 + 1.1f * t);
    Joint root = {x + 21 * s, 372 + 2 * t};
#define OFFSET(P, A, L) (Joint){(P).x + s * (L) * cosf(A), (P).y + (L) * (.105f * t * cosf(A) - sinf(A))}
    Joint elbow = OFFSET(root, a, r * 70), wrist = OFFSET(elbow, b, r * 55);
    Joint bend = along(root, elbow, .42f, 10 * r);
    bend.x -= s * 9 * sinf(a);
    Joint piston = {root.x + 7 * s, root.y + 10};
    ram(piston, along(bend, elbow, .28f, -2));
    boom(root, bend, 11);
    boom(bend, elbow, 10);
    Joint head = OFFSET(elbow, b, -12);
    boom(head, wrist, 8);
    Joint pipe = along(bend, elbow, .2f, 8);
    rod(along(root, bend, .1f, 6), pipe, 1.9f, 0x352922);
    rod(pipe, along(head, elbow, .2f, 3), 1.6f, 0x302422);
    ram(along(bend, elbow, 0, 5), head);
    Joint back = OFFSET(wrist, c + 1.32f, 13), toe = OFFSET(wrist, c, 20);
    Joint heel = OFFSET(back, c, 10);
    ram((Joint){elbow.x + s * 6, elbow.y}, back);
    pin(root, 4);
    pin(elbow, 4);
    if (load > 0)
        for (int i = 0; i < 11; i++) {
            Joint p = along(wrist, toe, (i + 1) * .072f, grain(i, 4, 3));
            dot(p.x, p.y - 4, 5, tint(0x865637, grain(i, 2, 6)));
        }
    float spread = 2 + 9 * t;
    float p[] = {wrist.x - spread, wrist.y, back.x - spread,  back.y, heel.x - spread, heel.y,
                 toe.x - spread,   toe.y,   toe.x + spread,   toe.y,  heel.x + spread, heel.y,
                 back.x + spread,  back.y,  wrist.x + spread, wrist.y};
    for (int i = 0; i < 3; i++) {
        float q[] = {p[2 * i],      p[2 * i + 1],  p[2 * i + 2],  p[2 * i + 3],
                     p[12 - 2 * i], p[13 - 2 * i], p[14 - 2 * i], p[15 - 2 * i]};
        kfx_poly(q, 4, i == 2 ? 0x584738 : 0x362e2a);
    }
    float face[] = {wrist.x, wrist.y, back.x, back.y, heel.x, heel.y, toe.x, toe.y};
    kfx_poly(face, 4, 0x645548);
    rod(heel, toe, 2, 0xb3a693);
    rod(wrist, back, 3, 0x39302a);
    rod(back, heel, 2, 0x907259);
    for (int j = -1; j <= 1; j++) {
        Joint tooth = {toe.x + j * spread, toe.y};
        rod(tooth, OFFSET(tooth, c, 4), 2, 0x605953);
    }
    pin(wrist, 3);
    pin(back, 2);
#undef OFFSET
}

void bfx_worker(int i, float x, float target, float phase, float jump, float ground) {
    int walk = fabsf(x - target) >= 2 && jump <= 0, dir = target < x ? -1 : 1;
    float cycle = phase * 8, step = walk ? sinf(cycle) * 3.6f : 0;
    float base = ground + i * 3, y = base - (jump > 0 ? fabsf(sinf(phase * 9)) * 10 : walk ? fabsf(sinf(cycle)) : 0);
    Color hat = i == 0 ? 0xffc124 : i == 1 ? 0xfa6014 : 0xeae7da, skin = i == 1 ? 0xa75d35 : 0xe1a273;
    kfx_group();
    kfx_alpha(50);
    kfx_line(x, base, x + 14, base + 3, 4, 0x3d2526);
    kfx_alpha(256);
    shadow(x, base, 12, 3);
    for (int s = -1; s <= 1; s += 2) {
        float foot = x + s * (2 + step), v = y - 2 - (walk ? fmaxf(0, cosf(cycle) * s * 2.7f) : 0);
        kfx_line(x + s * 2, y - 14, foot, v, 4, s == 1 ? 0x182333 : 0x304055);
        kfx_line(foot, v, foot + dir * 2, v, 3.7f, 0x32251f);
        kfx_line(foot - 1, v - 1, foot + dir * 2, v - 1, 1.4f, 0xad6d38);
        float ax = x + s * (7 - step), ay = y - (jump > 0 ? 30 : 14);
        kfx_line(x + 4 * s, y - 23, ax, ay, 3.4f, 0x262f3f);
        dot(ax, ay, 1.9, skin);
    }
    box(x - 5, y - 25, 10, 13, 0x913310);
    box(x - 5, y - 25, 8, 12, i == 2 ? 0xe7b521 : 0xff7216);
    box(x - 3, y - 25, 1.4, 11, 0xfff4ac);
    box(x + 2, y - 25, 1.4, 11, 0xfbe497);
    box(x - 5, y - 18, 10, 1.8, 0xffecaa);
    box(x - 5, y - 14, 10, 2, 0x483023);
    dot(x, y - 28, 4.2, 0x47291c);
    dot(x + dir, y - 27, 3.6, skin);
    box(x + dir - 2, y - 30, 5, 1.6, 0x27242a);
    kfx_ell(x, y - 31, 4.8, 4, 0, tint(hat, -44));
    kfx_ell(x - 1, y - 32, 3.8, 3, 0, hat);
    kfx_line(x - 5, y - 30, x + 5, y - 30, 2, hat);
    dot(x - 2, y - 33, 1.2, 0xffefb2);
}
void bfx_dust(float x, float y, float t, float r) {
    kfx_group();
    r *= 1 + t * .62f;
    for (int j = 0; j < 13; j++) {
        kfx_alpha((int)((1 - t / 3) * 42));
        kfx_ell(x + grain(j, 23, 5) * r * .051f + t * 5, y + grain(j, 4, 5) * r * .034f, r * .64f, r * .53f, 0,
                tint(0xd9c4a9, grain(j, 4, 5)));
    }
    kfx_alpha(256);
}
