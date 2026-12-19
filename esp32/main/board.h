/* The board: Guition JC8012P4A1 (ESP32-P4, 32 MB of PSRAM, 16 MB of flash; 10.1" 800x1280 panel on MIPI DSI, touch). */
#pragma once
#include "driver/i2c_master.h"

#define PIN_LCD_RESET 27
#define PIN_BACKLIGHT 23                   /* the backlight driver's enable: PWM dims it */
#define PIN_I2C_SDA 7                      /* one bus: the touch, the clock (and the sound codec) */
#define PIN_I2C_SCL 8
#define PIN_TOUCH_RESET 22
#define PIN_TOUCH_INT 21
#define ADDR_TOUCH 0x40                    /* GSL3680 */
#define ADDR_RTC 0x32                      /* RX8025T; a CR1220 in the board's holder keeps it going */

extern i2c_master_bus_handle_t board_i2c;  /* main.c */
