// Runs inside EasyEDA Pro (invoke). Places every part of one page, then a wire stub + net label per pin.
const projectId = 'b3c4b7a795f5651c020c7cf0f46791b5614a78b7256480ac097aa79b27da41e4';
const PARTS = __PARTS__;
const PAGE_MAP = { 'Power & USB': 'P1', 'RP2040-A & ESP32': 'P2', 'RP2040-B (isolated)': 'P3' };
const want = __CLI__.args.page;
const base = { projectId, schematicName: 'Schematic1', pageName: PAGE_MAP[want] };
const devCache = {}, geoCache = {};
async function dev(id) {
  if (!devCache[id]) {
    const d = await eda.lib_Device.getByLcscIds(id);
    if (!d) throw new Error('no device ' + id);
    devCache[id] = d;
    geoCache[id] = await eda.lib_Symbol.getGeometry(d.symbol.uuid, d.symbol.libraryUuid);
  }
  return devCache[id];
}
const log = [];
const parts = PARTS.filter(p => p.page === want);
// big parts first, then small ones packed in rows
let x = 100, y = 100, rowH = 0;
const MAXW = 2600, GAP = 170;
for (const p of parts) {
  let d;
  try { d = await dev(p.lcsc); } catch (e) { log.push(p.ref + ' ' + e); continue; }
  const bb = geoCache[p.lcsc].fullBBox || geoCache[p.lcsc].bodyBBox;
  const w = bb.maxX - bb.minX, h = bb.maxY - bb.minY;
  if (x + w > MAXW) { x = 100; y += rowH + 130; rowH = 0; }
  const ax = Math.round((x - bb.minX + GAP / 2) / 10) * 10, ay = Math.round((y - bb.minY + 60) / 10) * 10;
  const a = await eda.sch_SourcePrimitiveComponent.add({ ...base, libraryUuid: d.libraryUuid, name: d.name, x: ax, y: ay, designator: p.ref });
  if (!a.ok) { log.push(p.ref + ' add failed ' + JSON.stringify(a.error)); continue; }
  x += w + GAP; rowH = Math.max(rowH, h + 60);
  const g = await eda.sch_SourcePin.getGeometry({ ...base, primitiveId: a.value.primitiveId });
  if (!g.ok) { log.push(p.ref + ' geometry failed'); continue; }
  const used = new Set();
  for (const pin of g.value) {
    const net = p.nets[pin.pinNumber];
    if (!net) {
      await eda.sch_SourcePin.setNoConnect({ ...base, primitiveId: a.value.primitiveId, pinId: pin.pinId, noConnect: true });
      continue;
    }
    used.add(pin.pinNumber);
    const L = 20;
    const dir = { right: [L, 0, 0], left: [-L, 0, 180], top: [0, L, 90], bottom: [0, -L, 270] }[pin.side] || [L, 0, 0];
    const ex = pin.x + dir[0], ey = pin.y + dir[1];
    const wr = await eda.sch_SourcePrimitiveWire.add({ ...base, line: [pin.x, pin.y, ex, ey], net });
    if (!wr.ok) log.push(p.ref + '.' + pin.pinNumber + ' wire ' + JSON.stringify(wr.error));
    const lb = await eda.sch_SourcePrimitiveAttribute.addNetLabel({ ...base, net, x: ex, y: ey, rotation: dir[2] });
    if (!lb.ok) log.push(p.ref + '.' + pin.pinNumber + ' label ' + JSON.stringify(lb.error));
  }
  for (const k of Object.keys(p.nets)) if (!used.has(k)) log.push(p.ref + ' pin ' + k + ' not found on symbol');
}
try { await eda.sch_SourceDocument.waitForPersistReady({ projectId }); } catch (e) { log.push('persist ' + e); }
return { page: want, placed: parts.length, log };
