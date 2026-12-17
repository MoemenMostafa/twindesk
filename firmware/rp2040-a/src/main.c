// Twindesk — RP2040-A
//
//   core 1: PIO-USB host (USB-A ports), ESP32 link, km_core switching logic, link to RP2040-B
//   core 0: native USB device to PC 1, ESP32 flashing bridge (CDC)
//
// The cores talk through two pico queues: reports for PC 1 go core1 -> core0,
// keyboard LEDs that PC 1 sets go core0 -> core1.
//
// Pins, PCB rev A and Pico breadboard (KM_BOARD=pico):
//   GP0/GP1   UART0 TX/RX  <-> ESP32 (PCB: ESP UART0 GPIO3/GPIO1, breadboard: ESP GPIO16/GPIO17)
//   GP2       PAIR button (to GND)       GP3   PC switch button (to GND)
//   GP4/GP5   UART1 TX/RX  <-> RP2040-B through the isolator
//   GP6/GP7   LED PC 1 / LED PC 2 (active high)
//   GP16/GP17 USB-A port 1 D+/D-        GP18/GP19 USB-A port 2 D+/D-
//   GP20      ESP32 EN                   GP21  ESP32 IO0 (boot strap)
//   GP26      USB-A VBUS enable (high = on)  GP27  USB-A overcurrent flag (low = fault)
//
// Waveshare RP2040-Zero breadboard (KM_BOARD=zero): GP16 is the on-board RGB LED and GP17-GP25
// are only on pads underneath, so the USB-A ports move to edge pins. Only side-row pins are used.
//   GP0/GP1   UART0 TX/RX  <-> ESP32-C3-Zero RX (GPIO20) / TX (GPIO21)
//   GP4/GP5   UART1 TX/RX  <-> RP2040-B GP1/GP0
//   GP14/GP15 USB-A port 1 D+/D-        GP26/GP27 USB-A port 2 D+/D-
//   GP16      on-board RGB LED: yellow = PC 1, blue = PC 2, white blinking = pairing
//   BOOT      on-board button: tap = switch PC, hold 2 s = pair, hold 8 s = forget all
//   GP28/GP29 ESP32 EN / IO0 (only for a DevKitC; the C3-Zero has no EN pin and flashes over its own USB)
//   GP2/GP3   USB-A VBUS enable / fault (no power switch on the breadboard: leave unconnected)
//
// PCB rev B (KM_BOARD=revb): RP2040-Zero modules on a hand-reflow carrier. Zero pin map for the
// ESP32 and the USB-A ports, rev A's buttons and LEDs, and a resettable fuse instead of the USB-A
// power switch (no VBUS enable / fault pins).
//   GP0/GP1   UART0 TX/RX  <-> ESP32 UART0      GP4/GP5   UART1 TX/RX <-> isolator <-> RP2040-B
//   GP2       PAIR button (to GND)              GP3       PC switch button (to GND)
//   GP6/GP7   LED PC 1 / LED PC 2 (active high)
//   GP14/GP15 J5 D+/D- (via 22R + USBLC6)       GP26/GP27 J4 D+/D- (either port takes any device)
//   GP28/GP29 ESP32 EN / IO0
//
// PCB rev C (KM_BOARD=revc): rev A's bare RP2040 and pin map, minus GP26/GP27. The USB-A ports
// are fed from PC 1's USB through a resettable fuse, so there is no VBUS enable / fault pin.

#include <string.h>

#include "bsp/board_api.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "pico/util/queue.h"
#include "pio_usb.h"
#include "tusb.h"

#include "hid_parser.h"
#include "km_core.h"
#include "km_proto.h"
#include "km_usb.h"

#define PIN_ESP_TX    0
#define PIN_ESP_RX    1
#define PIN_B_TX      4
#define PIN_B_RX      5
#if KM_BOARD_ZERO
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"
#include "km_rgb.h"
#include "pico/flash.h"
#define PIN_RGB       16
#define PIN_USBA1_DP  14
#define PIN_USBA2_DP  26
#define PIN_ESP_EN    28
#define PIN_ESP_IO0   29
#define PIN_VBUS_EN   2
#define PIN_VBUS_FLT  3
#elif KM_BOARD_REVB
#define PIN_BTN_PAIR  2
#define PIN_BTN_PC    3
#define PIN_LED_PC1   6
#define PIN_LED_PC2   7
#define PIN_USBA1_DP  14
#define PIN_USBA2_DP  26
#define PIN_ESP_EN    28
#define PIN_ESP_IO0   29
#else
#define PIN_BTN_PAIR  2
#define PIN_BTN_PC    3
#define PIN_LED_PC1   6
#define PIN_LED_PC2   7
#define PIN_USBA1_DP  16
#define PIN_USBA2_DP  18
#define PIN_ESP_EN    20
#define PIN_ESP_IO0   21
#if !KM_BOARD_REVC
#define PIN_VBUS_EN   26
#define PIN_VBUS_FLT  27
#endif
#endif

