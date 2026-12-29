/* The room's light, from the board's camera (OV02C10, on MIPI CSI, its driver in components/ov02c10): every so often it's
 * started, its exposure and gain moved until the picture is mid-grey, and the light is then how bright the picture is
 * against how long and how much it had to be amplified to get there. Then it's stopped again. The pictures are only
 * added up, here, every two seconds: none is kept, shown or sent anywhere.
 *
 * The sensor has no exposure control of its own, so that's done here. The light is given as a level in "stops" (each one
 * twice the light), only relative: what's dark and what's bright is measured on the board (README.md). */
#include "light.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "driver/isp.h"
#include "esp_cache.h"
#include "esp_cam_ctlr.h"
#include "esp_cam_ctlr_csi.h"
#include "esp_cam_sensor.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_ldo_regulator.h"
#include "esp_sccb_i2c.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "board.h"
#include "ov02c10.h"

#define EVERY_MS 2000                /* between measurements (the camera's on for a tenth of a second or so of it) */
#define TARGET 110                    /* the picture's mean brightness aimed at, of 255 */

static esp_cam_sensor_device_t *cam;
static esp_cam_ctlr_handle_t csi;
static isp_proc_handle_t isp;
static isp_ae_ctlr_t ae;
static uint16_t *frame; static size_t frame_len; static int W, H;
static volatile uint32_t frames;
static int exp_min, exp_max, exp_now, ngain, gain_now; static const uint32_t *gains;     /* (gains: x1000) */
static volatile float level = NAN; static volatile int last_mean, last_exp, last_gain; static volatile int64_t last_at;
static volatile int64_t asked_at;        /* the last light_level: measured only while it's being asked for */
#define WANTED() (asked_at && esp_timer_get_time() - asked_at < 180 * 1000000LL)
static volatile bool grid_wanted; static void grid(void);

static IRAM_ATTR bool new_buffer(esp_cam_ctlr_handle_t h, esp_cam_ctlr_trans_t *t, void *u) { t->buffer = frame; t->buflen = frame_len; return false; }
static IRAM_ATTR bool finished(esp_cam_ctlr_handle_t h, esp_cam_ctlr_trans_t *t, void *u) { frames++; return false; }

static void set_exposure(int e, int g)
{
    exp_now = e < exp_min ? exp_min : e > exp_max ? exp_max : e;
    gain_now = g < 0 ? 0 : g >= ngain ? ngain - 1 : g;
    uint32_t v = (uint32_t)exp_now;
    if (esp_cam_sensor_set_para_value(cam, ESP_CAM_SENSOR_EXPOSURE_VAL, &v, sizeof v) != ESP_OK) printf("light: the exposure (%d) wasn't set\n", exp_now);
    v = (uint32_t)gain_now;
    if (esp_cam_sensor_set_para_value(cam, ESP_CAM_SENSOR_GAIN, &v, sizeof v) != ESP_OK) printf("light: the gain (%d) wasn't set\n", gain_now);
}
static bool wait_frames(int n)
{
    const uint32_t f0 = frames;
    for (int i = 0; i < 100; i++) { if (frames - f0 >= (uint32_t)n) return true; vTaskDelay(pdMS_TO_TICKS(10)); }
    return false;
}
/* the picture's mean brightness, 0-255: the ISP's 25 windows (hardware), else the frame's own pixels (a sparse grid) */
static int mean(bool *from_isp)
{
    isp_ae_result_t r;
    if (ae && esp_isp_ae_controller_get_oneshot_statistics(ae, 200, &r) == ESP_OK) {
        int s = 0;
        for (int x = 0; x < ISP_AE_BLOCK_X_NUM; x++) for (int y = 0; y < ISP_AE_BLOCK_Y_NUM; y++) s += r.luminance[x][y];
        *from_isp = true;
        return s / (ISP_AE_BLOCK_X_NUM * ISP_AE_BLOCK_Y_NUM);
    }
    *from_isp = false;
    esp_cache_msync(frame, frame_len, ESP_CACHE_MSYNC_FLAG_DIR_M2C);
    uint32_t s = 0, n = 0;
    for (int y = 8; y < H; y += 16) for (int x = 8; x < W; x += 16) {
        const uint16_t p = frame[y * W + x];
        const uint32_t r = ((p >> 11) * 527 + 23) >> 6, g = (((p >> 5) & 63) * 259 + 33) >> 6, b = ((p & 31) * 527 + 23) >> 6;
        s += r + 2 * g + b; n += 4;                                 /* (0-255 each: r + 2g + b, over 4) */
    }
    return n ? (int)(s / n) : 0;
}

