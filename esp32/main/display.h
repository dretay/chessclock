/* The panel: the app's frame (frame.h) onto it, on the second core, and the backlight. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { PANEL_OLD, PANEL_NEW } panel_t;      /* the two it came with (jd9365_init.h) */

bool display_init(panel_t panel, bool flip);
void display_present(void);                         /* what changed, to the panel: waits only if the last is still going */
uint32_t display_pictures(void);                    /* how many have been shown: the same, the same picture */
void display_backlight(int percent);                /* 0..100 (dark until the first picture's up) */
int display_backlight_now(void);                     /* what it was set to */
typedef struct { uint32_t shown, tiles, draw_us, late; } display_stats_t;
void display_stats(display_stats_t *s);             /* since the last call; late: waits for the panel given up */
