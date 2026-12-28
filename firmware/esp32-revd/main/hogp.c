// BLE HID-over-GATT (HOGP) peripheral for two hosts at once, on Bluedroid GATTS.
//
// esp_hidd keeps a single connection, so the HID service is built here from attribute tables.
// Each PC gets its own connection slot; notifications go to one slot's conn_id.
// Input reports are sent once the link is encrypted. CCCD writes are logged but not required:
// bonded hosts (Windows especially) do not always rewrite the CCCD after a reconnect.

#include "hogp.h"
#include "ptr_track.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_bt_defs.h"
#include "esp_bt_device.h"
#include "esp_gatt_common_api.h"
#include "esp_gatts_api.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "freertos/task.h"

// Shared clipboard: two-chip (C3) build only, set by firmware/c3-revd/main/CMakeLists.txt. The
// single-chip ESP32 build compiles this file without it.
#ifndef HOGP_CLIP
#define HOGP_CLIP 0
#endif
#if HOGP_CLIP
#include "clip_hub.h"
#include "clip_type.h"
#include "esp_system.h"
#endif

static const char *TAG = "hogp";

#define DEVICE_NAME "Twindesk"
// Keyboard: Linux (BlueZ) shows the input-keyboard icon for it and none for generic HID (0x03C0).
// Bluetooth carries only this category, never an image, so a custom icon is not possible.
#define APPEARANCE  0x03C1

/* ------------------------------------------------------------------ report map */
// Same reports as rev A's USB device (rp2040-common/km_usb.c), with a report ID on the keyboard.
enum { RID_KBD = 1, RID_ABS = 2, RID_REL = 3, RID_CONSUMER = 4 };
#define REL_LEN 7  // relative report: buttons, dx lo/hi, dy lo/hi, wheel, pan

static void rel_fill(uint8_t r[REL_LEN], uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel, int8_t pan) {
    r[0] = buttons;
    r[1] = (uint8_t)dx; r[2] = (uint8_t)((uint16_t)dx >> 8);
    r[3] = (uint8_t)dy; r[4] = (uint8_t)((uint16_t)dy >> 8);
    r[5] = (uint8_t)wheel; r[6] = (uint8_t)pan;
}
static int16_t rel_dx(const uint8_t r[REL_LEN]) { return (int16_t)(r[1] | (r[2] << 8)); }
static int16_t rel_dy(const uint8_t r[REL_LEN]) { return (int16_t)(r[3] | (r[4] << 8)); }

/* The absolute mouse is a HID service of its own, with no report ID. In one service with the
   relative mouse (report IDs 2 and 3), macOS moved the pointer from it but ignored its buttons:
   no clicks, no drag. Others saw the same and fixed it this way (Open-Kiwi PR #2: absolute mouse
   on its own interface, no report ID). Linux shows it as a separate input device. */
static const uint8_t abs_map[] = {
    // buttons, X, Y (0..32767), wheel, pan
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x09, 0x01, 0xA1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x03, 0x81, 0x01,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x16, 0x00, 0x00, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x02, 0x81, 0x02,
    0x09, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0x05, 0x0C, 0x0A, 0x38, 0x02, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0xC0, 0xC0,
};

static const uint8_t report_map[] = {
    // keyboard, report ID 1: mods, reserved, 6 keys; LED output
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, RID_KBD,
    0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x08, 0x81, 0x01,
    0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02,
    0x95, 0x01, 0x75, 0x03, 0x91, 0x01,
    0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x05, 0x07, 0x19, 0x00, 0x2A, 0xFF, 0x00, 0x81, 0x00,
    0xC0,
    // relative mouse, report ID 3: buttons, dx, dy (16 bit each), wheel, pan. 16-bit moves since
    // 2026-12-15: with +-127 a fast flick queued up behind the cap, the PC accelerated less than the
    // switch's cursor estimate expected, and the edge switch came early.
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, RID_REL, 0x09, 0x01, 0xA1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x03, 0x81, 0x01,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x02, 0x81, 0x06,
    0x09, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0x05, 0x0C, 0x0A, 0x38, 0x02, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0xC0, 0xC0,
    // media keys, report ID 4: one 16-bit usage
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, RID_CONSUMER,
    0x15, 0x00, 0x26, 0xFF, 0x03, 0x19, 0x00, 0x2A, 0xFF, 0x03, 0x75, 0x10, 0x95, 0x01, 0x81, 0x00,
    0xC0,
};

/* ------------------------------------------------------------------ attribute tables */
static const uint16_t UUID_PRI = ESP_GATT_UUID_PRI_SERVICE, UUID_CHAR = ESP_GATT_UUID_CHAR_DECLARE,
                      UUID_CCC = ESP_GATT_UUID_CHAR_CLIENT_CONFIG, UUID_RREF = 0x2908;
static const uint16_t UUID_HID = 0x1812, UUID_INFO = 0x2A4A, UUID_CP = 0x2A4C, UUID_PM = 0x2A4E,
                      UUID_MAP = 0x2A4B, UUID_REPORT = 0x2A4D;
static const uint16_t UUID_BAS = 0x180F, UUID_BATT = 0x2A19;
static const uint16_t UUID_DIS = 0x180A, UUID_PNP = 0x2A50, UUID_MANU = 0x2A29;

static const uint8_t P_R = ESP_GATT_CHAR_PROP_BIT_READ;
static const uint8_t P_RN = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY;
static const uint8_t P_WNR = ESP_GATT_CHAR_PROP_BIT_WRITE_NR;
static const uint8_t P_RWNR = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_WRITE_NR;
static const uint8_t P_RWW = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_WRITE_NR;
#if HOGP_CLIP
static const uint8_t P_WNR_N = ESP_GATT_CHAR_PROP_BIT_WRITE_NR | ESP_GATT_CHAR_PROP_BIT_NOTIFY;
#endif

static const uint8_t hid_info[4] = {0x11, 0x01, 0x00, 0x02};  // bcdHID 1.11, country 0, normally connectable
static uint8_t cp_val, pm_val = 1;                              // protocol mode: report
static uint8_t ccc_kbd[2], ccc_abs[2], ccc_rel[2], ccc_con[2];
static uint8_t kbd_in[8], kbd_out[1], abs_in[7], rel_in[REL_LEN], con_in[2];
static const uint8_t ref_kbd_in[2] = {RID_KBD, 1}, ref_kbd_out[2] = {RID_KBD, 2};
static const uint8_t ref_abs[2] = {0, 1}, ref_rel[2] = {RID_REL, 1}, ref_con[2] = {RID_CONSUMER, 1};
static uint8_t batt = 100, ccc_batt[2];
// PnP ID: vendor ID source 2 (USB), VID 0x1209 / PID 0x0002 (pid.codes test range), version 1.0
static const uint8_t pnp_id[7] = {0x02, 0x09, 0x12, 0x02, 0x00, 0x00, 0x01};
static const char manu[] = "Twindesk";

#define ENC_R  ESP_GATT_PERM_READ_ENCRYPTED
#define ENC_RW (ESP_GATT_PERM_READ_ENCRYPTED | ESP_GATT_PERM_WRITE_ENCRYPTED)
#define ATTR(uuid, perm, max, len, val) \
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&(uuid), (perm), (max), (len), (uint8_t *)(val)}}
#define SVC(uuid)       ATTR(UUID_PRI, ESP_GATT_PERM_READ, 2, 2, &(uuid))
#define CHR(props)      ATTR(UUID_CHAR, ESP_GATT_PERM_READ, 1, 1, &(props))
#define CCC(buf)        ATTR(UUID_CCC, ENC_RW, 2, 2, buf)
#define RREF(ref)       ATTR(UUID_RREF, ENC_R, 2, 2, ref)

enum {
    H_SVC,
    H_INFO_C, H_INFO,
    H_CP_C, H_CP,
    H_PM_C, H_PM,
    H_MAP_C, H_MAP,
    H_KBD_C, H_KBD, H_KBD_CCC, H_KBD_REF,
    H_LED_C, H_LED, H_LED_REF,
    H_REL_C, H_REL, H_REL_CCC, H_REL_REF,
    H_CON_C, H_CON, H_CON_CCC, H_CON_REF,
    H_NB
};

static const esp_gatts_attr_db_t hid_db[H_NB] = {
    [H_SVC] = SVC(UUID_HID),
    [H_INFO_C] = CHR(P_R), [H_INFO] = ATTR(UUID_INFO, ESP_GATT_PERM_READ, 4, 4, hid_info),
    [H_CP_C] = CHR(P_WNR), [H_CP] = ATTR(UUID_CP, ENC_RW, 1, 1, &cp_val),
    [H_PM_C] = CHR(P_RWNR), [H_PM] = ATTR(UUID_PM, ENC_RW, 1, 1, &pm_val),
    [H_MAP_C] = CHR(P_R), [H_MAP] = ATTR(UUID_MAP, ENC_R, sizeof(report_map), sizeof(report_map), report_map),
    [H_KBD_C] = CHR(P_RN), [H_KBD] = ATTR(UUID_REPORT, ENC_R, 8, 8, kbd_in),
    [H_KBD_CCC] = CCC(ccc_kbd), [H_KBD_REF] = RREF(ref_kbd_in),
    [H_LED_C] = CHR(P_RWW), [H_LED] = ATTR(UUID_REPORT, ENC_RW, 1, 1, kbd_out), [H_LED_REF] = RREF(ref_kbd_out),
    [H_REL_C] = CHR(P_RN), [H_REL] = ATTR(UUID_REPORT, ENC_R, REL_LEN, REL_LEN, rel_in),
    [H_REL_CCC] = CCC(ccc_rel), [H_REL_REF] = RREF(ref_rel),
    [H_CON_C] = CHR(P_RN), [H_CON] = ATTR(UUID_REPORT, ENC_R, 2, 2, con_in),
    [H_CON_CCC] = CCC(ccc_con), [H_CON_REF] = RREF(ref_con),
};

enum { A_SVC, A_INFO_C, A_INFO, A_CP_C, A_CP, A_MAP_C, A_MAP, A_IN_C, A_IN, A_CCC, A_REF, A_NB };
static uint8_t cp_abs;
static const esp_gatts_attr_db_t abs_db[A_NB] = {
    [A_SVC] = SVC(UUID_HID),
    [A_INFO_C] = CHR(P_R), [A_INFO] = ATTR(UUID_INFO, ESP_GATT_PERM_READ, 4, 4, hid_info),
    [A_CP_C] = CHR(P_WNR), [A_CP] = ATTR(UUID_CP, ENC_RW, 1, 1, &cp_abs),
    [A_MAP_C] = CHR(P_R), [A_MAP] = ATTR(UUID_MAP, ENC_R, sizeof(abs_map), sizeof(abs_map), abs_map),
    [A_IN_C] = CHR(P_RN), [A_IN] = ATTR(UUID_REPORT, ENC_R, 7, 7, abs_in),
    [A_CCC] = CCC(ccc_abs), [A_REF] = RREF(ref_abs),
};

enum { B_SVC, B_LVL_C, B_LVL, B_CCC, B_NB };
static const esp_gatts_attr_db_t bas_db[B_NB] = {
    [B_SVC] = SVC(UUID_BAS),
    [B_LVL_C] = CHR(P_RN), [B_LVL] = ATTR(UUID_BATT, ESP_GATT_PERM_READ, 1, 1, &batt),
    [B_CCC] = ATTR(UUID_CCC, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, 2, 2, ccc_batt),
};

enum { D_SVC, D_PNP_C, D_PNP, D_MANU_C, D_MANU, D_NB };
static const esp_gatts_attr_db_t dis_db[D_NB] = {
    [D_SVC] = SVC(UUID_DIS),
    [D_PNP_C] = CHR(P_R), [D_PNP] = ATTR(UUID_PNP, ESP_GATT_PERM_READ, 7, 7, pnp_id),
    [D_MANU_C] = CHR(P_R), [D_MANU] = ATTR(UUID_MANU, ESP_GATT_PERM_READ, sizeof(manu) - 1, sizeof(manu) - 1, manu),
};

