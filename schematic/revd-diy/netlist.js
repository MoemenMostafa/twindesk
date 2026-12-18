// Twindesk rev D DIY kit: a 2-layer through-hole carrier for two plug-in dev boards.
//   A1 = Espressif ESP32-DevKitC V4 (38 pins, WROOM-32E) on J1 + J2 (1 x 19 female headers)
//   A2 = Waveshare ESP32-C3-Zero (18 pins) on J3 + J4 (1 x 9 female headers)
// The buyer solders the through-hole parts (J1-J4, SW1, D1, D2, R1-R4); JLCPCB assembles U1 and C1 (SMD).
//
// ---- Header geometry (makers' drawings, checked by the owner with calipers: C3-Zero 2026-12-17, DevKitC 2026-12-18) ----
// DevKitC V4, Espressif dimension drawing
//   https://dl.espressif.com/dl/schematics/esp32_devkitc_v4_dimensions.pdf (DXF next to it)
//   pitch 2.54 mm, 19 pins per row
//   row spacing 25.40 mm (centre to centre of the two header rows)
//   PCB 27.94 x 48.26 mm; antenna overhangs the pin-1 edge by 6.04 mm
//   pin 1 of each row 1.30 mm from the antenna-end PCB edge, pin 19 1.29 mm from the USB end
//     (1.30 + 18 x 2.54 + 1.29 = 48.31, 0.05 mm more than the 48.26 outline: drawing rounding)
//   Owner's DevKitC clone (AZ-Delivery style, 2026-12-18, 0.1 mm caliper): rows 26.0 outside / 24.8 inside = 25.40
//     centre to centre (matches); PCB 27.9 x 55.1, no antenna overhang (the PCB runs past the module), pin 1 edge
//     3.9 mm from the antenna-end PCB edge (centre ~4.2). So clones put the pins ~3.1 mm nearer the antenna end and
//     reach ~3.9 mm further at the USB end than Espressif's board. The carrier leaves room for both (place.pcb.js).
// C3-Zero, Waveshare dimension drawing
//   https://www.waveshare.com/w/upload/e/e7/ESP32-C3-Zero_02.jpg (linked from https://www.waveshare.com/wiki/ESP32-C3-Zero)
//   pitch 2.54 mm, 9 pins per side
//   row spacing 15.24 mm (600 mil): not dimensioned on the drawing (18.00 - 2 x 1.38 callout); confirmed on a real
//     board 2026-12-17 (pins drop into breadboard columns b and f; caliper 16.1 over the 0.6 mm pins)
//   PCB 18.00 x 23.50 mm on the drawing, 18.0 x 23.8 measured (extra length at the antenna end);
//     pin 1 1.59 mm from the USB-C end (measured: edge 1.3, centre 1.6)
//
// ---- Pin order (the order the female headers see, pin 1 at the board's top) ----
// DevKitC V4: Espressif user guide, "Header Block"
//   https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html
//   Espressif calls the rows J2 (3V3, EN, VP ... 5V) and J3 (GND, IO23 ... CLK); here they are J1 and J2.
//   Pin 1 of both rows is at the antenna end.
// C3-Zero: Waveshare schematic (header 1-18) https://files.waveshare.com/wiki/ESP32-C3-Zero/ESP32-C3-Zero-Sch-V2.pdf
//   and pin definition https://www.waveshare.com/img/devkit/ESP32-C3-Zero/ESP32-C3-Zero-details-inter.jpg
//   Board pins 1-9 run down the left side from the USB-C end (5V, GND, 3V3, GP0-GP5),
//   pins 10-18 up the right side (GP6 ... GP21). J3 pin n = board pin n; J4 pin n = board pin 19 - n,
//   so pin 1 of J3 and J4 both sit at the USB-C end.
//
// ---- Pin map (locked in the plan) ----
//   km_proto link   ESP32 GPIO14 (TX) -> C3 GPIO20 (RX)      LINK_E2C
//                   ESP32 GPIO27 (RX) <- C3 GPIO21 (TX)      LINK_C2E
//   recovery reset  ESP32 EN          <- C3 GPIO3 open-drain  ESP_EN
//   boot / button   ESP32 GPIO0       <- C3 GPIO4 open-drain, SW1 to GND   ESP_IO0
//   console/ROM     ESP32 GPIO3 U0RXD <- R3 330 <- C3 GPIO5 (UART1 TX)   U0RX_E / U0RX_C
//                   ESP32 GPIO1 U0TXD -> R4 1k -> C3 GPIO6 (UART1 RX)   U0TX_E / U0TX_C
//   LEDs            ESP32 GPIO25 -> R1 330 -> D1 green (PC 1); GPIO26 -> R2 330 -> D2 blue (PC 2)
//   power           C3 5V (raw USB VBUS, +5V) -> U1 LM66100 ideal diode -> DevKit 5V pin (EXT_5V, +5V_DK)
//                   (Task 1 ruling, docs/revd-diy/bench-wires.md: OR-ing diode, never a direct link; a Schottky
//                   starved the DevKit's 3.3 V regulator, so an ideal diode, owner 2026-12-15)
//
// ---- Parts (LCSC; stock seen on lcsc.com 2026-12-13; heights from the datasheets) ----
const LCSC = {
  // BOOMELE 2.54-1*19P: 1 x 19 female header, 2.54 mm, straight. In stock 8,020.
  // Datasheet (PY2.54-1xNA-8.5MM): insulator 8.5 +-0.2 mm above the board, 2.4 mm wide, tail 3.2 +-0.2 mm, hole 1.0 mm.
  HDR19: 'C319202',
  // HCTL PM254-1-09-Z-8.5: 1 x 9 female header, 2.54 mm, straight. In stock 11,034.
  // Datasheet (PM254-1-N-Z-8.5): insulator 8.5 +-0.15 mm, 2.50 mm wide, tail 3.2 +-0.25 mm, hole 1.02 mm.
  HDR9: 'C2897372',
  // kinghelm KH-6X6X13H-TJ: 6 x 6 mm THT tactile switch, 4 pins, 260 gf. In stock 5,080.
  // Height 13.0 mm board-to-actuator-top (the "13" of the part number, H table on drawing page 2;
  // the drawing carries no other dimension values; general tolerance +-0.3 mm). Pins 1-2 and 3-4 are common.
  SW: 'C2837523',
  // TOGIALED TJ-L3FYTGHKMCGSFLC7K-A5: 3 mm round, green diffused, 565-575 nm, VF 1.7-2.5 V @ 20 mA,
  // 30-60 mcd. In stock 16,460. Datasheet: 5.3 mm from the flange underside to the dome top
  // (flange 3.8 mm dia, 1.0 mm thick), leads 18.5 mm (long lead = anode).
  LED_G: 'C330747',
  // TOGIALED TJ-L3FYTGCBMCGSFLC6B-A5: 3 mm round, blue diffused, 460-470 nm, VF 2.7-3.6 V @ 20 mA,
  // 500-1000 mcd. In stock 15,400. Same package: 5.3 mm body height, 3.8 mm flange, 18.5 mm leads.
  LED_B: 'C330760',
  // UNI-ROYAL CFR0W4J0331A50: 330 ohm 5 % 1/4 W carbon film, axial. In stock 4,500.
  // Datasheet (CR 1/4W): body D 2.2 +-0.3 mm, L 6.5 +-1.0 mm, lead 0.54 mm; laid flat <= 2.5 mm tall.
  R330: 'C61290',
  // UNI-ROYAL CFR0W4J0102A50: 1 kohm 5 % 1/4 W carbon film, axial. In stock 11,500. Same body as R330.
  R1K: 'C66649',
  // TI LM66100DCKR: 5.5 V 1.5 A ideal diode, SC-70-6, 79 mOhm typ at 5 V (datasheet SLVSEZ8A). JLCPCB Extended part.
  // Pins: 1 VIN, 2 GND, 3 CE (active low; tied to VOUT = reverse-current blocking), 4 N/C (may float),
  // 5 ST (open drain; "connect to GND if not required"), 6 VOUT.
  IDEAL_DIODE: 'C2869734',
  // Samsung CL10A105KB8NNNC: 1 uF 50 V X5R 0603, JLCPCB Basic part. LM66100 CIN ("1 uF is sufficient", section 10).
  CAP_1U: 'C15849',
};

