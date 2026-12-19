/* The countdown apps (cruise, castle...) here: one runtime (apps/countdown/c/) for all, each with its scene pack, from the
 * assets in flash into PSRAM when it starts. vacfx.c is built as for the STM32 (VACFX_MCU, VFX_PIX16), with its header and
 * pack format (stm32/src/countdown/): it draws into the firmware's frame and says what changed.
 * The screens between countdowns: their data is fetched over WiFi (fetching.c), the cruise's map tiles are in the assets.
 * MagicBand+: band.c. The live controls: remote.c, over the network (web.c). */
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
#include "frame.h"
#include "kit.h"
#include "kit_port.h"
#include "pack.h"
#include "remote.h"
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
    const size_t size = SCENE_W * SCENE_H * sizeof *frame_px;
    uint16_t *was = malloc(size);
    page_im = k_new(SCENE_W, SCENE_H);
    if (was && page_im.px) {
        memcpy(was, frame_px, size);
        (strcmp(which, "apps") ? k_device_page : k_apps_page)(&page_im, page_show, 0xE6C36Eu, 0x10141Eu);
        memcpy(frame_px, was, size);
        for (int y = 0; y < SCENE_H; y++) frame_mark(y, 0, SCENE_W - 1);
        kp_present();
    } else printf("no memory for the %s page\n", which);
    k_free(&page_im); free(was);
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
        for (int k = 0; ok && k < SCENE_W * SCENE_H; k++) to[k] = (uint16_t)((rgb[3 * k] >> 3) << 11 | (rgb[3 * k + 1] >> 2) << 5 | rgb[3 * k + 2] >> 3);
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
    return countdown_main();
}
