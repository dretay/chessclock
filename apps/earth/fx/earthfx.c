/*
 * earthfx: Earth from space's globe, in C, with kidfx.c's drawing (included below).
 *
 * The world's day and night maps (equirectangular, efx_maps) on a globe seen from space (orthographic):
 * centred at cx, cy, radius r, tilted so latitude lat0 faces us (efx_view); each frame turned to
 * longitude lon0 and lit by the Sun overhead at sun_lat, sun_lon (efx_turn), day blending into night
 * (city lights) across the twilight. All the trigonometry that depends only on the view is done once,
 * per pixel, in efx_view; drawing it (efx_render, into the background, a few times a second) is table lookups.
 */
#define KFX_CUSTOM 1
#include "kidfx.c"

static uint32_t *day_map, *night_map; static int MW, MH;
static int GCX, GCY, GR;                                  /* the globe on the screen */
static int gx0, gy0, gw, gh;                              /* its box */
static int16_t *t_row; static int16_t *t_dlon;            /* per pixel: map row; longitude off the centre (map columns) */
static int16_t *t_sin, *t_cos;                            /* sin, cos of its latitude (x 16384) */
static uint8_t *t_cov, *t_lum;                            /* edge coverage, brightness (darker at the rim) */
static int cos_turn[1024];                                    /* cos round a whole turn, in map columns (x 16384) */
static int g_lon0 = 0, g_sun_col = 0, g_sin_sd = 0, g_cos_sd = 16384;
static uint8_t blend_lut[512];                            /* sun height -> how much day (0..255) */

int efx_maps(const uint8_t *day, const uint8_t *night, int w, int h) {
    if (w != 1024) return -1;                                 /* (the drawing counts on it) */
    free(day_map); free(night_map);
    day_map = malloc((size_t)w * h * 4); night_map = malloc((size_t)w * h * 4);
    if (!day_map || !night_map) return -1;
    MW = w; MH = h;
    for (int i = 0; i < w * h; i++) {
        day_map[i] = ((uint32_t)day[3 * i] << 16) | ((uint32_t)day[3 * i + 1] << 8) | day[3 * i + 2];
        night_map[i] = ((uint32_t)night[3 * i] << 16) | ((uint32_t)night[3 * i + 1] << 8) | night[3 * i + 2];
    }
    for (int k = 0; k < 1024; k++) cos_turn[k] = (int)lrintf(cosf(k * 6.2831853f / 1024) * 16384);
    for (int k = 0; k < 512; k++) {                       /* (sun height -1..1 in 512 steps: twilight from -0.12 to 0.1) */
        float c = k / 255.5f - 1, t = (c + 0.12f) / 0.22f;
        if (t < 0) t = 0;
        if (t > 1) t = 1;
        t = t * t * (3 - 2 * t); blend_lut[k] = (uint8_t)(t * 255);
    }
    return 0;
}

int efx_view(int cx, int cy, int r, float lat0) {
    GCX = cx; GCY = cy; GR = r;
    gx0 = cx - r - 1; gy0 = cy - r - 1; gw = 2 * r + 3; gh = 2 * r + 3;
    size_t n = (size_t)gw * gh;
    free(t_row); free(t_dlon); free(t_sin); free(t_cos); free(t_cov); free(t_lum);
    t_row = malloc(n * 2); t_dlon = malloc(n * 2); t_sin = malloc(n * 2); t_cos = malloc(n * 2); t_cov = malloc(n); t_lum = malloc(n);
    if (!t_row || !t_dlon || !t_sin || !t_cos || !t_cov || !t_lum) return -1;
    float s0 = sinf(lat0), c0 = cosf(lat0);
    for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++) {
        size_t k = (size_t)j * gw + i;
        float x = (gx0 + i + 0.5f - cx) / r, y = -(gy0 + j + 0.5f - cy) / r, d2 = x * x + y * y;
        float d = sqrtf(d2), cov = (1 - d) * r + 0.5f;
        if (cov <= 0) { t_cov[k] = 0; continue; }
        t_cov[k] = (uint8_t)(cov >= 1 ? 255 : cov * 255);
        if (d2 > 1) { x /= d; y /= d; d2 = 1; }
        float z = sqrtf(1 - d2);
        /* turn back by the tilt: (x, y, z) on the globe, z towards us */
        float yy = y * c0 + z * s0, zz = -y * s0 + z * c0;
        float lat = asinf(yy > 1 ? 1 : yy < -1 ? -1 : yy), lon = atan2f(x, zz);
        int row = (int)((0.5f - lat / 3.14159265f) * MH); if (row < 0) row = 0; if (row >= MH) row = MH - 1;
        t_row[k] = (int16_t)row;
        t_dlon[k] = (int16_t)lrintf(lon / 6.2831853f * MW);
        t_sin[k] = (int16_t)lrintf(sinf(lat) * 16384); t_cos[k] = (int16_t)lrintf(cosf(lat) * 16384);
        t_lum[k] = (uint8_t)(170 + 85 * sqrtf(z));
    }
    return 0;
}

