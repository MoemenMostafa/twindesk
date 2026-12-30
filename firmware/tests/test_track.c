// Host checks for esp32-revd/main/ptr_track.c: the pointer timeline, gap bridging and recovery.
// Times in us. Unless a test says otherwise: one report every 10 ms at 1 unit/ms, smoothing 20 ms,
// the PC link asks for the position every 2 ms, and the timeline is relative.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptr_track.h"

static int fails;
static void near(const char *what, double got, double want, double tol) {
    int ok = fabs(got - want) <= tol;
    if (!ok) fails++;
    printf("%s %-60s got %.4f want %.4f\n", ok ? "ok  " : "FAIL", what, got, want);
}

#define T0 1000000LL
#define MS 1000LL
#define DELAY (20 * MS)

static ptr_track_t k;

static int32_t out_at(int64_t t) {
    int32_t x = 0, y = 0;
    ptr_track_out(&k, T0 + t, DELAY, &x, &y);
    return x;
}
static void in_at(int64_t t, int32_t x) { ptr_track_in(&k, T0 + t, x, 0); }

// Reports at x = x0 + v * t/ms every 10 ms from 0 to `until` (inclusive), sampling every 2 ms.
static int32_t lead_in_v(int64_t until, bool absolute, int32_t x0, int32_t v) {
    ptr_track_reset(&k, absolute);
    int32_t x = 0;
    for (int64_t t = 0; t <= until; t += 2 * MS) {
        if (t % (10 * MS) == 0) in_at(t, x0 + v * (int32_t)(t / MS));
        x = out_at(t);
    }
    return x;
}
static int32_t lead_in(int64_t until, bool absolute) { return lead_in_v(until, absolute, 0, 1); }

// Steps between 2 ms samples from `from` to `to`, with no further reports unless `feed` adds them.
typedef struct { int32_t first, last, max, min, max_up, max_down; int stall_ms; } run_t;
static run_t run(int64_t from, int64_t to, int32_t prev, void (*feed)(int64_t t)) {
    run_t r = {prev, prev, prev, prev, 0, 0, 0};
    int stall = 0;
    for (int64_t t = from; t <= to; t += 2 * MS) {
        if (feed) feed(t);
        int32_t x = out_at(t);
        int32_t d = x - prev;
        if (d > r.max_up) r.max_up = d;
        if (-d > r.max_down) r.max_down = -d;
        stall = d ? 0 : stall + 2;
        if (stall > r.stall_ms) r.stall_ms = stall;
        if (x > r.max) r.max = x;
        if (x < r.min) r.min = x;
        if (t == from) r.first = x;
        r.last = prev = x;
    }
    return r;
}

static void steady_follows_delayed(void) {
    ptr_track_reset(&k, false);
    int maxerr = 0;
    for (int64_t t = 0; t <= 200 * MS; t += 2 * MS) {
        if (t % (10 * MS) == 0) in_at(t, (int32_t)(t / MS));
        int32_t x = out_at(t);
        if (t >= 40 * MS) {
            int e = abs(x - (int)((t - DELAY) / MS));
            if (e > maxerr) maxerr = e;
        }
    }
    near("steady: output = input 20 ms ago (max error)", maxerr, 0, 1);
    near("steady: never bridged", k.bridged, 0, 0);
}

static void gap_keeps_moving(void) {
    int32_t prev = lead_in(100 * MS, false), max = prev;
    int every_step = 1;
    for (int64_t t = 102 * MS; t < 140 * MS; t += 2 * MS) {
        int32_t x = out_at(t);
        if (x <= prev) every_step = 0;
        if (x > max) max = x;
        prev = x;
    }
    near("gap 40 ms: output moves on every step", every_step, 1, 0);
    near("gap 40 ms: travel past newest point within 0..30", max - 100, 15, 15);
    near("gap 40 ms: bridged once", k.bridged, 1, 0);
}

static void bridge_eases_off(void) {
    run_t r = run(102 * MS, 300 * MS, lead_in(100 * MS, false), NULL);
    near("gap 100 ms: no backward step", r.max_down, 0, 0);
    near("gap 100 ms: bridge travelled 20..30 past newest", r.max - 100, 25, 5);
    near("gap 100 ms (relative): the overshoot stays, no take-back", r.last, r.max, 0);
}

