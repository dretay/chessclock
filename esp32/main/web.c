#include "web.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver/jpeg_encode.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "apps.h"
#include "display.h"
#include "frame.h"
#include "kit_port.h"
#include "port.h"
#include "remote.h"
#include "store.h"

extern const uint8_t page[] asm("_binary_index_html_start"), page_end[] asm("_binary_index_html_end");
#define ROOM (SCENE_W * SCENE_H)            /* for a JPEG: a byte a pixel is plenty */
#define STREAMS 2

/* ---- the screen as a JPEG: the chip's encoder */
static SemaphoreHandle_t lock; static jpeg_encoder_handle_t encoder; static uint16_t *raw; static uint8_t *jpg;
static uint32_t jpg_n, jpg_of = UINT32_MAX;
static bool encoder_up(void)
{
    static bool tried;
    if (tried) return encoder && raw && jpg;
    tried = true;
    const jpeg_encode_engine_cfg_t e = { .timeout_ms = 100 };
    const jpeg_encode_memory_alloc_cfg_t in = { .buffer_direction = JPEG_ENC_ALLOC_INPUT_BUFFER }, out = { .buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER };
    size_t n;
    if (jpeg_new_encoder_engine(&e, &encoder) != ESP_OK) encoder = NULL;
    raw = jpeg_alloc_encoder_mem(SCENE_W * SCENE_H * 2, &in, &n); jpg = jpeg_alloc_encoder_mem(ROOM, &out, &n);
    if (!encoder || !raw || !jpg) printf("web: no JPEG encoder\n");
    return encoder && raw && jpg;
}
/* the screen now, a copy to free(); which: its number */
static uint8_t *picture(size_t *n, uint32_t *which)
{
    uint8_t *b = NULL;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (encoder_up()) {
        const uint32_t now = display_pictures();
        if (now != jpg_of) {
            memcpy(raw, frame_shown(), SCENE_W * SCENE_H * 2);
            const jpeg_encode_cfg_t c = { .width = SCENE_W, .height = SCENE_H, .src_type = JPEG_ENCODE_IN_FORMAT_RGB565, .sub_sample = JPEG_DOWN_SAMPLING_YUV420, .image_quality = 85 };
            if (jpeg_encoder_process(encoder, &c, (const uint8_t *)raw, SCENE_W * SCENE_H * 2, jpg, ROOM, &jpg_n) == ESP_OK) jpg_of = now; else jpg_n = 0;
        }
        if (jpg_n && (b = malloc(jpg_n))) { memcpy(b, jpg, jpg_n); *n = jpg_n; *which = jpg_of; }
    }
    xSemaphoreGive(lock);
    return b;
}

/* ---- */
static esp_err_t get_page(httpd_req_t *r) { httpd_resp_set_type(r, "text/html; charset=utf-8"); return httpd_resp_send(r, (const char *)page, page_end - page); }
static esp_err_t get_status(httpd_req_t *r)
{
    char s[160]; snprintf(s, sizeof s, "{\"app\":\"%s\",\"version\":\"%s\",\"board\":\"esp32p4\"}\n", app->id, esp_app_get_description()->version);
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, s);
}
static esp_err_t get_picture(httpd_req_t *r)
{
    char q[12] = "", which[12]; uint32_t w; size_t n;
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    if (httpd_req_get_url_query_str(r, q, sizeof q) == ESP_OK && strtoul(q, NULL, 10) == display_pictures()) { httpd_resp_set_status(r, "204 No Content"); return httpd_resp_send(r, NULL, 0); }
    uint8_t *b = picture(&n, &w);
    if (!b) return httpd_resp_send_500(r);
    snprintf(which, sizeof which, "%u", (unsigned)w);
    httpd_resp_set_hdr(r, "Picture", which); httpd_resp_set_type(r, "image/jpeg");
    const esp_err_t e = httpd_resp_send(r, (const char *)b, (ssize_t)n);
    free(b);
    return e;
}

