// Rev D glue: stands in for esp32-bt's link.c. Where rev A sent the Bluetooth host's events over
// UART to RP2040-A, here they go straight into km_core (rev A's switching logic), and km_core's
// reports go out over BLE to PC 1 (hogp slot 0) or PC 2 (slot 1).

#include "km_glue.h"
#include "sdkconfig.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bt_hid.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hogp.h"
#include "km_core.h"
#include "ptr_curves.h"
#include "nvs.h"
#include "km_proto.h"
#include "link.h"

static const char *TAG = "glue";

static SemaphoreHandle_t s_km;   // km_core is not thread-safe: BT host events, console, button, LEDs
static volatile uint8_t s_bt_state, s_bt_count;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

/* Per-PC setup, generic: any OS, any screen. The cursor is placed with absolute positions (edge
   switching needs to know where it is), so a PC never runs its own pointer acceleration; ptr_curves
   imitates it with that PC's profile (Linux/libinput, macOS, Windows or a simple curve). Each PC
   also has its screen size (the whole desktop, in its cursor units: logical pixels on GNOME and
   Windows, points on a Mac) and where wheel reports go. Set from the console (main.c), kept in NVS.
   Nothing here assumes which PC is which. */
typedef struct {
    uint8_t version;
    curve_cfg_t curve[2];
    uint8_t wheel_rel[2];  // 1: wheel and pan in the relative mouse report instead of the absolute one
    uint16_t w[2], h[2];
    int8_t pc2_side;       // +1: PC 2 is to the right of PC 1
} glue_cfg_t;

#define CFG_VERSION 1
static glue_cfg_t s_cfg;
static curve_state_t s_st[2];
static uint8_t s_st_pc = 0xFF;
// How evenly mouse reports arrive from the BT host while moving (shown with 'm', reset after).
static const uint16_t GAP_EDGES[] = {4, 8, 12, 16, 24, 32, 60};  // ms
static uint32_t s_gap[8], s_gap_max_ms;
static int64_t s_last_us;

static void cfg_default(void) {
    memset(&s_cfg, 0, sizeof(s_cfg));
    s_cfg.version = CFG_VERSION;
    for (int i = 0; i < 2; i++) {
        curve_default(&s_cfg.curve[i], CURVE_LIBINPUT);
        s_cfg.w[i] = 1920;
        s_cfg.h[i] = 1080;
    }
    s_cfg.pc2_side = +1;
}

