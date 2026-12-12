# Bridging the mouse's report gaps — short design

Date: 2026-12-12. Status: draft, awaiting the user's approval.

## Why

The iClever mouse (Classic side) goes quiet for 25–60 ms about 10 % of the time while moving, then
sends the held reports in a burst. Measured at the radio: the switch polls it every 2.5 ms as central
and hears nothing, so it is the mouse. The user feels it as moments of sluggishness. They chose to
hide it in the switch rather than change mice.

Found while investigating: since plug and play made the **relative pointer the default** on both
PCs, relative moves skip the C3's 20 ms smoothing and its pacing (one report per link event). They go
out as they come: gaps pass straight through, and bursts overfill the link (seen: "34 of 72 sends
refused" on Linux). The smoothing was what made the pointer feel native on 2026-12-11.

## Goals / non-goals

- Goal: during a gap of up to ~60 ms, the pointer keeps moving; a burst doesn't jump it.
- Goal: relative pointer gets the same smoothing and pacing the absolute one has.
- Non-goal: changing anything on the ESP32 side or in km_core.
- Anti-goal: added lag beyond today's 20 ms smoothing, or a pointer that visibly jumps backward.

## Approaches considered

1. **Extrapolate in the C3's smoother (chosen by the user: "Bridge the gaps").** When the smoothing
   runs past the newest report while the hand is moving, keep going at the recent speed, easing off,
   for up to 40 ms. When the burst arrives, hold any axis that would step backward until the real
   path catches up.
2. Raise smoothing to 40–60 ms: covers the gaps, but that much lag on every move. Rejected.
3. Change mouse: the clean fix, but the user wants this mouse to work.

## Design

- New pure C module `firmware/common/ptr_track.{c,h}`: a timeline of recent pointer positions
  (int32, so it serves both absolute positions and relative movement summed up). It holds today's
  timeline logic, moved out of hogp.c: bunched reports are spaced ~0.7 of the usual gap, and a still
  hand restarts the timeline.
  - `ptr_track_in(t, now, x, y)`
  - `ptr_track_out(t, now, delay_us, &x, &y) -> moved`
  - Bridging: past the newest point, extrapolate with the speed over the last ~3 points, decaying
    linearly to 0 over 60 ms (so at most ~27 ms of travel at the last speed). Only while the last
    report is under 60 ms old and the hand was moving.
  - Recovery: after a bridge, an axis whose next output would step against the bridge's direction
    holds still until the real path passes it, for up to 150 ms, then follows the real path.
  - Host tests in `firmware/tests` (gap → keeps moving, eases off; burst → no backward step;
    hand stopped in a gap → overshoot bounded, corrected after 150 ms; still hand → no drift).
- `hogp.c` (C3):
  - The absolute smoother uses ptr_track (same behaviour plus bridging).
  - The relative path, when smoothing is on: sum dx/dy into a position, feed ptr_track, and at each
    paced send emit `target - sent`, at most ±127 per report, carrying the rest. Buttons, wheel and
    pan go out at once, as in the absolute path.
- `D<ms>` keeps controlling the smoothing delay; `D0` still turns smoothing and bridging off.
- The C3 status line keeps "ran dry", and adds how many gaps were bridged.

## Left to the builder

Exact speed window (2–4 points), the sample struct layout, and the test names.

## Afterwards

Remove today's diagnostics: the trace lines in km_glue.c, the `y`/`Y` commands, and the HCI tap in
the local ESP-IDF (`hci_hal_h4.c`). Keep the once-a-second `slow:` lines; they are cheap and useful.
