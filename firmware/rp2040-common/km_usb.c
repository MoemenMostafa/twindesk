#include "km_usb.h"

#include <string.h>

#include "pico/unique_id.h"
#include "tusb.h"

#ifndef KM_USB_PRODUCT
// CMake can't pass a string with parentheses as a define, so the PC number comes in on its own.
#ifdef KM_USB_PC
#define KM_STR_(x) #x
#define KM_STR(x) KM_STR_(x)
#define KM_USB_PRODUCT "Edge KM Switch (PC " KM_STR(KM_USB_PC) ")"
#else
#define KM_USB_PRODUCT "Edge KM Switch"
#endif
#endif

// pid.codes test VID/PID: fine for your own devices. Request your own PID before distributing.
#define KM_USB_VID 0x1209
#define KM_USB_PID 0x0001

/* ------------------------------------------------------------------ descriptors */

static uint8_t const desc_kbd[] = {TUD_HID_REPORT_DESC_KEYBOARD()};

static uint8_t const desc_mouse[] = {
    // absolute mouse, report ID 2
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, KM_RID_ABS, 0x09, 0x01, 0xA1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x03, 0x81, 0x01,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x16, 0x00, 0x00, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x02, 0x81, 0x02,
    0x09, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0x05, 0x0C, 0x0A, 0x38, 0x02, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0xC0, 0xC0,
    // relative mouse, report ID 3 (game mode)
    TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(KM_RID_REL)),
    // media keys, report ID 4
    TUD_HID_REPORT_DESC_CONSUMER(HID_REPORT_ID(KM_RID_CONSUMER)),
};

tusb_desc_device_t const desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
#if CFG_TUD_CDC
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
#else
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
#endif
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = KM_USB_VID,
    .idProduct = KM_USB_PID,
    .bcdDevice = 0x0100,
    .iManufacturer = 0x01,
    .iProduct = 0x02,
    .iSerialNumber = 0x03,
    .bNumConfigurations = 0x01,
};

uint8_t const *tud_descriptor_device_cb(void) { return (uint8_t const *)&desc_device; }

enum { ITF_KBD = 0, ITF_MOUSE, ITF_CDC, ITF_CDC_DATA, ITF_TOTAL };
#if CFG_TUD_CDC
#define ITF_COUNT ITF_TOTAL
#define CONFIG_LEN (TUD_CONFIG_DESC_LEN + 2 * TUD_HID_DESC_LEN + TUD_CDC_DESC_LEN)
#else
#define ITF_COUNT 2
#define CONFIG_LEN (TUD_CONFIG_DESC_LEN + 2 * TUD_HID_DESC_LEN)
#endif

static uint8_t const desc_config[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_COUNT, 0, CONFIG_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
    TUD_HID_DESCRIPTOR(ITF_KBD, 4, HID_ITF_PROTOCOL_KEYBOARD, sizeof(desc_kbd), 0x81, CFG_TUD_HID_EP_BUFSIZE, 1),
    TUD_HID_DESCRIPTOR(ITF_MOUSE, 5, HID_ITF_PROTOCOL_NONE, sizeof(desc_mouse), 0x82, CFG_TUD_HID_EP_BUFSIZE, 1),
#if CFG_TUD_CDC
    TUD_CDC_DESCRIPTOR(ITF_CDC, 6, 0x83, 8, 0x04, 0x84, 64),
#endif
};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return desc_config;
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
    return instance == KM_ITF_KBD ? desc_kbd : desc_mouse;
}

static char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
static char const *strings[] = {
    NULL, "Edge KM", KM_USB_PRODUCT, serial, "Keyboard", "Mouse", "ESP32 flashing port",
};

static uint16_t desc_str[33];

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    uint8_t n;
    if (index == 0) {
        desc_str[1] = 0x0409;
        n = 1;
    } else {
        if (index >= sizeof(strings) / sizeof(strings[0])) return NULL;
        if (index == 3 && !serial[0]) pico_get_unique_board_id_string(serial, sizeof(serial));
        const char *str = strings[index];
        n = (uint8_t)strlen(str);
        if (n > 32) n = 32;
        for (uint8_t i = 0; i < n; i++) desc_str[1 + i] = (uint8_t)str[i];
    }
    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
    return desc_str;
}

