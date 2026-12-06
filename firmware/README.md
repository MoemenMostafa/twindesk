# Edge KM Switch firmware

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
cmake -S rp2040-a -B build-a && cmake --build build-a   # -> build-a/edge_km_a.uf2
cmake -S rp2040-b -B build-b && cmake --build build-b   # -> build-b/edge_km_b.uf2
make -C tests                                           # host tests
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

## Known unknowns

- None of the three programs has been compiled yet: the ARM and ESP-IDF toolchains were not installed where this was written. Only the shared code is tested (`tests/`, 48 checks pass).
- Second USB-A port: `KM_SECOND_ROOT_PORT` adds a second PIO-USB root port. If your TinyUSB version doesn't route it, set it to 0 and use a small hub on port 1 (`CFG_TUH_HUB` is on).
- ESP32: the `// VERIFY:` comments in `esp32-bt/main/*.c` mark esp_hidh details to check on the first build.
- Set your screen sizes in `KM_LAYOUT_DEFAULT` (`rp2040-a/src/km_core.c`).
