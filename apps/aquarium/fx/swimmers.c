/* Cross-sections from tail to nose. Top and bottom locate the seams
   between the body and the thin dorsal/ventral membranes in UV space.
   Half widths are in thousandths of the animal's length. */
typedef struct {
    int top, bottom, half;
} Section;
typedef struct {
    float length, pivot, axis, eyeX, eyeY;
    Section rings[11];
} Anatomy;
static const Anatomy species[] = {{2.45,
                                   .59,
                                   .50,
                                   .89,
                                   .42,
                                   {{50, 52, 0},
                                    {50, 52, 0},
                                    {43, 62, 9},
                                    {39, 67, 43},
                                    {32, 72, 85},
                                    {26, 75, 119},
                                    {20, 76, 140},
                                    {20, 74, 142},
                                    {26, 71, 121},
                                    {34, 65, 90},
                                    {48, 54, 0}}},
                                  {2.21,
                                   .57,
                                   .54,
                                   .905,
                                   .56,
                                   {{52, 54, 0},
                                    {52, 54, 0},
                                    {45, 64, 17},
                                    {42, 65, 31},
                                    {39, 71, 55},
                                    {34, 77, 78},
                                    {30, 80, 94},
                                    {32, 80, 94},
                                    {36, 78, 82},
                                    {43, 74, 62},
                                    {54, 60, 0}}},
                                  {2.37,
                                   .65,
                                   .42,
                                   .88,
                                   .375,
                                   {{40, 42, 0},
                                    {40, 42, 0},
                                    {40, 42, 0},
                                    {36, 46, 9},
                                    {36, 48, 24},
                                    {25, 59, 48},
                                    {19, 61, 65},
                                    {22, 59, 80},
                                    {27, 55, 73},
                                    {33, 47, 50},
                                    {37, 39, 0}}},
                                  {2.57,
                                   .64,
                                   .46,
                                   .89,
                                   .445,
                                   {{43, 45, 0},
                                    {43, 45, 0},
                                    {43, 45, 0},
                                    {42, 48, 1},
                                    {39, 49, 22},
                                    {32, 54, 72},
                                    {25, 63, 130},
                                    {23, 67, 163},
                                    {28, 65, 148},
                                    {35, 59, 96},
                                    {46, 48, 0}}},
                                  {2.99,
                                   .68,
                                   .46,
                                   .93,
                                   .46,
                                   {{43, 45, 0},
                                    {43, 45, 0},
                                    {43, 45, 0},
                                    {43, 45, 0},
                                    {40, 49, 9},
                                    {38, 50, 39},
                                    {36, 52, 67},
                                    {35, 53, 87},
                                    {37, 54, 85},
                                    {40, 52, 65},
                                    {45, 47, 0}}},
                                  {2.53,
                                   .61,
                                   .50,
                                   .842,
                                   .40,
                                   {{50, 52, 0},
                                    {50, 52, 0},
                                    {44, 62, 18},
                                    {42, 64, 44},
                                    {33, 72, 89},
                                    {24, 80, 136},
                                    {19, 84, 171},
                                    {19, 83, 174},
                                    {23, 78, 155},
                                    {31, 70, 104},
                                    {49, 54, 0}}},
                                  {2.56,
                                   .58,
                                   .51,
                                   .845,
                                   .38,
                                   {{51, 53, 0},
                                    {50, 54, 0},
                                    {43, 60, 17},
                                    {33, 70, 47},
                                    {24, 79, 79},
                                    {18, 87, 101},
                                    {14, 92, 117},
                                    {14, 91, 121},
                                    {18, 84, 106},
                                    {28, 77, 82},
                                    {58, 60, 0}}}};
