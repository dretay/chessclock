/* Touches and live controls from elsewhere: the web remote and the Mac's previewer, over web.c. Nothing here is the
 * ESP32's (checked by tools/check.sh). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
void remote_begin(void);
bool remote_lines(char *text, double now);          /* "down X Y", "move X Y", "up X Y", a line each; false: none were right */
bool remote_touch(int *x, int *y, double now);      /* a finger down, from there? */
/* the countdown's live controls (live.json: apps/countdown/c/countdown.c, live_controls) */
#define LIVE_FILE "/live.json"
bool live_set(const char *json, size_t n, double utc);
char *live_read(long *len);                         /* a copy, to free(); NULL: none yet */
bool live_changed(long long *ns);
