# Weak-signal warning in the helper

**Why:** a badly placed switch makes the mouse jumpy, and nothing tells the user. Bench, 2026-12-25:
with the mouse's signal 6-14 dB below Bluetooth's ideal range 6.2 % of its reports came late; with
the switch about 20 cm away the signal was ideal and 1.4 % were late. (Moved back: 2-6 dB below,
1.9 %, so the link is likely but not proven.)

## What the user sees

- Two menu lines under the status line: `Mouse signal: good` or `Mouse signal: weak, move the switch
  closer`, and the same for the keyboard. No reading (asleep, old firmware): the line is hidden.
- One notification: "Your mouse's signal is weak. Try moving the switch closer to it." At most once
  in 24 hours, and only on the PC in use.

## When

- **Weak:** the median of the last 5 one-minute readings is 8 dB or more below the ideal range.
- **Notification:** 5 one-minute readings in a row, each with the mouse in use, the signal weak as
  above, and more than 4 % of all their reports late (24 ms or more after the one before).
- The keyboard gets the menu line only: the switch can't tell a late key press from a slow typist.
- These limits come from one mouse on a breadboard. They are set again on the real PCB before release.

## How

- The ESP32 reads the signal of the mouse and the keyboard used last every 10 s (Classic: distance
  from the ideal range; BLE: dBm, counted from -60, not calibrated yet) and counts mouse reports.
- Once a minute it sends the median and the share of late reports to the C3 in a new UART frame.
- The C3 adds them to the value of the setup characteristic, which reads `PC 1` today:
  `PC 1 m-9,52 k-5` (mouse 9 dB below, 52 per thousand late; keyboard 5 dB below). At most 22 bytes,
  so it fits one read at the smallest MTU. Missing: the part is left out. Under 100 reports in that
  minute, or a PC that isn't the active one: `m-9` without the share, so only the PC in use can notify.
- The helper reads it once a minute. The limits live in the helper, which is easier to update than
  the switch. Linux and Mac share one file of test cases.

## Approaches

| Way | Trade-off |
|---|---|
| **Read the existing characteristic (picked)** | No change to the GATT table, so no PC has to refresh what it saved |
| A new service with notifications | Instant, but every PC re-reads the table; that went wrong with the clipboard |
| Over the clipboard channel | Stops when the clipboard is off, and mixes two things in one protocol |

## Limits and non-goals

- An old helper never reads the value; a new helper with old firmware gets `PC 1` and shows nothing.
- The HID report map and the GATT table stay as they are.
- Not now: the setup page, Windows, history, a threshold setting.
- Failure would be a warning that nags someone whose mouse feels fine: hence both conditions.
- No release before the limits are checked on the real PCB.
