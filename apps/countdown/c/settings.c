/* The countdown's Settings: see settings.h. Layout and behaviour as apps/system/vacation_layout.py and
 * vacation_settings.py (the same boxes, fonts and colours, the same presses), so the pages look as they do in Python. */
#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cd_port.h"
#include "kit_port.h"
#include "vacfx.h"
#include "ui.h"
#define W UI_W
#define H UI_H

/* ------------------------------------------------------------------ layout (vacation_layout.py) */
#define COL_X0 182
#define COL_GAP 8
#define SPLIT_GAP 22
#define COL_H 128
#define CHIP_X0 190
#define CHIP_W 136
#define CHIP_H 48
#define CHIP_GAP 10
#define IDLE_SECS 90
#define REPEAT_DELAY 0.5
#define REPEAT_EVERY 0.12

typedef struct { int x0, y0, x1, y1; } box_t;
static const char *const MONTHS[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

/* the spinner columns: values, and where each is */
enum { SM, SD, SY, TM, TD, TY, HH, MI, AP, FH, FM, FA, NV };
static int v[NV];
typedef struct { int k, w; } colspec_t;       /* k < 0: a gap */
static const colspec_t ROW_TRIP[] = { { SM, 100 }, { SD, 80 }, { SY, 106 } };
static const colspec_t ROW_TODAY[] = { { TM, 100 }, { TD, 80 }, { TY, 106 }, { -1, 0 }, { HH, 80 }, { MI, 80 }, { AP, 84 } };
static const colspec_t ROW_SHOW[] = { { FH, 80 }, { FM, 80 }, { FA, 84 } };
static int col_x0[NV], col_x1[NV], col_top[NV];
static void columns(const colspec_t *c, int n, int top)
{
    int x = COL_X0;
    for (int i = 0; i < n; i++) {
        if (c[i].k < 0) { x += SPLIT_GAP; continue; }
        col_x0[c[i].k] = x; col_x1[c[i].k] = x + c[i].w; col_top[c[i].k] = top + 10; x += c[i].w + COL_GAP;
    }
}

/* fireworks: the chips */
static const struct { const char *value, *label; } SCHEDULES[] = { { "random", "Random" }, { "show", "Nightly show" }, { "both", "Both" }, { "off", "Off" } };
static const struct { int value; const char *label; } RATES[] = { { 30, "Rare" }, { 15, "Normal" }, { 7, "Often" } };
static const int CHIP_ROW_Y[2] = { 88, 150 };
/* MagicBand+: the effects (magicband.py's SHOW_EFFECTS, in its order), for the show's two cues */
static const struct { const char *value, *label; } EFFECTS[] = {
    { "opening", "Gold & white" }, { "blue", "Blue & lavender" }, { "red", "Red & gold" }, { "rainbow", "Rainbow" },
    { "finale", "Rainbow finale" }, { "green-comet", "Green Comet Chase" }, { "crossfade", "Red/Blue Crossfade" }, { "off", "Off" } };
#define NEFFECTS 8
static const char *const BAND_KEYS[2] = { "FIREWORKS_BAND_OPENING", "FIREWORKS_BAND_FINALE" }, *const BAND_DEFAULT[2] = { "opening", "finale" },
                  *const BAND_LABELS[2] = { "Opening", "Finale" };
static const box_t BAND_PANELS[2] = { { 20, 74, 780, 222 }, { 20, 234, 780, 382 } };
static box_t band_box(int slot, int i) { const int x = 36 + 184 * (i % 4), y = BAND_PANELS[slot].y0 + 42 + 50 * (i / 4); return (box_t){ x, y, x + 176, y + 44 }; }

/* ------------------------------------------------------------------ state */
enum { P_APP = 1, P_FIREWORKS = 2, P_THEME = 3, P_BAND = 7, P_DEVICE = 9 };
static int page, mode, rate, theme_page, band[2];
static bool demo, clock_changed, has_apps, kit_device;
static const cd_app *env = &cd;
static const char *date_label, *after;
enum { T_NONE, T_UP, T_DOWN, T_CHIP, T_OPT, T_EFFECT, T_BUTTON };
typedef struct { int kind, a, b; } target_t;
static target_t pressed;
enum { B_CANCEL, B_FIREWORKS, B_THEME, B_DEVICE, B_SAVE, B_BACK, B_DEMO, B_PREV, B_NEXT, B_BAND, B_APPS };

/* ------------------------------------------------------------------ the theme's setting (app.json "settings"[0]) */
#define MAX_OPTS 96
static const kjson *spec;
static char opt_name[MAX_OPTS][80], opt_lab[MAX_OPTS][64];
static bool opt_on[MAX_OPTS];
static int nopt;
static char *opts_text; static kjson *opts_json;
static bool theme_many(void) { return !strcmp(k_json_str(k_json_get(spec, "type"), ""), "many"); }
static int per_page(void) { return 3 * 6; }
static int pages(void) { return nopt ? (nopt + per_page() - 1) / per_page() : 1; }

static void label_of(const char *name, char *out, size_t cap)    /* opt_label: the short name, a prefix stripped */
{
    char p[96]; ui_plain(name, p, sizeof p);
    const char *s = k_json_str(k_json_get(k_json_get(env->meta, "short_names"), p), NULL);
    char buf[96]; snprintf(buf, sizeof buf, "%s", s ? s : p);
    char *b = buf; size_t n = strlen(b);
    while (*b == '"') b++, n--;
    while (n && b[n - 1] == '"') b[--n] = 0;
    const char *strip = k_json_str(k_json_get(spec, "strip"), "");
    if (*strip && !strncmp(b, strip, strlen(strip))) b += strlen(strip);
    snprintf(out, cap, "%s", b);
}
static int by_label(const void *a, const void *b)
{
    char x[64], y[64]; label_of(*(const char *const *)a, x, sizeof x); label_of(*(const char *const *)b, y, sizeof y);
    for (char *p = x; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
    for (char *p = y; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
    return strcmp(x, y);
}
static int by_name(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }
static bool in_list(const char *name, const char *joined, char sep)
{
    const size_t L = strlen(name);
    for (const char *s = joined; *s;) {
        const char *bar = strchr(s, sep); const size_t len = bar ? (size_t)(bar - s) : strlen(s);
        if (len == L && !strncmp(s, name, L)) return true;
        s += len + (bar ? 1 : 0);
    }
    return false;
}
static char *slurp(const char *path) { return cdp_read(path, NULL); }
static void load_theme(void)
{
    nopt = 0; theme_page = 0;
    const kjson *specs = k_json_get(env->meta, "settings");
    spec = k_json_len(specs) ? k_json_at(specs, 0) : NULL;
    if (!spec) return;
    const char *names[MAX_OPTS]; int n = 0;
    const kjson *opts = k_json_get(spec, "options");
    if (opts) for (int i = 0; i < k_json_len(opts) && n < MAX_OPTS; i++) names[n++] = k_json_str(k_json_at(opts, i), "");
    else {                                   /* options_from: a file the app's service writes (its rides), else its example */
        const char *src = k_json_str(k_json_get(spec, "options_from"), ""), *dot = strrchr(src, '.');
        char path[2][700];
        snprintf(path[0], sizeof path[0], "%s/%s", env->data_dir, src);
        snprintf(path[1], sizeof path[1], "%s/%.*s_example%s", env->app_dir, dot ? (int)(dot - src) : (int)strlen(src), src, dot ? dot : "");
        for (int p = 0; p < 2 && !n; p++) {
            opts_text = slurp(path[p]); opts_json = opts_text ? k_json_parse(opts_text) : NULL;
            const kjson *rides = k_json_get(opts_json, "rides");
            for (int i = 0; i < k_json_len(rides) && n < MAX_OPTS; i++) {
                const char *nm = k_json_str(k_json_get(k_json_at(rides, i), "name"), NULL);
                bool dup = !nm;
                for (int j = 0; j < n && !dup; j++) dup = !strcmp(names[j], nm);
                if (!dup) names[n++] = nm;
            }
            if (!n) { k_json_free(opts_json); free(opts_text); opts_json = NULL; opts_text = NULL; }
        }
        qsort(names, (size_t)n, sizeof *names, by_label);
    }
    for (int i = 0; i < n; i++) { snprintf(opt_name[i], sizeof opt_name[0], "%s", names[i]); label_of(names[i], opt_lab[i], sizeof opt_lab[0]); }
    nopt = n;
    const char *cur = k_conf_get(env->conf, k_json_str(k_json_get(spec, "key"), ""), "");
    if (theme_many()) for (int i = 0; i < nopt; i++) opt_on[i] = in_list(opt_name[i], cur, '|');
    else {
        const char *fb = k_json_str(k_json_get(spec, "fallback"), NULL);
        const char *want = *cur ? cur : k_json_str(k_json_get(spec, "default"), NULL);
        if (!want || !*want) want = fb ? k_conf_get(env->conf, fb, "") : "";
        int on = 0;
        for (int i = 0; i < nopt; i++) if (!strcmp(opt_name[i], want)) on = i;
        for (int i = 0; i < nopt; i++) opt_on[i] = i == on;
    }
}

/* ------------------------------------------------------------------ dates */
static int days_in_month(int y, int m)
{
    static const int n[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0) ? 29 : n[m - 1];
}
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
    case SM: case TM: case HH: case FH: v[k] = ((v[k] - 1 + d) % 12 + 12) % 12 + 1; break;
    case SY: case TY: v[k] = v[k] + d < 2024 ? 2024 : v[k] + d > 2099 ? 2099 : v[k] + d; break;
    case MI: case FM: v[k] = (v[k] + d + 60) % 60; break;
    case AP: case FA: v[k] ^= 1; break;
    default: break;
    }
    const int rows[2][3] = { { SD, SM, SY }, { TD, TM, TY } };
    for (int r = 0; r < 2; r++) {
        const int last = days_in_month(v[rows[r][2]], v[rows[r][1]]);
        if (k == rows[r][0]) v[k] = ((v[k] - 1 + d) % last + last) % last + 1;
        if (v[rows[r][0]] > last) v[rows[r][0]] = last;
    }
    if (k == TM || k == TD || k == TY || k == HH || k == MI || k == AP) clock_changed = true;
}
static int days_left(void) { return (int)(k_days_from_civil(v[SY], v[SM], v[SD]) - k_days_from_civil(v[TY], v[TM], v[TD])); }

/* ------------------------------------------------------------------ drawing */
static void round_(box_t b, int r, int color, int alpha, int line, int line_alpha) { vfx_ui_round(b.x0, b.y0, b.x1, b.y1, r, color, alpha, line, line_alpha); }
static void bg(box_t b) { vfx_ui_bg(b.x0, b.y0, b.x1, b.y1, 256); }
static void panel(box_t b) { round_(b, 16, PANEL_FILL, PANEL_ALPHA, WHITE, PANEL_LINE_ALPHA); }
static void under_panel(box_t b) { bg(b); round_(b, 0, PANEL_FILL, PANEL_ALPHA, WHITE, 0); }
static box_t grow(box_t b, int d) { return (box_t){ b.x0 - d, b.y0 - d, b.x1 + d, b.y1 + d }; }

static void draw_header(void)
{
    bg((box_t){ 420, 14, W - 20, 62 });
    if (page == P_DEVICE) return;
    const int n = days_left();
    if (n > 0) {
        const char *suffix = n == 1 ? " day to go" : " days to go";
        char num[12]; sprintf(num, "%d", n);
        const int sw = ui_text("label", suffix, W - 36, 46, GOLD, AR, 255);
        ui_text("label", num, W - 36 - sw, 46, GOLD, AR, 255);
    } else if (n == 0) ui_text("label", "Today's the day!", W - 36, 46, GOLD, AR, 255);
    else ui_draw("label", after, W - 36, 46, GOLD, AR);
}

static bool show_dim(void) { return strcmp(SCHEDULES[mode].value, "show") && strcmp(SCHEDULES[mode].value, "both"); }
static void draw_col(int k)
{
    const bool dim = page == P_FIREWORKS && show_dim();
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
    ui_text("value", s, cx, top + 79, IVORY, AM, a);
}

static box_t button_box(int b)
{
    if (b == B_APPS) return (box_t){ 250, 22, 362, 60 };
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
        case B_BAND: return (box_t){ 408, 412, 578, 450 };
        default: return (box_t){ 594, 404, 764, 458 };
        }
    default:                                    /* Theme, MagicBand+, Device: back, (prev, next), save */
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
    if (b == B_SAVE) { round_(x, 14, hot ? GOLD_HOT : GOLD, 255, WHITE, 0); ui_text("button", "Save", cx, x.y0 + 38, DARK, AM, 255); return; }
    if (b == B_CANCEL || b == B_BACK) {
        round_(x, 14, WHITE, hot ? 60 : 22, WHITE, 120);
        ui_text("button", b == B_BACK ? "\xE2\x80\xB9 Back" : "Cancel", cx, x.y0 + 38, IVORY, AM, 255); return;
    }
    if (b == B_DEMO && demo) {
        round_(x, 12, hot ? GOLD_HOT : GOLD, 255, WHITE, 0);
        ui_text("small", "Demo show on exit", cx, x.y0 + 25, DARK, AM, 255); return;
    }
    round_(x, 12, WHITE, hot ? 40 : 0, WHITE, 70);
    if (b == B_PREV || b == B_NEXT) { ui_text("button", b == B_PREV ? "\xE2\x80\xB9" : "\xE2\x80\xBA", cx, x.y0 + 30, pages() > 1 ? IVORY : DIM, AM, 255); return; }
    const char *label = b == B_FIREWORKS ? "Fireworks \xE2\x80\xBA" : b == B_THEME ? "Theme \xE2\x80\xBA" : b == B_DEVICE ? "Device \xE2\x80\xBA"
                      : b == B_BAND ? "MagicBand+ \xE2\x80\xBA" : b == B_APPS ? "Apps \xE2\x80\xBA" : "Demo show";
    ui_text("small", label, cx, x.y0 + 25, DIM, AM, 255);
}

