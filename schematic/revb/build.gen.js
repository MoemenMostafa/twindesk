// Runs inside EasyEDA Pro. Places the rev B sheet from netlist + layout, then saves a screenshot.
const projectId = '638a97b06f2ecc6f4021fe8ddf4dc13334174a1d3714e94f31c2559b69ef4573';
const PARTS = [{"ref":"U7","lcsc":"C51118","page":"Rev B","nets":{"1":"+5V","2":"GND","3":"+5V","5":"+3V3"}},{"ref":"C20","lcsc":"C15850","page":"Rev B","nets":{"1":"+5V","2":"GND"}},{"ref":"C21","lcsc":"C45783","page":"Rev B","nets":{"1":"+3V3","2":"GND"}},{"ref":"F1","lcsc":"C69688","page":"Rev B","nets":{"1":"+5V","2":"VBUS_A"}},{"ref":"C24","lcsc":"C45783","page":"Rev B","nets":{"1":"VBUS_A","2":"GND"}},{"ref":"J4","lcsc":"C46407","page":"Rev B","nets":{"1":"VBUS_A","2":"USBA1_DM","3":"USBA1_DP","4":"GND","5":"GND","6":"GND"}},{"ref":"J5","lcsc":"C46407","page":"Rev B","nets":{"1":"VBUS_A","2":"USBA2_DM","3":"USBA2_DP","4":"GND","5":"GND","6":"GND"}},{"ref":"U8","lcsc":"C7519","page":"Rev B","nets":{"1":"USBA1_DP","2":"GND","3":"USBA1_DM","4":"USBA1_DM","5":"VBUS_A","6":"USBA1_DP"}},{"ref":"U9","lcsc":"C7519","page":"Rev B","nets":{"1":"USBA2_DP","2":"GND","3":"USBA2_DM","4":"USBA2_DM","5":"VBUS_A","6":"USBA2_DP"}},{"ref":"R24","lcsc":"C17561","page":"Rev B","nets":{"1":"USBA1_DP","2":"USBA1_DP_MCU"}},{"ref":"R25","lcsc":"C17561","page":"Rev B","nets":{"1":"USBA1_DM","2":"USBA1_DM_MCU"}},{"ref":"R26","lcsc":"C17561","page":"Rev B","nets":{"1":"USBA2_DP","2":"USBA2_DP_MCU"}},{"ref":"R27","lcsc":"C17561","page":"Rev B","nets":{"1":"USBA2_DM","2":"USBA2_DM_MCU"}},{"ref":"A1","lcsc":"C5350143","page":"Rev B","nets":{"1":"ESP_RXD","2":"ESP_TXD","3":"BTN_PAIR","4":"BTN_PC","5":"ISO_A_TX","6":"ISO_A_RX","7":"LED_PC1","8":"LED_PC2","15":"USBA2_DP_MCU","16":"USBA2_DM_MCU","17":"USBA1_DP_MCU","18":"USBA1_DM_MCU","19":"ESP_EN","20":"ESP_IO0","22":"GND","23":"+5V","33":"GND"}},{"ref":"U1","lcsc":"C701341","page":"Rev B","nets":{"1":"GND","2":"+3V3","3":"ESP_EN","15":"GND","25":"ESP_IO0","34":"ESP_RXD","35":"ESP_TXD","38":"GND","39":"GND"}},{"ref":"R20","lcsc":"C17414","page":"Rev B","nets":{"1":"ESP_EN","2":"+3V3"}},{"ref":"C43","lcsc":"C28323","page":"Rev B","nets":{"1":"ESP_EN","2":"GND"}},{"ref":"C44","lcsc":"C15850","page":"Rev B","nets":{"1":"+3V3","2":"GND"}},{"ref":"C45","lcsc":"C49678","page":"Rev B","nets":{"1":"+3V3","2":"GND"}},{"ref":"SW1","lcsc":"C49274335","page":"Rev B","nets":{"1":"BTN_PC","2":"GND"}},{"ref":"SW2","lcsc":"C318884","page":"Rev B","nets":{"1":"BTN_PAIR","2":"BTN_PAIR","3":"GND","4":"GND"}},{"ref":"R22","lcsc":"C17630","page":"Rev B","nets":{"1":"LED_PC1","2":"LED1_A"}},{"ref":"LED1","lcsc":"C2297","page":"Rev B","nets":{"1":"LED1_A","2":"GND"}},{"ref":"R23","lcsc":"C17630","page":"Rev B","nets":{"1":"LED_PC2","2":"LED2_A"}},{"ref":"LED2","lcsc":"C84259","page":"Rev B","nets":{"1":"LED2_A","2":"GND"}},{"ref":"U6","lcsc":"C471590","page":"Rev B","nets":{"1":"+3V3","2":"ISO_A_RX","3":"ISO_A_TX","4":"GND","5":"GND_B","6":"ISO_B_RX","7":"ISO_B_TX","8":"+3V3_B"}},{"ref":"C46","lcsc":"C49678","page":"Rev B","nets":{"1":"+3V3","2":"GND"}},{"ref":"C47","lcsc":"C49678","page":"Rev B","nets":{"1":"+3V3_B","2":"GND_B"}},{"ref":"A2","lcsc":"C5350143","page":"Rev B","nets":{"1":"ISO_B_TX","2":"ISO_B_RX","21":"+3V3_B","22":"GND_B","33":"GND_B"}}], LAYOUT = {"U7":[200,710,0],"C20":[90,650,270],"C21":[310,650,270],"F1":[500,735,0],"C24":[590,670,270],"J4":[720,720,0],"J5":[920,720,0],"A1":[300,410,0],"U1":[640,400,0],"R20":[800,500,90],"C43":[850,500,270],"C44":[900,500,270],"C45":[950,500,270],"SW1":[90,210,0],"SW2":[90,130,0],"R22":[230,210,0],"LED1":[390,210,180],"R23":[230,150,0],"LED2":[390,150,180],"U6":[560,170,0],"C46":[470,100,270],"C47":[650,100,270],"A2":[1050,255,0],"U8":[1200,720,0],"U9":[1200,610,0],"R24":[1400,740,0],"R25":[1400,700,0],"R26":[1400,640,0],"R27":[1400,600,0]}, TITLES = [["POWER: all from PC 1 USB (RP2040-A 5V pin)",40,790],["USB-A HOST PORTS (PIO-USB, 500 mA resettable fuse)",430,790],["RP2040-A (RP2040-Zero module): USB device to PC 1",40,560],["ESP32 (Bluetooth host). UART0 = link + flashing port",520,560],["BUTTONS AND LEDS",40,260],["ISOLATOR (only link to side B)",450,260],["RP2040-B (RP2040-Zero): PC 2 only, GND_B",820,415],["USB-A PROTECTION: ESD at the socket, 22 ohm series at RP2040-A",1130,790]];
const want = 'Rev B';
const pageUuid = 'b45b51aba462b8cd';
const pageName = __CLI__.args.pageName || 'P1';
const base = { projectId, schematicName: 'Schematic1', pageName };
const GND = new Set(['GND', 'GND_B']);
const PWR = new Set(['+3V3', '+3V3_B', '+5V', 'VBUS_A']);
const log = [];
const devs = {};
if (__CLI__.args.clear) {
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
const ONLY = __CLI__.args.only || null;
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
