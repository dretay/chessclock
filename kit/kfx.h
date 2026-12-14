/*
 * kidfx (apps/NAME/fx/kidfx.c: the per-frame drawing the kids' apps share), for their C versions: what appkit.KFx
 * is to the Python ones. The app's fx/kidfx.c is compiled in with it (KFX_PORT on a microcontroller).
 *
 * The background is a picture the app draws into (kfx_screen: a view of kfx_background()); the things that move are
 * listed again every frame (kfx_clear, kfx_group, shapes, kfx_frame), back to front.
 */
#pragma once
#include <stdlib.h>
#include <string.h>
#include "kit.h"

int kfx_open(const char *fbdev);
void kfx_rotate(int on);
uint32_t *kfx_background(void);
void kfx_show(int x, int y, int w, int h);              /* part of the background to the screen at once (w <= 0: all) */
void kfx_dirty(int x, int y, int w, int h);             /* ... with the next frame */
void kfx_forget(void);
void kfx_light(int l);
void kfx_night(uint32_t rgb);
void kfx_shade(int k);
void kfx_alpha(int a);
void kfx_clear(void);
void kfx_group(void);
void kfx_ell(float cx, float cy, float a, float b, float ang, uint32_t rgb);
void kfx_line(float x0, float y0, float x1, float y1, float w, uint32_t rgb);
void kfx_ring(float cx, float cy, float r, float w, uint32_t rgb);
void kfx_poly(const float *xy, int n, uint32_t rgb);
int kfx_sprite(int id, int w, int h, const uint8_t *rgba);
int kfx_sprite_own(int id, int w, int h, uint32_t *px, uint8_t *a);   /* (taken as they are: the sprite's now; NULL: none) */
void kfx_spr(int id, float x, float y, int flip);
void kfx_custom(int kind, float x0, float y0, float x1, float y1, float a, float b, float c, float d);
void kfx_frame(void);

static inline kimg kfx_screen(void) { return k_view(kfx_background(), KIT_W, KIT_H, KIT_W); }
static inline void kfx_dot(float x, float y, float r, uint32_t rgb) { kfx_ell(x, y, r, r, 0, rgb); }
/* KFx.light: the scene's light k (0..1), and what the dark goes towards */
static inline void kfx_light_k(float k, uint32_t night)
{
    kfx_light((int)(256 * (k < 0 ? 0 : k > 1 ? 1 : k))); kfx_night(night);
}
/* KFx.blit: a picture into the background at x, y, to the screen with the next frame */
static inline void kfx_put(const kimg *im, int x, int y)
{
    kimg s = kfx_screen();
    k_paste(&s, im, x, y);
    kfx_dirty(x, y, im->w, im->h);
}
/* KFx.sprite: a picture with its mask (im->a: alpha) as sprite id */
static inline void kfx_sprite_img(int id, const kimg *im)
{
    uint8_t *rgba = malloc((size_t)im->w * (size_t)im->h * 4);
    if (!rgba) return;
    for (int y = 0; y < im->h; y++) for (int x = 0; x < im->w; x++) {
        uint32_t p = im->px[(size_t)y * im->stride + x]; uint8_t *d = rgba + ((size_t)y * im->w + x) * 4;
        d[0] = (uint8_t)(p >> 16); d[1] = (uint8_t)(p >> 8); d[2] = (uint8_t)p; d[3] = im->a ? im->a[(size_t)y * im->stride + x] : 255;
    }
    kfx_sprite(id, im->w, im->h, rgba);
    free(rgba);
}
/* a layer (as k_new_layer makes it) as sprite id, without copying it: it's the sprite's now (im emptied) */
static inline void kfx_sprite_take(int id, kimg *im)
{
    if (im->px && im->stride == im->w) kfx_sprite_own(id, im->w, im->h, im->px, im->a);
    else { kfx_sprite_img(id, im); k_free(im); }
    im->px = NULL; im->a = NULL;
}
/* sprite id gone (its memory back) */
static inline void kfx_sprite_free(int id) { kfx_sprite_own(id, 0, 0, NULL, NULL); }
