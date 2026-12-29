// RĪGA-8 diagnostics, see riga8diag.h.
#include "riga8diag.h"
#include "FrensHelpers.h" // defines HSTX
#if defined(RIGA8_BOARD) && !(RIGA8_BRANDING && HSTX)
#error "riga8diag.cpp: a RIGA-8 board build without RIGA8_BRANDING && HSTX would compile the empty stubs"
#endif
#if RIGA8_BRANDING && HSTX
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/structs/powman.h"
#include "hardware/structs/watchdog.h"
#include "hardware/adc.h"
#include "hardware/vreg.h"
#include "FrensFonts.h"
#include "settings.h"
#include "hstx.h"
#include "riga8lang.h"

extern void ledsRampTick() __attribute__((weak)); // riga8lights.cpp, RIGA-8 boards

namespace r8diag
{
    // The last reset cause as a short code (the line has ASCII glyphs only; SERVISS explains them):
    // POR power-on, BOR brown-out (a supply dip), RUN the reset line, SWR a software restart,
    // WDT the watchdog, GLT the glitch detector, DBG the debug port, RSC rescue, OTH other.
    static const char *s_cause = "---";
    static char s_text[64];
    static int s_len = 0;
    static uint32_t s_frames = 0;

    void begin()
    {
        const uint32_t r = powman_hw->chip_reset, w = watchdog_hw->reason;
        s_cause = (r & POWMAN_CHIP_RESET_HAD_GLITCH_DETECT_BITS)  ? "GLT"
                  : (r & POWMAN_CHIP_RESET_HAD_BOR_BITS)          ? "BOR"
                  : (r & POWMAN_CHIP_RESET_HAD_RUN_LOW_BITS)      ? "RUN"
                  : (r & POWMAN_CHIP_RESET_HAD_POR_BITS)          ? "POR"
                  : (w & WATCHDOG_REASON_FORCE_BITS)              ? "SWR"
                  : (w & WATCHDOG_REASON_TIMER_BITS)              ? "WDT"
                  : (r & POWMAN_CHIP_RESET_HAD_RESCUE_BITS)       ? "RSC"
                  : (r & POWMAN_CHIP_RESET_HAD_DP_RESET_REQ_BITS) ? "DBG"
                  : r ? "OTH" : "---";
        printf("Reset cause: %s (chip_reset=%08lx watchdog_reason=%lx)\n", s_cause, (unsigned long)r,
               (unsigned long)w);
        s_len = snprintf(s_text, sizeof(s_text), "%s", s_cause);
        // Count the unexpected ones. Power-on is every normal start and is not written, so a
        // healthy console never writes the card here.
        uint16_t *count = s_cause[0] == 'B' ? &settings.resetsBOR
                          : s_cause[0] == 'R' && s_cause[1] == 'U' ? &settings.resetsRUN
                          : s_cause[0] == 'G' ? &settings.resetsGLT
                          : (s_cause[0] == 'W' || s_cause[0] == 'S') ? &settings.resetsWDT
                          : nullptr;
        if (count)
        {
            if (*count < 0xFFFF)
                ++*count;
            FrensSettings::savesettings();
            printf("Resets so far: BOR %u RUN %u GLT %u WDT %u\n", settings.resetsBOR, settings.resetsRUN,
                   settings.resetsGLT, settings.resetsWDT);
        }
    }

    const char *description()
    {
        static char buf[200];
        snprintf(buf, sizeof(buf), r8lang::G(r8lang::SVD_DIAG), settings.resetsBOR, settings.resetsRUN,
                 settings.resetsWDT, settings.resetsGLT);
        return buf;
    }

    bool on() { return settings.diagLine; }

    static float tempC()
    {
        static bool init = false;
        if (!init)
        {
            adc_init();
            adc_set_temp_sensor_enabled(true);
            init = true;
        }
        adc_select_input(ADC_TEMPERATURE_CHANNEL_NUM); // 4 on the RP2350A (the R1), 8 on the B
        uint32_t acc = 0;
        for (int i = 0; i < 8; i++)
            acc += adc_read();
        const float v = (acc / 8.0f) * 3.3f / 4096.0f;
        return 27.0f - (v - 0.706f) / 0.001721f;
    }

    void tick()
    {
        if (ledsRampTick)
            ledsRampTick();
        if (!settings.diagLine || ++s_frames % 60 != 0)
            return;
        static const char *const VOLTS[] = {"1.10", "1.15", "1.20", "1.25", "1.30", "1.35", "1.40", "1.50", "1.60"};
        const uint32_t vs = (powman_hw->vreg & POWMAN_VREG_VSEL_BITS) >> POWMAN_VREG_VSEL_LSB;
        const char *volts = vs >= VREG_VOLTAGE_1_10 && vs <= VREG_VOLTAGE_1_60 ? VOLTS[vs - VREG_VOLTAGE_1_10] : "?";
        const bool ok = (powman_hw->vreg_sts & POWMAN_VREG_STS_VOUT_OK_BITS) != 0;
        const int n = snprintf(s_text, sizeof(s_text), "%s %dC %luS %sV%s B%u R%u W%u", s_cause,
                               (int)(tempC() + 0.5f), (unsigned long)(to_ms_since_boot(get_absolute_time()) / 1000),
                               volts, ok ? "" : " !", settings.resetsBOR, settings.resetsRUN, settings.resetsWDT);
        s_len = n < (int)sizeof(s_text) ? n : (int)sizeof(s_text) - 1;
    }

    int drawRow(uint16_t *dst, int r, int maxPx)
    {
        static const uint16_t FG = 0x7FFF, BG = 0x0000; // white on black, RGB555
        int px = 0;
        for (int i = 0; i < s_len && px + 8 <= maxPx; i++)
        {
            uint8_t bits = (uint8_t)getcharslicefrom8x8font(s_text[i], r);
            for (int b = 0; b < 8; b++, bits >>= 1)
                dst[px++] = (bits & 1) ? FG : BG;
        }
        return px;
    }

    void menuRowHook(uint16_t *line)
    {
        if (!settings.diagLine)
            return;
        uint16_t *const base = hstx_getlineFromFramebuffer(0);
        const int stride = (int)(hstx_getlineFromFramebuffer(1) - base);
        if (stride <= 0 || line < base)
            return;
        const int d = (int)(line - base);
        if (d % stride != 0 || d / stride >= 8)
            return;
        drawRow(line + 4, d / stride, stride - 8);
    }
}
#else
namespace r8diag
{
    void begin() {}
    void tick() {}
    bool on() { return false; }
    const char *description() { return ""; }
    int drawRow(uint16_t *, int, int) { return 0; }
    void menuRowHook(uint16_t *) {}
}
#endif
