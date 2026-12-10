"""Tiny 320x240 mockup kit built on the RIGA-8 brand pack v2 (logo PNGs, R8 pixel font json)."""
import json, random
from PIL import Image, ImageDraw

BP = '/home/user/riga-8/05-design/brand-pack'
FONT = json.load(open(f'{BP}/fonts/r8-pixel/r8-pixel-font.json'))

def hx(h):
    h = h.lstrip('#'); return tuple(int(h[i:i+2], 16) for i in (0, 2, 4))

C = {k: hx(v) for k, v in dict(
    black='#111112', gold='#d9ad55', glow='#e6f1ff', halo='#9ec7ff', silk='#efeee8',
    dim='#8a8d92', choc='#4a3428', latte='#cdb19b', cream='#efe6d6', cable='#2e2825').items()}
LL = [hx(h) for h in ['#8cd9ff', '#99d1ff', '#a8ccff', '#b8c7ff', '#c7c2ff', '#d6bdff', '#e5bdff', '#f2c2ff']]

def new():
    im = Image.new('RGB', (320, 240), C['black']); return im, ImageDraw.Draw(im)

def mix(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

def glyph(ch):
    if ch in FONT['ascii']:
        return [None, None] + FONT['ascii'][ch] + [None] * 3
    up = ch.upper()
    if up in FONT['latvian_5x12']:
        return FONT['latvian_5x12'][up]
    return glyph('?')

def text(im, x, y, s, col, scale=1, pitch=6, slant=False):
    """Cap line at y (accents go 2 rows above, cedillas below). Capitals only, like the console."""
    px = im.load()
    for i, ch in enumerate(s.upper() if s else ''):
        g = glyph(ch)
        for r, row in enumerate(g):
            if not row: continue
            for c, v in enumerate(row):
                if v != '#': continue
                sh = (6 - (r - 2)) // 3 if slant else 0
                for dy in range(scale):
                    for dx in range(scale):
                        X = x + (i * pitch + c + sh) * scale + dx
                        Y = y + (r - 2) * scale + dy
                        if 0 <= X < im.width and 0 <= Y < im.height:
                            px[X, Y] = col
    return x + len(s) * pitch * scale

def width(s, scale=1, pitch=6):
    return (len(s) * pitch - 1) * scale

def ctext(im, cx, y, s, col, scale=1):
    text(im, cx - width(s, scale) // 2, y, s, col, scale)

def logo(im, name, x, y, centre=False):
    lg = Image.open(f'{BP}/logo/screen/{name}.png').convert('RGBA')
    if centre: x -= lg.width // 2
    im.paste(lg, (x, y), lg)
    return lg.size

def speedband(im, x0, y0, w, rows=3, pitch=5, bar=2, seed=3, brk=0.42, solid=None, dash=None):
    solid = solid or C['silk']; dash = dash or C['gold']
    d = ImageDraw.Draw(im); rnd = random.Random(seed)
    for r in range(rows):
        y = y0 + r * pitch
        b = int(w * (brk + rnd.uniform(-0.08, 0.08)))
        d.rectangle([x0, y, x0 + b, y + bar - 1], fill=solid)
        x = x0 + b + 4
        while x < x0 + w:
            t = (x - x0 - b) / max(1, w - b)
            ln = max(1, int(28 * (1 - t) ** 1.3 + rnd.randint(-3, 3)))
            gap = 3 + int(5 * t)
            if rnd.random() > t * 0.55:
                d.rectangle([x, y, min(x + ln, x0 + w), y + bar - 1], fill=dash)
            x += ln + gap

def llbar(im, x0, y0, x1, y1, notch=True):
    px = im.load()
    for x in range(x0, x1 + 1):
        t = (x - x0) / max(1, x1 - x0); i = min(6, int(t * 7)); f = t * 7 - i
        col = mix(LL[i], LL[i + 1], f)
        if not 0 <= x < im.width: continue
        for y in range(max(0, y0), min(im.height - 1, y1) + 1): px[x, y] = col
    if notch:
        ImageDraw.Draw(im).rectangle([x0 - 3, y0, x0 - 1, y1], fill=C['gold'])

def panel(im, x0, y0, x1, y1, fill=None, edge=None, cut=3):
    d = ImageDraw.Draw(im); fill = fill or C['choc']; edge = edge or C['latte']
    pts = [(x0 + cut, y0), (x1, y0), (x1, y1 - cut), (x1 - cut, y1), (x0, y1), (x0, y0 + cut)]
    d.polygon(pts, fill=fill, outline=edge)

def lightline(im, y, lit=None, x0=40, w=240):
    """The console's 8-segment front light line, drawn as on the board; lit: set of indices or None for all dim."""
    d = ImageDraw.Draw(im); seg = w // 8
    for i in range(8):
        on = lit is None or i in lit
        col = LL[i] if on else mix(C['black'], LL[i], 0.22)
        d.rectangle([x0 + i * seg + 2, y, x0 + (i + 1) * seg - 3, y + 2], fill=col)

def save(frames, path, labels=None, cols=3, scale=3, title=None, note=None):
    pad = 16; lab = 22 if labels else 0; top = 34 if title else 0; bot = 0
    W = cols * 320 * scale + (cols + 1) * pad
    rows = (len(frames) + cols - 1) // cols
    H = top + rows * (240 * scale + lab + pad) + pad + (28 if note else 0)
    sheet = Image.new('RGB', (W, H), hx('#efe6d6'))
    big = lambda im: im.resize((320 * scale, 240 * scale), Image.NEAREST)
    if title:
        t = Image.new('RGB', (W // 2, 12), hx('#efe6d6')); text(t, 0, 3, title, C['choc'])
        sheet.paste(t.resize((W, 24), Image.NEAREST).crop((0, 0, W, 24)), (pad, 8))
    for k, im in enumerate(frames):
        r, c = divmod(k, cols)
        x = pad + c * (320 * scale + pad); y = top + pad + r * (240 * scale + lab + pad)
        sheet.paste(big(im), (x, y))
        if labels:
            t = Image.new('RGB', (320 * scale // 2, 10), hx('#efe6d6')); text(t, 0, 2, labels[k], C['choc'])
            sheet.paste(t.resize((320 * scale, 20), Image.NEAREST), (x, y + 240 * scale + 2))
    if note:
        t = Image.new('RGB', (W // 2, 12), hx('#efe6d6')); text(t, 0, 3, note, C['dim'])
        sheet.paste(t.resize((W, 24), Image.NEAREST), (pad, H - 28))
    sheet.save(path)
