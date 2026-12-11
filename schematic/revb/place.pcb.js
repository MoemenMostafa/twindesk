// Rev B: places the PCB: 96 x 58 mm outline (same as rev A, same holes), keep-outs, modules, parts.
await eda.dmt_EditorControl.openDocument("30fec9a79cd964d9"); await new Promise(r => setTimeout(r, 3000));
// Units mil, y up (back edge = +y). Run via easyeda invoke with args {sides, decor}.
const MM = 39.37, mm = v => v * MM;
const W = 96, H = 58;
const args = { decor: __CLI__.args.decor, sides: {"U7": "A", "C20": "A", "C21": "A", "F1": "A", "C24": "A", "J4": "A", "J5": "A", "A1": "A", "U1": "A", "R20": "A", "C43": "A", "C44": "A", "C45": "A", "SW1": "A", "SW2": "A", "R22": "A", "LED1": "A", "R23": "A", "LED2": "A", "U6": "B", "C46": "A", "C47": "B", "A2": "B"} };
const sides = args.sides;
const log = [];
const comps = await eda.pcb_PrimitiveComponent.getAll();
const by = {}; for (const c of comps) by[c.getState_Designator()] = c;
const bbox = async id => { const b = await eda.pcb_Primitive.getPrimitivesBBox([id]); return { x0: b.minX / MM, y0: b.minY / MM, x1: b.maxX / MM, y1: b.maxY / MM }; };

if (args.decor) {
  const P = a => eda.pcb_MathPolygon.createPolygon(a);
  const rect = (x0, y0, x1, y1) => P([mm(x0), mm(y0), 'L', mm(x1), mm(y0), mm(x1), mm(y1), mm(x0), mm(y1), mm(x0), mm(y0)]);
  // Outline with a notch under each RP2040-Zero (open to the back edge), so modules with parts on
  // their underside still sit flat: 14 mm wide, from 0.5 mm above the short-end pads to the edge.
  const notch = cx => [mm(cx - 7), mm(H), mm(cx - 7), mm(45.573 - 9.21), mm(cx + 7), mm(45.573 - 9.21), mm(cx + 7), mm(H)];
  await eda.pcb_PrimitivePolyline.create('', 11, P([0, 0, 'L', 0, mm(H), ...notch(42.45), ...notch(79), mm(W), mm(H), mm(W), 0, 0, 0]), 10);
  for (const [x, y] of [[3.5, 31], [92.5, 3.5], [3.5, 54.5], [92.5, 54.5]])
    await eda.pcb_PrimitivePad.create(12, 'H', mm(x), mm(y), 0, ['ELLIPSE', mm(3.2), mm(3.2)], '', ['ROUND', mm(3.2)], 0, 0, 0, false, 0);
  await eda.pcb_PrimitiveRegion.create(12, rect(0, 0, 21.2, 7.5), [5, 6, 7], 'ANTENNA_KEEPOUT', 6);
  await eda.pcb_PrimitiveRegion.create(12, rect(66, 0, 69, H), [5, 6, 7], 'ISOLATION_GAP', 6);
  log.push('outline, 4 holes, 2 keep-outs');
}

// ---- main parts: [ref, rotations to try, test(dx,dy,pins), target]
const main = [
  ['U1', [90, 270], (dx, dy) => dy < -50, { x0: 0.5, y0: 0.3 }],         // antenna to the front
  // RP2040-Zero: USB end (no pads) to the back edge; seen from the top 5V (pin 23) is left of GP0 (pin 1)
  ['A1', [0, 90, 180, 270], (dx, dy, p) => p['23'][1] > p['12'][1] + 300 && p['1'][0] > p['23'][0], { cx: 42.45, y1: 59.5 }],
  ['A2', [0, 90, 180, 270], (dx, dy, p) => p['23'][1] > p['12'][1] + 300 && p['1'][0] > p['23'][0], { cx: 79, y1: 59.5 }],
  ['J4', [0, 180], (dx, dy) => dy < -50, { cx: 39, y0: -1 }],             // opening to the front
  ['J5', [0, 180], (dx, dy) => dy < -50, { cx: 56, y0: -1 }],
  ['U6', [270, 90], (dx, dy, p) => p['1'][0] < 0, { cx: 67.5, cy: 28.5 }], // pins 1-4 (side A) left
  ['SW1', [0], null, { cx: 25, cy: 10.5 }], ['SW2', [0], null, { cx: 25, cy: 18 }],
  ['LED1', [90], null, { cx: 24.5, cy: 3 }], ['LED2', [90], null, { cx: 28.5, cy: 3 }],
  ['F1', [0], null, { cx: 47.5, cy: 16.5 }],
  ['U7', [0], null, { cx: 27, cy: 40 }],
];
const placed = {}; // ref -> bbox mm
for (const [ref, rots, test, t] of main) {
  const c = by[ref], id = c.getState_PrimitiveId();
  let ok = false;
  for (const r of rots) {
    await eda.pcb_PrimitiveComponent.modify(id, { rotation: r, layer: 1 });
    if (!test) { ok = true; break; }
    const cc = await eda.pcb_PrimitiveComponent.get(id), b = await bbox(id);
    const dx = ((b.x0 + b.x1) / 2) * MM - cc.getState_X(), dy = ((b.y0 + b.y1) / 2) * MM - cc.getState_Y();
    const pins = {}; for (const p of await eda.pcb_PrimitiveComponent.getAllPinsByPrimitiveId(id)) pins[p.getState_PadNumber()] = [p.getState_X() - cc.getState_X(), p.getState_Y() - cc.getState_Y()];
    if (test(dx, dy, pins)) { ok = true; log.push(`${ref} rot ${r}`); break; }
  }
  if (!ok) log.push(`${ref}: no rotation passed`);
  const cc = await eda.pcb_PrimitiveComponent.get(id), b = await bbox(id);
  const w = b.x1 - b.x0, h = b.y1 - b.y0;
  const tcx = t.cx ?? t.x0 + w / 2, tcy = t.cy ?? (t.y0 !== undefined ? t.y0 + h / 2 : t.y1 - h / 2);
  const ddx = tcx - (b.x0 + b.x1) / 2, ddy = tcy - (b.y0 + b.y1) / 2;
  await eda.pcb_PrimitiveComponent.modify(id, { x: cc.getState_X() + mm(ddx), y: cc.getState_Y() + mm(ddy) });
  placed[ref] = { x0: b.x0 + ddx, y0: b.y0 + ddy, x1: b.x1 + ddx, y1: b.y1 + ddy };
}

