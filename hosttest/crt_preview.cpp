// CRT preview: the console's picture as the HDMI output draws it, from a
// 256x240 NES screenshot, for each scanline look and each video mode.
//
// pico_shared/drivers/pico_hdmi/hstx.c is compiled as it is (crt_preview.sh,
// with the shims in crt_shim/), and its scanline_callbackfunc fills each line
// the way video_output.c calls it: two line buffers filled in turn, the
// 640x480 picture centred in 720x480 and 720x576, the lines above and below it
// black. Not part of the firmware build.
//
//   crt_preview <in.ppm (256x240 P6)> <outdir> <name>
//
// writes, as P6 PPM (crt_preview.sh converts them to PNG):
//   <name>_{lcd,crt}_{640x480,720x480,720x576}.ppm   the HDMI frames
//   <name>_*_tv.ppm               640x480 and 720x576 scaled to a 1440x1080 4:3 area of a
//                                 1080p panel (bilinear, as a TV's scaler roughly does)
//   <name>_*_zoom.ppm             a 160x120 corner of the frame, 4x
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
#include "hstx.h"
void scanline_callbackfunc(uint32_t v_scanline, uint32_t active_line, uint32_t *buff);

// What hstx.c links against besides the callback (never called by the preview)
volatile uint32_t video_frame_count = 0;
video_mode_t video_mode;
uint32_t hstx_di_queue_get_level(void) { return 0; }
bool hstx_di_queue_push(const hstx_data_island_t *) { return true; }
void hstx_di_queue_init(void) {}
int hstx_packet_set_audio_samples_cs(hstx_packet_t *, const audio_sample_t *, int, int frame_counter)
{
    return frame_counter;
}
void hstx_encode_data_island(hstx_data_island_t *, const hstx_packet_t *, bool, bool) {}
void video_output_set_dvi_mode(bool) {}
void video_output_set_vsync_callback(video_output_vsync_cb_t) {}
void video_output_init(uint16_t, uint16_t) {}
void video_output_set_scanline_callback(video_output_scanline_cb_t) {}
void video_output_core1_run(void) {}
void video_output_stop(void) {}
void pico_hdmi_set_audio_sample_rate(uint32_t) {}
uint32_t pico_hdmi_get_audio_sample_rate(void) { return 44100; }
}

// The mode table of video_output.c
static const video_mode_t kModes[3] = {
    {16, 96, 48, 640, 10, 2, 33, 480, 25200000u, 1, false, "640x480 60Hz"},
    {16, 62, 60, 720, 9, 6, 30, 480, 27000000u, 2, true, "720x480 60Hz"},
    {12, 64, 68, 720, 5, 5, 39, 576, 27000000u, 17, true, "720x576 50Hz"},
};

struct Image
{
    int w = 0, h = 0;
    std::vector<uint8_t> rgb;
    Image(int w_, int h_) : w(w_), h(h_), rgb((size_t)w_ * h_ * 3, 0) {}
    uint8_t *at(int x, int y) { return &rgb[((size_t)y * w + x) * 3]; }
};

static bool readPPM(const char *path, Image &img)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    int w, h, maxv;
    if (fscanf(f, "P6 %d %d %d", &w, &h, &maxv) != 3 || maxv != 255 || fgetc(f) == EOF)
    {
        fclose(f);
        return false;
    }
    img = Image(w, h);
    bool ok = fread(img.rgb.data(), 1, img.rgb.size(), f) == img.rgb.size();
    fclose(f);
    return ok;
}

static void writePPM(const std::string &path, const Image &img)
{
    FILE *f = fopen(path.c_str(), "wb");
    if (!f)
    {
        perror(path.c_str());
        exit(1);
    }
    fprintf(f, "P6\n%d %d\n255\n", img.w, img.h);
    fwrite(img.rgb.data(), 1, img.rgb.size(), f);
    fclose(f);
    printf("%s\n", path.c_str());
}

static inline uint8_t c5to8(uint32_t c) { return (uint8_t)((c << 3) | (c >> 2)); }

