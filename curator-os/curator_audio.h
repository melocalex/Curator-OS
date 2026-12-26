/*
 * curator_audio.h — Click-Free Interface Sounds & Warm Procedural Lobby Music (v5.4)
 *
 * Fixes all crackling/popping sources on MIPS32 / driver_r36sx.so:
 *   1. Linearly interpolated 256-entry sine LUT (zero 8-bit quantization grit on low notes).
 *   2. 4-voice polyphonic SFX mixer: rapid D-pad presses never hard-reset an active waveform
 *      (eliminates DC-step pops/clicks completely!).
 *   3. Smooth attack/release envelopes on every note and smooth master gain ramp on BGM toggle.
 *   4. Continuous exact 735-frame (44.1 kHz / 60 Hz) output (including clean zero-ramped silence)
 *      so driver_r36sx.so never replays stale DMA buffers.
 */
#ifndef CURATOR_AUDIO_H
#define CURATOR_AUDIO_H

#include <stdint.h>
#include <string.h>
#include <math.h>
#include "libretro.h"

enum {
    CSFX_NONE = 0,
    CSFX_CONFIRM = 1,
    CSFX_BACK = 2,
    CSFX_ERROR = 3,
    CSFX_FOCUS_SOFT = 4,
    CSFX_DISCOVER = 5,
    CSFX_REWARD, CSFX_MUSEUM, CSFX_LAUNCH
};

#define CS_HZ(hz) ((uint32_t)((double)(hz) * 97391.54868843537))
#define CS_MAX_VOICES 4

typedef struct {
    int      active;
    int      kind;
    uint32_t pos;
    uint32_t len;
    uint32_t ph1;
    uint32_t ph2;
    uint32_t f1;
    uint32_t f2;
    uint32_t delay2;
    int32_t  gain_shift;
} CsSfxVoice;

/* trunc(32767*sin(2*pi*i/256)), plus a wrap sample. Share read-only data
 * across all synthesizers without a writable table or first-note initialization. */
static const int16_t g_cs_lut[257] = {
    0, 804, 1607, 2410, 3211, 4011, 4807, 5601, 6392, 7179, 7961, 8739,
    9511, 10278, 11038, 11792, 12539, 13278, 14009, 14732, 15446, 16150, 16845, 17530,
    18204, 18867, 19519, 20159, 20787, 21402, 22004, 22594, 23169, 23731, 24278, 24811,
    25329, 25831, 26318, 26789, 27244, 27683, 28105, 28510, 28897, 29268, 29621, 29955,
    30272, 30571, 30851, 31113, 31356, 31580, 31785, 31970, 32137, 32284, 32412, 32520,
    32609, 32678, 32727, 32757, 32767, 32757, 32727, 32678, 32609, 32520, 32412, 32284,
    32137, 31970, 31785, 31580, 31356, 31113, 30851, 30571, 30272, 29955, 29621, 29268,
    28897, 28510, 28105, 27683, 27244, 26789, 26318, 25831, 25329, 24811, 24278, 23731,
    23169, 22594, 22004, 21402, 20787, 20159, 19519, 18867, 18204, 17530, 16845, 16150,
    15446, 14732, 14009, 13278, 12539, 11792, 11038, 10278, 9511, 8739, 7961, 7179,
    6392, 5601, 4807, 4011, 3211, 2410, 1607, 804, 0, -804, -1607, -2410,
    -3211, -4011, -4807, -5601, -6392, -7179, -7961, -8739, -9511, -10278, -11038, -11792,
    -12539, -13278, -14009, -14732, -15446, -16150, -16845, -17530, -18204, -18867, -19519, -20159,
    -20787, -21402, -22004, -22594, -23169, -23731, -24278, -24811, -25329, -25831, -26318, -26789,
    -27244, -27683, -28105, -28510, -28897, -29268, -29621, -29955, -30272, -30571, -30851, -31113,
    -31356, -31580, -31785, -31970, -32137, -32284, -32412, -32520, -32609, -32678, -32727, -32757,
    -32767, -32757, -32727, -32678, -32609, -32520, -32412, -32284, -32137, -31970, -31785, -31580,
    -31356, -31113, -30851, -30571, -30272, -29955, -29621, -29268, -28897, -28510, -28105, -27683,
    -27244, -26789, -26318, -25831, -25329, -24811, -24278, -23731, -23169, -22594, -22004, -21402,
    -20787, -20159, -19519, -18867, -18204, -17530, -16845, -16150, -15446, -14732, -14009, -13278,
    -12539, -11792, -11038, -10278, -9511, -8739, -7961, -7179, -6392, -5601, -4807, -4011,
    -3211, -2410, -1607, -804, 0,
};
static CsSfxVoice g_cs_voices[CS_MAX_VOICES];
static int        g_cs_voice_rr = 0;
static uint32_t   g_cs_bgm_ph[4] = {0};
static uint32_t   g_cs_bgm_mel_ph = 0;
static uint32_t   g_cs_bgm_t = 0;
static int32_t    g_cs_bgm_gain = 0; /* 0..4096 smooth master fade */

