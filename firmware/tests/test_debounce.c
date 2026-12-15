// Host checks for esp32-revd/main/kbd_debounce.c: a key pressed again within KBD_CHATTER_MS of its
// release is contact chatter and is dropped until it is let go; everything else passes unchanged.
// The chatter case is the one the bench trace caught on 2026-12-15 (h held, e down / up 13 ms /
// down 17 ms later / up), which typed "thee".
#include <stdio.h>
#include <string.h>

#include "kbd_debounce.h"

static int fails;
static kbd_debounce_t d;

// Feed one report (up to 6 key codes, 0-terminated list) at t ms and compare the result.
static void step(const char *what, uint32_t t, const uint8_t in[6], const uint8_t want[6]) {
    uint8_t k[6];
    memcpy(k, in, 6);
    kbd_debounce(&d, k, t);
    int ok = memcmp(k, want, 6) == 0;
    if (!ok) fails++;
    printf("%s %-58s got %02x %02x %02x want %02x %02x %02x\n", ok ? "ok  " : "FAIL", what, k[0], k[1], k[2],
           want[0], want[1], want[2]);
}
#define K(...) ((const uint8_t[6]){__VA_ARGS__})

int main(void) {
    enum { H = 0x0b, E = 0x08, SP = 0x2c, A = 0x04 };

    kbd_debounce_init(&d);
    step("h down", 0, K(H), K(H));
    step("e down (h held)", 55, K(H, E), K(H, E));
    step("e up 13 ms later", 68, K(H), K(H));
    step("e down again 17 ms later: chatter, dropped", 85, K(H, E), K(H));
    step("h up, chattering e still held: stays dropped", 102, K(E), K(0));
    step("space down, chattering e still held", 169, K(E, SP), K(SP));
    step("e up: nothing changes", 182, K(SP), K(SP));
    step("all up", 350, K(0), K(0));
    step("e pressed again much later: passes", 600, K(E), K(E));

    kbd_debounce_init(&d);
    step("a down", 0, K(A), K(A));
    step("a up", 80, K(0), K(0));
    step("a again 29 ms after release: chatter", 109, K(A), K(0));
    step("a up", 140, K(0), K(0));
    step("a again 60 ms after release (fast double tap): passes", 200, K(A), K(A));

    kbd_debounce_init(&d);
    step("a down", 0, K(A), K(A));
    step("a up", 80, K(0), K(0));
    step("a again exactly KBD_CHATTER_MS later: passes", 80 + KBD_CHATTER_MS, K(A), K(A));

    kbd_debounce_init(&d);
    step("a down", 0, K(A), K(A));
    step("a up", 80, K(0), K(0));
    step("another key right after: passes", 85, K(E), K(E));

    kbd_debounce_init(&d);
    step("phantom-key roll-over error (0x01) passes", 0, K(0x01, 0x01, 0x01, 0x01, 0x01, 0x01),
         K(0x01, 0x01, 0x01, 0x01, 0x01, 0x01));
    step("then all up", 10, K(0), K(0));
    step("roll-over error again right away: still passes", 15, K(0x01, 0x01, 0x01, 0x01, 0x01, 0x01),
         K(0x01, 0x01, 0x01, 0x01, 0x01, 0x01));

    kbd_debounce_init(&d);
    step("a down", 0, K(A), K(A));
    step("a up", 80, K(0), K(0));
    step("a again 20 ms after release: chatter", 100, K(A), K(0));
    kbd_debounce_init(&d);
    step("a down near the wrap", 0xFFFFFFF0u, K(A), K(A));
    step("a up near the wrap", 0xFFFFFFF8u, K(0), K(0));
    step("a again 10 ms later across the wrap: chatter", 2u, K(A), K(0));

    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
