/* The countdown screen: a row of flip cards for the days, a smaller row for HH:MM:SS, on a
 * full-screen gradient standing in for the photo background. No RTC is set yet, so it counts
 * down from a fixed value at boot. DEMO_FAST makes the day cards flip every few seconds too, the
 * worst case (all cards animating at once) for the frame-rate measurement. */
#include <stdio.h>
#include <string.h>
#include "SEGGER_RTT.h"
#include "ui.h"

#ifndef DEMO_FAST
#define DEMO_FAST 1
#endif
#define START_DAYS 123
#define START_SECS (4 * 3600 + 2 * 60 + 10)

#ifdef HAVE_CARD_FONT
LV_FONT_DECLARE(font_card_150);
LV_FONT_DECLARE(font_label_34);
#define CARD_FONT (&font_card_150)
#define LABEL_FONT (&font_label_34)
#else
#define CARD_FONT (&lv_font_montserrat_48)      /* until tools/gen_fonts.sh has been run */
#define LABEL_FONT (&lv_font_montserrat_28)
#endif

#define FLIP_MS 160                             /* each half of the flip */

typedef struct {
    lv_obj_t *top, *bot, *flap_top, *flap_bot;  /* each a clipped half holding one label */
    lv_obj_t *l_top, *l_bot, *l_ftop, *l_fbot;
    int16_t h2;                                 /* half the card height */
    char cur, next;
} card_t;

static card_t days[3], hms[6];
static lv_obj_t *screen;
static void card_set(card_t *c, char d);

static lv_obj_t *half(lv_obj_t *card, int16_t w, int16_t h2, bool lower, lv_color_t bg,
                      const lv_font_t *font, lv_obj_t **label)
{
    lv_obj_t *o = lv_obj_create(card);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, h2);
    lv_obj_set_pos(o, 0, lower ? h2 : 0);
    lv_obj_set_style_bg_color(o, bg, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, 10, 0);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_clickable(o, false);

    lv_obj_t *l = lv_label_create(o);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xF4EEDD), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(l, w);
    lv_obj_set_height(l, h2 * 2);
    /* Centre the glyph vertically in the whole card; each half shows its share of it. */
    lv_obj_set_style_pad_top(l, h2 - lv_font_get_line_height(font) / 2, 0);
    lv_obj_set_pos(l, 0, lower ? -h2 : 0);
    lv_label_set_text(l, "0");
    *label = l;
    return o;
}

static void card_init(card_t *c, lv_obj_t *parent, int16_t x, int16_t y, int16_t w, int16_t h, const lv_font_t *font)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, w, h);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_scrollable(card, false);
    lv_obj_set_clickable(card, false);
    c->h2 = h / 2;
    lv_color_t dark = lv_color_hex(0x2A2522), darker = lv_color_hex(0x221E1B);
    c->top = half(card, w, c->h2, false, dark, font, &c->l_top);
    c->bot = half(card, w, c->h2, true, darker, font, &c->l_bot);
    c->flap_top = half(card, w, c->h2, false, dark, font, &c->l_ftop);
    c->flap_bot = half(card, w, c->h2, true, darker, font, &c->l_fbot);
    lv_obj_set_height(c->flap_bot, 0);
    c->cur = c->next = '0';
}

/* Top flap (old digit) folds down to the hinge: shrink it, keeping its lower edge on the hinge. */
static void flap_top_cb(void *v, int32_t h)
{
    card_t *c = v;
    lv_obj_set_y(c->flap_top, c->h2 - h);
    lv_obj_set_height(c->flap_top, h);
    lv_obj_set_y(c->l_ftop, -(c->h2 - h));
}

/* Bottom flap (new digit) unfolds from the hinge downwards over the old bottom half. */
static void flap_bot_cb(void *v, int32_t h) { lv_obj_set_height(((card_t *)v)->flap_bot, h); }

static void flip_done(lv_anim_t *a)
{
    card_t *c = a->var;
    char s[2] = { c->cur, 0 };
    lv_label_set_text(c->l_bot, s);
    lv_label_set_text(c->l_ftop, s);
    flap_top_cb(c, c->h2);
    lv_obj_set_height(c->flap_bot, 0);
    if (c->next != c->cur) {            /* it changed again mid-flip: go again */
        char n = c->next; c->next = c->cur;
        card_set(c, n);
    }
}

