# Edge KM Switch

A two-PC keyboard and mouse switch. Bluetooth and USB keyboards/mice connect to the box; moving
the mouse past the edge of one screen hands input to the other PC.

![Routed PCB](docs/pcb-routed.png)

| Part | Job |
|---|---|
| ESP32-WROOM-32E | Bluetooth HID host (Classic + BLE) |
| RP2040-A | USB device to PC 1, two PIO-USB USB-A host ports, edge-switching logic |
| RP2040-B | USB device to PC 2, galvanically isolated behind a π122U31 |

Board: 96 × 58 mm, 2 layers, JLCPCB, designed in EasyEDA Pro. Housed in a screwless 3D-printed
snap-fit shell.

## Layout

| Folder | What's in it |
|---|---|
| `firmware/` | ESP32, RP2040-A and RP2040-B firmware, shared protocol/parser, host tests. See `firmware/README.md` |
| `hardware/easyeda/` | EasyEDA Pro project (folder format `.eprj3`): 3-sheet schematic and the routed PCB. Open `Edge KM Switch A.eprj3` in EasyEDA Pro |
| `hardware/jlcpcb/` | Rev A Gerber, BOM and pick-and-place for JLCPCB |
| `hardware/easyeda-revb/`, `hardware/jlcpcb-revb/` | Rev B (hand reflow, two RP2040-Zero modules, 29 parts): EasyEDA project and fabrication files |
| `hardware/easyeda-revc/`, `hardware/jlcpcb-revc/` | Rev C (bare RP2040s, PC 1 / PC 2 USB-C on the left / right edges, 88 parts, machine assembly): EasyEDA project, Gerber, BOM, placement and order notes |
| `hardware/shell/` | Printable shell (base + cover STLs) for rev B and rev C, and the scripts that build them |
| `schematic/` | Scripts that generated the schematic and placement (`netlist.js` is the source of truth for parts and nets), plus check screenshots. Rev B's are in `schematic/revb/` |
| `docs/edge-km-switch.html` | Design page: block diagram, board drawing, breadboard wiring, shell drawings and 3D view, with a rev A / rev B switch |

## Status

| | Item |
|---|---|
| ✅ | Schematic: 97 parts, netlist verified against `schematic/expected.json` |
| ✅ | PCB placed and routed, DRC 0 errors, GND / GND_B pours |
| ✅ | Shared firmware code: host tests pass (`make -C firmware/tests`) |
| ✅ | ESP32 / RP2040 programs compile without warnings (not yet run on hardware) |
| ✅ | Rev A Gerbers, BOM and pick-and-place exported (`hardware/jlcpcb/`) |
| ✅ | Rev B: 29 parts (nothing finer than SOIC-8 / SOT-23-6 / 0805, ESD + 22 Ω on both USB-A ports), netlist verified against `schematic/revb/expected.json`, routed, DRC 0, files in `hardware/jlcpcb-revb/` |
| ✅ | Rev C: 88 parts, netlist verified against `schematic/revc/expected.json`, routed at 96 × 46 mm, DRC 0, files in `hardware/jlcpcb-revc/`, firmware `-DKM_BOARD=revc` |
| ⚠️ | Rev B runs only from PC 1's USB (no separate power input) and has no BOOTSEL pinholes: flash the Zeros before closing the cover |
| ✅ | U7 is an AP2112K-3.3 (600 mA, 250 mV dropout) for headroom on a sagging USB port |
| ⚠️ | Shell snap bead (0.4 mm) needs a test print |
| ⚠️ | Breadboard build (two RP2040-Zero, one ESP32-C3-Zero, BLE only) compiles, not yet tried on hardware |

## Notes for ordering

- Two VBUS pads on the USB-C connectors have vias in the pad: choose epoxy-filled and capped vias,
  or accept a small risk of solder wicking.
- The USB data pairs are routed single-ended. Fine for USB full speed (12 Mbit/s).
