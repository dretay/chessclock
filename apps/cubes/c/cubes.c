/*
 * Cube school, in C (ported from cubes.py): twisty puzzles solved step by step on the screen, with the method
 * explained as it goes.
 *
 * The left of the screen is the puzzle, turning (drawn by fx/cubefx.c); the right is the lesson: which step of the
 * method this is and what it's for, the caption for what's happening now, and the turns it takes as chips, the one
 * turning lit. It plays by itself: scramble, solve, celebrate, again.
 *
 * Touch: a tap pauses (and shows prev / play / next: step back or on a part at a time, the turns run backwards or
 * forwards); a tap on the cube while paused plays on. Press and hold two seconds for Settings (the wizard, puzzles,
 * methods, speed, the clock; Device settings and Apps, the system's).
 *
 * The puzzles, their solvers and the lessons: puz.c (and the solvers it calls, each matching the Python's turn for
 * turn: tools/check_solve.c). The next lesson is worked out while this one plays (a thread: a 4x4 takes the frame a
 * second or two).
 *
 * On a desktop: CUBES_FB the screen (a plain file, 800x480 XRGB); APP_SIM=SECS simulated time (no waiting), then
 * exit; APP_SEED the scrambles' random seed (CUBES_SIM and CUBES_SEED too, as the Python's tools/snap.py sets).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"
#include "puz.h"
#include "../fx/cubefx.h"
#if !defined(KIDS_APP) || defined(KIDS_THREADS)         /* (a microcontroller: where it has threads, the ESP32) */
#include <pthread.h>
#define THREADS 1
#endif
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#define W 800
#define H 480
#define FRAME_SECS (1.0 / 25)

/* colours */
#define BG_TOP 0x30394a
#define BG_BOTTOM 0x0c0e13
#define PANEL 0x181c26
#define TEXT 0xf5f7fa
#define DIM 0xc8ceda
#define FAINT 0x828c9e
#define GOLD 0xffc400
#define GOLD_TEXT 0x141418
#define CHIP 0x3a4252
#define CHIP_DONE 0x242a36
#define CHIP_DONE_TEXT 0x707888
#define GREEN 0x5abe78
#define HEAD_TEXT 0x96a0b2
#define DOT_OFF 0x3c4454
#define BUTTON 0x303848
#define BUTTON_HI 0x3e485c
#define PAGE_BG 0x12151c
#define MOVE_WORDS 0xbec6d4

/* the layout: the puzzle on the left, the lesson's panel on the right */
static const int CUBE_BOX[4] = { 0, 98, 470, 422 };          /* (below the clock) */
#define CUBE_CX 238
#define CUBE_CY 250
static const int CLOCK_BOX[4] = { 18, 14, 300, 92 };         /* the time, as a speedcube timer's display */
static const int HOLD_BAR[4] = { 99, 100, 219, 103 };        /* press and hold: a bar fills under the clock */
#define PX0 470
#define PY0 14
#define PX1 786
#define PY1 466
#define TX (PX0 + 22)                                        /* the panel's text's left edge */
#define TW (PX1 - 22 - TX)                                   /* and width */
static const int AREA_HEAD[4] = { PX0 + 6, 22, PX1 - 6, 226 };
static const int AREA_CAPTION[4] = { PX0 + 6, 226, PX1 - 6, 272 };
static const int AREA_CHIPS[4] = { PX0 + 6, 274, PX1 - 6, 378 };
static const int AREA_DOTS[4] = { PX0 + 6, 380, PX1 - 6, 410 };
static const int AREA_CONTROLS[4] = { PX0 + 6, 410, PX1 - 6, 462 };
static const int AREA_MOVE[4] = { 20, 424, 466, 476 };

/* speeds: a move, a whole-puzzle turn, the gap after a move, a step's reading time, a part's */
static const char *const SPEED_KEYS[4] = { "slow", "normal", "fast", "veryfast" };
static const char *const SPEED_LABELS[4] = { "Slow", "Normal", "Fast", "Very fast" };
static const double SPEEDS[4][5] = { { 1.3, 1.6, 0.6, 9.0, 2.2 }, { 0.85, 1.1, 0.35, 6.0, 1.5 }, { 0.5, 0.7, 0.18, 4.0, 0.9 },
                                     { 0.26, 0.36, 0.08, 2.5, 0.5 } };
#define SCRAMBLE_MOVE 0.16
#define SEEK_MOVE 0.14
#define WIZARD_SECS 30                                       /* a wizard page with nothing picked: back to the loop */
#define WIZARD_END_SECS 60                                   /* solved: Again or Done, this long */
#define RESUME_SECS 90                                       /* paused this long without a touch: play on */

/* the puzzles Settings > Puzzles offers, and what each plays (in turn) */
static const char *const PUZZLE_KEYS[10] = { "all", "3", "2", "4", "5", "P", "S", "M", "O", "Q" };
#ifndef CUBES_ONLY3
static const char *const PUZZLE_LABELS[10] = { "All", "3\xC3\x97" "3 only", "2\xC3\x97" "2 only", "4\xC3\x97" "4 only", "5\xC3\x97" "5 only",
                                               "Pyraminx only", "Skewb only", "Megaminx only", "Octahedron only", "Square-1 only" };
#endif
static const char *const ALL_PUZZLES = "3245PSMOQ";              /* (the order "all" plays) */
/* Settings > Methods: the beginner methods, the speedcubers' ("3C" a 3x3 by CFOP, "3R" by Roux, "2O" a 2x2 by
   Ortega, "4Y" a 4x4 by Yau), or both in turn */
static const char *const METHOD_KEYS[3] = { "beginner", "advanced", "both" };
#ifndef CUBES_ONLY3
static const char *const METHOD_LABELS[3] = { "Beginner", "Advanced", "Both, in turn" };
#endif

/* the wizard: one puzzle by one method, picked, then Again or Done */
typedef struct { const char *key, *label; } Button;
static const Button WIZ_PUZZLES[9] = { { "2", "2\xC3\x97" "2" }, { "3", "3\xC3\x97" "3" }, { "4", "4\xC3\x97" "4" }, { "5", "5\xC3\x97" "5" },
                                       { "P", "Pyraminx" }, { "S", "Skewb" }, { "M", "Megaminx" }, { "O", "Octahedron" }, { "Q", "Square-1" } };

static volatile int quit_;
void cubes_stop(void) { quit_ = 1; }

static kimg screen, base;                                    /* what's on the screen (cubefx's background), and the bare background */
static krng R;
static kconf conf, device;
static int speed = 1, puzzles = 0, methods = 0;
static bool h24;

/* ---------------------------------------------------------------- the screen */
static void show_box(const int b[4]) { cfx_show(b[0], b[1], b[2] - b[0], b[3] - b[1]); }
static void reset_box(const int b[4])                         /* the bare background back, in a box */
{
    for (int y = b[1]; y < b[3] && y < H; y++) memcpy(screen.px + (size_t)y * W + b[0], base.px + (size_t)y * W + b[0], (size_t)(b[2] - b[0]) * 4);
}
static kimg box_view(const int b[4]) { return k_sub(&screen, b[0], b[1], b[2] - b[0], b[3] - b[1]); }
static void text(kimg *im, float x, float y, const char *s, int size, bool bold, uint32_t c, const char *anchor)
{
    k_text(im, x, y, s, k_font(size, bold), c, anchor ? anchor : "la");
}

