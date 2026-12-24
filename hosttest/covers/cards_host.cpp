// Host harness for the RĪGA-8 UI v2 cards (pico_shared/riga8cards.cpp): renders the power-on
// ident, the video mode probe, PAUZE, IESTATĪJUMI and SERVISS to PPM on Linux, in Latvian and English, and checks that every
// string in the language table (riga8lang.h) has glyphs in the R8 font. See README.md.
//
//   cards_host OUTDIR [GAME.ppm]   render the scenes (GAME: a 256 x 240 game frame for PAUZE)
//   cards_host --check-strings     list strings with letters the font does not have
//   cards_host --ident-wav OUT.wav decode the ident's sound as the console plays it (44.1 kHz)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "settings.h"
#include "riga8ui.h"
#include "riga8cards.h"
#include "riga8lang.h"

HostSettings settings = {{0}};
extern "C" void hstx_push_audio_sample(const int, const int) {}
extern "C" uint32_t hstx_di_queue_get_level(void) { return 0; }
extern "C" uint32_t pico_hdmi_get_audio_sample_rate(void) { return 44100; }
extern "C" bool video_output_get_dvi_mode(void) { return false; }

static uint16_t game[240][320]; // the game picture as the frame buffer holds it (x 32..287)

static void loadGame(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    int w, h, mx;
    if (fscanf(f, "P6 %d %d %d", &w, &h, &mx) != 3 || w != 256 || h != 240)
    {
        fclose(f);
        return;
    }
    fgetc(f);
    for (int y = 0; y < 240; y++)
        for (int x = 0; x < 256; x++)
        {
            unsigned char p[3];
            if (fread(p, 1, 3, f) != 3)
                break;
            game[y][x + 32] = (uint16_t)(((p[0] >> 3) << 10) | ((p[1] >> 3) << 5) | (p[2] >> 3));
        }
    fclose(f);
}

typedef void (*RowFn)(int y, const void *ctx);

