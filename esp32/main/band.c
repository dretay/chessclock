/* Bluetooth here is six commands to the C6's controller (Bluetooth Core, vol. 4 part E), over ESP-Hosted's raw pipe: an
 * advertisement needs no Bluetooth stack. It's started by the first cue. */
#include "band.h"
#include <stdio.h>
#include <string.h>
#include "esp_hosted_bt_host_stack.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "wifi.h"

typedef struct { char cue[20], slot[12]; } ask_t;                    /* slot: "", a show's, "preview"; cue "": stop a preview */
static QueueHandle_t asks; static SemaphoreHandle_t answered;
static esp_hosted_bt_hci_tx_fn_t send;
static volatile uint16_t waiting; static volatile int result;

static void on_hci(const uint8_t *f, uint16_t n, void *ctx)
{
    (void)ctx;
    uint16_t op; int status;
    if (n >= 7 && f[0] == 4 && f[1] == 0x0E) { op = (uint16_t)(f[4] | f[5] << 8); status = f[6]; }            /* command complete */
    else if (n >= 7 && f[0] == 4 && f[1] == 0x0F) { op = (uint16_t)(f[5] | f[6] << 8); status = f[3]; }       /* command status */
    else return;
    if (op == waiting) { result = status; waiting = 0; xSemaphoreGive(answered); }
}
static bool hci(uint16_t op, const void *params, uint8_t n)
{
    uint8_t f[40] = { 1, (uint8_t)op, (uint8_t)(op >> 8), n };
    if (n) memcpy(f + 4, params, n);
    xSemaphoreTake(answered, 0);
    result = -1; waiting = op;
    if (send(f, (uint16_t)(n + 4)) == 0) xSemaphoreTake(answered, pdMS_TO_TICKS(2000));
    if (result) printf("MagicBand+: Bluetooth command %04x: %s %d\n", op, result < 0 ? "no answer" : "refused,", result);
    return result == 0;
}
static bool ready(void)
{
    static int state;                                                /* 1: it works; -1: it doesn't */
    if (state) return state > 0;
    const int w = wifi_status(NULL, NULL);
    if (w == WIFI_STARTING || w == WIFI_BROKEN) return false;        /* (the C6 isn't up: perhaps by the next cue) */
    esp_hosted_bt_host_stack_cfg_t c = ESP_HOSTED_BT_HOST_STACK_CONFIG_CUSTOM(on_hci, NULL);
    const bool up = esp_hosted_bt_host_stack_setup(&c) == ESP_OK && (send = c.custom.tx) && hci(0x0C03, NULL, 0);
    state = up ? 1 : -1;
    printf("MagicBand+: Bluetooth %s\n", up ? "is ready" : "doesn't work: is the C6's firmware too old? (README.md, the C6's firmware)");
    return up;
}
static bool air(const char *cue, bool preview)
{
    uint8_t d[32] = { 0 };
    const uint8_t off = 0, on = 1;
    /* 20 to 40 ms apart; nobody can connect; the public address; all three channels */
    static const uint8_t PARAMS[15] = { 0x20, 0, 0x40, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 7, 0 };
    d[0] = (uint8_t)band_advertisement(cue, preview, d + 1);
    if (!d[0]) { printf("MagicBand+: no cue %s\n", cue); return false; }
    return hci(0x200A, &off, 1) && hci(0x2006, PARAMS, sizeof PARAMS) && hci(0x2008, d, sizeof d) && hci(0x200A, &on, 1);
}
static void quiet(void) { const uint8_t off = 0; hci(0x200A, &off, 1); }

static void run(void *arg)
{
    (void)arg;
    ask_t now = { "", "" }; int left = 0; bool on = false;           /* left: the bursts to come */
    TickType_t until = 0;
    for (;;) {
        ask_t a;
        const TickType_t t = xTaskGetTickCount();
        const bool busy = on || left;
        if (xQueueReceive(asks, &a, !busy ? portMAX_DELAY : (int32_t)(until - t) > 0 ? until - t : 0)) {
            const bool preview = !strcmp(a.slot, "preview");
            if (!a.cue[0] && strcmp(now.slot, "preview")) continue;                 /* (a preview's to stop, and there's none) */
            if (a.cue[0] && !a.slot[0] && (on || left)) continue;                   /* (a burst's, and something's going) */
            if (on) quiet();
            on = false; left = 0; now = a;
            if (!a.cue[0] || !ready()) { now.slot[0] = 0; continue; }
            /* (as magicband.py: a show's cue for as long as its part lasts; a preview 2 s; else three bursts of 3 s) */
            const char *part = a.slot[0] ? a.slot : a.cue;
            const double secs = preview ? 2 : !strcmp(part, "opening") ? 34 : !strcmp(part, "finale") ? 20 : 3;
            left = secs == 3 ? 2 : 0;
            on = air(a.cue, preview);
            if (!on) left = 0;
            else printf("MagicBand+: %s, %s\n", a.cue, a.slot[0] ? a.slot : "a burst");
            until = xTaskGetTickCount() + pdMS_TO_TICKS((uint32_t)(secs * 1000));
        } else if (on) {
            quiet(); on = false;
            until = xTaskGetTickCount() + pdMS_TO_TICKS(250);
        } else if (left) {
            left--; on = air(now.cue, false);
            if (!on) left = 0;
            until = xTaskGetTickCount() + pdMS_TO_TICKS(3000);
        }
        if (!on && !left) now.slot[0] = 0;
    }
}
static void ask(const char *cue, const char *slot)
{
    if (!asks) {                                                     /* (only ever from the app's task) */
        asks = xQueueCreate(8, sizeof(ask_t)); answered = xSemaphoreCreateBinary();
        xTaskCreatePinnedToCore(run, "band", 5 * 1024, NULL, 3, NULL, 1);
    }
    ask_t a; snprintf(a.cue, sizeof a.cue, "%s", cue ? cue : ""); snprintf(a.slot, sizeof a.slot, "%s", slot ? slot : "");
    xQueueSend(asks, &a, 0);
}
void band_cue(const char *cue, const char *slot) { ask(cue, slot); }
void band_preview(const char *cue) { if (cue && strcmp(cue, "off")) ask(cue, "preview"); else if (asks) ask("", "preview"); }