// Setup service for the one-time setup page (Web Bluetooth). One characteristic: a PC writes one text
// line at a time ("os mac", "screen 1920x1080", "other right", "speed 2"); reading it gives "PC 1" or
// "PC 2", the slot that PC is on. The page reaches it through the "Twindesk setup" device (below), so it
// needs no encryption; writes count only from that device or from a PC's encrypted link. Service e7d4b0a0-5f1e-4c3a-9b6d-0b1e5e7a5e01, characteristic ...02.
static const uint8_t UUID_SETUP_SVC[16] = {0x01, 0x5e, 0x7a, 0x5e, 0x1e, 0x0b, 0x6d, 0x9b, 0x3a, 0x4c, 0x1e, 0x5f, 0xa0, 0xb0, 0xd4, 0xe7};
static const uint8_t UUID_SETUP_CHR[16] = {0x02, 0x5e, 0x7a, 0x5e, 0x1e, 0x0b, 0x6d, 0x9b, 0x3a, 0x4c, 0x1e, 0x5f, 0xa0, 0xb0, 0xd4, 0xe7};
static uint8_t setup_val[48];
enum { S_SVC, S_VAL_C, S_VAL, S_NB };
static const esp_gatts_attr_db_t setup_db[S_NB] = {
    [S_SVC] = {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&UUID_PRI, ESP_GATT_PERM_READ, 16, 16, (uint8_t *)UUID_SETUP_SVC}},
    [S_VAL_C] = CHR(P_RWW),
    [S_VAL] = {{ESP_GATT_RSP_BY_APP}, {ESP_UUID_LEN_128, (uint8_t *)UUID_SETUP_CHR, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
               sizeof(setup_val), 0, setup_val}},
};

#if HOGP_CLIP
/* Shared clipboard (two chips only): its own service ...04 with one characteristic ...03, write
   without response + notify, both only on an encrypted link. Packets: clip_xfer.h; which PC gets
   which text: clip_hub.h. The text is never logged.
   Created last, so no handle PCs have saved moves. Its own service, not an extra characteristic at
   the end of the setup service: the last service always reports its range as ending at 0xffff, so a
   PC that saved the table before (BlueZ, seen) re-reads the services after Service Changed, finds
   the setup service "unchanged" and never looks inside it. Never grow the last service: add one. */
static const uint8_t UUID_CLIP_SVC[16] = {0x04, 0x5e, 0x7a, 0x5e, 0x1e, 0x0b, 0x6d, 0x9b, 0x3a, 0x4c, 0x1e, 0x5f, 0xa0, 0xb0, 0xd4, 0xe7};
static const uint8_t UUID_CLIP_CHR[16] = {0x03, 0x5e, 0x7a, 0x5e, 0x1e, 0x0b, 0x6d, 0x9b, 0x3a, 0x4c, 0x1e, 0x5f, 0xa0, 0xb0, 0xd4, 0xe7};
static uint8_t clip_val[61];
static uint8_t clip_ccc[2];
enum { C_SVC, C_VAL_C, C_VAL, C_CCC, C_NB };
static const esp_gatts_attr_db_t clip_db[C_NB] = {
    [C_SVC] = {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&UUID_PRI, ESP_GATT_PERM_READ, 16, 16, (uint8_t *)UUID_CLIP_SVC}},
    [C_VAL_C] = CHR(P_WNR_N),
    [C_VAL] = {{ESP_GATT_RSP_BY_APP}, {ESP_UUID_LEN_128, (uint8_t *)UUID_CLIP_CHR, ESP_GATT_PERM_WRITE_ENCRYPTED,
               sizeof(clip_val), 0, clip_val}},
    [C_CCC] = CCC(clip_ccc),
};
static uint16_t clip_h[C_NB];
#endif

static uint16_t hid_h[H_NB], abs_h[A_NB], set_h[S_NB];
#if HOGP_CLIP
#define IS_CLIP_CCC(h) ((h) == clip_h[C_CCC] && clip_h[C_CCC])
#else
#define IS_CLIP_CCC(h) false
#endif
static hogp_setup_cb_t s_setup_cb;
static void host_smooth(int host, bool on);
static esp_gatt_if_t s_if = ESP_GATT_IF_NONE;
static int s_svc_started;  // BAS and DIS services started so far

/* ------------------------------------------------------------------ connections */
typedef struct {
    bool used, enc;
    bool fresh;             // the slot had never had a PC when this link came: it may pair (hogp_sec_req)
    uint16_t conn_id;
    esp_bd_addr_t bda;
    uint16_t interval;  // units of 1.25 ms
    uint16_t mtu;       // ATT MTU of this link (23 until the PC raises it)
#if HOGP_CLIP
    int64_t input_us;   // last key, click or move report queued on this link (clipboard packets wait)
    int64_t tell_at;    // esp_timer time to send this PC the Service Changed indication (0 = none)
#endif
    uint32_t sent, failed, merged, congestions;
    bool asked_timeout;     // asked this PC once for a longer supervision timeout
    bool asked_enc;         // still not encrypted 2 s after connecting: we asked for it (host_check)
    bool checked;           // 4 s after connecting: logged its controller, asked again for a short interval
    int64_t conn_us;
    bool congested;         // GATT says the link is congested: hold moves back like a full queue
    uint8_t q_max;          // most free TX buffers seen on this link lately = queue empty
    uint8_t q_win;          // most seen in the current 1 s window
    int64_t q_win_start;
    bool abs_pending;       // newest absolute position, waiting for room in the TX queue
    uint8_t abs_rep[7];
    // smoothing (s_smooth_ms > 0, relative pointer only): the pointer timeline (ptr_track.h) of the
    // relative moves summed up. starved = ran dry while moving, bridged = kept moving through it.
    ptr_track_t trk;
    bool rel_mode;                   // the last pointer report was relative
    int32_t rel_x, rel_y;            // relative moves summed up
    int32_t rel_sent_x, rel_sent_y;  // how much of them has gone out
    uint32_t rel_gen;                // bumped when the sums restart (a send in flight then doesn't count)
    bool raw;                        // this PC's helper turned smoothing off ("smooth off"); on again
                                     // with each connection, until its helper says so again
    bool push_ok;                    // after an absolute report: +-127 sideways pushes are the entry push
    int16_t push_left;               // entry pushes not sent yet (+ right, - left), sent as room allows
    int64_t push_t0;                 // when this entry's first push came; 0: none yet
    uint32_t held;                   // pointer sends held back for room (see move_room)
    uint8_t buttons;
    // slow-moment log (slow_check, once a second): counters at the last check, and how long the
    // link stayed backed up
    int64_t cong_us;        // when the current backup began
    uint32_t cong_max_ms;   // longest backup since the last check
    uint32_t l_sent, l_failed, l_cong, l_starved, l_held;
} host_t;

/* Smoothing. Mouse positions reach us unevenly (measured: 29 % bunched under 8 ms, 9 % late over
   16 ms; the mouse reports every ~10 ms) and the PC link sends on its own beat (7.5 or 15 ms), so each
   send carried 0, 1 or 2 mouse moves: uneven steps, felt as "not smooth", in game mode too. Instead,
   positions are put back on an even timeline (a bunched one is spaced out by ~0.7 of the usual gap)
   and every send carries where the pointer was s_smooth_ms ago, interpolated. Costs that much delay.
   The mouse also goes quiet for 25-60 ms now and then (~10 % of reports while moving), then sends
   the held reports at once: the timeline keeps the pointer moving through that, easing off, and
   never steps it back when the burst arrives (ptr_track.c). Relative moves get the same: summed
   into a position, smoothed, and sent as the difference, one report per link event.
   Clicks, wheel and pan go out at once, at the position on screen. 0 = off, for every PC; a helper
   turns it off for its own PC (h->raw). Off, a relative move goes out as it comes while the link has
   room, else summed up with the next (raw_drain): never into a full queue (see move_room), none lost.
   The absolute pointer is never smoothed: each position goes out as soon as the link has room, a
   newer one replacing one still waiting. Smoothed, a Mac on the absolute pointer moved jerkily (bench
   2026-12-16: ~1 send a second missed its link event and the next step doubled, and the timeline slowed
   over the mouse's late reports, ~0.6 a second); unsmoothed it moves smoothly. */
static volatile int s_smooth_ms = 20;  // bridges most late mouse reports; 12 left Mac bursts (D0 = off)

static host_t s_host[HOGP_HOSTS];
#if HOGP_CLIP
static clip_hub_t s_clip;  // under s_lock
// The keyboard's and mouse's signal for each PC's helper (signal_stat.h), on the clipboard characteristic:
// a notification, so nobody waits for an answer (a read the switch failed to answer would end the link).
static uint8_t s_sig_pkt[HOGP_HOSTS][SIG_PACKET];  // under s_lock
static bool s_sig_due[HOGP_HOSTS];                 // under s_lock
static SemaphoreHandle_t s_type_lock;  // Right Ctrl + V (see type_task)
static clip_type_t s_type;             // under s_type_lock
static volatile bool s_typing;
#endif

// Hook for the chip that owns the PC links: a PC's link is now encrypted (bda: its connection address).
__attribute__((weak)) void hogp_host_secured(int host, const uint8_t *bda) { (void)host; (void)bda; }
static SemaphoreHandle_t s_lock;
static hogp_leds_cb_t s_leds_cb;
static bool s_adv_on, s_adv_ready;

static esp_ble_adv_params_t adv_params = {
    .adv_int_min = 0x20, .adv_int_max = 0x40,  // 20-40 ms
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

static uint8_t hid_uuid128[16] = {0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80,
                                  0x00, 0x10, 0x00, 0x00, 0x12, 0x18, 0x00, 0x00};

__attribute__((unused)) static esp_ble_adv_data_t adv_data = {
    .set_scan_rsp = false,
    .include_name = true,
    .include_txpower = false,
    .min_interval = 0x0006, .max_interval = 0x000C,  // 7.5-15 ms preferred connection interval
    .appearance = APPEARANCE,
    .service_uuid_len = sizeof(hid_uuid128), .p_service_uuid = hid_uuid128,
    .flag = ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT,
};

/* "Twindesk PC 1" / "Twindesk PC 2" (BLE 5 builds, i.e. the ESP32-C3): one advertising set per slot, each
   with its own static random address, so a PC is PC 1 or PC 2 by the name it paired with, not by
   pairing order. We hand out no identity key (IRK/identity address): a PC then keeps the set's own
   address as ours and reconnects to that set. */
#if CONFIG_BT_BLE_50_FEATURES_SUPPORTED
#define HOGP_AB 1
static const char *const AB_NAME[HOGP_HOSTS] = {DEVICE_NAME " PC 1", DEVICE_NAME " PC 2"};
static bool s_ab_on[HOGP_HOSTS];
static int s_ab_ready;  // sets configured (params, address, data)
// Which set each new connection came through. ADV_TERMINATED (GAP) and CONNECT (GATTS) may come
// in either order; whichever is second finishes the pairing of the two.
typedef struct { bool valid; uint16_t handle; int inst; } ab_term_t;
static ab_term_t s_term[4];
static struct { bool valid; uint16_t handle, conn_id, interval; esp_bd_addr_t bda; } s_pend[4];

/* "Twindesk setup": a third advertising set, on for a few minutes after Right Ctrl + S. macOS refuses
   Chrome a connection to a device it holds as a keyboard ("Unsupported device"), and swallows reports
   sent through the keyboard link, so the setup page connects to this device instead: its own address,
   no pairing. The page's first line says which PC it is on ("pc 2"). */
#define SETUP_INST HOGP_HOSTS
#define SETUP_NAME DEVICE_NAME " setup"
static bool s_setup_adv_on;
static int64_t s_setup_until;                     // window end, esp_timer time; 0 = closed
static bool s_setup_conn;                         // a setup page is connected
static uint16_t s_setup_cid;
static int s_setup_pc = -1;                       // slot named by the page's "pc N" line
static esp_timer_handle_t s_setup_tmr;
#else
#define HOGP_AB 0
#endif

// What this chip's BLE bond list holds: on the C3 only the PCs (keyboards and mice pair with the ESP32)
#if HOGP_AB
#define BONDS_WHAT "PCs"
#else
#define BONDS_WHAT "PCs + BLE keyboards/mice"
#endif

static int free_slots(void) {
    int n = 0;
    for (int i = 0; i < HOGP_HOSTS; i++) n += !s_host[i].used;
    return n;
}

#if HOGP_AB
static void ab_stop(int i) {
    uint8_t inst = (uint8_t)i;
    esp_ble_gap_ext_adv_stop(1, &inst);
}
static void ab_start(int i) {
    esp_ble_gap_ext_adv_t a = {.instance = (uint8_t)i, .duration = 0, .max_events = 0};
    esp_ble_gap_ext_adv_start(1, &a);
}
#endif

// Advertise while a slot is free; bonded PCs reconnect to the same advertising.
static void adv_update(void) {
#if HOGP_AB
    if (s_ab_ready < HOGP_HOSTS + 1) return;
    for (int i = 0; i < HOGP_HOSTS; i++) {
        if (!s_host[i].used && !s_ab_on[i]) ab_start(i);
        else if (s_host[i].used && s_ab_on[i]) ab_stop(i);
    }
    bool setup = s_setup_until && esp_timer_get_time() < s_setup_until && !s_setup_conn;
    if (setup && !s_setup_adv_on) ab_start(SETUP_INST);
    else if (!setup && s_setup_adv_on) ab_stop(SETUP_INST);
    return;
#endif
    if (!s_adv_ready) return;
    bool want = free_slots() > 0;
    if (want && !s_adv_on) {
        esp_ble_gap_start_advertising(&adv_params);
    } else if (!want && s_adv_on) {
        esp_ble_gap_stop_advertising();
    }
}

/* Each slot belongs to one PC (slot 0 = PC 1, slot 1 = PC 2), kept in NVS by address, so a PC
   keeps its side whatever order the PCs connect in. A new PC takes an empty slot, or else the slot
   of a PC that isn't connected. */
static uint8_t s_owner[HOGP_HOSTS][6];

/* Who may pair. A slot that never had a PC takes any PC: a new switch, or one whose PCs were
   forgotten, pairs with no extra step. A slot that has had a PC is still advertised while that PC is
   away, so it can reconnect; but a new PC may pair on it only while the pairing window is open (Right
   Ctrl + P, the button held, the console 'P'; hogp_pair_window). Without that, any computer nearby
   could pair while the owner's PC is off, take the slot, and get everything typed on it. A bonded PC
   never pairs again: it encrypts with the key it has. */
static int64_t s_pair_until;  // esp_timer time the window closes; 0 = closed
#if !HOGP_AB
static bool s_pick_fresh;     // pick_slot_locked: the slot it picked had no PC
#endif

#if HOGP_CLIP
/* The attribute table grew (the clipboard characteristic). A PC paired before that keeps its saved
   copy of the table and never sees the new characteristic, until it is told the table changed. So
   each PC slot remembers the table version its PC was last told about; a PC that reconnects on an
   older one gets one Service Changed indication (whole range), 3 s after its link is encrypted (sent
   at once, BlueZ ignored it: its client was still setting up). Bump DB_VER whenever the table
   changes again. Needs CONFIG_BT_GATTS_SEND_SERVICE_CHANGE_MANUAL. NVS key "dbver". */
#define DB_VER 3  // the clipboard in its own service (1 and 2: bench builds only)
#define DB_TELL_US 3000000
static uint8_t s_dbv[HOGP_HOSTS];  // per slot: DB_VER its PC knows (0 = from before the clipboard)
#endif

static void owners_load(void) {
    nvs_handle_t h;
    size_t n = sizeof(s_owner);
    if (nvs_open("hogp", NVS_READONLY, &h) == ESP_OK) {
        nvs_get_blob(h, "owners", s_owner, &n);
#if HOGP_CLIP
        n = sizeof(s_dbv);
        nvs_get_blob(h, "dbver", s_dbv, &n);
#endif
        nvs_close(h);
    }
}

static void owners_save(void) {
    nvs_handle_t h;
    if (nvs_open("hogp", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "owners", s_owner, sizeof(s_owner));
        nvs_commit(h);
        nvs_close(h);
    }
}

static bool addr_zero(const uint8_t *b) {
    for (int i = 0; i < 6; i++)
        if (b[i]) return false;
    return true;
}

__attribute__((unused)) static int pick_slot_locked(const uint8_t *bda) {
#if !HOGP_AB
    s_pick_fresh = false;
    for (int i = 0; i < HOGP_HOSTS; i++)
        if (!s_host[i].used && !memcmp(s_owner[i], bda, 6)) return i;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < HOGP_HOSTS; i++)
            if (!s_host[i].used && (pass || addr_zero(s_owner[i]))) {
                s_pick_fresh = !pass;
                // a slot that had a PC goes to a new one only once it has paired (owner_secured)
                if (!pass) {
                    memcpy(s_owner[i], bda, 6);
                    owners_save();
                }
                return i;
            }
#else
    (void)bda;
#endif
    return -1;
}

