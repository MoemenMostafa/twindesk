// Twindesk rev D DIY carrier, PCB1: outline with the antenna cut-outs, 4 M2.5 holes, placement,
// silkscreen, hand-routed tracks, GND pours on both sides, then docs/revd-diy/board.json for the case.
// Runs inside EasyEDA Pro (easyeda MCP: invoke --code-file schematic/revd-diy/place.pcb.js).
// Args (all optional): { board: '/abs/docs/revd-diy/board.json' } writes board.json from the placed pads;
//   drc: true runs the PCB editor's DRC and counts ratlines; gerber: '/abs/....zip' exports the Gerbers;
//   renders: '/abs/dir' saves top.png and bottom.png of the canvas.
// Safe to re-run: it deletes its own tracks, vias, pours, regions, outline, cut-out, holes and texts first.
// DRAFT: the header geometry below is from the makers' drawings. C3-Zero: no caliper check (owner, 2026-12-16): XY from
//   Waveshare's drawing, heights from a 3D model (below). DevKitC: caliper check pending.
//
// Units: mm in this file, origin at the board's bottom-left corner, +y towards the back edge.
// EasyEDA works in mil with y up; mil() converts.
//
// ---- Board-level numbers and where they come from ----
// DevKitC V4 (netlist.js header, Espressif dimension drawing): pitch 2.54, rows 25.40 apart, PCB 27.94 x 48.26,
//   pin 1 1.30 mm from the antenna-end PCB edge, antenna 6.04 mm past that edge. Antenna points -x (left edge).
// C3-Zero (netlist.js header, Waveshare drawing ESP32-C3-Zero_02.jpg): pitch 2.54, rows 15.24 apart,
//   PCB 18.00 x 23.50, pin 1 1.59 mm from the USB-C end. USB-C points +y (back edge), antenna end points -y.
//   Drawing has no heights. Two community 3D models the owner supplied 2026-12-16 (not in the repo) fill in the rest:
//   M1 waveshare-esp32-c3-zero-2.snapshot.4 (Fusion export 2025-08-04): detailed; pin holes match the drawing exactly
//     (rows +-7.62, pitch 2.54, pin 1 1.59 from the end). PCB 1.6; USB-C shell 8.94 x 3.21 from 0.10 to 3.31 above the
//     PCB top, face 1.25 past the PCB end; BOOT 3.2 x 4.2, actuator top 2.2, centre 4.0 from the long edge, 10.86 from
//     the USB-C end.
//   M2 waveshare-esp32-c3-zero-1.snapshot.6 (Fusion export 2024-01-14): simplified boxes, pitch drifts (2.556). PCB 0.9;
//     USB-C 9.0 x 3.2 sitting on the PCB, 1.37 past the end; BOOT 2.9 x 3.9, 1.5 tall, centre 3.96 / 10.42.
//   They disagree on the PCB thickness, so the USB-C centre height is a range (M2 low, M1 high) and the case's socket
//   hole and plug recess fit both ends (board.json usbc.z_tol). Overhang: the models give 1.25-1.37, the drawing read
//   by pixel scale ~1.7; the case's plug recess starts at the shortest (1.25) and the socket fits up to 1.7.
//   BOOT: M1's position; M2 and the drawing (3.9 / 10.5) are within 0.45 mm, inside the pinhole guide's reach.
// The C3 stays where the PCB already puts it (USB-C end at y 39.8), so its USB-C face is 1.05 mm past the carrier edge.
const PCB_UUID = '7bec4aa39d24da7e';
const args = (typeof __CLI__ !== 'undefined' && __CLI__.args) || {};
const MIL = 1 / 0.0254;
const mil = v => v * MIL;
const log = [];

