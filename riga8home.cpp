// RĪGA-8 home screen, see riga8home.h and docs/UI_V2.md section 1.
//
// Screens, all 320 x 240, composed a scanline at a time:
//   HOME  the hero banner of the focused thing (stream.py S1 with the focus on the hero, S2
//         with it in a row), the top bar with the section map and LV | EN, the rows, the hint
//         bar. Focus levels: LV | EN, the hero's buttons, the rows.
//   PAGE  a game's page (S3): its hero large, the text in the current language, SPĒLĒT and
//         PULTS, and LĪDZĪGAS (the same shelf) under them.
//   PAD   SĀC ŠEIT: the controller drawn and labelled; every press lights its button.
//   LANG  the first power-on's language choice, in both languages.
//
// Memory (all f_malloc, PSRAM on the console): the catalog (about 230 bytes a game), the row
// items, HERO_SLOTS heroes of 256 x 144 (73 KB each), THUMB_SLOTS card pictures (box art at
// 80 x 108), FOCUS_SLOTS more at 96 x 129 for the card in focus, a stage for fallback pictures,
// and the file scratch.
//
// File work (work(), one slice a call, nearest first):
//   1. the folder listing, crc.idx and the recently played list;
//   2. the focused thing: its CRC, its text, its hero (in the rows after its row's cards);
//   3. the cards of the open row and of the rows next to it: CRC, text, picture;
//   4. the rest of the catalog's CRCs and texts (the rows are rebuilt when they are complete);
//   5. pictures for the other rows, then crc.idx when new CRCs were found.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <initializer_list>
#include "ff.h"
#include "FrensHelpers.h"
#include "crc32.h"
#include "recentgames.h"
#include "riga8ui.h"
#include "riga8cards.h"
#include "riga8lang.h"
#include "riga8home.h"
#include "riga8reader.h"

#if RIGA8_BRANDING && HSTX
#include "riga8_home_assets.h"

namespace r8home
{
    using r8ui::C3;
    using r8ui::W;
    using r8ui::H;
    using r8ui::mix;
    using r8ui::blendPx;
    using namespace r8card; // colours and the shared pieces (hint bar, caps, pad icons)

    // ------------------------------------------------------------------ sizes and places
    static const int MAX_GAMES = 400;
    static const int NAME_POOL = 24 * 1024;     // file names (and full paths of extra games)
    static const int POOL_SPARE = 4 * 1024;     // of it for the channels, recent games, songs and books
    static const int MAX_ITEMS = 4 * MAX_GAMES + 64;
    static const int HERO_W = 256, HERO_H = 144;
    // One row of big cards is open at a time; the others are their labels. Every card is a box:
    // its art (160 x 216) at 1/2, big enough to read the title from the sofa, and at 3/5 for the
    // card in focus (the art's last row left out: 215 = 43 x 5). Things without box art get a
    // cover drawn like one (drawCover).
    static const int BOX_SRC_W = 160, BOX_SRC_H = 216;
    static const int GAME_TW = 80, GAME_TH = 108;
    static const int FOCUS_TW = 96, FOCUS_TH = 129;
    static const int BOX_ROWS = 30; // rows of the art a slice, whole pixels at 1/2 and at 3/5
    static const int BOX_W = GAME_TW + 2, BOX_H = GAME_TH + 2;      // a card: the picture in a 1 px frame
    static const int FBOX_W = FOCUS_TW + 2, FBOX_H = FOCUS_TH + 2;  // the one in focus
    static const int CARD_GAP = 6, CARD_PITCH = BOX_W + CARD_GAP;
    static const int CARD_DY = 14;                                  // from a row's label to its cards
    static const int GUIDE_W = 56, GUIDE_H = 32; // a channel's hero in PROGRAMMA
    static const int ROW_X0 = 14;
    static const int HERO_SLOTS = 6;
    static const int THUMB_SLOTS = 48; // every row's first cards, and the open row's
    static const int FOCUS_SLOTS = 5;
    // R1 boards carry 2 MB of PSRAM (APS1604M) instead of 8: the reader opens on top of the
    // home, so there the caches are smaller (begin(): 4 heroes, 14 card pictures - the open row and
    // the ones above and below - and 3 focused ones, about 820 KB less). They stay at their full
    // size with 4 MB or more.
    static int s_heroSlots = HERO_SLOTS;
    static const int STAGE_PX = 160 * 216;         // box art or a preview frame
    static const int SLICE_ROWS = 16;              // hero rows read per slice (8 KB)
    static const int CRC_SLICE = 8 * 1024;
    static const int TXT_MAX = 6 * 1024;
    static_assert(BOX_ROWS * BOX_SRC_W * 2 >= CRC_SLICE, "Scratch::io");
    static const int IDX_MAX = 64 * 1024;
    static const int PAGE_COLS = 22, PAGE_LINES = 96;
    static const int MAX_ROWS = 20;
    static const int MAX_MUSIC = 48;
    static const int MAX_BOOKS = 48;
    static const int BOOK_HEAD = TXT_MAX;             // bytes of book.txt read for its card

    // stream.py positions
    // The hero is two lines (name, description) at y 25..60; S1 adds its buttons at 63..77.
    // Then the open row: its label, its cards, and under them the next row's label.
    static const int S1_ROW_Y = 83;    // the first row's label with the focus on the hero
    static const int S2_ROW_Y = 65;    // the open row's label
    static const int LABEL_PITCH = 14; // the labels of the rows under it
    static const int HINT_Y = 222;

    static const char *META = "/metadata/nes";
    static const char *IDX_PATH = "/metadata/nes/crc.idx";
    // The games folders, all listed: "/" is the card's root, where the release zip puts the games.
    // It comes first: a big collection of a buyer's own must not leave ours out (MAX_GAMES).
    static const char *const ROM_DIRS[] = {"/", "/roms/NES", "/NES", "/roms"};
    static const int N_ROM_DIRS = (int)(sizeof(ROM_DIRS) / sizeof(ROM_DIRS[0]));
    // A games folder as a path prefix: the root is "" (paths are "/<file>").
    static const char *romDirOf(int ix) { return strcmp(ROM_DIRS[ix], "/") == 0 ? "" : ROM_DIRS[ix]; }
    // Which games folder holds path (slash: its last '/'), -1: none.
    static int romDirIndex(const char *path, const char *slash)
    {
        const size_t dl = (size_t)(slash - path);
        for (int d = 0; d < N_ROM_DIRS; d++)
        {
            const char *r = romDirOf(d);
            if (strlen(r) == dl && strncasecmp(path, r, dl) == 0)
                return d;
        }
        return -1;
    }
    static const char *MUSIC_DIR = "/music";
    static const char *BOOKS_DIR = "/books";
    static const char *TV_DIR = "/tv";
    static const int TV_IDLE_FRAMES = 60 * 180;      // idle on the home: a TV channel takes over
    static const int READER_IDLE_FRAMES = 60 * 900;  // reading: the screensaver after 15 minutes

    // ------------------------------------------------------------------ the catalog
    enum Has : uint8_t
    {
        HAS_TXT = 1,
        HAS_HERO = 2,
        HAS_R8M = 4,
        HAS_ART = 8,
        HAS_LEDS = 16, // leds holds the game's light palette (<leds>)
    };
    enum State : uint8_t
    {
        ST_NEW,       // nothing known but the file
        ST_CRC,       // CRC known
        ST_META,      // text read (or there is none)
        ST_FAILED,    // unreadable: no metadata
    };
    enum Mode : uint8_t
    {
        MD_SOLO = 1,
        MD_COOP = 2,
        MD_VERSUS = 4,
        MD_TURNS = 8,
        MD_CPU = 16,
    };
    static const int N_SHELVES = 9;
    static const char *const SHELF_KEYS[N_SHELVES] = {"action", "shooter", "racing", "platform", "puzzle",
                                                      "table", "story", "party", "music-quiz"};
    static const r8lang::Id SHELF_LABELS[N_SHELVES] = {r8lang::HM_SH_ACTION, r8lang::HM_SH_SHOOTER, r8lang::HM_SH_RACING,
                                                       r8lang::HM_SH_PLATFORM, r8lang::HM_SH_PUZZLE, r8lang::HM_SH_TABLE,
                                                       r8lang::HM_SH_STORY, r8lang::HM_SH_PARTY, r8lang::HM_SH_MUSIC_QUIZ};
    // The home shows a shelf's row only when it has SHELF_ROW_MIN games, and at most
    // SHELF_ROWS_MAX of them (the biggest; VISAS SPĒLES and DIVIEM already hold every game)
    static const int SHELF_ROW_MIN = 4, SHELF_ROWS_MAX = 3;

    struct Game
    {
        uint32_t crc, size, stamp, date;
        uint16_t file;     // offset of the file name (main folder) or full path (extra) in the pool
        uint8_t state, has, modes, pmax;
        int8_t shelf;
        bool extra;        // not in the games folder (a recently played game from elsewhere, a TV channel)
        bool tv;           // a TV channel (/tv): only in the TV row
        bool tool;         // `shelf: tools` (an app, not a game: SKAŅU DARBNĪCA): only in RĪKI
        bool fromIdx;
        uint8_t dirIx;     // main games: which of ROM_DIRS it is in
        int8_t tvIx;       // a TV channel: its s_tvText entry, -1 none
        uint8_t featured;  // `<featured>N</featured>`: its place in IETEICAM, 1 first; 0 not there
        bool boxNone;      // no box art: the card is drawn, with its title
        uint8_t boxW, boxH; // the box art's size (its first 216 rows), once read
        char title[52];    // UTF-8, as the card shows it
        char tag[2][72];   // tagline: [LV] tagline_lv, [EN] tagline (each falls back to the other)
        char sortKey[24];  // the title folded to ASCII capitals
        uint8_t leds[9];   // HAS_LEDS: the lights' RGB, the line's left end, its right end, the backlight
    };

    enum ItemKind : uint8_t
    {
        IT_GAME,
        IT_START_HERE,
        IT_SETTINGS,
        IT_BROWSE,
        IT_MUSIC,
        IT_BOOK,
        IT_CREDITS, // TITRI (KONSOLE row): the credits roll, with the backers' names
    };
    struct Item
    {
        uint8_t kind;
        uint16_t ref; // game or song index
    };
    enum RowKind : uint8_t
    {
        RK_CONTINUE,
        RK_PICKS, // IETEICAM: the featured games (`<featured>`), by rank
        RK_TWO,
        RK_SHELF0,
        RK_ALL = RK_SHELF0 + N_SHELVES,
        RK_BOOKS, // LASĪTAVA (/books)
        RK_TV,    // TV channels (/tv)
        RK_TOOLS, // RĪKI: apps, `shelf: tools`
        RK_MUSIC,
        RK_CONSOLE,
        RK_COUNT
    };
    struct RowDef
    {
        uint8_t kind;
        uint16_t first, count;
    };
    // A card's size: g is how much it is focused (0..256)
    static void cardSize(int g, int &w, int &h)
    {
        w = BOX_W + ((FBOX_W - BOX_W) * g >> 8), h = BOX_H + ((FBOX_H - BOX_H) * g >> 8);
    }

    // Persistent across begin / end (a game was played): where the focus was.
    struct Nav
    {
        bool valid;
        uint8_t level;      // LV_LANG, LV_HERO, LV_ROWS
        uint8_t rowKind;
        uint8_t heroBtn;    // 0 SPĒLĒT, 1 VAIRĀK
        int16_t pos[RK_COUNT];
        uint32_t key[RK_COUNT]; // the item in focus in each row (itemKey), to find it after a rebuild
        uint32_t lastGame;      // the last game played when TURPINĀT was built (hashOf its path)
    };
    enum Level : uint8_t
    {
        LV_LANG,
        LV_HERO,
        LV_ROWS
    };
    enum Screen : uint8_t
    {
        SCR_LANG,
        SCR_HOME,
        SCR_PAGE,
        SCR_PAD,
        SCR_READER, // LASĪTAVA: riga8reader.cpp draws and reads the pad
        SCR_GUIDE   // TV: PROGRAMMA, what is on each channel
    };

    struct HeroSlot
    {
        int32_t key;    // itemKey of what is in it, -1 free
        bool ready;
        int lastUse;
        uint16_t *px;   // HERO_W x HERO_H
    };
    enum HeroSrc : uint8_t
    {
        SRC_HERO,
        SRC_R8M,
        SRC_ART,
        SRC_GEN,
        SRC_BOOK   // a book's picture: the plate of the part being read, cover.555, the first plate
    };
    struct HeroJob
    {
        int32_t key; // -1 idle
        int slot;
        uint8_t src;
        int row, w, h, top;
        bool thumbOnly; // reading a hero just to make PROGRAMMA's small picture
    };
    struct CrcJob
    {
        int game; // -1 idle
        uint32_t pos, crc;
    };
    struct Scratch
    {
        FIL fil;
        DIR dir;
        FILINFO fno;
        char path[FF_MAX_LFN + 64];
        char txt[TXT_MAX + 1];
        char val[TXT_MAX / 2];
        uint8_t enc[TXT_MAX / 2];
        uint8_t wrap[PAGE_LINES * (PAGE_COLS + 1)];
        uint8_t io[BOX_ROWS * BOX_SRC_W * 2]; // CRC_SLICE fits too
    };
    // A TV channel's ticker and programme (metadata `ticker`, `programme`, each with an `_lv`
    // twin): items separated by '|'. The hero's ticker band and PROGRAMMA show them.
    static const int MAX_TV = 12;
    struct TvText
    {
        char ticker[2][200];
        char prog[2][240];
    };
    static TvText *s_tvText = nullptr;
    struct Song
    {
        uint16_t file; // pool offset of the file name in /music
        char title[40];
    };
    // A book in /books/<slug>/: its card comes from book.txt's header (no metadata build)
    struct Book
    {
        uint16_t slug;      // pool offset of the folder name
        bool headRead;
        bool hasCover;      // cover.555 (256 x 144): the hero
        char title[48], author[48], year[8];
        char about[100];    // `about:` in book.txt: one line about the book (the hero)
        char plate1[40];    // the first plate (the hero before the book is opened)
        r8read::Place place;
    };

    // Text laid out for the hero and the page (encoded glyphs, zero-terminated lines)
    struct HeroText
    {
        int32_t key;
        int lang;
        uint8_t title[2][28];
        int nTitle, titleScale;
        uint8_t info[46];      // page: players, mode, year, shelf (halo); 44 glyphs fit after the pads
        int padsMask;          // pad icons before info: how many play
        uint8_t pageLabel[24]; // page: SPĒLE NR. 08
        int bookPer;           // a book: how much is read (permille; -1: not a book or not started)
        bool live;             // a TV channel: TIEŠRAIDE
        // The hero (home, S1 and S2): two lines only. The name, 2x when it fits beside what
        // goes next to it, with that beside it (pad icons, mode and year; a book's author,
        // year and how much is read; a channel's TIEŠRAIDE); then one line of description.
        uint8_t name[50];
        int nameScale;
        uint8_t side[50];
        uint8_t desc[50];
        int nameEnd, descEnd;  // where the two lines' ink ends (x): the picture is darkened that far
    };

    // ------------------------------------------------------------------ state
    static bool s_active = false, s_dirty = true;
    static Scratch *s_sc = nullptr;
    static Game *s_games = nullptr;
    static int s_nGames = 0, s_nMain = 0;
    static char *s_pool = nullptr;
    static int s_poolUsed = 0;
    static Item *s_items = nullptr;
    static int s_nItems = 0;
    static RowDef s_rows[MAX_ROWS];
    static int s_nRows = 0;
    static Song *s_songs = nullptr;
    static int s_nSongs = 0;
    static Book *s_books = nullptr;
    static int s_nBooks = 0, s_bookHead = 0; // books, headers read so far
    static int s_bookOrder[MAX_BOOKS];
    static int s_nTv = 0;
    static int s_readerBook = -1; // the book open in the reader (s_books index)
    static HeroSlot s_hero[HERO_SLOTS];
    static int s_now = 0;
    // A pool of card pictures of one size, the least recently used one given up first
    struct Pics
    {
        static const uint8_t DONE = 255;
        int size;          // pixels a picture
        int n = 0;         // slots
        uint16_t *px = nullptr; // n x size
        int32_t key[THUMB_SLOTS] = {};
        int use[THUMB_SLOTS] = {};
        uint8_t row[THUMB_SLOTS] = {}; // rows of its file read so far; DONE: it can be shown

        uint16_t *at(int t) { return px + t * size; }
        int find(int32_t k) const
        {
            for (int t = 0; t < n; t++)
                if (key[t] == k)
                    return t;
            return -1;
        }
        // the slot of k, taken for it if it has none
        int want(int32_t k)
        {
            const int t = find(k);
            if (t >= 0)
            {
                use[t] = s_now;
                return t;
            }
            int best = 0;
            for (int t = 0; t < n; t++)
            {
                if (key[t] < 0)
                {
                    best = t;
                    break;
                }
                if (use[t] < use[best])
                    best = t;
            }
            key[best] = k, use[best] = s_now, row[best] = 0;
            return best;
        }
        // the slot of a picture that can be shown, -1: none
        int ready(int32_t k)
        {
            const int t = find(k);
            if (t < 0 || row[t] != DONE)
                return -1;
            use[t] = s_now;
            return t;
        }
    };
    static Pics s_thumbs = {GAME_TW * GAME_TH};
    static Pics s_focus = {FOCUS_TW * FOCUS_TH};
    static uint16_t *s_stage = nullptr;
    static HeroJob s_job;
    static CrcJob s_crc;
    static bool s_haveRomDir = false;   // some games folder has games
    static bool s_firstBoot = false;
    static bool s_placeTop = false;   // put the focus on the top row's first card at the next build
    static int s_pads = 0;
    static int s_featured = -1;     // game index in the hero with the focus on the hero
    static bool s_idxDirty = false;
    static bool s_catalogDone = false;
    static int s_scanPhase = 0;     // 0 listing, 1 crc.idx, 2 recent, 3 music and books, 4 the books' headers, 5 CRCs and texts
    static int s_builtAt = -1000;   // frame the rows were last built
    static int s_builtWith = -1;    // games with text when they were built
    static int s_beganAt = -1;      // frame of the first tick after begin()
    static int s_pageShift8 = 0;    // the game page slid up (8.8 px) for LĪDZĪGAS
    static char s_actionPath[FF_MAX_LFN + 32];
    static char s_musicPlaying[FF_MAX_LFN + 32] = "";
    static Nav s_nav = {};
    static Screen s_screen = SCR_HOME;
    static int s_lastInput = 0;

    // animation
    struct RowView
    {
        int y8;      // label y, 8.8
        int scroll8; // x scroll, 8.8 px
        int fpos8;   // focus position, 8.8 items
        int focusW;  // 0..256: this row has the focus
        int open;    // 0..256: this row's cards are out
        int bump;    // edge nudge, px (signed), decays
    };
    static RowView s_view[RK_COUNT];
    static const int ROW_NEW = 0x7FFFFFFF; // y8: put in its place at the next tick
    static int s_heroF = 256;     // 256: focus on the hero (S1 layout), 0: in the rows (S2)
    static int s_heroH = 96;      // how tall the picture behind the hero's text is
    static int s_vbump = 0;       // vertical edge nudge
    static int s_lbump = 0;       // the language switch's nudge
    static int s_heroBump = 0;
    static int s_fade = 256;      // screen fade (the screen changes through a short dip)
    static int s_fadeDir = 0;     // -1 fading out to s_next, +1 fading in
    static Screen s_next = SCR_HOME;
    // hero: what is shown and what is fading out
    static int s_heroCur = -1, s_heroPrev = -1; // slots
    static int s_heroCurA = 0, s_heroPrevA = 0; // 0..256
    static int32_t s_heroWant = -1;             // itemKey the hero should show
    static int s_focusAt = 0;                   // frame the focus last moved
    static HeroText s_ht;
    // page
    static int s_pageItem = -1;  // item index (game) of the page
    static int s_pageGame = -1;
    static int s_pageFocus = 0;  // 0.. the buttons (s_nPageBtn), then LĪDZĪGAS (s_nPageBtn + k)
    // The page's buttons (mockup 4): up to two of the game's modes, then KĀ SPĒLĒT (the
    // controller page). mode: R8INFO_MODE_* passed to the game, -1 KĀ SPĒLĒT.
    struct PageBtn
    {
        int8_t mode;
        int16_t label; // r8lang::Id
    };
    static PageBtn s_pageBtn[3];
    static int s_nPageBtn = 1;
    static int s_pageLang = -1;
    static int s_pageLines = 0;
    static uint8_t (*s_pageText)[PAGE_COLS + 1] = nullptr;
    static int s_pageOff8 = 0, s_pageTarget = 0, s_pageInputAt = 0;
    static int s_similar[8];
    static int s_nSimilar = 0;
    static int s_simScroll8 = 0;
    // pad page
    static uint32_t s_padHeld = 0;
    static int s_padFlash[8];
    static int s_padExitAt = -1;
    static Screen s_padReturn = SCR_HOME;
    // language page
    static int s_langFocus = 0;
    // B held
    static int s_bHeld = 0;

    // ------------------------------------------------------------------ small helpers
    static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

    static int easeTo(int cur, int target, int div, int minStep)
    {
        int d = target - cur;
        if (!d)
            return cur;
        int step = d / div;
        if (step == 0)
            step = d > 0 ? 1 : -1;
        if (step > 0 && step < minStep)
            step = d < minStep ? d : minStep;
        if (step < 0 && step > -minStep)
            step = -d < minStep ? d : -minStep;
        return cur + step;
    }

    static inline C3 c555(uint16_t v)
    {
        return {((v >> 10) & 31) << 3 | ((v >> 12) & 7), ((v >> 5) & 31) << 3 | ((v >> 7) & 7), (v & 31) << 3 | ((v >> 2) & 7)};
    }
    static inline uint16_t to555(C3 c)
    {
        return (uint16_t)(((c.r >> 3) << 10) | ((c.g >> 3) << 5) | (c.b >> 3));
    }

    static const char *poolStr(uint16_t off) { return s_pool + off; }

    static int poolAdd(const char *s)
    {
        int n = (int)strlen(s) + 1;
        if (s_poolUsed + n > NAME_POOL)
            return -1;
        memcpy(s_pool + s_poolUsed, s, n);
        int off = s_poolUsed;
        s_poolUsed += n;
        return off;
    }

    static const char *extOf(const char *name)
    {
        const char *dot = strrchr(name, '.');
        return dot ? dot : name + strlen(name);
    }

    // "09-egle-pari-ielai.nes" -> "EGLE PARI IELAI"; the number prefix into num
    static void prettyName(const char *file, char *out, size_t cap, char *num = nullptr)
    {
        const char *ext = extOf(file);
        const char *p = file, *q = p;
        while (q < ext && *q >= '0' && *q <= '9')
            q++;
        if (num)
        {
            num[0] = 0;
            if (q > p && q - p < 4)
                snprintf(num, 4, "%.*s", (int)(q - p), p);
        }
        if (q > p && q < ext && (*q == '-' || *q == '_' || *q == ' ' || *q == '.'))
            p = q + 1;
        size_t n = 0;
        for (; p < ext && n + 1 < cap; p++)
        {
            char c = (*p == '-' || *p == '_') ? ' ' : *p; // UTF-8 (FF_LFN_UNICODE 2): the small Latvian letters are drawn as capitals
            out[n++] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
        }
        out[n] = 0;
    }

    // The title folded to ASCII capitals for sorting (Ā after A, before B)
    static void foldKey(const char *utf8, char *out, int cap)
    {
        int n = 0;
        for (const uint8_t *p = (const uint8_t *)utf8; *p && n < cap - 1;)
        {
            uint32_t cp = *p++;
            if (cp >= 0xC0)
            {
                int more = cp >= 0xE0 ? 2 : 1;
                cp &= 0x3F >> more;
                while (more-- && (*p & 0xC0) == 0x80)
                    cp = (cp << 6) | (*p++ & 0x3F);
                static const struct
                {
                    uint16_t cp;
                    char base;
                } FOLD[] = {{0x100, 'A'}, {0x10C, 'C'}, {0x112, 'E'}, {0x122, 'G'}, {0x12A, 'I'}, {0x136, 'K'},
                            {0x13B, 'L'}, {0x145, 'N'}, {0x160, 'S'}, {0x16A, 'U'}, {0x17D, 'Z'}};
                char b = '~';
                for (auto &f : FOLD)
                    if (cp == f.cp || cp == f.cp + 1u)
                        b = f.base;
                out[n++] = b;
                if (n < cap - 1)
                    out[n++] = '~'; // the accented letter right after its base letter
                continue;
            }
            char c = (char)cp;
            if (c >= 'a' && c <= 'z')
                c -= 32;
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
                out[n++] = c;
            else if (c == ' ' && n && out[n - 1] != ' ')
                out[n++] = '!'; // sorts before the letters
        }
        out[n] = 0;
    }

    static int gameOf(const Item &it) { return it.kind == IT_GAME ? it.ref : -1; }

    static uint32_t hashOf(const char *s)
    {
        uint32_t h = 2166136261u;
        for (; *s; s++)
            h = (h ^ (uint8_t)*s) * 16777619u;
        return h;
    }

    // A stable key for an item: games by CRC (or file), the others by kind
    static int32_t itemKey(const Item &it)
    {
        if (it.kind == IT_GAME)
        {
            const Game &g = s_games[it.ref];
            uint32_t k = g.state >= ST_CRC && g.state != ST_FAILED ? g.crc : (g.file * 2654435761u);
            return (int32_t)(k & 0x7FFFFFF0u) | 1;
        }
        if (it.kind == IT_MUSIC)
            return (int32_t)(0x40000000 + it.ref * 16 + 2);
        if (it.kind == IT_BOOK)
            return (int32_t)(0x50000000 + it.ref * 16 + 6);
        return (int32_t)(it.kind * 16 + 4);
    }

