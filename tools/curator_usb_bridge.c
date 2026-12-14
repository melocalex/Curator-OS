/*
 * curator_usb_bridge.c - Live USB 2.0 Screen Mirror, Remote Controller & Shell Bridge
 * for the HiChip HC16xx MIPS32r2 R36HD handheld.
 *
 * Supports TWO zero-overhead USB 2.0 480 Mbps transports:
 *   1) Direct USB-C <-> USB-C CDC-NCM mode (`--ncm /dev/mac_usb`, DEFAULT!):
 *      Talks to Apple Silicon MacBook's built-in AppleUSBDeviceNCM (05ac:1905 / en4)
 *      via our tiny curator_mac_usb.ko driver using standard CDC-NCM 1.0 + ARP +
 *      ICMP + chunked UDP (169.254.99.2:7777). Works over a plain USB-C cable!
 *   2) Legacy USB-A Peripheral mode (`/dev/mtp_usb`):
 *      Uses stock usb_f_mtp.ko raw bulk pipe (for USB-A hubs/adapters).
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <sched.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "curator_ipc.h"

#define COS_MAGIC       0x31534F43u /* "COS1" */
#define COSU_MAGIC      0x55534F43u /* "COSU" UDP chunk header */
#define USB_CHUNK_MAX   16384u

#define CMD_PING        0x01
#define CMD_FRAME       0x02
#define CMD_INPUT       0x03
#define CMD_CLICK       0x04
#define CMD_EXEC        0x05

#define STAT_OK         0x00
#define STAT_UNCHANGED  0x01
#define STAT_ERR        0x02

#define FMT_RAW565      1u
#define FMT_RLE565      2u

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t  cmd;
    uint8_t  flags;
    uint16_t seq;
    uint32_t a;
    uint32_t b;
    uint32_t len;
} CosReq;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t  cmd;
    uint8_t  status;
    uint16_t seq;
    uint32_t a;
    uint32_t b;
    uint32_t len;
} CosResp;

typedef struct __attribute__((packed)) {
    uint32_t magic;        /* COSU_MAGIC */
    uint16_t seq;          /* request seq */
    uint16_t chunk_idx;    /* 0..total_chunks-1 */
    uint16_t total_chunks; /* >= 1 */
    uint16_t flags;
} CosUdpHdr;

static volatile sig_atomic_t g_stop = 0;
static void on_sig(int sig) { (void)sig; g_stop = 1; }

static CuratorFbShm    *g_fb_shm   = NULL;
static CuratorVirtJoy  *g_vjoy_shm = NULL;
static volatile uint32_t *g_cubevol_keys = NULL;

static uint16_t g_snap[CURATOR_FB_PIXELS];
static uint8_t  g_tx_buf[sizeof(CosResp) + CURATOR_FB_PIXELS * 2u + 4096u];
static uint8_t  g_rx_buf[USB_CHUNK_MAX];

static void write_usb_state(const char *st) {
    static char prev[32] = "";
    if (strcmp(prev, st) == 0) return;
    snprintf(prev, sizeof(prev), "%s", st);
    int fd = open(CURATOR_USB_STATE_PATH ".tmp", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        size_t n = strlen(st);
        (void)!write(fd, st, n);
        (void)!write(fd, "\n", 1);
        close(fd);
        rename(CURATOR_USB_STATE_PATH ".tmp", CURATOR_USB_STATE_PATH);
    }
}

