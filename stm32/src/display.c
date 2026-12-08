/* LVGL display: renders in partial strips into internal SRAM, then flushes each strip.
 *   render-only build: the flush just counts (measures LVGL's drawing cost alone)
 *   WITH_DISPLAY:      SDRAM + LTDC on a 1024x600 RGB565 frame buffer; strips copied by DMA2D */
#include "display.h"
#include "open746i_c.h"
#include "stm32f7xx_hal.h"
#include "SEGGER_RTT.h"
#include "hw/hw_display.h"

#define STRIP_LINES 40
/* 1024 x 40 x 2 = 80 KB per strip, two strips so LVGL can draw one while the other is copied. */
static uint8_t strip[2][LCD_W * STRIP_LINES * 2] __attribute__((aligned(32)));
static display_stats_t stats;

display_stats_t display_take_stats(void) { display_stats_t s = stats; stats = (display_stats_t){0}; return s; }

#ifdef WITH_DISPLAY
static uint16_t framebuffer[LCD_W * LCD_H] __attribute__((section(".sdram"), aligned(32)));
/* Copy a rendered strip into the frame buffer with DMA2D (memory-to-memory, RGB565). */
static void copy_strip(const lv_area_t *a, const uint8_t *px)
{
    uint32_t w = lv_area_get_width(a), h = lv_area_get_height(a);
    SCB_CleanDCache_by_Addr((uint32_t *)((uint32_t)px & ~31u), w * h * 2 + 32);
    __HAL_RCC_DMA2D_CLK_ENABLE();
    DMA2D->CR = 0;                                       /* memory-to-memory */
    DMA2D->FGPFCCR = DMA2D_INPUT_RGB565;
    DMA2D->FGMAR = (uint32_t)px;
    DMA2D->FGOR = 0;
    DMA2D->OPFCCR = DMA2D_OUTPUT_RGB565;
    DMA2D->OMAR = (uint32_t)&framebuffer[a->y1 * LCD_W + a->x1];
    DMA2D->OOR = LCD_W - w;
    DMA2D->NLR = (w << DMA2D_NLR_PL_Pos) | h;
    DMA2D->CR |= DMA2D_CR_START;
    while (DMA2D->CR & DMA2D_CR_START) {}
}

bool display_is_real(void) { return true; }
#else
bool display_is_real(void) { return false; }
#endif

static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    uint32_t t0 = DWT->CYCCNT;
#ifdef WITH_DISPLAY
    copy_strip(a, px);
#else
    (void)px;
#endif
    stats.flush_cycles += DWT->CYCCNT - t0;
    stats.pixels += lv_area_get_size(a);
    if (lv_display_flush_is_last(d)) stats.frames++;
    lv_display_flush_ready(d);
}

lv_display_t *display_init(void)
{
#ifdef WITH_DISPLAY
    if (!hw_sdram_init(HW_SDRAM_UNCACHED) || !hw_sdram_check(0, SDRAM_SIZE)) {
        SEGGER_RTT_WriteString(0, "SDRAM init failed\n"); return NULL;
    }
    for (uint32_t i = 0; i < LCD_W * LCD_H; i++) framebuffer[i] = 0;
    if (!hw_ltdc_init(framebuffer, LTDC_PIXEL_FORMAT_RGB565, 0, 0, LCD_W, LCD_H)) {
        SEGGER_RTT_WriteString(0, "LTDC init failed\n"); return NULL;
    }
#endif
    lv_display_t *d = lv_display_create(LCD_W, LCD_H);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, strip[0], strip[1], sizeof strip[0], LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    return d;
}
