#pragma once
#include <stdint.h>

/* Leaf numbers are persistent indices in garden.json. */
enum { BF_LEAVES = 42, BF_FLOWERS = 12 };
enum { FLY, LEAVE, DRY, SIP, LAY, ROOST };
int bf_assets(const uint8_t *bytes, int n);
int bf_scene(uint32_t *dst, float day);
void bf_leaf(int i, float fraction, float up, float *x, float *y);
void bf_flower(int i, float *x, float *y);
void bf_egg(int leaf, float progress);
void bf_larva(int leaf, int kind, float grow, float pos, float time);
void bf_pupa(int leaf, int kind, float progress, float time);
void bf_adult(int kind, int state, float x, float y, float heading, float phase, float bank, float land, float dry,
              float seed);
void bf_glow(float x, float y, float amount);
void bf_air(float time);

typedef struct {
    float x, y, vx, vy, heading, phase, bank, land, air;
} Motion;
void bf_motion(Motion *m, int state, float seed, float tx, float ty, float dt, float push_x, float push_y);
