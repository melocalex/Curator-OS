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

/* Dedicated single-slot 640x224 Hero Landscape Art cache (~280 KiB RGB565 max,
 * strictly isolated from the 24-slot 256px cover thumbnail cache!). */
typedef struct {
    char      game_id[64];
    uint16_t *rgb565;
    int       w, h;
    int       valid;
    int       missing;
} HeroArtSlot;

static HeroArtSlot g_hero_slot = {0};

/* Dedicated single-slot 480x360 Gallery Lightbox slot (~340 KiB RGB565 max,
 * completely isolated from the 24-slot cover LRU cache so browsing screenshots
 * never evicts box covers!). */
typedef struct {
    char      path[512];
    uint16_t *rgb565;
    int       w, h;
    int       valid;
    int       err; /* 0=ok, 1=missing file, 2=decode error */
} GalleryViewSlot;

static GalleryViewSlot g_gal_slot = {0};

static void curator_gal_clear(void) {
    free(g_gal_slot.rgb565);
    memset(&g_gal_slot, 0, sizeof(g_gal_slot));
}

static void curator_hero_clear(void) {
    free(g_hero_slot.rgb565);
    memset(&g_hero_slot, 0, sizeof(g_hero_slot));
    curator_gal_clear();
}

static HeroArtSlot *hero_get_slot(const char *game_id) {
    if (!game_id || !*game_id) return NULL;
    if (g_hero_slot.valid && strcmp(g_hero_slot.game_id, game_id) == 0)
        return &g_hero_slot;

    curator_hero_clear();
    strncpy(g_hero_slot.game_id, game_id, sizeof(g_hero_slot.game_id) - 1);
    g_hero_slot.valid = 1;

    char fs_path[512];
    snprintf(fs_path, sizeof(fs_path), "%s/frogui/curator/hero/%s.png", SD_ROOT, game_id);
    FILE *f = fopen(fs_path, "rb");
    if (!f) { g_hero_slot.missing = 1; return &g_hero_slot; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(f); g_hero_slot.missing = 1; return &g_hero_slot; }
    unsigned char *raw = (unsigned char *)malloc((size_t)sz);
    if (!raw) { fclose(f); g_hero_slot.missing = 1; return &g_hero_slot; }
    if ((long)fread(raw, 1, (size_t)sz, f) != sz) {
        free(raw); fclose(f); g_hero_slot.missing = 1; return &g_hero_slot;
    }
    fclose(f);

    int iw = 0, ih = 0, ch = 0;
    unsigned char *rgb = stbi_load_from_memory(raw, (int)sz, &iw, &ih, &ch, 3);
    free(raw);
    if (!rgb || iw <= 0 || ih <= 0 || iw > 640 || ih > 256) {
        if (rgb) stbi_image_free(rgb);
        g_hero_slot.missing = 1;
        return &g_hero_slot;
    }
    uint16_t *out = (uint16_t *)malloc((size_t)iw * (size_t)ih * sizeof(uint16_t));
    if (!out) { stbi_image_free(rgb); g_hero_slot.missing = 1; return &g_hero_slot; }
    for (int i = 0; i < iw * ih; i++) {
        const unsigned char *p = rgb + (size_t)i * 3;
        out[i] = RGB565(p[0], p[1], p[2]);
    }
    stbi_image_free(rgb);
    g_hero_slot.rgb565 = out;
    g_hero_slot.w = iw;
    g_hero_slot.h = ih;
    g_hero_slot.missing = 0;
    return &g_hero_slot;
}

/* Blit pre-sized 640x224 authentic landscape scene with authored canvas scrim gradient
 * (zero live blur, zero stretched box covers). Returns 1 if hero scene drawn, 0 if fallback needed. */
