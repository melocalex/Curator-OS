/*
 * curator_art.h — Bounded LRU Artwork Cache & Settled-Selection Decoder
 *
 * Per Sections 6 & 19:
 * - Bounded 24-slot LRU cache (~2.4 MB max) so emulator RAM headroom is protected.
 * - 180 ms settled-selection debounce for large preview art so rapid scrolling never
 *   stutters or flashes unrelated artwork (stale-request identity verification).
 * - Preserves portrait, landscape, and square aspect ratios without stretching/cropping.
 * - Intentional missing-art fallback cards with platform motif + game title.
 */
#ifndef CURATOR_ART_H
#define CURATOR_ART_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "curator_tokens.h"
#include "curator_draw.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h"

#define ART_CACHE_SLOTS 24

typedef struct {
    char      path[512];
    uint16_t *rgb565;
    int       w, h;
    unsigned  age;
    int       valid;
    int       missing; /* Negative cache to avoid re-probing missing artwork */
} ArtSlot;

static ArtSlot  g_art_cache[ART_CACHE_SLOTS];
static unsigned g_art_age = 0;

/* Normalize /mnt/sdcard -> SD_ROOT on macOS so identical catalog paths work everywhere */
static void art_resolve_path(const char *in, char *out, size_t sz) {
    if (!in || !*in) { out[0] = '\0'; return; }
#ifdef __APPLE__
    if (strncmp(in, "/mnt/sdcard/", 12) == 0) {
        snprintf(out, sz, "%s/%s", SD_ROOT, in + 12);
        return;
    }
#endif
    strncpy(out, in, sz - 1);
    out[sz - 1] = '\0';
}

static void curator_art_clear_cache(void) {
    for (int i = 0; i < ART_CACHE_SLOTS; i++) {
        free(g_art_cache[i].rgb565);
        memset(&g_art_cache[i], 0, sizeof(ArtSlot));
    }
    g_art_age = 0;
}

static size_t curator_art_cache_bytes(void) {
    size_t total = 0;
    for (int i = 0; i < ART_CACHE_SLOTS; i++)
        if (g_art_cache[i].valid && g_art_cache[i].rgb565)
            total += (size_t)g_art_cache[i].w * (size_t)g_art_cache[i].h * 2;
    return total;
}

/* Load + downscale image to max 260x260 RGB565 into LRU cache */
static ArtSlot *art_get_slot(const char *raw_path, int allow_decode) {
    if (!raw_path || !*raw_path) return NULL;
    for (int i = 0; i < ART_CACHE_SLOTS; i++) {
        if (g_art_cache[i].valid && strcmp(g_art_cache[i].path, raw_path) == 0) {
            g_art_cache[i].age = ++g_art_age;
            return &g_art_cache[i];
        }
    }
    if (!allow_decode) return NULL;

    /* Evict oldest LRU slot */
    ArtSlot *slot = &g_art_cache[0];
    for (int i = 1; i < ART_CACHE_SLOTS; i++) {
        if (!g_art_cache[i].valid || g_art_cache[i].age < slot->age)
            slot = &g_art_cache[i];
    }
    free(slot->rgb565);
    memset(slot, 0, sizeof(ArtSlot));
    strncpy(slot->path, raw_path, sizeof(slot->path) - 1);
    slot->valid = 1;
    slot->age = ++g_art_age;

    char fs_path[512];
    art_resolve_path(raw_path, fs_path, sizeof(fs_path));
    FILE *f = fopen(fs_path, "rb");
    if (!f) { slot->missing = 1; return slot; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); slot->missing = 1; return slot; }
    unsigned char *raw = (unsigned char *)malloc((size_t)sz);
    if (!raw) { fclose(f); slot->missing = 1; return slot; }
    if ((long)fread(raw, 1, (size_t)sz, f) != sz) {
        free(raw); fclose(f); slot->missing = 1; return slot;
    }
    fclose(f);

    int iw = 0, ih = 0, ch = 0;
    unsigned char *rgba = stbi_load_from_memory(raw, (int)sz, &iw, &ih, &ch, 3);
    free(raw);
    if (!rgba || iw <= 0 || ih <= 0) {
        if (rgba) stbi_image_free(rgba);
        slot->missing = 1;
        return slot;
    }

    /* Cap stored dimensions to 256px max edge so each cover is <= ~128 KB */
    int dw = iw, dh = ih;
    if (dw > 256 || dh > 256) {
        if (dw >= dh) { dh = ih * 256 / iw; dw = 256; }
        else          { dw = iw * 256 / ih; dh = 256; }
        if (dw < 1) dw = 1; if (dh < 1) dh = 1;
    }
    uint16_t *out = (uint16_t *)malloc((size_t)dw * (size_t)dh * sizeof(uint16_t));
    if (!out) { stbi_image_free(rgba); slot->missing = 1; return slot; }

    for (int y = 0; y < dh; y++) {
        int sy = y * ih / dh;
        const unsigned char *srow = rgba + (size_t)sy * (size_t)iw * 3;
        uint16_t *drow = out + (size_t)y * (size_t)dw;
        for (int x = 0; x < dw; x++) {
            int sx = x * iw / dw;
            const unsigned char *p = srow + sx * 3;
            drow[x] = RGB565(p[0], p[1], p[2]);
        }
    }
    stbi_image_free(rgba);
    slot->rgb565 = out;
    slot->w = dw;
    slot->h = dh;
    slot->missing = 0;
    return slot;
}

