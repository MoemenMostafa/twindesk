// BLE HID-over-GATT (HOGP) peripheral for two hosts at once, on Bluedroid GATTS.
//
// esp_hidd keeps a single connection, so the HID service is built here from attribute tables.
// Each PC gets its own connection slot; notifications go to one slot's conn_id.
// Input reports are sent once the link is encrypted. CCCD writes are logged but not required:
// bonded hosts (Windows especially) do not always rewrite the CCCD after a reconnect.

#include "hogp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_bt_defs.h"
#include "esp_bt_device.h"
#include "esp_gatt_common_api.h"
#include "esp_gatts_api.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "freertos/task.h"

static const char *TAG = "hogp";

#define DEVICE_NAME "Edge KM"
#define APPEARANCE  0x03C0 // generic HID

/* ------------------------------------------------------------------ report map */
// Same reports as rev A's USB device (rp2040-common/km_usb.c), with a report ID on the keyboard.
enum { RID_KBD = 1, RID_ABS = 2, RID_REL = 3, RID_CONSUMER = 4 };

static const uint8_t report_map[] = {
    // keyboard, report ID 1: mods, reserved, 6 keys; LED output
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, RID_KBD,
    0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x08, 0x81, 0x01,
    0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02,
    0x95, 0x01, 0x75, 0x03, 0x91, 0x01,
    0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x05, 0x07, 0x19, 0x00, 0x2A, 0xFF, 0x00, 0x81, 0x00,
    0xC0,
    // absolute mouse, report ID 2: buttons, X, Y (0..32767), wheel, pan
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, RID_ABS, 0x09, 0x01, 0xA1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x03, 0x81, 0x01,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x16, 0x00, 0x00, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x02, 0x81, 0x02,
    0x09, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0x05, 0x0C, 0x0A, 0x38, 0x02, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0xC0, 0xC0,
    // relative mouse, report ID 3 (game mode): buttons, dx, dy, wheel, pan
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, RID_REL, 0x09, 0x01, 0xA1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x03, 0x81, 0x01,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06,
    0x05, 0x0C, 0x0A, 0x38, 0x02, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0xC0, 0xC0,
    // media keys, report ID 4: one 16-bit usage
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, RID_CONSUMER,
    0x15, 0x00, 0x26, 0xFF, 0x03, 0x19, 0x00, 0x2A, 0xFF, 0x03, 0x75, 0x10, 0x95, 0x01, 0x81, 0x00,
    0xC0,
};

/* ------------------------------------------------------------------ attribute tables */
static const uint16_t UUID_PRI = ESP_GATT_UUID_PRI_SERVICE, UUID_CHAR = ESP_GATT_UUID_CHAR_DECLARE,
                      UUID_CCC = ESP_GATT_UUID_CHAR_CLIENT_CONFIG, UUID_RREF = 0x2908;
static const uint16_t UUID_HID = 0x1812, UUID_INFO = 0x2A4A, UUID_CP = 0x2A4C, UUID_PM = 0x2A4E,
                      UUID_MAP = 0x2A4B, UUID_REPORT = 0x2A4D;
static const uint16_t UUID_BAS = 0x180F, UUID_BATT = 0x2A19;
static const uint16_t UUID_DIS = 0x180A, UUID_PNP = 0x2A50, UUID_MANU = 0x2A29;

static const uint8_t P_R = ESP_GATT_CHAR_PROP_BIT_READ;
static const uint8_t P_RN = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY;
static const uint8_t P_WNR = ESP_GATT_CHAR_PROP_BIT_WRITE_NR;
static const uint8_t P_RWNR = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_WRITE_NR;
static const uint8_t P_RWW = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_WRITE_NR;

