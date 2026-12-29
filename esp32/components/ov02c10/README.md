# OV02C10

The camera sensor of the Guition JC8012P4A1, for `esp_cam_sensor`. Used only to measure the room's light
(`main/light.c`); no picture is kept or sent.

The driver is Guition's, from their `video_lcd_display` demo for this board (a copy of Espressif's `esp_cam_sensor`
0.9.0's OV02C10 driver), as published, with only the 1288x728 one-lane table, in
github.com/chickymonkey/camera_OV02C10_component. Apache License 2.0
(www.apache.org/licenses/LICENSE-2.0), (c) 2024-2025 Espressif Systems (Shanghai) CO LTD: the notices are kept in each
file. Changed here: `ov02c10_config.h` (written for this build), the files laid out as an ESP-IDF component.