static SemaphoreHandle_t streams;
static void stream(void *arg)
{
    httpd_req_t *r = arg; char head[96]; uint32_t last = 0; double sent = -9;
    esp_err_t e = httpd_resp_set_type(r, "multipart/x-mixed-replace; boundary=frame");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    e = httpd_resp_send_chunk(r, "--frame\r\n", 9);
    while (e == ESP_OK) {
        /* (the same again every few seconds: how it's found that no one's there) */
        if (display_pictures() == last && kp_mono() - sent < 4) { vTaskDelay(pdMS_TO_TICKS(30)); continue; }
        size_t n; uint8_t *b = picture(&n, &last);
        if (!b) break;
        sent = kp_mono();
        const int h = snprintf(head, sizeof head, "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", (unsigned)n);
        if ((e = httpd_resp_send_chunk(r, head, h)) == ESP_OK && (e = httpd_resp_send_chunk(r, (const char *)b, (ssize_t)n)) == ESP_OK) e = httpd_resp_send_chunk(r, "\r\n--frame\r\n", 11);
        free(b);
        vTaskDelay(pdMS_TO_TICKS(60));                 /* (15 a second at most) */
    }
    httpd_resp_send_chunk(r, NULL, 0);
    httpd_req_async_handler_complete(r);
    xSemaphoreGive(streams);
    vTaskDelete(NULL);
}
static esp_err_t get_stream(httpd_req_t *r)
{
    httpd_req_t *own;
    if (!xSemaphoreTake(streams, 0)) { httpd_resp_set_status(r, "503 Busy"); return httpd_resp_sendstr(r, "enough are watching\n"); }
    if (httpd_req_async_handler_begin(r, &own) != ESP_OK) { xSemaphoreGive(streams); return ESP_FAIL; }
    if (xTaskCreatePinnedToCore(stream, "stream", 4096, own, 3, NULL, 1) != pdPASS) { httpd_req_async_handler_complete(own); xSemaphoreGive(streams); return ESP_FAIL; }
    return ESP_OK;
}

/* what was posted, with a 0 after it, if it says it's TYPE; to free(). NULL: answered already */
static char *posted(httpd_req_t *r, const char *type)
{
    char t[48] = "";
    httpd_req_get_hdr_value_str(r, "Content-Type", t, sizeof t);
    char *b = !strcmp(t, type) && r->content_len > 0 && r->content_len <= 4096 ? malloc(r->content_len + 1) : NULL;
    size_t n = 0;
    while (b && n < r->content_len) {
        const int k = httpd_req_recv(r, b + n, r->content_len - n);
        if (k <= 0) { free(b); b = NULL; } else n += (size_t)k;
    }
    if (b) b[n] = 0; else httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "refused");
    return b;
}
static esp_err_t post_touch(httpd_req_t *r)
{
    char *b = posted(r, "application/x-remote-touch");
    if (!b) return ESP_OK;
    const bool ok = remote_lines(b, kp_mono());
    free(b);
    return httpd_resp_sendstr(r, ok ? "ok\n" : "refused\n");
}
static esp_err_t post_live(httpd_req_t *r)
{
    char *b = posted(r, "application/x-remote-live");
    if (!b) return ESP_OK;
    live_set(b, strlen(b), kp_utc());
    free(b);
    return httpd_resp_sendstr(r, "ok\n");
}
static esp_err_t post_app(httpd_req_t *r)
{
    char *b = posted(r, "application/x-remote-app");
    if (!b) return ESP_OK;
    const bool here = port_app_wanted(b);
    free(b);
    return here ? httpd_resp_sendstr(r, "ok\n") : httpd_resp_send_err(r, HTTPD_404_NOT_FOUND, "no such app here");
}

void web_begin(void)
{
    char s[4] = "";
    if (store_load("../web", s, 3) == 3 && !strcmp(s, "off")) { printf("web: off (the command `web on`)\n"); return; }
    lock = xSemaphoreCreateMutex(); streams = xSemaphoreCreateCounting(STREAMS, STREAMS);
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.stack_size = 6 * 1024; c.max_open_sockets = 6; c.lru_purge_enable = true; c.core_id = 1; c.task_priority = 4;
    httpd_handle_t h;
    if (httpd_start(&h, &c) != ESP_OK) { printf("web: it didn't start\n"); return; }
    const httpd_uri_t U[] = { { "/", HTTP_GET, get_page, NULL }, { "/cgi-bin/screen", HTTP_GET, get_stream, NULL }, { "/screen.jpg", HTTP_GET, get_picture, NULL },
                              { "/status", HTTP_GET, get_status, NULL }, { "/cgi-bin/touch", HTTP_POST, post_touch, NULL }, { "/live", HTTP_POST, post_live, NULL }, { "/app", HTTP_POST, post_app, NULL } };
    for (size_t i = 0; i < sizeof U / sizeof U[0]; i++) httpd_register_uri_handler(h, &U[i]);
}
