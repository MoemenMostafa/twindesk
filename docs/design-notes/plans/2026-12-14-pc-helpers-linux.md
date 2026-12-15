# PC helpers, part 1: Linux helper, Mac 0.2.0, switch speed/layout — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Linux helper that keeps the switch right about this PC (screens, OS, speed, layout, running), the Mac helper sending speed and layout too, and the switch typing install commands on Linux in US or German layout.

**Architecture:** All helpers write the same setup lines without response to the setup characteristic on the link the PC already has. The Linux helper is one Python/PyGObject file (BlueZ over D-Bus, GTK for screens). The switch maps `speed`/`layout` lines to console commands that do nothing when unchanged; typing goes through a layout-aware keymap. Windows is part 2 (its own plan).

**Tech Stack:** Python 3 + PyGObject (Gio, GLib, Gdk 4/3); Swift 5 (`swiftc`, CI on macOS); ESP-IDF 5.5 C; host tests with `make -C firmware/tests run`; GitHub Actions in `MoemenMostafa/edge-km-setup`.

**Spec:** `docs/design-notes/specs/2026-12-14-pc-helpers-design.md`

## Global Constraints

- Setup service `E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E01`, characteristic `...5E02`; writes without response only; no reads.
- Line order: `helper <v>`, `os <mac|linux|win>`, `speed <v>`, `screen <w>x<h>`, `pointer rel|abs` (Mac only), `other left|right`, `layout us|de`.
- Hello `helper <v>` every 30 s; the switch counts a helper as running for 75 s.
- `speed` only when acceleration is on: Mac `com.apple.mouse.scaling` ≥ 0; Linux not with the `flat` profile.
- Install URLs: `https://moemenmostafa.github.io/edge-km-setup/install.sh` (Mac, Linux); typed Linux command `curl -fsSL https://moemenmostafa.github.io/edge-km-setup/install.sh | sh`.
- No sudo; Linux files: `~/.local/bin/twindesk-helper`, `~/.config/autostart/twindesk-helper.desktop`.
- Firmware: change `km_glue.c`, keymaps, `km_core.c/.h`, tests; never `hogp.c` (another session owns it). Flash app-only (`idf.py -p /dev/ttyUSB0 app-flash`).
- No commits in this repo, no push or release in `edge-km-setup`, without the owner's OK.
- Use "Twindesk" in new text.

## Review Focus

1. BlueZ not yet resolved the GATT services after a reconnect (`ServicesResolved` false): the helper must wait, not give up or crash, and send once they appear.
2. The switch's adapter off / BlueZ restarted / no Bluetooth at all: the helper keeps running quietly and recovers.
3. Monitors hot-plugged or a scale change on Wayland: one resend with the new bounding box, not a burst.
4. A second copy started (autostart + install): only one runs.
5. Config migration v4 → v5 on the live unit: every existing setting kept (Mac speed 2.5, screens, side), layout us.

---

### Task 1: Shared cases and the Linux helper's pure logic

**Files:**
- Create: `helper/cases.txt`, `helper/linux/twindesk_helper.py` (pure part), `helper/linux/test_twindesk_helper.py`

**Interfaces:**
- Produces (Python, importable without gi):
  - `desktop_size(rects: list[tuple[float,float,float,float]]) -> tuple[int,int]` (bounding box, rounded; (0,0) when empty)
  - `setup_lines(os: str, rects, side: str|None, version: str|None, speed: float|None, layout: str|None) -> list[str]` (pointer line only for `mac`; speed formatted with `%g`)
  - `pc_label(name: str|None) -> str` ("PC 2" or "?")
  - `layout_from_xkb(name: str|None) -> str|None` ("us"/"de" from `us`, `us+intl`? no: only exact `us`/`de` and variants `us+...`→us, `de+...`→de; else None)
  - `read_cases(path) -> list[dict]` parsing `helper/cases.txt`
- `cases.txt` line format: `name | os | x,y,w,h;x,y,w,h | side | version | speed | layout | line;line;...` — empty field = none.

- [ ] **Step 1: Write `helper/cases.txt`** with at least: Mac one screen `0,0,1512,982` → `os mac;screen 1512x982;pointer abs`; Mac two screens `0,0,1512,982;1512,0,1920,1080` with version 0.2.0, speed 2.5, layout us → `helper 0.2.0;os mac;speed 2.5;screen 3432x1080;pointer rel;layout us`; Linux one screen 1920x1080 speed 0 → `os linux;speed 0;screen 1920x1080`; Linux negative origin `-1920,0,1920,1080;0,0,2560,1440` side left layout de → `os linux;screen 4480x1440;other left;layout de`; no screens → `os linux`; bad side `up` ignored.
- [ ] **Step 2: Write the failing tests** in `test_twindesk_helper.py` (unittest): every `cases.txt` row through `setup_lines`; `pc_label("Twindesk PC 2") == "PC 2"`, `pc_label(None) == "?"`, `pc_label("Twindesk") == "?"`; `layout_from_xkb("de") == "de"`, `("us+intl")=="us"`, `("fr") is None`; `desktop_size([]) == (0,0)`.
- [ ] **Step 3: Run** `python3 -I -m unittest discover -s helper/linux -v` — Expected: FAIL (module/functions missing).
- [ ] **Step 4: Implement** the pure functions at the top of `twindesk_helper.py`; gi imported only inside `main()`.
- [ ] **Step 5: Run** the same command — Expected: all pass.

