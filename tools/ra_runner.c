/*
 * tools/ra_runner.c — Native Libretro + Official rcheevos (rc_client + rc_libretro) Casual Runner
 *
 * Compiled into `build/libcurator_ra_runner.dylib` against upstream MIT-licensed
 * `RetroAchievements/rcheevos` (third_party/rcheevos/LICENSE).
 *
 * Strict compliance guarantees:
 *   1. Strictly Casual mode (`rc_client_set_hardcore_enabled(client, 0)`).
 *   2. Honest client identification (`CuratorOS-Studio/7.3`) — NEVER impersonates RetroArch.
 *   3. Exact emulated memory exposure via official `rc_libretro_memory_init()` (both
 *      `RETRO_ENVIRONMENT_SET_MEMORY_MAPS` descriptors and `retro_get_memory_data()`).
 *   4. Proper `rc_client_do_frame()` evaluation every frame, `rc_client_reset()` on reset,
 *      and `rc_client_serialize_progress()` / `rc_client_deserialize_progress()` on Casual states.
 *   5. All HTTP calls go through a host Python callback so R36HD Studio enforces strict
 *      rate limits, secure token handling, online vs offline cached-patch loading, and
 *      crash-safe atomic pending Casual unlock journaling (never fabricating server credit!).
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "libretro.h"
#include "rc_client.h"
#include "rc_consoles.h"
#include "rc_hash.h"
#include "rc_libretro.h"

/* Host HTTP callback implemented in Python:
 * Returns HTTP status code (e.g. 200, 0 on network error), writes response body into out_buf
 * and sets *out_len. */
typedef int (*curator_http_cb_t)(
    const char *url,
    const char *post_data,
    const char *content_type,
    char *out_buf,
    size_t out_cap,
    size_t *out_len
);

/* Dynamic Libretro core function pointers */
typedef void (*p_retro_init)(void);
typedef void (*p_retro_deinit)(void);
typedef void (*p_retro_set_env)(retro_environment_t);
typedef void (*p_retro_set_video)(retro_video_refresh_t);
typedef void (*p_retro_set_audio)(retro_audio_sample_t);
typedef void (*p_retro_set_audio_batch)(retro_audio_sample_batch_t);
typedef void (*p_retro_set_input_poll)(retro_input_poll_t);
typedef void (*p_retro_set_input_state)(retro_input_state_t);
typedef bool (*p_retro_load_game)(const struct retro_game_info *);
typedef void (*p_retro_unload_game)(void);
typedef void (*p_retro_run)(void);
typedef void (*p_retro_reset)(void);
typedef void *(*p_retro_get_memory_data)(unsigned);
typedef size_t (*p_retro_get_memory_size)(unsigned);
typedef size_t (*p_retro_serialize_size)(void);
typedef bool (*p_retro_serialize)(void *, size_t);
typedef bool (*p_retro_unserialize)(const void *, size_t);
typedef void (*p_retro_get_system_av_info)(struct retro_system_av_info *);
typedef void (*p_retro_get_system_info)(struct retro_system_info *);

#define MAX_EVENTS 64
#define MAX_VID_PIXELS (1024 * 1024)
#define MAX_PCM_SAMPLES 8192

typedef struct {
    int      type;      /* RC_CLIENT_EVENT_* */
    uint32_t ach_id;
    uint32_t points;
    char     title[128];
    char     desc[256];
    char     badge[16];
    char     progress[32];
} RaEventRecord;

