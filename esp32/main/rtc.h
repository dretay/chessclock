/* The board's clock chip (RX8025T), in UTC: it goes on with the power off if there's a CR1220 in the holder. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
bool rtc_get(int64_t *utc);                /* false: no chip, or it lost its power since it was set */
bool rtc_set(int64_t utc);
