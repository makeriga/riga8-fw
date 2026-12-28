// RĪGA-8 LASĪTAVA, the book reader: see riga8reader.h and docs/UI_V2.md section 6.
//
// The text in memory: book.txt is read whole (PSRAM) and rewritten in place, one byte per
// letter in the reading font's codes (riga8_read_font.h): paragraphs end in '\n', a plate is
// the four bytes 0x01 hi lo '\n' (its index, 6 bits each, offset by 0x20 so neither is '\n').
// The header lines and the "## " part lines leave the text: the parts are a table of
// [start, end) with their titles in a string pool.
//
// Pages are laid out a part at a time when first needed: lines broken at spaces within the
// text column, a paragraph's first line indented (not the part's first), no paragraph that
// ends in a single word when the word before it can join it, no paragraph's last line alone
// at the top of a page, no first line alone at the foot. A plate stands on a page of its own,
// but the text does not stop for it: the page it falls on is filled first and the plate follows
// that page (as a book's plates float to the next page), so no text page ends half empty
// before a plate. A plate whose file is not on the card is left out. A page is drawn by laying its lines out
// again from its first letter to the next page's (the same breaks, so the same lines).
//
// The place is the part and the offset of the page's first letter in that part's text, so it
// survives changes to the layout (and to other parts of the book). Pictures in the text have the
// offset of the text page after them, so the page number is kept too, used while it still has
// that offset.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <initializer_list>
#include "ff.h"
#include "FrensHelpers.h"
#include "riga8ui.h"
#include "riga8cards.h"
#include "riga8lang.h"
#include "riga8home.h"
#include "riga8reader.h"

#if RIGA8_BRANDING && HSTX
#include "riga8_read_font.h"

namespace r8read
{
    using r8ui::C3;
    using r8ui::W;
    using r8ui::H;
    using r8ui::mix;
    using r8ui::blendPx;
    using namespace r8card;
    using r8home::BTN_UP;
    using r8home::BTN_DOWN;
    using r8home::BTN_LEFT;
    using r8home::BTN_RIGHT;
    using r8home::BTN_A;
    using r8home::BTN_B;
    using r8home::BTN_SELECT;
    using r8home::BTN_START;

    // ------------------------------------------------------------------ sizes and places
    static const char *BOOKS = "/books";
    static const char *SAVE_DIR = "/SAVES";
    static const char *PLACES = "/SAVES/books.txt";
    static const char *PLACES_COPY = "/SAVES/books.bak"; // the same lines (savePlace)
    static const uint32_t MAX_BOOK = 2u * 1024 * 1024; // bytes of book.txt
    static const int MAX_PARTS = 256;
    static const int MAX_PLATES = 1024;
    static const int POOL = 24 * 1024;      // part titles and plate names
    static const int MAX_PAGES = 12000;
    static const int PLATE_W = 256, PLATE_H = 144;
    static const uint32_t PLATE_BYTES = PLATE_W * PLATE_H * 2;
    static const int SLOTS = 3;             // plates in memory: this page's, the next's, the last's
    static const int PLATE_ROWS = 16;       // rows read per slice (8 KB)
    static const uint32_t LOAD_SLICE = 16 * 1024;
    static const int IO_BYTES = 8 * 1024;   // the places file

    // the page (stream.py's margins: 16 px at the sides)
    static const int TEXT_X = 16, TEXT_W = 288;
    // 15 px a line (the glyphs are 12 rows: 8 px capitals, then descenders) and 13 lines: until
    // 28 Dec 12 px and 17 lines, which read as squeezed together on a TV
    static const int TEXT_Y = 18, LINE_H = 15, LINES = 13;
    static const int INDENT = 10;
    static const int CPLATE_X = 180, CPLATE_Y = 12; // contents: the plate (half size)
    static const int CLIST_Y = 96, CLIST_ROWS = 7;  // contents: the list
    static const int HEADING_LINES = 3;     // a part's title on its first page, when it has no plate
    static const int PLATE_X = (W - PLATE_W) / 2, PLATE_Y = 46;
    static const int FOOT_Y = 229;
    static const int TURN_EVERY = 5;        // the place is saved every few pages

    static const uint8_t MARK = 1;          // a plate in the text

    // ------------------------------------------------------------------ the book
    struct Part
    {
        uint32_t start, end; // the text [start, end)
        int16_t opener;      // the plate that opens it, -1: none
        uint16_t title;      // pool offset (UTF-8, capitals as written)
        uint16_t num;        // N of "## N. TITLE", 0: none
        int32_t first;       // first page in s_pages, -1: not laid out yet
        uint16_t nPages;
    };
    enum PlateState : uint8_t
    {
        PL_MISSING,
        PL_RAW,    // 256 x 144 x 2 bytes
        PL_HEADER, // the same after a 4-byte header (uint16 width, height), as the heroes
    };
    struct PlateRef
    {
        uint16_t name; // pool offset
        uint8_t state;
    };
    enum PageKind : uint8_t
    {
        PK_TEXT,
        PK_PLATE,
        PK_END,
    };
    enum PageFlag : uint8_t
    {
        PF_HEADING = 1,  // the part's title at the top (no opening plate)
        PF_TITLE = 4,    // a plate page with the part's title over it
    };
    struct Page
    {
        uint32_t off; // where its text starts (a plate page: its mark)
        uint16_t plate;
        uint8_t kind, flags;
    };
    struct Line
    {
        uint32_t off;
        uint16_t len;
        uint8_t x;
    };
    struct Layout
    {
        int part, page; // part == s_nParts: the end
        uint8_t kind, flags;
        int plate;
        int n;
        Line line[LINES];
    };
    struct Slot
    {
        int plate;  // -1 free
        int rows;   // rows read
        int readyAt;
        uint16_t *px;
    };
    struct Scratch
    {
        FIL fil;
        DIR dir;
        FILINFO fno;
        char path[FF_MAX_LFN + 64];
        char io[IO_BYTES + 1];
    };

    enum Phase : uint8_t
    {
        PH_IDLE,
        PH_LOAD,
        PH_READY,
        PH_FAILED
    };
    enum Screen : uint8_t
    {
        RS_PAGE,
        RS_CONTENTS,
        RS_PROMPT
    };

    static Phase s_phase = PH_IDLE;
    static Scratch *s_sc = nullptr;
    static uint8_t *s_text = nullptr;
    static uint32_t s_size = 0, s_loaded = 0, s_len = 0;
    static Part *s_parts = nullptr;
    static int s_nParts = 0;
    static PlateRef *s_plates = nullptr;
    static int s_nPlates = 0;
    static char *s_pool = nullptr;
    static int s_poolUsed = 0;
    static Page *s_pages = nullptr;
    static int s_nPages = 0;
    static Slot s_slot[SLOTS];
    static char s_slug[48];
    static char s_title[64], s_author[64], s_year[12];
    static bool s_wantContents = false;

    // where we are
    static Screen s_screen = RS_PAGE;
    static int s_part = 0, s_page = 0;
    static Layout s_lay, s_old;   // this page, and the one sliding out
    static int s_slide = 0;       // px: the new page's x (slides to 0)
    static int s_bump = 0;
    static int s_now = 0, s_openedAt = 0, s_hintsUntil = 0;
    static int s_turns = 0;
    static bool s_saveDue = false;
    static const char *s_copyTo = nullptr; // the places file still to be written from s_sc->io
    static UINT s_copyLen = 0;             // (0: none), see savePlace
    static int s_bHeld = 0;
    static int s_bPart = -1, s_bPage = 0; // the page before B was pressed (B held leaves from there)
    static int s_cFocus = 0, s_cTop8 = 0; // contents: the part in focus, the list's scroll (8.8 rows)
    static int s_pFocus = 0;              // the prompt's row
    static int s_pads = 0;
    static Place s_last = {};
    static char s_lastSlug[48] = "";
    static uint32_t s_seq = 0;            // the largest seq in the places file

    static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
    static inline void put(int x, C3 c)
    {
        if (x >= 0 && x < W)
            r8ui::R[x] = (uint8_t)c.r, r8ui::G[x] = (uint8_t)c.g, r8ui::B[x] = (uint8_t)c.b;
    }

    // ------------------------------------------------------------------ the font
    // The gap between words: 6 px, so a word stands apart from the 2 px between its letters (the
    // font's own space is 4, which ran the words together)
    static const int SPACE_W = R8R_SPACE + 2;
    static inline int adv(uint8_t c)
    {
        if (c == ' ')
            return SPACE_W;
        return (c >= R8R_FIRST && c < R8R_FIRST + R8R_COUNT) ? r8r_advance[c - R8R_FIRST] : 0;
    }

