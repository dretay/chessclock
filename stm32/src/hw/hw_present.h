/* The app's frame (800x480 RGB565, in SDRAM) stretched onto the panel (1024x600 RGB565): only what changed, and
 * only once the panel's scan-out is clear of it. Shared by the cruise (src/cruise/) and the kids' apps (src/kids/).
 * Moved here unchanged from src/cruise/port.c. */
#pragma once
#include <stdint.h>

#define SCENE_W 800
#define SCENE_H 480
#define PANEL_W 1024          /* = LCD_W, LCD_H: the frame stretched to fill the panel */
#define PANEL_H 600

typedef struct {
    uint32_t wait_us, copy_us, rows, px, across_us, dma_wait_us;
    uint32_t tears, tear_y0, tear_y1, tear_us;   /* presents the scan overtook (it showed rows not yet copied): the last one's rows, time */
} present_stats_t;

void hw_present_span(int y, int x0, int x1);                /* row y changed from x0 to x1 inclusive */
/* What changed (hw_present_span) of src, onto the panel's buffer at panel; timings added into acc (may be NULL) */
void hw_present(const uint16_t *src, uint32_t panel, present_stats_t *acc);
