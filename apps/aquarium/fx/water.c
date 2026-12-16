/* Moving illumination from the surface. Evaluate a wave field on a
   coarser grid than the sand texture, then interpolate across each span.
   The underlying gravel and coral stay registered with the crab's feet. */
static int clock_width, card_height;
void aq_panels(int width, int height) {
    clock_width = width;
    card_height = height;
}
static void protect_panel(int x, int y, int w, int h, int r, int y0, int y1) {
    if (!h || !w) return;
    for (int j = y0 > y ? y0 : y; j < y1 && j < y + h; j++) {
        int edge = j - y < h - 1 - (j - y) ? j - y : h - 1 - (j - y);
        int trim = edge < r ? (int)(r - sqrtf(r * r - (r - edge - .5f) * (r - edge - .5f))) : 0;
        int k = j * W + x + trim;
        memcpy(out + k, bg + k, (w - 2 * trim) * sizeof(uint32_t));
    }
}

static float wave[1024];
static float swell(float k) { return wave[(int)k & 1023]; }
static void shimmer(float t, int y0, int y1) {
    int gain = light == 256 ? 256 : 93;
    float phase = t * 143;
    for (int y = y0; y < y1; y++) {
        int surface = y < 76;
        if (!surface && y < 382) continue;
        int left = surface ? 192 : 128, right = surface ? 736 : 640;
        float f = surface ? (1 - y / 76.f) : unit((y - 382) / 26.f);
        float v = surface ? y * 49 : y * 25;
        float ry = phase + v, sy = swell(v * .76f - phase) * 53;
        int prev = 0;
        for (int x = left; x <= right; x += 4) {
            float u = x * (surface ? 12.7f : 7.5f);
            float a = swell(u + sy + phase * .45f + 63 * swell(v * .41f + u * .17f));
            float b = swell(ry + u * .43f + 88 * swell(u * 1.2f - phase * .36f));
            float c = swell(u * 1.12f - v * .57f - phase * .43f + 106 * a);
            float edge = unit((x - left) * .013f) * unit((right - x) * .013f);
            float caustic = unit(1 - fabsf(a + b * .69f + c * .68f) * 3.65f);
            int next = (int)(edge * f * gain *
                             (surface ? (.31f * caustic + .075f * b) : (.23f * caustic * caustic + .052f * c)));
            if (x > left)
                for (int j = 0; j < 4; j++) {
                    uint32_t *p = out + y * W + x - 4 + j;
                    int intensity = prev + ((next - prev) * j >> 2);
                    if (surface) intensity = intensity * (green(*p) + 50) >> 8;
                    if (intensity > 0)
                        *p = blend(*p, surface ? 0xc5ffff : 0xfffbe6, intensity);
                    else if (intensity < 0)
                        *p = blend(*p, 0x002940, -intensity);
                }
            prev = next;
        }
    }
}
static void particles(float t, int y0, int y1) {
    for (int i = 0; i < 103; i++) {
        float s = (i * 71 % 103) / 103.f, drift = i * 26.72f;
        float v = fmodf(i * 41.57f + t * (2 + s * 4), 362);
        float y = 424 - v;
        if (y < y0 - 4 || y >= y1 + 4) continue;
        float x = 68 + (i * 131 % 662) + 17 * sinf(drift + t * .31f) + 7 * cosf(i * 1.27f + t * .57f);
        float a = unit(v / 40) * unit((362 - v) / 40) * (.66f + .34f * sinf(.75f * t + i));
        float radius = s * s * 1.27f + .49f;
        ell(x, y, radius, radius, 0xc2fcff, (int)(a * (135 - s * 86)));
    }
}
static void shadows(int y0, int y1) {
    if (y1 < 385 || y0 >= 451) return;
    for (int i = 0; i < ni; i++) {
        const Item *a = it + i;
        if (a->type != 0 || a->y < 251 || a->x < 144 || a->x > 636) continue;
        float y = 435 - a->haze * .16f, x = a->x + (a->x - 470) * .00083f * (395 - a->y);
        float fade = unit((a->y - 251) * .007f);
        for (int k = 0; k < 4; k++) {
            float w = (.77f + .13f * k) * a->s * (.6f + .4f * fabsf(a->d));
            ell(x, y, w, 1.9f + k * 1.4f, 0x062333, fade * 22);
        }
    }
}
