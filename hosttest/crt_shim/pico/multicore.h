// Host shim for compiling pico_shared/drivers/pico_hdmi/hstx.c in the CRT
// preview (hosttest/crt_preview.cpp): the Pico SDK pieces hstx.c names.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define __not_in_flash_func(f) f
static inline void __dmb(void) {}
static inline void tight_loop_contents(void) {}
static inline void multicore_launch_core1_with_stack(void (*entry)(void), uint32_t *stack, size_t bytes)
{
    (void)entry;
    (void)stack;
    (void)bytes;
}
static inline void multicore_reset_core1(void) {}
