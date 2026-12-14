/*
 * Wacky machine in C: wacky.py on the kit (kit/), the app on the frame (and a microcontroller's). A chain-reaction
 * machine builds itself part by part, a hand drops the first ball, each part sets off the next, down a tube, along
 * the bottom, until the last ball flicks the switch and the job gets done; then it packs itself away and the next
 * machine starts building. The parts and the jobs: parts.c. Its functions are wacky.py's, under the same names.
 *
 * Not the same as wacky.py: its own random numbers (krng), so the same seed makes a different machine; the fixed
 * parts drawn twice the size are halved by 2x2 averages (Pillow's LANCZOS: sharper).
 * Environment as wacky.py's: WACKY_FB (the screen), WACKY_PARTS, WACKY_END, WACKY_BUILD (with APP_SIM), APP_SIM,
 * APP_NOW, APP_SEED, APP_DATA.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"
#include "kfx.h"
#include "parts.h"

#define W KIT_W
#define H KIT_H
#define FPS 20
static const int HEAD[4] = { 10, 6, 400, 92 };
static const int CARD[4] = { 408, 6, 790, 82 };
static const int HOLD_BAR[4] = { 18, 88, 178, 91 };
#define CLEAR_EACH 0.5                           /* (one part going, when it packs away) */
#define READY_SECS 2.5
#define DONE_SECS 12                             /* (the job done, before the next run or machine) */
#define NAVY RGB(64, 110, 190)
#define NAVY_TEXT RGB(250, 250, 255)
static const char *const FACTS[] = {
    "A chain reaction is when each thing makes the next thing happen, like a row of dominoes.",
    "Rube Goldberg was a cartoonist who drew silly machines that did simple jobs in the most complicated way.",
    "A seesaw is a lever: push one end down and the other end goes up.",
    "A pulley changes the way a pull goes: pull down on one side of the rope, and the other side goes up.",
    "A ball rolling downhill turns its height into speed. That's what makes the whole machine go.",
    "Engineers test their machines again and again, and fix each bit that doesn't work.",
    "The ball at the start passes its push along: to the dominoes, then the hammer, then the next ball.",
    "A trampoline stores the ball's fall in its stretchy bed, and gives it back as a bounce.",
    "A candle's flame is hot enough to burn through string, but it needs air: no air, no flame.",
    "A balloon rocket pushes air out of the back, and the air pushes the balloon forwards.",
    "Things that float, like a rubber duck, go up when the water under them goes up.",
    "A catapult is a lever too: a heavy weight on the short end flings the long end up fast.",
    "Each bar of a xylophone plays a different note: the shorter the bar, the higher the note.",
    "A fan pushes air, and moving air (wind) can push a sail, a pinwheel or a kite.",
};
#define NFACTS ((int)(sizeof FACTS / sizeof FACTS[0]))
enum { BUILD, READY, RUN, DONE, CLEAR };

static krng R;
static kconf conf, device;
static kimg screen, bg;                         /* (bg: what's behind the moving parts now: the wall, the fixed parts, lit or dark) */
static khold hold;
static volatile int quit_;
void wacky_stop(void) { quit_ = 1; }

#define NITEMS 9
static Item items[NITEMS];
static int nitems, kinds[5], end_job, machine_no, built, phase, fact_i;
static double phase_at, run_len, night_at;
static bool lit;
static struct { double t0, x, y; } poofs[NITEMS * 2];
static int npoofs;
static struct { int hour, min, machine; char head[96], body[256]; bool lit, ok; } shown;

static int find(const char *const *names, int n, const char *s, int len)
{
    for (int i = 0; i < n; i++) if ((int)strlen(names[i]) == len && !strncmp(names[i], s, (size_t)len)) return i;
    return -1;
}

static double build_secs(void)
{
    const char *e = getenv("WACKY_BUILD");
    if (k_sim > 0 && e && *e) return atof(e);
    const char *b = k_conf_get(&conf, "BUILD", "1");
    return !strcmp(b, "2") ? 120 : !strcmp(b, "5") ? 300 : 60;
}
/* seconds between parts appearing (the first at once; the run after the last's turn) */
static double build_each(void) { return build_secs() / nitems; }

/* ---- pictures */
/* (drawn again each time, not kept: a whole picture less, for a microcontroller) */
static void wall_picture(kimg *wall)
{
    k_fill(wall, WALL);
    for (int x = 0; x < W; x += 20) k_rect(wall, x, 0, x, H - 1, RGB(216, 222, 216));
    for (int y = 0; y < H; y += 20) k_rect(wall, 0, y, W - 1, y, RGB(216, 222, 216));
    for (int x = 0; x < W; x += 100) k_rect(wall, x, 0, x, H - 1, RGB(204, 212, 206));
    for (int y = 0; y < H; y += 100) k_rect(wall, 0, y, W - 1, y, RGB(204, 212, 206));
}

