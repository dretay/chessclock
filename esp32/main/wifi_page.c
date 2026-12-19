/* Device settings > WiFi: the networks in range, and a keyboard for the password. */
#include <stdio.h>
#include <string.h>
#include "kit_port.h"
#include "update.h"
#include "wifi.h"

#define BG 0x12151Cu
#define PANEL 0x1B2030u
#define BUTTON 0x303848u
#define KEY 0x262D3Cu
#define TEXT 0xF5F7FAu
#define FAINT 0x828C9Eu
#define ROWS 5

typedef struct { int x0, y0, x1, y1, what; } spot;
static spot spots[64]; static int nspots;
static kimg *im; static void (*show)(void); static uint32_t gold, gold_text;

static void spot_at(int x0, int y0, int x1, int y1, int what) { if (nspots < 64) spots[nspots++] = (spot){ x0, y0, x1, y1, what }; }
static void button(int x0, int y0, int x1, int y1, const char *s, uint32_t back, int what)
{
    k_rrect(im, x0, y0, x1, y1, 12, back);
    k_text(im, (x0 + x1) / 2.0f, (y0 + y1) / 2.0f, s, k_font(20, true), back == gold ? gold_text : TEXT, "mm");
    spot_at(x0, y0, x1, y1, what);
}
/* A press as it lands (typing is quick: not when it lifts, as elsewhere), but not the one that opened the page.
   0: none for secs */
static int press(double secs)
{
    static int x, y;
    static bool down = true;
    if (secs < 0) { down = true; return 0; }               /* (a page just opened) */
    for (const double until = kp_mono() + secs; kp_mono() < until; kp_sleep(0.015)) {
        const bool was = down;
        down = kp_touch(&x, &y);
        if (!down || was) continue;
        for (int i = 0; i < nspots; i++) if (x >= spots[i].x0 - 3 && x <= spots[i].x1 + 3 && y >= spots[i].y0 - 3 && y <= spots[i].y1 + 3) return spots[i].what;
    }
    return 0;
}

static void fitted(const char *s, int size, bool bold, int w, char *out, size_t cap)
{
    snprintf(out, cap, "%s", s);
    for (size_t n = strlen(out); n && k_textlength(k_font(size, bold), out) > w;) {
        do n--; while (n && ((unsigned char)s[n] & 0xC0) == 0x80);
        snprintf(out, cap, "%.*s\xE2\x80\xA6", (int)n, s);
    }
}
void wifi_label(char *out, int size)
{
    char ssid[33]; const int st = wifi_status(ssid, NULL);
    if (st == WIFI_ON) snprintf(out, (size_t)size, "%s", ssid);
    else if (st == WIFI_JOINING) snprintf(out, (size_t)size, "Connecting\xE2\x80\xA6");
    else if (st == WIFI_REFUSED) snprintf(out, (size_t)size, "Check the password");
    else snprintf(out, (size_t)size, "%s", st == WIFI_BROKEN ? "Not working" : st == WIFI_STARTING ? "Starting\xE2\x80\xA6" : "Not connected");
}

/* ---- the keyboard: false if cancelled */
enum { SHIFT = 200, SYMBOLS, DEL, SPACE, CANCEL, JOIN };
static bool type_password(const char *ssid, char *pw, size_t cap)
{
    static const char *const KEYS[3][4] = { { "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm" }, { "1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" },
                                            { "1234567890", "!@#$%^&*()", "-_=+[]{}\\", "|;:'\",." } };
    static const char *const MORE = "<>/?`~";                 /* (the symbols that didn't fit, where the space bar is) */
    int layer = 0; size_t n = 0; pw[0] = 0;
    press(-1);
    for (;;) {
        nspots = 0;
        k_fill(im, BG);
        char name[60], s[120]; fitted(ssid, 26, true, 440, name, sizeof name);
        snprintf(s, sizeof s, "Password for %s", name); k_text(im, 24, 34, s, k_font(26, true), TEXT, "lm");
        k_rrect(im, 20, 64, 780, 120, 12, PANEL);
        const char *seen = pw; const kfont *f = k_font(26, false);
        while (k_textlength(f, seen) > 700) seen++;          /* (its end, when it's long) */
        if (n) k_text(im, 40, 92, seen, f, TEXT, "lm"); else k_text(im, 40, 92, "at least 8 characters", k_font(20, false), FAINT, "lm");
        k_rect(im, 42 + k_textlength(f, seen), 76, 44 + k_textlength(f, seen), 108, gold);
        for (int r = 0; r < 4; r++) {
            const char *row = KEYS[layer][r]; const int keys = (int)strlen(row), x = 400 - keys * 38, y = 134 + r * 66;
            for (int k = 0; k < keys; k++) { char c[2] = { row[k], 0 }; button(x + k * 76 + 3, y, x + k * 76 + 73, y + 60, c, KEY, row[k]); }
        }
        button(20, 332, 128, 392, layer == 1 ? "SHIFT" : "Shift", layer == 1 ? gold : BUTTON, SHIFT);
        button(672, 332, 780, 392, "Delete", BUTTON, DEL);
        button(20, 408, 150, 464, "Cancel", BUTTON, CANCEL);
        button(160, 408, 260, 464, layer == 2 ? "abc" : "#+=", BUTTON, SYMBOLS);
        if (layer == 2) for (int k = 0; k < 6; k++) { char c[2] = { MORE[k], 0 }; button(270 + k * 58, 408, 324 + k * 58, 464, c, KEY, MORE[k]); }
        else button(270, 408, 618, 464, "space", KEY, SPACE);
        button(630, 408, 780, 464, "Join", n >= 8 ? gold : BUTTON, JOIN);
        show();
        const int k = press(120);
        if (!k || k == CANCEL) return false;
        if (k == JOIN) { if (n >= 8) return true; }
        else if (k == SHIFT) layer = layer == 1 ? 0 : 1;
        else if (k == SYMBOLS) layer = layer == 2 ? 0 : 2;
        else if (k == DEL) { if (n) pw[--n] = 0; }
        else if (n + 1 < cap) { pw[n++] = k == SPACE ? ' ' : (char)k; pw[n] = 0; if (layer == 1) layer = 0; }
    }
}

