/*
 * kit: what the kids' apps share, in C, for the builds without Python: the Mac's native build and the
 * microcontrollers' firmware. The C counterpart of apps/<app>/appkit.py, plus the parts of Pillow the apps
 * draw with (polygons, ellipses, lines, rounded boxes, gradients, words in the DejaVu fonts).
 *
 * Pictures are kimg: 0xRRGGBB pixels (px), or a mask of 0..255 (a, px NULL), with a stride; a picture can
 * be a view into someone else's pixels (the app's background). The drawing calls take a colour that is a
 * value 0..255 for a mask, so one drawing goes to a picture and its mask alike (antfarm's Words).
 *
 * Shapes are drawn without smoothing, as Pillow draws them; pictures that want smooth edges are drawn at
 * twice the size and halved (k_half), as the Python apps do with a LANCZOS resize.
 *
 * Underneath is the platform (kit_port.h): time, touch, files, and putting frames on the screen.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define KIT_W 800
#define KIT_H 480

/* ---------------------------------------------------------------- pictures */
/* oy: a strip of a taller picture, its rows oy.. (k_draw_half): what's drawn on it is in the taller one's coordinates,
   and only what falls in the strip kept. 0 for a whole picture: the k_new* functions and views make it so.
   s: a finer picture (k_fine's), s times the size of the one it stands for: the shapes, words and k_sub, k_paste are
   given in that one's coordinates and drawn finer (the rest takes it as it is). 0 (as made): 1. */
typedef struct { int w, h, stride; uint32_t *px; uint8_t *a; int oy; float s; } kimg;

kimg k_new(int w, int h);                   /* a picture (black); px NULL if out of memory */
kimg k_new_mask(int w, int h);              /* a mask (0) */
kimg k_new_layer(int w, int h);             /* a layer: a picture and its alpha (RGBA), clear; drawing makes it opaque */
kimg k_view(uint32_t *px, int w, int h, int stride);
kimg k_sub(const kimg *im, int x, int y, int w, int h);   /* a view of part of a picture (clipped) */
void k_free(kimg *im);

static inline uint32_t k_rgb(int r, int g, int b) { return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b; }
static inline int k_r(uint32_t c) { return (int)(c >> 16) & 255; }
static inline int k_g(uint32_t c) { return (int)(c >> 8) & 255; }
static inline int k_b(uint32_t c) { return (int)c & 255; }
uint32_t k_mix(uint32_t a, uint32_t b, float t);            /* a to b, t of the way (0..1) */

void k_fill(kimg *im, uint32_t c);
void k_vgradient(kimg *im, uint32_t top, uint32_t low);     /* top to bottom, the whole picture */
/* Pillow's shapes; boxes are (x0, y0, x1, y1), both corners inside, as Pillow's. */
void k_rect(kimg *im, float x0, float y0, float x1, float y1, uint32_t c);
void k_poly(kimg *im, const float *xy, int n, uint32_t c);                /* filled (n corners) */
void k_poly_outline(kimg *im, const float *xy, int n, uint32_t c);        /* its edge, 1 px */
void k_ellipse(kimg *im, float x0, float y0, float x1, float y1, uint32_t c);
void k_ellipse_outline(kimg *im, float x0, float y0, float x1, float y1, uint32_t c, int width);
void k_line(kimg *im, const float *xy, int n, float width, uint32_t c);   /* through n points */
void k_rrect(kimg *im, float x0, float y0, float x1, float y1, float r, uint32_t c);
void k_rrect_blend(kimg *im, float x0, float y0, float x1, float y1, float r, uint32_t c, int alpha);   /* alpha 0..255 over */
void k_toward(kimg *im, uint32_t c, float t);                /* every pixel t of the way to c (Image.blend) */
void k_half(const kimg *src, kimg *dst);                     /* dst: src at half the size, 2x2 averaged */
void k_paste(kimg *dst, const kimg *src, int x, int y);      /* src's pixels at x, y (clipped) */
void k_paste_color(kimg *dst, uint32_t c, const kimg *mask, int x, int y);   /* paste(colour, mask): mask/255 of the way */
void k_pieslice(kimg *im, float x0, float y0, float x1, float y1, float a0, float a1, uint32_t c);   /* degrees, clockwise */
void k_chord(kimg *im, float x0, float y0, float x1, float y1, float a0, float a1, uint32_t c);      /* (the arc closed straight) */
void k_arc(kimg *im, float x0, float y0, float x1, float y1, float a0, float a1, uint32_t c, int width);   /* (a1 < a0: round past 360) */
void k_rrect_outline(kimg *im, float x0, float y0, float x1, float y1, float r, uint32_t c, int width);   /* its edge, width inside */
void k_blur(kimg *mask, float radius);                       /* GaussianBlur(radius), on a mask */
void k_paste_layer(kimg *dst, const kimg *src, int x, int y);   /* paste(layer, at, layer): through its alpha */
void k_blend(kimg *dst, const kimg *a, const kimg *b, float t);   /* Image.blend(a, b, t) (dst may be a or b) */
/* a picture drawn twice the size and halved (Pillow's resize): draw(big, ctx) draws dst's picture into big, in dst's
   coordinates times 2. With KIT_STRIP_ROWS (a microcontroller: a whole one twice the size doesn't fit) a strip of that
   many of dst's rows at a time, draw called again for each: it must draw the same each time (its own random numbers
   seeded inside), and only with what clips to a strip (not k_vgradient, k_blur). False: no memory. */
