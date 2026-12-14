/* Text and colours for the countdown's pages and screens (Settings, the wait times, the weather, the ship map): text
 * pre-drawn on a desktop into the system package's ui/ui.bin.gz ("font|text" pieces; tools/themegen/build_ui.py),
 * placed by the engine's vfx_ui_*. A C port of apps/system/vacation_text.py and vacation_layout.py's colours. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define UI_W 800
#define UI_H 480
#define IVORY 0xF4EEDE
#define GOLD 0xE2BE78
#define GOLD_HOT 0xEECE8A
#define DIM 0xAAB0BE
#define DARK 0x18161E
#define WHITE 0xFFFFFF
#define PANEL_FILL 0x080E1E
#define PANEL_ALPHA 178
#define PANEL_LINE_ALPHA 34

enum { AL, AM, AR };                     /* text's left, middle or right at x */

int ui_u8len(const char *s);             /* the bytes of the UTF-8 character s starts with */
int ui_sid(const char *font, const char *s, int n);     /* "font|s" (n: s's bytes, -1 all), -1 if not pre-drawn */
/* s's width: whole if pre-drawn, else a character at a time (fallback: "?" for a character the font hasn't) */
int ui_width(const char *font, const char *s, bool fallback);
/* vacation_settings' text (pre-drawn strings; numbers digit by digit), and vacation_text's draw (any text, "?" for
   what's missing): s with its left, middle or right at x; its width */
int ui_text(const char *font, const char *s, int x, int base, int color, int align, int alpha);
int ui_draw(const char *font, const char *s, int x, int base, int color, int align);
/* s shortened with "..." to fit w (vacation_text's fit; trim: also trim these from its end while fitting, as the ship
   map's own: " ,") */
void ui_fit(const char *font, const char *s, int w, char *out, size_t cap, const char *trim);
/* vacation_text's plain(): text from data (ride names) made drawable: typographic punctuation ASCII, accents dropped */
void ui_plain(const char *s, char *out, size_t cap);