// ---- passives clustered around their host
const host = {
  C20: 'U7', C21: 'U7', C24: 'F1',
  R20: 'U1', C43: 'U1', C44: 'U1', C45: 'U1', R22: 'LED1', R23: 'LED2', C46: 'U6', C47: 'U6',
};
const holes = [[3.5, 31], [92.5, 3.5], [3.5, 54.5], [92.5, 54.5]].map(([x, y]) => ({ x0: x - 2.6, y0: y - 2.6, x1: x + 2.6, y1: y + 2.6 }));
const keep = [{ x0: 0, y0: 0, x1: 21.2, y1: 7.5 }];
const CL = 0.35;
const hit = (a, b) => a.x0 < b.x1 + CL && a.x1 > b.x0 - CL && a.y0 < b.y1 + CL && a.y1 > b.y0 - CL;
for (const [ref, h] of Object.entries(host)) {
  const c = by[ref]; if (!c) { log.push(`missing ${ref}`); continue; }
  const id = c.getState_PrimitiveId();
  await eda.pcb_PrimitiveComponent.modify(id, { rotation: 0, layer: 1 });
  const cc = await eda.pcb_PrimitiveComponent.get(id), b = await bbox(id);
  const w = b.x1 - b.x0, hh = b.y1 - b.y0, hb = placed[h];
  const ax = (hb.x0 + hb.x1) / 2, ay = (hb.y0 + hb.y1) / 2;
  const side = sides[ref];
  let best = null;
  for (let r = 0; r < 25 && !best; r += 0.25) {
    const cands = [];
    for (let k = 0; k < Math.max(1, Math.round(r * 8)); k++) { const a = (k / Math.max(1, Math.round(r * 8))) * 2 * Math.PI; cands.push([ax + r * Math.cos(a), ay + r * Math.sin(a)]); }
    for (const [x, y] of cands) {
      const q = { x0: x - w / 2, y0: y - hh / 2, x1: x + w / 2, y1: y + hh / 2 };
      if (q.x0 < 0.6 || q.y0 < 0.6 || q.x1 > W - 0.6 || q.y1 > H - 0.6) continue;
      if (side === 'A' ? q.x1 > 65.6 : q.x0 < 69.4) continue;
      if (Object.values(placed).some(p => hit(q, p)) || holes.some(p => hit(q, p)) || keep.some(p => hit(q, p))) continue;
      best = [x, y, q]; break;
    }
  }
  if (!best) { log.push(`${ref}: no spot`); continue; }
  const [x, y, q] = best;
  await eda.pcb_PrimitiveComponent.modify(id, { x: cc.getState_X() + mm(x - (b.x0 + b.x1) / 2), y: cc.getState_Y() + mm(y - (b.y0 + b.y1) / 2) });
  placed[ref] = q;
}
// ---- overlap check over everything
const refs = Object.keys(placed), over = [];
for (let i = 0; i < refs.length; i++) for (let j = i + 1; j < refs.length; j++) {
  const a = placed[refs[i]], b = placed[refs[j]];
  if (a.x0 < b.x1 && a.x1 > b.x0 && a.y0 < b.y1 && a.y1 > b.y0) over.push(refs[i] + '/' + refs[j]);
}
const off = refs.filter(r => { const p = placed[r]; return p.x0 < 0 || p.y0 < -1.2 || p.x1 > W || p.y1 > H + 2; });
await eda.pcb_Document.save();
return { n: refs.length, log, over, off, bb: Object.fromEntries(['U1', 'A1', 'A2', 'J4', 'J5', 'SW1', 'U6'].map(r => [r, Object.values(placed[r]).map(v => +v.toFixed(1))])) };