typedef struct {
    void *dl;
    p_retro_init            f_init;
    p_retro_deinit          f_deinit;
    p_retro_set_env         f_set_env;
    p_retro_set_video       f_set_video;
    p_retro_set_audio       f_set_audio;
    p_retro_set_audio_batch f_set_audio_batch;
    p_retro_set_input_poll  f_set_input_poll;
    p_retro_set_input_state f_set_input_state;
    p_retro_load_game       f_load_game;
    p_retro_unload_game     f_unload_game;
    p_retro_run             f_run;
    p_retro_reset           f_reset;
    p_retro_get_memory_data f_get_mem_data;
    p_retro_get_memory_size f_get_mem_size;
    p_retro_serialize_size  f_ser_size;
    p_retro_serialize       f_ser;
    p_retro_unserialize     f_unser;
    p_retro_get_system_av_info f_get_av_info;
    p_retro_get_system_info f_get_sys_info;

    int      pixel_format;
    uint32_t btn_mask;
    unsigned vid_w;
    unsigned vid_h;
    uint16_t *vid_rgb565;
    int16_t   pcm_buf[MAX_PCM_SAMPLES * 2];
    size_t    pcm_frames;
    double    sample_rate;
    double    fps;

    char sys_dir[512];
    char save_dir[512];
    char core_name[128];

    /* Captured memory maps from RETRO_ENVIRONMENT_SET_MEMORY_MAPS */
    struct retro_memory_descriptor *mmap_descs;
    unsigned mmap_count;
    struct retro_memory_map mmap_struct;
    int has_mmap;

    /* Official rcheevos client & libretro memory mapper */
    rc_client_t *rc;
    rc_libretro_memory_regions_t mem_regions;
    int mem_initialized;
    uint32_t console_id;
    int ra_logged_in;
    int ra_game_loaded;
    int ra_last_error;
    char ra_last_error_msg[256];
    char ra_hash[33];
    uint32_t ra_game_id;

    curator_http_cb_t http_cb;

    /* Event ring buffer */
    RaEventRecord events[MAX_EVENTS];
    int ev_head;
    int ev_tail;

    uint8_t *rom_buf;
    size_t   rom_size;
    int      core_inited;
    int      core_game_loaded;
    char     temp_rom_path[512];
} RaRunnerState;

static RaRunnerState g_st;

static void push_event(const RaEventRecord *ev) {
    int next = (g_st.ev_tail + 1) % MAX_EVENTS;
    if (next == g_st.ev_head) {
        g_st.ev_head = (g_st.ev_head + 1) % MAX_EVENTS;
    }
    g_st.events[g_st.ev_tail] = *ev;
    g_st.ev_tail = next;
}

static void core_get_mem_info(uint32_t id, rc_libretro_core_memory_info_t *info) {
    memset(info, 0, sizeof(*info));
    if (!g_st.f_get_mem_data || !g_st.f_get_mem_size) return;
    info->data = (uint8_t *)g_st.f_get_mem_data(id);
    info->size = g_st.f_get_mem_size(id);
}

static uint32_t ra_read_memory(uint32_t address, uint8_t *buffer, uint32_t num_bytes, rc_client_t *client) {
    (void)client;
    if (!g_st.mem_initialized) return 0;
    return rc_libretro_memory_read(&g_st.mem_regions, address, buffer, num_bytes);
}

static void ra_server_call(
    const rc_api_request_t *request,
    rc_client_server_callback_t callback,
    void *callback_data,
    rc_client_t *client
) {
    (void)client;
    rc_api_server_response_t resp;
    memset(&resp, 0, sizeof(resp));

    if (!g_st.http_cb) {
        resp.http_status_code = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
        callback(&resp, callback_data);
        return;
    }

    size_t cap = 4 * 1024 * 1024; /* 4 MiB max for large patch JSONs */
    char *buf = (char *)malloc(cap);
    if (!buf) {
        resp.http_status_code = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
        callback(&resp, callback_data);
        return;
    }

    size_t out_len = 0;
    int status = g_st.http_cb(
        request->url ? request->url : "",
        request->post_data ? request->post_data : "",
        request->content_type ? request->content_type : "application/x-www-form-urlencoded",
        buf, cap - 1, &out_len
    );
    buf[out_len] = '\0';
    resp.body = buf;
    resp.body_length = out_len;
    resp.http_status_code = status;
    callback(&resp, callback_data);
    free(buf);
}