bool k_draw_half(kimg *dst, void (*draw)(kimg *big, void *ctx), void *ctx);
/* the hold bar (press and hold for Settings): k_hold_bar(im, box, k, &h) draws it k filled (what was under it kept), and
   says whether it changed. A khold starts zeroed. */
typedef struct { int shown; bool kept; uint32_t under[800]; } khold;
bool k_hold_bar(kimg *im, const int box[4], float k, khold *h);

/* ---------------------------------------------------------------- words */
typedef struct kfont kfont;
kfont *k_font(int size, bool bold);          /* DejaVu Sans (Bold) at size px, as ImageFont.truetype(size) */
float k_textlength(const kfont *f, const char *s);            /* ImageDraw.textlength (UTF-8) */
int k_ascent(const kfont *f);
/* anchor: Pillow's two letters (horizontal l, m, r; vertical a (default), t (the ink's top), s (baseline), m, d), e.g. "ls" */
void k_text(kimg *im, float x, float y, const char *s, const kfont *f, uint32_t c, const char *anchor);
/* lines of text, centred on (x, y) (multiline_text, anchor "mm", align "center") */
void k_text_lines(kimg *im, float x, float y, char lines[][96], int n, const kfont *f, uint32_t c, int spacing);
/* text in lines no wider than width: how many (at most max), into lines */
int k_wrap(const char *text, const kfont *f, float width, char lines[][96], int max);

/* ---------------------------------------------------------------- time, real or simulated */
typedef struct { int year, mon, mday, hour, min, sec, yday, wday; } ktm;
/* APP_SIM=SECS: simulated time, as fast as it goes, for SECS then stop; APP_NOW=EPOCH: the clock starts then */
extern double k_sim;
double k_now(void);                          /* monotonic seconds (simulated under APP_SIM) */
double k_wall(void);                         /* Unix time */
void k_advance(double dt);                   /* (simulated time: a frame on) */
void k_local(double wall, ktm *t);           /* local date and time of day */
int64_t k_days_from_civil(int y, int m, int d);
/* appkit.daylight: how light it is outside (local time): 1 day, 0 night, between at dawn (6:00-7:30) and dusk
   (18:00-19:30), a little later in summer, earlier in winter */
double k_daylight(double wall);

/* ---------------------------------------------------------------- randomness (not Python's: its own sequence) */
typedef struct { uint64_t s; } krng;
void k_seed(krng *r, uint64_t seed);
uint32_t k_u32(krng *r);
double k_random(krng *r);                    /* 0 <= v < 1 */
double k_uniform(krng *r, double a, double b);
int k_randrange(krng *r, int a, int b);      /* a <= v < b */
int k_randint(krng *r, int a, int b);        /* a <= v <= b */
/* appkit.Shuffle: 0..n-1 in a random order, each once before any comes round again, never the same twice in a row */
typedef struct { int n, nbag, last; int *bag; krng *r; } kshuffle;
void k_shuffle_init(kshuffle *s, int n, krng *r);
int k_shuffle_next(kshuffle *s);

/* ---------------------------------------------------------------- settings files (KEY=VALUE lines) */
#define KCONF_MAX 48
#define KCONF_POOL 3072                  /* the keys' and values' text, together (a value: as long as it needs) */
typedef struct { int n, used; uint16_t key[KCONF_MAX], val[KCONF_MAX]; char pool[KCONF_POOL]; } kconf;
void k_conf_read(kconf *c, const char *name);    /* (a key twice: the later, as Python's) */
const char *k_conf_get(const kconf *c, const char *key, const char *dflt);
void k_conf_put(kconf *c, const char *key, const char *val);                     /* in memory only */
void k_conf_set(kconf *c, const char *name, const char *key, const char *val);   /* and saved: that line only, the rest kept */
/* the device's settings (night hours, brightness): night by NIGHT_START..NIGHT_END (21:00-7:00), or, with ROOM_LIGHT=on
   and a light sensor (kp_room_light), when the room is dark; the clock's again while there's no reading */
bool k_is_night(const kconf *device, double wall);
bool k_by_room(const kconf *device);              /* night and the brightness go by the room's light now */
int k_brightness(const kconf *device, double wall, int day, int night);   /* the backlight: day's or night's, or by the room */

