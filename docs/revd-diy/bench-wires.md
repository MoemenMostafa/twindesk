# Rev D DIY kit: bench proof of the four extra wires

Status: schematic review done (Step 7 part); bench steps 4-6 pending the owner's batched bench session.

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
**Keep 1 kOhm** in both UART0 lines. The schematics give no reason to change it: the CP2102N side is 0 Ohm to the GPIO pins, so 1 kOhm alone limits contention to about 3 mA, and it is low enough for 115200 baud edges. Final confirmation after the bench steps.

Caveat for the guide: GPIO3 (U0RXD) is driven by both the CP2102N and the C3 when both USB cables are in; the console is garbled until one is unplugged. The guide should tell buyers to use one cable.

## Bench results (pending owner bench session)

Batched with Tasks 2 and 3. Step 3 (owner): wire per the pin map with 1 kOhm in both UART0 lines and the diode link; flash the C3; unplug the DevKit micro-USB; power everything from the C3 USB-C.

### Step 4: console bridge
On `/dev/ttyACM0`, type `s` and Enter. Expected: the ESP32 status block appears and the C3's own log lines still appear.
- Result (pass/fail): pending owner bench session
- Observed output: pending owner bench session

### Step 5: ROM loader over the bridge
If Step 4 or Step 5 fails, stop and report: the board wiring depends on them.
1. Close the serial terminal on `/dev/ttyACM0` (esptool needs the port to itself).
2. Open the terminal again briefly, type `~boot` and Enter at the start of a line. The C3 holds GPIO4 (ESP32 GPIO0) low, pulses GPIO3 (ESP32 EN) low for 100 ms and releases EN (GPIO0 stays held low), so the ESP32 starts in its ROM loader. The C3's own log lines stay off while the ESP32 is in the loader. Close the terminal again.
3. Run:
   `esptool.py --port /dev/ttyACM0 --baud 115200 --before no_reset --after no_reset flash_id`
   Expected: esptool reports the ESP32 and its flash.
4. Because of `--after no_reset` the ESP32 stays in the loader. Open the terminal and type `~run` and Enter to release GPIO0 and reset it into normal run; Step 4's `s` status should work again.
5. Stack check: the C3 logs `br_in stack high-water mark: N bytes free` about 10 s after boot and again after each `~run`. Pass: N >= 512 in both (note the lowest).
- Result (pass/fail): pending owner bench session
- Observed output (chip type, MAC, `~run` recovery ok?): pending owner bench session

### Step 6: DevKit micro-USB also plugged in
Plug in the DevKit's micro-USB as well and repeat Step 4. Record what happens (Review Focus 1) and feel the CP2102 for heat after 1 min.
- Result (pass/fail; garbled console expected, nothing hot, both consoles recover after unplugging): pending owner bench session
- Observed output / temperature: pending owner bench session

### 3V3 rail check (power decision)
With only the C3's USB-C plugged in, measure the DevKit 3V3 pin during BLE activity. Pass: at least 3.20 V.
- Measured V (min during BLE): pending owner bench session
- Pass/fail: pending owner bench session

### Resistor value kept
Default 1 kOhm. Kept value: pending owner bench session
