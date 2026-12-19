/* The GSL3680: it has no firmware of its own, so it's sent it at every start (from the flash partition touchfw:
 * third_party/gsl3680.bin, tools/fetch_deps.sh, tools/flash.sh),
 * about a second, in the task here. Then it's read 60 times a second.
 *
 * Its registers, the start's order and the report's layout, with the sensor's size (14 x 26 electrodes, 64 steps each, its
 * axes the panel's swapped), are as chipguyhere's driver has them, measured on this board:
 * github.com/chipguyhere/JC8012P4A1C_display (src/gsl3680_touch.cpp, MIT licence, (c) 2026 chipguyhere). */
#include "touch.h"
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

#define PAGE (4 + 128)                    /* a page's number, its 32 words; 0xFFFFFFFF: after the last */
static const uint8_t *fw, *fw_end;

static i2c_master_dev_handle_t dev;
static volatile uint32_t state;           /* bit 31 a finger down, x << 16, y: one word, so never half changed */
static bool flipped;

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
        if (get(0x80, d, sizeof d))
            for (int i = 0; i < (d[0] > 5 ? 5 : d[0]); i++) {      /* the first finger with a place */
                const uint8_t *p = d + 4 + 4 * i;
                const int sy = p[0] | p[1] << 8, sx = p[2] | (p[3] & 0x0F) << 8;
                if (sy & 0xF000) continue;                          /* (flagged: just landing, or lifting) */
                int px = sy * PANEL_W / (14 * 64), py = PANEL_H - 1 - sx * PANEL_H / (26 * 64), x, y;
                px = px >= PANEL_W ? PANEL_W - 1 : px; py = py < 0 ? 0 : py;
                frame_touch(px, py, flipped, &x, &y);
                state = 1u << 31 | (uint32_t)x << 16 | (uint32_t)y;
                good = t;
                break;
            }
        if (t - good > 60000) state = 0;                           /* (one report missed isn't a finger lifted) */
    }
}

void touch_start(bool flip)
{
    flipped = flip;
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x41, "touchfw"); const void *at; esp_partition_mmap_handle_t map;
    if (!p || esp_partition_mmap(p, 0, p->size, ESP_PARTITION_MMAP_DATA, &at, &map) != ESP_OK || !memcmp(at, "\xFF\xFF\xFF\xFF", 4)) { printf("touch: no firmware for it in flash (tools/flash.sh writes it)\n"); return; }
    fw = at; fw_end = fw + p->size;
    const i2c_device_config_t c = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = ADDR_TOUCH, .scl_speed_hz = 400000 };
    if (i2c_master_bus_add_device(board_i2c, &c, &dev) != ESP_OK) return;
    xTaskCreatePinnedToCore(touch_task, "touch", 4096, NULL, 5, NULL, 1);
}
bool touch_read(int *x, int *y)
{
    const uint32_t s = state;
    if (!(s >> 31)) return false;
    *x = s >> 16 & 0x7FFF; *y = s & 0xFFFF;
    return true;
}
