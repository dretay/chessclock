#include "hw_touch.h"
#include <string.h>
#include "stm32f7xx_hal.h"
#include "SEGGER_RTT.h"

#define PORT GPIOD
#define SCL GPIO_PIN_12
#define SDA GPIO_PIN_13
#define RST GPIO_PIN_11
#define INT GPIO_PIN_7
#ifndef TOUCH_DEBUG
#define TOUCH_DEBUG 0
#endif

static enum { NONE, GT9XX, GT811, FT5X06 } chip;
static volatile bool fresh;                      /* the controller has a new report (its interrupt line said so) */
void EXTI9_5_IRQHandler(void)
{
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_7)) { __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_7); fresh = true; }
}
static uint8_t addr;                              /* 7-bit */

/* ---- bit-banged I2C, 100 kHz: open-drain lines, the panel's pull-ups (and ours) */
/* (by the cycle counter, which a J-Link coming or going switches off: on again first, or this waits forever) */
static void wait_us(uint32_t us)
{
    if (!(CoreDebug->DEMCR & CoreDebug_DEMCR_TRCENA_Msk) || !(DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk)) {
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->LAR = 0xC5ACCE55; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    }
    const uint32_t c0 = DWT->CYCCNT, n = us * (SystemCoreClock / 1000000);
    while (DWT->CYCCNT - c0 < n) {}
}
static void half(void) { wait_us(5); }      /* (100 kHz: the lines only have the chip's weak pull-ups to rise by) */
static void sda(int v) { HAL_GPIO_WritePin(PORT, SDA, v ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static void scl(int v) { HAL_GPIO_WritePin(PORT, SCL, v ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static int sda_in(void) { return HAL_GPIO_ReadPin(PORT, SDA) == GPIO_PIN_SET; }
static void start(void) { sda(1); scl(1); half(); sda(0); half(); scl(0); half(); }
static void stop(void) { sda(0); half(); scl(1); half(); sda(1); half(); }
static bool put(uint8_t b)
{
    for (int i = 7; i >= 0; i--) { sda(b >> i & 1); half(); scl(1); half(); scl(0); }
    sda(1); half(); scl(1); half();
    const bool ack = !sda_in();
    scl(0); half();
    return ack;
}
static uint8_t get(bool ack)
{
    uint8_t b = 0;
    sda(1);
    for (int i = 0; i < 8; i++) { half(); scl(1); half(); b = (uint8_t)(b << 1 | sda_in()); scl(0); }
    sda(ack ? 0 : 1); half(); scl(1); half(); scl(0); sda(1);
    return b;
}
/* register reads and writes: 16-bit register numbers (Goodix), or 8-bit (FocalTech) */
static bool xfer(uint16_t reg, int reg16, uint8_t *buf, int n, bool write)
{
    start();
    bool ok = put((uint8_t)(addr << 1));
    if (ok && reg16) ok = put((uint8_t)(reg >> 8));
    if (ok) ok = put((uint8_t)reg);
    if (ok && write) { for (int i = 0; ok && i < n; i++) ok = put(buf[i]); stop(); return ok; }
    if (ok) { start(); ok = put((uint8_t)(addr << 1 | 1)); }
    if (ok) for (int i = 0; i < n; i++) buf[i] = get(i < n - 1);
    stop();
    return ok;
}

bool hw_touch_init(void)
{
    __HAL_RCC_GPIOD_CLK_ENABLE();
    GPIO_InitTypeDef io = { .Pin = SCL | SDA, .Mode = GPIO_MODE_OUTPUT_OD, .Pull = GPIO_PULLUP, .Speed = GPIO_SPEED_FREQ_LOW };
    HAL_GPIO_Init(PORT, &io);
    sda(1); scl(1);
    io.Pin = RST; io.Mode = GPIO_MODE_OUTPUT_PP; io.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(PORT, &io);
    io.Pin = INT; io.Mode = GPIO_MODE_INPUT;
    HAL_GPIO_Init(PORT, &io);
    uint8_t id[4] = {0};
    /* a GT811 (Waveshare's 1024x600 panels): reset as Waveshare's demo does, the interrupt line left alone */
    HAL_GPIO_WritePin(PORT, RST, GPIO_PIN_RESET); HAL_Delay(200);
    HAL_GPIO_WritePin(PORT, RST, GPIO_PIN_SET); HAL_Delay(200);
    addr = 0x5D;
    if (xfer(0x717, 1, id, 2, false) && id[0] == 0x20) chip = GT811;
    /* else a GT9xx: reset with the interrupt line held low, which gives it address 0x5D (high: 0x14) */
    if (chip == NONE) {
        io.Pin = INT; io.Mode = GPIO_MODE_OUTPUT_PP; HAL_GPIO_Init(PORT, &io);
        HAL_GPIO_WritePin(PORT, RST, GPIO_PIN_RESET); HAL_GPIO_WritePin(PORT, INT, GPIO_PIN_RESET); HAL_Delay(20);
        HAL_GPIO_WritePin(PORT, RST, GPIO_PIN_SET); HAL_Delay(10);
        io.Mode = GPIO_MODE_INPUT; HAL_GPIO_Init(PORT, &io); HAL_Delay(100);
    }
    for (int k = 0; k < 2 && chip == NONE; k++) {          /* GT9xx: "911" etc. at 0x8140 */
        addr = k ? 0x14 : 0x5D;
        if (xfer(0x8140, 1, id, 4, false) && id[0] >= '0' && id[0] <= '9') {
            chip = GT9XX;
            uint8_t r[4]; xfer(0x8146, 1, r, 4, false);
            SEGGER_RTT_printf(0, "touch: GT%c%c%c%c at 0x%x, %u x %u\n", id[0], id[1], id[2], id[3] ? id[3] : ' ', addr,
                              (unsigned)(r[0] | r[1] << 8), (unsigned)(r[2] | r[3] << 8));
        }
    }
    if (chip == GT811) {                                     /* GT811: version 0x2010 at 0x717 */
        {
            /* the panel maker's settings (from Waveshare's demo), with the panel's size: a GT811 starts without */
            static uint8_t cfg[] = {
                0x12,0x10,0x0E,0x0C,0x0A,0x08,0x06,0x04,0x02,0x00,0x05,0x55,0x15,0x55,0x25,0x55,0x35,0x55,0x45,0x55,
                0x55,0x55,0x65,0x55,0x75,0x55,0x85,0x55,0x95,0x55,0xA5,0x55,0xB5,0x55,0xC5,0x55,0xD5,0x55,0xE5,0x55,
                0xF5,0x55,0x1B,0x03,0x00,0x00,0x00,0x13,0x13,0x13,0x0F,0x0F,0x0A,0x50,0x30,0x05,0x03,0x64,0x05,0xe0,
                0x01,0x20,0x03,0x00,0x00,0x32,0x2C,0x34,0x2E,0x00,0x00,0x04,0x14,0x22,0x04,0x00,0x00,0x00,0x00,0x00,
                0x20,0x14,0xEC,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0C,0x30,0x25,0x28,0x14,0x00,
                0x00,0x00,0x00,0x00,0x00,0x01 };
            cfg[62] = 1024 >> 8; cfg[61] = 1024 & 255; cfg[60] = 600 >> 8; cfg[59] = 600 & 255;
            const bool ok = xfer(0x6A2, 1, cfg, sizeof cfg, true);
            SEGGER_RTT_printf(0, "touch: GT811, version %02x%02x, configured %s\n", id[0], id[1], ok ? "ok" : "FAILED");
            /* reports only when it says it has one: read at other times, it doesn't answer, or answers nonsense */
            io.Pin = INT; io.Mode = GPIO_MODE_IT_RISING; io.Pull = GPIO_NOPULL; HAL_GPIO_Init(PORT, &io);
            HAL_NVIC_SetPriority(EXTI9_5_IRQn, 6, 0);
            HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);
            HAL_Delay(50);
            uint8_t r[34], c[8];
            const bool rk = xfer(0x721, 1, r, sizeof r, false), ck = xfer(0x6A2, 1, c, sizeof c, false);
            SEGGER_RTT_printf(0, "touch: report %s %02x %02x %02x %02x %02x %02x; config %s %02x %02x %02x %02x\n", rk ? "ok" : "no ack",
                              r[0], r[1], r[2], r[3], r[4], r[5], ck ? "ok" : "no ack", c[0], c[1], c[2], c[3]);
        }
    }
    if (chip == NONE) {                                      /* FT5x06 at 0x38: its chip id at 0xA3 */
        addr = 0x38;
        if (xfer(0xA3, 0, id, 1, false)) { chip = FT5X06; SEGGER_RTT_printf(0, "touch: FocalTech, id 0x%x\n", id[0]); }
    }
    if (chip == NONE) {                                      /* (what the bus says: a cable, or another chip?) */
        SEGGER_RTT_printf(0, "touch: no controller answers; lines SCL %d SDA %d INT %d RST %d\n", HAL_GPIO_ReadPin(PORT, SCL) == GPIO_PIN_SET,
                          sda_in(), HAL_GPIO_ReadPin(PORT, INT) == GPIO_PIN_SET, HAL_GPIO_ReadPin(PORT, RST) == GPIO_PIN_SET);
        int found = 0;
        for (int a = 0x08; a < 0x78; a++) {
            start(); const bool ack = put((uint8_t)(a << 1 | 1)); if (ack) get(false); stop();
            if (ack) { SEGGER_RTT_printf(0, "touch: something answers at 0x%x\n", a); found++; }
        }
        if (!found) SEGGER_RTT_printf(0, "touch: nothing on the bus answers (is the panel's cable in?)\n");
    }
    return chip != NONE;
}

bool hw_touch_read(int *x, int *y)
{
    uint8_t b[8];
    switch (chip) {
    case GT9XX: {
        static bool down; static int lx, ly;
        if (!xfer(0x814E, 1, b, 1, false)) return false;
        if (!(b[0] & 0x80)) return down ? (*x = lx, *y = ly, true) : false;   /* (no new report: as it was) */
        const int n = b[0] & 15;
        if (n && xfer(0x8150, 1, b, 8, false)) { lx = b[1] | b[2] << 8; ly = b[3] | b[4] << 8; }
        down = n > 0;
        uint8_t zero = 0; xfer(0x814E, 1, &zero, 1, true);
        if (down) { *x = lx; *y = ly; }
        return down;
    }
    case GT811: {
        static bool down; static int lx, ly; static uint32_t last_report;
        if (!fresh) {                                  /* nothing new: as it was (a finger held reports ~100 times a second) */
            if (down && HAL_GetTick() - last_report > 80) down = false;
            if (down) { *x = lx; *y = ly; }
            return down;
        }
        fresh = false; last_report = HAL_GetTick();
        const bool ok = xfer(0x721, 1, b, 6, false);
        static uint8_t last[6]; static bool last_ok = true;
        if (TOUCH_DEBUG && (ok != last_ok || (ok && memcmp(b, last, 6)))) {   /* (bringing a panel up: what it says) */
            SEGGER_RTT_printf(0, "touch raw: %s %02x %02x %02x %02x %02x %02x\n", ok ? "ok" : "no ack", b[0], b[1], b[2], b[3], b[4], b[5]);
            memcpy(last, b, 6); last_ok = ok;
        }
        if (!ok || ((b[0] & 0x1F) && ((b[4] << 8 | b[5]) >= 1024 || (b[2] << 8 | b[3]) > 600))) {   /* (a garbled read) */
            if (down) { *x = lx; *y = ly; }
            return down;
        }
        down = (b[0] & 0x1F) != 0;
        if (down) { lx = b[4] << 8 | b[5]; ly = 600 - (b[2] << 8 | b[3]); *x = lx; *y = ly; }   /* (as Waveshare's demo: y from the bottom) */
        return down;
    }
    case FT5X06:
        if (!xfer(0x02, 0, b, 5, false) || !(b[0] & 15)) return false;
        *x = (b[1] & 15) << 8 | b[2]; *y = (b[3] & 15) << 8 | b[4];
        return true;
    default:
        return false;
    }
}
