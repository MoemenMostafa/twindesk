#include "keymap.h"

static bool us(char c, uint8_t *mods, uint8_t *code) {
    static const char SHIFTED_DIGITS[] = ")!@#$%^&*(";
    if (c >= 'a' && c <= 'z') { *code = 0x04 + (c - 'a'); return true; }
    if (c >= 'A' && c <= 'Z') { *mods = KEYMAP_SHIFT; *code = 0x04 + (c - 'A'); return true; }
    if (c >= '1' && c <= '9') { *code = 0x1E + (c - '1'); return true; }
    if (c == '0') { *code = 0x27; return true; }
    for (int i = 0; i < 10; i++)
        if (c == SHIFTED_DIGITS[i]) { *mods = KEYMAP_SHIFT; *code = i == 0 ? 0x27 : 0x1E + (i - 1); return true; }
    switch (c) {
    case ' ': *code = 0x2C; return true;
    case '-': *code = 0x2D; return true;
    case '_': *mods = KEYMAP_SHIFT; *code = 0x2D; return true;
    case '=': *code = 0x2E; return true;
    case '.': *code = 0x37; return true;
    case '/': *code = 0x38; return true;
    case '?': *mods = KEYMAP_SHIFT; *code = 0x38; return true;
    case ':': *mods = KEYMAP_SHIFT; *code = 0x33; return true;
    case ',': *code = 0x36; return true;
    case '|': *mods = KEYMAP_SHIFT; *code = 0x31; return true;
    }
    return false;
}

// German (QWERTZ), by the US key position each character is on
static bool de(bool mac, char c, uint8_t *mods, uint8_t *code) {
    static const char SHIFTED_DIGITS[] = "=!\"\xA7$%&/()";  // Shift + 0..9 (\xA7: section sign)
    if (c == 'y' || c == 'Y' || c == 'z' || c == 'Z') {
        *mods = (c == 'Y' || c == 'Z') ? KEYMAP_SHIFT : 0;
        *code = (c == 'y' || c == 'Y') ? 0x1D : 0x1C;
        return true;
    }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')
        return us(c, mods, code);
    for (int i = 0; i < 10; i++)
        if (c == SHIFTED_DIGITS[i]) { *mods = KEYMAP_SHIFT; *code = i == 0 ? 0x27 : 0x1E + (i - 1); return true; }
    switch (c) {
    case '-': *code = 0x38; return true;
    case '_': *mods = KEYMAP_SHIFT; *code = 0x38; return true;
    case '.': *code = 0x37; return true;
    case ':': *mods = KEYMAP_SHIFT; *code = 0x37; return true;
    case ',': *code = 0x36; return true;
    case ';': *mods = KEYMAP_SHIFT; *code = 0x36; return true;
    case '?': *mods = KEYMAP_SHIFT; *code = 0x2D; return true;  // the sharp-s key
    case '|':
        if (mac) { *mods = KEYMAP_OPT; *code = 0x24; }  // Option + 7
        else { *mods = KEYMAP_ALTGR; *code = 0x64; }   // AltGr + the key left of Y
        return true;
    }
    return false;
}

bool keymap(uint8_t layout, bool mac, char c, uint8_t *mods, uint8_t *code) {
    *mods = 0;
    if (layout == KEYMAP_DE) return de(mac, c, mods, code);
    return us(c, mods, code);
}

void keymap_swap_alt_gui(uint8_t *mods, uint8_t keys[6]) {
    uint8_t m = *mods;
    *mods = (uint8_t)((m & 0x33) | ((m & 0x44) << 1) | ((m & 0x88) >> 1));
    for (int i = 0; i < 6; i++) {
        uint8_t c = keys[i];
        keys[i] = c == 0xE2 ? 0xE3 : c == 0xE3 ? 0xE2 : c == 0xE6 ? 0xE7 : c == 0xE7 ? 0xE6 : c;
    }
}

bool keymap_apple_vendor(uint16_t vendor) { return vendor == 0x05AC || vendor == 0x004C; }
