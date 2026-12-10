# RĪGA-8 firmware: UI v2 work plan

The console becomes a full *izklaides sistēma*: games, a reading room, TV channels and music
behind one home screen. The design, the controls every screen shares, the language switch and
the content contract are in **riga8-games `docs/CONSOLE.md`** (branch `claude/console-ui-v2`),
with mockups in its `docs/console/`. Work on the games side is tracked in riga8-games issues 8 (what every game supplies), 9 (books) and 10 (TV channels). This page is the firmware's side. The code lives on the
`riga8` branch (`main.cpp`, and `riga8ui.cpp` / `riga8covers.cpp` in the `pico_shared-riga8`
fork).

Content stays on the SD card, all of it built by riga8-games: `/roms/NES`, `/metadata/NES`,
`/books`, `/tv`, `/music`. Flash holds only the firmware.

## 1. Home screen (replaces the cover browser as the first screen)

- Top: the gold wordmark (`r8_logo_menu`), the section map SĀKUMS · SPĒLES · LASĪTAVA · TV ·
  MŪZIKA (lit by the row in focus, not focusable), LV | EN (focusable, UP from the hero).
- Hero, 320 x ~150: the focused item's `images/hero/<C>/<CRC>.555` (256 x 144, RGB555), placed
  right, dissolved into the black on the left through speedline rows, faded at the bottom and
  under the top bar, with a dark scrim under the text column. Title (2x), tagline, players /
  modes / shelf, the primary button. After about 1.5 s of focus the `.r8m` preview plays in
  the hero instead of the still.
- Rows of 66 x 42 cards (the hero scaled down: 256 x 144 is exactly 4x 64 x 36), the focused
  one with a 2 px light-line ring, others dimmed to ~78 %; the next card peeks at the right
  edge. Rows: TURPINĀT (recent games with progress, and books being read), DIVIEM (`modes`
  has coop / versus / turns; first when both ports have a pad), JAUNUMI, one row per `shelf`
  (labels in docs/CONSOLE.md), LASĪTAVA, TV, MŪZIKA.
- Hint bar: the controller's round A / B caps and white IZVĒLE / SĀKT pills with this
  screen's actions, the two pad icons on the left (lit when connected).
- First boot: language choice, then a SĀC ŠEIT card first in the top row (the controller
  drawn and labelled).
- Smooth row and focus motion at 60 fps (the cover browser's per-scanline compositor and
  background loader carry over). Card art and heroes in PSRAM, loaded nearest-first.

## 2. Controls (the same on every screen)

D-pad moves (UP/DOWN rows, LEFT/RIGHT along a row; a row remembers its position), A opens,
B goes back (held 1 s: home), SĀKT = play / continue, IZVĒLE = more about the focused item.
Edges bump (sound, the LED line flicks) instead of wrapping.

## 3. PAUZE (IZVĒLE + SĀKT in a game)

Replaces the settings menu that the combo opens today. The game freezes under a dim veil;
one card with big rows: TURPINĀT (focused; B also continues), SĀKT NO JAUNA, SAGLABĀT,
IELĀDĒT, IESTATĪJUMI, UZ SĀKUMU (asks first; saves SRAM). LV | EN and the pad icons at the
card's foot.

On RIGA8_BRANDING builds remove the SĀKT + button hotkeys in `InfoNES_PadState` (A: FPS
overlay, B: sound recorder, UP / DOWN: quick load / save, LEFT / RIGHT: palette): a player
holding Start and pressing A in a game menu toggles the FPS overlay today. Save and load move
into PAUZE; the palette into SERVISS.

