#!/bin/bash
# Save states on the console's own FatFs (a RAM disk), with the power cut or the card failing at
# every sector: state_card_test.cpp. Usage: hosttest/state_card_test.sh ROM.nes [ROM.nes...]
set -eo pipefail
cd "$(dirname "$0")/.."
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
FATFS=pico_shared/drivers/pico_fatfs/fatfs
# the console's settings, plus f_mkfs to make the disk
sed 's/^#define FF_USE_MKFS\s.*/#define FF_USE_MKFS 1/' $FATFS/conf/ffconf.h > "$OUT/ffconf.h"
# FatFs's DWORD is 32 bits, the core's is a long (64 bits on this host): keep them apart
printf '#pragma once\n#define DWORD FF_DWORD\n#include "fatfs/ff.h"\n#undef DWORD\n' > "$OUT/ff.h"
for f in ff ffsystem ffunicode; do gcc -O2 -g -w -I $FATFS -I "$OUT" -c $FATFS/$f.c -o "$OUT/$f.o"; done
g++ -O2 -g -w -fsanitize=address -std=gnu++17 \
  -DPICO_RP2350=1 -DNDEBUG -DPICO_NO_HARDWARE=1 -DINFONES_CONSOLE_INFO=1 -DHOST_REAL_FATFS=1 \
  -I "$OUT" -I ${FATFS%/fatfs} -I $FATFS -I hosttest/shim -I infones -I pico_lib -I pico_shared -I . \
  -o "$OUT/state_card_test" hosttest/state_card_test.cpp hosttest/stubs.cpp ${STATE_CPP:-state.cpp} \
  infones/{InfoNES,K6502,InfoNES_Mapper,InfoNES_pAPU,InfoNES_pAPU_Vrc7,InfoNES_Region,InfoNES_NSF,InfoNES_FDS}.cpp \
  "$OUT"/ff.o "$OUT"/ffsystem.o "$OUT"/ffunicode.o
for rom in "$@"; do
  echo "== $rom"
  "$OUT/state_card_test" "$rom" | grep '^FAT\|^exFAT\|^mapper'
done