### Task 2: Linux helper runtime

**Files:** Modify `helper/linux/twindesk_helper.py` (runtime part)

**Interfaces:**
- Consumes Task 1's functions.
- Produces CLI: `twindesk-helper` (daemon), `twindesk-helper --once` (find, print lines, send, exit 0; exit 1 when no switch), `--version`.
- `VERSION = "dev"` placeholder line exactly `VERSION = "dev"  # set by the release build`, replaced by CI.

- [ ] **Step 1: Implement** with Gio on the system bus: `find_switch()` → (device path, name, char path) or None, via `GetManagedObjects` (connected `Device1`, UUIDs contain the setup service, name not "Twindesk setup", `ServicesResolved` true, characteristic under the device path with the setup UUID). `write_line(char_path, line)` → `WriteValue(ay, {"type": <"command">})`, errors logged, not raised.
- [ ] **Step 2: Implement** screens: `Gtk.init()` then GTK4 `Gdk.Display.get_default().get_monitors()` (geometry per item; `items-changed` → 1 s debounce → resend); fallback GTK3 (`Gdk.Display.get_n_monitors/get_monitor`, `Gdk.Screen` `monitors-changed`). No display → no screen line.
- [ ] **Step 3: Implement** speed (`Gio.SettingsSchemaSource` lookup for `org.gnome.desktop.peripherals.mouse`, then `org.cinnamon.desktop.peripherals.mouse`: `speed` unless `accel-profile` is `flat`; KDE `~/.config/kcminputrc` group whose name contains "Twindesk" with `PointerAcceleration`, unless `PointerAccelerationProfile=1` (flat)) and layout (GNOME `org.gnome.desktop.input-sources` `mru-sources` first else `sources[0]`, xkb id through `layout_from_xkb`; KDE `~/.config/kxkbrc` `LayoutList`; X11 `setxkbmap -query`).
- [ ] **Step 4: Implement** the loop: GLib main loop; every 5 s `find_switch`; on a new device path send the full set; every 30 s re-read speed/layout and send the full set if lines changed, else the hello alone; lock file `$XDG_RUNTIME_DIR/twindesk-helper.lock` with `fcntl.flock` (second copy prints and exits 0).
- [ ] **Step 5: Bench** `python3 -I helper/linux/twindesk_helper.py --once` on this PC — Expected: prints `connected to Twindesk PC 1` and `helper dev, os linux, speed <v>, screen 1920x1080, layout us`; ESP32 console (`stty … ; cat /dev/ttyUSB0`) shows `setup from PC 1: screen 1920x1080` and `m` shows PC 1 at 1920x1080.
- [ ] **Step 6: Bench** run the daemon 2 minutes — Expected: ESP32 log shows `setup from PC 1: helper dev` every ~30 s and no repeated `screen` lines.

### Task 3: One install script for Mac and Linux

**Files:** Move `helper/mac/install.sh` → `helper/install.sh` (Darwin branch unchanged); add the Linux branch.

- [ ] **Step 1: Implement** Linux branch: check `python3 -c "import gi"` (else print which package to install for apt/dnf/pacman/zypper and exit 1); download `releases/latest/download/twindesk-helper` to a `mktemp` dir, then to `~/.local/bin/twindesk-helper` (`chmod 755`); write the autostart `.desktop` (`Exec=$HOME/.local/bin/twindesk-helper`, `X-GNOME-Autostart-enabled=true`, `NoDisplay=true`); `pkill -f "$HOME/.local/bin/twindesk-helper"`; start it with `setsid -f` and output to `/dev/null`; print what was done. Other systems: refuse with a message.
- [ ] **Step 2: Run** `sh -n helper/install.sh` — Expected: no output. Run it on this PC against a local file via an env override `TWINDESK_HELPER_URL=file://...` — Expected: files in place, one helper process (`pgrep -fc twindesk-helper` = 1), ESP32 log shows its hello.

### Task 4: Mac helper 0.2.0 (speed, layout, shared cases)

**Files:** Modify `helper/mac/Sources/SetupLines.swift`, `helper/mac/Sources/App.swift`, `helper/mac/Tests/SetupLinesTests.swift`, `helper/mac/test.sh`, `helper/mac/build.sh`

**Interfaces:**
- `setupLines(screens:side:version:speed: Double? = nil, layout: String? = nil) -> [String]` (Mac lines in the protocol order; speed `%g`-style: `2.5`, `0.6875`, `0`).
- `layoutFromInputSource(_ id: String?) -> String?` ("com.apple.keylayout.US"/"…ABC" → us, "…German" → de).
- Swift tests read `../cases.txt` rows with os `mac` (path passed by `test.sh` as an argument).

