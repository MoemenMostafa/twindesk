// Host-side tests for the shared firmware code: link protocol, HID parser and switching logic.
// Build and run:  make -C firmware/tests

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "hid_parser.h"
#include "km_core.h"
#include "km_proto.h"

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---------------- protocol ---------------- */
static void test_proto(void) {
    uint8_t buf[KM_MAX_FRAME * 3];
    uint8_t p[8] = {0x81, 0x02, 0, 0x04, 0x05, 0, 0, 0};
    size_t n = 0;
    buf[n++] = 0x00; buf[n++] = KM_SYNC; buf[n++] = 0x99; // noise, including a stray sync byte
    n += km_encode(KM_T_KBD, p, 8, &buf[n]);
    n += km_encode(KM_T_CMD_PAIR, NULL, 0, &buf[n]);
    km_decoder_t d;
    km_decoder_init(&d);
    int got = 0;
    for (size_t i = 0; i < n; i++) {
        if (km_decoder_push(&d, buf[i])) {
            got++;
            if (got == 1) { CHECK(d.f.type == KM_T_KBD); CHECK(d.f.len == 8); CHECK(memcmp(d.f.payload, p, 8) == 0); }
            if (got == 2) { CHECK(d.f.type == KM_T_CMD_PAIR); CHECK(d.f.len == 0); }
        }
    }
    CHECK(got == 2);
    // corrupted frame is rejected
    n = km_encode(KM_T_KBD, p, 8, buf);
    buf[5] ^= 0x40;
    got = 0;
    for (size_t i = 0; i < n; i++) got += km_decoder_push(&d, buf[i]);
    CHECK(got == 0);
    CHECK(km_encode(KM_T_REPORT, p, KM_MAX_PAYLOAD + 1, buf) == 0);
    CHECK(km_encode(KM_T_SIGNAL, p, 5, buf) == 9 && buf[1] == 0x14);
}

/* ---------------- HID parser ---------------- */
static const uint8_t boot_kbd_desc[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01,
    0x95, 0x08, 0x75, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x05, 0x08, 0x19, 0x01,
    0x29, 0x05, 0x95, 0x05, 0x75, 0x01, 0x91, 0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01, 0x05, 0x07,
    0x19, 0x00, 0x2A, 0xFF, 0x00, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x95, 0x06, 0x75, 0x08, 0x81, 0x00,
    0xC0};

// Logitech-style mouse: report ID 2, 16 buttons, 12-bit X/Y, wheel, AC Pan
static const uint8_t logi_mouse_desc[] = {
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x02, 0x09, 0x01, 0xA1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x10, 0x15, 0x00, 0x25, 0x01, 0x95, 0x10, 0x75, 0x01, 0x81, 0x02,
    0x05, 0x01, 0x16, 0x01, 0xF8, 0x26, 0xFF, 0x07, 0x75, 0x0C, 0x95, 0x02, 0x09, 0x30, 0x09, 0x31, 0x81, 0x06,
    0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x09, 0x38, 0x81, 0x06,
    0x05, 0x0C, 0x0A, 0x38, 0x02, 0x95, 0x01, 0x81, 0x06,
    0xC0, 0xC0,
    // consumer control, report ID 3, one 16-bit array slot
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x03, 0x75, 0x10, 0x95, 0x01, 0x15, 0x01, 0x26, 0xFF, 0x02,
    0x19, 0x01, 0x2A, 0xFF, 0x02, 0x81, 0x00, 0xC0};

// NKRO keyboard: modifiers + 120-bit key bitmap (usages 0x00..0x77), report ID 1
static const uint8_t nkro_desc[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x19, 0x00, 0x29, 0x77, 0x95, 0x78, 0x81, 0x02, 0xC0};

