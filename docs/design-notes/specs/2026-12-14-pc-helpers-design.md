# Twindesk helpers for Linux and Windows (and what the Mac helper gains) — design

Approved by the owner on 2026-12-14 ("Yes, go"), after the proposal in the session that built the Mac
helper. Builds on `2026-12-12-mac-helper-design.md` and `2026-12-13-mac-typed-install-design.md`.

## Intent

Every PC on the switch tells the switch what the switch can't see: its desktop size, its OS, its
mouse speed setting, its keyboard layout, and that a helper is running there. Today only a Mac can do
that (Twindesk for Mac). A Linux PC and a Windows PC get the same: install with one command, no sudo
or admin, starts at login, and from then on the switch keeps itself right when screens, speed or
layout change. Right Ctrl+S on any PC without a running helper types that PC's install command.

Why now: the bench showed the cost of the switch guessing. The Linux PC's saved size is 3840x1080
while its screen is 1920x1080; the Mac's tracking speed was 2.5 while the switch assumed 0.6875,
which made crossing back after pushing the far edge take a long extra push.

## Goals

- One protocol for all three helpers (below), so the firmware treats every PC alike.
- Linux: any distro, X11 and Wayland, GNOME, KDE and others. Never hardcode this PC's values.
- Windows 10/11: any DPI scaling and monitor layout.
- Mac helper 0.2.0: also sends its tracking speed and keyboard layout.
- Typed install on Linux and Windows, same rules as the Mac: no Enter typed for the command itself,
  nothing typed when the helper is running.
- US and German keyboard layouts for everything the switch types.
- Release: one tag builds all helpers into one release.

## Non-goals

- ~~Tray icon on Linux~~ — reversed for 0.2.1, owner: "yes, build it as 0.2.1 for gnome and kde"
  (see "Linux top-bar icon"). GNOME without the AppIndicator extension still shows nothing.
- Layouts other than us/de; a PC with another layout gets no `layout` line and the switch types as US.
- Mouse speed on Linux desktops other than GNOME/Cinnamon (gsettings) and KDE (kcminputrc).
- Code signing for Windows (no certificate); see SmartScreen below.

## Anti-goals

- A helper that opens its own Bluetooth connection, pairs, or ever disconnects the switch.
- Any write that needs an answer from the switch (reads, write-with-response): the C3 may drop the
  answer while its link is busy and the PC then ends the whole link 30 s later.
- A helper that writes flash on the switch on every reconnect (unchanged lines must do nothing).

## Protocol (all helpers)

Lines written to the setup characteristic `E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E02` of service `...01`,
on the link the PC already has to "Twindesk PC n", **without response**, in this order:

| Line | When | Switch |
|---|---|---|
| `helper <version>` | first, and alone every 30 s (hello) | helper running for 75 s |
| `os mac\|linux\|win` | always | OS profile; same OS again keeps its speed |
| `speed <v>` | when the OS setting can be read and pointer acceleration is on (Mac: 0..3, `com.apple.mouse.scaling`, skipped when < 0; Linux: -1..1, skipped with the flat profile; Windows: pointer-speed multiplier, slider 10 of 20 = 1.0, skipped when "Enhance pointer precision" is off) — the switch's curves all accelerate (builder's call) | curve speed; same value again does nothing |
| `screen <w>x<h>` | when at least one screen is known: the bounding box of all of them, in the units the cursor moves in (Mac points, Linux logical px, Windows physical px) | desktop size; same again does nothing |
| `pointer rel\|abs` | Mac: rel with more than one screen; with one, abs, or rel when "Smooth pointer" is on in the menu (off until the user picks, saved as `smoothPointer`). Linux: rel, smoothed by the switch over the mouse's late reports (bench 2026-12-25, owner: "better"), or abs when "Smooth pointer" is off in the menu (saved as `smooth_pointer=off`; abs avoids overshoot from Linux's own acceleration, and GNOME spreads it over the whole desktop; KDE not tried) | pointer mode; same again does nothing |
| `smooth on\|off` | Mac, after `pointer rel` only: the menu's "Smooth pointer". With more than one screen on until the user picks, saved as `smoothPointerScreens` (owner, 2026-12-28, two screens: off is better) | kept on the C3, per PC, until that link ends (on again with the next); off: moves go out as they come, summed while the link is full. Older firmware ignores it |
| `other left\|right` | only when the user set it in the helper | side; same again does nothing |
| `layout us\|de` | when the layout is US or German | layout for typing; same again does nothing |

The full set is sent on every (re)connect and when the screens change (1 s debounce); speed and
layout are re-read with every hello and the full set is resent when either changed.

The PC number comes from the device name ("Twindesk PC 2"), never from a read.

Shared test cases: `helper/cases.txt`, one case per line, read by the Swift, Python and C# tests, so
the three can't drift. Format (plain text, `|`-separated): name | os | screens `x,y,w,h;...` | side |
version | speed | layout | expected lines joined by `;`.

## Approaches considered (owner picked the first for each)

