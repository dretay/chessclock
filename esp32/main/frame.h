/* The apps' frame (800x480 RGB565) on the panel (800x1280, mounted on its side: 1280x800), 1.6 times the size, with 16
 * black rows above and below. Only what changed is drawn, in tiles: 5x5 of the frame's pixels are exactly 8x8 of the
 * panel's. Nothing here is the ESP32's: host/ builds it on the Mac too, and checks it.
 *
 * Two pictures, so the app can draw the next frame while the last one is being scaled on the other core: frame_take
 * copies what changed into the second (the app's side, with no frame_draw running), frame_draw scales from that. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SCENE_W 800
#define SCENE_H 480
#define PANEL_W 800               /* as the panel scans it: upright */
#define PANEL_H 1280
#define FRAME_TOP 16              /* the black rows above the picture (and below) */

extern uint16_t *frame_px;        /* the app's frame: SCENE_W x SCENE_H */

void frame_init(uint16_t *px, uint16_t *copy);          /* SCENE_W * SCENE_H pixels each, zeroed */
void frame_mark(int y, int x0, int x1);                 /* row y changed, x0 to x1 inclusive (clipped) */
int frame_take(void);                                   /* what changed, ready for frame_draw: tiles (of 15360), 0: nothing */
/* What changed in the last frame_take and the one before (the panel has two buffers, shown in turn: this one missed the
   last) into fb, PANEL_W x PANEL_H; flip: the panel the other way up. The panel's rows it wrote: *y0 to *y1 (exclusive). */
void frame_draw(uint16_t *fb, bool flip, int *y0, int *y1);
const uint16_t *frame_shown(void);                      /* the frame as it was at the last frame_take */
void frame_redraw(void);                                /* all of it with the next frame_take */
void frame_touch(int px, int py, bool flip, int *x, int *y);     /* the panel's pixel, in the frame's */

/* Sharper than the frame, the countdown's scene (countdown_port.c): where a frame pixel is exactly the background's (bg,
   SCENE_W x SCENE_H) and isn't water (water, the same size, 0: not water; or NULL), its panel pixels are made brighter or
   darker by detail (DETAIL_W x DETAIL_H, 64: as they are). And with unlit (the background without the windows' light)
   and light (DETAIL_W x DETAIL_H, 64: as it is), the light (bg less unlit) is put where light says, the windows' glass,
   and the detail only on what's under it. */
#define DETAIL_W (SCENE_W * 8 / 5)
#define DETAIL_H (SCENE_H * 8 / 5)
typedef struct { const uint16_t *bg, *unlit; const uint8_t *water, *detail, *light; } frame_layers;
void frame_detail(const frame_layers *l);               /* NULL, or no bg or detail: none */
void frame_detail_now(frame_layers *l);                 /* (host.c's check) */
void frame_redraw_detail(int y0, int y1);               /* its rows y0 to y1 (exclusive) changed */
extern void (*frame_before)(void);                      /* called by frame_take, first */
extern bool frame_detail_off;                           /* (the log's "detail off": to compare) */
