// Edge KM Switch rev D, DevKit build (step 3 of firmware/esp32-revd/README.md).
// One ESP32: Bluetooth host for the keyboard and mouse (esp32-bt), switching logic (km_core), and a BLE
// keyboard + mouse ("Edge KM") to PC 1 and PC 2 at the same time (hogp).
// BOOT button: short press switches PC, hold 2 s pairs a keyboard/mouse. The serial console has
// test commands (? for the list).

#include <math.h>
#include <stdio.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_bt_api.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bt_gap.h"
#include "bt_hid.h"
#include "devices.h"
#include "hogp.h"
#include "km_core.h"
#include "km_glue.h"
#include "link.h"
#include "nvs_flash.h"

static const char *TAG = "main";
#define BOOT_BTN GPIO_NUM_0
#define XY_MAX 32767

#define s_active ((int)km_core_active())  // test input goes to the active PC

static void ms(int n) { vTaskDelay(pdMS_TO_TICKS(n)); }

// bt_gap.c owns the BLE GAP callback; it passes every event here first.
void bt_gap_ble_hook(esp_gap_ble_cb_event_t e, esp_ble_gap_cb_param_t *p) { hogp_gap_event(e, p); }

static void select_host(int h) {
    km_glue_lock();
    km_core_switch((uint8_t)h);  // cursor to the centre of the new PC's screen
    km_glue_unlock();
    printf("active PC: %d (%s)\n", h + 1, hogp_ready(h) ? "ready" : "not connected");
}

/* ------------------------------------------------------------------ tests */
static void key_tap(uint8_t mods, uint8_t key) {
    uint8_t k[6] = {key};
    hogp_kbd(s_active, mods, k);
    ms(12);
    uint8_t none[6] = {0};
    hogp_kbd(s_active, 0, none);
    ms(12);
}

static void type_text(const char *s) {
    for (; *s; s++) {
        char c = *s;
        if (c >= 'a' && c <= 'z') key_tap(0, 0x04 + c - 'a');
        else if (c >= 'A' && c <= 'Z') key_tap(0x02, 0x04 + c - 'A');
        else if (c >= '1' && c <= '9') key_tap(0, 0x1E + c - '1');
        else if (c == '0') key_tap(0, 0x27);
        else if (c == ' ') key_tap(0, 0x2C);
        else if (c == '\n') key_tap(0, 0x28);
    }
}

static void circle(void) {
    for (int i = 0; i <= 200; i++) {
        float t = i * 2 * (float)M_PI / 200;
        hogp_abs(s_active, 0, XY_MAX / 2 + 8000 * cosf(t), XY_MAX / 2 + 8000 * sinf(t), 0, 0);
        ms(10);
    }
}

static void sweep(void) {  // centre to the right edge and back: checks the absolute range
    for (int x = XY_MAX / 2; x <= XY_MAX; x += 400) { hogp_abs(s_active, 0, x, XY_MAX / 2, 0, 0); ms(10); }
    hogp_abs(s_active, 0, XY_MAX, XY_MAX / 2, 0, 0);
    ms(500);
    for (int x = XY_MAX; x >= XY_MAX / 2; x -= 400) { hogp_abs(s_active, 0, x, XY_MAX / 2, 0, 0); ms(10); }
}

static void rel_square(void) {
    const int8_t d[4][2] = {{4, 0}, {0, 4}, {-4, 0}, {0, -4}};
    for (int s = 0; s < 4; s++)
        for (int i = 0; i < 50; i++) { hogp_rel(s_active, 0, d[s][0], d[s][1], 0, 0); ms(10); }
}

// Rate test: 1000 small absolute moves, one every `period` ms. Watch on the PC with
// `sudo libinput debug-events` or evtest: gaps between events show stalls.
static void rate_test(int period) {
    int64_t t0 = esp_timer_get_time(), worst = 0, prev = t0;
    for (int i = 0; i < 1000; i++) {
        hogp_abs(s_active, 0, XY_MAX / 2 + ((i & 1) ? 200 : -200), XY_MAX / 2, 0, 0);
        int64_t now = esp_timer_get_time();
        if (now - prev > worst) worst = now - prev;
        prev = now;
        ms(period);
    }
    printf("rate test: 1000 reports in %lld ms, worst gap on this side %lld ms\n",
           (esp_timer_get_time() - t0) / 1000, worst / 1000);
    hogp_status();
}

