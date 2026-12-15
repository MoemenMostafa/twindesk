// Keyboard chatter filter. A worn or dirty key switch can open and close again within a few ms,
// so the keyboard reports the key twice ("thee"). Nobody presses the same key again within
// KBD_CHATTER_MS of letting it go, so such a second press is dropped (until that key is let go);
// everything else passes unchanged and without delay. One filter per keyboard.
#pragma once

#include <stdint.h>

#define KBD_CHATTER_MS 30

typedef struct {
    uint8_t out[6];        // keys last passed on
    uint8_t held_drop[6];  // keys dropped as chatter, still held down
    struct {
        uint8_t code;
        uint32_t t;
    } rel[8];              // recently released keys and when
    uint8_t rel_next;
    uint32_t dropped;      // presses dropped so far
} kbd_debounce_t;

void kbd_debounce_init(kbd_debounce_t *d);
// Filters one boot-style key array in place. now_ms may wrap.
void kbd_debounce(kbd_debounce_t *d, uint8_t keys[6], uint32_t now_ms);
