// Rev D glue: stands in for esp32-bt's link.c. Where rev A sent the Bluetooth host's events over
// UART to RP2040-A, here they go straight into km_core (rev A's switching logic), and km_core's
// reports go out over BLE to PC 1 (hogp slot 0) or PC 2 (slot 1).

#include "km_glue.h"

#include <string.h>

#include "bt_hid.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hogp.h"
#include "km_core.h"
#include "km_proto.h"
#include "link.h"

static const char *TAG = "glue";

static SemaphoreHandle_t s_km;   // km_core is not thread-safe: BT host events, console, button, LEDs
static volatile uint8_t s_bt_state, s_bt_count;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

/* ------------------------------------------------------------ km_core -> PCs (hogp) */
static void out_kbd(uint8_t pc, uint8_t mods, const uint8_t keys[6]) { hogp_kbd(pc, mods, keys); }
static void out_abs(uint8_t pc, uint8_t b, uint16_t x, uint16_t y, int8_t w, int8_t p) { hogp_abs(pc, b, x, y, w, p); }
static void out_rel(uint8_t pc, uint8_t b, int8_t dx, int8_t dy, int8_t w, int8_t p) { hogp_rel(pc, b, dx, dy, w, p); }
static void out_consumer(uint8_t pc, uint16_t usage) { hogp_consumer(pc, usage); }
static void out_leds(uint8_t leds) { bt_hid_set_leds(leds); }

static void out_switch(uint8_t pc) {
    // the PC we left must not see stuck keys or buttons
    uint8_t other = pc == KM_PC1 ? KM_PC2 : KM_PC1, none[6] = {0};
    hogp_kbd(other, 0, none);
    hogp_consumer(other, 0);
    hogp_rel(other, 0, 0, 0, 0, 0);
    ESP_LOGI(TAG, "active: PC %d", pc + 1);
}

static void out_action(km_action_t a) {
    switch (a) {
    case KM_ACT_PAIR: bt_hid_request_pair(); break;
    case KM_ACT_FORGET: bt_hid_request_forget(); break;
    default: break;
    }
}

static const km_out_t OUT = {
    .send_kbd = out_kbd,
    .send_abs = out_abs,
    .send_rel = out_rel,
    .send_consumer = out_consumer,
    .set_keyboard_leds = out_leds,
    .on_switch = out_switch,
    .on_action = out_action,
};

/* ------------------------------------------------------------ BT host -> km_core (link.h API) */
void link_init(link_frame_cb_t on_frame) { (void)on_frame; }

void link_send(uint8_t type, const void *payload, uint8_t len) {
    const uint8_t *p = payload;
    uint32_t now = now_ms();
    xSemaphoreTake(s_km, portMAX_DELAY);
    switch (type) {
    case KM_T_KBD:
        if (len >= 8) km_core_kbd(p[0], p[1], &p[2], now);
        break;
    case KM_T_MOUSE:
        if (len >= 8) km_core_mouse(p[0], p[1], km_get16s(&p[2]), km_get16s(&p[4]), (int8_t)p[6], (int8_t)p[7]);
        break;
    case KM_T_CONSUMER:
        if (len >= 3) km_core_consumer(p[0], km_get16u(&p[1]));
        break;
    case KM_T_SRC_GONE:
        if (len >= 1) km_core_src_gone(p[0]);
        break;
    default:
        break;
    }
    xSemaphoreGive(s_km);
}

void link_send_status(uint8_t state, uint8_t count) {
    static const char *names[] = {"idle", "pairing", "paired", "pair failed"};
    s_bt_state = state;
    s_bt_count = count;
    ESP_LOGI(TAG, "keyboards/mice: %s, %d connected", state < 4 ? names[state] : "?", count);
}

/* ------------------------------------------------------------ PCs -> km_core */
static void on_pc_leds(int host, uint8_t leds) {
    if (host < 0) return;
    xSemaphoreTake(s_km, portMAX_DELAY);
    km_core_pc_leds((uint8_t)host, leds);
    xSemaphoreGive(s_km);
}

// A PC that isn't connected and encrypted is never switched to.
static void ready_task(void *arg) {
    bool last[2] = {false, false};
    for (;;) {
        for (int pc = 0; pc < 2; pc++) {
            bool r = hogp_ready(pc);
            if (r != last[pc]) {
                last[pc] = r;
                km_glue_lock();
                km_core_set_ready((uint8_t)pc, r);
                km_glue_unlock();
                ESP_LOGI(TAG, "PC %d %s", pc + 1, r ? "ready" : "gone");
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void km_glue_lock(void) { xSemaphoreTake(s_km, portMAX_DELAY); }
void km_glue_unlock(void) { xSemaphoreGive(s_km); }
uint8_t km_glue_bt_state(void) { return s_bt_state; }

esp_err_t km_glue_init(void) {
    s_km = xSemaphoreCreateMutex();
    // hogp first: km_core_set_ready() may switch PC, and a switch sends release reports
    esp_err_t err = hogp_init(on_pc_leds);
    if (err != ESP_OK) return err;
    // Desk as tested 2026-12-11: the Mac paired first (PC 1); Linux (PC 2) sits on its left.
    // Screen sizes are still rev A's guesses.
    static km_layout_t lay;
    lay = KM_LAYOUT_DEFAULT;
    lay.pc2_side = -1;
    km_core_init(&lay, &OUT);
    km_core_set_ready(KM_PC1, false);
    km_core_set_ready(KM_PC2, false);
    xTaskCreate(ready_task, "pc_ready", 2560, NULL, 4, NULL);
    return ESP_OK;
}
