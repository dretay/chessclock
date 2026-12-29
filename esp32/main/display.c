/* The JD9365 panel on the P4's MIPI DSI, two lanes. It's scanned from PSRAM all the time, from one of two buffers: the
 * task here (on the second core) scales what changed into the other, then has the next scan start from that. So a frame is
 * never shown half drawn, and the app is already on the next one. */
#include "display.h"
#include <string.h>
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_ldo_regulator.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "board.h"
#include "frame.h"
#include "jd9365_init.h"

static const char *TAG = "display";
static esp_lcd_panel_handle_t dpi;
static uint16_t *fb[2];
static bool flipped, lit;
static int level = 100;
static SemaphoreHandle_t work, idle, scanned;       /* a frame to draw; none being drawn; the panel starts a scan */
static volatile uint32_t scan_us;                   /* when it last did */
static display_stats_t st;

/* a scan ended and the next has begun, from the buffer last shown */
static bool IRAM_ATTR on_scan(esp_lcd_panel_handle_t p, esp_lcd_dpi_panel_event_data_t *e, void *ctx)
{
    BaseType_t woken = pdFALSE;
    scan_us = (uint32_t)esp_timer_get_time();
    xSemaphoreGiveFromISR(scanned, &woken);
    return woken == pdTRUE;
}

unsigned draw_spare;                                 /* (the draw task's stack never used: port.c's stats) */
static void draw_task(void *arg)
{
    int back = 1;
    uint32_t shown_us = (uint32_t)esp_timer_get_time();
    for (;;) {
        xSemaphoreTake(work, portMAX_DELAY);
        /* the back buffer is free once a scan has begun since the last change of buffers (with room for one that was just
           beginning then, and had already chosen) */
        while ((int32_t)(scan_us - shown_us) < 200)
            if (xSemaphoreTake(scanned, pdMS_TO_TICKS(100)) != pdTRUE) { st.late++; break; }
        const int64_t t0 = esp_timer_get_time();
        int y0, y1;
        frame_draw(fb[back], flipped, &y0, &y1);
        if (y1 > y0) {
            esp_lcd_panel_draw_bitmap(dpi, 0, y0, PANEL_W, y1, fb[back]);    /* (a buffer of its own: no copy, shown next) */
            shown_us = (uint32_t)esp_timer_get_time();
            back = !back;
        }
        st.draw_us += (uint32_t)(esp_timer_get_time() - t0);
        draw_spare = uxTaskGetStackHighWaterMark(NULL);
        st.shown++;
        if (!lit) { lit = true; display_backlight(level); }
        xSemaphoreGive(idle);
    }
}

static volatile uint32_t pictures;
uint32_t display_pictures(void) { return pictures; }
void display_present(void)
{
    if (!dpi) return;
    xSemaphoreTake(idle, portMAX_DELAY);
    const int tiles = frame_take();
    st.tiles += (uint32_t)tiles;
    if (tiles) pictures++;
    xSemaphoreGive(tiles ? work : idle);
}

static void wait_drawn(void) { if (dpi) { xSemaphoreTake(idle, portMAX_DELAY); xSemaphoreGive(idle); } }

void display_stats(display_stats_t *s) { *s = st; memset(&st, 0, sizeof st); }

int display_backlight_now(void) { return level; }
void display_backlight(int percent)
{
    level = percent < 0 ? 0 : percent > 100 ? 100 : percent;
    if (!lit) return;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, (uint32_t)level * 1023 / 100);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

