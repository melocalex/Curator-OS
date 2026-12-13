/*
 * curator_hw_power.h — R36HD Battery ADC, Charging Detection & Idle Power-Off HUD
 *
 * Reads the HiChip HC16xx persistent ADC device nodes verified from stock cubevol & dtb.bin:
 *   /dev/check_adc1 : battery voltage (<=64 -> 0%, 153 -> 50%, >=180 -> 100%)
 *   /dev/check_adc5 : USB charge-sense ADC (>=64 -> charging on DC port)
 *
 * Keeps fds open O_RDWR once (per cubevol battery_adc_init) because re-opening the
 * HC16xx check_adc nodes per poll is unreliable. On macOS / desktop builds without
 * /dev/check_adc*, returns pct = -1 cleanly (HUD widget hidden; zero fake readings),
 * unless CURATOR_MOCK_BATT is explicitly set by automated QA tests.
 */
#ifndef CURATOR_HW_POWER_H
#define CURATOR_HW_POWER_H

#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>

typedef struct {
    int  pct;           /* -1 = unavailable (desktop), 0..100 = live battery % */
    int  charging;      /* 0 = battery, 1 = USB DC charging detected */
    int  raw_v;         /* raw 0..255 from /dev/check_adc1 */
    int  raw_chg;       /* raw 0..255 from /dev/check_adc5 */
    int  initialized;
    uint32_t poll_tick;
} CuratorHwPower;

static CuratorHwPower g_hw_power = { -1, 0, -1, -1, 0, 0 };

static int hw_power_raw_to_pct(int raw) {
    /* R36SX / R36HD pack curve (verified against TreeFrogUI & stock cubevol) */
    if (raw <= 64) return 0;
    if (raw <= 153) return (raw - 64) * 50 / (153 - 64);
    if (raw < 180) return 50 + (raw - 153) * 50 / (180 - 153);
    return 100;
}

static int hw_power_read_adc(int slot) {
#ifdef __linux__
    static int fd[2] = { -2, -2 };
    static const char *nodes[2] = { "/dev/check_adc1", "/dev/check_adc5" };
    if (slot < 0 || slot > 1) return -1;
    if (fd[slot] == -2) fd[slot] = open(nodes[slot], O_RDWR);
    if (fd[slot] < 0) return -1;
    unsigned char b = 0;
    if (lseek(fd[slot], 0, SEEK_SET) < 0) return -1;
    ssize_t n = read(fd[slot], &b, 1);
    return (n == 1) ? (int)b : -1;
#else
    (void)slot;
    return -1;
#endif
}

/* Poll hardware ADC every ~2s (120 frames). Returns 1 if displayed state changed. */
static int hw_power_poll(void) {
    if (g_hw_power.initialized && (++g_hw_power.poll_tick % 120u) != 0)
        return 0;

    int prev_pct = g_hw_power.pct;
    int prev_chg = g_hw_power.charging;
    g_hw_power.initialized = 1;

    /* Optional QA hook (never active in production unless explicitly set in env) */
    const char *mb = getenv("CURATOR_MOCK_BATT");
    if (mb && *mb) {
        int v = atoi(mb);
        if (v < 0) v = 0;
        if (v > 100) v = 100;
        g_hw_power.pct = v;
        const char *mc = getenv("CURATOR_MOCK_CHG");
        g_hw_power.charging = (mc && atoi(mc) != 0) ? 1 : 0;
        return (g_hw_power.pct != prev_pct || g_hw_power.charging != prev_chg);
    }

    int a1 = hw_power_read_adc(0);
    int a5 = hw_power_read_adc(1);
    g_hw_power.raw_v = a1;
    g_hw_power.raw_chg = a5;
    if (a1 >= 0) {
        int np = hw_power_raw_to_pct(a1);
        /* 2% deadband hysteresis so ADC jitter doesn't flicker the percentage */
        if (prev_pct < 0 || abs(np - prev_pct) >= 2 || np == 0 || np == 100)
            g_hw_power.pct = np;
    } else {
        g_hw_power.pct = -1;
    }
    g_hw_power.charging = (a5 >= 64) ? 1 : 0;

    return (g_hw_power.pct != prev_pct || g_hw_power.charging != prev_chg);
}

