#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#define PICO_RP2350 1
#define PSRAM_CS_PIN 0
#define RIGA8_BRANDING 1
#define R8_ERROR(id) strcpy(ErrorMessage, #id)
using UINT = unsigned;
using FSIZE_t = uint64_t;
struct FIL {};
enum FRESULT { FR_OK, FR_DISK_ERR, FR_NOT_READY, FR_INT_ERR, FR_TIMEOUT, FR_NO_FILE };
constexpr int FA_READ = 1;
enum Fault { Good, Open, Read, Short, Permanent, Missing, Empty, Large, Oom, Remount };
Fault fault;
int opens, closes, mounts, live;
char ErrorMessage[80];
uint32_t crcOfRom;
FRESULT f_open(FIL*, const char *path, int) {
    assert(!strcmp(path,"/game.nes"));
    ++opens;
    if (fault == Missing) return FR_NO_FILE;
    return fault == Open && opens == 1 ? FR_DISK_ERR : FR_OK;
}
FSIZE_t f_size(FIL*) { return fault == Empty ? 0 : fault == Large ? 2097152 : 4096; }
void f_close(FIL*) { ++closes; }
FRESULT f_read(FIL*, void *p, UINT n, UINT *r) {
    memset(p, opens, n);
    *r = (fault == Short && opens == 1) ? n-1 : n;
    return (fault == Permanent || fault == Remount || (fault == Read && opens == 1)) ? FR_DISK_ERR : FR_OK;
}
struct PicoPlusPsram {
    static PicoPlusPsram getInstance() { return {}; }
    void *Malloc(size_t n) { if (fault == Oom) return nullptr; ++live; return malloc(n); }
};
uint32_t compute_crc32_buffer(void *p, UINT, int) { return *(uint8_t*)p; }
namespace Frens {
unsigned GetAvailableMemory() { return 2097152; }
void *f_malloc(size_t n) { return PicoPlusPsram::getInstance().Malloc(n); }
void f_free(void *p) { --live; free(p); }
bool remountSDCard() { assert(!live && closes == opens - (fault == Open)); ++mounts; return fault != Remount; }
#include "loader.inc"
}
int main() {
    for (int i=Good; i<=Remount; ++i) {
        fault = Fault(i);
        opens = closes = mounts = 0;
        ErrorMessage[0] = 0;
        char path[] = "/game.nes";
        uint32_t crc = 0;
        void *p = Frens::flashromtoPsram(path,false,crc,0);
        bool success = fault <= Short;
        assert(!path[0] && bool(p)==success && (!ErrorMessage[0])==success);
        assert(opens == 1 + (fault>=Open && fault<=Permanent));
        assert(mounts == ((fault>=Open && fault<=Permanent) || fault==Remount));
        assert(closes == opens - (fault==Open || fault==Missing));
        if (p) { assert(crc==opens && ((uint8_t*)p)[4095]==opens); Frens::f_free(p); }
        assert(!live);
    }
    puts("ROM loader: 10 scenarios passed");
}
