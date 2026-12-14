#!/bin/sh
# Install the Twindesk menu-bar helper on this Mac:
#   curl -fsSL https://moemenmostafa.github.io/edge-km-setup/install.sh | sh
set -e

URL="https://github.com/MoemenMostafa/edge-km-setup/releases/latest/download/Twindesk-mac.zip"
APPS="$HOME/Applications"
APP="$APPS/Twindesk.app"

# All in a function, so sh reads the whole script before running any of it (it comes through a pipe)
main() {
  if [ "$(uname)" != "Darwin" ]; then
    echo "This installs the Twindesk helper for macOS. On other systems, use the setup page." >&2
    exit 1
  fi

  # Quit a running copy (an update)
  # (pkill, not AppleScript: that would ask for Automation permission). Wait until it has gone, so
  # the new copy is the one that opens.
  pkill -x Twindesk >/dev/null 2>&1 || true
  n=0
  while pgrep -x Twindesk >/dev/null 2>&1 && [ $n -lt 25 ]; do
    sleep 0.2
    n=$((n + 1))
  done

  TMP="$(mktemp -d)"
  trap 'rm -rf "$TMP"' EXIT
  echo "Downloading Twindesk..."
  curl -fsSL "$URL" -o "$TMP/Twindesk-mac.zip"

  mkdir -p "$APPS"
  rm -rf "$APP"
  ditto -x -k "$TMP/Twindesk-mac.zip" "$APPS"
  xattr -dr com.apple.quarantine "$APP" 2>/dev/null || true
  open "$APP"
  echo "Twindesk is in your menu bar. Allow Bluetooth when macOS asks."
}

main "$@"
