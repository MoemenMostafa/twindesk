// Host checks for c3-revd/main/clip_xfer.c: the shared clipboard's packets (helper/clip-cases.txt).
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "clip_xfer.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint8_t big[CLIP_MAX + 16];
static uint8_t rxbuf[CLIP_MAX];

/* ------------------------------------------------------------------ case file parsing */
static void trim(char **s) {
    while (**s == ' ' || **s == '\t') (*s)++;
    char *e = *s + strlen(*s);
    while (e > *s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
}

// Splits on '|' not preceded by '\'. Returns the number of fields.
static int split(char *line, char **f, int max) {
    int n = 0;
    f[n++] = line;
    for (char *p = line; *p && n < max; p++) {
        if (*p == '\\' && p[1]) { p++; continue; }
        if (*p == '|') { *p = 0; f[n++] = p + 1; }
    }
    for (int i = 0; i < n; i++) trim(&f[i]);
    return n;
}

// The case's text field -> normalized bytes ("\r\n" and "\r" -> "\n"). Returns the length.
static size_t text_of(const char *s, uint8_t *out) {
    unsigned cnt;
    char c;
    if (sscanf(s, "<%u\xc3\x97%c>", &cnt, &c) == 2) {  // <N×c>
        memset(out, c, cnt);
        return cnt;
    }
    size_t n = 0;
    for (const char *p = s; *p; p++) {
        char ch = *p;
        if (ch == '\\' && p[1]) {
            p++;
            ch = *p == 'n' ? '\n' : *p == 'r' ? '\r' : *p;
        }
        out[n++] = (uint8_t)ch;
    }
    size_t m = 0;  // normalize
    for (size_t i = 0; i < n; i++) {
        if (out[i] == '\r') {
            out[m++] = '\n';
            if (i + 1 < n && out[i + 1] == '\n') i++;
        } else {
            out[m++] = out[i];
        }
    }
    return m;
}

static int hexval(char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; }
static uint16_t unhex(const char *h, size_t len, uint8_t *out) {
    uint16_t n = 0;
    for (size_t i = 0; i + 1 < len; i += 2) out[n++] = (uint8_t)(hexval(h[i]) << 4 | hexval(h[i + 1]));
    return n;
}

/* ------------------------------------------------------------------ building all packets */
typedef struct { uint8_t p[64]; uint16_t n; } pkt_t;
static pkt_t pk[1100];

static int build(const uint8_t *text, uint16_t len, uint8_t id, uint16_t max) {
    clip_tx_t tx;
    if (!clip_tx_begin(&tx, text, len, id)) return -1;
    int n = 0;
    for (;;) {
        uint16_t k = clip_tx_peek(&tx, pk[n].p, max);
        if (!k) break;
        CHECK(k <= max);
        pk[n].n = k;
        n++;
        bool done = clip_tx_advance(&tx, max);
        if (done) break;
        if (n >= (int)(sizeof(pk) / sizeof(pk[0]))) { CHECK(!"too many packets"); break; }
    }
    CHECK(clip_tx_peek(&tx, pk[n].p, max) == 0);  // nothing more once done
    return n;
}

static void shared_cases(void) {
    FILE *f = fopen("../../helper/clip-cases.txt", "r");
    CHECK(f != NULL);
    if (!f) return;
    static char line[70000];
    int cases = 0;
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == 0) continue;
        char *fl[6];
        if (split(line, fl, 6) != 5) { CHECK(!"bad case line"); continue; }
        cases++;
        int mtu = atoi(fl[1]);
        uint8_t id = (uint8_t)atoi(fl[2]);
        size_t len = text_of(fl[3], big);
        uint16_t max = (uint16_t)(mtu - 3);
        int n = build(big, (uint16_t)(len > 0xffff ? 0xffff : len), id, max);
        const char *exp = fl[4];
        clip_rx_t rx;
        clip_rx_init(&rx, rxbuf);
        if (!strcmp(exp, "none")) {
            if (n != -1) printf("case %s: expected none\n", fl[0]);
            CHECK(n == -1);
            if (len > CLIP_MAX) {  // its Start, as another sender would build it: ignored
                uint8_t st[8] = {CLIP_START, id, (uint8_t)(len & 0xff), (uint8_t)(len >> 8), 0, 0, 0, 0};
                CHECK(clip_rx_feed(&rx, st, 8) == CLIP_RX_IGNORED);
            }
            continue;
        }
        if (!strncmp(exp, "count=", 6)) {
            int cnt = 0;
            char first[64], last[256];
            CHECK(sscanf(exp, "count=%d first=%63s last=%255s", &cnt, first, last) == 3);
            uint8_t b[128];
            uint16_t k = unhex(first, strlen(first), b);
            CHECK(n == cnt && pk[0].n == k && !memcmp(pk[0].p, b, k));
            k = unhex(last, strlen(last), b);
            CHECK(n > 0 && pk[n - 1].n == k && !memcmp(pk[n - 1].p, b, k));
            if (n != cnt) printf("case %s: %d packets, expected %d\n", fl[0], n, cnt);
        } else {
            int i = 0;
            for (const char *p = exp; *p; i++) {
                const char *e = strchr(p, ';');
                size_t hl = e ? (size_t)(e - p) : strlen(p);
                uint8_t b[128];
                uint16_t k = unhex(p, hl, b);
                bool same = i < n && pk[i].n == k && !memcmp(pk[i].p, b, k);
                if (!same) printf("case %s: packet %d differs\n", fl[0], i);
                CHECK(same);
                p += hl + (e ? 1 : 0);
            }
            CHECK(i == n);
        }
        // the receiver takes the expected (= built, now checked) packets back to the text
        for (int i = 0; i < n; i++) {
            clip_rx_res_t r = clip_rx_feed(&rx, pk[i].p, pk[i].n);
            CHECK(r == (i == n - 1 ? CLIP_RX_DONE : CLIP_RX_MORE));
        }
        CHECK(rx.len == len && !memcmp(rxbuf, big, len));
    }
    fclose(f);
    CHECK(cases >= 10);
}

