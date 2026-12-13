/*
 * curator_poweroff.c — Bulletproof Hardware Power-Off for HiChip HC16xx (R36HD / R36SX)
 *
 * Verified directly from stock R36HD dtb.bin and /usr/bin/cubevol disassembly:
 *   - /proc/device-tree/panel/power-button = GPIO 14 (active-low long press polled by cubevol)
 *   - /proc/device-tree/panel/power-pin    = GPIO 1  (PMIC battery power-hold latch; LOW = power cut!)
 *   - HC16xx GPIO base at physical 0x18800000:
 *       Bank 0 (GPIO  0..31):  base + 0x0044  (OUT_DATA = +0x10 -> 0x54, OE = +0x14 -> 0x58)
 *       Bank 1 (GPIO 32..63):  base + 0x00c4  (OUT_DATA = +0x10 -> 0xd4, OE = +0x14 -> 0xd8)
 *       Bank 2 (GPIO 64..95):  base + 0x00e4  (OUT_DATA = +0x10 -> 0xf4, OE = +0x14 -> 0xf8)
 *       Bank 3 (GPIO 96..127): base + 0x0344  (OUT_DATA = +0x10 -> 0x354, OE = +0x14 -> 0x358)
 *
 * Sequence:
 *   1. sync() twice to flush saves, RTC clock, and SD filesystem metadata.
 *   2. Stage 1: Simulate physical 4-second long-press on power-button so cubevol performs
 *      its clean factory shutdown (mutes audio, shows cubepoweroff.bmp, blanks LCD, cuts power-pin).
 *   3. Stage 2 (Fallback if still alive after 5s — e.g. cubevol died/missed it):
 *      Release power-button, turn off /dev/backlight & blank /dev/fb0 + /dev/fb1, sync(),
 *      and DIRECTLY drive power-pin (GPIO 1) LOW to physically disconnect battery power.
 *   4. Stage 3 (If USB 5V keeps SoC alive even with battery disconnected):
 *      Call Linux reboot(RB_POWER_OFF) / reboot(RB_HALT_SYSTEM) so zhijack never respawns the UI.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/reboot.h>
#include <linux/fb.h>

#define HC16XX_GPIO_PHYS 0x18800000u
#define HC16XX_GPIO_LEN  0x1000u

static const uint32_t g_bank_off[4] = { 0x0044u, 0x00c4u, 0x00e4u, 0x0344u };
static volatile uint8_t *g_gpio_base = NULL;
static int g_btn_pin = 14;

static int read_dt_u32(const char *path, int fallback) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return fallback;
    uint8_t b[4];
    ssize_t n = read(fd, b, 4);
    close(fd);
    if (n != 4) return fallback;
    uint32_t v = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
                 ((uint32_t)b[2] << 8)  | (uint32_t)b[3];
    if (v >= 128u) return fallback;
    return (int)v;
}

static void gpio_drive(int pin, int output_enable, int value) {
    if (!g_gpio_base || pin < 0 || pin >= 128) return;
    uint32_t bank = (uint32_t)pin >> 5;
    uint32_t mask = 1u << ((uint32_t)pin & 31u);
    volatile uint32_t *reg_data = (volatile uint32_t *)(g_gpio_base + g_bank_off[bank] + 0x10u);
    volatile uint32_t *reg_oe   = (volatile uint32_t *)(g_gpio_base + g_bank_off[bank] + 0x14u);

    if (value) *reg_data |= mask;
    else       *reg_data &= ~mask;

    if (output_enable) *reg_oe |= mask;
    else               *reg_oe &= ~mask;
}

static void on_sig(int sig) {
    (void)sig;
    if (g_gpio_base) gpio_drive(g_btn_pin, 0, 1);
    _exit(0);
}

static void blank_fb(const char *dev) {
    int fd = open(dev, O_RDWR);
    if (fd < 0) return;
    struct fb_fix_screeninfo fi;
    if (ioctl(fd, FBIOGET_FSCREENINFO, &fi) == 0 && fi.smem_len > 0) {
        void *mem = mmap(NULL, fi.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (mem != MAP_FAILED) {
            memset(mem, 0, fi.smem_len);
            munmap(mem, fi.smem_len);
        }
    }
    close(fd);
}

int main(int argc, char **argv) {
    int force_direct = (argc > 1 && strcmp(argv[1], "--direct") == 0);
    int btn_pin = read_dt_u32("/proc/device-tree/panel/power-button", 14);
    int pwr_pin = read_dt_u32("/proc/device-tree/panel/power-pin", 1);
    g_btn_pin = btn_pin;

    sync();
    sync();

    int memfd = open("/dev/mem", O_RDWR | O_SYNC);
    if (memfd >= 0) {
        void *map = mmap(NULL, HC16XX_GPIO_LEN, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, HC16XX_GPIO_PHYS);
        close(memfd);
        if (map != MAP_FAILED) {
            g_gpio_base = (volatile uint8_t *)map;
            signal(SIGTERM, on_sig);
            signal(SIGINT, on_sig);

            /* Stage 1: Trigger factory cubevol long-press shutdown (shows cubepoweroff.bmp + mutes audio) */
            if (!force_direct) {
                gpio_drive(btn_pin, 1, 0);
                sync();
                sleep(4);
                gpio_drive(btn_pin, 0, 1);
                sleep(1);
            }

            /* Stage 2: Still alive! Blank display & directly drop hardware power-hold latch (power-pin = 0) */
            blank_fb("/dev/fb1");
            blank_fb("/dev/fb0");
            sync();
            sync();
            gpio_drive(pwr_pin, 1, 0);
            usleep(500000);
            gpio_drive(pwr_pin, 1, 0);
            usleep(500000);
        }
    }

    /* Stage 3: USB 5V may still power the SoC — halt kernel cleanly so UI never respawns */
    sync();
    reboot(RB_POWER_OFF);
    reboot(RB_HALT_SYSTEM);
    return 0;
}