const W = 82, D = 40;
const DK = { pin1x: 8.34, rowF: 11.8, rowB: 37.2 };      // J1 = front row (3V3 ... 5V), J2 = back row (GND ... CLK)
DK.edge = +(DK.pin1x - 1.30).toFixed(2);                // 7.04: antenna-end edge of the DevKit PCB
DK.tip = +(DK.edge - 6.04).toFixed(2);                  // 1.00: antenna tip
DK.usb = +(DK.edge + 48.26).toFixed(2);                 // 55.30: micro-USB end
DK.cy = (DK.rowF + DK.rowB) / 2;                        // 24.5
const USBC_OVERHANG = 1.05, USBC_PAST_C3 = 1.25;
const C3 = { xL: 59.38, xR: 74.62 };                    // J3 = pins 1-9 (left), J4 = pins 18-10 (right)
C3.cx = (C3.xL + C3.xR) / 2;                            // 67.0
C3.x0 = C3.cx - 9; C3.x1 = C3.cx + 9;                   // 58.0 .. 76.0
C3.usbEnd = +(D + USBC_OVERHANG - USBC_PAST_C3).toFixed(2); // 39.8
C3.pin1y = +(C3.usbEnd - 1.59).toFixed(2);              // 38.21
C3.antEnd = +(C3.usbEnd - 23.5).toFixed(2);             // 16.3
const C3_BOOT = { dx: 4.0, dy: 10.86 };                 // from the pins 1-9 edge / from the USB-C end

// Antenna cut-outs. DevKit: edge notch under the 6.04 mm overhang plus 3 mm of the module, module 18 wide (+-9.5).
const NOTCH = { x0: 0, x1: 10, y0: DK.cy - 9.5, y1: DK.cy + 9.5 };          // 0..10 x 15..34
// C3: closed slot under the antenna end (antenna band 19.2-23.5 mm from the USB-C end), between the header rows,
// reaching 4.8 mm past the C3's end. Closed (not open to the front edge) so U0TX_C can pass south of it.
const SLOT = { x0: C3.cx - 5.8, x1: C3.cx + 5.8, y0: 11.5, y1: 21.5 };      // 61.2..72.8 x 11.5..21.5
const HOLES = [[3.2, 3.2], [W - 3.2, 3.2], [3.2, D - 3.2], [W - 3.2, D - 3.2]];
const HOLE_D = 2.7, HOLE_KEEP = 3.0;                    // M2.5 clearance hole, copper keep-out radius (screw head)

// ---- Placement: target pad positions (pad A, pad B); rotation is found by trying 0/90/180/270 ----
const R_SIG = 0.25, R_PWR = 0.8;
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
  // under the DevKit (11 mm of clearance): series resistors and the 5 V diode
  R3: ['1', [29.0, 33.0], '2', [18.5, 33.0]],
  R4: ['1', [15.96, 29.5], '2', [26.46, 29.5]],
  D3: ['1', [50.5, 32.12], '2', [50.5, 16.88]],           // pad 1 = A (+5V from the C3), band at pad 2 (K)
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
  ['U0RX_C', 1, R_SIG, ['R3.1', [42.5, 19.5], [57.77, 19.5], 'J3.9']],
  ['U0TX_C', 1, R_SIG, ['R4.2', [42.63, 13.33], [42.63, 9.6], [76.5, 9.6], [76.5, 17.89], 'J4.9']],
  ['ESP_IO0', 1, R_SIG, ['J2.14', [41.36, 35.0], [54.36, 22.0], [57.81, 22.0], 'J3.8']],
  ['+5V', 1, R_PWR, ['D3.1', [52.5, 34.12], [55.29, 34.12], 'J3.1']],
  ['+5V_DK', 1, R_PWR, ['D3.2', [54.06, 13.32], 'J1.19']],
  ['ESP_IO0', 2, R_SIG, ['SW1.1', 'SW1.2', [56.4, 10.8], [56.4, 18.9], [57.93, 20.43], 'J3.8']],
  ['ESP_EN', 2, R_SIG, ['J1.2', [10.88, 9.6], [45.17, 9.6], [45.17, 21.5], [46.64, 22.97], 'J3.7']],
  ['LINK_E2C', 2, R_SIG, ['J1.12', [36.28, 26.78], [61.0, 26.78], [69.89, 35.67], 'J4.2']],
  ['LINK_C2E', 2, R_SIG, ['J1.11', [33.74, 29.32], [61.0, 29.32], [69.89, 38.21], 'J4.1']],
];
// GND stitching vias (0.3 mm hole, 0.6 mm pad), each clear of every track and pad on both layers.
const VIAS = [[8, 7], [20, 6.5], [34, 4.6], [44, 5], [57.5, 2], [68, 6], [80, 12], [80, 25], [79.5, 31.5],
  [13, 20], [13, 33.5], [22, 22], [30, 16], [39.5, 20], [40, 32.5], [47, 24.5], [56.5, 32], [58, 14],
  [66, 24], [70, 30], [64, 36], [36, 34], [25, 36]];