/* ------------------------------------------------------------------ receiver rules */
static uint16_t start_pkt(uint8_t *p, uint8_t id, uint16_t len, uint32_t crc) {
    p[0] = CLIP_START; p[1] = id; p[2] = (uint8_t)len; p[3] = (uint8_t)(len >> 8);
    p[4] = (uint8_t)crc; p[5] = (uint8_t)(crc >> 8); p[6] = (uint8_t)(crc >> 16); p[7] = (uint8_t)(crc >> 24);
    return 8;
}
static uint16_t data_pkt(uint8_t *p, uint8_t id, uint16_t off, const char *s, uint16_t n) {
    p[0] = CLIP_DATA; p[1] = id; p[2] = (uint8_t)off; p[3] = (uint8_t)(off >> 8);
    memcpy(p + 4, s, n);
    return (uint16_t)(4 + n);
}

static void fresh(clip_rx_t *rx, uint8_t id, const char *s) {
    uint8_t p[16];
    clip_rx_init(rx, rxbuf);
    uint16_t n = start_pkt(p, id, (uint16_t)strlen(s), clip_crc32((const uint8_t *)s, strlen(s)));
    CHECK(clip_rx_feed(rx, p, n) == CLIP_RX_MORE);
}

static void rx_drops(void) {
    clip_rx_t rx;
    uint8_t p[64];
    fresh(&rx, 9, "hello");
    CHECK(clip_rx_feed(&rx, p, data_pkt(p, 9, 1, "ello", 4)) == CLIP_RX_DROP);    // gap
    fresh(&rx, 9, "hello");
    CHECK(clip_rx_feed(&rx, p, data_pkt(p, 8, 0, "hello", 5)) == CLIP_RX_DROP);   // other id
    fresh(&rx, 9, "hello");
    CHECK(clip_rx_feed(&rx, p, data_pkt(p, 9, 0, "hello!", 6)) == CLIP_RX_DROP);  // too many bytes
    clip_rx_init(&rx, rxbuf);  // right bytes, CRC off by one
    CHECK(clip_rx_feed(&rx, p, start_pkt(p, 9, 5, clip_crc32((const uint8_t *)"hello", 5) + 1)) == CLIP_RX_MORE);
    CHECK(clip_rx_feed(&rx, p, data_pkt(p, 9, 0, "hel", 3)) == CLIP_RX_MORE);
    CHECK(clip_rx_feed(&rx, p, data_pkt(p, 9, 3, "lo", 2)) == CLIP_RX_DROP);
    clip_rx_init(&rx, rxbuf);
    CHECK(clip_rx_feed(&rx, p, data_pkt(p, 9, 0, "hello", 5)) == CLIP_RX_IGNORED);  // nothing active
    CHECK(clip_rx_feed(&rx, p, start_pkt(p, 9, 0, 0)) == CLIP_RX_IGNORED);
    CHECK(clip_rx_feed(&rx, p, start_pkt(p, 9, 16385, 0)) == CLIP_RX_IGNORED);
    fresh(&rx, 9, "hello");
    CHECK(clip_rx_feed(&rx, p, 4) == CLIP_RX_DROP);  // a 4-byte Data: header only
    // after a drop, the same text's next Data is not taken
    CHECK(clip_rx_feed(&rx, p, data_pkt(p, 9, 0, "hello", 5)) == CLIP_RX_IGNORED);
    // a good one, for contrast
    fresh(&rx, 9, "hello");
    CHECK(clip_rx_feed(&rx, p, data_pkt(p, 9, 0, "hello", 5)) == CLIP_RX_DONE);
    CHECK(rx.len == 5 && !memcmp(rxbuf, "hello", 5));
    // a Start shorter than 8 bytes is not a Start
    clip_rx_init(&rx, rxbuf);
    CHECK(clip_rx_feed(&rx, p, 7) != CLIP_RX_MORE);
}

