// Edge KM Switch — RP2040-B (PC 2 side)
//
// Powered by PC 2's USB and isolated from everything else. It only replays the reports that
// RP2040-A sends over the isolated UART, and reports back PC 2's keyboard LEDs and USB state.
//
// Pins:
//   GP0/GP1  UART0 TX/RX <-> isolator <-> RP2040-A GP5/GP4
//   GP25     on-board LED of a Pico (breadboard only): on = PC 2 mounted
//   GP16     on-board RGB LED of a Waveshare RP2040-Zero (KM_BOARD=zero): blue = PC 2 mounted

#include <string.h>

#include "bsp/board_api.h"
#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"
#include "tusb.h"

#include "km_proto.h"
#include "km_usb.h"
#if KM_BOARD_ZERO
#include "km_rgb.h"
#endif

#define UART_A    uart0
#define PIN_TX    0
#define PIN_RX    1
#if KM_BOARD_ZERO
#define PIN_RGB   16
#else
#define PIN_LED   25
#endif

static void led_show(bool on) {
#if KM_BOARD_ZERO
    km_rgb_set(0, 0, on ? 255 : 0);
#else
    gpio_put(PIN_LED, on);
#endif
}

static km_decoder_t dec;

static void link_send(uint8_t type, const uint8_t *payload, uint8_t len) {
    uint8_t buf[KM_MAX_FRAME];
    size_t n = km_encode(type, payload, len, buf);
    if (n) uart_write_blocking(UART_A, buf, n);
}

static void send_status(void) {
    uint8_t p[2] = {tud_mounted(), tud_suspended()};
    link_send(KM_T_B_STATUS, p, 2);
}

void km_usb_leds_cb(uint8_t leds) { link_send(KM_T_LEDS, &leds, 1); }

void tud_mount_cb(void) { send_status(); }
void tud_umount_cb(void) { send_status(); }
void tud_suspend_cb(bool remote_wakeup_en) { (void)remote_wakeup_en; send_status(); }
void tud_resume_cb(void) { send_status(); }

static void handle_frame(const km_frame_t *f) {
    switch (f->type) {
    case KM_T_REPORT:
        // payload: itf, report_id, report bytes
        if (f->len >= 3 && f->payload[0] <= KM_ITF_MOUSE)
            km_usb_queue(f->payload[0], f->payload[1], &f->payload[2], (uint8_t)(f->len - 2));
        break;
    case KM_T_RELEASE:
        km_usb_release_all();
        break;
    default:
        break;
    }
}

int main(void) {
#if KM_BOARD_ZERO
    km_rgb_init(PIN_RGB);
#else
    gpio_init(PIN_LED);
    gpio_set_dir(PIN_LED, GPIO_OUT);
#endif

    uart_init(UART_A, KM_LINK_BAUD);
    gpio_set_function(PIN_TX, GPIO_FUNC_UART);
    gpio_set_function(PIN_RX, GPIO_FUNC_UART);
    // the isolator's output floats while side A is unpowered: keep RX idle-high
    gpio_pull_up(PIN_RX);

    km_decoder_init(&dec);
    km_usb_init();
    tud_init(BOARD_TUD_RHPORT);

    absolute_time_t next_status = make_timeout_time_ms(500);
    while (true) {
        tud_task();
        while (uart_is_readable(UART_A))
            if (km_decoder_push(&dec, (uint8_t)uart_getc(UART_A))) handle_frame(&dec.f);
        km_usb_task();
        led_show(tud_mounted());
        // repeat the status so A learns it after A reboots or the cable is replugged
        if (time_reached(next_status)) {
            send_status();
            next_status = make_timeout_time_ms(500);
        }
    }
}
