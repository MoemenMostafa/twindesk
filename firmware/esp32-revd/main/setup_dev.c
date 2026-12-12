// "Edge KM setup": a small BLE device on the ESP32 that the setup page connects to, shown for a few
// minutes after Right Ctrl + S. It is on the ESP32 and not the C3 because a PC is already connected
// to the C3 (as its keyboard): macOS refuses Chrome that link ("Unsupported device"), and the C3's
// controller drops a second connection from the same PC. No PC is connected to the ESP32's radio.
//
// One characteristic, same UUIDs as the C3's setup service: the page writes "pc N" first, then the
// setup lines ("os mac", "screen 3840x1080", "other left", "speed 2"), each handed to km_glue_setup.
// No pairing: the window only opens from the switch's own keyboard.
#include "setup_dev.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "km_glue.h"

static const char *TAG = "setup_dev";

#define NAME "Edge KM setup"
#define PCS 2

static const uint16_t UUID_PRI = ESP_GATT_UUID_PRI_SERVICE, UUID_CHAR = ESP_GATT_UUID_CHAR_DECLARE;
static const uint8_t UUID_SVC[16] = {0x01, 0x5e, 0x7a, 0x5e, 0x1e, 0x0b, 0x6d, 0x9b, 0x3a, 0x4c, 0x1e, 0x5f, 0xa0, 0xb0, 0xd4, 0xe7};
static const uint8_t UUID_CHR[16] = {0x02, 0x5e, 0x7a, 0x5e, 0x1e, 0x0b, 0x6d, 0x9b, 0x3a, 0x4c, 0x1e, 0x5f, 0xa0, 0xb0, 0xd4, 0xe7};
static const uint8_t PROPS = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_WRITE_NR;
static uint8_t val[48];

enum { S_SVC, S_CHR, S_VAL, S_NB };
static const esp_gatts_attr_db_t db[S_NB] = {
    [S_SVC] = {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&UUID_PRI, ESP_GATT_PERM_READ, 16, 16, (uint8_t *)UUID_SVC}},
    [S_CHR] = {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&UUID_CHAR, ESP_GATT_PERM_READ, 1, 1, (uint8_t *)&PROPS}},
    [S_VAL] = {{ESP_GATT_RSP_BY_APP}, {ESP_UUID_LEN_128, (uint8_t *)UUID_CHR, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
               sizeof(val), 0, val}},
};