- [ ] **Step 1: Write failing tests**: all mac rows of `cases.txt`; `layoutFromInputSource` three cases and nil.
- [ ] **Step 2: Implement**; App: `speed` from `UserDefaults.standard.object(forKey: "com.apple.mouse.scaling") as? Double` (nil or < 0 → none), layout from `TISCopyCurrentKeyboardLayoutInputSource` id (Carbon); the 30 s timer calls `sendScreens(force: false)` (sends only when lines changed) and then the hello.
- [ ] **Step 3: Run** CI on a branch of `edge-km-setup` (owner's OK covers branch pushes for testing? — ask before the first push) — Expected: `N checks, 0 failed`, built zip.

### Task 5: Switch: speed and layout lines, config v5, keymaps

**Files:** Modify `firmware/esp32-revd/main/km_glue.c`, rename `keymap_us.c/.h` → `keymap.c/.h` (keep a `keymap_us` wrapper only if something else uses it), `firmware/esp32-revd/main/CMakeLists.txt`, `firmware/tests/test_keymap.c`, `firmware/tests/Makefile`

**Interfaces:**
- `bool keymap(uint8_t layout, bool mac, char c, uint8_t *mods, uint8_t *code)`; `KEYMAP_US 0`, `KEYMAP_DE 1`, `KEYMAP_SHIFT 0x02`, `KEYMAP_ALTGR 0x40` (right Alt), `KEYMAP_OPT 0x04` (left Alt = Option).
- Config: `uint8_t layout[2]` appended to `glue_cfg_t`, `CFG_VERSION 5`, v4 struct kept for migration (layout 0).
- Console: `Y<pc> us|de`; `km_glue_setup`: `speed <v>` → `S<pc> <v>`, `layout <x>` → `Y<pc> <x>`.

- [ ] **Step 1: Write failing tests** (`test_keymap.c`): every typed string (Mac, Linux install commands, setup URL, "Terminal", "powershell", Windows command) typeable in US, DE-PC and DE-Mac; DE-PC: `/`→(SHIFT,0x24), `:`→(SHIFT,0x37), `-`→(0,0x38), `|`→(ALTGR,0x64), `y`→(0,0x1D), `z`→(0,0x1C), `.`→(0,0x37); DE-Mac: `|`→(OPT,0x24); US unchanged.
- [ ] **Step 2: Run** `make -C firmware/tests run` — Expected: build fails / FAIL lines.
- [ ] **Step 3: Implement** keymap.c; `S` same value → no save; `Y` command (same → no save); `m` prints the layout; `type_str` uses the PC's layout and `is_mac`.
- [ ] **Step 4: Run** host tests — Expected: all pass. `idf.py build` — Expected: exit 0, no new warnings.

### Task 6: Right Ctrl+Shift+S and the Linux typed install

**Files:** Modify `firmware/rp2040-a/src/km_core.c/.h`, `firmware/tests/test_main.c`, `firmware/esp32-revd/main/km_glue.c`

**Interfaces:** `KM_ACT_SETUP_DE = 8` in `km_action_t`; `km_glue_open_setup_layout(int layout)` (or a parameter) used for both actions.

- [ ] **Step 1: Write failing test** in `test_main.c`: Right Ctrl + S → action 7; Right Ctrl + (Left or Right) Shift + S → action 8; plain S → none.
- [ ] **Step 2: Run** host tests — Expected: FAIL. **Step 3: Implement** — Expected after: PASS.
- [ ] **Step 4: Implement** `setup_task`: Linux branch (not Mac, not Windows): helper running → log, nothing typed; else Ctrl+Alt+T (`tap(pc, 0x01|0x04, 0x17)`), wait 1500 ms, type `LINUX_INSTALL`, no Enter. Windows branch unchanged in part 1. The setup window still opens on non-Mac PCs. `KM_ACT_SETUP_DE` sets the active PC's layout to de (saved) first.
- [ ] **Step 5: Build, flash app-only, bench** with no helper running on Linux: Right Ctrl+S — Expected: a terminal opens with the command typed, no Enter; ESP32 log `typing the helper's install command`. With the helper running — Expected: `nothing to install`.

### Task 7: CI, release and setup page (publish needs the owner's OK)

**Files (public repo `edge-km-setup`):** `.github/workflows/helpers.yml` (replaces `mac-helper.yml`), `install.sh` (from Task 3), `helper/linux/*`, `helper/cases.txt`, `index.html` (Linux install card); this repo: `helper/ci/helpers.yml` copy.

- [ ] **Step 1:** Workflow jobs: `mac` (test + build zip, upload artifact), `linux` (`python3 -m unittest`, stamp `VERSION`, upload `twindesk-helper`), `release` (on `helper-v*` tags, needs both, `gh release create` with both assets). Manual runs: artifacts only.
- [ ] **Step 2:** Run it on a branch (with the owner's OK) — Expected: both jobs green.
- [ ] **Step 3:** With the owner's OK: merge, tag `helper-v0.2.0`, check both `latest/download` URLs return 200, run the install on this PC and on the Mac.
