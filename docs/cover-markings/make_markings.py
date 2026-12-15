"""Cover markings for the Twindesk shell: printable icons as filled outlines in mm.

Run:  uv run --with shapely python docs/cover-markings/make_markings.py
Writes one SVG per icon, cover-layout.svg (whole top face, 1:1) and markings.json (for the 3D view).
The rev D DIY kit cover (87 x 45 mm top, positions from docs/revd-diy/board.json) goes to revd-diy/*.svg,
cover-layout-revd-diy.svg and the "revd_diy" entry of markings.json; build_shell_revd_diy.mjs cuts it.

Coordinates are the cover seen from above: x to the right, y towards the back (USB-C side),
origin at the centre of the top face. The top face is 101 x 63 mm.
Every stroke is at least 0.8 mm and every gap of plastic between two recesses at least 0.75 mm,
so a 0.4 mm nozzle lays at least two lines each way.
"""
import json, math, os
import shapely
from shapely.geometry import LineString, Polygon, Point, box
from shapely.ops import unary_union
from shapely import affinity

HERE = os.path.dirname(os.path.abspath(__file__))
OW, OD, RC = 101, 63, 4
DEPTH = 0.6          # recess depth into the 2.0 mm top

def stroke(pts, w):
    return LineString(pts).buffer(w / 2, cap_style=1, join_style=1, quad_segs=12)

def arc(cx, cy, rx, ry, a0, a1, n=48):
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]

def letter(ch, h, w):
    """Stroke letter, baseline at y=0, left at x=0. Returns (geometry, advance width)."""
    W = h * 0.72
    if ch == 'A':
        g = unary_union([stroke([(0, 0), (W / 2, h), (W, 0)], w), stroke([(W * .22, h * .34), (W * .78, h * .34)], w)])
    elif ch == 'B':
        r1, r2 = h / 4, h / 4
        top = [(0, h), (W * .5, h)] + arc(W * .5, h * .75, r1 * .9, r1, 90, -90) + [(0, h / 2)]
        bot = [(0, h / 2), (W * .55, h / 2)] + arc(W * .55, h * .25, r2 * .95, r2, 90, -90) + [(0, 0)]
        g = unary_union([stroke([(0, 0), (0, h)], w), stroke(top, w), stroke(bot, w)])
    elif ch == 'E':
        g = unary_union([stroke([(W, h), (0, h), (0, 0), (W, 0)], w), stroke([(0, h / 2), (W * .82, h / 2)], w)])
    elif ch == 'D':
        g = stroke([(0, h), (W * .38, h)] + arc(W * .38, h / 2, W * .62, h / 2, 90, -90) + [(0, 0), (0, h)], w)
    elif ch == 'G':
        g = stroke(arc(W / 2, h / 2, W / 2, h / 2, 42, 360) + [(W * .56, h / 2)], w)
    elif ch == 'K':
        g = unary_union([stroke([(0, 0), (0, h)], w), stroke([(W, h), (0, h * .4)], w), stroke([(W * .36, h * .62), (W, 0)], w)])
    elif ch == 'T':
        g = unary_union([stroke([(0, h), (W, h)], w), stroke([(W / 2, h), (W / 2, 0)], w)])
    elif ch == 'I':
        W = h * .2                         # a lone stem: 0.5 mm side bearings each side so it doesn't merge with N's stem
        g = stroke([(W / 2, 0), (W / 2, h)], w)
    elif ch == 'N':
        g = stroke([(0, 0), (0, h), (W, 0), (W, h)], w)
    elif ch == 'S':
        # two stacked half-ellipse bowls, point-symmetric about the centre (same bowl height as B)
        g = stroke(arc(W / 2, h * .75, W / 2, h / 4, 28, 270) + arc(W / 2, h * .25, W / 2, h / 4, 90, -152)[1:], w)
    elif ch == 'W':
        W = h * 1.0                        # four diagonals; middle apex at 0.72 h
        g = stroke([(0, h), (W * .25, 0), (W / 2, h * .72), (W * .75, 0), (W, h)], w)
    elif ch == '1':
        W = h * .5
        g = unary_union([stroke([(W * .1, h * .78), (W * .62, h), (W * .62, 0)], w)])
    elif ch == '2':
        g = stroke(arc(W / 2, h * .72, W / 2, h * .28, 165, -30) + [(0, 0), (W, 0)], w)
    elif ch == 'M':
        W = h * .9
        g = stroke([(0, 0), (0, h), (W / 2, h * .32), (W, h), (W, 0)], w)
    else:
        raise ValueError(ch)
    return g, W

