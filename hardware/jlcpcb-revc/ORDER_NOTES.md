# JLCPCB order text, Edge KM Switch rev C

Board: 96 × 46 mm, 2 layers, 1.6 mm FR-4. Rule check 0 errors, every connection routed.
Machine assembly of all 88 parts (top side): two RP2040s (QFN-56), their flash (USON-8), the ESP32 module,
the side USB-C sockets and the through-hole USB-A sockets. BOM and placement files are in this folder.

## Product description (customs declaration)

Category: **Consumer Electronics**, sub-type closest to "Computer peripherals / accessories".

```text
Assembled control board for a USB keyboard and mouse switch (KVM-type accessory) for personal computers. Low voltage, 5 V USB powered. Not a finished product, no enclosure, no battery.
```

## Remarks (PCB + PCBA)

```text
1. J2 and J3 (USB-C, C165948) sit on the left and right board edges, facing outwards. This is intended.
2. J4 and J5 (USB-A, C46407) are through-hole: please fit them by hand or wave solder after reflow.
3. U2 and U4 (RP2040, QFN-56): pin 1 per the silkscreen dot; the centre pad is GND and needs paste.
4. U10, U11, U12, U13 (USBLC6-2SC6, SOT-23-6): pin 1 per the silkscreen dot. Please check the orientation in the DFM preview.
5. No castellated holes and no edge plating.
```

## Firmware

RP2040-A and RP2040-B: `-DKM_BOARD=revc` (see `firmware/README.md`). New boards start in BOOTSEL mode with blank flash:
hold BOOT, plug in the PC, copy the `.uf2`.
