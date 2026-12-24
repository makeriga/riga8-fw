// RĪGA-8 cover browser, see riga8covers.h and METADATA.md in the firmware repo.
//
// Screen (320 x 240): logo and folder name on top; the preview "TV" (128 x 120) on the left
// with the info card on glass beside it; the cover strip on the floor grid, the highlighted
// cover framed and reflected; button hints and the position at the bottom. START opens the
// details page: the box art large, every field, and the whole description.
//
// The metadata is keyed by the ROM's CRC (the file without its 16-byte header). Files are
// read a slice per frame, each slice an open-seek-read-close, so nothing stays open when the
// menu hands the card to something else (a game start, USB drive mode). One slice per frame,
// in this order:
//   1. the CRC of the highlighted game (8 KB a frame), then of the games around it;
//   2. box art of the entries around the highlight (24 rows a frame), nearest first;
//   3. once the highlight has rested: its text, its box art in full, then the preview frames;
//   4. the CRCs of the rest of the folder, saved to /metadata/NES/crc.idx when done.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico.h"
#include "ff.h"
#include "FrensHelpers.h"
#include "settings.h"
#include "crc32.h"
#include "riga8ui.h"
#include "riga8covers.h"
#include "riga8lang.h"

#if RIGA8_BRANDING && HSTX

namespace r8covers
{
    using r8ui::C3;

    // ------------------------------------------------------------------ layout
    static const int TW = 64, TH = 60;            // strip tile (box art fits inside it)
    static const int PW = 128, PH = 120;          // preview
    static const int PX = 14, PY = 30;            // preview position
    static const int IX0 = 150, IX1 = 306;        // info card
    static const int TX = IX0 + 7;                // its text
    static const int TCOLS = 24;                  // glyphs per card line (6 px pitch)
    static const int STRIP_CY = 184;              // centre line of the strip
    static const int SLOT[4] = {0, 62, 116, 170}; // centre offsets of the strip slots
    static const int REFLECT = 8;                 // rows of reflection under the highlight
    static const int FOOT = 226;                  // hint line
    static const int SETTLE = 8;                  // frames the highlight rests before loading
    static const int ROWS_PER_TICK = 24;          // picture rows read per frame
    static const int CRC_SLICE = 8 * 1024;        // ROM bytes read per frame for the CRC
    static const int XFADE_FRAMES = 24;
    static const int N_THUMBS = 9;
    static const int TXT_MAX = 4096;              // descr file bytes read
    static const int DESC_LINES = 64;             // wrapped description lines kept
    static const int ART_W = 160, ART_H = 240;    // largest box art accepted
    static const int LINE_H = 10;                 // description line pitch
    static const int SCROLL_WAIT = 150;           // frames before the card starts scrolling
    static const int SCROLL_HOLD = 180;           // frames at the end before it starts over
    static const int SCROLL_SPEED = 6;            // frames per pixel (10 px/s)
    static const int IDX_MAX = 64 * 1024;         // largest crc.idx read

    // details page
    static const int DAX = 16, DAY = 30, DAW = 120, DAH = 176; // box art box
    static const int DTX = 148;                                 // text column
    static const int DCOLS = 26;                                // its width in glyphs
    static const int DFOOT = 226;

    static const C3 GLOW = {158, 199, 255}; // glow halo (brand pack)
    static const char *META_DIR = "/metadata/nes";
    static const char *IDX_PATH = "/metadata/nes/crc.idx";

    // ------------------------------------------------------------------ state
    enum
    {
        HAS_TXT = 1,
        HAS_ART = 2,
        HAS_R8M = 4
    };
    enum
    {
        CRC_UNKNOWN = 0,
        CRC_KNOWN = 1,  // crc valid, files not looked for yet
        CRC_PROBED = 2, // crc valid and `has` filled in
        CRC_FAILED = 3  // unreadable or not a rom: no metadata
    };
    struct Entry
    {
        uint32_t crc;
        uint32_t size;
        uint32_t stamp; // fdate << 16 | ftime, for crc.idx
        uint8_t state;
        uint8_t has;
        bool fromIdx;
    };
    struct Thumb
    {
        int entry; // -1: free
        bool ok;   // false: no usable picture
        uint8_t w, h;
    };
    struct Card
    {
        int entry;
        bool full; // descr read (or there is none)
        uint8_t title[2][TCOLS + 1];
        uint8_t tag[2][TCOLS + 1];
        uint8_t info[TCOLS + 1];
        uint8_t desc[DESC_LINES][DCOLS + 1];  // wrapped at TCOLS for the card
        uint8_t ddesc[DESC_LINES][DCOLS + 1]; // wrapped at DCOLS for the details page
        int nTitle, nTag, nDesc, nDDesc;
        int yTitle, yTag, yInfo, yDesc;
        // details page fields
        uint8_t genre[DCOLS + 1], players[DCOLS + 1], released[DCOLS + 1];
        uint8_t developer[DCOLS + 1], publisher[DCOLS + 1];
        int stars; // 0..10, -1: no rating
        int shownAt;
    };
    struct Preview
    {
        int entry;      // -1: none opened
        int frames;     // 0: no clip for this entry
        int ticks;      // 1/60 s per frame
        bool xfade;
        int front;      // frame index in buf[0], -1: nothing yet
        int back;       // frame index being read into buf[1], -1: none
        int backRows;   // rows of it read so far
        int shownAt;    // frame the front frame came up
        int fade;       // cross-fade progress 0..256, -1: none
    };
    // Box art being read into s_stage, then made into a strip tile (and kept whole when it
    // is the highlighted game's).
    struct ArtJob
    {
        int entry; // -1: idle
        int w, h, row;
    };
    struct CrcJob
    {
        int entry; // -1: idle
        uint32_t pos, crc;
    };
    // Scratch that would not fit on the menu's 3 KB stack
    struct Scratch
    {
        FIL fil;
        DIR dir;
        FILINFO fno;
        char path[FF_MAX_LFN + 1];
        char txt[TXT_MAX + 1];
        uint8_t enc[TXT_MAX];
        uint8_t wrap[DESC_LINES * (DCOLS + 1)];
        uint8_t io[CRC_SLICE];
    };

    static bool s_active = false;
    static bool s_dirty = true;
    static Frens::RomLister *s_list = nullptr;
    static int s_count = 0;
    static char s_dir[FF_MAX_LFN + 1];
    static uint8_t s_dirEnc[28];
    static uint8_t s_counter[12];
    static uint8_t s_hint[64];
    static uint8_t s_fhint[64]; // a folder is highlighted
    static uint8_t s_dhint[64];
    static int s_lang = -1; // the language the card and labels were made in
    static Entry *s_ent = nullptr;
    static int s_entCap = 0;
    static uint16_t *s_thumbPx = nullptr;
    static Thumb s_thumbs[N_THUMBS];
    static uint16_t *s_pv[2] = {nullptr, nullptr};
    static uint16_t *s_stage = nullptr; // ART_W x ART_H
    static uint16_t *s_art = nullptr;   // the highlighted game's box art
    static int s_artEntry = -1, s_artW = 0, s_artH = 0, s_artAt = 0;
    // the highlighted game's box art box-filtered to the preview screen and the details page
    static uint16_t *s_artPv = nullptr, *s_artDt = nullptr;
    static int s_pvW = 0, s_pvH = 0, s_dtW = 0, s_dtH = 0;
    static Scratch *s_sc = nullptr;
    static Card *s_card = nullptr;
    static Preview s_prev;
    static ArtJob s_job;
    static CrcJob s_crc;
    static bool s_idxDirty = false;
    static int s_sel = 0;
    static int s_scroll = 0; // strip position, entry index in 8.8 fixed point
    static int s_now = 0;    // frame counter of the last tick
    static int s_changedAt = 0;
    static uint32_t s_noise = 0x1234567;
    // description scrolling on the card: offset in pixels, phase start frame
    static int s_descOff = 0, s_descPhaseAt = 0, s_descPhase = 0;
    // details page
    static bool s_details = false;
    static int s_detailsAt = 0;
    static int s_dOff = 0, s_dTarget = 0, s_dInputAt = 0;

    // ------------------------------------------------------------------ helpers
    static const char *extOf(const char *name)
    {
        const char *dot = strrchr(name, '.');
        return dot ? dot : name + strlen(name);
    }

    // A file name as a title: "09-egle-pari-ielai.nes" -> "egle pari ielai" (the number prefix
    // the collection uses dropped, separators as spaces).
    static const char *prettyName(const char *file, char *out, size_t cap)
    {
        const char *ext = extOf(file);
        const char *p = file;
        const char *q = p;
        while (q < ext && *q >= '0' && *q <= '9')
            q++;
        if (q > p && q < ext && (*q == '-' || *q == '_' || *q == ' ' || *q == '.'))
            p = q + 1;
        size_t n = 0;
        for (; p < ext && n + 1 < cap; p++)
            out[n++] = (*p == '-' || *p == '_') ? ' ' : *p;
        out[n] = 0;
        return out;
    }

    static Frens::RomLister::RomEntry *entryAt(int i)
    {
        return (s_list && i >= 0 && i < s_count) ? &s_list->GetEntries()[i] : nullptr;
    }

    static bool isFile(int i)
    {
        auto *e = entryAt(i);
        return e && !e->IsDirectory;
    }

