# Twindesk: the switch types the Mac helper's install command — design

Date: 2026-12-13. Status: approved by the owner ("go"). Small change; builds on
`2026-12-12-mac-helper-design.md`.

## Intent

The Mac setup page is unreliable, and the Mac helper (menu-bar app) is the way a Mac tells the switch
its screens. The switch is already the Mac's keyboard, so it can open Terminal and type the helper's
install command itself: the owner presses one key combo, reads the command, presses Enter.

## Goals

- Right Ctrl + S (console `u` on the bench) with a Mac active: open Terminal and type
  `curl -fsSL https://moemenmostafa.github.io/edge-km-setup/install.sh | sh`, **without Enter**.
- With the helper already running on that PC's link, type nothing.

## Non-goals

- Keyboard layouts other than US. The owner's Mac uses ABC / U.S.; the switch types US keycodes as
  it already does. A German-layout Mac would get garbled text (a per-PC layout setting is the way to
  add it later).
- Linux and Windows: unchanged (they keep the setup page).

## Anti-goals

- Never type without the owner's key combo (or the bench console `u`): nothing automatic, not OS
  detection, not a reconnect.
- Never press Enter on the typed command.

## Approaches

| Approach | Trade-off | Picked |
|---|---|---|
| Type US keycodes, as today | nothing to set; wrong on a German-layout Mac | **yes** (owner's Mac is US) |
| Per-PC layout setting (`us`/`de`) | one more setting; no gain on this desk | no, later if needed |
| Switch the Mac's input source while typing | needs several input sources and fixed hotkeys | no |

## Design

**Mac branch of the setup action** (`km_glue.c` `setup_task`, Mac profile):
1. If the helper is running on that PC's link: log `PC n: the Twindesk helper is running, nothing to
   install`, type nothing.
2. Else: Cmd+Space (Spotlight), wait 1 s, type `Terminal`, wait 800 ms, Enter; wait 2.5 s; Cmd+N
   (a fresh window, so nothing lands in a program running in an old one); wait 1 s; type the command.
   No Enter.
3. On a Mac the "Twindesk setup" device's 3-minute window is not opened (the page isn't used).

**Helper running:** the helper's first line on every connect is `helper <version>` (e.g.
`helper 0.1.0`), repeated every 30 s while connected. The ESP32 (`km_glue_setup`) counts the helper as
running on that PC for 75 s after the last hello, and forgets it at once when the C3 reports that
PC's link down (`pclink` ready bits). The repeat covers an ESP32 restart under a link that stays up,
and a helper that was quit (found in review). Only lines from the PC's own encrypted link count; the C3
already forwards any setup line (≤ 49 bytes).

**Key typer:** `usage_of` moves to its own pure file (US layout: character → modifier + HID usage)
and gains `|` (Shift + 0x31). A host test checks every character of the install command and of the
setup URLs maps to a key.

## Left to the builder

Exact file names, how pclink tells km_glue about a link going down, log wording.
