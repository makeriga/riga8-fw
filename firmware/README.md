# RĪGA-8 firmware build

`RIGA8.uf2`: the current firmware for the RĪGA-8 console, built from `main`
with `./bld.sh -c 16` (Pico SDK 2.3.1, arm-none-eabi-gcc 14.2.1). Hold BOOTSEL (or the
SELECT+START+UP+A combo for 2 s in a game) and copy it to the RP2350 drive.

Built from tag `v1.1.1`, commit `53ea45b` (pico_shared `2d1b819`). Rebuild and replace it when the
firmware changes:

```sh
git submodule update --init --recursive
PICO_SDK_PATH=/path/to/pico-sdk ./bld.sh -c 16
cp releases/piconesPlus_Riga8_arm.uf2 firmware/RIGA8.uf2   # and update the commit above
```

## What it has (UI v2, docs/UI_V2.md)

- Picture: 640x480p60 from the first power-on (every HDMI display must accept it), no
  question asked. Hold IZVĒLE / SELECT at power-on for the "Keep this picture?" probe
  (640x480p60, 720x480p60, 720x576p50): any button keeps a mode; while it runs the backlight
  breathes and the light line counts down the mode's 12 s; after two rounds with no answer it
  starts in 640x480 unsaved. Then the language page.
- Power-on: the *Rīga dimd!* ident (gold wordmark, light-line sweep with the front LEDs,
  the jingle over the TV); any button skips it.
- The home: a two-line hero (name with its details beside it, one line of description) and
  rows (TURPINĀT, DIVIEM, the shelves, VISAS SPĒLES, LASĪTAVA, TV, MŪZIKA when the card has
  WAVs, RĪKI for apps such as SKAŅU DARBNĪCA, KONSOLE); the focused row's label is a gold tab; nothing is drawn cut off. LV | EN in
  the top bar, SĀC ŠEIT with the controller.
- Every vertical menu wraps both ways: in PAUZE, UP from TURPINĀT reaches UZ SĀKUMU.
- The reader fills every text page (a picture follows the page it falls on) and counts pages
  over the whole book.
- In a game, IZVĒLE + SĀKT: PAUZE (continue, restart, save, load, settings, home).
  IESTATĪJUMI has only language, the old-TV look, the lights' brightness, the game music (in
  menus, everywhere, off) and the controller test; the technical settings are on SERVISS (hold
  IZVĒLE + B for 3 s on IESTATĪJUMI).
- Defaults: 8:7 with the CRT look (scanlines and a soft phosphor glow, no LCD grille) and
  DVI+A (sound over the cable); consoles with older settings get these once, and those with
  the LCD type get CRT.
- LASĪTAVA: books from `/books/<slug>/` with a reading font, plates, the place saved.
- TV: channels from `/tv/*.nes`; after 3 idle minutes on the home a channel starts.
- Games read the console's language, flags, the game music setting and the mode picked on
  the game page at $5FF8-$5FFF (block version 2, riga8-games docs/CONSOLE.md).
- The home as the riga8-games mockups show it: A plays, IZVĒLE the game page with the
  game's modes as buttons, portrait book covers and the reading hero, the TV ticker and
  PROGRAMMA, TITRI (the credits, with the backers from `/titri.txt`).
- Battery saves reach the card while playing (PAUZE, before SĀKT NO JAUNA, and after the
  game's RAM settles), not only on UZ SĀKUMU.
- Both board revisions: the R1 LED chain (14 LEDs on GPIO 25) and the R0 one (12 on GPIO
  20) are driven together; the backlight glows white (brand pack `glow`). Caches shrink
  on 2 MB PSRAM (R1).
- The R1 screen look on every screen (no R0 sunset and grid left), no other companies'
  names on screen.
- Always overclocked (378 MHz), no USB gamepads or USB drive mode.

## The SD card

The riga8-games release zip (`riga8-roms.zip`), unzipped to the card's root: the games
(at the root; your own may also go in `/roms/NES`, `/NES` or `/roms`: the home lists every
one of them) and `/metadata/NES` (box art, previews, descriptions, hero banners).
`/titri.txt`: the backers' names for TITRI, one per line. Books go in `/books/<slug>/` (book.txt, plates/*.555), TV channels in `/tv/`.
A card without the new metadata still works: the home draws its own banners.

## Check first on the console

1. The picture at once (640x480), the ident with sound and the LED sweep, the language page,
   the home; IZVĒLE held at power-on: the probe, with the LEDs breathing.
   On R1: all 14 LEDs (8 in the line, 3 under each rim) and the backlight's colour.
2. Moving around the home: watch the lower third of the screen for tearing when the hero
   changes (a short blend can drop to ~50 fps; anything worse is a bug).
3. Start a game from a card, PAUZE, UZ SĀKUMU: back on the same card. Save, load,
   SĀKT NO JAUNA. A battery-save game's high score survives switching off in the game
   (its .SAV is written a moment after the score is), and SĀKT NO JAUNA.
4. DVI+A on your TVs; the CRT look in 8:7 (KINESKOPA EFEKTS) in all three video modes:
   even scanlines, no bands at 720x576, not too dark.
5. Both pad ports with NES (and SNES) pads; DIVIEM goes first with two pads.
6. A book in LASĪTAVA: page turns, the place kept after a power cycle.
7. The UART log (GPIO28): 378 MHz, the video clock, no "HSTX resync" messages.

`tv-test/` holds older single-purpose test builds from the TV investigation.
