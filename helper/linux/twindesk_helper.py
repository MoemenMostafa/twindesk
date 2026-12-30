#!/usr/bin/python3
"""Twindesk for Linux: tells the switch about this PC (screens, OS, mouse speed, keyboard layout, and
that a helper runs here), over the Bluetooth link the PC already has to "Twindesk PC n".

Writes setup lines without response to the switch's setup characteristic; never reads, pairs or
disconnects. When the link to the switch drops, it asks Bluetooth to connect it again. Once a day it looks for a newer release and, if there is one, replaces itself and
restarts. The pure part (the lines, the update logic) is importable without PyGObject, for tests.
"""
import ast
import math
import os
import re
import sys
import time

VERSION = "dev"  # set by the release build
RELEASES = "https://github.com/MoemenMostafa/twindesk-setup/releases"

SETUP_SERVICE = "e7d4b0a0-5f1e-4c3a-9b6d-0b1e5e7a5e01"
SETUP_CHAR = "e7d4b0a0-5f1e-4c3a-9b6d-0b1e5e7a5e02"
CLIP_SERVICE = "e7d4b0a0-5f1e-4c3a-9b6d-0b1e5e7a5e04"  # shared clipboard (C3 firmware with it)
CLIP_CHAR = "e7d4b0a0-5f1e-4c3a-9b6d-0b1e5e7a5e03"
CLIP_MAX = 16384


# ---- pure logic (tested by test_twindesk_helper.py against ../cases.txt) ----

def desktop_size(rects):
    """The bounding box of all screens (x, y, w, h), rounded; (0, 0) with none."""
    if not rects:
        return (0, 0)
    x0 = min(r[0] for r in rects)
    y0 = min(r[1] for r in rects)
    x1 = max(r[0] + r[2] for r in rects)
    y1 = max(r[1] + r[3] for r in rects)
    # halves round up, as Swift's .rounded() and C#'s MidpointRounding.AwayFromZero do
    return (int(math.floor(x1 - x0 + 0.5)), int(math.floor(y1 - y0 + 0.5)))


def setup_lines(os_name, rects, side=None, version=None, speed=None, layout=None, smooth=True):
    """The lines for the switch, in protocol order. `pointer`: a Mac gets abs with one screen (macOS
    puts an absolute pointer on the main display only). Linux: rel, which the switch smooths over the
    mouse's late reports (bench 2026-12-25, owner: "better"), unless the user turned "Smooth pointer"
    off. Then abs: the switch places the cursor itself, unsmoothed. That avoids Linux's own
    acceleration, which can overshoot on uneven timing (bench 2026-12-17)."""
    lines = []
    if version:
        lines.append("helper %s" % version)
    lines.append("os %s" % os_name)
    if speed is not None:
        lines.append("speed %g" % speed)
    if rects:
        w, h = desktop_size(rects)
        lines.append("screen %dx%d" % (w, h))
        if os_name == "mac":
            lines += ["pointer rel", "smooth on"] if len(rects) > 1 else ["pointer abs"]  # its menu's defaults
        elif os_name == "linux":
            lines.append("pointer rel" if smooth else "pointer abs")
    if side in ("left", "right"):
        lines.append("other %s" % side)
    if layout in ("us", "de"):
        lines.append("layout %s" % layout)
    return lines


def pc_label(name):
    """'Twindesk PC 2' -> 'PC 2'; anything else '?'."""
    m = re.fullmatch(r"Twindesk (PC \d)", name or "")
    return m.group(1) if m else "?"


def layout_from_xkb(name):
    """An xkb layout ('de', 'us+intl', 'us(altgr-intl)') -> 'us' or 'de'; others None."""
    base = re.split(r"[+(]", name or "", maxsplit=1)[0].strip()
    return base if base in ("us", "de") else None


def read_cases(path):
    """helper/cases.txt rows as dicts (see the file's header for the format)."""
    cases = []
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            p = [x.strip() for x in line.split("|")]
            if len(p) != 8:
                raise ValueError("bad case line: %r" % line)
            rects = [tuple(float(v) for v in r.split(",")) for r in p[2].split(";") if r]
            cases.append({
                "name": p[0], "os": p[1], "rects": rects, "side": p[3] or None,
                "version": p[4] or None, "speed": float(p[5]) if p[5] else None,
                "layout": p[6] or None, "expected": [x for x in p[7].split(";") if x],
            })
    return cases


# ---- shared clipboard packets (pure; tested against ../clip-cases.txt, as the firmware is) ----
# One packet per write or notification, little-endian. Start: 0x01, id, length u16, CRC-32 u32.
# Data: 0x02, id, offset u16, bytes. A packet is at most the link's ATT MTU - 3 bytes. Nothing is
# acknowledged or resent. The text is never logged: lengths only.

def clip_normalize(text):
    """Line endings as the switch carries them: CRLF and CR become LF."""
    return text.replace("\r\n", "\n").replace("\r", "\n")


def clip_next_id(i):
    """The next text id: 1..255, wrapping, never 0."""
    return 1 if i >= 255 or i < 1 else i + 1


def clip_packets(data, mtu, ident):
    """All packets for one text (UTF-8 bytes); [] when it is empty or over CLIP_MAX."""
    import struct
    import zlib
    if not data or len(data) > CLIP_MAX:
        return []
    step = mtu - 3 - 4
    out = [struct.pack("<BBHI", 1, ident, len(data), zlib.crc32(data) & 0xFFFFFFFF)]
    for off in range(0, len(data), step):
        out.append(struct.pack("<BBH", 2, ident, off) + data[off:off + step])
    return out


class ClipReceiver:
    """Puts one text back together from the switch's notifications (rules as clip_xfer.c)."""

    def __init__(self):
        self.reset()

    def reset(self):
        self._active = False
        self._buf = bytearray()
        self._len = self._crc = self._id = 0

    def feed(self, pkt):
        """The whole text (bytes) when this packet completed it and the CRC matched, else None."""
        import struct
        import zlib
        pkt = bytes(pkt)
        if not pkt:
            return None
        if pkt[0] == 1:
            self.reset()  # any Start drops an unfinished text
            if len(pkt) < 8:
                return None
            _, ident, length, crc = struct.unpack("<BBHI", pkt[:8])
            if length == 0 or length > CLIP_MAX:
                return None
            self._active, self._id, self._len, self._crc = True, ident, length, crc
            return None
        if pkt[0] != 2 or not self._active:
            return None
        chunk = pkt[4:]
        off = struct.unpack("<H", pkt[2:4])[0] if len(pkt) >= 4 else -1
        if not chunk or pkt[1] != self._id or off != len(self._buf) or len(self._buf) + len(chunk) > self._len:
            self.reset()
            return None
        self._buf += chunk
        if len(self._buf) < self._len:
            return None
        text, ok = bytes(self._buf), zlib.crc32(self._buf) & 0xFFFFFFFF == self._crc
        self.reset()
        return text if ok else None


def size_text(n):
    """A size for the status line: '512 B', '1.2 KB' (one decimal under 10 KB), '42 KB'."""
    if n < 1024:
        return "%d B" % n
    kb = n / 1024
    return "%.1f KB" % kb if kb < 10 else "%d KB" % round(kb)


class ClipShare:
    """What to send and what to set, for this PC (pure; the runtime does the clipboard and Bluetooth).
    Remembers a hash of the last text that crossed either way, so a copy of it isn't sent back."""

    def __init__(self, enabled=True):
        self.enabled = enabled
        self.connected = False
        self.available = True  # the switch has the clipboard characteristic
        self.desktop_problem = None  # e.g. the clipboard child couldn't run here
        self.link_problem = None     # e.g. Bluetooth refused the notifications
        self.mtu = 23
        self._id = 0
        self._last = None
        self._msg = None
        self._rx = ClipReceiver()

    @staticmethod
    def _hash(data):
        import hashlib
        return hashlib.sha256(data).digest()

    def on_connect(self, mtu):
        self.connected, self.available, self.mtu = True, True, mtu or 23
        self.link_problem = None
        self._rx.reset()

    def on_disconnect(self):
        self.connected = False
        self._rx.reset()

    def set_enabled(self, on):
        self.enabled = bool(on)

    def on_copy(self, text):
        """The packets to send for a new copy; [] when nothing is to be sent."""
        if not self.enabled or not self.connected or not self.available or not text:
            return []
        data = clip_normalize(text).encode("utf-8")
        if not data:
            return []
        if len(data) > CLIP_MAX:
            self._msg = "Clipboard: last copy too big to share (%s)" % size_text(len(data))
            return []
        h = self._hash(data)
        if h == self._last:
            return []
        self._last = h
        self._id = clip_next_id(self._id)
        self._msg = "Clipboard: shared %s to the other PC" % size_text(len(data))
        return clip_packets(data, self.mtu, self._id)

    def on_packet(self, pkt):
        """The text to set when this notification completed one; else None."""
        data = self._rx.feed(pkt)
        if data is None or not self.enabled:
            return None
        try:
            text = data.decode("utf-8")
        except UnicodeDecodeError:
            return None
        self._last = self._hash(data)
        self._msg = "Clipboard: got %s from the other PC" % size_text(len(data))
        return text

    def status(self):
        if not self.enabled:
            return "Clipboard: off"
        if self.desktop_problem or self.link_problem:
            return self.desktop_problem or self.link_problem
        if not self.available:
            return "Clipboard: needs a switch update"
        return self._msg or "Clipboard: on"


