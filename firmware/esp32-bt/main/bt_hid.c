#include "bt_hid.h"

#include <stdlib.h>
#include <string.h>

#include "bt_gap.h"
#include "devices.h"
#include "esp_bt_defs.h"
#include "esp_check.h"
#include "esp_gap_ble_api.h"
#include "esp_gattc_api.h"
#include "esp_hidh.h"
#include "esp_hidh_gattc.h" // VERIFY: declares esp_hidh_gattc_event_handler (esp_hid component, BLE builds)
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hid_parser.h"
#include "km_proto.h"
#include "link.h"
#include "sdkconfig.h"

static const char *TAG = "bt_hid";

#define MAX_MAPS            4       // report maps kept per device
#define OPEN_TIMEOUT_MS     30000   // pairing: connect + security + SDP/GATT discovery
#define CLASSIC_BOOT_WAIT_MS 8000   // boot reconnect attempt per Classic device

typedef struct {
    esp_hidh_dev_t *dev;            // NULL = not connected
    uint8_t transport;
    hidp_layout_t *lay[MAX_MAPS];   // NULL = map missing or unparsable -> boot fallback
    uint8_t nmaps;
    bool has_out;                   // keyboard LED output report
    uint8_t out_map, out_id;
    uint16_t out_len;
    uint8_t last_kbd[7];            // mods + keys[6]
    uint16_t last_cons;
    uint8_t last_btn;
} slot_rt_t;

typedef enum { REQ_PAIR, REQ_FORGET } req_t;

static slot_rt_t s_rt[DEV_MAX];
static SemaphoreHandle_t s_lock;    // protects s_rt, s_pend, s_last_count; never held across blocking esp_hidh calls
static QueueHandle_t s_q;
static uint8_t s_leds;
static hidp_layout_t s_boot_kbd, s_boot_mouse;

// connection being waited for by the worker (pairing / Classic boot reconnect)
static struct {
    bool active;
    uint8_t bda[6];
    int addr_type;      // -1 = keep stored
    bool ok;
} s_pend;
static SemaphoreHandle_t s_pend_sem;

static volatile bool s_pairing;   // suppress count-change IDLE frames between PAIRING and PAIRED/FAIL
static int s_last_count = -1;

// ---------------------------------------------------------------- helpers

static int slot_by_dev_locked(esp_hidh_dev_t *dev) {
    for (int i = 0; i < DEV_MAX; i++)
        if (dev && s_rt[i].dev == dev) return i;
    return -1;
}

static int count_locked(void) {
    int n = 0;
    for (int i = 0; i < DEV_MAX; i++) n += s_rt[i].dev ? 1 : 0;
    return n;
}

static void free_layouts(slot_rt_t *r) {
    for (int m = 0; m < MAX_MAPS; m++) {
        free(r->lay[m]);
        r->lay[m] = NULL;
    }
    r->nmaps = 0;
}

static void send_count_if_changed(void) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = count_locked();
    bool send = !s_pairing && n != s_last_count;
    if (send) s_last_count = n;
    xSemaphoreGive(s_lock);
    if (send) link_send_status(KM_BT_IDLE, (uint8_t)n);
}

static volatile bool s_pairing_status;
bool bt_hid_is_pairing(void) { return s_pairing_status; }

static void send_status_now(uint8_t state) {
    s_pairing_status = state == KM_BT_PAIRING;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = count_locked();
    if (state == KM_BT_IDLE) s_last_count = n;
    xSemaphoreGive(s_lock);
    link_send_status(state, (uint8_t)n);
}

static bool is_connected_bda(const uint8_t bda[6]) {
    bool r = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < DEV_MAX && !r; i++) {
        if (!s_rt[i].dev) continue;
        const uint8_t *b = esp_hidh_dev_bda_get(s_rt[i].dev);
        r = b && memcmp(b, bda, 6) == 0;
    }
    xSemaphoreGive(s_lock);
    return r;
}

static void pend_begin(const uint8_t bda[6], int addr_type) {
    xSemaphoreTake(s_pend_sem, 0); // drop a stale give before arming
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(s_pend.bda, bda, 6);
    s_pend.addr_type = addr_type;
    s_pend.ok = false;
    s_pend.active = true;
    xSemaphoreGive(s_lock);
}

