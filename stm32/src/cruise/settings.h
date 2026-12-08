/* The countdown's settings, kept in internal flash (CRUISE_SETTINGS), and the Settings pages that change them:
 * a C port of apps/system/vacation_settings.py's app pages (the trip's date; Fireworks; Theme) and of the
 * device's date and time (Device), drawn with the engine's vfx_ui_* from the pack's ui.bin.gz. Not here (no
 * WiFi, no MagicBand+, no other apps, a capacitive panel): WiFi, MagicBand+, Apps, touch calibration. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "pack.h"

enum { FW_RANDOM, FW_SHOW, FW_BOTH, FW_OFF };

typedef struct {
    uint32_t magic, size;
    int32_t trip_y, trip_m, trip_d;         /* TRIP_DATE */
    int32_t fw_mode, fw_every_min;          /* FIREWORKS_MODE, FIREWORKS_EVERY_MIN */
    int32_t show_h, show_m;                 /* FIREWORKS_SHOW_TIME */
    char theme[256];                        /* the theme's setting (MAP_SHIP, RIDES: names joined with |) */
    uint32_t sum;
} settings_t;

extern settings_t settings;

/* The saved settings, else the app's defaults (from the pack). */
void settings_load(const pack_countdown_t *defaults);
bool settings_save(void);

/* What the countdown's loop gives Settings to run with. */
typedef struct {
    const pack_countdown_t *countdown;      /* the app's labels */
    void (*present)(void);                  /* send what was drawn to the panel */
    bool (*touch)(int *x, int *y);          /* a finger down: where, in scene pixels (800x480) */
} settings_env_t;

/* Settings, until Save or Cancel (or a minute and a half untouched): true if saved. *demo: the Fireworks page's
 * "Demo show on exit". Today's date and time, if changed, are set on the clock when it saves. */
bool settings_run(const settings_env_t *env, bool *demo);