static void owner_clear(const uint8_t *bda) {
    for (int i = 0; i < HOGP_HOSTS; i++)
        if (!memcmp(s_owner[i], bda, 6)) memset(s_owner[i], 0, 6);
    owners_save();
}

static void host_connected(int i, uint16_t conn_id, uint16_t interval, const uint8_t *bda);
#if HOGP_AB
static void set_connected(int inst, uint16_t conn_id, uint16_t interval, const uint8_t *bda);
#endif

static int slot_by_conn(uint16_t conn_id) {
    for (int i = 0; i < HOGP_HOSTS; i++)
        if (s_host[i].used && s_host[i].conn_id == conn_id) return i;
    return -1;
}

static int slot_by_bda(const esp_bd_addr_t bda) {
    for (int i = 0; i < HOGP_HOSTS; i++)
        if (s_host[i].used && !memcmp(s_host[i].bda, bda, 6)) return i;
    return -1;
}

static const char *bda_str(const uint8_t *b, char *buf) {
    sprintf(buf, "%02x:%02x:%02x:%02x:%02x:%02x", b[0], b[1], b[2], b[3], b[4], b[5]);
    return buf;
}

/* A bonded PC that reconnects encrypts the link with its stored key on its own, often before
   host_connected() runs. Bluedroid (ESP-IDF 5.5.6, smp_link_encrypted) then runs its "pairing just
   finished" step, smp_check_auth_req, which wipes the PC's key from the stack's memory (NVS keeps
   it). The link works, but the next time that PC connects the stack has no key for it
   (ltk_req_neg_reply, "pairing failed, reason 0x66"), the PC drops the link and retries: seen 320
   times over 100 s on Linux, until it paired again. A reboot reloads NVS, hence "after a C3 restart
   only the first connection works". If the stack's one SMP slot was busy with the other PC at that
   moment, the same step also sent this PC that other procedure's keys (Linux: "unexpected SMP
   command 0x06/0x07") and waited 30 s for an answer that never came (smp_rsp_timeout state=15,
   reason 0x63), then dropped the link.
   So: no Security Request of ours while a bonded PC is encrypting by itself (host_check asks only
   if the link is still open 2 s later), and after every pairing result or disconnect of a PC its
   bond goes back from NVS into the stack. There's no public API for that, so it uses Bluedroid's
   own loader (the one bluedroid_enable runs at boot), for this one bond. */
extern int _btc_storage_in_fetch_bonded_ble_device(const char *remote_bd_addr, int add);
extern void btc_config_lock(void);
extern void btc_config_unlock(void);
static int bond_list(esp_ble_bond_dev_t **out);

static void bond_reload(int host, const uint8_t *bda) {
    esp_ble_bond_dev_t *l;
    int n = bond_list(&l), k = 0;
    while (k < n && memcmp(l[k].bd_addr, bda, 6) && memcmp(l[k].bond_key.pid_key.static_addr, bda, 6)) k++;
    if (k < n) {
        char s[18];
        bda_str(l[k].bd_addr, s);  // the bond's NVS section name
        btc_config_lock();
        int st = _btc_storage_in_fetch_bonded_ble_device(s, 1);
        btc_config_unlock();
        ESP_LOGI(TAG, "host %d: bond %s %s", host, s, st == 0 ? "reloaded into the stack" : "not reloaded");
    }
    free(l);
}

// The link on slot i is encrypted: a bonded PC, or one that just paired. The slot is that PC's now.
#if HOGP_CLIP
static void db_mark(int i) {
    s_dbv[i] = DB_VER;
    nvs_handle_t h;
    if (nvs_open("hogp", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "dbver", s_dbv, sizeof(s_dbv));
        nvs_commit(h);
        nvs_close(h);
    }
}
#endif

static void owner_secured(int i) {
    if (i < 0 || i >= HOGP_HOSTS) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool changed = s_host[i].used && memcmp(s_owner[i], s_host[i].bda, 6);
    if (changed) {
        memcpy(s_owner[i], s_host[i].bda, 6);
        owners_save();
    }
#if HOGP_CLIP
    // a new owner found the table as it is now; an old one may still hold the table from before
    bool old = s_host[i].used && s_dbv[i] != DB_VER;
    if (old && !changed && !s_host[i].tell_at) s_host[i].tell_at = esp_timer_get_time() + DB_TELL_US;  // db_tell
#endif
    xSemaphoreGive(s_lock);
#if HOGP_CLIP
    if (old && changed) db_mark(i);
#endif
}

static bool pair_window_open(void) { return s_pair_until && esp_timer_get_time() < s_pair_until; }

void hogp_pair_window(int secs) {
    s_pair_until = secs > 0 ? esp_timer_get_time() + (int64_t)secs * 1000000 : 0;
    if (secs > 0) ESP_LOGI(TAG, "pairing window open for %d s: a new PC may pair on a PC slot that isn't connected", secs);
    else ESP_LOGI(TAG, "pairing window closed");
}

// A known bond: the PC encrypts with its key when asked, it does not pair again.
static bool bonded(const uint8_t *bda) {
    esp_ble_bond_dev_t *l;
    int n = bond_list(&l), k = 0;
    while (k < n && memcmp(l[k].bd_addr, bda, 6) && memcmp(l[k].bond_key.pid_key.static_addr, bda, 6)) k++;
    free(l);
    return k < n;
}

bool hogp_sec_req(const uint8_t *bda) {
    char a[18];
    bool window = pair_window_open();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int i = slot_by_bda(bda);
    bool ok;
#if HOGP_AB
    // not on a PC slot (yet), or the setup device: only while the window is open
    ok = window || (i >= 0 && s_host[i].fresh);
#else
    ok = i < 0 || window || s_host[i].fresh;  // one chip: no slot = a keyboard or mouse we connected to
#endif
    xSemaphoreGive(s_lock);
    // A PC this switch is bonded with may pair again: the stack sometimes loses a bonded PC's key from
    // memory (bond_reload), and that PC heals it by pairing anew.
    bool again = !ok && bonded(bda);
    ok = ok || again;
    esp_ble_gap_security_rsp((uint8_t *)bda, ok);
    if (ok) {
        if (i >= 0)
            ESP_LOGI(TAG, "host %d: %s pairs (%s)", i, bda_str(bda, a),
                     again ? "a PC already bonded" : window ? "pairing window" : "a slot that had no PC");
        return true;
    }
    if (i >= 0) {
        ESP_LOGW(TAG, "%s asked to pair as PC %d, which belongs to another PC: refused. To pair a new PC there, "
                      "press Right Ctrl + P on the switch first (2 minutes)", bda_str(bda, a), i + 1);
        esp_ble_gap_disconnect((uint8_t *)bda);  // frees the slot for its own PC
    } else {
        ESP_LOGW(TAG, "%s asked to pair outside a PC slot: refused", bda_str(bda, a));
    }
    return false;
}

