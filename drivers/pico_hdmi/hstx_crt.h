#ifndef HSTX_CRT_H
#define HSTX_CRT_H
/*
 * The CRT look (scanline type HSTX_SCANLINE_CRT, see scanline_callbackfunc in
 * hstx.c): a picture tube's scanlines and phosphor glow on the 640x480 picture.
 * Plain C without SDK dependencies, so the host preview
 * (hosttest/crt_preview.cpp) draws the same picture as the console.
 *
 * Every source row is shown on two output lines, as for the other scanline
 * types:
 *   - the first line is the row with a soft horizontal glow: where a pixel's
 *     neighbour differs, the output pixel next to it takes 1/4 of the
 *     neighbour, so an edge steps black, 1/4, 3/4, white instead of a sharp
 *     LCD step; inside a run of 3 the middle pixel stays as it is;
 *   - the second line is the scanline: the first line dimmed by a curve that
 *     keeps bright colours brighter, as a CRT's beam grows wider with its
 *     brightness and fills more of the gap (a gentle bloom). Per 5-bit channel
 *     c: c / 2 below 16, c / 2 + (c - 16) / 2 from 16 up (31 -> 22, 24 -> 16,
 *     20 -> 12, 16 -> 8, 8 -> 4).
 * The second line is the first one dimmed, read back from the line buffer the
 * first was drawn into (crt_line in hstx.c), so a row's glow is worked out once.
 *
 * No divides, no tables, no floats: each function works on two RGB555 pixels
 * in one 32-bit word (bits 0-14 and 16-30; bits 15 and 31 are ignored)
 * without carries between the channels.
 *
 * Cost, from the RĪGA-8 build's code (Cortex-M33, -O3), at 378 MHz. The
 * callback has to be done within a line, ~12000 cycles; to be safe, within
 * the 640 active pixels, ~9600 cycles at 640x480 (~10000 in the 720 modes):
 *   - first line, 8:7: 86 instructions per 7 source pixels (16 output
 *     pixels), all in registers: ~3700 cycles, ~10 us;
 *   - second line: 9 instructions per word: ~3100 cycles, ~8 us;
 *   - first line, 1:1: 15 instructions per word: ~5300 cycles, ~14 us;
 *   - a second line drawn in full (after a resync or a change of mode): the
 *     two together, ~6800 cycles in 8:7.
 * For comparison the simple 8:7 scanlines take ~1500 cycles, the LCD grille
 * ~1800. HSTX_DEBUG=1 (video_output.c) prints the longest callback of each
 * second (cb_max).
 *
 * The functions are always inlined: the scanline callback runs from RAM and
 * must not call into flash.
 */
#include <stdint.h>

#define HSTX_CRT_INLINE static inline __attribute__((always_inline))

/// Per-channel average of two pairs of RGB555 pixels, rounded down. Exact for
/// equal inputs, so a flat colour keeps its value.
HSTX_CRT_INLINE uint32_t hstx_crt_avg(uint32_t a, uint32_t b)
{
    return (a & b) + (((a ^ b) & 0x7BDE7BDEu) >> 1);
}

/// The glow at the edge between two source pixels a (left) and b (right), given
/// as x = a | b << 16: per channel 3/4 a + 1/4 b in the low half (the output
/// pixel of a next to b) and 3/4 b + 1/4 a in the high half (b's next to a).
/// Both are exact where a equals b.
HSTX_CRT_INLINE uint32_t hstx_crt_edge(uint32_t x)
{
    const uint32_t e = hstx_crt_avg(x, (x >> 16) | (x << 16)); // (a + b) / 2 in both halves
    return hstx_crt_avg(x, e);
}

/// The scanline: per channel c / 2, plus (c - 16) / 2 where c >= 16, i.e.
/// about max(c / 2, c - 8). The sum is at most 22, so no carry leaves a channel.
HSTX_CRT_INLINE uint32_t hstx_crt_dim(uint32_t x)
{
    const uint32_t half = (x >> 1) & 0x3DEF3DEFu;     // c / 2
    const uint32_t hi = (x >> 4) & 0x04210421u;       // 1 in each channel with c >= 16
    const uint32_t lo = x & ((hi << 4) - hi);         // c - 16 there, 0 elsewhere
    return half + ((lo >> 1) & 0x1CE71CE7u);          // + (c - 16) / 2
}

