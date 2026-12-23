// Host harness for the RĪGA-8 home screen (pico_shared/riga8home.cpp, with riga8ui / riga8cards /
// riga8lang): drives it with a script of pad presses against a folder that stands in for the SD
// card, and writes frames as PPM. See README.md.
//
//   home_host CARD_ROOT OUTDIR "SCRIPT" [--first-boot] [--pads N] [--slices N]
//
// SCRIPT: space-separated "FRAME:ACTION" steps. Actions:
//   up down left right a b select start   one press (pushed for a frame, then released)
//   holdb                                  B held for 70 frames (home)
//   pads=N                                 the pads plugged in (bit 0, bit 1)
//   shot                                   write OUTDIR/fFRAME.ppm
//   end                                    stop
// A game started (A / SĀKT) is "played": it goes to the recently played list, the home is
// ended and begun again, as when the console comes back from a game. A TV channel (/tv) is
// played the same way but not listed. Idle is as in menu.cpp: after 3 minutes without a
// press a TV channel starts in watch mode ("tv watch"), or with no channels the screensaver
// ("screensaver"); --idle N makes it N frames instead, for short scripts.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <vector>
#include <chrono>
#include "ff.h"
#include "FrensHelpers.h"
#include "settings.h"
#include "recentgames.h"
#include "riga8ui.h"
#include "riga8home.h"
#include "riga8lang.h"

extern std::string g_root, g_cwd;
#include "riga8reader.h"

// R8_SIM=new|old with R8_LWMEM_KB=2048: a game started is played as on the console, memory-wise:
// the home ends, the ROM is loaded under the firmware's rule (old: 512 KB margin and the ROM kept
// until the next load; new: 128 KB for a cartridge and the ROM freed when the game ends), the
// emulator's buffers and the PAUZE picture are taken and given back, and the home begins again
// (new: a restart when it cannot). R8_BOOT_KB: what the console holds for good before the home
// (FatFs, sound, ...); R8_MENU_KB: menu() buffers held around the home (the list, the path).
static int s_sim = 0;
static void *s_rom = nullptr, *s_menuBufs = nullptr;
static int s_simGames = 0, s_simReboots = 0, s_simNoStart = 0, s_simStops = 0, s_simBooks = 0, s_simNoBook = 0;
static unsigned s_minFree = ~0u;
static void menuIn()
{
    const char *kb = getenv("R8_MENU_KB");
    s_menuBufs = Frens::f_malloc((size_t)(kb ? atoi(kb) : 40) * 1024);
}
static void menuOut()
{
    Frens::f_free(s_menuBufs);
    s_menuBufs = nullptr;
}
static void noteFree()
{
    unsigned f = Frens::GetAvailableMemory();
    if (f < s_minFree)
        s_minFree = f;
}
static void simStop(const char *what)
{
    printf("SIM STOP: %s (the console would stop here)\n", what);
    s_simStops++;
    printf("sim: %d games, %d did not start, %d restarts, %d books (%d did not open), %d stops, least free %u\n",
           s_simGames, s_simNoStart, s_simReboots, s_simBooks, s_simNoBook, s_simStops, s_minFree);
    exit(4);
}
static void simHomeAgain(int pads)
{
    menuIn();
    if (r8home::begin(pads, false))
        return;
    if (s_sim == 2)
        simStop("the home cannot get its memory");
    // menu.cpp home(): a clean restart after a game; all of PSRAM comes back
    printf("sim: home has no memory after a game: restart\n");
    s_simReboots++;
    menuOut();
    Frens::f_free(s_rom);
    s_rom = nullptr;
    printf("sim: after the restart %u free\n", Frens::GetAvailableMemory());
    menuIn();
    if (!r8home::begin(pads, false))
        simStop("no home even after a restart");
}
static void simGame(const char *path, int pads, int frame)
{
    r8home::end();
    FILINFO fno;
    if (f_stat(path, &fno) != FR_OK)
    {
        printf("sim: no %s\n", path);
        simHomeAgain(pads);
        return;
    }
    const unsigned size = (unsigned)fno.fsize;
    uint8_t h[16] = {0};
    FIL f;
    UINT got = 0;
    if (f_open(&f, path, FA_READ) == FR_OK)
    {
        f_read(&f, h, 16, &got);
        f_close(&f);
    }
    const int mapper = (h[6] >> 4) | (h[7] & 0xF0);
    Frens::f_free(s_rom); // loadRomInPsRam: the last ROM goes as the next loads
    s_rom = nullptr;
    const unsigned avail = Frens::GetAvailableMemory();
    noteFree();
    const char *result = "played";
    if (s_sim == 2 ? (avail > 512 * 1024 && size > avail - 512 * 1024) : (size + 128 * 1024 > avail))
        result = "DOES NOT START (too big)";
    else if (!(s_rom = Frens::f_tryMalloc(size)))
        result = "DOES NOT START (no block in one piece)";
    menuOut(); // menu() frees its buffers after startRom
    if (s_rom)
    {
        void *ram = Frens::f_malloc(0x800), *sram = Frens::f_malloc(0x2000), *ppu = Frens::f_malloc(0x4000), *spr = Frens::f_malloc(256);
        void *w = nullptr, *e1 = nullptr, *e2 = nullptr;
        if (mapper == 5)
            w = Frens::f_malloc(0x8000), e1 = Frens::f_malloc(0x400), e2 = Frens::f_malloc(0x400);
        noteFree();
        // PAUZE once: the picture of the game under the card
        void *pic = s_sim == 2 ? Frens::f_malloc(320 * 240 * 2) : Frens::f_tryMalloc(320 * 240 * 2);
        noteFree();
        Frens::f_free(pic);
        for (void *q : {ram, sram, ppu, spr, w, e1, e2})
            Frens::f_free(q);
        if (s_sim == 1)
        {
            Frens::f_free(s_rom); // main.cpp: the ROM goes when the game ends
            s_rom = nullptr;
        }
        s_simGames++;
    }
    else
        s_simNoStart++;
    printf("frame %d: sim %s %u B mapper %d: %u free at load: %s\n", frame, path, size, mapper, avail, result);
    simHomeAgain(pads);
    noteFree();
}

