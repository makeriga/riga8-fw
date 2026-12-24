# RĪGA-8 firmware: UI v2 work plan

The console becomes a full *izklaides sistēma*: games, a reading room, TV channels and music
behind one home screen. The design, the controls every screen shares, the language switch and
the content contract are in **riga8-games `docs/CONSOLE.md`** (on its `main`),
with mockups in its `docs/console/`. Work on the games side is tracked in riga8-games issues 8 (what every game supplies), 9 (books) and 10 (TV channels). This page is the firmware's side. The code lives on
`main` (`main.cpp`, and the UI in the `pico_shared` submodule, whose source is this repo's
`pico_shared-riga8` branch, a fork of PicoPlus-devel/pico_shared).

Content stays on the SD card, all of it built by riga8-games: `/roms/NES`, `/metadata/NES`,
`/books`, `/tv`, `/music`. Flash holds only the firmware.

## 1. Home screen (replaces the cover browser as the first screen)

- Top: the gold wordmark (`r8_logo_menu`) and LV | EN (focusable, UP from the hero). The
  section map that stood between them (SĀKUMS · SPĒLES · LASĪTAVA · TV · MŪZIKA) is gone
  since the playtest (below): where you are is the gold tab on the focused row's label.
- Hero, 320 x ~150: the focused item's `images/hero/<C>/<CRC>.555` (256 x 144, RGB555), placed
  right, dissolved into the black on the left through speedline rows, faded at the bottom and
  under the top bar, with a dark scrim under the text column. Title (2x), tagline, players /
  modes / shelf, the primary button. After about 1.5 s of focus the `.r8m` preview plays in
  the hero instead of the still.
- Rows of 66 x 42 cards (the hero scaled down: 256 x 144 is exactly 4x 64 x 36), the focused
  one with a 2 px light-line ring, others dimmed to ~78 %; the next card peeks at the right
  edge. Rows: TURPINĀT (recent games with progress, and books being read), IETEICAM (the
  featured games), VISAS SPĒLES, DIVIEM (`modes` has coop / versus / turns), a row for each of
  the biggest `shelf`s (labels in docs/CONSOLE.md), LASĪTAVA, TV, RĪKI, MŪZIKA (only with WAVs
  on the card).
- Hint bar: the controller's round A / B caps and white IZVĒLE / SĀKT pills with this
  screen's actions, the two pad icons on the left (lit when connected).
- First boot: language choice, then a SĀC ŠEIT card first in the top row (the controller
  drawn and labelled).
- Smooth row and focus motion at 60 fps (the cover browser's per-scanline compositor and
  background loader carry over). Card art and heroes in PSRAM, loaded nearest-first.

### Home screen (as built, stage 2)

`pico_shared/riga8home.cpp` (`riga8home.h`), its loop `riga8v2::home()` in `menu.cpp`; on a PC
`hosttest/covers/home_host` renders it (README there).

- **Content.** Every `.nes` / `.fds` / `.nsf` in the games folders (below), keyed by
  CRC through the cover browser's `/metadata/NES/crc.idx`. Text from `descr` with the RĪGA-8
  tags (`tagline_lv`, `desc_lv`, `modes`, `shelf`, `releasedate`); an English tagline stands in
  when `tagline_lv` is missing. Up to 368 games from the games folders (400 in all: the rest is
  kept for the channels and the recently played), 160 card pictures and
  6 heroes, all in PSRAM (about 1.3 MB); without PSRAM, or with no games, the old browser
  comes up as before.
