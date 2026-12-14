/* A kids' app on the STM32F746 board (APP=antfarm, aquarium; APP=kids: several, the Apps page switching), or a countdown
 * app (APP=cruise...: src/countdown/): the board brought up, then the app's own loop, the same C the Mac's native build
 * runs (apps/APP/c/APP.c, apps/countdown/c/; on kit/). A kids' app has everything it needs in the firmware; a countdown
 * app waits for its scene pack. The app: the one
 * the file "app" names (the Apps page's choice, or the `app NAME` command), else the first. The log and the commands:
 * src/kids/port.c. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "stm32f7xx_hal.h"
#include "SEGGER_RTT.h"
#include "open746i_c.h"
#include "hw/hw_display.h"
#include "hw/hw_present.h"
#include "hw/hw_rtc.h"
#include "hw/hw_touch.h"
#include "kids_mem.h"
#include "kids_apps.h"
#include "store.h"

const kids_app_t *kids_app;
extern char __kids_apps_start[], __kids_apps_end[];      /* (the apps' variables, in SDRAM: ld/stm32f746ig.ld) */

static const kids_app_t *chosen(void)
{
    char id[32] = { 0 };
    const int n = store_load("app", id, sizeof id - 1);
    for (int i = 0; n > 0 && i < KIDS_NAPPS; i++) if (!strcmp(KIDS_APPS[i].id, id)) return &KIDS_APPS[i];
    return &KIDS_APPS[0];
}
static void clock_216mhz(void);
static void cycles_on(void) { CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->LAR = 0xC5ACCE55; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk; }

int main(void)
{
    SEGGER_RTT_Init();
    setvbuf(stdout, NULL, _IONBF, 0);
    SCB_EnableICache();
    SCB_EnableDCache();
    HAL_Init();
    clock_216mhz();
    cycles_on();
    kids_app = chosen();
    printf("\n%s-f746: %u MHz (%d app%s)\n", kids_app->id, (unsigned)(HAL_RCC_GetHCLKFreq() / 1000000), KIDS_NAPPS, KIDS_NAPPS > 1 ? "s" : "");

    if (!hw_sdram_init(HW_SDRAM_CACHED_FB_UNCACHED) || !hw_sdram_check(0, KIDS_HEAP_END - SDRAM_BASE)) { printf("SDRAM failed\n"); for (;;) {} }
    memset(__kids_apps_start, 0, (size_t)(__kids_apps_end - __kids_apps_start));   /* (the apps' variables: zero, as .bss) */
    memset((void *)KIDS_FB, 0, PANEL_W * PANEL_H * 2);
    if (!hw_ltdc_init((void *)KIDS_FB, LTDC_PIXEL_FORMAT_RGB565, 0, 0, PANEL_W, PANEL_H)) { printf("LTDC failed\n"); for (;;) {} }
    hw_touch_init();
    const bool kept = hw_rtc_init();
    if (!kept) {
        const hw_time_t r = { 2026, 12, 13, 17, 0, 0 }; hw_rtc_set(&r);
        printf("%s: the clock wasn't set: it starts at 2026-12-13 17:00 UTC (set it: now YYYY-MM-DD HH:MM, or Device settings)\n", kids_app->id);
    }
    { hw_time_t r; hw_rtc_get(&r); printf("%s: clock %04d-%02d-%02d %02d:%02d:%02d UTC%s\n", kids_app->id, r.y, r.mo, r.d, r.h, r.mi, r.s, kept ? " (kept)" : ""); }

    const uint32_t t0 = HAL_GetTick();
    printf("%s: starting\n", kids_app->id);
    kids_app->main();
    printf("%s: stopped after %u s\n", kids_app->id, (unsigned)((HAL_GetTick() - t0) / 1000));
    for (;;) {}
}

/* HSE 8 MHz -> PLL 432 MHz -> 216 MHz */
static void clock_216mhz(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = BOARD_HSE_HZ / 1000000;
    osc.PLL.PLLN = 432;
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLQ = 9;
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

void SysTick_Handler(void) { HAL_IncTick(); }

void HardFault_Handler(void)
{
    SEGGER_RTT_printf(0, "HardFault: CFSR %08x HFSR %08x MMFAR %08x BFAR %08x\n",
                      (unsigned)SCB->CFSR, (unsigned)SCB->HFSR, (unsigned)SCB->MMFAR, (unsigned)SCB->BFAR);
    for (;;) {}
}
