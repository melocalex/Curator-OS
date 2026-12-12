/*
 * curator_hotkeyd.c — Lightweight In-Game Hotkey Helper for Curator OS v5.5 (R36HD)
 *
 * Runs ONLY while a libretro game is active inside picoarch (started & stopped by zhijack.sh).
 * Watches /tmp/joy_key SysV shared memory (read by picoarch, written by cubevol) at 125 Hz
 * (<0.1% CPU) and turns ergonomic single-finger gestures into native picoarch menu / turbo pulses:
 *
 *   --menu-mode=0 : Hold SELECT alone for 650 ms -> opens picoarch in-game menu (FN bit 16)
 *   --menu-mode=1 : Double-tap SELECT within 380 ms -> opens picoarch in-game menu (FN bit 16)
 *   --menu-mode=2 : Press SELECT + L2 together -> opens picoarch in-game menu (FN bit 16)
 *   --menu-mode=3 : Native FN button only (no SELECT remap)
 *   --r2-turbo=1  : Single-press R2 alone -> pulses SELECT+R1 to toggle RPG Fast-Forward!
 *
 * Build (MIPS32r2):
 *   zig cc -target mipsel-linux-gnueabihf.2.17 -mcpu=mips32r2 -mnan=legacy -mfp32 -Os -s \
 *          -o build/curator_hotkeyd tools/curator_hotkeyd.c
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <sys/ipc.h>
#include <sys/shm.h>

static volatile sig_atomic_t g_running = 1;

static void on_sig(int sig) {
    (void)sig;
    g_running = 0;
}

static uint64_t mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

typedef struct {
    int select_bit;
    int start_bit;
    int l2_bit;
    int r2_bit;
    int l1_bit;
    int r1_bit;
    int fn_bit;
} KeyBits;

static void load_keymap(KeyBits *kb) {
    kb->select_bit = 0;
    kb->start_bit  = 3;
    kb->l2_bit     = 8;
    kb->r2_bit     = 9;
    kb->l1_bit     = 10;
    kb->r1_bit     = 11;
    kb->fn_bit     = 16;

    FILE *f = fopen("/mnt/sdcard/sf3000_keymap.txt", "r");
    if (!f) return;
    char name[32];
    int bit = 0;
    while (fscanf(f, "%31s %d", name, &bit) == 2) {
        if (bit < 0 || bit > 30) continue;
        if      (strcmp(name, "SELECT") == 0) kb->select_bit = bit;
        else if (strcmp(name, "START")  == 0) kb->start_bit  = bit;
        else if (strcmp(name, "L2")     == 0) kb->l2_bit     = bit;
        else if (strcmp(name, "R2")     == 0) kb->r2_bit     = bit;
        else if (strcmp(name, "L")      == 0) kb->l1_bit     = bit;
        else if (strcmp(name, "R")      == 0) kb->r1_bit     = bit;
        else if (strcmp(name, "FN")     == 0) kb->fn_bit     = bit;
    }
    fclose(f);
}

/* Overwrite /tmp/joy_key aggressively for `dur_ms` (every 1.5 ms) so picoarch's
 * 60 Hz poll reliably observes the synthetic pulse even while cubevol refreshes GPIO. */
static void pulse_bits(volatile uint32_t *shm, uint32_t add_mask, uint32_t clear_mask, int dur_ms) {
    uint64_t end = mono_ms() + (uint64_t)dur_ms;
    while (g_running && mono_ms() < end) {
        uint32_t v = *shm;
        v = (v & ~clear_mask) | add_mask;
        *shm = v;
        usleep(1500);
    }
    /* Ensure injected bits are cleared cleanly once released */
    uint32_t v = *shm;
    *shm = (v & ~add_mask);
}