static void shot(const std::string &path, RowFn fn, const void *ctx)
{
    static uint16_t line[320];
    FILE *f = fopen(path.c_str(), "wb");
    fprintf(f, "P6\n320 240\n255\n");
    for (int y = 0; y < 240; y++)
    {
        fn(y, ctx);
        r8ui::outputRow(line, 256, 0);
        for (int x = 0; x < 320; x++)
        {
            uint16_t v = line[x];
            unsigned char rgb[3] = {(unsigned char)(((v >> 10) & 31) << 3), (unsigned char)(((v >> 5) & 31) << 3),
                                    (unsigned char)((v & 31) << 3)};
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
    printf("%s\n", path.c_str());
}

struct IdentCtx
{
    int frame, fade;
};
static void identFn(int y, const void *c)
{
    const IdentCtx *i = (const IdentCtx *)c;
    r8card::identRow(y, i->frame, i->fade);
}

struct ProbeCtx
{
    const char *mode;
    int seconds;
    bool saved;
};
static void probeFn(int y, const void *c)
{
    const ProbeCtx *p = (const ProbeCtx *)c;
    r8card::probeRow(y, p->mode, p->seconds, p->saved);
}

struct CardCtx
{
    const r8card::Menu *m;
    bool overGame;
};
static void cardFn(int y, const void *c)
{
    const CardCtx *k = (const CardCtx *)c;
    if (k->overGame)
        r8card::pictureRow(game[y], r8card::PAUSE_DIM);
    else
        r8card::fill(y, 0, 319, r8card::BLACK);
    r8card::menuRow(y, *k->m);
}

// SERVISS: a replica of showSettingsMenu's RĪGA-8 screen (menu.cpp) - the same text grid,
// strings and skin functions (RomSelect_DrawLine), with a fixed set of rows as in a game.
struct GridScreen
{
    enum { COLS = 40, ROWS = 30 };
    char ch[ROWS][COLS];
    r8ui::C3 fg[ROWS][COLS];
    const char *title;
    int selected;
    void clear()
    {
        memset(ch, ' ', sizeof(ch));
        title = nullptr;
        selected = -1;
    }
    void put(int col, int row, const char *text, r8ui::C3 c)
    {
        for (int i = 0; text[i] && col + i < COLS; i++)
            ch[row][col + i] = text[i], fg[row][col + i] = c;
    }
    // putHints: key / words alternating, '_' joins words
    void hints(int row, const char *h)
    {
        int col = (COLS - (int)strlen(h)) / 2, token = 0;
        for (const char *p = h; *p;)
        {
            if (*p == ' ')
            {
                p++, col++;
                continue;
            }
            int n = 0;
            char tok[24];
            while (p[n] && p[n] != ' ' && n < 23)
                tok[n] = p[n] == '_' ? ' ' : p[n], n++;
            tok[n] = 0;
            put(col, row, tok, (token & 1) ? r8ui::DIMTEXT : r8ui::AMBER);
            col += n, p += n, token++;
        }
    }
};
static GridScreen grid;

static void gridFn(int y, const void *)
{
    r8ui::menuBackgroundRow(y, 0, 3 * 8 - 2, (GridScreen::ROWS - 4) * 8 + 3);
    if (grid.title && y < 16)
        r8ui::headerRow(y, 0, grid.title, true);
    if (grid.selected >= 0)
        r8ui::selectionRow(y, grid.selected * 8, 8, 312);
    const int row0 = y / 8, rowN = (y % 8) == 7 ? row0 + 1 : row0;
    for (int row = row0; row <= rowN && row < GridScreen::ROWS; row++)
    {
        r8ui::GridCell cells[GridScreen::COLS];
        for (int col = 0; col < GridScreen::COLS; col++)
        {
            cells[col].ch = grid.ch[row][col];
            cells[col].tile = false;
            cells[col].fg = row == grid.selected ? r8ui::C3{255, 255, 255} : grid.fg[row][col];
        }
        r8ui::gridRow(y, row * 8, cells, GridScreen::COLS, 0);
    }
}

static void servissScreen(int focusRow)
{
    using namespace r8lang;
    struct Opt
    {
        Id label, value; // value NONE: an action row
    };
    const Id NONE = (Id)-1;
    static const Opt opts[] = {{SV_QUIT_GAME, NONE},      {SV_RESET_GAME, NONE},       {SV_SAVESTATES, NONE},
                               {SV_SCREENMODE, SV_SM_8_7_SL}, {SV_SCANLINE_TYPE, SV_SL_LCD}, {SV_DISPLAY_MODE, SV_DVI_A},
                               {SV_FPS, SV_OFF},              {SV_LIGHTS, SV_MUSIC},          {SV_RAPID_A, SV_OFF},
                               {SV_RAPID_B, SV_OFF},          {SV_PALETTE, SV_PAL_DEFAULT},   {SV_SPRITE_LIMIT, SV_ON},
                               {SV_OVERSCAN, SV_OFF},         {SV_EXT_AUDIO, SV_OFF},         {SV_PADTEST, NONE},
                               {SV_RECENT, NONE},           {SV_USB_DRIVE, NONE},         {SV_BOOTSEL, NONE}};
    static const Id descr[] = {SVD_QUIT_GAME, SVD_RESET_GAME, SVD_SAVESTATES, SVD_SCREENMODE, SVD_SCANLINE_TYPE,
                               SVD_DISPLAY_MODE, SVD_FPS, SVD_LIGHTS, SVD_RAPID, SVD_RAPID, SVD_PALETTE,
                               SVD_SPRITE_LIMIT, SVD_OVERSCAN, SVD_EXT_AUDIO, SVD_PADTEST, SVD_RECENT, SVD_USB_DRIVE,
                               SVD_BOOTSEL};
    const int n = (int)(sizeof(opts) / sizeof(opts[0]));
    grid.clear();
    grid.title = G(SERVICE_TITLE);
    int row = 3;
    for (int i = 0; i < n; i++, row++)
    {
        const char *label = G(opts[i].label);
        grid.put(1, row, label, r8ui::CREAM);
        if (opts[i].value != NONE)
        {
            int vc = 23, ll = (int)strlen(label);
            if (vc < ll + 3)
                vc = ll + 3;
            grid.put(vc, row, G(opts[i].value), r8ui::CYAN);
        }
    }
    grid.selected = 3 + focusRow;
    row++;
    char line[64];
    snprintf(line, sizeof(line), "%s  %s  %s", G(SV_SAVE), G(SV_CANCEL), G(SV_DEFAULT));
    grid.put((GridScreen::COLS - (int)strlen(line)) / 2, row++, line, r8ui::CREAM);
    grid.put(1, row, G(descr[focusRow]), r8ui::DIMTEXT);
    const bool action = opts[focusRow].value == NONE;
    if (action)
        snprintf(line, sizeof(line), G(SV_HINT_OPEN), "A");
    else
        snprintf(line, sizeof(line), "%s", G(SV_HINT_CHANGE));
    grid.hints(GridScreen::ROWS - 2, line);
    snprintf(line, sizeof(line), G(SV_HINT_BACK_SAVE), "B");
    grid.hints(GridScreen::ROWS - 1, line);
}

static int checkStrings()
{
    int bad = 0, n = 0;
    for (int lang = 0; lang < 2; lang++)
        for (int k = 0; k < r8lang::COUNT; k++)
        {
            const char *s = r8lang::T((r8lang::Id)k, lang);
            // code points in, glyphs out: encodeText drops what the font cannot draw
            int cps = 0;
            bool lower = false;
            for (const unsigned char *p = (const unsigned char *)s; *p; p++)
            {
                if ((*p & 0xC0) != 0x80)
                    cps++;
                if (*p >= 'a' && *p <= 'z' && !(p > (const unsigned char *)s && p[-1] == '%'))
                    lower = true; // (printf's %s, %d, %c are filled in before drawing)
            }
            uint8_t enc[256];
            int g = r8ui::encodeText(s, enc, 256);
            // small Latvian letters are upper-cased by the encoder: flag them too
            for (const unsigned char *p = (const unsigned char *)s; *p; p++)
                if (*p >= 0xC4 && *p <= 0xC5)
                {
                    unsigned cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
                    static const unsigned UP[] = {0x100, 0x112, 0x12A, 0x16A, 0x160, 0x17D, 0x10C, 0x122, 0x136, 0x13B, 0x145};
                    for (unsigned u : UP)
                        if (cp == u + 1)
                            lower = true;
                }
            n++;
            if (g != cps || lower)
            {
                printf("%s %3d: \"%s\"%s%s\n", lang ? "EN" : "LV", k, s, g != cps ? " (letters the font lacks)" : "",
                       lower ? " (small letters)" : "");
                bad++;
            }
            // and the grid's encoding: one byte per letter
            char grid[256];
            int gl = r8lang::gridEncode(s, grid, sizeof(grid));
            int q0 = 0, q1 = 0;
            for (const char *p = s; *p; p++)
                q0 += *p == '?';
            for (const char *p = grid; *p; p++)
                q1 += *p == '?';
            if (gl != cps || q0 != q1)
            {
                printf("%s %3d: \"%s\" (grid encoding)\n", lang ? "EN" : "LV", k, s);
                bad++;
            }
        }
    for (int lang = 0; lang < 2; lang++)
    {
        int total = 0;
        for (int k = 0; k < r8lang::COUNT; k++)
        {
            char grid[256];
            total += r8lang::gridEncode(r8lang::T((r8lang::Id)k, lang), grid, sizeof(grid)) + 1;
        }
        printf("%s: %d bytes in the grid (room for %d)\n", lang ? "EN" : "LV", total, r8lang::GRID_STORE);
        if (total > r8lang::GRID_STORE)
            bad++;
    }
    printf("%d strings checked, %d with problems\n", n, bad);
    return bad ? 1 : 0;
}

static int identWav(const char *path)
{
    std::vector<int16_t> pcm;
    r8card::identSound::begin(44100);
    while (!r8card::identSound::done() && pcm.size() < 44100u * 10)
        pcm.push_back(r8card::identSound::next());
    FILE *f = fopen(path, "wb");
    if (!f)
        return 1;
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    const uint32_t bytes = (uint32_t)pcm.size() * 2;
    fwrite("RIFF", 1, 4, f), u32(36 + bytes), fwrite("WAVEfmt ", 1, 8, f), u32(16), u16(1), u16(1), u32(44100),
        u32(88200), u16(2), u16(16), fwrite("data", 1, 4, f), u32(bytes);
    fwrite(pcm.data(), 2, pcm.size(), f);
    fclose(f);
    printf("%s: %zu samples\n", path, pcm.size());
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 2 && !strcmp(argv[1], "--check-strings"))
        return checkStrings();
    if (argc >= 3 && !strcmp(argv[1], "--ident-wav"))
        return identWav(argv[2]);
    if (argc < 2)
    {
        fprintf(stderr, "usage: %s OUTDIR [GAME.ppm] | --check-strings | --ident-wav OUT.wav\n", argv[0]);
        return 2;
    }
    const std::string out = argv[1];
    if (argc >= 3)
        loadGame(argv[2]);

    // the ident: frames through the timeline, and one fading out
    r8card::identBegin();
    const int identFrames[] = {8, 30, 60, 72, 80, 100, 140, 300};
    for (int f : identFrames)
    {
        IdentCtx c = {f, 256};
        char name[64];
        snprintf(name, sizeof(name), "/ident_%03d.ppm", f);
        shot(out + name, identFn, &c);
    }
    {
        IdentCtx c = {440, 90};
        shot(out + "/ident_440_fade.ppm", identFn, &c);
    }

    // the first power-on's video mode probe (both languages on one screen)
    {
        ProbeCtx c = {"640X480 60HZ", 9, false};
        shot(out + "/probe.ppm", probeFn, &c);
        c.saved = true;
        shot(out + "/probe_saved.ppm", probeFn, &c);
    }

    for (int lang = 0; lang < 2; lang++)
    {
        r8lang::current = (uint8_t)lang;
        const std::string L = lang ? "en" : "lv";
        r8card::Menu m;
        r8card::Row rows[8];
        CardCtx c = {&m, true};
        // PAUZE: as it opens, on IELĀDĒT with no save, on the language switch
        r8card::pauseCard(m, rows, "ZUPAS MĀRIS", 0, true, 1);
        shot(out + "/pause_" + L + ".ppm", cardFn, &c);
        r8card::pauseCard(m, rows, "ZUPAS MĀRIS", r8card::PAUSE_LOAD, false, 3);
        shot(out + "/pause_" + L + "_load_dim.ppm", cardFn, &c);
        r8card::pauseCard(m, rows, "ZUPAS MĀRIS", r8card::FOCUS_LANG, true, 1);
        shot(out + "/pause_" + L + "_lang.ppm", cardFn, &c);
        // UZ SĀKUMU asks first
        r8card::pauseCard(m, rows, "ZUPAS MĀRIS", r8card::PAUSE_HOME, true, 1);
        m.question = r8lang::T(r8lang::ASK_HOME);
        m.question2 = r8lang::T(r8lang::ASK_LOSE);
        m.yes = r8lang::T(r8lang::YES);
        m.no = r8lang::T(r8lang::NO);
        m.answer = 1;
        shot(out + "/pause_" + L + "_home_ask.ppm", cardFn, &c);
        // SAGLABĀT: done
        r8card::pauseCard(m, rows, "ZUPAS MĀRIS", r8card::PAUSE_SAVE, true, 1);
        m.toast = r8lang::T(r8lang::TOAST_SAVED);
        shot(out + "/pause_" + L + "_saved.ppm", cardFn, &c);
        // IELĀDĒT: the file is no good
        r8card::pauseCard(m, rows, "ZUPAS MĀRIS", r8card::PAUSE_LOAD, true, 1);
        m.toast = r8lang::T(r8lang::TOAST_LOAD_BAD);
        shot(out + "/pause_" + L + "_damaged.ppm", cardFn, &c);
        // IESTATĪJUMI over the game, and in the browser (black), holding for SERVISS
        r8card::settingsCard(m, rows, r8card::SET_LANGUAGE, true, 1);
        shot(out + "/settings_" + L + ".ppm", cardFn, &c);
        // MŪZIKA SPĒLĒS on its longest value
        r8card::settingsCard(m, rows, r8card::SET_MUSIC, true, 1, 4, 1);
        shot(out + "/settings_" + L + "_music.ppm", cardFn, &c);
        c.overGame = false;
        r8card::settingsCard(m, rows, r8card::SET_CRT, false, 3, 1, 2);
        m.holdProgress = 150;
        shot(out + "/settings_" + L + "_browser_hold.ppm", cardFn, &c);
        // SERVISS (the old full list), on the picture mode row and on an action row
        servissScreen(3);
        shot(out + "/serviss_" + L + ".ppm", gridFn, nullptr);
        servissScreen(0);
        shot(out + "/serviss_" + L + "_action.ppm", gridFn, nullptr);
    }
    return 0;
}
