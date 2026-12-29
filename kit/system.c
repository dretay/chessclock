/*
 * The system's pages in C, for a platform without its own (a microcontroller: kp_page() says K_PAGE_KIT): Device
 * settings (today's date and time, the time zone, the day and night brightness) and Apps (the device's apps; a tap
 * starts one). Settings (k_settings) opens them in the app's own process. On the frame the system package's pages
 * (apps/system: device.py, picker.py) are used instead: they also have the WiFi, touch calibration, developer mode and
 * Get apps, which need Linux. These follow their layout, in the kit's look (k_page's).
 *
 * And the time zones' rules (the same 18 zones as the frame's Device settings), for a platform without zoneinfo.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"

/* ================================================================ time zones */
enum { R_NONE, R_US, R_EU, R_AU };
static const struct { const char *name, *label; int std_min, rule; } ZONES[] = {
    { "America/New_York", "US Eastern", -300, R_US },   { "America/Chicago", "US Central", -360, R_US },
    { "America/Denver", "US Mountain", -420, R_US },    { "America/Phoenix", "Arizona", -420, R_NONE },
    { "America/Los_Angeles", "US Pacific", -480, R_US }, { "America/Anchorage", "Alaska", -540, R_US },
    { "Pacific/Honolulu", "Hawaii", -600, R_NONE },     { "America/Halifax", "Atlantic", -240, R_US },
    { "America/Puerto_Rico", "Puerto Rico", -240, R_NONE }, { "America/Mexico_City", "Mexico City", -360, R_NONE },
    { "Etc/UTC", "UTC", 0, R_NONE },                    { "Europe/London", "London", 0, R_EU },
    { "Europe/Paris", "Paris", 60, R_EU },              { "Europe/Athens", "Athens", 120, R_EU },
    { "Asia/Dubai", "Dubai", 240, R_NONE },             { "Asia/Shanghai", "Shanghai", 480, R_NONE },
    { "Asia/Tokyo", "Tokyo", 540, R_NONE },             { "Australia/Sydney", "Sydney", 600, R_AU },
};
#define NZONES (int)(sizeof ZONES / sizeof ZONES[0])

int k_zones(void) { return NZONES; }
const char *k_zone_name(int i) { return i >= 0 && i < NZONES ? ZONES[i].name : ""; }
const char *k_zone_label(const char *zone)
{
    for (int i = 0; i < NZONES; i++) if (!strcmp(ZONES[i].name, zone)) return ZONES[i].label;
    const char *s = strrchr(zone, '/');
    return s ? s + 1 : zone;
}

static int year_of(double utc)
{
    int64_t z = (int64_t)floor(utc / 86400.0) + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    return (int)(yoe + era * 400) + (mp >= 10);
}
static int64_t weekday0(int64_t day) { return ((day % 7) + 10) % 7; }            /* 0 Monday */
static int64_t nth_sunday(int y, int m, int n)                                    /* the nth Sunday of the month */
{
    int64_t d = k_days_from_civil(y, m, 1);
    return d + (6 - weekday0(d) + 7) % 7 + 7 * (n - 1);
}
static int64_t last_sunday(int y, int m)
{
    int64_t d = k_days_from_civil(y + (m == 12), m % 12 + 1, 1) - 1;              /* (the month's last day) */
    return d - (weekday0(d) + 1) % 7;
}

bool k_zone_offset(const char *zone, double utc, int *secs)
{
    int i = 0;
    while (i < NZONES && strcmp(ZONES[i].name, zone)) i++;
    if (i == NZONES) return false;
    const int std = ZONES[i].std_min * 60, y = year_of(utc + std);
    bool dst = false;
    switch (ZONES[i].rule) {
    case R_US:   /* the second Sunday of March 2:00 standard time to the first Sunday of November 2:00 daylight */
        dst = utc >= (double)nth_sunday(y, 3, 2) * 86400 + 7200 - std && utc < (double)nth_sunday(y, 11, 1) * 86400 + 7200 - (std + 3600);
        break;
    case R_EU:   /* the last Sunday of March to the last Sunday of October, 1:00 UTC */
        dst = utc >= (double)last_sunday(y, 3) * 86400 + 3600 && utc < (double)last_sunday(y, 10) * 86400 + 3600;
        break;
    case R_AU:   /* (the south: the first Sunday of October 2:00 standard to the first Sunday of April 3:00 daylight) */
        dst = utc < (double)nth_sunday(y, 4, 1) * 86400 + 10800 - (std + 3600) || utc >= (double)nth_sunday(y, 10, 1) * 86400 + 7200 - std;
        break;
    }
    *secs = std + (dst ? 3600 : 0);
    return true;
}