// The mouse held 4 reports for 40 ms, then sent them at once; then its usual beat.
static void feed_burst(int64_t t) {
    if (t == 140 * MS)
        for (int i = 1; i <= 4; i++) in_at(t, 100 + 10 * i);
    else if (t > 140 * MS && t % (10 * MS) == 0)
        in_at(t, (int32_t)(t / MS));
}
static void burst_smooth(void) {
    run_t r = run(102 * MS, 300 * MS, lead_in(100 * MS, false), feed_burst);
    near("burst: no backward step", r.max_down, 0, 0);
    near("burst: no jump (largest 2 ms step, steady is 2)", r.max_up, 2, 2);
    near("burst: no freeze (longest still stretch, ms)", r.stall_ms, 4, 4);
    near("burst: back on the real path 20 ms behind by 300 ms", r.last, 280, 1);
}

static void feed_stopped(int64_t t) {
    if (t % (10 * MS) == 0) in_at(t, 100);  // the hand stopped: same position
}
static void stop_in_gap_relative(void) {
    run_t r = run(102 * MS, 400 * MS, lead_in(100 * MS, false), feed_stopped);
    near("stop in gap (relative): overshoot within 0..30", r.max - 100, 15, 15);
    near("stop in gap (relative): never steps back", r.max_down, 0, 0);
    near("stop in gap (relative): stays where it went", r.last, r.max, 0);
}
static void stop_in_gap_absolute(void) {
    int32_t prev = lead_in(100 * MS, true);
    run_t a = run(102 * MS, 158 * MS, prev, feed_stopped);
    run_t b = run(160 * MS, 202 * MS, a.last, feed_stopped);
    run_t c = run(204 * MS, 400 * MS, b.last, feed_stopped);
    near("stop in gap (absolute): overshoot within 0..30", a.max - 100, 15, 15);
    near("stop in gap (absolute): no backward step while bridging", a.max_down, 0, 0);
    near("stop in gap (absolute): glides back (largest step back)", b.max_down, 1, 1);
    near("stop in gap (absolute): back at the real x 40 ms after", b.last, 100, 0);
    near("stop in gap (absolute): stays there", c.last, 100, 0);
}

// The usual stop: the hand slows from 1 unit/ms to 0 over 50 ms. The bridge carries on only at the
// last, slow speed, so the overshoot stays small.
static void feed_slowing(int64_t t) {
    if (t <= 150 * MS && t % (10 * MS) == 0) {
        int64_t u = (t - 100 * MS) / MS;
        in_at(t, (int32_t)(100 + u - u * u / 100));
    }
}
static void slow_stop_small_overshoot(void) {
    run_t r = run(102 * MS, 400 * MS, lead_in(100 * MS, false), feed_slowing);
    near("slow stop (relative): overshoot past 125 within 0..6", r.max - 125, 3, 3);
    near("slow stop (relative): no take-back", r.max_down, 0, 0);
    r = run(102 * MS, 400 * MS, lead_in(100 * MS, true), feed_slowing);
    near("slow stop (absolute): settles where the hand stopped", r.last, 125, 0);
}

static void feed_reverse(int64_t t) {
    if (t >= 140 * MS && t % (10 * MS) == 0) in_at(t, (int32_t)(90 - (t - 140 * MS) / MS));  // -1 unit/ms
}
static void reverse_after_gap(bool absolute) {
    int32_t prev = lead_in(100 * MS, absolute);
    run(102 * MS, 138 * MS, prev, NULL);
    prev = out_at(138 * MS);
    int64_t first_down = -1;
    int32_t worst = 0;
    for (int64_t t = 140 * MS; t <= 260 * MS; t += 2 * MS) {
        feed_reverse(t);
        int32_t x = out_at(t);
        if (first_down < 0 && x < prev) first_down = t;
        if (prev - x > worst) worst = prev - x;
        prev = x;
    }
    near(absolute ? "reverse after gap (absolute): turns back within 30 ms (ms)"
                  : "reverse after gap (relative): turns back within 30 ms (ms)",
         first_down < 0 ? 999 : (double)(first_down - 140 * MS) / MS, 15, 15);
    near(absolute ? "reverse after gap (absolute): no jump back (largest step)"
                  : "reverse after gap (relative): no jump back (largest step)",
         worst, 2, 2);
}

static void restart_after_still_hand(void) {
    int32_t prev = lead_in(100 * MS, false);
    run_t r = run(102 * MS, 498 * MS, prev, NULL);
    uint32_t starved = k.starved;
    int32_t at510 = 0, at514 = 0, at520 = 0;
    for (int64_t t = 500 * MS; t <= 540 * MS; t += 2 * MS) {
        if (t == 500 * MS) in_at(t, 150);
        int32_t x = out_at(t);
        if (t == 510 * MS) at510 = x;
        if (t == 514 * MS) at514 = x;
        if (t == 520 * MS) at520 = x;
    }
    near("still hand: starts from where the pointer stopped", at510, r.last, 0);
    near("still hand: first move spread over one report gap", at514 - r.last, 20, 1);
    near("still hand: whole move one gap later", at520 - r.last, 50, 0);
    near("still hand: restart is not a dry run", k.starved - starved, 0, 0);
}

