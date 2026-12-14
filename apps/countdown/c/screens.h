/* The screens shown in turn with the countdown (an app's app.json "screens"; the runtime's screens.py): a C port of
 * parks/board.py (a park's ride waits), weather/screen.py (a place's forecast) and ships/screen.py (the Disney ships on
 * a map), drawn the same way (the engine's vfx_ui_*). Their data comes from the Python fetchers the app's service runs
 * (screens.sh): waits.json, weather.json, schedule.json in the app's data folder, else the app's *_example.json. */
#pragma once
#include <stdbool.h>
#include "countdown.h"

enum { SCREEN_WAITS, SCREEN_WEATHER, SCREEN_SHIPS };

typedef struct {
    int type;                            /* SCREEN_* */
    double secs;                         /* how long it shows */
    const kjson *spec;                   /* its entry in app.json (a weather screen's place) */
    int at;                              /* its place in app.json's list (the live controls' "show screen n") */
    const char *fetch;                   /* its fetcher (the runtime's, e.g. "parks/waits.py"), and how often (s) */
    int every;
} cd_screen;

/* app.json's screens, switched on in the settings (each's "enabled" setting not 0; "secs", or the setting it names),
   into list; how many */
int cd_screens(cd_screen *list, int max);
/* Show one for its seconds, or until a tap, a hold (Settings) or the fireworks show; false if it can't be shown */
bool cd_screen_run(const cd_screen *s);
