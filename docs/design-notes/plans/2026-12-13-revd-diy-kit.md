# Rev D DIY Kit Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Everything needed to sell the rev D DIY kit: a verified carrier board (Gerbers, not ordered), a printable case, status LEDs and a one-cable console on the firmware, a kit packing list, first-flash files, a build guide and a firmware license check.

**Architecture:** A 2-layer through-hole carrier holds an ESP32-DevKitC V4 and an ESP32-C3-Zero on female headers. Besides the tested km_proto link (UART2 ↔ C3 UART0), four wires join the C3 to the ESP32's EN, GPIO0 and UART0 (GPIO1/GPIO3). The C3 bridges its USB console to the ESP32's UART0. That gives the buyer the ESP32 console on the one USB-C, and the same wires are the ROM-loader recovery path. Board and case follow the rev C flows (`schematic/revc`, `hardware/shell/build_shell_revc.mjs`).

**Tech Stack:** ESP-IDF v5.5.6 (patched, see `firmware/patches`), C host tests (`firmware/tests`, cc + ASan), EasyEDA Pro through the easyeda MCP (`eda.*` scripts), Node + manifold-3d, esptool `merge_bin`, ESP Web Tools manifest.

**Spec:** `docs/design-notes/specs/2026-12-13-revd-diy-kit-design.md`

## Global Constraints

- Work in a git worktree of branch `claude/rev-d`: `git -C ~/Workspace/edge-km-switch worktree add ~/Workspace/edge-km-switch-revd claude/rev-d`. The main checkout is on `rev-c`, with untracked rev D copies. Don't touch it. Copy the spec and this plan into the worktree first.
- **No commits until the owner says so.** Each task ends with a checkpoint that lists its files.
- Never use bare `git stash`. Never script pairing or bond removal with bluetoothctl.
- Build env: `export IDF_PYTHON_ENV_PATH=$HOME/.espressif/python_env/idf5.5_py3.12_env && . ~/esp/esp-idf/export.sh`.
- The buyer solders through-hole only. The kit ships every part except the two dev boards.
- Firmware behaviour is unchanged apart from the LEDs and the console bridge. The tested link stays: ESP32 GPIO14 TX → C3 GPIO20, ESP32 GPIO27 RX ← C3 GPIO21, 921600 baud.
- Pin map, locked here:

| Signal | ESP32 DevKitC | C3-Zero |
|---|---|---|
| Recovery reset | EN | GPIO3, open-drain |
| Recovery boot / button | GPIO0 (button to GND) | GPIO4, open-drain |
| Console + ROM loader | GPIO3 (U0RXD) ← ~1 kΩ ← | GPIO5 (UART1 TX) |
| Console + ROM loader | GPIO1 (U0TXD) → ~1 kΩ → | GPIO6 (UART1 RX) |
| LED PC 1 / PC 2 | GPIO25 / GPIO26 | — |

