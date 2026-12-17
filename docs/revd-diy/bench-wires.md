# Rev D DIY kit: bench proof of the four extra wires

Status: Steps 4-5 pass 2026-12-15 (R3 must be 330 Ohm; flashing through the C3 works after the bridge RX-buffer fix). Step 6 pass; 3V3 rail must be re-measured with the diode fitted (the bench link was a plain wire).

## Wiring under test

| Signal | ESP32 DevKitC V4 | C3-Zero |
|---|---|---|
| Recovery reset | EN | GPIO3, open-drain |
| Recovery boot / button | GPIO0 (button to GND) | GPIO4, open-drain |
| Console + ROM loader | GPIO3 (U0RXD) <- ~1 kOhm <- | GPIO5 (UART1 TX) |
| Console + ROM loader | GPIO1 (U0TXD) -> ~1 kOhm -> | GPIO6 (UART1 RX) |
| Power (decision below) | 5V pin (EXT_5V) <- diode <- | 5V pin |
| Ground | GND | GND |

Tested km_proto link stays: ESP32 GPIO14 TX -> C3 GPIO20, ESP32 GPIO27 RX <- C3 GPIO21, 921600 baud.
Firmware: `firmware/c3-revd/main/esp_bridge.{c,h}` (UART1 115200; `~boot` + Enter = ROM loader, `~run` + Enter = run, only at the start of a line typed on the USB side).

## What the schematics say

Sources:
- DevKitC V4: https://dl.espressif.com/dl/schematics/esp32_devkitc_v4_sch.pdf (Rev V4, 2020-02-25)
- C3-Zero schematic: https://files.waveshare.com/wiki/ESP32-C3-Zero/ESP32-C3-Zero-Sch.pdf (dated 2023/10/19); netlist PDF with part values: https://files.waveshare.com/wiki/ESP32-C3-Zero/ESP32-C3-Zero.pdf
- AMS1117 datasheet: https://www.advanced-monolithic.com/pdf/ds1117.pdf
- BAT760 datasheet: https://www.diodes.com/assets/Datasheets/BAT760.pdf
- ME6217 (LCSC listing): https://www.lcsc.com/product-detail/C81592.html

### DevKitC V4
- USB VBUS reaches the 5V header pin through a Schottky diode: J1 VBUS -> D3 (BAT760-7) -> net EXT_5V, which is header J2 pin 19 ("5V"). So the 5V pin is *after* the diode, and D3 blocks current from the pin back into USB VBUS.
- 3.3 V regulator: U2 AMS1117-3.3, VIN = EXT_5V. Dropout is specified only at 0.8 A: 1.1 V typ, 1.3 V max. No figure is given at 300 mA; it is lower than at 0.8 A but the datasheet does not say by how much.
- CP2102N (U1) is powered from VDD33 (VDD and REGIN pins both on VDD33), not from VBUS. Only its VBUS sense pin sees USB VBUS, through a 22.1 k / 47.5 k divider (R25/R26).
- TXD0/RXD0 reach the CP2102N through R17/R18, both 0 Ohm. GPIO1 -> CP2102N RXD, CP2102N TXD -> GPIO3, direct, no series resistance. Auto-reset: DTR/RTS through two SS8050 transistors to EN and GPIO0 (they only pull low). EN has 10 k pull-up (R11) and 0.1 uF (C9). C15 (GPIO0 cap) is marked NC in this revision.

### C3-Zero
- USB-C VBUS ("USB VCC") goes straight to the net "5V", which is header pin 18 (5V). In the schematic there is no diode and no fuse between the connector and the 5V pin. So the 5V pin is VBUS itself, and also an input if fed from outside.
- 3.3 V regulator: the schematic labels it CAT1 (U1); the Waveshare netlist PDF names it ME6217 (3.3 V variant per the VCC3.3 output; I did not find the exact suffix on the Waveshare pages). Its dropout is a few hundred mV at 300 mA per Microne listings (listings conflict: 100 mV vs 180 mV, and the 100 mV figure is for the 5.0 V variant). It is not in the DevKit's power path, so this does not affect the decision.

