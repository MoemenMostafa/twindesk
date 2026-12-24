// Right Ctrl + V: what to type from the shared text, and when to stop (see clip_type.h).
#include "clip_type.h"

#include <string.h>

#include "keymap.h"

#define RID_KBD 1  // KM_PC_RID_* (common/km_proto.h)
#define RID_ABS 2
#define RID_REL 3
#define ALLOWED_MODS (KEYMAP_SHIFT | KEYMAP_ALTGR | KEYMAP_OPT)

void clip_type_begin(clip_type_t *s, int pc, uint8_t layout, bool mac, uint32_t gen) {
    memset(s, 0, sizeof(*s));
    s->phase = CT_WAIT_RELEASE;
    s->pc = pc;
    s->layout = layout;
    s->mac = mac;
    s->gen = gen;
}

static bool stop(clip_type_t *s, ct_why_t why) {
    s->phase = CT_IDLE;
    s->why = why;
    return true;
}

bool clip_type_input(clip_type_t *s, int pc, uint8_t rid, const uint8_t *d, uint8_t n) {
    if (s->phase == CT_IDLE) return false;
    if (pc != s->pc) return stop(s, CT_STOP_SWITCH);
    if (rid == RID_ABS || rid == RID_REL)  // a click (buttons are the first byte); moving doesn't count
        return s->phase == CT_TYPING && n >= 1 && d[0] ? stop(s, CT_STOP_KEY) : false;
    if (rid != RID_KBD) return false;
    bool any = false;
    for (uint8_t i = 0; i < n && i < 7; i++) any |= d[i] != 0;
    if (s->phase == CT_WAIT_RELEASE) {
        if (!any) s->phase = CT_TYPING;
        return false;
    }
    return any ? stop(s, CT_STOP_KEY) : false;
}

// The code point at text[*pos], or -1 for a byte that doesn't start a valid UTF-8 sequence (one byte
// consumed then).
static long next_cp(const uint8_t *t, uint16_t len, uint16_t *pos) {
    uint8_t b = t[*pos];
    int more = b < 0x80 ? 0 : (b & 0xE0) == 0xC0 ? 1 : (b & 0xF0) == 0xE0 ? 2 : (b & 0xF8) == 0xF0 ? 3 : -1;
    if (more < 0 || (uint32_t)*pos + (uint32_t)more >= len) {  // not a lead byte, or cut off
        (*pos)++;
        return more == 0 ? b : -1;
    }
    long cp = more == 0 ? b : more == 1 ? (b & 0x1F) : more == 2 ? (b & 0x0F) : (b & 0x07);
    for (int i = 1; i <= more; i++) {
        uint8_t c = t[*pos + i];
        if ((c & 0xC0) != 0x80) { (*pos)++; return -1; }
        cp = (cp << 6) | (c & 0x3F);
    }
    *pos += (uint16_t)(more + 1);
    return cp;
}

bool clip_type_release_due(const clip_type_t *s) { return s->why != CT_STOP_KEY && s->why != CT_STOP_HELD; }

ct_step_t clip_type_next(clip_type_t *s, const uint8_t *text, uint16_t len, uint32_t gen,
                         uint8_t *mods, uint8_t *code) {
    if (s->phase != CT_TYPING) return CT_STOPPED;
    if (gen != s->gen) {
        stop(s, CT_STOP_NEW_TEXT);
        return CT_STOPPED;
    }
    if (s->space_due) {  // after a dead key
        s->space_due = false;
        *mods = 0;
        *code = 0x2C;
        return CT_KEY;
    }
    while (s->pos < len) {
        long cp = next_cp(text, len, &s->pos);
        if (cp == 0xA0) cp = ' ';                          // no-break space
        else if (cp == 0x2018 || cp == 0x2019) cp = '\'';  // curly single quotes
        else if (cp == 0x201C || cp == 0x201D) cp = '"';   // curly double quotes
        if (cp < 0 || cp >= 0x80) { s->skipped++; continue; }
        char c = (char)cp;
        if (c == '\n' || c == '\t') c = ' ';
        else if (cp < 0x20 || cp == 0x7F) continue;  // other control characters: dropped
        uint8_t m, k;
        if (!keymap(s->layout, s->mac, c, &m, &k) || (m & ~ALLOWED_MODS)) { s->skipped++; continue; }
        *mods = m;
        *code = k;
        s->typed++;
        s->space_due = keymap_dead(s->layout, s->mac, c);
        return CT_KEY;
    }
    s->phase = CT_IDLE;
    s->why = CT_STOP_NONE;
    return CT_DONE;
}
