/* The apps in the firmware: the table is apps_table.c, which apps.cmake writes. One runs at a time: main.c picks it at
 * start, from the saved choice (the Apps page, or the command `app NAME`: kp_run_app saves it and restarts). */
#pragma once
typedef struct { const char *id, *name; int (*main)(void); } app_t;
extern const app_t APPS[];
extern const int NAPPS;
extern const app_t *app;                  /* the one running */
/* Set by an app that doesn't draw with the kit (a countdown): opens the kit's Device or Apps page over it ("device",
 * "apps"). NULL: the app's Settings, the kit's, open them by themselves. */
extern void (*app_open_page)(const char *which);