static box_t chip_box(int row, int i) { const int x = CHIP_X0 + i * (CHIP_W + CHIP_GAP); return (box_t){ x, CHIP_ROW_Y[row], x + CHIP_W, CHIP_ROW_Y[row] + CHIP_H }; }
static void draw_chip(int row, int i)
{
    const box_t b = chip_box(row, i);
    const bool on = row == 0 ? mode == i : rate == RATES[i].value;
    const bool hot = pressed.kind == T_CHIP && pressed.a == row && pressed.b == i;
    under_panel(grow(b, 1));
    if (on) round_(b, 12, GOLD, 255, WHITE, 0);
    else round_(b, 12, WHITE, hot ? 60 : 18, WHITE, 70);
    const bool live = row == 0 || mode == 0 || mode == 2;          /* (no random bursts: greyed) */
    ui_text("chip", row == 0 ? SCHEDULES[i].label : RATES[i].label, (b.x0 + b.x1) / 2, b.y0 + 32, on ? DARK : IVORY, AM, on || live ? 255 : 120);
}

static void draw_effect(int slot, int i)
{
    const box_t b = band_box(slot, i);
    const bool on = band[slot] == i, hot = pressed.kind == T_EFFECT && pressed.a == slot && pressed.b == i;
    under_panel(b);
    if (on) round_(b, 12, GOLD, 255, WHITE, 0);
    else round_(b, 12, WHITE, hot ? 60 : 18, WHITE, 70);
    ui_draw("small", EFFECTS[i].label, (b.x0 + b.x1) / 2, b.y0 + 28, on ? DARK : IVORY, AM);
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
    const char *font = ui_sid("chip", opt_lab[i], -1) >= 0 ? "chip" : "small";
    char s[96]; ui_fit(font, opt_lab[i], b.x1 - b.x0 - 20, s, sizeof s, NULL);
    ui_draw(font, s, (b.x0 + b.x1) / 2, b.y0 + (font[0] == 'c' ? 27 : 25), opt_on[i] ? DARK : IVORY, AM);
}

