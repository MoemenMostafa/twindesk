# Mac Typed Install Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Right Ctrl + S with a Mac active opens Terminal and types the helper's install command (no Enter), unless the helper already runs on that PC's link.

**Architecture:** The US key typer moves out of `km_glue.c` into a pure, host-tested file. `km_glue` learns "helper running" from a new `helper <version>` setup line and forgets it when `pclink` sees that PC's link drop. The Mac branch of `setup_task` replaces the Chrome/setup-page route.

**Tech Stack:** C (ESP-IDF 5.5, FreeRTOS), host tests with `cc` + ASan/UBSan (`firmware/tests`), Swift (helper, compiled in CI).

**Spec:** `docs/design-notes/specs/2026-12-13-mac-typed-install-design.md`

## Global Constraints

- Install command, typed exactly: `curl -fsSL https://moemenmostafa.github.io/edge-km-setup/install.sh | sh`. Never followed by Enter.
- Mac sequence: Cmd+Space, 1 s, `Terminal`, 800 ms, Enter, 2.5 s, Cmd+N, 1 s, command.
- Typing only from the setup action (Right Ctrl + S, console `u`).
- US layout only. `|` = Shift + 0x31.
- Helper line: `helper <version>`, sent first on every connect and every 30 s; running = a hello in the last 75 s.
- On a Mac, `km_glue_open_setup` opens no setup-device window.
- No commits without the owner's OK (Step "Commit" = stage only, commit when the owner says so).

## Review Focus

1. Helper quit without the link dropping: the flag stays set, so the combo types nothing until the Mac's link drops. Accepted for v1; the log line says why nothing was typed.
2. Spotlight slow to open on the first press: `Terminal` lands in the focused app. 700 ms as today's Chrome route; bench check on the owner's Mac.
3. Terminal already open with a busy window: Cmd+N gives a fresh shell. Bench check.
4. A setup page (not the helper) writing lines: it never sends `helper`, so the flag isn't set. Covered by construction.
5. Repeated presses while typing: `s_setup_busy` already drops them.

---

### Task 1: US key typer, pure and tested

**Files:**
- Create: `firmware/esp32-revd/main/keymap_us.c`, `firmware/esp32-revd/main/keymap_us.h`
- Create: `firmware/tests/test_keymap.c`
- Modify: `firmware/tests/Makefile` (target `test_keymap`, added to `run` and `clean`)
- Modify: `firmware/esp32-revd/main/CMakeLists.txt` (add `keymap_us.c` to SRCS)
- Modify: `firmware/esp32-revd/main/km_glue.c` (delete `usage_of`, call `keymap_us`)

**Interfaces:**
- Produces: `#define KEYMAP_SHIFT 0x02`; `bool keymap_us(char c, uint8_t *mods, uint8_t *code);` (false for characters it can't type).

- [ ] **Step 1: Write `test_keymap.c`** (same CHECK style as `test_led.c`): every character of the install command and of `https://moemenmostafa.github.io/edge-km-setup/?pc=2&os=mac&other=left` maps; `'|'` → (0x02, 0x31); `':'` → (0x02, 0x33); `'/'` → (0, 0x38); `'-'` → (0, 0x2D); `'A'` → (0x02, 0x04); `'0'` → (0, 0x27); `'&'` → (0x02, 0x24); `'\n'` → false.
- [ ] **Step 2: `make -C firmware/tests test_keymap`**: fails (no `keymap_us.h`).
- [ ] **Step 3: Implement** by moving `usage_of` from `km_glue.c` unchanged and adding `|`.
- [ ] **Step 4: `make -C firmware/tests run`**: all suites pass, including `all keymap checks passed`.

### Task 2: Firmware Mac route and helper flag

**Files:**
- Modify: `firmware/esp32-revd/main/km_glue.c`, `km_glue.h`, `pclink.c`

**Interfaces:**
- Consumes: `keymap_us` (Task 1).
- Produces: `void km_glue_pc_down(int pc);` (pclink calls it when a ready bit goes 1 → 0).

- [ ] **Step 1:** `km_glue_setup`: a line starting `helper ` sets `s_helper[pc] = true` (logged by the existing `setup from PC n:` line); no command.
- [ ] **Step 2:** `pclink.c` rx_task: for each PC whose bit was set in the old `s_ready_bits` and is clear in the new one, call `km_glue_pc_down(pc)`, which clears `s_helper[pc]` and logs it if it was set.
- [ ] **Step 3:** `setup_task` Mac branch per Global Constraints; with `s_helper[pc]` log `PC %d: the Twindesk helper is running, nothing to install` and type nothing. The trailing Enter stays for Linux/Windows only. `km_glue_open_setup`: skip the setup window when the active PC's profile is a Mac.
- [ ] **Step 4:** Build: `idf.py build` in `firmware/esp32-revd` (env per README): no warnings in changed files.

### Task 3: Helper sends `helper <version>`

**Files:**
- Modify: `helper/mac/Sources/SetupLines.swift`, `helper/mac/Tests/SetupLinesTests.swift`, `helper/mac/Sources/App.swift`

**Interfaces:**
- Produces: `func setupLines(screens: [ScreenFrame], side: String?, version: String? = nil) -> [String]` (with a version, `helper <version>` comes first).

- [ ] **Step 1: Tests:** `setupLines(screens: one, side: nil, version: "0.1.0") == ["helper 0.1.0", "os mac", "screen 1512x982", "pointer abs"]`; existing checks unchanged.
- [ ] **Step 2: Implement;** `App.swift` passes `Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String`.
- [ ] **Step 3:** Runs in CI with the helper (mac-helper plan Task 4).

### Task 4: Bench (with the owner)

- [ ] Flash app-only (`idf.py -p /dev/ttyUSB0 app-flash`), with the keyboard-lag fix in `main.c`.
- [ ] Mac active, helper not installed: Right Ctrl + S → Terminal, fresh window, command typed, no Enter.
- [ ] Owner presses Enter; helper connects; log shows `setup from PC 2: helper …`; console `m` shows the Mac's size.
- [ ] Right Ctrl + S again: log `nothing to install`, nothing typed.
