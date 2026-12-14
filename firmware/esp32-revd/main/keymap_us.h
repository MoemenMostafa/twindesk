// What the switch can type into a PC, as a US keyboard: a character to a modifier + HID usage.
// Used by Right Ctrl + S (km_glue.c), which types addresses and commands. Pure: host-tested.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define KEYMAP_SHIFT 0x02  // left Shift in the HID modifier byte

bool keymap_us(char c, uint8_t *mods, uint8_t *code);  // false: a character it can't type