static void draw_page(void)
{
    bg((box_t){ 0, 0, W, H });
    if (page == P_APP || page == P_DEVICE) {
        const bool dev = page == P_DEVICE;
        ui_text("title", dev ? "Device" : "Settings", 36, 58, IVORY, AL, 255);
        panel((box_t){ 20, 78, W - 20, 78 + 148 });
        ui_draw("label", dev ? "Today" : date_label, 40, 78 + 84, IVORY, AL);
        if (dev) { ui_text("small", "date & time", 40, 78 + 109, DIM, AL, 255); for (int k = TM; k <= AP; k++) draw_col(k); }
        else for (int k = SM; k <= SY; k++) draw_col(k);
        if (dev) { draw_button(B_BACK); draw_button(B_SAVE); }
        else { for (int b = B_CANCEL; b <= B_SAVE; b++) draw_button(b); if (has_apps) draw_button(B_APPS); }
    } else if (page == P_FIREWORKS) {
        ui_text("title", "Fireworks", 36, 58, IVORY, AL, 255);
        panel((box_t){ 20, 74, 780, 214 });
        ui_text("label", "Schedule", 40, CHIP_ROW_Y[0] + 34, IVORY, AL, 255);
        ui_text("label", "Random", 40, CHIP_ROW_Y[1] + 34, IVORY, AL, 255);
        for (int i = 0; i < 4; i++) draw_chip(0, i);
        for (int i = 0; i < 3; i++) draw_chip(1, i);
        ui_text("small", "bursts", 40, CHIP_ROW_Y[1] + 54, DIM, AL, 255);
        panel((box_t){ 20, 226, W - 20, 226 + 148 });
        ui_text("label", "Show time", 40, 226 + 84, IVORY, AL, 255);
        ui_text("small", "nightly show", 40, 226 + 109, DIM, AL, 255);
        for (int k = FH; k <= FA; k++) draw_col(k);
        draw_button(B_BACK); draw_button(B_DEMO); draw_button(B_BAND); draw_button(B_SAVE);
    } else if (page == P_BAND) {
        ui_text("title", "MagicBand+", 36, 58, IVORY, AL, 255);
        for (int s = 0; s < 2; s++) {
            panel(BAND_PANELS[s]);
            ui_text("label", BAND_LABELS[s], 40, BAND_PANELS[s].y0 + 32, IVORY, AL, 255);
            for (int i = 0; i < NEFFECTS; i++) draw_effect(s, i);
        }
        draw_button(B_BACK); draw_button(B_SAVE);
    } else {
        ui_text("title", "Theme settings", 36, 58, IVORY, AL, 255);
        panel((box_t){ 20, 74, 780, 398 });
        if (!spec || !nopt) {
            ui_draw("label", !spec ? "Nothing to set for this theme" : "Nothing to choose from yet", W / 2, (74 + 398) / 2, DIM, AM);
        } else {
            char s[160]; ui_plain(k_json_str(k_json_get(spec, "label"), ""), s, sizeof s);
            const int w = ui_draw("label", s, 40, 108, IVORY, AL);
            const char *note = k_json_str(k_json_get(spec, "note"), "");
            if (*note) { ui_plain(note, s, sizeof s); ui_draw("small", s, 40 + w + 14, 108, DIM, AL); }
            const int first = theme_page * per_page();
            for (int i = first; i < nopt && i < first + per_page(); i++) draw_opt(i);
            if (pages() > 1) { sprintf(s, "%d of %d", theme_page + 1, pages()); ui_draw("small", s, 400, 437, DIM, AM); }
        }
        draw_button(B_BACK);
        if (pages() > 1) { draw_button(B_PREV); draw_button(B_NEXT); }
        draw_button(B_SAVE);
    }
    draw_header();
    vfx_ui_flush();
}

