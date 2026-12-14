/* The apps in a kids' firmware (the table: kids_apps.c, which CMakeLists.txt writes; one app, or several with APP=kids),
 * and the one running: src/kids/kids_main.c picks it at start, from the file "app" (the Apps page: kp_run_app saves
 * it there and restarts the board) */
#pragma once
typedef struct { const char *id, *name; int (*main)(void); } kids_app_t;
extern const kids_app_t KIDS_APPS[];
extern const int KIDS_NAPPS;
extern const kids_app_t *kids_app;
