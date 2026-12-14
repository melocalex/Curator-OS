/*
 * tools/curator_ra_proxy.c — Transparent Libretro Proxy Core with Official rcheevos 12.5
 *                            + Real-Time RGB565 In-Game Achievement Pop-Up Overlay
 *
 * Works identically on:
 *   - Physical R36HD (MIPS32r2 Linux 4.4.186 -> /mnt/sdcard/cubegm/cores/curator_ra_proxy_libretro.so)
 *   - macOS arm64 Studio test host          -> build/curator_ra_proxy_libretro.dylib
 *
 * How it works:
 *   1. picoarch loads curator_ra_proxy_libretro.so as a normal Libretro core.
 *   2. Proxy reads /mnt/sdcard/frogui/curator/ra_launch.cfg (or $CURATOR_RA_CFG) and dlopen()s
 *      the real Libretro core (fceumm, snes9x-Z, gambatte, mgba, genesis_plus_gx, picodrive).
 *   3. All audio, input, hotkeys, save states, SRAM, and picoarch menus pass through untouched!
 *   4. Official MIT rcheevos 12.5 (rc_client + rc_libretro) binds to the core's real emulated RAM,
 *      loads the offline-cached official achievement set from /mnt/sdcard/frogui/curator/ra_cache/<id>.json,
 *      evaluates conditions every frame in STRICT CASUAL MODE (h=0), draws crisp RGB565 achievement
 *      pop-up banners directly into the game framebuffer, and atomically journals unlocks into
 *      /mnt/sdcard/frogui/curator/ra_pending_awards.tsv with SHA-256 integrity checksums for later
 *      official synchronization via R36HD Studio on Mac!
 */
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#include "libretro.h"
#include "rc_client.h"
#include "rc_consoles.h"
#include "rc_libretro.h"
#include "curator_couch_llm.h"

/* ---- Compact Pure-C99 SHA-256 (for atomic journal row checksum matching ra_service.py!) ---- */
static const uint32_t SHA_K[64] = {
    0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
    0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
    0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
    0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
    0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
    0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
    0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
    0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
};

static inline uint32_t sha_rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32u - n)); }

static void sha256_hex(const uint8_t *msg, size_t len, char out_hex[65]) {
    uint32_t h[8] = {
        0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
        0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u
    };
    size_t bit_len = len * 8u;
    size_t padded = ((len + 9u + 63u) / 64u) * 64u;
    uint8_t *buf = (uint8_t *)calloc(1, padded);
    if (!buf) { out_hex[0] = '\0'; return; }
    memcpy(buf, msg, len);
    buf[len] = 0x80u;
    for (int i = 0; i < 8; i++) buf[padded - 1 - i] = (uint8_t)((bit_len >> (i * 8)) & 0xFFu);

    for (size_t off = 0; off < padded; off += 64u) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) {
            const uint8_t *p = buf + off + i * 4;
            w[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
        }
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = sha_rotr(w[i-15], 7) ^ sha_rotr(w[i-15], 18) ^ (w[i-15] >> 3);
            uint32_t s1 = sha_rotr(w[i-2], 17) ^ sha_rotr(w[i-2], 19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=h[0], b=h[1], c=h[2], d=h[3], e=h[4], f=h[5], g=h[6], hh=h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = sha_rotr(e, 6) ^ sha_rotr(e, 11) ^ sha_rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = hh + S1 + ch + SHA_K[i] + w[i];
            uint32_t S0 = sha_rotr(a, 2) ^ sha_rotr(a, 13) ^ sha_rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
    }
    free(buf);
    for (int i = 0; i < 8; i++) snprintf(out_hex + i * 8, 9, "%08x", h[i]);
    out_hex[64] = '\0';
}

/* ---- Crisp Built-in 5x7 ASCII Bitmap Font for Zero-Dependency In-Game RGB565 Overlay ---- */
static const uint8_t FONT5X7[96][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' */ {0x00,0x00,0x5F,0x00,0x00}, /* ! */
    {0x00,0x07,0x00,0x07,0x00}, /* " */   {0x14,0x7F,0x14,0x7F,0x14}, /* # */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* $ */   {0x23,0x13,0x08,0x64,0x62}, /* % */
    {0x36,0x49,0x55,0x22,0x50}, /* & */   {0x00,0x05,0x03,0x00,0x00}, /* ' */
    {0x00,0x1C,0x22,0x41,0x00}, /* ( */   {0x00,0x41,0x22,0x1C,0x00}, /* ) */
    {0x14,0x08,0x3E,0x08,0x14}, /* * */   {0x08,0x08,0x3E,0x08,0x08}, /* + */
    {0x00,0x50,0x30,0x00,0x00}, /* , */   {0x08,0x08,0x08,0x08,0x08}, /* - */
    {0x00,0x60,0x60,0x00,0x00}, /* . */   {0x20,0x10,0x08,0x04,0x02}, /* / */
    {0x3E,0x51,0x49,0x45,0x3E}, /* 0 */   {0x00,0x42,0x7F,0x40,0x00}, /* 1 */
    {0x42,0x61,0x51,0x49,0x46}, /* 2 */   {0x21,0x41,0x45,0x4B,0x31}, /* 3 */
    {0x18,0x14,0x12,0x7F,0x10}, /* 4 */   {0x27,0x45,0x45,0x45,0x39}, /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30}, /* 6 */   {0x01,0x71,0x09,0x05,0x03}, /* 7 */
    {0x36,0x49,0x49,0x49,0x36}, /* 8 */   {0x06,0x49,0x49,0x29,0x1E}, /* 9 */
    {0x00,0x36,0x36,0x00,0x00}, /* : */   {0x00,0x56,0x36,0x00,0x00}, /* ; */
    {0x08,0x14,0x22,0x41,0x00}, /* < */   {0x14,0x14,0x14,0x14,0x14}, /* = */
    {0x00,0x41,0x22,0x14,0x08}, /* > */   {0x02,0x01,0x51,0x09,0x06}, /* ? */
    {0x32,0x49,0x79,0x41,0x3E}, /* @ */   {0x7E,0x11,0x11,0x11,0x7E}, /* A */
    {0x7F,0x49,0x49,0x49,0x36}, /* B */   {0x3E,0x41,0x41,0x41,0x22}, /* C */
    {0x7F,0x41,0x41,0x22,0x1C}, /* D */   {0x7F,0x49,0x49,0x49,0x41}, /* E */
    {0x7F,0x09,0x09,0x09,0x01}, /* F */   {0x3E,0x41,0x49,0x49,0x7A}, /* G */
    {0x7F,0x08,0x08,0x08,0x7F}, /* H */   {0x00,0x41,0x7F,0x41,0x00}, /* I */
    {0x20,0x40,0x41,0x3F,0x01}, /* J */   {0x7F,0x08,0x14,0x22,0x41}, /* K */
    {0x7F,0x40,0x40,0x40,0x40}, /* L */   {0x7F,0x02,0x0C,0x02,0x7F}, /* M */
    {0x7F,0x04,0x08,0x10,0x7F}, /* N */   {0x3E,0x41,0x41,0x41,0x3E}, /* O */
    {0x7F,0x09,0x09,0x09,0x06}, /* P */   {0x3E,0x41,0x51,0x21,0x5E}, /* Q */
    {0x7F,0x09,0x19,0x29,0x46}, /* R */   {0x46,0x49,0x49,0x49,0x31}, /* S */
    {0x01,0x01,0x7F,0x01,0x01}, /* T */   {0x3F,0x40,0x40,0x40,0x3F}, /* U */
    {0x1F,0x20,0x40,0x20,0x1F}, /* V */   {0x3F,0x40,0x38,0x40,0x3F}, /* W */
    {0x63,0x14,0x08,0x14,0x63}, /* X */   {0x07,0x08,0x70,0x08,0x07}, /* Y */
    {0x61,0x51,0x49,0x45,0x43}, /* Z */   {0x00,0x7F,0x41,0x41,0x00}, /* [ */
    {0x02,0x04,0x08,0x10,0x20}, /* \ */   {0x00,0x41,0x41,0x7F,0x00}, /* ] */
    {0x04,0x02,0x01,0x02,0x04}, /* ^ */   {0x40,0x40,0x40,0x40,0x40}, /* _ */
    {0x00,0x01,0x02,0x04,0x00}, /* ` */   {0x20,0x54,0x54,0x54,0x78}, /* a */
    {0x7F,0x48,0x44,0x44,0x38}, /* b */   {0x38,0x44,0x44,0x44,0x20}, /* c */
    {0x38,0x44,0x44,0x48,0x7F}, /* d */   {0x38,0x54,0x54,0x54,0x18}, /* e */
    {0x08,0x7E,0x09,0x01,0x02}, /* f */   {0x0C,0x52,0x52,0x52,0x3E}, /* g */
    {0x7F,0x08,0x04,0x04,0x78}, /* h */   {0x00,0x44,0x7D,0x40,0x00}, /* i */
    {0x20,0x40,0x44,0x3D,0x00}, /* j */   {0x7F,0x10,0x28,0x44,0x00}, /* k */
    {0x00,0x41,0x7F,0x40,0x00}, /* l */   {0x7C,0x04,0x18,0x04,0x78}, /* m */
    {0x7C,0x08,0x04,0x04,0x78}, /* n */   {0x38,0x44,0x44,0x44,0x38}, /* o */
    {0x7C,0x14,0x14,0x14,0x08}, /* p */   {0x08,0x14,0x14,0x18,0x7C}, /* q */
    {0x7C,0x08,0x04,0x04,0x08}, /* r */   {0x48,0x54,0x54,0x54,0x20}, /* s */
    {0x04,0x3F,0x44,0x40,0x20}, /* t */   {0x3C,0x40,0x40,0x20,0x7C}, /* u */
    {0x1C,0x20,0x40,0x20,0x1C}, /* v */   {0x3C,0x40,0x30,0x40,0x3C}, /* w */
    {0x44,0x28,0x10,0x28,0x44}, /* x */   {0x0C,0x50,0x50,0x50,0x3C}, /* y */
    {0x44,0x64,0x54,0x4C,0x44}, /* z */   {0x00,0x08,0x36,0x41,0x00}, /* { */
    {0x00,0x00,0x7F,0x00,0x00}, /* | */   {0x00,0x41,0x36,0x08,0x00}, /* } */
    {0x10,0x08,0x08,0x10,0x08}, /* ~ */   {0x00,0x00,0x00,0x00,0x00}
};

