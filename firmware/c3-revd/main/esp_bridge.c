// Console bridge to the ESP32 (rev D DIY carrier), see esp_bridge.h.
// USB-C input goes to the ESP32's UART0 byte for byte; the ESP32's UART0 output goes to the USB-C
// as raw bytes (no line-ending conversion, so esptool's protocol passes through). The C3's own
// log and printf output stays on the same USB-C, through the driver.

#include "esp_bridge.h"

#include <string.h>

#include "bridge_esc.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define BR_UART     UART_NUM_1
#define BR_TX_PIN   5   // -> ESP32 GPIO3 (U0RXD), through 330 Ohm (the DevKit's CP2102N holds this line high; 1 kOhm loses)
#define BR_RX_PIN   6   // <- ESP32 GPIO1 (U0TXD), through ~1 kOhm
#define BR_BAUD     115200
// The IDF USB-serial-JTAG driver drops received bytes once its RX ring is full (the ISR ignores the
// xRingbufferSendFromISR result), and USB delivers far faster than UART1 at 115200 drains. esptool
// waits for each command's reply, so the ring only has to hold one command: its largest is a stub
// flash block of 16 KB (0x4000) plus SLIP escaping and header. 20 KB holds it with margin.
// Bench 2026-12-15: with the default 256 bytes the stub upload failed with a checksum error.
#define BR_USB_RX_BUF (20 * 1024)
#define PIN_ESP_EN  3   // open-drain -> ESP32 EN
#define PIN_ESP_IO0 4   // open-drain -> ESP32 GPIO0 (shares the button)

static const char *TAG = "bridge";

// ~boot: ESP32 into its ROM loader (GPIO0 held low through the EN pulse, kept low until ~run).
// ~run: release GPIO0 and restart the ESP32 normally.
static void esp_reset(bool to_loader) {
    gpio_set_level(PIN_ESP_IO0, to_loader ? 0 : 1);
    gpio_set_level(PIN_ESP_EN, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level(PIN_ESP_EN, 1);
}

static esp_log_level_t s_saved_level = ESP_LOG_INFO;
static bool s_in_loader;

// While the ESP32 sits in its ROM loader the USB stream carries esptool's protocol, so the
// C3's own log lines must stay off it.
static void enter_loader(void) {
    if (!s_in_loader) {
        ESP_LOGI(TAG, "ESP32 -> ROM loader (C3 logging off until ~run)");
        s_saved_level = esp_log_level_get("*");
        esp_log_level_set("*", ESP_LOG_NONE);
        s_in_loader = true;
    }
    esp_reset(true);
}

static void leave_loader(void) {
    esp_reset(false);
    if (s_in_loader) {
        esp_log_level_set("*", s_saved_level);
        s_in_loader = false;
        ESP_LOGI(TAG, "ESP32 restarted (C3 logging back on)");
    }
}

static void log_stack_mark(void) {
    ESP_LOGI(TAG, "br_in stack high-water mark: %u bytes free", (unsigned)uxTaskGetStackHighWaterMark(NULL));
}

static void usb_to_uart(void *arg) {
    uint8_t buf[64];
    br_state_t st;
    br_init(&st);
    TickType_t mark_at = xTaskGetTickCount() + pdMS_TO_TICKS(10000);
    bool marked = false;
    for (;;) {
        int n = usb_serial_jtag_read_bytes(buf, sizeof(buf), pdMS_TO_TICKS(20));
        if (!marked && (int32_t)(xTaskGetTickCount() - mark_at) >= 0) {
            marked = true;
            log_stack_mark();
        }
        if (n <= 0) continue;
        // Bound on one read's output: every input byte yields at most itself, plus the bytes held
        // from earlier reads (a held "~boot" prefix is at most 5). 64 + 5 = 69, so 72.
        uint8_t fwd[sizeof(buf) + 8];
        int nf = 0;
        for (int i = 0; i < n; i++) {
            uint8_t out[8];
            int no = 0;
            br_action_t a = br_feed(&st, buf[i], out, &no);
            if (a == BR_BOOT || a == BR_RUN) {
                if (nf) { uart_write_bytes(BR_UART, fwd, nf); nf = 0; }
                if (a == BR_BOOT) enter_loader(); else { leave_loader(); log_stack_mark(); }
                continue;
            }
            memcpy(fwd + nf, out, no);
            nf += no;
        }
        if (nf) uart_write_bytes(BR_UART, fwd, nf);
    }
}

static void uart_to_usb(void *arg) {
    uint8_t buf[128];
    for (;;) {
        int n = uart_read_bytes(BR_UART, buf, 1, pdMS_TO_TICKS(20));  // first byte, then what's buffered
        if (n != 1) continue;
        size_t more = 0;
        uart_get_buffered_data_len(BR_UART, &more);
        if (more > sizeof(buf) - 1) more = sizeof(buf) - 1;
        if (more) {
            int m = uart_read_bytes(BR_UART, buf + 1, more, 0);
            if (m > 0) n += m;
        }
        usb_serial_jtag_write_bytes(buf, n, pdMS_TO_TICKS(20));
    }
}

void esp_bridge_start(void) {
    gpio_config_t od = {
        .pin_bit_mask = (1ULL << PIN_ESP_EN) | (1ULL << PIN_ESP_IO0),
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
    };
    gpio_set_level(PIN_ESP_EN, 1);
    gpio_set_level(PIN_ESP_IO0, 1);
    ESP_ERROR_CHECK(gpio_config(&od));

    usb_serial_jtag_driver_config_t uc = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    uc.rx_buffer_size = BR_USB_RX_BUF;
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&uc));
    usb_serial_jtag_vfs_use_driver();  // printf/logs share the driver with the bridge

    uart_config_t cfg = {
        .baud_rate = BR_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(BR_UART, 1024, 1024, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(BR_UART, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(BR_UART, BR_TX_PIN, BR_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    xTaskCreate(usb_to_uart, "br_in", 4096, NULL, 5, NULL);
    xTaskCreate(uart_to_usb, "br_out", 3072, NULL, 5, NULL);
    ESP_LOGI(TAG, "ESP32 console on UART1 TX=%d RX=%d @ %d; EN GPIO%d, IO0 GPIO%d; USB RX buffer %d B, free heap %lu",
             BR_TX_PIN, BR_RX_PIN, BR_BAUD, PIN_ESP_EN, PIN_ESP_IO0, BR_USB_RX_BUF,
             (unsigned long)esp_get_free_heap_size());
}