- Antennas: the DevKit's WROOM antenna end and the C3-Zero's antenna end sit over no carrier copper, pointing away from each other.
- Nothing is ordered or published. The firmware becomes GPL-3.0 (owner's decision); the board and case files stay private.

## Review Focus

1. **The DevKit's own micro-USB plugged in while the C3 drives GPIO3:** the CP2102 and the C3 fight over U0RXD. Expect a garbled console, but nothing gets hot and both consoles recover after unplugging. Task 1 measures this.
2. **The DevKit unpowered over micro-USB:** the C3's TX through 1 kΩ must not back-power the CP2102 enough to load the line. The console must work with only the USB-C plugged in (Task 1).
3. **Buyer types `~boot` mid-line, or the text `~boot` appears in ESP32 output:** only a `~` at the start of a line typed on the USB side triggers it; ESP32 output is never parsed (Task 3 test).
4. **The ESP32 restarts while pairing or with no PC connected:** the LEDs must not stay lit from the old state. Both are off until a fresh `KM_T_PC_STATUS` arrives (Task 2 test).
5. **Header and part heights from the packing list differ from the case:** the C3's USB-C must meet the notch to ±0.3 mm. The case numbers come from the packing list's datasheet heights, not guesses (Task 6 check).

---

### Task 1: Bench proof of the four extra wires (gate for the board)

**Files:**
- Create: `firmware/c3-revd/main/esp_bridge.c`, `firmware/c3-revd/main/esp_bridge.h` (first version: plain byte bridge, no escapes)
- Modify: `firmware/c3-revd/main/CMakeLists.txt`, `firmware/c3-revd/main/main.c` (start the bridge)
- Create: `docs/revd-diy/bench-wires.md` (results)

**Interfaces:**
- Produces: `void esp_bridge_start(void);` UART1 at 115200 on TX GPIO5 / RX GPIO6. Copies USB-Serial-JTAG input → UART1 and UART1 → stdout. GPIO3/GPIO4 are configured open-drain and released (high-Z).

- [ ] **Step 1:** Implement `esp_bridge_start` with the `usb_serial_jtag` driver for the USB side and `uart_driver_install(UART_NUM_1, …)`, one task per direction. The C3's own `printf` output stays on USB as today.
- [ ] **Step 2:** Build: `idf.py -C firmware/c3-revd build`. Expected: no warnings.
- [ ] **Step 3 (🔒 owner):** wire the DevKit and C3 on the breadboard per the pin map, with 1 kΩ in both UART0 lines. Flash the C3, unplug the DevKit's micro-USB and power everything from the C3's USB-C.
- [ ] **Step 4:** On `/dev/ttyACM0`, type `s` and Enter. Expected: the ESP32 status block appears, and the C3's own log lines still appear.
- [ ] **Step 5:** Pull C3 GPIO4 low, pulse GPIO3 low for 100 ms, then run `esptool.py --port /dev/ttyACM0 --baud 115200 --before no_reset --after no_reset chip_id`. Do this with a temporary console command in this task, removed in Task 3. Expected: esptool reports ESP32 and its MAC.
- [ ] **Step 6:** Plug in the DevKit's micro-USB as well and repeat Step 4. Record what happens (Review Focus 1) and feel the CP2102 for heat after 1 min.
- [ ] **Step 7:** Write `bench-wires.md`: the results, the resistor value kept (1 kΩ, or the value that worked), and the power decision from the DevKitC V4 and C3-Zero schematics. The power decision is either a Schottky diode C3 5V → DevKit 5V, with the 3.3 V regulator checked to hold at 4.3 V in, or a direct link plus "never plug both" in the guide. **If Step 4 or Step 5 fails, stop and report: the board's wiring depends on it.**
- [ ] **Checkpoint:** files above.

### Task 2: Status LEDs on the ESP32

**Files:**
- Create: `firmware/esp32-revd/main/status_led.c`, `firmware/esp32-revd/main/status_led.h`, `firmware/tests/test_led.c`
- Modify: `firmware/tests/Makefile` (target `test_led`, in `run` and `clean`), `firmware/esp32-revd/main/Kconfig.projbuild`, `firmware/esp32-revd/main/CMakeLists.txt`, `firmware/esp32-revd/main/main.c` (start the LED task), `firmware/esp32-bt/main/bt_hid.c`, `firmware/esp32-bt/main/bt_hid.h`

**Interfaces:**
- Produces: `uint8_t status_led_bits(int active, uint8_t ready_bits, bool pairing, bool status_seen, uint32_t now_ms);` bit0 = PC 1 LED, bit1 = PC 2 LED. Pure, host-tested.
- Produces: `void status_led_start(void);` a 50 ms task that drives `CONFIG_KM_LED_PC1_GPIO` (default 25) and `CONFIG_KM_LED_PC2_GPIO` (default 26) when `CONFIG_KM_STATUS_LEDS` (bool, default y) is set.
- Produces: `bool bt_hid_is_pairing(void);` true from `send_status_now(KM_BT_PAIRING)` until the next status that isn't `KM_BT_PAIRING`.
- Consumes: `hogp_ready(int host)` and `km_core_active()`. `status_seen` is false until pclink has received a first `KM_T_PC_STATUS`; add `bool pclink_status_seen(void);` in `pclink.c`, declared in `hogp.h`.

- [ ] **Step 1: Write the failing tests** in `test_led.c`:

```c
// active PC lit only when it is ready
CHECK(status_led_bits(0, 0x3, false, true, 0) == 0x1);
CHECK(status_led_bits(1, 0x3, false, true, 0) == 0x2);
CHECK(status_led_bits(1, 0x1, false, true, 0) == 0x0);     // PC 2 active but not connected
// pairing: both blink together at 2 Hz (on 0..249 ms, off 250..499 ms)
CHECK(status_led_bits(0, 0x3, true, true, 100) == 0x3);
CHECK(status_led_bits(0, 0x3, true, true, 300) == 0x0);
// before the first status from the C3: off (Review Focus 4)
CHECK(status_led_bits(0, 0x3, false, false, 0) == 0x0);
CHECK(status_led_bits(0, 0x0, true, false, 100) == 0x3);   // pairing shows even without a PC
```

- [ ] **Step 2:** Run `make -C firmware/tests test_led && ./firmware/tests/test_led`. Expected: FAIL (no `status_led_bits`).
- [ ] **Step 3:** Implement `status_led_bits`, then the task, the Kconfig entries, `bt_hid_is_pairing` and `pclink_status_seen`.
- [ ] **Step 4:** Run `make -C firmware/tests run`. Expected: all pass (km, curves, track, led).
- [ ] **Step 5:** Build both: `idf.py -C firmware/esp32-revd build`, and the one-chip check `idf.py -C firmware/esp32-revd -B build-onechip -D SDKCONFIG=sdkconfig.onechip build`. Expected: no warnings.
- [ ] **Step 6 (🔒 owner, bench):** add 2 LEDs with 330 Ω resistors on GPIO25/26. Check: the active PC is lit, switching moves the light, holding the button 2 s blinks both, and unplugging a PC turns its LED off.
- [ ] **Checkpoint:** files above.

### Task 3: Console bridge escapes on the C3

**Files:**
- Create: `firmware/c3-revd/main/bridge_esc.c`, `firmware/c3-revd/main/bridge_esc.h`, `firmware/tests/test_bridge.c`
- Modify: `firmware/c3-revd/main/esp_bridge.c` (feed USB input through the parser; remove Task 1's temporary command), `firmware/c3-revd/main/CMakeLists.txt`, `firmware/tests/Makefile` (target `test_bridge`)

**Interfaces:**
- Produces: `typedef enum { BR_PASS, BR_HOLD, BR_BOOT, BR_RUN } br_action_t;`, `typedef struct { … } br_state_t;`, `void br_init(br_state_t *s);`, and `br_action_t br_feed(br_state_t *s, uint8_t c, uint8_t *out, int *n_out);`. It writes the bytes to pass on into `out` (at most 8) and their count into `n_out`.
- Escapes, valid only at the start of a line typed on the USB side: `~boot` + Enter holds GPIO4 low, pulses GPIO3 low for 100 ms and keeps GPIO4 low until `~run`. `~run` + Enter releases GPIO4 and pulses GPIO3 (normal restart). Any other line starting with `~` passes through unchanged, `~` included.

- [ ] **Step 1: Write the failing tests** in `test_bridge.c`: feeding `"s\n"` passes `s\n`. `"~boot\n"` returns `BR_BOOT` once and passes nothing. `"~run\r"` returns `BR_RUN`. `"x~boot\n"` passes all 7 bytes (mid-line, Review Focus 3). `"~bo"` followed by `"x\n"` passes `~box\n`. `"~boot\n"` split across two calls still returns `BR_BOOT`.
- [ ] **Step 2:** Run `make -C firmware/tests test_bridge && ./firmware/tests/test_bridge`. Expected: FAIL.
- [ ] **Step 3:** Implement `br_feed`, and wire it into `esp_bridge.c` (USB → UART direction only; ESP32 output is never parsed).
- [ ] **Step 4:** Run `make -C firmware/tests run`. Expected: all pass. Build `firmware/c3-revd`: no warnings.
- [ ] **Step 5 (🔒 owner, bench):** `~boot`, then `esptool.py --port /dev/ttyACM0 --baud 115200 --before no_reset --after no_reset flash_id`, then `~run`. Expected: esptool succeeds and the ESP32 then boots normally and the PCs reconnect.
- [ ] **Checkpoint:** files above.

### Task 4: Carrier netlist and schematic

**Files:**
- Create: `schematic/revd-diy/netlist.js`, `schematic/revd-diy/layout.js`, `schematic/revd-diy/gen.js`, `schematic/revd-diy/build.tmpl.js`, `schematic/revd-diy/expected.json`, `schematic/revd-diy/verify.gen.js` (all copied in shape from `schematic/revc`)
- Create: `hardware/easyeda-revd-diy/` (EasyEDA Pro project "Twindesk D-DIY")

**Interfaces:**
- Produces: `module.exports = { parts, LCSC }` from `netlist.js`, same shape as rev C (`{ ref, lcsc, page, nets }`). Refs as in the spec: A1 DevKit headers (J1, J2), A2 C3-Zero headers (J3, J4), SW1, D1/D2 LEDs, R1/R2 LED resistors, R3/R4 UART0 series resistors, D3 only if Task 1 chose the diode.
- Net names: `+5V`, `+5V_DK` (only with D3), `GND`, `LINK_E2C` (GPIO14→GPIO20), `LINK_C2E` (GPIO21→GPIO27), `ESP_EN`, `ESP_IO0`, `U0RX_C`/`U0RX_E` (each side of R3), `U0TX_E`/`U0TX_C` (each side of R4), `LED_PC1`, `LED_PC2`, `LED1_A`, `LED2_A`.

- [ ] **Step 1:** Look up and record in the `LCSC` map the through-hole parts: female header rows sized to DevKitC V4 and C3-Zero pin counts, a 6 × 6 mm THT tactile switch with an actuator height noted, 3 mm LEDs (green PC 1, blue PC 2 as rev C), and 1/4 W axial resistors (330 Ω ×2, 1 kΩ ×2). Choose parts in stock at LCSC, and write each one's datasheet height in a comment.
- [ ] **Step 2:** Header pitch and row spacing come from Espressif's DevKitC V4 dimension drawing and Waveshare's C3-Zero drawing. 🔒 The owner confirms both with calipers on their boards. Write the numbers at the top of `netlist.js`.
- [ ] **Step 3:** Write `netlist.js` per the pin map and `expected.json` from it (as rev C's `gen.js` does).
- [ ] **Step 4:** `node schematic/revd-diy/gen.js`. Expected: `ok <n> missing layout: []`.
- [ ] **Step 5:** Build the schematic in EasyEDA via the MCP (`build.gen.js`), then run `verify.gen.js`. Expected: `mismatches: []`.
- [ ] **Checkpoint:** files above.

### Task 5: Carrier PCB, routed, with fabrication files

**Files:**
- Modify: `hardware/easyeda-revd-diy/` (PCB)
- Create: `schematic/revd-diy/place.pcb.js`, `hardware/jlcpcb-revd-diy/Gerber_Twindesk_RevD_DIY.zip`, `hardware/jlcpcb-revd-diy/ORDER_NOTES.md`, `docs/revd-diy/pcb.png`, `docs/revd-diy/board.json`

**Interfaces:**
- Produces: `docs/revd-diy/board.json` with `{ w, d, holes: [[x,y]...], usbc: { x, y, z_center, overhang }, button: { x, y, top_z }, leds: [[x,y,top_z],[x,y,top_z]], c3_boot: { x, y, z } }`, in mm, board origin at its bottom-left corner, z from the board's top face. Task 6 builds the case from this file alone.

- [ ] **Step 1:** Outline about 80 × 40 mm (sized around the boards), 4 M2.5 holes, C3-Zero at an edge with its USB-C 1.5 mm past the edge as on rev C. Antenna ends over a board cut-out or past the edge, pointing away from each other. Silkscreen: values, outlines, "PC 1", "PC 2", button, "Twindesk rev D DIY".
- [ ] **Step 2:** Route on 2 layers, GND pour both sides with no pour under the antenna ends.
- [ ] **Step 3:** DRC. Expected: 0 errors.
- [ ] **Step 4:** Export Gerbers (bare PCB, no assembly) and write `ORDER_NOTES.md` with JLCPCB settings, quantity left blank, "not ordered". Render `pcb.png`. Write `board.json` from the placed coordinates.
- [ ] **Checkpoint:** files above.

### Task 6: Printed case

**Files:**
- Create: `hardware/shell/build_shell_revd_diy.mjs`, `hardware/shell/Twindesk_RevD_DIY_base.stl`, `hardware/shell/Twindesk_RevD_DIY_cover.stl`, `hardware/shell/Twindesk_RevD_DIY_button.stl`, `docs/revd-diy/shell.json` (keys `note`, `base`, `cover` as `docs/revc/shell.json`), `docs/revd-diy/shell-*.png`
- Modify: `docs/cover-markings/markings.json` (rev D DIY marks: name, PC 1, PC 2, button)

**Interfaces:**
- Consumes: `docs/revd-diy/board.json` (Task 5) and part heights from `schematic/revd-diy/netlist.js` comments (Task 4).

- [ ] **Step 1:** Copy the rev C script's structure, body, split line, snap bead, V-groove and notch-plus-base-tab method. Read every board number from `board.json`. Make the cavity tall enough for the socketed DevKit plus 1 mm. Openings: one notch for the USB-C, 2 LED windows, the button cap guide and a 1.2 mm pinhole over `c3_boot`.
- [ ] **Step 2:** Add a self-check at the end of the script that fails (exit 1) if any mesh is not manifold, or if the USB-C notch centre differs from `usbc.z_center` + board height by more than 0.3 mm (Review Focus 5).
- [ ] **Step 3:** `node hardware/shell/build_shell_revd_diy.mjs`. Expected: 3 STLs written and `self-check ok`.
- [ ] **Step 4:** Render the case and print views to `docs/revd-diy/`, and write `shell.json`.
- [ ] **Step 5 (🔒 owner):** print base, cover and button. Check the fit on the assembled board: the USB-C plugs in fully, the button clicks, the LEDs show through, the cover snaps on and the pinhole reaches BOOT.
- [ ] **Checkpoint:** files above.

### Task 7: Kit packing list

**Files:**
- Create: `schematic/revd-diy/packing.js`, `hardware/revd-diy-kit/PACKING_LIST.md`

**Interfaces:**
- Consumes: `parts`, `LCSC` from `schematic/revd-diy/netlist.js`.

- [ ] **Step 1:** `packing.js` groups the parts by LCSC number and writes `PACKING_LIST.md`. It has one table for 1 kit and one for 10 kits (LCSC number, description, quantity, with 10% spares rounded up for the batch). Then a "buyer buys" section naming the ESP32-DevKitC V4 (38-pin) and the Waveshare ESP32-C3-Zero, and a "printed" section listing the 3 STLs.
- [ ] **Step 2:** `node schematic/revd-diy/packing.js`. Expected: the 1-kit quantities sum to `parts.length` from the netlist (the dev boards aren't netlist parts); the script prints `ok <parts> parts, <lines> lines`.
- [ ] **Checkpoint:** files above.

### Task 8: First-flash files and license check

**Files:**
- Create: `firmware/release.sh`, `firmware/flash/manifest-esp32.json`, `firmware/flash/manifest-c3.json`, `firmware/flash/index.html` (ESP Web Tools page, local only), `firmware/LICENSE` (GPL-3.0 text), `docs/revd-diy/firmware-licenses.md`

- [ ] **Step 1:** `release.sh` builds both firmwares and runs `esptool.py merge_bin` for each (offsets from each build's `flash_args`). It writes `firmware/flash/twindesk-esp32.bin` and `twindesk-c3.bin`, and fills the version (`git describe --always`) into both manifests (`chipFamily` "ESP32" and "ESP32-C3").
- [ ] **Step 2:** `bash firmware/release.sh`. Expected: both merged bins exist, each under 4 MB, and both manifests parse with `python3 -m json.tool`.
- [ ] **Step 3:** `index.html` has two ESP Web Tools install buttons (C3, then ESP32) with one line of instructions each. 🔒 The owner tests flashing one board each from Chrome over its own USB. Nothing gets published.
- [ ] **Step 4:** License check: list every source file under `firmware/` that wasn't written in this project (`grep -rIl "Copyright\|SPDX\|License" firmware/ --include=*.[ch]` plus the ESP-IDF patch), with its license and GPL-3.0 compatibility. Write it to `firmware-licenses.md`. Any incompatible file is flagged for the owner, not removed.
- [ ] **Checkpoint:** files above.

### Task 9: Build guide

**Files:**
- Create: `docs/revd-diy/BUILD_GUIDE.md`

- [ ] **Step 1:** Write sections in this order:
  1. What's in the kit and what to buy (from `PACKING_LIST.md`)
  2. Tools
  3. Soldering order: resistors, LEDs (long leg = +), switch, female headers. Board renders from Task 5
  4. First flash: each board on its own USB through the flasher page, C3 first
  5. Assemble and close the case
  6. Pairing (hold the button 2 s), PCs (pair "Twindesk" from each PC)
  7. The console on the USB-C, and `~boot`/`~run` for recovery
  8. Troubleshooting, with the LED meanings
  9. Safety notes (USB-powered, no battery, indoor use)
- [ ] **Step 2:** Check that every part, pin and command named in the guide matches the netlist, the firmware help text and Task 3's escapes.
- [ ] **Checkpoint:** file above.

### Task 10: Rev D variants on the public design page

The owner asked for this once the kit work is done. The page is public: show the owner the changes before publishing.

**Files:**
- Modify: `docs/twindesk.html` (local copy), then republish the artifact "Twindesk" (`shared_live: "public"`, `artifact_title: "Twindesk"`) with `edit_version`, after reading the live version.

- [ ] **Step 1:** Add a "Rev D" entry to the page's revision switch, with three variants:
  - **DIY kit:** the board render, case renders and the parts list from Tasks 5–7.
  - **Wired:** the planned finished board with the radios left off.
  - **Mix:** fully fitted: 2 USB-C, each PC wired or Bluetooth, and 2 USB-A, wired/dongle or Bluetooth.
  The finished variants are marked "planned", with no renders presented as real.
- [ ] **Step 2:** Read the live artifact, apply the same change with `edit_version`, and check that the page loads in the browser pane with the rev switch working.
- [ ] **Checkpoint:** then a whole-branch review, and the owner decides on commits.