    static uint8_t glyphOf(uint32_t cp)
    {
        if (cp >= 32 && cp < 127)
            return (uint8_t)cp;
        if (cp == '\t' || cp == 0xA0)
            return ' ';
        for (int k = 0; k < 11; k++)
        {
            if (cp == r8r_latvian[k])
                return (uint8_t)(R8R_LV_CAPS + k);
            if (cp == r8r_latvian[k] + 1u)
                return (uint8_t)(R8R_LV_SMALL + k);
        }
        switch (cp)
        {
        case 0x2013: // en dash
        case 0x2014: // em dash
            return R8R_DASH;
        case 0x201C: case 0x201D: case 0x201E: case 0xAB: case 0xBB:
            return '"';
        case 0x2018: case 0x2019:
            return '\'';
        default:
            return '?';
        }
    }

    // One UTF-8 character at p (n bytes left): its code point, *len its bytes
    static uint32_t utf8At(const uint8_t *p, uint32_t n, int *len)
    {
        uint32_t cp = p[0];
        int more = cp >= 0xF0 ? 3 : (cp >= 0xE0 ? 2 : (cp >= 0xC0 ? 1 : 0));
        if (cp >= 0x80 && cp < 0xC0)
        {
            *len = 1;
            return '?';
        }
        cp &= 0x7F >> more;
        int k = 1;
        for (; k <= more && (uint32_t)k < n && (p[k] & 0xC0) == 0x80; k++)
            cp = (cp << 6) | (p[k] & 0x3F);
        *len = k;
        return cp;
    }

    // A line of the reading font into r8ui::R/G/B: s[0..n) at x, glyph row r
    static void fontRow(const uint8_t *s, int n, int x, int r, C3 c)
    {
        if (r < 0 || r >= R8R_ROWS)
            return; // the space between lines (LINE_H is taller than the glyphs)
        for (int i = 0; i < n; i++)
        {
            const uint8_t ch = s[i];
            if (ch < R8R_FIRST || ch >= R8R_FIRST + R8R_COUNT)
                continue;
            uint8_t bits = r8r_rows[ch - R8R_FIRST][r];
            for (int b = 0; bits; b++, bits >>= 1)
                if ((bits & 1) && x + b >= 0 && x + b < W)
                    r8ui::R[x + b] = (uint8_t)c.r, r8ui::G[x + b] = (uint8_t)c.g, r8ui::B[x + b] = (uint8_t)c.b;
            x += ch == ' ' ? SPACE_W : r8r_advance[ch - R8R_FIRST];
        }
    }

    // ------------------------------------------------------------------ memory
    static void freeAll()
    {
        Frens::f_free(s_sc);
        Frens::f_free(s_text);
        Frens::f_free(s_parts);
        Frens::f_free(s_plates);
        Frens::f_free(s_pool);
        Frens::f_free(s_pages);
        for (auto &sl : s_slot)
        {
            Frens::f_free(sl.px);
            sl.px = nullptr;
        }
        s_sc = nullptr;
        s_text = nullptr;
        s_parts = nullptr;
        s_plates = nullptr;
        s_pool = nullptr;
        s_pages = nullptr;
        s_copyLen = 0;
        s_phase = PH_IDLE;
    }

    static int poolAdd(const uint8_t *s, int n)
    {
        if (s_poolUsed + n + 1 > POOL)
            return 0; // offset 0 is the empty string
        memcpy(s_pool + s_poolUsed, s, n);
        s_pool[s_poolUsed + n] = 0;
        int off = s_poolUsed;
        s_poolUsed += n + 1;
        return off;
    }

    // ------------------------------------------------------------------ the places file
    // "slug part offset permille seq plate page", one line per book; '#' lines are comments
    // (no page in files from before it was kept)
    static bool parsePlace(char *line, char *slug, int cap, Place &p)
    {
        static char sl[64], plate[64]; // static: the menu's stack is small
        int part, per, page;
        unsigned long off, seq;
        plate[0] = 0;
        int n = sscanf(line, "%63s %d %lu %d %lu %63s %d", sl, &part, &off, &per, &seq, plate, &page);
        if (n < 5 || sl[0] == '#')
            return false;
        for (char *c = sl; *c; c++)
            if (*c == '/')
                *c = ' '; // a folder name with spaces (savePlace)
        snprintf(slug, cap, "%s", sl);
        p.valid = true;
        p.part = part;
        p.offset = (uint32_t)off;
        p.permille = clampi(per, 0, 1000);
        p.seq = (uint32_t)seq;
        p.page = n >= 7 ? page : -1;
        snprintf(p.plate, sizeof(p.plate), "%s", (n >= 6 && strcmp(plate, "-") != 0) ? plate : "");
        return true;
    }

    // Read the places file into buf (cap bytes); returns its length. books.txt, or its copy when
    // books.txt has no place in it (power cut while it was written). *from: the one read
    static int readPlaces(Scratch *sc, char *buf, int cap, const char **from)
    {
        s_copyLen = 0; // buf is about to change
        for (const char *path : {PLACES, PLACES_COPY})
        {
            UINT got = 0;
            if (f_open(&sc->fil, path, FA_READ) != FR_OK)
                continue;
            if (f_read(&sc->fil, buf, cap, &got) != FR_OK)
                got = 0;
            f_close(&sc->fil);
            buf[got] = 0;
            for (char *line = buf, *eol; *line; line = eol + 1)
            {
                eol = strchr(line, '\n');
                if (eol)
                    *eol = 0;
                static char slug[64];
                static Place p;
                const bool ok = parsePlace(line, slug, sizeof(slug), p);
                if (eol)
                    *eol = '\n';
                if (ok)
                {
                    *from = path;
                    return (int)got;
                }
                if (!eol)
                    break;
            }
        }
        *from = nullptr;
        return 0;
    }

    int forEachPlace(void (*fn)(const char *slug, const Place &p, void *ctx), void *ctx)
    {
        // a book opening has one: no memory needed, and its place is always found
        Scratch *sc = s_sc ? s_sc : (Scratch *)Frens::f_tryMalloc(sizeof(Scratch));
        if (!sc)
            return 0;
        const char *from;
        int n = readPlaces(sc, sc->io, IO_BYTES, &from);
        int count = 0;
        for (char *line = sc->io; n > 0 && *line;)
        {
            char *eol = strchr(line, '\n');
            char *next = eol ? eol + 1 : line + strlen(line);
            if (eol)
                *eol = 0;
            char slug[64];
            Place p = {};
            if (parsePlace(line, slug, sizeof(slug), p))
            {
                if (p.seq > s_seq)
                    s_seq = p.seq;
                fn(slug, p, ctx);
                count++;
            }
            line = next;
        }
        if (sc != s_sc)
            Frens::f_free(sc);
        return count;
    }

    static int permilleOf(int part, uint32_t off)
    {
        if (part >= s_nParts || !s_len)
            return 1000;
        uint64_t at = (uint64_t)s_parts[part].start + off;
        return clampi((int)(at * 1000 / s_len), 0, 999);
    }

    static Place placeNow()
    {
        Place p = {};
        p.valid = true;
        if (s_part >= s_nParts)
        {
            p.part = -1;
            p.offset = 0;
            p.permille = 1000;
            p.page = -1;
        }
        else
        {
            const Part &pt = s_parts[s_part];
            uint32_t off = pt.first >= 0 && s_page < pt.nPages ? s_pages[pt.first + s_page].off - pt.start : 0;
            p.part = s_part;
            p.offset = off;
            p.permille = permilleOf(s_part, off);
            p.page = s_page;
            if (pt.opener >= 0 && s_plates[pt.opener].state != PL_MISSING)
                snprintf(p.plate, sizeof(p.plate), "%s", s_pool + s_plates[pt.opener].name);
        }
        p.seq = s_seq + 1;
        return p;
    }

