// Pointer acceleration that imitates each PC's own. The cursor is placed with absolute positions
// (edge switching needs to know where it is), so the PC never runs its acceleration: this does,
// with the PC's own curve. Pure math, no ESP-IDF: also builds on the host (tests/test_curves.c).

#ifndef PTR_CURVES_H
#define PTR_CURVES_H

#include <stdint.h>

typedef enum {
    CURVE_LIBINPUT = 0,   // Linux (GNOME, KDE, ...): libinput's adaptive profile for a mouse
    CURVE_MAC_TABLE = 1,  // macOS, generic mouse: IOHIDFamily's built-in acceleration table
    CURVE_MAC_PARAM = 2,  // macOS, parametric curves (HIDAccelCurves), as some devices get
    CURVE_WINDOWS = 3,    // Windows, "Enhance pointer precision" on (RawAccel's emulation of it)
    CURVE_SIMPLE = 4,     // a plain S-curve: constant gain, rising for fast moves
    CURVE_KINDS
} curve_kind_t;

typedef struct {
    uint8_t kind;   // curve_kind_t
    float speed;    // libinput: the OS speed setting, -1..1 (0 = default)
                    // macOS: tracking speed, 0..3 (0.6875 = default; `defaults read -g com.apple.mouse.scaling`)
                    // Windows: pointer-speed multiplier (1 = slider in the middle, 10 of 20)
                    // simple: pixels per count when moving slowly
    float accel;    // simple only: extra gain at full speed (2 = up to 3x)
    float dpi;      // mouse resolution the OS assumes: libinput 1000, macOS 400
} curve_cfg_t;

typedef struct {
    int64_t t_prev_us;   // previous motion report, 0 = none
    double v_last;       // libinput: previous velocity, units per us
    double v_smooth;     // simple: smoothed speed, counts per ms
    double rx, ry;       // sub-pixel remainders
    // macOS table, built for one tracking speed and dpi
    float built_speed, built_dpi;
    uint8_t nseg;
    double seg_x[12], seg_m[12], seg_b[12];
} curve_state_t;

void curve_default(curve_cfg_t *c, uint8_t kind);
void curve_reset(curve_state_t *st);
const char *curve_name(uint8_t kind);

// One mouse report of (dx, dy) counts at time t_us -> movement in screen pixels (points on a Mac).
void curve_scale(const curve_cfg_t *c, curve_state_t *st, int64_t t_us, double dx, double dy, double *ox, double *oy);
// The same, in whole pixels; the fraction carries over to the next report.
void curve_apply(const curve_cfg_t *c, curve_state_t *st, int64_t t_us, int16_t *dx, int16_t *dy);
// Pixels per count for a steady move at `cpms` counts per ms, with a report every `period_ms`.
double curve_gain(const curve_cfg_t *c, double cpms, double period_ms);

#endif