/* ------------------------------------------------------------------ GAP */
void hogp_gap_event(esp_gap_ble_cb_event_t e, esp_ble_gap_cb_param_t *p) {
    char a[18];
    switch (e) {
#if HOGP_AB
    case ESP_GAP_BLE_EXT_ADV_SET_PARAMS_COMPLETE_EVT:
        if (p->ext_adv_set_params.status != ESP_BT_STATUS_SUCCESS)
            ESP_LOGE(TAG, "advertising set %d params failed: 0x%x", p->ext_adv_set_params.instance, p->ext_adv_set_params.status);
        break;
    case ESP_GAP_BLE_EXT_ADV_SET_RAND_ADDR_COMPLETE_EVT:
        if (p->ext_adv_set_rand_addr.status != ESP_BT_STATUS_SUCCESS)
            ESP_LOGE(TAG, "advertising set %d address failed: 0x%x", p->ext_adv_set_rand_addr.instance, p->ext_adv_set_rand_addr.status);
        break;
    case ESP_GAP_BLE_EXT_ADV_DATA_SET_COMPLETE_EVT:
        if (++s_ab_ready == HOGP_HOSTS + 1) adv_update();
        break;
    case ESP_GAP_BLE_EXT_ADV_START_COMPLETE_EVT:
        // adv_kick() repeats starts; only log changes
        if (p->ext_adv_start.status == ESP_BT_STATUS_SUCCESS) {
            for (int k = 0; k < p->ext_adv_start.instance_num; k++) {
                int i = p->ext_adv_start.instance[k];
                if (i < HOGP_HOSTS && !s_ab_on[i]) {
                    s_ab_on[i] = true;
                    ESP_LOGI(TAG, "advertising as \"%s\"", AB_NAME[i]);
                } else if (i == SETUP_INST && !s_setup_adv_on) {
                    s_setup_adv_on = true;
                    ESP_LOGI(TAG, "advertising as \"%s\"", SETUP_NAME);
                }
            }
        }
        break;
    case ESP_GAP_BLE_EXT_ADV_STOP_COMPLETE_EVT:
        for (int k = 0; k < p->ext_adv_stop.instance_num; k++) {
            int i = p->ext_adv_stop.instance[k];
            if (i < HOGP_HOSTS) s_ab_on[i] = false;
            else if (i == SETUP_INST && s_setup_adv_on) {
                s_setup_adv_on = false;
                ESP_LOGI(TAG, "\"%s\" hidden", SETUP_NAME);
            }
        }
        break;
    case ESP_GAP_BLE_ADV_TERMINATED_EVT: {
        int inst = p->adv_terminate.adv_instance;
        if (inst > SETUP_INST) break;
        if (inst == SETUP_INST) s_setup_adv_on = false;
        else s_ab_on[inst] = false;
        if (p->adv_terminate.status != 0) break;  // ended without a connection
        uint16_t h = p->adv_terminate.conn_idx;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int k = 0;
        while (k < 4 && !(s_pend[k].valid && s_pend[k].handle == h)) k++;
        if (k < 4) {  // CONNECT came first
            s_pend[k].valid = false;
            uint16_t cid = s_pend[k].conn_id, itv = s_pend[k].interval;
            esp_bd_addr_t bda;
            memcpy(bda, s_pend[k].bda, 6);
            xSemaphoreGive(s_lock);
            set_connected(inst, cid, itv, bda);
            break;
        }
        for (k = 0; k < 4 && s_term[k].valid; k++) {}
        s_term[k < 4 ? k : 0] = (ab_term_t){.valid = true, .handle = h, .inst = inst};
        xSemaphoreGive(s_lock);
        break;
    }
#else
    case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
        s_adv_ready = true;
        adv_update();
        break;
    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        // adv_kick() repeats the start while a slot is free; a repeat may fail harmlessly when the
        // controller is already advertising, so only log changes.
        if (p->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS) {
            if (!s_adv_on) ESP_LOGI(TAG, "advertising on");
            s_adv_on = true;
        }
        break;
    case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
        s_adv_on = false;
        ESP_LOGI(TAG, "advertising off");
        break;
#endif
    case ESP_GAP_BLE_AUTH_CMPL_EVT: {
        const esp_ble_auth_cmpl_t *ac = &p->ble_security.auth_cmpl;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int i = slot_by_bda(ac->bd_addr);
        if (i < 0) {  // address changed (resolvable private address): take the only unencrypted slot
            int cand = -1, n = 0;
            for (int k = 0; k < HOGP_HOSTS; k++)
                if (s_host[k].used && !s_host[k].enc) { cand = k; n++; }
            if (n == 1) i = cand;
        }
        if (i >= 0) s_host[i].enc = ac->success;
        bool pc = i >= 0;  // after a failure the link may be gone already: known by its address then
        for (int k = 0; k < HOGP_HOSTS && !pc; k++) pc = !addr_zero(s_owner[k]) && !memcmp(s_owner[k], ac->bd_addr, 6);
        xSemaphoreGive(s_lock);
        if (pc) bond_reload(i, ac->bd_addr);  // see bond_reload: this result may have wiped the key
        if (ac->success)
            ESP_LOGI(TAG, "host %d: encrypted, bonded with %s", i, bda_str(ac->bd_addr, a));
        if (ac->success) owner_secured(i);
        if (ac->success && i >= 0) {
            esp_bd_addr_t b;
            xSemaphoreTake(s_lock, portMAX_DELAY);
            memcpy(b, s_host[i].bda, 6);
            xSemaphoreGive(s_lock);
            hogp_host_secured(i, b);
        }
        else
            ESP_LOGW(TAG, "host %d: pairing failed, reason 0x%x", i, ac->fail_reason);
        break;
    }
    case ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT: {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int i = slot_by_bda(p->update_conn_params.bda);
        bool ask_timeout = false;
        if (i >= 0) {
            s_host[i].interval = p->update_conn_params.conn_int;
            // A PC that picks a short supervision timeout (macOS: 720 ms) drops whenever the shared radio
            // is busy for that long (mouse reconnect, Classic page). Ask once per connection for 15-30 ms
            // and 5 s; the PC may still say no.
            if (p->update_conn_params.timeout < 200 && !s_host[i].asked_timeout) {
                s_host[i].asked_timeout = true;
                ask_timeout = true;
            }
        }
        xSemaphoreGive(s_lock);
        if (ask_timeout) {
            esp_ble_conn_update_params_t cp = {.min_int = 6, .max_int = 9, .latency = 0, .timeout = 500};
            memcpy(cp.bda, p->update_conn_params.bda, 6);
            esp_ble_gap_update_conn_params(&cp);
            ESP_LOGI(TAG, "host %d: timeout %d ms is short, asking for 5 s", i, p->update_conn_params.timeout * 10);
        }
        // A BLE mouse/keyboard (we are central) may ask for 7.5-8.75 ms, which starves the PC links on
        // the shared radio (seen: congestion, then 0x22 / 0x8 drops). Holding it to 15 ms became a
        // tug-of-war (the iClever mouse re-asks for 11.25 ms every 2 s), so accept 11.25 ms and only
        // push back below that. Its latency is kept: it costs us no airtime.
        if (i < 0 && p->update_conn_params.status == ESP_BT_STATUS_SUCCESS && p->update_conn_params.conn_int < 9) {
            esp_ble_conn_update_params_t cp = {.min_int = 9, .max_int = 12,
                                               .latency = p->update_conn_params.latency,
                                               .timeout = p->update_conn_params.timeout};
            memcpy(cp.bda, p->update_conn_params.bda, 6);
            esp_ble_gap_update_conn_params(&cp);
            ESP_LOGI(TAG, "input device %s asked for %.2f ms: asking for 11.25-15 ms",
                     bda_str(p->update_conn_params.bda, a), p->update_conn_params.conn_int * 1.25f);
        }
        ESP_LOGI(TAG, "host %d: interval %.2f ms, latency %d, timeout %d ms", i,
                 p->update_conn_params.conn_int * 1.25f, p->update_conn_params.latency,
                 p->update_conn_params.timeout * 10);
        break;
    }
    default:
        break;
    }
}

// A PC is connected on slot i: record it, ask for encryption and a short interval.
static void host_connected(int i, uint16_t conn_id, uint16_t interval, const uint8_t *bda) {
    char a[18];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_host[i] = (host_t){.used = true, .conn_id = conn_id, .interval = interval, .mtu = 23, .conn_us = esp_timer_get_time()};
    memcpy(s_host[i].bda, bda, 6);
#if HOGP_AB
    s_host[i].fresh = addr_zero(s_owner[i]);  // the owner is written once the link is encrypted (owner_secured)
#else
    s_host[i].fresh = s_pick_fresh;
#endif
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "host %d: connected %s, conn %d, interval %.2f ms", i, bda_str(bda, a), conn_id, interval * 1.25f);
#if HOGP_AB
    // One GAP Device Name for both sets: show the name this PC connected to while it reads it.
    esp_ble_gap_set_device_name(AB_NAME[i]);
#endif
    // No esp_ble_set_encryption here: a bonded PC encrypts by itself, and our request would take the
    // stack's one SMP slot just when the other PC may need it (bond_reload). host_check asks after 2 s.
    // 7.5-11.25 ms: smoother pointer than 15 ms. macOS takes 11.25 ms at best for HID.
    esp_ble_conn_update_params_t cp = {.min_int = 6, .max_int = 9, .latency = 0, .timeout = 400};
    memcpy(cp.bda, bda, 6);
    esp_ble_gap_update_conn_params(&cp);
    adv_update();
}

#if HOGP_AB
// A connection came through advertising set inst: a PC's set, or the setup device.
static void set_connected(int inst, uint16_t conn_id, uint16_t interval, const uint8_t *bda) {
    if (inst < HOGP_HOSTS) {
        host_connected(inst, conn_id, interval, bda);
        return;
    }
    char a[18];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_setup_conn = true;
    s_setup_cid = conn_id;
    s_setup_pc = -1;
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "setup page connected from %s, conn %d", bda_str(bda, a), conn_id);
    adv_update();
}

static void setup_tmr_cb(void *arg) {
    (void)arg;
    if (s_setup_until && esp_timer_get_time() >= s_setup_until) {
        s_setup_until = 0;
        ESP_LOGI(TAG, "setup window closed");
    }
    adv_update();
}
#endif

void hogp_setup_window(int secs) {
#if HOGP_AB
    if (!s_setup_tmr) {
        const esp_timer_create_args_t ta = {.callback = setup_tmr_cb, .name = "setup_win"};
        esp_timer_create(&ta, &s_setup_tmr);
    }
    esp_timer_stop(s_setup_tmr);
    s_setup_until = secs > 0 ? esp_timer_get_time() + (int64_t)secs * 1000000 : 0;
    ESP_LOGI(TAG, "setup window %s", secs > 0 ? "open" : "closed");
    if (secs > 0) esp_timer_start_once(s_setup_tmr, (uint64_t)secs * 1000000);
    adv_update();
#else
    (void)secs;
#endif
}

#if HOGP_AB
// Static random address for set i: from the chip's public address, top two bits set (static).
static void ab_addr(int i, esp_bd_addr_t out) {
    memcpy(out, esp_bt_dev_get_address(), 6);
    out[0] |= 0xC0;
    out[5] ^= (uint8_t)(0x5A + i);
}

static void ab_setup(void) {
    for (int i = 0; i <= SETUP_INST; i++) {
        esp_ble_gap_ext_adv_params_t ep = {
            .type = ESP_BLE_GAP_SET_EXT_ADV_PROP_LEGACY_IND,  // plain adverts every OS understands
            .interval_min = 0x20, .interval_max = 0x40,         // 20-40 ms
            .channel_map = ADV_CHNL_ALL,
            .own_addr_type = BLE_ADDR_TYPE_RANDOM,
            .filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
            .primary_phy = ESP_BLE_GAP_PHY_1M,
            .secondary_phy = ESP_BLE_GAP_PHY_1M,
            .sid = (uint8_t)i,
            .tx_power = EXT_ADV_TX_PWR_NO_PREFERENCE,
            .scan_req_notif = false,
        };
        esp_bd_addr_t ra;
        ab_addr(i, ra);
        uint8_t d[31], n = 0;
        const char *name = i < HOGP_HOSTS ? AB_NAME[i] : SETUP_NAME;
        size_t nl = strlen(name);
        d[n++] = 2; d[n++] = 0x01; d[n++] = 0x06;                                   // flags: LE general, no BR/EDR
        if (i < HOGP_HOSTS) {  // the setup device is no keyboard: a PC must not take it for one
            d[n++] = 3; d[n++] = 0x19; d[n++] = APPEARANCE & 0xFF; d[n++] = APPEARANCE >> 8;
            d[n++] = 3; d[n++] = 0x03; d[n++] = 0x12; d[n++] = 0x18;              // HID service
        }
        d[n++] = (uint8_t)(nl + 1); d[n++] = 0x09; memcpy(&d[n], name, nl); n += nl;
        esp_ble_gap_ext_adv_set_params(i, &ep);
        esp_ble_gap_ext_adv_set_rand_addr(i, ra);
        esp_ble_gap_config_ext_adv_data_raw(i, n, d);
    }
}
#endif