static void measure(void)
{
    int on = 1; esp_cam_sensor_ioctl(cam, ESP_CAM_SENSOR_IOC_S_STREAM, &on);
    int m = -1; bool isp_mean = false;
    for (int round = 0; round < 10; round++) {
        if (!wait_frames(3)) { printf("light: no pictures from the camera\n"); m = -1; break; }
        m = mean(&isp_mean);
        if ((m > TARGET * 6 / 10 && m < TARGET * 15 / 10) ||
            (m <= TARGET * 6 / 10 && exp_now == exp_max && gain_now == ngain - 1) || (m >= TARGET * 15 / 10 && exp_now == exp_min && gain_now == 0)) break;
        /* the amount of light let in, exposure x gain, scaled toward the target: exposure first (less noise), then gain */
        const double want = (double)exp_now * gains[gain_now] * TARGET / (m > 2 ? m : 2);
        int e = (int)fmin(exp_max, fmax(exp_min, want / 1000.0)), g = 0;
        while (g < ngain - 1 && (double)e * gains[g] < want) g++;
        set_exposure(e, g);
    }
    if (grid_wanted) { grid_wanted = false; bool f; printf("light: mean %d at exposure %d, gain %.2fx\n", m, exp_now, gains[gain_now] / 1000.0); isp_ae_ctlr_t a = ae; ae = NULL; printf("light: the frame's own mean %d\n", mean(&f)); ae = a; grid(); }
    on = 0; esp_cam_sensor_ioctl(cam, ESP_CAM_SENSOR_IOC_S_STREAM, &on);
    if (m < 0) return;
    /* light ~ brightness / (exposure x gain): in stops, 0 being mid-grey at the longest exposure and the most gain */
    const float l = log2f((m > 1 ? m : 1) / (float)TARGET) - log2f((float)exp_now * gains[gain_now] / ((float)exp_max * gains[ngain - 1]));
    /* (smoothed, but a light switched on or off is taken at once: the room's dark as soon as it is) */
    level = isnan(level) || fabsf(l - level) > 1.0f ? l : level + (l - level) * 0.5f;
    last_mean = m; last_exp = exp_now; last_gain = gain_now; last_at = esp_timer_get_time();
    static bool said;
    if (!said) { said = true; printf("light: the camera works (%s's measurement): %.1f stops\n", isp_mean ? "the ISP" : "the frame", l); }
}

static bool start(void)
{
    esp_ldo_channel_handle_t phy;                                     /* (the MIPI PHYs' supply: the display has it on already) */
    const esp_ldo_channel_config_t ldo = { .chan_id = 3, .voltage_mv = 2500 };
    if (esp_ldo_acquire_channel(&ldo, &phy) != ESP_OK) printf("light: (the MIPI supply wasn't given)\n");
    esp_sccb_io_handle_t sccb;
    const sccb_i2c_config_t sc = { .scl_speed_hz = 400000, .device_address = OV02C10_SCCB_ADDR, .dev_addr_length = I2C_ADDR_BIT_LEN_7 };
    if (sccb_new_i2c_io(board_i2c, &sc, &sccb) != ESP_OK) return false;
    esp_cam_sensor_config_t c = { .sccb_handle = sccb, .reset_pin = -1, .pwdn_pin = -1, .xclk_pin = -1, .sensor_port = ESP_CAM_SENSOR_MIPI_CSI };
    if (!(cam = ov02c10_detect(&c))) { printf("light: no camera (OV02C10) answers\n"); esp_sccb_del_i2c_io(sccb); return false; }
    esp_cam_sensor_format_array_t fa = { 0 };
    esp_cam_sensor_query_format(cam, &fa);
    if (!fa.count || esp_cam_sensor_set_format(cam, &fa.format_array[0]) != ESP_OK) { printf("light: the camera's mode wasn't set\n"); return false; }
    const esp_cam_sensor_format_t *f = &fa.format_array[0];
    W = f->width; H = f->height;
    esp_cam_sensor_param_desc_t d = { .id = ESP_CAM_SENSOR_EXPOSURE_VAL };
    if (esp_cam_sensor_query_para_desc(cam, &d) != ESP_OK) return false;
    exp_min = d.number.minimum; exp_max = d.number.maximum;
    d = (esp_cam_sensor_param_desc_t){ .id = ESP_CAM_SENSOR_GAIN };
    if (esp_cam_sensor_query_para_desc(cam, &d) != ESP_OK || !d.enumeration.count) return false;
    ngain = d.enumeration.count; gains = d.enumeration.elements;

    frame_len = (size_t)W * H * 2;
    frame = heap_caps_aligned_calloc(64, 1, frame_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA);
    if (!frame) { printf("light: no memory for a picture\n"); return false; }
    const esp_cam_ctlr_csi_config_t cc = { .ctlr_id = 0, .clk_src = MIPI_CSI_PHY_CLK_SRC_DEFAULT, .h_res = W, .v_res = H,
        .lane_bit_rate_mbps = f->mipi_info.mipi_clk / 1000000, .input_data_color_type = CAM_CTLR_COLOR_RGB565,      /* (on a v3 chip what it takes is the ISP's output) */
       
        .output_data_color_type = CAM_CTLR_COLOR_RGB565, .data_lane_num = f->mipi_info.lane_num ? f->mipi_info.lane_num : 1,
        .byte_swap_en = false, .queue_items = 1 };
    if (esp_cam_new_csi_ctlr(&cc, &csi) != ESP_OK) { printf("light: the camera's interface wasn't set up\n"); return false; }
    const esp_cam_ctlr_evt_cbs_t cb = { .on_get_new_trans = new_buffer, .on_trans_finished = finished };
    esp_cam_ctlr_register_event_callbacks(csi, &cb, NULL);
    if (esp_cam_ctlr_enable(csi) != ESP_OK) return false;
    const esp_isp_processor_cfg_t ic = { .clk_hz = 80 * 1000 * 1000, .input_data_source = ISP_INPUT_DATA_SOURCE_CSI,
        .input_data_color_type = ISP_COLOR_RAW10, .output_data_color_type = ISP_COLOR_RGB565, .h_res = W, .v_res = H,
        .has_line_start_packet = f->mipi_info.line_sync_en, .has_line_end_packet = f->mipi_info.line_sync_en,
        .bayer_order = COLOR_RAW_ELEMENT_ORDER_GBRG };
    if (esp_isp_new_processor(&ic, &isp) != ESP_OK || esp_isp_enable(isp) != ESP_OK) { printf("light: the ISP wasn't set up\n"); return false; }
    const esp_isp_ae_config_t ac = { .sample_point = ISP_AE_SAMPLE_POINT_0, .window = { .top_left = { 0, 0 }, .btm_right = { W - 1, H - 1 } } };
    if (esp_isp_new_ae_controller(isp, &ac, &ae) != ESP_OK || esp_isp_ae_controller_enable(ae) != ESP_OK) { printf("light: (no ISP measurement: the frame's own)\n"); ae = NULL; }
    /* The receiver is started once and left so: only the sensor's stream is turned on and off. (Stopped and started each
       time, now and then a picture's DMA went on after the stop, and the start set it up again while it ran: its pictures
       written over the heap, then "MSPI PSRAM error" or a store fault in malloc. With no stream it only waits.) */
    if (esp_cam_ctlr_start(csi) != ESP_OK) { printf("light: the camera's interface didn't start\n"); return false; }
    set_exposure(exp_max / 2, 0);
    printf("light: camera %dx%d, exposure %d-%d lines, %d gains to %.1fx\n", W, H, exp_min, exp_max, ngain, gains[ngain - 1] / 1000.0);
    return true;
}