// The recently played list, as recentgames.cpp keeps it (/recent_NES.txt)
namespace Frens
{
    namespace Recent
    {
        List *load()
        {
            List *l = (List *)calloc(1, sizeof(List));
            FIL f;
            if (f_open(&f, "/recent_NES.txt", FA_READ) != FR_OK)
                return l;
            std::string all(f.size, 0);
            UINT got;
            f_read(&f, &all[0], f.size, &got);
            f_close(&f);
            size_t i = 0;
            while (i < all.size() && l->count < RECENTGAMES_MAX)
            {
                size_t j = all.find('\n', i);
                if (j == std::string::npos)
                    j = all.size();
                std::string line = all.substr(i, j - i);
                i = j + 1;
                if (line.empty() || line[0] == '#')
                    continue;
                size_t a = line.find('|'), b = line.find('|', a + 1), c = line.find('|', b + 1);
                if (c == std::string::npos)
                    continue;
                Entry &e = l->items[l->count++];
                snprintf(e.emu, sizeof(e.emu), "%s", line.substr(0, a).c_str());
                e.crc = (uint32_t)strtoul(line.substr(a + 1, b - a - 1).c_str(), nullptr, 16);
                e.size = (uint32_t)strtoul(line.substr(b + 1, c - b - 1).c_str(), nullptr, 16);
                snprintf(e.path, sizeof(e.path), "%s", line.substr(c + 1).c_str());
            }
            return l;
        }
        void free(List *l) { ::free(l); }
    }
}

static void addRecent(const char *path)
{
    std::vector<std::string> lines;
    FIL f;
    if (f_open(&f, "/recent_NES.txt", FA_READ) == FR_OK)
    {
        std::string all(f.size, 0);
        UINT got;
        f_read(&f, &all[0], f.size, &got);
        f_close(&f);
        size_t i = 0;
        while (i < all.size())
        {
            size_t j = all.find('\n', i);
            if (j == std::string::npos)
                j = all.size();
            std::string line = all.substr(i, j - i);
            i = j + 1;
            if (!line.empty() && line[0] != '#' && line.find(path) == std::string::npos)
                lines.push_back(line);
        }
    }
    std::string out = "#PICORECENT1\nNES|0|0|" + std::string(path) + "\n";
    for (auto &l : lines)
        out += l + "\n";
    f_open(&f, "/recent_NES.txt", FA_WRITE | FA_CREATE_ALWAYS);
    UINT bw;
    f_write(&f, out.data(), (UINT)out.size(), &bw);
    f_close(&f);
}

namespace Frens { size_t hostMemNow(); }
// the lights' palette as menu.cpp hands it to riga8lights.cpp: "brand" or the three colours
static const char *ledsText(const uint8_t *p)
{
    static char s[2][32];
    static int k = 0;
    k ^= 1;
    if (!p)
        return "brand";
    snprintf(s[k], sizeof(s[k]), "#%02X%02X%02X #%02X%02X%02X #%02X%02X%02X", p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8]);
    return s[k];
}