/* ------------------------------------------------------------------ GATTS */
static void gatts_cb(esp_gatts_cb_event_t e, esp_gatt_if_t gif, esp_ble_gatts_cb_param_t *p) {
    char a[18];
    switch (e) {
    case ESP_GATTS_REG_EVT:
        s_if = gif;
        esp_ble_gap_set_device_name(DEVICE_NAME);
        esp_ble_gap_config_local_icon(APPEARANCE);
#if HOGP_AB
        ab_setup();
#else
        esp_ble_gap_config_adv_data(&adv_data);
#endif
        esp_ble_gatts_create_attr_tab(hid_db, gif, H_NB, 0);
        break;
    case ESP_GATTS_CREAT_ATTR_TAB_EVT: {
        uint16_t uuid = p->add_attr_tab.svc_uuid.uuid.uuid16;
        if (p->add_attr_tab.status != ESP_GATT_OK) {
            ESP_LOGE(TAG, "attr table 0x%04x failed: 0x%x", uuid, p->add_attr_tab.status);
            break;
        }
        // Start the service; the next table is created on its START_EVT. Creating it here, while
        // this service is still starting, makes Bluedroid feed START_EVT into the table creation
        // (assert in future_ready).
        if (uuid == UUID_HID && p->add_attr_tab.svc_inst_id == 0) memcpy(hid_h, p->add_attr_tab.handles, sizeof(hid_h));
        if (uuid == UUID_HID && p->add_attr_tab.svc_inst_id == 3) memcpy(abs_h, p->add_attr_tab.handles, sizeof(abs_h));
        if (p->add_attr_tab.svc_inst_id == 4) memcpy(set_h, p->add_attr_tab.handles, sizeof(set_h));
#if HOGP_CLIP
        if (p->add_attr_tab.svc_inst_id == 5) memcpy(clip_h, p->add_attr_tab.handles, sizeof(clip_h));
#endif
        esp_ble_gatts_start_service(p->add_attr_tab.handles[0]);
        break;
    }
    case ESP_GATTS_START_EVT:
        if (p->start.status != ESP_GATT_OK) {
            ESP_LOGE(TAG, "service %d start failed: 0x%x", p->start.service_handle, p->start.status);
        } else if (p->start.service_handle == hid_h[H_SVC]) {
            esp_ble_gatts_create_attr_tab(abs_db, gif, A_NB, 3);
        } else if (p->start.service_handle == abs_h[A_SVC]) {
            esp_ble_gatts_create_attr_tab(bas_db, gif, B_NB, 1);
        } else if (s_svc_started == 0) {
            s_svc_started++;
            esp_ble_gatts_create_attr_tab(dis_db, gif, D_NB, 2);
        } else if (s_svc_started == 1) {
            s_svc_started++;
            esp_ble_gatts_create_attr_tab(setup_db, gif, S_NB, 4);  // after the others: their handles don't move
#if HOGP_CLIP
        } else if (s_svc_started == 2) {
            s_svc_started++;
            esp_ble_gatts_create_attr_tab(clip_db, gif, C_NB, 5);  // last of all (see clip_db)
#endif
        } else {
            ESP_LOGI(TAG, "services ready");
        }
        break;
    case ESP_GATTS_CONNECT_EVT: {
        // GATTS sees every LE link, also the ones we open as central to BLE keyboards/mice
        // (esp32-bt's HID host). Only links where we are the peripheral are PCs.
        if (p->connect.link_role != 1) break;
#if HOGP_AB
        {
            // The slot is the advertising set the PC connected through (ADV_TERMINATED).
            uint16_t h = p->connect.conn_handle;
            xSemaphoreTake(s_lock, portMAX_DELAY);
            int k = 0;
            while (k < 4 && !(s_term[k].valid && s_term[k].handle == h)) k++;
            if (k < 4) {
                s_term[k].valid = false;
                int inst = s_term[k].inst;
                xSemaphoreGive(s_lock);
                set_connected(inst, p->connect.conn_id, p->connect.conn_params.interval, p->connect.remote_bda);
                break;
            }
            for (k = 0; k < 4 && s_pend[k].valid; k++) {}
            if (k == 4) k = 0;
            s_pend[k].valid = true;
            s_pend[k].handle = h;
            s_pend[k].conn_id = p->connect.conn_id;
            s_pend[k].interval = p->connect.conn_params.interval;
            memcpy(s_pend[k].bda, p->connect.remote_bda, 6);
            xSemaphoreGive(s_lock);
            (void)a;
            break;
        }
#else
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int i = pick_slot_locked(p->connect.remote_bda);
        s_adv_on = false;  // a connection ends legacy advertising
        xSemaphoreGive(s_lock);
        if (i < 0) {
            ESP_LOGI(TAG, "%s connected, no free slot", bda_str(p->connect.remote_bda, a));
            esp_ble_gatts_close(gif, p->connect.conn_id);
            break;
        }
        host_connected(i, p->connect.conn_id, p->connect.conn_params.interval, p->connect.remote_bda);
        break;
#endif
    }
    case ESP_GATTS_DISCONNECT_EVT: {
#if HOGP_AB
        if (s_setup_conn && p->disconnect.conn_id == s_setup_cid) {
            s_setup_conn = false;
            if (s_setup_pc >= 0) s_setup_until = 0;  // done: hide the setup device again
            ESP_LOGI(TAG, "setup page disconnected%s", s_setup_pc >= 0 ? ", setup window closed" : "");
            adv_update();
            break;
        }
#endif
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int i = slot_by_conn(p->disconnect.conn_id);
        esp_bd_addr_t gone;
        if (i >= 0) {
            s_host[i].used = false;
            memcpy(gone, s_host[i].bda, 6);
#if HOGP_CLIP
            clip_hub_disconnect(&s_clip, i);
            s_sig_due[i] = false;
#endif
        }
        xSemaphoreGive(s_lock);
        if (i < 0) break;  // a keyboard/mouse link, not a PC
        ESP_LOGI(TAG, "host %d: disconnected, reason 0x%x", i, p->disconnect.reason);
        bond_reload(i, gone);  // before the PC is back: the stack drops a key-less record on disconnect
        adv_update();
        break;
    }
    case ESP_GATTS_READ_EVT:
        if (p->read.handle == set_h[S_VAL] && set_h[S_VAL]) {
            int i = slot_by_conn(p->read.conn_id);
            esp_gatt_rsp_t r = {0};
            r.attr_value.handle = p->read.handle;
            r.attr_value.len = (uint16_t)snprintf((char *)r.attr_value.value, sizeof(r.attr_value.value),
                                                  i >= 0 ? "PC %d" : "setup", i + 1);
            esp_ble_gatts_send_response(gif, p->read.conn_id, p->read.trans_id, ESP_GATT_OK, &r);
        }
        break;
    case ESP_GATTS_WRITE_EVT: {
        int i = slot_by_conn(p->write.conn_id);
        uint16_t h = p->write.handle;
        if (h == set_h[S_VAL] && set_h[S_VAL]) {
            if (p->write.need_rsp) {
                esp_gatt_rsp_t r = {0};
                r.attr_value.handle = h;
                esp_ble_gatts_send_response(gif, p->write.conn_id, p->write.trans_id, ESP_GATT_OK, &r);
            }
            char line[sizeof(setup_val) + 1];
            uint16_t n = p->write.len < sizeof(setup_val) ? p->write.len : sizeof(setup_val);
            memcpy(line, p->write.value, n);
            line[n] = 0;
            int pc = i >= 0 && s_host[i].enc ? i : -1;  // a PC's own link: only once encrypted
#if HOGP_AB
            if (s_setup_conn && p->write.conn_id == s_setup_cid) {
                if (!strncmp(line, "pc ", 3)) {
                    int k = atoi(line + 3) - 1;
                    s_setup_pc = k >= 0 && k < HOGP_HOSTS ? k : -1;
                    ESP_LOGI(TAG, "setup page: for PC %d", s_setup_pc + 1);
                    break;
                }
                pc = s_setup_pc;
            }
#endif
            ESP_LOGI(TAG, "host %d: setup \"%s\"", pc, line);
            int smooth = ptr_smooth_line(line);
            if (smooth >= 0) {  // for this chip: the smoothing is here
                if (pc >= 0) host_smooth(pc, smooth);
            } else if (pc >= 0 && s_setup_cb) s_setup_cb(pc, line);
#if HOGP_CLIP
        } else if (h == clip_h[C_VAL] && clip_h[C_VAL]) {
            if (p->write.need_rsp) {
                // write without response only: a Write Request left unanswered would stall the PC's
                // ATT and drop its whole link 30 s later. Refuse it so a wrong helper shows at once.
                esp_ble_gatts_send_response(gif, p->write.conn_id, p->write.trans_id, ESP_GATT_WRITE_NOT_PERMIT, NULL);
                break;
            }
            if (i < 0) break;
            xSemaphoreTake(s_lock, portMAX_DELAY);
            clip_rx_res_t r = CLIP_RX_IGNORED;
            uint8_t id = 0;
            uint16_t len = 0;
            if (s_host[i].enc) {  // a PC's own encrypted link only (not the setup device)
                r = clip_hub_write(&s_clip, i, p->write.value, p->write.len, esp_timer_get_time());
                id = s_clip.s[i].rx.id;
                len = s_clip.s[i].rx.len;
            }
            xSemaphoreGive(s_lock);
            if (r == CLIP_RX_DONE) ESP_LOGI(TAG, "clip from PC %d: id %u, %u bytes", i + 1, id, len);
            else if (r == CLIP_RX_DROP) ESP_LOGW(TAG, "clip from PC %d: dropped", i + 1);
#endif
        } else if (h == hid_h[H_LED] && p->write.len >= 1) {
            if (s_leds_cb) s_leds_cb(i, p->write.value[0] & 0x07);
        } else if (h == hid_h[H_KBD_CCC] || h == abs_h[A_CCC] || h == hid_h[H_REL_CCC] || h == hid_h[H_CON_CCC] ||
                   IS_CLIP_CCC(h)) {
            // These need an encrypted link (ENC_RW), so the write itself proves it. Bluedroid sometimes
            // skips AUTH_CMPL when a bonded PC reconnects (seen after a reflash): without this the PC
            // stayed "not encrypted" and got nothing.
            if (i >= 0 && !s_host[i].enc) {
                xSemaphoreTake(s_lock, portMAX_DELAY);
                s_host[i].enc = true;
                xSemaphoreGive(s_lock);
                owner_secured(i);
                ESP_LOGI(TAG, "host %d: encrypted (notifications switched on)", i);
            }
            ESP_LOGI(TAG, "host %d: notifications %s on handle %d", i,
                     p->write.len && (p->write.value[0] & 1) ? "on" : "off", h);
#if HOGP_CLIP
            if (IS_CLIP_CCC(h) && i >= 0) {
                bool on = p->write.len && (p->write.value[0] & 1);
                xSemaphoreTake(s_lock, portMAX_DELAY);
                clip_hub_subscribe(&s_clip, i, on, esp_timer_get_time());
                xSemaphoreGive(s_lock);
                ESP_LOGI(TAG, "host %d: clipboard notifications %s", i, on ? "on" : "off");
            }
#endif
        } else if (i >= 0) {
            ESP_LOGI(TAG, "host %d: write to handle %d, %d bytes", i, h, p->write.len);
        }
        break;
    }
#if HOGP_CLIP
    case ESP_GATTS_SEND_SERVICE_CHANGE_EVT:
        ESP_LOGI(TAG, "service changed indication: status 0x%x", p->service_change.status);
        break;
#endif
    case ESP_GATTS_MTU_EVT: {
        ESP_LOGI(TAG, "conn %d: MTU %d", p->mtu.conn_id, p->mtu.mtu);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int i = slot_by_conn(p->mtu.conn_id);
        if (i >= 0) s_host[i].mtu = p->mtu.mtu;
        xSemaphoreGive(s_lock);
        break;
    }
    case ESP_GATTS_CONGEST_EVT:
    {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int i = slot_by_conn(p->congest.conn_id);
        if (i >= 0) {
            int64_t now = esp_timer_get_time();
            if (p->congest.congested && !s_host[i].congested) s_host[i].cong_us = now;
            if (!p->congest.congested && s_host[i].congested) {
                uint32_t ms = (uint32_t)((now - s_host[i].cong_us) / 1000);
                if (ms > s_host[i].cong_max_ms) s_host[i].cong_max_ms = ms;
            }
            s_host[i].congested = p->congest.congested;
            if (p->congest.congested) s_host[i].congestions++;
        }
        xSemaphoreGive(s_lock);
    }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ reports */
static bool notify_h(int host, uint16_t handle, const uint8_t *data, uint16_t len);
static void push_drain(int host);
static void raw_drain(int host);
static void notify(int host, int idx, const uint8_t *data, uint16_t len) { notify_h(host, hid_h[idx], data, len); }

static bool notify_h(int host, uint16_t handle, const uint8_t *data, uint16_t len) {
    if (host < 0 || host >= HOGP_HOSTS) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t h = s_host[host];
    xSemaphoreGive(s_lock);
    if (!h.used || !h.enc || s_if == ESP_GATT_IF_NONE) return false;
    esp_err_t err = esp_ble_gatts_send_indicate(s_if, h.conn_id, handle, len, (uint8_t *)data, false);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_host[host].used && s_host[host].conn_id == h.conn_id) {
        if (err == ESP_OK) s_host[host].sent++;
        else s_host[host].failed++;
#if HOGP_CLIP
        if (err == ESP_OK && handle != clip_h[C_VAL]) s_host[host].input_us = esp_timer_get_time();
#endif
    }
    xSemaphoreGive(s_lock);
    return err == ESP_OK;
}

void hogp_signal(const sig_sum_t *s) {
#if HOGP_CLIP
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < HOGP_HOSTS; i++) {
        sig_packet(s_sig_pkt[i], i, s);
        s_sig_due[i] = true;
    }
    xSemaphoreGive(s_lock);
#else
    (void)s;  // one chip: no clipboard channel to send it on
#endif
}

bool pclink_status_seen(void) { return true; }

bool hogp_ready(int host) {
    if (host < 0 || host >= HOGP_HOSTS) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool r = s_host[host].used && s_host[host].enc;
    xSemaphoreGive(s_lock);
    return r;
}

void hogp_kbd(int host, uint8_t mods, const uint8_t keys[6]) {
    uint8_t r[8] = {mods, 0, keys[0], keys[1], keys[2], keys[3], keys[4], keys[5]};
    notify(host, H_KBD, r, sizeof(r));
}