static void card_set(card_t *c, char d)
{
    if (d == c->cur) return;
    if (lv_anim_get(c, NULL)) { c->next = d; return; }   /* flipping: queue it */
    char old[2] = { c->cur, 0 }, nw[2] = { d, 0 };
    lv_label_set_text(c->l_top, nw);
    lv_label_set_text(c->l_ftop, old);
    lv_label_set_text(c->l_bot, old);
    lv_label_set_text(c->l_fbot, nw);
    c->cur = c->next = d;

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, c);
    lv_anim_set_duration(&a, FLIP_MS);
    lv_anim_set_values(&a, c->h2, 0);
    lv_anim_set_exec_cb(&a, flap_top_cb);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_start(&a);

    lv_anim_set_values(&a, 0, c->h2);
    lv_anim_set_exec_cb(&a, flap_bot_cb);
    lv_anim_set_delay(&a, FLIP_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, flip_done);
    lv_anim_start(&a);
}

static lv_obj_t *caption(lv_obj_t *parent, const char *text, int16_t y, const lv_font_t *font)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(l, text);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    return l;
}

void ui_create(lv_display_t *disp)
{
    lv_obj_t *scr = screen = lv_display_get_screen_active(disp);
    lv_obj_set_scrollable(scr, false);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0B3D6B), 0);
    lv_obj_set_style_bg_grad_color(scr, lv_color_hex(0x3FA7B5), 0);
    lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    const int16_t W = 1024, dw = 170, dh = 220, gap = 16;
    int16_t x0 = (W - 3 * dw - 2 * gap) / 2;
    for (int i = 0; i < 3; i++) card_init(&days[i], scr, x0 + i * (dw + gap), 60, dw, dh, CARD_FONT);
    caption(scr, "DAYS", 290, LABEL_FONT);

    const int16_t hw = 80, hh = 110, hgap = 8, sep = 36;
    int16_t total = 6 * hw + 4 * hgap + 2 * sep, x = (W - total) / 2;
    for (int i = 0; i < 6; i++) {
        card_init(&hms[i], scr, x, 360, hw, hh, &lv_font_montserrat_48);
        x += hw + (i == 1 || i == 3 ? sep : hgap);
    }
    caption(scr, "HOURS        MINUTES        SECONDS", 480, &lv_font_montserrat_14);
    caption(scr, "STM32F746 countdown experiment", 560, &lv_font_montserrat_14);
}

void ui_tick(uint32_t now_ms)
{
    static uint32_t last_s = UINT32_MAX;
    uint32_t s = now_ms / 1000;
    if (s == last_s) return;
    last_s = s;

    uint32_t left = START_SECS > s ? START_SECS - s : 0;
    uint32_t d = START_DAYS - (DEMO_FAST ? (s / 3) % START_DAYS : 0);
    char buf[16];
    snprintf(buf, sizeof buf, "%03u%02u%02u%02u", (unsigned)d,
             (unsigned)(left / 3600 % 24), (unsigned)(left / 60 % 60), (unsigned)(left % 60));
    for (int i = 0; i < 3; i++) card_set(&days[i], buf[i]);
    for (int i = 0; i < 6; i++) card_set(&hms[i], buf[3 + i]);
}

void ui_poll_background(void)
{
#ifdef WITH_DISPLAY
    static lv_image_dsc_t dsc;
    static lv_obj_t *img;
    const uint8_t *p = (const uint8_t *)BG_ADDR;
    if (img || memcmp(p, "BG565\0\0\0", 8) != 0) return;
    uint16_t w, h;
    memcpy(&w, p + 8, 2); memcpy(&h, p + 10, 2);
    if (w != 1024 || h != 600) return;

    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    dsc.header.w = w; dsc.header.h = h;
    dsc.header.stride = w * 2;
    dsc.data_size = (uint32_t)w * h * 2;
    dsc.data = p + 16;
    img = lv_image_create(screen);
    lv_image_set_src(img, &dsc);
    lv_obj_set_pos(img, 0, 0);
    lv_obj_move_background(img);
    SEGGER_RTT_WriteString(0, "background: photo from SDRAM\n");
#endif
}