    static bool hasMeta(int i, uint8_t what)
    {
        return isFile(i) && s_ent[i].state == CRC_PROBED && (s_ent[i].has & what);
    }

    static void romPath(int i)
    {
        snprintf(s_sc->path, sizeof(s_sc->path), "%s%s%s", s_dir, strcmp(s_dir, "/") ? "/" : "", entryAt(i)->Path);
    }

    // kind: "descr" (.txt), "images/160" (.555) or "video" (.r8m)
    static void metaPath(int i, const char *kind, const char *ext)
    {
        char crc[9];
        snprintf(crc, sizeof(crc), "%08lX", (unsigned long)s_ent[i].crc);
        snprintf(s_sc->path, sizeof(s_sc->path), "%s/%s/%c/%s%s", META_DIR, kind, crc[0], crc, ext);
    }

    // Read len bytes at offset of the file at s_sc->path. One open-seek-read-close.
    static bool readPathAt(uint32_t offset, void *dst, UINT len, UINT *got = nullptr)
    {
        if (f_open(&s_sc->fil, s_sc->path, FA_READ) != FR_OK)
            return false;
        UINT n = 0;
        bool ok = f_lseek(&s_sc->fil, offset) == FR_OK && f_read(&s_sc->fil, dst, len, &n) == FR_OK;
        f_close(&s_sc->fil);
        if (got)
            *got = n;
        else
            ok = ok && n == len;
        return ok;
    }

    struct R8mHeader
    {
        char magic[4];
        uint16_t pw, ph, frames, ticks;
        uint8_t flags, reserved;
        uint16_t tw, th;
        uint8_t pad[14];
    };
    static_assert(sizeof(R8mHeader) == 32, "R8M header is 32 bytes");

    static bool readR8mHeader(int i, R8mHeader &h)
    {
        metaPath(i, "video", ".r8m");
        return readPathAt(0, &h, sizeof(h)) && memcmp(h.magic, "R8M1", 4) == 0 && h.tw == TW && h.th == TH;
    }

    static void freeAll()
    {
        Frens::f_free(s_ent);
        Frens::f_free(s_thumbPx);
        Frens::f_free(s_pv[0]);
        Frens::f_free(s_pv[1]);
        Frens::f_free(s_stage);
        Frens::f_free(s_art);
        Frens::f_free(s_artPv);
        Frens::f_free(s_artDt);
        s_artPv = s_artDt = nullptr;
        Frens::f_free(s_sc);
        Frens::f_free(s_card);
        s_ent = nullptr;
        s_thumbPx = nullptr;
        s_pv[0] = s_pv[1] = nullptr;
        s_stage = s_art = nullptr;
        s_sc = nullptr;
        s_card = nullptr;
        s_entCap = 0;
    }

    static bool allocate()
    {
        if (s_sc)
            return true;
        const size_t px = sizeof(uint16_t) * (N_THUMBS * TW * TH + 3 * PW * PH + 2 * ART_W * ART_H + DAW * DAH);
        const size_t need = px + sizeof(Scratch) + sizeof(Card);
        // f_malloc panics when it runs out, so without PSRAM check first and keep a margin
        // for the rest of the menu; the plain list is used instead.
        if (!Frens::isPsramEnabled() && Frens::GetAvailableMemory() < need + 48 * 1024)
        {
            printf("Covers: %u bytes free, not enough for the cover view\n", Frens::GetAvailableMemory());
            return false;
        }
        s_thumbPx = (uint16_t *)Frens::f_tryMalloc(sizeof(uint16_t) * N_THUMBS * TW * TH);
        s_pv[0] = (uint16_t *)Frens::f_tryMalloc(sizeof(uint16_t) * PW * PH);
        s_pv[1] = (uint16_t *)Frens::f_tryMalloc(sizeof(uint16_t) * PW * PH);
        s_stage = (uint16_t *)Frens::f_tryMalloc(sizeof(uint16_t) * ART_W * ART_H);
        s_art = (uint16_t *)Frens::f_tryMalloc(sizeof(uint16_t) * ART_W * ART_H);
        s_artPv = (uint16_t *)Frens::f_tryMalloc(sizeof(uint16_t) * PW * PH);
        s_artDt = (uint16_t *)Frens::f_tryMalloc(sizeof(uint16_t) * DAW * DAH);
        s_sc = (Scratch *)Frens::f_tryMalloc(sizeof(Scratch));
        s_card = (Card *)Frens::f_tryMalloc(sizeof(Card));
        if (!s_thumbPx || !s_pv[0] || !s_pv[1] || !s_stage || !s_art || !s_artPv || !s_artDt || !s_sc || !s_card)
        {
            freeAll();
            return false;
        }
        return true;
    }

    static void resetPictures()
    {
        for (auto &t : s_thumbs)
            t.entry = -1;
        s_prev = {};
        s_prev.entry = -1;
        s_prev.front = s_prev.back = -1;
        s_prev.fade = -1;
        s_card->entry = -1;
        s_job.entry = -1;
        s_crc.entry = -1;
        s_artEntry = -1;
        s_details = false;
    }

