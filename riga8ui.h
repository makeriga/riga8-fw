// RĪGA-8 screen kit: the face-art scene, the logo (generated from the PCB silkscreen font,
// riga8_brand.h), the R8 pixel font, the boot chime and the menu skin. Used by the boot
// screen, the screensaver and every menu screen (menu.cpp).
#pragma once
#include <stdint.h>

#if RIGA8_BRANDING && HSTX
namespace r8ui
{
    static const int W = 320, H = 240;
    static const int SUN_X = 160, SUN_R = 50;
    static const int NO_GLINT = -100000;

    struct C3
    {
        int r, g, b;
    };
    // Palette (screen): chrome stops top to bottom, and the UI colours
    extern const C3 CHROME[4];
    extern const C3 SHADOW, CREAM, CYAN, AMBER, PINK, RED, GREEN, DIMTEXT;

    // One scanline is composed in R, G, B, then written out with outputRow.
    extern uint8_t R[W], G[W], B[W];
    extern int HZ; // horizon row

    int ease(int f, int t0, int dur);
    static inline C3 mix(C3 a, C3 b, int t)
    {
        return {a.r + (((b.r - a.r) * t) >> 8), a.g + (((b.g - a.g) * t) >> 8), a.b + (((b.b - a.b) * t) >> 8)};
    }
    static inline void blendPx(int x, C3 c, int a)
    {
        R[x] = (uint8_t)(R[x] + (((c.r - R[x]) * a) >> 8));
        G[x] = (uint8_t)(G[x] + (((c.g - G[x]) * a) >> 8));
        B[x] = (uint8_t)(B[x] + (((c.b - B[x]) * a) >> 8));
    }
    void scaleRow(int a, int x0 = 0, int x1 = W);
    void outputRow(uint16_t *line, int a, int x0 = 0);
    // Called with each line outputRow writes (nullptr: none). The firmware's diagnostics line
    // (riga8diag.h) draws itself into the top lines through it; the PC tools leave it empty.
    extern void (*rowHook)(uint16_t *line);

    // Scene
    void initStars(int maxY);
    void sceneRow(int y, int f, int sunY, int gridA, int scroll);
    void glassRow(int y, int a, int x0, int x1, int y0, int y1);

    // Text in the R8 pixel font (5 x 7 in an 8 px cell), scaled, with an optional glint
    int textWidth(const char *s, int scale, int spacing);
    void textRow(int y, const char *s, int tx, int ty, int scale, int spacing, C3 c, int alpha);
    void textShadowRow(int y, const char *s, int tx, int ty, C3 c, int alpha); // 1x text with a drop shadow
    uint8_t fontSlice(char c, int row);                                       // bit 0 = left pixel

    // Encoded text for screens that lay out their own lines (the cover browser): one byte per
    // glyph, printable ASCII as is (upper-cased, the font has capitals only) and the Latvian
    // capitals as codes >= 0x80, drawn with their macron, caron or cedilla. UTF-8 in.
    int encodeText(const char *utf8, uint8_t *out, int max);
    // Greedy word wrap of enc[0..n) into lines of at most cols glyphs, at most maxLines of
    // them; the last kept line ends in "..." when text is left over. lines is maxLines x
    // (cols + 1) bytes, each zero-terminated. Returns the line count.
    int wrapText(const uint8_t *enc, int n, int cols, int maxLines, uint8_t *lines);
    // One row of encoded text at a 6 px pitch with a 1 px shadow, accents two rows above the
    // cap line (macron, caron) or two below (cedilla): the text needs rows ty-2 .. ty+9.
    void text6Row(int y, const uint8_t *s, int tx, int ty, C3 c, int alpha = 256);
    // Row r (-2 .. 9) of an encoded glyph, accents included; bit 0 = left pixel of the 8 px cell
    uint8_t glyphSlice(uint8_t g, int r);
    static inline int text6Width(int n) { return n ? n * 6 - 1 : 0; }