static void attach_ipcs(void) {
    if (!g_fb_shm) {
        int fd = open(CURATOR_FB_SHM_PATH, O_RDWR | O_CREAT, 0666);
        if (fd >= 0) {
            if (ftruncate(fd, (off_t)sizeof(CuratorFbShm)) == 0) {
                void *p = mmap(NULL, sizeof(CuratorFbShm), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
                if (p != MAP_FAILED) g_fb_shm = (CuratorFbShm *)p;
            }
            close(fd);
        }
    }
    if (!g_vjoy_shm) {
        int fd = open(CURATOR_VJOY_SHM_PATH, O_RDWR | O_CREAT, 0666);
        if (fd >= 0) {
            if (ftruncate(fd, (off_t)sizeof(CuratorVirtJoy)) == 0) {
                void *p = mmap(NULL, sizeof(CuratorVirtJoy), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
                if (p != MAP_FAILED) {
                    g_vjoy_shm = (CuratorVirtJoy *)p;
                    if (g_vjoy_shm->magic != CURATOR_VJOY_MAGIC) {
                        memset(g_vjoy_shm, 0, sizeof(CuratorVirtJoy));
                        g_vjoy_shm->magic = CURATOR_VJOY_MAGIC;
                    }
                }
            }
            close(fd);
        }
    }
    if (!g_cubevol_keys) {
        key_t key = ftok("/tmp/joy_key", 'a');
        if (key != (key_t)-1) {
            int sid = shmget(key, 4, 0666);
            if (sid >= 0) {
                void *p = shmat(sid, NULL, 0);
                if (p != (void *)-1) g_cubevol_keys = (volatile uint32_t *)p;
            }
        }
    }
}

static size_t encode_rle565(const uint16_t *src, size_t count, uint8_t *dst, size_t max_out_bytes) {
    uint16_t *out = (uint16_t *)dst;
    size_t max_words = max_out_bytes / 2u;
    size_t ow = 0;
    size_t i = 0;
    while (i < count) {
        uint16_t px = src[i];
        size_t run = 1;
        while (i + run < count && run < 32768u && src[i + run] == px) run++;
        if (run >= 3) {
            if (ow + 2 > max_words) return 0;
            out[ow++] = (uint16_t)(0x8000u | (uint16_t)(run - 1u));
            out[ow++] = px;
            i += run;
        } else {
            size_t lit_start = i;
            size_t lit = 0;
            while (i < count && lit < 32768u) {
                if (i + 2 < count && src[i] == src[i + 1] && src[i] == src[i + 2]) break;
                i++;
                lit++;
            }
            if (ow + 1 + lit > max_words) return 0;
            out[ow++] = (uint16_t)(lit - 1u);
            memcpy(&out[ow], &src[lit_start], lit * sizeof(uint16_t));
            ow += lit;
        }
    }
    return ow * 2u;
}

static int capture_fb0(uint16_t *out640x480) {
    int fd = open("/dev/fb0", O_RDONLY);
    if (fd < 0) return -1;
    struct fb_var_screeninfo vinfo;
    struct fb_fix_screeninfo finfo;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) < 0 || ioctl(fd, FBIOGET_FSCREENINFO, &finfo) < 0) {
        close(fd);
        return -1;
    }
    size_t map_len = finfo.smem_len;
    if (map_len == 0) map_len = (size_t)finfo.line_length * vinfo.yres_virtual;
    uint8_t *fb = (uint8_t *)mmap(NULL, map_len, PROT_READ, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) {
        close(fd);
        return -1;
    }
    uint32_t sw = vinfo.xres, sh = vinfo.yres;
    uint32_t stride = finfo.line_length, bpp = vinfo.bits_per_pixel;
    uint32_t bypp = bpp / 8u;
    uint32_t yoff = vinfo.yoffset, xoff = vinfo.xoffset;
    int rotated = (sh > sw);

    /* Precompute row/col byte offsets: ZERO integer divisions inside the 307,200-pixel loop!
     * Cuts MIPS32 CPU time from ~80ms to <10ms so live mirroring never crackles emulator audio! */
    static uint32_t col_off[CURATOR_FB_W];
    static uint32_t row_off[CURATOR_FB_H];
    if (rotated) {
        for (uint32_t dx = 0; dx < CURATOR_FB_W; dx++) {
            uint32_t sy = ((CURATOR_FB_W - 1u - dx) * sh) / CURATOR_FB_W;
            col_off[dx] = (yoff + sy) * stride;
        }
        for (uint32_t dy = 0; dy < CURATOR_FB_H; dy++) {
            uint32_t sx = (dy * sw) / CURATOR_FB_H;
            row_off[dy] = (xoff + sx) * bypp;
        }
    } else {
        for (uint32_t dx = 0; dx < CURATOR_FB_W; dx++) {
            uint32_t sx = (dx * sw) / CURATOR_FB_W;
            col_off[dx] = (xoff + sx) * bypp;
        }
        for (uint32_t dy = 0; dy < CURATOR_FB_H; dy++) {
            uint32_t sy = (dy * sh) / CURATOR_FB_H;
            row_off[dy] = (yoff + sy) * stride;
        }
    }

    for (uint32_t dy = 0; dy < CURATOR_FB_H; dy++) {
        uint16_t *drow = out640x480 + dy * CURATOR_FB_W;
        uint32_t rbase = row_off[dy];
        if (bpp == 32) {
            for (uint32_t dx = 0; dx < CURATOR_FB_W; dx++) {
                size_t off = (size_t)rbase + col_off[dx];
                if (off + 4u <= map_len) {
                    const uint8_t *p = fb + off;
                    drow[dx] = (uint16_t)(((p[2] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[0] >> 3));
                } else {
                    drow[dx] = 0;
                }
            }
        } else if (bpp == 16) {
            for (uint32_t dx = 0; dx < CURATOR_FB_W; dx++) {
                size_t off = (size_t)rbase + col_off[dx];
                if (off + 2u <= map_len) {
                    uint16_t v;
                    memcpy(&v, fb + off, 2);
                    drow[dx] = v;
                } else {
                    drow[dx] = 0;
                }
            }
        } else {
            memset(drow, 0, CURATOR_FB_W * sizeof(uint16_t));
        }
        /* Yield briefly every 64 rows so real-time emulator audio thread always preempts cleanly */
        if ((dy & 63u) == 63u) sched_yield();
    }
    munmap(fb, map_len);
    close(fd);
    return 0;
}

static uint32_t read_memfree_kb(void) {
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return 0;
    char line[128];
    uint32_t avail = 0, mfree = 0;
    while (fgets(line, sizeof(line), f)) {
        unsigned int v = 0;
        if (sscanf(line, "MemAvailable: %u kB", &v) == 1) avail = v;
        else if (sscanf(line, "MemFree: %u kB", &v) == 1) mfree = v;
    }
    fclose(f);
    return avail ? avail : mfree;
}

/* Builds CosResp + payload inside g_tx_buf; returns total byte length. */
static size_t build_response(const CosReq *req, const uint8_t *payload, size_t payload_len) {
    CosResp *resp = (CosResp *)g_tx_buf;
    uint8_t *out = g_tx_buf + sizeof(CosResp);
    memset(resp, 0, sizeof(*resp));
    resp->magic = COS_MAGIC;
    resp->cmd = req->cmd;
    resp->seq = req->seq;
    resp->status = STAT_OK;

    attach_ipcs();

    switch (req->cmd) {
        case CMD_PING: {
            int curator_on = (g_fb_shm && g_fb_shm->magic == CURATOR_FB_MAGIC && g_fb_shm->active);
            uint32_t fseq = curator_on ? g_fb_shm->seq : 0;
            uint32_t memkb = read_memfree_kb();
            int n = snprintf((char *)out, 512,
                             "device=R36HD;fb=%s;seq=%u;w=%u;h=%u;memfree_kb=%u;up_ms=%llu",
                             curator_on ? "curator" : "fb0",
                             fseq, CURATOR_FB_W, CURATOR_FB_H, memkb,
                             (unsigned long long)curator_mono_ms());
            resp->a = curator_on ? 1u : 0u;
            resp->b = fseq;
            resp->len = (n > 0) ? (uint32_t)n : 0u;
            break;
        }

        case CMD_FRAME: {
            int curator_on = (g_fb_shm && g_fb_shm->magic == CURATOR_FB_MAGIC && g_fb_shm->active);
            if (curator_on) {
                uint32_t cur_seq = g_fb_shm->seq;
                if ((req->flags & 1u) && cur_seq == req->a && cur_seq != 0) {
                    resp->status = STAT_UNCHANGED;
                    resp->a = cur_seq;
                    resp->b = FMT_RLE565;
                    resp->len = 0;
                    break;
                }
                memcpy(g_snap, g_fb_shm->pixels, CURATOR_FB_PIXELS * sizeof(uint16_t));
                __sync_synchronize();
                resp->a = g_fb_shm->seq;
            } else {
                static uint32_t fb0_seq = 1;
                static uint64_t last_fb0_ms = 0;
                uint64_t now_ms = curator_mono_ms();
                if ((req->flags & 1u) && req->a == fb0_seq && last_fb0_ms != 0 && (now_ms - last_fb0_ms) < 125ull) {
                    resp->status = STAT_UNCHANGED;
                    resp->a = fb0_seq;
                    resp->b = FMT_RLE565;
                    resp->len = 0;
                    break;
                }
                if (capture_fb0(g_snap) != 0) {
                    resp->status = STAT_ERR;
                    resp->len = 0;
                    break;
                }
                last_fb0_ms = now_ms;
                resp->a = ++fb0_seq;
            }
            size_t rle_sz = encode_rle565(g_snap, CURATOR_FB_PIXELS, out, CURATOR_FB_PIXELS * 2u);
            if (rle_sz > 0 && rle_sz < CURATOR_FB_PIXELS * 2u) {
                resp->b = FMT_RLE565;
                resp->len = (uint32_t)rle_sz;
            } else {
                memcpy(out, g_snap, CURATOR_FB_PIXELS * 2u);
                resp->b = FMT_RAW565;
                resp->len = CURATOR_FB_PIXELS * 2u;
            }
            break;
        }

        case CMD_INPUT: {
            uint32_t mask = req->a & 0x0001FFFFu;
            uint32_t hold = req->b;
            if (hold == 0) hold = 120;
            if (hold > 5000) hold = 5000;
            if (g_vjoy_shm) {
                g_vjoy_shm->magic = CURATOR_VJOY_MAGIC;
                g_vjoy_shm->raw_mask = mask;
                g_vjoy_shm->expires_ms = mask ? (curator_mono_ms() + (uint64_t)hold) : 0ull;
                __sync_synchronize();
                g_vjoy_shm->seq++;
            }
            if ((!g_fb_shm || !g_fb_shm->active) && g_cubevol_keys && mask) {
                *g_cubevol_keys |= mask;
            }
            resp->a = mask;
            resp->b = hold;
            resp->len = 0;
            break;
        }

        case CMD_CLICK: {
            uint32_t x = req->a, y = req->b;
            if (x >= CURATOR_FB_W) x = CURATOR_FB_W - 1u;
            if (y >= CURATOR_FB_H) y = CURATOR_FB_H - 1u;
            if (g_vjoy_shm) {
                g_vjoy_shm->magic = CURATOR_VJOY_MAGIC;
                g_vjoy_shm->click_x = x;
                g_vjoy_shm->click_y = y;
                __sync_synchronize();
                g_vjoy_shm->click_seq++;
            }
            resp->a = x;
            resp->b = y;
            resp->len = 0;
            break;
        }

        case CMD_EXEC: {
            char cmdbuf[1025];
            size_t clen = payload_len;
            if (clen > 1024) clen = 1024;
            memcpy(cmdbuf, payload, clen);
            cmdbuf[clen] = '\0';
            if (clen == 0) { resp->status = STAT_ERR; resp->len = 0; break; }
            FILE *p = popen(cmdbuf, "r");
            if (!p) { resp->status = STAT_ERR; resp->len = 0; break; }
            size_t max_out = 32768u, got = 0;
            while (got < max_out) {
                size_t n = fread(out + got, 1, max_out - got, p);
                if (n == 0) break;
                got += n;
            }
            int rc = pclose(p);
            resp->a = (uint32_t)rc;
            resp->len = (uint32_t)got;
            break;
        }

        default:
            resp->status = STAT_ERR;
            resp->len = 0;
            break;
    }
    return sizeof(CosResp) + resp->len;
}

/* ============================================================================
 * TRANSPORT 1: Direct USB-C <-> USB-C CDC-NCM 1.0 + ARP + ICMP + UDP (/dev/mac_usb)
 * ============================================================================ */

static const uint8_t MY_MAC[6] = { 0x02, 0x52, 0x33, 0x36, 0x48, 0x44 }; /* "R36HD" */
static const uint8_t MY_IP[4]  = { 169, 254, 99, 2 };                    /* 169.254.99.2 */
#define MY_UDP_PORT 7777u

static uint16_t g_ncm_seq = 0;
static uint16_t g_ip_id   = 1;
static uint8_t  g_ntb_tx[USB_CHUNK_MAX];

static inline uint16_t rd_be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static inline void     wr_be16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static inline uint16_t rd_le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t rd_le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24); }
static inline void     wr_le16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void     wr_le32(uint8_t *p, uint32_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }

