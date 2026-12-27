// RĪGA-8 UI v2 screens in the R1 look (brand pack v2: mask black, ENIG gold wordmark, silk
// text, the light-line gradient for focus): the power-on ident, PAUZE, IESTATĪJUMI and the
// small pieces every v2 screen shares (text, the hint bar with the pad's buttons, pad icons).
// Layout and colours follow docs/ui-v2/stream.py (S0_ident, S6_pause) at 320 x 240.
//
// Everything here draws one scanline at a time into r8ui::R/G/B (riga8ui.h), like the rest of
// the menu skin, and keeps no hardware state, so hosttest/covers renders it on a PC. The
// loops that read the pad and run these screens are in menu.cpp (riga8 section).
#pragma once
#include <stdint.h>
#include "riga8ui.h"

#if RIGA8_BRANDING && HSTX
namespace r8card
{
    using r8ui::C3;
    // Brand pack v2 colours (riga8_brand.h, RGB888)
    extern const C3 BLACK, GOLD, GLOW, HALO, SILK, DIM, CHOC, LATTE, CREAM, CABLE;
    extern const C3 LL[8]; // the light line, left to right

    // Light-line gradient across x0..x1, at x
    C3 lightLine(int x, int x0, int x1);

    // Text in the R8 pixel font, UTF-8 (capitals and Latvian letters), cap line at ty (accents
    // two rows above, cedillas two below), 6 px pitch, scale 1 or 2. shadow: a mask-black copy
    // one step down-right, for text over a picture.
    int textWidth(const char *utf8, int scale = 1);
    void text(int y, const char *utf8, int x, int ty, C3 c, int scale = 1, bool shadow = false);
    void textCentred(int y, const char *utf8, int cx, int ty, C3 c, int scale = 1, bool shadow = false);

    // Shapes, for scanline y
    void fill(int y, int x0, int x1, C3 c, int alpha = 256);
    void lightBar(int y, int x0, int y0, int x1, int y1); // light-line gradient box
    // Panel with the top-left and bottom-right corners cut (stream.py panel)
    void panel(int y, int x0, int y0, int x1, int y1, C3 fillC, C3 edge, int cut);
    // The two pads as small chevrons: lit in light-line colours when connected (bit 0, bit 1)
    void padIcons(int y, int x, int y0, int padsMask);
    // A or B as on the pad: a chocolate round cap with a cream letter (11 px)
    void cap(int y, int x, int y0, char letter);

    // Hint bar at the foot of the screen: the pad's buttons and what they do here.
    struct Hint
    {
        char key;          // 'A', 'B': a round cap; 'S' (SĀKT), 'I' (IZVĒLE): a white pill
        const char *label; // UTF-8
    };
    void hintBar(int y, const Hint *hints, int n, int padsMask = -1 /* -1: no pad icons */);

    // ---------------------------------------------------------------- card menus
    static const int FOCUS_LANG = -2; // the LV | EN switch at the card's foot
    struct Row
    {
        const char *label;
        const char *value; // right-aligned, or nullptr
        bool langValue;    // the value is the LV | EN switch
        bool dim;          // nothing to do here now (IELĀDĒT with no save)
    };
    struct Menu
    {
        int x0, y0, x1;      // the card; its height follows from the rows
        const char *title;   // 2x, beside the wordmark
        const char *subtitle; // the game's name, quiet (or nullptr)
        const Row *rows;
        int nRows;
        int focus;           // row, or FOCUS_LANG
        bool langFooter;     // LV | EN at the foot
        int padsMask;        // pad icons at the foot (-1: none)
        int lang;            // the language now (0 LV, 1 EN)
        int holdProgress;    // 0..256: SERVISS hold (a thin bar under the card)
        // a question over the card (nullptr: none) with JĀ / NĒ, answer 0 = yes, 1 = no
        const char *question, *question2;
        const char *yes, *no;
        int answer;
        const char *toast;   // a short message over the card (nullptr: none)
        const char *footnote; // quiet text at the foot's left (IESTATĪJUMI: the firmware version)
        Hint hints[3];
        int nHints;
    };
    int menuHeight(const Menu &m);
    void menuRow(int y, const Menu &m);

    // A picture row (RGB555, 320 px, as in the frame buffer) into R/G/B, scaled by a (0..256):
    // the game behind PAUZE at 72/256, as stream.py darkens it
    static const int PAUSE_DIM = 72;
    void pictureRow(const uint16_t *src, int a);

    // PAUZE (stream.py S6_pause): the rows in order, as the device loop acts on them
    enum PauseItem
    {
        PAUSE_CONTINUE,
        PAUSE_RESTART,
        PAUSE_SAVE,
        PAUSE_LOAD,
        PAUSE_SETTINGS,
        PAUSE_HOME,
        PAUSE_ITEMS
    };
    // Fills m (and rows) with the PAUZE card in the language r8lang::current
    void pauseCard(Menu &m, Row *rows, const char *gameTitle, int focus, bool haveSave, int padsMask);
    // IESTATĪJUMI, for everyone: the language, the old TV look, the lights, the game music, the
    // pad test
    enum SettingsItem
    {
        SET_LANGUAGE,
        SET_CRT,
        SET_LIGHTS, // the LEDs' brightness, off to bright (settings.ledLevel)
        SET_MUSIC,  // the games' music: in menus, everywhere, off (settings.gameMusic, R8INFO_MUSIC_*)
        SET_PADTEST,
        SET_ITEMS
    };
    void settingsCard(Menu &m, Row *rows, int focus, bool crtOn, int padsMask, int ledLevel = 0, int gameMusic = 0,
                      const char *footnote = nullptr);

    // ---------------------------------------------------------------- the ident
    // Power-on ident, 7.5 s on the "Rīga dimd!" sound: the speedlines run in, the eight
    // light-line colours sweep under the mark (the LEDs do the same, ledsIdentFrame), the gold
    // wordmark lands on "dimd!", IZKLAIDES SISTĒMA and the credit line follow.
    // ---- the first power-on's "Keep this picture?" probe (videomode.cpp). Nobody has picked a
    // language yet, so every line is in Latvian with the English under it. saved: the
    // confirmation instead of the question.
    void probeRow(int y, const char *modeName, int secondsLeft, bool saved);

    static const int IDENT_FRAMES = 450;  // the sound's length at 60 fps
    static const int IDENT_LAND = 78;     // the wordmark lands ("dimd!", 1.30 s)
    static const int IDENT_FADE = 30;     // fade to the menu at the end
    void identBegin();                    // lays out the speedlines (once per ident)
    void identRow(int y, int frame, int fade /* 0..256 */);
    // Light-line segment i (0..7) at frame: level 0..256; *strike: the moment it lights
    int identSegment(int i, int frame, bool *strike);

    // The ident's sound: IMA ADPCM at R8_IDENT_RATE, from flash
    namespace identSound
    {
        void begin(uint32_t outRate);
        // Next output sample (mono, 16 bit), resampled to outRate; 0 after the end
        int16_t next();
        bool done();
        void fadeOut(int samples); // to silence over this many output samples
    }
}
#endif
