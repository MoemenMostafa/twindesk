// Bluetooth stack bring-up (controller + Bluedroid, dual mode), Just Works security for Classic
// and BLE, and the pairing scan. Compact rewrite of what ESP-IDF's esp_hid_host example
// (esp_hid_gap.c) does.
#ifndef BT_GAP_H
#define BT_GAP_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct {
    uint8_t bda[6];
    uint8_t transport;   // esp_hid_transport_t
    uint8_t addr_type;   // BLE address type
    int rssi;
} bt_scan_result_t;

typedef bool (*bt_scan_skip_fn)(const uint8_t bda[6]);

esp_err_t bt_gap_init(void);

// Blocking: Classic inquiry for Peripheral-class devices, then a BLE scan for HID advertisers,
// together about `seconds`. Returns the candidate with the strongest RSSI (skip() may exclude
// devices, e.g. ones already connected). Must not be called from a Bluetooth callback.
extern volatile bool bt_gap_ble_only;  // next pairing scan takes BLE devices only
extern volatile bool bt_gap_classic_only;  // next pairing scan takes Classic devices only
bool bt_gap_scan_best(uint32_t seconds, bt_scan_skip_fn skip, bt_scan_result_t *best);
bool bt_gap_ble_sec_req_hook(uint8_t *bda);  // weak: true = it answered a BLE pairing request itself

// Ask how strong a connected device's signal is; the answer comes to the hook. The stack answers one
// question at a time (Classic and BLE share it): leave a few seconds between two calls.
void bt_gap_read_signal(const uint8_t bda[6], uint8_t transport);
// Weak, called from a Bluetooth callback. Classic: dB outside the ideal range (0 = in it); BLE: dBm.
void bt_gap_signal_hook(const uint8_t bda[6], uint8_t transport, int value);

void bt_gap_remove_bond(const uint8_t bda[6], uint8_t transport);
void bt_gap_remove_all_bonds(void);

#endif
