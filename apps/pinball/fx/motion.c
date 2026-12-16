/* Small layers for the moving hardware. Keep them independent of the frame
   buffer so the banded display port and the desktop see the same lighting. */
enum { BAT_ID = 1, BALL_ID = 3, FLASH_ID = 6, CAP_ID = 7, SPINNER_ID = 24, DROP_ID = 36 };
static int ball_slot;

static Surface layer(int id, int w, int h) {
    Sprite *img = &spr[id];
    if (!img->px || !img->a || img->w != w || img->h != h) {
        uint32_t *px = calloc(w * h, sizeof *px);
        uint8_t *alpha = calloc(w * h, 1);
        if (!px || !alpha) {
            free(px);
            free(alpha);
            return (Surface){0};
        }
        kfx_sprite_own(id, w, h, px, alpha);
    }
    /* Clear colour too. A prior frame's RGB can otherwise affect rounding
       when the first antialiased edge is blended over transparent pixels. */
    memset(img->px, 0, sizeof *img->px * w * h);
    memset(img->a, 0, w * h);
    return (Surface){img->px, img->a, w, h, 0};
}

static void bat(int side, float tx, float ty) {
    float x = flippers[side].x, y = flippers[side].y;
    int ox = (int)fminf(tx, x) - 13, oy = (int)fminf(ty, y) - 14;
    float dx = tx - x, dy = ty - y;
    int id = BAT_ID + side;
    /* At either stop the bat can sit still for hundreds of frames. */
    static struct {
        float dx, dy;
        uint32_t rubber;
    } previous[2];
    if (spr[id].px && previous[side].dx == dx && previous[side].dy == dy &&
        previous[side].rubber == color[FLIP_BODY]) {
        kfx_group();
        kfx_spr(id, ox, oy, 0);
        return;
    }
    Surface s = layer(id, 85, 66);
    if (!s.px) return;
    previous[side].dx = dx;
    previous[side].dy = dy;
    previous[side].rubber = color[FLIP_BODY];
    x -= ox;
    y -= oy;
    tx -= ox;
    ty -= oy;
    rod(s, x + 4, y + 5, tx + 4, ty + 5, 11, SHADOW_LINE, 0x01020d, .87f);
    /* A tapered ivory bat with a moulded rubber band. The tilted top
       surface is a few pixels above its actual contact line. */
    for (int j = 0; j < s.h; j++)
        for (int i = 0; i < s.w; i++) {
            float u = i + .5f - x, v = j + .5f - y;
            float t = sat((u * dx + v * dy) / (FLIPPER_LENGTH * FLIPPER_LENGTH));
            float a = u - dx * t, b = v - dy * t, r = 9.2f - 3.39f * t;
            float edge = r - sqrtf(a * a + b * b);
            float top = r - 1.4f - sqrtf(a * a + sqr(b + 3.15f));
            if (edge < -.5f && top < -.5f) continue;
            float normal = (a * .35f + b) / r;
            uint32_t c = tint(color[FLIP_BODY], 0x280717, .64f * sat(normal));
            c = add_light(c, color[FLIP_BODY], .83f * ridge(normal - .25f, .37f));
            c = tint(c, 0x160818, .61f * ridge(edge, 1.14f));
            uint32_t cap = tint(0xfdf3db, 0x947966, .8f * sat(normal));
            cap = tint(cap, 0xffffff, ridge(top - 1, 1.6f));
            cap = tint(cap, 0x77665e, .73f * ridge(top, .79f));
            dab(s, i, j, tint(c, cap, top + .5f), fmaxf(top, edge) + .5f);
        }
    rod(s, x + dx * .22f, y - 3 + dy * .22f, x + dx * .81f, y - 3 + dy * .81f, .98f, INK_LINE, color[FLIP_BODY], .88f);
    screw_head(s, x, y - 3, 3.85f);
    kfx_group();
    kfx_spr(id, ox, oy, 0);
}

/* Locate the elevated stretch directly over a floor ball. Its transverse
   coordinate lets the four rails occlude the ball through the clear deck. */
typedef struct {
    float nx, ny, offset;
} Overpass;
static Overpass overhead(float x, float y) {
    Overpass result = {0, 0, 100};
    if (y > 291 || (x > 205 && x < 302)) return result;
    float nearest = 21 * 21;
    for (int i = 0; i < nramps; i++) {
        const Ramp *r = &ramps[i];
        for (int j = 7; j <= 39; j++) {
            float t = j / 46.f, u = 1 - t;
            float px = u * u * r->x0 + 2 * t * u * r->cx + t * t * r->x1;
            float py = u * u * r->y0 + 2 * t * u * r->cy + t * t * r->y1 - 4 * r->height * t * u;
            float d = sqr(px - x) + sqr(py - y);
            if (d >= nearest) continue;
            float dx = u * (r->cx - r->x0) + t * (r->x1 - r->cx);
            float dy = u * (r->cy - r->y0) + t * (r->y1 - r->cy) - 2 * r->height * (u - t);
            float inv = 1 / sqrtf(dx * dx + dy * dy);
            result = (Overpass){-dy * inv, dx * inv, ((y - py) * dx - (x - px) * dy) * inv};
            nearest = d;
        }
    }
    return result;
}