    // Write the places (len bytes in s_sc->io) to path
    static FRESULT writePlaces(const char *path, UINT len)
    {
        static const char HEAD[] = "# RIGA-8 LASITAVA: the place in each book (slug part offset permille seq plate page)\n";
        FRESULT r = f_open(&s_sc->fil, path, FA_WRITE | FA_CREATE_ALWAYS);
        if (r != FR_OK)
        {
            printf("Reader: cannot open %s to write: %d\n", path, r);
            return r;
        }
        UINT bw = 0;
        r = f_write(&s_sc->fil, HEAD, sizeof(HEAD) - 1, &bw);
        if (r == FR_OK && bw == sizeof(HEAD) - 1)
        {
            r = f_write(&s_sc->fil, s_sc->io, len, &bw);
            if (r == FR_OK && bw != len)
                r = FR_DENIED; // the card is full
        }
        else if (r == FR_OK)
            r = FR_DENIED;
        const FRESULT rc = f_close(&s_sc->fil);
        if (r == FR_OK)
            r = rc;
        if (r != FR_OK)
        {
            printf("Reader: cannot write %s: %d\n", path, r);
            f_unlink(path); // half a file must not be read in place of the whole one
        }
        return r;
    }

    // Write this book's place into the places file (the other books' lines kept). The file is
    // kept twice and the one that was not read is written first, so the power can go at any
    // moment: one of the two is whole. (No temporary name and f_rename: a cut inside it can leave
    // both names on one cluster chain; see saveNVRAM in main.cpp.) The second one is left for
    // saveCopy, so that a slow card does not hold the page for both at once.
    static void savePlace()
    {
        if (s_phase != PH_READY || !s_sc)
            return;
        s_saveDue = false;
        Place p = placeNow();
        s_seq = p.seq;
        s_last = p;
        snprintf(s_lastSlug, sizeof(s_lastSlug), "%s", s_slug);
        char *buf = s_sc->io;
        const char *from;
        int n = readPlaces(s_sc, buf, IO_BYTES - 160, &from);
        // the other books' lines, moved up in buf, then this book's
        char *out = buf;
        for (char *line = buf, *eol; n > 0 && *line; line = eol + 1)
        {
            eol = strchr(line, '\n');
            if (eol)
                *eol = 0;
            static char slug[64];
            static Place q;
            if (parsePlace(line, slug, sizeof(slug), q) && strcmp(slug, s_slug) != 0)
            {
                const size_t l = strlen(line);
                memmove(out, line, l);
                out[l] = '\n';
                out += l + 1;
            }
            if (!eol)
                break;
        }
        char *const at = out;
        out += snprintf(out, 160, "%s %d %lu %d %lu %s %d\n", s_slug, p.part, (unsigned long)p.offset, p.permille,
                        (unsigned long)p.seq, p.plate[0] ? p.plate : "-", p.page);
        for (size_t i = 0; s_slug[i]; i++)
            if (at[i] == ' ')
                at[i] = '/'; // the fields are parted by spaces
        f_mkdir(SAVE_DIR);
        const char *first = from == PLACES_COPY ? PLACES : PLACES_COPY;
        const FRESULT r = writePlaces(first, (UINT)(out - buf));
        if (r == FR_OK || r == FR_DENIED) // denied: no room for a second file, so over the old one
        {
            s_copyTo = first == PLACES ? PLACES_COPY : PLACES;
            s_copyLen = (UINT)(out - buf);
        }
        printf("Reader: %s at part %d, %d per mille\n", s_slug, p.part, p.permille);
    }

    static void saveCopy()
    {
        if (s_copyLen)
            writePlaces(s_copyTo, s_copyLen);
        s_copyLen = 0;
    }

    // ------------------------------------------------------------------ parsing
    static bool isKey(const uint8_t *s, int n)
    {
        int k = 0;
        while (k < n && ((s[k] >= 'a' && s[k] <= 'z') || s[k] == '_' || s[k] == '-'))
            k++;
        return k > 0 && k < n && s[k] == ':';
    }

    static void headerLine(const uint8_t *s, int n)
    {
        int k = 0;
        while (k < n && s[k] != ':')
            k++;
        if (k >= n)
            return;
        int v = k + 1;
        while (v < n && s[v] == ' ')
            v++;
        char *dst = nullptr;
        int cap = 0;
        if (k == 5 && !memcmp(s, "title", 5))
            dst = s_title, cap = sizeof(s_title);
        else if (k == 6 && !memcmp(s, "author", 6))
            dst = s_author, cap = sizeof(s_author);
        else if (k == 4 && !memcmp(s, "year", 4))
            dst = s_year, cap = sizeof(s_year);
        if (!dst)
            return;
        int len = n - v < cap - 1 ? n - v : cap - 1;
        while (len > 0 && (s[v + len] & 0xC0) == 0x80 && v + len < n)
            len--; // cut at a whole character
        memcpy(dst, s + v, len);
        dst[len] = 0;
    }

    static int addPlate(const uint8_t *name, int n)
    {
        for (int k = 0; k < s_nPlates; k++)
            if ((int)strlen(s_pool + s_plates[k].name) == n && !memcmp(s_pool + s_plates[k].name, name, n))
                return k;
        if (s_nPlates >= MAX_PLATES)
            return -1;
        s_plates[s_nPlates] = {(uint16_t)poolAdd(name, n), PL_MISSING};
        return s_nPlates++;
    }

    // book.txt (s_text[0..s_size)) into the reader's text, in place
    static void parse()
    {
        uint8_t *t = s_text;
        const uint32_t n = s_size;
        uint32_t i = 0, o = 0;
        // skip a byte order mark
        if (n >= 3 && t[0] == 0xEF && t[1] == 0xBB && t[2] == 0xBF)
            i = 3;
        bool header = false;
        {
            uint32_t e = i;
            while (e < n && t[e] != '\n')
                e++;
            header = isKey(t + i, (int)(e - i));
        }
        bool para = false;
        s_nParts = 0;
        s_nPlates = 0;
        s_poolUsed = 1;
        s_pool[0] = 0;
        auto closePara = [&]() {
            if (para)
            {
                t[o++] = '\n';
                para = false;
            }
        };
        auto newPart = [&](int num, int title) {
            if (s_nParts)
                s_parts[s_nParts - 1].end = o;
            if (s_nParts < MAX_PARTS)
                s_parts[s_nParts++] = {o, o, -1, (uint16_t)title, (uint16_t)num, -1, 0};
        };
        while (i < n)
        {
            uint32_t e = i;
            while (e < n && t[e] != '\n')
                e++;
            const uint32_t next = e < n ? e + 1 : n;
            uint32_t ls = i, le = e;
            while (le > ls && (t[le - 1] == '\r' || t[le - 1] == ' ' || t[le - 1] == '\t'))
                le--;
            while (ls < le && (t[ls] == ' ' || t[ls] == '\t'))
                ls++;
            if (header)
            {
                if (ls == le)
                    header = false;
                else
                    headerLine(t + ls, (int)(le - ls));
                i = next;
                continue;
            }
            if (ls == le)
            {
                closePara();
                i = next;
                continue;
            }
            if (le - ls >= 3 && t[ls] == '#' && t[ls + 1] == '#' && t[ls + 2] == ' ')
            {
                closePara();
                uint32_t p = ls + 3;
                while (p < le && t[p] == ' ')
                    p++;
                int num = 0;
                uint32_t q = p;
                while (q < le && t[q] >= '0' && t[q] <= '9' && num < 10000)
                    num = num * 10 + (t[q++] - '0');
                if (q > p && q < le && t[q] == '.')
                {
                    q++;
                    while (q < le && t[q] == ' ')
                        q++;
                    p = q;
                }
                else
                    num = 0;
                int title = poolAdd(t + p, (int)(le - p));
                newPart(num, title);
                i = next;
                continue;
            }
            if (le - ls > 7 && !memcmp(t + ls, "@plate ", 7))
            {
                closePara();
                uint32_t p = ls + 7;
                while (p < le && t[p] == ' ')
                    p++;
                int idx = p < le ? addPlate(t + p, (int)(le - p)) : -1; // the name is in the pool now
                if (idx >= 0)
                {
                    if (!s_nParts)
                        newPart(0, 0);
                    Part &pt = s_parts[s_nParts - 1];
                    if (pt.start == o && pt.opener < 0)
                        pt.opener = (int16_t)idx;
                    t[o++] = MARK;
                    t[o++] = (uint8_t)(0x20 + (idx >> 6));
                    t[o++] = (uint8_t)(0x20 + (idx & 63));
                    t[o++] = '\n';
                }
                i = next;
                continue;
            }
            // a line of a paragraph: joined to the last one by a space
            if (!s_nParts)
                newPart(0, 0);
            if (para)
                t[o++] = ' ';
            para = true;
            for (uint32_t j = ls; j < le;)
            {
                int len;
                uint32_t cp = utf8At(t + j, le - j, &len);
                j += len;
                uint8_t c;
                if (cp == 0x2026)
                {
                    t[o++] = '.';
                    t[o++] = '.';
                    c = '.';
                }
                else if (cp == '-' && o > 0 && t[o - 1] == ' ' && j < le && t[j] == ' ')
                    c = R8R_DASH; // " - " is a dash
                else
                    c = glyphOf(cp);
                if (c == ' ' && o > 0 && (t[o - 1] == ' ' || t[o - 1] == '\n'))
                    continue; // one space between words
                t[o++] = c;
            }
            i = next;
        }
        closePara();
        if (!s_nParts)
            newPart(0, 0);
        s_parts[s_nParts - 1].end = o;
        s_len = o;
        printf("Reader: %s, %d parts, %d plates, %lu letters\n", s_slug, s_nParts, s_nPlates, (unsigned long)o);
    }

