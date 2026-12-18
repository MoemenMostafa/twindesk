// Twindesk rev D DIY carrier, PCB1: outline with the antenna cut-outs, 4 M2.5 holes, placement,
// silkscreen, hand-routed tracks, GND pours on both sides, then docs/revd-diy/board.json for the case.
// Runs inside EasyEDA Pro (easyeda MCP: invoke --code-file schematic/revd-diy/place.pcb.js).
// Args (all optional): { board: '/abs/docs/revd-diy/board.json' } writes board.json from the placed pads;
//   drc: true runs the PCB editor's DRC and counts ratlines; gerber: '/abs/....zip' exports the Gerbers;
//   renders: '/abs/dir' saves top.png and bottom.png of the canvas.
// Safe to re-run: it deletes its own tracks, vias, pours, regions, outline, cut-out, holes and texts first.
// Header geometry checked by the owner with calipers: C3-Zero 2026-12-17, DevKitC (a clone) 2026-12-18.
//
// Units: mm in this file, origin at the board's bottom-left corner, +y towards the back edge.
// EasyEDA works in mil with y up; mil() converts.
//
// ---- Board-level numbers and where they come from ----
// DevKitC V4 (netlist.js header, Espressif dimension drawing): pitch 2.54, rows 25.40 apart, PCB 27.94 x 48.26,
//   pin 1 1.30 mm from the antenna-end PCB edge, antenna 6.04 mm past that edge. Antenna points -x (left edge).
// DevKitC clone, owner's caliper 2026-12-18 (AZ-Delivery style, the kind most buyers get): rows 25.40 (26.0 outside /
//   24.8 inside), PCB 27.9 x 55.1 with no overhang, pin 1 edge 3.9 from the antenna-end PCB edge (centre ~4.2). Its
//   USB end reaches 50.9 past pin 1 (Espressif's: 46.96), so the C3-Zero sits SH = 3 mm further right than in the first
//   draft and the board is 3 mm wider. The board leaves room for both kinds (DK.x0 .. DK.x1).
// C3-Zero, owner's caliper (0.1 mm resolution, 2026-12-17) on a real Waveshare board: pitch 2.54, rows 15.24 apart
//   (pins drop into breadboard columns b and f), PCB 18.0 x 23.8 (Waveshare's drawing says 23.50; the extra 0.3 mm is at
//   the antenna end), PCB 1.6 thick, pin 1 edge 1.3 mm from the USB-C end (centre 1.6, drawing 1.59).
//   USB-C points +y (back edge), antenna end points -y. USB-C face 1.7 mm past the PCB end; USB-C top 4.8 mm above
//   the PCB underside (shell 3.2). BOOT button centre 3.8 mm from the pins 1-9 edge, 10.8 mm from the USB-C end,
//   its top 4.1 mm above the PCB underside (2.5 above the top face). Male header plastic 2.5.
// USB-C 1.5 mm past the carrier edge, as rev C's sockets.
const PCB_UUID = '7bec4aa39d24da7e';
const args = (typeof __CLI__ !== 'undefined' && __CLI__.args) || {};
const MIL = 1 / 0.0254;
const mil = v => v * MIL;
const log = [];

