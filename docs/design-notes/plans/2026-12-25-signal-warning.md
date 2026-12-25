# Weak-signal Warning Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The Linux and Mac helpers show the mouse's and keyboard's signal and warn once when a weak one makes the mouse late.

**Architecture:** The ESP32 samples and summarises, the C3 puts the summary in the setup characteristic's value, the helpers read it once a minute and decide.

**Tech Stack:** ESP-IDF 5.5 (Bluedroid), C11 host tests, Python 3 + Gio, Swift + CoreBluetooth.

**Spec:** docs/design-notes/specs/2026-12-25-signal-warning-design.md

> **Changed while building (2026-12-25):** the reading goes out as a notification on the clipboard
> characteristic, not as an answer to a read (see the spec, Approaches). Where a step below says value,
> `sig_value`, `Switch.read` or `readSignal`, read: the 5-byte packet, `sig_packet`, `parse_signal(packet)`.

## Global Constraints

- The HID report map and the GATT table do not change.
- The value is at most 22 bytes: `PC <n>[ m<dB>[,<per mille>]][ k<dB>]`, dB from -128 to 0.
- Weak: median of the last 5 readings <= -8. Late: over 40 per mille. Late report: gap >= 24 ms.
- Share left out under 100 reports in the minute, and for the PC that isn't active.
- Notification at most once in 24 h. Text: "Your mouse's signal is weak. Try moving the switch closer to it."
- Nothing hardcodes a PC, OS or screen. App-only flashing (0x10000), only with the owner's OK.
- No release before the limits are checked on the PCB.

## Review Focus

- Old firmware (`PC 1`) or junk after it: no lines, no warning, no error. (Task 3)
- The device sleeps or changes mid-minute: its samples are dropped, never mixed with the next one's. (Task 1)
- The switch disconnects or the active PC changes: the 5-in-a-row count starts again. (Task 3)
- The helper restarts: it must not notify again within 24 h. (Task 3)
- A slow or refused Bluetooth read: the menu and the clipboard keep working. (Tasks 3, 4)

---

### Task 1: Summary and value format (pure C)

**Files:** Create `firmware/common/signal_stat.{c,h}`, `firmware/tests/test_signal.c`; modify `firmware/tests/Makefile`.

**Interfaces, produces:**
- `#define SIG_NONE 127`, `#define SIG_NO_SHARE 0xFFFF`
- `typedef struct { int8_t mouse_db; uint16_t late_pm; int8_t kbd_db; uint8_t active; } sig_sum_t;`
- `void sig_reset(sig_stat_t *s);` `void sig_sample(sig_stat_t *s, bool kbd, uint8_t slot, int db);`
- `void sig_gap(sig_stat_t *s, uint32_t gap_ms);` `sig_sum_t sig_minute(sig_stat_t *s, uint8_t active);` (summarises, then starts the next minute)
- `int sig_value(char *out, size_t n, int pc, const sig_sum_t *s);` (length written)
- `int sig_from_ble(int rssi_dbm);` (`rssi + 60`, at most 0)

- [ ] **Step 1:** Tests: samples -14,-6,-9,-9,-13,-11 give -10 (mean of the middle two, rounded toward 0); 100 gaps with 5 >= 24 give 50; 99 gaps give SIG_NO_SHARE; a sample from another slot drops the earlier ones; no samples give SIG_NONE; positive dB counts as 0; `sig_from_ble(-72)` = -12, `(-40)` = 0; values `PC 1 m-9,52 k-5`, `PC 2 m-9 k-5` (active is PC 1), `PC 1 k-5`, `PC 1`; `PC 2 m-128,1000 k-128` is 21 bytes.
- [ ] **Step 2:** `make -C firmware/tests test_signal` fails: `signal_stat.h` missing.
- [ ] **Step 3:** Implement, add `test_signal` to `run`.
- [ ] **Step 4:** `make -C firmware/tests run`: every test passes.
- [ ] **Step 5:** Commit.

### Task 2: Firmware on both chips

**Files:** Modify `firmware/common/km_proto.h`, `firmware/esp32-bt/main/bt_gap.{c,h}`, `firmware/esp32-revd/main/{km_glue.c,main.c,pclink.c,hogp.c,hogp.h,CMakeLists.txt}`, `firmware/c3-revd/main/{main.c,CMakeLists.txt}`.