    // Which plates are on the card: one listing of plates/ (a file of the right size counts)
    static void findPlates()
    {
        snprintf(s_sc->path, sizeof(s_sc->path), "%s/%s/plates", BOOKS, s_slug);
        if (f_opendir(&s_sc->dir, s_sc->path) != FR_OK)
            return;
        int found = 0;
        while (f_readdir(&s_sc->dir, &s_sc->fno) == FR_OK && s_sc->fno.fname[0])
        {
            const char *name = s_sc->fno.fname;
            const char *dot = strrchr(name, '.');
            if (!dot || strcasecmp(dot, ".555") != 0 || (s_sc->fno.fattrib & AM_DIR))
                continue;
            const int n = (int)(dot - name);
            uint8_t st = s_sc->fno.fsize == PLATE_BYTES ? PL_RAW : (s_sc->fno.fsize == PLATE_BYTES + 4 ? PL_HEADER : PL_MISSING);
            if (st == PL_MISSING)
                continue;
            for (int k = 0; k < s_nPlates; k++)
            {
                const char *pn = s_pool + s_plates[k].name;
                if ((int)strlen(pn) == n && strncasecmp(pn, name, n) == 0)
                {
                    s_plates[k].state = st;
                    found++;
                }
            }
        }
        f_closedir(&s_sc->dir);
        printf("Reader: %d of %d plates on the card\n", found, s_nPlates);
    }

    static inline bool plateShown(int idx) { return idx >= 0 && idx < s_nPlates && s_plates[idx].state != PL_MISSING; }
    static inline int markPlate(uint32_t at) { return ((s_text[at + 1] - 0x20) << 6) | (s_text[at + 2] - 0x20); }

    // ------------------------------------------------------------------ layout
    static uint32_t paraEnd(uint32_t pos, uint32_t end)
    {
        while (pos < end && s_text[pos] != '\n')
            pos++;
        return pos;
    }

    // The line that starts at pos (in the paragraph ending at pe), w px wide: returns its end
    // (without the space after it) and the next line's start in *next. wNext: the width of the
    // line after it (a one-word last line pulls the word before it down when both fit there).
    static uint32_t lineEnd(uint32_t pos, uint32_t pe, int w, int wNext, uint32_t *next)
    {
        const uint8_t *t = s_text;
        uint32_t p = pos, end = pos;
        int x = 0, words = 0;
        while (p < pe)
        {
            uint32_t q = p;
            int ww = 0;
            while (q < pe && t[q] != ' ')
                ww += adv(t[q++]);
            const int start = words ? x + SPACE_W : 0;
            if (start + ww - R8R_TRACK > w)
            {
                if (!words)
                {
                    // a word longer than the line: cut it
                    int xx = 0;
                    uint32_t r = p;
                    while (r < q && xx + adv(t[r]) - R8R_TRACK <= w)
                        xx += adv(t[r++]);
                    if (r == p)
                        r = p + 1;
                    *next = r;
                    return r;
                }
                break;
            }
            x = start + ww;
            end = q;
            words++;
            p = q;
            if (p < pe && t[p] == ' ')
                p++;
        }
        if (p >= pe)
        {
            *next = pe;
            return end;
        }
        *next = p;
        // the rest of the paragraph one word? Then the word before it goes down too.
        if (words >= 3 && pe - p <= 48)
        {
            uint32_t q = p;
            int rw = 0;
            while (q < pe && t[q] != ' ')
                rw += adv(t[q++]);
            if (q == pe)
            {
                uint32_t s = end;
                while (s > pos && t[s - 1] != ' ')
                    s--;
                int lw = 0;
                for (uint32_t k = s; k < end; k++)
                    lw += adv(t[k]);
                if (s > pos && lw + SPACE_W + rw - R8R_TRACK <= wNext)
                {
                    *next = s;
                    return s - 1;
                }
            }
        }
        return end;
    }

    static bool paraStart(int part, uint32_t pos) { return pos == s_parts[part].start || s_text[pos - 1] == '\n'; }

    // The indent of the line at pos: a paragraph's first line, except the part's first paragraph
    static int indentAt(int part, uint32_t pos)
    {
        if (!paraStart(part, pos))
            return 0;
        uint32_t q = s_parts[part].start;
        while (q < pos && s_text[q] == MARK)
            q += 4;
        return q == pos ? 0 : INDENT;
    }

    static int addPage(uint32_t off, uint8_t kind, uint8_t flags, int plate)
    {
        if (s_nPages >= MAX_PAGES)
            return -1;
        s_pages[s_nPages] = {off, (uint16_t)(plate < 0 ? 0 : plate), kind, flags};
        return s_nPages++;
    }

    // Lay out part pi into pages (appended to s_pages)
    static void paginate(int pi)
    {
        Part &pt = s_parts[pi];
        if (pt.first >= 0)
            return;
        static uint32_t starts[160]; // a paragraph's line starts (static: the menu's stack is small)
        const int first = s_nPages;
        uint32_t pos = pt.start;
        int lines = -1; // lines on the open text page, -1: none open
        if (plateShown(pt.opener) && pos < pt.end && s_text[pos] == MARK)
        {
            addPage(pos, PK_PLATE, PF_TITLE, pt.opener);
            pos += 4;
        }
        else
        {
            addPage(pos, PK_TEXT, PF_HEADING, -1);
            lines = HEADING_LINES;
        }
        // plates met while a text page still had room: they follow that page
        static int16_t pending[16];
        int nPending = 0;
        auto flushPlates = [&](uint32_t at) {
            for (int i = 0; i < nPending; i++)
                addPage(at, PK_PLATE, 0, pending[i]);
            nPending = 0;
        };
        auto openText = [&](uint32_t at) {
            flushPlates(at); // the plates waiting for the page before close it
            addPage(at, PK_TEXT, 0, -1);
            lines = 0;
        };
        while (pos < pt.end && s_nPages < MAX_PAGES)
        {
            if (s_text[pos] == MARK)
            {
                const int idx = markPlate(pos);
                if (plateShown(idx))
                {
                    if (lines >= 0 && lines < LINES && nPending < (int)(sizeof(pending) / sizeof(pending[0])))
                        pending[nPending++] = (int16_t)idx; // after the page now filling
                    else
                    {
                        flushPlates(pos);
                        addPage(pos, PK_PLATE, 0, idx);
                        lines = -1;
                    }
                }
                pos += 4;
                continue;
            }
            const uint32_t pe = paraEnd(pos, pt.end);
            // the paragraph's lines
            int n = 0;
            uint32_t p = pos;
            const int ind = indentAt(pi, pos);
            while (p < pe && n < (int)(sizeof(starts) / sizeof(starts[0])))
            {
                starts[n] = p;
                uint32_t nx;
                lineEnd(p, pe, TEXT_W - (n == 0 ? ind : 0), TEXT_W, &nx);
                n++;
                p = nx;
            }
            if (p < pe)
            {
                // a paragraph longer than the table: what is left is laid out as more of it
                // (no widow control there), the rest of the text goes on after it
                n--;
                pos = starts[n];
            }
            else
                pos = pe + 1;
            int k = 0;
            while (k < n)
            {
                if (lines < 0 || lines >= LINES)
                    openText(starts[k]);
                const int room = LINES - lines, rem = n - k;
                if (rem <= room)
                {
                    lines += rem;
                    break;
                }
                int take = room;
                if (k == 0 && room == 1 && lines > 0)
                    take = 0; // the first line alone at the foot
                else if (rem - take == 1 && take >= 2)
                    take--;   // the last line alone at the top of the next page
                k += take;
                lines = LINES; // full: the next line opens a page (after any waiting plates)
            }
        }
        flushPlates(pt.end);
        pt.first = first;
        pt.nPages = (uint16_t)(s_nPages - first);
    }