/* 10x10 Golden Trophy Icon Bitmap */
static const uint16_t TROPHY_ICON[10] = {
    0x03FC, /* 001111111100 */
    0x07FE, /* 011111111110 */
    0x0666, /* 011001100110 */
    0x03FC, /* 001111111100 */
    0x01F8, /* 000111111000 */
    0x00F0, /* 000011110000 */
    0x0060, /* 000001100000 */
    0x0060, /* 000001100000 */
    0x01F8, /* 000111111000 */
    0x03FC, /* 001111111100 */
};

/* 10x12 Friendly Couch Speech-Bubble Icon Bitmap */
static const uint16_t SPEECH_ICON[10] = {
    0x03FC, /* 001111111100 */
    0x07FE, /* 011111111110 */
    0x0FFF, /* 111111111111 */
    0x0D6B, /* 110101101011 (three friendly dots) */
    0x0FFF, /* 111111111111 */
    0x07FE, /* 011111111110 */
    0x03FC, /* 001111111100 */
    0x0380, /* 001110000000 (bubble tail) */
    0x0600, /* 011000000000 */
    0x0400, /* 010000000000 */
};

/* Map common UTF-8 Latin accents to clean ASCII for crisp 5x7 pixel font rendering */
static void sanitize_toast_ascii(const char *src, char *dst, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 1 < cap; ) {
        unsigned char c = (unsigned char)src[i];
        if (c < 0x80) {
            dst[j++] = (c >= 32 && c < 127) ? (char)c : ' ';
            i++;
        } else if (c == 0xC3 && src[i+1]) {
            unsigned char n = (unsigned char)src[i+1];
            char rep = '?';
            if (n>=0x80 && n<=0x85) rep='A'; else if (n>=0xA0 && n<=0xA5) rep='a';
            else if (n==0x87) rep='C'; else if (n==0xA7) rep='c';
            else if (n>=0x88 && n<=0x8B) rep='E'; else if (n>=0xA8 && n<=0xAB) rep='e';
            else if (n>=0x8C && n<=0x8F) rep='I'; else if (n>=0xAC && n<=0xAF) rep='i';
            else if (n==0x91) rep='N'; else if (n==0xB1) rep='n';
            else if (n>=0x92 && n<=0x96) rep='O'; else if (n>=0xB2 && n<=0xB6) rep='o';
            else if (n>=0x99 && n<=0x9C) rep='U'; else if (n>=0xB9 && n<=0xBC) rep='u';
            dst[j++] = rep;
            i += 2;
        } else if (c == 0xC2 && (unsigned char)src[i+1] == 0xB7) {
            dst[j++] = '-';
            i += 2;
        } else {
            i++;
        }
    }
    dst[j] = '\0';
}

/* ---- Dynamic Real Core Function Table ---- */
typedef void (*f_void)(void);
typedef unsigned (*f_u_void)(void);
typedef void (*f_sysinfo)(struct retro_system_info *);
typedef void (*f_avinfo)(struct retro_system_av_info *);
typedef void (*f_set_env)(retro_environment_t);
typedef void (*f_set_vid)(retro_video_refresh_t);
typedef void (*f_set_aud)(retro_audio_sample_t);
typedef void (*f_set_audb)(retro_audio_sample_batch_t);
typedef void (*f_set_inpp)(retro_input_poll_t);
typedef void (*f_set_inps)(retro_input_state_t);
typedef void (*f_set_port)(unsigned, unsigned);
typedef size_t (*f_sersz)(void);
typedef bool (*f_ser)(void *, size_t);
typedef bool (*f_unser)(const void *, size_t);
typedef void (*f_cheat_set)(unsigned, bool, const char *);
typedef bool (*f_load)(const struct retro_game_info *);
typedef bool (*f_load_sp)(unsigned, const struct retro_game_info *, size_t);
typedef void *(*f_mem_data)(unsigned);
typedef size_t (*f_mem_size)(unsigned);

#define TOAST_QUEUE_MAX 16
typedef struct {
    char header[48];
    char title[192];
    int  frames_left;
    int  frames_total;
    int  is_unlock; /* 2=Couch Friend AI bubble, 1=gold trophy unlock, 0=teal info/progress */
} ToastItem;

typedef struct {
    /* Launch config from /mnt/sdcard/frogui/curator/ra_launch.cfg */
    char     real_core_path[512];
    char     patch_path[512];
    char     journal_path[512];
    char     ra_hash[40];
    uint32_t console_id;
    uint32_t ra_game_id;
    int      lang_pt;
    char     core_short[64];

    /* Couch Friend On-Device PLE TinyLM config & async worker state */
    int      couch_mode;         /* 0=Off, 1=Discreto, 2=Companheiro */
    char     couch_model_path[512];
    char     couch_tok_path[512];
    char     game_title[64];
    char     game_plat[24];
    char     game_hint[112];

    /* Background next-game suggestion precomputed silently WHILE PLAYING (zero lag on next boot!) */
    int      cur_gi;
    int      next_gi;
    char     next_title[64];
    char     next_plat[24];
    char     next_hint[112];
    char     next_rec_path[512];
    int      next_rec_sent;

    pthread_mutex_t toast_mtx;
    int             toast_mtx_init;

    pthread_t       couch_thr;
    pthread_mutex_t couch_mtx;
    pthread_cond_t  couch_cond;
    int             couch_running;
    int             couch_stop;
    int             couch_req_pending;
    int             couch_req_is_next; /* 1 = silent background save to next_rec_path, 0 = in-game toast */
    char            couch_req_prompt[320];
    uint32_t        couch_req_seed;

    /* Live RAM-Sense Rich Presence monitor state (1 Hz) */
    uint32_t        frame_count;
    int             couch_start_sent;
    uint32_t        couch_last_msg_frame;
    uint32_t        couch_last_zone_frame;
    uint32_t        couch_last_boss_frame;
    uint32_t        couch_last_life_frame;
    uint32_t        couch_last_ach_frame;
    int             couch_quiet_used_hint;
    int             rp_in_boss;
    int             rp_in_low_life;
    char            rp_last_raw[128];
    char            rp_last_zone[64];

    /* Real core dynamic library & symbols */
    void       *dl;
    f_void      init, deinit, reset, run, unload_game, cheat_reset;
    f_u_void    api_version, get_region;
    f_sysinfo   get_system_info;
    f_avinfo    get_system_av_info;
    f_set_env   set_env;
    f_set_vid   set_vid;
    f_set_aud   set_aud;
    f_set_audb  set_audb;
    f_set_inpp  set_inpp;
    f_set_inps  set_inps;
    f_set_port  set_port;
    f_sersz     ser_size;
    f_ser       ser;
    f_unser     unser;
    f_cheat_set cheat_set;
    f_load      load_game;
    f_load_sp   load_game_special;
    f_mem_data  get_mem_data;
    f_mem_size  get_mem_size;

    /* Frontend (picoarch) callbacks */
    retro_environment_t       fe_env;
    retro_video_refresh_t     fe_vid;
    retro_audio_sample_t      fe_aud;
    retro_audio_sample_batch_t fe_audb;
    retro_input_poll_t        fe_inpp;
    retro_input_state_t       fe_inps;

    int pixel_format;

    /* Captured core memory maps */
    struct retro_memory_descriptor *mmap_descs;
    unsigned                        mmap_count;
    struct retro_memory_map         mmap_struct;
    int                             has_mmap;

    /* Official rcheevos 12.5 runtime */
    rc_client_t                  *rc;
    rc_libretro_memory_regions_t  mem_regions;
    int                           mem_ready;
    int                           ra_loaded;
    char                         *patch_json_buf;
    size_t                        patch_json_len;

    /* Scratch video buffer for non-destructive RGB565/XRGB8888 overlay compositing */
    uint8_t *ov_buf;
    size_t   ov_cap;

    /* Toast queue */
    ToastItem toasts[TOAST_QUEUE_MAX];
    int       t_head;
    int       t_tail;
} ProxyState;

