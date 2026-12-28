#!/bin/sh
# Install the Twindesk helper on this Mac or Linux PC (no sudo):
#   curl -fsSL https://moemenmostafa.github.io/twindesk-setup/install.sh | sh
# Running it again updates the helper.
set -e

RELEASE="https://github.com/MoemenMostafa/twindesk-setup/releases/latest/download"

# All in functions, so sh reads the whole script before running any of it (it comes through a pipe)

install_mac() {
  URL="${TWINDESK_HELPER_URL:-$RELEASE/Twindesk-mac.zip}"
  APPS="$HOME/Applications"
  APP="$APPS/Twindesk.app"

  TMP="$(mktemp -d)"
  trap 'rm -rf "$TMP"' EXIT
  echo "Downloading Twindesk..."
  curl -fsSL "$URL" -o "$TMP/Twindesk-mac.zip"

  # Quit a running copy (an update; the app's own "Update to" runs this script), only once the
  # download is in, so a failed download leaves it running. pkill, not AppleScript: that would ask
  # for Automation permission. Wait until it has gone, so the new copy is the one that opens.
  if pgrep -x Twindesk >/dev/null 2>&1; then
    pkill -x Twindesk >/dev/null 2>&1 || true
    n=0
    while pgrep -x Twindesk >/dev/null 2>&1 && [ $n -lt 25 ]; do
      sleep 0.2
      n=$((n + 1))
    done
    if pgrep -x Twindesk >/dev/null 2>&1; then
      echo "The running Twindesk did not quit; the new one will close it."
    fi
  fi

  mkdir -p "$APPS"
  rm -rf "$APP"
  ditto -x -k "$TMP/Twindesk-mac.zip" "$APPS"
  xattr -dr com.apple.quarantine "$APP" 2>/dev/null || true
  # -n: a new copy even if the old one still runs (macOS would only bring that one forward); from
  # 0.2.2 a starting Twindesk closes any other copy (App.swift, quitOtherCopies)
  open -n "$APP"
  echo "Twindesk is in your menu bar. Allow Bluetooth when macOS asks."
}

# The package that brings PyGObject (and GTK's typelib, for the screens), per package manager
gi_hint() {
  if command -v apt-get >/dev/null 2>&1; then echo "sudo apt install python3-gi gir1.2-gtk-4.0"
  elif command -v dnf >/dev/null 2>&1; then echo "sudo dnf install python3-gobject gtk4"
  elif command -v pacman >/dev/null 2>&1; then echo "sudo pacman -S python-gobject gtk4"
  elif command -v zypper >/dev/null 2>&1; then echo "sudo zypper install python3-gobject typelib-1_0-Gtk-4_0"
  else echo "install PyGObject (python3-gi) with your package manager"
  fi
}

install_linux() {
  URL="${TWINDESK_HELPER_URL:-$RELEASE/twindesk-helper}"
  BIN="$HOME/.local/bin/twindesk-helper"
  AUTOSTART="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"

  # The system's Python, where the distribution's GObject and GTK bindings live (a conda or pyenv
  # python3 earlier on PATH has none of them)
  PY=/usr/bin/python3
  [ -x "$PY" ] || PY="$(command -v python3 || true)"
  if [ -z "$PY" ] || ! "$PY" -c "
import gi
from gi.repository import Gio, GLib
for v in ('4.0', '3.0'):
    try:
        gi.require_version('Gdk', v)
        break
    except ValueError:
        pass
else:
    raise SystemExit(1)
" >/dev/null 2>&1; then
    echo "The Twindesk helper needs Python's GObject bindings and GTK. Install them, then run this again:" >&2
    echo "  $(gi_hint)" >&2
    exit 1
  fi

  TMP="$(mktemp -d)"
  trap 'rm -rf "$TMP"' EXIT
  echo "Downloading the Twindesk helper..."
  curl -fsSL "$URL" -o "$TMP/twindesk-helper"
  "$PY" -c "import ast, sys; ast.parse(open(sys.argv[1]).read())" "$TMP/twindesk-helper"

  # Stop a running copy (an update) and wait until it has gone, so the new one gets the lock
  pkill -f "$BIN" >/dev/null 2>&1 || true
  n=0
  while pgrep -f "$BIN" >/dev/null 2>&1 && [ $n -lt 25 ]; do
    sleep 0.2
    n=$((n + 1))
  done

  mkdir -p "$(dirname "$BIN")" "$AUTOSTART"
  install -m 755 "$TMP/twindesk-helper" "$BIN"
  cat > "$AUTOSTART/twindesk-helper.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Twindesk helper
Comment=Tells the Twindesk switch about this PC's screens, mouse speed and keyboard layout
Exec=$PY $BIN
NoDisplay=true
X-GNOME-Autostart-enabled=true
DESKTOP

  if command -v setsid >/dev/null 2>&1; then
    setsid -f "$PY" "$BIN" >/dev/null 2>&1 < /dev/null
  else
    nohup "$PY" "$BIN" >/dev/null 2>&1 < /dev/null &
  fi
  sleep 1
  if ! pgrep -f "$BIN" >/dev/null 2>&1; then
    echo "The Twindesk helper is installed but stopped right away. To see why, run: $PY $BIN" >&2
    exit 1
  fi
  echo "The Twindesk helper is running and starts at every login ($BIN)."
  echo "Check it with: $PY $BIN --once"
}

main() {
  case "$(uname)" in
    Darwin) install_mac ;;
    Linux) install_linux ;;
    *)
      echo "This installs the Twindesk helper on macOS and Linux. On other systems, use the setup page." >&2
      exit 1
      ;;
  esac
}

main "$@"
