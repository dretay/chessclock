#pragma once
#include <stdint.h>
int tree_scene(uint32_t *dst, const uint8_t *plate, int bytes, int species, uint32_t seed, float age, float daylight,
               float hour);
void tree_air(float seconds, const float *clouds, int rain);
void tree_worm(float x, float y, float phase, float direction);
void tree_bee(float x, float y, float phase);
void tree_drop(int species, float x, float y, int grounded);
