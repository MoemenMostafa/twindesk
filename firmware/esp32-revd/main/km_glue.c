// Rev D glue: stands in for esp32-bt's link.c. Where rev A sent the Bluetooth host's events over
// UART to RP2040-A, here they go straight into km_core (rev A's switching logic), and km_core's
// reports go out over BLE to PC 1 (hogp slot 0) or PC 2 (slot 1).

#include "km_glue.h"
#include "keymap.h"
#include "sdkconfig.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bt_gap.h"
#include "bt_hid.h"
#include "devices.h"
#include "esp_hid_common.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hogp.h"
#if CONFIG_KM_PCS_VIA_C3
#include "setup_dev.h"
#endif
#include "kbd_debounce.h"
#include "km_core.h"
#include "ptr_curves.h"
#include "setup_os.h"
#include "signal_stat.h"
#include "status_led.h"
#include "nvs.h"
#include "km_proto.h"
#include "link.h"

static const char *TAG = "glue";
static kbd_debounce_t s_debounce[8];  // per keyboard source (src & 7); all-zero = initialised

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
    int8_t pc2_side;       // +1: PC 2 is to the right of PC 1, -1 left, 0 not known yet (learned from the first push)
    uint8_t swap_cmd[2];   // 1: swap Alt and GUI (Win) keys, so a PC keyboard's key next to the space bar
                           // is Cmd on a Mac (on by default with a macOS profile)
    uint8_t rel_ptr[2];    // 1: relative pointer (see out_abs)
    uint8_t os_set[2];     // 1: the OS came from setup or the console, so a detected one ("os mac auto") is ignored
    uint8_t layout[2];     // the PC's keyboard layout, for what Right Ctrl + S types: KEYMAP_US / KEYMAP_DE
} glue_cfg_t;

typedef struct {  // version 4, before layout
    uint8_t version;
    curve_cfg_t curve[2];
    uint8_t wheel_rel[2];
    uint16_t w[2], h[2];
    int8_t pc2_side;
    uint8_t swap_cmd[2];
    uint8_t rel_ptr[2];
    uint8_t os_set[2];
} glue_cfg_v4_t;

typedef struct {  // version 3, before os_set
    uint8_t version;
    curve_cfg_t curve[2];
    uint8_t wheel_rel[2];
    uint16_t w[2], h[2];
    int8_t pc2_side;
    uint8_t swap_cmd[2];
    uint8_t rel_ptr[2];
} glue_cfg_v3_t;

typedef struct {  // version 2, before rel_ptr
    uint8_t version;
    curve_cfg_t curve[2];
    uint8_t wheel_rel[2];
    uint16_t w[2], h[2];
    int8_t pc2_side;
    uint8_t swap_cmd[2];
} glue_cfg_v2_t;

typedef struct {  // version 1, before swap_cmd: read and carried over
    uint8_t version;
    curve_cfg_t curve[2];
    uint8_t wheel_rel[2];
    uint16_t w[2], h[2];
    int8_t pc2_side;
} glue_cfg_v1_t;

#define CFG_VERSION 5
static bool is_mac(uint8_t kind) { return kind == CURVE_MAC_TABLE || kind == CURVE_MAC_PARAM; }
static glue_cfg_t s_cfg;
static curve_state_t s_st[2];
static uint8_t s_st_pc = 0xFF;
// How evenly mouse reports arrive from the BT host while moving (shown with 'm', reset after).
static const uint16_t GAP_EDGES[] = {4, 8, 12, 16, 24, 32, 60};  // ms
static uint32_t s_gap[8], s_gap_max_ms;
static int64_t s_last_us;
// Slow-moment log: mouse reports 24-60 ms apart while moving (the mouse sends every ~10 ms, so at
// least one went missing on its way in), at most one "slow:" line a second.
static uint32_t s_late, s_late_max_ms;
static int64_t s_late_win_us;

// Signal of the mouse and keyboard in use, for the PC helpers (signal_stat.h). One question every 5 s,
// mouse and keyboard in turn (the stack answers one at a time); once a minute the summary goes out.
#define SIG_ASK_US    (5 * 1000000LL)
#define SIG_MINUTE_US (60 * 1000000LL)
static sig_stat_t s_sig;               // under s_km
static uint8_t s_sig_src[2];           // source that sent input last: 0 mouse, 1 keyboard (0 = none); under s_km
static sig_sum_t s_sig_last = {SIG_NONE, SIG_NO_SHARE, SIG_NONE, 0};  // under s_km
static uint8_t s_sig_asked[6];         // the device asked, and its answer: bt_gap_signal_hook -> ready_task
static volatile bool s_sig_answered;
static volatile int s_sig_db;