typedef struct {
    float x, y, z;
} Point;
typedef struct {
    float x, y, base, dir, cs, sn, tilt, glint;
} Swim;
static Point project(const Swim *s, float x, float y, float z) {
    float u = x * s->cs - z * s->sn, depth = x * s->sn + z * s->cs;
    return (Point){s->x + s->dir * (u - y * s->tilt), s->y + y + u * s->tilt + .055f * depth, depth};
}
static void fish(int kind, float x, float y, float size, float dir, float phase, float puff, float tilt, float time) {
    const Anatomy *a = species + kind;
    Material m = material(kind);
    float down = unit((y - 70.f) / 330);
    float shaft = unit(1 - fabsf(x - 489 + .2f * y) / 315);
    float sun = unit(shaft * (1 - down * .66f)) * (.53f + .47f * sinf(x * .054f + y * .021f + time * .78f));
    m.r = (int)(m.r * (.95f + .14f * sun));
    m.g = (int)(m.g * (.98f + .13f * sun));
    m.b = (int)(m.b * (1 + .08f * sun));
    float cs = fabsf(sinf(1.5707963f * dir)), sn = sqrtf(fmaxf(0, 1 - cs * cs));
    float swell = kind == 5 ? unit((1 - puff) * 11) * unit(puff * 2.4f) : 0;
    float length = a->length * size * (1 + .16f * swell);
    Swim s = {x,  y + size * .026f * sinf(.54f * phase),  length * m.tex->h / m.tex->w,        dir < 0 ? -1 : 1, cs,
              sn, tilt * cs + .025f * sinf(.59f * phase), time * 1.12f + .086f * x + .027f * y};
    /* As the spine yaws away from broadside, expose the far cheek
       around the snout. Membranes have just one double-sided surface. */
    Vertex prev[2][11], cur[11];
    /* Broadside, the texture is nearly linear across each section.
       Subdivide further around a turn, where the cheeks foreshorten. */
    int stride = sn > .09f || swell > .01f ? 1 : 2;
    for (int i = 0; i <= 20; i++) {
        for (int back = sn > .09f ? 1 : 0; back >= 0; back--) {
            int side = back ? -1 : 1;
            int b = i / 2, c = b + (i % 2);
            float u = i * .05f;
            float top = .005f * (a->rings[b].top + a->rings[c].top);
            float bottom = .005f * (a->rings[b].bottom + a->rings[c].bottom);
            float radius = .0005f * (a->rings[b].half + a->rings[c].half);
            if (back && i < 4) continue;
            float tail = unit((a->pivot - u) / a->pivot), wave = sinf(phase - 5.3f * tail);
            float z = tail * tail * wave * length * .215f * s.dir;
            float contraction = tail * tail * tail * (.02f + .071f * wave * wave);
            float along = (u - a->pivot + contraction) * length;
            float heave = length * .021f * tail * wave;
            float swellBody = swell * unit(radius * 12);
            float gleam = sinf(s.glint + u * 6 + z * .09f);
            float glimmer = cosf(phase + u * 4);
            for (int j = 0; j <= 10; j++) {
                if (stride == 2 && j > 0 && j < 10 && j % 2 == 0) continue;
                float v, depth;
                if (j == 0 || j == 10) {
                    v = j ? .999f : .001f;
                    depth = 0;
                } else {
                    static const float heights[] = {0, .067f, .2f, .343f, .5f, .657f, .80f, .933f, 1};
                    static const float widths[] = {0, .5f, .8f, .95f, 1, .95f, .8f, .5f, 0};
                    v = top + (bottom - top) * heights[j - 1];
                    depth = widths[j - 1] * radius * length * side * (1 + .84f * swellBody);
                }
                float fin = j == 0 || j == 10 ? 1 : 0;
                float fy = (v - a->axis) * s.base;
                float flex = fin ? sinf(phase * 1.15f + u * 11 + v * 3) : 0;
                float vertical = fy * (1 + swellBody * .80f + .04f * flex + .043f * tail * wave);
                float offset = fin * fabsf(fy) * (.056f * wave - .056f + .069f * flex);
                Point q = project(&s, along + offset, vertical + heave, z + depth + flex * length * .044f * s.dir);
                float shade = 252 + gleam * 16 + 7 * glimmer - 30 * v + 44 * depth / length;
                if (side < 0) shade -= 14;
                if (j <= 3) shade += 11 + 16 * gleam * gleam;
                cur[j] = (Vertex){q.x, q.y, u * (m.tex->w - 1), v * (m.tex->h - 1), shade};
            }
            if (i > 0 && (!back || i > 4)) {
                for (int j = 0; j < 10;) {
                    int fin = j == 0 || j == 9;
                    int next = fin ? j + 1 : j + stride;
                    if (side < 0 && fin) {
                        j = next;
                        continue;
                    }
                    int facing = fin ? 0 : (side > 0 ? s.dir : -s.dir);
                    patch(&m, prev[back][j], cur[j], cur[next], prev[back][next], facing);
                    j = next;
                }
            }
            memcpy(prev[back], cur, sizeof cur);
        }
    }

    /* Reflective corneas become visible on both sides during a turn. */
    {
        int idx = (int)(a->eyeX * 10);
        float q = 10 * a->eyeX - idx;
        float radius =
            length * .001f * ((1 - q) * a->rings[idx].half + q * a->rings[idx + 1].half) * (1 + .75f * swell);
        float ey = (a->eyeY - a->axis) * s.base * (1 + .78f * swell);
        static const float eyeSize[] = {.033f, .04f, .038f, .032f, .025f, .05f, .035f};
        static const uint32_t iris[] = {0xefa238, 0x95d6ed, 0xee6022, 0xffbe23, 0x4795a4, 0x5aaf92, 0x335688};
        float r = length * eyeSize[kind];
        for (int side = -1; side <= 1; side += 2) {
            float alpha = side == 1 ? 1 : unit((sn - .855f) * 10);
            if (!alpha) continue;
            Point eye = project(&s, length * (a->eyeX - a->pivot), ey, side * radius * .89f);
            ell(eye.x, eye.y, r * 1.08f, r * 1.08f, 0x081623, alpha * 142);
            ell(eye.x, eye.y, r, r, iris[kind], alpha * 218);
            ell(eye.x, eye.y, r * .71f, r * .75f, 0x041022, alpha * 255);
            ell(eye.x - .25f * r, eye.y - .39f * r, r * .25f + .16f, r * .19f + .16f, 0xf1ffff, alpha * 255);
        }
    }
    if (kind == 1 && cs > .47f) {
        /* The stripe is iridescent, brightest at a grazing angle. */
        Point from = {0};
        for (int i = 0; i < 7; i++) {
            float u = .28f + i * .094f;
            Point p = project(&s, (u - a->pivot) * length, -(.011f + .021f * sinf(i * .54f)) * length, length * .083f);
            if (i) line(from.x, from.y, p.x, p.y, 1.05f, 0x26f7ff, (110 + 92 * sinf(phase * .56f + x * .013f)) * cs);
            from = p;
        }
    }
    /* Paired pectoral fins scull in depth. Each ray pivots around the
       same joint by the gill cover, with a phase lag along the fan. */
    static const uint32_t finTint[] = {0xff993a, 0x8bdeee, 0xe1c590, 0xffad2c, 0x3588bd, 0xf6df9c, 0xe9d440};
    float attach = kind == 4 ? .817f : kind == 5 ? .64f : .708f;
    float reach = length * (kind == 1 ? .104f : .149f);
    for (int side = 1; side >= -1; side -= 2) {
        float visible = side == 1 ? 1 : unit((sn - .77f) * 5);
        if (visible == 0) continue;
        float root = (attach - a->pivot) * length;
        float front = length * a->rings[7].half * .00091f * (1 + .83f * swell);
        float height = length * (kind == 2 ? .015f : .043f);
        Point joint = project(&s, root, height, side * front);
        for (int i = 0; i < 8; i++) {
            float angle = .08f + .113f * i, beat = sinf(phase * 1.27f - .14f * i);
            float wing = .64f + .51f * beat;
            float r = reach * (1 - .026f * (i - 3) * (i - 3));
            Point tip = project(&s, root - r * cosf(wing) * cosf(angle), height + r * sinf(angle),
                                side * (front + r * sinf(wing)));
            line(joint.x, joint.y, tip.x, tip.y, 1.18f, finTint[kind], (int)((i == 0 ? 146 : 76) * visible));
        }
    }
    if (swell > .1f) {
        for (int i = 0; i < 26; i++) {
            float a0 = i * 6.2831853f / 26;
            float dx = cosf(a0), dy = sinf(a0);
            Point p = project(&s, dx * length * .325f, dy * length * .296f, 0);
            if (dx > .62f || dx < -.83f) continue;
            line(p.x, p.y, p.x + dx * length * .055f * swell, p.y + dy * length * .056f * swell, 1.4f, 0xebdfb5,
                 191 * swell);
        }
    }
}