// BLE address type recorded for a pending connect to bda, or -1 (keep the stored one).
static int pend_addr_type(const uint8_t *bda) {
    int at = -1;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_pend.active && bda && memcmp(s_pend.bda, bda, 6) == 0) at = s_pend.addr_type;
    xSemaphoreGive(s_lock);
    return at;
}

// Called from the hidh callback: finishes a pending wait if bda matches.
static void pend_finish(const uint8_t *bda, bool ok) {
    bool give = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_pend.active && bda && memcmp(s_pend.bda, bda, 6) == 0) {
        s_pend.ok = ok;
        s_pend.active = false;
        give = true;
    }
    xSemaphoreGive(s_lock);
    if (give) xSemaphoreGive(s_pend_sem);
}

static bool pend_wait(uint32_t ms) {
    bool got = xSemaphoreTake(s_pend_sem, pdMS_TO_TICKS(ms)) == pdTRUE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = got && s_pend.ok;
    s_pend.active = false;
    xSemaphoreGive(s_lock);
    return ok;
}

// ---------------------------------------------------------------- LEDs

typedef struct {
    esp_hidh_dev_t *dev;
    uint8_t map, id;
    uint16_t len;
} led_target_t;

static void send_leds_to(const led_target_t *t, int n, uint8_t bits) {
    for (int i = 0; i < n; i++) {
        uint8_t buf[8] = {0};
        size_t len = t[i].len ? t[i].len : 1;
        if (len > sizeof(buf)) len = sizeof(buf);
        buf[0] = bits & (KM_LED_NUM | KM_LED_CAPS | KM_LED_SCROLL); // HID LED page order: Num, Caps, Scroll
        // VERIFY: esp_hidh_dev_output_set() returns an error (not a crash) if the device closed between
        // our unlock and this call - esp_hidh checks esp_hidh_dev_exists() internally in v5.x.
        esp_err_t e = esp_hidh_dev_output_set(t[i].dev, t[i].map, t[i].id, buf, len);
        if (e != ESP_OK) ESP_LOGW(TAG, "LED output_set failed: %s", esp_err_to_name(e));
    }
}

void bt_hid_set_leds(uint8_t bits) {
    if (!s_lock) return;
    led_target_t t[DEV_MAX];
    int n = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_leds = bits;
    for (int i = 0; i < DEV_MAX; i++) {
        if (s_rt[i].dev && s_rt[i].has_out)
            t[n++] = (led_target_t){s_rt[i].dev, s_rt[i].out_map, s_rt[i].out_id, s_rt[i].out_len};
    }
    xSemaphoreGive(s_lock);
    // Not holding s_lock here: a BLE write can wait for a GATT callback while the hidh event task
    // needs s_lock to deliver input.
    send_leds_to(t, n, bits);
}

// ---------------------------------------------------------------- open / close / input

// Rev D (esp32-revd) overrides this to tune a link as it opens (e.g. no sniff mode for a mouse).
__attribute__((weak)) void bt_hid_open_hook(int slot, const uint8_t bda[6], uint8_t transport, bool kbd_leds) {}
// Rev D overrides these to let a Classic device save power while nothing comes from it. held: a key or
// button is down after this report.
__attribute__((weak)) void bt_hid_input_hook(int slot, bool held) { (void)slot; (void)held; }
__attribute__((weak)) void bt_hid_close_hook(int slot) { (void)slot; }
// Rev D overrides this to learn each device's vendor ID by its source (an Apple keyboard keeps its Cmd key).
__attribute__((weak)) void bt_hid_vendor_hook(uint8_t src, uint16_t vendor) { (void)src; (void)vendor; }
// Rev D overrides this to tell a dropped keyboard or mouse from a sleeping one (the PC lights' dark wink).
__attribute__((weak)) void bt_hid_slot_hook(int slot, bt_hid_slot_ev_t ev) { (void)slot; (void)ev; }

