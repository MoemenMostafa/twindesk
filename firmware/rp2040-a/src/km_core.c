#include "km_core.h"

#include <math.h>
#include <string.h>

#define MAX_SRC 16

#define MOD_RCTRL   0x10u
#define MOD_SHIFTS  0x22u  // left and right Shift
#define KEY_G       0x0Au
#define KEY_P       0x13u
#define KEY_F12     0x45u
#define KEY_SCRLOCK 0x47u
#define KEY_S 0x16u
#define KEY_V 0x19u

const km_layout_t KM_LAYOUT_DEFAULT = {
    .w = {2560, 1920},
    .h = {1440, 1080},
    .pc2_side = +1,
    .speed = 1.0f,
    .accel = 0.6f,
    .push_px = 24,
    // Without it a brisk move crossed the moment it reached the edge: one mouse report there moves
    // ~40 px, more than push_px, and the leftover of that move counted as the push (bench 2026-12-17).
    .hold_ms = 80,
    .tap_ms = 400,
};

typedef struct {
    bool used;
    uint8_t src;
    uint8_t mods;
    uint8_t keys[6];
    uint8_t buttons;
} src_t;

static struct {
    km_layout_t lay;
    km_out_t out;
    src_t src[MAX_SRC];
    bool ready[2];
    uint8_t active;
    bool game, locked;
    float x, y;            // cursor on the active screen, in pixels
    float overshoot;       // how far the cursor has been pushed past the shared edge
    uint32_t now_ms;       // time of the mouse report being handled
    uint32_t edge_ms;      // when the cursor came to rest at the shared edge
    uint8_t leds[2];

    // what the active PC was last sent
    uint8_t sent_mods, sent_keys[6];
    uint8_t sent_buttons;
    uint16_t sent_consumer;

    // keys held during a switch stay hidden from the new PC until released
    uint8_t sup_mods, sup_keys[6];

    // keys used by a hotkey combo stay hidden until released
    uint8_t combo_keys[6];

    // Right Ctrl double tap
    bool rctrl_down, rctrl_clean;
    uint32_t rctrl_down_ms, last_tap_ms;
    bool have_tap;
} s;

static src_t *find_src(uint8_t id, bool create) {
    for (int i = 0; i < MAX_SRC; i++)
        if (s.src[i].used && s.src[i].src == id) return &s.src[i];
    if (!create) return NULL;
    for (int i = 0; i < MAX_SRC; i++) {
        if (!s.src[i].used) {
            memset(&s.src[i], 0, sizeof(src_t));
            s.src[i].used = true;
            s.src[i].src = id;
            return &s.src[i];
        }
    }
    return NULL;
}

static bool has_key(const uint8_t keys[6], uint8_t k) {
    for (int i = 0; i < 6; i++) if (keys[i] == k) return true;
    return false;
}

static void del_key(uint8_t keys[6], uint8_t k) {
    for (int i = 0; i < 6; i++) if (keys[i] == k) keys[i] = 0;
}

static void merged(uint8_t *mods, uint8_t keys[6], uint8_t *buttons) {
    uint8_t n = 0;
    *mods = 0;
    *buttons = 0;
    memset(keys, 0, 6);
    for (int i = 0; i < MAX_SRC; i++) {
        if (!s.src[i].used) continue;
        *mods |= s.src[i].mods;
        *buttons |= s.src[i].buttons;
        for (int k = 0; k < 6; k++) {
            uint8_t key = s.src[i].keys[k];
            if (key && !has_key(keys, key) && n < 6) keys[n++] = key;
        }
    }
}

