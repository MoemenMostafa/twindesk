// Small HID report-descriptor parser shared by the ESP32 (Bluetooth devices) and RP2040-A (wired devices).
//
// It finds only what a keyboard-and-mouse switch needs: keyboard modifiers and keys (array or NKRO
// bitmap), mouse buttons, relative X/Y, wheel, horizontal pan, and consumer (media) keys.
// Everything else in a descriptor (vendor pages, gamepads, battery, LEDs) is skipped.

#ifndef HID_PARSER_H
#define HID_PARSER_H

#include <stdbool.h>
#include <stdint.h>

#define HIDP_MAX_REPORTS        8
#define HIDP_MAX_CONSUMER_BITS  16

typedef struct {
    uint16_t bit;      // bit offset inside the report (after the report-ID byte)
    uint8_t size;      // bits
    bool is_signed;    // logical minimum < 0
    bool present;
} hidp_field_t;

typedef struct {
    uint8_t id;                     // report ID, 0 when the descriptor uses none

    // keyboard
    hidp_field_t mods;              // 8 one-bit fields packed: modifier bit n at mods.bit + n
    uint8_t mods_first;             // usage of the first modifier bit (normally 0xE0)
    uint8_t mods_count;
    hidp_field_t key_array;         // key_array.size bits per slot
    uint8_t key_count;
    uint8_t key_min;                // usage = key_min + value - key_logical_min
    int32_t key_logical_min;
    hidp_field_t key_bitmap;        // NKRO: one bit per usage
    uint16_t bitmap_first;
    uint16_t bitmap_count;

    // mouse
    hidp_field_t buttons;           // one bit per button, up to 8 used
    uint8_t button_count;
    hidp_field_t x, y, wheel, pan;

    // consumer
    hidp_field_t cons_array;        // array of 16-bit-ish usages
    uint16_t cons_min;
    int32_t cons_logical_min;
    uint8_t cons_count;
    uint16_t cons_bit_usage[HIDP_MAX_CONSUMER_BITS]; // variable bits (volume up, mute...)
    uint16_t cons_bit_offset[HIDP_MAX_CONSUMER_BITS];
    uint8_t cons_bits;

    uint16_t total_bits;
} hidp_report_t;

typedef struct {
    hidp_report_t reports[HIDP_MAX_REPORTS];
    uint8_t count;
    bool uses_ids;
} hidp_layout_t;

typedef struct {
    bool has_kbd, has_mouse, has_consumer;
    uint8_t mods;
    uint8_t keys[6];
    uint8_t buttons;
    int16_t dx, dy;
    int8_t wheel, pan;
    uint16_t consumer;   // 0 = nothing pressed
} hidp_result_t;

// Returns true when at least one keyboard, mouse or consumer report was found.
bool hidp_parse(const uint8_t *desc, uint16_t len, hidp_layout_t *out);

// data/len must NOT include the report-ID byte; pass the ID separately (0 if none).
// Returns false when the report ID is unknown or the report holds nothing useful.
bool hidp_process(const hidp_layout_t *lay, uint8_t report_id, const uint8_t *data, uint16_t len,
                  hidp_result_t *res);

// Fallback layouts for devices in HID boot protocol (no descriptor needed).
void hidp_boot_keyboard(hidp_layout_t *out);
void hidp_boot_mouse(hidp_layout_t *out);

#endif
