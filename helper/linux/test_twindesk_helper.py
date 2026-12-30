# Tests for the Linux helper's pure logic. Run: python3 -I -m unittest discover -s helper/linux -v
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import twindesk_helper as th  # noqa: E402

CASES = os.path.join(HERE, "..", "cases.txt")
UPDATE_CASES = os.path.join(HERE, "..", "update-cases.txt")
CLIP_CASES = os.path.join(HERE, "..", "clip-cases.txt")
SIGNAL_CASES = os.path.join(HERE, "..", "signal-cases.txt")


class SharedCases(unittest.TestCase):
    def test_every_case(self):
        cases = th.read_cases(CASES)
        self.assertGreaterEqual(len(cases), 10)
        for c in cases:
            with self.subTest(c["name"]):
                got = th.setup_lines(c["os"], c["rects"], c["side"], c["version"], c["speed"], c["layout"])
                self.assertEqual(got, c["expected"])


class Clip(unittest.TestCase):
    """The clipboard packets, against the cases the firmware's host tests also read."""

    def test_shared_clip_cases(self):
        cases = th.read_clip_cases(CLIP_CASES)
        self.assertGreaterEqual(len(cases), 10)
        for c in cases:
            with self.subTest(c["name"]):
                data = th.clip_normalize(c["text"]).encode("utf-8")
                got = th.clip_packets(data, c["mtu"], c["id"])
                exp = c["packets"]
                if exp is None:
                    self.assertEqual(got, [])
                    continue
                if isinstance(exp, dict):
                    self.assertEqual(len(got), exp["count"])
                    self.assertEqual(got[0], exp["first"])
                    self.assertEqual(got[-1], exp["last"])
                else:
                    self.assertEqual(got, exp)
                rx = th.ClipReceiver()
                results = [rx.feed(p) for p in got]
                self.assertEqual(results[-1], data)
                self.assertTrue(all(r is None for r in results[:-1]))

    @staticmethod
    def _start(ident, data, crc=None):
        import struct
        import zlib
        return struct.pack("<BBHI", 1, ident, len(data), zlib.crc32(data) if crc is None else crc)

    @staticmethod
    def _data(ident, off, data):
        import struct
        return struct.pack("<BBH", 2, ident, off) + data

    def test_receiver_drops(self):
        S, D = self._start, self._data

        def fresh(text=b"hello", ident=9):
            rx = th.ClipReceiver()
            self.assertIsNone(rx.feed(S(ident, text)))
            return rx

        self.assertIsNone(fresh().feed(D(9, 1, b"ello")))      # gap
        self.assertIsNone(fresh().feed(D(8, 0, b"hello")))     # another id
        self.assertIsNone(fresh().feed(D(9, 0, b"hello!")))    # too many bytes
        rx = th.ClipReceiver()                                 # CRC off by one
        import zlib
        rx.feed(S(9, b"hello", (zlib.crc32(b"hello") + 1) & 0xffffffff))
        self.assertIsNone(rx.feed(D(9, 0, b"hel")))
        self.assertIsNone(rx.feed(D(9, 3, b"lo")))
        self.assertIsNone(th.ClipReceiver().feed(D(9, 0, b"hello")))  # nothing active
        self.assertIsNone(th.ClipReceiver().feed(S(9, b"")))           # length 0
        rx = th.ClipReceiver()
        self.assertIsNone(rx.feed(self._start(9, b"a" * 16385)))      # over 16 KB: ignored
        self.assertIsNone(rx.feed(D(9, 0, b"a")))
        rx = fresh()
        self.assertIsNone(rx.feed(D(9, 0, b"")))                       # header only: dropped
        self.assertIsNone(rx.feed(D(9, 0, b"hello")))                  # and the text is gone
        self.assertEqual(fresh().feed(D(9, 0, b"hello")), b"hello")   # a good one
        for second in (5, 6):                                          # any Start restarts
            rx = fresh(b"abcdef", 5)
            self.assertIsNone(rx.feed(D(5, 0, b"abc")))
            self.assertIsNone(rx.feed(S(second, b"xy")))
            self.assertEqual(rx.feed(D(second, 0, b"xy")), b"xy")

    def test_test_text(self):
        import zlib
        self.assertEqual(zlib.crc32(th.clip_test_text(100)), 0x1e63c6c1)
        self.assertEqual(len(th.clip_test_text(37)), 35)
        self.assertEqual(zlib.crc32(th.clip_test_text(16384)), 0x8021e4f6)

    def test_ids(self):
        self.assertEqual(th.clip_next_id(1), 2)
        self.assertEqual(th.clip_next_id(255), 1)
        self.assertEqual(th.clip_next_id(0), 1)

    def test_normalize(self):
        self.assertEqual(th.clip_normalize("a\r\nb\rc\n"), "a\nb\nc\n")


