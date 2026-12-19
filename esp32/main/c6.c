#include "c6.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_hosted_ota.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "wifi.h"

#define CHIP_C6 13                                /* (esp_chip_id_t: ESP_CHIP_ID_ESP32C6) */
static size_t image_size(const esp_partition_t *p)           /* of an ESP32-C6 image there; 0: there's none */
{
    uint8_t h[24];
    if (esp_partition_read(p, 0, h, sizeof h) != ESP_OK || h[0] != 0xE9 || h[1] == 0 || h[1] > 16 || (h[12] | h[13] << 8) != CHIP_C6) return 0;
    size_t at = sizeof h;
    for (int i = 0; i < h[1]; i++) {
        uint32_t s[2];                            /* its address, its length */
        if (at + 8 > p->size || esp_partition_read(p, at, s, 8) != ESP_OK || s[1] > p->size - at - 8) return 0;
        at += 8 + s[1];
    }
    at = (at + 16) & ~(size_t)15;                 /* (the checksum is the last byte of 16) */
    if (h[23]) at += 32;                          /* (its SHA-256) */
    return at <= p->size ? at : 0;
}
static void run(void *arg)
{
    (void)arg;
    const esp_partition_t *p = esp_ota_get_next_update_partition(NULL);
    const size_t n = p ? image_size(p) : 0;
    uint8_t *b = malloc(1400);
    if (!n || !b) printf("c6: there's no firmware for it in flash: tools/build_c6.sh, then tools/flash.sh --c6\n");
    else if (wifi_status(NULL, NULL) == WIFI_STARTING || wifi_status(NULL, NULL) == WIFI_BROKEN) printf("c6: it doesn't answer, so it can't be updated\n");
    else {
        printf("c6: sending it %u KB: don't turn the board off\n", (unsigned)(n / 1024));
        esp_err_t e = esp_hosted_slave_ota_begin();
        int shown = -1;
        for (size_t at = 0; e == ESP_OK && at < n;) {
            const size_t k = n - at < 1400 ? n - at : 1400;
            e = esp_partition_read(p, at, b, k);
            if (e == ESP_OK) e = esp_hosted_slave_ota_write(b, k);
            at += k;
            const int pc = (int)(at * 10 / n);
            if (pc != shown) printf("c6: %d%%\n", (shown = pc) * 10);
        }
        if (e == ESP_OK) e = esp_hosted_slave_ota_end();
        if (e != ESP_OK) printf("c6: it didn't take it (%s): it still has the firmware it had\n", esp_err_to_name(e));
        else {
            /* (firmware before 2.6 starts the new one by itself, and doesn't know this) */
            if (esp_hosted_slave_ota_activate() != ESP_OK) printf("c6: (it wasn't told to change over: an older one does by itself)\n");
            printf("c6: done: the board restarts\n");
            vTaskDelay(pdMS_TO_TICKS(3000));
            esp_restart();
        }
    }
    free(b);
    vTaskDelete(NULL);
}
void c6_update(void) { xTaskCreatePinnedToCore(run, "c6", 5 * 1024, NULL, 3, NULL, 1); }
