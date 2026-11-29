#!/usr/bin/env python3
"""RĪGA-8 game metadata: what the rom browser shows for each game (METADATA.md).

The files follow the pico-infonesPlus metadata standard on the SD card, keyed by the
ROM's CRC (CRC-32 of the .nes file without its 16-byte header), plus the RĪGA-8 preview:

    /metadata/NES/descr/<C>/<CRC>.txt         <name>, <desc>, <genre>, <players>, ... tags
    /metadata/NES/images/160/<C>/<CRC>.555    box art, RGB555 (.444: RGB444, PicoDVI builds)
    /metadata/NES/video/<C>/<CRC>.r8m         preview clip or slideshow (RĪGA-8)

.r8m (little endian, pixels RGB555 like the console's frame buffer: r<<10 | g<<5 | b):

    0   4  magic "R8M1"
    4   2  preview width (128)          6  2  preview height (120)
    8   2  preview frame count          10 2  ticks per frame (1/60 s)
    12  1  flags: bit 0 = cross-fade between frames (slideshows)
    13  1  reserved                     14 2  thumbnail width (64)
    16  2  thumbnail height (60)        18 14 reserved, zero
    32     thumbnail pixels, then the preview frames one after the other

The RĪGA-8 games get theirs from tools/metadata.py in the riga8-games repository. This
tool is for any other ROM:

    r8meta.py game ROM SD_ROOT --name ... [--tagline ...] [--genre ...] [--players 1-2]
              [--year 2026 | --releasedate 19861017] [--developer ...] [--publisher ...]
              [--rating 0.8] [--desc TEXT | --desc-file FILE] [--cover IMG]
              [--shots IMG ...] [--hold 2.5] | [--clip GIF/MP4/DIR] [--fps 10] [--seconds 4]
        Writes the files above for ROM under SD_ROOT. Shots are screenshots (256x240, or
        contact sheets of them, which are split); a clip is a GIF, a video (needs ffmpeg on
        PATH) or a folder of PNG frames. The cover is fitted to 160 px wide, 224 high at most.

    r8meta.py record ROM OUT_DIR [--start 300] [--seconds 4] [--fps 10] [--script "..."]
        Record a gameplay clip from a ROM's attract mode with the cynes emulator
        (pip install cynes): PNG frames into OUT_DIR, for --clip. --script presses
        buttons like the games repo's qa/harness/shoot.py ("60:START 61:").

    r8meta.py crc ROM
        Print the ROM's CRC as the metadata files are named.

    r8meta.py show FILE.r8m|FILE.555 [PNG]
        Print the header and write a contact sheet of the thumbnail and frames (or the box art).
"""
import argparse
import glob
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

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


