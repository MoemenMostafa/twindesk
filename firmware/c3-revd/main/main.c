// Twindesk rev D, two-chip build: ESP32-C3-Zero side.
// A BLE keyboard + mouse ("Twindesk", esp32-revd/main/hogp.c) bonded to PC 1 and PC 2, both connected
// at once. The ESP32 (keyboard/mouse host + km_core) sends finished reports over UART0 (km_proto,
// KM_T_PC_REPORT); this side only puts them on the right PC's link and reports back which PCs are
// ready and their keyboard LEDs. Its radio carries nothing but the two PC links.

#include <stdio.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hogp.h"
#include "esp_bridge.h"
#include "os_detect.h"
#include "km_proto.h"
#include "nvs_flash.h"

static const char *TAG = "c3";

#define LINK_UART   UART_NUM_0
#define LINK_TX_PIN 21
#define LINK_RX_PIN 20

static SemaphoreHandle_t s_tx;
static uint32_t s_frames, s_crc_errors;

static void link_send(uint8_t type, const void *payload, uint8_t len) {
    uint8_t buf[KM_MAX_FRAME];
    size_t n = km_encode(type, payload, len, buf);
    if (!n) return;
    xSemaphoreTake(s_tx, portMAX_DELAY);
    uart_write_bytes(LINK_UART, buf, n);
    xSemaphoreGive(s_tx);
}

static void on_leds(int host, uint8_t leds) {
    if (host < 0) return;
    uint8_t p[2] = {(uint8_t)host, leds};
    link_send(KM_T_PC_LEDS, p, sizeof(p));
}

static void on_setup(int host, const char *line) {
    uint8_t p[50];
    size_t n = strlen(line);
    if (n > sizeof(p) - 1) n = sizeof(p) - 1;
    p[0] = (uint8_t)host;
    memcpy(&p[1], line, n);
    link_send(KM_T_PC_SETUP, p, (uint8_t)(n + 1));
}

static void on_frame(const km_frame_t *f) {
    const uint8_t *p = f->payload;
    switch (f->type) {
    case KM_T_PC_REPORT: {
        if (f->len < 2) break;
        int pc = p[0];
        const uint8_t *d = &p[2];
        uint8_t n = f->len - 2;
        hogp_clip_type_input(pc, p[1], d, n);  // a key, or a report for the other PC, stops typing
        switch (p[1]) {
        case KM_PC_RID_KBD:
            if (n >= 7) hogp_kbd(pc, d[0], &d[1]);
            break;
        case KM_PC_RID_ABS:
            if (n >= 7) hogp_abs(pc, d[0], km_get16u(&d[1]), km_get16u(&d[3]), (int8_t)d[5], (int8_t)d[6]);
            break;
        case KM_PC_RID_REL:
            if (n >= 5) hogp_rel(pc, d[0], (int8_t)d[1], (int8_t)d[2], (int8_t)d[3], (int8_t)d[4]);
            break;
        case KM_PC_RID_CONSUMER:
            if (n >= 2) hogp_consumer(pc, km_get16u(d));
            break;
        default:
            break;
        }
        break;
    }
    case KM_T_SIGNAL: {
        sig_sum_t s;
        if (sig_unpack(&s, p, f->len)) hogp_signal(&s);
        break;
    }
    case KM_T_PC_CMD:
        if (f->len < 1) break;
        switch (p[0]) {
        case 's': hogp_status(); printf("  link: %lu frames, %lu bad\n", (unsigned long)s_frames, (unsigned long)s_crc_errors); break;
        case 'p': hogp_list_bonds(); break;
        case 'd': if (f->len >= 2) hogp_forget(p[1]); break;
        case 'f': hogp_forget_all(); break;
        case 'D': if (f->len >= 2) hogp_smooth(p[1]); break;
        case 'W': if (f->len >= 2) hogp_setup_window(p[1]); break;
        case 'A': if (f->len >= 2) hogp_pair_window(p[1]); break;
        case 'O': os_detect_resend(); break;
        case 'T': if (f->len >= 3) hogp_clip_test(p[1], p[2]); break;  // clipboard test text
        case 'V': if (f->len >= 3) hogp_clip_type(p[1], p[2] & 0x7F, p[2] & 0x80); break;  // Right Ctrl + V
        default: break;
        }
        break;
    default:
        break;
    }
}