    static void gamePath(int gi, char *out, size_t cap)
    {
        const Game &g = s_games[gi];
        if (g.extra)
            snprintf(out, cap, "%s", poolStr(g.file));
        else
            snprintf(out, cap, "%s/%s", romDirOf(g.dirIx), poolStr(g.file));
    }

    // ------------------------------------------------------------------ files
    // The file read last stays open in s_sc->fil (s_openPath): the next slice of the same
    // picture or ROM goes on from there instead of walking its path again (an open is about
    // 12 single-sector reads on the release card, two thirds of a box-art slice's time).
    static char s_openPath[FF_MAX_LFN + 64] = "";
    static void closeCached()
    {
        if (s_openPath[0])
            f_close(&s_sc->fil);
        s_openPath[0] = 0;
    }
    static bool readAt(const char *path, uint32_t off, void *dst, UINT len, UINT *got = nullptr)
    {
        for (int attempt = 0; attempt < 2; attempt++)
        {
            if (strcmp(path, s_openPath) != 0)
            {
                closeCached();
                if (f_open(&s_sc->fil, path, FA_READ) != FR_OK)
                    return false;
                snprintf(s_openPath, sizeof(s_openPath), "%s", path);
            }
            UINT n = 0;
            if (f_lseek(&s_sc->fil, off) == FR_OK && f_read(&s_sc->fil, dst, len, &n) == FR_OK)
            {
                if (got)
                    *got = n;
                return got || n == len;
            }
            closeCached(); // a handle gone stale: open the file again, once
        }
        return false;
    }

    static void metaPath(uint32_t crc, const char *kind, const char *ext)
    {
        char hex[9];
        snprintf(hex, sizeof(hex), "%08lX", (unsigned long)crc);
        snprintf(s_sc->path, sizeof(s_sc->path), "%s/%s/%c/%s%s", META, kind, hex[0], hex, ext);
    }

    // <tag>value</tag> of xml into out (entities decoded); false when absent or empty
    // Copy UTF-8 text, cut at a whole character when it does not fit
    static void copyText(char *dst, size_t cap, const char *src)
    {
        size_t n = strlen(src);
        if (n >= cap)
        {
            n = cap - 1;
            while (n > 0 && ((uint8_t)src[n] & 0xC0) == 0x80)
                n--; // src[n] continues a character: cut before it starts
        }
        memmove(dst, src, n);
        dst[n] = 0;
    }

    static bool tagText(const char *xml, const char *tag, char *out, size_t cap)
    {
        char open[24], close[24];
        snprintf(open, sizeof(open), "<%s>", tag);
        snprintf(close, sizeof(close), "</%s>", tag);
        const char *s = strstr(xml, open);
        if (!s)
            return false;
        s += strlen(open);
        const char *e = strstr(s, close);
        if (!e)
            return false;
        size_t n = 0;
        while (s < e && n + 4 < cap)
        {
            if (*s == '&')
            {
                const char *semi = (const char *)memchr(s, ';', e - s < 10 ? e - s : 10);
                uint32_t cp = 0;
                if (semi)
                {
                    if (!strncmp(s, "&amp;", 5)) cp = '&';
                    else if (!strncmp(s, "&lt;", 4)) cp = '<';
                    else if (!strncmp(s, "&gt;", 4)) cp = '>';
                    else if (!strncmp(s, "&quot;", 6)) cp = '"';
                    else if (!strncmp(s, "&apos;", 6)) cp = '\'';
                    else if (s[1] == '#')
                        cp = (uint32_t)(s[2] == 'x' ? strtoul(s + 3, nullptr, 16) : strtoul(s + 2, nullptr, 10));
                }
                if (cp)
                {
                    if (cp < 0x80)
                        out[n++] = (char)cp;
                    else if (cp < 0x800)
                        out[n++] = (char)(0xC0 | (cp >> 6)), out[n++] = (char)(0x80 | (cp & 0x3F));
                    else
                        out[n++] = (char)(0xE0 | (cp >> 12)), out[n++] = (char)(0x80 | ((cp >> 6) & 0x3F)),
                        out[n++] = (char)(0x80 | (cp & 0x3F));
                    s = semi + 1;
                    continue;
                }
            }
            out[n++] = *s++;
        }
        out[n] = 0;
        while (n && (out[n - 1] == ' ' || out[n - 1] == '\n' || out[n - 1] == '\r'))
            out[--n] = 0;
        size_t lead = 0;
        while (out[lead] == ' ' || out[lead] == '\n' || out[lead] == '\r')
            lead++;
        if (lead)
            memmove(out, out + lead, n - lead + 1);
        return out[0] != 0;
    }

    // ------------------------------------------------------------------ catalog: listing
    static bool romExt(const char *name)
    {
        const char *e = extOf(name);
        return !strcasecmp(e, ".nes") || !strcasecmp(e, ".fds") || !strcasecmp(e, ".nsf");
    }

    static Game *addGame(const char *fileOrPath, bool extra)
    {
        if (s_nGames >= MAX_GAMES)
            return nullptr;
        int off = poolAdd(fileOrPath);
        if (off < 0)
            return nullptr;
        Game &g = s_games[s_nGames++];
        memset(&g, 0, sizeof(g));
        g.file = (uint16_t)off;
        g.extra = extra;
        g.shelf = -1;
        g.tvIx = -1;
        g.pmax = 1;
        const char *leaf = strrchr(fileOrPath, '/');
        prettyName(leaf ? leaf + 1 : fileOrPath, g.title, sizeof(g.title));
        foldKey(g.title, g.sortKey, sizeof(g.sortKey));
        return &g;
    }

    // List the games of every games folder (one pass each; folders are small). All of them:
    // the release zip puts ours at the card's root, and a buyer's own /roms or /NES must not
    // hide them (or the other way round).
    static void scanFolder()
    {
        for (int d = 0; d < N_ROM_DIRS; d++)
        {
            if (f_opendir(&s_sc->dir, ROM_DIRS[d]) != FR_OK)
                continue;
            int found = 0;
            while (f_readdir(&s_sc->dir, &s_sc->fno) == FR_OK && s_sc->fno.fname[0])
            {
                if ((s_sc->fno.fattrib & (AM_DIR | AM_HID | AM_SYS)) || s_sc->fno.fname[0] == '.' || !romExt(s_sc->fno.fname))
                    continue;
                // room is kept for the channels and the recent games (and their names, the songs'
                // and the books'), which are listed after these
                Game *g = s_nGames < MAX_GAMES - MAX_TV - RECENTGAMES_MAX && s_poolUsed < NAME_POOL - POOL_SPARE
                              ? addGame(s_sc->fno.fname, false)
                              : nullptr;
                if (!g)
                    break;
                g->dirIx = (uint8_t)d;
                g->size = (uint32_t)s_sc->fno.fsize;
                g->stamp = ((uint32_t)s_sc->fno.fdate << 16) | s_sc->fno.ftime;
                found++;
            }
            f_closedir(&s_sc->dir);
            if (found)
            {
                s_haveRomDir = true;
                printf("Home: %d games in %s\n", found, ROM_DIRS[d]);
            }
        }
        s_nMain = s_nGames;
        if (!s_haveRomDir)
            printf("Home: no games\n");
        // the TV channels: their own folder, their cards by CRC like the games'
        s_nTv = 0;
        if (f_opendir(&s_sc->dir, TV_DIR) == FR_OK)
        {
            while (f_readdir(&s_sc->dir, &s_sc->fno) == FR_OK && s_sc->fno.fname[0])
            {
                if ((s_sc->fno.fattrib & (AM_DIR | AM_HID | AM_SYS)) || s_sc->fno.fname[0] == '.' ||
                    strcasecmp(extOf(s_sc->fno.fname), ".nes"))
                    continue;
                char path[FF_MAX_LFN + 8];
                snprintf(path, sizeof(path), "%s/%s", TV_DIR, s_sc->fno.fname);
                Game *g = addGame(path, true);
                if (!g)
                    break;
                g->tv = true;
                g->tvIx = s_tvText && s_nTv < MAX_TV ? (int8_t)s_nTv : -1;
                if (g->tvIx >= 0)
                    memset(&s_tvText[g->tvIx], 0, sizeof(TvText));
                g->size = (uint32_t)s_sc->fno.fsize;
                g->stamp = ((uint32_t)s_sc->fno.fdate << 16) | s_sc->fno.ftime;
                s_nTv++;
            }
            f_closedir(&s_sc->dir);
            if (s_nTv)
                printf("Home: %d TV channels in %s\n", s_nTv, TV_DIR);
        }
    }

    // crc.idx lines: "CRC SIZE STAMP /full/path" (riga8covers.cpp writes the same file)
    static void loadIndex()
    {
        closeCached(); // s_sc->fil is ours now
        if (f_open(&s_sc->fil, IDX_PATH, FA_READ) != FR_OK)
            return;
        UINT size = (UINT)f_size(&s_sc->fil);
        if (size > IDX_MAX)
            size = IDX_MAX;
        char *buf = (char *)Frens::f_malloc(size + 1);
        UINT got = 0;
        if (buf && f_read(&s_sc->fil, buf, size, &got) == FR_OK)
        {
            buf[got] = 0;
            int found = 0;
            for (char *line = buf; *line;)
            {
                char *eol = strchr(line, '\n');
                char *next = eol ? eol + 1 : line + strlen(line);
                if (eol)
                    *eol = 0;
                unsigned long crc, sz, stamp;
                int n = 0;
                if (sscanf(line, "%lx %lu %lx %n", &crc, &sz, &stamp, &n) == 3 && n > 0)
                {
                    const char *path = line + n;
                    const char *slash = strrchr(path, '/');
                    const int d = slash ? romDirIndex(path, slash) : -1;
                    // a TV channel: kept with its full path, so its card is known at once, not
                    // after its CRC is read again (riga8-games #46: "VELA" until then)
                    if (d < 0 && isTvPath(path))
                        for (int i = s_nMain; i < s_nGames; i++)
                        {
                            Game &g = s_games[i];
                            if (g.tv && g.state == ST_NEW && g.size == sz && r8ui::stampMatch(g.stamp, (uint32_t)stamp) &&
                                strcmp(poolStr(g.file), path) == 0)
                            {
                                g.crc = (uint32_t)crc;
                                g.state = ST_CRC;
                                g.fromIdx = true;
                                found++;
                                break;
                            }
                        }
                    if (d >= 0)
                        for (int i = 0; i < s_nMain; i++)
                        {
                            Game &g = s_games[i];
                            if (g.dirIx == d && g.state == ST_NEW && g.size == sz && r8ui::stampMatch(g.stamp, (uint32_t)stamp) &&
                                strcmp(poolStr(g.file), slash + 1) == 0)
                            {
                                g.crc = (uint32_t)crc;
                                g.state = ST_CRC;
                                g.fromIdx = true;
                                found++;
                                break;
                            }
                        }
                }
                line = next;
            }
            printf("Home: %d CRCs from %s\n", found, IDX_PATH);
        }
        f_close(&s_sc->fil);
        Frens::f_free(buf);
    }