static void start_restarts(void) {
    for (int k = 0; k < 2; k++) {
        clip_rx_t rx;
        uint8_t p[64];
        fresh(&rx, 5, "abcdef");
        CHECK(clip_rx_feed(&rx, p, data_pkt(p, 5, 0, "abc", 3)) == CLIP_RX_MORE);
        uint8_t id2 = k ? 6 : 5;
        CHECK(clip_rx_feed(&rx, p, start_pkt(p, id2, 2, clip_crc32((const uint8_t *)"xy", 2))) == CLIP_RX_MORE);
        CHECK(clip_rx_feed(&rx, p, data_pkt(p, id2, 0, "xy", 2)) == CLIP_RX_DONE);
        CHECK(rx.len == 2 && !memcmp(rxbuf, "xy", 2));
    }
}

static void mtu_rises_mid_text(void) {
    uint8_t text[100];
    for (int i = 0; i < 100; i++) text[i] = (uint8_t)('A' + i % 26);
    clip_tx_t tx;
    clip_rx_t rx;
    clip_rx_init(&rx, rxbuf);
    CHECK(clip_tx_begin(&tx, text, 100, 42));
    int sent = 0;
    clip_rx_res_t r = CLIP_RX_MORE;
    for (;;) {
        uint16_t max = sent < 3 ? 20 : 61;
        uint8_t p[64];
        uint16_t n = clip_tx_peek(&tx, p, max);
        if (!n) break;
        CHECK(n <= max);
        r = clip_rx_feed(&rx, p, n);
        sent++;
        if (clip_tx_advance(&tx, max)) break;
    }
    CHECK(r == CLIP_RX_DONE && rx.len == 100 && !memcmp(rxbuf, text, 100));
}

static void misc(void) {
    CHECK(clip_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u);
    CHECK(clip_next_id(1) == 2);
    CHECK(clip_next_id(255) == 1);
    CHECK(clip_next_id(0) == 1);
    uint16_t n = clip_test_text(big, 100);
    CHECK(n == 100 && clip_crc32(big, n) == 0x1e63c6c1u);
    n = clip_test_text(big, 37);
    CHECK(n == 35 && clip_crc32(big, n) == 0x7296781fu);
    n = clip_test_text(big, 16384);
    CHECK(n == 16384 && clip_crc32(big, n) == 0x8021e4f6u);
    clip_tx_t tx;
    CHECK(!clip_tx_begin(&tx, big, 0, 1));
}

int main(void) {
    shared_cases();
    rx_drops();
    start_restarts();
    mtu_rises_mid_text();
    misc();
    if (fails) {
        printf("%d clip check(s) FAILED\n", fails);
        return 1;
    }
    printf("all clip checks passed\n");
    return 0;
}