// Sends the merged keyboard state to the active PC, minus suppressed keys.
static void push_keyboard(void) {
    uint8_t mods, keys[6], buttons;
    merged(&mods, keys, &buttons);

    // a suppressed key is released for good once nobody holds it
    s.sup_mods &= mods;
    for (int i = 0; i < 6; i++) {
        if (s.sup_keys[i] && !has_key(keys, s.sup_keys[i])) s.sup_keys[i] = 0;
        if (s.combo_keys[i] && !has_key(keys, s.combo_keys[i])) s.combo_keys[i] = 0;
    }
    mods &= (uint8_t)~s.sup_mods;
    for (int i = 0; i < 6; i++) {
        if (s.sup_keys[i]) del_key(keys, s.sup_keys[i]);
        if (s.combo_keys[i]) del_key(keys, s.combo_keys[i]);
    }
    // close gaps so the report stays packed
    uint8_t packed[6] = {0}, n = 0;
    for (int i = 0; i < 6; i++) if (keys[i]) packed[n++] = keys[i];

    if (mods == s.sent_mods && memcmp(packed, s.sent_keys, 6) == 0) return;
    s.sent_mods = mods;
    memcpy(s.sent_keys, packed, 6);
    if (s.out.send_kbd) s.out.send_kbd(s.active, mods, packed);
}

static uint16_t to_abs(float v, uint16_t size) {
    if (size < 2) return 0;
    float a = v * 32767.0f / (float)(size - 1);
    if (a < 0) a = 0;
    if (a > 32767.0f) a = 32767.0f;
    return (uint16_t)(a + 0.5f);
}

static void send_pointer(uint8_t buttons, int8_t wheel, int8_t pan) {
    if (!s.out.send_abs) return;
    s.out.send_abs(s.active, buttons, to_abs(s.x, s.lay.w[s.active]), to_abs(s.y, s.lay.h[s.active]), wheel, pan);
}

static void release_active(void) {
    static const uint8_t none[6] = {0};
    if (s.out.send_kbd) s.out.send_kbd(s.active, 0, none);
    if (s.game) {
        if (s.out.send_rel) s.out.send_rel(s.active, 0, 0, 0, 0, 0);
    } else {
        send_pointer(0, 0, 0);
    }
    if (s.sent_consumer && s.out.send_consumer) s.out.send_consumer(s.active, 0);
    s.sent_mods = 0;
    memset(s.sent_keys, 0, 6);
    s.sent_buttons = 0;
    s.sent_consumer = 0;
}

static void do_switch(uint8_t pc, float new_x, float new_y) {
    if (pc > 1 || pc == s.active) return;
    release_active();

    // whatever is held now must not leak into the new PC
    uint8_t mods, keys[6], buttons;
    merged(&mods, keys, &buttons);
    s.sup_mods = mods;
    memcpy(s.sup_keys, keys, 6);

    s.active = pc;
    s.x = new_x;
    s.y = new_y;
    s.overshoot = 0;
    s.edge_ms = s.now_ms;  // the entry edge is the way back: it waits like any edge just reached
    if (s.out.on_switch) s.out.on_switch(pc);
    if (s.out.set_keyboard_leds) s.out.set_keyboard_leds(s.leds[pc]);
    if (!s.game) send_pointer(0, 0, 0); // place the cursor right away
}

void km_core_init(const km_layout_t *layout, const km_out_t *out) {
    memset(&s, 0, sizeof(s));
    s.lay = layout ? *layout : KM_LAYOUT_DEFAULT;
    if (out) s.out = *out;
    s.ready[0] = s.ready[1] = true;
    s.x = s.lay.w[0] / 2.0f;
    s.y = s.lay.h[0] / 2.0f;
}

void km_core_begin(uint8_t pc) {
    s.ready[0] = s.ready[1] = false;
    s.active = pc > 1 ? KM_PC1 : pc;
    s.x = s.lay.w[s.active] / 2.0f;
    s.y = s.lay.h[s.active] / 2.0f;
    s.overshoot = 0;
}

void km_core_set_ready(uint8_t pc, bool ready) {
    if (pc > 1) return;
    s.ready[pc] = ready;
    if (!ready && s.active == pc && s.ready[pc ^ 1]) km_core_switch(pc ^ 1);  // the active PC went
    else if (ready && s.active != pc && !s.ready[s.active]) km_core_switch(pc);  // it's gone, this one came
}