static const uint8_t hid_info[4] = {0x11, 0x01, 0x00, 0x02};  // bcdHID 1.11, country 0, normally connectable
static uint8_t cp_val, pm_val = 1;                              // protocol mode: report
static uint8_t ccc_kbd[2], ccc_abs[2], ccc_rel[2], ccc_con[2];
static uint8_t kbd_in[8], kbd_out[1], abs_in[7], rel_in[5], con_in[2];
static const uint8_t ref_kbd_in[2] = {RID_KBD, 1}, ref_kbd_out[2] = {RID_KBD, 2};
static const uint8_t ref_abs[2] = {RID_ABS, 1}, ref_rel[2] = {RID_REL, 1}, ref_con[2] = {RID_CONSUMER, 1};
static uint8_t batt = 100, ccc_batt[2];
// PnP ID: vendor ID source 2 (USB), VID 0x1209 / PID 0x0002 (pid.codes test range), version 1.0
static const uint8_t pnp_id[7] = {0x02, 0x09, 0x12, 0x02, 0x00, 0x00, 0x01};
static const char manu[] = "Edge KM";

#define ENC_R  ESP_GATT_PERM_READ_ENCRYPTED
#define ENC_RW (ESP_GATT_PERM_READ_ENCRYPTED | ESP_GATT_PERM_WRITE_ENCRYPTED)
#define ATTR(uuid, perm, max, len, val) \
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&(uuid), (perm), (max), (len), (uint8_t *)(val)}}
#define SVC(uuid)       ATTR(UUID_PRI, ESP_GATT_PERM_READ, 2, 2, &(uuid))
#define CHR(props)      ATTR(UUID_CHAR, ESP_GATT_PERM_READ, 1, 1, &(props))
#define CCC(buf)        ATTR(UUID_CCC, ENC_RW, 2, 2, buf)
#define RREF(ref)       ATTR(UUID_RREF, ENC_R, 2, 2, ref)

enum {
    H_SVC,
    H_INFO_C, H_INFO,
    H_CP_C, H_CP,
    H_PM_C, H_PM,
    H_MAP_C, H_MAP,
    H_KBD_C, H_KBD, H_KBD_CCC, H_KBD_REF,
    H_LED_C, H_LED, H_LED_REF,
    H_ABS_C, H_ABS, H_ABS_CCC, H_ABS_REF,
    H_REL_C, H_REL, H_REL_CCC, H_REL_REF,
    H_CON_C, H_CON, H_CON_CCC, H_CON_REF,
    H_NB
};

static const esp_gatts_attr_db_t hid_db[H_NB] = {
    [H_SVC] = SVC(UUID_HID),
    [H_INFO_C] = CHR(P_R), [H_INFO] = ATTR(UUID_INFO, ESP_GATT_PERM_READ, 4, 4, hid_info),
    [H_CP_C] = CHR(P_WNR), [H_CP] = ATTR(UUID_CP, ENC_RW, 1, 1, &cp_val),
    [H_PM_C] = CHR(P_RWNR), [H_PM] = ATTR(UUID_PM, ENC_RW, 1, 1, &pm_val),
    [H_MAP_C] = CHR(P_R), [H_MAP] = ATTR(UUID_MAP, ENC_R, sizeof(report_map), sizeof(report_map), report_map),
    [H_KBD_C] = CHR(P_RN), [H_KBD] = ATTR(UUID_REPORT, ENC_R, 8, 8, kbd_in),
    [H_KBD_CCC] = CCC(ccc_kbd), [H_KBD_REF] = RREF(ref_kbd_in),
    [H_LED_C] = CHR(P_RWW), [H_LED] = ATTR(UUID_REPORT, ENC_RW, 1, 1, kbd_out), [H_LED_REF] = RREF(ref_kbd_out),
    [H_ABS_C] = CHR(P_RN), [H_ABS] = ATTR(UUID_REPORT, ENC_R, 7, 7, abs_in),
    [H_ABS_CCC] = CCC(ccc_abs), [H_ABS_REF] = RREF(ref_abs),
    [H_REL_C] = CHR(P_RN), [H_REL] = ATTR(UUID_REPORT, ENC_R, 5, 5, rel_in),
    [H_REL_CCC] = CCC(ccc_rel), [H_REL_REF] = RREF(ref_rel),
    [H_CON_C] = CHR(P_RN), [H_CON] = ATTR(UUID_REPORT, ENC_R, 2, 2, con_in),
    [H_CON_CCC] = CCC(ccc_con), [H_CON_REF] = RREF(ref_con),
};