/* the background: a soft light behind the puzzle, and its shadow (drawn small and scaled up); and the panel */
static void make_background(void)
{
    enum { SW = 200, SH = 120 };
    kimg small = k_new(SW, SH), sh = k_new_mask(SW, SH);
    int cx = CUBE_CX * SW / W, cy = CUBE_CY * SH / H;
    for (int j = 0; j < SH; j++) for (int i = 0; i < SW; i++) {
        /* Image.radial_gradient (256 across: twice the distance from its middle), made 440x300, from (220-cx, 150-cy) */
        float gx = (float)(i + 220 - cx), gy = (float)(j + 150 - cy);
        float u = (gx + 0.5f) * 256 / 440 - 0.5f - 128, v = (gy + 0.5f) * 256 / 300 - 0.5f - 128;
        float m = sqrtf(u * u + v * v) * 2; if (m > 255) m = 255;
        small.px[j * SW + i] = k_mix(BG_TOP, BG_BOTTOM, m / 255);
    }
    float sx = CUBE_CX * (float)SW / W, sy = (CUBE_CY + 168) * (float)SH / H;
    k_ellipse(&sh, sx - 38, sy - 5, sx + 38, sy + 5, 170);
    k_blur(&sh, 4);
    k_paste_color(&small, 0, &sh, 0, 0);
    for (int y = 0; y < H; y++) {                             /* (bilinear, as Pillow's: pixel centres lined up) */
        float fy = (y + 0.5f) * SH / H - 0.5f; if (fy < 0) fy = 0;
        int y0 = (int)fy, y1 = y0 + 1 < SH ? y0 + 1 : y0; float ty = fy - y0;
        for (int x = 0; x < W; x++) {
            float fx = (x + 0.5f) * SW / W - 0.5f; if (fx < 0) fx = 0;
            int x0 = (int)fx, x1 = x0 + 1 < SW ? x0 + 1 : x0; float tx = fx - x0;
            uint32_t a = k_mix(small.px[y0 * SW + x0], small.px[y0 * SW + x1], tx), b = k_mix(small.px[y1 * SW + x0], small.px[y1 * SW + x1], tx);
            base.px[(size_t)y * W + x] = k_mix(a, b, ty);
        }
    }
    k_rrect(&base, PX0, PY0, PX1, PY1, 18, PANEL);
    k_free(&small); k_free(&sh);
}

/* ---------------------------------------------------------------- the clock: a speedcube timer's display */
#define LCD_ON 0x96ffc8
#define LCD_OFF 0x1e2c28
#define LCD_WINDOW 0x121a18
static const char *const DIGITS[10] = { "abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc", "abcdefg", "abcdfg" };

/* text (digits, ':', ' ') as slanted seven-segment digits, h high, from (x, y): lit segments in on, the rest in off
   (when has_off); into d (NULL: only the width). The width used. */
static float lcd(kimg *d, float x, float y, const char *s, float h, uint32_t on, uint32_t off, bool has_off)
{
    float w = h * 0.52f, t = h * 0.13f > 3 ? h * 0.13f : 3, g = t * 0.18f, k = 0.10f, x0 = x;
    #define P(px_, py_, o_) do { xy[o_] = x + (px_) + (h - (py_)) * k; xy[(o_) + 1] = y + (py_); } while (0)
    for (const char *c = s; *c; c++) {
        if (*c == ':') {
            for (int q = 0; q < 2; q++) {
                float xy[2], py = h * (q ? 0.7f : 0.3f), rr = t * 0.5f; P(t * 0.7f, py, 0);
                if (d) k_ellipse(d, xy[0] - rr, xy[1] - rr, xy[0] + rr, xy[1] + rr, on);
            }
            x += t * 1.4f + h * 0.12f;
            continue;
        }
        if (d) {
            const char *lit = *c >= '0' && *c <= '9' ? DIGITS[*c - '0'] : "";
            static const char SEGS[] = "agdfbec";
            float top = t / 2, mid = h / 2, bot = h - t / 2, l = t / 2, r = w - t / 2;
            for (int sgi = 0; sgi < 7; sgi++) {
                char sg = SEGS[sgi]; float xy[12];
                if (sg == 'a' || sg == 'g' || sg == 'd') {
                    float py = sg == 'a' ? top : sg == 'g' ? mid : bot, xa = t / 2 + g, xb = w - t / 2 - g;
                    P(xa, py, 0); P(xa + t / 2, py - t / 2, 2); P(xb - t / 2, py - t / 2, 4); P(xb, py, 6); P(xb - t / 2, py + t / 2, 8); P(xa + t / 2, py + t / 2, 10);
                } else {
                    float px = sg == 'f' || sg == 'e' ? l : r, ya = (sg == 'f' || sg == 'b' ? top : mid) + g, yb = (sg == 'f' || sg == 'b' ? mid : bot) - g;
                    P(px, ya, 0); P(px + t / 2, ya + t / 2, 2); P(px + t / 2, yb - t / 2, 4); P(px, yb, 6); P(px - t / 2, yb - t / 2, 8); P(px - t / 2, ya + t / 2, 10);
                }
                if (strchr(lit, sg)) k_poly(d, xy, 6, on);
                else if (has_off) k_poly(d, xy, 6, off);
            }
        }
        x += w + h * 0.16f;
    }
    #undef P
    return x - x0;
}
#define SS 4
static kimg glyph(char ch, int h)                             /* one character on the LCD window, drawn 4x and scaled down */
{
    float HH = (float)h * SS;
    char s[2] = { ch == ' ' ? '8' : ch, 0 };
    int w = (int)(lcd(NULL, 0, 0, s, HH, 0, 0, false) + HH * 0.12f), gw = w / SS, gh = (int)(HH + 2 * SS) / SS;
    kimg big = k_new(gw * SS, gh * SS), out = k_new(gw, gh);
    k_fill(&big, LCD_WINDOW);
    if (ch != ':') lcd(&big, SS, SS, "8", HH, LCD_OFF, LCD_OFF, true);
    s[0] = ch;
    if (ch != ' ') lcd(&big, SS, SS, s, HH, LCD_ON, 0, false);
    for (int y = 0; y < gh; y++) for (int x = 0; x < gw; x++) {
        int r = 0, g = 0, b = 0;
        for (int j = 0; j < SS; j++) for (int i = 0; i < SS; i++) { uint32_t p = big.px[(y * SS + j) * big.stride + x * SS + i]; r += k_r(p); g += k_g(p); b += k_b(p); }
        out.px[y * gw + x] = k_rgb((r + 8) / 16, (g + 8) / 16, (b + 8) / 16);
    }
    k_free(&big);
    return out;
}
static kimg big_g[12], small_g[10];                          /* "0123456789 :", "0123456789" */
static int tx_, ty_, sx_, sy_, sec_box[4], shown_min = -1, shown_sec = -1, shown_h24 = -1;
static const kimg *bigg(char c) { return &big_g[c == ' ' ? 10 : c == ':' ? 11 : c - '0']; }
static int pad(int h) { return (int)(h * 0.08); }
static void clock_init(void)
{
    for (int i = 0; i < 10; i++) { big_g[i] = glyph((char)('0' + i), 52); small_g[i] = glyph((char)('0' + i), 26); }
    big_g[10] = glyph(' ', 52); big_g[11] = glyph(':', 52);
    int win[4] = { CLOCK_BOX[0] + 10, CLOCK_BOX[1] + 9, CLOCK_BOX[2] - 10, CLOCK_BOX[3] - 9 };
    int tw = big_g[8].w * 4 + big_g[11].w - 4 * pad(52), sw = 2 * small_g[8].w - pad(26);
    tx_ = (int)((win[0] + win[2]) / 2.0 - (tw + 6 + sw) / 2.0);
    ty_ = (int)((win[1] + win[3]) / 2.0 - big_g[8].h / 2.0);
    sx_ = tx_ + tw + 6; sy_ = ty_ + big_g[8].h - small_g[8].h;
    sec_box[0] = sx_; sec_box[1] = sy_; sec_box[2] = sx_ + sw + small_g[8].w; sec_box[3] = sy_ + small_g[8].h;
}
static void paste_seconds(int sec)
{
    char s[4]; snprintf(s, sizeof s, "%02d", sec);
    int x = sx_;
    for (int i = 0; i < 2; i++) { const kimg *g = &small_g[s[i] - '0']; k_paste(&screen, g, x, sy_); x += g->w - pad(26); }
}
static void clock_update(bool force)
{
    ktm t; k_local(k_wall(), &t);
    int minute = t.hour * 60 + t.min;
    if (force || minute != shown_min || (int)h24 != shown_h24) {
        reset_box(CLOCK_BOX);
        kimg c = box_view(CLOCK_BOX);
        k_rrect(&c, 0, 0, c.w - 1, c.h - 1, 14, 0x0a0b0e);
        k_rrect_outline(&c, 0, 0, c.w - 1, c.h - 1, 14, 0x343a46, 2);
        k_rrect(&screen, CLOCK_BOX[0] + 10, CLOCK_BOX[1] + 9, CLOCK_BOX[2] - 10, CLOCK_BOX[3] - 9, 8, LCD_WINDOW);
        char s[8]; const char *tag = "";
        if (h24) snprintf(s, sizeof s, "%2d:%02d", t.hour, t.min);
        else { snprintf(s, sizeof s, "%2d:%02d", t.hour % 12 ? t.hour % 12 : 12, t.min); tag = t.hour >= 12 ? "PM" : "AM"; }
        int x = tx_;
        for (const char *p = s; *p; p++) { const kimg *g = bigg(*p); k_paste(&screen, g, x, ty_); x += g->w - (*p != ':' ? pad(52) : 0); }
        if (*tag) text(&screen, sx_ + small_g[8].w, sy_ - 13, tag, 12, true, LCD_ON, "mm");
        paste_seconds(t.sec);
        show_box(CLOCK_BOX);
        shown_min = minute; shown_sec = t.sec; shown_h24 = h24;
    } else if (t.sec != shown_sec) {
        paste_seconds(t.sec); show_box(sec_box); shown_sec = t.sec;
    }
}

