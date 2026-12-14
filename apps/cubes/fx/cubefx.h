/* cubefx: the puzzle's drawing (fx/cubefx.c), for the C app (c/cubes.c). */
#pragma once
#include <stdint.h>

int cfx_open(const char *fbdev);
void cfx_rotate(int on);
uint32_t *cfx_background(void);                     /* (800x480: what the puzzle is drawn over; the app draws its own parts into it) */
void cfx_region(int x0, int y0, int x1, int y1);
void cfx_view(float yaw, float pitch, float px_per_unit, int cx, int cy, float persp);
void cfx_highlight(int piece);
void cfx_clear(void);
void cfx_layers(float ax, float ay, float az, float c0, float c1);
int cfx_piece(float x, float y, float z);
int cfx_face(int i, int n, const float *xyz, uint32_t rgb, int sticker);
void cfx_turn(float ax, float ay, float az, float lo, float hi, float angle);
void cfx_turn_angle(float angle);
void cfx_commit(void);
void cfx_draw(void);
void cfx_hide(void);
void cfx_show(int x, int y, int w, int h);
