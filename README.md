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
| `schematic/` | Scripts that generated the schematic and placement (`netlist.js` is the source of truth for parts and nets), plus check screenshots |
| `docs/edge-km-switch.html` | Design page: block diagram, board drawing, breadboard wiring, shell drawings and 3D view |

## Status

| | Item |
|---|---|
| ✅ | Schematic: 97 parts, netlist verified against `schematic/expected.json` |
| ✅ | PCB placed and routed, DRC 0 errors, GND / GND_B pours |
| ✅ | Shared firmware code: host tests pass (`make -C firmware/tests`) |
| ⚠️ | ESP32 / RP2040 programs not compiled yet |
| ⚠️ | Gerbers, BOM and pick-and-place not exported yet |
| ✅ | U7 is an AP2112K-3.3 (600 mA, 250 mV dropout) for headroom on a sagging USB port |
| ⚠️ | Shell snap bead (0.4 mm) needs a test print |
| ⚠️ | Breadboard build (two RP2040-Zero, one ESP32-C3-Zero, BLE only) written but not compiled or tried |

## Notes for ordering

- Two VBUS pads on the USB-C connectors have vias in the pad: choose epoxy-filled and capped vias,
  or accept a small risk of solder wicking.
- The USB data pairs are routed single-ended. Fine for USB full speed (12 Mbit/s).