# ---- the clipboard child (a GTK 3 program on X11: XWayland on a Wayland desktop) ----
# One line each way, the text base64-encoded. Child -> helper: "copy <b64>" (a new text, not a
# secret, not the same change reported again), "secret" (a secret copy skipped), "ready",
# "error <reason>". Helper -> child: "set <b64>".

_AGENT_KINDS = ("copy", "set", "secret", "ready", "error")


def agent_line(kind, text=None):
    import base64
    if text is None:
        return kind
    if kind == "error":
        return "error " + " ".join(text.split())
    return "%s %s" % (kind, base64.b64encode(text.encode("utf-8")).decode("ascii"))


def parse_agent_line(line):
    """(kind, text or None); (None, None) for anything else."""
    import base64
    import binascii
    kind, _, arg = line.strip().partition(" ")
    if kind not in _AGENT_KINDS:
        return (None, None)
    if kind in ("secret", "ready"):
        return (kind, None)
    if kind == "error":
        return (kind, arg)
    try:
        return (kind, base64.b64decode(arg, validate=True).decode("utf-8"))
    except (binascii.Error, ValueError):
        return (None, None)


def is_secret(targets, hint):
    """A password manager's copy (KeePassXC, KDE): x-kde-passwordManagerHint says 'secret'."""
    return "x-kde-passwordManagerHint" in targets and (hint or b"").strip() == b"secret"


def agent_copy_line(targets, hint, text):
    """What the child says for one clipboard change. Every change is reported, the same text again
    too: ClipShare drops GTK's double report, and a copy made while unshared is shared when copied
    again."""
    if is_secret(targets, hint):
        return "secret"
    return agent_line("copy", text) if text else None


def fd_watch(fd, callback):
    """Calls callback(fd, condition) when fd is readable or closed (GLibUnix where PyGObject has it)."""
    from gi.repository import GLib
    cond = GLib.IOCondition.IN | GLib.IOCondition.HUP | GLib.IOCondition.ERR
    try:
        import gi
        gi.require_version("GLibUnix", "2.0")
        from gi.repository import GLibUnix
        return GLibUnix.fd_add_full(GLib.PRIORITY_DEFAULT, fd, cond, callback)
    except (ImportError, ValueError, AttributeError):
        return GLib.unix_fd_add_full(GLib.PRIORITY_DEFAULT, fd, cond, callback)


def run_clip_agent():
    """--clipboard-agent: watch and set the clipboard as an X11 program, talking over stdin/stdout.
    Never writes the text anywhere else."""
    os.environ["GDK_BACKEND"] = "x11"

    def say(line):
        sys.stdout.write(line + "\n")
        sys.stdout.flush()

    try:
        import gi
        gi.require_version("Gtk", "3.0")
        gi.require_version("Gdk", "3.0")
        from gi.repository import Gdk, GLib, Gtk
    except (ImportError, ValueError) as e:
        say(agent_line("error", "no GTK 3 (%s)" % e))
        return 1
    if not Gtk.init_check(sys.argv)[0]:
        say(agent_line("error", "no X11 display (DISPLAY=%s)" % os.environ.get("DISPLAY", "")))
        return 1
    cb = Gtk.Clipboard.get(Gdk.SELECTION_CLIPBOARD)

    def changed(_cb, _ev):
        ok, atoms = cb.wait_for_targets()
        names = [a.name() for a in atoms] if ok and atoms else []
        hint = None
        if "x-kde-passwordManagerHint" in names:
            sel = cb.wait_for_contents(Gdk.Atom.intern("x-kde-passwordManagerHint", False))
            hint = sel.get_data() if sel else None
        line = agent_copy_line(names, hint, None if is_secret(names, hint) else cb.wait_for_text())
        if line:
            say(line)

    cb.connect("owner-change", changed)
    buf = bytearray()

    def stdin_ready(fd, cond):
        data = os.read(fd, 65536) if cond & GLib.IOCondition.IN else b""
        if not data:
            Gtk.main_quit()
            return False
        buf.extend(data)
        while b"\n" in buf:
            line, _, rest = bytes(buf).partition(b"\n")
            buf[:] = rest
            kind, text = parse_agent_line(line.decode("ascii", "replace"))
            if kind == "set" and text is not None:
                cb.set_text(text, -1)
                cb.store()
        return True

    fd_watch(sys.stdin.fileno(), stdin_ready)
    say("ready")
    Gtk.main()
    return 0


_CLIP_PATTERN = "Twindesk clipboard test \u0645\u0631\u062d\u0628\u0627 \U0001f44b\n".encode("utf-8")