/* the wall with the first n items' fixed parts on it (dark: at night) into bg */
static void compose(int n)
{
    wall_picture(&bg);
    for (int i = 0; i < n; i++) if (items[i].layer.px) k_paste_layer(&bg, &items[i].layer, items[i].layer_box[0], items[i].layer_box[1]);
    if (!lit) k_toward(&bg, NIGHT, 0.55f);
}

static void show_bg(const int *box)
{
    if (box) {
        kimg d = k_sub(&screen, box[0], box[1], box[2] - box[0], box[3] - box[1]), s = k_sub(&bg, box[0], box[1], d.w, d.h);
        k_paste(&d, &s, 0, 0); kfx_dirty(box[0], box[1], d.w, d.h);
    } else { k_paste(&screen, &bg, 0, 0); kfx_dirty(0, 0, W, H); }
    shown.ok = false;
}

/* ---- machines */
static void make_machine(void)
{
    const char *e = getenv("WACKY_PARTS"), *en = getenv("WACKY_END");
    int n = 0;
    if (k_sim > 0 && e && *e)
        for (const char *p = e; *p && n < 5;) {
            const char *c = strchr(p, ','); int len = c ? (int)(c - p) : (int)strlen(p), k = find(PART_NAMES, NPARTS, p, len);
            if (k >= 0) kinds[n++] = k;
            p += len + (c ? 1 : 0);
        }
    if (n < 5) {                                                      /* (five of the parts, in a new order) */
        int all[NPARTS]; for (int i = 0; i < NPARTS; i++) all[i] = i;
        for (int i = 0; i < 5; i++) { int j = k_randrange(&R, i, NPARTS), t = all[i]; all[i] = all[j]; all[j] = t; kinds[i] = all[i]; }
    }
    end_job = k_sim > 0 && en && *en ? find(JOB_NAMES, NJOBS, en, (int)strlen(en)) : -1;
    if (end_job < 0) { end_job = k_randrange(&R, 0, NJOBS + 1); if (end_job == NJOBS) end_job = 0; }   /* (the light a little more often: it's the classic) */
    for (int i = 0; i < nitems; i++) k_free(&items[i].layer);
    nitems = 0;
    item_make(&items[nitems++], STARTER, 0, 1, S1, &R, 0);
    for (int i = 0; i < 5; i++) {
        if (i == 3) item_make(&items[nitems++], CHUTE, 760, 1, S1, &R, 0);
        if (i < 3) item_make(&items[nitems++], kinds[i], 40 + i * SW, 1, S1, &R, 0);
        else item_make(&items[nitems++], kinds[i], 760 - (i - 3) * SW, -1, S2, &R, 0);
    }
    item_make(&items[nitems++], ENDING, 280, -1, S2, &R, end_job);
}

static bool night(void) { return k_is_night(&device, k_wall()); }

static void plan_run(void)
{
    double t = 0; uint32_t c = 0;
    for (int i = 0; i < nitems; i++) t = item_plan(&items[i], t, &c);
    run_len = t;
}

static void new_machine(void)
{
    make_machine();
    for (int i = 0; i < nitems; i++) { item_static(&items[i]); item_sprites(&items[i]); }
    machine_no++;
    lit = !night();
    plan_run();                                                       /* (where everything stands, before the run too) */
    phase = BUILD; phase_at = k_now(); built = 0; npoofs = 0;
    compose(0); show_bg(NULL);
    kfx_light_k(lit ? 1.0f : 0.5f, NIGHT);
}

static void set_lit(bool l)
{
    if (l == lit) return;
    lit = l;
    compose(phase == BUILD || phase == CLEAR ? built : nitems); show_bg(NULL);
    kfx_light_k(lit ? 1.0f : 0.5f, NIGHT);
}

/* ---- the top */
static bool facts_on(void) { return strcmp(k_conf_get(&conf, "FACTS", "1"), "0") != 0; }

