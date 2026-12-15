// What the switch can type into a PC: a character to a modifier + HID usage, for the PC's keyboard
// layout (US or German) and kind (a Mac puts some characters on other keys). Used by Right Ctrl + S
// (km_glue.c), which types addresses and commands. Pure: host-tested (firmware/tests/test_keymap.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define KEYMAP_US 0
#define KEYMAP_DE 1

#define KEYMAP_SHIFT 0x02  // left Shift in the HID modifier byte
#define KEYMAP_OPT 0x04    // left Alt: Option on a Mac
#define KEYMAP_ALTGR 0x40  // right Alt: AltGr on a PC

// false: a character it can't type. An unknown layout types as US.
bool keymap(uint8_t layout, bool mac, char c, uint8_t *mods, uint8_t *code);