const SH = 3;                                           // extra width for the longer DevKit clones (2026-12-18)
const W = 82 + SH, D = 40;
const DK = { pin1x: 8.34, rowF: 11.8, rowB: 37.2 };      // J1 = front row (3V3 ... 5V), J2 = back row (GND ... CLK)
DK.edge = +(DK.pin1x - 1.30).toFixed(2);                // 7.04: antenna-end edge of the DevKit PCB
DK.tip = +(DK.edge - 6.04).toFixed(2);                  // 1.00: antenna tip
DK.usb = +(DK.edge + 48.26).toFixed(2);                 // 55.30: micro-USB end (Espressif)
DK.cloneEdge = +(DK.pin1x - 4.2).toFixed(2);            // 4.14: antenna-end PCB edge of the measured clone
DK.cloneUsb = +(DK.cloneEdge + 55.1).toFixed(2);        // 59.24: its micro-USB end
DK.x0 = Math.min(DK.edge, DK.cloneEdge); DK.x1 = Math.max(DK.usb, DK.cloneUsb); // PCB footprint covering both
DK.cy = (DK.rowF + DK.rowB) / 2;                        // 24.5
const USBC_OVERHANG = 1.05, USBC_PAST_C3 = 1.25;
const C3 = { xL: 59.38 + SH, xR: 74.62 + SH };          // J3 = pins 1-9 (left), J4 = pins 18-10 (right)
C3.cx = (C3.xL + C3.xR) / 2;                            // 70.0
C3.x0 = C3.cx - 9; C3.x1 = C3.cx + 9;                   // 61.0 .. 79.0 (1.76 mm clear of the clone's USB end)
C3.usbEnd = +(D + USBC_OVERHANG - USBC_PAST_C3).toFixed(2); // 39.8
C3.pin1y = +(C3.usbEnd - 1.59).toFixed(2);              // 38.21
const C3_LEN = 23.8;                                    // measured; Waveshare's drawing says 23.50
C3.antEnd = +(C3.usbEnd - C3_LEN).toFixed(2);           // 16.0
const C3_BOOT = { dx: 3.8, dy: 10.8 };                  // from the pins 1-9 edge / from the USB-C end

// Antenna cut-outs. DevKit: edge notch under the 6.04 mm overhang plus 3 mm of the module, module 18 wide (+-9.5).
const NOTCH = { x0: 0, x1: 10, y0: DK.cy - 9.5, y1: DK.cy + 9.5 };          // 0..10 x 15..34
// C3: closed slot under the antenna end (antenna band ~19.5-23.8 mm from the USB-C end), between the header rows,
// reaching 4.8 mm past the C3's end. Closed (not open to the front edge) so U0TX_C can pass south of it.
const SLOT = { x0: C3.cx - 5.8, x1: C3.cx + 5.8, y0: 11.5, y1: 21.5 };      // 64.2..75.8 x 11.5..21.5
const HOLES = [[3.2, 3.2], [W - 3.2, 3.2], [3.2, D - 3.2], [W - 3.2, D - 3.2]];
const HOLE_D = 2.7, HOLE_KEEP = 3.0;                    // M2.5 clearance hole, copper keep-out radius (screw head)

// ---- Placement: target pad positions (pad A, pad B); rotation is found by trying 0/90/180/270 ----
const R_SIG = 0.25, R_PWR = 0.8, R_5V = 0.4, R_PAD = 0.3;   // R_5V fits between J4's pads; R_PAD into U1's 0.65 mm pitch
const VIA_5V = [[81.2, 12.0], [60.9, 10.5]];
const J1 = n => [+(DK.pin1x + (n - 1) * 2.54).toFixed(2), DK.rowF];
const J2 = n => [+(DK.pin1x + (n - 1) * 2.54).toFixed(2), DK.rowB];
const J3 = n => [C3.xL, +(C3.pin1y - (n - 1) * 2.54).toFixed(2)];
const J4 = n => [C3.xR, +(C3.pin1y - (n - 1) * 2.54).toFixed(2)];
const PLACE = {
  J1: ['1', J1(1), '19', J1(19)],
  J2: ['1', J2(1), '19', J2(19)],
  J3: ['1', J3(1), '9', J3(9)],
  J4: ['1', J4(1), '9', J4(9)],
  // front strip: R1 under D1 (PC 1, green), R2 under D2 (PC 2, blue), SW1 to their right
  R1: ['1', [13.75, 2.4], '2', [24.25, 2.4]],
  D1: ['1', [24.25, 6.8], '2', [26.79, 6.8]],             // pad 1 = anode (LED1_A), flat (cathode) on the right
  R2: ['1', [27.25, 2.4], '2', [37.75, 2.4]],
  D2: ['1', [37.75, 6.8], '2', [40.29, 6.8]],
  SW1: ['1', [46.75, 7.65], '2', [53.25, 7.65]],          // pads 1-2 ESP_IO0 (back), 3-4 GND (front)
  // under the DevKit (11 mm of clearance): series resistors, and the 5 V ideal diode next to the DevKit's 5V pin
  R3: ['1', [29.0, 33.0], '2', [18.5, 33.0]],
  R4: ['1', [15.96, 29.5], '2', [26.46, 29.5]],
  // U1 LM66100 (SC-70-6, JLCPCB-assembled): pads 1-3 in the right column going up (VIN, GND, CE), 6-4 in the left
  // (VOUT, ST, N/C); C1 (0603) on VIN.
  U1: ['1', [59.2, 12.6], '3', [59.2, 13.9]],
  C1: ['1', [60.9, 11.5], '2', [60.9, 12.9]],
};

