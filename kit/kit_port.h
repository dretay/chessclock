/*
 * What the kit needs from the platform it runs on: one file for each (kit/port_posix.c: Linux, the frame, and the
 * Mac's native build, for the preview and pictures; stm32/src/kids/port.c: the STM32F746 board; esp32/main/port.c: the
 * ESP32-P4 board).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void kp_start(void);                   /* before the app draws (on the frame: the boot splash stopped) */
bool kp_rotated(void);                 /* the screen upside down (device.conf's ROTATE): the app turns its picture,
                                          kp_touch its presses */
double kp_mono(void);                  /* seconds, monotonic */
double kp_utc(void);                   /* Unix time */
int kp_utc_offset(double utc);         /* seconds east of UTC at that time: local = utc + this */
const char *kp_zone(void);             /* the time zone's name ("America/New_York"), or "" */
bool kp_zone_offset(const char *zone, double utc, int *secs);   /* another zone's offset from UTC then (false: not known here) */
void kp_sleep(double secs);
bool kp_touch(int *x, int *y);         /* a finger down now: true and where (screen px) */
/* small files (settings, a saved farm), by name: bytes read (-1: none; a file longer than max: its first max bytes),
   and whether it saved */
int kp_load(const char *name, void *buf, int max);
bool kp_save(const char *name, const void *buf, int len);
double kp_autosave(void);              /* how often an app saves what it's doing, in seconds (flash wears out) */
/* what changed on the screen since the last time, onto the panel (on the Mac: nothing, the file's the screen) */
void kp_present(void);
/* a row of the screen changed: n pixels of row y from x (0xRRGGBB). The fx libraries call this when they're built
   for a platform without a framebuffer to map (antfx's AFX_PORT, aquafx's AQ_PORT): the board's port. */
void kp_row(int y, int x, const uint32_t *px, int n);
/* the pages Settings opens: "device" (Device settings) or "apps" (the app picker). K_PAGE_SYSTEM: the system's own
   (the frame's), started by kp_open_page (it stops this app); K_PAGE_KIT: the kit's (kit/system.c), in this app;
   K_PAGE_NONE: none here */
enum { K_PAGE_NONE, K_PAGE_SYSTEM, K_PAGE_KIT };
int kp_page(const char *which);
void kp_open_page(const char *which);
/* for the kit's pages: the clock set (Unix time) and the time zone ("America/New_York"); the device's apps (the
   first max of them: how many), the one running, an app's picture (240x144 0xRRGGBB into px: false, none) and
   starting one (this app stops: it doesn't return, or not for long) */
void kp_set_utc(double utc);
void kp_set_zone(const char *zone);
typedef struct { char id[24], name[40]; } kpapp;
int kp_apps(kpapp *out, int max);
const char *kp_current_app(void);
bool kp_app_icon(const char *id, uint32_t *px);
void kp_run_app(const char *id);
/* the backlight, 0..100 (where there's one) */
void kp_backlight(int percent);       /* (0: off, for fading the screen out) */
bool kp_has_backlight(void);           /* a light to set (false: a desktop; fade the picture instead) */
bool kp_has_room_light(void);          /* a way to measure the room's light (the ESP32 board's camera) */
float kp_room_light(void);             /* it, in stops (each twice the light; only relative); NAN: none yet. Asking is what
                                          keeps it measuring: not asked for a while, a camera is left off */

/* Only where an app is built with KIT_ASSETS (the ESP32-P4): its pictures aren't in the program but in the platform's
   own store, by name ("art/build", "earth/earth_day.rgb"). NULL: not there (and *size 0). */
const void *kp_asset(const char *name, size_t *size);      /* kept: the same pointer each time */
void *kp_asset_load(const char *name, size_t *size);       /* the caller's to free() */
/* Only where an app is built with KIT_NET (a platform with a network but no programs to run): url's body, with a 0 after
   it, the caller's to free(); NULL: it couldn't, and why in err. It waits: call it from a thread. */
char *kp_http_get(const char *url, const char *user_agent, size_t *len, char *err, int err_size);
