// HDMI video mode selection and the "Keep this picture?" probe. See videomode.h.
#include "videomode.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "pico.h"
#include "pico/stdlib.h"
#include "hardware/watchdog.h"
#include "FrensHelpers.h"
#include "FlashParams.h"
#include "FrensFonts.h"
#include "gamepad.h"
#include "nespad.h"
#include "tusb.h"
#include "vumeter.h"
#if RIGA8_BRANDING && HSTX
#include "riga8ui.h"
#include "riga8cards.h"
#endif

namespace videomode
{
#if HSTX
    // watchdog scratch[0] while a probe is under way: PROBE_MAGIC | mode to try.
    // scratch[4..7] belong to the SDK and the bootloader handshake (FrensHelpers.cpp).
    static constexpr int PROBE_SCRATCH = 0;
    static constexpr uint32_t PROBE_MAGIC = 0x56D00000u; // "VD" + mode in the low byte
    static constexpr uint32_t PROBE_MAGIC_MASK = 0xFFFFF000u; // bits 8-11: modes tried so far
    // After this many modes without an answer (two rounds) the console starts in the build's
    // mode without saving it, so a console with no pad (or nobody at it) does not loop
    // forever; the next power-on asks again.
    static constexpr int PROBE_GIVE_UP = 2 * VIDEO_MODE_COUNT;
    static constexpr uint32_t PROBE_FALLBACK = 0x56DF0000u; // "start unsaved in the build's mode"
    static int s_tries = 0;
    // How long each mode is shown before the next one is tried.
    static constexpr int PROBE_SECONDS = 12;

    static bool s_probing = false;

    static int savedMode()
    {
        uint32_t opts = Frens::getFlashParamsOptions();
        if (!(opts & FLASHPARAM_OPT_VIDEO_MODE_SAVED))
            return -1;
        int mode = (int)((opts & FLASHPARAM_OPT_VIDEO_MODE_MASK) >> FLASHPARAM_OPT_VIDEO_MODE_SHIFT);
        return mode < VIDEO_MODE_COUNT ? mode : -1;
    }

    int selectForBoot()
    {
#if !VIDEO_MODE_PROBE
        // Boards without the probe always use the build's mode.
        s_probing = false;
        video_output_select_mode(HDMI_VIDEO_MODE);
        return video_output_get_mode_id();
#endif
        int mode;
        uint32_t scratch = watchdog_hw->scratch[PROBE_SCRATCH];
        if (scratch == PROBE_FALLBACK)
        {
            // The probe gave up: this time the build's mode, unsaved, no probe.
            watchdog_hw->scratch[PROBE_SCRATCH] = 0;
            s_probing = false;
            video_output_select_mode(HDMI_VIDEO_MODE);
            return video_output_get_mode_id();
        }
        if ((scratch & PROBE_MAGIC_MASK) == PROBE_MAGIC && (int)(scratch & 0xFF) < VIDEO_MODE_COUNT)
        {
            // Rebooted by the probe into the next mode to try.
            mode = (int)(scratch & 0xFF);
            s_tries = (int)((scratch >> 8) & 0xF);
            s_probing = true;
        }
        else
        {
            watchdog_hw->scratch[PROBE_SCRATCH] = 0;
            mode = savedMode();
            // No mode saved (first power-on): the build's mode, 640x480p60, the one every HDMI
            // display must accept, and no question asked, so a new console shows its picture
            // (and its lights) at once. The probe runs only when IZVĒLE is held at power-on.
            s_probing = false;
            if (mode < 0)
                mode = HDMI_VIDEO_MODE;
        }
        video_output_select_mode(mode);
        return video_output_get_mode_id();
    }

    bool probing()
    {
        return s_probing;
    }