class Signal(unittest.TestCase):
    """The weak-signal warning: ../signal-cases.txt, then what a file of cases can't say."""
    BAD = (-9, 52, -5)
    BAD_PACKET = bytes.fromhex("03f73400fb")

    def test_shared_signal_cases(self):
        packets, cases = th.read_signal_cases(SIGNAL_CASES)
        self.assertGreaterEqual(len(packets), 10)
        for p in packets:
            with self.subTest(p["name"]):
                self.assertEqual(th.parse_signal(p["packet"]), p["reading"])
        self.assertGreaterEqual(len(cases), 18)
        shown = {"good": "good", "weak": "weak, move the switch closer", "-": None}
        for c in cases:
            with self.subTest(c["name"]):
                w = th.SignalWatch()
                told = [n for n, v in enumerate(c["readings"], 1) if w.feed(v, 1e9 + 60 * n)]
                self.assertEqual(told, [c["notify"]] if c["notify"] else [])
                for line, what, want in ((w.mouse_line(), "Mouse", c["mouse"]), (w.kbd_line(), "Keyboard", c["kbd"])):
                    self.assertEqual(line, shown[want] and "%s signal: %s" % (what, shown[want]))

    def test_once_a_day(self):
        w, t = th.SignalWatch(), 1e9
        self.assertEqual([w.feed(self.BAD, t + i) for i in range(5)], [False] * 4 + [True])
        first = t + 4
        self.assertFalse(w.feed(self.BAD, first + 24 * 3600 - 60))
        self.assertTrue(w.feed(self.BAD, first + 24 * 3600))

    def test_the_last_warning_is_remembered(self):
        w = th.SignalWatch(1e9)
        self.assertFalse(any(w.feed(self.BAD, 1e9 + 3600 + i) for i in range(9)))
        self.assertTrue(w.feed(self.BAD, 1e9 + 24 * 3600))

    def test_a_clock_set_back_does_not_silence_it(self):
        w = th.SignalWatch(2e9)
        self.assertTrue(any(w.feed(self.BAD, 1e9 + i) for i in range(5)))

    def test_reset_hides_both_lines_and_starts_again(self):
        w = th.SignalWatch()
        for i in range(4):
            w.feed(self.BAD, 1e9 + i)
        w.reset()
        self.assertEqual((w.mouse_line(), w.kbd_line()), (None, None))
        self.assertFalse(w.feed(self.BAD, 1e9 + 9))

    def test_load_warned(self):
        d = tempfile.mkdtemp()
        self.addCleanup(__import__("shutil").rmtree, d)
        conf = os.path.join(d, "helper.conf")
        self.assertEqual(th.load_warned(conf), 0)
        th.save_conf(conf, {"signal_warned": "1766660000"})
        self.assertEqual(th.load_warned(conf), 1766660000)
        th.save_conf(conf, {"signal_warned": "soon"})
        self.assertEqual(th.load_warned(conf), 0)

    def test_a_signal_packet_leaves_a_half_text_alone(self):
        rx = th.ClipReceiver()
        got = [rx.feed(p) for q in th.clip_packets(b"x" * 90, 64, 1) for p in (q, self.BAD_PACKET)]
        self.assertEqual([g for g in got if g], [b"x" * 90])

    def _helper(self):
        d = tempfile.mkdtemp()
        self.addCleanup(__import__("shutil").rmtree, d)

        class Sw:
            found = ("/dev", "Twindesk PC 1", "/dev/char")

            def write(self, path, line):
                return True

            def find(self):
                return self.found

        h = object.__new__(th.Helper)
        h.switch, h.conf, h.now = Sw(), os.path.join(d, "helper.conf"), 1000
        h._now = lambda: h.now
        h.target, h.last_sent = Sw.found, ["x"]
        h.lines = lambda: ["x"]
        h.clip = th.ClipShare(enabled=False)  # the signal comes with the clipboard off, too
        h.signal, h._signal_at, h.told, h.tray_lines = th.SignalWatch(), 0, [], []
        h.notify = h.told.append
        h._update_tray = lambda: h.tray_lines.append((h.signal.mouse_line(), h.signal.kbd_line()))
        h._clip_drop = lambda: None
        h._clip_connect = lambda dev: None
        h._clip_dev, h._clip_fd, h._signal_dev = "/dev", 5, None
        return h

    def test_helper_warns_once_and_remembers_it(self):
        h = self._helper()
        th.save_conf(h.conf, {"other": "left"})
        for _ in range(10):
            h._clip_notified(self.BAD_PACKET)
        self.assertEqual(h.told, ["Your mouse's signal is weak. Try moving the switch closer to it."])
        self.assertEqual(h.tray_lines[-1], ("Mouse signal: weak, move the switch closer", "Keyboard signal: good"))
        self.assertEqual(th.load_conf(h.conf)["other"], "left")
        self.assertGreater(th.load_warned(h.conf), 1.7e9)

    def test_no_packet_for_a_while_hides_the_lines(self):
        h = self._helper()
        for _ in range(3):
            h._clip_notified(self.BAD_PACKET)
        h.now += 120
        h.tick()
        self.assertIsNotNone(h.tray_lines[-1][0])
        h.now += 60
        h.tick()
        self.assertEqual(h.tray_lines[-1], (None, None))

    def test_another_bluetooth_device_changes_nothing(self):
        h = self._helper()
        h.check()
        told = []
        for _ in range(5):
            h._clip_notified(self.BAD_PACKET)
            told.append(len(h.told))
            h.target = None  # as _bt_changed does when any device connects or leaves
            h.check()
        self.assertIsNotNone(h.tray_lines[-1][0])
        self.assertEqual(told, [0, 0, 0, 0, 1])

    def test_another_switch_starts_again(self):
        h = self._helper()
        h.check()
        for _ in range(3):
            h._clip_notified(self.BAD_PACKET)
        self.assertIsNotNone(h.tray_lines[-1][0])
        h.switch.found = ("/dev2", "Twindesk PC 1", "/dev2/char")
        h.check()
        self.assertEqual(h.tray_lines[-1], (None, None))

    def test_a_settings_file_that_cannot_be_written_still_warns(self):
        h = self._helper()
        h.conf = os.path.join(os.path.dirname(h.conf), "file", "helper.conf")
        open(os.path.dirname(h.conf), "w").close()  # a file where the folder should be
        for _ in range(6):
            h._clip_notified(self.BAD_PACKET)
        self.assertEqual(len(h.told), 1)

    def test_a_new_connection_starts_again(self):
        h = self._helper()
        h.check()
        for _ in range(3):
            h._clip_notified(self.BAD_PACKET)
        self.assertIsNotNone(h.tray_lines[-1][0])
        h.switch.found = None
        h.check()
        self.assertEqual(h.tray_lines[-1], (None, None))


class Pure(unittest.TestCase):
    def test_pc_label(self):
        self.assertEqual(th.pc_label("Twindesk PC 2"), "PC 2")
        self.assertEqual(th.pc_label("Twindesk PC 1"), "PC 1")
        self.assertEqual(th.pc_label(None), "?")
        self.assertEqual(th.pc_label("Twindesk"), "?")
        self.assertEqual(th.pc_label("Twindesk setup"), "?")

    def test_layout_from_xkb(self):
        self.assertEqual(th.layout_from_xkb("de"), "de")
        self.assertEqual(th.layout_from_xkb("de+nodeadkeys"), "de")
        self.assertEqual(th.layout_from_xkb("us"), "us")
        self.assertEqual(th.layout_from_xkb("us+intl"), "us")
        self.assertEqual(th.layout_from_xkb("us(altgr-intl)"), "us")
        self.assertIsNone(th.layout_from_xkb("fr"))
        self.assertIsNone(th.layout_from_xkb("dvorak"))
        self.assertIsNone(th.layout_from_xkb(""))
        self.assertIsNone(th.layout_from_xkb(None))

    def test_desktop_size(self):
        self.assertEqual(th.desktop_size([]), (0, 0))
        self.assertEqual(th.desktop_size([(0, 0, 1920, 1080), (1920, 0, 1920, 1080)]), (3840, 1080))

    def test_importable_without_gi(self):
        self.assertNotIn("gi", sys.modules)


