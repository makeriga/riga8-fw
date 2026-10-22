#include "menu.h"
#include "FrensHelpers.h"
#include <cstring>

// called by menu.cpp
// shows emulator specific splash screen
static int fgcolorSplash = DEFAULT_FGCOLOR;
static int bgcolorSplash = DEFAULT_BGCOLOR;
#if RIGA8_BRANDING
// RIGA-8 splash: our name on top, the upstream credits kept below, worded
// without console or connector trade names.
#define CMAGENTA 0x14
#define CCYAN 0x2C
void splash()
{
    char s[MAX_SCREEN_COLS + 1];
    ClearScreen(bgcolorSplash);

    strcpy(s, "RIGA-8");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 2, s, CMAGENTA, bgcolorSplash);
    strcpy(s, "8-bit console kit");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 3, s, fgcolorSplash, bgcolorSplash);

    strcpy(s, "Emulator");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 6, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "@jay_kumogata");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 7, s, CLIGHTBLUE, bgcolorSplash);
    strcpy(s, "Pico Port__________Video Driver");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 9, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "@shuichi_takano_____fliperama86");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 10, s, CLIGHTBLUE, bgcolorSplash);
    strcpy(s, "Menu System & SD Card Support");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 12, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "@frenskefrens");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 13, s, CLIGHTBLUE, bgcolorSplash);
    strcpy(s, "Controller support");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 15, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "@PaintYourDragon @adafruit");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 16, s, CLIGHTBLUE, bgcolorSplash);

    strcpy(s, "MAKE RIGA");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 19, s, CMAGENTA, bgcolorSplash);
    strcpy(s, "Free software, GPL-3.0. Source:");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 22, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "github.com/makeriga/RIGA-8");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 23, s, CCYAN, bgcolorSplash);
    strcpy(s, "Based on github.com/PicoPlus-devel/");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 25, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "pico-infonesPlus");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 26, s, CCYAN, bgcolorSplash);
}
#else
void splash()
{
    char s[MAX_SCREEN_COLS + 1];
    ClearScreen(bgcolorSplash);

    strcpy(s, "Pico-Info");
    putText(SCREEN_COLS / 2 - (strlen(s) + 4) / 2, 2, s, fgcolorSplash, bgcolorSplash);

    putText((SCREEN_COLS / 2 - (strlen(s)) / 2) + 7, 2, "N", CRED, bgcolorSplash);
    putText((SCREEN_COLS / 2 - (strlen(s)) / 2) + 8, 2, "E", CGREEN, bgcolorSplash);
    putText((SCREEN_COLS / 2 - (strlen(s)) / 2) + 9, 2, "S", CBLUE, bgcolorSplash);
    putText((SCREEN_COLS / 2 - (strlen(s)) / 2) + 10, 2, "+", fgcolorSplash, bgcolorSplash);

    strcpy(s, "NES emulator for RP2040/2350");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 3, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "Emulator");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 5, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "@jay_kumogata");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 6, s, CLIGHTBLUE, bgcolorSplash);
#if !HSTX
    strcpy(s, "Pico Port");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 9, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "@shuichi_takano");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 10, s, CLIGHTBLUE, bgcolorSplash);
#else
    strcpy(s, "Pico Port___________HDMI Driver");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 9, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "@shuichi_takano_____fliperama86");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 10, s, CLIGHTBLUE, bgcolorSplash);
#endif
    strcpy(s, "Menu System & SD Card Support");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 13, s, fgcolorSplash, bgcolorSplash);
    strcpy(s, "@frenskefrens");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 14, s, CLIGHTBLUE, bgcolorSplash);

    strcpy(s, "NES/WII controller support");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 17, s, fgcolorSplash, bgcolorSplash);

    strcpy(s, "@PaintYourDragon @adafruit");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 18, s, CLIGHTBLUE, bgcolorSplash);

    strcpy(s, "PCB Design:");
    putText(2, 21, s, fgcolorSplash, bgcolorSplash);

    strcpy(s, "@johnedgarpark DynaMight");
    putText(13, 21, s, CLIGHTBLUE, bgcolorSplash);

    strcpy(s, "3D Printed Case & artwork: DynaMight");
    putText(2, 23, s, fgcolorSplash, bgcolorSplash);

    strcpy(s, "https://github.com/");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 25, s, CLIGHTBLUE, bgcolorSplash);
    strcpy(s, "PicoPlus-devel/pico-infonesPlus");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 26, s, CLIGHTBLUE, bgcolorSplash);
}
#endif // RIGA8_BRANDING
