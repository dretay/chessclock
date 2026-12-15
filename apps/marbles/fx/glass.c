/* Moving optics and mechanical assemblies. All custom primitives are clipped
   to kidfx's current output band. Pinball uses its own drawing primitives. */
enum { SHADOW = 1, SPHERE, AUGER, SLEEVE, MOTOR, CHIME, TRACK_SLIDE };

static void ball_shadow(const Marble *m, const int *box) {
    float r = m->r;
    /* Only focus the transmitted light on a nearby running surface. */
    float reach = 0, slope = 0;
    for (int i = 0; i < nseg; i++) {
        const Seg *a = &seg[i];
        float dx = a->x1 - a->x0;
        if (dx == 0) continue;
        float k = (m->x - a->x0) / dx;
        if (k < 0 || k > 1) continue;
        float dist = a->y0 + k * (a->y1 - a->y0) - a->th - m->y - r;
        float w = sat(1 - fabsf(dist) * .17f);
        if (w > reach) {
            reach = w;
            slope = (a->y1 - a->y0) / dx;
        }
    }
    for (int y = box[1]; y < box[3]; y++)
        for (int x = box[0]; x < box[2]; x++) {
            float dx = x + .5f - m->x, dy = y + .5f - m->y;
            float distance = sqr(dx - 4) + sqr(dy - 6);
            float cast = sat(1.15f - distance / (2.3f * r * r));
            float contact = sat(1 - sqr((dy - r) / 2.7f) - sqr((dx - 1) / 9.f));
            float caustic = reach * sat(1 - sqr((dy - r - dx * slope - 1) / 1.9f) - sqr((dx - 6) / 5.6f));
            uint32_t *dst = OUT(x, y);
            *dst = tint(*dst, 0x080611, .57f * cast + .62f * contact * reach);
            if (caustic > 0) *dst = tint(*dst, grade(m->rgb, 76), .83f * caustic);
        }
}

/* Normals and reflections stay in the room's frame. A folded ribbon
   inside the sphere rotates in the marble's frame, magnified at the
   centre and compressed near the edge. */
static void glass_ball(const Marble *m, int index, const int *box) {
    float r = m->r, inv = 1 / r, ca = cosf(m->ang), sa = sinf(m->ang);
    uint32_t dye = m->rgb;
    uint32_t thread = tint(dye, 0xfff5da, .82f);
    if (index == 8) thread = 0x3399b8;
    if (index == 9) thread = 0xc5af83;
    float key = .36f + (m->x - 380) * .00038f;
    for (int y = box[1]; y < box[3]; y++)
        for (int x = box[0]; x < box[2]; x++) {
            float nx = (x + .5f - m->x) * inv, ny = (y + .5f - m->y) * inv;
            float d2 = nx * nx + ny * ny;
            if (d2 > 1.12f) continue;
            float d = sqrtf(d2), z = sqrtf(sat(1 - d2)), cov = sat(.5f + r * (1 - d));
            if (!cov) continue;
            float bend = .8f + .5f * d2;
            float u = (ca * nx + sa * ny) * bend, v = (ca * ny - sa * nx) * bend;
            float twist = (.74f + .21f * (index % 3)) * u * (1 - 1.1f * u * u);
            float a = v - twist, b = v + .27f * u + .12f;
            float body = sat(2.5f - 2.3f * d2);
            float stripe = sat(1.4f - fabsf(a) * 5.8f) * body;
            float filament = ridge(b - .18f * twist, .10f) * body;
            float keylight = sat(-key * nx - .65f * ny + .68f * z);
            /* The glass transmits a small inverted image of the rail and
               backing behind the bands of coloured glass. */
            int sx = (int)(m->x - nx * r * (1.08f + z * .57f));
            int sy = (int)(m->y - ny * r * (1.08f + z * .57f));
            uint32_t behind = (unsigned)sx < W && (unsigned)sy < H ? bg[sy * W + sx] : 0x1c3a41;
            uint32_t c = tint(0x09081a, dye, .45f + .68f * keylight + .31f * z);
            c = tint(c, behind, .06f + .3f * sat(1 - body));
            c = tint(c, thread, .52f * stripe * (.36f + .64f * z));
            c = tint(c, thread, .48f * filament);
            c = tint(c, 0x090717, .5f * ridge(d - .80f, .22f));
            /* Warm internal reflection under the core, dark silhouette and
               cool grazing reflection of the glass case. */
            float pool = 1 - sqr((nx - .26f) * 1.29f) - sqr((ny - .52f) * 3.35f);
            c = tint(c, grade(dye, 105), .86f * sat(pool) * sat(z * 2));
            float edge = ridge(d - .938f, .095f);
            c = tint(c, 0xbbe8fa, edge * (.21f + .35f * sat(ny - .18f * nx)));
            c = tint(c, 0xffdb90, .75f * ridge(d - .83f, .09f) * sat(2 * nx - ny * .1f));
            float panel = sat(2.25f - fabsf(nx + key) * 7.7f) * sat(2.18f - fabsf(ny + .51f - .24f * (nx + key)) * 12);
            float spot = sat(1 - sqr((nx - .37f) * 8) - sqr((ny + .65f) * 9));
            float sky = sat(1 - sqr((nx + key) * 1.7f) - sqr((ny + .44f) * 2.2f));
            c = tint(c, 0xb8dbff, .44f * sky);
            c = tint(c, 0xfffff6, .93f * panel + .84f * spot);
            uint32_t *dst = OUT(x, y);
            *dst = tint(*dst, c, cov);
        }
}