**As built (stage 1).** `riga8v2::pauseMenu` (`pico_shared/menu.cpp`), drawn by
`r8card::pauseCard` (`pico_shared/riga8cards.cpp`) at the S6_pause sizes over the game picture
(copied to PSRAM and dimmed while the card is open; the screen mode is 1:1 without
scanlines meanwhile and comes back on leaving).
- B and SĀKT continue, like TURPINĀT. DOWN from the last row moves to the LV | EN switch.
- SĀKT NO JAUNA asks first, as UZ SĀKUMU does: both lose unsaved play.
- SAGLABĀT / IELĀDĒT use one slot per game (the quick-save slot of the old save menu).
  SAGLABĀT asks before replacing a save. IELĀDĒT is dimmed when there is none and asks
  before loading. The other slots, the automatic save and deleting are in SERVISS.
- UZ SĀKUMU saves battery RAM as leaving did before.
- IESTATĪJUMI opens the card below, over the game.
- All SĀKT + button and IZVĒLE + button hotkeys are gone, not only SĀKT + A/B/arrows. What
  is left in a game:
  - IZVĒLE + SĀKT: PAUZE.
  - IZVĒLE + SĀKT + AUGŠUP + A held 2 s: BOOTSEL, for reflashing.
  - In the NSF player, IZVĒLE + SĀKT still goes back to the list.
- No palette message at game start.

### IESTATĪJUMI and SERVISS (as built)

IESTATĪJUMI (`riga8v2::settingsMenu`, `r8card::settingsCard`) has three rows, the same in a
game and from the game list (IZVĒLE):
- VALODA (LV / EN; saved at once).
- KINESKOPA EFEKTS (on: 8:7 with the LCD scanline type, the strongest CRT look; off: 8:7
  without scanlines).
- PULTS PĀRBAUDE (the controller test).

**SERVISS** is the old full settings list. Hold **IZVĒLE + B for 3 s** on IESTATĪJUMI to
open it: a bar under the card fills after the first second. Its labels, values, descriptions
and hints are in the language table. On RĪGA-8 the scanline type can be changed there in 8:7
too.

Defaults (`SETTINGS_VERSION` 116):
- On RĪGA-8: 8:7 with LCD scanlines, DVI+A, the FPS overlay and external audio off.
- Consoles with 115 settings get those fields and the language (LV) reset once. Everything
  else is kept.
- The video mode picked by the first-boot probe is in FlashParams, not the settings, and is
  not touched.

## 4. Language

A global setting, LV by default, saved with the settings. Every firmware string in a two-
column table (LV, EN). Cards: `<tagline_lv>` / `<desc_lv>` when LV, else the English tags.
Games: answer CPU reads of **$5FF8-$5FFF** with `RIGA8`, version 1, the language (0 LV,
1 EN) and flags (bit 0: the ident was played at power-on, so the game skips its splash; bit 1: two pads), per docs/CONSOLE.md.
Confirm the address range is free for every mapper the console runs (InfoNES read
handlers for $4020-$5FFF), or propose another and update CONSOLE.md.

**As built.**
- *Strings.* `pico_shared/riga8lang.h` is the table, one X-macro line per string (id, LV, EN).
  `r8lang::T(id)` gives UTF-8 for the R8 font screens. `r8lang::G(id)` gives the text grid's
  encoding: Latvian letters as bytes 14..24, drawn by `r8ui::gridRow` with compact accents.
  Every RĪGA-8 screen takes its strings from the table: cover browser, PAUZE, IESTATĪJUMI,
  SERVISS, save states, recent games, controller test, USB drive, messages and the video
  mode probe. The probe shows Latvian with English under it, because nobody has chosen a
  language yet at first power-on.
- *Check.* `hosttest/covers/cards_host --check-strings` checks that every string has glyphs
  in the R8 font and fits the grid store.
- *Console info.* The block is answered in `Map0_ReadApu` (`infones/InfoNES_Mapper_000.cpp`),
  the $4020-$5FFF read handler that most mappers share. Mappers with their own handler
  answer for themselves and do not get the block: 5 (MMC5), 19, 20 (FDS), 43, 83, 90, 187,
  208, 255, 555 and NSF. Homebrew for the console uses mappers 0-4, 7 and similar, which all
  answer. Test: `hosttest/console_info_rom.py` (hosttest/README.md).

