// RĪGA-8 UI v2 screens in the R1 look, see riga8cards.h.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "FrensHelpers.h" // HSTX
#include "riga8cards.h"
#include "riga8lang.h"

#if RIGA8_BRANDING && HSTX
#include "riga8_brand.h"
#include "riga8_ident.h"

namespace r8card
{
    using r8ui::blendPx;
    using r8ui::mix;
    using r8ui::W;
    using r8ui::H;

    static constexpr C3 hex(uint32_t v) { return {(int)(v >> 16) & 255, (int)(v >> 8) & 255, (int)v & 255}; }
    const C3 BLACK = hex(R8_COL_MASK_BLACK_RGB888), GOLD = hex(R8_COL_ENIG_GOLD_RGB888), GLOW = hex(R8_COL_GLOW_RGB888),
             HALO = hex(R8_COL_GLOW_HALO_RGB888), SILK = hex(R8_COL_SILK_WHITE_RGB888), DIM = hex(R8_COL_SILICONE_RGB888),
             CHOC = hex(R8_COL_CHOCOLATE_RGB888), LATTE = hex(R8_COL_LATTE_RGB888), CREAM = hex(R8_COL_CREAM_RGB888),
             CABLE = hex(R8_COL_CABLE_RGB888);
    const C3 LL[8] = {hex(R8_COL_LIGHT_LINE_1_RGB888), hex(R8_COL_LIGHT_LINE_2_RGB888), hex(R8_COL_LIGHT_LINE_3_RGB888),
                      hex(R8_COL_LIGHT_LINE_4_RGB888), hex(R8_COL_LIGHT_LINE_5_RGB888), hex(R8_COL_LIGHT_LINE_6_RGB888),
                      hex(R8_COL_LIGHT_LINE_7_RGB888), hex(R8_COL_LIGHT_LINE_8_RGB888)};

    static inline void put(int x, C3 c)
    {
        if (x >= 0 && x < W)
            r8ui::R[x] = (uint8_t)c.r, r8ui::G[x] = (uint8_t)c.g, r8ui::B[x] = (uint8_t)c.b;
    }

    C3 lightLine(int x, int x0, int x1)
    {
        int span = x1 - x0 > 0 ? x1 - x0 : 1;
        int u = (x - x0) * 7 * 256 / span;
        if (u < 0)
            u = 0;
        int i = u >> 8;
        if (i > 6)
            i = 6;
        int f = u - i * 256;
        if (f > 256)
            f = 256;
        return mix(LL[i], LL[i + 1], f);
    }

    // ------------------------------------------------------------------ text
    static const int TEXT_MAX = 64;

    int textWidth(const char *utf8, int scale)
    {
        uint8_t enc[TEXT_MAX];
        int n = r8ui::encodeText(utf8, enc, TEXT_MAX);
        return n ? (n * 6 - 1) * scale : 0;
    }

    static void glyphs(int y, const uint8_t *enc, int n, int x, int ty, C3 c, int scale)
    {
        int ry = y - ty;
        if (ry < -2 * scale || ry >= 10 * scale)
            return;
        int r = (ry + 4 * scale) / scale - 4; // floor division
        for (int i = 0; i < n; i++)
        {
            uint8_t slice = r8ui::glyphSlice(enc[i], r);
            int cx = x + i * 6 * scale - scale; // ink starts at column 1 of the cell
            for (int b = 0; slice; b++, slice >>= 1)
                if (slice & 1)
                    for (int k = 0; k < scale; k++)
                        put(cx + b * scale + k, c);
        }
    }

    void text(int y, const char *utf8, int x, int ty, C3 c, int scale, bool shadow)
    {
        if (!utf8 || y < ty - 2 * scale || y >= ty + 11 * scale)
            return;
        uint8_t enc[TEXT_MAX];
        int n = r8ui::encodeText(utf8, enc, TEXT_MAX);
        if (shadow)
            glyphs(y, enc, n, x + scale, ty + scale, BLACK, scale);
        glyphs(y, enc, n, x, ty, c, scale);
    }

    void textCentred(int y, const char *utf8, int cx, int ty, C3 c, int scale, bool shadow)
    {
        if (!utf8 || y < ty - 2 * scale || y >= ty + 11 * scale)
            return;
        text(y, utf8, cx - textWidth(utf8, scale) / 2, ty, c, scale, shadow);
    }

