#include "setup_os.h"
#include "ptr_curves.h"

static setup_os_t by_kind(uint8_t kind) {
    switch (kind) {
    case CURVE_LIBINPUT: return SETUP_OS_LINUX;
    case CURVE_MAC_TABLE:
    case CURVE_MAC_PARAM: return SETUP_OS_MAC;
    case CURVE_WINDOWS: return SETUP_OS_WIN;
    default: return SETUP_OS_UNKNOWN;
    }
}

setup_os_t setup_os(uint8_t kind, bool os_set, uint8_t detected) {
    // Mac and Windows profiles are only ever set by a detection or a choice; Linux is also the default
    if (kind != CURVE_LIBINPUT && by_kind(kind) != SETUP_OS_UNKNOWN) return by_kind(kind);
    if (kind == CURVE_LIBINPUT && os_set) return SETUP_OS_LINUX;
    return by_kind(detected);
}
