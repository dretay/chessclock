/* The kit's platform (kit/kit_port.h), as little as it needs for a program that isn't an app. NOW: the time. */
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>
#include "kit.h"
#include "kit_port.h"
double kp_mono(void) { return kp_utc(); }
double kp_utc(void) { const char *n = getenv("NOW"); struct timeval t; gettimeofday(&t, NULL); return n ? atof(n) : (double)t.tv_sec; }
void kp_sleep(double s) { struct timespec t = { (time_t)s, 0 }; nanosleep(&t, NULL); }
const char *kp_zone(void) { return "America/New_York"; }
bool kp_zone_offset(const char *z, double utc, int *s) { return k_zone_offset(z, utc, s); }
int kp_utc_offset(double utc) { int s; return k_zone_offset(kp_zone(), utc, &s) ? s : 0; }
void kp_start(void) {} bool kp_rotated(void) { return false; } bool kp_touch(int *x, int *y) { return false; }
int kp_load(const char *n, void *b, int m) { return -1; } bool kp_save(const char *n, const void *b, int l) { return false; }
double kp_autosave(void) { return 600; } void kp_present(void) {} void kp_row(int y, int x, const uint32_t *p, int n) {}
int kp_page(const char *w) { return 0; } void kp_open_page(const char *w) {} void kp_set_utc(double u) {} void kp_set_zone(const char *z) {}
int kp_apps(kpapp *o, int m) { return 0; } const char *kp_current_app(void) { return ""; } bool kp_app_icon(const char *i, uint32_t *p) { return false; }
void kp_run_app(const char *i) {} void kp_backlight(int p) {} bool kp_has_backlight(void) { return false; }
bool kp_updates_page(kimg *s, void (*show)(void), uint32_t a, uint32_t at, bool open) { (void)s; (void)show; (void)a; (void)at; (void)open; return false; }
bool kp_has_room_light(void) { return false; } float kp_room_light(void) { return 0.0f / 0.0f; }

