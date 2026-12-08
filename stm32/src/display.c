/* LVGL display: renders in partial strips into internal SRAM, then flushes each strip.
 *   render-only build: the flush just counts (measures LVGL's drawing cost alone)
 *   WITH_DISPLAY:      SDRAM + LTDC on a 1024x600 RGB565 frame buffer; strips copied by DMA2D */
#include "display.h"
#include "open746i_c.h"
#include "stm32f7xx_hal.h"
#include "SEGGER_RTT.h"

#define STRIP_LINES 40
/* 1024 x 40 x 2 = 80 KB per strip, two strips so LVGL can draw one while the other is copied. */
static uint8_t strip[2][LCD_W * STRIP_LINES * 2] __attribute__((aligned(32)));
static display_stats_t stats;

display_stats_t display_take_stats(void) { display_stats_t s = stats; stats = (display_stats_t){0}; return s; }

#ifdef WITH_DISPLAY
static uint16_t framebuffer[LCD_W * LCD_H] __attribute__((section(".sdram"), aligned(32)));
static SDRAM_HandleTypeDef sdram;
static LTDC_HandleTypeDef ltdc;

static void pins_init(const board_pin_group_t *g, int n)
{
    __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_GPIOB_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE(); __HAL_RCC_GPIOE_CLK_ENABLE(); __HAL_RCC_GPIOF_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE(); __HAL_RCC_GPIOH_CLK_ENABLE(); __HAL_RCC_GPIOI_CLK_ENABLE();
    for (int i = 0; i < n; i++) {
        GPIO_InitTypeDef io = { .Pin = g[i].pins, .Mode = GPIO_MODE_AF_PP, .Pull = GPIO_NOPULL,
                                .Speed = GPIO_SPEED_FREQ_VERY_HIGH, .Alternate = g[i].af };
        HAL_GPIO_Init(g[i].port, &io);
    }
}

