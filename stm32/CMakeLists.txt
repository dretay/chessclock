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
set(KIDS_ALL antfarm aquarium origami sky chess cubes ${KIDFX_APPS})
# APP=kids: several apps in one firmware (KIDS_APPS, a ;-list), the Apps page (kit/system.c) switching between them
set(KIDS_APPS "cubes;antfarm;aquarium;origami;marbles" CACHE STRING "the apps in APP=kids's firmware")
if(APP STREQUAL "kids")
    set(KAPPS ${KIDS_APPS})
elseif(APP IN_LIST KIDS_ALL)
    set(KAPPS ${APP})
endif()
if(KAPPS)
    # Each app: its C version (apps/A/c/) and its per-frame drawing (apps/A/fx/, built with its port flag: the rows that
    # change go to src/kids/port.c), linked into one object, kidsapp_A.o (kidsone_A.o alone), of which only A_main is seen outside (so two
    # apps' names never meet: several have their own kidfx.c). Its variables go in SDRAM (ld/stm32f746ig.ld's
    # .kids_apps: they don't all fit the 320 KB of RAM, and only one app runs at a time). On the kit (kit/: Pillow's
    # shapes, the DejaVu fonts, Settings' pages, the system's pages).
    set(KIT ${CMAKE_SOURCE_DIR}/../kit)
    set(APP_OBJS)
    # (one app alone: its object kidsone_A.o, which .kids_apps doesn't take: its variables stay in RAM, the faster)
    list(LENGTH KAPPS NAPPS)
    set(OBJ kidsapp)
    if(NAPPS EQUAL 1)
        set(OBJ kidsone)
    endif()
    set(TABLE_DECL "")
    set(TABLE_ROWS "")
    foreach(A ${KAPPS})
        set(KAPP ${CMAKE_SOURCE_DIR}/../apps/${A})
        set(KFX_DEFS "KFX_PORT")
        set(KFX ${KAPP}/fx/kidfx.c)
        if(A STREQUAL "antfarm")
            execute_process(COMMAND python3 ${KAPP}/c/make_facts.py)
            set(KFX ${KAPP}/fx/antfx.c)
            set(KFX_DEFS "AFX_PORT;AFX_OV_ROWS=96")
        elseif(A STREQUAL "aquarium")
            set(KFX ${KAPP}/fx/aquafx.c)
            set(KFX_DEFS "AQ_PORT;AQ_BAND_ROWS=40")
        elseif(A STREQUAL "marbles")
            set(KFX ${KAPP}/fx/marblefx.c)            # (it includes kidfx.c)
        elseif(A STREQUAL "origami")
            set(KFX ${KAPP}/fx/origamifx.c)
            set(KFX_DEFS "OFX_PORT")
        elseif(A STREQUAL "sky")
            set(KFX ${KAPP}/fx/skyfx.c)
            set(KFX_DEFS "SFX_PORT")
        elseif(A STREQUAL "chess")
            set(KFX ${KAPP}/fx/chessfx.c)
            set(KFX_DEFS "CFX_PORT")
        elseif(A STREQUAL "cubes")
            set(KFX ${KAPP}/fx/cubefx.c)
            set(KFX_DEFS "CFX_PORT")
        elseif(A STREQUAL "pinball")
            set(KFX ${KAPP}/fx/pinballfx.c)           # (it includes the marble run's marblefx.c, and that kidfx.c)
        endif()
        set(KAPP_EXTRA)
        if(A STREQUAL "wacky")
            set(KAPP_EXTRA ${KAPP}/c/parts.c)
        elseif(A STREQUAL "origami")
            set(KAPP_EXTRA ${KAPP}/c/models.c)
        elseif(A STREQUAL "sky")
            set(KAPP_EXTRA ${KAPP}/c/skydata.c)
        elseif(A STREQUAL "chess")
            set(KAPP_EXTRA ${KAPP}/c/games.c)
        elseif(A STREQUAL "cubes")
            # (the 3x3 only, CUBES_ONLY3: the other puzzles' tables don't fit the flash; this board checks the port)
            set(KAPP_EXTRA ${KAPP}/c/puz.c ${KAPP}/c/cube.c ${KAPP}/c/solve3.c)
        endif()
        add_library(kidsapp_${A}_src OBJECT ${KAPP}/c/${A}.c ${KAPP_EXTRA} ${KFX})
        set_source_files_properties(${KFX} TARGET_DIRECTORY kidsapp_${A}_src PROPERTIES COMPILE_OPTIONS "-O3" COMPILE_DEFINITIONS "${KFX_DEFS}")
        # (KIT_STRIP_ROWS: pictures drawn twice the size a strip at a time, kit/draw.c's k_draw_half: a whole one doesn't fit)
        target_compile_definitions(kidsapp_${A}_src PRIVATE KIDS_APP="${A}" KIT_STRIP_ROWS=24)
        if(A STREQUAL "cubes")
            target_compile_definitions(kidsapp_${A}_src PRIVATE CUBES_ONLY3)
        endif()
        target_include_directories(kidsapp_${A}_src PRIVATE src/kids src ${KIT} ${KAPP}/c ${KAPP}/fx)
        target_link_libraries(kidsapp_${A}_src PRIVATE hal)
        add_custom_command(OUTPUT ${OBJ}_${A}.o
            COMMAND ${CMAKE_C_COMPILER} ${CPU} -nostdlib -r -o ${OBJ}_${A}.o $<TARGET_OBJECTS:kidsapp_${A}_src>
            COMMAND ${CMAKE_OBJCOPY} --keep-global-symbol=${A}_main ${OBJ}_${A}.o
            DEPENDS kidsapp_${A}_src $<TARGET_OBJECTS:kidsapp_${A}_src> COMMAND_EXPAND_LISTS VERBATIM)
        list(APPEND APP_OBJS ${CMAKE_CURRENT_BINARY_DIR}/${OBJ}_${A}.o)
        file(READ ${KAPP}/app.json MANIFEST)
        string(JSON NAME GET "${MANIFEST}" name)
        string(APPEND TABLE_DECL "int ${A}_main(void);\n")
        string(APPEND TABLE_ROWS "    { \"${A}\", \"${NAME}\", ${A}_main },\n")
    endforeach()
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/kids_apps.c.new "/* the apps in this firmware (CMakeLists.txt writes it) */\n#include \"kids_apps.h\"\n${TABLE_DECL}const kids_app_t KIDS_APPS[] = {\n${TABLE_ROWS}};\nconst int KIDS_NAPPS = ${NAPPS};\n")
    configure_file(${CMAKE_CURRENT_BINARY_DIR}/kids_apps.c.new ${CMAKE_CURRENT_BINARY_DIR}/kids_apps.c COPYONLY)
    set_source_files_properties(${APP_OBJS} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    file(GLOB KIDS_SRC src/kids/*.c)
    add_executable(${APP}.elf ${KIDS_SRC} ${CMAKE_CURRENT_BINARY_DIR}/kids_apps.c ${APP_OBJS}
        ${KIT}/kit.c ${KIT}/draw.c ${KIT}/text.c ${KIT}/json.c ${KIT}/system.c ${KIT}/fonts/dejavu.c
        src/hw/hw_display.c src/hw/hw_present.c src/hw/hw_touch.c src/hw/hw_rtc.c board/open746i_c.c
        ${TP}/cmsis-f7/Source/Templates/gcc/startup_stm32f746xx.s
        ${TP}/cmsis-f7/Source/Templates/system_stm32f7xx.c
        ${TP}/rtt/RTT/SEGGER_RTT.c ${TP}/rtt/RTT/SEGGER_RTT_printf.c
        ${TP}/rtt/RTT/SEGGER_RTT_ASM_ARMv7M.S)
    set_source_files_properties(${KIT}/draw.c PROPERTIES COMPILE_OPTIONS "-O3")
    target_compile_definitions(${APP}.elf PRIVATE KIT_STRIP_ROWS=24)
    target_include_directories(${APP}.elf PRIVATE src/kids src ${KIT})
    target_link_libraries(${APP}.elf hal m)
    target_link_options(${APP}.elf PRIVATE ${CPU} -T${CMAKE_SOURCE_DIR}/ld/stm32f746ig.ld -u _printf_float
        -Wl,--gc-sections -Wl,-Map=${APP}.map -Wl,--print-memory-usage --specs=nano.specs --specs=nosys.specs)
    add_custom_command(TARGET ${APP}.elf POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary ${APP}.elf ${APP}.bin
        COMMAND ${CMAKE_SIZE} ${APP}.elf
        # (the apps' files are in the flash from 512 KB: src/kids/kids_mem.h)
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