## Power decision

**Schottky diode from C3 5V (anode) to DevKit 5V pin (cathode). Never a direct link.**

Reasoning:
1. The 5V pin of the DevKit is EXT_5V, after its own D3. Feeding it from the C3 powers the AMS1117, the ESP32 and the CP2102N (via VDD33).
2. Because the C3's 5V pin is raw VBUS, a direct link would put the DevKit's micro-USB VBUS (through D3) onto the C3 5V net and its USB-C VBUS, which means two hosts' 5V rails tied together when both cables are plugged. With the diode the two sources are OR-ed, like the DevKit's own D3, so no path between the two hosts' VBUS.
3. Voltage margin: the diode adds one Schottky drop, the same as the DevKit's own USB path (D3). USB gives 4.75-5.25 V. With about 0.35-0.45 V drop at 300-500 mA, the AMS1117 sees roughly 4.3-4.9 V. The datasheet worst case dropout of 1.3 V (at 0.8 A, so conservative for 300-500 mA) needs 4.6 V in, so at the very bottom of USB tolerance with a high-drop diode it is marginal; typical 5.0 V USB gives about 4.55 V in, fine. This is the same condition the stock board has on its own USB. Pick a diode with low drop at 0.5 A (e.g. 1N5819-class, 1 A, through-hole to match the buyer-solders-through-hole rule; confirm in the Task 4 parts list; BAT760 is only 100 mA-rated SOD-323 data: 350 mV max at 100 mA).
4. **Bench to confirm** (not done yet): during the Step 4 session, measure VDD33 at the DevKit 3V3 pin while the ESP32 runs Wi-Fi/BLE; it must stay at about 3.3 V. If it sags, switch to a lower-drop diode or shorten the wiring.

### Back-power of the CP2102N through the 1 kOhm resistors
With the diode link, VDD33 is live whenever the C3 is powered, so the CP2102N has its supply and is **not** back-powered through the UART resistors. Without a 5V link the DevKit 3V3 would float and the C3's TX would feed the CP2102N/ESP32 clamp diodes (about (3.3 - 0.6) V / 1 kOhm = 2-3 mA), which is exactly why the 5V link is required. With the DevKit's micro-USB also plugged, CP2102N TXD (push-pull) and C3 GPIO5 (push-pull) fight on GPIO3, limited by the series resistor to at most 3.3 mA. Nothing should get hot (Step 6 checks it).

### Resistor value
**Superseded by the bench (2026-12-15): R3 (C3 TX -> ESP32 U0RXD) must be 330 Ohm; R4 stays 1 kOhm.** See "Resistor value" under Bench results. The original reasoning follows.

Original plan: **keep 1 kOhm** in both UART0 lines. The schematics give no reason to change it: the CP2102N side is 0 Ohm to the GPIO pins, so 1 kOhm alone limits contention to about 3 mA, and it is low enough for 115200 baud edges. Final confirmation after the bench steps.

Caveat for the guide: GPIO3 (U0RXD) is driven by both the CP2102N and the C3 when both USB cables are in; the console is garbled until one is unplugged. The guide should tell buyers to use one cable.

## Bench results (owner bench session, 2026-12-15)

Batched with Tasks 2 and 3. Step 3 (owner): wire per the pin map with 1 kOhm in both UART0 lines and the diode link; flash the C3; unplug the DevKit micro-USB; power everything from the C3 USB-C.

