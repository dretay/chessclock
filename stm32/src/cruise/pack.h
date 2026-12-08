/* The scene pack: the theme's files, decompressed and made ready for the STM32 by
 * tools/make_scene_pack.py, loaded into SDRAM at CRUISE_PACK by tools/load_pack.sh. All little-endian.
 *   header: "VPK1", entry count, total size, 0; then the entries; then the data (each 32-byte aligned)
 * Entries keep the Linux file names (day.rgb.gz...) so vacfx.c asks for them as it always has, though the
 * data isn't gzipped: plates are RGB565, cards pre-scaled. Two of the pack's own:
 *   setup.bin      the vfx_* calls vacation.py makes from theme.json (see cruise_main.c, run_setup)
 *   countdown.bin  the app's countdown settings (see pack_countdown_t) */
#pragma once
#include <stdint.h>

#define PACK_MAGIC "VPK1"
#define PACK_MAX_ENTRIES 32

typedef struct { char name[40]; uint32_t offset, size; } pack_entry_t;
typedef struct {
    char magic[4];
    uint32_t count, size, reserved;
    pack_entry_t entries[];
} pack_header_t;

typedef struct {
    int32_t version;            /* 2 */
    int32_t fireworks_on;       /* the scene has fireworks */
    int32_t sail_minutes;       /* app.json countdown.time: when, on the trip's day, the countdown ends */
    int32_t trip_y, trip_m, trip_d;     /* the trip's date: the app's default (defaults.conf TRIP_DATE) */
    char after[32];             /* what the app calls it afterwards ("Already sailed") */
    char date_label[32];        /* and the trip's date ("Sail date", "Park day") */
    int32_t fw_mode, fw_every_min, show_h, show_m;   /* fireworks defaults: 0 random, 1 show, 2 both, 3 off */
} pack_countdown_t;

const pack_header_t *pack_get(void);         /* the SDRAM pack: NULL until one is loaded */
const pack_header_t *pack_get_flash(void);   /* the flash pack (the cards), or NULL */

/* Send what the engine changed since the last call to the panel: waits until the scan-out is clear of it,
 * then has the DMA2D convert it (XRGB -> RGB565) into the panel's buffer. */
typedef struct { uint32_t wait_us, copy_us, rows, px, across_us, dma_wait_us; } present_stats_t;
void vfx_mcu_present(present_stats_t *acc);
