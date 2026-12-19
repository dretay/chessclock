/* The touch screen (GSL3680), read by a task of its own. */
#pragma once
#include <stdbool.h>
void touch_start(bool flip);
bool touch_read(int *x, int *y);          /* a finger down: where, in the frame's pixels */