/* A horizontal slice of the screw has a front and back intersection.
   Their phase separation shrinks toward the silhouette of the cylinder. */
static void helix(const int *box) {
    for (int x = box[0]; x < box[2]; x++) {
        float u = (x + .5f - LIFT_X) / 13.5f;
        if (fabsf(u) >= 1) continue;
        float delta = asinf(u) * (PITCH / 6.2831853f);
        float phase = LIFT_BOT + 12 - drive + delta;
        float rear = LIFT_BOT + 12 - drive + PITCH * .5f - delta;
        uint32_t shaft_col = gold(u * 3.3f, -58);
        uint32_t bright = gold(-u, 12);
        for (int y = box[1]; y < box[3]; y++) {
            if (y < 66 || y >= 456) continue;
            float vf = y + .5f - phase, vr = y + .5f - rear;
            vf -= PITCH * floorf(vf / PITCH + .5f);
            vr -= PITCH * floorf(vr / PITCH + .5f);
            uint32_t c = tint(0x07101a, 0x698290, .43f * sqr(u));
            c = tint(c, gold(u, -47), sat(4 - fabsf(vr)) * .7f);
            c = tint(c, shaft_col, sat(4.5f - fabsf(u * 13.5f)));
            c = tint(c, 0x050714, sat(1 - fabsf(vf - 4) * .18f) * .68f);
            c = tint(c, grade(bright, (int)(13 - 22 * vf)), sat(3.4f - fabsf(vf)));
            c = tint(c, 0xffefb5, .9f * ridge(vf + 2, .95f));
            *OUT(x, y) = c;
        }
    }
}

/* The two long highlights on the glass pass over the moving marbles. */
static void cylinder(const int *box) {
    for (int x = box[0]; x < box[2]; x++) {
        float u = x + .5f - LIFT_X;
        if (fabsf(u) > 14) continue;
        float glint = .62f * ridge(u + 10.5f, 1.6f) + .31f * ridge(u + 8.4f, .9f) + .39f * ridge(u - 12, 1.6f);
        for (int y = box[1]; y < box[3]; y++) {
            if (y < 66 || y >= 456) continue;
            uint32_t *p = OUT(x, y);
            float band = sat((u + 14) * .035f);
            *p = tint(*p, 0xb3f5ff, .04f + .18f * sqr(u / 14));
            *p = tint(*p, 0xf5ffff, glint * (.78f + .22f * ridge(y - 105, 165)));
            if (y % 8 == 0 && u > (y % 40 ? 10 : 7)) *p = tint(*p, 0xffebc1, .8f * band);
            int ring = (y - 62) % 126;
            if (ring < 4 && y > 85 && y < 410) *p = tint(*p, gold(u / 14, ring == 0 ? 48 : ring == 3 ? -57 : 0), .87f);
        }
    }
}

