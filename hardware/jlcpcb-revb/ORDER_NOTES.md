# JLCPCB order text, Edge KM Switch rev B

## Product description (customs declaration)

Category: **Consumer Electronics**, sub-type closest to "Computer peripherals / accessories".

```text
Bare control board for a USB keyboard and mouse switch (KVM-type accessory) for personal computers. Low voltage, 5 V USB powered. Not a finished product, no enclosure, no battery, no radio module fitted.
```

## Remarks (PCB + PCBA)

```text
1. The two notches in the back edge of the outline are intentional (clearance for modules soldered by the customer). Please keep them; they are not slots or cut-outs inside the board.
2. A1, A2 (RP2040-Zero) and U1 (ESP32 module) are left out of the BOM on purpose. Do not place or source them; the customer solders them by hand. Solder paste on their pads is fine.
3. J4 and J5 (through-hole USB-A sockets) are also left out of the BOM on purpose. Do not fit them; the customer solders them.
4. U8, U9 (USBLC6-2SC6, SOT-23-6): pin 1 per the silkscreen dot. Please check the orientation in the DFM preview.
5. No castellated holes and no edge plating. The long pads at the module edges are normal SMD pads.
```