/* ------------------------------------------------------------------ HID callbacks */

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer,
                               uint16_t reqlen) {
    (void)instance; (void)report_id; (void)report_type; (void)buffer; (void)reqlen;
    return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t const *buffer,
                           uint16_t bufsize) {
    (void)report_id;
    if (instance == KM_ITF_KBD && report_type == HID_REPORT_TYPE_OUTPUT && bufsize >= 1) km_usb_leds_cb(buffer[0] & 0x07);
}

__attribute__((weak)) void km_usb_leds_cb(uint8_t leds) { (void)leds; }

/* ------------------------------------------------------------------ report queue */

#define QLEN 32

typedef struct {
    uint8_t itf, id, len;
    uint8_t data[8];
} qitem_t;

static qitem_t q[QLEN];
static uint8_t q_head, q_tail; // head = next to send

static bool q_empty(void) { return q_head == q_tail; }

void km_usb_queue(uint8_t itf, uint8_t report_id, const uint8_t *data, uint8_t len) {
    if (len > 8) len = 8;
    // Merge consecutive absolute-mouse moves that don't change the buttons. Every item still in
    // the queue is unsent (head only advances once TinyUSB has accepted the report).
    if (!q_empty() && itf == KM_ITF_MOUSE && report_id == KM_RID_ABS) {
        qitem_t *last = &q[(q_tail + QLEN - 1) % QLEN];
        if (last->itf == itf && last->id == report_id && last->data[0] == data[0]) {
            int16_t w = (int8_t)last->data[5] + (int8_t)data[5];
            int16_t p = (int8_t)last->data[6] + (int8_t)data[6];
            memcpy(&last->data[1], &data[1], 4);
            last->data[5] = (uint8_t)(int8_t)(w > 127 ? 127 : (w < -127 ? -127 : w));
            last->data[6] = (uint8_t)(int8_t)(p > 127 ? 127 : (p < -127 ? -127 : p));
            return;
        }
    }
    uint8_t next = (uint8_t)((q_tail + 1) % QLEN);
    if (next == q_head) q_head = (uint8_t)((q_head + 1) % QLEN); // full: drop the oldest
    q[q_tail].itf = itf;
    q[q_tail].id = report_id;
    q[q_tail].len = len;
    memcpy(q[q_tail].data, data, len);
    q_tail = next;
}

void km_usb_task(void) {
    if (q_empty()) return;
    if (tud_suspended()) {
        // a key press or click wakes a sleeping PC
        if (tud_connected()) tud_remote_wakeup();
        return;
    }
    if (!tud_mounted()) { q_head = q_tail; return; }
    qitem_t *it = &q[q_head];
    if (!tud_hid_n_ready(it->itf)) return;
    if (tud_hid_n_report(it->itf, it->id, it->data, it->len)) q_head = (uint8_t)((q_head + 1) % QLEN);
}

void km_usb_init(void) { q_head = q_tail = 0; }

void km_usb_kbd(uint8_t mods, const uint8_t keys[6]) {
    uint8_t r[8] = {mods, 0, keys[0], keys[1], keys[2], keys[3], keys[4], keys[5]};
    km_usb_queue(KM_ITF_KBD, 0, r, 8);
}

void km_usb_abs(uint8_t buttons, uint16_t x, uint16_t y, int8_t wheel, int8_t pan) {
    uint8_t r[7] = {buttons, (uint8_t)x, (uint8_t)(x >> 8), (uint8_t)y, (uint8_t)(y >> 8), (uint8_t)wheel, (uint8_t)pan};
    km_usb_queue(KM_ITF_MOUSE, KM_RID_ABS, r, 7);
}

void km_usb_rel(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel, int8_t pan) {
    uint8_t r[5] = {buttons, (uint8_t)dx, (uint8_t)dy, (uint8_t)wheel, (uint8_t)pan};
    km_usb_queue(KM_ITF_MOUSE, KM_RID_REL, r, 5);
}

void km_usb_consumer(uint16_t usage) {
    uint8_t r[2] = {(uint8_t)usage, (uint8_t)(usage >> 8)};
    km_usb_queue(KM_ITF_MOUSE, KM_RID_CONSUMER, r, 2);
}

void km_usb_release_all(void) {
    static const uint8_t none[6] = {0};
    km_usb_kbd(0, none);
    km_usb_rel(0, 0, 0, 0, 0);
    km_usb_consumer(0);
}
