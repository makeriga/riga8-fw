#!/usr/bin/env python3
"""A stand-in SD card for covers_host: fake ROMs in /roms with metadata in the standard
layout (METADATA.md), box art cut from the riga8-games screenshots.

    make_test_card.py GAMES_REPO CARD_DIR
"""
import os
import random
import struct
import sys
import zlib

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "tools"))
import r8meta  # noqa: E402  (write_r8m, rgb555, fit)

GAMES = [
    ("02-riga-type", "RĪGA-TYPE", "Side-scrolling shooter over Rīga", "Shooter", "1-2",
     "Fly a tram-sized starfighter down the Daugava, through the Central Market and out over Jūrmala.\n\n"
     "Five stages, each with its own boss: the market gull, the rent collector and worse. Power-ups stack into "
     "a wall of bullets; lose a life and you lose them all. Two players can fly together, sharing the screen and the score."),
    ("01-sprotu-karba", "ŠPROTU KĀRBA", "Falling-block puzzle in a sprat tin", "Puzzle", "1-2",
     "Every block is a sprat, and its colour is the way it faces: gold fish look left, smoked fish look right. "
     "Rotate a piece and the whole piece turns round.\n\nFill a row with fish that all face one way for a Perfect Tin: "
     "big points, and one row of the rising oil drains away. Versus mode pours oil into your rival's tin."),
    ("03-pirma-egle", "PIRMĀ EGLE 1510", "", "Party", "1-2", "A short one."),
    ("09-egle-pari-ielai", "EGLE PĀRI IELAI", "Get the tree across the street", "Action", "1", ""),
]


def first_shot(gdir):
    d = os.path.join(gdir, "docs")
    for name in ("title.png", "overview.png"):
        if os.path.exists(os.path.join(d, name)):
            return Image.open(os.path.join(d, name)).convert("RGB")
    pngs = sorted(p for p in os.listdir(d) if p.endswith(".png")) if os.path.isdir(d) else []
    return Image.open(os.path.join(d, pngs[0])).convert("RGB") if pngs else None


def box(shot, name):
    """A quick 160 x 216 box: band, screenshot, name."""
    img = Image.new("RGB", (160, 216), (40, 10, 70))
    dr = ImageDraw.Draw(img)
    for y in range(216):
        dr.line([(0, y), (159, y)], fill=(40 + y // 3, 10, 70 + y // 4))
    dr.rectangle([0, 0, 159, 18], fill=(255, 70, 160))
    dr.text((6, 4), "RIGA-8", fill=(255, 255, 255))
    if shot:
        s = shot.crop((0, 0, 256, 240)).resize((144, 135))
        img.paste(s, (8, 26))
    dr.text((8, 170), name.encode("ascii", "replace").decode(), fill=(255, 240, 200))
    dr.text((8, 196), "MAKE RIGA", fill=(160, 220, 255))
    return img


def main():
    repo, card = sys.argv[1], sys.argv[2]
    roms = os.path.join(card, "roms")
    os.makedirs(roms, exist_ok=True)
    meta = os.path.join(card, "metadata", "NES")
    rnd = random.Random(8)
    for i, (gid, name, tag, genre, players, desc) in enumerate(GAMES):
        body = bytes(rnd.getrandbits(8) for _ in range(40960 + i * 977))
        rom = b"NES\x1a" + bytes(12) + body
        open(os.path.join(roms, gid + ".nes"), "wb").write(rom)
        crc = "%08X" % (zlib.crc32(body) & 0xFFFFFFFF)
        c = crc[0]
        if i == 3:
            continue  # no metadata at all
        os.makedirs(os.path.join(meta, "descr", c), exist_ok=True)
        tags = f"<name>{name}</name>\n<genre>{genre}</genre>\n<players>{players}</players>\n"
        tags += "<releasedate>20260301T000000</releasedate>\n<developer>MAKE RIGA</developer>\n<publisher>MAKE RIGA</publisher>\n"
        if tag:
            tags += f"<tagline>{tag}</tagline>\n"
        if i == 0:
            tags += "<rating>0.7</rating>\n"
        tags += f"<desc>{desc.replace('&', '&amp;')}</desc>\n"
        open(os.path.join(meta, "descr", c, crc + ".txt"), "w", encoding="utf-8").write(tags)
        shot = first_shot(os.path.join(repo, "games", gid))
        if i != 2:  # 03: text only
            os.makedirs(os.path.join(meta, "images", "160", c), exist_ok=True)
            art = box(shot, name)
            with open(os.path.join(meta, "images", "160", c, crc + ".555"), "wb") as f:
                f.write(struct.pack("<HH", *art.size) + r8meta.rgb555(art))
        if i == 0 and shot:
            os.makedirs(os.path.join(meta, "video", c), exist_ok=True)
            d = os.path.join(repo, "games", gid, "docs")
            frames = [r8meta.fit(Image.open(os.path.join(d, p)).convert("RGB").crop((0, 0, 256, 240)), 128, 120)
                      for p in ("title.png", "tirgus.png", "daugava.png", "boss.png") if os.path.exists(os.path.join(d, p))]
            r8meta.write_r8m(os.path.join(meta, "video", c, crc + ".r8m"), r8meta.fit(shot, 64, 60), frames, 150, True)
        print(gid, crc)


if __name__ == "__main__":
    main()
