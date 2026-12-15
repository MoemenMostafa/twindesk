#!/usr/bin/env python3
"""Render the helper icons from the SVGs here into the PNGs the builds use (run after editing an SVG):
  python3 helper/icon/render.py
Needs PyGObject with librsvg (on a Linux desktop: python3-gi, gir1.2-rsvg-2.0)."""
import os
import re

import gi

gi.require_version("Rsvg", "2.0")
from gi.repository import Rsvg  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
MAC = os.path.join(HERE, "..", "mac", "Resources")


def render(svg, out, w, h):
    """The SVG at w x h pixels: its viewBox is kept, its width and height set to the size wanted."""
    with open(os.path.join(HERE, svg), encoding="utf-8") as f:
        text = f.read()
    text = re.sub(r'<svg([^>]*?) width="[^"]*" height="[^"]*"', r'<svg\1 width="%d" height="%d"' % (w, h), text, count=1)
    pixbuf = Rsvg.Handle.new_from_data(text.encode()).get_pixbuf()
    pixbuf.savev(out, "png", [], [])
    print("wrote %s (%dx%d)" % (os.path.relpath(out), pixbuf.get_width(), pixbuf.get_height()))


render("menubar.svg", os.path.join(MAC, "menubar.png"), 22, 18)          # 1x: macOS points
render("menubar.svg", os.path.join(MAC, "menubar@2x.png"), 44, 36)       # Retina
render("twindesk.svg", os.path.join(MAC, "icon-1024.png"), 1024, 1024)   # build.sh makes the .icns from it