/* this frame's turn and sunlight: the longitude at the centre, and where the Sun is overhead (radians) */
void efx_turn(float lon0, float sun_lat, float sun_lon) {
    g_lon0 = (int)lrintf((lon0 / 6.2831853f + 0.5f) * MW);
    g_sun_col = (int)lrintf((sun_lon / 6.2831853f + 0.5f) * MW);
    g_sin_sd = (int)lrintf(sinf(sun_lat) * 16384); g_cos_sd = (int)lrintf(cosf(sun_lat) * 16384);
}

static inline uint32_t scale(uint32_t c, int k) {          /* k 0..256 */
    return ((((c >> 16) & 255) * k >> 8) << 16) | ((((c >> 8) & 255) * k >> 8) << 8) | ((c & 255) * k >> 8);
}

/* the globe's pixel i, j (in its box), over the space behind it: day, night or between */
static inline uint32_t globe_px(size_t k, uint32_t behind) {
    int col = (g_lon0 + t_dlon[k]) & 1023;                    /* (the maps are 1024 wide: no dividing, which the Pi Zero does slowly) */
    int idx = (t_row[k] << 10) + col;
    /* the Sun's height here: sin(lat) sin(dec) + cos(lat) cos(dec) cos(lon - sun lon) */
    int dc = (col - g_sun_col) & 1023;
    int sh = (t_sin[k] * g_sin_sd >> 14) + ((t_cos[k] * g_cos_sd >> 14) * cos_turn[dc] >> 14);      /* x 16384 */
    int li = (sh + 16384) >> 6; if (li < 0) li = 0; if (li > 511) li = 511;
    int dayk = blend_lut[li];
    uint32_t c;                                               /* (only the map it needs: memory is slow on the Pi Zero) */
    if (dayk >= 255) c = scale(day_map[idx], t_lum[k] + 1);
    else if (dayk == 0) c = night_map[idx];
    else c = blend(night_map[idx], scale(day_map[idx], t_lum[k] + 1), dayk + 1);
    int cov = t_cov[k];
    return cov >= 255 ? c : blend(behind, c, cov + 1);
}

static uint32_t *space;                                       /* the background behind the globe, kept (its box) */

/* Keep what's behind the globe (call after the background is drawn). */
void efx_keep_space(void) {
    free(space); space = malloc((size_t)gw * gh * 4);
    if (!space) return;
    for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++) {
        int x = gx0 + i, y = gy0 + j;
        space[(size_t)j * gw + i] = (x >= 0 && x < W && y >= 0 && y < H) ? bg[y * W + x] : 0;
    }
}

/* The globe as it is now, into the background (it reaches the screen with the next frame: kfx_dirty). It's
   drawn a few times a second; what moves over it (the pin, the Space Station) every frame. */
void efx_render(void) {
    if (!day_map || !t_row || !space) return;
    for (int j = 0; j < gh; j++) {
        int y = gy0 + j; if (y < 0 || y >= H) continue;
        for (int i = 0; i < gw; i++) {
            int x = gx0 + i; if (x < 0 || x >= W) continue;
            size_t k = (size_t)j * gw + i;
            if (!t_cov[k]) continue;
            bg[y * W + x] = globe_px(k, space[k]);
        }
    }
    kfx_dirty(gx0, gy0, gw, gh);
}

static void kfx_custom_draw(int kind, const float *p, const int *box) { (void)kind; (void)p; (void)box; }