#define UART_ESP uart0
#define UART_B   uart1

static void leds_show(bool pc1, bool pc2);

// Second USB-A port as its own PIO-USB root port. If your TinyUSB version doesn't route events for
// a second root port, set this to 0 and plug a small hub into port 1 instead (CFG_TUH_HUB is on).
#ifndef KM_SECOND_ROOT_PORT
#define KM_SECOND_ROOT_PORT 1
#endif

/* ================================================================== cross-core queues */

typedef struct {
    uint8_t itf, id, len;
    uint8_t data[8];
} dev_report_t;

static queue_t q_to_dev;    // core1 -> core0: reports for PC 1
static queue_t q_leds;      // core0 -> core1: LED byte from PC 1
static queue_t q_release;   // core1 -> core0: "release everything on PC 1" (uint8_t dummy)

static volatile bool pc1_mounted;
static volatile bool bridge_active;   // the CDC port is flashing the ESP32: link paused

/* ================================================================== core 0: PC 1 device */

void km_usb_leds_cb(uint8_t leds) { queue_try_add(&q_leds, &leds); }

// ESP32 flashing bridge: esptool toggles DTR/RTS like on a dev board's USB-UART chip.
//   DTR=1 RTS=0 -> IO0 low, EN high ; DTR=0 RTS=1 -> EN low (reset)
static void bridge_lines(bool dtr, bool rts) {
    gpio_put(PIN_ESP_EN, !(rts && !dtr));
    gpio_put(PIN_ESP_IO0, !(dtr && !rts));
}

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
    (void)itf;
    bool open = dtr || rts;
    if (open && !bridge_active) {
        bridge_active = true;   // core 1 stops reading the ESP link while esptool owns it
    }
    if (bridge_active) {
        // ESP_EN / IO0 are open-drain style: drive low, release high
        bridge_lines(dtr, rts);
    }
    if (!open && bridge_active) {
        gpio_put(PIN_ESP_EN, 1);
        gpio_put(PIN_ESP_IO0, 1);
        uart_set_baudrate(UART_ESP, KM_LINK_BAUD);
        bridge_active = false;
    }
}

void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const *coding) {
    (void)itf;
    if (bridge_active) uart_set_baudrate(UART_ESP, coding->bit_rate);
}

static void bridge_task(void) {
    if (!bridge_active) return;
    uint8_t buf[64];
    uint32_t n = tud_cdc_available() ? tud_cdc_read(buf, sizeof(buf)) : 0;
    if (n) uart_write_blocking(UART_ESP, buf, n);
    n = 0;
    while (n < sizeof(buf) && uart_is_readable(UART_ESP)) buf[n++] = (uint8_t)uart_getc(UART_ESP);
    if (n) {
        tud_cdc_write(buf, n);
        tud_cdc_write_flush();
    }
}

void tud_mount_cb(void) { pc1_mounted = true; }
void tud_umount_cb(void) { pc1_mounted = false; }
void tud_suspend_cb(bool remote_wakeup_en) { (void)remote_wakeup_en; }
void tud_resume_cb(void) {}

static void core0_loop(void) {
    while (true) {
        tud_task();
        dev_report_t r;
        uint8_t dummy;
        if (queue_try_remove(&q_release, &dummy)) km_usb_release_all();
        // move a few reports per loop so a burst can't starve tud_task
        for (int i = 0; i < 8 && queue_try_remove(&q_to_dev, &r); i++) km_usb_queue(r.itf, r.id, r.data, r.len);
        km_usb_task();
        bridge_task();
    }
}

/* ================================================================== core 1: links */

static void link_send(uart_inst_t *u, uint8_t type, const uint8_t *payload, uint8_t len) {
    uint8_t buf[KM_MAX_FRAME];
    size_t n = km_encode(type, payload, len, buf);
    if (n) uart_write_blocking(u, buf, n);
}

