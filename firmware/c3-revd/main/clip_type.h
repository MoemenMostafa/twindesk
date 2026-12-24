// Right Ctrl + V: the switch types its latest shared text into the active PC, as key presses (pure C,
// host-tested in firmware/tests/test_cliptype.c; hogp.c runs it). Nothing it types can submit or run
// anything: a line break and a tab become a space, other control characters are dropped, and only the
// Shift / AltGr / Option a character itself needs is ever held. Characters the PC's layout can't type
// (Arabic, emoji, most accents) are skipped and counted; a no-break space and curly quotes type as
// their plain forms. Any key press, or a report for another PC
// (switched), stops it; so does a new shared text.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { CT_IDLE, CT_WAIT_RELEASE, CT_TYPING } ct_phase_t;
typedef enum { CT_DONE, CT_KEY, CT_STOPPED } ct_step_t;
typedef enum { CT_STOP_NONE, CT_STOP_KEY, CT_STOP_SWITCH, CT_STOP_NEW_TEXT, CT_STOP_HELD } ct_why_t;

typedef struct {
    ct_phase_t phase;
    int pc;
    uint8_t layout;  // KEYMAP_US / KEYMAP_DE
    bool mac;
    uint32_t gen;    // the text's generation when typing began
    uint16_t pos, typed, skipped;
    bool space_due;  // a dead key was typed: a Space next, so it types the character itself
    ct_why_t why;
} clip_type_t;

// Starts a run on `pc`: waits for the hotkey's keys to be let go (CT_WAIT_RELEASE).
void clip_type_begin(clip_type_t *s, int pc, uint8_t layout, bool mac, uint32_t gen);
// A report the ESP32 sent for `pc` (rid as KM_PC_RID_*; a keyboard report is mods, keys[6]).
// CT_WAIT_RELEASE: an all-zero keyboard report for s->pc starts typing. CT_TYPING: a keyboard report
// for s->pc with any modifier or key, or a pointer report with a button down, stops it (CT_STOP_KEY). Either phase: any report for another PC
// stops it (CT_STOP_SWITCH). True when this report stopped it.
bool clip_type_input(clip_type_t *s, int pc, uint8_t rid, const uint8_t *d, uint8_t n);
// The next key to tap from text[0..len) (gen = the text's generation now; a different one stops it,
// CT_STOP_NEW_TEXT). CT_KEY: *mods and *code set. CT_DONE: the end of the text. CT_STOPPED: not typing.
// After a run ended: true when the PC should get one all-zero keyboard report, so no typed key is
// left held (a key-up lost, or a stop between two reports). Not after the user's own key or click,
// nor when the keys were still held (nothing was typed).
bool clip_type_release_due(const clip_type_t *s);
ct_step_t clip_type_next(clip_type_t *s, const uint8_t *text, uint16_t len, uint32_t gen,
                         uint8_t *mods, uint8_t *code);