enum { B_SVC, B_LVL_C, B_LVL, B_CCC, B_NB };
static const esp_gatts_attr_db_t bas_db[B_NB] = {
    [B_SVC] = SVC(UUID_BAS),
    [B_LVL_C] = CHR(P_RN), [B_LVL] = ATTR(UUID_BATT, ESP_GATT_PERM_READ, 1, 1, &batt),
    [B_CCC] = ATTR(UUID_CCC, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, 2, 2, ccc_batt),
};

enum { D_SVC, D_PNP_C, D_PNP, D_MANU_C, D_MANU, D_NB };
static const esp_gatts_attr_db_t dis_db[D_NB] = {
    [D_SVC] = SVC(UUID_DIS),
    [D_PNP_C] = CHR(P_R), [D_PNP] = ATTR(UUID_PNP, ESP_GATT_PERM_READ, 7, 7, pnp_id),
    [D_MANU_C] = CHR(P_R), [D_MANU] = ATTR(UUID_MANU, ESP_GATT_PERM_READ, sizeof(manu) - 1, sizeof(manu) - 1, manu),
};

static uint16_t hid_h[H_NB];
static esp_gatt_if_t s_if = ESP_GATT_IF_NONE;
static int s_svc_started;  // BAS and DIS services started so far

/* ------------------------------------------------------------------ connections */
typedef struct {
    bool used, enc;
    uint16_t conn_id;
    esp_bd_addr_t bda;
    uint16_t interval;  // units of 1.25 ms
    uint32_t sent, failed, merged;
    bool asked_timeout;     // asked this PC once for a longer supervision timeout
    uint8_t abs_buttons;    // buttons in the last absolute report sent
    bool abs_pending;       // newest absolute position, waiting for room in the TX queue
    uint8_t abs_rep[7];
} host_t;

static host_t s_host[HOGP_HOSTS];
static SemaphoreHandle_t s_lock;
static hogp_leds_cb_t s_leds_cb;
static bool s_adv_on, s_adv_ready;

static esp_ble_adv_params_t adv_params = {
    .adv_int_min = 0x20, .adv_int_max = 0x40,  // 20-40 ms
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

static uint8_t hid_uuid128[16] = {0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80,
                                  0x00, 0x10, 0x00, 0x00, 0x12, 0x18, 0x00, 0x00};

static esp_ble_adv_data_t adv_data = {
    .set_scan_rsp = false,
    .include_name = true,
    .include_txpower = false,
    .min_interval = 0x0006, .max_interval = 0x000C,  // 7.5-15 ms preferred connection interval
    .appearance = APPEARANCE,
    .service_uuid_len = sizeof(hid_uuid128), .p_service_uuid = hid_uuid128,
    .flag = ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT,
};

static int free_slots(void) {
    int n = 0;
    for (int i = 0; i < HOGP_HOSTS; i++) n += !s_host[i].used;
    return n;
}

// Advertise while a slot is free; bonded PCs reconnect to the same advertising.
static void adv_update(void) {
    if (!s_adv_ready) return;
    bool want = free_slots() > 0;
    if (want && !s_adv_on) {
        esp_ble_gap_start_advertising(&adv_params);
    } else if (!want && s_adv_on) {
        esp_ble_gap_stop_advertising();
    }
}

/* Each slot belongs to one PC (slot 0 = PC 1, slot 1 = PC 2), kept in NVS by address, so a PC
   keeps its side whatever order the PCs connect in. A new PC takes an empty slot, or else the slot
   of a PC that isn't connected. */
static uint8_t s_owner[HOGP_HOSTS][6];

static void owners_load(void) {
    nvs_handle_t h;
    size_t n = sizeof(s_owner);
    if (nvs_open("hogp", NVS_READONLY, &h) == ESP_OK) {
        nvs_get_blob(h, "owners", s_owner, &n);
        nvs_close(h);
    }
}

static void owners_save(void) {
    nvs_handle_t h;
    if (nvs_open("hogp", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "owners", s_owner, sizeof(s_owner));
        nvs_commit(h);
        nvs_close(h);
    }
}

static bool addr_zero(const uint8_t *b) {
    for (int i = 0; i < 6; i++)
        if (b[i]) return false;
    return true;
}

static int pick_slot_locked(const uint8_t *bda) {
    for (int i = 0; i < HOGP_HOSTS; i++)
        if (!s_host[i].used && !memcmp(s_owner[i], bda, 6)) return i;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < HOGP_HOSTS; i++)
            if (!s_host[i].used && (pass || addr_zero(s_owner[i]))) {
                memcpy(s_owner[i], bda, 6);
                owners_save();
                return i;
            }
    return -1;
}

