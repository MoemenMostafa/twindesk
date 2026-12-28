#include "bt_gap.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "esp_bt.h"
#include "esp_bt_device.h"
#include "esp_bt_main.h"
#include "esp_check.h"
#include "esp_gap_ble_api.h"
#if CONFIG_BT_CLASSIC_ENABLED
#include "esp_gap_bt_api.h"
#endif
#include "esp_gatt_defs.h"
#include "esp_hidh.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"

static const char *TAG = "bt_gap";

#define MAX_CANDIDATES 16
#define RSSI_UNKNOWN   (-100) // Classic inquiry results may omit RSSI

static bt_scan_result_t s_cand[MAX_CANDIDATES];
static int s_ncand;
static portMUX_TYPE s_cand_mux = portMUX_INITIALIZER_UNLOCKED;
#if CONFIG_BT_CLASSIC_ENABLED
static SemaphoreHandle_t s_bt_done;   // Classic discovery stopped
static volatile bool s_bt_discovering;
#endif
static SemaphoreHandle_t s_ble_done;  // BLE scan step finished (param set / start failed / complete)

static void add_candidate(const uint8_t bda[6], uint8_t transport, uint8_t addr_type, int rssi) {
    portENTER_CRITICAL(&s_cand_mux);
    int i;
    for (i = 0; i < s_ncand; i++)
        if (memcmp(s_cand[i].bda, bda, 6) == 0) break;
    if (i == s_ncand) {
        if (s_ncand >= MAX_CANDIDATES) {
            portEXIT_CRITICAL(&s_cand_mux);
            return;
        }
        s_ncand++;
        memcpy(s_cand[i].bda, bda, 6);
        s_cand[i].rssi = rssi;
    } else if (rssi > s_cand[i].rssi) {
        s_cand[i].rssi = rssi;
    }
    s_cand[i].transport = transport;
    s_cand[i].addr_type = addr_type;
    portEXIT_CRITICAL(&s_cand_mux);
}

// ---------------------------------------------------------------- signal strength

// Rev D passes the signal on to the PC helpers; the default does nothing.
__attribute__((weak)) void bt_gap_signal_hook(const uint8_t bda[6], uint8_t transport, int value) {
    (void)bda; (void)transport; (void)value;
}

void bt_gap_read_signal(const uint8_t bda[6], uint8_t transport) {
    esp_bd_addr_t a;
    memcpy(a, bda, sizeof(a));
    if (transport == ESP_HID_TRANSPORT_BLE) esp_ble_gap_read_rssi(a);
#if CONFIG_BT_CLASSIC_ENABLED
    else esp_bt_gap_read_rssi_delta(a);
#endif
}

// ---------------------------------------------------------------- Classic GAP
// Only on chips with Classic Bluetooth (ESP32). The ESP32-C3 build is BLE only.
#if CONFIG_BT_CLASSIC_ENABLED

static int s_bt_seen; // Classic devices answering the current inquiry (any class), for the log

