// Host checks for esp32-revd/main/status_led.c: which PC LEDs are lit.
#include <stdio.h>

#include "status_led.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void) {
    // active PC lit only when it is ready
    CHECK(status_led_bits(0, 0x3, false, true, 0) == 0x1);
    CHECK(status_led_bits(1, 0x3, false, true, 0) == 0x2);
    CHECK(status_led_bits(1, 0x1, false, true, 0) == 0x0);     // PC 2 active but not connected
    // pairing: both blink together at 2 Hz (on 0..249 ms, off 250..499 ms)
    CHECK(status_led_bits(0, 0x3, true, true, 100) == 0x3);
    CHECK(status_led_bits(0, 0x3, true, true, 300) == 0x0);
    CHECK(status_led_bits(0, 0x3, true, true, 500) == 0x3);
    CHECK(status_led_bits(0, 0x3, true, true, 749) == 0x3);
    CHECK(status_led_bits(0, 0x3, true, true, 750) == 0x0);
    // before the first status from the C3: off (Review Focus 4)
    CHECK(status_led_bits(0, 0x3, false, false, 0) == 0x0);
    CHECK(status_led_bits(0, 0x0, true, false, 100) == 0x3);   // pairing shows even without a PC
    // nothing ready, not pairing
    CHECK(status_led_bits(0, 0x0, false, true, 0) == 0x0);
    printf(fails ? "%d FAILED\n" : "all led checks passed\n", fails);
    return fails != 0;
}
