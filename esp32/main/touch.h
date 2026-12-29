/* The touch screen (GSL3680), read by a task of its own. */
#pragma once
#include <stdbool.h>
void touch_start(bool flip);
void touch_report(void);                 /* (the command `touch`) */
bool touch_raw(int *rx, int *ry);        /* a finger down: what the controller says, before the calibration */
bool touch_calibrated(void);
void touch_set_calibration(const float a[6]);     /* in use from now (NULL: none), not saved... */
void touch_save_calibration(void);                /* ...until this */
void touch_forget_calibration(void);              /* and from the flash: the next start calibrates again */
bool touch_read(int *x, int *y);          /* a finger down: where, in the frame's pixels */
