#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "lvgl.h"

typedef struct {
    uint32_t frames;        /* completed renders (last flush of a refresh) */
    uint32_t pixels;        /* pixels flushed */
    uint32_t flush_cycles;  /* CPU cycles spent in flush (copying to the frame buffer) */
} display_stats_t;

lv_display_t *display_init(void);   /* NULL on failure */
bool display_is_real(void);         /* false: render-only build, nothing reaches a panel */
display_stats_t display_take_stats(void);