/* ---------------------------------------------------------------- settings (cubes.conf) and the backlight */
static int index_of(const char *const *keys, int n, const char *v) { for (int i = 0; i < n; i++) if (v && !strcmp(keys[i], v)) return i; return -1; }
static void read_settings(void)
{
    k_conf_read(&conf, "cubes.conf");
    int i = index_of(SPEED_KEYS, 4, k_conf_get(&conf, "SPEED", NULL)); speed = i < 0 ? 1 : i;
    i = index_of(PUZZLE_KEYS, 10, k_conf_get(&conf, "PUZZLES", NULL)); puzzles = i < 0 ? 0 : i;
    const char *m = k_conf_get(&conf, "METHODS", NULL);
    if (!m || !*m) { const char *m3 = k_conf_get(&conf, "METHOD3", ""); m = !strcmp(m3, "cfop") ? "advanced" : !strcmp(m3, "both") ? "both" : "beginner"; }
    i = index_of(METHOD_KEYS, 3, m); methods = i < 0 ? 0 : i;
    h24 = !strcmp(k_conf_get(&conf, "CLOCK_24H", "0"), "1");
}
static double bl_at = -1e9;
static void backlight(void)
{
    if (k_sim > 0 || k_now() - bl_at < 60) return;
    bl_at = k_now();
    k_conf_read(&device, "../device.conf");
    bool night = k_is_night(&device, k_wall());
    const char *v = k_conf_get(&device, night ? "NIGHT_BRIGHTNESS" : "DAY_BRIGHTNESS", NULL);
    int p = v && *v >= '0' && *v <= '9' ? atoi(v) : night ? 30 : 100;
    kp_backlight(p < 1 ? 1 : p > 100 ? 100 : p);
}

/* the puzzles in turn, each by the method(s) the Methods setting says */
static int order(char out[][4])
{
#ifdef CUBES_ONLY3
    snprintf(out[0], 4, "3"); return 1;                       /* (the STM32's: puz.c) */
#endif
    int n = 0;
    for (const char *p = ALL_PUZZLES; *p; p++) {
        if (puzzles && PUZZLE_KEYS[puzzles][0] != *p) continue;
        const char *adv = *p == '3' ? "3C3R" : *p == '2' ? "2O" : *p == '4' ? "4Y" : NULL;
        if (methods == 0 || !adv) { snprintf(out[n++], 4, "%c", *p); continue; }
        for (const char *a = adv; *a; a += 2) {
            if (methods == 2) snprintf(out[n++], 4, "%c", *p);
            snprintf(out[n++], 4, "%.2s", a);
        }
    }
    return n;
}

/* ---------------------------------------------------------------- lessons: this one, and the next worked out meanwhile */
static Lesson *lesson;                                        /* (the one playing) */
static int lesson_id;
#ifdef THREADS
static pthread_mutex_t solving = PTHREAD_MUTEX_INITIALIZER;
#endif
typedef struct { Lesson L; Seq scr; bool started; int done; char code[4];
#ifdef THREADS
    pthread_t t;
#endif
} Job;
static void *job_run(void *arg)
{
    Job *j = arg;
#if defined(THREADS) && defined(__linux__)
    if (j->started) setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 15);   /* (the turning first: the Pi Zero has one core) */
#endif
#ifdef THREADS
    pthread_mutex_lock(&solving);
#endif
    lesson_make(&j->L, &j->scr);
#ifdef THREADS
    pthread_mutex_unlock(&solving);
#endif
    __atomic_store_n(&j->done, 1, __ATOMIC_RELEASE);
    return NULL;
}
static void job_start(Job *j, const char *code, krng *r)
{
    snprintf(j->code, sizeof j->code, "%s", code);
    lesson_scramble(&j->L, code, r, &j->scr);
    j->started = true; j->done = 0;
#ifdef THREADS
    if (pthread_create(&j->t, NULL, job_run, j) == 0) return;
#endif
    j->started = false; job_run(j);                           /* (no thread: done now) */
}
static void job_wait(Job *j)
{
#ifdef THREADS
    if (j->started) pthread_join(j->t, NULL);
#endif
    j->started = false;
}
static bool job_running(Job *j) { return j->started && !__atomic_load_n(&j->done, __ATOMIC_ACQUIRE); }   /* (still working it out) */
static Job ahead;                                             /* (the next lesson, being worked out) */
static Lesson *take(Job *j)
{
    job_wait(j);
    Lesson *L = malloc(sizeof *L); *L = j->L; memset(&j->L, 0, sizeof j->L);
    return L;
}
static void drop(Lesson *L) { if (L) { lesson_free(L); free(L); } }

