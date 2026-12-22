// Per-device connected / asleep / missing. See dev_watch.h; the pure part is host-tested.
#include "dev_watch.h"

static bool in_range(int slot) { return slot >= 0 && slot < DW_SLOTS; }

void dw_open(dev_watch_t *w, int slot) {
    if (!in_range(slot)) return;
    w->s[slot].state = DW_CONNECTED;
    w->s[slot].had_input = false;
}

void dw_input(dev_watch_t *w, int slot, uint32_t now_ms) {
    if (!in_range(slot)) return;
    w->s[slot].had_input = true;
    w->s[slot].last_input_ms = now_ms;
}

void dw_close(dev_watch_t *w, int slot, uint32_t now_ms) {
    if (!in_range(slot)) return;
    dw_slot_t *d = &w->s[slot];
    bool in_use = d->had_input && (uint32_t)(now_ms - d->last_input_ms) < DW_ASLEEP_MS;  // unsigned: wrap-safe
    d->state = in_use ? DW_MISSING : DW_ASLEEP;
}

dw_state_t dw_state(const dev_watch_t *w, int slot) {
    return in_range(slot) ? (dw_state_t)w->s[slot].state : DW_ASLEEP;
}

bool dw_any_missing(const dev_watch_t *w, uint8_t stored_mask) {
    if (!stored_mask) return true;
    for (int i = 0; i < DW_SLOTS; i++)
        if ((stored_mask >> i & 1) && w->s[i].state == DW_MISSING) return true;
    return false;
}

#ifdef ESP_PLATFORM
#include <stdio.h>

#include "bt_hid.h"
#include "devices.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

_Static_assert(DW_SLOTS == DEV_MAX, "dev_watch needs one slot per stored device");

static dev_watch_t s_w;   // zero = every slot asleep: not seen since power-up
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

void bt_hid_slot_hook(int slot, bt_hid_slot_ev_t ev) {
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    taskENTER_CRITICAL(&s_mux);
    switch (ev) {
    case BT_HID_SLOT_OPEN: dw_open(&s_w, slot); break;
    case BT_HID_SLOT_CLOSE: dw_close(&s_w, slot, now); break;
    case BT_HID_SLOT_INPUT: dw_input(&s_w, slot, now); break;
    }
    taskEXIT_CRITICAL(&s_mux);
}

static uint8_t stored_mask(void) {
    uint8_t m = 0;
    dev_rec_t d;
    for (int i = 0; i < DEV_MAX; i++)
        if (devices_get(i, &d)) m |= (uint8_t)(1u << i);
    return m;
}

bool dev_watch_missing(void) {
    uint8_t m = stored_mask();   // devices_get takes a mutex: outside the critical section
    taskENTER_CRITICAL(&s_mux);
    bool r = dw_any_missing(&s_w, m);
    taskEXIT_CRITICAL(&s_mux);
    return r;
}

void dev_watch_print(void) {
    static const char *const names[] = {"asleep", "connected", "missing"};
    dev_rec_t d;
    int n = 0;
    for (int i = 0; i < DEV_MAX; i++) {
        if (!devices_get(i, &d)) continue;
        taskENTER_CRITICAL(&s_mux);
        dw_state_t st = dw_state(&s_w, i);
        taskEXIT_CRITICAL(&s_mux);
        printf("  keyboard/mouse %d %s: %s\n", i, d.name[0] ? d.name : "(no name)", names[st]);
        n++;
    }
    if (!n) printf("  no keyboard or mouse stored\n");
}
#endif
