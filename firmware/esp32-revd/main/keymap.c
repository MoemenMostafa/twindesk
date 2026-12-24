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
    case '\\': *code = 0x31; return true;
    case '\'': *code = 0x34; return true;
    case '"': *mods = KEYMAP_SHIFT; *code = 0x34; return true;
    case '+': *mods = KEYMAP_SHIFT; *code = 0x2E; return true;
    case ';': *code = 0x33; return true;
    case '<': *mods = KEYMAP_SHIFT; *code = 0x36; return true;
    case '>': *mods = KEYMAP_SHIFT; *code = 0x37; return true;
    case '[': *code = 0x2F; return true;
    case ']': *code = 0x30; return true;
    case '{': *mods = KEYMAP_SHIFT; *code = 0x2F; return true;
    case '}': *mods = KEYMAP_SHIFT; *code = 0x30; return true;
    case '`': *code = 0x35; return true;
    case '~': *mods = KEYMAP_SHIFT; *code = 0x35; return true;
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
    case '#': *code = 0x32; return true;                     // the key left of Enter
    case '\'': *mods = KEYMAP_SHIFT; *code = 0x32; return true;
    case '+': *code = 0x30; return true;                     // the key right of the U-umlaut
    case '*': *mods = KEYMAP_SHIFT; *code = 0x30; return true;
    case '`': *mods = KEYMAP_SHIFT; *code = 0x2E; return true;  // dead: Shift + the accent key
    }
    // AltGr on a PC, Option on a Mac: (character, PC key, Mac key)
    static const struct { char c; uint8_t pc, mac, mac_mods; } ALT[] = {
        {'@', 0x14, 0x0F, KEYMAP_OPT},                 // PC AltGr+Q, Mac Option+L
        {'[', 0x25, 0x22, KEYMAP_OPT},                 // 8 / 5
        {']', 0x26, 0x23, KEYMAP_OPT},                 // 9 / 6
        {'{', 0x24, 0x25, KEYMAP_OPT},                 // 7 / 8
        {'}', 0x27, 0x26, KEYMAP_OPT},                 // 0 / 9
        {'\\', 0x2D, 0x24, KEYMAP_SHIFT | KEYMAP_OPT},  // sharp s / Shift+Option+7
        {'~', 0x30, 0x11, KEYMAP_OPT},                 // + / Option+N (dead on a Mac)
    };
    for (unsigned i = 0; i < sizeof(ALT) / sizeof(ALT[0]); i++)
        if (c == ALT[i].c) {
            *mods = mac ? ALT[i].mac_mods : KEYMAP_ALTGR;
            *code = mac ? ALT[i].mac : ALT[i].pc;
            return true;
        }
    // < > ^ on a PC. An ISO Mac reads these two keys by its keyboard-type setting: not typed there.
    if (!mac) {
        if (c == '<') { *code = 0x64; return true; }
        if (c == '>') { *mods = KEYMAP_SHIFT; *code = 0x64; return true; }
        if (c == '^') { *code = 0x35; return true; }  // dead
    }
    return false;
}

bool keymap(uint8_t layout, bool mac, char c, uint8_t *mods, uint8_t *code) {
    *mods = 0;
    if (layout == KEYMAP_DE) return de(mac, c, mods, code);
    return us(c, mods, code);
}

bool keymap_dead(uint8_t layout, bool mac, char c) {
    if (layout != KEYMAP_DE) return false;
    return c == '^' || c == '`' || (mac && c == '~');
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
