/* MagicBand+ cues, broadcast over Bluetooth by the C6: what apps/countdown/magicband.py does through Linux. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* band_data.c: the advertisement for a cue ("opening", "crossfade"...), up to 31 bytes; 0: no such cue */
size_t band_advertisement(const char *cue, bool preview, uint8_t out[31]);
/* band.c (cd_port.h's cdp_band and cdp_band_preview) */
void band_cue(const char *cue, const char *slot);
void band_preview(const char *cue);