static void test_parser(void) {
    hidp_layout_t lay;
    hidp_result_t r;

    CHECK(hidp_parse(boot_kbd_desc, sizeof boot_kbd_desc, &lay));
    CHECK(!lay.uses_ids);
    uint8_t rep[8] = {0x02, 0, 0x04, 0x05, 0, 0, 0, 0}; // LShift + a + b
    CHECK(hidp_process(&lay, 0, rep, 8, &r));
    CHECK(r.has_kbd && r.mods == 0x02 && r.keys[0] == 0x04 && r.keys[1] == 0x05 && r.keys[2] == 0);
    uint8_t phantom[8] = {0, 0, 1, 1, 1, 1, 1, 1};
    CHECK(!hidp_process(&lay, 0, phantom, 8, &r));

    CHECK(hidp_parse(logi_mouse_desc, sizeof logi_mouse_desc, &lay));
    CHECK(lay.uses_ids && lay.count == 2);
    // buttons: left+middle(bit0, bit2); X = -5 (12 bit 0xFFB), Y = +300 (0x12C); wheel -1; pan +2
    uint8_t m[7];
    memset(m, 0, sizeof m);
    m[0] = 0x05; m[1] = 0x00;
    uint32_t xy = (0xFFBu) | (0x12Cu << 12);
    m[2] = xy & 0xFF; m[3] = (xy >> 8) & 0xFF; m[4] = (xy >> 16) & 0xFF;
    m[5] = 0xFF; m[6] = 0x02;
    CHECK(hidp_process(&lay, 2, m, 7, &r));
    CHECK(r.has_mouse && r.buttons == 0x05 && r.dx == -5 && r.dy == 300 && r.wheel == -1 && r.pan == 2);
    uint8_t c[2] = {0xE9, 0x00}; // volume up
    CHECK(hidp_process(&lay, 3, c, 2, &r));
    CHECK(r.has_consumer && r.consumer == 0xE9);
    CHECK(!hidp_process(&lay, 9, c, 2, &r)); // unknown report id

    CHECK(hidp_parse(nkro_desc, sizeof nkro_desc, &lay));
    uint8_t k[16];
    memset(k, 0, sizeof k);
    k[0] = 0x10;                 // Right Ctrl
    k[1 + (0x04 >> 3)] |= 1 << (0x04 & 7); // a
    k[1 + (0x2C >> 3)] |= 1 << (0x2C & 7); // space
    CHECK(hidp_process(&lay, 1, k, 16, &r));
    CHECK(r.has_kbd && r.mods == 0x10 && r.keys[0] == 0x04 && r.keys[1] == 0x2C);

    hidp_boot_mouse(&lay);
    uint8_t bm[3] = {0x01, 0xFE, 0x03};
    CHECK(hidp_process(&lay, 0, bm, 3, &r));
    CHECK(r.buttons == 1 && r.dx == -2 && r.dy == 3 && r.wheel == 0);
}

/* ---------------- switching logic ---------------- */
// Mouse reports a second apart: the cursor has always rested at an edge long enough (hold_ms)
static uint32_t T(void) { static uint32_t t; return t += 1000; }

static struct { int kbd, abs, rel, sw; uint8_t pc, mods, keys[6], buttons; uint16_t x, y; int act; } o;
static void o_kbd(uint8_t pc, uint8_t mods, const uint8_t keys[6]) { o.kbd++; o.pc = pc; o.mods = mods; memcpy(o.keys, keys, 6); }
static void o_abs(uint8_t pc, uint8_t b, uint16_t x, uint16_t y, int8_t w, int8_t p) { (void)w; (void)p; o.abs++; o.pc = pc; o.buttons = b; o.x = x; o.y = y; }
static void o_rel(uint8_t pc, uint8_t b, int8_t dx, int8_t dy, int8_t w, int8_t p) { (void)b; (void)dx; (void)dy; (void)w; (void)p; o.rel++; o.pc = pc; }
static void o_sw(uint8_t pc) { o.sw++; (void)pc; }
static void o_act(km_action_t a) { o.act = a; }

