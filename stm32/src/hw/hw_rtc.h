/* The STM32's own clock (RTC) on the board's 32.768 kHz crystal: date and time of day, local time (no zones).
 * It keeps going through a reset; through a power cut only with a battery on VBAT. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { int y, mo, d, h, mi, s; } hw_time_t;

/* Starts it if it isn't running: true if it was (the time is good), false if it started from nothing. */
bool hw_rtc_init(void);
void hw_rtc_get(hw_time_t *t);
void hw_rtc_set(const hw_time_t *t);
