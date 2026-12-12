// Tells each PC's OS from what it shows over its existing link, so the switch needs no setup for it.
// Acts as a GATT client on the same link (no new connection), once the link is encrypted:
//   macOS:  Device Information manufacturer "Apple Inc.", or Apple's own services
//   Linux:  Device Information PnP ID vendor 0x1D6B (Linux Foundation: BlueZ)
//   Windows: PnP ID or manufacturer from Microsoft (not seen yet: unverified)
// Anything else: nothing is reported and the PC keeps its OS profile.
// The result goes to the ESP32 as a setup line "os <name> auto", which a chosen OS overrides.
#include "os_detect.h"
#include <string.h>
#include "esp_gattc_api.h"
#include "esp_log.h"
#include "hogp.h"

static const char *TAG = "os_detect";
static esp_gatt_if_t s_if = ESP_GATT_IF_NONE;
static os_detect_report_t s_report;
static const char *s_os[HOGP_HOSTS];  // last OS told per PC, for os_detect_resend()

#define MAX_CONN 4
static struct {
    bool used;
    uint16_t conn;
    int host;
    bool apple, linux_, windows;
    uint8_t reads;  // answers still to come
} s_c[MAX_CONN];

static int find(uint16_t conn) {
    for (int i = 0; i < MAX_CONN; i++)
        if (s_c[i].used && s_c[i].conn == conn) return i;
    return -1;
}

static int s_pending_host = -1;  // the host whose open is under way (opens are one at a time per link)

static const uint8_t APPLE_CONTINUITY[16] = {0x66, 0x43, 0xae, 0x10, 0x79, 0x48, 0xf8, 0xa5,
                                              0x91, 0x45, 0xb4, 0xbb, 0x78, 0x1e, 0x61, 0xd0};
static const uint8_t APPLE_NEARBY[16] = {0xae, 0x04, 0x5d, 0xdc, 0x43, 0xd3, 0x90, 0x93,
                                          0x42, 0x45, 0x67, 0x49, 0xe0, 0x80, 0xa4, 0x9f};

static void read_uuid(uint16_t conn, uint16_t uuid16) {
    esp_bt_uuid_t u = {.len = ESP_UUID_LEN_16, .uuid.uuid16 = uuid16};
    if (esp_ble_gattc_read_by_type(s_if, conn, 1, 0xffff, &u, ESP_GATT_AUTH_REQ_NONE) == ESP_OK) {
        int i = find(conn);
        if (i >= 0) s_c[i].reads++;
    }
}

static void decide(int i) {
    const char *os = s_c[i].apple ? "mac" : s_c[i].windows ? "win" : s_c[i].linux_ ? "linux" : NULL;
    ESP_LOGI(TAG, "host %d: %s", s_c[i].host, os ? os : "unknown OS, keeping its profile");
    if (s_c[i].host >= 0 && s_c[i].host < HOGP_HOSTS) s_os[s_c[i].host] = os;
    if (os && s_report) {
        char line[24];
        snprintf(line, sizeof(line), "os %s auto", os);
        s_report(s_c[i].host, line);
    }
}

static void cb(esp_gattc_cb_event_t ev, esp_gatt_if_t gif, esp_ble_gattc_cb_param_t *p) {
    switch (ev) {
    case ESP_GATTC_REG_EVT:
        s_if = gif;
        break;
    case ESP_GATTC_OPEN_EVT: {
        int host = s_pending_host;
        s_pending_host = -1;
        if (p->open.status != ESP_GATT_OK || host < 0) {
            ESP_LOGW(TAG, "host %d: no client link (0x%x)", host, p->open.status);
            break;
        }
        int i = find(p->open.conn_id);
        for (int k = 0; i < 0 && k < MAX_CONN; k++)
            if (!s_c[k].used) i = k;
        if (i < 0) break;
        s_c[i] = (typeof(s_c[i])){.used = true, .conn = p->open.conn_id, .host = host};
        esp_ble_gattc_search_service(gif, p->open.conn_id, NULL);
        break;
    }
    case ESP_GATTC_SEARCH_RES_EVT: {
        int i = find(p->search_res.conn_id);
        const esp_bt_uuid_t *u = &p->search_res.srvc_id.uuid;
        if (i >= 0 && u->len == ESP_UUID_LEN_128 &&
            (!memcmp(u->uuid.uuid128, APPLE_CONTINUITY, 16) || !memcmp(u->uuid.uuid128, APPLE_NEARBY, 16)))
            s_c[i].apple = true;
        break;
    }
    case ESP_GATTC_SEARCH_CMPL_EVT: {
        int i = find(p->search_cmpl.conn_id);
        if (i < 0) break;
        s_c[i].reads = 0;
        read_uuid(p->search_cmpl.conn_id, 0x2a29);  // manufacturer name
        read_uuid(p->search_cmpl.conn_id, 0x2a50);  // PnP ID
        if (!s_c[i].reads) decide(i);
        break;
    }
    case ESP_GATTC_READ_CHAR_EVT: {
        int i = find(p->read.conn_id);
        if (i < 0) break;
        if (p->read.status == ESP_GATT_OK) {
            const uint8_t *v = p->read.value;
            uint16_t n = p->read.value_len;
            if (n == 7 && v[0] >= 1 && v[0] <= 2) {  // PnP ID: source, vendor, product, version
                uint16_t vendor = v[1] | v[2] << 8;
                if (v[0] == 2 && vendor == 0x1d6b) s_c[i].linux_ = true;      // USB-IF id: Linux Foundation
                if (v[0] == 2 && vendor == 0x05ac) s_c[i].apple = true;       // USB-IF id: Apple
                if (v[0] == 1 && vendor == 0x004c) s_c[i].apple = true;       // Bluetooth SIG id: Apple
                if ((v[0] == 1 && vendor == 0x0006) || (v[0] == 2 && vendor == 0x045e)) s_c[i].windows = true;  // Microsoft
            } else if (n >= 5 && !memcmp(v, "Apple", 5)) {
                s_c[i].apple = true;
            } else if (n >= 9 && !memcmp(v, "Microsoft", 9)) {
                s_c[i].windows = true;
            }
        }
        if (s_c[i].reads && --s_c[i].reads == 0) decide(i);
        break;
    }
    case ESP_GATTC_DISCONNECT_EVT: {
        int i = find(p->disconnect.conn_id);
        if (i >= 0) s_c[i].used = false;
        break;
    }
    default:
        break;
    }
}

void os_detect_resend(void) {
    for (int h = 0; h < HOGP_HOSTS; h++)
        if (s_os[h] && s_report) {
            char line[24];
            snprintf(line, sizeof(line), "os %s auto", s_os[h]);
            s_report(h, line);
        }
}

void os_detect_init(os_detect_report_t report) {
    s_report = report;
    esp_ble_gattc_register_callback(cb);
    esp_ble_gattc_app_register(0x66);
}

// Called by hogp once a PC's link is encrypted (bda: the address it connected from).
void hogp_host_secured(int host, const uint8_t *bda) {
    if (s_if == ESP_GATT_IF_NONE) return;
    s_pending_host = host;
    // the link exists, so this only attaches the client to it; the address type is not used
    if (esp_ble_gattc_open(s_if, (uint8_t *)bda, BLE_ADDR_TYPE_RANDOM, true) != ESP_OK) s_pending_host = -1;
}
