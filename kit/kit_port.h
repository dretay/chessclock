/*
 * What the kit needs from the platform it runs on: one file for each (kit/port_posix.c: Linux, the frame, and the
 * Mac's native build, for the preview and pictures; stm32/src/kids/port.c: the STM32F746 board).
 */
#pragma once
#include <stdbool.h>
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
/* small files (settings, a saved farm), by name: bytes read (-1: none), and whether it saved */
int kp_load(const char *name, void *buf, int max);
bool kp_save(const char *name, const void *buf, int len);
double kp_autosave(void);              /* how often an app saves what it's doing, in seconds (flash wears out) */
/* what changed on the screen since the last time, onto the panel (on the Mac: nothing, the file's the screen) */
void kp_present(void);
/* a row of the screen changed: n pixels of row y from x (0xRRGGBB). The fx libraries call this when they're built
   for a platform without a framebuffer to map (antfx's AFX_PORT, aquafx's AQ_PORT): the board's port. */
void kp_row(int y, int x, const uint32_t *px, int n);
/* the system's own pages, from Settings: "device" (Device settings) or "apps" (the app picker). Whether there's
   one here; and starting it (it stops this app, as on the frame) */
bool kp_has_page(const char *which);
void kp_open_page(const char *which);
/* the backlight, 0..100 (where there's one) */
void kp_backlight(int percent);