static void to_pc(uint8_t pc, uint8_t itf, uint8_t id, const uint8_t *data, uint8_t len) {
    if (pc == KM_PC1) {
        dev_report_t r = {.itf = itf, .id = id, .len = len};
        memcpy(r.data, data, len);
        if (!queue_try_add(&q_to_dev, &r)) {
            // core 0 is behind: drop. Absolute mouse reports carry the full position, so the next one heals it.
        }
    } else {
        uint8_t p[2 + 8];
        p[0] = itf;
        p[1] = id;
        memcpy(&p[2], data, len);
        link_send(UART_B, KM_T_REPORT, p, (uint8_t)(2 + len));
    }
}

/* ---------------------------------------------------------------- km_core outputs */

static void out_kbd(uint8_t pc, uint8_t mods, const uint8_t keys[6]) {
    uint8_t r[8] = {mods, 0, keys[0], keys[1], keys[2], keys[3], keys[4], keys[5]};
    to_pc(pc, KM_ITF_KBD, 0, r, 8);
}

static void out_abs(uint8_t pc, uint8_t buttons, uint16_t x, uint16_t y, int8_t wheel, int8_t pan) {
    uint8_t r[7] = {buttons, (uint8_t)x, (uint8_t)(x >> 8), (uint8_t)y, (uint8_t)(y >> 8), (uint8_t)wheel, (uint8_t)pan};
    to_pc(pc, KM_ITF_MOUSE, KM_RID_ABS, r, 7);
}

static void out_rel(uint8_t pc, uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel, int8_t pan) {
    uint8_t r[5] = {buttons, (uint8_t)dx, (uint8_t)dy, (uint8_t)wheel, (uint8_t)pan};
    to_pc(pc, KM_ITF_MOUSE, KM_RID_REL, r, 5);
}

static void out_consumer(uint8_t pc, uint16_t usage) {
    uint8_t r[2] = {(uint8_t)usage, (uint8_t)(usage >> 8)};
    to_pc(pc, KM_ITF_MOUSE, KM_RID_CONSUMER, r, 2);
}

static uint8_t kbd_leds;
static void usb_kbd_set_leds(uint8_t leds);

static void out_leds(uint8_t leds) {
    kbd_leds = leds;
    usb_kbd_set_leds(leds);                 // wired keyboards
    link_send(UART_ESP, KM_T_LEDS, &leds, 1); // Bluetooth keyboards
}

static void out_switch(uint8_t pc) {
    leds_show(pc == KM_PC1, pc == KM_PC2);
    // the PC we left must not see stuck keys or buttons
    if (pc == KM_PC2) {
        uint8_t d = 0;
        queue_try_add(&q_release, &d);
    } else {
        link_send(UART_B, KM_T_RELEASE, NULL, 0);
    }
}

static absolute_time_t pair_blink_until;

static void out_action(km_action_t a) {
    switch (a) {
    case KM_ACT_PAIR:
        link_send(UART_ESP, KM_T_CMD_PAIR, NULL, 0);
        break;
    case KM_ACT_FORGET:
        link_send(UART_ESP, KM_T_CMD_FORGET, NULL, 0);
        break;
    default:
        break; // game mode and lock are shown by the LED pattern in led_task()
    }
}

static const km_out_t OUT = {
    .send_kbd = out_kbd,
    .send_abs = out_abs,
    .send_rel = out_rel,
    .send_consumer = out_consumer,
    .set_keyboard_leds = out_leds,
    .on_switch = out_switch,
    .on_action = out_action,
};

/* ---------------------------------------------------------------- ESP32 link */

static km_decoder_t dec_esp, dec_b;
static uint8_t bt_state;

static void handle_esp_frame(const km_frame_t *f) {
    uint32_t now = to_ms_since_boot(get_absolute_time());
    const uint8_t *p = f->payload;
    switch (f->type) {
    case KM_T_KBD:
        if (f->len >= 8) km_core_kbd(p[0], p[1], &p[2], now);
        break;
    case KM_T_MOUSE:
        if (f->len >= 8) km_core_mouse(p[0], p[1], km_get16s(&p[2]), km_get16s(&p[4]), (int8_t)p[6], (int8_t)p[7], now);
        break;
    case KM_T_CONSUMER:
        if (f->len >= 3) km_core_consumer(p[0], km_get16u(&p[1]));
        break;
    case KM_T_SRC_GONE:
        if (f->len >= 1) km_core_src_gone(p[0]);
        break;
    case KM_T_BT_STATUS:
        if (f->len >= 1) {
            bt_state = p[0];
            if (bt_state == KM_BT_PAIRED) {
                // a newly connected Bluetooth keyboard should show the right Caps Lock state
                link_send(UART_ESP, KM_T_LEDS, &kbd_leds, 1);
            }
            if (bt_state == KM_BT_PAIR_FAIL) pair_blink_until = make_timeout_time_ms(2000);
        }
        break;
    default:
        break;
    }
}

