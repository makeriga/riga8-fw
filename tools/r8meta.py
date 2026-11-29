#!/usr/bin/env python3
"""RĪGA-8 game metadata: the card the cover browser shows for each game.

Every game on the SD card can have two files next to its ROM, named like the ROM
(the browser also matches names that differ only in case, accents and punctuation):

    Saluts.nes      the game
    Saluts.txt      text: title, tagline, players, year, genre, author, then the blurb
    Saluts.r8m      pictures: a cover thumbnail and a looping preview (clip or slideshow)

.txt (UTF-8, Latvian capitals are drawn with their accents):

    title: SALŪTS!
    tagline: New Year fireworks arena
    players: 1-4
    year: 2026
    genre: Party
    author: RĪGA-8 homebrew

    Free text from the first blank line on: the blurb. About 200 characters show.

.r8m (little endian, pixels RGB555 like the console's frame buffer: r<<10 | g<<5 | b):

    0   4  magic "R8M1"
    4   2  preview width (128)          6  2  preview height (120)
    8   2  preview frame count          10 2  ticks per frame (1/60 s)
    12  1  flags: bit 0 = cross-fade between frames (slideshows)
    13  1  reserved                     14 2  thumbnail width (64)
    16  2  thumbnail height (60)        18 14 reserved, zero
    32     thumbnail pixels, then the preview frames one after the other

Commands:

    r8meta.py game OUT_DIR NAME --title ... [--tagline ...] [--players 1-2] [--year 2026]
              [--genre ...] [--author ...] [--blurb ...] [--thumb IMG]
              [--shots IMG ...] [--hold 2.5] | [--clip GIF/MP4/DIR] [--fps 10] [--seconds 4]
        One game. NAME is the ROM's file name without extension. Shots are screenshots
        (256x240, or contact sheets of them, which are split); a clip is a GIF, a video
        (needs ffmpeg on PATH) or a folder of PNG frames.

    r8meta.py record ROM OUT_DIR [--start 300] [--seconds 4] [--fps 10] [--script "..."]
        Record a gameplay clip from a ROM's attract mode with the cynes emulator
        (pip install cynes): PNG frames into OUT_DIR, for --clip. --script presses
        buttons like the games repo's qa/harness/shoot.py ("60:START 61:").

    r8meta.py riga8-games REPO OUT_DIR [--roms DIR] [--record]
        Cards for every game in the riga-8-games repository, from each game's README
        (title, first paragraph) and its screenshots, and the players/tagline in the
        top README's table. With --roms, files are named after the matching ROMs in
        DIR; with --record (and built ROMs in --roms), the preview is a recorded clip
        instead of a slideshow.

    r8meta.py show FILE.r8m [PNG]
        Print the header and write a contact sheet of the thumbnail and frames.
"""
import argparse
import glob
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unicodedata

from PIL import Image, ImageSequence

PREVIEW_W, PREVIEW_H = 128, 120
THUMB_W, THUMB_H = 64, 60
MAX_FRAMES = 64
FLAG_XFADE = 1
NES_W, NES_H = 256, 240


