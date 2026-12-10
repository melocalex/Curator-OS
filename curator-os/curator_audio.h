/*
 * curator_audio.h — Quiet Optional Interface Sounds & Warm Procedural Lobby Music
 *
 * - Small, restrained family of confirm, back, and error sounds.
 * - Warm stereo Rhodes-style ambient lobby music (3DS/Wii-Shop-inspired) synthesized
 *   purely with a 256-entry integer sine LUT — zero sinf() in the 44.1 kHz loop (<1% MIPS CPU).
 */
#ifndef CURATOR_AUDIO_H
#define CURATOR_AUDIO_H

#include <stdint.h>
#include <math.h>
#include "libretro.h"

enum {
    CSFX_NONE = 0,
    CSFX_CONFIRM = 1,
    CSFX_BACK = 2,
    CSFX_ERROR = 3,
    CSFX_FOCUS_SOFT = 4
};

#define CS_HZ(hz) ((uint32_t)((double)(hz) * 97391.54868843537))

static int16_t  g_cs_lut[256];
static int      g_cs_lut_ok = 0;
static int      g_cs_sfx = CSFX_NONE;
static uint32_t g_cs_pos = 0, g_cs_len = 0, g_cs_p1 = 0;
static uint32_t g_cs_bgm_ph[4] = {0};
static uint32_t g_cs_bgm_mel_ph = 0;
static uint32_t g_cs_bgm_t = 0;

static void curator_audio_init(void) {
    if (g_cs_lut_ok) return;
    for (int i = 0; i < 256; i++)
        g_cs_lut[i] = (int16_t)(sin((double)i * 6.283185307179586 / 256.0) * 32767.0);
    g_cs_lut_ok = 1;
}

static inline int32_t cs_sin(uint32_t p) { return g_cs_lut[(p >> 24) & 255]; }

static void curator_sfx(int sfx, int enabled) {
    if (!enabled) return;
    curator_audio_init();
    g_cs_sfx = sfx;
    g_cs_pos = 0;
    g_cs_p1  = 0;
    switch (sfx) {
        case CSFX_CONFIRM:    g_cs_len = 3600; break; /* ~81 ms gentle rise */
        case CSFX_BACK:       g_cs_len = 3000; break; /* ~68 ms gentle fall */
        case CSFX_ERROR:      g_cs_len = 4400; break; /* ~100 ms soft low double-tap */
        case CSFX_FOCUS_SOFT: g_cs_len = 420;  break; /* ~9.5 ms whisper tap */
        default:              g_cs_len = 0;    break;
    }
}

/* Warm nostalgic 4-bar chord bed: Cmaj9 -> Am9 -> Fmaj7 -> G6/9 */
static const uint32_t g_cs_chords[4][4] = {
    { CS_HZ(130.81), CS_HZ(196.00), CS_HZ(246.94), CS_HZ(293.66) }, /* Cmaj9 */
    { CS_HZ(110.00), CS_HZ(164.81), CS_HZ(196.00), CS_HZ(246.94) }, /* Am9   */
    { CS_HZ( 87.31), CS_HZ(130.81), CS_HZ(164.81), CS_HZ(220.00) }, /* Fmaj7 */
    { CS_HZ( 98.00), CS_HZ(146.83), CS_HZ(164.81), CS_HZ(220.00) }, /* G6/9  */
};

/* Delicate pentatonic electric-piano lobby motif (16 steps, 0 = gentle rest) */
static const uint32_t g_cs_melody[16] = {
    CS_HZ(523.25), CS_HZ(659.25), CS_HZ(783.99), 0,
    CS_HZ(659.25), CS_HZ(587.33), CS_HZ(523.25), 0,
    CS_HZ(440.00), CS_HZ(523.25), CS_HZ(659.25), CS_HZ(587.33),
    CS_HZ(523.25), 0,             CS_HZ(392.00), 0,
};

