/*
 * The driver's build options: Espressif's esp_cam_sensor takes these from Kconfig, which has no OV02C10. Here: one lane,
 * 1288x728 (a centre crop of 1080p, 30 fps), the only mode this board's camera is known to work in.
 */
#pragma once
#include "sdkconfig.h"

#define CONFIG_CAMERA_OV02C10 1
#define CONFIG_CAMERA_OV02C10_ABSOLUTE_GAIN_LIMIT 66016
#define CONFIG_CAMERA_OV02C10_MIPI_RAW10_1288X728_30FPS 1
#define CONFIG_CAMERA_OV02C10_MIPI_IF_FORMAT_INDEX_DEFAULT 0
/* (not in esp_cam_sensor's table of sensors to look for: main/light.c asks for it by name) */
#define OV02C10_HMIRROR 0
#define OV02C10_VFLIP 0