static void cfg_default(void) {
    memset(&s_cfg, 0, sizeof(s_cfg));
    s_cfg.version = CFG_VERSION;
    for (int i = 0; i < 2; i++) {
        curve_default(&s_cfg.curve[i], CURVE_LIBINPUT);
        // Until setup tells the real desktop, assume a wide one. With the relative pointer the size only
        // feeds the switch's estimate of the cursor: a guess too narrow would hand over to the other PC
        // while the real cursor is still mid-desktop, one too wide costs nothing in normal use (the
        // estimate and the cursor meet at the edge you came in by, which is also the way back), only
        // a longer push home after ramming the far edge.
        s_cfg.w[i] = 7680;
        s_cfg.h[i] = 1080;  // height: the commonest; it only sets the height the pointer crosses at
        // Relative pointer: each PC moves and accelerates it like its own mouse, on every screen it
        // has, whatever their size. Setup (the page or the helper) can still choose absolute.
        s_cfg.rel_ptr[i] = 1;
    }
    s_cfg.pc2_side = 0;  // learned from the first push past a side edge
}

static void cfg_load(void) {
    cfg_default();
    nvs_handle_t h;
    glue_cfg_t c;
    size_t n = sizeof(c);
    if (nvs_open("glue", NVS_READONLY, &h) != ESP_OK) return;
    glue_cfg_v2_t c2;
    size_t n2 = sizeof(c2);
    glue_cfg_v3_t c3;
    size_t n3 = sizeof(c3);
    glue_cfg_v4_t c4;
    size_t n4 = sizeof(c4);
    if (nvs_get_blob(h, "cfg", &c, &n) == ESP_OK && n == sizeof(c) && c.version == CFG_VERSION) {
        s_cfg = c;
    } else if (nvs_get_blob(h, "cfg", &c4, &n4) == ESP_OK && n4 == sizeof(c4) && c4.version == 4) {
        memcpy(&s_cfg, &c4, sizeof(c4));  // same layout up to layout[], which stays US
        s_cfg.version = CFG_VERSION;
    } else if (nvs_get_blob(h, "cfg", &c3, &n3) == ESP_OK && n3 == sizeof(c3) && c3.version == 3) {
        memcpy(&s_cfg, &c3, sizeof(c3));  // same layout up to os_set
        s_cfg.version = CFG_VERSION;
        // an OS other than the default was chosen by someone: keep it; the default may be detected
        for (int i = 0; i < 2; i++) s_cfg.os_set[i] = s_cfg.curve[i].kind != CURVE_LIBINPUT;
    } else if (nvs_get_blob(h, "cfg", &c2, &n2) == ESP_OK && n2 == sizeof(c2) && c2.version == 2) {
        memcpy(&s_cfg, &c2, sizeof(c2));  // same layout up to rel_ptr
        s_cfg.version = CFG_VERSION;
    } else {
        glue_cfg_v1_t o;
        n = sizeof(o);
        if (nvs_get_blob(h, "cfg", &o, &n) == ESP_OK && n == sizeof(o) && o.version == 1) {
            memcpy(s_cfg.curve, o.curve, sizeof(o.curve));
            memcpy(s_cfg.wheel_rel, o.wheel_rel, sizeof(o.wheel_rel));
            memcpy(s_cfg.w, o.w, sizeof(o.w));
            memcpy(s_cfg.h, o.h, sizeof(o.h));
            s_cfg.pc2_side = o.pc2_side;
            for (int i = 0; i < 2; i++) s_cfg.swap_cmd[i] = is_mac(o.curve[i].kind);
        }
    }
    nvs_close(h);
}

