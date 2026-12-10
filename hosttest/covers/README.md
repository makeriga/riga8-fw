# hosttest/covers: the RĪGA-8 cover browser on a PC

Renders the rom browser's cover view (`pico_shared/riga8covers.cpp` with the menu skin
`pico_shared/riga8ui.cpp`, both unmodified) to images on Linux, against a folder that
stands in for the SD card. For working on the layout and the metadata files without
flashing a console.

```sh
hosttest/covers/build.sh                                         # -> hosttest/covers/covers_host
python3 hosttest/covers/make_test_card.py ../riga8-games /tmp/card # fake roms + metadata
hosttest/covers/render.sh /tmp/card /roms "1:sel=1 300:shot 301:start 360:shot" /tmp/out
```

The browser speaks Latvian, as a new console does; `R8_LANG=1 hosttest/covers/render.sh ...`
renders it in English.

`render.sh CARD_ROOT FOLDER SCRIPT OUTDIR` writes `OUTDIR/fNNNNN.png` (2x) and
`OUTDIR/sheet.png`. The script is space-separated `FRAME:ACTION` steps:

| Action | |
|---|---|
| `sel=N`, `right`, `left` | highlight entry N, the next, the previous |
| `start` | open the details page |
| `up`, `down`, `back` | scroll it, close it |
| `shot` | write the frame |
| `end` | stop |

The card can be a real SD card's contents (`/metadata/NES/...` per METADATA.md, the roms in
FOLDER); the browser writes `/metadata/NES/crc.idx` there as it does on the console. File
reads take no time here, so loading looks faster than on the console.

`shim/` holds the host stand-ins: FatFs over POSIX (case-insensitive like FAT), the few
`Frens::` helpers, `RomLister`. The two sources are compiled through links in `obj/` so
their `#include "..."` find the shims first.

## cards_host: the UI v2 screens

`build.sh` also builds `cards_host`. It renders the screens of `pico_shared/riga8cards.cpp`
in Latvian and English. Most of them are drawn by the console's own code:
- ident frames;
- the first-boot video mode probe;
- PAUZE (as it opens, the language switch, the dimmed IELĀDĒT, the UZ SĀKUMU question, the
  saved toast);
- IESTATĪJUMI over a game and in the browser, holding for SERVISS.

SERVISS is a replica: the console's grid skin draws it, with the strings and layout of
`showSettingsMenu` and a fixed list of rows.

```sh
hosttest/covers/cards_host /tmp/cards game.ppm   # PPM files; game.ppm: a 256 x 240 frame for PAUZE
hosttest/covers/cards_host --check-strings       # every table string has glyphs and fits the grid store
hosttest/covers/cards_host --ident-wav /tmp/i.wav # the ident's sound as the console decodes it
```
