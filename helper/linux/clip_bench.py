#!/usr/bin/python3
"""Bench client for the switch's shared clipboard (a dev tool: not installed, not used by the helper).

Talks to the switch's clipboard characteristic over BlueZ, on a PC already connected to
"Twindesk PC n" with C3 firmware that has the characteristic:

  clip_bench.py listen [--show] [--secs N]  switch on notifications; report every complete text
                                    (and, at the end, how many packet signals arrived)
  clip_bench.py send <n>             send the made-up test text of n bytes (paced, 15 ms a packet)
  clip_bench.py subscribe-loop <k>   switch notifications on and off k times, 1 s apart

Texts are reported by length and CRC; the text itself is printed only with --show. With the
switch's console command "T<n> <kb>" (the other PC's number) the switch makes up a text as if the
other PC had copied it, so both directions can be checked with only this PC running a client.
"""
import os
import sys
import time
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import twindesk_helper as th  # noqa: E402

CHAR_IF = "org.bluez.GattCharacteristic1"
NO_SWITCH = "no switch, or no clipboard characteristic (switch needs the update?)"
PACE_S = 0.015


def find_clip():
    """(bus, switch name, clipboard characteristic path), or None."""
    from gi.repository import Gio
    sw = th.Switch()
    found = sw.find()
    if not found:
        return None
    dev, name, _setup = found
    objs = sw.bus.call_sync("org.bluez", "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects",
                            None, None, Gio.DBusCallFlags.NONE, 3000, None).unpack()[0]
    for path, ifs in objs.items():
        c = ifs.get(CHAR_IF)
        if c and path.startswith(dev + "/") and c.get("UUID", "").lower() == th.CLIP_CHAR:
            return sw.bus, name, path
    return None


def chunk_mtu(bus, path):
    """The link's ATT MTU as BlueZ reports it on the characteristic; 23 when it doesn't."""
    from gi.repository import Gio, GLib
    try:
        v = bus.call_sync("org.bluez", path, "org.freedesktop.DBus.Properties", "Get",
                          GLib.Variant("(ss)", (CHAR_IF, "MTU")), None, Gio.DBusCallFlags.NONE, 3000, None)
        return int(v.unpack()[0])
    except GLib.Error:
        return 23


def call(bus, path, method, args=None):
    from gi.repository import Gio
    return bus.call_sync("org.bluez", path, CHAR_IF, method, args, None, Gio.DBusCallFlags.NONE, 5000, None)


def cmd_send(n):
    found = find_clip()
    if not found:
        print(NO_SWITCH)
        return 2
    from gi.repository import GLib
    bus, name, path = found
    data = th.clip_test_text(n) if n <= th.CLIP_MAX else b"x" * n  # over the limit: clip_packets refuses it
    if len(data) != n:
        print("note: %d bytes asked, %d sent (cut on a character border)" % (n, len(data)))
    mtu = chunk_mtu(bus, path)
    packets = th.clip_packets(data, mtu, int(time.time()) % 255 + 1)
    if not packets:
        print("refused: %d bytes is empty or over %d; nothing sent" % (len(data), th.CLIP_MAX))
        return 1
    t0 = time.monotonic()
    for p in packets:
        call(bus, path, "WriteValue", GLib.Variant("(aya{sv})", (list(p), {"type": GLib.Variant("s", "command")})))
        time.sleep(PACE_S)
    ms = (time.monotonic() - t0) * 1000
    print("sent %d bytes in %d packets (MTU %d), %.0f ms, to %s" % (len(data), len(packets), mtu, ms, name))
    return 0


def cmd_listen(show, secs=0):
    found = find_clip()
    if not found:
        print(NO_SWITCH)
        return 2
    from gi.repository import GLib
    bus, name, path = found
    rx = th.ClipReceiver()
    seen = [0]

    def changed(_bus, _sender, _path, _iface, _signal, params):
        iface, props, _ = params.unpack()
        if iface != CHAR_IF or "Value" not in props:
            return
        seen[0] += 1
        text = rx.feed(bytes(props["Value"]))
        if text is None:
            return
        same = text == th.clip_test_text(len(text))
        print("got %d bytes, crc ok (%08x), matches test text %s" % (len(text), zlib.crc32(text), "yes" if same else "no"),
              flush=True)
        if show:
            print(text.decode("utf-8", "replace"), flush=True)

    bus.signal_subscribe("org.bluez", "org.freedesktop.DBus.Properties", "PropertiesChanged", path, None, 0, changed)
    call(bus, path, "StartNotify")
    print("listening on %s (MTU %d); Ctrl+C to stop" % (name, chunk_mtu(bus, path)), flush=True)
    loop = GLib.MainLoop()
    if secs:
        GLib.timeout_add_seconds(secs, loop.quit)
    try:
        loop.run()
    except KeyboardInterrupt:
        pass
    try:
        call(bus, path, "StopNotify")
    except GLib.Error:
        pass
    mtu = chunk_mtu(bus, path)
    print("%d packet signal(s) arrived (a 16 KB text at MTU %d is %d packets)" % (seen[0], mtu, len(th.clip_packets(b"x" * th.CLIP_MAX, mtu, 1))))
    return 0


def cmd_subscribe_loop(k):
    found = find_clip()
    if not found:
        print(NO_SWITCH)
        return 2
    from gi.repository import GLib
    bus, name, path = found
    for i in range(k):
        try:
            call(bus, path, "StartNotify")
            time.sleep(1)
            call(bus, path, "StopNotify")
            time.sleep(1)
        except GLib.Error as e:
            print("round %d: %s" % (i + 1, e.message))
            return 1
        print("round %d of %d: ok" % (i + 1, k), flush=True)
    print("subscribed and unsubscribed %d times on %s" % (k, name))
    return 0


def main(argv):
    try:
        if len(argv) >= 2 and argv[1] == "listen":
            secs = int(argv[argv.index("--secs") + 1]) if "--secs" in argv else 0
            return cmd_listen("--show" in argv[2:], secs)
        if len(argv) == 3 and argv[1] == "send":
            return cmd_send(int(argv[2]))
        if len(argv) == 3 and argv[1] == "subscribe-loop":
            return cmd_subscribe_loop(int(argv[2]))
    except ImportError:
        print("needs PyGObject (python3-gi), as the helper does")
        return 2
    print(__doc__)
    return 64


if __name__ == "__main__":
    sys.exit(main(sys.argv))
