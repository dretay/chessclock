/* The screens' data (apps/countdown/c/fetch.c), fetched in a task of its own and kept in PSRAM for them to read. What's slow
 * to find out again (the ships' schedules) or changes hourly is in NVS too, through a power cut. */
#pragma once
#include <stdbool.h>
char *data_read(const char *name, long *len);     /* a copy, with a 0 after it, to free(); NULL: none yet */
bool data_have(const char *name);
void fetching_plan(const char *lines);            /* from cdp_fetch_plan: starts it, or changes what it fetches */
