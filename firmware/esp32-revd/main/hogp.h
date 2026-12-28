// BLE HID-over-GATT peripheral: one keyboard + absolute/relative mouse + media keys, bonded to
// up to two PCs that stay connected at the same time. Reports go to one host, picked by the caller.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_gap_ble_api.h"
#include "signal_stat.h"

#define HOGP_HOSTS 2

typedef void (*hogp_leds_cb_t)(int host, uint8_t leds);

typedef void (*hogp_setup_cb_t)(int host, const char *line);  // a line from the setup page

esp_err_t hogp_init(hogp_leds_cb_t leds_cb);
void hogp_set_setup_cb(hogp_setup_cb_t cb);            // C3 only: setup service writes
void hogp_smooth(int ms);                              // pointer smoothing delay, 0 = off           // after esp_bluedroid_enable()
void hogp_gap_event(esp_gap_ble_cb_event_t e, esp_ble_gap_cb_param_t *p);  // call from the GAP callback

bool hogp_ready(int host);                             // connected and encrypted
bool pclink_status_seen(void);                         // a PC status has arrived (one chip: the PCs are local, always true)
void hogp_kbd(int host, uint8_t mods, const uint8_t keys[6]);
void hogp_abs(int host, uint8_t buttons, uint16_t x, uint16_t y, int8_t wheel, int8_t pan);  // x, y 0..32767
void hogp_rel(int host, uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel, int8_t pan);
void hogp_consumer(int host, uint16_t usage);
void hogp_status(void);
void hogp_forget_all(void);
void hogp_list_bonds(void);        // numbered list of bonded PCs
void hogp_forget(int idx);         // forget one PC from that list
void hogp_setup_window(int secs);
void hogp_clip_test(int pc, int kb);  // bench: a made-up clipboard text of kb KB (0 = 100 B) as if PC pc copied it (C3 only)
// Right Ctrl + V: type the latest shared text into PC pc, by its layout (KEYMAP_US / KEYMAP_DE) and
// kind (Mac or not). C3 only; the single-chip build logs that it has no shared text.
void hogp_clip_type(int pc, uint8_t layout, bool mac);
// Two-chip, on the C3: every report the ESP32 sends for a PC passes here first (a key stops typing).
void hogp_clip_type_input(int pc, uint8_t rid, const uint8_t *d, uint8_t n);
void hogp_signal(const sig_sum_t *s);  // the last minute's signal, sent to the PCs' helpers (two chips)
void hogp_pair_window(int secs);   // a new PC may pair on a PC slot that had a PC, for secs (0 = close)
bool hogp_sec_req(const uint8_t *bda);  // a PC asks to pair (ESP_GAP_BLE_SEC_REQ_EVT): answers it, true = accepted
void hogp_resend_os(void);  // two chips: the C3 tells each PC's detected OS again ("os <name> auto")  // show the "Twindesk setup" device for the setup page; 0 = hide
