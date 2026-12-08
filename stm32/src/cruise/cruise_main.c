/* The cruise countdown on the STM32F746: apps/countdown/vacation.py's countdown loop in C, driving the same
 * drawing engine (apps/system/fx/vacfx.c, built with VACFX_MCU). The scene comes from a pack loaded into SDRAM
 * over the J-Link (tools/load_pack.sh); the date and time from the chip's RTC (set in Settings > Device); the
 * trip's date and the fireworks from Settings (press and hold the screen 2 s), kept in flash.
 *
 * Commands over RTT (type them into tools/log.sh): fw, show, birds, dolphins, settings, hour 21.5 (a pretend
 * hour, held), lapse 240 (a day in 240 s, for a demo), lapse 0 (real time again), now 2027-02-15 15:50 (sets
 * the RTC), trip 2027-02-16, stats, help.
 * Not here: the screens between countdowns (fleet map, waits), MagicBand+, the backlight's night dimming. */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stm32f7xx_hal.h"
#include "SEGGER_RTT.h"
#include "open746i_c.h"
#include "hw/hw_display.h"
#include "hw/hw_touch.h"
#include "hw/hw_rtc.h"
#include "settings.h"
#include "cruise_mem.h"
#include "pack.h"
#include "vfx_api.h"

#define FPS 25
#define FROZEN 1e9f                   /* a "lapse" so slow the hour stands still (`hour H`) */
#define SHOW_DURATION 58
#define HOLD_S 2.0f                   /* press and hold this long for Settings (vacation.py HOLD_SECS) */
#define TAP_S 0.3f                    /* (the bar shows only after this) */

uint32_t heap_used(void);
static void clock_216mhz(void);

