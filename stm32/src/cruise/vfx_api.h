/* The drawing engine's API (apps/system/fx/vacfx.c), as vacation.py calls it through ctypes. */
#pragma once
#include <stddef.h>
#include <stdint.h>

int vfx_open(const char *fbdev, const char *theme);
void vfx_scene(int hz, int s1x, int s1y, int s2x, int s2y, int smoke_scale_q8, int fw_scale_q8, int bx, int by, int sx, int sy,
               int ccx, int ctop, int cgap, int lgap);
void vfx_water(int strength_q8, int speed_q8);
void vfx_light(int wday, int wdusk, int wnight, int lights, int night, int dusk);
void vfx_lights_rate(int per_minute);
void vfx_lights_on(int permille);
void vfx_twinkle_program(const int *ids, int n, int step_ms);
void vfx_ambient(int mx, int my, int scale_q8, int n, const int *xy);
void vfx_effects(int mask);
void vfx_demo(int what);
void vfx_cards_scale(int q8);
void vfx_cards_scale3(int q8);
void vfx_dolphins(int x, int y, int dir);
void vfx_smoke_behind(int n, const int *boxes);
void vfx_fireflies(int n, const int *xyr, int amount_q8);
void vfx_mist(int x0, int y0, int x1, int y1, int amount_q8, int mode);
void vfx_foam(int n, const int *xyr, int amount_q8, int flow);
void vfx_smoke(int n, const int *xy, int scale_q8, int wind_q8, int rate, int density_q8);
void vfx_days(int d, int flip, int t_ms);
void vfx_clock(int hh, int mm, int flip, int t_ms);
void vfx_banner(int on);
void vfx_fireworks(int rockets);
void vfx_fireworks_gap(int n, int gap_min, int gap_max);
void vfx_fireworks_palette(int n, int gap_min, int gap_max, const uint32_t *colors, int count);
int vfx_fireworks_active(void);
int vfx_frame(int t_ms);
void vfx_dither(int on);
const char *vfx_stats(void);
int vfx_particles(void);

void *vfx_mcu_find(const char *name, size_t *len);

/* press and hold: the bar under the cards (0 none .. 256 full) */
void vfx_hold(int level);

/* Settings pages (vacfx.c vfx_ui_*): drawn into the engine's frame, sent with vfx_ui_flush */
int vfx_ui_open_scene(const char *ui_dir);
void vfx_ui_close(void);
int vfx_ui_find(const char *name);
int vfx_ui_metric(int id, int what);
void vfx_ui_bg(int x0, int y0, int x1, int y1, int shade);
void vfx_ui_round(int x0, int y0, int x1, int y1, int r, int rgb, int alpha, int line_rgb, int line_alpha);
void vfx_ui_text(int id, int pen_x, int base_y, int rgb, int alpha);
void vfx_ui_flush(void);
void vfx_redraw(void);