static void owner_clear(const uint8_t *bda) {
    for (int i = 0; i < HOGP_HOSTS; i++)
        if (!memcmp(s_owner[i], bda, 6)) memset(s_owner[i], 0, 6);
    owners_save();
}

static int slot_by_conn(uint16_t conn_id) {
    for (int i = 0; i < HOGP_HOSTS; i++)
        if (s_host[i].used && s_host[i].conn_id == conn_id) return i;
    return -1;
}

static int slot_by_bda(const esp_bd_addr_t bda) {
    for (int i = 0; i < HOGP_HOSTS; i++)
        if (s_host[i].used && !memcmp(s_host[i].bda, bda, 6)) return i;
    return -1;
}

static const char *bda_str(const uint8_t *b, char *buf) {
    sprintf(buf, "%02x:%02x:%02x:%02x:%02x:%02x", b[0], b[1], b[2], b[3], b[4], b[5]);
    return buf;
}

/* ------------------------------------------------------------------ GAP */
void hogp_gap_event(esp_gap_ble_cb_event_t e, esp_ble_gap_cb_param_t *p) {
    char a[18];
    switch (e) {
    case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
        s_adv_ready = true;
        adv_update();
        break;
    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        // adv_kick() repeats the start while a slot is free; a repeat may fail harmlessly when the
        // controller is already advertising, so only log changes.
        if (p->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS) {
            if (!s_adv_on) ESP_LOGI(TAG, "advertising on");
            s_adv_on = true;
        }
        break;
    case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
        s_adv_on = false;
        ESP_LOGI(TAG, "advertising off");
        break;
    case ESP_GAP_BLE_AUTH_CMPL_EVT: {
        const esp_ble_auth_cmpl_t *ac = &p->ble_security.auth_cmpl;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int i = slot_by_bda(ac->bd_addr);
        if (i < 0) {  // address changed (resolvable private address): take the only unencrypted slot
            int cand = -1, n = 0;
            for (int k = 0; k < HOGP_HOSTS; k++)
                if (s_host[k].used && !s_host[k].enc) { cand = k; n++; }
            if (n == 1) i = cand;
        }
        if (i >= 0) s_host[i].enc = ac->success;
        xSemaphoreGive(s_lock);
        if (ac->success)
            ESP_LOGI(TAG, "host %d: encrypted, bonded with %s", i, bda_str(ac->bd_addr, a));
        else
            ESP_LOGW(TAG, "host %d: pairing failed, reason 0x%x", i, ac->fail_reason);
        break;
    }
    case ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT: {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int i = slot_by_bda(p->update_conn_params.bda);
        bool ask_timeout = false;
        if (i >= 0) {
            s_host[i].interval = p->update_conn_params.conn_int;
            // A PC that picks a short supervision timeout (macOS: 720 ms) drops whenever the shared radio
            // is busy for that long (mouse reconnect, Classic page). Ask once per connection for 15-30 ms
            // and 5 s; the PC may still say no.
            if (p->update_conn_params.timeout < 200 && !s_host[i].asked_timeout) {
                s_host[i].asked_timeout = true;
                ask_timeout = true;
            }
        }
        xSemaphoreGive(s_lock);
        if (ask_timeout) {
            esp_ble_conn_update_params_t cp = {.min_int = 12, .max_int = 24, .latency = 0, .timeout = 500};
            memcpy(cp.bda, p->update_conn_params.bda, 6);
            esp_ble_gap_update_conn_params(&cp);
            ESP_LOGI(TAG, "host %d: timeout %d ms is short, asking for 5 s", i, p->update_conn_params.timeout * 10);
        }
        // A BLE mouse/keyboard (we are central) may ask for 7.5-8.75 ms, which starves the PC links on
        // the shared radio (seen: congestion, then 0x22 / 0x8 drops). Holding it to 15 ms became a
        // tug-of-war (the iClever mouse re-asks for 11.25 ms every 2 s), so accept 11.25 ms and only
        // push back below that. Its latency is kept: it costs us no airtime.
        if (i < 0 && p->update_conn_params.status == ESP_BT_STATUS_SUCCESS && p->update_conn_params.conn_int < 9) {
            esp_ble_conn_update_params_t cp = {.min_int = 9, .max_int = 12,
                                               .latency = p->update_conn_params.latency,
                                               .timeout = p->update_conn_params.timeout};
            memcpy(cp.bda, p->update_conn_params.bda, 6);
            esp_ble_gap_update_conn_params(&cp);
            ESP_LOGI(TAG, "input device %s asked for %.2f ms: asking for 11.25-15 ms",
                     bda_str(p->update_conn_params.bda, a), p->update_conn_params.conn_int * 1.25f);
        }
        ESP_LOGI(TAG, "host %d: interval %.2f ms, latency %d, timeout %d ms", i,
                 p->update_conn_params.conn_int * 1.25f, p->update_conn_params.latency,
                 p->update_conn_params.timeout * 10);
        break;
    }
    default:
        break;
    }
}