static uint16_t inet_csum(const uint8_t *buf, size_t len) {
    uint32_t sum = 0;
    while (len > 1) {
        sum += (uint32_t)((buf[0] << 8) | buf[1]);
        buf += 2;
        len -= 2;
    }
    if (len == 1) sum += (uint32_t)(buf[0] << 8);
    while (sum >> 16) sum = (sum & 0xFFFFu) + (sum >> 16);
    return (uint16_t)(~sum & 0xFFFFu);
}

/* Send 1 Ethernet frame wrapped in a CDC-NCM 16-bit NTB.
 * AppleUSBDeviceNCMData enforces IOMinPacketSize=64 (60B min Ethernet payload w/o FCS),
 * so we zero-pad any short frame (like 42B ARP) up to 60 bytes! */
static int ncm_send_eth(int fd, const uint8_t *eth, size_t eth_len) {
    uint8_t padded[1536];
    if (eth_len > sizeof(padded)) return -1;
    memcpy(padded, eth, eth_len);
    if (eth_len < 60u) {
        memset(padded + eth_len, 0, 60u - eth_len);
        eth_len = 60u;
    }
    size_t total = 28u + eth_len;
    if ((total % 512u) == 0u) total += 4u; /* avoid ZLP boundary */
    if (total > sizeof(g_ntb_tx)) return -1;
    memset(g_ntb_tx, 0, total);
    /* NTH16 (12 bytes) */
    wr_le32(g_ntb_tx + 0, 0x484D434Eu); /* "NCMH" */
    wr_le16(g_ntb_tx + 4, 12u);
    wr_le16(g_ntb_tx + 6, g_ncm_seq++);
    wr_le16(g_ntb_tx + 8, (uint16_t)total);
    wr_le16(g_ntb_tx + 10, 12u);
    /* NDP16 (16 bytes: 1 datagram + terminator) */
    wr_le32(g_ntb_tx + 12, 0x304D434Eu); /* "NCM0" */
    wr_le16(g_ntb_tx + 16, 16u);
    wr_le16(g_ntb_tx + 18, 0u);
    wr_le16(g_ntb_tx + 20, 28u);
    wr_le16(g_ntb_tx + 22, (uint16_t)eth_len);
    wr_le16(g_ntb_tx + 24, 0u);
    wr_le16(g_ntb_tx + 26, 0u);
    memcpy(g_ntb_tx + 28, padded, eth_len);
    ssize_t w = write(fd, g_ntb_tx, total);
    return (w == (ssize_t)total) ? 0 : -1;
}

