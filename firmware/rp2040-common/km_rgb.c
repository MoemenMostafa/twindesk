#include "km_rgb.h"

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/structs/sio.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

// 1/16 brightness: the LED sits right under the board's window and full scale is glaring.
#define KM_RGB_SHIFT 4

static uint32_t s_mask;
static uint32_t s_t0h, s_t0l, s_t1h, s_t1l;
static uint32_t s_last = 0xFFFFFFFFu;
static absolute_time_t s_ready_at;

void km_rgb_init(unsigned pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 0);
    s_mask = 1u << pin;
    // WS2812B: 0 = 0.35 us high + 0.9 us low, 1 = 0.7 us high + 0.55 us low.
    // Loop overhead (~10 cycles) is taken off the low times, which have the most slack.
    uint32_t mhz = clock_get_hz(clk_sys) / 1000000u;
    s_t0h = 350u * mhz / 1000u;
    s_t1h = 700u * mhz / 1000u;
    s_t0l = 900u * mhz / 1000u - 10u;
    s_t1l = 550u * mhz / 1000u - 10u;
    s_ready_at = make_timeout_time_ms(1);
}

static void __no_inline_not_in_flash_func(send_grb)(uint32_t grb) {
    uint32_t irq = save_and_disable_interrupts();
    for (int i = 23; i >= 0; i--) {
        bool one = (grb >> i) & 1u;
        sio_hw->gpio_set = s_mask;
        busy_wait_at_least_cycles(one ? s_t1h : s_t0h);
        sio_hw->gpio_clr = s_mask;
        busy_wait_at_least_cycles(one ? s_t1l : s_t0l);
    }
    restore_interrupts(irq);
}

void km_rgb_set(uint8_t r, uint8_t g, uint8_t b) {
    uint32_t grb = ((uint32_t)(g >> KM_RGB_SHIFT) << 16) | ((uint32_t)(r >> KM_RGB_SHIFT) << 8) | (b >> KM_RGB_SHIFT);
    // Same colour, or the LED still latching the previous frame (needs > 280 us low): try next call.
    if (grb == s_last || !time_reached(s_ready_at)) return;
    send_grb(grb);
    s_last = grb;
    s_ready_at = make_timeout_time_ms(1);
}
