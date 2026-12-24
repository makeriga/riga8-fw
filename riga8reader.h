// RĪGA-8 LASĪTAVA: the book reader (UI v2 stage 3, docs/UI_V2.md section 6; riga8-games
// books/README.md for the book format, docs/CONSOLE.md for where the files are).
//
// A book is /books/<slug>/book.txt (UTF-8: a header of "key: value" lines, a blank line, then
// "## N. TITLE" parts, "@plate NAME" lines and paragraphs) with plates/NAME.555 (256 x 144
// RGB555) beside it. The reader loads the whole text into memory (PSRAM), lays it out in pages
// a part at a time in the reading font (riga8_read_font.h, tools/make_read_font.py) and keeps
// the place in each book in /SAVES/books.txt (and a copy, books.bak, for a power cut during a
// save): in the firmware's own save folder, so updating /books never loses a place.
//
// Screens (320 x 240, drawn a scanline at a time into r8ui::R/G/B like the home):
//   PAGE      17 lines of text, or a plate on a page of its own (a part's opening plate with
//             the part's title over its upper-left area); A / RIGHT next, B / LEFT back
//   CONTENTS  the parts (IZVĒLE)
//   PROMPT    SĀKT: TURPINĀT LASĪT / SATURS / AIZVĒRT GRĀMATU, over the page
// It runs inside the home (riga8home.cpp, screen SCR_READER): the home's loop reads the pad,
// draws and gives the reader its share of the file work.
#pragma once
#include <stdint.h>

#if RIGA8_BRANDING && HSTX
namespace r8read
{
    // The place saved for a book (for the home's cards and hero)
    struct Place
    {
        bool valid;
        int part;          // part index (0-based); -1: the end was reached
        uint32_t offset;   // in the part's text, as the reader stores it
        int permille;      // how much of the book is read, 0..1000
        uint32_t seq;      // larger: read more recently
        char plate[40];    // the opening plate of the part being read ("" if none)
        int page;          // in the part, for pages with the same offset; -1: not known
    };
    // Every place in /SAVES/books.txt, one call each (slug, place). Returns how many.
    int forEachPlace(void (*fn)(const char *slug, const Place &p, void *ctx), void *ctx);

    // Open /books/<slug>/book.txt (title: shown while it loads). contents: open on the
    // contents page. False when there is not enough memory or no such file.
    bool open(const char *slug, const char *title, bool contents);
    // Save the place and free everything
    void close();
    bool active();
    // After close: the place as it was saved (the home updates its card)
    const Place &lastPlace();
    const char *lastSlug();

    void tick(int frame);
    // One slice of file work: the text (16 KB at a time), the plates near the page, the place.
    // False when there is nothing to do now.
    bool work();
    void row(int y);
    // True when the next frame would look exactly like the last (call once a frame, before row())
    bool still();

    enum Result
    {
        RES_NONE,
        RES_CLOSE, // back to the home, where it was
        RES_HOME,  // B held: the home's top
    };
    // Buttons as r8home::Button; pushed: pressed this frame (the D-pad auto-repeats), held: down
    Result input(uint32_t pushed, uint32_t held, int padsMask);

    // The light line while reading: how far into the book, 0..2048 (eighths of 256), or -1
    int ledProgress();

    // For the host harness: the screen and the place
    const char *debugState();
}
#endif
