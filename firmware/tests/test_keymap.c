// Host checks for esp32-revd/main/keymap.c: what the switch can type into a PC, as a US or German
// keyboard, on a PC or a Mac.
#include <stdio.h>
#include <string.h>

#include "keymap.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static int typeable(uint8_t layout, bool mac, const char *s) {
    uint8_t m, k;
    for (; *s; s++)
        if (!keymap(layout, mac, *s, &m, &k)) { printf("  layout %d%s: can't type '%c'\n", layout, mac ? " mac" : "", *s); return 0; }
    return 1;
}

static int is(uint8_t layout, bool mac, char c, uint8_t mods, uint8_t code) {
    uint8_t m = 0xFF, k = 0xFF;
    return keymap(layout, mac, c, &m, &k) && m == mods && k == code;
}

// everything the switch types (km_glue.c setup_task)
static const char *TYPED[] = {
    "curl -fsSL https://moemenmostafa.github.io/twindesk-setup/install.sh | sh",
    "irm https://moemenmostafa.github.io/twindesk-setup/install.ps1 | iex",
    "https://moemenmostafa.github.io/twindesk-setup/?pc=2&os=mac&other=left",
    "Terminal", "powershell", "msedge ", "google-chrome ",
};

int main(void) {
    for (unsigned i = 0; i < sizeof(TYPED) / sizeof(TYPED[0]); i++) {
        CHECK(typeable(KEYMAP_US, false, TYPED[i]));
        CHECK(typeable(KEYMAP_US, true, TYPED[i]));
        CHECK(typeable(KEYMAP_DE, false, TYPED[i]));
        CHECK(typeable(KEYMAP_DE, true, TYPED[i]));
    }
    // US, PC and Mac alike
    for (int mac = 0; mac < 2; mac++) {
        CHECK(is(KEYMAP_US, mac, '|', KEYMAP_SHIFT, 0x31));
        CHECK(is(KEYMAP_US, mac, ':', KEYMAP_SHIFT, 0x33));
        CHECK(is(KEYMAP_US, mac, '/', 0, 0x38));
        CHECK(is(KEYMAP_US, mac, '-', 0, 0x2D));
        CHECK(is(KEYMAP_US, mac, 'A', KEYMAP_SHIFT, 0x04));
        CHECK(is(KEYMAP_US, mac, 'a', 0, 0x04));
        CHECK(is(KEYMAP_US, mac, 'y', 0, 0x1C));
        CHECK(is(KEYMAP_US, mac, 'z', 0, 0x1D));
        CHECK(is(KEYMAP_US, mac, '0', 0, 0x27));
        CHECK(is(KEYMAP_US, mac, '&', KEYMAP_SHIFT, 0x24));
        CHECK(is(KEYMAP_US, mac, ' ', 0, 0x2C));
    }
    // German (QWERTZ): the keys move
    for (int mac = 0; mac < 2; mac++) {
        CHECK(is(KEYMAP_DE, mac, '/', KEYMAP_SHIFT, 0x24));
        CHECK(is(KEYMAP_DE, mac, ':', KEYMAP_SHIFT, 0x37));
        CHECK(is(KEYMAP_DE, mac, '.', 0, 0x37));
        CHECK(is(KEYMAP_DE, mac, '-', 0, 0x38));
        CHECK(is(KEYMAP_DE, mac, '_', KEYMAP_SHIFT, 0x38));
        CHECK(is(KEYMAP_DE, mac, '?', KEYMAP_SHIFT, 0x2D));
        CHECK(is(KEYMAP_DE, mac, '=', KEYMAP_SHIFT, 0x27));
        CHECK(is(KEYMAP_DE, mac, '&', KEYMAP_SHIFT, 0x23));
        CHECK(is(KEYMAP_DE, mac, 'y', 0, 0x1D));
        CHECK(is(KEYMAP_DE, mac, 'z', 0, 0x1C));
        CHECK(is(KEYMAP_DE, mac, 'Y', KEYMAP_SHIFT, 0x1D));
        CHECK(is(KEYMAP_DE, mac, 'Z', KEYMAP_SHIFT, 0x1C));
        CHECK(is(KEYMAP_DE, mac, 'a', 0, 0x04));
        CHECK(is(KEYMAP_DE, mac, '1', 0, 0x1E));
    }
    CHECK(is(KEYMAP_DE, false, '|', KEYMAP_ALTGR, 0x64));  // AltGr + the key left of Y
    CHECK(is(KEYMAP_DE, true, '|', KEYMAP_OPT, 0x24));     // Option + 7 on a German Mac
    // Right Ctrl + V types any text: every printable ASCII character, except on a German Mac the
    // three on the keys an ISO Mac reads by its keyboard-type setting (< > ^)
    for (int layout = KEYMAP_US; layout <= KEYMAP_DE; layout++)
        for (int mac = 0; mac < 2; mac++)
            for (int c = 0x20; c < 0x7F; c++) {
                uint8_t mm, kk;
                bool skip = layout == KEYMAP_DE && mac && (c == '<' || c == '>' || c == '^');
                if (keymap((uint8_t)layout, mac, (char)c, &mm, &kk) == skip)
                    printf("  layout %d%s: '%c' %s\n", layout, mac ? " mac" : "", c, skip ? "typed" : "missing");
                CHECK(keymap((uint8_t)layout, mac, (char)c, &mm, &kk) != skip);
            }
    for (int mac = 0; mac < 2; mac++) {  // US, PC and Mac alike
        CHECK(is(KEYMAP_US, mac, '"', KEYMAP_SHIFT, 0x34));
        CHECK(is(KEYMAP_US, mac, '\'', 0, 0x34));
        CHECK(is(KEYMAP_US, mac, '+', KEYMAP_SHIFT, 0x2E));
        CHECK(is(KEYMAP_US, mac, ';', 0, 0x33));
        CHECK(is(KEYMAP_US, mac, '<', KEYMAP_SHIFT, 0x36));
        CHECK(is(KEYMAP_US, mac, '>', KEYMAP_SHIFT, 0x37));
        CHECK(is(KEYMAP_US, mac, '[', 0, 0x2F));
        CHECK(is(KEYMAP_US, mac, '}', KEYMAP_SHIFT, 0x30));
        CHECK(is(KEYMAP_US, mac, '\\', 0, 0x31));
        CHECK(is(KEYMAP_US, mac, '`', 0, 0x35));
        CHECK(is(KEYMAP_US, mac, '~', KEYMAP_SHIFT, 0x35));
        CHECK(!keymap_dead(KEYMAP_US, mac, '~') && !keymap_dead(KEYMAP_US, mac, '`'));
    }
    for (int mac = 0; mac < 2; mac++) {  // German, PC and Mac alike
        CHECK(is(KEYMAP_DE, mac, '#', 0, 0x32));
        CHECK(is(KEYMAP_DE, mac, '\'', KEYMAP_SHIFT, 0x32));
        CHECK(is(KEYMAP_DE, mac, '+', 0, 0x30));
        CHECK(is(KEYMAP_DE, mac, '*', KEYMAP_SHIFT, 0x30));
        CHECK(is(KEYMAP_DE, mac, '`', KEYMAP_SHIFT, 0x2E));
        CHECK(keymap_dead(KEYMAP_DE, mac, '`'));
    }
    // German PC: AltGr
    CHECK(is(KEYMAP_DE, false, '@', KEYMAP_ALTGR, 0x14));
    CHECK(is(KEYMAP_DE, false, '[', KEYMAP_ALTGR, 0x25));
    CHECK(is(KEYMAP_DE, false, ']', KEYMAP_ALTGR, 0x26));
    CHECK(is(KEYMAP_DE, false, '{', KEYMAP_ALTGR, 0x24));
    CHECK(is(KEYMAP_DE, false, '}', KEYMAP_ALTGR, 0x27));
    CHECK(is(KEYMAP_DE, false, '\\', KEYMAP_ALTGR, 0x2D));
    CHECK(is(KEYMAP_DE, false, '~', KEYMAP_ALTGR, 0x30));
    CHECK(is(KEYMAP_DE, false, '<', 0, 0x64));
    CHECK(is(KEYMAP_DE, false, '>', KEYMAP_SHIFT, 0x64));
    CHECK(is(KEYMAP_DE, false, '^', 0, 0x35));
    CHECK(keymap_dead(KEYMAP_DE, false, '^') && !keymap_dead(KEYMAP_DE, false, '~'));
    // German Mac: Option
    CHECK(is(KEYMAP_DE, true, '@', KEYMAP_OPT, 0x0F));
    CHECK(is(KEYMAP_DE, true, '[', KEYMAP_OPT, 0x22));
    CHECK(is(KEYMAP_DE, true, ']', KEYMAP_OPT, 0x23));
    CHECK(is(KEYMAP_DE, true, '{', KEYMAP_OPT, 0x25));
    CHECK(is(KEYMAP_DE, true, '}', KEYMAP_OPT, 0x26));
    CHECK(is(KEYMAP_DE, true, '\\', KEYMAP_SHIFT | KEYMAP_OPT, 0x24));
    CHECK(is(KEYMAP_DE, true, '~', KEYMAP_OPT, 0x11));
    CHECK(keymap_dead(KEYMAP_DE, true, '~'));
    CHECK(!keymap_dead(KEYMAP_DE, false, 'a') && !keymap_dead(KEYMAP_US, false, 'a'));
    // a layout the switch doesn't know types as US
    CHECK(is(7, false, '/', 0, 0x38));
    uint8_t m, k;
    CHECK(!keymap(KEYMAP_US, false, '\n', &m, &k));
    CHECK(!keymap(KEYMAP_DE, false, '\n', &m, &k));
    // Alt <-> GUI swap for a PC keyboard on a Mac: modifier bits and key codes, left and right
    uint8_t mods = 0x04 | 0x02 | 0x80, keys[6] = {0xE2, 0x04, 0xE7, 0xE3, 0xE6, 0};  // LAlt, LShift, RGUI
    keymap_swap_alt_gui(&mods, keys);
    CHECK(mods == (0x08 | 0x02 | 0x40));                                             // LGUI, LShift, RAlt
    CHECK(keys[0] == 0xE3 && keys[1] == 0x04 && keys[2] == 0xE6 && keys[3] == 0xE2 && keys[4] == 0xE7 && keys[5] == 0);
    mods = 0x11;                                                                     // Ctrl only: unchanged
    keymap_swap_alt_gui(&mods, keys);
    CHECK(mods == 0x11);
    // Apple keyboards keep their own Cmd: USB vendor 0x05AC or Bluetooth company 0x004C
    CHECK(keymap_apple_vendor(0x05AC));
    CHECK(keymap_apple_vendor(0x004C));
    CHECK(!keymap_apple_vendor(0x046D));  // Logitech
    CHECK(!keymap_apple_vendor(0));       // not known
    printf(fails ? "%d FAILED\n" : "all keymap checks passed\n", fails);
    return fails != 0;
}