static void test_core(void) {
    km_layout_t lay = KM_LAYOUT_DEFAULT;
    lay.accel = 0; lay.speed = 1; lay.push_px = 20;
    km_out_t out = {.send_kbd = o_kbd, .send_abs = o_abs, .send_rel = o_rel, .on_switch = o_sw, .on_action = o_act};
    km_core_init(&lay, &out);
    memset(&o, 0, sizeof o);
    uint8_t none[6] = {0};
    float x, y;

    // cursor starts centred on PC 1 (2560x1440); move to y = 360 (25%) and to the right edge
    km_core_mouse(0x81, 0, 0, -360, 0, 0, T());
    km_core_cursor(&x, &y);
    CHECK(fabsf(y - 359.5f) < 0.6f);
    km_core_mouse(0x81, 0, 1279, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC1);
    km_core_mouse(0x81, 0, 10, 0, 0, 0, T());       // 10 px past: not enough
    CHECK(km_core_active() == KM_PC1);
    km_core_mouse(0x81, 0x01, 15, 0, 0, 0, T());    // enough, but the left button is held
    CHECK(km_core_active() == KM_PC1);
    km_core_mouse(0x81, 0, 15, 0, 0, 0, T());       // released: switches
    CHECK(km_core_active() == KM_PC2);
    CHECK(o.sw == 1);
    km_core_cursor(&x, &y);
    CHECK(x == 0);
    CHECK(fabsf(y - 0.25f * 1079) < 1.0f);     // same relative height on the 1080p screen
    CHECK(o.pc == KM_PC2 && o.x == 0);

    // pushing back left past PC 2's left edge returns to PC 1 at its right edge
    km_core_mouse(0x81, 0, -25, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC1);
    km_core_cursor(&x, &y);
    CHECK(x == 2559);

    // Scroll Lock blocks crossing
    uint8_t sl[6] = {0x47};
    km_core_kbd(0x02, 0, sl, 1000);
    km_core_kbd(0x02, 0, none, 1050);
    CHECK(km_core_locked());
    km_core_mouse(0x81, 0, 200, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC1);
    km_core_kbd(0x02, 0, sl, 1100);
    km_core_kbd(0x02, 0, none, 1150);
    CHECK(!km_core_locked());

    // Right Ctrl double tap switches; keys held across a switch don't reach the new PC
    km_core_kbd(0x02, 0x10, none, 2000);
    km_core_kbd(0x02, 0x00, none, 2080);
    km_core_kbd(0x02, 0x10, none, 2200);
    km_core_kbd(0x02, 0x00, none, 2280);
    CHECK(km_core_active() == KM_PC2);
    uint8_t a[6] = {0x04};
    km_core_kbd(0x02, 0, a, 3000);
    CHECK(o.pc == KM_PC2 && o.keys[0] == 0x04);
    km_core_switch(KM_PC1);                      // 'a' still held
    km_core_kbd(0x03, 0, a, 3100);               // a second keyboard also presses 'a'
    CHECK(o.pc == KM_PC1 && o.keys[0] == 0);     // PC 1 never sees the held 'a'
    km_core_kbd(0x02, 0, none, 3200);
    km_core_kbd(0x03, 0, none, 3250);
    km_core_kbd(0x03, 0, a, 3300);               // pressed again after release: goes through
    CHECK(o.pc == KM_PC1 && o.keys[0] == 0x04);
    km_core_kbd(0x03, 0, none, 3400);

    // Right Ctrl + P asks for pairing, and P is not typed
    uint8_t p[6] = {0x13};
    km_core_kbd(0x02, 0x10, none, 4000);
    km_core_kbd(0x02, 0x10, p, 4050);
    CHECK(o.act == KM_ACT_PAIR);
    CHECK(o.keys[0] == 0);
    km_core_kbd(0x02, 0, none, 4100);

    // Right Ctrl + S opens the setup page, and S is not typed
    uint8_t ks[6] = {0x16};
    km_core_kbd(0x02, 0x10, none, 4200);
    km_core_kbd(0x02, 0x10, ks, 4250);
    CHECK(o.act == KM_ACT_SETUP);
    CHECK(o.keys[0] == 0);
    km_core_kbd(0x02, 0, none, 4300);

    // Right Ctrl + V types the latest shared text, and V is not typed
    uint8_t kv[6] = {0x19};
    o.act = 0;
    km_core_kbd(0x02, 0x10, none, 4310);
    km_core_kbd(0x02, 0x10, kv, 4320);
    CHECK(o.act == KM_ACT_TYPE_CLIP);
    CHECK(o.keys[0] == 0);
    km_core_kbd(0x02, 0, none, 4330);
    o.act = 0;
    km_core_kbd(0x02, 0, kv, 4340);  // V alone is just typing
    CHECK(o.act == 0 && o.keys[0] == 0x19);
    km_core_kbd(0x02, 0, none, 4350);

    // Right Ctrl + Shift (either) + S: the same, first setting that PC's keyboard to German
    o.act = 0;
    km_core_kbd(0x02, 0x10 | 0x02, none, 4400);
    km_core_kbd(0x02, 0x10 | 0x02, ks, 4450);
    CHECK(o.act == KM_ACT_SETUP_DE);
    CHECK(o.keys[0] == 0);
    km_core_kbd(0x02, 0, none, 4500);
    o.act = 0;
    km_core_kbd(0x02, 0x10 | 0x20, none, 4600);
    km_core_kbd(0x02, 0x10 | 0x20, ks, 4650);
    CHECK(o.act == KM_ACT_SETUP_DE);
    km_core_kbd(0x02, 0, none, 4700);
    // S alone, or with Shift alone, is just typing
    o.act = 0;
    km_core_kbd(0x02, 0x02, ks, 4800);
    CHECK(o.act == 0);
    km_core_kbd(0x02, 0, none, 4900);

    // game mode sends relative movement and never switches
    km_core_set_game(true);
    int before = o.rel;
    km_core_mouse(0x81, 0, 500, 0, 0, 0, T());
    CHECK(o.rel - before == 4);                  // 500 split into 127-sized chunks
    CHECK(km_core_active() == KM_PC1);
    km_core_set_game(false);

    // a PC that isn't connected is never switched to
    km_core_set_ready(KM_PC2, false);
    km_core_mouse(0x81, 0, 5000, 0, 0, 0, T());
    km_core_mouse(0x81, 0, 50, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC1);
}

