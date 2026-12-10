// RĪGA-8 home screen (UI v2 stage 2, docs/UI_V2.md section 1; riga8-games docs/CONSOLE.md):
// the first screen after the ident. A hero banner of the focused thing over rows of cards:
// TURPINĀT, DIVIEM, JAUNUMI, one row per shelf, VISAS SPĒLES and KONSOLE (settings, the SD
// card's folders), with the game page (A / IZVĒLE on a card), the controller page (SĀC ŠEIT)
// and, at the first power-on, the language choice. Layout and colours: docs/ui-v2/stream.py
// (S1_home, S2_rows, S3_detail) at 320 x 240.
//
// Everything here draws one scanline at a time into r8ui::R/G/B and keeps no hardware state:
// the loop that reads the pad, writes the frame buffer and starts the games is
// riga8v2::home() in menu.cpp, and hosttest/covers/home_host renders the same code on a PC.
//
// Content: every .nes / .fds / .nsf in /roms/NES (or /NES, /roms), keyed by CRC like the
// cover browser (the same /metadata/NES/crc.idx), with /metadata/NES/descr (the card's text and
// the RĪGA-8 tags <tagline_lv> <desc_lv> <modes> <shelf>), images/hero (256 x 144, RGB555),
// and as fallbacks for the hero the preview clip's first frame or the box art. The recently
// played list (recentgames.h) is TURPINĀT. Files are read a slice at a time by work(), each
// slice an open-seek-read-close, so nothing stays open between frames.
#pragma once
#include <stdint.h>
#include <stddef.h>

#if RIGA8_BRANDING && HSTX
namespace r8home
{
    // The pad's buttons as the home reads them (menu.cpp maps its own bits onto these)
    enum Button : uint32_t
    {
        BTN_UP = 1,
        BTN_DOWN = 2,
        BTN_LEFT = 4,
        BTN_RIGHT = 8,
        BTN_A = 16,
        BTN_B = 32,
        BTN_SELECT = 64,
        BTN_START = 128,
    };

    // Allocate (PSRAM) and start reading the card. firstBoot: the language choice comes first
    // and SĀC ŠEIT leads the top row. False: no home (no games found, or no memory): the caller
    // shows the old browser, which reaches every file on the card.
    bool begin(int padsMask, bool firstBoot);
    // Free everything (a game is starting). The place in the rows is kept for the next begin.
    void end();
    bool active();
    // The card changed behind our back (USB drive mode): read it again at the next begin.
    void invalidate();

    // Once per frame: animation and focus easing (no file access).
    void tick(int frame, int padsMask);
    // One slice of file work (a few KB); false when there is nothing left to do now. The
    // caller runs it after drawing, as long as the frame's time budget allows.
    bool work();
    // Draw scanline y (0..239) of the current screen into r8ui::R/G/B.
    void row(int y);

    enum Action
    {
        ACT_NONE,
        ACT_PLAY,         // start actionPath()
        ACT_SETTINGS,     // IESTATĪJUMI (riga8v2::settingsMenu)
        ACT_BROWSE,       // the SD card's folders: the old cover browser
        ACT_LANGUAGE,     // the language was switched (r8lang::current): save it
        ACT_MUSIC,        // start or stop the song at actionPath() (wavplayer)
    };
    // pushed: buttons pressed this frame (with the menu's auto-repeat on the D-pad); held: down now
    Action input(uint32_t pushed, uint32_t held);
    const char *actionPath();
    // The song playing now (full path) or nullptr, for the MŪZIKA cards
    void setMusicPlaying(const char *path);
    // Frames without input before the screensaver may start (it does not while a preview plays)
    bool idle(int frames);

    // For the host harness: the screen in use and a short description of the focus
    const char *debugState();
}
#endif
