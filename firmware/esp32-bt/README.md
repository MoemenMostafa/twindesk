# ESP32 Bluetooth firmware (Edge KM Switch)

ESP32-WROOM-32E acting as a Bluetooth HID **host** for keyboards and mice, Classic and BLE.
It parses their reports with the shared `../common/hid_parser.c` and sends normalized events to
RP2040-A over the `../common/km_proto` UART link (921600 8N1). RP2040-A does all switching.

ESP-IDF **v5.2 or newer**, target `esp32` (or `esp32c3` for the BLE-only breadboard build).

## Layout

| File | Role |
|------|------|
| `main/main.c` | NVS init, start-up order, link command dispatch |
| `main/link.c` | UART driver, framing (`km_encode`), RX task with `km_decoder`, TX mutex |
| `main/bt_gap.c` | Controller + Bluedroid (BTDM), Just Works security, pairing scan, bond removal |
| `main/bt_hid.c` | `esp_hidh` events, report parsing, LEDs, pair/forget/reconnect worker task |
| `main/devices.c` | Up to 8 paired devices in NVS; slot n is source `KM_SRC_BT(n)` |

## Build and flash

Custom PCB (default; link on UART0 GPIO1/GPIO3, console and all logs off):

```sh
idf.py set-target esp32     # once
idf.py build
```

On the PCB, RP2040-A flashes the ESP32 through its ROM bootloader on the same UART. For a manual
flash, a USB-UART adapter on TX/RX/GND with EN and GPIO0 handled works: `idf.py -p PORT flash`.
The ROM still prints its boot banner on UART0; the RP2040 decoder resyncs on the next 0xA5. Pulling
GPIO15 (MTDO) low at reset silences that banner if it ever matters.

### Breadboard (ESP32 DevKitC)

Link on UART2 (TX GPIO17, RX GPIO16); console and logs stay on the DevKit's USB port.
Use a separate build directory and sdkconfig so the two configurations don't mix:

```sh
idf.py -B build-bb -D SDKCONFIG=sdkconfig.breadboard \
       -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.breadboard" build
idf.py -B build-bb -D SDKCONFIG=sdkconfig.breadboard -p /dev/ttyUSB0 flash monitor
```

Selecting "ESP32 DevKitC breadboard" under *Edge KM switch (ESP32) → Target hardware* in
`idf.py menuconfig` also works, but then set *Component config → ESP System Settings → Channel for
console output* back to UART0 and raise the log levels yourself; the overlay file does that for you.
sdkconfig.defaults only apply to options not already in an existing `sdkconfig`, so delete the
sdkconfig (or use a new one as above) when switching.

Wiring:

| DevKitC | Pico (RP2040-A) |
|---------|-----------------|
| GPIO17 (UART2 TX) | GP1 (UART0 RX) |
| GPIO16 (UART2 RX) | GP0 (UART0 TX) |
| GND | GND |

Power the DevKitC from its own USB cable (do not join the 5 V / 3V3 rails). Both sides are 3.3 V logic.

### Breadboard (Waveshare ESP32-C3-Zero, BLE only)

The ESP32-C3 has no Bluetooth Classic radio: this build pairs BLE keyboards and mice only. The link
is on UART0 (TX GPIO21, RX GPIO20) and the console and logs move to the C3's native USB port.
`sdkconfig.defaults.esp32c3` is applied automatically for the esp32c3 target:

```sh
idf.py -B build-c3 -D SDKCONFIG=sdkconfig.c3 set-target esp32c3
idf.py -B build-c3 -D SDKCONFIG=sdkconfig.c3 build
idf.py -B build-c3 -D SDKCONFIG=sdkconfig.c3 -p /dev/ttyACM0 flash monitor
```

Hold the C3's BOOT button (GPIO9) while plugging it in if flashing doesn't start.

| ESP32-C3-Zero | RP2040-A |
|---------|-----------------|
| GPIO21 (UART0 TX) | GP1 (UART0 RX) |
| GPIO20 (UART0 RX) | GP0 (UART0 TX) |
| GND | GND |

## Behaviour

- **Boot**: sends `KM_T_BT_STATUS {IDLE, 0}`, pages every stored Classic device once, then tries every
  stored BLE device and retries disconnected BLE devices every 5 s (`CONFIG_KM_BLE_RETRY_MS`). The
  ESP32 stays connectable but not discoverable, so bonded Classic keyboards can reconnect themselves
  on a key press.
- **`KM_T_CMD_PAIR`**: `{PAIRING,n}`, then ~10 s of scanning (half Classic inquiry for Class-of-Device
  major *Peripheral*, half BLE active scan for HID service 0x1812 or HID appearance). The strongest
  candidate not already connected is opened. Then `{PAIRED,n}` or `{PAIR_FAIL,n}`, then `{IDLE,n}`.
  Pairing is only ever started by this command.
- **Security**: Just Works on both transports (IO capability none), bonding on, BLE Secure
  Connections. Classic legacy PIN requests are answered with `0000`; a keyboard that wants the user
  to type a host-generated PIN will need `0000` + Enter typed on it.
- **`KM_T_CMD_FORGET`**: disconnects everything (each sends `KM_T_SRC_GONE`), removes all Classic and
  BLE bonds and clears the device list.
- **`KM_T_LEDS`**: Num/Caps/Scroll written to every connected keyboard that has a keyboard OUTPUT
  report (`esp_hidh_dev_output_set`); also sent to a keyboard when it connects.
- **Reports**: one layout per report map; maps the parser can't use fall back to the boot keyboard
  or boot mouse layout according to the report's usage. `KM_T_KBD` and `KM_T_CONSUMER` are sent on
  change, `KM_T_MOUSE` on every report, `KM_T_SRC_GONE` on disconnect.
- `KM_T_BT_STATUS {IDLE,count}` is sent whenever the connected count changes (held back while a pairing
  is running; the final `IDLE` carries the count).
- Up to 8 devices; pairing a 9th fails with `PAIR_FAIL` (forget all to start over).

## Not verified on hardware

Compiles without warnings on ESP-IDF v5.5.6 for `esp32` and `esp32c3`, but has not run on hardware.
Lines marked `// VERIFY:` name the API behaviour to check on the first run. Kconfig names in sdkconfig.defaults
that are worth checking against your IDF version: `CONFIG_BT_HID_ENABLED`/`CONFIG_BT_HID_HOST_ENABLED`,
`CONFIG_BT_BLE_42_FEATURES_SUPPORTED`, `CONFIG_BT_BLE_ESTAB_LINK_CONN_TOUT`, `CONFIG_BT_ACL_CONNECTIONS`.
Unknown names in sdkconfig.defaults only produce a warning.
