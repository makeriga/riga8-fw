#!/usr/bin/env python3
"""Write an iNES file that reads the RĪGA-8 console info ($5FF8-$5FFF, riga8-games
docs/CONSOLE.md) and shows what it got, for the host harness.

  python3 hosttest/console_info_rom.py out.nes [mapper]   # mapper: 0 (NROM, default) or 2 (UxROM)

At reset (rendering off) it copies $5FF7-$5FFF to CPU RAM $0300-$0308 and to the first nine
bytes of nametable 0 (PPU $2000), then spins. $5FF7 is outside the block: it reads as open bus
($5F), so the copy also shows where the block starts. Check with NES_DUMP_VRAM=1 (ppuram.bin at
offset $2000), see hosttest/README.md.
"""
import sys

mapper = int(sys.argv[2]) if len(sys.argv) > 2 else 0
PRG = bytearray()


def emit(*b):
    PRG.extend(b)


# reset: sei, cld, ldx #$ff, txs; rendering off
emit(0x78, 0xD8, 0xA2, 0xFF, 0x9A)
emit(0xA9, 0x00, 0x8D, 0x00, 0x20, 0x8D, 0x01, 0x20)   # LDA #0, STA $2000, STA $2001
emit(0x2C, 0x02, 0x20)                                  # BIT $2002 (reset the address latch)
emit(0xA9, 0x20, 0x8D, 0x06, 0x20)                      # LDA #$20, STA $2006
emit(0xA9, 0x00, 0x8D, 0x06, 0x20)                      # LDA #$00, STA $2006
# ldx #0 ; loop: lda $5FF7,x ; sta $0300,x ; sta $2007 ; inx ; cpx #9 ; bne loop
emit(0xA2, 0x00)
loop = len(PRG)
emit(0xBD, 0xF7, 0x5F)                                  # LDA $5FF7,X
emit(0x9D, 0x00, 0x03)                                  # STA $0300,X
emit(0x8D, 0x07, 0x20)                                  # STA $2007
emit(0xE8)                                              # INX
emit(0xE0, 0x09)                                        # CPX #9
emit(0xD0, (loop - (len(PRG) + 2)) & 0xFF)              # BNE loop
end = len(PRG)
emit(0x4C, (0x8000 + end) & 0xFF, (0x8000 + end) >> 8) # JMP *

prg = bytes(PRG) + bytes(0x4000 - len(PRG) - 6)
prg += bytes([0x00, 0x80, 0x00, 0x80, 0x00, 0x80])     # NMI, RESET, IRQ -> $8000 ($C000 mirror)
hdr = b"NES\x1a" + bytes([1, 1, (mapper & 0x0F) << 4, mapper & 0xF0]) + bytes(8)
out = sys.argv[1] if len(sys.argv) > 1 else "console_info.nes"
open(out, "wb").write(hdr + prg + bytes(0x2000))
print("wrote", out)