def word(text, h, w, space):
    parts, x = [], 0.0
    for ch in text:
        if ch == ' ':
            x += h * .55
            continue
        g, W = letter(ch, h, w)
        parts.append(affinity.translate(g, x, 0))
        x += W + space
    return unary_union(parts)

def centred(g, cx, cy):
    b = g.bounds
    return affinity.translate(g, cx - (b[0] + b[2]) / 2, cy - (b[1] + b[3]) / 2)

def icon_bolt():
    """Solid lightning bolt, about 5.4 x 9.9 mm. The narrowest part of the body is 2.2 mm wide."""
    pts = [(0.6, 4.5), (-2.4, -0.3), (-0.2, -0.3), (-1.0, -4.5), (2.4, 0.6), (0.2, 0.6), (1.6, 4.5)]
    g = affinity.scale(Polygon(pts), 1.1, 1.1, origin=(0, 0))
    assert g.is_valid
    return g

def icon_monitor(ch, sw=12.0, sh=8.5, lh=4.6):
    w = 0.9                                # sw, sh: screen outline, outer size
    scr = box(-sw / 2, 0, sw / 2, sh).difference(box(-sw / 2 + w, w, sw / 2 - w, sh - w))
    neck = box(-0.8, -1.8, 0.8, 0)
    foot = stroke([(-2.6, -2.3), (2.6, -2.3)], w)
    lg, lw = letter(ch, lh, 0.9)
    lg = centred(lg, 0, sh / 2)
    return unary_union([scr, neck, foot, lg])

def icon_keyboard():
    w, kw, kh = 0.8, 15.0, 8.0
    outer = Polygon(box(-kw / 2, -kh / 2, kw / 2, kh / 2).exterior).buffer(0)
    body = box(-kw / 2 + 1, -kh / 2 + 1, kw / 2 - 1, kh / 2 - 1).buffer(1, quad_segs=8)
    ring = body.difference(body.buffer(-w, quad_segs=8))
    key, gap = 1.1, 0.8
    p = key + gap
    keys = []
    for row, n in ((1, 6), (0, 6)):
        y = -kh / 2 + w + 0.75 + (row + 1) * p + key / 2
        for i in range(n):
            x = (i - (n - 1) / 2) * p
            keys.append(box(x - key / 2, y - key / 2, x + key / 2, y + key / 2))
    ys = -kh / 2 + w + 0.75 + key / 2
    keys.append(box(-3.0, ys - key / 2, 3.0, ys + key / 2))
    return unary_union([ring] + keys)

def icon_mouse():
    w, mw, mh = 0.9, 7.6, 11.0
    body = box(-mw / 2 + mw / 2, -mh / 2 + mw / 2, mw / 2 - mw / 2, mh / 2 - mw / 2).buffer(mw / 2, quad_segs=24)
    ring = body.difference(body.buffer(-w, quad_segs=24))
    split_y = mh / 2 - 4.6
    lines = unary_union([stroke([(0, mh / 2 - w / 2), (0, split_y)], w), stroke([(-mw / 2 + w / 2, split_y), (mw / 2 - w / 2, split_y)], w)])
    return unary_union([ring, lines.intersection(body)])

def icon_swap():
    """Two opposed half-arrows (switch), 7.0 x 3.9 mm: top one points right, bottom one left."""
    w, L, hd = 0.8, 7.0, 1.6
    top = stroke([(-L / 2, 0.95), (L / 2, 0.95), (L / 2 - hd, 0.95 + hd)], w)
    bot = stroke([(L / 2, -0.95), (-L / 2, -0.95), (-L / 2 + hd, -0.95 - hd)], w)
    return unary_union([top, bot])

def icon_letter(ch):
    g, _ = letter(ch, 3.2, 0.8)
    return g

# placement on the top face (centre of each icon), cover seen from above
# back row sits over the USB-C ports, front row over the USB-A ports, A/B beside the two LED windows
ICONS = [
    ('power',    'Power in (USB-C J1), bolt',  icon_bolt(),         (-23.55, 23.0)),
    ('pc-a',     'PC A (USB-C J2)',            icon_monitor('A'),    (-5.55, 23.0)),
    ('pc-b',     'PC B (USB-C J3)',            icon_monitor('B'),    (33.45, 23.0)),
    ('keyboard', 'Keyboard (USB-A 1)',         icon_keyboard(),      (-5.5, -23.5)),
    ('mouse',    'Mouse (USB-A 2)',            icon_mouse(),         (9.5, -23.5)),
    ('name',     'TWINDESK name',              word('TWINDESK', 5.0, 0.9, 1.4), (25.0, -10.0)),
    ('led-a',    'A beside the PC A LED',      icon_letter('A'),     (-27.4, -26.6)),
    ('led-b',    'B beside the PC B LED',      icon_letter('B'),     (-15.5, -26.6)),
]

