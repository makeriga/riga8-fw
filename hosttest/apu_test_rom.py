#!/usr/bin/env python3
"""Write an NROM iNES file that plays fixed APU notes (for APU pitch tests).

  python3 hosttest/apu_test_rom.py out.nes [mask]   # mask: hex $4015 bits (1=P1 2=P2 4=tri), default 7

Timeline (NTSC frames, 60/s), after init:
  pulse 1 = A4 (period 253), pulse 2 = A4, triangle = A3 (period 253)
  all three play from the start; the triangle is stopped (linear counter
  reloaded to 0 via $4008=0x80 -> halt flag, $4017 clock) at frame ~120.
The program then spins forever; the stop is done by writing $4015 length
via a countdown on the NMI-free frame counter polled on PPU vblank ($2002).
"""
import sys

PRG = bytearray()
MASK = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x07   # channels to enable


def emit(*b):
    PRG.extend(b)


def lda(v): emit(0xA9, v)
def sta(a): emit(0x8D, a & 0xFF, a >> 8)
def ldx(v): emit(0xA2, v)


# reset: sei, cld, ldx #$ff, txs
emit(0x78, 0xD8, 0xA2, 0xFF, 0x9A)
lda(0x00); sta(0x2000); sta(0x2001)
# APU init: frame counter 4-step, IRQ off; enable pulse1, pulse2, triangle
lda(0x40); sta(0x4017)
lda(MASK); sta(0x4015)
# pulse 1: duty 50%, const volume 15 ; period 253 = $0FD, length halt
lda(0xBF); sta(0x4000)
lda(0x08); sta(0x4001)      # sweep off (negate-less, muting handled by period)
lda(0xFD); sta(0x4002)
lda(0x08 | 0x00); sta(0x4003)  # high bits 0 -> period 253 ; length index 1 (halt on)
# pulse 2 identical
lda(0xBF); sta(0x4004)
lda(0x08); sta(0x4005)
lda(0xFD); sta(0x4006)
lda(0x08); sta(0x4007)
# triangle: control/halt = 1 (length counter infinite), linear reload 127
lda(0xFF); sta(0x4008)
lda(0xFD); sta(0x400A)
lda(0x08); sta(0x400B)
# wait N vblanks. Y = number of frames; loop: wait vblank via $2002 bit7
ldx(120)
wait_frame = len(PRG)
# w1: bit $2002 / bpl w1  (wait for vblank set)
emit(0x2C, 0x02, 0x20)              # BIT $2002
emit(0x10, 0xFB)                    # BPL -5
# w2: wait for vblank clear (reading $2002 clears it): BIT again then loop
emit(0xCA)                          # DEX
emit(0xD0, (wait_frame - (len(PRG) + 2)) & 0xFF)  # BNE wait_frame
# stop the triangle: disable channel via $4015 = pulse only
lda(MASK & 0x03); sta(0x4015)
end = len(PRG)
emit(0x4C, (0x8000 + end) & 0xFF, (0x8000 + end) >> 8)   # JMP *

assert len(PRG) < 0x7FFA
prg = bytes(PRG) + bytes(0x4000 - len(PRG) - 6)
prg += bytes([0x00, 0x80, 0x00, 0x80, 0x00, 0x80])   # NMI, RESET, IRQ -> $8000
hdr = b"NES\x1a" + bytes([1, 1, 0, 0]) + bytes(8)
chr_ = bytes(0x2000)
out = sys.argv[1] if len(sys.argv) > 1 else "apu_test.nes"
open(out, "wb").write(hdr + prg + chr_)
print("wrote", out)
