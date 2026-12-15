#!/usr/bin/env python3
"""Draws docs/media/twindesk-demo.gif: two separate PCs, each with its own screen, one keyboard and
mouse. Typing goes to PC 1, the pointer crosses the screen edge, typing goes to PC 2.

Run: python3 -I docs/media/make_demo.py   (needs Pillow; fonts: Noto Sans or DejaVu Sans)
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'twindesk-demo.gif')
W, H, SS = 960, 540, 2          # output size, supersampling
FPS = 15

# ---------- look ----------
BG = (238, 242, 246)
DESK = (226, 232, 239)
INK = (31, 41, 51)
MUTED = (120, 132, 145)
BEZEL = (31, 41, 51)
LINK_OFF = (190, 199, 209)
PC = {1: dict(acc=(46, 170, 104), wall=((220, 243, 230), (168, 216, 190)), name='PC 1'),
      2: dict(acc=(52, 126, 226), wall=((222, 233, 249), (166, 196, 238)), name='PC 2')}
TEXT = {1: 'Hello from PC 1', 2: 'and now this is PC 2'}


def font(names, size):
    for n in names:
        for d in ('/usr/share/fonts/truetype/noto', '/usr/share/fonts/truetype/dejavu',
                  '/System/Library/Fonts/Supplemental', 'C:/Windows/Fonts'):
            p = os.path.join(d, n)
            if os.path.exists(p):
                return ImageFont.truetype(p, size * SS)
    sys.exit('no font found: install Noto Sans or DejaVu Sans')


SANS = ['NotoSans-Regular.ttf', 'DejaVuSans.ttf', 'Arial.ttf', 'arial.ttf']
BOLD = ['NotoSans-Bold.ttf', 'DejaVuSans-Bold.ttf', 'Arial Bold.ttf', 'arialbd.ttf']
MONO = ['NotoSansMono-Regular.ttf', 'DejaVuSansMono.ttf', 'Courier New.ttf', 'cour.ttf']
F_LABEL, F_SMALL, F_TINY = font(BOLD, 20), font(BOLD, 11), font(BOLD, 7)
F_TEXT, F_CAP, F_BAR = font(MONO, 15), font(SANS, 19), font(BOLD, 11)

# ---------- layout (output pixels) ----------
MON = {1: (130, 30, 450, 262), 2: (510, 30, 830, 262)}       # monitor outer box
INNER = {k: (x0 + 10, y0 + 10, x1 - 10, y1 - 12) for k, (x0, y0, x1, y1) in MON.items()}
TOWER = {1: (28, 168, 100, 392), 2: (860, 168, 932, 392)}
DESK_Y = 392
BOX = (436, 350, 524, 380)                                      # the Twindesk switch
KBD = (318, 432, 566, 490)
MOUSE0 = (612, 438, 648, 490)
WIN = {k: (x0 + 26, y0 + 46, x1 - 26, y1 - 30) for k, (x0, y0, x1, y1) in INNER.items()}  # notes window

# ---------- timeline (seconds) ----------
T_TYPE1, CPS = 0.5, 0.11
T_MOVE = T_TYPE1 + len(TEXT[1]) * CPS + 0.5
T_MOVE_END = T_MOVE + 1.5
T_TYPE2 = T_MOVE_END + 0.5
T_HOLD = T_TYPE2 + len(TEXT[2]) * CPS
T_BACK = T_HOLD + 1.4
T_BACK_END = T_BACK + 1.2
T_FADE_END = T_BACK_END + 0.5
TOTAL = T_FADE_END + 0.2


def ease(u):
    u = min(1.0, max(0.0, u))
    return u * u * (3 - 2 * u)


def lerp(a, b, u):
    return a + (b - a) * u


def mix(c1, c2, u):
    return tuple(int(round(lerp(a, b, u))) for a, b in zip(c1, c2))


# The two screens side by side form one long strip: v in [0, 600) maps to screen 1 x, then screen 2.
SW = INNER[1][2] - INNER[1][0]


def cursor_at(v):
    if v < SW:
        return 1, INNER[1][0] + v
    return 2, INNER[2][0] + (v - SW)


V_TYPE1 = WIN[1][0] - INNER[1][0] + 150
V_TYPE2 = SW + (WIN[2][0] - INNER[2][0]) + 170
Y_TYPE = 168


def state(t):
    """What the scene shows at time t."""
    s = dict(typed={1: 0, 2: 0}, key=None, fade=1.0, click=None, dx=0.0)
    s['typed'][1] = len(TEXT[1]) if t >= T_MOVE else max(0, min(len(TEXT[1]), int((t - T_TYPE1) / CPS) + (t >= T_TYPE1)))
    s['typed'][2] = len(TEXT[2]) if t >= T_HOLD else max(0, min(len(TEXT[2]), int((t - T_TYPE2) / CPS) + (t >= T_TYPE2)))
    if t < T_MOVE:
        v, y = V_TYPE1, Y_TYPE
    elif t < T_MOVE_END:
        u = ease((t - T_MOVE) / (T_MOVE_END - T_MOVE))
        v, y = lerp(V_TYPE1, V_TYPE2, u), Y_TYPE - 26 * math.sin(math.pi * u)
        s['dx'] = 34 * u
    elif t < T_BACK:
        v, y, s['dx'] = V_TYPE2, Y_TYPE, 34
    elif t < T_BACK_END:
        u = ease((t - T_BACK) / (T_BACK_END - T_BACK))
        v, y = lerp(V_TYPE2, V_TYPE1, u), Y_TYPE - 20 * math.sin(math.pi * u)
        s['dx'] = 34 * (1 - u)
    else:
        v, y = V_TYPE1, Y_TYPE
    s['pc'], s['cx'] = cursor_at(v)
    s['cy'] = y
    if T_BACK_END <= t < T_FADE_END:
        s['fade'] = 1 - (t - T_BACK_END) / (T_FADE_END - T_BACK_END)
    elif t >= T_FADE_END:
        s['typed'] = {1: 0, 2: 0}
    for k, t0 in ((1, T_TYPE1), (2, T_TYPE2)):     # key flash for the last typed character
        i = (t - t0) / CPS
        if 0 <= i < len(TEXT[k]) and i - int(i) < 0.7:
            s['key'] = TEXT[k][int(i)]
    if T_MOVE_END <= t < T_MOVE_END + 0.35:
        s['click'] = (t - T_MOVE_END) / 0.35
    if t < T_MOVE:
        s['cap'] = 'PC 1 has the keyboard and mouse'
    elif t < T_TYPE2:
        s['cap'] = 'Push the pointer past the edge of the screen …'
    elif t < T_BACK:
        s['cap'] = '… and now PC 2 has them. Two separate computers.'
    else:
        s['cap'] = 'Two computers, one Bluetooth keyboard and mouse.'
    return s


# ---------- drawing ----------
def S(*v):
    return [int(round(x * SS)) for x in v]


def rrect(d, box, r, fill, outline=None, width=0):
    d.rounded_rectangle(S(*box), radius=r * SS, fill=fill, outline=outline, width=width * SS)


def text_c(d, xy, s, f, fill, anchor='mm'):
    d.text(S(*xy), s, font=f, fill=fill, anchor=anchor)


def dashed_curve(d, p0, p1, p2, color, width, dash, gap, phase):
    pts = [(lerp(lerp(p0[0], p1[0], u), lerp(p1[0], p2[0], u), u),
            lerp(lerp(p0[1], p1[1], u), lerp(p1[1], p2[1], u), u)) for u in (i / 200 for i in range(201))]
    acc, on = -phase % (dash + gap), []
    for a, b in zip(pts, pts[1:]):
        seg = math.dist(a, b)
        if acc % (dash + gap) < dash:
            on.append((a, b))
        acc += seg
    for a, b in on:
        d.line(S(*a, *b), fill=color, width=width * SS)


def draw_screen(img, d, k, s):
    x0, y0, x1, y1 = INNER[k]
    top, bot = PC[k]['wall']
    for yy in range(int(y0 * SS), int(y1 * SS)):
        d.line([(x0 * SS, yy), (x1 * SS, yy)], fill=mix(top, bot, (yy / SS - y0) / (y1 - y0)))
    d.rectangle(S(x0, y0, x1, y0 + 18), fill=mix(PC[k]['acc'], INK, 0.35))
    text_c(d, (x0 + 8, y0 + 9), PC[k]['name'], F_BAR, (255, 255, 255), 'lm')
    text_c(d, (x1 - 8, y0 + 9), '10:24', F_BAR, (235, 240, 245), 'rm')
    wx0, wy0, wx1, wy1 = WIN[k]
    rrect(d, (wx0 + 3, wy0 + 4, wx1 + 3, wy1 + 4), 6, mix(bot, INK, 0.25))
    rrect(d, (wx0, wy0, wx1, wy1), 6, (255, 255, 255))
    d.rectangle(S(wx0, wy0 + 6, wx1, wy0 + 22), fill=(236, 239, 243))
    rrect(d, (wx0, wy0, wx1, wy0 + 22), 6, (236, 239, 243))
    for i, c in enumerate(((236, 106, 94), (244, 190, 79), (98, 197, 84))):
        d.ellipse(S(wx0 + 10 + i * 13 - 4, wy0 + 11 - 4, wx0 + 10 + i * 13 + 4, wy0 + 11 + 4), fill=c)
    text_c(d, ((wx0 + wx1) / 2, wy0 + 11), 'Notes', F_SMALL, MUTED)
    n = s['typed'][k]
    txt = TEXT[k][:n]
    col = mix((255, 255, 255), INK, s['fade'])
    text_c(d, (wx0 + 12, wy0 + 44), txt, F_TEXT, col, 'ls')
    focused = s['pc'] == k
    if focused and (int(s['t'] * 2.2) % 2 == 0 or (s['key'] is not None)):
        cx = wx0 + 12 + d.textlength(txt, font=F_TEXT) / SS + 1
        d.line(S(cx, wy0 + 30, cx, wy0 + 48), fill=PC[k]['acc'], width=2 * SS)


def draw_cursor(d, k, x, y, click):
    x0, y0, x1, y1 = INNER[k]
    if not (x0 <= x <= x1):
        return
    if click is not None:
        r = 6 + 16 * click
        d.ellipse(S(x - r, y - r, x + r, y + r), outline=mix(PC[k]['acc'], (255, 255, 255), click), width=2 * SS)
    pts = [(0, 0), (0, 17), (4.5, 13), (7.5, 20), (10, 19), (7, 12.5), (12.5, 12.5)]
    poly = [(x + px, y + py) for px, py in pts]
    d.polygon([tuple(S(*p)) for p in poly], fill=(255, 255, 255))
    d.line([tuple(S(*p)) for p in poly + [poly[0]]], fill=INK, width=int(1.4 * SS))


KEYROWS = ['1234567890-=', 'qwertyuiop[]', "asdfghjkl;'", 'zxcvbnm,./']


def draw_keyboard(d, s):
    x0, y0, x1, y1 = KBD
    rrect(d, (x0 + 2, y0 + 4, x1 + 2, y1 + 4), 8, (200, 207, 215))
    rrect(d, KBD, 8, (52, 62, 74))
    acc = PC[s['pc']]['acc']
    kw, kh, gx = 16, 9, 3.2
    for r, row in enumerate(KEYROWS):
        ox = x0 + 9 + r * 5
        for i, ch in enumerate(row):
            kx = ox + i * (kw + gx)
            hit = s['key'] is not None and s['key'].lower() == ch
            rrect(d, (kx, y0 + 6 + r * (kh + 3), kx + kw, y0 + 6 + r * (kh + 3) + kh), 2, acc if hit else (88, 100, 114))
    space = s['key'] == ' '
    rrect(d, (x0 + 70, y1 - 9, x1 - 70, y1 - 3), 2, acc if space else (88, 100, 114))


def draw_mouse(d, s):
    x0, y0, x1, y1 = MOUSE0
    x0, x1 = x0 + s['dx'], x1 + s['dx']
    d.ellipse(S(x0 + 2, y0 + 4, x1 + 2, y1 + 4), fill=(200, 207, 215))
    d.ellipse(S(x0, y0, x1, y1), fill=(52, 62, 74))
    d.line(S((x0 + x1) / 2, y0 + 2, (x0 + x1) / 2, y0 + 18), fill=(88, 100, 114), width=2 * SS)
    if s['click'] is not None:
        d.chord(S(x0, y0, x1, y1), 180, 270, fill=PC[s['pc']]['acc'])


def draw_tower(d, k, active):
    x0, y0, x1, y1 = TOWER[k]
    acc = PC[k]['acc']
    rrect(d, (x0 + 3, y0 + 5, x1 + 3, y1 + 3), 8, (200, 207, 215))
    rrect(d, TOWER[k], 8, (52, 62, 74), outline=acc if active else None, width=3 if active else 0)
    rrect(d, (x0 + 10, y0 + 14, x1 - 10, y0 + 22), 2, (88, 100, 114))
    rrect(d, (x0 + 10, y0 + 28, x1 - 10, y0 + 36), 2, (88, 100, 114))
    for i in range(6):
        d.line(S(x0 + 14, y1 - 60 + i * 7, x1 - 14, y1 - 60 + i * 7), fill=(70, 82, 96), width=2 * SS)
    cx = (x0 + x1) / 2
    d.ellipse(S(cx - 6, y0 + 50, cx + 6, y0 + 62), outline=acc, width=2 * SS)
    text_c(d, (cx, y1 + 20), PC[k]['name'], F_LABEL, acc if active else MUTED)


def draw_box(d, s):
    x0, y0, x1, y1 = BOX
    rrect(d, (x0 + 2, y0 + 4, x1 + 2, y1 + 4), 6, (196, 204, 212))
    rrect(d, BOX, 6, (171, 181, 191))
    text_c(d, ((x0 + x1) / 2, y0 + 19), 'TWINDESK', F_TINY, (90, 100, 112))
    for k, lx in ((1, x0 + 34), (2, x0 + 54)):
        on = s['pc'] == k
        c = PC[k]['acc'] if on else (120, 130, 140)
        if on:
            d.ellipse(S(lx - 6, y0 + 3, lx + 6, y0 + 15), fill=mix(PC[k]['acc'], (171, 181, 191), 0.55))
        d.ellipse(S(lx - 3, y0 + 6, lx + 3, y0 + 12), fill=c)


def frame(t):
    s = state(t)
    s['t'] = t
    img = Image.new('RGB', (W * SS, H * SS), BG)
    d = ImageDraw.Draw(img)
    d.rectangle(S(0, DESK_Y, W, H), fill=DESK)
    # monitor cables to their own PC (each screen belongs to one computer)
    for k, (a, b) in ((1, ((290, 300), (100, 370))), (2, ((670, 300), (860, 370)))):
        d.line(S(*a, (a[0] + b[0]) / 2, b[1] + 6, *b), fill=(150, 160, 172), width=3 * SS, joint='curve')
    # Bluetooth: keyboard and mouse to the switch, the switch to each PC
    for p in ((442, 432), (628 + s['dx'], 438)):
        dashed_curve(d, p, ((p[0] + 480) / 2, 410), (480, 380), (150, 160, 172), 2, 4, 4, t * 30)
    for k, (p0, p1, p2) in ((1, ((436, 366), (260, 330), (100, 300))), (2, ((524, 366), (700, 330), (860, 300)))):
        on = s['pc'] == k
        dashed_curve(d, p0, p1, p2, PC[k]['acc'] if on else LINK_OFF, 3 if on else 2, 9, 7, (t * 60) if on else 0)
    for k in (1, 2):
        draw_tower(d, k, s['pc'] == k)
        x0, y0, x1, y1 = MON[k]
        cx = (x0 + x1) / 2
        rrect(d, (cx - 14, y1 - 4, cx + 14, y1 + 36), 3, (70, 82, 96))
        rrect(d, (cx - 50, y1 + 34, cx + 50, y1 + 42), 4, (70, 82, 96))
        if s['pc'] == k:
            rrect(d, (x0 - 5, y0 - 5, x1 + 5, y1 + 5), 14, PC[k]['acc'])
        rrect(d, MON[k], 10, BEZEL)
        draw_screen(img, d, k, s)
    draw_cursor(d, s['pc'], s['cx'], s['cy'], s['click'])
    draw_box(d, s)
    draw_keyboard(d, s)
    draw_mouse(d, s)
    text_c(d, (W / 2, 520), s['cap'], F_CAP, INK)
    return img.resize((W, H), Image.LANCZOS)


def main():
    frames, durs = [], []
    n = int(TOTAL * FPS)
    for i in range(n):
        im = frame(i / FPS)
        if frames and im.tobytes() == frames[-1].tobytes():
            durs[-1] += 1000 // FPS
        else:
            frames.append(im)
            durs.append(1000 // FPS)
    # one palette for the whole animation, from a few spread-out frames
    sample = Image.new('RGB', (W, H * 4))
    for j, f in enumerate(frames[:: max(1, len(frames) // 4)][:4]):
        sample.paste(f, (0, H * j))
    pal = sample.quantize(colors=96, method=Image.Quantize.MEDIANCUT)
    q = [f.quantize(palette=pal, dither=Image.Dither.NONE) for f in frames]
    q[0].save(OUT, save_all=True, append_images=q[1:], duration=durs, loop=0, optimize=False, disposal=1)
    print(f'{OUT}: {len(frames)} frames, {TOTAL:.1f} s, {os.path.getsize(OUT) // 1024} KB')
    if len(sys.argv) > 1:      # also save sample stills: make_demo.py <dir>
        for t in (1.5, T_MOVE + 0.75, T_TYPE2 + 1.0, T_BACK + 0.6):
            frame(t).save(os.path.join(sys.argv[1], f'still-{t:.1f}.png'))


if __name__ == '__main__':
    main()
