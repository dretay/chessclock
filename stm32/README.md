# Countdown on an STM32F746 (experiment)

The question: could the countdown run on a microcontroller, like Nintendo's Alarmo (STM32H730),
instead of a Linux board? This ports **one** screen, the flip clock, to C + LVGL on the
STM32F746IGT6 (216 MHz Cortex-M7) to measure frame rate, CPU, memory and porting effort. The F746 is
slower than an H7, so a result that is good here is good on an H7.

Hardware: Waveshare **Open746I-C** (Core746I: STM32F746IGT6, 8 MB IS42S16400J SDRAM), Waveshare
**7inch Capacitive Touch LCD (F)** (1024x600, GT911) on the FFC LCD connector, a **J-Link** on SWD.

## Build, flash, watch

    tools/fetch_deps.sh      # ST CMSIS + HAL, SEGGER RTT, LVGL 9.6 (pinned) into third_party/
    tools/build.sh           # render-only build -> build/countdown.bin
    tools/flash.sh           # J-Link: load, verify, run
    tools/log.sh             # RTT log: frames/s, busy %, worst frame, pixels per frame

The RTT block lives in DTCM (uncached), or the J-Link reads stale data; `JLinkRTTLogger` still
won't find it on this part, so `log.sh` reads it through the GDB server's telnet port.

Needs STM32CubeCLT (arm-none-eabi-gcc is found in /opt/ST/STM32CubeCLT_*), CMake, Ninja, J-Link.

## Stages

1. **Render only (works now).** No board pins needed: clocks from the internal oscillator, the
   flip clock renders into SRAM, the flush just counts, and timing goes out over RTT through the J-Link. This
   measures LVGL's drawing cost on its own. `DEMO_FAST` (ui.c) flips the day cards every 3 s so all nine
   cards animate together, the worst case.
2. **On the panel.** `tools/build.sh -DWITH_DISPLAY=ON` adds SDRAM (8 MB on FMC bank 2 at 0xD0000000,
   uncached via the MPU, checked at boot; frame buffer 1.2 MB), LTDC at 1024x600 RGB565 and DMA2D copies.
   Pins, timings, crystal (8 MHz HSE) and SDRAM settings come from Waveshare's demo
   `29.LCD-Display/3.display 1024x600` (its CubeMX files; the BSP pin code there is Discovery-kit leftover).
3. **Next:** big card digits (`tools/gen_fonts.sh`, Arvo Bold via lv_font_conv; uses Montserrat 48 until
   run), a photo background from QSPI flash (W25Q128), GT911 touch, RTC.

## What to record

Runs of 7 Dec 2026 (DMA2D on, Montserrat 48 digits, gradient background; panel at 32 MHz / 37.5 Hz):

| | render only | on the panel |
|---|---|---|
| frames/s with all cards flipping | 17.5 (what the animations ask for; not a limit) | 17.5 |
| busy % (CPU in LVGL) | 3-8% | 4-8% (16% in the first 2 s: full-screen draw) |
| worst frame (ms) | 10 (day cards flipping, ~16k px redrawn) | 12; full screen 63 |
| copy to frame buffer (DMA2D) | | 1-4 ms per second |
| flash / RAM used | 374 KB / 248 KB | 378 KB / 248 KB + 1.2 MB SDRAM |
| hours spent porting | | |

The scan-out alone reads 1024 x 600 x 2 bytes x ~56 Hz = ~69 MB/s from a 16-bit SDRAM bus at 108 MHz
(216 MB/s peak), so expect a photo background to be the hard part, as the water effect was on the
F1C100s. If needed: lower the pixel clock (`LCD_PLLSAI*` in the board header) or use L8 layers.