    static const Page *pageAt(int part, int page)
    {
        if (part < 0 || part >= s_nParts)
            return nullptr;
        paginate(part);
        const Part &pt = s_parts[part];
        if (page < 0 || page >= pt.nPages)
            return nullptr;
        return &s_pages[pt.first + page];
    }

    // The lines of a page
    static void layout(Layout &L, int part, int page)
    {
        L.part = part;
        L.page = page;
        L.n = 0;
        L.plate = -1;
        L.flags = 0;
        const Page *pg = pageAt(part, page);
        if (!pg)
        {
            L.kind = PK_END;
            return;
        }
        L.kind = pg->kind;
        L.flags = pg->flags;
        if (pg->kind == PK_PLATE)
        {
            L.plate = pg->plate;
            return;
        }
        const Part &pt = s_parts[part];
        const uint32_t end = page + 1 < pt.nPages ? s_pages[pt.first + page + 1].off : pt.end;
        uint32_t pos = pg->off;
        const int maxLines = LINES - ((pg->flags & PF_HEADING) ? HEADING_LINES : 0);
        while (pos < end && L.n < maxLines)
        {
            if (s_text[pos] == MARK)
            {
                pos += 4;
                continue;
            }
            if (s_text[pos] == '\n')
            {
                pos++;
                continue;
            }
            const int ind = indentAt(part, pos);
            const uint32_t pe = paraEnd(pos, pt.end);
            uint32_t nx;
            uint32_t e = lineEnd(pos, pe, TEXT_W - ind, TEXT_W, &nx);
            L.line[L.n++] = {pos, (uint16_t)(e - pos), (uint8_t)ind};
            pos = nx;
        }
    }

    // ------------------------------------------------------------------ navigation
    static bool nextOf(int part, int page, int &np, int &ng)
    {
        if (part >= s_nParts)
            return false;
        paginate(part);
        if (page + 1 < s_parts[part].nPages)
        {
            np = part, ng = page + 1;
            return true;
        }
        np = part + 1, ng = 0; // the next part, or the end
        return true;
    }

    static bool prevOf(int part, int page, int &np, int &ng)
    {
        if (page > 0)
        {
            np = part, ng = page - 1;
            return true;
        }
        if (part <= 0)
            return false;
        np = part - 1;
        paginate(np);
        ng = s_parts[np].nPages - 1;
        return true;
    }

    static void go(int part, int page, int dir)
    {
        if (dir)
        {
            s_old = s_lay;
            s_slide = dir * W;
        }
        s_part = part;
        s_page = page;
        layout(s_lay, part, page);
        if (++s_turns % TURN_EVERY == 0)
            s_saveDue = true;
    }

    // The page with the given offset in a part
    static int pageOfOffset(int part, uint32_t off)
    {
        paginate(part);
        const Part &pt = s_parts[part];
        int best = 0;
        for (int k = 0; k < pt.nPages; k++)
            if (s_pages[pt.first + k].off - pt.start <= off)
                best = k;
        return best;
    }

    static void findPlace(const char *slug, const Place &p, void *)
    {
        if (strcmp(slug, s_slug) != 0 || !p.valid)
            return;
        if (p.part >= 0 && p.part < s_nParts)
        {
            s_part = p.part;
            s_page = pageOfOffset(p.part, p.offset);
            const Part &pt = s_parts[p.part];
            if (p.page >= 0 && p.page < pt.nPages && s_pages[pt.first + p.page].off - pt.start == p.offset)
                s_page = p.page; // a picture before the text page with the same offset
        }
        // a book read to the end opens at its start
    }

    // ------------------------------------------------------------------ public
    bool active() { return s_phase != PH_IDLE; }
    const Place &lastPlace() { return s_last; }
    const char *lastSlug() { return s_lastSlug; }

    bool open(const char *slug, const char *title, bool contents)
    {
        if (s_phase != PH_IDLE)
            close();
        snprintf(s_slug, sizeof(s_slug), "%s", slug);
        snprintf(s_title, sizeof(s_title), "%s", title ? title : "");
        s_bPart = -1; // not the last book's page (B held as this one opens)
        s_bHeld = 0;
        s_author[0] = s_year[0] = 0;
        s_sc = (Scratch *)Frens::f_tryMalloc(sizeof(Scratch));
        if (!s_sc)
            return false;
        snprintf(s_sc->path, sizeof(s_sc->path), "%s/%s/book.txt", BOOKS, s_slug);
        if (f_stat(s_sc->path, &s_sc->fno) != FR_OK || s_sc->fno.fsize == 0 || s_sc->fno.fsize > MAX_BOOK)
        {
            printf("Reader: no %s (or too big)\n", s_sc->path);
            freeAll();
            return false;
        }
        s_size = (uint32_t)s_sc->fno.fsize;
        // f_malloc panics when it runs out: without PSRAM check first
        const size_t need = s_size + 8 + sizeof(Part) * MAX_PARTS + sizeof(PlateRef) * MAX_PLATES + POOL +
                            sizeof(Page) * MAX_PAGES + (size_t)SLOTS * PLATE_BYTES;
        if (!Frens::isPsramEnabled() && Frens::GetAvailableMemory() < need + 32 * 1024)
        {
            printf("Reader: %u bytes needed, not there\n", (unsigned)need);
            freeAll();
            return false;
        }
        s_text = (uint8_t *)Frens::f_tryMalloc(s_size + 8);
        s_parts = (Part *)Frens::f_tryMalloc(sizeof(Part) * MAX_PARTS);
        s_plates = (PlateRef *)Frens::f_tryMalloc(sizeof(PlateRef) * MAX_PLATES);
        s_pool = (char *)Frens::f_tryMalloc(POOL);
        s_pages = (Page *)Frens::f_tryMalloc(sizeof(Page) * MAX_PAGES);
        bool ok = s_text && s_parts && s_plates && s_pool && s_pages;
        for (auto &sl : s_slot)
        {
            sl.px = (uint16_t *)Frens::f_tryMalloc(PLATE_BYTES);
            sl.plate = -1;
            sl.rows = 0;
            ok = ok && sl.px;
        }
        if (!ok)
        {
            freeAll();
            return false;
        }
        s_loaded = 0;
        s_len = 0;
        s_nParts = s_nPlates = s_nPages = 0;
        s_part = s_page = 0;
        s_screen = RS_PAGE;
        s_wantContents = contents;
        s_slide = s_bump = 0;
        s_turns = 0;
        s_saveDue = false;
        s_bHeld = 0;
        s_lay.kind = PK_END;
        s_lay.n = 0;
        s_lay.part = -1;
        s_openedAt = s_now;
        s_phase = PH_LOAD;
        return true;
    }

    void close()
    {
        if (s_phase == PH_IDLE)
            return;
        if (s_phase == PH_READY)
        {
            savePlace();
            saveCopy();
        }
        freeAll();
    }

    // ------------------------------------------------------------------ work
    static int slotOf(int plate)
    {
        for (int k = 0; k < SLOTS; k++)
            if (s_slot[k].plate == plate)
                return k;
        return -1;
    }

    static int plateOfPage(int part, int page)
    {
        const Page *pg = pageAt(part, page);
        return pg && pg->kind == PK_PLATE ? pg->plate : -1;
    }

