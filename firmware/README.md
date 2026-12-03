# RĪGA-8 firmware build

`RIGA8.uf2`: the current firmware for the RĪGA-8 console, built from this branch (`riga8`)
with `./bld.sh -c 16` (Pico SDK 2.3.1, arm-none-eabi-gcc 13.2). Hold BOOTSEL (or the
SELECT+START+UP+A combo for 2 s in a game) and copy it to the RP2350 drive.

Built from commit `fe201fa`. Rebuild and replace it when the firmware changes:

```sh
git submodule update --init --recursive
PICO_SDK_PATH=/path/to/pico-sdk ./bld.sh -c 16
cp releases/piconesPlus_Riga8_arm.uf2 firmware/RIGA8.uf2   # and update the commit above
```

What it has: the "Keep this picture?" video mode probe at first boot (640x480p60,
720x480p60, 720x576p50; hold SELECT at power-on to run it again), always overclocked
(378 MHz), the cover browser with box art, previews and descriptions from `/metadata/NES`
on the SD card (METADATA.md; the riga8-games release zip has them for every game).

`tv-test/` holds older single-purpose test builds from the TV investigation.
