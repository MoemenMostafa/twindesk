# Twindesk firmware

**Rev D (current):** `esp32-revd/` (ESP32-DevKitC V4: keyboard and mouse host, switching) and `c3-revd/`
(ESP32-C3-Zero: Bluetooth LE to both PCs). Build and flash: [`esp32-revd/README.md`](esp32-revd/README.md)
and the [build guide](../docs/guide/build-guide.md). Both use ESP-IDF 5.5.6; the ESP32 build expects
`patches/esp-idf-5.5.6-peer-conn-params-hook.patch` applied to ESP-IDF (it builds without it, but then
cannot adjust the mouse's connection parameters). `release.sh` builds both and writes the flasher images: full first-flash images, and app-only update images (at 0x10000) that keep the pairings.

Revs A–C (USB to the PCs):

| Folder | Chip | Toolchain |
|---|---|---|
| `esp32-bt/` | ESP32-WROOM-32E | ESP-IDF 5.x (see its own README) |
| `rp2040-a/` | RP2040-A (PC 1, USB-A host, switching logic) | Pico SDK 2.x + Pico-PIO-USB |
| `rp2040-b/` | RP2040-B (PC 2) | Pico SDK 2.x |
| `common/` | shared wire protocol (`km_proto`) and HID report parser (`hid_parser`) | plain C11 |
| `rp2040-common/` | USB device descriptors + report queue used by both RP2040s | TinyUSB |
| `tests/` | host tests for protocol, parser and switching logic | `make` (gcc, ASan/UBSan) |

## Build

```bash
export PICO_SDK_PATH=~/pico-sdk
export PICO_PIO_USB_PATH=~/Pico-PIO-USB
cmake -S rp2040-a -B build-a && cmake --build build-a   # -> build-a/twindesk_a.uf2
cmake -S rp2040-b -B build-b && cmake --build build-b   # -> build-b/twindesk_b.uf2
make -C tests                                           # host tests
```

Breadboard with Waveshare RP2040-Zero boards: add `-DKM_BOARD=zero` (sets
`PICO_BOARD=waveshare_rp2040_zero` and the pin map below). Use separate build folders:

```bash
cmake -S rp2040-a -B build-a-zero -DKM_BOARD=zero && cmake --build build-a-zero
cmake -S rp2040-b -B build-b-zero -DKM_BOARD=zero && cmake --build build-b-zero
```

PCB rev B (RP2040-Zero modules on the hand-reflow board): `-DKM_BOARD=revb`. RP2040-A keeps
rev A's buttons (GP2/GP3) and LEDs (GP6/GP7), uses the Zero pin map for the ESP32 (GP0/GP1,
EN/IO0 on GP28/GP29) and the USB-A ports (GP14/15, GP26/27), and has no USB-A power-switch pins.

```bash
cmake -S rp2040-a -B build-a-revb -DKM_BOARD=revb && cmake --build build-a-revb
cmake -S rp2040-b -B build-b-revb -DKM_BOARD=revb && cmake --build build-b-revb
```

PCB rev C (bare RP2040s, side USB-C): `-DKM_BOARD=revc`. Same pins as rev A, but RP2040-A has no
VBUS enable / fault pins (the USB-A ports run from PC 1's USB through a resettable fuse).

```bash
cmake -S rp2040-a -B build-a-revc -DKM_BOARD=revc && cmake --build build-a-revc
cmake -S rp2040-b -B build-b-revc -DKM_BOARD=revc && cmake --build build-b-revc
```

## Pins

| RP2040-A | Use | RP2040-B | Use |
|---|---|---|---|
| GP0 / GP1 | UART0 TX / RX to ESP32 | GP0 / GP1 | UART0 TX / RX to RP2040-A (via isolator) |
| GP2 / GP3 | Pair / switch buttons (to GND) | GP25 | Pico LED (breadboard only) |
| GP4 / GP5 | UART1 TX / RX to RP2040-B | | |
| GP6 / GP7 | PC 1 / PC 2 LEDs | | |
| GP16/17, GP18/19 | USB-A port 1, port 2 (D+/D−) | | |
| GP20 / GP21 | ESP32 EN / IO0 | | |
| GP26 / GP27 | USB-A power enable / fault flag | | |

### RP2040-Zero pins (`KM_BOARD=zero`)

Only pins on the two long sides are used, so the short-edge pads (GP9 to GP13) need no header.

| RP2040-A | Use | RP2040-B | Use |
|---|---|---|---|
| GP0 / GP1 | UART0 TX / RX to ESP32-C3 | GP0 / GP1 | UART0 TX / RX to A |
| GP4 / GP5 | UART1 TX / RX to B | GP16 | on-board RGB LED: blue = PC 2 connected |
| GP14/15, GP26/27 | USB-A port 1, port 2 (D+/D−) | | |
| GP16 | on-board RGB LED: yellow = PC 1, blue = PC 2, both while pairing | | |
| BOOT button | tap: switch PC, hold 2 s: pair, hold 8 s: forget all | | |
| GP2 / GP3, GP28 / GP29 | VBUS enable / fault, ESP EN / IO0: leave unconnected | | |

The LED is bit-banged (PIO belongs to PIO-USB) and the BOOT button is read through the QSPI chip
select, so each briefly turns interrupts off: about 30 µs per LED colour change and a few µs per
button poll (every 20 ms). Check on the first build that USB-A devices don't drop.

## Known unknowns

- All programs compile without warnings (Pico SDK 2.3.1, Pico-PIO-USB 0.7.3, Arm GCC 15.2, ESP-IDF v5.5.6; RP2040 in the `pico`, `zero`, `revb` and `revc` builds, ESP32 for `esp32` and `esp32c3`). None has run on hardware yet. Shared code is tested on the host (`tests/`, 48 checks pass).
- Second USB-A port: `KM_SECOND_ROOT_PORT` adds a second PIO-USB root port. If your TinyUSB version doesn't route it, set it to 0 and use a small hub on port 1 (`CFG_TUH_HUB` is on).
- ESP32: the `// VERIFY:` comments in `esp32-bt/main/*.c` mark esp_hidh details to check on the first build.
- Set your screen sizes in `KM_LAYOUT_DEFAULT` (`rp2040-a/src/km_core.c`).
