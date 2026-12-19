/* RX8025T: 0x00.. seconds, minutes, hours, the weekday (a bit each), day, month, year, all BCD; 0x0E's bit 1: the voltage
 * was too low, so the time is worthless; 0x0F's bit 0 holds the clock while it's set. */
#include "rtc.h"
#include <string.h>
#include <time.h>
#include "board.h"
#include "kit.h"

static i2c_master_dev_handle_t dev;
static bool ready(void)
{
    static bool tried;
    if (!tried) {
        tried = true;
        const i2c_device_config_t c = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = ADDR_RTC, .scl_speed_hz = 400000 };
        if (i2c_master_probe(board_i2c, ADDR_RTC, 50) != ESP_OK || i2c_master_bus_add_device(board_i2c, &c, &dev) != ESP_OK) dev = NULL;
    }
    return dev != NULL;
}
static int bin(uint8_t b) { return (b >> 4) * 10 + (b & 15); }
static uint8_t bcd(int v) { return (uint8_t)(v / 10 << 4 | v % 10); }

bool rtc_get(int64_t *utc)
{
    uint8_t reg = 0, r[7], flag, at = 0x0E;
    if (!ready() || i2c_master_transmit_receive(dev, &at, 1, &flag, 1, 50) != ESP_OK || flag & 2
        || i2c_master_transmit_receive(dev, &reg, 1, r, sizeof r, 50) != ESP_OK) return false;
    const int mon = bin(r[5] & 0x1F), day = bin(r[4] & 0x3F), year = 2000 + bin(r[6]);
    if (mon < 1 || mon > 12 || day < 1 || day > 31 || year < 2026) return false;
    *utc = k_days_from_civil(year, mon, day) * 86400 + bin(r[2] & 0x3F) * 3600 + bin(r[1] & 0x7F) * 60 + bin(r[0] & 0x7F);
    return true;
}
bool rtc_set(int64_t utc)
{
    const time_t t = (time_t)utc;
    struct tm c;
    if (!ready() || !gmtime_r(&t, &c)) return false;
    const uint8_t hold[] = { 0x0F, 0x01 }, go[] = { 0x0F, 0x00 }, clear[] = { 0x0E, 0x00 };
    const uint8_t now[] = { 0x00, bcd(c.tm_sec), bcd(c.tm_min), bcd(c.tm_hour), (uint8_t)(1 << c.tm_wday), bcd(c.tm_mday), bcd(c.tm_mon + 1), bcd(c.tm_year % 100) };
    return i2c_master_transmit(dev, hold, 2, 50) == ESP_OK && i2c_master_transmit(dev, now, sizeof now, 50) == ESP_OK
        && i2c_master_transmit(dev, clear, 2, 50) == ESP_OK && i2c_master_transmit(dev, go, 2, 50) == ESP_OK;
}
