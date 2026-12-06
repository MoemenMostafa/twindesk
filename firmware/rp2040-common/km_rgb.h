// One on-board WS2812 RGB LED (Waveshare RP2040-Zero, GP16), bit-banged.
//
// PIO is left alone because RP2040-A's PIO-USB host needs it. One frame is 24 bits, about 30 us
// with interrupts off, and it is only sent when the colour changes.
#ifndef KM_RGB_H
#define KM_RGB_H

#include <stdint.h>

void km_rgb_init(unsigned pin);
// Brightness is applied inside: pass full-scale colours. Repeated calls with the same colour are free.
void km_rgb_set(uint8_t r, uint8_t g, uint8_t b);

#endif
