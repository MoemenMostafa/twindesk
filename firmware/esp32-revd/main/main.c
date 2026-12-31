// Twindesk rev D, DevKit build (step 3 of firmware/esp32-revd/README.md).
// One ESP32: Bluetooth host for the keyboard and mouse (esp32-bt), switching logic (km_core), and a BLE
// keyboard + mouse ("Twindesk") to PC 1 and PC 2 at the same time (hogp).
// BOOT button: short press switches PC, hold 2 s pairs a keyboard/mouse. The serial console has
// test commands (? for the list).

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_bt_api.h"
#include "esp_hidh.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bt_gap.h"
#include "bt_hid.h"
#include "dev_watch.h"
#include "devices.h"
#include "hogp.h"
#include "idle_power.h"
#if CONFIG_KM_PCS_VIA_C3
#include "setup_dev.h"
#endif
#include "status_led.h"
#include "km_core.h"
#include "km_glue.h"
#include "link.h"
#include "nvs_flash.h"

static const char *TAG = "main";
#define BOOT_BTN GPIO_NUM_0
#define XY_MAX 32767

#define s_active ((int)km_core_active())  // test input goes to the active PC

static void ms(int n) { vTaskDelay(pdMS_TO_TICKS(n)); }

#if CONFIG_KM_PCS_VIA_C3
// Needs firmware/patches/esp-idf-5.5.6-peer-conn-params-hook.patch applied to ESP-IDF (without it this
// is never called and the stack applies whatever a device asks). Every BLE link on this chip is a
// keyboard or mouse. The iClever mouse asks for 48 skippable events and uses them while moving
// (reports 16-60 ms apart); refused, it disconnects after ~7 tries. So tell it yes but apply
// 7.5-11.25 ms with no skipping.
static volatile uint32_t s_rewritten;
uint8_t l2cble_peer_conn_params_hook(uint8_t *bda, uint16_t *min_int, uint16_t *max_int, uint16_t *latency,
                                     uint16_t *timeout) {
    if (*latency > 0 || *min_int > 9 || *max_int > 9) {
        if (++s_rewritten <= 5 || s_rewritten % 50 == 0)
            ESP_LOGI("main", "input %02x:%02x:%02x:%02x:%02x:%02x asked for %.2f ms with %u skippable: applying 7.5-11.25 ms, none (%lu so far)",
                     bda[0], bda[1], bda[2], bda[3], bda[4], bda[5], *min_int * 1.25f, *latency,
                     (unsigned long)s_rewritten);
        *min_int = 6;
        *max_int = 9;
        *latency = 0;
        if (*timeout < 100) *timeout = 300;
    }
    return 1;
}
#endif

// bt_gap.c owns the BLE GAP callback; it passes every event here first.
void bt_gap_ble_hook(esp_gap_ble_cb_event_t e, esp_ble_gap_cb_param_t *p) {
#if CONFIG_KM_PCS_VIA_C3
    static esp_bd_addr_t who;
    static int asks;
    // Only the keyboard/mouse use this radio now. A BLE mouse picks its own link (the iClever asks
    // for 8.75 ms with 48 skippable check-ins and uses them while moving: reports came 16-60 ms apart,
    // felt as stutter). The stack always accepts its request, so put 7.5-11.25 ms, no skipping, back
    // each time it changes it, up to 6 times per link (a device that keeps asking wins in the end).
    if (e == ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT) {
        const uint8_t *b = p->update_conn_params.bda;
        ESP_LOGI("main", "input %02x:%02x:%02x:%02x:%02x:%02x: interval %.2f ms, latency %d, timeout %d ms",
                 b[0], b[1], b[2], b[3], b[4], b[5], p->update_conn_params.conn_int * 1.25f,
                 p->update_conn_params.latency, p->update_conn_params.timeout * 10);
        if (memcmp(who, b, 6)) {
            memcpy(who, b, 6);
            asks = 0;
        }
        bool slow = p->update_conn_params.conn_int > 9 || p->update_conn_params.latency > 0;
        if (slow && asks < 6) {
            asks++;
            esp_ble_conn_update_params_t cp = {.min_int = 6, .max_int = 9, .latency = 0, .timeout = 300};
            memcpy(cp.bda, b, 6);
            esp_ble_gap_update_conn_params(&cp);
            ESP_LOGI("main", "  asked for 7.5-11.25 ms, no skipping (%d of 6)", asks);
        }
    } else if (e == ESP_GAP_BLE_AUTH_CMPL_EVT) {
        memset(who, 0, sizeof(who));  // a new link: start counting again
    }
#endif
    hogp_gap_event(e, p);
#if CONFIG_KM_PCS_VIA_C3
    setup_dev_gap_event(e, p);
#endif
}

