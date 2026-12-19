/* The C6's own firmware (ESP-Hosted's: tools/build_c6.sh), sent to it over SDIO from the firmware slot that isn't running,
 * where `tools/flash.sh --c6` puts it. Only when asked (the command `c6 update`): what it came with does WiFi. */
#pragma once
void c6_update(void);
