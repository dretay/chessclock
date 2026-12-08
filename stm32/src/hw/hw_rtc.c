#include "hw_rtc.h"
#include "stm32f7xx_hal.h"
#include "SEGGER_RTT.h"

#define MAGIC 0xC10C2026u              /* in backup register 0 once the time has been set */
static RTC_HandleTypeDef rtc = { .Instance = RTC };

bool hw_rtc_init(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_PWR_EnableBkUpAccess();
    rtc.Init.HourFormat = RTC_HOURFORMAT_24;
    rtc.Init.AsynchPrediv = 127;       /* 32768 / 128 / 256 = 1 Hz */
    rtc.Init.SynchPrediv = 255;
    rtc.Init.OutPut = RTC_OUTPUT_DISABLE;
    if ((RCC->BDCR & RCC_BDCR_RTCEN) && HAL_RTCEx_BKUPRead(&rtc, RTC_BKP_DR0) == MAGIC) {
        rtc.State = HAL_RTC_STATE_READY;  /* (running: leave it be) */
        return true;
    }
    RCC_OscInitTypeDef osc = { .OscillatorType = RCC_OSCILLATORTYPE_LSE, .LSEState = RCC_LSE_ON, .PLL.PLLState = RCC_PLL_NONE };
    RCC_PeriphCLKInitTypeDef pclk = { .PeriphClockSelection = RCC_PERIPHCLK_RTC, .RTCClockSelection = RCC_RTCCLKSOURCE_LSE };
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
        SEGGER_RTT_printf(0, "clock: the 32 kHz crystal won't start: running on the rough internal one\n");
        osc.OscillatorType = RCC_OSCILLATORTYPE_LSI; osc.LSEState = RCC_LSE_OFF; osc.LSIState = RCC_LSI_ON;
        HAL_RCC_OscConfig(&osc);
        pclk.RTCClockSelection = RCC_RTCCLKSOURCE_LSI;
        rtc.Init.AsynchPrediv = 127; rtc.Init.SynchPrediv = 249;    /* (LSI ~32 kHz) */
    }
    HAL_RCCEx_PeriphCLKConfig(&pclk);
    __HAL_RCC_RTC_ENABLE();
    HAL_RTC_Init(&rtc);
    return false;
}

void hw_rtc_get(hw_time_t *t)
{
    RTC_TimeTypeDef tm; RTC_DateTypeDef dt;
    HAL_RTC_GetTime(&rtc, &tm, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&rtc, &dt, RTC_FORMAT_BIN);       /* (after the time: that unlocks the pair) */
    *t = (hw_time_t){ 2000 + dt.Year, dt.Month, dt.Date, tm.Hours, tm.Minutes, tm.Seconds };
}

void hw_rtc_set(const hw_time_t *t)
{
    RTC_TimeTypeDef tm = { .Hours = (uint8_t)t->h, .Minutes = (uint8_t)t->mi, .Seconds = (uint8_t)t->s };
    RTC_DateTypeDef dt = { .WeekDay = RTC_WEEKDAY_MONDAY, .Month = (uint8_t)t->mo, .Date = (uint8_t)t->d, .Year = (uint8_t)(t->y - 2000) };
    HAL_RTC_SetTime(&rtc, &tm, RTC_FORMAT_BIN);
    HAL_RTC_SetDate(&rtc, &dt, RTC_FORMAT_BIN);
    HAL_RTCEx_BKUPWrite(&rtc, RTC_BKP_DR0, MAGIC);
}
