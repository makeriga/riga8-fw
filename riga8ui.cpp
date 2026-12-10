// RĪGA-8 screen kit, see riga8ui.h. The logo and the pixel font come from riga8_brand.h,
// generated from the PCB face font by Riga-8/05-design/logo/make_logo.py.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "pico.h"
#include "FrensHelpers.h"
#include "settings.h"
#include "vumeter.h"
#include "riga8ui.h"

#if RIGA8_BRANDING && HSTX
#include "riga8_brand.h"

namespace r8ui
{
    const C3 CHROME[4] = {{255, 252, 240}, {140, 226, 255}, {255, 120, 214}, {255, 60, 140}};
    const C3 SHADOW = {44, 8, 70};
    const C3 CREAM = {250, 244, 255};
    const C3 CYAN = {120, 228, 255};
    const C3 AMBER = {255, 190, 104};
    const C3 PINK = {255, 128, 220};
    const C3 RED = {255, 96, 120};
    const C3 GREEN = {130, 255, 170};
    const C3 DIMTEXT = {176, 150, 210};

    uint8_t R[W], G[W], B[W];
    int HZ = 140;

    struct Star
    {
        int16_t x, y;
        uint8_t phase;
    };
    static Star stars[40];

    static inline int clamp255(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

    int ease(int f, int t0, int dur)
    {
        int t = f - t0;
        if (t <= 0)
            return 0;
        if (t >= dur)
            return 256;
        int u = 256 - t * 256 / dur;
        return 256 - ((u * u >> 8) * u >> 8);
    }

    void scaleRow(int a, int x0, int x1)
    {
        for (int x = x0; x < x1; x++)
        {
            R[x] = (uint8_t)((R[x] * a) >> 8), G[x] = (uint8_t)((G[x] * a) >> 8), B[x] = (uint8_t)((B[x] * a) >> 8);
        }
    }

    void outputRow(uint16_t *line, int a, int x0)
    {
        if (a >= 256)
        {
            for (int x = x0; x < W; x++)
                line[x] = (uint16_t)(((R[x] >> 3) << 10) | ((G[x] >> 3) << 5) | (B[x] >> 3));
            return;
        }
        for (int x = x0; x < W; x++)
        {
            int r = (R[x] * a) >> 8, g = (G[x] * a) >> 8, b = (B[x] * a) >> 8;
            line[x] = (uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
        }
    }

    // ------------------------------------------------------------------ scene
    void initStars(int maxY)
    {
        for (auto &s : stars)
        {
            s.x = rand() % W;
            s.y = rand() % maxY;
            s.phase = rand() & 255;
        }
    }

    void sceneRow(int y, int f, int sunY, int gridA, int scroll)
    {
        if (y < HZ)
        {
            // Sky: deep indigo to a magenta haze at the horizon.
            int t = y * 256 / HZ;
            C3 c = mix({16, 8, 44}, {150, 36, 120}, (t * t) >> 8);
            for (int x = 0; x < W; x++)
            {
                R[x] = c.r, G[x] = c.g, B[x] = c.b;
            }
            for (auto &s : stars)
            {
                if (s.y == y)
                {
                    int v = (s.phase + f * 2) & 255;
                    int tri = v < 128 ? v : 255 - v;
                    int b = 70 + tri;
                    blendPx(s.x, {b, b, clamp255(b + 40)}, 256 - t); // fade into the haze
                }
            }
            // Sun halo and disc, with the three slats of the routed sun window
            const int HR = SUN_R + 18;
            int dy = y - sunY;
            if (dy > -HR && dy < HR)
            {
                int halfH = (int)sqrtf((float)(HR * HR - dy * dy));
                int halfS = dy > -SUN_R && dy < SUN_R ? (int)sqrtf((float)(SUN_R * SUN_R - dy * dy)) : -1;
                bool slat = (dy >= -28 && dy < -26) || (dy >= -16 && dy < -13) || (dy >= -5 && dy < -1);
                int st = (y - (sunY - SUN_R)) * 256 / (SUN_R + 6);
                if (st > 255)
                    st = 255;
                C3 sun = st < 128 ? mix({255, 226, 96}, {255, 140, 48}, st * 2) : mix({255, 140, 48}, {255, 56, 128}, (st - 128) * 2);
                for (int x = SUN_X - halfH; x <= SUN_X + halfH; x++)
                {
                    if (x < 0 || x >= W)
                        continue;
                    int dx = x - SUN_X;
                    if (!slat && dx >= -halfS && dx <= halfS)
                    {
                        R[x] = sun.r, G[x] = sun.g, B[x] = sun.b;
                    }
                    else
                    {
                        int d2 = dx * dx + dy * dy;
                        int k = (HR * HR - d2) * 256 / (HR * HR - SUN_R * SUN_R);
                        if (k > 256)
                            k = 256;
                        if (k > 0)
                            blendPx(x, {255, 90, 140}, (k * k >> 8) * 3 / 8);
                    }
                }
            }
            return;
        }
        if (y < HZ + 2)
        {
            // Horizon bar: amber, like the bare-FR4 bar on the board
            C3 c = y == HZ ? C3{255, 210, 130} : C3{255, 150, 64};
            for (int x = 0; x < W; x++)
                R[x] = c.r, G[x] = c.g, B[x] = c.b;
            return;
        }
        // Floor
        const int DEPTH = H - HZ;
        int dy = y - HZ;
        int t = dy * 256 / DEPTH;
        C3 base = mix({70, 14, 84}, {22, 6, 40}, t);
        for (int x = 0; x < W; x++)
            R[x] = base.r, G[x] = base.g, B[x] = base.b;
        int la = (t * gridA) >> 8; // lines fade into the haze
        if (la <= 0)
            return;
        const C3 line = {255, 64, 200};
        // Horizontal lines: one where a world grid line falls between this row and the next.
        const int D = 2400, S = 10;
        auto cell = [&](int d) { return ((D << 8) / d + scroll) / (S << 8); };
        int c0 = cell(dy);
        if (c0 != cell(dy + 1) || (dy > 55 && c0 != cell(dy + 2)))
        {
            for (int x = 0; x < W; x++)
                blendPx(x, line, la);
            return;
        }
        // Vertical lines converge on the vanishing point under the sun.
        const int GAP = 44;
        for (int k = -8; k <= 8; k++)
        {
            int x = SUN_X + k * GAP * dy / (DEPTH - 1);
            if (x >= 0 && x < W)
                blendPx(x, line, la);
            if (dy > 60 && x + 1 >= 0 && x + 1 < W)
                blendPx(x + 1, line, la);
        }
    }

    void glassRow(int y, int a, int x0, int x1, int y0, int y1)
    {
        if (a <= 0 || y < y0 || y >= y1)
            return;
        bool edge = y == y0 || y == y1 - 1;
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < W; x++)
        {
            C3 glass = edge ? C3{255, 96, 210} : C3{R[x] * 3 / 8 + 12, G[x] * 3 / 8 + 4, B[x] * 3 / 8 + 26};
            blendPx(x, glass, edge ? a / 2 : a);
        }
    }

    // ------------------------------------------------------------------ text
    uint8_t fontSlice(char c, int row)
    {
        if (row < 0 || row > 7)
            return 0;
        unsigned char u = (unsigned char)c;
        if (u < 32 || u > 126)
            u = '?';
        return r8_font_8x8[(u - 32) + row * 95];
    }

    int textWidth(const char *s, int scale, int spacing)
    {
        // glyph ink is columns 1..5 of the 8 px cell; measure cell to cell, minus the blank edges
        int n = strlen(s);
        return n ? n * (8 * scale + spacing) - spacing - 3 * scale : 0;
    }

    void textRow(int y, const char *s, int tx, int ty, int scale, int spacing, C3 c, int alpha)
    {
        if (alpha <= 0 || y < ty || y >= ty + 8 * scale)
            return;
        int row = (y - ty) / scale;
        tx -= scale; // ink starts at column 1 of the cell
        for (int i = 0; s[i]; i++)
        {
            uint8_t slice = fontSlice(s[i], row);
            int cx = tx + i * (8 * scale + spacing);
            for (int b = 0; slice; b++, slice >>= 1)
            {
                if (!(slice & 1))
                    continue;
                for (int k = 0; k < scale; k++)
                {
                    int x = cx + b * scale + k;
                    if (x >= 0 && x < W)
                        blendPx(x, c, alpha);
                }
            }
        }
    }

    void textShadowRow(int y, const char *s, int tx, int ty, C3 c, int alpha)
    {
        textRow(y, s, tx + 1, ty + 1, 1, 0, SHADOW, alpha);
        textRow(y, s, tx, ty, 1, 0, c, alpha);
    }

    // Latvian capitals: base letter and accent (1 macron, 2 caron, 3 cedilla below).
    // Code points of the capital and the small letter, which shows as the capital.
    struct Accented
    {
        uint16_t upper, lower;
        char base;
        uint8_t accent;
    };
    static const Accented ACCENTED[] = {
        {0x0100, 0x0101, 'A', 1}, {0x0112, 0x0113, 'E', 1}, {0x012A, 0x012B, 'I', 1}, {0x016A, 0x016B, 'U', 1},
        {0x0160, 0x0161, 'S', 2}, {0x017D, 0x017E, 'Z', 2}, {0x010C, 0x010D, 'C', 2},
        {0x0122, 0x0123, 'G', 3}, {0x0136, 0x0137, 'K', 3}, {0x013B, 0x013C, 'L', 3}, {0x0145, 0x0146, 'N', 3},
    };
    static const int N_ACCENTED = sizeof(ACCENTED) / sizeof(ACCENTED[0]);

    int encodeText(const char *utf8, uint8_t *out, int max)
    {
        int n = 0;
        const uint8_t *p = (const uint8_t *)utf8;
        while (*p && n < max)
        {
            uint32_t cp = *p++;
            if (cp >= 0xC0)
            {
                int more = cp >= 0xF0 ? 3 : (cp >= 0xE0 ? 2 : 1);
                cp &= 0x3F >> more;
                while (more-- && (*p & 0xC0) == 0x80)
                    cp = (cp << 6) | (*p++ & 0x3F);
            }
            else if (cp >= 0x80)
                continue; // stray continuation byte
            uint8_t g = 0;
            if (cp >= 'a' && cp <= 'z')
                g = (uint8_t)(cp - 32);
            else if (cp >= 32 && cp < 127)
                g = (uint8_t)cp;
            else if (cp == '\t' || cp == 0xA0)
                g = ' ';
            else if (cp == 0x2013 || cp == 0x2014 || cp == 0x2212)
                g = '-';
            else if (cp == 0x2018 || cp == 0x2019)
                g = '\'';
            else if (cp == 0x201C || cp == 0x201D || cp == 0x201E || cp == 0xAB || cp == 0xBB)
                g = '"';
            else if (cp == 0x2026)
            {
                for (int k = 0; k < 3 && n < max; k++)
                    out[n++] = '.';
                continue;
            }
            else if (cp == 0xB7 || cp == 0x2022)
                g = '-';
            else
            {
                for (int k = 0; k < N_ACCENTED; k++)
                    if (cp == ACCENTED[k].upper || cp == ACCENTED[k].lower)
                        g = (uint8_t)(0x80 + k);
                if (!g)
                    continue; // nothing to draw it with
            }
            if (cp < 32)
                continue;
            out[n++] = g;
        }
        return n;
    }

    int wrapText(const uint8_t *enc, int n, int cols, int maxLines, uint8_t *lines)
    {
        int count = 0, i = 0, len = 0;
        uint8_t *line = lines;
        while (i < n && count < maxLines)
        {
            while (i < n && enc[i] == ' ')
                i++;
            int w0 = i;
            while (i < n && enc[i] != ' ')
                i++;
            int wl = i - w0;
            if (wl == 0)
                break;
            if (len && len + 1 + wl > cols)
            {
                line[len] = 0;
                if (++count >= maxLines)
                {
                    i = w0; // the word that did not fit is left over
                    break;
                }
                line = lines + count * (cols + 1);
                len = 0;
            }
            if (len)
                line[len++] = ' ';
            for (int k = 0; k < wl && len < cols; k++)
                line[len++] = enc[w0 + k];
        }
        if (count < maxLines && len)
        {
            line[len] = 0;
            count++;
        }
        while (i < n && enc[i] == ' ')
            i++;
        if (i < n && count > 0)
        {
            // more text than room: end the last line in "..."
            uint8_t *last = lines + (count - 1) * (cols + 1);
            int l = (int)strlen((char *)last);
            if (l > cols - 3)
                l = cols - 3;
            while (l > 0 && last[l - 1] == ' ')
                l--;
            last[l++] = '.', last[l++] = '.', last[l++] = '.';
            last[l] = 0;
        }
        return count;
    }

    uint8_t glyphSlice(uint8_t g, int r)
    {
        if (g < 0x80)
            return (r >= 0 && r < 7) ? fontSlice((char)g, r) : 0;
        const Accented &a = ACCENTED[(g - 0x80) % N_ACCENTED];
        if (r >= 0 && r < 7)
            return fontSlice(a.base, r);
        switch (a.accent)
        {
        case 1:
            return r == -2 ? 0x0E << 1 : 0; // macron over columns 2..4
        case 2:
            return r == -2 ? 0x0A << 1 : (r == -1 ? 0x04 << 1 : 0); // caron
        default:
            return r == 8 ? 0x04 << 1 : (r == 9 ? 0x02 << 1 : 0); // cedilla below
        }
    }

    void text6Row(int y, const uint8_t *s, int tx, int ty, C3 c, int alpha)
    {
        if (alpha <= 0 || y < ty - 2 || y > ty + 10)
            return;
        for (int pass = 0; pass < 2; pass++)
        {
            const int o = pass == 0 ? 1 : 0; // the shadow first, one pixel right and down
            const int r = y - ty - o;
            const C3 col = pass == 0 ? SHADOW : c;
            const int a = pass == 0 ? (alpha * 170) >> 8 : alpha;
            int x = tx + o - 1; // ink starts at column 1 of the cell
            for (int i = 0; s[i]; i++, x += 6)
            {
                uint8_t slice = glyphSlice(s[i], r);
                for (int b = 0; slice; b++, slice >>= 1)
                    if ((slice & 1) && x + b >= 0 && x + b < W)
                        blendPx(x + b, col, a);
            }
        }
    }

    // ------------------------------------------------------------------ logo
    struct Logo
    {
        const uint8_t *a, *drop;
        int w, h, capTop, base, dropOff;
    };
    static const Logo LOGOS[2] = {
        {r8_logo_boot, r8_logo_boot_drop, R8_LOGO_BOOT_W, R8_LOGO_BOOT_H, R8_LOGO_BOOT_CAP_TOP, R8_LOGO_BOOT_BASE, R8_LOGO_BOOT_DROP_OFF},
        {r8_logo_menu, r8_logo_menu_drop, R8_LOGO_MENU_W, R8_LOGO_MENU_H, R8_LOGO_MENU_CAP_TOP, R8_LOGO_MENU_BASE, R8_LOGO_MENU_DROP_OFF},
    };
    int logoWidth(LogoSize s) { return LOGOS[s].w; }
    int logoHeight(LogoSize s) { return LOGOS[s].h; }

    // The R1 block wordmark (brand pack v2): flat ENIG gold with its glow drop line, a silk
    // glint running across it. `shadow` is kept for the callers: the R1 mark has no shadow.
    static inline C3 rgb555c(uint16_t c) { return {((c >> 10) & 31) * 255 / 31, ((c >> 5) & 31) * 255 / 31, (c & 31) * 255 / 31}; }
    void logoRow(int y, LogoSize s, int x, int top, int alpha, int glint, bool shadow)
    {
        (void)shadow;
        if (alpha <= 0)
            return;
        const Logo &L = LOGOS[s];
        int r = y - top;
        if (r < 0 || r >= L.h)
            return;
        static const C3 gold = rgb555c(R8_SCR_WORDMARK), glow = rgb555c(R8_SCR_DROP_LINE), silk = rgb555c(R8_SCR_TEXT);
        const uint8_t *d = L.drop + r * L.w;
        for (int i = 0; i < L.w; i++)
            if (d[i] && x + i >= 0 && x + i < W)
                blendPx(x + i, glow, (d[i] * alpha) >> 8);
        const int lean = (r - L.capTop) / 5; // 12 degrees
        const uint8_t *p = L.a + r * L.w;
        for (int i = 0; i < L.w; i++)
        {
            int xx = x + i;
            if (!p[i] || xx < 0 || xx >= W)
                continue;
            C3 cc = gold;
            if (glint != NO_GLINT)
            {
                int dd = xx + lean - glint;
                if (dd < 0)
                    dd = -dd;
                if (dd < 10)
                    cc = mix(gold, silk, (10 - dd) * 22);
            }
            blendPx(xx, cc, (p[i] * alpha) >> 8);
        }
    }

    int subWidth() { return R8_SUB_W; }
    int subHeight() { return R8_SUB_H; }
    int subTopBelow(int logoTop)
    {
        // PCB lockup: subtitle baseline 5/7 of the cap height below the wordmark's baseline;
        // the subtitle mask has two accent rows above its 7-row cap.
        const Logo &L = LOGOS[LOGO_BOOT];
        int capH = L.base - L.capTop;
        return logoTop + L.base + capH * 5 / 7 - 7 - 2;
    }
    void subRow(int y, int x, int top, C3 c, int alpha)
    {
        int r = y - top;
        if (alpha <= 0 || r < 0 || r >= R8_SUB_H)
            return;
        const uint8_t *p = r8_sub + r * R8_SUB_W;
        for (int i = 0; i < R8_SUB_W; i++)
            if (p[i] && x + i >= 0 && x + i < W)
                blendPx(x + i, c, alpha);
    }

    // ------------------------------------------------------------------ boot chime
    // An original motif: three bell notes climb (D5, G5, B5, panned left to right) while the
    // horizon opens, then a strummed G major 9 chord blooms as the wordmark lands, with two high
    // sparkles on the glint, over a soft G/D pad. Additive bells (sine table, five partials with
    // exponential decay), a ping-pong echo and a soft clip; 2-3 ms of CPU per frame. Samples go
    // into the HSTX audio packet queue, topped up several times a frame.
    namespace chime
    {
        static const int TABLE_BITS = 10, TABLE_N = 1 << TABLE_BITS;
        static const int MAX_OSC = 5;
        static const uint32_t QUEUE_TARGET = HSTX_AUDIO_DI_HIGH_WATERMARK - 10;

        struct Note
        {
            float hz;
            int frame; // start, in boot frames
            float gain;
            float tau; // decay time constant of the fundamental, s (0: pad)
            float pan; // 0 left .. 1 right
        };
        static const Note NOTES[] = {
            {98.00f, 4, 0.070f, 0.0f, 0.35f}, // pad: G2, D3
            {146.83f, 4, 0.055f, 0.0f, 0.65f},
            {587.33f, RIGA8_BOOT_NOTE1, 0.20f, 0.9f, 0.20f}, // the climb
            {783.99f, RIGA8_BOOT_NOTE2, 0.20f, 0.9f, 0.50f},
            {987.77f, RIGA8_BOOT_NOTE3, 0.20f, 1.1f, 0.80f},
            {196.00f, RIGA8_BOOT_CHORD, 0.15f, 2.0f, 0.50f}, // the bloom: G3 D4 F#4 B4 D5 A5
            {293.66f, RIGA8_BOOT_CHORD + 1, 0.11f, 1.9f, 0.30f},
            {369.99f, RIGA8_BOOT_CHORD + 2, 0.09f, 1.8f, 0.70f},
            {493.88f, RIGA8_BOOT_CHORD + 3, 0.09f, 1.7f, 0.40f},
            {587.33f, RIGA8_BOOT_CHORD + 4, 0.08f, 1.6f, 0.60f},
            {880.00f, RIGA8_BOOT_CHORD + 5, 0.06f, 1.4f, 0.85f},
            {1479.98f, RIGA8_BOOT_GLINT + 6, 0.045f, 0.6f, 0.85f}, // sparkles
            {2349.32f, RIGA8_BOOT_GLINT + 14, 0.030f, 0.45f, 0.15f},
        };
        static const int N_NOTES = sizeof(NOTES) / sizeof(NOTES[0]);

        struct Osc
        {
            uint32_t ph, inc;
            float amp, k;
        };
        struct Voice
        {
            Osc o[MAX_OSC];
            int n;
            uint32_t start;
            bool pad, done;
            float env, gl, gr;
        };
        static Voice voices[N_NOTES];
        static float *sine = nullptr;
        static int16_t *echo = nullptr; // stereo, interleaved
        static int echoLen = 0, echoPos = 0;
        static uint32_t pos = 0, rate = 44100, attack = 1;
        static float master = 1.0f, fadeStep = 0.0f;
        static bool active = false, padsReleased = false;

        void finish()
        {
            active = false;
            free(sine);
            sine = nullptr;
            free(echo);
            echo = nullptr;
        }

        void begin()
        {
            active = false;
            if (!settings.flags.audioEnabled)
            {
                printf("Boot chime: audio is off in the settings\n");
                return;
            }
            rate = pico_hdmi_get_audio_sample_rate();
            if (rate < 8000 || rate > 96000)
                rate = 44100;
            sine = (float *)malloc(TABLE_N * sizeof(float));
            if (!sine)
                return;
            for (int i = 0; i < TABLE_N; i++)
                sine[i] = sinf(i * (6.28318531f / TABLE_N));
            echoLen = (int)(rate * 0.15f);
            echo = (int16_t *)malloc(echoLen * 2 * sizeof(int16_t));
            if (echo)
                memset(echo, 0, echoLen * 2 * sizeof(int16_t));
            echoPos = 0;
            pos = 0;
            master = 1.0f;
            fadeStep = 0.0f;
            padsReleased = false;
            attack = rate / 330; // 3 ms strike
            static const float BELL[MAX_OSC][3] = {
                {1.0f, 1.00f, 1.0f}, {1.0031f, 0.45f, 1.0f}, {2.0f, 0.32f, 2.2f}, {3.0f, 0.12f, 3.5f}, {4.17f, 0.20f, 9.0f}};
            static const float PAD[3][3] = {{1.0f, 1.0f, 0}, {1.004f, 0.8f, 0}, {2.0f, 0.18f, 0}};
            for (int v = 0; v < N_NOTES; v++)
            {
                const Note &nt = NOTES[v];
                Voice &vc = voices[v];
                vc.start = (uint32_t)nt.frame * rate / 60;
                vc.pad = nt.tau == 0.0f;
                vc.done = false;
                vc.env = 0.0f;
                vc.gl = sqrtf(1.0f - nt.pan) * nt.gain;
                vc.gr = sqrtf(nt.pan) * nt.gain;
                vc.n = vc.pad ? 3 : MAX_OSC;
                for (int i = 0; i < vc.n; i++)
                {
                    const float *p = vc.pad ? PAD[i] : BELL[i];
                    Osc &o = vc.o[i];
                    o.ph = (uint32_t)(i * 0x2A000000u); // spread the start phases
                    o.inc = (uint32_t)((double)nt.hz * p[0] * 4294967296.0 / rate);
                    o.amp = p[1];
                    o.k = vc.pad ? 1.0f : expf(-p[2] / (nt.tau * rate));
                }
            }
            active = true;
            printf("Boot chime: %lu Hz, %s\n", (unsigned long)rate, video_output_get_dvi_mode() ? "DVI mode (no audio packets)" : "audio packets on");
        }

        void fadeOut(int frames)
        {
            if (active)
                fadeStep = 1.0f / ((float)frames * rate / 60.0f);
        }

        static inline int16_t toPcm(float x)
        {
            if (x > 1.0f)
                x = 1.0f;
            else if (x < -1.0f)
                x = -1.0f;
            x = x * (1.5f - 0.5f * x * x); // soft clip
            return (int16_t)(x * 26000.0f);
        }

        static void renderSample(int16_t &outL, int16_t &outR)
        {
            const uint32_t padRelease = (uint32_t)RIGA8_BOOT_END * rate / 60;
            if (!padsReleased && pos >= padRelease)
                padsReleased = true;
            float l = 0.0f, r = 0.0f;
            for (int v = 0; v < N_NOTES; v++)
            {
                Voice &vc = voices[v];
                if (vc.done || pos < vc.start)
                    continue;
                float s = 0.0f;
                for (int i = 0; i < vc.n; i++)
                {
                    Osc &o = vc.o[i];
                    s += o.amp * sine[o.ph >> (32 - TABLE_BITS)];
                    o.ph += o.inc;
                    o.amp *= o.k;
                }
                if (vc.pad)
                {
                    float target = padsReleased ? 0.0f : 1.0f; // slow swell, slower release
                    vc.env += (target - vc.env) * (padsReleased ? 0.00006f : 0.00004f);
                    s *= vc.env;
                    if (padsReleased && vc.env < 0.0005f)
                        vc.done = true;
                }
                else
                {
                    uint32_t t = pos - vc.start;
                    if (t < attack)
                        s *= (float)t / attack;
                    if (vc.o[0].amp < 0.0005f)
                        vc.done = true;
                }
                l += s * vc.gl;
                r += s * vc.gr;
            }
            if (echo)
            {
                // ping-pong: the left tap feeds the right line and the other way round
                int16_t *e = echo + 2 * echoPos;
                float dl = e[0] * (1.0f / 32767.0f), dr = e[1] * (1.0f / 32767.0f);
                float inL = (l + r) * 0.5f * 0.55f + dr * 0.42f;
                float inR = dl * 0.42f;
                e[0] = (int16_t)(inL > 1.0f ? 32767 : (inL < -1.0f ? -32767 : inL * 32767.0f));
                e[1] = (int16_t)(inR > 1.0f ? 32767 : (inR < -1.0f ? -32767 : inR * 32767.0f));
                if (++echoPos >= echoLen)
                    echoPos = 0;
                l += dl * 0.30f;
                r += dr * 0.30f;
            }
            if (fadeStep > 0.0f)
            {
                master -= fadeStep;
                if (master < 0.0f)
                    master = 0.0f;
            }
            outL = toPcm(l * master);
            outR = toPcm(r * master);
            pos++;
        }

        void topUp()
        {
            if (!active)
                return;
            for (int packets = 0; packets < 64 && hstx_di_queue_get_level() < QUEUE_TARGET; packets++)
            {
                for (int i = 0; i < 4; i++)
                {
                    int16_t l, r;
                    renderSample(l, r);
                    hstx_push_audio_sample(l, r);
                }
            }
            if (fadeStep > 0.0f && master <= 0.0f)
                finish();
        }
    } // namespace chime

    // ------------------------------------------------------------------ menu skin
    MenuLayout menuLayout = LAYOUT_GENERIC;
    static bool menuStars = false;

    // The menu backdrop: the scene with the sun lower and the grid drifting slowly, dimmed so
    // text reads anywhere; a glass panel behind the text; in the browser, the logo band on top.
    void menuBackgroundRow(int y, int frame, int listY0, int listY1)
    {
        if (!menuStars)
        {
            initStars(100);
            menuStars = true;
        }
        HZ = 150;
        sceneRow(y, frame, HZ - 2, 256, frame * 20);
        if (menuLayout == LAYOUT_COVERS)
        {
            // the covers stand on the floor grid; the sky is dimmed more for the text panels
            scaleRow(y < HZ ? 150 : 190);
        }
        else if (menuLayout == LAYOUT_BROWSER)
        {
            scaleRow(y < listY0 ? 210 : 165);
            glassRow(y, 214, 8, W - 8, listY0, listY1);
            int lx = (W - logoWidth(LOGO_MENU)) / 2;
            int g = frame % 480; // a glint every 8 s
            int glint = g < 36 ? lx - 20 + g * (logoWidth(LOGO_MENU) + 40) / 36 : NO_GLINT;
            logoRow(y, LOGO_MENU, lx, 1, 256, glint);
        }
        else
        {
            // any other screen: one dark glass over everything, no edges for its text to sit on
            scaleRow(150);
            glassRow(y, 200, 0, W, -1, H + 1);
        }
    }

    C3 themeColour(uint16_t c)
    {
        int r = ((c >> 10) & 31) << 3, g = ((c >> 5) & 31) << 3, b = (c & 31) << 3;
        int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
        int mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
        if (mx - mn < 64)
        {
            int lum = (r * 3 + g * 6 + b) / 10;
            return lum > 70 && lum < 170 ? DIMTEXT : CREAM; // black text was meant for a light screen
        }
        if (r >= g && r >= b)
            return g > b + 60 ? AMBER : (b > g + 40 && b * 2 > r ? PINK : RED);
        if (g >= r && g >= b)
            return b > r + 40 ? CYAN : (r > b + 60 ? AMBER : GREEN);
        return r > g + 40 ? PINK : CYAN;
    }

    void headerRow(int y, int y0, const char *title, bool tall)
    {
        const int h = tall ? 16 : 8; // band height; the line goes on its last row
        if (y < y0 || y >= y0 + h)
            return;
        if (y == y0 + h - 1)
        {
            // the line under the band: amber in the middle, fading out to the sides
            for (int x = 0; x < W; x++)
            {
                int d = x < W / 2 ? W / 2 - x : x - W / 2;
                int a = 230 - d * 230 / (W / 2);
                if (a > 0)
                    blendPx(x, {255, 170, 90}, a);
            }
            return;
        }
        for (int x = 0; x < W; x++)
            blendPx(x, mix({120, 30, 120}, {60, 30, 150}, x * 256 / W), 150);
        if (tall)
        {
            // 2x at the font's own 6 px pitch (12 px), with a drop shadow
            const int tw = textWidth(title, 2, -4);
            const int tx = (W - tw) / 2;
            textRow(y, title, tx + 1, y0 + 2, 2, -4, SHADOW, 200);
            textRow(y, title, tx, y0 + 1, 2, -4, CREAM, 256);
            return;
        }
        static uint8_t enc[40];
        static const char *last = nullptr;
        static int n = 0;
        if (title != last)
        {
            last = title;
            n = encodeText(title, enc, sizeof(enc) - 1);
            enc[n] = 0;
        }
        text6Row(y, enc, (W - text6Width(n)) / 2, y0, CREAM); // rows y0..y0+6, the line under it
    }

    // A Latvian letter in the text grid, whose rows are only 8 px apart: the macron or caron
    // goes in the row above the cap line (the line the row above leaves for its shadow) and the
    // letter loses one of its repeated rows, so the accent never touches the row above; the
    // cedilla is one dot in the shadow row below. k: index in ACCENTED, r: -1 .. 7.
    static uint8_t compactSlice(int k, int r)
    {
        const Accented &a = ACCENTED[k % N_ACCENTED];
        if (a.accent == 3)
            return r == 7 ? 0x04 << 1 : ((r >= 0 && r < 7) ? fontSlice(a.base, r) : 0);
        if (r == -1)
            return a.accent == 1 ? 0x0E << 1 : 0x0A << 1;
        if (r == 0)
            return a.accent == 2 ? 0x04 << 1 : 0;
        if (r < 1 || r > 6)
            return 0;
        // drop the repeated row nearest the middle (row 1 when none repeats: Ž)
        int drop = 1, best = 99;
        for (int i = 1; i < 7; i++)
            if (fontSlice(a.base, i) == fontSlice(a.base, i - 1))
            {
                const int d = i * 2 - 7 < 0 ? 7 - i * 2 : i * 2 - 7;
                if (d < best)
                    best = d, drop = i;
            }
        const int src = r - 1 < drop ? r - 1 : r;
        return fontSlice(a.base, src);
    }

    void gridRow(int y, int rowTop, const GridCell *cells, int cols, int x0)
    {
        if (y < rowTop - 1 || y >= rowTop + 8)
            return;
        auto used = [&](int c) { return cells[c].tile || (cells[c].ch != ' ' && cells[c].ch != 0); };
        int first = -1, last = -1;
        for (int c = 0; c < cols; c++)
            if (used(c))
            {
                if (first < 0)
                    first = c;
                last = c;
            }
        if (first < 0)
            return;
        // A row centred in the grid (titles, messages, hints) stays centred as a whole. A row
        // with a gap of three blanks or more is columns (a label and its value): not centred.
        const int right = cols - 1 - last;
        bool centred = first - right <= 1 && right - first <= 1;
        for (int c = first, gap = 0; c <= last && centred; c++)
        {
            gap = used(c) ? 0 : gap + 1;
            if (gap >= 3)
                centred = false;
        }
        int a = first;
        while (a <= last)
        {
            // a run ends at two blanks in a row, or where a lit tile starts or stops
            int b = a;
            if (!centred)
            {
                while (b + 1 <= last)
                {
                    int nb = b + 1;
                    if (cells[nb].tile != cells[a].tile)
                        break;
                    if (!used(nb) && (nb + 1 > last || !used(nb + 1)))
                        break;
                    b = nb;
                }
            }
            else
                b = last;
            const int n = b - a + 1;
            const int width = n * 6 - 1;
            int x = centred ? x0 + ((first + last + 1) * 8) / 2 - width / 2 : x0 + a * 8;
            bool tile = false;
            for (int c = a; c <= b; c++)
                tile |= cells[c].tile;
            if (tile && y >= rowTop)
                for (int px = x - 3; px < x + width + 3; px++)
                    if (px >= 0 && px < W)
                        blendPx(px, {120, 70, 200}, 120);
            for (int c = a; c <= b; c++, x += 6)
            {
                char ch = cells[c].ch;
                if (ch == ' ' || ch == 0)
                    continue;
                const bool lv = ch >= GRID_LATVIAN_FIRST && ch < GRID_LATVIAN_FIRST + N_ACCENTED;
                if (!lv && ((uint8_t)ch > 126 || (uint8_t)ch < 32))
                    ch = '?'; // code page bytes from file names: the font has ASCII only
                if (ch >= 'a' && ch <= 'z')
                    ch -= 32;
                for (int pass = 0; pass < 2; pass++)
                {
                    const int o = pass == 0 ? 1 : 0; // the shadow first, one pixel right and down
                    const int r = y - rowTop - o;
                    uint8_t slice = lv ? compactSlice(ch - GRID_LATVIAN_FIRST, r)
                                       : ((r >= 0 && r < 7) ? fontSlice(ch, r) : 0);
                    const C3 col = pass == 0 ? SHADOW : cells[c].fg;
                    const int a = pass == 0 ? 170 : 256;
                    for (int b = 0; slice; b++, slice >>= 1)
                        if ((slice & 1) && x + o - 1 + b >= 0 && x + o - 1 + b < W)
                            blendPx(x + o - 1 + b, col, a);
                }
            }
            a = b + 1;
            while (a <= last && !used(a))
                a++;
        }
    }

    void cardRow(int y, int x0, int x1, int y0, int y1)
    {
        if (y < y0 || y >= y1)
            return;
        const bool edge = y == y0 || y == y1 - 1;
        const int cut = (y == y0 || y == y1 - 1) ? 2 : ((y == y0 + 1 || y == y1 - 2) ? 1 : 0); // corners
        for (int x = x0 + cut; x < x1 - cut && x < W; x++)
        {
            if (x < 0)
                continue;
            bool side = x == x0 + cut || x == x1 - cut - 1;
            if (edge || side)
                blendPx(x, {255, 96, 210}, 200);
            else
            {
                C3 glass = {R[x] / 4 + 10, G[x] / 4 + 4, B[x] / 4 + 24};
                blendPx(x, glass, 235);
            }
        }
    }

    void selectionRow(int y, int y0, int x0, int x1)
    {
        // a 9 px bar around the 8 px text row: magenta into violet, lit edges, amber notch
        if (y < y0 - 1 || y > y0 + 7)
            return;
        bool edge = y == y0 - 1 || y == y0 + 7;
        int span = x1 - x0;
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < W; x++)
        {
            C3 c = mix({236, 48, 170}, {110, 56, 250}, (x - x0) * 256 / span);
            if (edge)
                c = mix(c, {255, 255, 255}, 90);
            blendPx(x, c, edge ? 200 : 225);
        }
        for (int x = x0; x < x0 + 3 && x < W; x++)
            if (x >= 0)
                blendPx(x, AMBER, 255);
    }
} // namespace r8ui
#endif