static void bars(int x, int y, int n)
{
    for (int i = 0; i < 4; i++) k_rect(im, x + i * 8, y + 10 - 6 * i - 6, x + i * 8 + 5, y + 12, i < n ? TEXT : BUTTON);
}
void wifi_page(kimg *screen, void (*present)(void), uint32_t accent, uint32_t accent_text)
{
    enum { BACK = 1, FORGET, AGAIN, MORE, UPDATES, PICK = 100 };
    static wifi_net_t nets[24];
    im = screen; show = present; gold = accent; gold_text = accent_text;
    int first = 0; char drawn[400] = "";
    press(-1);
    wifi_scan();
    for (const double opened = kp_mono(); kp_mono() - opened < 600;) {
        char ssid[33], ip[16], label[48], now[400];
        const int st = wifi_status(ssid, ip), n = wifi_networks(nets, 24);
        wifi_label(label, sizeof label);
        snprintf(now, sizeof now, "%d %d %d %s %s %s", st, n, first, ssid, ip, label);
        if (strcmp(now, drawn)) {                             /* (only when there's something new) */
            snprintf(drawn, sizeof drawn, "%s", now);
            nspots = 0;
            k_fill(im, BG);
            k_text(im, 400, 40, "WiFi", k_font(30, true), TEXT, "mm");
            char s[120];
            if (st == WIFI_BROKEN) snprintf(s, sizeof s, "The board's WiFi chip doesn't answer");
            else if (st == WIFI_ON) snprintf(s, sizeof s, "Connected to %s  \xC2\xB7  %s", ssid, ip);
            else if (st == WIFI_JOINING) snprintf(s, sizeof s, "Connecting to %s\xE2\x80\xA6", ssid);
            else if (st == WIFI_REFUSED) snprintf(s, sizeof s, "%s said no: is the password right? Tap it to try another", ssid);
            else snprintf(s, sizeof s, "%s", st == WIFI_STARTING ? "Starting\xE2\x80\xA6" : "Tap your network to join it");
            k_text(im, 400, 76, s, k_font(18, false), st == WIFI_ON ? gold : FAINT, "mm");
            for (int i = 0; i < ROWS && first + i < n; i++) {
                const wifi_net_t *w = &nets[first + i]; const int y = 100 + i * 60; const bool here = st != WIFI_OFF && !strcmp(w->ssid, ssid);
                k_rrect(im, 60, y, 740, y + 52, 12, here ? BUTTON : PANEL);
                char name[60]; fitted(w->ssid, 22, true, 420, name, sizeof name);
                k_text(im, 84, y + 26, name, k_font(22, true), here ? gold : TEXT, "lm");
                if (!w->locked) k_text(im, 660, y + 26, "open", k_font(16, false), FAINT, "rm");
                bars(684, y + 24, w->bars);
                spot_at(60, y, 740, y + 52, PICK + first + i);
            }
            if (n < 1 && st != WIFI_BROKEN) k_text(im, 400, 230, n < 0 ? "Looking for networks\xE2\x80\xA6" : "No networks in range", k_font(22, false), FAINT, "mm");
            button(24, 410, 184, 464, "\xE2\x80\xB9 Back", BUTTON, BACK);
            if (!update_unfinished()) button(600, 16, 776, 62, "Updates \xE2\x80\xBA", BUTTON, UPDATES);
            if (n > ROWS) button(204, 410, 364, 464, "More", BUTTON, MORE);
            if (n >= 0 && st != WIFI_BROKEN) button(384, 410, 564, 464, "Look again", BUTTON, AGAIN);
            if (ssid[0]) button(584, 410, 776, 464, "Forget", BUTTON, FORGET);
            show();
        }
        const int k = press(0.5);
        if (k == BACK) return;
        if (k == UPDATES) { update_page(im, show, accent, accent_text); drawn[0] = 0; press(-1); }
        if (k == MORE) first = first + ROWS < n ? first + ROWS : 0;
        else if (k == AGAIN) { first = 0; wifi_scan(); }
        else if (k == FORGET) wifi_forget();
        else if (k >= PICK && k - PICK < n) {
            const wifi_net_t w = nets[k - PICK]; char pw[65] = "";
            if (!w.locked || type_password(w.ssid, pw, sizeof pw)) wifi_join(w.ssid, pw);
            memset(pw, 0, sizeof pw);
            drawn[0] = 0; press(-1);
        }
    }
}
