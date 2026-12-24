// Which PC gets which clipboard text: see clip_hub.h.
#include "clip_hub.h"

#include <string.h>

static bool ok_slot(int slot) { return slot >= 0 && slot < CLIP_SLOTS; }

void clip_hub_init(clip_hub_t *h) {
    memset(h, 0, sizeof(*h));
    h->from = -1;
    for (int i = 0; i < CLIP_SLOTS; i++) clip_rx_init(&h->s[i].rx, h->s[i].rxbuf);
}

static void start_to(clip_hub_t *h, int slot) {
    h->s[slot].last_id = clip_next_id(h->s[slot].last_id);
    clip_tx_begin(&h->s[slot].tx, h->text, h->len, h->s[slot].last_id);
}

clip_rx_res_t clip_hub_write(clip_hub_t *h, int slot, const uint8_t *pkt, uint16_t n, int64_t now_us) {
    if (!ok_slot(slot)) return CLIP_RX_IGNORED;
    clip_rx_res_t r = clip_rx_feed(&h->s[slot].rx, pkt, n);
    if (r == CLIP_RX_DONE) clip_hub_put(h, slot, h->s[slot].rxbuf, h->s[slot].rx.len, now_us);
    return r;
}

void clip_hub_put(clip_hub_t *h, int from, const uint8_t *text, uint16_t len, int64_t now_us) {
    if (!ok_slot(from) || len == 0 || len > CLIP_MAX) return;
    memcpy(h->text, text, len);
    h->len = len;
    h->from = from;
    h->at_us = now_us;
    h->gen++;
    if (h->gen == 0) h->gen = 1;  // 0 means "no text"
    for (int i = 0; i < CLIP_SLOTS; i++) {
        h->s[i].tx.active = false;  // every text on its way pointed at the old text
        if (i != from && h->s[i].sub) start_to(h, i);
    }
}

void clip_hub_subscribe(clip_hub_t *h, int slot, bool on, int64_t now_us) {
    if (!ok_slot(slot)) return;
    h->s[slot].sub = on;
    if (!on) {
        h->s[slot].tx.active = false;
        return;
    }
    if (h->gen && h->from != slot && h->s[slot].done_gen != h->gen && now_us - h->at_us < CLIP_FRESH_US &&
        !h->s[slot].tx.active)
        start_to(h, slot);
}

void clip_hub_disconnect(clip_hub_t *h, int slot) {
    if (!ok_slot(slot)) return;
    h->s[slot].sub = false;
    h->s[slot].tx.active = false;
    clip_rx_reset(&h->s[slot].rx);
}

uint16_t clip_hub_peek(const clip_hub_t *h, int slot, uint8_t *out, uint16_t max) {
    if (!ok_slot(slot) || !h->s[slot].tx.active) return 0;
    return clip_tx_peek(&h->s[slot].tx, out, max);
}

bool clip_hub_sent(clip_hub_t *h, int slot, uint16_t max, const uint8_t *pkt, uint16_t n) {
    if (!ok_slot(slot) || !h->s[slot].tx.active || n < 4) return false;
    // The lock is free while a packet goes out: a new text may have replaced the one it came from.
    // Advance only if the packet due now is still that one (type, id, offset or length).
    uint8_t due[4 + 4];
    if (clip_tx_peek(&h->s[slot].tx, due, sizeof(due)) < 4 || memcmp(due, pkt, 4) != 0) return false;
    if (!clip_tx_advance(&h->s[slot].tx, max)) return false;
    h->s[slot].done_gen = h->gen;
    return true;
}
