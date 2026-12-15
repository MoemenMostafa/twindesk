# Plug and Play Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A fresh switch works with no setup: keyboard/mouse pair themselves, the PC's OS is detected, every screen is reachable at native speed, and the side of the other PC is learned from the first push.

**Architecture:** km_core gets an "unknown side" state and learns it (host-tested). km_glue defaults to the relative pointer and saves the learned side. The C3 detects each PC's OS from its link and reports it to the ESP32 like a setup line. bt_hid scans by itself while no keyboard/mouse is remembered.

**Tech Stack:** C (ESP-IDF 5.5.6, Bluedroid), host tests with `make run` in `firmware/tests`.

**Spec:** `docs/design-notes/specs/2026-12-12-plug-and-play-design.md`

## Global Constraints

- Setup (page, helper, console) always wins over anything detected or learned.
- Keep the native feel: no change to absolute-mode behaviour; relative mode must not feel worse than absolute did (user check).
- Build env: `export IDF_PYTHON_ENV_PATH=$HOME/.espressif/python_env/idf5.5_py3.12_env && . ~/esp/esp-idf/export.sh`; ESP32 on `/dev/ttyUSB0`, C3 on `/dev/ttyACM0`; kill the loggers before flashing.
- Commits to `claude/rev-d` through a temporary worktree only when the user asks.

## Review Focus

1. Side unknown and the user pushes at the outer edge first (away from the other PC): it switches and learns the wrong side. Expected: the user can fix it with setup or one push the other way after switching back? → Task 2 test pins: a learned side is only replaced by setup, so the risk is accepted and documented; the help text says how to reset (`L?`).
2. Buttons held while pushing at an edge (dragging): never switches, never learns. (Task 2 test.)
3. OS detection fails or is ambiguous: falls back to Linux profile (today's default), no Cmd swap. (Task 3.)
4. A remembered keyboard is just off: no auto-scan (scan only when none is remembered). (Task 4.)
5. Config from before this change: keeps its side, OS and pointer mode. (Task 2: migration keeps `pc2_side`.)

---

### Task 1: Spike — what the C3 can see of each PC

- [ ] **Step 1:** In `hogp.c`, on a PC's link once encrypted, register a GATT client (`esp_ble_gattc_app_register`), `esp_ble_gattc_open` is not needed (same link: use `esp_ble_gattc_search_service` on the existing conn via `esp_ble_gattc_aux_open`? if unavailable, read the GAP name with `esp_ble_gap_read_remote_name`-equivalent) and log: GAP Device Name, the list of primary service UUIDs, controller version/company (already logged), connection parameters asked for.
- [ ] **Step 2:** Flash the C3, reconnect both PCs, compare Linux vs Mac logs.
- [ ] **Step 3:** Decide the rule (e.g. Apple-only service UUID present → mac) and record it in the spec. If nothing reliable: drop Task 3, keep setup for OS.

### Task 2: Unknown side, learned from the first push (km_core)

**Files:** `firmware/rp2040-a/src/km_core.{c,h}`, `firmware/tests/test_main.c`, `firmware/esp32-revd/main/km_glue.c`

**Interfaces:** `pc2_side` may be `0` (unknown). `km_core_set_side(int8_t)` keeps accepting ±1 and now 0. New `km_out_t` callback `void (*on_side_learned)(int8_t pc2_side)`.

- [ ] **Step 1: Failing tests** in `test_main.c`: with `pc2_side = 0`, PC 1 active, pushing past the **left** edge by `push_px` switches to PC 2 and calls `on_side_learned(-1)`; afterwards pushing past PC 1's left edge switches again, past its right edge does not. With buttons held, pushing past either edge neither switches nor learns. With `pc2_side = +1`, behaviour is unchanged (existing tests).
- [ ] **Step 2:** `make run` → new checks fail.
- [ ] **Step 3:** Implement: when `pc2_side == 0`, check both edges; on a switch, set `pc2_side` from the edge crossed (PC 1 crossing right → +1, left → −1; PC 2 crossing right → −1, left → +1) and call `on_side_learned`. Entry x on the other PC: the edge facing back.
- [ ] **Step 4:** `make run` → all pass.
- [ ] **Step 5:** km_glue: fresh config `pc2_side = 0`; `on_side_learned` stores `s_cfg.pc2_side` and `cfg_save()` (outside the km lock is fine: called under it, NVS write is short); console `L?` resets to unknown; `print` shows "side not learned yet".

### Task 3: OS detected by the C3 (only if Task 1 found a rule)

**Files:** `firmware/esp32-revd/main/hogp.c`, `firmware/c3-revd/main/main.c`, `firmware/esp32-revd/main/km_glue.c`

- [ ] **Step 1:** C3 applies the rule after encryption and sends the existing setup frame with line `os <mac|linux|win> auto` to the ESP32.
- [ ] **Step 2:** km_glue: `os … auto` only applies when that PC's OS was never set by setup (new cfg flag `os_set[2]`, set by non-auto `os` lines and `o<n>`).
- [ ] **Step 3:** Flash both, re-pair nothing; check logs show the right OS for Linux and Mac, Mac gets the Cmd swap.

### Task 4: Relative pointer by default, keyboard/mouse pair themselves

**Files:** `firmware/esp32-revd/main/km_glue.c`, `firmware/esp32-bt/main/bt_hid.c`

- [ ] **Step 1:** `cfg_default()`: `rel_ptr[i] = 1`, `pc2_side = 0`.
- [ ] **Step 2:** `bt_hid_init`: if `devices_count() == 0`, start the pairing scan after init and every 60 s while still 0 (a FreeRTOS timer calling `bt_hid_request_pair()`).
- [ ] **Step 3:** Flash; test a fresh config with console `X` (factory reset of the glue config: new command) — pointer reaches all screens on Linux and Mac, feel check by the user, side learned on first push.
