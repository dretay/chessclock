/* The scene packs (tools/make_scene_pack.py): a countdown app's files for the STM32, loaded by tools/load_pack.sh, one
 * into SDRAM (KIDS_PACK_AT), one into internal flash (KIDS_FLASH_PACK: the biggest pictures, kept across re-flashing).
 * All little-endian.
 *   header: "VPK1", entry count, total size, 0; then the entries; then the data (each 32-byte aligned)
 * Entries keep the Linux file names (day.rgb.gz, theme.json, app.json...) and are found by them, any folder ignored;
 * the pictures aren't gzipped (the MCU has no zlib and no room for two copies): plates RGB565, cards pre-scaled. */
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
