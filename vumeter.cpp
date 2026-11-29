
#include <stdio.h>
#include <cstdlib>
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "ws2812.pio.h" // Generated PIO program for WS2812
#include "vumeter.h"
#if ENABLE_VU_METER && !defined(RIGA8_BOARD) // RIGA-8: see riga8lights.cpp
#ifdef PICO_DEFAULT_WS2812_PIN
#define LED_PIN PICO_DEFAULT_WS2812_PIN // data pin from the board header (Fruit Jam: GPIO32)
#define LED_COUNT VU_METER_LED_COUNT     // Number of LEDs in strip
#define IS_RGBW false // Set true if you use RGBW pixels
#define SAMPLES_PER_SCANLINE 4
#define SCANLINES 240

#if VU_METER_STREAMING
// The meter only needs the average amplitude over a frame's worth of samples,
// so an emulator that is short on SRAM can opt in to a running sum instead of
// buffering the samples (saves 1.9 KB). The result is identical.
static long sample_sum = 0;
#else
static int16_t frame_buffer[SCANLINES * SAMPLES_PER_SCANLINE];
#endif
static int sample_index = 0;
static PIO pio;
static uint sm;
static uint offset;
#if LED_COUNT == 5
static uint32_t led_colors[LED_COUNT] = {
    ((uint32_t)255 << 16) | ((uint32_t)0 << 8) | (uint32_t)0,   // LED 1: (0,255,0)
    ((uint32_t)191 << 16) | ((uint32_t)64 << 8) | (uint32_t)0,  // LED 2: (64,191,0)
    ((uint32_t)128 << 16) | ((uint32_t)128 << 8) | (uint32_t)0, // LED 3: (128,128,0)
    ((uint32_t)64 << 16) | ((uint32_t)191 << 8) | (uint32_t)0,  // LED 4: (191,64,0)
    ((uint32_t)0 << 16) | ((uint32_t)255 << 8) | (uint32_t)0    // LED 5: (255,0,0)
};
#else
// Same green-to-red ramp, filled in by initializeNeoPixelStrip().
static uint32_t led_colors[LED_COUNT];
#endif
// Send one pixel color to the PIO state machine
static inline void sendPixelToStrip(uint32_t pixel_grb)
{
    // printf("Pixel SM: %d GRB: %06X\n", sm, pixel_grb);
    pio_sm_put_blocking(pio, sm, pixel_grb << 8u);
}

// Pack RGB into 24-bit GRB value
static inline uint32_t packColorGRB(uint8_t r, uint8_t g, uint8_t b)
{
    return ((uint32_t)g << 16) |
           ((uint32_t)r << 8) |
           (uint32_t)b;
}
static float dynamic_max = 2000.0f; // start guess
static void updateVUMeterFromAverage(int avg)
{
    if (avg > dynamic_max)
    {
        dynamic_max = avg; // track peaks
        // printf("New max amplitude: %f\n", dynamic_max);
    }
    else
    {
        dynamic_max *= 0.995f; // decay slowly
    }

    float norm = avg / dynamic_max;
    if (norm > 1.0f)
        norm = 1.0f;

    // printf("Avg amplitude: %d, max amplitude: %f, Normalized: %.3f\n", avg, dynamic_max, norm);
    int lit = (int)(norm * LED_COUNT);
    if (lit > LED_COUNT)
        lit = LED_COUNT;

    // update LEDs
    for (int i = 0; i < LED_COUNT; i++)
    {
        if (LED_COUNT - i - 1 < lit)
        {
            // printf("LED %d: ON\n", LED_COUNT - i);
            // sendPixelToStrip(packColorGRB(255, 0, 0)); // green
            sendPixelToStrip(led_colors[LED_COUNT - i - 1]);
            // printf("LED %d: ON\n", i);
        }
        else
        {
            sendPixelToStrip(packColorGRB(0, 0, 0)); // off
            // printf("LED %d: OFF\n", i);
        }
    }
}

void updateVUMeterFromAudioFrame(int16_t *buf, int count)
{
    long sum = 0;
    for (int i = 0; i < count; i++)
    {
        sum += abs(buf[i]);
    }
    updateVUMeterFromAverage(sum / count); // average amplitude
}