/* ------------------------------------------------------------------ small helpers */
static uint32_t rng = 0x2545F491;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static float uniform(float a, float b) { return a + (b - a) * (rnd() & 0xFFFFFF) / 16777216.0f; }
static int randint(int a, int b) { return a + (int)(rnd() % (uint32_t)(b - a + 1)); }
static float smoothf(float a, float b, float v) { float t = (v - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static float now_s(void) { return HAL_GetTick() / 1000.0f; }

/* days since 1970-01-01 (Howard Hinnant's days_from_civil) */
static int32_t days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const int32_t era = (y >= 0 ? y : y - 399) / 400;
    const uint32_t yoe = (uint32_t)(y - era * 400);
    const uint32_t doy = (153u * (uint32_t)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (uint32_t)d - 1;
    const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int32_t)doe - 719468;
}

/* ------------------------------------------------------------------ the clock: the RTC's, as of t */
static struct {
    int32_t wall_day;            /* the RTC's date (days since 1970) when t was 0 */
    float wall_sec;              /* and time of day (s), that can run past a day */
    float base_hour;             /* for a demo (lapse): the time of day the picture shows at t = 0 */
    float lapse;                 /* a day in this many seconds (0: real time) */
    int32_t trip_day;            /* the trip's date */
    int sail_minutes;
} clk;

/* the RTC read again (every minute: SysTick, from the 8 MHz crystal, and the RTC's 32 kHz one agree well) */
static void clock_sync(float t)
{
    hw_time_t r; hw_rtc_get(&r);
    clk.wall_day = days_from_civil(r.y, r.mo, r.d);
    clk.wall_sec = r.h * 3600.0f + r.mi * 60.0f + r.s - t;
    while (clk.wall_sec < 0) { clk.wall_sec += 86400; clk.wall_day--; }
}
static void settings_apply(void)
{
    clk.trip_day = days_from_civil(settings.trip_y, settings.trip_m, settings.trip_d);
    static const char *const modes[] = { "random", "show", "both", "off" };
    printf("cruise: trip %04d-%02d-%02d, fireworks %s every %d min, show at %02d:%02d\n", (int)settings.trip_y, (int)settings.trip_m,
           (int)settings.trip_d, modes[settings.fw_mode & 3], (int)settings.fw_every_min, (int)settings.show_h, (int)settings.show_m);
}

static double wall_seconds(float t) { return (double)clk.wall_day * 86400.0 + clk.wall_sec + t; }   /* since 1970 */
static float hour_at(float t)
{
    if (clk.lapse > 0) return fmodf(clk.base_hour + t / clk.lapse * 24.0f, 24.0f);
    return fmodf((float)fmod(wall_seconds(t), 86400.0) / 3600.0f, 24.0f);
}

/* ------------------------------------------------------------------ light (vacation.py lighting/set_light) */
static float set_light(float h)
{
    const float e = -cosf(h / 24.0f * 2.0f * (float)M_PI);
    const float night = smoothf(0.22f, -0.2f, e);
    const float dusk = expf(-((e - 0.02f) / 0.2f) * ((e - 0.02f) / 0.2f));
    const float wn = night, wu = dusk * (1 - night), wd = fmaxf(0.0f, 1 - wn - wu);
    int q[3] = { (int)lroundf(wd * 256), (int)lroundf(wu * 256), (int)lroundf(wn * 256) };
    q[0] += 256 - (q[0] + q[1] + q[2]);
    vfx_light(q[0], q[1], q[2], (int)(smoothf(0.35f, 0.75f, night) * 256), (int)(night * 256), (int)(dusk * 256));
    return night;
}

/* ------------------------------------------------------------------ fireworks and the nightly show */
#define GOLD 0xFFD278u
#define WHITE 0xFFFFF0u
#define BLUE 0x8CC8FFu
#define LAVENDER 0xDCC2FFu
#define RED 0xFF4659u
#define GREEN 0xA0FF84u
#define PURPLE 0xDC96FFu
static const uint32_t cue_opening[] = { GOLD, WHITE }, cue_blue[] = { BLUE, LAVENDER }, cue_red[] = { RED, GOLD },
                      cue_rainbow[] = { GOLD, RED, GREEN, BLUE, PURPLE };
typedef struct { float at; int n, gmin, gmax; const uint32_t *pal; int npal; } volley_t;
static volley_t show[40];
static int show_n, show_i;
static float show_until;
static bool fireworks_on = true;

static void show_start(float t)
{
    show_until = t + SHOW_DURATION; show_n = show_i = 0;
    const struct { int start, end; const uint32_t *pal; int npal; } parts[] = {
        { 0, 14, cue_opening, 2 }, { 14, 30, cue_blue, 2 }, { 30, 48, cue_red, 2 } };
    for (int p = 0; p < 3; p++) {
        show[show_n++] = (volley_t){ t + parts[p].start, 4, 300, 550, parts[p].pal, parts[p].npal };
        for (float at = parts[p].start + uniform(3.5f, 6.0f); at <= parts[p].end - 3 && show_n < 38; at += uniform(3.5f, 6.0f))
            show[show_n++] = (volley_t){ t + at, randint(3, 5), 300, 550, NULL, 0 };
    }
    show[show_n++] = (volley_t){ t + 48, 30, 90, 170, cue_rainbow, 5 };
    printf("cruise: fireworks show\n");
}

static bool show_active(float t)
{
    if (show_until == 0) return false;
    if (t < show_until || show_i < show_n || vfx_fireworks_active()) return true;
    show_until = 0;
    return false;
}

static void show_step(float t)
{
    while (show_i < show_n && show[show_i].at <= t) {
        const volley_t *v = &show[show_i++];
        if (v->pal) vfx_fireworks_palette(v->n, v->gmin, v->gmax, v->pal, v->npal);
        else vfx_fireworks_gap(v->n, v->gmin, v->gmax);
    }
}

/* ------------------------------------------------------------------ the theme's vfx calls (setup.bin) */
/* Each call: int32 id, int32 argc, then argc int32 args. Arrays are inline, after their count. The ids and
 * the order match vacation.py's App.__init__ (tools/make_scene_pack.py writes them). */
static bool run_setup(void)
{
    size_t len;
    const int32_t *a = vfx_mcu_find("setup.bin", &len), *end = a ? a + len / 4 : NULL;
    if (!a) { printf("cruise: no setup.bin in the pack\n"); return false; }
    while (a + 2 <= end) {
        const int32_t id = a[0], argc = a[1];
        const int32_t *v = a + 2;
        if (v + argc > end) break;
        switch (id) {
        case 1: vfx_effects(v[0]); break;
        case 2: vfx_dolphins(v[0], v[1], v[2]); break;
        case 3: vfx_fireflies(v[0], (const int *)v + 1, v[1 + v[0] * 3]); break;
        case 4: vfx_mist(v[0], v[1], v[2], v[3], v[4], v[5]); break;
        case 5: vfx_foam(v[0], (const int *)v + 1, v[1 + v[0] * 3], v[2 + v[0] * 3]); break;
        case 6: vfx_water(v[0], v[1]); break;
        case 7: vfx_lights_on(v[0]); break;
        case 8: vfx_twinkle_program((const int *)v + 1, v[0], v[1 + v[0]]); break;
        case 9: vfx_scene(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12], v[13], v[14]); break;
        case 10: vfx_cards_scale(v[0]); break;
        case 11: vfx_cards_scale3(v[0]); break;
        case 12: vfx_ambient(v[0], v[1], v[2], v[3], (const int *)v + 4); break;
        case 13: vfx_smoke(v[0], (const int *)v + 1, v[1 + v[0] * 2], v[2 + v[0] * 2], v[3 + v[0] * 2], v[4 + v[0] * 2]); break;
        case 14: vfx_smoke_behind(v[0], (const int *)v + 1); break;
        default: printf("cruise: setup.bin: unknown call %d\n", (int)id); break;
        }
        a = v + argc;
    }
    return true;
}