/* ---------------------------------------------------------------- the app's state */
static Puz model;
static PuzLook look;
static int pos, applied, turn_no = -1;
static bool paused, homing, wizard_on;
static int seek = -1;                                         /* stepping back or on: the item to stop at (-1 none) */
static double item_start, last_touch;
static Seq home;                                              /* (after a solve: turning it back to how it's held) */
static int home_at;
static int wiz_speed = -1;
enum { DONE_NONE, DONE_AFTER, DONE_PLUS, DONE_MINUS };
static struct { bool on; char m[MOVE_LEN]; double t0, dur; float angle; int on_done; char rest[2][MOVE_LEN]; int nrest, rest_at; } anim;
static kpresses pr;
static khold hold;

static double now(void) { return k_now(); }
static int pace(void) { return wizard_on && wiz_speed >= 0 ? wiz_speed : speed; }
static const Item *item(void) { return &lesson->items[pos]; }
static const Part *part_of(int si, int pi) { return &lesson->st.st[si].parts[pi]; }
static const char *move_of(const Item *it) { return part_of(it->si, it->pi)->moves->m[it->mi]; }
static int nsteps(void) { return lesson->st.n - 1; }
static void place(int p, int *si, int *pi, int *mi)
{
    const Item *it = &lesson->items[p];
    *si = it->si; *pi = it->pi; *mi = it->mi;
    if (it->kind == IT_STAGE) { *pi = -1; *mi = -1; }
    else if (it->kind == IT_PART) *mi = 0;
    else if (it->kind == IT_END) { *si = lesson->st.n; *pi = -1; *mi = -1; }
}