    // One slice of a plate: true when a file was read
    static bool plateSlice(int plate, const int *keep, int nKeep)
    {
        int k = slotOf(plate);
        if (k >= 0 && s_slot[k].rows >= PLATE_H)
            return false;
        if (k < 0)
        {
            for (int j = 0; j < SLOTS && k < 0; j++)
            {
                bool kept = false;
                for (int i = 0; i < nKeep; i++)
                    kept |= keep[i] >= 0 && keep[i] == s_slot[j].plate;
                if (!kept)
                    k = j;
            }
            if (k < 0)
                return false;
            s_slot[k].plate = plate;
            s_slot[k].rows = 0;
        }
        Slot &sl = s_slot[k];
        snprintf(s_sc->path, sizeof(s_sc->path), "%s/%s/plates/%s.555", BOOKS, s_slug, s_pool + s_plates[plate].name);
        const uint32_t base = s_plates[plate].state == PL_HEADER ? 4 : 0;
        const int rows = PLATE_H - sl.rows < PLATE_ROWS ? PLATE_H - sl.rows : PLATE_ROWS;
        UINT got = 0;
        bool ok = f_open(&s_sc->fil, s_sc->path, FA_READ) == FR_OK;
        if (ok)
        {
            ok = f_lseek(&s_sc->fil, base + (uint32_t)sl.rows * PLATE_W * 2) == FR_OK &&
                 f_read(&s_sc->fil, sl.px + sl.rows * PLATE_W, rows * PLATE_W * 2, &got) == FR_OK && got == (UINT)(rows * PLATE_W * 2);
            f_close(&s_sc->fil);
        }
        if (!ok)
        {
            // unreadable after all: black, and no more tries
            memset(sl.px + sl.rows * PLATE_W, 0, (PLATE_H - sl.rows) * PLATE_W * 2);
            sl.rows = PLATE_H;
        }
        else
            sl.rows += rows;
        if (sl.rows >= PLATE_H)
            sl.readyAt = s_now;
        return true;
    }

    bool work()
    {
        if (s_phase == PH_LOAD)
        {
            snprintf(s_sc->path, sizeof(s_sc->path), "%s/%s/book.txt", BOOKS, s_slug);
            UINT got = 0;
            const uint32_t want = s_size - s_loaded < LOAD_SLICE ? s_size - s_loaded : LOAD_SLICE;
            bool ok = f_open(&s_sc->fil, s_sc->path, FA_READ) == FR_OK;
            if (ok)
            {
                ok = f_lseek(&s_sc->fil, s_loaded) == FR_OK && f_read(&s_sc->fil, s_text + s_loaded, want, &got) == FR_OK && got == want;
                f_close(&s_sc->fil);
            }
            if (!ok)
            {
                printf("Reader: cannot read %s\n", s_sc->path);
                s_phase = PH_FAILED;
                return true;
            }
            s_loaded += got;
            if (s_loaded < s_size)
                return true;
            parse();
            findPlates();
            s_part = s_page = 0;
            forEachPlace(findPlace, nullptr);
            layout(s_lay, s_part, s_page);
            s_phase = PH_READY;
            s_hintsUntil = s_now + 240;
            if (s_wantContents)
            {
                s_screen = RS_CONTENTS;
                s_cFocus = s_part < s_nParts ? s_part : 0;
                s_cTop8 = clampi(s_cFocus - 4, 0, s_nParts) << 8;
            }
            return true;
        }
        if (s_phase != PH_READY)
            return false;
        if (s_saveDue && s_slide == 0)
        {
            savePlace();
            return true;
        }
        if (s_copyLen)
        {
            saveCopy();
            return true;
        }
        // the plates: this page's, then the next's and the last's
        int want[3] = {-1, -1, -1};
        want[0] = s_lay.kind == PK_PLATE ? s_lay.plate : -1;
        int np, ng;
        if (nextOf(s_part, s_page, np, ng))
            want[1] = plateOfPage(np, ng);
        if (prevOf(s_part, s_page, np, ng))
            want[2] = plateOfPage(np, ng);
        if (s_screen == RS_CONTENTS && s_cFocus < s_nParts && plateShown(s_parts[s_cFocus].opener))
            want[1] = s_parts[s_cFocus].opener; // the focused part's plate beside the list
        for (int k = 0; k < 3; k++)
            if (want[k] >= 0 && plateSlice(want[k], want, 3))
                return true;
        // the parts next to this one laid out ahead
        if (s_part + 1 < s_nParts && s_parts[s_part + 1].first < 0)
        {
            paginate(s_part + 1);
            return true;
        }
        if (s_part > 0 && s_parts[s_part - 1].first < 0)
        {
            paginate(s_part - 1);
            return true;
        }
        // then the rest of the book, a part at a time, for the whole book's page count
        for (int pi = 0; pi < s_nParts; pi++)
            if (s_parts[pi].first < 0)
            {
                paginate(pi);
                return true;
            }
        return false;
    }

    // ------------------------------------------------------------------ tick
    void tick(int frame)
    {
        s_now = frame;
        if (s_phase != PH_READY)
            return;
        if (s_slide)
        {
            int step = s_slide * 3 / 8;
            if (step == 0)
                step = s_slide > 0 ? 1 : -1;
            if (step > 0 && step < 3 && s_slide > 3)
                step = 3;
            if (step < 0 && step > -3 && s_slide < -3)
                step = -3;
            s_slide -= step;
        }
        s_bump = s_bump * 3 / 4;
        // the contents list follows its focus
        const int visible = CLIST_ROWS;
        int top = s_cTop8 >> 8;
        if (s_cFocus < top + 1)
            top = s_cFocus - 1;
        if (s_cFocus > top + visible - 2)
            top = s_cFocus - visible + 2;
        top = clampi(top, 0, s_nParts > visible ? s_nParts - visible : 0);
        int target = top << 8;
        if (s_cTop8 != target)
        {
            int d = (target - s_cTop8) / 4;
            if (!d)
                d = target > s_cTop8 ? 1 : -1;
            s_cTop8 += d;
        }
    }

    // ------------------------------------------------------------------ drawing
    static const C3 &ink() { return SILK; }

    static void plateRow(int y, int plate, int x0, int y0)
    {
        const int r = y - y0;
        if (r < 0 || r >= PLATE_H)
            return;
        const int k = slotOf(plate);
        if (k < 0 || s_slot[k].rows < PLATE_H)
        {
            // still loading: a dark frame
            if (r == 0 || r == PLATE_H - 1)
                for (int x = x0; x < x0 + PLATE_W; x++)
                    if (x >= 0 && x < W)
                        blendPx(x, CABLE, 120);
            return;
        }
        const int a = clampi((s_now - s_slot[k].readyAt) * 32, 0, 256);
        const uint16_t *src = s_slot[k].px + r * PLATE_W;
        for (int x = 0; x < PLATE_W; x++)
        {
            const int X = x0 + x;
            if (X < 0 || X >= W)
                continue;
            const uint16_t v = src[x];
            C3 c = {((v >> 10) & 31) << 3 | ((v >> 12) & 7), ((v >> 5) & 31) << 3 | ((v >> 7) & 7), (v & 31) << 3 | ((v >> 2) & 7)};
            if (a >= 256)
                r8ui::R[X] = (uint8_t)c.r, r8ui::G[X] = (uint8_t)c.g, r8ui::B[X] = (uint8_t)c.b;
            else
                blendPx(X, c, a);
        }
    }

    // A plate at half size (128 x 72, each pixel the mean of four), for the contents page
    static void plateHalfRow(int y, int plate, int x0, int y0)
    {
        const int r = y - y0;
        if (r < 0 || r >= PLATE_H / 2)
            return;
        const int k = slotOf(plate);
        if (k < 0 || s_slot[k].rows < PLATE_H)
            return;
        const int a = clampi((s_now - s_slot[k].readyAt) * 32, 0, 256);
        const uint16_t *s0 = s_slot[k].px + (2 * r) * PLATE_W, *s1 = s0 + PLATE_W;
        for (int x = 0; x < PLATE_W / 2; x++)
        {
            const int X = x0 + x;
            if (X < 0 || X >= W)
                continue;
            const uint16_t p[4] = {s0[2 * x], s0[2 * x + 1], s1[2 * x], s1[2 * x + 1]};
            int R = 0, G = 0, B = 0;
            for (uint16_t v : p)
                R += (v >> 10) & 31, G += (v >> 5) & 31, B += v & 31;
            const C3 c = {R * 2 + (R >> 3), G * 2 + (G >> 3), B * 2 + (B >> 3)}; // 4 x 5 bits to 8
            blendPx(X, c, a);
        }
    }

    // "1. LEDUS AIZIET" for part pi (the book's title when the part has none)
    static void partLabel(int pi, char *out, int cap)
    {
        if (pi < 0 || pi >= s_nParts)
        {
            snprintf(out, cap, "%s", r8lang::T(r8lang::RD_END));
            return;
        }
        const Part &pt = s_parts[pi];
        const char *t = s_pool + pt.title;
        if (!t[0])
            t = s_title;
        if (pt.num)
            snprintf(out, cap, "%u. %s", (unsigned)pt.num, t);
        else
            snprintf(out, cap, "%s", t);
    }

