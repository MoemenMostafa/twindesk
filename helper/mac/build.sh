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
sed "s/__VERSION__/$VERSION/g" Info.plist > "$APP/Contents/Info.plist"
plutil -lint "$APP/Contents/Info.plist"
codesign --force --deep -s - "$APP"
ditto -c -k --keepParent "$APP" build/Twindesk-mac.zip
echo "Built build/Twindesk-mac.zip (Twindesk $VERSION)"
