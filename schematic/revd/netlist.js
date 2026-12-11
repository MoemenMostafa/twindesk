// Edge KM Switch rev D: one ESP32, Bluetooth only. The ESP32-WROOM-32E is the Bluetooth host for the
// keyboard and mouse (Classic + BLE) and, at the same time, a BLE keyboard + absolute mouse (HOGP) bonded to
// PC A and PC B. No USB data to either PC, no USB-A ports, no RP2040, no isolator.
// USB-C (J1): 5 V in from a PC or a charger, plus a CH340C USB-UART for flashing and logs
// (DevKitC-style DTR/RTS auto-reset), so the board flashes without a separate adapter.
// Pin numbers: rev C parts as rev C; new parts (CH340C, MMBT3904) are datasheet numbers. VERIFY them against the
// JLCPCB/LCSC library symbols before placing.
// Status: DRAFT. Gate: the DevKit test in firmware/esp32-revd/README.md must pass before board work.

const LCSC = {
  ESP32: 'C701341', LDO: 'C51118', ESD: 'C7519', USBC: 'C165948',
  UART: 'C84681',   // CH340C, SOP-16, internal oscillator
  NPN: 'C20526',    // MMBT3904, SOT-23 (1 B, 2 E, 3 C)
  SW: 'C318884', SW_TALL: 'C49274335', LED_G: 'C12624', LED_B: 'C2288',
  C100N: 'C307331', C1U: 'C52923', C10U: 'C19702', C22U: 'C45783',
  R1K: 'C11702', R5K1: 'C25905', R10K: 'C25744', R330: 'C25104',
};

const P1 = 'Power & USB-UART', P2 = 'ESP32';
const parts = [];
const add = (ref, lcsc, page, nets) => parts.push({ ref, lcsc, page, nets });
const two = (ref, lcsc, page, a, b) => add(ref, lcsc, page, { 1: a, 2: b });

/* ---------------- page 1: USB-C power, 3.3 V, USB-UART ---------------- */
add('J1', LCSC.USBC, P1, { A1B12: 'GND', B1A12: 'GND', A4B9: '+5V', B4A9: '+5V', A5: 'CC1', B5: 'CC2',
  A6: 'USB_DP', B6: 'USB_DP', A7: 'USB_DM', B7: 'USB_DM', 1: 'GND', 2: 'GND', 3: 'GND', 4: 'GND' });
two('R1', LCSC.R5K1, P1, 'CC1', 'GND');
two('R2', LCSC.R5K1, P1, 'CC2', 'GND');
add('U3', LCSC.ESD, P1, { 1: 'USB_DP', 6: 'USB_DP', 3: 'USB_DM', 4: 'USB_DM', 2: 'GND', 5: '+5V' });
// ESP32 with BT only: ~130 mA average, ~500 mA peak at RF calibration; AP2112K gives 600 mA
add('U2', LCSC.LDO, P1, { 1: '+5V', 3: '+5V', 2: 'GND', 5: '+3V3' }); // EN tied to VIN, pin 4 NC
two('C1', LCSC.C10U, P1, '+5V', 'GND');
two('C2', LCSC.C22U, P1, '+3V3', 'GND');
two('C3', LCSC.C22U, P1, '+3V3', 'GND');
// CH340C at 3.3 V (VCC and V3 tied). TXD/RXD named from the ESP32's side.
add('U4', LCSC.UART, P1, { 1: 'GND', 2: 'ESP_RXD', 3: 'ESP_TXD', 4: '+3V3', 5: 'USB_DP', 6: 'USB_DM',
  13: 'DTR', 14: 'RTS', 16: '+3V3' });
two('C4', LCSC.C100N, P1, '+3V3', 'GND');
// Auto-reset (as DevKitC): DTR/RTS drive EN and IO0 so esptool can flash without buttons
add('Q1', LCSC.NPN, P1, { 1: 'Q1_B', 2: 'RTS', 3: 'ESP_EN' });
two('R3', LCSC.R10K, P1, 'DTR', 'Q1_B');
add('Q2', LCSC.NPN, P1, { 1: 'Q2_B', 2: 'DTR', 3: 'ESP_IO0' });
two('R4', LCSC.R10K, P1, 'RTS', 'Q2_B');

/* ---------------- page 2: ESP32, buttons, LEDs ---------------- */
add('U1', LCSC.ESP32, P2, { 1: 'GND', 15: 'GND', 38: 'GND', 39: 'GND', 2: '+3V3', 3: 'ESP_EN', 25: 'ESP_IO0',
  34: 'ESP_RXD', 35: 'ESP_TXD', 8: 'BTN_PC', 9: 'BTN_PAIR', 10: 'LED_A', 11: 'LED_B' }); // IO32, IO33, IO25, IO26
two('R10', LCSC.R10K, P2, 'ESP_EN', '+3V3');
two('C10', LCSC.C1U, P2, 'ESP_EN', 'GND');
two('R11', LCSC.R10K, P2, 'ESP_IO0', '+3V3');
two('C11', LCSC.C10U, P2, '+3V3', 'GND');
two('C12', LCSC.C100N, P2, '+3V3', 'GND');
add('SW1', LCSC.SW_TALL, P2, { 1: 'BTN_PC', 2: 'GND' });   // under the cover plunger, as rev C
add('SW2', LCSC.SW, P2, { 1: 'BTN_PAIR', 2: 'BTN_PAIR', 3: 'GND', 4: 'GND' });
two('R12', LCSC.R10K, P2, 'BTN_PC', '+3V3');                // IO32/33 have weak internal pull-ups; fit these anyway
two('R13', LCSC.R10K, P2, 'BTN_PAIR', '+3V3');
two('R14', LCSC.R330, P2, 'LED_A', 'LED1_A');
add('LED1', LCSC.LED_G, P2, { 2: 'LED1_A', 1: 'GND' });     // green = PC A active
two('R15', LCSC.R330, P2, 'LED_B', 'LED2_A');
add('LED2', LCSC.LED_B, P2, { 2: 'LED2_A', 1: 'GND' });     // blue = PC B active

module.exports = { LCSC, parts, pages: [P1, P2] };

if (require.main === module) {
  const fs = require('fs');
  const exp = {};
  for (const p of parts) exp[p.ref] = { lcsc: p.lcsc, nets: p.nets };
  fs.writeFileSync(__dirname + '/expected.json', JSON.stringify(exp, null, 1));
  // sanity: every net has at least two pins
  const cnt = {};
  for (const p of parts) for (const n of Object.values(p.nets)) cnt[n] = (cnt[n] || 0) + 1;
  const lone = Object.entries(cnt).filter(([, c]) => c < 2).map(([n]) => n);
  console.log(parts.length, 'parts,', Object.keys(cnt).length, 'nets, single-pin nets:', lone);
}
