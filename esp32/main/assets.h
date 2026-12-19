/* The assets in flash (tools/make_assets.py; the "assets" partition): the apps' pictures and icons, the cruise's map, and
 * each countdown app's scene, a scene pack as the STM32's (stm32/src/countdown/pack.h). Little-endian:
 *   "ASF2", count, total size, 0, the id; then the entries; then their data, 4-byte aligned, each deflated (zlib's
 * format) or a JPEG (loaded as RGB).
 * The id: the first half of the SHA-512 of all but itself. The firmware is built knowing its assets' (ASSETS_ID). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { char name[40]; uint32_t offset, packed, size, how; } asset_entry_t;
enum { ASSET_DEFLATED, ASSET_JPEG };
typedef struct { char magic[4]; uint32_t count, size, reserved; uint8_t id[32]; asset_entry_t entries[]; } asset_header_t;

void assets_init(const void *at, size_t room);          /* where they're mapped (nothing valid there: no assets) */
void assets_id(char out[65]);                           /* in hex; "" if there are none */
bool assets_have(const char *name);
void *assets_load(const char *name, size_t *size);      /* unpacked, the caller's to free(); NULL: not there, or damaged */