### Step 4: console bridge
On `/dev/ttyACM0`, type `s` and Enter. Expected: the ESP32 status block appears and the C3's own log lines still appear.
Bench: AZ-Delivery ESP32 DevKitC (WROOM-32, ESP32-D0WD-V3) + **ESP32-C3 SuperMini** (2 x 8 pins; the kit's C3-Zero was not on hand, same GPIO numbers), on two breadboards so both DevKit header rows have free holes. DevKit powered only through the diode from the C3 USB-C. Command used: `m` (status) instead of `s`.
- Result: **pass with R3 = 330 Ohm; fail with R3 = 1 kOhm** (4 tries, two resistors, re-seated twice: ESP32 output reached the C3, the ESP32 never answered).
- Observed output: full `m` status block (PC 1 / PC 2 lines) through ttyACM0; C3 log lines interleaved as expected.

### Step 5: ROM loader over the bridge
If Step 4 or Step 5 fails, stop and report: the board wiring depends on them.
1. Close the serial terminal on `/dev/ttyACM0` (esptool needs the port to itself).
2. Open the terminal again briefly, type `~boot` and Enter at the start of a line. The C3 holds GPIO4 (ESP32 GPIO0) low, pulses GPIO3 (ESP32 EN) low for 100 ms and releases EN (GPIO0 stays held low), so the ESP32 starts in its ROM loader. The C3's own log lines stay off while the ESP32 is in the loader. Close the terminal again.
3. Run:
   `esptool.py --port /dev/ttyACM0 --baud 115200 --before no_reset --after no_reset flash_id`
   Expected: esptool reports the ESP32 and its flash.
4. Because of `--after no_reset` the ESP32 stays in the loader. Open the terminal and type `~run` and Enter to release GPIO0 and reset it into normal run; Step 4's `s` status should work again.
5. Stack check: the C3 logs `br_in stack high-water mark: N bytes free` about 10 s after boot and again after each `~run`. Pass: N >= 512 in both (note the lowest).
- Result: **pass for the loader and small packets; fail for bulk writes (firmware, not wiring).**
- `~boot`: `rst:0x1 (POWERON_RESET),boot:0x3 (DOWNLOAD_BOOT(UART0/UART1/SDIO_REI_REO_V2))`, `waiting for download` — EN and GPIO0 links work.
- `esptool --no-stub flash_id`: ESP32-D0WD-V3 rev v3.0, MAC c0:49:ef:d0:26:68, flash d8/4016, 4 MB.
- `esptool --no-stub read_flash`: 4 KB and 2 x 64 KB of the app region, all identical (about 2,000 small commands over R3 without an error).
- Stub upload (`flash_id` without `--no-stub`): `Failed to write to target RAM (result was 0107: Checksum error)`. `--no-stub write_flash` of 64 KB to unused 0x300000: `The chip stopped responding`. Cause: the IDF usb_serial_jtag RX ISR (usb_serial_jtag.c, `xRingbufferSendFromISR` result ignored) drops bytes once the 256-byte RX ring is full, and esptool sends 1-16 KB blocks faster than UART1 at 115200 drains them. Fixed in esp_bridge.c (USB RX ring 256 B -> 20 KB, `BR_USB_RX_BUF`; uncommitted on branch claude/mac-helper-14d552, which is what the bench C3 runs) and re-tested 2026-12-15, **pass**: stub upload OK; stub `write_flash` of 64 KB to 0x300000 in 5.9 s, hash verified, read back identical; full-size end-to-end: read the ESP32's 1 MB app region (95.6 s) and wrote it back (54 s, hash verified); after `~run` the ESP32 booted the same app (7207f16-dirty) with pairings and both PCs. esptool must stay at `--baud 115200` (the bridge UART does not follow esptool's baud change).
- `~run`: `boot:0x13 (SPI_FAST_FLASH_BOOT)`, pairings and both PCs back. Minor: the first `~run` right after an esptool session is sometimes ignored; a second one works.
- Stack check: br_in high-water mark 2128-2136 bytes free after each `~run` (pass, >= 512).

### Step 6: DevKit micro-USB also plugged in
Plug in the DevKit's micro-USB as well and repeat Step 4. Record what happens (Review Focus 1) and feel the CP2102 for heat after 1 min.
- Result (2026-12-15, R3 = 330 Ohm): **pass, better than expected — no garbling.** ESP32 output appears clean on both /dev/ttyACM0 (C3) and /dev/ttyUSB0 (DevKit). Input: `m` typed on the C3 side is answered; `m` typed on the DevKit's own USB is **not** (the C3 through 330 Ohm wins RXD over the CP2102N).
- Caveat: the bench DevKit is an AZ-Delivery clone. The pass/fail pair (330 Ohm wins, 1 kOhm loses, CP2102N loses to 330 Ohm even when USB-active) suggests its CP2102N reaches U0RXD through roughly 1-3 kOhm, not Espressif's 0 Ohm (R18). On a genuine Espressif DevKitC V4 the CP2102N may hold RXD harder; check one before telling buyers "any DevKitC V4".
- Temperature: CP2102N cool after 1 min with both cables in (owner, 2026-12-15). Pass.