/// The second line of a pair: `words` words of the first line `src`, dimmed.
/// src may be dst.
HSTX_CRT_INLINE void hstx_crt_dim_line(uint32_t *dst, const uint32_t *src, uint32_t words)
{
#pragma GCC unroll 4
    for (uint32_t i = 0; i < words; i++)
        dst[i] = hstx_crt_dim(src[i]);
}

/// The first line of a pair in 8:7: 252 source pixels from sp scaled to 576
/// output pixels (288 words) at dst, in the pattern of the 8:7 path in hstx.c:
/// each group of 7 pixels p0..p6 becomes 16 output pixels,
///   p0 p0 | p1 p1 | p2 p2 p2 | p3 p3 | p4 p4 | p5 p5 p5 | p6 p6
/// with the glow on the first and last pixel of each run (L and R below) and
/// the middle of a run of 3 as it is. The pixels just outside, sp[-1] and
/// sp[252], are read as the outer neighbours.
///
/// Edge word y_i = hstx_crt_edge(p_i | p_i+1 << 16) holds R_i (p_i next to
/// p_i+1) low and L_i+1 high, so the words are
///   L0 R0 | L1 R1 | L2 p2 | R2 L3 | R3 L4 | R4 L5 | p5 R5 | L6 R6
/// where three words are edge words as they are.
HSTX_CRT_INLINE void hstx_crt_line_87(uint32_t *dst, const uint16_t *sp)
{
    uint32_t yl = hstx_crt_edge(sp[-1] | ((uint32_t)sp[0] << 16)); // L0 high
    for (int g = 0; g < 36; g++)
    {
        const uint32_t p2 = sp[2], p5 = sp[5];
        const uint32_t y0 = hstx_crt_edge(sp[0] | ((uint32_t)sp[1] << 16));
        const uint32_t y1 = hstx_crt_edge(sp[1] | (p2 << 16));
        dst[0] = (yl >> 16) | (y0 << 16);
        dst[1] = (y0 >> 16) | (y1 << 16);
        dst[2] = (y1 >> 16) | (p2 << 16);
        dst[3] = hstx_crt_edge(p2 | ((uint32_t)sp[3] << 16));
        dst[4] = hstx_crt_edge(sp[3] | ((uint32_t)sp[4] << 16));
        dst[5] = hstx_crt_edge(sp[4] | (p5 << 16));
        const uint32_t y5 = hstx_crt_edge(p5 | ((uint32_t)sp[6] << 16));
        yl = hstx_crt_edge(sp[6] | ((uint32_t)sp[7] << 16)); // sp[7]: p0 of the next group
        dst[6] = p5 | (y5 << 16);
        dst[7] = (y5 >> 16) | (yl << 16);
        dst += 8;
        sp += 7;
    }
}

/// The first line of a pair in 1:1: `pairs` words of source pixel pairs from
/// src doubled to 4 * pairs output pixels (2 * pairs words) at dst, each pixel
/// as L R like in 8:7. The outermost pixels are their own outer neighbours.
/// pairs >= 1.
HSTX_CRT_INLINE void hstx_crt_line_11(uint32_t *dst, const uint32_t *src, uint32_t pairs)
{
    uint32_t yl = src[0] << 16; // L of the first pixel: the pixel itself
    uint32_t x = src[0];
    for (uint32_t i = 1; i < pairs; i++)
    {
        const uint32_t next = src[i];
        const uint32_t y0 = hstx_crt_edge(x);                         // pixels a, b of x
        const uint32_t y1 = hstx_crt_edge((x >> 16) | (next << 16)); // b and the next a
        dst[0] = (yl >> 16) | (y0 << 16);
        dst[1] = (y0 >> 16) | (y1 << 16);
        dst += 2;
        yl = y1;
        x = next;
    }
    const uint32_t y0 = hstx_crt_edge(x);
    dst[0] = (yl >> 16) | (y0 << 16);
    dst[1] = (y0 >> 16) | (x & 0xFFFF0000u); // R of the last pixel: the pixel itself
}

#endif // HSTX_CRT_H
