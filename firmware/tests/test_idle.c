// Host checks for esp32-revd/main/idle_power.c: a keyboard or mouse saves power only after
// IP_IDLE_MS without input, never with a key held, and the first input ends it, also when that input
// comes while the link is still changing over.
#include <stdio.h>

#include "idle_power.h"

static int fails;
static void ck(const char *what, int ok) {
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

int main(void) {
    idle_dev_t d = {0};
    ck("nothing on an empty slot", !idle_tick(&d, 60000, IP_IDLE_MS) && idle_step(&d, IP_SNIFF) == IP_NOTHING);

    idle_open(&d, 1000);
    ck("not idle yet", !idle_tick(&d, 10999, IP_IDLE_MS) && !d.saving);
    ck("idle after 10 s", idle_tick(&d, 11000, IP_IDLE_MS) && d.saving);
    ck("said once", !idle_tick(&d, 11100, IP_IDLE_MS));
    ck("asks for sniff", idle_step(&d, IP_ACTIVE) == IP_ASK_SNIFF);
    ck("asks once only (the device may refuse)", idle_step(&d, IP_ACTIVE) == IP_NOTHING);
    ck("in sniff: content", idle_step(&d, IP_SNIFF) == IP_NOTHING);

    ck("input while saving: wake", idle_input(&d, false, 20000) && !d.saving);
    ck("ends sniff", idle_step(&d, IP_SNIFF) == IP_END_SNIFF);
    ck("waits while the link changes", idle_step(&d, IP_CHANGING) == IP_NOTHING);
    ck("active: content", idle_step(&d, IP_ACTIVE) == IP_NOTHING);
    ck("further input needs no wake", !idle_input(&d, false, 20010));

    // the wake comes while the controller is still going into sniff
    idle_tick(&d, 30010, IP_IDLE_MS);
    ck("asks again next time", idle_step(&d, IP_ACTIVE) == IP_ASK_SNIFF);
    idle_input(&d, false, 30020);
    ck("changing: nothing yet", idle_step(&d, IP_CHANGING) == IP_NOTHING);
    ck("then sniff arrives: ended", idle_step(&d, IP_SNIFF) == IP_END_SNIFF);
    ck("until it is gone", idle_step(&d, IP_SNIFF) == IP_END_SNIFF);

    idle_input(&d, true, 40000);
    ck("a held key never idles", !idle_tick(&d, 400000, IP_IDLE_MS) && !d.saving);
    idle_input(&d, false, 400000);
    ck("counts from its release", !idle_tick(&d, 409999, IP_IDLE_MS) && idle_tick(&d, 410000, IP_IDLE_MS));

    ck("turned off while saving: wakes", idle_tick(&d, 410100, 0) && !d.saving);
    ck("off: never saves", !idle_tick(&d, 900000, 0));

    idle_open(&d, 0xFFFFFF00u);  // the ms counter wraps after 49 days
    ck("across the wrap: not yet", !idle_tick(&d, 0x100, IP_IDLE_MS));
    ck("across the wrap: idle", idle_tick(&d, 0xFFFFFF00u + IP_IDLE_MS, IP_IDLE_MS));

    idle_close(&d);
    ck("closed: nothing", !idle_tick(&d, 0x90000, IP_IDLE_MS) && idle_step(&d, IP_SNIFF) == IP_NOTHING);
    ck("late report after close", !idle_input(&d, false, 0x90000));

    printf("%s\n", fails ? "FAILED" : "all idle power checks passed");
    return fails != 0;
}
