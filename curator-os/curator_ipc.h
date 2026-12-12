/*
 * curator_ipc.h - Shared-memory IPC between Curator OS (frogui), input.c,
 * and curator_usb_bridge (/dev/mtp_usb live Mac mirror + remote controller).
 *
 * Lives in tmpfs (/tmp/curator_fb, /tmp/curator_virt_joy) so zero SD I/O
 * ever occurs during mirroring or virtual input injection.
 */
#ifndef CURATOR_IPC_H
#define CURATOR_IPC_H

#include <stdint.h>
#include <time.h>

#define CURATOR_FB_SHM_PATH     "/tmp/curator_fb"
#define CURATOR_VJOY_SHM_PATH   "/tmp/curator_virt_joy"
#define CURATOR_USB_STATE_PATH  "/tmp/curator_usb_state"

#define CURATOR_FB_MAGIC        0x43464231u /* "CFB1" */
#define CURATOR_VJOY_MAGIC      0x434A4F59u /* "CJOY" */

#define CURATOR_FB_W            640u
#define CURATOR_FB_H            480u
#define CURATOR_FB_PIXELS       (CURATOR_FB_W * CURATOR_FB_H)

typedef struct {
    uint32_t magic;
    uint32_t width;
    uint32_t height;
    volatile uint32_t seq;
    volatile uint32_t active;
    uint32_t reserved[11];
    uint16_t pixels[CURATOR_FB_PIXELS];
} CuratorFbShm;

typedef struct {
    volatile uint32_t magic;
    volatile uint32_t raw_mask;     /* raw bitmask matching input.c default_bits */
    volatile uint64_t expires_ms;   /* CLOCK_MONOTONIC deadline; auto-releases on disconnect */
    volatile uint32_t seq;
    volatile uint32_t click_x;      /* 0..639 click coordinate */
    volatile uint32_t click_y;      /* 0..479 click coordinate */
    volatile uint32_t click_seq;    /* incremented on every remote click */
    uint32_t reserved[8];
} CuratorVirtJoy;

static inline uint64_t curator_mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + (uint64_t)(ts.tv_nsec / 1000000ull);
}

#endif /* CURATOR_IPC_H */