static ProxyState g_px;

static void toast_mtx_ensure(void) {
    if (!g_px.toast_mtx_init) {
        pthread_mutex_init(&g_px.toast_mtx, NULL);
        g_px.toast_mtx_init = 1;
    }
}

static void toast_push(const char *hdr, const char *title, int frames, int is_unlock) {
    toast_mtx_ensure();
    pthread_mutex_lock(&g_px.toast_mtx);
    int next = (g_px.t_tail + 1) % TOAST_QUEUE_MAX;
    if (next != g_px.t_head) {
        ToastItem *ti = &g_px.toasts[g_px.t_tail];
        sanitize_toast_ascii(hdr, ti->header, sizeof(ti->header));
        sanitize_toast_ascii(title, ti->title, sizeof(ti->title));
        ti->frames_left = frames;
        ti->frames_total = frames;
        ti->is_unlock = is_unlock;
        g_px.t_tail = next;
    }
    pthread_mutex_unlock(&g_px.toast_mtx);
}

/* ---- Background Zero-CPU Fable Pack Worker (0 ms Gameplay Stall, 0 L1 Cache Thrash!) ---- */
static void *couch_worker_main(void *arg) {
    (void)arg;
    (void)setpriority(PRIO_PROCESS, 0, 19); /* Lowest CPU priority so 60 FPS emulation core NEVER lags */

    /* During live 60 FPS gameplay on single-core MIPS 74Kc, use ONLY the instant <0.05ms
     * curator_fable_pack.bin lookup (0 neural net weights, 0 MB scratch RAM, 0 cache eviction!).
     * Full 8.38M TinyLM neural inference stays strictly in Curator OS Menu / AI Studio. */
    CouchLLM llm;
    if (couch_fbl_init_only(&llm, g_px.couch_model_path) != 0) {
        return NULL;
    }

    for (;;) {
        char prompt[320];
        uint32_t seed = 0;
        int is_next = 0;

        pthread_mutex_lock(&g_px.couch_mtx);
        while (!g_px.couch_req_pending && !g_px.couch_stop) {
            pthread_cond_wait(&g_px.couch_cond, &g_px.couch_mtx);
        }
        if (g_px.couch_stop) {
            pthread_mutex_unlock(&g_px.couch_mtx);
            break;
        }
        snprintf(prompt, sizeof(prompt), "%s", g_px.couch_req_prompt);
        seed = g_px.couch_req_seed;
        is_next = g_px.couch_req_is_next;
        g_px.couch_req_pending = 0;
        g_px.couch_req_is_next = 0;
        pthread_mutex_unlock(&g_px.couch_mtx);

        char reply[160];
        int n = couch_fbl_lookup_only(&llm, prompt, reply, sizeof(reply), seed);
        if (n >= 8) {
            if (is_next && g_px.next_rec_path[0] && g_px.next_gi >= 0) {
                /* Atomically persist pre-baked Next-Game AI pitch for instant 0.1ms Home boot! */
                char tmp_p[528];
                snprintf(tmp_p, sizeof(tmp_p), "%s.tmp", g_px.next_rec_path);
                FILE *nf = fopen(tmp_p, "w");
                if (nf) {
                    fprintf(nf, "last_gi=%d\nnext_gi=%d\nlang=%s\npitch=%s\n",
                            g_px.cur_gi, g_px.next_gi, g_px.lang_pt ? "pt" : "en", reply);
                    fflush(nf);
                    fsync(fileno(nf));
                    fclose(nf);
                    rename(tmp_p, g_px.next_rec_path);
                }
            } else {
                toast_push(g_px.lang_pt ? "COPILOTO" : "CO-PILOT", reply, 300, 2);
            }
        }
    }

    couch_llm_free(&llm);
    return NULL;
}

static void couch_request_comment(const char *ev_tag, const char *detail) {
    if (!g_px.couch_running || g_px.couch_mode <= 0) return;
    char prompt[320];
    const char *lang_t = g_px.lang_pt ? "<PT>" : "<EN>";
    const char *title  = g_px.game_title[0] ? g_px.game_title : "Retro Game";
    const char *plat   = g_px.game_plat[0]  ? g_px.game_plat  : "RETRO";

    char plat_up[24];
    const char *praw = g_px.game_plat[0] ? g_px.game_plat : "RETRO";
    size_t pi = 0;
    for (; praw[pi] && pi + 1 < sizeof(plat_up); pi++) plat_up[pi] = (char)toupper((unsigned char)praw[pi]);
    plat_up[pi] = '\0';

    if (detail && detail[0]) {
        snprintf(prompt, sizeof(prompt), "%s %.40s | %.16s | %s | %.72s <OUT>",
                 lang_t, title, plat_up, ev_tag, detail);
    } else {
        snprintf(prompt, sizeof(prompt), "%s %.40s | %.16s | %s <OUT>",
                 lang_t, title, plat_up, ev_tag);
    }

    pthread_mutex_lock(&g_px.couch_mtx);
    if (!g_px.couch_stop) {
        snprintf(g_px.couch_req_prompt, sizeof(g_px.couch_req_prompt), "%s", prompt);
        g_px.couch_req_seed = (uint32_t)time(NULL) ^ (g_px.frame_count * 2654435761u) ^ 0xA511E9B3u;
        g_px.couch_req_is_next = 0;
        g_px.couch_req_pending = 1;
        pthread_cond_signal(&g_px.couch_cond);
    }
    pthread_mutex_unlock(&g_px.couch_mtx);
    g_px.couch_last_msg_frame = g_px.frame_count;
}

static void couch_precompute_next_game(void) {
    if (!g_px.couch_running || g_px.next_gi < 0 || !g_px.next_title[0] || !g_px.next_rec_path[0]) return;
    char plat_up[24];
    const char *praw = g_px.next_plat[0] ? g_px.next_plat : "RETRO";
    size_t pi = 0;
    for (; praw[pi] && pi + 1 < sizeof(plat_up); pi++) plat_up[pi] = (char)toupper((unsigned char)praw[pi]);
    plat_up[pi] = '\0';

    char prompt[320];
    const char *lang_t = g_px.lang_pt ? "<PT>" : "<EN>";
    snprintf(prompt, sizeof(prompt), "%s %.48s | %.12s | <START> <OUT>",
             lang_t, g_px.next_title, plat_up);

    pthread_mutex_lock(&g_px.couch_mtx);
    if (!g_px.couch_stop && !g_px.couch_req_pending) {
        snprintf(g_px.couch_req_prompt, sizeof(g_px.couch_req_prompt), "%s", prompt);
        g_px.couch_req_seed = (uint32_t)time(NULL) ^ ((uint32_t)g_px.next_gi * 2654435761u) ^ 0x517CC1B7u;
        g_px.couch_req_is_next = 1;
        g_px.couch_req_pending = 1;
        pthread_cond_signal(&g_px.couch_cond);
        g_px.next_rec_sent = 1;
    }
    pthread_mutex_unlock(&g_px.couch_mtx);
}

static void proxy_start_couch_friend(void) {
    if (g_px.couch_running || g_px.couch_mode <= 0) return;
    if (!g_px.couch_model_path[0])
        snprintf(g_px.couch_model_path, sizeof(g_px.couch_model_path), "/mnt/sdcard/frogui/curator/curator_couch_llm.bin");
    if (!g_px.couch_tok_path[0])
        snprintf(g_px.couch_tok_path, sizeof(g_px.couch_tok_path), "/mnt/sdcard/frogui/curator/curator_couch_tok.bin");
    if (access(g_px.couch_model_path, R_OK) != 0 || access(g_px.couch_tok_path, R_OK) != 0) return;

    toast_mtx_ensure();
    pthread_mutex_init(&g_px.couch_mtx, NULL);
    pthread_cond_init(&g_px.couch_cond, NULL);
    g_px.couch_stop = 0;
    g_px.couch_req_pending = 0;
    if (pthread_create(&g_px.couch_thr, NULL, couch_worker_main, NULL) == 0) {
        g_px.couch_running = 1;
    } else {
        pthread_cond_destroy(&g_px.couch_cond);
        pthread_mutex_destroy(&g_px.couch_mtx);
    }
}

static void proxy_stop_couch_friend(void) {
    if (!g_px.couch_running) return;
    pthread_mutex_lock(&g_px.couch_mtx);
    g_px.couch_stop = 1;
    pthread_cond_signal(&g_px.couch_cond);
    pthread_mutex_unlock(&g_px.couch_mtx);
    pthread_join(g_px.couch_thr, NULL);
    pthread_cond_destroy(&g_px.couch_cond);
    pthread_mutex_destroy(&g_px.couch_mtx);
    g_px.couch_running = 0;
}

