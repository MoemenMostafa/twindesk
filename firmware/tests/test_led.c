// Host checks for esp32-revd/main/status_led.c: which PC LEDs are lit.
// Arguments: active, ready_bits, pairing, notice, status_seen, dev_missing, now_ms.
#include <stdio.h>

#include "status_led.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void) {
    // connected and fine: the active PC's light steady, the other off
    CHECK(status_led_bits(0, 0x3, false, false, true, false, 0) == 0x1);
    CHECK(status_led_bits(0, 0x3, false, false, true, false, 1800) == 0x1);
    CHECK(status_led_bits(1, 0x3, false, false, true, false, 1800) == 0x2);
    // a PC that is not connected slow-blinks (on 0..499, off 500..1999 ms), active or not
    CHECK(status_led_bits(0, 0x1, false, false, true, false, 100) == 0x3);
    CHECK(status_led_bits(0, 0x1, false, false, true, false, 600) == 0x1);
    CHECK(status_led_bits(1, 0x1, false, false, true, false, 499) == 0x2);
    CHECK(status_led_bits(1, 0x1, false, false, true, false, 500) == 0x0);
    // both away: the two blink in phase
    CHECK(status_led_bits(0, 0x0, false, false, true, false, 100) == 0x3);
    CHECK(status_led_bits(0, 0x0, false, false, true, false, 600) == 0x0);
    CHECK(status_led_bits(0, 0x0, false, false, true, false, 2100) == 0x3);
    // a keyboard or mouse missing: dark wink on the active light only (on 0..1699, off 1700..1999 ms)
    CHECK(status_led_bits(0, 0x3, false, false, true, true, 1699) == 0x1);
    CHECK(status_led_bits(0, 0x3, false, false, true, true, 1700) == 0x0);
    CHECK(status_led_bits(0, 0x3, false, false, true, true, 1999) == 0x0);
    CHECK(status_led_bits(0, 0x3, false, false, true, true, 2000) == 0x1);
    CHECK(status_led_bits(1, 0x3, false, false, true, true, 1800) == 0x0);
    CHECK(status_led_bits(1, 0x3, false, false, true, true, 0) == 0x2);
    // the active PC away: its slow blink wins over the wink
    CHECK(status_led_bits(0, 0x2, false, false, true, true, 100) == 0x1);
    CHECK(status_led_bits(0, 0x2, false, false, true, true, 1600) == 0x0);
    // no PC status from the C3 (yet, or stale): off, missing or not
    CHECK(status_led_bits(0, 0x0, false, false, false, true, 100) == 0x0);
    CHECK(status_led_bits(0, 0x3, false, false, false, false, 0) == 0x0);
    // pairing: both blink together at 2 Hz (on 0..249, off 250..499 ms), over everything
    CHECK(status_led_bits(0, 0x3, true, false, true, false, 100) == 0x3);
    CHECK(status_led_bits(0, 0x3, true, false, true, false, 300) == 0x0);
    CHECK(status_led_bits(0, 0x3, true, false, true, false, 500) == 0x3);
    CHECK(status_led_bits(0, 0x3, true, false, true, false, 749) == 0x3);
    CHECK(status_led_bits(0, 0x3, true, false, true, false, 750) == 0x0);
    CHECK(status_led_bits(0, 0x0, true, false, false, false, 100) == 0x3);   // even without a PC status
    CHECK(status_led_bits(0, 0x0, true, false, false, true, 100) == 0x3);
    CHECK(status_led_bits(0, 0x3, true, false, true, true, 300) == 0x0);
    // notice (Right Ctrl + S on a PC whose OS the switch doesn't know): the active PC's light
    // flickers at 5 Hz (on 0..99, off 100..199 ms); the other light keeps its own rule; pairing wins
    CHECK(status_led_bits(0, 0x3, false, true, true, false, 50) == 0x1);
    CHECK(status_led_bits(0, 0x3, false, true, true, false, 150) == 0x0);
    CHECK(status_led_bits(1, 0x3, false, true, true, false, 199) == 0x0);
    CHECK(status_led_bits(0, 0x3, true, true, true, false, 300) == 0x0);
    CHECK(status_led_bits(0, 0x3, true, true, true, false, 100) == 0x3);
    CHECK(status_led_bits(0, 0x1, false, true, true, false, 50) == 0x3);    // flicker on, PC 2 blink on
    CHECK(status_led_bits(0, 0x1, false, true, true, false, 150) == 0x2);   // flicker off, PC 2 blink on
    CHECK(status_led_bits(0, 0x1, false, true, true, true, 700) == 0x0);    // both off at 700 ms
    CHECK(status_led_bits(0, 0x3, false, true, true, true, 50) == 0x1);     // other PC connected, not active: off
    CHECK(status_led_bits(0, 0x3, false, true, false, false, 50) == 0x1);   // notice shows before any status
    // an active index out of range: dark (pairing still shows)
    CHECK(status_led_bits(2, 0x3, false, false, true, false, 0) == 0x0);
    printf(fails ? "%d FAILED\n" : "all led checks passed\n", fails);
    return fails != 0;
}