/* ------------------------------------------------------------------ GATTS */
static void gatts_cb(esp_gatts_cb_event_t e, esp_gatt_if_t gif, esp_ble_gatts_cb_param_t *p) {
    char a[18];
    switch (e) {
    case ESP_GATTS_REG_EVT:
        s_if = gif;
        esp_ble_gap_set_device_name(DEVICE_NAME);
        esp_ble_gap_config_adv_data(&adv_data);
        esp_ble_gatts_create_attr_tab(hid_db, gif, H_NB, 0);
        break;
    case ESP_GATTS_CREAT_ATTR_TAB_EVT: {
        uint16_t uuid = p->add_attr_tab.svc_uuid.uuid.uuid16;
        if (p->add_attr_tab.status != ESP_GATT_OK) {
            ESP_LOGE(TAG, "attr table 0x%04x failed: 0x%x", uuid, p->add_attr_tab.status);
            break;
        }
        // Start the service; the next table is created on its START_EVT. Creating it here, while
        // this service is still starting, makes Bluedroid feed START_EVT into the table creation
        // (assert in future_ready).
        if (uuid == UUID_HID) memcpy(hid_h, p->add_attr_tab.handles, sizeof(hid_h));
        esp_ble_gatts_start_service(p->add_attr_tab.handles[0]);
        break;
    }
    case ESP_GATTS_START_EVT:
        if (p->start.status != ESP_GATT_OK) {
            ESP_LOGE(TAG, "service %d start failed: 0x%x", p->start.service_handle, p->start.status);
        } else if (p->start.service_handle == hid_h[H_SVC]) {
            esp_ble_gatts_create_attr_tab(bas_db, gif, B_NB, 1);
        } else if (s_svc_started++ == 0) {
            esp_ble_gatts_create_attr_tab(dis_db, gif, D_NB, 2);
        } else {
            ESP_LOGI(TAG, "services ready");
        }
        break;
    case ESP_GATTS_CONNECT_EVT: {
        // GATTS sees every LE link, also the ones we open as central to BLE keyboards/mice
        // (esp32-bt's HID host). Only links where we are the peripheral are PCs.
        if (p->connect.link_role != 1) break;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int i = pick_slot_locked(p->connect.remote_bda);
        if (i >= 0) {
            s_host[i] = (host_t){.used = true, .conn_id = p->connect.conn_id,
                                 .interval = p->connect.conn_params.interval};
            memcpy(s_host[i].bda, p->connect.remote_bda, 6);
        }
        s_adv_on = false;  // a connection ends legacy advertising
        xSemaphoreGive(s_lock);
        ESP_LOGI(TAG, "host %d: connected %s, conn %d, interval %.2f ms", i, bda_str(p->connect.remote_bda, a),
                 p->connect.conn_id, p->connect.conn_params.interval * 1.25f);
        if (i < 0) {
            esp_ble_gatts_close(gif, p->connect.conn_id);
            break;
        }
        esp_ble_set_encryption(p->connect.remote_bda, ESP_BLE_SEC_ENCRYPT);
        esp_ble_conn_update_params_t cp = {.min_int = 6, .max_int = 12, .latency = 0, .timeout = 400};
        memcpy(cp.bda, p->connect.remote_bda, 6);
        esp_ble_gap_update_conn_params(&cp);
        adv_update();
        break;
    }
    case ESP_GATTS_DISCONNECT_EVT: {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int i = slot_by_conn(p->disconnect.conn_id);
        if (i >= 0) s_host[i].used = false;
        xSemaphoreGive(s_lock);
        if (i < 0) break;  // a keyboard/mouse link, not a PC
        ESP_LOGI(TAG, "host %d: disconnected, reason 0x%x", i, p->disconnect.reason);
        adv_update();
        break;
    }
    case ESP_GATTS_WRITE_EVT: {
        int i = slot_by_conn(p->write.conn_id);
        uint16_t h = p->write.handle;
        if (h == hid_h[H_LED] && p->write.len >= 1) {
            if (s_leds_cb) s_leds_cb(i, p->write.value[0] & 0x07);
        } else if (h == hid_h[H_KBD_CCC] || h == hid_h[H_ABS_CCC] || h == hid_h[H_REL_CCC] || h == hid_h[H_CON_CCC]) {
            ESP_LOGI(TAG, "host %d: notifications %s on handle %d", i,
                     p->write.len && (p->write.value[0] & 1) ? "on" : "off", h);
        }
        break;
    }
    case ESP_GATTS_MTU_EVT:
        ESP_LOGI(TAG, "conn %d: MTU %d", p->mtu.conn_id, p->mtu.mtu);
        break;
    case ESP_GATTS_CONGEST_EVT:
        if (p->congest.congested) ESP_LOGW(TAG, "conn %d congested", p->congest.conn_id);
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ reports */
static void notify(int host, int idx, const uint8_t *data, uint16_t len) {
    if (host < 0 || host >= HOGP_HOSTS) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t h = s_host[host];
    xSemaphoreGive(s_lock);
    if (!h.used || !h.enc || s_if == ESP_GATT_IF_NONE) return;
    esp_err_t err = esp_ble_gatts_send_indicate(s_if, h.conn_id, hid_h[idx], len, (uint8_t *)data, false);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_host[host].used && s_host[host].conn_id == h.conn_id) {
        if (err == ESP_OK) s_host[host].sent++;
        else s_host[host].failed++;
    }
    xSemaphoreGive(s_lock);
}

bool hogp_ready(int host) {
    if (host < 0 || host >= HOGP_HOSTS) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool r = s_host[host].used && s_host[host].enc;
    xSemaphoreGive(s_lock);
    return r;
}

void hogp_kbd(int host, uint8_t mods, const uint8_t keys[6]) {
    uint8_t r[8] = {mods, 0, keys[0], keys[1], keys[2], keys[3], keys[4], keys[5]};
    notify(host, H_KBD, r, sizeof(r));
}

// Absolute reports carry the whole state, so a newer one replaces an unsent one. When the host's
// TX queue is full (two PCs share the radio, so connection events get skipped) the newest plain
// move waits in abs_rep and abs_task sends it once there is room. Button changes, wheel and pan are
// never merged: a click inside the wait would be lost.
static bool abs_plain(const uint8_t *r, uint8_t buttons) { return r[0] == buttons && !r[5] && !r[6]; }

void hogp_abs(int host, uint8_t buttons, uint16_t x, uint16_t y, int8_t wheel, int8_t pan) {
    uint8_t r[7] = {buttons, (uint8_t)x, (uint8_t)(x >> 8), (uint8_t)y, (uint8_t)(y >> 8), (uint8_t)wheel, (uint8_t)pan};
    if (host < 0 || host >= HOGP_HOSTS) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t *h = &s_host[host];
    bool ok = h->used && h->enc;
    bool room = ok && esp_ble_get_cur_sendable_packets_num(h->conn_id) > 0;
    bool plain = !wheel && !pan && (!h->abs_pending || abs_plain(h->abs_rep, buttons));
    if (ok && plain && (!room || h->abs_pending)) {
        if (h->abs_pending) h->merged++;
        memcpy(h->abs_rep, r, sizeof(r));
        h->abs_pending = true;
        xSemaphoreGive(s_lock);
        return;
    }
    uint8_t old[7];
    bool flush = h->abs_pending;
    if (flush) memcpy(old, h->abs_rep, sizeof(old));
    h->abs_pending = false;
    bool btn_change = h->abs_buttons != buttons;
    h->abs_buttons = buttons;
    xSemaphoreGive(s_lock);
    if (flush) notify(host, H_ABS, old, sizeof(old));
    notify(host, H_ABS, r, sizeof(r));
    // macOS moves the pointer from the absolute report but ignores its buttons (seen 2026-12-11: no
    // clicks, 0 failed reports). It does take buttons from the relative collection, so repeat button
    // changes there with no movement. Linux merges both collections into one input device with one
    // button state, so the repeat is a no-op there.
    if (btn_change) {
        uint8_t rr[5] = {buttons, 0, 0, 0, 0};
        notify(host, H_REL, rr, sizeof(rr));
    }
}

// Bluedroid marks advertising disabled when *any* LE link completes (l2cble_conn_comp), also the links
// we open as central to a BLE mouse/keyboard, and may then stop the controller's advertising without
// an ADV_STOP event. Seen: s_adv_on still true, the laptop hearing 1 advert in 6 s, the Mac unable to
// reconnect. So while a PC slot is free, start advertising again every 3 s.
static void adv_kick(void) {
    if (s_adv_ready && free_slots() > 0) esp_ble_gap_start_advertising(&adv_params);
}

static void abs_task(void *arg) {
    int kick = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(2) ? pdMS_TO_TICKS(2) : 1);  // 2 ms at 1 kHz tick; never 0 (busy loop)
        if (++kick >= 1500) {
            kick = 0;
            adv_kick();
        }
        for (int i = 0; i < HOGP_HOSTS; i++) {
            uint8_t r[7];
            bool send = false;
            xSemaphoreTake(s_lock, portMAX_DELAY);
            host_t *h = &s_host[i];
            if (h->abs_pending && (!h->used || !h->enc)) h->abs_pending = false;
            if (h->abs_pending && esp_ble_get_cur_sendable_packets_num(h->conn_id) > 0) {
                memcpy(r, h->abs_rep, sizeof(r));
                h->abs_pending = false;
                send = true;
            }
            xSemaphoreGive(s_lock);
            if (send) notify(i, H_ABS, r, sizeof(r));
        }
    }
}