class DesktopSettings(unittest.TestCase):
    def test_accel_speed(self):
        self.assertEqual(th.accel_speed(0.0, "default"), 0.0)
        self.assertEqual(th.accel_speed(-0.4, "adaptive"), -0.4)
        self.assertIsNone(th.accel_speed(0.5, "flat"))
        self.assertIsNone(th.accel_speed(None, "default"))

    def test_gnome_layout(self):
        self.assertEqual(th.gnome_layout([], [("xkb", "us")]), "us")
        self.assertEqual(th.gnome_layout([("xkb", "de+nodeadkeys"), ("xkb", "us")], [("xkb", "us")]), "de")
        self.assertIsNone(th.gnome_layout([("ibus", "anthy")], [("xkb", "us")]))
        self.assertIsNone(th.gnome_layout([], []))

    def test_kde_speed(self):
        text = ("[Mouse]\ncursorTheme=breeze\n\n"
                "[Libinput][1133][16495][Logitech MX Master]\nPointerAcceleration=0.6\n\n"
                "[Libinput][4660][22136][Twindesk PC 1 Mouse]\nPointerAcceleration=-0.200\n"
                "PointerAccelerationProfile=2\n")
        self.assertEqual(th.kde_speed(text), -0.2)
        flat = "[Libinput][1][2][Twindesk PC 2]\nPointerAcceleration=0.3\nPointerAccelerationProfile=1\n"
        self.assertIsNone(th.kde_speed(flat))
        self.assertEqual(th.kde_speed("[Libinput][1][2][Twindesk PC 2]\nNaturalScroll=true\n"), 0.0)
        self.assertIsNone(th.kde_speed("[Mouse]\nX=1\n"))
        self.assertIsNone(th.kde_speed(""))

    def test_kde_layout(self):
        self.assertEqual(th.kde_layout("[Layout]\nDisplayNames=,\nLayoutList=de,us\nUse=true\n"), "de")
        self.assertIsNone(th.kde_layout("[Layout]\nLayoutList=fr\n"))
        self.assertIsNone(th.kde_layout("[Layout]\nUse=false\n"))

    def test_xkb_query_layout(self):
        self.assertEqual(th.xkb_query_layout("rules:      evdev\nmodel:      pc105\nlayout:     us,de\n"), "us")
        self.assertIsNone(th.xkb_query_layout("rules: evdev\n"))


class Review(unittest.TestCase):
    def test_x11_screens_in_device_pixels(self):
        # GTK gives application pixels (device / scale); on X11 the pointer moves in device pixels
        self.assertEqual(th.screen_rect(0, 0, 1920, 1080, 2, "x11"), (0, 0, 3840, 2160))
        self.assertEqual(th.screen_rect(1920, 0, 1280, 720, 2, "x11"), (3840, 0, 2560, 1440))
        self.assertEqual(th.screen_rect(0, 0, 1920, 1080, 2, "wayland"), (0, 0, 1920, 1080))
        self.assertEqual(th.screen_rect(0, 0, 1920, 1080, 1, "x11"), (0, 0, 1920, 1080))

    def test_speed_source_by_desktop(self):
        self.assertEqual(th.speed_source("ubuntu:GNOME"), "org.gnome.desktop.peripherals.mouse")
        self.assertEqual(th.speed_source("GNOME"), "org.gnome.desktop.peripherals.mouse")
        self.assertEqual(th.speed_source("Budgie:GNOME"), "org.gnome.desktop.peripherals.mouse")
        self.assertEqual(th.speed_source("X-Cinnamon"), "org.cinnamon.desktop.peripherals.mouse")
        self.assertEqual(th.speed_source("KDE"), "kde")
        self.assertIsNone(th.speed_source("XFCE"))
        self.assertIsNone(th.speed_source("MATE"))
        self.assertIsNone(th.speed_source(""))

    def test_failed_full_send_looks_for_the_switch_again(self):
        class Refusing:
            def write(self, path, line):
                return False

        class Desk:
            def screens(self): return [(0, 0, 1920, 1080)]
            def speed(self): return 0.0
            def layout(self): return "de"  # changed since the last set: tick sends the full set

        h = object.__new__(th.Helper)
        h.switch, h.desktop = Refusing(), Desk()
        h.side, h.tray = None, None
        h.smooth = True
        h.signal, h._signal_at = th.SignalWatch(), 0
        h.target = ("/org/bluez/hci0/dev_X", "Twindesk PC 1", "/org/bluez/hci0/dev_X/service1/char2")
        h.last_sent = ["helper dev", "os linux", "speed 0", "screen 1920x1080", "layout us"]
        h.tick()
        self.assertIsNone(h.target)


