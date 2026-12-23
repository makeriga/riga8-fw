#!/bin/bash
# The console's screen looks (old LCD grille, CRT) on a 256x240 NES screenshot,
# as PNGs of the HDMI frames in each video mode. Builds hosttest/crt_preview
# from pico_shared/drivers/pico_hdmi/hstx.c as it is (see crt_preview.cpp).
#   hosttest/crt_preview.sh <screenshot.png> [outdir] [name]
# outdir defaults to hosttest/out, name to the screenshot's file name.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
root="$here/.."
png="$1"
out="${2:-$here/out}"
name="${3:-$(basename "${png%.*}")}"
[ -n "$png" ] || { echo "usage: $0 <screenshot.png> [outdir] [name]"; exit 2; }
drv="$root/pico_shared/drivers/pico_hdmi"
defs=(-DPICO_RP2350=1 -DHSTX_CRT=1)
inc=(-I "$here/crt_shim" -I "$drv" -I "$root/pico_shared")
tmp="$(mktemp -d)"
gcc -O2 -std=gnu11 "${defs[@]}" "${inc[@]}" -c "$drv/hstx.c" -o "$tmp/hstx.o"
g++ -O2 -std=gnu++17 -Wall "${defs[@]}" "${inc[@]}" -o "$here/crt_preview" "$here/crt_preview.cpp" "$tmp/hstx.o"
mkdir -p "$out"
python3 "$here/png2ppm.py" "$png" "$tmp/in.ppm"
"$here/crt_preview" "$tmp/in.ppm" "$out" "$name" > "$tmp/list"
while read -r f; do
    python3 "$here/ppm2png.py" "$f" > /dev/null && rm "$f"
done < "$tmp/list"
rm -r "$tmp"
ls "$out/$name"_*.png
