/* The countdown apps (cruise, castle...) here: one runtime (apps/countdown/c/) for all, each with its scene pack, from the
 * assets in flash into PSRAM when it starts. vacfx.c is built as for the STM32 (VACFX_MCU, VFX_PIX16), with its header and
 * pack format (stm32/src/countdown/): it draws into the firmware's frame and says what changed.
 * The screens between countdowns: their data is fetched over WiFi (fetching.c), the cruise's map tiles are in the assets.
 * MagicBand+: band.c. The live controls: remote.c, over the network (web.c).
 * Sharper than the engine's 800x480: the scene's detail at the panel's size (tools/themegen/detail.py), mixed here for the
 * time of day as the engine mixes its plates, and put on the panel by frame.c where the picture is the plain background.
 * The flip cards too: drawn twice the size (detail.py), shrunk here to the size they're shown at on the panel, and drawn
 * by frame.c over the engine's own, as they flip. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "apps.h"
#include "assets.h"
#include "band.h"
#include "cd_port.h"
#include "countdown.h"
#include "fetch.h"
#include "fetching.h"
#include "fine_ui.h"
#include "frame.h"
#include "kit.h"
#include "kit_port.h"
#include "pack.h"
#include "remote.h"
#include "vacfx.h"
#include "vacfx_mcu.h"
#undef free
#undef access

static pack_header_t *pack; static size_t pack_size;

/* a map tile: ".../map/tiles/day/24_19.rgb.gz" is the asset "cruise/day/24_19". Kept until the next */
static bool tile_name(const char *path, char *out, size_t cap)
{
    const char *t = strstr(path, "/tiles/");
    if (t) snprintf(out, cap, "%s/%.*s", app->id, (int)strcspn(t + 7, "."), t + 7);
    return t != NULL;
}
static void *tile(const char *name, size_t *len)
{
    static char have[40]; static void *p; static size_t n;
    if (!p || strcmp(have, name)) { free(p); p = assets_load(name, &n); snprintf(have, sizeof have, "%s", name); }
    if (len) *len = n;
    return p;
}

void *vfx_mcu_find(const char *name, size_t *len)
{
    char asset[40];
    if (tile_name(name, asset, sizeof asset)) return tile(asset, len);
    const char *slash = strrchr(name, '/');
    if (slash) name = slash + 1;
    for (uint32_t i = 0; pack && i < pack->count; i++)
        if (!strncmp(pack->entries[i].name, name, sizeof pack->entries[i].name)) {
            if (len) *len = pack->entries[i].size;
            return (uint8_t *)pack + pack->entries[i].offset;
        }
    return NULL;
}
int vfx_mcu_access(const char *path) { return vfx_mcu_find(path, NULL) ? 0 : -1; }
void *vfx_mcu_out(void) { return frame_px; }
void vfx_mcu_span(int y, int x0, int x1) { frame_mark(y, x0, x1); }
void vfx_mcu_free(void *p)                       /* (the pack's pictures are used in place: not the engine's to free) */
{
    if ((uintptr_t)p - (uintptr_t)pack < pack_size) return;
    free(p);
}

/* the app's own data folder: what's been fetched */
static const char *data_name(const char *path)
{
    const size_t n = cd.data_dir ? strlen(cd.data_dir) : 0;
    return n && !strncmp(path, cd.data_dir, n) && path[n] == '/' ? path + n + 1 : NULL;
}
const void *cdf_sea(size_t *size) { return vfx_mcu_find("sea.bin", size); }

char *cdp_read(const char *path, long *len)
{
    if (!strcmp(path, LIVE_FILE)) return live_read(len);
    if (data_name(path)) return data_read(data_name(path), len);
    size_t n; const void *p = vfx_mcu_find(path, &n);
    char *b = p ? malloc(n + 1) : NULL;
    if (!b) return NULL;
    memcpy(b, p, n); b[n] = 0;
    if (len) *len = (long)n;
    return b;
}
bool cdp_exists(const char *path)                /* (a folder, with no extension: the pack's one scene is in any) */
{
    char asset[40];
    if (data_name(path)) return data_have(data_name(path));
    if (tile_name(path, asset, sizeof asset)) return assets_have(asset);
    const char *slash = strrchr(path, '/'), *base = slash ? slash + 1 : path;
    return !strchr(base, '.') || vfx_mcu_find(path, NULL);
}
bool cdp_changed_at(const char *path, long long *ns) { return !strcmp(path, LIVE_FILE) && live_changed(ns); }
bool cdp_screens(void) { return true; }          /* (with no WiFi: the app's examples, said to be so, as on the frame) */
void cdp_fetch_plan(const char *lines) { fetching_plan(lines); }
void cdp_band(const char *cue, const char *slot) { band_cue(cue, slot); }
void cdp_band_preview(const char *cue) { band_preview(cue); }
void cdp_clock_restore(void) {}                  /* (the clock is the firmware's: port.c) */
void cdp_clock_save(void) {}
void cdp_cpu_mhz(int mhz) { (void)mhz; }
void cdp_on_stop(void (*stop)(int)) { (void)stop; }
const char *cdp_live_file(void) { return LIVE_FILE; }