static esp_ble_adv_params_t adv = {
    .adv_int_min = 0x20, .adv_int_max = 0x40,  // 20-40 ms
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

static uint16_t s_handles[S_NB];
static bool s_ready, s_adv_on, s_conn;
static int s_raw_set;  // advert and scan response data set
static uint16_t s_cid;
static int s_pc = -1;          // from the page's "pc N" line
static int64_t s_until;        // window end (esp_timer time), 0 = closed
static esp_timer_handle_t s_tmr;

// Lines are applied on a task of their own: km_glue_setup prints and saves to flash, too much for
// Bluedroid's task stack.
typedef struct { int pc; char line[sizeof(val) + 1]; } item_t;
static QueueHandle_t s_q;

static void apply_task(void *arg) {
    (void)arg;
    item_t it;
    for (;;)
        if (xQueueReceive(s_q, &it, portMAX_DELAY)) km_glue_setup(it.pc, it.line);
}

static void update(void) {
    bool want = s_ready && s_until && esp_timer_get_time() < s_until && !s_conn;
    if (want && !s_adv_on) esp_ble_gap_start_advertising(&adv);
    else if (!want && s_adv_on) esp_ble_gap_stop_advertising();
}

static void tmr_cb(void *arg) {
    (void)arg;
    if (s_until && esp_timer_get_time() >= s_until) {
        s_until = 0;
        ESP_LOGI(TAG, "window closed");
    }
    update();
}

void setup_dev_window(int secs) {
    esp_timer_stop(s_tmr);
    s_until = secs > 0 ? esp_timer_get_time() + (int64_t)secs * 1000000 : 0;
    ESP_LOGI(TAG, "window %s for %d s", secs > 0 ? "open" : "closed", secs);
    if (secs > 0) esp_timer_start_once(s_tmr, (uint64_t)secs * 1000000);
    update();
}

void setup_dev_gap_event(esp_gap_ble_cb_event_t e, esp_ble_gap_cb_param_t *p) {
    switch (e) {
    case ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT:
    case ESP_GAP_BLE_SCAN_RSP_DATA_RAW_SET_COMPLETE_EVT:
        if (++s_raw_set == 2) {
            s_ready = true;
            update();
        }
        break;
    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        if (p->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS) {
            s_adv_on = true;
            ESP_LOGI(TAG, "advertising as \"%s\"", NAME);
        } else {
            ESP_LOGW(TAG, "advertising failed: 0x%x", p->adv_start_cmpl.status);
        }
        break;
    case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
        if (s_adv_on) ESP_LOGI(TAG, "\"%s\" hidden", NAME);
        s_adv_on = false;
        break;
    default:
        break;
    }
}

static void gatts_cb(esp_gatts_cb_event_t e, esp_gatt_if_t gif, esp_ble_gatts_cb_param_t *p) {
    switch (e) {
    case ESP_GATTS_REG_EVT: {
        uint8_t d[31], n = 0;
        size_t nl = strlen(NAME);
        d[n++] = 2; d[n++] = 0x01; d[n++] = 0x06;  // flags: LE general, no BR/EDR
        d[n++] = (uint8_t)(nl + 1); d[n++] = 0x09; memcpy(&d[n], NAME, nl); n += nl;
        esp_ble_gap_config_adv_data_raw(d, n);
        // The service in the scan response, for the page to find the device by: macOS shows a device
        // it has met before under its old name (the GAP name, "Edge KM Switch"), not the advertised one.
        uint8_t r[18] = {17, 0x07};
        memcpy(&r[2], UUID_SVC, 16);
        esp_ble_gap_config_scan_rsp_data_raw(r, sizeof(r));
        esp_ble_gatts_create_attr_tab(db, gif, S_NB, 0);
        break;
    }
    case ESP_GATTS_CREAT_ATTR_TAB_EVT:
        if (p->add_attr_tab.status != ESP_GATT_OK) {
            ESP_LOGE(TAG, "attribute table failed: 0x%x", p->add_attr_tab.status);
            break;
        }
        memcpy(s_handles, p->add_attr_tab.handles, sizeof(s_handles));
        esp_ble_gatts_start_service(s_handles[S_SVC]);
        break;
    case ESP_GATTS_CONNECT_EVT:
        if (p->connect.link_role != 1) break;  // only links where we are the peripheral
        s_conn = true;
        s_cid = p->connect.conn_id;
        s_pc = -1;
        s_adv_on = false;  // a connection ends legacy advertising
        ESP_LOGI(TAG, "connected from %02x:%02x:%02x:%02x:%02x:%02x, conn %d", p->connect.remote_bda[0],
                 p->connect.remote_bda[1], p->connect.remote_bda[2], p->connect.remote_bda[3],
                 p->connect.remote_bda[4], p->connect.remote_bda[5], s_cid);
        break;
    case ESP_GATTS_DISCONNECT_EVT:
        if (!s_conn || p->disconnect.conn_id != s_cid) break;
        s_conn = false;
        if (s_pc >= 0) s_until = 0;  // done: hide again
        ESP_LOGI(TAG, "disconnected, reason 0x%x%s", p->disconnect.reason, s_pc >= 0 ? ", setup done, window closed" : "");
        update();
        break;
    case ESP_GATTS_READ_EVT:
        if (p->read.handle == s_handles[S_VAL]) {
            esp_gatt_rsp_t r = {0};
            r.attr_value.handle = p->read.handle;
            r.attr_value.len = (uint16_t)snprintf((char *)r.attr_value.value, sizeof(r.attr_value.value), "setup");
            esp_ble_gatts_send_response(gif, p->read.conn_id, p->read.trans_id, ESP_GATT_OK, &r);
        }
        break;
    case ESP_GATTS_WRITE_EVT: {
        if (p->write.handle != s_handles[S_VAL]) break;
        if (p->write.need_rsp) {
            esp_gatt_rsp_t r = {0};
            r.attr_value.handle = p->write.handle;
            esp_ble_gatts_send_response(gif, p->write.conn_id, p->write.trans_id, ESP_GATT_OK, &r);
        }
        if (!s_conn || p->write.conn_id != s_cid) break;
        char line[sizeof(val) + 1];
        uint16_t n = p->write.len < sizeof(val) ? p->write.len : sizeof(val);
        memcpy(line, p->write.value, n);
        line[n] = 0;
        if (!strncmp(line, "pc ", 3)) {
            int k = atoi(line + 3) - 1;
            s_pc = k >= 0 && k < PCS ? k : -1;
            ESP_LOGI(TAG, "setup page: for PC %d", s_pc + 1);
        } else if (s_pc >= 0) {
            ESP_LOGI(TAG, "PC %d: \"%s\"", s_pc + 1, line);
            item_t it = {.pc = s_pc};
            memcpy(it.line, line, n + 1);
            xQueueSend(s_q, &it, 0);
        }
        break;
    }
    default:
        break;
    }
}

esp_err_t setup_dev_init(void) {
    const esp_timer_create_args_t ta = {.callback = tmr_cb, .name = "setup_win"};
    s_q = xQueueCreate(8, sizeof(item_t));
    if (!s_q || xTaskCreate(apply_task, "setup_apply", 4096, NULL, 3, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    esp_err_t err = esp_timer_create(&ta, &s_tmr);
    if (err == ESP_OK) err = esp_ble_gatts_register_callback(gatts_cb);
    if (err == ESP_OK) err = esp_ble_gatts_app_register(0x55);
    if (err != ESP_OK) ESP_LOGE(TAG, "init failed: %s", esp_err_to_name(err));
    return err;
}
