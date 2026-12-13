/*
 * What the kit needs from the platform it runs on: one file for each (kit/port_posix.c: the Mac's native
 * build, for the preview and pictures; stm32/src/kids/port.c: the STM32F746 board).
 */
#pragma once
#include <stdbool.h>

double kp_mono(void);                  /* seconds, monotonic */
double kp_utc(void);                   /* Unix time */
int kp_utc_offset(double utc);         /* seconds east of UTC at that time: local = utc + this */
const char *kp_zone(void);             /* the time zone's name ("America/New_York"), or "" */
void kp_sleep(double secs);
bool kp_touch(int *x, int *y);         /* a finger down now: true and where (screen px) */
/* small files (settings, a saved farm), by name: bytes read (-1: none), and whether it saved */
int kp_load(const char *name, void *buf, int max);
bool kp_save(const char *name, const void *buf, int len);
double kp_autosave(void);              /* how often an app saves what it's doing, in seconds (flash wears out) */
/* what changed on the screen since the last time, onto the panel (on the Mac: nothing, the file's the screen) */
void kp_present(void);
/* the backlight, 0..100 (where there's one) */
void kp_backlight(int percent);