/* ---- the detail: day, dusk and night's side by side (RGB), and mixed, a band of rows a frame */
static uint8_t *detail3, *detail, *light; static int mixed[3] = { -1, -1, -1 }, mix_row = DETAIL_H; static bool paused;
static void detail_load(void)
{
    char name[40]; size_t n;
    snprintf(name, sizeof name, "detail/%s", app->id);
    detail3 = assets_have(name) ? assets_load(name, &n) : NULL;
    if (detail3 && n == DETAIL_W * DETAIL_H * 3 && (detail = malloc(DETAIL_W * DETAIL_H))) memset(detail, 64, DETAIL_W * DETAIL_H);
    else { free(detail3); detail3 = NULL; }
    /* where the windows' light goes at the panel's size: one channel of three (a JPEG) */
    snprintf(name, sizeof name, "light/%s", app->id);
    uint8_t *rgb = detail && assets_have(name) ? assets_load(name, &n) : NULL;
    if (rgb && n == DETAIL_W * DETAIL_H * 3 && (light = malloc(DETAIL_W * DETAIL_H)))
        for (int i = 0; i < DETAIL_W * DETAIL_H; i++) light[i] = rgb[3 * i];
    free(rgb);
    printf("%s: %s%s\n", app->id, detail ? "its scene's detail at the panel's size" : "no detail for its scene: 800x480", light ? ", its windows' light too" : "");
}
static void cards_tick(void);
static void detail_tick(void)
{
    cards_tick();
    int w[3]; const uint16_t *b = vfx_base(w);
    if (!detail || paused || !b) { frame_detail(NULL); return; }
    if (memcmp(w, mixed, sizeof w)) { memcpy(mixed, w, sizeof w); mix_row = 0; }
    const frame_layers l = { b, vfx_unlit(), vfx_water_map(), detail, light };
    frame_detail(&l);
    if (mix_row < DETAIL_H) {
        const int from = mix_row, end = mix_row + 96 < DETAIL_H ? mix_row + 96 : DETAIL_H;
        for (; mix_row < end; mix_row++) {
            const uint8_t *s = detail3 + mix_row * DETAIL_W * 3; uint8_t *d = detail + mix_row * DETAIL_W;
            for (int x = 0; x < DETAIL_W; x++, s += 3) d[x] = (uint8_t)((s[0] * w[0] + s[1] * w[1] + s[2] * w[2] + 128) >> 8);
        }
        frame_redraw_detail(from, end);
    }
}