// Pointer positions go out one at a time: the next only once the last has left (the link's TX
// queue is empty again). Several queued positions left in one connection event together, so Linux
// drew them at once and then paused (measured: 31 of 43 moves 0-5 ms apart, then 25-100 ms gaps),
// felt as stutter; and a queued position is stale by the time it leaves (lag on the Mac).
// Free places in the stack's send queue for this link; h->q_max = the most seen lately = nothing waiting.
static uint8_t queue_free(host_t *h) {
    // The links share the controller's buffers: a PC that connects while it is alone sees more free
    // ones than it ever will again once the other PC joins. Keeping that first peak as "empty" starved
    // it for good (seen: Linux connected first, then no pointer reports). So the peak is the most seen
    // in the last second.
    uint8_t n = (uint8_t)esp_ble_get_cur_sendable_packets_num(h->conn_id);
    int64_t now = esp_timer_get_time();
    if (n > h->q_win) h->q_win = n;
    if (now - h->q_win_start > 1000000) {
        h->q_max = h->q_win;
        h->q_win = n;
        h->q_win_start = now;
    }
    if (n > h->q_max) h->q_max = n;
    return n;
}
static bool queue_empty(host_t *h) { return queue_free(h) >= h->q_max; }

// Room for one more pointer report: at most one report already waiting in the stack's queue. Pointer
// moves never fill it. Once full ("congested"), Bluedroid drops every ATT packet for the link, also
// its answers to the PC's requests, and the PC ends the link 30 s later (ATT timeout; seen on the Mac:
// reason 0x13 exactly 30 s after "ATT fixed channel already congested, drop PDU"). A long queue is
// also lag: each report waits behind the ones before it. Keys, clicks and scrolls are not held back.
// Called under s_lock.
static bool move_room(host_t *h) {
    if (h->congested || queue_free(h) + 1 < h->q_max) {
        h->held++;
        return false;
    }
    return true;
}

// Absolute reports carry the whole state, so a newer one replaces an unsent one. When the host's
// TX queue is full (two PCs share the radio, so connection events get skipped) the newest plain
// move waits in abs_rep and abs_task sends it once there is room. Button changes, wheel and pan are
// never merged: a click inside the wait would be lost.
static bool abs_plain(const uint8_t *r, uint8_t buttons) { return r[0] == buttons && !r[5] && !r[6]; }

// Is this PC's relative pointer smoothed? Called under s_lock.
static bool smoothed(const host_t *h) { return s_smooth_ms > 0 && !h->raw; }

static void rel_reset(host_t *h, bool absolute) {
    uint32_t starved = h->trk.starved, bridged = h->trk.bridged;  // counters run on (slow_check)
    ptr_track_reset(&h->trk, absolute);
    h->trk.starved = starved;
    h->trk.bridged = bridged;
    h->rel_x = h->rel_y = h->rel_sent_x = h->rel_sent_y = 0;
    h->rel_gen++;
}

// The pointer moved on to `host`: the other PC's timeline ends where the hand last was, with no bridge
// or taking back arriving there later. Called under s_lock.
static int s_ptr_host = -1;
static void ptr_host(int host, int64_t now) {
    if (host == s_ptr_host) return;
    s_ptr_host = host;
    for (int j = 0; j < HOGP_HOSTS; j++)
        if (j != host) ptr_track_settle(&s_host[j].trk, now);
}

// Relative: the next step from what has gone out towards the smoothed sum (at most
// +-32767 per axis, the rest next time). Counted as sent only once the stack takes it (pace_cb).
static bool rel_smooth_out(host_t *h, int64_t now, uint8_t r[REL_LEN]) {
    if (!h->used || !h->enc || !h->rel_mode || h->push_left) return false;  // the entry push goes first
    // Nothing of ours may still be waiting: a move queued behind a waiting one leaves in the same
    // connection event, and the PC gets the two ~0 ms apart. Linux's acceleration reads such a pair
    // as a speed spike and throws the second move far (bench 2026-12-17: 21 % of moves came in pairs
    // after skipped events, felt "low res"). Held instead, the movement goes out in the next report,
    // one bigger move after the gap: the right speed.
    if (h->congested || !queue_empty(h)) {
        h->held++;
        return false;
    }
    int32_t x = h->rel_sent_x, y = h->rel_sent_y;
    ptr_track_out(&h->trk, now, (int64_t)s_smooth_ms * 1000, &x, &y);
    int32_t sx = h->rel_sent_x, sy = h->rel_sent_y;
    int16_t dx = ptr_track_rel_step(x, &sx), dy = ptr_track_rel_step(y, &sy);
    if (!dx && !dy) {
        // Settled and still: bring the sums back to 0 now and then, long before they could overflow.
        if (now - h->trk.raw_last > 1000000 && (abs(h->rel_x) > (1 << 24) || abs(h->rel_y) > (1 << 24) ||
                                                abs(h->rel_sent_x) > (1 << 24) || abs(h->rel_sent_y) > (1 << 24)))
            rel_reset(h, false);
        return false;
    }
    rel_fill(r, h->buttons, dx, dy, 0, 0);
    return true;
}

void hogp_smooth(int ms) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_smooth_ms = ms < 0 ? 0 : ms > 60 ? 60 : ms;
    for (int i = 0; i < HOGP_HOSTS; i++)
        if (s_host[i].rel_mode) rel_reset(&s_host[i], false);
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "smoothing %d ms%s", s_smooth_ms, s_smooth_ms ? "" : " (off)");
}

// "Smooth pointer" in the helper's menu on PC `host`. Sent on every connect: the same again does nothing.
static void host_smooth(int host, bool on) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t *h = &s_host[host];
    bool change = h->used && h->raw == on;
    if (change) {
        h->raw = !on;
        if (h->rel_mode) rel_reset(h, false);
    }
    xSemaphoreGive(s_lock);
    if (change) ESP_LOGI(TAG, "host %d: pointer smoothing %s", host, on ? "on" : "off");
}

void hogp_abs(int host, uint8_t buttons, uint16_t x, uint16_t y, int8_t wheel, int8_t pan) {
    uint8_t r[7] = {buttons, (uint8_t)x, (uint8_t)(x >> 8), (uint8_t)y, (uint8_t)(y >> 8), (uint8_t)wheel, (uint8_t)pan};
    if (host < 0 || host >= HOGP_HOSTS) return;
    int64_t now = esp_timer_get_time();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t *h = &s_host[host];
    bool ok = h->used && h->enc;
    if (ok) {
        ptr_host(host, now);
        if (h->rel_mode) {  // the pointer was relative until now: its timeline ends here
            h->rel_mode = false;
            rel_reset(h, true);
        }
        h->push_ok = true;  // entering a relative PC: the pushes after this placement are the entry push
        h->push_left = 0;   // a new entry: what was left of the last push is not wanted any more
        h->push_t0 = 0;
        h->buttons = buttons;
    }
    bool room = ok && !h->congested && queue_empty(h);
    bool plain = !wheel && !pan && (!h->abs_pending || abs_plain(h->abs_rep, buttons));
    if (ok && plain && (!room || h->abs_pending)) {
        if (h->abs_pending) h->merged++;
        memcpy(h->abs_rep, r, sizeof(r));
        h->abs_pending = true;
        xSemaphoreGive(s_lock);
        return;
    }
    uint8_t old[7];
    bool flush = h->abs_pending;
    if (flush) memcpy(old, h->abs_rep, sizeof(old));
    h->abs_pending = false;
    xSemaphoreGive(s_lock);
    if (flush) notify_h(host, abs_h[A_IN], old, sizeof(old));
    notify_h(host, abs_h[A_IN], r, sizeof(r));
}

// Bluedroid marks advertising disabled when *any* LE link completes (l2cble_conn_comp), also the links
// we open as central to a BLE mouse/keyboard, and may then stop the controller's advertising without
// an ADV_STOP event. Seen: s_adv_on still true, the laptop hearing 1 advert in 6 s, the Mac unable to
// reconnect. So while a PC slot is free, start advertising again every 3 s.
static void adv_kick(void) {
#if HOGP_AB
    if (s_ab_ready < HOGP_HOSTS) return;
    for (int i = 0; i < HOGP_HOSTS; i++)
        if (!s_host[i].used) ab_start(i);
#else
    if (s_adv_ready && free_slots() > 0) esp_ble_gap_start_advertising(&adv_params);
#endif
}

// Bluedroid internal (stack/btm/btm_acl.c): the version the PC's controller sent at connection.
extern uint8_t BTM_ReadRemoteVersion(uint8_t *bda, uint8_t *lmp_version, uint16_t *manufacturer, uint16_t *lmp_sub);

// 4 s after a PC connects. (1) Log its controller's maker (Bluetooth company ID), to learn which OS
// each kind of PC shows, for guessing the profile later. (2) Our first ask, 7.5-11.25 ms, is outside
// Apple's rules (HID may go down to 11.25 ms), so a Mac refuses it and stays at 15 ms; ask once more
// within them, 11.25-15 ms. The owner's Mac answers with 15 ms, and it also stayed at 15 ms when asked
// for exactly 11.25 (tried 2026-12-28). Linux and Windows took the first ask and are left alone.
static void host_check(int i) {
    esp_bd_addr_t bda;
    uint16_t interval;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t *h = &s_host[i];
    int64_t age = esp_timer_get_time() - h->conn_us;
    // Not encrypted 2 s after connecting: a new PC, or one that lost its key. Ask (Security Request).
    // Not on a slot that may not pair now: a pairing we asked for skips hogp_sec_req (Bluedroid
    // raises no SEC_REQ_EVT for it), so asking would let any PC in. A bonded PC may be asked.
    bool ask = h->used && !h->enc && !h->asked_enc && age > 2000000;
    bool may_pair = h->fresh;
    if (ask) {
        h->asked_enc = true;
        memcpy(bda, h->bda, 6);
    }
    xSemaphoreGive(s_lock);
    if (ask && !may_pair && !pair_window_open() && !bonded(bda)) {
        ESP_LOGI(TAG, "host %d: not encrypted after 2 s, and not a PC this slot knows: not asking (pairing closed)", i);
        ask = false;
    }
    if (ask) {
        ESP_LOGI(TAG, "host %d: not encrypted after 2 s, asking for it", i);
        esp_ble_set_encryption(bda, ESP_BLE_SEC_ENCRYPT);
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool due = h->used && h->enc && !h->checked && age > 4000000;
    if (due) {
        h->checked = true;
        memcpy(bda, h->bda, 6);
        interval = h->interval;
    }
    xSemaphoreGive(s_lock);
    if (!due) return;
    uint8_t ver = 0;
    uint16_t maker = 0, sub = 0;
    uint8_t st = BTM_ReadRemoteVersion(bda, &ver, &maker, &sub);
    ESP_LOGI(TAG, "host %d: controller company 0x%04x, LL version %d, sub 0x%04x (%d)", i, maker, ver, sub, st);
    if (interval > 9) {
        esp_ble_conn_update_params_t cp = {.min_int = 9, .max_int = 12, .latency = 0, .timeout = 400};
        memcpy(cp.bda, bda, 6);
        esp_ble_gap_update_conn_params(&cp);
        ESP_LOGI(TAG, "host %d: still at %.2f ms, asking for 11.25-15 ms (Apple's HID range)", i, interval * 1.25f);
    }
}

static esp_timer_handle_t s_pace_tmr[HOGP_HOSTS];
static uint16_t s_pace_itv[HOGP_HOSTS];

static void pace_cb(void *arg) {
    int i = (int)(intptr_t)arg;
    uint8_t r[7];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t *h = &s_host[i];
    if (h->abs_pending && (!h->used || !h->enc)) h->abs_pending = false;
    int64_t now = esp_timer_get_time();
    bool rel = h->rel_mode;
    uint32_t gen = h->rel_gen;
    bool send = smoothed(h) && rel && rel_smooth_out(h, now, r);
    xSemaphoreGive(s_lock);
    if (!send) return;
    if (!notify_h(i, hid_h[H_REL], r, REL_LEN)) return;  // refused: the same move goes out next time
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (h->rel_mode && h->rel_gen == gen) {
        h->rel_sent_x += rel_dx(r);
        h->rel_sent_y += rel_dy(r);
    }
    xSemaphoreGive(s_lock);
}

// Keep each PC's pacing timer running at its link interval (restarted when the interval changes).
static void pace_update(void) {
    for (int i = 0; i < HOGP_HOSTS; i++) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        uint16_t itv = s_host[i].used && s_host[i].enc ? s_host[i].interval : 0;
        xSemaphoreGive(s_lock);
        if (itv == s_pace_itv[i]) continue;
        if (!s_pace_tmr[i]) {
            esp_timer_create_args_t a = {.callback = pace_cb, .arg = (void *)(intptr_t)i, .name = "pace"};
            if (esp_timer_create(&a, &s_pace_tmr[i]) != ESP_OK) continue;
        }
        esp_timer_stop(s_pace_tmr[i]);
        if (itv) esp_timer_start_periodic(s_pace_tmr[i], (uint64_t)itv * 1250);
        s_pace_itv[i] = itv;
    }
}

