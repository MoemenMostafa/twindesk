// Shared clipboard packets (pure C, host-tested in firmware/tests/test_clip.c against
// helper/clip-cases.txt). One packet per write or notification, little-endian:
//   Start: 0x01, id, length u16, CRC-32 u32 (8 bytes)    Data: 0x02, id, offset u16, bytes...
// Nothing is acknowledged or resent. The text itself is never logged anywhere: lengths only.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CLIP_MAX 16384
#define CLIP_HDR 4  // Data packet header: type, id, offset u16
enum { CLIP_START = 0x01, CLIP_DATA = 0x02 };

uint32_t clip_crc32(const uint8_t *p, size_t n);  // IEEE 802.3, the same as zlib.crc32
uint8_t clip_next_id(uint8_t id);                 // 1..255: 255 -> 1, 0 -> 1

// Receiving one text. IGNORED: a Start with length 0 or over CLIP_MAX, or a Data with nothing
// active. DROP: a gap, another id, too many bytes, a bad CRC, a short packet. DONE: buf[0..len)
// holds the text. Any Start drops an unfinished text first.
typedef struct {
    uint8_t *buf;  // CLIP_MAX bytes
    uint16_t len, got;
    uint32_t crc;
    uint8_t id;
    bool active;
} clip_rx_t;
typedef enum { CLIP_RX_MORE, CLIP_RX_DONE, CLIP_RX_DROP, CLIP_RX_IGNORED } clip_rx_res_t;
void clip_rx_init(clip_rx_t *rx, uint8_t *buf);
void clip_rx_reset(clip_rx_t *rx);
clip_rx_res_t clip_rx_feed(clip_rx_t *rx, const uint8_t *pkt, uint16_t n);

// Sending one text: peek builds the next packet (at most max bytes) without moving on, so a
// packet the stack refused goes out again unchanged; advance (with the same max) moves on.
typedef struct {
    const uint8_t *text;
    uint16_t len, off;
    uint32_t crc;
    uint8_t id;
    bool started, active;
} clip_tx_t;
bool clip_tx_begin(clip_tx_t *tx, const uint8_t *text, uint16_t len, uint8_t id);  // false: len 0 or > CLIP_MAX
uint16_t clip_tx_peek(const clip_tx_t *tx, uint8_t *out, uint16_t max);           // 0 = done or none
bool clip_tx_advance(clip_tx_t *tx, uint16_t max);                                // true = text finished

// A made-up text for bench tests: "Twindesk clipboard test مرحبا 👋\n" repeated, at most n bytes,
// cut on a UTF-8 character border. Returns its length.
uint16_t clip_test_text(uint8_t *out, uint16_t n);
