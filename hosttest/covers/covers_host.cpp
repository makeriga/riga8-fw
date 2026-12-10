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

HostSettings settings = {{0}};
static std::string g_root;
static std::string g_cwd = "/";

static std::string hostPath(const char *path)
{
    std::string p = path;
    if (p.empty() || p[0] != '/')
        p = (g_cwd == "/" ? "/" : g_cwd + "/") + (p == "." ? "" : p);
    // FAT is case-insensitive: resolve each component case-insensitively
    std::string out = g_root;
    size_t i = 1;
    while (i <= p.size())
    {
        size_t j = p.find('/', i);
        if (j == std::string::npos)
            j = p.size();
        std::string comp = p.substr(i, j - i);
        i = j + 1;
        if (comp.empty())
            continue;
        std::string match = comp;
        if (DIR *d = opendir(out.c_str()))
        {
            while (dirent *e = readdir(d))
                if (strcasecmp(e->d_name, comp.c_str()) == 0)
                {
                    match = e->d_name;
                    break;
                }
            closedir(d);
        }
        out += "/" + match;
    }
    return out;
}

FRESULT f_open(FIL *fp, const char *path, BYTE mode)
{
    std::string h = hostPath(path);
    fp->fp = fopen(h.c_str(), (mode & FA_WRITE) ? "wb" : "rb");
    if (!fp->fp)
        return FR_NO_FILE;
    fseek(fp->fp, 0, SEEK_END);
    fp->size = (FSIZE_t)ftell(fp->fp);
    fseek(fp->fp, 0, SEEK_SET);
    return FR_OK;
}
FRESULT f_close(FIL *fp)
{
    if (fp->fp)
        fclose(fp->fp);
    fp->fp = nullptr;
    return FR_OK;
}
FRESULT f_read(FIL *fp, void *buf, UINT btr, UINT *br)
{
    *br = (UINT)fread(buf, 1, btr, fp->fp);
    return FR_OK;
}
FRESULT f_write(FIL *fp, const void *buf, UINT btw, UINT *bw)
{
    *bw = (UINT)fwrite(buf, 1, btw, fp->fp);
    return FR_OK;
}
FRESULT f_lseek(FIL *fp, FSIZE_t ofs)
{
    return fseek(fp->fp, ofs, SEEK_SET) == 0 ? FR_OK : FR_DISK_ERR;
}
static void fill(FILINFO *fno, const std::string &h, const char *name)
{
    struct stat st;
    stat(h.c_str(), &st);
    fno->fsize = (FSIZE_t)st.st_size;
    fno->fdate = (WORD)(st.st_mtime >> 16);
    fno->ftime = (WORD)st.st_mtime;
    fno->fattrib = S_ISDIR(st.st_mode) ? AM_DIR : 0;
    snprintf(fno->fname, sizeof(fno->fname), "%s", name);
}
FRESULT f_stat(const char *path, FILINFO *fno)
{
    std::string h = hostPath(path);
    struct stat st;
    if (stat(h.c_str(), &st) != 0)
        return FR_NO_FILE;
    const char *slash = strrchr(path, '/');
    fill(fno, h, slash ? slash + 1 : path);
    return FR_OK;
}
FRESULT f_opendir(FF_DIR *dp, const char *path)
{
    std::string h = hostPath(path);
    dp->d = opendir(h.c_str());
    snprintf(dp->path, sizeof(dp->path), "%s", h.c_str());
    return dp->d ? FR_OK : FR_NO_PATH;
}
FRESULT f_readdir(FF_DIR *dp, FILINFO *fno)
{
    while (dirent *e = readdir(dp->d))
    {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        fill(fno, std::string(dp->path) + "/" + e->d_name, e->d_name);
        return FR_OK;
    }
    fno->fname[0] = 0;
    return FR_OK;
}
FRESULT f_closedir(FF_DIR *dp)
{
    if (dp->d)
        closedir(dp->d);
    return FR_OK;
}
FRESULT f_getcwd(char *buf, UINT len)
{
    snprintf(buf, len, "%s", g_cwd.c_str());
    return FR_OK;
}

namespace Frens
{
    void *f_malloc(size_t size) { return malloc(size); }
    void f_free(void *p) { free(p); }
    bool isPsramEnabled() { return true; }
    unsigned GetAvailableMemory() { return 8u << 20; }
}

uint32_t update_crc32(uint32_t crc, const uint8_t *data, UINT length)
{
    static uint32_t table[256];
    if (!table[1])
        for (uint32_t i = 0; i < 256; i++)
        {
            uint32_t c = i;
            for (int k = 0; k < 8; k++)
                c = c & 1 ? (c >> 1) ^ 0xEDB88320u : c >> 1;
            table[i] = c;
        }
    crc = ~crc;
    for (UINT i = 0; i < length; i++)
        crc = (crc >> 8) ^ table[(crc ^ data[i]) & 0xFF];
    return ~crc;
}

// riga8ui's boot chime talks to the HDMI audio queue
extern "C" void hstx_push_audio_sample(const int, const int) {}
extern "C" uint32_t hstx_di_queue_get_level(void) { return 0; }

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
extern "C" uint32_t pico_hdmi_get_audio_sample_rate(void) { return 44100; }
extern "C" bool video_output_get_dvi_mode(void) { return false; }