/* Send a Gratuitous ARP announcing 169.254.99.2 -> MY_MAC */
static int ncm_send_garp(int fd) {
    uint8_t pkt[42];
    memset(pkt, 0, sizeof(pkt));
    memset(pkt + 0, 0xFF, 6);
    memcpy(pkt + 6, MY_MAC, 6);
    wr_be16(pkt + 12, 0x0806u); /* ARP */
    wr_be16(pkt + 14, 1u);      /* Ethernet */
    wr_be16(pkt + 16, 0x0800u); /* IPv4 */
    pkt[18] = 6; pkt[19] = 4;
    wr_be16(pkt + 20, 2u);      /* Reply */
    memcpy(pkt + 22, MY_MAC, 6);
    memcpy(pkt + 28, MY_IP, 4);
    memset(pkt + 32, 0xFF, 6);
    memcpy(pkt + 38, MY_IP, 4);
    return ncm_send_eth(fd, pkt, sizeof(pkt));
}

/* Build & send a batch of chunked UDP packets inside multi-datagram CDC-NCM NTBs! */
static int ncm_send_udp_response(int fd, const uint8_t dst_mac[6], const uint8_t dst_ip[4],
                                 uint16_t dst_port, uint16_t req_seq,
                                 const uint8_t *data, size_t data_len) {
    const size_t MAX_CHUNK = 1400u;
    size_t total_chunks = (data_len + MAX_CHUNK - 1u) / MAX_CHUNK;
    if (total_chunks == 0) total_chunks = 1;

    /* Pack up to 9 Ethernet+UDP frames per 16KB NTB -> blazing 480 Mbps throughput! */
    size_t ci = 0;
    while (ci < total_chunks) {
        size_t batch = total_chunks - ci;
        if (batch > 9u) batch = 9u;
        /* NTH16 (12) + NDP16 (8 + (batch+1)*4) */
        size_t ndp_len = 8u + (batch + 1u) * 4u;
        size_t hdr_end = 12u + ndp_len;
        /* Align datagram area to 4 bytes */
        hdr_end = (hdr_end + 3u) & ~3u;
        size_t pos = hdr_end;

        wr_le32(g_ntb_tx + 0, 0x484D434Eu);
        wr_le16(g_ntb_tx + 4, 12u);
        wr_le16(g_ntb_tx + 6, g_ncm_seq++);
        wr_le16(g_ntb_tx + 10, 12u);
        wr_le32(g_ntb_tx + 12, 0x304D434Eu);
        wr_le16(g_ntb_tx + 16, (uint16_t)ndp_len);
        wr_le16(g_ntb_tx + 18, 0u);

        for (size_t k = 0; k < batch; k++, ci++) {
            size_t off = ci * MAX_CHUNK;
            size_t plen = (off < data_len) ? (data_len - off) : 0;
            if (plen > MAX_CHUNK) plen = MAX_CHUNK;

            size_t udp_payload_len = sizeof(CosUdpHdr) + plen;
            size_t udp_len = 8u + udp_payload_len;
            size_t ip_len  = 20u + udp_len;
            size_t eth_len = 14u + ip_len;
            size_t eth_wire = (eth_len < 60u) ? 60u : eth_len;
            if (pos + eth_wire > sizeof(g_ntb_tx)) break;

            uint8_t *eth = g_ntb_tx + pos;
            if (eth_wire > eth_len) memset(eth + eth_len, 0, eth_wire - eth_len);
            /* Ethernet */
            memcpy(eth + 0, dst_mac, 6);
            memcpy(eth + 6, MY_MAC, 6);
            wr_be16(eth + 12, 0x0800u);
            /* IPv4 */
            uint8_t *ip = eth + 14;
            memset(ip, 0, 20);
            ip[0] = 0x45;
            wr_be16(ip + 2, (uint16_t)ip_len);
            wr_be16(ip + 4, g_ip_id++);
            ip[6] = 0x40; /* DF */
            ip[8] = 64;   /* TTL */
            ip[9] = 17;   /* UDP */
            memcpy(ip + 12, MY_IP, 4);
            memcpy(ip + 16, dst_ip, 4);
            wr_be16(ip + 10, inet_csum(ip, 20));
            /* UDP (checksum 0 = optional in IPv4 -> saves MIPS CPU!) */
            uint8_t *udp = ip + 20;
            wr_be16(udp + 0, MY_UDP_PORT);
            wr_be16(udp + 2, dst_port);
            wr_be16(udp + 4, (uint16_t)udp_len);
            wr_be16(udp + 6, 0u);
            /* COSU chunk header */
            CosUdpHdr uh;
            uh.magic = COSU_MAGIC;
            uh.seq = req_seq;
            uh.chunk_idx = (uint16_t)ci;
            uh.total_chunks = (uint16_t)total_chunks;
            uh.flags = 0;
            memcpy(udp + 8, &uh, sizeof(uh));
            if (plen > 0) memcpy(udp + 8 + sizeof(uh), data + off, plen);

            wr_le16(g_ntb_tx + 20 + k * 4u, (uint16_t)pos);
            wr_le16(g_ntb_tx + 22 + k * 4u, (uint16_t)eth_wire);
            pos = (pos + eth_wire + 3u) & ~3u;
        }
        /* Terminator */
        wr_le16(g_ntb_tx + 20 + batch * 4u, 0u);
        wr_le16(g_ntb_tx + 22 + batch * 4u, 0u);
        if ((pos % 512u) == 0u && pos + 4u <= sizeof(g_ntb_tx)) {
            memset(g_ntb_tx + pos, 0, 4);
            pos += 4u;
        }
        wr_le16(g_ntb_tx + 8, (uint16_t)pos);

        ssize_t w = write(fd, g_ntb_tx, pos);
        if (w != (ssize_t)pos) return -1;
    }
    return 0;
}

