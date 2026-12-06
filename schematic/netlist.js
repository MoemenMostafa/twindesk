// Edge KM Switch rev A — netlist used to generate the EasyEDA Pro schematic.
// Every pin listed here gets a short wire and a net label; unlisted pins are marked No-Connect.
// Pin numbers are the JLCPCB/LCSC library symbol numbers.

const LCSC = {
  ESP32: 'C701341', RP2040: 'C2040', FLASH: 'C2843335', XTAL: 'C9002', ISO: 'C471590',
  LDO_A: 'C51118', LDO_B: 'C5446', PSW: 'C212302', ESD: 'C7519', SS34: 'C8678',
  USBC: 'C165948', USBA: 'C46407', SW: 'C318884', SW_TALL: 'C49274335', LED_G: 'C72043', LED_B: 'C72041',
  C100N: 'C307331', C1U: 'C52923', C10U: 'C19702', C22U: 'C45783', C15P: 'C1548',
  R27: 'C25100', R1K: 'C11702', R5K1: 'C25905', R10K: 'C25744', R330: 'C25104', R20K: 'C25765',
};

const P1 = 'Power & USB', P2 = 'RP2040-A & ESP32', P3 = 'RP2040-B (isolated)';
const parts = [];
const add = (ref, lcsc, page, nets) => parts.push({ ref, lcsc, page, nets });
const two = (ref, lcsc, page, a, b) => add(ref, lcsc, page, { 1: a, 2: b });

/* ---------------- page 1: power input, PC 1 port, USB-A ports ---------------- */
// J1: power-only USB-C. 5.1k on each CC asks any charger for plain 5 V.
add('J1', LCSC.USBC, P1, { A1B12: 'GND', B1A12: 'GND', A4B9: 'VBUS_PWR', B4A9: 'VBUS_PWR', A5: 'CC1_PWR', B5: 'CC2_PWR', 1: 'GND', 2: 'GND', 3: 'GND', 4: 'GND' });
two('R1', LCSC.R5K1, P1, 'CC1_PWR', 'GND');
two('R2', LCSC.R5K1, P1, 'CC2_PWR', 'GND');
// J2: PC 1 (data + power)
add('J2', LCSC.USBC, P1, { A1B12: 'GND', B1A12: 'GND', A4B9: 'VBUS_PC1', B4A9: 'VBUS_PC1', A5: 'CC1_PC1', B5: 'CC2_PC1',
  A6: 'PC1_DP', B6: 'PC1_DP', A7: 'PC1_DM', B7: 'PC1_DM', 1: 'GND', 2: 'GND', 3: 'GND', 4: 'GND' });
two('R3', LCSC.R5K1, P1, 'CC1_PC1', 'GND');
two('R4', LCSC.R5K1, P1, 'CC2_PC1', 'GND');
add('U11', LCSC.ESD, P1, { 1: 'PC1_DP', 6: 'PC1_DP', 3: 'PC1_DM', 4: 'PC1_DM', 2: 'GND', 5: 'VBUS_PC1' });
// diode OR: whichever of PWR / PC 1 is higher feeds +5V; neither can back-feed the other
add('D1', LCSC.SS34, P1, { 2: 'VBUS_PWR', 1: '+5V' });
add('D2', LCSC.SS34, P1, { 2: 'VBUS_PC1', 1: '+5V' });
// 3.3 V for side A (ESP32 peaks ~500 mA during RF calibration)
add('U7', LCSC.LDO_A, P1, { 1: '+5V', 3: '+5V', 2: 'GND', 5: '+3V3' }); // AP2112K-3.3: 600 mA, 250 mV dropout; EN tied to VIN, pin 4 NC
two('C20', LCSC.C10U, P1, '+5V', 'GND');
two('C21', LCSC.C22U, P1, '+3V3', 'GND');
two('C22', LCSC.C22U, P1, '+3V3', 'GND');
// USB-A power switch, ~1 A limit shared by both ports. Check RLIM against the AP2553 datasheet table.
add('U9', LCSC.PSW, P1, { 1: '+5V', 2: 'GND', 3: 'VBUS_EN', 4: 'VBUS_FLT', 5: 'ILIM', 6: 'VBUS_A' });
two('R5', LCSC.R20K, P1, 'ILIM', 'GND');
two('R6', LCSC.R10K, P1, 'VBUS_FLT', '+3V3');
two('C23', LCSC.C1U, P1, '+5V', 'GND');
two('C24', LCSC.C22U, P1, 'VBUS_A', 'GND');
two('C25', LCSC.C22U, P1, 'VBUS_A', 'GND');
// USB-A ports (host, via PIO-USB)
add('J4', LCSC.USBA, P1, { 1: 'VBUS_A', 2: 'USBA1_DM', 3: 'USBA1_DP', 4: 'GND', 5: 'GND', 6: 'GND' });
add('J5', LCSC.USBA, P1, { 1: 'VBUS_A', 2: 'USBA2_DM', 3: 'USBA2_DP', 4: 'GND', 5: 'GND', 6: 'GND' });
add('U10', LCSC.ESD, P1, { 1: 'USBA1_DP', 6: 'USBA1_DP', 3: 'USBA1_DM', 4: 'USBA1_DM', 2: 'GND', 5: 'VBUS_A' });
add('U13', LCSC.ESD, P1, { 1: 'USBA2_DP', 6: 'USBA2_DP', 3: 'USBA2_DM', 4: 'USBA2_DM', 2: 'GND', 5: 'VBUS_A' });

