// RĪGA-8 cover browser: the rom browser as a strip of box art with a preview "TV" (a looping
// clip, a slideshow or the box art) and an info card with a scrolling description for the
// highlighted game, plus a details page (START). The metadata is the pico-infonesPlus
// standard on the SD card, keyed by the ROM's CRC: /metadata/NES/descr, images/160, and the
// RĪGA-8 preview clips in /metadata/NES/video (METADATA.md in the firmware repo).
// Drawn by the menu skin (riga8ui) when the card has a /metadata/NES folder; otherwise the
// plain list.
#pragma once
#if RIGA8_BRANDING && HSTX
#include "RomLister.h"

namespace r8covers
{
    // Index the listed folder (the current directory). True when it gets the cover view.
    // Cheap when called again for the same listing.
    bool begin(Frens::RomLister &list, const char *dirName);
    // Forget the cached listing and pictures: the card was changed behind our back (USB
    // drive mode) or the list was re-read.
    void invalidate();
    // Free everything (leaving the browser, starting a game). Saves new CRCs first.
    void end();
    bool active();
    // The highlighted entry (index into the listing).
    void select(int index);
    // Once per frame before the screen is drawn: animation and a slice of file loading.
    void tick(int frame);
    // Draw scanline y over the menu background (riga8ui R/G/B).
    void row(int y, int frame);
    // Button names for the hint line (the button layout setting may swap A and B).
    void setHints(const char *a, const char *b);
    // Frames without input before the screensaver: longer here, the preview keeps playing.
    int idleFrames();

    // Details page of the highlighted game (START). Only for files, not folders.
    bool canOpenDetails();
    void openDetails();
    bool detailsOpen();
    enum DetailsAction
    {
        DETAILS_NONE,
        DETAILS_PLAY,
        DETAILS_CLOSE
    };
    // Buttons while the page is open: up / down scroll the description.
    DetailsAction detailsInput(bool up, bool down, bool play, bool back);

    // A game's name for PAUZE: <name> from its description on the card (by CRC), else its
    // file name tidied up (romPath may be a full path). UTF-8. False when there is neither.
    bool gameTitle(uint32_t crc, const char *romPath, char *out, size_t cap);
}
#endif