/* ---- the cards at the panel's size: the engine's halves (lw x lh) times 1.6, from the pictures twice the pack's size */
static uint8_t *card_hi; static int hi_lw, hi_lh, hi_w, hi_h; static bool cards_none;
/* premultiplied RGBA, sw x sh, shrunk (or grown a little) to dw x dh: each pixel the average of what it covers */
static void resample(uint8_t *d, int dw, int dh, const uint8_t *rgb, const uint8_t *alpha, int stride, int sw, int sh)
{
    float *row = malloc(sizeof *row * (size_t)dw * 4 * (size_t)sh);
    if (!row) return;
    const float kx = (float)sw / dw, ky = (float)sh / dh;
    for (int y = 0; y < sh; y++)                                     /* across, every row */
        for (int x = 0; x < dw; x++) {
            const float a = x * kx, b = a + kx; float acc[4] = { 0 }, wsum = 0;
            for (int i = (int)a; i < sw && i < b; i++) {
                const float w = (i + 1 < b ? i + 1 : b) - (i > a ? i : a);
                if (w <= 0) continue;
                const size_t at = (size_t)y * stride + (size_t)i;
                const float al = alpha[at];
                for (int c = 0; c < 3; c++) { const float v = rgb[at * 3 + c]; acc[c] += w * (v < al ? v : al); }
                acc[3] += w * al; wsum += w;
            }
            for (int c = 0; c < 4; c++) row[((size_t)y * dw + x) * 4 + c] = wsum ? acc[c] / wsum : 0;
        }
    for (int y = 0; y < dh; y++)                                     /* then down */
        for (int x = 0; x < dw; x++) {
            const float a = y * ky, b = a + ky; float acc[4] = { 0 }, wsum = 0;
            for (int i = (int)a; i < sh && i < b; i++) {
                const float w = (i + 1 < b ? i + 1 : b) - (i > a ? i : a);
                if (w <= 0) continue;
                for (int c = 0; c < 4; c++) acc[c] += w * row[((size_t)i * dw + x) * 4 + c];
                wsum += w;
            }
            for (int c = 0; c < 4; c++) d[((size_t)y * dw + x) * 4 + c] = (uint8_t)(wsum ? acc[c] / wsum + 0.5f : 0);
        }
    free(row);
}
static uint8_t *cards_made(int lw, int lh, int *hw, int *hh)
{
    char name[40]; size_t n, na;
    snprintf(name, sizeof name, "cards/%s", app->id); uint8_t *rgb = assets_have(name) ? assets_load(name, &n) : NULL;
    snprintf(name, sizeof name, "cardsa/%s", app->id); uint8_t *alpha = rgb && assets_have(name) ? assets_load(name, &na) : NULL;
    const int mw = alpha && na >= 4 ? alpha[0] | alpha[1] << 8 : 0, mh = alpha && na >= 4 ? alpha[2] | alpha[3] << 8 : 0;   /* (a half's) */
    *hw = frame_up(lw); *hh = frame_up(lh);
    uint8_t *set = NULL;
    if (mw && n == (size_t)mw * mh * 20 * 3 && na == 4 + (size_t)mw * mh * 20 && (set = malloc((size_t)*hw * *hh * 4 * 20)))
        for (int i = 0; i < 20; i++)
            resample(set + (size_t)i * *hw * *hh * 4, *hw, *hh, rgb + (size_t)i * mw * mh * 3, alpha + 4 + (size_t)i * mw * mh, mw, mw, mh);
    free(rgb); free(alpha);
    if (set) printf("%s: its cards at the panel's size (%dx%d a half)\n", app->id, *hw, *hh);
    return set;
}
static void cards_tick(void)
{
    const vfx_card_op *ops; const int n = vfx_card_ops(&ops);
    int lw = 0, lh = 0; const uint8_t *first = vfx_card_img(0, &lw, &lh);
    if (paused || !n || !first || cards_none) { frame_cards(NULL); return; }
    uint8_t *old = NULL;
    if (lw != hi_lw || lh != hi_lh) {                                /* (another size: the first time, or three digits) */
        int w, h; uint8_t *made = cards_made(lw, lh, &w, &h);
        if (!made) { cards_none = true; frame_cards(NULL); free(card_hi); card_hi = NULL; return; }
        old = card_hi; card_hi = made; hi_lw = lw; hi_lh = lh; hi_w = w; hi_h = h;
    }
    frame_cards_t c; memset(&c, 0, sizeof c);
    c.n = n < 12 ? n : 12;
    for (int i = 0; i < c.n; i++) c.op[i] = (frame_card_op){ ops[i].img, ops[i].flap, ops[i].from_bottom, ops[i].x, ops[i].y, ops[i].hh, ops[i].level };
    for (int i = 0; i < 20; i++) { int w, h; c.lo[i] = vfx_card_img(i, &w, &h); c.hi[i] = card_hi + (size_t)i * hi_w * hi_h * 4; }
    c.lw = lw; c.lh = lh; c.hw = hi_w; c.hh = hi_h;
    frame_cards(&c);
    free(old);                                                       /* (frame_draw isn't running: frame_take is) */
}

/* Settings' Device and Apps: the kit's pages, over the countdown, whose picture is put back after. (Choosing an app doesn't
   come back: kp_run_app restarts.) */
static kimg page_im;
static void page_show(void)
{
    for (int y = 0; y < SCENE_H; y++) kp_row(y, 0, page_im.px + y * page_im.stride, SCENE_W);
    kp_present();
}
static void open_page(const char *which)
{
    if (k_fine && k_fine()) {               /* (at the panel's size: the frame isn't touched, and comes back by itself) */
        paused = true;
        (strcmp(which, "apps") ? k_device_page : k_apps_page)(k_fine(), k_fine_show, 0xE6C36Eu, 0x10141Eu);
        paused = false;
        kp_present();
        return;
    }
    const size_t size = SCENE_W * SCENE_H * sizeof *frame_px;
    uint16_t *was = malloc(size);
    page_im = k_new(SCENE_W, SCENE_H);
    if (was && page_im.px) {
        memcpy(was, frame_px, size);
        paused = true;
        (strcmp(which, "apps") ? k_device_page : k_apps_page)(&page_im, page_show, 0xE6C36Eu, 0x10141Eu);
        paused = false;
        memcpy(frame_px, was, size);
        for (int y = 0; y < SCENE_H; y++) frame_mark(y, 0, SCENE_W - 1);
        kp_present();
    } else printf("no memory for the %s page\n", which);
    k_free(&page_im); free(was);
}