    static void saveIndex()
    {
        if (!s_idxDirty)
            return;
        s_idxDirty = false;
        closeCached(); // s_sc->fil is ours now
        char *old = nullptr;
        UINT got = 0;
        if (f_open(&s_sc->fil, IDX_PATH, FA_READ) == FR_OK)
        {
            UINT size = (UINT)f_size(&s_sc->fil);
            if (size > IDX_MAX)
                size = IDX_MAX;
            old = (char *)Frens::f_malloc(size + 1);
            if (old && f_read(&s_sc->fil, old, size, &got) == FR_OK)
                old[got] = 0;
            else if (old)
                old[0] = 0;
            f_close(&s_sc->fil);
        }
        if (f_open(&s_sc->fil, IDX_PATH, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        {
            Frens::f_free(old);
            return;
        }
        UINT bw;
        if (old)
            for (char *line = old; *line;)
            {
                char *eol = strchr(line, '\n');
                char *next = eol ? eol + 1 : line + strlen(line);
                if (eol)
                    *eol = 0;
                unsigned long a, b, c;
                int n = 0;
                if (sscanf(line, "%lx %lu %lx %n", &a, &b, &c, &n) == 3 && n > 0)
                {
                    const char *path = line + n;
                    const char *slash = strrchr(path, '/');
                    bool here = (slash && romDirIndex(path, slash) >= 0) || isTvPath(path); // rewritten below
                    if (!here)
                    {
                        f_write(&s_sc->fil, line, strlen(line), &bw);
                        f_write(&s_sc->fil, "\n", 1, &bw);
                    }
                }
                line = next;
            }
        for (int i = 0; i < s_nMain; i++)
        {
            const Game &g = s_games[i];
            if (g.state != ST_CRC && g.state != ST_META)
                continue;
            char line[FF_MAX_LFN + 64];
            int l = snprintf(line, sizeof(line), "%08lX %lu %08lX %s/%s\n", (unsigned long)g.crc, (unsigned long)g.size,
                             (unsigned long)g.stamp, romDirOf(g.dirIx), poolStr(g.file));
            f_write(&s_sc->fil, line, l, &bw);
        }
        for (int i = s_nMain; i < s_nGames; i++)
        {
            // the TV channels, by their full path (/tv/...)
            const Game &g = s_games[i];
            if (!g.tv || (g.state != ST_CRC && g.state != ST_META))
                continue;
            char line[FF_MAX_LFN + 64];
            int l = snprintf(line, sizeof(line), "%08lX %lu %08lX %s\n", (unsigned long)g.crc, (unsigned long)g.size,
                             (unsigned long)g.stamp, poolStr(g.file));
            f_write(&s_sc->fil, line, l, &bw);
        }
        f_close(&s_sc->fil);
        Frens::f_free(old);
        printf("Home: CRCs saved to %s\n", IDX_PATH);
    }

    // The recently played list: TURPINĀT. Games from other folders become extra entries.
    static int s_recent[RECENTGAMES_MAX];
    static int s_nRecent = 0;
    static void loadRecent()
    {
        s_nRecent = 0;
        uint32_t last = 0;
        Frens::Recent::List *list = Frens::Recent::load();
        if (!list)
            return;
        for (int k = 0; k < list->count && s_nRecent < RECENTGAMES_MAX; k++)
        {
            const Frens::Recent::Entry &e = list->items[k];
            const char *slash = strrchr(e.path, '/');
            if (!slash || !romExt(e.path) || isTvPath(e.path))
                continue;
            int found = -1;
            const int d = romDirIndex(e.path, slash);
            if (d >= 0)
            {
                for (int i = 0; i < s_nMain; i++)
                    if (s_games[i].dirIx == d && strcasecmp(poolStr(s_games[i].file), slash + 1) == 0)
                        found = i;
            }
            if (found < 0) // in another folder, or one scanFolder() had no room for
            {
                for (int i = s_nMain; i < s_nGames; i++)
                    if (strcasecmp(poolStr(s_games[i].file), e.path) == 0)
                        found = i;
                if (found < 0 && f_stat(e.path, &s_sc->fno) == FR_OK)
                {
                    Game *g = addGame(e.path, true);
                    if (g)
                    {
                        g->size = (uint32_t)s_sc->fno.fsize;
                        g->stamp = ((uint32_t)s_sc->fno.fdate << 16) | s_sc->fno.ftime;
                        if (e.crc)
                            g->crc = e.crc, g->state = ST_CRC;
                        found = (int)(g - s_games);
                    }
                }
            }
            if (found < 0)
                continue;
            bool dup = false;
            for (int j = 0; j < s_nRecent; j++)
                dup |= s_recent[j] == found;
            if (!dup)
            {
                if (!s_nRecent)
                    last = hashOf(e.path);
                s_recent[s_nRecent++] = found;
            }
        }
        Frens::Recent::free(list);
        // a game was played since: TURPINĀT opens on it
        if (last != s_nav.lastGame)
            s_nav.lastGame = last, s_nav.pos[RK_CONTINUE] = 0, s_nav.key[RK_CONTINUE] = 0;
    }

    static void scanMusic()
    {
        s_nSongs = 0;
#if PICO_RP2350 || !defined(PICO_RP2350)
        if (!s_songs || f_opendir(&s_sc->dir, MUSIC_DIR) != FR_OK)
            return;
        while (s_nSongs < MAX_MUSIC && f_readdir(&s_sc->dir, &s_sc->fno) == FR_OK && s_sc->fno.fname[0])
        {
            if ((s_sc->fno.fattrib & (AM_DIR | AM_HID | AM_SYS)) || s_sc->fno.fname[0] == '.' ||
                strcasecmp(extOf(s_sc->fno.fname), ".wav"))
                continue;
            int off = poolAdd(s_sc->fno.fname);
            if (off < 0)
                break;
            Song &s = s_songs[s_nSongs++];
            s.file = (uint16_t)off;
            prettyName(s_sc->fno.fname, s.title, sizeof(s.title));
        }
        f_closedir(&s_sc->dir);
#endif
    }

    // ------------------------------------------------------------------ books
    static Book *bookOf(const Item &it) { return it.kind == IT_BOOK && it.ref < s_nBooks ? &s_books[it.ref] : nullptr; }

    // Every /books/<slug>/ with a book.txt (the headers are read later, one a slice)
    static void scanBooks()
    {
        s_nBooks = s_bookHead = 0;
        if (!s_books || f_opendir(&s_sc->dir, BOOKS_DIR) != FR_OK)
            return;
        while (s_nBooks < MAX_BOOKS && f_readdir(&s_sc->dir, &s_sc->fno) == FR_OK && s_sc->fno.fname[0])
        {
            if (!(s_sc->fno.fattrib & AM_DIR) || s_sc->fno.fname[0] == '.')
                continue;
            int off = poolAdd(s_sc->fno.fname);
            if (off < 0)
                break;
            Book &b = s_books[s_nBooks++];
            memset(&b, 0, sizeof(b));
            b.slug = (uint16_t)off;
            prettyName(s_sc->fno.fname, b.title, sizeof(b.title));
        }
        f_closedir(&s_sc->dir);
        if (s_nBooks)
            printf("Home: %d books in %s\n", s_nBooks, BOOKS_DIR);
    }

    // A book's card: title, author and year from book.txt's header, cover.555, the first plate.
    // False when the book has no book.txt after all (it is dropped).
    static bool readBookHead(Book &b)
    {
        b.headRead = true;
        snprintf(s_sc->path, sizeof(s_sc->path), "%s/%s/book.txt", BOOKS_DIR, poolStr(b.slug));
        UINT got = 0;
        char *t = s_sc->txt;
        if (!readAt(s_sc->path, 0, t, BOOK_HEAD, &got) || got == 0)
            return false;
        t[got] = 0;
        char *p = t;
        if ((uint8_t)p[0] == 0xEF && (uint8_t)p[1] == 0xBB && (uint8_t)p[2] == 0xBF)
            p += 3;
        bool header = true;
        for (char *line = p; *line;)
        {
            char *eol = strchr(line, '\n');
            if (!eol)
                break; // a line cut by the read
            *eol = 0;
            char *cr = strchr(line, '\r');
            if (cr)
                *cr = 0;
            if (header)
            {
                if (!line[0])
                    header = false;
                else
                {
                    char *colon = strchr(line, ':');
                    if (colon)
                    {
                        *colon = 0;
                        const char *v = colon + 1;
                        while (*v == ' ')
                            v++;
                        if (!strcmp(line, "title") && *v)
                            copyText(b.title, sizeof(b.title), v);
                        else if (!strcmp(line, "author"))
                            copyText(b.author, sizeof(b.author), v);
                        else if (!strcmp(line, "year"))
                            copyText(b.year, sizeof(b.year), v);
                        else if (!strcmp(line, "about"))
                            copyText(b.about, sizeof(b.about), v);
                    }
                }
            }
            else if (!strncmp(line, "@plate ", 7) && !b.plate1[0])
            {
                const char *v = line + 7;
                while (*v == ' ')
                    v++;
                copyText(b.plate1, sizeof(b.plate1), v);
                break;
            }
            line = eol + 1;
        }
        snprintf(s_sc->path, sizeof(s_sc->path), "%s/%s/cover.555", BOOKS_DIR, poolStr(b.slug));
        b.hasCover = f_stat(s_sc->path, &s_sc->fno) == FR_OK &&
                     (s_sc->fno.fsize == (FSIZE_t)HERO_W * HERO_H * 2 || s_sc->fno.fsize == (FSIZE_t)HERO_W * HERO_H * 2 + 4);
        return true;
    }

    static void placeFound(const char *slug, const r8read::Place &p, void *)
    {
        for (int k = 0; k < s_nBooks; k++)
            if (!strcmp(poolStr(s_books[k].slug), slug))
                s_books[k].place = p;
    }

    static bool reading(const Book &b) { return b.place.valid && b.place.part >= 0 && b.place.permille > 0 && b.place.permille < 1000; }

    // Books being read first (the latest first), then the others by title
    static bool bookBefore(int a, int b)
    {
        const Book &A = s_books[a], &B = s_books[b];
        const bool ra = reading(A), rb = reading(B);
        if (ra != rb)
            return ra;
        if (ra && A.place.seq != B.place.seq)
            return A.place.seq > B.place.seq;
        char ka[24], kb[24];
        foldKey(A.title, ka, sizeof(ka));
        foldKey(B.title, kb, sizeof(kb));
        return strcmp(ka, kb) < 0;
    }

    static void sortBooks()
    {
        for (int i = 0; i < s_nBooks; i++)
            s_bookOrder[i] = i;
        for (int i = 1; i < s_nBooks; i++)
        {
            int v = s_bookOrder[i], j = i - 1;
            while (j >= 0 && bookBefore(v, s_bookOrder[j]))
            {
                s_bookOrder[j + 1] = s_bookOrder[j];
                j--;
            }
            s_bookOrder[j + 1] = v;
        }
    }


    // ------------------------------------------------------------------ catalog: CRC and text
    static bool crcSlice(int gi)
    {
        Game &g = s_games[gi];
        if (s_crc.game != gi)
        {
            s_crc.game = gi;
            s_crc.pos = 16; // without the iNES header, as the metadata is keyed
            s_crc.crc = 0;
        }
        gamePath(gi, s_sc->path, sizeof(s_sc->path));
        UINT got = 0;
        if (g.size <= 16 || !readAt(s_sc->path, s_crc.pos, s_sc->io, CRC_SLICE, &got))
        {
            g.state = ST_FAILED;
            s_crc.game = -1;
            return true;
        }
        s_crc.crc = update_crc32(s_crc.crc, s_sc->io, got);
        s_crc.pos += got;
        if (got < (UINT)CRC_SLICE || s_crc.pos >= g.size)
        {
            const Item me = {IT_GAME, (uint16_t)gi};
            const uint32_t was = (uint32_t)itemKey(me);
            g.crc = s_crc.crc;
            g.state = ST_CRC;
            for (uint32_t &k : s_nav.key) // its key is its CRC now: the rows still find it
                if (k == was)
                    k = (uint32_t)itemKey(me);
            s_crc.game = -1;
            if (!g.extra || g.tv)
                s_idxDirty = true;
        }
        return true;
    }

    static uint8_t parseModes(const char *s)
    {
        uint8_t m = 0;
        static const struct
        {
            const char *w;
            uint8_t bit;
        } WORDS[] = {{"solo", MD_SOLO}, {"coop", MD_COOP}, {"versus", MD_VERSUS}, {"turns", MD_TURNS}, {"cpu", MD_CPU}};
        for (auto &w : WORDS)
        {
            const char *p = strstr(s, w.w);
            if (p && (p == s || p[-1] == ' ' || p[-1] == ',') )
                m |= w.bit;
        }
        return m;
    }

    // <leds>#RRGGBB #RRGGBB [#RRGGBB]</leds>: the light line's left and right ends, then the
    // backlight (absent: the left end, dimmed). One colour gives a flat line. False: no colour.
    static bool parseLeds(const char *v, uint8_t out[9])
    {
        int n = 0;
        while (*v && n < 3)
        {
            if (*v == '#' || *v == ' ' || *v == ',' || *v == '\t')
            {
                v++;
                continue;
            }
            uint32_t c = 0;
            int k = 0;
            for (; k < 6 && isxdigit((unsigned char)v[k]); k++)
                c = c << 4 | (uint32_t)(isdigit((unsigned char)v[k]) ? v[k] - '0' : (tolower((unsigned char)v[k]) - 'a' + 10));
            if (k < 6 || isxdigit((unsigned char)v[6]))
                return false; // not #RRGGBB: no palette rather than a wrong one
            out[n * 3] = (uint8_t)(c >> 16), out[n * 3 + 1] = (uint8_t)(c >> 8), out[n * 3 + 2] = (uint8_t)c;
            n++;
            v += 6;
        }
        if (n == 0)
            return false;
        if (n == 1)
            memcpy(out + 3, out, 3);
        if (n < 3)
            for (int k = 0; k < 3; k++)
                out[6 + k] = (uint8_t)(out[k] * 160 / 256);
        return true;
    }

    // The card's text: name, taglines, players, modes, shelf, date, lights
    static void readMeta(int gi)
    {
        Game &g = s_games[gi];
        g.state = ST_META;
        metaPath(g.crc, "descr", ".txt");
        UINT got = 0;
        char *t = s_sc->txt;
        if (!readAt(s_sc->path, 0, t, TXT_MAX, &got) || got == 0)
            return;
        t[got] = 0;
        if (got >= 3 && (uint8_t)t[0] == 0xEF && (uint8_t)t[1] == 0xBB && (uint8_t)t[2] == 0xBF)
            t += 3;
        g.has |= HAS_TXT;
        char *v = s_sc->val;
        const size_t vc = sizeof(s_sc->val);
        if (tagText(t, "name", v, vc))
        {
            copyText(g.title, sizeof(g.title), v);
            foldKey(g.title, g.sortKey, sizeof(g.sortKey));
        }
        bool en = tagText(t, "tagline", v, vc);
        if (en)
            copyText(g.tag[r8lang::EN], sizeof(g.tag[0]), v);
        if (tagText(t, "tagline_lv", v, vc))
            copyText(g.tag[r8lang::LV], sizeof(g.tag[0]), v);
        else if (en)
            copyText(g.tag[r8lang::LV], sizeof(g.tag[0]), g.tag[r8lang::EN]);
        if (!en && g.tag[r8lang::LV][0])
            copyText(g.tag[r8lang::EN], sizeof(g.tag[0]), g.tag[r8lang::LV]);
        if (!g.tag[0][0] && tagText(t, "genre", v, vc))
        {
            copyText(g.tag[0], sizeof(g.tag[0]), v);
            copyText(g.tag[1], sizeof(g.tag[1]), v);
        }
        if (tagText(t, "players", v, vc))
        {
            const char *dash = strchr(v, '-');
            int n = atoi(dash ? dash + 1 : v);
            g.pmax = (uint8_t)clampi(n, 1, 8);
        }
        if (tagText(t, "modes", v, vc))
            g.modes = parseModes(v);
        if (g.tv && g.tvIx >= 0 && s_tvText)
        {
            TvText &tt = s_tvText[g.tvIx];
            const bool tk = tagText(t, "ticker", v, vc);
            if (tk)
                copyText(tt.ticker[r8lang::EN], sizeof(tt.ticker[0]), v);
            if (tagText(t, "ticker_lv", v, vc))
                copyText(tt.ticker[r8lang::LV], sizeof(tt.ticker[0]), v);
            else if (tk)
                copyText(tt.ticker[r8lang::LV], sizeof(tt.ticker[0]), tt.ticker[r8lang::EN]);
            if (!tk && tt.ticker[r8lang::LV][0])
                copyText(tt.ticker[r8lang::EN], sizeof(tt.ticker[0]), tt.ticker[r8lang::LV]);
            const bool pg = tagText(t, "programme", v, vc);
            if (pg)
                copyText(tt.prog[r8lang::EN], sizeof(tt.prog[0]), v);
            if (tagText(t, "programme_lv", v, vc))
                copyText(tt.prog[r8lang::LV], sizeof(tt.prog[0]), v);
            else if (pg)
                copyText(tt.prog[r8lang::LV], sizeof(tt.prog[0]), tt.prog[r8lang::EN]);
            if (!pg && tt.prog[r8lang::LV][0])
                copyText(tt.prog[r8lang::EN], sizeof(tt.prog[0]), tt.prog[r8lang::LV]);
        }
        if (tagText(t, "shelf", v, vc))
        {
            for (int k = 0; k < N_SHELVES; k++)
                if (!strcmp(v, SHELF_KEYS[k]))
                    g.shelf = (int8_t)k;
            g.tool = !strcmp(v, "tools");
        }
        g.featured = tagText(t, "featured", v, vc) ? (uint8_t)clampi(atoi(v), 0, 255) : 0;
        if (tagText(t, "releasedate", v, vc) && strlen(v) >= 4)
        {
            uint32_t d = 0;
            for (int k = 0; k < 8 && v[k] >= '0' && v[k] <= '9'; k++)
                d = d * 10 + (v[k] - '0');
            size_t len = 0;
            while (len < 8 && v[len] >= '0' && v[len] <= '9')
                len++;
            for (; len < 8; len++)
                d *= 10;
            g.date = d;
        }
        if (tagText(t, "leds", v, vc) && parseLeds(v, g.leds))
            g.has |= HAS_LEDS;
    }

    // One step towards knowing game gi: its CRC, then its text. True when a file was read.
    static bool identify(int gi)
    {
        if (gi < 0 || gi >= s_nGames)
            return false;
        Game &g = s_games[gi];
        if (g.state == ST_NEW)
            return crcSlice(gi);
        if (g.state == ST_CRC)
        {
            readMeta(gi);
            return true;
        }
        return false;
    }

    // One step of reading the catalog: the texts of the games crc.idx knows first (cheap),
    // then the CRCs still to compute. False when the catalog is complete.
    static bool catalogStep()
    {
        for (int i = 0; i < s_nGames; i++)
            if (s_games[i].state == ST_CRC)
            {
                readMeta(i);
                return true;
            }
        for (int i = 0; i < s_nGames; i++)
            if (identify(i))
                return true;
        return false;
    }

    static bool known(int gi) { return gi >= 0 && (s_games[gi].state == ST_META || s_games[gi].state == ST_FAILED); }

    // ------------------------------------------------------------------ rows
    static bool forTwo(const Game &g)
    {
        if (g.modes)
            return (g.modes & (MD_COOP | MD_VERSUS | MD_TURNS)) != 0;
        return g.pmax >= 2;
    }

    static int s_order[MAX_GAMES]; // main games A-Z (not the tools: they have their own row)
    static int s_nOrder = 0;
    static int s_rowTmp[MAX_GAMES]; // a row being sorted (IETEICAM, TV, RĪKI); static: the menu's stack is small
    static void sortGames()
    {
        int n = 0;
        for (int i = 0; i < s_nMain; i++)
            if (!s_games[i].tool)
                s_order[n++] = i;
        s_nOrder = n;
        // insertion sort: a few hundred at most, and mostly sorted already
        for (int i = 1; i < n; i++)
        {
            int v = s_order[i], j = i - 1;
            while (j >= 0 && strcmp(s_games[s_order[j]].sortKey, s_games[v].sortKey) > 0)
            {
                s_order[j + 1] = s_order[j];
                j--;
            }
            s_order[j + 1] = v;
        }
    }

    static bool newer(int a, int b)
    {
        const Game &ga = s_games[a], &gb = s_games[b];
        if (ga.date != gb.date)
            return ga.date > gb.date;
        return strcasecmp(poolStr(ga.file), poolStr(gb.file)) > 0; // NN- prefixes: the higher number is newer
    }

    static int rowOfKind(int kind)
    {
        for (int r = 0; r < s_nRows; r++)
            if (s_rows[r].kind == kind)
                return r;
        return -1;
    }

    static int focusRow() { return s_nav.level == LV_ROWS ? rowOfKind(s_nav.rowKind) : -1; }

    static const Item *focusItem()
    {
        int r = focusRow();
        if (r < 0)
            return nullptr;
        const RowDef &rd = s_rows[r];
        int p = clampi(s_nav.pos[rd.kind], 0, rd.count - 1);
        return &s_items[rd.first + p];
    }

    static void addItem(int kind, int ref)
    {
        if (s_nItems < MAX_ITEMS)
            s_items[s_nItems++] = {(uint8_t)kind, (uint16_t)ref};
    }

    static void beginRow(int kind)
    {
        if (s_nRows < MAX_ROWS)
            s_rows[s_nRows] = {(uint8_t)kind, (uint16_t)s_nItems, 0};
    }
    static void endRow()
    {
        if (s_nRows >= MAX_ROWS)
            return;
        RowDef &r = s_rows[s_nRows];
        r.count = (uint16_t)(s_nItems - r.first);
        if (r.count)
            s_nRows++;
    }

    static void buildRows()
    {
        // what has the focus now, to find it again
        const int oldKind = s_nav.rowKind;
        s_nItems = 0;
        s_nRows = 0;
        sortGames();
        int withText = 0;
        for (int i = 0; i < s_nGames; i++)
            withText += known(i);
        s_builtWith = withText;
        s_builtAt = s_now;
        // The top row: TURPINĀT (SĀKUMS before anything was played) with SĀC ŠEIT. There is
        // no row of the newest games: the card's games do not change, so it was never news.
        // The newest is still the featured game until something has been played.
        int newest[12], nNew = 0;
        for (int k = 0; k < s_nOrder; k++)
        {
            int i = s_order[k];
            if (s_games[i].state == ST_FAILED)
                continue;
            // insert by date, newest first
            int p = nNew < 12 ? nNew : 11;
            if (nNew == 12 && !newer(i, newest[11]))
                continue;
            while (p > 0 && newer(i, newest[p - 1]))
            {
                if (p < 12)
                    newest[p] = newest[p - 1];
                p--;
            }
            newest[p] = i;
            if (nNew < 12)
                nNew++;
        }
        if (nNew > 10)
            nNew = 10;
        // IETEICAM: the games the card features (`<featured>N</featured>`), rank 1 first, then A-Z
        int *picks = s_rowTmp;
        int nPicks = 0;
        for (int k = 0; k < s_nOrder; k++)
        {
            const int i = s_order[k];
            const int rank = s_games[i].featured;
            if (!rank || s_games[i].state == ST_FAILED)
                continue;
            int j = nPicks++;
            while (j > 0 && s_games[picks[j - 1]].featured > rank)
            {
                picks[j] = picks[j - 1];
                j--;
            }
            picks[j] = i;
        }
        // the featured hero: the last game played, else the first pick, else the newest
        s_featured = s_nRecent ? s_recent[0]
                               : (nPicks ? picks[0] : (nNew ? newest[0] : (s_nOrder ? s_order[0] : -1)));
        const bool two = (s_pads & 3) == 3;
        auto twoRow = [&]() {
            beginRow(RK_TWO);
            for (int k = 0; k < s_nOrder; k++)
                if (forTwo(s_games[s_order[k]]))
                    addItem(IT_GAME, s_order[k]);
            endRow();
        };
        // DIVIEM is a filter of VISAS SPĒLES, so it comes after it, with one pad or two
        // (riga8-games #23: with two pads first, testers took it for the whole list)
        (void)two;
        // the book being read goes into TURPINĀT too, after the last game played
        sortBooks();
        const int readingBook = s_nBooks && reading(s_books[s_bookOrder[0]]) ? s_bookOrder[0] : -1;
        // SĀC ŠEIT: until there is something to continue it opens IETEICAM (one row shows at a
        // time: a row of its own would be all there is to see), then it goes into TURPINĀT
        const bool nothingYet = !s_nRecent && readingBook < 0;
        const bool startInPicks = nothingYet && nPicks, startHereFirst = s_firstBoot || nothingYet;
        if (!startInPicks)
        {
            // first until something has been played or read, then last
            beginRow(RK_CONTINUE);
            if (startHereFirst)
                addItem(IT_START_HERE, 0);
            for (int k = 0; k < s_nRecent && k < 10; k++)
            {
                if (k == 1 && readingBook >= 0)
                    addItem(IT_BOOK, readingBook);
                addItem(IT_GAME, s_recent[k]);
            }
            if (readingBook >= 0 && s_nRecent < 2)
                addItem(IT_BOOK, readingBook);
            if (!startHereFirst)
                addItem(IT_START_HERE, 0);
            endRow();
        }
        beginRow(RK_PICKS);
        if (startInPicks)
            addItem(IT_START_HERE, 0);
        for (int k = 0; k < nPicks; k++)
            addItem(IT_GAME, picks[k]);
        endRow();
        beginRow(RK_ALL);
        for (int k = 0; k < s_nOrder; k++)
            addItem(IT_GAME, s_order[k]);
        endRow();
        twoRow();
        // the shelves: only the SHELF_ROWS_MAX biggest with SHELF_ROW_MIN games or more (a tie
        // goes to the one first in SHELF_KEYS), shown in SHELF_KEYS order. The others' games
        // are in VISAS SPĒLES, and the game page's LĪDZĪGAS still goes by shelf.
        int shelfN[N_SHELVES] = {};
        bool shelfRow[N_SHELVES] = {};
        for (int k = 0; k < s_nOrder; k++)
            if (s_games[s_order[k]].shelf >= 0)
                shelfN[s_games[s_order[k]].shelf]++;
        // the row in focus stays while the catalog is being read, whatever its rank has become
        const int fsh = s_nav.level == LV_ROWS ? oldKind - RK_SHELF0 : -1;
        if (fsh >= 0 && fsh < N_SHELVES && shelfN[fsh])
            shelfRow[fsh] = true;
        for (int n = 0; n < SHELF_ROWS_MAX; n++)
        {
            int best = -1;
            for (int sh = 0; sh < N_SHELVES; sh++)
                if (!shelfRow[sh] && shelfN[sh] >= SHELF_ROW_MIN && (best < 0 || shelfN[sh] > shelfN[best]))
                    best = sh;
            if (best < 0)
                break;
            shelfRow[best] = true;
        }
        for (int sh = 0; sh < N_SHELVES; sh++)
        {
            if (!shelfRow[sh])
                continue;
            beginRow(RK_SHELF0 + sh);
            for (int k = 0; k < s_nOrder; k++)
                if (s_games[s_order[k]].shelf == sh)
                    addItem(IT_GAME, s_order[k]);
            endRow();
        }
        beginRow(RK_BOOKS);
        for (int k = 0; k < s_nBooks; k++)
            addItem(IT_BOOK, s_bookOrder[k]);
        endRow();
        {
            // the TV channels, A-Z
            int *tv = s_rowTmp;
            int n = 0;
            for (int i = s_nMain; i < s_nGames; i++)
                if (s_games[i].tv && s_games[i].state != ST_FAILED)
                {
                    int j = n++;
                    while (j > 0 && strcmp(s_games[tv[j - 1]].sortKey, s_games[i].sortKey) > 0)
                    {
                        tv[j] = tv[j - 1];
                        j--;
                    }
                    tv[j] = i;
                }
            beginRow(RK_TV);
            for (int k = 0; k < n; k++)
                addItem(IT_GAME, tv[k]);
            endRow();
        }
        {
            // RĪKI: the apps (`shelf: tools`), A-Z, kept out of every game row
            int *tl = s_rowTmp;
            int n = 0;
            for (int i = 0; i < s_nMain; i++)
                if (s_games[i].tool && s_games[i].state != ST_FAILED)
                {
                    int j = n++;
                    while (j > 0 && strcmp(s_games[tl[j - 1]].sortKey, s_games[i].sortKey) > 0)
                    {
                        tl[j] = tl[j - 1];
                        j--;
                    }
                    tl[j] = i;
                }
            beginRow(RK_TOOLS);
            for (int k = 0; k < n; k++)
                addItem(IT_GAME, tl[k]);
            endRow();
        }
        beginRow(RK_MUSIC);
        for (int k = 0; k < s_nSongs; k++)
            addItem(IT_MUSIC, k);
        endRow();
        beginRow(RK_CONSOLE);
        addItem(IT_SETTINGS, 0);
        addItem(IT_BROWSE, 0);
        addItem(IT_CREDITS, 0);
        endRow();
        // the focus where it was: the same row and item, else the same row, else the top row
        for (int r = 0; r < s_nRows; r++)
        {
            const RowDef &rd = s_rows[r];
            int16_t &pos = s_nav.pos[rd.kind];
            int found = -1;
            for (int k = 0; k < rd.count && found < 0; k++)
                if (s_nav.key[rd.kind] && itemKey(s_items[rd.first + k]) == (int32_t)s_nav.key[rd.kind])
                    found = k;
            if (found >= 0)
                pos = (int16_t)found;
            pos = (int16_t)clampi(pos, 0, rd.count - 1);
        }
        if (s_placeTop && s_nRows)
        {
            // first power-on: the focus on SĀC ŠEIT
            s_placeTop = false;
            s_nav.rowKind = s_rows[0].kind;
            s_nav.pos[s_rows[0].kind] = 0;
            s_nav.key[s_rows[0].kind] = (uint32_t)itemKey(s_items[s_rows[0].first]);
        }
        if (s_nav.level == LV_ROWS && rowOfKind(oldKind) < 0)
            s_nav.rowKind = s_nRows ? s_rows[0].kind : RK_ALL;
    }

    // ------------------------------------------------------------------ pictures: buffers
    static void boxDown(const uint16_t *src, int w, int h, uint16_t *dst, int dw, int dh)
    {
        for (int y = 0; y < dh; y++)
        {
            int y0 = y * h / dh, y1 = (y + 1) * h / dh;
            if (y1 <= y0)
                y1 = y0 + 1;
            for (int x = 0; x < dw; x++)
            {
                int x0 = x * w / dw, x1 = (x + 1) * w / dw;
                if (x1 <= x0)
                    x1 = x0 + 1;
                int r = 0, g = 0, b = 0, n = 0;
                for (int sy = y0; sy < y1; sy++)
                    for (int sx = x0; sx < x1; sx++)
                    {
                        uint16_t v = src[sy * w + sx];
                        r += (v >> 10) & 31, g += (v >> 5) & 31, b += v & 31, n++;
                    }
                dst[y * dw + x] = (uint16_t)(((r / n) << 10) | ((g / n) << 5) | (b / n));
            }
        }
    }

    // 5:3 both ways, each source pixel weighted by how much of it falls into the target pixel:
    // the box art's lettering keeps even strokes. w and h are multiples of 5.
    static void down53(const uint16_t *src, int w, int h, uint16_t *dst)
    {
        static const uint8_t FIRST[3] = {0, 1, 3}, N[3] = {2, 3, 2}, WT[3][3] = {{3, 2, 0}, {1, 3, 1}, {2, 3, 0}};
        const int dw = w * 3 / 5, dh = h * 3 / 5;
        for (int y = 0; y < dh; y++)
        {
            const int my = y % 3;
            const uint16_t *s0 = src + (y / 3 * 5 + FIRST[my]) * w;
            for (int x = 0; x < dw; x++)
            {
                const int mx = x % 3, sx = x / 3 * 5 + FIRST[mx];
                int r = 12, g = 12, b = 12;
                for (int j = 0; j < N[my]; j++)
                    for (int i = 0; i < N[mx]; i++)
                    {
                        const uint16_t v = s0[j * w + sx + i];
                        const int k = WT[my][j] * WT[mx][i];
                        r += ((v >> 10) & 31) * k, g += ((v >> 5) & 31) * k, b += (v & 31) * k;
                    }
                *dst++ = (uint16_t)((r / 25) << 10 | (g / 25) << 5 | (b / 25));
            }
        }
    }

    // Drawing into a picture buffer (the generated heroes and covers), h rows of the picture
    // from its row top on
    struct Canvas
    {
        uint16_t *px;
        int w, h;
        int top = 0;
        void fill(int x0, int y0, int x1, int y1, C3 c)
        {
            uint16_t v = to555(c);
            for (int y = y0 < top ? top : y0; y <= y1 && y < top + h; y++)
                for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < w; x++)
                    px[(y - top) * w + x] = v;
        }
        void text(const char *utf8, int x, int ty, C3 c, int scale)
        {
            uint8_t enc[48];
            int n = r8ui::encodeText(utf8, enc, sizeof(enc));
            for (int r = -2; r < 10; r++)
                for (int i = 0; i < n; i++)
                {
                    uint8_t sl = r8ui::glyphSlice(enc[i], r);
                    for (int b = 0; sl; b++, sl >>= 1)
                        if (sl & 1)
                            fill(x + (i * 6 + b - 1) * scale, ty + r * scale, x + (i * 6 + b - 1) * scale + scale - 1,
                                 ty + r * scale + scale - 1, c);
                }
        }
        // encoded glyphs (r8ui::encodeText), as text() draws them
        void etext(const uint8_t *e, int n, int x, int ty, C3 c, int scale)
        {
            for (int r = -2; r < 10; r++)
                for (int i = 0; i < n; i++)
                {
                    uint8_t sl = r8ui::glyphSlice(e[i], r);
                    for (int b = 0; sl; b++, sl >>= 1)
                        if (sl & 1)
                            fill(x + (i * 6 + b - 1) * scale, ty + r * scale, x + (i * 6 + b - 1) * scale + scale - 1,
                                 ty + r * scale + scale - 1, c);
                }
        }
        // UTF-8 wrapped to cols, at most maxLines lines pitch apart, longer words broken with a
        // hyphen (wrapText cuts them); returns the lines drawn
        int wrapped(const char *utf8, int x, int ty, int cols, int maxLines, int pitch, C3 c)
        {
            static uint8_t e[64], hy[80], lines[4 * 41]; // static: the menu's stack is small
            int breaks;
            if (cols > 40)
                cols = 40;
            if (maxLines > 4)
                maxLines = 4;
            const int n = hyphenate(e, r8ui::encodeText(utf8, e, sizeof(e)), cols, hy, sizeof(hy), breaks);
            int k = r8ui::wrapText(hy, n, cols, maxLines, lines);
            for (int i = 0; i < k; i++)
                etext(lines + i * (cols + 1), (int)strlen((const char *)lines + i * (cols + 1)), x, ty + i * pitch, c, 1);
            return k;
        }
        // A cover's title (drawCover), w px wide in at most five lines from ty, centred or from x:
        // letters four times as tall as the menu's and 24 px each, or 18 when a word needs it. A
        // word too long for that is broken by a hyphen. Returns where the letters end.
        int title(const char *utf8, int x, int ty, int w, C3 c, bool centred)
        {
            static uint8_t e[64], hy[80], lines[6 * 25]; // static: the menu's stack is small
            const int n = r8ui::encodeText(utf8, e, sizeof(e));
            int pitch = 24, cols = 0, k = 0;
            for (int pass = 0; pass < 5; pass++)
            {
                // whole words at 24 and at 18; long ones broken once at 24, as they must be at 18;
                // then what fits
                pitch = pass == 4 ? 12 : (pass & 1 ? 18 : 24), cols = (w + pitch / 6) / pitch;
                int breaks;
                const int m = hyphenate(e, n, cols, hy, sizeof(hy), breaks);
                k = r8ui::wrapText(hy, m, cols, pass < 4 ? 6 : 5, lines);
                if (pass == 4 || (breaks <= (pass < 2 ? 0 : (pass == 2 ? 1 : 9)) && k <= (pass == 2 ? 3 : 5)))
                    break;
            }
            const int lh = k <= 2 ? 44 : (k == 3 ? 40 : 38); // room for the accents between the lines
            for (int i = 0; i < k; i++)
            {
                const uint8_t *l = lines + i * (cols + 1);
                const int len = (int)strlen((const char *)l), y0 = ty + i * lh;
                const int x0 = centred ? (x + (w - len * pitch + pitch / 6) / 2) & ~1 : x; // even: sharp at 1/2
                if (y0 - 8 < top + h && y0 + 40 > top)
                    for (int j = 0; l[j]; j++)
                        for (int r = -2; r < 10; r++)
                        {
                            uint8_t sl = r8ui::glyphSlice(l[j], r);
                            for (int b = 0; sl; b++, sl >>= 1)
                                if (sl & 1)
                                    fill(x0 + (j * 6 + b - 1) * pitch / 6, y0 + r * 4, x0 + (j * 6 + b) * pitch / 6 - 1, y0 + r * 4 + 3, c);
                        }
            }
            return ty + (k - 1) * lh + 28;
        }
        // Encoded words longer than cols broken with a hyphen, before a consonant that starts a
        // syllable where there is one; breaks: the most in one word. Returns the new length.
        static int hyphenate(const uint8_t *e, int n, int cols, uint8_t *out, int cap, int &breaks)
        {
            static uint8_t vowels[12], dash[2];
            if (!dash[0])
                r8ui::encodeText("AEIOUĀĒĪŪ", vowels, sizeof(vowels)), r8ui::encodeText("-", dash, sizeof(dash));
            auto vowel = [&](uint8_t c) { return strchr((const char *)vowels, c) != nullptr; };
            int m = 0, left = 0, inWord = 0; // left: letters still to copy before the next look
            breaks = 0;
            for (int i = 0; i < n && m < cap - 3; i++)
            {
                if (e[i] == ' ')
                    left = inWord = 0;
                else if (!left)
                {
                    int len = 0;
                    while (i + len < n && e[i + len] != ' ')
                        len++;
                    left = len;
                    if (len > cols)
                    {
                        breaks = ++inWord > breaks ? inWord : breaks;
                        left = cols - 1;
                        for (int c = left; c >= 3; c--)
                            if (!vowel(e[i + c]) && c + 1 < len && vowel(e[i + c + 1]))
                            {
                                left = c;
                                break;
                            }
                        for (int c = 0; c < left && m < cap - 3; c++)
                            out[m++] = e[i + c];
                        out[m++] = dash[0], out[m++] = ' ';
                        i += left - 1, left = 0;
                        continue;
                    }
                }
                out[m++] = e[i];
                if (left)
                    left--;
            }
            out[m] = 0;
            return m;
        }
        // the brand's speedline band: rows of silk to a break, then gold dashes that shrink
        void speedlines(int x0, int y0, int bw, int rows, uint32_t seed)
        {
            for (int r = 0; r < rows; r++)
            {
                seed = seed * 1103515245u + 12345u;
                int y = y0 + r * 5;
                int brk = bw * (34 + (int)((seed >> 16) % 16)) / 100;
                fill(x0, y, x0 + brk, y + 1, SILK);
                int x = x0 + brk + 4;
                while (x < x0 + bw)
                {
                    int t = (x - x0 - brk) * 256 / (bw - brk + 1);
                    seed = seed * 1103515245u + 12345u;
                    int len = 3 + (24 * (256 - t) >> 8) + (int)((seed >> 16) % 5) - 2;
                    if (len < 1)
                        len = 1;
                    if ((int)((seed >> 8) & 255) > t / 2)
                        fill(x, y, x + len - 1 > x0 + bw ? x0 + bw : x + len - 1, y + 1, GOLD);
                    x += len + 3 + 5 * t / 256;
                }
            }
        }
        void pad(const uint8_t *data, int pw, int ph, int x0, int y0, int scale = 1)
        {
            const int stride = (pw + 1) / 2;
            for (int y = 0; y < ph; y++)
                for (int x = 0; x < pw; x++)
                {
                    uint8_t v = data[y * stride + x / 2];
                    v = (x & 1) ? v >> 4 : v & 15;
                    if (v)
                    {
                        uint32_t c = r8_pad_palette[v];
                        const int X = x0 + x * scale, Y = y0 + y * scale;
                        fill(X, Y, X + scale - 1, Y + scale - 1, {(int)(c >> 16) & 255, (int)(c >> 8) & 255, (int)c & 255});
                    }
                }
        }
    };

    // A book's cloth and its lettering, by the book, from the product's own colours (chocolate,
    // latte, cable, gold)
    static void bookCloth(const Book *bk, C3 &cloth, C3 &ink)
    {
        static const C3 *const CLOTH[4][2] = {{&CHOC, &GOLD}, {&LATTE, &CHOC}, {&CABLE, &SILK}, {&GOLD, &CHOC}};
        const uint32_t hsh = hashOf(bk ? poolStr(bk->slug) : "");
        cloth = *CLOTH[hsh % 4][0], ink = *CLOTH[hsh % 4][1];
    }

    // A picture for things without one: a hero, the brand's speedlines and a mark on the right; or
    // (a canvas BOX_SRC_W wide) a cover, its name in large letters over the mark.
    static void generate(Canvas cv, const Item &it)
    {
        const bool big = cv.w >= HERO_W;
        const int w = big ? HERO_W : BOX_SRC_W, h = big ? HERO_H : BOX_SRC_H;
        int foot = 0; // where the cover's name ends
        if (big)
        {
            for (int y = 0; y < h; y++)
                cv.fill(0, y, w - 1, y, mix(mix(CHOC, BLACK, 150), BLACK, y * 256 / h));
            cv.speedlines(w / 3, h - 34, w * 2 / 3 - 8, 4, (uint32_t)itemKey(it));
        }
        else
        {
            for (int y = 0; y < h; y++)
                cv.fill(0, y, w - 1, y, mix(CHOC, BLACK, 40 + y * 150 / h));
            const char *name = it.kind == IT_GAME       ? s_games[it.ref].title
                               : it.kind == IT_MUSIC    ? s_songs[it.ref].title
                               : it.kind == IT_SETTINGS ? r8lang::T(r8lang::CB_MENU)
                               : it.kind == IT_BROWSE   ? r8lang::T(r8lang::CB_SD_CARD)
                               : it.kind == IT_CREDITS  ? r8lang::T(r8lang::CR_TITLE)
                                                        : r8lang::T(r8lang::HM_START_HERE);
            foot = cv.title(name, 8, 24, 144, SILK, true);
        }
        switch (it.kind)
        {
        case IT_START_HERE:
            if (big)
                cv.pad(r8_pad_big, R8_PAD_BIG_W, R8_PAD_BIG_H, 44, 20); // whole in S1 and S2
            else
                cv.pad(r8_pad_small, R8_PAD_SMALL_W, R8_PAD_SMALL_H, w / 2 - R8_PAD_SMALL_W, 124, 2);
            break;
        case IT_SETTINGS:
        {
            // three sliders with their knobs in the light-line colours
            const int s = big ? 2 : 4, x0 = big ? 130 : 8, y0 = big ? 48 : 118; // inside S2's view (hero x < 220, y 28 to 88)
            for (int k = 0; k < 3; k++)
            {
                int y = y0 + k * 9 * s;
                cv.fill(x0, y, x0 + 36 * s, y + s - 1, LATTE);
                int kx = x0 + (k == 0 ? 8 : (k == 1 ? 26 : 16)) * s;
                cv.fill(kx - 2 * s, y - 2 * s, kx + 2 * s, y + 2 * s, LL[k * 3 + 1]);
            }
            break;
        }
        case IT_BROWSE:
        {
            // an SD card: latte, the corner cut, the contacts in gold
            const int s = big ? 2 : 4, x0 = big ? 150 : 40, y0 = big ? 32 : 106;
            for (int y = 0; y < 26 * s; y++)
            {
                int cut = y < 6 * s ? 6 * s - y : 0;
                cv.fill(x0 + cut, y0 + y, x0 + 20 * s, y0 + y, LATTE);
            }
            for (int k = 0; k < 4; k++)
                cv.fill(x0 + (5 + k * 4) * s, y0 + 2 * s, x0 + (6 + k * 4) * s, y0 + 6 * s, GOLD);
            cv.text("SD", x0 + 5 * s, y0 + 13 * s, CHOC, s);
            break;
        }
        case IT_CREDITS:
        {
            // a credits roll: centred lines of names in silk, the heading lines in gold
            const int s = big ? 2 : 4, cx = big ? 140 : w / 2, y0 = big ? 42 : 104;
            static const uint8_t LEN[6] = {14, 22, 18, 10, 20, 16};
            for (int k = 0; k < 6; k++)
            {
                const int hw = LEN[k] * s / 2, y = y0 + k * 4 * s;
                cv.fill(cx - hw, y, cx + hw, y + s - 1, (k == 0 || k == 3) ? GOLD : SILK);
            }
            break;
        }
        case IT_BOOK:
        {
            // a book bound in cloth, its title on it (stream.py book_cover)
            const Book *bk = bookOf(it);
            C3 cloth, inkc;
            bookCloth(bk, cloth, inkc);
            // standing in the part of the hero that both layouts show (S1 x >= 64, S2 the
            // rows 14..130 from x 100, under the top bar)
            const int bx = 134, by = 38, bw = 72, bh = 92;
            cv.fill(bx + 4, by + 4, bx + bw + 3, by + bh + 3, mix(BLACK, CHOC, 60)); // its shadow
            cv.fill(bx, by, bx + bw - 1, by + bh - 1, cloth);
            cv.fill(bx, by, bx + 2, by + bh - 1, mix(cloth, BLACK, 70)); // the spine
            cv.wrapped(bk ? bk->title : "", bx + 8, by + 10, 9, 4, 10, inkc);
            if (bk && bk->author[0])
                cv.wrapped(bk->author, bx + 8, by + bh - 30, 9, 2, 9, mix(inkc, cloth, 70));
            cv.fill(bx + 8, by + bh - 9, bx + 30, by + bh - 8, inkc);
            cv.fill(bx + 34, by + bh - 9, bx + bw - 8, by + bh - 8, mix(inkc, cloth, 110));
            break;
        }
        case IT_MUSIC:
        {
            // a note
            const int s = big ? 3 : 4, x0 = big ? 120 : 44, y0 = big ? 30 : 124;
            if (foot > y0 - 8)
                break; // a long title: no room for it
            cv.fill(x0 + 8 * s, y0, x0 + 9 * s, y0 + 16 * s, LATTE);
            cv.fill(x0 + 9 * s, y0, x0 + 14 * s, y0 + 2 * s, LATTE);
            cv.fill(x0 + 3 * s, y0 + 14 * s, x0 + 9 * s, y0 + 19 * s, LATTE);
            break;
        }
        default:
        {
            if (!big)
            {
                if (foot < h - 36)
                    cv.speedlines(8, h - 28, w - 16, 4, (uint32_t)itemKey(it));
                break;
            }
            // a game without pictures: its initials, large
            char ini[3] = {0, 0, 0};
            int gi = gameOf(it), n = 0;
            const char *t = gi >= 0 ? s_games[gi].sortKey : "";
            bool start = true;
            for (; *t && n < 2; t++)
            {
                bool al = (*t >= 'A' && *t <= 'Z') || (*t >= '0' && *t <= '9');
                if (al && start)
                    ini[n++] = *t;
                start = *t == '!';
            }
            const int s = 6, tw = (n * 6 - 1) * s;
            cv.text(ini, w - tw - 60, 40, LATTE, s);
            break;
        }
        }
    }

    // The cover of a thing without box art: a book in its cloth, else generate(). cv is a strip of
    // it, BOX_SRC_W x BOX_SRC_H like the box art, and is scaled down like it (wantBox). Returns
    // where a book's title ends (coverAuthor).
    static int drawCover(Canvas cv, const Item &it)
    {
        const Book *bk = bookOf(it);
        if (!bk)
        {
            generate(cv, it);
            return 0;
        }
        C3 cloth, ink;
        bookCloth(bk, cloth, ink);
        cv.fill(0, 0, BOX_SRC_W - 1, BOX_SRC_H - 1, cloth);
        cv.fill(0, 0, 3, BOX_SRC_H - 1, mix(cloth, BLACK, 70)); // the spine
        return cv.title(bk->title, 10, 12, 144, ink, false);
    }

    // A book's author at the foot of its finished cover, w x h, in the menu's letters: they stay
    // sharp in both sizes. foot: where the title ends, of h.
    static void coverAuthor(uint16_t *px, int w, int h, const Book *bk, int foot)
    {
        if (!bk)
            return;
        Canvas cv{px, w, h};
        C3 cloth, ink;
        bookCloth(bk, cloth, ink);
        static uint8_t e[48], lines[4 * 17]; // static: the menu's stack is small
        const int n = r8ui::encodeText(bk->author, e, sizeof(e));
        const int x = w / 16, cols = (w - 2 * x + 2) / 6;
        const int room = clampi((h - 6 - foot) / 10, 0, 4); // clear of the line that shows how much is read
        const int k = room ? r8ui::wrapText(e, n, cols, room, lines) : 0;
        const C3 quiet = mix(ink, cloth, 40);
        for (int i = 0; i < k; i++)
            cv.etext(lines + i * (cols + 1), (int)strlen((const char *)lines + i * (cols + 1)), x, h - 3 - (k - i) * 10, quiet, 1);
        if (k && k < room)
            cv.fill(x, h - 10 - k * 10, x + 24, h - 9 - k * 10, quiet);
    }

    // ------------------------------------------------------------------ pictures: loading
    static int heroSlotOf(int32_t key)
    {
        for (int k = 0; k < s_heroSlots; k++)
            if (s_hero[k].key == key)
                return k;
        return -1;
    }

    static int32_t s_focusKey = -1; // what has the focus (work()): its picture is never evicted

    static int freeHeroSlot()
    {
        int best = -1, oldest = 0x7FFFFFFF;
        for (int k = 0; k < s_heroSlots; k++)
        {
            if (k == s_heroCur || k == s_heroPrev || (s_job.key >= 0 && k == s_job.slot) ||
                (s_focusKey >= 0 && s_hero[k].key == s_focusKey))
                continue;
            if (s_hero[k].key < 0)
                return k;
            if (s_hero[k].lastUse < oldest)
                oldest = s_hero[k].lastUse, best = k;
        }
        return best;
    }

    // PROGRAMMA's small picture of a TV channel: its hero
    static void heroThumb(int slot, const Item &it)
    {
        const int gi = gameOf(it);
        if (s_screen != SCR_GUIDE || gi < 0 || !s_games[gi].tv || s_thumbs.find(itemKey(it)) >= 0)
            return;
        const int t = s_thumbs.want(itemKey(it));
        boxDown(s_hero[slot].px, HERO_W, HERO_H, s_thumbs.at(t), GUIDE_W, GUIDE_H);
        s_thumbs.row[t] = Pics::DONE;
    }

    static void finishHero(int slot, const Item &it)
    {
        s_hero[slot].ready = true;
        heroThumb(slot, it);
    }

    // Start loading item it's hero into a slot
    static void startHero(const Item &it, bool thumbOnly)
    {
        int slot = freeHeroSlot();
        if (slot < 0)
            return;
        HeroSlot &h = s_hero[slot];
        h.key = itemKey(it);
        h.ready = false;
        h.lastUse = s_now;
        s_job = {h.key, slot, SRC_GEN, 0, 0, 0, 0, thumbOnly};
        int gi = gameOf(it);
        if (gi >= 0 && s_games[gi].state == ST_META)
            s_job.src = SRC_HERO; // try the files in order: hero, preview, box art
        if (it.kind == IT_BOOK)
            s_job.src = SRC_BOOK; // the plate of the part being read, the cover, the first plate
    }

    // A book's pictures (256 x 144 RGB555, raw or after a 4-byte size): k 0 the opening plate
    // of the part being read, 1 cover.555, 2 the first plate. False: there is no such picture.
    static bool bookPicture(const Book &b, int k, char *out, size_t cap)
    {
        const char *slug = poolStr(b.slug);
        if (k == 0 && b.place.valid && b.place.plate[0])
            snprintf(out, cap, "%s/%s/plates/%s.555", BOOKS_DIR, slug, b.place.plate);
        else if (k == 1 && b.hasCover)
            snprintf(out, cap, "%s/%s/cover.555", BOOKS_DIR, slug);
        else if (k == 2 && b.plate1[0])
            snprintf(out, cap, "%s/%s/plates/%s.555", BOOKS_DIR, slug, b.plate1);
        else
            return false;
        return true;
    }

    static Item s_jobItem;

    // One slice of the hero job; true when a file was read
    static bool heroSlice()
    {
        HeroJob &j = s_job;
        HeroSlot &h = s_hero[j.slot];
        const int gi = gameOf(s_jobItem);
        const uint32_t crc = gi >= 0 ? s_games[gi].crc : 0;
        if (j.src == SRC_HERO)
        {
            metaPath(crc, "images/hero", ".555");
            if (j.row == 0 && j.w == 0)
            {
                uint16_t wh[2];
                if (!readAt(s_sc->path, 0, wh, 4) || wh[0] != HERO_W || wh[1] != HERO_H)
                {
                    j.src = SRC_R8M;
                    return true;
                }
                j.w = HERO_W;
                s_games[gi].has |= HAS_HERO;
            }
            int rows = HERO_H - j.row < SLICE_ROWS ? HERO_H - j.row : SLICE_ROWS;
            if (!readAt(s_sc->path, 4 + (uint32_t)j.row * HERO_W * 2, h.px + j.row * HERO_W, rows * HERO_W * 2))
            {
                j.src = SRC_R8M, j.row = 0, j.w = 0;
                return true;
            }
            j.row += rows;
            if (j.row >= HERO_H)
            {
                finishHero(j.slot, s_jobItem);
                j.key = -1;
            }
            return true;
        }
        if (j.src == SRC_R8M)
        {
            // the preview's first frame (128 x 120), doubled, its middle 72 rows
            metaPath(crc, "video", ".r8m");
            if (j.w == 0)
            {
                uint8_t hdr[32];
                if (!readAt(s_sc->path, 0, hdr, 32) || memcmp(hdr, "R8M1", 4) != 0 || (hdr[4] | hdr[5] << 8) != 128 ||
                    (hdr[6] | hdr[7] << 8) != 120 || (hdr[8] | hdr[9] << 8) == 0)
                {
                    j.src = SRC_ART;
                    return true;
                }
                j.w = 128, j.h = 120;
                j.top = 32 + (hdr[14] | hdr[15] << 8) * (hdr[16] | hdr[17] << 8) * 2; // after the thumbnail
                s_games[gi].has |= HAS_R8M;
            }
            const int r0 = 24 + j.row, rows = 72 - j.row < 24 ? 72 - j.row : 24;
            if (!readAt(s_sc->path, j.top + (uint32_t)r0 * 128 * 2, s_stage + j.row * 128, rows * 128 * 2))
            {
                j.src = SRC_ART, j.row = 0, j.w = 0;
                return true;
            }
            j.row += rows;
            if (j.row >= 72)
            {
                for (int y = 0; y < HERO_H; y++)
                    for (int x = 0; x < HERO_W; x++)
                        h.px[y * HERO_W + x] = s_stage[(y >> 1) * 128 + (x >> 1)];
                finishHero(j.slot, s_jobItem);
                j.key = -1;
            }
            return true;
        }
        if (j.src == SRC_ART)
        {
            // the box art (160 wide), scaled to 256 wide, a band from its middle
            metaPath(crc, "images/160", ".555");
            if (j.w == 0)
            {
                uint16_t wh[2];
                if (!readAt(s_sc->path, 0, wh, 4) || wh[0] < 64 || wh[0] > 160 || wh[1] < 64 || wh[1] > 216)
                {
                    j.src = SRC_GEN;
                    return true;
                }
                j.w = wh[0], j.h = wh[1];
                const int need = HERO_H * j.w / HERO_W; // source rows for 144 screen rows
                j.top = clampi(j.h * 45 / 100 - need / 2, 0, j.h - need);
                s_games[gi].has |= HAS_ART;
            }
            const int need = HERO_H * j.w / HERO_W;
            const int rows = need - j.row < 32 ? need - j.row : 32;
            if (!readAt(s_sc->path, 4 + (uint32_t)(j.top + j.row) * j.w * 2, s_stage + j.row * j.w, rows * j.w * 2))
            {
                j.src = SRC_GEN;
                return true;
            }
            j.row += rows;
            if (j.row >= need)
            {
                for (int y = 0; y < HERO_H; y++)
                {
                    const uint16_t *src = s_stage + (y * need / HERO_H) * j.w;
                    for (int x = 0; x < HERO_W; x++)
                        h.px[y * HERO_W + x] = src[x * j.w / HERO_W];
                }
                finishHero(j.slot, s_jobItem);
                j.key = -1;
            }
            return true;
        }
        if (j.src == SRC_BOOK)
        {
            // j.top: the picture tried (bookPicture), j.h: where its pixels start in the file
            const Book *bk = bookOf(s_jobItem);
            while (bk && j.top < 3 && !bookPicture(*bk, j.top, s_sc->path, sizeof(s_sc->path)))
                j.top++;
            if (bk && j.top < 3)
            {
                if (j.w == 0)
                {
                    if (f_stat(s_sc->path, &s_sc->fno) != FR_OK ||
                        (s_sc->fno.fsize != (FSIZE_t)HERO_W * HERO_H * 2 && s_sc->fno.fsize != (FSIZE_t)HERO_W * HERO_H * 2 + 4))
                    {
                        j.top++;
                        return true;
                    }
                    j.w = HERO_W;
                    j.h = s_sc->fno.fsize == (FSIZE_t)HERO_W * HERO_H * 2 ? 0 : 4;
                    j.row = 0;
                }
                int rows = HERO_H - j.row < SLICE_ROWS ? HERO_H - j.row : SLICE_ROWS;
                if (!readAt(s_sc->path, j.h + (uint32_t)j.row * HERO_W * 2, h.px + j.row * HERO_W, rows * HERO_W * 2))
                {
                    j.top++, j.w = 0, j.row = 0;
                    return true;
                }
                j.row += rows;
                if (j.row >= HERO_H)
                {
                    finishHero(j.slot, s_jobItem);
                    j.key = -1;
                }
                return true;
            }
        }
        generate(Canvas{h.px, HERO_W, HERO_H}, s_jobItem);
        finishHero(j.slot, s_jobItem);
        j.key = -1;
        return true;
    }

    // A card's picture has its own key
    static int32_t boxKey(const Item &it)
    {
        // SĀC ŠEIT and KONSOLE's have their names on them: one for each language
        const bool named = it.kind != IT_GAME && it.kind != IT_BOOK && it.kind != IT_MUSIC;
        return itemKey(it) + 2 + (named ? 8 * r8lang::current : 0);
    }
    // A card's picture, BOX_ROWS rows of it a slice (9.6 KB, the scratch's io buffer): the box art
    // from its file, or the cover drawn. Each strip goes into s_thumbs at 1/2 and with focus into
    // s_focus at 3/5, so a card that wants both is read once. True when work was done.
    static bool wantBox(const Item &it, bool focus)
    {
        const int gi = gameOf(it);
        if (gi >= 0 && !known(gi))
            return identify(gi);
        const int32_t key = boxKey(it);
        const int t = s_thumbs.want(key), f = focus ? s_focus.want(key) : -1;
        const int tr = s_thumbs.row[t], fr = f >= 0 ? s_focus.row[f] : (int)Pics::DONE;
        const int row = tr < fr ? tr : fr; // the size that is behind
        if (row == Pics::DONE)
            return false;
        const int rows = BOX_SRC_H - row < BOX_ROWS ? BOX_SRC_H - row : BOX_ROWS;
        uint16_t *src = (uint16_t *)s_sc->io;
        int foot = 0;
        if (gi < 0 || s_games[gi].boxNone || s_games[gi].state != ST_META)
            foot = drawCover(Canvas{src, BOX_SRC_W, rows, row}, it);
        else
        {
            Game &g = s_games[gi];
            uint16_t wh[2];
            metaPath(g.crc, "images/160", ".555");
            if (!g.boxW && readAt(s_sc->path, 0, wh, 4) && wh[0] >= 64 && wh[0] <= BOX_SRC_W && wh[1] >= 64 && wh[1] <= 240)
                g.boxW = (uint8_t)wh[0], g.boxH = (uint8_t)(wh[1] < BOX_SRC_H ? wh[1] : BOX_SRC_H);
            // art of another size (the upstream packs': 116 x 160) is stretched to 160 x 216: read
            // into the buffer's end, spread from its start (never past what is still to be read)
            const int w = g.boxW, h = g.boxH, y0 = row * h / BOX_SRC_H, n = (row + rows - 1) * h / BOX_SRC_H - y0 + 1;
            uint16_t *raw = src + rows * BOX_SRC_W - n * w;
            const bool ok = w && readAt(s_sc->path, 4 + (uint32_t)y0 * w * 2, raw, n * w * 2);
            if (ok && raw != src)
                for (int y = 0; y < rows; y++)
                    for (int x = 0; x < BOX_SRC_W; x++)
                        src[y * BOX_SRC_W + x] = raw[((row + y) * h / BOX_SRC_H - y0) * w + x * w / BOX_SRC_W];
            if (!ok)
            {
                s_games[gi].boxNone = true; // its cover is drawn, from the top
                s_thumbs.row[t] = 0;
                if (f >= 0)
                    s_focus.row[f] = 0;
                return true;
            }
        }
        const bool last = row + rows >= BOX_SRC_H;
        const uint8_t next = last ? Pics::DONE : (uint8_t)(row + rows);
        if (tr == row)
        {
            boxDown(src, BOX_SRC_W, rows, s_thumbs.at(t) + row / 2 * GAME_TW, GAME_TW, rows / 2);
            if (last)
                coverAuthor(s_thumbs.at(t), GAME_TW, GAME_TH, bookOf(it), foot / 2);
            s_thumbs.row[t] = next;
        }
        if (fr == row)
        {
            down53(src, BOX_SRC_W, rows / 5 * 5, s_focus.at(f) + row * 3 / 5 * FOCUS_TW);
            if (last)
                coverAuthor(s_focus.at(f), FOCUS_TW, FOCUS_TH, bookOf(it), foot * 3 / 5);
            s_focus.row[f] = next;
        }
        return true;
    }

    // Make sure item it has its hero (thumbOnly: PROGRAMMA's small picture, made from it).
    // True when work was done.
    static bool wantHero(const Item &it, bool thumbOnly)
    {
        int32_t key = itemKey(it);
        int slot = heroSlotOf(key);
        if (slot >= 0 && s_hero[slot].ready)
        {
            s_hero[slot].lastUse = s_now;
            heroThumb(slot, it); // its small picture may have been given up
            return false;
        }
        if (thumbOnly && s_thumbs.ready(key) >= 0)
            return false;
        int gi = gameOf(it);
        if (gi >= 0 && !known(gi))
            return identify(gi);
        if (s_job.key >= 0 && s_job.key != key)
        {
            if (s_job.thumbOnly && !thumbOnly)
                s_hero[s_job.slot].key = -1, s_job.key = -1; // the focus wins
            else
                return heroSlice();
        }
        if (s_job.key < 0)
        {
            s_jobItem = it;
            startHero(it, thumbOnly);
            if (s_job.key < 0)
                return false;
        }
        return heroSlice();
    }

    // ------------------------------------------------------------------ text layout
    static int enc(const char *utf8, uint8_t *out, int cap)
    {
        int n = r8ui::encodeText(utf8, out, cap - 1);
        out[n] = 0;
        return n;
    }

    static int wrapInto(const char *utf8, uint8_t *lines, int stride, int cols, int maxLines)
    {
        static uint8_t e[256]; // static: the menu runs on a 3 KB stack
        int n = r8ui::encodeText(utf8, e, sizeof(e));
        static uint8_t tmp[8 * 41];
        if (maxLines > 8)
            maxLines = 8;
        int k = r8ui::wrapText(e, n, cols, maxLines, tmp);
        for (int i = 0; i < k; i++)
            memcpy(lines + i * stride, tmp + i * (cols + 1), cols + 1);
        return k;
    }

    static const char *modeWord(uint8_t m)
    {
        if (m & MD_VERSUS)
            return r8lang::T(r8lang::HM_MD_VERSUS);
        if (m & MD_COOP)
            return r8lang::T(r8lang::HM_MD_COOP);
        if (m & MD_TURNS)
            return r8lang::T(r8lang::HM_MD_TURNS);
        if (m & MD_CPU)
            return r8lang::T(r8lang::HM_MD_CPU);
        return nullptr;
    }

    static int ewidth(const uint8_t *s, int scale = 1)
    {
        int n = (int)strlen((const char *)s);
        return n ? (n * 6 - 1) * scale : 0;
    }

    // Cut an encoded line to w pixels (1x), ending it with "..." when it had to be cut.
    static void cutLine(uint8_t *s, int w)
    {
        int n = (int)strlen((const char *)s);
        const int fit = (w + 1) / 6;
        if (n <= fit)
            return;
        if (fit < 4)
        {
            s[fit > 0 ? fit : 0] = 0;
            return;
        }
        uint8_t dot[2];
        r8ui::encodeText(".", dot, sizeof(dot));
        n = fit - 3;
        while (n > 0 && s[n - 1] == ' ')
            n--;
        s[n] = s[n + 1] = s[n + 2] = dot[0];
        s[n + 3] = 0;
    }
    static const int HERO_TEXT_W = 292; // x 14 to 306

    static void heroReach()
    {
        // where each of the hero's lines ends, as heroText draws them
        HeroText &t = s_ht;
        // (the same steps as heroText; the ink of a lead or side ends where it ends)
        int x = 14 + ewidth(t.name, t.nameScale), end = x;
        x += 10;
        if (t.live)
        {
            const int bw = textWidth(r8lang::T(r8lang::TV_LIVE)) + 10;
            end = x + bw;
            x += bw + 8;
        }
        else if (t.padsMask >= 0)
        {
            end = x + 24;
            x += 26;
        }
        if (t.side[0])
            end = x + ewidth(t.side);
        t.nameEnd = end;
        t.descEnd = t.desc[0] ? 14 + ewidth(t.desc) : 0;
    }

    static void layoutHeroLines(const char *title, const char *side, const char *desc, bool bookSide, const char *sideMid,
                                const char *sideShort)
    {
        HeroText &t = s_ht;
        enc(title, t.name, sizeof(t.name));
        enc(side, t.side, sizeof(t.side));
        enc(desc, t.desc, sizeof(t.desc));
        cutLine(t.desc, HERO_TEXT_W);
        // what sits before the side text: the pad icons, or the TIEŠRAIDE badge
        int lead = 0;
        if (t.live)
            lead = textWidth(r8lang::T(r8lang::TV_LIVE)) + 10 + 8;
        else if (t.padsMask >= 0)
            lead = 26;
        const int sideW = t.side[0] ? ewidth(t.side) : 0;
        const int name2 = ewidth(t.name, 2);
        const int lead2 = lead ? 10 + lead : 0;
        // 1. the name 2x with everything beside it
        if (name2 + (lead || sideW ? 10 + lead + sideW : 0) <= HERO_TEXT_W)
        {
            t.nameScale = 2;
            return;
        }
        // 2. the name 2x; the side text gives way (a book's author and year open the
        // description line instead)
        if (name2 + lead2 <= HERO_TEXT_W)
        {
            t.nameScale = 2;
            // (not for a word or two of it)
            if (bookSide && t.side[0] && desc[0] && HERO_TEXT_W - sideW > 90)
            {
                static char both[160];
                snprintf(both, sizeof(both), "%s   %s", side, desc);
                enc(both, t.desc, sizeof(t.desc));
                cutLine(t.desc, HERO_TEXT_W);
            }
            else if (bookSide && t.side[0])
                memcpy(t.desc, t.side, sizeof(t.desc));
            t.side[0] = 0;
            // the shorter forms (players and mode, then players) when one still fits
            if (!bookSide)
            {
                const char *alts[2] = {sideMid, sideShort};
                for (const char *alt : alts)
                    if (alt && alt[0])
                    {
                        enc(alt, t.side, sizeof(t.side));
                        if (name2 + 10 + lead + ewidth(t.side) <= HERO_TEXT_W)
                            break;
                        t.side[0] = 0;
                    }
            }
            return;
        }
        // 3. the name 1x, keeping at least half the line; the side text is cut to the rest
        t.nameScale = 1;
        const int nameW = ewidth(t.name);
        int room = HERO_TEXT_W - nameW - 10 - lead;
        if (room < 60 && nameW > HERO_TEXT_W / 2)
        {
            cutLine(t.name, HERO_TEXT_W / 2);
            room = HERO_TEXT_W - ewidth(t.name) - 10 - lead;
        }
        if (room < 24)
            t.side[0] = 0;
        else
            cutLine(t.side, room);
    }

    static void layoutHero(const Item &it)
    {
        HeroText &t = s_ht;
        const int32_t key = itemKey(it);
        const int gi = gameOf(it);
        const bool full = gi < 0 || known(gi);
        if (t.key == key && t.lang == r8lang::current && (full || t.padsMask >= 0))
            return;
        memset(&t, 0, sizeof(t));
        t.key = full ? key : -2; // redo when the text arrives
        t.lang = r8lang::current;
        t.padsMask = -1;
        t.bookPer = -1;
        const char *title = "", *tag = "";
        static char buf[96];
        buf[0] = 0;
        static char sideBuf[96], sideMid[64], sideShort[32];
        sideBuf[0] = sideMid[0] = sideShort[0] = 0;
        const char *descSrc = nullptr; // the description line, when it is not the tagline
        switch (it.kind)
        {
        case IT_GAME:
        {
            const Game &g = s_games[gi];
            title = g.title;
            tag = g.tag[r8lang::current];
            if (g.tv)
            {
                // a TV channel: TIEŠRAIDE, no players or shelf
                t.live = true;
                enc(r8lang::T(r8lang::TV_ALL_DAY), t.info, sizeof(t.info));
                snprintf(sideBuf, sizeof(sideBuf), "%s", r8lang::T(r8lang::TV_ALL_DAY));
                enc(r8lang::T(r8lang::HM_SEC_TV), t.pageLabel, sizeof(t.pageLabel));
                break;
            }
            if (full && g.state == ST_META)
            {
                t.padsMask = g.pmax > 1 ? 3 : 1;
                int n = 0;
                const char *mw = g.pmax > 1 ? modeWord(g.modes & ~MD_CPU) : nullptr;
                if (!mw && (g.modes & MD_CPU))
                    mw = modeWord(MD_CPU);
                // the game page's line under the title, in words as beside the hero's name
                // (riga8-games #48): players, the mode, the year; the shelf when there is room
                if (g.pmax > 1)
                {
                    const bool alone = !g.modes || (g.modes & (MD_SOLO | MD_CPU));
                    char cnt[8];
                    snprintf(cnt, sizeof(cnt), alone ? "1-%d" : "%d", g.pmax);
                    n += snprintf(buf + n, sizeof(buf) - n, r8lang::T(r8lang::CB_N_PLAYERS), cnt);
                }
                if (mw)
                    n += snprintf(buf + n, sizeof(buf) - n, "%s%s", n ? "   " : "", mw);
                if (g.date)
                {
                    n += snprintf(buf + n, sizeof(buf) - n, "%s", n ? "   " : "");
                    char yr[8];
                    snprintf(yr, sizeof(yr), "%lu", (unsigned long)(g.date / 10000));
                    n += snprintf(buf + n, sizeof(buf) - n, r8lang::T(r8lang::HM_YEAR), yr);
                }
                if (g.shelf >= 0 && n + 3 + (int)strlen(r8lang::T(SHELF_LABELS[g.shelf])) <= 42)
                    n += snprintf(buf + n, sizeof(buf) - n, "%s%s", n ? "   " : "", r8lang::T(SHELF_LABELS[g.shelf]));
                enc(buf, t.info, sizeof(t.info));
            }
            if (full && g.state == ST_META)
            {
                // next to the name: the mode and the year (the row label names the shelf)
                int n = 0;
                const char *mw = g.pmax > 1 ? modeWord(g.modes & ~MD_CPU) : nullptr;
                if (!mw && (g.modes & MD_CPU))
                    mw = modeWord(MD_CPU);
                // how many play: "1-2" when it can also be played alone, "2" when it needs two
                // (riga8-games #23); one-player games have the one lit pad and no number
                // In words (riga8-games #48: "PRET 2026" read as nothing): "1-2 SPĒLĒTĀJI",
                // the mode, "2026. G."; what does not fit beside the name goes, the year first,
                // then the mode (sideMid, sideShort).
                if (g.pmax > 1)
                {
                    const bool alone = !g.modes || (g.modes & (MD_SOLO | MD_CPU));
                    char cnt[8];
                    snprintf(cnt, sizeof(cnt), alone ? "1-%d" : "%d", g.pmax);
                    n += snprintf(sideBuf + n, sizeof(sideBuf) - n, r8lang::T(r8lang::CB_N_PLAYERS), cnt);
                    snprintf(sideShort, sizeof(sideShort), "%s", sideBuf);
                }
                if (mw)
                    n += snprintf(sideBuf + n, sizeof(sideBuf) - n, "%s%s", n ? "   " : "", mw);
                snprintf(sideMid, sizeof(sideMid), "%s", sideBuf);
                if (g.date)
                {
                    n += snprintf(sideBuf + n, sizeof(sideBuf) - n, "%s", n ? "   " : "");
                    char yr[8];
                    snprintf(yr, sizeof(yr), "%lu", (unsigned long)(g.date / 10000));
                    n += snprintf(sideBuf + n, sizeof(sideBuf) - n, r8lang::T(r8lang::HM_YEAR), yr);
                }
            }
            char num[4];
            const char *leaf = strrchr(poolStr(g.file), '/');
            char dummy[8];
            prettyName(leaf ? leaf + 1 : poolStr(g.file), dummy, sizeof(dummy), num);
            char pl[40];
            if (g.tool)
                snprintf(pl, sizeof(pl), "%s", r8lang::T(r8lang::HM_SH_TOOLS)); // an app, not "SPĒLE NR."
            else if (num[0])
                snprintf(pl, sizeof(pl), r8lang::T(r8lang::HM_GAME_NO), num);
            else
                snprintf(pl, sizeof(pl), "%s", g.shelf >= 0 ? r8lang::T(SHELF_LABELS[g.shelf]) : r8lang::T(r8lang::HM_GAME));
            enc(pl, t.pageLabel, sizeof(t.pageLabel));
            break;
        }
        case IT_START_HERE:
            title = r8lang::T(r8lang::HM_START_HERE);
            tag = r8lang::T(r8lang::HM_START_HERE_TAG);
            break;
        case IT_SETTINGS:
            title = r8lang::T(r8lang::CB_MENU);
            tag = r8lang::T(r8lang::HM_SETTINGS_TAG);
            break;
        case IT_BROWSE:
            title = r8lang::T(r8lang::CB_SD_CARD);
            tag = r8lang::T(r8lang::HM_SD_CARD_TAG);
            break;
        case IT_CREDITS:
            title = r8lang::T(r8lang::CR_TITLE);
            tag = r8lang::T(r8lang::CR_TAG);
            break;
        case IT_MUSIC:
            title = s_songs[it.ref].title;
            tag = r8lang::T(r8lang::HM_SONG);
            break;
        case IT_BOOK:
        {
            const Book *bk = bookOf(it);
            if (!bk)
                break;
            title = bk->title;
            snprintf(buf, sizeof(buf), "%s%s%s", bk->author, bk->author[0] && bk->year[0] ? ", " : "", bk->year);
            tag = buf;
            static char inf[48];
            const r8read::Place &pl = bk->place;
            if (pl.valid && (pl.part < 0 || pl.permille >= 1000))
            {
                t.bookPer = 1000;
                snprintf(inf, sizeof(inf), "%s", r8lang::T(r8lang::RD_FINISHED));
            }
            else if (pl.valid && pl.permille > 0)
            {
                t.bookPer = pl.permille;
                char ch[24];
                snprintf(ch, sizeof(ch), r8lang::T(r8lang::RD_CHAPTER), pl.part + 1);
                snprintf(inf, sizeof(inf), "%d %%  %s", (pl.permille + 5) / 10, ch);
            }
            else
            {
                t.bookPer = -1;
                snprintf(inf, sizeof(inf), "%s", r8lang::T(bk->plate1[0] ? r8lang::RD_ILLUSTRATED : r8lang::RD_NEW_BOOK));
            }
            enc(inf, t.info, sizeof(t.info));
            // next to the name: author and year, and how far it is read
            if (t.bookPer > 0 && t.bookPer < 1000)
                snprintf(sideBuf, sizeof(sideBuf), "%s   %d %%", buf, (t.bookPer + 5) / 10);
            else
                snprintf(sideBuf, sizeof(sideBuf), "%s", buf);
            // the line: about the book, else where it stands (new, illustrated, finished)
            descSrc = bk->about[0] ? bk->about : inf;
            break;
        }
        }
        // S1: 2x title on up to two lines of 13, else 1x
        static uint8_t e[80]; // static, as in wrapInto
        int n = r8ui::encodeText(title, e, sizeof(e));
        static uint8_t tmp[4 * 28];
        int k = r8ui::wrapText(e, n, 13, 2, tmp);
        bool fits = true;
        {
            // does the whole title fit in two lines of 13?
            static uint8_t tmp3[3 * 28];
            fits = r8ui::wrapText(e, n, 13, 3, tmp3) <= 2;
        }
        if (fits)
        {
            t.titleScale = 2;
            t.nTitle = k;
            for (int i = 0; i < k; i++)
                memcpy(t.title[i], tmp + i * 14, 14);
        }
        else
        {
            t.titleScale = 1;
            t.nTitle = r8ui::wrapText(e, n, 26, 2, tmp);
            for (int i = 0; i < t.nTitle; i++)
                memcpy(t.title[i], tmp + i * 27, 27);
        }
        layoutHeroLines(title, sideBuf, descSrc ? descSrc : tag, it.kind == IT_BOOK, sideMid, sideShort);
        heroReach();
    }

    // ------------------------------------------------------------------ drawing: text
    // Encoded text at scale 1 or 2 with an optional shadow, blended by alpha
    static void etext(int y, const uint8_t *s, int x, int ty, C3 c, int scale = 1, int alpha = 256, bool shadow = true)
    {
        if (!s || alpha <= 0 || y < ty - 2 * scale || y >= ty + 11 * scale)
            return;
        for (int pass = shadow ? 0 : 1; pass < 2; pass++)
        {
            const int o = pass == 0 ? scale : 0;
            const int ry = y - ty - o;
            if (ry < -2 * scale || ry >= 10 * scale)
                continue;
            const int r = (ry + 4 * scale) / scale - 4;
            const C3 col = pass == 0 ? BLACK : c;
            const int a = pass == 0 ? alpha * 220 >> 8 : alpha;
            for (int i = 0; s[i]; i++)
            {
                uint8_t sl = r8ui::glyphSlice(s[i], r);
                int cx = x + o + i * 6 * scale - scale;
                for (int b = 0; sl; b++, sl >>= 1)
                    if (sl & 1)
                        for (int k = 0; k < scale; k++)
                        {
                            int px = cx + b * scale + k;
                            if (px >= 0 && px < W)
                            {
                                if (a >= 256)
                                    r8ui::R[px] = (uint8_t)col.r, r8ui::G[px] = (uint8_t)col.g, r8ui::B[px] = (uint8_t)col.b;
                                else
                                    blendPx(px, col, a);
                            }
                        }
            }
        }
    }

    static void utext(int y, const char *utf8, int x, int ty, C3 c, int scale = 1, int alpha = 256, bool shadow = true)
    {
        if (!utf8 || alpha <= 0 || y < ty - 2 * scale || y >= ty + 11 * scale)
            return;
        uint8_t e[64];
        enc(utf8, e, sizeof(e));
        etext(y, e, x, ty, c, scale, alpha, shadow);
    }


    static inline void put(int x, C3 c)
    {
        if (x >= 0 && x < W)
            r8ui::R[x] = (uint8_t)c.r, r8ui::G[x] = (uint8_t)c.g, r8ui::B[x] = (uint8_t)c.b;
    }

    // The light-line gradient between x0 and x1 on rows y0..y1, alpha blended
    static void lightBox(int y, int x0, int y0, int x1, int y1, int alpha = 256)
    {
        if (y < y0 || y > y1 || alpha <= 0)
            return;
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < W; x++)
        {
            C3 c = lightLine(x, x0, x1);
            if (alpha >= 256)
                put(x, c);
            else
                blendPx(x, c, alpha);
        }
    }