int main(int argc, char **argv) {
    int menu_mode = 0; /* 0=hold SELECT, 1=double-tap SELECT, 2=L2+R2, 3=FN native */
    int r2_turbo  = 0; /* 1=tap R2 pulses SELECT+R1 for RPG Fast-Forward toggle */
    int hold_ms   = 650;
    int dtap_ms   = 380;

    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--menu-mode=", 12) == 0) menu_mode = atoi(argv[i] + 12);
        else if (strncmp(argv[i], "--r2-turbo=", 11) == 0) r2_turbo = atoi(argv[i] + 11);
        else if (strncmp(argv[i], "--hold-ms=", 10) == 0) hold_ms = atoi(argv[i] + 10);
        else if (strcmp(argv[i], "--test-menu") == 0) menu_mode = 99;
    }
    if (hold_ms < 250) hold_ms = 250;
    if (hold_ms > 2000) hold_ms = 2000;

    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
    signal(SIGHUP, on_sig);

    KeyBits kb;
    load_keymap(&kb);

    /* Wait briefly for /tmp/joy_key shm to exist if started early */
    volatile uint32_t *shm = NULL;
    for (int tries = 0; tries < 50 && g_running; tries++) {
        key_t k = ftok("/tmp/joy_key", 'a');
        if (k != (key_t)-1) {
            int shmid = shmget(k, 4, 0666);
            if (shmid >= 0) {
                void *p = shmat(shmid, NULL, 0);
                if (p && p != (void *)-1) {
                    shm = (volatile uint32_t *)p;
                    break;
                }
            }
        }
        usleep(50000);
    }
    if (!shm) return 1;

    uint32_t m_sel = (1u << kb.select_bit);
    uint32_t m_l2  = (1u << kb.l2_bit);
    uint32_t m_r2  = (1u << kb.r2_bit);
    uint32_t m_r1  = (1u << kb.r1_bit);
    uint32_t m_fn  = (1u << kb.fn_bit);

    /* One-shot self-test mode: pulse FN immediately and exit */
    if (menu_mode == 99) {
        pulse_bits(shm, m_fn, 0, 140);
        shmdt((const void *)shm);
        return 0;
    }

    int sel_was_down = 0;
    int sel_solo_valid = 0;
    int sel_fired = 0;
    uint64_t sel_down_t = 0;
    uint64_t sel_last_tap_t = 0;

    int l2r2_fired = 0;
    uint64_t l2r2_down_t = 0;

    int r2_was_down = 0;
    uint64_t r2_down_t = 0;
    int r2_combo_dirty = 0;

    uint64_t cooldown_until = 0;

    while (g_running) {
        uint64_t now = mono_ms();
        uint32_t keys = *shm;

        if (now < cooldown_until) {
            sel_was_down = ((keys & m_sel) != 0);
            r2_was_down = ((keys & m_r2) != 0);
            usleep(8000);
            continue;
        }

        int sel_down = ((keys & m_sel) != 0);
        int l2_down  = ((keys & m_l2)  != 0);
        int r2_down  = ((keys & m_r2)  != 0);
        uint32_t other_than_sel = keys & ~(m_sel | m_fn);

        /* --- Mode 0: Hold SELECT alone for hold_ms --- */
        if (menu_mode == 0) {
            if (sel_down) {
                if (!sel_was_down) {
                    sel_down_t = now;
                    sel_solo_valid = (other_than_sel == 0);
                    sel_fired = 0;
                } else {
                    if (other_than_sel != 0) sel_solo_valid = 0; /* e.g. SELECT+R1 or SELECT+B! */
                    if (sel_solo_valid && !sel_fired && (now - sel_down_t) >= (uint64_t)hold_ms) {
                        sel_fired = 1;
                        pulse_bits(shm, m_fn, m_sel, 150);
                        cooldown_until = mono_ms() + 700;
                    }
                }
            } else {
                sel_solo_valid = 0;
                sel_fired = 0;
            }
        }
        /* --- Mode 1: Double-tap SELECT within dtap_ms --- */
        else if (menu_mode == 1) {
            if (sel_down) {
                if (!sel_was_down) {
                    sel_down_t = now;
                    sel_solo_valid = (other_than_sel == 0);
                } else if (other_than_sel != 0) {
                    sel_solo_valid = 0;
                }
            } else if (sel_was_down) {
                /* SELECT just released */
                if (sel_solo_valid && (now - sel_down_t) <= 320) {
                    if (sel_last_tap_t > 0 && (now - sel_last_tap_t) <= (uint64_t)dtap_ms) {
                        sel_last_tap_t = 0;
                        pulse_bits(shm, m_fn, m_sel, 150);
                        cooldown_until = mono_ms() + 700;
                    } else {
                        sel_last_tap_t = now;
                    }
                } else {
                    sel_last_tap_t = 0;
                }
            }
        }
        /* --- Mode 2: SELECT + L2 together (1-hand safe on every console incl. PS1!) --- */
        else if (menu_mode == 2) {
            if (sel_down && l2_down) {
                if (l2r2_down_t == 0) {
                    l2r2_down_t = now;
                    l2r2_fired = 0;
                } else if (!l2r2_fired && (now - l2r2_down_t) >= 70) {
                    l2r2_fired = 1;
                    pulse_bits(shm, m_fn, m_sel | m_l2, 150);
                    cooldown_until = mono_ms() + 700;
                }
            } else {
                l2r2_down_t = 0;
                l2r2_fired = 0;
            }
        }

        /* --- Single-Button RPG Turbo: Tap R2 alone -> pulses SELECT+R1 --- */
        if (r2_turbo) {
            if (r2_down) {
                if (!r2_was_down) {
                    r2_down_t = now;
                    r2_combo_dirty = (l2_down || sel_down);
                } else if (l2_down || sel_down) {
                    r2_combo_dirty = 1;
                }
            } else if (r2_was_down) {
                if (!r2_combo_dirty && (now - r2_down_t) <= 450 && now >= cooldown_until) {
                    /* Pulse SELECT+R1 cleanly so picoarch toggles Fast-Forward */
                    pulse_bits(shm, m_sel | m_r1, 0, 110);
                    cooldown_until = mono_ms() + 300;
                }
            }
        }

        sel_was_down = sel_down;
        r2_was_down = r2_down;
        usleep(8000);
    }

    shmdt((const void *)shm);
    return 0;
}