/* 8-bit RGB into RGB565, the error carried on to the pixels after (Floyd-Steinberg): the dark skies' few levels would
   otherwise be bands (the engine's pictures are RGB565 here, and it blends them as they are). Measured against a 4x4
   ordered dither, scaled as the panel does and blurred as the eye does: less left of the bands, and no beat with the 1.6. */
static void dither565(uint16_t *to, const uint8_t *rgb, int w, int h)
{
    int16_t *e = calloc((size_t)(w + 2) * 3 * 2, sizeof *e);       /* this row's error and the next's (16ths), a pixel more each side */
    if (!e) { for (int k = 0; k < w * h; k++) to[k] = (uint16_t)((rgb[3 * k] >> 3) << 11 | (rgb[3 * k + 1] >> 2) << 5 | rgb[3 * k + 2] >> 3); return; }
    static const int bits[3] = { 5, 6, 5 };
    for (int y = 0; y < h; y++) {
        int16_t *cur = e + (y & 1) * (w + 2) * 3, *next = e + !(y & 1) * (w + 2) * 3;
        memset(next, 0, (size_t)(w + 2) * 3 * sizeof *e);
        for (int x = 0; x < w; x++) {
            uint16_t p = 0;
            for (int c = 0; c < 3; c++) {
                const int max = (1 << bits[c]) - 1, v = rgb[(y * w + x) * 3 + c] * 16 + cur[(x + 1) * 3 + c];
                int q = (v * max + 255 * 8) / (255 * 16); q = q < 0 ? 0 : q > max ? max : q;
                const int err = v - q * 255 * 16 / max;                     /* (against what it shows as) */
                cur[(x + 2) * 3 + c] += (int16_t)(err * 7 / 16);
                next[x * 3 + c] += (int16_t)(err * 3 / 16); next[(x + 1) * 3 + c] += (int16_t)(err * 5 / 16); next[(x + 2) * 3 + c] += (int16_t)(err / 16);
                p = (uint16_t)(p << bits[c] | q);
            }
            to[y * w + x] = p;
        }
    }
    free(e);
}

/* its three big pictures, JPEGs beside it, into their places in the pack */
static bool plates(void)
{
    static const char *const P[] = { "day", "dusk", "night" };
    for (int i = 0; i < 3; i++) {
        char name[40]; size_t n, room;
        snprintf(name, sizeof name, "%s.rgb.gz", P[i]); uint16_t *to = vfx_mcu_find(name, &room);
        snprintf(name, sizeof name, "plate/%s/%s", app->id, P[i]); uint8_t *rgb = assets_load(name, &n);
        const bool ok = to && rgb && room == SCENE_W * SCENE_H * 2 && n == SCENE_W * SCENE_H * 3;
        if (ok) dither565(to, rgb, SCENE_W, SCENE_H);
        free(rgb);
        if (!ok) return false;
    }
    /* (and its text, if it's the one most share) */
    size_t n, room; uint8_t *to = vfx_mcu_find("ui.bin.gz", &room);
    if (to && !to[0]) {
        uint8_t *ui = assets_load("ui/countdown", &n);
        const bool ok = ui && n == room;
        if (ok) memcpy(to, ui, n);
        free(ui);
        return ok;
    }
    return true;
}

int countdown_main(void);
int countdown_app_main(void)
{
    char name[40]; snprintf(name, sizeof name, "scene/%s", app->id);
    pack = assets_load(name, &pack_size);
    if (!pack || pack_size < sizeof *pack || memcmp(pack->magic, PACK_MAGIC, 4) || pack->size != pack_size || !plates()) {
        printf("%s: its scene isn't in flash: tools/make_assets.py, then tools/flash.sh\n", app->id);
        return 1;
    }
    app_open_page = open_page;
    if (!getenv("NO_FINE_UI")) fine_ui_start();
    detail_load();
    frame_before = detail_tick;
    return countdown_main();
}