    // The part's title: 2x when it fits in maxW, else 1x; number in gold
    static void titleRow(int y, int pi, int x, int ty, int maxW, bool shadow)
    {
        if (pi < 0 || pi >= s_nParts)
            return;
        const Part &pt = s_parts[pi];
        const char *t = s_pool + pt.title;
        if (!t[0])
            t = s_title;
        char num[8] = "";
        if (pt.num)
            snprintf(num, sizeof(num), "%u.", (unsigned)pt.num);
        int scale = 2;
        int nw = num[0] ? textWidth(num, 2) + 12 : 0;
        if (nw + textWidth(t, 2) > maxW)
        {
            scale = 1;
            nw = num[0] ? textWidth(num, 1) + 6 : 0;
        }
        if (num[0])
            text(y, num, x, ty, GOLD, scale, shadow);
        text(y, t, x + nw, ty, SILK, scale, shadow);
    }

    static void pageBody(int y, const Layout &L, int dx)
    {
        if (L.kind == PK_PLATE)
        {
            plateRow(y, L.plate, PLATE_X + dx, PLATE_Y);
            if (L.flags & PF_TITLE)
                titleRow(y, L.part, PLATE_X + dx + 10, PLATE_Y + 14, PLATE_W - 20, true);
            return;
        }
        if (L.kind == PK_END)
        {
            textCentred(y, r8lang::T(r8lang::RD_END), W / 2 + dx, 92, SILK, 2);
            textCentred(y, s_title, W / 2 + dx, 124, DIM);
            if (s_author[0])
                textCentred(y, s_author, W / 2 + dx, 138, DIM);
            if (y == 112)
                for (int x = W / 2 - 40; x <= W / 2 + 40; x++)
                    if (x + dx >= 0 && x + dx < W)
                        r8ui::R[x + dx] = (uint8_t)lightLine(x, W / 2 - 40, W / 2 + 40).r,
                        r8ui::G[x + dx] = (uint8_t)lightLine(x, W / 2 - 40, W / 2 + 40).g,
                        r8ui::B[x + dx] = (uint8_t)lightLine(x, W / 2 - 40, W / 2 + 40).b;
            return;
        }
        int top = TEXT_Y;
        if (L.flags & PF_HEADING)
        {
            titleRow(y, L.part, TEXT_X + dx, TEXT_Y + 6, TEXT_W, false);
            if (y == TEXT_Y + 26)
                for (int x = TEXT_X; x < TEXT_X + 24; x++)
                    if (x + dx >= 0 && x + dx < W)
                        r8ui::R[x + dx] = (uint8_t)GOLD.r, r8ui::G[x + dx] = (uint8_t)GOLD.g, r8ui::B[x + dx] = (uint8_t)GOLD.b;
            top += HEADING_LINES * LINE_H;
        }
        const int li = (y - top) / LINE_H, r = (y - top) % LINE_H;
        if (y < top || li >= L.n)
            return;
        const Line &ln = L.line[li];
        fontRow(s_text + ln.off, ln.len, TEXT_X + ln.x + dx, r, ink());
    }

    // The page number in its part, and the light line of the whole book
    static void footer(int y)
    {
        if (y < FOOT_Y - 3 || y > FOOT_Y + 10)
            return;
        char pg[24] = "";
        int per = 1000;
        if (s_part < s_nParts)
        {
            // the page in the whole book once every part is laid out, else how far in it is
            const Page *p = pageAt(s_part, s_page);
            per = p ? permilleOf(s_part, p->off - s_parts[s_part].start) : 0;
            int before = 0, total = 0;
            bool all = true;
            for (int pi = 0; pi < s_nParts && all; pi++)
            {
                if (s_parts[pi].first < 0)
                    all = false;
                total += s_parts[pi].nPages;
                if (pi < s_part)
                    before += s_parts[pi].nPages;
            }
            if (all)
                snprintf(pg, sizeof(pg), "%d / %d", before + s_page + 1, total);
            else
                snprintf(pg, sizeof(pg), "%d %%", per / 10);
        }
        const int pw = textWidth(pg);
        text(y, pg, TEXT_X + TEXT_W - pw, FOOT_Y, DIM);
        const int x0 = TEXT_X, x1 = TEXT_X + TEXT_W - pw - 10;
        if (y == FOOT_Y + 3)
        {
            const int xf = x0 + (x1 - x0) * per / 1000;
            for (int x = x0; x <= x1; x++)
                put(x, x <= xf ? lightLine(x, x0, x1) : mix(CABLE, BLACK, 90));
        }
    }

    static void header(int y)
    {
        if (y < 2 || y > 13)
            return;
        char lab[96];
        partLabel(s_lay.part, lab, sizeof(lab));
        const int lw = textWidth(lab);
        const int bw = textWidth(s_title);
        const C3 c = mix(DIM, BLACK, 60);
        if (bw + lw + 24 <= TEXT_W)
            text(y, s_title, TEXT_X, 5, c);
        text(y, lab, TEXT_X + TEXT_W - lw, 5, c);
    }

    static void pageRow(int y)
    {
        if (s_slide)
        {
            const int oldX = s_slide > 0 ? s_slide - W : s_slide + W;
            pageBody(y, s_old, oldX);
        }
        pageBody(y, s_lay, s_slide + s_bump);
        header(y);
        using namespace r8lang;
        if (s_now < s_hintsUntil)
        {
            Hint h[3] = {{'A', T(s_lay.kind == PK_END ? HM_SEC_HOME : RD_NEXT)}, {'B', T(HINT_BACK)}, {'I', T(RD_PILL_CONTENTS)}};
            hintBar(y, h, 3, -1);
        }
        else
            footer(y);
    }

    static void contentsRow(int y)
    {
        // the focused part's opening plate, at half size, top right
        if (s_cFocus < s_nParts && plateShown(s_parts[s_cFocus].opener))
            plateHalfRow(y, s_parts[s_cFocus].opener, CPLATE_X, CPLATE_Y);
        text(y, r8lang::T(r8lang::RD_CONTENTS), 16, 10, GOLD);
        if (y == 13)
        {
            const int w = textWidth(r8lang::T(r8lang::RD_CONTENTS));
            for (int x = 16 + w + 4; x <= 16 + w + 18; x++)
                put(x, GOLD);
        }
        if (textWidth(s_title, 2) <= CPLATE_X - 24)
            text(y, s_title, 16, 28, SILK, 2, true);
        else
            text(y, s_title, 16, 32, SILK, 1, true); // a long title: not under the plate
        char by[96];
        snprintf(by, sizeof(by), "%s%s%s", s_author, s_author[0] && s_year[0] ? ", " : "", s_year);
        text(y, by, 16, 50, mix(SILK, BLACK, 51), 1, true);
        // the parts
        const int LY = CLIST_Y, LP = 16, visible = CLIST_ROWS;
        if (y >= LY - 4 && y < LY + visible * LP)
        {
            const int top8 = s_cTop8;
            for (int k = (top8 >> 8) - 1; k <= (top8 >> 8) + visible; k++)
            {
                if (k < 0 || k >= s_nParts)
                    continue;
                const int ry = LY + ((k * 256 - top8) * LP >> 8);
                if (y < ry - 4 || y > ry + 11 || ry < LY - 8 || ry > LY + (visible - 1) * LP + 4)
                    continue;
                const bool f = k == s_cFocus;
                if (f)
                    lightBar(y, 14, ry - 4, W - 14, ry + 10); // the longest part titles pass W - 60
                char lab[96];
                partLabel(k, lab, sizeof(lab));
                // a mark at the part being read
                if (k == s_part && y >= ry + 1 && y <= ry + 5)
                    for (int x = 18; x < 18 + (y - ry - 1 < 3 ? y - ry : ry + 7 - y); x++)
                        put(x, f ? BLACK : GOLD);
                text(y, lab, 28, ry, f ? BLACK : SILK, 1, !f);
            }
        }
        using namespace r8lang;
        Hint h[3] = {{'A', T(RD_READ)}, {'B', T(HINT_BACK)}, {'S', T(RD_PILL_CLOSE)}};
        hintBar(y, h, 3, -1);
    }

    static void loadingRow(int y)
    {
        textCentred(y, s_title, W / 2, 104, SILK, 2);
        if (s_phase == PH_FAILED)
        {
            textCentred(y, r8lang::T(r8lang::RD_CANNOT_OPEN), W / 2, 130, DIM);
            Hint h[1] = {{'B', r8lang::T(r8lang::HINT_BACK)}};
            hintBar(y, h, 1, -1);
        }
        else if (s_now - s_openedAt > 20)
            textCentred(y, r8lang::T(r8lang::RD_OPENING), W / 2, 130, DIM);
    }

