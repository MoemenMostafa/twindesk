// Twindesk — UART link protocol shared by the ESP32, RP2040-A and RP2040-B.
//
// Frame:  0xA5 | type | len | payload[len] | crc8
//   crc8 covers type, len and payload (polynomial 0x07, init 0x00).
//   len is at most KM_MAX_PAYLOAD. Receivers resync on the next 0xA5 after a bad frame,
//   so boot noise on the line (ROM messages, glitches) is harmless.
//
// Links (all 921600 baud, 8N1):
//   ESP32  <-> RP2040-A   Bluetooth input events up, commands and keyboard LEDs down
//   RP2040-A <-> RP2040-B through the isolator: ready-made USB reports to PC 2, LEDs back

#ifndef KM_PROTO_H
#define KM_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KM_LINK_BAUD    921600u
#define KM_SYNC         0xA5u
#define KM_MAX_PAYLOAD  32u
#define KM_MAX_FRAME    (KM_MAX_PAYLOAD + 4u)

// Input sources. Bluetooth devices use 0x80 | slot, wired devices (dev_addr << 3) | instance.
#define KM_SRC_BT(slot)            ((uint8_t)(0x80u | ((slot) & 0x7Fu)))
#define KM_SRC_USB(addr, inst)     ((uint8_t)((((addr) & 0x0Fu) << 3) | ((inst) & 0x07u)))
#define KM_SRC_IS_BT(src)          (((src) & 0x80u) != 0)

typedef enum {
    // ESP32 -> RP2040-A
    KM_T_KBD        = 0x01, // src, mods, keys[6]                     (8)
    KM_T_MOUSE      = 0x02, // src, buttons, dx16, dy16, wheel, pan   (8)  little-endian
    KM_T_CONSUMER   = 0x03, // src, usage16                           (3)  0 = released
    KM_T_BT_STATUS  = 0x04, // state (km_bt_state_t), connected count (2)
    KM_T_SRC_GONE   = 0x05, // src                                    (1)  device disconnected

    // RP2040-A -> ESP32
    KM_T_CMD_PAIR   = 0x10, //                                         (0)  scan and pair the first device found
    KM_T_CMD_FORGET = 0x11, //                                         (0)  delete all bonds
    KM_T_LEDS       = 0x12, // led bits (KM_LED_*)                     (1)  also used B -> A

    // RP2040-A -> RP2040-B
    KM_T_REPORT     = 0x20, // itf, report_id, data[...]               (2..)  send as-is to PC 2
    KM_T_RELEASE    = 0x21, //                                         (0)  release everything on PC 2

    // RP2040-B -> RP2040-A
    KM_T_B_STATUS   = 0x31, // mounted, suspended                      (2)
    // Rev D, two-chip: ESP32 (keyboard/mouse host + km_core) <-> ESP32-C3 (BLE keyboard/mouse to both PCs)
    KM_T_PC_REPORT  = 0x22, // pc, report_id, data[...]                (2..)  ESP32 -> C3, see esp32-revd/main/pclink.c
    KM_T_PC_CMD     = 0x13, // cmd char, args                          (1..3) ESP32 -> C3: s status, p list, d forget n, f forget all, A<secs> pairing window, T<pc><kb> clipboard test text, V<pc><layout|0x80 Mac> type the shared text
    KM_T_SIGNAL     = 0x14, // signal_stat.h sig_pack: mouse dB, late per mille, keyboard dB, active PC (5) ESP32 -> C3, once a minute
    KM_T_PC_STATUS  = 0x32, // ready bits (bit0 PC 1, bit1 PC 2)       (1)    C3 -> ESP32, on change and every second
    KM_T_PC_LEDS    = 0x33, // pc, led bits (KM_LED_*)                 (2)    C3 -> ESP32
    KM_T_PC_SETUP   = 0x34, // pc, text line from the setup page      (2..)  C3 -> ESP32 (km_glue_setup)
} km_type_t;

typedef enum {
    KM_BT_IDLE = 0,
    KM_BT_PAIRING = 1,
    KM_BT_PAIRED = 2,     // pairing finished successfully
    KM_BT_PAIR_FAIL = 3,  // nothing found, or connecting failed
} km_bt_state_t;

// KM_T_PC_REPORT report_id and data (same IDs as the BLE report map in esp32-revd/main/hogp.c)
#define KM_PC_RID_KBD       1u  // mods, keys[6]                         (7)
#define KM_PC_RID_ABS       2u  // buttons, x16, y16 (0..32767), wheel, pan (7)
#define KM_PC_RID_REL       3u  // buttons, dx, dy, wheel, pan            (5)
#define KM_PC_RID_CONSUMER  4u  // usage16                               (2)

#define KM_LED_NUM     0x01u
#define KM_LED_CAPS    0x02u
#define KM_LED_SCROLL  0x04u

typedef struct {
    uint8_t type;
    uint8_t len;
    uint8_t payload[KM_MAX_PAYLOAD];
} km_frame_t;

// Streaming decoder: feed bytes one at a time.
typedef struct {
    uint8_t state;
    uint8_t idx;
    km_frame_t f;
    uint32_t crc_errors;
} km_decoder_t;

uint8_t km_crc8(const uint8_t *data, size_t len, uint8_t crc);

// Builds a frame into out (at least KM_MAX_FRAME bytes). Returns its length, or 0 if len is too long.
size_t km_encode(uint8_t type, const void *payload, uint8_t len, uint8_t *out);

void km_decoder_init(km_decoder_t *d);
// Returns true when a complete, valid frame is ready in d->f.
bool km_decoder_push(km_decoder_t *d, uint8_t byte);

// Little-endian helpers
static inline void km_put16(uint8_t *p, int32_t v) { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF); }
static inline int16_t km_get16s(const uint8_t *p) { return (int16_t)(uint16_t)(p[0] | (p[1] << 8)); }
static inline uint16_t km_get16u(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

#endif
