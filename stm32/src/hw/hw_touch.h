/* The panel's capacitive touch (Waveshare 7inch (F): a Goodix GT911; GT811 and FT5x06 panels found too), on
 * bit-banged I2C: PD12 clock, PD13 data, PD11 reset, PD7 interrupt (as Waveshare's demo wires it). */
#pragma once
#include <stdbool.h>

/* Resets the controller and finds it; false (and a log line) if nothing answers. */
bool hw_touch_init(void);
/* The first touch now, in panel pixels (1024x600): true and x, y while a finger is down. ~0.5 ms; call it
 * at most every 10 ms or so (the controller updates at ~100 Hz). */
bool hw_touch_read(int *x, int *y);
