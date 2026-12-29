#include "update.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "assets.h"
#include "apps.h"
#include "assets_id.h"
#include "kit_port.h"
#include "port.h"
#include "release.h"
#include "store.h"
#include "wifi.h"

#if CONFIG_ESP32P4_SELECTS_REV_LESS_V3
#define BOARD "esp32p4-v1"
#else
#define BOARD "esp32p4-v3"
#endif
#define CATALOG "https://github.com/dretay/chessclock/releases/download/catalog/catalog.json"
#define TRYING "../trying"                        /* NVS: the version just installed, until it's known how it went */
#define SKIP "../skip"                            /* one that didn't work */

extern const char keys[] asm("_binary_trusted_keys_start");
const char *release_keys(void) { return keys; }

static SemaphoreHandle_t lock; static TaskHandle_t task;
static upd_status_t st; static release_t found;
static char catalog[300];
static volatile bool automatic, want_check, want_install, unfinished, pending;

static void set(int state, const char *why)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    st.state = state; st.percent = 0;
    if (why) snprintf(st.why, sizeof st.why, "%s", why);
    xSemaphoreGive(lock);
}
static void percent(int p) { st.percent = p; vTaskDelay(1); }
void update_status(upd_status_t *s) { xSemaphoreTake(lock, portMAX_DELAY); *s = st; xSemaphoreGive(lock); }
void update_check(void) { want_check = true; if (task) xTaskNotifyGive(task); }
void update_install(void) { want_install = true; if (task) xTaskNotifyGive(task); }
void update_auto(bool on) { automatic = on; }
bool update_is_auto(void) { return automatic; }
bool update_unfinished(void) { return unfinished; }
void update_restarting(void) { if (pending) store_save(TRYING, NULL, 0); }

/* ---- flash (release.h) */
static const esp_partition_t *slot, *pics; static esp_ota_handle_t ota;
bool slot_begin(size_t size)
{
    slot = esp_ota_get_next_update_partition(NULL);
    return slot && size <= slot->size && esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &ota) == ESP_OK;
}
bool slot_write(const void *data, size_t n) { return esp_ota_write(ota, data, n) == ESP_OK; }
bool slot_end(void) { return esp_ota_end(ota) == ESP_OK && esp_ota_set_boot_partition(slot) == ESP_OK; }
void slot_abort(void) { esp_ota_abort(ota); }
size_t pics_room(void) { return pics ? pics->size : 0; }
bool pics_write(size_t at, const void *data, size_t n) { return esp_partition_erase_range(pics, at, n) == ESP_OK && esp_partition_write(pics, at, data, n) == ESP_OK; }

/* ---- */
static bool recall(const char *name, char *out, int cap)
{
    const int n = store_load(name, out, cap - 1);
    out[n > 0 ? n : 0] = 0;
    return n > 0;
}
static bool look(void)                            /* is there a newer one? */
{
    char err[100] = "";
    set(UPD_CHECKING, NULL);
    release_t r;
    if (!wifi_online()) { set(UPD_FAILED, "It needs WiFi"); return false; }
    if (!release_find(catalog, BOARD, &r, err, sizeof err)) { printf("update: %s\n", err); set(UPD_FAILED, err); return false; }
    const bool newer = release_compare(r.version, st.version) > 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    found = r; snprintf(st.next, sizeof st.next, "%s", r.version);
    xSemaphoreGive(lock);
    set(newer ? UPD_THERE : UPD_NEWEST, NULL);
    printf("update: %s here, %s in the catalog\n", st.version, r.version);
    return newer;
}
static void install(void)
{
    char err[100] = "";
    set(UPD_LOADING, NULL);
    printf("update: installing %s\n", found.version);
    /* (noted before the slot's changed: without it, it means nothing. Its pictures: it fetches its own, as for another app) */
    if (!store_save(TRYING, found.version, (int)strlen(found.version))) snprintf(err, sizeof err, "couldn't save what's being done");
    else if (release_install(&found, BOARD, percent, err, sizeof err)) {
        set(UPD_RESTARTS, NULL);
        printf("update: the board restarts, into %s\n", found.version);
        vTaskDelay(pdMS_TO_TICKS(1500));
        esp_restart();
    }
    store_save(TRYING, NULL, 0);
    printf("update: %s\n", err);
    set(UPD_FAILED, err);
}