/* ================================================================ drawing (k_page's look) */
#define PAGE_BG 0x12151Cu
#define PANEL 0x1B2030u
#define BUTTON_LOW 0x303848u
#define SPIN 0x262D3Cu
#define TEXT 0xF5F7FAu
#define FAINT 0x828C9Eu
#define MAXBOX 64

typedef struct {                       /* a page being drawn: its tap targets */
    kimg *im; uint32_t accent, accent_text;
    int n, box[MAXBOX][4], what[MAXBOX];
} kpg;

static void target(kpg *p, int x0, int y0, int x1, int y1, int what)
{
    if (p->n == MAXBOX) return;
    int *b = p->box[p->n]; b[0] = x0; b[1] = y0; b[2] = x1; b[3] = y1; p->what[p->n++] = what;
}
static void title(kpg *p, const char *s)
{
    k_fill(p->im, PAGE_BG);
    k_text(p->im, KIT_W / 2, 40, s, k_font(30, true), TEXT, "mm");
}
static void panel(kpg *p, int x0, int y0, int x1, int y1) { k_rrect(p->im, x0, y0, x1, y1, 16, PANEL); }
/* a button: gold (the accent) or not; a target */
static void button(kpg *p, int x0, int y0, int x1, int y1, const char *label, bool gold, int what)
{
    k_rrect(p->im, x0, y0, x1, y1, 14, gold ? p->accent : BUTTON_LOW);
    k_text(p->im, (x0 + x1) / 2.0f, (y0 + y1) / 2.0f, label, k_font(y1 - y0 >= 50 ? 22 : 18, true), gold ? p->accent_text : TEXT, "mm");
    if (what) target(p, x0, y0, x1, y1, what);
}
/* a choice among others: the one chosen in the accent */
static void chip(kpg *p, int x0, int y0, int x1, int y1, const char *label, bool on, int what)
{
    k_rrect(p->im, x0, y0, x1, y1, 10, on ? p->accent : SPIN);
    k_text(p->im, (x0 + x1) / 2.0f, (y0 + y1) / 2.0f, label, k_font(18, true), on ? p->accent_text : TEXT, "mm");
    target(p, x0, y0, x1, y1, what);
}
static void arrow(kimg *im, float cx, float cy, bool up)
{
    const float d = up ? -1 : 1, xy[6] = { cx - 13, cy - 7 * d, cx + 13, cy - 7 * d, cx, cy + 8 * d };
    k_poly(im, xy, 3, 0xC8CCD4u);
}

/* the taps on a page (k_taps_poll), its what; 0: a minute untouched */
static int tap(kpg *p, void (*show)(void))
{
    show();
    ktaps t; k_taps_start(&t);
    double opened = k_now();
    while (k_now() - opened < 60) {
        if (k_sim > 0) return 0;
        int k = k_taps_poll(&t, p->box, p->n);
        if (k >= 0) return p->what[k];
        kp_sleep(0.03);
    }
    return 0;
}