static void bt_gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param) {
    switch (event) {
    case ESP_BT_GAP_DISC_RES_EVT: {
        s_bt_seen++;
        uint32_t cod = 0;
        int rssi = RSSI_UNKNOWN;
        bool have_cod = false;
        for (int i = 0; i < param->disc_res.num_prop; i++) {
            esp_bt_gap_dev_prop_t *p = &param->disc_res.prop[i];
            if (p->type == ESP_BT_GAP_DEV_PROP_COD && p->len >= 4) {
                memcpy(&cod, p->val, sizeof(cod));
                have_cod = true;
            } else if (p->type == ESP_BT_GAP_DEV_PROP_RSSI && p->len >= 1) {
                rssi = *(int8_t *)p->val;
            }
        }
        if (have_cod && esp_bt_gap_get_cod_major_dev(cod) == ESP_BT_COD_MAJOR_DEV_PERIPHERAL) {
            ESP_LOGI(TAG, "BT peripheral " ESP_BD_ADDR_STR " cod 0x%06" PRIx32 " rssi %d",
                     ESP_BD_ADDR_HEX(param->disc_res.bda), cod, rssi);
            add_candidate(param->disc_res.bda, ESP_HID_TRANSPORT_BT, 0, rssi);
        } else {
            ESP_LOGI(TAG, "BT other " ESP_BD_ADDR_STR " cod 0x%06" PRIx32 "%s rssi %d (not a keyboard/mouse)",
                     ESP_BD_ADDR_HEX(param->disc_res.bda), cod, have_cod ? "" : " (none)", rssi);
        }
        break;
    }
    case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:
        if (param->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED && s_bt_discovering) {
            s_bt_discovering = false;
            xSemaphoreGive(s_bt_done);
        }
        break;
    case ESP_BT_GAP_AUTH_CMPL_EVT:
        ESP_LOGI(TAG, "BT auth " ESP_BD_ADDR_STR " status %d", ESP_BD_ADDR_HEX(param->auth_cmpl.bda),
                 param->auth_cmpl.stat);
        break;
    case ESP_BT_GAP_PIN_REQ_EVT: {
        // Legacy pairing: fixed PIN 0000 (16 digits of zero if the device demands a 16-digit PIN).
        esp_bt_pin_code_t pin;
        memset(pin, '0', sizeof(pin));
        esp_bt_gap_pin_reply(param->pin_req.bda, true, param->pin_req.min_16_digit ? 16 : 4, pin);
        break;
    }
    case ESP_BT_GAP_READ_RSSI_DELTA_EVT:
        if (param->read_rssi_delta.stat == ESP_BT_STATUS_SUCCESS)
            bt_gap_signal_hook(param->read_rssi_delta.bda, ESP_HID_TRANSPORT_BT, param->read_rssi_delta.rssi_delta);
        break;
#if CONFIG_BT_SSP_ENABLED
    case ESP_BT_GAP_CFM_REQ_EVT: // Just Works / numeric comparison: accept
        esp_bt_gap_ssp_confirm_reply(param->cfm_req.bda, true);
        break;
    case ESP_BT_GAP_KEY_REQ_EVT: // should not happen with IO cap NONE
        esp_bt_gap_ssp_passkey_reply(param->key_req.bda, true, 0);
        break;
    case ESP_BT_GAP_KEY_NOTIF_EVT:
        ESP_LOGI(TAG, "BT passkey notify %06" PRIu32, param->key_notif.passkey);
        break;
#endif
    default:
        break;
    }
}

#endif // CONFIG_BT_CLASSIC_ENABLED

// ---------------------------------------------------------------- BLE GAP

static bool ble_is_hid(esp_ble_gap_cb_param_t *p) {
    uint8_t *adv = p->scan_rst.ble_adv;
    uint8_t len = 0;
    // VERIFY: esp_ble_resolve_adv_data() is deprecated in newer IDF in favour of
    // esp_ble_resolve_adv_data_by_type(adv, adv_len, type, &len); both exist in v5.2.
    static const uint8_t uuid_types[] = {ESP_BLE_AD_TYPE_16SRV_CMPL, ESP_BLE_AD_TYPE_16SRV_PART};
    for (size_t t = 0; t < sizeof(uuid_types); t++) {
        uint8_t *u = esp_ble_resolve_adv_data(adv, uuid_types[t], &len);
        for (uint8_t i = 0; u && i + 1 < len; i += 2)
            if ((u[i] | (u[i + 1] << 8)) == ESP_GATT_UUID_HID_SVC) return true;
    }
    uint8_t *a = esp_ble_resolve_adv_data(adv, ESP_BLE_AD_TYPE_APPEARANCE, &len);
    if (a && len >= 2) {
        uint16_t app = (uint16_t)(a[0] | (a[1] << 8));
        if ((app & 0xFFC0) == 0x03C0) return true; // HID category: generic, keyboard 0x3C1, mouse 0x3C2, ...
    }
    return false;
}

