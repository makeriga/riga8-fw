// Host stand-ins shared by covers_host and home_host: FatFs over POSIX (case-insensitive like
// FAT) under the card root g_root, the few Frens:: helpers, the CRC and the audio stubs.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include "ff.h"
#include "FrensHelpers.h"
#include "settings.h"
#undef DIR // ff.h maps FatFs DIR onto FF_DIR; here DIR is the POSIX one

HostSettings settings = {{0}};
std::string g_root;
std::string g_cwd = "/";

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

#include "lwmem/lwmem.h"
namespace Frens
{
    unsigned GetAvailableMemory();
    // Heap use as on the console, where these go to PSRAM (2 MB on R1 boards):
    // R8_MEM=1 prints the peak at exit.
    static size_t s_now = 0, s_peak = 0;
    static void memReport() { fprintf(stderr, "f_malloc peak: %zu bytes (%.2f MB)\n", s_peak, s_peak / 1048576.0); }
    // R8_LWMEM_KB=N: the console's allocator (lwmem, next fit) over an N KB arena, as PSRAM on
    // the board (2048 on R1). f_malloc then stops the program as the console's panic stops it.
    static bool s_lw = false;
    static void lwInit()
    {
        static bool done = false;
        if (done)
            return;
        done = true;
        if (const char *kb = getenv("R8_LWMEM_KB"))
        {
            static lwmem_region_t regions[] = {{nullptr, 0}, {nullptr, 0}};
            regions[0].size = (size_t)atoi(kb) * 1024;
            regions[0].start_addr = malloc(regions[0].size);
            lwmem_assignmem(regions);
            s_lw = true;
        }
    }
    void *f_tryMalloc(size_t size)
    {
        lwInit();
        if (s_lw)
            return size ? lwmem_malloc(size) : nullptr;
        return f_malloc(size);
    }
    void *f_malloc(size_t size)
    {
        lwInit();
        if (s_lw)
        {
            void *p = size ? lwmem_malloc(size) : nullptr;
            if (size && !p)
            {
                printf("PANIC: f_malloc cannot allocate %zu bytes (%u free in all)\n", size, GetAvailableMemory());
                fflush(stdout);
                exit(3);
            }
            return p;
        }
        static bool hooked = false;
        if (!hooked && getenv("R8_MEM"))
            atexit(memReport), hooked = true;
        size_t *p = (size_t *)malloc(size + sizeof(size_t) * 2);
        if (!p)
            return nullptr;
        p[0] = size;
        s_now += size;
        if (s_now > s_peak)
            s_peak = s_now;
        return p + 2;
    }
    void f_free(void *q)
    {
        if (!q)
            return;
        if (s_lw)
        {
            lwmem_free(q);
            return;
        }
        size_t *p = (size_t *)q - 2;
        s_now -= p[0];
        free(p);
    }
    size_t hostMemNow()
    {
        if (s_lw)
        {
            lwmem_stats_t st;
            lwmem_get_stats(&st);
            return st.mem_size_bytes - st.mem_available_bytes;
        }
        return s_now;
    } // home_host prints it with each shot (leak checks)
    bool isPsramEnabled() { return true; }
    size_t psramSize()
    {
        const char *mb = getenv("R8_PSRAM_MB");
        return (size_t)(mb ? atoi(mb) : 8) * 1024 * 1024;
    }
    unsigned GetAvailableMemory()
    {
        lwInit();
        if (!s_lw)
            return 8u << 20;
        lwmem_stats_t st;
        lwmem_get_stats(&st);
        return (unsigned)st.mem_available_bytes;
    }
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

FRESULT f_unlink(const char *path)
{
    return unlink(hostPath(path).c_str()) == 0 ? FR_OK : FR_NO_FILE;
}
FRESULT f_mkdir(const char *path)
{
    return mkdir(hostPath(path).c_str(), 0755) == 0 ? FR_OK : FR_DENIED;
}
extern "C" uint32_t pico_hdmi_get_audio_sample_rate(void) { return 44100; }
extern "C" bool video_output_get_dvi_mode(void) { return false; }