    // A ring of width 2 in the light line around x0..x1, y0..y1 (outside)
    static void ring(int y, int x0, int y0, int x1, int y1, int alpha = 256)
    {
        if (y < y0 - 2 || y > y1 + 2 || alpha <= 0)
            return;
        if (y < y0 || y > y1)
            lightBox(y, x0 - 2, y, x1 + 2, y, alpha);
        else
        {
            for (int k = 1; k <= 2; k++)
            {
                C3 l = lightLine(x0 - k, x0 - 2, x1 + 2), r = lightLine(x1 + k, x0 - 2, x1 + 2);
                if (x0 - k >= 0 && x0 - k < W)
                    blendPx(x0 - k, l, alpha);
                if (x1 + k >= 0 && x1 + k < W)
                    blendPx(x1 + k, r, alpha);
            }
        }
    }

    // A button as stream.py draws it: the light-line box when focused (text in mask black),
    // else a quiet outline. icon: the play triangle.
    static int buttonWidth(const char *label, bool icon)
    {
        return textWidth(label) + (icon ? 22 : 14);
    }
    static void button(int y, int x, int y0, const char *label, bool focus, bool icon, int w = 0, int alpha = 256)
    {
        if (y < y0 || y > y0 + 14 || alpha <= 0)
            return;
        if (!w)
            w = buttonWidth(label, icon);
        C3 fg = SILK;
        if (focus)
        {
            lightBox(y, x, y0, x + w, y0 + 14, alpha);
            fg = BLACK;
        }
        else
        {
            C3 edge = mix(SILK, BLACK, 115);
            if (y == y0 || y == y0 + 14)
                for (int xx = x; xx <= x + w; xx++)
                    if (xx >= 0 && xx < W)
                        blendPx(xx, edge, alpha);
            if (x >= 0 && x < W)
                blendPx(x, edge, alpha);
            if (x + w >= 0 && x + w < W)
                blendPx(x + w, edge, alpha);
        }
        int tx = x + 7;
        if (icon)
        {
            int r = y - (y0 + 4);
            if (r >= 0 && r <= 6)
            {
                int len = r <= 3 ? r + 1 : 7 - r;
                for (int k = 0; k < len; k++)
                    if (x + 7 + k < W)
                        blendPx(x + 7 + k, fg, alpha);
            }
            tx = x + 15;
        }
        utext(y, label, tx, y0 + 5, fg, 1, alpha, !focus);
    }

