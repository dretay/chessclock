#include "fetching.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "countdown.h"
#include "fetch.h"
#include "store.h"
#include "wifi.h"

#define MOST (160 * 1024)                          /* of one, in NVS (partitions.csv: 512 KB) */
static struct { const char *name; bool kept; char *text; size_t len; bool looked, fresh; } files[] = {
    { "waits.json", false }, { "weather.json", true }, { "schedule.json", true }, { "ports.json", true }, { "routes.json", true } };
#define NFILES ((int)(sizeof files / sizeof files[0]))
static SemaphoreHandle_t lock;

static void hold(void) { if (!lock) lock = xSemaphoreCreateMutex(); xSemaphoreTake(lock, portMAX_DELAY); }   /* (first from the app, alone) */
static void let_go(void) { xSemaphoreGive(lock); }
static int look(const char *name)                  /* (held) which file, read from NVS the first time; -1: none */
{
    for (int i = 0; i < NFILES; i++) {
        if (strcmp(files[i].name, name)) continue;
        if (!files[i].looked && files[i].kept) {
            char *b = malloc(MOST + 1); const int n = b ? store_load(name, b, MOST) : -1;
            if (n > 0) { files[i].text = realloc(b, (size_t)n + 1); if (!files[i].text) files[i].text = b; files[i].text[n] = 0; files[i].len = (size_t)n; } else free(b);
        }
        files[i].looked = true;
        return files[i].text ? i : -1;
    }
    return -1;
}
bool data_have(const char *name) { hold(); const bool have = look(name) >= 0; let_go(); return have; }
char *data_read(const char *name, long *len)
{
    hold();
    const int i = look(name); char *b = i >= 0 ? malloc(files[i].len + 1) : NULL;
    if (b) { memcpy(b, files[i].text, files[i].len + 1); if (len) *len = (long)files[i].len; }
    let_go();
    return b;
}
char *cdf_load(const char *name) { return data_read(name, NULL); }
bool cdf_save(const char *name, const char *text, size_t len)
{
    char *b = malloc(len + 1); bool ok = false;
    if (!b) return false;
    memcpy(b, text, len); b[len] = 0;
    hold();
    for (int i = 0; i < NFILES && !ok; i++)
        if (!strcmp(files[i].name, name)) { free(files[i].text); files[i].text = b; files[i].len = len; files[i].looked = files[i].fresh = true; ok = true; }
    let_go();
    if (!ok) free(b);
    return ok;
}
void cdf_keep(void)
{
    for (int i = 0; i < NFILES; i++) {
        if (!files[i].kept || !files[i].fresh) continue;
        files[i].fresh = false;
        if (files[i].len > MOST) { printf("%s: %u bytes: too big to keep\n", files[i].name, (unsigned)files[i].len); continue; }
        store_save(files[i].name, files[i].text, (int)files[i].len);      /* (only this task changes them) */
    }
}
void cdf_pause(double secs) { vTaskDelay(pdMS_TO_TICKS((uint32_t)(secs * 1000))); }

static volatile bool changed; static char lines[256], park[64]; static SemaphoreHandle_t plan_lock;
static void run(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(5000));               /* (the countdown drawn first) */
    for (;;) {
        if (changed) {
            xSemaphoreTake(plan_lock, portMAX_DELAY);
            changed = false; cdf_plan(lines, cd.meta, park);
            xSemaphoreGive(plan_lock);
        }
        double wait = 2;
        if (wifi_online()) {
            static unsigned least = ~0u;
            wait = cdf_run();
            const unsigned spare = uxTaskGetStackHighWaterMark(NULL);
            if (spare < least) printf("fetch: %u bytes of its stack never used\n", least = spare);
        }
        for (; wait > 0 && !changed; wait--) vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
void fetching_plan(const char *l)
{
    static bool started;
    if (!plan_lock) plan_lock = xSemaphoreCreateMutex();
    xSemaphoreTake(plan_lock, portMAX_DELAY);
    snprintf(lines, sizeof lines, "%s", l); snprintf(park, sizeof park, "%s", k_conf_get(cd.conf, "PARK", ""));
    changed = true;
    xSemaphoreGive(plan_lock);
    /* (its stack in internal RAM: it writes to flash) */
    if (!started && l[0]) started = xTaskCreatePinnedToCore(run, "fetch", 14 * 1024, NULL, 2, NULL, 1) == pdPASS;
}
