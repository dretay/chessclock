/* Where a kids' app (APP=antfarm, aquarium) keeps things: the cruise's layout (src/cruise/cruise_mem.h), with the pack's
 * room given to the heap. SDRAM (8 MB):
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
#define KIDS_HEAP_END    0xD06C0000u
#define KIDS_FB          0xD06D4000u
#define KIDS_STORE       0x08080000u
#define KIDS_STORE_SECTOR FLASH_SECTOR_6
#define KIDS_STORE_SECTOR_SIZE (256u * 1024)
