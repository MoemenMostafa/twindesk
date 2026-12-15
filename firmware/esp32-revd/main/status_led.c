// Two status LEDs (PC 1, PC 2). status_led_bits is pure and host-tested (tests/test_led.c); the task
// that drives the pins is ESP-IDF only.
#include "status_led.h"

uint8_t status_led_bits(int active, uint8_t ready_bits, bool pairing, bool notice, bool status_seen, uint32_t now_ms) {
    if (pairing) return (now_ms % 500) < 250 ? 0x3 : 0x0;
    if (active < 0 || active > 1) return 0;
    if (notice) return (now_ms % 200) < 100 ? (uint8_t)(1u << active) : 0;
    if (!status_seen) return 0;
    return (ready_bits >> active) & 1 ? (uint8_t)(1u << active) : 0;
}

#ifdef ESP_PLATFORM
#include "sdkconfig.h"

#if CONFIG_KM_STATUS_LEDS
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bt_hid.h"
#include "hogp.h"
#include "km_core.h"

static volatile int64_t s_notice_until;  // esp_timer time; 0 = none

void status_led_notice(uint32_t ms) { s_notice_until = esp_timer_get_time() + (int64_t)ms * 1000; }

static void led_task(void *arg) {
    const gpio_num_t pins[2] = {CONFIG_KM_LED_PC1_GPIO, CONFIG_KM_LED_PC2_GPIO};
    for (int i = 0; i < 2; i++) {
        gpio_reset_pin(pins[i]);
        gpio_set_direction(pins[i], GPIO_MODE_OUTPUT);
        gpio_set_level(pins[i], 0);
    }
    for (;;) {
        uint8_t ready = (hogp_ready(0) ? 1 : 0) | (hogp_ready(1) ? 2 : 0);
        int64_t now = esp_timer_get_time();
        uint8_t bits = status_led_bits((int)km_core_active(), ready, bt_hid_is_pairing(), now < s_notice_until,
                                       pclink_status_seen(), (uint32_t)(now / 1000));
        for (int i = 0; i < 2; i++) gpio_set_level(pins[i], (bits >> i) & 1);
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void status_led_start(void) {
    xTaskCreate(led_task, "status_led", 2048, NULL, 3, NULL);
}
#else
void status_led_start(void) {}
void status_led_notice(uint32_t ms) { (void)ms; }
#endif
#endif
