static void crab(float x, float y, float size, float phase, float claw) {
    const Material m = material(7);
    float w = size * 4.45f, h = .65f * w;
    ell(x + 2, y + h * .42f, w * .55f, h * .16f, 0x062235, 50);
    ell(x, y + h * .42f, w * .38f, h * .082f, 0x130e1a, 73);
    for (int side = -1; side <= 1; side += 2) {
        for (int i = 0; i < 4; i++) {
            float stride = phase + i * 2.38f + side * .8f;
            float u = x + side * w * (.49f - .048f * i) + cosf(stride) * w * .06f;
            float v = y + h * (.31f + i * .042f - .15f * fmaxf(0, sinf(stride)));
            float joint = x + side * w * (.42f - .046f * i), knee = y + h * (-.25f + .086f * i) + sinf(stride) * 1.15f;
            float root = x + side * w * .11f;
            line(root, y, joint, knee, 3.4f, 0x692518, 255);
            line(root, y - 1, joint, knee - .75f, 2.2f, 0xe66123, 250);
            float shin = joint + (u - joint) * .9f + side * 1.6f, bend = knee + (v - knee) * .61f;
            line(joint, knee, shin, bend, 2.6f, 0x90381a, 256);
            line(shin, bend, u, v, 1.65f, 0x5c2212, 255);
            line(joint - .6f, knee, shin - .6f, bend, 1.3f, 0xee8841, 218);
            line(shin - .4f, bend, u, v - 3, 1.0f, 0xe99441, 206);
            ell(joint, knee - 1, 1.7f, 1.5f, 0xffad5c, 234);
        }
    }
    /* Curved carapace over the leg roots. The claws rotate around
       separate shoulder joints and the eye stalks follow the shell. */
    float bob = .75f * cosf(phase * 2);
    Vertex last[9];
    for (int j = 0; j < 6; j++) {
        Vertex row[9];
        for (int i = 0; i <= 8; i++) {
            float u = (i - 4) * .058f, v = j * .087f;
            float radius = sqrtf(unit(1 - 17 * u * u));
            row[i] = (Vertex){x + w * u, y + h * (v - .33f + .055f * radius) + bob, (.50f + u) * (m.tex->w - 1),
                              v * (m.tex->h - 1), 235 + 32 * radius};
            if (i && j) patch(&m, last[i - 1], last[i], row[i], row[i - 1], 0);
        }
        memcpy(last, row, sizeof row);
    }
    for (int side = -1; side <= 1; side += 2) {
        float ex = x + side * w * .139f, ey = y - .227f * h + bob;
        ell(ex, ey, 2.25f, 2.5f, 0xdd5522, 235);
        ell(ex, ey - 1, 1.67f, 2.08f, 0x16141b, 255);
        ell(ex - .45f, ey - 1.92f, .7f, .62f, 0xe7fdff, 250);
        float lift = claw * (side > 0 ? .88f : .32f) + .055f * sinf(phase + side);
        float ox = x + side * w * .225f, oy = y - .025f * h + bob;
        float a = side * (lift - .15f), cs = cosf(a), sn = sinf(a);
        line(x + w * .111f * side, y - .04f * h, ox + w * .041f * side, oy - 3, 4, 0xdf622d, 255);
        static const float edges[][3] = {{.105f, .301f, .36f},
                                         {.119f, .30f, .50f},
                                         {.089f, .276f, .63f},
                                         {.033f, .22f, .755f},
                                         {.006f, .165f, .92f}};
        Vertex prev[2];
        for (int j = 0; j < 5; j++) {
            Vertex row[2];
            for (int i = 0; i < 2; i++) {
                float u = edges[j][i] * side, v = edges[j][2], dx = (u - side * .185f) * w, dy = (v - .4f) * h;
                row[i] = (Vertex){ox + dx * cs - dy * sn, oy + dy * cs + dx * sn, (.50f + u) * (m.tex->w - 1),
                                  v * (m.tex->h - 1), 264};
            }
            if (j) patch(&m, prev[0], prev[1], row[1], row[0], 0);
            memcpy(prev, row, sizeof row);
        }
    }
}

static void bubble(float x, float y, float r) {
    for (int j = (int)(y - r - 1); j <= y + r + 1; j++)
        for (int i = (int)(x - r - 1); i <= x + r + 1; i++) {
            if (i < CX0 || i >= CX1 || j < CY0 || j >= CY1) continue;
            float u = (i + .5f - x) / r, v = (j + .5f - y) / r, d = sqrtf(u * u + v * v);
            float edge = unit((1.1f - d) * r);
            if (!edge) continue;
            float reflection = unit((d - .54f) * 2.3f);
            float gloss = unit(1 - 7 * ((v + .54f) * (v + .54f) + (u + .31f) * (u + .31f)));
            uint32_t *o = out + j * W + i;
            *o = blend(*o, C(0x001831), edge * (34 + 103 * reflection));
            *o = blend(*o, C(0xbbf6ff), edge * reflection * (v > .4f ? 234 : 107));
            *o = blend(*o, C(0xffffff), gloss * 255);
        }
}

/* Each grass blade has a separate taper, twist, highlight and phase.
   Integrate the current along its length so the root remains fixed. */
static void plant(int kind, float x, float y, float height, float t, float ph, uint32_t color) {
    int count = kind ? 10 : 8;
    ell(x, y, height * .17f, 2.7f, 0x002d2a, 87);
    for (int i = 0; i < count; i++) {
        float a = ph + i * 2.39996f, spread = sinf(a), h = height * (.57f + .42f * fabsf(cosf(a * .76f)));
        float base = x + 8 * spread;
        float px = base, py = y;
        for (int j = 1; j <= 12; j++) {
            float v = j / 12.f;
            float twist = sinf(a + v * 7 + t * .61f);
            float swing = sinf(.98f * t + ph + v * 3 + a * .12f);
            float qx = base + h * v * (spread * (kind ? .59f : .215f) + .115f * v * swing + .044f * twist);
            float qy = y - h * v * (1 - .08f * spread * spread * v);
            float width = (kind ? 2.9f : 4.4f) * (1 - .89f * v) * (.78f + .29f * twist);
            uint32_t basecol = blend(0x052a2c, color, 60 + v * 130 + i * 4);
            line(px, py, qx, qy, width + 1, basecol, 224);
            line(px - .55f, py, qx - .55f, qy, .75f, blend(0x377320, 0xb3cd52, 130 + 110 * twist), 98 + v * 97);
            px = qx;
            py = qy;
        }
    }
}
