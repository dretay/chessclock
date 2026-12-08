#pragma once
#include <stdint.h>
#include "lvgl.h"

void ui_create(lv_display_t *disp);
void ui_tick(uint32_t now_ms);   /* call often: flips the cards whose digit changed */
