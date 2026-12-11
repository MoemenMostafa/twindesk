// Persistent list of paired Bluetooth devices (NVS). Slot index 0..7 is fixed per device and
// gives the source id KM_SRC_BT(slot) on the link.
#ifndef DEVICES_H
#define DEVICES_H

#include <stdbool.h>
#include <stdint.h>

#define DEV_MAX       8
#define DEV_NAME_LEN  32

typedef struct {
    uint8_t used;
    uint8_t bda[6];
    uint8_t transport;   // esp_hid_transport_t (ESP_HID_TRANSPORT_BT / _BLE)
    uint8_t addr_type;   // esp_ble_addr_type_t, BLE only
    char name[DEV_NAME_LEN];
} dev_rec_t;

void devices_init(void);                         // loads the list from NVS (nvs_flash_init done before)
bool devices_get(int slot, dev_rec_t *out);      // copy of a used slot
int devices_find(const uint8_t bda[6]);          // slot or -1
// Adds or updates a device and saves it if anything changed. addr_type < 0 keeps the stored value
// (0 = public for a new record); an empty/NULL name keeps the stored one. Returns slot or -1 if full.
int devices_add(const uint8_t bda[6], uint8_t transport, int addr_type, const char *name);
void devices_clear(void);
void devices_remove(int slot);                    // forget one slot (bond removal is the caller's)
int devices_count(void);

#endif