// ---- Tracks: [net, layer (1 top, 2 bottom), width, points]; 'J1.9' = that pad's centre ----
// Every signal stays on one layer, so no signal vias. Top: LEDs, UART0 pairs, ESP_IO0 to J2, power.
// Bottom: km_proto link pair, ESP_EN, button to C3 GPIO4.
const TRACKS = [
  ['LED1_A', 1, R_SIG, ['R1.2', 'D1.1']],
  ['LED2_A', 1, R_SIG, ['R2.2', 'D2.1']],
  ['LED_PC1', 1, R_SIG, ['J1.9', [28.66, 9.6], [13.75, 9.6], 'R1.1']],
  ['LED_PC2', 1, R_SIG, ['J1.10', [31.2, 8.5], [27.25, 4.55], 'R2.1']],
  ['U0RX_E', 1, R_SIG, ['J2.5', 'R3.2']],
  ['U0TX_E', 1, R_SIG, ['J2.4', 'R4.1']],
  ['U0RX_C', 1, R_SIG, ['R3.1', [42.5, 19.5], [60.77, 19.5], 'J3.9']],
  ['U0TX_C', 1, R_SIG, ['R4.2', [42.63, 13.33], [42.63, 9.6], [79.5, 9.6], [79.5, 17.89], 'J4.9']],
  ['ESP_IO0', 1, R_SIG, ['J2.14', [41.36, 35.0], [54.36, 22.0], [60.81, 22.0], 'J3.8']],
  // 5 V: the C3's 5V pin (J3.1, back) reaches U1 by the board's right side, round every signal that runs from the
  // DevKit to the C3 (the old through-hole diode jumped them). Top through the C3's J4 column (between J4.2 and J4.3),
  // down the right edge, bottom along the front under the C3's antenna slot, top again at U1.
  ['+5V', 1, R_5V, ['J3.1', [63.9, 36.7], [66.2, 34.4], [79.4, 34.4], [81.2, 32.6], [81.2, 12.0]]],
  ['+5V', 2, R_5V, [[81.2, 12.0], [79.7, 10.5], [60.9, 10.5]]],
  ['+5V', 1, R_5V, [[60.9, 10.5], 'C1.1']],
  ['+5V', 1, R_PAD, ['C1.1', [59.2, 11.5], 'U1.1']],
  ['+5V_DK', 1, R_PAD, ['U1.6', [55.9, 12.6]]],
  ['+5V_DK', 1, R_PWR, [[55.9, 12.6], 'J1.19']],
  ['+5V_DK', 1, R_SIG, ['U1.3', [59.2, 15.3], [55.9, 15.3], [55.9, 12.6]]],   // CE to VOUT, round the N/C and ST pads
  ['GND', 1, R_PAD, ['U1.5', 'U1.2', 'C1.2']],                                 // ST to GND under the body, then C1
  ['ESP_IO0', 2, R_SIG, ['SW1.1', 'SW1.2', [56.4, 10.8], [56.4, 18.9], [57.93, 20.43], 'J3.8']],
  ['ESP_EN', 2, R_SIG, ['J1.2', [10.88, 9.6], [45.17, 9.6], [45.17, 21.5], [46.64, 22.97], 'J3.7']],
  ['LINK_E2C', 2, R_SIG, ['J1.12', [36.28, 26.78], [64.0, 26.78], [72.89, 35.67], 'J4.2']],
  ['LINK_C2E', 2, R_SIG, ['J1.11', [33.74, 29.32], [64.0, 29.32], [72.89, 38.21], 'J4.1']],
];
// GND stitching vias (0.3 mm hole, 0.6 mm pad), each clear of every track and pad on both layers.
const VIAS = [[8, 7], [20, 6.5], [34, 4.6], [44, 5], [60.5, 2], [71, 6], [83, 12], [83, 25], [82.5, 29.5],
  [13, 20], [13, 33.5], [22, 22], [30, 16], [39.5, 20], [40, 32.5], [47, 24.5], [59.5, 32], [62.3, 13.6],
  [69, 24], [73, 30], [67, 37.5], [36, 34], [25, 36]];