#if !CONFIG_KM_PCS_VIA_C3
// One chip: a PC's pairing request follows hogp's rules; a keyboard's or mouse's is accepted there.
bool bt_gap_ble_sec_req_hook(uint8_t *bda) {
    hogp_sec_req(bda);
    return true;
}
#endif

#if CONFIG_KM_PCS_VIA_C3
// Bluedroid internal (stack/btm/btm_acl.c); ESP-IDF has no public API to forbid sniff on one link.
extern uint8_t BTM_SetLinkPolicy(uint8_t *remote_bda, uint16_t *settings);
#define HCI_ENABLE_MASTER_SLAVE_SWITCH 0x0001
// Also Bluedroid internal: HCI QoS Setup. With a latency of 2.5 ms the controller polls the mouse at
// least that often, so a report waits at most 2.5 ms for its turn instead of the default poll interval.
typedef struct {
    uint8_t qos_flags, service_type;
    uint32_t token_rate, token_bucket_size, peak_bandwidth, latency, delay_variation;
} flow_spec_t;  // FLOW_SPEC (stack/bt_types.h)
typedef struct {
    flow_spec_t flow;
    uint16_t handle;
    uint8_t status;
    uint8_t rem_bda[6];
} qos_cmpl_t;  // tBTM_QOS_SETUP_CMPL
extern uint8_t BTM_SetQoS(uint8_t *bd, flow_spec_t *flow, void (*cb)(void *));
static void qos_done(void *p) {
    const qos_cmpl_t *q = p;
    static uint32_t n;  // asked for again after each power saving: log the first few
    if (++n <= 5 || q->status) ESP_LOGI("main", "mouse QoS: status %d, latency %lu us", q->status, (unsigned long)q->flow.latency);
}

// Power saving (sniff mode) for Classic keyboards and mice. In use none: a Classic mouse in sniff
// (8.75 ms) reached us unevenly: 25 % of its reports more than 15 ms apart, felt as stutter on Linux
// (and lag on the Mac, which smooths it); a Classic keyboard in sniff (22.5 ms) typed with visible lag
// on both PCs (bench, 2026-12-13; same lag next to the board, gone without sniff). But always awake
// drained their batteries (owner, 2026-12-30). So a device may sniff once nothing has come from it for
// IP_IDLE_MS, and its first input ends that. idle_power.c decides; everything that touches Bluedroid's
// power manager runs in its own BTU task (power_step), which isn't locked against other tasks.
typedef struct {
    uint16_t max, min, attempt, timeout;  // slots of 0.625 ms
    uint8_t mode;
} pm_pwr_md_t;  // tBTM_PM_PWR_MD
extern uint8_t BTM_SetPowerMode(uint8_t pm_id, uint8_t *bda, pm_pwr_md_t *mode);
extern uint8_t BTM_ReadPowerMode(uint8_t *bda, uint8_t *mode);
extern void *btu_get_current_thread(void);
extern bool osi_thread_post(void *thread, void (*func)(void *), void *context, int queue_idx, uint32_t timeout);
#define PM_SET_ONLY_ID 0x80
#define PM_FORCE       0x10
#define PM_ACTIVE      0
#define PM_SNIFF       2
#define HCI_ENABLE_SNIFF_MODE 0x0004

static portMUX_TYPE s_ip_mux = portMUX_INITIALIZER_UNLOCKED;  // s_ip, s_ip_link's bda and mouse
static idle_dev_t s_ip[DEV_MAX];
static struct {
    uint8_t bda[6];
    bool mouse;
    bool may_sniff;    // the link policy as last set
    bool slept;        // was in sniff since the policy allowed it
    volatile bool sniffing;
    volatile uint32_t naps;
} s_ip_link[DEV_MAX];
static volatile uint32_t s_ip_idle_ms = IP_IDLE_MS;  // console I<seconds>
static volatile uint32_t s_ip_settle;                // look at the links every 100 ms until then
static volatile bool s_ip_posted;

