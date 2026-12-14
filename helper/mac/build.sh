#!/bin/bash
# Build Twindesk.app (universal, ad-hoc signed) and zip it to build/Twindesk-mac.zip.
#   ./build.sh VERSION      e.g. ./build.sh 0.1.0
set -euo pipefail
cd "$(dirname "$0")"
VERSION="${1:?usage: ./build.sh VERSION}"

bash ./test.sh

APP=build/Twindesk.app
rm -rf build
mkdir -p "$APP/Contents/MacOS" build/obj
SDK="$(xcrun --sdk macosx --show-sdk-path)"
for arch in arm64 x86_64; do
  swiftc -O -parse-as-library -sdk "$SDK" -target "$arch-apple-macos13" \
    Sources/*.swift -o "build/obj/Twindesk-$arch"
done
lipo -create build/obj/Twindesk-arm64 build/obj/Twindesk-x86_64 -output "$APP/Contents/MacOS/Twindesk"
# Icons: the menu bar image as is; the app icon made from the 1024 px one (helper/icon/render.py)
mkdir -p "$APP/Contents/Resources" build/Twindesk.iconset
cp Resources/menubar.png Resources/menubar@2x.png "$APP/Contents/Resources/"
for s in 16 32 128 256 512; do
  sips -z "$s" "$s" Resources/icon-1024.png --out "build/Twindesk.iconset/icon_${s}x${s}.png" >/dev/null
  sips -z $((s * 2)) $((s * 2)) Resources/icon-1024.png --out "build/Twindesk.iconset/icon_${s}x${s}@2x.png" >/dev/null
done
iconutil -c icns build/Twindesk.iconset -o "$APP/Contents/Resources/Twindesk.icns"
sed "s/__VERSION__/$VERSION/g" Info.plist > "$APP/Contents/Info.plist"
plutil -lint "$APP/Contents/Info.plist"
codesign --force --deep -s - "$APP"
ditto -c -k --keepParent "$APP" build/Twindesk-mac.zip
echo "Built build/Twindesk-mac.zip (Twindesk $VERSION)"
