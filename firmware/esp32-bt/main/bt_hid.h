// esp_hidh handling: connection table, report parsing, link events, pairing/forget/reconnect worker.
#ifndef BT_HID_H
#define BT_HID_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t bt_hid_init(void);   // after bt_gap_init(); sends the boot KM_T_BT_STATUS
void bt_hid_request_pair(void);   // non-blocking, handled by the worker task
void bt_hid_request_forget(void); // non-blocking, handled by the worker task
bool bt_hid_is_pairing(void);   // from the pairing status until the next one that is not KM_BT_PAIRING
void bt_hid_set_leds(uint8_t km_led_bits);
void bt_hid_vendor_hook(uint8_t src, uint16_t vendor);  // weak, called as a device opens (vendor 0: not known)
typedef enum { BT_HID_SLOT_OPEN, BT_HID_SLOT_CLOSE, BT_HID_SLOT_INPUT } bt_hid_slot_ev_t;
// Weak, called as a stored device opens, closes, and on every input report (INPUT with s_lock held).
// Must not block or call back into bt_hid.
void bt_hid_slot_hook(int slot, bt_hid_slot_ev_t ev);

#endif