class Update(unittest.TestCase):
    def test_shared_update_cases(self):
        n = 0
        with open(UPDATE_CASES, encoding="utf-8") as f:
            for raw in f:
                line = raw.strip()
                if not line or line.startswith("#"):
                    continue
                url, current, latest, update = [x.strip() for x in line.split("|")]
                with self.subTest(url=url, current=current):
                    got = th.release_version(url)
                    self.assertEqual(got, None if latest == "-" else latest)
                    self.assertEqual(th.should_update(got, current), update == "yes")
                n += 1
        self.assertGreaterEqual(n, 8)

    def _helper_file(self, version):
        import tempfile
        d = tempfile.mkdtemp()
        self.addCleanup(__import__("shutil").rmtree, d)
        path = os.path.join(d, "twindesk-helper")
        with open(path, "w") as f:
            f.write('#!/usr/bin/python3\nVERSION = "%s"  # set by the release build\n' % version)
        os.chmod(path, 0o755)
        return path

    def test_install_update_replaces_the_helper(self):
        path = self._helper_file("0.2.0")
        new = b'#!/usr/bin/python3\nVERSION = "0.2.1"  # set by the release build\nprint(1)\n'
        th.install_update(path, new, "0.2.1")
        with open(path, "rb") as f:
            self.assertEqual(f.read(), new)
        self.assertEqual(os.stat(path).st_mode & 0o777, 0o755)
        self.assertEqual(os.listdir(os.path.dirname(path)), ["twindesk-helper"])

    def test_install_update_refuses_what_is_not_that_helper(self):
        path = self._helper_file("0.2.0")
        for bad in (b"<html>rate limited</html>", b'VERSION = "0.2.2"\n', b'VERSION = "0.2.1"\n  bad indent(\n'):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    th.install_update(path, bad, "0.2.1")
                with open(path) as f:
                    self.assertIn('VERSION = "0.2.0"', f.read())
                self.assertEqual(os.listdir(os.path.dirname(path)), ["twindesk-helper"])

    def test_update_once(self):
        path = self._helper_file("0.2.0")
        asked = []
        new = b'VERSION = "0.2.1"  # set by the release build\n'

        def download(url):
            asked.append(url)
            return new

        got = th.update_once("0.2.0", path, lambda: "0.2.1", download)
        self.assertEqual(got, "0.2.1")
        self.assertEqual(asked, [th.RELEASES + "/download/helper-v0.2.1/twindesk-helper"])
        with open(path, "rb") as f:
            self.assertEqual(f.read(), new)

    def test_update_once_does_nothing_when_current_or_dev(self):
        path = self._helper_file("0.2.1")

        def download(url):
            raise AssertionError("downloaded")

        self.assertIsNone(th.update_once("0.2.1", path, lambda: "0.2.1", download))
        self.assertIsNone(th.update_once("0.2.1", path, lambda: None, download))

        def no_lookup():
            raise AssertionError("looked up")

        self.assertIsNone(th.update_once("dev", path, no_lookup, download))


    def _worker(self, update_once):
        class GLib:
            idle = []

            @classmethod
            def idle_add(cls, fn, *args):
                cls.idle.append((fn, args))

        h = object.__new__(th.Helper)
        h.GLib = GLib
        real = th.update_once
        th.update_once = update_once
        try:
            h._update_worker()
        finally:
            th.update_once = real
        return h, GLib.idle

    def test_update_worker_restarts_after_an_install(self):
        h, idle = self._worker(lambda *a: "0.2.1")
        self.assertEqual(idle, [(h._restart, (os.path.realpath(th.__file__),))])

    def test_update_worker_keeps_running_on_errors(self):
        def offline(*a):
            raise OSError("no network")

        self.assertEqual(self._worker(offline)[1], [])
        self.assertEqual(self._worker(lambda *a: None)[1], [])