- **Hero.** `images/hero` 256 x 144; else the `.r8m` preview's first frame (rows 24-95,
  doubled); else a band of the box art; else a generated picture (chocolate-to-black, the
  speedlines, the game's initials). Never an empty hole. Cross-fades when the focus moves.
  The preview does not play in the hero yet.
- **Rows** (each remembers its position): TURPINĀT (SĀC ŠEIT, the recent list, 10, and the
  book being read; called SĀKUMS until something has been played), IETEICAM (OUR PICKS: the
  games whose `descr` has `<featured>N</featured>`, rank 1 first), VISAS SPĒLES (A-Z,
  every ROM, with or without metadata, but not the apps), DIVIEM (the games for two: a filter
  of VISAS SPĒLES, so after it, with one pad or two; riga8-games #23, where with two pads it
  came first and testers took it for the whole list), at most 3 `shelf` rows (below) in
  CONSOLE.md order, LASĪTAVA, TV, RĪKI (the apps:
  `shelf: tools`, A-Z, e.g. SKAŅU DARBNĪCA; kept out of DIVIEM, the shelves, VISAS SPĒLES and
  LĪDZĪGAS, their page says RĪKI instead of SPĒLE NR.), MŪZIKA (WAVs in `/music`, A plays /
  stops, only on the RP2350), KONSOLE (IESTATĪJUMI; SD KARTE: the old cover browser over all
  folders, where B at the card's root comes back home; TITRI). A row with nothing in it is not
  shown, so MŪZIKA is there only when the card has WAVs (the shipped card has none). There is
  no JAUNUMI row: the console has no internet and the card's games do not change, so the
  "newest" never were news. The featured hero (focus on the hero) is the last game played,
  else IETEICAM's first, else the newest by `releasedate`. Rows are built once the catalog is
  read (at most 1.5 s, then rebuilt when idle).
- **Controls** (CONSOLE.md). UP / DOWN rows, LEFT / RIGHT along; A and SĀKT play the
  focused game, IZVĒLE opens its page, B goes up a row (held 1 s: to the hero, every row back
  at its start). The hint bar says what the buttons do (A SPĒLĒT, IZVĒLE: VAIRĀK; a book:
  LASĪT / SATURS; a channel: SKATĪTIES / PROGRAMMA). Edges bump: the row or the hero nudges
  (no sound, no LED flick yet). From the hero UP reaches LV | EN (A switches, everything
  redraws).
- **Layout after the playtest (2026-12-13): nothing is ever cut.**
  - The hero is two lines: the name (2x when it fits beside what goes next to it, else 1x),
    with that beside it (the pad icons, the mode and the year; a book's author, year and per
    cent read; a channel's TIEŠRAIDE box), then one line of description (a game's tagline, a
    book's `about:`, a channel's tagline), cut with "..." when long. When the name 2x and the
    side text do not fit together the side text gives way (a book's author and year then open
    the description line). With the focus on the hero, its two buttons under it; on a TV
    channel, its ticker band. The hero picture is as tall as that (64 px in the rows, 96 on
    the hero), its middle shown.
  - The focused row's label is a bookmark: a gold tab from the left edge with the label in
    mask black and the row's count after it. The other rows' labels are plain and dim.
  - A row is drawn only when all of it fits above the hint bar (it fades out as it nears it);
    the arrows at the left of the hint bar say there is more below. No title or hint line
    under the focused card any more: the hero and the hint bar say both.
  - The game page's LĪDZĪGAS shows its label; its cards appear once the page has slid up and
    they fit.
- **Second playtest (2026-12-19, riga8-games #17 #18 #22 #23 #33).**
  - Players next to the name: "1-2" when a game for two can also be played alone (`modes`
    has solo or cpu, or no modes are given), "2" when it needs two. When the 2x name leaves
    no room for the mode and the year, this short form still shows.
  - Under the hero's two lines the picture is kept to 64 / 256 of its brightness as far as
    each line's ink reaches, then over a soft 20 px edge (`textReach`, `TEXT_SCRIM`), so light
    lettering in a picture never reads through the title; elsewhere the picture is as before.
  - A still reader page is not drawn again: `r8read::still()` hashes what the page shows (part,
    page, slide, hints, the contents' focus, plates fading in, the page count) and the home
    loop leaves the framebuffer as it is while nothing changed. The CPU no longer runs a
    drawing burst every frame while you read (the R0 whine on text pages followed the text
    lines' drawing cost). `R8_STILLCHECK=1 hosttest/covers/home_host ...` draws every frame
    anyway and reports any still frame that differs.
  - Third playtest (riga8-games #45 #46 #48): IESTATĪJUMI has GAISMAS (IZSLĒGTAS / VĀJAS /
    VIDĒJAS / SPILGTAS; A and RIGHT brighter, LEFT dimmer), saved in `settings.ledLevel` (the
    padding byte before `flags`: the file keeps its size) and applied to every LED frame
    (`ledsSetLevel`, riga8lights.cpp show()): home, games, TV, the ident, back in the menu.
    VIDĒJAS (about 37 % of the drive) is the default; full drive was glaring. The TV channels'
    CRCs go into `crc.idx` like the games' (by their /tv/ path), so their names and cards are
    there from the start instead of after their ROMs are read again (until then the file name
    showed: "VELA"). Beside the hero's name and on the game page the details are in words:
    "1-2 SPĒLĒTĀJI", the mode (versus is now SACENSĪBA), "2026. G." / "(2026)"; beside the
    name the year goes first when there is no room, then the mode.
  - Box art on the game cards (2026-12-22): every game row (TURPINĀT, VISAS SPĒLES, DIVIEM, the
    shelves, RĪKI) and LĪDZĪGAS show each game's box art, as the SD card browser does: the
    160 x 216 `images/160` cover (its last row left out) box-filtered 5:1 into 32 x 43, read 15
    rows a slice into a thumb slot under its own key (`wantBox`, `CS_BOX` cards, 34 x 47, a
    40 px pitch). A game without box art shows its card picture cropped to the box's shape; SĀC
    ŠEIT and the other non-games fit whole. TV channels, MŪZIKA and KONSOLE keep the wide
    cards, LASĪTAVA its covers. Two rows still fit under the hero.
  - The battery-RAM autosave's last-save time is 64-bit. As 32 bits it wrapped after 71.6
    minutes, after which every changed check was "overdue": engine games (their variables
    live in battery RAM) were written to the card twice a second until a reset.
- **Flagships and fewer shelves (2026-12-23, the owner's playtest).** Two games up front,
  and fewer rows that show the same games again ("a Netflix thing where you see the same list
  in different formats").
  - IETEICAM / OUR PICKS comes right after the top row, before VISAS SPĒLES: the games with
    `<featured>N</featured>` in their `descr` (riga8-games writes it from `featured: N` in
    `metadata.txt`; N is the rank, 1 first, ties A-Z; apps and TV channels never), with their
    box art. The tag goes with the other RĪGA-8 tags, before `<desc>`: only the first 6 KB of
    a `descr` are read. No featured game, no row. Until something has been played the hero
    shows the first of them: 08 CENTRĀLTIRGUS KAIJAS (1), then 20 MĀJUP (2) in the row.
  - A `shelf` gets a row only with at least 4 games (`SHELF_ROW_MIN`), and only the 3 biggest
    such shelves (`SHELF_ROWS_MAX`; a tie goes to the one first in CONSOLE.md order) are shown,
    in CONSOLE.md order. On the card of 2026-12-23 (30 games and SKAŅU DARBNĪCA): ASA SIŽETA
    (6), ŠAUŠANA (4), SACĪKSTES (5); BALLĪTE (4) loses the tie to ŠAUŠANA. Every game is still
    in VISAS SPĒLES, DIVIEM stays, and the game page's LĪDZĪGAS still goes by shelf.
- **Game page** (S3): title, pads and info, the description in the current language (22
  columns, scrolls by itself after 4 s, UP / DOWN scroll), the game's modes as buttons
  (mockup 4: SPĒLĒT DIVATĀ, SPĒLĒT KOPĀ, PA KĀRTAI, VIENS PRET CPU, VIENAM, from `modes`;
  the two-player ones first with two pads in; none known: SPĒLĒT), then KĀ SPĒLĒT (the
  controller page), LĪDZĪGAS (same shelf; DOWN, the page slides up under the top bar). The
  mode picked reaches the game in the console-info block (section 4): a game that reads it
  starts in that mode; one that does not shows its own menu as usual. SĀKT plays the first.
  Up to two modes; the first button is wider only when all three fit in 292 px.
- **First power-on.** No `/.riga8_welcome` on the card: after the ident (and the video-mode
  probe) the language page (LATVIEŠU / ENGLISH, saved in the settings, then the marker file is
  written), then home with SĀC ŠEIT first in the top row, focused. A on it: the controller page
  (`shapes/controller-face.png` from the brand pack, `tools/make_home_assets.py`), each control
  lights as it is pressed. Once the recent list has a game, SĀC ŠEIT moves to the end of the
  top row.
- **Timing.** Drawing a frame costs about 2.3x the screensaver's scene (host measurement);
  file work runs after drawing until 11 ms into the frame, a slice at a time (one
  open-seek-read-close), focus first, then the cards on screen nearest-first, then the rest.
- **Not as in the mockups:** no section map at the top and no line under the focused card
  (the playtest, above); a shorter hero; progress bars only on books (a game's progress is not
  something the console can know); the generated hero for games without pictures.
- **KONSOLE row**: IESTATĪJUMI, SD KARTE and TITRI: the credits roll (MAKE RIGA 2026, the
  backers, the software it is built on, PALDIES!). The backers' names are `/titri.txt` on the
  card, UTF-8, one per line (`#` comments); the screensaver's panel cycles them too.
- **Memory.** On boards with under 4 MB of PSRAM (R1: APS1604M, 2 MB) the home keeps 4 heroes
  and 48 card pictures instead of 6 and 160, so the reader fits on top of it (host peak with a
  book open: 1.53 MB; `R8_MEM=1 R8_PSRAM_MB=2 hosttest/covers/home_host ...`).
- **Games folders.** The card's root, `/roms/NES`, `/NES` and `/roms` are all listed, in that
  order (the release zip uses the root, so a big collection never leaves our games out); each
  game keeps its folder. File and folder names are UTF-8 (`FF_LFN_UNICODE` 2), so Latvian letters
  in them work on every card format; cards may be partitioned MBR or GPT. What the limit leaves out is still in SD KARTE, and in TURPINĀT once
  played.

## 2. Controls (the same on every screen)

D-pad moves (UP/DOWN rows, LEFT/RIGHT along a row; a row remembers its position), A opens,
B goes back (held 1 s: home), SĀKT = play / continue, IZVĒLE = more about the focused item.
The home's rows bump at their edges. Every vertical menu wraps both ways (since the playtest):
UP on the first item goes to the last, DOWN on the last to the first: PAUZE (UP from
TURPINĀT reaches UZ SĀKUMU in one press; DOWN runs on through LV | EN back to TURPINĀT),
IESTATĪJUMI, PROGRAMMA, the reader's SATURS and its card. SERVISS and the save slots already
wrapped.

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
  A save that is replaced is written twice (`<slot>.new` first, `state.cpp`), so a power cut
  never leaves the card without a whole one (a card with no room for the second copy is written
  over in place). A damaged save shows SAGLABĀJUMS IR BOJĀTS and the
  game goes on; only a card that fails half-way through a load ends the game.
- UZ SĀKUMU saves battery RAM as leaving did before. In play (`nvramAutoSave`, main.cpp) the
  card gets it when something that lasts has changed and held still for 1.5 s: the records page
  ($7F00-$7FFF; 12 NOVUSS '86: $6000) at most every 10 s, the song of SKAŅU DARBNĪCA every 30 s,
  KEBAB's life every 60 s; anything else at the latest after 5 minutes, at PAUZE and on the way out.
- A new IZVĒLE is kept from the game for up to 8 frames, so IZVĒLE + SĀKT never reaches it, also
  with the gas held; A, B or a direction pressed after IZVĒLE lets it through at once.
- IESTATĪJUMI opens the card below, over the game.
- All SĀKT + button and IZVĒLE + button hotkeys are gone, not only SĀKT + A/B/arrows. What
  is left in a game:
  - IZVĒLE + SĀKT: PAUZE.
  - IZVĒLE + SĀKT + AUGŠUP + A kept down: BOOTSEL, for reflashing. PAUZE opens first; with all
    four still held it closes again after 2 s, and 2 s later in the game the battery RAM is saved
    and the console restarts into BOOTSEL.
  - In the NSF player, IZVĒLE + SĀKT still goes back to the list.
- Firmware update without any menu: hold IZVĒLE + SĀKT (either pad) and plug in the power. The
  buttons are read right after the controller ports start (about 0.2 s steady). The light line
  turns blue and the console restarts as the RP2350's USB drive; copy the .uf2 onto it. Without
  the two buttons the start is about 40 ms slower than before, nothing else changes.
- No palette message at game start.

### IESTATĪJUMI and SERVISS (as built)

IESTATĪJUMI (`riga8v2::settingsMenu`, `r8card::settingsCard`) has five rows, the same in a
game and from the game list (IZVĒLE):
- VALODA (LV / EN; saved at once).
- KINESKOPA EFEKTS (on: 8:7 with the CRT look, below; off: 8:7 without scanlines). Turning
  it on also sets the CRT scanline type, whatever SERVISS had.
- GAISMAS (IZSLĒGTAS / VĀJAS / VIDĒJAS / SPILGTAS: the LEDs' brightness; A and RIGHT
  brighter, LEFT dimmer; `settings.ledLevel`).
- MŪZIKA SPĒLĒS (IZVĒLNĒS / VISUR / IZSLĒGTA, EN GAME MUSIC: MENUS / ALWAYS / OFF; A and RIGHT
  forward, wrapping to IZVĒLNĒS, LEFT back; `settings.gameMusic`): the same three choices as
  every game's own MŪZIKA row. IZVĒLNĒS (the default) is music only in titles, menus and stories,
  silence in play; VISUR everywhere; IZSLĒGTA none. Sound effects always play. The console does
  not touch the sound: the games read the setting in the console info block (section 4), and a
  choice made inside a game wins for that game. Games that do not read it play as before.
- PULTS PĀRBAUDE (the controller test, `riga8padtest.h`): both pads drawn as they are built, the
  buttons that are down lit, and under each pad how often every button was pressed since the
  screen opened and how many of those presses lasted one frame only. A finger needs several
  frames: one-frame presses (gold), or a count that goes up while nobody touches the pad, show a
  pad that fires by itself. A port that reads all eight buttons at once shows BOJĀTS VADS?; the
  menus and the games read such a port as nothing pressed, so the other pad still works
  (`nespad.cpp`). IZVĒLE + AUGŠUP held 2 s leaves.

Each change is saved at once. `ledLevel` (4 bits) and `gameMusic` (2 bits) share what was the
padding byte before `flags`, so the settings file keeps its size and layout, and older files,
which hold 0 there, read as the defaults (medium lights, music on).

**SERVISS** is the old full settings list. Hold **IZVĒLE + B for 3 s** on IESTATĪJUMI to
open it: a bar under the card fills after the first second. Its labels, values, descriptions
and hints are in the language table. On RĪGA-8 the scanline type can be changed there in 8:7
too: VIENKĀRŠAS (simple) or KINESKOPS (CRT).

Defaults (`SETTINGS_VERSION` 116):
- On RĪGA-8: 8:7 with the CRT look, DVI+A, the FPS overlay and external audio off.
- A RĪGA-8 settings file with the LCD scanline type gets CRT when it is loaded (saved once).
  Only the value changes; the file keeps its size and layout.
- Consoles with 115 settings get those fields and the language (LV) reset once. Everything
  else is kept.
- The video mode picked by the probe is in FlashParams, not the settings, and is not touched.
- **First power-on, after the first R1 board (2026-12-21):** no probe unless IZVĒLE is held;
  640x480p60 (HDMI's mandatory mode, 60 Hz for the games: 576p50 drops one frame in six)
  until a mode is saved. On a board with no pad or no picture the probe looked dead: now it
  drives the LEDs (`ledsProbeFrame`: the backlight breathes, the line counts down the mode's
  12 s) and gives up after two rounds without an answer (scratch bits 8-11 count the modes
  tried), starting in 640x480 unsaved.

### The screen look (as built)

The owner's playtest: the old effect looked like LCD pixels (scanlines plus every other
column darker, a grille). It is replaced by a picture tube's look, the CRT scanline type
(`pico_shared/drivers/pico_hdmi/hstx_crt.h`, drawn line by line on core 1 in `hstx.c`):
- Each NES row is two output lines, as before. The first is the row with a soft glow: where a
  pixel's neighbour differs, the output pixel next to it takes a quarter of the neighbour, so
  edges step instead of cutting. A flat colour stays exact.
- The second is the scanline: the first line dimmed per colour channel, to half for dark
  colours and less for bright ones (31 of 31 gives 22), as a tube's beam grows wider when it
  is bright. Bright things glow; dark gaps show between the lines.
- No tables, divides or floats: two pixels per 32-bit word. Per line at 378 MHz (a line is
  ~12000 cycles, its 640 picture pixels ~9600): the first line ~3700 cycles, the second
  ~3100 (it dims the line buffer the first was drawn into); 1:1 ~5300 for the first line.
  The simple scanlines took ~1500, the LCD grille ~1800. Counted from the built code;
  `HSTX_DEBUG=1` prints the longest line of each second (`cb_max`) to measure it.
- The same in all three video modes: 720x576p50 also shows the 480 lines 1:1 (with 48 black
  lines above and below), so its scanlines are as even as in 640x480 and 720x480. The TV
  scales 576 lines by 1.875 and 480 by 2.25; a preview of both through a bilinear scaler
  shows the same evenness.
- Built only for RĪGA-8 (`HSTX_CRT`, from `RIGA8_BRANDING`). Other boards keep Simple and
  LCD, and do not offer CRT.
- `hosttest/crt_preview.sh <screenshot.png>` draws a 256x240 screenshot through the real
  `hstx.c` in each mode, old and new look, as PNGs (also as a 1080p TV would scale them).

## 4. Language

A global setting, LV by default, saved with the settings. Every firmware string in a two-
column table (LV, EN). Cards: `<tagline_lv>` / `<desc_lv>` when LV, else the English tags.
Games: answer CPU reads of **$5FF8-$5FFF** with `RIGA8`, version 2, the language (0 LV,
1 EN) and flags (bit 0: the ident was played at power-on, so the game skips its splash; bit 1:
two pads; bits 2-3: IESTATĪJUMI > MŪZIKA SPĒLĒS, 0 menus only (IZVĒLNĒS), 1 everywhere (VISUR), 2 off, 3 reserved (read as
0); bits 4-6, since version 2: the mode picked on the game page, 1 solo, 2 together,
3 head to head, 4 taking turns, 5 against the CPU, 0 none), per docs/CONSOLE.md. The music
bits came after version 2 without a version change: older firmware leaves them 0, which is
on, the right answer for a console without the setting.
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
- *Keeping it current.* `main.cpp` `updateConsoleInfo()` fills bytes 6 and 7 from
  `r8lang::current`, `r8lang::infoFlags`, the pads, `settings.gameMusic` and
  `r8lang::requestedMode` (the `R8INFO_*` defines in riga8lang.h). It runs as a game starts,
  before the game's first read, at every frame, and as PAUZE returns, so a change made in
  PAUZE > IESTATĪJUMI is there when the game runs again.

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
  - the eight light-line colours sweep, with `ledsIdentFrame` on the front LEDs in step, at
    most 140 / 256 of full (perceptual; riga8-games #17: full drive glared up close). The
    boot splash's strikes are tamed the same way above the line's resting level.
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

### Lasītava (as built, stage 3)

`pico_shared/riga8reader.cpp` (`riga8reader.h`), a screen of the home (`SCR_READER` in
`riga8home.cpp`): the home's loop draws it, reads the pad and gives it its file work.

- **The font** (`pico_shared/riga8_read_font.h`, generated by `tools/make_read_font.py`, which
  also renders a specimen: `--specimen OUT.png --book book.txt`). The R8 capitals, digits and
  signs (taken from `riga8_brand.h`, rows 2-8 of a 12-row cell), a lower case drawn to match
  (square, x-height 5, ascenders to the capitals' top, descenders 2 rows), the Latvian letters
  in both cases (the small ones' macrons, carons and commas inside the cell: they never touch
  the line above or below at a 12 px pitch), proportional (3-9 px with 2 px tracking, a 4 px
  word space): about 44 letters to a 288 px line. Codes 32-126 ASCII, 127 the dash, 128-138
  ĀČĒĢĪĶĻŅŠŪŽ, 139-149 āčēģīķļņšūž; anything else is "?" (curly quotes become ASCII, the
  ellipsis three full stops, " - " the dash).
- **Pages**: 17 lines of 288 px at a 12 px pitch (16-304 x 18-222). Paragraphs indented
  10 px but the first of a part; no line of one word at a paragraph's end (the word before it
  goes down too); no paragraph's first line alone at a page's foot or last line alone at the
  top. A part starts on a new page: its opening plate (`@plate` right after `## `) on a page of
  its own with the number (gold) and title (2x, or 1x when long) over its upper left, else a
  3-line heading over the text. A plate between paragraphs gets a page too, but the text does
  not stop for it (since the playtest): the page it falls on is filled first and the plate
  follows that page, so no text page ends half empty before a plate (Nāves ēnā: the text pages
  before a plate went from about 10 of 17 lines to 16). A plate that is not on the card
  (missing or not 256 x 144) is left out, its part opens with the heading. Pages
  are laid out a part at a time, the parts next to the one read ahead of time, so a page turn
  never waits for the card; the text (up to 2 MB; about 750 KB on R1's 2 MB PSRAM) is read into PSRAM in 16 KB slices when the
  book opens, the plates near the page (this one, the next, the last) 16 rows a slice.
- **Screen**: the book's title (dim, left) and the part (right) on top; at the foot the page
  in the whole book ("37 / 185", once every part is laid out: the rest of the book is laid out
  in the background after the parts next to the one read; until then the per cent) and a
  light line of the whole book. Pages slide across (eased,
  about 0.2 s). For the first 4 s the hint bar: A TĀLĀK, B ATPAKAĻ, IZVĒLE: SATURS. After the last
  page a BEIGAS page (A: back home).
- **Controls**: A / RIGHT next page, B / LEFT back, IZVĒLE the contents (the parts, the one
  being read marked in gold, the focused part's opening plate at half size; A / RIGHT reads
  from its start, B / IZVĒLE back to the page, SĀKT closes), SĀKT a card over the page
  (LASĪTAVA: TURPINĀT LASĪT / SATURS / AIZVĒRT GRĀMATU), B held 1 s home (the top).
- **The place**: `/SAVES/books.txt` (the firmware's own save folder, not `/books`, so a new
  `/books` never loses it), one line per book: `slug part offset permille seq plate page`. Written
  when the book is closed and every 5 page turns, twice: `books.bak` is the same file, written
  first, and read when a power cut left `books.txt` empty. A book opens where it was left (the
  start of the page that holds the saved offset, so a re-layout never skips text; the page
  number tells a picture from the text page after it, which has the same offset); one read to
  the end opens at its start.
- **Home**: LASĪTAVA row (one card per `/books/<slug>/book.txt`; none, no row): books being
  read first (latest first), then the others A-Z. The card is `cover.555` (256 x 144, box
  filtered into the card a slice at a time) or a generated cover: the title on cloth in one of
  four of the product's colour pairs, picked by the slug. Read so far: a light line along the
  card's foot. The hero: the opening plate of the part being read, else the cover, else the
  first plate, else a generated book (title and author on its cloth); title 2x, "author,
  year", and a light-line bar with "34 %  3. NODAĻA" (or VĒL NAV LASĪTA / ILUSTRĒTA /
  IZLASĪTA). The book being read is also in TURPINĀT, second (after the last game played).
  A / SĀKT opens the book at its place, IZVĒLE at its contents.
- **Light line** while reading: each LED is an eighth of the book, from a faint glow to a
  soft one in its own colour as that eighth is read (`ledsReadProgress`), the sheet lit;
  the menu's resting line again when the book closes.
- **.555 pictures** are 256 x 144 RGB555 little endian, either raw (73 728 bytes) or after a
  4-byte size (uint16 width, height; 73 732 bytes, as the metadata's). The test card's
  converter is `hosttest/covers/book555.py` (meant to move to riga8-games `tools/book.py`).
- **As the mockup** (stream.py S4_books, since the mockup pass): portrait covers in the
  LASĪTAVA row (38 x 60: the cloth with the title, generated, in a thumb slot under its own
  key; the row is 24 px taller). The hero is the two lines of section 1 (the title with
  author, year and per cent; the book's `about:` line from book.txt), not the mockup's taller
  block with buttons: the playtest asked for a shorter hero, and the covers must not be cut.
  Still not as the mockup: the hero shows the book's plate, not a cover beside a text column.

## 7. TV and music

TV channels are NES ROMs from riga8-games in `/tv` (news, late show, vertical feed). The TV
row shows them as live tiles; idle on the home screen for a while: the TV takes over (the
upstream's attract mode only exists in bootloader builds). Music: the WAV
player, as a row.

### TV (as built, stage 3)

- **Channels**: every `.nes` in `/tv`, keyed by CRC like the games (their CRCs are computed
  each power-on, not kept in `crc.idx`), with the cards from `/metadata/NES` (`shelf: tv` keeps
  them out of the shelves). Only in the TV row (A-Z; none, no row), never in VISAS SPĒLES or
  TURPINĀT, and never added to the recently played list.
- **Tiles** look live: the card picture with scanlines, a band of light rolling down and a
  breathing on-air dot (top right, the light line's first colour). The hero: the channel's
  hero picture, title, tagline, a gold TIEŠRAIDE box and VISU DIENNAKTI.
- **A / SĀKT** starts the channel like a game. **B held 1 s** or PAUZE (UZ SĀKUMU) comes back
  home (`main.cpp`, `riga8v2::tvMode` 1).
- **Idle**: 3 minutes on the home (not reading, no music playing) with channels in `/tv`: a
  random channel starts in watch mode (`tvMode` 2), where any button comes straight back home.
  Without channels the screensaver comes after 2 minutes as before; while a book is open,
  after 15 minutes. (Upstream's attract mode only runs in bootloader builds; this is the
  home's own.)
- **As the mockup** (mockup 6): the row is KANĀLI; with the focus in it the hero is the
  channel with its TIEŠRAIDE box, its tagline and a ticker band running the channel's `ticker`
  items (metadata, `|` between items, `ticker_lv` for Latvian) with gold dots between them (the
  buttons SKATĪTIES and PROGRAMMA are in the hint bar). IZVĒLE on a channel opens PROGRAMMA: every channel
  with its `programme` items (`programme_lv`), A watches the focused one, B back.
- **Not yet**: the tile is the channel's still picture made to look live, not its picture
  now; no clock on the ticker (the console has no real-time clock).

## 8. LED colours per game

Each game's card gives the lights their own colours instead of the brand's pale gradient and
white glow: riga8-games' `leds:` line (docs/METADATA.md there), on the SD card as a tag in the
game's descr file, `<leds>#RRGGBB #RRGGBB #RRGGBB</leds>`.

- **The colours**: the first is the light line's left end, the second its right end (eight
  steps between them; one colour alone, a flat line), the third the backlight (left out: the
  first, dimmed to 160/256). Orange is fine here. Anything that is not `#RRGGBB`: no palette,
  the brand's colours. Read in `readMeta` (riga8home.cpp) into the game's 9 bytes `leds` and
  the `HAS_LEDS` flag (8 bytes more per game, about 3 KB of PSRAM for 400).
- **On the home**: with the focus on a game that has them (a card in a row, the hero, the game
  page) the resting lights are in its colours: the line's dim gradient and the backlight. They
  fade over a quarter of a second as the focus moves (`r8home::focusLedPalette`,
  `ledsMenuTick` in menu.cpp's home loop); a fast scroll chases from wherever the fade is, it
  does not jump. Anything else (books, music, settings, SĀC ŠEIT, the language page) or a game
  without the tag: the brand's colours.
- **In play**: a game started from the home (A, SĀKT, a TV channel, idle TV, a game picked in
  the recently played list that the home knows) keeps its colours for the whole play: the VU
  meter (its peak dot stays warm white), the line with the meter off, and the backlight.
  `r8home::ledPaletteOf(path)` before the home ends, then `ledsSetPlayPalette`, which keeps
  them in watchdog scratch[1..3] (each word a check byte and one colour), so they also
  survive the restart that loads a game on a board without PSRAM; main.cpp takes them
  (`ledsStartPlay`) as the game starts and goes back to the brand's (`ledsEndPlay`) when it
  ends; the home then fades to the focused game's. A game from the SD card's folders, or with
  no tag: the brand's. `menu()` clears what a game that could not start left behind.
- **Always the brand's**: the ident and the boot splash, the video mode probe and the reading
  progress. Gamma, GAISMAS and the current budget apply to every colour (riga8lights.cpp
  `show()`).
- **Host**: `hosttest/covers/home_host` prints the focus's palette with each shot
  (`leds #FFA010 #FF6000 #10D0C0` or `leds brand`) and the palette of a game it plays.
- **Not yet**: `leds-2:` to `leds-4:` (a game switching palettes in play) are not taken.

## Order

1. Merge upstream (attract mode) into the RĪGA-8 firmware (done).
2. Language setting and string table; PAUZE; hotkeys out.
3. Home screen with rows and heroes (works with the current metadata; heroes and LV texts
   arrive from riga8-games as its agent adds them).
4. Ident and sting; console-info block.
5. Reading font and Lasītava.
6. TV row and idle TV.
