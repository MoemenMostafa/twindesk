# Rev D firmware outline: one ESP32, Bluetooth to both PCs (DRAFT)

> **Update 2026-12-11: two chips.** On one ESP32 the 4 links (2 PCs + keyboard + mouse) did not hold:
> with both PCs connected the BLE mouse could not rejoin (0x3e), and the Mac could not join while 3
> links were up. The default build (`KM_PCS_VIA_C3=y`) now hands the PC links to an ESP32-C3
> ([`../c3-revd`](../c3-revd)) over UART; this ESP32 keeps the keyboard and mouse and `km_core`.
> Turn the option off to get the single-chip build (`hogp.c` on this ESP32) back. See
> "Two-chip test" at the end.

One ESP32-WROOM-32E does everything:

| Role | Link | Code |
|---|---|---|
| Host for the keyboard and mouse | Classic HID + BLE (central) | `../esp32-bt/main/bt_hid.c`, `devices.c`, `bt_gap.c`, as is |
| Keyboard + mouse to PC 1 and PC 2 | BLE HOGP peripheral, 2 bonded hosts, both connected | **new**: `hogp.c` (own GATT server) |
| Switching, cursor tracking, hotkeys | in-process | `../rp2040-a/src/km_core.c` (no hardware deps), moved to `../common/` |
| Pair / switch buttons, PC 1 / PC 2 LEDs | IO33, IO32, IO25, IO26 | **new**: `ui.c` |

`link.c` (UART to RP2040-A) goes away: `bt_hid.c` hands events straight to `km_core_*`, and
`km_core`'s `send_kbd` / `send_abs` / `send_consumer` callbacks become HOGP notifications to the
active PC's connection.

