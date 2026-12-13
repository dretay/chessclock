/* The platform under vacfx.c on the STM32: scene pack, frame buffer, heap in SDRAM, stdout/stderr to RTT, time. */
#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include "stm32f7xx_hal.h"
#include "hw/hw_display.h"
#include "hw/hw_present.h"
#include "SEGGER_RTT.h"
#include "cruise_mem.h"
#include "pack.h"
#include "vacfx_mcu.h"
#undef free

/* ---- scene packs (tools/make_scene_pack.py): one in SDRAM, one in internal flash */
static const pack_header_t *valid(uint32_t at, uint32_t max)
{
    const pack_header_t *p = (const pack_header_t *)at;
    return memcmp(p->magic, PACK_MAGIC, 4) == 0 && p->size <= max && p->count <= PACK_MAX_ENTRIES ? p : NULL;
}
const pack_header_t *pack_get(void) { return valid(CRUISE_PACK, CRUISE_PACK_MAX); }
const pack_header_t *pack_get_flash(void) { return valid(CRUISE_FLASH_PACK, CRUISE_FLASH_PACK_MAX); }

void *vfx_mcu_find(const char *name, size_t *len)
{
    const char *slash = strrchr(name, '/');
    if (slash) name = slash + 1;
    const pack_header_t *packs[2] = { pack_get(), pack_get_flash() };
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

void *vfx_mcu_out(void) { return (void *)CRUISE_OUT; }

void vfx_mcu_free(void *p)
{
    const uintptr_t a = (uintptr_t)p;
    if (a >= CRUISE_PACK && a < CRUISE_PACK + CRUISE_PACK_MAX) return;                     /* the packs' own */
    if (a >= CRUISE_FLASH_PACK && a < CRUISE_FLASH_PACK + CRUISE_FLASH_PACK_MAX) return;
    free(p);
}

/* ---- presenting: src/hw/hw_present.c (the frame stretched onto the panel) */
void vfx_mcu_span(int y, int a, int b) { hw_present_span(y, a, b); }
void vfx_mcu_present(present_stats_t *acc) { hw_present((const uint16_t *)CRUISE_OUT, CRUISE_FB, acc); }

/* ---- heap: newlib's malloc grows into the SDRAM between the frame buffer and the pack */
void *_sbrk(ptrdiff_t incr)
{
    static uintptr_t brk = CRUISE_HEAP_START;
    if (incr < 0 ? brk + incr < CRUISE_HEAP_START : brk + incr > CRUISE_HEAP_END) { errno = ENOMEM; return (void *)-1; }
    uintptr_t old = brk;
    brk += incr;
    return (void *)old;
}

uint32_t heap_used(void)
{
    void *now = _sbrk(0);
    return (uintptr_t)now - CRUISE_HEAP_START;
}

/* ---- printf/fprintf(stderr) -> RTT channel 0 */
int _write(int fd, const char *buf, int len)
{
    (void)fd;
    SEGGER_RTT_Write(0, buf, (unsigned)len);
    return len;
}

/* ---- time: the 1 ms tick plus how far SysTick is into the next ms */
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
