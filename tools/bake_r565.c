/*
 * tools/bake_r565.c — Ultra-fast Companion Pre-Baker (PNG/JPG -> Native .r565 RGB565 LE)
 *
 * Reads tab-separated jobs on stdin:  src_path \t dst_path \t max_w \t max_h
 * Outputs on stdout:                  OK|SKIP|ERR \t dst_path \t w \t h \t ahash64_hex
 *
 * Wire format (16-byte header + raw RGB565 LE):
 *   0..3:   "R565"
 *   4..5:   uint16_t width  (LE)
 *   6..7:   uint16_t height (LE)
 *   8..9:   uint16_t flags  (0)
 *   10..11: uint16_t rsv    (0)
 *   12..15: uint32_t crc32  (pixel bytes)
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
    }
    return ~crc;
}

static uint64_t compute_ahash(const uint8_t *rgb, int w, int h) {
    uint32_t g[64];
    uint32_t sum = 0;
    for (int by = 0; by < 8; by++) {
        int sy = (by * h + h / 16) / 8;
        if (sy >= h) sy = h - 1;
        for (int bx = 0; bx < 8; bx++) {
            int sx = (bx * w + w / 16) / 8;
            if (sx >= w) sx = w - 1;
            const uint8_t *p = rgb + (sy * w + sx) * 3;
            uint32_t lum = (p[0] * 77u + p[1] * 150u + p[2] * 29u) >> 8;
            g[by * 8 + bx] = lum;
            sum += lum;
        }
    }
    uint32_t avg = sum / 64u;
    uint64_t bits = 0;
    for (int i = 0; i < 64; i++) {
        if (g[i] >= avg) bits |= (1ULL << i);
    }
    return bits;
}

int main(void) {
    char line[2048];
    while (fgets(line, sizeof(line), stdin)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
        if (l == 0) continue;

        char *t1 = strchr(line, '\t');
        if (!t1) continue;
        *t1++ = '\0';
        char *t2 = strchr(t1, '\t');
        if (!t2) continue;
        *t2++ = '\0';
        char *t3 = strchr(t2, '\t');
        if (!t3) continue;
        *t3++ = '\0';

        const char *src = line;
        const char *dst = t1;
        int raw_w = atoi(t2);
        int want_hash = (raw_w < 0);
        int max_w = want_hash ? -raw_w : raw_w;
        int max_h = atoi(t3);
        if (max_w <= 0 || max_w > 640) max_w = 160;
        if (max_h <= 0 || max_h > 480) max_h = 150;

        /* Fast skip if dst already exists with valid R565 header (and not requesting aHash via negative max_w) */
        if (!want_hash) {
            FILE *chk = fopen(dst, "rb");
            if (chk) {
                uint8_t eh[16];
                if (fread(eh, 1, 16, chk) == 16 && memcmp(eh, "R565", 4) == 0) {
                    uint16_t ew = (uint16_t)eh[4] | ((uint16_t)eh[5] << 8);
                    uint16_t ehg = (uint16_t)eh[6] | ((uint16_t)eh[7] << 8);
                    fseek(chk, 0, SEEK_END);
                    long fsz = ftell(chk);
                    fclose(chk);
                    if (ew > 0 && ehg > 0 && fsz == (long)(16 + (size_t)ew * (size_t)ehg * 2)) {
                        printf("SKIP\t%s\t%u\t%u\t0000000000000000\n", dst, ew, ehg);
                        continue;
                    }
                } else {
                    fclose(chk);
                }
            }
        }

        int iw = 0, ih = 0, ic = 0;
        unsigned char *rgb = stbi_load(src, &iw, &ih, &ic, 3);
        if (!rgb || iw <= 0 || ih <= 0) {
            printf("ERR\t%s\t0\t0\t0\n", dst);
            continue;
        }
        uint64_t ahash = compute_ahash(rgb, iw, ih);

        /* If want_hash was set and dst already valid, return aHash without rewriting SD */
        if (want_hash) {
            FILE *chk = fopen(dst, "rb");
            if (chk) {
                uint8_t eh[16];
                if (fread(eh, 1, 16, chk) == 16 && memcmp(eh, "R565", 4) == 0) {
                    uint16_t ew = (uint16_t)eh[4] | ((uint16_t)eh[5] << 8);
                    uint16_t ehg = (uint16_t)eh[6] | ((uint16_t)eh[7] << 8);
                    fclose(chk);
                    stbi_image_free(rgb);
                    printf("SKIP\t%s\t%u\t%u\t%016llx\n", dst, ew, ehg, (unsigned long long)ahash);
                    continue;
                }
                fclose(chk);
            }
        }

        int dw = iw, dh = ih;
        if (dw > max_w) { dh = (dh * max_w) / dw; dw = max_w; }
        if (dh > max_h) { dw = (dw * max_h) / dh; dh = max_h; }
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;

        size_t nbytes = (size_t)dw * (size_t)dh * 2u;
        uint8_t *out = (uint8_t *)malloc(nbytes);
        if (!out) { stbi_image_free(rgb); printf("ERR\t%s\t0\t0\t0\n", dst); continue; }

        /* Crisp 2x2 area-averaged downsample into little-endian RGB565 */
        for (int y = 0; y < dh; y++) {
            int sy0 = (y * ih) / dh;
            int sy1 = ((y + 1) * ih) / dh;
            if (sy1 <= sy0) sy1 = sy0 + 1;
            if (sy1 > ih) sy1 = ih;
            for (int x = 0; x < dw; x++) {
                int sx0 = (x * iw) / dw;
                int sx1 = ((x + 1) * iw) / dw;
                if (sx1 <= sx0) sx1 = sx0 + 1;
                if (sx1 > iw) sx1 = iw;
                uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
                for (int sy = sy0; sy < sy1; sy++) {
                    for (int sx = sx0; sx < sx1; sx++) {
                        const uint8_t *p = rgb + (sy * iw + sx) * 3;
                        sr += p[0]; sg += p[1]; sb += p[2]; cnt++;
                    }
                }
                uint8_t r = (uint8_t)(sr / cnt), g = (uint8_t)(sg / cnt), b = (uint8_t)(sb / cnt);
                uint16_t px = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
                size_t o = ((size_t)y * (size_t)dw + (size_t)x) * 2u;
                out[o]     = (uint8_t)(px & 0xFFu);
                out[o + 1] = (uint8_t)(px >> 8);
            }
        }
        stbi_image_free(rgb);

        uint32_t crc = crc32_buf(out, nbytes);
        uint8_t hdr[16];
        memcpy(hdr, "R565", 4);
        hdr[4] = (uint8_t)(dw & 0xFF); hdr[5] = (uint8_t)(dw >> 8);
        hdr[6] = (uint8_t)(dh & 0xFF); hdr[7] = (uint8_t)(dh >> 8);
        hdr[8] = hdr[9] = hdr[10] = hdr[11] = 0;
        hdr[12] = (uint8_t)(crc & 0xFFu);
        hdr[13] = (uint8_t)((crc >> 8) & 0xFFu);
        hdr[14] = (uint8_t)((crc >> 16) & 0xFFu);
        hdr[15] = (uint8_t)((crc >> 24) & 0xFFu);

        char tmp_dst[2048];
        snprintf(tmp_dst, sizeof(tmp_dst), "%s.tmp", dst);
        FILE *wf = fopen(tmp_dst, "wb");
        if (!wf) {
            free(out);
            printf("ERR\t%s\t0\t0\t0\n", dst);
            continue;
        }
        size_t w1 = fwrite(hdr, 1, 16, wf);
        size_t w2 = fwrite(out, 1, nbytes, wf);
        int ok_w = (w1 == 16 && w2 == nbytes && fflush(wf) == 0);
        fclose(wf);
        free(out);
        if (!ok_w || rename(tmp_dst, dst) != 0) {
            remove(tmp_dst);
            printf("ERR\t%s\t0\t0\t0\n", dst);
            continue;
        }
        printf("OK\t%s\t%d\t%d\t%016llx\n", dst, dw, dh, (unsigned long long)ahash);
    }
    return 0;
}
