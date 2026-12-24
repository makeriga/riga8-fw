# hosttest/covers: the RĪGA-8 cover browser on a PC

Renders the rom browser's cover view (`pico_shared/riga8covers.cpp` with the menu skin
`pico_shared/riga8ui.cpp`, both unmodified) to images on Linux, against a folder that
stands in for the SD card. For working on the layout and the metadata files without
flashing a console.

```sh
hosttest/covers/build.sh                                         # -> hosttest/covers/covers_host
python3 hosttest/covers/make_test_card.py ../riga8-games /tmp/card --recent 3 --music --books --tv # fake roms + metadata
hosttest/covers/render.sh /tmp/card /roms/NES "1:sel=1 300:shot 301:start 360:shot" /tmp/out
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

`make_test_card.py` builds the card from riga8-games' own `tools/metadata.py` (every game's
metadata.txt, box art, hero, preview; random bytes for the ROMs) and leaves a few games without
a hero, a preview or metadata, to show the fallbacks. `--books` copies riga8-games' books to
`/books` (their drawn plates converted by `book555.py`, the others missing, as the reader must
cope with) and adds a short test book with a cover; `--tv` puts two channels in `/tv`.

`shim/` holds the host stand-ins: FatFs over POSIX (`shim/host_fs.cpp`) (case-insensitive like FAT), the few
`Frens::` helpers, `RomLister`. The two sources are compiled through links in `obj/` so
their `#include "..."` find the shims first.

## cards_host: the UI v2 screens

`build.sh` also builds `cards_host`. It renders the screens of `pico_shared/riga8cards.cpp`
in Latvian and English. Most of them are drawn by the console's own code:
- ident frames;
- the first-boot video mode probe;
- PAUZE (as it opens, the language switch, the dimmed IELĀDĒT, the UZ SĀKUMU question, the
  saved toast);
- IESTATĪJUMI over a game and in the browser, holding for SERVISS;
- PULTS PĀRBAUDE (`pico_shared/riga8padtest.h`).

SERVISS is a replica: the console's grid skin draws it, with the strings and layout of
`showSettingsMenu` and a fixed list of rows.

```sh
hosttest/covers/cards_host /tmp/cards game.ppm   # PPM files; game.ppm: a 256 x 240 frame for PAUZE
hosttest/covers/cards_host --check-strings       # every table string has glyphs and fits the grid store
hosttest/covers/cards_host --check-padtest        # its press counters
hosttest/covers/cards_host --ident-wav /tmp/i.wav # the ident's sound as the console decodes it
```

## home_host: the home screen

`build.sh` also builds `home_host`, which runs `pico_shared/riga8home.cpp` (the UI v2 home
screen) against the card frame by frame, as `riga8v2::home()` does on the console, and writes
PPM frames.

```sh
hosttest/covers/home_host /tmp/card /tmp/out "150:shot 160:down 165:right 210:shot 220:a 270:shot"
hosttest/covers/home_host /tmp/card /tmp/out "80:shot 90:a 150:shot" --first-boot  # language page first
R8_LANG=1 hosttest/covers/home_host /tmp/card /tmp/out "150:shot" --pads 3      # English, two pads
```

Steps are `FRAME:ACTION`: `up` `down` `left` `right` `a` `b` `select` `start`, `holdb` (B held
70 frames), `pads=N`, `shot`, `end`. Playing a game (SĀKT, or A on SPĒLĒT) adds it to
`/recent_NES.txt` and starts the home again, as coming back from a game does. Each shot prints
the focus, the lights' palette it gives (`leds #RRGGBB #RRGGBB #RRGGBB` from the game's `<leds>`,
or `leds brand`) and the time one frame takes to draw on this PC; a game played prints its
palette too. `--slices N` (default 3) is how many
slices of file work run per frame; file reads take no time here.

LASĪTAVA and TV run here too: A on a book opens the reader (the shot then describes the
reader's page), its place goes to `/SAVES/books.txt` on the card (delete it and `books.bak` to start over);
a TV channel played is not added to the recent list. Idle is as on the console: 3 minutes
without a press start a random channel ("tv watch", the home is begun again), or with no
channels the screensaver ("screensaver"); `--idle N` makes it N frames. While a book is read
the light line's level is printed as it changes ("leds N/2048").

## The R1 memory budget (2 MB PSRAM)

`R8_PSRAM_MB=2 R8_LWMEM_KB=2048` runs the home on the console's own allocator (lwmem, the same
code, over a 2 MB arena) with the R1 layout, and `f_malloc` stops the program where the
console's would panic. With `R8_SIM=new` (this firmware) or `R8_SIM=old` (before the R1 memory
fix), every game started is played memory-wise: the home ends, the ROM is loaded under the
firmware's rule, the emulator's buffers and the PAUZE picture are taken and given back, and the
home begins again. `R8_BOOT_KB` is what the console holds for good before the home (64 is about
right, 128 and 192 for margin); `R8_MENU_KB` (40) is menu()'s buffers around the home. Script
steps `play=/PATH.nes`, `book=SLUG` and `closebook` drive it directly. The summary line counts
games, ROMs that did not start, restarts, books that did not open, stops and the least free.