void turnOffAllLeds()
{
    for (int i = 0; i < LED_COUNT; i++)
    {
        sendPixelToStrip(packColorGRB(0, 0, 0)); // off
    }
}
#if LED_BOOT_ANIMATION
// Short boot sweep: a magenta head with a fading violet/cyan tail runs once
// along the chain and back, then everything goes dark. About 0.7 s, blocking.
// Brightness is kept to a quarter so a 6-LED chain stays well under 30 mA.
static void playLedBootAnimation()
{
    static const uint8_t palette[3][3] = {
        {64, 0, 40},  // head: magenta
        {24, 0, 40},  // tail 1: violet
        {0, 16, 32},  // tail 2: cyan
    };
    const int steps = 2 * LED_COUNT + 2;
    for (int step = 0; step < steps; step++)
    {
        // Position of the head: 0..LED_COUNT-1, then back down.
        int head = step < LED_COUNT + 1 ? step : steps - step - 1;
        bool forward = step < LED_COUNT + 1;
        for (int i = 0; i < LED_COUNT; i++)
        {
            int dist = forward ? head - i : i - head;
            if (dist >= 0 && dist < 3)
            {
                sendPixelToStrip(packColorGRB(palette[dist][0], palette[dist][1], palette[dist][2]));
            }
            else
            {
                sendPixelToStrip(packColorGRB(0, 0, 0));
            }
        }
        sleep_ms(50);
    }
    turnOffAllLeds();
}
#endif

void initializeNeoPixelStrip()
{

    // This will find a free pio and state machine for our program and load it for us
    // We use pio_claim_free_sm_and_add_program_for_gpio_range (for_gpio_range variant)
    // so we will get a PIO instance suitable for addressing gpios >= 32 if needed and supported by the hardware
    bool success = pio_claim_free_sm_and_add_program_for_gpio_range(&ws2812_program, &pio, &sm, &offset, LED_PIN, 1, true);
    //hard_assert(success);
    if (! success)
    {
        printf("Failed to claim PIO and state machine for WS2812 program\n");
        return;
    }
    ws2812_program_init(pio, sm, offset, LED_PIN, 800000, IS_RGBW);
#if LED_COUNT != 5
    for (int i = 0; i < LED_COUNT; i++)
    {
        uint8_t r = (uint8_t)((255 * i) / (LED_COUNT - 1));
        led_colors[i] = packColorGRB(r, 255 - r, 0);
    }
#endif
#if LED_BOOT_ANIMATION
    playLedBootAnimation();
#endif

#if (VU_METER_TOGGLE_PIN >= 0)
    gpio_init(VU_METER_TOGGLE_PIN);
    gpio_set_dir(VU_METER_TOGGLE_PIN, GPIO_IN);
#if VU_METER_TOGGLE_PIN_MUST_BE_PULLED_UP
    gpio_pull_up(VU_METER_TOGGLE_PIN);
#else
    gpio_pull_down(VU_METER_TOGGLE_PIN);
#endif
#endif
}

void addSampleToVUMeter(int16_t sample)
{
#if VU_METER_STREAMING
    sample_sum += abs(sample);
    // When we have enough samples for a frame, process them
    if (++sample_index >= SCANLINES * SAMPLES_PER_SCANLINE)
    {
        updateVUMeterFromAverage(sample_sum / sample_index);
        sample_sum = 0;
        sample_index = 0;
    }
#else
    frame_buffer[sample_index++] = sample;
    // When we have enough samples for a frame, process them
    if (sample_index >= SCANLINES * SAMPLES_PER_SCANLINE)
    {
        updateVUMeterFromAudioFrame(frame_buffer, sample_index);
        sample_index = 0;
    }
#endif
}
bool isVUMeterToggleButtonPressed()
{
#if VU_METER_TOGGLE_PIN >= 0
    static bool last_state = false;
    bool current_state = !gpio_get(VU_METER_TOGGLE_PIN); // true when button is pressed
    bool pressed = current_state && !last_state;         // only true on push down
    last_state = current_state;
    return pressed;
#endif
    return false;
}
#endif
#endif
