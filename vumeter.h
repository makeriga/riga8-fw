#pragma once
#include "pico.h" // board header: RIGA8_BOARD
#ifndef ENABLE_VU_METER
#define ENABLE_VU_METER 0
#endif

// RIGA-8 boot timeline, in frames at 60 fps. Shared by the boot screen and chime
// (riga8splash in menu.cpp) and the LEDs (ledsSplashFrame in riga8lights.cpp).
#define RIGA8_BOOT_SWEEP0 8   // a point of light opens into the horizon bar...
#define RIGA8_BOOT_SWEEP1 38  // ...reaching the screen edges here
#define RIGA8_BOOT_NOTE1 10   // the three climbing chime notes
#define RIGA8_BOOT_NOTE2 22
#define RIGA8_BOOT_NOTE3 34
#define RIGA8_BOOT_SKY0 20    // sky, sun and floor fade in out of black
#define RIGA8_BOOT_SKY1 90
#define RIGA8_BOOT_CHORD 84   // the wordmark lands on the chord
#define RIGA8_BOOT_GLINT 88   // a glint runs across the wordmark
#define RIGA8_BOOT_END 255    // fade to the menu starts here (about 4.3 s)

#if ENABLE_VU_METER
#ifdef PICO_DEFAULT_WS2812_PIN
#ifndef VU_METER_TOGGLE_PIN
#define VU_METER_TOGGLE_PIN 4 // GPIO pin to toggle VU meter, set to -1 to disable
#endif
#ifndef VU_METER_TOGGLE_PIN_MUST_BE_PULLED_UP
#define VU_METER_TOGGLE_PIN_MUST_BE_PULLED_UP 1  // 1 pull_up, 0 pull_down
#endif
#ifndef VU_METER_LED_COUNT
#define VU_METER_LED_COUNT 5 // Fruit Jam: 5 NeoPixels
#endif
#ifndef LED_BOOT_ANIMATION
#define LED_BOOT_ANIMATION 0 // 1: short colour sweep when the strip is initialised
#endif
void addSampleToVUMeter(int16_t sample);
void initializeNeoPixelStrip();
void turnOffAllLeds();
bool isVUMeterToggleButtonPressed();
#if defined(RIGA8_BOARD)
// The brightness of every LED, everywhere (IESTATĪJUMI > GAISMAS; settings.ledLevel):
// 0 the default (medium), 1 off, 2 low, 3 medium, 4 bright. Applied when a frame is sent.
void ledsSetLevel(int level);
// The video mode probe ("Keep this picture?"): left256 is the share of this mode's seconds
// left (256 to 0), frame a counter for the backlight's breathing.
void ledsProbeFrame(int left256, int frame);
// RIGA-8 lights (riga8lights.cpp): 8 light-line LEDs, then 4 sheet LEDs under the art.
void ledsAllDark();             // everything off (start of the splash)
void ledsBootWait(int frame, int frames); // black screen while the display syncs: sheet breathes up
void ledsSplashFrame(int frame); // one boot frame: the line follows the chime, the sheet the sky
void ledsMenuIdle();            // sheet glowing, line a dim static gradient
void ledsRampTick();            // once a frame: finishes a frame the current ramp held back
// One frame of the power-on ident (UI v2): the line's eight colours as given (screen RGB,
// the light-line colours of the brand pack), the sheet at sheet256
void ledsIdentFrame(const uint8_t rgb[][3], int sheet256);
// LASĪTAVA: how far into the book, level 0..2048 (eighths of 256): the LEDs read glow softly
// in their own colours, the one being read fills in, the rest stay faint; the sheet lit
void ledsReadProgress(int level2048);
// Per-game colours (a game's <leds>: 9 bytes RGB, the line's left end, its right end, the
// backlight; nullptr the brand's palette). They colour the menu's idle gradient, the VU meter
// (not its peak dot) and the backlight; gamma, the GAISMAS level and the budget still apply.
void ledsSetPalette(const uint8_t *rgb9);     // at once (the next frame sent shows it)
void ledsFadeToPalette(const uint8_t *rgb9);  // the target of a short fade (ledsMenuTick)
void ledsMenuTick(const uint8_t *rgb9);       // the home, once a frame: fade to rgb9, idle state
// A game starting from the home: its palette for the whole play. Set before menu() returns
// (kept in watchdog scratch[1..3], so it also survives the restart of a board without PSRAM);
// taken (and cleared) as the game starts, the brand's palette again when it ends.
void ledsSetPlayPalette(const uint8_t *rgb9);
void ledsStartPlay();
void ledsEndPlay();
#endif
#endif
#endif
