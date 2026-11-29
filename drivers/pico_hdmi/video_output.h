#ifndef VIDEO_OUTPUT_H
#define VIDEO_OUTPUT_H

#include <stdbool.h>
#include <stdint.h>

// ============================================================================
// Video Output Configuration
// ============================================================================

// Video modes.
//
// The mode is chosen at run time, once, before the clocks are set
// (video_output_select_mode), because the 27 MHz modes need a different
// clk_hstx (FrensHelpers.cpp setClocksAndStartStdio):
//   VIDEO_MODE_640x480P60  VIC 1   25.2 MHz pixel clock, clk_hstx 126 MHz. PC
//                                  monitors take it; some TVs answer "not
//                                  supported" although CTA-861 makes it mandatory.
//   VIDEO_MODE_720x480P60  VIC 2   27 MHz, clk_hstx 135 MHz, 59.94 Hz. The SD
//                                  format every 60 Hz HDMI TV has to accept.
//   VIDEO_MODE_720x576P50  VIC 17  27 MHz, clk_hstx 135 MHz, 50 Hz. The European
//                                  SD format, for 50 Hz TVs.
//
// The emulator always draws a 640x480 picture (320x240 doubled). In the 720-wide
// modes it is centred with MODE_H_CONTENT_OFFSET black pixels left and right,
// and in 576p with MODE_V_CONTENT_OFFSET black lines above and below.
//
// HDMI_VIDEO_MODE (CMake, default 0) is the mode used when nothing else picks one.
#ifdef VIDEO_MODE_320x240
#error "VIDEO_MODE_320x240 is no longer supported, the modes are selected at run time"
#endif
#ifndef HDMI_VIDEO_MODE
#define HDMI_VIDEO_MODE 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum
{
    VIDEO_MODE_640x480P60 = 0,
    VIDEO_MODE_720x480P60 = 1,
    VIDEO_MODE_720x576P50 = 2,
    VIDEO_MODE_COUNT
};

typedef struct
{
    uint16_t h_front_porch, h_sync_width, h_back_porch, h_active_pixels;
    uint16_t v_front_porch, v_sync_width, v_back_porch, v_active_lines;
    uint32_t pixel_clock_hz;
    uint8_t vic;
    bool tv_format; // CTA-861 TV format: AVI InfoFrame says 4:3 and full-range RGB
    const char *name;
} video_mode_t;

// The mode in use. Written by video_output_select_mode only.
extern video_mode_t video_mode;

/// Select the mode for this boot (VIDEO_MODE_*; out of range = HDMI_VIDEO_MODE).
/// Call before the clocks are set and before video_output_init.
void video_output_select_mode(int mode_id);
int video_output_get_mode_id(void);
const char *video_output_mode_name(int mode_id);
/// clk_hstx a mode needs (5 HSTX clocks per pixel): 126 or 135 MHz.
uint32_t video_output_mode_hstx_clock_hz(int mode_id);

#ifdef __cplusplus
}
#endif

#define MODE_H_FRONT_PORCH (video_mode.h_front_porch)
#define MODE_H_SYNC_WIDTH (video_mode.h_sync_width)
#define MODE_H_BACK_PORCH (video_mode.h_back_porch)
#define MODE_H_ACTIVE_PIXELS (video_mode.h_active_pixels)
#define MODE_V_FRONT_PORCH (video_mode.v_front_porch)
#define MODE_V_SYNC_WIDTH (video_mode.v_sync_width)
#define MODE_V_BACK_PORCH (video_mode.v_back_porch)
#define MODE_V_ACTIVE_LINES (video_mode.v_active_lines)
#define MODE_PIXEL_CLOCK_HZ (video_mode.pixel_clock_hz)

// Widest active line of any mode (line buffer size).
#define MODE_H_ACTIVE_PIXELS_MAX 720

#define MODE_HSTX_CLK_DIV 1
#define MODE_HSTX_CSR_CLKDIV 5
#define MODE_HSTX_CLOCK_HZ (MODE_PIXEL_CLOCK_HZ * MODE_HSTX_CSR_CLKDIV)

// The picture the emulator draws, and where it sits inside the active area.
#define MODE_H_CONTENT_PIXELS 640
#define MODE_V_CONTENT_LINES 480
#define MODE_H_CONTENT_OFFSET ((MODE_H_ACTIVE_PIXELS - MODE_H_CONTENT_PIXELS) / 2)
#define MODE_V_CONTENT_OFFSET ((MODE_V_ACTIVE_LINES - MODE_V_CONTENT_LINES) / 2)

#define MODE_H_TOTAL_PIXELS (MODE_H_FRONT_PORCH + MODE_H_SYNC_WIDTH + MODE_H_BACK_PORCH + MODE_H_ACTIVE_PIXELS)
#define MODE_V_TOTAL_LINES (MODE_V_FRONT_PORCH + MODE_V_SYNC_WIDTH + MODE_V_BACK_PORCH + MODE_V_ACTIVE_LINES)
// Frame rate in millihertz: 60000 for 640x480, 59940 for 480p, 50000 for 576p.
#define MODE_REFRESH_MILLIHZ ((uint32_t)(((uint64_t)MODE_PIXEL_CLOCK_HZ * 1000u) / ((uint32_t)MODE_H_TOTAL_PIXELS * MODE_V_TOTAL_LINES)))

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
