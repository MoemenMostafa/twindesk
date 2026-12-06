// Placement for the EasyEDA sheets (A3: 1655 x 1170 units of 10 mil, y up, title block bottom-right).
// [x, y, rotation]. Two-pin parts at rotation 90 stand vertically.

const L = {};
const at = (ref, x, y, r = 0) => (L[ref] = [x, y, r]);
const T = { 'Power & USB': [], 'RP2040-A & ESP32': [], 'RP2040-B (isolated)': [] };
const title = (page, text, x, y) => T[page].push([text, x, y]);

/* ---------- sheet 1: Power & USB ---------- */
const P1 = 'Power & USB';
title(P1, 'POWER INPUT (USB-C, 5 V only) AND 3.3 V REGULATOR', 60, 1110);
at('J1', 200, 960); at('R1', 340, 930, 270); at('R2', 400, 930, 270);
at('D1', 560, 1010, 180); at('D2', 560, 910, 180);
at('C20', 680, 880, 270); at('U7', 800, 970); at('C21', 920, 880, 270); at('C22', 980, 880, 270);
title(P1, 'PC 1 PORT (USB-C, data + power)', 60, 760);
at('J2', 200, 600); at('R3', 340, 570, 270); at('R4', 400, 570, 270); at('U11', 620, 600);
title(P1, 'USB-A POWER SWITCH (~1 A, both ports)', 1100, 1110);
at('C23', 1120, 900, 270); at('U9', 1270, 980); at('R5', 1400, 900, 270); at('R6', 1400, 1060, 90);
at('C24', 1500, 900, 270); at('C25', 1560, 900, 270);
title(P1, 'USB-A PORTS (host, PIO-USB on RP2040-A)', 1100, 760);
at('J4', 1150, 620); at('J5', 1430, 620); at('U10', 1150, 420); at('U13', 1430, 420);

/* ---------- RP2040 sheets share one arrangement ---------- */
function rpSheet(page, s, cx, cy) {
  title(page, s.title, cx - 100, cy + 345);
  at(s.u, cx, cy);
  // flash + BOOTSEL, upper left
  title(page, 'QSPI FLASH + BOOTSEL', 60, cy + 330);
  at(s.flash, 300, cy + 240); at(s.r[0], 160, cy + 80, 90); at(s.r[1], 230, cy + 80, 270);
  at(s.boot, 360, cy + 90);
  // reset, middle left
  title(page, 'RESET', 60, cy - 10);
  at(s.r[2], 160, cy - 100, 90); at(s.reset, 300, cy - 90);
  // crystal, lower left
  title(page, '12 MHz CRYSTAL', 60, cy - 200);
  at(s.xtal, 300, cy - 300); at(s.c[0], 180, cy - 380, 270); at(s.c[1], 420, cy - 380, 270); at(s.r[3], 470, cy - 260, 270);
  // USB series resistors, right of the chip
  at(s.r[4], cx + 330, cy + 200); at(s.r[5], cx + 330, cy + 150);
  // decoupling row under the chip
  title(page, 'DECOUPLING: 100 nF per IOVDD pin, 1 uF on VREG in/out', cx - 260, cy - 330);
  const caps = s.c.slice(2);
  caps.forEach((c, i) => at(c, cx - 250 + i * 50, cy - 400, 270));
}

const P2 = 'RP2040-A & ESP32';
rpSheet(P2, { title: 'RP2040-A  (USB device to PC 1, PIO-USB host, switching logic)', u: 'U2', flash: 'U3', xtal: 'Y1', boot: 'SW3', reset: 'SW4',
  r: ['R10', 'R11', 'R12', 'R13', 'R14', 'R15'],
  c: ['C30', 'C31', 'C32', 'C33', 'C34', 'C35', 'C36', 'C37', 'C38', 'C39', 'C40', 'C41', 'C42'] }, 800, 640);
at('R16', 1130, 590); at('R17', 1130, 550); at('R18', 1130, 510); at('R19', 1130, 470);
title(P2, 'ESP32 (Bluetooth host). UART0 = link + flashing port', 1250, 1110);
at('U1', 1430, 860); at('R20', 1300, 600, 90); at('C43', 1360, 600, 270); at('R21', 1420, 600, 90);
at('C44', 1500, 600, 270); at('C45', 1560, 600, 270);
title(P2, 'BUTTONS AND LEDS', 60, 1110);
at('SW1', 130, 1040); at('SW2', 320, 1040);
at('R22', 480, 1070); at('LED1', 620, 1070, 180); at('R23', 480, 1010); at('LED2', 620, 1010, 180);
title(P2, 'ISOLATOR (the only link between side A and side B)', 1180, 440);
at('U6', 1400, 330); at('C46', 1240, 280, 270); at('C47', 1560, 280, 270);

const P3 = 'RP2040-B (isolated)';
rpSheet(P3, { title: 'RP2040-B  (USB device to PC 2, powered by PC 2 only)', u: 'U4', flash: 'U5', xtal: 'Y2', boot: 'SW5', reset: 'SW6',
  r: ['R32', 'R33', 'R34', 'R35', 'R36', 'R37'],
  c: ['C52', 'C53', 'C54', 'C55', 'C56', 'C57', 'C58', 'C59', 'C60', 'C61', 'C62', 'C63', 'C64'] }, 800, 640);
title(P3, 'PC 2 PORT AND 3.3 V REGULATOR (GND_B is not GND)', 1180, 1110);
at('J3', 1250, 940); at('R30', 1400, 910, 270); at('R31', 1460, 910, 270);
at('U12', 1250, 680); at('U8', 1460, 680); at('C50', 1390, 590, 270); at('C51', 1540, 590, 270);

module.exports = { L, T };
