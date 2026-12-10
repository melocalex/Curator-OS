/*
 * R36HD Studio Single-Header Libretro App SDK
 * Compiles identically to:
 *   1) macOS native .dylib (for live 60 FPS R36HD Virtual Console on Mac)
 *   2) MIPS32r2 O32 Linux .so (for TreeFrogUI picoarch on physical R36HD)
 *
 * Define R36_APP_NAME, R36_APP_VERSION, optional R36_WIDTH / R36_HEIGHT (default 320x240,
 * cleanly 2x-scaled on the R36HD's 640x480 IPS panel), then implement:
 *   static void app_init(void);
 *   static void app_frame(const R36Input *in, uint16_t *fb, int16_t *audio, int frames);
 */
#ifndef R36HD_APP_H
#define R36HD_APP_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#ifndef R36_APP_NAME
#define R36_APP_NAME "R36HD App"
#endif
#ifndef R36_APP_VERSION
#define R36_APP_VERSION "1.0"
#endif
#ifndef R36_WIDTH
#define R36_WIDTH 320
#endif
#ifndef R36_HEIGHT
#define R36_HEIGHT 240
#endif
#ifndef R36_SAMPLE_RATE
#define R36_SAMPLE_RATE 44100
#endif
#define R36_AUDIO_FRAMES (R36_SAMPLE_RATE / 60)

/* Standard Libretro constants */
#define RETRO_API_VERSION 1
#define RETRO_DEVICE_JOYPAD 1
#define RETRO_ENVIRONMENT_SET_PIXEL_FORMAT 10
#define RETRO_PIXEL_FORMAT_RGB565 2

#define RETRO_DEVICE_ID_JOYPAD_B      0
#define RETRO_DEVICE_ID_JOYPAD_Y      1
#define RETRO_DEVICE_ID_JOYPAD_SELECT 2
#define RETRO_DEVICE_ID_JOYPAD_START  3
#define RETRO_DEVICE_ID_JOYPAD_UP     4
#define RETRO_DEVICE_ID_JOYPAD_DOWN   5
#define RETRO_DEVICE_ID_JOYPAD_LEFT   6
#define RETRO_DEVICE_ID_JOYPAD_RIGHT  7
#define RETRO_DEVICE_ID_JOYPAD_A      8
#define RETRO_DEVICE_ID_JOYPAD_X      9
#define RETRO_DEVICE_ID_JOYPAD_L      10
#define RETRO_DEVICE_ID_JOYPAD_R      11
#define RETRO_DEVICE_ID_JOYPAD_L2     12
#define RETRO_DEVICE_ID_JOYPAD_R2     13

typedef struct {
    bool up, down, left, right;
    bool a, b, x, y;
    bool l, r, l2, r2;
    bool select, start;
    /* Rising-edge (just pressed this frame) */
    bool p_up, p_down, p_left, p_right;
    bool p_a, p_b, p_x, p_y;
    bool p_l, p_r, p_l2, p_r2;
    bool p_select, p_start;
    uint32_t frame;
} R36Input;

/* Color helper (RGB888 -> RGB565) */
static inline uint16_t r36_rgb(int r, int g, int b) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}

static inline void r36_clear(uint16_t *fb, uint16_t col) {
    for (int i = 0; i < R36_WIDTH * R36_HEIGHT; i++) fb[i] = col;
}

static inline void r36_px(uint16_t *fb, int x, int y, uint16_t col) {
    if ((unsigned)x < R36_WIDTH && (unsigned)y < R36_HEIGHT) fb[y * R36_WIDTH + x] = col;
}

static inline void r36_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t col) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > R36_WIDTH ? R36_WIDTH : x + w;
    int y1 = y + h > R36_HEIGHT ? R36_HEIGHT : y + h;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *row = fb + yy * R36_WIDTH;
        for (int xx = x0; xx < x1; xx++) row[xx] = col;
    }
}

static inline void r36_box(uint16_t *fb, int x, int y, int w, int h, uint16_t col) {
    r36_rect(fb, x, y, w, 1, col);
    r36_rect(fb, x, y + h - 1, w, 1, col);
    r36_rect(fb, x, y, 1, h, col);
    r36_rect(fb, x + w - 1, y, 1, h, col);
}