    // ------------------------------------------------------------------ shapes
    void fill(int y, int x0, int x1, C3 c, int alpha)
    {
        (void)y;
        if (x0 < 0)
            x0 = 0;
        if (x1 > W - 1)
            x1 = W - 1;
        if (alpha >= 256)
        {
            // solid (every menu row starts with one across the screen): what put() does per pixel
            if (x1 >= x0)
            {
                memset(r8ui::R + x0, (uint8_t)c.r, x1 - x0 + 1);
                memset(r8ui::G + x0, (uint8_t)c.g, x1 - x0 + 1);
                memset(r8ui::B + x0, (uint8_t)c.b, x1 - x0 + 1);
            }
            return;
        }
        for (int x = x0; x <= x1; x++)
            blendPx(x, c, alpha);
    }

    void lightBar(int y, int x0, int y0, int x1, int y1)
    {
        if (y < y0 || y > y1)
            return;
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < W; x++)
            put(x, lightLine(x, x0, x1));
    }

    void panel(int y, int x0, int y0, int x1, int y1, C3 fillC, C3 edge, int cut)
    {
        if (y < y0 || y > y1)
            return;
        int xl = y < y0 + cut ? x0 + (y0 + cut - y) : x0;
        int xr = y > y1 - cut ? x1 - (y - (y1 - cut)) : x1;
        if (y == y0 || y == y1)
        {
            fill(y, xl, xr, edge);
            return;
        }
        fill(y, xl, xr, fillC);
        put(xl, edge);
        put(xr, edge);
    }

    void padIcons(int y, int x, int y0, int padsMask)
    {
        static const char *SHAPE[5] = {"########", "########", ".######.", "..####..", "...##..."};
        int r = y - y0;
        if (r < 0 || r >= 5)
            return;
        const C3 off = mix(BLACK, DIM, 128);
        for (int k = 0; k < 2; k++)
        {
            C3 col = (padsMask >> k) & 1 ? (k == 0 ? LL[0] : LL[7]) : off;
            for (int c = 0; c < 8; c++)
                if (SHAPE[r][c] == '#')
                    put(x + k * 11 + c, col);
        }
    }

    void cap(int y, int x, int y0, char letter)
    {
        static const char *CAP[11] = {"...ooooo...", "..offfffo..", ".offfffffo.", "offfffffffo", "offfffffffo",
                                      "offfffffffo", "offfffffffo", "offfffffffo", ".offfffffo.", "..offfffo..",
                                      "...ooooo..."};
        int r = y - y0;
        if (r < 0 || r >= 11)
            return;
        for (int c = 0; c < 11; c++)
            if (CAP[r][c] != '.')
                put(x + c, CAP[r][c] == 'o' ? LATTE : CHOC);
        char s[2] = {letter, 0};
        text(y, s, x + 3, y0 + 2, CREAM);
    }

    static void pill(int y, int x, int y0)
    {
        static const char *PILL[5] = {".fffffffffff.", "fffffffffffff", "fffffffffffff", "fffffffffffff", ".fffffffffff."};
        int r = y - (y0 + 3);
        if (r < 0 || r >= 5)
            return;
        for (int c = 0; c < 13; c++)
            if (PILL[r][c] == 'f')
                put(x + c, SILK);
    }

    void hintBar(int y, const Hint *hints, int n, int padsMask)
    {
        if (y < 222)
            return;
        int a = (y - 222) * 256 / 6; // the screen fades into black under the bar
        fill(y, 0, W - 1, BLACK, a > 256 ? 256 : a);
        if (padsMask >= 0)
            padIcons(y, 12, 230, padsMask);
        // left to right as on the pad (02-controller-board/layout.md): B left of A, IZVĒLE left
        // of SĀKT, whatever order the caller listed them in
        if (n > 4)
            n = 4;
        int ord[4] = {0, 1, 2, 3}, at[128];
        for (int k = 0; k < 128; k++)
            at[k] = -1;
        for (int k = 0; k < n; k++)
            at[(uint8_t)hints[k].key & 127] = k;
        if (at['A'] >= 0 && at['B'] > at['A'])
            ord[at['A']] = at['B'], ord[at['B']] = at['A'];
        if (at['S'] >= 0 && at['I'] > at['S'])
            ord[at['S']] = at['I'], ord[at['I']] = at['S'];
        int widths[4], total = 0;
        for (int k = 0; k < n; k++)
        {
            const Hint &h = hints[ord[k]];
            bool round = h.key == 'A' || h.key == 'B';
            widths[k] = (round ? 13 : 16) + textWidth(h.label) + 12;
            total += widths[k];
        }
        int x = W - 8 - total;
        for (int k = 0; k < n; k++)
        {
            const Hint &h = hints[ord[k]];
            bool round = h.key == 'A' || h.key == 'B';
            if (round)
            {
                cap(y, x, 226, h.key);
                text(y, h.label, x + 14, 229, SILK, 1, true);
            }
            else
            {
                pill(y, x, 226);
                text(y, h.label, x + 16, 228, SILK, 1, true);
            }
            x += widths[k];
        }
    }

    // ------------------------------------------------------------------ card menus
    static int rowsTop(const Menu &m) { return m.y0 + (m.subtitle ? 56 : 48); }
    static bool hasFooter(const Menu &m) { return m.langFooter || m.padsMask >= 0 || m.footnote; }
    static int footerLine(const Menu &m) { return rowsTop(m) + m.nRows * 20 - 6; }

    int menuHeight(const Menu &m)
    {
        return (hasFooter(m) ? footerLine(m) + 18 : rowsTop(m) + m.nRows * 20 - 2) - m.y0;
    }

    static void button(int y, int x, int y0, int w, const char *label, bool focus)
    {
        if (y < y0 || y > y0 + 14)
            return;
        if (focus)
            lightBar(y, x, y0, x + w, y0 + 14);
        else if (y == y0 || y == y0 + 14)
            fill(y, x, x + w, mix(SILK, BLACK, 115));
        else
        {
            put(x, mix(SILK, BLACK, 115));
            put(x + w, mix(SILK, BLACK, 115));
        }
        textCentred(y, label, x + w / 2 + 1, y0 + 5, focus ? BLACK : SILK);
    }

    void menuRow(int y, const Menu &m)
    {
        const int x0 = m.x0, y0 = m.y0, x1 = m.x1;
        const int y1 = y0 + menuHeight(m);
        if (y >= y0 && y <= y1)
        {
            panel(y, x0, y0, x1, y1, BLACK, CABLE, 4);
            r8ui::logoRow(y, r8ui::LOGO_MENU, x0 + 12, y0 + 8, 256);
            text(y, m.title, x0 + 80, y0 + 16, SILK, 2, true);
            if (m.subtitle)
                text(y, m.subtitle, x0 + 12, y0 + 36, DIM, 1, true);
            const int top = rowsTop(m);
            for (int k = 0; k < m.nRows; k++)
            {
                const Row &r = m.rows[k];
                const int ry = top + k * 20;
                if (y < ry - 5 || y > ry + 11)
                    continue;
                const bool f = k == m.focus;
                if (f)
                    lightBar(y, x0 + 12, ry - 5, x1 - 12, ry + 11);
                C3 fg = f ? BLACK : (r.dim ? mix(DIM, BLACK, 90) : SILK);
                text(y, r.label, x0 + 22, ry, fg);
                if (r.langValue)
                {
                    // LV EN, the language in use lit and underlined
                    const int vx = x1 - 22 - textWidth("LV EN");
                    for (int l = 0; l < 2; l++)
                    {
                        const char *lab = l == 0 ? "LV" : "EN";
                        const int lx = vx + l * 18;
                        const bool on = l == m.lang;
                        C3 c = on ? fg : (f ? mix(BLACK, LL[3], 120) : DIM);
                        text(y, lab, lx, ry, c);
                        if (on && y == ry + 9)
                            fill(y, lx, lx + 10, f ? BLACK : LL[0]);
                    }
                }
                else if (r.value)
                    text(y, r.value, x1 - 22 - textWidth(r.value), ry, f ? BLACK : HALO);
            }
            if (hasFooter(m))
            {
                const int ly = footerLine(m);
                if (y == ly)
                    fill(y, x0 + 12, x1 - 12, CABLE);
                if (m.langFooter)
                {
                    text(y, "LV", x0 + 12, ly + 6, m.lang == 0 ? SILK : DIM);
                    text(y, "EN", x0 + 30, ly + 6, m.lang == 1 ? SILK : DIM);
                    const int ux = m.lang == 0 ? x0 + 12 : x0 + 30;
                    lightBar(y, ux, ly + 15, ux + 11, ly + 15);
                    if (m.focus == FOCUS_LANG)
                    {
                        // the focus ring: a light-line frame around the switch
                        const int fx0 = x0 + 8, fx1 = x0 + 46, fy0 = ly + 2, fy1 = ly + 17;
                        if (y == fy0 || y == fy1)
                            lightBar(y, fx0, y, fx1, y);
                        else if (y > fy0 && y < fy1)
                        {
                            put(fx0, LL[0]);
                            put(fx1, LL[7]);
                        }
                    }
                }
                if (m.footnote && !m.langFooter)
                    text(y, m.footnote, x0 + 12, ly + 6, DIM);
                if (m.padsMask >= 0)
                    padIcons(y, x1 - 36, ly + 7, m.padsMask);
            }
            if (m.question)
            {
                // a question over the card: the card dims, a panel with JĀ / NĒ
                fill(y, x0 + 1, x1 - 1, BLACK, 170);
                const int mid = y0 + menuHeight(m) / 2;
                // inside the card, or wider when a line needs it (centred, on the screen)
                int half = (x1 - x0) / 2 - 8, tw = textWidth(m.question);
                if (m.question2 && textWidth(m.question2) > tw)
                    tw = textWidth(m.question2);
                if (tw / 2 + 10 > half)
                    half = tw / 2 + 10;
                const int qmid = (x0 + x1) / 2;
                const int qx0 = qmid - half < 2 ? 2 : qmid - half, qx1 = qmid + half > W - 3 ? W - 3 : qmid + half;
                const int qy0 = mid - 34, qy1 = mid + 34;
                panel(y, qx0, qy0, qx1, qy1, BLACK, DIM, 4);
                const int cx = (qx0 + qx1) / 2;
                textCentred(y, m.question, cx, qy0 + 12, SILK);
                if (m.question2)
                    textCentred(y, m.question2, cx, qy0 + 26, DIM);
                int bw = textWidth(m.yes) > textWidth(m.no) ? textWidth(m.yes) : textWidth(m.no);
                bw += 26;
                const int bx = cx - bw - 5, by = qy0 + 44;
                button(y, bx, by, bw, m.yes, m.answer == 0);
                button(y, cx + 5, by, bw, m.no, m.answer == 1);
            }
            if (m.toast)
            {
                fill(y, x0 + 1, x1 - 1, BLACK, 140);
                const int mid = y0 + menuHeight(m) / 2;
                const int tw = textWidth(m.toast);
                const int cx = (x0 + x1) / 2;
                panel(y, cx - tw / 2 - 14, mid - 12, cx + tw / 2 + 14, mid + 12, BLACK, DIM, 3);
                textCentred(y, m.toast, cx, mid - 4, SILK);
                lightBar(y, cx - tw / 2, mid + 7, cx + tw / 2, mid + 7);
            }
        }
        if (m.holdProgress > 0 && (y == y1 + 3 || y == y1 + 4))
        {
            const int xe = x0 + (x1 - x0) * m.holdProgress / 256;
            for (int x = x0; x <= xe && x < W; x++)
                put(x, lightLine(x, x0, x1));
        }
        hintBar(y, m.hints, m.nHints, -1);
    }

    void pictureRow(const uint16_t *src, int a)
    {
        for (int x = 0; x < W; x++)
        {
            const uint16_t v = src[x];
            const int r = ((v >> 10) & 31) << 3, g = ((v >> 5) & 31) << 3, b = (v & 31) << 3;
            r8ui::R[x] = (uint8_t)((r * a) >> 8), r8ui::G[x] = (uint8_t)((g * a) >> 8), r8ui::B[x] = (uint8_t)((b * a) >> 8);
        }
    }

    static void clearMenu(Menu &m)
    {
        memset(&m, 0, sizeof(m));
        m.padsMask = -1;
        m.lang = r8lang::current;
    }

    void pauseCard(Menu &m, Row *rows, const char *gameTitle, int focus, bool haveSave, int padsMask)
    {
        using namespace r8lang;
        static const Id LABELS[PAUSE_ITEMS] = {PAUSE_CONTINUE_T, PAUSE_RESTART_T, PAUSE_SAVE_T,
                                               PAUSE_LOAD_T, PAUSE_SETTINGS_T, PAUSE_HOME_T};
        clearMenu(m);
        for (int k = 0; k < PAUSE_ITEMS; k++)
            rows[k] = {T(LABELS[k]), nullptr, false, k == PAUSE_LOAD && !haveSave};
        m.x0 = 70, m.y0 = 26, m.x1 = 250;
        m.title = T(PAUSE_TITLE);
        m.subtitle = gameTitle && gameTitle[0] ? gameTitle : nullptr;
        m.rows = rows;
        m.nRows = PAUSE_ITEMS;
        m.focus = focus;
        m.langFooter = true;
        m.padsMask = padsMask;
        m.hints[0] = {'A', T(HINT_CHOOSE)};
        m.hints[1] = {'B', T(PAUSE_CONTINUE_T)};
        m.nHints = 2;
    }

    void settingsCard(Menu &m, Row *rows, int focus, bool crtOn, int padsMask, int ledLevel, int gameMusic,
                      const char *footnote)
    {
        using namespace r8lang;
        clearMenu(m);
        m.footnote = footnote;
        rows[SET_LANGUAGE] = {T(r8lang::SET_LANGUAGE), nullptr, true, false};
        rows[SET_CRT] = {T(r8lang::SET_CRT), T(crtOn ? SET_ON : SET_OFF), false, false};
        static const Id LEVELS[5] = {SET_LIGHTS_MID, SET_LIGHTS_OFF, SET_LIGHTS_LOW, SET_LIGHTS_MID, SET_LIGHTS_HIGH};
        rows[r8card::SET_LIGHTS] = {T(r8lang::SET_LIGHTS), T(LEVELS[ledLevel >= 0 && ledLevel <= 4 ? ledLevel : 0]), false, false};
        static const Id MUSIC[3] = {SET_MUSIC_MENUS, SET_MUSIC_ALWAYS, SET_MUSIC_OFF};
        rows[r8card::SET_MUSIC] = {T(r8lang::SET_MUSIC), T(MUSIC[gameMusic >= 0 && gameMusic <= 2 ? gameMusic : 0]), false, false};
        rows[SET_PADTEST] = {T(r8lang::SET_PADTEST), nullptr, false, false};
        m.x0 = 50, m.x1 = 270;
        m.title = T(PAUSE_SETTINGS_T);
        m.rows = rows;
        m.nRows = SET_ITEMS;
        m.focus = focus;
        m.padsMask = padsMask;
        m.y0 = (222 - menuHeight(m)) / 2;
        m.hints[0] = {'A', T(focus == SET_PADTEST ? HINT_CHOOSE : HINT_CHANGE)};
        m.hints[1] = {'B', T(HINT_BACK)};
        m.nHints = 2;
    }

    // ------------------------------------------------------------------ the video mode probe
    static void probeBoth(int y, r8lang::Id id, int ty, int scale, C3 c, int arg = -1)
    {
        char s[64];
        for (int lang = 0; lang < 2; lang++)
        {
            const char *f = r8lang::T(id, lang);
            if (arg >= 0)
                snprintf(s, sizeof(s), f, arg);
            else
                snprintf(s, sizeof(s), "%s", f);
            textCentred(y, s, W / 2, lang ? ty + 10 * scale + 1 : ty, lang ? DIM : c, lang ? 1 : scale);
        }
    }

    void probeRow(int y, const char *modeName, int secondsLeft, bool saved)
    {
        // a frame at the very edge shows how much of the picture the display crops
        const bool edge = y < 2 || y >= 238;
        fill(y, 0, W - 1, edge ? SILK : BLACK);
        fill(y, 0, 1, SILK);
        fill(y, W - 2, W - 1, SILK);
        lightBar(y, 60, 24, 259, 25);
        probeBoth(y, r8lang::VM_TITLE, 36, 2, CREAM);
        if (saved)
        {
            probeBoth(y, r8lang::VM_SAVED, 116, 2, CREAM);
            return;
        }
        if (modeName)
            textCentred(y, modeName, W / 2, 78, DIM);
        probeBoth(y, r8lang::VM_QUESTION, 100, 2, CREAM);
        probeBoth(y, r8lang::VM_KEEP, 140, 1, CREAM);
        probeBoth(y, r8lang::VM_NEXT, 172, 1, SILK, secondsLeft);
        probeBoth(y, r8lang::VM_RETRY, 204, 1, DIM);
    }

    // ------------------------------------------------------------------ the ident
    // Speedline bands (brand pack: rows that run solid silk to a break, then gold dashes that
    // shrink to the right; 2 px bars on a 5 px pitch), as stream.py speedband().
    struct Seg
    {
        int16_t x0, x1;
        uint8_t band, row;
        bool dash;
    };
    static const int MAX_SEGS = 96;
    static Seg segs[MAX_SEGS];
    static int nSegs = 0;
    static const int BAND_X[2] = {0, 120}, BAND_Y[2] = {162, 182}, BAND_W = 200;

    static uint32_t lcg = 1;
    static float frand() // 0..1
    {
        lcg = lcg * 1664525u + 1013904223u;
        return (float)(lcg >> 8) / 16777216.0f;
    }

    void identBegin()
    {
        nSegs = 0;
        for (int band = 0; band < 2; band++)
        {
            lcg = band == 0 ? 12 : 13;
            for (int row = 0; row < 3; row++)
            {
                const int x0 = BAND_X[band], w = BAND_W;
                int b = (int)(w * (0.42f + (frand() * 0.16f - 0.08f)));
                if (nSegs < MAX_SEGS)
                    segs[nSegs++] = {(int16_t)x0, (int16_t)(x0 + b), (uint8_t)band, (uint8_t)row, false};
                int x = x0 + b + 4;
                while (x < x0 + w && nSegs < MAX_SEGS)
                {
                    float t = (float)(x - x0 - b) / (float)(w - b > 1 ? w - b : 1);
                    int ln = (int)(28.0f * powf(1.0f - t, 1.3f) + (float)((int)(frand() * 7.0f) - 3));
                    if (ln < 1)
                        ln = 1;
                    int gap = 3 + (int)(5.0f * t);
                    if (frand() > t * 0.55f)
                    {
                        int e = x + ln < x0 + w ? x + ln : x0 + w;
                        segs[nSegs++] = {(int16_t)x, (int16_t)e, (uint8_t)band, (uint8_t)row, true};
                    }
                    x += ln + gap;
                }
            }
        }
    }

    int identSegment(int i, int frame, bool *strike)
    {
        const int on = 6 + i * 9; // the sweep: one colour after the other, ending before "dimd!"
        bool s = false;
        int level = 0;
        if (frame >= on)
        {
            int u = frame - on;
            level = u >= 6 ? 256 : u * 256 / 6;
            s = u < 4;
        }
        if (frame >= IDENT_LAND && frame < IDENT_LAND + 5)
            s = true; // the whole line flashes as the mark lands
        if (strike)
            *strike = s;
        return level;
    }

    static void coverage(int y, const uint8_t *a, int w, int h, int x, int top, C3 c, int alpha)
    {
        int r = y - top;
        if (alpha <= 0 || r < 0 || r >= h)
            return;
        const uint8_t *p = a + r * w;
        for (int i = 0; i < w; i++)
            if (p[i] && x + i >= 0 && x + i < W)
                blendPx(x + i, c, (p[i] * alpha) >> 8);
    }

    void identRow(int y, int f, int fade)
    {
        using r8ui::ease;
        fill(y, 0, W - 1, BLACK);
        // speedlines, wiping in from the left
        for (int band = 0; band < 2; band++)
        {
            const int r = y - BAND_Y[band];
            if (r < 0 || r >= 12 || (r % 5) >= 2)
                continue;
            const int row = r / 5;
            const int reveal = -20 + (ease(f, band * 12, 48) * (W + 40) >> 8);
            for (int k = 0; k < nSegs; k++)
            {
                const Seg &s = segs[k];
                if (s.band != band || s.row != row)
                    continue;
                for (int x = s.x0; x <= s.x1 && x < reveal; x++)
                    put(x, s.dash ? GOLD : SILK);
            }
        }
        // the wordmark lands on "dimd!"
        const int lw = R8_IDENT_LOGO_W;
        const int lx = (W - lw) / 2;
        const int wmA = ease(f, IDENT_LAND - 20, 20);
        const int top = 66 - ((18 * (256 - wmA)) >> 8);
        coverage(y, r8_ident_drop, lw, R8_IDENT_LOGO_H, lx, top, GLOW, wmA);
        if (y >= top && y < top + R8_IDENT_LOGO_H && wmA > 0)
        {
            const uint8_t *p = r8_ident_word + (y - top) * lw;
            const int g = f - (IDENT_LAND + 6);
            const int glint = g >= 0 && g < 40 ? lx - 30 + g * (lw + 60) / 40 : -1000;
            const int lean = (y - top) / 5;
            for (int i = 0; i < lw; i++)
            {
                if (!p[i])
                    continue;
                C3 c = GOLD;
                int d = lx + i + lean - glint;
                if (d < 0)
                    d = -d;
                if (d < 12)
                    c = mix(GOLD, SILK, (12 - d) * 20);
                blendPx(lx + i, c, (p[i] * wmA) >> 8);
            }
        }
        coverage(y, r8_ident_sub, R8_IDENT_SUB_W, R8_IDENT_SUB_H, lx, 66 + R8_IDENT_SUB_TOP, GLOW, ease(f, IDENT_LAND + 18, 30));
        // the light line: the eight colours sweep in, as on the console's front
        if (y == 214 || y == 215)
        {
            for (int i = 0; i < 8; i++)
            {
                bool strike;
                int lv = identSegment(i, f, &strike);
                C3 c = mix(BLACK, strike ? mix(LL[i], SILK, 160) : LL[i], lv);
                fill(y, 64 + i * 24, 64 + i * 24 + 20, c);
            }
        }
        textCentred(y, "MAKE RIGA 2026", W / 2, 226, mix(DIM, BLACK, 51), 1, false);
        if (y >= 222)
        {
            // the credit fades in last
            const int a = ease(f, IDENT_LAND + 50, 40);
            if (a < 256)
            {
                for (int x = 0; x < W; x++)
                    blendPx(x, BLACK, 256 - a);
            }
        }
        if (fade < 256)
            r8ui::scaleRow(fade);
    }

    // ------------------------------------------------------------------ ident sound
    namespace identSound
    {
        static const int16_t STEPS[89] = {
            7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
            73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
            449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
            2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
            9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
            32767};
        static const int8_t INDEX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
        static int pred, idx;
        static uint32_t pos;            // next ADPCM sample to decode
        static int prev, cur;           // the two decoded samples around the output position
        static uint32_t phase, stepFx;  // 16.16 position between prev and cur, step per output sample
        static int32_t gain, gainStep;  // Q16
        static bool finished = true;

        static int decode()
        {
            if (pos >= R8_IDENT_SAMPLES)
                return 0;
            uint8_t b = r8_ident_adpcm[pos >> 1];
            int code = (pos & 1) ? b >> 4 : b & 15;
            pos++;
            int step = STEPS[idx];
            int d = step >> 3;
            if (code & 4)
                d += step;
            if (code & 2)
                d += step >> 1;
            if (code & 1)
                d += step >> 2;
            pred += (code & 8) ? -d : d;
            if (pred > 32767)
                pred = 32767;
            else if (pred < -32768)
                pred = -32768;
            idx += INDEX[code & 7];
            idx = idx < 0 ? 0 : (idx > 88 ? 88 : idx);
            return pred;
        }

        void begin(uint32_t outRate)
        {
            pred = idx = 0;
            pos = 0;
            prev = 0;
            cur = decode();
            phase = 0;
            stepFx = (uint32_t)(((uint64_t)R8_IDENT_RATE << 16) / (outRate ? outRate : 44100));
            gain = 1 << 16;
            gainStep = 0;
            finished = false;
        }

        int16_t next()
        {
            if (finished)
                return 0;
            int s = prev + (int)(((int64_t)(cur - prev) * (int32_t)(phase & 0xFFFF)) >> 16);
            phase += stepFx;
            while (phase >= 0x10000)
            {
                phase -= 0x10000;
                prev = cur;
                cur = decode();
            }
            if (gainStep)
            {
                gain -= gainStep;
                if (gain <= 0)
                {
                    gain = 0;
                    finished = true;
                }
            }
            if (pos >= R8_IDENT_SAMPLES && prev == cur)
                finished = true;
            return (int16_t)(((int64_t)s * gain) >> 16);
        }

        bool done() { return finished; }

        void fadeOut(int samples)
        {
            if (!finished)
                gainStep = (1 << 16) / (samples > 0 ? samples : 1) + 1;
        }
    }
}
#endif