/* (on core 0: the DMA's interrupt is the display's too, and a shared one is only added on the core that has it) */
static void task(void *arg)
{
    if (!start()) { printf("light: given up on: the brightness goes by the clock\n"); level = NAN; vTaskDelete(NULL); }
    for (;;) {
        if (WANTED()) measure();
        else level = NAN;                                            /* (an old one isn't used later) */
        vTaskDelay(pdMS_TO_TICKS(WANTED() ? EVERY_MS : 200));         /* (not asked: soon after it is) */
    }
}

float light_level(void)
{
    static bool started;
    asked_at = esp_timer_get_time();
    if (!started) started = xTaskCreatePinnedToCore(task, "light", 6 * 1024, NULL, 1, NULL, 0) == pdPASS;
    return level;
}
static void grid(void)                    /* 16 x 9 averages of the last picture, 0-255: to see it responds (never sent on) */
{
    esp_cache_msync(frame, frame_len, ESP_CACHE_MSYNC_FLAG_DIR_M2C);
    for (int gy = 0; gy < 9; gy++) {
        printf("light:");
        for (int gx = 0; gx < 16; gx++) {
            uint32_t s = 0, n = 0;
            for (int y = gy * H / 9; y < (gy + 1) * H / 9; y += 8) for (int x = gx * W / 16; x < (gx + 1) * W / 16; x += 8) {
                const uint16_t p = frame[y * W + x];
                s += (((p >> 11) * 527 + 23) >> 6) + 2 * ((((p >> 5) & 63) * 259 + 33) >> 6) + (((p & 31) * 527 + 23) >> 6); n += 4;
            }
            printf(" %3u", (unsigned)(n ? s / n : 0));
        }
        printf("\n");
    }
}
void light_grid(void) { grid_wanted = true; }
void light_report(void)
{
    if (isnan(level)) { printf("light: no measurement%s\n", WANTED() ? " yet" : ": nothing asks for it (Settings > Device settings > Display: by the room)"); return; }
    printf("light: %.1f stops (the last: mean %d at exposure %d of %d, gain %.2fx; %.0f s ago)\n", level, last_mean, last_exp, exp_max,
           gains[last_gain] / 1000.0, (esp_timer_get_time() - last_at) / 1e6);
}