/* The six-spoke wheel in the end bearing is geared down from the auger. */
static void drive_wheel(float theta, const int *box) {
    float sn = sinf(theta), cs = cosf(theta);
    for (int y = box[1]; y < box[3]; y++)
        for (int x = box[0]; x < box[2]; x++) {
            float dx = x - 765, dy = y - 31, r = sqrtf(dx * dx + dy * dy);
            if (r > 21.5f) continue;
            float u = dx * cs + dy * sn, v = dy * cs - dx * sn;
            float spoke = fminf(fabsf(v), fabsf(.8660254f * fabsf(u) - .5f * fabsf(v)));
            float edge = 18 - r;
            if (r > 17) edge += 3 * sat(.6f + cosf(14 * atan2f(v, u)));
            float depth = fminf(edge, fmaxf(r - 13, fmaxf(2 - spoke, 6 - r)));
            if (depth < -.5f) continue;
            float h = (dx * .55f + dy * .84f) / (r + .001f);
            uint32_t c = gold(h, depth < 1 ? (int)(-52 * h) : 0);
            if (fabsf(r - 15) < .6f) c = grade(c, -44);
            if (r < 4) c = gold(-h, 20);
            if (r < 2) c = 0x302619;
            uint32_t *p = OUT(x, y);
            *p = tint(*p, c, .5f + depth);
        }
}

static void chime(const float *p, const int *box) {
    float age = p[2], decay = sqr(sat(1 - age / .64f));
    float shift = 4.5f * decay * sinf(38 * age);
    for (int y = box[1]; y < box[3]; y++)
        for (int x = box[0]; x < box[2]; x++) {
            float dx = x + .5f - p[0], dy = y + .5f - p[1];
            uint32_t *dst = OUT(x, y);
            float d = sqrtf(sqr(dx - shift) + sqr(dy - 6 + shift * shift * .09f));
            *dst = tint(*dst, gold((dx - shift) * .39f, -17), sat(3.1f - d));
            if (decay > 0) {
                float r = sqrtf(dx * dx + dy * dy);
                float glow = sqr(sat(1 - r / 26));
                float wave = ridge(r - 8 - 31 * age, 1.5f);
                *dst = tint(*dst, 0xffda74, decay * (.8f * glow + .54f * wave));
            }
        }
}

void mfx_chime(int pid) {
    if (pid < 0 || pid >= npin) return;
    Pin *b = &pin[pid];
    float age = now_t - b->hit;
    kfx_group();
    float r = age < .64f ? 30 : 9;
    kfx_custom(CHIME, b->x - r, b->y - r, b->x + r, b->y + r, b->x, b->y, fminf(age, 1), 0);
}

static void kfx_custom_draw(int kind, const float *p, const int *box) {
    switch (kind) {
    case TRACK_SLIDE: {
        int clip[4] = {box[0] < 12 ? 12 : box[0], box[1], box[2] > 752 ? 752 : box[2], box[3]};
        sprite(0, (int)p[0], (int)p[1], 0, 256, 256, clip);
        break;
    }
    case SHADOW:
        ball_shadow(&mb[(int)p[0]], box);
        break;
    case SPHERE:
        glass_ball(&mb[(int)p[0]], (int)p[0], box);
        break;
    case AUGER:
        helix(box);
        break;
    case SLEEVE:
        cylinder(box);
        break;
    case CHIME:
        chime(p, box);
        break;
    case MOTOR:
        drive_wheel(p[0], box);
        break;
    }
}

/* The track slides behind the case mouldings and lift casing. */
void mfx_slide(float dx, int top) {
    float x = roundf(dx);
    kfx_group();
    kfx_custom(TRACK_SLIDE, x, top, x + spr[0].w, top + spr[0].h, x, top, 0, 0);
}

void mfx_draw(double wall) {
    float phase = (float)fmod(wall, 60) * .104719755f;
    float u = sinf(phase), v = -cosf(phase);
    kfx_group();
    kfx_line(345 - u * 6, 42 - v * 6, 345 + u * 22, 42 + v * 22, 1.65f, 0xf68442);
    kfx_ell(345, 42, 3.2f, 3.2f, 0, 0xecbd67);
    kfx_ell(345, 42, 1.5f, 1.5f, 0, 0x422317);
    kfx_group();
    kfx_custom(MOTOR, 743, 9, 787, 53, motor, 0, 0, 0);
    kfx_group();
    kfx_custom(AUGER, LIFT_X - 14, 66, LIFT_X + 14, 456, 0, 0, 0, 0);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < nm; i++) {
            Marble *m = &mb[i];
            if (m->state == 2) continue;
            float r = m->r + (pass ? 1 : 8);
            kfx_group();
            kfx_custom(pass ? SPHERE : SHADOW, m->x - r, m->y - r, m->x + r + 3, m->y + r + 5, (float)i, 0, 0, 0);
        }
    kfx_group();
    kfx_custom(SLEEVE, LIFT_X - 14, 66, LIFT_X + 14, 456, 0, 0, 0, 0);
}
