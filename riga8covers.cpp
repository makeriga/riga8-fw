// RĪGA-8 cover browser, see riga8covers.h.
//
// Screen (320 x 240): logo and folder name on top; the preview "TV" (128 x 120) on the left
// with the info card on glass beside it; the cover strip on the floor grid, the highlighted
// cover framed and reflected; button hints and the position at the bottom.
//
// Files are read a slice per frame, each slice an open-seek-read-close, so nothing stays open
// when the menu hands the card to something else (a game start, USB drive mode):
//   - covers (64 x 60) of the entries around the highlight, one per frame, nearest first;
//   - after the highlight has rested 8 frames, its .txt and the preview frames, 24 rows a
//     frame into a back buffer, swapped (or cross-faded, for slideshows) when due.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico.h"
#include "ff.h"
#include "FrensHelpers.h"
#include "settings.h"
#include "riga8ui.h"
#include "riga8covers.h"

#if RIGA8_BRANDING && HSTX

namespace r8covers
{
    using r8ui::C3;

    // ------------------------------------------------------------------ layout
    static const int TW = 64, TH = 60;            // cover
    static const int PW = 128, PH = 120;          // preview
    static const int PX = 14, PY = 30;            // preview position
    static const int IX0 = 150, IX1 = 306;        // info card
    static const int TX = IX0 + 7;                // its text
    static const int TCOLS = 24;                  // glyphs per info line (6 px pitch)
    static const int STRIP_CY = 184;              // centre line of the strip
    static const int SLOT[4] = {0, 62, 116, 170}; // centre offsets of the strip slots
    static const int REFLECT = 8;                 // rows of reflection under the highlight
    static const int FOOT = 226;                  // hint line
    static const int SETTLE = 8;                  // frames the highlight rests before loading
    static const int ROWS_PER_TICK = 24;          // preview rows read per frame
    static const int XFADE_FRAMES = 24;
    static const int MAX_META = 128;
    static const int KEY_LEN = 32;
    static const int N_THUMBS = 7;
    static const int TXT_MAX = 1024;
    static const int BLURB_LINES = 6;

    static const C3 GLOW = {255, 70, 200};

    // ------------------------------------------------------------------ state
    enum
    {
        HAS_TXT = 1,
        HAS_R8M = 2
    };
    struct MetaName
    {
        char key[KEY_LEN];
        char base[ROMLISTER_MAXPATH];
        uint8_t has;
    };
    struct Thumb
    {
        int entry; // -1: free
        bool ok;   // false: the file had no usable cover
    };
    struct Card
    {
        int entry;
        bool full; // .txt read (or there is none)
        uint8_t title[2][TCOLS + 1];
        uint8_t tag[2][TCOLS + 1];
        uint8_t info[TCOLS + 1];
        uint8_t blurb[BLURB_LINES][TCOLS + 1];
        int nTitle, nTag, nBlurb;
        int yTitle, yTag, yInfo, yBlurb;
    };
    struct Preview
    {
        int entry;      // -1: none opened
        int frames;     // 0: no preview for this entry
        int ticks;      // 1/60 s per frame
        bool xfade;
        int front;      // frame index in buf[0], -1: nothing yet
        int back;       // frame index being read into buf[1], -1: none
        int backRows;   // rows of it read so far
        int shownAt;    // frame the front frame came up
        int fade;       // cross-fade progress 0..256, -1: none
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
        uint8_t wrap[BLURB_LINES * (TCOLS + 1)];
    };

    static bool s_active = false;
    static bool s_dirty = true;
    static Frens::RomLister *s_list = nullptr;
    static int s_count = 0;
    static char s_dir[FF_MAX_LFN + 1];
    static uint8_t s_dirEnc[28];
    static uint8_t s_counter[12];
    static uint8_t s_hint[40];
    static MetaName *s_meta = nullptr;
    static int s_metaCount = 0;
    static int16_t *s_metaOf = nullptr;
    static int s_metaOfCap = 0;
    static uint16_t *s_thumbPx = nullptr;
    static Thumb s_thumbs[N_THUMBS];
    static uint16_t *s_pv[2] = {nullptr, nullptr};
    static Scratch *s_sc = nullptr;
    static Card s_card;
    static Preview s_prev;
    static int s_sel = 0;
    static int s_scroll = 0; // strip position, entry index in 8.8 fixed point
    static int s_now = 0;    // frame counter of the last tick
    static int s_changedAt = 0;
    static uint32_t s_noise = 0x1234567;