    // ------------------------------------------------------------------ drawing: the hero
    // The speedline dissolve (stream.py hero()): 5-row bands; left of each band's break the
    // picture shows only through dashes that shrink to the left.
    struct Band
    {
        uint8_t brk;
        uint8_t dash[32]; // bit x: x is in a dash
    };
    static const int N_BANDS = (HERO_H + 4) / 5;
    static Band s_bands[2][N_BANDS];
    static uint8_t s_scrim[W];   // under the text column
    static uint8_t s_tfade[H];   // under the top bar
    static uint8_t s_vfade[64];  // the hero's foot: by rows from the bottom
    static bool s_tablesMade = false;

    static void makeTables()
    {
        if (s_tablesMade)
            return;
        s_tablesMade = true;
        const int DISSOLVE[2] = {86, 110};
        for (int t = 0; t < 2; t++)
        {
            uint32_t seed = t ? 6 : 2;
            auto rnd = [&]() {
                seed = seed * 1664525u + 1013904223u;
                return (int)(seed >> 16) & 0xFFFF;
            };
            for (int b = 0; b < N_BANDS; b++)
            {
                Band &band = s_bands[t][b];
                memset(band.dash, 0, sizeof(band.dash));
                int brk = DISSOLVE[t] * (50 + rnd() * 40 / 65536) / 100; // 0.5 .. 0.9
                band.brk = (uint8_t)brk;
                int x = brk;
                while (x > 0)
                {
                    int tt = x * 256 / (brk ? brk : 1);
                    // 3 + 22 t^1.4 (t^1.4 ~ t*t^0.4: close enough with t*(t+128)/384)
                    int ln = 3 + 22 * (tt * (tt + 128) / 384) / 256 + rnd() % 5 - 2;
                    if (ln < 1)
                        ln = 1;
                    if (rnd() % 256 < 90 + 154 * tt / 256)
                        for (int k = x - ln; k < x; k++)
                            if (k >= 0)
                                band.dash[k >> 3] |= (uint8_t)(1 << (k & 7));
                    x -= ln + 3 + 4 * (256 - tt) / 256;
                }
            }
        }
        for (int x = 0; x < W; x++)
        {
            int t = clampi((x - 130) * 256 / 120, 0, 256);
            int s = t * t / 256 * (768 - 2 * t) / 256; // smoothstep
            s_scrim[x] = (uint8_t)clampi(66 + 190 * s / 256, 0, 255);
        }
        for (int y = 0; y < H; y++)
        {
            int t = clampi((y - 6) * 256 / 34, 0, 256);
            int t15 = t * t / 256;
            t15 = (t15 + t) / 2; // ~ t^1.5
            s_tfade[y] = (uint8_t)clampi(51 + 205 * t15 / 256, 0, 255);
        }
        for (int d = 0; d < 64; d++)
        {
            int t = clampi(d * 256 / 48, 0, 256);
            int t16 = t * t / 256;
            t16 = (t16 * 3 + t) / 4; // ~ t^1.6
            s_vfade[d] = (uint8_t)clampi(t16, 0, 255);
        }
    }

    // The hero's text lines (heroText) and how far the picture under them is darkened
    static const int NAME_Y = 29, DESC_Y = 51, HERO_BTN_Y = 63, TICKER_Y = DESC_Y - 2;
    // Under the hero's two lines the picture is kept to this share of its brightness, as far as
    // the line's ink reaches and then over a soft 20 px edge, so light lettering in a picture
    // (SKAŅU DARBNĪCA's) never reads through the title (riga8-games #18). Elsewhere the
    // picture is as before.
    static const int TEXT_SCRIM = 48; // of 256
    static int textReach(int y)
    {
        const HeroText &t = s_ht;
        int reach = -1;
        if (y >= NAME_Y - 6 && y < NAME_Y + 21)
            reach = t.nameEnd;
        if (y >= DESC_Y - 3 && y < DESC_Y + 11 && t.descEnd > reach)
            reach = t.descEnd;
        return reach;
    }

    // Hero picture row: slot's picture at x0, h rows tall from source row srcTop, alpha a
    static void heroRow(int y, int slot, int x0, int h, int srcTop, int a, int table)
    {
        if (slot < 0 || a <= 0 || y >= h || !s_hero[slot].ready)
            return;
        int sy = y + srcTop;
        if (sy < 0 || sy >= HERO_H)
            return;
        // the foot fades out over 48 rows, in the rows' low strip over 28
        const int foot = table ? 48 : clampi(28 + (h - 64) * 20 / 32, 28, 48), fromBottom = (h - y) * 48 / foot;
        int rowA = fromBottom >= 48 ? 256 : s_vfade[fromBottom];
        rowA = rowA * s_tfade[y] >> 8;
        // over the ground: the picture scaled towards black by its own alpha; a cross-fade
        // over the old picture blends by a
        const bool direct = a >= 256 || s_heroPrevA <= 0 || slot == s_heroPrev;
        if (direct)
            rowA = rowA * a >> 8;
        if (rowA <= 0)
            return;
        // the home's text lines: darken the picture under them (the page has its own layout)
        const int reach = table == 0 && s_nRows ? textReach(y) : -1;
        const Band &band = s_bands[table][sy / 5];
        const bool onBar = (sy % 5) < 3;
        const int brk = band.brk;
        const uint16_t *src = s_hero[slot].px + sy * HERO_W;
        const C3 bk = BLACK;
        for (int x = 0; x < HERO_W; x++)
        {
            const int X = x0 + x;
            if (X >= W)
                break;
            if (X < 0)
                continue;
            int da;
            if (x >= brk)
                da = 256;
            else if (onBar && (band.dash[x >> 3] & (1 << (x & 7))))
                da = 141 + 115 * x / (brk ? brk : 1);
            else
                continue;
            int aa = (da * s_scrim[X] >> 8) * rowA >> 8;
            if (reach >= 0 && X < reach + 20)
            {
                const int k = X <= reach ? TEXT_SCRIM : TEXT_SCRIM + (256 - TEXT_SCRIM) * (X - reach) / 20;
                aa = aa * k >> 8;
            }
            const uint16_t v = src[x];
            const int r = ((v >> 10) & 31) << 3, g = ((v >> 5) & 31) << 3, b = (v & 31) << 3;
            // over the ground (black): the picture's colour scaled towards mask black
            const int R = bk.r + (((r - bk.r) * aa) >> 8), G = bk.g + (((g - bk.g) * aa) >> 8), B = bk.b + (((b - bk.b) * aa) >> 8);
            if (direct)
                r8ui::R[X] = (uint8_t)R, r8ui::G[X] = (uint8_t)G, r8ui::B[X] = (uint8_t)B;
            else
                blendPx(X, {R, G, B}, a);
        }
    }

    // ------------------------------------------------------------------ drawing: the top bar
    static void topBar(int y, bool langFocus)
    {
        if (y >= 26)
            return;
        // the logo and LV | EN only: where you are is the gold tab on the focused row's label
        r8ui::logoRow(y, r8ui::LOGO_MENU, 8 + (s_lbump < 0 ? s_lbump / 2 : 0), 3, 256);
        // LV | EN: the language in use lit and underlined
        const int lx = 283 + s_lbump;
        for (int l = 0; l < 2; l++)
        {
            const int x0 = l ? lx + 19 : lx;
            const bool on = l == r8lang::current;
            utext(y, l ? "EN" : "LV", x0, 10, on ? SILK : DIM);
            if (on && y == 20)
                lightBox(y, x0, 20, x0 + 10, 20);
        }
        if (y >= 9 && y <= 17)
            put(lx + 14, DIM);
        if (langFocus)
            ring(y, lx - 4, 5, lx + 34, 22);
    }

    // ------------------------------------------------------------------ drawing: cards
    // The line round a card's picture: it sets a dark cover off from the ground
    static C3 cardEdge() { return mix(LATTE, BLACK, 150); }

