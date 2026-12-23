#pragma once
#include <stddef.h>
#include <stdint.h>
#include "pico.h"
#ifndef HSTX
#define HSTX 1
#endif
namespace Frens
{
    void *f_malloc(size_t size);
    void *f_tryMalloc(size_t size);
    void f_free(void *p);
    bool isPsramEnabled();
    size_t psramSize(); // R8_PSRAM_MB (default 8)
    unsigned GetAvailableMemory();
}
// riga8ui.cpp's boot chime: the HDMI audio queue, stubbed in covers_host.cpp
#define HSTX_AUDIO_DI_HIGH_WATERMARK 200
extern "C" void hstx_push_audio_sample(const int left, const int right);
extern "C" uint32_t hstx_di_queue_get_level(void);
extern "C" uint32_t pico_hdmi_get_audio_sample_rate(void);
extern "C" bool video_output_get_dvi_mode(void);