static void ra_event_handler(const rc_client_event_t *event, rc_client_t *client) {
    (void)client;
    RaEventRecord rec;
    memset(&rec, 0, sizeof(rec));
    rec.type = (int)event->type;

    switch (event->type) {
        case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
        case RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_SHOW:
        case RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_UPDATE:
            if (event->achievement) {
                rec.ach_id = event->achievement->id;
                rec.points = event->achievement->points;
                if (event->achievement->title)
                    snprintf(rec.title, sizeof(rec.title), "%s", event->achievement->title);
                if (event->achievement->description)
                    snprintf(rec.desc, sizeof(rec.desc), "%s", event->achievement->description);
                snprintf(rec.badge, sizeof(rec.badge), "%s", event->achievement->badge_name);
                snprintf(rec.progress, sizeof(rec.progress), "%s", event->achievement->measured_progress);
            }
            push_event(&rec);
            break;
        case RC_CLIENT_EVENT_GAME_COMPLETED:
        case RC_CLIENT_EVENT_DISCONNECTED:
        case RC_CLIENT_EVENT_RECONNECTED:
        case RC_CLIENT_EVENT_RESET:
            push_event(&rec);
            break;
        case RC_CLIENT_EVENT_SERVER_ERROR:
            if (event->server_error && event->server_error->error_message) {
                snprintf(rec.desc, sizeof(rec.desc), "%s", event->server_error->error_message);
                rec.ach_id = event->server_error->related_id;
            }
            push_event(&rec);
            break;
        default:
            break;
    }
}

static void ra_login_cb(int result, const char *error_message, rc_client_t *client, void *userdata) {
    (void)client; (void)userdata;
    g_st.ra_last_error = result;
    if (result == RC_OK) {
        g_st.ra_logged_in = 1;
        g_st.ra_last_error_msg[0] = '\0';
    } else {
        g_st.ra_logged_in = 0;
        snprintf(g_st.ra_last_error_msg, sizeof(g_st.ra_last_error_msg), "%s", error_message ? error_message : "Login failed");
    }
}

static void ra_load_game_cb(int result, const char *error_message, rc_client_t *client, void *userdata) {
    (void)userdata;
    g_st.ra_last_error = result;
    if (result == RC_OK) {
        g_st.ra_game_loaded = 1;
        g_st.ra_last_error_msg[0] = '\0';
        const rc_client_game_t *game = rc_client_get_game_info(client);
        if (game) {
            g_st.ra_game_id = game->id;
            if (game->hash) snprintf(g_st.ra_hash, sizeof(g_st.ra_hash), "%s", game->hash);
        }
    } else {
        g_st.ra_game_loaded = 0;
        snprintf(g_st.ra_last_error_msg, sizeof(g_st.ra_last_error_msg), "%s", error_message ? error_message : "Game load failed");
    }
}

/* ---- Libretro Callbacks ---- */
static bool cb_env(unsigned cmd, void *data) {
    switch (cmd) {
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
            if (data) g_st.pixel_format = *(const int *)data;
            return true;
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
            if (data) *(const char **)data = g_st.sys_dir;
            return true;
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            if (data) *(const char **)data = g_st.save_dir;
            return true;
        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
            if (data) *(bool *)data = true;
            return true;
        case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
            if (data) {
                const struct retro_memory_map *mm = (const struct retro_memory_map *)data;
                free(g_st.mmap_descs);
                g_st.mmap_descs = NULL;
                g_st.mmap_count = 0;
                g_st.has_mmap = 0;
                if (mm->num_descriptors > 0 && mm->descriptors) {
                    g_st.mmap_descs = (struct retro_memory_descriptor *)malloc(
                        mm->num_descriptors * sizeof(struct retro_memory_descriptor)
                    );
                    if (g_st.mmap_descs) {
                        memcpy(g_st.mmap_descs, mm->descriptors,
                               mm->num_descriptors * sizeof(struct retro_memory_descriptor));
                        g_st.mmap_count = mm->num_descriptors;
                        g_st.mmap_struct.descriptors = g_st.mmap_descs;
                        g_st.mmap_struct.num_descriptors = g_st.mmap_count;
                        g_st.has_mmap = 1;
                    }
                }
                return true;
            }
            return false;
        case RETRO_ENVIRONMENT_GET_VARIABLE:
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
            return false;
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
            return false;
        default:
            return false;
    }
}

