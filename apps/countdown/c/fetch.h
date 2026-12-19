/* The screens' fetchers in C, for a microcontroller (no Python there, no screens.sh): the ride waits, the weather, the ships'
 * schedules, from the same places into the same files as parks/waits.py, weather/fetch.py and ships/fetch.py, which stay
 * the frame's and say what each file holds. The platform has the rest: kp_http_get (kit_port.h) and cdf_* below. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "kit.h"

/* What to fetch (cdp_fetch_plan's "name every path" lines), and the app: its app.json, its PARK setting ("" or NULL: the
   app's). Then call cdf_run in a thread of its own, over and over: it fetches what's due, and says for how many seconds
   there's nothing to do. Only while there's a network and the clock's right (TLS needs it). */
void cdf_plan(const char *lines, const kjson *app, const char *park);
double cdf_run(void);
/* one of them now: "waits", "weather", "ships". 0 fetched (*next: seconds until it should be again), 1 couldn't */
int cdf_fetch(const char *type, double *next);

/* the platform's: */
char *cdf_load(const char *name);                             /* a data file, with a 0 after it, to free(); NULL: none */
bool cdf_save(const char *name, const char *text, size_t len); /* replaces it, whole, for the screens to read */
void cdf_keep(void);                                          /* done for now: keep them through a power cut, if it can */
const void *cdf_sea(size_t *size);                            /* the app's map/sea.bin; NULL: none */
void cdf_pause(double secs);
