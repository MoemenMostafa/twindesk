// Twindesk — the switching logic that runs on RP2040-A.
//
// Merges keyboards and mice from every source (Bluetooth via the ESP32, wired via PIO-USB),
// tracks the cursor position on the active screen, switches PCs at the screen edge or by hotkey,
// and hands finished reports to output callbacks. It has no hardware dependencies, so the same
// file builds for the RP2040 and for the host-side tests in firmware/tests.

#ifndef KM_CORE_H
#define KM_CORE_H

#include <stdbool.h>
#include <stdint.h>

#define KM_PC1 0
#define KM_PC2 1

typedef struct {
    uint16_t w[2], h[2];   // screen size in pixels: [0] = PC 1, [1] = PC 2 (whole desktop if several monitors)
    int8_t pc2_side;       // +1: PC 2 sits to the right of PC 1, -1: to the left, 0: not known yet
                           // (then a push past either side edge switches, and teaches the side)
    float speed;           // pixels per mouse count at slow speed
    float accel;           // 0 = none; larger values speed up fast movements
    uint16_t push_px;      // how far past the edge you must push before switching
    uint16_t hold_ms;      // the cursor first rests this long at the edge: pushing before that doesn't count
    uint16_t tap_ms;       // double-tap window for Right Ctrl
} km_layout_t;

typedef enum {
    KM_ACT_PAIR = 1,        // Right Ctrl + P, or the pair button
    KM_ACT_FORGET = 2,      // Right Ctrl + F12
    KM_ACT_GAME_ON = 3,
    KM_ACT_GAME_OFF = 4,
    KM_ACT_LOCK_ON = 5,
    KM_ACT_LOCK_OFF = 6,
    KM_ACT_SETUP = 7,       // Right Ctrl + S: open the setup page on the active PC
    KM_ACT_SETUP_DE = 8,    // Right Ctrl + Shift + S: the same, first setting that PC's keyboard to German
    KM_ACT_TYPE_CLIP = 9,   // Right Ctrl + V: type the latest shared text into the active PC (two-chip build)
} km_action_t;

typedef struct {
    void (*send_kbd)(uint8_t pc, uint8_t mods, const uint8_t keys[6]);
    void (*send_abs)(uint8_t pc, uint8_t buttons, uint16_t x, uint16_t y, int8_t wheel, int8_t pan);
    void (*send_rel)(uint8_t pc, uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel, int8_t pan);
    void (*send_consumer)(uint8_t pc, uint16_t usage);
    void (*set_keyboard_leds)(uint8_t leds);   // forward the active PC's Caps/Num/Scroll Lock to keyboards
    void (*on_switch)(uint8_t pc);             // update the PC 1 / PC 2 LEDs
    void (*on_action)(km_action_t a);
    void (*on_side_learned)(int8_t pc2_side);  // the first push taught where PC 2 is (+1 right, -1 left)
} km_out_t;

extern const km_layout_t KM_LAYOUT_DEFAULT;

void km_core_init(const km_layout_t *layout, const km_out_t *out);
void km_core_begin(uint8_t pc);                        // power-up: no PC connected yet, `pc` active (no callbacks)
// A PC that isn't connected is never switched to. The active PC going switches to the other one if
// it is there; a PC arriving while the active one is not there becomes the active one.
void km_core_set_ready(uint8_t pc, bool ready);

void km_core_kbd(uint8_t src, uint8_t mods, const uint8_t keys[6], uint32_t now_ms);
// A move that reaches the edge stops there, however fast: what it would have gone past is dropped.
// Crossing takes a push of push_px once the cursor has rested hold_ms at the edge (entering a PC
// counts as reaching its entry edge), so the edge can be used (a scrollbar, a window corner).
void km_core_mouse(uint8_t src, uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel, int8_t pan, uint32_t now_ms);
void km_core_consumer(uint8_t src, uint16_t usage);
void km_core_src_gone(uint8_t src);
void km_core_pc_leds(uint8_t pc, uint8_t leds);       // LED state a PC sent to its keyboard

void km_core_switch(uint8_t pc);                       // manual switch: cursor goes to the screen centre
void km_core_toggle(void);
void km_core_set_game(bool on);
void km_core_set_screen(uint8_t pc, uint16_t w, uint16_t h);  // whole desktop of that PC, in its cursor units
void km_core_set_side(int8_t pc2_side);                // +1, -1, or 0 = learn it from the next push
void km_core_set_edge(uint16_t hold_ms, uint16_t push_px);  // how the shared edge holds the cursor (km_layout_t)
void km_core_get_edge(uint16_t *hold_ms, uint16_t *push_px);

uint8_t km_core_active(void);
bool km_core_game(void);
bool km_core_locked(void);
void km_core_cursor(float *x, float *y);               // for tests

#endif