/* ---------------- side learned from the first push ---------------- */
static int learned_calls;
static int8_t learned_side;
static void o_learned(int8_t side) { learned_calls++; learned_side = side; }

static void test_side_learning(void) {
    km_layout_t lay = KM_LAYOUT_DEFAULT;
    lay.accel = 0; lay.speed = 1; lay.push_px = 20;
    lay.pc2_side = 0;  // a fresh switch: nobody said where PC 2 is
    km_out_t out = {.send_kbd = o_kbd, .send_abs = o_abs, .send_rel = o_rel, .on_switch = o_sw,
                    .on_action = o_act, .on_side_learned = o_learned};
    km_core_init(&lay, &out);
    memset(&o, 0, sizeof o);
    learned_calls = 0;
    float x, y;

    // dragging past the left edge (button held): no switch, nothing learned
    km_core_mouse(0x81, 0x01, -1300, 0, 0, 0, T());
    km_core_mouse(0x81, 0x01, -30, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC1);
    CHECK(learned_calls == 0);

    // PC 1 pushed past its left edge: PC 2 is to the left, learned once
    km_core_mouse(0x81, 0, -30, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC2);
    CHECK(learned_calls == 1 && learned_side == -1);
    km_core_cursor(&x, &y);
    CHECK(x == lay.w[KM_PC2] - 1);             // entered PC 2 at its right edge, facing PC 1

    // PC 2's left edge now leads nowhere
    km_core_mouse(0x81, 0, -3000, 0, 0, 0, T());
    km_core_mouse(0x81, 0, -30, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC2);
    // its right edge goes back to PC 1, entering at PC 1's left edge
    km_core_mouse(0x81, 0, 3000, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC2);         // a fast move stops at the edge first
    km_core_mouse(0x81, 0, 30, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC1);
    km_core_cursor(&x, &y);
    CHECK(x == 0);
    CHECK(learned_calls == 1);

    // and PC 1's right edge leads nowhere now
    km_core_mouse(0x81, 0, 3000, 0, 0, 0, T());
    km_core_mouse(0x81, 0, 30, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC1);

    // unknown again, starting on PC 2: its right edge crossed means PC 1 is right of PC 2
    km_core_set_side(0);
    km_core_switch(KM_PC2);
    km_core_mouse(0x81, 0, 3000, 0, 0, 0, T());
    km_core_mouse(0x81, 0, 30, 0, 0, 0, T());
    CHECK(km_core_active() == KM_PC1);
    CHECK(learned_calls == 2 && learned_side == -1);

    // overshoot that flips from one edge to the other does not add up
    km_core_set_side(0);
    km_core_switch(KM_PC1);
    km_core_cursor(&x, &y);
    km_core_mouse(0x81, 0, (int16_t)(2559 - x), 0, 0, 0, T());
    km_core_mouse(0x81, 0, 15, 0, 0, 0, T());       // 15 past the right edge
    km_core_mouse(0x81, 0, -2559, 0, 0, 0, T());
    km_core_mouse(0x81, 0, -10, 0, 0, 0, T());      // 10 past the left: 15 + 10 would be enough
    CHECK(km_core_active() == KM_PC1);
    CHECK(learned_calls == 2);
}

