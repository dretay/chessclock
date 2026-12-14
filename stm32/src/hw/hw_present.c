#include <stdbool.h>
#include <stdint.h>
#include "stm32f7xx_hal.h"
#include "hw/hw_display.h"
#include "hw/hw_present.h"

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
static const uint16_t *frame;                  /* the frame being presented (hw_present's) */

void hw_present_span(int y, int a, int b)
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
    const uint16_t *s = frame + sy * SCENE_W;
    int x0, x1;
    changed(sy - 1, sy + 1, &x0, &x1);           /* (the panel rows reading this row read no more than that) */
    for (int k = x0 / 32; k <= x1 / 32; k++) block32(d + 32 * k, s + 25 * k);
    ring_row[sy % RING] = sy;
    across_cyc += DWT->CYCCNT - c;
    return d;
}

static void dma2d_wait(void) { const uint32_t c = DWT->CYCCNT; while (DMA2D->CR & DMA2D_CR_START) {} dmawait_cyc += DWT->CYCCNT - c; }

void hw_present(const uint16_t *src, uint32_t panel, present_stats_t *acc)
{
    frame = src;
    static bool ready;
    if (!ready) { tables(); __HAL_RCC_DMA2D_CLK_ENABLE(); ready = true; }
    if (dy1 < 0) return;
    int Y0 = (dy0 - 1) * PANEL_H / SCENE_H, Y1 = (dy1 + 2) * PANEL_H / SCENE_H;
    if (Y0 < 0) Y0 = 0;
    if (Y1 > PANEL_H - 1) Y1 = PANEL_H - 1;
    for (int k = 0; k < RING; k++) ring_row[k] = -1;     /* (the frame changed since) */
    uint32_t px = 0; bool torn = false;

    /* The scan clear of the box (or far enough above it): the copy outruns it, top down. The scan in the box (or just
       above it): the copy follows it down instead, each row once the scan's past it. Either way no refresh shows part
       old, part new: the rows the scan has passed show the new frame from the next refresh, the rest still the old. */
    const int s0 = hw_ltdc_scan_row();
    const bool chase = s0 >= Y0 - LEAD_ROWS && s0 <= Y1;
    uint32_t wait_cyc = 0;
    const uint32_t c1 = DWT->CYCCNT;
    DMA2D->FGOR = 0; DMA2D->BGOR = 0; DMA2D->OOR = 0;
    DMA2D->OPFCCR = DMA2D_OUTPUT_RGB565;
    for (int y = Y0; y <= Y1; y++) {
        const int sy = ys[y];
        int X0, X1;
        changed(sy, yw[y] ? sy + 1 : sy, &X0, &X1);
        if (X0 > X1) continue;
        if (chase) {                                     /* (until the scan's past row y, or on to the next refresh) */
            const uint32_t w0 = DWT->CYCCNT;
            for (int r = hw_ltdc_scan_row(); r <= y && r >= s0; r = hw_ltdc_scan_row()) {}
            wait_cyc += DWT->CYCCNT - w0;
        }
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
        DMA2D->OMAR = panel + ((uint32_t)y * PANEL_W + X0) * 2;
        DMA2D->CR |= DMA2D_CR_START;
        px += (uint32_t)(X1 - X0 + 1);
        if (!chase) { const int sr = hw_ltdc_scan_row(); if (sr > y && sr <= Y1) torn = true; }   /* (the scan caught the copy) */
        /* the next row's source row across while this one goes down (a ring slot it isn't reading) */
        if (y < Y1) { const int n = ys[y + 1] + 1; if (n != sy && n != sy + 1 && n < SCENE_H) across(n); }
    }
    dma2d_wait();
    const uint32_t c2 = DWT->CYCCNT, mhz = SystemCoreClock / 1000000;
    if (acc) { acc->wait_us += wait_cyc / mhz; acc->copy_us += (c2 - c1 - wait_cyc) / mhz; acc->rows += (uint32_t)(Y1 - Y0 + 1); acc->px += px;
               acc->across_us += across_cyc / mhz; acc->dma_wait_us += dmawait_cyc / mhz;
               if (torn) { acc->tears++; acc->tear_y0 = (uint32_t)Y0; acc->tear_y1 = (uint32_t)Y1; acc->tear_us = (c2 - c1) / mhz; } }
    across_cyc = dmawait_cyc = 0;
    for (int r = dy0; r <= dy1; r++) { rlo[r] = SCENE_W; rhi[r] = -1; }
    dy0 = SCENE_H; dy1 = -1;
}