/* Start with open water around each outline. The school occupies one
   wider footprint, with the individual offsets added by the simulation. */
void aq_layout(float (*p)[3], int n) {
    static const int width[] = {51, 107, 61, 57, 67, 47, 57};
    static const int height[] = {37, 53, 68, 49, 58, 30, 38};
    for (int step = 0; step < 18; step++) {
        for (int i = 0; i < n; i++) {
            int k = (int)p[i][2];
            for (int j = 0; j < i; j++) {
                int l = (int)p[j][2];
                float dx = p[i][0] - p[j][0], dy = p[i][1] - p[j][1];
                if (dx == 0 && dy == 0) dx = 1;
                float w = width[k] + width[l], h = height[k] + height[l];
                float d = hypotf(dx / w, dy / h);
                if (d >= 1) continue;
                float force = .55f * (1 - d) / d;
                p[i][0] += dx * force;
                p[i][1] += dy * force;
                p[j][0] -= dx * force;
                p[j][1] -= dy * force;
            }
        }
        for (int i = 0; i < n; i++) {
            int k = (int)p[i][2];
            p[i][0] = fmaxf(78 + width[k], fminf(W - 101 - width[k], p[i][0]));
            p[i][1] = fmaxf(k == 5 ? 267 : 81 + height[k], fminf(392 - height[k], p[i][1]));
        }
    }
}
