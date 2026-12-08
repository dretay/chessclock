/* Pin tables for board/open746i_c.h, from the Waveshare demo's Src/fmc.c and Src/ltdc.c. */
#include "open746i_c.h"

const board_pin_group_t board_sdram_pins[] = {
    { GPIOD, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_14 | GPIO_PIN_15, GPIO_AF12_FMC },
    { GPIOE, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_7 | GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11
           | GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15, GPIO_AF12_FMC },
    { GPIOF, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_11
           | GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15, GPIO_AF12_FMC },
    { GPIOG, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_8 | GPIO_PIN_15, GPIO_AF12_FMC },
    { GPIOH, GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7, GPIO_AF12_FMC },
};

const board_pin_group_t board_ltdc_pins[] = {
    { GPIOB, GPIO_PIN_1, GPIO_AF9_LTDC },                                    /* R6 */
    { GPIOC, GPIO_PIN_0, GPIO_AF14_LTDC },                                   /* R5 */
    { GPIOD, GPIO_PIN_6, GPIO_AF14_LTDC },                                   /* B2 */
    { GPIOE, GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6, GPIO_AF14_LTDC },         /* B0 G0 G1 */
    { GPIOF, GPIO_PIN_10, GPIO_AF14_LTDC },                                  /* DE */
    { GPIOG, GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_11 | GPIO_PIN_12, GPIO_AF14_LTDC }, /* R7 CLK B3 B1 */
    { GPIOG, GPIO_PIN_10, GPIO_AF9_LTDC },                                   /* G3 */
    { GPIOH, GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_13 | GPIO_PIN_15,
             GPIO_AF14_LTDC },                                               /* R0 R1 R2 R3 R4 G2 G4 */
    { GPIOI, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7
           | GPIO_PIN_9 | GPIO_PIN_10, GPIO_AF14_LTDC },                     /* G5 G6 G7 B4-B7 VSYNC HSYNC */
};

const int board_sdram_pin_groups = sizeof board_sdram_pins / sizeof board_sdram_pins[0];
const int board_ltdc_pin_groups = sizeof board_ltdc_pins / sizeof board_ltdc_pins[0];
