// RĪGA-8 PULTS PĀRBAUDE (the controller test): both pads drawn as they are built, every button
// lit while it is down, and under each pad how often every button was pressed and how many of
// those presses lasted a single frame. A finger needs several frames: presses of one frame, or
// a count that goes up while nobody touches the pad, show a pad that fires by itself.
//
// Drawing and counting only, one scanline at a time like riga8cards.h, no hardware state:
// showControllerTestScreen() in menu.cpp reads the ports and hosttest/covers/cards_host renders
// it on a PC. Header only: menu.cpp is the one user in the firmware.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include "riga8cards.h"
#include "riga8lang.h"

#if RIGA8_BRANDING && HSTX
namespace r8pad
{
    using r8ui::C3;
    using r8ui::mix;

    // Buttons in the order a pad sends them (and the menus use): bit 0 A ... bit 7 RIGHT, then
    // the four a 12-button pad has more
    enum Button : uint8_t
    {
        B_A,
        B_B,
        B_SELECT,
        B_START,
        B_UP,
        B_DOWN,
        B_LEFT,
        B_RIGHT,
        BUTTONS, // counted: the ones the console uses
        B_X = BUTTONS,
        B_Y,
        B_L,
        B_R
    };
    static const int COUNT_MAX = 999; // three digits on screen

    struct Pad
    {
        uint16_t now;                // the buttons down in this frame
        bool connected;              // a pad answers on the port
        bool usb;                    // a USB pad counts as this one too
        bool twelve;                 // it has X, Y, L and R
        bool fault;                  // the port reads every button pressed: a broken cable
        uint16_t errors;             // reads no finger can make (nespad_check_signal)
        bool checked;                // a wired pad: errors is measured
        uint8_t run[BUTTONS];        // frames the button has been down now (stops at IGNORE)
        uint16_t presses[BUTTONS];   // since the screen opened
        uint16_t oneFrame[BUTTONS];  // those that were down for one frame only
    };
    static const uint8_t IGNORE = 255;

    // One frame of a pad (once per frame, before drawing). opening: the first frame of the
    // screen; what is down then (the press that opened it) is not counted.
    static inline void count(Pad &p, uint16_t now, bool opening)
    {
        p.now = now;
        for (int b = 0; b < BUTTONS; b++)
        {
            if (!((now >> b) & 1))
            {
                if (p.run[b] == 1 && p.oneFrame[b] < COUNT_MAX)
                    p.oneFrame[b]++;
                p.run[b] = 0;
            }
            else if (opening || p.fault)
                p.run[b] = IGNORE;
            else if (p.run[b] < IGNORE)
            {
                if (++p.run[b] == 1 && p.presses[b] < COUNT_MAX)
                    p.presses[b]++;
            }
        }
    }

    // ------------------------------------------------------------------ the picture
    // The pad's face at 1.4 px a mm, in the proportions of the SĀC ŠEIT page's picture: a
    // latte shell with the cable notch on top and the point below, the chocolate block with
    // the two keys, A up and to the right of B.
    static const int PAD_W = 148, PAD_H = 82;
    static const int PADS_Y = 25, TABLE_Y = 112;

    // The shell in row r, the same from both sides: it starts `side` pixels from the edge of
    // the picture and stops `notch` pixels before its middle.
    struct Span
    {
        int side, notch;
        bool in(int e) const { return e >= side && PAD_W / 2 - 1 - e >= notch; } // e: from the nearer edge
    };
    static inline Span shell(int r)
    {
        if (r < 0 || r >= PAD_H)
            return {PAD_W, 0};
        if (r > 70)
            return {PAD_W / 2 - (PAD_H - r), 0}; // the point
        return {r < 14 ? 25 - r : (r < 60 ? 11 - (r - 14) * 10 / 45 : 1 + (r - 60) * 4 / 5), r < 10 ? 11 - r : 0};
    }

    static inline void put(int x, C3 c)
    {
        if (x >= 0 && x < r8ui::W)
            r8ui::R[x] = (uint8_t)c.r, r8ui::G[x] = (uint8_t)c.g, r8ui::B[x] = (uint8_t)c.b;
    }

    // A round cap with its letter; pressed: bigger, in the light line's colour
    static inline void cap(int y, int cx, int cy, char letter, bool on, C3 lit)
    {
        const int dy = y - cy, rad = on ? 8 : 5;
        if (dy < -rad || dy > rad)
            return;
        for (int dx = -rad; dx <= rad; dx++)
        {
            const int d2 = dx * dx + dy * dy;
            if (d2 <= rad * rad + rad)
                put(cx + dx, on ? (d2 > 44 ? r8card::CHOC : lit) : r8card::CHOC);
        }
        const char s[2] = {letter, 0};
        r8card::text(y, s, cx - 2, cy - 3, on ? r8card::BLACK : r8card::CREAM);
    }