class TrayMenu(unittest.TestCase):
    def test_status_text(self):
        self.assertEqual(th.status_text("Twindesk PC 1", [(0, 0, 1920, 1080)]),
                         "Connected: PC 1 · 1920×1080, 1 screen")
        self.assertEqual(th.status_text("Twindesk PC 2", [(0, 0, 1920, 1080), (1920, 0, 1280, 1024)]),
                         "Connected: PC 2 · 3200×1080, 2 screens")
        self.assertEqual(th.status_text(None, [(0, 0, 1920, 1080)]), "Looking for the switch…")

    def test_menu_items(self):
        items = th.menu_items("0.2.1", "Connected: PC 1 · 1920×1080, 1 screen", "left")
        ids = [i for i, _ in items]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertNotIn(0, ids)  # 0 is the menu itself
        by_id = dict(items)
        self.assertEqual(items[0][1], {"label": "Twindesk 0.2.1", "enabled": False})
        self.assertEqual(items[1][1], {"label": "Connected: PC 1 · 1920×1080, 1 screen", "enabled": False})
        self.assertEqual(by_id[th.MENU_SEND]["label"], "Send setup now")
        self.assertEqual(by_id[th.MENU_LEFT], {"label": "Other PC is on the left", "toggle-type": "radio",
                                               "toggle-state": 1})
        self.assertEqual(by_id[th.MENU_RIGHT]["toggle-state"], 0)
        self.assertEqual(by_id[th.MENU_QUIT]["label"], "Quit Twindesk")
        self.assertEqual(sum(1 for _, p in items if p.get("type") == "separator"), 2)
        none = dict(th.menu_items("0.2.1", "x", None))
        self.assertEqual((none[th.MENU_LEFT]["toggle-state"], none[th.MENU_RIGHT]["toggle-state"]), (0, 0))

    def test_signal_menu_lines(self):
        def labels(*lines):
            return [p.get("label") for _, p in th.menu_items("0.4.0", "Connected", None, signal_lines=lines)]
        self.assertEqual(labels("Mouse signal: good", "Keyboard signal: good")[1:4],
                         ["Connected", "Mouse signal: good", "Keyboard signal: good"])
        self.assertEqual(labels(None, "Keyboard signal: good")[1:4], ["Connected", "Keyboard signal: good", None])
        self.assertEqual(labels(None, None), labels())
        items = th.menu_items("0.4.0", "Connected", None, signal_lines=("a", "b"))
        self.assertEqual(len({i for i, _ in items}), len(items))
        self.assertTrue(all(p["enabled"] is False for _, p in items if p.get("label") in ("a", "b")))

    def test_menu_layout(self):
        items = th.menu_items("0.2.1", "x", "right")
        root = th.menu_layout(items)
        self.assertEqual(root[0], 0)
        self.assertEqual(root[1], {"children-display": "submenu"})
        self.assertEqual([c[0] for c in root[2]], [i for i, _ in items])
        self.assertTrue(all(c[2] == [] for c in root[2]))

    def test_menu_action(self):
        self.assertEqual(th.menu_action(th.MENU_SEND), "send")
        self.assertEqual(th.menu_action(th.MENU_LEFT), "left")
        self.assertEqual(th.menu_action(th.MENU_RIGHT), "right")
        self.assertEqual(th.menu_action(th.MENU_QUIT), "quit")
        self.assertIsNone(th.menu_action(1))  # the version line
        self.assertIsNone(th.menu_action(999))

    def test_side_setting(self):
        import tempfile
        d = tempfile.mkdtemp()
        self.addCleanup(__import__("shutil").rmtree, d)
        path = os.path.join(d, "twindesk", "helper.conf")
        self.assertIsNone(th.load_side(path))
        th.save_side(path, "right")
        self.assertEqual(th.load_side(path), "right")
        th.save_side(path, "left")
        self.assertEqual(th.load_side(path), "left")
        with open(path, "w") as f:
            f.write("other=up\n")
        self.assertIsNone(th.load_side(path))

    def test_smooth_menu_item(self):
        items = th.menu_items("1.0", "x", None, smooth_on=False)
        by_id, ids = dict(items), [i for i, _ in items]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(by_id[th.MENU_SMOOTH], {"label": "Smooth pointer", "toggle-type": "checkmark",
                                                 "toggle-state": 0})
        self.assertTrue(ids.index(th.MENU_RIGHT) < ids.index(th.MENU_SMOOTH) < ids.index(th.MENU_QUIT) - 1)
        self.assertEqual(dict(th.menu_items("1.0", "x", None))[th.MENU_SMOOTH]["toggle-state"], 1)
        self.assertEqual(th.menu_action(th.MENU_SMOOTH), "smooth")

    def test_clip_menu_items(self):
        items = th.menu_items("1.0", "x", None, clip_on=False, clip_line="Clipboard: off")
        ids = [i for i, _ in items]
        by_id = dict(items)
        self.assertEqual(by_id[th.MENU_CLIP], {"label": "Share clipboard", "toggle-type": "checkmark",
                                               "toggle-state": 0})
        self.assertEqual(by_id[th.MENU_CLIPLINE], {"label": "Clipboard: off", "enabled": False})
        quit_sep = ids.index(th.MENU_QUIT) - 1
        self.assertTrue(ids.index(th.MENU_RIGHT) < ids.index(th.MENU_CLIP) < quit_sep)
        self.assertTrue(ids.index(th.MENU_RIGHT) < ids.index(th.MENU_CLIPLINE) < quit_sep)
        self.assertEqual(dict(th.menu_items("1.0", "x", None))[th.MENU_CLIP]["toggle-state"], 1)
        self.assertEqual(th.menu_action(th.MENU_CLIP), "clip")
        self.assertIsNone(th.menu_action(th.MENU_CLIPLINE))

    def test_tray_icon(self):
        import xml.etree.ElementTree as ET
        root = ET.fromstring(th.TRAY_ICON_SVG)
        self.assertTrue(root.tag.endswith("svg"))
        self.assertIn("ColorScheme-Text", th.TRAY_ICON_SVG)  # KDE recolours it for light and dark panels


    def _menu_helper(self):
        import tempfile
        d = tempfile.mkdtemp()
        self.addCleanup(__import__("shutil").rmtree, d)

        class Recording:
            sent = []

            def write(self, path, line):
                self.sent.append(line)
                return True

        class Desk:
            def screens(self): return [(0, 0, 1920, 1080)]
            def speed(self): return 0.0
            def layout(self): return "us"

        class Tray:
            shown = []

            def update(self, version, status, side, clip_on=True, clip_line=None, smooth_on=True,
                       signal_lines=()):
                self.shown.append((version, status, side))
                self.smooth = smooth_on

        class Loop:
            quit_called = False

            def quit(self):
                Loop.quit_called = True

        h = object.__new__(th.Helper)
        h.switch, h.desktop, h.tray, h.loop = Recording(), Desk(), Tray(), Loop()
        h.side, h.conf = None, os.path.join(d, "twindesk", "helper.conf")
        h.smooth = True
        h.clip = th.ClipShare()
        h.signal = th.SignalWatch()
        h.target = ("/dev", "Twindesk PC 1", "/dev/char")
        h.last_sent = ["helper dev", "os linux", "speed 0", "screen 1920x1080", "layout us"]
        return h

    def test_picking_a_side_saves_and_sends(self):
        h = self._menu_helper()
        h._menu_action("left")
        self.assertEqual(th.load_side(h.conf), "left")
        self.assertEqual(h.switch.sent, ["helper dev", "os linux", "speed 0", "screen 1920x1080", "pointer rel",
                                         "other left", "layout us"])
        self.assertEqual(h.tray.shown[-1], ("dev", "Connected: PC 1 · 1920×1080, 1 screen", "left"))

    def test_send_now_sends_the_full_set_again(self):
        h = self._menu_helper()
        h._menu_action("send")
        self.assertEqual(h.switch.sent, h.last_sent)
        self.assertEqual(len(h.switch.sent), 6)

    def test_smooth_pointer_off_and_on_again(self):
        h = self._menu_helper()
        h.switch.sent = []
        th.save_side(h.conf, "left")
        h.side = "left"
        h._menu_action("smooth")
        self.assertEqual(h.switch.sent, ["helper dev", "os linux", "speed 0", "screen 1920x1080", "pointer abs",
                                         "other left", "layout us"])
        self.assertEqual(h.last_sent, h.switch.sent)
        self.assertFalse(h.tray.smooth)
        self.assertEqual(th.load_conf(h.conf), {"other": "left", "smooth_pointer": "off"})
        self.assertFalse(th.load_smooth(h.conf))
        h.switch.sent = []
        h._menu_action("smooth")
        self.assertIn("pointer rel", h.switch.sent)
        self.assertTrue(h.tray.smooth)
        self.assertTrue(th.load_smooth(h.conf))

    def test_smooth_pointer_is_saved_while_the_switch_is_away(self):
        h = self._menu_helper()
        h.switch.sent = []
        h.target = None
        h.desktop.screens = lambda: []
        h._menu_action("smooth")
        self.assertEqual(h.switch.sent, [])
        self.assertFalse(th.load_smooth(h.conf))
        self.assertFalse(h.tray.smooth)

    def test_smooth_pointer_is_on_until_turned_off(self):
        self.assertTrue(th.load_smooth("/nonexistent/helper.conf"))

    def test_quit_stops_the_loop(self):
        h = self._menu_helper()
        h._menu_action("quit")
        self.assertTrue(h.loop.quit_called)