static int hw_power_is_charging(void) {
    return g_hw_power.charging ? 1 : 0;
}

static int hw_power_pct(void) {
    return g_hw_power.pct;
}

/*
 * Draw compact Battery + Charging HUD widget right-aligned ending at right_x.
 * Returns the left X edge consumed (or right_x unchanged if ADC unavailable).
 */
static int render_top_battery(const CuratorPalette *P, int right_x) {
    if (g_hw_power.pct < 0) return right_x;

    int pct = g_hw_power.pct;
    int chg = g_hw_power.charging;
    char pstr[12];
    snprintf(pstr, sizeof(pstr), "%d%%", pct);
    int tw = typo_measure(TYPE_BADGE, pstr);

    int icon_w = 20; /* 18px body + 2px terminal nub */
    int bolt_w = chg ? 9 : 0;
    int total_w = bolt_w + icon_w + 4 + tw;
    int x0 = right_x - total_w;

    uint16_t fill_c = chg ? P->positive :
                      (pct <= 12 ? P->error :
                      (pct <= 25 ? P->warning : P->positive));
    uint16_t rim_c  = chg ? P->positive : (pct <= 12 ? P->error : P->text2);

    int ix = x0;
    /* Crisp pixel lightning bolt when charging on DC port */
    if (chg) {
        int bx = ix + 1, by = 13;
        fill_rect(g_fb, bx + 3, by + 0, 3, 2, P->positive);
        fill_rect(g_fb, bx + 2, by + 2, 3, 2, P->positive);
        fill_rect(g_fb, bx + 0, by + 4, 6, 2, P->positive);
        fill_rect(g_fb, bx + 2, by + 6, 3, 2, P->positive);
        fill_rect(g_fb, bx + 1, by + 8, 3, 2, P->positive);
        ix += bolt_w;
    }

    /* Battery shell (18x10) + positive terminal nub (2x4) */
    int iy = 14;
    fill_rect(g_fb, ix, iy, 18, 1, rim_c);
    fill_rect(g_fb, ix, iy + 9, 18, 1, rim_c);
    fill_rect(g_fb, ix, iy, 1, 10, rim_c);
    fill_rect(g_fb, ix + 17, iy, 1, 10, rim_c);
    fill_rect(g_fb, ix + 18, iy + 3, 2, 4, rim_c);

    int fw = (pct * 14 + 50) / 100;
    if (pct > 0 && fw < 1) fw = 1;
    if (fw > 14) fw = 14;
    if (fw > 0) fill_rect(g_fb, ix + 2, iy + 2, fw, 6, fill_c);

    draw_role_text(g_fb, ix + icon_w + 4, 13, tw + 2, pstr,
                   chg ? P->positive : (pct <= 12 ? P->error : P->text2), TYPE_BADGE);
    return x0 - 8;
}

/* Draw subtle bottom-center Auto Power-Off countdown toast in the last 30s of idle */
static void render_idle_poweroff_banner(const CuratorPalette *P, int secs_left) {
    int pt = (g_prefs.language == LANG_PT);
    char msg[128];
    if (pt) {
        snprintf(msg, sizeof(msg),
                 "Desligando por inatividade em %ds · Pressione qualquer botão", secs_left);
    } else {
        snprintf(msg, sizeof(msg),
                 "Auto power-off in %ds · Press any button to cancel", secs_left);
    }
    int mw = typo_measure(TYPE_META, msg) + 28;
    if (mw > C_W - 24) mw = C_W - 24;
    int mx = (C_W - mw) / 2;
    int my = C_H - 76;
    fill_rounded(g_fb, mx, my, mw, 36, 8, P->surface, 245);
    stroke_rounded(g_fb, mx, my, mw, 36, 8, 2, P->warning);
    draw_role_text(g_fb, mx + 14, my + 10, mw - 28, msg, P->text, TYPE_META);
}

#endif /* CURATOR_HW_POWER_H */