// ---- Silkscreen ----
const TXT = 1.0, MOD = 1.3, TXW = 0.15;           // MOD: the module names (owner 2026-12-15: larger than the 1.0 labels)
const TEXTS = [ // [text, x, y, size, align (5 centre, 2 left-middle, 8 right-middle), rotation]
  ['Twindesk rev D DIY', 31.5, 27.0, 1.5, 5, 0],
  ['Espressif ESP32-DevKitC V4', 31.5, 24.4, MOD, 5, 0],
  ['(38 pins, WROOM-32E)', 31.5, 22.6, MOD, 5, 0],
  ['<- ANTENNA END', 17.5, 14.4, TXT, 2, 0],
  ['USB END ->', 50.6, 14.4, TXT, 8, 0],
  ['ANTENNA', 11.6, DK.cy, TXT, 5, 90],
  ['Waveshare', C3.cx, 33.4, MOD, 5, 0],
  ['ESP32-C3-Zero', C3.cx, 31.6, MOD, 5, 0],
  ['not C3 SuperMini', C3.cx, 29.8, TXT, 5, 0],
  ['^ USB-C END ^', C3.cx, 37.4, TXT, 5, 0],
  ['ANTENNA', C3.cx, 22.6, 0.8, 5, 0],
  ['PC 1', 21.7, 6.8, TXT, 8, 0],
  ['PC 2', 36.5, 6.8, TXT, 8, 0],
  ['BUTTON', 55.0, 5.4, TXT, 2, 0],
  ['330', 19.0, 2.4, 0.8, 5, 0],
  ['330', 32.5, 2.4, 0.8, 5, 0],
  ['330', 23.75, 33.0, 0.8, 5, 0],
  ['1k', 21.21, 29.5, 0.8, 5, 0],
  ['green', 25.52, 9.3, 0.8, 5, 0],
  ['blue', 39.02, 9.3, 0.8, 5, 0],
];
// Bottom silk (CERN-OHL-S-2.0 section 4.3: the Source Location on the product; owner 2026-12-15)
const BOTTOM_TEXTS = [
  ['Twindesk rev D DIY carrier', W / 2, 26.0, 1.5],
  ['Source: github.com/MoemenMostafa/twindesk', W / 2, 22.5, 1.2],
  ['Licence: CERN-OHL-S-2.0', W / 2, 20.0, 1.2],
];
// Designator positions [x, y, rotation]
const DESIG = {
  J1: [5.3, DK.rowF, 90], J2: [12.0, DK.rowB + 2.0, 0], J3: [C3.xL - 1.9, 33.1, 90], J4: [C3.xR + 1.9, 28.0, 90],
  R1: [13.75, 4.4, 0], R2: [27.25, 0.9, 0], R3: [29.0, 34.9, 0], R4: [15.96, 27.6, 0],
  D1: [25.52, 4.4, 0], D2: [39.02, 4.4, 0], U1: [58.1, 16.4, 0], C1: [62.6, 11.5, 90], SW1: [50.0, 1.0, 0],
};
// Board outlines on silk: DevKit PCB and C3-Zero PCB (the carrier's top view of where each board sits).
// Open paths; the DevKit's left edge stops 0.2 mm short of the antenna notch. The DevKit outline spans both kinds of
// board (Espressif's and the longer clones), so it runs from the clone's antenna-end edge to the clone's USB end.
const SILK_PATHS = [
  [[DK.x0, NOTCH.y0 - 0.2], [DK.x0, DK.cy - 13.97], [DK.x1, DK.cy - 13.97], [DK.x1, DK.cy + 13.97], [DK.x0, DK.cy + 13.97], [DK.x0, NOTCH.y1 + 0.2]],
  [[C3.x0, C3.antEnd], [C3.x1, C3.antEnd], [C3.x1, C3.usbEnd], [C3.x0, C3.usbEnd], [C3.x0, C3.antEnd]],
];

