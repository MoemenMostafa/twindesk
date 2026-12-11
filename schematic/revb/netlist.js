// Edge KM Switch rev B: hand-reflow build. 29 parts, nothing finer than SOIC-8 / SOT-23-6 / 0805.
// The two RP2040s are Waveshare RP2040-Zero modules (USB-C, crystal, flash, BOOT/RESET on board),
// soldered flat by their castellated edges. Pin numbers are the JLCPCB/LCSC library symbol numbers.
//
// RP2040-Zero symbol (C5350143): 1-9 = GP0-GP8, 10-14 = GP9-GP13, 15 GP14, 16 GP15, 17 GP26,
// 18 GP27, 19 GP28, 20 GP29, 21 3V3, 22 GND, 23 5V (= its USB VBUS, no diode), 24-32 bottom pads
// GP17-GP25, 33 bottom GND. Its own 3.3 V regulator is an RT9013-33 (500 mA).

const LCSC = {
  ZERO: 'C5350143', ESP32: 'C701341', ISO: 'C471590', LDO: 'C51118', PTC: 'C69688',
  USBA: 'C46407', SW: 'C318884', SW_TALL: 'C49274335', LED_G: 'C2297', LED_B: 'C84259',
  C100N: 'C49678', C1U: 'C28323', C10U: 'C15850', C22U: 'C45783',
  R10K: 'C17414', R330: 'C17630', R22: 'C17561', ESD: 'C7519',
};

const PAGE = 'Rev B';
const parts = [];
const add = (ref, lcsc, nets) => parts.push({ ref, lcsc, page: PAGE, nets });
const two = (ref, lcsc, a, b) => add(ref, lcsc, { 1: a, 2: b });

/* power: everything runs from PC 1's USB (RP2040-A's 5V pin is its USB VBUS, no diode).
   No separate power input: a second 5 V source would back-feed PC 1's port through the Zero. */
add('U7', LCSC.LDO, { 1: '+5V', 3: '+5V', 2: 'GND', 5: '+3V3' }); // AP2112K-3.3, 600 mA, for the ESP32 + isolator
two('C20', LCSC.C10U, '+5V', 'GND');
two('C21', LCSC.C22U, '+3V3', 'GND');

/* USB-A host ports: one resettable fuse instead of the power switch; PIO-USB pins wired direct */
two('F1', LCSC.PTC, '+5V', 'VBUS_A'); // 500 mA hold, 1 A trip, shared by both ports
two('C24', LCSC.C22U, 'VBUS_A', 'GND');
add('J4', LCSC.USBA, { 1: 'VBUS_A', 2: 'USBA1_DM', 3: 'USBA1_DP', 4: 'GND', 5: 'GND', 6: 'GND' });
add('J5', LCSC.USBA, { 1: 'VBUS_A', 2: 'USBA2_DM', 3: 'USBA2_DP', 4: 'GND', 5: 'GND', 6: 'GND' });
/* ESD: one USBLC6-2SC6 per port at the socket (1/6 = I/O1, 3/4 = I/O2, flow-through; 5 = VBUS, 2 = GND),
   then 22 ohm series resistors near RP2040-A (edge-rate damping for PIO-USB, limits ESD current into the GPIO) */
add('U8', LCSC.ESD, { 1: 'USBA1_DP', 6: 'USBA1_DP', 3: 'USBA1_DM', 4: 'USBA1_DM', 5: 'VBUS_A', 2: 'GND' });
add('U9', LCSC.ESD, { 1: 'USBA2_DP', 6: 'USBA2_DP', 3: 'USBA2_DM', 4: 'USBA2_DM', 5: 'VBUS_A', 2: 'GND' });
two('R24', LCSC.R22, 'USBA1_DP', 'USBA1_DP_MCU');
two('R25', LCSC.R22, 'USBA1_DM', 'USBA1_DM_MCU');
two('R26', LCSC.R22, 'USBA2_DP', 'USBA2_DP_MCU');
two('R27', LCSC.R22, 'USBA2_DM', 'USBA2_DM_MCU');

/* RP2040-A: USB device to PC 1 through its own USB-C; runs from its own RT9013 (3V3 pin unused). */
add('A1', LCSC.ZERO, {
  23: '+5V', 22: 'GND', 33: 'GND',
  1: 'ESP_RXD', 2: 'ESP_TXD', 3: 'BTN_PAIR', 4: 'BTN_PC', 5: 'ISO_A_TX', 6: 'ISO_A_RX', 7: 'LED_PC1', 8: 'LED_PC2',
  15: 'USBA2_DP_MCU', 16: 'USBA2_DM_MCU', 17: 'USBA1_DP_MCU', 18: 'USBA1_DM_MCU', 19: 'ESP_EN', 20: 'ESP_IO0', // J5 on GP14/15, J4 on GP26/27 (no crossing on the PCB)
});

/* ESP32: UART0 is both the HID link and the flashing port (RP2040-A bridges it to PC 1 over CDC) */
add('U1', LCSC.ESP32, { 1: 'GND', 15: 'GND', 38: 'GND', 39: 'GND', 2: '+3V3', 3: 'ESP_EN', 25: 'ESP_IO0', 34: 'ESP_RXD', 35: 'ESP_TXD' });
two('R20', LCSC.R10K, 'ESP_EN', '+3V3');
two('C43', LCSC.C1U, 'ESP_EN', 'GND');
two('C44', LCSC.C10U, '+3V3', 'GND');
two('C45', LCSC.C100N, '+3V3', 'GND');

/* buttons (RP2040 internal pull-ups) and LEDs */
add('SW1', LCSC.SW_TALL, { 1: 'BTN_PC', 2: 'GND' }); // 6 x 6 x 4.3 mm, under the cover plunger
add('SW2', LCSC.SW, { 1: 'BTN_PAIR', 2: 'BTN_PAIR', 3: 'GND', 4: 'GND' });
two('R22', LCSC.R330, 'LED_PC1', 'LED1_A');
add('LED1', LCSC.LED_G, { 1: 'LED1_A', 2: 'GND' }); // KT-0805G: 1 = anode
two('R23', LCSC.R330, 'LED_PC2', 'LED2_A');
add('LED2', LCSC.LED_B, { 1: 'LED2_A', 2: 'GND' }); // NCD0805B2: 1 = anode

/* isolator: side 1 on GND/+3V3, side 2 on GND_B/+3V3_B (RP2040-B's own regulator) */
add('U6', LCSC.ISO, { 1: '+3V3', 2: 'ISO_A_RX', 3: 'ISO_A_TX', 4: 'GND', 5: 'GND_B', 6: 'ISO_B_RX', 7: 'ISO_B_TX', 8: '+3V3_B' });
two('C46', LCSC.C100N, '+3V3', 'GND');
two('C47', LCSC.C100N, '+3V3_B', 'GND_B');

/* RP2040-B: powered and grounded by PC 2 only, through its own USB-C */
add('A2', LCSC.ZERO, { 21: '+3V3_B', 22: 'GND_B', 33: 'GND_B', 1: 'ISO_B_TX', 2: 'ISO_B_RX' });

module.exports = { LCSC, parts, pages: [PAGE] };

if (require.main === module) {
  const fs = require('fs');
  const exp = {};
  for (const p of parts) exp[p.ref] = { lcsc: p.lcsc, nets: p.nets };
  fs.writeFileSync(__dirname + '/expected.json', JSON.stringify(exp, null, 1));
  console.log(parts.length, 'parts');
}