/* ---------------- the cursor stops at the edge before it crosses ---------------- */
static void test_edge_stop(void) {
    km_layout_t lay = KM_LAYOUT_DEFAULT;
    lay.accel = 0; lay.speed = 1; lay.push_px = 20; lay.hold_ms = 150;
    km_out_t out = {.send_kbd = o_kbd, .send_abs = o_abs, .send_rel = o_rel, .on_switch = o_sw, .on_action = o_act};
    km_core_init(&lay, &out);
    memset(&o, 0, sizeof o);
    float x, y;

    // a fast move that would end 300 px past PC 1's right edge stops at the edge
    km_core_mouse(0x81, 0, 1580, 0, 0, 0, 1000);
    CHECK(km_core_active() == KM_PC1);
    km_core_cursor(&x, &y);
    CHECK(x == 2559);
    // the same flick going on: pushes within 150 ms of reaching the edge don't count
    km_core_mouse(0x81, 0, 40, 0, 0, 0, 1008);
    km_core_mouse(0x81, 0, 40, 0, 0, 0, 1140);
    CHECK(km_core_active() == KM_PC1);
    // after resting there 150 ms, a push of 20 px crosses
    km_core_mouse(0x81, 0, 10, 0, 0, 0, 1150);
    CHECK(km_core_active() == KM_PC1);
    km_core_mouse(0x81, 0, 10, 0, 0, 0, 1158);
    CHECK(km_core_active() == KM_PC2);

    // entering a PC counts as reaching its entry edge: pushing straight back waits too
    km_core_mouse(0x81, 0, -40, 0, 0, 0, 1166);
    CHECK(km_core_active() == KM_PC2);
    km_core_cursor(&x, &y);
    CHECK(x == 0);
    km_core_mouse(0x81, 0, -25, 0, 0, 0, 1310);
    CHECK(km_core_active() == KM_PC1);

    // landing exactly on the edge also starts the wait
    km_core_mouse(0x81, 0, -100, 0, 0, 0, 1400);
    km_core_mouse(0x81, 0, 100, 0, 0, 0, 1410);
    km_core_cursor(&x, &y);
    CHECK(x == 2559);
    km_core_mouse(0x81, 0, 30, 0, 0, 0, 1420);
    CHECK(km_core_active() == KM_PC1);
    // leaving the edge and coming back starts it again
    km_core_mouse(0x81, 0, -5, 0, 0, 0, 1600);
    km_core_mouse(0x81, 0, 50, 0, 0, 0, 1608);
    km_core_mouse(0x81, 0, 30, 0, 0, 0, 1616);
    CHECK(km_core_active() == KM_PC1);
    km_core_mouse(0x81, 0, 30, 0, 0, 0, 1760);
    CHECK(km_core_active() == KM_PC2);

    // set at run time: with no rest, the next push after arriving crosses
    km_core_init(&lay, &out);
    km_core_set_edge(0, 20);
    uint16_t hm, pp;
    km_core_get_edge(&hm, &pp);
    CHECK(hm == 0 && pp == 20);
    km_core_mouse(0x81, 0, 1580, 0, 0, 0, 5000);
    CHECK(km_core_active() == KM_PC1);         // still stops on arrival
    km_core_mouse(0x81, 0, 20, 0, 0, 0, 5008);
    CHECK(km_core_active() == KM_PC2);
    km_core_set_edge(150, 20);

    // the millisecond clock wrapping around changes nothing
    km_core_init(&lay, &out);
    km_core_mouse(0x81, 0, 1300, 0, 0, 0, 0xFFFFFFF0u);
    km_core_mouse(0x81, 0, 30, 0, 0, 0, 0x80);     // 144 ms later
    CHECK(km_core_active() == KM_PC1);
    km_core_mouse(0x81, 0, 30, 0, 0, 0, 0xA0);     // 176 ms later
    CHECK(km_core_active() == KM_PC2);
}

