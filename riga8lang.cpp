// RĪGA-8 on-screen text, see riga8lang.h.
#include <string.h>
#include "riga8lang.h"

namespace r8lang
{
    uint8_t current = LV;
    uint8_t infoFlags = 0;
    uint8_t requestedMode = 0;

    static const char *const TABLE[COUNT][LANG_COUNT] = {
#define R8LANG_ROW(id, lv, en) {lv, en},
        R8LANG_STRINGS(R8LANG_ROW)
#undef R8LANG_ROW
    };

    const char *T(Id id, int lang)
    {
        if (id >= COUNT)
            return "?";
        return TABLE[id][lang == EN ? EN : LV];
    }

    const char *T(Id id) { return T(id, current); }

    // Ā Ē Ī Ū Š Ž Č Ģ Ķ Ļ Ņ, in the order of riga8ui.cpp's ACCENTED[] (capital code points;
    // the small letter is the next code point)
    static const uint16_t LATVIAN[GRID_LATVIAN_COUNT] = {0x0100, 0x0112, 0x012A, 0x016A, 0x0160, 0x017D,
                                                         0x010C, 0x0122, 0x0136, 0x013B, 0x0145};

    int gridEncode(const char *utf8, char *out, int max)
    {
        int n = 0;
        const uint8_t *p = (const uint8_t *)utf8;
        while (*p && n < max - 1)
        {
            uint32_t cp = *p++;
            if (cp >= 0xC0)
            {
                int more = cp >= 0xF0 ? 3 : (cp >= 0xE0 ? 2 : 1);
                cp &= 0x3F >> more;
                for (; more > 0 && (*p & 0xC0) == 0x80; more--)
                    cp = (cp << 6) | (*p++ & 0x3F);
            }
            if (cp < 0x80)
            {
                out[n++] = (char)cp;
                continue;
            }
            char g = '?';
            for (int k = 0; k < GRID_LATVIAN_COUNT; k++)
                if (cp == LATVIAN[k] || cp == (uint32_t)LATVIAN[k] + 1)
                    g = (char)(GRID_LATVIAN_FIRST + k);
            out[n++] = g;
        }
        out[n] = 0;
        return n;
    }

    // The grid strings of the language in use, encoded once (cards_host --check-strings
    // checks that both languages fit)
    static char *gridText;
    static uint16_t gridOffset[COUNT];
    static int gridLang = -1;
    static char gridStore[GRID_STORE];

    const char *G(Id id)
    {
        if (id >= COUNT)
            return "?";
        if (gridLang != current)
        {
            gridText = gridStore;
            int used = 0;
            for (int k = 0; k < COUNT; k++)
            {
                gridOffset[k] = (uint16_t)used;
                const int room = (int)sizeof(gridStore) - used;
                used += gridEncode(T((Id)k), gridStore + used, room > 1 ? room : 1) + 1;
                if (used >= (int)sizeof(gridStore))
                    used = (int)sizeof(gridStore) - 1;
            }
            gridLang = current;
        }
        return gridText + gridOffset[id];
    }
}
