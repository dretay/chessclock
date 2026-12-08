/* Waveshare Open746I-C (Core746I: STM32F746IGT6 + IS42S16400J SDRAM) with the
 * Waveshare 7inch Capacitive Touch LCD (F): 1024x600, GT911 touch, on the FFC LCD connector.
 *
 * Pins, timings, SDRAM bank and crystal are taken from Waveshare's demo
 * Open746I-C-Demo-HAL/STM32F746I/29.LCD-Display/3.display 1024x600 (Src/fmc.c, Src/ltdc.c, Src/main.c,
 * the CubeMX-generated files; its BSP/stm32746g_lcd.c pin setup is DISCO leftover and never called). */
#pragma once
#include "stm32f7xx_hal.h"

#define BOARD_HSE_HZ 8000000u   /* the demo runs PLLM 8 / PLLN 400 from HSE for 200 MHz */

/* ---- Panel (7inch (F), 1024x600) -------------------------------------------------------- */
#define LCD_W 1024
#define LCD_H 600
/* Same as the demo's MX_LTDC_Init (HSYNC 20, HBP 140, HFP 160, VSYNC 3, VBP 20, VFP 12). */
#define LCD_HSYNC 20
#define LCD_HBP   140
#define LCD_HFP   160
#define LCD_VSYNC 3
#define LCD_VBP   20
#define LCD_VFP   12
/* Pixel clock from PLLSAI: HSE 8 MHz / PLLM 8 = 1 MHz; x PLLSAIN / PLLSAIR / DIVR.
 * 1 * 192 / 3 / 2 = 32 MHz, as the demo -> 32e6 / (1344 * 635) = 37.5 Hz refresh. Raising it costs
 * SDRAM bandwidth (scan-out is 2 bytes/pixel); try 192/5/1 = 38.4 MHz (45 Hz) once things work. */
#define LCD_PLLSAIN 192
#define LCD_PLLSAIR 3
#define LCD_PLLSAIDIVR RCC_PLLSAIDIVR_2

/* ---- SDRAM (IS42S16400J: 4 banks x 1M x 16 bit = 8 MB) ----------------------------------- */
#define SDRAM_BASE 0xD0000000u              /* FMC SDRAM bank 2: SDNE1 = PH6, SDCKE1 = PH7 */
#define SDRAM_SIZE (8u * 1024 * 1024)

typedef struct { GPIO_TypeDef *port; uint16_t pins; uint8_t af; } board_pin_group_t;

/* FMC SDRAM: D0-15, A0-11, BA0-1, NBL0-1, SDCLK, SDNCAS, SDNRAS, SDNWE (PH5), SDNE1, SDCKE1. */
extern const board_pin_group_t board_sdram_pins[];
/* LTDC: all 24 colour lines + CLK/HSYNC/VSYNC/DE (the layer is RGB565; the LTDC widens it). */
extern const board_pin_group_t board_ltdc_pins[];
extern const int board_sdram_pin_groups, board_ltdc_pin_groups;

/* PA3: the demo drives it low before starting the LCD (its unused BSP code would set it high).
 * Kept as the demo has it; flip LCD_BL_LEVEL if the backlight stays dark. */
#define LCD_BL_PORT   GPIOA
#define LCD_BL_PIN    GPIO_PIN_3
#define LCD_BL_LEVEL  GPIO_PIN_RESET
