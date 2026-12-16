#!/usr/bin/env python3
"""A stand-in SD card for covers_host and home_host: one fake ROM per riga8-games game in
/roms/NES, with the game's real metadata in the standard layout (METADATA.md), built by
riga8-games' own tools/metadata.py from its metadata.txt files and screenshots.

    make_test_card.py GAMES_REPO CARD_DIR [--recent N] [--music] [--books] [--tv]
                      [--games NN-name ...]

The ROMs are random bytes (the CRC is all the console needs to find the metadata). A few
games are left incomplete on purpose, to show the fallbacks:
    03-pirma-egle   no hero picture       (the hero comes from the preview's first frame)
    05-saluts       no hero, no preview   (the hero is cut from the box art)
    07-trolejbuss   text only             (the hero is generated)
    zz-homebrew.nes no metadata at all    (only in VISAS SPĒLES)
--recent N writes /recent_NES.txt with the first N games (TURPINĀT); --music puts two short
songs in /music (the MŪZIKA row).

--books: LASĪTAVA. riga8-games' books (books/<slug>/book.txt) go to /books/<slug>/ with their
drawn plates converted to .555 (book555.py; the plates not drawn yet are missing, which the
reader skips), plus a short test book of our own, "proba", with a cover.555 (raw, no size
header) and a plate between paragraphs that does not exist.
--tv: two TV channels in /tv (random bytes like the games) with metadata (shelf: tv): "rtv"
with a hero picture, "kino" with none (generated).

riga8-games' own TV channels (tv/NAME/, shelf: tv) always go to /tv, as `make dist` puts them.

--clean: a card as shipped, for screen captures: every game complete (none stripped), no
zz-homebrew.nes, no test book "proba", no made-up channels (only riga8-games' own).
"""
import argparse
import glob
import math
import shutil
import os
import random
import struct
import sys
import wave
import zlib