static int ci_contains(const char *hay, const char *ndl) {
    if (!hay || !ndl || !ndl[0]) return 0;
    size_t nl = strlen(ndl);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)ndl[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static void couch_tick_1hz(void) {
    if (!g_px.couch_running || g_px.couch_mode <= 0) return;

    /* 1. Warm session intro ~4 seconds after game boot */
    if (!g_px.couch_start_sent && g_px.frame_count >= 240u) {
        g_px.couch_start_sent = 1;
        couch_request_comment("<START>", NULL);
        return;
    }
    if (!g_px.couch_start_sent) return;

    /* 1b. ~10 seconds into gameplay, silently precompute next-game AI pitch on background thread! */
    if (!g_px.next_rec_sent && g_px.frame_count >= 600u && g_px.next_gi >= 0) {
        couch_precompute_next_game();
    }

    /* Respect global quiet gap between consecutive comments */
    uint32_t min_gap = (g_px.couch_mode >= 2) ? (35u * 60u) : (75u * 60u);
    int can_talk_normal = (g_px.frame_count - g_px.couch_last_msg_frame >= min_gap);

    /* 2. Live RichPresencePatch RAM-Sense (2,508 / 2,683 games!) */
    if (g_px.rc && g_px.ra_loaded && rc_client_has_rich_presence(g_px.rc)) {
        char rp[128];
        size_t rlen = rc_client_get_rich_presence_message(g_px.rc, rp, sizeof(rp));
        if (rlen > 0 && strcmp(rp, g_px.rp_last_raw) != 0) {
            snprintf(g_px.rp_last_raw, sizeof(g_px.rp_last_raw), "%s", rp);

            int is_menu = (ci_contains(rp, "title screen") || ci_contains(rp, "main menu") ||
                           ci_contains(rp, "select screen") || ci_contains(rp, "loading") ||
                           ci_contains(rp, "demo mode") || ci_contains(rp, "attract"));

            if (!is_menu) {
                /* LAST LIFE / CRITICAL HP detection */
                int low_life = (ci_contains(rp, "1 life") || ci_contains(rp, "lives: 1") ||
                                ci_contains(rp, "lives 1") || ci_contains(rp, "last life") ||
                                ci_contains(rp, "0 rings") || ci_contains(rp, "1up") ||
                                ci_contains(rp, "critical hp"));
                if (low_life && !g_px.rp_in_low_life &&
                    (g_px.frame_count - g_px.couch_last_life_frame >= 60u * 60u)) {
                    g_px.rp_in_low_life = 1;
                    g_px.couch_last_life_frame = g_px.frame_count;
                    couch_request_comment("<LIFE>", rp);
                    return;
                }
                if (!low_life) g_px.rp_in_low_life = 0;

                /* BOSS BATTLE detection */
                int in_boss = (ci_contains(rp, "boss") || ci_contains(rp, "fighting ") ||
                               ci_contains(rp, "battle vs") || ci_contains(rp, "bowser") ||
                               ci_contains(rp, "ridley") || ci_contains(rp, "kraid") ||
                               ci_contains(rp, "robotnik") || ci_contains(rp, "dr. wily"));
                if (in_boss && !g_px.rp_in_boss &&
                    (g_px.frame_count - g_px.couch_last_boss_frame >= 60u * 60u)) {
                    g_px.rp_in_boss = 1;
                    g_px.couch_last_boss_frame = g_px.frame_count;
                    couch_request_comment("<BOSS>", rp);
                    return;
                }
                if (!in_boss) g_px.rp_in_boss = 0;

                /* STAGE / ZONE transition detection */
                char zshort[48];
                size_t zl = 0;
                for (size_t i = 0; rp[i] && zl + 1 < sizeof(zshort); i++) {
                    if (rp[i] == '|' || rp[i] == '(' || rp[i] == '[' || rp[i] == ';') break;
                    zshort[zl++] = rp[i];
                }
                while (zl > 0 && (zshort[zl - 1] == ' ' || zshort[zl - 1] == '-')) zl--;
                zshort[zl] = '\0';

                uint32_t zone_cd = (g_px.couch_mode >= 2) ? (75u * 60u) : (150u * 60u);
                if (zl >= 4 && can_talk_normal &&
                    strncmp(zshort, g_px.rp_last_zone, 18) != 0 &&
                    (g_px.frame_count - g_px.couch_last_zone_frame >= zone_cd)) {
                    int had_prev_zone = (g_px.rp_last_zone[0] != '\0');
                    snprintf(g_px.rp_last_zone, sizeof(g_px.rp_last_zone), "%s", zshort);
                    if (had_prev_zone) {
                        g_px.couch_last_zone_frame = g_px.frame_count;
                        couch_request_comment("<ZONE>", zshort);
                        return;
                    }
                }
            }
        }
    }

    /* 3. Quiet companionship check (never intrusive: every 3.5 min in Active / 6 min in Discreto) */
    uint32_t quiet_cd = (g_px.couch_mode >= 2) ? (210u * 60u) : (360u * 60u);
    if (g_px.frame_count - g_px.couch_last_msg_frame >= quiet_cd) {
        couch_request_comment("<QUIET>", NULL);
    }
}

static void proxy_load_launch_cfg(void) {
    const char *cfg_path = getenv("CURATOR_RA_CFG");
    if (!cfg_path || !cfg_path[0]) cfg_path = "/mnt/sdcard/frogui/curator/ra_launch.cfg";
    FILE *f = fopen(cfg_path, "r");
    if (!f) return;
    char line[600];
    g_px.cur_gi = -1;
    g_px.next_gi = -1;
    while (fgets(line, sizeof(line), f)) {
        char *nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *v = eq + 1;
        if      (strcmp(line, "real_core") == 0)    snprintf(g_px.real_core_path, sizeof(g_px.real_core_path), "%s", v);
        else if (strcmp(line, "patch_path") == 0)   snprintf(g_px.patch_path, sizeof(g_px.patch_path), "%s", v);
        else if (strcmp(line, "journal_path") == 0) snprintf(g_px.journal_path, sizeof(g_px.journal_path), "%s", v);
        else if (strcmp(line, "ra_hash") == 0)      snprintf(g_px.ra_hash, sizeof(g_px.ra_hash), "%s", v);
        else if (strcmp(line, "console_id") == 0)   g_px.console_id = (uint32_t)strtoul(v, NULL, 10);
        else if (strcmp(line, "ra_game_id") == 0)   g_px.ra_game_id = (uint32_t)strtoul(v, NULL, 10);
        else if (strcmp(line, "lang") == 0)         g_px.lang_pt = (strcmp(v, "pt") == 0 || strcmp(v, "1") == 0) ? 1 : 0;
        else if (strcmp(line, "couch_mode") == 0)   g_px.couch_mode = atoi(v);
        else if (strcmp(line, "couch_model") == 0)  snprintf(g_px.couch_model_path, sizeof(g_px.couch_model_path), "%s", v);
        else if (strcmp(line, "couch_tok") == 0)    snprintf(g_px.couch_tok_path, sizeof(g_px.couch_tok_path), "%s", v);
        else if (strcmp(line, "game_title") == 0)   snprintf(g_px.game_title, sizeof(g_px.game_title), "%s", v);
        else if (strcmp(line, "game_plat") == 0)    snprintf(g_px.game_plat, sizeof(g_px.game_plat), "%s", v);
        else if (strcmp(line, "game_hint") == 0)    snprintf(g_px.game_hint, sizeof(g_px.game_hint), "%s", v);
        else if (strcmp(line, "cur_gi") == 0)       g_px.cur_gi = atoi(v);
        else if (strcmp(line, "next_gi") == 0)      g_px.next_gi = atoi(v);
        else if (strcmp(line, "next_title") == 0)   snprintf(g_px.next_title, sizeof(g_px.next_title), "%s", v);
        else if (strcmp(line, "next_plat") == 0)    snprintf(g_px.next_plat, sizeof(g_px.next_plat), "%s", v);
        else if (strcmp(line, "next_hint") == 0)    snprintf(g_px.next_hint, sizeof(g_px.next_hint), "%s", v);
        else if (strcmp(line, "next_rec_path") == 0) snprintf(g_px.next_rec_path, sizeof(g_px.next_rec_path), "%s", v);
    }
    fclose(f);

    if (!g_px.journal_path[0])
        snprintf(g_px.journal_path, sizeof(g_px.journal_path), "/mnt/sdcard/frogui/curator/ra_pending_awards.tsv");

    const char *slash = strrchr(g_px.real_core_path, '/');
    snprintf(g_px.core_short, sizeof(g_px.core_short), "%s", slash ? (slash + 1) : g_px.real_core_path);
    char *dot = strstr(g_px.core_short, "_libretro");
    if (dot) *dot = '\0';
}

/* ---- Crash-Safe Atomic LOCAL_PENDING Casual Unlock Journal (matches ra_service.py!) ---- */
static void journal_record_unlock(uint32_t ach_id) {
    if (!g_px.journal_path[0] || g_px.ra_game_id == 0 || ach_id == 0) return;

    /* Avoid duplicate entries in existing file */
    char needle[48];
    snprintf(needle, sizeof(needle), "\t%u\t%u\t", (unsigned)g_px.ra_game_id, (unsigned)ach_id);
    int exists_already = 0;
    int has_header = 0;
    FILE *rf = fopen(g_px.journal_path, "r");
    if (rf) {
        char buf[512];
        while (fgets(buf, sizeof(buf), rf)) {
            if (strncmp(buf, "event_id\t", 9) == 0) has_header = 1;
            if (strstr(buf, needle) != NULL) { exists_already = 1; break; }
        }
        fclose(rf);
    }
    if (exists_already) return;

    long now_ts = (long)time(NULL);
    char id_in[128], id_hex[65], ev_id[13];
    snprintf(id_in, sizeof(id_in), "%u:%u:%s:%ld", (unsigned)g_px.ra_game_id, (unsigned)ach_id, g_px.ra_hash, now_ts);
    sha256_hex((const uint8_t *)id_in, strlen(id_in), id_hex);
    memcpy(ev_id, id_hex, 12); ev_id[12] = '\0';

    char cs_in[256], cs_hex[65], csum[17];
    snprintf(cs_in, sizeof(cs_in), "%s|%u|%u|%s|%s|%ld",
             ev_id, (unsigned)g_px.ra_game_id, (unsigned)ach_id, g_px.ra_hash, g_px.core_short, now_ts);
    sha256_hex((const uint8_t *)cs_in, strlen(cs_in), cs_hex);
    memcpy(csum, cs_hex, 16); csum[16] = '\0';

    FILE *af = fopen(g_px.journal_path, "a");
    if (!af) return;
    if (!has_header) {
        fprintf(af, "event_id\tra_game_id\tach_id\trom_hash\tcore_name\tlocal_timestamp\tstatus\tchecksum\tnote\n");
    }
    fprintf(af, "%s\t%u\t%u\t%s\t%s\t%ld\tLOCAL_PENDING\t%s\tEarned offline on R36HD Casual mode; awaiting Mac Studio sync.\n",
            ev_id, (unsigned)g_px.ra_game_id, (unsigned)ach_id, g_px.ra_hash, g_px.core_short, now_ts, csum);
    fflush(af);
    fsync(fileno(af));
    fclose(af);
}

/* ---- Official rcheevos 12.5 Offline Callbacks ---- */
static void px_core_mem_info(uint32_t id, rc_libretro_core_memory_info_t *info) {
    memset(info, 0, sizeof(*info));
    if (!g_px.get_mem_data || !g_px.get_mem_size) return;
    info->data = (uint8_t *)g_px.get_mem_data(id);
    info->size = g_px.get_mem_size(id);
}

static uint32_t px_read_memory(uint32_t address, uint8_t *buffer, uint32_t num_bytes, rc_client_t *client) {
    (void)client;
    if (!g_px.mem_ready) return 0;
    return rc_libretro_memory_read(&g_px.mem_regions, address, buffer, num_bytes);
}

/* Offline HTTP shim serving cached official PatchData / Sets JSON directly from SD card */
static void px_offline_server_call(
    const rc_api_request_t *request,
    rc_client_server_callback_t callback,
    void *callback_data,
    rc_client_t *client
) {
    (void)client;
    rc_api_server_response_t resp;
    memset(&resp, 0, sizeof(resp));
    const char *q = (request->post_data && request->post_data[0]) ? request->post_data : (request->url ? request->url : "");

    char tmp[512];
    if (strstr(q, "r=login2")) {
        snprintf(tmp, sizeof(tmp), "{\"Success\":true,\"User\":\"R36HD_Offline\",\"Token\":\"offline\",\"Score\":0,\"SoftcoreScore\":0}");
        resp.body = tmp; resp.body_length = strlen(tmp); resp.http_status_code = 200;
        callback(&resp, callback_data);
        return;
    }
    if (strstr(q, "r=achievementsets") || strstr(q, "r=patch")) {
        if (g_px.patch_json_buf && g_px.patch_json_len > 0) {
            /* If cached JSON is already v2 ("Sets"), return as-is; if legacy ("PatchData"), wrap dynamically! */
            if (strstr(g_px.patch_json_buf, "\"Sets\"") != NULL || strstr(q, "r=patch") != NULL) {
                resp.body = g_px.patch_json_buf;
                resp.body_length = g_px.patch_json_len;
                resp.http_status_code = 200;
                callback(&resp, callback_data);
                return;
            }
            /* Extract Achievements array from PatchData JSON and serve v2 Sets envelope cleanly! */
            const char *ach_k = strstr(g_px.patch_json_buf, "\"Achievements\"");
            const char *ach_arr = ach_k ? strchr(ach_k, '[') : NULL;
            if (ach_arr) {
                /* Find matching closing bracket ']' */
                int depth = 0, in_str = 0, esc = 0;
                const char *p = ach_arr;
                while (*p) {
                    if (esc) { esc = 0; }
                    else if (*p == '\\') { esc = 1; }
                    else if (*p == '"') { in_str = !in_str; }
                    else if (!in_str) {
                        if (*p == '[') depth++;
                        else if (*p == ']') { depth--; if (depth == 0) { p++; break; } }
                    }
                    p++;
                }
                size_t arr_len = (size_t)(p - ach_arr);

                /* Also extract real RichPresencePatch JSON string literal (enables live RAM-Sense on 2,508 games!) */
                const char *rp_raw = "\"\"";
                size_t rp_len = 2;
                const char *rp_k = strstr(g_px.patch_json_buf, "\"RichPresencePatch\"");
                if (rp_k) {
                    const char *colon = strchr(rp_k + 19, ':');
                    if (colon) {
                        const char *q0 = colon + 1;
                        while (*q0 == ' ' || *q0 == '\t' || *q0 == '\r' || *q0 == '\n') q0++;
                        if (*q0 == '"') {
                            const char *q1 = q0 + 1;
                            int r_esc = 0;
                            while (*q1) {
                                if (r_esc) r_esc = 0;
                                else if (*q1 == '\\') r_esc = 1;
                                else if (*q1 == '"') { q1++; break; }
                                q1++;
                            }
                            if (q1 > q0 + 1 && q1[-1] == '"') {
                                rp_raw = q0;
                                rp_len = (size_t)(q1 - q0);
                            }
                        }
                    }
                }

                size_t cap = arr_len + rp_len + 640u;
                char *v2 = (char *)malloc(cap);
                if (v2) {
                    int n = snprintf(v2, cap,
                        "{\"Success\":true,\"GameId\":%u,\"Title\":\"Curator RA\",\"ConsoleId\":%u,"
                        "\"ImageIconUrl\":\"https://media.retroachievements.org/Images/000000.png\","
                        "\"RichPresenceGameId\":%u,\"RichPresencePatch\":%.*s,"
                        "\"Sets\":[{\"AchievementSetId\":%u,\"GameId\":%u,\"Title\":\"Core\",\"Type\":\"core\","
                        "\"ImageIconUrl\":\"https://media.retroachievements.org/Images/000000.png\","
                        "\"Achievements\":%.*s,\"Leaderboards\":[]}]}",
                        (unsigned)g_px.ra_game_id, (unsigned)g_px.console_id, (unsigned)g_px.ra_game_id,
                        (int)rp_len, rp_raw,
                        (unsigned)g_px.ra_game_id, (unsigned)g_px.ra_game_id, (int)arr_len, ach_arr);
                    resp.body = v2; resp.body_length = (size_t)n; resp.http_status_code = 200;
                    callback(&resp, callback_data);
                    free(v2);
                    return;
                }
            }
        }
        snprintf(tmp, sizeof(tmp), "{\"Success\":false,\"Error\":\"Offline cache missing\"}");
        resp.body = tmp; resp.body_length = strlen(tmp); resp.http_status_code = 404;
        callback(&resp, callback_data);
        return;
    }
    if (strstr(q, "r=awardachievement")) {
        const char *ap = strstr(q, "a=");
        uint32_t aid = ap ? (uint32_t)strtoul(ap + 2, NULL, 10) : 0;
        if (aid > 0 && aid != 101000001u) journal_record_unlock(aid);
        snprintf(tmp, sizeof(tmp), "{\"Success\":true,\"AchievementID\":%u,\"AchievementsRemaining\":1}", (unsigned)aid);
        resp.body = tmp; resp.body_length = strlen(tmp); resp.http_status_code = 200;
        callback(&resp, callback_data);
        return;
    }
    if (strstr(q, "r=startsession") || strstr(q, "r=ping")) {
        snprintf(tmp, sizeof(tmp), "{\"Success\":true,\"Unlocks\":[],\"HardcoreUnlocks\":[]}");
        resp.body = tmp; resp.body_length = strlen(tmp); resp.http_status_code = 200;
        callback(&resp, callback_data);
        return;
    }
    snprintf(tmp, sizeof(tmp), "{\"Success\":true}");
    resp.body = tmp; resp.body_length = strlen(tmp); resp.http_status_code = 200;
    callback(&resp, callback_data);
}

static void px_ra_event(const rc_client_event_t *ev, rc_client_t *client) {
    (void)client;
    if (ev->type == RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED && ev->achievement) {
        /* Ignore RetroAchievements' synthetic server-injected warning (ID 101000001: "Warning: Unknown Emulator") */
        if (ev->achievement->id == 101000001u ||
            (ev->achievement->points == 0 && ev->achievement->title &&
             strncmp(ev->achievement->title, "Warning:", 8) == 0)) {
            return;
        }
        char hdr[48];
        snprintf(hdr, sizeof(hdr), g_px.lang_pt ? "CONQUISTA +%u PTS" : "TROPHY +%u PTS",
                 (unsigned)ev->achievement->points);
        toast_push(hdr, ev->achievement->title ? ev->achievement->title : "Unlocked!", 240, 1);
        journal_record_unlock(ev->achievement->id);
        if (g_px.couch_running && g_px.couch_mode > 0 &&
            (g_px.frame_count - g_px.couch_last_ach_frame >= 15u * 60u)) {
            g_px.couch_last_ach_frame = g_px.frame_count;
            couch_request_comment("<ACH>", ev->achievement->title ? ev->achievement->title : "Achievement");
        }
    } else if ((ev->type == RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_SHOW ||
                ev->type == RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_UPDATE) && ev->achievement) {
        char hdr[48];
        snprintf(hdr, sizeof(hdr), "RA %s", ev->achievement->measured_progress[0] ? ev->achievement->measured_progress : "...");
        toast_push(hdr, ev->achievement->title ? ev->achievement->title : "", 120, 0);
    }
}

static void px_ra_login_cb(int res, const char *err, rc_client_t *c, void *u) { (void)res;(void)err;(void)c;(void)u; }
static void px_ra_load_cb(int res, const char *err, rc_client_t *c, void *u) {
    (void)err; (void)u;
    if (res == RC_OK) {
        g_px.ra_loaded = 1;
        rc_client_user_game_summary_t sum;
        memset(&sum, 0, sizeof(sum));
        rc_client_get_user_game_summary(c, &sum);
        if (sum.num_promoted_achievements > 0) {
            char hdr[48], sub[64];
            snprintf(hdr, sizeof(hdr), "RETROACHIEVEMENTS");
            snprintf(sub, sizeof(sub), g_px.lang_pt ? "%u conquistas ativas" : "%u achievements active",
                     (unsigned)sum.num_promoted_achievements);
            toast_push(hdr, sub, 150, 0);
        }
    }
}

/* ---- RGB565 / XRGB8888 In-Game Toast Overlay Compositor (Zero-Alloc Per Frame!) ---- */
static inline uint16_t blend565(uint16_t bg, uint16_t fg, uint8_t alpha) {
    if (alpha >= 250) return fg;
    uint32_t br = (bg >> 11) & 31u, bg_ = (bg >> 5) & 63u, bb = bg & 31u;
    uint32_t fr = (fg >> 11) & 31u, fg_ = (fg >> 5) & 63u, fb = fg & 31u;
    uint32_t inv = 255u - alpha;
    uint32_t r = (fr * alpha + br * inv) >> 8;
    uint32_t g = (fg_ * alpha + bg_ * inv) >> 8;
    uint32_t b = (fb * alpha + bb * inv) >> 8;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static void ov_put_px(uint8_t *buf, unsigned w, unsigned h, size_t pitch, int fmt, int x, int y, uint16_t c565, uint8_t alpha) {
    if (x < 0 || y < 0 || (unsigned)x >= w || (unsigned)y >= h) return;
    if (fmt == RETRO_PIXEL_FORMAT_RGB565) {
        uint16_t *p = (uint16_t *)(buf + (size_t)y * pitch) + x;
        *p = blend565(*p, c565, alpha);
    } else if (fmt == RETRO_PIXEL_FORMAT_XRGB8888) {
        uint32_t *p = (uint32_t *)(buf + (size_t)y * pitch) + x;
        uint32_t fr = ((c565 >> 11) & 31u) * 255u / 31u;
        uint32_t fg = ((c565 >> 5) & 63u) * 255u / 63u;
        uint32_t fb = (c565 & 31u) * 255u / 31u;
        if (alpha >= 250) {
            *p = (fr << 16) | (fg << 8) | fb;
        } else {
            uint32_t bg = *p, inv = 255u - alpha;
            uint32_t r = (fr * alpha + ((bg >> 16) & 255u) * inv) >> 8;
            uint32_t g = (fg * alpha + ((bg >> 8) & 255u) * inv) >> 8;
            uint32_t b = (fb * alpha + (bg & 255u) * inv) >> 8;
            *p = (r << 16) | (g << 8) | b;
        }
    } else { /* 0RGB1555 */
        uint16_t *p = (uint16_t *)(buf + (size_t)y * pitch) + x;
        uint16_t r = (c565 >> 11) & 31u, g = (c565 >> 6) & 31u, b = c565 & 31u;
        *p = (uint16_t)((r << 10) | (g << 5) | b);
    }
}

static void ov_fill_rect(uint8_t *buf, unsigned w, unsigned h, size_t pitch, int fmt, int x0, int y0, int rw, int rh, uint16_t c, uint8_t alpha) {
    int x1 = x0 + rw, y1 = y0 + rh;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)w) x1 = (int)w;
    if (y1 > (int)h) y1 = (int)h;
    if (x0 >= x1 || y0 >= y1) return;
    if (alpha >= 250) {
        if (fmt == RETRO_PIXEL_FORMAT_RGB565) {
            for (int y = y0; y < y1; y++) {
                uint16_t *row = (uint16_t *)(buf + (size_t)y * pitch);
                for (int x = x0; x < x1; x++) row[x] = c;
            }
            return;
        } else if (fmt == RETRO_PIXEL_FORMAT_XRGB8888) {
            uint32_t fr = ((c >> 11) & 31u) * 255u / 31u;
            uint32_t fg = ((c >> 5) & 63u) * 255u / 63u;
            uint32_t fb = (c & 31u) * 255u / 31u;
            uint32_t px = (fr << 16) | (fg << 8) | fb;
            for (int y = y0; y < y1; y++) {
                uint32_t *row = (uint32_t *)(buf + (size_t)y * pitch);
                for (int x = x0; x < x1; x++) row[x] = px;
            }
            return;
        }
    }
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            ov_put_px(buf, w, h, pitch, fmt, x, y, c, alpha);
}

