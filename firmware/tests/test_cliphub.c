// Host checks for c3-revd/main/clip_hub.c: which PC gets which clipboard text.
#include <stdio.h>
#include <string.h>

#include "clip_hub.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

#define MIN_US (60LL * 1000000)
static clip_hub_t hub;  // ~48 KB: off the stack
static uint8_t out[CLIP_MAX];
static uint8_t rxbuf[CLIP_MAX];

// PC `from` copies `text`: all its packets written to the hub at MTU 23.
static clip_rx_res_t send_all(int from, const char *text, uint16_t len, int64_t now) {
    static clip_tx_t tx;
    static uint8_t id = 0;
    id = clip_next_id(id);
    clip_rx_res_t r = CLIP_RX_IGNORED;
    if (!clip_tx_begin(&tx, (const uint8_t *)text, len, id)) return r;
    for (;;) {
        uint8_t p[64];
        uint16_t n = clip_tx_peek(&tx, p, 20);
        if (!n) break;
        r = clip_hub_write(&hub, from, p, n, now);
        if (clip_tx_advance(&tx, 20)) break;
    }
    return r;
}

// Everything due to `slot`, received like its helper would. Returns the text length, -1 if none.
// limit: stop after this many packets (0 = all).
static int drain(int slot, uint16_t max, int limit) {
    clip_rx_t rx;
    clip_rx_init(&rx, rxbuf);
    int got = -1, n = 0;
    for (;;) {
        uint8_t p[64];
        uint16_t k = clip_hub_peek(&hub, slot, p, max);
        if (!k) break;
        CHECK(k <= max);
        clip_rx_res_t r = clip_rx_feed(&rx, p, k);
        bool done = clip_hub_sent(&hub, slot, max, p, k);
        if (r == CLIP_RX_DONE) {
            memcpy(out, rxbuf, rx.len);
            got = rx.len;
        }
        CHECK(done == (r == CLIP_RX_DONE));
        if (done) break;
        if (limit && ++n >= limit) break;
    }
    return got;
}

static void reset(void) { clip_hub_init(&hub); }

static void forwards_to_other(void) {
    reset();
    clip_hub_subscribe(&hub, 0, true, 0);
    clip_hub_subscribe(&hub, 1, true, 0);
    CHECK(send_all(0, "hi", 2, 0) == CLIP_RX_DONE);
    uint8_t p[64];
    CHECK(clip_hub_peek(&hub, 0, p, 20) == 0);  // never back to the sender
    CHECK(drain(1, 20, 0) == 2 && !memcmp(out, "hi", 2));
    CHECK(clip_hub_peek(&hub, 1, p, 20) == 0);  // once only
}

static void crossing_copies(void) {
    reset();
    clip_hub_subscribe(&hub, 0, true, 0);
    clip_hub_subscribe(&hub, 1, true, 0);
    send_all(0, "one", 3, 0);
    CHECK(drain(1, 20, 1) == -1);  // only the Start went out
    send_all(1, "two", 3, 1000);
    uint8_t p[64];
    CHECK(clip_hub_peek(&hub, 1, p, 20) == 0);  // its own copy is newer: "one" dropped
    CHECK(drain(0, 20, 0) == 3 && !memcmp(out, "two", 3));
    CHECK(hub.from == 1);
}

static void late_subscriber(void) {
    reset();
    send_all(0, "x", 1, 0);
    clip_hub_subscribe(&hub, 1, true, 10 * MIN_US - 1000000);  // 9 min 59 s
    CHECK(drain(1, 20, 0) == 1 && out[0] == 'x');
    reset();
    send_all(0, "x", 1, 0);
    clip_hub_subscribe(&hub, 1, true, 10 * MIN_US);  // 10 min: too old
    uint8_t p[64];
    CHECK(clip_hub_peek(&hub, 1, p, 20) == 0);
}

static void no_redelivery(void) {
    reset();
    clip_hub_subscribe(&hub, 1, true, 0);
    send_all(0, "x", 1, 0);
    CHECK(drain(1, 20, 0) == 1);
    clip_hub_disconnect(&hub, 1);
    clip_hub_subscribe(&hub, 1, true, 1000000);
    uint8_t p[64];
    CHECK(clip_hub_peek(&hub, 1, p, 20) == 0);
}

static void own_text_not_returned(void) {
    reset();
    clip_hub_subscribe(&hub, 1, true, 0);
    send_all(1, "y", 1, 0);
    clip_hub_disconnect(&hub, 1);
    clip_hub_subscribe(&hub, 1, true, 1000000);
    uint8_t p[64];
    CHECK(clip_hub_peek(&hub, 1, p, 20) == 0);
}

static void disconnect_mid_send(void) {
    reset();
    char text[100];
    for (int i = 0; i < 100; i++) text[i] = (char)('a' + i % 26);
    clip_hub_subscribe(&hub, 1, true, 0);
    send_all(0, text, 100, 0);
    uint8_t p[64];
    CHECK(clip_hub_peek(&hub, 1, p, 20) == 8 && p[0] == CLIP_START);
    uint8_t first_id = p[1];
    drain(1, 20, 2);  // Start + one Data
    clip_hub_disconnect(&hub, 1);
    clip_hub_subscribe(&hub, 1, true, 5000000);
    CHECK(clip_hub_peek(&hub, 1, p, 20) == 8 && p[0] == CLIP_START && p[1] != first_id);
    CHECK(drain(1, 20, 0) == 100 && !memcmp(out, text, 100));
}