static void cb_video(const void *data, unsigned width, unsigned height, size_t pitch) {
    if (!data || width == 0 || height == 0) return;
    if ((size_t)width * (size_t)height > MAX_VID_PIXELS) return;
    g_st.vid_w = width;
    g_st.vid_h = height;

    const uint8_t *src = (const uint8_t *)data;
    uint16_t *dst = g_st.vid_rgb565;

    if (g_st.pixel_format == RETRO_PIXEL_FORMAT_RGB565) {
        for (unsigned y = 0; y < height; y++) {
            memcpy(dst + y * width, src + y * pitch, width * 2);
        }
    } else if (g_st.pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) {
        for (unsigned y = 0; y < height; y++) {
            const uint32_t *row = (const uint32_t *)(src + y * pitch);
            uint16_t *out = dst + y * width;
            for (unsigned x = 0; x < width; x++) {
                uint32_t px = row[x];
                uint16_t r = (uint16_t)((px >> 19) & 0x1F);
                uint16_t g = (uint16_t)((px >> 10) & 0x3F);
                uint16_t b = (uint16_t)((px >> 3) & 0x1F);
                out[x] = (uint16_t)((r << 11) | (g << 5) | b);
            }
        }
    } else { /* 0RGB1555 */
        for (unsigned y = 0; y < height; y++) {
            const uint16_t *row = (const uint16_t *)(src + y * pitch);
            uint16_t *out = dst + y * width;
            for (unsigned x = 0; x < width; x++) {
                uint16_t px = row[x];
                uint16_t r = (px >> 10) & 0x1F;
                uint16_t g = (px >> 5) & 0x1F;
                uint16_t b = px & 0x1F;
                out[x] = (uint16_t)((r << 11) | (g << 6) | b);
            }
        }
    }
}

static void cb_audio_sample(int16_t left, int16_t right) {
    if (g_st.pcm_frames < MAX_PCM_SAMPLES) {
        g_st.pcm_buf[g_st.pcm_frames * 2] = left;
        g_st.pcm_buf[g_st.pcm_frames * 2 + 1] = right;
        g_st.pcm_frames++;
    }
}

static size_t cb_audio_batch(const int16_t *data, size_t frames) {
    if (!data || frames == 0) return 0;
    size_t avail = MAX_PCM_SAMPLES - g_st.pcm_frames;
    size_t take = frames < avail ? frames : avail;
    if (take > 0) {
        memcpy(g_st.pcm_buf + g_st.pcm_frames * 2, data, take * 4);
        g_st.pcm_frames += take;
    }
    return frames;
}

static void cb_input_poll(void) {}

static int16_t cb_input_state(unsigned port, unsigned device, unsigned index, unsigned id) {
    (void)index;
    if (port != 0 || device != RETRO_DEVICE_JOYPAD) return 0;
    if (id >= 16) return 0;
    return (g_st.btn_mask & (1u << id)) ? 1 : 0;
}

/* ---- Public C API exported to Python ctypes ---- */

void curator_ra_shutdown(void) {
    if (g_st.rc) {
        rc_client_unload_game(g_st.rc);
        rc_client_destroy(g_st.rc);
        g_st.rc = NULL;
    }
    if (g_st.mem_initialized) {
        rc_libretro_memory_destroy(&g_st.mem_regions);
        g_st.mem_initialized = 0;
    }
    if (g_st.dl) {
        if (g_st.core_game_loaded && g_st.f_unload_game) g_st.f_unload_game();
        if (g_st.core_inited && g_st.f_deinit) g_st.f_deinit();
        dlclose(g_st.dl);
        g_st.dl = NULL;
    }
    if (g_st.temp_rom_path[0]) {
        remove(g_st.temp_rom_path);
        g_st.temp_rom_path[0] = '\0';
    }
    g_st.core_inited = 0;
    g_st.core_game_loaded = 0;
    free(g_st.mmap_descs);
    g_st.mmap_descs = NULL;
    g_st.mmap_count = 0;
    g_st.has_mmap = 0;

    free(g_st.vid_rgb565);
    g_st.vid_rgb565 = NULL;

    free(g_st.rom_buf);
    g_st.rom_buf = NULL;
    g_st.rom_size = 0;
    g_st.ra_logged_in = 0;
    g_st.ra_game_loaded = 0;
    g_st.ev_head = g_st.ev_tail = 0;
}

