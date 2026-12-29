// RĪGA-8 lights: the light line and the backlight, on both board revisions.
//
// One build drives both chains (Riga-8 repo, 01-main-board/schematic.md):
//   R1 (the product): 14 x TZ-3528S2RGB on GPIO 25, chained LED12, LED13, LED14 (the left
//      cap's rim, rear to front), LED1..LED8 (the light line, left to right), LED9, LED10,
//      LED11 (the right strip's rim, front to rear). GPIO 20 is not connected on R1.
//   R0 (DVT boards): 12 LEDs on GPIO 20, LED1..LED8 the line, LED9..LED12 the sheet under
//      the face art, right to left. GPIO 25 is a spare test pad on R0.
// The lights are kept as one logical frame, 8 line LEDs and 6 backlight LEDs (R1's
// positions), and each chain gets it in its own order.
//
// What they do:
//   - Backlight: a steady glow (brand pack `glow`, #e6f1ff) through the bare-FR4 windows
//     whenever the console is on. Never amber: the R1 face is black, and orange next to
//     black is ruled out (brand pack rule 3).
//   - Line: the VU meter in play (left to right, the brand's light-line gradient, with
//     a falling peak dot), a dim static gradient in the menu, and on the boot screen it
//     lights from the centre out with the chime notes.
//   - Per game: a game's <leds> colours (its card on the SD card, read by the home) replace
//     the line's gradient and the backlight's glow while its card has the focus and for its
//     whole play (ledsSetPalette and friends, docs/UI_V2.md "LED colours per game"). The boot
//     shows, the probe and the reading progress always keep the brand's colours.
//
// EMC and power (Riga-8 repo, 08-firmware/firmware.md, "EMC and power settings"):
//   - a frame goes out only when it differs from the last one sent;
//   - the data pins stay at 4 mA, slow slew;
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

#define LINE_N 8
#define SHEET_FIRST 8 // logical backlight: 8..10 the right strip front to rear, 11..13 the left cap rear to front
#define SHEET_N 6
#define LED_COUNT (LINE_N + SHEET_N) // the logical frame
static_assert(VU_METER_LED_COUNT == LED_COUNT, "RIGA-8: VU_METER_LED_COUNT must be 14 (8 line + 6 backlight, R1)");

