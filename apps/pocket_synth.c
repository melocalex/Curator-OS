/*
 * Pocket Synth — 4-Track Chiptune Step Sequencer & Live Synth for R36HD
 * Controls:
 *   D-Pad : Move cursor on 16-step x 4-track grid
 *   A     : Toggle step on/off
 *   B     : Play / Pause sequencer
 *   X / Y : Raise / Lower note pitch on Lead/Bass tracks (or cycle preset on drum rows)
 *   L / R : Decrease / Increase BPM
 *   START : Cycle Lead waveform (PULSE / SAW / TRI / FM)
 *   SELECT: Load next preset groove
 */
#define R36_APP_NAME "Pocket Synth"
#define R36_APP_VERSION "1.0"
#define R36_WIDTH 320
#define R36_HEIGHT 240

#include <stdio.h>
#include "r36hd_app.h"

#define TRACKS 4
#define STEPS 16

static uint8_t grid[TRACKS][STEPS];
static uint8_t notes[TRACKS][STEPS]; /* semitone offset from C2/C3 */
static int cur_t = 0, cur_s = 0;
static bool playing = true;
static int bpm = 128;
static int wave_mode = 0; /* 0=PULSE, 1=SAW, 2=TRI, 3=FM */
static int preset_idx = 0;

static double step_phase = 0.0;
static int play_step = 0;

/* Voice states */
static float kick_env = 0, kick_ph = 0;
static float snare_env = 0, hat_env = 0;
static float bass_env = 0, bass_ph = 0, bass_freq = 110.0f;
static float lead_env = 0, lead_ph = 0, lead_mod = 0, lead_freq = 440.0f;
static uint32_t rng_state = 0x12345678;

static int16_t scope_buf[160];

static inline float noise_f(void) {
    rng_state = rng_state * 1664525u + 1013904223u;
    return ((int32_t)rng_state / 2147483648.0f);
}

static float midi_to_hz(int midi) {
    return 440.0f * powf(2.0f, (midi - 69) / 12.0f);
}

static void load_preset(int p) {
    memset(grid, 0, sizeof(grid));
    for (int s = 0; s < STEPS; s++) {
        notes[0][s] = 0;
        notes[1][s] = 0;
        notes[2][s] = 36; /* C2 */
        notes[3][s] = 60; /* C4 */
    }
    if (p % 3 == 0) {
        /* Synthwave / Acid groove */
        uint8_t k[16] = {1,0,0,0, 1,0,0,0, 1,0,0,0, 1,0,1,0};
        uint8_t h[16] = {0,0,1,0, 1,0,1,0, 0,0,1,0, 1,0,1,1};
        uint8_t b[16] = {1,0,1,0, 0,0,1,0, 1,0,1,0, 0,1,0,1};
        uint8_t bn[16]= {36,36,36,36, 39,39,39,39, 41,41,41,41, 43,43,39,43};
        uint8_t l[16] = {1,0,0,1, 0,0,1,0, 0,1,0,0, 1,0,1,0};
        uint8_t ln[16]= {60,60,60,63, 60,60,67,60, 60,65,60,60, 63,60,67,72};
        for (int s = 0; s < 16; s++) {
            grid[0][s] = k[s]; grid[1][s] = h[s];
            grid[2][s] = b[s]; notes[2][s] = bn[s];
            grid[3][s] = l[s]; notes[3][s] = ln[s];
        }
        bpm = 128;
    } else if (p % 3 == 1) {
        /* Fast Chiptune Arpeggio */
        uint8_t k[16] = {1,0,0,1, 0,0,1,0, 1,0,0,1, 0,1,0,0};
        uint8_t h[16] = {0,1,1,0, 1,1,0,1, 0,1,1,0, 1,0,1,1};
        uint8_t b[16] = {1,1,0,1, 1,0,1,0, 1,1,0,1, 0,1,1,0};
        uint8_t bn[16]= {33,33,33,36, 33,33,40,33, 38,38,38,41, 40,40,38,36};
        uint8_t l[16] = {1,1,1,1, 1,0,1,1, 1,1,1,1, 1,0,1,0};
        uint8_t ln[16]= {57,60,64,69, 64,60,67,64, 62,65,69,74, 72,69,67,64};
        for (int s = 0; s < 16; s++) {
            grid[0][s] = k[s]; grid[1][s] = h[s];
            grid[2][s] = b[s]; notes[2][s] = bn[s];
            grid[3][s] = l[s]; notes[3][s] = ln[s];
        }
        bpm = 144;
    } else {
        /* Lo-Fi Chill */
        uint8_t k[16] = {1,0,0,0, 0,0,0,1, 0,0,1,0, 0,0,0,0};
        uint8_t h[16] = {0,0,1,0, 1,0,1,0, 0,0,1,0, 1,0,0,1};
        uint8_t b[16] = {1,0,0,0, 0,0,1,0, 1,0,0,0, 0,0,1,0};
        uint8_t bn[16]= {38,38,38,38, 38,38,41,41, 43,43,43,43, 43,43,40,40};
        uint8_t l[16] = {1,0,0,0, 1,0,0,1, 0,0,1,0, 0,1,0,0};
        uint8_t ln[16]= {62,62,62,62, 65,65,65,69, 69,69,67,67, 67,64,64,64};
        for (int s = 0; s < 16; s++) {
            grid[0][s] = k[s]; grid[1][s] = h[s];
            grid[2][s] = b[s]; notes[2][s] = bn[s];
            grid[3][s] = l[s]; notes[3][s] = ln[s];
        }
        bpm = 96;
    }
}

