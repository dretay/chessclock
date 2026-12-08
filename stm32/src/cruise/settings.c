/* Settings on the STM32: see settings.h. Layout and behaviour follow apps/system/vacation_layout.py and
 * vacation_settings.py (the same boxes, fonts and colours), so the pages look as they do on the Pi. */
#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stm32f7xx_hal.h"
#include "hw/hw_rtc.h"
#include "cruise_mem.h"
#include "vfx_api.h"

settings_t settings;
#define MAGIC 0x53455431u              /* "SET1" */

/* ------------------------------------------------------------------ dates */
static int days_in_month(int y, int m)
{
    static const int n[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0) ? 29 : n[m - 1];
}
static int32_t day_number(int y, int m, int d)   /* days since 1970-01-01 */
{
    y -= m <= 2;
    const int32_t era = (y >= 0 ? y : y - 399) / 400;
    const uint32_t yoe = (uint32_t)(y - era * 400), doy = (153u * (uint32_t)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (uint32_t)d - 1;
    return era * 146097 + (int32_t)(yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468;
}

/* ------------------------------------------------------------------ kept in flash */
static uint32_t checksum(const settings_t *s)
{
    uint32_t h = 2166136261u;
    for (const uint8_t *p = (const uint8_t *)s; p < (const uint8_t *)&s->sum; p++) h = (h ^ *p) * 16777619u;
    return h;
}

void settings_load(const pack_countdown_t *cd)
{
    const settings_t *f = (const settings_t *)CRUISE_SETTINGS;
    if (f->magic == MAGIC && f->size == sizeof *f && f->sum == checksum(f)) { settings = *f; return; }
    memset(&settings, 0, sizeof settings);
    settings.trip_y = cd ? cd->trip_y : 2027; settings.trip_m = cd ? cd->trip_m : 2; settings.trip_d = cd ? cd->trip_d : 16;
    settings.fw_mode = cd && cd->version >= 2 ? cd->fw_mode : FW_RANDOM;
    settings.fw_every_min = cd && cd->version >= 2 ? cd->fw_every_min : 15;
    settings.show_h = cd && cd->version >= 2 ? cd->show_h : 21; settings.show_m = cd && cd->version >= 2 ? cd->show_m : 0;
    size_t n; const char *t = vfx_mcu_find("theme.txt", &n);          /* (its 5th line: the setting's default) */
    if (t) {
        int line = 0; size_t i = 0, o = 0;
        for (; i < n && line < 4; i++) if (t[i] == '\n') line++;
        while (i < n && t[i] != '\n' && o < sizeof settings.theme - 1) settings.theme[o++] = t[i++];
    }
}

/* Sector 4 erased and written (a second or two, the CPU waiting on the flash: the panel keeps showing) */
bool settings_save(void)
{
    settings.magic = MAGIC; settings.size = sizeof settings; settings.sum = checksum(&settings);
    HAL_FLASH_Unlock();
    FLASH_EraseInitTypeDef er = { .TypeErase = FLASH_TYPEERASE_SECTORS, .Sector = CRUISE_SETTINGS_SECTOR, .NbSectors = 1,
                                  .VoltageRange = FLASH_VOLTAGE_RANGE_3 };
    uint32_t bad;
    bool ok = HAL_FLASHEx_Erase(&er, &bad) == HAL_OK;
    const uint32_t *w = (const uint32_t *)&settings;
    for (size_t i = 0; ok && i < sizeof settings / 4; i++) ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, CRUISE_SETTINGS + i * 4, w[i]) == HAL_OK;
    HAL_FLASH_Lock();
    SCB_InvalidateDCache_by_Addr((uint32_t *)CRUISE_SETTINGS, sizeof settings + 32);
    printf("settings: %s\n", ok ? "saved" : "COULDN'T SAVE (flash)");
    return ok;
}

/* ------------------------------------------------------------------ layout (vacation_layout.py) */
#define W 800
#define H 480
#define IVORY 0xF4EEDE
#define GOLD 0xE2BE78
#define GOLD_HOT 0xEECE8A
#define DIM 0xAAB0BE
#define DARK 0x18161E
#define WHITE 0xFFFFFF
#define PANEL_FILL 0x080E1E
#define PANEL_ALPHA 178
#define PANEL_LINE_ALPHA 34
#define COL_X0 182
#define COL_GAP 8
#define SPLIT_GAP 22
#define COL_H 128
#define CHIP_X0 190
#define CHIP_W 136
#define CHIP_H 48
#define CHIP_GAP 10
#define IDLE_MS 90000
#define REPEAT_DELAY_MS 500
#define REPEAT_EVERY_MS 120

typedef struct { int x0, y0, x1, y1; } box_t;
static const char *const MONTHS[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

/* the spinner columns: values, and where each is */
enum { SM, SD, SY, TM, TD, TY, HH, MI, AP, FH, FM, FA, NV };
static int v[NV];
typedef struct { int k, w; } colspec_t;       /* k < 0: a gap */
static const colspec_t ROW_TRIP[] = { { SM, 100 }, { SD, 80 }, { SY, 106 } };
static const colspec_t ROW_TODAY[] = { { TM, 100 }, { TD, 80 }, { TY, 106 }, { -1, 0 }, { HH, 80 }, { MI, 80 }, { AP, 84 } };
static const colspec_t ROW_SHOW[] = { { FH, 80 }, { FM, 80 }, { FA, 84 } };
static int col_x0[NV], col_x1[NV], col_top[NV];          /* (a column's box: x0, top + 10, x1, top + 138) */
static void columns(const colspec_t *c, int n, int top)
{
    int x = COL_X0;
    for (int i = 0; i < n; i++) {
        if (c[i].k < 0) { x += SPLIT_GAP; continue; }
        col_x0[c[i].k] = x; col_x1[c[i].k] = x + c[i].w; col_top[c[i].k] = top + 10; x += c[i].w + COL_GAP;
    }
}

/* the fireworks chips */
static const struct { int value; const char *label; } SCHEDULES[] = { { FW_RANDOM, "Random" }, { FW_SHOW, "Nightly show" }, { FW_BOTH, "Both" }, { FW_OFF, "Off" } };
static const struct { int value; const char *label; } RATES[] = { { 30, "Rare" }, { 15, "Normal" }, { 7, "Often" } };
static const int CHIP_ROW_Y[2] = { 88, 150 };

/* ------------------------------------------------------------------ state */
enum { P_APP = 1, P_FIREWORKS = 2, P_THEME = 3, P_DEVICE = 9 };
static int page, mode, rate, theme_page, opened_ms;
static bool demo, clock_changed;
static const settings_env_t *env;
/* what's pressed: a kind and its index */
enum { T_NONE, T_UP, T_DOWN, T_CHIP, T_OPT, T_BUTTON };
typedef struct { int kind, a, b; } target_t;
static target_t pressed;
enum { B_CANCEL, B_FIREWORKS, B_THEME, B_DEVICE, B_SAVE, B_BACK, B_DEMO, B_PREV, B_NEXT };

/* the theme's setting (theme.txt) */
#define MAX_OPTS 64
static char th_key[32], th_label[48], th_note[96], th_type[8];
static char opt_value[MAX_OPTS][64], opt_label[MAX_OPTS][48];
static bool opt_on[MAX_OPTS];
static int nopt;
static bool theme_many(void) { return !strcmp(th_type, "many"); }
static int per_page(void) { return 3 * 6; }
static int pages(void) { return nopt ? (nopt + per_page() - 1) / per_page() : 1; }

static void copy_line(const char **p, const char *end, char *dst, size_t cap, char stop)
{
    size_t o = 0;
    while (*p < end && **p != '\n' && **p != stop) { if (o < cap - 1) dst[o++] = **p; (*p)++; }
    dst[o] = 0;
    if (*p < end && **p == stop && stop != '\n') (*p)++;
}
static void load_theme(void)
{
    nopt = 0; th_key[0] = 0;
    size_t n; const char *t = vfx_mcu_find("theme.txt", &n), *end = t ? t + n : NULL;
    if (!t || !n) return;
    char cur[256];
    copy_line(&t, end, th_key, sizeof th_key, '\n'); t++;
    copy_line(&t, end, th_label, sizeof th_label, '\n'); t++;
    copy_line(&t, end, th_note, sizeof th_note, '\n'); t++;
    copy_line(&t, end, th_type, sizeof th_type, '\n'); t++;
    copy_line(&t, end, cur, sizeof cur, '\n'); t++;            /* (the default: the saved one is in settings.theme) */
    while (t < end && nopt < MAX_OPTS) {
        copy_line(&t, end, opt_value[nopt], sizeof opt_value[0], '\t');
        copy_line(&t, end, opt_label[nopt], sizeof opt_label[0], '\n'); t++;
        if (opt_value[nopt][0]) nopt++;
    }
    /* what's chosen: settings.theme, names joined with | */
    for (int i = 0; i < nopt; i++) {
        opt_on[i] = false;
        const char *s = settings.theme; const size_t L = strlen(opt_value[i]);
        while (*s) {
            const char *bar = strchr(s, '|'); const size_t len = bar ? (size_t)(bar - s) : strlen(s);
            if (len == L && !strncmp(s, opt_value[i], L)) opt_on[i] = true;
            s += len + (bar ? 1 : 0);
        }
    }
    if (!theme_many()) {                                          /* one: the saved one, else the first */
        int on = -1;
        for (int i = 0; i < nopt; i++) if (opt_on[i] && on < 0) on = i; else opt_on[i] = false;
        if (on < 0 && nopt) opt_on[0] = true;
    }
}
static void theme_to_settings(void)
{
    char *d = settings.theme; size_t o = 0;
    for (int i = 0; i < nopt; i++) if (opt_on[i]) {
        const size_t L = strlen(opt_value[i]);
        if (o + L + 2 >= sizeof settings.theme) break;
        if (o) d[o++] = '|';
        memcpy(d + o, opt_value[i], L); o += L;
    }
    d[o] = 0;
}

/* ------------------------------------------------------------------ text (vacation_text.py) */
static int sid(const char *font, const char *s)
{
    char key[128]; snprintf(key, sizeof key, "%s|%s", font, s);
    return vfx_ui_find(key);
}
static int sid_ch(const char *font, char c)
{
    char s[2] = { c, 0 };
    const int k = sid(font, s);
    return k >= 0 ? k : sid(font, "?");
}
static int width(const char *font, const char *s)
{
    const int k = sid(font, s);
    if (k >= 0) return vfx_ui_metric(k, 4);
    int w = 0;
    for (; *s; s++) w += vfx_ui_metric(sid_ch(font, *s), 4);
    return w;
}
enum { AL, AM, AR };
static int text(const char *font, const char *s, int x, int base, int color, int align, int alpha)
{
    const int w = width(font, s);
    x = align == AR ? x - w : align == AM ? x - w / 2 : x;
    const int k = sid(font, s);
    if (k >= 0) { vfx_ui_text(k, x, base, color, alpha); return w; }
    for (; *s; s++) { const int kk = sid_ch(font, *s); vfx_ui_text(kk, x, base, color, alpha); x += vfx_ui_metric(kk, 4); }
    return w;
}
static void fit(const char *font, const char *s, int w, char *out, size_t cap)
{
    snprintf(out, cap, "%s", s);
    if (width(font, out) <= w) return;
    size_t n = strlen(out);
    char tmp[128];
    while (n > 0) {
        out[--n] = 0;
        while (n && out[n - 1] == ' ') out[--n] = 0;
        snprintf(tmp, sizeof tmp, "%s...", out);
        if (width(font, tmp) <= w) break;
    }
    snprintf(out, cap, "%s...", out[0] ? out : "");
}

/* ------------------------------------------------------------------ drawing primitives */
static void round_(box_t b, int r, int color, int alpha, int line, int line_alpha) { vfx_ui_round(b.x0, b.y0, b.x1, b.y1, r, color, alpha, line, line_alpha); }
static void bg(box_t b) { vfx_ui_bg(b.x0, b.y0, b.x1, b.y1, 256); }
static void panel(box_t b) { round_(b, 16, PANEL_FILL, PANEL_ALPHA, WHITE, PANEL_LINE_ALPHA); }
static void under_panel(box_t b) { bg(b); round_(b, 0, PANEL_FILL, PANEL_ALPHA, WHITE, 0); }
static box_t grow(box_t b, int d) { return (box_t){ b.x0 - d, b.y0 - d, b.x1 + d, b.y1 + d }; }

/* ------------------------------------------------------------------ values */
static void text_of(int k, char *out)
{
    switch (k) {
    case SM: case TM: strcpy(out, MONTHS[v[k] - 1]); break;
    case MI: case FM: sprintf(out, "%02d", v[k]); break;
    case AP: case FA: strcpy(out, v[k] ? "PM" : "AM"); break;
    default: sprintf(out, "%d", v[k]); break;
    }
}
static void step(int k, int d)
{
    switch (k) {
    case SM: case TM: case HH: case FH: v[k] = (v[k] - 1 + d + 12) % 12 + 1; break;
    case SY: case TY: v[k] = v[k] + d < 2024 ? 2024 : v[k] + d > 2099 ? 2099 : v[k] + d; break;
    case MI: case FM: v[k] = (v[k] + d + 60) % 60; break;
    case AP: case FA: v[k] ^= 1; break;
    default: break;
    }
    const int rows[2][3] = { { SD, SM, SY }, { TD, TM, TY } };
    for (int r = 0; r < 2; r++) {
        const int last = days_in_month(v[rows[r][2]], v[rows[r][1]]);
        if (k == rows[r][0]) v[k] = (v[k] - 1 + d + last) % last + 1;
        if (v[rows[r][0]] > last) v[rows[r][0]] = last;
    }
    if (k == TM || k == TD || k == TY || k == HH || k == MI || k == AP) clock_changed = true;
}
static int days_left(void) { return day_number(v[SY], v[SM], v[SD]) - day_number(v[TY], v[TM], v[TD]); }

/* ------------------------------------------------------------------ pieces */
static void draw_header(void)
{
    bg((box_t){ 420, 14, W - 20, 62 });
    if (page == P_DEVICE) return;
    const int n = days_left();
    if (n > 0) {
        const char *suffix = n == 1 ? " day to go" : " days to go";
        char num[12]; sprintf(num, "%d", n);
        const int sw = width("label", suffix);
        text("label", suffix, W - 36, 46, GOLD, AR, 255); text("label", num, W - 36 - sw, 46, GOLD, AR, 255);
    } else if (n == 0) text("label", "Today's the day!", W - 36, 46, GOLD, AR, 255);
    else text("label", env->countdown && env->countdown->after[0] ? env->countdown->after : "Already sailed", W - 36, 46, GOLD, AR, 255);
}

static bool show_dim(void) { return mode != FW_SHOW && mode != FW_BOTH; }
static void draw_col(int k)
{
    const bool dim = (k == FH || k == FM || k == FA) && show_dim();
    const int x0 = col_x0[k], top = col_top[k], x1 = col_x1[k], cx = (x0 + x1) / 2;
    const box_t b = { x0, top, x1, top + COL_H };
    under_panel(b);
    round_(b, 10, WHITE, 16, WHITE, 0);
    const int a = dim ? 110 : 255;
    for (int part = 0; part < 2; part++) {
        const int y0 = part ? top + 92 : top + 2, y1 = part ? top + 126 : top + 36, ay = part ? top + 102 : top + 12;
        const bool hot = pressed.kind == (part ? T_DOWN : T_UP) && pressed.a == k;
        if (hot) round_((box_t){ x0 + 2, y0, x1 - 2, y1 }, 8, GOLD, 90, WHITE, 0);
        vfx_ui_text(vfx_ui_find(part ? "arrow|down" : "arrow|up"), cx - 13, ay, IVORY, hot ? 255 : a * 200 / 255);
    }
    char s[16]; text_of(k, s);
    text("value", s, cx, top + 79, IVORY, AM, a);
}

static box_t button_box(int b)
{
    switch (page) {
    case P_APP:
        switch (b) {
        case B_CANCEL: return (box_t){ 24, 404, 150, 458 };
        case B_FIREWORKS: return (box_t){ 162, 412, 310, 450 };
        case B_THEME: return (box_t){ 324, 412, 472, 450 };
        case B_DEVICE: return (box_t){ 486, 412, 634, 450 };
        default: return (box_t){ 646, 404, 776, 458 };
        }
    case P_FIREWORKS:
        switch (b) {
        case B_BACK: return (box_t){ 36, 404, 206, 458 };
        case B_DEMO: return (box_t){ 222, 412, 392, 450 };
        default: return (box_t){ 594, 404, 764, 458 };
        }
    default:                                    /* Theme, Device: back, (prev, next), save */
        switch (b) {
        case B_BACK: return (box_t){ 36, 404, 236, 458 };
        case B_PREV: return (box_t){ 290, 412, 370, 450 };
        case B_NEXT: return (box_t){ 430, 412, 510, 450 };
        default: return (box_t){ 564, 404, 764, 458 };
        }
    }
}
static void draw_button(int b)
{
    const box_t x = button_box(b); const int cx = (x.x0 + x.x1) / 2;
    const bool hot = pressed.kind == T_BUTTON && pressed.a == b;
    bg(grow(x, 2));
    if (b == B_SAVE) { round_(x, 14, hot ? GOLD_HOT : GOLD, 255, WHITE, 0); text("button", "Save", cx, x.y0 + 38, DARK, AM, 255); return; }
    if (b == B_CANCEL || b == B_BACK) {
        round_(x, 14, WHITE, hot ? 60 : 22, WHITE, 120);
        text("button", b == B_BACK ? "‹ Back" : "Cancel", cx, x.y0 + 38, IVORY, AM, 255); return;
    }
    if (b == B_DEMO && demo) {
        round_(x, 12, hot ? GOLD_HOT : GOLD, 255, WHITE, 0);
        text("small", "Demo show on exit", cx, x.y0 + 25, DARK, AM, 255); return;
    }
    round_(x, 12, WHITE, hot ? 40 : 0, WHITE, 70);
    if (b == B_PREV || b == B_NEXT) { text("button", b == B_PREV ? "‹" : "›", cx, x.y0 + 30, pages() > 1 ? IVORY : DIM, AM, 255); return; }
    const char *label = b == B_FIREWORKS ? "Fireworks ›" : b == B_THEME ? "Theme ›" : b == B_DEVICE ? "Device ›" : "Demo show";
    text("small", label, cx, x.y0 + 25, DIM, AM, 255);
}

static box_t chip_box(int row, int i) { const int x = CHIP_X0 + i * (CHIP_W + CHIP_GAP); return (box_t){ x, CHIP_ROW_Y[row], x + CHIP_W, CHIP_ROW_Y[row] + CHIP_H }; }
static void draw_chip(int row, int i)
{
    const box_t b = chip_box(row, i);
    const bool on = row == 0 ? mode == SCHEDULES[i].value : rate == RATES[i].value;
    const bool hot = pressed.kind == T_CHIP && pressed.a == row && pressed.b == i;
    under_panel(grow(b, 1));
    if (on) round_(b, 12, GOLD, 255, WHITE, 0);
    else round_(b, 12, WHITE, hot ? 60 : 18, WHITE, 70);
    const bool live = row == 0 || mode == FW_RANDOM || mode == FW_BOTH;          /* (no random bursts: greyed) */
    text("chip", row == 0 ? SCHEDULES[i].label : RATES[i].label, (b.x0 + b.x1) / 2, b.y0 + 32, on ? DARK : IVORY, AM, on || live ? 255 : 120);
}

static box_t opt_box(int i)
{
    const int x0 = 36, y0 = 122, cols = 3, ch = 38, gap = 8, cw = (W - 2 * x0 - (cols - 1) * gap) / cols;
    const int k = i % per_page(), c = k % cols, r = k / cols, x = x0 + c * (cw + gap), y = y0 + r * (ch + gap);
    return (box_t){ x, y, x + cw, y + ch };
}
static void draw_opt(int i)
{
    const box_t b = opt_box(i);
    const bool hot = pressed.kind == T_OPT && pressed.a == i;
    under_panel(grow(b, 1));
    if (opt_on[i]) round_(b, 12, GOLD, 255, WHITE, 0);
    else round_(b, 12, WHITE, hot ? 60 : 18, WHITE, 70);
    const char *font = sid("chip", opt_label[i]) >= 0 ? "chip" : "small";
    char s[64]; fit(font, opt_label[i], b.x1 - b.x0 - 20, s, sizeof s);
    text(font, s, (b.x0 + b.x1) / 2, b.y0 + (font[0] == 'c' ? 27 : 25), opt_on[i] ? DARK : IVORY, AM, 255);
}

static void draw_page(void)
{
    bg((box_t){ 0, 0, W, H });
    if (page == P_APP || page == P_DEVICE) {
        const bool dev = page == P_DEVICE;
        text("title", dev ? "Device" : "Settings", 36, 58, IVORY, AL, 255);
        panel((box_t){ 20, 78, W - 20, 78 + 148 });
        text("label", dev ? "Today" : env->countdown && env->countdown->date_label[0] ? env->countdown->date_label : "Sail date", 40, 78 + 84, IVORY, AL, 255);
        if (dev) { text("small", "date & time", 40, 78 + 109, DIM, AL, 255); for (int k = TM; k <= AP; k++) draw_col(k); }
        else for (int k = SM; k <= SY; k++) draw_col(k);
        if (dev) { draw_button(B_BACK); draw_button(B_SAVE); }
        else for (int b = B_CANCEL; b <= B_SAVE; b++) draw_button(b);
    } else if (page == P_FIREWORKS) {
        text("title", "Fireworks", 36, 58, IVORY, AL, 255);
        panel((box_t){ 20, 74, 780, 214 });
        text("label", "Schedule", 40, CHIP_ROW_Y[0] + 34, IVORY, AL, 255);
        text("label", "Random", 40, CHIP_ROW_Y[1] + 34, IVORY, AL, 255);
        for (int i = 0; i < 4; i++) draw_chip(0, i);
        for (int i = 0; i < 3; i++) draw_chip(1, i);
        text("small", "bursts", 40, CHIP_ROW_Y[1] + 54, DIM, AL, 255);
        panel((box_t){ 20, 226, W - 20, 226 + 148 });
        text("label", "Show time", 40, 226 + 84, IVORY, AL, 255);
        text("small", "nightly show", 40, 226 + 109, DIM, AL, 255);
        for (int k = FH; k <= FA; k++) draw_col(k);
        draw_button(B_BACK); draw_button(B_DEMO); draw_button(B_SAVE);
    } else {
        text("title", "Theme settings", 36, 58, IVORY, AL, 255);
        panel((box_t){ 20, 74, 780, 398 });
        if (!th_key[0] || !nopt) {
            text("label", !th_key[0] ? "Nothing to set for this theme" : "Nothing to choose from yet", W / 2, (74 + 398) / 2, DIM, AM, 255);
        } else {
            const int w = text("label", th_label, 40, 108, IVORY, AL, 255);
            if (th_note[0]) text("small", th_note, 40 + w + 14, 108, DIM, AL, 255);
            const int first = theme_page * per_page();
            for (int i = first; i < nopt && i < first + per_page(); i++) draw_opt(i);
            if (pages() > 1) { char s[32]; sprintf(s, "%d of %d", theme_page + 1, pages()); text("small", s, 400, 437, DIM, AM, 255); }
        }
        draw_button(B_BACK); draw_button(B_SAVE);
        if (pages() > 1) { draw_button(B_PREV); draw_button(B_NEXT); }
    }
    draw_header();
}

/* ------------------------------------------------------------------ touch (vacation_settings.py hit) */
static target_t hit(int x, int y)
{
    const target_t none = { T_NONE, 0, 0 };
    if (page == P_APP || page == P_DEVICE) {
        if (y >= 372) {
            if (page == P_DEVICE) return x < 268 ? (target_t){ T_BUTTON, B_BACK, 0 } : x >= 532 ? (target_t){ T_BUTTON, B_SAVE, 0 } : none;
            const int b = x < 156 ? B_CANCEL : x < 317 ? B_FIREWORKS : x < 479 ? B_THEME : x < 640 ? B_DEVICE : B_SAVE;
            return (target_t){ T_BUTTON, b, 0 };
        }
        if (y >= 78 && y < 78 + 148) {
            const int k0 = page == P_DEVICE ? TM : SM, k1 = page == P_DEVICE ? AP : SY;
            for (int k = k0; k <= k1; k++)
                if (x >= col_x0[k] - 6 && x < col_x1[k] + 6) return (target_t){ y < 78 + 74 ? T_UP : T_DOWN, k, 0 };
        }
        return none;
    }
    if (page == P_THEME) {
        if (y >= 400) {
            if (x < 268) return (target_t){ T_BUTTON, B_BACK, 0 };
            if (x >= 532) return (target_t){ T_BUTTON, B_SAVE, 0 };
            if (pages() < 2) return none;
            return (target_t){ T_BUTTON, x < 400 ? B_PREV : B_NEXT, 0 };
        }
        const int x0 = 36, y0 = 122, cols = 3, rows = 6, ch = 38, gap = 8, cw = (W - 2 * x0 - (cols - 1) * gap) / cols;
        if (y >= y0 - gap / 2 && nopt) {
            int c = (x - x0 + gap / 2) / (cw + gap); c = c < 0 ? 0 : c > cols - 1 ? cols - 1 : c;
            const int r = (y - y0 + gap / 2) / (ch + gap), i = theme_page * per_page() + r * cols + c;
            if (r >= 0 && r < rows && i < nopt) return (target_t){ T_OPT, i, 0 };
        }
        return none;
    }
    /* Fireworks */
    if (y >= 382) return x < 214 ? (target_t){ T_BUTTON, B_BACK, 0 } : x < 400 ? (target_t){ T_BUTTON, B_DEMO, 0 } : x >= 586 ? (target_t){ T_BUTTON, B_SAVE, 0 } : none;
    if (y >= 74 && y < 214 && x >= CHIP_X0 - 20) {
        const int row = y < 144 ? 0 : 1, n = row ? 3 : 4;
        int i = (x - CHIP_X0 + CHIP_GAP / 2) / (CHIP_W + CHIP_GAP); i = i < 0 ? 0 : i > n - 1 ? n - 1 : i;
        return (target_t){ T_CHIP, row, i };
    }
    if (y >= 226 && y < 226 + 148)
        for (int k = FH; k <= FA; k++)
            if (x >= col_x0[k] - 6 && x < col_x1[k] + 6) return (target_t){ y < 226 + 74 ? T_UP : T_DOWN, k, 0 };
    return none;
}

static bool same(target_t a, target_t b) { return a.kind == b.kind && a.a == b.a && a.b == b.b; }
static bool is_arrow(target_t t) { return t.kind == T_UP || t.kind == T_DOWN; }

static void press(target_t t)
{
    if (is_arrow(t)) {
        step(t.a, t.kind == T_UP ? 1 : -1);
        draw_col(t.a);
        if (page == P_APP) draw_col(SD);
        if (page == P_DEVICE) draw_col(TD);
        draw_header();
    } else if (t.kind == T_CHIP) draw_chip(t.a, t.b);
    else if (t.kind == T_OPT) draw_opt(t.a);
    else if (t.kind == T_BUTTON) draw_button(t.a);
}

enum { R_NONE, R_SAVE, R_CANCEL };
static int release(target_t t, int x, int y)
{
    const bool again = same(hit(x, y), t);
    if (is_arrow(t)) { draw_col(t.a); return R_NONE; }
    if (t.kind == T_OPT) {
        if (again) { if (theme_many()) opt_on[t.a] = !opt_on[t.a]; else for (int i = 0; i < nopt; i++) opt_on[i] = i == t.a; }
        const int first = theme_page * per_page();
        for (int i = first; i < nopt && i < first + per_page(); i++) draw_opt(i);
        return R_NONE;
    }
    if (t.kind == T_CHIP) {
        if (again) {
            if (t.a == 0) mode = SCHEDULES[t.b].value; else rate = RATES[t.b].value;
            for (int i = 0; i < 4; i++) draw_chip(0, i);
            for (int i = 0; i < 3; i++) draw_chip(1, i);
            for (int k = FH; k <= FA; k++) draw_col(k);
        } else draw_chip(t.a, t.b);
        return R_NONE;
    }
    if (t.kind != T_BUTTON) return R_NONE;
    draw_button(t.a);
    if (!again) return R_NONE;
    switch (t.a) {
    case B_SAVE: return R_SAVE;
    case B_CANCEL: return R_CANCEL;
    case B_DEMO: demo = !demo; draw_button(B_DEMO); break;
    case B_FIREWORKS: page = P_FIREWORKS; draw_page(); break;
    case B_THEME: page = P_THEME; draw_page(); break;
    case B_DEVICE: page = P_DEVICE; draw_page(); break;
    case B_PREV: case B_NEXT: theme_page = (theme_page + (t.a == B_NEXT ? 1 : -1) + pages()) % pages(); draw_page(); break;
    case B_BACK: page = P_APP; draw_page(); break;
    default: break;
    }
    return R_NONE;
}

static void closing(bool saved)
{
    const box_t b = { W / 2 - 170, H / 2 - 50, W / 2 + 170, H / 2 + 50 };
    round_(b, 18, 0x080E1E, 240, GOLD, 160);
    text("label", saved ? "Saved" : "No changes", W / 2, b.y0 + 50, saved ? GOLD : IVORY, AM, 255);
    text("small", demo ? "fireworks!" : "back to the countdown", W / 2, b.y0 + 78, DIM, AM, 255);
    vfx_ui_flush(); env->present();
    const uint32_t until = HAL_GetTick() + 700;
    while ((int32_t)(HAL_GetTick() - until) < 0) env->present();
}

/* ------------------------------------------------------------------ run */
bool settings_run(const settings_env_t *e, bool *demo_out)
{
    env = e;
    if (vfx_ui_open_scene("scene") != 0) { printf("settings: couldn't load the Settings images (ui.bin.gz)\n"); return false; }
    hw_time_t now; hw_rtc_get(&now);
    v[SM] = settings.trip_m; v[SD] = settings.trip_d; v[SY] = settings.trip_y;
    v[TM] = now.mo; v[TD] = now.d; v[TY] = now.y;
    v[HH] = now.h % 12 ? now.h % 12 : 12; v[MI] = now.mi; v[AP] = now.h >= 12;
    v[FH] = settings.show_h % 12 ? settings.show_h % 12 : 12; v[FM] = settings.show_m; v[FA] = settings.show_h >= 12;
    mode = settings.fw_mode; rate = settings.fw_every_min;
    page = P_APP; theme_page = 0; demo = false; clock_changed = false; pressed = (target_t){ T_NONE, 0, 0 };
    columns(ROW_TRIP, 3, 78); columns(ROW_TODAY, 7, 78); columns(ROW_SHOW, 3, 226);
    load_theme();
    draw_page();
    vfx_ui_flush(); env->present();

    opened_ms = (int)HAL_GetTick();
    uint32_t last_touch = HAL_GetTick(), repeat_at = 0, last_poll = 0;
    bool down = false, ignoring = false; int x = 0, y = 0, result = R_NONE;
    while (result == R_NONE) {
        const uint32_t ms = HAL_GetTick();
        if (ms - last_poll >= 10) {
            last_poll = ms;
            int tx, ty; const bool d = env->touch(&tx, &ty);
            if (d && !down) {                                                  /* down */
                if ((int)ms - opened_ms < 1000) ignoring = true;                 /* (the finger that opened Settings) */
                if (!ignoring) {
                    x = tx; y = ty; last_touch = ms;
                    pressed = hit(x, y);
                    printf("settings: press at (%d, %d)\n", x, y);
                    press(pressed);
                    repeat_at = is_arrow(pressed) ? ms + REPEAT_DELAY_MS : 0;
                }
            } else if (d) { x = tx; y = ty; }
            else if (down) {                                                   /* up */
                if (ignoring) ignoring = false;
                else { const target_t was = pressed; pressed = (target_t){ T_NONE, 0, 0 }; repeat_at = 0; result = release(was, x, y); last_touch = ms; }
            }
            down = d;
        }
        if (repeat_at && ms >= repeat_at && is_arrow(pressed)) { repeat_at = ms + REPEAT_EVERY_MS; press(pressed); }
        if (ms - last_touch > IDLE_MS) result = R_CANCEL;
        vfx_ui_flush(); env->present();
    }
    const bool saved = result == R_SAVE;
    if (saved) {
        settings.trip_y = v[SY]; settings.trip_m = v[SM]; settings.trip_d = v[SD];
        settings.fw_mode = mode; settings.fw_every_min = rate;
        settings.show_h = v[FH] % 12 + (v[FA] ? 12 : 0); settings.show_m = v[FM];
        theme_to_settings();
        if (clock_changed) {
            const hw_time_t t = { v[TY], v[TM], v[TD], v[HH] % 12 + (v[AP] ? 12 : 0), v[MI], 0 };
            hw_rtc_set(&t);
            printf("settings: the clock set to %04d-%02d-%02d %02d:%02d\n", t.y, t.mo, t.d, t.h, t.mi);
        }
        settings_save();
    }
    closing(saved);
    vfx_ui_close();
    if (demo_out) *demo_out = demo;                                       /* (as on the Pi: saved or not) */
    return saved;
}