// Rev D (esp32-revd) also runs a BLE HID peripheral on this stack and needs the same GAP events.
// The default does nothing; esp32-revd overrides it.
__attribute__((weak)) void bt_gap_ble_hook(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {}
// Rev D's one-chip build is also the PCs' keyboard: a PC's pairing request goes to its rules
// (hogp_sec_req). Returns true when it answered; the default answers nothing.
__attribute__((weak)) bool bt_gap_ble_sec_req_hook(uint8_t *bda) { (void)bda; return false; }

static void ble_gap_cb(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
    bt_gap_ble_hook(event, param);
    switch (event) {
    case ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT:
        xSemaphoreGive(s_ble_done);
        break;
    case ESP_GAP_BLE_SCAN_START_COMPLETE_EVT:
        if (param->scan_start_cmpl.status != ESP_BT_STATUS_SUCCESS) xSemaphoreGive(s_ble_done);
        break;
    case ESP_GAP_BLE_SCAN_RESULT_EVT:
        if (param->scan_rst.search_evt == ESP_GAP_SEARCH_INQ_RES_EVT) {
            uint8_t nlen = 0;
            uint8_t *name = esp_ble_resolve_adv_data(param->scan_rst.ble_adv, ESP_BLE_AD_TYPE_NAME_CMPL, &nlen);
            if (!name) name = esp_ble_resolve_adv_data(param->scan_rst.ble_adv, ESP_BLE_AD_TYPE_NAME_SHORT, &nlen);
            // Never pair our own PC side (rev D's ESP32-C3 advertises "Twindesk PC 1" / "Twindesk PC 2" as a HID
            // keyboard; seen: a BLE-only scan picked it while a PC was away).
            bool own = name && nlen >= 8 && memcmp(name, "Twindesk", 8) == 0;
            if (ble_is_hid(param) && !own) {
                ESP_LOGI(TAG, "BLE HID " ESP_BD_ADDR_STR " type %d rssi %d", ESP_BD_ADDR_HEX(param->scan_rst.bda),
                         param->scan_rst.ble_addr_type, param->scan_rst.rssi);
                add_candidate(param->scan_rst.bda, ESP_HID_TRANSPORT_BLE, param->scan_rst.ble_addr_type,
                              param->scan_rst.rssi);
            }
        } else if (param->scan_rst.search_evt == ESP_GAP_SEARCH_INQ_CMPL_EVT) {
            xSemaphoreGive(s_ble_done);
        }
        break;
    case ESP_GAP_BLE_READ_RSSI_COMPLETE_EVT:
        if (param->read_rssi_cmpl.status == ESP_BT_STATUS_SUCCESS && param->read_rssi_cmpl.rssi != 127)  // 127: not known
            bt_gap_signal_hook(param->read_rssi_cmpl.remote_addr, ESP_HID_TRANSPORT_BLE, param->read_rssi_cmpl.rssi);
        break;
    case ESP_GAP_BLE_SEC_REQ_EVT: // peripheral asks for security: accept (unless rev D's PC side answered it)
        if (!bt_gap_ble_sec_req_hook(param->ble_security.ble_req.bd_addr))
            esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, true);
        break;
    case ESP_GAP_BLE_NC_REQ_EVT:
        esp_ble_confirm_reply(param->ble_security.key_notif.bd_addr, true);
        break;
    case ESP_GAP_BLE_PASSKEY_REQ_EVT: // should not happen with IO cap NONE
        esp_ble_passkey_reply(param->ble_security.ble_req.bd_addr, true, 0);
        break;
    case ESP_GAP_BLE_AUTH_CMPL_EVT:
        ESP_LOGI(TAG, "BLE auth " ESP_BD_ADDR_STR " %s (reason 0x%x)",
                 ESP_BD_ADDR_HEX(param->ble_security.auth_cmpl.bd_addr),
                 param->ble_security.auth_cmpl.success ? "ok" : "failed", param->ble_security.auth_cmpl.fail_reason);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- init

esp_err_t bt_gap_init(void) {
#if CONFIG_BT_CLASSIC_ENABLED
    s_bt_done = xSemaphoreCreateBinary();
#endif
    s_ble_done = xSemaphoreCreateBinary();

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
#if CONFIG_BT_CLASSIC_ENABLED
    // VERIFY: field names of esp_bt_controller_config_t for the original ESP32 (mode,
    // bt_max_acl_conn). They mirror CONFIG_BTDM_CTRL_MODE_BTDM / CONFIG_BTDM_CTRL_BR_EDR_MAX_ACL_CONN
    // from sdkconfig.defaults already, so these two lines can be dropped if they don't compile.
    bt_cfg.mode = ESP_BT_MODE_BTDM;
    bt_cfg.bt_max_acl_conn = CONFIG_BTDM_CTRL_BR_EDR_MAX_ACL_CONN;
    ESP_RETURN_ON_ERROR(esp_bt_controller_init(&bt_cfg), TAG, "controller init");
    ESP_RETURN_ON_ERROR(esp_bt_controller_enable(ESP_BT_MODE_BTDM), TAG, "controller enable");
#else // BLE-only chip (ESP32-C3)
    ESP_RETURN_ON_ERROR(esp_bt_controller_init(&bt_cfg), TAG, "controller init");
    ESP_RETURN_ON_ERROR(esp_bt_controller_enable(ESP_BT_MODE_BLE), TAG, "controller enable");
#endif
    // VERIFY: v5.2 also offers esp_bluedroid_init_with_cfg(); plain esp_bluedroid_init() still works.
    ESP_RETURN_ON_ERROR(esp_bluedroid_init(), TAG, "bluedroid init");
    ESP_RETURN_ON_ERROR(esp_bluedroid_enable(), TAG, "bluedroid enable");

#if CONFIG_BT_CLASSIC_ENABLED
    esp_bt_gap_set_device_name("Twindesk");
    esp_ble_gap_set_device_name("Twindesk");

    // Classic: Just Works SSP, legacy PIN 0000, connectable (bonded keyboards reconnect to us) but
    // not discoverable.
    ESP_RETURN_ON_ERROR(esp_bt_gap_register_callback(bt_gap_cb), TAG, "bt gap cb");
#if CONFIG_BT_SSP_ENABLED
    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;
    esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &iocap, sizeof(iocap));
#endif
    esp_bt_pin_code_t pin = {'0', '0', '0', '0'};
    esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_VARIABLE, 0, pin); // variable: we answer ESP_BT_GAP_PIN_REQ_EVT
    ESP_RETURN_ON_ERROR(esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_NON_DISCOVERABLE), TAG, "scan mode");
