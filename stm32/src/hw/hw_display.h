/* SDRAM + LTDC bring-up for the Open746I-C, shared by the LVGL clock (src/) and the kids' firmware (src/kids/). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum hw_sdram_cache {
    HW_SDRAM_UNCACHED,          /* all 8 MB uncached: simplest, the CPU rarely touches it (the LVGL clock) */
    HW_SDRAM_CACHED_FB_UNCACHED,/* write-back cached, but the last 1.25 MB (from +0x6C0000: the panel's buffer,
                                   which only the DMA2D writes) uncached (the cruise: the CPU works in SDRAM all the time) */
};

bool hw_sdram_init(enum hw_sdram_cache cache);
/* Pattern test of [offset, offset + len) of the SDRAM: destructive there, untouched elsewhere. */
bool hw_sdram_check(uint32_t offset, uint32_t len);
/* One LTDC layer: w x h at (x, y) on the panel, from fb; pixel_format is an LTDC_PIXEL_FORMAT_*. The rest of
 * the panel shows black. Turns the backlight on. */
bool hw_ltdc_init(const void *fb, uint32_t pixel_format, int x, int y, int w, int h);
/* The row of the layer's window being scanned out now: 0..h-1, or < 0 / >= h when the scan is above or below it
 * (blanking included). */
int hw_ltdc_scan_row(void);
