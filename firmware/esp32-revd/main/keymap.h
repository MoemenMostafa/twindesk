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

// A dead key on that layout (German ^ and `, ~ on a German Mac): a Space after it types the
// character itself. Only meaningful for a character keymap() can type.
bool keymap_dead(uint8_t layout, bool mac, char c);

// Alt <-> GUI (Win/Cmd), left and right, in the modifier byte and in the key list (0xE2/0xE3 left
// Alt/GUI, 0xE6/0xE7 right): a PC keyboard's key next to the space bar then works as Cmd on a Mac.
void keymap_swap_alt_gui(uint8_t *mods, uint8_t keys[6]);

// An Apple keyboard (USB vendor ID 0x05AC, or Apple's Bluetooth company ID 0x004C as a Bluetooth
// keyboard reports it): Cmd is already next to its space bar, so it is never swapped.
bool keymap_apple_vendor(uint16_t vendor);
