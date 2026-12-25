// Two status LEDs on the ESP32: PC 1 and PC 2.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Which LEDs are lit: bit0 = PC 1, bit1 = PC 2. Pure. First match wins:
//  - pairing: both blink together at 2 Hz (on 0..249 ms, off 250..499 ms), even with no PC status;
//  - active not 0 or 1: both off;
//  - notice (status_led_notice): the active PC's light flickers at 5 Hz (on 0..99 ms, off 100..199 ms);
//    the other light follows the rules below;
//  - no fresh PC status from the C3: off;
//  - a PC that is not ready (ready_bits bit n = PC n+1): slow blink, on 0..499 ms of every 2 s, both
//    in phase;
//  - the active PC, ready: on; with dev_missing (a keyboard or mouse dropped while in use) a dark
//    wink, off 1700..1999 ms of every 2 s;
//  - the other PC, ready: off.
uint8_t status_led_bits(int active, uint8_t ready_bits, bool pairing, bool notice, bool status_seen, bool dev_missing,
                        uint32_t now_ms);

// Flicker the active PC's LED for ms milliseconds: "look at the console" (Right Ctrl + S on a PC whose
// OS the switch doesn't know).
void status_led_notice(uint32_t ms);

// Starts the 50 ms task that drives CONFIG_KM_LED_PC1_GPIO / CONFIG_KM_LED_PC2_GPIO (no-op if
// CONFIG_KM_STATUS_LEDS is off).
void status_led_start(void);
