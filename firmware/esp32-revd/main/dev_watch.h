// Which stored keyboards and mice are connected, asleep or missing (for the PC lights' dark wink).
// The dw_* functions are pure and host-tested (tests/test_devwatch.c); the rest is ESP-IDF only.
//  - not seen since power-up: asleep (zero-initialised state);
//  - opened: connected;
//  - closed with its last input under 60 s ago: missing; 60 s or more ago, or no input since it
//    opened: asleep (it went to sleep, it will come back when touched);
//  - "input" is any report from the device (keys, mouse, consumer).
// Slots outside 0..DW_SLOTS-1 are ignored.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define DW_SLOTS     8          // == DEV_MAX (devices.h), checked in dev_watch.c
#define DW_ASLEEP_MS 60000u

typedef enum { DW_ASLEEP = 0, DW_CONNECTED, DW_MISSING } dw_state_t;

typedef struct {
    uint8_t state;              // dw_state_t
    bool had_input;             // since it last opened
    uint32_t last_input_ms;
} dw_slot_t;

typedef struct {
    dw_slot_t s[DW_SLOTS];
} dev_watch_t;

void dw_open(dev_watch_t *w, int slot);
void dw_input(dev_watch_t *w, int slot, uint32_t now_ms);
void dw_close(dev_watch_t *w, int slot, uint32_t now_ms);
dw_state_t dw_state(const dev_watch_t *w, int slot);
// True if a stored slot (bit n of stored_mask = slot n) is missing, or if nothing is stored.
bool dw_any_missing(const dev_watch_t *w, uint8_t stored_mask);

#ifdef ESP_PLATFORM
// Fed by bt_hid_slot_hook (defined in dev_watch.c).
bool dev_watch_missing(void);   // a stored keyboard/mouse is missing, or none is stored
void dev_watch_print(void);     // console: one line per stored keyboard/mouse with its state
#endif