// The NES frame into the 320x240 RGB555 framebuffer, at column 32 as the
// emulator draws it (main.cpp); the 32 columns either side stay black.
static void loadFramebuffer(const Image &nes)
{
    uint8_t *fb = hstx_getframebuffer();
    memset(fb, 0, 320 * 240 * 2);
    for (int y = 0; y < 240 && y < nes.h; y++)
    {
        uint16_t *row = (uint16_t *)(fb + y * 640);
        for (int x = 0; x < 256 && x < nes.w; x++)
        {
            const uint8_t *p = &nes.rgb[((size_t)y * nes.w + x) * 3];
            row[32 + x] = (uint16_t)(((p[0] >> 3) << 10) | ((p[1] >> 3) << 5) | (p[2] >> 3));
        }
    }
}

// One frame as video_output.c sends it: two line buffers filled in turn (one
// per active line, the black ones too), the callback for the 480 picture lines.
static Image renderFrame(int mode)
{
    video_mode = kModes[mode];
    const int W = MODE_H_ACTIVE_PIXELS, H = MODE_V_ACTIVE_LINES;
    Image img(W, H);
    static uint16_t line_buffer[2][MODE_H_ACTIVE_PIXELS_MAX] __attribute__((aligned(4)));
    memset(line_buffer, 0, sizeof(line_buffer));
    int fill = 0;
    for (int a = 0; a < H; a++)
    {
        uint16_t *buf = line_buffer[fill];
        fill ^= 1;
        uint32_t *dst32 = (uint32_t *)buf + MODE_H_CONTENT_OFFSET / 2;
        uint32_t content = (uint32_t)(a - MODE_V_CONTENT_OFFSET);
        if (content < MODE_V_CONTENT_LINES)
            scanline_callbackfunc((uint32_t)a, content, dst32);
        else
            memset(dst32, 0, MODE_H_CONTENT_PIXELS * 2);
        for (int x = 0; x < W; x++)
        {
            uint16_t p = buf[x];
            uint8_t *o = img.at(x, a);
            o[0] = c5to8((p >> 10) & 31);
            o[1] = c5to8((p >> 5) & 31);
            o[2] = c5to8(p & 31);
        }
    }
    return img;
}

// Bilinear scale to w x h (pixel centres aligned)
static Image scale(const Image &src, int w, int h)
{
    Image img(w, h);
    for (int y = 0; y < h; y++)
    {
        double sy = (y + 0.5) * src.h / h - 0.5;
        int y0 = sy < 0 ? 0 : (int)sy;
        int y1 = y0 + 1 < src.h ? y0 + 1 : src.h - 1;
        double fy = sy - y0;
        if (fy < 0)
            fy = 0;
        for (int x = 0; x < w; x++)
        {
            double sx = (x + 0.5) * src.w / w - 0.5;
            int x0 = sx < 0 ? 0 : (int)sx;
            int x1 = x0 + 1 < src.w ? x0 + 1 : src.w - 1;
            double fx = sx - x0;
            if (fx < 0)
                fx = 0;
            const uint8_t *a = &src.rgb[((size_t)y0 * src.w + x0) * 3], *b = &src.rgb[((size_t)y0 * src.w + x1) * 3];
            const uint8_t *c = &src.rgb[((size_t)y1 * src.w + x0) * 3], *d = &src.rgb[((size_t)y1 * src.w + x1) * 3];
            uint8_t *o = img.at(x, y);
            for (int k = 0; k < 3; k++)
            {
                double v = (a[k] * (1 - fx) + b[k] * fx) * (1 - fy) + (c[k] * (1 - fx) + d[k] * fx) * fy;
                o[k] = (uint8_t)(v + 0.5);
            }
        }
    }
    return img;
}

// A w x h piece at (x0, y0), n times larger
static Image zoom(const Image &src, int x0, int y0, int w, int h, int n)
{
    Image img(w * n, h * n);
    for (int y = 0; y < h * n; y++)
        for (int x = 0; x < w * n; x++)
            memcpy(img.at(x, y), &src.rgb[((size_t)(y0 + y / n) * src.w + (x0 + x / n)) * 3], 3);
    return img;
}

