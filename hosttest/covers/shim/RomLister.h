#pragma once
#include <string.h>
#include "ff.h"
#define ROMLISTER_MAXPATH 80
namespace Frens
{
    class RomLister
    {
    public:
        struct RomEntry
        {
            char Path[ROMLISTER_MAXPATH];
            bool IsDirectory;
        };
        RomEntry *GetEntries() { return entries; }
        size_t Count() { return count; }
        void add(const char *name, bool dir)
        {
            strncpy(entries[count].Path, name, ROMLISTER_MAXPATH - 1);
            entries[count].IsDirectory = dir;
            count++;
        }
        RomEntry entries[512];
        size_t count = 0;
    };
}