void hogp_rel(int host, uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel, int8_t pan) {
    uint8_t r[5] = {buttons, (uint8_t)dx, (uint8_t)dy, (uint8_t)wheel, (uint8_t)pan};
    notify(host, H_REL, r, sizeof(r));
}

void hogp_consumer(int host, uint16_t usage) {
    uint8_t r[2] = {(uint8_t)usage, (uint8_t)(usage >> 8)};
    notify(host, H_CON, r, sizeof(r));
}

void hogp_status(void) {
    char a[18];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t copy[HOGP_HOSTS];
    memcpy(copy, s_host, sizeof(copy));
    bool adv = s_adv_on;
    xSemaphoreGive(s_lock);
    printf("own address %s, advertising %s\n", bda_str(esp_bt_dev_get_address(), a), adv ? "on" : "off");
    for (int i = 0; i < HOGP_HOSTS; i++) {
        if (!copy[i].used) {
            printf("  host %d: -\n", i);
            continue;
        }
        printf("  host %d: %s conn %d %s, interval %.2f ms, sent %lu, failed %lu, merged %lu\n", i,
               bda_str(copy[i].bda, a), copy[i].conn_id, copy[i].enc ? "encrypted" : "NOT encrypted",
               copy[i].interval * 1.25f, (unsigned long)copy[i].sent, (unsigned long)copy[i].failed,
               (unsigned long)copy[i].merged);
    }
    int n = esp_ble_get_bond_device_num();
    printf("  %d BLE bonds (PCs + BLE keyboards/mice)\n", n);
}

