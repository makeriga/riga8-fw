// RĪGA-8 home screen (UI v2 stages 2 and 3, docs/UI_V2.md; riga8-games docs/CONSOLE.md):
// the first screen after the ident. A hero banner of the focused thing over rows of cards:
// TURPINĀT (or SĀKUMS), DIVIEM, one row per shelf, VISAS SPĒLES, LASĪTAVA (/books, the reader in
// riga8reader.cpp), TV (/tv), MŪZIKA and KONSOLE (settings, the SD card's folders), with the
// game page (A / IZVĒLE on a card), the controller page (SĀC ŠEIT) and, at the first
// power-on, the language choice. Layout and colours: docs/ui-v2/stream.py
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
// slice an open-seek-read-close, so nothing stays open between frames. A <leds> tag gives a
// game its lights' colours (focusLedPalette, ledPaletteOf; menu.cpp hands them to riga8lights).
#pragma once
#include <stdint.h>
#include <stddef.h>

#include <strings.h>

#if RIGA8_BRANDING && HSTX
namespace r8home
{
    // A TV channel's file (/tv/...): started from the TV row or by the idle home, never in
    // the recently played list
    static inline bool isTvPath(const char *path)
    {
        return path && strncasecmp(path, "/tv/", 4) == 0;
    }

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
    bool lastBeginNoMemory(); // the last begin() failed for want of memory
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
        ACT_CREDITS,      // TITRI: the credits roll (riga8splash::credits)
    };
    // pushed: buttons pressed this frame (with the menu's auto-repeat on the D-pad); held: down now
    Action input(uint32_t pushed, uint32_t held);
    const char *actionPath();
    // The song playing now (full path) or nullptr, for the MŪZIKA cards
    void setMusicPlaying(const char *path);
    // Frames without input before the screensaver may start (it does not while a preview plays).
    // With TV channels in /tv the home has no screensaver: tvIdle takes over instead.
    bool idle(int frames);
    // Idle on the home for 3 minutes with channels in /tv: true with a random channel in
    // actionPath(), to start in watch mode (any button comes back home)
    bool tvIdle(int frames);
    // While a book is read: how far, 0..2048 for the light line's eight LEDs; -1 otherwise
    int ledProgress();
    // True when the screen would not change this frame (a still reader page): skip drawing it.
    // Call once a frame, after tick().
    bool frameStill();

    // The lights' palette of the game with the focus (a card in a row, the hero, the game
    // page) from its <leds> tag: 9 bytes RGB, the light line's left end, its right end, the
    // backlight. nullptr: anything else, or no tag (the brand's colours). Valid until end().
    const uint8_t *focusLedPalette();
    // The same for the game at path (actionPath() before a game starts), nullptr if the home
    // does not know it or it has no tag. Valid until end().
    const uint8_t *ledPaletteOf(const char *path);

    // For the host harness: the screen in use and a short description of the focus
    const char *debugState();
}
#endif
