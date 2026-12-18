// Placement for the EasyEDA sheet "Carrier" (A4 landscape: about 1169 x 827 units of 10 mil, y up,
// title block bottom-right, roughly x > 450 and y < 200: keep parts out of it).
// L[ref] = [x, y, rotation]; T = [[text, x, y]]. Every pin gets a net label or a no-connect flag,
// so positions only need to keep symbols and labels apart.

const L = {};
const T = [];
const at = (ref, x, y, r = 0) => (L[ref] = [x, y, r]);
const title = (text, x, y) => T.push([text, x, y]);

title('TWINDESK REV D DIY: CARRIER FOR ESP32-DEVKITC V4 + ESP32-C3-ZERO (through-hole; U1, C1 SMD by JLCPCB)', 40, 800);

// A1: ESP32-DevKitC V4 rows (19-pin female headers, pins on the symbol's left, labels further left)
title('A1 ESP32-DevKitC V4: J1 = left row (3V3 ... 5V), J2 = right row (GND ... CLK), pin 1 at antenna end', 40, 760);
at('J1', 200, 560);
at('J2', 450, 560);

// A2: ESP32-C3-Zero rows (9-pin female headers)
title('A2 ESP32-C3-Zero: J3 = pins 1-9 (5V ... GP5), J4 = pins 18-10 (GP21 ... GP6), pin 1 at USB-C end', 600, 720);
at('J3', 760, 600);
at('J4', 1010, 600);

// UART0 recovery/console series resistors and the 5 V OR-ing diode
title('UART0 SERIES R3 330, R4 1k (C3 UART1 <-> ESP32 U0RXD/U0TXD)', 600, 440);
at('R3', 700, 400);
at('R4', 900, 400);
title('5 V: C3 VBUS -> LM66100 IDEAL DIODE -> DEVKIT 5V PIN', 600, 340);
at('U1', 820, 270);
at('C1', 680, 270);

// Status LEDs and button
title('STATUS LEDS (PC 1 green, PC 2 blue)', 40, 330);
at('R1', 100, 280);
at('D1', 250, 280);
at('R2', 100, 200);
at('D2', 250, 200);
title('BUTTON: GPIO0 TO GND (tap = switch PC, hold = pair)', 40, 120);
at('SW1', 150, 70);

module.exports = { L, T };
