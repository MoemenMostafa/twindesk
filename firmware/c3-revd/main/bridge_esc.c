#include "bridge_esc.h"

#include <string.h>

void br_init(br_state_t *s) { memset(s, 0, sizeof *s); }

static int is_prefix(const uint8_t *b, int len, const char *word) {
    return len <= (int)strlen(word) && memcmp(b, word, (size_t)len) == 0;
}

static int is_word(const uint8_t *b, int len, const char *word) {
    return len == (int)strlen(word) && memcmp(b, word, (size_t)len) == 0;
}

br_action_t br_feed(br_state_t *s, uint8_t c, uint8_t *out, int *n_out) {
    *n_out = 0;
    int eol = (c == '\r' || c == '\n');

    if (s->skip_lf) {
        s->skip_lf = 0;
        if (c == '\n') return BR_HOLD;
    }

    if (s->midline) {
        out[(*n_out)++] = c;
        if (eol) s->midline = 0;
        return BR_PASS;
    }

    if (s->len == 0) {
        if (c == '~') { s->buf[s->len++] = c; return BR_HOLD; }
        out[(*n_out)++] = c;
        if (!eol) s->midline = 1;
        return BR_PASS;
    }

    // holding a candidate "~..."
    if (eol) {
        br_action_t a = BR_PASS;
        if (is_word(s->buf, s->len, "~boot")) a = BR_BOOT;
        else if (is_word(s->buf, s->len, "~run")) a = BR_RUN;
        if (a != BR_PASS) {
            s->len = 0;
            s->skip_lf = (c == '\r');
            return a;
        }
    } else if (s->len < sizeof s->buf) {
        s->buf[s->len] = c;
        if (is_prefix(s->buf, s->len + 1, "~boot") || is_prefix(s->buf, s->len + 1, "~run")) {
            s->len++;
            return BR_HOLD;
        }
    }
    // not an escape: flush the held bytes plus this one
    memcpy(out, s->buf, s->len);
    *n_out = s->len;
    out[(*n_out)++] = c;
    s->len = 0;
    s->midline = !eol;
    return BR_PASS;
}
