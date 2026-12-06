// Runs inside EasyEDA Pro. Places one sheet from netlist + layout, then saves a screenshot.
const projectId = 'b3c4b7a795f5651c020c7cf0f46791b5614a78b7256480ac097aa79b27da41e4';
const PARTS = __PARTS__, LAYOUT = __LAYOUT__, TITLES = __TITLES__;
const PAGES = { 'Power & USB': ['Power & USB', 'f0530f8285a8b5ec'], 'RP2040-A & ESP32': ['RP2040-A & ESP32', '42264912abc3be3e'], 'RP2040-B (isolated)': ['RP2040-B isolated', 'c077cf64dc076af5'] };
const want = __CLI__.args.page;
const pageName = PAGES[want][0];
const pageUuid = PAGES[want][1];
const base = { projectId, schematicName: 'Schematic1', pageName };
const GND = new Set(['GND', 'GND_B']);
const PWR = new Set(['+3V3', '+3V3_B', '+5V', 'VBUS_A', 'VBUS_B']);
const log = [];
const devs = {};
if (__CLI__.args.clear) {
  const t0 = await eda.dmt_EditorControl.openDocument(PAGES[want][1]);
  await eda.dmt_EditorControl.waitForDocumentReady(t0);
  const cur = await eda.dmt_Schematic.getCurrentSchematicPageInfo();
  if (!cur || cur.uuid !== PAGES[want][1]) throw new Error('wrong page active');
  for (const cls of ['sch_PrimitiveWire', 'sch_PrimitiveComponent', 'sch_PrimitiveText']) {
    const ids = await eda[cls].getAllPrimitiveId();
    if (ids && ids.length) await eda[cls].delete(ids);
  }
  await new Promise(r => setTimeout(r, 1500));
}
for (const [text, x, y] of TITLES[want]) {
  const t = await eda.sch_SourcePrimitiveText.add({ ...base, text, x, y });
  if (!t.ok) log.push('title ' + JSON.stringify(t.error));
}
for (const p of PARTS.filter(q => q.page === want)) {
  const pos = LAYOUT[p.ref];
  if (!pos) { log.push(p.ref + ' has no position'); continue; }
  if (!devs[p.lcsc]) devs[p.lcsc] = await eda.lib_Device.getByLcscIds(p.lcsc);
  const d = devs[p.lcsc];
  const a = await eda.sch_SourcePrimitiveComponent.add({ ...base, libraryUuid: d.libraryUuid, name: d.name, x: pos[0], y: pos[1], rotation: pos[2], designator: p.ref });
  if (!a.ok) { log.push(p.ref + ' add ' + JSON.stringify(a.error)); continue; }
  const g = await eda.sch_SourcePin.getGeometry({ ...base, primitiveId: a.value.primitiveId });
  for (const pin of g.value) {
    const net = p.nets[pin.pinNumber];
    if (!net) { await eda.sch_SourcePin.setNoConnect({ ...base, primitiveId: a.value.primitiveId, pinId: pin.pinId, noConnect: true }); continue; }
    const crowded = g.value.some(q => q !== pin && q.side === pin.side && Math.abs((q.x - pin.x) + (q.y - pin.y)) < 25);
    const isFlag = (GND.has(net) || PWR.has(net)) && (pin.side === 'top' || pin.side === 'bottom') && !crowded;
    const len = isFlag ? 10 : 30;
    const v = { right: [1, 0], left: [-1, 0], top: [0, 1], bottom: [0, -1] }[pin.side] || [1, 0];
    const ex = pin.x + v[0] * len, ey = pin.y + v[1] * len;
    const w = await eda.sch_SourcePrimitiveWire.add({ ...base, line: [pin.x, pin.y, ex, ey], net });
    if (!w.ok) log.push(p.ref + '.' + pin.pinNumber + ' wire ' + JSON.stringify(w.error));
    if (isFlag) {
      const g = GND.has(net);
      const rot = g ? { bottom: 0, top: 180, left: 270, right: 90 }[pin.side] : { top: 0, bottom: 180, left: 90, right: 270 }[pin.side];
      const f = await eda.sch_SourcePrimitiveComponent.addNetFlag({ ...base, type: g ? 'Ground' : 'Power', net, x: ex, y: ey, rotation: rot || 0 });
      if (!f.ok) log.push(p.ref + '.' + pin.pinNumber + ' flag ' + JSON.stringify(f.error));
    } else {
      const rot = { right: 0, left: 180, top: 90, bottom: 270 }[pin.side] || 0;
      const lb = await eda.sch_SourcePrimitiveAttribute.addNetLabel({ ...base, net, x: ex, y: ey, rotation: rot });
      if (!lb.ok) log.push(p.ref + '.' + pin.pinNumber + ' label ' + JSON.stringify(lb.error));
    }
  }
}
await eda.sch_SourceDocument.waitForPersistReady({ projectId });
await new Promise(r => setTimeout(r, 1500));
const tab = await eda.dmt_EditorControl.openDocument(pageUuid);
await eda.dmt_EditorControl.waitForDocumentReady(tab);
await eda.dmt_EditorControl.zoomToAllPrimitives(tab);
await new Promise(r => setTimeout(r, 4000));
const img = await eda.dmt_EditorControl.getCurrentRenderedAreaImage(tab);
await eda.sys_FileSystem.saveFileToFileSystem(__CLI__.args.shot, img);
return { page: want, log };
