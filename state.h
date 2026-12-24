#pragma once
#include "InfoNES_Types.h"

// 0: the state is on the card. Anything else: it is not, and the state that was there before
// can still be loaded (or, if only the last step failed, the new one).
int Emulator_SaveState(const char* path);

// 0: loaded. LOADSTATE_REFUSED: no whole state of this game there (missing, cut short, another
// layout): nothing was touched, the game can go on. -1: the card failed half-way, so the
// game's memory is part old and part new and it cannot go on.
#ifndef LOADSTATE_REFUSED // these two also in pico_shared/menu.h
#define LOADSTATE_REFUSED (-2)
#endif
#ifndef STATE_SPARE_EXT // the spare copy while a state is replaced: "<path>.new" (state.cpp)
#define STATE_SPARE_EXT ".new"
#endif
int Emulator_LoadState(const char* path);