static void handle_b_frame(const km_frame_t *f) {
    switch (f->type) {
    case KM_T_LEDS:
        if (f->len >= 1) km_core_pc_leds(KM_PC2, f->payload[0]);
        break;
    case KM_T_B_STATUS:
        // mounted and not suspended -> PC 2 can receive the cursor
        if (f->len >= 2) km_core_set_ready(KM_PC2, f->payload[0] && !f->payload[1]);
        break;
    default:
        break;
    }
}

/* ---------------------------------------------------------------- USB host (PIO-USB) */

typedef struct {
    bool used;
    uint8_t dev_addr, instance;
    hidp_layout_t layout;
    bool is_kbd;   // has a keyboard collection: receives LED output reports
} hid_slot_t;

static hid_slot_t slots[CFG_TUH_HID];

static hid_slot_t *slot_find(uint8_t dev_addr, uint8_t instance) {
    for (unsigned i = 0; i < CFG_TUH_HID; i++)
        if (slots[i].used && slots[i].dev_addr == dev_addr && slots[i].instance == instance) return &slots[i];
    return NULL;
}

static uint8_t src_id(uint8_t dev_addr, uint8_t instance) { return KM_SRC_USB(dev_addr, instance); }

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *desc, uint16_t desc_len) {
    hid_slot_t *s = NULL;
    for (unsigned i = 0; i < CFG_TUH_HID; i++)
        if (!slots[i].used) { s = &slots[i]; break; }
    if (!s) return;
    memset(s, 0, sizeof(*s));

    uint8_t proto = tuh_hid_interface_protocol(dev_addr, instance);
    bool ok = desc_len && hidp_parse(desc, desc_len, &s->layout);
    if (!ok) {
        // descriptor we can't read: fall back to the boot protocol the interface advertises
        if (proto == HID_ITF_PROTOCOL_KEYBOARD) hidp_boot_keyboard(&s->layout);
        else if (proto == HID_ITF_PROTOCOL_MOUSE) hidp_boot_mouse(&s->layout);
        else return;
        tuh_hid_set_protocol(dev_addr, instance, HID_PROTOCOL_BOOT);
    }
    s->used = true;
    s->dev_addr = dev_addr;
    s->instance = instance;
    for (unsigned i = 0; i < s->layout.count; i++)
        if (s->layout.reports[i].key_count || s->layout.reports[i].bitmap_count) s->is_kbd = true;
    if (s->is_kbd) {
        uint8_t leds = kbd_leds;
        tuh_hid_set_report(dev_addr, instance, 0, HID_REPORT_TYPE_OUTPUT, &leds, 1);
    }
    tuh_hid_receive_report(dev_addr, instance);
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance) {
    hid_slot_t *s = slot_find(dev_addr, instance);
    if (s) s->used = false;
    km_core_src_gone(src_id(dev_addr, instance));
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *report, uint16_t len) {
    hid_slot_t *s = slot_find(dev_addr, instance);
    if (s && len) {
        uint8_t id = 0;
        if (s->layout.uses_ids) {
            id = report[0];
            report++;
            len--;
        }
        hidp_result_t r;
        if (hidp_process(&s->layout, id, report, len, &r)) {
            uint8_t src = src_id(dev_addr, instance);
            uint32_t now = to_ms_since_boot(get_absolute_time());
            if (r.has_kbd) km_core_kbd(src, r.mods, r.keys, now);
            if (r.has_mouse) km_core_mouse(src, r.buttons, r.dx, r.dy, r.wheel, r.pan, now);
            if (r.has_consumer) km_core_consumer(src, r.consumer);
        }
    }
    tuh_hid_receive_report(dev_addr, instance);
}

static void usb_kbd_set_leds(uint8_t leds) {
    static uint8_t buf;   // must outlive the control transfer
    buf = leds;
    for (unsigned i = 0; i < CFG_TUH_HID; i++)
        if (slots[i].used && slots[i].is_kbd)
            tuh_hid_set_report(slots[i].dev_addr, slots[i].instance, 0, HID_REPORT_TYPE_OUTPUT, &buf, 1);
}

/* ---------------------------------------------------------------- buttons, LEDs, power */

