# Plug and play — design

Date: 2026-12-12. Status: approved by the user ("Yes, build toward it").

## Intent

The user wants the switch to be plug and play: a new owner plugs it in, pairs it on each computer,
and it just works, with no software and no setup. Software (the helper) only adds extras: exact
crossing, clipboard, file copy.

## The new owner's journey

1. Plug in the switch. With no keyboard/mouse remembered, it looks for one in pairing mode by itself.
2. On each computer, pair "Twindesk" in Bluetooth settings. It works right away: right modifier keys,
   every screen, native pointer speed.
3. Move the pointer toward the other computer and keep pushing: the first crossing teaches the switch
   which side that computer is on.
4. Optional: the helper (setup page, Mac helper) for exact crossing, later clipboard and files.

## Goals

- No setup needed for: keyboard/mouse pairing, OS-specific behaviour (Cmd/Option on a Mac, pointer
  acceleration model), reaching every screen, native speed, which side the other PC is on.
- Setup (page or helper) still works and overrides anything detected or learned.

## Non-goals

- Skipping the computer's own Bluetooth pairing (only USB could).
- Exact crossing without software: the crossing point stays an estimate; pushing a little past the
  edge is acceptable.

## Anti-goals

- Losing the native feel the user signed off ("100% native").
- Surprising switches: an accidental push at the outer edge switching PCs after the side is known.

## Approaches

| Piece | Picked | Rejected and why |
|---|---|---|
| Speed and reach on any screen | relative pointer for every PC by default: the OS moves and accelerates it like a normal mouse; km_core keeps estimating the cursor with that OS's curve | absolute by default: needs the desktop size for the right speed, main display only on a Mac |
| Which side | learned: until known, a push past either edge crosses; the first crossing fixes the side and saves it | fixed default (wrong half the time); asking (needs software) |
| OS | detected by the C3 from the PC's link (to be proven by a spike: GAP device name, services the PC exposes, connection behaviour) | setup only (not plug and play) |
| Keyboard/mouse pairing | scan by itself at boot while none is remembered (and keep looking every minute) | button only (hidden) |

## Design notes

- Side unknown is a new state: `pc2_side == 0` in km_core. Default for a fresh switch; the setup line
  `other left|right` and `L<`/`L>` still set it. Learning happens in km_core (host-testable), saved by
  km_glue through a callback.
- Relative by default: `rel_ptr` defaults to 1 for both PCs on a fresh config; existing configs keep
  their value. The C3 should pace relative reports like absolute ones if they arrive in bursts (check
  the feel first).
- OS detection result feeds the same path as `os <name>` from setup, but never overrides an OS set by
  setup.
- Auto-pair: `bt_hid` starts a pairing scan at boot when `devices_count() == 0`, repeats every 60 s
  while still none.

## Left to the builder

- Exact detection signals (from the spike), log wording, scan timing.

## Findings while building (2026-12-12)

- **OS detection rule** (spike on the real PCs): the C3 attaches a GATT client to each PC's existing
  link after encryption and reads what the PC serves.
  - Mac (MacBookPro18,3): Device Information manufacturer "Apple Inc.", model number, Apple
    services `d0611e78-bbb4-4591-a5f8-487910ae4366` and `9fa480e0-4967-4542-9390-d343dc5d04ae`.
  - Linux (BlueZ): Device Information with only a PnP ID, USB-IF vendor `0x1D6B` (Linux
    Foundation), product `0x0246`.
  - Windows: not tested; Microsoft PnP vendor or manufacturer is assumed. Unknown: no change.
  - The reads don't disturb the HID link. The C3 remembers the result and re-sends it on request
    (`O`), sent by the ESP32 at boot and after `N!`.
- **Wide default desktop in relative mode:** with the relative pointer the size only feeds the
  estimate. Too narrow hands over mid-desktop (a two-screen Mac lost its built-in screen in the
  analysis); too wide only lengthens the push home after ramming the far edge. Default 7680x2160.
- `N!` on the ESP32 console resets the PC settings to a new switch's (pairings stay).