    static inline void padRow(int y, int x0, int y0, int nr, const Pad &p)
    {
        const int r = y - y0;
        if (r < 0 || r >= PAD_H)
            return;
        auto down = [&](int b) { return ((p.now >> b) & 1) != 0; };
        const C3 lit = nr == 0 ? r8card::LL[0] : r8card::LL[7];
        const int cx = x0 + PAD_W / 2;
        const Span above = shell(r - 1), here = shell(r), below = shell(r + 1);
        for (int e = here.side; here.in(e); e++)
        {
            C3 c = r8card::LATTE;
            const int m = PAD_W / 2 - 1 - e; // from the middle
            if (!above.in(e) || !below.in(e) || e == here.side || (here.notch && m == here.notch))
                c = r8card::CREAM; // the edge
            if ((r >= 43 && r <= 67 && m <= 48) || (r >= 35 && r < 43 && m <= 18 + (r - 35)) || (r > 67 && r < 77 && m < 77 - r))
                c = r8card::CHOC;
            if (r >= 35 && r <= 42 && m <= 12)
                c = r8card::LATTE; // the keys' window
            put(x0 + e, c);
            put(x0 + PAD_W - 1 - e, c);
        }
        // the D-pad
        const int dy = r - 28, DX = x0 + 41;
        if (dy >= -12 && dy <= 12)
            for (int dx = -12; dx <= 12; dx++)
            {
                const bool v = dx >= -4 && dx <= 4, h = dy >= -4 && dy <= 4;
                if (!v && !h)
                    continue;
                const int arm = v && h ? -1 : (v ? (dy < 0 ? B_UP : B_DOWN) : (dx < 0 ? B_LEFT : B_RIGHT));
                put(DX + dx, arm >= 0 && down(arm) ? lit : r8card::CHOC);
            }
        // IZVĒLE and SĀKT, B and A
        for (int k = 0; k < 2; k++)
        {
            const bool on = down(k ? B_START : B_SELECT);
            const int kx = cx + (k ? 6 : -7), ky = 39;
            if (r >= ky - (on ? 3 : 1) && r <= ky + (on ? 3 : 1))
                for (int dx = on ? -5 : -4; dx <= (on ? 5 : 4); dx++)
                    put(kx + dx, on ? (r == ky - 3 || r == ky + 3 ? r8card::CHOC : lit) : r8card::SILK);
        }
        cap(y, x0 + 98, y0 + 32, 'B', down(B_B), lit);
        cap(y, x0 + 112, y0 + 27, 'A', down(B_A), lit);
        if (p.twelve)
        {
            // the four more of a 12-button pad: letters, a dark tile while pressed
            static const struct
            {
                uint8_t b;
                char ch;
                uint8_t x, y;
            } MORE[4] = {{B_L, 'L', 26, 5}, {B_Y, 'Y', 80, 24}, {B_X, 'X', 95, 13}, {B_R, 'R', 118, 5}};
            for (const auto &k : MORE)
            {
                const char s[2] = {k.ch, 0};
                if (down(k.b) && r >= k.y - 2 && r <= k.y + 8)
                    r8card::fill(y, x0 + k.x - 3, x0 + k.x + 7, r8card::BLACK);
                r8card::text(y, s, x0 + k.x, y0 + k.y, down(k.b) ? lit : r8card::CHOC);
            }
        }
        const bool there = p.connected || p.usb;
        if (!there)
            r8card::fill(y, x0, x0 + PAD_W - 1, r8card::BLACK, 160); // dark under its words
        // on the block: which pad, and whether it answers
        char s[48];
        if (r >= 45 && r < 56)
        {
            snprintf(s, sizeof(s), r8lang::T(r8lang::CT_PORT), '1' + nr);
            r8card::textCentred(y, s, cx, y0 + 47, there ? r8card::CREAM : r8card::LATTE);
        }
        else if (r >= 56 && r < 68)
        {
            const char *state = r8lang::T(p.fault ? r8lang::CT_FAULT
                                                  : (!p.connected ? r8lang::CT_NONE : (p.twelve && !p.usb ? r8lang::CT_SNES : r8lang::CT_NES)));
            if (p.usb && !p.connected)
                snprintf(s, sizeof(s), "USB");
            else if (p.checked && !p.fault && !p.usb)
                // connected, and the wire's reads no finger can make, counted while the screen is open
                snprintf(s, sizeof(s), r8lang::T(r8lang::CT_ERRORS), (int)p.errors);
            else
                snprintf(s, sizeof(s), "%s%s", state, p.usb ? " + USB" : "");
            r8card::textCentred(y, s, cx, y0 + 58, p.fault || p.errors ? r8card::GOLD : r8card::LATTE);
        }
    }