static void card_text(char *head, int hn, char *body, int bn)
{
    double now = k_now();
    const Item *last = &items[nitems - 1];
    if (phase == BUILD) {
        const Item *it = &items[built > 1 ? built - 1 : 0]; double each = build_each(), since = now - phase_at - (built - 1) * each;
        if (facts_on() && each > 24 && since > each * 0.55) { snprintf(head, hn, "MACHINE FACT"); snprintf(body, bn, "%s", FACTS[(fact_i + built) % NFACTS]); return; }
        snprintf(head, hn, "PART %d OF %d: %s", built, nitems, it->build_title ? it->build_title : it->title); snprintf(body, bn, "%s", it->build_say);
        return;
    }
    if (phase == CLEAR) { snprintf(head, hn, "ALL DONE"); snprintf(body, bn, "This machine is packing itself away. A new one is coming!"); return; }
    if (phase == READY) { snprintf(head, hn, "READY\xE2\x80\xA6"); snprintf(body, bn, "A machine with 5 parts, just to %s. Here comes the ball!", last->goal); return; }
    if (phase == RUN) {
        double t = now - phase_at; const Item *cur = &items[0];
        for (int i = 0; i < nitems; i++) if (t >= items[i].t_in || i == 0) cur = &items[i];
        if (t >= last->t_on) { snprintf(head, hn, "IT WORKED!"); snprintf(body, bn, "%s", last->say); return; }
        snprintf(head, hn, "%s", cur->title); snprintf(body, bn, "%s", cur->say);
        return;
    }
    if (facts_on() && now - phase_at > 6) { snprintf(head, hn, "MACHINE FACT"); snprintf(body, bn, "%s", FACTS[fact_i % NFACTS]); return; }
    snprintf(head, hn, "IT WORKED!"); snprintf(body, bn, "5 parts and a switch, all to %s. Wacky!", last->goal);
}

