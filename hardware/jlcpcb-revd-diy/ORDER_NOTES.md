# JLCPCB order notes, Twindesk rev D DIY carrier

**Status: DRAFT — not ordered.** Before ordering (bench 2026-12-15, `docs/revd-diy/bench-wires.md`):
- R3 changes from 1 kOhm to **330 Ohm** (C61290, as R1/R2) and its silkscreen value from "1k" to "330"; regenerate the PCB and these Gerbers.
- The C3 board stays the **Waveshare ESP32-C3-Zero** (owner's decision 2026-12-15; the bench used a C3 SuperMini, which does not fit this footprint). No caliper check for it (owner, 2026-12-16): its footprint comes from Waveshare's dimension drawing (18.00 × 23.50, pitch 2.54, pin 1 at 1.59 from the USB-C end, rows 18.00 − 2 × 1.38 = 15.24 apart), which is what the PCB already uses, so nothing on the PCB moves. The drawing gives no heights; they come from two community 3D models the owner supplied (2026-12-16), which disagree on the C3-Zero's PCB thickness (0.9 vs 1.6 mm). The case's USB-C opening is sized for both (socket centre 13.5–14.3 mm over the carrier), which makes the case 0.7 mm taller (87 × 45 × 27.0 mm). Details in `place.pcb.js`. Source (owner, 2026-12-15): TinyTronics NL, https://www.tinytronics.nl/nl/development-boards/microcontroller-boards/met-wi-fi/waveshare-esp32-c3-zero (Berrybase's "Waveshare ESP32-C3 Mini" WS-25452 is the same board but out of stock).
- Step 6 passed. The 3V3 rail check showed a diode in the 5V path starves the DevKit's 3.3 V regulator (1N4007: 2.88 V; 1N5822 estimated ~3.29 V, marginal). **D3 changes from the 1N5822 (C2476) to a TI LM66100DCKR ideal diode (C2869734, SC-70-6)**, which makes this a **PCBA order**: JLCPCB solders that one part; everything else stays through-hole for the buyer.
- **Silkscreen names the exact modules** (owner, 2026-12-15), so the board itself tells the builder what to plug in: inside the DevKit outline "Espressif ESP32-DevKitC V4 (38 pins, WROOM-32E)", inside the C3 outline "Waveshare ESP32-C3-Zero" with "not C3 SuperMini", each with a pin-1 / USB-end arrow; larger than today's 1.0 mm labels (`schematic/revd-diy/place.pcb.js` TEXTS). Also add the CERN-OHL-S Source Location "github.com/MoemenMostafa/twindesk" and "CERN-OHL-S-2.0" on the bottom silk.

Before ordering, the owner measures the DevKitC with calipers (header pitch, row spacing, pin-1
offset; the C3-Zero is taken from Waveshare's drawing, see above) and finishes the bench test of
the wiring (`docs/revd-diy/bench-wires.md`). If any number changes, update `schematic/revd-diy/netlist.js`
and `place.pcb.js`, then re-run the script and re-export these Gerbers.

Board: 82 × 40 mm, 2 layers, bare PCB only. No assembly: the buyer solders the through-hole parts from
the kit. Rule check 0 errors, every connection routed (EasyEDA Pro DRC, JLCPCB 2-layer rule set).
File: `Gerber_Twindesk_RevD_DIY.zip` (generated from `hardware/easyeda-revd-diy`, PCB1).

## Order settings

| Setting | Value |
| --- | --- |
| Base material | FR-4 |
| Layers | 2 |
| Dimensions | 82 × 40 mm (read from the Gerbers) |
| PCB qty | _(left blank: owner's decision)_ |
| Product type | Industrial/Consumer electronics |
| Different design | 1 |
| Delivery format | Single PCB |
| PCB thickness | 1.6 mm |
| PCB color | Green (any colour works; the silkscreen is white) |
| Silkscreen | White |
| Surface finish | LeadFree HASL (the kit is sold in the EU; RoHS) |
| Outer copper weight | 1 oz |
| Via covering | Tented |
| Min via hole size / diameter | 0.3 mm / 0.6 mm (GND stitching vias only) |
| Board outline tolerance | ±0.2 mm (regular) |
| Mark on PCB | Owner's choice. Default prints a JLC order number somewhere on the silkscreen; "Remove mark" is a paid option. The board has no reserved spot for it. |
| Castellated holes, edge plating, gold fingers | No |
| PCB assembly (PCBA) | No |

## Remarks (paste into the order)

```text
1. The board has two intentional cut-outs (antenna clearances): a 10 x 19 mm notch open to the left edge and an internal 11.6 x 10 mm slot. Both are drawn on the board outline layer.
2. Four 2.7 mm non-plated mounting holes.
3. Through-hole parts only; no assembly.
```

## Drill sizes in the files

| Finished hole | Used for |
| --- | --- |
| 0.3 mm | GND stitching vias |
| 0.9 / 0.91 mm | 3 mm LEDs (D1, D2), 330 Ω resistors (R1, R2) |
| 1.0 mm | 1 kΩ resistors (R3, R4) |
| 1.05 mm | 1 × 19 female headers (J1, J2) |
| 1.1 mm | 1 × 9 female headers (J3, J4) |
| 1.2 mm | tactile switch (SW1) |
| 1.7 mm | 1N5822 (D3, leads 1.2–1.3 mm) |
| 2.7 mm NPTH | M2.5 mounting holes |

## Product description (customs declaration)

Category: **Consumer Electronics**.

```text
Bare printed circuit board (no components) for a hobby keyboard/mouse switch kit. 2-layer FR-4, 82 x 40 mm.
```
