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
extern void (*frame_wait)(void);                        /* (display.c) till frame_draw isn't running; NULL: it never is */
extern bool frame_detail_off;                           /* (the log's "detail off": to compare) */

/* Pages at the panel's own size, shown instead of the frame (from the next frame_take, which copies what changed for
   frame_draw: the app draws on meanwhile). Two kinds:
   - the kit's (k_fine, kit.h): a picture DETAIL_W x DETAIL_H (0xRRGGBB), all of it each time it's shown, till the app
     shows a frame of its own;
   - the countdown's Settings and screens (fine_ui.c): RGB565, the same size, what changed marked, till released. */
void frame_fine_pages(void);                            /* (at the start) k_fine and k_fine_show these */
void frame_fine_present(void);                          /* the port's kp_present: first */
uint16_t *frame_fine_hold(void);                        /* the countdown's: its picture (zeroed); NULL: no memory. frame_draw
                                                           reads it as it is: frame_wait before changing it */
void frame_fine_mark(int x0, int y0, int x1, int y1);   /* ... these of its pixels changed (exclusive) */
void frame_fine_release(void);                          /* ... the frame again */
const uint16_t *frame_fine_shown(void);                 /* (host.c's check) the page as at the last frame_take; NULL: none */

/* Sharper flip cards: the engine's, drawn again from pictures at the panel's size, while the countdown is what's shown
   (not under a Settings page or between countdowns: NULL then). ops: vfx_card_op's (vacfx.h), in order; lo: the engine's halves (premultiplied RGBA, lw x lh), hi: the same at hw x hh (lw and lh times 1.6, rounded).
   Where the engine's card lets the scene through (its edges; at night, a little of all of it), so does this. */
typedef struct { uint8_t img, flap, from_bottom; int16_t x, y, hh; uint16_t level; } frame_card_op;
typedef struct {
    int n; frame_card_op op[12];
    const uint8_t *lo[20], *hi[20]; int lw, lh, hw, hh;
} frame_cards_t;
void frame_cards(const frame_cards_t *c);               /* (from frame_before) NULL: none */
extern bool frame_cards_off;                            /* (the log's "cards off") */
bool frame_card_valid(int x, int y);                    /* (host.c's check) the cards are drawn again there */
int frame_card_at(bool hi, int x, int y, int c[3]);     /* (and) the cards there: how much is card, its colour */
static inline int frame_div255(int x) { return (x + 128 + ((x + 128) >> 8)) >> 8; }     /* x / 255, rounded (x < 65536) */
/* a card's pixel's background, of one channel: q (the frame's, 8 bits) less lc (the engine's card there), as much as
   the engine's card (la of 255) let through, now ha's; or if that's too little to go by, s (the frame, scaled) */
static inline int frame_card_bg(int q, int lc, int la, int ha, int s)
{
    static const uint16_t inv[256] = {
#define I4(n) 65535 / ((n) ? (n) : 1), 65535 / ((n) + 1), 65535 / ((n) + 2), 65535 / ((n) + 3)
#define I16(n) I4(n), I4((n) + 4), I4((n) + 8), I4((n) + 12)
        I16(0), I16(16), I16(32), I16(48), I16(64), I16(80), I16(96), I16(112), I16(128), I16(144), I16(160), I16(176), I16(192), I16(208), I16(224), I16(240)
#undef I16
#undef I4
    };
    if (la < 255 && 255 - ha <= 2 * (255 - la)) return q > lc ? (int)((uint32_t)(q - lc) * (uint32_t)(255 - ha) * inv[255 - la] >> 16) : 0;
    return frame_div255(s * (255 - ha));
}
static inline int frame_up(int v) { return (v * 8 + (v < 0 ? -2 : 2)) / 5; }    /* a frame coordinate on the panel's picture */
