// Shared clipboard packets: see clip_xfer.h.
#include "clip_xfer.h"

#include <string.h>

uint32_t clip_crc32(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;  // bitwise, no table: flash is tight on the C3
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c ^ 0xFFFFFFFFu;
}

uint8_t clip_next_id(uint8_t id) { return id >= 255 ? 1 : (uint8_t)(id + 1); }

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

void clip_rx_init(clip_rx_t *rx, uint8_t *buf) {
    memset(rx, 0, sizeof(*rx));
    rx->buf = buf;
}

void clip_rx_reset(clip_rx_t *rx) { rx->active = false; }

clip_rx_res_t clip_rx_feed(clip_rx_t *rx, const uint8_t *pkt, uint16_t n) {
    if (n < 1) return CLIP_RX_IGNORED;
    if (pkt[0] == CLIP_START) {
        rx->active = false;  // any Start drops an unfinished text
        if (n < 8) return CLIP_RX_DROP;
        uint16_t len = get16(pkt + 2);
        if (len == 0 || len > CLIP_MAX) return CLIP_RX_IGNORED;
        rx->id = pkt[1];
        rx->len = len;
        rx->got = 0;
        rx->crc = get32(pkt + 4);
        rx->active = true;
        return CLIP_RX_MORE;
    }
    if (pkt[0] != CLIP_DATA || !rx->active) return CLIP_RX_IGNORED;
    uint16_t k = n > CLIP_HDR ? (uint16_t)(n - CLIP_HDR) : 0;
    if (k == 0 || pkt[1] != rx->id || get16(pkt + 2) != rx->got || k > rx->len - rx->got) {
        rx->active = false;
        return CLIP_RX_DROP;
    }
    memcpy(rx->buf + rx->got, pkt + CLIP_HDR, k);
    rx->got = (uint16_t)(rx->got + k);
    if (rx->got < rx->len) return CLIP_RX_MORE;
    rx->active = false;
    return clip_crc32(rx->buf, rx->len) == rx->crc ? CLIP_RX_DONE : CLIP_RX_DROP;
}

bool clip_tx_begin(clip_tx_t *tx, const uint8_t *text, uint16_t len, uint8_t id) {
    memset(tx, 0, sizeof(*tx));
    if (len == 0 || len > CLIP_MAX) return false;
    tx->text = text;
    tx->len = len;
    tx->id = id;
    tx->crc = clip_crc32(text, len);
    tx->active = true;
    return true;
}

uint16_t clip_tx_peek(const clip_tx_t *tx, uint8_t *out, uint16_t max) {
    if (!tx->active) return 0;
    if (!tx->started) {
        if (max < 8) return 0;
        out[0] = CLIP_START;
        out[1] = tx->id;
        out[2] = (uint8_t)tx->len;
        out[3] = (uint8_t)(tx->len >> 8);
        for (int i = 0; i < 4; i++) out[4 + i] = (uint8_t)(tx->crc >> (8 * i));
        return 8;
    }
    if (max <= CLIP_HDR) return 0;
    uint16_t k = (uint16_t)(max - CLIP_HDR);
    if (k > tx->len - tx->off) k = (uint16_t)(tx->len - tx->off);
    out[0] = CLIP_DATA;
    out[1] = tx->id;
    out[2] = (uint8_t)tx->off;
    out[3] = (uint8_t)(tx->off >> 8);
    memcpy(out + CLIP_HDR, tx->text + tx->off, k);
    return (uint16_t)(CLIP_HDR + k);
}

bool clip_tx_advance(clip_tx_t *tx, uint16_t max) {
    if (!tx->active) return false;
    if (!tx->started) {
        tx->started = true;
        return false;
    }
    uint16_t k = max > CLIP_HDR ? (uint16_t)(max - CLIP_HDR) : 0;
    if (k > tx->len - tx->off) k = (uint16_t)(tx->len - tx->off);
    tx->off = (uint16_t)(tx->off + k);
    if (tx->off < tx->len) return false;
    tx->active = false;
    return true;
}

uint16_t clip_test_text(uint8_t *out, uint16_t n) {
    static const char pat[] = "Twindesk clipboard test \xd9\x85\xd8\xb1\xd8\xad\xd8\xa8\xd8\xa7 \xf0\x9f\x91\x8b\n";
    const uint16_t pl = (uint16_t)(sizeof(pat) - 1);
    if (n > CLIP_MAX) n = CLIP_MAX;
    for (uint16_t i = 0; i < n; i++) out[i] = (uint8_t)pat[i % pl];
    // back off an incomplete trailing UTF-8 character
    uint16_t lead = n;
    while (lead > 0 && (out[lead - 1] & 0xC0) == 0x80) lead--;  // continuation bytes
    if (lead > 0 && (out[lead - 1] & 0x80)) {
        uint8_t b = out[lead - 1];
        uint16_t need = (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : (b & 0xF8) == 0xF0 ? 4 : 1;
        if (n - (lead - 1) < need) n = (uint16_t)(lead - 1);
    }
    return n;
}
