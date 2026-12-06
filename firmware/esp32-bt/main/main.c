// Edge KM Switch — ESP32 Bluetooth HID host.
// Pairs Bluetooth keyboards/mice (Classic + BLE), parses their reports with the shared hid_parser and
// sends normalized events to RP2040-A over the km_proto UART link. All switching logic lives on RP2040-A.
#include "bt_gap.h"
#include "bt_hid.h"
#include "devices.h"
#include "esp_log.h"
#include "km_proto.h"
#include "link.h"
#include "nvs_flash.h"

static const char *TAG = "main";

static void on_frame(const km_frame_t *f) { // link RX task
    switch (f->type) {
    case KM_T_CMD_PAIR:
        bt_hid_request_pair();
        break;
    case KM_T_CMD_FORGET:
        bt_hid_request_forget();
        break;
    case KM_T_LEDS:
        if (f->len >= 1) bt_hid_set_leds(f->payload[0]);
        break;
    default:
        break;
    }
}

void app_main(void) {
    esp_err_t err = nvs_flash_init(); // also holds the Bluedroid bond keys
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    devices_init();
    ESP_ERROR_CHECK(bt_gap_init());
    link_init(on_frame); // after BT init so a PAIR command can't arrive before the worker exists
    ESP_ERROR_CHECK(bt_hid_init());
    ESP_LOGI(TAG, "running, %d stored device(s)", devices_count());
}
