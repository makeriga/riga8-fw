#ifndef VIDEO_OUTPUT_H
#define VIDEO_OUTPUT_H

#include <stdbool.h>
#include <stdint.h>

// ============================================================================
// Video Output Configuration
// ============================================================================

// Video mode selection.
//
// HDMI_VIDEO_MODE (set from CMake, default 0) picks the timing put on the wire:
//   0  640x480p60   VIC 1   25.2 MHz pixel clock (clk_hstx 126 MHz). PC monitors
//                          take it; some TVs answer "not supported", because
//                          the format is only in their EDID as an IT timing or
//                          not at all, although CTA-861 makes it mandatory.
//   1  720x480p60   VIC 2   27.0 MHz pixel clock (clk_hstx 135 MHz), 59.94 Hz.
//                          The SD format every HDMI TV has to accept.
//   2  720x576p50   VIC 17  27.0 MHz pixel clock (clk_hstx 135 MHz), 50 Hz.
//                          The European SD format, for 50 Hz-only TVs.
//
// The emulator always draws a 640x480 picture (320x240 doubled). In the 720-wide
// modes it is centred with MODE_H_CONTENT_OFFSET black pixels left and right,
// and in 576p with MODE_V_CONTENT_OFFSET black lines above and below.
//
// VIDEO_MODE_320x240 is the old 240p experiment and is kept as it was.
#ifndef HDMI_VIDEO_MODE
#define HDMI_VIDEO_MODE 0
#endif

#ifdef VIDEO_MODE_320x240

// 1280x240 @ 60Hz - True 240p (Quad Clock Rate)
// Pixel Clock: 25.2 MHz (15kHz scan rate)
// H_TOTAL = 1600 pixels, V_TOTAL = 262 lines
// Active: 1280 (320x4), Front: 32 (8x4), Sync: 192 (48x4), Back: 96 (24x4)
#define MODE_H_FRONT_PORCH 32
#define MODE_H_SYNC_WIDTH 192
#define MODE_H_BACK_PORCH 96
#define MODE_H_ACTIVE_PIXELS 1280

#define MODE_V_FRONT_PORCH 4
#define MODE_V_SYNC_WIDTH 4
#define MODE_V_BACK_PORCH 14
#define MODE_V_ACTIVE_LINES 240

// HSTX clock divider: clk_sys / 1 = 126 MHz -> 25.2 MHz pixel clock (with CSR_CLKDIV=5)
#define MODE_HSTX_CLK_DIV 1
#define MODE_HSTX_CSR_CLKDIV 5
#define MODE_PIXEL_CLOCK_HZ 25200000u
#define MODE_VIC 1
#define MODE_PIXEL_REPETITION 3
#define MODE_H_CONTENT_PIXELS MODE_H_ACTIVE_PIXELS
#define MODE_V_CONTENT_LINES MODE_V_ACTIVE_LINES

#elif HDMI_VIDEO_MODE == 1

// 720x480p @ 59.94 Hz (CTA-861 VIC 2, 4:3). H total 858, V total 525.
// Both syncs negative, as in 640x480.
#define MODE_H_FRONT_PORCH 16
#define MODE_H_SYNC_WIDTH 62
#define MODE_H_BACK_PORCH 60
#define MODE_H_ACTIVE_PIXELS 720

#define MODE_V_FRONT_PORCH 9
#define MODE_V_SYNC_WIDTH 6
#define MODE_V_BACK_PORCH 30
#define MODE_V_ACTIVE_LINES 480

#define MODE_HSTX_CLK_DIV 1
#define MODE_HSTX_CSR_CLKDIV 5
#define MODE_PIXEL_CLOCK_HZ 27000000u
#define MODE_VIC 2
#define MODE_PIXEL_REPETITION 0
#define MODE_H_CONTENT_PIXELS 640
#define MODE_V_CONTENT_LINES 480

#elif HDMI_VIDEO_MODE == 2

// 720x576p @ 50 Hz (CTA-861 VIC 17, 4:3). H total 864, V total 625.
// Both syncs negative.
#define MODE_H_FRONT_PORCH 12
#define MODE_H_SYNC_WIDTH 64
#define MODE_H_BACK_PORCH 68
#define MODE_H_ACTIVE_PIXELS 720

#define MODE_V_FRONT_PORCH 5
#define MODE_V_SYNC_WIDTH 5
#define MODE_V_BACK_PORCH 39
#define MODE_V_ACTIVE_LINES 576

#define MODE_HSTX_CLK_DIV 1
#define MODE_HSTX_CSR_CLKDIV 5
#define MODE_PIXEL_CLOCK_HZ 27000000u
#define MODE_VIC 17
#define MODE_PIXEL_REPETITION 0
#define MODE_H_CONTENT_PIXELS 640
#define MODE_V_CONTENT_LINES 480

#else

// 640x480 @ 60Hz (VIC 1) - Default mode
// Pixel clock: 25.2 MHz
#define MODE_H_FRONT_PORCH 16
#define MODE_H_SYNC_WIDTH 96
#define MODE_H_BACK_PORCH 48
#define MODE_H_ACTIVE_PIXELS 640

#define MODE_V_FRONT_PORCH 10
#define MODE_V_SYNC_WIDTH 2
#define MODE_V_BACK_PORCH 33
#define MODE_V_ACTIVE_LINES 480

// HSTX clock divider: 1 (no division)
#define MODE_HSTX_CLK_DIV 1
#define MODE_HSTX_CSR_CLKDIV 5
#define MODE_PIXEL_CLOCK_HZ 25200000u
#define MODE_VIC 1
#define MODE_PIXEL_REPETITION 0
#define MODE_H_CONTENT_PIXELS 640
#define MODE_V_CONTENT_LINES 480

