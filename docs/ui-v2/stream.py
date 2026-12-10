"""RĪGA-8 'streaming' home concept: hero + rows, focus in the light-line gradient, speedline dissolve."""
import sys, random
sys.path.insert(0, '.')
from r8kit import *

G = '/home/user/riga8-games/games'

import r8kit as _k
_plain = _k.text
def text(im, x, y, s, col, scale=1, pitch=6, slant=False):
    # text over artwork gets a mask-black drop shadow (1 px per scale step) so it reads on any picture
    _plain(im, x + scale, y + scale, s, C['black'], scale, pitch, slant)
    return _plain(im, x, y, s, col, scale, pitch, slant)
_k.text = text

def shot(p, crop=None):
    im = Image.open(f'{G}/{p}').convert('RGB')
    return im.crop(crop) if crop else im

def fit(im, w, h):
    """Cover-crop to w:h then box-filter down (the console box-filters too)."""
    sw, sh = im.size; r = w / h
    if sw / sh > r:
        nw = int(sh * r); im = im.crop(((sw - nw) // 2, 0, (sw - nw) // 2 + nw, sh))
    else:
        nh = int(sw / r); im = im.crop((0, (sh - nh) // 2, sw, (sh - nh) // 2 + nh))
    return im.resize((w, h), Image.BOX)

def rgb555(im):
    return im.point(lambda v: (v >> 3) << 3 | (v >> 5))

def blend(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

# ------------------------------------------------------------------ pieces
def hero(im, art, x0, y0, h, dissolve=86, seed=2):
    """Art placed at x0, faded to black at the bottom and dissolved into black on the left through
    speedline rows: the console face's speedlines, used as the transition between picture and ground."""
    px = im.load(); ap = art.load(); rnd = random.Random(seed)
    w = art.width
    edges = []
    for band in range(0, h, 5):
        brk = int(dissolve * (0.7 + rnd.uniform(-0.2, 0.2)))
        # dashes left of the break: picture shows through them, shrinking to the left
        dashes = []; x = brk
        while x > 0:
            t = x / max(1, brk); ln = max(1, int(3 + 22 * t ** 1.4 + rnd.randint(-2, 2)))
            if rnd.random() < 0.35 + 0.6 * t: dashes.append((x - ln, x))
            x -= ln + 3 + int(4 * (1 - t))
        edges.append((brk, dashes))
    for y in range(h):
        brk, dashes = edges[y // 5]
        on_bar = (y % 5) < 3
        vfade = 1.0 if y < h - 48 else max(0.0, (h - y) / 48) ** 1.6
        tfade = 0.2 + 0.8 * min(1, max(0, y - 6) / 34) ** 1.5  # darker under the top bar
        for x in range(w):
            if x < brk:
                if not on_bar or not any(a <= x < b for a, b in dashes): continue
                a = 0.55 + 0.45 * (x / max(1, brk))
            else:
                a = 1.0
            X, Y = x0 + x, y0 + y
            t = min(1, max(0, (X - 130) / 120)); scrim = 0.26 + 0.74 * t * t * (3 - 2 * t)
            if 0 <= X < 320 and 0 <= Y < 240:
                px[X, Y] = blend(C['black'], ap[x, y], a * vfade * tfade * scrim)

def pad_icons(im, x, y, n_on=2):
    shape = ["########", "########", ".######.", "..####..", "...##..."]
    cols = [LL[0], LL[7]]
    for k in range(2):
        col = cols[k] if k < n_on else mix(C['black'], C['dim'], 0.5)
        for r, row in enumerate(shape):
            for c, v in enumerate(row):
                if v == '#': im.putpixel((x + k * 11 + c, y + r), col)

def topbar(im, active, pads=2):
    logo(im, 'riga8-cap12-gold', 8, 3)
    nav = ['SĀKUMS', 'SPĒLES', 'LASĪTAVA', 'TV', 'MŪZIKA']
    x = 78
    for k, s in enumerate(nav):
        on = k == active
        text(im, x, 10, s, C['silk'] if on else mix(C['dim'], C['black'], 0.15))
        if on: llbar(im, x, 20, x + width(s), 20, notch=False)
        x += width(s) + 8
    # language: LV | EN, the active one lit and underlined; one press of the D-pad/A on it switches
    for k, (lab, x0) in enumerate((('LV', 283), ('EN', 302))):
        on = k == 0
        text(im, x0, 10, lab, C['silk'] if on else C['dim'])
        if on: llbar(im, x0, 20, x0 + width(lab), 20, notch=False)
    d = ImageDraw.Draw(im); d.line([297, 9, 297, 17], fill=C['dim'])

def cap(im, x, y, letter):
    """A or B as on the controller: a chocolate round cap with a cream letter (9 px)."""
    d = ImageDraw.Draw(im)
    d.ellipse([x, y, x + 10, y + 10], fill=C['choc'], outline=C['latte'])
    _plain(im, x + 3, y + 2, letter, C['cream'])

def pill(im, x, y, label):
    """IZVĒLE / SĀKT as on the controller: a white silicone pill, the label beside it."""
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([x, y + 3, x + 12, y + 7], radius=2, fill=C['silk'])
    return text(im, x + 16, y + 2, label, C['silk'])

def hintbar(im, items, pads=2):
    d = ImageDraw.Draw(im)
    for yy in range(222, 240):
        a = min(1, (yy - 222) / 6)
        for xx in range(320):
            r, g, b = im.getpixel((xx, yy)); im.putpixel((xx, yy), blend((r, g, b), C['black'], a))
    if pads is not None: pad_icons(im, 12, 230, pads)
    x = 320 - 10
    widths = []
    for kind, key, lab in items:
        widths.append((13 if kind == 'cap' else 16) + width(lab) + 12)
    x = 320 - 8 - sum(widths)
    for (kind, key, lab), w in zip(items, widths):
        if kind == 'cap':
            cap(im, x, 226, key); text(im, x + 14, 229, lab, C['silk'])
        else:
            pill(im, x, 226, lab)
        x += w

def button(im, x, y, label, focus=False, icon=None, w=None):
    d = ImageDraw.Draw(im)
    w = w or width(label) + (22 if icon else 14)
    if focus:
        llbar(im, x, y, x + w, y + 14, notch=False)
        fg = C['black']
    else:
        d.rectangle([x, y, x + w, y + 14], outline=mix(C['silk'], C['black'], 0.45))
        fg = C['silk']
    tx = x + 7
    if icon == 'play':
        for i in range(7): d.line([x + 7, y + 4 + i // 2 + 0, x + 7 + (3 - abs(3 - i)), y + 4 + i // 2], fill=fg)
        d.polygon([(x + 7, y + 4), (x + 7, y + 10), (x + 11, y + 7)], fill=fg)
        tx = x + 15
    text(im, tx, y + 5, label, fg)
    return x + w

def card(im, art, x, y, w, h, focus=False, progress=None):
    d = ImageDraw.Draw(im)
    if focus:
        # light-line ring, 2 px, gradient left to right; a soft glow row under it
        llbar(im, x - 2, y - 2, x + w + 1, y + h + 1, notch=False)
    im.paste(art, (x, y))
    if not focus:
        # unfocused cards sit back a little
        region = im.crop((x, y, x + w, y + h)).point(lambda v: int(v * 0.78))
        im.paste(region, (x, y))
    if progress is not None:
        d.rectangle([x, y + h - 3, x + w - 1, y + h - 1], fill=C['cable'])
        llbar(im, x, y + h - 3, x + int((w - 1) * progress), y + h - 1, notch=False)

def row(im, y, label, items, focus=None, w=66, h=42, gap=6, x0=14, sub=None):
    text(im, x0, y, label, C['silk'])
    if sub: text(im, x0 + width(label) + 8, y, sub, C['dim'])
    x = x0; out = []
    for k, it in enumerate(items):
        art, prog = it if isinstance(it, tuple) else (it, None)
        ww, hh = (w, h)
        card(im, fit(art, ww, hh), x, y + 12, ww, hh, focus == k, prog)
        out.append(x); x += ww + gap
    return out

def mono(im, x, y, s, col, scale=1):
    text(im, x, y, s, col, scale)

# ------------------------------------------------------------------ procedural pixel art
def sea_floe(w=256, h=150):
    """NĀVES ĒNĀ key art: fishermen on a drifting ice floe at night (drawn here as a placeholder)."""
    im = Image.new('RGB', (w, h)); d = ImageDraw.Draw(im); rnd = random.Random(8)
    top, mid, sea = hx('#0d1526'), hx('#24324e'), hx('#16233a')
    for y in range(92):
        t = y / 91; d.line([0, y, w, y], fill=blend(top, mid, t * t))
    for _ in range(70):
        x, y = rnd.randrange(w), rnd.randrange(80)
        im.putpixel((x, y), blend(mid, C['glow'], rnd.uniform(0.4, 1)))
    d.ellipse([214, 14, 232, 32], fill=hx('#e9eef6')); d.ellipse([219, 12, 237, 30], fill=blend(top, mid, 0.05))
    d.rectangle([0, 92, w, h], fill=sea)
    for y in range(92, h, 3):  # moon path and swell
        for x in range(0, w, 1):
            if rnd.random() < (0.10 if abs(x - 223) > 14 + (y - 92) // 2 else 0.55):
                d.line([x, y, x + rnd.randint(1, 5), y], fill=blend(sea, C['glow'], rnd.uniform(0.15, 0.6)))
    # the floe: flat 45-degree cut plates, like the product's chamfers
    floe = [(120, 104), (146, 98), (212, 97), (240, 103), (232, 112), (136, 114)]
    d.polygon(floe, fill=hx('#dfe8f3')); d.line([(60, 114), (176, 112)], fill=hx('#8fa6c2'))
    d.polygon([(60, 114), (176, 112), (170, 117), (66, 118)], fill=hx('#7f97b6'))
    for fx, tall in ((92, 14), (104, 12), (118, 15), (131, 11)):
        d.rectangle([fx, 98 - tall, fx + 3, 98], fill=hx('#1a1d24'))
        d.rectangle([fx, 98 - tall - 3, fx + 3, 98 - tall], fill=hx('#2a2f3a'))
    d.line([(202, 84), (210, 99)], fill=hx('#1a1d24'))  # an oar
    # far shore lights, low and small
    for x in range(110, 160, 9): im.putpixel((x + 3, 91), C['gold'])
    return im

def studio(w=256, h=150, title='ZIŅAS'):
    im = Image.new('RGB', (w, h), hx('#141a24')); d = ImageDraw.Draw(im)
    for y in range(0, h, 6): d.line([0, y, w, y], fill=hx('#18202c'))
    # back wall screen with the mark
    d.rectangle([40, 16, 140, 86], fill=C['black']); d.rectangle([40, 16, 140, 86], outline=C['cable'])
    logo(im, 'riga8-cap16-gold', 52, 26)
    text(im, 70, 64, title, C['glow'])
    speedband(im, 44, 76, 92, rows=2, seed=5)
    # anchor
    skin, hair, jacket = C['latte'], C['choc'], hx('#26324a')
    d.rectangle([176, 52, 198, 78], fill=skin); d.rectangle([172, 46, 202, 56], fill=hair); d.rectangle([172, 46, 176, 70], fill=hair)
    d.rectangle([182, 62, 184, 64], fill=C['black']); d.rectangle([191, 62, 193, 64], fill=C['black'])
    d.rectangle([183, 71, 192, 72], fill=hx('#8a5a48'))
    d.polygon([(156, 84), (218, 84), (226, 120), (148, 120)], fill=jacket)
    d.polygon([(180, 84), (194, 84), (187, 96)], fill=C['silk'])
    # desk, 12-degree front, gold edge
    d.polygon([(10, 112), (246, 112), (238, 150), (18, 150)], fill=C['choc'])
    d.line([10, 112, 246, 112], fill=C['gold'])
    for i, y in enumerate(range(122, 146, 5)):
        d.line([150, y, 150 + 60 - i * 6, y], fill=C['latte'])
    return im

def late_show(w=256, h=150):
    im = Image.new('RGB', (w, h), hx('#1a0f0c')); d = ImageDraw.Draw(im)
    for x in range(0, w, 10):  # curtain folds in chocolate
        d.rectangle([x, 0, x + 5, 104], fill=C['choc']); d.rectangle([x + 5, 0, x + 9, 104], fill=hx('#3a281f'))
    d.ellipse([92, 8, 164, 30], fill=hx('#2a1a14'))
    text(im, 96, 16, 'VĒLU VAKARĀ', C['gold'])
    d.rectangle([0, 104, w, h], fill=hx('#22160f'))
    # host at desk, guest on sofa
    d.rectangle([150, 60, 166, 80], fill=C['latte']); d.rectangle([146, 56, 170, 63], fill=C['cable'])
    d.polygon([(136, 82), (180, 82), (186, 110), (130, 110)], fill=hx('#2c3550'))
    d.rectangle([120, 100, 220, 130], fill=C['choc']); d.line([120, 100, 220, 100], fill=C['gold'])
    d.rectangle([54, 74, 66, 88], fill=C['cream']); d.rectangle([52, 70, 68, 76], fill=C['gold'])
    d.polygon([(44, 90), (78, 90), (82, 114), (40, 114)], fill=hx('#5b4a7a'))
    d.rectangle([24, 108, 104, 124], fill=C['latte'])
    return im

def feed(w=90, h=150):
    im = Image.new('RGB', (w, h), hx('#202a38')); d = ImageDraw.Draw(im)
    d.rectangle([0, 0, w, 96], fill=hx('#7fb2d8'))
    for y in range(70, 96): d.line([0, y, w, y], fill=blend(hx('#7fb2d8'), hx('#cfe3ef'), (y - 70) / 26))
    # a seagull holding a kebab, big and central (BRAINROT energy)
    d.ellipse([22, 44, 66, 72], fill=C['silk']); d.ellipse([50, 34, 70, 52], fill=C['silk'])
    d.polygon([(70, 42), (80, 45), (70, 47)], fill=C['gold']); d.rectangle([60, 40, 62, 42], fill=C['black'])
    d.polygon([(26, 52), (6, 40), (34, 50)], fill=hx('#b9c2cc'))
    d.rectangle([74, 44, 86, 50], fill=hx('#b07a4a')); d.rectangle([74, 44, 86, 45], fill=C['cream'])
    d.rectangle([0, 96, w, h], fill=hx('#2a3a2a'))
    for i in range(3): d.line([6, 110 + i * 9, 6 + 60 - i * 18, 110 + i * 9], fill=C['silk'])
    return im

def teletext(w=256, h=150):
    im = Image.new('RGB', (w, h), C['black']); d = ImageDraw.Draw(im)
    text(im, 6, 6, 'P100 R8  TELETEKSTS   21:40', C['silk'])
    d.rectangle([0, 18, w, 44], fill=C['choc'])
    for i in range(8): d.rectangle([8 + i * 30, 24, 30 + i * 30, 38], fill=LL[i])
    for k, s in enumerate(['SPĒLES ........ 200', 'LASĪTAVA ...... 300', 'TV ............ 400', 'LAIKS ......... 410']):
        text(im, 8, 56 + k * 16, s, C['silk'] if k else C['gold'])
    return im

def book_cover(title, author, ground, ink, w=58, h=78, seed=1):
    im = Image.new('RGB', (w, h), ground); d = ImageDraw.Draw(im)
    speedband(im, 4, h - 18, w - 8, rows=2, pitch=4, seed=seed, solid=ink, dash=C['gold'] if ground != C['gold'] else C['choc'])
    words = title.split()
    for i, wd in enumerate(words):
        text(im, 3, 9 + i * 12, wd, ink)
    text(im, 3, h - 8, author, mix(ink, ground, 0.35))
    return im

# ------------------------------------------------------------------ screens
def S0_ident():
    im, d = new()
    lg = Image.open(f'{BP}/logo/screen/riga8-cap44-lockup-gold.png').convert('RGBA')
    im.paste(lg, (160 - lg.width // 2, 66), lg)
    speedband(im, 0, 162, 200, rows=3, seed=12)
    speedband(im, 120, 182, 200, rows=3, seed=13)
    # light-line sweep: the 8 colours run across under the mark as it lands (the LEDs do the same)
    for i in range(8): d.rectangle([64 + i * 24, 214, 64 + i * 24 + 20, 215], fill=LL[i])
    ctext(im, 160, 226, 'MAKE RIGA 2026', mix(C['dim'], C['black'], 0.2))
    return im

def S1_home():
    im, d = new()
    hero(im, shot('27-jurmalas-soseja/docs/night.png', (0, 30, 256, 180)), 64, 0, 150)
    topbar(im, 0)
    text(im, 14, 38, 'JAUNUMS', C['gold'])
    d.line([14 + width('JAUNUMS') + 4, 41, 14 + width('JAUNUMS') + 18, 41], fill=C['gold'])
    text(im, 14, 56, 'JŪRMALAS', C['silk'], 2)
    text(im, 14, 76, 'ŠOSEJA', C['silk'], 2)
    text(im, 14, 98, 'NAKTS BRAUCIENS NO RĪGAS', mix(C['silk'], C['black'], 0.2))
    text(im, 14, 109, 'LĪDZ JŪRAI.  1-2 SPĒLĒTĀJI', mix(C['silk'], C['black'], 0.2))
    x = button(im, 14, 124, 'SPĒLĒT', True, 'play') + 6
    button(im, x, 124, 'VAIRĀK')
    row(im, 158, 'TURPINĀT', [(shot('21-saules-kauja/docs/fight.png'), .6), (shot('24-rigas-fliperis/docs/table.png'), .3),
                              (shot('31-pinups/docs/night.png'), .75), (shot('29-bunkurs/docs/play1.png'), .2),
                              (shot('23-zole/docs/play.png'), .5)])
    hintbar(im, [('cap', 'A', 'SPĒLĒT'), ('cap', 'B', 'ATPAKAĻ'), ('pill', '', 'IZVĒLE: VAIRĀK')])
    return rgb555(im)

def S2_rows():
    im, d = new()
    hero(im, shot('21-saules-kauja/docs/fight.png', (0, 96, 256, 212)), 100, 0, 116)
    topbar(im, 0)
    text(im, 14, 34, 'SAULES KAUJA 1236', C['silk'], 2)
    text(im, 14, 54, 'IEROČU CĪŅAS PIRMS SAULES KAUJAS', mix(C['silk'], C['black'], 0.2))
    pad_icons(im, 14, 68, 2); text(im, 40, 68, 'PRET   CĪŅAS   2026', C['halo'])
    text(im, 14, 88, 'DIVIEM', C['silk']); text(im, 56, 88, '22', C['dim'])
    arts = ['08-kaijas/docs/intro_dawn.png', '21-saules-kauja/docs/fight.png', '26-siguldas-trase/docs/race.png',
            '12-novuss-86/docs/overview.png', '16-hangars/docs/01-play.png']
    xs = [14, 86, 172, 244, 316]
    for k, p in enumerate(arts):
        f = k == 1
        w, h = (80, 50) if f else (66, 42)
        y = 100 if f else 104
        card(im, fit(shot(p), w, h), xs[k], y, w, h, f)
    text(im, 86, 160, 'SAULES KAUJA 1236', C['silk'])
    text(im, 86, 171, 'A SPĒLĒT   SĀKT INFORMĀCIJA', C['dim'])
    text(im, 14, 190, 'LASĪTAVA', C['silk']); text(im, 68, 190, '6', C['dim'])
    covers = [('NĀVES ĒNĀ', 'BLAUMANIS', C['choc'], C['gold']), ('MĒRNIEKU LAIKI', 'KAUDZĪTES', C['latte'], C['choc']),
              ('LĀČPLĒSIS', 'PUMPURS', C['cable'], C['silk']), ('SPRĪDĪTIS', 'BRIGADERE', C['gold'], C['choc']),
              ('PĒRĻU ZVEJNIEKS', 'PORUKS', C['choc'], C['latte']), ('DIEVI', 'RAINIS', C['latte'], C['choc'])]
    for k, (t, a, g, ink) in enumerate(covers):
        b = book_cover(t, a, g, ink, seed=k).point(lambda v: int(v * .78))
        im.paste(b.crop((0, 0, 58, 38)), (14 + k * 64, 202))
    return rgb555(im)

def S3_detail():
    im, d = new()
    hero(im, shot('08-kaijas/docs/intro_dawn.png', (0, 40, 256, 210)), 64, 0, 170, dissolve=110, seed=6)
    topbar(im, 1)
    text(im, 14, 36, 'SPĒLE  NR. 08', C['gold'])
    text(im, 14, 52, 'CENTRĀLTIRGUS', C['silk'], 2)
    text(im, 14, 72, 'KAIJAS', C['silk'], 2)
    pad_icons(im, 14, 94, 2); text(im, 40, 94, 'PRET   DARBĪBA', C['halo'])
    for i, s in enumerate(['DIVAS KAIJAS CĪNĀS PAR', 'KEBABU ZEM TIRGUS', 'ANGĀRIEM. PIRMAIS LĪDZ', 'PIECIEM UZVAR.']):
        text(im, 14, 110 + i * 11, s, mix(C['silk'], C['black'], 0.2))
    y = 160
    button(im, 14, y, 'SPĒLĒT DIVATĀ', True, 'play', w=112)
    button(im, 132, y, 'VIENS PRET CPU', w=96)
    button(im, 234, y, 'KĀ SPĒLĒT', w=72)
    text(im, 14, 188, 'LĪDZĪGAS', C['silk'])
    for k, p in enumerate(['21-saules-kauja/docs/fight.png', '05-saluts/docs/' + 'title.png' if False else '24-rigas-fliperis/docs/table.png',
                           '26-siguldas-trase/docs/race.png', '16-hangars/docs/01-play.png', '29-bunkurs/docs/play1.png']):
        a = fit(shot(p), 66, 42).point(lambda v: int(v * .78))
        im.paste(a.crop((0, 0, 66, 40)), (14 + k * 72, 200))
    hintbar(im, [('cap', 'A', 'IZVĒLĒTIES'), ('cap', 'B', 'ATPAKAĻ')])
    return rgb555(im)

def S4_books():
    im, d = new()
    hero(im, sea_floe(), 64, 0, 150, seed=9)
    topbar(im, 2)
    text(im, 14, 36, 'TURPINĀT LASĪT', C['gold'])
    text(im, 14, 54, 'NĀVES ĒNĀ', C['silk'], 2)
    text(im, 14, 74, 'RŪDOLFS BLAUMANIS, 1899', mix(C['silk'], C['black'], 0.2))
    text(im, 14, 88, 'ZVEJNIEKI UZ LEDUS GABALA,', C['dim'])
    text(im, 14, 99, 'KO AIZNES JŪRĀ.', C['dim'])
    d.rectangle([14, 112, 134, 113], fill=C['cable']); llbar(im, 14, 112, 14 + int(120 * .34), 113, notch=False)
    text(im, 140, 110, '34 %', C['halo'])
    x = button(im, 14, 124, '3. NODAĻA', True, 'play') + 6
    button(im, x, 124, 'SATURS')
    text(im, 14, 158, 'LATVIEŠU KLASIKA', C['silk']); text(im, 116, 158, 'ILUSTRĒTA', C['dim'])
    covers = [('NĀVES ĒNĀ', 'BLAUMANIS', C['choc'], C['gold']), ('MĒRNIEKU LAIKI', 'KAUDZĪTES', C['latte'], C['choc']),
              ('LĀČPLĒSIS', 'PUMPURS', C['cable'], C['silk']), ('SPRĪDĪTIS', 'BRIGADERE', C['gold'], C['choc']),
              ('PĒRĻU ZVEJNIEKS', 'PORUKS', C['choc'], C['latte']), ('DIEVI', 'RAINIS', C['latte'], C['choc'])]
    for k, (t, a, g, ink) in enumerate(covers):
        x = 14 + k * 64
        card(im, book_cover(t, a, g, ink, seed=k), x, 170, 58, 78, k == 0)
    return rgb555(im)

def S5_tv():
    im, d = new()
    hero(im, studio(), 64, 0, 150, seed=4)
    topbar(im, 3)
    d.rectangle([14, 32, 14 + width('TIEŠRAIDE') + 7, 44], fill=C['gold']); text(im, 18, 35, 'TIEŠRAIDE', C['black'])
    text(im, 14, 54, 'R8 ZIŅAS', C['silk'], 2)
    text(im, 14, 74, 'KAIJA ATKAL PAŅĒMA KEBABU.', mix(C['silk'], C['black'], 0.2))
    text(im, 14, 85, 'LAIKS: SNIEGS VIDZEMĒ.', mix(C['silk'], C['black'], 0.2))
    # ticker along the hero's foot
    d.rectangle([0, 102, 319, 112], fill=C['choc']); d.line([0, 102, 319, 102], fill=C['gold'])
    text(im, 4, 105, '21:40  .  DAUGAVA AIZSALUSI  .  NOVUSS: RĪGA 3, VENTSPILS 2  .  LAIKS', C['latte'])
    x = button(im, 14, 124, 'SKATĪTIES', True, 'play') + 6
    button(im, x, 124, 'PROGRAMMA')
    text(im, 14, 158, 'KANĀLI', C['silk'])
    tiles = [(fit(studio(), 66, 42), 'R8 ZIŅAS'), (fit(late_show(), 66, 42), 'VĒLU VAKARĀ'), (None, 'SKROLIS'), (fit(teletext(), 66, 42), 'TELETEKSTS')]
    x = 14
    for k, (a, lab) in enumerate(tiles):
        if lab == 'SKROLIS':
            card(im, fit(feed(), 30, 52), x, 170, 30, 52, False); x += 36; continue
        card(im, a, x, 170, 66, 42, k == 0)
        x += 72
    text(im, 14, 218, 'R8 ZIŅAS', C['silk']); text(im, 66, 218, 'VISU DIENNAKTI', C['dim'])
    return rgb555(im)

def S6_pause():
    """IZVĒLE + SĀKT in a game: the game freezes behind a dim veil, one card, big rows."""
    im, d = new()
    g = shot('27-jurmalas-soseja/docs/drive.png')
    im.paste(g, (32, 0))
    im.paste(im.point(lambda v: int(v * 0.28)), (0, 0))
    panel(im, 70, 26, 250, 214, fill=C['black'], edge=C['cable'], cut=4)
    logo(im, 'riga8-cap12-gold', 82, 34)
    text(im, 150, 42, 'PAUZE', C['silk'], 2)
    text(im, 82, 62, 'JŪRMALAS ŠOSEJA', C['dim'])
    rows = ['TURPINĀT', 'SĀKT NO JAUNA', 'SAGLABĀT', 'IELĀDĒT', 'IESTATĪJUMI', 'UZ SĀKUMU']
    for k, r in enumerate(rows):
        y = 82 + k * 20
        if k == 0: llbar(im, 82, y - 5, 238, y + 11, notch=False)
        _plain(im, 92, y, r, C['black'] if k == 0 else C['silk'])
    d.line([82, 196, 238, 196], fill=C['cable'])
    text(im, 82, 202, 'LV', C['silk']); llbar(im, 82, 211, 93, 211, notch=False); text(im, 100, 202, 'EN', C['dim'])
    pad_icons(im, 214, 203, 2)
    hintbar(im, [('cap', 'A', 'IZVĒLĒTIES'), ('cap', 'B', 'TURPINĀT')], pads=None)
    return rgb555(im)

frames = [S0_ident(), S1_home(), S2_rows(), S3_detail(), S4_books(), S5_tv(), S6_pause()]
for i, f in enumerate(frames):
    f.resize((1280, 960), Image.NEAREST).save(f'stream-{i}.png')
save(frames, 'concept-stream.png',
     ['1 IESLĒGŠANA', '2 SĀKUMS: VARONIS + RINDAS', '3 FOKUSS RINDĀ: VARONIS SEKO', '4 SPĒLES LAPA', '5 LASĪTAVA', '6 TV', '7 PAUZE (IZVĒLE + SĀKT)'],
     title='RĪGA-8 IZKLAIDES SISTĒMA: STRAUMES SĀKUMLAPA')
