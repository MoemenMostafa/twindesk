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

- **Weak:** the median of the last 5 one-minute readings is 8 dB or more below the ideal range. The menu
  lines appear from the third reading on.
- **Notification:** 5 one-minute readings in a row, each with the mouse in use, the signal weak as
  above, and more than 4 % of all their reports late (24 ms or more after the one before).
- The keyboard gets the menu line only: the switch can't tell a late key press from a slow typist.
- These limits come from one mouse on a breadboard. They are set again on the real PCB before release.

## How

- The ESP32 reads the signal of the mouse and the keyboard used last every 10 s (Classic: distance
  from the ideal range; BLE: dBm, counted from -60, not calibrated yet) and counts mouse reports.
- Once a minute it sends the median and the share of late reports to the C3 in a new UART frame.
- The C3 sends each PC's helper a 5-byte packet, type `0x03`, on the clipboard characteristic, when the
  link has a quiet moment: mouse dB, late per thousand, keyboard dB. Not known (asleep, under 100
  reports that minute): a marker. The PC not in use gets no share, so only the PC in use can notify.
- The helpers already listen there, also with clipboard sharing off, and older helpers skip packet types
  they don't know. The limits live in the helper, which is easier to update than the switch. The
  firmware, Linux and Mac share one file of test cases, `helper/signal-cases.txt`.

## Approaches

| Way | Trade-off |
|---|---|
| **On the clipboard characteristic (built)** | Nobody waits for an answer, no change to the GATT table; two things share one channel |
| Read the setup characteristic (picked first) | The helpers may ask nothing that needs an answer: if the switch drops it, the PC ends the whole link 30 s later (helper spec, "never"). Found while building, 2026-12-25 |
| A new service with notifications | Clean, but every PC re-reads the table; that went wrong with the clipboard |

## Limits and non-goals

- A new helper with old firmware gets no packet and shows nothing. No packet for 150 s: lines hidden.
- The one-chip build has no clipboard characteristic, so no signal lines.
- The HID report map and the GATT table stay as they are.
- Not now: the setup page, Windows, history, a threshold setting.
- Failure would be a warning that nags someone whose mouse feels fine: hence both conditions.
- No release before the limits are checked on the real PCB.

## Bench, 2026-12-25 (breadboard, both chips flashed app-only)

- PC 1 and the Mac came back without pairing again; helpers 0.3.1 and 0.3.0 kept working, the clipboard
  too, both ways. The menu on PC 1 showed what the switch's console printed.
- Mouse 0 to -2 dB. Late reports: 2.8-3.8 % in normal use (short moves), 1.3-1.5 % while moving slowly
  without stopping. So slow moves don't raise the share, but normal use with a good signal comes close
  to the 4 % limit: check it again on the PCB, in normal use, not only in long moves.
- Keyboard 0 to -10 dB within a few minutes, the switch and keyboard not moved: one reading says
  little, hence the menu's three. It may still change between good and weak near the limit.
