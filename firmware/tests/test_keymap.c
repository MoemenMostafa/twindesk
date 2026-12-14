// Host checks for esp32-revd/main/keymap_us.c: what the switch can type, as a US keyboard.
#include <stdio.h>
#include <string.h>

#include "keymap_us.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static int typeable(const char *s) {
    uint8_t m, k;
    for (; *s; s++)
        if (!keymap_us(*s, &m, &k)) { printf("  can't type '%c'\n", *s); return 0; }
    return 1;
}

static int is(char c, uint8_t mods, uint8_t code) {
    uint8_t m = 0xFF, k = 0xFF;
    return keymap_us(c, &m, &k) && m == mods && k == code;
}

int main(void) {
    // the Mac helper's install command and a setup page address
    CHECK(typeable("curl -fsSL https://moemenmostafa.github.io/edge-km-setup/install.sh | sh"));
    CHECK(typeable("https://moemenmostafa.github.io/edge-km-setup/?pc=2&os=mac&other=left"));
    CHECK(typeable("Terminal"));
    CHECK(is('|', KEYMAP_SHIFT, 0x31));
    CHECK(is(':', KEYMAP_SHIFT, 0x33));
    CHECK(is('/', 0, 0x38));
    CHECK(is('-', 0, 0x2D));
    CHECK(is('A', KEYMAP_SHIFT, 0x04));
    CHECK(is('a', 0, 0x04));
    CHECK(is('0', 0, 0x27));
    CHECK(is('&', KEYMAP_SHIFT, 0x24));
    CHECK(is(' ', 0, 0x2C));
    uint8_t m, k;
    CHECK(!keymap_us('\n', &m, &k));
    printf(fails ? "%d FAILED\n" : "all keymap checks passed\n", fails);
    return fails != 0;
}