static void ov_draw_text(uint8_t *buf, unsigned w, unsigned h, size_t pitch, int fmt, int x, int y, int max_x, const char *s, uint16_t c) {
    int cx = x;
    for (; *s && cx + 5 <= max_x; s++) {
        int idx = (unsigned char)*s - 32;
        if (idx < 0 || idx >= 96) idx = 0;
        const uint8_t *cols = FONT5X7[idx];
        for (int col = 0; col < 5; col++) {
            uint8_t bits = cols[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1u << row)) ov_put_px(buf, w, h, pitch, fmt, cx + col, y + row, c, 255);
            }
        }
        cx += 6;
    }
}

/* Word-wrap ASCII text into up to max_lines (up to 5) crisp lines (word-boundary ellipsis only if overflowing) */
static int ov_wrap_lines(const char *src, int max_chars, int max_lines, char out_lines[5][80]) {
    for (int i = 0; i < 5; i++) out_lines[i][0] = '\0';
    if (!src || max_chars < 8 || max_lines < 1) return 0;
    if (max_lines > 5) max_lines = 5;
    const char *p = src;
    int used = 0;
    for (int li = 0; li < max_lines && *p; li++) {
        while (*p == ' ') p++;
        if (!*p) break;
        used = li + 1;
        size_t rem = strlen(p);
        if ((int)rem <= max_chars) {
            snprintf(out_lines[li], 80, "%s", p);
            break;
        }
        if (li == max_lines - 1) {
            /* Last line: trim cleanly at word boundary and append "..." */
            int lim = max_chars - 3;
            if (lim < 4) lim = 4;
            int brk = lim;
            while (brk > lim / 2 && p[brk] != ' ') brk--;
            if (p[brk] != ' ') brk = lim;
            while (brk > 0 && p[brk - 1] == ' ') brk--;
            size_t n = (size_t)brk;
            if (n + 4 >= 80) n = 76;
            memcpy(out_lines[li], p, n);
            memcpy(out_lines[li] + n, "...", 4);
            break;
        }
        int brk = max_chars;
        while (brk > max_chars / 2 && p[brk] != ' ') brk--;
        if (p[brk] != ' ') brk = max_chars;
        size_t n = (size_t)brk;
        if (n >= 79) n = 79;
        memcpy(out_lines[li], p, n);
        out_lines[li][n] = '\0';
        p += brk;
    }
    return used;
}