/* ------------------------------------------------------------------ MagicBand+: an effect tried on the bands */
static void preview_band(const char *cue) { cdp_band_preview(cue); }       /* (NULL: stop the one going) */

/* ------------------------------------------------------------------ touch (vacation_settings.py hit) */
static target_t T(int kind, int a, int b) { return (target_t){ kind, a, b }; }
static target_t cols_hit(int k0, int k1, int top, int x, int y)
{
    for (int k = k0; k <= k1; k++)
        if (x >= col_x0[k] - 6 && x < col_x1[k] + 6) return T(y < top + 74 ? T_UP : T_DOWN, k, 0);
    return T(T_NONE, 0, 0);
}
static target_t hit(int x, int y)
{
    const target_t none = T(T_NONE, 0, 0);
    if (page == P_APP || page == P_DEVICE) {
        if (y >= 372) {
            if (page == P_DEVICE) return x < 268 ? T(T_BUTTON, B_BACK, 0) : x >= 532 ? T(T_BUTTON, B_SAVE, 0) : none;
            return T(T_BUTTON, x < 156 ? B_CANCEL : x < 317 ? B_FIREWORKS : x < 479 ? B_THEME : x < 640 ? B_DEVICE : B_SAVE, 0);
        }
        if (page == P_APP && has_apps && y < 60 + 12 && x >= 250 - 12 && x < 362 + 12) return T(T_BUTTON, B_APPS, 0);
        if (y >= 78 && y < 78 + 148) return page == P_DEVICE ? cols_hit(TM, AP, 78, x, y) : cols_hit(SM, SY, 78, x, y);
        return none;
    }
    if (page == P_BAND) {
        if (y >= 392) return x < 268 ? T(T_BUTTON, B_BACK, 0) : x >= 532 ? T(T_BUTTON, B_SAVE, 0) : none;
        for (int s = 0; s < 2; s++)
            for (int i = 0; i < NEFFECTS; i++) {
                const box_t b = band_box(s, i);
                if (x >= b.x0 - 4 && x < b.x1 + 4 && y >= b.y0 - 3 && y < b.y1 + 3) return T(T_EFFECT, s, i);
            }
        return none;
    }
    if (page == P_THEME) {
        if (y >= 400) {
            if (x < 268) return T(T_BUTTON, B_BACK, 0);
            if (x >= 532) return T(T_BUTTON, B_SAVE, 0);
            if (pages() < 2) return none;
            return T(T_BUTTON, x < 400 ? B_PREV : B_NEXT, 0);
        }
        const int x0 = 36, y0 = 122, cols = 3, rows = 6, ch = 38, gap = 8, cw = (W - 2 * x0 - (cols - 1) * gap) / cols;
        if (y >= y0 - gap / 2 && nopt) {
            int c = (x - x0 + gap / 2) / (cw + gap); c = c < 0 ? 0 : c > cols - 1 ? cols - 1 : c;
            const int r = (y - y0 + gap / 2) / (ch + gap), i = theme_page * per_page() + r * cols + c;
            if (r >= 0 && r < rows && i < nopt) return T(T_OPT, i, 0);
        }
        return none;
    }
    /* Fireworks */
    if (y >= 382) return T(T_BUTTON, x < 214 ? B_BACK : x < 400 ? B_DEMO : x < 586 ? B_BAND : B_SAVE, 0);
    if (y >= 74 && y < 214 && x >= CHIP_X0 - 20) {
        const int row = y < 144 ? 0 : 1, n = row ? 3 : 4;
        int i = (x - CHIP_X0 + CHIP_GAP / 2) / (CHIP_W + CHIP_GAP); i = i < 0 ? 0 : i > n - 1 ? n - 1 : i;
        return T(T_CHIP, row, i);
    }
    if (y >= 226 && y < 226 + 148) return cols_hit(FH, FA, 226, x, y);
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
    else if (t.kind == T_EFFECT) draw_effect(t.a, t.b);
    else if (t.kind == T_OPT) draw_opt(t.a);
    else if (t.kind == T_BUTTON) draw_button(t.a);
}

