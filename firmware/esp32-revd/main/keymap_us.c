#include "keymap_us.h"

bool keymap_us(char c, uint8_t *mods, uint8_t *code) {
    static const char SHIFTED_DIGITS[] = ")!@#$%^&*(";
    *mods = 0;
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
