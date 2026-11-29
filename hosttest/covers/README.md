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
