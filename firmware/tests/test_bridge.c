// Host checks for c3-revd/main/bridge_esc.c: the console bridge's line-start escapes.
#include <stdio.h>
#include <string.h>

#include "bridge_esc.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

typedef struct { char pass[64]; int n_pass; int boots; int runs; } res_t;

static void feed(br_state_t *s, const char *str, res_t *r) {
    for (const char *p = str; *p; p++) {
        uint8_t out[8];
        int n = 0;
        br_action_t a = br_feed(s, (uint8_t)*p, out, &n);
        CHECK(n >= 0 && n <= 8);
        if (a == BR_BOOT) { r->boots++; CHECK(n == 0); }
        if (a == BR_RUN) { r->runs++; CHECK(n == 0); }
        if (a == BR_HOLD) CHECK(n == 0);
        memcpy(r->pass + r->n_pass, out, (size_t)n);
        r->n_pass += n;
    }
    r->pass[r->n_pass] = 0;
}

static int passes(const res_t *r, const char *want) {
    return r->n_pass == (int)strlen(want) && memcmp(r->pass, want, (size_t)r->n_pass) == 0;
}

int main(void) {
    br_state_t s;
    res_t r;

    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "s\n", &r);
    CHECK(passes(&r, "s\n") && !r.boots && !r.runs);

    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "~boot\n", &r);
    CHECK(r.boots == 1 && r.runs == 0 && r.n_pass == 0);

    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "~run\r", &r);
    CHECK(r.runs == 1 && r.boots == 0 && r.n_pass == 0);

    // CRLF terminal: the LF after an escape's CR is swallowed too
    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "~run\r\n", &r);
    CHECK(r.runs == 1 && r.n_pass == 0);

    // mid-line: never an escape (Review Focus 3)
    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "x~boot\n", &r);
    CHECK(passes(&r, "x~boot\n") && !r.boots);

    // diverging line passes unchanged, tilde included
    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "~bo", &r);
    CHECK(r.n_pass == 0);
    feed(&s, "x\n", &r);
    CHECK(passes(&r, "~box\n") && !r.boots);

    // split across calls
    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "~bo", &r);
    feed(&s, "ot\n", &r);
    CHECK(r.boots == 1 && r.n_pass == 0);

    // too long / extra chars after the word
    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "~bootx\n", &r);
    CHECK(passes(&r, "~bootx\n") && !r.boots);

    // bare tilde line and a prefix line passed on Enter
    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "~\n~ru\n", &r);
    CHECK(passes(&r, "~\n~ru\n") && !r.boots && !r.runs);

    // a new line after a mid-line text works again
    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "ab\n~boot\n~run\n", &r);
    CHECK(passes(&r, "ab\n") && r.boots == 1 && r.runs == 1);

    // binary (esptool SLIP) data with 0x7e is never touched mid-line; at line start 0x7e is '~'
    br_init(&s); memset(&r, 0, sizeof r);
    feed(&s, "\xc0\x7e\x01", &r);
    CHECK(r.n_pass == 3);

    printf(fails ? "%d FAILED\n" : "all bridge checks passed\n", fails);
    return fails != 0;
}
