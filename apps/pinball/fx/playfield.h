#ifndef PINBALL_PLAYFIELD_H
#define PINBALL_PLAYFIELD_H
#include <stdint.h>

enum { RAMP, SPINNER, TARGETS, GUIDE, PAD, BUMPER, SLING, ARROWS };

/* Opaque BGRX surfaces shared by the native and Pillow front ends. */
void pfx_cabinet(uint32_t *px, const float rails[10][4], uint32_t trim, uint32_t accent, int art);
void pfx_fixture(uint32_t *px, int stride, int kind, const float *shape, uint32_t paint, uint32_t glow, int letter);
void pfx_console(uint32_t *px, int stride, uint32_t trim, uint32_t accent, int hour, int minute, int letters, int balls,
                 int active);
#endif