## 5. Ident, sting and UI sounds

Power-on: the wordmark lands with the light line sweeping (LEDs in step) on the
*Rīga dimd!* ident, then set bit 0 above. Launching a game plays nothing: the game goes
straight to its title. The ident is a WAV played from flash (riga8-games
`docs/console/riga-dimd-ident.wav`, 22 kHz, 8 bits, 7.5 s, about 165 KB) over the video link's
audio; the APU sting table is only for games running off the console. Move / open / back
sounds come from one small table.

**As built (stage 1).**
- *Sound.* The WAV is stored as IMA ADPCM (22 050 Hz, 82 688 bytes in flash).
  `tools/make_ident_assets.py` writes `pico_shared/riga8_ident.h` from the WAV. The sound is
  decoded and resampled to the HDMI audio rate as it plays.
- *Picture.* `r8card::identRow` draws 1-ident.png:
  - the gold wordmark (logo asset) lands at 1.3 s;
  - IZKLAIDES SISTĒMA under it;
  - speedlines;
  - the eight light-line colours sweep, with `ledsIdentFrame` on the front LEDs in step.
- *Timing.* It replaces the boot splash, after the black sync hold, and is skipped with any
  button (a short fade). When the video mode probe runs (first boot, or IZVĒLE held at
  power-on), the probe comes first: it runs before the menu starts.
- No UI sounds yet.

**ADC clock.** `FrensHelpers.cpp` runs clk_adc from PLL_SYS divided to at most 48 MHz
(clk_sys / 8 = 47.25 MHz at 378 MHz) instead of the out-of-spec source it used. The
riga8lights CC reading (16 conversions averaged per CC pin, thresholds 0.66 V and 1.23 V)
does not depend on the clock beyond being in spec. Each conversion now takes about 1 µs.

Sound bugs found while checking the sting, which affect every game (`infones/InfoNES_pAPU.cpp`,
`main.cpp`):
- Pulse pitch: `ApuPulseMagic / (wFreq / 2)` drops the +1 of the real period (t + 1) and
  truncates, so pulse notes play about 16 cents sharp (more on high notes) and out of tune
  with the triangle.
- Pulse 2 is mixed at half the level of pulse 1 (`w1 * 6 + w2 * 3`); on the chip they are
  equal.
- The triangle drops to 0 when it stops; the chip holds its last step, so there is a small
  click.
- The DC blocker's integer maths has a dead zone of about 1023, so it barely acts.

## 6. Lasītava (reader)

- `/books/<slug>/book.txt` (format: riga8-games `books/README.md`): header, `## N. TITLE`
  parts, `@plate NAME` (`plates/NAME.555`, 256 x 144), paragraphs.
- **A reading font with lower case**: the R8 pixel font is capitals only. About 8 x 10 per
  cell (40 x ~20 on screen), ASCII and the Latvian letters in both cases, drawn to match R8.
  The one new asset.
- Pages computed per part (word wrap, widows), A / RIGHT next page, B / LEFT back, IZVĒLE:
  contents. A plate opens each part with its title over it; more plates stand between paragraphs (Nāves ēnā has 42, about one every two screens) and get a page of their own. At 72 KB each (RGB555) they are loaded from the card one at a time.
- The place in each book saved on the card; progress on the card and in the light line
  (8 LEDs = 8 eighths of the book).

## 7. TV and music

TV channels are NES ROMs from riga8-games in `/tv` (news, late show, vertical feed). The TV
row shows them as live tiles; idle on the home screen for a while: the TV takes over (the
attract mode on `main` starts random ROMs: merge `main` into `riga8` first). Music: the WAV
player, as a row.

## Order

1. Merge `main` (attract mode) into `riga8`.
2. Language setting and string table; PAUZE; hotkeys out.
3. Home screen with rows and heroes (works with the current metadata; heroes and LV texts
   arrive from riga8-games as its agent adds them).
4. Ident and sting; console-info block.
5. Reading font and Lasītava.
6. TV row and idle TV.