const PAGE = 'Carrier';
const parts = [];
const add = (ref, lcsc, nets) => parts.push({ ref, lcsc, page: PAGE, nets });
const two = (ref, lcsc, a, b) => add(ref, lcsc, { 1: a, 2: b });
const row = list => Object.fromEntries(list.map((net, i) => [i + 1, net]));

/* ---------------- A1: ESP32-DevKitC V4 ---------------- */
// J1 = Espressif J2, pin 1 at the antenna end.
add('J1', LCSC.HDR19, row([
  '',          //  1 3V3 (DevKit's own regulator output; not used on the carrier)
  'ESP_EN',    //  2 EN
  '',          //  3 VP  GPIO36
  '',          //  4 VN  GPIO39
  '',          //  5 IO34
  '',          //  6 IO35
  '',          //  7 IO32
  '',          //  8 IO33
  'LED_PC1',   //  9 IO25
  'LED_PC2',   // 10 IO26
  'LINK_C2E',  // 11 IO27 (UART2 RX)
  'LINK_E2C',  // 12 IO14 (UART2 TX)
  '',          // 13 IO12 (strapping)
  'GND',       // 14 GND
  '',          // 15 IO13
  '',          // 16 D2  GPIO9 (flash)
  '',          // 17 D3  GPIO10 (flash)
  '',          // 18 CMD GPIO11 (flash)
  '+5V_DK',    // 19 5V (EXT_5V, behind the DevKit's own BAT760)
]));
// J2 = Espressif J3, pin 1 at the antenna end.
add('J2', LCSC.HDR19, row([
  'GND',       //  1 GND
  '',          //  2 IO23
  '',          //  3 IO22
  'U0TX_E',    //  4 TX  GPIO1 (U0TXD)
  'U0RX_E',    //  5 RX  GPIO3 (U0RXD)
  '',          //  6 IO21
  'GND',       //  7 GND
  '',          //  8 IO19
  '',          //  9 IO18
  '',          // 10 IO5 (strapping)
  '',          // 11 IO17
  '',          // 12 IO16
  '',          // 13 IO4
  'ESP_IO0',   // 14 IO0 (boot strap, BOOT button)
  '',          // 15 IO2 (strapping)
  '',          // 16 IO15 (strapping)
  '',          // 17 D1  GPIO8 (flash)
  '',          // 18 D0  GPIO7 (flash)
  '',          // 19 CLK GPIO6 (flash)
]));

