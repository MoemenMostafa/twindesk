# Twindesk rev D: build guide (solder kit)

> **DRAFT: the first boards are ordered (2026-12-20) but not built yet.** Both dev boards were measured with calipers
> (C3-Zero 2026-12-17, a DevKitC clone 2026-12-18). **R3 is 330 Ω**, and **U1 is an LM66100
> ideal-diode chip (with its capacitor C1) that the board factory solders for you.** Anything marked
> "(to be confirmed)" waits on real boards. Last updated 2026-12-18.

This guide takes you from a bag of parts to a Twindesk with firmware on both chips. Pairing your
keyboard, mouse and PCs comes after that, in the [user guide](user-guide.md).

Bought the no-solder kit? Skip sections 3 to 5 and start at
[section 6](#6-fit-the-two-dev-boards).

## Contents

1. [What you need](#1-what-you-need)
2. [Get to know the board](#2-get-to-know-the-board)
3. [Check the parts](#3-check-the-parts)
4. [Solder the parts](#4-solder-the-parts)
5. [Multimeter checks before you plug in the boards](#5-multimeter-checks-before-you-plug-in-the-boards)
6. [Fit the two dev boards](#6-fit-the-two-dev-boards)
7. [First power-up checks](#7-first-power-up-checks)
8. [Flash both chips](#8-flash-both-chips)
9. [Close the case](#9-close-the-case)
10. [Next: pairing and setup](#10-next-pairing-and-setup)
11. [Troubleshooting](#11-troubleshooting)
12. [Open points (to be confirmed)](#12-open-points-to-be-confirmed)

---

## 1. What you need

### In the kit

| Item | Notes |
| --- | --- |
| Carrier PCB, 85 × 40 mm | 2 layers. U1 (a small 6-pin chip) and C1 (a tiny capacitor) are already soldered on. |
| Bag of 11 through-hole parts | Listed in [section 3](#3-check-the-parts). 72 solder joints in total. |
| Printed case, PETG | Base, cover and button cap. Outside 90 × 45 × 26.9 mm. No screws. |

### You add

| Item | Notes |
| --- | --- |
| **ESP32-DevKitC V4**, 38 pins (Espressif's, or a clone with the same pin order) | Up to 55.1 mm long. Clones differ in width and pin order. See [6.1](#61-check-your-devkitc). |
| Waveshare **ESP32-C3-Zero** | 18 pins. Not the C3 SuperMini: it does not fit. |
| USB-C cable that carries data | For power, the console and flashing. Charge-only cables do not work. |
| Micro-USB data cable | Only if you flash the DevKit in the browser ([8.2](#82-way-a-browser-flasher-boards-off-the-carrier)). |
| A computer | Chrome or Edge for the browser flasher, or Python 3 for the command line. |

### Tools

| Tool | Why |
| --- | --- |
| Temperature-controlled soldering iron, 1–2 mm tip | About 330–350 °C for lead-free solder. |
| Solder wire, 0.5–0.8 mm, with flux core | Lead-free recommended. |
| Flush cutters | To trim leads. |
| Multimeter with continuity (beep), ohms and DC volts | For the checks in sections 5 and 7. |
| Desoldering wick | To fix bridges. |
| Board holder or helping hands, masking tape | To hold parts while you solder. |
| Magnifier or phone camera | To inspect joints. |
| Thin pin, 1 mm or less (straightened paper clip) | For the BOOT pinhole in the cover. |
| Safety glasses, ventilation | Solder spits; flux smoke. |

### Skills

- Through-hole soldering: heat the pad and the lead together, feed solder, get a shiny cone.
- Reading resistor colour bands, or measuring a resistor with a multimeter.
- For the command-line flash only: opening a terminal and running a Python tool.

---

## 2. Get to know the board

Hold the board with the white labels (silkscreen) facing up:

- **Front edge** (towards you): the two LEDs, R1, R2 and the button SW1.
- **Back edge** (away from you): the C3-Zero's USB-C sticks out here, 1.5 mm past the edge.
- **Left edge**: a notch for the DevKit's antenna, labelled ANTENNA.
- **Right side**: the C3-Zero sockets, with a closed slot under its antenna.

![Carrier board, top copper above and bottom copper below](../revd-diy/pcb.png)

*Render from the board design (2026-12-18). The board you get may differ in colour.*

| Ref | Where on the board |
| --- | --- |
| J1 | Front socket row for the DevKit, 19 holes. Pin 1 (square pad) at the antenna-notch end. |
| J2 | Back socket row for the DevKit, 19 holes. Pin 1 (square pad) at the antenna-notch end. |
| J3 | C3-Zero socket row nearer the DevKit, 9 holes. Pin 1 (square pad) at the back edge. |
| J4 | C3-Zero socket row nearer the right edge, 9 holes. Pin 1 (square pad) at the back edge. |
| R1, D1 | Front edge, left. R1 lies along the edge; D1 (green, "PC 1") sits just behind its right end. |
| R2, D2 | Front edge, middle. Same layout; D2 is blue, "PC 2". |
| SW1 | Front edge, right of D2, labelled BUTTON. |
| R3, R4 | Under where the DevKit will sit, left half, near the back row. R3 is the rear one. |
| U1, C1 | Factory-soldered: a small chip and a tiny capacitor next to the DevKit's last front pin (J1 pin 19), under where the DevKit's USB end sits. |

---

## 3. Check the parts

Count the parts before you start. Resistors look alike: check the bands.

| Ref | Part | Value | Marking / colour bands | Polarity | Qty |
| --- | --- | --- | --- | --- | --- |
| R1, R2, R3 | Carbon film resistor, ¼ W, axial | **330 Ω** | orange, orange, brown, gold | None | 3 |
| R4 | Carbon film resistor, ¼ W, axial | **1 kΩ** | brown, black, red, gold | None | 1 |
| D1 | LED, 3 mm, diffused | **green** | Green body | Long leg = + (anode). Flat on the rim = − (cathode) | 1 |
| D2 | LED, 3 mm, diffused | **blue** | Blue-tinted body | Same as D1 | 1 |
| SW1 | Tactile switch, 6 × 6 mm, 4 pins | 13 mm tall | Tall plunger | Fits two ways; both are correct | 1 |
| J1, J2 | Female header, 1 × 19, 2.54 mm | 8.5 mm tall | 19 holes | None, but must stand straight | 2 |
| J3, J4 | Female header, 1 × 9, 2.54 mm | 8.5 mm tall | 9 holes | None, but must stand straight | 2 |
| U1, C1 | TI LM66100 ideal diode (SC-70-6) and 1 µF capacitor (0603) | — | Already soldered (U1's marking to be confirmed) | Factory-fitted, nothing to do | on board |

Tips:

- Resistor bands can be hard to read. Measure: 330 Ω reads 314–347 Ω, 1 kΩ reads 950–1050 Ω.
- R3 must be 330 Ω. With 1 kΩ there, the console and flashing through the C3 do not work
  (bench test, 2026-12-15).
- The 4 resistor body colours may differ between batches. Trust the bands or the meter.

---

## 4. Solder the parts

Solder from the lowest part to the tallest. Each part sits on the top side (labels) and you solder
on the bottom side. Trim each lead after soldering, to about 1.5 mm. The board sits on 4 mm posts
in the case, so long leads can touch the base.

Do not touch U1 or C1 with the iron. They are already soldered.

### Step 1: Resistors R1–R4 (8 joints)

1. Find R1, R2 and R3 (330 Ω: orange, orange, brown) and R4 (1 kΩ: brown, black, red).
2. Bend each resistor's leads at 90°, close to the body. The holes are 10.5 mm apart.
3. Put R1 and R2 in their places on the front edge.
4. Put R3 in its place under the DevKit area (the rear one of the two). Its label reads "330".
5. Put R4 in its place, just in front of R3. Its label reads "1k".
6. Push each body flat on the board. Tape them, turn the board over, solder, trim.

**Check:** R3 is 330 Ω, R4 is 1 kΩ. All four lie flat.

### Step 2: LEDs D1 and D2 (4 joints)

1. D1 is **green** (PC 1, left). D2 is **blue** (PC 2, right). Do not swap them.
2. Find the long leg (+). Find the flat side of the rim (−).
3. Put the **long leg in the left hole**. The **flat side faces right**. The left hole is the one
   just behind the right end of R1 (or R2).
4. Push the LED down until its rim sits **flat on the board**.
5. Solder one leg. Check that the LED stands straight and flat. If not, reheat and press it down.
6. Solder the other leg. Trim.

**Check:** both LEDs stand straight, rims flat on the board, about 5.3 mm tall. The cover has a
light tube that ends just 0.3 mm above each LED. A tilted or raised LED stops the cover closing.

### Step 3: Button SW1 (4 joints)

1. The pins are 6.5 mm apart one way and 4.5 mm the other. The switch fits only two ways, and
   both are correct.
2. Push it in until its body snaps flat on the board.
3. Solder the 4 pins. Trim.

**Check:** the body is flat and square to the board edge. Press it: it clicks and springs back.
The case's button cap is designed for this switch's 13 mm height.

### Step 4: C3-Zero sockets J3 and J4 (18 joints)

1. Put J3 and J4 in their holes. The sockets must stand straight up and sit flat on the board.
2. Use the C3-Zero as a jig: plug its pins into both sockets so the rows stay parallel and the
   right distance apart. (If your C3-Zero has no pins yet, do [6.2](#62-c3-zero-pins) first.)
3. Turn the board over. Solder the two end pins of each socket.
4. Check that both sockets sit flat. If not, reheat one end pin and press the socket down.
5. Pull the C3-Zero out. Solder the remaining pins.

**Check:** no solder bridges, especially between **J3 pin 1 and pin 2** (5 V next to ground).

### Step 5: DevKit sockets J1 and J2 (38 joints)

1. Do the same as in step 4, with the DevKit as the jig.
2. Solder the end pins first, check both rows sit flat and straight, then remove the DevKit and
   solder the rest.

**Check:** no bridges, especially between **J1 pin 19 and pin 18** (5 V next to a flash pin) and
around **J1 pin 14** (ground).

### Step 6: Final inspection

1. Look at every joint with a magnifier. Each should be a shiny cone that wets both pad and lead.
2. Fix bridges with wick. Reflow dull or ball-shaped joints.
3. Trim any lead longer than about 1.5 mm on the bottom side.
4. Optional: clean off flux with isopropyl alcohol.

---

## 5. Multimeter checks before you plug in the boards

Do these with **no dev boards plugged in and no cable connected**. Probe the solder joints on the
bottom side. Pin 1 of each socket is the square pad (see [section 2](#2-get-to-know-the-board)).

The carrier has no 3.3 V net of its own. The 3V3 pins of both dev boards end at unconnected socket
pins. So the checks look for bridges onto those pins, and between 5 V and ground.

### 5.1 Shorts (continuity mode: must NOT beep)

| # | Between | Net | Expect |
| --- | --- | --- | --- |
| 1 | J3 pin 1 and J3 pin 2 | C3 5V and GND | No beep. In ohms: well above 1 kΩ (to be confirmed with U1 and C1 fitted) |
| 2 | J1 pin 19 and J1 pin 14 | DevKit 5V and GND | No beep |
| 3 | J1 pin 19 and J1 pin 18 | DevKit 5V and a flash pin | No beep |
| 4 | J1 pin 1 and J1 pin 2 | DevKit 3V3 and EN | No beep |
| 5 | J1 pin 1 and J1 pin 14 | DevKit 3V3 and GND | No beep |
| 6 | J3 pin 3 and J3 pin 2 | C3 3V3 and GND | No beep |
| 7 | J3 pin 3 and J3 pin 1 | C3 3V3 and C3 5V | No beep |
| 8 | J3 pin 1 and J1 pin 19, both ways round | Across U1 | No beep (to be confirmed with the LM66100) |

If anything beeps here, **stop**. Find and remove the bridge before you go on.

### 5.2 Connections (must beep or read the value)

| # | Between | What it proves | Expect |
| --- | --- | --- | --- |
| 9 | J1 pin 14, J2 pin 1, J2 pin 7, J3 pin 2 | Ground joins up | All beep to each other |
| 10 | J3 pin 9 and J2 pin 5 | R3, console into the ESP32 | 314–347 Ω |
| 11 | J2 pin 4 and J4 pin 9 | R4, console out of the ESP32 | 950–1050 Ω |
| 12 | J1 pin 2 and J3 pin 7 | EN (reset) line | Beep |
| 13 | J2 pin 14 and J3 pin 8 | GPIO0 (boot) line | Beep |
| 14 | J2 pin 14 and GND | Button | Beeps **only while you press SW1** |
| 15 | J1 pin 11 and J4 pin 1; J1 pin 12 and J4 pin 2 | Link between the two chips | Both beep |
| 16 | Diode mode: red probe on J1 pin 9, black on GND | D1 and R1 | Green LED glows faintly |
| 17 | Diode mode: red probe on J1 pin 10, black on GND | D2 and R2 | Blue LED glows faintly (may stay dark on meters whose diode test stays below 3 V) |

If an LED does not glow, it may be in backwards. Check its flat side faces right.

---

## 6. Fit the two dev boards

> **Using the browser flasher?** Flash both boards **before** you plug them in: do
> [section 8.1](#81-get-the-firmware-files) and [8.2](#82-way-a-browser-flasher-boards-off-the-carrier)
> now, then come back here. The command-line way ([8.3](#83-way-b-command-line-one-cable-through-the-c3))
> works with both boards already on the carrier.

### 6.1 Check your DevKitC

1. It must have **38 pins in two rows of 19**, and the two rows must be **25.4 mm apart** (10 pin
   spaces). Some clones are narrower and will not fit. The board may be up to **55.1 mm long**
   (Espressif's is 48.3 mm plus its antenna; common clones are about 55 mm with no overhang).
2. Compare the pin labels on your board with this list. Hold the DevKit with the antenna end
   (the module's end with the wavy copper trace, opposite the micro-USB) on the left.

   | Row | Pins from the antenna end |
   | --- | --- |
   | Row nearest you (goes into J1) | 3V3, EN, VP, VN, IO34, IO35, IO32, IO33, IO25, IO26, IO27, IO14, IO12, GND, IO13, D2, D3, CMD, 5V |
   | Far row (goes into J2) | GND, IO23, IO22, TX, RX, IO21, GND, IO19, IO18, IO5, IO17, IO16, IO4, IO0, IO2, IO15, D1, D0, CLK |

3. If the order differs, do not use the board. A wrong pin order puts 5 V where it does not belong.

**About genuine Espressif boards (to be confirmed).** The console and flashing through the C3 were
proven on the bench with an AZ-Delivery DevKitC clone. On that clone, the USB chip (CP2102N) holds
the ESP32's receive line only weakly, so the C3 wins through R3 (330 Ω). On a genuine Espressif
DevKitC V4 the USB chip is wired straight to that line and may hold it harder. This is not tested
yet. If the console shows ESP32 text but the ESP32 never answers what you type, see
[section 11](#11-troubleshooting).

### 6.2 C3-Zero pins

The C3-Zero may come with its two pin strips loose (to be confirmed which Waveshare version you
get). If so, solder them first:

1. Push the two 9-pin strips, long end down, into J3 and J4 on the carrier.
2. Lay the C3-Zero on top, **components up, USB-C towards the back edge**.
3. Solder the 18 pins on the top of the C3-Zero. Do not solder anything on its bottom pads.
4. Pull it straight out.

### 6.3 Plug in the boards

1. **C3-Zero:** components up, **USB-C over the back edge**. Its 5V, GND and 3V3 pins go into the
   J3 end nearest the back edge. Its antenna end (opposite the USB-C) points towards the front,
   over the slot labelled ANTENNA.
2. **DevKitC:** components up (the metal module on top), **antenna over the notch in the left
   edge**, micro-USB towards the C3-Zero. Its 3V3 and EN pins go into the J1 end nearest the
   notch.
3. The two antennas now point away from each other: the DevKit's to the left, the C3's to the
   front. Neither sits over copper.
4. Line up every pin before you press. Then press each board straight down until the plastic of
   its pin strip sits on top of the sockets. The case height depends on this.

**Check before power:**

- No pin is outside a socket. No row is shifted by one.
- The DevKit's 5V pin is in **J1 pin 19**, at the end towards the C3-Zero.
- The C3-Zero's 5V pin is in **J3 pin 1**, at the back edge.

A board plugged in back to front or shifted by one pin can be damaged at power-up.

Use **only the C3-Zero's USB-C** from now on. Leave the DevKit's micro-USB empty while it sits on
the carrier. Its console input is ignored there, and the case has no opening for it.

---

## 7. First power-up checks

1. Plug the USB-C cable into the C3-Zero, and the other end into a computer's USB port. A
   computer port is safer than a big charger for the first try.
2. Watch and smell for 10 seconds. If anything gets hot, smokes or the computer warns about USB
   power, unplug at once and go back to [section 5](#5-multimeter-checks-before-you-plug-in-the-boards).
3. The DevKit's red power LED should be on.
4. The carrier's green and blue LEDs: if the firmware is already on both boards, they blink together
   for about 10 seconds (looking for a keyboard or mouse), then each blinks slowly, because no PC is
   connected yet. Without firmware they stay off. Both are normal.
5. Measure the voltages below. Lift the assembly and probe the solder joints on the bottom.

| Measure | Red probe | Black probe | Expect | Bench result 2026-12-15 |
| --- | --- | --- | --- | --- |
| C3 5V (USB) | J3 pin 1 | J3 pin 2 | 4.75–5.25 V | 5.09–5.13 V |
| DevKit 5V (after U1) | J1 pin 19 | J1 pin 14 | Only a few hundredths of a volt below C3 5V (to be confirmed) | 5.13 V, with a plain wire instead of U1 |
| **DevKit 3V3** | **J1 pin 1** | **J1 pin 14** | **3.20 V or more; about 3.3 V** | 3.33 V with a plain wire; 3.30 V on the DevKit's own USB |
| C3 3V3 | J3 pin 3 | J3 pin 2 | About 3.3 V (to be confirmed) | Not measured |

**The DevKit 3V3 reading is the important one.** Below 3.20 V the ESP32 can reset when its radio
is busy. On the bench, a plain silicon diode in place of U1 gave only 2.88–3.00 V. That is why the
shipping board uses the LM66100, which drops only about 0.025 V. If you read less than 3.20 V,
unplug and see [section 11](#11-troubleshooting).

After flashing ([8.4](#84-check-the-firmware-runs)) you measure the 3V3 rail once more, with the
radio busy.

---

## 8. Flash both chips

There are two ways. Pick one.

| | Way A: browser | Way B: command line |
| --- | --- | --- |
| Tool | Chrome or Edge | Python 3 and esptool |
| Boards | Each board on its own cable, **off the carrier** | Both on the carrier, **one USB-C cable** |
| When | First flash, before section 6 | First flash or any later update |

### 8.1 Get the firmware files

Each board has two files:

| Board | First flash (address `0x0`) | Update (address `0x10000`) |
|---|---|---|
| ESP32-C3-Zero | `twindesk-c3.bin` | `twindesk-c3-app.bin` |
| ESP32-DevKitC | `twindesk-esp32.bin` | `twindesk-esp32-app.bin` |

Download them from the [latest release](https://github.com/MoemenMostafa/twindesk/releases/latest),
or skip the download and use the browser flasher (8.2), which has them built in. To build them
yourself from the repository, run `bash firmware/release.sh`. It needs ESP-IDF 5.5 and writes all
four files and the flasher's manifests into `firmware/flash/`.

The first-flash file is a complete image written at address 0. It replaces everything on the chip,
including saved pairings and settings. That is fine on a first flash. The update file holds only the
program: written at `0x10000` it keeps the pairings and settings. Use it for every later update (the
commands below, with `0x10000` and the `-app.bin` file; on the flash page, the **Update** buttons with
**Erase device** unticked).

### 8.2 Way A: browser flasher (boards off the carrier)

Open the browser flasher at <https://moemenmostafa.github.io/twindesk/flash/> in Chrome or Edge.
It always carries the firmware built from the latest `main`. To use files you built yourself, serve
the page `firmware/flash/index.html` on your own computer instead:

```bash
cd firmware/flash          # the two .bin files must be in this folder
python3 -m http.server     # then open http://localhost:8000 in Chrome or Edge
```

**C3-Zero first:**

1. Plug the C3-Zero (not on the carrier) into the computer with USB-C.
2. Under "First flash", "1. ESP32-C3-Zero", click **Install** and pick its port (often "USB
   JTAG/serial debug unit").
3. When it offers to erase the device first, tick it on a first install.
4. Wait for "Installation complete". Unplug.
5. If it cannot connect: unplug, hold the C3-Zero's **BOOT** button, plug in, release, try again.
   Unplug and plug in again afterwards so it starts normally.

**Then the DevKitC:**

1. Plug the DevKitC (not on the carrier) into the computer with micro-USB.
2. Under "First flash", "2. ESP32-DevKitC", click **Install** and pick its port (often "CP210x").
   Tick **Erase device**.
3. If it fails to connect, hold the DevKit's **BOOT** button while it connects.
4. Wait for "Installation complete". Unplug.

Windows and older macOS may need the Silicon Labs CP210x driver for the DevKit's port.

Do not flash the DevKit through its micro-USB while it sits on the carrier. The C3 holds the
ESP32's receive line there, so the flasher cannot talk to it.

Now go back to [section 6](#6-fit-the-two-dev-boards) and [section 7](#7-first-power-up-checks),
then continue at [8.4](#84-check-the-firmware-runs).

### 8.3 Way B: command line, one cable through the C3

Both boards stay on the carrier. Only the C3-Zero's USB-C is plugged in. The C3 is flashed
directly over its own USB. The ESP32 is then flashed **through** the C3: the C3 firmware passes
the ESP32's serial console to the USB-C, and two typed commands put the ESP32 into its bootloader
and back.

**Set up:**

1. Install Python 3, then esptool: `pip install esptool`. This also installs `miniterm`, a simple
   serial terminal.
2. Find the C3's port: `/dev/ttyACM0` on Linux, `/dev/cu.usbmodem…` on macOS, `COM…` on Windows.
   Below it is called `PORT`.
3. Linux: your user may need to be in the `dialout` (or `uucp`) group to open the port.

esptool 5 calls itself `esptool` and spells options with dashes (`write-flash`, `no-reset`). The
older spellings below still work there.

**Step 1: flash the C3.**

```bash
esptool.py --chip esp32c3 --port PORT write_flash 0x0 twindesk-c3.bin
```

For an update instead, keeping the pairings: `write_flash 0x10000 twindesk-c3-app.bin`.

If it cannot connect: unplug, push a thin pin through the BOOT pinhole (or press the C3-Zero's
BOOT button) and hold it, plug in, release, run the command again. Afterwards unplug and plug in
again so the C3 starts normally.

Wait about 5 seconds for the C3 to start.

**Step 2: put the ESP32 in its bootloader with `~boot`.**

1. Open the terminal:

   ```bash
   python -m serial.tools.miniterm PORT 115200
   ```

2. Press **Enter** once. Commands only count at the start of a line.
3. Type `~boot` and press **Enter**.
4. Expect a C3 line like `ESP32 -> ROM loader (C3 logging off until ~run)`, and from the ESP32 a
   line with `DOWNLOAD_BOOT` and `waiting for download`.
5. **Close the terminal** (Ctrl + ] in miniterm). esptool needs the port to itself.

**Step 3: flash the ESP32 through the C3.**

```bash
esptool.py --chip esp32 --port PORT --baud 115200 --before no_reset --after no_reset write_flash 0x0 twindesk-esp32.bin
```

For an update instead, keeping the pairings and settings: the same command with
`write_flash 0x10000 twindesk-esp32-app.bin`.

- Keep `--baud 115200`. The C3's bridge runs at a fixed 115200 and does not follow a baud change.
- `--before no_reset` and `--after no_reset` are required: esptool cannot reset the ESP32 itself
  through the C3. `~boot` and `~run` do that.
- Expect about 1–2 minutes and "Hash of data verified". (Bench: 1 MB written in 54 s.)

**Step 4: start the ESP32 with `~run`.**

1. Open the terminal again (same command as in step 2).
2. Press **Enter**, type `~run`, press **Enter**.
3. Expect `ESP32 restarted (C3 logging back on)`, then the ESP32's start-up text ending in a
   help list that starts with `Twindesk rev D. Active PC: …`.
4. **`~run` may need a few tries.** Right after an esptool session the first `~run` is sometimes
   ignored. If nothing happens after 2 seconds, press Enter and type `~run` again.

If the C3's own firmware is ever broken, the console bridge is gone too. Then repeat step 1 with
the BOOT pinhole, and steps 2–4 after it.

### 8.4 Check the firmware runs

With only the C3-Zero's USB-C plugged in, open the terminal (as in 8.3 step 2):

1. Press Enter, type `s`, press Enter. Expect a line from the ESP32 starting `C3 link up`, then the
   C3's status with a line `link: … frames, 0 bad`. This proves both console directions (R3 and
   R4) and the link between the chips. `C3 link DOWN` points at the link pins (check 15 in
   [section 5](#5-multimeter-checks-before-you-plug-in-the-boards)).
2. Type `?` and Enter for the full command list.
3. Hold SW1 for 2 seconds. Both LEDs blink together, twice a second, for about 10 seconds, and the
   console prints `pairing a keyboard/mouse`. This proves both LEDs and the button.
4. While the LEDs blink (radio busy), measure the **DevKit 3V3** again (J1 pin 1 to J1 pin 14).
   It must stay at **3.20 V or more**.

Close the terminal before you go on.

---

## 9. Close the case

![Case from above: PC 1 and PC 2 marks over the LED slits, the button cap and the BOOT pinhole](../revd-diy/shell-top.png)

*Draft render, dimensions pending the caliper check.*

1. Unplug the USB-C cable.
2. Check: both dev boards pushed fully down, both LEDs flat, SW1 flat, no long leads underneath.
3. Lay the base flat. Lower the carrier onto it: the four holes in the board's corners go over the
   four pegs, and the C3-Zero's USB-C goes over the stepped tab in the back wall.
4. Stand the button cap on SW1, wide end down. Its underside has a small recess that sits over
   the switch plunger (to be confirmed after the print-fit test).
5. Hold the cover with its USB-C notch at the back. Lower it straight down. The cap's narrow top
   goes through the round hole in the cover. The light tubes go over the LEDs.
6. Press the cover down all round until it clicks onto the base. Posts inside the cover press the
   board onto its pegs. There are no screws.

**Check:**

- The USB-C plug goes all the way in.
- The button cap clicks and springs back.
- A thin pin in the pinhole (near the right end of the cover) reaches the C3-Zero's BOOT button:
  you feel a small click. Do not press it while the switch is working normally.
- After pairing a PC, its LED shows in its slit, under the "1" or "2" mark.

To open the case again, pull the cover straight up off the base, starting at a short side (to be
confirmed after the print-fit test).

---

## 10. Next: pairing and setup

The hardware is done. Pair your keyboard, mouse and both PCs, and set up your desk with the
[user guide](user-guide.md).

---

## 11. Troubleshooting

| Problem | Likely cause | What to do |
| --- | --- | --- |
| DevKit red LED off at power-up | No 5 V reaching the DevKit | Try another cable and port. Measure J3 pin 1 and J1 pin 19 ([section 7](#7-first-power-up-checks)). Check the DevKit sits in the right sockets. |
| DevKit 3V3 below 3.20 V | Low USB voltage, or a problem at U1 | Try a different USB port. Compare J1 pin 19 with J3 pin 1: more than about 0.1 V apart points at U1. U1 is a factory part: contact the seller. |
| Board gets hot at power-up | Short, or a board plugged in wrong | Unplug at once. Check the board orientation ([6.3](#63-plug-in-the-boards)) and repeat [section 5](#5-multimeter-checks-before-you-plug-in-the-boards). |
| ESP32 text appears, but `s` gets no answer | The C3 cannot drive the ESP32's receive line | Check R3 is **330 Ω** (orange, orange, brown) and its joints, and J3 pin 9 / J2 pin 5. On a genuine Espressif DevKit this may be the open point in [6.1](#61-check-your-devkitc): flash the DevKit with Way A off the carrier and report it to the seller (to be confirmed). |
| No ESP32 text at all | ESP32 still in its bootloader, or the R4 path | Type `~run` + Enter (a few times). Check R4 (1 kΩ) and J2 pin 4 / J4 pin 9. |
| esptool "Failed to connect" in Way B | ESP32 not in its bootloader, or the port is busy | Close the terminal. Press Enter, then `~boot` + Enter at the start of a line. Use `--before no_reset` and `--baud 115200`. |
| esptool stops with "The chip stopped responding" or a checksum error | Old C3 firmware without the bridge buffer fix, or a higher baud rate | Re-flash the C3 with the current `twindesk-c3.bin` (step 1), keep `--baud 115200`. |
| One LED never lights during pairing | LED in backwards, or a bad joint | Check its flat side faces right. Do check 16 or 17 in [section 5](#5-multimeter-checks-before-you-plug-in-the-boards). |
| Both LEDs blink slowly | No PC connected yet | Normal. A PC's light stops blinking once that PC is paired and connected ([user guide](user-guide.md)). |
| Both LEDs stay off after start-up, with firmware on both boards | The two boards are not talking | Open the console: "C3 link LOST" confirms it. Check R3 and R4 and their joints, as in the two console rows above. |
| The cover does not close | Something too tall | Seat the LEDs and SW1 flat, push the dev boards fully down, trim long leads. |
| Garbled console with two cables in | The DevKit's micro-USB is also plugged in | Use only the C3-Zero's USB-C. |

---

## 12. Open points (to be confirmed)

These wait on the board order and a print-fit test.

1. Photo of a real board (the picture in section 2 is a render).
2. U1 readings with a multimeter: 5V-to-ground resistance and the "no beep across U1" check.
3. DevKit 5V and 3V3 with the LM66100 fitted (bench values were measured with a plain wire link).
   C3 3V3 not measured yet.
4. Console and flashing through the C3 on a **genuine Espressif DevKitC V4** (bench used an
   AZ-Delivery clone).
5. Whether the Waveshare C3-Zero comes with its pins soldered or loose.
6. The LM66100's top marking.
7. Where to download the firmware files, and the public address of the browser flasher.
8. Case fit: button cap standing on SW1 while the cover goes on, how to open the case, and the
   BOOT pinhole reaching the button. All wait on the print-fit test.
