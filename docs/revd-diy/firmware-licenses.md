# Firmware license check (rev D DIY kit)

Decision: the firmware under `firmware/` is GPL-3.0 (`firmware/LICENSE`, the unmodified FSF text from `/usr/share/common-licenses/GPL-3`). No per-file headers yet.

**Update 2026-12-15:** the whole project is published as open source: board and case under CERN-OHL-S-2.0, docs under CC BY-SA 4.0, helpers and setup page under GPL-3.0. See `LICENSE.md` at the repository root; this file keeps the firmware check below.

## Method

`grep -rIil "copyright|spdx|license|derived from|adapted from|based on|apache|bsd|mit "` over `firmware/` (build dirs excluded), plus a read of every hit, the build CMake files and the ESP-IDF patch. Report only; nothing was changed or removed.

## Files not written in this project

None found. No source file under `firmware/` carries a copyright, SPDX or license notice, and no vendored third-party source or `managed_components/` is present. Hits were false positives ("limit", "example").

Two files mention third-party code only as a reference, with no copied text identified:

| File | What it says | License of the reference | GPL-3.0 |
|---|---|---|---|
| `firmware/esp32-bt/main/bt_gap.h` | "Compact rewrite of what ESP-IDF's esp_hid_host example (esp_hid_gap.c) does" | ESP-IDF examples: Public Domain / CC0 (Espressif example code) | Compatible. A rewrite; if any lines were copied they are CC0/Apache-2.0 and fine. |
| `firmware/rp2040-a/src/main.c` (line 409) | "Same trick as pico-examples picoboot/button" | pico-examples: BSD-3-Clause | Compatible. Only the technique is referenced. If lines were copied, keep the BSD-3 notice with them. Not part of the rev D build. |

## Dependencies linked into the binaries (not in the repo)

| Dependency | License | GPL-3.0 | Note |
|---|---|---|---|
| ESP-IDF v5.5.6 (Bluedroid, drivers, FreeRTOS, newlib, etc.) | Apache-2.0 (components carry their own notices) | Compatible (Apache-2.0 is one-way compatible into GPL-3.0) | The distributed `.bin` files contain IDF code, so a binary release must keep Apache-2.0 notices and offer source. |
| Espressif precompiled BT controller / PHY / Wi-Fi libs | Espressif proprietary binary blobs, redistribution allowed with ESP chips (ESP-IDF's license terms) | Not source-GPL, but system-library style blobs shipped with IDF; commonly accepted | See Flags. |
| Toolchain runtime (newlib, libgcc) | BSD-style / GPL with runtime exception | Compatible | |
| RP2040 builds only (`rp2040-a`, `rp2040-b`, `rp2040-common`): Pico SDK (BSD-3), TinyUSB (MIT), Pico-PIO-USB (MIT) | permissive | Compatible | Not in the rev D kit. |

## ESP-IDF patch

`firmware/patches/esp-idf-5.5.6-peer-conn-params-hook.patch` modifies `components/bt/host/bluedroid/stack/l2cap/l2c_ble.c` (adds a weak `l2cble_peer_conn_params_hook` and a call to it). That file is Apache-2.0 (Espressif), so the patch is a derivative of Apache-2.0 code. It is distributed as a patch file in this repo, applied locally to ESP-IDF in place; ESP-IDF itself is not redistributed. The patch has no own license header; as a modification of Apache-2.0 code it stays under Apache-2.0 regardless of the repo's GPL-3.0. Apache-2.0 section 4 asks that modified files carry prominent change notices: the patch's comment ("Twindesk patch: ...") does that. Compatible, but note it in the licensing text so the patch isn't mistaken for GPL-3.0.

## Flags for the owner

1. No incompatible source file found, nothing removed.
2. Firmware `.bin` files linked against ESP-IDF include Espressif's binary BT/PHY blobs. They are redistributable with ESP-IDF's terms but are not GPL-licensed. Decide whether the GPL source offer should say "except ESP-IDF components, under their own licenses".
3. `firmware/patches/*.patch` is Apache-2.0 material inside a GPL-3.0 tree. Add a one-line note (or a `NOTICE`) before publishing.
4. Before selling binaries: GPL-3.0 requires offering the corresponding source and the build instructions (the patch plus `release.sh`) to buyers. `esp32-revd/main/km_glue.c` also hardcodes a setup URL (`moemenmostafa.github.io/twindesk-setup`); this is not a license problem.
5. No per-file headers yet (by decision). The `rp2040-*` and `esp32-bt` directories are older revisions; confirm they are meant to be covered by the same GPL-3.0.
