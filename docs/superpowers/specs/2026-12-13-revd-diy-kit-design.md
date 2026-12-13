# Rev D DIY kit: carrier board and printed case

Date: 2026-12-13. Status: draft for review.

## Intent

Twindesk rev D (one keyboard and mouse, two PCs, Bluetooth to everything, edge switching)
works on the bench: an ESP32 DevKit and an ESP32-C3-Zero wired together, firmware in
`firmware/esp32-revd` and `firmware/c3-revd`. The owner wants to sell it.

Selling an assembled radio device from Germany needs CE/RED, e-waste (stiftung ear) and Bluetooth
SIG listing (about $12,000), so the first product is a **DIY kit**: a bare carrier board, a 3D-printed
case, a bag of the small through-hole parts and a build guide. The buyer buys the two dev boards
and solders it together. A bare PCB and a plastic case are not electrical or radio equipment, which keeps the
kit out of most of that paperwork, and real buyers prove the design before money goes into a
finished version (a later, separate project: certified ESP32-WROOM-32E + ESP32-C3-WROOM-02, the
full rev C + rev D port mix, molded case, retail box, sold as two versions from one board: "Wired"
with the radios left off and "Mix" fully fitted).

Sold on Etsy, from Germany, to the EU.

## Goals

- Anyone who can solder through-hole pins can build it.
- Exactly the hardware already tested: firmware behaviour unchanged except the LEDs and the console relay.
- One USB-C cable in normal use: power and setup through the C3-Zero.
- Case made the usual way (as rev A to rev C): printed upside down, no overhangs, port notches.
- Board ready for the coming update work: two recovery wires from the C3 to the ESP32.

## Non-goals

- Firmware updates over the air or through the C3 (next project; this board only wires for it).
- The finished version, compliance paperwork, the Etsy listing, the public design page update.
- Surface-mount parts for the buyer.

## Anti-goals

- A kit a beginner can't finish, or that needs a part other than the named dev boards and what
  ships in the kit.
- Copper or parts that spoil either board's antenna (range is the product).
- Two USB supplies able to fight in normal use.

## Approaches considered