// ===================================================================================================
const P = arr => eda.pcb_MathPolygon.createPolygon(arr);
const polyMM = pts => { const a = []; pts.forEach(([x, y], i) => { a.push(mil(x), mil(y)); if (i === 0) a.push('L'); }); a.push(mil(pts[0][0]), mil(pts[0][1])); return P(a); };
const rectPts = (x0, y0, x1, y1) => [[x0, y0], [x1, y0], [x1, y1], [x0, y1]];

const tab = await eda.dmt_EditorControl.openDocument(PCB_UUID);
await eda.dmt_EditorControl.waitForDocumentReady(tab);

// ---- clear what this script draws ----
for (const cls of ['pcb_PrimitiveLine', 'pcb_PrimitiveVia', 'pcb_PrimitivePour', 'pcb_PrimitiveRegion', 'pcb_PrimitivePolyline', 'pcb_PrimitiveString', 'pcb_PrimitiveFill', 'pcb_PrimitiveArc']) {
  const ids = await eda[cls].getAllPrimitiveId();
  if (ids && ids.length) await eda[cls].delete(ids);
}
{
  const pads = await eda.pcb_PrimitivePad.getAll();
  const mine = pads.filter(p => String(p.getState_PadNumber()).startsWith('MH')).map(p => p.getState_PrimitiveId());
  if (mine.length) await eda.pcb_PrimitivePad.delete(mine);
}

// ---- outline (DevKit antenna notch at the left edge), C3 antenna slot, holes, keep-outs ----
const OUTLINE = [[0, 0], [W, 0], [W, D], [0, D], [0, NOTCH.y1], [NOTCH.x1, NOTCH.y1], [NOTCH.x1, NOTCH.y0], [0, NOTCH.y0]];
await eda.pcb_PrimitivePolyline.create('', 11, polyMM(OUTLINE), mil(0.15));
await eda.pcb_PrimitiveFill.create(12, polyMM(rectPts(SLOT.x0, SLOT.y0, SLOT.x1, SLOT.y1)), '', 0, mil(0.15));
for (let i = 0; i < HOLES.length; i++) {
  const [x, y] = HOLES[i];
  await eda.pcb_PrimitivePad.create(12, 'MH' + (i + 1), mil(x), mil(y), 0, ['ELLIPSE', mil(HOLE_D), mil(HOLE_D)], '', ['ROUND', mil(HOLE_D)], 0, 0, 0, false, 0);
  const ring = []; for (let k = 0; k < 24; k++) { const a = (k / 24) * 2 * Math.PI; ring.push([x + HOLE_KEEP * Math.cos(a), y + HOLE_KEEP * Math.sin(a)]); }
  await eda.pcb_PrimitiveRegion.create(12, polyMM(ring), [5, 6, 7], 'HOLE_KEEPOUT_' + (i + 1), mil(0.1));
}
// no pour within 1 mm of either antenna cut-out
await eda.pcb_PrimitiveRegion.create(12, polyMM(rectPts(0, NOTCH.y0 - 1, NOTCH.x1 + 1, NOTCH.y1 + 1)), [6, 7], 'ANTENNA_DEVKIT', mil(0.1));
await eda.pcb_PrimitiveRegion.create(12, polyMM(rectPts(SLOT.x0 - 1, SLOT.y0 - 1, SLOT.x1 + 1, SLOT.y1 + 1)), [6, 7], 'ANTENNA_C3', mil(0.1));