int curator_ra_init(
    const char *core_dylib_path,
    const char *rom_path,
    const uint8_t *rom_data,
    size_t rom_size,
    uint32_t console_id,
    const char *sys_dir,
    const char *save_dir,
    curator_http_cb_t http_cb
) {
    curator_ra_shutdown();
    memset(&g_st, 0, sizeof(g_st));

    g_st.vid_rgb565 = (uint16_t *)calloc(MAX_VID_PIXELS, sizeof(uint16_t));
    if (!g_st.vid_rgb565) return -1;

    snprintf(g_st.sys_dir, sizeof(g_st.sys_dir), "%s", sys_dir ? sys_dir : "/tmp");
    snprintf(g_st.save_dir, sizeof(g_st.save_dir), "%s", save_dir ? save_dir : "/tmp");
    g_st.console_id = console_id;
    g_st.http_cb = http_cb;

    g_st.dl = dlopen(core_dylib_path, RTLD_NOW | RTLD_LOCAL);
    if (!g_st.dl) {
        snprintf(g_st.ra_last_error_msg, sizeof(g_st.ra_last_error_msg), "dlopen failed: %s", dlerror());
        return -2;
    }

    g_st.f_init            = (p_retro_init)dlsym(g_st.dl, "retro_init");
    g_st.f_deinit          = (p_retro_deinit)dlsym(g_st.dl, "retro_deinit");
    g_st.f_set_env         = (p_retro_set_env)dlsym(g_st.dl, "retro_set_environment");
    g_st.f_set_video       = (p_retro_set_video)dlsym(g_st.dl, "retro_set_video_refresh");
    g_st.f_set_audio       = (p_retro_set_audio)dlsym(g_st.dl, "retro_set_audio_sample");
    g_st.f_set_audio_batch = (p_retro_set_audio_batch)dlsym(g_st.dl, "retro_set_audio_sample_batch");
    g_st.f_set_input_poll  = (p_retro_set_input_poll)dlsym(g_st.dl, "retro_set_input_poll");
    g_st.f_set_input_state = (p_retro_set_input_state)dlsym(g_st.dl, "retro_set_input_state");
    g_st.f_load_game       = (p_retro_load_game)dlsym(g_st.dl, "retro_load_game");
    g_st.f_unload_game     = (p_retro_unload_game)dlsym(g_st.dl, "retro_unload_game");
    g_st.f_run             = (p_retro_run)dlsym(g_st.dl, "retro_run");
    g_st.f_reset           = (p_retro_reset)dlsym(g_st.dl, "retro_reset");
    g_st.f_get_mem_data    = (p_retro_get_memory_data)dlsym(g_st.dl, "retro_get_memory_data");
    g_st.f_get_mem_size    = (p_retro_get_memory_size)dlsym(g_st.dl, "retro_get_memory_size");
    g_st.f_ser_size        = (p_retro_serialize_size)dlsym(g_st.dl, "retro_serialize_size");
    g_st.f_ser             = (p_retro_serialize)dlsym(g_st.dl, "retro_serialize");
    g_st.f_unser           = (p_retro_unserialize)dlsym(g_st.dl, "retro_unserialize");
    g_st.f_get_av_info     = (p_retro_get_system_av_info)dlsym(g_st.dl, "retro_get_system_av_info");
    g_st.f_get_sys_info    = (p_retro_get_system_info)dlsym(g_st.dl, "retro_get_system_info");

    if (!g_st.f_init || !g_st.f_load_game || !g_st.f_run) {
        snprintf(g_st.ra_last_error_msg, sizeof(g_st.ra_last_error_msg), "Missing required libretro symbols");
        curator_ra_shutdown();
        return -3;
    }

    bool need_fullpath = false;
    if (g_st.f_get_sys_info) {
        struct retro_system_info si;
        memset(&si, 0, sizeof(si));
        g_st.f_get_sys_info(&si);
        if (si.library_name) snprintf(g_st.core_name, sizeof(g_st.core_name), "%s", si.library_name);
        need_fullpath = si.need_fullpath;
    }

    g_st.f_set_env(cb_env);
    g_st.f_set_video(cb_video);
    g_st.f_set_audio(cb_audio_sample);
    g_st.f_set_audio_batch(cb_audio_batch);
    g_st.f_set_input_poll(cb_input_poll);
    g_st.f_set_input_state(cb_input_state);
    g_st.f_init();
    g_st.core_inited = 1;

    g_st.rom_buf = (uint8_t *)malloc(rom_size);
    if (!g_st.rom_buf) {
        curator_ra_shutdown();
        return -4;
    }
    memcpy(g_st.rom_buf, rom_data, rom_size);
    g_st.rom_size = rom_size;

    const char *effective_path = rom_path;
    /* If rom_path does not exist on disk (e.g. extracted from .zip in memory), stage a clean temp file
     * with the exact original extension so cores with need_fullpath or file-probing (like Genesis Plus GX) work! */
    struct stat st_chk;
    if (need_fullpath || !rom_path || stat(rom_path, &st_chk) != 0) {
        const char *ext = (rom_path && strrchr(rom_path, '.')) ? strrchr(rom_path, '.') : ".rom";
        snprintf(g_st.temp_rom_path, sizeof(g_st.temp_rom_path), "/tmp/curator_ra_rom_%u%s", (unsigned)console_id, ext);
        FILE *tf = fopen(g_st.temp_rom_path, "wb");
        if (tf) {
            fwrite(g_st.rom_buf, 1, g_st.rom_size, tf);
            fclose(tf);
            effective_path = g_st.temp_rom_path;
        }
    }

    struct retro_game_info gi;
    memset(&gi, 0, sizeof(gi));
    gi.path = effective_path;
    gi.data = need_fullpath ? NULL : g_st.rom_buf;
    gi.size = need_fullpath ? 0 : g_st.rom_size;

    if (!g_st.f_load_game(&gi)) {
        snprintf(g_st.ra_last_error_msg, sizeof(g_st.ra_last_error_msg), "retro_load_game failed");
        curator_ra_shutdown();
        return -5;
    }
    g_st.core_game_loaded = 1;

    if (g_st.f_get_av_info) {
        struct retro_system_av_info avi;
        memset(&avi, 0, sizeof(avi));
        g_st.f_get_av_info(&avi);
        g_st.sample_rate = avi.timing.sample_rate > 1000.0 ? avi.timing.sample_rate : 44100.0;
        g_st.fps = avi.timing.fps > 10.0 ? avi.timing.fps : 60.0;
    } else {
        g_st.sample_rate = 44100.0;
        g_st.fps = 60.0;
    }

    /* Bind official rcheevos libretro memory mapper! */
    int mem_ok = rc_libretro_memory_init(
        &g_st.mem_regions,
        g_st.has_mmap ? &g_st.mmap_struct : NULL,
        core_get_mem_info,
        console_id
    );
    g_st.mem_initialized = (mem_ok != 0 && g_st.mem_regions.total_size > 0);

    /* Create official rc_client strictly in CASUAL mode! */
    g_st.rc = rc_client_create(ra_read_memory, ra_server_call);
    if (!g_st.rc) {
        curator_ra_shutdown();
        return -6;
    }
    rc_client_set_hardcore_enabled(g_st.rc, 0); /* STRICTLY CASUAL MODE! */
    rc_client_set_event_handler(g_st.rc, ra_event_handler);

    return 0;
}

