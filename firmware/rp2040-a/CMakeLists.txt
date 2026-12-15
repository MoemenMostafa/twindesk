cmake_minimum_required(VERSION 3.13)

# Needs PICO_SDK_PATH (SDK 2.x) and PICO_PIO_USB_PATH (https://github.com/sekigon-gonnoc/Pico-PIO-USB)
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
  set(KM_BOARD_ZERO 0)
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
project(twindesk_a C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

if(NOT DEFINED ENV{PICO_PIO_USB_PATH})
  message(FATAL_ERROR "Set PICO_PIO_USB_PATH to your Pico-PIO-USB checkout")
endif()
add_subdirectory($ENV{PICO_PIO_USB_PATH} pico_pio_usb)

set(FW ${CMAKE_CURRENT_LIST_DIR}/..)
add_executable(twindesk_a
  src/main.c
  src/km_core.c
  ${FW}/common/km_proto.c
  ${FW}/common/hid_parser.c
  ${FW}/rp2040-common/km_usb.c
  ${FW}/rp2040-common/km_rgb.c
  # TinyUSB's PIO-USB host driver
  ${PICO_TINYUSB_PATH}/src/portable/raspberrypi/pio_usb/hcd_pio_usb.c
)
target_include_directories(twindesk_a PRIVATE src ${FW}/common ${FW}/rp2040-common)
target_compile_definitions(twindesk_a PRIVATE PIO_USB_USE_TINYUSB KM_USB_PC=1 KM_BOARD_ZERO=${KM_BOARD_ZERO} KM_BOARD_REVB=${KM_BOARD_REVB} KM_BOARD_REVC=${KM_BOARD_REVC})
target_link_libraries(twindesk_a PRIVATE
  pico_stdlib pico_multicore pico_unique_id pico_flash hardware_uart
  pico_pio_usb tinyusb_device tinyusb_host tinyusb_board)
pico_add_extra_outputs(twindesk_a)
