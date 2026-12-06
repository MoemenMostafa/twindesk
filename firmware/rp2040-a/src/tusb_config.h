// TinyUSB config for RP2040-A: device on native USB (to PC 1), host on PIO-USB (the two USB-A ports).
#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#define CFG_TUSB_OS            OPT_OS_PICO
#define CFG_TUSB_MCU           OPT_MCU_RP2040

// rhport 0 = native USB controller (device), rhport 1 = PIO-USB (host)
#define CFG_TUD_ENABLED        1
#define BOARD_TUD_RHPORT       0
#define CFG_TUSB_RHPORT0_MODE  OPT_MODE_DEVICE

#define CFG_TUH_ENABLED        1
#define CFG_TUH_RPI_PIO_USB    1
#define BOARD_TUH_RHPORT       1
#define CFG_TUSB_RHPORT1_MODE  OPT_MODE_HOST

/* -------- device -------- */
#define CFG_TUD_ENDPOINT0_SIZE 64
#define CFG_TUD_HID            2      // keyboard + mouse/consumer
#define CFG_TUD_HID_EP_BUFSIZE 16
#define CFG_TUD_CDC            1      // ESP32 flashing bridge
#define CFG_TUD_CDC_RX_BUFSIZE 512
#define CFG_TUD_CDC_TX_BUFSIZE 512
#define CFG_TUD_MSC            0
#define CFG_TUD_MIDI           0
#define CFG_TUD_VENDOR         0

/* -------- host -------- */
#define CFG_TUH_ENUMERATION_BUFSIZE 512   // big enough for gaming-mouse config descriptors
#define CFG_TUH_HUB            1          // a hub on either port also works
#define CFG_TUH_DEVICE_MAX     (CFG_TUH_HUB ? 6 : 2)
#define CFG_TUH_HID            8          // HID interfaces across all devices (dongles often expose 3)
#define CFG_TUH_HID_EPIN_BUFSIZE  64
#define CFG_TUH_HID_EPOUT_BUFSIZE 8

#endif
