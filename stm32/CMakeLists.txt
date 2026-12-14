cmake_minimum_required(VERSION 3.22)
# Countdown on the Waveshare Open746I-C (STM32F746IGT6). See README.md.
#   cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake [-DWITH_DISPLAY=ON]
project(countdown_f746 C ASM)

set(APP clock CACHE STRING "clock: the LVGL flip clock (src/); cruise: the cruise countdown on vacfx (src/cruise/)")
option(WITH_DISPLAY "clock: drive SDRAM + LTDC (else render only)" OFF)
option(USE_DMA2D "Let LVGL use the DMA2D accelerator" ON)

set(TP ${CMAKE_SOURCE_DIR}/third_party)
foreach(d cmsis-core cmsis-f7 hal-f7 rtt lvgl)
    if(NOT EXISTS ${TP}/${d})
        message(FATAL_ERROR "third_party/${d} missing: run tools/fetch_deps.sh")
    endif()
endforeach()

set(CPU -mcpu=cortex-m7 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard)
add_compile_options(${CPU} -O2 -g3 -ffunction-sections -fdata-sections -Wall
                    $<$<COMPILE_LANGUAGE:ASM>:-x$<SEMICOLON>assembler-with-cpp>)
add_compile_definitions(STM32F746xx USE_HAL_DRIVER LV_CONF_INCLUDE_SIMPLE SEGGER_RTT_SECTION=".rtt" BUFFER_SIZE_UP=16384 BUFFER_SIZE_DOWN=128
                        $<$<BOOL:${WITH_DISPLAY}>:WITH_DISPLAY=1>
                        USE_DMA2D=$<BOOL:${USE_DMA2D}>)
include_directories(src board
                    ${TP}/cmsis-core/Include ${TP}/cmsis-f7/Include ${TP}/hal-f7/Inc
                    ${TP}/rtt/RTT ${TP}/rtt/Config ${TP}/lvgl)