/* ---------------- RP2040 core circuit, used for both sides ---------------- */
function rp2040(sfx, page, v33, gnd, refs, gpio) {
  const n = s => s + '_' + sfx;
  const nets = { 57: gnd, 19: gnd,
    1: v33, 10: v33, 22: v33, 33: v33, 42: v33, 49: v33, 44: v33, 43: v33, 48: v33,
    23: n('1V1'), 50: n('1V1'), 45: n('1V1'),
    20: n('XIN'), 21: n('XOUT'), 26: n('RUN'),
    47: n('USB_DP'), 46: n('USB_DM'),
    56: n('QSPI_SS'), 53: n('QSPI_SD0'), 55: n('QSPI_SD1'), 54: n('QSPI_SD2'), 51: n('QSPI_SD3'), 52: n('QSPI_SCLK'),
    24: n('SWCLK'), 25: n('SWDIO') };
  Object.assign(nets, gpio);
  add(refs.u, LCSC.RP2040, page, nets);
  // flash
  add(refs.flash, LCSC.FLASH, page, { 1: n('QSPI_SS'), 2: n('QSPI_SD1'), 3: n('QSPI_SD2'), 4: gnd, 5: n('QSPI_SD0'), 6: n('QSPI_SCLK'), 7: n('QSPI_SD3'), 8: v33, 9: gnd });
  two(refs.r[0], LCSC.R10K, page, n('QSPI_SS'), v33);
  // BOOTSEL: pulls flash CS low through 1k while held at reset
  two(refs.r[1], LCSC.R1K, page, n('QSPI_SS'), n('BOOT'));
  add(refs.boot, LCSC.SW, page, { 1: n('BOOT'), 2: n('BOOT'), 3: gnd, 4: gnd });
  add(refs.reset, LCSC.SW, page, { 1: n('RUN'), 2: n('RUN'), 3: gnd, 4: gnd });
  two(refs.r[2], LCSC.R10K, page, n('RUN'), v33);
  // 12 MHz crystal
  add(refs.xtal, LCSC.XTAL, page, { 1: n('XIN'), 3: n('XOSC'), 2: gnd, 4: gnd });
  two(refs.r[3], LCSC.R1K, page, n('XOUT'), n('XOSC'));
  two(refs.c[0], LCSC.C15P, page, n('XIN'), gnd);
  two(refs.c[1], LCSC.C15P, page, n('XOSC'), gnd);
  // USB series resistors
  two(refs.r[4], LCSC.R27, page, n('USB_DP'), refs.usbdp);
  two(refs.r[5], LCSC.R27, page, n('USB_DM'), refs.usbdm);
  // decoupling: one 100 nF per IOVDD pin + flash, 1 uF on VREG in/out, 100 nF on DVDD
  for (let i = 0; i < 7; i++) two(refs.c[2 + i], LCSC.C100N, page, v33, gnd);
  two(refs.c[9], LCSC.C1U, page, v33, gnd);
  two(refs.c[10], LCSC.C1U, page, n('1V1'), gnd);
  two(refs.c[11], LCSC.C100N, page, n('1V1'), gnd);
  two(refs.c[12], LCSC.C100N, page, n('1V1'), gnd);
}

/* ---------------- page 2: RP2040-A, ESP32, LEDs, buttons ---------------- */
rp2040('A', P2, '+3V3', 'GND',
  { u: 'U2', flash: 'U3', xtal: 'Y1', boot: 'SW3', reset: 'SW4', usbdp: 'PC1_DP', usbdm: 'PC1_DM',
    r: ['R10', 'R11', 'R12', 'R13', 'R14', 'R15'],
    c: ['C30', 'C31', 'C32', 'C33', 'C34', 'C35', 'C36', 'C37', 'C38', 'C39', 'C40', 'C41', 'C42'] },
  { 2: 'ESP_RXD', 3: 'ESP_TXD', 4: 'BTN_PAIR', 5: 'BTN_PC', 6: 'ISO_A_TX', 7: 'ISO_A_RX', 8: 'LED_PC1', 9: 'LED_PC2',
    27: 'PIO1_DP', 28: 'PIO1_DM', 29: 'PIO2_DP', 30: 'PIO2_DM', 31: 'ESP_EN', 32: 'ESP_IO0',
    38: 'VBUS_EN', 39: 'VBUS_FLT' });
