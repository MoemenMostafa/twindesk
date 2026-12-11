# Edge KM Switch rev B: shopping list and prices

Prices collected 2026-12-08. LCSC and JLCPCB prices are in USD. AliExpress showed EUR (German store).
Shipping, customs and VAT depend on your country and are not included unless shown.

## 0. Final order: 2 boards, hand-soldered, prices checked 2026-12-11

Checked against `~/Workspace/parts-inventory` first. Already owned, so not bought:

| Part | Owned | Used for |
|---|---|---|
| RP2040-Zero | 2 | A1, A2 of board 1 (board 2 needs 2 more: from AliExpress, below) |
| 100 nF MLCC **0603** | 100 | C45, C46, C47 (0603 fits the 0805 pads when soldering by iron) |
| 10 kΩ **0603** | 80 | R20 (same) |

`inv.py check` reports 0 of 15 lines owned unless you add `--allow-smaller` and the package is written `0603`. `parts.csv` has `603`, so the tool misses these two parts.

### LCSC only: upload `hardware/revb-lcsc-order.xlsx` (or paste `revb-lcsc-order.txt`) in the BOM tool

18 lines, quantities for **exactly 1 board**, ignoring the inventory (the xlsx has a **Note** column marking C49678, C17414 and C5350143 as already owned). In LCSC's BOM tool set **Quantity Multiplier = 2** for two boards. Priced 2026-12-11 with LCSC minimums, without the RP2040-Zero row: ×1 ≈ **$14.30**, ×2 ≈ **$18.10** (with it: $26.33 / $42.16). **The RP2040-Zero row stays in the list for completeness, but you buy compatible ones on amazon.de (≈ €2.25 each): you remove it from the LCSC cart.** Check that they match the RP2040-Zero layout (18 × 23.5 mm, 23 edge pads, USB-C at the top, same GP pin order), not the "Super Mini". The table below is the older 2-board order without owned parts.
order too, so there is no AliExpress order.

| LCSC | Part | Qty | Unit | Line | Stock |
|---|---|---|---|---|---|
| C471590 | π122U31 isolator | 5 | $0.2908 | $1.45 | 3,640 |
| C51118 | AP2112K-3.3TRG1 | 5 | $0.1685 | $0.84 | 12,945 |
| C69688 | nSMD050 fuse 1206 | 20 | $0.0425 | $0.85 | 14,320 |
| C46407 | USB-A socket THT | 10 | $0.0514 | $0.51 | 930 |
| C7519 | USBLC6-2SC6 | 5 | $0.1745 | $0.87 | ⚠️ **35** |
| C49274335 | TS-1187UWS 6×6×4.3 (SW1) | 5 | $0.1379 | $0.69 | 670 |
| C318884 | TS-1187A-B-A-B (SW2) | 20 | $0.0198 | $0.40 | 65,860 |
| C2297 | Green LED 0805 | 50 | $0.0166 | $0.83 | 2.75 M |
| C84259 | Blue LED 0805 | 20 | $0.0268 | $0.54 | 62,240 |
| C15850 | 10 µF 0805 | 20 | $0.0223 | $0.45 | 1.5 M |
| C45783 | 22 µF 0805 | 20 | $0.0733 | $1.47 | 564,200 |
| C28323 | 1 µF 0805 | 10 | $0.0282 | $0.28 | 153,900 |
| C17630 | 330 Ω 0805 | 100 | $0.0031 | $0.31 | 679,800 |
| C17561 | 22 Ω 0805 | 100 | $0.0041 | $0.41 | 287,900 |
| C701341 | ESP32-WROOM-32E-N4 (U1), genuine | 2 | $3.7992 | $7.60 | 2,885 |

⚠️ C7519 (USBLC6-2SC6) dropped from 10,895 to 35 in stock in three days. Two boards need 4, so 5 is enough. Order soon.

### AliExpress: 2 RP2040-Zeros for board 2