# ST HAL: every driver; the modules not enabled in stm32f7xx_hal_conf.h compile to nothing.
file(GLOB HAL_SRC ${TP}/hal-f7/Src/*.c)
list(FILTER HAL_SRC EXCLUDE REGEX "_template\\.c$")
add_library(hal STATIC ${HAL_SRC})
target_compile_options(hal PRIVATE -w)

if(APP STREQUAL "cruise")
    # the cruise: the Linux app's drawing engine, built for the MCU, and a C port of its countdown loop
    set(VACFX ${CMAKE_SOURCE_DIR}/../apps/system/fx/vacfx.c)
    file(GLOB CRUISE_SRC src/cruise/*.c)
    add_executable(cruise.elf ${CRUISE_SRC} ${VACFX} src/hw/hw_display.c src/hw/hw_present.c src/hw/hw_touch.c
        src/hw/hw_rtc.c board/open746i_c.c
        ${TP}/cmsis-f7/Source/Templates/gcc/startup_stm32f746xx.s
        ${TP}/cmsis-f7/Source/Templates/system_stm32f7xx.c
        ${TP}/rtt/RTT/SEGGER_RTT.c ${TP}/rtt/RTT/SEGGER_RTT_printf.c
        ${TP}/rtt/RTT/SEGGER_RTT_ASM_ARMv7M.S)
    set_source_files_properties(${VACFX} PROPERTIES COMPILE_OPTIONS "-O3;-Wno-unused-function;-Wno-unused-variable")
    target_compile_definitions(cruise.elf PRIVATE VACFX_MCU VFX_PIX16)
    target_include_directories(cruise.elf PRIVATE src/cruise src)
    target_link_libraries(cruise.elf hal m)
    target_link_options(cruise.elf PRIVATE ${CPU} -T${CMAKE_SOURCE_DIR}/ld/stm32f746ig.ld -u _printf_float
        -Wl,--gc-sections -Wl,-Map=cruise.map -Wl,--print-memory-usage --specs=nano.specs --specs=nosys.specs)
    add_custom_command(TARGET cruise.elf POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary cruise.elf cruise.bin
        COMMAND ${CMAKE_SIZE} cruise.elf
        # flash above 128 KB holds the cards (src/cruise/cruise_mem.h)
        COMMAND sh ${CMAKE_SOURCE_DIR}/tools/check_size.sh cruise.bin 131072)
    return()
endif()

set(KIDFX_APPS butterfly tree build marbles voxel wacky pinball)   # (the kids' apps on fx/kidfx.c, the per-frame drawing they share)
if(APP STREQUAL "antfarm" OR APP STREQUAL "aquarium" OR APP STREQUAL "origami" OR APP STREQUAL "sky" OR APP STREQUAL "chess" OR APP STREQUAL "cubes" OR APP IN_LIST KIDFX_APPS)
    # a kids' app: its C version (apps/APP/c/) and its per-frame drawing (apps/APP/fx/, built with its port flag: the
    # rows that change go to src/kids/port.c), on the kit (kit/: Pillow's shapes, the DejaVu fonts, Settings' pages)
    set(KAPP ${CMAKE_SOURCE_DIR}/../apps/${APP})
    set(KIT ${CMAKE_SOURCE_DIR}/../kit)
    if(APP STREQUAL "antfarm")
        execute_process(COMMAND python3 ${KAPP}/c/make_facts.py)
        set(KFX ${KAPP}/fx/antfx.c)
        set(KFX_DEFS "AFX_PORT;AFX_OV_ROWS=96")
    elseif(APP STREQUAL "aquarium")
        set(KFX ${KAPP}/fx/aquafx.c)
        set(KFX_DEFS "AQ_PORT;AQ_BAND_ROWS=40")
    elseif(APP STREQUAL "marbles")
        set(KFX ${KAPP}/fx/marblefx.c)            # (it includes kidfx.c)
        set(KFX_DEFS "KFX_PORT")
    elseif(APP STREQUAL "origami")
        set(KFX ${KAPP}/fx/origamifx.c)
        set(KFX_DEFS "OFX_PORT")
    elseif(APP STREQUAL "sky")
        set(KFX ${KAPP}/fx/skyfx.c)
        set(KFX_DEFS "SFX_PORT")
    elseif(APP STREQUAL "chess")
        set(KFX ${KAPP}/fx/chessfx.c)
        set(KFX_DEFS "CFX_PORT")
    elseif(APP STREQUAL "cubes")
        set(KFX ${KAPP}/fx/cubefx.c)
        set(KFX_DEFS "CFX_PORT")
    elseif(APP STREQUAL "pinball")
        set(KFX ${KAPP}/fx/pinballfx.c)           # (it includes the marble run's marblefx.c, and that kidfx.c)
        set(KFX_DEFS "KFX_PORT")
    else()
        set(KFX ${KAPP}/fx/kidfx.c)
        set(KFX_DEFS "KFX_PORT")
    endif()
    set(KAPP_EXTRA)
    if(APP STREQUAL "wacky")
        set(KAPP_EXTRA ${KAPP}/c/parts.c)
    elseif(APP STREQUAL "origami")
        set(KAPP_EXTRA ${KAPP}/c/models.c)
    elseif(APP STREQUAL "sky")
        set(KAPP_EXTRA ${KAPP}/c/skydata.c)
    elseif(APP STREQUAL "chess")
        set(KAPP_EXTRA ${KAPP}/c/games.c)
    elseif(APP STREQUAL "cubes")
        # (the 3x3 only, CUBES_ONLY3: the other puzzles' tables don't fit the flash; this board checks the port)
        set(KAPP_EXTRA ${KAPP}/c/puz.c ${KAPP}/c/cube.c ${KAPP}/c/solve3.c)
    endif()
    file(GLOB KIDS_SRC src/kids/*.c)
    add_executable(${APP}.elf ${KIDS_SRC} ${KAPP}/c/${APP}.c ${KAPP_EXTRA} ${KFX}
        ${KIT}/kit.c ${KIT}/draw.c ${KIT}/text.c ${KIT}/json.c ${KIT}/fonts/dejavu.c
        src/hw/hw_display.c src/hw/hw_present.c src/hw/hw_touch.c src/hw/hw_rtc.c board/open746i_c.c
        ${TP}/cmsis-f7/Source/Templates/gcc/startup_stm32f746xx.s
        ${TP}/cmsis-f7/Source/Templates/system_stm32f7xx.c
        ${TP}/rtt/RTT/SEGGER_RTT.c ${TP}/rtt/RTT/SEGGER_RTT_printf.c
        ${TP}/rtt/RTT/SEGGER_RTT_ASM_ARMv7M.S)
    set_source_files_properties(${KFX} ${KIT}/draw.c PROPERTIES COMPILE_OPTIONS "-O3")
    set_source_files_properties(${KFX} PROPERTIES COMPILE_DEFINITIONS "${KFX_DEFS}")
    # (KIT_STRIP_ROWS: pictures drawn twice the size a strip at a time, kit/draw.c's k_draw_half: a whole one doesn't fit)
    target_compile_definitions(${APP}.elf PRIVATE KIDS_APP="${APP}" KIDS_MAIN=${APP}_main KIT_STRIP_ROWS=24)
    target_include_directories(${APP}.elf PRIVATE src/kids src ${KIT} ${KAPP}/c ${KAPP}/fx)
    if(APP STREQUAL "cubes")
        target_compile_definitions(${APP}.elf PRIVATE CUBES_ONLY3)
    endif()
    target_link_libraries(${APP}.elf hal m)
    target_link_options(${APP}.elf PRIVATE ${CPU} -T${CMAKE_SOURCE_DIR}/ld/stm32f746ig.ld -u _printf_float
        -Wl,--gc-sections -Wl,-Map=${APP}.map -Wl,--print-memory-usage --specs=nano.specs --specs=nosys.specs)
    add_custom_command(TARGET ${APP}.elf POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary ${APP}.elf ${APP}.bin
        COMMAND ${CMAKE_SIZE} ${APP}.elf
        # (the app's files are in the flash from 512 KB: src/kids/kids_mem.h)
        COMMAND sh ${CMAKE_SOURCE_DIR}/tools/check_size.sh ${APP}.bin 524288)
    return()
endif()

file(GLOB_RECURSE LVGL_SRC ${TP}/lvgl/src/*.c)
add_library(lvgl STATIC ${LVGL_SRC})
target_compile_options(lvgl PRIVATE -w)

file(GLOB APP_SRC src/*.c src/fonts/*.c board/*.c)
if(EXISTS ${CMAKE_SOURCE_DIR}/src/fonts/font_card_150.c)
    add_compile_definitions(HAVE_CARD_FONT=1)
endif()
add_executable(countdown.elf ${APP_SRC} src/hw/hw_display.c
    ${TP}/cmsis-f7/Source/Templates/gcc/startup_stm32f746xx.s
    ${TP}/cmsis-f7/Source/Templates/system_stm32f7xx.c
    ${TP}/rtt/RTT/SEGGER_RTT.c ${TP}/rtt/RTT/SEGGER_RTT_printf.c
    ${TP}/rtt/RTT/SEGGER_RTT_ASM_ARMv7M.S)
target_link_libraries(countdown.elf lvgl hal m)
target_link_options(countdown.elf PRIVATE ${CPU} -T${CMAKE_SOURCE_DIR}/ld/stm32f746ig.ld
    -Wl,--gc-sections -Wl,-Map=countdown.map -Wl,--print-memory-usage --specs=nano.specs --specs=nosys.specs)

add_custom_command(TARGET countdown.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary countdown.elf countdown.bin
    COMMAND ${CMAKE_SIZE} countdown.elf)
