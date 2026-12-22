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