// ---- placement ----
const comps = await eda.pcb_PrimitiveComponent.getAll();
const byRef = {}; for (const c of comps) byRef[c.getState_Designator()] = c;
const padsOf = async id => { const o = {}; for (const p of await eda.pcb_PrimitiveComponent.getAllPinsByPrimitiveId(id)) o[p.getState_PadNumber()] = { x: p.getState_X() / MIL, y: p.getState_Y() / MIL, net: p.getState_Net() }; return o; };
const PADS = {};
for (const [ref, [pa, ta, pb, tb]] of Object.entries(PLACE)) {
  const c = byRef[ref]; if (!c) { log.push(ref + ' missing'); continue; }
  const id = c.getState_PrimitiveId();
  const want = [tb[0] - ta[0], tb[1] - ta[1]];
  let ok = false;
  for (const r of [0, 90, 180, 270]) {
    await eda.pcb_PrimitiveComponent.modify(id, { rotation: r, layer: 1 });
    const pd = await padsOf(id);
    const v = [pd[pb].x - pd[pa].x, pd[pb].y - pd[pa].y];
    if (Math.hypot(v[0] - want[0], v[1] - want[1]) < 0.05) {
      const cc = await eda.pcb_PrimitiveComponent.get(id);
      await eda.pcb_PrimitiveComponent.modify(id, { x: cc.getState_X() + mil(ta[0] - pd[pa].x), y: cc.getState_Y() + mil(ta[1] - pd[pa].y) });
      ok = true; break;
    }
  }
  if (!ok) log.push(ref + ': no rotation gives pad ' + pa + '->' + pb + ' = ' + want.join(','));
  PADS[ref] = await padsOf(id);
  for (const [pn, t] of [[pa, ta], [pb, tb]]) {
    const q = PADS[ref][pn];
    if (Math.hypot(q.x - t[0], q.y - t[1]) > 0.01) log.push(`${ref}.${pn} at ${q.x.toFixed(3)},${q.y.toFixed(3)} want ${t}`);
  }
}

// ---- silkscreen ----
const attrs = await eda.pcb_PrimitiveAttribute.getAll();
for (const a of attrs) {
  if (a.getState_Key() !== 'Designator' || !a.getState_ValueVisible()) continue;
  const comp = comps.find(c => c.getState_PrimitiveId() === a.getState_ParentPrimitiveId());
  const pos = comp && DESIG[comp.getState_Designator()];
  if (!pos) continue;
  await eda.pcb_PrimitiveAttribute.modify(a.getState_PrimitiveId(), { x: mil(pos[0]), y: mil(pos[1]), rotation: pos[2], alignMode: 5, fontSize: mil(TXT), lineWidth: mil(TXW) });
}
for (const [text, x, y, size, align, rot] of TEXTS)
  await eda.pcb_PrimitiveString.create(3, mil(x), mil(y), text, 'default', mil(size), mil(TXW), align, rot, false, 0, false, false);
for (const [text, x, y, size] of BOTTOM_TEXTS)   // bottom silk: EasyEDA mirrors bottom-layer text itself (mirror flag false)
  await eda.pcb_PrimitiveString.create(4, mil(x), mil(y), text, 'default', mil(size), mil(TXW), 5, 0, false, 0, false, false);
