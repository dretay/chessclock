include(${CMAKE_CURRENT_LIST_DIR}/../apps.cmake)
set(MONO ${CMAKE_CURRENT_LIST_DIR}/../../package/modinstall/src/monocypher)
set(TABLE ${CMAKE_CURRENT_BINARY_DIR}/apps_table.c)
idf_component_register(
    SRCS main.c port.c display.c frame.c touch.c calibrate.c light.c rtc.c store.c assets.c wifi.c wifi_page.c http.c web.c remote.c
        band.c band_data.c c6.c release.c update.c update_page.c ${MONO}/monocypher.c ${MONO}/monocypher-ed25519.c ${TABLE} ${KIT_SRC}
    INCLUDE_DIRS . ${KIT} ${MONO} ${CMAKE_BINARY_DIR}
    PRIV_REQUIRES esp_lcd esp_driver_cam esp_driver_isp esp_mm ov02c10 espressif__esp_cam_sensor espressif__esp_sccb_intf esp_driver_gpio esp_driver_i2c esp_driver_ledc esp_hal_uart esp_hal_usb esp_partition esp_timer esp_rom esp_psram nvs_flash pthread
        esp_wifi esp_netif esp_event esp_http_client esp-tls mbedtls esp_http_server app_update esp_app_format esp_driver_jpeg
    EMBED_FILES ../../apps/system/web/index.html
    EMBED_TXTFILES ../../board/licheepi_nano/rootfs-overlay/etc/modules/trusted.keys)
if(CMAKE_BUILD_EARLY_EXPANSION)
    return()
endif()
app_table(${TABLE} ${KIDS_APPS} ${COUNTDOWN_APPS})
# (the shared C is checked by its own builds: here its warnings, errors in ESP-IDF, are off)
set_source_files_properties(${KIT_SRC} PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties(${KIT}/draw.c PROPERTIES COMPILE_OPTIONS "-O3;-w")
set_source_files_properties(frame.c PROPERTIES COMPILE_OPTIONS "-O3")

# Each app is linked into one object of which only its main is seen outside: the apps' own names clash (several have their
# own kidfx.c). Their variables go in PSRAM (.bss to .ext_ram.bss): only one app runs at a time.
foreach(A countdown ${KIDS_APPS})
    app_library(app_${A} ${A})
    target_compile_options(app_${A} PRIVATE -w -fno-data-sections -msmall-data-limit=0)
    set(KEEP ${A}_main)
    set(OBJ ${CMAKE_CURRENT_BINARY_DIR}/app_${A}.o)
    if(A STREQUAL "countdown")
        target_sources(app_countdown PRIVATE countdown_port.c fine_ui.c fetching.c ${CD}/fetch.c)
        target_include_directories(app_countdown PRIVATE ${CMAKE_CURRENT_LIST_DIR})
        set(KEEP countdown_app_main)
    endif()
    add_custom_command(OUTPUT ${OBJ}
        COMMAND ${CMAKE_LINKER} -r -o ${OBJ} $<TARGET_OBJECTS:app_${A}>
        COMMAND ${CMAKE_OBJCOPY} --keep-global-symbol=${KEEP} --rename-section .bss=.ext_ram.bss ${OBJ}
        DEPENDS app_${A} $<TARGET_OBJECTS:app_${A}> COMMAND_EXPAND_LISTS VERBATIM)
    set_source_files_properties(${OBJ} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    list(APPEND OBJS ${OBJ})
endforeach()
target_sources(${COMPONENT_LIB} PRIVATE ${OBJS})