    // Logo (generated from the PCB lockup): chrome wordmark and the subtitle
    enum LogoSize
    {
        LOGO_BOOT,
        LOGO_MENU
    };
    int logoWidth(LogoSize s);
    int logoHeight(LogoSize s);
    // Wordmark with drop shadow and an optional glint (screen column at the cap line)
    void logoRow(int y, LogoSize s, int x, int top, int alpha, int glint = NO_GLINT, bool shadow = true);
    int subWidth();
    int subHeight();
    // "IZKLAIDES SISTĒMA" under the boot-size wordmark, at the PCB's spacing: returns its top row
    int subTopBelow(int logoTop);
    void subRow(int y, int x, int top, C3 c, int alpha);

    // Boot chime over the video link's audio packets
    namespace chime
    {
        void begin();
        void topUp();
        void fadeOut(int frames);
        void finish();
    }

    // Menu skin
    enum MenuLayout
    {
        LAYOUT_GENERIC, // any menu screen: glass over the whole text grid
        LAYOUT_BROWSER, // the game list: logo band, list panel, hint footer
        LAYOUT_COVERS   // the cover browser (riga8covers.cpp draws everything over the scene)
    };
    extern MenuLayout menuLayout;
    // Background for menu scanline y (scene, dimmed, with panels and the logo band).
    // gridTop/gridRows: the text grid's first row and row count (overscan setting).
    void menuBackgroundRow(int y, int frame, int listRow0, int listRow1);
    // Theme colour for a menu palette colour (RGB555 as used by the menu)
    C3 themeColour(uint16_t rgb555);
    void selectionRow(int y, int y0, int x0, int x1); // the highlight bar under the selected row
    // Title band of a text-grid screen at y0, a lit gradient with the title centred in it and a
    // bright line under it: one 8 px row with 1x text, or two rows with 2x text when tall.
    void headerRow(int y, int y0, const char *title, bool tall);

    // One row of the menu's text grid, set at the 6 px pitch of the R8 font instead of the
    // grid's 8 px. Runs of text keep the grid column they start in (so columns still line up),
    // a row that is centred in the grid stays centred, and a lit tile (a coloured cell) is
    // drawn behind its run only. x0: pixel of grid column 0; rowTop: the row's first line.
    // Latvian letters come as the bytes GRID_LATVIAN_FIRST.. (riga8lang.h G()); their macron or
    // caron sits on the line above rowTop, so the caller draws row+1 on a row's last line too.
    static const int GRID_LATVIAN_FIRST = 14;
    struct GridCell
    {
        char ch;
        bool tile;
        C3 fg;
    };
    void gridRow(int y, int rowTop, const GridCell *cells, int cols, int x0);
    // A glass card behind a centred message: darker than the screen, pink edge, cut corners.
    void cardRow(int y, int x0, int x1, int y0, int y1);

    // crc.idx stamps (FAT date << 16 | time): equal, or apart by whole hours, at most 14, with the
    // same minutes and seconds. An unzip on Linux often writes FAT times in the kernel's time zone
    // (UTC) while the zip's times are local, which moves every file by the zone's hours; name and
    // size must match as well (riga8home / riga8covers loadIndex).
    inline long stampSeconds(uint32_t s)
    {
        long y = 1980 + (long)((s >> 25) & 127), m = (long)((s >> 21) & 15), d = (long)((s >> 16) & 31);
        y -= m <= 2;
        long era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        long days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy; // days from civil
        return days * 86400 + (long)((s >> 11) & 31) * 3600 + (long)((s >> 5) & 63) * 60 + (long)(s & 31) * 2;
    }
    inline bool stampMatch(uint32_t a, uint32_t b)
    {
        if (a == b)
            return true;
        if ((a & 0x7FF) != (b & 0x7FF)) // minutes and seconds
            return false;
        long d = stampSeconds(a) - stampSeconds(b);
        return d >= -14L * 3600 && d <= 14L * 3600;
    }
}
#endif