    // A card: its picture in a 1 px frame. guide: a channel's small picture in PROGRAMMA
    static void cardPicture(int y, const Item &it, int x, int y0, int w, int h, int bright, C3 edge, bool guide = false)
    {
        const int pw = w - 2, ph = h - 2, px0 = x + 1, r = y - y0 - 1;
        const int xa = x < 0 ? 0 : x, xb = x + w < W ? x + w : W; // only the columns on the screen
        auto lit = [&](C3 c) { return C3{c.r * bright >> 8, c.g * bright >> 8, c.b * bright >> 8}; };
        edge = lit(edge);
        if (r < 0 || r >= ph)
        {
            for (int xx = xa; xx < xb; xx++)
                put(xx, edge);
            return;
        }
        put(x, edge), put(x + w - 1, edge);
        const int pa = xa > px0 ? xa : px0, pb = xb < px0 + pw ? xb : px0 + pw;
        const int32_t key = guide ? itemKey(it) : boxKey(it);
        const uint16_t *src = nullptr;
        int sw = guide ? GUIDE_W : GAME_TW, sh = guide ? GUIDE_H : GAME_TH, t = -1;
        if (!guide && pw > (GAME_TW + FOCUS_TW) / 2 && (t = s_focus.ready(key)) >= 0)
            src = s_focus.at(t), sw = FOCUS_TW, sh = FOCUS_TH; // the card in focus, once it is read
        else if ((t = s_thumbs.ready(key)) >= 0)
            src = s_thumbs.at(t);
        if (!src)
        {
            // still being read: a dark tile with a faint sweep
            const int sweep = (s_now * 3) % (pw + 60) - 30;
            for (int xx = pa; xx < pb; xx++)
            {
                const int d = xx - px0 < sweep ? sweep - (xx - px0) : (xx - px0) - sweep;
                put(xx, lit(d < 14 ? mix(CABLE, CHOC, 120 - d * 8) : CABLE));
            }
            const int line = (r - 10) / 12;
            if (!guide && it.kind == IT_GAME && r >= 10 && line < 4)
            {
                // a game's name, until its picture is there
                static uint8_t e[64], lines[4 * 14];
                const int n = r8ui::encodeText(s_games[it.ref].title, e, sizeof(e));
                if (line < r8ui::wrapText(e, n, 13, 4, lines))
                    etext(y, lines + line * 14, px0 + 2, y0 + 13 + line * 12, lit(SILK), 1, 256, false);
            }
            return;
        }
        // the picture's row, and its column in 16.16 steps: 1:1 when the card is at rest
        const int step = (sw << 16) / pw;
        int pos = (pa - px0) * step + step / 2;
        src += r * sh / ph * sw;
        // a TV channel looks live: a band of light rolling down it, in PROGRAMMA scanlines too
        const bool tv = it.kind == IT_GAME && s_games[it.ref].tv;
        const int level = guide && (r & 1) ? bright * 200 >> 8 : bright;
        uint8_t lut[32];
        for (int v = 0; v < 32; v++)
            lut[v] = (uint8_t)((v << 3 | v >> 2) * level >> 8);
        for (int xx = pa; xx < pb; xx++, pos += step)
        {
            const uint16_t v = src[pos >> 16];
            r8ui::R[xx] = lut[(v >> 10) & 31], r8ui::G[xx] = lut[(v >> 5) & 31], r8ui::B[xx] = lut[v & 31];
        }
        if (tv)
        {
            const int band = (s_now / 2 + (key >> 4)) % (ph + 24) - 12;
            const int d = r - band < 0 ? band - r : r - band;
            if (d < 6)
                for (int xx = pa; xx < pb; xx++)
                    blendPx(xx, lit(SILK), (6 - d) * 9);
            if (r >= ph - 7 && r <= ph - 4)
            {
                // the on-air dot at the foot, breathing in the light line's first colour
                const int ph8 = (s_now * 4) & 511;
                const int lvl = 120 + (ph8 < 256 ? ph8 : 511 - ph8) / 2;
                for (int xx = px0 + pw - 9; xx < px0 + pw - 5; xx++)
                    if (xx >= 0 && xx < W)
                        blendPx(xx, LL[0], lvl * bright >> 8);
            }
        }
        // a book's card: how much is read, along its foot
        const Book *bk = bookOf(it);
        if (bk && bk->place.valid && r >= ph - 3)
        {
            const int readX = px0 + pw * (bk->place.part < 0 ? 1000 : clampi(bk->place.permille, 0, 1000)) / 1000;
            for (int xx = pa; xx < pb; xx++)
                if (xx < readX)
                    put(xx, lit(lightLine(xx, px0, px0 + pw)));
                else
                    blendPx(xx, BLACK, 160);
        }
    }

    // ------------------------------------------------------------------ the home screen
    // The open row: the one in focus, the first with the focus on the hero
    static int openRow() { return focusRow() < 0 ? 0 : focusRow(); }
    static int rowLabelTarget(int r)
    {
        const bool hero = focusRow() < 0;
        const int o = openRow();
        const int y = hero ? S1_ROW_Y : S2_ROW_Y;
        if (r <= o)
            return y - (o - r) * 40; // gone under the hero
        int w, h;
        cardSize(hero ? 0 : 256, w, h);
        return y + CARD_DY + h + (hero ? 7 : 5) + (r - o - 1) * LABEL_PITCH;
    }

    static int rowFirstVisible(int r)
    {
        const RowDef &rd = s_rows[r];
        const int p = clampi(s_nav.pos[rd.kind], 0, rd.count - 1);
        // the focused card is the second on screen, until the row's end has come into view
        return clampi(p - 1, 0, rd.count > 3 ? rd.count - 3 : 0);
    }

    static const char *rowLabel(int kind)
    {
        using namespace r8lang;
        switch (kind)
        {
        case RK_CONTINUE: return T(s_nRecent || (s_nBooks && reading(s_books[s_bookOrder[0]])) ? HM_ROW_CONTINUE : HM_SEC_HOME);
        case RK_PICKS: return T(HM_ROW_PICKS);
        case RK_TWO: return T(HM_ROW_TWO);
        case RK_ALL: return T(HM_ROW_ALL);
        case RK_MUSIC: return T(HM_SEC_MUSIC);
        case RK_CONSOLE: return T(HM_ROW_CONSOLE);
        case RK_BOOKS: return T(HM_SEC_READING);
        case RK_TV: return T(TV_CHANNELS);
        case RK_TOOLS: return T(HM_SH_TOOLS);
        default: return T(SHELF_LABELS[kind - RK_SHELF0]);
        }
    }

    static void rowsRow(int y)
    {
        const int f = focusRow(), o = openRow();
        const int clip = (f < 0 ? S1_ROW_Y : S2_ROW_Y) - 3;
        if (y < clip)
            return; // the rows above the open one slide away under the hero
        // Each line belongs to one row, the last whose label starts at or above it: the rows
        // slide over one another, so drawing a change costs no more than a row at rest.
        int r = s_nRows - 1;
        while (r >= 0 && y < (s_view[s_rows[r].kind].y8 >> 8) + s_vbump - 3)
            r--;
        if (r < 0)
            return;
        const RowDef &rd = s_rows[r];
        const RowView &v = s_view[rd.kind];
        const int ly = (v.y8 >> 8) + s_vbump;
        if (y <= ly + 9)
        {
            // the label and how many cards the row has; the focused row's is a bookmark, a gold tab
            // from the left edge, and says which card has the focus
            const char *lab = rowLabel(rd.kind);
            const int lw = textWidth(lab);
            const C3 quiet = mix(SILK, BLACK, 60);
            char cnt[12];
            if (r == f)
            {
                const int tabR = ROW_X0 + lw + 5;
                for (int xx = 0; xx <= tabR + (y > ly + 2 ? ly + 9 - y : 6); xx++)
                    put(xx, GOLD);
                utext(y, lab, ROW_X0, ly, BLACK, 1, 256, false);
                snprintf(cnt, sizeof(cnt), "%d/%d", clampi(s_nav.pos[rd.kind], 0, rd.count - 1) + 1, rd.count);
                utext(y, cnt, tabR + 13, ly, quiet);
            }
            else
            {
                utext(y, lab, ROW_X0, ly, quiet);
                snprintf(cnt, sizeof(cnt), "%d", rd.count);
                utext(y, cnt, ROW_X0 + lw + 8, ly, DIM);
            }
            return;
        }
        int fw0, fh0, uw0, uh0;
        cardSize(256, fw0, fh0);
        cardSize(0, uw0, uh0);
        const int cy = ly + CARD_DY; // the focused card's top; the others stand at its middle
        if (y < cy - 2 || (r > o && y >= cy + (fh0 * v.open >> 8)) || (r < o && !v.open))
            return; // a row under the open one is its label only, one above it is gone
        const int fw = v.focusW, lift = (fh0 - uh0) / 2;
        const int shown = r == o ? 128 + v.open / 2 : v.open; // the row that opens comes up as the last one goes
        int x = ROW_X0 - (v.scroll8 >> 8) + v.bump;
        const int p = clampi(s_nav.pos[rd.kind], 0, rd.count - 1);
        for (int k = 0; k < rd.count && x <= W; k++)
        {
            // growth of card k: its distance from the eased focus, in this row's focus weight
            int d = k * 256 - v.fpos8;
            if (d < 0)
                d = -d;
            const int g = d >= 256 ? 0 : (256 - d) * fw >> 8;
            int w, h;
            cardSize(g, w, h);
            const int y0 = cy + (lift * (fw - g) >> 8);
            if (x + w >= 0 && y >= y0 && y < y0 + h)
            {
                // the more of a card is off the screen the dimmer it is: more this way
                const int off = x < 0 ? -x : (x + w > W ? x + w - W : 0);
                cardPicture(y, s_items[rd.first + k], x, y0, w, h, (224 + (32 * g >> 8) - off * 3 / 2) * shown >> 8, mix(cardEdge(), BLACK, g));
            }
            if (k == p && r == f)
                ring(y, x, y0, x + w - 1, y0 + h - 1, fw);
            x += w + CARD_GAP;
        }
    }

    // The focused channel's ticker (mockup 6): a chocolate band across the screen in place of the
    // description line. It opens with the description, which stands still for a moment, then runs
    // on to the left with the ticker's items, gold dots between them.
    static const char *focusTicker()
    {
        const Item *it = focusItem();
        const int ix = it && it->kind == IT_GAME && s_games[it->ref].tv ? s_games[it->ref].tvIx : -1;
        return ix >= 0 && s_tvText ? s_tvText[ix].ticker[r8lang::current] : "";
    }
    static void tickerRow(int y, int ty, int a)
    {
        if (y < ty || y >= ty + 12 || a <= 0)
            return;
        const char *src = focusTicker();
        static uint8_t e[320];
        static const char *last = nullptr;
        static int lastLang = -1, n = 0;
        if (src != last || lastLang != r8lang::current)
        {
            // the description, then the items: '|' becomes a gap with a gold dot (code 1)
            n = r8ui::encodeText(s_games[focusItem()->ref].tag[r8lang::current], e, 80);
            if (n)
                e[n++] = ' ', e[n++] = 1, e[n++] = ' ';
            const char *p = src;
            while (*p && n < (int)sizeof(e) - 8)
            {
                const char *bar = strchr(p, '|');
                char item[200];
                size_t L = bar ? (size_t)(bar - p) : strlen(p);
                if (L >= sizeof(item))
                    L = sizeof(item) - 1;
                memcpy(item, p, L);
                item[L] = 0;
                char *q = item;
                while (*q == ' ')
                    q++;
                n += r8ui::encodeText(q, e + n, (int)sizeof(e) - 8 - n);
                while (n > 0 && e[n - 1] == ' ')
                    n--;
                e[n++] = ' ', e[n++] = 1, e[n++] = ' ';
                p = bar ? bar + 1 : p + L;
            }
            last = src, lastLang = r8lang::current;
        }
        for (int x = 0; x < W; x++)
            blendPx(x, y == ty || y == ty + 11 ? mix(CHOC, LATTE, 90) : CHOC, a * 230 >> 8);
        const int span = n * 6, ran = s_now - s_focusAt > 90 ? (s_now - s_focusAt - 90) / 2 : 0; // 30 px a second
        const int r = y - ty - 3;
        for (int x0 = 14 - ran % span - (ran >= span ? span : 0); x0 < W; x0 += span)
            for (int i = 0, x = x0; i < n && x < W; i++, x += 6)
            {
                if (x < -6)
                    continue;
                if (e[i] == 1)
                {
                    if (r >= 3 && r <= 4)
                        for (int xx = x + 1; xx < x + 3; xx++)
                            if (xx >= 0 && xx < W)
                                blendPx(xx, GOLD, a);
                    continue;
                }
                uint8_t sl = r8ui::glyphSlice(e[i], r);
                for (int b = 0; sl; b++, sl >>= 1)
                    if ((sl & 1) && x + b - 1 >= 0 && x + b - 1 < W)
                        blendPx(x + b - 1, SILK, a);
            }
    }

    // The hero's text: two lines, the same with the focus on the hero (S1) and in the rows (S2).
    // S1 adds the two buttons under them; a TV channel in focus has its ticker for the second.
    static void heroText(int y)
    {
        if (!s_nRows)
            return; // still reading the catalog
        const HeroText &t = s_ht;
        const int a1 = clampi(2 * s_heroF - 256, 0, 256), a2 = 256 - s_heroF; // the buttons are gone before the row is there
        const C3 soft = mix(SILK, BLACK, 51);
        // from 4 px above the name: a 2x name's accents (Ā, Ē, Ī, Ū, Š...) sit up there
        if (y >= NAME_Y - 4 && y < DESC_Y + 12)
        {
            const bool ticker = focusTicker()[0] != 0;
            if (ticker)
                tickerRow(y, TICKER_Y, a2);
            int x = 14;
            if (t.nameScale == 2)
            {
                etext(y, t.name, x, NAME_Y, SILK, 2);
                x += ewidth(t.name, 2) + 10;
            }
            else
            {
                etext(y, t.name, x, NAME_Y + 5, SILK);
                x += ewidth(t.name) + 10;
            }
            const int sy = NAME_Y + 5; // 1x beside a 2x name: on its lower half
            if (t.live)
            {
                const char *lv = r8lang::T(r8lang::TV_LIVE);
                const int bw = textWidth(lv) + 10;
                if (y >= sy - 3 && y <= sy + 9)
                    for (int xx = x; xx < x + bw; xx++)
                        blendPx(xx, GOLD, 256);
                utext(y, lv, x + 5, sy, BLACK, 1, 256, false);
                x += bw + 8;
            }
            else if (t.padsMask >= 0)
            {
                padIcons(y, x, sy, t.padsMask);
                x += 26;
            }
            etext(y, t.side, x, sy, HALO);
            if (!ticker)
                etext(y, t.desc, 14, DESC_Y, soft);
        }
        if (a1 > 0 && y >= HERO_BTN_Y && y <= HERO_BTN_Y + 14)
        {
            const bool hf = s_nav.level == LV_HERO;
            const char *b0 = r8lang::T(r8lang::HM_PLAY), *b1 = r8lang::T(r8lang::HM_MORE);
            int x = 14 + s_heroBump;
            button(y, x, HERO_BTN_Y, b0, hf && s_nav.heroBtn == 0, true, 0, a1);
            x += buttonWidth(b0, true) + 6;
            button(y, x, HERO_BTN_Y, b1, hf && s_nav.heroBtn == 1, false, 0, a1);
        }
    }

    static void hints(int y)
    {
        if (y < HINT_Y)
            return;
        Hint h[3];
        int n = 0;
        using namespace r8lang;
        if (s_screen == SCR_HOME)
        {
            if (s_nav.level == LV_LANG)
            {
                h[n++] = {'A', T(HINT_CHANGE)};
                h[n++] = {'B', T(HINT_BACK)};
            }
            else if (s_nav.level == LV_HERO)
            {
                h[n++] = {'A', T(s_nav.heroBtn ? HM_MORE : HM_PLAY)};
                h[n++] = {'I', T(HM_PILL_MORE)};
            }
            else
            {
                const Item *it = focusItem();
                const bool tv = it && it->kind == IT_GAME && s_games[it->ref].tv;
                const bool book = it && it->kind == IT_BOOK;
                const bool game = it && it->kind == IT_GAME && !tv;
                const bool song = it && it->kind == IT_MUSIC;
                const char *leaf = strrchr(s_musicPlaying, '/'); // the whole name: "1.wav" is not "11.wav"
                const bool playing = song && leaf && strcmp(leaf + 1, poolStr(s_songs[it->ref].file)) == 0;
                h[n++] = {'A', T(tv ? TV_WATCH : (book ? RD_READ : (song ? (playing ? HM_STOP : HM_PLAY) : (game ? HM_PLAY : HM_OPEN))))};
                h[n++] = {'B', T(HINT_BACK)};
                if (game)
                    h[n++] = {'I', T(HM_PILL_MORE)};
                if (tv)
                    h[n++] = {'I', T(TV_PILL_GUIDE)};
                if (book)
                    h[n++] = {'I', T(RD_PILL_CONTENTS)};
            }
        }
        else if (s_screen == SCR_PAGE)
        {
            h[n++] = {'A', T(HINT_CHOOSE)};
            h[n++] = {'B', T(HINT_BACK)};
            h[n++] = {'S', T(HM_PILL_PLAY)};
        }
        else if (s_screen == SCR_PAD)
        {
            h[n++] = {'A', T(HM_GOT_IT)};
            h[n++] = {'B', T(HINT_BACK)};
        }
        else if (s_screen == SCR_GUIDE)
        {
            h[n++] = {'A', T(TV_WATCH)};
            h[n++] = {'B', T(HINT_BACK)};
        }
        hintBar(y, h, n, s_pads);
    }

    static void homeRow(int y)
    {
        // the hero: the old picture fading out under the new
        // the middle of the picture, where its subject is
        const int x0 = 64 + (36 * (256 - s_heroF) >> 8);
        const int hh = s_heroH, top = (HERO_H - hh) / 3;
        if (s_heroPrevA > 0)
            heroRow(y, s_heroPrev, x0, hh, top, s_heroPrevA, 0);
        heroRow(y, s_heroCur, x0, hh, top, s_heroCurA, 0);
        topBar(y, s_nav.level == LV_LANG);
        if (!s_nRows)
        {
            if (y >= 150 && y < 170)
                utext(y, r8lang::T(r8lang::HM_LOADING), ROW_X0, 158, DIM);
        }
        else if (y < HINT_Y)
            rowsRow(y);
        heroText(y);
        hints(y);
    }

    // ------------------------------------------------------------------ the game page
    static void loadPageText()
    {
        s_pageLines = 0;
        s_pageLang = r8lang::current;
        if (s_pageGame < 0 || !s_pageText)
            return;
        Game &g = s_games[s_pageGame];
        if (g.state != ST_META || !(g.has & HAS_TXT))
            return;
        metaPath(g.crc, "descr", ".txt");
        UINT got = 0;
        char *t = s_sc->txt;
        if (!readAt(s_sc->path, 0, t, TXT_MAX, &got))
            got = 0;
        t[got] = 0;
        char *v = s_sc->val;
        bool ok = (r8lang::current == r8lang::LV && tagText(t, "desc_lv", v, sizeof(s_sc->val))) ||
                  tagText(t, "desc", v, sizeof(s_sc->val)) || tagText(t, "desc_lv", v, sizeof(s_sc->val));
        if (!ok)
            return;
        // paragraph by paragraph, a blank line between them
        char *p = v;
        while (*p && s_pageLines < PAGE_LINES)
        {
            char *end = strstr(p, "\n\n");
            char *next = end ? end + 2 : p + strlen(p);
            if (end)
                *end = 0;
            for (char *q = p; *q; q++)
                if (*q == '\n' || *q == '\r' || *q == '\t')
                    *q = ' ';
            while (*p == ' ')
                p++;
            if (*p)
            {
                if (s_pageLines)
                    s_pageText[s_pageLines++][0] = 0;
                int n = r8ui::encodeText(p, s_sc->enc, sizeof(s_sc->enc));
                int k = r8ui::wrapText(s_sc->enc, n, PAGE_COLS, PAGE_LINES - s_pageLines, s_sc->wrap);
                for (int i = 0; i < k && s_pageLines < PAGE_LINES; i++)
                    memcpy(s_pageText[s_pageLines++], s_sc->wrap + i * (PAGE_COLS + 1), PAGE_COLS + 1);
            }
            p = next;
            while (*p == '\n' || *p == '\r')
                p++;
        }
    }

    static void findSimilar()
    {
        s_nSimilar = 0;
        if (s_pageGame < 0 || s_games[s_pageGame].tool)
            return; // an app has no "similar games"
        const int sh = s_games[s_pageGame].shelf;
        for (int k = 0; k < s_nOrder && s_nSimilar < 8; k++)
        {
            int i = s_order[k];
            if (i != s_pageGame && sh >= 0 && s_games[i].shelf == sh)
                s_similar[s_nSimilar++] = i;
        }
        // fill with games of the same players count
        for (int k = 0; k < s_nOrder && s_nSimilar < 5; k++)
        {
            int i = s_order[k];
            bool dup = i == s_pageGame;
            for (int j = 0; j < s_nSimilar; j++)
                dup |= s_similar[j] == i;
            if (!dup && s_games[i].state == ST_META && forTwo(s_games[i]) == forTwo(s_games[s_pageGame]))
                s_similar[s_nSimilar++] = i;
        }
    }

    // how much wider than its label the first button is, when there is room for it
    static int s_pageWide = 40;
    static const int PAGE_DESC_Y = 110, PAGE_DESC_LINES = 4, PAGE_LINE_H = 11, PAGE_BTN_Y = 160;

    // The game's modes as buttons, the two-player ones first when two pads are in
    static void pageButtons()
    {
        const Game &g = s_games[s_pageGame];
        const bool two = (s_pads & 3) == 3;
        struct Cand
        {
            uint8_t bit;
            int8_t mode;
            r8lang::Id label;
        };
        static const Cand TWO[] = {{MD_VERSUS, R8INFO_MODE_VERSUS, r8lang::PG_MODE_VERSUS},
                                   {MD_COOP, R8INFO_MODE_COOP, r8lang::PG_MODE_COOP},
                                   {MD_TURNS, R8INFO_MODE_TURNS, r8lang::PG_MODE_TURNS}};
        static const Cand ONE[] = {{MD_SOLO, R8INFO_MODE_SOLO, r8lang::PG_MODE_SOLO},
                                   {MD_CPU, R8INFO_MODE_CPU, r8lang::PG_MODE_CPU}};
        s_nPageBtn = 0;
        auto add = [&](const Cand &c) {
            if (s_nPageBtn < 2 && (g.modes & c.bit))
            {
                // "SPĒLĒT" alone reads as the default: after a two-player button it says "VIENAM"
                const r8lang::Id lab = (c.mode == R8INFO_MODE_SOLO && s_nPageBtn > 0) ? r8lang::PG_MODE_SOLO2 : c.label;
                s_pageBtn[s_nPageBtn++] = {c.mode, (int16_t)lab};
            }
        };
        if (two)
        {
            for (auto &c : TWO)
                add(c);
            for (auto &c : ONE)
                add(c);
        }
        else
        {
            for (auto &c : ONE)
                add(c);
            for (auto &c : TWO)
                add(c);
        }
        if (s_nPageBtn == 0)
            s_pageBtn[s_nPageBtn++] = {R8INFO_MODE_NONE, (int16_t)r8lang::HM_PLAY}; // no modes known
        // both labels must fit with KĀ SPĒLĒT on the line (292 px): the first button gives up its
        // extra width, and only then the second one goes
        int w = 0;
        for (int k = 0; k < s_nPageBtn; k++)
            w += buttonWidth(r8lang::T((r8lang::Id)s_pageBtn[k].label), k == 0) + 6;
        w += buttonWidth(r8lang::T(r8lang::PG_HOW), false);
        s_pageWide = w + 40 <= 292 ? 40 : 0;
        if (w > 292 && s_nPageBtn > 1)
            s_nPageBtn = 1;
        s_pageBtn[s_nPageBtn++] = {-1, (int16_t)r8lang::PG_HOW};
    }

    // LĪDZĪGAS scrolls as a home row does (rowFirstVisible)
    static int simFirstVisible() { return clampi(s_pageFocus - s_nPageBtn - 1, 0, s_nSimilar > 3 ? s_nSimilar - 3 : 0); }

    static Action pagePlay(int mode)
    {
        r8lang::requestedMode = (uint8_t)(mode > 0 ? mode : 0);
        s_nav.lastGame = 0; // TURPINĀT opens on it (loadRecent)
        gamePath(s_pageGame, s_actionPath, sizeof(s_actionPath));
        return ACT_PLAY;
    }

    // With the focus in LĪDZĪGAS the page slides up until its cards stand whole above the hint
    // bar; the text over the buttons goes, and the game's name takes its place.
    static const int SIM_Y = PAGE_BTN_Y + 40, SIM_SHIFT = SIM_Y + BOX_H + 2 - (HINT_Y - 2);
    static void pageContent(int y);
    static void pageRow(int y)
    {
        const int sh = s_pageShift8 >> 8;
        heroRow(y, s_heroCur, 64, HERO_H - sh, sh, s_heroCurA, 1);
        topBar(y, false);
        if (y >= 26 && y < HINT_Y - 2)
            pageContent(y + sh);
        if (sh > SIM_SHIFT / 2)
            etext(y, s_ht.name, 14, PAGE_BTN_Y - SIM_SHIFT - 27, SILK, s_ht.nameScale, (sh * 2 - SIM_SHIFT) * 256 / SIM_SHIFT);
        hints(y);
    }

