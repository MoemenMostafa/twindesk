#include "km_proto.h"

#include <string.h>

uint8_t km_crc8(const uint8_t *data, size_t len, uint8_t crc) {
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) crc = (uint8_t)((crc & 0x80) ? (crc << 1) ^ 0x07 : (crc << 1));
    }
    return crc;
}

size_t km_encode(uint8_t type, const void *payload, uint8_t len, uint8_t *out) {
    if (len > KM_MAX_PAYLOAD) return 0;
    out[0] = KM_SYNC;
    out[1] = type;
    out[2] = len;
    if (len) memcpy(&out[3], payload, len);
    out[3 + len] = km_crc8(&out[1], (size_t)len + 2u, 0);
    return (size_t)len + 4u;
}

enum { S_SYNC, S_TYPE, S_LEN, S_DATA, S_CRC };

void km_decoder_init(km_decoder_t *d) { memset(d, 0, sizeof(*d)); }

bool km_decoder_push(km_decoder_t *d, uint8_t b) {
    switch (d->state) {
    case S_SYNC:
        if (b == KM_SYNC) d->state = S_TYPE;
        return false;
    case S_TYPE:
        d->f.type = b;
        d->state = S_LEN;
        return false;
    case S_LEN:
        if (b > KM_MAX_PAYLOAD) { d->state = (b == KM_SYNC) ? S_TYPE : S_SYNC; return false; }
        d->f.len = b;
        d->idx = 0;
        d->state = b ? S_DATA : S_CRC;
        return false;
    case S_DATA:
        d->f.payload[d->idx++] = b;
        if (d->idx >= d->f.len) d->state = S_CRC;
        return false;
    case S_CRC: {
        uint8_t hdr[2] = {d->f.type, d->f.len};
        uint8_t crc = km_crc8(hdr, 2, 0);
        crc = km_crc8(d->f.payload, d->f.len, crc);
        d->state = S_SYNC;
        if (crc == b) return true;
        d->crc_errors++;
        return false;
    }
    }
    d->state = S_SYNC;
    return false;
}
