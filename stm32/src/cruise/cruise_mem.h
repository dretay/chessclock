/* Where the cruise keeps things.
 * SDRAM (8 MB, FMC bank 2; the chip's four internal banks are its four 2 MB quarters, and a bank keeps one
 * row open at a time, so streams that run together want different banks):
 *   0xD0000000  bank 0    the engine's frame, 800x480 RGB565 (750 KB) - cached; vacfx draws here (VFX_PIX16)
 *   0xD00C0000  bank 0-1  heap (malloc via _sbrk), 2.25 MB           - the engine's blended base (750 KB), water...
 *   0xD0300000  bank 1-3  scene pack, up to 3.8 MB                   - plates, masks, setup, ui (tools/load_pack.sh)
 *   0xD06D4000  bank 3    panel buffer, 1024x600 RGB565 (1.2 MB)     - uncached (MPU: from 0xD06C0000, so the pack's
 *                                                                      last 80 KB too); written by vfx_mcu_present,
 *                                                                      the frame stretched to the panel
 * Internal flash (1 MB):
 *   0x08000000  the firmware, at most 128 KB (sectors 0-3; tools/check_size.sh)
 *   0x08020000  the saved settings (sector 4: 128 KB, for a few hundred bytes; Settings erases it to save)
 *   0x08040000  flash pack, up to 768 KB                            - the biggest read-only pictures that fit
 *                                                                      (sectors 5-7, untouched by re-flashing) */
#pragma once
#define CRUISE_OUT         0xD0000000u
#define CRUISE_HEAP_START  0xD00C0000u
#define CRUISE_HEAP_END    0xD0300000u
#define CRUISE_PACK        0xD0300000u
#define CRUISE_PACK_MAX    (CRUISE_FB - CRUISE_PACK)
#define CRUISE_FB          0xD06D4000u
#define CRUISE_SETTINGS    0x08020000u
#define CRUISE_SETTINGS_SECTOR FLASH_SECTOR_4
#define CRUISE_FLASH_PACK  0x08040000u
#define CRUISE_FLASH_PACK_MAX (768u * 1024)

#define SCENE_W 800
#define SCENE_H 480
#define PANEL_W 1024          /* = LCD_W, LCD_H: the scene stretched to fill the panel */
#define PANEL_H 600
