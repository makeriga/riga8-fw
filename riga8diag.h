// RĪGA-8 diagnostics (SERVISS > DIAGNOSTIKA, or A + B held at power-on): a line at the top of
// every screen and game with the last reset cause, the die temperature, the seconds since power-on
// and the core voltage, for tracking down resets without a UART. The reset cause also goes to the
// UART at every boot. Firmware only (RĪGA-8 + HSTX).
#pragma once
#include <stdint.h>

namespace r8diag
{
    // At boot, once, after the settings are loaded: reads why the chip last reset, prints it on
    // the UART and, for an unexpected one (anything but power-on), counts it in the settings.
    void begin();
    // SERVISS > DIAGNOSTIKA's description, with the counts.
    const char *description();
    // Once a frame, in menus and games: refreshes the line every second while it is on, and lets
    // the LEDs finish a ramp (riga8lights.cpp ledsRampTick).
    void tick();
    // Whether the line is on (settings).
    bool on();
    // Row r (0..7) of the line in the 8x8 font, n glyphs of 8 px written to dst (RGB555): for the
    // game overlay. Returns the number of pixels written.
    int drawRow(uint16_t *dst, int r, int maxPx);
    // r8ui::outputRow's hook: draws the line into the top 8 lines of the frame buffer.
    void menuRowHook(uint16_t *line);
}