static void cfg_load(void) {
    cfg_default();
    nvs_handle_t h;
    glue_cfg_t c;
    size_t n = sizeof(c);
    if (nvs_open("glue", NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_blob(h, "cfg", &c, &n) == ESP_OK && n == sizeof(c) && c.version == CFG_VERSION) s_cfg = c;
    nvs_close(h);
}

static void cfg_save(void) {
    nvs_handle_t h;
    if (nvs_open("glue", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "cfg", &s_cfg, sizeof(s_cfg));
    nvs_commit(h);
    nvs_close(h);
}

static void ptr_scale(int16_t *dx, int16_t *dy) {
    if (!*dx && !*dy) return;
    int64_t t = esp_timer_get_time();
    uint32_t gap = (uint32_t)((t - s_last_us) / 1000);
    s_last_us = t;
    if (gap <= 60) {
        int b = 0;
        while (b < 7 && gap >= GAP_EDGES[b]) b++;
        s_gap[b]++;
        if (gap > s_gap_max_ms) s_gap_max_ms = gap;
    }
    uint8_t pc = km_core_active();
    if (pc != s_st_pc) {  // a new PC: its curve starts fresh
        s_st_pc = pc;
        curve_reset(&s_st[pc]);
    }
    curve_apply(&s_cfg.curve[pc], &s_st[pc], t, dx, dy);
}

static uint8_t kind_by_name(const char *n) {
    if (!strncmp(n, "lin", 3)) return CURVE_LIBINPUT;
    if (!strncmp(n, "macp", 4)) return CURVE_MAC_PARAM;
    if (!strncmp(n, "mac", 3)) return CURVE_MAC_TABLE;
    if (!strncmp(n, "win", 3)) return CURVE_WINDOWS;
    if (!strncmp(n, "sim", 3)) return CURVE_SIMPLE;
    return 0xFF;
}

static void speed_step(curve_cfg_t *c, int dir) {
    static const float MAC_NOTCH[] = {0, 0.125f, 0.5f, 0.6875f, 0.875f, 1, 1.5f, 2, 2.5f, 3};  // the slider's stops
    switch (c->kind) {
    case CURVE_LIBINPUT:
        c->speed += 0.1f * dir;
        c->speed = c->speed > 1 ? 1 : c->speed < -1 ? -1 : c->speed;
        break;
    case CURVE_MAC_TABLE:
    case CURVE_MAC_PARAM: {
        int i = 0;
        while (i < 9 && MAC_NOTCH[i] < c->speed - 1e-3f) i++;  // first stop at or above
        if (dir > 0) i = (MAC_NOTCH[i] > c->speed + 1e-3f) ? i : (i < 9 ? i + 1 : 9);
        else i = i > 0 ? i - 1 : 0;
        c->speed = MAC_NOTCH[i];
        break;
    }
    default: c->speed = dir > 0 ? c->speed * 1.15f : c->speed / 1.15f; break;
    }
}

static void print_pc(int i) {
    const curve_cfg_t *c = &s_cfg.curve[i];
    printf("PC %d%s: %-18s speed %.4g%s, screen %ux%u, wheel in the %s report\n", i + 1,
           i == km_core_active() ? " (active)" : "", curve_name(c->kind), c->speed,
           c->kind == CURVE_SIMPLE ? "" : (c->kind == CURVE_LIBINPUT ? " (-1..1)" : c->kind == CURVE_WINDOWS ? " (x)" : " (0..3)"),
           s_cfg.w[i], s_cfg.h[i], s_cfg.wheel_rel[i] ? "relative" : "absolute");
    printf("      px per count at 0.25 / 1 / 3 / 8 counts/ms (8 ms reports): %.2f %.2f %.2f %.2f\n",
           curve_gain(c, 0.25, 8), curve_gain(c, 1, 8), curve_gain(c, 3, 8), curve_gain(c, 8, 8));
}

void km_glue_print(void) {
    print_pc(0);
    print_pc(1);
    printf("PC 2 is to the %s of PC 1\n", s_cfg.pc2_side > 0 ? "right" : "left");
    uint32_t n = 0;
    for (int b = 0; b < 8; b++) n += s_gap[b];
    printf("mouse report gaps while moving (%lu): <4 ms %lu, 4-8 %lu, 8-12 %lu, 12-16 %lu, 16-24 %lu, 24-32 %lu, 32-60 %lu; longest %lu ms\n",
           (unsigned long)n, (unsigned long)s_gap[0], (unsigned long)s_gap[1], (unsigned long)s_gap[2], (unsigned long)s_gap[3],
           (unsigned long)s_gap[4], (unsigned long)s_gap[5], (unsigned long)(s_gap[6] + s_gap[7]), (unsigned long)s_gap_max_ms);
    memset(s_gap, 0, sizeof(s_gap));
    s_gap_max_ms = 0;
}

// One console command line (see main.c help). Returns false if it isn't one of these.
bool km_glue_cmd(const char *line) {
    char c = line[0];
    const char *a = line + 1;
    if (c == 'D') {  // D<ms>: pointer smoothing on the C3, 0 = off
        int ms;
        if (sscanf(a, "%d", &ms) == 1) hogp_smooth(ms);
        return true;
    }
    xSemaphoreTake(s_km, portMAX_DELAY);
    int act = km_core_active();
    // optional PC number right after the letter: "o2 mac", "W1", "S2 0.6875", "L2 1440x900"
    int pc = (*a == '1' || *a == '2') ? *a++ - '1' : act;
    while (*a == ' ') a++;
    bool ok = true, save = true;
    curve_cfg_t *cv = &s_cfg.curve[pc];
    switch (c) {
    case 'm': save = false; break;
    case '+': speed_step(&s_cfg.curve[act], +1); pc = act; break;
    case '-': speed_step(&s_cfg.curve[act], -1); pc = act; break;
    case 'a': s_cfg.curve[act].accel += 0.25f; pc = act; break;
    case 'z': s_cfg.curve[act].accel = s_cfg.curve[act].accel > 0.25f ? s_cfg.curve[act].accel - 0.25f : 0; pc = act; break;
    case 'o': {  // profile: o = next one, o<pc> <linux|mac|macp|win|simple>
        uint8_t k = *a ? kind_by_name(a) : (uint8_t)((cv->kind + 1) % CURVE_KINDS);
        if (k == 0xFF) { printf("profiles: linux mac macp win simple\n"); save = false; break; }
        curve_default(cv, k);
        curve_reset(&s_st[pc]);
        break;
    }
    case 'S': {  // exact speed: S<pc> <value>
        float v;
        if (sscanf(a, "%f", &v) == 1) cv->speed = v;
        else save = false;
        break;
    }
    case 'W': s_cfg.wheel_rel[pc] ^= 1; break;
    case 'L': {  // L = show, L<pc> <w>x<h>, L< / L> = PC 2 left / right of PC 1
        unsigned w, h;
        if (*a == '<' || *a == '>') {
            s_cfg.pc2_side = *a == '>' ? +1 : -1;
            km_core_set_side(s_cfg.pc2_side);
        } else if (sscanf(a, "%ux%u", &w, &h) == 2 && w >= 100 && h >= 100 && w < 30000 && h < 30000) {
            s_cfg.w[pc] = (uint16_t)w;
            s_cfg.h[pc] = (uint16_t)h;
            km_core_set_screen((uint8_t)pc, (uint16_t)w, (uint16_t)h);
        } else {
            save = false;
        }
        break;
    }
    default: ok = false; save = false; break;
    }
    if (save) cfg_save();
    xSemaphoreGive(s_km);
    if (ok) km_glue_print();
    return ok;
}

// From the setup page on PC `pc` (0 or 1): "os linux|mac|win", "screen <w>x<h>" (its whole desktop),
// "other left|right" (where the other PC's screen is), "speed <v>" (its OS speed setting).
void km_glue_setup(int pc, const char *line) {
    if (pc < 0 || pc > 1) return;
    char cmd[48];
    const char *a = strchr(line, ' ');
    a = a ? a + 1 : "";
    ESP_LOGI(TAG, "setup from PC %d: %s", pc + 1, line);
    if (!strncmp(line, "os ", 3)) snprintf(cmd, sizeof(cmd), "o%d %s", pc + 1, a);
    else if (!strncmp(line, "screen ", 7)) snprintf(cmd, sizeof(cmd), "L%d %s", pc + 1, a);
    else if (!strncmp(line, "speed ", 6)) snprintf(cmd, sizeof(cmd), "S%d %s", pc + 1, a);
    else if (!strncmp(line, "other ", 6)) {
        bool right = !strncmp(a, "right", 5);  // PC 1 says PC 2 is right -> L>; PC 2 says PC 1 is right -> L<
        snprintf(cmd, sizeof(cmd), "L%c", (pc == 0) == right ? '>' : '<');
    } else return;
    km_glue_cmd(cmd);
}

/* ------------------------------------------------------------ km_core -> PCs (hogp) */
static void out_kbd(uint8_t pc, uint8_t mods, const uint8_t keys[6]) { hogp_kbd(pc, mods, keys); }
static void out_abs(uint8_t pc, uint8_t b, uint16_t x, uint16_t y, int8_t w, int8_t p) {
    if (pc < 2 && s_cfg.wheel_rel[pc] && (w || p)) {  // no buttons in it: those stay with the absolute mouse
        hogp_rel(pc, 0, 0, 0, w, p);
        w = p = 0;
    }
    hogp_abs(pc, b, x, y, w, p);
}
static void out_rel(uint8_t pc, uint8_t b, int8_t dx, int8_t dy, int8_t w, int8_t p) { hogp_rel(pc, b, dx, dy, w, p); }
static void out_consumer(uint8_t pc, uint16_t usage) { hogp_consumer(pc, usage); }
static void out_leds(uint8_t leds) { bt_hid_set_leds(leds); }

static void out_switch(uint8_t pc) {
    // the PC we left must not see stuck keys or buttons
    uint8_t other = pc == KM_PC1 ? KM_PC2 : KM_PC1, none[6] = {0};
    hogp_kbd(other, 0, none);
    hogp_consumer(other, 0);
    hogp_rel(other, 0, 0, 0, 0, 0);
    ESP_LOGI(TAG, "active: PC %d", pc + 1);
}

static void out_action(km_action_t a) {
    switch (a) {
    case KM_ACT_PAIR: bt_hid_request_pair(); break;
    case KM_ACT_FORGET: bt_hid_request_forget(); break;
    default: break;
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

/* ------------------------------------------------------------ BT host -> km_core (link.h API) */
void link_init(link_frame_cb_t on_frame) { (void)on_frame; }

void link_send(uint8_t type, const void *payload, uint8_t len) {
    const uint8_t *p = payload;
    uint32_t now = now_ms();
    xSemaphoreTake(s_km, portMAX_DELAY);
    switch (type) {
    case KM_T_KBD:
        if (len >= 8) km_core_kbd(p[0], p[1], &p[2], now);
        break;
    case KM_T_MOUSE:
        if (len >= 8) {
            int16_t dx = km_get16s(&p[2]), dy = km_get16s(&p[4]);
            if (!km_core_game()) ptr_scale(&dx, &dy);
            km_core_mouse(p[0], p[1], dx, dy, (int8_t)p[6], (int8_t)p[7]);
        }
        break;
    case KM_T_CONSUMER:
        if (len >= 3) km_core_consumer(p[0], km_get16u(&p[1]));
        break;
    case KM_T_SRC_GONE:
        if (len >= 1) km_core_src_gone(p[0]);
        break;
    default:
        break;
    }
    xSemaphoreGive(s_km);
}

void link_send_status(uint8_t state, uint8_t count) {
    static const char *names[] = {"idle", "pairing", "paired", "pair failed"};
    s_bt_state = state;
    s_bt_count = count;
    ESP_LOGI(TAG, "keyboards/mice: %s, %d connected", state < 4 ? names[state] : "?", count);
}

/* ------------------------------------------------------------ PCs -> km_core */
static void on_pc_leds(int host, uint8_t leds) {
    if (host < 0) return;
    xSemaphoreTake(s_km, portMAX_DELAY);
    km_core_pc_leds((uint8_t)host, leds);
    xSemaphoreGive(s_km);
}

// A PC that isn't connected and encrypted is never switched to.
static void ready_task(void *arg) {
    bool last[2] = {false, false};
    for (;;) {
        for (int pc = 0; pc < 2; pc++) {
            bool r = hogp_ready(pc);
            if (r != last[pc]) {
                last[pc] = r;
                km_glue_lock();
                km_core_set_ready((uint8_t)pc, r);
                km_glue_unlock();
                ESP_LOGI(TAG, "PC %d %s", pc + 1, r ? "ready" : "gone");
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void km_glue_lock(void) { xSemaphoreTake(s_km, portMAX_DELAY); }
void km_glue_unlock(void) { xSemaphoreGive(s_km); }
uint8_t km_glue_bt_state(void) { return s_bt_state; }

esp_err_t km_glue_init(void) {
    s_km = xSemaphoreCreateMutex();
    // hogp first: km_core_set_ready() may switch PC, and a switch sends release reports
    esp_err_t err = hogp_init(on_pc_leds);
    if (err != ESP_OK) return err;
#if !CONFIG_KM_PCS_VIA_C3
    hogp_set_setup_cb(km_glue_setup);  // one chip: the setup page's writes land here directly
#endif
    cfg_load();
    static km_layout_t lay;
    lay = KM_LAYOUT_DEFAULT;
    lay.pc2_side = s_cfg.pc2_side;
    for (int i = 0; i < 2; i++) {
        lay.w[i] = s_cfg.w[i];
        lay.h[i] = s_cfg.h[i];
    }
    lay.speed = 1.0f;  // acceleration is done here (ptr_curves), not in km_core
    lay.accel = 0.0f;
    km_core_init(&lay, &OUT);
    km_core_set_ready(KM_PC1, false);
    km_core_set_ready(KM_PC2, false);
    xTaskCreate(ready_task, "pc_ready", 2560, NULL, 4, NULL);
    return ESP_OK;
}
