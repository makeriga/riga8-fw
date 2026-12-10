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
into PAUZE; the palette into IESTATĪJUMI.

## 4. Language

A global setting, LV by default, saved with the settings. Every firmware string in a two-
column table (LV, EN). Cards: `<tagline_lv>` / `<desc_lv>` when LV, else the English tags.
Games: answer CPU reads of **$5FF8-$5FFF** with `RIGA8`, version 1, the language (0 LV,
1 EN) and flags (bit 0: the ident was played at power-on, so the game skips its splash; bit 1: two pads), per docs/CONSOLE.md.
Confirm the address range is free for every mapper the console runs (InfoNES read
handlers for $4020-$5FFF), or propose another and update CONSOLE.md.

## 5. Ident, sting and UI sounds

Power-on: the wordmark lands with the light line sweeping (LEDs in step) on the
*Rīga dimd!* ident, then set bit 0 above. Launching a game plays nothing: the game goes straight to its title. The note tables
are shared with the games (riga8-games `docs/console/riga-dimd-*.txt`); `riga8ui::chime`
plays them over the video link's audio. Move / open / back sounds from one small table.

Power-on plays `riga-dimd-ident.wav` from flash (22 kHz, 8 bits, about 116 KB); the sting
is an APU table the games share.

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