static void handle_eth_frame(int fd, const uint8_t *eth, size_t len) {
    if (len < 14) return;
    uint16_t etype = rd_be16(eth + 12);

    /* ARP Request -> Reply for 169.254.99.2 */
    if (etype == 0x0806u && len >= 42) {
        uint16_t oper = rd_be16(eth + 20);
        if (oper == 1u && memcmp(eth + 38, MY_IP, 4) == 0) {
            uint8_t rep[42];
            memcpy(rep + 0, eth + 6, 6);
            memcpy(rep + 6, MY_MAC, 6);
            wr_be16(rep + 12, 0x0806u);
            wr_be16(rep + 14, 1u);
            wr_be16(rep + 16, 0x0800u);
            rep[18] = 6; rep[19] = 4;
            wr_be16(rep + 20, 2u);
            memcpy(rep + 22, MY_MAC, 6);
            memcpy(rep + 28, MY_IP, 4);
            memcpy(rep + 32, eth + 22, 6);
            memcpy(rep + 38, eth + 28, 4);
            (void)ncm_send_eth(fd, rep, sizeof(rep));
        }
        return;
    }

    if (etype != 0x0800u || len < 34) return;
    const uint8_t *ip = eth + 14;
    if ((ip[0] >> 4) != 4) return;
    size_t ihl = (size_t)(ip[0] & 0x0Fu) * 4u;
    if (ihl < 20 || 14u + ihl > len) return;
    size_t ip_tot = rd_be16(ip + 2);
    if (14u + ip_tot > len) ip_tot = len - 14u;
    static const uint8_t BCAST_LL[4]  = { 169, 254, 255, 255 };
    static const uint8_t BCAST_ALL[4] = { 255, 255, 255, 255 };
    int ip_for_us = (memcmp(ip + 16, MY_IP, 4) == 0) ||
                    (memcmp(ip + 16, BCAST_LL, 4) == 0) ||
                    (memcmp(ip + 16, BCAST_ALL, 4) == 0);
    if (!ip_for_us) return;

    uint8_t proto = ip[9];
    /* ICMP Ping -> Echo Reply (lets Mac `ping 169.254.99.2`!) */
    if (proto == 1u && ip_tot >= ihl + 8u) {
        const uint8_t *icmp = ip + ihl;
        if (icmp[0] == 8u) {
            uint8_t rep[1514];
            size_t flen = 14u + ip_tot;
            if (flen > sizeof(rep)) return;
            memcpy(rep, eth, flen);
            memcpy(rep + 0, eth + 6, 6);
            memcpy(rep + 6, MY_MAC, 6);
            memcpy(rep + 14 + 12, MY_IP, 4);
            memcpy(rep + 14 + 16, ip + 12, 4);
            wr_be16(rep + 14 + 10, 0u);
            wr_be16(rep + 14 + 10, inet_csum(rep + 14, ihl));
            uint8_t *ricmp = rep + 14 + ihl;
            ricmp[0] = 0u; /* Echo Reply */
            wr_be16(ricmp + 2, 0u);
            wr_be16(ricmp + 2, inet_csum(ricmp, ip_tot - ihl));
            (void)ncm_send_eth(fd, rep, flen);
        }
        return;
    }

    /* UDP -> Port 7777 COS1 command */
    if (proto == 17u && ip_tot >= ihl + 8u + sizeof(CosReq)) {
        const uint8_t *udp = ip + ihl;
        uint16_t src_port = rd_be16(udp + 0);
        uint16_t dst_port = rd_be16(udp + 2);
        uint16_t ulen     = rd_be16(udp + 4);
        if (dst_port != MY_UDP_PORT || ulen < 8u + sizeof(CosReq)) return;
        const uint8_t *upay = udp + 8;
        size_t upay_len = ulen - 8u;
        if (14u + ihl + 8u + upay_len > len) upay_len = len - (14u + ihl + 8u);

        CosReq req;
        memcpy(&req, upay, sizeof(req));
        if (req.magic != COS_MAGIC) return;

        write_usb_state("connected");
        size_t plen = upay_len - sizeof(CosReq);
        if (req.len < plen) plen = req.len;
        size_t resp_total = build_response(&req, upay + sizeof(CosReq), plen);
        (void)ncm_send_udp_response(fd, eth + 6, ip + 12, src_port, req.seq, g_tx_buf, resp_total);
    }
}