# features already cut through the top: icons must keep 1 mm clear of them
CUTS = unary_union([
    box(-27.8, -23.3, -18.2, -13.7),                         # button tab + slot
    Point(-23.5, -26).buffer(1.5), Point(-19.5, -26).buffer(1.5), Point(-23, -11).buffer(1.5),
    Point(7, 2).buffer(.75), Point(7, 9).buffer(.75), Point(43.6, 2).buffer(.75), Point(43.6, 9).buffer(.75),
    box(-21.75, 6.5, -15.75, 14.5),                          # vent slots
])
FACE = box(-OW / 2 + RC, -OD / 2, OW / 2 - RC, OD / 2).union(box(-OW / 2, -OD / 2 + RC, OW / 2, OD / 2 - RC)).buffer(-0.8 - 1.0)

def path_d(g, flip=True):
    polys = [g] if g.geom_type == 'Polygon' else list(g.geoms)
    out = []
    for p in polys:
        for ring in [p.exterior] + list(p.interiors):
            c = list(ring.coords)
            out.append('M' + ' L'.join(f'{x:.3f} {(-y if flip else y):.3f}' for x, y in c) + 'Z')
    return ' '.join(out)

def svg_icon(name, g):
    b = g.bounds
    pad = 0.5
    g2 = affinity.translate(g, -b[0] + pad, -b[3] - pad)     # top-left at (pad, pad) after flipping y
    W, H = b[2] - b[0] + 2 * pad, b[3] - b[1] + 2 * pad
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{W:.2f}mm" height="{H:.2f}mm" viewBox="0 0 {W:.3f} {H:.3f}">'
            f'<title>{name}</title><path fill="#000" fill-rule="evenodd" d="{path_d(g2)}"/></svg>\n')

def export(icons, face, cuts, ow, od, folder, layout, title, rc=RC):
    """Check one cover's marks, write their SVGs and the whole-face layout; return (report, js) for markings.json."""
    os.makedirs(os.path.join(HERE, folder), exist_ok=True)
    report, js = [], []
    for key, label, g, (cx, cy) in icons:
        g = centred(g, cx, cy)
        assert face.contains(g), key
        assert g.distance(cuts) >= 1.0, (key, g.distance(cuts))
        b = g.bounds
        report.append((key, label, cx, cy, b[2] - b[0], b[3] - b[1]))
        open(os.path.join(HERE, folder, f'{key}.svg'), 'w').write(svg_icon(label, g))
        # ready-made geometry for the 3D view: a tile around the mark, the solid part of that tile (including
        # any plastic left inside the mark) and the mark's floor, as triangles, plus its outline edges for the walls
        tile = box(b[0] - .3, b[1] - .3, b[2] + .3, b[3] + .3)
        g = g.simplify(0.03)                 # lighter mesh for the page; the SVGs keep full detail
        tris = lambda geom: [round(v, 2) for t in shapely.constrained_delaunay_triangles(geom).geoms for x, y in list(t.exterior.coords)[:3] for v in (x, y)]
        polys = [g] if g.geom_type == 'Polygon' else list(g.geoms)
        walls = []
        for q in polys:
            for ring in [q.exterior] + list(q.interiors):
                c = list(ring.coords)
                walls += [round(v, 2) for i in range(len(c) - 1) for v in (c[i][0], c[i][1], c[i + 1][0], c[i + 1][1])]
        js.append({'key': key, 'tile': [round(v, 3) for v in tile.bounds], 'top': tris(tile.difference(g)), 'floor': tris(g), 'walls': walls})
    # icons never overlap each other
    allg = [centred(g, cx, cy) for _, _, g, (cx, cy) in icons]
    for i in range(len(allg)):
        for j in range(i + 1, len(allg)):
            assert allg[i].distance(allg[j]) > 1.0, (icons[i][0], icons[j][0], allg[i].distance(allg[j]), allg[i].bounds, allg[j].bounds)

    # whole-face layout, 1:1, seen from above (back edge at the top)
    outline = box(-ow / 2 + rc, -od / 2 + rc, ow / 2 - rc, od / 2 - rc).buffer(rc, quad_segs=16)
    lay = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{ow}mm" height="{od}mm" viewBox="{-ow/2} {-od/2} {ow} {od}">',
           f'<title>{title}</title>',
           f'<path fill="none" stroke="#999" stroke-width=".2" d="{path_d(outline)}"/>',
           f'<path fill="none" stroke="#999" stroke-width=".2" d="{path_d(cuts)}"/>',
           f'<path fill="#000" fill-rule="evenodd" d="{path_d(unary_union(allg))}"/>', '</svg>']
    open(os.path.join(HERE, layout), 'w').write('\n'.join(lay) + '\n')
    return report, js

