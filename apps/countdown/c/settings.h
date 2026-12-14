/* The countdown's Settings (press and hold the picture): a C port of apps/system/vacation_settings.py's app pages,
 * drawn the same way (the engine's vfx_ui_*, over the scene, from the system package's ui/ui.bin.gz).
 *
 *   the trip's date (the app's label: "Sail date", "Park day"), and Fireworks ›, Theme ›, Device ›, Apps ›
 *   Fireworks: when (random, a nightly show, both, off), how often the random ones go up, the show's time; a demo
 *   show on closing; MagicBand+ ›: the bands' effects for the show's opening and finale
 *   Theme: the app's first setting (app.json "settings": the cruise's ship to follow, the castle's rides)
 *
 * Device › and Apps ›: the frame's own pages (the system package's, kp_open_page: they stop this app); where the
 * kit runs its own (kp_page K_PAGE_KIT: a microcontroller, the Mac's APP_PAGES=kit), Device › is a page here: today's
 * date and time, set on the clock on Save. */
#pragma once
#include <stdbool.h>
#include "countdown.h"

enum { CD_CANCEL, CD_SAVED, CD_LEFT };   /* CD_LEFT: another page took over (the frame's Device or Apps) */

/* Settings, until Save or Cancel (or a minute and a half untouched). *demo: "Demo show on exit" (saved or not). */
int cd_settings(bool *demo);
