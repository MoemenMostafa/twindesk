// Host checks for esp32-revd/main/status_led.c: which PC LEDs are lit.
#include <stdio.h>

#include "status_led.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void) {
    // active PC lit only when it is ready
    CHECK(status_led_bits(0, 0x3, false, false, true, 0) == 0x1);
    CHECK(status_led_bits(1, 0x3, false, false, true, 0) == 0x2);
    CHECK(status_led_bits(1, 0x1, false, false, true, 0) == 0x0);     // PC 2 active but not connected
    // pairing: both blink together at 2 Hz (on 0..249 ms, off 250..499 ms)
    CHECK(status_led_bits(0, 0x3, true, false, true, 100) == 0x3);
    CHECK(status_led_bits(0, 0x3, true, false, true, 300) == 0x0);
    CHECK(status_led_bits(0, 0x3, true, false, true, 500) == 0x3);
    CHECK(status_led_bits(0, 0x3, true, false, true, 749) == 0x3);
    CHECK(status_led_bits(0, 0x3, true, false, true, 750) == 0x0);
    // before the first status from the C3: off (Review Focus 4)
    CHECK(status_led_bits(0, 0x3, false, false, false, 0) == 0x0);
    CHECK(status_led_bits(0, 0x0, true, false, false, 100) == 0x3);   // pairing shows even without a PC
    // nothing ready, not pairing
    CHECK(status_led_bits(0, 0x0, false, false, true, 0) == 0x0);
    // a notice (Right Ctrl + S on a PC whose OS the switch doesn't know): the active PC's light
    // flickers at 5 Hz (on 0..99 ms, off 100..199 ms), connected or not; pairing still wins
    CHECK(status_led_bits(0, 0x3, false, true, true, 50) == 0x1);
    CHECK(status_led_bits(0, 0x3, false, true, true, 150) == 0x0);
    CHECK(status_led_bits(1, 0x0, false, true, true, 250) == 0x2);
    CHECK(status_led_bits(1, 0x3, false, true, true, 199) == 0x0);
    CHECK(status_led_bits(0, 0x3, true, true, true, 300) == 0x0);
    CHECK(status_led_bits(0, 0x3, true, true, true, 100) == 0x3);
    printf(fails ? "%d FAILED\n" : "all led checks passed\n", fails);
    return fails != 0;
}
