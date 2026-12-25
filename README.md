# Twindesk

<p align="center">
  <a href="https://github.com/MoemenMostafa/twindesk/actions/workflows/build.yml"><img src="https://github.com/MoemenMostafa/twindesk/actions/workflows/build.yml/badge.svg" alt="Build status"></a>
  <a href="LICENSE.md"><img src="https://img.shields.io/badge/firmware-GPL--3.0-blue" alt="Firmware license: GPL-3.0"></a>
  <a href="LICENSE.md"><img src="https://img.shields.io/badge/hardware-CERN--OHL--S--2.0-orange" alt="Hardware license: CERN-OHL-S-2.0"></a>
  <a href="LICENSE.md"><img src="https://img.shields.io/badge/docs-CC%20BY--SA%204.0-lightgrey" alt="Docs license: CC BY-SA 4.0"></a>
  <br>
  <img src="https://img.shields.io/badge/ESP--IDF-v5.5.6-E7352C?logo=espressif&logoColor=white" alt="ESP-IDF v5.5.6">
  <img src="https://img.shields.io/badge/Bluetooth-LE%20%2B%20Classic-0082FC?logo=bluetooth&logoColor=white" alt="Bluetooth LE and Classic">
  <img src="https://img.shields.io/badge/works%20with-Windows%20%7C%20macOS%20%7C%20Linux-555" alt="Works with Windows, macOS and Linux">
  <img src="https://img.shields.io/badge/open%20hardware-DIY%20kit-2ea44f" alt="Open hardware DIY kit">
</p>

**One Bluetooth keyboard and mouse for two computers.** Move the mouse past the edge of one screen
and it carries on onto the other computer, with the keyboard following. Nothing to install on the PCs,
no cables to them, and it works with Windows, macOS and Linux.

Software switches such as Deskflow, Barrier or Synergy need an app on every PC, and many work laptops
don't allow that. Twindesk is a small box instead: to each PC it is just a Bluetooth keyboard and mouse.

Twindesk is open source and open hardware: firmware, PC helper apps, board and case are all in this
repository. Rev D, the current revision, is a DIY kit built from two off-the-shelf ESP32 dev boards on
a small through-hole carrier.

<p align="center">
  <img src="docs/media/twindesk-demo.gif" alt="Animation: two separate PCs, each with its own screen, and one keyboard and mouse connected to a small Twindesk box. Typing appears on PC 1's screen; the pointer moves past the right edge of PC 1's screen onto PC 2's screen, the box's light changes from green to blue, and typing now appears on PC 2's screen" width="800">
</p>

## What it does

- **Edge switching.** Push the pointer off the shared edge of PC 1's screen and it appears on PC 2's,
  and back. The keyboard goes to whichever PC has the pointer.
- **Feels native.** Each PC still accelerates the mouse the way its OS does; the switch models that
  curve to know where the pointer is, so the hand-over happens at the real screen edge.
- **Both PCs stay connected.** The switch holds a Bluetooth LE link to each PC at the same time, so
  switching is instant, with no reconnecting.
- **Your own keyboard and mouse.** Bluetooth Classic and Bluetooth LE keyboards and mice pair to the
  switch, not to the PCs.
