// Rev D two-chip build (KM_PCS_VIA_C3): the hogp.h API, but the BLE link to the PCs lives on an
// ESP32-C3 (firmware/c3-revd). Reports go there over UART2 as km_proto KM_T_PC_REPORT frames; the
// C3 answers with which PCs are ready (KM_T_PC_STATUS) and their keyboard LEDs (KM_T_PC_LEDS).
// This keeps the ESP32's own radio for the keyboard and mouse only.
//
// Wiring (DevKitC left header -> ESP32-C3-Zero): GPIO14 (TX) -> GPIO20 (RX), GPIO27 (RX) <- GPIO21 (TX),
// GND (left header, below GPIO12) - GND. GPIO14 toggles briefly at boot; the C3 decoder resyncs on the next frame.

#include <stdio.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hogp.h"
#include "km_glue.h"
#include "km_proto.h"

static const char *TAG = "pclink";

#define LINK_UART   UART_NUM_2
#define LINK_TX_PIN 14
#define LINK_RX_PIN 27
#define STALE_US    3000000  // no status from the C3 for 3 s: treat both PCs as gone

static SemaphoreHandle_t s_tx;
static hogp_leds_cb_t s_leds_cb;
static volatile uint8_t s_ready_bits;
static volatile int64_t s_last_status;
static uint32_t s_frames, s_sent;

static void send(uint8_t type, const void *payload, uint8_t len) {
    uint8_t buf[KM_MAX_FRAME];
    size_t n = km_encode(type, payload, len, buf);
    if (!n || !s_tx) return;
    xSemaphoreTake(s_tx, portMAX_DELAY);
    uart_write_bytes(LINK_UART, buf, n);
    s_sent++;
    xSemaphoreGive(s_tx);
}

static void send_report(int host, uint8_t rid, const uint8_t *d, uint8_t n) {
    if (host < 0 || host >= HOGP_HOSTS) return;
    uint8_t p[2 + 8];
    p[0] = (uint8_t)host;
    p[1] = rid;
    memcpy(&p[2], d, n);
    send(KM_T_PC_REPORT, p, 2 + n);
}

static void rx_task(void *arg) {
    static km_decoder_t dec;
    km_decoder_init(&dec);
    uint8_t buf[64];
    bool was_up = false;
    for (;;) {
        // Wait for the first byte only, then take what else has arrived. Asking for a full buffer
        // made uart_read_bytes wait for 64 bytes (its timeout restarts with every byte), so
        // positions sent every 10 ms arrived 10 at a time, up to 100 ms late.
        int n = uart_read_bytes(LINK_UART, buf, 1, pdMS_TO_TICKS(100));
        if (n == 1) {
            size_t more = 0;
            uart_get_buffered_data_len(LINK_UART, &more);
            if (more > sizeof(buf) - 1) more = sizeof(buf) - 1;
            if (more) {
                int m = uart_read_bytes(LINK_UART, buf + 1, more, 0);
                if (m > 0) n += m;
            }
        }
        for (int i = 0; i < n; i++) {
            if (!km_decoder_push(&dec, buf[i])) continue;
            s_frames++;
            const km_frame_t *f = &dec.f;
            if (f->type == KM_T_PC_STATUS && f->len >= 1) {
                if (f->payload[0] != s_ready_bits)
                    ESP_LOGI(TAG, "C3: PC 1 %s, PC 2 %s", f->payload[0] & 1 ? "ready" : "-", f->payload[0] & 2 ? "ready" : "-");
                for (int pc = 0; pc < 2; pc++)
                    if ((s_ready_bits & (1u << pc)) && !(f->payload[0] & (1u << pc))) km_glue_pc_down(pc);
                s_ready_bits = f->payload[0];
                s_last_status = esp_timer_get_time();
            } else if (f->type == KM_T_PC_LEDS && f->len >= 2) {
                if (s_leds_cb) s_leds_cb(f->payload[0], f->payload[1]);
            } else if (f->type == KM_T_PC_SETUP && f->len >= 2) {
                char line[64];
                uint8_t n = f->len - 1 < sizeof(line) - 1 ? f->len - 1 : sizeof(line) - 1;
                memcpy(line, &f->payload[1], n);
                line[n] = 0;
                km_glue_setup(f->payload[0], line);
            }
        }
        bool up = s_last_status && esp_timer_get_time() - s_last_status < STALE_US;
        if (up != was_up) ESP_LOGW(TAG, "C3 link %s", up ? "up" : "LOST (check the 3 wires)");
        was_up = up;
    }
}