| Choice | Options | Picked | Why |
|---|---|---|---|
| ESP32 side | Plug-in DevKit on headers / bare WROOM-32E soldered by the buyer | **Plug-in DevKit** (owner's pick) | Beginner-proof, exactly the tested setup; the finished version covers compact |
| Ports | One USB-C (C3) with updates through the C3 / both ports behind a sliding shutter / both ports open with diodes | **One USB-C** (owner's pick) | One cable, no moving part, no supply conflict; the finished version needs the same |
| Updates | Update hotspot / Bluetooth from Chrome / home Wi-Fi | **Update hotspot, USB as backstop** (owner's pick; next project) | Any OS and phones, no internet connection |

## Decided

### Parts

The buyer buys A1 and A2. **Everything else ships in the kit** (owner's decision, 2026-12-13): the
builder names exact parts (LCSC numbers) so heights are known, and the case is designed to them.
Legal note: a bag of passive parts is believed fine but is a grey area; the owner is checking with
an EEN adviser.

| Ref | Part | Note |
|---|---|---|
| A1 | **Espressif ESP32-DevKitC V4**, 38 pins (WROOM-32E) | The guide names this exact board; clones differ in width and pinout |
| A2 | **Waveshare ESP32-C3-Zero** | Mounted with its USB-C at the case edge |
| J1–J4 | Female headers for both boards (in the kit; exact part and height fixed by the builder); male pins come with the boards | Boards socketed: removable, flashable outside the carrier |
| SW1 | 6 × 6 mm through-hole tactile switch | To ESP32 GPIO0 (to GND) |
| D1, D2 | 3 mm LEDs, "PC 1" and "PC 2", with series resistors | On ESP32 GPIOs |
| D3 | Through-hole diode if the power design keeps one (see Power) | |

All through-hole. Nothing else.

### Wiring (the tested link, unchanged)

| ESP32 DevKit | C3-Zero | Purpose |
|---|---|---|
| GPIO14 (TX) | GPIO20 (RX) | km_proto link, 921600 baud |
| GPIO27 (RX) | GPIO21 (TX) | |
| GND | GND | |
| 5V | 5V | Power, see below |
| EN | a free C3 GPIO | Recovery: C3 resets the ESP32 (drive open-drain) |
| GPIO0 | a free C3 GPIO | Recovery: C3 holds the ESP32 in its bootloader (open-drain; shares the button) |
| GPIO1 (U0TXD) | a free C3 GPIO, via ~1 kΩ | Recovery: the ROM loader only listens on UART0, not the link's UART2 |
| GPIO3 (U0RXD) | a free C3 GPIO, via ~1 kΩ | Same. The DevKit's CP2102 also sits on these pins: the series resistors limit contention and back-powering; the C3 keeps both lines high-impedance except in recovery |

Builder-check call (2026-12-13, mine): four recovery wires, not two, so the ESP32 can be flashed
from its ROM loader through the C3 with the case closed.

### Power

- Normal use: one USB-C into the C3-Zero; its 5V feeds the DevKit's 5V pin.
- The DevKit's micro-USB stays inside the case (development only). Plugging both at once must not
  damage anything; a diode from the C3's 5V to the DevKit's 5V does that only if the DevKit's 3.3 V
  regulator keeps working from about 4.3 V (USB low limit minus the diode drop). The builder checks
  the DevKitC V4 and C3-Zero schematics and picks: a Schottky diode, or a direct link plus a line
  in the guide ("never plug both"). Either way it is a one-line decision recorded in the doc.

### Button and LEDs (firmware behaviour)

- Button: existing behaviour in `esp32-revd/main/main.c` `button_task`: tap = switch PC,
  hold 2 s = pair a keyboard or mouse.
- LEDs: new, small firmware addition on the ESP32: the active PC's LED on; both blink while
  pairing; off when that PC isn't connected (status from `KM_T_PC_STATUS`).

### Console with the case closed (builder-check call, mine)

Today the console (forget a PC `f`/`d<n>`, reset PC settings `N!`, status `s`, screen and speed
lines) is the ESP32's, on UART0 (the DevKit's micro-USB inside the case). The C3 bridges its own
USB-C console to the ESP32's UART0 over the recovery wires (GPIO1/GPIO3), byte for byte, so the
ESP32 needs no change and those wires are used and proven every day. Escapes typed at the start of
a line (`~boot`, `~run`) drive the recovery lines. The buyer uses one cable for everything. The
setup page/helper keeps working as today. (Planning call, 2026-12-13: replaces the earlier idea of
a new link frame.)

### Board

- 2 layers, about 80 × 40 mm (builder sizes it around the two boards), bare PCB from JLCPCB,
  designed in EasyEDA Pro like rev B/C, with the netlist/verify flow of `schematic/revc`.
  New folder `schematic/revd-diy` (and `hardware/easyeda-revd-diy`, `hardware/jlcpcb-revd-diy`);
  the old single-chip draft in `schematic/revd` stays untouched.
- **Antenna keep-out:** the DevKit's WROOM antenna end and the C3-Zero's ceramic antenna end sit
  over no copper (board cut-out or overhang past the carrier edge), pointing away from each other,
  as far apart as the layout allows.
- C3-Zero at an edge, its USB-C reaching the case wall as rev C's sockets do (1.5 mm past the edge).
- Silkscreen: part values, board outlines, "PC 1"/"PC 2", button, the board name and revision.

### Case

- Same method and script style as `hardware/shell/build_shell_revc.mjs` (manifold-3d, base +
  cover, cover printed upside down, no overhangs, port notch open at the cover edge filled by a
  base tab, snap bead, V-groove split line).
- Taller than rev C: socketed DevKit stands about 15 mm above the carrier. One notch: the C3's
  USB-C. Openings: button cap (printed), two LED windows, and a pinhole over the C3-Zero's BOOT
  button (recovery if the C3's own firmware is broken; my call).
- Cover markings in the rev B/C style (`docs/cover-markings`): name, PC 1, PC 2, button.
- Output: STLs for base, cover and button cap, renders for the guide.

### Two kit versions (owner's idea, 2026-12-13)

One board design, sold two ways:

- **Solder kit:** bare carrier PCB, printed case and the bag of through-hole parts; the buyer solders
  (as above).
- **No-solder kit:** the same carrier with every part already soldered (4 header sockets, button,
  2 LEDs, 4 resistors, diode: 74 joints) plus the printed case; the buyer only plugs in the two
  dev boards. The owner solders them (owner's decision, 2026-12-13) and tests each board before it
  ships; JLCPCB through-hole assembly (BOM + placement
  file from the same EasyEDA project) once volume justifies its setup fee.
- The packing list and the build guide carry both versions; the guide's soldering chapter is
  skipped for the no-solder kit.
- Compliance to check before selling the no-solder kit (owner's step, with the IHK/EEN contact):
  an assembled board with LEDs may count as electrical equipment (RoHS declaration, ElektroG
  registration) even though it has no radio and nothing active on it.

### Build guide

- Parts list with the exact boards; soldering order; first flash: each board on its own USB with
  a browser flasher before it goes into the carrier; pairing; desk setup.
- Lives in the repo (`docs/`), Markdown with photos/renders; its format for buyers is left open.
- Firmware for the first flash: prebuilt merged binaries and a browser flasher page (ESP Web Tools
  manifest) next to the existing setup page on GitHub Pages.
- Licensing (owner's decision, 2026-12-13): **firmware open source under GPL-3.0** at kit launch;
  **board and case files stay private** for now; the name "Twindesk" to be registered as a German
  trademark (owner's step). Before publishing, check every firmware source is GPL-3.0 compatible
  (ESP-IDF Apache-2.0, TinyUSB/Pico-PIO-USB MIT, anything copied from elsewhere). Publishing waits
  for the owner's OK.

## Left to the builder

- Exact GPIOs for the LEDs and the two recovery lines: avoid ESP32 strapping pins (0, 2, 5, 12, 15),
  flash pins (6–11) and input-only pins (34–39); avoid C3 strapping pins (2, 8, 9), GPIO10 (its RGB
  LED), 18/19 (USB) and 20/21 (link).
- Board outline, mounting holes, LED and button heights versus the cover (light pipes, tall
  mounting or a printed light guide).
- The power decision above, from the schematics.
- A `KM_BOARD`-style build switch for the LED pins.

## Done when

- Netlist verified, DRC clean, Gerbers and a bare-PCB order list ready (not ordered).
- Firmware license check done (list of sources and their licenses).
- Kit packing list with LCSC numbers and quantities for one kit and for a batch of 10.
- Case STLs build from the script; renders exist.
- LED (ESP32) and console-bridge (C3) firmware builds; host tests still pass.
- Build guide drafted.
- Owner reviews before anything is ordered or published.
