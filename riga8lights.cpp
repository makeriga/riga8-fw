// RĪGA-8 lights: the 12 x TZ-3528S2RGB chain on the MALA main board.
//
// Chain order (Riga-8 repo, 01-main-board/schematic.md):
//   0..7   the light line, left to right as seen on the face
//   8..11  the sheet LEDs under the face art, right to left (face x 107, 81, 42, 26)
//
// What they do:
//   - Sheet: a steady warm glow that lights the bare-FR4 art (grid, scanlines, sun)
//     whenever the console is on. It fades in with the sunrise on the splash.
//   - Line: the VU meter in play (left to right, the brand's light-line gradient, with
//     a falling peak dot), a dim static gradient in the menu, and on the boot screen it
//     lights from the centre out with the chime notes.
//
// EMC and power (Riga-8 repo, 08-firmware/firmware.md, "EMC and power settings"):
//   - a frame goes out only when it differs from the last one sent;
//   - GPIO 20 stays at 4 mA, slow slew;
//   - the total LED current is capped from what the USB-C source advertises on CC1/CC2
//     (GPIO 26/27, ADC0/1): Default USB 150 mA, 1.5 A source 600 mA, 3 A source 1 A.
//
// This file replaces vumeter.cpp on the RĪGA-8 board (vumeter.cpp is compiled out there)
// and keeps the vumeter.h API, so the shared emulator code needs no changes.

#include <stdio.h>
#include <string.h>
#include "pico.h"
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/watchdog.h"
#include "ws2812.pio.h"
#include "vumeter.h"

#if ENABLE_VU_METER && defined(RIGA8_BOARD)

#define LED_PIN PICO_DEFAULT_WS2812_PIN
#define LED_COUNT VU_METER_LED_COUNT
#define LINE_N 8
#define SHEET_FIRST 8
#define SHEET_N 4
static_assert(LED_COUNT == LINE_N + SHEET_N, "RIGA-8: VU_METER_LED_COUNT must be 12 (8 line + 4 sheet)");

#define SAMPLES_PER_FRAME (240 * 4) // same frame length as the upstream VU meter

// Estimated current of one colour channel at full drive, for the budget only.
#ifndef RIGA8_LED_MA_PER_CHANNEL
#define RIGA8_LED_MA_PER_CHANNEL 12
#endif
// WS2812-class reset (latch) time. Newer parts need 280 us; keep a margin.
#define LATCH_US 320

struct Rgb
{
    uint8_t r, g, b;
};

// Sheet glow (perceptual 0..255, gamma is applied on output). The bare FR4 tints the
// light amber on its own, so a warm white reads as amber through the windows.
// Tune on the bench if the art shows hot spots near the sheet LEDs.
static const Rgb SHEET_GLOW = {255, 168, 92};

// Light line, left to right: the brand's light-line gradient, #8cd9ff to #f2c2ff in 8 steps
// (riga-8 05-design/brand-pack/riga8_brand.json light_line_1..8; the screens' r8card::LL).
static const Rgb LINE_COLOURS[LINE_N] = {
    {140, 217, 255}, {153, 209, 255}, {168, 204, 255}, {184, 199, 255},
    {199, 194, 255}, {214, 189, 255}, {229, 189, 255}, {242, 194, 255}};
static const Rgb PEAK_COLOUR = {255, 236, 210};

static PIO pio;
static uint sm;
static uint offset;
static bool s_ready = false;

static Rgb s_frame[LED_COUNT];   // what we want to show, perceptual
static uint32_t s_sent[LED_COUNT]; // GRB words last sent
static bool s_sentValid = false;
static uint32_t s_lastSendUs = 0;
static uint32_t s_budgetmA = 150;

// VU state
static long s_sampleSum = 0;
static int s_sampleIndex = 0;
static float s_dynamicMax = 2000.0f;
static float s_level = 0.0f;
static float s_peak = 0.0f;
static int s_peakHold = 0;

static inline uint8_t gammaOf(uint8_t v)
{
    return (uint8_t)(((uint32_t)v * v + 254) / 255);
}

static inline Rgb scaled(Rgb c, int level256)
{
    return {(uint8_t)((c.r * level256) >> 8), (uint8_t)((c.g * level256) >> 8), (uint8_t)((c.b * level256) >> 8)};
}

static void setSheet(int level256)
{
    for (int i = 0; i < SHEET_N; i++)
    {
        s_frame[SHEET_FIRST + i] = scaled(SHEET_GLOW, level256);
    }
}

static void setLineIdle()
{
    // Dim static gradient: the menu's resting state. Static, so it is sent once.
    for (int i = 0; i < LINE_N; i++)
    {
        s_frame[i] = scaled(LINE_COLOURS[i], 64);
    }
}

static void setLineOff()
{
    for (int i = 0; i < LINE_N; i++)
    {
        s_frame[i] = {0, 0, 0};
    }
}