/* ---------------------------------------------------------------- the panel: each area redrawn when what it shows changes */
typedef struct { int a, b, c, d; } Shown;
static Shown sh_head, sh_caption, sh_chips, sh_dots, sh_controls;
static char sh_move[MOVE_LEN + 1];
static bool sh_move_set;
static void forget_shown(void)
{
    Shown none = { -1, -1, -1, -1 };
    sh_head = sh_caption = sh_chips = sh_dots = sh_controls = none; sh_move_set = false;
}
static bool changed(Shown *s, int a, int b, int c, int d)
{
    if (s->a == a && s->b == b && s->c == c && s->d == d) return false;
    s->a = a; s->b = b; s->c = c; s->d = d; return true;
}
static void wrap_text(kimg *im, float x, float y, const char *s, int size, bool bold, float width, int max, int step, uint32_t col)
{
    char lines[8][96]; int n = k_wrap(s, k_font(size, bold), width, lines, max < 8 ? max : 8);
    for (int i = 0; i < n; i++) text(im, x, y + i * step, lines[i], size, bold, col, NULL);
}
static void draw_head(int si)
{
    reset_box(AREA_HEAD);
    kimg d = box_view(AREA_HEAD); int ox = AREA_HEAD[0], oy = AREA_HEAD[1], x = TX - ox;
    const Stage *st = &lesson->st.st[si];
    char s[160]; snprintf(s, sizeof s, "%s  \xC2\xB7  %s", lesson->name, lesson->method);
    text(&d, x, 30 - oy, s, 14, false, HEAD_TEXT, NULL);
    if (si == 0) snprintf(s, sizeof s, "GETTING READY"); else snprintf(s, sizeof s, "STEP %d OF %d", si, nsteps());
    text(&d, x, 54 - oy, s, 13, true, GOLD, NULL);
    text(&d, x, 74 - oy, st->title, 25, true, TEXT, NULL);
    char body[600]; snprintf(body, sizeof body, "%s%s", st->body, st->np ? "" : "  Already done this time: on to the next step.");
    wrap_text(&d, x, 114 - oy, body, 15, false, TW, 5, 22, DIM);
    show_box(AREA_HEAD);
}
static void draw_end(void)
{
    reset_box(AREA_HEAD);
    kimg d = box_view(AREA_HEAD); int ox = AREA_HEAD[0], oy = AREA_HEAD[1], x = TX - ox;
    char s[400]; snprintf(s, sizeof s, "%s  \xC2\xB7  %s", lesson->name, lesson->method);
    text(&d, x, 30 - oy, s, 14, false, HEAD_TEXT, NULL);
    text(&d, x, 54 - oy, "DONE", 13, true, GREEN, NULL);
    text(&d, x, 74 - oy, "Solved!", 25, true, TEXT, NULL);
    char first[96] = "";
    for (int i = 1; i < lesson->st.n; i++) if (strcmp(lesson->st.st[i].key, "hold")) { snprintf(first, sizeof first, "%s", lesson->st.st[i].title); break; }
    for (char *c = first; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
    snprintf(s, sizeof s, "%d turns, in %d steps. Every one of them is something you can learn: start with the %s.", lesson->total, nsteps(), first);
    wrap_text(&d, x, 114 - oy, s, 15, false, TW, 8, 22, DIM);
    show_box(AREA_HEAD);
}
static void draw_caption(int si, int pi)
{
    reset_box(AREA_CAPTION);
    if (pi >= 0) {
        kimg d = box_view(AREA_CAPTION);
        wrap_text(&d, TX - AREA_CAPTION[0], 232 - AREA_CAPTION[1], part_of(si, pi)->caption, 15, true, TW, 2, 20, TEXT);
    }
    show_box(AREA_CAPTION);
}
static struct { int box[SEQ_MAX][5]; int n, size; int8_t state[SEQ_MAX]; } chips;
static void chip_layout(const Seq *moves)
{
    bool big = moves->n <= 16;
    int h = big ? 30 : 26, gap = big ? 5 : 4, x = TX, y = AREA_CHIPS[1] + 4, page = 0;
    chips.size = big ? 15 : 13; chips.n = moves->n;
    const kfont *f = k_font(chips.size, true);
    for (int i = 0; i < moves->n; i++) {
        int w = (int)k_textlength(f, moves->m[i]) + 14;
        if (x + w > TX + TW) {
            x = TX; y += h + gap;
            if (y + h > AREA_CHIPS[3]) { y = AREA_CHIPS[1] + 4; page++; }
        }
        int *b = chips.box[i]; b[0] = x; b[1] = y; b[2] = x + w; b[3] = y + h; b[4] = page;
        x += w + gap;
    }
}
static void draw_chips(int si, int pi, int mi)
{
    if (pi < 0) {
        if (changed(&sh_chips, lesson_id, si, -1, -2)) { reset_box(AREA_CHIPS); show_box(AREA_CHIPS); }
        chips.n = 0;
        return;
    }
    const Seq *moves = part_of(si, pi)->moves;
    if (!(sh_chips.a == lesson_id && sh_chips.b == si && sh_chips.c == pi)) chip_layout(moves);
    int page = moves->n ? chips.box[mi < 0 ? 0 : mi > moves->n - 1 ? moves->n - 1 : mi][4] : 0;
    if (changed(&sh_chips, lesson_id, si, pi, page)) {
        memset(chips.state, -1, sizeof chips.state);
        reset_box(AREA_CHIPS); show_box(AREA_CHIPS);
    }
    for (int i = 0; i < moves->n; i++) {
        const int *b = chips.box[i];
        if (b[4] != page) continue;
        int state = i < mi ? 0 : i == mi && item()->kind == IT_MOVE ? 1 : 2;
        if (chips.state[i] == state) continue;
        chips.state[i] = (int8_t)state;
        int bx[4] = { b[0], b[1], b[2], b[3] };
        reset_box(bx);
        uint32_t fill = state == 0 ? CHIP_DONE : state == 1 ? GOLD : CHIP, col = state == 0 ? CHIP_DONE_TEXT : state == 1 ? GOLD_TEXT : TEXT;
        k_rrect(&screen, b[0], b[1], b[2] - 1, b[3] - 1, 7, fill);
        text(&screen, (b[0] + b[2]) / 2.0f, (b[1] + b[3]) / 2.0f, moves->m[i], chips.size, true, col, "mm");
        show_box(bx);
    }
}
static void draw_dots(int si)
{
    reset_box(AREA_DOTS);
    kimg d = box_view(AREA_DOTS); int ox = AREA_DOTS[0], oy = AREA_DOTS[1];
    int n = nsteps(), gap = (TW - 16) / (n - 1 > 1 ? n - 1 : 1); if (gap > 39) gap = 39;
    float cy = 392 - oy;
    for (int i = 0; i < n; i++) {
        float cx = TX - ox + 8 + i * gap;
        bool done = i + 1 < si || si > n;
        uint32_t col = i + 1 == si ? GOLD : done ? GREEN : DOT_OFF;
        if (i < n - 1) { float xy[4] = { cx + 9, cy, cx + gap - 9, cy }; k_line(&d, xy, 2, 2, DOT_OFF); }
        k_ellipse(&d, cx - 7, cy - 7, cx + 7, cy + 7, col);
    }
    show_box(AREA_DOTS);
}
static void control_box(int i, int b[4]) { int bw = 84, gap = 12; b[0] = TX + i * (bw + gap); b[1] = 412; b[2] = b[0] + bw; b[3] = 460; }
static void draw_controls(void)
{
    if (!changed(&sh_controls, paused, 0, 0, 0)) return;
    reset_box(AREA_CONTROLS);
    if (!paused) text(&screen, TX, 436, "Tap to pause and step through it", 13, false, FAINT, "lm");
    else for (int i = 0; i < 3; i++) {
        int b[4]; control_box(i, b);
        bool on = i == 1;
        k_rrect(&screen, b[0], b[1], b[2], b[3], 12, on ? GOLD : 0x303848);
        float mx = (b[0] + b[2]) / 2.0f, my = (b[1] + b[3]) / 2.0f; uint32_t col = on ? GOLD_TEXT : TEXT;
        if (on) { float xy[6] = { mx - 8, my - 12, mx + 12, my, mx - 8, my + 12 }; k_poly(&screen, xy, 3, col); }
        else {
            float s = i == 0 ? -1 : 1, xy[6] = { mx - 6 * s, my - 11, mx + 8 * s, my, mx - 6 * s, my + 11 };
            k_poly(&screen, xy, 3, col);
            k_rect(&screen, mx + 9 * s - 2, my - 11, mx + 9 * s + 2, my + 11, col);
        }
    }
    show_box(AREA_CONTROLS);
}
static void draw_move_label(const char *name)
{
    if (sh_move_set && !strcmp(sh_move, name ? name : "")) return;
    sh_move_set = true; snprintf(sh_move, sizeof sh_move, "%s", name ? name : "");
    reset_box(AREA_MOVE);
    if (name && *name) {
        kimg d = box_view(AREA_MOVE);
        const kfont *f = k_font(28, true);
        int w = (int)k_textlength(f, name) + 28; if (w < 70) w = 70;
        int cx = CUBE_CX - AREA_MOVE[0] - 60;
        k_rrect(&d, cx - w / 2, 2, cx + w / 2, 48, 12, GOLD);
        text(&d, cx, 25, name, 28, true, GOLD_TEXT, "mm");
        int x = cx + w / 2 + 14;
        char words[160]; puz_describe(&model, name, words, sizeof words);
        char lines[2][96]; int n = k_wrap(words, k_font(14, false), d.w - x - 4, lines, 2);
        for (int i = 0; i < n; i++) text(&d, x, 25 + (i - (n - 1) / 2.0f) * 18, lines[i], 14, false, MOVE_WORDS, "lm");
    }
    show_box(AREA_MOVE);
}
static void redraw_panel(void)
{
    int si, pi, mi; place(pos, &si, &pi, &mi);
    if (item()->kind == IT_END) {
        if (changed(&sh_head, lesson_id, -2, 0, 0)) draw_end();
        if (changed(&sh_caption, lesson_id, -2, 0, 0)) { reset_box(AREA_CAPTION); show_box(AREA_CAPTION); }
        if (changed(&sh_chips, lesson_id, -2, 0, 0)) { reset_box(AREA_CHIPS); show_box(AREA_CHIPS); chips.n = 0; }
        if (changed(&sh_dots, lesson_id, -2, 0, 0)) draw_dots(lesson->st.n);
        draw_controls();
        return;
    }
    if (changed(&sh_head, lesson_id, si, 0, 0)) draw_head(si);
    if (changed(&sh_caption, lesson_id, si, pi, 0)) draw_caption(si, pi);
    draw_chips(si, pi, mi);
    if (changed(&sh_dots, lesson_id, si, 0, 0)) draw_dots(si);
    draw_controls();
    const Stage *st = &lesson->st.st[si];
    cfx_highlight(pi >= 0 && pi < st->np ? puz_piece_for(&model, st->parts[pi].focus) : -1);
}

/* ---------------------------------------------------------------- a new puzzle */
static void new_lesson(Lesson *given)
{
    wizard_on = given != NULL;
    Lesson *old = lesson;
    if (given) lesson = given;
    else {
        char ord[32][4]; int n = order(ord);
        turn_no++;
        const char *code = ord[turn_no % n];
        if (ahead.started || ahead.L.nitems) { Lesson *got = take(&ahead); if (!strcmp(got->code, code) && got->ok) lesson = got; else { drop(got); lesson = NULL; } }
        else lesson = NULL;
        while (!lesson || !lesson->ok) {                      /* (worked out now: the first, or the loop changed) */
            drop(lesson);
            Job j; memset(&j, 0, sizeof j); snprintf(j.code, sizeof j.code, "%s", code);
            lesson_scramble(&j.L, code, &R, &j.scr); job_run(&j);
            lesson = malloc(sizeof *lesson); *lesson = j.L;
            if (!lesson->ok) printf("cubes: %s: no solve (tried again)\n", code);
        }
        job_start(&ahead, ord[(turn_no + 1) % n], &R);
    }
    if (old != lesson) drop(old);
    lesson_id++;
    printf("cubes: %s, %s: %d turns\n", lesson->name, lesson->method, lesson->total);
    puz_new(&model, lesson->type, lesson->n);
    puz_load(&model);
    puz_look(lesson->type, lesson->n, &look);
    cfx_view(look.own_view ? look.yaw : -0.62f, look.own_view ? look.pitch : 0.5f, look.scale, CUBE_CX, CUBE_CY + look.dy, look.persp);
    pos = 0; applied = 0; anim.on = false; anim.nrest = anim.rest_at = 0;
    item_start = now(); seek = -1; homing = false; home.n = home_at = 0;
    forget_shown();
    draw_move_label(NULL);
    redraw_panel();
    cfx_draw();
}

/* ---------------------------------------------------------------- turning */
static void begin_turn(const char *m, double dur, int on_done)
{
    float axis[3], lo, hi, angle; puz_turn_spec(&model, m, axis, &lo, &hi, &angle);
    cfx_turn(axis[0], axis[1], axis[2], lo, hi, 0);
    anim.on = true; snprintf(anim.m, sizeof anim.m, "%s", m); anim.t0 = now(); anim.dur = dur; anim.angle = angle; anim.on_done = on_done;
}
static void start_turn(const char *name, bool inverse, double duration, int on_done)
{
    char m[MOVE_LEN];
    if (inverse) puz_invert(&model, name, m); else snprintf(m, sizeof m, "%s", name);
    if (duration < 0) {
        duration = SPEEDS[pace()][puz_is_rotation(&model, name) ? 1 : 0];
        if (strchr(name, '2')) duration *= 1.4;
    }
    char parts[2][MOVE_LEN]; int n = puz_parts(&model, m, parts);   /* (the Square-1's (a,b): the top's turn, then the bottom's) */
    if (n > 1) duration *= 1.5 / n;
    anim.nrest = n - 1; anim.rest_at = 0;
    if (n > 1) memcpy(anim.rest[0], parts[1], MOVE_LEN);
    begin_turn(parts[0], duration, on_done);
    draw_move_label(m);
}
static void go(int p);
static void step_turn(void)
{
    double t = (now() - anim.t0) / anim.dur; if (t > 1) t = 1;
    double e = 0.5 - 0.5 * cos(M_PI * t);                    /* (eased in and out) */
    cfx_turn_angle((float)(anim.angle * e));
    if (t < 1) return;
    cfx_commit();
    puz_apply(&model, anim.m);
    anim.on = false;
    if (anim.rest_at < anim.nrest) { begin_turn(anim.rest[anim.rest_at++], anim.dur, anim.on_done); return; }
    switch (anim.on_done) {
    case DONE_AFTER: applied++; go(pos + 1); break;
    case DONE_PLUS: applied++; break;
    case DONE_MINUS: applied--; break;
    }
}

/* ---------------------------------------------------------------- the timeline */
static double hold_for(const Item *it)
{
    const double *sp = SPEEDS[pace()];
    if (it->kind == IT_STAGE) return it->si == 0 ? 2.5 : lesson->st.st[it->si].np ? sp[3] : 3.0;
    if (it->kind == IT_PART) return it->si == 0 ? 0.3 : sp[4];
    if (it->kind == IT_END) return 10.0;
    return 0;
}
static void go(int p)
{
    pos = p; item_start = now();
    if (item()->kind != IT_MOVE) draw_move_label(NULL);
    redraw_panel();
}
static void finish(void) { puz_home(&model, &home); home_at = 0; homing = true; }
static void wizard_end(void);
static void tick(void)
{
    if (paused) return;
    const Item *it = item(); double t = now();
    if (it->kind == IT_MOVE) {
        double gap = it->si == 0 ? 0.02 : SPEEDS[pace()][2];
        if (t - item_start >= gap) { start_turn(move_of(it), false, it->si == 0 ? SCRAMBLE_MOVE : -1, DONE_AFTER); redraw_panel(); }
        return;
    }
    if (it->kind == IT_END && wizard_on) { wizard_end(); return; }
    if (t - item_start >= hold_for(it)) {
        if (it->kind == IT_END) finish(); else go(pos + 1);
    }
}

/* stepping back and on (paused): to the start of a part, turning the moves between */
static int moves_before(int p) { int n = 0; for (int i = 0; i < p; i++) n += lesson->items[i].kind == IT_MOVE; return n; }
static bool is_start(int i) { return lesson->items[i].kind == IT_PART || lesson->items[i].kind == IT_END; }
static void step(int dir)
{
    int ni = lesson->nitems;
    if (dir > 0) {
        seek = pos;
        for (int i = pos + 1; i < ni; i++) if (is_start(i)) { seek = i; break; }
        return;
    }
    int cur = -1;
    for (int i = pos; i >= 0; i--) if (is_start(i)) { cur = i; break; }
    if (cur < 0) { seek = 0; return; }
    if (applied > moves_before(cur)) { seek = cur; return; }
    seek = cur;
    for (int i = cur - 1; i >= 0; i--) if (is_start(i)) { seek = i; break; }
}
static int nth_move(int k) { for (int i = 0; i < lesson->nitems; i++) if (lesson->items[i].kind == IT_MOVE && k-- == 0) return i; return 0; }
static void seek_step(void)
{
    int need = moves_before(seek);
    if (applied < need) {
        pos = nth_move(applied); redraw_panel();
        start_turn(move_of(item()), false, SEEK_MOVE, DONE_PLUS);
    } else if (applied > need) {
        pos = nth_move(applied - 1); redraw_panel();
        start_turn(move_of(item()), true, SEEK_MOVE, DONE_MINUS);
    } else {
        int target = seek; seek = -1;
        go(target);
    }
}

/* ---------------------------------------------------------------- touch */
static void set_paused(bool p)
{
    paused = p; item_start = now();
    draw_controls(); redraw_panel();
}
static void tap(int x, int y)
{
    if (!paused) { set_paused(true); return; }
    for (int i = 0; i < 3; i++) {
        int b[4]; control_box(i, b);
        if (b[0] - 6 <= x && x <= b[2] + 6 && b[1] - 6 <= y && y <= b[3] + 6) {
            if (i == 1) set_paused(false);
            else if (seek < 0 && !homing && !anim.on) step(i == 0 ? -1 : 1);
            return;
        }
    }
    set_paused(false);
}
static void draw_hold(float k) { if (k_hold_bar(&screen, HOLD_BAR, k, &hold)) show_box(HOLD_BAR); }

/* ---------------------------------------------------------------- full-screen pages: the wizard's */
/* a page of buttons (Cancel, and Back if there's a "back", in a row at the bottom): the key tapped, or NULL when nothing
   is tapped for timeout seconds */
static const char *choose(const char *title, const char *sub, const Button *b, int n, int cols, double timeout)
{
    k_fill(&screen, PAGE_BG);
    text(&screen, W / 2, 40, title, 30, true, TEXT, "mm");
    text(&screen, W / 2, 76, sub, 16, false, FAINT, "mm");
    int boxes[16][4], idx[16], nb = 0, nmain = 0, nlow = 0;
    for (int i = 0; i < n; i++) if (strcmp(b[i].key, "back") && strcmp(b[i].key, "cancel")) nmain++; else nlow++;
    int bw = cols == 3 ? 230 : 300, bh = cols == 3 ? 74 : nmain <= 3 ? 64 : 58, gap = cols == 3 || nmain <= 3 ? 14 : 12;
    int x0 = (W - cols * bw - (cols - 1) * gap) / 2, k = 0;
    for (int i = 0; i < n; i++) {
        if (!strcmp(b[i].key, "back") || !strcmp(b[i].key, "cancel")) continue;
        int r = k / cols, c = k % cols; k++;
        int *bx = boxes[nb]; idx[nb++] = i;
        bx[0] = x0 + c * (bw + gap); bx[1] = 104 + r * (bh + gap); bx[2] = bx[0] + bw; bx[3] = bx[1] + bh;
    }
    int lw = 220, lx = (W - nlow * lw - (nlow - 1) * gap) / 2; k = 0;
    for (int i = 0; i < n; i++) {
        if (strcmp(b[i].key, "back") && strcmp(b[i].key, "cancel")) continue;
        int *bx = boxes[nb]; idx[nb++] = i;
        bx[0] = lx + k * (lw + gap); bx[1] = 404; bx[2] = bx[0] + lw; bx[3] = 456; k++;
    }
    for (int i = 0; i < nb; i++) {
        const int *bx = boxes[i]; bool low = !strcmp(b[idx[i]].key, "back") || !strcmp(b[idx[i]].key, "cancel");
        k_rrect(&screen, bx[0], bx[1], bx[2], bx[3], 14, low ? BUTTON : BUTTON_HI);
        text(&screen, (bx[0] + bx[2]) / 2.0f, (bx[1] + bx[3]) / 2.0f, b[idx[i]].label, 22, true, TEXT, "mm");
    }
    cfx_hide(); cfx_show(0, 0, 0, 0); kp_present();
    double start = now(); ktaps t; k_taps_start(&t);
    while (now() - start < timeout && !quit_) {
        if (k_sim > 0) return NULL;
        int hit = k_taps_poll(&t, boxes, nb);
        if (hit >= 0) return b[idx[hit]].key;
        kp_sleep(0.03);
    }
    return NULL;
}
static const char *label_of(const Button *b, int n, const char *key) { for (int i = 0; i < n; i++) if (!strcmp(b[i].key, key)) return b[i].label; return key; }
/* pick a puzzle, then (for those with more than one) a method, then a speed: the play-order code ("3R": a 3x3 by Roux)
   and the speed; false: Cancel, or nothing picked for WIZARD_SECS */
static bool wizard(char code[4], int *sp)
{
    enum { PUZZLE, METHOD, SPEED } page = PUZZLE;
    const char *p = NULL, *m = NULL;
    for (;;) {
        if (page == PUZZLE) {
            Button b[10]; memcpy(b, WIZ_PUZZLES, sizeof WIZ_PUZZLES); b[9] = (Button){ "cancel", "Cancel" };
            p = choose("Wizard", "Pick a puzzle to watch solved", b, 10, 3, WIZARD_SECS);
            if (!p || !strcmp(p, "cancel")) return false;
            m = p; page = strchr("234", p[0]) ? METHOD : SPEED;
        } else if (page == METHOD) {
            Button b[5]; int n = 0;
            b[n++] = (Button){ p, "Beginner" };
            if (p[0] == '2') b[n++] = (Button){ "2O", "Ortega" };
            if (p[0] == '3') { b[n++] = (Button){ "3C", "CFOP" }; b[n++] = (Button){ "3R", "Roux" }; }
            if (p[0] == '4') b[n++] = (Button){ "4Y", "Yau" };
            b[n++] = (Button){ "back", "\xE2\x80\xB9 Back" }; b[n++] = (Button){ "cancel", "Cancel" };
            m = choose(label_of(WIZ_PUZZLES, 9, p), "Pick a method: the beginner's, or a speedcuber's", b, n, 1, WIZARD_SECS);
            if (!m || !strcmp(m, "cancel")) return false;
            page = !strcmp(m, "back") ? PUZZLE : SPEED;
        } else {
            Button b[6]; for (int i = 0; i < 4; i++) b[i] = (Button){ SPEED_KEYS[i], SPEED_LABELS[i] };
            b[4] = (Button){ "back", "\xE2\x80\xB9 Back" }; b[5] = (Button){ "cancel", "Cancel" };
            char sub[96]; snprintf(sub, sizeof sub, "How fast to play it (Settings' speed is %s)", SPEED_LABELS[speed]);
            const char *s = choose("Speed", sub, b, 6, 1, WIZARD_SECS);
            if (!s || !strcmp(s, "cancel")) return false;
            if (!strcmp(s, "back")) { page = strchr("234", p[0]) ? METHOD : PUZZLE; continue; }
            snprintf(code, 4, "%s", m); *sp = index_of(SPEED_KEYS, 4, s);
            return true;
        }
    }
}
static void restore(void)                                     /* the lesson's screen again, as it was (after a full-screen page) */
{
    memcpy(screen.px, base.px, (size_t)W * H * 4);
    cfx_show(0, 0, 0, 0);
    clock_update(true);
    forget_shown(); hold.shown = 0; hold.kept = false;
    redraw_panel();
    if (item()->kind == IT_MOVE) draw_move_label(move_of(item()));
    cfx_draw();
    item_start = now();
    kp_present();
}
static void start_wizard(const char *code, int sp)            /* worked out (a few seconds for the big cubes: the clock keeps going), then played */
{
    memcpy(screen.px, base.px, (size_t)W * H * 4); cfx_hide(); cfx_show(0, 0, 0, 0);
    clock_update(true); forget_shown();
    text(&screen, (PX0 + PX1) / 2, (PY0 + PY1) / 2, "Working out a solve\xE2\x80\xA6", 20, true, DIM, "mm");
    cfx_show(PX0, PY0, PX1 - PX0, PY1 - PY0); kp_present();
    wiz_speed = sp;
    static krng wr; k_seed(&wr, (uint64_t)(kp_utc() * 1000) ^ 0x9E3779B97F4A7C15ull);
    Job *j = calloc(1, sizeof *j);
    job_start(j, code, &wr);
    while (job_running(j)) { clock_update(false); kp_present(); kp_sleep(0.05); }
    Lesson *L = take(j); free(j);
    paused = false;
    memcpy(screen.px, base.px, (size_t)W * H * 4); cfx_show(0, 0, 0, 0); clock_update(true);
    if (!L->ok) { drop(L); wizard_on = false; new_lesson(NULL); }
    else new_lesson(L);
    draw_controls(); item_start = now(); kp_present();
}
static void wizard_end(void)                                  /* solved: Again (the wizard once more) or Done (the loop), for a minute */
{
    const int box[4] = { PX0 + 18, 290, PX1 - 18, 452 };
    int bw = (box[2] - box[0] - 14) / 2;
    int btn[2][4] = { { box[0], 380, box[0] + bw, 440 }, { box[2] - bw, 380, box[2], 440 } };   /* again, done */
    double start = now(); int shown = -1, hit = -1;
    ktaps t; k_taps_start(&t);
    while (hit < 0 && now() - start < WIZARD_END_SECS && !quit_) {
        int left = (int)(WIZARD_END_SECS - (now() - start)) + 1;
        if (left != shown) {
            reset_box(box);
            k_rrect(&screen, box[0], box[1], box[2] - 1, box[3] - 1, 16, PANEL);
            text(&screen, box[0] + 14, box[1] + 12, "Watch another?", 18, true, TEXT, NULL);
            char s[64]; snprintf(s, sizeof s, "Back to the usual loop in %d s", left);
            text(&screen, box[0] + 14, box[1] + 40, s, 14, false, FAINT, NULL);
            for (int i = 0; i < 2; i++) {
                k_rrect(&screen, btn[i][0], btn[i][1], btn[i][2], btn[i][3], 14, i ? GOLD : BUTTON_HI);
                text(&screen, (btn[i][0] + btn[i][2]) / 2.0f, (btn[i][1] + btn[i][3]) / 2.0f, i ? "Done" : "Again", 22, true, i ? GOLD_TEXT : TEXT, "mm");
            }
            show_box(box); shown = left;
        }
        hit = k_taps_poll(&t, btn, 2);
        clock_update(false); kp_present();
        if (k_sim > 0) k_advance(0.03); else kp_sleep(0.03);
    }
    pr.down = false;
    wizard_on = false;
    if (hit == 0) {
        char code[4]; int sp;
        if (wizard(code, &sp)) { start_wizard(code, sp); return; }
    }
    restore();
    finish();                                                 /* (turned back to how it's held, then the loop's next) */
}

/* ---------------------------------------------------------------- Settings */
static char wiz_code[4]; static int wiz_sp; static bool wiz_picked;
#ifndef CUBES_ONLY3
static void label_wizard(char *b, int n) { snprintf(b, (size_t)n, "Wizard \xE2\x80\xBA"); }
static void label_puzzles(char *b, int n) { snprintf(b, (size_t)n, "Puzzles: %s", PUZZLE_LABELS[puzzles]); }
static void label_methods(char *b, int n) { snprintf(b, (size_t)n, "Methods: %s", METHOD_LABELS[methods]); }
#endif
static void label_speed(char *b, int n) { snprintf(b, (size_t)n, "Speed: %s", SPEED_LABELS[speed]); }
static void label_clock(char *b, int n) { snprintf(b, (size_t)n, "Clock: %s", h24 ? "24-hour" : "12-hour"); }
#ifndef CUBES_ONLY3
static void tap_wizard(void) { wiz_picked = wizard(wiz_code, &wiz_sp); k_settings_close = true; }
static void tap_puzzles(void) { puzzles = (puzzles + 1) % 10; k_conf_set(&conf, "cubes.conf", "PUZZLES", PUZZLE_KEYS[puzzles]); }
static void tap_methods(void) { methods = (methods + 1) % 3; k_conf_set(&conf, "cubes.conf", "METHODS", METHOD_KEYS[methods]); }
#endif
static void tap_speed(void) { speed = (speed + 1) % 4; k_conf_set(&conf, "cubes.conf", "SPEED", SPEED_KEYS[speed]); }
static void tap_clock(void) { h24 = !h24; k_conf_set(&conf, "cubes.conf", "CLOCK_24H", h24 ? "1" : "0"); }
static void show_page(void) { cfx_hide(); cfx_show(0, 0, 0, 0); kp_present(); }
static void settings(void)
{
#ifdef CUBES_ONLY3
    static const koption O[] = { { "speed", label_speed, tap_speed }, { "clock", label_clock, tap_clock } };
#else
    static const koption O[] = { { "wizard", label_wizard, tap_wizard }, { "puzzles", label_puzzles, tap_puzzles },
                                  { "methods", label_methods, tap_methods }, { "speed", label_speed, tap_speed },
                                  { "clock", label_clock, tap_clock } };
#endif
    wiz_picked = false;
    k_settings(&screen, show_page, O, (int)(sizeof O / sizeof O[0]), GOLD, GOLD_TEXT);
    if (wiz_picked) { start_wizard(wiz_code, wiz_sp); return; }
    /* back: a new lesson if the puzzle playing is no longer one of those chosen, else the lesson as it was */
    char ord[32][4]; int n = order(ord), at = -1;
    for (int i = 0; i < n; i++) if (!strcmp(ord[i], lesson->code)) { at = i; break; }
    if (at < 0 && !wizard_on) {                               /* (the wizard's own puzzle plays on regardless) */
        turn_no = -1; paused = false;
        memcpy(screen.px, base.px, (size_t)W * H * 4); cfx_show(0, 0, 0, 0); clock_update(true);
        new_lesson(NULL); draw_controls(); item_start = now(); kp_present();
        return;
    }
    if (at >= 0) turn_no = at;
    restore();
}

/* ---------------------------------------------------------------- running */
int cubes_main(void)
{
    const char *e;
    kp_start();
    if (((e = getenv("APP_SIM")) && *e) || ((e = getenv("CUBES_SIM")) && *e)) k_sim = atof(e);
    if (((e = getenv("APP_SEED")) && *e) || ((e = getenv("CUBES_SEED")) && *e)) k_seed(&R, (uint64_t)atoll(e));
    else k_seed(&R, (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    read_settings();
    if (cfx_open((e = getenv("CUBES_FB")) && *e ? e : "/dev/fb0") != 0) { printf("cubes: couldn't open the screen\n"); return 1; }
    cfx_rotate(kp_rotated());                                 /* (the screen upside down: Device settings > Display) */
    cfx_region(CUBE_BOX[0], CUBE_BOX[1], CUBE_BOX[2], CUBE_BOX[3]);
    screen = k_view(cfx_background(), W, H, W);
    base = k_new(W, H);
    if (!base.px) { printf("cubes: no memory\n"); return 1; }
    make_background();
    memcpy(screen.px, base.px, (size_t)W * H * 4);
    cfx_show(0, 0, 0, 0);
    clock_init(); clock_update(true);
    backlight();
    last_touch = now();
    new_lesson(NULL);
    kp_present();
    while (!quit_) {
        double t0 = now();
        if (k_sim > 0 && t0 >= k_sim) break;
        kpress ev[4]; int nev = k_presses(&pr, ev, 4);
        if (pr.down || nev) last_touch = now();
        bool held = false;
        for (int i = 0; i < nev; i++) { if (ev[i].kind == K_HOLD) held = true; else if (ev[i].kind == K_TAP) tap(ev[i].x, ev[i].y); }
        if (held) { draw_hold(0); settings(); continue; }
        draw_hold(k_hold_frac(&pr));
        bool turning = anim.on;
        if (anim.on) step_turn();
        else if (homing) {
            if (home_at < home.n) { start_turn(home.m[home_at++], false, -1, DONE_NONE); turning = true; }
            else { homing = false; new_lesson(NULL); }
        } else if (seek >= 0) seek_step();
        else tick();
        turning = turning || anim.on;
        if (paused && seek < 0 && !anim.on && now() - last_touch > RESUME_SECS) set_paused(false);
        if (turning) cfx_draw();
        clock_update(false);
        backlight();
        kp_present();
        if (k_sim > 0) k_advance(FRAME_SECS);
        else {
            double dt = FRAME_SECS - (now() - t0);
            if (dt > 0) kp_sleep(turning ? dt : 0.03);
        }
    }
    job_wait(&ahead);
    return 0;
}