/* ------------------------------------------------------------------ RTT commands */
static bool cmd_show, cmd_fw, cmd_settings;
static void commands(float t)
{
    static char line[64]; static unsigned n;
    char c;
    while (SEGGER_RTT_Read(0, &c, 1) == 1) {
        if (c != '\n' && c != '\r') { if (n < sizeof line - 1) line[n++] = c; continue; }
        line[n] = 0; n = 0;
        if (!line[0]) continue;
        int y, m, d, hh, mm; float f;
        if (!strcmp(line, "fw")) cmd_fw = true;
        else if (!strcmp(line, "show")) cmd_show = true;
        else if (!strcmp(line, "birds")) vfx_demo(1);
        else if (!strcmp(line, "dolphins")) vfx_demo(2);
        else if (!strcmp(line, "settings")) cmd_settings = true;
        else if (!strcmp(line, "redraw")) vfx_redraw();
        else if (sscanf(line, "hour %f", &f) == 1) { if (!(clk.lapse > 0)) clk.lapse = FROZEN; clk.base_hour = f - t / clk.lapse * 24; }
        else if (sscanf(line, "lapse %f", &f) == 1) { const float h = hour_at(t); clk.lapse = f > 0 ? f : 0; if (f > 0) clk.base_hour = h - t / clk.lapse * 24; }
        else if (sscanf(line, "now %d-%d-%d %d:%d", &y, &m, &d, &hh, &mm) == 5) {
            const hw_time_t r = { y, m, d, hh, mm, 0 }; hw_rtc_set(&r); clock_sync(t);
        }
        else if (sscanf(line, "trip %d-%d-%d", &y, &m, &d) == 3) clk.trip_day = days_from_civil(y, m, d);
        else if (!strcmp(line, "stats")) printf("cruise: %s\n", vfx_stats());
        else printf("commands: fw, show, birds, dolphins, settings, hour H, lapse SECS (a day in; 0 real time), now YYYY-MM-DD HH:MM, trip YYYY-MM-DD, stats\n");
        printf("> %s\n", line);
    }
}

