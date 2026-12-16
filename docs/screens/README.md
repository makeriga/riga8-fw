# RĪGA-8 screens, as the console draws them

320 x 240 PNG, the console's own resolution, Latvian. Drawn by the firmware's own UI code
(`pico_shared/riga8home.cpp`, `riga8reader.cpp`, `riga8cards.cpp`) running on Linux in the
host harnesses (`hosttest/covers/home_host`, `cards_host`), the same code that runs on the
console. Firmware at riga8-fw `2e147be` (pico_shared `12be755`); the card from riga8-games
`ce50a13`:

    hosttest/covers/make_test_card.py ../riga8-games CARD --recent 3 --music --books --tv --clean
    hosttest/covers/capture_screens.sh CARD docs/screens TMPDIR

| File | What |
|---|---|
| `home.png` | the home as it opens: the hero (the last game played), TURPINĀT, DIVIEM |
| `home-row.png` | a game focused in a row further down (ASA SIŽETA) |
| `home-anim/f0000.png` ... `f0074.png` | 75 frames at 30 fps: three steps right along ASA SIŽETA, then down a row |
| `game-page.png` | SAULES KAUJA 1236's page (IZVĒLE on its card) |
| `reader.png` | the LASĪTAVA row with NĀVES ĒNĀ focused |
| `reader-plate.png`, `reader-page.png` | NĀVES ĒNĀ open: the first part's opening plate, then its first text page |
| `tv.png` | the KANĀLI row with ZIŅAS focused: TIEŠRAIDE and the ticker |
| `tv-guide.png` | PROGRAMMA (IZVĒLE on a channel) |
| `pause.png` | PAUZE |
| `ident-1.png` ... `ident-4.png` | the power-on ident at frames 30, 72, 100 and 300 (finished) |

Not quite the console:
- The ROMs on the test card are random bytes with the real games' metadata (names, texts,
  box art, hero pictures and previews built by riga8-games `tools/metadata.py`). The screens
  only read the metadata, so they look as on the console, but nothing here runs a game.
- `pause.png` is PAUZE over a black frame: on the console the game's own last frame is under
  the veil.
- The TV tiles and the hero are the channels' still pictures from their metadata. The console
  shows the same: it does not run a channel until you watch it.
- MŪZIKA has two test tones ("Rigas vakars", "Daugava"). The shipped card has no music, and
  then the row is not there at all.
- The ident has no sound here (on the console the jingle plays over the TV).