    // A plate's look for still(): not loaded, fading in (by frame), or shown
    static uint32_t plateLook(int plate)
    {
        if (plate < 0)
            return 0;
        const int k = slotOf(plate);
        if (k < 0 || s_slot[k].rows < PLATE_H)
            return 1;
        const int age = s_now - s_slot[k].readyAt;
        return age < 8 ? 2 + age : 10;
    }

    // True when this frame would look exactly like the last one: the caller may then leave the
    // framebuffer as it is (riga8-games #22: drawing a text page every frame made the CPU's
    // current ripple at the text lines' rate, an audible whine on R0; a still page now costs
    // nothing). Called once a frame, before the rows.
    bool still()
    {
        static uint32_t last = 0;
        uint32_t h = 2166136261u;
        auto mixIn = [&h](uint32_t v) { h = (h ^ v) * 16777619u; };
        mixIn(s_phase);
        mixIn(s_screen);
        mixIn((uint32_t)s_part);
        mixIn((uint32_t)s_page);
        mixIn((uint32_t)s_slide);
        mixIn((uint32_t)s_bump);
        mixIn(s_now < s_hintsUntil);
        mixIn((uint32_t)s_cFocus);
        mixIn((uint32_t)s_cTop8);
        mixIn((uint32_t)s_pFocus);
        mixIn(r8lang::current);
        mixIn(s_phase != PH_READY ? (uint32_t)(s_now - s_openedAt > 20) : 0);
        mixIn(plateLook(s_lay.kind == PK_PLATE ? s_lay.plate : -1));
        mixIn(plateLook(s_old.kind == PK_PLATE ? s_old.plate : -1));
        if (s_screen == RS_CONTENTS && s_cFocus < s_nParts)
            mixIn(plateLook(s_parts[s_cFocus].opener));
        // the foot's page count changes as the background layout finishes
        uint32_t total = 0;
        for (int pi = 0; pi < s_nParts; pi++)
            total = total * 31 + (s_parts[pi].first < 0 ? 0xFFFFu : s_parts[pi].nPages);
        mixIn(total);
        const bool same = h == last;
        last = h;
        return same;
    }

    void row(int y)
    {
        if (s_phase == PH_IDLE)
            return;
        fill(y, 0, W - 1, BLACK);
        if (s_phase != PH_READY)
        {
            loadingRow(y);
            return;
        }
        if (s_screen == RS_CONTENTS)
        {
            contentsRow(y);
            return;
        }
        pageRow(y);
        if (s_screen == RS_PROMPT)
        {
            r8ui::scaleRow(PAUSE_DIM);
            using namespace r8lang;
            static Row rows[3];
            rows[0] = {T(RD_CONTINUE_READING), nullptr, false, false};
            rows[1] = {T(RD_CONTENTS), nullptr, false, false};
            rows[2] = {T(RD_CLOSE), nullptr, false, false};
            Menu m = {};
            m.x0 = 70;
            m.x1 = 250;
            m.title = T(HM_SEC_READING);
            m.subtitle = s_title;
            m.rows = rows;
            m.nRows = 3;
            m.focus = s_pFocus;
            m.padsMask = -1;
            m.lang = r8lang::current;
            m.hints[0] = {'A', T(HINT_CHOOSE)};
            m.hints[1] = {'B', T(PAUSE_CONTINUE_T)};
            m.nHints = 2;
            m.y0 = (H - menuHeight(m)) / 2 - 8;
            menuRow(y, m);
        }
    }

    // ------------------------------------------------------------------ input
    static void turnNext()
    {
        int np, ng;
        if (s_part < s_nParts && nextOf(s_part, s_page, np, ng))
            go(np, ng, 1);
        else
            s_bump = -8;
    }

    static void turnPrev()
    {
        int np, ng;
        if (s_part >= s_nParts)
        {
            // from the end: the last page of the last part
            const int lp = s_nParts - 1;
            paginate(lp);
            go(lp, s_parts[lp].nPages - 1, -1);
            return;
        }
        if (prevOf(s_part, s_page, np, ng))
            go(np, ng, -1);
        else
            s_bump = 8;
    }

    Result input(uint32_t pushed, uint32_t held, int padsMask)
    {
        s_pads = padsMask;
        if (s_phase == PH_IDLE)
            return RES_CLOSE;
        if (s_phase != PH_READY)
            return (s_phase == PH_FAILED && (pushed & (BTN_B | BTN_A))) ? RES_CLOSE : RES_NONE;
        // B held for a second: home (from the page B first turned back from)
        if (pushed & BTN_B)
            s_bPart = -1; // a new press: the page branch below notes the page, if it is one
        if (held & BTN_B)
        {
            if (++s_bHeld == 60)
            {
                if (s_bPart >= 0 && s_screen == RS_PAGE)
                {
                    s_part = s_bPart;
                    s_page = s_bPage;
                    layout(s_lay, s_part, s_page);
                }
                return RES_HOME;
            }
        }
        else
            s_bHeld = 0;
        if (s_screen == RS_CONTENTS)
        {
            if (pushed & BTN_UP) // the list wraps both ways
                s_cFocus = s_cFocus > 0 ? s_cFocus - 1 : (s_nParts > 0 ? s_nParts - 1 : 0);
            else if (pushed & BTN_DOWN)
                s_cFocus = s_cFocus < s_nParts - 1 ? s_cFocus + 1 : 0;
            else if (pushed & (BTN_A | BTN_RIGHT))
            {
                s_screen = RS_PAGE;
                s_bPart = -1;
                go(s_cFocus, 0, 0);
                s_hintsUntil = s_now + 180;
            }
            else if (pushed & (BTN_B | BTN_SELECT | BTN_LEFT))
                s_screen = RS_PAGE;
            else if (pushed & BTN_START)
                return RES_CLOSE;
            return RES_NONE;
        }
        if (s_screen == RS_PROMPT)
        {
            if (pushed & BTN_UP)
                s_pFocus = s_pFocus > 0 ? s_pFocus - 1 : 2;
            else if (pushed & BTN_DOWN)
                s_pFocus = s_pFocus < 2 ? s_pFocus + 1 : 0;
            else if (pushed & (BTN_B | BTN_START))
                s_screen = RS_PAGE;
            else if (pushed & BTN_A)
            {
                if (s_pFocus == 0)
                    s_screen = RS_PAGE;
                else if (s_pFocus == 1)
                {
                    s_screen = RS_CONTENTS;
                    s_cFocus = s_part < s_nParts ? s_part : 0;
                }
                else
                    return RES_CLOSE;
            }
            return RES_NONE;
        }
        // the page
        if (pushed & (BTN_A | BTN_RIGHT))
        {
            if (s_lay.kind == PK_END && (pushed & BTN_A))
                return RES_CLOSE;
            s_bPart = -1;
            turnNext();
        }
        else if (pushed & (BTN_B | BTN_LEFT))
        {
            if (pushed & BTN_B)
                s_bPart = s_part, s_bPage = s_page;
            turnPrev();
        }
        else if (pushed & BTN_SELECT)
        {
            s_screen = RS_CONTENTS;
            s_cFocus = s_part < s_nParts ? s_part : s_nParts - 1;
        }
        else if (pushed & BTN_START)
        {
            s_screen = RS_PROMPT;
            s_pFocus = 0;
        }
        return RES_NONE;
    }

    int ledProgress()
    {
        if (s_phase != PH_READY)
            return -1;
        if (s_part >= s_nParts)
            return 2048;
        const Page *p = pageAt(s_part, s_page);
        int per = p ? permilleOf(s_part, p->off - s_parts[s_part].start) : 0;
        return per * 2048 / 1000;
    }

    const char *debugState()
    {
        static char s[160];
        static const char *K[] = {"text", "plate", "end"};
        static const char *S[] = {"page", "contents", "prompt"};
        if (s_phase != PH_READY)
        {
            snprintf(s, sizeof(s), "reader %s", s_phase == PH_LOAD ? "loading" : "failed");
            return s;
        }
        snprintf(s, sizeof(s), "reader %s part=%d page=%d/%d %s lines=%d", S[s_screen], s_part, s_page,
                 s_part < s_nParts ? (int)s_parts[s_part].nPages : 0, K[s_lay.kind], s_lay.n);
        return s;
    }
}
#endif