static void on_open(esp_hidh_dev_t *dev) {
    const uint8_t *bda = esp_hidh_dev_bda_get(dev);
    if (!bda) return;
    esp_hid_transport_t tr = esp_hidh_dev_transport_get(dev);

    // Parse report maps (outside the lock: this is the slow part).
    slot_rt_t n = {0};
    n.dev = dev;
    n.transport = (uint8_t)tr;
    size_t num_maps = 0;
    esp_hid_raw_report_map_t *maps = NULL;
    // VERIFY: maps points into esp_hidh's device data (not to be freed by us).
    if (esp_hidh_dev_report_maps_get(dev, &num_maps, &maps) == ESP_OK && maps) {
        n.nmaps = (uint8_t)(num_maps > MAX_MAPS ? MAX_MAPS : num_maps);
        for (int m = 0; m < n.nmaps; m++) {
            hidp_layout_t *l = calloc(1, sizeof(hidp_layout_t));
            if (l && maps[m].data && hidp_parse(maps[m].data, maps[m].len, l)) {
                n.lay[m] = l;
            } else {
                free(l); // NULL layout -> boot keyboard/mouse fallback chosen by the input event usage
                ESP_LOGW(TAG, "map %d: nothing usable, using boot fallback", m);
            }
        }
    }

    // Keyboard OUTPUT report for LEDs.
    size_t num_rep = 0;
    esp_hid_report_item_t *reps = NULL;
    // VERIFY: esp_hidh_dev_reports_get() mallocs the array and the caller frees it (true in v5.x esp_hidh.c).
    if (esp_hidh_dev_reports_get(dev, &num_rep, &reps) == ESP_OK && reps) {
        for (size_t i = 0; i < num_rep; i++) {
            if (reps[i].report_type == ESP_HID_REPORT_TYPE_OUTPUT && (reps[i].usage & ESP_HID_USAGE_KEYBOARD) &&
                reps[i].protocol_mode == ESP_HID_PROTOCOL_MODE_REPORT) {
                n.has_out = true;
                n.out_map = reps[i].map_index;
                n.out_id = (uint8_t)reps[i].report_id;
                n.out_len = reps[i].value_len;
                break;
            }
        }
        free(reps);
    }

    int slot = devices_add(bda, (uint8_t)tr, pend_addr_type(bda), esp_hidh_dev_name_get(dev));
    if (slot < 0) {
        ESP_LOGW(TAG, "device list full, closing " ESP_BD_ADDR_STR, ESP_BD_ADDR_HEX(bda));
        free_layouts(&n);
        pend_finish(bda, false);
        esp_hidh_dev_close(dev);
        return;
    }

    uint8_t leds;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    free_layouts(&s_rt[slot]);
    s_rt[slot] = n;
    leds = s_leds;
    xSemaphoreGive(s_lock);
    pend_finish(bda, true); // after s_rt is updated, so the worker's PAIRED count includes this device
    uint16_t vendor = esp_hidh_dev_vendor_id_get(dev);
    ESP_LOGI(TAG, "slot %d open: %s '%s' maps %d leds %d vendor 0x%04x", slot, tr == ESP_HID_TRANSPORT_BLE ? "BLE" : "BT",
             esp_hidh_dev_name_get(dev), n.nmaps, n.has_out, vendor);

    bt_hid_vendor_hook(KM_SRC_BT(slot), vendor);
    bt_hid_slot_hook(slot, BT_HID_SLOT_OPEN);
    bt_hid_open_hook(slot, bda, (uint8_t)tr, n.has_out);

    if (n.has_out) {
        led_target_t t = {dev, n.out_map, n.out_id, n.out_len};
        send_leds_to(&t, 1, leds);
    }
    send_count_if_changed();
}

static void on_close(esp_hidh_dev_t *dev) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int slot = slot_by_dev_locked(dev);
    if (slot >= 0) {
        free_layouts(&s_rt[slot]);
        memset(&s_rt[slot], 0, sizeof(s_rt[slot]));
    }
    xSemaphoreGive(s_lock);
    if (slot < 0) return;
    bt_hid_slot_hook(slot, BT_HID_SLOT_CLOSE);
    ESP_LOGI(TAG, "slot %d closed", slot);
    bt_hid_close_hook(slot);
    uint8_t src = KM_SRC_BT(slot);
    link_send(KM_T_SRC_GONE, &src, 1);
    send_count_if_changed();
}

