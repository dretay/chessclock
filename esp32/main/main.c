/* The frame's apps on an ESP32-P4 with a 10.1" 1280x800 touch screen (board.h): the board brought up, then the chosen
 * app's own loop, the same C as everywhere (apps/APP/c/, apps/countdown/c/, on kit/). The log and commands: port.c. */
#include <stdio.h>
#include <string.h>
#include "esp_chip_info.h"
#include "esp_heap_caps.h"
#include "esp_partition.h"
#include "esp_pthread.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "apps.h"
#include "assets.h"
#include "board.h"
#include "calibrate.h"
#include "display.h"
#include "frame.h"
#include "kit.h"
#include "kit_port.h"
#include "light.h"
#include "port.h"
#include "remote.h"
#include "store.h"
#include "touch.h"
#include "update.h"
#include "wifi.h"

const app_t *app;
i2c_master_bus_handle_t board_i2c;

static const app_t *chosen(void)
{
    char id[32] = { 0 };
    const int n = store_load("../app", id, sizeof id - 1);
    for (int i = 0; n > 0 && i < NAPPS; i++) if (!strcmp(APPS[i].id, id)) return &APPS[i];
    return &APPS[0];
}

/* Which panel: the one saved (the command `panel old|new`), else as the boards came: the new one on every v3 chip, and the
   old one on most of those before */
static panel_t which_panel(void)
{
    char s[4] = { 0 };
    if (store_load("../panel", s, 3) == 3) return strcmp(s, "old") ? PANEL_NEW : PANEL_OLD;
    esp_chip_info_t c; esp_chip_info(&c);
    return c.revision >= 300 ? PANEL_NEW : PANEL_OLD;
}

static kimg page;
static void page_show(void)
{
    for (int y = 0; y < SCENE_H; y++) kp_row(y, 0, page.px + y * page.stride, SCENE_W);
    kp_present();
}
static void app_task(void *arg)
{
    /* (the threads an app starts: the cube school's solver, deep in recursion) */
    esp_pthread_cfg_t t = esp_pthread_get_default_config();
    t.stack_size = 128 * 1024; t.stack_alloc_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT; t.pin_to_core = 1; t.prio = 2;
    esp_pthread_set_cfg(&t);
    port_app_task();
    k_device_more = (kpage){ "WiFi", wifi_label, wifi_page };
    /* the first start: the touch screen calibrated, then a network (Back skips it); calibrated again after `calibrate` */
    const bool first = store_load("../setup", NULL, 0) < 0;
    /* (the pages at the panel's size, k_fine; or, with no memory for that, the frame's) */
    kimg *fine = k_fine ? k_fine() : NULL;
    if ((!touch_calibrated() || first) && (fine || (page = k_new(SCENE_W, SCENE_H)).px)) {
        if (!touch_calibrated()) calibrate_page(fine ? fine : &page, fine ? k_fine_show : page_show);
        char ssid[33]; wifi_status(ssid, NULL);
        if (first && !ssid[0]) wifi_page(fine ? fine : &page, fine ? k_fine_show : page_show, 0xFFCD50, 0x10141E);
        store_save("../setup", "1", 1);
        k_free(&page);
    }
    if (update_unfinished() && (fine || (page = k_new(SCENE_W, SCENE_H)).px)) update_finish_page(fine ? fine : &page, fine ? k_fine_show : page_show);                                                                     /* (the app's first frame ends them: kp_present) */
    const int r = app->main();
    printf("%s: stopped (%d)\n", app->id, r);
    /* (nothing to show: the commands still work, to choose another app) */
    extern void kp_sleep(double);
    for (;;) kp_sleep(0.1);
}

void app_main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 256);
    esp_chip_info_t c; esp_chip_info(&c);
    store_init();
    app = chosen();
    printf("\n%s: ESP32-P4 v%d.%d, %u KB of PSRAM free, %d apps\n", app->id, c.revision / 100, c.revision % 100,
           (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024), NAPPS);

    const i2c_master_bus_config_t bus = { .i2c_port = I2C_NUM_0, .sda_io_num = PIN_I2C_SDA, .scl_io_num = PIN_I2C_SCL, .clk_source = I2C_CLK_SRC_DEFAULT,
                                          .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus, &board_i2c));
    port_clock_init();

    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "assets");
    const void *at = NULL; esp_partition_mmap_handle_t map;
    if (p && esp_partition_mmap(p, 0, p->size, ESP_PARTITION_MMAP_DATA, &at, &map) != ESP_OK) at = NULL;
    assets_init(at, p ? p->size : 0);

    uint16_t *a = heap_caps_aligned_calloc(128, SCENE_W * SCENE_H, 2, MALLOC_CAP_SPIRAM), *b = heap_caps_aligned_calloc(128, SCENE_W * SCENE_H, 2, MALLOC_CAP_SPIRAM);
    if (!a || !b) { printf("no memory for the frame: is the PSRAM working?\n"); return; }
    frame_init(a, b);
    static kconf dev; k_conf_read(&dev, "../device.conf");
    const bool flip = !strcmp(k_conf_get(&dev, "ROTATE", "0"), "1");
    if (!display_init(which_panel(), flip)) printf("display: it didn't start: the app runs without it\n");
    touch_start(flip);
    remote_begin();
    wifi_begin();
    update_begin(strcmp(k_conf_get(&dev, "AUTO_UPDATE", "on"), "off") != 0, k_conf_get(&dev, "CATALOG_URL", ""));
    /* (the app's stack in internal RAM: it saves to flash, when PSRAM can't be reached) */
    if (xTaskCreatePinnedToCore(app_task, "app", 64 * 1024, NULL, 5, NULL, 0) != pdPASS) printf("no memory for the app's stack\n");
}