**Interfaces:** Consumes Task 1. Produces frame `KM_T_SIGNAL = 0x14` (ESP32 -> C3: mouse_db, late_pm16, kbd_db, active; 5 bytes) and `void hogp_signal(const sig_sum_t *s)`.

- [ ] **Step 1:** Test in `test_main.c`: a KM_T_SIGNAL frame survives encode and decode. Fails, then add the type.
- [ ] **Step 2:** `bt_gap`: `void bt_gap_read_signal(const uint8_t bda[6], uint8_t transport)` calls `esp_bt_gap_read_rssi_delta` or `esp_ble_gap_read_rssi`; weak hook `void bt_gap_signal_hook(const uint8_t bda[6], int db)` from both result events, only for status OK (BLE through `sig_from_ble`).
- [ ] **Step 3:** ESP32: every 10 s read the mouse and keyboard that last sent input; every 60 s send the frame. `sig_gap` goes where `s_gap[b]++` is now. A device that closed is not read.
- [ ] **Step 4:** C3: keep the last summary; clear it after 150 s without a new one. The setup read answers with `sig_value` for a PC's own link, and `setup` as today for the setup page.
- [ ] **Step 5:** Console `s` on the ESP32 prints the last summary.
- [ ] **Step 6:** Both chips build with `idf.py build`; the C3's GATT tables are unchanged in the diff; host tests pass. Commit.

### Task 3: Linux helper

**Files:** Create `helper/signal-cases.txt`; modify `helper/linux/twindesk_helper.py`, `helper/linux/test_twindesk_helper.py`.

**Interfaces, produces:** `parse_signal(value) -> (mouse_db|None, late_pm|None, kbd_db|None)`; `class SignalWatch(last_notified=0)` with `feed(value, now) -> bool` (True: notify now), `reset()`, `mouse_line()`, `kbd_line()` (text or None); `Switch.read(char_path, callback)`.

Case file: `name | readings joined by ; | expected mouse line | expected keyboard line | notify after reading n (0 = never)`.

- [ ] **Step 1:** Cases: old firmware `PC 1`; junk `PC 1 mx,9`; good; five of `m-9,52` notify after 5; weak but not late never; late but not weak never; a reading without the share restarts the count; exactly -8 is weak, -7 is good; 40 is not late, 41 is; keyboard weak shows its line and never notifies. Unit tests: no second notification at 23 h 59 min, one at 24 h; `last_notified` in helper.conf (`signal_warned=<unix time>`) survives a restart; `reset()` hides both lines.
- [ ] **Step 2:** `python3 -I -m unittest discover -s helper/linux` fails on the missing names.
- [ ] **Step 3:** Implement. The read is an asynchronous D-Bus `ReadValue`, once a minute; an error counts as no reading. The notification goes to `org.freedesktop.Notifications`; none running: log it only. New menu ids 12 and 13 below the status line.
- [ ] **Step 4:** The tests pass. Commit.

### Task 4: Mac helper

**Files:** Create `helper/mac/Sources/Signal.swift`, `helper/mac/Tests/SignalTests.swift`; modify `helper/mac/Sources/{SwitchLink.swift,App.swift}`, `helper/mac/test.sh` (build.sh takes every file in Sources).

**Interfaces, produces:** `parseSignal(_:)` and `final class SignalWatch` as in Task 3; `SwitchLink.readSignal()`, `var onSignal: ((String) -> Void)?`.

- [ ] **Step 1:** `SignalTests.swift` runs `../signal-cases.txt` and the 24-hour tests.
- [ ] **Step 2:** Implement. `didUpdateValueFor` takes the setup characteristic too; the clipboard path stays as it is. `UNUserNotificationCenter` asks for permission only when the first warning is due; refused: menu line only.
- [ ] **Step 3:** No Swift compiler on the bench PC: the tests run on GitHub's Mac runner, after a branch push the owner OKs. Commit.

### Task 5: Documents and bench

**Files:** Modify `docs/guide/user-guide.md`; bench result into the spec.

- [ ] **Step 1:** User guide: the two menu lines, the warning, and where to put the switch.
- [ ] **Step 2 (owner's OK to flash):** both chips app-only; PC 1 and the Mac reconnect without pairing again, the clipboard still works both ways, both helpers show the lines, an old helper still works.
- [ ] **Step 3 (when the PCB is here):** breadboard and PCB in the same spots, near, far and behind the laptop, each place twice. Set the limits from that, then propose a release.
