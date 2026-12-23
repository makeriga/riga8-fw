// Host shim (CRT preview): the timer calls in hstx_paceFrame, never run there.
#pragma once
#include <stdint.h>

typedef uint64_t absolute_time_t;
static inline absolute_time_t get_absolute_time(void) { return 0; }
static inline absolute_time_t make_timeout_time_us(uint64_t us) { return us; }
static inline absolute_time_t delayed_by_us(absolute_time_t t, uint64_t us) { return t + us; }
static inline int64_t absolute_time_diff_us(absolute_time_t from, absolute_time_t to) { return (int64_t)(to - from); }
static inline void sleep_until(absolute_time_t t) { (void)t; }