/* ================================================================ Device settings */
static const char *MONTHS[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
static const int DAY_CHOICES[] = { 25, 50, 75, 100 }, NIGHT_CHOICES[] = { 10, 25, 50, 75 };
enum { W_CANCEL = 1, W_SAVE, W_DISPLAY, W_ZONE, W_BACK, W_MORE, W_BY_CLOCK, W_BY_ROOM, W_SPIN = 100, W_DAY = 200, W_NIGHT = 300, W_PICK = 400 };
/* the date and time's columns: month, day, year, hour, minute, AM/PM (x, width) */
static const int COL_X[6] = { 182, 290, 378, 514, 602, 690 }, COL_W[6] = { 100, 80, 106, 80, 80, 80 };

typedef struct { int v[6]; bool changed; } kclock;          /* v: month 1-12, day, year, hour 1-12, minute, pm */
static int month_days(int y, int m) { static const int d[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
                                      return m == 2 && (y % 4 == 0 && (y % 100 || y % 400 == 0)) ? 29 : d[m - 1]; }

static void spin(kclock *c, int col, int d)
{
    static const int lo[6] = { 1, 1, 2024, 1, 0, 0 }, hi[6] = { 12, 31, 2099, 12, 59, 1 };
    int top = col == 1 ? month_days(c->v[2], c->v[0]) : hi[col];
    int n = top - lo[col] + 1;
    c->v[col] = lo[col] + ((c->v[col] - lo[col] + d) % n + n) % n;
    if (c->v[1] > month_days(c->v[2], c->v[0])) c->v[1] = month_days(c->v[2], c->v[0]);
    c->changed = true;
}

static void hours_text(char *s, int size, const char *t, const char *dflt)
{
    int h = 0, m = 0;
    if (!t || sscanf(t, "%d:%d", &h, &m) != 2) sscanf(dflt, "%d:%d", &h, &m);
    if (m) snprintf(s, (size_t)size, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
    else snprintf(s, (size_t)size, "%d %s", h % 12 ? h % 12 : 12, h < 12 ? "AM" : "PM");
}

kpage k_device_more;
static void draw_main(kpg *p, const kclock *c, const char *zone)
{
    title(p, "Device settings");
    panel(p, 20, 78, 780, 226);
    k_text(p->im, 40, 146, "Today", k_font(24, true), TEXT, "ls");
    k_text(p->im, 40, 172, "date & time", k_font(15, false), FAINT, "ls");
    for (int i = 0; i < 6; i++) {
        int x0 = COL_X[i], x1 = x0 + COL_W[i];
        k_rrect(p->im, x0, 88, x1, 216, 12, SPIN);
        char s[8];
        if (i == 0) snprintf(s, sizeof s, "%s", MONTHS[c->v[0] - 1]);
        else if (i == 4) snprintf(s, sizeof s, "%02d", c->v[4]);
        else if (i == 5) snprintf(s, sizeof s, "%s", c->v[5] ? "PM" : "AM");
        else snprintf(s, sizeof s, "%d", c->v[i]);
        k_text(p->im, (x0 + x1) / 2.0f, 152, s, k_font(32, true), TEXT, "mm");
        arrow(p->im, (x0 + x1) / 2.0f, 106, true); arrow(p->im, (x0 + x1) / 2.0f, 198, false);
        target(p, x0, 88, x1, 150, W_SPIN + i * 2);           /* (up) */
        target(p, x0, 154, x1, 216, W_SPIN + i * 2 + 1);      /* (down) */
    }
    panel(p, 20, 236, 780, 316);
    k_text(p->im, 40, 284, "Time zone", k_font(22, true), TEXT, "ls");
    k_rrect(p->im, 182, 248, 764, 304, 12, SPIN);
    k_text(p->im, 204, 276, k_zone_label(zone), k_font(22, true), p->accent, "lm");
    k_text(p->im, 744, 276, "\xE2\x80\xBA", k_font(26, true), TEXT, "rm");
    target(p, 182, 248, 764, 304, W_ZONE);
    if (k_device_more.name) {
        char v[64]; k_device_more.value(v, sizeof v);
        panel(p, 20, 324, 780, 392);
        k_text(p->im, 40, 366, k_device_more.name, k_font(22, true), TEXT, "ls");
        k_rrect(p->im, 182, 332, 764, 384, 12, SPIN);
        k_text(p->im, 204, 358, v, k_font(22, true), p->accent, "lm");
        k_text(p->im, 744, 358, "\xE2\x80\xBA", k_font(26, true), TEXT, "rm");
        target(p, 182, 332, 764, 384, W_MORE);
    }
    button(p, 24, 404, 184, 458, "Cancel", false, W_CANCEL);
    button(p, 300, 410, 500, 452, "Display \xE2\x80\xBA", false, W_DISPLAY);
    button(p, 616, 404, 776, 458, "Save", true, W_SAVE);
}

static void draw_display(kpg *p, const int bright[2], const kconf *dev, bool room)
{
    title(p, "Display");
    panel(p, 20, 78, 780, 262);
    char sub[48], a[16], b[16];
    hours_text(a, sizeof a, k_conf_get(dev, "NIGHT_START", NULL), "21:00");
    hours_text(b, sizeof b, k_conf_get(dev, "NIGHT_END", NULL), "7:00");
    snprintf(sub, sizeof sub, "%s to %s", a, b);
    const char *label[2] = { "Daytime", "Night" }, *subs[2] = { room ? "in a bright room" : "brightness", room ? "a dark room" : sub };
    for (int r = 0; r < 2; r++) {
        int y = 96 + r * 84;
        k_text(p->im, 40, y + 28, label[r], k_font(22, true), TEXT, "ls");
        k_text(p->im, 40, y + 50, subs[r], k_font(15, false), FAINT, "ls");
        for (int i = 0; i < 4; i++) {
            const int v = (r ? NIGHT_CHOICES : DAY_CHOICES)[i], x0 = 236 + i * 134;
            char s[8]; snprintf(s, sizeof s, "%d%%", v);
            chip(p, x0, y, x0 + 122, y + 52, s, bright[r] == v, (r ? W_NIGHT : W_DAY) + i);
        }
    }
    int below = 300;
    if (kp_has_room_light()) {                               /* (night, and how bright, from the room's light: the camera) */
        panel(p, 20, 272, 780, 352);
        k_text(p->im, 40, 306, "Night and brightness", k_font(22, true), TEXT, "ls");
        k_text(p->im, 40, 328, "by the room: the camera (no picture is kept)", k_font(15, false), FAINT, "ls");
        chip(p, 420, 286, 594, 338, "By the clock", !room, W_BY_CLOCK);
        chip(p, 604, 286, 766, 338, "By the room", room, W_BY_ROOM);
        below = 378;
    }
    k_text(p->im, KIT_W / 2, below, "every app shares these", k_font(16, false), FAINT, "mm");
    button(p, 24, 404, 224, 458, "\xE2\x80\xB9 Back", false, W_BACK);
}

static void draw_zones(kpg *p, const char *zone)
{
    title(p, "Time zone");
    panel(p, 20, 74, 780, 394);
    for (int i = 0; i < NZONES; i++) {
        int c = i % 3, r = i / 3, x0 = 36 + c * 245, y0 = 90 + r * 50;
        chip(p, x0, y0, x0 + 237, y0 + 42, ZONES[i].label, !strcmp(zone, ZONES[i].name), W_PICK + i);
    }
    button(p, 24, 404, 224, 458, "\xE2\x80\xB9 Back", false, W_BACK);
}

static int closest(const int *choices, int v)
{
    int best = 0;
    for (int i = 1; i < 4; i++) if (abs(choices[i] - v) < abs(choices[best] - v)) best = i;
    return choices[best];
}

void k_device_page(kimg *screen, void (*show)(void), uint32_t accent, uint32_t accent_text)
{
    kimg *fine = k_fine ? k_fine() : NULL;
    if (fine) { screen = fine; show = k_fine_show; }
    static kpg pg; kpg *p = &pg;                              /* (64 boxes: not on a small stack) */
    p->im = screen; p->accent = accent; p->accent_text = accent_text;
    static kconf dev; k_conf_read(&dev, "../device.conf");
    ktm now; k_local(k_wall(), &now);
    kclock c = { { now.mon, now.mday, now.year, now.hour % 12 ? now.hour % 12 : 12, now.min, now.hour >= 12 }, false };
    char zone[48]; snprintf(zone, sizeof zone, "%s", kp_zone()[0] ? kp_zone() : "Etc/UTC");
    const int was[2] = { atoi(k_conf_get(&dev, "DAY_BRIGHTNESS", "100")), atoi(k_conf_get(&dev, "NIGHT_BRIGHTNESS", "25")) };
    int bright[2] = { closest(DAY_CHOICES, was[0]), closest(NIGHT_CHOICES, was[1]) };
    const bool room_was = !strcmp(k_conf_get(&dev, "ROOM_LIGHT", "off"), "on"); bool room = room_was;
    int page = 0;                                             /* 0 the main one, 1 Display, 2 the zones */
    for (;;) {
        p->n = 0;
        if (page == 0) draw_main(p, &c, zone); else if (page == 1) draw_display(p, bright, &dev, room); else draw_zones(p, zone);
        int w = tap(p, show);
        if (w >= W_SPIN && w < W_SPIN + 12) { int col = (w - W_SPIN) / 2; spin(&c, col, (w - W_SPIN) % 2 ? -1 : 1); }
        else if (w >= W_DAY && w < W_DAY + 4) { bright[0] = DAY_CHOICES[w - W_DAY]; kp_backlight(bright[0]); }
        else if (w >= W_NIGHT && w < W_NIGHT + 4) { bright[1] = NIGHT_CHOICES[w - W_NIGHT]; kp_backlight(bright[1]); }
        else if (w >= W_PICK && w < W_PICK + NZONES) {
            snprintf(zone, sizeof zone, "%s", ZONES[w - W_PICK].name); page = 0;
            int off; double wall = k_wall();
            if (!c.changed && k_zone_offset(zone, wall, &off)) {     /* (the time not set by hand: now, in that zone) */
                ktm t; k_local(wall + off - kp_utc_offset(wall), &t);
                c.v[0] = t.mon; c.v[1] = t.mday; c.v[2] = t.year; c.v[3] = t.hour % 12 ? t.hour % 12 : 12; c.v[4] = t.min; c.v[5] = t.hour >= 12;
            }
        }
        else if (w == W_BY_CLOCK || w == W_BY_ROOM) room = w == W_BY_ROOM;
        else if (w == W_DISPLAY) page = 1;
        else if (w == W_ZONE) page = 2;
        else if (w == W_MORE) k_device_more.open(screen, show, accent, accent_text);
        else if (w == W_BACK) page = 0;
        else if (w == W_SAVE) {
            if (strcmp(zone, kp_zone())) kp_set_zone(zone);
            if (c.changed) {                                  /* (the time shown, in the zone chosen) */
                int h = c.v[3] % 12 + (c.v[5] ? 12 : 0);
                double local = (double)k_days_from_civil(c.v[2], c.v[0], c.v[1]) * 86400 + h * 3600 + c.v[4] * 60;
                int off;
                if (k_zone_offset(zone, local, &off)) k_zone_offset(zone, local - off, &off);   /* (again: the offset then) */
                else off = kp_utc_offset(local);
                kp_set_utc(local - off);
                printf("device: the clock set to %04d-%02d-%02d %02d:%02d %s\n", c.v[2], c.v[0], c.v[1], h, c.v[4], zone);
            }
            char s[8];
            if (bright[0] != was[0]) { snprintf(s, sizeof s, "%d", bright[0]); k_conf_set(&dev, "../device.conf", "DAY_BRIGHTNESS", s); }
            if (bright[1] != was[1]) { snprintf(s, sizeof s, "%d", bright[1]); k_conf_set(&dev, "../device.conf", "NIGHT_BRIGHTNESS", s); }
            if (room != room_was) k_conf_set(&dev, "../device.conf", "ROOM_LIGHT", room ? "on" : "off");
            break;
        }
        else break;                                           /* (Cancel, or a minute untouched) */
    }
    k_conf_read(&dev, "../device.conf");                     /* (the backlight as saved: day or night) */
    kp_backlight(k_brightness(&dev, k_wall(), atoi(k_conf_get(&dev, "DAY_BRIGHTNESS", "100")), atoi(k_conf_get(&dev, "NIGHT_BRIGHTNESS", "25"))));
}

/* ================================================================ Apps */
#define ICON_W 240
#define ICON_H 144
enum { A_BACK = 1, A_MORE, A_UPDATES, A_APP = 100 };

static void draw_apps(kpg *p, const kpapp *apps, int n, int first, const char *cur, uint32_t *icon)
{
    title(p, "Apps");
    button(p, 646, 18, 776, 64, "\xE2\x80\xB9 Back", false, A_BACK);
    if (kp_updates_page(p->im, NULL, 0, 0, false)) button(p, 466, 18, 630, 64, "Updates \xE2\x80\xBA", false, A_UPDATES);   /* (where the frames' Get apps is) */
    int shown = n - first < 6 ? n - first : 6, pages = (n + 5) / 6;
    if (pages > 1) { char s[32]; snprintf(s, sizeof s, "More  %d/%d", first / 6 + 1, pages); button(p, 24, 18, 174, 64, s, false, A_MORE); }
    const int gap = 20, x0 = (KIT_W - 3 * ICON_W - 2 * gap) / 2, top = shown > 3 ? 92 : (KIT_H - ICON_H) / 2 - 10;
    for (int i = 0; i < shown; i++) {
        const kpapp *a = &apps[first + i];
        int x = x0 + (i % 3) * (ICON_W + gap), y = top + (i / 3) * 196;
        bool here = !strcmp(a->id, cur);
        k_rrect(p->im, x - 3, y - 3, x + ICON_W + 3, y + ICON_H + 3, 16, here ? p->accent : 0x3A4254u);
        kimg card = k_sub(p->im, x, y, ICON_W, ICON_H);
        if (icon && kp_app_icon(a->id, icon)) { kimg src = k_view(icon, ICON_W, ICON_H, ICON_W); k_paste(&card, &src, 0, 0); }
        else { k_rrect(p->im, x, y, x + ICON_W - 1, y + ICON_H - 1, 14, PANEL);
               k_text(p->im, x + ICON_W / 2.0f, y + ICON_H / 2.0f, a->name, k_font(22, true), TEXT, "mm"); }
        k_text(p->im, x + ICON_W / 2.0f, y + ICON_H + 30, a->name, k_font(20, true), here ? p->accent : TEXT, "ms");
        target(p, x - gap / 2, y - 12, x + ICON_W + gap / 2, y + 184, A_APP + first + i);
    }
}

void k_apps_page(kimg *screen, void (*show)(void), uint32_t accent, uint32_t accent_text)
{
    kimg *fine = k_fine ? k_fine() : NULL;
    if (fine) { screen = fine; show = k_fine_show; }
    static kpg pg; kpg *p = &pg;
    p->im = screen; p->accent = accent; p->accent_text = accent_text;
    kpapp apps[48]; int n = kp_apps(apps, 48);
    const char *cur = kp_current_app();
    uint32_t *icon = malloc(sizeof *icon * ICON_W * ICON_H);  /* (an app's picture, one at a time) */
    int first = 0;
    for (;;) {
        p->n = 0;
        draw_apps(p, apps, n, first, cur, icon);
        int w = tap(p, show);
        if (w == A_MORE) { first = first + 6 < n ? first + 6 : 0; continue; }
        if (w == A_UPDATES) { kp_updates_page(screen, show, accent, accent_text, true); continue; }
        if (w >= A_APP && w < A_APP + n && strcmp(apps[w - A_APP].id, cur)) {
            const kpapp *a = &apps[w - A_APP];
            k_rrect_blend(screen, KIT_W / 2 - 230, KIT_H / 2 - 50, KIT_W / 2 + 230, KIT_H / 2 + 50, 18, 0x080E1Eu, 240);
            char s[64]; snprintf(s, sizeof s, "Starting %s", a->name);
            k_text(screen, KIT_W / 2, KIT_H / 2, s, k_font(24, true), TEXT, "mm");
            show();
            free(icon);
            kp_run_app(a->id);                                /* (this app stops: it doesn't come back) */
            return;
        }
        break;                                                /* (Back, the app running, or a minute untouched) */
    }
    free(icon);
}