static void on_input(esp_hidh_dev_t *dev, uint16_t map_index, uint16_t report_id, esp_hid_usage_t usage,
                     const uint8_t *data, uint16_t len) {
    uint8_t kbd[8], mouse[8], cons[3];
    bool send_kbd = false, send_mouse = false, send_cons = false, input = false, held = false;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    int slot = slot_by_dev_locked(dev);
    if (slot < 0) {
        xSemaphoreGive(s_lock);
        return;
    }
    bt_hid_slot_hook(slot, BT_HID_SLOT_INPUT);  // any report counts, even one parsed to nothing
    slot_rt_t *r = &s_rt[slot];
    const hidp_layout_t *lay = map_index < r->nmaps ? r->lay[map_index] : NULL;
    if (!lay) {
        if (!(usage & (ESP_HID_USAGE_KEYBOARD | ESP_HID_USAGE_MOUSE))) usage = esp_hidh_dev_usage_get(dev);
        if (usage & ESP_HID_USAGE_KEYBOARD) lay = &s_boot_kbd;
        else if (usage & ESP_HID_USAGE_MOUSE) lay = &s_boot_mouse;
    }
    if (!lay) {
        xSemaphoreGive(s_lock);
        return;
    }

    uint8_t rid = lay->uses_ids ? (uint8_t)report_id : 0;
    // esp_hidh delivers data WITHOUT the report-ID byte on both transports: BLE notifications never
    // carry it (the ID comes from the Report Reference descriptor), and bt_hidh.c strips data[0] for
    // Classic when the map uses report IDs. Belt and braces for Classic: if the data is exactly one byte
    // longer than the report and starts with its ID, drop that byte.
    // VERIFY: bt_hidh.c ESP_HIDH_DATA_IND_EVT handling in your IDF version (report_id/data/len it posts).
    if (r->transport == ESP_HID_TRANSPORT_BT && lay->uses_ids && len > 0 && data[0] == rid) {
        for (uint8_t i = 0; i < lay->count; i++) {
            const hidp_report_t *hr = &lay->reports[i];
            if (hr->id == rid && hr->total_bits && len == (uint16_t)((hr->total_bits + 7) / 8 + 1)) {
                data++;
                len--;
                break;
            }
        }
    }

    hidp_result_t res;
    if (hidp_process(lay, rid, data, len, &res)) {
        uint8_t src = KM_SRC_BT(slot);
        if (res.has_kbd) {
            uint8_t cur[7] = {res.mods};
            memcpy(&cur[1], res.keys, 6);
            if (memcmp(cur, r->last_kbd, sizeof(cur)) != 0) {
                memcpy(r->last_kbd, cur, sizeof(cur));
                kbd[0] = src;
                memcpy(&kbd[1], cur, 7);
                send_kbd = true;
            }
        }
        if (res.has_mouse) {
            r->last_btn = res.buttons;
            mouse[0] = src;
            mouse[1] = res.buttons;
            km_put16(&mouse[2], res.dx);
            km_put16(&mouse[4], res.dy);
            mouse[6] = (uint8_t)res.wheel;
            mouse[7] = (uint8_t)res.pan;
            send_mouse = true;
        }
        if (res.has_consumer && res.consumer != r->last_cons) {
            r->last_cons = res.consumer;
            cons[0] = src;
            km_put16(&cons[1], res.consumer);
            send_cons = true;
        }
        input = true;
        held = r->last_btn || r->last_cons;
        for (size_t i = 0; i < sizeof(r->last_kbd); i++) held |= r->last_kbd[i] != 0;
    }
    xSemaphoreGive(s_lock);

    if (input) bt_hid_input_hook(slot, held);

    if (send_kbd) link_send(KM_T_KBD, kbd, sizeof(kbd));
    if (send_mouse) link_send(KM_T_MOUSE, mouse, sizeof(mouse));
    if (send_cons) link_send(KM_T_CONSUMER, cons, sizeof(cons));
}