## Cursor position
A PC never tells a mouse where the cursor is. `km_core` doesn't need it: it tracks the cursor
itself and sends **absolute** pointer reports (as rev A does over USB), so it always knows when the
cursor reaches the edge. The HOGP report map declares an absolute pointer (X/Y 0..32767, like
rev A's USB descriptor). If the PC moves the cursor itself (a trackpad, an app warping it), the
switch's copy drifts until the next move snaps the cursor to its own position.

## Why a new `hogp.c` instead of `esp_hidd`
`esp_hidd` (BLE) tracks one connection and notifies only that one. Rev D needs two hosts
connected at once (switching without reconnect delay), so the HID service is a hand-written GATT
server: HID Service 0x1812 (Report Map, Report In/Out per ID, Protocol Mode, HID Info,
Control Point), Battery 0x180F, Device Info 0x180A, notify per `conn_id`. Bluedroid GATTS keeps
it next to the existing Bluedroid host code; NimBLE only if Bluedroid can't do it (NimBLE has no Classic HID host).

## DevKit test: must pass before any board work
On the ESP32 DevKitC, step by step:

1. ✅ BLE HOGP peripheral with absolute mouse + keyboard (2026-12-11): pairs with macOS and Linux (GNOME).
   Linux shows "Twindesk Keyboard" + "Twindesk Mouse" (ABS X/Y) and the absolute circle/sweep moved
   the cursor. macOS: connected and subscribed, cursor movement not yet confirmed by eye. Windows: not tried.
2. ✅ Both PCs connected at once (Mac + Linux, 15 ms each). Rate test, 1000 reports at 10 ms per PC
   with the other connected: 0 dropped after absolute-report merging (before it: 120 of 1000 dropped
   on one link, "congested"). Merged on the Mac link: 17.
3. ⏳ Add `esp32-bt`'s host: one Classic keyboard + one BLE mouse connected while 1–2 run.
4. ⏳ Measure: report-to-report jitter and end-to-end delay (GPIO toggle on receive/send + a
   PC-side `evtest` / input timestamp log). Target: under 30 ms, no stalls over 100 ms over 10 minutes.
5. ⏳ RAM: Bluedroid dual mode + GATTS + GATTC + HID host must leave > 40 KB free heap.

If 3 or 4 fails (Classic and BLE radio time-sharing), fallback: the ESP32 + ESP32-S3 option, where
the S3 takes over the BLE peripheral role and the hardware changes but the code above is kept.

## Limits of this architecture
- No keyboard in BIOS, boot menus or disk-unlock screens (BLE HID needs the OS's Bluetooth stack).
- Each PC needs Bluetooth LE.
- Bluetooth adds ~8–15 ms per hop compared with USB (BLE connection interval).

## Power
USB-C J1 takes 5 V from either PC or a phone charger; neither PC has to be on. The same port
carries a CH340C for flashing and logs (`idf.py -p /dev/ttyUSB0 flash monitor`, auto-reset via DTR/RTS).

## Notes from the DevKit run
- Pair from the OS's Bluetooth settings. Scripted `bluetoothctl pair` (scan off, then pair) failed
  every time with 0x3e on this laptop, while GNOME pairing worked.
- Opening the serial port resets the DevKit (DTR/RTS). Keep one monitor open.
- `p` lists bonds, `d<n>` forgets one; `f` forgets all.
- macOS may need a click on Connect after its Bluetooth was toggled; after an ESP32 reset both PCs reconnect by themselves.

## Run the DevKit test (steps 1–2)
`main/hogp.c` is the two-host BLE keyboard + mouse; `main/main.c` adds serial test commands.

```bash
. ~/esp/esp-idf/export.sh    # with IDF_PYTHON_ENV_PATH=~/.espressif/python_env/idf5.5_py3.12_env
idf.py -p /dev/ttyUSB0 flash monitor
```

Pair "Twindesk" from each PC's Bluetooth settings, then in the monitor: `1`/`2` pick the PC
(or press BOOT), `t` types, `c` draws a circle, `x` sweeps to the right edge, `q` is a rate
test, `s` shows status. Linux check of the gaps: `sudo libinput debug-events`.

## Two-chip test (ESP32 DevKit + ESP32-C3-Zero), 2026-12-11

| DevKit (left header) | C3-Zero |
|---|---|
| GPIO14 (TX) | GPIO20 (RX) |
| GPIO27 (RX) | GPIO21 (TX) |
| GND | GND |

Power the C3 from its own USB-C while testing (its console and flashing). For standalone use the
DevKit's 5V can feed the C3's 5V, but not with the C3's USB plugged in as well.

Link: `km_proto` frames at 921600 baud. `KM_T_PC_REPORT` (ESP32 → C3) carries a finished report
for one PC; the C3 sends `KM_T_PC_STATUS` (which PCs are ready, on change and every second) and
`KM_T_PC_LEDS`. The serial `s`/`p`/`d<n>`/`f` commands are forwarded; the C3 prints the answer on
its own USB console.

Result: both PCs (Mac, Linux), the Classic keyboard and the BLE mouse connected together, edge
switching both ways, clicks on both PCs. The PC links survive an ESP32 restart.

- macOS takes the pointer position from the absolute report but ignores its buttons. `hogp.c`
  repeats button changes in the relative report; Linux merges both into one input device, so
  this is a no-op there.
- Bluedroid stops advertising when *any* LE link comes up (also a link we open as central) without
  an event. `hogp.c` restarts advertising every 3 s while a PC slot is free.
- The PC that pairs first is PC 1. On the test desk that was the Mac, so `km_glue.c` puts PC 2
  (Linux) on PC 1's left. The C3 build advertises
  "Twindesk PC 1" and "Twindesk PC 2" (BLE 5 advertising sets, one static address each), so the slot
  doesn't depend on pairing order. A PC paired earlier keeps its stored name until re-paired.
- A BLE mouse that is also paired to one of the PCs may refuse the ESP32 (0x3e on every attempt)
  until that pairing is removed.
- Not tested yet: scrolling on the Mac, typing through the switch, Right Ctrl double-tap, Windows.
