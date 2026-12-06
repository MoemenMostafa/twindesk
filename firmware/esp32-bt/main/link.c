#include "link.h"

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "link";

#if CONFIG_KM_TARGET_BREADBOARD
#define LINK_UART   UART_NUM_2
#define LINK_TX_PIN 17
#define LINK_RX_PIN 16
#elif CONFIG_KM_TARGET_C3ZERO
// The pins marked TX / RX on the board. Console is on the native USB port, so UART0 is free.
#define LINK_UART   UART_NUM_0
#define LINK_TX_PIN 21
#define LINK_RX_PIN 20
#if CONFIG_ESP_CONSOLE_UART
#error "KM_TARGET_C3ZERO uses UART0 for the link: set CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y (sdkconfig.defaults.esp32c3)"
#endif
#else // CONFIG_KM_TARGET_BOARD
#define LINK_UART   UART_NUM_0
#define LINK_TX_PIN 1
#define LINK_RX_PIN 3
#if !CONFIG_ESP_CONSOLE_NONE
#warning "KM_TARGET_BOARD uses UART0 for the link: set CONFIG_ESP_CONSOLE_NONE=y (see sdkconfig.defaults)"
#endif
#endif

static SemaphoreHandle_t s_tx_mtx;
static link_frame_cb_t s_cb;

void link_send(uint8_t type, const void *payload, uint8_t len) {
    uint8_t buf[KM_MAX_FRAME];
    size_t n = km_encode(type, payload, len, buf);
    if (!n) return;
    xSemaphoreTake(s_tx_mtx, portMAX_DELAY);
    uart_write_bytes(LINK_UART, buf, n); // copies into the driver TX ring buffer
    xSemaphoreGive(s_tx_mtx);
}

void link_send_status(uint8_t state, uint8_t count) {
    uint8_t p[2] = {state, count};
    link_send(KM_T_BT_STATUS, p, sizeof(p));
}

static void rx_task(void *arg) {
    static km_decoder_t dec;
    uint8_t buf[64];
    km_decoder_init(&dec);
    for (;;) {
        int n = uart_read_bytes(LINK_UART, buf, sizeof(buf), pdMS_TO_TICKS(50));
        for (int i = 0; i < n; i++) {
            if (km_decoder_push(&dec, buf[i]) && s_cb) s_cb(&dec.f);
        }
    }
}

void link_init(link_frame_cb_t on_frame) {
    s_cb = on_frame;
    s_tx_mtx = xSemaphoreCreateMutex();

    const uart_config_t cfg = {
        .baud_rate = KM_LINK_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(LINK_UART, 1024, 2048, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(LINK_UART, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(LINK_UART, LINK_TX_PIN, LINK_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_LOGI(TAG, "link on UART%d TX=%d RX=%d @ %u", (int)LINK_UART, LINK_TX_PIN, LINK_RX_PIN, (unsigned)KM_LINK_BAUD);

    xTaskCreate(rx_task, "km_link_rx", 3072, NULL, 10, NULL);
}
