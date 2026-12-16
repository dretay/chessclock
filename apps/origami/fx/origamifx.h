#pragma once
#include <stdint.h>
int ofx_open(const char *fbdev);
void ofx_rotate(int on);
uint32_t *ofx_background(void);
void ofx_blit(int x, int y, int w, int h, const uint8_t *rgb, int to_screen);
void ofx_show(int x, int y, int w, int h);
int ofx_desk(uint32_t *dest, const uint8_t *art, int bytes);
int ofx_reverse(float x, float y, float nx, float ny, float nz);
void ofx_clear(void);
void ofx_camera(const float *bounds, float progress, int preview);
void ofx_sheet(int n, const float *xyz, const float *uv, uint32_t front, uint32_t back, int layer);
void ofx_poly(int n, const float *xyz, uint32_t ink);
void ofx_guide(float px, float py, float dx, float dy);
void ofx_finish(const char *id, float progress);
void ofx_draw(void);
void ofx_hide(void);