static void trigger_step(int s) {
    if (grid[0][s]) { kick_env = 1.0f; kick_ph = 0.0f; }
    if (grid[1][s]) {
        if (s % 4 == 0 && (s % 8 == 4)) snare_env = 1.0f;
        else hat_env = 0.9f;
    }
    if (grid[2][s]) { bass_env = 1.0f; bass_freq = midi_to_hz(notes[2][s]); }
    if (grid[3][s]) { lead_env = 1.0f; lead_freq = midi_to_hz(notes[3][s]); }
}

static void app_init(void) {
    load_preset(0);
    play_step = 0;
    step_phase = 0.0;
    playing = true;
    trigger_step(0);
}

static void app_frame(const R36Input *in, uint16_t *fb, int16_t *audio, int frames) {
    /* Controls */
    if (in->p_up)    cur_t = (cur_t + TRACKS - 1) % TRACKS;
    if (in->p_down)  cur_t = (cur_t + 1) % TRACKS;
    if (in->p_left)  cur_s = (cur_s + STEPS - 1) % STEPS;
    if (in->p_right) cur_s = (cur_s + 1) % STEPS;
    if (in->p_a) {
        grid[cur_t][cur_s] ^= 1;
        if (grid[cur_t][cur_s]) {
            if (cur_t == 0) kick_env = 1.0f;
            if (cur_t == 1) hat_env = 1.0f;
            if (cur_t == 2) { bass_env = 1.0f; bass_freq = midi_to_hz(notes[2][cur_s]); }
            if (cur_t == 3) { lead_env = 1.0f; lead_freq = midi_to_hz(notes[3][cur_s]); }
        }
    }
    if (in->p_b)     playing = !playing;
    if (in->p_x && cur_t >= 2) {
        if (notes[cur_t][cur_s] < 84) notes[cur_t][cur_s]++;
        grid[cur_t][cur_s] = 1;
        if (cur_t == 2) { bass_env = 1.0f; bass_freq = midi_to_hz(notes[2][cur_s]); }
        else            { lead_env = 1.0f; lead_freq = midi_to_hz(notes[3][cur_s]); }
    }
    if (in->p_y && cur_t >= 2) {
        if (notes[cur_t][cur_s] > 24) notes[cur_t][cur_s]--;
        grid[cur_t][cur_s] = 1;
        if (cur_t == 2) { bass_env = 1.0f; bass_freq = midi_to_hz(notes[2][cur_s]); }
        else            { lead_env = 1.0f; lead_freq = midi_to_hz(notes[3][cur_s]); }
    }
    if (in->p_l && bpm > 60)  bpm -= 4;
    if (in->p_r && bpm < 200) bpm += 4;
    if (in->p_start)  wave_mode = (wave_mode + 1) % 4;
    if (in->p_select) { preset_idx = (preset_idx + 1) % 3; load_preset(preset_idx); }

    /* Audio synthesis (44.1 kHz stereo) */
    double samples_per_step = (60.0 / (double)bpm / 4.0) * (double)R36_SAMPLE_RATE;
    const float inv_sr = 1.0f / (float)R36_SAMPLE_RATE;

    for (int i = 0; i < frames; i++) {
        if (playing) {
            step_phase += 1.0;
            if (step_phase >= samples_per_step) {
                step_phase -= samples_per_step;
                play_step = (play_step + 1) % STEPS;
                trigger_step(play_step);
            }
        }

        float mix = 0.0f;
        /* Kick: pitch-swept sine */
        if (kick_env > 0.001f) {
            float kf = 45.0f + 135.0f * kick_env * kick_env;
            kick_ph += kf * inv_sr * 6.283185f;
            mix += sinf(kick_ph) * kick_env * 0.45f;
            kick_env *= 0.99935f;
        }
        /* Snare / Hat */
        if (snare_env > 0.001f) {
            mix += noise_f() * snare_env * 0.30f;
            snare_env *= 0.9990f;
        }
        if (hat_env > 0.001f) {
            mix += noise_f() * hat_env * 0.18f;
            hat_env *= 0.9978f;
        }
        /* Bass: punchy saw/square blend */
        if (bass_env > 0.001f) {
            bass_ph += bass_freq * inv_sr;
            if (bass_ph >= 1.0f) bass_ph -= 1.0f;
            float saw = bass_ph * 2.0f - 1.0f;
            float sq  = bass_ph < 0.5f ? 1.0f : -1.0f;
            mix += (0.6f * saw + 0.4f * sq) * bass_env * 0.28f;
            bass_env *= 0.99965f;
        }
        /* Lead: selectable waveform */
        if (lead_env > 0.001f) {
            lead_ph += lead_freq * inv_sr;
            if (lead_ph >= 1.0f) lead_ph -= 1.0f;
            float v = 0.0f;
            if (wave_mode == 0) v = lead_ph < 0.25f ? 1.0f : -1.0f; /* 25% pulse */
            else if (wave_mode == 1) v = lead_ph * 2.0f - 1.0f;     /* saw */
            else if (wave_mode == 2) v = 1.0f - 4.0f * fabsf(lead_ph - 0.5f); /* tri */
            else {
                lead_mod += lead_freq * 2.0f * inv_sr;
                if (lead_mod >= 1.0f) lead_mod -= 1.0f;
                v = sinf(lead_ph * 6.283185f + 2.2f * sinf(lead_mod * 6.283185f));
            }
            mix += v * lead_env * 0.24f;
            lead_env *= 0.99972f;
        }

        if (mix > 0.95f) mix = 0.95f;
        if (mix < -0.95f) mix = -0.95f;
        int16_t s16 = (int16_t)(mix * 28000.0f);
        audio[i * 2 + 0] = s16;
        audio[i * 2 + 1] = s16;
        if (i < 160) scope_buf[i] = s16;
    }

    /* ---------------- Render 320x240 UI ---------------- */
    uint16_t bg     = r36_rgb(12, 13, 19);
    uint16_t panel  = r36_rgb(22, 24, 34);
    uint16_t border = r36_rgb(44, 48, 66);
    uint16_t text   = r36_rgb(235, 240, 250);
    uint16_t muted  = r36_rgb(130, 140, 165);
    uint16_t accent = r36_rgb(155, 95, 255);
    uint16_t green  = r36_rgb(35, 220, 145);
    uint16_t tcol[4] = {
        r36_rgb(245, 85, 115),
        r36_rgb(250, 185, 45),
        r36_rgb(55, 195, 250),
        r36_rgb(165, 105, 255),
    };
    const char *tnames[4] = {"KCK", "HAT", "BAS", "LED"};
    const char *wnames[4] = {"PULSE", "SAW", "TRI", "FM"};

    r36_clear(fb, bg);

    /* Header bar */
    r36_rect(fb, 0, 0, 320, 22, panel);
    r36_rect(fb, 0, 22, 320, 1, border);
    r36_text(fb, 8, 7, "POCKET SYNTH", accent, 1);

    char hdr[64];
    snprintf(hdr, sizeof(hdr), "BPM:%d %s %s", bpm, wnames[wave_mode], playing ? "PLAY" : "STOP");
    r36_text(fb, 118, 7, hdr, playing ? green : muted, 1);

    /* Oscilloscope panel */
    r36_rect(fb, 8, 29, 304, 44, r36_rgb(8, 12, 16));
    r36_box(fb, 8, 29, 304, 44, border);
    r36_rect(fb, 9, 51, 302, 1, r36_rgb(24, 34, 42));
    for (int i = 0; i < 150; i++) {
        int x0 = 10 + i * 2;
        int y0 = 51 - (scope_buf[i] * 18) / 28000;
        int y1 = 51 - (scope_buf[i + 1] * 18) / 28000;
        r36_line(fb, x0, y0, x0 + 2, y1, green);
    }

    /* 16-Step Sequencer Grid */
    int gx = 34, gy = 84, cw = 17, ch = 26;
    /* Step playhead indicator */
    for (int s = 0; s < STEPS; s++) {
        int sx = gx + s * cw;
        uint16_t dot = (s == play_step && playing) ? green : ((s % 4 == 0) ? muted : border);
        r36_rect(fb, sx + 4, gy - 6, 8, 3, dot);
    }

    for (int t = 0; t < TRACKS; t++) {
        int ty = gy + t * (ch + 4);
        r36_text(fb, 8, ty + 9, tnames[t], t == cur_t ? text : tcol[t], 1);
        for (int s = 0; s < STEPS; s++) {
            int sx = gx + s * cw;
            bool on = grid[t][s] != 0;
            bool is_play = playing && (s == play_step);
            uint16_t fill = on ? tcol[t] : ((s % 4 == 0) ? r36_rgb(28, 31, 44) : panel);
            if (is_play && on) fill = text;
            r36_rect(fb, sx + 1, ty + 1, cw - 3, ch - 3, fill);
            if (is_play && !on) r36_box(fb, sx + 1, ty + 1, cw - 3, ch - 3, green);
            if (t == cur_t && s == cur_s) {
                r36_box(fb, sx, ty, cw - 1, ch - 1, text);
                r36_box(fb, sx + 1, ty + 1, cw - 3, ch - 3, text);
            }
            /* Pitch bar inside bass/lead cells */
            if (on && t >= 2) {
                int ph = (notes[t][s] - 24) * (ch - 8) / 60;
                if (ph < 2) ph = 2;
                if (ph > ch - 8) ph = ch - 8;
                r36_rect(fb, sx + 4, ty + ch - 4 - ph, cw - 9, 2, bg);
            }
        }
    }

    /* Footer controls hint */
    r36_rect(fb, 0, 210, 320, 30, panel);
    r36_rect(fb, 0, 210, 320, 1, border);
    r36_text(fb, 8, 216, "A:STEP B:PLAY X/Y:NOTE L/R:BPM", muted, 1);
    char foot[64];
    snprintf(foot, sizeof(foot), "START:WAVE  SELECT:PRESET %d/3", preset_idx + 1);
    r36_text(fb, 8, 228, foot, text, 1);
}
