#!/bin/bash
# Build the cover browser host harness (hosttest/covers/covers_host). See README.md.
# The two pico_shared sources are compiled through links in obj/, so that their
# #include "FrensHelpers.h" etc. find the host shims first, not pico_shared's own headers.
set -e
cd "$(dirname "$0")"
mkdir -p obj
for c in riga8ui.cpp riga8covers.cpp riga8cards.cpp riga8lang.cpp riga8home.cpp riga8reader.cpp; do ln -sf ../../../pico_shared/$c obj/$c; done
for h in riga8ui.h riga8covers.h riga8cards.h riga8lang.h riga8_brand.h riga8_ident.h riga8_home_assets.h riga8home.h riga8reader.h riga8padtest.h riga8_read_font.h recentgames.h vumeter.h; do ln -sf ../../../pico_shared/$h obj/$h; done
# the console's allocator, for R8_LWMEM_KB (shim/host_fs.cpp)
gcc -O1 -g -c -I shim -I ../../pico_shared/drivers/lwmem/lwmem/src/include ../../pico_shared/drivers/lwmem/lwmem/src/lwmem/lwmem.c -o obj/lwmem.o
g++ -O1 -g -fsanitize=address,undefined -std=gnu++17 -DRIGA8_BRANDING=1 -DHSTX=1 \
  -I shim -I obj -I ../../pico_shared/drivers/lwmem/lwmem/src/include \
  -o covers_host covers_host.cpp shim/host_fs.cpp obj/riga8ui.cpp obj/riga8covers.cpp obj/riga8lang.cpp obj/lwmem.o "$@"
echo "built: hosttest/covers/covers_host"
# the UI v2 cards: ident, PAUZE, IESTATĪJUMI (cards_host.cpp)
g++ -O1 -g -fsanitize=address,undefined -std=gnu++17 -DRIGA8_BRANDING=1 -DHSTX=1 \
  -I shim -I obj \
  -o cards_host cards_host.cpp obj/riga8ui.cpp obj/riga8cards.cpp obj/riga8lang.cpp "$@"
echo "built: hosttest/covers/cards_host"
# the home screen (home_host.cpp)
g++ -O1 -g -fsanitize=address,undefined -std=gnu++17 -DRIGA8_BRANDING=1 -DHSTX=1 \
  -I shim -I obj -I ../../pico_shared/drivers/lwmem/lwmem/src/include \
  -o home_host home_host.cpp shim/host_fs.cpp obj/riga8ui.cpp obj/riga8cards.cpp obj/riga8lang.cpp obj/riga8home.cpp obj/riga8reader.cpp obj/lwmem.o "$@"
echo "built: hosttest/covers/home_host"
