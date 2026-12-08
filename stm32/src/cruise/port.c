/* The platform under vacfx.c on the STM32: scene pack, frame buffer, heap in SDRAM, stdout/stderr to RTT, time. */
#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include "stm32f7xx_hal.h"
#include "hw/hw_display.h"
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

/* ---- presenting: the bounding box of what changed, stretched from 800x480 to the panel's 1024x600 (x1.28,
 * x1.25) when the scan-out is clear of it. Bilinear, split in two that run at once:
 *   across: the CPU, per source row, into a ring of rows in DTCM (quarter-step weights: averages)
 *   down:   the DMA2D, per panel row, blending the two source rows around it (8-bit weight) */
#define LEAD_ROWS 24        /* the scan above the box by at least this much: the copy outruns it from there */
#define RING 4
static int dy0 = SCENE_H, dy1 = -1;
/* what changed in each source row (lo > hi: nothing): nothing to begin with, set here (not on the first present: the
   first frame's spans come before it) */
static int16_t rlo[SCENE_H] = { [0 ... SCENE_H - 1] = SCENE_W }, rhi[SCENE_H] = { [0 ... SCENE_H - 1] = -1 };
static uint16_t ring[RING][PANEL_W] __attribute__((section(".dtcm"), aligned(32)));
static int ring_row[RING];
static uint16_t ys[PANEL_H];                   /* the source row above each panel row */
static uint8_t yw[PANEL_H];                    /* how far toward the next, in 256ths */
static uint32_t across_cyc, dmawait_cyc;       /* (timing) */

void vfx_mcu_span(int y, int a, int b)
{
    if (y < dy0) dy0 = y;
    if (y > dy1) dy1 = y;
    if (a < rlo[y]) rlo[y] = (int16_t)a;
    if (b > rhi[y]) rhi[y] = (int16_t)b;
}

/* what changed in source rows r0..r1, as panel columns (lo > hi: nothing) */
static void changed(int r0, int r1, int *lo, int *hi)
{
    int a = SCENE_W, b = -1;
    if (r0 < 0) r0 = 0;
    if (r1 > SCENE_H - 1) r1 = SCENE_H - 1;
    for (int r = r0; r <= r1; r++) { if (rlo[r] < a) a = rlo[r]; if (rhi[r] > b) b = rhi[r]; }
    if (a > b) { *lo = 1; *hi = 0; return; }
    a = (a - 1) * PANEL_W / SCENE_W; b = (b + 2) * PANEL_W / SCENE_W;
    *lo = a < 0 ? 0 : a; *hi = b > PANEL_W - 1 ? PANEL_W - 1 : b;
}

static void tables(void)
{
    for (int y = 0; y < PANEL_H; y++) {
        int f = ((2 * y + 1) * SCENE_H * 128) / PANEL_H - 128;
        if (f < 0) f = 0;
        ys[y] = (uint16_t)(f >> 8);
        yw[y] = (uint8_t)(f & 255);
        if (ys[y] >= SCENE_H - 1) { ys[y] = SCENE_H - 2; yw[y] = 255; }
    }
    for (int k = 0; k < RING; k++) ring_row[k] = -1;
}

/* source row sy across, panel columns x0..x1 (whole 32-pixel blocks), into the ring. 800 -> 1024 is 25 -> 32, so
 * each block of 32 panel pixels reads 25 source pixels with the same weights: unrolled, constants (generated).
 * RGB565 halves: AVG averages two pixels' channels at once (the bit each channel would carry into the next is
 * masked off first). */
#define AVG(a, b) ((uint16_t)(((a) & (b)) + ((((a) ^ (b)) & 0xF7DEu) >> 1)))
static inline void block32(uint16_t *d, const uint16_t *s)
{
    d[ 0] = s[0];
    d[ 1] = AVG(s[1], AVG(s[0], s[1]));
    d[ 2] = AVG(s[1], s[2]);
    d[ 3] = AVG(s[2], AVG(s[2], s[3]));
    d[ 4] = s[3];
    d[ 5] = AVG(s[4], AVG(s[3], s[4]));
    d[ 6] = AVG(s[4], s[5]);
    d[ 7] = AVG(s[5], AVG(s[5], s[6]));
    d[ 8] = AVG(s[6], AVG(s[6], s[7]));
    d[ 9] = s[7];
    d[10] = AVG(s[8], AVG(s[7], s[8]));
    d[11] = AVG(s[8], s[9]);
    d[12] = AVG(s[9], AVG(s[9], s[10]));
    d[13] = s[10];
    d[14] = AVG(s[11], AVG(s[10], s[11]));
    d[15] = AVG(s[11], s[12]);
    d[16] = AVG(s[12], s[13]);
    d[17] = AVG(s[13], AVG(s[13], s[14]));
    d[18] = s[14];
    d[19] = AVG(s[15], AVG(s[14], s[15]));
    d[20] = AVG(s[15], s[16]);
    d[21] = AVG(s[16], AVG(s[16], s[17]));
    d[22] = s[17];
    d[23] = AVG(s[18], AVG(s[17], s[18]));
    d[24] = AVG(s[19], AVG(s[18], s[19]));
    d[25] = AVG(s[19], s[20]);
    d[26] = AVG(s[20], AVG(s[20], s[21]));
    d[27] = s[21];
    d[28] = AVG(s[22], AVG(s[21], s[22]));
    d[29] = AVG(s[22], s[23]);
    d[30] = AVG(s[23], AVG(s[23], s[24]));
    d[31] = s[24];
}

