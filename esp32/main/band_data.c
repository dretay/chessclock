/* The commands, as apps/countdown/magicband.py has them (checked against it: tools/check.sh) */
#include <string.h>
#include "band.h"

enum { GOLD = 0x0F, WHITE = 0x1B, BLUE = 0x02, LAVENDER = 0x06, RED = 0x15, GREEN = 0x19, PURPLE = 0x01 };
static const struct { const char *cue; uint8_t colors[5], timing, vibration; } CUES[] = {
    { "opening", { GOLD, WHITE, GOLD, WHITE, GOLD }, 0x00, 2 },
    { "blue", { BLUE, LAVENDER, BLUE, LAVENDER, BLUE }, 0x00, 0 },
    { "red", { RED, GOLD, RED, GOLD, RED }, 0x00, 4 },
    { "finale", { GOLD, RED, GREEN, BLUE, PURPLE }, 0x2E, 7 },
    { "rainbow", { GOLD, RED, GREEN, BLUE, PURPLE }, 0x2E, 3 },
};
static const uint8_t COMET[] = { 0x83, 0x01, 0xE9, 0x0B, 0x0B, 0x0F, 0x0F, 0x5C, 0x5D, 0x48, 0xA5, 0xD1, 0x45, 0x32, 0xB0 };
static const uint8_t CROSSFADE[] = { 0x83, 0x01, 0xE1, 0x00, 0xE9, 0x11, 0x00, 0x6F, 0x0F, 0x55, 0x42, 0x58, 0xF4, 0x48, 0x82, 0xD1, 0x46, 0x02, 0x08, 0xD0, 0x65, 0x00, 0xB0 };

size_t band_advertisement(const char *cue, bool preview, uint8_t out[31])
{
    uint8_t d[24]; size_t n = 0;
    if (!strcmp(cue, "green-comet")) memcpy(d, COMET, n = sizeof COMET);
    else if (!strcmp(cue, "crossfade")) memcpy(d, CROSSFADE, n = sizeof CROSSFADE);
    for (size_t i = 0; !n && i < sizeof CUES / sizeof CUES[0]; i++) {
        if (strcmp(cue, CUES[i].cue)) continue;
        const uint8_t head[] = { 0x83, 0x01, 0xE9, 0x09, 0x00, CUES[i].timing, 0x0F };
        memcpy(d, head, 7);
        for (int k = 0; k < 5; k++) d[7 + k] = 0xA0 | CUES[i].colors[k];
        d[12] = 0xB0 | CUES[i].vibration; n = 13;
    }
    if (!n) return 0;
    if (preview) for (size_t i = 2; i + 3 < n; i++) if (d[i] == 0xE9) { d[i + 3] = 0x02; break; }      /* (3 seconds, no fade) */
    const uint8_t start[] = { 0x02, 0x01, 0x06, (uint8_t)(n + 1), 0xFF };
    memcpy(out, start, 5); memcpy(out + 5, d, n);
    return n + 5;
}
