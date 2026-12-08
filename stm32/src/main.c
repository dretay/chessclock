/* Countdown on the STM32F746 (Waveshare Open746I-C): the experiment from the README.
 * Without WITH_DISPLAY it renders the flip clock into RAM only and logs the cost over RTT,
 * which needs no board pins. With WITH_DISPLAY it also drives SDRAM + LTDC (display.c). */
#include <stdbool.h>
#include "stm32f7xx_hal.h"
#include "SEGGER_RTT.h"
#include "lvgl.h"
#include "display.h"
#include "ui.h"
#include "open746i_c.h"

static void clock_216mhz(void);
static void cache_on(void);
/* The F7's DWT is locked until LAR is written; without it the enable is ignored unless a debugger did it. */
static void cycles_on(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->LAR = 0xC5ACCE55;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}
/* A J-Link attaching (log.sh, a halt) can clear TRCENA/CYCCNTENA: re-arm, and say the window is bad. */
static bool cycles_lost(void)
{
    if ((CoreDebug->DEMCR & CoreDebug_DEMCR_TRCENA_Msk) && (DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk)) return false;
    cycles_on();
    return true;
}

int main(void)
{
    SEGGER_RTT_Init();              /* the RTT block is NOLOAD: initialise it before anything logs */
    cache_on();
    HAL_Init();
    clock_216mhz();
    cycles_on();
    SEGGER_RTT_printf(0, "\ncountdown-f746: %u MHz, display %s, dma2d %s\n",
                      (unsigned)(HAL_RCC_GetHCLKFreq() / 1000000),
                      display_is_real() ? "LTDC" : "none (render only)", USE_DMA2D ? "on" : "off");

    lv_init();
    lv_tick_set_cb(HAL_GetTick);
    lv_display_t *disp = display_init();
    if (!disp) { SEGGER_RTT_WriteString(0, "display init failed\n"); for (;;) {} }
    ui_create(disp);

    uint32_t window_start = HAL_GetTick(), window_cyc = DWT->CYCCNT, busy = 0, worst = 0;
    bool window_bad = false;
    for (;;) {
        window_bad |= cycles_lost();
        uint32_t t0 = DWT->CYCCNT;
        ui_tick(HAL_GetTick());
        static uint32_t last_bg_poll;
        if (HAL_GetTick() - last_bg_poll > 500) { last_bg_poll = HAL_GetTick(); ui_poll_background(); }
        lv_timer_handler();
        uint32_t spent = DWT->CYCCNT - t0;
        busy += spent / 1000;                                   /* in k-cycles, so it can't overflow */
        if (spent > worst) worst = spent;

        uint32_t now = HAL_GetTick();
        if (now - window_start >= 2000) {
            display_stats_t s = display_take_stats();
            if (window_bad) SEGGER_RTT_WriteString(0, "(debugger attached: cycle counter was off, next line unreliable)\n");
            uint32_t ms = now - window_start, mhz = HAL_RCC_GetHCLKFreq() / 1000000;
            uint32_t busy_pct = busy * 100 / (ms * mhz);              /* k-cycles used / k-cycles available */
            SEGGER_RTT_printf(0, "frames %u.%u/s  busy %u%%  worst %u ms  px/frame %u  flush %u ms/s\n",
                              (unsigned)(s.frames * 10000 / ms / 10), (unsigned)(s.frames * 10000 / ms % 10),
                              (unsigned)busy_pct, (unsigned)(worst / (mhz * 1000)),
                              (unsigned)(s.frames ? s.pixels / s.frames : 0),
                              (unsigned)(s.flush_cycles / (mhz * 1000) * 1000 / ms));
            /* Cross-check: SysTick ms vs cycle-counter ms over the same window (should match). */
            SEGGER_RTT_printf(0, "  check: %u ms by tick, %u ms by cycles\n", (unsigned)ms,
                              (unsigned)((DWT->CYCCNT - window_cyc) / (mhz * 1000)));
            window_start = now; window_cyc = DWT->CYCCNT; busy = worst = 0; window_bad = false;
        }
    }
}

/* HSE 8 MHz (BOARD_HSE_HZ, from Waveshare's demo) -> PLL 432 MHz -> 216 MHz SYSCLK.
 * Over-drive is needed above 180 MHz. PLLM 8 leaves 1 MHz at the PLL inputs (PLLSAI too). */
static void clock_216mhz(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = BOARD_HSE_HZ / 1000000;               /* 1 MHz */
    osc.PLL.PLLN = 432;                                  /* 432 MHz */
    osc.PLL.PLLP = RCC_PLLP_DIV2;                        /* 216 MHz */
    osc.PLL.PLLQ = 9;                                    /* 48 MHz */
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) for (;;) {}
    if (HAL_PWREx_EnableOverDrive() != HAL_OK) for (;;) {}

    RCC_ClkInitTypeDef clk = {0};
    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV4;
    clk.APB2CLKDivider = RCC_HCLK_DIV2;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_7) != HAL_OK) for (;;) {}
}

static void cache_on(void)
{
    SCB_EnableICache();
    SCB_EnableDCache();
}

void SysTick_Handler(void) { HAL_IncTick(); }

void HardFault_Handler(void)
{
    SEGGER_RTT_printf(0, "HardFault: CFSR %08x HFSR %08x MMFAR %08x BFAR %08x\n",
                      (unsigned)SCB->CFSR, (unsigned)SCB->HFSR, (unsigned)SCB->MMFAR, (unsigned)SCB->BFAR);
    for (;;) {}
}