- Linux typed install: **Ctrl+Alt+T then type the command** (default terminal shortcut on GNOME,
  KDE, Cinnamon, Xfce, MATE; on a desktop without it the text lands in the focused window and nothing
  runs, as no Enter is typed) — vs keep opening the setup page and show a copy button there (works on
  more desktops, two steps for the user).
- Windows helper: **C# on .NET Framework 4.8** (in every Windows 10/11, ~100 KB exe, WinForms tray,
  WinRT reachable) — vs a PowerShell script (no binary, but clumsy WinRT async and a script left
  running at login) — vs .NET 8 (runtime not installed by default, or a 60+ MB self-contained exe).
- Linux autostart: **XDG autostart entry** (every desktop; gets the session's Wayland/X11 env) — vs a
  systemd --user unit (misses the graphical session env on some systems).
- Release: **one `helper-v*` tag, one release with all assets** — vs one release per OS (they'd take
  turns being "latest" and break the other installers' `latest/download` URLs).

## Linux helper

- One Python 3 file, `helper/linux/twindesk_helper.py`, installed as `~/.local/bin/twindesk-helper`.
  Needs PyGObject (Gio, GLib, Gdk 4 or 3), present on GNOME and KDE distros; the installer checks and
  names the package (`python3-gi`, `python3-gobject`, `python-gobject`) when it's missing. Pure logic
  (lines, bounding box, name, layout parsing) is importable without gi, for tests.
- Finds the switch through BlueZ on the system bus: `GetManagedObjects`, a connected `Device1` whose
  `UUIDs` include the setup service and whose name isn't "Twindesk setup", and its
  `GattCharacteristic1` with the setup UUID. Writes with `WriteValue(bytes, {"type": "command"})`.
  Checks every 5 s; sends the full set on each new connection.
- Screens: GTK4 (`Gdk.Display.get_monitors()`, `items-changed`), GTK3 fallback (`Gdk.Display` monitors,
  `monitors-changed`). Logical pixels on Wayland, pixels on X11.
- Speed: gsettings `org.gnome.desktop.peripherals.mouse speed`, else
  `org.cinnamon.desktop.peripherals.mouse speed`; KDE: `~/.config/kcminputrc`, a group for the
  switch's mouse (name contains "Twindesk") with `PointerAcceleration`. Else no `speed` line.
- Layout: GNOME `org.gnome.desktop.input-sources` (`mru-sources` first entry, else `sources[0]`);
  KDE `~/.config/kxkbrc` `LayoutList` first; else `setxkbmap -query` on X11.
- One instance at a time (lock file in `$XDG_RUNTIME_DIR`). `twindesk-helper --once` finds the switch,
  prints what it would send, sends it, and exits (status and testing).
- Install (`install.sh`, Linux branch): download the released file to `~/.local/bin/twindesk-helper`,
  write `~/.config/autostart/twindesk-helper.desktop`, stop an old copy, start the new one detached.
  No sudo.

## Linux top-bar icon (0.2.1; owner: "yes, build it as 0.2.1 for gnome and kde")

- A StatusNotifierItem (`org.kde.StatusNotifierItem-<pid>-1`, object `/StatusNotifierItem`) with a
  `com.canonical.dbusmenu` menu at `/MenuBar`, written with Gio on the session bus: no new packages.
  Registers with `org.kde.StatusNotifierWatcher` and again whenever the watcher comes back. KDE
  Plasma shows it natively; GNOME shows it with the AppIndicator extension (Ubuntu ships it on).
- Icon: the Mac menu-bar drawing as SVG in `~/.local/share/twindesk/icons` (`IconThemePath`,
  `IconName` `twindesk-helper`), drawn in `currentColor` with class `ColorScheme-Text` so KDE
  recolours it for light panels; light (#f2f2f2) by default for GNOME's dark top bar.
- Menu: "Twindesk X.Y.Z" and the status line ("Connected: PC 1 · 1920×1080, 1 screen" or "Looking
  for the switch…"), both greyed; Send setup now; Other PC on the left / on the right (radio); Quit
  Twindesk. The tooltip is the status line.
- Other PC side is now a Linux setting too: saved as `other=left|right` in
  `$XDG_CONFIG_HOME/twindesk/helper.conf`, sent in the full set (`other` line) only once picked.
- No icon host on the session bus: the helper runs as before, without an icon.

## Windows helper

- C# for .NET Framework 4.8, built by `csc` on GitHub's `windows-latest` runner, with the WinRT
  contracts referenced from the Windows SDK. `Twindesk.exe`, per-monitor-v2 DPI aware (manifest),
  WinForms `NotifyIcon` tray: status line, Send setup now, Other PC left/right, Start at login, Quit.
- Finds the switch: `DeviceInformation.FindAllAsync` with
  `BluetoothLEDevice.GetDeviceSelectorFromConnectionStatus(Connected)`, name "Twindesk PC n"; then
  `GetGattServicesForUuidAsync(service, Cached)` and the characteristic; writes with
  `GattWriteOption.WriteWithoutResponse`. Re-checks every 10 s when not found.
- Screens: `SystemInformation.VirtualScreen` (physical px thanks to the DPI manifest);
  `SystemEvents.DisplaySettingsChanged` triggers a resend.
- Speed: `SystemParametersInfo(SPI_GETMOUSESPEED)` 1..20 mapped to Windows' multiplier table
  (10 → 1.0). Layout: the foreground thread's keyboard layout (`GetKeyboardLayout`), 0x0409 → us,
  0x0407 → de.
- Install (`install.ps1`): download `Twindesk.exe` to `%LOCALAPPDATA%\Twindesk`, `Unblock-File`, add
  `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\Twindesk`, stop an old copy, start it. No admin.
- SmartScreen: it warns for files carrying the Mark of the Web, which browsers add. `Invoke-WebRequest`
  in the installer doesn't, and `Unblock-File` clears it if present, so normally no prompt; Defender
  may still scan the exe. A signing certificate would remove the rest; not now.
- Can't be tested on the bench (no Windows PC): BLE through WinRT while Windows holds the HID part,
  DPI, tray, SmartScreen/Defender, typed install. CI compiles it and runs the shared cases.

## Mac helper 0.2.0

- `speed`: `UserDefaults.standard` `com.apple.mouse.scaling` (global domain); skipped when missing or
  < 0 (acceleration off).
- `layout`: current keyboard input source id (`TISCopyCurrentKeyboardLayoutInputSource`):
  `com.apple.keylayout.US`/`ABC` → us, `com.apple.keylayout.German` → de.
- Re-read with every hello; full set resent on change.

## Switch (firmware, `km_glue.c` and keymaps; not `hogp.c`)

- `speed` and `layout` lines; unchanged values do nothing (no flash write), like `pointer`/`screen`.
- Per-PC layout in the saved config (version 5, migrated from 4 with layout us); console
  `Y<pc> us|de` sets it; `m` shows it.
- **Right Ctrl + Shift + S** (owner's choice, 2026-12-14): the same as Right Ctrl + S, but it first sets
  the active PC's layout to German and saves it, then types with it. This is how a German PC gets its
  layout before any helper runs there (kit users have no console). km_core reports it as its own
  action (`KM_ACT_SETUP_DE`).
- Keymaps: `keymap(layout, mac, c, &mods, &code)`: US as today; German PC (`|` = AltGr+`<`,
  `/` = Shift+7, `:` = Shift+`.`, `-` on the US `/` key, y/z swapped, ...); German Mac (`|` = Option+7).
  Host tests for every string the switch types, in both layouts.
- Right Ctrl+S, no helper running:
  - Linux: Ctrl+Alt+T, wait 1.5 s, type `curl -fsSL https://moemenmostafa.github.io/edge-km-setup/install.sh | sh`.
  - Windows: Win+R, `powershell`, Enter (opens the window), wait 1.5 s, type
    `irm https://moemenmostafa.github.io/edge-km-setup/install.ps1 | iex`.
  - Mac: as today.
  - Helper running: nothing, on every OS.
  - The "Twindesk setup" window (3 min) still opens on Linux and Windows, so the setup page keeps
    working when opened by hand: it stays the way to fix a wrong OS and the fallback on desktops
    without Ctrl+Alt+T. The page gets Linux and Windows install cards like the Mac one. (Builder's
    call, marked as such.)
  - A wrong or undetected OS types the wrong OS's command; nothing runs (no Enter). Accepted; the
    setup page's OS choice or the console fixes the OS. (Builder's call.)

## Updates (owner picked B: "B, Linux automatic and Mac one click")

- Every helper asks `releases/latest` 10 min after start, then once a day; GitHub redirects to the
  release page, whose `helper-vX.Y.Z` tag is the version. Newer than its own (numbers compared, 0.2 =
  0.2.0) means an update; a `dev` build never updates. Shared cases: `helper/update-cases.txt`.
- Linux: automatic. Downloads that release's `twindesk-helper`, takes it only if it parses as Python
  and its `VERSION` is that version, writes it beside itself and renames it over itself, then
  re-executes in the same process (the lock passes to the new copy). Errors: logged, try again tomorrow.
- Mac: one click. A menu item "Update to X.Y.Z" appears; clicking it runs the installer
  (`install.sh`), which downloads first, then quits the app, replaces it and opens it. A failed
  download leaves the app running and the item says the last try failed; output goes to
  `~/Library/Logs/Twindesk-update.log`. Not automatic because a changed ad-hoc signed app may make
  macOS ask for Bluetooth permission again, and the user should be there for that.
- Windows (part 2): same check; how it installs is decided in its own plan.
- Macs on 0.1.1 have no updater: they update to 0.2.0 by running the install command once.

## Release and order

- One workflow on `helper-v*` tags: macOS job (zip), Linux job (tests, the `.py` file), Windows job
  (tests, `Twindesk.exe`), then one release with all three. Manual runs build without releasing.
- Order: Linux helper, Mac 0.2.0, firmware (speed/layout no-op, layout, keymaps, Linux typed install)
  first — testable on this bench. Windows helper and Windows typed install second, CI-tested only.
- Publishing to `edge-km-setup`, releases and commits in this repo need the owner's OK each time.

## Left to the builder

- Exact retry timings, log wording, and the menu wording on Windows.
- How the shared cases file is located by each test runner.
