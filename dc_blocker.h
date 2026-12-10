// One-pole DC blocking high-pass for the mixed APU output, in fixed point.
//
//   dc += alpha * (x - dc);   y = x - dc;
//
// The state keeps DC_FRAC_BITS fractional bits. The previous filter
// (dc += (raw - dc) >> 10 on plain integers) had a dead zone: for
// 0 <= raw - dc < 1024 the shift gave 0, so a DC offset below ~1023 raw
// units (a good part of the mixer's range) was never removed at all.
// With 12 fractional bits and rounding the dead zone is below 0.05 raw units.
//
// alpha = 187 / 65536 = 0.002853 -> fc = alpha * fs / (2 * pi) = 20.0 Hz at
// 44.1 kHz. The multiply is 32x32->64 (a single SMULL on Cortex-M33).
#pragma once
#include <stdint.h>

namespace DcBlocker
{
constexpr int DC_FRAC_BITS = 12;
constexpr int32_t DC_ALPHA_Q16 = 187;

// raw: mixer sum (|raw| < 2^18 keeps the Q12 state inside 32 bits).
// Returns (raw - dc) * 2, the level the mixers always used after the filter.
static inline int process2x(int32_t &dc_q12, int raw)
{
    const int32_t x = raw * (1 << DC_FRAC_BITS);
    dc_q12 += (int32_t)(((int64_t)(x - dc_q12) * DC_ALPHA_Q16 + 32768) >> 16);
    return (x - dc_q12) >> (DC_FRAC_BITS - 1);
}
} // namespace DcBlocker