static void ov_render_active_toast(uint8_t *buf, unsigned w, unsigned h, size_t pitch, int fmt) {
    ToastItem cur;
    int have = 0;
    toast_mtx_ensure();
    if (pthread_mutex_trylock(&g_px.toast_mtx) != 0) return;
    if (g_px.t_head != g_px.t_tail) {
        ToastItem *ti = &g_px.toasts[g_px.t_head];
        if (ti->frames_left <= 0) {
            g_px.t_head = (g_px.t_head + 1) % TOAST_QUEUE_MAX;
        } else {
            cur = *ti;
            ti->frames_left--;
            have = 1;
        }
    }
    pthread_mutex_unlock(&g_px.toast_mtx);
    if (!have) return;

    int elapsed = cur.frames_total - cur.frames_left;
    int is_couch = (cur.is_unlock == 2);

    /* Compact banner scaled safely for 160x144 (GB/GG), 240x160 (GBA), 256x224 (NES/SNES), 320x224 (MD) */
    int bw = (int)w - (w <= 180 ? 4 : 8);
    int max_bw = is_couch ? 248 : 224;
    if (bw > max_bw) bw = max_bw;
    if (bw < 132) bw = (int)w - 4;

    /* Place icon in header row for Copiloto (up to 5 body lines) and also wrap long RA titles (up to 2 lines) */
    int body_x_rel = is_couch ? 6 : 21;
    int max_chars = (bw - body_x_rel - 4) / 6;
    char lines[5][80];
    int nlines = 1;
    if (is_couch) {
        int max_l = (h >= 140) ? 5 : 4;
        nlines = ov_wrap_lines(cur.title, max_chars, max_l, lines);
        if (nlines < 1) nlines = 1;
    } else {
        nlines = ov_wrap_lines(cur.title, max_chars, 2, lines);
        if (nlines < 1) nlines = 1;
    }

    int bh = is_couch ? (16 + nlines * 9 + 3) : (14 + nlines * 9 + 3);
    int bx = ((int)w - bw) / 2;
    int by = is_couch ? ((int)h - bh - 3) : 4;

    /* Smooth 12-frame slide-in / slide-out animation (bottom-up for Couch Friend, top-down for RA!) */
    if (is_couch) {
        if (elapsed < 12) by = (int)h - ((bh + 3) * elapsed) / 12;
        else if (cur.frames_left < 12) by = (int)h - ((bh + 3) * cur.frames_left) / 12;
    } else {
        if (elapsed < 12) by = -bh + ((bh + 4) * elapsed) / 12;
        else if (cur.frames_left < 12) by = -bh + ((bh + 4) * cur.frames_left) / 12;
    }

    uint16_t bg_c  = is_couch ? 0x10C6u /* Warm indigo-slate */ : 0x0842u /* Deep museum slate */;
    uint16_t acc_c = is_couch ? 0x56DFu /* Warm sky-cyan */
                   : cur.is_unlock ? 0xFE64u /* Gold */ : 0x3E74u /* Museum Teal */;
    uint16_t txt_c = 0xFFFFu; /* Crisp white */
    uint16_t sub_c = is_couch ? 0xFE8Au /* Warm amber label */
                   : cur.is_unlock ? 0xFE64u : 0x9EFBu;

    /* Crisp opaque dark card (zero per-pixel alpha math on MIPS 74Kc!) + accent border + left accent bar */
    ov_fill_rect(buf, w, h, pitch, fmt, bx, by, bw, bh, bg_c, 255);
    ov_fill_rect(buf, w, h, pitch, fmt, bx, by, bw, 1, acc_c, 255);
    ov_fill_rect(buf, w, h, pitch, fmt, bx, by + bh - 1, bw, 1, acc_c, 255);
    ov_fill_rect(buf, w, h, pitch, fmt, bx, by, 3, bh, acc_c, 255);
    ov_fill_rect(buf, w, h, pitch, fmt, bx + bw - 1, by, 1, bh, acc_c, 255);

    /* Icon on left (Header row for Couch Friend so body gets full width; vertically centered Trophy for RA!) */
    const uint16_t *icon = is_couch ? SPEECH_ICON : TROPHY_ICON;
    int ix = bx + 6;
    int iy = is_couch ? (by + 3) : (by + (bh - 10) / 2);
    for (int r = 0; r < 10; r++) {
        uint16_t row = icon[r];
        for (int c = 0; c < 12; c++) {
            if (row & (1u << (11 - c))) ov_put_px(buf, w, h, pitch, fmt, ix + c, iy + r, acc_c, 255);
        }
    }

    int hdr_x = bx + 21;
    int body_x = bx + body_x_rel;
    int max_x = bx + bw - 4;
    ov_draw_text(buf, w, h, pitch, fmt, hdr_x, by + 4, max_x, cur.header, sub_c);
    if (is_couch) {
        for (int li = 0; li < nlines; li++) {
            if (lines[li][0]) ov_draw_text(buf, w, h, pitch, fmt, body_x, by + 15 + li * 9, max_x, lines[li], txt_c);
        }
    } else {
        for (int li = 0; li < nlines; li++) {
            if (lines[li][0]) ov_draw_text(buf, w, h, pitch, fmt, body_x, by + 13 + li * 9, max_x, lines[li], txt_c);
        }
    }
}

