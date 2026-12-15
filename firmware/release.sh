#!/usr/bin/env bash
# Build both rev D firmwares and write the flasher images and manifests into firmware/flash/:
#   twindesk-<chip>.bin      first flash: one merged image from address 0 (bootloader, partition
#                            table, app; the gaps, NVS included, are blank, so pairings are wiped)
#   twindesk-<chip>-app.bin  update: the app alone, written at its partition (0x10000). NVS stays,
#                            so pairings and settings stay. Only for a board that already runs
#                            Twindesk with the same partition table.
#   manifest-<chip>.json and manifest-<chip>-update.json for the browser flasher (index.html).
set -euo pipefail

FW_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
FLASH_DIR="$FW_DIR/flash"

if ! command -v idf.py >/dev/null 2>&1; then
    export IDF_PYTHON_ENV_PATH="${IDF_PYTHON_ENV_PATH:-$HOME/.espressif/python_env/idf5.5_py3.12_env}"
    # shellcheck disable=SC1091
    . "${IDF_PATH:-$HOME/esp/esp-idf}/export.sh" >/dev/null
fi

mkdir -p "$FLASH_DIR"

# build_one <project dir> <target> <chip name for esptool> <output name>
build_one() {
    local proj="$FW_DIR/$1" target="$2" chip="$3" out="$4"
    echo "== building $1 ($target)"
    ( cd "$proj"
      if [ "$(grep -s '^CONFIG_IDF_TARGET=' sdkconfig || true)" != "CONFIG_IDF_TARGET=\"$target\"" ]; then
          idf.py set-target "$target"
      fi
      idf.py build )
    # flash_args: first line holds flash options, the rest "<offset> <file>" relative to build/
    ( cd "$proj/build"
      python -m esptool --chip "$chip" merge_bin -o "$FLASH_DIR/$out.bin" @flash_args )
    # the app alone, from the build's own flasher description (its offset is checked below)
    python3 - "$proj/build/flasher_args.json" "$FLASH_DIR/$out-app.bin" <<'PY'
import json, os, shutil, sys
args, dst = sys.argv[1:3]
app = json.load(open(args))["app"]
if int(app["offset"], 16) != 0x10000:
    sys.exit(f"app offset {app['offset']}, not 0x10000: update manifest and guides need changing")
shutil.copyfile(os.path.join(os.path.dirname(args), app["file"]), dst)
PY
}

build_one esp32-revd esp32   esp32   twindesk-esp32
build_one c3-revd    esp32c3 esp32c3 twindesk-c3

# The version each app reports at boot (ESP-IDF's PROJECT_VER: git describe of the source it was built from)
VERSION="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["project_version"])' \
           "$FW_DIR/esp32-revd/build/project_description.json")"

write_manifest() { # <file> <name> <chipFamily> <bin> <offset>
    python3 - "$@" "$VERSION" <<'PY'
import json, sys
path, name, chip, binf, offset, version = sys.argv[1:7]
# ESP Web Tools erases the whole flash on a "new installation" unless the user may choose; Twindesk
# has no Improv Serial, so every install is a new one. new_install_prompt_erase shows the choice:
# ticked for a first flash, unticked for an update (the update page says so).
m = {"name": name, "version": version, "new_install_prompt_erase": True,
     "builds": [{"chipFamily": chip, "parts": [{"path": binf, "offset": int(offset, 0)}]}]}
with open(path, "w") as f:
    json.dump(m, f, indent=2); f.write("\n")
PY
}
write_manifest "$FLASH_DIR/manifest-esp32.json"        "Twindesk rev D: ESP32"                  "ESP32"    twindesk-esp32.bin     0
write_manifest "$FLASH_DIR/manifest-c3.json"           "Twindesk rev D: ESP32-C3"               "ESP32-C3" twindesk-c3.bin        0
write_manifest "$FLASH_DIR/manifest-esp32-update.json" "Twindesk rev D: ESP32 (update)"         "ESP32"    twindesk-esp32-app.bin 0x10000
write_manifest "$FLASH_DIR/manifest-c3-update.json"    "Twindesk rev D: ESP32-C3 (update)"      "ESP32-C3" twindesk-c3-app.bin    0x10000

echo "== release $VERSION"
ls -l "$FLASH_DIR"/*.bin