/* ---------------------------------------------------------------- touch: presses made into taps and holds */
typedef struct { int kind; int x, y, dx, dy; } kpress;                  /* kind: K_TAP, K_DRAG, K_HOLD */
enum { K_TAP = 1, K_DRAG, K_HOLD };
#define K_HOLD_SECS 2.0
#define K_TAP_SECS 0.3
typedef struct { bool down, moved; double t0; int x0, y0, lx, ly; bool was; } kpresses;
int k_presses(kpresses *p, kpress *out, int max);     /* events since the last call */
float k_hold_frac(const kpresses *p);

/* ---------------------------------------------------------------- full-screen pages: Settings */
#define K_PAGE_MAX 10
typedef struct { const char *key; char label[64]; } kbutton;
/* The page drawn into im (a whole screen), its boxes into boxes[n][4]. As appkit.page_of_buttons. */
void k_page(kimg *im, const char *title, const char *sub, const kbutton *b, int n, uint32_t accent, uint32_t accent_text,
            int cols, int boxes[][4]);
/* Taps on a page that just opened (appkit.ButtonTaps): the button tapped, or -1 */
typedef struct { double quiet_until; int down_on; bool was; } ktaps;
void k_taps_start(ktaps *t);
int k_taps_poll(ktaps *t, int boxes[][4], int n);

/* Settings (appkit.settings_loop): options, Device settings ›, Apps › (where there are), Close; show() puts the
   page (drawn into screen) up. True when closed; false when the system's page was opened instead. */
typedef struct { const char *key; void (*label)(char *buf, int size); void (*tap)(void); } koption;
bool k_settings(kimg *screen, void (*show)(void), const koption *o, int n, uint32_t accent, uint32_t accent_text);
extern bool k_settings_close;
/* the kit's own system pages (kit/system.c), where the platform has none (kp_page: K_PAGE_KIT); Settings opens them */
void k_device_page(kimg *screen, void (*show)(void), uint32_t accent, uint32_t accent_text);
void k_apps_page(kimg *screen, void (*show)(void), uint32_t accent, uint32_t accent_text);
/* a page of the platform's own, one more row on Device settings (the ESP32-P4's WiFi); name NULL, as it starts: none */
typedef struct { const char *name; void (*value)(char *out, int size); void (*open)(kimg *screen, void (*show)(void), uint32_t accent, uint32_t accent_text); } kpage;
/* the port's: the board's own updates (the ESP32's: its firmware and pictures), a page opened from the Apps page where the
   frames' "Get apps" is; false: none here (open false: only asks) */
bool kp_updates_page(kimg *screen, void (*show)(void), uint32_t accent, uint32_t accent_text, bool open);
extern kpage k_device_more;
/* A screen finer than KIT_W x KIT_H (the ESP32-P4's, 1.6 times): the kit's pages (k_settings, k_device_page,
   k_apps_page) drawn on k_fine() instead (its s the scale), and shown by k_fine_show; NULL (as it starts): into the
   app's screen, shown by its show. */
extern kimg *(*k_fine)(void);
extern void (*k_fine_show)(void);
/* time zones, for a platform without zoneinfo: the frame's 18 (k_zone_name(0..k_zones()-1)), each's label ("US
   Eastern"), and the offset from UTC at a time (false: not one of them) */
int k_zones(void);
const char *k_zone_name(int i);
const char *k_zone_label(const char *zone);
bool k_zone_offset(const char *zone, double utc, int *secs);               /* an option's tap sets it: Settings closes after it (a page of its own, done) */

/* appkit.hands_off_loop: frames at fps until *stop (or APP_SIM's seconds): step(dt) each; a press held two seconds:
   on_hold() (Settings); draw_hold(k) as it fills (0..1). The backlight kept to the device's day and night brightness. */
void k_hands_off(int fps, void (*step)(float dt), void (*on_hold)(void), void (*draw_hold)(float k), volatile int *stop);

/* ---------------------------------------------------------------- the sky (astro.py: the Sun and the Moon) */
void k_sun(double t, double *ra, double *dec, double *lon);
void k_moon(double t, double *ra, double *dec, double *lon);
void k_moon_phase(double t, double *lit, bool *waxing);
void k_altaz(double t, double lat, double lon, double ra, double dec, double *alt, double *az);

/* ---------------------------------------------------------------- JSON, read (kit/json.c: the Python apps' saved state) */
enum { KJ_NULL, KJ_FALSE, KJ_TRUE, KJ_NUM, KJ_STR, KJ_ARR, KJ_OBJ };
typedef struct kjson { int type; double num; const char *str, *key; int n; struct kjson *kid, *next; } kjson;
kjson *k_json_parse(char *text);                  /* NULL: not JSON. It changes text, and points into it */
void k_json_free(kjson *v);
const kjson *k_json_get(const kjson *obj, const char *key);   /* NULL: no such key (or not an object) */
const kjson *k_json_at(const kjson *arr, int i);
int k_json_len(const kjson *v);
double k_json_num(const kjson *v, double dflt);
bool k_json_bool(const kjson *v, bool dflt);
const char *k_json_str(const kjson *v, const char *dflt);
