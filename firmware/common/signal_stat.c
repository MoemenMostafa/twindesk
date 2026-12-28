#include "signal_stat.h"

#include <string.h>

void sig_reset(sig_stat_t *s) { memset(s, 0, sizeof(*s)); }

static void drop(sig_stat_t *s, int k) {
    s->dev[k].n = s->dev[k].next = 0;
    if (k == 0) s->gaps = s->late = 0;
}

void sig_sample(sig_stat_t *s, bool kbd, uint8_t slot, int db) {
    sig_dev_t *d = &s->dev[kbd];
    if (d->n && d->slot != slot) drop(s, kbd);
    d->slot = slot;
    d->db[d->next] = (int8_t)(db > 0 ? 0 : db < -128 ? -128 : db);
    d->next = (uint8_t)((d->next + 1) % SIG_SAMPLES);
    if (d->n < SIG_SAMPLES) d->n++;
}

void sig_gap(sig_stat_t *s, uint32_t gap_ms) {
    s->gaps++;
    if (gap_ms >= SIG_LATE_MS) s->late++;
}

void sig_gone(sig_stat_t *s, uint8_t slot) {
    for (int k = 0; k < 2; k++)
        if (s->dev[k].n && s->dev[k].slot == slot) drop(s, k);
}

static int8_t median(const sig_dev_t *d) {
    if (!d->n) return SIG_NONE;
    int8_t v[SIG_SAMPLES];
    memcpy(v, d->db, sizeof(v));
    for (int i = 1; i < d->n; i++)
        for (int j = i; j > 0 && v[j - 1] > v[j]; j--) {
            int8_t t = v[j];
            v[j] = v[j - 1];
            v[j - 1] = t;
        }
    return (int8_t)((v[(d->n - 1) / 2] + v[d->n / 2]) / 2);
}

sig_sum_t sig_minute(sig_stat_t *s, uint8_t active) {
    sig_sum_t r = {
        .mouse_db = median(&s->dev[0]),
        .late_pm = s->gaps < SIG_MIN_GAPS ? SIG_NO_SHARE : (uint16_t)((uint64_t)s->late * 1000u / s->gaps),
        .kbd_db = median(&s->dev[1]),
        .active = active,
    };
    drop(s, 0);
    drop(s, 1);
    return r;
}

void sig_packet(uint8_t out[SIG_PACKET], int pc, const sig_sum_t *s) {
    uint16_t late = s->active == pc && s->mouse_db != SIG_NONE ? s->late_pm : SIG_NO_SHARE;
    out[0] = SIG_PACKET_TYPE;
    out[1] = (uint8_t)s->mouse_db;
    out[2] = (uint8_t)(late & 0xFF);
    out[3] = (uint8_t)(late >> 8);
    out[4] = (uint8_t)s->kbd_db;
}

void sig_pack(uint8_t out[SIG_PACKED], const sig_sum_t *s) {
    out[0] = (uint8_t)s->mouse_db;
    out[1] = (uint8_t)(s->late_pm & 0xFF);
    out[2] = (uint8_t)(s->late_pm >> 8);
    out[3] = (uint8_t)s->kbd_db;
    out[4] = s->active;
}

bool sig_unpack(sig_sum_t *s, const uint8_t *in, uint8_t len) {
    if (len < SIG_PACKED) return false;
    *s = (sig_sum_t){(int8_t)in[0], (uint16_t)(in[1] | in[2] << 8), (int8_t)in[3], in[4]};
    return true;
}

int sig_from_ble(int rssi_dbm) { return rssi_dbm >= -60 ? 0 : rssi_dbm + 60; }
