// "Twindesk setup": the BLE device the setup page connects to (two-chip build, on the ESP32).
#pragma once
#include "esp_err.h"
#include "esp_gap_ble_api.h"

esp_err_t setup_dev_init(void);   // after Bluedroid is up
void setup_dev_window(int secs);  // show the device for secs seconds; 0 = hide
void setup_dev_gap_event(esp_gap_ble_cb_event_t e, esp_ble_gap_cb_param_t *p);  // from the BLE GAP callback
