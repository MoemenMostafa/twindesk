// Two status LEDs on the ESP32: PC 1 and PC 2.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Which LEDs are lit: bit0 = PC 1, bit1 = PC 2. Pure.
//  - pairing: both blink together at 2 Hz (on 0..249 ms, off 250..499 ms), even with no PC;
//  - notice (status_led_notice): the active PC's LED flickers at 5 Hz (on 0..99 ms, off 100..199 ms);
//  - no PC status received from the C3 yet: off;
//  - otherwise the active PC's LED is lit only if that PC is ready (ready_bits bit n = PC n+1).
uint8_t status_led_bits(int active, uint8_t ready_bits, bool pairing, bool notice, bool status_seen, uint32_t now_ms);

// Flicker the active PC's LED for ms milliseconds: "look at the console" (Right Ctrl + S on a PC whose
// OS the switch doesn't know).
void status_led_notice(uint32_t ms);

// Starts the 50 ms task that drives CONFIG_KM_LED_PC1_GPIO / CONFIG_KM_LED_PC2_GPIO (no-op if
// CONFIG_KM_STATUS_LEDS is off).
void status_led_start(void);