#else
    esp_ble_gap_set_device_name("Twindesk");
#endif

    // BLE: bonding with Secure Connections, no IO (Just Works), distribute enc + id keys.
    ESP_RETURN_ON_ERROR(esp_ble_gap_register_callback(ble_gap_cb), TAG, "ble gap cb");
    esp_ble_auth_req_t auth = ESP_LE_AUTH_REQ_SC_BOND;
    esp_ble_io_cap_t ble_iocap = ESP_IO_CAP_NONE;
    uint8_t key_size = 16;
    uint8_t init_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    uint8_t rsp_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth, sizeof(auth));
    esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &ble_iocap, sizeof(ble_iocap));
    esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, sizeof(key_size));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &init_key, sizeof(init_key));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rsp_key, sizeof(rsp_key));
    return ESP_OK;
}

// ---------------------------------------------------------------- scan

// Set before a pairing scan to take only a BLE device (a dual-mode mouse's LE side reports more
// evenly than its Classic side). Cleared after one scan.
volatile bool bt_gap_ble_only;
volatile bool bt_gap_classic_only;  // the same for Classic (a dual-mode mouse on its BT 3.0 channel)

bool bt_gap_scan_best(uint32_t seconds, bt_scan_skip_fn skip, bt_scan_result_t *best) {
    portENTER_CRITICAL(&s_cand_mux);
    s_ncand = 0;
    portEXIT_CRITICAL(&s_cand_mux);
#if CONFIG_BT_CLASSIC_ENABLED
    xSemaphoreTake(s_bt_done, 0);
#endif
    xSemaphoreTake(s_ble_done, 0);

#if CONFIG_BT_CLASSIC_ENABLED
    uint32_t bt_s = seconds / 2, ble_s = seconds - bt_s;

    // Classic inquiry first (inquiry length unit = 1.28 s), then BLE, like esp_hid_gap.c.
    int inq_len = (int)((bt_s * 100 + 127) / 128);
    if (inq_len < 1) inq_len = 1;
    if (inq_len > 0x30) inq_len = 0x30;
    s_bt_discovering = true;
    s_bt_seen = 0;
    esp_err_t inq_err = esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, inq_len, 0);
    if (inq_err != ESP_OK) ESP_LOGW(TAG, "classic inquiry did not start: %s", esp_err_to_name(inq_err));
    if (inq_err == ESP_OK) {
        if (xSemaphoreTake(s_bt_done, pdMS_TO_TICKS(bt_s * 1000 + 3000)) != pdTRUE) {
            esp_bt_gap_cancel_discovery();
            xSemaphoreTake(s_bt_done, pdMS_TO_TICKS(1000));
        }
    }
    s_bt_discovering = false;
    ESP_LOGI(TAG, "classic inquiry: %d device(s) answered", s_bt_seen);
