// Rev D glue between the Bluetooth host (esp32-bt), km_core and the two-host BLE peripheral (hogp).
#pragma once
#include <stdint.h>
#include "esp_err.h"

esp_err_t km_glue_init(void);   // after bt_gap_init(), before bt_hid_init()
void km_glue_lock(void);        // wrap any km_core_* call made outside km_glue.c
void km_glue_unlock(void);
uint8_t km_glue_bt_state(void); // km_bt_state_t of the keyboard/mouse side
