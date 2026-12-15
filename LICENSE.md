# Licenses

Twindesk is open source and open hardware. Each part of the repository has the license that fits it:

| What | Where | License |
|---|---|---|
| Firmware | `firmware/` | [GPL-3.0](LICENSES/GPL-3.0.txt) (also in `firmware/LICENSE`) |
| PC helper apps and the setup page | `helper/`, `setup/` | [GPL-3.0](LICENSES/GPL-3.0.txt) |
| Board design: schematics, PCB, Gerbers, BOMs, generator scripts | `hardware/` (except `hardware/shell/`), `schematic/` | [CERN-OHL-S-2.0](LICENSES/CERN-OHL-S-2.0.txt) (also in `hardware/LICENSE`) |
| Case: STL files, the scripts that build them, cover markings | `hardware/shell/`, `docs/cover-markings/` | [CERN-OHL-S-2.0](LICENSES/CERN-OHL-S-2.0.txt) |
| Guides, design page, pictures and other documentation | `docs/` (except `docs/cover-markings/`), `README.md`, other `*.md` files | [CC BY-SA 4.0](LICENSES/CC-BY-SA-4.0.txt) |

Copyright © 2026 Moamen Mostafa and Twindesk contributors.

## In short (not legal advice; the license texts decide)

- **Firmware and apps (GPL-3.0):** use, study, change and share them. If you distribute a changed
  version, or a device that runs one, publish its source under GPL-3.0 too.
- **Board and case (CERN-OHL-S-2.0):** you may build, change and sell the hardware. If you make or sell
  hardware based on these files, share your design sources under the same license and point to them
  (the "Source Location") on the product or its documentation.
- **Docs (CC BY-SA 4.0):** reuse and adapt them with credit, under the same license.

The name "Twindesk" and its logo are not covered by these licenses: see [TRADEMARK.md](TRADEMARK.md).

## Third-party code

The firmware is built with ESP-IDF (Apache-2.0, including Espressif's binary Bluetooth/PHY libraries
under Espressif's terms), and the older RP2040 revisions with the Pico SDK (BSD-3-Clause), TinyUSB (MIT)
and Pico-PIO-USB (MIT). None of their source is copied into this repository.
`firmware/patches/esp-idf-5.5.6-peer-conn-params-hook.patch` changes an ESP-IDF file and stays under
Apache-2.0. Details: [docs/revd-diy/firmware-licenses.md](docs/revd-diy/firmware-licenses.md).
