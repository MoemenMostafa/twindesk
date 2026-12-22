// Host checks for esp32-revd/main/dev_watch.c: each stored keyboard/mouse is connected, asleep or missing.
#include <stdio.h>

#include "dev_watch.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void) {
    // power_up_all_asleep: not seen since power-up = asleep; nothing stored counts as missing
    dev_watch_t w = {0};
    CHECK(dw_state(&w, 0) == DW_ASLEEP);
    CHECK(!dw_any_missing(&w, 0x03));
    CHECK(dw_any_missing(&w, 0x00));
    // open_then_close_in_use_is_missing: last input 59 999 ms before the close
    dw_open(&w, 0);
    CHECK(dw_state(&w, 0) == DW_CONNECTED);
    dw_input(&w, 0, 1000);
    dw_close(&w, 0, 60999);
    CHECK(dw_state(&w, 0) == DW_MISSING);
    CHECK(dw_any_missing(&w, 0x01));
    // idle_60s_is_asleep: exactly 60 000 ms
    dw_open(&w, 1);
    dw_input(&w, 1, 1000);
    dw_close(&w, 1, 61000);
    CHECK(dw_state(&w, 1) == DW_ASLEEP);
    // close_without_input_is_asleep (Review Focus 1)
    dw_open(&w, 2);
    dw_close(&w, 2, 5000);
    CHECK(dw_state(&w, 2) == DW_ASLEEP);
    // reopen_clears_missing (Review Focus 4): slot 0 is missing from above
    dw_open(&w, 0);
    CHECK(dw_state(&w, 0) == DW_CONNECTED);
    dw_close(&w, 0, 70000);
    CHECK(dw_state(&w, 0) == DW_ASLEEP);   // dw_open reset had_input
    // forgotten_slot_not_counted (Review Focus 3)
    dev_watch_t f = {0};
    dw_open(&f, 3);
    dw_input(&f, 3, 10);
    dw_close(&f, 3, 20);
    CHECK(dw_any_missing(&f, 0x08));
    CHECK(!dw_any_missing(&f, 0x01));
    // wrap_still_missing (Review Focus 2): 8 192 ms later, across the 32-bit ms wrap
    dev_watch_t r = {0};
    dw_open(&r, 4);
    dw_input(&r, 4, 0xFFFFF000u);
    dw_close(&r, 4, 0x00001000u);
    CHECK(dw_state(&r, 4) == DW_MISSING);
    // out_of_range_ignored
    dw_open(&r, -1);
    dw_open(&r, 8);
    dw_input(&r, 99, 0);
    dw_close(&r, -5, 0);
    CHECK(dw_state(&r, 8) == DW_ASLEEP);
    CHECK(dw_state(&r, -1) == DW_ASLEEP);
    CHECK(dw_state(&r, 4) == DW_MISSING);   // untouched by the out-of-range calls
    printf(fails ? "%d FAILED\n" : "all devwatch checks passed\n", fails);
    return fails != 0;
}