    // ------------------------------------------------------------------ helpers
    // ASCII letters and digits, lower case: names that differ only in case, accents (dropped,
    // the card's code page has none of ours) and punctuation still match.
    static void foldName(const char *s, int len, char *key)
    {
        int n = 0;
        for (int i = 0; i < len && s[i] && n < KEY_LEN - 1; i++)
        {
            char c = s[i];
            if (c >= 'A' && c <= 'Z')
                c += 32;
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
                key[n++] = c;
        }
        key[n] = 0;
    }

    static const char *extOf(const char *name)
    {
        const char *dot = strrchr(name, '.');
        return dot ? dot : name + strlen(name);
    }

    static Frens::RomLister::RomEntry *entryAt(int i)
    {
        return (s_list && i >= 0 && i < s_count) ? &s_list->GetEntries()[i] : nullptr;
    }

    static int metaOf(int i)
    {
        return (s_metaOf && i >= 0 && i < s_count) ? s_metaOf[i] : -1;
    }

    static bool hasCover(int i)
    {
        int m = metaOf(i);
        return m >= 0 && (s_meta[m].has & HAS_R8M);
    }

    static void metaPath(int m, const char *ext)
    {
        snprintf(s_sc->path, sizeof(s_sc->path), "%s%s%s%s", s_dir, strcmp(s_dir, "/") ? "/" : "", s_meta[m].base, ext);
    }

