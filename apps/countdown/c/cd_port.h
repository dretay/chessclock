/* What the countdown needs from where it runs, beyond the kit's port (kit_port.h): the frame's Linux and the Mac
 * (cd_posix.c), or a microcontroller's (stm32/src/countdown/port.c, esp32/main/countdown_port.c). Paths are the app's files (app.json, its
 * scene's theme.json, the runtime's countdown.conf...); the app's own data goes through kp_load / kp_save. */
#pragma once
#include <stdbool.h>

char *cdp_read(const char *path, long *len);      /* a file, whole (a 0 after it; free() it); NULL if it isn't there */
bool cdp_exists(const char *path);                /* a file or a folder */
bool cdp_changed_at(const char *path, long long *ns);   /* when a file last changed (ns since 1970); false: no file */
bool cdp_screens(void);                           /* screens between countdowns: there's data for them (a fetcher) */
void cdp_fetch_plan(const char *lines);           /* the fetchers the screens need ("name every path" lines), for the
                                                     app's service (screens.sh) */
void cdp_band(const char *cue, const char *slot); /* a MagicBand+ cue (slot NULL: now, unless one's going; else a show's
                                                     cue, which stops the last) */
void cdp_band_preview(const char *cue);           /* one tried in Settings (NULL, "off": stop it) */
void cdp_clock_restore(void);                     /* the clock, after a power cut with no battery: the last time saved */
void cdp_clock_save(void);
void cdp_cpu_mhz(int mhz);                        /* the device's CPU_MHZ (0: as it is) */
void cdp_on_stop(void (*stop)(int));              /* called when asked to stop (SIGTERM: switching apps) */
const char *cdp_live_file(void);                  /* the Mac remote's live controls on the frame, or NULL */
