cmake_minimum_required(VERSION 3.13)

# Needs PICO_SDK_PATH (SDK 2.x)
# KM_BOARD: pico = PCB rev A / Raspberry Pi Pico breadboard, zero = Waveshare RP2040-Zero breadboard,
#           revb = PCB rev B (RP2040-Zero modules on the hand-reflow carrier),
#           revc = PCB rev C (bare RP2040s like rev A, side USB-C, no USB-A power switch)
set(KM_BOARD pico CACHE STRING "pico, zero, revb or revc")
set(KM_BOARD_REVB 0)
set(KM_BOARD_REVC 0)
if(KM_BOARD STREQUAL "zero")
  set(PICO_BOARD waveshare_rp2040_zero CACHE STRING "" FORCE)
  set(KM_BOARD_ZERO 1)
elseif(KM_BOARD STREQUAL "revb")
  set(PICO_BOARD waveshare_rp2040_zero CACHE STRING "" FORCE)
  set(KM_BOARD_ZERO 1)
  set(KM_BOARD_REVB 1)
elseif(KM_BOARD STREQUAL "revc")
  set(PICO_BOARD pico CACHE STRING "")
  set(KM_BOARD_ZERO 0)
  set(KM_BOARD_REVC 1)
else()
  set(PICO_BOARD pico CACHE STRING "")
  set(KM_BOARD_ZERO 0)
endif()
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(twindesk_b C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

set(FW ${CMAKE_CURRENT_LIST_DIR}/..)
add_executable(twindesk_b
  src/main.c
  ${FW}/common/km_proto.c
  ${FW}/rp2040-common/km_usb.c
  ${FW}/rp2040-common/km_rgb.c
)
target_include_directories(twindesk_b PRIVATE src ${FW}/common ${FW}/rp2040-common)
target_compile_definitions(twindesk_b PRIVATE KM_USB_PC=2 KM_BOARD_ZERO=${KM_BOARD_ZERO} KM_BOARD_REVB=${KM_BOARD_REVB})
target_link_libraries(twindesk_b PRIVATE pico_stdlib pico_unique_id hardware_uart tinyusb_device tinyusb_board)
pico_add_extra_outputs(twindesk_b)
