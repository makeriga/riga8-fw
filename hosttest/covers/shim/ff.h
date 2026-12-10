// POSIX-backed FatFs subset for the cover browser host harness. Paths are absolute
// on the "card": they are looked up under HOST_CARD_ROOT (covers_host.cpp).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <dirent.h>
typedef unsigned int UINT;
typedef uint32_t FSIZE_t;
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD;
typedef enum { FR_OK = 0, FR_DISK_ERR, FR_NO_FILE = 4, FR_NO_PATH = 5, FR_DENIED = 7 } FRESULT;
#define FF_MAX_LFN 255
#define FA_READ 0x01
#define FA_WRITE 0x02
#define FA_CREATE_ALWAYS 0x08
#define AM_RDO 0x01
#define AM_HID 0x02
#define AM_SYS 0x04
#define AM_DIR 0x10
typedef struct { FILE *fp; FSIZE_t size; } FIL;
typedef struct { DIR *d; char path[512]; } FF_DIR;
#define DIR FF_DIR
typedef struct { FSIZE_t fsize; WORD fdate, ftime; BYTE fattrib; char fname[FF_MAX_LFN + 1]; } FILINFO;
FRESULT f_open(FIL *fp, const char *path, BYTE mode);
FRESULT f_close(FIL *fp);
FRESULT f_read(FIL *fp, void *buf, UINT btr, UINT *br);
FRESULT f_write(FIL *fp, const void *buf, UINT btw, UINT *bw);
FRESULT f_lseek(FIL *fp, FSIZE_t ofs);
#define f_size(fp) ((fp)->size)
FRESULT f_stat(const char *path, FILINFO *fno);
FRESULT f_opendir(DIR *dp, const char *path);
FRESULT f_readdir(DIR *dp, FILINFO *fno);
FRESULT f_closedir(DIR *dp);
FRESULT f_getcwd(char *buf, UINT len);
FRESULT f_unlink(const char *path);
FRESULT f_mkdir(const char *path);
#define FR_EXIST 8
