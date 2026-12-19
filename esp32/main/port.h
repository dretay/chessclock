/* port.c's, for the rest of the firmware */
#pragma once
#include <stdbool.h>
void port_clock_init(void);
void port_time_synced(void);               /* the clock was set from the network: the clock chip will be too */
double port_idle(void);                    /* seconds since the screen was touched */
void port_set_device(const char *key, const char *value);   /* in device.conf (from the app's task) */
bool port_app_wanted(const char *id);      /* the app's task changes to it soon; false: it isn't here */
void port_app_task(void);                  /* called by the app's task: the commands are read only in it */
