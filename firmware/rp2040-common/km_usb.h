// USB device side shared by RP2040-A (PC 1) and RP2040-B (PC 2).
//
// Each PC sees the same composite device:
//   interface 0: boot keyboard (works in BIOS/UEFI), 8-byte reports, no report ID
//   interface 1: pointer + media keys with report IDs
//       ID 2  absolute mouse  [buttons, x lo, x hi, y lo, y hi, wheel, pan]   x/y 0..32767
//       ID 3  relative mouse  [buttons, dx, dy, wheel, pan]                    game mode
//       ID 4  consumer        [usage lo, usage hi]
//   (RP2040-A only) interfaces 2-3: CDC serial port used to flash the ESP32

#ifndef KM_USB_H
#define KM_USB_H

#include <stdbool.h>
#include <stdint.h>

#define KM_ITF_KBD    0
#define KM_ITF_MOUSE  1

#define KM_RID_ABS       2
#define KM_RID_REL       3
#define KM_RID_CONSUMER  4

void km_usb_init(void);
void km_usb_task(void);   // call often after tud_task(): drains the report queue

// Queue a report for this chip's PC. Absolute-mouse moves are merged while the queue is busy.
void km_usb_queue(uint8_t itf, uint8_t report_id, const uint8_t *data, uint8_t len);

void km_usb_kbd(uint8_t mods, const uint8_t keys[6]);
void km_usb_abs(uint8_t buttons, uint16_t x, uint16_t y, int8_t wheel, int8_t pan);
void km_usb_rel(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel, int8_t pan);
void km_usb_consumer(uint16_t usage);
void km_usb_release_all(void);

// Called when the PC changes its keyboard LEDs (Num/Caps/Scroll Lock). Override in the app.
void km_usb_leds_cb(uint8_t leds);

#endif
