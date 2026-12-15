# Twindesk helper for macOS — design

Date: 2026-12-12. Status: approved by the user ("okay").

## Intent

The switch (rev D: ESP32 keyboard/mouse host + ESP32-C3 holding a BLE HID link to each PC) needs
each PC's desktop size to move and switch the pointer right. A keyboard or mouse can never learn it:
a PC sends a HID device nothing back but the lock-key LEDs. So something on the PC must tell the
switch. On a Mac the browser can't: macOS blocks Web Bluetooth to a device it holds as a keyboard
("Unsupported device"), swallows WebHID reports to it, and a second BLE link to either chip never
comes up. A native program can talk over the link macOS already has
(`CBCentralManager.retrieveConnectedPeripherals`), proven by `helper/mac/twindesk-setup.swift`.

The helper is also the base for later features the user wants: shared clipboard (text) and file copy.

## Goals (v1)

- Screens are sent to the switch **automatically**: at start, and whenever a screen is plugged in,
  unplugged, moved or rescaled. No URL, no script.
- Visible and controllable: a menu-bar app.
- Installs with one command on any Mac, without Apple's developer tools.
- Starts at login.

## Non-goals (v1)

- Clipboard and file copy (later, same app; they need a switch→Mac channel the firmware lacks today).
- Windows and Linux helpers (Linux works with the setup page; later).
- Signing/notarization (no Apple developer account).

## Anti-goals

- Must not disturb the keyboard/mouse link: no disconnects, no extra connections, no traffic beyond a
  few short writes per screen change.
- Nothing hardcoded about this desk: any Mac, any screens, PC 1 or PC 2.

## Approaches considered

| Approach | Trade-off | Picked |
|---|---|---|
| Menu-bar app (`LSUIElement`) | visible status, one-click actions, room for clipboard/file UI later, standard login item | **yes** |
| Invisible background agent (LaunchAgent CLI) | nothing on screen; no way to see it runs; messier Bluetooth permission (TCC) | no |
| Compile on each Mac at install | needs Apple Command Line Tools (~1 GB) | no |
| Prebuilt on GitHub Actions, downloaded by an install command | no tools needed on the Mac | **yes** |

## Design

**App:** `Twindesk.app`, Swift + AppKit, no Xcode project: built with `swiftc` from a few source files
plus an `Info.plist` (`LSUIElement`, `NSBluetoothAlwaysUsageDescription`, bundle id
`io.github.moemenmostafa.twindesk`, `LSMinimumSystemVersion` 13.0). Universal binary (arm64 + x86_64),
ad-hoc signed (`codesign -s -`), as Apple Silicon requires.

**Finding the switch:** `retrieveConnectedPeripherals(withServices: [setup service])`, falling back
to connected HID peripherals named `Twindesk*`. `connect` shares the system's link. Discover the setup
service (`e7d4b0a0-5f1e-4c3a-9b6d-0b1e5e7a5e01`) and characteristic (`…02`); reading it gives
`PC 1` / `PC 2`. If not found, or on disconnect, retry every 10 s.

**Sending:** lines written with response, one at a time:
- `os mac`
- `screen <w>x<h>`: the union of all `NSScreen` frames, in points
- `pointer rel` with more than one screen, else `pointer abs` (macOS puts an absolute pointer on the
  main display only)
- `other left|right`: only when the user picks a side in the menu (stored in `UserDefaults`); the
  switch keeps its side otherwise

Sent after connecting and on `NSApplication.didChangeScreenParametersNotification` (debounced 1 s),
and on demand from the menu. Not re-sent when nothing changed since the last successful send on this
connection.

**Menu:** status line (`Connected: PC 2 · 3432×1080, 2 screens` / `Looking for the switch…` /
`Bluetooth permission needed`), `Send setup now`, `Other PC is on the left` / `…right` (checkmarks),
`Start at login` (`SMAppService.mainApp`), `Quit`.

**Build and install:** in the public repo `MoemenMostafa/edge-km-setup` (already hosts the setup
page): `helper/mac/` sources, `build.sh`, a GitHub Actions workflow on `macos-latest` that builds the
app, zips it and publishes it as a release asset on each tag. `install.sh` (served by GitHub Pages)
downloads the latest zip with `curl`, unpacks it to `~/Applications` (no quarantine flag via curl, so
no Gatekeeper prompt), and opens it. The app registers itself as a login item on first run.

**Setup page:** on a Mac it shows the install command with a copy button instead of the Bluetooth
route.

**Firmware:** no change. The C3 accepts setup writes from a PC's encrypted link; the ESP32 applies
`pointer rel|abs` (`km_glue` `R<n>`).

## Left to the builder

- File split of the Swift sources; icon (an SF Symbol template image is fine).
- Exact debounce, retry and logging details.
- Release tagging scheme.
