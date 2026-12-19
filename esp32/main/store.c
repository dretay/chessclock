#include "store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nvs.h"
#include "nvs_flash.h"
#include "apps.h"

void store_init(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        printf("store: unreadable (%s): started again, empty\n", esp_err_to_name(e));
        nvs_flash_erase(); e = nvs_flash_init();
    }
    if (e != ESP_OK) printf("store: %s: nothing will be saved\n", esp_err_to_name(e));
}
/* NVS's names are 15 characters at most: the app's id is its namespace (a longer name's end is used) */
static esp_err_t open_for(const char *name, nvs_open_mode_t mode, nvs_handle_t *h, const char **key)
{
    const bool shared = !strncmp(name, "../", 3);
    *key = shared ? name + 3 : name;
    const size_t n = strlen(*key);
    if (n > 15) *key += n - 15;
    return nvs_open(shared || !app ? "system" : app->id, mode, h);
}

int store_load(const char *name, void *buf, int max)
{
    nvs_handle_t h; const char *key; size_t n = 0; int got = -1;
    if (max < 0 || open_for(name, NVS_READONLY, &h, &key) != ESP_OK) return -1;
    if (nvs_get_blob(h, key, NULL, &n) == ESP_OK && n) {
        if (n <= (size_t)max) got = nvs_get_blob(h, key, buf, &n) == ESP_OK ? (int)n : -1;
        else {                                                /* (NVS reads a blob whole or not at all) */
            char *all = malloc(n);
            if (all && nvs_get_blob(h, key, all, &n) == ESP_OK) { memcpy(buf, all, (size_t)max); got = max; }
            free(all);
        }
    }
    nvs_close(h);
    return got;
}
bool store_save(const char *name, const void *buf, int len)
{
    nvs_handle_t h; const char *key;
    if (len < 0 || open_for(name, NVS_READWRITE, &h, &key) != ESP_OK) return false;
    esp_err_t e = len ? nvs_set_blob(h, key, buf, (size_t)len) : nvs_erase_key(h, key);      /* (no change: no write) */
    if (!len && e == ESP_ERR_NVS_NOT_FOUND) e = ESP_OK;
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    if (e != ESP_OK) printf("store: %s, %d bytes: couldn't save (%s)\n", name, len, esp_err_to_name(e));
    return e == ESP_OK;
}
