/* The room's light, from the camera (light.c). */
#pragma once
#include <stdbool.h>
float light_level(void);            /* in stops, higher brighter; NAN: none (no camera, not measured yet). Asking starts the
                                       camera, and keeps it measuring: not asked for 3 minutes, it stops */
void light_grid(void);             /* (the command `light grid`: the next picture, very coarsely, in the log) */
void light_report(void);            /* (the command `light`) */
