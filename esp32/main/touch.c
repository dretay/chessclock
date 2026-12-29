/* The GSL3680: it has no firmware of its own, so it's sent it at every start (from the flash partition touchfw:
 * third_party/gsl3680.bin, tools/fetch_deps.sh, tools/flash.sh),
 * about a second, in the task here. Then it's read 60 times a second.
 *
 * Its registers, the start's order and the report's layout are as chipguyhere's driver has them, measured on this board
 * (where a touch is, on this one, was measured again: calibrate.c):
 * github.com/chipguyhere/JC8012P4A1C_display (src/gsl3680_touch.cpp, MIT licence, (c) 2026 chipguyhere). */
#include "touch.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "board.h"
#include "frame.h"
#include "store.h"

#define PAGE (4 + 128)                    /* a page's number, its 32 words; 0xFFFFFFFF: after the last */
static const uint8_t *fw, *fw_end;

static i2c_master_dev_handle_t dev;
static volatile uint32_t state;           /* bit 31 a finger down, x << 16, y: one word, so never half changed */
static bool flipped;
static volatile uint32_t raw;             /* the same, as the controller says it (the calibration's) */
/* the calibration (calibrate.c): x = a[0] rx + a[1] ry + a[2], y likewise, in the frame's pixels, the right way up as it
   was then (flip). Until there is one, the first board's (28 Dec 2026, the worst of five targets 3 px off): its axes
   are the frame's, not swapped as chipguyhere's driver has them */
typedef struct { uint32_t magic; float a[6]; uint32_t flip; } cal_t;
#define CAL_MAGIC 0x31414354u                                     /* "TCA1" */
#define CAL_FILE "../touchcal"
static cal_t cal = { CAL_MAGIC, { 0.4798f, -0.0016f, 0.4f, 0.0001f, 0.5700f, -20.0f }, 0 };
static const cal_t FIRST = { CAL_MAGIC, { 0.4798f, -0.0016f, 0.4f, 0.0001f, 0.5700f, -20.0f }, 0 };
static volatile bool calibrated;
static volatile uint32_t reads, fails; static uint8_t last[24]; static volatile int64_t last_good, last_raw;

static bool put(uint8_t reg, const void *data, size_t n)
{
    uint8_t b[5] = { reg };
    memcpy(b + 1, data, n);
    return i2c_master_transmit(dev, b, n + 1, 50) == ESP_OK;
}
static bool put1(uint8_t reg, uint8_t v) { return put(reg, &v, 1); }
static bool get(uint8_t reg, void *data, size_t n) { return i2c_master_transmit_receive(dev, &reg, 1, data, n, 50) == ESP_OK; }
static void ms(int n) { vTaskDelay(pdMS_TO_TICKS(n)); }

static void reset(void)
{
    gpio_set_level(PIN_TOUCH_RESET, 0); ms(20);
    gpio_set_level(PIN_TOUCH_RESET, 1); ms(20);
    put1(0xE0, 0x88); ms(10);                             /* its core stopped */
    put1(0xE4, 0x04); ms(10);
    put(0xBC, (uint8_t[4]){ 0 }, 4); ms(10);
}

static bool begin(void)
{
    const gpio_config_t out = { .pin_bit_mask = 1ULL << PIN_TOUCH_RESET | 1ULL << PIN_TOUCH_INT, .mode = GPIO_MODE_OUTPUT };
    gpio_config(&out);
    gpio_set_level(PIN_TOUCH_INT, 0);
    gpio_set_level(PIN_TOUCH_RESET, 0); ms(10);
    gpio_set_level(PIN_TOUCH_RESET, 1); ms(60);
    gpio_set_direction(PIN_TOUCH_INT, GPIO_MODE_INPUT);
    uint8_t b[4];
    if (!get(0xF0, b, 4)) { printf("touch: no answer from the controller\n"); return false; }
    put1(0xE0, 0x88); ms(20);
    put1(0x88, 0x01); ms(5);
    put1(0xE4, 0x04); ms(5);
    put1(0xE0, 0x00); ms(20);
    reset();
    int bad = 0;
    for (const uint8_t *p = fw; p + PAGE <= fw_end && memcmp(p, "\xFF\xFF\xFF\xFF", 4); p += PAGE) {
        bad += !put(0xF0, p, 4);
        for (int i = 0; i < 128; i += 4) bad += !put((uint8_t)i, p + 4 + i, 4);
    }
    put1(0xE0, 0x00); ms(10);
    reset();
    put1(0xE0, 0x00); ms(40);
    const bool up = get(0xB0, b, 4) && b[0] == 0x5A && b[1] == 0x5A && b[2] == 0x5A && b[3] == 0x5A;
    printf("touch: %s (%d writes failed)\n", up ? "ready" : "the controller didn't start", bad);
    return up;
}

