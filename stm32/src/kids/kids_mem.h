/* Where a kids' app (APP=antfarm, aquarium) keeps things; a countdown app (APP=cruise...) the same, with a scene pack
 * (KIDS_PACK, below). SDRAM (8 MB):
 *   0xD0000000  bank 0    the app's frame, 800x480 RGB565 (750 KB) - cached; kp_row writes what changed here
 *   0xD00C0000  bank 0-3  heap (malloc via _sbrk), 6 MB             - the app's background and work pictures (antfx's
 *                                                                     bg, out: 1.5 MB each), the sky strip, the farm
 *   0xD06D4000  bank 3    panel buffer, 1024x600 RGB565 (1.2 MB)     - uncached (MPU: from 0xD06C0000); hw_present
 * Internal flash (1 MB):
 *   0x08000000  the firmware, at most 512 KB (the fonts are in it: kit/fonts)
 *   0x08080000  the app's files: sectors 6 and 7, 256 KB each, used in turn (src/kids/store.c) */
#pragma once
#define KIDS_OUT         0xD0000000u
#define KIDS_HEAP_START  0xD00C0000u
#ifdef KIDS_PACK
/* a countdown app (APP=cruise, castle...: src/countdown/): its scene in packs (tools/make_scene_pack.py, load_pack.sh),
 * the heap 2 MB, then the SDRAM pack up to the panel's buffer (4.1 MB, its last 80 KB uncached: the MPU's); the biggest
 * pictures in a flash pack, after the firmware (256 KB at most) */
#define KIDS_HEAP_END    0xD02C0000u
#define KIDS_PACK_AT     0xD02C0000u
#define KIDS_PACK_MAX    (KIDS_FB - KIDS_PACK_AT)
#define KIDS_FLASH_PACK  0x08040000u
#define KIDS_FLASH_PACK_MAX (256u * 1024)
#else
#define KIDS_HEAP_END    0xD06C0000u
#endif
#define KIDS_FB          0xD06D4000u
#define KIDS_STORE       0x08080000u
#define KIDS_STORE_SECTOR FLASH_SECTOR_6
#define KIDS_STORE_SECTOR_SIZE (256u * 1024)