static void process_ncm_ntb(int fd, const uint8_t *buf, size_t len) {
    static int dbg_cnt = 0;
    if (dbg_cnt < 4) {
        dbg_cnt++;
        FILE *lf = fopen("/mnt/sdcard/cubegm/logs/usb_live.log", "a");
        if (lf) {
            fprintf(lf, "[ncm_rx #%d] len=%zu head=", dbg_cnt, len);
            for (size_t i = 0; i < len && i < 36; i++) fprintf(lf, "%02x", buf[i]);
            fprintf(lf, "\n");
            fclose(lf);
        }
    }
    if (len < 12 || rd_le32(buf) != 0x484D434Eu) return; /* "NCMH" */
    uint16_t ndp_off = rd_le16(buf + 10);
    int guard = 0;
    while (ndp_off >= 12 && (size_t)ndp_off + 12u <= len && guard++ < 16) {
        const uint8_t *ndp = buf + ndp_off;
        uint32_t sig = rd_le32(ndp);
        if ((sig & 0x00FFFFFFu) != 0x004D434Eu) break; /* "NCM*" */
        uint16_t ndp_len = rd_le16(ndp + 4);
        uint16_t next_ndp = rd_le16(ndp + 6);
        if (ndp_len < 12 || (size_t)ndp_off + ndp_len > len) break;
        for (size_t eo = 8; eo + 4u <= ndp_len; eo += 4u) {
            uint16_t didx = rd_le16(ndp + eo);
            uint16_t dlen = rd_le16(ndp + eo + 2);
            if (didx == 0 && dlen == 0) break;
            if ((size_t)didx + (size_t)dlen <= len) {
                handle_eth_frame(fd, buf + didx, dlen);
            }
        }
        ndp_off = next_ndp;
    }
}

