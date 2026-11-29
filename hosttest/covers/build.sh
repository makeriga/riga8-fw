#!/bin/bash
# Build the cover browser host harness (hosttest/covers/covers_host). See README.md.
# The two pico_shared sources are compiled through links in obj/, so that their
# #include "FrensHelpers.h" etc. find the host shims first, not pico_shared's own headers.
set -e
cd "$(dirname "$0")"
mkdir -p obj
ln -sf ../../../pico_shared/riga8ui.cpp obj/riga8ui.cpp
ln -sf ../../../pico_shared/riga8covers.cpp obj/riga8covers.cpp
for h in riga8ui.h riga8covers.h riga8_brand.h vumeter.h; do ln -sf ../../../pico_shared/$h obj/$h; done
g++ -O1 -g -fsanitize=address,undefined -std=gnu++17 -DRIGA8_BRANDING=1 -DHSTX=1 \
  -I shim -I obj \
  -o covers_host covers_host.cpp obj/riga8ui.cpp obj/riga8covers.cpp "$@"
echo "built: hosttest/covers/covers_host"
