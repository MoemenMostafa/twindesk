// Keyboard chatter filter, see kbd_debounce.h.
#include "kbd_debounce.h"

#include <stdbool.h>
#include <string.h>

static bool has(const uint8_t set[6], uint8_t k) {
    for (int i = 0; i < 6; i++)
        if (set[i] == k) return true;
    return false;
}

static void add(uint8_t set[6], uint8_t k) {
    for (int i = 0; i < 6; i++)
        if (!set[i]) {
            set[i] = k;
            return;
        }
}

void kbd_debounce_init(kbd_debounce_t *d) { memset(d, 0, sizeof(*d)); }

static bool released_lately(const kbd_debounce_t *d, uint8_t k, uint32_t now) {
    for (int i = 0; i < 8; i++)
        if (d->rel[i].code == k && (uint32_t)(now - d->rel[i].t) < KBD_CHATTER_MS) return true;
    return false;
}

void kbd_debounce(kbd_debounce_t *d, uint8_t keys[6], uint32_t now_ms) {
    uint8_t out[6] = {0}, drop[6] = {0};
    for (int i = 0; i < 6; i++) {
        uint8_t k = keys[i];
        if (k < 0x04) {  // 0 = none, 1-3 = the keyboard's error codes (roll-over): pass as they are
            out[i] = k;
            continue;
        }
        if (has(d->held_drop, k)) {  // still held after being dropped as chatter
            add(drop, k);
            continue;
        }
        if (!has(d->out, k) && released_lately(d, k, now_ms)) {  // pressed again too soon: chatter
            add(drop, k);
            d->dropped++;
            continue;
        }
        out[i] = k;
    }
    for (int i = 0; i < 6; i++) {  // keys that went up now: remember when
        uint8_t k = d->out[i];
        if (k >= 0x04 && !has(out, k)) {
            d->rel[d->rel_next].code = k;
            d->rel[d->rel_next].t = now_ms;
            d->rel_next = (uint8_t)((d->rel_next + 1) % 8);
        }
    }
    // Pack the passed keys to the front, in the keyboard's order.
    uint8_t packed[6] = {0};
    int n = 0;
    for (int i = 0; i < 6; i++)
        if (out[i]) packed[n++] = out[i];
    memcpy(d->out, packed, 6);
    memcpy(d->held_drop, drop, 6);
    memcpy(keys, packed, 6);
}