// The CRT look written out pixel by pixel from its description (hstx_crt.h),
// to check the word-at-a-time code against: 0 when every line of the 640x480
// frame matches, in 8:7 (aspect87) or 1:1.
static uint16_t refAvg(uint16_t a, uint16_t b) { return (uint16_t)((a & b) + (((a ^ b) & 0x7BDE) >> 1)); }
static uint16_t refGlow(uint16_t p, uint16_t n) { return refAvg(p, refAvg(p, n)); }
static uint16_t refDim(uint16_t x)
{
    uint16_t out = 0;
    for (int sh = 0; sh <= 10; sh += 5)
    {
        int c = (x >> sh) & 31;
        int d = c / 2 + (c >= 16 ? (c - 16) / 2 : 0);
        out |= (uint16_t)(d << sh);
    }
    return out;
}
static int checkCrt(bool aspect87)
{
    hstx_setScanLines(1);
    hstx_setAspectRatio87(aspect87 ? 1 : 0);
    hstx_setScanLineType(HSTX_SCANLINE_CRT);
    video_mode = kModes[0];
    static uint16_t line_buffer[2][640] __attribute__((aligned(4)));
    const uint8_t *fb = hstx_getframebuffer();
    std::vector<uint16_t> first(640);
    int bad = 0;
    for (int line = 0; line < 480; line++)
    {
        uint16_t *buf = line_buffer[line & 1];
        scanline_callbackfunc((uint32_t)line, (uint32_t)line, (uint32_t *)buf);
        const uint16_t *row = (const uint16_t *)(fb + (line >> 1) * 640);
        if (!(line & 1))
        {
            // output pixel -> source column: 8:7 runs 2,2,3,2,2,3,2 from column 34
            // between 32-pixel black borders; 1:1 each column twice
            std::vector<int> src(640, -1);
            if (aspect87)
            {
                static const int runs[7] = {2, 2, 3, 2, 2, 3, 2};
                int o = 32;
                for (int g = 0; g < 36; g++)
                    for (int k = 0; k < 7; k++)
                        for (int r = 0; r < runs[k]; r++)
                            src[o++] = 34 + g * 7 + k;
            }
            else
            {
                for (int o = 0; o < 640; o++)
                    src[o] = o / 2;
            }
            for (int o = 0; o < 640; o++)
            {
                if (src[o] < 0)
                {
                    first[o] = 0;
                    continue;
                }
                const int c = src[o];
                const bool isFirst = o == 0 || src[o - 1] != c;
                const bool isLast = o == 639 || src[o + 1] != c;
                const int left = (aspect87 || c > 0) ? c - 1 : c;
                const int right = (aspect87 || c < 319) ? c + 1 : c;
                first[o] = isFirst ? refGlow(row[c], row[left]) : isLast ? refGlow(row[c], row[right]) : row[c];
            }
        }
        for (int o = 0; o < 640; o++)
        {
            const uint16_t want = (line & 1) ? refDim(first[o]) : first[o];
            if (buf[o] != want && bad++ < 5)
                fprintf(stderr, "CRT %s line %d pixel %d: %04x, expected %04x\n", aspect87 ? "8:7" : "1:1", line,
                        o, buf[o], want);
        }
    }
    return bad;
}

int main(int argc, char **argv)
{
    if (argc != 4)
    {
        fprintf(stderr, "usage: %s <in.ppm 256x240> <outdir> <name>\n", argv[0]);
        return 2;
    }
    Image nes(0, 0);
    if (!readPPM(argv[1], nes))
    {
        fprintf(stderr, "cannot read %s (binary PPM, 256x240)\n", argv[1]);
        return 1;
    }
    loadFramebuffer(nes);
    if (checkCrt(true) + checkCrt(false))
    {
        fprintf(stderr, "the CRT look differs from its description\n");
        return 1;
    }
    const std::string base = std::string(argv[2]) + "/" + argv[3];
    static const char *modeNames[3] = {"640x480", "720x480", "720x576"};

    // RĪGA-8's screen mode: 8:7 with scanlines
    hstx_setScanLines(1);
    hstx_setAspectRatio87(1);
    struct Look
    {
        const char *name;
        int type;
    } looks[] = {{"lcd", HSTX_SCANLINE_LCD}, {"crt", HSTX_SCANLINE_CRT}};
    for (const Look &look : looks)
    {
        hstx_setScanLineType(look.type);
        for (int m = 0; m < 3; m++)
        {
            Image f = renderFrame(m);
            const std::string n = base + "_" + look.name + "_" + modeNames[m];
            writePPM(n + ".ppm", f);
            if (m != 1)
                writePPM(n + "_tv.ppm", scale(f, 1440, 1080));
            if (m == 0)
                writePPM(n + "_zoom.ppm", zoom(f, 32, 0, 160, 120, 4));
            if (m == 2 && look.type == HSTX_SCANLINE_CRT)
                writePPM(n + "_zoom.ppm", zoom(f, 40, 48, 160, 120, 4));
        }
    }
    return 0;
}