class ClipShareTests(unittest.TestCase):
    def test_copy_sends_packets_and_says_so(self):
        s = th.ClipShare()
        s.on_connect(64)
        pk = s.on_copy("hello\r\nworld")
        self.assertEqual(pk, th.clip_packets(b"hello\nworld", 64, 1))
        self.assertEqual(s.status(), "Clipboard: shared 11 B to the other PC")

    def test_nothing_sent_when_not_connected_off_empty_or_dupe(self):
        s = th.ClipShare()
        self.assertEqual(s.on_copy("a"), [])  # not connected, and not queued
        s.on_connect(64)
        self.assertEqual(s.on_copy(""), [])
        self.assertNotEqual(s.on_copy("a"), [])
        self.assertEqual(s.on_copy("a"), [])  # same as the last text that crossed
        s.set_enabled(False)
        self.assertEqual(s.on_copy("b"), [])
        self.assertEqual(s.status(), "Clipboard: off")

    def test_status_before_any_text_and_without_the_characteristic(self):
        s = th.ClipShare()
        s.on_connect(64)
        self.assertEqual(s.status(), "Clipboard: on")
        s.available = False
        self.assertEqual(s.status(), "Clipboard: needs a switch update")
        self.assertEqual(s.on_copy("a"), [])

    def test_too_big(self):
        s = th.ClipShare()
        s.on_connect(64)
        self.assertEqual(s.on_copy("x" * 16385), [])
        self.assertEqual(s.status(), "Clipboard: last copy too big to share (16 KB)")

    def test_received_text_is_set_once_and_not_sent_back(self):
        s = th.ClipShare()
        s.on_connect(64)
        text = "\u0645\u0631\u062d\u0628\u0627 \U0001f44b"
        got = [s.on_packet(p) for p in th.clip_packets(text.encode(), 64, 7)]
        self.assertEqual(got[-1], text)
        self.assertTrue(all(g is None for g in got[:-1]))
        self.assertEqual(s.status(), "Clipboard: got 15 B from the other PC")
        self.assertEqual(s.on_copy(text), [])

    def test_own_set_is_not_sent_back(self):  # Linux reports each change twice, its own set too
        s = th.ClipShare()
        s.on_connect(64)
        for p in th.clip_packets(b"B", 64, 3):
            s.on_packet(p)
        self.assertEqual(s.on_copy("B"), [])
        self.assertEqual(s.on_copy("B"), [])

    def test_copy_a_receive_b_copy_a_again_sends_a(self):
        s = th.ClipShare()
        s.on_connect(64)
        s.on_copy("A")
        for p in th.clip_packets(b"B", 64, 3):
            s.on_packet(p)
        self.assertNotEqual(s.on_copy("A"), [])

    def test_off_ignores_received_text(self):
        s = th.ClipShare()
        s.on_connect(64)
        s.set_enabled(False)
        self.assertIsNone([s.on_packet(p) for p in th.clip_packets(b"B", 64, 3)][-1])

    def test_reconnect_drops_half_text(self):
        s = th.ClipShare()
        s.on_connect(64)
        pk = th.clip_packets(b"x" * 200, 64, 4)
        for p in pk[:2]:
            s.on_packet(p)
        s.on_disconnect()
        s.on_connect(64)
        self.assertIsNone([s.on_packet(p) for p in pk[2:]][-1])

    def test_ids_count_up_per_text(self):
        s = th.ClipShare()
        s.on_connect(23)
        self.assertEqual(s.on_copy("a")[0][1], 1)
        self.assertEqual(s.on_copy("b")[0][1], 2)

    def test_size_text(self):
        self.assertEqual([th.size_text(n) for n in (512, 1229, 43008)], ["512 B", "1.2 KB", "42 KB"])

    def test_conf_keeps_both_keys(self):
        import tempfile
        d = tempfile.mkdtemp()
        self.addCleanup(__import__("shutil").rmtree, d)
        path = os.path.join(d, "twindesk", "helper.conf")
        self.assertEqual(th.load_conf(path), {})
        th.save_side(path, "left")
        conf = th.load_conf(path)
        conf["clipboard"] = "off"
        th.save_conf(path, conf)
        th.save_side(path, "right")
        self.assertEqual(th.load_conf(path), {"other": "right", "clipboard": "off"})
        self.assertEqual(th.load_side(path), "right")


