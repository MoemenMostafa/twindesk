# Edge KM Switch rev D, two-chip build: ESP32-C3 = BLE keyboard + mouse to PC 1 and PC 2.
# The ESP32 (esp32-revd, KM_PCS_VIA_C3) sends it finished reports over UART (km_proto).
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(km_c3_revd)