- **Any desk.** PC 1 left or right of PC 2, any screen sizes, any OS mix. Set up once from the
  [setup page](https://moemenmostafa.github.io/twindesk/setup/), or let the small helper app for macOS or Linux report the screen and OS.
- **One cable.** A single USB-C cable powers the box; the same cable updates both chips.

**Limits:** Bluetooth keyboards don't work in a PC's BIOS, boot menu or disk-unlock screen, each PC
needs Bluetooth LE, and Bluetooth adds a few milliseconds compared with a USB cable.

## How it works

```mermaid
flowchart LR
  KB[Bluetooth keyboard] -- Classic / LE --> E
  MS[Bluetooth mouse] -- Classic / LE --> E
  subgraph Twindesk rev D
    E["ESP32-DevKitC V4<br/>keyboard and mouse host,<br/>edge switching"] -- UART --> C["ESP32-C3-Zero<br/>Bluetooth LE keyboard + mouse"]
  end
  C -- "Bluetooth LE: Twindesk PC 1" --> P1[PC 1]
  C -- "Bluetooth LE: Twindesk PC 2" --> P2[PC 2]
  USB[USB-C power] --> C
```

The ESP32 can't keep four Bluetooth links (keyboard, mouse, two PCs) steady on its own, so the work is
split: the ESP32 talks to your keyboard and mouse and decides which PC gets the input; the ESP32-C3
holds the links to both PCs. The design page [`docs/twindesk.html`](docs/twindesk.html) has the full
picture, with a 3D view of the board and case (download it and open it in a browser).

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/revd-diy/turntable-dark.webp">
    <img src="docs/revd-diy/turntable-light.webp" alt="Rev D turning slowly, pulled apart: the printed cover with TWINDESK and the PC 1 and PC 2 marks on top, the green carrier board with the ESP32-DevKitC and the blue ESP32-C3-Zero plugged in, and the printed base below" width="800">
  </picture>
</p>

<p align="center">
  <b>Turn it yourself:</b> <a href="docs/revd-diy/assembly.stl">board and case in 3D</a> ·
  printable case: <a href="hardware/shell/Twindesk_RevD_DIY_base.stl">base</a>,
  <a href="hardware/shell/Twindesk_RevD_DIY_cover.stl">cover</a>,
  <a href="hardware/shell/Twindesk_RevD_DIY_button.stl">button</a>
  (GitHub opens them in its 3D viewer)
</p>

## Twindesk or DeskHop?

[DeskHop](https://github.com/hrvach/deskhop) by Hrvoje Čavrak is an open source switch that also moves the pointer from one computer to the other at the screen edge, with nothing installed on them. The main difference is how the box connects to your desk.

| | DeskHop | Twindesk rev D |
|---|---|---|
| To the two PCs | USB cable to each one | Bluetooth LE to each one |
| Keyboard and mouse | USB | Bluetooth Classic or LE |
| Built around | Two Raspberry Pi Picos | ESP32-DevKitC and ESP32-C3-Zero |
| Power | From the PCs | Its own USB-C cable |

Take DeskHop if your keyboard and mouse are USB and you don't mind the cables, or if you need the keyboard before the system starts, because Bluetooth keyboards don't work in a PC's BIOS or disk-unlock screen. It is also the older project and its parts cost less than €15.

Take Twindesk if your keyboard and mouse are Bluetooth and you don't want a cable from the box to either PC.

## Get one

<p align="center">
  <img src="docs/revd-diy/kit.png" alt="Everything in the rev D kit laid out flat: the black printed case cover and base, the green carrier board with its white silkscreen and the two small SMD parts already fitted, two long and two short black female headers, the tall button and its printed cap, a green and a blue LED, and four resistors" width="800">
  <br><sub>What's in the kit (render): printed case, carrier with U1 and C1 already soldered, headers, button, two LEDs and four resistors. You add an ESP32-DevKitC V4 and an ESP32-C3-Zero.</sub>
</p>

| | Route | Start here |
|---|---|---|
| 🔧 | **Build the kit:** solder a handful of through-hole parts on the carrier, plug in an ESP32-DevKitC V4 and an ESP32-C3-Zero, flash both | [Build guide](docs/guide/build-guide.md) |
| ⚡ | **Flash it:** both chips from Chrome or Edge, nothing to install, or download the files from the latest release | [Browser flasher](https://moemenmostafa.github.io/twindesk/flash/) · [Releases](https://github.com/MoemenMostafa/twindesk/releases/latest) |
| 🖥️ | **Use it:** pair the keyboard, mouse and both PCs, set up your desk | [User guide](docs/guide/user-guide.md) |
| 🛒 | **Get the kit:** Solder kit $34 or No-solder kit $49, without the two dev boards. Ships from Germany to Europe, Canada and Asia, not to the USA for now | [Tindie](https://www.tindie.com/products/mosdiy/twindesk-rev-d-kit-solder-or-no-solder/) |
| 🏭 | **Make your own boards:** Gerbers and order notes for JLCPCB | [`hardware/jlcpcb-revd-diy/`](hardware/jlcpcb-revd-diy/ORDER_NOTES.md) |

## Status

| | Rev D |
|---|---|
| ✅ | Firmware runs on the bench: Bluetooth keyboard and mouse, Mac and Linux PCs connected at once, edge switching, chatter filter, helpers for macOS and Linux |
| ✅ | Flashing both chips through the one USB-C cable |
| ⏳ | Carrier PCB: routed and checked (R3 330 Ω, LM66100 ideal diode, room for DevKitC clones); **first batch ordered from JLCPCB on 2026-12-20** as bare boards, not delivered or tested yet |
| ⏳ | Case: drawn from caliper measurements of both dev boards and **printed** (34 g for base, cover and button cap); fit with the carrier and both boards is checked once the PCBs arrive |
| ⏳ | Windows: pairs as a standard Bluetooth keyboard and mouse; not yet tested in daily use |

<p align="center">
  <img src="docs/revd-diy/photo-case-printed.jpg" alt="Photo of the printed Twindesk case, closed and empty, sitting on the breadboard prototype with the ESP32-DevKitC and the ESP32-C3-Zero wired with jumpers behind it" width="700">
  <br><sub>First build photo: the printed case, closed and still empty, on the breadboard prototype that runs the firmware today. The boards go inside once the carrier PCBs arrive.</sub>
</p>

⭐ **Star or watch the repo to follow along:** the first carrier boards are on order, and more build
photos and test results will land here. The build log with each step as it happens is on
[Hackaday.io](https://hackaday.io/project/207900-twindesk).

## Repository

| Folder | What's in it |
|---|---|
| [`firmware/esp32-revd/`](firmware/esp32-revd/) | Rev D, ESP32: keyboard and mouse host, edge switching (`km_core`), console |
| [`firmware/c3-revd/`](firmware/c3-revd/) | Rev D, ESP32-C3: Bluetooth LE keyboard + mouse to both PCs, console bridge for flashing |
| [`firmware/flash/`](firmware/flash/) | Browser flasher page and firmware manifests ([live](https://moemenmostafa.github.io/twindesk/flash/)); `release.sh` builds the images |
| [`firmware/tests/`](firmware/tests/) | Host tests for the shared logic (`make -C firmware/tests run`) |
| [`helper/`](helper/) | Twindesk helper apps for macOS (menu bar) and Linux (top bar) |
| [`setup/`](setup/) | Setup page: tell the switch about your desk from any browser ([live](https://moemenmostafa.github.io/twindesk/setup/)) |
| [`schematic/revd-diy/`](schematic/revd-diy/) | Rev D netlist and placement scripts, the source of truth for the carrier |
| [`hardware/easyeda-revd-diy/`](hardware/easyeda-revd-diy/), [`hardware/jlcpcb-revd-diy/`](hardware/jlcpcb-revd-diy/) | Rev D EasyEDA Pro project, Gerbers and order notes |
| [`hardware/revd-diy-kit/`](hardware/revd-diy-kit/) | Kit packing list |
| [`hardware/shell/`](hardware/shell/) | Printable cases (STL) for revs B–D and the scripts that build them |
| [`docs/`](docs/) | Guides, design page, bench notes, [design notes](docs/design-notes/) |

## Earlier revisions

Revs A–C connect to the PCs by USB cable instead of Bluetooth: two RP2040s act as USB keyboard + mouse,
one per PC, behind a galvanic isolator, with an ESP32 as the Bluetooth host. They are kept for reference
and for anyone who prefers wires.

| Rev | Board | Files |
|---|---|---|
| A | 96 × 58 mm, 97 parts, machine assembly, USB-A host ports | `hardware/easyeda/`, `hardware/jlcpcb/`, `schematic/` |
| B | Two RP2040-Zero modules on a hand-reflow carrier, 29 parts | `hardware/easyeda-revb/`, `hardware/jlcpcb-revb/`, `schematic/revb/` |
| C | Bare RP2040s, PC 1 / PC 2 USB-C on the side edges, 88 parts, machine assembly | `hardware/easyeda-revc/`, `hardware/jlcpcb-revc/`, `schematic/revc/` |

Their firmware lives in `firmware/esp32-bt/`, `firmware/rp2040-a/` and `firmware/rp2040-b/`; see
[`firmware/README.md`](firmware/README.md). None of them has been built in quantity.

## Contributing

Bug reports, test results with your own keyboard, mouse and PCs, fixes and ideas are welcome: see
[CONTRIBUTING.md](CONTRIBUTING.md). Security problems: [SECURITY.md](SECURITY.md).

## License

Firmware and apps: GPL-3.0. Board and case: CERN-OHL-S-2.0. Docs and pictures: CC BY-SA 4.0. Details in
[LICENSE.md](LICENSE.md). The name "Twindesk" is not part of the licenses: see [TRADEMARK.md](TRADEMARK.md).