    // Read len bytes at offset of entry m's file. One open-seek-read-close.
    static bool readAt(int m, const char *ext, uint32_t offset, void *dst, UINT len)
    {
        metaPath(m, ext);
        if (f_open(&s_sc->fil, s_sc->path, FA_READ) != FR_OK)
            return false;
        UINT got = 0;
        bool ok = f_lseek(&s_sc->fil, offset) == FR_OK && f_read(&s_sc->fil, dst, len, &got) == FR_OK && got == len;
        f_close(&s_sc->fil);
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

    static bool readHeader(int m, R8mHeader &h)
    {
        return readAt(m, ".r8m", 0, &h, sizeof(h)) && memcmp(h.magic, "R8M1", 4) == 0 && h.tw == TW && h.th == TH;
    }

    static void freeAll()
    {
        Frens::f_free(s_meta);
        Frens::f_free(s_metaOf);
        Frens::f_free(s_thumbPx);
        Frens::f_free(s_pv[0]);
        Frens::f_free(s_pv[1]);
        Frens::f_free(s_sc);
        s_meta = nullptr;
        s_metaOf = nullptr;
        s_thumbPx = nullptr;
        s_pv[0] = s_pv[1] = nullptr;
        s_sc = nullptr;
        s_metaOfCap = 0;
    }

    static bool allocate()
    {
        if (s_sc)
            return true;
        const size_t need = sizeof(MetaName) * MAX_META + sizeof(uint16_t) * (N_THUMBS * TW * TH + 2 * PW * PH) + sizeof(Scratch);
        // f_malloc panics when it runs out, so without PSRAM check first and keep a margin
        // for the rest of the menu; the plain list is used instead.
        if (!Frens::isPsramEnabled() && Frens::GetAvailableMemory() < need + 48 * 1024)
        {
            printf("Covers: %u bytes free, not enough for the cover view\n", Frens::GetAvailableMemory());
            return false;
        }
        s_meta = (MetaName *)Frens::f_malloc(sizeof(MetaName) * MAX_META);
        s_thumbPx = (uint16_t *)Frens::f_malloc(sizeof(uint16_t) * N_THUMBS * TW * TH);
        s_pv[0] = (uint16_t *)Frens::f_malloc(sizeof(uint16_t) * PW * PH);
        s_pv[1] = (uint16_t *)Frens::f_malloc(sizeof(uint16_t) * PW * PH);
        s_sc = (Scratch *)Frens::f_malloc(sizeof(Scratch));
        if (!s_meta || !s_thumbPx || !s_pv[0] || !s_pv[1] || !s_sc)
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
        s_card.entry = -1;
    }

    // ------------------------------------------------------------------ card
    static void setCounter()
    {
        char s[12];
        snprintf(s, sizeof(s), "%02d/%02d", s_sel + 1, s_count);
        int n = r8ui::encodeText(s, s_counter, sizeof(s_counter) - 1);
        s_counter[n] = 0;
    }

    static int wrapInto(const char *utf8, uint8_t (*lines)[TCOLS + 1], int maxLines)
    {
        int n = r8ui::encodeText(utf8, s_sc->enc, TXT_MAX);
        int k = r8ui::wrapText(s_sc->enc, n, TCOLS, maxLines, s_sc->wrap);
        for (int i = 0; i < k; i++)
            memcpy(lines[i], s_sc->wrap + i * (TCOLS + 1), TCOLS + 1);
        return k;
    }

    static void layoutCard()
    {
        Card &c = s_card;
        c.yTitle = PY + 6;
        c.yTag = c.yTitle + 11 * c.nTitle + 3;
        c.yInfo = c.yTag + 10 * c.nTag + (c.nTag ? 3 : 0);
        c.yBlurb = c.yInfo + (c.info[0] ? 14 : 2);
    }

    // The card of entry i. Without full, only what the listing knows (the name), so the title
    // follows the highlight at once while the strip is moving.
    static void loadCard(int i, bool full)
    {
        Card &c = s_card;
        auto *e = entryAt(i);
        if (!e)
            return;
        memset(&c, 0, sizeof(c));
        c.entry = i;
        c.full = full;
        // defaults from the file name
        char *name = s_sc->txt;
        snprintf(name, TXT_MAX, "%s", e->Path);
        const char *tag = "";
        if (e->IsDirectory)
            tag = "Folder";
        else
        {
            const char *ext = extOf(name);
            if (strcasecmp(ext, ".fds") == 0)
                tag = "Disk System game";
            else if (strcasecmp(ext, ".nsf") == 0)
                tag = "Music";
            name[ext - name] = 0;
        }
        c.nTitle = wrapInto(name, c.title, 2);
        c.nTag = wrapInto(tag, c.tag, 2);
        if (e->IsDirectory)
        {
            int n = r8ui::encodeText("A  OPEN", c.info, TCOLS);
            c.info[n] = 0;
        }
        int m = metaOf(i);
        if (!full || m < 0 || !(s_meta[m].has & HAS_TXT))
        {
            layoutCard();
            return;
        }
        // Game.txt: "key: value" lines, a blank line, the blurb
        metaPath(m, ".txt");
        UINT got = 0;
        if (f_open(&s_sc->fil, s_sc->path, FA_READ) == FR_OK)
        {
            f_read(&s_sc->fil, s_sc->txt, TXT_MAX, &got);
            f_close(&s_sc->fil);
        }
        char *t = s_sc->txt;
        t[got] = 0;
        if (got >= 3 && (uint8_t)t[0] == 0xEF && (uint8_t)t[1] == 0xBB && (uint8_t)t[2] == 0xBF)
            t += 3; // UTF-8 byte order mark
        char players[16] = "", year[12] = "", genre[24] = "";
        char *blurb = nullptr;
        char *p = t;
        while (*p)
        {
            char *eol = strchr(p, '\n');
            char *next = eol ? eol + 1 : p + strlen(p);
            if (eol)
                *eol = 0;
            if (eol && eol > p && eol[-1] == '\r')
                eol[-1] = 0;
            if (*p == 0)
            {
                blurb = next; // the rest is the blurb
                break;
            }
            char *colon = strchr(p, ':');
            if (colon)
            {
                *colon = 0;
                char *v = colon + 1;
                while (*v == ' ')
                    v++;
                if (!strcasecmp(p, "title"))
                    c.nTitle = wrapInto(v, c.title, 2);
                else if (!strcasecmp(p, "tagline"))
                    c.nTag = wrapInto(v, c.tag, 2);
                else if (!strcasecmp(p, "players"))
                    snprintf(players, sizeof(players), "%s", v);
                else if (!strcasecmp(p, "year"))
                    snprintf(year, sizeof(year), "%s", v);
                else if (!strcasecmp(p, "genre"))
                    snprintf(genre, sizeof(genre), "%s", v);
            }
            p = next;
        }
        char info[64];
        int n = 0;
        if (players[0])
            n += snprintf(info + n, sizeof(info) - n, "%s %s", players, strcmp(players, "1") ? "PLAYERS" : "PLAYER");
        if (year[0])
            n += snprintf(info + n, sizeof(info) - n, "%s%s", n ? "  " : "", year);
        if (genre[0] && n < 18)
            n += snprintf(info + n, sizeof(info) - n, "%s%s", n ? "  " : "", genre);
        n = r8ui::encodeText(info, c.info, TCOLS);
        c.info[n] = 0;
        layoutCard();
        if (blurb)
        {
            for (char *q = blurb; *q; q++)
                if (*q == '\r' || *q == '\n')
                    *q = ' ';
            int room = (PY + PH - 4 - c.yBlurb) / 10;
            if (room > BLURB_LINES)
                room = BLURB_LINES;
            if (room > 0)
                c.nBlurb = wrapInto(blurb, c.blurb, room);
        }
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

    // Load the nearest missing cover around the highlight; true when a file was read.
    static bool loadOneThumb()
    {
        for (int d = 0; d <= 3; d++)
        {
            for (int sgn = 0; sgn < (d ? 2 : 1); sgn++)
            {
                int i = s_sel + (sgn ? -d : d);
                if (!hasCover(i) || thumbSlotOf(i) >= 0)
                    continue;
                int slot = -1, far = d;
                for (int k = 0; k < N_THUMBS; k++)
                {
                    if (s_thumbs[k].entry < 0)
                    {
                        slot = k;
                        break;
                    }
                    int dist = abs(s_thumbs[k].entry - s_sel);
                    if (dist > far)
                        far = dist, slot = k;
                }
                if (slot < 0)
                    return false;
                R8mHeader h;
                int m = metaOf(i);
                s_thumbs[slot].entry = i;
                s_thumbs[slot].ok = readHeader(m, h) && readAt(m, ".r8m", sizeof(R8mHeader), thumbPx(slot), TW * TH * 2);
                return true;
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
        if (!hasCover(i) || !readHeader(metaOf(i), h) || h.pw != PW || h.ph != PH || h.frames == 0)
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

    static void streamPreview()
    {
        Preview &p = s_prev;
        if (p.frames == 0)
            return;
        int want = p.front < 0 ? 0 : (p.front + 1) % p.frames;
        if (p.front >= 0 && p.frames == 1)
            return; // a still: done
        if (p.back != want)
        {
            p.back = want;
            p.backRows = 0;
        }
        if (p.backRows < PH)
        {
            int rows = PH - p.backRows < ROWS_PER_TICK ? PH - p.backRows : ROWS_PER_TICK;
            if (!readAt(metaOf(p.entry), ".r8m", frameOffset(p.back) + p.backRows * PW * 2, s_pv[1] + p.backRows * PW, rows * PW * 2))
            {
                p.frames = 0; // unreadable: show no preview rather than retry every frame
                return;
            }
            p.backRows += rows;
            if (p.backRows < PH)
                return;
        }
        if (p.front < 0)
        {
            swapPreview(); // the first frame: show it at once
            return;
        }
        if (p.fade >= 0)
        {
            p.fade += 256 / XFADE_FRAMES;
            if (p.fade >= 256)
                swapPreview();
            return;
        }
        if (s_now - p.shownAt >= p.ticks)
        {
            if (p.xfade)
                p.fade = 0;
            else
                swapPreview();
        }
    }

    // ------------------------------------------------------------------ public
    bool begin(Frens::RomLister &list, const char *dirName)
    {
        char cwd[FF_MAX_LFN + 1];
        if (f_getcwd(cwd, sizeof(cwd)) != FR_OK)
            snprintf(cwd, sizeof(cwd), "%s", dirName ? dirName : "/");
        if (s_active && !s_dirty && s_list == &list && (int)list.Count() == s_count && strcmp(cwd, s_dir) == 0)
            return true;
        s_active = false;
        if (list.Count() == 0 || !allocate())
            return false;
        // index the metadata files of this folder
        s_metaCount = 0;
        if (f_opendir(&s_sc->dir, ".") == FR_OK)
        {
            while (f_readdir(&s_sc->dir, &s_sc->fno) == FR_OK && s_sc->fno.fname[0])
            {
                if (s_sc->fno.fattrib & (AM_DIR | AM_HID | AM_SYS))
                    continue;
                const char *fn = s_sc->fno.fname;
                if (fn[0] == '.')
                    continue; // "._Game.txt" from a Mac and the like
                const char *ext = extOf(fn);
                uint8_t has = !strcasecmp(ext, ".txt") ? HAS_TXT : (!strcasecmp(ext, ".r8m") ? HAS_R8M : 0);
                int baseLen = ext - fn;
                if (!has || baseLen >= ROMLISTER_MAXPATH)
                    continue;
                char key[KEY_LEN];
                foldName(fn, baseLen, key);
                if (!key[0])
                    continue;
                int k = 0;
                while (k < s_metaCount && strcmp(s_meta[k].key, key))
                    k++;
                if (k == s_metaCount)
                {
                    if (s_metaCount >= MAX_META)
                        continue;
                    memcpy(s_meta[k].key, key, KEY_LEN);
                    memcpy(s_meta[k].base, fn, baseLen);
                    s_meta[k].base[baseLen] = 0;
                    s_meta[k].has = 0;
                    s_metaCount++;
                }
                else if (strncmp(s_meta[k].base, fn, baseLen) || s_meta[k].base[baseLen])
                {
                    // Game.txt and game.r8m: the same card, but the files are opened by
                    // name, so keep the name of the picture file for it
                    if (has == HAS_R8M)
                    {
                        if (s_meta[k].has & HAS_TXT)
                            continue; // two spellings: keep the first pair consistent
                        memcpy(s_meta[k].base, fn, baseLen);
                        s_meta[k].base[baseLen] = 0;
                    }
                    else
                        continue;
                }
                s_meta[k].has |= has;
            }
            f_closedir(&s_sc->dir);
        }
        // match the listing to it
        int count = (int)list.Count();
        if (count > s_metaOfCap)
        {
            Frens::f_free(s_metaOf);
            s_metaOf = (int16_t *)Frens::f_malloc(sizeof(int16_t) * count);
            s_metaOfCap = s_metaOf ? count : 0;
            if (!s_metaOf)
                return false;
        }
        int matched = 0;
        auto *entries = list.GetEntries();
        for (int i = 0; i < count; i++)
        {
            s_metaOf[i] = -1;
            if (entries[i].IsDirectory)
                continue;
            char key[KEY_LEN];
            foldName(entries[i].Path, extOf(entries[i].Path) - entries[i].Path, key);
            for (int k = 0; k < s_metaCount; k++)
                if (!strcmp(s_meta[k].key, key))
                {
                    s_metaOf[i] = (int16_t)k;
                    matched++;
                    break;
                }
        }
        printf("Covers: %d metadata files, %d of %d entries matched in %s\n", s_metaCount, matched, count, cwd);
        if (!matched)
            return false;
        s_list = &list;
        s_count = count;
        snprintf(s_dir, sizeof(s_dir), "%s", cwd);
        const char *leaf = strrchr(cwd, '/');
        leaf = (leaf && leaf[1]) ? leaf + 1 : "SD CARD";
        int n = r8ui::encodeText(leaf, s_dirEnc, sizeof(s_dirEnc) - 1);
        s_dirEnc[n] = 0;
        resetPictures();
        s_dirty = false;
        s_active = true;
        s_sel = -1;
        return true;
    }

    void invalidate()
    {
        s_dirty = true;
    }

    void end()
    {
        s_active = false;
        s_dirty = true;
        s_list = nullptr;
        freeAll();
    }

    bool active() { return s_active; }

    void setHints(const char *a, const char *b)
    {
        char s[48];
        snprintf(s, sizeof(s), "%s PLAY  %s BACK  SELECT MENU", a, b);
        int n = r8ui::encodeText(s, s_hint, sizeof(s_hint) - 1);
        s_hint[n] = 0;
    }

    void select(int index)
    {
        if (!s_active || index < 0 || index >= s_count || index == s_sel)
            return;
        const int prev = s_sel;
        s_sel = index;
        s_changedAt = s_now;
        if (prev < 0)
            s_scroll = index * 256; // first show: no slide
        else if (index - prev > 2 || index - prev < -2)
            s_scroll = (index - (index > prev ? 1 : -1)) * 256; // a page or wrap round slides over the last step only
        setCounter();
        loadCard(index, false);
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
        bool settled = frame - s_changedAt >= SETTLE;
        if (loadOneThumb())
            return; // one file read per frame keeps the strip smooth
        if (!settled)
            return;
        if (!s_card.full || s_card.entry != s_sel)
        {
            loadCard(s_sel, true);
            return;
        }
        if (s_prev.entry != s_sel)
        {
            openPreview(s_sel);
            return;
        }
        streamPreview();
    }

    int idleFrames() { return 60 * 60; }

    // ------------------------------------------------------------------ drawing
    static inline void put555(int x, uint16_t v, int a)
    {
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

    static void previewRow(int y, int frame)
    {
        // glow round the screen
        if (y >= PY - 3 && y < PY + PH + 3)
        {
            const bool inside = y >= PY && y < PY + PH;
            const int dy = y < PY ? PY - y : (y >= PY + PH ? y - (PY + PH - 1) : 0);
            for (int x = PX - 3; x < PX + PW + 3; x++)
            {
                if (inside && x == PX)
                    x = PX + PW; // skip the picture
                int dx = x < PX ? PX - x : (x >= PX + PW ? x - (PX + PW - 1) : 0);
                int dd = dx > dy ? dx : dy;
                if (dd > 0 && dd < 4)
                    r8ui::blendPx(x, GLOW, (4 - dd) * 40);
            }
        }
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
        // no picture (yet): a dim, moving snow, like a TV between channels
        for (int x = 0; x < PW; x++)
        {
            int v = noise() & 31;
            r8ui::R[PX + x] = (uint8_t)(18 + v), r8ui::G[PX + x] = (uint8_t)(10 + v / 2), r8ui::B[PX + x] = (uint8_t)(36 + v);
        }
        if (!hasCover(s_sel) || (p.entry == s_sel && p.frames == 0))
        {
            static const uint8_t NO_PREVIEW[] = "NO PREVIEW";
            r8ui::text6Row(y, NO_PREVIEW, PX + (PW - r8ui::text6Width(10)) / 2, PY + PH / 2 - 4, r8ui::DIMTEXT, 200);
        }
    }

    static void infoRow(int y)
    {
        r8ui::glassRow(y, 214, IX0, IX1, PY - 1, PY + PH + 1);
        if (y < PY || y >= PY + PH || s_card.entry != s_sel)
            return;
        const Card &c = s_card;
        for (int k = 0; k < c.nTitle; k++)
            r8ui::text6Row(y, c.title[k], TX, c.yTitle + 11 * k, r8ui::CREAM);
        for (int k = 0; k < c.nTag; k++)
            r8ui::text6Row(y, c.tag[k], TX, c.yTag + 10 * k, r8ui::CYAN);
        if (c.info[0])
            r8ui::text6Row(y, c.info, TX, c.yInfo, r8ui::AMBER);
        for (int k = 0; k < c.nBlurb; k++)
            r8ui::text6Row(y, c.blurb[k], TX, c.yBlurb + 10 * k, r8ui::DIMTEXT);
    }

    // A generated cover for entries without one: a gradient tile with the initials, or for a
    // folder a folder.
    static void plainCoverRow(int i, int sr, int x0, int w, int alpha)
    {
        auto *e = entryAt(i);
        const bool dir = e && e->IsDirectory;
        const C3 c0 = dir ? C3{30, 70, 120} : C3{60, 20, 110};
        const C3 c1 = dir ? C3{70, 170, 200} : C3{200, 60, 160};
        char ini[3] = {0, 0, 0};
        if (e && !dir)
        {
            int n = 0;
            for (const char *q = e->Path; *q && n < 2 && q < extOf(e->Path); q++)
            {
                char ch = *q;
                if (ch >= 'a' && ch <= 'z')
                    ch -= 32;
                if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))
                    ini[n++] = ch;
            }
        }
        const int iniX = (TW - (ini[1] ? 22 : 10)) / 2, iniY = (TH - 14) / 2;
        for (int xx = 0; xx < w; xx++)
        {
            const int u = xx * TW / w; // cover space, 64 x 60
            C3 c = r8ui::mix(c0, c1, (u + sr) * 256 / (TW + TH));
            if (dir)
            {
                bool tab = sr >= 18 && sr < 23 && u >= 16 && u < 30;
                bool body = sr >= 22 && sr < 44 && u >= 16 && u < 48;
                if (tab || body)
                    c = (sr == 22 && u >= 30) || sr == 43 || u == 16 || u == 47 ? C3{200, 120, 40} : r8ui::AMBER;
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
                int w = 64 - ((16 * tt) >> 8), h = 60 - ((15 * tt) >> 8);
                int x0 = cx - w / 2, y0 = STRIP_CY - h / 2;
                int alpha = 256 - ((ad > 512 ? 512 : ad) * 110 >> 9);
                const int slot = hasCover(i) ? thumbSlotOf(i) : -1;
                const bool pic = slot >= 0 && s_thumbs[slot].ok;
                if (y >= y0 && y < y0 + h)
                {
                    int sr = (y - y0) * TH / h;
                    if (pic)
                    {
                        const uint16_t *src = thumbPx(slot) + sr * TW;
                        uint32_t step = (TW << 16) / w, sx = 0;
                        for (int xx = 0; xx < w; xx++, sx += step)
                        {
                            int x = x0 + xx;
                            if (x >= 0 && x < r8ui::W)
                                put555(x, src[sx >> 16], alpha);
                        }
                    }
                    else if (!hasCover(i) || slot >= 0)
                        plainCoverRow(i, sr, x0, w, alpha);
                    else
                    {
                        // cover still loading: a dark tile
                        for (int xx = 0; xx < w; xx++)
                            if (x0 + xx >= 0 && x0 + xx < r8ui::W)
                                r8ui::blendPx(x0 + xx, {30, 12, 60}, alpha);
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
                        int sr = (h - 1 - ry) * TH / h;
                        const uint16_t *src = thumbPx(slot) + sr * TW;
                        int a = (REFLECT - ry) * 70 / REFLECT;
                        uint32_t step = (TW << 16) / w, sx = 0;
                        for (int xx = 0; xx < w; xx++, sx += step)
                            put555(x0 + xx, src[sx >> 16], a);
                    }
                }
            }
        }
    }

    void row(int y, int frame)
    {
        if (!s_active || s_sel < 0)
            return;
        // header: wordmark left, folder right
        int g = frame % 480; // a glint every 8 s
        int lw = r8ui::logoWidth(r8ui::LOGO_MENU);
        int glint = g < 36 ? 12 - 20 + g * (lw + 40) / 36 : r8ui::NO_GLINT;
        r8ui::logoRow(y, r8ui::LOGO_MENU, 12, 2, 256, glint);
        int dn = (int)strlen((const char *)s_dirEnc);
        r8ui::text6Row(y, s_dirEnc, 306 - r8ui::text6Width(dn), 8, r8ui::CYAN);
        previewRow(y, frame);
        infoRow(y);
        stripRow(y);
        // footer
        if (y >= FOOT - 2 && y < FOOT + 10)
        {
            // "KEY WORD  KEY WORD ...": the button names in amber, their words in cream
            int x = 14, token = -1;
            for (int i = 0; s_hint[i]; i++, x += 6)
            {
                if (s_hint[i] == ' ')
                    continue;
                if (i == 0 || s_hint[i - 1] == ' ')
                    token++;
                uint8_t one[2] = {s_hint[i], 0};
                r8ui::text6Row(y, one, x, FOOT, (token & 1) ? r8ui::CREAM : r8ui::AMBER);
            }
            int cn = (int)strlen((const char *)s_counter);
            r8ui::text6Row(y, s_counter, 306 - r8ui::text6Width(cn), FOOT, r8ui::DIMTEXT);
        }
    }
} // namespace r8covers
#endif