class ClipRuntime(unittest.TestCase):
    def test_agent_lines_round_trip(self):
        for t in ("a", "\u0645\u0631\u062d\u0628\u0627 \U0001f44b\nb", "x" * 16384):
            line = th.agent_line("copy", t)
            self.assertNotIn("\n", line)
            self.assertEqual(th.parse_agent_line(line), ("copy", t))
        self.assertEqual(th.parse_agent_line(th.agent_line("set", "z")), ("set", "z"))
        self.assertEqual(th.parse_agent_line("secret"), ("secret", None))
        self.assertEqual(th.parse_agent_line("ready\n"), ("ready", None))
        self.assertEqual(th.parse_agent_line("copy !!"), (None, None))
        self.assertEqual(th.parse_agent_line("bogus"), (None, None))

    def test_is_secret(self):
        self.assertTrue(th.is_secret(["UTF8_STRING", "x-kde-passwordManagerHint"], b"secret"))
        self.assertFalse(th.is_secret(["UTF8_STRING", "x-kde-passwordManagerHint"], b"no"))
        self.assertFalse(th.is_secret(["UTF8_STRING"], None))

    def test_child_reports_every_copy_and_share_drops_the_double_event(self):
        # the child reports the same text each time; GTK's double report is dropped by ClipShare
        self.assertEqual(th.agent_copy_line([], None, "a"), th.agent_copy_line([], None, "a"))
        self.assertEqual(th.agent_copy_line([], None, "a"), th.agent_line("copy", "a"))
        self.assertEqual(th.agent_copy_line(["x-kde-passwordManagerHint"], b"secret", "pw"), "secret")
        self.assertIsNone(th.agent_copy_line([], None, ""))
        s = th.ClipShare()
        s.on_connect(64)
        self.assertTrue(s.on_copy("a"))
        self.assertEqual(s.on_copy("a"), [])  # the second report of the same change

    def test_a_copy_made_while_unshared_is_shared_when_copied_again(self):
        s = th.ClipShare()
        self.assertEqual(s.on_copy("x"), [])  # not connected
        s.on_connect(64)
        self.assertTrue(s.on_copy("x"))
        s.set_enabled(False)
        self.assertEqual(s.on_copy("y"), [])
        s.set_enabled(True)
        self.assertTrue(s.on_copy("y"))

    def _helper(self):
        import tempfile
        d = tempfile.mkdtemp()
        self.addCleanup(__import__("shutil").rmtree, d)

        class Sw:
            writes = []

            def clip_write(self, path, pkt):
                self.writes.append((path, pkt))

        class Agent:
            lines = []

            def send_line(self, line):
                self.lines.append(line)

        class GLib:
            timers = []

            class IOCondition:
                IN, HUP = 1, 16

            class Error(Exception):
                message = "refused"

            @classmethod
            def timeout_add(cls, ms, fn):
                cls.timers.append((ms, fn))
                return len(cls.timers)

            @staticmethod
            def source_remove(i):
                pass

        class Tray:
            shown = []

            def update(self, version, status, side, clip_on=True, clip_line=None):
                self.shown.append((clip_on, clip_line))

        h = object.__new__(th.Helper)
        h.switch, h.agent, h.GLib, h.tray = Sw(), Agent(), GLib, Tray()
        h.desktop = None
        h.side, h.conf, h.target = None, os.path.join(d, "twindesk", "helper.conf"), None
        h.clip = th.ClipShare()
        h.signal, h._signal_dev, h._signal_at = th.SignalWatch(), None, 0
        h.clip.on_connect(64)
        h._clip_char, h._clip_queue, h._pace = "/dev/clip", [], 0
        h._update_tray = lambda: h.tray.update("dev", "x", None, h.clip.enabled, h.clip.status())
        return h

    def test_helper_sends_a_copy_paced_and_sets_a_received_text(self):
        h = self._helper()
        text = "y" * 200
        h._agent_line(th.agent_line("copy", text))
        want = th.clip_packets(text.encode(), 64, 1)
        self.assertEqual(h.switch.writes, [])  # nothing until the pacing timer runs
        self.assertEqual(len(h.GLib.timers), 1)
        ms, tick = h.GLib.timers[0]
        self.assertEqual(ms, 15)
        while tick():
            pass
        self.assertEqual([p for _, p in h.switch.writes], want)
        self.assertEqual(h._pace, 0)
        for p in th.clip_packets("got it".encode(), 64, 9):
            h._clip_notified(p)
        self.assertEqual(h.agent.lines, [th.agent_line("set", "got it")])
        self.assertEqual(h.tray.shown[-1], (True, "Clipboard: got 6 B from the other PC"))

    def test_a_new_copy_replaces_what_is_still_queued(self):
        h = self._helper()
        h._agent_line(th.agent_line("copy", "a" * 300))
        h._agent_line(th.agent_line("copy", "b"))
        _, tick = h.GLib.timers[0]
        while tick():
            pass
        self.assertEqual([p for _, p in h.switch.writes], th.clip_packets(b"b", 64, 2))
        self.assertEqual(len(h.GLib.timers), 1)  # one pacing timer

    def test_child_gone_or_bluetooth_refused_say_so(self):
        h = self._helper()
        h.agent = None
        h._agent_tries = 5  # no restart
        h._agent_exited()
        self.assertEqual(h.clip.status(), "Clipboard: not available on this desktop")
        self.assertEqual(h.tray.shown[-1], (True, "Clipboard: not available on this desktop"))
        h._agent_line("ready")
        self.assertEqual(h.clip.status(), "Clipboard: on")
        s = th.ClipShare()
        s.link_problem = "Clipboard: Bluetooth refused, see the log"
        self.assertEqual(s.status(), "Clipboard: Bluetooth refused, see the log")
        s.on_connect(64)
        self.assertEqual(s.status(), "Clipboard: on")
        s.set_enabled(False)
        s.desktop_problem = "Clipboard: not available on this desktop"
        self.assertEqual(s.status(), "Clipboard: off")

    def _clip_bus(self, h, chars):
        """h's switch finds the clipboard characteristic as chars says, one answer per look."""
        logs, t = [], [100.0]
        r, w = os.pipe()
        self.addCleanup(lambda: [os.close(f) for f in (r, w) if self._open(f)])
        h.switch.find_clip = lambda dev: chars.pop(0)
        h.switch.clip_acquire = lambda c: (r, 64)
        h.switch.find = lambda: h.target
        h._clip_fd, h._clip_watch, h._clip_dev, h._clip_char = None, 0, None, None
        h._clip_retry_at, h._clip_missing_logged = 0, None
        h.rejoin = th.Rejoin()
        h._now = lambda: t[0]
        h.last_sent = ["x"]
        h.lines = lambda: ["x"]
        h.target = ("/dev/sw", "Twindesk", "/dev/setup")
        old_log, old_watch = th.log, th.fd_watch
        th.log, th.fd_watch = logs.append, lambda fd, cb: 7
        self.addCleanup(setattr, th, "log", old_log)
        self.addCleanup(setattr, th, "fd_watch", old_watch)
        return logs, t, r, w

    @staticmethod
    def _open(fd):
        try:
            os.fstat(fd)
            return True
        except OSError:
            return False

    def test_clip_is_looked_for_again_while_the_switch_stays_connected(self):
        h = self._helper()
        logs, t, r, w = self._clip_bus(h, [None, None, "/dev/clip"])
        h.check()  # first connect after an update: BlueZ still has the old table
        self.assertFalse(h.clip.available)
        t[0] += 5
        h.every_check()  # still missing: logged once only
        self.assertEqual(sum("no shared clipboard" in m for m in logs), 1)
        t[0] += 5
        h.every_check()  # the Service Changed added it
        self.assertEqual(h._clip_fd, r)
        self.assertTrue(h.clip.available and h.clip.connected)

    def test_clip_notifications_come_back_after_a_hangup(self):
        h = self._helper()
        logs, t, r, w = self._clip_bus(h, ["/dev/clip", "/dev/clip"])
        h.check()
        self.assertEqual(h._clip_fd, r)
        h._clip_readable(r, h.GLib.IOCondition.HUP)  # BlueZ dropped the notify, the link stays
        self.assertIsNone(h._clip_fd)
        r2, w2 = os.pipe()
        self.addCleanup(lambda: [os.close(f) for f in (r2, w2) if self._open(f)])
        h.switch.clip_acquire = lambda c: (r2, 64)
        t[0] += 5
        h.every_check()
        self.assertEqual(h._clip_fd, r2)
        self.assertTrue(h.clip.connected)

    def test_clip_menu_toggle_saves_and_stops_sharing(self):
        h = self._helper()
        h._menu_action("clip")
        self.assertFalse(h.clip.enabled)
        self.assertEqual(th.load_conf(h.conf).get("clipboard"), "off")
        self.assertEqual(h.tray.shown[-1], (False, "Clipboard: off"))
        h._agent_line(th.agent_line("copy", "z"))
        self.assertEqual(h.GLib.timers, [])
        h._menu_action("clip")
        self.assertEqual(th.load_conf(h.conf).get("clipboard"), "on")


SW = "/org/bluez/hci0/dev_X"


