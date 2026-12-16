#!/bin/bash
# docs/screens: the console's screens drawn by its own code (home_host, cards_host) against a
# --clean test card. Usage: capture_screens.sh CARD OUTDIR TMPDIR
#   make_test_card.py GAMES_REPO CARD --recent 3 --music --books --tv --clean
set -e
H=/home/user/riga8-fw/hosttest/covers
CARD=$1; OUT=$2; T=$3
mkdir -p $OUT $T
run() { # name script
  rm -rf $T/$1; mkdir -p $T/$1; rm -rf $CARD/SAVES
  (cd $H && ./home_host $CARD $T/$1 "$2" > $T/$1.log 2>&1)
}
downs() { local f=$1 n=$2 s=""; for i in $(seq 1 $n); do f=$((f+12)); s="$s $f:down"; done; echo "$s"; }
rights() { local f=$1 n=$2 s=""; for i in $(seq 1 $n); do f=$((f+10)); s="$s $f:right"; done; echo "$s"; }
run home "240:shot"
run home-row "$(downs 200 3) $(rights 260 2) 400:shot"
run game-page "$(downs 200 12) $(rights 360 22) 620:select 700:shot"
run reader "$(downs 200 13) $(rights 380 4) 520:shot 530:a 900:shot 901:right 960:shot"
run tv "$(downs 200 14) $(rights 400 2) 520:shot 530:select 600:shot"
s="$(downs 200 3) "; for f in $(seq 400 2 549); do s="$s $f:shot"; done
s="$s 411:right 441:right 471:right 501:down"
s=$(echo $s | tr ' ' '\n' | sort -t: -k1,1n | tr '\n' ' ')
run anim "$s"
rm -rf $T/cards; mkdir -p $T/cards; (cd $H && ./cards_host $T/cards > /dev/null 2>&1)
python3 - "$T" "$OUT" <<'PY'
import sys, glob, os
from PIL import Image
T, O = sys.argv[1], sys.argv[2]
def frames(d): return sorted(glob.glob(os.path.join(T, d, '*.ppm')))
def save(src, name):
    im = Image.open(src).convert('RGB'); assert im.size == (320, 240), im.size
    im.save(os.path.join(O, name), optimize=True)
save(frames('home')[0], 'home.png')
save(frames('home-row')[0], 'home-row.png')
save(frames('game-page')[0], 'game-page.png')
r = frames('reader'); save(r[0], 'reader.png'); save(r[1], 'reader-plate.png'); save(r[2], 'reader-page.png')
t = frames('tv'); save(t[0], 'tv.png'); save(t[1], 'tv-guide.png')
for i, f in enumerate([30, 72, 100, 300], 1):
    save(os.path.join(T, 'cards', 'ident_%03d.ppm' % f), 'ident-%d.png' % i)
save(os.path.join(T, 'cards', 'pause_lv.ppm'), 'pause.png')
os.makedirs(os.path.join(O, 'home-anim'), exist_ok=True)
for i, f in enumerate(frames('anim')):
    save(f, 'home-anim/f%04d.png' % i)
print(len(frames('anim')), 'anim frames')
PY