    // A count, its last digit at xr
    static inline void number(int y, int n, int xr, int ty, C3 c)
    {
        char s[4] = {0, 0, 0, 0};
        int k = 3;
        do
            s[--k] = (char)('0' + n % 10);
        while ((n /= 10) && k);
        r8card::text(y, s + k, xr - ((3 - k) * 6 - 1), ty, c);
    }

    // Under a pad: a line per button with its presses and the ones of a single frame
    static inline void tableRow(int y, int x0, const Pad &p, C3 lit)
    {
        static const uint8_t ORDER[BUTTONS] = {B_UP, B_DOWN, B_LEFT, B_RIGHT, B_SELECT, B_START, B_B, B_A};
        const int X1 = x0 + 92, X2 = x0 + PAD_W - 4, LP = 11, TOP = TABLE_Y + 12;
        const char *h1 = r8lang::T(r8lang::CT_COUNT), *h2 = r8lang::T(r8lang::CT_ONE_FRAME);
        if (y < TOP - 2)
        {
            r8card::text(y, h1, X1 - r8card::textWidth(h1), TABLE_Y, r8card::DIM);
            r8card::text(y, h2, X2 - r8card::textWidth(h2), TABLE_Y, r8card::DIM);
            return;
        }
        const int k = (y - (TOP - 2)) / LP;
        if (k >= BUTTONS)
            return;
        const int b = ORDER[k], ty = TOP + k * LP;
        const bool on = ((p.now >> b) & 1) != 0;
        const char *name;
        switch (b)
        {
        case B_UP: name = r8lang::T(r8lang::CT_UP); break;
        case B_DOWN: name = r8lang::T(r8lang::CT_DOWN); break;
        case B_LEFT: name = r8lang::T(r8lang::CT_LEFT); break;
        case B_RIGHT: name = r8lang::T(r8lang::CT_RIGHT); break;
        case B_SELECT: name = r8lang::T(r8lang::CT_SELECT); break;
        case B_START: name = r8lang::T(r8lang::CT_START); break;
        default: name = b == B_B ? "B" : "A"; break;
        }
        const C3 none = mix(r8card::BLACK, r8card::DIM, 110);
        r8card::text(y, name, x0 + 4, ty, on ? lit : (p.presses[b] ? r8card::SILK : r8card::DIM));
        number(y, p.presses[b], X1, ty, p.presses[b] ? r8card::SILK : none);
        number(y, p.oneFrame[b], X2, ty, p.oneFrame[b] ? r8card::GOLD : none);
    }

    // The whole screen, scanline y. exitHold: 0..256, how far the two buttons that leave have
    // been held.
    static inline void row(int y, const Pad pads[2], int exitHold)
    {
        r8card::fill(y, 0, r8ui::W - 1, r8card::BLACK);
        r8card::textCentred(y, r8lang::T(r8lang::CT_TITLE), r8ui::W / 2, 6, r8card::GOLD, 2);
        for (int i = 0; i < 2; i++)
        {
            const int x0 = i ? r8ui::W - 8 - PAD_W : 8;
            if (y < TABLE_Y - 3)
                padRow(y, x0, PADS_Y, i, pads[i]);
            else if (y < 212)
                tableRow(y, x0, pads[i], i ? r8card::LL[7] : r8card::LL[0]);
        }
        if (y < 210)
            return;
        bool any = false;
        for (int b = 0; b < BUTTONS; b++)
            any |= pads[0].oneFrame[b] || pads[1].oneFrame[b];
        r8card::textCentred(y, r8lang::T(r8lang::CT_ONE_NOTE), r8ui::W / 2, 214, any ? r8card::GOLD : mix(r8card::BLACK, r8card::DIM, 150));
        r8card::textCentred(y, r8lang::T(r8lang::CT_EXIT), r8ui::W / 2, 227, r8card::SILK);
        if (exitHold > 0)
        {
            const int xa = 60, xb = r8ui::W - 61;
            if (y == 237 || y == 238)
                for (int x = xa; x <= xa + (xb - xa) * exitHold / 256; x++)
                    put(x, r8card::lightLine(x, xa, xb));
        }
    }
} // namespace r8pad
#endif
