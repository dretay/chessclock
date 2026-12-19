# The frame's apps on the ESP32-P4 board (Guition JC8012P4A1). See README.md; tools/build.sh builds it.
cmake_minimum_required(VERSION 3.22)
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
file(STRINGS ${CMAKE_CURRENT_LIST_DIR}/VERSION PROJECT_VER LIMIT_COUNT 1)
project(clock)
