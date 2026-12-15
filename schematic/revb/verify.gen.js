// Compares the EasyEDA netlist with expected.json (rev B).
const EXP = {"U7":{"lcsc":"C51118","nets":{"1":"+5V","2":"GND","3":"+5V","5":"+3V3"}},"C20":{"lcsc":"C15850","nets":{"1":"+5V","2":"GND"}},"C21":{"lcsc":"C45783","nets":{"1":"+3V3","2":"GND"}},"F1":{"lcsc":"C69688","nets":{"1":"+5V","2":"VBUS_A"}},"C24":{"lcsc":"C45783","nets":{"1":"VBUS_A","2":"GND"}},"J4":{"lcsc":"C46407","nets":{"1":"VBUS_A","2":"USBA1_DM","3":"USBA1_DP","4":"GND","5":"GND","6":"GND"}},"J5":{"lcsc":"C46407","nets":{"1":"VBUS_A","2":"USBA2_DM","3":"USBA2_DP","4":"GND","5":"GND","6":"GND"}},"U8":{"lcsc":"C7519","nets":{"1":"USBA1_DP","2":"GND","3":"USBA1_DM","4":"USBA1_DM","5":"VBUS_A","6":"USBA1_DP"}},"U9":{"lcsc":"C7519","nets":{"1":"USBA2_DP","2":"GND","3":"USBA2_DM","4":"USBA2_DM","5":"VBUS_A","6":"USBA2_DP"}},"R24":{"lcsc":"C17561","nets":{"1":"USBA1_DP","2":"USBA1_DP_MCU"}},"R25":{"lcsc":"C17561","nets":{"1":"USBA1_DM","2":"USBA1_DM_MCU"}},"R26":{"lcsc":"C17561","nets":{"1":"USBA2_DP","2":"USBA2_DP_MCU"}},"R27":{"lcsc":"C17561","nets":{"1":"USBA2_DM","2":"USBA2_DM_MCU"}},"A1":{"lcsc":"C5350143","nets":{"1":"ESP_RXD","2":"ESP_TXD","3":"BTN_PAIR","4":"BTN_PC","5":"ISO_A_TX","6":"ISO_A_RX","7":"LED_PC1","8":"LED_PC2","15":"USBA2_DP_MCU","16":"USBA2_DM_MCU","17":"USBA1_DP_MCU","18":"USBA1_DM_MCU","19":"ESP_EN","20":"ESP_IO0","22":"GND","23":"+5V","33":"GND"}},"U1":{"lcsc":"C701341","nets":{"1":"GND","2":"+3V3","3":"ESP_EN","15":"GND","25":"ESP_IO0","34":"ESP_RXD","35":"ESP_TXD","38":"GND","39":"GND"}},"R20":{"lcsc":"C17414","nets":{"1":"ESP_EN","2":"+3V3"}},"C43":{"lcsc":"C28323","nets":{"1":"ESP_EN","2":"GND"}},"C44":{"lcsc":"C15850","nets":{"1":"+3V3","2":"GND"}},"C45":{"lcsc":"C49678","nets":{"1":"+3V3","2":"GND"}},"SW1":{"lcsc":"C49274335","nets":{"1":"BTN_PC","2":"GND"}},"SW2":{"lcsc":"C318884","nets":{"1":"BTN_PAIR","2":"BTN_PAIR","3":"GND","4":"GND"}},"R22":{"lcsc":"C17630","nets":{"1":"LED_PC1","2":"LED1_A"}},"LED1":{"lcsc":"C2297","nets":{"1":"LED1_A","2":"GND"}},"R23":{"lcsc":"C17630","nets":{"1":"LED_PC2","2":"LED2_A"}},"LED2":{"lcsc":"C84259","nets":{"1":"LED2_A","2":"GND"}},"U6":{"lcsc":"C471590","nets":{"1":"+3V3","2":"ISO_A_RX","3":"ISO_A_TX","4":"GND","5":"GND_B","6":"ISO_B_RX","7":"ISO_B_TX","8":"+3V3_B"}},"C46":{"lcsc":"C49678","nets":{"1":"+3V3","2":"GND"}},"C47":{"lcsc":"C49678","nets":{"1":"+3V3_B","2":"GND_B"}},"A2":{"lcsc":"C5350143","nets":{"1":"ISO_B_TX","2":"ISO_B_RX","21":"+3V3_B","22":"GND_B","33":"GND_B"}}};
try { await eda.sch_Document.waitForAllDocsConsistent(); } catch (e) {}
const n = JSON.parse(await eda.sch_Netlist.getNetlist());
const got = {};
for (const c of Object.values(n.components)) if (c.props.Designator) got[c.props.Designator] = c;
const bad = [];
for (const [ref, e] of Object.entries(EXP)) {
  const c = got[ref];
  if (!c) { bad.push(ref + ' missing'); continue; }
  if (c.props['Supplier Part'] !== e.lcsc) bad.push(ref + ' part ' + c.props['Supplier Part']);
  for (const [pin, info] of Object.entries(c.pinInfoMap)) {
    const want = e.nets[pin] || '';
    if ((info.net || '') !== want) bad.push(ref + '.' + pin + ' got "' + info.net + '" want "' + want + '"');
  }
}
for (const ref of Object.keys(got)) if (!EXP[ref]) bad.push('extra ' + ref);
return { components: Object.keys(got).length, mismatches: bad };
