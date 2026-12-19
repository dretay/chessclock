/* kp_http_get (kit/kit_port.h), and http_stream (release.h), for what's too big to hold: pages over HTTPS, the certificate checked against ESP-IDF's set. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "kit_port.h"
#include "release.h"
#include "wifi.h"

#define MOST (4 << 20)
typedef struct { char *p; size_t n, cap; } body_t;

typedef struct { http_got got; void *to; bool stopped; } stream_t;
static esp_err_t on_http(esp_http_client_event_t *e)
{
    stream_t *s = e->user_data;
    if (e->event_id != HTTP_EVENT_ON_DATA || s->stopped || esp_http_client_get_status_code(e->client) != 200) return ESP_OK;   /* (not a redirect's) */
    if (s->got(s->to, e->data, (size_t)e->data_len)) return ESP_OK;
    s->stopped = true;
    esp_http_client_cancel_request(e->client);
    return ESP_FAIL;
}
bool http_stream(const char *url, const char *user_agent, http_got got, void *to, char *err, int err_size)
{
    stream_t s = { got, to, false };
    if (!wifi_online()) { snprintf(err, (size_t)err_size, "no network"); return false; }
    /* (GitHub sends downloads on to an address of a kilobyte or more: room for it, both ways) */
    const esp_http_client_config_t c = { .url = url, .user_agent = user_agent, .timeout_ms = 20000, .crt_bundle_attach = esp_crt_bundle_attach,
                                         .event_handler = on_http, .user_data = &s, .buffer_size = 4096, .buffer_size_tx = 4096, .max_redirection_count = 5 };
    esp_http_client_handle_t h = esp_http_client_init(&c);
    const esp_err_t e = h ? esp_http_client_perform(h) : ESP_ERR_NO_MEM;
    const int status = h ? esp_http_client_get_status_code(h) : 0;
    const bool whole = h && (esp_http_client_is_chunked_response(h) || esp_http_client_is_complete_data_received(h));
    if (h) esp_http_client_cleanup(h);
    if (e == ESP_OK && status == 200 && whole && !s.stopped) return true;
    if (s.stopped) snprintf(err, (size_t)err_size, "too big"); else if (e != ESP_OK) snprintf(err, (size_t)err_size, "%s", esp_err_to_name(e));
    else if (status == 200) snprintf(err, (size_t)err_size, "cut short"); else snprintf(err, (size_t)err_size, "HTTP %d", status);
    return false;
}

static bool keep(void *to, const uint8_t *data, size_t n)
{
    body_t *b = to;
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 16384; while (cap < b->n + n + 1) cap *= 2;
        char *p = cap <= MOST ? realloc(b->p, cap) : NULL;
        if (!p) return false;
        b->p = p; b->cap = cap;
    }
    memcpy(b->p + b->n, data, n); b->n += n; b->p[b->n] = 0;
    return true;
}
char *kp_http_get(const char *url, const char *user_agent, size_t *len, char *err, int err_size)
{
    body_t b = { 0 };
    if (len) *len = 0;
    if (http_stream(url, user_agent, keep, &b, err, err_size) && b.p) { if (len) *len = b.n; return b.p; }
    free(b.p);
    return NULL;
}