static void disconnect_mid_receive(void) {
    reset();
    clip_tx_t tx;
    const char *text = "a text longer than one packet, so it takes a few";
    uint16_t len = (uint16_t)strlen(text);
    CHECK(clip_tx_begin(&tx, (const uint8_t *)text, len, 3));
    uint8_t p[64];
    for (int i = 0; i < 2; i++) {  // Start + one Data
        uint16_t n = clip_tx_peek(&tx, p, 20);
        CHECK(clip_hub_write(&hub, 0, p, n, 0) == CLIP_RX_MORE);
        clip_tx_advance(&tx, 20);
    }
    uint32_t gen = hub.gen;
    clip_hub_disconnect(&hub, 0);
    for (;;) {
        uint16_t n = clip_tx_peek(&tx, p, 20);
        if (!n) break;
        clip_rx_res_t r = clip_hub_write(&hub, 0, p, n, 0);
        CHECK(r == CLIP_RX_IGNORED || r == CLIP_RX_DROP);
        if (clip_tx_advance(&tx, 20)) break;
    }
    CHECK(hub.gen == gen);
}

static void refused_packet_repeats(void) {
    reset();
    char text[100];
    memset(text, 'q', sizeof(text));
    clip_hub_subscribe(&hub, 1, true, 0);
    send_all(0, text, 100, 0);
    uint8_t a[64], b[64];
    uint16_t ns = clip_hub_peek(&hub, 1, a, 20);
    CHECK(clip_hub_sent(&hub, 1, 20, a, ns) == false);  // past the Start
    uint16_t na = clip_hub_peek(&hub, 1, a, 20);
    uint16_t nb = clip_hub_peek(&hub, 1, b, 20);  // refused: asked again
    CHECK(na == nb && na == 20 && !memcmp(a, b, na));
    uint16_t off = (uint16_t)(a[2] | a[3] << 8);
    clip_hub_sent(&hub, 1, 20, a, na);
    nb = clip_hub_peek(&hub, 1, b, 20);
    CHECK(nb > 4 && (uint16_t)(b[2] | b[3] << 8) == off + 16);
}

// A new text lands while a packet of the old one is on its way (the lock is free during notify):
// the old packet's "sent" must not eat the new text's Start.
static void put_between_peek_and_sent(void) {
    reset();
    char text[100];
    memset(text, 'o', sizeof(text));
    clip_hub_subscribe(&hub, 1, true, 0);
    send_all(0, text, 100, 0);
    uint8_t p[64];
    uint16_t n = clip_hub_peek(&hub, 1, p, 20);
    CHECK(clip_hub_sent(&hub, 1, 20, p, n) == false);  // the Start of "ooo…" went out
    n = clip_hub_peek(&hub, 1, p, 20);                  // a Data of "ooo…" is on its way
    send_all(0, "second", 6, 1000);                      // meanwhile PC 1 copies again
    CHECK(clip_hub_sent(&hub, 1, 20, p, n) == false);   // the old packet: nothing of "second" moves
    CHECK(clip_hub_peek(&hub, 1, p, 20) == 8 && p[0] == CLIP_START);
    CHECK(drain(1, 20, 0) == 6 && !memcmp(out, "second", 6));
    // and a Start peeked before a restart doesn't count for the restarted text either
    send_all(0, text, 100, 2000);
    n = clip_hub_peek(&hub, 1, p, 20);
    send_all(0, "third", 5, 3000);
    CHECK(clip_hub_sent(&hub, 1, 20, p, n) == false);
    CHECK(clip_hub_peek(&hub, 1, p, 20) == 8 && p[0] == CLIP_START);
    CHECK(drain(1, 20, 0) == 5 && !memcmp(out, "third", 5));
}

static void ids_wrap(void) {
    reset();
    clip_hub_subscribe(&hub, 1, true, 0);
    int prev = -1, bad = 0;
    for (int i = 0; i < 300; i++) {
        send_all(0, "z", 1, i);
        uint8_t p[64];
        uint16_t n = clip_hub_peek(&hub, 1, p, 20);
        if (n != 8 || p[0] != CLIP_START || p[1] == 0 || p[1] == prev) bad++;
        prev = p[1];
        drain(1, 20, 0);
    }
    CHECK(bad == 0);
}

static void bad_slot(void) {
    reset();
    uint8_t p[8] = {CLIP_START, 1, 1, 0, 0, 0, 0, 0};
    CHECK(clip_hub_write(&hub, 2, p, 8, 0) == CLIP_RX_IGNORED);
    CHECK(clip_hub_write(&hub, -1, p, 8, 0) == CLIP_RX_IGNORED);
    CHECK(clip_hub_peek(&hub, -1, p, 8) == 0);
    CHECK(clip_hub_sent(&hub, 2, 20, p, 8) == false);
    clip_hub_subscribe(&hub, 5, true, 0);
    clip_hub_disconnect(&hub, -3);
    clip_hub_put(&hub, 7, (const uint8_t *)"x", 1, 0);
    CHECK(hub.gen == 0);
}

int main(void) {
    forwards_to_other();
    crossing_copies();
    late_subscriber();
    no_redelivery();
    own_text_not_returned();
    disconnect_mid_send();
    disconnect_mid_receive();
    refused_packet_repeats();
    put_between_peek_and_sent();
    ids_wrap();
    bad_slot();
    if (fails) {
        printf("%d cliphub check(s) FAILED\n", fails);
        return 1;
    }
    printf("all cliphub checks passed\n");
    return 0;
}
