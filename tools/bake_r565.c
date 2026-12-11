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

        /* Exact fractional-area box filter + 4x4 Bayer ordered dithering into little-endian RGB565 */
        static const uint8_t bayer4[4][4] = {
            {  0,  8,  2, 10 },
            { 12,  4, 14,  6 },
            {  3, 11,  1,  9 },
            { 15,  7, 13,  5 }
        };
        for (int y = 0; y < dh; y++) {
            double fy0 = ((double)y * (double)ih) / (double)dh;
            double fy1 = ((double)(y + 1) * (double)ih) / (double)dh;
            int sy0 = (int)fy0;
            int sy1 = (int)fy1;
            if (fy1 > (double)sy1) sy1++;
            if (sy1 <= sy0) sy1 = sy0 + 1;
            if (sy1 > ih) sy1 = ih;
            for (int x = 0; x < dw; x++) {
                double fx0 = ((double)x * (double)iw) / (double)dw;
                double fx1 = ((double)(x + 1) * (double)iw) / (double)dw;
                int sx0 = (int)fx0;
                int sx1 = (int)fx1;
                if (fx1 > (double)sx1) sx1++;
                if (sx1 <= sx0) sx1 = sx0 + 1;
                if (sx1 > iw) sx1 = iw;
                double sr = 0.0, sg = 0.0, sb = 0.0, wsum = 0.0;
                for (int sy = sy0; sy < sy1; sy++) {
                    double wy = 1.0;
                    if ((double)sy < fy0) wy -= (fy0 - (double)sy);
                    if ((double)(sy + 1) > fy1) wy -= ((double)(sy + 1) - fy1);
                    if (wy <= 0.0) continue;
                    const uint8_t *rowp = rgb + (size_t)sy * (size_t)iw * 3u;
                    for (int sx = sx0; sx < sx1; sx++) {
                        double wx = 1.0;
                        if ((double)sx < fx0) wx -= (fx0 - (double)sx);
                        if ((double)(sx + 1) > fx1) wx -= ((double)(sx + 1) - fx1);
                        if (wx <= 0.0) continue;
                        double w = wx * wy;
                        const uint8_t *p = rowp + (size_t)sx * 3u;
                        sr += (double)p[0] * w;
                        sg += (double)p[1] * w;
                        sb += (double)p[2] * w;
                        wsum += w;
                    }
                }
                int r = (int)(sr / wsum + 0.5);
                int g = (int)(sg / wsum + 0.5);
                int b = (int)(sb / wsum + 0.5);
                /* Subtle 4x4 Bayer ordered dither eliminates 16-bit RGB565 gradient banding */
                int d = (int)bayer4[y & 3][x & 3];
                int r5 = (r + (d >> 1) - 4); if (r5 < 0) r5 = 0; else if (r5 > 255) r5 = 255;
                int g6 = (g + (d >> 2) - 2); if (g6 < 0) g6 = 0; else if (g6 > 255) g6 = 255;
                int b5 = (b + (d >> 1) - 4); if (b5 < 0) b5 = 0; else if (b5 > 255) b5 = 255;
                uint16_t px = (uint16_t)(((r5 >> 3) << 11) | ((g6 >> 2) << 5) | (b5 >> 3));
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