static uint32_t ip_now(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static void mouse_qos(uint8_t *b) {
    flow_spec_t f = {.service_type = 2 /* guaranteed */, .token_rate = 1000, .peak_bandwidth = 0,
                     .latency = 2500, .delay_variation = 0xFFFFFFFF};
    BTM_SetQoS(b, &f, qos_done);
}

static void power_step(void *arg) {  // in the BTU task
    (void)arg;
    s_ip_posted = false;
    for (int i = 0; i < DEV_MAX; i++) {
        uint8_t b[6], raw;
        taskENTER_CRITICAL(&s_ip_mux);
        bool open = s_ip[i].open, mouse = s_ip_link[i].mouse;
        memcpy(b, s_ip_link[i].bda, 6);
        taskEXIT_CRITICAL(&s_ip_mux);
        if (!open || BTM_ReadPowerMode(b, &raw) != 0) continue;
        idle_mode_t mode = raw == PM_ACTIVE ? IP_ACTIVE : raw == PM_SNIFF ? IP_SNIFF : IP_CHANGING;
        taskENTER_CRITICAL(&s_ip_mux);
        idle_do_t todo = idle_step(&s_ip[i], mode);
        bool saving = s_ip[i].saving;
        taskEXIT_CRITICAL(&s_ip_mux);
        if (mode == IP_SNIFF && !s_ip_link[i].sniffing) s_ip_link[i].naps++;
        s_ip_link[i].sniffing = mode == IP_SNIFF;
        if (mode == IP_SNIFF) s_ip_link[i].slept = true;
        if (saving && !s_ip_link[i].may_sniff) {  // before asking; the device may also ask by itself
            uint16_t policy = HCI_ENABLE_MASTER_SLAVE_SWITCH | HCI_ENABLE_SNIFF_MODE;
            BTM_SetLinkPolicy(b, &policy);
            s_ip_link[i].may_sniff = true;
        }
        if (todo == IP_ASK_SNIFF) {
            pm_pwr_md_t md = {.max = 36, .min = 18, .attempt = 4, .timeout = 1, .mode = PM_SNIFF | PM_FORCE};  // 11-22.5 ms
            BTM_SetPowerMode(PM_SET_ONLY_ID, b, &md);
        } else if (todo == IP_END_SNIFF) {
            pm_pwr_md_t md = {.mode = PM_ACTIVE | PM_FORCE};
            BTM_SetPowerMode(PM_SET_ONLY_ID, b, &md);
        } else if (!saving && mode == IP_ACTIVE && s_ip_link[i].may_sniff) {  // awake again
            uint16_t policy = HCI_ENABLE_MASTER_SLAVE_SWITCH;
            BTM_SetLinkPolicy(b, &policy);
            if (mouse && s_ip_link[i].slept) mouse_qos(b);
            s_ip_link[i].may_sniff = s_ip_link[i].slept = false;
        }
    }
}

static void power_post(void) {
    if (s_ip_posted) return;
    s_ip_posted = true;
    void *btu = btu_get_current_thread();
    if (!btu || !osi_thread_post(btu, power_step, NULL, 0, 0)) s_ip_posted = false;  // the timer tries again
}

static void power_tick(void *arg) {  // every 100 ms
    (void)arg;
    static int n;
    uint32_t now = ip_now(), idle = s_ip_idle_ms;
    bool changed = false;
    taskENTER_CRITICAL(&s_ip_mux);
    for (int i = 0; i < DEV_MAX; i++) changed |= idle_tick(&s_ip[i], now, idle);
    taskEXIT_CRITICAL(&s_ip_mux);
    if (changed) s_ip_settle = now + 3000;
    if ((int32_t)(s_ip_settle - now) > 0 || ++n % 10 == 0) power_post();
}

void bt_hid_input_hook(int slot, bool held) {
    uint32_t now = ip_now();
    taskENTER_CRITICAL(&s_ip_mux);
    bool wake = idle_input(&s_ip[slot], held, now);
    taskEXIT_CRITICAL(&s_ip_mux);
    if (!wake) return;
    s_ip_settle = now + 3000;
    power_post();
}

void bt_hid_close_hook(int slot) {
    taskENTER_CRITICAL(&s_ip_mux);
    idle_close(&s_ip[slot]);
    taskEXIT_CRITICAL(&s_ip_mux);
    s_ip_link[slot].sniffing = false;
}

static void power_print(void) {
    for (int i = 0; i < DEV_MAX; i++)
        if (s_ip[i].open)
            printf("  %s (slot %d): %s, saved power %lu times\n", s_ip_link[i].mouse ? "mouse" : "keyboard", i,
                   s_ip_link[i].sniffing ? "saving power" : "awake", (unsigned long)s_ip_link[i].naps);
}

// Only the mouse gets the 2.5 ms polling QoS; keyboards the default polling.
void bt_hid_open_hook(int slot, const uint8_t bda[6], uint8_t transport, bool kbd_leds) {
    if (transport != ESP_HID_TRANSPORT_BT) return;
    uint16_t policy = HCI_ENABLE_MASTER_SLAVE_SWITCH;
    uint8_t b[6];
    memcpy(b, bda, 6);
    uint8_t st = BTM_SetLinkPolicy(b, &policy);
    ESP_LOGI("main", "%s %02x:%02x:%02x:%02x:%02x:%02x: sniff mode off while in use (%d)", kbd_leds ? "keyboard" : "mouse",
             b[0], b[1], b[2], b[3], b[4], b[5], st);
    if (!kbd_leds) mouse_qos(b);
    taskENTER_CRITICAL(&s_ip_mux);
    memcpy(s_ip_link[slot].bda, b, 6);
    s_ip_link[slot].mouse = !kbd_leds;
    s_ip_link[slot].may_sniff = s_ip_link[slot].slept = s_ip_link[slot].sniffing = false;
    idle_open(&s_ip[slot], ip_now());
    taskEXIT_CRITICAL(&s_ip_mux);
}
#endif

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
    printf("\nTwindesk rev D. Active PC: %d, %d keyboard/mouse stored\n"
           "  1 / 2   switch to PC 1 / PC 2 (BOOT: short press toggles, hold 2 s pairs)\n"
           "  P       pair a keyboard/mouse (put it in pairing mode first)   B / C  same, BLE / Classic side only\n"
           "          P also lets a new PC pair on a PC slot that isn't connected, for 2 minutes\n"
           "  F       forget all keyboards/mice\n"
           "  t       type 'hello twindesk'\n"
           "  c       absolute circle      x  sweep to the right edge\n"
           "  r       relative square      w  scroll wheel\n"
           "  v       volume up (media key)\n"
           "  q / Q   rate test at 10 ms / 7.5 ms -> 8 ms\n"
           "  s       status + devices     f  forget all PCs (then re-pair)\n"
           "  p       list paired PCs      d<n> forget paired PC n\n"
           "  X<n>    forget keyboard/mouse slot n\n"
           "  Per PC (n = 1 or 2, default the active PC; kept across restarts):\n"
           "  m       show the setup       + / -  speed of the active PC's profile\n"
           "  o<n> <linux|mac|macp|win|simple>  OS profile (o alone: next one)\n"
           "  S<n> <v>  exact speed: linux -1..1, mac = `defaults read -g com.apple.mouse.scaling`\n"
           "  L<n> <w>x<h>  screen (whole desktop, logical px / Mac points)   L< / L>  PC 2 left / right, L? learn it\n"
           "  W<n>    wheel in the relative / absolute report   a / z  simple curve acceleration\n"
           "  K<n>    swap Alt and Win/Cmd on PC n (on by default with a macOS profile)\n"
           "  R<n>    relative pointer on PC n (default; abs = the switch places the cursor), R<n> rel / abs\n"
           "  N!      back to a new switch's PC settings (OS, side, screens, pointer); pairings stay\n"
           "  Y<pc> us|de  that PC's keyboard layout, for what Right Ctrl + S types\n"
           "  u       set up the active PC: its helper's install command, or the setup page (= Right Ctrl + S)\n"
           "  D<ms>   relative pointer smoothing on the C3 (20 = default, 0 = off; until it restarts)\n"
           "  E<ms> <px>  the shared edge: cursor rests <ms> there, then a push of <px> crosses (until restart)\n",
           s_active + 1, devices_count());
#if CONFIG_KM_PCS_VIA_C3
    printf("  I<s>    a Classic keyboard/mouse may save power after <s> seconds without input (10 = default, 0 = never; until restart)\n");
    printf("  T<n> <kb>  test: a made-up clipboard text of <kb> KB as if copied on PC n (0 = 100 bytes)\n");
#endif
}