int curator_ra_login_token(const char *username, const char *token) {
    if (!g_st.rc || !username || !token) return -1;
    g_st.ra_logged_in = 0;
    rc_client_begin_login_with_token(g_st.rc, username, token, ra_login_cb, NULL);
    return g_st.ra_logged_in ? 0 : (g_st.ra_last_error ? g_st.ra_last_error : -1);
}

int curator_ra_load_game_hash(const char *ra_hash) {
    if (!g_st.rc || !ra_hash || !ra_hash[0]) return -1;
    g_st.ra_game_loaded = 0;
    snprintf(g_st.ra_hash, sizeof(g_st.ra_hash), "%s", ra_hash);
    rc_client_begin_load_game(g_st.rc, ra_hash, ra_load_game_cb, NULL);
    return g_st.ra_game_loaded ? 0 : (g_st.ra_last_error ? g_st.ra_last_error : -1);
}

int curator_ra_step(uint32_t btn_mask, uint16_t *out_rgb565, unsigned *out_w, unsigned *out_h,
                    int16_t *out_pcm, size_t max_pcm_frames, size_t *out_pcm_frames) {
    if (!g_st.f_run) return -1;
    g_st.btn_mask = btn_mask;
    g_st.pcm_frames = 0;
    g_st.f_run();

    /* Evaluate official RetroAchievements conditions at frame boundary! */
    if (g_st.rc && g_st.ra_game_loaded && g_st.mem_initialized) {
        rc_client_do_frame(g_st.rc);
    }

    if (out_w) *out_w = g_st.vid_w;
    if (out_h) *out_h = g_st.vid_h;
    if (out_rgb565 && g_st.vid_w > 0 && g_st.vid_h > 0) {
        memcpy(out_rgb565, g_st.vid_rgb565, (size_t)g_st.vid_w * g_st.vid_h * 2);
    }
    size_t take = g_st.pcm_frames < max_pcm_frames ? g_st.pcm_frames : max_pcm_frames;
    if (out_pcm && take > 0) {
        memcpy(out_pcm, g_st.pcm_buf, take * 4);
    }
    if (out_pcm_frames) *out_pcm_frames = take;
    return 0;
}