static void cfg_save(void) {
    nvs_handle_t h;
    if (nvs_open("glue", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "cfg", &s_cfg, sizeof(s_cfg));
    nvs_commit(h);
    nvs_close(h);
}

/* Relative pointer, for a Mac with more than one screen: macOS puts an absolute pointer on the main
   display only. The PC then gets the mouse's own movement and runs its own acceleration, and km_core
   keeps estimating where the cursor is with the same curve (the one that made the absolute pointer
   feel native), for edge switching. The estimate drifts, but both it and the real cursor stop at the
   desktop's edges, so they meet again whenever the cursor reaches one. */
static int16_t s_raw_dx, s_raw_dy;   // this report's movement before ptr_scale
static bool s_enter[2];              // just switched to this PC: pin its cursor to the entry edge

static void ptr_scale(int16_t *dx, int16_t *dy) {
    if (!*dx && !*dy) return;
    int64_t t = esp_timer_get_time();
    uint32_t gap = (uint32_t)((t - s_last_us) / 1000);
    s_last_us = t;
    if (gap <= 60) {
        int b = 0;
        while (b < 7 && gap >= GAP_EDGES[b]) b++;
        s_gap[b]++;
        sig_gap(&s_sig, gap);
        if (gap > s_gap_max_ms) s_gap_max_ms = gap;
        if (gap >= 24) {
            s_late++;
            if (gap > s_late_max_ms) s_late_max_ms = gap;
        }
    }
    if (t - s_late_win_us >= 1000000) {
        if (s_late) ESP_LOGW("glue", "slow: %lu mouse report(s) late from the mouse, longest %lu ms", (unsigned long)s_late,
                             (unsigned long)s_late_max_ms);
        s_late = s_late_max_ms = 0;
        s_late_win_us = t;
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

static bool helper_running(int pc);  // below, with the hellos
static char s_helper_ver[2][16];     // the version in that PC's last hello, for 'm'
// The OS the C3 detected on each PC's link since it connected (a CURVE_* kind), or none
static uint8_t s_os_detected[2] = {SETUP_OS_NOT_DETECTED, SETUP_OS_NOT_DETECTED};
static const char *const SETUP_OS_NAME[] = {"not known", "Linux", "macOS", "Windows"};

static void print_pc(int i) {
    const curve_cfg_t *c = &s_cfg.curve[i];
    printf("PC %d%s: %-18s speed %.4g%s, screen %ux%u, wheel in the %s report%s\n", i + 1,
           i == km_core_active() ? " (active)" : "", curve_name(c->kind), c->speed,
           c->kind == CURVE_SIMPLE ? "" : (c->kind == CURVE_LIBINPUT ? " (-1..1)" : c->kind == CURVE_WINDOWS ? " (x)" : " (0..3)"),
           s_cfg.w[i], s_cfg.h[i], s_cfg.wheel_rel[i] ? "relative" : "absolute",
           s_cfg.swap_cmd[i] ? ", Alt/Win keys swapped (Option/Cmd)" : "");
    setup_os_t os = setup_os(c->kind, s_cfg.os_set[i], s_os_detected[i]);
    printf("      OS %s (%s), keyboard layout %s\n", SETUP_OS_NAME[os],
           s_cfg.os_set[i] ? "chosen in setup" : os == SETUP_OS_UNKNOWN ? "not detected, not chosen" : "detected",
           s_cfg.layout[i] == KEYMAP_DE ? "German" : "US");
    if (helper_running(i)) printf("      Twindesk helper %s running\n", s_helper_ver[i]);
    else printf("      no Twindesk helper running\n");
    if (s_cfg.rel_ptr[i]) printf("      relative pointer: the PC accelerates it, the switch estimates where it is\n");
    printf("      px per count at 0.25 / 1 / 3 / 8 counts/ms (8 ms reports): %.2f %.2f %.2f %.2f\n",
           curve_gain(c, 0.25, 8), curve_gain(c, 1, 8), curve_gain(c, 3, 8), curve_gain(c, 8, 8));
}

void km_glue_print(void) {
    print_pc(0);
    print_pc(1);
    if (s_cfg.pc2_side) printf("PC 2 is to the %s of PC 1\n", s_cfg.pc2_side > 0 ? "right" : "left");
    else printf("side of PC 2 not learned yet: push past the left or right edge toward it\n");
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
    if (c == 'E') {  // E<ms> [px]: how long the cursor rests at the shared edge, and the push after that
        int ms, px;
        uint16_t h, p;
        xSemaphoreTake(s_km, portMAX_DELAY);
        km_core_get_edge(&h, &p);
        int n = sscanf(a, "%d %d", &ms, &px);
        if (n >= 1 && ms >= 0 && ms <= 2000) h = (uint16_t)ms;
        if (n >= 2 && px >= 0 && px <= 500) p = (uint16_t)px;
        km_core_set_edge(h, p);
        xSemaphoreGive(s_km);
        printf("edge: the cursor rests %u ms at the edge, then a push of %u px crosses (until restart)\n", h, p);
        return true;
    }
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
    case 'o': {  // profile: o = next one, o<pc> <linux|mac|macp|win|simple> [auto]
        // "auto": detected by the C3 from the PC's link; only used while nobody chose this PC's OS
        bool detected = strstr(a, " auto") != NULL;
        uint8_t k = *a ? kind_by_name(a) : (uint8_t)((cv->kind + 1) % CURVE_KINDS);
        if (k == 0xFF) { printf("profiles: linux mac macp win simple\n"); save = false; break; }
        if (detected) s_os_detected[pc] = k;  // for Right Ctrl + S, even when a chosen OS wins below
        if (detected && s_cfg.os_set[pc]) { save = false; break; }
        if (*a && k == cv->kind) {  // same OS again (e.g. the setup page): keep its speed
            save = !detected && !s_cfg.os_set[pc];
            if (save) s_cfg.os_set[pc] = 1;
            break;
        }
        s_cfg.os_set[pc] = !detected;
        curve_default(cv, k);
        curve_reset(&s_st[pc]);
        s_cfg.swap_cmd[pc] = is_mac(k);  // a Mac wants Cmd next to the space bar
        break;
    }
    case 'S': {  // exact speed: S<pc> <value>; the same again (a helper on every connect) does nothing
        float v;
        if (sscanf(a, "%f", &v) == 1 && v != cv->speed) cv->speed = v;
        else save = false;
        break;
    }
    case 'Y': {  // Y<pc> us|de: the PC's keyboard layout, for what Right Ctrl + S types
        uint8_t v = !strncmp(a, "de", 2) ? KEYMAP_DE : !strncmp(a, "us", 2) ? KEYMAP_US : 0xFF;
        if (v == 0xFF) { printf("layouts: us de\n"); save = false; break; }
        if (v == s_cfg.layout[pc]) { save = false; break; }  // the same again
        s_cfg.layout[pc] = v;
        break;
    }
    case 'W': s_cfg.wheel_rel[pc] ^= 1; break;
    case 'K': s_cfg.swap_cmd[pc] ^= 1; break;  // K<pc>: swap Alt and Win/Cmd on that PC (or not)
    case 'R': {  // R<pc>: relative pointer on that PC (or not); R<pc> rel / R<pc> abs sets it
        // The Mac helper sends it on every connect: the same value again does nothing (no flash write,
        // and no entry push that would throw the cursor against the screen edge).
        uint8_t v = !strncmp(a, "rel", 3) ? 1 : !strncmp(a, "abs", 3) ? 0 : !s_cfg.rel_ptr[pc];
        if (v == s_cfg.rel_ptr[pc]) { save = false; break; }
        s_cfg.rel_ptr[pc] = v;
        s_enter[pc] = true;
        break;
    }
    case 'N':  // N!: back to a new switch's PC settings (OS, side, screens, pointer); pairings stay
        if (strcmp(a, "!")) { printf("N! resets the PC settings\n"); save = false; break; }
        cfg_default();
        km_core_set_side(0);
        for (int i = 0; i < 2; i++) {
            km_core_set_screen((uint8_t)i, s_cfg.w[i], s_cfg.h[i]);
            curve_reset(&s_st[i]);
        }
        hogp_resend_os();  // the C3 tells each PC's detected OS again
        break;
    case 'L': {  // L = show, L<pc> <w>x<h>, L< / L> = PC 2 left / right of PC 1, L? = learn it again
        unsigned w, h;
        if (*a == '?') {
            s_cfg.pc2_side = 0;
            km_core_set_side(0);
        } else if (*a == '<' || *a == '>') {
            int8_t side = *a == '>' ? +1 : -1;
            if (side == s_cfg.pc2_side) { save = false; break; }  // the same again (helper, setup page)
            s_cfg.pc2_side = side;
            km_core_set_side(s_cfg.pc2_side);
        } else if (sscanf(a, "%ux%u", &w, &h) == 2 && w >= 100 && h >= 100 && w < 30000 && h < 30000) {
            if (w == s_cfg.w[pc] && h == s_cfg.h[pc]) { save = false; break; }  // the same again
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

// The Mac helper app says hello on that PC's link ("helper <version>"): first on every connect, then
// every 30 s. Right Ctrl + S has nothing to install there while hellos keep coming (75 s: two missed),
// so an ESP32 restart under a link that stays up learns it again, and a quit helper is forgotten.
// Also forgotten when that PC's link drops (km_glue_pc_down).
#define HELPER_ALIVE_S 75
static volatile uint32_t s_helper_at[2];  // boot seconds + 1 of the last hello; 0: none
static uint32_t now_s(void) { return (uint32_t)(esp_timer_get_time() / 1000000); }
static bool helper_running(int pc) { return s_helper_at[pc] && now_s() + 1 - s_helper_at[pc] < HELPER_ALIVE_S; }

void km_glue_pc_down(int pc) {
    if (pc < 0 || pc > 1) return;
    s_os_detected[pc] = SETUP_OS_NOT_DETECTED;  // detected again on its next connection
    if (!s_helper_at[pc]) return;
    s_helper_at[pc] = 0;
    ESP_LOGI(TAG, "PC %d gone: the helper will say hello again when it reconnects", pc + 1);
}

// From the setup page or a helper on PC `pc` (0 or 1): "os linux|mac|win", "screen <w>x<h>"
// (its whole desktop), "other left|right" (where the other PC's screen is), "speed <v>" (its OS speed
// setting), "pointer rel|abs", "layout us|de" (its keyboard), "helper <version>" (a helper is
// running there). Helpers send them on every connect: a value that didn't change does nothing.
void km_glue_setup(int pc, const char *line) {
    if (pc < 0 || pc > 1) return;
    char cmd[48];
    const char *a = strchr(line, ' ');
    a = a ? a + 1 : "";
    ESP_LOGI(TAG, "setup from PC %d: %s", pc + 1, line);
    if (!strncmp(line, "helper ", 7)) {
        s_helper_at[pc] = now_s() + 1;
        snprintf(s_helper_ver[pc], sizeof(s_helper_ver[pc]), "%s", a);
        return;
    }
    if (!strncmp(line, "os ", 3)) snprintf(cmd, sizeof(cmd), "o%d %s", pc + 1, a);
    else if (!strncmp(line, "screen ", 7)) snprintf(cmd, sizeof(cmd), "L%d %s", pc + 1, a);
    else if (!strncmp(line, "speed ", 6)) snprintf(cmd, sizeof(cmd), "S%d %s", pc + 1, a);
    else if (!strncmp(line, "pointer ", 8)) snprintf(cmd, sizeof(cmd), "R%d %s", pc + 1, a);
    else if (!strncmp(line, "layout ", 7)) snprintf(cmd, sizeof(cmd), "Y%d %s", pc + 1, a);
    else if (!strncmp(line, "other ", 6)) {
        bool right = !strncmp(a, "right", 5);  // PC 1 says PC 2 is right -> L>; PC 2 says PC 1 is right -> L<
        snprintf(cmd, sizeof(cmd), "L%c", (pc == 0) == right ? '>' : '<');
    } else return;
    km_glue_cmd(cmd);
}

/* ------------------------------------------------------------ km_core -> PCs (hogp) */
// Alt and Win/Cmd are swapped per keyboard as its reports come in (link_send), not here: an Apple
// keyboard on a Mac must stay as it is while a PC keyboard next to it is swapped.
static void out_kbd(uint8_t pc, uint8_t mods, const uint8_t keys[6]) { hogp_kbd(pc, mods, keys); }
static void out_rel_split(uint8_t pc, uint8_t b, int32_t dx, int32_t dy, int8_t w, int8_t p) {
    do {
        int8_t cx = dx > 127 ? 127 : dx < -127 ? -127 : (int8_t)dx;
        int8_t cy = dy > 127 ? 127 : dy < -127 ? -127 : (int8_t)dy;
        hogp_rel(pc, b, cx, cy, w, p);
        dx -= cx; dy -= cy; w = 0; p = 0;
    } while (dx || dy);
}

static void out_abs(uint8_t pc, uint8_t b, uint16_t x, uint16_t y, int8_t w, int8_t p) {
    if (pc < 2 && s_cfg.rel_ptr[pc]) {
        if (s_enter[pc]) {
            // Entering: the cursor sits where it was left. Place it once with the absolute pointer at
            // the entry edge and the height it left the other PC at (the PC maps that onto its whole
            // desktop, or a Mac onto its main display), then push it hard against the entry edge in
            // case that display isn't the one at the edge. Height stays: the push is sideways only.
            s_enter[pc] = false;
            hogp_abs(pc, 0, x, y, 0, 0);
            int8_t d = x < 16384 ? -127 : 127;  // absolute range 0..32767
            for (int i = 0; i < 40; i++) hogp_rel(pc, 0, d, 0, 0, 0);
        }
        out_rel_split(pc, b, s_raw_dx, s_raw_dy, w, p);
        s_raw_dx = s_raw_dy = 0;
        return;
    }
    if (pc < 2 && s_cfg.wheel_rel[pc] && (w || p)) {  // no buttons in it: those stay with the absolute mouse
        hogp_rel(pc, 0, 0, 0, w, p);
        w = p = 0;
    }
    hogp_abs(pc, b, x, y, w, p);
}
static void out_rel(uint8_t pc, uint8_t b, int8_t dx, int8_t dy, int8_t w, int8_t p) { hogp_rel(pc, b, dx, dy, w, p); }
static void out_consumer(uint8_t pc, uint16_t usage) { hogp_consumer(pc, usage); }
static void out_leds(uint8_t leds) { bt_hid_set_leds(leds); }

// The active PC, kept across a restart that isn't a power-up (crash, watchdog, update): such a
// restart comes back on the same PC; a power-up starts on PC 1.
#define RTC_ACTIVE_MAGIC 0x7D35A100u
static RTC_NOINIT_ATTR uint32_t s_rtc_active;

static void out_switch(uint8_t pc) {
    s_rtc_active = RTC_ACTIVE_MAGIC | pc;
    // the PC we left must not see stuck keys or buttons
    uint8_t other = pc == KM_PC1 ? KM_PC2 : KM_PC1, none[6] = {0};
    hogp_kbd(other, 0, none);
    hogp_consumer(other, 0);
    hogp_rel(other, 0, 0, 0, 0, 0);
    s_enter[pc] = true;
    s_raw_dx = s_raw_dy = 0;
    ESP_LOGI(TAG, "active: PC %d", pc + 1);
}

// ---------------------------------------------------------------- Right Ctrl + S: set up this PC
// The switch is the PC's keyboard, so it types what sets the PC up itself, by the PC's OS profile.
// Mac, Linux: it opens a terminal and types the helper's install command, without Enter: the owner
// reads it and presses Enter. Nothing when a helper already runs on that PC's link.
// Windows: it opens the browser on the setup page. The address carries the PC number, OS and side,
// so the page asks nothing and offers only this PC's "Twindesk" device.
// An OS it can't name (not detected on the link, not chosen): it types nothing (setup_os.h).
// Not on a Mac, "Twindesk setup" also shows up for 3 minutes, so the setup page works when opened by
// hand (a wrong OS, a desktop without Ctrl+Alt+T). Typed in the PC's keyboard layout (keymap.c).
#define SETUP_URL "https://moemenmostafa.github.io/twindesk-setup/"
#define HELPER_INSTALL "curl -fsSL https://moemenmostafa.github.io/twindesk-setup/install.sh | sh"
#define M_CTRL 0x01
#define M_ALT 0x04
#define M_GUI 0x08

// Pressed like a person: modifier down, key down, key up, modifier up. Modifier and key in one report
// seemed to open Siri instead of Spotlight on a Mac (Cmd+Space).
static void tap(uint8_t pc, uint8_t mods, uint8_t code) {
    uint8_t k[6] = {code}, none[6] = {0};
    if (mods) {
        hogp_kbd(pc, mods, none);
        vTaskDelay(pdMS_TO_TICKS(30));
    }
    hogp_kbd(pc, mods, k);
    vTaskDelay(pdMS_TO_TICKS(20));
    hogp_kbd(pc, mods, none);
    vTaskDelay(pdMS_TO_TICKS(mods ? 30 : 15));
    if (mods) {
        hogp_kbd(pc, 0, none);
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

static volatile bool s_setup_busy;  // one setup page at a time: repeated presses would type over each other

static void type_str(uint8_t pc, bool mac, const char *t) {
    for (; *t; t++) {
        uint8_t m, k;
        if (keymap(s_cfg.layout[pc], mac, *t, &m, &k)) tap(pc, m, k);
    }
}

static void setup_task(void *arg) {
    uint8_t pc = (uint8_t)(intptr_t)arg;
    setup_os_t sos = setup_os(s_cfg.curve[pc].kind, s_cfg.os_set[pc], s_os_detected[pc]);
    if (sos == SETUP_OS_UNKNOWN) {
        // Typing a key combination and a command into an OS we can't name would land in whatever
        // window has the focus. Tell the owner instead: the PC's light flickers, the console says how.
        ESP_LOGW(TAG, "PC %d: its OS is not known (not detected, not chosen), so nothing is typed. On that PC, "
                      "open " SETUP_URL " and pick its system, or type o%d linux / o%d mac / o%d win here, "
                      "then press Right Ctrl + S again", pc + 1, pc + 1, pc + 1, pc + 1);
        status_led_notice(3000);
        s_setup_busy = false;
        vTaskDelete(NULL);
        return;
    }
    uint8_t kind = sos == SETUP_OS_MAC ? CURVE_MAC_TABLE : sos == SETUP_OS_WIN ? CURVE_WINDOWS : CURVE_LIBINPUT;
    vTaskDelay(pdMS_TO_TICKS(700));  // let go of Right Ctrl + S first
    char url[112];
    const char *os = sos == SETUP_OS_LINUX ? "linux" : sos == SETUP_OS_MAC ? "mac" : "win";
    bool other_right = (pc == 0) == (s_cfg.pc2_side > 0);  // where the other PC's screen is, seen from this one
    int n = snprintf(url, sizeof(url), SETUP_URL "?pc=%d&os=%s", pc + 1, os);
    if (s_cfg.pc2_side && n > 0 && n < (int)sizeof(url))  // not learned yet: the page leaves it alone
        snprintf(url + n, sizeof(url) - n, "&other=%s", other_right ? "right" : "left");
    if (kind == CURVE_WINDOWS) ESP_LOGI(TAG, "PC %d (%s): opening %s", pc + 1, os, url);
    const uint8_t ENTER = 0x28;
    if (is_mac(kind)) {
        if (helper_running(pc)) {
            ESP_LOGI(TAG, "PC %d: the Twindesk helper is running, nothing to install", pc + 1);
        } else {
            ESP_LOGI(TAG, "PC %d (mac): typing the helper's install command in Terminal", pc + 1);
            tap(pc, M_GUI, 0x2C);  // Cmd+Space: Spotlight
            vTaskDelay(pdMS_TO_TICKS(1000));  // a cold Spotlight is slow: the Enter below must not reach another app
            type_str(pc, true, "Terminal");
            vTaskDelay(pdMS_TO_TICKS(800));  // let the results settle on Terminal
            tap(pc, 0, ENTER);
            vTaskDelay(pdMS_TO_TICKS(2500));
            tap(pc, M_GUI, 0x11);  // Cmd+N: a fresh window, not a program running in an old one
            vTaskDelay(pdMS_TO_TICKS(1000));
            type_str(pc, true, HELPER_INSTALL);  // no Enter: the owner reads it first
        }
        s_setup_busy = false;
        vTaskDelete(NULL);
        return;
    } else if (kind == CURVE_WINDOWS) {
        tap(pc, M_GUI, 0x15);  // Win+R: Run
        vTaskDelay(pdMS_TO_TICKS(800));
        type_str(pc, false, "msedge ");
        type_str(pc, false, url);
    } else {  // Linux
        if (helper_running(pc)) {
            ESP_LOGI(TAG, "PC %d: the Twindesk helper is running, nothing to install", pc + 1);
        } else {
            ESP_LOGI(TAG, "PC %d (%s): typing the helper's install command in a terminal", pc + 1, os);
            tap(pc, M_CTRL | M_ALT, 0x17);  // Ctrl+Alt+T: a terminal (GNOME, KDE, Cinnamon, Xfce, MATE)
            vTaskDelay(pdMS_TO_TICKS(1500));  // a terminal's first start is slow
            type_str(pc, false, HELPER_INSTALL);  // no Enter: without a terminal, nothing runs
        }
        s_setup_busy = false;
        vTaskDelete(NULL);
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(200));
    tap(pc, 0, ENTER);
    s_setup_busy = false;
    vTaskDelete(NULL);
}

void km_glue_open_setup(void) {
    // "Twindesk setup" shows up for the page to connect to, for 3 minutes (not on a Mac: no page there)
    if (!is_mac(s_cfg.curve[km_core_active()].kind)) {
#if CONFIG_KM_PCS_VIA_C3
        setup_dev_window(180);
#else
        hogp_setup_window(180);
#endif
    }
    if (s_setup_busy) return;
    s_setup_busy = true;
    xTaskCreate(setup_task, "setup", 3072, (void *)(intptr_t)km_core_active(), 4, NULL);
}

// Called by km_core (under s_km) when the first push past a side edge taught where PC 2 is.
static void out_side_learned(int8_t side) {
    s_cfg.pc2_side = side;
    cfg_save();
    ESP_LOGI(TAG, "learned: PC 2 is to the %s of PC 1", side > 0 ? "right" : "left");
}

static void out_action(km_action_t a) {
    switch (a) {
    case KM_ACT_PAIR:  // a keyboard or mouse, and for 2 minutes a new PC on a slot that isn't connected
        bt_hid_request_pair();
        hogp_pair_window(KM_PC_PAIR_SECONDS);
        break;
    case KM_ACT_FORGET: bt_hid_request_forget(); break;
    case KM_ACT_SETUP: km_glue_open_setup(); break;
    case KM_ACT_TYPE_CLIP: {  // the C3 holds the text and types it on that PC's link
        uint8_t pc = km_core_active();
        ESP_LOGI(TAG, "PC %d: typing the shared text", pc + 1);
        hogp_clip_type(pc, s_cfg.layout[pc], is_mac(s_cfg.curve[pc].kind));
        break;
    }
    case KM_ACT_SETUP_DE: {  // a German keyboard on this PC: saved, then typed with it
        uint8_t pc = km_core_active();
        if (s_cfg.layout[pc] != KEYMAP_DE) {
            s_cfg.layout[pc] = KEYMAP_DE;
            cfg_save();
        }
        ESP_LOGI(TAG, "PC %d: keyboard layout German", pc + 1);
        km_glue_open_setup();
        break;
    }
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
    .on_side_learned = out_side_learned,
};

/* ------------------------------------------------------------ BT host -> km_core (link.h API) */
void link_init(link_frame_cb_t on_frame) { (void)on_frame; }

// Each keyboard's vendor ID, by source (src & 7, like s_debounce), from bt_hid as it opens.
static volatile uint16_t s_vendor[8];
void bt_hid_vendor_hook(uint8_t src, uint16_t vendor) {
    s_vendor[src & 7] = vendor;
    if (keymap_apple_vendor(vendor))
        ESP_LOGI(TAG, "an Apple keyboard: its Alt and Cmd are never swapped (Cmd is next to its space bar already)");
}

void link_send(uint8_t type, const void *payload, uint8_t len) {
    const uint8_t *p = payload;
    uint32_t now = now_ms();
    xSemaphoreTake(s_km, portMAX_DELAY);
    switch (type) {
    case KM_T_KBD:
        if (len >= 8) {
            // One chatter filter per keyboard (bench 2026-12-15: a keyboard typed "thee", its e
            // reporting up and down again within 17 ms).
            kbd_debounce_t *db = &s_debounce[p[0] & 7];
            uint8_t keys[6];
            memcpy(keys, &p[2], 6);
            uint32_t before = db->dropped;
            kbd_debounce(db, keys, now);
            if (db->dropped != before)
                ESP_LOGI(TAG, "keyboard chatter: a key's repeat press within %d ms ignored (%lu so far)",
                         KBD_CHATTER_MS, (unsigned long)db->dropped);
            s_sig_src[1] = p[0];
            uint8_t mods = p[1], pc = km_core_active();
            if (s_cfg.swap_cmd[pc] && !keymap_apple_vendor(s_vendor[p[0] & 7])) keymap_swap_alt_gui(&mods, keys);
            km_core_kbd(p[0], mods, keys, now);
        }
        break;
    case KM_T_MOUSE:
        if (len >= 8) {
            int16_t dx = km_get16s(&p[2]), dy = km_get16s(&p[4]);
            s_raw_dx = dx;
            s_raw_dy = dy;
            s_sig_src[0] = p[0];
            if (!km_core_game()) ptr_scale(&dx, &dy);
            km_core_mouse(p[0], p[1], dx, dy, (int8_t)p[6], (int8_t)p[7], now);
        }
        break;
    case KM_T_CONSUMER:
        if (len >= 3) km_core_consumer(p[0], km_get16u(&p[1]));
        break;
    case KM_T_SRC_GONE:
        if (len >= 1) {
            km_core_src_gone(p[0]);
            kbd_debounce_init(&s_debounce[p[0] & 7]);
            s_vendor[p[0] & 7] = 0;
            sig_gone(&s_sig, p[0]);
            for (int k = 0; k < 2; k++)
                if (s_sig_src[k] == p[0]) s_sig_src[k] = 0;
        }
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

// A PC that isn't connected and encrypted is never switched to (km_core_set_ready).
// After a restart both PCs reconnect within a few seconds, in any order. The PC the switch starts on
// gets BOOT_WAIT_MS to come back before the other one may take over: otherwise whichever PC was
// quicker would win.
#define BOOT_WAIT_MS 5000
static uint8_t s_start_pc;

// In a Bluetooth callback: only leaves the answer for ready_task, never waits for s_km.
void bt_gap_signal_hook(const uint8_t bda[6], uint8_t transport, int value) {
    if (memcmp(bda, s_sig_asked, 6) != 0) return;
    s_sig_db = transport == ESP_HID_TRANSPORT_BLE ? sig_from_ble(value) : value;
    s_sig_answered = true;
}

static void signal_tick(void) {
    static int64_t ask_us, minute_us;
    static int asked;           // 0 mouse, 1 keyboard
    static uint8_t asked_src;   // 0 = no question open
    int64_t now = esp_timer_get_time();
    if (s_sig_answered) {
        s_sig_answered = false;
        km_glue_lock();
        if (asked_src && s_sig_src[asked] == asked_src) sig_sample(&s_sig, asked, asked_src, s_sig_db);
        km_glue_unlock();
        asked_src = 0;
    }
    if (now - ask_us >= SIG_ASK_US) {
        ask_us = now;
        asked = !asked;
        km_glue_lock();
        asked_src = s_sig_src[asked];
        km_glue_unlock();
        dev_rec_t d;
        if (asked_src && devices_get(asked_src & 0x7F, &d)) {
            memcpy(s_sig_asked, d.bda, 6);
            s_sig_answered = false;
            bt_gap_read_signal(d.bda, d.transport);
        } else {
            asked_src = 0;
        }
    }
    if (now - minute_us >= SIG_MINUTE_US) {
        minute_us = now;
        km_glue_lock();
        sig_sum_t s = s_sig_last = sig_minute(&s_sig, km_core_active());
        km_glue_unlock();
        hogp_signal(&s);
    }
}

void km_glue_signal_print(void) {
    km_glue_lock();
    sig_sum_t s = s_sig_last;
    km_glue_unlock();
    printf("  signal, last minute:");
    if (s.mouse_db == SIG_NONE) printf(" mouse -");
    else printf(" mouse %d dB", s.mouse_db);
    if (s.late_pm != SIG_NO_SHARE) printf(", %u of 1000 reports late", s.late_pm);
    if (s.kbd_db == SIG_NONE) printf("; keyboard -\n");
    else printf("; keyboard %d dB\n", s.kbd_db);
}

static void ready_task(void *arg) {
    bool last[2] = {false, false};
    bool waiting = true;  // for the start PC, after the restart
    for (;;) {
        if (waiting && (hogp_ready(s_start_pc) || now_ms() >= BOOT_WAIT_MS)) waiting = false;
        for (int pc = 0; pc < 2; pc++) {
            bool r = hogp_ready(pc) && !(waiting && pc != s_start_pc);
            if (r != last[pc]) {
                last[pc] = r;
                km_glue_lock();
                km_core_set_ready((uint8_t)pc, r);
                km_glue_unlock();
                ESP_LOGI(TAG, "PC %d %s", pc + 1, r ? "ready" : "gone");
            }
        }
        signal_tick();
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
    // Power-up: PC 1. Any other restart: the PC that was active (two chips: the C3 kept both links).
    esp_reset_reason_t why = esp_reset_reason();
    bool kept = why != ESP_RST_POWERON && why != ESP_RST_BROWNOUT && (s_rtc_active & ~1u) == RTC_ACTIVE_MAGIC;
    s_start_pc = kept ? (uint8_t)(s_rtc_active & 1) : KM_PC1;
    s_rtc_active = RTC_ACTIVE_MAGIC | s_start_pc;
    km_core_begin(s_start_pc);
    ESP_LOGI(TAG, "starting on PC %d%s", s_start_pc + 1, kept ? " (active before the restart)" : "");
    xTaskCreate(ready_task, "pc_ready", 3072, NULL, 4, NULL);
    hogp_resend_os();  // PCs the C3 already knows (this chip restarted on its own)
    return ESP_OK;
}
