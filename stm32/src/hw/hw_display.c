#include "hw_display.h"
#include "open746i_c.h"
#include "stm32f7xx_hal.h"
#include "SEGGER_RTT.h"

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

static void mpu_region_sub(uint8_t number, uint32_t base, uint8_t size, uint8_t tex, uint8_t cacheable, uint8_t bufferable,
                           uint8_t subregions_off)
{
    MPU_Region_InitTypeDef r = {0};
    r.Enable = MPU_REGION_ENABLE;
    r.Number = number;
    r.BaseAddress = base;
    r.Size = size;
    r.AccessPermission = MPU_REGION_FULL_ACCESS;
    r.TypeExtField = tex;
    r.IsCacheable = cacheable;
    r.IsBufferable = bufferable;
    r.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    r.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    r.SubRegionDisable = subregions_off;
    HAL_MPU_ConfigRegion(&r);
}
#define mpu_region(n, base, size, tex, c, b) mpu_region_sub(n, base, size, tex, c, b, 0)

static void sdram_mpu(enum hw_sdram_cache cache)
{
    HAL_MPU_Disable();
    if (cache == HW_SDRAM_UNCACHED) {
        mpu_region(MPU_REGION_NUMBER0, SDRAM_BASE, MPU_REGION_SIZE_8MB, MPU_TEX_LEVEL1, MPU_ACCESS_NOT_CACHEABLE, MPU_ACCESS_NOT_BUFFERABLE);
    } else {
        /* write-back, write-allocate (TEX 1, C, B); the higher-numbered region wins where they overlap */
        mpu_region(MPU_REGION_NUMBER0, SDRAM_BASE, MPU_REGION_SIZE_8MB, MPU_TEX_LEVEL1, MPU_ACCESS_CACHEABLE, MPU_ACCESS_BUFFERABLE);
        /* normal memory, uncached (TEX 1, not C, not B): the last 1.25 MB, as the last 2 MB less its first three
           256 KB subregions */
        mpu_region_sub(MPU_REGION_NUMBER1, SDRAM_BASE + SDRAM_SIZE - 0x200000, MPU_REGION_SIZE_2MB, MPU_TEX_LEVEL1,
                       MPU_ACCESS_NOT_CACHEABLE, MPU_ACCESS_NOT_BUFFERABLE, 0x07);
    }
    /* the FMC's unused banks, no access (strongly ordered, so never read speculatively): 0x60000000-0x7FFFFFFF (NOR/SRAM,
       NAND) and 0xC0000000 (SDRAM bank 1; ours is bank 2). By default they're normal memory, and the M7 reads ahead
       into them now and then on a stray address; the FMC then waits out bank 1's slow reset timings, the LTDC gets no
       SDRAM meanwhile, and its FIFO runs dry: a line of the screen torn (ST's AN4861, "special recommendations for
       Cortex-M7") */
    MPU_Region_InitTypeDef r = { .Enable = MPU_REGION_ENABLE, .Number = MPU_REGION_NUMBER2, .BaseAddress = 0x60000000u,
                                 .Size = MPU_REGION_SIZE_512MB, .AccessPermission = MPU_REGION_NO_ACCESS, .TypeExtField = MPU_TEX_LEVEL0,
                                 .IsCacheable = MPU_ACCESS_NOT_CACHEABLE, .IsBufferable = MPU_ACCESS_NOT_BUFFERABLE,
                                 .IsShareable = MPU_ACCESS_SHAREABLE, .DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE };
    HAL_MPU_ConfigRegion(&r);
    r.Number = MPU_REGION_NUMBER3; r.BaseAddress = 0xC0000000u; r.Size = MPU_REGION_SIZE_256MB;
    HAL_MPU_ConfigRegion(&r);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

/* IS42S16400J on bank 2 at HCLK/2 = 108 MHz (9.26 ns), CAS latency 3; settings as the demo's fmc.c. */
bool hw_sdram_init(enum hw_sdram_cache cache)
{
    sdram_mpu(cache);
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
    sdram.Init.ReadBurst = FMC_SDRAM_RBURST_ENABLE;      /* (the demo had it off: on, the DMA2D and LTDC read rows in bursts) */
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
    return true;
}

/* Catches address/data line faults; 16-bit halves exercise NBL0/1. Goes round the cache, so it tests the chip. */
bool hw_sdram_check(uint32_t offset, uint32_t len)
{
    volatile uint32_t *m = (volatile uint32_t *)(SDRAM_BASE + offset);
    volatile uint16_t *h = (volatile uint16_t *)m;
    const uint32_t n = len / 4;
    SCB_CleanInvalidateDCache();
    for (uint32_t i = 0; i < n; i += 1021) m[i] = i * 2654435761u;
    h[1] = 0xA55A;
    SCB_CleanInvalidateDCache();
    for (uint32_t i = 0; i < n; i += 1021) {
        uint32_t want = i ? i * 2654435761u : 0xA55A0000u;
        if (m[i] != want) {
            SEGGER_RTT_printf(0, "SDRAM check failed at +0x%x: %08x, wanted %08x\n",
                              (unsigned)(offset + i * 4), (unsigned)m[i], (unsigned)want);
            return false;
        }
    }
    SEGGER_RTT_printf(0, "SDRAM ok (%u KB checked)\n", (unsigned)(len / 1024));
    return true;
}

static int window_y;
int hw_ltdc_scan_row(void) { return (int)(LTDC->CPSR & LTDC_CPSR_CYPOS) - (LCD_VSYNC + LCD_VBP) - window_y; }

bool hw_ltdc_init(const void *fb, uint32_t pixel_format, int x, int y, int w, int h)
{
    window_y = y;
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

    /* Window coordinates are on the active area; the pixels' own alpha is ignored (constant-alpha blending),
     * so an XRGB frame (alpha byte 0) shows as it is. */
    LTDC_LayerCfgTypeDef l = {0};
    l.WindowX0 = x; l.WindowX1 = x + w; l.WindowY0 = y; l.WindowY1 = y + h;
    l.PixelFormat = pixel_format;
    l.FBStartAdress = (uint32_t)fb;
    l.Alpha = 255; l.Alpha0 = 0;
    l.BlendingFactor1 = LTDC_BLENDING_FACTOR1_CA; l.BlendingFactor2 = LTDC_BLENDING_FACTOR2_CA;
    l.ImageWidth = w; l.ImageHeight = h;
    if (HAL_LTDC_ConfigLayer(&ltdc, &l, 0) != HAL_OK) return false;

    __HAL_RCC_GPIOA_CLK_ENABLE();
    if (LCD_BL_PORT) {
        GPIO_InitTypeDef io = { .Pin = LCD_BL_PIN, .Mode = GPIO_MODE_OUTPUT_PP, .Speed = GPIO_SPEED_FREQ_LOW };
        HAL_GPIO_Init(LCD_BL_PORT, &io);
        HAL_GPIO_WritePin(LCD_BL_PORT, LCD_BL_PIN, LCD_BL_LEVEL);
    }
    return true;
}