void curator_ra_reset(void) {
    if (g_st.f_reset) g_st.f_reset();
    if (g_st.rc && g_st.ra_game_loaded) rc_client_reset(g_st.rc);
}

int curator_ra_load_sram(const char *sram_path) {
    if (!g_st.f_get_mem_data || !g_st.f_get_mem_size || !sram_path) return -1;
    void *ptr = g_st.f_get_mem_data(RETRO_MEMORY_SAVE_RAM);
    size_t sz = g_st.f_get_mem_size(RETRO_MEMORY_SAVE_RAM);
    if (!ptr || sz == 0) return 0;
    FILE *f = fopen(sram_path, "rb");
    if (!f) return 0;
    size_t n = fread(ptr, 1, sz, f);
    fclose(f);
    return (int)n;
}

int curator_ra_save_sram(const char *sram_path) {
    if (!g_st.f_get_mem_data || !g_st.f_get_mem_size || !sram_path) return -1;
    void *ptr = g_st.f_get_mem_data(RETRO_MEMORY_SAVE_RAM);
    size_t sz = g_st.f_get_mem_size(RETRO_MEMORY_SAVE_RAM);
    if (!ptr || sz == 0) return 0;
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.tmp", sram_path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -2;
    size_t n = fwrite(ptr, 1, sz, f);
    fclose(f);
    if (n != sz) { remove(tmp); return -3; }
    rename(tmp, sram_path);
    return (int)n;
}

/* Isolated Casual save-state save/load (includes rcheevos rc_client progress block!) */
int curator_ra_save_state(const char *state_path) {
    if (!g_st.f_ser_size || !g_st.f_ser || !state_path) return -1;
    size_t core_sz = g_st.f_ser_size();
    if (core_sz == 0) return -2;
    uint8_t *core_buf = (uint8_t *)malloc(core_sz);
    if (!core_buf) return -3;
    if (!g_st.f_ser(core_buf, core_sz)) { free(core_buf); return -4; }

    size_t rc_sz = (g_st.rc && g_st.ra_game_loaded) ? rc_client_progress_size(g_st.rc) : 0;
    uint8_t *rc_buf = rc_sz ? (uint8_t *)malloc(rc_sz) : NULL;
    if (rc_buf && rc_client_serialize_progress(g_st.rc, rc_buf) != RC_OK) {
        free(rc_buf); rc_buf = NULL; rc_sz = 0;
    }

    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.tmp", state_path);
    FILE *f = fopen(tmp, "wb");
    if (!f) { free(core_buf); free(rc_buf); return -5; }
    uint32_t hdr[3] = { 0x31534152u /* "RAS1" */, (uint32_t)core_sz, (uint32_t)rc_sz };
    fwrite(hdr, sizeof(uint32_t), 3, f);
    fwrite(core_buf, 1, core_sz, f);
    if (rc_buf && rc_sz) fwrite(rc_buf, 1, rc_sz, f);
    fclose(f);
    rename(tmp, state_path);
    free(core_buf);
    free(rc_buf);
    return 0;
}