# ------------------------------------------------------------------ images
def rgb555(img):
    img = img.convert("RGB")
    raw = img.tobytes()
    out = bytearray(len(raw) // 3 * 2)
    for i in range(0, len(raw), 3):
        v = ((raw[i] >> 3) << 10) | ((raw[i + 1] >> 3) << 5) | (raw[i + 2] >> 3)
        struct.pack_into("<H", out, i // 3 * 2, v)
    return bytes(out)


def fit(img, w, h):
    """Crop to w:h around the centre, then scale. An exact 2x or 4x of a NES frame is box
    filtered (keeps the pixel art clean), anything else Lanczos."""
    img = img.convert("RGB")
    sw, sh = img.size
    if sw * h != sh * w:
        if sw * h > sh * w:
            nw = sh * w // h
            x0 = (sw - nw) // 2
            img = img.crop((x0, 0, x0 + nw, sh))
        else:
            nh = sw * h // w
            y0 = (sh - nh) // 2
            img = img.crop((0, y0, sw, y0 + nh))
    sw, sh = img.size
    if sw % w == 0 and sh % h == 0 and sw // w == sh // h:
        return img.reduce(sw // w)
    return img.resize((w, h), Image.LANCZOS)


def split_sheet(img):
    """A contact sheet of 256x240 shots with even gaps -> the shots. Anything else -> [img]."""
    w, h = img.size

    def tiles(total, size):
        for gap in range(0, 33):
            for n in range(1, 9):
                if n * size + (n - 1) * gap == total:
                    return n, gap
        return None

    tx, ty = tiles(w, NES_W), tiles(h, NES_H)
    if not tx or not ty or (tx[0] == 1 and ty[0] == 1):
        return [img]
    out = []
    for j in range(ty[0]):
        for i in range(tx[0]):
            x, y = i * (NES_W + tx[1]), j * (NES_H + ty[1])
            tile = img.crop((x, y, x + NES_W, y + NES_H))
            if tile.convert("L").getextrema()[1] > 8:  # skip empty cells
                out.append(tile)
    return out


def open_shot(p):
    img = Image.open(p).convert("RGB")
    if img.size == (2 * NES_W, 2 * NES_H):
        img = img.reduce(2)  # 2x capture
    return img


def load_shots(paths):
    shots = []
    for p in paths:
        shots += split_sheet(open_shot(p))
    return shots


def load_clip(src, fps, seconds):
    """Frames of a clip: a GIF, a folder of PNGs (sorted) or a video through ffmpeg."""
    frames = []
    if os.path.isdir(src):
        files = sorted(glob.glob(os.path.join(src, "*.png")))
        frames = [Image.open(f).convert("RGB") for f in files]
        return frames[: int(fps * seconds)]
    if src.lower().endswith(".gif"):
        im = Image.open(src)
        t, step, acc = 0.0, 1000.0 / fps, 0.0
        for fr in ImageSequence.Iterator(im):
            d = fr.info.get("duration", 100) or 100
            acc += d
            while t < acc and len(frames) < fps * seconds:
                frames.append(fr.convert("RGB"))
                t += step
        return frames
    if not shutil.which("ffmpeg"):
        sys.exit("ffmpeg is not on PATH: convert the clip to a GIF or a folder of PNGs first")
    with tempfile.TemporaryDirectory() as td:
        subprocess.run(["ffmpeg", "-loglevel", "error", "-i", src, "-t", str(seconds), "-vf",
                        f"fps={fps}", os.path.join(td, "f%04d.png")], check=True)
        return [Image.open(f).convert("RGB") for f in sorted(glob.glob(os.path.join(td, "*.png")))]


def write_r8m(path, thumb, frames, ticks, xfade):
    frames = frames[:MAX_FRAMES]
    hdr = struct.pack("<4sHHHHBBHH14s", b"R8M1", PREVIEW_W, PREVIEW_H, len(frames), ticks,
                      FLAG_XFADE if xfade else 0, 0, THUMB_W, THUMB_H, bytes(14))
    assert len(hdr) == 32
    with open(path, "wb") as f:
        f.write(hdr)
        f.write(rgb555(fit(thumb, THUMB_W, THUMB_H)))
        for fr in frames:
            f.write(rgb555(fit(fr, PREVIEW_W, PREVIEW_H)))
    return os.path.getsize(path)


def write_txt(path, meta, blurb):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        for k in ("title", "tagline", "players", "year", "genre", "author"):
            if meta.get(k):
                f.write(f"{k}: {meta[k]}\n")
        if blurb:
            f.write("\n" + blurb.strip() + "\n")


# ------------------------------------------------------------------ names
def fold(s):
    """ASCII, lower case, letters and digits only: how the console matches names."""
    s = unicodedata.normalize("NFKD", s)
    return "".join(c for c in s.lower() if c.isascii() and c.isalnum())


def safe_name(title):
    s = unicodedata.normalize("NFKD", title)
    s = "".join(c for c in s if c.isascii() and not unicodedata.combining(c))
    s = re.sub(r'[\\/:*?"<>|]', "", s).strip()
    return " ".join(w.capitalize() if w.isupper() else w for w in s.split())


# ------------------------------------------------------------------ commands
def cmd_game(a):
    os.makedirs(a.out, exist_ok=True)
    meta = {k: getattr(a, k) for k in ("title", "tagline", "players", "year", "genre", "author")}
    write_txt(os.path.join(a.out, a.name + ".txt"), meta, a.blurb or "")
    shots = load_shots(a.shots or [])
    if a.clip:
        frames, ticks, xfade = load_clip(a.clip, a.fps, a.seconds), max(1, round(60 / a.fps)), False
    else:
        frames, ticks, xfade = shots, max(1, round(a.hold * 60)), True
    thumb = Image.open(a.thumb) if a.thumb else (shots[0] if shots else (frames[0] if frames else None))
    if thumb is None:
        print(f"{a.name}: text only (no pictures given)")
        return
    n = write_r8m(os.path.join(a.out, a.name + ".r8m"), thumb, frames, ticks, xfade)
    print(f"{a.name}: {len(frames)} frames, {n // 1024} KB")


def record(rom, out, start, seconds, fps, script=""):
    try:
        from cynes import NES
    except ImportError:
        sys.exit("recording needs the cynes emulator: pip install cynes")
    BITS = {"A": 0x80, "B": 0x40, "SELECT": 0x20, "START": 0x10, "UP": 0x08, "DOWN": 0x04, "LEFT": 0x02, "RIGHT": 0x01}
    events = {}
    for tok in script.split():
        f, what = tok.split(":", 1)
        events[int(f)] = what
    os.makedirs(out, exist_ok=True)
    nes = NES(rom)
    step = max(1, round(60 / fps))
    end = start + int(seconds * 60)
    pad = 0
    n = 0
    for f in range(end):
        if f in events:
            pad = sum(BITS[b] for b in events[f].split("+") if b)
        nes.controller = pad
        fb = nes.step(1)
        if f >= start and (f - start) % step == 0:
            Image.fromarray(fb).save(os.path.join(out, f"f{n:04d}.png"))
            n += 1
        if nes.has_crashed:
            print(f"{rom}: crashed at frame {f}")
            break
    return n


def cmd_record(a):
    n = record(a.rom, a.out, a.start, a.seconds, a.fps, a.script)
    print(f"{n} frames in {a.out}")


SKIP_SHOTS = ("credits", "howto", "legend", "result", "summary", "ending", "finale", "shift_end", "ceremony")


def readme_card(gdir):
    text = open(os.path.join(gdir, "README.md"), encoding="utf-8").read()
    lines = text.splitlines()
    h1 = lines[0].lstrip("# ").strip()
    title = re.sub(r"^\d+\s*·\s*", "", h1)
    parts = re.split(r"\s+—\s+", title, maxsplit=1)
    title, sub = parts[0].strip(), (parts[1] if len(parts) > 1 else "")
    sub = re.sub(r"[*_`]", "", re.sub(r"\s*\(.*?\)\s*$", "", sub)).strip()
    title = re.sub(r"\s*\(.*?\)\s*$", "", title)
    if not sub:  # "NOVUSS '86: BORSKĀBES LAIKMETS", "MĀJUP · HOMEWARD"
        m = re.match(r"(.+?)(?::|\s+·)\s+(.+)$", title)
        if m:
            title, sub = m.group(1).strip(), m.group(2).strip().capitalize()
    # first prose paragraph that is not build notes
    paras, cur = [], []
    for ln in lines[1:] + [""]:
        s_ = ln.strip()
        if not s_ or s_.startswith(("#", "!", "|", "`", "<", "-", ">", "(")):
            if cur:
                paras.append(" ".join(cur))
                cur = []
            continue
        cur.append(s_)
    TECH = re.compile(r"MMC\d|mirroring|PRG|CHR|PROFILE|\.nes\b|build/|cc65|NESFab|InfoNES", re.I)
    out = ""
    for para in paras[:4]:
        para = re.sub(r"!\[[^]]*\]\([^)]*\)", "", para)
        para = re.sub(r"\[([^]]*)\]\([^)]*\)", r"", para)
        para = re.sub(r"[*_`]", "", para)
        para = re.sub(r"\s*\([^)]*\)", lambda m: "" if TECH.search(m.group(0)) else m.group(0), para)
        para = re.sub(r"\s*riga8 game #\d+\.?", "", para)
        para = re.sub(r"\s+", " ", para).strip()
        # whole sentences up to ~220 characters, technical ones left out
        for sent in re.split(r"(?<=[.!?])\s+", para):
            if not sent or TECH.search(sent):
                continue
            if len(out) + len(sent) > 220 and out:
                break
            out = (out + " " + sent).strip()
        if out:
            break
    # screenshots: README order, then anything else in docs/
    imgs = [m for m in re.findall(r"!\[[^]]*\]\(([^)]+)\)", text) if m.lower().endswith(".png")]
    imgs = [os.path.join(gdir, m) for m in imgs]
    imgs += sorted(glob.glob(os.path.join(gdir, "docs", "*.png")))
    imgs += sorted(glob.glob(os.path.join(gdir, "dist", "*.png")))
    # few shots in the README: also the screenshots kept elsewhere in the game folder
    # (2x captures are fine, fit() reduces them); not tile sheets or sources
    if len(imgs) < 3:
        for p in sorted(glob.glob(os.path.join(gdir, "artifacts", "**", "*.png"), recursive=True)):
            try:
                w, h = Image.open(p).size
            except OSError:
                continue
            if (w, h) in ((NES_W, NES_H), (2 * NES_W, 2 * NES_H)) and "contact" not in os.path.basename(p):
                imgs.append(p)
    seen, paths = set(), []
    for p in imgs:
        p = os.path.normpath(p)
        if p not in seen and os.path.exists(p):
            seen.add(p)
            paths.append(p)
    m = re.search(r"\b(\d(?:[-–]\d)?)(?:[ -]player|P\))", text, re.I)
    players = m.group(1).replace("–", "-") if m else ""
    return title, sub, players, out, paths


def table_rows(repo):
    rows = {}
    for ln in open(os.path.join(repo, "README.md"), encoding="utf-8"):
        m = re.match(r"\|\s*(\d+)\s*\|\s*\[([^\]]+)\]\(games/([^/]+)/README\.md\)\s*(?:—\s*([^|]*))?\|\s*([^|]*)\|", ln)
        if m:
            rows[m.group(3)] = {"tagline": (m.group(4) or "").strip(), "players": m.group(5).strip()}
    return rows


def cmd_riga8_games(a):
    os.makedirs(a.out, exist_ok=True)
    rows = table_rows(a.repo)
    roms = {}
    if a.roms:
        for p in glob.glob(os.path.join(a.roms, "*.nes")):
            roms[fold(os.path.splitext(os.path.basename(p))[0])] = p
    total = 0
    for gdir in sorted(glob.glob(os.path.join(a.repo, "games", "[0-9]*"))):
        slug = os.path.basename(gdir)
        if not os.path.exists(os.path.join(gdir, "README.md")):
            continue
        title, sub, rd_players, blurb, paths = readme_card(gdir)
        row = rows.get(slug, {})
        tagline = row.get("tagline", "") or sub
        if tagline:
            tagline = tagline[0].upper() + tagline[1:]
        players = row.get("players", "") or rd_players
        rom = roms.get(fold(title)) or roms.get(fold(slug.split("-", 1)[1]))
        name = os.path.splitext(os.path.basename(rom))[0] if rom else safe_name(title)
        meta = {"title": title.upper(), "tagline": tagline, "players": players, "year": "2026",
                "author": "RIGA-8 homebrew"}
        write_txt(os.path.join(a.out, name + ".txt"), meta, blurb)
        shots = load_shots(paths)
        nes_shots = [s for s in shots if s.size == (NES_W, NES_H)] or shots
        named = [(os.path.basename(p).lower(), p) for p in paths]
        title_shot = next((p for n, p in named if n.startswith(("title", "screen_title"))), None)
        thumb = open_shot(title_shot) if title_shot else (nes_shots[0] if nes_shots else None)
        clip = []
        if a.record and rom:
            with tempfile.TemporaryDirectory() as td:
                record(rom, td, a.start, a.seconds, a.fps)
                clip = load_clip(td, a.fps, a.seconds)
        if clip:
            frames, ticks, xfade = clip, max(1, round(60 / a.fps)), False
        else:
            keep = []
            for p in paths:
                b = os.path.basename(p).lower()
                if b.startswith(("title", "screen_title")) or "contact" in b or b.endswith("_x2.png") and os.path.exists(p.replace("_x2.png", ".png")) or any(b.startswith(s) for s in SKIP_SHOTS):
                    continue
                keep += [s for s in split_sheet(open_shot(p)) if s.size == (NES_W, NES_H)]
            frames, ticks, xfade = (keep or nes_shots)[:8], 150, True
        if thumb is None:
            print(f"{slug}: no screenshots, text only -> {name}.txt")
            continue
        n = write_r8m(os.path.join(a.out, name + ".r8m"), thumb, frames, ticks, xfade)
        total += n
        print(f"{slug}: {name}.txt + {name}.r8m ({len(frames)} frames, {n // 1024} KB){'' if rom else '  [no ROM matched]'}")
    print(f"total {total // 1024} KB in {a.out}")


def cmd_show(a):
    with open(a.file, "rb") as f:
        hdr = f.read(32)
        magic, pw, ph, nf, ticks, flags, _, tw, th, _ = struct.unpack("<4sHHHHBBHH14s", hdr)
        print(f"{magic.decode()} preview {pw}x{ph} x{nf} @ {ticks}/60 s{' xfade' if flags & 1 else ''}, thumb {tw}x{th}")

        def img(w, h):
            raw = f.read(w * h * 2)
            px = struct.unpack(f"<{w * h}H", raw)
            im = Image.new("RGB", (w, h))
            im.putdata([(((v >> 10) & 31) << 3, ((v >> 5) & 31) << 3, (v & 31) << 3) for v in px])
            return im

        tiles = [img(tw, th)] + [img(pw, ph) for _ in range(nf)]
    if a.png:
        sheet = Image.new("RGB", (tw + 4 + min(nf, 8) * (pw + 4), ((nf + 7) // 8 or 1) * (ph + 4)), (20, 10, 40))
        sheet.paste(tiles[0], (0, 0))
        for i, t in enumerate(tiles[1:]):
            sheet.paste(t, (tw + 4 + (i % 8) * (pw + 4), (i // 8) * (ph + 4)))
        sheet.save(a.png)
        print("sheet:", a.png)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    g = sub.add_parser("game")
    g.add_argument("out")
    g.add_argument("name")
    for k in ("title", "tagline", "players", "year", "genre", "author", "blurb", "thumb", "clip"):
        g.add_argument("--" + k)
    g.add_argument("--shots", nargs="*")
    g.add_argument("--hold", type=float, default=2.5)
    g.add_argument("--fps", type=float, default=10)
    g.add_argument("--seconds", type=float, default=4)
    r = sub.add_parser("record")
    r.add_argument("rom")
    r.add_argument("out")
    r.add_argument("--start", type=int, default=300)
    r.add_argument("--seconds", type=float, default=4)
    r.add_argument("--fps", type=float, default=10)
    r.add_argument("--script", default="")
    b = sub.add_parser("riga8-games")
    b.add_argument("repo")
    b.add_argument("out")
    b.add_argument("--roms")
    b.add_argument("--record", action="store_true")
    b.add_argument("--start", type=int, default=600)
    b.add_argument("--seconds", type=float, default=4)
    b.add_argument("--fps", type=float, default=10)
    s = sub.add_parser("show")
    s.add_argument("file")
    s.add_argument("png", nargs="?")
    a = ap.parse_args()
    {"game": cmd_game, "record": cmd_record, "riga8-games": cmd_riga8_games, "show": cmd_show}[a.cmd](a)


if __name__ == "__main__":
    main()