static void chrome_ball(float x, float y, float lift) {
    int id = BALL_ID + ball_slot++;
    Surface s = layer(id, 24, 24);
    if (!s.px) return;
    int ox = (int)x - 12, oy = (int)y - 12;
    float r = BALL_RADIUS;
    Overpass deck = lift > 0 ? (Overpass){0, 0, 100} : overhead(x, y);
    kfx_group();
    for (int j = 5; j >= 0; j--) {
        kfx_alpha((int)((9 + 6 * (5 - j)) * (1 - lift * .016f)));
        kfx_ell(x + 3 + lift * .14f, y + 4 + lift, 6 + j * 1.1f, 4 + j, 0, 0x030311);
    }
    kfx_alpha(256);
    for (int j = 0; j < 24; j++)
        for (int i = 0; i < 24; i++) {
            float u = (i + ox + .5f - x) / r, v = (j + oy + .5f - y) / r;
            float d = sqrtf(u * u + v * v);
            if (d > 1.1f) continue;
            float z = sqrtf(sat(1 - d * d));
            /* Reflected direction on a mirror sphere: sample the coloured
               playfield below the horizon, light boxes and sky above it. */
            float rx = 2 * u * z, ry = 2 * v * z;
            int sx = (int)fminf(W - 1, fmaxf(0, x + 113 * rx));
            int sy = (int)fminf(H - 1, fmaxf(0, y + 112 * ry));
            float h = ry + .13f * rx + .21f * (1 - 2 * d * d);
            uint32_t c = tint(0x253557, 0xb1d4ed, sat(1.16f + h));
            if (h > -.04f) c = tint(0x091324, bg[sy * W + sx], .68f);
            if (h > .33f) c = tint(c, 0xeffaff, .81f * ridge(h - .88f, .57f));
            c = tint(c, 0x0a1324, .94f * ridge(h, .22f));
            c = tint(c, 0xffd583, .96f * ridge(rx - .84f, .15f));
            c = tint(c, 0xeffbff, .95f * ridge(d - .86f, .17f));
            c = tint(c, 0x101422, sat((d - .91f) * 11));
            c = tint(c, 0xffffff, 1.65f * sat(1 - 4 * sqr(u + .28f) - 20 * sqr(v + .45f + u * .27f)));
            c = tint(c, 0xffffff, sat(1.7f - 50 * (sqr(u - .4f) + sqr(v + .19f))));
            float opacity = sat(r * (1 - d) + .5f);
            if (deck.offset < 99) {
                float across = fabsf(deck.offset + r * u * deck.nx + (r * v + 1) * deck.ny);
                float mask = sat(2.55f - fabsf(across - 10)) + .74f * sat(1.47f - fabsf(across - 5.7f));
                opacity *= 1 - .93f * mask;
            }
            dab(s, i, j, c, opacity);
        }
    kfx_spr(id, ox, oy, 0);
}

static void flare(float x, float y, float a) {
    if (a <= 0) return;
    if (!spr[FLASH_ID].px) {
        Surface s = layer(FLASH_ID, 40, 40);
        if (!s.px) return;
        for (int j = 0; j < 40; j++)
            for (int i = 0; i < 40; i++) {
                float d = sqr(i - 19.5f) + sqr(j - 19.5f);
                dab(s, i, j, 0xffcc65, .76f * sqr(sat(1 - d / 400)) + .24f * sat(1 - d / 24));
            }
    }
    kfx_group();
    kfx_alpha((int)(a * 256));
    kfx_spr(FLASH_ID, x - 20, y - 20, 0);
    kfx_alpha(256);
}

static void chase(float t) {
    float lamp = fmodf(t * 3.5f, 13);
    for (int i = 0; i < 13; i++) {
        float a = ridge(lamp - i, 1.65f);
        if (a > 0) flare(91 + 28 * i, 34, .46f * a);
    }
}

static void struck(int i, float age) {
    float x = pin[i].x, y = pin[i].y, k = sat(1 - age / .25f);
    if (pin_points[i] == 100) {
        Surface s = layer(CAP_ID + i, 40, 40);
        if (s.px) {
            pop_cap(s, 20, 20, color[BUMP_FLASH], 1 + k);
            kfx_group();
            kfx_spr(CAP_ID + i, x - 20, y - 24 + 3 * k, 0);
        }
    }
    flare(x, y - 3, .78f * k);
    kfx_group();
    kfx_alpha((int)(164 * k * k));
    kfx_ring(x, y, pin[i].r + 3 + age * 24, 1.7f, color[HIT_RING]);
    kfx_alpha(256);
}

static void drop_slot(int j, float x, float y) {
    Surface s = layer(DROP_ID + j, 18, 26);
    if (!s.px) return;
    for (int v = 0; v < 26; v++)
        for (int u = 0; u < 18; u++) {
            float d = inset(u - 8.5f, v - 12.5f, 8.5f, 12, 3);
            dab(s, u, v, d < 1.8f ? steel((v - 12) / 13.f, -32) : 0x080511, d + .5f);
        }
    rod(s, 4, 18, 14, 18, 2, RUBBER, color[BANK_DOWN], 1);
    kfx_group();
    kfx_spr(DROP_ID + j, x - 9, y - 14, 0);
}
