# RĪGA-8 firmware changes

Versions and the release steps are in [docs/VERSIONING.md](docs/VERSIONING.md). `CHANGELOG.md` is the upstream emulator's (pico-infonesPlus) and stays as it is.

## 1.1.1 (2026-12-30)

- Both controller ports now use 4 mA drive and slow slew on CLK and LATCH to reduce false button presses on R1 boards with 100 Ω series resistors. The controller clock stays at 20.83 kHz. Invalid controller 2 reads are ignored during play and remain visible in the controller test.
- PSRAM now runs at 75.6 MHz with 256-byte transaction boundaries. A startup check tests both ends of the chip before use.
- Game loading closes failed reads and retries once after remounting the SD card on a transient open error, failed read or short read. UART logs include the failed operation and retry result.
- Settings, saves and SD card layout are unchanged.

R1 testing used diagnostic firmware on a previously affected unit. The first run recorded 18 incorrect B reads out of 160 with both ports at 4 mA slow. The repeat recorded zero out of 640 at that setting. The exact SD card revision was not recorded.

## 1.1.0 (2026-12-29)

- **Diagnostics line** (SERVISS > DIAGNOSTIKA, or hold A + B while plugging in the power): the top line of every screen and game shows:
  - why the console last reset: POR power-on, BOR a supply dip (brown-out), RUN the reset line, SWR a software restart, WDT the watchdog;
  - the chip's temperature, the seconds since power-on and the core voltage;
  - `!` when the core regulator is out of regulation.
- The reset cause also goes to the UART at every boot.
- **Reset counters:** every unexpected reset is counted and shown in the DIAGNOSTIKA description and on the line (`B`, `R`, `W`):
  - BOR, a supply dip;
  - RUN, the reset line;
  - WDT, the watchdog or a software restart (also after every saved video mode);
  - GLT, the glitch detector.

  Power-on is not counted, so a healthy console never writes the card for this. The counters clear with the settings.
- **Brown-out guards:**
  - the core runs at **1.40 V instead of 1.50 V**, at the same 378 MHz. The margin test (29 Dec, one console, 06 JŪRMALAS ŠOSEJA 3D) passed at 1.25 V and failed at 1.20 V. Less core current, less heat;
  - the LEDs' current may rise by at most about 25 mA a frame, so strikes, flashes and VU peaks become slopes instead of steps;
  - the LED current budgets are lower: 100 / 400 / 600 mA for Default USB / 1.5 A / 3 A sources, from 150 / 600 / 1000;
  - at power-on, the SD card, the video output and the rest start about 20 ms apart.
- **Tested:** the console that reset with BOR (brown-out), first at random and then during the intro, ran 1.1.0-rc.2 for about 4400 s with no reset. The same code as 1.1.0, only the version differs. The 1.40 V margin is measured on that one console only.
- **Settings are reset once** (settings format 117, for the counters): language, LED level, music and the other IESTATĪJUMI go back to their defaults. Saves, records and the video mode are kept.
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