/* Once a second: one "slow:" line per PC whose link had trouble since the last check (backed up,
   sends refused, smoothing ran dry). Quiet otherwise, so the log shows when, and on which link,
   a slow moment happened. */
static void slow_check(int i) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t *h = &s_host[i];
    if (!h->used) {
        xSemaphoreGive(s_lock);
        return;
    }
    int64_t now = esp_timer_get_time();
    uint32_t cong_max = h->cong_max_ms;
    if (h->congested) {  // still backed up: count it so far
        uint32_t ms = (uint32_t)((now - h->cong_us) / 1000);
        if (ms > cong_max) cong_max = ms;
    }
    uint32_t sent = h->sent - h->l_sent, failed = h->failed - h->l_failed;
    uint32_t cong = h->congestions - h->l_cong, starved = h->trk.starved - h->l_starved;
    bool still = h->congested;
    uint32_t held = h->held - h->l_held;
    h->l_held = h->held;
    h->l_sent = h->sent;
    h->l_failed = h->failed;
    h->l_cong = h->congestions;
    h->l_starved = h->trk.starved;
    h->cong_max_ms = 0;
    xSemaphoreGive(s_lock);
    if (!failed && !cong && !starved && !still && !held) return;
    ESP_LOGW(TAG, "slow: PC %d link backed up %lu time(s), longest %lu ms%s; %lu of %lu sends refused; smoothing ran dry %lu; "
             "%lu held for room",
             i + 1, (unsigned long)cong, (unsigned long)cong_max, still ? " (still)" : "", (unsigned long)failed,
             (unsigned long)(sent + failed), (unsigned long)starved, (unsigned long)held);
}

#if HOGP_CLIP
/* The next clipboard packet for PC i, only when its link has nothing else to send: not congested,
   send queue empty, no absolute position, entry push or smoothed relative move waiting, and no key,
   click or move report for CLIP_HOLD_US (so the next one never finds a clipboard packet ahead of it
   in the queue). Keys, clicks and moves always go first. A refused packet goes out again next time. */
#define CLIP_HOLD_US 50000
// The Service Changed indication owner_secured planned for PC i, once its time has come.
static void db_tell(int i) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool due = s_host[i].tell_at && esp_timer_get_time() >= s_host[i].tell_at && s_host[i].used && s_host[i].enc;
    if (due || !s_host[i].used) s_host[i].tell_at = 0;
    esp_bd_addr_t bda;
    memcpy(bda, s_host[i].bda, 6);
    xSemaphoreGive(s_lock);
    if (!due) return;
    esp_err_t e = s_if == ESP_GATT_IF_NONE ? ESP_FAIL : esp_ble_gatts_send_service_change_indication(s_if, bda);
    ESP_LOGI(TAG, "host %d: told the PC its saved attribute table is out of date (%s)", i, esp_err_to_name(e));
    if (e == ESP_OK) db_mark(i);
}

// Room for something that can wait (under s_lock). Ask only with a packet due: queue_free feeds the pointer pacing.
static bool link_idle(host_t *h) {
    return h->used && h->enc && !h->congested &&
           esp_timer_get_time() - h->input_us > CLIP_HOLD_US && !h->abs_pending && h->push_left == 0 &&
           !(h->rel_mode && (smoothed(h) ? ptr_track_due(&h->trk, h->rel_x, h->rel_y, h->rel_sent_x, h->rel_sent_y)
                                         : h->rel_x != h->rel_sent_x || h->rel_y != h->rel_sent_y)) &&
           queue_empty(h);
}

static void signal_pump(int i) {
    uint8_t p[SIG_PACKET];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool go = s_sig_due[i] && s_clip.s[i].sub && link_idle(&s_host[i]);
    if (go) {
        memcpy(p, s_sig_pkt[i], sizeof(p));
        s_sig_due[i] = false;  // refused: the next one is a minute away
    }
    xSemaphoreGive(s_lock);
    if (go) notify_h(i, clip_h[C_VAL], p, sizeof(p));
}

static void clip_pump(int i) {
    uint8_t buf[64];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t *h = &s_host[i];
    bool idle = s_clip.s[i].tx.active && link_idle(h);
    uint16_t max = h->mtu > 3 ? (uint16_t)(h->mtu - 3) : 20;
    if (max > sizeof(clip_val)) max = sizeof(clip_val);
    uint16_t n = idle ? clip_hub_peek(&s_clip, i, buf, max) : 0;
    xSemaphoreGive(s_lock);
    if (!n || !notify_h(i, clip_h[C_VAL], buf, n)) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool done = clip_hub_sent(&s_clip, i, max, buf, n);
    uint8_t id = s_clip.s[i].tx.id;
    uint16_t len = s_clip.len;
    xSemaphoreGive(s_lock);
    if (done) ESP_LOGI(TAG, "clip to PC %d: id %u, %u bytes", i + 1, id, len);
}
#endif

static void abs_task(void *arg) {
    int kick = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(2) ? pdMS_TO_TICKS(2) : 1);  // 2 ms at 1 kHz tick; never 0 (busy loop)
        pace_update();
        if (++kick >= 1500) {
            kick = 0;
            adv_kick();
        }
        if (kick % 250 == 0)
            for (int i = 0; i < HOGP_HOSTS; i++) host_check(i);
        if (kick % 500 == 0)
            for (int i = 0; i < HOGP_HOSTS; i++) slow_check(i);
        for (int i = 0; i < HOGP_HOSTS; i++) {
            uint8_t r[7];
            bool send = false;
            xSemaphoreTake(s_lock, portMAX_DELAY);
            host_t *h = &s_host[i];
            if (h->abs_pending && (!h->used || !h->enc)) h->abs_pending = false;
            if (h->abs_pending && !h->congested && queue_empty(h)) {
                memcpy(r, h->abs_rep, sizeof(r));
                h->abs_pending = false;
                send = true;
            }
            xSemaphoreGive(s_lock);
            if (send) notify_h(i, abs_h[A_IN], r, sizeof(r));
            push_drain(i);
            raw_drain(i);
#if HOGP_CLIP
            db_tell(i);
            clip_pump(i);
            signal_pump(i);
#endif
        }
    }
}

// Send the entry pushes still waiting, while the link has room (from hogp_rel and every 2 ms), for at
// most PUSH_MS after the first. The hand's moves wait behind the push: all 40 pushes took ~0.4 s on the
// Mac's 15 ms link (~1.5 reports per link event), felt as the cursor freezing after each crossing.
// Before the pushes waited for room, the stack's full queue dropped most of them, so in practice
// about this much went out, and crossing worked.
#define PUSH_MS 100
static void push_drain(int host) {
    for (;;) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        host_t *h = &s_host[host];
        if (h->push_left && (!h->used || !h->enc || esp_timer_get_time() - h->push_t0 > PUSH_MS * 1000))
            h->push_left = 0;
        int8_t d = h->push_left > 0 ? 127 : -127;
        bool go = h->push_left && move_room(h);
        xSemaphoreGive(s_lock);
        if (!go) return;
        uint8_t r[REL_LEN];
        rel_fill(r, 0, d, 0, 0, 0);
        if (!notify_h(host, hid_h[H_REL], r, sizeof(r))) return;  // refused: tried again in 2 ms
        xSemaphoreTake(s_lock, portMAX_DELAY);
        if (h->push_left) h->push_left += d > 0 ? -1 : 1;
        xSemaphoreGive(s_lock);
    }
}

// Smoothing off: send the relative moves waiting, while the link has room (from hogp_rel and every
// 2 ms), after the entry push. What doesn't fit yet stays in the sums and goes out as one bigger move.
static void raw_drain(int host) {
    for (;;) {
        uint8_t r[REL_LEN];
        int16_t dx = 0, dy = 0;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        host_t *h = &s_host[host];
        bool go = h->used && h->enc && h->rel_mode && !smoothed(h) && !h->push_left &&
                  (h->rel_x != h->rel_sent_x || h->rel_y != h->rel_sent_y) &&
                  !h->congested && queue_free(h) + 1 >= h->q_max &&  // move_room, not counted: waiting is normal here
                  ptr_raw_take(&h->rel_x, &h->rel_y, &h->rel_sent_x, &h->rel_sent_y, &dx, &dy);
        uint32_t gen = h->rel_gen;
        if (go) rel_fill(r, h->buttons, dx, dy, 0, 0);
        xSemaphoreGive(s_lock);
        if (!go) return;
        if (notify_h(host, hid_h[H_REL], r, sizeof(r))) continue;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        if (h->rel_mode && h->rel_gen == gen) {  // refused: put back, tried again in 2 ms
            h->rel_sent_x -= dx;
            h->rel_sent_y -= dy;
        }
        xSemaphoreGive(s_lock);
        return;
    }
}

void hogp_rel(int host, uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel, int8_t pan) {
    if (host < 0 || host >= HOGP_HOSTS) return;
    uint8_t r[REL_LEN];
    rel_fill(r, buttons, dx, dy, wheel, pan);
    int64_t now = esp_timer_get_time();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t *h = &s_host[host];
    bool direct = true;
    if (!h->used || !h->enc) {
        direct = false;
    } else if (!dx && !dy) {
        // Clicks, wheel, pan, a release: out at once, where the pointer is on screen. With an absolute
        // pointer (relative wheel only) this leaves the pointer's state alone.
        if (h->rel_mode) h->buttons = buttons;
    } else if (h->push_ok && !buttons && !dy && !wheel && !pan && (dx == 127 || dx == -127)) {
        // Entering this PC: after placing the cursor, km_glue pushes it hard against the entry edge, 40
        // pushes at once. Not smoothed (that would take 40 link events and swallow the hand's moves):
        // they go out as fast as the link takes them (push_drain), the hand's moves after them.
        direct = false;
        if (!h->push_left && !h->push_t0) h->push_t0 = now;
        if (h->push_left > -1000 && h->push_left < 1000) h->push_left += dx > 0 ? 1 : -1;
    } else {
        direct = false;
        h->push_ok = false;
        ptr_host(host, now);
        if (!h->rel_mode) {  // the pointer was absolute until now: start a fresh timeline
            rel_reset(h, false);
            h->rel_mode = true;
        }
        h->rel_x += dx;
        h->rel_y += dy;
        if (smoothed(h)) ptr_track_in(&h->trk, now, h->rel_x, h->rel_y);
        bool now_out = buttons != h->buttons || wheel || pan;  // a click or scroll with a move: at once
        h->buttons = buttons;
        if (now_out) {
            rel_fill(r, buttons, 0, 0, wheel, pan);
            direct = true;
        }
    }
    int16_t mx, my;  // smoothing off: a click or scroll takes the moves still waiting along, so it lands where the hand is
    if (direct && h->rel_mode && !smoothed(h) && !h->push_left &&
        ptr_raw_take(&h->rel_x, &h->rel_y, &h->rel_sent_x, &h->rel_sent_y, &mx, &my))
        rel_fill(r, buttons, mx, my, wheel, pan);
    xSemaphoreGive(s_lock);
    if (direct) notify(host, H_REL, r, sizeof(r));
    push_drain(host);
    raw_drain(host);
}

void hogp_consumer(int host, uint16_t usage) {
    uint8_t r[2] = {(uint8_t)usage, (uint8_t)(usage >> 8)};
    notify(host, H_CON, r, sizeof(r));
}