esp_err_t hogp_init(hogp_leds_cb_t leds_cb) {
    s_leds_cb = leds_cb;
    s_tx = xSemaphoreCreateMutex();
    uart_config_t uc = {
        .baud_rate = KM_LINK_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_driver_install(LINK_UART, 512, 2048, 0, NULL, 0);
    if (err == ESP_OK) err = uart_param_config(LINK_UART, &uc);
    if (err == ESP_OK) err = uart_set_pin(LINK_UART, LINK_TX_PIN, LINK_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (err != ESP_OK) return err;
    xTaskCreate(rx_task, "pclink_rx", 3072, NULL, 6, NULL);
    ESP_LOGI(TAG, "PCs via ESP32-C3 on UART2 TX=%d RX=%d @ %u", LINK_TX_PIN, LINK_RX_PIN, (unsigned)KM_LINK_BAUD);
    return ESP_OK;
}

void hogp_gap_event(esp_gap_ble_cb_event_t e, esp_ble_gap_cb_param_t *p) { (void)e; (void)p; }

bool hogp_ready(int host) {
    if (host < 0 || host >= HOGP_HOSTS) return false;
    if (!s_last_status || esp_timer_get_time() - s_last_status > STALE_US) return false;
    return s_ready_bits & (1u << host);
}

void hogp_signal(const sig_sum_t *s) {
    uint8_t p[SIG_PACKED];
    sig_pack(p, s);
    send(KM_T_SIGNAL, p, sizeof(p));
}

// Fresh status only: once the C3 has been silent for STALE_US the lights go off, as before the first status.
bool pclink_status_seen(void) { return s_last_status && esp_timer_get_time() - s_last_status <= STALE_US; }

void hogp_kbd(int host, uint8_t mods, const uint8_t keys[6]) {
    uint8_t d[7] = {mods};
    memcpy(&d[1], keys, 6);
    send_report(host, KM_PC_RID_KBD, d, sizeof(d));
}

void hogp_abs(int host, uint8_t buttons, uint16_t x, uint16_t y, int8_t wheel, int8_t pan) {
    uint8_t d[7] = {buttons};
    km_put16(&d[1], x);
    km_put16(&d[3], y);
    d[5] = (uint8_t)wheel;
    d[6] = (uint8_t)pan;
    send_report(host, KM_PC_RID_ABS, d, sizeof(d));
}

void hogp_rel(int host, uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel, int8_t pan) {
    uint8_t d[5] = {buttons, (uint8_t)dx, (uint8_t)dy, (uint8_t)wheel, (uint8_t)pan};
    send_report(host, KM_PC_RID_REL, d, sizeof(d));
}

void hogp_consumer(int host, uint16_t usage) {
    uint8_t d[2];
    km_put16(d, usage);
    send_report(host, KM_PC_RID_CONSUMER, d, sizeof(d));
}

// The C3 prints these on its own USB console.
static void cmd(char c, int arg) {
    uint8_t p[2] = {(uint8_t)c, (uint8_t)arg};
    send(KM_T_PC_CMD, p, arg >= 0 ? 2 : 1);
}

void hogp_status(void) {
    bool up = s_last_status && esp_timer_get_time() - s_last_status < STALE_US;
    printf("  C3 link %s: PC 1 %s, PC 2 %s; %lu frames in, %lu out (details on the C3's console)\n",
           up ? "up" : "DOWN", hogp_ready(0) ? "ready" : "-", hogp_ready(1) ? "ready" : "-",
           (unsigned long)s_frames, (unsigned long)s_sent);
    cmd('s', -1);
}
void hogp_forget_all(void) { cmd('f', -1); }
void hogp_list_bonds(void) { cmd('p', -1); }  // the C3 lists its PCs; keyboards and mice: 's'
void hogp_forget(int idx) { cmd('d', idx); }
void hogp_smooth(int ms) { cmd('D', ms < 0 ? 0 : ms > 60 ? 60 : ms); }
void hogp_setup_window(int secs) { cmd('W', secs < 0 ? 0 : secs > 255 ? 255 : secs); }
void hogp_pair_window(int secs) { cmd('A', secs < 0 ? 0 : secs > 255 ? 255 : secs); }
bool hogp_sec_req(const uint8_t *bda) { (void)bda; return true; }  // the PCs pair with the C3, not here
void hogp_resend_os(void) { cmd('O', -1); }
static void cmd2(char c, uint8_t a, uint8_t b) {
    uint8_t p[3] = {(uint8_t)c, a, b};
    send(KM_T_PC_CMD, p, 3);
}
// The C3 types its latest shared text into PC pc (Right Ctrl + V): layout, and 0x80 for a Mac.
void hogp_clip_type(int pc, uint8_t layout, bool mac) {
    cmd2('V', (uint8_t)pc, (uint8_t)((layout & 0x7F) | (mac ? 0x80 : 0)));
}
void hogp_clip_type_input(int pc, uint8_t rid, const uint8_t *d, uint8_t n) { (void)pc; (void)rid; (void)d; (void)n; }
// The C3 makes up a clipboard text of kb KB (0 = 100 bytes) as if PC `pc` had copied it (bench aid).
void hogp_clip_test(int pc, int kb) {
    cmd2('T', (uint8_t)(pc < 0 ? 0 : pc > 1 ? 1 : pc), (uint8_t)(kb < 0 ? 0 : kb > 16 ? 16 : kb));
}