static void draw_top(void)
{
    ktm lt; k_local(k_wall(), &lt);
    char head[96], body[256]; card_text(head, sizeof head, body, sizeof body);
    if (shown.ok && shown.hour == lt.hour && shown.min == lt.min && shown.machine == machine_no && shown.lit == lit && !strcmp(shown.head, head) &&
        !strcmp(shown.body, body)) return;
    shown.ok = true; shown.hour = lt.hour; shown.min = lt.min; shown.machine = machine_no; shown.lit = lit;
    snprintf(shown.head, sizeof shown.head, "%s", head); snprintf(shown.body, sizeof shown.body, "%s", body);
    kimg d = k_sub(&screen, HEAD[0], HEAD[1], HEAD[2] - HEAD[0], HEAD[3] - HEAD[1]), src = k_sub(&bg, HEAD[0], HEAD[1], d.w, d.h);
    k_paste(&d, &src, 0, 0);
    uint32_t ink = lit ? RGB(40, 50, 70) : RGB(200, 206, 220);
    char s[200]; snprintf(s, sizeof s, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
    k_text(&d, 6, -6, s, k_font(54, true), ink, "la");
    snprintf(s, sizeof s, "Wacky machine no. %d  \xC2\xB7  job: %s", machine_no, items[nitems - 1].goal);
    k_text(&d, 9, 60, s, k_font(13, true), mixc(ink, RGB(128, 128, 128), 0.3), "la");
    hold.kept = false; hold.shown = -1;
    kfx_dirty(HEAD[0], HEAD[1], d.w, d.h);
    d = k_sub(&screen, CARD[0], CARD[1], CARD[2] - CARD[0], CARD[3] - CARD[1]); src = k_sub(&bg, CARD[0], CARD[1], d.w, d.h);
    k_paste(&d, &src, 0, 0);
    char lines[3][96]; const kfont *f = k_font(13, false);
    int n = k_wrap(body, f, d.w - 24, lines, 3), bottom = 26 + 16 * n;
    k_rrect_blend(&d, 0, 0, d.w - 1, bottom < d.h - 1 ? bottom : d.h - 1, 10, RGB(34, 44, 66), 220);
    k_text(&d, 12, 5, head, k_font(13, true), RGB(250, 200, 90), "la");
    for (int i = 0; i < n; i++) k_text(&d, 12, 22 + i * 16, lines[i], f, RGB(240, 244, 252), "la");
    kfx_dirty(CARD[0], CARD[1], d.w, d.h);
}

static void draw_hold(float k)
{
    if (k_hold_bar(&screen, HOLD_BAR, k, &hold)) kfx_show(HOLD_BAR[0], HOLD_BAR[1], HOLD_BAR[2] - HOLD_BAR[0], HOLD_BAR[3] - HOLD_BAR[1]);
}

/* ---- each frame */
static void poof(const Item *it, double now)
{
    int b[4]; item_box(it, b);
    if (npoofs < NITEMS * 2) { poofs[npoofs].t0 = now; poofs[npoofs].x = (b[0] + b[2]) / 2.0; poofs[npoofs].y = (b[1] + b[3]) / 2.0; npoofs++; }
}

static void draw(double now);
static void step(float dt)
{
    (void)dt;
    double now = k_now(), el = now - phase_at;
    if (phase == BUILD) {
        double each = build_each();
        int n = (int)(el / each) + 1; if (n > nitems) n = nitems;
        while (built < n) {
            Item *it = &items[built++];
            compose(built); show_bg(it->layer_box); poof(it, now);
        }
        if (el > nitems * each) { phase = READY; phase_at = now; }
    } else if (phase == READY && el > READY_SECS) { phase = RUN; phase_at = now; }
    else if (phase == RUN) {
        if (el > run_len) { phase = DONE; phase_at = now; fact_i++; }
    } else if (phase == DONE && el > DONE_SECS) { phase = CLEAR; phase_at = now; built = nitems; }
    else if (phase == CLEAR) {
        int n = nitems - (int)(el / CLEAR_EACH) - 1; if (n < 0) n = 0;
        while (built > n) {
            Item *it = &items[--built];
            compose(built); show_bg(it->layer_box); poof(it, now);
        }
        if (n == 0 && el > nitems * CLEAR_EACH + 0.6) new_machine();
    }
    if (now >= night_at) {                                            /* (day or night: checked once a minute) */
        night_at = now + 60;
        k_conf_read(&device, "../device.conf");
        set_lit(!night());
    }
    draw_top();
    draw(now);
}

static void draw(double now)
{
    kfx_clear();
    double t = phase == RUN ? now - phase_at : phase == DONE ? 1e6 : NONE;
    int n = phase == BUILD || phase == CLEAR ? built : nitems;
    for (int i = 0; i < n; i++) { items[i].now = now; item_draw(&items[i], t); }
    int m = 0;
    for (int i = 0; i < npoofs; i++) if (now - poofs[i].t0 < 0.5) poofs[m++] = poofs[i];
    npoofs = m;
    for (int i = 0; i < npoofs; i++) {
        double k = (now - poofs[i].t0) / 0.5;
        kfx_group(); kfx_shade(512);
        kfx_alpha((int)(200 * (1 - k)));
        for (int j = 0; j < 8; j++) {
            double a = j * M_PI / 4, r = 20 + 40 * k;
            kfx_dot((float)(poofs[i].x + r * cos(a)), (float)(poofs[i].y + r * sin(a) * 0.6), (float)(7 * (1 - k) + 2), RGB(250, 250, 250));
        }
        kfx_alpha(256); kfx_shade(256);
    }
    kfx_frame();
}

/* ---- Settings: how long each machine takes to build, facts */
static void build_label(char *b, int n)
{
    const char *v = k_conf_get(&conf, "BUILD", "1");
    snprintf(b, (size_t)n, "Building each machine: %s", !strcmp(v, "2") ? "2 minutes" : !strcmp(v, "5") ? "5 minutes" : "1 minute");
}
static void build_tap(void)
{
    const char *v = k_conf_get(&conf, "BUILD", "1");
    k_conf_set(&conf, "wacky.conf", "BUILD", !strcmp(v, "1") ? "2" : !strcmp(v, "2") ? "5" : "1");
}
static void facts_label(char *b, int n) { snprintf(b, (size_t)n, "Machine facts: %s", facts_on() ? "On" : "Off"); }
static void facts_tap(void) { k_conf_set(&conf, "wacky.conf", "FACTS", facts_on() ? "0" : "1"); }
static void show_page(void) { kfx_show(0, 0, 0, 0); kfx_forget(); kp_present(); }
static void settings(void)
{
    static const koption opts[] = { { "build", build_label, build_tap }, { "facts", facts_label, facts_tap } };
    k_settings(&screen, show_page, opts, 2, NAVY, NAVY_TEXT);
    show_bg(NULL); kfx_show(0, 0, 0, 0); kfx_forget();
}

int wacky_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_conf_read(&conf, "wacky.conf");
    k_conf_read(&device, "../device.conf");
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    if (kfx_open((e = getenv("WACKY_FB")) && *e ? e : "/dev/fb0") != 0) { printf("wacky: couldn't open the screen\n"); return 1; }
    kfx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    screen = kfx_screen();
    bg = k_new(W, H);
    if (!bg.px) { printf("wacky: no memory\n"); return 1; }
    hold.shown = -1;
    fact_i = k_randrange(&R, 0, NFACTS);
    new_machine();
    night_at = k_now() + 60;
    kfx_show(0, 0, 0, 0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