// The two chains: pin, length, and the logical LED behind each chain position.
#define LED_PIN_R1 25
#define LED_PIN_R0 PICO_DEFAULT_WS2812_PIN // 20
static const uint8_t R1_ORDER[14] = {11, 12, 13, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
static const uint8_t R0_ORDER[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 12, 13}; // sheet x 107, 81 (right), 42, 26 (left)
struct Chain
{
    uint pin;
    const uint8_t *order;
    int n;
    uint sm;
    bool ready;
    uint32_t sent[14];
};
static Chain s_chains[2] = {{LED_PIN_R1, R1_ORDER, 14, 0, false, {}}, {LED_PIN_R0, R0_ORDER, 12, 0, false, {}}};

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

// Backlight glow (perceptual 0..255, gamma is applied on output): the brand pack's `glow`,
// #e6f1ff, the colour the R1 art and renders show through the windows. The bare FR4 warms
// it a little on its way through. Tune on the bench if the art shows hot spots.
static const Rgb SHEET_GLOW = {230, 241, 255};

// Light line, left to right: the brand's light-line gradient, #8cd9ff to #f2c2ff in 8 steps
// (riga-8 05-design/brand-pack/riga8_brand.json light_line_1..8; the screens' r8card::LL).
static const Rgb LINE_COLOURS[LINE_N] = {
    {140, 217, 255}, {153, 209, 255}, {168, 204, 255}, {184, 199, 255},
    {199, 194, 255}, {214, 189, 255}, {229, 189, 255}, {242, 194, 255}};
static const Rgb PEAK_COLOUR = {255, 236, 210};

// The palette in use for the line's idle gradient, the VU meter and the backlight: the brand's
// (LINE_COLOURS, SHEET_GLOW) or a game's (<leds> on the card: ledsSetPalette). The boot shows,
// the probe and the reading progress keep the brand's line colours whatever is set here.
// Set to the brand's by initializeNeoPixelStrip.
static Rgb s_line[LINE_N], s_sheet;
// A fade (ledsFadeToPalette, ledsMenuTick): from where it started to the target, s_fadeT of 256
static Rgb s_lineFrom[LINE_N], s_sheetFrom;
static Rgb s_lineTo[LINE_N], s_sheetTo;
static int s_fadeT = 256;
static const int FADE_FRAMES = 15; // a quarter of a second at the menu's 60 fps

static PIO pio;
static uint offset;
static bool s_ready = false;

static Rgb s_frame[LED_COUNT];   // what we want to show, perceptual (logical order)
static uint32_t s_sent[LED_COUNT]; // GRB words last sent (logical order)
static bool s_sentValid = false;
static uint32_t s_lastSendUs = 0;         // when the last frame's last put returned
static uint32_t s_sendGapUs = LATCH_US;   // from then to the next frame: its words still queued, and the latch
static uint32_t s_budgetmA = 100;
// Brown-out guard: the LEDs are the console's biggest and fastest-changing load. Their estimated
// current may rise by at most RAMP_MA per frame sent (60 a second: 0 to 300 mA in a quarter of a
// second), so a strike, a flash or a VU peak becomes a slope instead of a step the 5 V input and
// the 3.3 V regulator must catch at once. Falls are not limited. s_outmA is the estimate of what
// the LEDs show now; s_rampPending says a frame was held back (ledsRampTick finishes it).
static const uint32_t RAMP_MA = 25;
static uint32_t s_outmA = 0;
static bool s_rampPending = false;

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

static void setSheetIn(Rgb c, int level256)
{
    for (int i = 0; i < SHEET_N; i++)
    {
        s_frame[SHEET_FIRST + i] = scaled(c, level256);
    }
}

// The backlight in the palette in use
static void setSheet(int level256)
{
    setSheetIn(s_sheet, level256);
}

static void setLineIdle()
{
    // Dim static gradient: the menu's resting state. Static, so it is sent once.
    for (int i = 0; i < LINE_N; i++)
    {
        s_frame[i] = scaled(s_line[i], 64);
    }
}

// ------------------------------------------------------------------ palettes
static void show();

static inline uint8_t mix8(uint8_t a, uint8_t b, int t256)
{
    return (uint8_t)(a + ((b - a) * t256) / 256);
}

static inline Rgb mixRgb(Rgb a, Rgb b, int t256)
{
    return {mix8(a.r, b.r, t256), mix8(a.g, b.g, t256), mix8(a.b, b.b, t256)};
}

// rgb9: the line's left end, its right end and the backlight; nullptr the brand's palette
static void paletteOf(const uint8_t *rgb9, Rgb line[LINE_N], Rgb &sheet)
{
    if (!rgb9)
    {
        memcpy(line, LINE_COLOURS, sizeof(LINE_COLOURS));
        sheet = SHEET_GLOW;
        return;
    }
    const Rgb a = {rgb9[0], rgb9[1], rgb9[2]}, b = {rgb9[3], rgb9[4], rgb9[5]};
    for (int i = 0; i < LINE_N; i++)
    {
        line[i] = mixRgb(a, b, i * 256 / (LINE_N - 1));
    }
    sheet = {rgb9[6], rgb9[7], rgb9[8]};
}

static void finishFade()
{
    memcpy(s_line, s_lineTo, sizeof(s_line));
    s_sheet = s_sheetTo;
    s_fadeT = 256;
}

void ledsSetPalette(const uint8_t *rgb9)
{
    paletteOf(rgb9, s_lineTo, s_sheetTo);
    finishFade();
}

void ledsFadeToPalette(const uint8_t *rgb9)
{
    Rgb line[LINE_N], sheet;
    paletteOf(rgb9, line, sheet);
    if (memcmp(line, s_lineTo, sizeof(line)) == 0 && memcmp(&sheet, &s_sheetTo, sizeof(sheet)) == 0)
    {
        return; // already there or on the way: a fast scroll over one game does not restart it
    }
    // from wherever the lights are now, so a change in mid-fade does not jump
    memcpy(s_lineFrom, s_line, sizeof(s_line));
    s_sheetFrom = s_sheet;
    memcpy(s_lineTo, line, sizeof(line));
    s_sheetTo = sheet;
    s_fadeT = 0;
}

// A game's palette for its whole play, handed from the home to main.cpp across menu()'s
// return, or across the restart that loads the game on a board without PSRAM: watchdog
// scratch[1..3] (scratch[0] is the video probe's, 4..7 the SDK's and the loader's), each word
// a check byte over one colour. Cleared when it is taken, and on a cold start by the hardware.
static const uint32_t PLAY_MAGIC = 0x1Eu << 24;
static const uint32_t PLAY_MAGIC_MASK = 0xFFu << 24;

void ledsSetPlayPalette(const uint8_t *rgb9)
{
    for (int k = 0; k < 3; k++)
    {
        watchdog_hw->scratch[1 + k] =
            rgb9 ? PLAY_MAGIC | (uint32_t)rgb9[k * 3] << 16 | (uint32_t)rgb9[k * 3 + 1] << 8 | rgb9[k * 3 + 2] : 0;
    }
}

void ledsStartPlay()
{
    uint8_t rgb9[9];
    bool ok = true;
    for (int k = 0; k < 3; k++)
    {
        const uint32_t w = watchdog_hw->scratch[1 + k];
        ok = ok && (w & PLAY_MAGIC_MASK) == PLAY_MAGIC;
        rgb9[k * 3] = (uint8_t)(w >> 16), rgb9[k * 3 + 1] = (uint8_t)(w >> 8), rgb9[k * 3 + 2] = (uint8_t)w;
    }
    ledsSetPlayPalette(nullptr);
    printf("LEDs: %s palette in play\n", ok ? "the game's" : "the brand's");
    ledsSetPalette(ok ? rgb9 : nullptr);
    setLineIdle(); // until the sound fills the meter (or with the meter off)
    setSheet(256);
    show();
}

void ledsEndPlay()
{
    ledsSetPalette(nullptr);
}

static void setLineOff()
{
    for (int i = 0; i < LINE_N; i++)
    {
        s_frame[i] = {0, 0, 0};
    }
}

// The user's brightness (ledsSetLevel), as a share of the drive after gamma: off, low, medium,
// bright. Medium is the default: full drive was glaring in a room (riga8-games #45).
static const uint16_t LEVEL_SCALE[5] = {96, 0, 32, 96, 256};
static uint16_t s_levelScale = 96;
static void show();
void ledsSetLevel(int level)
{
    s_levelScale = LEVEL_SCALE[level >= 0 && level <= 4 ? level : 0];
    s_sentValid = false; // send the next frame even if it did not change
    show();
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
    const uint32_t fullmA = sum * RIGA8_LED_MA_PER_CHANNEL / 255;
    // the user's level first, then the supply's budget on what is left
    uint32_t mA = fullmA * s_levelScale / 256;
    uint32_t scale = s_levelScale;
    if (mA > s_budgetmA)
    {
        scale = s_levelScale * s_budgetmA / mA;
        mA = s_budgetmA;
    }
    // then the ramp (RAMP_MA): never more than a step above what the LEDs show now
    s_rampPending = false;
    if (mA > s_outmA + RAMP_MA)
    {
        scale = scale * (s_outmA + RAMP_MA) / mA;
        mA = fullmA * scale / 256;
        s_rampPending = true;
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
    // Let the previous frame go out and latch before starting the next one. (Elapsed time: it
    // stays right when nothing was sent for more than half of the clock's 71 minutes.)
    while ((uint32_t)(time_us_32() - s_lastSendUs) < s_sendGapUs)
    {
        tight_loop_contents();
    }
    // Both chains at once, each in its own order: position k of both goes out together.
    for (int k = 0; k < 14; k++)
    {
        for (Chain &c : s_chains)
        {
            if (c.ready && k < c.n)
            {
                pio_sm_put_blocking(pio, c.sm, out[c.order[k]] << 8u);
            }
        }
    }
    // The FIFOs (8 words, joined) are still full when the last put returns, and one more word is
    // on the line: 30 us each. A frame sent before they are out joins this one and is lost.
    uint queued = 0;
    for (Chain &c : s_chains)
    {
        if (c.ready)
        {
            const uint level = pio_sm_get_tx_fifo_level(pio, c.sm);
            queued = level > queued ? level : queued;
        }
    }
    s_lastSendUs = time_us_32();
    s_sendGapUs = (queued + 1) * 30 + LATCH_US;
    memcpy(s_sent, out, sizeof(out));
    s_sentValid = true;
    s_outmA = mA;
}

// Once a frame (menus and games): sends the frame again while the ramp still holds it back, so
// a frame set once (ledsMenuIdle, ledsStartPlay) still arrives in full, a step at a time.
void ledsRampTick()
{
    if (s_rampPending)
    {
        show();
    }
}

// The LED data line runs next to the controller ports' signals: a pad read waits until the last
// frame has left the wire and latched (nespad_read_start), so the two never overlap.
void ledsWaitIdle()
{
    while ((uint32_t)(time_us_32() - s_lastSendUs) < s_sendGapUs)
    {
        tight_loop_contents();
    }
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
    // Kept well under what the source advertises (Default USB 500 mA, 1.5 A, 3 A), so the rest of
    // the console always has headroom: 1.1.0 lowered them from 150, 600 and 1000 mA.
    uint32_t budget = mV < 660 ? 100 : (mV < 1230 ? 400 : 600);
    printf("LEDs: CC %lu mV, budget %lu mA\n", (unsigned long)mV, (unsigned long)budget);
    return budget;
}

void initializeNeoPixelStrip()
{
    ledsSetPalette(nullptr);
    s_budgetmA = readSourceBudgetmA();

    // One program, one state machine per chain. GPIO 20 and 25 sit in the same PIO GPIO
    // window (16..47 or 0..31 both hold them).
    if (!pio_claim_free_sm_and_add_program_for_gpio_range(&ws2812_program, &pio, &s_chains[0].sm, &offset, 20, 6, true))
    {
        printf("LEDs: no free PIO state machine for WS2812\n");
        return;
    }
    s_chains[0].ready = true;
    int second = pio_claim_unused_sm(pio, false);
    if (second >= 0)
    {
        s_chains[1].sm = (uint)second;
        s_chains[1].ready = true;
    }
    for (Chain &c : s_chains)
    {
        if (!c.ready)
            continue;
        ws2812_program_init(pio, c.sm, offset, c.pin, 800000, false);
        // Keep the data lines at the default 4 mA and slow slew (EMC review).
        gpio_set_drive_strength(c.pin, GPIO_DRIVE_STRENGTH_4MA);
        gpio_set_slew_rate(c.pin, GPIO_SLEW_RATE_SLOW);
    }
    printf("LEDs: R1 chain on GPIO %d%s, R0 chain on GPIO %d%s\n", LED_PIN_R1, s_chains[0].ready ? "" : " (off)",
           LED_PIN_R0, s_chains[1].ready ? "" : " (off)");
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
    finishFade();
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
    finishFade(); // the resting state: in the palette the home asked for, at once
    setLineIdle();
    setSheet(256);
    s_level = s_peak = 0.0f;
    show();
}

void ledsMenuTick(const uint8_t *rgb9)
{
    ledsFadeToPalette(rgb9);
    if (s_fadeT >= 256)
    {
        return; // nothing moves: the frame on the LEDs stays as it is
    }
    s_fadeT += (256 + FADE_FRAMES - 1) / FADE_FRAMES;
    if (s_fadeT >= 256)
    {
        finishFade();
    }
    else
    {
        // ease in and out
        const int e = s_fadeT * s_fadeT * (3 * 256 - 2 * s_fadeT) / (256 * 256);
        for (int i = 0; i < LINE_N; i++)
        {
            s_line[i] = mixRgb(s_lineFrom[i], s_lineTo[i], e);
        }
        s_sheet = mixRgb(s_sheetFrom, s_sheetTo, e);
    }
    setLineIdle();
    setSheet(256);
    show();
}

// While the display syncs (black screen before the boot show): the sheet breathes up to a
// low glow, so the console is visibly on.
void ledsBootWait(int frame, int frames)
{
    setLineOff();
    int t = frame * 256 / (frames > 0 ? frames : 1);
    setSheetIn(SHEET_GLOW, (t * t >> 8) * 80 >> 8);
    show();
}

// The power-on light shows (the ident and the boot splash) peak at this perceptual level, not
// full: at full drive the strikes were glaring from a sofa's distance (riga8-games #17, on R0).
// The timeline and the colours are unchanged, only scaled. Judge it on R1 with the case on.
static const int BOOT_LINE_PEAK = 140; // of 256 (gamma 2.2: about 27 % of full power)

// Boot timeline (RIGA8_BOOT_* in vumeter.h, shared with the screen and chime in menu.cpp):
//   - each of the three climbing chime notes lights one more pair of the line, from the
//     centre out, with a white strike that settles to the pair's own colour;
//   - the chord flashes the whole line, which settles to the menu's dim gradient;
//   - the sheet fades in with the sky.
void ledsSplashFrame(int frame)
{
    const int span = RIGA8_BOOT_SKY1 - RIGA8_BOOT_SKY0;
    int sheet = frame <= RIGA8_BOOT_SKY0 ? 0 : (frame >= RIGA8_BOOT_SKY1 ? 256 : (frame - RIGA8_BOOT_SKY0) * 256 / span);
    setSheetIn(SHEET_GLOW, 80 + (((sheet * sheet) >> 8) * (256 - 80) >> 8)); // from the wait's glow up with the sky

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
        // only the flash above the resting level is tamed, so the line still settles exactly
        // on the menu's gradient (64) when the chord has rung out
        const int rest = frame >= RIGA8_BOOT_CHORD ? 64 : 96;
        if (level > rest)
            level = rest + (level - rest) * BOOT_LINE_PEAK / 256;
        s_frame[i] = scaled(strike ? PEAK_COLOUR : LINE_COLOURS[i], level);
    }
    show();
}

// The probe: the backlight breathes (so a console with no picture yet is plainly on) and the
// light line shows the seconds left for this mode, right to left, at a calm level.
void ledsProbeFrame(int left256, int frame)
{
    const int ph = frame % 128;
    const int tri = ph < 64 ? ph : 127 - ph; // 0..63..0, about 2 s a breath
    setSheetIn(SHEET_GLOW, 60 + tri * 3);
    const int lit = left256 <= 0 ? 0 : (left256 * LINE_N + 255) / 256;
    for (int i = 0; i < LINE_N; i++)
        s_frame[i] = scaled(LINE_COLOURS[i], i < lit ? 150 : 16);
    show();
}

void ledsIdentFrame(const uint8_t rgb[][3], int sheet256)
{
    setSheetIn(SHEET_GLOW, 80 + (((sheet256 * sheet256) >> 8) * (256 - 80) >> 8)); // up from the wait's glow
    for (int i = 0; i < LINE_N; i++)
    {
        s_frame[i] = {(uint8_t)(rgb[i][0] * BOOT_LINE_PEAK >> 8), (uint8_t)(rgb[i][1] * BOOT_LINE_PEAK >> 8),
                      (uint8_t)(rgb[i][2] * BOOT_LINE_PEAK >> 8)};
    }
    show();
}

void ledsReadProgress(int level2048)
{
    setSheetIn(SHEET_GLOW, 256); // the brand's, as the line: reading is not a game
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
        s_frame[i] = scaled(s_line[i], level);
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