def clip_test_text(n):
    """The made-up bench text, as clip_test_text in the C3 firmware: the pattern repeated, at most
    n bytes, cut on a UTF-8 character border."""
    n = min(n, CLIP_MAX)
    b = (_CLIP_PATTERN * (n // len(_CLIP_PATTERN) + 1))[:n]
    while b:
        try:
            b.decode("utf-8")
            return b
        except UnicodeDecodeError:
            b = b[:-1]
    return b


def read_clip_cases(path):
    """helper/clip-cases.txt rows as dicts (see the file's header for the format)."""
    def unescape(t):
        m = re.fullmatch(r"<(\d+)\u00d7(.)>", t)
        if m:
            return m.group(2) * int(m.group(1))
        return re.sub(r"\\(.)", lambda e: {"n": "\n", "r": "\r"}.get(e.group(1), e.group(1)), t)

    cases = []
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.rstrip("\n")
            if not line.strip() or line.startswith("#"):
                continue
            p = [x.strip() for x in re.split(r"(?<!\\)\|", line)]
            if len(p) != 5:
                raise ValueError("bad clip case line: %r" % line)
            exp = p[4]
            if exp == "none":
                packets = None
            elif exp.startswith("count="):
                d = dict(kv.split("=") for kv in exp.split())
                packets = {"count": int(d["count"]), "first": bytes.fromhex(d["first"]),
                           "last": bytes.fromhex(d["last"])}
            else:
                packets = [bytes.fromhex(h) for h in exp.split(";")]
            cases.append({"name": p[0], "mtu": int(p[1]), "id": int(p[2]), "text": unescape(p[3]),
                          "packets": packets})
    return cases


# ---- desktop settings (pure parsers; the runtime feeds them) ----

def screen_rect(x, y, w, h, scale, session):
    """A monitor in the units the pointer moves in. GTK gives application pixels (device pixels / the
    scale factor): right on Wayland, where the pointer moves in logical pixels, but on X11 the pointer
    moves in device pixels, so a 200% screen there is twice what GTK says."""
    if session == "x11" and scale and scale > 1:
        return (x * scale, y * scale, w * scale, h * scale)
    return (x, y, w, h)


def speed_source(desktop):
    """Where this desktop keeps the mouse speed (XDG_CURRENT_DESKTOP): a gsettings schema, 'kde', or
    None when the helper can't know it (then it sends no speed). Cinnamon also has GNOME's schema
    installed, untouched, so the desktop decides, not which schema exists."""
    parts = (desktop or "").split(":")
    if "X-Cinnamon" in parts or "Cinnamon" in parts:
        return "org.cinnamon.desktop.peripherals.mouse"
    if "KDE" in parts:
        return "kde"
    if "GNOME" in parts or "Unity" in parts:
        return "org.gnome.desktop.peripherals.mouse"
    return None


def accel_speed(speed, profile):
    """The libinput speed to send (-1..1), or None with acceleration off (flat profile) or unknown."""
    if speed is None or profile == "flat":
        return None
    return float(speed)


def gnome_layout(mru, sources):
    """GNOME input sources [('xkb', 'de'), ...]: the one in use (MRU first) as 'us'/'de', else None."""
    pick = (mru or sources or [None])[0]
    if not pick or pick[0] != "xkb":
        return None
    return layout_from_xkb(pick[1])


def _ini_groups(text):
    """KDE config text -> [(group header, {key: value})], in order."""
    groups, cur = [], None
    for raw in (text or "").splitlines():
        line = raw.strip()
        if line.startswith("["):
            cur = (line, {})
            groups.append(cur)
        elif cur is not None and "=" in line:
            k, v = line.split("=", 1)
            cur[1][k.strip()] = v.strip()
    return groups


def kde_speed(text):
    """kcminputrc: the switch's mouse group (name has 'Twindesk'): its PointerAcceleration (libinput
    default 0 when unset), None with the flat profile (1) or no such group."""
    for header, keys in _ini_groups(text):
        if header.startswith("[Libinput]") and "Twindesk" in header:
            if keys.get("PointerAccelerationProfile") == "1":
                return None
            try:
                return float(keys.get("PointerAcceleration", "0"))
            except ValueError:
                return None
    return None


def kde_layout(text):
    """kxkbrc [Layout] LayoutList: the first layout as 'us'/'de', else None."""
    for header, keys in _ini_groups(text):
        if header == "[Layout]" and keys.get("LayoutList"):
            return layout_from_xkb(keys["LayoutList"].split(",")[0])
    return None


def xkb_query_layout(text):
    """`setxkbmap -query` output: the first layout as 'us'/'de', else None."""
    m = re.search(r"^layout:\s*(\S+)", text or "", re.M)
    return layout_from_xkb(m.group(1).split(",")[0]) if m else None


# ---- the top-bar icon's menu (pure; the D-Bus side is the Tray class) ----

MENU_VERSION, MENU_STATUS, MENU_SEND, MENU_LEFT, MENU_RIGHT, MENU_QUIT = 1, 2, 4, 5, 6, 8
MENU_CLIP, MENU_CLIPLINE, MENU_SMOOTH = 9, 10, 11
MENU_SIGNAL = (12, 13)  # mouse, keyboard
_ACTIONS = {MENU_SEND: "send", MENU_LEFT: "left", MENU_RIGHT: "right", MENU_QUIT: "quit", MENU_CLIP: "clip",
            MENU_SMOOTH: "smooth"}

# Two screens, the pointer crossing between them (helper/icon/menubar.svg, padded square). Drawn in
# the panel's text colour: KDE swaps the ColorScheme-Text colour for its own; GNOME's top bar is dark
# in every theme, so the default is light.
TRAY_ICON_SVG = """<svg xmlns="http://www.w3.org/2000/svg" width="22" height="22" viewBox="0 -2 22 22">
  <style id="current-color-scheme">.ColorScheme-Text { color:#f2f2f2; }</style>
  <defs>
    <mask id="knockout">
      <rect y="-2" width="22" height="22" fill="#fff"/>
      <path d="M9 4.6l6.4 4.8-2.8.65 1.7 3.2-1.45.8-1.7-3.2L9 12.6z" fill="none" stroke="#000" stroke-width="2.2" stroke-linejoin="round"/>
    </mask>
  </defs>
  <g class="ColorScheme-Text" style="fill:none;stroke:currentColor" mask="url(#knockout)" stroke-width="1.6" stroke-linejoin="round">
    <rect x="0.8" y="3" width="8.4" height="12" rx="1.5"/>
    <rect x="12.8" y="3" width="8.4" height="12" rx="1.5"/>
  </g>
  <path class="ColorScheme-Text" style="fill:currentColor;stroke:currentColor" d="M9 4.6l6.4 4.8-2.8.65 1.7 3.2-1.45.8-1.7-3.2L9 12.6z" stroke-width=".5" stroke-linejoin="round"/>
</svg>
"""


def status_text(switch_name, rects):
    """The menu's status line, as on the Mac: 'Connected: PC 1 · 1920×1080, 1 screen'."""
    if not switch_name:
        return "Looking for the switch…"
    w, h = desktop_size(rects)
    count = "1 screen" if len(rects) == 1 else "%d screens" % len(rects)
    return "Connected: %s · %d×%d, %s" % (pc_label(switch_name), w, h, count)


def menu_items(version, status, side, clip_on=True, clip_line=None, smooth_on=True, signal_lines=()):
    """The menu, top to bottom: [(id, dbusmenu properties)]. signal_lines: mouse, keyboard; None hides one."""
    def radio(label, on):
        return {"label": label, "toggle-type": "radio", "toggle-state": 1 if on else 0}
    return [
        (MENU_VERSION, {"label": "Twindesk %s" % version, "enabled": False}),
        (MENU_STATUS, {"label": status, "enabled": False}),
        *((i, {"label": line, "enabled": False}) for i, line in zip(MENU_SIGNAL, signal_lines) if line),
        (3, {"type": "separator"}),
        (MENU_SEND, {"label": "Send setup now"}),
        (MENU_LEFT, radio("Other PC is on the left", side == "left")),
        (MENU_RIGHT, radio("Other PC is on the right", side == "right")),
        (MENU_SMOOTH, {"label": "Smooth pointer", "toggle-type": "checkmark", "toggle-state": 1 if smooth_on else 0}),
        (MENU_CLIP, {"label": "Share clipboard", "toggle-type": "checkmark", "toggle-state": 1 if clip_on else 0}),
        (MENU_CLIPLINE, {"label": clip_line or ("Clipboard: on" if clip_on else "Clipboard: off"), "enabled": False}),
        (7, {"type": "separator"}),
        (MENU_QUIT, {"label": "Quit Twindesk"}),
    ]


def menu_layout(items):
    """dbusmenu GetLayout's tree: (0, root properties, [(id, properties, [])...])."""
    return (0, {"children-display": "submenu"}, [(i, props, []) for i, props in items])


def menu_action(item_id):
    return _ACTIONS.get(item_id)


def load_conf(path):
    """helper.conf as a dict of its key=value lines; {} when missing."""
    conf = {}
    try:
        with open(path, encoding="utf-8") as f:
            for line in f:
                k, sep, v = line.strip().partition("=")
                if sep and k:
                    conf[k] = v
    except OSError:
        pass
    return conf


def save_conf(path, conf):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + ".new", "w", encoding="utf-8") as f:
        f.writelines("%s=%s\n" % kv for kv in conf.items())
    os.replace(path + ".new", path)


def load_smooth(path):
    """"Smooth pointer" in the menu: on unless the user turned it off."""
    return load_conf(path).get("smooth_pointer", "on") != "off"


def load_side(path):
    """The side the user picked for the other PC ('left'/'right'), from helper.conf; None if unset."""
    v = load_conf(path).get("other")
    return v if v in ("left", "right") else None


def save_side(path, side):
    conf = load_conf(path)
    conf["other"] = side
    save_conf(path, conf)


# ---- keyboard and mouse signal (pure; tested against ../signal-cases.txt, as the Mac's is) ----
# Once a minute the switch sends a packet 0x03 on the clipboard characteristic (also with sharing off): how
# far the mouse is under Bluetooth's ideal range (dB), how many of 1000 of its reports came late, and how
# far the keyboard is. The limits are here, not in the switch: easier to update.

SIGNAL_WEAK_DB = -8          # this or lower, the median of the last readings, is weak
SIGNAL_LATE_PM = 40          # more late mouse reports per thousand than this is what a hand notices
SIGNAL_READINGS = 5          # one a minute
SIGNAL_LINE_READINGS = 3     # fewer say nothing in the menu: one minute can be 10 dB off the next (bench)
SIGNAL_QUIET_S = 24 * 3600   # at most one notification in this time
SIGNAL_STALE_S = 150         # no packet for this long: not known any more
SIGNAL_TEXT = "Your mouse's signal is weak. Try moving the switch closer to it."


def parse_signal(pkt):
    """(mouse dB, late per thousand, keyboard dB), None for what isn't known; or None: not a signal packet."""
    import struct
    pkt = bytes(pkt)
    if len(pkt) < 5 or pkt[0] != 3:
        return None
    mouse, late, kbd = struct.unpack("<bHb", pkt[1:5])
    return (None if mouse == 127 else mouse, None if late == 0xFFFF else late, None if kbd == 127 else kbd)


def _median(values):
    v = sorted(values)
    return (v[(len(v) - 1) // 2] + v[len(v) // 2]) / 2


class SignalWatch:
    """The last minutes' readings: the two menu lines, and when to notify."""

    def __init__(self, warned=0):
        self.warned = warned  # unix time of the last notification
        self.reset()

    def reset(self):
        self._mouse, self._kbd = [], []
        self._used = []  # (dB, late) of the minutes in a row with the mouse in use on this PC

    def feed(self, reading, now):
        """One minute's reading (parse_signal); True when the user should be told now."""
        mouse, late, kbd = reading
        self._mouse = [] if mouse is None else (self._mouse + [mouse])[-SIGNAL_READINGS:]
        self._kbd = [] if kbd is None else (self._kbd + [kbd])[-SIGNAL_READINGS:]
        self._used = [] if mouse is None or late is None else (self._used + [(mouse, late)])[-SIGNAL_READINGS:]
        if len(self._used) < SIGNAL_READINGS or abs(now - self.warned) < SIGNAL_QUIET_S:
            return False
        if (_median([db for db, _ in self._used]) > SIGNAL_WEAK_DB
                or sum(pm for _, pm in self._used) <= SIGNAL_LATE_PM * SIGNAL_READINGS):
            return False
        self.warned = now
        return True

    @staticmethod
    def _line(what, readings):
        if len(readings) < SIGNAL_LINE_READINGS:
            return None
        weak = _median(readings) <= SIGNAL_WEAK_DB
        return "%s signal: %s" % (what, "weak, move the switch closer" if weak else "good")

    def mouse_line(self):
        return self._line("Mouse", self._mouse)

    def kbd_line(self):
        return self._line("Keyboard", self._kbd)


REJOIN_AFTER_S = 3           # BlueZ's own reconnect, when it makes one, takes about 1 s
REJOIN_EVERY_S = (15, 30, 60)  # then between tries; the last one repeats


class Rejoin:
    """Which switch to connect again, and when. BlueZ reconnects by itself only after some disconnect
    reasons (5.85, att_disconnected_cb: timeout, ended by either side); after any other the switch
    stays away until someone clicks Connect. A switch this PC disconnected itself is left alone.
    BlueZ before 5.82 gives no reasons, so there dropped() is never called and nothing changes."""

    def __init__(self):
        self.back()

    def back(self):
        """The switch is connected, or the user wants it left alone."""
        self.path, self._next, self._tries, self._busy = None, 0, 0, False

    def dropped(self, path, reason, now):
        if self._busy:
            return  # our own attempt ending, whatever the reason says
        if reason == "org.bluez.Reason.Local":
            if path == self.path or self.path is None:
                self.back()
        elif path != self.path:
            self.back()
            self.path, self._next = path, now + REJOIN_AFTER_S

    def due(self, now):
        return self.path if self.path and not self._busy and now >= self._next else None

    def started(self, now):
        self._next = now + REJOIN_EVERY_S[min(self._tries, len(REJOIN_EVERY_S) - 1)]
        self._tries += 1
        self._busy = True

    def finished(self):
        self._busy = False


def is_switch(ifs):
    """BlueZ's interfaces of one object: is it a Twindesk PC slot (not the setup device)?"""
    d = (ifs or {}).get("org.bluez.Device1") or {}
    return (SETUP_SERVICE in [u.lower() for u in d.get("UUIDs", [])]
            and (d.get("Name") or d.get("Alias") or "") != "Twindesk setup")


def may_rejoin(objs, path):
    """BlueZ's objects: may the helper connect this device now? Never one that would have to pair."""
    ifs = objs.get(path)
    if not is_switch(ifs):
        return False
    d = ifs["org.bluez.Device1"]
    adapter = objs.get(d.get("Adapter"), {}).get("org.bluez.Adapter1", {})
    return bool(d.get("Paired") and not d.get("Connected") and not d.get("Blocked") and adapter.get("Powered"))


def read_signal_cases(path):
    """helper/signal-cases.txt: (packet cases, watch cases) as dicts (see the file's header for the format)."""
    def reading(t):
        m = re.fullmatch(r"(?:m(-?\d+)(?:,(\d+))?)? ?(?:k(-?\d+))?|-", t)
        if not m:
            raise ValueError("bad reading: %r" % t)
        return tuple(int(v) if v else None for v in m.groups())

    packets, cases = [], []
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            p = [x.strip() for x in line.split("|")]
            if p[0] == "packet" and len(p) == 4:
                packets.append({"name": p[1], "packet": bytes.fromhex(p[2]),
                                "reading": None if p[3] == "none" else reading(p[3])})
            elif len(p) == 5:
                cases.append({"name": p[0], "readings": [reading(x) for x in p[1].split(";")],
                              "mouse": p[2], "kbd": p[3], "notify": int(p[4])})
            else:
                raise ValueError("bad signal case line: %r" % line)
    return packets, cases


def load_warned(path):
    """When the last weak-signal notification was shown (unix time), from helper.conf; 0 if never."""
    v = load_conf(path).get("signal_warned", "")
    return int(v) if re.fullmatch(r"[0-9]+", v) else 0


# ---- updates (the logic is pure; the network calls are passed in) ----

def release_version(url):
    """The version a release page names ('.../releases/tag/helper-v0.2.1' -> '0.2.1'), else None."""
    m = re.search(r"/releases/tag/helper-v(\d+(?:\.\d+)*)$", url or "")
    return m.group(1) if m else None


def _version_key(v):
    if not v or not re.fullmatch(r"\d+(?:\.\d+)*", v):
        return None
    return tuple(int(x) for x in v.split("."))


def should_update(latest, current):
    """True when the latest release is newer than this helper. A 'dev' build never updates."""
    a, b = _version_key(latest), _version_key(current)
    if a is None or b is None:
        return False
    n = max(len(a), len(b))  # 0.2 is 0.2.0
    return a + (0,) * (n - len(a)) > b + (0,) * (n - len(b))


def install_update(path, data, version):
    """Puts `data` (the release's twindesk-helper) in place of the helper at `path`, only when it is
    Python whose VERSION is `version` (ValueError otherwise, the old file untouched). Written beside
    it and renamed over it, so the helper is never half written."""
    try:
        text = data.decode("utf-8")
        ast.parse(text)
    except (UnicodeDecodeError, SyntaxError) as e:
        raise ValueError("not a Python file: %s" % e)
    if not re.search(r'^VERSION = "%s"' % re.escape(version), text, re.M):
        raise ValueError("not the helper %s" % version)
    tmp = path + ".new"
    try:
        with open(tmp, "wb") as f:
            f.write(data)
        os.chmod(tmp, 0o755)
        os.replace(tmp, path)
    except OSError:
        if os.path.exists(tmp):
            os.unlink(tmp)
        raise


def update_once(current, path, fetch_latest, download):
    """Looks for a newer release and installs it at `path`: its version, or None when there was
    nothing newer. Network and install errors raise."""
    if _version_key(current) is None:
        return None
    latest = fetch_latest()
    if not should_update(latest, current):
        return None
    install_update(path, download("%s/download/helper-v%s/twindesk-helper" % (RELEASES, latest)), latest)
    return latest


def fetch_latest(timeout=20):
    """The latest release's version: releases/latest redirects to the release page."""
    import urllib.request
    req = urllib.request.Request(RELEASES + "/latest", method="HEAD",
                                 headers={"User-Agent": "twindesk-helper/%s" % VERSION})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return release_version(r.geturl())


def download(url, timeout=60):
    import urllib.request
    req = urllib.request.Request(url, headers={"User-Agent": "twindesk-helper/%s" % VERSION})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read(2 * 1024 * 1024)


# ---- runtime (needs PyGObject: Gio, GLib, and Gtk/Gdk 4 or 3 for the screens) ----

HELLO_S = 30   # the switch counts a helper as running for 75 s after a line
CHECK_S = 5    # look for the switch this often when it isn't found
DEBOUNCE_MS = 1000
UPDATE_FIRST_S = 600         # first look for an update 10 min after start (not in the login rush)
UPDATE_EVERY_S = 24 * 3600   # then once a day


def log(msg):
    print("twindesk-helper: %s" % msg, file=sys.stderr, flush=True)


class Desktop:
    """What this PC's desktop says: screens, mouse speed, keyboard layout."""

    def __init__(self, on_screens_changed):
        self.on_change = on_screens_changed
        self.gdk = None
        self.display = None
        self.gtk4 = False
        self._hooked = []
        self._open_display()

    def _open_display(self):
        import gi
        for ver in ("4.0", "3.0"):
            try:
                gi.require_version("Gtk", ver)
                gi.require_version("Gdk", ver)
                from gi.repository import Gdk, Gtk
            except (ValueError, ImportError):
                continue
            ok = Gtk.init_check() if ver == "4.0" else Gtk.init_check(sys.argv)[0]
            if not ok:
                log("no display to read the screens from")
                return
            self.gdk, self.gtk4 = Gdk, ver == "4.0"
            self.display = Gdk.Display.get_default()
            if self.gtk4:
                self.display.get_monitors().connect("items-changed", lambda *a: self._changed())
            else:
                self.display.get_default_screen().connect("monitors-changed", lambda *a: self._changed())
            self._hook_monitors()
            return
        log("no GTK 4 or 3: screens unknown")

    def _changed(self):
        self._hook_monitors()
        self.on_change()

    def _hook_monitors(self):
        # a scale or mode change keeps the monitor and changes its geometry
        for mon in self.monitors():
            if mon not in self._hooked:
                mon.connect("notify::geometry", lambda *a: self.on_change())
                self._hooked.append(mon)
        self._hooked = [m for m in self._hooked if m in self.monitors()]

    def monitors(self):
        if not self.display:
            return []
        if self.gtk4:
            model = self.display.get_monitors()
            return [model.get_item(i) for i in range(model.get_n_items())]
        return [self.display.get_monitor(i) for i in range(self.display.get_n_monitors())]

    def screens(self):
        """Every monitor as (x, y, w, h) in logical pixels (the units the pointer moves in)."""
        session = os.environ.get("XDG_SESSION_TYPE", "")
        return [screen_rect(g.x, g.y, g.width, g.height, mon.get_scale_factor(), session)
                for mon, g in ((m, m.get_geometry()) for m in self.monitors())]

    @staticmethod
    def _gsettings(schema_id):
        from gi.repository import Gio
        src = Gio.SettingsSchemaSource.get_default()
        schema = src.lookup(schema_id, True) if src else None
        return (Gio.Settings.new(schema_id), schema) if schema else (None, None)

    @staticmethod
    def _read(path):
        try:
            with open(os.path.expanduser(path), encoding="utf-8") as f:
                return f.read()
        except OSError:
            return None

    def speed(self):
        source = speed_source(os.environ.get("XDG_CURRENT_DESKTOP", ""))
        if source == "kde":
            return kde_speed(self._read("~/.config/kcminputrc"))
        if source:
            s, schema = self._gsettings(source)
            if s and schema.has_key("speed"):
                profile = s.get_string("accel-profile") if schema.has_key("accel-profile") else "default"
                return accel_speed(s.get_double("speed"), profile)
        return None

    def layout(self):
        if "KDE" in os.environ.get("XDG_CURRENT_DESKTOP", ""):
            return kde_layout(self._read("~/.config/kxkbrc"))
        s, schema = self._gsettings("org.gnome.desktop.input-sources")
        if s:
            mru = s.get_value("mru-sources").unpack() if schema.has_key("mru-sources") else []
            got = gnome_layout(mru, s.get_value("sources").unpack())
            if got or mru or s.get_value("sources").unpack():
                return got
        if os.environ.get("XDG_SESSION_TYPE") == "x11":
            import subprocess
            try:
                out = subprocess.run(["setxkbmap", "-query"], capture_output=True, text=True, timeout=2).stdout
                return xkb_query_layout(out)
            except (OSError, subprocess.SubprocessError):
                return None
        return None


class Switch:
    """The switch as BlueZ sees it: a connected 'Twindesk PC n' with the setup characteristic."""

    def __init__(self):
        self.bus = None
        self._said = None

    def _say_once(self, msg):
        if msg != self._said:
            log(msg)
            self._said = msg

    def find(self):
        """(device path, name, characteristic path), or None."""
        from gi.repository import Gio, GLib
        try:
            if self.bus is None:
                self.bus = Gio.bus_get_sync(Gio.BusType.SYSTEM, None)
            objs = self.bus.call_sync("org.bluez", "/", "org.freedesktop.DBus.ObjectManager",
                                      "GetManagedObjects", None, None, Gio.DBusCallFlags.NONE,
                                      3000, None).unpack()[0]
        except GLib.Error as e:
            self._say_once("Bluetooth not reachable (%s); trying again" % e.message)
            return None
        for path, ifs in sorted(objs.items()):
            d = ifs.get("org.bluez.Device1")
            if not d or not d.get("Connected") or not d.get("ServicesResolved"):
                continue
            if SETUP_SERVICE not in [u.lower() for u in d.get("UUIDs", [])]:
                continue
            name = d.get("Name") or d.get("Alias") or ""
            if name == "Twindesk setup":
                continue
            for cpath, cifs in objs.items():
                c = cifs.get("org.bluez.GattCharacteristic1")
                if c and cpath.startswith(path + "/") and c.get("UUID", "").lower() == SETUP_CHAR:
                    self._said = None
                    return (path, name, cpath)
        self._say_once("no switch connected")
        return None

    def _objects(self):
        """BlueZ's objects; {} while it can't be reached."""
        from gi.repository import Gio, GLib
        try:
            return self.bus.call_sync("org.bluez", "/", "org.freedesktop.DBus.ObjectManager",
                                      "GetManagedObjects", None, None, Gio.DBusCallFlags.NONE,
                                      3000, None).unpack()[0]
        except GLib.Error:
            return {}

    def is_switch(self, path):
        return is_switch(self._objects().get(path))

    def may_rejoin(self, path):
        return may_rejoin(self._objects(), path)

    def connect(self, path, done):
        """Asks BlueZ to connect a paired device; done(None), or done(the error) when it didn't."""
        from gi.repository import Gio, GLib

        def answered(bus, result):
            try:
                bus.call_finish(result)
            except GLib.Error as e:
                done(e.message)
            else:
                done(None)
        self.bus.call("org.bluez", path, "org.bluez.Device1", "Connect", None, None,
                      Gio.DBusCallFlags.NONE, 60000, None, answered)

    def write(self, char_path, line):
        """One line, written without response. False when BlueZ refused it."""
        from gi.repository import Gio, GLib
        args = GLib.Variant("(aya{sv})", (list(line.encode()), {"type": GLib.Variant("s", "command")}))
        try:
            self.bus.call_sync("org.bluez", char_path, "org.bluez.GattCharacteristic1", "WriteValue",
                               args, None, Gio.DBusCallFlags.NONE, 3000, None)
            return True
        except GLib.Error as e:
            log("couldn't send %r: %s" % (line, e.message))
            return False

    def find_clip(self, dev_path):
        """The clipboard characteristic's path on that device, or None (firmware without it)."""
        from gi.repository import Gio, GLib
        try:
            objs = self.bus.call_sync("org.bluez", "/", "org.freedesktop.DBus.ObjectManager",
                                      "GetManagedObjects", None, None, Gio.DBusCallFlags.NONE,
                                      3000, None).unpack()[0]
        except GLib.Error:
            return None
        for cpath, cifs in objs.items():
            c = cifs.get("org.bluez.GattCharacteristic1")
            if c and cpath.startswith(dev_path + "/") and c.get("UUID", "").lower() == CLIP_CHAR:
                return cpath
        return None

    def clip_acquire(self, char_path):
        """AcquireNotify: (fd, mtu). Each read of the fd is one notification. Raises GLib.Error."""
        from gi.repository import Gio, GLib
        res, fds = self.bus.call_with_unix_fd_list_sync(
            "org.bluez", char_path, "org.bluez.GattCharacteristic1", "AcquireNotify",
            GLib.Variant("(a{sv})", ({},)), GLib.VariantType("(hq)"), Gio.DBusCallFlags.NONE,
            5000, None, None)
        handle, mtu = res.unpack()
        return fds.get(handle), mtu

    def clip_write(self, char_path, pkt):
        """One clipboard packet, written without response (not waited for)."""
        from gi.repository import Gio, GLib
        args = GLib.Variant("(aya{sv})", (list(pkt), {"type": GLib.Variant("s", "command")}))

        def done(bus, result):
            try:
                bus.call_finish(result)
            except GLib.Error as e:
                log("clipboard packet refused: %s" % e.message)

        self.bus.call("org.bluez", char_path, "org.bluez.GattCharacteristic1", "WriteValue", args,
                      None, Gio.DBusCallFlags.NONE, 3000, None, done)

    def watch(self, on_change, on_drop):
        """Calls on_change when a Bluetooth device connects, disconnects or finishes discovery, and
        on_drop(path, reason) for each disconnect (BlueZ 5.82 and newer)."""
        if self.bus is None:
            return

        def changed(_bus, _sender, _path, _iface, _signal, params):
            iface, props, _ = params.unpack()
            if iface == "org.bluez.Device1" and ("Connected" in props or "ServicesResolved" in props):
                on_change()

        self.bus.signal_subscribe("org.bluez", "org.freedesktop.DBus.Properties", "PropertiesChanged",
                                  None, None, 0, changed)
        self.bus.signal_subscribe("org.bluez", "org.bluez.Device1", "Disconnected", None, None, 0,
                                  lambda _b, _s, path, _i, _n, params: on_drop(path, params.unpack()[0]))


SNI_XML = """<node>
 <interface name="org.kde.StatusNotifierItem">
  <property name="Category" type="s" access="read"/>
  <property name="Id" type="s" access="read"/>
  <property name="Title" type="s" access="read"/>
  <property name="Status" type="s" access="read"/>
  <property name="WindowId" type="i" access="read"/>
  <property name="IconName" type="s" access="read"/>
  <property name="IconThemePath" type="s" access="read"/>
  <property name="ToolTip" type="(sa(iiay)ss)" access="read"/>
  <property name="ItemIsMenu" type="b" access="read"/>
  <property name="Menu" type="o" access="read"/>
  <method name="ContextMenu"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
  <method name="Activate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
  <method name="SecondaryActivate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
  <method name="Scroll"><arg name="delta" type="i" direction="in"/><arg name="orientation" type="s" direction="in"/></method>
  <signal name="NewIcon"/>
  <signal name="NewTitle"/>
  <signal name="NewToolTip"/>
  <signal name="NewStatus"><arg name="status" type="s"/></signal>
 </interface>
</node>"""

MENU_XML = """<node>
 <interface name="com.canonical.dbusmenu">
  <property name="Version" type="u" access="read"/>
  <property name="TextDirection" type="s" access="read"/>
  <property name="Status" type="s" access="read"/>
  <property name="IconThemePath" type="as" access="read"/>
  <method name="GetLayout">
   <arg type="i" name="parentId" direction="in"/><arg type="i" name="recursionDepth" direction="in"/>
   <arg type="as" name="propertyNames" direction="in"/>
   <arg type="u" name="revision" direction="out"/><arg type="(ia{sv}av)" name="layout" direction="out"/>
  </method>
  <method name="GetGroupProperties">
   <arg type="ai" name="ids" direction="in"/><arg type="as" name="propertyNames" direction="in"/>
   <arg type="a(ia{sv})" name="properties" direction="out"/>
  </method>
  <method name="GetProperty">
   <arg type="i" name="id" direction="in"/><arg type="s" name="name" direction="in"/>
   <arg type="v" name="value" direction="out"/>
  </method>
  <method name="Event">
   <arg type="i" name="id" direction="in"/><arg type="s" name="eventId" direction="in"/>
   <arg type="v" name="data" direction="in"/><arg type="u" name="timestamp" direction="in"/>
  </method>
  <method name="EventGroup">
   <arg type="a(isvu)" name="events" direction="in"/><arg type="ai" name="idErrors" direction="out"/>
  </method>
  <method name="AboutToShow"><arg type="i" name="id" direction="in"/><arg type="b" name="needUpdate" direction="out"/></method>
  <method name="AboutToShowGroup">
   <arg type="ai" name="ids" direction="in"/><arg type="ai" name="updatesNeeded" direction="out"/>
   <arg type="ai" name="idErrors" direction="out"/>
  </method>
  <signal name="ItemsPropertiesUpdated"><arg type="a(ia{sv})" name="updatedProps"/><arg type="a(ias)" name="removedProps"/></signal>
  <signal name="LayoutUpdated"><arg type="u" name="revision"/><arg type="i" name="parent"/></signal>
  <signal name="ItemActivationRequested"><arg type="i" name="id"/><arg type="u" name="timestamp"/></signal>
 </interface>
</node>"""


def _data_dir():
    return os.path.join(os.environ.get("XDG_DATA_HOME") or os.path.expanduser("~/.local/share"), "twindesk")


def conf_path():
    return os.path.join(os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config"),
                        "twindesk", "helper.conf")


class Tray:
    """The top-bar icon and its menu, as a StatusNotifierItem with a dbusmenu: shown by KDE, and by
    GNOME with the AppIndicator extension (Ubuntu has it on). With no host the helper works on, iconless."""

    ICON = "twindesk-helper"

    def __init__(self, on_action):
        self.on_action = on_action
        self.items = []
        self.tooltip = ""
        self.revision = 1
        self.bus = None
        self.name = "org.kde.StatusNotifierItem-%d-1" % os.getpid()
        self.icon_dir = os.path.join(_data_dir(), "icons")

    def _write_icon(self):
        # beside the theme folders (unthemed lookup) and in hicolor, for hosts that look only there
        for d in (self.icon_dir, os.path.join(self.icon_dir, "hicolor", "scalable", "apps")):
            path = os.path.join(d, self.ICON + ".svg")
            try:
                with open(path, encoding="utf-8") as f:
                    if f.read() == TRAY_ICON_SVG:
                        continue
            except OSError:
                pass
            os.makedirs(d, exist_ok=True)
            with open(path + ".new", "w", encoding="utf-8") as f:
                f.write(TRAY_ICON_SVG)
            os.replace(path + ".new", path)

    def start(self):
        from gi.repository import Gio, GLib
        try:
            self._write_icon()
            self.bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
            sni = Gio.DBusNodeInfo.new_for_xml(SNI_XML).interfaces[0]
            menu = Gio.DBusNodeInfo.new_for_xml(MENU_XML).interfaces[0]
            # register_object_with_closures2 (GLib 2.84+) replaces register_object, which now warns
            register = getattr(self.bus, "register_object_with_closures2", self.bus.register_object)
            register("/StatusNotifierItem", sni, self._sni_call, self._sni_prop, None)
            register("/MenuBar", menu, self._menu_call, self._menu_prop, None)
            # the name first (synchronously), so a host never looks it up before it is ours
            self.bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                               "RequestName", GLib.Variant("(su)", (self.name, 4)), None,
                               Gio.DBusCallFlags.NONE, 3000, None)
        except (GLib.Error, OSError) as e:
            log("no top-bar icon: %s" % e)
            self.bus = None
            return
        # register now and again whenever the panel restarts (a GNOME Shell restart, a KDE panel crash)
        Gio.bus_watch_name_on_connection(self.bus, "org.kde.StatusNotifierWatcher",
                                         Gio.BusNameWatcherFlags.NONE, self._watcher_up, None)

    def _watcher_up(self, bus, _name, _owner):
        from gi.repository import Gio, GLib

        def done(conn, res):
            try:
                conn.call_finish(res)
            except GLib.Error as e:
                log("top bar didn't take the icon: %s" % e.message)

        bus.call("org.kde.StatusNotifierWatcher", "/StatusNotifierWatcher", "org.kde.StatusNotifierWatcher",
                 "RegisterStatusNotifierItem", GLib.Variant("(s)", (self.name,)), None,
                 Gio.DBusCallFlags.NONE, 5000, None, done)

    def update(self, version, status, side, clip_on=True, clip_line=None, smooth_on=True, signal_lines=()):
        items = menu_items(version, status, side, clip_on, clip_line, smooth_on, signal_lines)
        if items == self.items:
            return
        self.items = items
        self.tooltip = status
        if self.bus:
            from gi.repository import GLib
            self.revision += 1
            self.bus.emit_signal(None, "/MenuBar", "com.canonical.dbusmenu", "LayoutUpdated",
                                 GLib.Variant("(ui)", (self.revision, 0)))
            self.bus.emit_signal(None, "/StatusNotifierItem", "org.kde.StatusNotifierItem", "NewToolTip", None)

    # ---- D-Bus handlers ----

    @staticmethod
    def _props(props):
        from gi.repository import GLib
        out = {}
        for k, v in props.items():
            if isinstance(v, bool):
                out[k] = GLib.Variant("b", v)
            elif isinstance(v, int):
                out[k] = GLib.Variant("i", v)
            else:
                out[k] = GLib.Variant("s", v)
        return out

    def _node(self, item_id, props, children):
        from gi.repository import GLib
        return (item_id, self._props(props),
                [GLib.Variant("(ia{sv}av)", self._node(*c)) for c in children])

    def _sni_prop(self, _conn, _sender, _path, _iface, prop):
        from gi.repository import GLib
        values = {
            "Category": ("s", "Hardware"), "Id": ("s", "twindesk-helper"), "Title": ("s", "Twindesk"),
            "Status": ("s", "Active"), "WindowId": ("i", 0), "IconName": ("s", self.ICON),
            "IconThemePath": ("s", self.icon_dir), "ItemIsMenu": ("b", True), "Menu": ("o", "/MenuBar"),
            "ToolTip": ("(sa(iiay)ss)", (self.ICON, [], "Twindesk", self.tooltip)),
        }
        t, v = values[prop]
        return GLib.Variant(t, v)

    def _sni_call(self, _conn, _sender, _path, _iface, _method, _params, invocation):
        invocation.return_value(None)  # ItemIsMenu: the host opens the menu itself on any click

    def _menu_prop(self, _conn, _sender, _path, _iface, prop):
        from gi.repository import GLib
        values = {"Version": ("u", 3), "TextDirection": ("s", "ltr"), "Status": ("s", "normal"),
                  "IconThemePath": ("as", [])}
        t, v = values[prop]
        return GLib.Variant(t, v)

    def _event(self, item_id, event_id):
        action = menu_action(item_id)
        if event_id == "clicked" and action:
            from gi.repository import GLib
            GLib.idle_add(self.on_action, action)

    def _menu_call(self, _conn, _sender, _path, _iface, method, params, invocation):
        from gi.repository import GLib
        args = params.unpack()
        by_id = dict(self.items)
        if method == "GetLayout":
            parent = args[0]
            if parent == 0:
                node = self._node(*menu_layout(self.items))
            else:
                node = self._node(parent, by_id.get(parent, {}), [])
            invocation.return_value(GLib.Variant("(u(ia{sv}av))", (self.revision, node)))
        elif method == "GetGroupProperties":
            ids = args[0] or [i for i, _ in self.items]
            invocation.return_value(GLib.Variant("(a(ia{sv}))", (
                [(i, self._props(by_id[i])) for i in ids if i in by_id],)))
        elif method == "GetProperty":
            v = self._props(by_id.get(args[0], {})).get(args[1], GLib.Variant("s", ""))
            invocation.return_value(GLib.Variant("(v)", (v,)))
        elif method == "Event":
            self._event(args[0], args[1])
            invocation.return_value(None)
        elif method == "EventGroup":
            for item_id, event_id, _data, _ts in args[0]:
                self._event(item_id, event_id)
            invocation.return_value(GLib.Variant("(ai)", ([],)))
        elif method == "AboutToShow":
            invocation.return_value(GLib.Variant("(b)", (False,)))
        elif method == "AboutToShowGroup":
            invocation.return_value(GLib.Variant("(aiai)", ([], [])))
        else:
            invocation.return_dbus_error("org.freedesktop.DBus.Error.UnknownMethod", method)


def notify(text):
    """A desktop notification; without a notification service only the log has it."""
    from gi.repository import Gio, GLib
    log("notification: %s" % text)

    def sent(bus, result):
        try:
            bus.call_finish(result)
        except GLib.Error as e:
            log("notification not shown: %s" % e.message)
    try:
        bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    except GLib.Error as e:
        log("notification not shown: %s" % e.message)
        return
    bus.call("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
             "Notify", GLib.Variant("(susssasa{sv}i)", ("Twindesk", 0, "input-mouse", "Twindesk", text, [], {}, -1)),
             None, Gio.DBusCallFlags.NONE, 10000, None, sent)


class ClipAgentProc:
    """This helper run again with --clipboard-agent, as a child: lines in, lines out."""

    def __init__(self, on_line, on_exit):
        from gi.repository import Gio
        path = os.path.realpath(__file__)
        self.proc = Gio.Subprocess.new([sys.executable, path, "--clipboard-agent"],
                                       Gio.SubprocessFlags.STDIN_PIPE | Gio.SubprocessFlags.STDOUT_PIPE)
        self.out = Gio.DataInputStream.new(self.proc.get_stdout_pipe())
        self.inp = self.proc.get_stdin_pipe()
        self.on_line, self.on_exit = on_line, on_exit
        self._read()
        self.proc.wait_async(None, lambda p, r: self.on_exit())

    def _read(self):
        self.out.read_line_async(0, None, self._got)

    def _got(self, stream, result):
        from gi.repository import GLib
        try:
            line, _ = stream.read_line_finish_utf8(result)
        except GLib.Error:
            line = None
        if line is None:
            return
        self.on_line(line)
        self._read()

    def send_line(self, line):
        from gi.repository import GLib
        try:
            self.inp.write_all((line + "\n").encode("ascii"), None)
        except GLib.Error as e:
            log("clipboard child: %s" % e.message)


CLIP_PACE_MS = 15         # one packet per 15 ms to the switch (≈4 KB/s at MTU 64)
CLIP_AGENT_RETRY_S = 30    # the child stopped: start it once more after this
CLIP_REFUSED_RETRY_S = 60  # Bluetooth refused the clipboard notifications: ask again this often


class Helper:
    def __init__(self):
        from gi.repository import GLib
        self.GLib = GLib
        self.switch = Switch()
        self.desktop = Desktop(self._screens_changed)
        self.target = None        # (device path, name, char path) the lines went to
        self.last_sent = None     # the full set last sent there
        self._debounce = 0
        self._recheck = 0
        self.conf = conf_path()
        self.side = load_side(self.conf)
        self.smooth = load_smooth(self.conf)
        self.signal = SignalWatch(load_warned(self.conf))
        self.notify = notify
        self._signal_dev = None  # the switch the readings are from (its device path)
        self._signal_at = 0  # _now() of the last signal packet
        self.tray = Tray(self._menu_action)
        self.loop = None
        self.rejoin = Rejoin()
        self.clip = ClipShare(enabled=load_conf(self.conf).get("clipboard", "on") != "off")
        self.agent = None
        self._agent_tries = 0
        self._clip_char = None
        self._clip_dev = None
        self._clip_fd = None
        self._clip_watch = 0
        self._clip_queue = []
        self._pace = 0
        self._clip_retry_at = 0
        self._clip_missing_logged = None

    @staticmethod
    def _now():
        return time.monotonic()

    def lines(self):
        return setup_lines("linux", self.desktop.screens(), self.side, VERSION,
                           self.desktop.speed(), self.desktop.layout(), self.smooth)

    def _update_tray(self):
        if self.tray:
            name = self.target[1] if self.target else None
            self.tray.update(VERSION, status_text(name, self.desktop.screens()), self.side,
                             clip_on=self.clip.enabled, clip_line=self.clip.status(), smooth_on=self.smooth,
                             signal_lines=(self.signal.mouse_line(), self.signal.kbd_line()))

    def _menu_action(self, action):
        """A click in the top-bar menu (on the main loop)."""
        if action == "quit":
            log("quit from the menu")
            self.loop.quit()
            return False
        if action == "clip":
            self.clip.set_enabled(not self.clip.enabled)
            conf = load_conf(self.conf)
            conf["clipboard"] = "on" if self.clip.enabled else "off"
            save_conf(self.conf, conf)
            if not self.clip.enabled:
                self._clip_queue = []
            log("share clipboard %s" % conf["clipboard"])
            self._update_tray()
            return False
        if action == "smooth":
            self.smooth = not self.smooth
            conf = load_conf(self.conf)
            conf["smooth_pointer"] = "on" if self.smooth else "off"
            save_conf(self.conf, conf)
            log("smooth pointer %s" % conf["smooth_pointer"])
        if action in ("left", "right"):
            self.side = action
            save_side(self.conf, action)
        if self.target:
            lines = self.lines()
            if self.send(lines):
                self.last_sent = lines
        self._update_tray()
        return False

    def send(self, lines):
        """The lines to the switch. A refused write drops the target, so the 5 s check looks again."""
        ok = all(self.switch.write(self.target[2], ln) for ln in lines)
        if ok:
            log("%s: %s" % (pc_label(self.target[1]), ", ".join(lines)))
        else:
            self.target, self.last_sent = None, None
        return ok

    def check(self):
        """Find the switch; on a new connection send the full set."""
        found = self.switch.find()
        if found != self.target:
            self.target, self.last_sent = found, None
            if found:
                log("connected to %s" % found[1])
        # not on found != target: any Bluetooth device coming or going clears the target (_bt_changed)
        if (found and found[0]) != self._signal_dev:
            self._signal_dev = found and found[0]
            self.signal.reset()
        if not found:
            self._clip_drop()
        elif found[0] != self._clip_dev or self._clip_fd is None:
            self._clip_drop()
            self._clip_connect(found[0])
        if self.target and self.last_sent is None:
            lines = self.lines()
            if self.send(lines):
                self.last_sent = lines
        self._update_tray()
        return True

    def every_check(self):
        """Every 5 s: look for the switch when it isn't found; while it is, take the clipboard
        notifications again if they were lost (a hangup, or the characteristic only appeared after
        the switch's Service Changed, as on the first connection after an update)."""
        if not self.target:
            self._rejoin_step()
            return self.check()
        self.rejoin.back()
        if self._clip_fd is None and self._now() >= self._clip_retry_at:
            self._clip_drop()
            self._clip_connect(self.target[0])
            self._update_tray()
        return True

    def _dropped(self, path, reason):
        if not self.switch.is_switch(path):
            return
        log("the switch disconnected (%s)" % reason.rpartition(".")[2])
        self.rejoin.dropped(path, reason, self._now())

    def _rejoin_step(self):
        """The switch is away: connect it again when it is time to (Rejoin)."""
        path = self.rejoin.due(self._now())
        if not path or not self.switch.may_rejoin(path):
            return
        log("connecting the switch again")
        self.rejoin.started(self._now())

        def done(error):
            self.rejoin.finished()
            if error:
                log("the switch didn't connect: %s" % error)
        self.switch.connect(path, done)

    def tick(self):
        """Every 30 s: the full set when something changed, else the hello alone."""
        if not self.target:
            return True
        lines = self.lines()
        if lines != self.last_sent:
            if self.send(lines):
                self.last_sent = lines
        elif not self.switch.write(self.target[2], lines[0]):
            self.target = None
        if self._now() - self._signal_at > SIGNAL_STALE_S:
            self.signal.reset()
        self._update_tray()
        return True

    def _signal_got(self, reading):
        self._signal_at = self._now()
        now = int(time.time())
        if self.signal.feed(reading, now):
            self.notify(SIGNAL_TEXT)
            conf = load_conf(self.conf)
            conf["signal_warned"] = str(now)
            try:
                save_conf(self.conf, conf)
            except OSError as e:  # raised here it would end the clipboard notifications, too
                log("couldn't save the time of the notification: %s" % e)
        self._update_tray()

    # ---- shared clipboard ----

    def _start_agent(self):
        try:
            self.agent = ClipAgentProc(self._agent_line, self._agent_exited)
        except Exception as e:  # GLib.Error, OSError
            log("clipboard child didn't start: %s" % e)
            self.agent = None

    def _agent_exited(self):
        self.agent = None
        self.clip.desktop_problem = "Clipboard: not available on this desktop"
        self._agent_tries += 1
        if self._agent_tries < 2:
            log("clipboard child stopped; starting it again in %d s" % CLIP_AGENT_RETRY_S)
            self.GLib.timeout_add_seconds(CLIP_AGENT_RETRY_S, lambda: self._start_agent() and False)
        else:
            log("clipboard child stopped again: clipboard not shared until the helper restarts")
        self._update_tray()

    def _agent_line(self, line):
        kind, text = parse_agent_line(line)
        if kind == "copy":
            self._clip_send(self.clip.on_copy(text))
        elif kind == "secret":
            log("secret copy skipped")
        elif kind == "ready":
            self.clip.desktop_problem = None
            log("clipboard child ready")
        elif kind == "error":
            log("clipboard not available on this desktop: %s" % text)
        self._update_tray()

    def _clip_send(self, packets):
        if not packets:
            return
        self._clip_queue = list(packets)  # a new copy replaces what is still waiting
        log("clipboard: sending %d packets" % len(packets))
        if not self._pace:
            self._pace = self.GLib.timeout_add(CLIP_PACE_MS, self._clip_tick)

    def _clip_tick(self):
        if not self._clip_queue or not self._clip_char:
            self._pace = 0
            return False
        self.switch.clip_write(self._clip_char, self._clip_queue.pop(0))
        return True

    def _clip_notified(self, data):
        reading = parse_signal(data)
        if reading:
            self._signal_got(reading)
            return
        text = self.clip.on_packet(data)
        if text is not None:
            log("clipboard: got %d bytes from the other PC" % len(text.encode("utf-8")))
            if self.agent:
                self.agent.send_line(agent_line("set", text))
            self._update_tray()

    def _clip_connect(self, dev_path):
        char = self.switch.find_clip(dev_path)
        self._clip_dev = dev_path
        if not char:
            self.clip.available = False
            self._clip_retry_at = self._now() + CHECK_S
            if self._clip_missing_logged != dev_path:
                self._clip_missing_logged = dev_path
                log("this switch has no shared clipboard (needs a switch update)")
            return
        try:
            fd, mtu = self.switch.clip_acquire(char)
        except self.GLib.Error as e:
            self.clip.link_problem = "Clipboard: Bluetooth refused, see the log"
            self._clip_retry_at = self._now() + CLIP_REFUSED_RETRY_S
            log("clipboard: Bluetooth refused the notifications: %s" % e.message)
            return
        self._clip_missing_logged = None
        self._clip_char, self._clip_fd = char, fd
        self.clip.on_connect(mtu)
        self._clip_watch = fd_watch(fd, self._clip_readable)
        log("clipboard: notifications on (MTU %d)" % mtu)

    def _clip_readable(self, fd, cond):
        data = b""
        if cond & self.GLib.IOCondition.IN:
            try:
                data = os.read(fd, 512)
            except OSError:
                data = b""
        if data:
            self._clip_notified(data)
            return True
        self._clip_watch = 0
        self._clip_drop()
        return False

    def _clip_drop(self):
        if self._clip_watch:
            self.GLib.source_remove(self._clip_watch)
            self._clip_watch = 0
        if self._clip_fd is not None:
            try:
                os.close(self._clip_fd)
            except OSError:
                pass
        self._clip_fd = self._clip_char = self._clip_dev = None
        self._clip_queue = []
        self.clip.on_disconnect()

    def _screens_changed(self):
        if self._debounce:
            self.GLib.source_remove(self._debounce)
        self._debounce = self.GLib.timeout_add(DEBOUNCE_MS, self._resend_if_changed)

    def _resend_if_changed(self):
        self._debounce = 0
        if self.target:
            lines = self.lines()
            if lines != self.last_sent and self.send(lines):
                self.last_sent = lines
        self._update_tray()
        return False

    def _bt_changed(self):
        # a reconnect within the 5 s poll would otherwise go unnoticed: look again shortly
        if not self._recheck:
            def again():
                self._recheck = 0
                self.target = None
                self.check()
                return False
            self._recheck = self.GLib.timeout_add(500, again)

    def _update_check(self):
        """Looks for an update off the main loop, so the hellos keep going."""
        import threading
        threading.Thread(target=self._update_worker, daemon=True).start()
        return True

    def _update_worker(self):
        path = os.path.realpath(__file__)
        try:
            new = update_once(VERSION, path, fetch_latest, download)
        except Exception as e:  # network, GitHub or disk: try again tomorrow
            log("update check failed: %s" % e)
            return
        if new:
            log("updated to %s; restarting" % new)
            self.GLib.idle_add(self._restart, path)

    def _restart(self, path):
        """Runs the new helper in this process. The lock file is closed on exec (Python opens files
        non-inheritable), so the new helper takes the lock."""
        sys.stderr.flush()
        os.execv(sys.executable, [sys.executable, path])

    def run(self):
        self.tray.start()
        self._start_agent()
        self.check()
        self.switch.watch(self._bt_changed, self._dropped)
        self.GLib.timeout_add_seconds(CHECK_S, self.every_check)
        self.GLib.timeout_add_seconds(HELLO_S, self.tick)

        def first_update_check():
            self._update_check()
            self.GLib.timeout_add_seconds(UPDATE_EVERY_S, self._update_check)
            return False

        self.GLib.timeout_add_seconds(UPDATE_FIRST_S, first_update_check)
        self.loop = self.GLib.MainLoop()
        self.loop.run()


def take_lock():
    """True when this is the only copy running (the lock lives as long as the process)."""
    import fcntl
    d = os.environ.get("XDG_RUNTIME_DIR") or os.path.expanduser("~/.cache")
    os.makedirs(d, exist_ok=True)
    f = open(os.path.join(d, "twindesk-helper.lock"), "w")
    try:
        fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        f.close()
        return False
    take_lock.file = f  # keep it open
    return True


def main(argv):
    if "--version" in argv:
        print(VERSION)
        return 0
    if "--clipboard-agent" in argv:
        return run_clip_agent()
    try:
        import gi  # noqa: F401
    except ImportError:
        log("needs PyGObject (python3-gi); run the installer again for the package name")
        return 1
    if "--once" in argv:
        h = Helper()
        found = h.switch.find()
        if not found:
            print("no switch connected over Bluetooth")
            return 1
        h.target = found
        lines = h.lines()
        print("Twindesk helper %s, connected to %s" % (VERSION, found[1]))
        print(", ".join(lines))
        return 0 if h.send(lines) else 1
    if not take_lock():
        log("already running")
        return 0
    log("Twindesk helper %s" % VERSION)
    Helper().run()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
