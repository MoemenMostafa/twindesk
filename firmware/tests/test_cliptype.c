// Host checks for c3-revd/main/clip_type.c: what Right Ctrl + V types from the shared text, and when
// it stops.
#include <stdio.h>
#include <string.h>

#include "clip_type.h"
#include "keymap.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

#define RID_KBD 1
#define RID_ABS 2

static const uint8_t ZERO[7];

static void typing(clip_type_t *s, int pc, uint8_t layout, bool mac) {
    clip_type_begin(s, pc, layout, mac, 1);
    clip_type_input(s, pc, RID_KBD, ZERO, 7);
}

// Types the whole text; codes written to out (up to max), returns how many keys.
static int type_all(clip_type_t *s, const char *t, uint8_t *codes, uint8_t *mods, int max) {
    int n = 0;
    uint8_t m, k;
    while (clip_type_next(s, (const uint8_t *)t, (uint16_t)strlen(t), 1, &m, &k) == CT_KEY) {
        if (n < max) { codes[n] = k; mods[n] = m; }
        n++;
    }
    return n;
}

int main(void) {
    clip_type_t s;
    uint8_t codes[64], mods[64], m, k;

    // line breaks and tabs become spaces
    typing(&s, 0, KEYMAP_US, false);
    CHECK(type_all(&s, "ab\ncd\te", codes, mods, 64) == 7);
    const uint8_t want[] = {0x04, 0x05, 0x2C, 0x06, 0x07, 0x2C, 0x08};
    CHECK(memcmp(codes, want, 7) == 0);
    CHECK(s.typed == 7 && s.skipped == 0);
    CHECK(clip_type_next(&s, (const uint8_t *)"x", 1, 1, &m, &k) == CT_STOPPED);  // finished

    // other control characters dropped, not counted
    typing(&s, 0, KEYMAP_US, false);
    CHECK(type_all(&s, "x\r\x1b\x7fy", codes, mods, 64) == 2);
    CHECK(codes[0] == 0x1B && codes[1] == 0x1C && s.skipped == 0);

    // exactly what keymap() gives, never Enter or Tab, only Shift / AltGr / Option
    for (int layout = KEYMAP_US; layout <= KEYMAP_DE; layout++)
        for (int mac = 0; mac < 2; mac++)
            for (int c = 0x20; c < 0x7F; c++) {
                char t[2] = {(char)c, 0};
                uint8_t km, kk;
                bool ok = keymap((uint8_t)layout, mac, (char)c, &km, &kk);
                typing(&s, 1, (uint8_t)layout, mac);
                ct_step_t r = clip_type_next(&s, (const uint8_t *)t, 1, 1, &m, &k);
                if (ok) {
                    CHECK(r == CT_KEY && m == km && k == kk);
                    CHECK((m & ~(KEYMAP_SHIFT | KEYMAP_ALTGR | KEYMAP_OPT)) == 0);
                    CHECK(k != 0x28 && k != 0x2B && k != 0x58);
                } else {
                    CHECK(r == CT_DONE && s.skipped == 1);
                }
            }

    // characters it can't type: one skip per code point; a broken UTF-8 byte counts one
    typing(&s, 0, KEYMAP_DE, false);
    CHECK(type_all(&s, "\xd9\x85\xd8\xb1\xd8\xad\xd8\xa8\xd8\xa7 \xf0\x9f\x91\x8b!", codes, mods, 64) == 2);
    CHECK(s.typed == 2 && s.skipped == 6);
    typing(&s, 0, KEYMAP_US, false);
    CHECK(type_all(&s, "a\xff" "b\xe2\x82", codes, mods, 64) == 2);
    CHECK(s.skipped == 3);  // ff, and e2 82 cut off: each byte one

    // a dead key is followed by a Space, so it types the character itself
    typing(&s, 0, KEYMAP_DE, false);
    CHECK(type_all(&s, "a^b", codes, mods, 64) == 4);
    CHECK(codes[0] == 0x04 && codes[1] == 0x35 && codes[2] == 0x2C && mods[2] == 0 && codes[3] == 0x05);
    CHECK(s.typed == 3);

    // web text: a no-break space and curly quotes type as their plain forms
    typing(&s, 0, KEYMAP_US, false);
    CHECK(type_all(&s, "a\xc2\xa0" "b \xe2\x80\x98x\xe2\x80\x99 \xe2\x80\x9cy\xe2\x80\x9d", codes, mods, 64) == 11);
    CHECK(codes[1] == 0x2C && codes[4] == 0x34 && mods[4] == 0 && codes[6] == 0x34 && codes[8] == 0x34 &&
          mods[8] == KEYMAP_SHIFT && codes[10] == 0x34 && s.skipped == 0);

    // phases: wait for the hotkey to be let go, then any key stops it
    clip_type_begin(&s, 0, KEYMAP_US, false, 1);
    CHECK(clip_type_next(&s, (const uint8_t *)"a", 1, 1, &m, &k) == CT_STOPPED);  // not yet
    const uint8_t rctrl[7] = {0x10};
    CHECK(!clip_type_input(&s, 0, RID_KBD, rctrl, 7));
    CHECK(s.phase == CT_WAIT_RELEASE);
    CHECK(!clip_type_input(&s, 0, RID_KBD, ZERO, 7));
    CHECK(s.phase == CT_TYPING);
    CHECK(!clip_type_input(&s, 0, RID_ABS, ZERO, 7));  // the mouse on this PC: keeps typing
    CHECK(!clip_type_input(&s, 0, RID_KBD, ZERO, 7));  // a release: keeps typing
    const uint8_t key_a[7] = {0, 0x04};
    CHECK(clip_type_input(&s, 0, RID_KBD, key_a, 7));
    CHECK(s.why == CT_STOP_KEY);
    const uint8_t shift[7] = {0x02};
    typing(&s, 0, KEYMAP_US, false);
    CHECK(clip_type_input(&s, 0, RID_KBD, shift, 7) && s.why == CT_STOP_KEY);  // a modifier alone too

    // a click stops it; moving the mouse doesn't
    const uint8_t click[7] = {0x01};
    typing(&s, 0, KEYMAP_US, false);
    CHECK(!clip_type_input(&s, 0, RID_ABS, ZERO, 7));
    CHECK(clip_type_input(&s, 0, RID_ABS, click, 7) && s.why == CT_STOP_KEY);
    typing(&s, 0, KEYMAP_US, false);
    CHECK(clip_type_input(&s, 0, 3 /* relative */, click, 5) && s.why == CT_STOP_KEY);

    // a closing key-up after every end but the user's own key (that report already replaced ours)
    typing(&s, 0, KEYMAP_US, false);
    clip_type_input(&s, 0, RID_KBD, key_a, 7);
    CHECK(!clip_type_release_due(&s));
    typing(&s, 0, KEYMAP_US, false);
    clip_type_input(&s, 1, RID_ABS, ZERO, 7);
    CHECK(clip_type_release_due(&s));
    typing(&s, 0, KEYMAP_US, false);
    CHECK(clip_type_next(&s, (const uint8_t *)"", 0, 1, &m, &k) == CT_DONE);
    CHECK(clip_type_release_due(&s));
    clip_type_begin(&s, 0, KEYMAP_US, false, 1);  // keys still held: nothing typed, nothing to release
    s.phase = CT_IDLE;
    s.why = CT_STOP_HELD;
    CHECK(!clip_type_release_due(&s));

    // test_switch_stops
    typing(&s, 0, KEYMAP_US, false);
    CHECK(clip_type_input(&s, 1, RID_ABS, ZERO, 7));
    CHECK(s.why == CT_STOP_SWITCH);
    clip_type_begin(&s, 0, KEYMAP_US, false, 1);
    CHECK(clip_type_input(&s, 1, RID_KBD, ZERO, 7) && s.why == CT_STOP_SWITCH);  // while waiting too

    // test_new_text_stops_typing
    typing(&s, 0, KEYMAP_US, false);
    CHECK(clip_type_next(&s, (const uint8_t *)"abc", 3, 1, &m, &k) == CT_KEY);
    CHECK(clip_type_next(&s, (const uint8_t *)"abc", 3, 2, &m, &k) == CT_STOPPED);
    CHECK(s.why == CT_STOP_NEW_TEXT);

    // test_stop_sends_nothing_more
    typing(&s, 0, KEYMAP_US, false);
    CHECK(clip_type_next(&s, (const uint8_t *)"abc", 3, 1, &m, &k) == CT_KEY);
    clip_type_input(&s, 0, RID_KBD, key_a, 7);
    for (int i = 0; i < 3; i++) CHECK(clip_type_next(&s, (const uint8_t *)"abc", 3, 1, &m, &k) == CT_STOPPED);
    CHECK(!clip_type_input(&s, 0, RID_KBD, key_a, 7));  // already stopped: not stopped again

    printf("test_cliptype: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