def xml_escape(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def write_descr(path, fields, desc):
    """The standard text file: one <tag>value</tag> per line, the description last."""
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        for k in ("name", "tagline", "genre", "players", "releasedate", "developer", "publisher", "rating"):
            if fields.get(k):
                f.write(f"<{k}>{xml_escape(str(fields[k]))}</{k}>\n")
        if desc:
            f.write(f"<desc>{xml_escape(desc.strip())}</desc>\n")


def rgb444(img):
    raw = img.convert("RGB").tobytes()
    out = bytearray(len(raw) // 3 * 2)
    for i in range(0, len(raw), 3):
        v = ((raw[i] >> 4) << 8) | ((raw[i + 1] >> 4) << 4) | (raw[i + 2] >> 4)
        struct.pack_into("<H", out, i // 3 * 2, v)
    return bytes(out)


def cover_fit(img, max_w=160, max_h=224):
    """Box art at the standard width (160), no taller than max_h."""
    img = img.convert("RGB")
    w, h = img.size
    nw, nh = max_w, max(1, round(h * max_w / w))
    if nh > max_h:
        nw, nh = max(1, round(w * max_h / h)), max_h
    return img if (nw, nh) == (w, h) else img.resize((nw, nh), Image.LANCZOS)


def write_art(base, img):
    """base.555 and base.444: uint16 width, uint16 height, then the pixels."""
    img = cover_fit(img)
    hdr = struct.pack("<HH", *img.size)
    with open(base + ".555", "wb") as f:
        f.write(hdr + rgb555(img))
    with open(base + ".444", "wb") as f:
        f.write(hdr + rgb444(img))
    return img.size


def rom_crc(path):
    """CRC-32 of the ROM without its 16-byte iNES header, as the metadata files are named."""
    with open(path, "rb") as f:
        data = f.read()
    return "%08X" % (zlib.crc32(data[16:]) & 0xFFFFFFFF)


def meta_paths(sd_root, crc, system="NES"):
    """{kind: path without extension}, folders created."""
    base = os.path.join(sd_root, "metadata", system)
    out = {}
    for kind, sub in (("descr", "descr"), ("art", os.path.join("images", "160")), ("video", "video")):
        d = os.path.join(base, sub, crc[0])
        os.makedirs(d, exist_ok=True)
        out[kind] = os.path.join(d, crc)
    return out


# ------------------------------------------------------------------ commands
def cmd_game(a):
    crc = rom_crc(a.rom)
    p = meta_paths(a.sd_root, crc)
    desc = a.desc or ""
    if a.desc_file:
        with open(a.desc_file, encoding="utf-8") as f:
            desc = f.read()
    date = a.releasedate or (a.year or "")
    if date:
        date = (date + "0101")[:8] + "T000000"
    fields = {"name": a.name, "tagline": a.tagline, "genre": a.genre, "players": a.players,
              "releasedate": date, "developer": a.developer, "publisher": a.publisher, "rating": a.rating}
    write_descr(p["descr"] + ".txt", fields, desc)
    done = ["descr"]
    shots = load_shots(a.shots or [])
    if a.cover:
        w, h = write_art(p["art"], Image.open(a.cover))
        done.append(f"art {w}x{h}")
    if a.clip:
        frames, ticks, xfade = load_clip(a.clip, a.fps, a.seconds), max(1, round(60 / a.fps)), False
    else:
        frames, ticks, xfade = shots, max(1, round(a.hold * 60)), True
    if frames:
        thumb = Image.open(a.thumb) if a.thumb else (shots[0] if shots else frames[0])
        n = write_r8m(p["video"] + ".r8m", thumb, frames, ticks, xfade)
        done.append(f"preview {len(frames)} frames {n // 1024} KB")
    print(f"{os.path.basename(a.rom)}: {crc} ({', '.join(done)})")


def cmd_crc(a):
    print(rom_crc(a.rom))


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


def cmd_show(a):
    if a.file.lower().endswith((".555", ".444")):
        with open(a.file, "rb") as f:
            w, h = struct.unpack("<HH", f.read(4))
            px = struct.unpack(f"<{w * h}H", f.read(w * h * 2))
        if a.file.lower().endswith(".555"):
            rgb = [(((v >> 10) & 31) << 3, ((v >> 5) & 31) << 3, (v & 31) << 3) for v in px]
        else:
            rgb = [(((v >> 8) & 15) << 4, ((v >> 4) & 15) << 4, (v & 15) << 4) for v in px]
        print(f"box art {w}x{h}")
        if a.png:
            im = Image.new("RGB", (w, h))
            im.putdata(rgb)
            im.save(a.png)
            print("png:", a.png)
        return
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
    g.add_argument("rom")
    g.add_argument("sd_root")
    g.add_argument("--name", required=True)
    for k in ("tagline", "genre", "players", "year", "releasedate", "developer", "publisher", "rating",
              "desc", "desc-file", "cover", "thumb", "clip"):
        g.add_argument("--" + k)
    g.add_argument("--shots", nargs="*")
    g.add_argument("--hold", type=float, default=2.5)
    g.add_argument("--fps", type=float, default=10)
    g.add_argument("--seconds", type=float, default=4)
    c = sub.add_parser("crc")
    c.add_argument("rom")
    r = sub.add_parser("record")
    r.add_argument("rom")
    r.add_argument("out")
    r.add_argument("--start", type=int, default=300)
    r.add_argument("--seconds", type=float, default=4)
    r.add_argument("--fps", type=float, default=10)
    r.add_argument("--script", default="")
    s = sub.add_parser("show")
    s.add_argument("file")
    s.add_argument("png", nargs="?")
    a = ap.parse_args()
    {"game": cmd_game, "crc": cmd_crc, "record": cmd_record, "show": cmd_show}[a.cmd](a)


if __name__ == "__main__":
    main()