/* ------------------------------------------------------------------ for Settings */
static present_stats_t ps;
static void present_now(void) { vfx_mcu_present(&ps); }
static bool touch_scene(int *x, int *y)
{
    int px, py;
    if (!hw_touch_read(&px, &py)) return false;
    *x = px * SCENE_W / PANEL_W; *y = py * SCENE_H / PANEL_H;
    return true;
}

/* ------------------------------------------------------------------ main */
static void cycles_on(void) { CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->LAR = 0xC5ACCE55; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk; }

int main(void)
{
    SEGGER_RTT_Init();
    setvbuf(stdout, NULL, _IONBF, 0);       /* (newlib buffers a whole KB otherwise: no terminal, it thinks) */
    SCB_EnableICache();
    SCB_EnableDCache();
    HAL_Init();
    clock_216mhz();
    cycles_on();
    printf("\ncruise-f746: %u MHz\n", (unsigned)(HAL_RCC_GetHCLKFreq() / 1000000));

    if (!hw_sdram_init(HW_SDRAM_CACHED_FB_UNCACHED) || !hw_sdram_check(0, CRUISE_PACK - SDRAM_BASE) || !hw_sdram_check(CRUISE_FB - SDRAM_BASE, SDRAM_BASE + SDRAM_SIZE - CRUISE_FB)) { printf("SDRAM failed\n"); for (;;) {} }
    memset((void *)CRUISE_FB, 0, PANEL_W * PANEL_H * 2);
    if (!hw_ltdc_init((void *)CRUISE_FB, LTDC_PIXEL_FORMAT_RGB565, 0, 0, PANEL_W, PANEL_H)) {
        printf("LTDC failed\n"); for (;;) {}
    }

    hw_touch_init();
    const bool clock_kept = hw_rtc_init();
    if (!clock_kept) {                                          /* (never set, or no battery: a start, until Settings) */
        const hw_time_t r = { 2026, 12, 8, 12, 0, 0 }; hw_rtc_set(&r);
        printf("cruise: the clock wasn't set: it starts at 2026-12-08 12:00 (set it in Settings > Device)\n");
    }
    { hw_time_t r; hw_rtc_get(&r); printf("cruise: clock %04d-%02d-%02d %02d:%02d:%02d%s\n", r.y, r.mo, r.d, r.h, r.mi, r.s, clock_kept ? " (kept)" : ""); }

    /* the scene pack: loaded by the J-Link while this waits (the cache is invalidated so its view is fresh) */
    for (uint32_t said = 0;; HAL_Delay(200)) {
        SCB_InvalidateDCache_by_Addr((uint32_t *)CRUISE_PACK, 32);
        if (pack_get()) break;
        if (HAL_GetTick() - said > 5000 || !said) { said = HAL_GetTick(); printf("cruise: waiting for the scene pack (tools/load_pack.sh)\n"); }
    }
    SCB_InvalidateDCache_by_Addr((uint32_t *)CRUISE_PACK, CRUISE_PACK_MAX);
    const pack_header_t *pk = pack_get(), *pf = pack_get_flash();
    printf("cruise: scene pack, %u files, %u KB; in flash: %u files, %u KB\n", (unsigned)pk->count, (unsigned)(pk->size / 1024),
           pf ? (unsigned)pf->count : 0, pf ? (unsigned)(pf->size / 1024) : 0);
    if (!pf) printf("cruise: no flash pack: the cards won't show (tools/load_pack.sh writes it)\n");

    size_t cl;
    const pack_countdown_t *cd = vfx_mcu_find("countdown.bin", &cl);
    clk.sail_minutes = cd ? cd->sail_minutes : 16 * 60;
    fireworks_on = cd ? cd->fireworks_on : true;
    settings_load(cd);
    settings_apply();
    clock_sync(0); clk.lapse = 0;

    uint32_t t0 = HAL_GetTick();
    if (vfx_open("/dev/fb0", "scene") != 0) { printf("cruise: vfx_open failed\n"); for (;;) {} }
    if (!run_setup()) for (;;) {}
    vfx_lights_rate(90);
    vfx_dither(0);
    printf("cruise: engine ready in %u ms, heap %u KB\n", (unsigned)(HAL_GetTick() - t0), (unsigned)(heap_used() / 1024));

    float start = now_s();
    float last_check = -1e9f, next_fw = uniform(0.3f, 1.0f) * settings.fw_every_min * 60, next_party = 0, last_log = 0, night = 0;
    float last_sync = 0, hold_start = -1;
    int cards_kind = -1, cards_val = -1, frames = 0;
    float prev_h = -1;
    uint64_t busy_cycles = 0;
    for (;;) {
        const uint32_t frame_start = HAL_GetTick();
        const float t = now_s() - start;
        const int t_ms = (int)(t * 1000) & 0x3fffffff;
        commands(t);
        /* press and hold for Settings: a bar fills under the cards (vacation.py) */
        { static bool was; int tx, ty; const bool down = hw_touch_read(&tx, &ty);
          if (down && !was) { hold_start = t; printf("cruise: press at (%d, %d)\n", tx * SCENE_W / PANEL_W, ty * SCENE_H / PANEL_H); }
          if (!down && was) { hold_start = -1; vfx_hold(0); }
          was = down; }
        if (hold_start >= 0) {
            const float k = (t - hold_start - TAP_S) / (HOLD_S - TAP_S);
            vfx_hold(k >= 1 ? 256 : k > 0 ? (int)(k * 256) | 1 : 0);
            if (k >= 1) { hold_start = -1; vfx_hold(0); cmd_settings = true; }
        }
        if (cmd_settings) {
            cmd_settings = false;
            printf("cruise: Settings\n");
            bool demo = false;
            const settings_env_t env = { cd, present_now, touch_scene };
            const float paused = now_s();
            if (settings_run(&env, &demo)) { settings_apply(); cards_kind = -1; last_check = -1e9f; }
            start += now_s() - paused;                                 /* (time in Settings doesn't count) */
            clock_sync(now_s() - start); last_sync = now_s() - start;
            if (demo) show_start(now_s() - start + 0.5f);
            continue;
        }
        if (t - last_sync >= 60) { last_sync = t; if (!(clk.lapse > 0)) clock_sync(t); }
        if (cmd_fw) { cmd_fw = false; vfx_fireworks(randint(4, 7)); }
        if (cmd_show) { cmd_show = false; show_start(t); }

        if (t - last_check >= (clk.lapse > 0 && clk.lapse < FROZEN ? 0.2f : 2.0f)) {
            last_check = t;
            const float h = hour_at(t);
            night = set_light(h);
            const double wall = wall_seconds(t);
            const int32_t today = (int32_t)floor(wall / 86400.0);
            const double left = (double)clk.trip_day * 86400.0 + clk.sail_minutes * 60.0 - wall;
            const int days = today < clk.trip_day ? clk.trip_day - today : 0;
            if (left > 24 * 3600) {                                       /* days */
                if (cards_kind != 0 || cards_val != days) { vfx_days(days, 1, t_ms + 600); cards_kind = 0; cards_val = days; }
            } else if (left > 0) {                                        /* the last day: HH:MM to sailing */
                const int mins = (int)ceil(left / 60);
                if (cards_kind != 1 || cards_val != mins) { vfx_clock(mins / 60, mins % 60, 1, t_ms + 600); cards_kind = 1; cards_val = mins; }
            } else {                                                      /* sailed: "Bon voyage!" */
                if (cards_kind != 2) {
                    vfx_banner(1);
                    if (cards_kind >= 0 && left > -3600 && fireworks_on && settings.fw_mode != FW_OFF) show_start(t);
                    cards_kind = 2;
                }
                if (today == clk.trip_day && t >= next_party && fireworks_on && settings.fw_mode != FW_OFF && !show_active(t)) {
                    next_party = t + uniform(120, 300); vfx_fireworks(randint(4, 7));
                }
            }
            const bool random_on = settings.fw_mode == FW_RANDOM || settings.fw_mode == FW_BOTH;
            const bool show_on = settings.fw_mode == FW_SHOW || settings.fw_mode == FW_BOTH;
            if (t >= next_fw) {                                           /* random bursts at night */
                next_fw = t + uniform(0.5f, 1.5f) * settings.fw_every_min * 60;
                if (night > 0.6f && fireworks_on && random_on && !show_active(t)) vfx_fireworks(randint(3, 6));
            }
            /* the nightly show: when the hour passes FIREWORKS_SHOW_TIME */
            const float show_at = settings.show_h + settings.show_m / 60.0f;
            if (prev_h >= 0 && fireworks_on && show_on && fmodf(h - prev_h + 24, 24) < 12 && fmodf(show_at - prev_h + 24, 24) < fmodf(h - prev_h + 24, 24))
                show_start(t);
            prev_h = h;
        }
        show_step(t);

        const uint32_t c0 = DWT->CYCCNT;
        vfx_frame(t_ms);
        busy_cycles += DWT->CYCCNT - c0;
        vfx_mcu_present(&ps);
        frames++;

        if (t - last_log >= 10) {
            const float secs = t - last_log, mhz = HAL_RCC_GetHCLKFreq() / 1e6f;
            const int h10 = (int)(hour_at(t) * 10);
            printf("cruise: %d.%d fps, drawing %d%%, hour %d.%d, night %d%%, particles %d, cards %s %d\n",
                   (int)(frames / secs), (int)(frames * 10 / secs) % 10, (int)(busy_cycles / (secs * mhz * 1e4f)),
                   h10 / 10, h10 % 10, (int)(night * 100), vfx_particles(),
                   cards_kind == 0 ? "days" : cards_kind == 1 ? "minutes" : "sailed", cards_val);
            if (frames) printf("  to the panel: %u rows, %u px a frame; waiting for the scan %u us, copying %u us\n",
                               (unsigned)(ps.rows / frames), (unsigned)(ps.px / frames), (unsigned)(ps.wait_us / frames),
                               (unsigned)(ps.copy_us / frames));
            if (frames) printf("  of which across (CPU) %u us, waiting on the DMA2D %u us\n", (unsigned)(ps.across_us / frames), (unsigned)(ps.dma_wait_us / frames));
            memset(&ps, 0, sizeof ps);
            frames = 0; busy_cycles = 0; last_log = t;
            if (DWT->CTRL == 0 || !(CoreDebug->DEMCR & CoreDebug_DEMCR_TRCENA_Msk)) cycles_on();   /* (a J-Link attaching clears them) */
        }
        const uint32_t spent = HAL_GetTick() - frame_start;
        if (spent < 1000 / FPS) HAL_Delay(1000 / FPS - spent - 1);
    }
}

/* HSE 8 MHz -> PLL 432 MHz -> 216 MHz (as the LVGL clock's main.c) */
static void clock_216mhz(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = BOARD_HSE_HZ / 1000000;
    osc.PLL.PLLN = 432;
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLQ = 9;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) for (;;) {}
    if (HAL_PWREx_EnableOverDrive() != HAL_OK) for (;;) {}
    RCC_ClkInitTypeDef clk2 = {0};
    clk2.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk2.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk2.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk2.APB1CLKDivider = RCC_HCLK_DIV4;
    clk2.APB2CLKDivider = RCC_HCLK_DIV2;
    if (HAL_RCC_ClockConfig(&clk2, FLASH_LATENCY_7) != HAL_OK) for (;;) {}
}

void SysTick_Handler(void) { HAL_IncTick(); }

void HardFault_Handler(void)
{
    SEGGER_RTT_printf(0, "HardFault: CFSR %08x HFSR %08x MMFAR %08x BFAR %08x\n",
                      (unsigned)SCB->CFSR, (unsigned)SCB->HFSR, (unsigned)SCB->MMFAR, (unsigned)SCB->BFAR);
    for (;;) {}
}