static void curator_audio_step(int sfx_on, int bgm_on,
                               retro_audio_sample_batch_t batch_cb,
                               retro_audio_sample_t sample_cb) {
    if (!batch_cb && !sample_cb) return;
    if (!sfx_on && !bgm_on) return;
    curator_audio_init();

    static int16_t buf[735 * 2];
    const int frames = 735;
    const uint32_t CHORD_LEN = 176400; /* 4.0 sec per chord */
    const uint32_t STEP_LEN  = 44100;  /* 1.0 sec gentle arpeggio/bell step */

    for (int i = 0; i < frames; i++) {
        int32_t l = 0, r = 0;
        if (bgm_on) {
            uint32_t t = g_cs_bgm_t++;
            uint32_t ci = (t / CHORD_LEN) & 3;
            uint32_t cp = t % CHORD_LEN;
            int32_t env = 256;
            if (cp < 20000) env = (int32_t)(cp * 256 / 20000);
            else if (cp > CHORD_LEN - 20000) env = (int32_t)((CHORD_LEN - cp) * 256 / 20000);

            /* Warm stereo pad (slight L/R shimmer) */
            int32_t pad_l = 0, pad_r = 0;
            for (int v = 0; v < 4; v++) {
                g_cs_bgm_ph[v] += g_cs_chords[ci][v];
                int32_t w = cs_sin(g_cs_bgm_ph[v]) >> 3;
                if (v & 1) { pad_l += w; pad_r += (w * 7) >> 3; }
                else       { pad_r += w; pad_l += (w * 7) >> 3; }
            }
            l += (pad_l * env) >> 12;
            r += (pad_r * env) >> 12;

            /* Gentle Rhodes bell melody voice (fundamental + 2nd harmonic tint) */
            uint32_t mi = (t / STEP_LEN) & 15;
            uint32_t mp = t % STEP_LEN;
            uint32_t mfreq = g_cs_melody[mi];
            if (mfreq > 0 && mp < 36000) {
                g_cs_bgm_mel_ph += mfreq;
                int32_t menv = (mp < 600) ? (int32_t)(mp * 256 / 600)
                                          : (int32_t)((36000 - mp) * 256 / 35400);
                menv = (menv * menv) >> 8; /* Smooth exponential Rhodes decay */
                int32_t bell = cs_sin(g_cs_bgm_mel_ph) + (cs_sin(g_cs_bgm_mel_ph << 1) >> 2);
                int32_t ms = (bell * menv) >> 13;
                /* Subtle L/R bounce per note */
                if (mi & 1) { l += ms; r += (ms * 3) >> 2; }
                else        { r += ms; l += (ms * 3) >> 2; }
            }
        }
        if (sfx_on && g_cs_sfx != CSFX_NONE && g_cs_pos < g_cs_len) {
            uint32_t p = g_cs_pos++;
            int32_t sfx = 0;
            int32_t env = (p < 60) ? (int32_t)(p * 256 / 60)
                                   : (int32_t)((g_cs_len - p) * 256 / (g_cs_len - 60));
            env = (env * env) >> 8;
            if (g_cs_sfx == CSFX_CONFIRM) {
                g_cs_p1 += (p < 1400) ? CS_HZ(587.33) : CS_HZ(880.00);
                sfx = (cs_sin(g_cs_p1) * env) >> 11;
            } else if (g_cs_sfx == CSFX_BACK) {
                g_cs_p1 += (p < 1200) ? CS_HZ(440.00) : CS_HZ(329.63);
                sfx = (cs_sin(g_cs_p1) * env) >> 11;
            } else if (g_cs_sfx == CSFX_ERROR) {
                g_cs_p1 += CS_HZ(210.00);
                sfx = (cs_sin(g_cs_p1) * env) >> 11;
            } else if (g_cs_sfx == CSFX_FOCUS_SOFT) {
                g_cs_p1 += CS_HZ(760.00);
                sfx = (cs_sin(g_cs_p1) * env) >> 13;
            }
            l += sfx; r += sfx;
            if (g_cs_pos >= g_cs_len) g_cs_sfx = CSFX_NONE;
        }
        if (l > 28000) l = 28000; if (l < -28000) l = -28000;
        if (r > 28000) r = 28000; if (r < -28000) r = -28000;
        buf[i * 2] = (int16_t)l;
        buf[i * 2 + 1] = (int16_t)r;
    }
    if (batch_cb) batch_cb(buf, frames);
    else if (sample_cb) for (int i = 0; i < frames; i++) sample_cb(buf[i*2], buf[i*2+1]);
}

#endif /* CURATOR_AUDIO_H */
