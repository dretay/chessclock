/* What the countdown (countdown.c) shares with its pages and screens (settings.c, screens.c). */
#pragma once
#include <stdbool.h>
#include "kit.h"

typedef struct {
    kconf *conf;                         /* the app's settings (countdown.conf with the device's) */
    const kjson *meta;                   /* app.json */
    const char *app_dir, *data_dir, *ui_dir, *theme_dir, *runtime_dir;
    bool sim;                            /* a preview (VACATION_SIM_CLOCK): no clock set, no Bluetooth, no Apps */
    double night;                        /* how much it's night now (0..1: the map's day or night imagery) */
    int trip_y, trip_m, trip_d;          /* the trip's day (the weather marks it) */
    double (*now)(void);                 /* the countdown's clock (a preview's steps a frame at a time) */
    void (*tick)(void);                  /* one step of waiting (the backlight; a preview's recorded frame) */
    /* the screen faded to `to` (0 black .. 256), frame(arg) each step keeping what's showing moving */
    void (*fade)(int to, void (*frame)(void *), void *arg);
    /* for a screen: 1 a tap let go (the next screen, or back to the countdown), 2 held for Settings, 3 the fireworks
       show (back to it), else 0 */
    int (*screen_touch)(double now);
    bool (*running)(void);               /* false once asked to stop (SIGTERM: switching apps): leave at once */
} cd_app;

extern cd_app cd;