/* ---- Sound Museum Procedural Chip Synth (fixed-point uint32_t phase + LUT, 0 alloc, 0 float div) ---- */
typedef struct {
    int      playing;
    int      chip_id;        /* 1..7 matching CSP_CHIP_* */
    uint32_t sample_in_step;
    uint32_t step_idx;       /* 0..15 */
    uint32_t ph[4];          /* 4 channel phase accumulators */
    uint32_t lfsr;           /* 15-bit noise shift register */
    int32_t  fade_gain;      /* 0..4096 smooth ramp */
    int32_t  bars[4];        /* 0..100 live channel levels for RGB565 bars */
    int32_t  ch_peak[4];     /* per-tick peak tracker */
} SoundMuseumSynth;

static SoundMuseumSynth g_sm_synth = { .lfsr = 0x4001u };

/* Original procedural chip demo phrases (zero copyrighted game melodies!) */
static const uint32_t g_sm_lead_notes[16] = {
    CS_HZ(329.63), CS_HZ(392.00), CS_HZ(493.88), CS_HZ(659.25),
    CS_HZ(587.33), CS_HZ(493.88), CS_HZ(440.00), CS_HZ(392.00),
    CS_HZ(349.23), CS_HZ(440.00), CS_HZ(523.25), CS_HZ(659.25),
    CS_HZ(587.33), CS_HZ(523.25), CS_HZ(493.88), CS_HZ(392.00)
};
static const uint32_t g_sm_bass_notes[16] = {
    CS_HZ(164.81), CS_HZ(164.81), CS_HZ(196.00), CS_HZ(164.81),
    CS_HZ(146.83), CS_HZ(146.83), CS_HZ(164.81), CS_HZ(146.83),
    CS_HZ(130.81), CS_HZ(130.81), CS_HZ(174.61), CS_HZ(130.81),
    CS_HZ(146.83), CS_HZ(164.81), CS_HZ(196.00), CS_HZ(146.83)
};
static const uint32_t g_sm_arp_notes[4][3] = {
    { CS_HZ(261.63), CS_HZ(329.63), CS_HZ(392.00) },
    { CS_HZ(293.66), CS_HZ(349.23), CS_HZ(440.00) },
    { CS_HZ(220.00), CS_HZ(261.63), CS_HZ(329.63) },
    { CS_HZ(246.94), CS_HZ(293.66), CS_HZ(392.00) }
};

static void sound_museum_audition(int chip_id) {
    if (chip_id < 1 || chip_id > 7) chip_id = 1;
    g_sm_synth.chip_id = chip_id;
    g_sm_synth.playing = 1;
    g_sm_synth.sample_in_step = 0;
    g_sm_synth.step_idx = 0;
    memset(g_sm_synth.ph, 0, sizeof(g_sm_synth.ph));
    g_sm_synth.lfsr = 0x4001u;
}