static int bond_list(esp_ble_bond_dev_t **out) {
    int n = esp_ble_get_bond_device_num();
    *out = NULL;
    if (n <= 0) return 0;
    *out = calloc(n, sizeof(**out));
    if (!*out) return 0;
    esp_ble_get_bond_device_list(&n, *out);
    return n;
}

void hogp_list_bonds(void) {
    char a[18];
    esp_ble_bond_dev_t *l;
    int n = bond_list(&l);
    printf("%d BLE bonds (PCs + BLE keyboards/mice):\n", n);
    for (int i = 0; i < n; i++) {
        bool irk = false;
        for (int k = 0; k < 16; k++) irk |= l[i].bond_key.pid_key.irk[k] != 0;
        char b[18];
        printf("  %d: %s  identity %s, IRK %s\n", i, bda_str(l[i].bd_addr, a),
               bda_str(l[i].bond_key.pid_key.static_addr, b), irk ? "yes" : "none");
    }
    free(l);
}

void hogp_forget(int idx) {
    char a[18];
    esp_ble_bond_dev_t *l;
    int n = bond_list(&l);
    if (idx >= 0 && idx < n) {
        esp_ble_remove_bond_device(l[idx].bd_addr);
        owner_clear(l[idx].bd_addr);
        printf("forgot %s\n", bda_str(l[idx].bd_addr, a));
    } else {
        printf("no bond %d\n", idx);
    }
    free(l);
}

