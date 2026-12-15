#ifndef MARBLE_CABINET_H
#define MARBLE_CABINET_H
#include <stdint.h>

enum { P_RAIL, P_WALL, P_BUMP, P_BELL, P_BEND };
typedef struct {
    int kind;
    float a, b, c, d; /* endpoints of the rail or wall, x,y,r for a pin, or x,y,direction for a bend */
} Part;

/* An opaque cabinet (alpha == NULL), or a transparent sliding track.
   Coordinates in both cases are in screen space. */
void mfx_art(uint32_t *px, uint8_t *alpha, int w, int h, int top, const Part *parts, int n);

/* Track geometry, physics and the live machine. */
#define BEND_RADIUS 30.f
void mfx_seg(float x0, float y0, float x1, float y1, float th, float e);
int mfx_pin(float x, float y, float r, float e);
void mfx_lift(float x, float bot, float top, float v, float rel_x, float rel_y, float enter_x, float enter_y);
void mfx_lift_on(int on);
void mfx_marbles(int n);
void mfx_marble(int i, float x, float y, float r, uint32_t rgb, int state);
float mfx_get(int i, int what);
void mfx_step(float dt, int sub);
float mfx_test(float secs, float goal_y);
int mfx_laps(void);
void mfx_clear(void);

void mfx_bump(float x, float y, float r);
void mfx_bend(float x, float y, float dir);
void mfx_prime(void);
void mfx_chime(int pid);
void mfx_slide(float dx, int top);
void mfx_draw(double wall);
#endif
