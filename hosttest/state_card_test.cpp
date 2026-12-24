// Save states against the console's own FatFs on a RAM disk whose power is cut, or whose writes or
// reads fail, at every point in turn (state.cpp). hosttest/state_card_test.sh builds and runs it:
//   state_card_test ROM.nes            the game runs 300 frames, then:
//   1. replacing a state, power cut after every sector written: a whole state must load, the old
//      one or the new one, and the next save must work;
//   2. the same with a card that errors from some write on, with a fresh mount and a second try
//      as main.cpp does it: "saved" must mean the new one;
//   3. a file cut short at any length, and reads that fail: refused must mean not a byte of the
//      game's memory changed;
//   4. a full card: a state that is there is written over in place, a first one is refused.
// Each on FAT16, FAT32 and exFAT.
#define main host_main_unused
#define InfoNES_LoadFrame host_LoadFrame
#include "host_main.cpp"
#undef InfoNES_LoadFrame
#undef main
#include <array>
#include <map>
#include <random>
#include <set>
#include <vector>
#include "ff.h"
#include "diskio.h"

static std::vector<BYTE> disk, formatted; // now, and just after f_mkfs
static std::set<size_t> touched;           // sectors written since f_mkfs
typedef std::map<size_t, std::array<BYTE, 512>> Snap; // those sectors at one moment
static Snap snap()
{
    Snap s;
    for (size_t n : touched)
        memcpy(s[n].data(), &disk[n * 512], 512);
    return s;
}
static void restore(const Snap &s)
{
    for (size_t n : touched)
    {
        auto it = s.find(n);
        memcpy(&disk[n * 512], it != s.end() ? it->second.data() : &formatted[n * 512], 512);
    }
}
static long writesLeft = -1; // sectors still written before the fault; -1: no fault
static long readsLeft = -1;
static long written = 0, readN = 0;

extern "C" DSTATUS disk_initialize(BYTE) { return 0; }
extern "C" DSTATUS disk_status(BYTE) { return 0; }
extern "C" DRESULT disk_read(BYTE, BYTE *buff, LBA_t sector, UINT count)
{
    for (UINT i = 0; i < count; i++, readN++)
    {
        if (readsLeft == 0)
            return RES_ERROR;
        if (readsLeft > 0)
            readsLeft--;
        memcpy(buff + i * 512, &disk[(size_t)(sector + i) * 512], 512);
    }
    return RES_OK;
}
extern "C" DRESULT disk_write(BYTE, const BYTE *buff, LBA_t sector, UINT count)
{
    for (UINT i = 0; i < count; i++)
    {
        if (writesLeft == 0)
            return RES_ERROR;
        if (writesLeft > 0)
            writesLeft--;
        written++;
        touched.insert((size_t)(sector + i));
        memcpy(&disk[(size_t)(sector + i) * 512], buff + i * 512, 512);
    }
    return RES_OK;
}
extern "C" DRESULT disk_ioctl(BYTE, BYTE cmd, void *buff)
{
    if (cmd == GET_SECTOR_COUNT)
        *(LBA_t *)buff = disk.size() / 512;
    else if (cmd == GET_BLOCK_SIZE)
        *(DWORD *)buff = 1;
    return RES_OK;
}

static FATFS fs;
static const char *PATH = "/SAVESTATES/NES/1234ABCD/slot5.sta";
static bool mountNow() { return f_mount(&fs, "", 1) == FR_OK; }

// all the memory a state holds
static std::vector<std::pair<BYTE *, size_t>> live()
{
    std::vector<std::pair<BYTE *, size_t>> v = {{RAM, RAM_SIZE}, {SRAM, SRAM_SIZE}, {PPURAM, PPURAM_SIZE}, {SPRRAM, SPRRAM_SIZE}};
    if (MapperPrgRam)
        v.push_back({MapperPrgRam, MapperPrgRamSize});
    if (MapperChrRam)
        v.push_back({MapperChrRam, MapperChrRamSize});
    return v;
}
static uint32_t liveHash()
{
    uint32_t h = 2166136261u;
    for (auto &p : live())
        for (size_t i = 0; i < p.second; i++)
            h = (h ^ p.first[i]) * 16777619u;
    return h;
}
static void fillLive(int seed)
{
    std::mt19937 rng(seed);
    for (auto &p : live())
        for (size_t i = 0; i < p.second; i++)
            p.first[i] = (BYTE)rng();
}

// as main.cpp's saveStateFile() / loadStateFile()
static int saveAsMain()
{
    if (Emulator_SaveState(PATH) == 0)
        return 0;
    return mountNow() ? Emulator_SaveState(PATH) : -1;
}

static int bad = 0;
static void check(bool ok, const char *what, const char *fsName, long at)
{
    if (ok)
        return;
    if (++bad <= 20)
        fprintf(stderr, "FAIL %s, %s, at %ld\n", fsName, what, at);
}