void hogp_forget_all(void) {  // the two PCs only; BLE keyboards/mice share the bond list
    int n = 0;
    for (int i = 0; i < HOGP_HOSTS; i++) {
        if (addr_zero(s_owner[i])) continue;
        esp_ble_remove_bond_device(s_owner[i]);
        n++;
    }
    memset(s_owner, 0, sizeof(s_owner));
    owners_save();
    printf("forgot %d PC(s)\n", n);
}

/* ------------------------------------------------------------------ init */
esp_err_t hogp_init(hogp_leds_cb_t leds_cb) {
    s_leds_cb = leds_cb;
    s_lock = xSemaphoreCreateMutex();
    owners_load();
    xTaskCreate(abs_task, "hogp_abs", 2560, NULL, 6, NULL);

    // Just Works, LE Secure Connections, bonding; distribute encryption + identity keys both ways
    esp_ble_auth_req_t auth = ESP_LE_AUTH_REQ_SC_BOND;
    esp_ble_io_cap_t iocap = ESP_IO_CAP_NONE;
    uint8_t key_size = 16, keys = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth, 1);
    esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &iocap, 1);
    esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, 1);
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &keys, 1);
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &keys, 1);

    esp_err_t err = esp_ble_gatts_register_callback(gatts_cb);
    if (err == ESP_OK) err = esp_ble_gatts_app_register(0);
    if (err == ESP_OK) esp_ble_gatt_set_local_mtu(64);
    return err;
}
