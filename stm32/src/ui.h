#pragma once
#include <stdint.h>
#include "lvgl.h"

void ui_create(lv_display_t *disp);
void ui_tick(uint32_t now_ms);   /* call often: flips the cards whose digit changed */

/* A background loaded into SDRAM by tools/load_bg.sh (header + RGB565 pixels, see make_bg.py).
 * Call now and then: shows it behind the cards the first time a valid one appears. */
#define BG_ADDR 0xD0200000u
void ui_poll_background(void);