report, js = export(ICONS, FACE, CUTS, OW, OD, '', 'cover-layout.svg',
                    'Twindesk cover (rev A-C), top face markings, seen from above (back / USB-C edge at the top), 1:1 mm')

# ---------------- rev D DIY kit cover (hardware/shell/build_shell_revd_diy.mjs) ----------------
# Top face 87 x 45 mm (the 82 x 40 carrier + 0.3 mm gap + 2.2 mm wall each side), 3 mm corners
# (the carrier has square corners, so the cavity corner radius must stay under 1 mm).
# Positions come from docs/revd-diy/board.json (board origin bottom-left; face origin at its centre).
BJ = json.load(open(os.path.join(HERE, '..', 'revd-diy', 'board.json')))
D_OW, D_OD, D_RC = BJ['w'] + 5, BJ['d'] + 5, 3
fx = lambda x: x - BJ['w'] / 2
fy = lambda y: y - BJ['d'] / 2
(l1x, l1y, _), (l2x, l2y, _) = BJ['leds']
bx, by = fx(BJ['button']['x']), fy(BJ['button']['y'])
D_HOLE = 6.1                      # button cap hole (cap stem 5.5)
D_ICONS = [
    # PC 1 / PC 2: a small monitor with the digit (0.9 mm plastic around it), right behind each LED window
    ('pc-1',   'PC 1 (green LED)',           icon_monitor('1', 11.0, 8.5, 4.0), (fx(l1x), fy(l1y) + 8.7)),
    ('pc-2',   'PC 2 (blue LED)',            icon_monitor('2', 11.0, 8.5, 4.0), (fx(l2x), fy(l2y) + 8.7)),
    # button: tap switches PC (two opposed arrows), beside the cap
    ('button', 'Button: tap = switch PC, hold = pair', icon_swap(), (bx + D_HOLE / 2 + 1.2 + 4.0, by)),
    ('name',   'TWINDESK name',              word('TWINDESK', 5.0, 0.9, 1.4), ((fx(l1x) + bx) / 2, 12.0)),
]
D_CUTS = unary_union([
    Point(fx(l1x), fy(l1y)).buffer(1.5), Point(fx(l2x), fy(l2y)).buffer(1.5),   # LED windows (pocket diameter)
    Point(bx, by).buffer(D_HOLE / 2),                                          # button cap hole
    Point(fx(BJ['c3_boot']['x']), fy(BJ['c3_boot']['y'])).buffer(1.0),         # C3 BOOT pinhole with its countersink
])
D_FACE = box(-D_OW / 2 + D_RC, -D_OD / 2, D_OW / 2 - D_RC, D_OD / 2).union(box(-D_OW / 2, -D_OD / 2 + D_RC, D_OW / 2, D_OD / 2 - D_RC)).buffer(-0.8 - 1.0)
d_report, d_js = export(D_ICONS, D_FACE, D_CUTS, D_OW, D_OD, 'revd-diy', 'cover-layout-revd-diy.svg',
                        'Twindesk rev D DIY cover, top face markings, seen from above (back / USB-C edge at the top), 1:1 mm', D_RC)

json.dump({'depth': DEPTH, 'icons': js,
           'revd_diy': {'depth': DEPTH, 'face': [D_OW, D_OD], 'icons': d_js}},
          open(os.path.join(HERE, 'markings.json'), 'w'), separators=(',', ':'))
for r in report:
    print('%-9s %-28s centre (%7.2f, %6.2f)  %5.1f x %4.1f mm' % r)
print('rev D DIY (87 x 45 face):')
for r in d_report:
    print('%-9s %-28s centre (%7.2f, %6.2f)  %5.1f x %4.1f mm' % r)
