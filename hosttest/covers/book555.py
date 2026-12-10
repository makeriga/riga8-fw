#!/usr/bin/env python3
"""Pictures for LASĪTAVA (the console's reading room) in the console's format: PNG -> .555.

    book555.py IN.png OUT.555 [--raw]

A book's plates (/books/<slug>/plates/NAME.555) and cover (/books/<slug>/cover.555) are
256 x 144 RGB555, little endian, 15 bits (r << 10 | g << 5 | b), row by row from the top.
By default the file starts with its size (uint16 width, uint16 height: 73 732 bytes, as the
metadata's .555 pictures); --raw leaves the size out (73 728 bytes). The firmware
(pico_shared/riga8reader.cpp, riga8home.cpp) takes both.

A picture of another size is scaled to cover 256 x 144 and cut from its middle. This is the
conversion riga8-games' tools/book.py build is meant to do (books/README.md); it lives here
for the host harness's test card (make_test_card.py --books) until then, and moves there as
it is: to_555() is all of it.
"""
import struct
import sys

W, H = 256, 144


def to_555(img, header=True):
    """A PIL image -> the bytes of a .555 file (256 x 144)."""
    img = img.convert("RGB")
    if img.size != (W, H):
        from PIL import Image
        s = max(W / img.size[0], H / img.size[1])
        img = img.resize((max(W, round(img.size[0] * s)), max(H, round(img.size[1] * s))), Image.LANCZOS)
        x, y = (img.size[0] - W) // 2, (img.size[1] - H) // 2
        img = img.crop((x, y, x + W, y + H))
    raw = img.tobytes()
    px = [((raw[i] >> 3) << 10) | ((raw[i + 1] >> 3) << 5) | (raw[i + 2] >> 3) for i in range(0, len(raw), 3)]
    return (struct.pack("<HH", W, H) if header else b"") + struct.pack("<%dH" % len(px), *px)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 2:
        print(__doc__)
        return 2
    from PIL import Image
    open(args[1], "wb").write(to_555(Image.open(args[0]), "--raw" not in sys.argv))
    return 0


if __name__ == "__main__":
    sys.exit(main())