static uint16_t *across(int sy)
{
    uint16_t *d = ring[sy % RING];
    if (ring_row[sy % RING] == sy) return d;
    const uint32_t c = DWT->CYCCNT;
    const uint16_t *s = (const uint16_t *)CRUISE_OUT + sy * SCENE_W;
    int x0, x1;
    changed(sy - 1, sy + 1, &x0, &x1);           /* (the panel rows reading this row read no more than that) */
    for (int k = x0 / 32; k <= x1 / 32; k++) block32(d + 32 * k, s + 25 * k);
    ring_row[sy % RING] = sy;
    across_cyc += DWT->CYCCNT - c;
    return d;
}

static void dma2d_wait(void) { const uint32_t c = DWT->CYCCNT; while (DMA2D->CR & DMA2D_CR_START) {} dmawait_cyc += DWT->CYCCNT - c; }

void vfx_mcu_present(present_stats_t *acc)
{
    static bool ready;
    if (!ready) { tables(); __HAL_RCC_DMA2D_CLK_ENABLE(); ready = true; }
    if (dy1 < 0) return;
    int Y0 = (dy0 - 1) * PANEL_H / SCENE_H, Y1 = (dy1 + 2) * PANEL_H / SCENE_H;
    if (Y0 < 0) Y0 = 0;
    if (Y1 > PANEL_H - 1) Y1 = PANEL_H - 1;
    for (int k = 0; k < RING; k++) ring_row[k] = -1;     /* (the frame changed since) */
    uint32_t px = 0;

    const uint32_t c0 = DWT->CYCCNT;
    for (int row = hw_ltdc_scan_row(); row >= Y0 - LEAD_ROWS && row <= Y1; row = hw_ltdc_scan_row()) {}
    const uint32_t c1 = DWT->CYCCNT;
    DMA2D->FGOR = 0; DMA2D->BGOR = 0; DMA2D->OOR = 0;
    DMA2D->OPFCCR = DMA2D_OUTPUT_RGB565;
    for (int y = Y0; y <= Y1; y++) {
        const int sy = ys[y];
        int X0, X1;
        changed(sy, yw[y] ? sy + 1 : sy, &X0, &X1);
        if (X0 > X1) continue;
        const uint16_t *top = across(sy), *bot = yw[y] ? across(sy + 1) : top;
        dma2d_wait();
        DMA2D->NLR = (uint32_t)(X1 - X0 + 1) << 16 | 1u;
        if (yw[y]) {                                     /* out = bot * a + top * (1 - a) */
            DMA2D->CR = DMA2D_M2M_BLEND;
            DMA2D->FGMAR = (uint32_t)(bot + X0);
            DMA2D->FGPFCCR = DMA2D_INPUT_RGB565 | DMA2D_REPLACE_ALPHA << DMA2D_FGPFCCR_AM_Pos | (uint32_t)yw[y] << DMA2D_FGPFCCR_ALPHA_Pos;
            DMA2D->BGMAR = (uint32_t)(top + X0);
            DMA2D->BGPFCCR = DMA2D_INPUT_RGB565 | DMA2D_REPLACE_ALPHA << DMA2D_BGPFCCR_AM_Pos | 255u << DMA2D_BGPFCCR_ALPHA_Pos;
        } else {
            DMA2D->CR = DMA2D_M2M_PFC;
            DMA2D->FGMAR = (uint32_t)(top + X0);
            DMA2D->FGPFCCR = DMA2D_INPUT_RGB565;
        }
        DMA2D->OMAR = CRUISE_FB + ((uint32_t)y * PANEL_W + X0) * 2;
        DMA2D->CR |= DMA2D_CR_START;
        px += (uint32_t)(X1 - X0 + 1);
        /* the next row's source row across while this one goes down (a ring slot it isn't reading) */
        if (y < Y1) { const int n = ys[y + 1] + 1; if (n != sy && n != sy + 1 && n < SCENE_H) across(n); }
    }
    dma2d_wait();
    const uint32_t c2 = DWT->CYCCNT, mhz = SystemCoreClock / 1000000;
    if (acc) { acc->wait_us += (c1 - c0) / mhz; acc->copy_us += (c2 - c1) / mhz; acc->rows += (uint32_t)(Y1 - Y0 + 1); acc->px += px;
               acc->across_us += across_cyc / mhz; acc->dma_wait_us += dmawait_cyc / mhz; }
    across_cyc = dmawait_cyc = 0;
    for (int r = dy0; r <= dy1; r++) { rlo[r] = SCENE_W; rhi[r] = -1; }
    dy0 = SCENE_H; dy1 = -1;
}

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
