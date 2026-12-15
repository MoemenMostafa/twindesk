#!/bin/bash
# Run the helper's unit tests on a Mac (swiftc only: no Xcode project, no XCTest).  ./test.sh
set -euo pipefail
cd "$(dirname "$0")"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# With several files, swiftc allows top-level code only in a file named main.swift
cp Tests/SetupLinesTests.swift "$tmp/main.swift"
swiftc -O -sdk "$(xcrun --sdk macosx --show-sdk-path)" \
  Sources/SetupLines.swift Sources/SwitchLink.swift "$tmp/main.swift" -o "$tmp/twindesk-tests"
"$tmp/twindesk-tests" "$(cd .. && pwd)/cases.txt" "$(cd .. && pwd)/update-cases.txt"