void km_core_switch(uint8_t pc) {
    if (pc > 1 || !s.ready[pc]) return;
    do_switch(pc, s.lay.w[pc] / 2.0f, s.lay.h[pc] / 2.0f);
}

void km_core_toggle(void) { km_core_switch(s.active ^ 1); }

void km_core_set_game(bool on) {
    if (on == s.game) return;
    release_active();
    s.game = on;
    if (s.out.on_action) s.out.on_action(on ? KM_ACT_GAME_ON : KM_ACT_GAME_OFF);
}

void km_core_set_screen(uint8_t pc, uint16_t w, uint16_t h) {
    if (pc > 1 || w < 2 || h < 2) return;
    s.lay.w[pc] = w;
    s.lay.h[pc] = h;
    if (pc == s.active) {
        if (s.x > w - 1) s.x = w - 1;
        if (s.y > h - 1) s.y = h - 1;
    }
}

void km_core_set_edge(uint16_t hold_ms, uint16_t push_px) {
    s.lay.hold_ms = hold_ms;
    s.lay.push_px = push_px;
}

void km_core_get_edge(uint16_t *hold_ms, uint16_t *push_px) {
    *hold_ms = s.lay.hold_ms;
    *push_px = s.lay.push_px;
}

void km_core_set_side(int8_t pc2_side) { s.lay.pc2_side = pc2_side < 0 ? -1 : pc2_side > 0 ? +1 : 0; }

static void hotkeys(uint8_t old_mods, const uint8_t old_keys[6], uint8_t mods, const uint8_t keys[6], uint32_t now) {
    bool rctrl = mods & MOD_RCTRL, was = old_mods & MOD_RCTRL;
    bool other = (mods & (uint8_t)~MOD_RCTRL) != 0;
    for (int i = 0; i < 6; i++) if (keys[i]) other = true;

    // Right Ctrl tapped twice on its own
    if (rctrl && !was) { s.rctrl_down = true; s.rctrl_clean = !other; s.rctrl_down_ms = now; }
    if (rctrl && other) s.rctrl_clean = false;
    if (!rctrl && was && s.rctrl_down) {
        s.rctrl_down = false;
        if (s.rctrl_clean && now - s.rctrl_down_ms < s.lay.tap_ms) {
            if (s.have_tap && now - s.last_tap_ms < s.lay.tap_ms) { s.have_tap = false; km_core_toggle(); }
            else { s.have_tap = true; s.last_tap_ms = now; }
        } else {
            s.have_tap = false;
        }
    }

    // newly pressed keys
    for (int i = 0; i < 6; i++) {
        uint8_t k = keys[i];
        if (!k || has_key(old_keys, k)) continue;
        if (k == KEY_SCRLOCK) {
            s.locked = !s.locked;
            if (s.out.on_action) s.out.on_action(s.locked ? KM_ACT_LOCK_ON : KM_ACT_LOCK_OFF);
        }
        if (!rctrl) continue;
        km_action_t a = 0;
        if (k == KEY_G) { km_core_set_game(!s.game); a = 0; }
        else if (k == KEY_P) a = KM_ACT_PAIR;
        else if (k == KEY_F12) a = KM_ACT_FORGET;
        else if (k == KEY_S) a = (mods & MOD_SHIFTS) ? KM_ACT_SETUP_DE : KM_ACT_SETUP;
        else if (k == KEY_V) a = KM_ACT_TYPE_CLIP;
        else continue;
        for (int c = 0; c < 6; c++) if (!s.combo_keys[c]) { s.combo_keys[c] = k; break; }
        if (a && s.out.on_action) s.out.on_action(a);
    }
}

void km_core_kbd(uint8_t src, uint8_t mods, const uint8_t keys[6], uint32_t now_ms) {
    src_t *p = find_src(src, true);
    if (!p) return;
    uint8_t old_mods, old_keys[6], b;
    merged(&old_mods, old_keys, &b);
    p->mods = mods;
    memcpy(p->keys, keys, 6);
    uint8_t new_mods, new_keys[6];
    merged(&new_mods, new_keys, &b);
    hotkeys(old_mods, old_keys, new_mods, new_keys, now_ms);
    push_keyboard();
}