// Sends s_frame if it changed, gamma-corrected and scaled to the current budget.
static void show()
{
    if (!s_ready)
    {
        return;
    }
    uint8_t lin[LED_COUNT][3];
    uint32_t sum = 0;
    for (int i = 0; i < LED_COUNT; i++)
    {
        lin[i][0] = gammaOf(s_frame[i].r);
        lin[i][1] = gammaOf(s_frame[i].g);
        lin[i][2] = gammaOf(s_frame[i].b);
        sum += lin[i][0] + lin[i][1] + lin[i][2];
    }
    uint32_t mA = sum * RIGA8_LED_MA_PER_CHANNEL / 255;
    uint32_t scale = 256;
    if (mA > s_budgetmA)
    {
        scale = s_budgetmA * 256 / mA;
    }
    uint32_t out[LED_COUNT];
    for (int i = 0; i < LED_COUNT; i++)
    {
        uint32_t r = (lin[i][0] * scale) >> 8;
        uint32_t g = (lin[i][1] * scale) >> 8;
        uint32_t b = (lin[i][2] * scale) >> 8;
        out[i] = (g << 16) | (r << 8) | b;
    }
    if (s_sentValid && memcmp(out, s_sent, sizeof(out)) == 0)
    {
        return; // unchanged: keep the data line quiet
    }
    // Let the previous frame latch before starting the next one.
    while ((uint32_t)(time_us_32() - s_lastSendUs) < LATCH_US)
    {
        tight_loop_contents();
    }
    for (int i = 0; i < LED_COUNT; i++)
    {
        pio_sm_put_blocking(pio, sm, out[i] << 8u);
    }
    // The FIFO still holds up to 4 words (30 us each) when the last put returns.
    s_lastSendUs = time_us_32() + 4 * 30;
    memcpy(s_sent, out, sizeof(out));
    s_sentValid = true;
}

// Reads the USB-C source's advertised current from CC1/CC2 (whichever is higher).
// Rd is 5.1 k on the board: Default USB about 0.41 V, 1.5 A about 0.92 V, 3 A about 1.68 V.
// clk_adc is clk_sys / 8 = 47.25 MHz (FrensHelpers.cpp setClocksAndStartStdio), in spec; the
// reading does not depend on it beyond that (16 conversions averaged per line).
static uint32_t readSourceBudgetmA()
{
    adc_init();
    adc_gpio_init(26); // also turns the pad's digital input and pulls off (RP2350 E9)
    adc_gpio_init(27);
    uint32_t best = 0;
    for (int ch = 0; ch < 2; ch++)
    {
        adc_select_input(ch);
        uint32_t acc = 0;
        for (int n = 0; n < 16; n++)
        {
            acc += adc_read();
        }
        if (acc > best)
        {
            best = acc;
        }
    }
    uint32_t mV = (best / 16) * 3300 / 4096;
    uint32_t budget = mV < 660 ? 150 : (mV < 1230 ? 600 : 1000);
    printf("LEDs: CC %lu mV, budget %lu mA\n", (unsigned long)mV, (unsigned long)budget);
    return budget;
}

void initializeNeoPixelStrip()
{
    s_budgetmA = readSourceBudgetmA();

    // Keep the data line at the default 4 mA and slow slew (EMC review).
    gpio_set_drive_strength(LED_PIN, GPIO_DRIVE_STRENGTH_4MA);
    gpio_set_slew_rate(LED_PIN, GPIO_SLEW_RATE_SLOW);

    if (!pio_claim_free_sm_and_add_program_for_gpio_range(&ws2812_program, &pio, &sm, &offset, LED_PIN, 1, true))
    {
        printf("LEDs: no free PIO state machine for WS2812\n");
        return;
    }
    ws2812_program_init(pio, sm, offset, LED_PIN, 800000, false);
    s_ready = true;
    s_lastSendUs = time_us_32();

    // A cold boot starts dark: the splash fades the sheet in with its sunrise. After a
    // watchdog reboot (a game starting or ending) there is no splash, so light the art now.
    setLineOff();
    setSheet(watchdog_enable_caused_reboot() ? 256 : 0);
    show();
}

void turnOffAllLeds()
{
    // Upstream calls this when the VU meter stops (menu, settings, or the setting is off).
    // On RĪGA-8 the line goes to its calm dim gradient and the sheet keeps the art lit.
    setLineIdle();
    setSheet(256);
    s_level = s_peak = 0.0f;
    show();
}

void ledsAllDark()
{
    setLineOff();
    setSheet(0);
    show();
}

void ledsMenuIdle()
{
    setLineIdle();
    setSheet(256);
    s_level = s_peak = 0.0f;
    show();
}

// While the display syncs (black screen before the boot show): the sheet breathes up to a
// low glow, so the console is visibly on.
void ledsBootWait(int frame, int frames)
{
    setLineOff();
    int t = frame * 256 / (frames > 0 ? frames : 1);
    setSheet((t * t >> 8) * 80 >> 8);
    show();
}

