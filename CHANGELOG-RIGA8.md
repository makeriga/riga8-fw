# RĪGA-8 firmware changes

Versions and the release steps are in [docs/VERSIONING.md](docs/VERSIONING.md). `CHANGELOG.md` is the upstream emulator's (pico-infonesPlus) and stays as it is.

## 1.0.0 (not released yet)

The first release for the R1 consoles: 2 MB PSRAM, 14 lights, and controllers soldered on 1.2 m cables. **The controller ports need the 150 Ω rework** (R71, R72, R76, R77; riga-8 `01-main-board/controller-ports-2026-12-24.md`).

- **Home:**
  - big box-art cards;
  - TURPINĀT, VISAS SPĒLES, DIVIEM, shelves, LASĪTAVA, KANĀLI, RĪKI and MŪZIKA;
  - a game page with one SPĒLĒT button and LĪDZĪGAS.
- **Saves:**
  - `.SAV`, save states and settings survive a power cut;
  - a damaged save state is refused and the game goes on;
  - IELĀDĒT keeps the newest records in 12, 13 and 14.
- **Controllers:**
  - PULTS PĀRBAUDE with press counts and a signal-error count;
  - the clock is held low through the latch, reads are slower, and no reads happen while LED data is sending.
- **Firmware update:** hold IZVĒLE + SĀKT while plugging in the power, and the console starts as a USB drive.
- **SD cards:** FAT16, FAT32 and exFAT, GPT, Latvian letters in file names, and a card swapped while the console is on.
- **Version:** shown at the foot of IESTATĪJUMI, in the boot log and in `picotool info`.
- **TITRI:** the Make Riga team under KONSOLE UN SPĒLES: Rihards, Reinis, Ronijs, Lauma.
- **LASĪTAVA:** book text with more room: 15 px lines (13 per page) and 6 px between words. A saved place opens on the page that holds it.

Tested with the games card f92cc57.