int curator_ra_load_state(const char *state_path) {
    if (!g_st.f_unser || !state_path) return -1;
    FILE *f = fopen(state_path, "rb");
    if (!f) return -2;
    uint32_t hdr[3] = {0, 0, 0};
    if (fread(hdr, sizeof(uint32_t), 3, f) != 3 || hdr[0] != 0x31534152u) { fclose(f); return -3; }
    uint8_t *core_buf = (uint8_t *)malloc(hdr[1]);
    if (!core_buf || fread(core_buf, 1, hdr[1], f) != hdr[1]) { free(core_buf); fclose(f); return -4; }
    bool ok = g_st.f_unser(core_buf, hdr[1]);
    free(core_buf);
    if (ok && hdr[2] > 0 && g_st.rc && g_st.ra_game_loaded) {
        uint8_t *rc_buf = (uint8_t *)malloc(hdr[2]);
        if (rc_buf && fread(rc_buf, 1, hdr[2], f) == hdr[2]) {
            rc_client_deserialize_progress(g_st.rc, rc_buf);
        }
        free(rc_buf);
    }
    fclose(f);
    return ok ? 0 : -5;
}

int curator_ra_poll_event(int *out_type, uint32_t *out_ach_id, uint32_t *out_points,
                          char *out_title, size_t title_cap,
                          char *out_desc, size_t desc_cap,
                          char *out_badge, size_t badge_cap,
                          char *out_progress, size_t prog_cap) {
    if (g_st.ev_head == g_st.ev_tail) return 0;
    RaEventRecord *ev = &g_st.events[g_st.ev_head];
    g_st.ev_head = (g_st.ev_head + 1) % MAX_EVENTS;
    if (out_type) *out_type = ev->type;
    if (out_ach_id) *out_ach_id = ev->ach_id;
    if (out_points) *out_points = ev->points;
    if (out_title && title_cap) snprintf(out_title, title_cap, "%s", ev->title);
    if (out_desc && desc_cap) snprintf(out_desc, desc_cap, "%s", ev->desc);
    if (out_badge && badge_cap) snprintf(out_badge, badge_cap, "%s", ev->badge);
    if (out_progress && prog_cap) snprintf(out_progress, prog_cap, "%s", ev->progress);
    return 1;
}

void curator_ra_get_status(
    int *out_mem_ok,
    size_t *out_mem_bytes,
    int *out_hardcore,
    int *out_logged_in,
    int *out_game_loaded,
    uint32_t *out_game_id,
    uint32_t *out_total_ach,
    uint32_t *out_unlocked_ach,
    uint32_t *out_total_pts,
    uint32_t *out_unlocked_pts,
    double *out_sample_rate,
    double *out_fps,
    char *out_user_agent, size_t ua_cap,
    char *out_last_err, size_t err_cap
) {
    if (out_mem_ok) *out_mem_ok = g_st.mem_initialized;
    if (out_mem_bytes) *out_mem_bytes = g_st.mem_regions.total_size;
    if (out_hardcore) *out_hardcore = g_st.rc ? rc_client_get_hardcore_enabled(g_st.rc) : 0;
    if (out_logged_in) *out_logged_in = g_st.ra_logged_in;
    if (out_game_loaded) *out_game_loaded = g_st.ra_game_loaded;
    if (out_game_id) *out_game_id = g_st.ra_game_id;
    if (out_sample_rate) *out_sample_rate = g_st.sample_rate;
    if (out_fps) *out_fps = g_st.fps;
    if (out_last_err && err_cap) snprintf(out_last_err, err_cap, "%s", g_st.ra_last_error_msg);

    if (out_user_agent && ua_cap) {
        char clause[64] = "";
        if (g_st.rc) rc_client_get_user_agent_clause(g_st.rc, clause, sizeof(clause));
        snprintf(out_user_agent, ua_cap, "CuratorOS-Studio/7.3 (%s)", clause[0] ? clause : "rcheevos");
    }

    uint32_t tot_a = 0, unl_a = 0, tot_p = 0, unl_p = 0;
    if (g_st.rc && g_st.ra_game_loaded) {
        rc_client_user_game_summary_t sum;
        memset(&sum, 0, sizeof(sum));
        rc_client_get_user_game_summary(g_st.rc, &sum);
        tot_a = sum.num_promoted_achievements;
        unl_a = sum.num_unlocked_achievements;
        tot_p = sum.points_available;
        unl_p = sum.points_unlocked;
    }
    if (out_total_ach) *out_total_ach = tot_a;
    if (out_unlocked_ach) *out_unlocked_ach = unl_a;
    if (out_total_pts) *out_total_pts = tot_p;
    if (out_unlocked_pts) *out_unlocked_pts = unl_p;
}