// PC 1 / PC 2 indicators. On the RP2040-Zero both live in the one RGB LED: yellow and blue, so
// a board whose LED swaps red and green still shows the same colours; both on = white.
static void leds_show(bool pc1, bool pc2) {
#if KM_BOARD_ZERO
    km_rgb_set(pc1 ? 255 : 0, pc1 ? 160 : 0, pc2 ? 255 : 0);
#else
    gpio_put(PIN_LED_PC1, pc1);
    gpio_put(PIN_LED_PC2, pc2);
#endif
}

typedef struct {
    bool down;
    uint32_t since;
    bool long_fired;
} button_t;

#if KM_BOARD_ZERO
// The BOOT button pulls the flash chip select (QSPI_SS) low. To read it, stop driving SS for a few
// microseconds; nothing may run from flash meanwhile, so flash_safe_execute() parks core 0 and
// turns interrupts off here. Same trick as pico-examples picoboot/button.
static void __no_inline_not_in_flash_func(bootsel_read)(void *param) {
    const uint cs = 1;
    hw_write_masked(&ioqspi_hw->io[cs].ctrl, GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    for (volatile int i = 0; i < 200; ++i) {}
    *(bool *)param = !(sio_hw->gpio_hi_in & (1u << cs));
    hw_write_masked(&ioqspi_hw->io[cs].ctrl, GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
}

static bool bootsel_down(void) {
    static bool last;
    bool v = last;
    if (flash_safe_execute(bootsel_read, &v, 2) == PICO_OK) last = v;
    return last;
}

static button_t btn_boot;
#else
static button_t btn_pair, btn_pc;
#endif

#if !KM_BOARD_ZERO
// returns 1 on short press release, 2 once when held for 5 s
static int button_poll(button_t *b, bool down, uint32_t now) {
    int ev = 0;
    if (down && !b->down) {
        b->since = now;
        b->long_fired = false;
    } else if (down && !b->long_fired && now - b->since > 5000) {
        b->long_fired = true;
        ev = 2;
    } else if (!down && b->down && !b->long_fired && now - b->since > 30) {
        ev = 1;
    }
    b->down = down;
    return ev;
}
#endif

#if KM_BOARD_ZERO
// One button: tap = switch PC, hold 2 s = pair (fires while held), keep holding to 8 s = forget all.
// Game mode stays on its keyboard shortcut.
static void buttons_task(uint32_t now) {
    static uint32_t next_poll;
    static uint8_t stage; // 0 nothing fired, 1 pair fired, 2 forget fired
    if ((int32_t)(now - next_poll) < 0) return;
    next_poll = now + 20; // each read parks core 0 for ~10 us
    bool down = bootsel_down();
    button_t *b = &btn_boot;
    if (down && !b->down) {
        b->since = now;
        stage = 0;
    } else if (down && stage == 0 && now - b->since > 2000) {
        stage = 1;
        out_action(KM_ACT_PAIR);
    } else if (down && stage == 1 && now - b->since > 8000) {
        stage = 2;
        out_action(KM_ACT_FORGET);
    } else if (!down && b->down && stage == 0 && now - b->since > 30) {
        km_core_toggle();
    }
    b->down = down;
}
#else
static void buttons_task(uint32_t now) {
    switch (button_poll(&btn_pair, !gpio_get(PIN_BTN_PAIR), now)) {
    case 1: out_action(KM_ACT_PAIR); break;
    case 2: out_action(KM_ACT_FORGET); break;
    default: break;
    }
    switch (button_poll(&btn_pc, !gpio_get(PIN_BTN_PC), now)) {
    case 1: km_core_toggle(); break;
    case 2: km_core_set_game(!km_core_game()); break;
    default: break;
    }
}
#endif

// LED patterns: solid = active PC, both blinking = pairing, fast blink = pair failed,
// active LED breathing off briefly every second = game mode, other LED dim-blink = locked.
static void led_task(uint32_t now) {
    uint8_t pc = km_core_active();
    bool on1 = pc == KM_PC1, on2 = pc == KM_PC2;
    if (bt_state == KM_BT_PAIRING) {
        on1 = on2 = (now / 250) & 1;
    } else if (!time_reached(pair_blink_until)) {
        on1 = on2 = (now / 80) & 1;
    } else {
        if (km_core_game() && (now % 1000) < 100) { on1 = on2 = false; }
        if (km_core_locked()) {
            bool blip = (now % 2000) < 60;
            if (pc == KM_PC1) on2 = blip; else on1 = blip;
        }
    }
    leds_show(on1, on2);
}

#ifdef PIN_VBUS_EN
static void vbus_task(void) {
    // AP2553-style switch: the flag goes low on overcurrent; the switch limits current itself,
    // we just cut power for a moment so a shorted dongle retries instead of staying hot.
    static absolute_time_t retry_at;
    if (!gpio_get(PIN_VBUS_FLT)) {
        gpio_put(PIN_VBUS_EN, 0);
        retry_at = make_timeout_time_ms(1000);
    } else if (!gpio_get_out_level(PIN_VBUS_EN) && time_reached(retry_at)) {
        gpio_put(PIN_VBUS_EN, 1);
    }
}
#endif

/* ---------------------------------------------------------------- core 1 main */

static void core1_main(void) {
    sleep_ms(10);

    pio_usb_configuration_t pio_cfg = PIO_USB_DEFAULT_CONFIG;
    pio_cfg.pin_dp = PIN_USBA1_DP;
    tuh_configure(BOARD_TUH_RHPORT, TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &pio_cfg);
    tuh_init(BOARD_TUH_RHPORT);
#if KM_SECOND_ROOT_PORT
    pio_usb_host_add_port(PIN_USBA2_DP, PIO_USB_PINOUT_DPDM);
#endif

    km_decoder_init(&dec_esp);
    km_decoder_init(&dec_b);
    km_core_init(&KM_LAYOUT_DEFAULT, &OUT);
    km_core_set_ready(KM_PC1, false);
    km_core_set_ready(KM_PC2, false);
    out_switch(KM_PC1);

    bool last_pc1 = false;
    while (true) {
        tuh_task();
        uint32_t now = to_ms_since_boot(get_absolute_time());

        if (pc1_mounted != last_pc1) {
            last_pc1 = pc1_mounted;
            km_core_set_ready(KM_PC1, last_pc1);
        }

        uint8_t leds;
        while (queue_try_remove(&q_leds, &leds)) km_core_pc_leds(KM_PC1, leds);

        if (!bridge_active) {
            while (uart_is_readable(UART_ESP))
                if (km_decoder_push(&dec_esp, (uint8_t)uart_getc(UART_ESP))) handle_esp_frame(&dec_esp.f);
        }
        while (uart_is_readable(UART_B))
            if (km_decoder_push(&dec_b, (uint8_t)uart_getc(UART_B))) handle_b_frame(&dec_b.f);

        buttons_task(now);
        led_task(now);
#ifdef PIN_VBUS_EN
        vbus_task();
#endif
    }
}

/* ================================================================== main */

static void gpio_out(uint pin, bool level) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, level);
}