/* ---- Intercepted Callbacks Passed to Real Core ---- */
static bool proxy_env_cb(unsigned cmd, void *data) {
    if (cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT && data) {
        g_px.pixel_format = *(const int *)data;
    } else if (cmd == RETRO_ENVIRONMENT_SET_MEMORY_MAPS && data) {
        const struct retro_memory_map *mm = (const struct retro_memory_map *)data;
        free(g_px.mmap_descs);
        g_px.mmap_descs = NULL; g_px.mmap_count = 0; g_px.has_mmap = 0;
        if (mm->num_descriptors > 0 && mm->descriptors) {
            g_px.mmap_descs = (struct retro_memory_descriptor *)malloc(mm->num_descriptors * sizeof(struct retro_memory_descriptor));
            if (g_px.mmap_descs) {
                memcpy(g_px.mmap_descs, mm->descriptors, mm->num_descriptors * sizeof(struct retro_memory_descriptor));
                g_px.mmap_count = mm->num_descriptors;
                g_px.mmap_struct.descriptors = g_px.mmap_descs;
                g_px.mmap_struct.num_descriptors = g_px.mmap_count;
                g_px.has_mmap = 1;
            }
        }
    }
    return g_px.fe_env ? g_px.fe_env(cmd, data) : false;
}

static void proxy_vid_cb(const void *data, unsigned width, unsigned height, size_t pitch) {
    if (!g_px.fe_vid) return;
    if (!data || width == 0 || height == 0 || g_px.t_head == g_px.t_tail) {
        /* Zero copy overhead when no toast is visible! */
        g_px.fe_vid(data, width, height, pitch);
        return;
    }
    size_t bpp = (g_px.pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) ? 4u : 2u;
    size_t row_bytes = (size_t)width * bpp;
    if (row_bytes > pitch) row_bytes = pitch;
    size_t need = (size_t)height * row_bytes;
    if (need > g_px.ov_cap) {
        uint8_t *nb = (uint8_t *)realloc(g_px.ov_buf, need);
        if (!nb) { g_px.fe_vid(data, width, height, pitch); return; }
        g_px.ov_buf = nb;
        g_px.ov_cap = need;
    }
    if (row_bytes == pitch) {
        memcpy(g_px.ov_buf, data, need);
    } else {
        const uint8_t *src = (const uint8_t *)data;
        uint8_t *dst = g_px.ov_buf;
        for (unsigned y = 0; y < height; y++) {
            memcpy(dst + (size_t)y * row_bytes, src + (size_t)y * pitch, row_bytes);
        }
    }
    ov_render_active_toast(g_px.ov_buf, width, height, row_bytes, g_px.pixel_format);
    g_px.fe_vid(g_px.ov_buf, width, height, row_bytes);
}

static void proxy_aud_cb(int16_t l, int16_t r) { if (g_px.fe_aud) g_px.fe_aud(l, r); }
static size_t proxy_audb_cb(const int16_t *d, size_t f) { return g_px.fe_audb ? g_px.fe_audb(d, f) : f; }
static void proxy_inpp_cb(void) { if (g_px.fe_inpp) g_px.fe_inpp(); }
static int16_t proxy_inps_cb(unsigned p, unsigned d, unsigned i, unsigned id) {
    return g_px.fe_inps ? g_px.fe_inps(p, d, i, id) : 0;
}