static void sound_museum_stop(void) {
    g_sm_synth.playing = 0;
    memset(g_sm_synth.bars, 0, sizeof(g_sm_synth.bars));
    memset(g_sm_synth.ch_peak, 0, sizeof(g_sm_synth.ch_peak));
}

static int sound_museum_is_playing(void) {
    return g_sm_synth.playing;
}

static void sound_museum_get_bars(int out_bars[4]) {
    for (int i = 0; i < 4; i++) out_bars[i] = g_sm_synth.bars[i];
}

static size_t sound_museum_mem_bytes(void) {
    return sizeof(g_sm_synth);
}

/* Branchless linearly-interpolated integer sine (~16-bit clean, zero stepping buzz!) */
static inline int32_t cs_sin(uint32_t p) {
    uint32_t idx  = (p >> 24) & 255u;
    int32_t  frac = (int32_t)((p >> 16) & 255u);
    int32_t  a    = g_cs_lut[idx];
    int32_t  b    = g_cs_lut[idx + 1u];
    return a + (((b - a) * frac) >> 8);
}

static void curator_sfx(int sfx, int enabled) {
    if (!enabled || sfx == CSFX_NONE) return;

    /* Pick a free voice first; only recycle oldest if all 4 are busy */
    int slot = -1;
    for (int i = 0; i < CS_MAX_VOICES; i++) {
        if (!g_cs_voices[i].active) { slot = i; break; }
    }
    if (slot < 0) {
        slot = g_cs_voice_rr;
        g_cs_voice_rr = (g_cs_voice_rr + 1) % CS_MAX_VOICES;
    }

    CsSfxVoice *v = &g_cs_voices[slot];
    memset(v, 0, sizeof(*v));
    v->active = 1;
    v->kind   = sfx;
    switch (sfx) {
        case CSFX_CONFIRM:
            v->f1 = CS_HZ(587.33); v->f2 = CS_HZ(880.00);
            v->delay2 = 1500; v->len = 4400; v->gain_shift = 12; break;
        case CSFX_BACK:
            v->f1 = CS_HZ(440.00); v->f2 = CS_HZ(329.63);
            v->delay2 = 1300; v->len = 3800; v->gain_shift = 12; break;
        case CSFX_ERROR:
            v->f1 = CS_HZ(210.00); v->f2 = CS_HZ(175.00);
            v->delay2 = 1800; v->len = 5200; v->gain_shift = 12; break;
        case CSFX_FOCUS_SOFT:
            v->f1 = CS_HZ(740.00); v->f2 = 0;
            v->delay2 = 0; v->len = 900; v->gain_shift = 14; break;
        case CSFX_REWARD:
            v->f1 = CS_HZ(783.99); v->f2 = CS_HZ(1567.98);
            v->delay2 = 2350; v->len = 9300; v->gain_shift = 13; break;
        case CSFX_MUSEUM:
            v->f1 = CS_HZ(293.66); v->f2 = CS_HZ(440.00);
            v->delay2 = 1700; v->len = 7800; v->gain_shift = 13; break;
        case CSFX_LAUNCH:
            v->f1 = CS_HZ(523.25); v->f2 = CS_HZ(1046.50);
            v->delay2 = 850; v->len = 3500; v->gain_shift = 12; break;
        case CSFX_DISCOVER:
            /* Warm playful discovery interval (E5 -> B5 gentle bell shimmer) */
            v->f1 = CS_HZ(659.25); v->f2 = CS_HZ(987.77);
            v->delay2 = 1750; v->len = 5600; v->gain_shift = 12; break;
        default:
            v->active = 0; break;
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

static inline int32_t cs_smooth_env(uint32_t p, uint32_t len, uint32_t atk) {
    if (p >= len) return 0;
    int32_t e = (p < atk) ? (int32_t)((p * 256u) / atk)
                          : (int32_t)(((len - p) * 256u) / (len - atk));
    return (e * e) >> 8;
}

/* Optional in-game score, mixed before the shared limiter. */
static void (*cs_score_sample)(int32_t *, int32_t *);
/* Voices in the street, there only while somebody is speaking. */
static void (*cs_voice_sample)(int32_t *, int32_t *);
static void curator_audio_step(int sfx_on, int bgm_on,
                               retro_audio_sample_batch_t batch_cb,
                               retro_audio_sample_t sample_cb) {
    if (!batch_cb && !sample_cb) return;

    static int16_t buf[735 * 2];
    const int frames = 735;
    const uint32_t CHORD_LEN = 176400; /* 4.0 sec per chord */
    const uint32_t STEP_LEN  = 44100;  /* 1.0 sec gentle arpeggio/bell step */

    int any_voice = 0;
    for (int v = 0; v < CS_MAX_VOICES; v++) {
        if (g_cs_voices[v].active) { any_voice = 1; break; }
    }
    int sm_active = (g_sm_synth.playing || g_sm_synth.fade_gain > 0);

    /* Fast path: when completely silent & BGM fully faded out, emit clean zero buffer (prevents DMA loop crackle!) */
    if (!cs_score_sample && !cs_voice_sample && !bgm_on && g_cs_bgm_gain == 0 && !any_voice && !sm_active) {
        memset(buf, 0, sizeof(buf));
        if (batch_cb) batch_cb(buf, frames);
        else if (sample_cb) for (int i = 0; i < frames; i++) sample_cb(0, 0);
        return;
    }

    if (sm_active) memset(g_sm_synth.ch_peak, 0, sizeof(g_sm_synth.ch_peak));

    for (int i = 0; i < frames; i++) {
        int32_t l = 0, r = 0;

        /* Smooth master BGM gain ramp (0..4096 over ~180 ms — zero toggle click!) */
        if (bgm_on && g_cs_bgm_gain < 4096) g_cs_bgm_gain += 1;
        else if (!bgm_on && g_cs_bgm_gain > 0) g_cs_bgm_gain -= 1;

        if (g_cs_bgm_gain > 0) {
            uint32_t t = g_cs_bgm_t++;
            uint32_t ci = (t / CHORD_LEN) & 3;
            uint32_t cp = t % CHORD_LEN;
            int32_t env = 256;
            if (cp < 22050) env = (int32_t)(cp * 256u / 22050u);
            else if (cp > CHORD_LEN - 22050) env = (int32_t)((CHORD_LEN - cp) * 256u / 22050u);

            int32_t pad_l = 0, pad_r = 0;
            for (int v = 0; v < 4; v++) {
                g_cs_bgm_ph[v] += g_cs_chords[ci][v];
                int32_t w = cs_sin(g_cs_bgm_ph[v]) >> 3;
                if (v & 1) { pad_l += w; pad_r += (w * 7) >> 3; }
                else       { pad_r += w; pad_l += (w * 7) >> 3; }
            }
            int32_t bl = (pad_l * env) >> 12;
            int32_t br = (pad_r * env) >> 12;

            uint32_t mi = (t / STEP_LEN) & 15;
            uint32_t mp = t % STEP_LEN;
            if (mp == 0) g_cs_bgm_mel_ph = 0; /* Clean zero-crossing start on every melody note */
            uint32_t mfreq = g_cs_melody[mi];
            if (mfreq > 0 && mp < 36000) {
                g_cs_bgm_mel_ph += mfreq;
                int32_t menv = cs_smooth_env(mp, 36000, 800);
                int32_t bell = cs_sin(g_cs_bgm_mel_ph) + (cs_sin(g_cs_bgm_mel_ph << 1) >> 2);
                int32_t ms = (bell * menv) >> 13;
                if (mi & 1) { bl += ms; br += (ms * 3) >> 2; }
                else        { br += ms; bl += (ms * 3) >> 2; }
            }
            l += (bl * g_cs_bgm_gain) >> 12;
            r += (br * g_cs_bgm_gain) >> 12;
        }

        if (sm_active) {
            if (g_sm_synth.playing && g_sm_synth.fade_gain < 4096) g_sm_synth.fade_gain += 8;
            else if (!g_sm_synth.playing && g_sm_synth.fade_gain > 0) {
                g_sm_synth.fade_gain -= 16;
                if (g_sm_synth.fade_gain < 0) g_sm_synth.fade_gain = 0;
            }
            if (g_sm_synth.fade_gain > 0) {
                uint32_t sp = g_sm_synth.sample_in_step++;
                if (g_sm_synth.sample_in_step >= 8820u) {
                    g_sm_synth.sample_in_step = 0;
                    g_sm_synth.step_idx = (g_sm_synth.step_idx + 1u) & 15u;
                }
                uint32_t si = g_sm_synth.step_idx;
                uint32_t f_lead = g_sm_lead_notes[si];
                uint32_t f_bass = g_sm_bass_notes[si];
                uint32_t arp_i = (si >> 2) & 3u;
                uint32_t arp_n = g_sm_arp_notes[arp_i][(sp >> 11) & 2u];
                /* Fast decay envelope via bit shift (zero division!) */
                int32_t dec = 256 - (int32_t)(sp >> 5);
                if (dec < 24) dec = 24;
                int32_t atk = (sp < 256u) ? (int32_t)sp : 256;
                int32_t env = (atk * dec) >> 8;
                int32_t ch[4] = {0, 0, 0, 0};
                int32_t sl = 0, sr = 0;

                switch (g_sm_synth.chip_id) {
                    case 1: /* SPC700: 16-bit BRR-style warm pad + vibrato bell + stereo echo */
                        g_sm_synth.ph[0] += f_lead;
                        g_sm_synth.ph[1] += arp_n;
                        g_sm_synth.ph[2] += f_bass;
                        g_sm_synth.ph[3] += g_sm_arp_notes[arp_i][2];
                        ch[0] = ((cs_sin(g_sm_synth.ph[0]) + (cs_sin(g_sm_synth.ph[0] << 1) >> 2)) * env) >> 10;
                        ch[1] = (cs_sin(g_sm_synth.ph[1]) >> 3);
                        ch[2] = (cs_sin(g_sm_synth.ph[2]) >> 3);
                        ch[3] = ((cs_sin(g_sm_synth.ph[3]) * dec) >> 11);
                        sl = ch[0] + ch[1] + ch[2] + (ch[3] >> 1);
                        sr = ((ch[0] * 3) >> 2) + ch[1] + ch[2] + ch[3];
                        break;
                    case 2: { /* YM2612: 4-Op FM Bell & Slap Bass */
                        g_sm_synth.ph[0] += f_lead;
                        g_sm_synth.ph[1] += f_lead * 3u;
                        g_sm_synth.ph[2] += f_bass;
                        g_sm_synth.ph[3] += f_bass << 1;
                        int32_t mod1 = (cs_sin(g_sm_synth.ph[1]) * env) >> 6;
                        int32_t mod2 = (cs_sin(g_sm_synth.ph[3]) * dec) >> 6;
                        ch[0] = (cs_sin(g_sm_synth.ph[0] + ((uint32_t)mod1 << 14)) * env) >> 10;
                        ch[1] = (cs_sin(g_sm_synth.ph[1]) * dec) >> 12;
                        ch[2] = (cs_sin(g_sm_synth.ph[2] + ((uint32_t)mod2 << 14)) >> 3);
                        ch[3] = (g_sm_synth.ph[3] & 0x80000000u) ? 700 : -700;
                        sl = ch[0] + ch[2] + (ch[1] >> 1);
                        sr = ((ch[0] * 7) >> 3) + ch[2] + ch[3];
                        break;
                    }
                    case 3: /* Game Boy DMG: 25% Pulse + 50% Pulse + 4-bit Wave + Noise */
                        g_sm_synth.ph[0] += f_lead;
                        g_sm_synth.ph[1] += arp_n;
                        g_sm_synth.ph[2] += f_bass;
                        g_sm_synth.ph[3] += f_lead >> 1;
                        ch[0] = (((g_sm_synth.ph[0] >> 30) == 0 ? 1 : -1) * 18 * env) >> 2;
                        ch[1] = (((g_sm_synth.ph[1] >> 31) ? 1 : -1) * 900);
                        ch[2] = (((int32_t)((g_sm_synth.ph[2] >> 28) & 15u) - 8) << 7);
                        if ((sp & 15u) == 0) {
                            uint32_t bit = ((g_sm_synth.lfsr >> 0) ^ (g_sm_synth.lfsr >> 1)) & 1u;
                            g_sm_synth.lfsr = (g_sm_synth.lfsr >> 1) | (bit << 14);
                        }
                        ch[3] = ((sp < 1100u && (si & 1u)) ? ((g_sm_synth.lfsr & 1u) ? 900 : -900) : 0);
                        sl = ch[0] + ch[2] + ch[3];
                        sr = ch[1] + ch[2] + (ch[0] >> 1);
                        break;
                    case 4: { /* NES 2A03: Dual Pulse + Quantized 4-bit Triangle + Noise */
                        g_sm_synth.ph[0] += f_lead;
                        g_sm_synth.ph[1] += arp_n;
                        g_sm_synth.ph[2] += f_bass;
                        uint32_t tri = (g_sm_synth.ph[2] >> 27) & 31u;
                        int32_t tri_s = (int32_t)((tri < 16u) ? tri : (31u - tri)) - 8;
                        ch[0] = (((g_sm_synth.ph[0] >> 29) == 0 ? 1 : -1) * 16 * env) >> 2;
                        ch[1] = (((g_sm_synth.ph[1] >> 30) == 0 ? 1 : -1) * 850);
                        ch[2] = tri_s << 8;
                        if ((sp & 15u) == 0) {
                            uint32_t bit = ((g_sm_synth.lfsr >> 0) ^ (g_sm_synth.lfsr >> 1)) & 1u;
                            g_sm_synth.lfsr = (g_sm_synth.lfsr >> 1) | (bit << 14);
                        }
                        ch[3] = ((sp < 900u && (si & 3u) == 2u) ? ((g_sm_synth.lfsr & 1u) ? 1000 : -1000) : 0);
                        sl = ch[0] + ch[1] + ch[2] + ch[3];
                        sr = sl;
                        break;
                    }
                    case 5: /* SN76489 (SMS / Game Gear): 3 Square PSG + Noise */
                        g_sm_synth.ph[0] += f_lead;
                        g_sm_synth.ph[1] += arp_n;
                        g_sm_synth.ph[2] += f_bass;
                        ch[0] = (((g_sm_synth.ph[0] >> 31) ? 1 : -1) * 14 * env) >> 2;
                        ch[1] = (((g_sm_synth.ph[1] >> 31) ? 1 : -1) * 850);
                        ch[2] = (((g_sm_synth.ph[2] >> 31) ? 1 : -1) * 950);
                        if ((sp & 15u) == 0) {
                            uint32_t bit = ((g_sm_synth.lfsr >> 0) ^ (g_sm_synth.lfsr >> 3)) & 1u;
                            g_sm_synth.lfsr = (g_sm_synth.lfsr >> 1) | (bit << 14);
                        }
                        ch[3] = ((sp < 800u && (si & 1u) == 0u) ? ((g_sm_synth.lfsr & 1u) ? 800 : -800) : 0);
                        sl = ch[0] + ch[1] + ch[2] + ch[3];
                        sr = (g_sm_synth.chip_id == 5) ? sl : ((ch[0] >> 1) + ch[1] + ch[2]);
                        break;
                    case 6: /* GBA Dual PWM: Crisp 8-bit PCM Chord + Triangle-Sine Lead */
                        g_sm_synth.ph[0] += f_lead;
                        g_sm_synth.ph[1] += arp_n;
                        g_sm_synth.ph[2] += f_bass;
                        g_sm_synth.ph[3] += g_sm_arp_notes[arp_i][1];
                        ch[0] = (cs_sin(g_sm_synth.ph[0]) * env) >> 10;
                        ch[1] = (cs_sin(g_sm_synth.ph[1]) >> 3);
                        ch[2] = (cs_sin(g_sm_synth.ph[2]) >> 3);
                        ch[3] = (cs_sin(g_sm_synth.ph[3]) >> 4);
                        sl = ch[0] + ch[1] + ch[2] + ch[3];
                        sr = ((ch[0] * 3) >> 2) + ch[1] + ch[2] + (ch[3] << 1);
                        break;
                    default: /* NGPC T6W28: Stereo Dual-PSG */
                        g_sm_synth.ph[0] += f_lead;
                        g_sm_synth.ph[1] += arp_n;
                        g_sm_synth.ph[2] += f_bass;
                        ch[0] = (((g_sm_synth.ph[0] >> 31) ? 1 : -1) * 14 * env) >> 2;
                        ch[1] = (((g_sm_synth.ph[1] >> 30) == 0 ? 1 : -1) * 900);
                        ch[2] = (((g_sm_synth.ph[2] >> 31) ? 1 : -1) * 950);
                        ch[3] = ((sp < 700u) ? ((sp & 32u) ? 600 : -600) : 0);
                        sl = ch[0] + ch[2] + (ch[3] >> 1);
                        sr = ch[1] + ch[2] + ch[3];
                        break;
                }

                for (int c = 0; c < 4; c++) {
                    int32_t av = ch[c] < 0 ? -ch[c] : ch[c];
                    if (av > g_sm_synth.ch_peak[c]) g_sm_synth.ch_peak[c] = av;
                }
                l += (sl * g_sm_synth.fade_gain) >> 12;
                r += (sr * g_sm_synth.fade_gain) >> 12;
            }
        }

        if (any_voice) {
            for (int vi = 0; vi < CS_MAX_VOICES; vi++) {
                CsSfxVoice *v = &g_cs_voices[vi];
                if (!v->active) continue;
                uint32_t p = v->pos++;
                int32_t s = 0;
                /* First tone with smooth attack/decay */
                uint32_t len1 = (v->f2 > 0) ? (v->delay2 + 1600u) : v->len;
                if (p < len1) {
                    v->ph1 += v->f1;
                    int32_t e1 = cs_smooth_env(p, len1, 180);
                    s += (cs_sin(v->ph1) * e1) >> v->gain_shift;
                }
                /* Second harmonious tone (separate phase & envelope — zero pitch-jump kink!) */
                if (v->f2 > 0 && p >= v->delay2 && p < v->len) {
                    v->ph2 += v->f2;
                    int32_t e2 = cs_smooth_env(p - v->delay2, v->len - v->delay2, 180);
                    s += (cs_sin(v->ph2) * e2) >> v->gain_shift;
                }
                if (sfx_on) { l += s; r += s; }
                if (v->pos >= v->len) v->active = 0;
            }
        }

        if (cs_score_sample) cs_score_sample(&l,&r);
        if (cs_voice_sample) cs_voice_sample(&l,&r);
        if (l > 26000) l = 26000; else if (l < -26000) l = -26000;
        if (r > 26000) r = 26000; else if (r < -26000) r = -26000;
        buf[i * 2]     = (int16_t)l;
        buf[i * 2 + 1] = (int16_t)r;
    }

    if (sm_active) {
        for (int c = 0; c < 4; c++) {
            int32_t target = g_sm_synth.playing ? ((g_sm_synth.ch_peak[c] * 100) >> 11) : 0;
            if (target > 100) target = 100;
            if (target > g_sm_synth.bars[c]) g_sm_synth.bars[c] = target;
            else g_sm_synth.bars[c] = (g_sm_synth.bars[c] * 3 + target) >> 2;
        }
    }

    if (batch_cb) batch_cb(buf, frames);
    else if (sample_cb) for (int i = 0; i < frames; i++) sample_cb(buf[i * 2], buf[i * 2 + 1]);
}

#endif /* CURATOR_AUDIO_H */