static int8_t clamp8(int32_t v) { return (int8_t)(v < -127 ? -127 : (v > 127 ? 127 : v)); }

void km_core_mouse(uint8_t src, uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel, int8_t pan, uint32_t now_ms) {
    src_t *p = find_src(src, true);
    if (!p) return;
    p->buttons = buttons;
    uint8_t mods, keys[6], all;
    merged(&mods, keys, &all);

    if (s.game) { // relative reports, no edge switching
        int32_t rx = dx, ry = dy;
        do {
            int8_t cx = clamp8(rx), cy = clamp8(ry);
            if (s.out.send_rel) s.out.send_rel(s.active, all, cx, cy, wheel, pan);
            rx -= cx; ry -= cy; wheel = 0; pan = 0;
        } while (rx || ry);
        s.sent_buttons = all;
        return;
    }

    float v = sqrtf((float)dx * dx + (float)dy * dy);
    float gain = s.lay.speed * (1.0f + s.lay.accel * (v > 30.0f ? 30.0f : v) / 10.0f);
    float w = s.lay.w[s.active], h = s.lay.h[s.active];
    float nx = s.x + dx * gain;
    s.y += dy * gain;
    if (s.y < 0) s.y = 0;
    if (s.y > h - 1) s.y = h - 1;

    // which edge leads to the other PC? Not known yet: whichever side edge is being pushed
    int8_t toward = (s.active == KM_PC1) ? s.lay.pc2_side : (int8_t)-s.lay.pc2_side;
    if (!toward) toward = nx < 0 ? -1 : +1;
    float edge = toward > 0 ? w - 1 : 0;
    float past = toward > 0 ? nx - edge : edge - nx;
    bool resting = s.x == edge;  // already at that edge before this move
    s.now_ms = now_ms;

    if (past > 0) {
        if (!resting) s.overshoot = 0;  // arriving: the rest of this move is dropped
        else if ((uint32_t)(now_ms - s.edge_ms) >= s.lay.hold_ms) s.overshoot += past;
        uint8_t other = s.active ^ 1;
        bool can = !s.locked && all == 0 && s.ready[other];
        if (can && s.overshoot >= s.lay.push_px) {
            if (!s.lay.pc2_side) {
                s.lay.pc2_side = s.active == KM_PC1 ? toward : (int8_t)-toward;
                if (s.out.on_side_learned) s.out.on_side_learned(s.lay.pc2_side);
            }
            float frac = h > 1 ? s.y / (h - 1) : 0.5f;
            float ow = s.lay.w[other], oh = s.lay.h[other];
            float enter_x = toward > 0 ? 0 : ow - 1;
            do_switch(other, enter_x, frac * (oh - 1));
            return;
        }
        nx = edge;
    } else {
        s.overshoot = 0;
    }
    if (nx < 0) nx = 0;
    if (nx > w - 1) nx = w - 1;
    if (nx == edge && !resting) s.edge_ms = now_ms;  // just reached it: rests there first
    s.x = nx;
    send_pointer(all, wheel, pan);
    s.sent_buttons = all;
}

void km_core_consumer(uint8_t src, uint16_t usage) {
    (void)src;
    if (usage == s.sent_consumer) return;
    s.sent_consumer = usage;
    if (s.out.send_consumer) s.out.send_consumer(s.active, usage);
}

void km_core_src_gone(uint8_t src) {
    src_t *p = find_src(src, false);
    if (!p) return;
    p->used = false;
    push_keyboard();
}

void km_core_pc_leds(uint8_t pc, uint8_t leds) {
    if (pc > 1) return;
    s.leds[pc] = leds;
    if (pc == s.active && s.out.set_keyboard_leds) s.out.set_keyboard_leds(leds);
}

uint8_t km_core_active(void) { return s.active; }
bool km_core_game(void) { return s.game; }
bool km_core_locked(void) { return s.locked; }
void km_core_cursor(float *x, float *y) { *x = s.x; *y = s.y; }