for (const pts of SILK_PATHS) {
  const a = []; pts.forEach(([x, y], i) => { a.push(mil(x), mil(y)); if (i === 0) a.push('L'); });
  await eda.pcb_PrimitivePolyline.create('', 3, P(a), mil(TXW));
}

// ---- tracks ----
// Signal vias first: EasyEDA joins a via only to tracks drawn after it (drawn before, DRC reports "No Connection").
for (const [x, y] of VIA_5V) await eda.pcb_PrimitiveVia.create('+5V', mil(x), mil(y), mil(0.3), mil(0.6));
const at = s => { if (Array.isArray(s)) return s; const [ref, pn] = s.split('.'); const q = PADS[ref] && PADS[ref][pn]; if (!q) throw new Error('no pad ' + s); return [q.x, q.y]; };
for (const [net, layer, w, pts] of TRACKS) {
  for (const s of pts) if (!Array.isArray(s)) { const [ref, pn] = s.split('.'); if (PADS[ref][pn].net !== net) log.push(`${s} is ${PADS[ref][pn].net}, track says ${net}`); }
  for (let i = 0; i + 1 < pts.length; i++) {
    const [ax, ay] = at(pts[i]), [bx, by] = at(pts[i + 1]);
    await eda.pcb_PrimitiveLine.create(net, layer, mil(ax), mil(ay), mil(bx), mil(by), mil(w));
  }
}
for (const [x, y] of VIAS) await eda.pcb_PrimitiveVia.create('GND', mil(x), mil(y), mil(0.3), mil(0.6));

// ---- GND pours, both sides ----
await eda.pcb_PrimitivePour.create('GND', 1, polyMM(OUTLINE), 'solid', false, 'GND_TOP', 0, mil(0.25), false);
await eda.pcb_PrimitivePour.create('GND', 2, polyMM(OUTLINE), 'solid', false, 'GND_BOTTOM', 0, mil(0.25), false);
await eda.pcb_PrimitivePour.rebuildAllCopperRegions();
await eda.pcb_Document.save();

