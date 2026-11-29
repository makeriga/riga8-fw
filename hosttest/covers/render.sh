#!/bin/bash
# Render cover browser frames and a contact sheet of them (2 per row, 2x size).
#   render.sh CARD_ROOT FOLDER OUTDIR "SCRIPT"     (OUTDIR is created; sheet: OUTDIR/sheet.png)
set -e
here="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$4"
"$here/covers_host" "$1" "$2" "$4" "$3" | grep -v '^Covers:' || true
python3 -I - "$4" <<'PY'
import glob, os, sys
from PIL import Image
d = sys.argv[1]
fs = sorted(glob.glob(os.path.join(d, "f*.ppm")))
ims = [Image.open(f) for f in fs]
for f, im in zip(fs, ims):
    im.resize((640, 480), Image.NEAREST).save(f[:-4] + ".png")
sheet = Image.new("RGB", (1280, 480 * ((len(ims) + 1) // 2)))
for i, im in enumerate(ims):
    sheet.paste(im.resize((640, 480), Image.NEAREST), ((i % 2) * 640, (i // 2) * 480))
sheet.save(os.path.join(d, "sheet.png"))
print(os.path.join(d, "sheet.png"))
PY