    static void pageContent(int y)
    {
        const HeroText &t = s_ht;
        const int sh = s_pageShift8 >> 8, ta = clampi(256 - sh * 512 / SIM_SHIFT, 0, 256);
        etext(y, t.pageLabel, 14, 36, GOLD, 1, ta);
        int ty = 52;
        // the title as in S1: 2x on up to two lines of 13, else 1x
        const int pitch = t.titleScale == 2 ? 20 : 11;
        for (int k = 0; k < t.nTitle; k++)
            etext(y, t.title[k], 14, ty + k * pitch, SILK, t.titleScale, ta);
        int iy = ty + t.nTitle * pitch + (t.titleScale == 2 ? 2 : 4);
        if (t.padsMask >= 0 && ta > 0)
        {
            padIcons(y, 14, iy, t.padsMask);
            etext(y, t.info, 40, iy, HALO, 1, ta);
        }
        // the description: four lines, scrolled (by itself after a while, or with UP / DOWN)
        const int wy0 = iy + 16 > PAGE_DESC_Y ? iy + 16 : PAGE_DESC_Y;
        const int wy1 = PAGE_BTN_Y - 6;
        if (y >= wy0 - 2 && y < wy1)
        {
            const int off = s_pageOff8 >> 8;
            int first = (y - wy0 + off - 10) / PAGE_LINE_H;
            if (first < 0)
                first = 0;
            for (int k = first; k < s_pageLines && k <= first + 2; k++)
            {
                int ly = wy0 + k * PAGE_LINE_H - off;
                int a = 256;
                if (ly < wy0)
                    a = clampi(256 - (wy0 - ly) * 40, 0, 256);
                if (ly + 9 > wy1)
                    a = clampi((wy1 - ly) * 30, 0, 256);
                if (y >= wy0 - 2) // with the accents of the first line
                    etext(y, s_pageText[k], 14, ly, mix(SILK, BLACK, 51), 1, a * ta >> 8);
            }
        }
        // buttons: the game's modes (the first one wide, with the play mark), KĀ SPĒLĒT
        if (y >= PAGE_BTN_Y && y <= PAGE_BTN_Y + 14)
        {
            int x = 14;
            for (int k = 0; k < s_nPageBtn; k++)
            {
                const char *lab = r8lang::T((r8lang::Id)s_pageBtn[k].label);
                const bool first = k == 0;
                const int w = buttonWidth(lab, first) + (first ? s_pageWide : 0);
                button(y, x + (s_pageFocus == k ? s_heroBump : 0), PAGE_BTN_Y, lab, s_pageFocus == k, first, first ? w : 0);
                x += w + 6;
            }
        }
        // LĪDZĪGAS: the label says there is more below; the cards come up with the page
        if (s_nSimilar && y >= SIM_Y - 14)
        {
            utext(y, r8lang::T(r8lang::HM_SIMILAR), ROW_X0, SIM_Y - 12, SILK);
            if (sh <= 0)
                return; // at rest nothing is drawn cut
            int x = ROW_X0 - (s_simScroll8 >> 8);
            for (int k = 0; k < s_nSimilar; k++, x += CARD_PITCH)
            {
                const bool f = s_pageFocus == s_nPageBtn + k;
                const int fx = x + (f ? s_heroBump : 0);
                if (y >= SIM_Y && y < SIM_Y + BOX_H && x < W && x + BOX_W > 0)
                    cardPicture(y, {IT_GAME, (uint16_t)s_similar[k]}, fx, SIM_Y, BOX_W, BOX_H, (f ? 256 : 224) * sh / SIM_SHIFT, f ? BLACK : cardEdge());
                if (f)
                    ring(y, fx, SIM_Y, fx + BOX_W - 1, SIM_Y + BOX_H - 1);
            }
        }
    }

    // ------------------------------------------------------------------ the controller page
    enum PadControl
    {
        PC_UP,
        PC_DOWN,
        PC_LEFT,
        PC_RIGHT,
        PC_A,
        PC_B,
        PC_SELECT,
        PC_START
    };
    static const int PAD_X = (W - R8_PAD_BIG_W) / 2, PAD_Y = 41;

    static void padPicRow(int y)
    {
        const int r = y - PAD_Y;
        if (r < 0 || r >= R8_PAD_BIG_H)
            return;
        const int stride = (R8_PAD_BIG_W + 1) / 2;
        const uint8_t *row = r8_pad_big + r * stride;
        for (int x = 0; x < R8_PAD_BIG_W; x++)
        {
            uint8_t v = row[x >> 1];
            v = (x & 1) ? v >> 4 : v & 15;
            if (!v)
                continue;
            uint32_t c = r8_pad_palette[v];
            C3 col = {(int)(c >> 16) & 255, (int)(c >> 8) & 255, (int)c & 255};
            // the D-pad's arm that is pressed lights in the light line
            if (v == R8_PAD_COL_CHOCOLATE)
            {
                const int dx = x - R8_PAD_BIG_DPAD_X, dy = r - R8_PAD_BIG_DPAD_Y;
                if (dx >= -18 && dx <= 18 && dy >= -18 && dy <= 18)
                {
                    int arm = -1;
                    if (dy < -5 && dx > -6 && dx < 6) arm = PC_UP;
                    else if (dy > 5 && dx > -6 && dx < 6) arm = PC_DOWN;
                    else if (dx < -5 && dy > -6 && dy < 6) arm = PC_LEFT;
                    else if (dx > 5 && dy > -6 && dy < 6) arm = PC_RIGHT;
                    if (arm >= 0 && s_padFlash[arm] > 0)
                        col = mix(col, LL[arm * 2], clampi(s_padFlash[arm] * 16, 0, 256));
                }
            }
            put(PAD_X + x, col);
        }
        // the IZVĒLE / SĀKT keys, the A / B caps and the words on the face block
        for (int k = 0; k < 2; k++)
        {
            const int cx = PAD_X + (k ? R8_PAD_BIG_START_X : R8_PAD_BIG_SELECT_X), cy = PAD_Y + R8_PAD_BIG_START_Y;
            const int fl = s_padFlash[k ? PC_START : PC_SELECT];
            if (y >= cy - 2 && y <= cy + 2)
            {
                int half = (y == cy - 2 || y == cy + 2) ? 4 : 5;
                C3 c = fl > 0 ? mix(SILK, LL[k ? 7 : 4], clampi(fl * 16, 0, 256)) : SILK;
                for (int x = cx - half; x <= cx + half; x++)
                    put(x, c);
            }
        }
        utext(y, r8lang::T(r8lang::PG_SELECT_KEY), PAD_X + R8_PAD_BIG_SELECT_X - 4 - textWidth(r8lang::T(r8lang::PG_SELECT_KEY)) / 2 - 10,
              PAD_Y + 59, LATTE, 1, 256, false);
        utext(y, r8lang::T(r8lang::PG_START_KEY), PAD_X + R8_PAD_BIG_START_X + 6, PAD_Y + 59, LATTE, 1, 256, false);
        for (int k = 0; k < 2; k++)
        {
            const int cx = PAD_X + (k ? R8_PAD_BIG_A_X : R8_PAD_BIG_B_X), cy = PAD_Y + (k ? R8_PAD_BIG_A_Y : R8_PAD_BIG_B_Y);
            const int fl = s_padFlash[k ? PC_A : PC_B];
            if (fl > 0)
            {
                // a light-line halo round the pressed cap
                int dy = y - cy;
                if (dy >= -8 && dy <= 8)
                    for (int x = cx - 8; x <= cx + 8; x++)
                    {
                        int dx = x - cx;
                        int d2 = dx * dx + dy * dy;
                        if (d2 <= 64 && d2 > 30)
                            blendPx(x, LL[k ? 7 : 2], clampi(fl * 16, 0, 256));
                    }
            }
            cap(y, cx - 5, cy - 5, k ? 'A' : 'B');
        }
    }

    static void padRow(int y)
    {
        topBar(y, false);
        padPicRow(y);
        // the legend: the controls as on the pad, and what they do
        const int LX = 26, LY = 149, LP = 12;
        struct Line
        {
            int ctl;
            r8lang::Id text;
        };
        static const Line LINES[] = {{PC_UP, r8lang::PG_DPAD}, {PC_B, r8lang::PG_B}, {PC_A, r8lang::PG_A},
                                     {PC_SELECT, r8lang::PG_SELECT}, {PC_START, r8lang::PG_START}};
        for (int k = 0; k < 5; k++)
        {
            const int ly = LY + k * LP;
            if (y < ly - 4 || y > ly + 10)
                continue;
            const Line &l = LINES[k];
            bool lit;
            if (l.ctl == PC_UP)
                lit = s_padFlash[PC_UP] > 0 || s_padFlash[PC_DOWN] > 0 || s_padFlash[PC_LEFT] > 0 || s_padFlash[PC_RIGHT] > 0;
            else
                lit = s_padFlash[l.ctl] > 0;
            if (lit && y >= ly - 3 && y <= ly + 9)
                lightBox(y, LX - 6, ly - 3, 300, ly + 9, 70);
            // the control's shape
            const int ix = LX;
            if (l.ctl == PC_UP)
            {
                // a small D-pad
                int r = y - (ly - 2);
                if (r >= 0 && r < 11)
                {
                    bool arm = r >= 4 && r <= 6;
                    for (int x = 0; x < 11; x++)
                        if (arm || (x >= 4 && x <= 6))
                            put(ix + x, CHOC);
                    put(ix + 5, arm ? LATTE : CHOC);
                }
            }
            else if (l.ctl == PC_A || l.ctl == PC_B)
                cap(y, ix, ly - 2, l.ctl == PC_A ? 'A' : 'B');
            else
            {
                int r = y - (ly + 1);
                if (r >= 0 && r < 5)
                    for (int x = (r == 0 || r == 4) ? 1 : 0; x < ((r == 0 || r == 4) ? 12 : 13); x++)
                        put(ix + x - 1, SILK);
            }
            const int tx = ix + 20;
            const char *word = l.ctl == PC_START ? r8lang::T(r8lang::PG_START_KEY) : (l.ctl == PC_SELECT ? r8lang::T(r8lang::PG_SELECT_KEY) : nullptr);
            int x = tx;
            if (word)
            {
                utext(y, word, x, ly, HALO);
                x += textWidth(word) + 8;
            }
            utext(y, r8lang::T(l.text), x, ly, lit ? SILK : mix(SILK, BLACK, 40));
        }
        // the pause combination, quieter
        utext(y, r8lang::T(r8lang::PG_PAUSE), LX, LY + 5 * LP + 2, GOLD);
        // the page's label, and the invitation to press
        utext(y, r8lang::T(r8lang::PG_TITLE), 14, 29, GOLD);
        utext(y, r8lang::T(r8lang::PG_TRY), W - 14 - textWidth(r8lang::T(r8lang::PG_TRY)), 29, DIM);
        hints(y);
    }

    // ------------------------------------------------------------------ PROGRAMMA (TV)
    // Every channel with what it shows (metadata `programme`), the focused one ringed; A watches
    // it, B goes back to the TV row.
    static void goScreen(Screen s);
    static void bump(int &v, int dir);
    static int s_guideFocus = 0;
    static int tvGame(int k) // the k-th channel (s_games index), -1 none
    {
        for (int i = 0; i < s_nGames; i++)
            if (s_games[i].tv && k-- == 0)
                return i;
        return -1;
    }
    // the first channel shown: the focused one stays in view, 4 blocks fit
    static int guideFirst() { return s_guideFocus > 3 ? s_guideFocus - 3 : 0; }
    static void guideRow(int y)
    {
        topBar(y, false);
        if (y >= 34 && y < 50)
            utext(y, r8lang::T(r8lang::TV_GUIDE), 14, 36, GOLD, 2);
        const int top = 60, block = 40;
        const int n = s_nTv;
        const int first = guideFirst();
        for (int k = first; k < n && k < first + 4; k++)
        {
            const int gi = tvGame(k);
            if (gi < 0)
                break;
            const Game &g = s_games[gi];
            const int by = top + (k - first) * block;
            if (y < by - 2 || y >= by + block - 4)
                continue;
            const bool f = k == s_guideFocus;
            // the channel's card, then its name and what is on
            Item it = {IT_GAME, (uint16_t)gi};
            if (y >= by && y < by + 34)
                cardPicture(y, it, 14, by, GUIDE_W + 2, GUIDE_H + 2, f ? 256 : 200, f ? BLACK : cardEdge(), true);
            if (f)
                ring(y, 14, by, 14 + 57, by + 33);
            utext(y, g.title, 82, by + 1, f ? SILK : mix(SILK, BLACK, 60), 1);
            const TvText *tt = g.tvIx >= 0 && s_tvText ? &s_tvText[g.tvIx] : nullptr;
            const char *prog = tt && tt->prog[r8lang::current][0] ? tt->prog[r8lang::current] : g.tag[r8lang::current];
            // the programme's items on up to two lines, '|' as a gap
            static char flat[260];
            size_t L = 0;
            for (const char *p = prog; *p && L < sizeof(flat) - 4; p++)
            {
                if (*p == '|')
                    flat[L++] = ' ', flat[L++] = '-', flat[L++] = ' ';
                else
                    flat[L++] = *p;
            }
            flat[L] = 0;
            static uint8_t e[270], lines[2 * 37];
            int ne = r8ui::encodeText(flat, e, sizeof(e));
            int nl = r8ui::wrapText(e, ne, 36, 2, lines);
            for (int i = 0; i < nl; i++)
                etext(y, lines + i * 37, 82, by + 13 + i * 10, f ? HALO : mix(HALO, BLACK, 90));
        }
        hints(y);
    }
    static Action inputGuide(uint32_t pushed)
    {
        if (pushed & (BTN_B | BTN_SELECT))
        {
            goScreen(SCR_HOME);
            return ACT_NONE;
        }
        if (pushed & BTN_UP) // the list wraps both ways
            s_guideFocus = s_guideFocus > 0 ? s_guideFocus - 1 : (s_nTv > 0 ? s_nTv - 1 : 0);
        else if (pushed & BTN_DOWN)
            s_guideFocus = s_guideFocus < s_nTv - 1 ? s_guideFocus + 1 : 0;
        else if (pushed & (BTN_A | BTN_START))
        {
            const int gi = tvGame(s_guideFocus);
            if (gi >= 0)
            {
                gamePath(gi, s_actionPath, sizeof(s_actionPath));
                return ACT_PLAY;
            }
        }
        return ACT_NONE;
    }

    // ------------------------------------------------------------------ the language choice
    static void langRow(int y)
    {
        fill(y, 0, W - 1, BLACK);
        r8ui::logoRow(y, r8ui::LOGO_BOOT, (W - r8ui::logoWidth(r8ui::LOGO_BOOT)) / 2, 22, 256);
        // the question in both languages, the one in focus first
        const int q = s_langFocus;
        textCentred(y, r8lang::T(r8lang::LG_QUESTION, q), W / 2, 96, SILK, 1, false);
        textCentred(y, r8lang::T(r8lang::LG_QUESTION, 1 - q), W / 2, 108, DIM, 1, false);
        for (int l = 0; l < 2; l++)
        {
            const char *name = r8lang::T(r8lang::LG_NAME, l);
            const int bw = 108, x = l ? W / 2 + 6 : W / 2 - 6 - bw, by = 134;
            if (y >= by && y <= by + 22)
            {
                const bool f = l == s_langFocus;
                if (f)
                    lightBox(y, x, by, x + bw, by + 22);
                else if (y == by || y == by + 22)
                    fill(y, x, x + bw, mix(SILK, BLACK, 115));
                else
                {
                    put(x, mix(SILK, BLACK, 115));
                    put(x + bw, mix(SILK, BLACK, 115));
                }
                textCentred(y, name, x + bw / 2 + 1, by + 8, f ? BLACK : SILK, 1, false);
                if (y == by + 18 && f)
                    for (int xx = x + bw / 2 - 6; xx <= x + bw / 2 + 6; xx++)
                        put(xx, BLACK);
            }
        }
        // the light line along the foot, as on the console's front
        if (y >= 186 && y <= 187)
            for (int i = 0; i < 8; i++)
                fill(y, 64 + i * 24, 64 + i * 24 + 20, LL[i]);
        if (y >= HINT_Y)
        {
            char a[40];
            snprintf(a, sizeof(a), "%s / %s", r8lang::T(r8lang::HINT_CHOOSE, 0), r8lang::T(r8lang::HINT_CHOOSE, 1));
            Hint h[1] = {{'A', a}};
            hintBar(y, h, 1, s_pads);
        }
    }

    // ------------------------------------------------------------------ public
    static void freeAll()
    {
        Frens::f_free(s_tvText);
        s_tvText = nullptr;
        Frens::f_free(s_sc);
        Frens::f_free(s_games);
        Frens::f_free(s_pool);
        Frens::f_free(s_items);
        Frens::f_free(s_songs);
        Frens::f_free(s_books);
        Frens::f_free(s_thumbs.px);
        Frens::f_free(s_focus.px);
        Frens::f_free(s_stage);
        Frens::f_free(s_pageText);
        for (auto &h : s_hero)
        {
            Frens::f_free(h.px);
            h.px = nullptr;
        }
        s_sc = nullptr;
        s_games = nullptr;
        s_pool = nullptr;
        s_items = nullptr;
        s_songs = nullptr;
        s_books = nullptr;
        s_thumbs.px = s_focus.px = nullptr;
        s_stage = nullptr;
        s_pageText = nullptr;
    }

    static size_t memoryNeeded()
    {
        return sizeof(Scratch) + sizeof(Game) * MAX_GAMES + NAME_POOL + sizeof(Item) * MAX_ITEMS + sizeof(Song) * MAX_MUSIC +
               sizeof(Book) * MAX_BOOKS + (size_t)(s_thumbs.n * s_thumbs.size + s_focus.n * s_focus.size) * 2 + STAGE_PX * 2 +
               PAGE_LINES * (PAGE_COLS + 1) + s_heroSlots * (size_t)(HERO_W * HERO_H) * 2;
    }

    // the last begin() failed for want of memory (not for want of games): menu.cpp restarts
    static bool s_noMemory = false;
    bool lastBeginNoMemory() { return s_noMemory; }

    bool begin(int padsMask, bool firstBoot)
    {
        if (s_active)
            return true;
        r8lang::requestedMode = R8INFO_MODE_NONE; // back home: the last game's mode is over
        {
            const bool small = Frens::psramSize() < 4u * 1024 * 1024;
            s_heroSlots = small ? 4 : HERO_SLOTS;
            s_thumbs.n = small ? 14 : THUMB_SLOTS;
            s_focus.n = small ? 3 : FOCUS_SLOTS;
        }
        // without PSRAM, malloc stops the console when it runs out: check first and leave the plain list
        if (!Frens::isPsramEnabled() && Frens::GetAvailableMemory() < memoryNeeded() + 64 * 1024)
        {
            printf("Home: %u bytes free, %u needed: the browser instead\n", Frens::GetAvailableMemory(), (unsigned)memoryNeeded());
            s_noMemory = true;
            return false;
        }
        s_sc = (Scratch *)Frens::f_tryMalloc(sizeof(Scratch));
        s_tvText = (TvText *)Frens::f_tryMalloc(sizeof(TvText) * MAX_TV);
        s_games = (Game *)Frens::f_tryMalloc(sizeof(Game) * MAX_GAMES);
        s_pool = (char *)Frens::f_tryMalloc(NAME_POOL);
        s_items = (Item *)Frens::f_tryMalloc(sizeof(Item) * MAX_ITEMS);
        s_songs = (Song *)Frens::f_tryMalloc(sizeof(Song) * MAX_MUSIC);
        s_books = (Book *)Frens::f_tryMalloc(sizeof(Book) * MAX_BOOKS);
        for (Pics *p : {&s_thumbs, &s_focus})
        {
            p->px = (uint16_t *)Frens::f_tryMalloc((size_t)p->n * p->size * 2);
            for (int k = 0; k < p->n; k++)
                p->key[k] = -1, p->use[k] = 0;
        }
        s_stage = (uint16_t *)Frens::f_tryMalloc(STAGE_PX * 2);
        s_pageText = (uint8_t(*)[PAGE_COLS + 1])Frens::f_tryMalloc(PAGE_LINES * (PAGE_COLS + 1));
        bool ok = s_sc && s_games && s_pool && s_items && s_songs && s_books && s_thumbs.px && s_focus.px && s_stage && s_pageText;
        for (int k = 0; k < HERO_SLOTS; k++)
        {
            HeroSlot &h = s_hero[k];
            if (k >= s_heroSlots)
            {
                h.px = nullptr;
                h.key = -1;
                h.ready = false;
                continue;
            }
            h.px = (uint16_t *)Frens::f_tryMalloc(HERO_W * HERO_H * 2);
            h.key = -1;
            h.ready = false;
            ok = ok && h.px;
        }
        s_noMemory = !ok;
        if (!ok)
        {
            freeAll();
            return false;
        }
        makeTables();
        s_nGames = s_nMain = 0;
        s_poolUsed = 0;
        s_nItems = s_nRows = s_nSongs = s_nRecent = 0;
        s_nBooks = s_bookHead = s_nTv = 0;
        s_haveRomDir = false;
        s_job.key = -1;
        s_crc.game = -1;
        s_heroCur = s_heroPrev = -1;
        s_heroCurA = s_heroPrevA = 0;
        s_heroWant = -1;
        s_ht.key = -3;
        s_idxDirty = false;
        s_catalogDone = false;
        s_builtWith = -1;
        s_beganAt = -1;
        s_featured = -1;
        s_pads = padsMask;
        s_firstBoot = firstBoot;
        s_placeTop = firstBoot;
        s_fade = 256;
        s_fadeDir = 0;
        s_pageGame = -1;
        // the listing at once: an empty folder means no home
        scanFolder();
        if (!s_nGames)
        {
            freeAll();
            return false;
        }
        s_scanPhase = 1;
        if (!s_nav.valid)
        {
            memset(&s_nav, 0, sizeof(s_nav));
            s_nav.valid = true;
            s_nav.level = firstBoot ? LV_ROWS : LV_HERO;
            s_nav.rowKind = RK_CONTINUE;
        }
        s_screen = firstBoot ? SCR_LANG : SCR_HOME;
        s_langFocus = r8lang::current;
        for (auto &v : s_view)
            v = {ROW_NEW, 0, 0, 0, 0, 0};
        s_heroF = s_nav.level == LV_ROWS ? 0 : 256;
        s_active = true;
        s_dirty = false;
        return true;
    }

    void end()
    {
        if (!s_active)
            return;
        // the focused items' keys, to find them after the next begin
        for (int r = 0; r < s_nRows; r++)
        {
            const RowDef &rd = s_rows[r];
            int p = clampi(s_nav.pos[rd.kind], 0, rd.count - 1);
            s_nav.key[rd.kind] = (uint32_t)itemKey(s_items[rd.first + p]);
        }
        if (r8read::active())
            r8read::close();
        s_readerBook = -1;
        if (s_screen == SCR_READER)
            s_screen = SCR_HOME;
        if (s_sc)
        {
            saveIndex();
            closeCached();
        }
        freeAll();
        s_active = false;
    }

    bool active() { return s_active; }

    void invalidate() { s_dirty = true; }

    const char *actionPath() { return s_actionPath; }

    void setMusicPlaying(const char *path)
    {
        snprintf(s_musicPlaying, sizeof(s_musicPlaying), "%s", path ? path : "");
    }

    // A TV channel that can be watched (its file was readable)
    static int tvChannels()
    {
        int n = 0;
        for (int i = s_nMain; i < s_nGames; i++)
            n += s_games[i].tv && s_games[i].state != ST_FAILED;
        return n;
    }

    bool idle(int frames)
    {
        if (s_screen == SCR_READER)
            return frames > READER_IDLE_FRAMES; // a page can be read for a while
        if (s_screen != SCR_LANG && tvChannels())
            return false; // the TV takes over instead (tvIdle)
        return frames > 60 * 120;
    }

    bool tvIdle(int frames)
    {
        if (!s_active || frames < TV_IDLE_FRAMES || s_screen == SCR_READER || s_screen == SCR_LANG || s_fadeDir)
            return false;
        const int n = tvChannels();
        if (!n)
            return false;
        static uint32_t seed = 0x9E3779B9u;
        seed = seed * 1664525u + 1013904223u + (uint32_t)s_now;
        int pick = (int)((seed >> 8) % (uint32_t)n);
        for (int i = s_nMain; i < s_nGames; i++)
            if (s_games[i].tv && s_games[i].state != ST_FAILED && pick-- == 0)
            {
                gamePath(i, s_actionPath, sizeof(s_actionPath));
                return true;
            }
        return false;
    }

    int ledProgress() { return s_active && s_screen == SCR_READER && r8read::active() ? r8read::ledProgress() : -1; }
    // The reader's frame would be the same as the last one: no need to draw it (riga8-games #22)
    bool frameStill()
    {
        // the fade the last frame was drawn at: the first one at full brightness is always drawn
        // (r8read::still() may still remember the same page from before the fade)
        static int lastFade = 0;
        const bool full = lastFade >= 256;
        lastFade = s_fade;
        return s_active && s_screen == SCR_READER && r8read::active() && !s_fadeDir && s_fade >= 256 && r8read::still() && full;
    }

    static void goScreen(Screen s)
    {
        if (s == s_screen)
            return;
        s_next = s;
        s_fadeDir = -1;
    }