static void testFs(const char *name, BYTE type, size_t mb)
{
    disk.assign(mb * 1024 * 1024, 0);
    writesLeft = readsLeft = -1;
    static BYTE work[65536];
    MKFS_PARM opt = {type, 0, 0, 0, 0};
    if (f_mkfs("", &opt, work, sizeof work) != FR_OK || !mountNow())
    {
        fprintf(stderr, "%s: cannot make the disk\n", name);
        bad++;
        return;
    }
    formatted = disk;
    touched.clear();
    f_mkdir("/SAVESTATES");
    f_mkdir("/SAVESTATES/NES");
    f_mkdir("/SAVESTATES/NES/1234ABCD");
    // enough names that the folder spans sectors
    for (int i = 0; i < 9; i++)
    {
        char p[64];
        FIL f;
        snprintf(p, sizeof p, "/SAVESTATES/NES/1234ABCD/another long name %d.txt", i);
        f_open(&f, p, FA_WRITE | FA_CREATE_ALWAYS);
        f_close(&f);
    }

    // a first save, cut at every sector: nothing to protect, but it must never load as a state
    const Snap empty = snap();
    fillLive(1);
    const uint32_t A = liveHash();
    written = 0;
    check(Emulator_SaveState(PATH) == 0, "first save", name, 0);
    const long firstWrites = written;
    const Snap withA = snap();
    long loadedOld = 0, loadedNew = 0, refused = 0;
    for (long k = 0; k < firstWrites; k++)
    {
        restore(empty);
        mountNow();
        fillLive(1);
        writesLeft = k;
        Emulator_SaveState(PATH);
        writesLeft = -1;
        mountNow();
        fillLive(9);
        const uint32_t junk = liveHash();
        const int rc = Emulator_LoadState(PATH);
        check((rc == 0 && liveHash() == A) || (rc == LOADSTATE_REFUSED && liveHash() == junk), "first save cut", name, k);
        rc == 0 ? loadedNew++ : refused++;
    }
    printf("%s: first save %ld sectors; cut at each: %ld refused, %ld load\n", name, firstWrites, refused, loadedNew);

    // 1. replace A by B, power cut after k sectors
    restore(withA);
    mountNow();
    fillLive(2);
    const uint32_t B = liveHash();
    written = 0;
    check(Emulator_SaveState(PATH) == 0, "replace", name, 0);
    const long writes = written;
    std::vector<Snap> cuts;
    long lost = 0;
    loadedNew = 0;
    for (long k = 0; k <= writes; k++)
    {
        restore(withA);
        mountNow();
        fillLive(2);
        writesLeft = k;
        Emulator_SaveState(PATH);
        writesLeft = -1;
        cuts.push_back(snap());
        mountNow(); // power on
        fillLive(9);
        const int rc = Emulator_LoadState(PATH);
        const uint32_t h = liveHash();
        check(rc == 0 && (h == A || h == B), "replace cut, then load", name, k);
        (rc == 0 && h == B ? loadedNew : rc == 0 && h == A ? loadedOld : lost)++;
        // and the next save, whole
        fillLive(3);
        const uint32_t C = liveHash();
        check(Emulator_SaveState(PATH) == 0, "save after a cut", name, k);
        fillLive(9);
        check(Emulator_LoadState(PATH) == 0 && liveHash() == C, "load after a cut and a save", name, k);
        check(f_stat("/SAVESTATES/NES/1234ABCD/slot5.sta.new", nullptr) == FR_NO_FILE, "spare removed", name, k);
    }
    printf("%s: replace %ld sectors; cut at each: %ld load the old state, %ld the new, %ld lost\n", name, writes, loadedOld, loadedNew, lost);

    // 1b. a cut, and then the next save cut too
    std::mt19937 rng(5);
    for (int t = 0; t < 600; t++)
    {
        const long k1 = rng() % (writes + 1), k2 = rng() % (writes + 1);
        restore(cuts[k1]);
        mountNow();
        fillLive(3);
        const uint32_t C = liveHash();
        writesLeft = k2;
        Emulator_SaveState(PATH);
        writesLeft = -1;
        mountNow();
        fillLive(9);
        const int rc = Emulator_LoadState(PATH);
        const uint32_t h = liveHash();
        check(rc == 0 && (h == A || h == B || h == C), "two cuts", name, k1 * 1000 + k2);
    }

    // 2. the card errors after k sectors, for good or for one save; what the game says must be true
    long saidSaved = 0, untrue = 0;
    for (int persistent = 0; persistent < 2; persistent++)
        for (long k = 0; k <= writes; k++)
        {
            restore(withA);
            mountNow();
            fillLive(2);
            writesLeft = k;
            int rc = Emulator_SaveState(PATH);
            if (rc != 0)
            {
                if (!persistent)
                    writesLeft = -1;
                rc = mountNow() ? Emulator_SaveState(PATH) : -1;
            }
            writesLeft = -1;
            mountNow();
            fillLive(9);
            const int rl = Emulator_LoadState(PATH);
            const uint32_t h = liveHash();
            check(rl == 0 && (h == A || h == B), "write errors, then load", name, k);
            check(rc != 0 || h == B, "said saved, but is not", name, k);
            untrue += (rc == 0 && h != B) || rl != 0;
            check(persistent || rc == 0, "second try after a fresh mount", name, k);
            saidSaved += rc == 0;
        }
    printf("%s: write errors at each sector (once, and for good): %ld of %ld said saved; %ld lost or untrue\n",
           name, saidSaved, 2 * (writes + 1), untrue);

    // 3. cut short at any length
    restore(withA);
    mountNow();
    FILINFO fno;
    f_stat(PATH, &fno);
    const long size = (long)fno.fsize;
    for (long len = 0; len < size; len += (len < 64 || len > size - 64) ? 1 : 977)
    {
        restore(withA);
        mountNow();
        FIL f;
        f_open(&f, PATH, FA_READ | FA_WRITE);
        f_lseek(&f, len);
        f_truncate(&f);
        f_close(&f);
        fillLive(9);
        const uint32_t junk = liveHash();
        const int rc = Emulator_LoadState(PATH);
        check(rc == LOADSTATE_REFUSED && liveHash() == junk, "cut short: refused, nothing touched", name, len);
    }
    // reads that fail
    restore(withA);
    mountNow();
    readN = 0;
    Emulator_LoadState(PATH);
    const long reads = readN;
    long halfway = 0;
    refused = 0;
    for (long k = 0; k < reads; k++)
    {
        mountNow();
        fillLive(9);
        const uint32_t junk = liveHash();
        readsLeft = k;
        const int rc = Emulator_LoadState(PATH);
        readsLeft = -1;
        check(rc != 0, "read error", name, k);
        check(rc != LOADSTATE_REFUSED || liveHash() == junk, "read error: refused, nothing touched", name, k);
        rc == LOADSTATE_REFUSED ? refused++ : halfway++;
        mountNow(); // main.cpp's second try
        check(Emulator_LoadState(PATH) == 0 && liveHash() == A, "second load", name, k);
    }
    printf("%s: state %ld bytes; read errors at each of %ld sectors: %ld refused, %ld half-way\n",
           name, size, reads, refused, halfway);

    // 4. a full card, with no room at all and with room for a part of the spare: over the old state
    for (long room : {0L, size / 2})
    {
        restore(withA);
        mountNow();
        FIL f;
        if (room)
        {
            f_open(&f, "/room.bin", FA_WRITE | FA_CREATE_ALWAYS);
            UINT bw;
            f_write(&f, work, (UINT)room, &bw);
            f_close(&f);
        }
        f_open(&f, "/fill.bin", FA_WRITE | FA_CREATE_ALWAYS);
        UINT bw = sizeof work;
        while (bw == sizeof work && f_write(&f, work, sizeof work, &bw) == FR_OK)
            ;
        f_close(&f);
        f_unlink("/room.bin");
        fillLive(2);
        // an error while the spare is written is not a full card: the old state is not touched
        writesLeft = 1;
        const int re = Emulator_SaveState(PATH);
        writesLeft = -1;
        mountNow();
        fillLive(9);
        check(re != 0 && Emulator_LoadState(PATH) == 0 && liveHash() == A, "full card, write error", name, room);
        fillLive(2);
        const int rc = saveAsMain();
        fillLive(9);
        const int rl = Emulator_LoadState(PATH);
        check(rc == 0 && rl == 0 && liveHash() == B, "full card", name, room);
        check(f_stat("/SAVESTATES/NES/1234ABCD/slot5.sta.new", nullptr) == FR_NO_FILE, "full card: no spare left", name, room);
        // a first save there finds no room: said so, and nothing left behind
        const char *other = "/SAVESTATES/NES/1234ABCD/slot1.sta";
        check(Emulator_SaveState(other) != 0 && f_stat(other, nullptr) == FR_NO_FILE, "full card, first save", name, room);
    }
}

int InfoNES_LoadFrame()
{
    const int rc = host_LoadFrame();
    if (g_frame < 300)
        return rc;
    testFs("FAT16", FM_FAT | FM_SFD, 16);
    testFs("FAT32", FM_FAT32 | FM_SFD, 40);
    testFs("exFAT", FM_EXFAT | FM_SFD, 16);
    printf("mapper %d: %s (%d problems)\n", MapperNo, bad ? "FAILED" : "ok", bad);
    exit(bad ? 1 : 0);
}

int main(int argc, char **argv)
{
    if (argc < 2)
        return 2;
    char frames[] = "100000", every[] = "0", out[] = "/tmp";
    char *av[] = {argv[0], argv[1], frames, every, out, nullptr};
    return host_main_unused(5, av);
}
