#include "wifi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_event.h"
#include "esp_hosted.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "port.h"
#include "store.h"
#include "web.h"

#define SAVED "../wifi"
typedef struct { char ssid[33], password[65]; } saved_t;

static SemaphoreHandle_t lock;                            /* for what's below, the pages' and the task's */
static saved_t want; static char address[16];
static wifi_net_t found[24]; static int nfound = -1;
static volatile int status = WIFI_STARTING;
static volatile bool synced, do_scan, do_join, do_leave, dropped; static volatile int refusals;
static TaskHandle_t task;

static void hold(void) { xSemaphoreTake(lock, portMAX_DELAY); }
static void let_go(void) { xSemaphoreGive(lock); }
static void wake(void) { if (task) xTaskNotifyGive(task); }

static void on_time(struct timeval *t) { (void)t; if (!synced) printf("wifi: the time is the network's\n"); synced = true; port_time_synced(); }
static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        hold(); snprintf(address, sizeof address, IPSTR, IP2STR(&e->ip_info.ip)); let_go();
        refusals = 0; status = WIFI_ON;
        printf("wifi: connected\n");
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *e = data;
        const bool refused = e->reason == WIFI_REASON_AUTH_FAIL || e->reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || e->reason == WIFI_REASON_HANDSHAKE_TIMEOUT;
        if (refused) refusals++;
        if (status != WIFI_OFF) { status = refusals >= 2 ? WIFI_REFUSED : WIFI_JOINING; printf("wifi: not connected (reason %d)\n", e->reason); }
        dropped = true; wake();
    }
}
static void join(void)
{
    wifi_config_t c = { 0 };
    hold(); const saved_t w = want; let_go();
    if (!w.ssid[0]) { status = WIFI_OFF; return; }
    memcpy(c.sta.ssid, w.ssid, strnlen(w.ssid, sizeof c.sta.ssid)); memcpy(c.sta.password, w.password, strnlen(w.password, sizeof c.sta.password));
    c.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH; c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN; c.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    if (status != WIFI_REFUSED) status = WIFI_JOINING;
    dropped = false;
    esp_err_t e = esp_wifi_set_config(WIFI_IF_STA, &c);
    if (e == ESP_OK) e = esp_wifi_connect();
    if (e != ESP_OK) { printf("wifi: couldn't join: %s\n", esp_err_to_name(e)); dropped = true; }
}
static int stronger(const void *a, const void *b) { return ((const wifi_ap_record_t *)b)->rssi - ((const wifi_ap_record_t *)a)->rssi; }
static void scan(void)
{
    uint16_t n = 40;
    if (status == WIFI_JOINING || status == WIFI_REFUSED) { esp_wifi_disconnect(); dropped = true; }    /* (no scan during a join; run() tries again) */
    wifi_ap_record_t *r = calloc(n, sizeof *r);
    esp_err_t e = r ? esp_wifi_scan_start(NULL, true) : ESP_ERR_NO_MEM;
    if (e == ESP_OK) e = esp_wifi_scan_get_ap_records(&n, r);
    if (e != ESP_OK) { printf("wifi: couldn't look round: %s\n", esp_err_to_name(e)); n = 0; }
    if (r) qsort(r, n, sizeof *r, stronger);
    hold();
    nfound = 0;
    for (int i = 0; i < n && nfound < (int)(sizeof found / sizeof found[0]); i++) {
        const char *ssid = (const char *)r[i].ssid; bool seen = !ssid[0];
        for (int k = 0; k < nfound; k++) if (!strcmp(found[k].ssid, ssid)) seen = true;
        if (seen) continue;
        const int d = r[i].rssi;
        wifi_net_t *f = &found[nfound++];
        snprintf(f->ssid, sizeof f->ssid, "%s", ssid); f->bars = d >= -55 ? 4 : d >= -65 ? 3 : d >= -75 ? 2 : d >= -85 ? 1 : 0; f->locked = r[i].authmode != WIFI_AUTH_OPEN;
    }
    let_go();
    free(r);
}
static bool bring_up(void)
{
    if (esp_hosted_init() || esp_hosted_connect_to_slave()) return false;
    esp_hosted_coprocessor_fwver_t v = { 0 };
    if (!esp_hosted_get_coprocessor_fwversion(&v)) printf("wifi: the C6's firmware is %u.%u.%u\n", (unsigned)v.major1, (unsigned)v.minor1, (unsigned)v.patch1);
    if (esp_netif_init() != ESP_OK) return false;
    esp_event_loop_create_default();
    esp_netif_set_hostname(esp_netif_create_default_wifi_sta(), "countdown-p4");   /* (what the router calls it) */
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&init) != ESP_OK) return false;
    esp_wifi_set_storage(WIFI_STORAGE_RAM);               /* (kept by store.c, not in the C6) */
    esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_event, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL, NULL);
    if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK) return false;
    esp_sntp_config_t s = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    s.sync_cb = on_time; s.start = true;
    esp_netif_sntp_init(&s);                              /* (it asks again every hour) */
    web_begin();
    return true;
}
static void run(void *arg)
{
    (void)arg;
    if (!bring_up()) {
        printf("wifi: the ESP32-C6 doesn't answer: no WiFi until the next start\n");
        status = WIFI_BROKEN; hold(); nfound = 0; let_go();
        vTaskDelete(NULL);
    }
    join();
    for (int wait = 2;;) {                                /* (tries again after 2 s, 4, 8... up to a minute) */
        const bool woken = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(dropped ? wait * 1000 : 60000)) > 0;
        if (status == WIFI_ON) wait = 2;
        if (do_leave) { do_leave = false; status = WIFI_OFF; esp_wifi_disconnect(); hold(); address[0] = 0; let_go(); }
        if (do_scan) { do_scan = false; scan(); }
        if (do_join) { do_join = false; refusals = 0; status = WIFI_JOINING; wait = 2; esp_wifi_disconnect(); vTaskDelay(pdMS_TO_TICKS(300)); join(); }
        else if (dropped && !woken && status != WIFI_OFF) { wait = wait < 30 ? wait * 2 : 60; join(); }
    }
}
void wifi_begin(void)
{
    lock = xSemaphoreCreateMutex();
    if (store_load(SAVED, &want, sizeof want) != sizeof want) memset(&want, 0, sizeof want);
    want.ssid[32] = want.password[64] = 0;
    /* (its stack in internal RAM: wifi_join saves from the app's, but the drivers may too) */
    xTaskCreatePinnedToCore(run, "wifi", 6 * 1024, NULL, 3, &task, 1);
}
int wifi_status(char ssid[33], char ip[16])
{
    hold();
    if (ssid) memcpy(ssid, want.ssid, 33);
    if (ip) snprintf(ip, 16, "%s", status == WIFI_ON ? address : "");
    let_go();
    return status;
}
int wifi_rssi(void) { wifi_ap_record_t r; return status == WIFI_ON && esp_wifi_sta_get_ap_info(&r) == ESP_OK ? r.rssi : 0; }
bool wifi_online(void) { return status == WIFI_ON && synced; }
void wifi_scan(void) { if (status == WIFI_BROKEN) return; hold(); nfound = -1; let_go(); do_scan = true; wake(); }
int wifi_networks(wifi_net_t *out, int max)
{
    hold();
    const int n = nfound < max ? nfound : max;
    for (int i = 0; i < n; i++) out[i] = found[i];
    let_go();
    return n;
}
void wifi_join(const char *ssid, const char *password)
{
    hold();
    memset(&want, 0, sizeof want);
    snprintf(want.ssid, sizeof want.ssid, "%s", ssid); snprintf(want.password, sizeof want.password, "%s", password);
    const saved_t w = want;
    let_go();
    store_save(SAVED, &w, sizeof w);
    do_join = true; wake();
}
void wifi_forget(void)
{
    hold(); memset(&want, 0, sizeof want); let_go();
    store_save(SAVED, NULL, 0);
    do_leave = true; wake();
}
