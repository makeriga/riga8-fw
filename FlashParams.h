#pragma once
#include "FrensHelpers.h"
#include "hardware/flash.h"
#include "hardware/watchdog.h"
#include "pico/multicore.h"
#include <cstddef>

#define FLASHPARAM_MAGIC "FRENS01"
#define FLASHPARAM_ADDRESS (((uintptr_t)&__flash_binary_end + 0xFFF) & ~0xFFF)
// Marks the options word as written by firmware that knows about it. Sectors
// written before it existed hold uninitialised stack bytes in the padding, so
// FLASHPARAM_MAGIC alone cannot tell a real options word from garbage.
#define FLASHPARAM_OPTIONS_MAGIC 0x3154504Fu // "OPT1"
// Option bits.
// Bit 0 was the Video Clock Fix (HSTX from PLL_USB), retired upstream when
// 384 MHz replaced 378 MHz. Boards may still have it set: do not reuse it.
// (RIGA-8 clocks HSTX from PLL_USB at build time, HSTX_ALWAYS_ON_PLL_USB.)
#define FLASHPARAM_OPT_HSTX_ON_PLL_USB (1u << 0)
// HDMI video mode the person kept in the "Keep this picture?" probe
// (videomode.cpp). Without FLASHPARAM_OPT_VIDEO_MODE_SAVED no mode is saved and
// the probe runs at boot. The mode is VIDEO_MODE_* (drivers/pico_hdmi/video_output.h).
#define FLASHPARAM_OPT_VIDEO_MODE_SAVED (1u << 1)
#define FLASHPARAM_OPT_VIDEO_MODE_SHIFT 2
#define FLASHPARAM_OPT_VIDEO_MODE_MASK (0x3u << FLASHPARAM_OPT_VIDEO_MODE_SHIFT)
// Testing aid: run as a board without PSRAM, whether it has any or not. Read once
// at boot (see initPsram()), set from the settings menu, which reboots to apply it.
// Upstream (PicoPlus-devel/pico_shared) keeps this in bit 1; in the RIGA-8 fork
// bits 1-3 hold the video mode, so it is bit 4 here.
#define FLASHPARAM_OPT_DISABLE_PSRAM (1u << 4)



namespace Frens {
    
    
    typedef struct 
    {
        char magic[sizeof(FLASHPARAM_MAGIC)];    // "FRENS001"
        uint32_t cpuFreqKHz;
        vreg_voltage voltage;
        // vreg_voltage is a 1-byte enum on arm-none-eabi, so these start at offset 16.
        uint32_t optionsMagic;                   // FLASHPARAM_OPTIONS_MAGIC when options is valid
        uint32_t options;                        // FLASHPARAM_OPT_* bits
        // pad to 256 bytes
        char padding[256 - 24];
    } FlashParams;
    static_assert(offsetof(FlashParams, optionsMagic) == 16, "FlashParams options must start at offset 16");
    static_assert(sizeof(FlashParams) == 256, "FlashParams must stay 256 bytes");

    bool validateFlashParams(const FlashParams &params);
    uint32_t getFlashParamsOptions();
    bool writeFlashParamsToFlash(uint32_t cpuFreqKHz, vreg_voltage voltage, uint32_t options);
    bool writeFlashParamsOptions(uint32_t options);
    void reconcileSettingsWithFlashParams();

    void setOverclockLimits(uint32_t minFreqKHz, uint32_t maxFreqKHz, vreg_voltage minVoltage, vreg_voltage maxVoltage);
    bool WriteMaxValuesToFlash();
    bool WriteMinValuesToFlash();
    uint32_t getMinFreqKHz() ;
    uint32_t getMaxFreqKHz() ;
    vreg_voltage getMinVoltage() ;
    vreg_voltage getMaxVoltage() ;
} // namespace Frens