/* a new firmware's first start: kept, or the last one back */
static void settle(void)
{
    set(UPD_TRYING, NULL);
    printf("update: %s is being tried\n", st.version);
    for (;;) {
        char err[100]; release_t r;
        const double t = kp_mono();
        if (t > 60 && wifi_online() && release_find(catalog, BOARD, &r, err, sizeof err)) break;
        if (t > 600) {
            printf("update: it hasn't reached the catalog: the last one is back\n");
            esp_ota_mark_app_invalid_rollback_and_reboot();
            break;                                /* (there's no last one) */
        }
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
    esp_ota_mark_app_valid_cancel_rollback();
    pending = false;
    store_save(TRYING, NULL, 0); store_save(SKIP, NULL, 0);
    printf("update: %s works: kept\n", st.version);
    set(UPD_IDLE, NULL);
}
/* ---- the pictures: only the chosen app's are on the board (tools/make_assets.py: one pack each, with every app's icon) */
static int pack_of(const char *id) { for (size_t i = 0; i < sizeof PACKS / sizeof *PACKS; i++) if (!strcmp(PACKS[i].app, id)) return (int)i; return -1; }
static const char *installed(void)        /* whose pictures are in flash: an app's, "*" every app's, NULL none of this build's */
{
    char have[65]; assets_id(have);
    if (!strcmp(have, ASSETS_ID)) return "*";
    for (size_t i = 0; i < sizeof PACKS / sizeof *PACKS; i++) if (!strcmp(have, PACKS[i].id)) return PACKS[i].app;
    return NULL;
}
const char *update_installed(void) { const char *a = installed(); return a && strcmp(a, "*") ? a : NULL; }
/* where they are: PACKS_URL (device.conf: a folder, as tools/serve_pictures.sh's), else the catalog's entry for them; they're
   checked against the id this firmware has for them, so they can come from anywhere */
static bool pack_url(int k, char *url, int cap, char *err, int err_size)
{
    static kconf c; k_conf_read(&c, "../device.conf");
    const char *base = k_conf_get(&c, "PACKS_URL", "");
    long long size;
    if (!*base) return release_pack(catalog, PACKS[k].id, url, cap, &size, err, err_size);
    snprintf(url, (size_t)cap, "%s%spictures-esp32p4-%s-%.12s.bin", base, base[strlen(base) - 1] == '/' ? "" : "/", PACKS[k].app, PACKS[k].id);
    return true;
}
static void fetch_pictures(void)
{
    char url[400], err[100];
    const int k = pack_of(app->id);
    if (k < 0) { unfinished = false; return; }
    printf("update: %s's pictures aren't here: fetching them (%ld KB)\n", app->id, PACKS[k].size / 1024);
    for (;;) {
        set(UPD_PICTURES, st.why);
        const bool online = wifi_online();
        snprintf(err, sizeof err, "%s", online ? "Finding the pictures" : "Connecting to WiFi");
        if (online) set(UPD_PICTURES, err);
        if (online && pack_url(k, url, sizeof url, err, sizeof err) && release_pictures(PACKS[k].id, url, PACKS[k].size, percent, err, sizeof err)) break;
        static char said[100];
        if (strcmp(said, err)) printf("update: the pictures: %s\n", strcpy(said, err));      /* (each reason once) */
        xSemaphoreTake(lock, portMAX_DELAY); snprintf(st.why, sizeof st.why, "%s", err); xSemaphoreGive(lock);
        vTaskDelay(pdMS_TO_TICKS(wifi_online() ? 20000 : 2000));
    }
    printf("update: %s's pictures are there: the board restarts\n", app->id);
    vTaskDelay(pdMS_TO_TICKS(200));
    esp_restart();
}
static void run(void *arg)
{
    (void)arg;
    if (pending) settle();
    if (unfinished) fetch_pictures();
    const int minute = 120 + (int)(esp_random() % 180);        /* (2:00 to 5:00: not every frame at once) */
    double last = kp_utc();                                    /* (a check that was missed: within two days all the same) */
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20000));
        if (want_check) { want_check = false; look(); }
        if (want_install) { want_install = false; if (st.state == UPD_THERE) install(); }
        ktm k; const double now = kp_utc(); k_local(now, &k);
        const int m = k.hour * 60 + k.min;
        if (last > now) last = now;                            /* (the clock was set back) */
        if (!automatic || !wifi_online() || port_idle() < 600 || !((m >= minute && m < minute + 30 && now - last > 7200) || now - last > 2 * 86400)) continue;
        last = now;
        char skip[33];
        if (look() && !(recall(SKIP, skip, sizeof skip) && !strcmp(skip, found.version))) install();
    }
}

void update_begin(bool on, const char *url)
{
    lock = xSemaphoreCreateMutex();
    automatic = on; snprintf(catalog, sizeof catalog, "%s", url && *url ? url : CATALOG);
    snprintf(st.version, sizeof st.version, "%s", esp_app_get_description()->version);
    pics = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "assets");
    esp_ota_img_states_t s;
    pending = esp_ota_get_state_partition(esp_ota_get_running_partition(), &s) == ESP_OK && s == ESP_OTA_IMG_PENDING_VERIFY;
    char was[33];
    if (recall(TRYING, was, sizeof was) && !pending) {
        if (strcmp(was, st.version)) { printf("update: %s didn't work: it won't be tried again by itself\n", was); store_save(SKIP, was, (int)strlen(was)); }
        store_save(TRYING, NULL, 0);
    }
    const char *in = installed(); char have[65]; assets_id(have);
    const int k = pack_of(app->id);
    /* (by id: apps with no pictures of their own have the same pictures, the icons) */
    unfinished = !in || (strcmp(in, "*") && k >= 0 && strcmp(have, PACKS[k].id));
    printf("update: firmware %s (%s); the pictures in flash: %s\n", st.version, BOARD, !in ? "none of this build's" : !strcmp(in, "*") ? "every app's" : in);
    /* (in internal RAM: it writes to flash) */
    xTaskCreatePinnedToCore(run, "update", 14 * 1024, NULL, 2, &task, 1);
}