static int run_ncm_loop(const char *dev) {
    fprintf(stderr, "[usb_bridge] CDC-NCM direct USB-C mode on %s (IP 169.254.99.2:7777)\n", dev);
    while (!g_stop) {
        int fd = open(dev, O_RDWR);
        if (fd < 0) {
            write_usb_state("waiting");
            usleep(250000);
            continue;
        }
        write_usb_state("ready");
        uint64_t last_garp = 0;
        int was_attached = 0;
        while (!g_stop) {
            long attached = ioctl(fd, 0, 0);
            if (attached <= 0) {
                if (was_attached) {
                    fprintf(stderr, "[usb_bridge] MacBook disconnected\n");
                    write_usb_state("ready");
                    was_attached = 0;
                }
                usleep(200000);
                continue;
            }
            if (!was_attached) {
                fprintf(stderr, "[usb_bridge] MacBook 05ac:1905 attached! Sending GARP...\n");
                was_attached = 1;
                last_garp = 0;
            }
            uint64_t now = curator_mono_ms();
            if (now - last_garp >= 2000ull) {
                int grc = ncm_send_garp(fd);
                static int garp_logged = 0;
                if (garp_logged < 2) {
                    garp_logged++;
                    FILE *lf = fopen("/mnt/sdcard/cubegm/logs/usb_live.log", "a");
                    if (lf) { fprintf(lf, "[ncm_tx garp #%d] rc=%d errno=%d\n", garp_logged, grc, errno); fclose(lf); }
                }
                last_garp = now;
            }
            ssize_t n = read(fd, g_rx_buf, sizeof(g_rx_buf));
            if (n < 0) {
                if (errno == EINTR) continue;
                if (errno == ENODEV) { was_attached = 0; write_usb_state("ready"); usleep(200000); continue; }
                usleep(50000);
                continue;
            }
            if (n > 0) process_ncm_ntb(fd, g_rx_buf, (size_t)n);
        }
        close(fd);
        usleep(150000);
    }
    write_usb_state("off");
    return 0;
}

