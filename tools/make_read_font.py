#!/usr/bin/env python3
"""Build pico_shared/riga8_read_font.h: the reading font of LASĪTAVA (the book reader).

    make_read_font.py [--specimen OUT.png] [--book BOOK.txt]

The menu's R8 pixel font has capitals only. Books need lower case, so this is a reading font
drawn to match it: the R8 capitals, digits and signs as they are (the brand pack's
r8_font_8x8 and r8_font_lv, read from pico_shared/riga8_brand.h), and a lower case drawn
here in the same square, one-pixel, sharp-cornered style.

The cell is 8 px wide at most and 12 rows tall, set at a 12 px line pitch:
    row  0      the capitals' macron and caron (R8's compact accents: the caron touches the cap)
    row  1      the small letters' caron, and the ģ's accent
    row  2      cap height and ascenders; the small letters' macron
    rows 4-8    x-height (5 rows: generous for 7-row capitals)
    rows 9-10   descenders (g j p q y) and the comma's tail
    rows 10-11  the cedilla of ķ ļ ņ and Ģ Ķ Ļ Ņ (R8's two-pixel comma, one row clear)
So nothing of a line reaches into the next one: the capitals' accents use row 0 only, which
no descender of the line above (rows 9-10) touches, and every small letter's accent sits
one row clear of its x-height.

Widths are proportional (advance = glyph width + TRACK px); the space is SPACE px.

Glyph codes (what the reader stores, one byte per letter):
    32..126   printable ASCII
    127       a dash: " - " in the text is set as space, this, space
    128..138  Ā Č Ē Ģ Ī Ķ Ļ Ņ Š Ū Ž
    139..149  ā č ē ģ ī ķ ļ ņ š ū ž
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BRAND_H = os.path.join(ROOT, "pico_shared", "riga8_brand.h")
OUT_H = os.path.join(ROOT, "pico_shared", "riga8_read_font.h")

ROWS = 12
TRACK = 2   # pixels between letters (2 reads better on a TV than 1: square letters stay apart)
SPACE = 4   # the word space's advance
LATVIAN = [0x100, 0x10C, 0x112, 0x122, 0x12A, 0x136, 0x13B, 0x145, 0x160, 0x16A, 0x17D]
DASH = 127
FIRST, LAST = 32, 149

# The lower case, rows 2..10 (ascender top to descender foot), '#' = ink.
LOWER = {
    "a": ["", "", "#####", "....#", "#####", "#...#", "#####"],
    "b": ["#....", "#....", "#####", "#...#", "#...#", "#...#", "#####"],
    "c": ["", "", "#####", "#....", "#....", "#....", "#####"],
    "d": ["....#", "....#", "#####", "#...#", "#...#", "#...#", "#####"],
    "e": ["", "", "#####", "#...#", "#####", "#....", "#####"],
    "f": [".###", ".#..", "####", ".#..", ".#..", ".#..", ".#.."],
    "g": ["", "", "#####", "#...#", "#...#", "#...#", "#####", "....#", "#####"],
    "h": ["#....", "#....", "#####", "#...#", "#...#", "#...#", "#...#"],
    "i": ["#", "", "#", "#", "#", "#", "#"],
    "j": ["..#", "", "..#", "..#", "..#", "..#", "..#", "..#", "###"],
    "k": ["#...", "#...", "#..#", "#.#.", "##..", "#.#.", "#..#"],
    "l": ["#.", "#.", "#.", "#.", "#.", "#.", "##"],
    "m": ["", "", "#######", "#..#..#", "#..#..#", "#..#..#", "#..#..#"],
    "n": ["", "", "#####", "#...#", "#...#", "#...#", "#...#"],
    "o": ["", "", "#####", "#...#", "#...#", "#...#", "#####"],
    "p": ["", "", "#####", "#...#", "#...#", "#...#", "#####", "#....", "#...."],
    "q": ["", "", "#####", "#...#", "#...#", "#...#", "#####", "....#", "....#"],
    "r": ["", "", "####", "#...", "#...", "#...", "#..."],
    "s": ["", "", "#####", "#....", "#####", "....#", "#####"],
    "t": ["", ".#..", "####", ".#..", ".#..", ".#..", ".###"],
    "u": ["", "", "#...#", "#...#", "#...#", "#...#", "#####"],
    "v": ["", "", "#...#", "#...#", ".#.#.", ".#.#.", "..#.."],
    "w": ["", "", "#..#..#", "#..#..#", "#..#..#", "#..#..#", "#######"],
    "x": ["", "", "#...#", ".#.#.", "..#..", ".#.#.", "#...#"],
    "y": ["", "", "#...#", "#...#", "#...#", "#...#", "#####", "....#", "#####"],
    "z": ["", "", "#####", "...#.", "..#..", ".#...", "#####"],
}

# Signs redrawn for running text (rows 2..10): the R8 ones sit inside the cap height.
SIGNS = {
    ".": ["", "", "", "", "", "", "#"],
    ",": ["", "", "", "", "", "", ".#", ".#", "#."],
    ";": ["", "", "", ".#", "", "", ".#", ".#", "#."],
    ":": ["", "", "", "#", "", "", "#"],
    "!": ["#", "#", "#", "#", "#", "", "#"],
    "'": ["#", "#"],
    '"': ["#.#", "#.#"],
    "(": [".#", "#.", "#.", "#.", "#.", "#.", "#.", ".#"],
    ")": ["#.", ".#", ".#", ".#", ".#", ".#", ".#", "#."],
    "-": ["", "", "", "", "###"],
    "_": ["", "", "", "", "", "", "", "", "#####"],
}


def read_r8():
    src = open(BRAND_H, encoding="utf-8").read()
    m = re.search(r"r8_font_8x8\[95 \* 8\] = \{(.*?)\};", src, re.S)
    ascii_ = [int(v) for v in re.findall(r"\d+", m.group(1))]
    m = re.search(r"r8_font_lv\[R8_FONT_LV_COUNT \* R8_FONT_LV_ROWS\] = \{(.*?)\};", src, re.S)
    lv = [int(v) for v in re.findall(r"\d+", re.sub(r"//.*", "", m.group(1)))]
    return ascii_, lv


def bits_to_rows(bits, x0=1, w=5):
    """An R8 glyph row (bits 1..5) to a '#' string of width w"""
    return "".join("#" if bits >> (x0 + i) & 1 else "." for i in range(w))


def trim(rows):
    """Cut empty columns on both sides; keep a width of at least 1"""
    w = max(len(r) for r in rows)
    rows = [r.ljust(w, ".") for r in rows]
    used = [x for x in range(w) if any(r[x] == "#" for r in rows)]
    if not used:
        return rows
    a, b = used[0], used[-1]
    return [r[a:b + 1] for r in rows]


def from_body(body, top=2):
    """rows top.. given; pad to ROWS"""
    w = max([len(r) for r in body] + [1])
    rows = ["." * w] * ROWS
    for i, r in enumerate(body):
        rows[top + i] = (r or "").ljust(w, ".")
    return rows


def put(rows, y, s, x):
    r = list(rows[y])
    for i, ch in enumerate(s):
        if ch == "#":
            r[x + i] = "#"
    rows[y] = "".join(r)


def build():
    r8, r8lv = read_r8()
    glyphs = {}
    for c in range(32, 127):
        ch = chr(c)
        if ch in LOWER:
            g = from_body(LOWER[ch])
        elif ch in SIGNS:
            g = from_body(SIGNS[ch])
        elif ch == " ":
            g = ["." * SPACE] * ROWS
        else:
            # R8 as it is: rows 0-6 of its cell are rows 2-8 here
            body = [bits_to_rows(r8[(c - 32) + r * 95]) for r in range(7)]
            g = trim(from_body(body))
        if ch != " ":
            g = trim(g)
        glyphs[c] = g
    # the dash: " - " in running text
    glyphs[DASH] = from_body(["", "", "", "", "#####"])
    # Latvian capitals: R8's own (rows 0-1 accent, 2-8 letter, 9-11 below)
    for k, cp in enumerate(LATVIAN):
        rows = [bits_to_rows(r8lv[k * 12 + r]) for r in range(12)]
        glyphs[128 + k] = trim(rows)
    # Latvian small letters: the base letter with its accent
    bases = {0x100: "a", 0x10C: "c", 0x112: "e", 0x122: "g", 0x12A: "i", 0x136: "k", 0x13B: "l", 0x145: "n",
             0x160: "s", 0x16A: "u", 0x17D: "z"}
    for k, cp in enumerate(LATVIAN):
        b = bases[cp]
        if b == "i":
            g = from_body(["###", "", ".#.", ".#.", ".#.", ".#.", ".#."])
        else:
            g = list(glyphs[ord(b)])
            w = len(g[0])
            mid = (w - 1) // 2
            if cp in (0x100, 0x112, 0x16A):       # macron, row 2
                put(g, 2, "###", mid - 1)
            elif cp in (0x10C, 0x160, 0x17D):     # caron, rows 1-2
                put(g, 1, "#.#", mid - 1)
                put(g, 2, "#", mid)
            elif cp == 0x122:                     # ģ: a turned comma above, rows 1-2
                put(g, 1, "#", mid + 1)
                put(g, 2, "#", mid)
            else:                                 # ķ ļ ņ: R8's comma, rows 10-11
                cx = {0x136: 1, 0x13B: 0, 0x145: mid}[cp]
                put(g, 10, "#", cx)
                put(g, 11, "#", cx)
        glyphs[139 + k] = g
    return glyphs


def advance(c, g):
    if c == 32:
        return SPACE
    return len(g[0]) + TRACK


def write_header(glyphs):
    n = LAST - FIRST + 1
    out = []
    out.append("// GENERATED by tools/make_read_font.py: the reading font of LASĪTAVA. Edit the script, not this file.")
    out.append("// The R8 capitals, digits and signs with a lower case drawn to match, proportional, 12 rows per glyph")
    out.append("// (see the script for the rows). Codes: 32..126 ASCII, 127 the dash, 128..138 ĀČĒĢĪĶĻŅŠŪŽ,")
    out.append("// 139..149 āčēģīķļņšūž. Row bits: bit 0 = the leftmost pixel.")
    out.append("#pragma once")
    out.append("#include <stdint.h>")
    out.append("")
    out.append("#define R8R_FIRST %d" % FIRST)
    out.append("#define R8R_COUNT %d" % n)
    out.append("#define R8R_ROWS %d" % ROWS)
    out.append("#define R8R_DASH %d" % DASH)
    out.append("#define R8R_LV_CAPS 128")
    out.append("#define R8R_LV_SMALL 139")
    out.append("#define R8R_SPACE %d // the word space's advance" % SPACE)
    out.append("#define R8R_TRACK %d // pixels after each letter (in its advance)" % TRACK)
    out.append("// the Latvian letters' code points, capitals (the small letter is the next code point)")
    out.append("static const uint16_t r8r_latvian[11] = {%s};" % ", ".join("0x%03X" % c for c in LATVIAN))
    out.append("// advance of each glyph in pixels (the glyph and the space after it)")
    adv = [advance(c, glyphs[c]) for c in range(FIRST, LAST + 1)]
    out.append("static const uint8_t r8r_advance[R8R_COUNT] = {")
    for i in range(0, n, 24):
        out.append("    " + ", ".join(str(a) for a in adv[i:i + 24]) + ",")
    out.append("};")
    out.append("static const uint8_t r8r_rows[R8R_COUNT][R8R_ROWS] = {")
    for c in range(FIRST, LAST + 1):
        g = glyphs[c]
        vals = []
        for r in range(ROWS):
            v = 0
            for x, ch in enumerate(g[r]):
                if ch == "#":
                    v |= 1 << x
            vals.append(v)
        label = chr(c) if 33 <= c < 127 else ("space" if c == 32 else ("dash" if c == DASH else
                 chr(LATVIAN[(c - 128) % 11] + (1 if c >= 139 else 0))))
        if label == "\\":
            label = "backslash" # a backslash would continue the comment onto the next row
        out.append("    {%s}, // %s" % (", ".join("%3d" % v for v in vals), label))
    out.append("};")
    open(OUT_H, "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")


# ---------------------------------------------------------------- specimen
def encode(text):
    """UTF-8 text to glyph codes, as the reader does (riga8reader.cpp encode)"""
    out = []
    text = text.replace(" - ", " \x7f ").replace("—", "\x7f").replace("–", "\x7f")
    for ch in text:
        c = ord(ch)
        if 32 <= c <= 127:
            out.append(c)
        elif c in LATVIAN:
            out.append(128 + LATVIAN.index(c))
        elif c - 1 in LATVIAN:
            out.append(139 + LATVIAN.index(c - 1))
        elif ch in "“”„«»":
            out.append(ord('"'))
        elif ch in "‘’":
            out.append(ord("'"))
        else:
            out.append(ord("?"))
    return out


def specimen(glyphs, path, book):
    from PIL import Image, ImageDraw
    INK = (239, 238, 232)
    GROUND = (17, 17, 18)
    DIM = (138, 141, 146)
    W, H = 320, 240

    def draw_codes(im, x, y, codes, col):
        px = im.load()
        for c in codes:
            g = glyphs[c]
            for r in range(ROWS):
                for i, ch in enumerate(g[r]):
                    if ch == "#" and 0 <= x + i < im.width and 0 <= y + r < im.height:
                        px[x + i, y + r] = col
            x += advance(c, g)
        return x

    def width(codes):
        return sum(advance(c, glyphs[c]) for c in codes)

    # 1: every glyph, in a grid with cell lines
    cols = 20
    n = LAST - FIRST + 1
    cw, ch = 12, 16
    grid = Image.new("RGB", (cols * cw + 4, ((n + cols - 1) // cols) * ch + 4), GROUND)
    d = ImageDraw.Draw(grid)
    for i, c in enumerate(range(FIRST, LAST + 1)):
        x, y = 2 + (i % cols) * cw, 2 + (i // cols) * ch
        d.rectangle([x, y, x + 9, y + ROWS - 1], outline=(40, 40, 48))
        d.line([x + 1, y + 9, x + 8, y + 9], fill=(48, 36, 30))  # the row under the baseline
        draw_codes(grid, x + 1, y, [c], INK)
    # 2: a page as the reader sets it: 288 px lines, 12 px pitch
    page = Image.new("RGB", (W, H), GROUND)
    text = ("Arvien vēl pūta austruma vakara vējš, un arvien vēl milzīgais ledus gabals peldēja tālāk un "
            "tālāk jūrā iekšā. Uz ledus gabala atradās četrpadsmit zvejnieki un divi zirgi.")
    if book:
        body = open(book, encoding="utf-8").read().split("\n\n")
        paras = [p.replace("\n", " ") for p in body if p and not p.startswith(("##", "@", "title:"))]
        text = " \n".join(paras[:6])
    x0, x1, y = 16, 304, 20
    for para in text.split(" \n"):
        words = para.split(" ")
        line, first = [], True
        for w in words:
            cand = line + [w]
            ind = 10 if first else 0
            if width(encode(" ".join(cand))) + ind > x1 - x0 and line:
                draw_codes(page, x0 + ind, y, encode(" ".join(line)), INK)
                y += 12
                line, first = [w], False
            else:
                line = cand
        if line:
            draw_codes(page, x0 + (10 if first else 0), y, encode(" ".join(line)), INK)
            y += 12
        if y > 210:
            break
    # 3: the alphabet and the tricky pairs
    sample = Image.new("RGB", (W, 120), GROUND)
    lines = ["ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789",
             "abcdefghijklmnopqrstuvwxyz .,;:!?\"'()-",
             "ĀČĒĢĪĶĻŅŠŪŽ āčēģīķļņšūž",
             "Ģīmji, ļaudis, ņirgāšanās, ķēķis - šķūnī",
             "il1I rn m cl d ll ill Illinois 0Oo",
             "\"Nē - nu tad jā!\" Kārlēns iesaucās.",
             "Ūdens jau nu gan ir salts, bet es domāju.",
             "ŠĶŪNĪ ŽĒLĪGI ĢĪMJI ĻAUDIS ŅEM ČŪSKU"]
    for i, s in enumerate(lines):
        draw_codes(sample, 8, 4 + i * 14, encode(s), INK)
    # left: a page as the reader sets it (3x); right: sample lines over every glyph (3x)
    right_h = 360 + 4 + grid.height * 3
    sheet = Image.new("RGB", (W * 3 + 8 + max(W * 3, grid.width * 3) + 4, max(H * 3, right_h) + 8), (60, 60, 64))
    sheet.paste(page.resize((W * 3, H * 3), Image.NEAREST), (4, 4))
    sheet.paste(sample.resize((W * 3, 360), Image.NEAREST), (W * 3 + 8, 4))
    sheet.paste(grid.resize((grid.width * 3, grid.height * 3), Image.NEAREST), (W * 3 + 8, 368))
    sheet.save(path)
    print("specimen:", path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--specimen")
    ap.add_argument("--book")
    a = ap.parse_args()
    glyphs = build()
    for c, g in glyphs.items():
        assert len(g) == ROWS, (c, len(g))
        assert len(g[0]) <= 8, (chr(c), len(g[0]))
        assert all(len(r) == len(g[0]) for r in g), chr(c)
    write_header(glyphs)
    print("wrote", OUT_H)
    if a.specimen:
        specimen(glyphs, a.specimen, a.book)


if __name__ == "__main__":
    main()
