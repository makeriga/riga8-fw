// Host harness for the RĪGA-8 cover browser (pico_shared/riga8covers.cpp, riga8ui.cpp):
// renders the browser's frames to PPM on Linux, against a folder that stands in for the
// SD card. See README.md.
//
//   covers_host CARD_ROOT FOLDER OUTDIR "SCRIPT"
//
// SCRIPT: space-separated "FRAME:ACTION" steps, run in frame order. Actions:
//   sel=N   highlight entry N          right / left   next / previous entry
//   start   open the details page      up / down      scroll it (details page)
//   back    close it                   shot           write OUTDIR/fFRAME.ppm
//   end     stop
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <vector>
#include <algorithm>
#include <sys/stat.h>
#include <unistd.h>
#include "ff.h"
#include "FrensHelpers.h"
#include "settings.h"
#include "RomLister.h"
#include "riga8ui.h"
#include "riga8covers.h"
#include "riga8lang.h"
#undef DIR // ff.h maps FatFs DIR onto FF_DIR; here DIR is the POSIX one

extern std::string g_root, g_cwd;

static void shot(const char *outdir, int frame)
{
    static uint16_t line[320];
    char path[512];
    snprintf(path, sizeof(path), "%s/f%05d.ppm", outdir, frame);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n320 240\n255\n");
    for (int y = 0; y < 240; y++)
    {
        r8ui::menuBackgroundRow(y, frame, 0, 0);
        r8covers::row(y, frame);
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
    printf("shot %s\n", path);
}

int main(int argc, char **argv)
{
    if (argc < 5)
    {
        fprintf(stderr, "usage: %s CARD_ROOT FOLDER OUTDIR SCRIPT\n", argv[0]);
        return 2;
    }
    g_root = argv[1];
    g_cwd = argv[2];
    const char *outdir = argv[3];
    // the listing: folders first, then files, by name (as RomLister sorts)
    static Frens::RomLister list;
    std::vector<std::pair<bool, std::string>> names;
    {
        FF_DIR dir;
        FILINFO fno;
        if (f_opendir(&dir, g_cwd.c_str()) != FR_OK)
        {
            fprintf(stderr, "no folder %s\n", g_cwd.c_str());
            return 1;
        }
        while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0])
        {
            bool isDir = fno.fattrib & AM_DIR;
            const char *ext = strrchr(fno.fname, '.');
            if (isDir || (ext && (!strcasecmp(ext, ".nes") || !strcasecmp(ext, ".fds") || !strcasecmp(ext, ".nsf"))))
                names.push_back({!isDir, fno.fname});
        }
        f_closedir(&dir);
    }
    std::sort(names.begin(), names.end(), [](auto &a, auto &b) {
        if (a.first != b.first)
            return !a.first;
        return strcasecmp(a.second.c_str(), b.second.c_str()) < 0;
    });
    for (auto &n : names)
        list.add(n.second.c_str(), !n.first);
    if (const char *l = getenv("R8_LANG")) // 0 Latvian (the default), 1 English
        r8lang::current = (uint8_t)atoi(l);
    r8ui::menuLayout = r8ui::LAYOUT_COVERS;
    if (!r8covers::begin(list, g_cwd.c_str()))
    {
        fprintf(stderr, "cover view not active\n");
        return 1;
    }
    r8covers::setHints("A", "B");
    // script
    std::vector<std::pair<int, std::string>> steps;
    {
        std::string s = argv[4];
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
    int sel = 0;
    r8covers::select(0);
    const int last = steps.empty() ? 0 : steps.back().first;
    size_t k = 0;
    bool stop = false;
    for (int frame = 0; frame <= last && !stop; frame++)
    {
        for (; k < steps.size() && steps[k].first == frame; k++)
        {
            const std::string &a = steps[k].second;
            if (a.rfind("sel=", 0) == 0)
                sel = atoi(a.c_str() + 4), r8covers::select(sel);
            else if (a == "right" && sel + 1 < (int)list.Count())
                r8covers::select(++sel);
            else if (a == "left" && sel > 0)
                r8covers::select(--sel);
            else if (a == "start")
                r8covers::openDetails();
            else if (a == "up" || a == "down" || a == "back")
                r8covers::detailsInput(a == "up", a == "down", false, a == "back");
            else if (a == "shot")
                shot(outdir, frame);
            else if (a == "end")
                stop = true;
        }
        r8covers::tick(frame);
    }
    r8covers::end();
    return 0;
}
