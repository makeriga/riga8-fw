#!/usr/bin/env python3
"""A stand-in SD card for covers_host and home_host: one fake ROM per riga8-games game in
/roms/NES, with the game's real metadata in the standard layout (METADATA.md), built by
riga8-games' own tools/metadata.py from its metadata.txt files and screenshots.

    make_test_card.py GAMES_REPO CARD_DIR [--recent N] [--music] [--games NN-name ...]

The ROMs are random bytes (the CRC is all the console needs to find the metadata). A few
games are left incomplete on purpose, to show the fallbacks:
    03-pirma-egle   no hero picture       (the hero comes from the preview's first frame)
    05-saluts       no hero, no preview   (the hero is cut from the box art)
    07-trolejbuss   text only             (the hero is generated)
    zz-homebrew.nes no metadata at all    (only in VISAS SPĒLES)
--recent N writes /recent_NES.txt with the first N games (TURPINĀT); --music puts two short
songs in /music (the MŪZIKA row).
"""
import argparse
import math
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
    ap.add_argument("--games", nargs="*")
    a = ap.parse_args()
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
        rom = os.path.join(roms, slug + ".nes")
        open(rom, "wb").write(b"NES\x1a" + bytes(12) + body)
        crc = "%08X" % (zlib.crc32(body) & 0xFFFFFFFF)
        c = crc[0]
        if len(recent) < a.recent:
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
    if not a.games:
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


if __name__ == "__main__":
    main()