static void far_jump_no_glide(void) {
    ptr_track_reset(&k, true);
    in_at(0, 100);
    for (int64_t t = 0; t < 200 * MS; t += 2 * MS) out_at(t);
    in_at(200 * MS, 16000);  // new PC: centred
    near("absolute jump > 2000: no glide", out_at(202 * MS), 16000, 0);
}

static void absolute_stays_in_range(void) {
    lead_in_v(100 * MS, true, 330, -3);  // flung into the left edge: x = 30 at 100 ms
    run_t r = run(102 * MS, 400 * MS, out_at(100 * MS), NULL);
    near("absolute: a bridge never goes below 0", r.min < 0 ? r.min : 0, 0, 0);
    near("absolute: held position (used for clicks) never below 0", k.out_x < 0 ? k.out_x : 0, 0, 0);
    lead_in_v(100 * MS, true, PT_ABS_MAX - 330, 3);
    r = run(102 * MS, 400 * MS, out_at(100 * MS), NULL);
    near("absolute: a bridge never goes past the far edge", r.max > PT_ABS_MAX ? r.max : PT_ABS_MAX, PT_ABS_MAX, 0);
}

static void settle_relative_no_takeback(void) {
    run_t r = run(102 * MS, 138 * MS, lead_in(100 * MS, false), NULL);  // bridging
    ptr_track_settle(&k, T0 + 138 * MS);                                  // the user moved to the other PC
    run_t s = run(140 * MS, 500 * MS, r.last, NULL);
    near("left PC (relative): no take-back, no further bridge", s.max_down + s.max_up, 0, 0);
}
static void settle_absolute_flushes(void) {
    lead_in(100 * MS, true);  // output 20 ms behind: 80
    ptr_track_settle(&k, T0 + 100 * MS);
    near("left PC (absolute): goes straight to the newest position", out_at(102 * MS), 100, 0);
    run_t s = run(104 * MS, 400 * MS, 100, NULL);
    near("left PC (absolute): and stays there", s.max_down + s.max_up, 0, 0);
}

static void rel_carry_keeps_total(void) {
    int32_t sent = 0, total = 0, biggest = 0;
    // 16-bit relative reports (2026-12-15): a fast flick's 600 counts go out in one step; the old
    // +-127 cap held them back and the switch's cursor estimate ran ahead (early edge jumps).
    near("rel step: 1000 at once (16-bit report)", ptr_track_rel_step(1000, &sent), 1000, 0);
    near("rel step: then nothing left", ptr_track_rel_step(1000, &sent), 0, 0);
    sent = 0;
    for (int i = 0; i < 4; i++) {
        int16_t d = ptr_track_rel_step(100000, &sent);
        total += d;
        if (abs(d) > biggest) biggest = abs(d);
    }
    near("rel carry: 100000 in steps of at most 32767", biggest, 32767, 0);
    near("rel carry: nothing lost", total, 100000, 0);
    near("rel carry: sent matches", sent, 100000, 0);
    total = 0;
    for (int i = 0; i < 20; i++) total += ptr_track_rel_step(-300, &sent);
    near("rel carry: back the other way", total, -100300, 0);
}

// What waits for a still pointer (the shared clipboard) asks ptr_track_due. A bridge's kept overshoot
// goes out on top of the reports' sum, so sum and sent differ for good: seen 2026-12-28, no copy
// reached a Mac with the relative pointer again.
static void nothing_due_after_a_kept_overshoot(void) {
    int32_t sent = lead_in(100 * MS, false);
    near("due: a report is still on its way out", ptr_track_due(&k, 100, 0, sent, 0), 1, 0);
    sent = run(102 * MS, 500 * MS, sent, NULL).last;  // the hand stopped; the bridge ran past 100
    near("due: the overshoot was kept (sum and sent differ)", sent > 100, 1, 0);
    near("due: nothing, once the pointer is still", ptr_track_due(&k, 100, 0, sent, 0), 0, 0);
    in_at(502 * MS, 105);  // the hand moves on
    near("due: the next move", ptr_track_due(&k, 105, 0, sent, 0), 1, 0);
    sent = run(504 * MS, 900 * MS, sent, NULL).last;
    near("due: nothing after it", ptr_track_due(&k, 105, 0, sent, 0), 0, 0);
    // Leaving the PC in the middle of a bridge
    sent = run(102 * MS, 138 * MS, lead_in(100 * MS, false), NULL).last;
    ptr_track_settle(&k, T0 + 138 * MS);
    sent = run(140 * MS, 300 * MS, sent, NULL).last;
    near("due: nothing after leaving mid-bridge", ptr_track_due(&k, 100, 0, sent, 0), 0, 0);
    ptr_track_reset(&k, false);
    near("due: nothing on a fresh timeline", ptr_track_due(&k, 0, 0, 0, 0), 0, 0);
}

