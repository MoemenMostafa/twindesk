#!/bin/bash
# Run the helper's unit tests on a Mac (swiftc only: no Xcode project, no XCTest).  ./test.sh
set -euo pipefail
cd "$(dirname "$0")"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# With several files, swiftc allows top-level code only in a file named main.swift
cp Tests/SetupLinesTests.swift "$tmp/main.swift"
swiftc -O -sdk "$(xcrun --sdk macosx --show-sdk-path)" \
  Sources/SetupLines.swift Sources/SwitchLink.swift Sources/Clipboard.swift "$tmp/main.swift" -o "$tmp/twindesk-tests"
"$tmp/twindesk-tests" "$(cd .. && pwd)/cases.txt" "$(cd .. && pwd)/update-cases.txt"

# The shared clipboard's pure parts, against ../clip-cases.txt (as the Linux helper and the firmware)
mkdir -p "$tmp/clip"
cp Tests/ClipboardTests.swift "$tmp/clip/main.swift"
swiftc -O -sdk "$(xcrun --sdk macosx --show-sdk-path)" \
  Sources/Clipboard.swift "$tmp/clip/main.swift" -o "$tmp/clip-tests"
"$tmp/clip-tests" "$(cd .. && pwd)/clip-cases.txt"

# The weak-signal warning's pure part, against ../signal-cases.txt (as the Linux helper and the firmware)
mkdir -p "$tmp/signal"
cp Tests/SignalTests.swift "$tmp/signal/main.swift"
swiftc -O -sdk "$(xcrun --sdk macosx --show-sdk-path)" \
  Sources/Signal.swift "$tmp/signal/main.swift" -o "$tmp/signal-tests"
"$tmp/signal-tests" "$(cd .. && pwd)/signal-cases.txt"