    // ------------------------------------------------------------------ tick
    void tick(int frame, int padsMask)
    {
        s_now = frame;
        if (!s_active)
            return;
        if (padsMask != s_pads)
        {
            const bool wasTwo = (s_pads & 3) == 3;
            s_pads = padsMask;
            if (((padsMask & 3) == 3) != wasTwo && s_catalogDone)
                buildRows(); // the rows keep their order; DIVIEM's page buttons follow the pads
        }
        // rows: build when the catalog is complete, and while it fills (not under the user's
        // thumb: only when the texts known have grown and the focus has rested)
        if (s_scanPhase >= 5)
        {
            int withText = 0;
            for (int i = 0; i < s_nGames; i++)
                withText += known(i);
            // the first build waits for the catalog (a featured game that changes under the
            // eye looks broken), unless reading it takes long (no crc.idx yet: CRCs to compute)
            if (s_beganAt < 0)
                s_beganAt = frame;
            if (!s_nRows ? (s_catalogDone || frame - s_beganAt > 90)
                         : (withText != s_builtWith && (s_catalogDone || (frame - s_builtAt > 60 && frame - s_lastInput > 30))))
                buildRows();
        }
        // screen fades
        if (s_fadeDir < 0)
        {
            s_fade -= 52;
            if (s_fade <= 0)
            {
                s_fade = 0;
                s_screen = s_next;
                s_fadeDir = 1;
            }
        }
        else if (s_fadeDir > 0)
        {
            s_fade += 32;
            if (s_fade >= 256)
                s_fade = 256, s_fadeDir = 0;
        }
        // focus easing
        s_heroF = easeTo(s_heroF, s_nav.level == LV_ROWS ? 0 : 256, 4, 6);
        const int f = focusRow();
        // the picture is as tall as the hero's text; whole beside a row of one card, once it is that card's
        const bool lone = f >= 0 && s_rows[f].count == 1 && s_heroCur >= 0 && s_hero[s_heroCur].key == s_heroWant;
        s_heroH = easeTo(s_heroH, f < 0 ? 96 : (lone ? HERO_H : 64), 4, 2);
        for (int r = 0; r < s_nRows; r++)
        {
            const RowDef &rd = s_rows[r];
            RowView &v = s_view[rd.kind];
            if (v.y8 == ROW_NEW) // it comes up into its place, already at its card (back from a game)
            {
                v.y8 = (rowLabelTarget(r) + 16) * 256, v.open = r == openRow() ? 256 : 0;
                v.scroll8 = (rowFirstVisible(r) * CARD_PITCH) << 8;
                v.fpos8 = clampi(s_nav.pos[rd.kind], 0, rd.count - 1) << 8;
            }
            v.y8 = easeTo(v.y8, rowLabelTarget(r) * 256, 4, 256);
            v.open = easeTo(v.open, r == openRow() ? 256 : 0, 4, 2);
            // half the way each time: a held button (a card every 40 ms) never pushes the focus off the screen
            v.scroll8 = easeTo(v.scroll8, (rowFirstVisible(r) * CARD_PITCH) << 8, 2, 256);
            v.fpos8 = easeTo(v.fpos8, clampi(s_nav.pos[rd.kind], 0, rd.count - 1) << 8, 3, 16);
            v.focusW = easeTo(v.focusW, r == f ? 256 : 0, 3, 16);
            if (v.bump)
                v.bump = v.bump * 3 / 4;
        }
        s_vbump = s_vbump * 3 / 4;
        s_lbump = s_lbump * 3 / 4;
        s_heroBump = s_heroBump * 3 / 4;
        // the hero follows the focus
        const Item *it = nullptr;
        Item featured = {IT_GAME, (uint16_t)(s_featured < 0 ? 0 : s_featured)};
        if (s_screen == SCR_PAGE && s_pageGame >= 0)
            featured.ref = (uint16_t)s_pageGame, it = &featured;
        else if (s_nav.level == LV_ROWS)
            it = focusItem();
        else if (s_featured >= 0)
            it = &featured;
        if (it)
        {
            layoutHero(*it);
            const int32_t want = itemKey(*it);
            if (want != s_heroWant)
            {
                s_heroWant = want;
                s_focusAt = frame;
            }
            int slot = heroSlotOf(want);
            if (slot >= 0 && s_hero[slot].ready)
            {
                s_hero[slot].lastUse = frame;
                if (slot != s_heroCur)
                {
                    // the new picture fades in over the old
                    if (s_heroCurA > 0)
                        s_heroPrev = s_heroCur, s_heroPrevA = s_heroCurA;
                    s_heroCur = slot;
                    s_heroCurA = 0;
                }
            }
            else if (s_heroCur >= 0 && s_hero[s_heroCur].key != want && frame - s_focusAt > 8)
            {
                // still reading: the old picture goes, slowly
                s_heroPrev = s_heroCur, s_heroPrevA = s_heroCurA;
                s_heroCur = -1;
                s_heroCurA = 0;
            }
        }
        if (s_heroCur >= 0 && s_heroCurA < 256)
            s_heroCurA = clampi(s_heroCurA + 24, 0, 256);
        if (s_heroPrevA > 0)
        {
            s_heroPrevA = clampi(s_heroPrevA - (s_heroCur >= 0 ? 24 : 12), 0, 256);
            if (!s_heroPrevA)
                s_heroPrev = -1;
        }
        // the page's text
        if (s_screen == SCR_PAGE)
        {
            const int room = PAGE_BTN_Y - 6 - PAGE_DESC_Y;
            const int over = s_pageLines * PAGE_LINE_H - room;
            int maxOff = over > 0 ? over : 0;
            if (frame - s_pageInputAt > 240 && (frame & 7) == 0 && s_pageTarget < maxOff)
                s_pageTarget++;
            s_pageTarget = clampi(s_pageTarget, 0, maxOff);
            s_pageOff8 = easeTo(s_pageOff8, s_pageTarget << 8, 4, 64);
            const int nb = s_nPageBtn;
            s_simScroll8 = easeTo(s_simScroll8, (simFirstVisible() * CARD_PITCH) << 8, 2, 256);
            s_pageShift8 = easeTo(s_pageShift8, (s_pageFocus >= nb ? SIM_SHIFT : 0) << 8, 4, 256);
        }
        if (s_screen == SCR_READER && r8read::active())
            r8read::tick(frame);
        if (s_screen == SCR_PAD)
        {
            for (int k = 0; k < 8; k++)
                if (s_padFlash[k] > 0 && !(s_padHeld & (1u << k)))
                    s_padFlash[k]--;
        }
    }

    // ------------------------------------------------------------------ work
    // The pictures of row r's cards: the open row's on screen and one more on each side, those
    // that can have the focus next in its size too; another row's as it would open. True when
    // work was done.
    static bool wantRow(int r)
    {
        if (r < 0 || r >= s_nRows)
            return false;
        const RowDef &rd = s_rows[r];
        const bool open = r == openRow();
        const int first = rowFirstVisible(r), p = clampi(s_nav.pos[rd.kind], 0, rd.count - 1);
        auto want = [&](int k) {
            const Item &it = s_items[rd.first + k];
            return s_thumbs.ready(boxKey(it)) < 0 && wantBox(it, open && k >= p - 1 && k <= p + 1);
        };
        for (int k = first; k < first + (open ? 5 : 4) && k < rd.count; k++)
            if (want(k))
                return true;
        return open && first > 0 && want(first - 1); // it peeks in on the left
    }

    bool work()
    {
        if (!s_active)
            return false;
        // 1. crc.idx, the recent games, the songs
        if (s_scanPhase == 1)
        {
            loadIndex();
            s_scanPhase = 2;
            return true;
        }
        if (s_scanPhase == 2)
        {
            loadRecent();
            s_scanPhase = 3;
            return true;
        }
        if (s_scanPhase == 3)
        {
            scanMusic();
            scanBooks();
            s_scanPhase = 4;
            return true;
        }
        if (s_scanPhase == 4)
        {
            // the books' headers, one a slice; a folder without book.txt is no book
            if (s_bookHead < s_nBooks)
            {
                if (readBookHead(s_books[s_bookHead]))
                    s_bookHead++;
                else
                {
                    memmove(&s_books[s_bookHead], &s_books[s_bookHead + 1], sizeof(Book) * (s_nBooks - s_bookHead - 1));
                    s_nBooks--;
                }
                return true;
            }
            if (s_nBooks)
                r8read::forEachPlace(placeFound, nullptr);
            s_scanPhase = 5;
            return true;
        }
        if (s_screen == SCR_READER)
        {
            // the reader's files first; the home's pictures when it has nothing to do
            if (r8read::work())
                return true;
        }
        // (a page opened before its game was known waits for it: wantHero reads it, below)
        if (s_screen == SCR_PAGE && s_pageLang != r8lang::current && known(s_pageGame))
        {
            if (s_pageLang < 0 && s_pageFocus == 0)
                findSimilar(), pageButtons();
            loadPageText();
            return true;
        }
        // 2. before the first rows, the catalog comes first (texts, then CRCs to compute)
        if (!s_nRows && !s_catalogDone)
        {
            if (catalogStep())
                return true;
            s_catalogDone = true;
            printf("Home: catalog complete, %d games\n", s_nGames);
            return true;
        }
        // 3. what has the focus
        const Item *fi = nullptr;
        Item tmp;
        if (s_screen == SCR_PAGE && s_pageGame >= 0)
            tmp = {IT_GAME, (uint16_t)s_pageGame}, fi = &tmp;
        else if (s_nav.level == LV_ROWS && s_nRows)
            fi = focusItem();
        else if (s_featured >= 0)
            tmp = {IT_GAME, (uint16_t)s_featured}, fi = &tmp;
        s_focusKey = fi ? itemKey(*fi) : -1;
        if (fi)
        {
            // in the rows the open row's cards come before the picture behind the name
            if (s_screen == SCR_HOME && focusRow() >= 0 && (wantBox(*fi, true) || wantRow(focusRow())))
                return true;
            if (wantHero(*fi, false))
                return true;
        }
        // 3. the cards on screen, then the rows above and below, then the focused size of the
        // cards beside the focus: all of these fit the pools at once (6 + 4 + 4 of s_thumbs,
        // 3 of s_focus), or they would push each other out for ever
        const int o = s_nRows ? openRow() : 0;
        if (s_nRows && s_screen == SCR_HOME)
        {
            if (wantRow(o) || wantRow(o + 1) || wantRow(o - 1))
                return true;
            const RowDef &rd = s_rows[o];
            const int p = clampi(s_nav.pos[rd.kind], 0, rd.count - 1);
            for (int k : {p, p + 1, p - 1})
                if (k >= 0 && k < rd.count && wantBox(s_items[rd.first + k], true))
                    return true;
        }
        if (s_screen == SCR_PAGE)
            for (int k = simFirstVisible() - 1; k < simFirstVisible() + 5; k++)
                if (k >= 0 && k < s_nSimilar && wantBox({IT_GAME, (uint16_t)s_similar[k]}, false))
                    return true;
        if (s_screen == SCR_GUIDE)
            for (int k = guideFirst(); k < guideFirst() + 4; k++)
                if (tvGame(k) >= 0 && wantHero({IT_GAME, (uint16_t)tvGame(k)}, true))
                    return true;
        // 4. the catalog: CRCs and texts
        if (!s_catalogDone)
        {
            if (catalogStep())
                return true;
            s_catalogDone = true;
            printf("Home: catalog complete, %d games\n", s_nGames);
            return true;
        }
        // 5. crc.idx, then the other rows' pictures
        if (s_idxDirty)
        {
            saveIndex();
            return true;
        }
        // as many rows further away as the pool holds
        if (s_screen == SCR_HOME)
            for (int d = 2, left = s_thumbs.n - 14; d < s_nRows; d++)
                for (int r : {o + d, o - d})
                    if (r >= 0 && r < s_nRows && (left -= 4) >= 0 && wantRow(r))
                        return true;
        return false;
    }

    // ------------------------------------------------------------------ input
    static void bump(int &v, int dir) { v = dir * 6; }

    // LASĪTAVA: open the book at its place (or its contents)
    static void openBook(const Item &it, bool contents)
    {
        Book *bk = bookOf(it);
        if (!bk)
            return;
        if (!r8read::open(poolStr(bk->slug), bk->title, contents))
        {
            bump(s_view[s_nav.rowKind].bump, -1);
            return;
        }
        s_readerBook = it.ref;
        goScreen(SCR_READER);
    }

    // Back from the reader: its place on the book's card and hero, the rows rebuilt
    static void closeReader(bool top)
    {
        r8read::close();
        if (s_readerBook >= 0 && s_readerBook < s_nBooks)
        {
            Book &b = s_books[s_readerBook];
            const r8read::Place was = b.place;
            if (!strcmp(r8read::lastSlug(), poolStr(b.slug)))
                b.place = r8read::lastPlace();
            const int32_t key = itemKey({IT_BOOK, (uint16_t)s_readerBook});
            const int hs = heroSlotOf(key);
            // the hero shows the plate of the part being read: again when that is another one. The
            // old picture stays on screen until tick() has faded it out (freeHeroSlot)
            if (hs >= 0 && (was.valid != b.place.valid || strcmp(was.plate, b.place.plate) != 0))
            {
                if (s_job.key >= 0 && s_job.slot == hs)
                    s_job.top = s_job.w = s_job.row = 0; // it was still being read: from the start
                else
                    s_hero[hs].key = -1;
            }
            // TURPINĀT opens on the book just read
            s_nav.pos[RK_CONTINUE] = 0;
            s_nav.key[RK_CONTINUE] = (uint32_t)key;
            s_firstBoot = false;
        }
        s_readerBook = -1;
        s_ht.key = -3;
        if (top)
        {
            s_nav.level = LV_HERO;
            s_nav.heroBtn = 0;
            for (int k = 0; k < RK_COUNT; k++)
                s_nav.pos[k] = 0;
        }
        if (s_nRows)
            buildRows();
        goScreen(SCR_HOME);
    }

    static Action openItem(const Item &it, bool play)
    {
        switch (it.kind)
        {
        case IT_GAME:
            if (play)
            {
                r8lang::requestedMode = R8INFO_MODE_NONE; // played from a card: as the game starts itself
                s_nav.lastGame = 0;                       // TURPINĀT opens on it (loadRecent)
                gamePath(it.ref, s_actionPath, sizeof(s_actionPath));
                return ACT_PLAY;
            }
            s_pageGame = it.ref;
            s_pageFocus = 0;
            s_pageOff8 = 0, s_pageTarget = 0, s_pageInputAt = s_now, s_pageShift8 = 0;
            s_simScroll8 = 0;
            s_pageLang = -1; // work() reads the text
            s_pageLines = 0;
            findSimilar();
            pageButtons();
            goScreen(SCR_PAGE);
            return ACT_NONE;
        case IT_START_HERE:
            memset(s_padFlash, 0, sizeof(s_padFlash));
            s_padExitAt = -1;
            s_padReturn = s_screen;
            goScreen(SCR_PAD);
            return ACT_NONE;
        case IT_SETTINGS:
            return ACT_SETTINGS;
        case IT_BROWSE:
            return ACT_BROWSE;
        case IT_CREDITS:
            return ACT_CREDITS;
        case IT_MUSIC:
            snprintf(s_actionPath, sizeof(s_actionPath), "%s/%s", MUSIC_DIR, poolStr(s_songs[it.ref].file));
            return ACT_MUSIC;
        case IT_BOOK:
            openBook(it, false);
            return ACT_NONE;
        }
        return ACT_NONE;
    }

    static Action inputHome(uint32_t pushed, uint32_t held)
    {
        Nav &n = s_nav;
        // B held for a second: home, the top
        if (held & BTN_B)
        {
            if (++s_bHeld == 60)
            {
                n.level = LV_HERO;
                n.heroBtn = 0;
                for (int k = 0; k < RK_COUNT; k++)
                    n.pos[k] = 0;
                return ACT_NONE;
            }
        }
        else
            s_bHeld = 0;
        if (n.level == LV_LANG)
        {
            if (pushed & (BTN_A | BTN_LEFT | BTN_RIGHT))
            {
                r8lang::current = (uint8_t)r8lang::other(r8lang::current);
                return ACT_LANGUAGE;
            }
            if (pushed & (BTN_DOWN | BTN_B))
                n.level = LV_HERO;
            else if (pushed & BTN_UP)
                bump(s_vbump, 1);
            return ACT_NONE;
        }
        if (n.level == LV_HERO)
        {
            Item feat = {IT_GAME, (uint16_t)s_featured};
            if (pushed & BTN_UP)
                n.level = LV_LANG;
            else if (pushed & BTN_DOWN)
            {
                if (s_nRows)
                {
                    n.level = LV_ROWS;
                    n.rowKind = s_rows[0].kind;
                }
                else
                    bump(s_vbump, -1);
            }
            else if (pushed & BTN_LEFT)
            {
                if (n.heroBtn > 0)
                    n.heroBtn--;
                else
                    bump(s_heroBump, 1);
            }
            else if (pushed & BTN_RIGHT)
            {
                if (n.heroBtn < 1)
                    n.heroBtn++;
                else
                    bump(s_heroBump, -1);
            }
            else if (s_featured >= 0 && (pushed & BTN_START))
                return openItem(feat, true);
            else if (s_featured >= 0 && (pushed & BTN_SELECT))
                return openItem(feat, false);
            else if (s_featured >= 0 && (pushed & BTN_A))
                return openItem(feat, n.heroBtn == 0);
            return ACT_NONE;
        }
        // in the rows
        int r = focusRow();
        if (r < 0)
        {
            // No rows yet (just begun, e.g. back from a game): keep the place, buildRows finds
            // the card again by its key. Only a row that went away sends the focus up.
            if (s_nRows)
                n.level = LV_HERO;
            return ACT_NONE;
        }
        const RowDef &rd = s_rows[r];
        int16_t &pos = n.pos[rd.kind];
        if (pushed & BTN_UP)
        {
            if (r > 0)
                n.rowKind = s_rows[r - 1].kind;
            else
                n.level = LV_HERO;
        }
        else if (pushed & BTN_DOWN)
        {
            if (r < s_nRows - 1)
                n.rowKind = s_rows[r + 1].kind;
            else
                bump(s_vbump, -1);
        }
        else if (pushed & BTN_LEFT)
        {
            if (pos > 0)
                pos--;
            else
                bump(s_view[rd.kind].bump, 1);
        }
        else if (pushed & BTN_RIGHT)
        {
            if (pos < rd.count - 1)
                pos++;
            else
                bump(s_view[rd.kind].bump, -1);
        }
        else if (pushed & BTN_B)
        {
            if (r > 0)
                n.rowKind = s_rows[r - 1].kind; // up a row, towards the top
            else
                n.level = LV_HERO;
        }
        else if (pushed & (BTN_A | BTN_SELECT | BTN_START))
        {
            const Item &it = s_items[rd.first + clampi(pos, 0, rd.count - 1)];
            n.key[rd.kind] = (uint32_t)itemKey(it);
            if (it.kind == IT_BOOK)
            {
                // A / SĀKT: the place; IZVĒLE: the contents
                openBook(it, (pushed & BTN_SELECT) && !(pushed & BTN_A));
                return ACT_NONE;
            }
            if (it.kind == IT_GAME && s_games[it.ref].tv && (pushed & (BTN_A | BTN_START)))
                return openItem(it, true); // a channel starts like a game, at once
            if (it.kind == IT_GAME && s_games[it.ref].tv && (pushed & BTN_SELECT))
            {
                // PROGRAMMA, on this channel
                s_guideFocus = 0;
                for (int k = 0; k < s_nTv; k++)
                    if (tvGame(k) == it.ref)
                        s_guideFocus = k;
                goScreen(SCR_GUIDE);
                return ACT_NONE;
            }
            // CONSOLE.md: A plays the focused game (SĀKT too), IZVĒLE is more about it (the page)
            return openItem(it, (pushed & (BTN_A | BTN_START)) != 0 && !(pushed & BTN_SELECT));
        }
        if (s_nRows)
        {
            const RowDef &cur = s_rows[focusRow() >= 0 ? focusRow() : 0];
            n.key[cur.kind] = (uint32_t)itemKey(s_items[cur.first + clampi(n.pos[cur.kind], 0, cur.count - 1)]);
        }
        return ACT_NONE;
    }

    static Action inputPage(uint32_t pushed, uint32_t held)
    {
        if (held & BTN_B)
        {
            if (++s_bHeld == 60)
            {
                s_nav.level = LV_HERO;
                goScreen(SCR_HOME);
            }
        }
        else
            s_bHeld = 0;
        if (pushed & BTN_B)
        {
            goScreen(SCR_HOME);
            return ACT_NONE;
        }
        const int nb = s_nPageBtn;
        if (pushed & BTN_START)
            return pagePlay(s_pageBtn[0].mode); // SĀKT: the first (default) way to play
        const int last = nb - 1 + s_nSimilar;
        if (pushed & BTN_LEFT)
        {
            if ((s_pageFocus > 0 && s_pageFocus < nb) || s_pageFocus > nb)
                s_pageFocus--;
            else
                bump(s_heroBump, 1);
        }
        else if (pushed & BTN_RIGHT)
        {
            if (s_pageFocus < nb - 1 || (s_pageFocus >= nb && s_pageFocus < last))
                s_pageFocus++;
            else
                bump(s_heroBump, -1);
        }
        else if (pushed & BTN_DOWN)
        {
            if (s_pageFocus < nb && s_nSimilar)
                s_pageFocus = nb;
            else if (s_pageFocus < nb)
            {
                // no row below: the text scrolls
                s_pageTarget += 2 * PAGE_LINE_H;
                s_pageInputAt = s_now;
            }
            else
                bump(s_vbump, -1);
        }
        else if (pushed & BTN_UP)
        {
            if (s_pageFocus >= nb)
                s_pageFocus = 0;
            else
            {
                s_pageTarget -= 2 * PAGE_LINE_H;
                if (s_pageTarget < 0)
                    s_pageTarget = 0;
                s_pageInputAt = s_now;
            }
        }
        else if (pushed & (BTN_A | BTN_SELECT))
        {
            if (s_pageFocus < nb)
            {
                if (s_pageBtn[s_pageFocus].mode < 0)
                    return openItem({IT_START_HERE, 0}, false); // KĀ SPĒLĒT: the controller page
                return pagePlay(s_pageBtn[s_pageFocus].mode);
            }
            // another game's page
            Item it = {IT_GAME, (uint16_t)s_similar[s_pageFocus - nb]};
            s_pageGame = it.ref;
            s_pageFocus = 0;
            s_pageOff8 = s_pageTarget = 0;
            s_pageInputAt = s_now;
            s_simScroll8 = 0;
            s_pageLang = -1;
            s_pageLines = 0;
            findSimilar();
            pageButtons();
        }
        return ACT_NONE;
    }

    static Action inputPad(uint32_t pushed, uint32_t held)
    {
        static const uint32_t MAP[8] = {BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_A, BTN_B, BTN_SELECT, BTN_START};
        s_padHeld = 0;
        for (int k = 0; k < 8; k++)
        {
            if (held & MAP[k])
                s_padHeld |= 1u << k;
            if (pushed & MAP[k])
                s_padFlash[k] = 16;
        }
        if (s_padExitAt < 0 && (pushed & (BTN_A | BTN_B)))
            s_padExitAt = s_now + 10; // the press lights its cap, then the page closes
        if (s_padExitAt >= 0 && s_now >= s_padExitAt && !(held & (BTN_A | BTN_B)))
        {
            s_padExitAt = -1;
            goScreen(s_padReturn == SCR_PAD ? SCR_HOME : s_padReturn);
        }
        return ACT_NONE;
    }

    static Action inputLang(uint32_t pushed)
    {
        if (pushed & (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN))
            s_langFocus ^= 1;
        if (pushed & (BTN_A | BTN_START))
        {
            r8lang::current = (uint8_t)s_langFocus;
            s_firstBoot = true;
            goScreen(SCR_HOME);
            return ACT_LANGUAGE;
        }
        return ACT_NONE;
    }

    Action input(uint32_t pushed, uint32_t held)
    {
        if (!s_active)
            return ACT_NONE;
        if (pushed)
            s_lastInput = s_now;
        if (s_fadeDir < 0)
            return ACT_NONE; // leaving this screen
        switch (s_screen)
        {
        case SCR_LANG:
            return inputLang(pushed);
        case SCR_PAGE:
            return inputPage(pushed, held);
        case SCR_PAD:
            return inputPad(pushed, held);
        case SCR_GUIDE:
            return inputGuide(pushed);
        case SCR_READER:
        {
            if (!r8read::active())
            {
                goScreen(SCR_HOME);
                return ACT_NONE;
            }
            const r8read::Result r = r8read::input(pushed, held, s_pads);
            if (r != r8read::RES_NONE)
                closeReader(r == r8read::RES_HOME);
            return ACT_NONE;
        }
        default:
            return inputHome(pushed, held);
        }
    }

    // ------------------------------------------------------------------ draw
    void row(int y)
    {
        if (!s_active)
            return;
        fill(y, 0, W - 1, BLACK);
        switch (s_screen)
        {
        case SCR_LANG:
            langRow(y);
            break;
        case SCR_PAGE:
            pageRow(y);
            break;
        case SCR_PAD:
            padRow(y);
            break;
        case SCR_GUIDE:
            guideRow(y);
            break;
        case SCR_READER:
            if (r8read::active())
                r8read::row(y);
            break;
        default:
            homeRow(y);
            break;
        }
        if (s_fade < 256)
            r8ui::scaleRow(s_fade);
    }

    // ------------------------------------------------------------------ the lights' palette
    static const uint8_t *ledsOf(int gi)
    {
        return gi >= 0 && gi < s_nGames && (s_games[gi].has & HAS_LEDS) ? s_games[gi].leds : nullptr;
    }

    const uint8_t *focusLedPalette()
    {
        if (!s_active || !s_games)
            return nullptr;
        if (s_screen == SCR_PAGE)
            return ledsOf(s_pageGame);
        if (s_screen != SCR_HOME)
            return nullptr;
        if (s_nav.level == LV_ROWS)
        {
            const Item *it = s_nRows ? focusItem() : nullptr;
            return it ? ledsOf(gameOf(*it)) : nullptr;
        }
        return s_nav.level == LV_HERO ? ledsOf(s_featured) : nullptr;
    }

    const uint8_t *ledPaletteOf(const char *path)
    {
        if (!s_active || !s_games || !path)
            return nullptr;
        for (int i = 0; i < s_nGames; i++)
        {
            const Game &g = s_games[i];
            if (!(g.has & HAS_LEDS))
                continue;
            bool same;
            if (g.extra)
                same = strcasecmp(poolStr(g.file), path) == 0;
            else
            {
                const char *d = romDirOf(g.dirIx);
                const size_t n = strlen(d);
                same = strncasecmp(path, d, n) == 0 && path[n] == '/' && strcasecmp(path + n + 1, poolStr(g.file)) == 0;
            }
            if (same)
                return g.leds;
        }
        return nullptr;
    }

    const char *debugState()
    {
        static char s[160];
        static const char *SCR[] = {"lang", "home", "page", "pad", "reader", "guide"};
        static const char *LVL[] = {"lang", "hero", "rows"};
        const Item *it = focusItem();
        snprintf(s, sizeof(s), "%s %s row=%d pos=%d item=%s games=%d rows=%d done=%d", SCR[s_screen], LVL[s_nav.level], s_nav.rowKind,
                 s_nav.pos[s_nav.rowKind], it ? (it->kind == IT_GAME ? s_games[it->ref].title : "(card)") : "-", s_nGames, s_nRows,
                 (int)s_catalogDone);
        if (s_screen == SCR_READER && r8read::active())
            snprintf(s, sizeof(s), "reader %s", r8read::debugState());
        else if (it && it->kind == IT_BOOK && bookOf(*it))
        {
            const size_t l = strlen(s);
            snprintf(s + l, sizeof(s) - l, " book=%s", bookOf(*it)->title);
        }
        return s;
    }
} // namespace r8home
#endif
