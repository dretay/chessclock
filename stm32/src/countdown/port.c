/* A countdown app on the STM32F746 board (APP=cruise, castle...: apps/countdown/c/, the frame's countdown, on the kids'
 * firmware: src/kids/ has the board, the clock, touch, the files in flash and the kit's pages). This is what's left:
 *   - the scene packs (src/countdown/pack.h): the app's files, found by name
 *   - vacfx.c's platform (vacfx_mcu.h): it draws into the firmware's frame (KIDS_OUT), and kp_present sends it
 *   - the countdown's port (apps/countdown/c/cd_port.h): no screens between countdowns (nothing here fetches their
 *     data, and the map's pictures don't fit), no MagicBand+, no live controls; the RTC keeps the time. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stm32f7xx_hal.h"
#include "hw/hw_present.h"
#include "kids_mem.h"
#include "pack.h"
#include "vacfx_mcu.h"
#include "cd_port.h"
#undef free

/* ---- the packs */
static const pack_header_t *valid(uint32_t at, uint32_t max)
{
    const pack_header_t *p = (const pack_header_t *)at;
    return memcmp(p->magic, PACK_MAGIC, 4) == 0 && p->size <= max && p->count <= PACK_MAX_ENTRIES ? p : NULL;
}
void *vfx_mcu_find(const char *name, size_t *len)
{
    const char *slash = strrchr(name, '/');
    if (slash) name = slash + 1;
    const pack_header_t *packs[2] = { valid(KIDS_PACK_AT, KIDS_PACK_MAX), valid(KIDS_FLASH_PACK, KIDS_FLASH_PACK_MAX) };
    for (int k = 0; k < 2; k++) {
        const pack_header_t *p = packs[k];
        for (uint32_t i = 0; p && i < p->count; i++)
            if (strncmp(p->entries[i].name, name, sizeof p->entries[i].name) == 0) {
                if (len) *len = p->entries[i].size;
                return (uint8_t *)p + p->entries[i].offset;
            }
    }
    return NULL;
}
int vfx_mcu_access(const char *path) { return vfx_mcu_find(path, NULL) ? 0 : -1; }
bool countdown_pack_ready(void) { return valid(KIDS_PACK_AT, KIDS_PACK_MAX) != NULL; }

/* ---- vacfx's frame: the firmware's (src/kids/port.c presents it), its changes noted for the panel */
void *vfx_mcu_out(void) { return (void *)KIDS_OUT; }
void vfx_mcu_span(int y, int a, int b) { hw_present_span(y, a, b); }
void vfx_mcu_free(void *p)
{
    const uintptr_t a = (uintptr_t)p;
    if (a >= KIDS_PACK_AT && a < KIDS_PACK_AT + KIDS_PACK_MAX) return;                    /* (the packs' own) */
    if (a >= KIDS_FLASH_PACK && a < KIDS_FLASH_PACK + KIDS_FLASH_PACK_MAX) return;
    free(p);
}

/* (vacfx's timings: the 1 ms tick plus how far SysTick is into the next) */
int clock_gettime(clockid_t clock_id, struct timespec *tp)
{
    (void)clock_id;
    uint32_t ms, val;
    do { ms = HAL_GetTick(); val = SysTick->VAL; } while (ms != HAL_GetTick());
    const uint32_t load = SysTick->LOAD + 1, us = (load - 1 - val) * 1000u / load;
    tp->tv_sec = ms / 1000;
    tp->tv_nsec = (long)((ms % 1000) * 1000000u + us * 1000u);
    return 0;
}

/* ---- the countdown's port */
char *cdp_read(const char *path, long *len)
{
    size_t n; const void *p = vfx_mcu_find(path, &n);
    if (!p) return NULL;
    char *b = malloc(n + 1);
    if (!b) return NULL;
    memcpy(b, p, n); b[n] = 0;
    if (len) *len = (long)n;
    return b;
}
/* a file in a pack; a folder (no extension): the pack's one scene is in any */
bool cdp_exists(const char *path)
{
    const char *slash = strrchr(path, '/'), *base = slash ? slash + 1 : path;
    return !strchr(base, '.') || vfx_mcu_find(path, NULL);
}
bool cdp_changed_at(const char *path, long long *ns) { (void)path; (void)ns; return false; }
bool cdp_screens(void) { return false; }
void cdp_fetch_plan(const char *lines) { (void)lines; }
void cdp_band(const char *cue, const char *slot) { (void)cue; (void)slot; }
void cdp_band_preview(const char *cue) { (void)cue; }
void cdp_clock_restore(void) {}                 /* (the RTC has its own battery) */
void cdp_clock_save(void) {}
void cdp_cpu_mhz(int mhz) { (void)mhz; }
void cdp_on_stop(void (*stop)(int)) { (void)stop; }
const char *cdp_live_file(void) { return NULL; }

/* the app's main (kids_apps.c's table): the pack loaded, then the countdown */
int countdown_main(void);
int countdown_app_main(void)
{
    if (!countdown_pack_ready()) {
        printf("countdown: waiting for the scene pack at 0x%08X (tools/make_scene_pack.py, tools/load_pack.sh)\n", (unsigned)KIDS_PACK_AT);
        while (!countdown_pack_ready()) HAL_Delay(200);
        HAL_Delay(500);                          /* (the rest of it still on its way) */
    }
    return countdown_main();
}
