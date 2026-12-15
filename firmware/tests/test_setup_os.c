// Host checks for esp32-revd/main/setup_os.c: what Right Ctrl + S treats a PC as.
#include <stdio.h>

#include "ptr_curves.h"
#include "setup_os.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void) {
    const uint8_t NONE = SETUP_OS_NOT_DETECTED;
    // a new switch on a PC whose OS was neither detected nor chosen: not known, nothing is typed
    CHECK(setup_os(CURVE_LIBINPUT, false, NONE) == SETUP_OS_UNKNOWN);
    // Linux detected on the link, or chosen in setup / the console
    CHECK(setup_os(CURVE_LIBINPUT, false, CURVE_LIBINPUT) == SETUP_OS_LINUX);
    CHECK(setup_os(CURVE_LIBINPUT, true, NONE) == SETUP_OS_LINUX);
    // a Mac or Windows profile only comes from detection or a choice
    CHECK(setup_os(CURVE_MAC_TABLE, false, NONE) == SETUP_OS_MAC);
    CHECK(setup_os(CURVE_MAC_PARAM, true, NONE) == SETUP_OS_MAC);
    CHECK(setup_os(CURVE_WINDOWS, false, NONE) == SETUP_OS_WIN);
    // a chosen profile wins over what was detected
    CHECK(setup_os(CURVE_LIBINPUT, true, CURVE_MAC_TABLE) == SETUP_OS_LINUX);
    CHECK(setup_os(CURVE_WINDOWS, true, CURVE_LIBINPUT) == SETUP_OS_WIN);
    // the simple curve says nothing about the OS: only detection does
    CHECK(setup_os(CURVE_SIMPLE, true, NONE) == SETUP_OS_UNKNOWN);
    CHECK(setup_os(CURVE_SIMPLE, true, CURVE_MAC_TABLE) == SETUP_OS_MAC);
    CHECK(setup_os(CURVE_SIMPLE, false, CURVE_WINDOWS) == SETUP_OS_WIN);
    CHECK(setup_os(CURVE_SIMPLE, false, CURVE_LIBINPUT) == SETUP_OS_LINUX);
    // a kind this build doesn't know
    CHECK(setup_os(99, true, NONE) == SETUP_OS_UNKNOWN);
    printf(fails ? "%d FAILED\n" : "all setup_os checks passed\n", fails);
    return fails != 0;
}