static void gpio_in_pullup(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

int main(void) {
    // PIO-USB needs the system clock to be a multiple of 12 MHz
    set_sys_clock_khz(120000, true);

#if KM_BOARD_ZERO
    km_rgb_init(PIN_RGB);
    leds_show(true, false);
#else
    gpio_out(PIN_LED_PC1, 1);
    gpio_out(PIN_LED_PC2, 0);
#endif
    gpio_out(PIN_ESP_EN, 1);
    gpio_out(PIN_ESP_IO0, 1);
#ifdef PIN_VBUS_EN
    gpio_out(PIN_VBUS_EN, 1);
    gpio_in_pullup(PIN_VBUS_FLT);
#endif
#if !KM_BOARD_ZERO
    gpio_in_pullup(PIN_BTN_PAIR);
    gpio_in_pullup(PIN_BTN_PC);
#endif

    uart_init(UART_ESP, KM_LINK_BAUD);
    gpio_set_function(PIN_ESP_TX, GPIO_FUNC_UART);
    gpio_set_function(PIN_ESP_RX, GPIO_FUNC_UART);
    uart_init(UART_B, KM_LINK_BAUD);
    gpio_set_function(PIN_B_TX, GPIO_FUNC_UART);
    gpio_set_function(PIN_B_RX, GPIO_FUNC_UART);

    queue_init(&q_to_dev, sizeof(dev_report_t), 64);
    queue_init(&q_leds, sizeof(uint8_t), 8);
    queue_init(&q_release, sizeof(uint8_t), 4);

    km_usb_init();
#if KM_BOARD_ZERO
    flash_safe_execute_core_init(); // core 0 agrees to be parked while core 1 reads the BOOT button
#endif
    multicore_reset_core1();
    multicore_launch_core1(core1_main);

    tud_init(BOARD_TUD_RHPORT);
    core0_loop();
}
