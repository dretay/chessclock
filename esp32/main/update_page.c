/* Settings > Apps > Updates, and the page a new firmware shows until its pictures are there. */
#include <stdio.h>
#include <string.h>
#include "kit_port.h"
#include "port.h"
#include "apps.h"
#include "update.h"
#include "wifi.h"

#define BG 0x12151Cu
#define PANEL 0x1B2030u
#define BUTTON 0x303848u
#define TEXT 0xF5F7FAu
#define FAINT 0x828C9Eu

static void button(kimg *im, int x0, int y0, int x1, int y1, const char *s, uint32_t back, uint32_t fore)
{
    k_rrect(im, x0, y0, x1, y1, 12, back);
    k_text(im, (x0 + x1) / 2.0f, (y0 + y1) / 2.0f, s, k_font(20, true), fore, "mm");
}
static void bar(kimg *im, int y, int percent, uint32_t color)
{
    k_rrect(im, 120, y, 680, y + 16, 8, BUTTON);
    if (percent > 2) k_rrect(im, 120, y, 120 + 560 * percent / 100, y + 16, 8, color);
}
static bool pressed(int *x, int *y, double secs, bool *down)         /* a press as it lands */
{
    for (const double until = kp_mono() + secs; kp_mono() < until; kp_sleep(0.02)) {
        const bool was = *down;
        *down = kp_touch(x, y);
        if (*down && !was) return true;
    }
    return false;
}
#define IN(x0, y0, x1, y1) (x >= (x0) && x <= (x1) && y >= (y0) && y <= (y1))

void update_page(kimg *im, void (*show)(void), uint32_t accent, uint32_t accent_text)
{
    bool down = true; char drawn[300] = "";
    upd_status_t s; update_status(&s);
    if (s.state == UPD_IDLE || s.state == UPD_NEWEST || s.state == UPD_FAILED) update_check();
    for (const double opened = kp_mono(); kp_mono() - opened < 900;) {
        update_status(&s);
        const bool on = update_is_auto(), busy = s.state == UPD_LOADING || s.state == UPD_RESTARTS;
        char now[300]; snprintf(now, sizeof now, "%d %d %d %s %s", s.state, s.percent, on, s.next, s.why);
        if (strcmp(now, drawn)) {
            strcpy(drawn, now);
            char t[160];
            k_fill(im, BG);
            k_text(im, 400, 40, "Updates", k_font(30, true), TEXT, "mm");
            k_rrect(im, 60, 84, 740, 304, 14, PANEL);
            snprintf(t, sizeof t, "Version %s", s.version); k_text(im, 400, 122, t, k_font(20, false), FAINT, "mm");
            switch (s.state) {
            case UPD_NEWEST: snprintf(t, sizeof t, "It's the newest"); break;
            case UPD_THERE: snprintf(t, sizeof t, "Version %s is available", s.next); break;
            case UPD_LOADING: snprintf(t, sizeof t, "Downloading version %s", s.next); break;
            case UPD_RESTARTS: snprintf(t, sizeof t, "Starting it\xE2\x80\xA6"); break;
            case UPD_FAILED: snprintf(t, sizeof t, "That didn't work"); break;
            case UPD_TRYING: snprintf(t, sizeof t, "Trying this version out"); break;
            default: snprintf(t, sizeof t, "Looking\xE2\x80\xA6");
            }
            k_text(im, 400, 176, t, k_font(28, true), s.state == UPD_THERE ? accent : TEXT, "mm");
            if (busy) bar(im, 226, s.state == UPD_RESTARTS ? 100 : s.percent, accent);
            else if (s.state == UPD_THERE) button(im, 280, 218, 520, 276, "Install", accent, accent_text);
            else if (s.state == UPD_FAILED) k_text(im, 400, 236, s.why, k_font(18, false), FAINT, "mm");
            else if (s.state == UPD_TRYING) k_text(im, 400, 236, "it's kept once it has reached the internet", k_font(18, false), FAINT, "mm");
            k_rrect(im, 60, 320, 740, 388, 14, PANEL);
            k_text(im, 84, 354, "By itself, at night", k_font(22, true), TEXT, "lm");
            button(im, 600, 330, 724, 378, on ? "On" : "Off", on ? accent : BUTTON, on ? accent_text : TEXT);
            if (!busy) button(im, 24, 410, 184, 464, "\xE2\x80\xB9 Back", BUTTON, TEXT);
            if (s.state == UPD_NEWEST || s.state == UPD_FAILED) button(im, 600, 410, 776, 464, "Look again", BUTTON, TEXT);
            show();
        }
        int x, y;
        if (!pressed(&x, &y, 0.3, &down) || busy) continue;
        if (IN(20, 400, 190, 470)) return;
        if (s.state == UPD_THERE && IN(270, 210, 530, 284)) update_install();
        else if ((s.state == UPD_NEWEST || s.state == UPD_FAILED) && IN(590, 400, 780, 470)) update_check();
        else if (IN(590, 322, 740, 386)) { update_auto(!on); port_set_device("AUTO_UPDATE", on ? "off" : "on"); }
    }
}

void update_finish_page(kimg *im, void (*show)(void))
{
    bool down = true; char drawn[400] = "";
    const char *in = update_installed(); const app_t *back = NULL;
    for (int i = 0; in && i < NAPPS; i++) if (!strcmp(APPS[i].id, in) && &APPS[i] != app) back = &APPS[i];
    for (;;) {
        upd_status_t s; update_status(&s);
        char ssid[33], now[400]; const int w = wifi_status(ssid, NULL);
        snprintf(now, sizeof now, "%d %d %d %s %s", s.state, s.percent, w, ssid, s.why);
        if (strcmp(now, drawn)) {
            strcpy(drawn, now);
            char t[160]; snprintf(t, sizeof t, "for %s", app->name);
            k_fill(im, BG);
            k_text(im, 400, 150, "Getting the pictures", k_font(34, true), TEXT, "mm");
            k_text(im, 400, 200, t, k_font(20, false), FAINT, "mm");
            bar(im, 240, s.state == UPD_PICTURES ? s.percent : 0, 0xFFCD50);
            /* (just started: it's joining the network it knows, a few seconds) */
            const char *why = w == WIFI_ON ? s.state == UPD_PICTURES && s.percent ? "" : s.why
                            : w == WIFI_BROKEN ? "The WiFi chip doesn't answer: turn it off and on"
                            : w == WIFI_OFF ? "No WiFi network is set up: WiFi \xE2\x80\xBA"
                            : w == WIFI_REFUSED ? "The network refused its password: WiFi \xE2\x80\xBA"
                            : "Connecting to WiFi\xE2\x80\xA6";
            k_text(im, 400, 290, why, k_font(18, false), FAINT, "mm");
            if (back) {                                           /* (the app whose pictures are there: while there's no WiFi) */
                char b[80]; snprintf(b, sizeof b, "\xE2\x80\xB9 %s", back->name);
                button(im, 130, 350, 390, 404, b, BUTTON, TEXT);
                button(im, 410, 350, 670, 404, "WiFi \xE2\x80\xBA", BUTTON, TEXT);
            } else button(im, 320, 350, 480, 404, "WiFi \xE2\x80\xBA", BUTTON, TEXT);
            show();
        }
        int x, y;
        if (!pressed(&x, &y, 0.3, &down)) continue;
        if (back && IN(120, 340, 400, 414)) kp_run_app(back->id);
        else if (back ? IN(400, 340, 680, 414) : IN(310, 340, 490, 414)) { wifi_page(im, show, 0xFFCD50, 0x10141E); drawn[0] = 0; down = true; }
    }
}
