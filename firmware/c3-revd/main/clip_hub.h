// Which PC gets which clipboard text (pure C, host-tested in firmware/tests/test_cliphub.c).
// The switch keeps only the latest text, in RAM. A text goes to the other PC once its helper has
// switched on notifications; never back to the PC it came from. A helper that subscribes later
// gets the latest text only if it came from the other PC, it hasn't had it, and it is younger
// than CLIP_FRESH_US. hogp.c does the Bluetooth side and holds its lock around every call.
#pragma once
#include "clip_xfer.h"

#define CLIP_SLOTS 2
#define CLIP_FRESH_US (10LL * 60 * 1000000)

typedef struct {
    uint8_t text[CLIP_MAX];
    uint16_t len;
    int from;
    int64_t at_us;
    uint32_t gen;  // 0 = no text yet
    struct {
        clip_rx_t rx;
        uint8_t rxbuf[CLIP_MAX];
        bool sub;           // its helper switched on notifications on this connection
        clip_tx_t tx;       // tx.active: a text on its way to this slot
        uint8_t last_id;    // last id used towards this slot
        uint32_t done_gen;  // gen of the last text fully sent to this slot (kept across reconnects)
    } s[CLIP_SLOTS];
} clip_hub_t;

void clip_hub_init(clip_hub_t *h);
// A packet the PC on `slot` wrote. DONE: the text is now the latest (clip_hub_put).
clip_rx_res_t clip_hub_write(clip_hub_t *h, int slot, const uint8_t *pkt, uint16_t n, int64_t now_us);
// A complete text from the PC on `from` becomes the latest.
void clip_hub_put(clip_hub_t *h, int from, const uint8_t *text, uint16_t len, int64_t now_us);
void clip_hub_subscribe(clip_hub_t *h, int slot, bool on, int64_t now_us);
void clip_hub_disconnect(clip_hub_t *h, int slot);  // unfinished texts both ways dropped; done_gen kept
// The next notification for `slot`, at most max bytes; 0 = nothing due. Changes nothing.
uint16_t clip_hub_peek(const clip_hub_t *h, int slot, uint8_t *out, uint16_t max);
// The peeked packet (pkt, n bytes) went out, with the same max. Ignored unless it is still the packet
// due (a new text may have come in meanwhile). True when that finished the text to this slot.
bool clip_hub_sent(clip_hub_t *h, int slot, uint16_t max, const uint8_t *pkt, uint16_t n);
