/* Wacky Machine artwork, implemented in this app's kidfx.c translation unit. */
#ifndef WACKY_WORKSHOP_H
#define WACKY_WORKSHOP_H

#include <stdint.h>

void wk_wall(uint32_t *px);
void wk_finish(uint32_t *px, uint8_t *alpha, int w, int h, int x0, int y0, int chute);
void wk_seconds(double wall);
void wk_water(float x0, float x1, float level, float bottom, double now);
void wk_hammer(float x, float y, float hx, float hy);
void wk_switch(float x, float y, float tilt);
void wk_hand(float x, float y, float opening);
void wk_bulb(float level);
void wk_pail(float x, float y, float gate, float gy, float beam, float travel, int d);
void wk_axle(float x, float y, float r);
void wk_domino(float x, float y, int dir, float angle, int number, uint32_t color);
void wk_car(float x, float y, int d, float spin, uint32_t paint);
void wk_wheel(float x, float y, float angle);

#endif