static int proxy_open_real_core(void) {
    if (g_px.dl) return 1;
    proxy_load_launch_cfg();
    if (!g_px.real_core_path[0]) return 0;
    g_px.dl = dlopen(g_px.real_core_path, RTLD_NOW | RTLD_LOCAL);
    if (!g_px.dl) {
        fprintf(stderr, "[CuratorRAProxy] dlopen(%s) failed: %s\n", g_px.real_core_path, dlerror());
        return 0;
    }
    g_px.init              = (f_void)dlsym(g_px.dl, "retro_init");
    g_px.deinit            = (f_void)dlsym(g_px.dl, "retro_deinit");
    g_px.api_version       = (f_u_void)dlsym(g_px.dl, "retro_api_version");
    g_px.get_system_info   = (f_sysinfo)dlsym(g_px.dl, "retro_get_system_info");
    g_px.get_system_av_info= (f_avinfo)dlsym(g_px.dl, "retro_get_system_av_info");
    g_px.set_env           = (f_set_env)dlsym(g_px.dl, "retro_set_environment");
    g_px.set_vid           = (f_set_vid)dlsym(g_px.dl, "retro_set_video_refresh");
    g_px.set_aud           = (f_set_aud)dlsym(g_px.dl, "retro_set_audio_sample");
    g_px.set_audb          = (f_set_audb)dlsym(g_px.dl, "retro_set_audio_sample_batch");
    g_px.set_inpp          = (f_set_inpp)dlsym(g_px.dl, "retro_set_input_poll");
    g_px.set_inps          = (f_set_inps)dlsym(g_px.dl, "retro_set_input_state");
    g_px.set_port          = (f_set_port)dlsym(g_px.dl, "retro_set_controller_port_device");
    g_px.reset             = (f_void)dlsym(g_px.dl, "retro_reset");
    g_px.run               = (f_void)dlsym(g_px.dl, "retro_run");
    g_px.ser_size          = (f_sersz)dlsym(g_px.dl, "retro_serialize_size");
    g_px.ser               = (f_ser)dlsym(g_px.dl, "retro_serialize");
    g_px.unser             = (f_unser)dlsym(g_px.dl, "retro_unserialize");
    g_px.cheat_reset       = (f_void)dlsym(g_px.dl, "retro_cheat_reset");
    g_px.cheat_set         = (f_cheat_set)dlsym(g_px.dl, "retro_cheat_set");
    g_px.load_game         = (f_load)dlsym(g_px.dl, "retro_load_game");
    g_px.load_game_special = (f_load_sp)dlsym(g_px.dl, "retro_load_game_special");
    g_px.unload_game       = (f_void)dlsym(g_px.dl, "retro_unload_game");
    g_px.get_region        = (f_u_void)dlsym(g_px.dl, "retro_get_region");
    g_px.get_mem_data      = (f_mem_data)dlsym(g_px.dl, "retro_get_memory_data");
    g_px.get_mem_size      = (f_mem_size)dlsym(g_px.dl, "retro_get_memory_size");

    if (g_px.fe_env && g_px.set_env) g_px.set_env(proxy_env_cb);
    if (g_px.set_vid)  g_px.set_vid(proxy_vid_cb);
    if (g_px.set_aud)  g_px.set_aud(proxy_aud_cb);
    if (g_px.set_audb) g_px.set_audb(proxy_audb_cb);
    if (g_px.set_inpp) g_px.set_inpp(proxy_inpp_cb);
    if (g_px.set_inps) g_px.set_inps(proxy_inps_cb);
    return 1;
}

static void proxy_start_rcheevos(void) {
    if (!g_px.patch_path[0] || !g_px.ra_hash[0] || g_px.console_id == 0) return;

    FILE *pf = fopen(g_px.patch_path, "rb");
    if (!pf) return;
    fseek(pf, 0, SEEK_END);
    long sz = ftell(pf);
    fseek(pf, 0, SEEK_SET);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(pf); return; }
    g_px.patch_json_buf = (char *)malloc((size_t)sz + 1u);
    if (!g_px.patch_json_buf) { fclose(pf); return; }
    g_px.patch_json_len = fread(g_px.patch_json_buf, 1, (size_t)sz, pf);
    g_px.patch_json_buf[g_px.patch_json_len] = '\0';
    fclose(pf);

    int mok = rc_libretro_memory_init(&g_px.mem_regions, g_px.has_mmap ? &g_px.mmap_struct : NULL,
                                      px_core_mem_info, g_px.console_id);
    g_px.mem_ready = (mok != 0 && g_px.mem_regions.total_size > 0);
    if (!g_px.mem_ready) return;

    g_px.rc = rc_client_create(px_read_memory, px_offline_server_call);
    if (!g_px.rc) return;
    rc_client_set_hardcore_enabled(g_px.rc, 0); /* STRICTLY CASUAL MODE! */
    rc_client_set_event_handler(g_px.rc, px_ra_event);
    rc_client_begin_login_with_token(g_px.rc, "R36HD_Offline", "offline", px_ra_login_cb, NULL);
    rc_client_begin_load_game(g_px.rc, g_px.ra_hash, px_ra_load_cb, NULL);
}

/* ---- Standard Exported Libretro API ---- */
unsigned retro_api_version(void) {
    proxy_open_real_core();
    return g_px.api_version ? g_px.api_version() : RETRO_API_VERSION;
}

void retro_get_system_info(struct retro_system_info *info) {
    proxy_open_real_core();
    if (g_px.get_system_info) {
        g_px.get_system_info(info);
    } else if (info) {
        memset(info, 0, sizeof(*info));
        info->library_name = "Curator RA Proxy";
        info->library_version = "7.3";
        info->valid_extensions = "zip|sfc|smc|nes|gb|gbc|gba|md|gen|bin|sms|gg|32x";
    }
}

void retro_get_system_av_info(struct retro_system_av_info *info) {
    if (g_px.get_system_av_info) g_px.get_system_av_info(info);
}

void retro_set_environment(retro_environment_t cb) {
    g_px.fe_env = cb;
    proxy_open_real_core();
    if (g_px.set_env) g_px.set_env(proxy_env_cb);
}
void retro_set_video_refresh(retro_video_refresh_t cb) { g_px.fe_vid = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb) { g_px.fe_aud = cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { g_px.fe_audb = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { g_px.fe_inpp = cb; }
void retro_set_input_state(retro_input_state_t cb) { g_px.fe_inps = cb; }
void retro_set_controller_port_device(unsigned port, unsigned device) {
    if (g_px.set_port) g_px.set_port(port, device);
}

void retro_init(void) {
    proxy_open_real_core();
    if (g_px.init) g_px.init();
}

void retro_deinit(void) {
    proxy_stop_couch_friend();
    if (g_px.rc) { rc_client_unload_game(g_px.rc); rc_client_destroy(g_px.rc); g_px.rc = NULL; }
    if (g_px.mem_ready) { rc_libretro_memory_destroy(&g_px.mem_regions); g_px.mem_ready = 0; }
    if (g_px.deinit) g_px.deinit();
    if (g_px.dl) { dlclose(g_px.dl); g_px.dl = NULL; }
    if (g_px.toast_mtx_init) { pthread_mutex_destroy(&g_px.toast_mtx); g_px.toast_mtx_init = 0; }
    free(g_px.mmap_descs); free(g_px.patch_json_buf); free(g_px.ov_buf);
    memset(&g_px, 0, sizeof(g_px));
}

bool retro_load_game(const struct retro_game_info *game) {
    proxy_open_real_core();
    if (!g_px.load_game) return false;
    bool ok = g_px.load_game(game);
    if (ok) {
        proxy_start_rcheevos();
        proxy_start_couch_friend();
    }
    return ok;
}

bool retro_load_game_special(unsigned type, const struct retro_game_info *info, size_t num) {
    proxy_open_real_core();
    bool ok = g_px.load_game_special ? g_px.load_game_special(type, info, num) : false;
    if (ok) {
        proxy_start_rcheevos();
        proxy_start_couch_friend();
    }
    return ok;
}

void retro_unload_game(void) {
    proxy_stop_couch_friend();
    if (g_px.rc) { rc_client_unload_game(g_px.rc); rc_client_destroy(g_px.rc); g_px.rc = NULL; g_px.ra_loaded = 0; }
    if (g_px.mem_ready) { rc_libretro_memory_destroy(&g_px.mem_regions); g_px.mem_ready = 0; }
    if (g_px.unload_game) g_px.unload_game();
}

void retro_reset(void) {
    if (g_px.reset) g_px.reset();
    if (g_px.rc && g_px.ra_loaded) rc_client_reset(g_px.rc);
}

void retro_run(void) {
    if (g_px.run) g_px.run();
    if (g_px.rc && g_px.ra_loaded && g_px.mem_ready) {
        rc_client_do_frame(g_px.rc);
    }
    g_px.frame_count++;
    if (g_px.couch_running && (g_px.frame_count % 60u) == 0u) {
        couch_tick_1hz();
    }
}

size_t retro_serialize_size(void) { return g_px.ser_size ? g_px.ser_size() : 0; }
bool retro_serialize(void *data, size_t size) { return g_px.ser ? g_px.ser(data, size) : false; }
bool retro_unserialize(const void *data, size_t size) {
    bool ok = g_px.unser ? g_px.unser(data, size) : false;
    /* In Casual mode, reset active hit counters on state load to prevent false triggers! */
    if (ok && g_px.rc && g_px.ra_loaded) rc_client_reset(g_px.rc);
    return ok;
}

void retro_cheat_reset(void) { if (g_px.cheat_reset) g_px.cheat_reset(); }
void retro_cheat_set(unsigned idx, bool en, const char *code) { if (g_px.cheat_set) g_px.cheat_set(idx, en, code); }
unsigned retro_get_region(void) { return g_px.get_region ? g_px.get_region() : RETRO_REGION_NTSC; }
void *retro_get_memory_data(unsigned id) { return g_px.get_mem_data ? g_px.get_mem_data(id) : NULL; }
size_t retro_get_memory_size(unsigned id) { return g_px.get_mem_size ? g_px.get_mem_size(id) : 0; }
