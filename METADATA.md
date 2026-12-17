# Game metadata on the SD card

The rom browser shows box art, a description and a preview for every game it finds
metadata for. The files follow the **pico-infonesPlus metadata standard** (the same tree
the upstream metadata packs use), keyed by the ROM's CRC, plus one RĪGA-8 extension for
the preview clip. A card can hold the upstream pack for commercial games and the RĪGA-8
games' own metadata side by side.

## Layout

```
/metadata/NES/descr/<C>/<CRC>.txt          text (standard)
/metadata/NES/images/160/<C>/<CRC>.555     box art, RGB555 (standard, HSTX builds: RĪGA-8)
/metadata/NES/images/160/<C>/<CRC>.444     the same, RGB444 (standard, PicoDVI builds)
/metadata/NES/video/<C>/<CRC>.r8m          preview clip or slideshow (RĪGA-8 extension)
/metadata/NES/images/hero/<C>/<CRC>.555    the home screen's hero banner, 256 x 144 (RĪGA-8)
/metadata/NES/crc.idx                      the console's own: name, size, date and CRC per ROM
```

- `<CRC>`: CRC-32 (IEEE, as zlib's `crc32`) of the `.nes` file **without its 16-byte iNES
  header**, eight upper-case hex digits. `<C>` is its first digit. This is the
  [retro-go-covers](https://github.com/ducalex/retro-go-covers) convention the firmware uses
  (`crcOffset` in `pico_shared/menu.cpp`).
- FAT is case-insensitive; the firmware opens the lower-case paths above.
- Any file may be missing. Without text the card shows the file name; without box art the
  strip shows a generated tile; without a preview the preview screen shows the box art.

## Text: `descr/<C>/<CRC>.txt`

UTF-8, one tag per field, in any order. Unknown tags are ignored, so other readers can add
theirs. `&amp; &lt; &gt; &quot; &apos;` and `&#NNN;` are decoded.

```xml
<name>ŠPROTU KĀRBA</name>
<tagline>Falling-block puzzle in a sprat tin</tagline>
<genre>Puzzle</genre>
<players>1-2</players>
<releasedate>20260101T000000</releasedate>
<developer>MAKE RIGA</developer>
<publisher>MAKE RIGA</publisher>
<rating>0.8</rating>
<desc>Every block is a sprat ... (the description, as long as it needs to be)</desc>
```

| Tag | Shown as | Notes |
|---|---|---|
| `name` | the card's title (2 lines at most) | standard |
| `tagline` | the line under the title | RĪGA-8; the card falls back to `genre`. Must wrap (at word breaks) into 2 lines of 24 |
| `genre` | in the info line, and on the details page | standard |
| `players` | "1-2 PLAYERS" | standard |
| `releasedate` | the year (details page: month and year) | standard, `YYYYMMDDT000000` |
| `developer`, `publisher` | details page | standard |
| `rating` | stars on the details page | standard, `0.0` to `1.0`; leave it out for our own games |
| `desc` | the scrolling description | standard. Plain text; a blank line inside the tag (two newlines) starts a new paragraph, single newlines are spaces. Write 300-1200 characters: the card scrolls it, the details page shows all of it. |
| `tagline_lv`, `desc_lv` | the same in Latvian | RĪGA-8; shown when the console is set to LV, else the English ones |
| `modes` | the DIVIEM row, the info line, the game page's buttons | RĪGA-8; any of `solo coop versus turns cpu`. The button picked is passed to the game ($5FFF bits 4-6, riga8-games docs/CONSOLE.md) |
| `shelf` | the home screen's row | RĪGA-8; one of riga8-games docs/METADATA.md's shelves, `tv` for a TV channel, `tools` for an app (the RĪKI row, never among the games) |
| `ticker`, `ticker_lv` | a TV channel's ticker band in the hero | RĪGA-8; short headlines, `|` between them |
| `programme`, `programme_lv` | a TV channel in PROGRAMMA | RĪGA-8; what it shows, `|` between the items |

The console's font has capital letters only: lower case is shown as capitals. It draws
printable ASCII and the Latvian letters Ā Č Ē Ģ Ī Ķ Ļ Ņ Š Ū Ž (either case); typographic
quotes, dashes and the ellipsis become their ASCII look-alikes, anything else is left out
(no `·`, no emoji). The card is 24 characters wide: `name` and `tagline` must each wrap
into 2 lines. On the details page a name of at most 13 characters per line is drawn at 2x.

## Box art: `images/160/<C>/<CRC>.555`

Little endian: `uint16 width`, `uint16 height`, then `width * height` pixels, row by row.
`.555` pixels are `r << 10 | g << 5 | b` (5 bits each), `.444` pixels `r << 8 | g << 4 | b`
(4 bits each). Width 160 (the standard), height up to 224 (the console takes up to 240): a
portrait box cover, like the upstream packs. The console box-filters it to the sizes it shows. The strip shows it at 44 x 60, the preview screen and the details page
larger, so draw it to read at that size: a big title and a clear picture.

## Preview: `video/<C>/<CRC>.r8m` (RĪGA-8)

A looping gameplay clip (from the game's attract mode) or a slideshow of screenshots, shown
on the preview screen. Little endian, pixels RGB555 as above:

```
0   4  magic "R8M1"
4   2  preview width (128)          6  2  preview height (120)
8   2  preview frame count          10 2  ticks per frame (1/60 s)
12  1  flags: bit 0 = cross-fade between frames (slideshows)
13  1  reserved                     14 2  thumbnail width (64)
16  2  thumbnail height (60)        18 14 reserved, zero
32     thumbnail pixels (64 x 60), then the preview frames one after the other
```

At most 64 frames. The thumbnail is used in the strip when there is no box art.

## Making the files

- Our games: `tools/metadata.py` in [riga8-games](https://github.com/makeriga/riga8-games)
  builds the whole tree from the built ROMs and each game's `metadata.txt`; see its
  `docs/METADATA.md`. The release zip carries it.
- Any other ROM: `tools/r8meta.py` in this repository (`r8meta.py game ROM SD_ROOT ...`).

## What the console does with them

- **The home screen** (UI v2, docs/UI_V2.md): the hero banner from `images/hero` (else the
  preview's first frame, a band of the box art, or a generated picture), the rows by `shelf`
  and `modes`, the texts in the console's language, the TV channels' ticker and programme.

- **Cover browser** (rom browser, RĪGA-8): a folder with ROMs gets the cover view when the
  card has a `/metadata/NES` folder. The CRCs of the folder's ROMs are worked out in the
  background (nearest the highlight first) and remembered in `/metadata/NES/crc.idx`
  (name, size, date and CRC per line; delete it to have them worked out again).
- **Info card**: title, tagline, players / year / genre, and the description, which scrolls
  by itself after a moment on a game.
- **Details page** (START on a game): the box art large, every field, the description to
  read at your own pace (UP / DOWN), A to play.
