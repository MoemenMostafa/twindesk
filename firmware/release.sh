#!/usr/bin/env bash
# Build both rev D firmwares and write merged first-flash images + manifests into firmware/flash/.
set -euo pipefail

FW_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
FLASH_DIR="$FW_DIR/flash"
VERSION="$(git -C "$FW_DIR" describe --always)"

if ! command -v idf.py >/dev/null 2>&1; then
    export IDF_PYTHON_ENV_PATH="${IDF_PYTHON_ENV_PATH:-$HOME/.espressif/python_env/idf5.5_py3.12_env}"
    # shellcheck disable=SC1091
    . "${IDF_PATH:-$HOME/esp/esp-idf}/export.sh" >/dev/null
fi

mkdir -p "$FLASH_DIR"

# build_one <project dir> <target> <chip name for esptool> <output bin>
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
      python -m esptool --chip "$chip" merge_bin -o "$FLASH_DIR/$out" @flash_args )
}

build_one esp32-revd esp32   esp32   twindesk-esp32.bin
build_one c3-revd    esp32c3 esp32c3 twindesk-c3.bin

write_manifest() { # <file> <name> <chipFamily> <bin>
    python3 - "$@" "$VERSION" <<'PY'
import json, sys
path, name, chip, binf, version = sys.argv[1:6]
m = {"name": name, "version": version, "new_install_prompt_erase": True,
     "builds": [{"chipFamily": chip, "parts": [{"path": binf, "offset": 0}]}]}
with open(path, "w") as f:
    json.dump(m, f, indent=2); f.write("\n")
PY
}
write_manifest "$FLASH_DIR/manifest-esp32.json" "Twindesk rev D: ESP32" "ESP32"    twindesk-esp32.bin
write_manifest "$FLASH_DIR/manifest-c3.json"    "Twindesk rev D: ESP32-C3" "ESP32-C3" twindesk-c3.bin

echo "== release $VERSION"
ls -l "$FLASH_DIR"/*.bin