    // ------------------------------------------------------------------ crc.idx
    // One line per rom: "CRC SIZE STAMP /full/path.nes", CRC and STAMP in hex.
    static void loadIndex()
    {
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
            const size_t dirLen = strlen(s_dir);
            const bool root = strcmp(s_dir, "/") == 0;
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
                    // the rom's folder must be this one
                    const char *slash = strrchr(path, '/');
                    size_t pl = slash ? (size_t)(slash - path) : 0;
                    bool here = root ? pl == 0 : (pl == dirLen && strncasecmp(path, s_dir, dirLen) == 0);
                    if (here)
                    {
                        const char *name = slash ? slash + 1 : path;
                        for (int i = 0; i < s_count; i++)
                        {
                            Entry &e = s_ent[i];
                            if (e.state == CRC_UNKNOWN && isFile(i) && e.size == sz && r8ui::stampMatch(e.stamp, (uint32_t)stamp) &&
                                strcmp(entryAt(i)->Path, name) == 0)
                            {
                                e.crc = (uint32_t)crc;
                                e.state = CRC_KNOWN;
                                e.fromIdx = true;
                                found++;
                                break;
                            }
                        }
                    }
                }
                line = next;
            }
            printf("Covers: %d CRCs from %s\n", found, IDX_PATH);
        }
        f_close(&s_sc->fil);
        Frens::f_free(buf);
    }

    // Rewrite crc.idx: the other folders' lines as they were, this folder's from s_ent.
    static void saveIndex()
    {
        if (!s_idxDirty || !s_sc)
            return;
        s_idxDirty = false;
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
            printf("Covers: cannot write %s\n", IDX_PATH);
            Frens::f_free(old);
            return;
        }
        const size_t dirLen = strlen(s_dir);
        const bool root = strcmp(s_dir, "/") == 0;
        UINT bw;
        if (old)
        {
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
                    size_t pl = slash ? (size_t)(slash - path) : 0;
                    bool here = root ? pl == 0 : (pl == dirLen && strncasecmp(path, s_dir, dirLen) == 0);
                    if (!here)
                    {
                        f_write(&s_sc->fil, line, strlen(line), &bw);
                        f_write(&s_sc->fil, "\n", 1, &bw);
                    }
                }
                line = next;
            }
        }
        int n = 0;
        for (int i = 0; i < s_count; i++)
        {
            const Entry &e = s_ent[i];
            if (!isFile(i) || (e.state != CRC_KNOWN && e.state != CRC_PROBED))
                continue;
            char line[FF_MAX_LFN + 48];
            int l = snprintf(line, sizeof(line), "%08lX %lu %08lX %s%s%s\n", (unsigned long)e.crc, (unsigned long)e.size,
                             (unsigned long)e.stamp, root ? "" : s_dir, "/", entryAt(i)->Path);
            f_write(&s_sc->fil, line, l, &bw);
            n++;
        }
        f_close(&s_sc->fil);
        Frens::f_free(old);
        printf("Covers: %d CRCs saved to %s\n", n, IDX_PATH);
    }

    // ------------------------------------------------------------------ crc
    // One slice of the CRC of entry i; true when a file was read.
    static bool crcSlice(int i)
    {
        Entry &e = s_ent[i];
        if (s_crc.entry != i)
        {
            s_crc.entry = i;
            s_crc.pos = 16; // without the iNES header, as the metadata standard keys it
            s_crc.crc = 0;
        }
        romPath(i);
        UINT got = 0;
        if (e.size <= 16 || !readPathAt(s_crc.pos, s_sc->io, CRC_SLICE, &got))
        {
            e.state = CRC_FAILED;
            s_crc.entry = -1;
            return true;
        }
        s_crc.crc = update_crc32(s_crc.crc, s_sc->io, got);
        s_crc.pos += got;
        if (got < (UINT)CRC_SLICE || s_crc.pos >= e.size)
        {
            e.crc = s_crc.crc;
            e.state = CRC_KNOWN;
            s_crc.entry = -1;
            s_idxDirty = true;
        }
        return true;
    }

    static bool exists(const char *path)
    {
        return f_stat(path, &s_sc->fno) == FR_OK;
    }

    // Find entry i's metadata files.
    static void probe(int i)
    {
        Entry &e = s_ent[i];
        e.has = 0;
        metaPath(i, "descr", ".txt");
        if (exists(s_sc->path))
            e.has |= HAS_TXT;
        metaPath(i, "images/160", ".555");
        if (exists(s_sc->path))
            e.has |= HAS_ART;
        metaPath(i, "video", ".r8m");
        if (exists(s_sc->path))
            e.has |= HAS_R8M;
        e.state = CRC_PROBED;
        if (e.has)
            printf("Covers: %s is %08lX (%s%s%s)\n", entryAt(i)->Path, (unsigned long)e.crc, e.has & HAS_TXT ? "text " : "",
                   e.has & HAS_ART ? "art " : "", e.has & HAS_R8M ? "clip" : "");
    }

    // Make entry i's CRC known and its files probed: one step; true when it did something.
    static bool identify(int i)
    {
        if (!isFile(i))
            return false;
        Entry &e = s_ent[i];
        if (e.state == CRC_UNKNOWN)
            return crcSlice(i);
        if (e.state == CRC_KNOWN)
        {
            probe(i);
            return true;
        }
        return false;
    }

    // ------------------------------------------------------------------ card
    static void setCounter()
    {
        char s[12];
        snprintf(s, sizeof(s), "%02d/%02d", s_sel + 1, s_count);
        int n = r8ui::encodeText(s, s_counter, sizeof(s_counter) - 1);
        s_counter[n] = 0;
    }

    static int wrapInto(const char *utf8, uint8_t *lines, int cols, int maxLines)
    {
        int n = r8ui::encodeText(utf8, s_sc->enc, TXT_MAX);
        int k = r8ui::wrapText(s_sc->enc, n, cols, maxLines, s_sc->wrap);
        for (int i = 0; i < k; i++)
            memcpy(lines + i * (DCOLS + 1), s_sc->wrap + i * (cols + 1), cols + 1);
        return k;
    }

    static int wrapShort(const char *utf8, uint8_t (*lines)[TCOLS + 1], int maxLines)
    {
        int n = r8ui::encodeText(utf8, s_sc->enc, TXT_MAX);
        int k = r8ui::wrapText(s_sc->enc, n, TCOLS, maxLines, s_sc->wrap);
        for (int i = 0; i < k; i++)
            memcpy(lines[i], s_sc->wrap + i * (TCOLS + 1), TCOLS + 1);
        return k;
    }

    static void setLine(uint8_t *dst, int cols, const char *utf8)
    {
        int n = r8ui::encodeText(utf8, dst, cols);
        dst[n] = 0;
    }

    // The description, paragraph by paragraph (a blank line between them), wrapped at cols.
    static int wrapDescription(char *desc, uint8_t (*lines)[DCOLS + 1], int cols)
    {
        int count = 0;
        char *p = desc;
        while (*p && count < DESC_LINES)
        {
            char *end = strstr(p, "\n\n");
            char *next = end ? end + 2 : p + strlen(p);
            char save = end ? *end : 0;
            if (end)
                *end = 0;
            // single line breaks inside a paragraph are spaces
            for (char *q = p; *q; q++)
                if (*q == '\n' || *q == '\r' || *q == '\t')
                    *q = ' ';
            while (*p == ' ')
                p++;
            if (*p)
            {
                if (count)
                    lines[count++][0] = 0; // paragraph gap
                if (count < DESC_LINES)
                    count += wrapInto(p, lines[count], cols, DESC_LINES - count);
            }
            if (end)
                *end = save;
            p = next;
            while (*p == '\n' || *p == '\r')
                p++;
        }
        return count;
    }

    // <tag>value</tag> of xml into out (entities decoded); false when it is not there.
    static bool tagText(const char *xml, const char *tag, char *out, size_t cap)
    {
        char open[24];
        snprintf(open, sizeof(open), "<%s", tag);
        const char *s = xml;
        while ((s = strstr(s, open)) != nullptr)
        {
            char c = s[strlen(open)];
            if (c == '>' || c == ' ' || c == '/')
                break;
            s++;
        }
        if (!s)
            return false;
        s = strchr(s, '>');
        if (!s || s[-1] == '/')
            return false;
        s++;
        char close[24];
        snprintf(close, sizeof(close), "</%s>", tag);
        const char *e = strstr(s, close);
        if (!e)
            return false;
        size_t n = 0;
        while (s < e && n + 4 < cap)
        {
            if (*s == '&')
            {
                const char *semi = (const char *)memchr(s, ';', e - s < 10 ? e - s : 10);
                if (semi)
                {
                    uint32_t cp = 0;
                    if (!strncmp(s, "&amp;", 5)) cp = '&';
                    else if (!strncmp(s, "&lt;", 4)) cp = '<';
                    else if (!strncmp(s, "&gt;", 4)) cp = '>';
                    else if (!strncmp(s, "&quot;", 6)) cp = '"';
                    else if (!strncmp(s, "&apos;", 6)) cp = '\'';
                    else if (s[1] == '#')
                        cp = (uint32_t)(s[2] == 'x' ? strtoul(s + 3, nullptr, 16) : strtoul(s + 2, nullptr, 10));
                    if (cp)
                    {
                        // back to UTF-8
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
            }
            out[n++] = *s++;
        }
        out[n] = 0;
        // trim
        while (n && (out[n - 1] == ' ' || out[n - 1] == '\n' || out[n - 1] == '\r'))
            out[--n] = 0;
        size_t lead = 0;
        while (out[lead] == ' ' || out[lead] == '\n' || out[lead] == '\r')
            lead++;
        if (lead)
            memmove(out, out + lead, n - lead + 1);
        return out[0] != 0;
    }

    // A text that has a Latvian twin (`tagline`/`tagline_lv`, `desc`/`desc_lv`): the screen's
    // language, else the other one.
    static bool langText(const char *xml, const char *tag, char *out, size_t cap)
    {
        char lv[16];
        snprintf(lv, sizeof(lv), "%s_lv", tag);
        const bool isLv = r8lang::current == r8lang::LV;
        return tagText(xml, isLv ? lv : tag, out, cap) || tagText(xml, isLv ? tag : lv, out, cap);
    }

    static void layoutCard()
    {
        Card &c = *s_card;
        c.yTitle = PY + 6;
        c.yTag = c.yTitle + 11 * c.nTitle + 3;
        c.yInfo = c.yTag + 10 * c.nTag + (c.nTag ? 3 : 0);
        c.yDesc = c.yInfo + (c.info[0] ? 14 : 2);
    }

    static void restartDescScroll()
    {
        s_descOff = 0;
        s_descPhase = 0;
        s_descPhaseAt = s_now;
    }

    // The card of entry i. Without full, only what the listing knows (the name), so the title
    // follows the highlight at once while the strip is moving.
    static void loadCard(int i, bool full)
    {
        Card &c = *s_card;
        auto *e = entryAt(i);
        if (!e)
            return;
        const int shownAt = c.entry == i ? c.shownAt : s_now; // no second fade for the full card
        memset(&c, 0, sizeof(c));
        c.entry = i;
        c.full = full;
        c.stars = -1;
        c.shownAt = shownAt;
        // defaults from the file name
        char *name = s_sc->txt;
        const char *tag = "";
        if (e->IsDirectory)
        {
            snprintf(name, TXT_MAX, "%s", e->Path);
            tag = r8lang::T(r8lang::CB_FOLDER);
        }
        else
        {
            const char *ext = extOf(e->Path);
            if (strcasecmp(ext, ".fds") == 0)
                tag = r8lang::T(r8lang::CB_DISK);
            else if (strcasecmp(ext, ".nsf") == 0)
                tag = r8lang::T(r8lang::CB_MUSIC);
            prettyName(e->Path, name, TXT_MAX);
        }
        c.nTitle = wrapShort(name, c.title, 2);
        c.nTag = wrapShort(tag, c.tag, 2);
        if (e->IsDirectory)
        {
            char s[TCOLS + 8];
            snprintf(s, sizeof(s), "A  %s", r8lang::T(r8lang::CB_OPEN));
            setLine(c.info, TCOLS, s);
        }
        if (!full || !hasMeta(i, HAS_TXT))
        {
            layoutCard();
            restartDescScroll();
            return;
        }
        metaPath(i, "descr", ".txt");
        UINT got = 0;
        char *t = s_sc->txt;
        if (!readPathAt(0, t, TXT_MAX, &got))
            got = 0;
        t[got] = 0;
        if (got >= 3 && (uint8_t)t[0] == 0xEF && (uint8_t)t[1] == 0xBB && (uint8_t)t[2] == 0xBF)
            t += 3; // UTF-8 byte order mark
        // fields into a second buffer: the text is decoded into it, t stays the source
        static char v[2600];
        if (tagText(t, "name", v, sizeof(v)))
            c.nTitle = wrapShort(v, c.title, 2);
        char genre[48] = "";
        // <genre> is English only: not on the Latvian screens for our own games (they have a <shelf>)
        const bool ours = r8lang::current == r8lang::LV && tagText(t, "shelf", v, sizeof(v)) && v[0];
        if (!ours && tagText(t, "genre", v, sizeof(v)))
        {
            snprintf(genre, sizeof(genre), "%s", v);
            setLine(c.genre, DCOLS, v);
        }
        if (langText(t, "tagline", v, sizeof(v)))
            c.nTag = wrapShort(v, c.tag, 2);
        else if (genre[0])
            c.nTag = wrapShort(genre, c.tag, 1);
        char players[16] = "", year[8] = "";
        if (tagText(t, "players", v, sizeof(v)))
        {
            snprintf(players, sizeof(players), "%s", v);
            char s[40];
            if (strcmp(v, "1"))
                snprintf(s, sizeof(s), r8lang::T(r8lang::CB_N_PLAYERS), v);
            else
                snprintf(s, sizeof(s), "%s", r8lang::T(r8lang::CB_1_PLAYER));
            setLine(c.players, DCOLS, s);
        }
        if (tagText(t, "releasedate", v, sizeof(v)) && strlen(v) >= 4)
        {
            snprintf(year, sizeof(year), "%.4s", v);
            int m = strlen(v) >= 6 ? (v[4] - '0') * 10 + (v[5] - '0') : 0;
            char s[24];
            if (m >= 1 && m <= 12 && !(m == 1 && strncmp(v + 6, "01", 2) == 0))
            {
                // the month's short name: word m of the space separated list
                const char *w = r8lang::T(r8lang::CB_MONTHS);
                for (int k = 1; k < m && w; k++)
                    w = strchr(w, ' ') ? strchr(w, ' ') + 1 : nullptr;
                int wl = w ? (int)(strchr(w, ' ') ? strchr(w, ' ') - w : strlen(w)) : 0;
                snprintf(s, sizeof(s), "%.*s %.4s", wl, w ? w : "", v);
            }
            else
                snprintf(s, sizeof(s), "%.4s", v);
            setLine(c.released, DCOLS, s);
        }
        if (tagText(t, "developer", v, sizeof(v)))
            setLine(c.developer, DCOLS, v);
        if (tagText(t, "publisher", v, sizeof(v)))
            setLine(c.publisher, DCOLS, v);
        if (tagText(t, "rating", v, sizeof(v)))
        {
            float r = strtof(v, nullptr);
            if (r >= 0.0f && r <= 1.0f)
                c.stars = (int)(r * 10.0f + 0.5f);
        }
        char info[64];
        int n = 0;
        if (players[0])
        {
            if (strcmp(players, "1"))
                n += snprintf(info + n, sizeof(info) - n, r8lang::T(r8lang::CB_N_PLAYERS), players);
            else
                n += snprintf(info + n, sizeof(info) - n, "%s", r8lang::T(r8lang::CB_1_PLAYER));
        }
        if (year[0])
            n += snprintf(info + n, sizeof(info) - n, "%s%s", n ? "  " : "", year);
        if (genre[0] && n + 2 + (int)strlen(genre) <= TCOLS && !c.nTag)
            n += snprintf(info + n, sizeof(info) - n, "%s%s", n ? "  " : "", genre);
        setLine(c.info, TCOLS, info);
        layoutCard();
        if (langText(t, "desc", v, sizeof(v)))
        {
            // wrap twice: card width and details page width (v is modified by the first pass
            // only in line breaks, which both passes treat as spaces)
            c.nDesc = wrapDescription(v, c.desc, TCOLS);
            c.nDDesc = wrapDescription(v, c.ddesc, DCOLS);
        }
        restartDescScroll();
    }

    // ------------------------------------------------------------------ pictures
    static uint16_t *thumbPx(int slot) { return s_thumbPx + slot * TW * TH; }

    static int thumbSlotOf(int entry)
    {
        for (int k = 0; k < N_THUMBS; k++)
            if (s_thumbs[k].entry == entry)
                return k;
        return -1;
    }

    // A free strip slot, or the one furthest from the highlight (farther than d).
    static int freeThumbSlot(int d)
    {
        int slot = -1, far = d;
        for (int k = 0; k < N_THUMBS; k++)
        {
            if (s_thumbs[k].entry < 0)
                return k;
            int dist = abs(s_thumbs[k].entry - s_sel);
            if (dist > far)
                far = dist, slot = k;
        }
        return slot;
    }

    static inline void unpack(uint16_t v, int &r, int &g, int &b)
    {
        r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31;
    }

    // Box-filter src (w x h) into dst (dw x dh, stride dstride).
    static void downscale(const uint16_t *src, int w, int h, uint16_t *dst, int dw, int dh, int dstride)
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
                        int pr, pg, pb;
                        unpack(src[sy * w + sx], pr, pg, pb);
                        r += pr, g += pg, b += pb, n++;
                    }
                dst[y * dstride + x] = (uint16_t)(((r / n) << 10) | ((g / n) << 5) | (b / n));
            }
        }
    }

    // Fit w x h into bw x bh keeping the aspect.
    static void fitInto(int w, int h, int bw, int bh, int &fw, int &fh)
    {
        if (w * bh > h * bw)
            fw = bw, fh = h * bw / w;
        else
            fh = bh, fw = w * bh / h;
        if (fw < 1)
            fw = 1;
        if (fh < 1)
            fh = 1;
    }

    // Start reading entry i's box art into s_stage.
    static void startArt(int i)
    {
        s_job.entry = i;
        s_job.row = 0;
        s_job.w = s_job.h = 0;
    }

    // One slice of the box art job; true when a file was read.
    static bool artSlice()
    {
        ArtJob &j = s_job;
        const int i = j.entry;
        metaPath(i, "images/160", ".555");
        if (j.w == 0)
        {
            uint16_t wh[2];
            if (!readPathAt(0, wh, 4) || wh[0] == 0 || wh[0] > ART_W || wh[1] == 0 || wh[1] > ART_H)
            {
                s_ent[i].has &= ~HAS_ART; // unusable
                j.entry = -1;
                return true;
            }
            j.w = wh[0], j.h = wh[1];
        }
        int rows = j.h - j.row < ROWS_PER_TICK ? j.h - j.row : ROWS_PER_TICK;
        if (!readPathAt(4 + (uint32_t)j.row * j.w * 2, s_stage + j.row * j.w, rows * j.w * 2))
        {
            s_ent[i].has &= ~HAS_ART;
            j.entry = -1;
            return true;
        }
        j.row += rows;
        if (j.row < j.h)
            return true;
        // done: a strip tile, and the whole picture when it is the highlighted game's
        int slot = thumbSlotOf(i);
        if (slot < 0)
            slot = freeThumbSlot(abs(i - s_sel));
        if (slot >= 0)
        {
            int fw, fh;
            fitInto(j.w, j.h, TW, TH, fw, fh);
            downscale(s_stage, j.w, j.h, thumbPx(slot), fw, fh, TW);
            s_thumbs[slot] = {i, true, (uint8_t)fw, (uint8_t)fh};
        }
        if (i == s_sel)
        {
            uint16_t *t = s_art;
            s_art = s_stage;
            s_stage = t;
            s_artEntry = i, s_artW = j.w, s_artH = j.h, s_artAt = s_now;
            // filtered copies at the sizes it is shown at: no broken small print
            fitInto(j.w, j.h, PW, PH, s_pvW, s_pvH);
            downscale(s_art, j.w, j.h, s_artPv, s_pvW, s_pvH, s_pvW);
            fitInto(j.w, j.h, DAW, DAH, s_dtW, s_dtH);
            downscale(s_art, j.w, j.h, s_artDt, s_dtW, s_dtH, s_dtW);
        }
        j.entry = -1;
        return true;
    }

    // A strip tile from the clip's thumbnail (games with a clip and no box art).
    static bool loadR8mThumb(int i)
    {
        int slot = freeThumbSlot(abs(i - s_sel));
        if (slot < 0)
            return false;
        R8mHeader h;
        bool ok = readR8mHeader(i, h) && readPathAt(sizeof(R8mHeader), thumbPx(slot), TW * TH * 2);
        s_thumbs[slot] = {i, ok, (uint8_t)TW, (uint8_t)TH};
        return true;
    }

    // Load the nearest missing strip picture around the highlight; true when a file was read.
    static bool loadOneThumb()
    {
        for (int d = 0; d <= 3; d++)
        {
            for (int sgn = 0; sgn < (d ? 2 : 1); sgn++)
            {
                int i = s_sel + (sgn ? -d : d);
                if (!isFile(i))
                    continue;
                if (identify(i))
                    return true; // its CRC first
                if (thumbSlotOf(i) >= 0 || !(hasMeta(i, HAS_ART) || hasMeta(i, HAS_R8M)))
                    continue;
                if (freeThumbSlot(d) < 0)
                    return false;
                if (hasMeta(i, HAS_ART))
                {
                    if (s_job.entry != i)
                        startArt(i);
                    return artSlice();
                }
                return loadR8mThumb(i);
            }
        }
        return false;
    }

    static void openPreview(int i)
    {
        s_prev.entry = i;
        s_prev.frames = 0;
        s_prev.front = s_prev.back = -1;
        s_prev.fade = -1;
        R8mHeader h;
        if (!hasMeta(i, HAS_R8M) || !readR8mHeader(i, h) || h.pw != PW || h.ph != PH || h.frames == 0)
            return;
        s_prev.frames = h.frames;
        s_prev.ticks = h.ticks ? h.ticks : 1;
        s_prev.xfade = (h.flags & 1) != 0;
    }

    static uint32_t frameOffset(int f)
    {
        return sizeof(R8mHeader) + TW * TH * 2 + (uint32_t)f * PW * PH * 2;
    }

    static void swapPreview()
    {
        uint16_t *t = s_pv[0];
        s_pv[0] = s_pv[1];
        s_pv[1] = t;
        s_prev.front = s_prev.back;
        s_prev.back = -1;
        s_prev.fade = -1;
        s_prev.shownAt = s_now;
    }

    // One slice of the preview clip; true when a file was read.
    static bool streamPreview()
    {
        Preview &p = s_prev;
        if (p.frames == 0)
            return false;
        int want = p.front < 0 ? 0 : (p.front + 1) % p.frames;
        if (p.front >= 0 && p.frames == 1)
            return false; // a still: done
        if (p.back != want)
        {
            p.back = want;
            p.backRows = 0;
        }
        if (p.backRows < PH)
        {
            int rows = PH - p.backRows < ROWS_PER_TICK ? PH - p.backRows : ROWS_PER_TICK;
            metaPath(p.entry, "video", ".r8m");
            if (!readPathAt(frameOffset(p.back) + p.backRows * PW * 2, s_pv[1] + p.backRows * PW, rows * PW * 2))
            {
                p.frames = 0; // unreadable: show no preview rather than retry every frame
                return true;
            }
            p.backRows += rows;
            if (p.backRows < PH)
                return true;
        }
        if (p.front < 0)
        {
            swapPreview(); // the first frame: show it at once
            return true;
        }
        if (p.fade >= 0)
        {
            p.fade += 256 / XFADE_FRAMES;
            if (p.fade >= 256)
                swapPreview();
            return false;
        }
        if (s_now - p.shownAt >= p.ticks)
        {
            if (p.xfade)
                p.fade = 0;
            else
                swapPreview();
        }
        return false;
    }

    // Background work for the rest of the folder: CRCs, then crc.idx.
    static bool backgroundSlice()
    {
        // nearest unknown first, both directions
        for (int d = 0; d < s_count; d++)
        {
            for (int sgn = 0; sgn < 2; sgn++)
            {
                int i = s_sel + (sgn ? -d : d);
                if (i < 0 || i >= s_count || (sgn && d == 0))
                    continue;
                if (identify(i))
                    return true;
            }
        }
        if (s_idxDirty)
        {
            saveIndex();
            return true;
        }
        return false;
    }

    // ------------------------------------------------------------------ public
    bool begin(Frens::RomLister &list, const char *dirName)
    {
        char cwd[FF_MAX_LFN + 1];
        if (f_getcwd(cwd, sizeof(cwd)) != FR_OK)
            snprintf(cwd, sizeof(cwd), "%s", dirName ? dirName : "/");
        if (s_active && !s_dirty && s_list == &list && (int)list.Count() == s_count && strcmp(cwd, s_dir) == 0)
            return true;
        if (s_active)
            saveIndex(); // the previous folder's new CRCs
        s_active = false;
        const int count = (int)list.Count();
        auto *entries = list.GetEntries();
        int files = 0;
        for (int i = 0; i < count; i++)
            files += !entries[i].IsDirectory;
        if (files == 0)
            return false;
        if (!allocate())
            return false;
        // the cover view needs the metadata folder
        if (f_stat(META_DIR, &s_sc->fno) != FR_OK || !(s_sc->fno.fattrib & AM_DIR))
        {
            printf("Covers: no %s on the card, plain list\n", META_DIR);
            return false;
        }
        if (count > s_entCap)
        {
            Frens::f_free(s_ent);
            s_ent = (Entry *)Frens::f_malloc(sizeof(Entry) * count);
            s_entCap = s_ent ? count : 0;
            if (!s_ent)
                return false;
        }
        memset(s_ent, 0, sizeof(Entry) * count);
        s_list = &list;
        s_count = count;
        snprintf(s_dir, sizeof(s_dir), "%s", cwd);
        // size and date of every rom, for crc.idx: one pass over the folder
        if (f_opendir(&s_sc->dir, ".") == FR_OK)
        {
            int start = 0;
            while (f_readdir(&s_sc->dir, &s_sc->fno) == FR_OK && s_sc->fno.fname[0])
            {
                if (s_sc->fno.fattrib & AM_DIR)
                    continue;
                // listings are mostly in folder order: search on from the last match
                for (int k = 0; k < count; k++)
                {
                    int i = (start + k) % count;
                    if (!entries[i].IsDirectory && strcmp(entries[i].Path, s_sc->fno.fname) == 0)
                    {
                        s_ent[i].size = (uint32_t)s_sc->fno.fsize;
                        s_ent[i].stamp = ((uint32_t)s_sc->fno.fdate << 16) | s_sc->fno.ftime;
                        start = i + 1;
                        break;
                    }
                }
            }
            f_closedir(&s_sc->dir);
        }
        loadIndex();
        s_idxDirty = false;
        const char *leaf = strrchr(cwd, '/');
        leaf = (leaf && leaf[1]) ? leaf + 1 : r8lang::T(r8lang::CB_SD_CARD);
        int n = r8ui::encodeText(leaf, s_dirEnc, sizeof(s_dirEnc) - 1);
        s_dirEnc[n] = 0;
        resetPictures();
        s_dirty = false;
        s_active = true;
        s_sel = -1;
        printf("Covers: %d entries in %s\n", count, cwd);
        return true;
    }

    void invalidate()
    {
        s_dirty = true;
    }

    void end()
    {
        if (s_active)
            saveIndex();
        s_active = false;
        s_dirty = true;
        s_list = nullptr;
        freeAll();
    }

    bool active() { return s_active; }

    // A hint line that fits the screen: the pairs get one space between them when two do not fit.
    static void hintEncode(const char *s, uint8_t *dst, int cap)
    {
        const int maxGlyphs = (320 - 14 - 6) / 6;
        int n = r8ui::encodeText(s, dst, cap - 1);
        if (n > maxGlyphs)
        {
            char t[96];
            int k = 0;
            for (int i = 0; s[i] && k < (int)sizeof(t) - 1; i++)
                if (!(s[i] == ' ' && s[i + 1] == ' '))
                    t[k++] = s[i];
            t[k] = 0;
            n = r8ui::encodeText(t, dst, cap - 1);
        }
        dst[n] = 0;
    }

    void setHints(const char *a, const char *b)
    {
        // also called when the browser comes back from the settings: a new language redoes the card
        if (s_lang != r8lang::current)
        {
            s_lang = r8lang::current;
            if (s_card)
                s_card->entry = -1;
            if (s_active)
            {
                // the root folder is called SD KARTE / SD CARD
                const char *leaf = strrchr(s_dir, '/');
                leaf = (leaf && leaf[1]) ? leaf + 1 : r8lang::T(r8lang::CB_SD_CARD);
                int n = r8ui::encodeText(leaf, s_dirEnc, sizeof(s_dirEnc) - 1);
                s_dirEnc[n] = 0;
            }
        }
        char s[96];
        // B first: left to right as on the pad
        snprintf(s, sizeof(s), r8lang::T(r8lang::CB_HINTS), b, a);
        hintEncode(s, s_hint, sizeof(s_hint));
        snprintf(s, sizeof(s), r8lang::T(r8lang::CB_FHINTS), b, a);
        hintEncode(s, s_fhint, sizeof(s_fhint));
        snprintf(s, sizeof(s), r8lang::T(r8lang::CB_DHINTS), b, a);
        hintEncode(s, s_dhint, sizeof(s_dhint));
    }

    void select(int index)
    {
        if (!s_active || index < 0 || index >= s_count || index == s_sel)
            return;
        const int prev = s_sel;
        s_sel = index;
        s_changedAt = s_now;
        s_details = false;
        if (prev < 0)
            s_scroll = index * 256; // first show: no slide
        else if (index - prev > 2 || index - prev < -2)
            s_scroll = (index - (index > prev ? 1 : -1)) * 256; // a page or wrap round slides over the last step only
        setCounter();
        loadCard(index, false);
    }

    static void tickDescScroll()
    {
        const Card &c = *s_card;
        const int room = PY + PH - 4 - c.yDesc;
        const int over = c.nDesc * LINE_H - room;
        if (c.entry != s_sel || !c.full || over <= 0)
        {
            s_descOff = 0;
            return;
        }
        int t = s_now - s_descPhaseAt;
        switch (s_descPhase)
        {
        case 0: // resting at the top
            if (t >= SCROLL_WAIT)
                s_descPhase = 1, s_descPhaseAt = s_now;
            break;
        case 1: // scrolling
            s_descOff = t / SCROLL_SPEED;
            if (s_descOff >= over)
                s_descOff = over, s_descPhase = 2, s_descPhaseAt = s_now;
            break;
        case 2: // resting at the end
            if (t >= SCROLL_HOLD)
                s_descPhase = 3, s_descPhaseAt = s_now;
            break;
        default: // fading out, then back to the top
            if (t >= 16)
                s_descOff = 0, s_descPhase = 0, s_descPhaseAt = s_now;
            break;
        }
    }

    static void tickDetailsScroll()
    {
        // after 5 s without input the description creeps up by itself (7.5 px/s); row()
        // clamps the target to the end of the text once it knows the window
        if (s_now - s_dInputAt > 300 && (s_now & 7) == 0)
            s_dTarget += 1;
        int d = s_dTarget - s_dOff;
        int step = d / 3;
        if (step == 0 && d)
            step = d > 0 ? 1 : -1;
        s_dOff += step;
    }

    void tick(int frame)
    {
        s_now = frame;
        if (!s_active || s_sel < 0)
            return;
        int target = s_sel * 256, d = target - s_scroll;
        if (d)
        {
            int step = d / 4;
            if (step == 0)
                step = d > 0 ? 1 : -1;
            if (step > 0 && step < 8 && d > 8)
                step = 8;
            if (step < 0 && step > -8 && d < -8)
                step = -8;
            s_scroll += step;
        }
        tickDescScroll();
        if (s_details)
            tickDetailsScroll();
        // the highlighted game first, then its neighbours' pictures
        if (identify(s_sel))
            return;
        bool settled = frame - s_changedAt >= SETTLE;
        if (settled && (!s_card->full || s_card->entry != s_sel))
        {
            loadCard(s_sel, true);
            return;
        }
        if (s_job.entry >= 0 && s_job.entry == s_sel)
        {
            artSlice(); // the highlighted game's art, already under way
            return;
        }
        if (loadOneThumb())
            return; // one file read per frame keeps the strip smooth
        if (!settled)
            return;
        if (hasMeta(s_sel, HAS_ART) && s_artEntry != s_sel)
        {
            if (s_job.entry != s_sel)
                startArt(s_sel);
            artSlice();
            return;
        }
        if (s_prev.entry != s_sel)
        {
            openPreview(s_sel);
            return;
        }
        if (streamPreview())
            return;
        if (frame - s_changedAt >= 30)
            backgroundSlice();
    }

    int idleFrames() { return 60 * 60; }

    bool canOpenDetails()
    {
        return s_active && isFile(s_sel);
    }

    void openDetails()
    {
        if (!canOpenDetails())
            return;
        s_details = true;
        s_detailsAt = s_now;
        s_dOff = s_dTarget = 0;
        s_dInputAt = s_now;
        s_changedAt = s_now - SETTLE; // load what is missing at once
    }

    bool detailsOpen() { return s_active && s_details; }

    DetailsAction detailsInput(bool up, bool down, bool play, bool back)
    {
        if (!s_details)
            return DETAILS_NONE;
        if (play)
        {
            s_details = false;
            return DETAILS_PLAY;
        }
        if (back)
        {
            s_details = false;
            return DETAILS_CLOSE;
        }
        if (up || down)
        {
            s_dInputAt = s_now;
            s_dTarget += down ? 2 * LINE_H : -2 * LINE_H;
            if (s_dTarget < 0)
                s_dTarget = 0;
        }
        return DETAILS_NONE;
    }

    // ------------------------------------------------------------------ drawing
    static inline void put555(int x, uint16_t v, int a)
    {
        if (x < 0 || x >= r8ui::W)
            return;
        C3 c = {((v >> 10) & 31) << 3 | ((v >> 12) & 7), ((v >> 5) & 31) << 3 | ((v >> 7) & 7), (v & 31) << 3 | ((v >> 2) & 7)};
        if (a >= 256)
            r8ui::R[x] = c.r, r8ui::G[x] = c.g, r8ui::B[x] = c.b;
        else
            r8ui::blendPx(x, c, a);
    }

    static inline uint32_t noise()
    {
        s_noise ^= s_noise << 13;
        s_noise ^= s_noise >> 17;
        s_noise ^= s_noise << 5;
        return s_noise;
    }

    static inline int fadeIn(int since, int frames)
    {
        int a = since * 256 / frames;
        return a < 0 ? 0 : (a > 256 ? 256 : a);
    }

    // Row r of a picture (w x h) shown at dw x dh at x0: nearest neighbour.
    static void pictureRow(const uint16_t *px, int w, int h, int x0, int dw, int dh, int r, int alpha)
    {
        if (r < 0 || r >= dh)
            return;
        const uint16_t *src = px + (r * h / dh) * w;
        uint32_t step = ((uint32_t)w << 16) / dw, sx = 0;
        for (int xx = 0; xx < dw; xx++, sx += step)
            put555(x0 + xx, src[sx >> 16], alpha);
    }

    static void glowRow(int y, int x0, int y0, int w, int h)
    {
        if (y < y0 - 3 || y >= y0 + h + 3)
            return;
        const bool inside = y >= y0 && y < y0 + h;
        const int dy = y < y0 ? y0 - y : (y >= y0 + h ? y - (y0 + h - 1) : 0);
        for (int x = x0 - 3; x < x0 + w + 3; x++)
        {
            if (inside && x == x0)
                x = x0 + w; // skip the picture
            int dx = x < x0 ? x0 - x : (x >= x0 + w ? x - (x0 + w - 1) : 0);
            int dd = dx > dy ? dx : dy;
            if (dd > 0 && dd < 4 && x >= 0 && x < r8ui::W)
                r8ui::blendPx(x, GLOW, (4 - dd) * 40);
        }
    }

    static void previewRow(int y, int frame)
    {
        glowRow(y, PX, PY, PW, PH);
        if (y < PY || y >= PY + PH)
            return;
        const int r = y - PY;
        const Preview &p = s_prev;
        if (p.entry == s_sel && p.front >= 0)
        {
            const uint16_t *a = s_pv[0] + r * PW;
            int in = (frame - p.shownAt) * 16; // the first frame fades up from the dark screen
            if (p.front != 0 || p.frames == 1 || in > 256)
                in = 256;
            if (p.fade >= 0)
            {
                const uint16_t *b = s_pv[1] + r * PW;
                for (int x = 0; x < PW; x++)
                {
                    put555(PX + x, a[x], 256);
                    put555(PX + x, b[x], p.fade);
                }
            }
            else
            {
                for (int x = 0; x < PW; x++)
                {
                    r8ui::R[PX + x] = r8ui::G[PX + x] = r8ui::B[PX + x] = 0;
                    put555(PX + x, a[x], in < 0 ? 0 : in);
                }
            }
            return;
        }
        if (s_artEntry == s_sel && (p.entry != s_sel || p.frames == 0))
        {
            // no clip: the box art on a dark screen, with soft scan lines
            const int fw = s_pvW, fh = s_pvH;
            const int x0 = PX + (PW - fw) / 2, y0 = (PH - fh) / 2;
            for (int x = 0; x < PW; x++)
                r8ui::R[PX + x] = 8, r8ui::G[PX + x] = 4, r8ui::B[PX + x] = 18;
            int a = fadeIn(frame - s_artAt, 16);
            if (r & 1)
                a = a * 220 >> 8;
            pictureRow(s_artPv, fw, fh, x0, fw, fh, r - y0, a);
            return;
        }
        // no picture (yet): a dim, moving snow, like a TV between channels
        for (int x = 0; x < PW; x++)
        {
            int v = noise() & 31;
            r8ui::R[PX + x] = (uint8_t)(17 + v), r8ui::G[PX + x] = (uint8_t)(17 + v), r8ui::B[PX + x] = (uint8_t)(18 + v); // grey snow on mask black
        }
        bool known = !isFile(s_sel) || s_ent[s_sel].state >= CRC_PROBED;
        if (known && !hasMeta(s_sel, HAS_ART) && !hasMeta(s_sel, HAS_R8M))
        {
            static uint8_t noPreview[24];
            static int noPreviewLang = -1;
            if (noPreviewLang != r8lang::current)
            {
                noPreviewLang = r8lang::current;
                setLine(noPreview, sizeof(noPreview) - 1, r8lang::T(r8lang::CB_NO_PREVIEW));
            }
            int n = (int)strlen((const char *)noPreview);
            r8ui::text6Row(y, noPreview, PX + (PW - r8ui::text6Width(n)) / 2, PY + PH / 2 - 4, r8ui::DIMTEXT, 200);
        }
    }

    // Description lines in a window [wy0, wy1), scrolled by off, edges faded.
    static void descRow(int y, const uint8_t (*lines)[DCOLS + 1], int n, int tx, int wy0, int wy1, int off, int alpha)
    {
        // unscrolled, the first line's accents stand in the two rows above the window
        if (y < wy0 - (off == 0 ? 2 : 0) || y >= wy1 || alpha <= 0)
            return;
        const int edge = LINE_H;
        int a = alpha;
        if (y - wy0 < edge && off > 0)
            a = a * (y - wy0 + 1) / (edge + 1);
        if (wy1 - 1 - y < edge && (n * LINE_H - off) > (wy1 - wy0))
            a = a * (wy1 - y) / (edge + 1);
        // lines whose rows (ty-2 .. ty+10) cover y
        int first = (y - wy0 + off - 10) / LINE_H;
        if (first < 0)
            first = 0;
        for (int k = first; k < n && k <= first + 2; k++)
        {
            int ty = wy0 + k * LINE_H - off;
            if (lines[k][0])
                r8ui::text6Row(y, lines[k], tx, ty, r8ui::DIMTEXT, a);
        }
    }

    static void infoRow(int y)
    {
        r8ui::glassRow(y, 214, IX0, IX1, PY - 1, PY + PH + 1);
        if (y < PY || y >= PY + PH || s_card->entry != s_sel)
            return;
        const Card &c = *s_card;
        const int a = fadeIn(s_now - c.shownAt, 10);
        for (int k = 0; k < c.nTitle; k++)
            r8ui::text6Row(y, c.title[k], TX, c.yTitle + 11 * k, r8ui::CREAM, a);
        for (int k = 0; k < c.nTag; k++)
            r8ui::text6Row(y, c.tag[k], TX, c.yTag + 10 * k, r8ui::CYAN, a);
        if (c.info[0])
            r8ui::text6Row(y, c.info, TX, c.yInfo, r8ui::AMBER, a);
        int da = a;
        if (s_descPhase == 3)
            da = da * (16 - (s_now - s_descPhaseAt)) / 16;
        descRow(y, c.desc, c.nDesc, TX, c.yDesc, PY + PH - 4, s_descOff, da);
    }

    // A generated cover for entries without one: a gradient tile with the initials, or for a
    // folder a folder.
    static void plainCoverRow(int i, int sr, int x0, int w, int alpha)
    {
        auto *e = entryAt(i);
        const bool dir = e && e->IsDirectory;
        // brand pack colours: games on chocolate, folders on mask black with a glow-halo edge
        const C3 c0 = dir ? C3{17, 17, 18} : C3{74, 52, 40};
        const C3 c1 = dir ? C3{40, 52, 72} : C3{120, 92, 72};
        char ini[3] = {0, 0, 0};
        if (e && !dir)
        {
            // initials of the first two words ("egle pari ielai" -> EP), or the first two letters
            char words[ROMLISTER_MAXPATH];
            prettyName(e->Path, words, sizeof(words));
            int n = 0;
            bool start = true;
            for (const char *q = words; *q && n < 2; q++)
            {
                char ch = *q;
                if (ch >= 'a' && ch <= 'z')
                    ch -= 32;
                bool alnum = (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9');
                if (alnum && start)
                    ini[n++] = ch;
                start = !alnum && ch == ' ';
            }
            if (n == 1)
                for (const char *q = words + 1; *q && n < 2; q++)
                {
                    char ch = *q >= 'a' && *q <= 'z' ? *q - 32 : *q;
                    if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))
                        ini[n++] = ch;
                }
        }
        const int iniX = (TW - (ini[1] ? 22 : 10)) / 2, iniY = (TH - 14) / 2;
        for (int xx = 0; xx < w; xx++)
        {
            const int u = xx * TW / w; // tile space, 64 x 60
            C3 c = r8ui::mix(c0, c1, (u + sr) * 256 / (TW + TH));
            if (dir)
            {
                bool tab = sr >= 18 && sr < 23 && u >= 16 && u < 30;
                bool body = sr >= 22 && sr < 44 && u >= 16 && u < 48;
                if (tab || body)
                    c = (sr == 22 && u >= 30) || sr == 43 || u == 16 || u == 47 ? C3{160, 128, 62} : r8ui::AMBER;
            }
            else if (sr >= iniY && sr < iniY + 14 && u >= iniX)
            {
                // initials at 2x
                int gx = (u - iniX) / 2, gi = gx / 6, gc = gx % 6;
                if (gi < 2 && ini[gi] && gc < 5)
                {
                    uint8_t sl = r8ui::fontSlice(ini[gi], (sr - iniY) / 2);
                    if (sl & (1 << (gc + 1)))
                        c = r8ui::CREAM;
                }
            }
            if (x0 + xx >= 0 && x0 + xx < r8ui::W)
                r8ui::blendPx(x0 + xx, c, alpha);
        }
    }

    static void stripRow(int y)
    {
        if (y < STRIP_CY - TH / 2 - 2 || y > STRIP_CY + TH / 2 + 2 + REFLECT + 2)
            return;
        const int base = s_scroll >> 8;
        // far ones first, so nearer covers draw over them while they slide
        for (int ring = 4; ring >= 0; ring--)
        {
            for (int side = 0; side < (ring ? 2 : 1); side++)
            {
                int i = side ? base - ring : base + ring;
                if (i < 0 || i >= s_count)
                    continue;
                int d = i * 256 - s_scroll; // 8.8 distance from the centre
                int ad = d < 0 ? -d : d;
                if (ad > 3 * 256)
                    continue;
                // slot geometry, interpolated
                int k = ad >> 8, t = ad & 255;
                int off = SLOT[k] + (((SLOT[k + 1 > 3 ? 3 : k + 1] - SLOT[k]) * t) >> 8);
                int cx = 160 + (d < 0 ? -off : off);
                int tt = ad > 256 ? 256 : ad;
                const int scale = 256 - ((64 * tt) >> 8); // 1.0 in the centre, 0.75 beside it
                const int slot = thumbSlotOf(i);
                const bool pic = slot >= 0 && s_thumbs[slot].ok;
                const int pw = pic ? s_thumbs[slot].w : TW, ph = pic ? s_thumbs[slot].h : TH;
                int w = pw * scale >> 8, h = ph * scale >> 8;
                if (w < 1 || h < 1)
                    continue;
                int x0 = cx - w / 2, y0 = STRIP_CY + (TH * scale >> 8) / 2 - h; // stand on the floor line
                int alpha = 256 - ((ad > 512 ? 512 : ad) * 110 >> 9);
                const bool loading = isFile(i) && !pic && (s_ent[i].state < CRC_PROBED || hasMeta(i, HAS_ART) || hasMeta(i, HAS_R8M));
                if (y >= y0 && y < y0 + h)
                {
                    int sr = (y - y0) * ph / h;
                    if (pic)
                    {
                        const uint16_t *src = thumbPx(slot) + sr * TW;
                        uint32_t step = ((uint32_t)pw << 16) / w, sx = 0;
                        for (int xx = 0; xx < w; xx++, sx += step)
                            put555(x0 + xx, src[sx >> 16], alpha);
                    }
                    else if (!loading)
                        plainCoverRow(i, sr, x0, w, alpha);
                    else
                    {
                        // still being read: a dark tile with a faint sweep
                        int sweep = (s_now * 3) % (w + 40) - 20;
                        for (int xx = 0; xx < w; xx++)
                            if (x0 + xx >= 0 && x0 + xx < r8ui::W)
                            {
                                int dd = abs(xx - sweep);
                                r8ui::blendPx(x0 + xx, dd < 10 ? C3{60, 56, 52} : C3{28, 26, 26}, alpha);
                            }
                    }
                }
                if (ad < 128)
                {
                    // frame: pink outside, cream inside
                    bool rowEdge = y == y0 - 2 || y == y0 - 1 || y == y0 + h || y == y0 + h + 1;
                    bool inner = y == y0 - 1 || y == y0 + h;
                    if (y >= y0 - 2 && y <= y0 + h + 1)
                    {
                        for (int x = x0 - 2; x < x0 + w + 2; x++)
                        {
                            bool colEdge = x < x0 || x >= x0 + w;
                            if (!(rowEdge || colEdge) || x < 0 || x >= r8ui::W)
                                continue;
                            bool in = inner ? (x >= x0 - 1 && x <= x0 + w) : (x == x0 - 1 || x == x0 + w) && !rowEdge;
                            r8ui::blendPx(x, in ? r8ui::CREAM : r8ui::PINK, 230);
                        }
                    }
                    // reflection on the floor
                    int ry = y - (y0 + h + 3);
                    if (pic && ry >= 0 && ry < REFLECT)
                    {
                        int sr = (h - 1 - ry) * ph / h;
                        const uint16_t *src = thumbPx(slot) + sr * TW;
                        int a = (REFLECT - ry) * 70 / REFLECT;
                        uint32_t step = ((uint32_t)pw << 16) / w, sx = 0;
                        for (int xx = 0; xx < w; xx++, sx += step)
                            put555(x0 + xx, src[sx >> 16], a);
                    }
                }
            }
        }
    }

    static void hintRow(int y, const uint8_t *hint, int foot)
    {
        if (y < foot - 2 || y >= foot + 10)
            return;
        // "KEY WORD  KEY WORD ...": the button names in amber, their words in cream
        int x = 14, token = -1;
        for (int i = 0; hint[i]; i++, x += 6)
        {
            if (hint[i] == ' ')
                continue;
            if (i == 0 || hint[i - 1] == ' ')
                token++;
            uint8_t one[2] = {hint[i], 0};
            r8ui::text6Row(y, one, x, foot, (token & 1) ? r8ui::CREAM : r8ui::AMBER);
        }
    }

    static void headerRow(int y, int frame)
    {
        int g = frame % 480; // a glint every 8 s
        int lw = r8ui::logoWidth(r8ui::LOGO_MENU);
        int glint = g < 36 ? 12 - 20 + g * (lw + 40) / 36 : r8ui::NO_GLINT;
        r8ui::logoRow(y, r8ui::LOGO_MENU, 12, 2, 256, glint);
        // the folder, then the position in it (the foot is full with the Latvian hints)
        const int cn = (int)strlen((const char *)s_counter), cw = r8ui::text6Width(cn);
        int dn = (int)strlen((const char *)s_dirEnc);
        r8ui::text6Row(y, s_dirEnc, 306 - cw - (cn ? 12 : 0) - r8ui::text6Width(dn), 8, r8ui::CYAN);
        r8ui::text6Row(y, s_counter, 306 - cw, 8, r8ui::DIMTEXT);
    }

    // Encoded text at 2x (12 px pitch), with a shadow.
    static void text12Row(int y, const uint8_t *s, int tx, int ty, C3 c, int alpha)
    {
        if (alpha <= 0 || y < ty - 4 || y > ty + 20)
            return;
        for (int pass = 0; pass < 2; pass++)
        {
            const int o = pass == 0 ? 2 : 0;
            const int gy = y - ty - o;
            const int r = gy >= 0 ? gy / 2 : -((1 - gy) / 2); // floor(gy / 2)
            const C3 col = pass == 0 ? r8ui::SHADOW : c;
            const int a = pass == 0 ? (alpha * 170) >> 8 : alpha;
            int x = tx + o - 2;
            for (int i = 0; s[i]; i++, x += 12)
            {
                uint8_t slice = r8ui::glyphSlice(s[i], r);
                for (int b = 0; slice; b++, slice >>= 1)
                    if (slice & 1)
                        for (int k = 0; k < 2; k++)
                            if (x + 2 * b + k >= 0 && x + 2 * b + k < r8ui::W)
                                r8ui::blendPx(x + 2 * b + k, col, a);
            }
        }
    }

    // A five-point star, 7 x 7, filled to `fill` (0 empty, 1 half, 2 full).
    static void starRow(int y, int x0, int y0, int fill)
    {
        static const uint8_t STAR[7] = {0x08, 0x08, 0x7F, 0x3E, 0x1C, 0x36, 0x41};
        int r = y - y0;
        if (r < 0 || r >= 7)
            return;
        for (int b = 0; b < 7; b++)
        {
            if (!(STAR[r] & (0x40 >> b)))
                continue;
            bool on = fill == 2 || (fill == 1 && b < 4);
            if (x0 + b >= 0 && x0 + b < r8ui::W)
                r8ui::blendPx(x0 + b, on ? r8ui::AMBER : C3{80, 82, 86}, 240);
        }
    }

    static void detailsRow(int y, int frame)
    {
        const Card &c = *s_card;
        const int fa = fadeIn(frame - s_detailsAt, 12);
        // dim the scene and lay the page on glass
        r8ui::scaleRow(256 - (fa * 150 >> 8));
        headerRow(y, frame);
        r8ui::glassRow(y, fa * 200 >> 8, 8, 312, 22, 218);
        if (fa <= 0)
            return;
        // box art
        if (s_artEntry == s_sel)
        {
            const int fw = s_dtW, fh = s_dtH;
            const int x0 = DAX + (DAW - fw) / 2, y0 = DAY;
            glowRow(y, x0, y0, fw, fh);
            pictureRow(s_artDt, fw, fh, x0, fw, fh, y - y0, fa);
            int ry = y - (y0 + fh + 2);
            if (ry >= 0 && ry < 10)
            {
                const uint16_t *src = s_artDt + (fh - 1 - ry) * fw;
                int a = (10 - ry) * 60 / 10 * fa >> 8;
                for (int xx = 0; xx < fw; xx++)
                    put555(x0 + xx, src[xx], a);
            }
        }
        else if (y >= DAY && y < DAY + 160)
        {
            // no box art: the generated tile, large
            int slotless = s_sel;
            plainCoverRow(slotless, (y - DAY) * TH / 160, DAX + 6, 108, fa);
        }
        if (c.entry != s_sel)
            return;
        // title: 2x when it fits on two lines of 13, else 1x
        int ty = DAY + 2;
        bool big = true;
        for (int k = 0; k < c.nTitle; k++)
            if (strlen((const char *)c.title[k]) > 13)
                big = false;
        if (big)
        {
            for (int k = 0; k < c.nTitle; k++)
                text12Row(y, c.title[k], DTX, ty + 20 * k, r8ui::CREAM, fa);
            ty += 20 * c.nTitle + 2;
        }
        else
        {
            for (int k = 0; k < c.nTitle; k++)
                r8ui::text6Row(y, c.title[k], DTX, ty + 11 * k, r8ui::CREAM, fa);
            ty += 11 * c.nTitle + 3;
        }
        for (int k = 0; k < c.nTag; k++)
            r8ui::text6Row(y, c.tag[k], DTX, ty + 10 * k, r8ui::CYAN, fa);
        ty += 10 * c.nTag + 5;
        // fields: label in amber, value in cream
        struct Field
        {
            const char *label;
            const uint8_t *value;
        };
        static uint8_t L_GENRE[10], L_PLAYERS[10], L_YEAR[10], L_BY[10], L_PUB[10], L_RATING[10];
        static int labelsLang = -1;
        if (labelsLang != r8lang::current)
        {
            labelsLang = r8lang::current;
            setLine(L_GENRE, 9, r8lang::T(r8lang::CB_GENRE));
            setLine(L_PLAYERS, 9, r8lang::T(r8lang::CB_PLAYERS));
            setLine(L_YEAR, 9, r8lang::T(r8lang::CB_RELEASED));
            setLine(L_BY, 9, r8lang::T(r8lang::CB_BY));
            setLine(L_PUB, 9, r8lang::T(r8lang::CB_PUBLISHER));
            setLine(L_RATING, 9, r8lang::T(r8lang::CB_RATING));
        }
        const int VX = 60; // values beside the labels (nine letters at most)
        const Field fields[] = {{(const char *)L_GENRE, c.genre},
                                {(const char *)L_PLAYERS, c.players},
                                {(const char *)L_YEAR, c.released},
                                {(const char *)L_BY, c.developer},
                                {(const char *)L_PUB, strcmp((const char *)c.publisher, (const char *)c.developer) ? c.publisher : nullptr}};
        for (const Field &f : fields)
        {
            if (!f.value || !f.value[0])
                continue;
            r8ui::text6Row(y, (const uint8_t *)f.label, DTX, ty, r8ui::AMBER, fa);
            // values beside the labels; long ones are cut at the panel edge
            uint8_t v[DCOLS + 1];
            int n = (int)strlen((const char *)f.value);
            int room = DCOLS - VX / 6;
            memcpy(v, f.value, n > room ? room : n);
            v[n > room ? room : n] = 0;
            r8ui::text6Row(y, v, DTX + VX, ty, r8ui::CREAM, fa);
            ty += LINE_H;
        }
        if (c.stars >= 0)
        {
            r8ui::text6Row(y, L_RATING, DTX, ty, r8ui::AMBER, fa);
            for (int s = 0; s < 5; s++)
            {
                int v = c.stars - 2 * s;
                starRow(y, DTX + VX + 9 * s, ty, v >= 2 ? 2 : (v == 1 ? 1 : 0));
            }
            ty += LINE_H;
        }
        // the description in what is left of the column, then under the box art too
        const int wy0 = ty + 7, wy1 = DFOOT - 8;
        if (wy1 - wy0 >= 2 * LINE_H)
        {
            int maxOff = c.nDDesc * LINE_H - (wy1 - wy0);
            if (maxOff < 0)
                maxOff = 0;
            if (s_dTarget > maxOff)
                s_dTarget = maxOff;
            int off = s_dOff > maxOff ? maxOff : s_dOff;
            if (y == wy0 - 4)
            {
                for (int x = DTX; x < 304; x++)
                    r8ui::blendPx(x, r8ui::PINK, 70 * fa >> 8);
            }
            descRow(y, c.ddesc, c.nDDesc, DTX, wy0, wy1, off, fa);
            // scroll position: a thin bar at the right edge
            if (maxOff > 0 && y >= wy0 && y < wy1)
            {
                int span = wy1 - wy0, bar = span * span / (c.nDDesc * LINE_H);
                if (bar < 6)
                    bar = 6;
                int by = wy0 + (span - bar) * off / maxOff;
                r8ui::blendPx(306, (y >= by && y < by + bar) ? r8ui::CYAN : C3{60, 62, 66}, 200 * fa >> 8);
            }
        }
        hintRow(y, s_dhint, DFOOT);
    }

    void row(int y, int frame)
    {
        if (!s_active || s_sel < 0)
            return;
        if (s_details)
        {
            detailsRow(y, frame);
            return;
        }
        headerRow(y, frame);
        previewRow(y, frame);
        infoRow(y);
        stripRow(y);
        auto *e = entryAt(s_sel);
        hintRow(y, e && e->IsDirectory ? s_fhint : s_hint, FOOT);
    }

    bool gameTitle(uint32_t crc, const char *romPath, char *out, size_t cap)
    {
        if (!out || cap < 2)
            return false;
        out[0] = 0;
        bool found = false;
        if (crc)
        {
            // the first KB of the description is enough for <name>
            const size_t BUF = 1024;
            char *t = (char *)Frens::f_malloc(BUF + 1);
            FIL *fil = (FIL *)Frens::f_malloc(sizeof(FIL));
            if (t && fil)
            {
                char path[64], hex[9];
                snprintf(hex, sizeof(hex), "%08lX", (unsigned long)crc);
                snprintf(path, sizeof(path), "%s/descr/%c/%s.txt", META_DIR, hex[0], hex);
                UINT got = 0;
                if (f_open(fil, path, FA_READ) == FR_OK)
                {
                    if (f_read(fil, t, BUF, &got) != FR_OK)
                        got = 0;
                    f_close(fil);
                }
                t[got] = 0;
                const char *x = t;
                if (got >= 3 && (uint8_t)x[0] == 0xEF && (uint8_t)x[1] == 0xBB && (uint8_t)x[2] == 0xBF)
                    x += 3;
                found = got > 0 && tagText(x, "name", out, cap) && out[0];
            }
            Frens::f_free(fil);
            Frens::f_free(t);
        }
        if (!found && romPath && romPath[0])
        {
            const char *file = strrchr(romPath, '/');
            prettyName(file ? file + 1 : romPath, out, cap); // UTF-8, as the card's names are
            found = out[0] != 0;
        }
        return found;
    }
} // namespace r8covers
#endif