#endif

// clk_hstx the mode needs: 5 HSTX clocks per pixel (10 TMDS bits, 2 per clock).
#define MODE_HSTX_CLOCK_HZ (MODE_PIXEL_CLOCK_HZ * MODE_HSTX_CSR_CLKDIV)
// Where the emulator's picture sits inside the active area.
#define MODE_H_CONTENT_OFFSET ((MODE_H_ACTIVE_PIXELS - MODE_H_CONTENT_PIXELS) / 2)
#define MODE_V_CONTENT_OFFSET ((MODE_V_ACTIVE_LINES - MODE_V_CONTENT_LINES) / 2)

#define MODE_H_TOTAL_PIXELS (MODE_H_FRONT_PORCH + MODE_H_SYNC_WIDTH + MODE_H_BACK_PORCH + MODE_H_ACTIVE_PIXELS)
#define MODE_V_TOTAL_LINES (MODE_V_FRONT_PORCH + MODE_V_SYNC_WIDTH + MODE_V_BACK_PORCH + MODE_V_ACTIVE_LINES)
// Frame rate in millihertz: 60000 for 640x480, 59940 for 480p, 50000 for 576p.
// No casts, so that #if can test it too.
#define MODE_REFRESH_MILLIHZ ((MODE_PIXEL_CLOCK_HZ * 1000ull) / (MODE_H_TOTAL_PIXELS * MODE_V_TOTAL_LINES))

// Frame dimensions (set via video_output_init)
extern uint16_t frame_width;
extern uint16_t frame_height;

// ============================================================================
// Global State
// ============================================================================

extern volatile uint32_t video_frame_count;

// ============================================================================
// Public Interface
// ============================================================================

typedef void (*video_output_task_fn)(void);
typedef void (*video_output_vsync_cb_t)(void);

/**
 * Scanline Callback:
 * Called by the video output system when it needs pixel data for a scanline.
 *
 * @param v_scanline The current vertical scanline (0 to MODE_V_TOTAL_LINES - 1)
 * @param active_line The current active video line (0 to MODE_V_ACTIVE_LINES - 1),
 *                    only valid if active_video is true.
 * @param line_buffer Buffer to fill with MODE_H_CONTENT_PIXELS RGB565 pixels (packed as uint32_t pairs).
 *                    The buffer MUST be filled with (MODE_H_CONTENT_PIXELS / 2) uint32_t words.
 *                    In the 720-wide modes it already points MODE_H_CONTENT_OFFSET pixels
 *                    into the line, and the callback is only made for the
 *                    MODE_V_CONTENT_LINES lines of the picture; active_line then
 *                    counts from the first picture line.
 *                    - 640x480 mode: 640 pixels = 320 uint32_t words
 *                    - 320x240 mode: 1280 pixels = 640 uint32_t words (4x pixel repetition)
 */
typedef void (*video_output_scanline_cb_t)(uint32_t v_scanline, uint32_t active_line, uint32_t *line_buffer);

/**
 * Initialize HSTX and DMA for video output.
 * @param width Framebuffer width in pixels (e.g., 320)
 * @param height Framebuffer height in pixels (e.g., 240)
 */
void video_output_init(uint16_t width, uint16_t height);

/**
 * Tear down the HSTX video output. Disables and unclaims the DMA channels
 * + IRQ that video_output_init / video_output_core1_run installed so a
 * subsequent re-init can reclaim them. Must be called from core0 only,
 * after core1's loop has been stopped or is about to be reset.
 */
void video_output_stop(void);

/**
 * Register the scanline callback.
 */
void video_output_set_scanline_callback(video_output_scanline_cb_t cb);

/**
 * Register a VSYNC callback, called once per frame at the start of vertical sync.
 */
void video_output_set_vsync_callback(video_output_vsync_cb_t cb);

/**
 * Register a background task to run in the Core 1 loop.
 * This is typically used for audio processing.
 */
void video_output_set_background_task(video_output_task_fn task);

/**
 * Get DVI mode status.
 * @return true if DVI mode (no HDMI audio), false if HDMI mode
 */
bool video_output_get_dvi_mode(void);

/**
 * Set DVI mode.
 * When enabled, disables all HDMI Data Islands (no audio output).
 * Some monitors have trouble syncing with HDMI Data Islands.
 * Default: false (HDMI mode with audio).
 * @param enabled true for DVI mode, false for HDMI mode with audio
 */
void video_output_set_dvi_mode(bool enabled);

/**
 * Core 1 entry point for video output.
 * This function does not return.
 */
void video_output_core1_run(void);

/**
 * Reconfigure HDMI audio for a different sample rate.
 * Updates ACR, Audio InfoFrame, and packet timing.
 * Can be called after video_output_init() to override the default 48kHz.
 * @param sample_rate Audio sample rate in Hz (e.g. 32000, 44100, 48000)
 */
void pico_hdmi_set_audio_sample_rate(uint32_t sample_rate);

/// Last rate passed to pico_hdmi_set_audio_sample_rate (default 48000).
uint32_t pico_hdmi_get_audio_sample_rate(void);

/**
 * Request a full HSTX + DMA resync. The request is latched and serviced by
 * the core-1 main loop, so this is safe to call from core 0 at any time.
 * A watchdog in the core-1 loop also auto-triggers a resync if the frame
 * counter stops advancing for ~500 ms.
 */
void video_output_request_resync(void);

int get_video_output_resync_count(void);

#endif // VIDEO_OUTPUT_H