static void touch_task(void *arg)
{
    for (int i = 0; !begin(); i++) {
        if (i == 2) { printf("touch: given up on\n"); vTaskDelete(NULL); }
        ms(500);
    }
    int64_t good = 0;
    for (;; ms(15)) {
        uint8_t d[24];
        const int64_t t = esp_timer_get_time();
        reads++;
        const bool ok = get(0x80, d, sizeof d);
        if (!ok) fails++;
        else if (d[0]) { memcpy(last, d, sizeof d); last_raw = t; }      /* (for the command `touch`) */
        if (ok)
            for (int i = 0; i < (d[0] > 5 ? 5 : d[0]); i++) {      /* the first finger with a place */
                const uint8_t *p = d + 4 + 4 * i;
                const int sy = p[0] | p[1] << 8, sx = p[2] | (p[3] & 0x0F) << 8;
                if (sy & 0xF000) continue;                          /* (flagged: just landing, or lifting) */
                int x, y;
                {
                    const float fx = cal.a[0] * sx + cal.a[1] * sy + cal.a[2], fy = cal.a[3] * sx + cal.a[4] * sy + cal.a[5];
                    x = (int)lroundf(fx); y = (int)lroundf(fy);
                    if (cal.flip != flipped) { x = SCENE_W - 1 - x; y = SCENE_H - 1 - y; }
                    x = x < 0 ? 0 : x >= SCENE_W ? SCENE_W - 1 : x; y = y < 0 ? 0 : y >= SCENE_H ? SCENE_H - 1 : y;
                }
                state = 1u << 31 | (uint32_t)x << 16 | (uint32_t)y;
                raw = 1u << 31 | (uint32_t)sx << 16 | (uint32_t)sy;
                good = t; last_good = t;
                break;
            }
        if (t - good > 60000) state = raw = 0;                           /* (one report missed isn't a finger lifted) */
    }
}

void touch_start(bool flip)
{
    flipped = flip;
    if (store_load(CAL_FILE, &cal, sizeof cal) == sizeof cal && cal.magic == CAL_MAGIC) calibrated = true;
    printf("touch: %s\n", calibrated ? "calibrated" : "not calibrated yet");
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x41, "touchfw"); const void *at; esp_partition_mmap_handle_t map;
    if (!p || esp_partition_mmap(p, 0, p->size, ESP_PARTITION_MMAP_DATA, &at, &map) != ESP_OK || !memcmp(at, "\xFF\xFF\xFF\xFF", 4)) { printf("touch: no firmware for it in flash (tools/flash.sh writes it)\n"); return; }
    fw = at; fw_end = fw + p->size;
    const i2c_device_config_t c = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = ADDR_TOUCH, .scl_speed_hz = 400000 };
    if (i2c_master_bus_add_device(board_i2c, &c, &dev) != ESP_OK) return;
    xTaskCreatePinnedToCore(touch_task, "touch", 4096, NULL, 5, NULL, 1);
}
void touch_report(void)
{
    const int64_t t = esp_timer_get_time(); const uint32_t s = state;
    printf("touch: %s %u,%u; %u reads, %u failed; a finger %.1f s ago, flagged %.1f s ago; last report:", s >> 31 ? "DOWN" : "up", (unsigned)(s >> 16 & 0x7FFF), (unsigned)(s & 0xFFFF),
           (unsigned)reads, (unsigned)fails, last_good ? (t - last_good) / 1e6 : -1, last_raw ? (t - last_raw) / 1e6 : -1);
    for (int i = 0; i < 24; i++) printf(" %02x", last[i]);
    printf("\n");
}
bool touch_raw(int *rx, int *ry)
{
    const uint32_t s = raw;
    if (!(s >> 31)) return false;
    *rx = s >> 16 & 0x7FFF; *ry = s & 0xFFFF;
    return true;
}
bool touch_calibrated(void) { return calibrated; }
void touch_set_calibration(const float a[6])
{
    calibrated = false;
    if (!a) { cal = FIRST; return; }
    cal.magic = CAL_MAGIC; memcpy(cal.a, a, sizeof cal.a); cal.flip = flipped;
    calibrated = true;
}
void touch_save_calibration(void) { if (calibrated) store_save(CAL_FILE, &cal, sizeof cal); }
void touch_forget_calibration(void) { calibrated = false; cal = FIRST; store_save(CAL_FILE, NULL, 0); }
bool touch_read(int *x, int *y)
{
    const uint32_t s = state;
    if (!(s >> 31)) return false;
    *x = s >> 16 & 0x7FFF; *y = s & 0xFFFF;
    return true;
}