// Any hand: random strokes, late and bunched reports, leaving the PC at any moment. Once still, nothing
// may be left waiting, or the shared clipboard would wait for ever.
static void nothing_due_after_any_stroke(void) {
    uint32_t seed = 1;
#define RND(n) ((int)((seed = seed * 1103515245u + 12345u) >> 16) % (n))
    int stuck = 0, kept = 0;
    ptr_track_reset(&k, false);
    int32_t x = 0, y = 0, sx = 0, sy = 0;
    int64_t t = T0;
    for (int stroke = 0; stroke < 3000; stroke++) {
        int vx = RND(61) - 30, vy = RND(61) - 30, reports = 1 + RND(30);
        for (int i = 0; i < reports; i++) {
            int gap = RND(10) ? 8 + RND(5) : RND(2) ? 25 + RND(35) : 1 + RND(3);
            for (int64_t end = t + gap * MS; t < end; t += MS) ptr_track_out(&k, t, DELAY, &sx, &sy);
            if (!RND(15)) vx = -vx;
            if (!RND(15)) vy = -vy;
            x += vx;
            y += vy;
            ptr_track_in(&k, t, x, y);
        }
        for (int64_t end = t + RND(150) * MS; t < end; t += MS) ptr_track_out(&k, t, DELAY, &sx, &sy);
        if (!RND(4)) ptr_track_settle(&k, t);
        for (int64_t end = t + 500 * MS; t < end; t += MS) ptr_track_out(&k, t, DELAY, &sx, &sy);
        stuck += ptr_track_due(&k, x, y, sx, sy);
        kept += x != sx || y != sy;
    }
    near("due: 3000 random strokes, still waiting afterwards", stuck, 0, 0);
    near("due: ... and overshoots were kept in them", kept > 0, 1, 0);
}

// Smoothing off: moves go out as they come, or summed while the link is full. None lost or sent twice.
static void raw_moves_keep_the_total(void) {
    int32_t x = 5, y = -3, sx = 0, sy = 0;
    int16_t dx = 0, dy = 0;
    near("raw: something to send", ptr_raw_take(&x, &y, &sx, &sy, &dx, &dy), 1, 0);
    near("raw: the whole move, x", dx, 5, 0);
    near("raw: the whole move, y", dy, -3, 0);
    near("raw: taken once", ptr_raw_take(&x, &y, &sx, &sy, &dx, &dy), 0, 0);
    x += 100000;  // piled up while the link was full: more than one report holds
    long total = 0;
    int reports = 0;
    while (ptr_raw_take(&x, &y, &sx, &sy, &dx, &dy)) { total += dx; reports++; }
    near("raw: 100000 piled up, all of it", total, 100000, 0);
    near("raw: ... in 4 reports", reports, 4, 0);
    near("raw: sums back at 0, so they never overflow", x || y || sx || sy, 0, 0);
    x += 7;
    ptr_raw_take(&x, &y, &sx, &sy, &dx, &dy);
    sx -= dx; sy -= dy;  // the stack refused that report: it is put back
    x += 2;
    ptr_raw_take(&x, &y, &sx, &sy, &dx, &dy);
    near("raw: a refused move goes out with the next", dx, 9, 0);
}

static void smooth_lines(void) {
    near("line: smooth on", ptr_smooth_line("smooth on"), 1, 0);
    near("line: smooth off", ptr_smooth_line("smooth off"), 0, 0);
    near("line: another value is ignored", ptr_smooth_line("smooth of"), -1, 0);
    near("line: no value is ignored", ptr_smooth_line("smooth"), -1, 0);
    near("line: another line", ptr_smooth_line("pointer rel"), -1, 0);
}

int main(void) {
    raw_moves_keep_the_total();
    smooth_lines();
    steady_follows_delayed();
    gap_keeps_moving();
    bridge_eases_off();
    burst_smooth();
    stop_in_gap_relative();
    stop_in_gap_absolute();
    slow_stop_small_overshoot();
    reverse_after_gap(false);
    reverse_after_gap(true);
    restart_after_still_hand();
    far_jump_no_glide();
    absolute_stays_in_range();
    settle_relative_no_takeback();
    settle_absolute_flushes();
    rel_carry_keeps_total();
    nothing_due_after_a_kept_overshoot();
    nothing_due_after_any_stroke();
    printf(fails ? "%d FAILED\n" : "all track checks passed\n", fails);
    return fails != 0;
}
