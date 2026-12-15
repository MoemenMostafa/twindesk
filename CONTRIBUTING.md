# Contributing to Twindesk

Thanks for helping. Bug reports, test results with your keyboard, mouse and PCs, fixes, guide
improvements and hardware ideas are all welcome.

## Before you start

- **Bugs and ideas:** open an issue first (templates are provided), so we can agree on the approach
  before you spend time on code.
- **Security problems:** report them privately, see [SECURITY.md](SECURITY.md).
- **Licenses:** by contributing you agree that your contribution is published under the license of the
  part you change ([LICENSE.md](LICENSE.md)): GPL-3.0 for firmware and apps, CERN-OHL-S-2.0 for board
  and case, CC BY-SA 4.0 for docs.

## Where things are

| Folder | What | How to check a change |
|---|---|---|
| `firmware/esp32-revd/` | Rev D, ESP32: Bluetooth keyboard/mouse host, switching logic | `idf.py build` (ESP-IDF 5.5, see `firmware/esp32-revd/README.md`) |
| `firmware/c3-revd/` | Rev D, ESP32-C3: Bluetooth LE keyboard + mouse to both PCs, console bridge | `idf.py build` |
| `firmware/common/`, `firmware/rp2040-a/src/km_core.*` | Shared protocol, HID parser, edge-switching core | `make -C firmware/tests run` (host tests, ASan/UBSan) |
| `firmware/esp32-bt/`, `firmware/rp2040-*` | Revs A–C (USB to the PCs) | see `firmware/README.md` |
| `helper/` | Mac menu-bar helper and Linux helper | `python3 -I -m unittest discover -s helper/linux -v`; on a Mac `helper/mac/test.sh` |
| `setup/` | Web setup page | open it in a browser |
| `schematic/`, `hardware/` | Netlists and placement scripts (source of truth), EasyEDA Pro projects, fabrication files | regenerate and run the netlist check of that revision |
| `hardware/shell/` | Case STLs and the scripts that build them | `node hardware/shell/build_shell_revd_diy.mjs` (self-checks) |
| `docs/` | Guides, design page (`docs/twindesk.html`), design notes | read it rendered |

## Rules that keep the switch working for everyone

- **Generic, never hardcoded.** Any PC, OS, screen size or layout must work. Desks are configured
  (setup page, helpers, console), never baked into the code.
- **The Bluetooth report map is frozen.** PCs cache the keyboard/mouse description at pairing time; a
  change forces every user to forget and re-pair both PCs. Don't change `hogp.c`'s report map without
  a very good reason, and say so loudly in the PR.
- **Keep host tests green** (`make -C firmware/tests run`) and add a test for logic you change.
- **Builds without warnings** for the targets you touch.
- **No keystrokes in logs** by default. Diagnostic logging that can show typed keys must be off in
  normal builds and clearly marked.

## Pull requests

1. Fork, branch from `main`, keep the change focused.
2. Describe what you changed, why, and how you tested it (which revision, PCs, keyboard and mouse).
3. Hardware changes: include the regenerated files and a screenshot of the changed area.

Background on why things are built the way they are: [docs/design-notes/](docs/design-notes/).