class RejoinTests(unittest.TestCase):
    """When the helper asks Bluetooth to connect a dropped switch again (BlueZ gives up on its own
    after some disconnect reasons)."""

    def test_waits_a_little_then_tries_again_less_and_less_often(self):
        r = th.Rejoin()
        self.assertIsNone(r.due(0))
        r.dropped(SW, "org.bluez.Reason.Unknown", 100)
        self.assertIsNone(r.due(102))  # BlueZ's own reconnect takes about 1 s
        self.assertEqual(r.due(103), SW)
        tries, t = [], 103
        while len(tries) < 6:
            if r.due(t):
                tries.append(t)
                r.started(t)
                r.finished()
            t += 1
        self.assertEqual([b - a for a, b in zip(tries, tries[1:])], [15, 30, 60, 60, 60])

    def test_one_attempt_at_a_time(self):
        r = th.Rejoin()
        r.dropped(SW, "org.bluez.Reason.Timeout", 0)
        r.started(5)
        self.assertIsNone(r.due(500))
        r.finished()
        self.assertEqual(r.due(500), SW)

    def test_left_alone_when_this_pc_disconnected_it(self):
        r = th.Rejoin()
        r.dropped(SW, "org.bluez.Reason.Local", 0)
        self.assertIsNone(r.due(1000))
        r.dropped(SW, "org.bluez.Reason.Timeout", 0)
        r.dropped(SW, "org.bluez.Reason.Local", 10)  # came back, then disconnected by hand
        self.assertIsNone(r.due(1000))

    def test_every_other_reason_is_a_drop(self):
        for reason in ("Unknown", "Timeout", "Remote", "Authentication", "Suspend"):
            r = th.Rejoin()
            r.dropped(SW, "org.bluez.Reason." + reason, 0)
            self.assertEqual(r.due(3), SW, reason)

    def test_our_own_failed_attempt_is_not_the_user(self):
        r = th.Rejoin()
        r.dropped(SW, "org.bluez.Reason.Unknown", 0)
        r.started(3)
        r.dropped(SW, "org.bluez.Reason.Local", 5)  # BlueZ gave our attempt up
        r.finished()
        self.assertEqual(r.due(18), SW)

    def test_a_drop_during_the_retries_keeps_their_pace(self):
        r = th.Rejoin()
        r.dropped(SW, "org.bluez.Reason.Unknown", 0)
        r.started(3)
        r.dropped(SW, "org.bluez.Reason.Authentication", 4)  # connected for a moment, refused
        r.finished()
        self.assertIsNone(r.due(17))
        self.assertEqual(r.due(18), SW)

    def test_back_again_ends_it(self):
        r = th.Rejoin()
        r.dropped(SW, "org.bluez.Reason.Timeout", 0)
        r.back()
        self.assertIsNone(r.due(1000))


class RejoinRuntime(unittest.TestCase):
    def _helper(self, state):
        class Sw:
            calls = []

            def find(self):
                return None

            def is_switch(self, path):
                return path == SW

            def may_rejoin(self, path):
                return state[0]

            def connect(self, path, done):
                self.calls.append(path)
                self.done = done

        h = object.__new__(th.Helper)
        h.switch, h.rejoin, h.target = Sw(), th.Rejoin(), None
        Sw.calls = []
        t, logs = [0.0], []
        h._now = lambda: t[0]
        h.check = lambda: True
        old = th.log
        th.log = logs.append
        self.addCleanup(setattr, th, "log", old)
        return h, t, logs

    def test_connects_a_dropped_switch_and_says_why(self):
        h, t, logs = self._helper([True])
        h._dropped(SW, "org.bluez.Reason.Unknown")
        self.assertIn("Unknown", logs[-1])
        h.every_check()
        self.assertEqual(h.switch.calls, [])
        t[0] = 5
        h.every_check()
        self.assertEqual(h.switch.calls, [SW])
        t[0] = 60
        h.every_check()  # the first attempt still runs
        self.assertEqual(h.switch.calls, [SW])
        h.switch.done("Host is down")
        self.assertIn("Host is down", logs[-1])
        h.every_check()
        self.assertEqual(h.switch.calls, [SW, SW])
        h.switch.done(None)

    def test_other_devices_and_a_forgotten_switch_are_left_alone(self):
        state = [True]
        h, t, logs = self._helper(state)
        h._dropped("/org/bluez/hci0/dev_HEADSET", "org.bluez.Reason.Timeout")
        self.assertEqual(logs, [])
        h._dropped(SW, "org.bluez.Reason.Timeout")
        state[0] = False  # forgotten, connected by itself, or Bluetooth off
        t[0] = 5
        h.every_check()
        self.assertEqual(h.switch.calls, [])
        state[0] = True  # Bluetooth on again
        h.every_check()
        self.assertEqual(h.switch.calls, [SW])

    def test_a_switch_found_again_ends_the_retries(self):
        h, t, logs = self._helper([True])
        h._dropped(SW, "org.bluez.Reason.Timeout")
        h.target, h._clip_fd = (SW, "Twindesk PC 1", SW + "/c"), 3
        h.every_check()
        h.target = None
        t[0] = 100
        h.every_check()
        self.assertEqual(h.switch.calls, [])


class SwitchDevice(unittest.TestCase):
    def test_which_device_may_be_connected_again(self):
        good = {"Paired": True, "Connected": False, "Name": "Twindesk PC 1", "UUIDs": [th.SETUP_SERVICE.upper()],
                "Adapter": "/org/bluez/hci0"}
        on = {"/org/bluez/hci0": {"org.bluez.Adapter1": {"Powered": True}}}

        def objs(**change):
            return dict(on, **{SW: {"org.bluez.Device1": dict(good, **change)}})
        self.assertTrue(th.may_rejoin(objs(), SW))
        self.assertFalse(th.may_rejoin(objs(Paired=False), SW))
        self.assertFalse(th.may_rejoin(objs(Connected=True), SW))
        self.assertFalse(th.may_rejoin(objs(Blocked=True), SW))
        self.assertFalse(th.may_rejoin(objs(UUIDs=[]), SW))
        self.assertFalse(th.may_rejoin(objs(Name="Twindesk setup"), SW))
        self.assertFalse(th.may_rejoin(on, SW))
        self.assertTrue(th.is_switch(objs(Connected=True).get(SW)))
        self.assertFalse(th.is_switch(objs(UUIDs=[]).get(SW)))
        self.assertFalse(th.is_switch(None))
        off = objs()
        off["/org/bluez/hci0"] = {"org.bluez.Adapter1": {"Powered": False}}
        self.assertFalse(th.may_rejoin(off, SW))


if __name__ == "__main__":
    unittest.main()