enum { R_NONE, R_SAVE, R_CANCEL, R_DEVICE, R_APPS };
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
            if (t.a == 0) mode = t.b; else rate = RATES[t.b].value;
            for (int i = 0; i < 4; i++) draw_chip(0, i);
            for (int i = 0; i < 3; i++) draw_chip(1, i);
            for (int k = FH; k <= FA; k++) draw_col(k);
        } else draw_chip(t.a, t.b);
        return R_NONE;
    }
    if (t.kind == T_EFFECT) {
        if (again) { band[t.a] = t.b; preview_band(EFFECTS[t.b].value); for (int i = 0; i < NEFFECTS; i++) draw_effect(t.a, i); }
        else draw_effect(t.a, t.b);
        return R_NONE;
    }
    if (t.kind != T_BUTTON) return R_NONE;
    draw_button(t.a);
    if (!again) return R_NONE;
    if (page == P_BAND && (t.a == B_BACK || t.a == B_SAVE)) preview_band(NULL);
    switch (t.a) {
    case B_SAVE: return R_SAVE;
    case B_CANCEL: return R_CANCEL;
    case B_DEMO: demo = !demo; draw_button(B_DEMO); break;
    case B_FIREWORKS: page = P_FIREWORKS; draw_page(); break;
    case B_BAND: page = P_BAND; draw_page(); break;
    case B_THEME: page = P_THEME; draw_page(); break;
    case B_DEVICE: if (!kit_device) return R_DEVICE; page = P_DEVICE; draw_page(); break;
    case B_APPS: return R_APPS;
    case B_PREV: case B_NEXT: theme_page = (theme_page + (t.a == B_NEXT ? 1 : -1) + pages()) % pages(); draw_page(); break;
    case B_BACK: page = page == P_BAND ? P_FIREWORKS : P_APP; draw_page(); break;
    default: break;
    }
    return R_NONE;
}