static void help(void) {
    printf("\nEdge KM rev D. Active PC: %d, %d keyboard/mouse stored\n"
           "  1 / 2   switch to PC 1 / PC 2 (BOOT: short press toggles, hold 2 s pairs)\n"
           "  P       pair a keyboard/mouse (put it in pairing mode first)\n"
           "  F       forget all keyboards/mice\n"
           "  t       type 'hello edge km'\n"
           "  c       absolute circle      x  sweep to the right edge\n"
           "  r       relative square      w  scroll wheel\n"
           "  v       volume up (media key)\n"
           "  q / Q   rate test at 10 ms / 7.5 ms -> 8 ms\n"
           "  s       status               f  forget all PCs (then re-pair)\n"
           "  p       list paired PCs      d<n> forget paired PC n\n",
           s_active + 1, devices_count());
}

static void console_task(void *arg) {
    uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0);
    help();
    for (;;) {
        uint8_t c;
        if (uart_read_bytes(UART_NUM_0, &c, 1, pdMS_TO_TICKS(50)) != 1) continue;
        switch (c) {
        case 'P': bt_hid_request_pair(); printf("pairing: scanning %d s\n", CONFIG_KM_PAIR_SCAN_SECONDS); break;
        case 'F': bt_hid_request_forget(); break;
        case '1': select_host(0); break;
        case '2': select_host(1); break;
        case 't': type_text("hello edge km"); break;
        case 'c': circle(); break;
        case 'x': sweep(); break;
        case 'r': rel_square(); break;
        case 'w': for (int i = 0; i < 5; i++) { hogp_abs(s_active, 0, XY_MAX / 2, XY_MAX / 2, -1, 0); ms(60); } break;
        case 'v': hogp_consumer(s_active, 0xE9); ms(20); hogp_consumer(s_active, 0); break;
        case 'q': rate_test(10); break;
        case 'Q': rate_test(8); break;
        case 's': hogp_status(); break;
        case 'f': hogp_forget_all(); break;
        case 'p': hogp_list_bonds(); break;
        case 'd': {  // d<n>: forget bond n from the 'p' list
            uint8_t n;
            if (uart_read_bytes(UART_NUM_0, &n, 1, pdMS_TO_TICKS(3000)) == 1 && n >= '0' && n <= '9') hogp_forget(n - '0');
            break;
        }
        case '?': case 'h': help(); break;
        default: break;
        }
    }
}

static void button_task(void *arg) {
    gpio_config_t io = {.pin_bit_mask = 1ULL << BOOT_BTN, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    gpio_config(&io);
    int held = 0;
    for (;;) {
        int down = !gpio_get_level(BOOT_BTN);
        if (down) {
            if (++held == 2000 / 30) { bt_hid_request_pair(); printf("pairing a keyboard/mouse\n"); }
        } else {
            if (held > 1 && held < 2000 / 30) select_host(!s_active);
            held = 0;
        }
        ms(30);
    }
}

void app_main(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    devices_init();
    // Controller + Bluedroid, Classic connectable but not discoverable (bonded keyboards reconnect
    // to us), BLE GAP callback (forwards to hogp via bt_gap_ble_hook)
    ESP_ERROR_CHECK(bt_gap_init());
    link_init(NULL);
    ESP_ERROR_CHECK(km_glue_init());   // km_core + hogp (the two PCs)
    ESP_ERROR_CHECK(bt_hid_init());    // keyboards and mice: reconnects stored ones
    ESP_LOGI(TAG, "free heap %lu bytes", (unsigned long)esp_get_free_heap_size());

    xTaskCreate(console_task, "console", 4096, NULL, 5, NULL);
    xTaskCreate(button_task, "button", 2048, NULL, 5, NULL);
}
