// Runs inside EasyEDA Pro (easyeda MCP: invoke --code-file build.gen.js). Places the rev D DIY carrier sheet
// from netlist + layout, then saves a screenshot. Args: { clear: true } wipes the page first,
// { shot: '/abs/path.png' } saves a screenshot, { only: ['J1', ...] } places only those refs / titles.
// The project id changes each time EasyEDA opens the folder project, so read it from the open project.
const projectId = (await eda.dmt_Project.getCurrentProjectInfo()).uuid; // "Twindesk D-DIY"
const PARTS = __PARTS__, LAYOUT = __LAYOUT__, TITLES = __TITLES__;
const want = 'Carrier';
const pageUuid = 'df0fc260b3e1632e';
const args = __CLI__.args || {};
const base = { projectId, schematicName: 'Schematic1', pageName: want };
const GND = new Set(['GND']);
const PWR = new Set(['+5V', '+5V_DK']);
const log = [];
const devs = {};
if (args.clear) {
  const t0 = await eda.dmt_EditorControl.openDocument(pageUuid);
  await eda.dmt_EditorControl.waitForDocumentReady(t0);
  const cur = await eda.dmt_Schematic.getCurrentSchematicPageInfo();
  if (!cur || cur.uuid !== pageUuid) throw new Error('wrong page active');
  for (const cls of ['sch_PrimitiveWire', 'sch_PrimitiveComponent', 'sch_PrimitiveText']) {
    const ids = await eda[cls].getAllPrimitiveId();
    if (ids && ids.length) await eda[cls].delete(ids);
  }
  await new Promise(r => setTimeout(r, 1500));
}
const ONLY = args.only || null;
for (const [text, x, y] of TITLES) {
  if (ONLY && !ONLY.includes(text)) continue;
  const t = await eda.sch_SourcePrimitiveText.add({ ...base, text, x, y });
  if (!t.ok) log.push('title ' + JSON.stringify(t.error));
}
for (const p of PARTS.filter(q => q.page === want && (!ONLY || ONLY.includes(q.ref)))) {
  const pos = LAYOUT[p.ref];
  if (!pos) { log.push(p.ref + ' has no position'); continue; }
  if (!devs[p.lcsc]) devs[p.lcsc] = await eda.lib_Device.getByLcscIds(p.lcsc);
  const d = devs[p.lcsc];
  if (!d) { log.push(p.ref + ' ' + p.lcsc + ' not in library'); continue; }
  const a = await eda.sch_SourcePrimitiveComponent.add({ ...base, libraryUuid: d.libraryUuid, name: d.name, x: pos[0], y: pos[1], rotation: pos[2], designator: p.ref });
  if (!a.ok) { log.push(p.ref + ' add ' + JSON.stringify(a.error)); continue; }
  const g = await eda.sch_SourcePin.getGeometry({ ...base, primitiveId: a.value.primitiveId });
  const seen = new Set();
  for (const pin of g.value) {
    seen.add(String(pin.pinNumber));
    const net = p.nets[pin.pinNumber];
    if (net === undefined) log.push(p.ref + '.' + pin.pinNumber + ' not in netlist');
    if (!net) { await eda.sch_SourcePin.setNoConnect({ ...base, primitiveId: a.value.primitiveId, pinId: pin.pinId, noConnect: true }); continue; }
    const crowded = g.value.some(q => q !== pin && q.side === pin.side && Math.abs((q.x - pin.x) + (q.y - pin.y)) < 25);
    const isFlag = (GND.has(net) || PWR.has(net)) && (pin.side === 'top' || pin.side === 'bottom') && !crowded;
    const len = isFlag ? 10 : 30;
    const v = { right: [1, 0], left: [-1, 0], top: [0, 1], bottom: [0, -1] }[pin.side] || [1, 0];
    const ex = pin.x + v[0] * len, ey = pin.y + v[1] * len;
    const w = await eda.sch_SourcePrimitiveWire.add({ ...base, line: [pin.x, pin.y, ex, ey], net });
    if (!w.ok) log.push(p.ref + '.' + pin.pinNumber + ' wire ' + JSON.stringify(w.error));
    if (isFlag) {
      const gnd = GND.has(net);
      const rot = gnd ? { bottom: 0, top: 180, left: 270, right: 90 }[pin.side] : { top: 0, bottom: 180, left: 90, right: 270 }[pin.side];
      const f = await eda.sch_SourcePrimitiveComponent.addNetFlag({ ...base, type: gnd ? 'Ground' : 'Power', net, x: ex, y: ey, rotation: rot || 0 });
      if (!f.ok) log.push(p.ref + '.' + pin.pinNumber + ' flag ' + JSON.stringify(f.error));
    } else {
      const rot = { right: 0, left: 180, top: 90, bottom: 270 }[pin.side] || 0;
      const lb = await eda.sch_SourcePrimitiveAttribute.addNetLabel({ ...base, net, x: ex, y: ey, rotation: rot });
      if (!lb.ok) log.push(p.ref + '.' + pin.pinNumber + ' label ' + JSON.stringify(lb.error));
    }
  }
  for (const pin of Object.keys(p.nets)) if (!seen.has(pin)) log.push(p.ref + '.' + pin + ' not on symbol');
}
await eda.sch_SourceDocument.waitForPersistReady({ projectId });
await new Promise(r => setTimeout(r, 1500));
if (args.shot) {
  const tab = await eda.dmt_EditorControl.openDocument(pageUuid);
  await eda.dmt_EditorControl.waitForDocumentReady(tab);
  await eda.dmt_EditorControl.zoomToAllPrimitives(tab);
  await new Promise(r => setTimeout(r, 4000));
  const img = await eda.dmt_EditorControl.getCurrentRenderedAreaImage(tab);
  await eda.sys_FileSystem.saveFileToFileSystem(args.shot, img);
}
return { page: want, placed: PARTS.length, log };