// ---- board.json for the case (Task 6), from the placed pads ----
const r2 = v => +v.toFixed(2);
const sw = PADS.SW1, d1 = PADS.D1, d2 = PADS.D2;
const swX = (sw['1'].x + sw['2'].x + sw['3'].x + sw['4'].x) / 4, swY = (sw['1'].y + sw['2'].y + sw['3'].y + sw['4'].y) / 4;
const c3x0 = (PADS.J3['1'].x + PADS.J4['1'].x) / 2 - 9, c3top = PADS.J3['1'].y + 1.59;
// z from the carrier's top face. Female header insulator 8.5 (C2897372 / C319202 datasheets) + male header
// plastic 2.5 (standard 2.54 mm pin header that comes with the boards) = 11.0 to the underside of each dev board.
const Z_BOARD = 8.5 + 2.5, C3_T = 1.6, USBC_H = 3.2, C3_BOOT_H = 2.5;  // C3 numbers measured 2026-12-17
const board = {
  status: 'C3-Zero measured 2026-12-17, DevKitC (clone) measured 2026-12-18; room for Espressif boards and clones',
  note: 'Twindesk rev D DIY carrier. mm, origin at the board bottom-left corner, +y to the back edge, z from the board top face. Written by schematic/revd-diy/place.pcb.js from the placed EasyEDA pads.',
  w: W, d: D,
  holes: HOLES.map(([x, y]) => [x, y]),
  hole_d: HOLE_D,
  usbc: { x: r2((PADS.J3['1'].x + PADS.J4['1'].x) / 2), y: D, z_center: r2(Z_BOARD + C3_T + USBC_H / 2), z_tol: 0, overhang: USBC_OVERHANG, edge: 'back (y = d), plug enters along -y', face_y: r2(D + USBC_OVERHANG) },
  button: { x: r2(swX), y: r2(swY), top_z: 13.0 },
  leds: [[r2((d1['1'].x + d1['2'].x) / 2), r2(d1['1'].y), 5.3], [r2((d2['1'].x + d2['2'].x) / 2), r2(d2['1'].y), 5.3]],
  c3_boot: { x: r2(c3x0 + C3_BOOT.dx), y: r2(c3top - C3_BOOT.dy), z: r2(Z_BOARD + C3_T + C3_BOOT_H) },
  z_sums: {
    under_dev_boards: '8.5 female header insulator + 2.5 male header plastic = 11.0',
    usbc_z_center: `11.0 + ${C3_T} C3-Zero PCB + ${USBC_H / 2} half of the ${USBC_H} mm USB-C shell (measured: shell top ${C3_T + USBC_H} above the C3 underside) = ${r2(Z_BOARD + C3_T + USBC_H / 2)}`,
    button_top_z: '13.0 kinghelm KH-6X6X13H-TJ, board to actuator top',
    led_top_z: '5.3 TOGIALED 3 mm LED, flange underside to dome top, flange seated on the board',
    c3_boot_z: `11.0 + ${C3_T} C3-Zero PCB + ${C3_BOOT_H} BOOT switch (measured: top ${C3_T + C3_BOOT_H} above the C3 underside) = ${r2(Z_BOARD + C3_T + C3_BOOT_H)}`,
  },
  cutouts: [
    { what: 'DevKit antenna notch, open to the left edge', x0: NOTCH.x0, y0: NOTCH.y0, x1: NOTCH.x1, y1: NOTCH.y1 },
    { what: 'C3-Zero antenna slot', x0: r2(SLOT.x0), y0: SLOT.y0, x1: r2(SLOT.x1), y1: SLOT.y1 },
  ],
  devkit: { x0: DK.tip, y0: r2(DK.cy - 13.97), x1: DK.x1, y1: r2(DK.cy + 13.97), pcb_x0: DK.x0, bottom_z: Z_BOARD, top_z_est: r2(Z_BOARD + 1.6 + 3.1), note: 'covers both kinds: x0 is the Espressif antenna tip (module 18 mm wide, y 15.5-33.5), pcb_x0 the clone PCB edge, x1 the clone USB end; top_z_est = 11.0 + 1.6 PCB + 3.1 WROOM-32E module height' },
  c3: { x0: r2(c3x0), y0: r2(c3top - C3_LEN), x1: r2(c3x0 + 18), y1: r2(c3top), bottom_z: Z_BOARD, top_z: r2(Z_BOARD + C3_T + USBC_H) },
};
if (args.board) {
  const ok = await eda.sys_FileSystem.saveFileToFileSystem(args.board, new Blob([JSON.stringify(board, null, 2) + '\n'], { type: 'application/json' }));
  if (!ok) log.push('board.json not written');
}
const out = { log, placed: Object.keys(PADS).length, tracks: TRACKS.length, vias: VIAS.length, board };
if (args.drc) {
  out.drc = await eda.pcb_Drc.checkDetailed();
  out.ratlines = (await eda.pcb_Document.getRatlines()).total;
}
if (args.gerber) {
  const g = await eda.pcb_ManufactureData.getGerberFile('Gerber_Twindesk_RevD_DIY');
  out.gerber = g ? await eda.sys_FileSystem.saveFileToFileSystem(args.gerber, g) : 'export failed';
}
if (args.renders) { // top.png and bottom.png into this folder (pcb.png is the two stacked)
  for (const [k, layers] of Object.entries({ top: [1, 3, 11, 12], bottom: [2, 4, 11, 12] })) {
    await eda.pcb_Layer.setLayerVisible(layers, true);
    await eda.pcb_Document.zoomToBoardOutline();
    await new Promise(r => setTimeout(r, 2500));
    const img = await eda.dmt_EditorControl.getCurrentRenderedAreaImage(tab);
    await eda.sys_FileSystem.saveFileToFileSystem(args.renders.replace(/\/?$/, '/') + k + '.png', img);
  }
  await eda.pcb_Layer.setLayerVisible();
}
return out;
