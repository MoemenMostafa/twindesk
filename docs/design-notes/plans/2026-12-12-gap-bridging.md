# Gap Bridging Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Keep the pointer moving through the mouse's 25–60 ms report gaps, and give the relative pointer the C3's smoothing and pacing back.

**Architecture:** A pure C timeline module (`ptr_track`) holds recent positions, interpolates `delay` behind now, and extrapolates past the newest point with an easing speed. The C3's `hogp.c` uses it for both the absolute path and the relative path, where relative movement is summed into a position first. The pacing timer sends one report per link event, as the absolute path already does.

**Tech Stack:** C11, ESP-IDF 5.5.6 (ESP32-C3 build `firmware/c3-revd`, one-chip build `firmware/esp32-revd`), host tests with `make run` in `firmware/tests`.

**Spec:** `docs/design-notes/specs/2026-12-12-gap-bridging-design.md`

## Global Constraints

- No lag beyond the `D<ms>` smoothing delay (default 20 ms). `D0` turns smoothing and bridging off; relative moves then go out as they come, as today.
- Bridge: past the newest point, speed eases linearly to 0 over 60 ms (`PT_BRIDGE_US 60000`). Only while the newest report is under 60 ms old and the last two points differ.
- Recovery after a bridge: an axis that would step against the bridge's direction holds, for at most 150 ms (`PT_RECOVER_US 150000`), then follows the real path.
- A still hand (no report for over 60 ms) restarts the timeline: no bridging and no glide from old points. A jump of more than 2000 units (absolute only: new PC, centre) doesn't glide.
- A relative report carries at most ±127 per axis; the rest carries to the next send.
- Clicks, wheel and pan go out at once, never delayed by smoothing.
- Placement: `ptr_track.{c,h}` goes in `firmware/esp32-revd/main/` next to `ptr_curves.c`, which is the existing pattern for host-tested pointer code that the C3 shares. The spec said `firmware/common`; this is the builder's call.

## Review Focus

1. Hand reverses direction right after a gap → the recovery hold must not freeze it for 150 ms. Expect: the hold ends as soon as real points move consistently the other way (the candidate is behind the bridge *and* the real path is moving away). Test: `reverse_after_gap_releases`.
2. Switching PCs mid-move → the relative accumulator of the PC being left must not send its remainder later. Expect: `ptr_track_reset` on that host when its link reports zero moves for >60 ms. In practice the timeline restarts, so the test is `restart_after_still_hand`.
3. Very fast flicks (>127 per report) → the remainder goes out over the next sends, none lost. Test: `rel_carry_keeps_total` (hogp side, checked on the device by sum, see Task 2 step 4).
4. Burst of reports arriving within 1 ms → no backward step and no jump bigger than the real movement. Test: `burst_no_backward`.
5. Bridging while a button is held (drag) → allowed. The same bridging applies; clicks themselves are never delayed. Covered by design, no extra test.

---

### Task 1: `ptr_track` module with host tests

**Files:**
- Create: `firmware/esp32-revd/main/ptr_track.h`, `firmware/esp32-revd/main/ptr_track.c`
- Create: `firmware/tests/test_track.c`
- Modify: `firmware/tests/Makefile` (add target `test_track` to `run` and `clean`)

