cmake_minimum_required(VERSION 3.13)

# Needs PICO_SDK_PATH (SDK 2.x)
set(PICO_BOARD pico CACHE STRING "")
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(edge_km_b C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

set(FW ${CMAKE_CURRENT_LIST_DIR}/..)
add_executable(edge_km_b
  src/main.c
  ${FW}/common/km_proto.c
  ${FW}/rp2040-common/km_usb.c
)
target_include_directories(edge_km_b PRIVATE src ${FW}/common ${FW}/rp2040-common)
target_compile_definitions(edge_km_b PRIVATE KM_USB_PRODUCT="Edge KM Switch (PC 2)")
target_link_libraries(edge_km_b PRIVATE pico_stdlib pico_unique_id hardware_uart tinyusb_device tinyusb_board)
pico_add_extra_outputs(edge_km_b)