#else
    uint32_t ble_s = seconds; // BLE only: the whole scan time goes to BLE
#endif

    esp_ble_scan_params_t sp = {
        .scan_type = BLE_SCAN_TYPE_ACTIVE,
        .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL,
        .scan_interval = 0x50, // 50 ms
        .scan_window = 0x30,   // 30 ms
        .scan_duplicate = BLE_SCAN_DUPLICATE_DISABLE,
    };
    if (esp_ble_gap_set_scan_params(&sp) == ESP_OK && xSemaphoreTake(s_ble_done, pdMS_TO_TICKS(1000)) == pdTRUE) {
        if (esp_ble_gap_start_scanning(ble_s) == ESP_OK) {
            if (xSemaphoreTake(s_ble_done, pdMS_TO_TICKS(ble_s * 1000 + 2000)) != pdTRUE) esp_ble_gap_stop_scanning();
        }
    }

    bool found = false;
    portENTER_CRITICAL(&s_cand_mux);
    bt_scan_result_t cand[MAX_CANDIDATES];
    int n = s_ncand;
    memcpy(cand, s_cand, sizeof(cand));
    portEXIT_CRITICAL(&s_cand_mux);
    for (int i = 0; i < n; i++) {
        if (skip && skip(cand[i].bda)) continue;
        if (bt_gap_ble_only && cand[i].transport != ESP_HID_TRANSPORT_BLE) continue;
        if (bt_gap_classic_only && cand[i].transport != ESP_HID_TRANSPORT_BT) continue;
        if (!found || cand[i].rssi > best->rssi) {
            *best = cand[i];
            found = true;
        }
    }
    ESP_LOGI(TAG, "scan: %d candidates, %s%s", n, found ? "picked one" : "none usable",
             bt_gap_ble_only ? " (BLE only)" : bt_gap_classic_only ? " (Classic only)" : "");
    bt_gap_ble_only = false;
    bt_gap_classic_only = false;
    return found;
}

// ---------------------------------------------------------------- bonds

void bt_gap_remove_bond(const uint8_t bda[6], uint8_t transport) {
    uint8_t a[6];
    memcpy(a, bda, 6);
    if (transport == ESP_HID_TRANSPORT_BLE) esp_ble_remove_bond_device(a);
#if CONFIG_BT_CLASSIC_ENABLED
    else esp_bt_gap_remove_bond_device(a);
#endif
}

void bt_gap_remove_all_bonds(void) {
    int n;
#if CONFIG_BT_CLASSIC_ENABLED
    n = esp_bt_gap_get_bond_device_num();
    if (n > 0) {
        esp_bd_addr_t *list = malloc(sizeof(esp_bd_addr_t) * n);
        if (list && esp_bt_gap_get_bond_device_list(&n, list) == ESP_OK)
            for (int i = 0; i < n; i++) esp_bt_gap_remove_bond_device(list[i]);
        free(list);
    }
#endif
    n = esp_ble_get_bond_device_num();
    if (n > 0) {
        esp_ble_bond_dev_t *list = malloc(sizeof(esp_ble_bond_dev_t) * n);
        if (list && esp_ble_get_bond_device_list(&n, list) == ESP_OK)
            for (int i = 0; i < n; i++) esp_ble_remove_bond_device(list[i].bd_addr);
        free(list);
    }
    ESP_LOGI(TAG, "all bonds removed");
}
