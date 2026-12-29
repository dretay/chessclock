/* The drawing engine (vacfx.c): the countdown's scene, its effects, the cards, fireworks, and the Settings pages'
 * drawing (vfx_ui_*). Python calls it through ctypes (vacation.py, vacation_settings.py, the screens); C includes this
 * (apps/countdown/c/: the frame's and the STM32's). Q8: a fraction times 256. */
#pragma once
#include <stdint.h>

/* the screen (a framebuffer device, or a microcontroller's frame: VACFX_MCU) and the scene's folder */
int vfx_open(const char *fbdev, const char *theme);
void vfx_close(void);
void vfx_rotate(int on);                     /* the picture upside down */
void vfx_dither(int on);
void vfx_fade(int level);                    /* 0 black .. 256 the picture */
void vfx_redraw(void);
const void *vfx_base(int w[3]);              /* the background while it's under the picture, and the plates' weights; else NULL */
const uint8_t *vfx_water_map(void);          /* W x H: 0 where it isn't water */
const void *vfx_unlit(void);                 /* the background without the windows' light (only VACFX_MCU), or NULL */
/* the flip cards as the last frame drew them, in order: for a screen that draws them again, sharper. img: digit * 2, + 1
   for its bottom half. Not flap: the half at (x, y), its alpha and colour times level/256. Flap: squashed to hh rows
   from the hinge at y (up, from_bottom; else down), its colour (not its alpha) times level/256 */
typedef struct { uint8_t img, flap, from_bottom; int16_t x, y, hh; uint16_t level; } vfx_card_op;
int vfx_card_ops(const vfx_card_op **ops);              /* how many (0: none shown, or a page or screen over them) */
const uint8_t *vfx_card_img(int img, int *w, int *h);   /* a half as drawn now (premultiplied RGBA: the size shown) */

/* the scene: what theme.json says (vacation.py's App.__init__) */
void vfx_scene(int hz, int s1x, int s1y, int s2x, int s2y, int smoke_scale_q8, int fw_scale_q8, int bx, int by, int sx, int sy,
               int ccx, int ctop, int cgap, int lgap);
void vfx_effects(int mask);
void vfx_water(int strength_q8, int speed_q8);
void vfx_lights_rate(int per_minute);
void vfx_lights_on(int permille);            /* (-1: by how many windows) */
void vfx_twinkle_program(const int *ids, int n, int step_ms);
void vfx_twinkle_pin(int id);
void vfx_windows_hold(int on);
void vfx_ambient(int mx, int my, int scale_q8, int n, const int *xy);
void vfx_dolphins(int x, int y, int dir);
void vfx_fireflies(int n, const int *xyr, int amount_q8);
void vfx_mist(int x0, int y0, int x1, int y1, int amount_q8, int mode);
void vfx_foam(int n, const int *xyr, int amount_q8, int flow);
void vfx_smoke(int n, const int *xy, int scale_q8, int wind_q8, int rate, int density_q8);
void vfx_smoke_behind(int n, const int *boxes);
void vfx_cards_scale(int q8);
void vfx_cards_scale3(int q8);

/* each frame: the light (weights of the day, dusk and night pictures; the windows; night; dusk), then the frame */
void vfx_light(int wday, int wdusk, int wnight, int lights, int night, int dusk);
int vfx_frame(int t_ms);                     /* the time it took, microseconds */
void vfx_dim(void);

/* the cards: days, the last day's hours and minutes, the banner after */
void vfx_days(int d, int flip, int t_ms);
void vfx_clock(int hh, int mm, int flip, int t_ms);
void vfx_banner(int on);
void vfx_hold(int level);                    /* press and hold: the bar under the cards (0 none .. 256 full) */

/* fireworks, and things to see now (1 gulls, 2 dolphins, 3 the raft, 4 fireflies) */
void vfx_fireworks(int rockets);
void vfx_fireworks_gap(int n, int gap_min, int gap_max);
void vfx_fireworks_palette(int n, int gap_min, int gap_max, const uint32_t *colors, int count);
int vfx_fireworks_active(void);
void vfx_demo(int what);

/* checking it */
unsigned vfx_selftest(void);
const char *vfx_stats(void);
int vfx_particles(void);

/* Settings pages and screens: drawn into the engine's frame over a background, sent by vfx_ui_flush */
int vfx_ui_open(const char *ui_dir, const char *theme_dir);
int vfx_ui_open_bg(const char *ui_dir, const char *bg_dir, const char *bg_name);
int vfx_ui_open_scene(const char *ui_dir);
int vfx_ui_open_blank(const char *ui_dir);
void vfx_ui_close(void);
void vfx_ui_bg_fill(int x0, int y0, int x1, int y1, int rgb);
int vfx_ui_bg_tile(const char *dir, const char *name, int x, int y, int tw, int th);
void vfx_ui_bake(void);
void vfx_ui_bg_band(int y0, int y1, int rgb, int a0, int a1);
int vfx_ui_find(const char *name);
int vfx_ui_metric(int id, int what);
void vfx_ui_bg(int x0, int y0, int x1, int y1, int shade);
void vfx_ui_round(int x0, int y0, int x1, int y1, int r, int rgb, int alpha, int line_rgb, int line_alpha);
void vfx_ui_text(int id, int pen_x, int base_y, int rgb, int alpha);
void vfx_ui_line(int ax, int ay, int bx, int by, int w, int rgb, int alpha);
void vfx_ui_ring(int cx, int cy, int r, int w, int rgb, int alpha);
void vfx_ui_flush(void);
/* A finer screen's copy of them (the ESP32-P4's: countdown_port.c), each call made there too, in the same coordinates
   (it scales them), text by its image's name; its background from vfx_ui_bg_pixels. NULL (as it starts): none. */
typedef struct {
    void (*open)(void);                                   /* (a page or screen: its background ready) */
    void (*bg_changed)(void);                             /* (vfx_ui_bg_fill, _tile, _band) */
    void (*bake)(void);
    void (*bg)(int x0, int y0, int x1, int y1, int shade);
    void (*round)(int x0, int y0, int x1, int y1, int r, int rgb, int alpha, int line_rgb, int line_alpha);
    void (*text)(const char *name, int pen_x, int base_y, int rgb, int alpha);
    void (*line)(int ax, int ay, int bx, int by, int w, int rgb, int alpha);
    void (*ring)(int cx, int cy, int r, int w, int rgb, int alpha);
    void (*flush)(void);
    void (*close)(void);
} vfx_ui_fine_t;
extern const vfx_ui_fine_t *vfx_ui_fine;
const void *vfx_ui_bg_pixels(void);                       /* W x H: RGB565 with VFX_PIX16, else XRGB8888 */