static esp_err_t start(panel_t panel)
{
    const ledc_timer_config_t timer = { .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_10_BIT, .timer_num = LEDC_TIMER_0,
                                        .freq_hz = 5000, .clk_cfg = LEDC_AUTO_CLK };
    const ledc_channel_config_t light = { .gpio_num = PIN_BACKLIGHT, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = LEDC_CHANNEL_0,
                                          .timer_sel = LEDC_TIMER_0, .duty = 0 };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "backlight");
    ESP_RETURN_ON_ERROR(ledc_channel_config(&light), TAG, "backlight");
    const gpio_config_t reset = { .pin_bit_mask = 1ULL << PIN_LCD_RESET, .mode = GPIO_MODE_OUTPUT };
    gpio_set_level(PIN_LCD_RESET, 0);
    ESP_RETURN_ON_ERROR(gpio_config(&reset), TAG, "reset pin");

    /* the DSI's own supply, then its bus */
    static esp_ldo_channel_handle_t phy;
    const esp_ldo_channel_config_t ldo = { .chan_id = 3, .voltage_mv = 2500 };
    ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&ldo, &phy), TAG, "the DSI's supply");
    esp_lcd_dsi_bus_handle_t bus;
    const esp_lcd_dsi_bus_config_t bc = { .bus_id = 0, .num_data_lanes = 2, .lane_bit_rate_mbps = panel == PANEL_NEW ? 1500 : 1000 };
    ESP_RETURN_ON_ERROR(esp_lcd_new_dsi_bus(&bc, &bus), TAG, "the DSI bus");
    esp_lcd_panel_io_handle_t io;
    const esp_lcd_dbi_io_config_t dc = { .virtual_channel = 0, .lcd_cmd_bits = 8, .lcd_param_bits = 8 };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_dbi(bus, &dc, &io), TAG, "the DSI's commands");

    /* The new panel's clock is 70 MHz in Guition's settings, which the P4 can't divide down to: 80, with a longer front
       porch, so a row takes as long. About 52 (old) and 60 (new) scans a second. */
    const bool n = panel == PANEL_NEW;
    const esp_lcd_dpi_panel_config_t pc = {
        .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT, .dpi_clock_freq_mhz = n ? 80 : 60,
        .in_color_format = LCD_COLOR_FMT_RGB565, .out_color_format = LCD_COLOR_FMT_RGB565, .num_fbs = 2,
        .video_timing = { .h_size = PANEL_W, .v_size = PANEL_H, .hsync_pulse_width = 20, .hsync_back_porch = 20, .hsync_front_porch = n ? 166 : 40,
                          .vsync_pulse_width = 4, .vsync_back_porch = n ? 10 : 8, .vsync_front_porch = 20 },
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_dpi(bus, &pc, &dpi), TAG, "the panel's buffers");

    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_LCD_RESET, 1);
    vTaskDelay(pdMS_TO_TICKS(120));
    uint8_t id[3] = { 0 };
    esp_lcd_panel_io_rx_param(io, 0x04, id, sizeof id);       /* (only for the log) */
    printf("display: the %s panel, id %02X %02X %02X\n", n ? "new" : "old", id[0], id[1], id[2]);
    const uint8_t first[][2] = { { 0xE0, 0x00 }, { 0x36, 0x00 }, { 0x3A, 0x55 }, { 0x80, 0x01 } };   /* page 0; RGB; 16-bit; two lanes */
    for (int i = 0; i < 4; i++) ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, first[i][0], &first[i][1], 1), TAG, "the panel's commands");
    const uint8_t (*seq)[2] = n ? JD9365_NEW : JD9365_OLD;
    const int count = n ? sizeof JD9365_NEW / 2 : sizeof JD9365_OLD / 2;
    for (int i = 0; i < count; i++) ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, seq[i][0], &seq[i][1], 1), TAG, "the panel's settings");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x11, NULL, 0), TAG, "sleep out");
    vTaskDelay(pdMS_TO_TICKS(120));
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x29, NULL, 0), TAG, "display on");
    vTaskDelay(pdMS_TO_TICKS(20));

    void *a, *b;
    ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_get_frame_buffer(dpi, 2, &a, &b), TAG, "the panel's buffers");
    fb[0] = a; fb[1] = b;
    const esp_lcd_dpi_panel_event_callbacks_t cb = { .on_frame_buf_complete = on_scan };
    ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_register_event_callbacks(dpi, &cb, NULL), TAG, "the panel's events");
    return esp_lcd_panel_init(dpi);                           /* (the scan begins) */
}

bool display_init(panel_t panel, bool flip)
{
    flipped = flip;
    work = xSemaphoreCreateBinary(); idle = xSemaphoreCreateBinary(); scanned = xSemaphoreCreateBinary();
    xSemaphoreGive(idle);
    frame_wait = wait_drawn;
    if (start(panel) != ESP_OK) { dpi = NULL; return false; }
    return xTaskCreatePinnedToCore(draw_task, "draw", 4096, NULL, 10, NULL, 1) == pdPASS;
}
