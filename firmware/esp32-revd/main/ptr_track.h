// Pointer timeline for the PC links: puts the mouse's uneven reports back on an even timeline, reads
// the position `delay` behind now, keeps the pointer moving through the mouse's short silences (a
// bridge, easing off), and never steps it back when the held reports then arrive at once.
// Positions are int32: absolute positions (0..PT_ABS_MAX), or relative movement summed up.
// Pure C, host-tested (firmware/tests/test_track.c).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define PT_BRIDGE_US 60000    // past the newest report, speed eases to 0 over this; and no bridge once
                              // the newest report is this old (the hand stopped)
#define PT_RECOVER_US 150000  // after a bridge, an axis holds against stepping back for at most this
#define PT_GLIDE_US 40000     // absolute: what a bridge overshot is taken back over this long
#define PT_ABS_MAX 32767      // absolute positions run 0..PT_ABS_MAX

typedef struct { int64_t t; int32_t x, y; } pt_point_t;

typedef struct {
    bool absolute;          // absolute positions (else relative movement summed up)
    pt_point_t p[8];        // recent positions on an even timeline, newest last
    uint8_t n;
    int64_t raw_last;       // when the newest report arrived
    float gap_est;          // usual time between reports, us (starts 10000)
    int64_t delay;          // the delay last asked for (places a late burst back on the timeline)
    bool burst;             // the reports now arriving were held by the mouse
    int32_t off_x, off_y;   // relative: what a bridge overshot and was kept, added to every report
    bool out_valid;
    int32_t out_x, out_y;   // last position given out
    int8_t rec_dx, rec_dy;  // bridge direction per axis while recovering, 0 = none
    int64_t rec_until;      // recovery ends here at the latest
    int32_t g_x, g_y;       // absolute: overshoot being taken back, fading to 0 from g_t0
    int64_t g_t0;
    bool starving;          // ran past the newest report while the hand was moving
    bool bridging;          // ... and extrapolated
    uint32_t starved, bridged;
} ptr_track_t;

void ptr_track_reset(ptr_track_t *k, bool absolute);

// A report: x, y as of `now`. Absolute: a jump of over 2000 after a still hand (new PC, centre) goes
// straight there instead of gliding.
void ptr_track_in(ptr_track_t *k, int64_t now, int32_t x, int32_t y);

// The position to show at `now`, delay_us behind. Writes x, y whenever there is any position; returns
// true when it differs from the last one given out.
bool ptr_track_out(ptr_track_t *k, int64_t now, int64_t delay_us, int32_t *x, int32_t *y);

// The pointer moved to the other PC: end this timeline where the hand last was, at once, with no
// bridge and no taking back (relative keeps what was already shown).
void ptr_track_settle(ptr_track_t *k, int64_t now);

// Relative: is any movement still to go out? x, y: the sum last given to ptr_track_in; sent_x, sent_y:
// what has gone out. Not just sum against sent: a bridge's kept overshoot (off_x, off_y) went out too.
bool ptr_track_due(const ptr_track_t *k, int32_t x, int32_t y, int32_t sent_x, int32_t sent_y);

// Relative reports carry 16 bits per axis (+-32767): the next step from *sent towards target, with
// *sent moved by it. What doesn't fit goes out on the next call.
int16_t ptr_track_rel_step(int32_t target, int32_t *sent);

// Smoothing off, relative: the next report's step from the sums (x, y) not sent yet, counted as sent
// at once so two tasks never send the same move; a refused report is put back (sent -= step). Sums that
// have all gone out start at 0 again. Returns false when nothing waits.
bool ptr_raw_take(int32_t *x, int32_t *y, int32_t *sent_x, int32_t *sent_y, int16_t *dx, int16_t *dy);

// A helper's setup line "smooth on|off" ("Smooth pointer" in its menu): 1 on, 0 off, -1 not that line.
int ptr_smooth_line(const char *line);
