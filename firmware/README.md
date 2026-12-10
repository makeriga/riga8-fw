# RĪGA-8 firmware build

`RIGA8.uf2`: the current firmware for the RĪGA-8 console, built from this branch (`riga8`)
with `./bld.sh -c 16` (Pico SDK 2.3.1, arm-none-eabi-gcc 13.2). Hold BOOTSEL (or the
SELECT+START+UP+A combo for 2 s in a game) and copy it to the RP2350 drive.

Built from commit `be60938` (pico_shared `6dd31e8`). Rebuild and replace it when the
firmware changes:

```sh
git submodule update --init --recursive
PICO_SDK_PATH=/path/to/pico-sdk ./bld.sh -c 16
cp releases/piconesPlus_Riga8_arm.uf2 firmware/RIGA8.uf2   # and update the commit above
```

## What it has (UI v2, docs/UI_V2.md)

- First boot: the "Keep this picture?" video mode probe (640x480p60, 720x480p60,
  720x576p50; hold IZVĒLE / SELECT at power-on to run it again), then the language page.
- Power-on: the *Rīga dimd!* ident (gold wordmark, light-line sweep with the front LEDs,
  the jingle over the TV); any button skips it.
- The home: hero banner and rows (TURPINĀT, DIVIEM, JAUNUMI, the shelves, VISAS SPĒLES,
  LASĪTAVA, TV, MŪZIKA, KONSOLE), LV | EN in the top bar, SĀC ŠEIT with the controller.
- In a game, IZVĒLE + SĀKT: PAUZE (continue, restart, save, load, settings, home).
  IESTATĪJUMI has only language, the old-TV look and the controller test; the technical
  settings are on SERVISS (hold IZVĒLE + B for 3 s on IESTATĪJUMI).
- Defaults: 8:7 with scanlines (LCD type) and DVI+A (sound over the cable); consoles with
  older settings get these once.
- LASĪTAVA: books from `/books/<slug>/` with a reading font, plates, the place saved.
- TV: channels from `/tv/*.nes`; after 3 idle minutes on the home a channel starts.
- Games read the console's language and flags at $5FF8-$5FFF (riga8-games docs/CONSOLE.md).
- Always overclocked (378 MHz), no USB gamepads or USB drive mode.

## The SD card

The riga8-games release zip (`riga8-roms.zip`), unzipped to the card's root: the games
(at the root or in `/roms/NES`) and `/metadata/NES` (box art, previews, descriptions, hero
banners). Books go in `/books/<slug>/` (book.txt, plates/*.555), TV channels in `/tv/`.
A card without the new metadata still works: the home draws its own banners.

## Check first on the console

1. The probe picture, the ident with sound and the LED sweep, the language page, the home.
2. Moving around the home: watch the lower third of the screen for tearing when the hero
   changes (a short blend can drop to ~50 fps; anything worse is a bug).
3. Start a game from a card, PAUZE, UZ SĀKUMU: back on the same card. Save, load,
   SĀKT NO JAUNA. A battery-save game writes its .SAV after going home.
4. DVI+A on your TVs; the LCD scanlines in 8:7.
5. Both pad ports with NES (and SNES) pads; DIVIEM goes first with two pads.
6. A book in LASĪTAVA: page turns, the place kept after a power cycle.
7. The UART log (GPIO28): 378 MHz, the video clock, no "HSTX resync" messages.

`tv-test/` holds older single-purpose test builds from the TV investigation.
