// How well the switch hears its mouse and keyboard, summed up once a minute for the PC helpers
// (docs/design-notes/specs/2026-12-25-signal-warning-design.md). Pure C, tested in tests/test_signal.c.
#ifndef SIGNAL_STAT_H
#define SIGNAL_STAT_H

#include <stdbool.h>
#include <stdint.h>

#define SIG_NONE      127      // no reading: device asleep, away, or never seen
#define SIG_NO_SHARE  0xFFFFu  // too few mouse reports in that minute
#define SIG_LATE_MS   24u      // the mouse reports every ~10 ms: at least one went missing
#define SIG_MIN_GAPS  100u
#define SIG_SAMPLES   8

typedef struct {
    int8_t db[SIG_SAMPLES];  // the newest readings, as a ring
    uint8_t n, next, slot;
} sig_dev_t;

typedef struct {
    sig_dev_t dev[2];  // 0 mouse, 1 keyboard
    uint32_t gaps, late;
} sig_stat_t;

typedef struct {
    int8_t mouse_db;   // dB below Bluetooth's ideal range (0 = in it), or SIG_NONE
    uint16_t late_pm;  // late mouse reports per thousand, or SIG_NO_SHARE
    int8_t kbd_db;
    uint8_t active;    // the PC in use, 0 or 1
} sig_sum_t;

void sig_reset(sig_stat_t *s);
void sig_sample(sig_stat_t *s, bool kbd, uint8_t slot, int db);  // another slot's readings are dropped
void sig_gap(sig_stat_t *s, uint32_t gap_ms);                    // between two mouse reports while moving
void sig_gone(sig_stat_t *s, uint8_t slot);                      // that device disconnected
sig_sum_t sig_minute(sig_stat_t *s, uint8_t active);             // the summary; the next minute starts empty

// What PC pc (0 or 1) gets, as a notification on the clipboard characteristic, next to clip_xfer.h's
// packets 0x01 and 0x02: 0x03, mouse, late (16 bit, low byte first), keyboard. SIG_NO_SHARE for a PC that
// isn't in use, so only one helper can warn. Same cases as the helpers: helper/signal-cases.txt.
#define SIG_PACKET 5
#define SIG_PACKET_TYPE 0x03
void sig_packet(uint8_t out[SIG_PACKET], int pc, const sig_sum_t *s);

// The summary as KM_T_SIGNAL carries it from the ESP32 to the C3.
#define SIG_PACKED 5
void sig_pack(uint8_t out[SIG_PACKED], const sig_sum_t *s);
bool sig_unpack(sig_sum_t *s, const uint8_t *in, uint8_t len);  // false: too short, *s untouched

// BLE gives plain dBm. Counted from -60, roughly where Classic's ideal range starts; not calibrated.
int sig_from_ble(int rssi_dbm);

#endif