// PIO-USB series resistors to the USB-A ports
two('R16', LCSC.R27, P2, 'PIO1_DP', 'USBA1_DP');
two('R17', LCSC.R27, P2, 'PIO1_DM', 'USBA1_DM');
two('R18', LCSC.R27, P2, 'PIO2_DP', 'USBA2_DP');
two('R19', LCSC.R27, P2, 'PIO2_DM', 'USBA2_DM');
// ESP32: UART0 is both the HID link and the flashing port (RP2040-A bridges it to PC 1 over CDC)
add('U1', LCSC.ESP32, P2, { 1: 'GND', 15: 'GND', 38: 'GND', 39: 'GND', 2: '+3V3', 3: 'ESP_EN', 25: 'ESP_IO0', 34: 'ESP_RXD', 35: 'ESP_TXD' });
two('R20', LCSC.R10K, P2, 'ESP_EN', '+3V3');
two('C43', LCSC.C1U, P2, 'ESP_EN', 'GND');
two('R21', LCSC.R10K, P2, 'ESP_IO0', '+3V3');
two('C44', LCSC.C10U, P2, '+3V3', 'GND');
two('C45', LCSC.C100N, P2, '+3V3', 'GND');
// buttons and LEDs
add('SW1', LCSC.SW_TALL, P2, { 1: 'BTN_PC', 2: 'GND' }); // 6 x 6 x 4.3 mm, under the cover plunger
add('SW2', LCSC.SW, P2, { 1: 'BTN_PAIR', 2: 'BTN_PAIR', 3: 'GND', 4: 'GND' });
two('R22', LCSC.R330, P2, 'LED_PC1', 'LED1_A');
add('LED1', LCSC.LED_G, P2, { 2: 'LED1_A', 1: 'GND' });
two('R23', LCSC.R330, P2, 'LED_PC2', 'LED2_A');
add('LED2', LCSC.LED_B, P2, { 2: 'LED2_A', 1: 'GND' });
// isolator: side 1 on GND/+3V3, side 2 on GND_B/+3V3_B
add('U6', LCSC.ISO, P2, { 1: '+3V3', 2: 'ISO_A_RX', 3: 'ISO_A_TX', 4: 'GND', 5: 'GND_B', 6: 'ISO_B_RX', 7: 'ISO_B_TX', 8: '+3V3_B' });
two('C46', LCSC.C100N, P2, '+3V3', 'GND');
two('C47', LCSC.C100N, P2, '+3V3_B', 'GND_B');

/* ---------------- page 3: side B, powered and grounded by PC 2 only ---------------- */
add('J3', LCSC.USBC, P3, { A1B12: 'GND_B', B1A12: 'GND_B', A4B9: 'VBUS_B', B4A9: 'VBUS_B', A5: 'CC1_B', B5: 'CC2_B',
  A6: 'PC2_DP', B6: 'PC2_DP', A7: 'PC2_DM', B7: 'PC2_DM', 1: 'GND_B', 2: 'GND_B', 3: 'GND_B', 4: 'GND_B' });
two('R30', LCSC.R5K1, P3, 'CC1_B', 'GND_B');
two('R31', LCSC.R5K1, P3, 'CC2_B', 'GND_B');
add('U12', LCSC.ESD, P3, { 1: 'PC2_DP', 6: 'PC2_DP', 3: 'PC2_DM', 4: 'PC2_DM', 2: 'GND_B', 5: 'VBUS_B' });
add('U8', LCSC.LDO_B, P3, { 3: 'VBUS_B', 2: '+3V3_B', 1: 'GND_B' });
two('C50', LCSC.C1U, P3, 'VBUS_B', 'GND_B');
two('C51', LCSC.C10U, P3, '+3V3_B', 'GND_B');
rp2040('B', P3, '+3V3_B', 'GND_B',
  { u: 'U4', flash: 'U5', xtal: 'Y2', boot: 'SW5', reset: 'SW6', usbdp: 'PC2_DP', usbdm: 'PC2_DM',
    r: ['R32', 'R33', 'R34', 'R35', 'R36', 'R37'],
    c: ['C52', 'C53', 'C54', 'C55', 'C56', 'C57', 'C58', 'C59', 'C60', 'C61', 'C62', 'C63', 'C64'] },
  { 2: 'ISO_B_TX', 3: 'ISO_B_RX' });

module.exports = { LCSC, parts, pages: [P1, P2, P3] };
