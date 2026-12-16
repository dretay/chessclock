#pragma once
#include <stdint.h>
int bfx_init(const uint8_t *data, int size);
void bfx_scene(uint32_t *pixels, float day);
void bfx_site(uint32_t *pixels, float day, int kind, int bays, int floors, const int *walls, int roof, int sign,
              float rubble, float pit, float found);
void bfx_wind(float time);
void bfx_panel(int kind, int bay, int floor, int bays);
void bfx_crane(float x, float y, int type, float w, float h, int side, int kind);
void bfx_trucks(float x, float load, float wheel, float mx, float angle, float pour, float mw);
void bfx_digger(float x, const float *pose, float load, float wheel);
void bfx_reach(float *pose, float dx, float dy, int curl);
void bfx_worker(int i, float x, float target, float phase, float jump, float ground);
void bfx_dust(float x, float y, float t, float r);