/* ------------------------------------------------------------------ saving */
static void save(void)
{
    kconf *c = env->conf; char s[1200];
    snprintf(s, sizeof s, "%04d-%02d-%02d", v[SY], v[SM], v[SD]); k_conf_set(c, "countdown.conf", "TRIP_DATE", s);
    k_conf_set(c, "countdown.conf", "FIREWORKS_MODE", SCHEDULES[mode].value);
    snprintf(s, sizeof s, "%d", rate); k_conf_set(c, "countdown.conf", "FIREWORKS_EVERY_MIN", s);
    for (int i = 0; i < 2; i++) k_conf_set(c, "countdown.conf", BAND_KEYS[i], EFFECTS[band[i]].value);
    if (spec && nopt) {                                   /* the theme's setting (MAP_SHIP, RIDES: names joined with |) */
        const char *on[MAX_OPTS]; int n = 0;
        for (int i = 0; i < nopt; i++) if (opt_on[i]) on[n++] = opt_name[i];
        if (theme_many()) qsort(on, (size_t)n, sizeof *on, by_name);
        s[0] = 0;
        for (int i = 0; i < n && (theme_many() || i < 1); i++) {
            if (strlen(s) + strlen(on[i]) + 2 >= sizeof s) break;
            if (i) strcat(s, "|");
            strcat(s, on[i]);
        }
        k_conf_set(c, "countdown.conf", k_json_str(k_json_get(spec, "key"), "THEME_SETTING"), s);
    }
    snprintf(s, sizeof s, "%02d:%02d", v[FH] % 12 + (v[FA] ? 12 : 0), v[FM]); k_conf_set(c, "countdown.conf", "FIREWORKS_SHOW_TIME", s);
    if (clock_changed) {                                  /* (the kit's Device page: today's date and time, in the zone) */
        const int h = v[HH] % 12 + (v[AP] ? 12 : 0);
        const double local = (double)k_days_from_civil(v[TY], v[TM], v[TD]) * 86400 + h * 3600 + v[MI] * 60;
        if (env->sim) printf("settings: (preview) would set the clock to %04d-%02d-%02d %02d:%02d:00\n", v[TY], v[TM], v[TD], h, v[MI]);
        else {
            int off; const char *zone = kp_zone();
            if (zone && *zone && k_zone_offset(zone, local, &off)) k_zone_offset(zone, local - off, &off);   /* (again: the offset then) */
            else off = kp_utc_offset(local);
            kp_set_utc(local - off);
            printf("settings: the clock set to %04d-%02d-%02d %02d:%02d\n", v[TY], v[TM], v[TD], h, v[MI]);
        }
    }
    printf("settings: saved\n");
}