// ---- Silkscreen ----
const TXT = 1.0, TXW = 0.15;
const TEXTS = [ // [text, x, y, size, align (5 centre, 2 left-middle, 8 right-middle), rotation]
  ['Twindesk rev D DIY', 31.5, 26.0, 1.5, 5, 0],
  ['ESP32-DevKitC V4', 31.5, 23.6, TXT, 5, 0],
  ['ANTENNA', 11.6, DK.cy, TXT, 5, 90],
  ['ESP32-C3-Zero', C3.cx, 31.0, TXT, 5, 0],
  ['USB-C', C3.cx, 37.4, TXT, 5, 0],
  ['ANTENNA', C3.cx, 22.6, 0.8, 5, 0],
  ['PC 1', 21.7, 6.8, TXT, 8, 0],
  ['PC 2', 36.5, 6.8, TXT, 8, 0],
  ['BUTTON', 55.0, 5.4, TXT, 2, 0],
  ['330', 19.0, 2.4, 0.8, 5, 0],
  ['330', 32.5, 2.4, 0.8, 5, 0],
  ['1k', 23.75, 33.0, 0.8, 5, 0],
  ['1k', 21.21, 29.5, 0.8, 5, 0],
  ['1N5822', 50.5, 24.5, 0.8, 5, 90],
  ['green', 25.52, 9.3, 0.8, 5, 0],
  ['blue', 39.02, 9.3, 0.8, 5, 0],
];
// Designator positions [x, y, rotation]
const DESIG = {
  J1: [5.3, DK.rowF, 90], J2: [12.0, DK.rowB + 2.0, 0], J3: [C3.xL - 1.9, 33.1, 90], J4: [C3.xR + 1.9, 28.0, 90],
  R1: [13.75, 4.4, 0], R2: [27.25, 0.9, 0], R3: [29.0, 34.9, 0], R4: [15.96, 27.6, 0],
  D1: [25.52, 4.4, 0], D2: [39.02, 4.4, 0], D3: [47.2, 24.5, 90], SW1: [50.0, 1.0, 0],
};
// Board outlines on silk: DevKit PCB and C3-Zero PCB (the carrier's top view of where each board sits).
// Open paths; the DevKit's left edge stops 0.2 mm short of the antenna notch.
const SILK_PATHS = [
  [[DK.edge, NOTCH.y0 - 0.2], [DK.edge, DK.cy - 13.97], [DK.usb, DK.cy - 13.97], [DK.usb, DK.cy + 13.97], [DK.edge, DK.cy + 13.97], [DK.edge, NOTCH.y1 + 0.2]],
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
for (const pts of SILK_PATHS) {
  const a = []; pts.forEach(([x, y], i) => { a.push(mil(x), mil(y)); if (i === 0) a.push('L'); });
  await eda.pcb_PrimitivePolyline.create('', 3, P(a), mil(TXW));
}

// ---- tracks ----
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
// C3-Zero heights from the two 3D models (header comment). USB-C centre: M2 0.9 PCB + 1.6 half shell, M1 1.6 PCB + 0.1 gap
// + 1.605 half shell. Top and BOOT use M1 (the taller).
const Z_BOARD = 8.5 + 2.5, C3_T = 1.6, USBC_H = 3.21, USBC_TOP = 3.31, C3_BOOT_H = 2.2;
const USBC_ZC = { lo: Z_BOARD + 0.9 + 1.6, hi: Z_BOARD + 1.6 + 0.1 + USBC_H / 2 };   // 13.5 .. 14.305
const board = {
  status: 'DRAFT — DevKitC caliper check pending; C3-Zero from Waveshare drawing + two 3D models',
  note: 'Twindesk rev D DIY carrier. mm, origin at the board bottom-left corner, +y to the back edge, z from the board top face. Written by schematic/revd-diy/place.pcb.js from the placed EasyEDA pads.',
  w: W, d: D,
  holes: HOLES.map(([x, y]) => [x, y]),
  hole_d: HOLE_D,
  usbc: { x: r2((PADS.J3['1'].x + PADS.J4['1'].x) / 2), y: D, z_center: r2((USBC_ZC.lo + USBC_ZC.hi) / 2), z_tol: r2((USBC_ZC.hi - USBC_ZC.lo) / 2), overhang: USBC_OVERHANG, edge: 'back (y = d), plug enters along -y', face_y: r2(D + USBC_OVERHANG) },
  button: { x: r2(swX), y: r2(swY), top_z: 13.0 },
  leds: [[r2((d1['1'].x + d1['2'].x) / 2), r2(d1['1'].y), 5.3], [r2((d2['1'].x + d2['2'].x) / 2), r2(d2['1'].y), 5.3]],
  c3_boot: { x: r2(c3x0 + C3_BOOT.dx), y: r2(c3top - C3_BOOT.dy), z: r2(Z_BOARD + C3_T + C3_BOOT_H) },
  z_sums: {
    under_dev_boards: '8.5 female header insulator + 2.5 male header plastic = 11.0',
    usbc_z_center: `11.0 + C3-Zero PCB + USB-C half height: ${r2(USBC_ZC.lo)} (3D model M2, 0.9 PCB) .. ${r2(USBC_ZC.hi)} (M1, 1.6 PCB); centre ${r2((USBC_ZC.lo + USBC_ZC.hi) / 2)} +- ${r2((USBC_ZC.hi - USBC_ZC.lo) / 2)}`,
    button_top_z: '13.0 kinghelm KH-6X6X13H-TJ, board to actuator top',
    led_top_z: '5.3 TOGIALED 3 mm LED, flange underside to dome top, flange seated on the board',
    c3_boot_z: `11.0 + ${C3_T} C3-Zero PCB + ${C3_BOOT_H} BOOT actuator top (C3-Zero 3D model M1) = ${r2(Z_BOARD + C3_T + C3_BOOT_H)}`,
  },
  cutouts: [
    { what: 'DevKit antenna notch, open to the left edge', x0: NOTCH.x0, y0: NOTCH.y0, x1: NOTCH.x1, y1: NOTCH.y1 },
    { what: 'C3-Zero antenna slot', x0: r2(SLOT.x0), y0: SLOT.y0, x1: r2(SLOT.x1), y1: SLOT.y1 },
  ],
  devkit: { x0: DK.tip, y0: r2(DK.cy - 13.97), x1: DK.usb, y1: r2(DK.cy + 13.97), pcb_x0: DK.edge, bottom_z: Z_BOARD, top_z_est: r2(Z_BOARD + 1.6 + 3.1), note: 'x0 is the antenna tip (module 18 mm wide, y 15.5-33.5); top_z_est = 11.0 + 1.6 PCB (estimate) + 3.1 WROOM-32E module height' },
  c3: { x0: r2(c3x0), y0: r2(c3top - 23.5), x1: r2(c3x0 + 18), y1: r2(c3top), bottom_z: Z_BOARD, top_z: r2(Z_BOARD + C3_T + USBC_TOP) },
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