/* Aspect-preserving contained blit inside (x, y, w, h) — NEVER stretches or crops title! */
static void art_blit_contained(uint16_t *fb, const CuratorPalette *P,
                               const ArtSlot *slot, int x, int y, int w, int h,
                               int with_shadow) {
    if (!slot || !slot->rgb565 || slot->w <= 0 || slot->h <= 0 || w < 4 || h < 4) return;
    int dw, dh;
    if ((long)slot->w * h > (long)slot->h * w) {
        dw = w;
        dh = (int)((long)w * slot->h / slot->w);
    } else {
        dh = h;
        dw = (int)((long)h * slot->w / slot->h);
    }
    if (dw < 1) dw = 1; if (dh < 1) dh = 1;
    int ox = x + (w - dw) / 2;
    int oy = y + (h - dh) / 2;
    if (with_shadow && !P->is_hc)
        fill_rounded(fb, ox + 2, oy + 3, dw, dh, 4, P->shadow, P->is_dark ? 130 : 105);

    for (int dy = 0; dy < dh; dy++) {
        int py = oy + dy;
        if (py < 0 || py >= C_H) continue;
        int sy = dy * slot->h / dh;
        const uint16_t *srow = slot->rgb565 + (size_t)sy * (size_t)slot->w;
        uint16_t *drow = fb + py * C_W;
        for (int dx = 0; dx < dw; dx++) {
            int px = ox + dx;
            if ((unsigned)px < C_W) drow[px] = srow[dx * slot->w / dw];
        }
    }
    stroke_rounded(fb, ox, oy, dw, dh, 2, 1, P->border);
}

/* Render artwork frame with settled-selection guard + intentional missing-art fallback */
static void draw_art_frame(uint16_t *fb, const CuratorPalette *P,
                           const char *cover_path, const char *title, const char *plat,
                           int x, int y, int w, int h, int allow_decode, int compact) {
    ArtSlot *slot = art_get_slot(cover_path, allow_decode);
    if (slot && !slot->missing && slot->rgb565) {
        art_blit_contained(fb, P, slot, x, y, w, h, !compact);
        return;
    }
    if (!allow_decode && cover_path && *cover_path) {
        /* Quiet reserved placeholder while scroll settles — layout never jumps! */
        fill_rounded(fb, x, y, w, h, compact ? 4 : 8, P->raised, 255);
        stroke_rounded(fb, x, y, w, h, compact ? 4 : 8, 1, P->separator);
        return;
    }
    /* Intentional missing-artwork fallback */
    if (compact) {
        uint16_t acc = platform_accent_color(plat, P->is_dark);
        fill_rounded(fb, x, y, w, h, 4, P->raised, 255);
        fill_rect(fb, x + 2, y + 2, w - 4, 3, acc);
        char ini[3] = { title && title[0] ? title[0] : '?', 0, 0 };
        if (ini[0] >= 'a' && ini[0] <= 'z') ini[0] -= 32;
        font_set_render_scale(65);
        int tw = font_measure_text(ini);
        font_draw_text(fb, C_W, C_H, x + (w - tw) / 2, y + h / 2 - 7, ini, P->text2);
        font_set_render_scale(100);
    } else {
        draw_platform_motif(fb, P, plat, x, y, w, h);
        if (title && *title)
            draw_text_ellipsized(fb, x + 10, y + h - 26, w - 20, title, P->text, 68);
    }
}

#endif /* CURATOR_ART_H */