static inline void r36_circle(uint16_t *fb, int cx, int cy, int r, uint16_t col) {
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r * r) r36_px(fb, cx + dx, cy + dy, col);
        }
    }
}

static inline void r36_line(uint16_t *fb, int x0, int y0, int x1, int y1, uint16_t col) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        r36_px(fb, x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Compact 5x7 uppercase + digits + symbols bitmap font */
static const uint8_t R36_FONT[][5] = {
    [' '-32]={0x00,0x00,0x00,0x00,0x00}, ['!'-32]={0x00,0x00,0x5F,0x00,0x00},
    ['#'-32]={0x14,0x7F,0x14,0x7F,0x14}, ['%'-32]={0x23,0x13,0x08,0x64,0x62},
    ['&'-32]={0x36,0x49,0x55,0x22,0x50}, ['('-32]={0x00,0x1C,0x22,0x41,0x00},
    [')'-32]={0x00,0x41,0x22,0x1C,0x00}, ['*'-32]={0x14,0x08,0x3E,0x08,0x14},
    ['+'-32]={0x08,0x08,0x3E,0x08,0x08}, [','-32]={0x00,0x50,0x30,0x00,0x00},
    ['-'-32]={0x08,0x08,0x08,0x08,0x08}, ['.'-32]={0x00,0x60,0x60,0x00,0x00},
    ['/'-32]={0x20,0x10,0x08,0x04,0x02},
    ['0'-32]={0x3E,0x51,0x49,0x45,0x3E}, ['1'-32]={0x00,0x42,0x7F,0x40,0x00},
    ['2'-32]={0x42,0x61,0x51,0x49,0x46}, ['3'-32]={0x21,0x41,0x45,0x4B,0x31},
    ['4'-32]={0x18,0x14,0x12,0x7F,0x10}, ['5'-32]={0x27,0x45,0x45,0x45,0x39},
    ['6'-32]={0x3C,0x4A,0x49,0x49,0x30}, ['7'-32]={0x01,0x71,0x09,0x05,0x03},
    ['8'-32]={0x36,0x49,0x49,0x49,0x36}, ['9'-32]={0x06,0x49,0x49,0x29,0x1E},
    [':'-32]={0x00,0x36,0x36,0x00,0x00}, ['<'-32]={0x08,0x14,0x22,0x41,0x00},
    ['='-32]={0x14,0x14,0x14,0x14,0x14}, ['>'-32]={0x00,0x41,0x22,0x14,0x08},
    ['?'-32]={0x02,0x01,0x51,0x09,0x06},
    ['A'-32]={0x7E,0x11,0x11,0x11,0x7E}, ['B'-32]={0x7F,0x49,0x49,0x49,0x36},
    ['C'-32]={0x3E,0x41,0x41,0x41,0x22}, ['D'-32]={0x7F,0x41,0x41,0x22,0x1C},
    ['E'-32]={0x7F,0x49,0x49,0x49,0x41}, ['F'-32]={0x7F,0x09,0x09,0x09,0x01},
    ['G'-32]={0x3E,0x41,0x49,0x49,0x7A}, ['H'-32]={0x7F,0x08,0x08,0x08,0x7F},
    ['I'-32]={0x00,0x41,0x7F,0x41,0x00}, ['J'-32]={0x20,0x40,0x41,0x3F,0x01},
    ['K'-32]={0x7F,0x08,0x14,0x22,0x41}, ['L'-32]={0x7F,0x40,0x40,0x40,0x40},
    ['M'-32]={0x7F,0x02,0x0C,0x02,0x7F}, ['N'-32]={0x7F,0x04,0x08,0x10,0x7F},
    ['O'-32]={0x3E,0x41,0x41,0x41,0x3E}, ['P'-32]={0x7F,0x09,0x09,0x09,0x06},
    ['Q'-32]={0x3E,0x41,0x51,0x21,0x5E}, ['R'-32]={0x7F,0x09,0x19,0x29,0x46},
    ['S'-32]={0x46,0x49,0x49,0x49,0x31}, ['T'-32]={0x01,0x01,0x7F,0x01,0x01},
    ['U'-32]={0x3F,0x40,0x40,0x40,0x3F}, ['V'-32]={0x1F,0x20,0x40,0x20,0x1F},
    ['W'-32]={0x3F,0x40,0x38,0x40,0x3F}, ['X'-32]={0x63,0x14,0x08,0x14,0x63},
    ['Y'-32]={0x07,0x08,0x70,0x08,0x07}, ['Z'-32]={0x61,0x51,0x49,0x45,0x43},
    ['['-32]={0x00,0x7F,0x41,0x41,0x00}, [']'-32]={0x00,0x41,0x41,0x7F,0x00},
    ['_'-32]={0x40,0x40,0x40,0x40,0x40},
};

static inline void r36_text(uint16_t *fb, int x, int y, const char *s, uint16_t col, int scale) {
    if (scale < 1) scale = 1;
    for (; *s; s++) {
        char c = *s;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        int idx = (int)c - 32;
        if (idx >= 0 && idx < (int)(sizeof(R36_FONT) / sizeof(R36_FONT[0]))) {
            const uint8_t *g = R36_FONT[idx];
            for (int col_i = 0; col_i < 5; col_i++) {
                uint8_t bits = g[col_i];
                for (int row_i = 0; row_i < 7; row_i++) {
                    if (bits & (1 << row_i)) {
                        r36_rect(fb, x + col_i * scale, y + row_i * scale, scale, scale, col);
                    }
                }
            }
        }
        x += 6 * scale;
    }
}

/* Forward declarations implemented by the app */
static void app_init(void);
static void app_frame(const R36Input *in, uint16_t *fb, int16_t *audio, int frames);

/* ---------------- Libretro Glue ---------------- */
typedef bool (*retro_environment_t)(unsigned cmd, void *data);
typedef void (*retro_video_refresh_t)(const void *data, unsigned width, unsigned height, size_t pitch);
typedef void (*retro_audio_sample_t)(int16_t left, int16_t right);
typedef size_t (*retro_audio_sample_batch_t)(const int16_t *data, size_t frames);
typedef void (*retro_input_poll_t)(void);
typedef int16_t (*retro_input_state_t)(unsigned port, unsigned device, unsigned index, unsigned id);

struct retro_system_info {
    const char *library_name;
    const char *library_version;
    const char *valid_extensions;
    bool need_fullpath;
    bool block_extract;
};
struct retro_game_geometry {
    unsigned base_width;
    unsigned base_height;
    unsigned max_width;
    unsigned max_height;
    float aspect_ratio;
};
struct retro_system_timing {
    double fps;
    double sample_rate;
};
struct retro_system_av_info {
    struct retro_game_geometry geometry;
    struct retro_system_timing timing;
};
struct retro_game_info {
    const char *path;
    const void *data;
    size_t size;
    const char *meta;
};

static retro_environment_t _r36_env;
static retro_video_refresh_t _r36_video;
static retro_audio_sample_t _r36_audio;
static retro_audio_sample_batch_t _r36_audio_batch;
static retro_input_poll_t _r36_input_poll;
static retro_input_state_t _r36_input_state;

static uint16_t _r36_fb[R36_WIDTH * R36_HEIGHT];
static int16_t _r36_abuf[R36_AUDIO_FRAMES * 2];
static R36Input _r36_prev;
static uint32_t _r36_frame_count;

#define R36_EXPORT __attribute__((visibility("default")))

R36_EXPORT unsigned retro_api_version(void) { return RETRO_API_VERSION; }
R36_EXPORT void retro_set_environment(retro_environment_t cb) { _r36_env = cb; }
R36_EXPORT void retro_set_video_refresh(retro_video_refresh_t cb) { _r36_video = cb; }
R36_EXPORT void retro_set_audio_sample(retro_audio_sample_t cb) { _r36_audio = cb; }
R36_EXPORT void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { _r36_audio_batch = cb; }
R36_EXPORT void retro_set_input_poll(retro_input_poll_t cb) { _r36_input_poll = cb; }
R36_EXPORT void retro_set_input_state(retro_input_state_t cb) { _r36_input_state = cb; }

R36_EXPORT void retro_get_system_info(struct retro_system_info *info) {
    memset(info, 0, sizeof(*info));
    info->library_name = R36_APP_NAME;
    info->library_version = R36_APP_VERSION;
    info->valid_extensions = "dat";
    info->need_fullpath = false;
}

R36_EXPORT void retro_get_system_av_info(struct retro_system_av_info *info) {
    info->geometry.base_width = R36_WIDTH;
    info->geometry.base_height = R36_HEIGHT;
    info->geometry.max_width = R36_WIDTH;
    info->geometry.max_height = R36_HEIGHT;
    info->geometry.aspect_ratio = (float)R36_WIDTH / (float)R36_HEIGHT;
    info->timing.fps = 60.0;
    info->timing.sample_rate = (double)R36_SAMPLE_RATE;
}

R36_EXPORT void retro_init(void) {
    memset(&_r36_prev, 0, sizeof(_r36_prev));
    _r36_frame_count = 0;
    app_init();
}

R36_EXPORT void retro_deinit(void) {}
R36_EXPORT void retro_reset(void) { retro_init(); }
R36_EXPORT void retro_set_controller_port_device(unsigned port, unsigned device) { (void)port; (void)device; }
R36_EXPORT size_t retro_serialize_size(void) { return 0; }
R36_EXPORT bool retro_serialize(void *data, size_t size) { (void)data; (void)size; return false; }
R36_EXPORT bool retro_unserialize(const void *data, size_t size) { (void)data; (void)size; return false; }
R36_EXPORT void retro_cheat_reset(void) {}
R36_EXPORT void retro_cheat_set(unsigned index, bool enabled, const char *code) { (void)index; (void)enabled; (void)code; }
R36_EXPORT bool retro_load_game(const struct retro_game_info *game) {
    (void)game;
    unsigned fmt = RETRO_PIXEL_FORMAT_RGB565;
    if (_r36_env) _r36_env(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &fmt);
    return true;
}
R36_EXPORT bool retro_load_game_special(unsigned t, const struct retro_game_info *info, size_t num) {
    (void)t; (void)info; (void)num; return false;
}
R36_EXPORT void retro_unload_game(void) {}
R36_EXPORT unsigned retro_get_region(void) { return 0; }
R36_EXPORT void *retro_get_memory_data(unsigned id) { (void)id; return NULL; }
R36_EXPORT size_t retro_get_memory_size(unsigned id) { (void)id; return 0; }

static inline bool _r36_btn(unsigned id) {
    return _r36_input_state ? (_r36_input_state(0, RETRO_DEVICE_JOYPAD, 0, id) != 0) : false;
}

R36_EXPORT void retro_run(void) {
    if (_r36_input_poll) _r36_input_poll();
    R36Input in;
    memset(&in, 0, sizeof(in));
    in.up     = _r36_btn(RETRO_DEVICE_ID_JOYPAD_UP);
    in.down   = _r36_btn(RETRO_DEVICE_ID_JOYPAD_DOWN);
    in.left   = _r36_btn(RETRO_DEVICE_ID_JOYPAD_LEFT);
    in.right  = _r36_btn(RETRO_DEVICE_ID_JOYPAD_RIGHT);
    in.a      = _r36_btn(RETRO_DEVICE_ID_JOYPAD_A);
    in.b      = _r36_btn(RETRO_DEVICE_ID_JOYPAD_B);
    in.x      = _r36_btn(RETRO_DEVICE_ID_JOYPAD_X);
    in.y      = _r36_btn(RETRO_DEVICE_ID_JOYPAD_Y);
    in.l      = _r36_btn(RETRO_DEVICE_ID_JOYPAD_L);
    in.r      = _r36_btn(RETRO_DEVICE_ID_JOYPAD_R);
    in.l2     = _r36_btn(RETRO_DEVICE_ID_JOYPAD_L2);
    in.r2     = _r36_btn(RETRO_DEVICE_ID_JOYPAD_R2);
    in.select = _r36_btn(RETRO_DEVICE_ID_JOYPAD_SELECT);
    in.start  = _r36_btn(RETRO_DEVICE_ID_JOYPAD_START);

    in.p_up     = in.up     && !_r36_prev.up;
    in.p_down   = in.down   && !_r36_prev.down;
    in.p_left   = in.left   && !_r36_prev.left;
    in.p_right  = in.right  && !_r36_prev.right;
    in.p_a      = in.a      && !_r36_prev.a;
    in.p_b      = in.b      && !_r36_prev.b;
    in.p_x      = in.x      && !_r36_prev.x;
    in.p_y      = in.y      && !_r36_prev.y;
    in.p_l      = in.l      && !_r36_prev.l;
    in.p_r      = in.r      && !_r36_prev.r;
    in.p_l2     = in.l2     && !_r36_prev.l2;
    in.p_r2     = in.r2     && !_r36_prev.r2;
    in.p_select = in.select && !_r36_prev.select;
    in.p_start  = in.start  && !_r36_prev.start;
    in.frame    = _r36_frame_count++;

    memset(_r36_abuf, 0, sizeof(_r36_abuf));
    app_frame(&in, _r36_fb, _r36_abuf, R36_AUDIO_FRAMES);
    _r36_prev = in;

    if (_r36_video) _r36_video(_r36_fb, R36_WIDTH, R36_HEIGHT, R36_WIDTH * sizeof(uint16_t));
    if (_r36_audio_batch) _r36_audio_batch(_r36_abuf, R36_AUDIO_FRAMES);
}

/* Direct host helper exports for fast zero-copy Mac emulator bridge */
R36_EXPORT void r36_host_step(uint32_t btn_mask, uint8_t *rgba_out, int16_t *audio_out) {
    R36Input in;
    memset(&in, 0, sizeof(in));
    in.b      = (btn_mask >> 0)  & 1;
    in.y      = (btn_mask >> 1)  & 1;
    in.select = (btn_mask >> 2)  & 1;
    in.start  = (btn_mask >> 3)  & 1;
    in.up     = (btn_mask >> 4)  & 1;
    in.down   = (btn_mask >> 5)  & 1;
    in.left   = (btn_mask >> 6)  & 1;
    in.right  = (btn_mask >> 7)  & 1;
    in.a      = (btn_mask >> 8)  & 1;
    in.x      = (btn_mask >> 9)  & 1;
    in.l      = (btn_mask >> 10) & 1;
    in.r      = (btn_mask >> 11) & 1;
    in.l2     = (btn_mask >> 12) & 1;
    in.r2     = (btn_mask >> 13) & 1;

    in.p_up     = in.up     && !_r36_prev.up;
    in.p_down   = in.down   && !_r36_prev.down;
    in.p_left   = in.left   && !_r36_prev.left;
    in.p_right  = in.right  && !_r36_prev.right;
    in.p_a      = in.a      && !_r36_prev.a;
    in.p_b      = in.b      && !_r36_prev.b;
    in.p_x      = in.x      && !_r36_prev.x;
    in.p_y      = in.y      && !_r36_prev.y;
    in.p_l      = in.l      && !_r36_prev.l;
    in.p_r      = in.r      && !_r36_prev.r;
    in.p_l2     = in.l2     && !_r36_prev.l2;
    in.p_r2     = in.r2     && !_r36_prev.r2;
    in.p_select = in.select && !_r36_prev.select;
    in.p_start  = in.start  && !_r36_prev.start;
    in.frame    = _r36_frame_count++;

    memset(_r36_abuf, 0, sizeof(_r36_abuf));
    app_frame(&in, _r36_fb, _r36_abuf, R36_AUDIO_FRAMES);
    _r36_prev = in;

    if (rgba_out) {
        for (int i = 0; i < R36_WIDTH * R36_HEIGHT; i++) {
            uint16_t p = _r36_fb[i];
            rgba_out[i * 4 + 0] = (uint8_t)(((p >> 11) & 0x1F) * 255 / 31);
            rgba_out[i * 4 + 1] = (uint8_t)(((p >> 5)  & 0x3F) * 255 / 63);
            rgba_out[i * 4 + 2] = (uint8_t)((p & 0x1F) * 255 / 31);
            rgba_out[i * 4 + 3] = 255;
        }
    }
    if (audio_out) {
        memcpy(audio_out, _r36_abuf, sizeof(_r36_abuf));
    }
}

R36_EXPORT int r36_host_width(void) { return R36_WIDTH; }
R36_EXPORT int r36_host_height(void) { return R36_HEIGHT; }
R36_EXPORT int r36_host_audio_frames(void) { return R36_AUDIO_FRAMES; }

#endif /* R36HD_APP_H */