/* SDRAM is not cached: the CPU rarely touches it, and the LTDC/DMA2D must see what the CPU wrote. */
static void sdram_mpu_uncached(void)
{
    HAL_MPU_Disable();
    MPU_Region_InitTypeDef r = {0};
    r.Enable = MPU_REGION_ENABLE;
    r.Number = MPU_REGION_NUMBER0;
    r.BaseAddress = SDRAM_BASE;
    r.Size = MPU_REGION_SIZE_8MB;
    r.AccessPermission = MPU_REGION_FULL_ACCESS;
    r.TypeExtField = MPU_TEX_LEVEL1;                    /* normal memory, non-cacheable */
    r.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
    r.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    r.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    r.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    HAL_MPU_ConfigRegion(&r);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

/* IS42S16400J on bank 2 at HCLK/2 = 108 MHz (9.26 ns), CAS latency 3; settings as the demo's fmc.c. */
static bool sdram_init(void)
{
    sdram_mpu_uncached();
    __HAL_RCC_FMC_CLK_ENABLE();
    pins_init(board_sdram_pins, board_sdram_pin_groups);

    sdram.Instance = FMC_SDRAM_DEVICE;
    sdram.Init.SDBank = FMC_SDRAM_BANK2;
    sdram.Init.ColumnBitsNumber = FMC_SDRAM_COLUMN_BITS_NUM_8;
    sdram.Init.RowBitsNumber = FMC_SDRAM_ROW_BITS_NUM_12;
    sdram.Init.MemoryDataWidth = FMC_SDRAM_MEM_BUS_WIDTH_16;
    sdram.Init.InternalBankNumber = FMC_SDRAM_INTERN_BANKS_NUM_4;
    sdram.Init.CASLatency = FMC_SDRAM_CAS_LATENCY_3;
    sdram.Init.WriteProtection = FMC_SDRAM_WRITE_PROTECTION_DISABLE;
    sdram.Init.SDClockPeriod = FMC_SDRAM_CLOCK_PERIOD_2;
    sdram.Init.ReadBurst = FMC_SDRAM_RBURST_DISABLE;
    sdram.Init.ReadPipeDelay = FMC_SDRAM_RPIPE_DELAY_1;
    FMC_SDRAM_TimingTypeDef t = {
        .LoadToActiveDelay = 2, .ExitSelfRefreshDelay = 7, .SelfRefreshTime = 4, .RowCycleDelay = 6,
        .WriteRecoveryTime = 2, .RPDelay = 2, .RCDDelay = 2 };
    if (HAL_SDRAM_Init(&sdram, &t) != HAL_OK) return false;

    FMC_SDRAM_CommandTypeDef c = { .CommandTarget = FMC_SDRAM_CMD_TARGET_BANK2, .AutoRefreshNumber = 1 };
    c.CommandMode = FMC_SDRAM_CMD_CLK_ENABLE;   HAL_SDRAM_SendCommand(&sdram, &c, 0xFFFF);
    HAL_Delay(1);
    c.CommandMode = FMC_SDRAM_CMD_PALL;         HAL_SDRAM_SendCommand(&sdram, &c, 0xFFFF);
    c.CommandMode = FMC_SDRAM_CMD_AUTOREFRESH_MODE; c.AutoRefreshNumber = 8;
    HAL_SDRAM_SendCommand(&sdram, &c, 0xFFFF);
    c.CommandMode = FMC_SDRAM_CMD_LOAD_MODE; c.AutoRefreshNumber = 1;
    c.ModeRegisterDefinition = 0x0230;          /* burst 1, sequential, CAS 3, single-location writes */
    HAL_SDRAM_SendCommand(&sdram, &c, 0xFFFF);
    HAL_SDRAM_ProgramRefreshRate(&sdram, 1667); /* 64 ms / 4096 rows = 15.6 us x 108 MHz - 20 */

    /* Quick check over all 8 MB (uncached, so it really tests the chip): catches address/data line
     * faults, and 16-bit halves exercise NBL0/1. */
    volatile uint32_t *m = (volatile uint32_t *)SDRAM_BASE;
    volatile uint16_t *h = (volatile uint16_t *)SDRAM_BASE;
    for (uint32_t i = 0; i < SDRAM_SIZE / 4; i += 1021) m[i] = i * 2654435761u;
    h[1] = 0xA55A;
    for (uint32_t i = 0; i < SDRAM_SIZE / 4; i += 1021) {
        uint32_t want = i ? i * 2654435761u : 0xA55A0000u;
        if (m[i] != want) {
            SEGGER_RTT_printf(0, "SDRAM check failed at +0x%x: %08x, wanted %08x\n", (unsigned)i * 4, (unsigned)m[i], (unsigned)want);
            return false;
        }
    }
    SEGGER_RTT_WriteString(0, "SDRAM ok (8 MB)\n");
    return true;
}

static bool ltdc_init(void)
{
    RCC_PeriphCLKInitTypeDef pclk = {0};
    pclk.PeriphClockSelection = RCC_PERIPHCLK_LTDC;
    pclk.PLLSAI.PLLSAIN = LCD_PLLSAIN;
    pclk.PLLSAI.PLLSAIR = LCD_PLLSAIR;
    pclk.PLLSAI.PLLSAIP = RCC_PLLSAIP_DIV2;
    pclk.PLLSAI.PLLSAIQ = 2;
    pclk.PLLSAIDivR = LCD_PLLSAIDIVR;
    if (HAL_RCCEx_PeriphCLKConfig(&pclk) != HAL_OK) return false;

    __HAL_RCC_LTDC_CLK_ENABLE();
    pins_init(board_ltdc_pins, board_ltdc_pin_groups);

    ltdc.Instance = LTDC;
    ltdc.Init.HSPolarity = LTDC_HSPOLARITY_AL;
    ltdc.Init.VSPolarity = LTDC_VSPOLARITY_AL;
    ltdc.Init.DEPolarity = LTDC_DEPOLARITY_AL;
    ltdc.Init.PCPolarity = LTDC_PCPOLARITY_IPC;
    ltdc.Init.HorizontalSync = LCD_HSYNC - 1;
    ltdc.Init.VerticalSync = LCD_VSYNC - 1;
    ltdc.Init.AccumulatedHBP = LCD_HSYNC + LCD_HBP - 1;
    ltdc.Init.AccumulatedVBP = LCD_VSYNC + LCD_VBP - 1;
    ltdc.Init.AccumulatedActiveW = LCD_HSYNC + LCD_HBP + LCD_W - 1;
    ltdc.Init.AccumulatedActiveH = LCD_VSYNC + LCD_VBP + LCD_H - 1;
    ltdc.Init.TotalWidth = LCD_HSYNC + LCD_HBP + LCD_W + LCD_HFP - 1;
    ltdc.Init.TotalHeigh = LCD_VSYNC + LCD_VBP + LCD_H + LCD_VFP - 1;
    ltdc.Init.Backcolor.Red = ltdc.Init.Backcolor.Green = ltdc.Init.Backcolor.Blue = 0;
    if (HAL_LTDC_Init(&ltdc) != HAL_OK) return false;

    LTDC_LayerCfgTypeDef l = {0};
    l.WindowX0 = 0; l.WindowX1 = LCD_W; l.WindowY0 = 0; l.WindowY1 = LCD_H;
    l.PixelFormat = LTDC_PIXEL_FORMAT_RGB565;
    l.FBStartAdress = (uint32_t)framebuffer;
    l.Alpha = 255; l.Alpha0 = 0;
    l.BlendingFactor1 = LTDC_BLENDING_FACTOR1_CA; l.BlendingFactor2 = LTDC_BLENDING_FACTOR2_CA;
    l.ImageWidth = LCD_W; l.ImageHeight = LCD_H;
    if (HAL_LTDC_ConfigLayer(&ltdc, &l, 0) != HAL_OK) return false;

    __HAL_RCC_GPIOA_CLK_ENABLE();
    if (LCD_BL_PORT) {
        GPIO_InitTypeDef io = { .Pin = LCD_BL_PIN, .Mode = GPIO_MODE_OUTPUT_PP, .Speed = GPIO_SPEED_FREQ_LOW };
        HAL_GPIO_Init(LCD_BL_PORT, &io);
        HAL_GPIO_WritePin(LCD_BL_PORT, LCD_BL_PIN, LCD_BL_LEVEL);
    }
    return true;
}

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
    if (!sdram_init()) { SEGGER_RTT_WriteString(0, "SDRAM init failed\n"); return NULL; }
    for (uint32_t i = 0; i < LCD_W * LCD_H; i++) framebuffer[i] = 0;
    if (!ltdc_init()) { SEGGER_RTT_WriteString(0, "LTDC init failed\n"); return NULL; }
#endif
    lv_display_t *d = lv_display_create(LCD_W, LCD_H);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, strip[0], strip[1], sizeof strip[0], LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    return d;
}