void hogp_status(void) {
    char a[18];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    host_t copy[HOGP_HOSTS];
    memcpy(copy, s_host, sizeof(copy));
    bool adv = s_adv_on;
    xSemaphoreGive(s_lock);
#if HOGP_AB
    for (int i = 0; i < HOGP_HOSTS; i++) {
        esp_bd_addr_t ra;
        ab_addr(i, ra);
        printf("\"%s\" (PC %d): address %s, advertising %s\n", AB_NAME[i], i + 1, bda_str(ra, a), s_ab_on[i] ? "on" : "off");
    }
    (void)adv;
#else
    printf("own address %s, advertising %s\n", bda_str(esp_bt_dev_get_address(), a), adv ? "on" : "off");
#endif
    for (int i = 0; i < HOGP_HOSTS; i++) {
        if (!copy[i].used) {
            printf("  host %d: -\n", i);
            continue;
        }
        printf("  host %d: %s conn %d %s, interval %.2f ms, sent %lu, failed %lu, merged %lu, congested %lu\n", i,
               bda_str(copy[i].bda, a), copy[i].conn_id, copy[i].enc ? "encrypted" : "NOT encrypted",
               copy[i].interval * 1.25f, (unsigned long)copy[i].sent, (unsigned long)copy[i].failed,
               (unsigned long)copy[i].merged, (unsigned long)copy[i].congestions);
        if (!copy[i].rel_mode) printf("    absolute pointer: not smoothed; TX free %d of %d\n",
                                     esp_ble_get_cur_sendable_packets_num(copy[i].conn_id), copy[i].q_max);
        else if (s_smooth_ms <= 0 || copy[i].raw)
            printf("    relative pointer: smoothing off (%s); TX free %d of %d\n",
                   copy[i].raw ? "the PC's helper" : "D0",
                   esp_ble_get_cur_sendable_packets_num(copy[i].conn_id), copy[i].q_max);
        else printf("    smoothing %d ms (relative): ran dry %lu times while moving, bridged %lu, mouse gap %.1f ms, TX free %d of %d\n",
               s_smooth_ms, (unsigned long)copy[i].trk.starved,
               (unsigned long)copy[i].trk.bridged, copy[i].trk.gap_est / 1000.0f,
               esp_ble_get_cur_sendable_packets_num(copy[i].conn_id), copy[i].q_max);
    }
    int n = esp_ble_get_bond_device_num();
    printf("  %d BLE bonds (%s)\n", n, BONDS_WHAT);
    int64_t left = s_pair_until - esp_timer_get_time();
    printf("  new PCs: %s\n", pair_window_open() ? "may pair on any PC slot that isn't connected" : "only on a PC slot that never had a PC (Right Ctrl + P opens the others for 2 min)");
    if (pair_window_open()) printf("    pairing window: %lld s left\n", (long long)(left / 1000000));
#if HOGP_CLIP
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint32_t gen = s_clip.gen;
    int from = s_clip.from;
    uint16_t clen = s_clip.len;
    int64_t age = esp_timer_get_time() - s_clip.at_us;
    const char *st[HOGP_HOSTS];
    for (int i = 0; i < HOGP_HOSTS; i++) st[i] = s_clip.s[i].tx.active ? "sending" : s_clip.s[i].sub ? "subscribed" : "-";
    xSemaphoreGive(s_lock);
    if (gen) printf("  clipboard: latest from PC %d, %u bytes, %lld s ago; PC 1 %s, PC 2 %s; free heap %lu\n", from + 1,
                    clen, (long long)(age / 1000000), st[0], st[1], (unsigned long)esp_get_free_heap_size());
    else printf("  clipboard: latest none; PC 1 %s, PC 2 %s; free heap %lu\n", st[0], st[1],
                (unsigned long)esp_get_free_heap_size());
    if (s_typing) {
        xSemaphoreTake(s_type_lock, portMAX_DELAY);
        int tpc = s_type.pc;
        uint16_t typed = s_type.typed;
        xSemaphoreGive(s_type_lock);
        printf("  typing: PC %d, %u typed\n", tpc + 1, typed);
    }
#endif
}

static int bond_list(esp_ble_bond_dev_t **out) {
    int n = esp_ble_get_bond_device_num();
    *out = NULL;
    if (n <= 0) return 0;
    *out = calloc(n, sizeof(**out));
    if (!*out) return 0;
    esp_ble_get_bond_device_list(&n, *out);
    return n;
}

void hogp_list_bonds(void) {
    char a[18];
    esp_ble_bond_dev_t *l;
    int n = bond_list(&l);
    printf("%d BLE bonds (%s):\n", n, BONDS_WHAT);
    for (int i = 0; i < n; i++) {
        bool irk = false;
        for (int k = 0; k < 16; k++) irk |= l[i].bond_key.pid_key.irk[k] != 0;
        char b[18];
        printf("  %d: %s  identity %s, IRK %s\n", i, bda_str(l[i].bd_addr, a),
               bda_str(l[i].bond_key.pid_key.static_addr, b), irk ? "yes" : "none");
    }
    free(l);
}

void hogp_forget(int idx) {
    char a[18];
    esp_ble_bond_dev_t *l;
    int n = bond_list(&l);
    if (idx >= 0 && idx < n) {
        esp_ble_remove_bond_device(l[idx].bd_addr);
        owner_clear(l[idx].bd_addr);
        printf("forgot %s\n", bda_str(l[idx].bd_addr, a));
    } else {
        printf("no bond %d\n", idx);
    }
    free(l);
}

void hogp_forget_all(void) {  // the two PCs only; BLE keyboards/mice share the bond list
    int n = 0;
    for (int i = 0; i < HOGP_HOSTS; i++) {
        if (addr_zero(s_owner[i])) continue;
        esp_ble_remove_bond_device(s_owner[i]);
        n++;
    }
    memset(s_owner, 0, sizeof(s_owner));
    owners_save();
    printf("forgot %d PC(s)\n", n);
}

/* ------------------------------------------------------------------ init */
void hogp_set_setup_cb(hogp_setup_cb_t cb) { s_setup_cb = cb; }
void hogp_resend_os(void) {}  // one chip: no OS detection (yet)

// Bench aid: a made-up clipboard text of kb KB (0 = 100 bytes) as if copied on PC `pc`.
// ---------------------------------------------------------------- Right Ctrl + V: type the shared text
#if HOGP_CLIP
// s_type_lock is held around "still typing? then send this report", and the PC reports from the ESP32
// take it before they go out (hogp_clip_type_input). So once a key of the user's stops typing, not
// one more typed report reaches the PC, not even a key-up: the user's report has replaced the
// keyboard state. Order: s_type_lock, then s_lock (hogp_kbd takes s_lock itself).

#define TYPE_WAIT_MS 3000  // the hotkey's keys must be let go within this

// One report, only while still typing. False: stopped.
static bool type_report(int pc, uint8_t mods, uint8_t code) {
    uint8_t k[6] = {code};
    xSemaphoreTake(s_type_lock, portMAX_DELAY);
    bool on = s_type.phase == CT_TYPING;
    if (on) hogp_kbd(pc, mods, k);
    xSemaphoreGive(s_type_lock);
    return on;
}

// Pressed like a person, as km_glue.c's tap(): modifier, key, key up, modifier up.
static bool type_tap(int pc, uint8_t mods, uint8_t code) {
    if (mods) {
        if (!type_report(pc, mods, 0)) return false;
        vTaskDelay(pdMS_TO_TICKS(30));
    }
    if (!type_report(pc, mods, code)) return false;
    vTaskDelay(pdMS_TO_TICKS(20));
    if (!type_report(pc, mods, 0)) return false;
    vTaskDelay(pdMS_TO_TICKS(mods ? 30 : 15));
    if (mods) {
        if (!type_report(pc, 0, 0)) return false;
        vTaskDelay(pdMS_TO_TICKS(30));
    }
    return true;
}

static void type_task(void *arg) {
    (void)arg;
    int pc = s_type.pc;
    const char *why = "done";
    for (int waited = 0;; waited += 20) {
        xSemaphoreTake(s_type_lock, portMAX_DELAY);
        ct_phase_t ph = s_type.phase;
        if (ph == CT_WAIT_RELEASE && waited >= TYPE_WAIT_MS) {
            s_type.phase = CT_IDLE;
            s_type.why = CT_STOP_HELD;
            ph = CT_IDLE;
        }
        xSemaphoreGive(s_type_lock);
        if (ph != CT_WAIT_RELEASE) break;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    for (;;) {
        uint8_t mods = 0, code = 0;
        xSemaphoreTake(s_type_lock, portMAX_DELAY);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        bool link = s_host[pc].used && s_host[pc].enc;
        ct_step_t st = link ? clip_type_next(&s_type, s_clip.text, s_clip.len, s_clip.gen, &mods, &code) : CT_STOPPED;
        xSemaphoreGive(s_lock);
        if (!link && s_type.phase != CT_IDLE) {
            s_type.phase = CT_IDLE;
            why = "the PC's link went down";
        }
        xSemaphoreGive(s_type_lock);
        if (st != CT_KEY) break;
        if (!type_tap(pc, mods, code)) break;
    }
    xSemaphoreTake(s_type_lock, portMAX_DELAY);
    if (clip_type_release_due(&s_type)) {  // nothing typed left held, even if a key-up was lost
        static const uint8_t none[6];
        hogp_kbd(pc, 0, none);
    }
    switch (s_type.why) {
    case CT_STOP_KEY: why = "stopped by a key or click"; break;
    case CT_STOP_SWITCH: why = "switched PC"; break;
    case CT_STOP_NEW_TEXT: why = "a new text came"; break;
    case CT_STOP_HELD: why = "keys still held"; break;
    default: break;
    }
    uint16_t typed = s_type.typed, skipped = s_type.skipped;
    s_type.phase = CT_IDLE;
    xSemaphoreGive(s_type_lock);
    ESP_LOGI(TAG, "PC %d: typed %u, skipped %u (%s)", pc + 1, typed, skipped, why);
    s_typing = false;
    vTaskDelete(NULL);
}
#endif

void hogp_clip_type(int pc, uint8_t layout, bool mac) {
#if HOGP_CLIP
    if (pc < 0 || pc >= HOGP_HOSTS) return;
    if (s_typing) {
        ESP_LOGI(TAG, "PC %d: already typing", pc + 1);
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint32_t gen = s_clip.gen;
    uint16_t len = s_clip.len;
    xSemaphoreGive(s_lock);
    if (!gen) {
        ESP_LOGI(TAG, "PC %d: no shared text to type", pc + 1);
        return;
    }
    xSemaphoreTake(s_type_lock, portMAX_DELAY);
    clip_type_begin(&s_type, pc, layout, mac, gen);
    xSemaphoreGive(s_type_lock);
    s_typing = true;
    ESP_LOGI(TAG, "PC %d: typing the shared text (%u bytes, %s%s)", pc + 1, len,
             layout ? "German" : "US", mac ? ", Mac" : "");
    if (xTaskCreate(type_task, "cliptype", 3072, NULL, 4, NULL) != pdPASS) {
        ESP_LOGW(TAG, "couldn't start typing");
        s_typing = false;
    }
#else
    (void)layout;
    (void)mac;
    ESP_LOGI(TAG, "PC %d: no shared text in this build", pc + 1);
#endif
}

void hogp_clip_type_input(int pc, uint8_t rid, const uint8_t *d, uint8_t n) {
#if HOGP_CLIP
    if (!s_typing) return;
    xSemaphoreTake(s_type_lock, portMAX_DELAY);
    clip_type_input(&s_type, pc, rid, d, n);
    xSemaphoreGive(s_type_lock);
#else
    (void)pc;
    (void)rid;
    (void)d;
    (void)n;
#endif
}

void hogp_clip_test(int pc, int kb) {
#if HOGP_CLIP
    if (pc < 0 || pc >= HOGP_HOSTS) return;
    uint16_t want = kb <= 0 ? 100 : kb >= 16 ? CLIP_MAX : (uint16_t)(kb * 1024);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    // made in that PC's receive buffer (no extra 16 KB); a text it was sending right now is dropped
    clip_rx_reset(&s_clip.s[pc].rx);
    uint16_t n = clip_test_text(s_clip.s[pc].rxbuf, want);
    clip_hub_put(&s_clip, pc, s_clip.s[pc].rxbuf, n, esp_timer_get_time());
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "clip test: %u bytes as if from PC %d", n, pc + 1);
#else
    (void)pc;
    (void)kb;
#endif
}

esp_err_t hogp_init(hogp_leds_cb_t leds_cb) {
    s_leds_cb = leds_cb;
    s_lock = xSemaphoreCreateMutex();
#if HOGP_CLIP
    s_type_lock = xSemaphoreCreateMutex();
#endif
#if HOGP_CLIP
    clip_hub_init(&s_clip);
#endif
    owners_load();
    xTaskCreate(abs_task, "hogp_abs", 2560, NULL, 6, NULL);

    // Just Works, LE Secure Connections, bonding; distribute encryption + identity keys both ways
    esp_ble_auth_req_t auth = ESP_LE_AUTH_REQ_SC_BOND;
    esp_ble_io_cap_t iocap = ESP_IO_CAP_NONE;
    uint8_t key_size = 16, keys = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth, 1);
    esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &iocap, 1);
    esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, 1);
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &keys, 1);
#if HOGP_AB
    uint8_t rsp_keys = ESP_BLE_ENC_KEY_MASK;  // no identity: the PC keeps each set's own address
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rsp_keys, 1);
#else
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &keys, 1);
#endif

    esp_err_t err = esp_ble_gatts_register_callback(gatts_cb);
    if (err == ESP_OK) err = esp_ble_gatts_app_register(0);
    if (err == ESP_OK) esp_ble_gatt_set_local_mtu(64);
    return err;
}
