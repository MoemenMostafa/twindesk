// Runs inside EasyEDA Pro (easyeda MCP: invoke --code-file build.gen.js). Places the rev D DIY carrier sheet
// from netlist + layout, then saves a screenshot. Args: { clear: true } wipes the page first,
// { shot: '/abs/path.png' } saves a screenshot, { only: ['J1', ...] } places only those refs / titles.
// The project id changes each time EasyEDA opens the folder project, so read it from the open project.
const projectId = (await eda.dmt_Project.getCurrentProjectInfo()).uuid; // "Twindesk D-DIY"
const PARTS = [{"ref":"J1","lcsc":"C319202","page":"Carrier","nets":{"1":"","2":"ESP_EN","3":"","4":"","5":"","6":"","7":"","8":"","9":"LED_PC1","10":"LED_PC2","11":"LINK_C2E","12":"LINK_E2C","13":"","14":"GND","15":"","16":"","17":"","18":"","19":"+5V_DK"}},{"ref":"J2","lcsc":"C319202","page":"Carrier","nets":{"1":"GND","2":"","3":"","4":"U0TX_E","5":"U0RX_E","6":"","7":"GND","8":"","9":"","10":"","11":"","12":"","13":"","14":"ESP_IO0","15":"","16":"","17":"","18":"","19":""}},{"ref":"J3","lcsc":"C2897372","page":"Carrier","nets":{"1":"+5V","2":"GND","3":"","4":"","5":"","6":"","7":"ESP_EN","8":"ESP_IO0","9":"U0RX_C"}},{"ref":"J4","lcsc":"C2897372","page":"Carrier","nets":{"1":"LINK_C2E","2":"LINK_E2C","3":"","4":"","5":"","6":"","7":"","8":"","9":"U0TX_C"}},{"ref":"SW1","lcsc":"C2837523","page":"Carrier","nets":{"1":"ESP_IO0","2":"ESP_IO0","3":"GND","4":"GND"}},{"ref":"R1","lcsc":"C61290","page":"Carrier","nets":{"1":"LED_PC1","2":"LED1_A"}},{"ref":"D1","lcsc":"C330747","page":"Carrier","nets":{"1":"LED1_A","2":"GND"}},{"ref":"R2","lcsc":"C61290","page":"Carrier","nets":{"1":"LED_PC2","2":"LED2_A"}},{"ref":"D2","lcsc":"C330760","page":"Carrier","nets":{"1":"LED2_A","2":"GND"}},{"ref":"R3","lcsc":"C61290","page":"Carrier","nets":{"1":"U0RX_C","2":"U0RX_E"}},{"ref":"R4","lcsc":"C66649","page":"Carrier","nets":{"1":"U0TX_E","2":"U0TX_C"}},{"ref":"U1","lcsc":"C2869734","page":"Carrier","nets":{"1":"+5V","2":"GND","3":"+5V_DK","4":"","5":"GND","6":"+5V_DK"}},{"ref":"C1","lcsc":"C15849","page":"Carrier","nets":{"1":"+5V","2":"GND"}}], LAYOUT = {"J1":[200,560,0],"J2":[450,560,0],"J3":[760,600,0],"J4":[1010,600,0],"R3":[700,400,0],"R4":[900,400,0],"U1":[820,270,0],"C1":[680,270,0],"R1":[100,280,0],"D1":[250,280,0],"R2":[100,200,0],"D2":[250,200,0],"SW1":[150,70,0]}, TITLES = [["TWINDESK REV D DIY: CARRIER FOR ESP32-DEVKITC V4 + ESP32-C3-ZERO (through-hole; U1, C1 SMD by JLCPCB)",40,800],["A1 ESP32-DevKitC V4: J1 = left row (3V3 ... 5V), J2 = right row (GND ... CLK), pin 1 at antenna end",40,760],["A2 ESP32-C3-Zero: J3 = pins 1-9 (5V ... GP5), J4 = pins 18-10 (GP21 ... GP6), pin 1 at USB-C end",600,720],["UART0 SERIES R3 330, R4 1k (C3 UART1 <-> ESP32 U0RXD/U0TXD)",600,440],["5 V: C3 VBUS -> LM66100 IDEAL DIODE -> DEVKIT 5V PIN",600,340],["STATUS LEDS (PC 1 green, PC 2 blue)",40,330],["BUTTON: GPIO0 TO GND (tap = switch PC, hold = pair)",40,120]];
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