**Interfaces:**
- Produces:
  ```c
  typedef struct { int64_t t; int32_t x, y; } pt_point_t;
  typedef struct {
      pt_point_t p[8]; uint8_t n;
      int64_t raw_last;           // when the newest report arrived
      float gap_est;              // usual time between reports, us (starts 10000)
      bool out_valid; int32_t out_x, out_y;
      int8_t rec_dx, rec_dy;      // bridge direction per axis while recovering, 0 = none
      int64_t rec_until;
      bool starving; uint32_t starved, bridged;
  } ptr_track_t;
  void ptr_track_reset(ptr_track_t *k);
  void ptr_track_in(ptr_track_t *k, int64_t now, int32_t x, int32_t y, bool jump_ok);
  bool ptr_track_out(ptr_track_t *k, int64_t now, int64_t delay_us, int32_t *x, int32_t *y);
  ```
  `jump_ok`: true for absolute positions (a >2000 jump doesn't glide), false for relative.
  `ptr_track_out` returns true when (x, y) differs from the last output, and updates `out_x/out_y`.

- [ ] **Step 1: Write the failing tests in `test_track.c`** (same `near`/`fails` style as `test_curves.c`; times in us, a report every 10 ms unless stated; delay 20000)
  - `steady_follows_delayed`: x += 10 per report for 200 ms → output at `now` equals the input of `now - 20 ms` ±1.
  - `gap_keeps_moving`: steady at 1 unit/ms, then no report for 40 ms → output keeps increasing in every 2 ms step of the gap. Total extra travel past the newest point ≤ 1 unit/ms × 30 ms, and `bridged` == 1.
  - `bridge_eases_off`: same, gap 100 ms → output stops increasing once 60 ms past the newest point (no motion after the ease-out), with no reports after 60 ms.
  - `burst_no_backward`: gap 40 ms, then 4 reports at the same `now` continuing the 1 unit/ms path → no output step is negative on x.
  - `stop_in_gap_corrected`: steady, then the hand stops: the next reports repeat the last x. Output overshoots by ≤ 30, holds, and is back at the real x within 150 ms + one step.
  - `reverse_after_gap_releases`: gap 40 ms, then reports moving −1 unit/ms → output starts decreasing within 30 ms of the first such report.
  - `restart_after_still_hand`: no report for 200 ms, then one report → output goes straight to the new point's path, with no glide from the old point. `starved` unchanged.
- [ ] **Step 2: Run** `make -C firmware/tests test_track` → FAIL (no `ptr_track.h`).
- [ ] **Step 3: Implement `ptr_track.c`.** Move the timeline logic from `hogp.c`'s `hist_push`, `abs_smooth_in` (spacing a bunched report 0.7 × `gap_est` after the last point, clamped to [now, now+8 ms]; `gap_est` learns from 4–20 ms gaps at 0.1) and `abs_smooth_out` (interpolate at `now - delay`). Add:
  - Bridge when `target > newest.t`, the newest report is <60 ms old and the last two points differ. Speed v = (p[n-1] − p[max(0,n-4)]) / Δt. Extra time e = min(target − newest.t, 60 ms). Position = newest + v·(e − e²/(2·60 ms)). On the first bridged step, `bridged++` and set `rec_dx/rec_dy` = sign of v per axis.
  - Recovery: when not bridging and `rec_*` is set, an axis whose candidate is behind `out` (opposite to `rec_*`) keeps `out`, unless `now > rec_until` (set to the time the bridge ended + 150 ms) or the newest two real points move opposite to `rec_*`. Clear `rec_*` once the candidate passes `out` on both axes.
- [ ] **Step 4: Run** `make -C firmware/tests run` → all `test_km` (64), curve and track checks pass.
- [ ] **Step 5: Commit** (only when the user asks; batch with Task 2).

### Task 2: C3 uses `ptr_track` for absolute and relative

**Files:**
- Modify: `firmware/esp32-revd/main/hogp.c` (host_t: replace `hist/hn/raw_last/gap_est/out_*/starving/starved` with `ptr_track_t trk`; add `int32_t rel_x, rel_y` (summed input), `int32_t rel_sent_x, rel_sent_y`, `bool rel_mode`; `abs_smooth_in/out`, `pace_cb`, `hogp_rel`, status line)
- Modify: `firmware/c3-revd/main/CMakeLists.txt` and `firmware/esp32-revd/main/CMakeLists.txt` (add `ptr_track.c`)

**Interfaces:**
- Consumes: Task 1's `ptr_track_*`.
- Produces: no new public API. `hogp_rel` and `hogp_abs` keep their signatures. The `s` status adds `bridged N` per host.

- [ ] **Step 1: Absolute path:** `abs_smooth_in` calls `ptr_track_in(&h->trk, now, x, y, true)`; `abs_smooth_out` calls `ptr_track_out(&h->trk, now, s_smooth_ms*1000, &x, &y)` and clamps to 0..32767. Behaviour is otherwise unchanged.
- [ ] **Step 2: Relative path:** with `s_smooth_ms > 0`, `hogp_rel` adds dx/dy to `rel_x/rel_y` and calls `ptr_track_in(..., false)`; a button change, wheel or pan sends a relative report with dx = dy = 0 at once. `pace_cb`, for a host in relative mode (the last pointer report was relative), sends `target − rel_sent` clamped to ±127 per axis and adds what was sent to `rel_sent`. With `s_smooth_ms == 0` it behaves as today.
- [ ] **Step 3: Build both:** `idf.py build` in `firmware/c3-revd` and `firmware/esp32-revd` → "Project build complete", no warnings.
- [ ] **Step 4: Flash the C3; the user moves the mouse for a minute on Linux, then on the Mac.** Expect:
  - the C3 `slow:` lines show far fewer refused sends than "34 of 72";
  - `s` shows `bridged` counting up;
  - the user says it feels smooth, and that stopping is crisp (no visible backward step).

### Task 3: Remove today's diagnostics

**Files:**
- Modify: `firmware/esp32-revd/main/km_glue.c` (remove the DIAG trace: `s_in_us`, `s_lock_wait_max_us`, `s_mag_hist`, `s_tr_*`, `s_acl_t`, `s_rep_t`, `twindesk_hci_upstream_tap`, `print_arrivals`, and the `in_us` lines in `link_send`; keep `s_late` and the once-a-second `slow:` line)
- Modify: `firmware/esp32-revd/main/main.c` (remove `BTM_GetRole`/`BTM_SwitchRole`, `mouse_role_print`, `role_done`, `s_mouse_bda`, and the `y`/`Y` cases)
- Revert: `~/esp/esp-idf/components/bt/host/bluedroid/hci/hci_hal_h4.c` (`git -C ~/esp/esp-idf checkout components/bt/host/bluedroid/hci/hci_hal_h4.c`; the l2c_ble.c patch stays)

- [ ] **Step 1: Remove the code above;** `grep -n "DIAG\|twindesk_hci\|BTM_GetRole" firmware/esp32-revd/main/*.c` → no output.
- [ ] **Step 2: Build and flash the ESP32;** run `make -C firmware/tests run` → all pass; `git -C ~/esp/esp-idf diff --stat` → only `l2c_ble.c`.
- [ ] **Step 3: Commit** Tasks 1–3 to `claude/rev-d` with the temporary-worktree method, when the user asks.