static void rx_task(void *arg) {
    static km_decoder_t dec;
    km_decoder_init(&dec);
    uint8_t buf[128];
    for (;;) {
        // Wait for the first byte only, then take what else has arrived. Asking for a full buffer
        // made uart_read_bytes wait for 128 bytes (its timeout restarts with every byte), so
        // positions sent every 10 ms arrived 10 at a time, up to 100 ms late.
        int n = uart_read_bytes(LINK_UART, buf, 1, pdMS_TO_TICKS(20));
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
            if (km_decoder_push(&dec, buf[i])) {
                s_frames++;
                on_frame(&dec.f);
            }
        }
        s_crc_errors = dec.crc_errors;
    }
}

// Which PCs are connected and encrypted: on every change, and every second so a restarted ESP32
// learns it quickly.
static void status_task(void *arg) {
    uint8_t last = 0xFF;
    int tick = 0;
    for (;;) {
        uint8_t bits = (hogp_ready(0) ? 1 : 0) | (hogp_ready(1) ? 2 : 0);
        if (bits != last || ++tick >= 20) {
            link_send(KM_T_PC_STATUS, &bits, 1);
            if (bits != last) ESP_LOGI(TAG, "PCs ready: PC 1 %s, PC 2 %s", bits & 1 ? "yes" : "no", bits & 2 ? "yes" : "no");
            last = bits;
            tick = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// On the ESP32 build bt_gap.c answers pairing requests; here nothing else does.
static void gap_cb(esp_gap_ble_cb_event_t e, esp_ble_gap_cb_param_t *p) {
    switch (e) {
    case ESP_GAP_BLE_SEC_REQ_EVT:  // a PC asks to pair: hogp decides (a slot that has a PC needs Right Ctrl + P)
        hogp_sec_req(p->ble_security.ble_req.bd_addr);
        break;
    case ESP_GAP_BLE_NC_REQ_EVT:  // numeric comparison: no display, accept (IO cap NONE "just works")
        esp_ble_confirm_reply(p->ble_security.ble_req.bd_addr, true);
        break;
    default:
        break;
    }
    hogp_gap_event(e, p);
}

void app_main(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    s_tx = xSemaphoreCreateMutex();
    uart_config_t uc = {
        .baud_rate = KM_LINK_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(LINK_UART, 1024, 512, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(LINK_UART, &uc));
    ESP_ERROR_CHECK(uart_set_pin(LINK_UART, LINK_TX_PIN, LINK_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_BLE));
    ESP_ERROR_CHECK(esp_bluedroid_init());
    ESP_ERROR_CHECK(esp_bluedroid_enable());
    ESP_ERROR_CHECK(esp_ble_gap_register_callback(gap_cb));
    ESP_ERROR_CHECK(hogp_init(on_leds));
    os_detect_init(on_setup);  // tells each PC's OS, no setup needed
    hogp_set_setup_cb(on_setup);

    esp_bridge_start();  // the ESP32's console on this USB-C (DIY carrier wiring)

    xTaskCreate(rx_task, "link_rx", 4096, NULL, 6, NULL);
    xTaskCreate(status_task, "pc_status", 3072, NULL, 4, NULL);
    ESP_LOGI(TAG, "link on UART0 TX=%d RX=%d @ %u, free heap %lu", LINK_TX_PIN, LINK_RX_PIN,
             (unsigned)KM_LINK_BAUD, (unsigned long)esp_get_free_heap_size());
}