NO_HERO = {"03-pirma-egle", "05-saluts", "07-trolejbuss"}
NO_PREVIEW = {"05-saluts", "07-trolejbuss"}
NO_ART = {"07-trolejbuss"}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("repo")
    ap.add_argument("card")
    ap.add_argument("--recent", type=int, default=0)
    ap.add_argument("--music", action="store_true")
    ap.add_argument("--books", action="store_true")
    ap.add_argument("--tv", action="store_true")
    ap.add_argument("--games", nargs="*")
    ap.add_argument("--clean", action="store_true")
    a = ap.parse_args()
    if a.clean:
        NO_HERO.clear()
        NO_PREVIEW.clear()
        NO_ART.clear()
    sys.path.insert(0, os.path.join(os.path.abspath(a.repo), "tools"))
    import metadata as md  # noqa: E402  (riga8-games/tools/metadata.py)

    roms = os.path.join(a.card, "roms", "NES")
    os.makedirs(roms, exist_ok=True)
    out_root = os.path.join(a.card, "metadata", "NES")
    rnd = random.Random(8)
    recent = []
    for i, gdir in enumerate(md.game_dirs(a.games)):
        slug = os.path.basename(gdir)
        body = bytes(rnd.getrandbits(8) for _ in range(24576 + i * 977))
        is_tv = os.path.basename(os.path.dirname(os.path.abspath(gdir))) == "tv"
        folder = os.path.join(a.card, "tv") if is_tv else roms
        os.makedirs(folder, exist_ok=True)
        rom = os.path.join(folder, slug + ".nes")
        open(rom, "wb").write(b"NES\x1a" + bytes(12) + body)
        crc = "%08X" % (zlib.crc32(body) & 0xFFFFFFFF)
        c = crc[0]
        if len(recent) < a.recent and not is_tv:
            recent.append("NES|%s|%X|/roms/NES/%s.nes" % (crc, len(body) + 16, slug))
        meta, desc, _ = md.parse_meta(os.path.join(gdir, "metadata.txt"))
        p = {k: os.path.join(out_root, sub, c, crc + ext) for k, sub, ext in
             (("txt", "descr", ".txt"), ("555", "images/160", ".555"),
              ("r8m", "video", ".r8m"), ("hero", "images/hero", ".555"))}
        for f in p.values():
            os.makedirs(os.path.dirname(f), exist_ok=True)
        with open(p["txt"], "w", encoding="utf-8", newline="\n") as f:
            f.write(md.descr_text(meta, desc))
        shots = md.game_shots(gdir)
        title = md.title_shot(gdir, meta, shots, None)
        if slug not in NO_ART:
            cover, _ = md.cover_for(gdir, meta["name"], title)
            open(p["555"], "wb").write(md.pack16(cover, 5))
        if slug not in NO_HERO:
            hero = md.hero_for(gdir, meta, shots, title, None)
            if hero is not None:
                open(p["hero"], "wb").write(md.pack16(hero, 5))
        if slug not in NO_PREVIEW:
            frames = md.slides(gdir, meta, shots, md.named_title(shots) or title)
            if frames:
                md.write_r8m(p["r8m"], md.named_title(shots) or title or frames[0], frames,
                             round(md.SLIDE_HOLD * 60), True)
        print(slug, crc)
    if not a.games and not a.clean:
        body = bytes(rnd.getrandbits(8) for _ in range(16384))
        open(os.path.join(roms, "zz-homebrew.nes"), "wb").write(b"NES\x1a" + bytes(12) + body)
    if recent:
        with open(os.path.join(a.card, "recent_NES.txt"), "w", newline="\n") as f:
            f.write("#PICORECENT1\n" + "\n".join(recent) + "\n")
    if a.music:
        mdir = os.path.join(a.card, "music")
        os.makedirs(mdir, exist_ok=True)
        for name, hz in (("Rigas vakars.wav", 440.0), ("Daugava.wav", 330.0)):
            with wave.open(os.path.join(mdir, name), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(22050)
                w.writeframes(b"".join(struct.pack("<h", int(4000 * math.sin(2 * math.pi * hz * t / 22050)))
                                       for t in range(22050)))


    if a.books:
        make_books(a.repo, a.card, not a.clean)
    if a.tv and not a.clean:
        make_tv(a.card, md, rnd)


PROBA = """title: JŪRAS MALĀ
author: Testa Autors
year: 2026
language: lv
source: hosttest/covers/make_test_card.py (a test book, not literature)

## 1. RĪTS
@plate rits

Saule cēlās pār kāpām, un jūra bija gluda kā galds. Vecais zvejnieks Ādams nolika airus laivā un paskatījās uz debesīm - mākoņu nebija.

"Šodien būs labs loms," viņš sacīja zēnam. "Ņem tīklus un nāc."

Zēns paķēra tīklus, un abi stūma laivu ūdenī. Viļņi šļakstēja pret laivas sāniem, ķīri kliedza virs galvām, un krasts lēnām attālinājās.

@plate nav-tadas-bildes

Pēc stundas krasts bija tikai šaura, zila svītra. Ādams izmeta enkuru un sāka laist tīklus.

## 2. VAKARS

Vakarā viņi atgriezās ar pilnu laivu. Ciemā sagaidīja sievas un bērni, un visi palīdzēja nest zivis uz šķūni.

"Nu, ko es teicu?" Ādams smējās. "Jūra šodien bija dāsna."

Zēns bija noguris, bet laimīgs. Viņš apsēdās uz laivas malas un skatījās, kā saule nogrimst jūrā, sarkana kā ogle.

## 3. NAKTS

Naktī vējš pagriezās uz ziemeļiem. Logi drebēja, un jūra rūca aiz kāpām. Zēns gulēja un sapņoja par zivīm, kas lido pa gaisu kā putni.
"""


def make_books(repo, card, proba=True):
    """/books: riga8-games' books (their drawn plates as .555) and the test book "proba"."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import book555  # noqa: E402
    from PIL import Image, ImageDraw  # noqa: E402
    first_plate = None
    for src in sorted(glob.glob(os.path.join(repo, "books", "*", "book.txt"))):
        slug = os.path.basename(os.path.dirname(src))
        dst = os.path.join(card, "books", slug)
        os.makedirs(os.path.join(dst, "plates"), exist_ok=True)
        shutil.copyfile(src, os.path.join(dst, "book.txt"))
        for png in sorted(glob.glob(os.path.join(os.path.dirname(src), "plates", "*.png"))):
            name = os.path.splitext(os.path.basename(png))[0]
            open(os.path.join(dst, "plates", name + ".555"), "wb").write(book555.to_555(Image.open(png)))
            first_plate = first_plate or png
        print("book", slug)
    if not proba:
        return
    dst = os.path.join(card, "books", "proba")
    os.makedirs(os.path.join(dst, "plates"), exist_ok=True)
    with open(os.path.join(dst, "book.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(PROBA)
    # its opening plate and its cover: a sea at dawn
    img = Image.new("RGB", (256, 144))
    d = ImageDraw.Draw(img)
    for y in range(144):
        t = y / 143
        c = (int(40 + 200 * (1 - t) * (y < 80)), int(60 + 90 * (1 - t)), int(110 + 80 * t)) if y < 80 else (20, 50 + y // 3, 110)
        d.line([(0, y), (255, y)], fill=c)
    d.ellipse([168, 52, 208, 92], fill=(255, 214, 120))
    d.rectangle([0, 80, 255, 143], fill=(18, 52, 98))
    d.polygon([(40, 112), (110, 112), (98, 124), (52, 124)], fill=(92, 58, 36))
    open(os.path.join(dst, "plates", "rits.555"), "wb").write(book555.to_555(img))
    cover = img.copy()
    ImageDraw.Draw(cover).rectangle([0, 0, 255, 30], fill=(56, 36, 24))
    open(os.path.join(dst, "cover.555"), "wb").write(book555.to_555(cover, header=False))
    print("book proba")


def make_tv(card, md, rnd):
    """/tv: two channels, keyed by CRC like the games, shelf tv."""
    tv = os.path.join(card, "tv")
    os.makedirs(tv, exist_ok=True)
    out_root = os.path.join(card, "metadata", "NES")
    from PIL import Image, ImageDraw  # noqa: E402
    for slug, name, tag_lv, tag_en, hero in (
            ("rtv", "RĪGAS TELEVĪZIJA", "Ziņas, laika ziņas un mūzika no rīta līdz vakaram.",
             "News, weather and music from morning to night.", True),
            ("kino", "KINO KANĀLS", "Vecas filmas visu nakti.", "Old films all night long.", False)):
        body = bytes(rnd.getrandbits(8) for _ in range(20480 + len(slug) * 333))
        open(os.path.join(tv, slug + ".nes"), "wb").write(b"NES\x1a" + bytes(12) + body)
        crc = "%08X" % (zlib.crc32(body) & 0xFFFFFFFF)
        txt = os.path.join(out_root, "descr", crc[0], crc + ".txt")
        os.makedirs(os.path.dirname(txt), exist_ok=True)
        meta = {"name": name, "tagline": tag_en, "tagline-lv": tag_lv, "shelf": "tv", "players": "1"}
        with open(txt, "w", encoding="utf-8", newline="\n") as f:
            f.write(md.descr_text(meta, ""))
        if hero:
            img = Image.new("RGB", (256, 144), (10, 10, 30))
            d = ImageDraw.Draw(img)
            bars = [(192, 192, 192), (192, 192, 0), (0, 192, 192), (0, 192, 0), (192, 0, 192), (192, 0, 0), (0, 0, 192)]
            for i, c in enumerate(bars):
                d.rectangle([i * 256 // 7, 0, (i + 1) * 256 // 7, 100], fill=c)
            d.rectangle([0, 100, 255, 143], fill=(20, 20, 40))
            d.ellipse([98, 30, 158, 90], outline=(255, 255, 255), width=3)
            p = os.path.join(out_root, "images", "hero", crc[0], crc + ".555")
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, "wb").write(md.pack16(img, 5))
        print("tv", slug, crc)


if __name__ == "__main__":
    main()
