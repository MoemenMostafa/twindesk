# Twindesk macOS Helper Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A menu-bar app for macOS that sends the Mac's screens to the Twindesk automatically, over the Bluetooth link macOS already has with it, and installs with one command.

**Architecture:** Three Swift files compiled with `swiftc` (no Xcode project): pure setup logic (unit-tested), a CoreBluetooth link to the switch, and the AppKit menu-bar app. `build.sh` makes a universal, ad-hoc-signed `Twindesk.app` and zips it; a GitHub Actions workflow in the public repo runs the tests, builds and publishes the zip as a release asset; `install.sh` downloads and opens it.

**Tech Stack:** Swift 5 language mode, AppKit, CoreBluetooth, ServiceManagement (`SMAppService`), bash, GitHub Actions (`macos-latest`).

**Spec:** `docs/design-notes/specs/2026-12-12-mac-helper-design.md`

## Global Constraints

- Bundle id `io.github.moemenmostafa.twindesk`, app name `Twindesk`, `LSUIElement` true, `LSMinimumSystemVersion` 13.0.
- `NSBluetoothAlwaysUsageDescription`: "Twindesk talks to your Twindesk over Bluetooth to tell it about your screens."
- Setup service `E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E01`, characteristic `E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E02`; reading it gives `PC 1` / `PC 2`; writes with response, one line each.
- Lines: `os mac`, `screen <w>x<h>` (union of all `NSScreen` frames, points, rounded), `pointer rel` (more than one screen) or `pointer abs`, `other left|right` only when the user picked a side.
- Universal binary (arm64 + x86_64), ad-hoc signed (`codesign --force --deep -s -`).
- Release asset name `Twindesk-mac.zip`; download URL `https://github.com/MoemenMostafa/edge-km-setup/releases/latest/download/Twindesk-mac.zip`; install command `curl -fsSL https://moemenmostafa.github.io/edge-km-setup/install.sh | sh`.
- No firmware change. Never disconnect or open a second link to the switch.
- No Swift on the Linux dev machine: Swift compiles and tests run in CI (and on the user's Mac). Sources live in the project at `helper/mac/` and are copied to the public repo `MoemenMostafa/edge-km-setup` (local clone `$S/edge-km-setup`, `S=/tmp/claude-1000/s/883314011566/scratchpad`) for CI.
- Project commits go to `claude/rev-d` through a temporary worktree (the main checkout is on `rev-c` with rev D uncommitted); public-repo commits use the GitHub no-reply author already configured there.

## Review Focus

1. Switch off or restarting when the app starts or later: status `Looking for the switch…`, retry every 10 s, no crash, sends once it is back. (Task 2 test: state machine stays in `.searching` and schedules a retry when nothing is found.)
2. Bluetooth permission denied: status `Bluetooth permission needed` with a menu item opening System Settings > Privacy & Security > Bluetooth. (Task 3 manual check.)
3. Screens change while not connected: the latest layout is sent right after connecting, not lost. (Task 2 test: `pending` lines are sent on connect.)
4. Docking: several screen-change notifications within a second send once. (Task 3: 1 s debounce; manual check by unplugging a screen.)
5. A screen left of or above the main one (negative origin): size is still the true union. (Task 1 test.)

---

### Task 1: Setup logic (pure, tested)

**Files:**
- Create: `helper/mac/Sources/SetupLines.swift`
- Create: `helper/mac/Tests/SetupLinesTests.swift`
- Create: `helper/mac/test.sh`

**Interfaces:**
- Produces: `struct ScreenFrame { let x, y, w, h: Double }`; `func desktopSize(_ screens: [ScreenFrame]) -> (w: Int, h: Int)`; `func setupLines(screens: [ScreenFrame], side: String?) -> [String]` (order: `os mac`, `screen WxH`, `pointer rel|abs`, then `other <side>` if side is `left` or `right`).

- [ ] **Step 1: Write the failing tests** in `Tests/SetupLinesTests.swift` as a `main`-style runner (no XCTest: `swiftc` only) with a `check(_ cond: Bool, _ name: String)` helper that counts failures and `exit(1)` at the end if any:

```swift
let one = [ScreenFrame(x: 0, y: 0, w: 1512, h: 982)]
let two = [ScreenFrame(x: 0, y: 0, w: 1512, h: 982), ScreenFrame(x: 1512, y: 0, w: 1920, h: 1080)]
let leftOfMain = [ScreenFrame(x: 0, y: 0, w: 1512, h: 982), ScreenFrame(x: -1920, y: -98, w: 1920, h: 1080)]
check(desktopSize(two) == (3432, 1080), "two side by side")
check(desktopSize(leftOfMain) == (3432, 1080), "negative origin")
check(desktopSize([ScreenFrame(x: 0, y: 0, w: 1469.5, h: 956.4)]) == (1470, 956), "rounded")
check(setupLines(screens: one, side: nil) == ["os mac", "screen 1512x982", "pointer abs"], "one screen")
check(setupLines(screens: two, side: nil) == ["os mac", "screen 3432x1080", "pointer rel"], "two screens")
check(setupLines(screens: two, side: "left").last == "other left", "side")
check(!setupLines(screens: two, side: "up").contains { $0.hasPrefix("other") }, "bad side ignored")
check(setupLines(screens: [], side: nil) == ["os mac"], "no screens: no size")
```

`test.sh`: `swiftc -O Sources/SetupLines.swift Tests/SetupLinesTests.swift -o /tmp/twindesk-tests && /tmp/twindesk-tests` (run from `helper/mac`).

- [ ] **Step 2: Run to verify it fails** — no Swift locally: this runs in CI (Task 4) or on the Mac. Expected first: compile error, `desktopSize` undefined.
- [ ] **Step 3: Implement** `ScreenFrame`, `desktopSize`, `setupLines` in `Sources/SetupLines.swift` (Foundation only; union of min/max edges, `.rounded()`; empty list gives no `screen`/`pointer` lines).
- [ ] **Step 4: Run `./test.sh`** — Expected: `8 checks, 0 failed`.
- [ ] **Step 5: Commit** (project, via worktree) `helper/mac/Sources/SetupLines.swift helper/mac/Tests helper/mac/test.sh` — "Mac helper: setup lines from the screen layout".

### Task 2: Link to the switch (CoreBluetooth)

**Files:**
- Create: `helper/mac/Sources/SwitchLink.swift`
- Modify: `helper/mac/Tests/SetupLinesTests.swift` (add link-state tests)

**Interfaces:**
- Consumes: nothing from Task 1.
- Produces:
  - `enum LinkState: Equatable { case starting, noPermission, bluetoothOff, searching, connected(pc: String) }`
  - `final class SwitchLink: NSObject` with `var onState: ((LinkState) -> Void)?`, `private(set) var state: LinkState`, `func send(_ lines: [String])` (replaces any not-yet-sent lines; sent when connected), `init(central: CBCentralManager? = nil)` (nil: creates its own on the main queue).
  - Pure helper for tests: `func nextAfterSearch(found: Bool) -> (state: LinkState, retryIn: TimeInterval?)` → `found ? (.searching, nil) : (.searching, 10)`.

- [ ] **Step 1: Add failing tests:** `nextAfterSearch(found: false) == (.searching, 10)`; `nextAfterSearch(found: true).retryIn == nil`; a `SwitchLink` that is not connected keeps `send` lines as pending (`link.pendingForTest == ["os mac"]` after `send(["os mac"])`; expose `var pendingForTest: [String]` internal).
- [ ] **Step 2: Run `./test.sh`** (add `Sources/SwitchLink.swift` to its file list) — Expected: compile error.
- [ ] **Step 3: Implement** with the proven flow from `helper/mac/twindesk-setup.swift`: `retrieveConnectedPeripherals(withServices: [svc])`, fallback HID `1812` named `Twindesk*`; `connect`; discover service + characteristic; read → `connected(pc:)`; write `pending` lines one at a time with response, each removed on `didWriteValueFor` without error; on error or disconnect → `searching` and retry via `nextAfterSearch`. `.unauthorized` → `noPermission`, `.poweredOff` → `bluetoothOff`. Never call `cancelPeripheralConnection`.
- [ ] **Step 4: Run `./test.sh`** — Expected: all checks pass.
- [ ] **Step 5: Commit** — "Mac helper: link to the switch over the existing keyboard connection".

### Task 3: Menu-bar app

**Files:**
- Create: `helper/mac/Sources/App.swift`
- Create: `helper/mac/Info.plist`

**Interfaces:**
- Consumes: `ScreenFrame`, `setupLines(screens:side:)`, `desktopSize` (Task 1); `SwitchLink`, `LinkState` (Task 2).
- Produces: `@main` entry; the app bundle layout `Twindesk.app/Contents/{Info.plist,MacOS/Twindesk}` used by Task 4.

- [ ] **Step 1: Write `App.swift`:** `NSApplication` with `.accessory` activation, an `NSStatusItem` with SF Symbol `keyboard` (template). Menu: status line (disabled item) — `connected`: `Connected: PC 2 · 3432×1080, 2 screens`; `searching`/`starting`: `Looking for the switch…`; `noPermission`: `Bluetooth permission needed` plus item `Open Bluetooth settings…` (URL `x-apple.systempreferences:com.apple.preference.security?Privacy_Bluetooth`); `bluetoothOff`: `Bluetooth is off`. Items: `Send setup now`, `Other PC is on the left`, `Other PC is on the right` (checkmark from `UserDefaults` key `otherSide`; picking one stores it and sends), `Start at login` (checkmark = `SMAppService.mainApp.status == .enabled`; toggles register/unregister), separator, `Quit Twindesk`.
- [ ] **Step 2: Wire sending:** on launch and on `NSApplication.didChangeScreenParametersNotification` (debounce 1 s with a `DispatchWorkItem`), build `ScreenFrame`s from `NSScreen.screens.map(\.frame)` and call `link.send(setupLines(screens:side:))`. Skip if the lines equal the last lines sent on this connection, except for `Send setup now`. First launch (`UserDefaults` key `didRegisterLogin` unset): `SMAppService.mainApp.register()`, then set the key.
- [ ] **Step 3: Write `Info.plist`** with the Global Constraints values, `CFBundleExecutable` `Twindesk`, `CFBundleShortVersionString` from `build.sh` (placeholder `__VERSION__`).
- [ ] **Step 4: Verify** — compiled by Task 4's CI; on the Mac (Task 6): icon appears, status reaches `Connected: PC 2 …`, unplugging a screen logs one send on the switch (`setup from PC 2: screen …`).
- [ ] **Step 5: Commit** — "Mac helper: menu-bar app".

### Task 4: Build script and CI release

**Files:**
- Create: `helper/mac/build.sh`
- Create (public repo): `.github/workflows/mac-helper.yml`; copy `helper/mac/` to the public repo's `helper/mac/`

**Interfaces:**
- Consumes: Tasks 1–3 sources, `Info.plist`, `test.sh`.
- Produces: release asset `Twindesk-mac.zip` (contains `Twindesk.app`) on the latest release.

- [ ] **Step 1: Write `build.sh VERSION`:** run `./test.sh`; compile `Sources/*.swift` twice with `swiftc -O -parse-as-library -target arm64-apple-macos13` and `-target x86_64-apple-macos13`, `lipo -create` into `build/Twindesk.app/Contents/MacOS/Twindesk`; copy `Info.plist` with `__VERSION__` replaced; `codesign --force --deep -s - "build/Twindesk.app"`; `ditto -c -k --keepParent "build/Twindesk.app" build/Twindesk-mac.zip`.
- [ ] **Step 2: Write the workflow:** on `push` of tags `helper-v*` and `workflow_dispatch`; `runs-on: macos-latest`; `cd helper/mac && ./build.sh "${GITHUB_REF_NAME#helper-v}"`; publish with `gh release create "$GITHUB_REF_NAME" helper/mac/build/Twindesk-mac.zip --latest` (`permissions: contents: write`, `GH_TOKEN: ${{ github.token }}`).
- [ ] **Step 3: Push and tag `helper-v0.1.0`** in the public repo; watch with `gh run watch`.
- [ ] **Step 4: Verify** — run green (tests print `0 failed`), `curl -fsIL <download URL>` returns 200. A red run: read `gh run view --log-failed`, fix in `helper/mac/`, copy, re-tag `helper-v0.1.1`.
- [ ] **Step 5: Commit** project `helper/mac/build.sh` — "Mac helper: build script".

### Task 5: Install script and setup page

**Files:**
- Create (public repo, Pages root): `install.sh`; also `helper/mac/install.sh` in the project
- Modify: `setup/index.html` (project) and its copy in the public repo

**Interfaces:**
- Consumes: download URL and install command (Global Constraints).

- [ ] **Step 1: Write `install.sh`** (`#!/bin/sh`, `set -e`): refuse unless `uname` is `Darwin`; quit a running copy (`osascript -e 'quit app "Twindesk"'`, ignore errors); download the zip to a `mktemp -d` dir with `curl -fsSL`; `ditto -x -k` into `~/Applications` (create it), replacing `Twindesk.app`; `xattr -dr com.apple.quarantine` on it (ignore errors); `open "$HOME/Applications/Twindesk.app"`; print "Twindesk is in your menu bar. Allow Bluetooth when macOS asks."
- [ ] **Step 2: Page:** when the guessed OS is macOS, replace the Set up card with "Install the Twindesk helper": the install command in a `<code>` with a Copy button (existing `copyButton`), and one line: "It sends this Mac's screens to the switch automatically, now and whenever they change."
- [ ] **Step 3: Verify** — `sh -n install.sh` passes; page JS passes `node --check`; after Pages deploys, `curl -fsSL https://moemenmostafa.github.io/edge-km-setup/install.sh | head -3` shows the script.
- [ ] **Step 4: Commit** project `helper/mac/install.sh setup/index.html` and push the public repo.

### Task 6: Install and test on the Mac (with the user)

- [ ] **Step 1:** User runs the install command on the Mac; allows Bluetooth.
- [ ] **Step 2:** Check the switch log (`$S/c3.log`: `host 1: setup "screen …"`, `$S/esp.log`: `setup from PC 2: pointer rel`).
- [ ] **Step 3:** User unplugs the external screen: one new `screen 1512x982` + `pointer abs` within ~2 s; replugs: back to `3432x1080` + `pointer rel`.
- [ ] **Step 4:** User restarts the switch (or C3): status goes to `Looking for the switch…` and back to `Connected`, setup re-sent.
- [ ] **Step 5:** Commit the design doc and this plan with the project changes; update memory.
