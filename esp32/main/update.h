/* Updates over WiFi (release.h), as the frame's (docs/system.md): looked for at night, or from the Updates page. The new
 * firmware goes to the other slot and is tried: it's kept once it has run a minute and reached the catalog; if it hasn't
 * in 10 minutes, or it stops before, the last one is back, and that version isn't tried again by itself. Then its pictures, if
 * they're other ones. Only one app's pictures are on the board: the chosen one's are fetched, after an update or when another
 * app's chosen, before it starts (main.c), however often the power goes. */
#pragma once
#include <stdbool.h>
#include "kit.h"

enum { UPD_IDLE, UPD_CHECKING, UPD_NEWEST, UPD_THERE, UPD_LOADING, UPD_RESTARTS, UPD_FAILED, UPD_TRYING, UPD_PICTURES };
typedef struct { int state, percent; char version[33], next[33], why[100]; } upd_status_t;   /* next: what's THERE */

void update_begin(bool automatic, const char *catalog_url);     /* "": the usual one */
void update_status(upd_status_t *s);
void update_check(void);
void update_install(void);                       /* what's THERE */
void update_auto(bool on);
bool update_is_auto(void);
bool update_unfinished(void);                    /* the chosen app's pictures (this firmware's) aren't in flash: they're being fetched */
const char *update_installed(void);              /* the app whose pictures are there, NULL: none, or every app's */
void update_restarting(void);                    /* someone chose to: not the new firmware's fault */

/* the pages (update_page.c) */
void update_page(kimg *screen, void (*show)(void), uint32_t accent, uint32_t accent_text);
void update_finish_page(kimg *screen, void (*show)(void));      /* until it's done: the board restarts */