static void hidh_cb(void *handler_args, esp_event_base_t base, int32_t id, void *event_data) {
    esp_hidh_event_t event = (esp_hidh_event_t)id;
    esp_hidh_event_data_t *p = (esp_hidh_event_data_t *)event_data;
    switch (event) {
    case ESP_HIDH_OPEN_EVENT:
        if (p->open.status == ESP_OK && p->open.dev) {
            on_open(p->open.dev);
        } else {
            const uint8_t *bda = p->open.dev ? esp_hidh_dev_bda_get(p->open.dev) : NULL;
            ESP_LOGW(TAG, "open failed: %s", esp_err_to_name(p->open.status));
            if (bda) pend_finish(bda, false);
            else {
                // VERIFY: on some failures esp_hidh posts OPEN with dev == NULL; then fail any pending wait.
                xSemaphoreTake(s_lock, portMAX_DELAY);
                bool act = s_pend.active;
                uint8_t b[6];
                memcpy(b, s_pend.bda, 6);
                xSemaphoreGive(s_lock);
                if (act) pend_finish(b, false);
            }
        }
        break;
    case ESP_HIDH_INPUT_EVENT:
        on_input(p->input.dev, p->input.map_index, p->input.report_id, p->input.usage, p->input.data,
                 p->input.length);
        break;
    case ESP_HIDH_CLOSE_EVENT:
        // VERIFY: in v5.x esp_hidh frees the device itself after this event (the v4.x example called
        // esp_hidh_dev_free() here). We only drop our pointer.
        on_close(p->close.dev);
        break;
    case ESP_HIDH_BATTERY_EVENT:
        ESP_LOGI(TAG, "battery %d%%", p->battery.level);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- worker: pair / forget / reconnect

static void do_pair(void) {
    s_pairing = true;
    send_status_now(KM_BT_PAIRING);

    bool ok = false;
    bt_scan_result_t best;
    if (bt_gap_scan_best(CONFIG_KM_PAIR_SCAN_SECONDS, is_connected_bda, &best)) {
        ESP_LOGI(TAG, "pairing " ESP_BD_ADDR_STR " (%s, rssi %d)", ESP_BD_ADDR_HEX(best.bda),
                 best.transport == ESP_HID_TRANSPORT_BLE ? "BLE" : "BT", best.rssi);
        // A device in pairing mode has usually dropped its old keys; drop ours too so security starts fresh.
        bt_gap_remove_bond(best.bda, best.transport);
        // BLE: ask for 7.5 ms from the start (the mouse reports on every connection event, so a short
        // fixed interval gives the PCs evenly spaced motion), and retry: with a Classic keyboard on the
        // same radio the first connect often fails to sync (HCI 0x3e, seen with a dual-mode mouse).
        int tries = best.transport == ESP_HID_TRANSPORT_BLE ? 4 : 1;
        if (best.transport == ESP_HID_TRANSPORT_BLE) esp_ble_gap_set_prefer_conn_params(best.bda, 6, 9, 0, 300);
        for (int t = 0; t < tries && !ok; t++) {
            if (t) {
                ESP_LOGW(TAG, "pair connect failed, retry %d of %d", t, tries - 1);
                vTaskDelay(pdMS_TO_TICKS(300));
            }
            pend_begin(best.bda, best.addr_type);
            // BLE: esp_hidh_dev_open blocks until connected + discovered (NULL on failure).
            // Classic: returns at once, the result arrives as ESP_HIDH_OPEN_EVENT.
            if (esp_hidh_dev_open(best.bda, (esp_hid_transport_t)best.transport, best.addr_type)) ok = pend_wait(OPEN_TIMEOUT_MS);
            else pend_wait(0);
        }
    }

    // KM_BT_PAIRED / KM_BT_PAIR_FAIL carry the connected count, then IDLE.
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = count_locked();
    xSemaphoreGive(s_lock);
    s_pairing_status = false;  // a status other than PAIRING
    link_send_status(ok ? KM_BT_PAIRED : KM_BT_PAIR_FAIL, (uint8_t)n);
    s_pairing = false;
    send_status_now(KM_BT_IDLE);
}

static void do_forget(void) {
    esp_hidh_dev_t *devs[DEV_MAX];
    int n = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < DEV_MAX; i++)
        if (s_rt[i].dev) devs[n++] = s_rt[i].dev;
    xSemaphoreGive(s_lock);
    for (int i = 0; i < n; i++) esp_hidh_dev_close(devs[i]);

    for (int t = 0; t < 30; t++) { // wait up to 3 s for the CLOSE events (they send KM_T_SRC_GONE)
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int c = count_locked();
        xSemaphoreGive(s_lock);
        if (!c) break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    bt_gap_remove_all_bonds();
    devices_clear();
    send_status_now(KM_BT_IDLE);
}

static bool slot_connected(int slot) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool c = s_rt[slot].dev != NULL;
    xSemaphoreGive(s_lock);
    return c;
}

// One pass over disconnected stored devices of one transport. Stops early when a command is queued.
static void reconnect_pass(esp_hid_transport_t which) {
    for (int s = 0; s < DEV_MAX; s++) {
        if (uxQueueMessagesWaiting(s_q)) return;
        dev_rec_t d;
        if (!devices_get(s, &d) || d.transport != which || slot_connected(s)) continue;
        ESP_LOGI(TAG, "reconnect slot %d", s);
        pend_begin(d.bda, -1);
        if (which == ESP_HID_TRANSPORT_BLE) {
            // Blocks until connected or the BLE connection-establishment timeout
            // (CONFIG_BT_BLE_ESTAB_LINK_CONN_TOUT) expires; the device must be advertising.
            // 7.5-11.25 ms, no skipped events, from the first packet (rev D refuses the device's later
            // requests to change that, see main.c).
            esp_ble_gap_set_prefer_conn_params(d.bda, 6, 9, 0, 300);
            if (esp_hidh_dev_open(d.bda, ESP_HID_TRANSPORT_BLE, d.addr_type)) pend_wait(2000); // let OPEN land
            else pend_wait(0);
        } else {
#if CONFIG_BT_CLASSIC_ENABLED
            if (esp_hidh_dev_open(d.bda, ESP_HID_TRANSPORT_BT, 0)) pend_wait(CLASSIC_BOOT_WAIT_MS);
            else pend_wait(0);
#else
            pend_wait(0); // Classic record on a BLE-only chip (e.g. NVS carried over): skip it
#endif
        }
    }
}

static void worker_task(void *arg) {
    // Boot: page every stored Classic device once (later they reconnect to us themselves on a key
    // press; we stay connectable), then BLE devices now and every CONFIG_KM_BLE_RETRY_MS.
#if CONFIG_BT_CLASSIC_ENABLED
    reconnect_pass(ESP_HID_TRANSPORT_BT);
#endif
    reconnect_pass(ESP_HID_TRANSPORT_BLE);
    // Plug and play: while no keyboard or mouse is remembered, look for one in pairing mode by
    // itself, now and every 30 s, so a new switch needs no button press.
    const TickType_t AUTO_PAIR = pdMS_TO_TICKS(30000);
    TickType_t last_auto = xTaskGetTickCount() - AUTO_PAIR;
    for (;;) {
        if (devices_count() == 0 && !s_pairing && xTaskGetTickCount() - last_auto >= AUTO_PAIR) {
            ESP_LOGI(TAG, "no keyboard or mouse remembered: looking for one in pairing mode");
            do_pair();
            last_auto = xTaskGetTickCount();
            continue;
        }
        req_t r;
        if (xQueueReceive(s_q, &r, pdMS_TO_TICKS(CONFIG_KM_BLE_RETRY_MS)) == pdTRUE) {
            if (r == REQ_PAIR) do_pair();
            else if (r == REQ_FORGET) do_forget();
            continue;
        }
        reconnect_pass(ESP_HID_TRANSPORT_BLE);
    }
}

void bt_hid_request_pair(void) {
    req_t r = REQ_PAIR;
    if (s_q && !s_pairing) xQueueSend(s_q, &r, 0);
}

void bt_hid_request_forget(void) {
    req_t r = REQ_FORGET;
    if (s_q) xQueueSend(s_q, &r, 0);
}

esp_err_t bt_hid_init(void) {
    s_lock = xSemaphoreCreateMutex();
    s_pend_sem = xSemaphoreCreateBinary();
    s_q = xQueueCreate(4, sizeof(req_t));
    hidp_boot_keyboard(&s_boot_kbd);
    hidp_boot_mouse(&s_boot_mouse);

    // BLE side of esp_hidh runs on GATT client events that the application must route to it.
    ESP_RETURN_ON_ERROR(esp_ble_gattc_register_callback(esp_hidh_gattc_event_handler), TAG, "gattc cb");
    esp_hidh_config_t cfg = {
        .callback = hidh_cb,
        .event_stack_size = 4096,
        .callback_arg = NULL,
    };
    ESP_RETURN_ON_ERROR(esp_hidh_init(&cfg), TAG, "esp_hidh_init");

    send_status_now(KM_BT_IDLE); // boot status, count 0
    xTaskCreate(worker_task, "km_bt_worker", 4096, NULL, 5, NULL);
    return ESP_OK;
}