static void message(const char *big, const char *small, int half_w, int big_color)
{
    const box_t b = { W / 2 - half_w, H / 2 - 50, W / 2 + half_w, H / 2 + 50 };
    round_(b, 18, 0x080E1E, 240, GOLD, 160);
    ui_text("label", big, W / 2, b.y0 + 50, big_color, AM, 255);
    ui_text("small", small, W / 2, b.y0 + 78, DIM, AM, 255);
    vfx_ui_flush();
}

/* ------------------------------------------------------------------ run */
int cd_settings(bool *demo_out)
{
    const cd_app *e = &cd;
    if (vfx_ui_open(e->ui_dir, e->theme_dir) != 0) { printf("settings: couldn't load the Settings images\n"); return CD_CANCEL; }
    kconf *c = e->conf;
    const kjson *cd = k_json_get(e->meta, "countdown");
    date_label = k_json_str(k_json_get(cd, "date_label"), "Sail date"); after = k_json_str(k_json_get(cd, "after"), "Already sailed");
    ktm now; k_local(k_wall(), &now);
    const char *trip = k_conf_get(c, "TRIP_DATE", NULL);
    if (!trip || !*trip) trip = k_conf_get(c, "SAIL_DATE", "");
    if (sscanf(trip, "%d-%d-%d", &v[SY], &v[SM], &v[SD]) != 3 || v[SM] < 1 || v[SM] > 12 || v[SD] < 1 || v[SD] > days_in_month(v[SY], v[SM])) {
        ktm t; k_local(k_wall() + 100 * 86400.0, &t); v[SY] = t.year; v[SM] = t.mon; v[SD] = t.mday;   /* (as Python: 100 days on) */
    }
    v[TM] = now.mon; v[TD] = now.mday; v[TY] = now.year;
    v[HH] = now.hour % 12 ? now.hour % 12 : 12; v[MI] = now.min; v[AP] = now.hour >= 12;
    int sh = 21, sm = 0;
    if (sscanf(k_conf_get(c, "FIREWORKS_SHOW_TIME", "21:00"), "%d:%d", &sh, &sm) != 2) { sh = 21; sm = 0; }
    v[FH] = sh % 12 ? sh % 12 : 12; v[FM] = sm; v[FA] = sh >= 12;
    const char *m = k_conf_get(c, "FIREWORKS_MODE", "random");
    mode = 0;
    for (int i = 0; i < 4; i++) if (!strcmp(m, SCHEDULES[i].value)) mode = i;
    const char *r = k_conf_get(c, "FIREWORKS_EVERY_MIN", "15");
    rate = atoi(r) || !strcmp(r, "0") ? atoi(r) : 15;
    for (int s = 0; s < 2; s++) {                         /* (magicband.show_effects: rainbow-cycle is the crossfade now) */
        const char *x = k_conf_get(c, BAND_KEYS[s], BAND_DEFAULT[s]);
        if (!strcmp(x, "rainbow-cycle")) x = "crossfade";
        band[s] = -1;
        for (int i = 0; i < NEFFECTS; i++) if (!strcmp(x, EFFECTS[i].value)) band[s] = i;
        if (band[s] < 0) for (int i = 0; i < NEFFECTS; i++) if (!strcmp(BAND_DEFAULT[s], EFFECTS[i].value)) band[s] = i;
    }
    page = P_APP; demo = false; clock_changed = false; pressed = T(T_NONE, 0, 0);
    has_apps = !e->sim && kp_page("apps") == K_PAGE_SYSTEM;
    kit_device = kp_page("device") != K_PAGE_SYSTEM;
    columns(ROW_TRIP, 3, 78); columns(ROW_TODAY, 7, 78); columns(ROW_SHOW, 3, 226);
    load_theme();
    draw_page();

    /* the finger that opened Settings is never a press here: ignored while it's down, any press in the first second,
       and a press just after it lifts (a resistive screen can report a second one as it does) */
    int x = 0, y = 0;
    bool down = kp_touch(&x, &y), ignoring = down;
    double opened = e->now(), last_touch = opened, settled = opened + 1.0, repeat_at = -1;
    int result = R_NONE;
    while (result == R_NONE && e->running()) {
        const double t = e->now();
        int tx, ty; const bool d = kp_touch(&tx, &ty);
        if (d && !down && t < settled) ignoring = true;
        if (d != down || (d && (tx != x || ty != y))) {
            if (ignoring) { if (!d) { ignoring = false; if (settled < t + 0.3) settled = t + 0.3; } }
            else {
                last_touch = t;
                if (d && !down) {
                    x = tx; y = ty; pressed = hit(x, y);
                    printf("settings: press at (%d, %d)\n", x, y);
                    press(pressed);
                    repeat_at = is_arrow(pressed) ? t + REPEAT_DELAY : -1;
                } else if (!d) { const target_t was = pressed; pressed = T(T_NONE, 0, 0); repeat_at = -1; result = release(was, x, y); }
            }
            if (d) { x = tx; y = ty; }
            down = d;
        }
        if (repeat_at >= 0 && t >= repeat_at && is_arrow(pressed)) { repeat_at = t + REPEAT_EVERY; press(pressed); }
        vfx_ui_flush();
        if (t - last_touch > IDLE_SECS) result = R_CANCEL;
        e->tick();
    }
    if (page == P_BAND && result != R_SAVE) preview_band(NULL);
    if (opts_json) { k_json_free(opts_json); opts_json = NULL; } free(opts_text); opts_text = NULL;
    if (demo_out) *demo_out = demo;                                     /* (as Python: saved or not) */
    if (result == R_DEVICE || result == R_APPS) {                       /* the frame's own pages: they stop this app */
        message(result == R_DEVICE ? "Opening device settings..." : "Opening apps...", "one moment", 200, IVORY);
        vfx_ui_close();
        kp_open_page(result == R_DEVICE ? "device" : "apps");
        return CD_LEFT;
    }
    const bool saved = result == R_SAVE;
    if (saved) save();
    message(saved ? "Saved" : "No changes", demo ? "fireworks!" : "back to the countdown", 170, saved ? GOLD : IVORY);
    for (const double until = e->now() + 0.7; e->running() && e->now() < until;) e->tick();
    vfx_ui_close();
    return saved ? CD_SAVED : CD_CANCEL;
}