/* ---------------- A2: ESP32-C3-Zero ---------------- */
// J3 = board pins 1-9, pin 1 at the USB-C end.
add('J3', LCSC.HDR9, row([
  '+5V',       // 1 5V (USB-C VBUS, no diode on the C3-Zero)
  'GND',       // 2 GND
  '',          // 3 3V3 (C3-Zero's regulator output; not used)
  '',          // 4 GP0
  '',          // 5 GP1
  '',          // 6 GP2 (strapping)
  'ESP_EN',    // 7 GP3 (open-drain)
  'ESP_IO0',   // 8 GP4 (open-drain)
  'U0RX_C',    // 9 GP5 (UART1 TX)
]));
// J4 = board pins 18 down to 10, pin 1 at the USB-C end.
add('J4', LCSC.HDR9, row([
  'LINK_C2E',  // 1 board 18 GP21 (UART0 TX)
  'LINK_E2C',  // 2 board 17 GP20 (UART0 RX)
  '',          // 3 board 16 GP19 (USB D+)
  '',          // 4 board 15 GP18 (USB D-)
  '',          // 5 board 14 GP10 (WS2812)
  '',          // 6 board 13 GP9  (BOOT, strapping)
  '',          // 7 board 12 GP8  (strapping)
  '',          // 8 board 11 GP7
  'U0TX_C',    // 9 board 10 GP6 (UART1 RX)
]));

/* ---------------- carrier parts ---------------- */
// SW1: ESP32 GPIO0 to GND (tap = switch PC, hold = pair). Pins 1-2 common, 3-4 common.
add('SW1', LCSC.SW, { 1: 'ESP_IO0', 2: 'ESP_IO0', 3: 'GND', 4: 'GND' });
// Status LEDs, active high from the ESP32. Symbol pin 1 = anode on both LED parts.
two('R1', LCSC.R330, 'LED_PC1', 'LED1_A');
add('D1', LCSC.LED_G, { 1: 'LED1_A', 2: 'GND' });
two('R2', LCSC.R330, 'LED_PC2', 'LED2_A');
add('D2', LCSC.LED_B, { 1: 'LED2_A', 2: 'GND' });
// UART0 series resistors: limit CP2102N vs C3 contention and back-powering (bench-wires.md). R3 is 330: 1k failed
// 4 of 4 times on the bench because the DevKitC's CP2102N holds U0RXD high (bench 2026-12-15).
two('R3', LCSC.R330, 'U0RX_C', 'U0RX_E');  // C3 GPIO5 TX -> ESP32 U0RXD
two('R4', LCSC.R1K, 'U0TX_E', 'U0TX_C');   // ESP32 U0TXD -> C3 GPIO6 RX
// U1: C3 5V (VIN) -> DevKit 5V pin (VOUT). CE to VOUT: off whenever the DevKit's own micro-USB lifts its 5V above VIN.
add('U1', LCSC.IDEAL_DIODE, { 1: '+5V', 2: 'GND', 3: '+5V_DK', 4: '', 5: 'GND', 6: '+5V_DK' });
add('C1', LCSC.CAP_1U, { 1: '+5V', 2: 'GND' });

module.exports = { LCSC, parts, pages: [PAGE] };

if (require.main === module) {
  const fs = require('fs');
  const exp = {};
  for (const p of parts) exp[p.ref] = { lcsc: p.lcsc, nets: p.nets };
  fs.writeFileSync(__dirname + '/expected.json', JSON.stringify(exp, null, 1));
  console.log(parts.length, 'parts');
}
