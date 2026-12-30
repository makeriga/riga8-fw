#!/bin/bash
# Compile the production loader with deterministic FatFs and PSRAM faults.
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed -n '/^    static .*void \*loadRomOnce(/,/^    bool isRomAlreadyInFlash(/{ /bool isRomAlreadyInFlash(/!p; }' pico_shared/FrensHelpers.cpp > "$tmp/loader.inc"
g++ -std=c++17 -fsanitize=address,undefined -I "$tmp" hosttest/rom_retry_test.cpp -o "$tmp/test"
"$tmp/test"