static void shot(const char *outdir, int frame)
{
    static uint16_t line[320];
    char path[512];
    snprintf(path, sizeof(path), "%s/f%05d.ppm", outdir, frame);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n320 240\n255\n");
    for (int y = 0; y < 240; y++)
    {
        r8home::row(y);
        r8ui::outputRow(line, 256, 0);
        for (int x = 0; x < 320; x++)
        {
            uint16_t v = line[x];
            int r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31;
            unsigned char rgb[3] = {(unsigned char)(r << 3 | r >> 2), (unsigned char)(g << 3 | g >> 2), (unsigned char)(b << 3 | b >> 2)};
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
    // the cost of drawing a frame here (the console is some 20-40x slower per row)
    auto t0 = std::chrono::steady_clock::now();
    for (int rep = 0; rep < 20; rep++)
        for (int y = 0; y < 240; y++)
            r8home::row(y);
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count() / 20;
    printf("shot %s  [%s]  leds %s  draw %ld us  mem %zu\n", path, r8home::debugState(), ledsText(r8home::focusLedPalette()), (long)us,
           Frens::hostMemNow());
}

int main(int argc, char **argv)
{
    if (argc < 4)
    {
        fprintf(stderr, "usage: %s CARD_ROOT OUTDIR SCRIPT [--first-boot] [--pads N] [--slices N]\n", argv[0]);
        return 2;
    }
    g_root = argv[1];
    const char *outdir = argv[2];
    bool firstBoot = false;
    int pads = 1, slices = 3;
    int idleScale = 0; // --idle N: the idle checks see N frames as 3 minutes
    for (int i = 4; i < argc; i++)
    {
        if (!strcmp(argv[i], "--first-boot"))
            firstBoot = true;
        else if (!strcmp(argv[i], "--pads") && i + 1 < argc)
            pads = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--slices") && i + 1 < argc)
            slices = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--idle") && i + 1 < argc)
            idleScale = atoi(argv[++i]);
    }
    if (const char *l = getenv("R8_LANG"))
        r8lang::current = (uint8_t)atoi(l);
    if (const char *sim = getenv("R8_SIM"))
    {
        s_sim = !strcmp(sim, "old") ? 2 : 1;
        if (const char *kb = getenv("R8_BOOT_KB"))
            Frens::f_malloc((size_t)atoi(kb) * 1024); // held for good
        menuIn();
    }
    if (!r8home::begin(pads, firstBoot))
    {
        fprintf(stderr, "no home (no games found)\n");
        return 1;
    }
    std::vector<std::pair<int, std::string>> steps;
    {
        std::string s = argv[3];
        size_t i = 0;
        while (i < s.size())
        {
            size_t j = s.find(' ', i);
            if (j == std::string::npos)
                j = s.size();
            std::string tok = s.substr(i, j - i);
            i = j + 1;
            size_t c = tok.find(':');
            if (c != std::string::npos)
                steps.push_back({atoi(tok.c_str()), tok.substr(c + 1)});
        }
    }
    const int last = steps.empty() ? 0 : steps.back().first;
    size_t k = 0;
    int holdB = 0;
    int lastInput = 0, lastLed = -2;
    for (int frame = 0; frame <= last; frame++)
    {
        uint32_t pushed = 0, held = 0;
        bool doShot = false, stop = false;
        for (; k < steps.size() && steps[k].first == frame; k++)
        {
            const std::string &a = steps[k].second;
            using namespace r8home;
            if (a == "up") pushed |= BTN_UP;
            else if (a == "down") pushed |= BTN_DOWN;
            else if (a == "left") pushed |= BTN_LEFT;
            else if (a == "right") pushed |= BTN_RIGHT;
            else if (a == "a") pushed |= BTN_A;
            else if (a == "b") pushed |= BTN_B;
            else if (a == "select") pushed |= BTN_SELECT;
            else if (a == "start") pushed |= BTN_START;
            else if (a == "holdb") holdB = 70, pushed |= BTN_B;
            else if (a.rfind("pads=", 0) == 0) pads = atoi(a.c_str() + 5);
            else if (a == "shot") doShot = true;
            else if (a == "end") stop = true;
            else if (a.rfind("play=", 0) == 0) simGame(a.c_str() + 5, pads, frame);
            else if (a.rfind("book=", 0) == 0)
            {
                s_simBooks++;
                if (!r8read::open(a.c_str() + 5, a.c_str() + 5, false))
                {
                    if (s_sim == 2)
                        simStop("the reader cannot get its memory");
                    printf("frame %d: book %s DOES NOT OPEN\n", frame, a.c_str() + 5), s_simNoBook++;
                }
                else
                {
                    for (int n = 0; n < 400 && r8read::work(); n++)
                    {
                    }
                    noteFree();
                    printf("frame %d: book %s open, %u free\n", frame, a.c_str() + 5, Frens::GetAvailableMemory());
                }
            }
            else if (a == "closebook") r8read::close();
            else if (a == "titri")
            {
                // TITRI / the screensaver from the home: the backers' names, 300 x 40 bytes
                // (menu.cpp). Old: kept for good where they landed; new: given back at the end.
                static void *backers = nullptr;
                if (!backers)
                    backers = Frens::f_malloc(300 * 40);
                if (s_sim != 2)
                    Frens::f_free(backers), backers = nullptr;
                printf("frame %d: titri, %u free\n", frame, Frens::GetAvailableMemory());
            }
        }
        if (holdB > 0)
            held |= r8home::BTN_B, holdB--;
        held |= pushed;
        if (held)
            lastInput = frame;
        r8home::tick(frame, pads);
        if (getenv("R8_STILLCHECK"))
        {
            // the firmware skips drawing when frameStill(): check the frame really is the same
            static std::vector<uint16_t> prev, cur;
            static int stills = 0, frames = 0, wrong = 0;
            const bool st = r8home::frameStill();
            cur.assign(320 * 240, 0);
            for (int y = 0; y < 240; y++)
            {
                r8home::row(y);
                r8ui::outputRow(&cur[y * 320], 256, 0);
            }
            frames++;
            if (st)
            {
                stills++;
                if (cur != prev)
                    printf("frame %d: STILL BUT CHANGED (%d)\n", frame, ++wrong);
            }
            prev = cur;
            if (frame == last)
                printf("stillcheck: %d of %d frames still, %d wrong\n", stills, frames, wrong);
        }
        switch (r8home::input(pushed, held))
        {
        case r8home::ACT_PLAY:
            printf("frame %d: play %s  leds %s\n", frame, r8home::actionPath(), ledsText(r8home::ledPaletteOf(r8home::actionPath())));
            if (!r8home::isTvPath(r8home::actionPath()))
                addRecent(r8home::actionPath());
            if (s_sim)
                simGame(r8home::actionPath(), pads, frame);
            else
            {
                r8home::end();
                r8home::begin(pads, false); // back from the game
            }
            break;
        case r8home::ACT_LANGUAGE:
            printf("frame %d: language %s\n", frame, r8lang::current ? "EN" : "LV");
            break;
        case r8home::ACT_SETTINGS:
            printf("frame %d: settings\n", frame);
            break;
        case r8home::ACT_BROWSE:
            printf("frame %d: browse\n", frame);
            break;
        case r8home::ACT_MUSIC:
            printf("frame %d: music %s\n", frame, r8home::actionPath());
            r8home::setMusicPlaying(r8home::actionPath());
            break;
        default:
            break;
        }
        if (doShot)
            shot(outdir, frame);
        for (int s = 0; s < slices && r8home::work(); s++)
        {
        }
        {
            // idle, as menu.cpp's home loop (no music plays here)
            int idleFor = frame - lastInput;
            if (idleScale > 0)
                idleFor = idleFor * (60 * 180) / idleScale;
            if (r8home::tvIdle(idleFor))
            {
                printf("frame %d: tv watch %s  leds %s\n", frame, r8home::actionPath(), ledsText(r8home::ledPaletteOf(r8home::actionPath())));
                r8home::end();
                r8home::begin(pads, false); // any button: back home
                lastInput = frame;
            }
            else if (r8home::idle(idleFor))
            {
                printf("frame %d: screensaver\n", frame);
                lastInput = frame;
            }
        }
        {
            // the light line while reading (eighths of the book)
            int led = r8home::ledProgress();
            if ((led < 0 ? -1 : led / 64) != (lastLed < 0 ? -1 : lastLed / 64))
                printf("frame %d: leds %d/2048\n", frame, led);
            lastLed = led;
        }
        if (stop)
            break;
    }
    r8home::end();
    if (s_sim)
        printf("sim: %d games, %d did not start, %d restarts, %d books (%d did not open), %d stops, least free %u\n",
               s_simGames, s_simNoStart, s_simReboots, s_simBooks, s_simNoBook, s_simStops, s_minFree);
    return 0;
}