    // ---------------------------------------------------------------- screen
    static inline uint16_t rgb555(int r, int g, int b)
    {
        return (uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
    }

    // Text at scale s (8 px font), centred when x < 0.
    static void drawText(const char *text, int x, int y, int s, uint16_t colour)
    {
        const int w = 320, h = 240;
        int n = (int)strlen(text);
        if (x < 0)
            x = (w - n * 8 * s) / 2;
        for (int row = 0; row < 8 * s; row++)
        {
            int py = y + row;
            if (py < 0 || py >= h)
                continue;
            uint16_t *line = hstx_getlineFromFramebuffer(py);
            for (int i = 0; i < n; i++)
            {
                char c = text[i];
                if ((unsigned char)c < FONT_FIRST_ASCII || (unsigned char)c >= FONT_FIRST_ASCII + FONT_N_CHARS)
                    c = '?';
                uint8_t slice = (uint8_t)getcharslicefrom8x8font(c, row / s);
                for (int b = 0; b < 8; b++, slice >>= 1)
                {
                    if (!(slice & 1))
                        continue;
                    for (int k = 0; k < s; k++)
                    {
                        int px = x + (i * 8 + b) * s + k;
                        if (px >= 0 && px < w)
                            line[px] = colour;
                    }
                }
            }
        }
    }

#if RIGA8_BRANDING
    // RĪGA-8: the R8 font and brand colours (riga8cards.cpp probeRow)
    static void drawScreen(int secondsLeft)
    {
        char name[32];
        snprintf(name, sizeof(name), "%s", video_output_mode_name(video_output_get_mode_id()));
        for (char *p = name; *p; p++)
            *p = (char)toupper((unsigned char)*p);
        for (int y = 0; y < 240; y++)
        {
            r8card::probeRow(y, name, secondsLeft, false);
            r8ui::outputRow(hstx_getlineFromFramebuffer(y), 256);
        }
    }

    static void drawMessage(const char *)
    {
        for (int y = 0; y < 240; y++)
        {
            r8card::probeRow(y, nullptr, 0, true);
            r8ui::outputRow(hstx_getlineFromFramebuffer(y), 256);
        }
    }
#else
    static void drawScreen(int secondsLeft)
    {
        const uint16_t bg = rgb555(16, 8, 48);
        const uint16_t frame = rgb555(120, 228, 255);
        const uint16_t white = rgb555(250, 244, 255);
        const uint16_t amber = rgb555(255, 190, 104);
        for (int y = 0; y < 240; y++)
        {
            uint16_t *line = hstx_getlineFromFramebuffer(y);
            // A frame at the very edge shows how much of the picture the display crops.
            bool edge = y < 2 || y >= 238;
            for (int x = 0; x < 320; x++)
                line[x] = (edge || x < 2 || x >= 318) ? frame : bg;
        }
        char name[32];
        snprintf(name, sizeof(name), "%s", video_output_mode_name(video_output_get_mode_id()));
        for (char *p = name; *p; p++)
            *p = (char)toupper((unsigned char)*p);
        drawText("VIDEO MODE", -1, 36, 2, frame);
        drawText(name, -1, 70, 2, white);
        drawText("CAN YOU SEE THIS?", -1, 120, 1, white);
        drawText("PRESS ANY BUTTON TO KEEP IT", -1, 136, 1, white);
        char msg[40];
        snprintf(msg, sizeof(msg), "NEXT MODE IN %2d S", secondsLeft);
        drawText(msg, -1, 176, 1, amber);
        drawText("HOLD SELECT AT POWER-ON TO RETRY", -1, 212, 1, rgb555(176, 150, 210));
    }

    static void drawMessage(const char *text)
    {
        const uint16_t bg = rgb555(16, 8, 48);
        for (int y = 120; y < 196; y++)
        {
            uint16_t *line = hstx_getlineFromFramebuffer(y);
            for (int x = 2; x < 318; x++)
                line[x] = bg;
        }
        drawText(text, -1, 140, 2, rgb555(130, 255, 170));
    }
#endif

    // ---------------------------------------------------------------- buttons
    // Buttons of both controller ports (and USB pads), NES order: 0x01 A,
    // 0x02 B, 0x04 SELECT, 0x08 START, 0x10 UP, 0x20 DOWN, 0x40 LEFT, 0x80 RIGHT.
    static uint32_t readButtons()
    {
        uint32_t v = 0;
#if NES_PIN_CLK != -1
        nespad_read_start();
        sleep_us(200);
        nespad_read_finish();
        for (int i = 0; i < 2; i++)
        {
            uint32_t p = nespad_states[i];
            // An empty port or a dead pull-up can read every button: not a press.
            bool impossible = (p & 0x30) == 0x30 || (p & 0xC0) == 0xC0;
            if (!impossible)
                v |= p;
        }
#endif
        tuh_task();
        for (int i = 0; i < 2; i++)
        {
            uint32_t b = io::getCurrentGamePadState(i).buttons;
            if (b & io::GamePadState::Button::A) v |= 0x01;
            if (b & io::GamePadState::Button::B) v |= 0x02;
            if (b & io::GamePadState::Button::SELECT) v |= 0x04;
            if (b & io::GamePadState::Button::START) v |= 0x08;
        }
        return v;
    }

    static void writeScratchAndReboot(uint32_t value)
    {
        watchdog_hw->scratch[PROBE_SCRATCH] = value;
        // watchdog_reboot(0,0,0), not watchdog_enable(): the latter marks the reboot
        // as "the menu picked a rom" (FrensHelpers.cpp initAll).
        watchdog_reboot(0, 0, 0);
        while (true)
            tight_loop_contents();
    }

    // SELECT held on a controller now (about 0.1 s of steady readings).
    static bool selectHeld()
    {
        for (int i = 0; i < 6; i++)
        {
            if ((readButtons() & 0x04) == 0)
                return false;
            sleep_ms(16);
        }
        return true;
    }

    void runProbe()
    {
#if !VIDEO_MODE_PROBE
        return;
#endif
        if (!s_probing && !selectHeld())
            return;
        s_probing = true;
        const int mode = video_output_get_mode_id();
        printf("Video mode probe: showing %s for %d s\n", video_output_mode_name(mode), PROBE_SECONDS);

        // A button must be seen released first: one held at power-on (SELECT to
        // start the probe) or stuck must not count as "keep".
        bool released = false;
        int releasedFrames = 0;
        int shown = -1;
        absolute_time_t end = make_timeout_time_ms(PROBE_SECONDS * 1000);
        while (!time_reached(end))
        {
            int left = (int)((absolute_time_diff_us(get_absolute_time(), end) + 999999) / 1000000);
            if (left != shown)
            {
                drawScreen(left);
                shown = left;
            }
#if ENABLE_VU_METER && defined(RIGA8_BOARD)
            // the lights say it is alive, with or without a picture: the backlight breathes and
            // the light line runs down the seconds left for this mode
            {
                const int64_t usLeft = absolute_time_diff_us(get_absolute_time(), end);
                ledsProbeFrame((int)(usLeft * 256 / ((int64_t)PROBE_SECONDS * 1000000)),
                               (int)(to_ms_since_boot(get_absolute_time()) / 16));
            }
#endif
            uint32_t buttons = readButtons();
            if (!released)
            {
                releasedFrames = buttons ? 0 : releasedFrames + 1;
                released = releasedFrames >= 6;
            }
            else if (buttons)
            {
                printf("Video mode probe: keeping %s\n", video_output_mode_name(mode));
                drawMessage("SAVED");
                sleep_ms(600);
                watchdog_hw->scratch[PROBE_SCRATCH] = 0;
                uint32_t opts = Frens::getFlashParamsOptions();
                opts &= ~(FLASHPARAM_OPT_VIDEO_MODE_MASK | FLASHPARAM_OPT_VIDEO_MODE_SAVED);
                opts |= FLASHPARAM_OPT_VIDEO_MODE_SAVED | ((uint32_t)mode << FLASHPARAM_OPT_VIDEO_MODE_SHIFT);
                // Writes and reboots; boots normally in this mode from then on.
                Frens::writeFlashParamsOptions(opts);
                // Only returns when the write was refused: try again at the next boot.
                printf("Video mode probe: could not save the mode\n");
                return;
            }
            sleep_ms(16);
        }
        int next = (mode + 1) % VIDEO_MODE_COUNT;
        if (s_tries + 1 >= PROBE_GIVE_UP)
        {
            printf("Video mode probe: no answer in %d modes, starting in %s unsaved\n", s_tries + 1,
                   video_output_mode_name(HDMI_VIDEO_MODE));
            writeScratchAndReboot(PROBE_FALLBACK);
        }
        printf("Video mode probe: no answer, trying %s\n", video_output_mode_name(next));
        writeScratchAndReboot(PROBE_MAGIC | ((uint32_t)(s_tries + 1) << 8) | (uint32_t)next);
    }
#else
    int selectForBoot() { return 0; }
    bool probing() { return false; }
    void runProbe() {}
#endif
} // namespace videomode
