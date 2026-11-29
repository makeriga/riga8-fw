#pragma once
#include <stdint.h>
#include "ff.h"
uint32_t update_crc32(uint32_t crc, const uint8_t *data, UINT length);