/* ---------------- which PC is active while PCs come and go ---------------- */
static void test_ready(void) {
    km_layout_t lay = KM_LAYOUT_DEFAULT;
    km_out_t out = {.send_kbd = o_kbd, .send_abs = o_abs, .send_rel = o_rel, .on_switch = o_sw, .on_action = o_act};

    // power-up: no PC is connected yet, and the switch stays on the PC it starts on
    km_core_init(&lay, &out);
    memset(&o, 0, sizeof o);
    km_core_begin(KM_PC1);
    CHECK(km_core_active() == KM_PC1);
    CHECK(o.sw == 0);
    km_core_set_ready(KM_PC1, true);             // PC 1 connects: nothing to do
    CHECK(km_core_active() == KM_PC1 && o.sw == 0);
    km_core_set_ready(KM_PC2, true);             // PC 2 connects too: still PC 1
    CHECK(km_core_active() == KM_PC1 && o.sw == 0);

    // PC 2 connects first: the active PC (1) is not there, so the switch moves to PC 2
    km_core_init(&lay, &out);
    memset(&o, 0, sizeof o);
    km_core_begin(KM_PC1);
    km_core_set_ready(KM_PC2, true);
    CHECK(km_core_active() == KM_PC2 && o.sw == 1);
    km_core_set_ready(KM_PC1, true);             // PC 1 comes later: no jump back
    CHECK(km_core_active() == KM_PC2 && o.sw == 1);

    // the active PC goes: over to the other one; it comes back: stay
    km_core_set_ready(KM_PC2, false);
    CHECK(km_core_active() == KM_PC1 && o.sw == 2);
    km_core_set_ready(KM_PC2, true);
    CHECK(km_core_active() == KM_PC1 && o.sw == 2);

    // both gone: stay where it was; the first one back takes over
    km_core_set_ready(KM_PC1, false);
    CHECK(km_core_active() == KM_PC2 && o.sw == 3);
    km_core_set_ready(KM_PC2, false);
    CHECK(km_core_active() == KM_PC2 && o.sw == 3);
    km_core_set_ready(KM_PC1, true);
    CHECK(km_core_active() == KM_PC1 && o.sw == 4);

    // starting on PC 2 (the PC that was active before a restart)
    km_core_init(&lay, &out);
    memset(&o, 0, sizeof o);
    km_core_begin(KM_PC2);
    CHECK(km_core_active() == KM_PC2 && o.sw == 0);
    km_core_set_ready(KM_PC2, true);
    CHECK(km_core_active() == KM_PC2 && o.sw == 0);
    km_core_switch(KM_PC1);                      // PC 1 not connected: no manual switch to it
    CHECK(km_core_active() == KM_PC2);
}

int main(void) {
    test_proto();
    test_parser();
    test_core();
    test_side_learning();
    test_edge_stop();
    test_ready();
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
