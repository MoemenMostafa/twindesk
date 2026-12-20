#!/usr/bin/env python3
"""Top silkscreen of the rev D carrier, from the ordered Gerbers, for the design page's 3D board.

Reads Gerber_TopSilkscreenLayer.GTO out of hardware/jlcpcb-revd-diy/Gerber_Twindesk_RevD_DIY.zip and writes
docs/revd-diy/silk-top.json: {"w": [stroke widths, mm], "s": [[width index, x0, y0, x1, y1, ...], ...]}.
Coordinates are board millimetres as in place.pcb.js (x right, y towards the back edge); arcs are split into
short segments. EasyEDA's silkscreen is strokes only (round apertures, G01 lines and G02/G03 arcs, no flashes
or regions), so that is all this reads; anything else stops it.

    python3 schematic/revd-diy/gerber_silk.py
"""
import io, json, math, os, re, sys, zipfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
ZIP = os.path.join(ROOT, 'hardware', 'jlcpcb-revd-diy', 'Gerber_Twindesk_RevD_DIY.zip')
OUT = os.path.join(ROOT, 'docs', 'revd-diy', 'silk-top.json')


def main():
    with zipfile.ZipFile(ZIP) as z:
        text = z.read('Gerber_TopSilkscreenLayer.GTO').decode()
    fs = re.search(r'%FSLAX(\d)(\d)Y(\d)(\d)\*%', text)
    if not fs or '%MOMM*%' not in text:
        sys.exit('expected a metric Gerber with an FSLA format line')
    scale = 10 ** int(fs.group(2))
    apertures = {m.group(1): float(m.group(2)) for m in re.finditer(r'%ADD(\d+)C,([\d.]+)\*%', text)}
    if re.search(r'^(G36|G37|%AM)', text, re.M) or re.search(r'D03\*', text):
        sys.exit('regions, macros or flashes found: extend gerber_silk.py')

    widths, strokes = [], []
    cur, x, y, ap, interp = None, 0.0, 0.0, None, 'G01'
    for line in text.splitlines():
        m = re.match(r'^G54D(\d+)\*$', line)
        if m:
            ap = m.group(1); cur = None; continue
        m = re.match(r'^(G0[123])?(?:X(-?\d+))?(?:Y(-?\d+))?(?:I(-?\d+))?(?:J(-?\d+))?D0([12])\*$', line)
        if not m:
            continue
        g, xs, ys, i_s, j_s, d = m.groups()
        interp = g or interp
        nx = int(xs) / scale if xs is not None else x
        ny = int(ys) / scale if ys is not None else y
        if d == '2':
            cur = None
        else:
            w = apertures[ap]
            if w not in widths:
                widths.append(w)
            if cur is None:
                cur = [widths.index(w), round(x, 3), round(y, 3)]
                strokes.append(cur)
            if interp == 'G01':
                cur += [round(nx, 3), round(ny, 3)]
            else:                                   # G75 multi-quadrant arc, centre = start + (I, J)
                cx = x + int(i_s or 0) / scale; cy = y + int(j_s or 0) / scale
                r = math.hypot(x - cx, y - cy)
                a0 = math.atan2(y - cy, x - cx); a1 = math.atan2(ny - cy, nx - cx)
                if interp == 'G03':                 # counter-clockwise
                    while a1 <= a0: a1 += 2 * math.pi
                else:
                    while a1 >= a0: a1 -= 2 * math.pi
                n = max(4, int(abs(a1 - a0) * r / 0.2))
                for k in range(1, n + 1):
                    a = a0 + (a1 - a0) * k / n
                    cur += [round(cx + r * math.cos(a), 3), round(cy + r * math.sin(a), 3)]
        x, y = nx, ny

    with open(OUT, 'w') as f:
        json.dump({'note': 'Top silkscreen of the rev D carrier from Gerber_TopSilkscreenLayer.GTO '
                           '(schematic/revd-diy/gerber_silk.py); board mm, y towards the back edge',
                   'w': widths, 's': strokes}, f, separators=(',', ':'))
    pts = sum((len(s) - 1) // 2 for s in strokes)
    print(f'{os.path.relpath(OUT, ROOT)}: {len(strokes)} strokes, {pts} points, widths {widths}, '
          f'{os.path.getsize(OUT)} bytes')


if __name__ == '__main__':
    main()