| Qty | Part | Listing | Parts | Shipping | Import charges | Total |
|---|---|---|---|---|---|---|
| 2 | RP2040-Zero, 2 MB flash | [TZT teng Official Store](https://de.aliexpress.com/item/1005008603095009.html), 10,000+ sold, 5★ | €3.11 | €3.82 | €5.95 | **€12.88** |

Checkout total as shown on 2026-12-11. Delivery Jan 2–16. The LCSC Waveshare Zero (C5350143, $6.02 each) was the other option.

**Both shops together: $17.50 (LCSC, plus shipping) + €12.88 (AliExpress, shipping and import charges included).**

If you'd rather use 0805 parts for C45–C47 and R20, add back C49678 ×20 (≈$0.28) and C17414 ×100 (≈$0.32).

## Summary

| Route | Boards built | Total before shipping | Shipping |
|---|---|---|---|
| **A. Cheapest: AIVON bare PCB + AliExpress modules + LCSC small parts, solder it yourself** | 1 (small parts cover 5) | **≈ $23** ($1 + €8.67 + $11.89) | AIVON $0 (credit), AliExpress free over €10 (Choice), LCSC extra |
| B. AIVON bare PCB + everything from LCSC (genuine Waveshare Zeros) | 1 (small parts cover 5) | ≈ $28.70 | AIVON $0, LCSC extra |
| C. JLCPCB Economic PCBA of the small parts; you solder the 2 Zeros, the ESP32 and the 2 USB-A sockets | 2 | ≈ $38 + €3.29 per board for the ESP32 (Zeros you already have) | $25.08 UPS (US quote), cheaper options at checkout |
| C. same | 5 | ≈ $41 + €3.29 per board for the ESP32 | as above |
| D. AIVON PCBA | 2 | Quote needed: the $30 credit only covers the PCB part ($5 → $1). Assembly and parts are extra | — |

Each extra board on route A costs about €8.67 more (2 Zeros + 1 ESP32). The LCSC small parts already cover 5 boards.

## 1. Bare PCB

| Maker | Spec | Price | Shipping |
|---|---|---|---|
| **AIVON** (first order) | 96 × 58 mm, 2 layers, 1.6 mm, HASL, green, 5 pcs, 24 h | **$1.00** ($5.00 list − $30 credit) | **$0** ($30 quote, covered by $30 shipping credit; first bare-PCB order only) |
| JLCPCB | same | $4.00 web, $2.00 in the JLCONE desktop app | $25.08 UPS Express Saver (DDP, US quote, 0.22 kg) |

Upload: `hardware/jlcpcb-revb/Gerber_EdgeKMSwitch_RevB.zip`. No stencil needed for iron soldering.

## 2. AliExpress (modules)

| Qty | Part | Listing price | Notes |
|---|---|---|---|
| 2 | RP2040-Zero (2 MB flash) | €2.69 each (Tenstar, 10k+ sold) · €3.65 (XCW) · €4.39 (Waveshare-style listing) | ⚠️ Clones: check the photo matches 18 × 23.5 mm, 23 edge pads, USB-C at the top, and the same GP pin order as Waveshare's. We only rely on the edge pads |
| 1 | ESP32-WROOM-32E **N4** (4 MB, PCB antenna) | €3.29 (1,000+ sold) · €3.75 | Pick the **32E** variant, not 32UE (external antenna) or the old 32/32D |
| | **Subtotal** | **≈ €8.67** | Choice items usually ship free over €10; add one more Zero as a spare to cross that |

## 3. LCSC (small parts; minimum order quantities)

| LCSC | Part | Per board | Buy | Cost | Covers |
|---|---|---|---|---|---|
| C471590 | π122U31 isolator (SOIC-8) | 1 | 5 | $1.45 | 5 boards |
| C51118 | AP2112K-3.3 regulator (SOT-23-5) | 1 | 5 | $0.84 | 5 |
| C69688 | nSMD050 resettable fuse (1206) | 1 | 20 | $0.85 | 20 |
| C46407 | USB-A socket, through-hole | 2 | 10 | $0.51 | 5 |
| C7519 | USBLC6-2SC6 ESD protection (SOT-23-6), one per USB-A port | 2 | 10 | $1.75 | 5 |
| C17561 | 22 Ω 0805, USB-A D+/D− series | 4 | 100 | $0.47 | 25 |
| C49274335 | Tall 6 × 6 × 4.3 mm switch (SW1) | 1 | 5 | $0.69 | 5 |
| C318884 | 5.1 mm switch (SW2) | 1 | 20 | $0.40 | 20 |
| C2297 | Green LED 0805 | 1 | 50 | $0.83 | 50 |
| C84259 | Blue LED 0805 | 1 | 20 | $0.54 | 20 |
| C15850 | 10 µF 0805 | 2 | 20 | $0.45 | 10 |
| C45783 | 22 µF 0805 | 2 | 20 | $1.87 | 10 |
| C28323 | 1 µF 0805 | 1 | 10 | $0.28 | 10 |
| C49678 | 100 nF 0805 | 3 | 20 | $0.28 | 6 |
| C17414 | 10 kΩ 0805 | 1 | 100 | $0.32 | 100 |
| C17630 | 330 Ω 0805 | 2 | 100 | $0.36 | 50 |
| | **Subtotal** | | | **$11.89** | **5 boards** |

Route B adds to this LCSC cart: C5350143 RP2040-Zero ×2 at $6.02 (149 in stock) and C701341 ESP32-WROOM-32E-N4 ×1 at $3.80.

## 3b. Everything from AliExpress (one order instead of LCSC + AliExpress)

Search results read 2026-12-08 (de store, EUR). Product pages were not opened, so check each listing's variant
(size, value, quantity) before buying. Kits leave plenty of spares; this covers 5 boards except the ESP32.

| Part (refs) | Listing | Pick | Price |
|---|---|---|---|
| π122U31 isolator (U6) | [10 pcs 12xU3x isolators](https://de.aliexpress.com/item/1005010490453912.html), 334 sold | variant **122U31** | €1.79 |
| AP2112K-3.3 regulator (U7) | [10 pcs AP2112K-3.3TRG1](https://de.aliexpress.com/item/1005005807114594.html), 582 sold | 3.3 V | €2.29 |
| USBLC6-2SC6 ESD (U8, U9) | [USBLC6-2SC6 SOT-23-6](https://de.aliexpress.com/item/1005007348100430.html), 664 sold | 10 pcs | €1.79 |
| 500 mA resettable fuse 1206 (F1) | [50 pcs 0.5 A 1206 PPTC (nSMD050)](https://de.aliexpress.com/item/1005008522831849.html) | 6 V | €3.49 |
| USB-A socket, 90°, through-hole (J4, J5) | [10 pcs USB 2.0 A female, 4 pins + 2 legs](https://de.aliexpress.com/item/1005009379183012.html), 333 sold | **90°** | €1.65 |
| 5.1 × 5.1 mm switch (SW2) | [50 pcs TS-1187A-B-A-B](https://de.aliexpress.com/item/1005013315210050.html) (exact part) | — | €1.68 |
| 6 × 6 × 4.3 mm switch (SW1) | [50 pcs 6.2 × 6.2 SMD, H = 4.3 mm](https://de.aliexpress.com/item/1005007177399908.html), 102 sold | **4.3 mm** | €2.95 |
| 0805 LEDs green + blue (LED1, LED2) | [6 colours × 100 SMD LEDs](https://de.aliexpress.com/item/1005009851657207.html), 419 sold | **0805** | €3.19 |
| 0805 resistors 10 kΩ, 330 Ω, 22 Ω | [2000 pcs 0805 kit, 80 values 10 Ω–1 MΩ](https://de.aliexpress.com/item/1005010228769766.html), 820 sold | — | €5.19 |
| 0805 capacitors 100 nF, 1 µF, 10 µF, 22 µF | [100 pcs 0805 ceramic, per value](https://de.aliexpress.com/item/32903313311.html), 248 sold | 4 variants, one per value | ≈ €2 each |
| ESP32-WROOM-32E-N4 (U1) | [ESP32-WROOM-32E original](https://de.aliexpress.com/item/1005008067662376.html), 1,000+ sold | **N4** | €3.29 each |
| | **Total** (5 boards of small parts + 1 ESP32) | | **≈ €35** |

⚠️ **SW1:** the board has the 2-pad footprint of the J-lead C49274335 (pads 1.8 mm square, 5.8 mm apart).
AliExpress only sells that type in 1000s. The 6.2 mm 4.3 mm-tall SMD switches above have gull-wing legs that land
outside those pads: bend two diagonal legs down and under, or bridge each to its pad with a short wire. The height,
which the cover's button tab needs, stays 4.3 mm.

⚠️ **One payment is not one shipping fee:** AliExpress charges shipping per seller unless the items are "Choice"
(combined, free over €10). Check the shipping line in the cart; dropping a non-Choice seller for a Choice listing
of the same part usually saves more than the part costs.

### 3c. AliExpress cart test, 2026-12-11 (2 boards, RP2040-Zeros excluded)

Built in a real AliExpress cart (de store, EUR). Checkout was not opened, so import charges are not included.

| Item | Listing | Seller | Price | Shipping |
|---|---|---|---|---|
| ESP32-WROOM-32E-N4 ×2 | 1005008067662376 | DGGR Store | €6.58 | €4.60 |
| π122U31 ×10 (variant 122U31) | 1005010490453912 | Your Cee | €1.85 | €4.53 |
| nSMD050 fuse 1206 ×50 (6 V) | 1005008522831849 | WKS-Electronic-Accessories | €3.49 | €4.53 |
| USB-A 90° DIP 4-pin ×5 | 1005009692885955 | YF Connector | €1.05 | €4.28 |
| TS-1187A-B-A-B ×50 (SW2) | 1005013315210050 | Multifaceted Electronic Components | €1.69 | €4.12 |
| AP2112K-3.3 ×10 | 1005005807114594 | Choice | €2.29 | free (Choice ≥ €10) |
| USBLC6-2SC6 ×10 | 1005007348100430 | Choice | €1.79 | free |
| 6.2 mm switch H 4.3 mm ×50 (SW1, 5-pin) | 1005007177399908 | Choice | €3.69 | free |
| 0805 LED kit 6 × 100 | 1005009851657207 | Choice | €3.69 | free |
| 0805 resistor kit 2000 pcs | 1005010228769766 | Choice | €4.99 | free |
| **Cart total (10 listings)** | | | **€31.11** | **€22.06** → **€53.17** |
| 0805 caps 100 nF, 1 µF, 10 µF, 22 µF (not added: bot check) | 32903313311 | Choice | ≈ €8.90 | free |
| **Estimated AliExpress total** | | | | **≈ €62 + import charges** |

LCSC for the same 2 boards: **$18.10 ≈ €15.50 + LCSC shipping**. AliExpress (≈ €62, shipping included) only wins if
LCSC shipping is over ≈ €46. Most of the AliExpress gap is five sellers each charging €4–5 shipping. **LCSC stays the cheaper route for rev B.**

## 4. JLCPCB Economic PCBA (route C), fees from JLCPCB's fee page (updated Oct 22, 2026)

JLCPCB lists the RP2040-Zero and ESP32-WROOM-32E as **"Standard Only"**, which would push the whole order to
Standard PCBA. So A1, A2 and U1 are marked "not in BOM" and taken out of the BOM and CPL: JLCPCB places the
small parts, you solder the three modules by iron (the long edge pads are for that). J4/J5, the through-hole USB-A sockets, are
also marked "not in BOM": you solder them too, which saves a feeder fee and the hand-solder fee.

| Item | 2 boards | 5 boards |
|---|---|---|
| PCB (5 pcs) | $4.00 | $4.00 |
| Setup | $8.18 | $8.18 |
| Stencil | $1.53 | $1.53 |
| Extended-part feeders: 6 × $3.07 (isolator, regulator, fuse, SW1, blue LED, USBLC6) | $18.42 | $18.42 |
| SMT joints (67 per board × $0.0016) | $0.21 | $0.54 |
| Parts at JLCPCB prices, with minimum order quantities | $5.55 | $8.35 |
| **Total from JLCPCB** | **≈ $37.89** | **≈ $41.02** |
| You add: ESP32-WROOM-32E-N4 from AliExpress (Zeros already owned) | €6.58 | €16.45 |
| You add: USB-A sockets, 2 per board (LCSC C46407, 10 for $0.51) | $0.51 | $0.51 |

No X-ray: the bottom-pad modules are no longer placed by JLCPCB.
Basic parts (no feeder fee): all 0805 caps/resistors (22 Ω included), green LED, SW2.

Files: `hardware/jlcpcb-revb/BOM_EdgeKMSwitch_RevB.xlsx` (15 lines, all with LCSC numbers) and
`CPL_EdgeKMSwitch_RevB.xlsx` (24 placements, no A1/A2/U1/J4/J5).

## 5. Rev C idea: cheaper MCUs for larger runs (LCSC prices at 1,000 pcs, 2026-12-11)

Not for rev B. This only matters once boards are machine-assembled in volume: the two RP2040-Zero modules are the
biggest cost after the ESP32.

What the two MCUs do decides what can replace them:

- **RP2040-A**: USB device to PC 1, two PIO-USB host ports (J4, J5), switching logic. Needs USB device + host at once.
- **RP2040-B**: USB device to PC 2 only, fed by UART through the π122U31 isolator. Any cheap USB-device MCU fits.

| Option | MCU parts per switch | Firmware | Notes |
|---|---|---|---|
| Now: 2 × Waveshare RP2040-Zero (C5350143) | ≈ $9.39 ($4.69 each at 30+) | — | Clones ≈ €1.60 each, but AliExpress/Amazon is no production supply |
| **A. 2 × bare RP2040 on the board** | **≈ $2.98** + 2 × 12 MHz crystal | unchanged | RP2040 (C2040) $0.73 + W25Q16JVUXIQ flash (C2843335) $0.76, × 2. QFN-56: machine assembly |
| **B. Bare RP2040 for A + CH32X035G8U6 for B** | **≈ $1.76** | rewrite B (small: UART → USB HID) | CH32X035G8U6 (C7437027) $0.27: USB device, flash built in, no crystal. Check TinyUSB support first |
| C. CH32V203C8T6 + CH334F hub for A, CH32X035 for B | ≈ $1.13 | rewrite A and B | CH32V203C8T6 (C3001172) $0.47 has one USB device + one USB host port; CH334F (C5187527) $0.39 hub gives the 2 USB-A ports. No PIO-USB |
| B-side alternative: CH9329 (C2838834) | $0.56 instead of $0.27 | none on B; A speaks CH9329's UART protocol | Fixed keyboard + mouse reports, less control; 910 in stock |

**Recommendation:** go to **A** first (≈ $6.40 saved per switch, no firmware change). Move to **B** (≈ $1.20 more saved)
once the RP2040 firmware has run on hardware. **C** saves only ≈ $0.60 more than B for a full rewrite of the hardest firmware.

Other costs at volume:

- **ESP32-WROOM-32E** ($3.31 at 10+, C701341) is then the most expensive part. Keep it: the firmware uses Classic
  Bluetooth, and the cheaper ESP32-C3/S3 are BLE only. A bare ESP32 chip means your own antenna design and RF certification.
- **W25Q16JVUXIQ** at $0.76 is pricey for 16 Mbit; other 16 Mbit flash parts are often cheaper (not priced here).

Prices from the LCSC product API and LCSC search, read 2026-12-11.

## Sources

- LCSC product API (wmsc.lcsc.com), JLCPCB parts library, JLCPCB instant quote, JLCPCB "PCB Assembly Cost" help page,
  AIVON instant PCB quote and welcome-credits page, AliExpress search (de store). All read 2026-12-08.