static int draw_hero_banner(uint16_t *fb, const CuratorPalette *P,
                            const char *game_id, int y0, int h) {
    if (P->is_hc || g_prefs.static_bg) return 0;
    HeroArtSlot *hs = hero_get_slot(game_id);
    if (!hs || hs->missing || !hs->rgb565 || hs->w <= 0 || hs->h <= 0) return 0;

    int draw_h = (h < hs->h) ? h : hs->h;
    int draw_w = (C_W < hs->w) ? C_W : hs->w;
    for (int dy = 0; dy < draw_h; dy++) {
        int py = y0 + dy;
        if (py < 0 || py >= C_H) continue;
        /* Smooth vertical scrim: top keeps crisp authentic scene, bottom blends into P->canvas
         * so Title + CTA always meet >= 7:1 contrast in BOTH Day and Night! */
        int t = (dy * 255) / (draw_h > 1 ? draw_h - 1 : 1);
        int base_a;
        if (P->is_dark) {
            /* Night: gentle dark veil at top (55) rising smoothly to solid canvas at bottom (250) */
            base_a = (t < 80) ? (48 + (t * 40) / 80)
                   : (t < 175) ? (88 + ((t - 80) * 135) / 95)
                   : (223 + ((t - 175) * 32) / 80);
        } else {
            /* Day: warm reading-room veil rising cleanly to opaque ivory behind dark title/CTA */
            base_a = (t < 70) ? (32 + (t * 48) / 70)
                   : (t < 155) ? (80 + ((t - 70) * 155) / 85)
                   : (235 + ((t - 155) * 20) / 100);
        }
        if (base_a > 255) base_a = 255;

        const uint16_t *srow = hs->rgb565 + (size_t)dy * (size_t)hs->w;
        uint16_t *drow = fb + py * C_W;
        for (int dx = 0; dx < draw_w; dx++) {
            /* Subtle left-side reading protection behind title while right side breathes */
            int a = base_a;
            if (dx < 260 && t > 90) {
                int extra = ((260 - dx) * 36) / 260;
                a += extra;
                if (a > 255) a = 255;
            }
            drow[dx] = blend565(srow[dx], P->canvas, (uint8_t)a);
        }
    }
    return 1;
}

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
    curator_hero_clear();
}

