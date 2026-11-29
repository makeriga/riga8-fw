// RĪGA-8 cover browser: the rom browser as a strip of box art with a preview "TV" (a looping
// clip or a slideshow) and an info card for the highlighted game, from metadata files next to
// the roms (Game.txt, Game.r8m; format and tool: tools/r8meta.py in the firmware repo).
// Drawn by the menu skin (riga8ui) when the folder on display has any such file; folders
// without metadata keep the plain list.
#pragma once
#if RIGA8_BRANDING && HSTX
#include "RomLister.h"

namespace r8covers
{
    // Index the metadata of the listed folder (the current directory). True when the folder
    // gets the cover view. Cheap when called again for the same listing.
    bool begin(Frens::RomLister &list, const char *dirName);
    // Forget the cached listing and pictures: the card was changed behind our back (USB
    // drive mode) or the list was re-read.
    void invalidate();
    // Free everything (leaving the browser, starting a game).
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
}
#endif