### 3V3 rail check (power decision)
With only the C3's USB-C plugged in, measure the DevKit 3V3 pin during BLE activity. Pass: at least 3.20 V.
- Measured V: **3.33 V** (owner's multimeter, 2026-12-15, DevKit powered from the C3's 5V; keyboard/mouse/PC links up). No brownout reset seen all day, including a full 1 MB flash through the bridge.
- Pass/fail: **not valid for the PCB yet.** Follow-up measurement the same day: C3 5V = 5.13 V, DevKit 5V = 5.13 V, so the bench 5V link was a plain wire (no diode drop). The 3.33 V was measured without the diode. Repeat with the Schottky fitted (expect DevKit 5V about 0.2-0.45 V below the C3's, and 3V3 >= 3.20 V).
- Worst-case retest with a **1N4007** (silicon, the only power diode on hand; drops more than the PCB's 1N5822): C3 5V 5.09 V, DevKit 5V 4.28 V (0.81 V drop), **DevKit 3V3 2.88 V — fail** (ESP32 minimum 3.0 V). Repeat reading, same setup: DevKit 5V 4.30 V, 3V3 3.00 V (3V3 moves with radio load; still at the minimum, so still a fail). So the AMS1117 needed about 1.4 V of headroom at this load: 3.3 V out needs about 4.7 V in. Estimate for the 1N5822 (about 0.4 V at 250 mA): 5.09 - 0.4 = 4.69 V in, about 3.29 V out — thin, and below 3.2 V on a 4.9 V USB port. Reference (DevKit on its own micro-USB only, C3 unplugged): DevKit 5V 5.09 V, 3V3 3.30 V. So the stock DevKit gets the port's full voltage: this clone has little or no diode between its micro-USB and its 5V pin, and any drop in our 5V path is a real downgrade from stock. It also means that in Step 6 (plain wire, both cables in) the two USB ports' 5V were probably joined directly, not through a DevKit diode; no harm seen (both ~5.1 V, nothing warm), but the guide must not rely on a DevKit diode. **Owner's decision (2026-12-15): D3 becomes an ideal-diode IC**, TI LM66100DCKR (LCSC C2869734, SC-70-6, JLCPCB Extended part, TI status Active; 1.5 A, ~79 mOhm at 5 V so ~25 mV drop at 300 mA, reverse-current blocking, CE to GND). It is the kit's only SMD part, so JLCPCB assembles it (PCBA, one side). To confirm during the PCB regeneration: the datasheet's CE-to-GND ideal-diode connection and any recommended VIN/VOUT capacitors, VIN abs-max vs USB hot-plug, and live stock/price.

### Resistor value
- **R3 (C3 GPIO5 TX -> ESP32 U0RXD): 330 Ohm.** 1 kOhm fails: on the DevKitC the CP2102N TXD sits on U0RXD with 0 Ohm and stays powered from VDD33 even with the micro-USB unplugged, so it holds the line high; from the pass/fail pair its pull is roughly 1-3 kOhm. 330 Ohm passed every test. Contention when both USB cables are in: at most 3.3 V / 330 Ohm = 10 mA (Step 6 to confirm).
- **R4 (ESP32 U0TXD -> C3 GPIO6 RX): 1 kOhm kept**, passed every test.
- PCB follow-up: R3 to C61290 (330 Ohm, as R1/R2) and its silkscreen value "1k" -> "330" in place.pcb.js; regenerate (C3-Zero: no caliper check, owner 2026-12-16; its footprint is Waveshare's drawing, already in place.pcb.js).