static void console_task(void *arg) {
    uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0);
    help();
    for (;;) {
        uint8_t c;
        if (uart_read_bytes(UART_NUM_0, &c, 1, pdMS_TO_TICKS(50)) != 1) continue;
        switch (c) {
        case 'C': bt_gap_classic_only = true; bt_hid_request_pair(); printf("pairing a Classic keyboard/mouse only: scanning %d s\n", CONFIG_KM_PAIR_SCAN_SECONDS); break;
        case 'B': bt_gap_ble_only = true; bt_hid_request_pair(); printf("pairing a BLE keyboard/mouse only: scanning %d s\n", CONFIG_KM_PAIR_SCAN_SECONDS); break;
        case 'P': bt_hid_request_pair(); hogp_pair_window(KM_PC_PAIR_SECONDS);
                  printf("pairing: scanning %d s; a new PC may pair for %d s\n", CONFIG_KM_PAIR_SCAN_SECONDS, KM_PC_PAIR_SECONDS); break;
        case 'F': bt_hid_request_forget(); break;
        case '1': select_host(0); break;
        case '2': select_host(1); break;
        case 't': type_text("hello twindesk"); break;
        case 'c': circle(); break;
        case 'x': sweep(); break;
        case 'r': rel_square(); break;
        case 'w': for (int i = 0; i < 5; i++) { hogp_abs(s_active, 0, XY_MAX / 2, XY_MAX / 2, -1, 0); ms(60); } break;
        case 'v': hogp_consumer(s_active, 0xE9); ms(20); hogp_consumer(s_active, 0); break;
        case 'q': rate_test(10); break;
        case 'Q': rate_test(8); break;
        case 's':
            hogp_status();
            km_glue_signal_print();
            dev_watch_print();
#if CONFIG_KM_PCS_VIA_C3
            power_print();
#endif
            break;
#if CONFIG_KM_PCS_VIA_C3
        case 'I': {  // I<seconds>
            char l[8] = {0};
            int n = 0;
            uint8_t ch;
            while (n < (int)sizeof(l) - 1 && uart_read_bytes(UART_NUM_0, &ch, 1, pdMS_TO_TICKS(400)) == 1 && ch >= '0' && ch <= '9')
                l[n++] = (char)ch;
            if (n) s_ip_idle_ms = (uint32_t)atoi(l) * 1000;
            printf("Classic keyboard/mouse: power saving %s (%lu s)\n", s_ip_idle_ms ? "after no input" : "off",
                   (unsigned long)(s_ip_idle_ms / 1000));
            break;
        }
#endif
        case 'u': km_glue_open_setup(); break;  // same as Right Ctrl + S
        case 'm': case '+': case '-': case 'a': case 'z': {
            char l[2] = {(char)c, 0};
            km_glue_cmd(l);
            break;
        }
        case 'o': case 'S': case 'L': case 'W': case 'K': case 'D': case 'E': case 'R': case 'N': case 'Y': {  // the rest of the line is the argument
            char l[40] = {(char)c};
            int n = 1;
            uint8_t ch;
            while (n < (int)sizeof(l) - 1 && uart_read_bytes(UART_NUM_0, &ch, 1, pdMS_TO_TICKS(400)) == 1 && ch != '\n' && ch != '\r')
                l[n++] = (char)ch;
            l[n] = 0;
            km_glue_cmd(l);
            break;
        }
        case 'T': {  // T<n> <kb>: clipboard test text as if copied on PC n (two chips; see hogp_clip_test)
            char l[16] = {'T'};
            int n = 1, pc = 0, kb = 0;
            uint8_t ch;
            while (n < (int)sizeof(l) - 1 && uart_read_bytes(UART_NUM_0, &ch, 1, pdMS_TO_TICKS(400)) == 1 && ch != '\n' && ch != '\r')
                l[n++] = (char)ch;
            l[n] = 0;
            if (sscanf(l + 1, "%d %d", &pc, &kb) == 2) hogp_clip_test(pc - 1, kb);
            break;
        }
        case 'X': {  // X<n>: forget keyboard/mouse slot n
            uint8_t n;
            dev_rec_t d;
            if (uart_read_bytes(UART_NUM_0, &n, 1, pdMS_TO_TICKS(3000)) == 1 && n >= '0' && n <= '9' && devices_get(n - '0', &d)) {
                bt_gap_remove_bond(d.bda, d.transport);
                devices_remove(n - '0');
                printf("forgot keyboard/mouse slot %c\n", n);
            }
            break;
        }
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
            if (++held == 2000 / 30) {
                bt_hid_request_pair();
                hogp_pair_window(KM_PC_PAIR_SECONDS);
                printf("pairing a keyboard/mouse; a new PC may pair for %d s\n", KM_PC_PAIR_SECONDS);
            }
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
#if CONFIG_KM_PCS_VIA_C3
    setup_dev_init();                  // "Twindesk setup" for the setup page; not fatal
#endif
#if CONFIG_KM_PCS_VIA_C3
    const esp_timer_create_args_t pt = {.callback = power_tick, .name = "idle_power"};
    esp_timer_handle_t pt_h;
    ESP_ERROR_CHECK(esp_timer_create(&pt, &pt_h));
    ESP_ERROR_CHECK(esp_timer_start_periodic(pt_h, 100000));
#endif
    ESP_ERROR_CHECK(bt_hid_init());    // keyboards and mice: reconnects stored ones
    ESP_LOGI(TAG, "free heap %lu bytes", (unsigned long)esp_get_free_heap_size());

    xTaskCreate(console_task, "console", 4096, NULL, 5, NULL);
    xTaskCreate(button_task, "button", 2048, NULL, 5, NULL);
    status_led_start();
}