// Boot timeline (RIGA8_BOOT_* in vumeter.h, shared with the screen and chime in menu.cpp):
//   - each of the three climbing chime notes lights one more pair of the line, from the
//     centre out, with a white strike that settles to the pair's own colour;
//   - the chord flashes the whole line, which settles to the menu's dim gradient;
//   - the sheet fades in with the sky.
void ledsSplashFrame(int frame)
{
    const int span = RIGA8_BOOT_SKY1 - RIGA8_BOOT_SKY0;
    int sheet = frame <= RIGA8_BOOT_SKY0 ? 0 : (frame >= RIGA8_BOOT_SKY1 ? 256 : (frame - RIGA8_BOOT_SKY0) * 256 / span);
    setSheet(80 + (((sheet * sheet) >> 8) * (256 - 80) >> 8)); // from the wait's glow up with the sky

    static const int NOTES[3] = {RIGA8_BOOT_NOTE1, RIGA8_BOOT_NOTE2, RIGA8_BOOT_NOTE3};
    for (int i = 0; i < LINE_N; i++)
    {
        // ring 0 is the centre pair, ring 3 the two ends
        int ring = i < LINE_N / 2 ? LINE_N / 2 - 1 - i : i - LINE_N / 2;
        int level = 0;
        bool strike = false;
        if (frame >= RIGA8_BOOT_CHORD)
        {
            int u = frame - RIGA8_BOOT_CHORD;
            strike = u < 6;
            level = u < 60 ? 256 - (256 - 64) * u / 60 : 64;
        }
        else if (ring < 3 && frame >= NOTES[ring])
        {
            int u = frame - NOTES[ring];
            strike = u < 4;
            level = u < 30 ? 256 - (256 - 96) * u / 30 : 96;
        }
        s_frame[i] = scaled(strike ? PEAK_COLOUR : LINE_COLOURS[i], level);
    }
    show();
}

void ledsIdentFrame(const uint8_t rgb[][3], int sheet256)
{
    setSheet(80 + (((sheet256 * sheet256) >> 8) * (256 - 80) >> 8)); // up from the wait's glow
    for (int i = 0; i < LINE_N; i++)
    {
        s_frame[i] = {rgb[i][0], rgb[i][1], rgb[i][2]};
    }
    show();
}

void ledsReadProgress(int level2048)
{
    setSheet(256);
    for (int i = 0; i < LINE_N; i++)
    {
        int v = level2048 - i * 256; // this LED's share, 0..256
        v = v < 0 ? 0 : (v > 256 ? 256 : v);
        // gently: faint (24) to a soft glow (120), never the full line
        s_frame[i] = scaled(LINE_COLOURS[i], 24 + (120 - 24) * v / 256);
    }
    show();
}

static void updateVUMeterFromAverage(int avg)
{
    if (avg > s_dynamicMax)
    {
        s_dynamicMax = avg;
    }
    else
    {
        s_dynamicMax *= 0.995f;
        if (s_dynamicMax < 1200.0f)
        {
            s_dynamicMax = 1200.0f; // silence must not be stretched to full scale
        }
    }
    float target = avg < 40 ? 0.0f : (avg / s_dynamicMax) * LINE_N;
    if (target > LINE_N)
    {
        target = LINE_N;
    }
    // Fast attack, smooth release (a full bar drops in about 0.4 s).
    if (target > s_level)
    {
        s_level = target;
    }
    else
    {
        s_level -= 0.33f;
        if (s_level < target)
        {
            s_level = target;
        }
    }
    // Peak dot: holds for 0.4 s, then falls.
    if (s_level >= s_peak)
    {
        s_peak = s_level;
        s_peakHold = 24;
    }
    else if (s_peakHold > 0)
    {
        s_peakHold--;
    }
    else
    {
        s_peak -= 0.12f;
        if (s_peak < 0.0f)
        {
            s_peak = 0.0f;
        }
    }

    for (int i = 0; i < LINE_N; i++)
    {
        float f = s_level - i;
        int level = f >= 1.0f ? 256 : (f <= 0.0f ? 0 : (int)(f * 256));
        s_frame[i] = scaled(LINE_COLOURS[i], level);
    }
    int p = (int)(s_peak + 0.999f) - 1;
    if (s_peak > 0.5f && p >= 0 && p < LINE_N && p >= (int)s_level)
    {
        s_frame[p] = PEAK_COLOUR;
    }
    setSheet(256);
    show();
}

void addSampleToVUMeter(int16_t sample)
{
    s_sampleSum += sample < 0 ? -sample : sample;
    if (++s_sampleIndex >= SAMPLES_PER_FRAME)
    {
        updateVUMeterFromAverage(s_sampleSum / s_sampleIndex);
        s_sampleSum = 0;
        s_sampleIndex = 0;
    }
}

bool isVUMeterToggleButtonPressed()
{
    return false; // RĪGA-8 has no toggle button; the VU meter is a settings menu item
}

#endif