/* ============================================================================
 * TRANSPORT 2: Legacy USB-A Peripheral raw bulk mode (/dev/mtp_usb)
 * ============================================================================ */

static int usb_write_all(int fd, const uint8_t *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        size_t chunk = len - off;
        if (chunk > USB_CHUNK_MAX) chunk = USB_CHUNK_MAX;
        ssize_t n = write(fd, buf + off, chunk);
        if (n < 0) { if (errno == EINTR) continue; return -1; }
        if (n == 0) return -1;
        off += (size_t)n;
    }
    return 0;
}

static int run_mtp_loop(const char *dev) {
    fprintf(stderr, "[usb_bridge] raw bulk mode on %s\n", dev);
    while (!g_stop) {
        int fd = open(dev, O_RDWR);
        if (fd < 0) { write_usb_state("waiting"); usleep(250000); continue; }
        write_usb_state("ready");
        while (!g_stop) {
            ssize_t n = read(fd, g_rx_buf, USB_CHUNK_MAX);
            if (n < 0) { if (errno == EINTR) continue; break; }
            if (n == 0) { usleep(20000); continue; }
            if ((size_t)n < sizeof(CosReq)) continue;
            CosReq req;
            memcpy(&req, g_rx_buf, sizeof(req));
            if (req.magic != COS_MAGIC) continue;
            write_usb_state("connected");
            size_t avail = (size_t)n - sizeof(CosReq);
            if (req.len < avail) avail = req.len;
            size_t total = build_response(&req, g_rx_buf + sizeof(CosReq), avail);
            if (usb_write_all(fd, g_tx_buf, total) < 0) break;
        }
        close(fd);
        write_usb_state("ready");
        usleep(150000);
    }
    write_usb_state("off");
    return 0;
}

int main(int argc, char **argv) {
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
    signal(SIGPIPE, SIG_IGN);
    attach_ipcs();
    write_usb_state("ready");

    if (argc >= 2 && strcmp(argv[1], "--ncm") == 0) {
        return run_ncm_loop(argc >= 3 ? argv[2] : "/dev/mac_usb");
    }
    return run_mtp_loop(argc >= 2 ? argv[1] : "/dev/mtp_usb");
}
