# RĪGA-8 firmware changes

Versions and the release steps are in [docs/VERSIONING.md](docs/VERSIONING.md). `CHANGELOG.md` is the upstream emulator's (pico-infonesPlus) and stays as it is.

## 1.1.0 (not released yet)

- **Diagnostics line** (SERVISS > DIAGNOSTIKA, or hold A + B while plugging in the power): the top line of every screen and game shows:
  - why the console last reset: POR power-on, BOR a supply dip (brown-out), RUN the reset line, SWR a software restart, WDT the watchdog;
  - the chip's temperature, the seconds since power-on and the core voltage;
  - `!` when the core regulator is out of regulation.
- The reset cause also goes to the UART at every boot.
- A spare bit in the settings file holds the switch: existing settings are kept, and it is off.
- The 1.0.0 changelog named bbd9db7 as the card to ship; the card the owner has now is 916b2b3, bbd9db7 without the preview videos and `.444` box art. Checked with 1.0.0 in the 2 MB simulation and on a FAT32 image; not yet on a console.

## 1.0.0 (2026-12-28)

The first release for the R1 consoles: 2 MB PSRAM, 14 lights, and controllers soldered on 1.2 m cables. **The controller ports need the 100 Ω rework** (R71, R72, R76, R77: 1 k → 100 Ω; riga-8 `01-main-board/eco-r2.md`, ECO 1).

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

Tested on a console with the games card f92cc57. The card planned to ship with it, bbd9db7, has been tested in the emulator only.
