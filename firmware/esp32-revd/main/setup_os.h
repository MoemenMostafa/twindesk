// What Right Ctrl + S treats a PC as, from what the switch knows about it. Pure: host-tested
// (firmware/tests/test_setup_os.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { SETUP_OS_UNKNOWN, SETUP_OS_LINUX, SETUP_OS_MAC, SETUP_OS_WIN } setup_os_t;

#define SETUP_OS_NOT_DETECTED 0xFF

// kind: the PC's pointer profile (CURVE_*); os_set: the OS was chosen (setup page, helper, console);
// detected: the profile of the OS the C3 detected on that PC's link since it connected, or
// SETUP_OS_NOT_DETECTED. A new switch starts every PC on the Linux profile, so that profile alone
// says nothing: it counts only when chosen or detected. The simple curve is no OS at all.
setup_os_t setup_os(uint8_t kind, bool os_set, uint8_t detected);