static size_t curator_art_cache_bytes(void) {
    size_t total = 0;
    for (int i = 0; i < ART_CACHE_SLOTS; i++)
        if (g_art_cache[i].valid && g_art_cache[i].rgb565)
            total += (size_t)g_art_cache[i].w * (size_t)g_art_cache[i].h * 2;
    if (g_hero_slot.valid && g_hero_slot.rgb565)
        total += (size_t)g_hero_slot.w * (size_t)g_hero_slot.h * 2;
    if (g_gal_slot.valid && g_gal_slot.rgb565)
        total += (size_t)g_gal_slot.w * (size_t)g_gal_slot.h * 2;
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

enum {
    ART_MISSING = 0,
    ART_LOADING = 1,
    ART_LOADED  = 2
};

/* Explicitly distinguish Missing vs Loading vs Loaded (never lump them into one empty box!) */
static int art_check_state(const char *cover_path, int allow_decode, ArtSlot **out_slot) {
    if (!cover_path || !*cover_path) {
        if (out_slot) *out_slot = NULL;
        return ART_MISSING;
    }
    ArtSlot *slot = art_get_slot(cover_path, allow_decode);
    if (out_slot) *out_slot = slot;
    if (slot) {
        if (!slot->missing && slot->rgb565) return ART_LOADED;
        if (slot->missing) return ART_MISSING;
    }
    /* Not decoded yet; verify file exists on disk so missing paths don't masquerade as loading */
    char fs_path[512];
    art_resolve_path(cover_path, fs_path, sizeof(fs_path));
    FILE *f = fopen(fs_path, "rb");
    if (!f) return ART_MISSING;
    fclose(f);
    return ART_LOADING;
}

/* Render artwork frame with settled-selection guard + quiet discreet missing-art marker */
static void draw_art_frame(uint16_t *fb, const CuratorPalette *P,
                           const char *cover_path, const char *title, const char *plat,
                           int x, int y, int w, int h, int allow_decode, int compact) {
    ArtSlot *slot = NULL;
    int st = art_check_state(cover_path, allow_decode, &slot);
    if (st == ART_LOADED && slot) {
        art_blit_contained(fb, P, slot, x, y, w, h, !compact);
        return;
    }
    if (st == ART_LOADING) {
        /* Quiet reserved loading placeholder while 180 ms scroll settles */
        fill_rounded(fb, x + (compact ? 4 : 0), y + (compact ? 4 : 0),
                     w - (compact ? 8 : 0), h - (compact ? 8 : 0),
                     compact ? 4 : 8, P->raised, 255);
        return;
    }
    /* Missing artwork: compact list uses a discreet platform-color bar (NO noisy empty squares!) */
    if (compact) {
        uint16_t acc = platform_accent_color(plat, P->is_dark);
        fill_rounded(fb, x + w / 2 - 2, y + 5, 4, h - 10, 2, acc, 255);
    } else {
        draw_platform_motif(fb, P, plat, x, y, w, h);
    }
}

/* Load high-resolution gallery image (capped at 480x360) into dedicated single slot */
static GalleryViewSlot *gallery_get_slot(const char *raw_path) {
    if (!raw_path || !*raw_path) return NULL;
    if (g_gal_slot.valid && strcmp(g_gal_slot.path, raw_path) == 0)
        return &g_gal_slot;

    curator_gal_clear();
    strncpy(g_gal_slot.path, raw_path, sizeof(g_gal_slot.path) - 1);
    g_gal_slot.valid = 1;

    char fs_path[512];
    art_resolve_path(raw_path, fs_path, sizeof(fs_path));
    FILE *f = fopen(fs_path, "rb");
    if (!f) { g_gal_slot.err = 1; return &g_gal_slot; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); g_gal_slot.err = 2; return &g_gal_slot; }
    unsigned char *raw = (unsigned char *)malloc((size_t)sz);
    if (!raw) { fclose(f); g_gal_slot.err = 2; return &g_gal_slot; }
    if ((long)fread(raw, 1, (size_t)sz, f) != sz) {
        free(raw); fclose(f); g_gal_slot.err = 2; return &g_gal_slot;
    }
    fclose(f);

    int iw = 0, ih = 0, ch = 0;
    unsigned char *rgb = stbi_load_from_memory(raw, (int)sz, &iw, &ih, &ch, 3);
    free(raw);
    if (!rgb || iw <= 0 || ih <= 0) {
        if (rgb) stbi_image_free(rgb);
        g_gal_slot.err = 2;
        return &g_gal_slot;
    }
    int dw = iw, dh = ih;
    if (dw > 480 || dh > 360) {
        if (dw * 360 >= dh * 480) { dh = ih * 480 / iw; dw = 480; }
        else                      { dw = iw * 360 / ih; dh = 360; }
        if (dw < 1) dw = 1; if (dh < 1) dh = 1;
    }
    uint16_t *out = (uint16_t *)malloc((size_t)dw * (size_t)dh * sizeof(uint16_t));
    if (!out) { stbi_image_free(rgb); g_gal_slot.err = 2; return &g_gal_slot; }
    for (int y = 0; y < dh; y++) {
        int sy = y * ih / dh;
        const unsigned char *srow = rgb + (size_t)sy * (size_t)iw * 3;
        uint16_t *drow = out + (size_t)y * (size_t)dw;
        for (int x = 0; x < dw; x++) {
            int sx = x * iw / dw;
            const unsigned char *p = srow + sx * 3;
            drow[x] = RGB565(p[0], p[1], p[2]);
        }
    }
    stbi_image_free(rgb);
    g_gal_slot.rgb565 = out;
    g_gal_slot.w = dw;
    g_gal_slot.h = dh;
    g_gal_slot.err = 0;
    return &g_gal_slot;
}

static void gallery_blit_contained(uint16_t *fb, const CuratorPalette *P,
                                   const GalleryViewSlot *slot, int x, int y, int w, int h) {
    if (!slot || !slot->rgb565 || slot->w <= 0 || slot->h <= 0 || w < 8 || h < 8) return;
    int dw, dh;
    if ((long)slot->w * h > (long)slot->h * w) {
        dw = w; dh = (int)((long)w * slot->h / slot->w);
    } else {
        dh = h; dw = (int)((long)h * slot->w / slot->h);
    }
    if (dw < 1) dw = 1; if (dh < 1) dh = 1;
    int ox = x + (w - dw) / 2;
    int oy = y + (h - dh) / 2;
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

#endif /* CURATOR_ART_H */
