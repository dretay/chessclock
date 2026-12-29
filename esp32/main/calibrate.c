/* The touch screen's calibration: five targets, touched one after the other; what the controller said for each, against
 * where it was, fitted (least squares) to x and y each a sum of the two readings and a constant. That covers the
 * controller's axes swapped or reversed, and its scale and offset, whichever the panel has. Then a dot follows the
 * finger, to see it's right: Done keeps it, Again starts again. Shown at the first start, and after the command
 * `calibrate`. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "calibrate.h"
#include "frame.h"
#include "kit_port.h"
#include "store.h"
#include "touch.h"

#define BG 0x12151Cu
#define BUTTON 0x303848u
#define TEXT 0xF5F7FAu
#define FAINT 0x828C9Eu
#define ACCENT 0xFFCD50u

static const int SPOT[5][2] = { { 70, 70 }, { 730, 70 }, { 730, 410 }, { 70, 410 }, { 400, 240 } };

static void target(kimg *im, int x, int y, uint32_t c)
{
    k_rect(im, x - 24, y - 1, x + 25, y + 2, c);
    k_rect(im, x - 1, y - 24, x + 2, y + 25, c);
    k_ellipse_outline(im, x - 14, y - 14, x + 15, y + 15, c, 3);
}
static void button(kimg *im, int x0, int y0, int x1, int y1, const char *s, uint32_t back, uint32_t fore)
{
    k_rrect(im, x0, y0, x1, y1, 12, back);
    k_text(im, (x0 + x1) / 2.0f, (y0 + y1) / 2.0f, s, k_font(20, true), fore, "mm");
}

/* One press, held still: the controller's average over it, after it has settled. False: let go too soon. */
static bool press(float *rx, float *ry)
{
    int x, y;
    while (touch_raw(&x, &y)) kp_sleep(0.02);                     /* (the last one lifted first) */
    while (!touch_raw(&x, &y)) kp_sleep(0.01);
    const double t0 = kp_mono(); double sx = 0, sy = 0; int n = 0;
    while (touch_raw(&x, &y)) {
        if (kp_mono() - t0 > 0.12) { sx += x; sy += y; n++; }
        kp_sleep(0.015);
    }
    if (n < 4) return false;
    *rx = (float)(sx / n); *ry = (float)(sy / n);
    return true;
}

/* least squares for v = a*rx + b*ry + c over the five: the normal equations, 3x3, by Cramer */
static bool fit(const float rx[5], const float ry[5], const float v[5], float out[3])
{
    double m[3][3] = { { 0 } }, r[3] = { 0 };
    for (int i = 0; i < 5; i++) {
        const double p[3] = { rx[i], ry[i], 1 };
        for (int j = 0; j < 3; j++) { r[j] += p[j] * v[i]; for (int k = 0; k < 3; k++) m[j][k] += p[j] * p[k]; }
    }
#define DET(a) ((a)[0][0] * ((a)[1][1] * (a)[2][2] - (a)[1][2] * (a)[2][1]) - (a)[0][1] * ((a)[1][0] * (a)[2][2] - (a)[1][2] * (a)[2][0]) + (a)[0][2] * ((a)[1][0] * (a)[2][1] - (a)[1][1] * (a)[2][0]))
    const double d = DET(m);
    if (fabs(d) < 1e-6) return false;
    for (int c = 0; c < 3; c++) {
        double t[3][3]; memcpy(t, m, sizeof t);
        for (int j = 0; j < 3; j++) t[j][c] = r[j];
        out[c] = (float)(DET(t) / d);
    }
    return true;
}

void calibrate_page(kimg *im, void (*show)(void))
{
    for (;;) {
        float rx[5], ry[5], vx[5], vy[5], cal[6]; bool again = false;
        for (int i = 0; i < 5 && !again; i++) {
            k_fill(im, BG);
            k_text(im, 400, 190, "Touch the centre of the target", k_font(30, true), TEXT, "mm");
            k_text(im, 400, 232, "and hold it there for a moment", k_font(20, false), FAINT, "mm");
            char n[16]; snprintf(n, sizeof n, "%d of 5", i + 1);
            k_text(im, 400, 290, n, k_font(18, false), FAINT, "mm");
            target(im, SPOT[i][0], SPOT[i][1], ACCENT);
            show();
            while (!press(&rx[i], &ry[i])) {}
            vx[i] = (float)SPOT[i][0]; vy[i] = (float)SPOT[i][1];
            printf("calibrate: %d,%d: the controller said %.0f,%.0f\n", SPOT[i][0], SPOT[i][1], rx[i], ry[i]);
        }
        /* how far each target is from where the fit puts its touch: a wrong touch shows up as one far off */
        float worst = 999;
        if (fit(rx, ry, vx, cal) && fit(rx, ry, vy, cal + 3)) {
            worst = 0;
            for (int i = 0; i < 5; i++) {
                const float dx = cal[0] * rx[i] + cal[1] * ry[i] + cal[2] - vx[i], dy = cal[3] * rx[i] + cal[4] * ry[i] + cal[5] - vy[i];
                const float e = sqrtf(dx * dx + dy * dy);
                worst = e > worst ? e : worst;
            }
        }
        printf("calibrate: x = %.4f rx %+.4f ry %+.1f, y = %.4f rx %+.4f ry %+.1f; the worst target %.0f px off\n",
               cal[0], cal[1], cal[2], cal[3], cal[4], cal[5], worst);
        if (worst > 30) {
            k_fill(im, BG);
            k_text(im, 400, 220, "Those didn't line up", k_font(30, true), TEXT, "mm");
            k_text(im, 400, 262, "Once more, as near the centres as you can", k_font(20, false), FAINT, "mm");
            show(); kp_sleep(2.5);
            continue;
        }
        touch_set_calibration(cal);                                  /* (in use now, saved only once it's kept) */
        /* to try it: a dot where the finger is */
        int dot_x = -1, dot_y = -1; bool down = true;
        for (bool redraw = true;; kp_sleep(0.02)) {
            int x, y;
            const bool on = kp_touch(&x, &y);
            if (on && (x != dot_x || y != dot_y)) { dot_x = x; dot_y = y; redraw = true; }
            if (on && !down) {
                if (x >= 230 && x <= 390 && y >= 390 && y <= 450) { again = true; break; }
                if (x >= 410 && x <= 570 && y >= 390 && y <= 450) break;
            }
            down = on;
            if (!redraw) continue;
            k_fill(im, BG);
            k_text(im, 400, 150, "Try it: touch anywhere", k_font(30, true), TEXT, "mm");
            k_text(im, 400, 192, "The dot should be under your finger", k_font(20, false), FAINT, "mm");
            for (int i = 0; i < 5; i++) target(im, SPOT[i][0], SPOT[i][1], BUTTON);
            if (dot_x >= 0) k_ellipse(im, dot_x - 12, dot_y - 12, dot_x + 13, dot_y + 13, ACCENT);
            button(im, 230, 390, 390, 450, "Again", BUTTON, TEXT);
            button(im, 410, 390, 570, 450, "Done", ACCENT, BG);
            show(); redraw = false;
        }
        while (kp_touch(&dot_x, &dot_y)) kp_sleep(0.02);
        if (again) { touch_set_calibration(NULL); continue; }
        touch_save_calibration();
        printf("calibrate: kept\n");
        return;
    }
}
