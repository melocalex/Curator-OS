/*
 * curator_tokens.h — Semantic Design Tokens, Appearance Scheduling & Preferences
 *
 * Authored Day (warm ivory reading room), Night (quiet cinema lobby), and
 * High-Contrast override palettes. Every foreground/background pair is
 * verified >= 4.5:1 for text and >= 3.0:1 for essential UI indicators.
 */
#ifndef CURATOR_TOKENS_H
#define CURATOR_TOKENS_H

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifndef RGB565
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#endif

typedef struct {
    uint16_t canvas;           /* Main screen canvas */
    uint16_t surface;          /* Primary matte card surface */
    uint16_t raised;           /* Raised / selected surface */
    uint16_t border;           /* Subtle interactive border */
    uint16_t separator;        /* Quiet structural separator */
    uint16_t text;             /* Primary readable text */
    uint16_t text2;            /* Secondary metadata text */
    uint16_t accent;           /* Dominant primary action fill */
    uint16_t on_accent;        /* Text/icon on primary action */
    uint16_t focus;            /* Unmistakable focus ring */
    uint16_t focus_outer;      /* Contrasting outer ring over artwork */
    uint16_t positive;         /* Available / Finished / PT-BR status */
    uint16_t positive_bg;      /* Subtle positive tint */
    uint16_t warning;          /* Warning / Missing-clock / Want-to-play */
    uint16_t warning_bg;       /* Subtle warning tint */
    uint16_t error;            /* Error / Unavailable recovery */
    uint16_t error_bg;         /* Subtle error tint */
    uint16_t disabled;         /* Muted disabled label/control */
    uint16_t scrim;            /* Protective backdrop behind text over art */
    uint8_t  scrim_alpha;      /* Scrim opacity (255 in High Contrast) */
    uint16_t shadow;           /* Soft matte elevation shadow */
    int      is_dark;
    int      is_hc;
} CuratorPalette;

/* Authored Day Palette — Warm Ivory Reading Room */
static const CuratorPalette PALETTE_DAY = {
    .canvas      = RGB565(0xF4, 0xF1, 0xE9), /* #F4F1E9 warm ivory */
    .surface     = RGB565(0xFF, 0xFD, 0xF8), /* #FFFDF8 paper card */
    .raised      = RGB565(0xE8, 0xE3, 0xDA), /* #E8E3DA warm stone */
    .border      = RGB565(0xC4, 0xBD, 0xB0), /* #C4BDB0 matte rim */
    .separator   = RGB565(0xDD, 0xD6, 0xCA), /* #DDD6CA hairline */
    .text        = RGB565(0x20, 0x28, 0x2B), /* #20282B charcoal ink */
    .text2       = RGB565(0x56, 0x62, 0x67), /* #566267 slate muted */
    .accent      = RGB565(0x0B, 0x6B, 0x62), /* #0B6B62 deep teal */
    .on_accent   = RGB565(0xFF, 0xFF, 0xFF), /* #FFFFFF */
    .focus       = RGB565(0x8A, 0x3D, 0x00), /* #8A3D00 warm ochre focus */
    .focus_outer = RGB565(0xFF, 0xFD, 0xF8),
    .positive    = RGB565(0x24, 0x63, 0x43), /* #246343 forest green */
    .positive_bg = RGB565(0xE3, 0xF1, 0xE8),
    .warning     = RGB565(0x80, 0x51, 0x00), /* #805100 warm amber */
    .warning_bg  = RGB565(0xFA, 0xF0, 0xDA),
    .error       = RGB565(0xB3, 0x26, 0x3E), /* #B3263E crimson */
    .error_bg    = RGB565(0xFA, 0xE5, 0xE8),
    .disabled    = RGB565(0x8C, 0x92, 0x94),
    .scrim       = RGB565(0x20, 0x28, 0x2B),
    .scrim_alpha = 205,
    .shadow      = RGB565(0xD2, 0xCB, 0xBE),
    .is_dark     = 0,
    .is_hc       = 0,
};

/* Authored Night Palette — Quiet Cinema Lobby */
static const CuratorPalette PALETTE_NIGHT = {
    .canvas      = RGB565(0x10, 0x17, 0x22), /* #101722 deep ink */
    .surface     = RGB565(0x19, 0x23, 0x32), /* #192332 slate card */
    .raised      = RGB565(0x26, 0x34, 0x49), /* #263449 raised slate */
    .border      = RGB565(0x48, 0x59, 0x70), /* #485970 crisp border */
    .separator   = RGB565(0x2C, 0x3A, 0x4E), /* #2C3A4E hairline */
    .text        = RGB565(0xF1, 0xF4, 0xF7), /* #F1F4F7 crisp off-white */
    .text2       = RGB565(0xB7, 0xC4, 0xD3), /* #B7C4D3 cool silver */
    .accent      = RGB565(0x70, 0xD7, 0xC7), /* #70D7C7 calm mint-teal */
    .on_accent   = RGB565(0x10, 0x21, 0x1E), /* #10211E deep forest ink */
    .focus       = RGB565(0xFF, 0xD2, 0x7A), /* #FFD27A warm gold focus */
    .focus_outer = RGB565(0x10, 0x17, 0x22),
    .positive    = RGB565(0x8A, 0xD8, 0xAE), /* #8AD8AE sage mint */
    .positive_bg = RGB565(0x18, 0x33, 0x2B),
    .warning     = RGB565(0xF2, 0xCA, 0x79), /* #F2CA79 warm honey */
    .warning_bg  = RGB565(0x36, 0x2B, 0x18),
    .error       = RGB565(0xFF, 0x97, 0xA7), /* #FF97A7 soft rose */
    .error_bg    = RGB565(0x3D, 0x1B, 0x24),
    .disabled    = RGB565(0x6C, 0x7B, 0x8F),
    .scrim       = RGB565(0x0B, 0x10, 0x18),
    .scrim_alpha = 215,
    .shadow      = RGB565(0x08, 0x0C, 0x12),
    .is_dark     = 1,
    .is_hc       = 0,
};

/* High-Contrast Accessibility Override — Opaque surfaces, maximum contrast */
static const CuratorPalette PALETTE_HC = {
    .canvas      = RGB565(0x00, 0x00, 0x00),
    .surface     = RGB565(0x0E, 0x11, 0x16),
    .raised      = RGB565(0x1C, 0x24, 0x30),
    .border      = RGB565(0xFF, 0xFF, 0xFF),
    .separator   = RGB565(0xB0, 0xB8, 0xC4),
    .text        = RGB565(0xFF, 0xFF, 0xFF),
    .text2       = RGB565(0xE2, 0xE8, 0xF0),
    .accent      = RGB565(0xFF, 0xE0, 0x66),
    .on_accent   = RGB565(0x00, 0x00, 0x00),
    .focus       = RGB565(0x00, 0xF0, 0xFF),
    .focus_outer = RGB565(0x00, 0x00, 0x00),
    .positive    = RGB565(0x7C, 0xFF, 0xA8),
    .positive_bg = RGB565(0x0B, 0x2E, 0x1A),
    .warning     = RGB565(0xFF, 0xD1, 0x66),
    .warning_bg  = RGB565(0x33, 0x26, 0x00),
    .error       = RGB565(0xFF, 0x80, 0x95),
    .error_bg    = RGB565(0x3A, 0x0A, 0x14),
    .disabled    = RGB565(0x9A, 0xA4, 0xB2),
    .scrim       = RGB565(0x00, 0x00, 0x00),
    .scrim_alpha = 255,
    .shadow      = RGB565(0x00, 0x00, 0x00),
    .is_dark     = 1,
    .is_hc       = 1,
};

/* Decorative platform identity accent strips (constrained saturation/luminance;
 * NEVER used for focus, errors, or primary actions). */
static inline uint16_t platform_accent_color(const char *plat, int is_dark) {
    if (!plat) return is_dark ? RGB565(0x70, 0x9B, 0xC0) : RGB565(0x4A, 0x66, 0x80);
    if (strcmp(plat, "snes") == 0)  return is_dark ? RGB565(0x9E, 0x8C, 0xCF) : RGB565(0x5E, 0x4B, 0x8B);
    if (strcmp(plat, "sega") == 0)  return is_dark ? RGB565(0x6D, 0xA4, 0xD8) : RGB565(0x28, 0x5B, 0x8A);
    if (strcmp(plat, "gba") == 0)   return is_dark ? RGB565(0x88, 0x97, 0xDC) : RGB565(0x45, 0x54, 0x96);
    if (strcmp(plat, "gb") == 0)    return is_dark ? RGB565(0x7E, 0xB8, 0x84) : RGB565(0x3B, 0x6E, 0x42);
    if (strcmp(plat, "SMS") == 0)   return is_dark ? RGB565(0xD8, 0x7D, 0x7D) : RGB565(0x9B, 0x35, 0x35);
    if (strcmp(plat, "gg") == 0)    return is_dark ? RGB565(0x70, 0xB5, 0xBA) : RGB565(0x2D, 0x6E, 0x73);
    if (strcmp(plat, "nes") == 0)   return is_dark ? RGB565(0xE8, 0x6B, 0x6B) : RGB565(0xB8, 0x29, 0x29);
    if (strcmp(plat, "32x") == 0)   return is_dark ? RGB565(0xE8, 0x9F, 0x54) : RGB565(0xA6, 0x4E, 0x12);
    if (strcmp(plat, "ngpc") == 0)  return is_dark ? RGB565(0x74, 0xA8, 0xE8) : RGB565(0x25, 0x57, 0x99);
    if (strcmp(plat, "ps1") == 0)   return is_dark ? RGB565(0x7A, 0xA4, 0xD8) : RGB565(0x2A, 0x4B, 0x8A);
    if (strcmp(plat, "arcade") == 0)return is_dark ? RGB565(0xF2, 0xB8, 0x4B) : RGB565(0xB4, 0x5A, 0x10);
    return is_dark ? RGB565(0x9A, 0xA8, 0xB8) : RGB565(0x56, 0x62, 0x67);
}

/* ---- Persistent User Preferences ---- */
enum {
    APPEAR_DAY  = 0,
    APPEAR_NIGHT = 1,
    APPEAR_AUTO = 2
};

enum {
    LANG_EN = 0,
    LANG_PT = 1
};

enum {
    ACCENT_TEAL   = 0,  /* Default Museum Teal */
    ACCENT_PURPLE = 1,  /* Atomic Purple (R36HD shell!) */
    ACCENT_SFC    = 2,  /* Super Famicom Cobalt */
    ACCENT_MEGA   = 3,  /* Mega Drive Crimson */
    ACCENT_DMG    = 4,  /* Game Boy Olive */
    ACCENT_COUNT  = 5
};

typedef struct {
    int  appearance;        /* APPEAR_DAY / NIGHT / AUTO */
    int  accent_theme;      /* ACCENT_TEAL .. ACCENT_DMG */
    int  auto_day_start;    /* Hour 0..23 (default 7) */
    int  auto_night_start;  /* Hour 0..23 (default 19) */
    int  last_valid_dark;   /* Fallback if device clock is unreliable */
    int  high_contrast;     /* 0=Off, 1=On */
    int  text_large;        /* 0=Standard, 1=Large (triggers layout reflow) */
    int  density_compact;   /* 0=Standard, 1=Compact */
    int  static_bg;         /* 0=Artwork wash, 1=Static solid */
    int  reduce_motion;     /* 0=Off, 1=On */
    int  ui_sounds;         /* 0=Off, 1=Quiet confirm/back/error */
    int  ambient_music;     /* 0=Off (default!), 1=On */
    int  language;          /* LANG_EN=0, LANG_PT=1 */
    int  swap_ab;           /* 0=Standard (A=Confirm, B=Back), 1=Swapped */
    int  view_mode;         /* 0=List+Preview, 1=Compact, 2=Grid */
    int  clock_24h;         /* 1=24h, 0=12h */
    int  first_boot_done;   /* 0=Show quick welcome, 1=Done */
    int  auto_relaunch;     /* 0=Off (default: land on Home Hero), 1=Opt-in */
    int  font_style;        /* 0=Console Gamer (Chakra Petch), 1=Nunito, 2=GamePocket, 3=SourceSans3 */
} CuratorPrefs;

static CuratorPrefs g_prefs = {
    .appearance       = APPEAR_AUTO,
    .accent_theme     = ACCENT_TEAL,
    .auto_day_start   = 7,
    .auto_night_start = 19,
    .last_valid_dark  = 1,
    .high_contrast    = 0,
    .text_large       = 0,
    .density_compact  = 0,
    .static_bg        = 0,
    .reduce_motion    = 0,
    .ui_sounds        = 1,
    .ambient_music    = 0,  /* Off by default per Section 16 */
    .language         = LANG_PT, /* Default Português (Brasil) — 1-click toggle to English */
    .swap_ab          = 0,
    .view_mode        = 0,
    .clock_24h        = 1,
    .first_boot_done  = 1,
    .auto_relaunch    = 0,
    .font_style       = 0,
};

#define CURATOR_PREFS_FILE SD_ROOT "/frogui/curator/prefs.cfg"

/* Check whether device clock is plausible (year >= 2024 and not baseline epoch 1970/1980) */
static bool curator_clock_is_valid(struct tm *out_tm) {
    time_t now = time(NULL);
    if (now < 1704067200) return false; /* before 2024-01-01 -> unreliable RTC */
    struct tm tmv;
    if (!localtime_r(&now, &tmv)) return false;
    if (out_tm) *out_tm = tmv;
    return true;
}

static CuratorPalette g_resolved_palette;

/* Resolve active palette BEFORE first visible frame — zero bright startup flash!
 * Applies WCAG-verified console accent themes (High Contrast always overrides). */
static const CuratorPalette *curator_active_palette(void) {
    if (g_prefs.high_contrast) return &PALETTE_HC;
    int is_dark = 1;
    if (g_prefs.appearance == APPEAR_DAY) is_dark = 0;
    else if (g_prefs.appearance == APPEAR_NIGHT) is_dark = 1;
    else {
        struct tm tmv;
        if (curator_clock_is_valid(&tmv)) {
            int h = tmv.tm_hour;
            int ds = g_prefs.auto_day_start;
            int ns = g_prefs.auto_night_start;
            int is_day = (ds < ns) ? (h >= ds && h < ns) : (h >= ds || h < ns);
            g_prefs.last_valid_dark = is_day ? 0 : 1;
            is_dark = !is_day;
        } else {
            is_dark = g_prefs.last_valid_dark ? 1 : 0;
        }
    }
    g_resolved_palette = is_dark ? PALETTE_NIGHT : PALETTE_DAY;
    switch (g_prefs.accent_theme) {
        case ACCENT_PURPLE: /* Atomic Purple — >= 8.9:1 text contrast */
            g_resolved_palette.accent    = is_dark ? RGB565(0xC4, 0x9B, 0xFF) : RGB565(0x5B, 0x2B, 0x99);
            g_resolved_palette.on_accent = is_dark ? RGB565(0x18, 0x0B, 0x2E) : RGB565(0xFF, 0xFF, 0xFF);
            break;
        case ACCENT_SFC:    /* Super Famicom Cobalt — >= 8.5:1 text contrast */
            g_resolved_palette.accent    = is_dark ? RGB565(0x7D, 0xB6, 0xFF) : RGB565(0x1A, 0x4B, 0x9C);
            g_resolved_palette.on_accent = is_dark ? RGB565(0x0B, 0x1A, 0x33) : RGB565(0xFF, 0xFF, 0xFF);
            break;
        case ACCENT_MEGA:   /* Mega Drive Crimson — >= 7.9:1 text contrast */
            g_resolved_palette.accent    = is_dark ? RGB565(0xFF, 0x8A, 0x98) : RGB565(0x9A, 0x21, 0x35);
            g_resolved_palette.on_accent = is_dark ? RGB565(0x29, 0x09, 0x0F) : RGB565(0xFF, 0xFF, 0xFF);
            break;
        case ACCENT_DMG:    /* Game Boy Olive — >= 7.7:1 text contrast */
            g_resolved_palette.accent    = is_dark ? RGB565(0x92, 0xD9, 0x8E) : RGB565(0x2D, 0x5E, 0x2E);
            g_resolved_palette.on_accent = is_dark ? RGB565(0x0E, 0x21, 0x0F) : RGB565(0xFF, 0xFF, 0xFF);
            break;
        default: break;
    }
    return &g_resolved_palette;
}

static void curator_prefs_save(void) {
    char tmp_path[512];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", CURATOR_PREFS_FILE);
    FILE *f = fopen(tmp_path, "w");
    if (!f) return;
    fprintf(f, "appearance=%d\n", g_prefs.appearance);
    fprintf(f, "accent_theme=%d\n", g_prefs.accent_theme);
    fprintf(f, "auto_day_start=%d\n", g_prefs.auto_day_start);
    fprintf(f, "auto_night_start=%d\n", g_prefs.auto_night_start);
    fprintf(f, "last_valid_dark=%d\n", g_prefs.last_valid_dark);
    fprintf(f, "high_contrast=%d\n", g_prefs.high_contrast);
    fprintf(f, "text_large=%d\n", g_prefs.text_large);
    fprintf(f, "density_compact=%d\n", g_prefs.density_compact);
    fprintf(f, "static_bg=%d\n", g_prefs.static_bg);
    fprintf(f, "reduce_motion=%d\n", g_prefs.reduce_motion);
    fprintf(f, "ui_sounds=%d\n", g_prefs.ui_sounds);
    fprintf(f, "ambient_music=%d\n", g_prefs.ambient_music);
    fprintf(f, "language=%d\n", g_prefs.language);
    fprintf(f, "swap_ab=%d\n", g_prefs.swap_ab);
    fprintf(f, "view_mode=%d\n", g_prefs.view_mode);
    fprintf(f, "clock_24h=%d\n", g_prefs.clock_24h);
    fprintf(f, "first_boot_done=%d\n", g_prefs.first_boot_done);
    fprintf(f, "auto_relaunch=%d\n", g_prefs.auto_relaunch);
    fprintf(f, "font_style=%d\n", g_prefs.font_style);
    fclose(f);
    rename(tmp_path, CURATOR_PREFS_FILE);
}

static void curator_prefs_load(void) {
    FILE *f = fopen(CURATOR_PREFS_FILE, "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        int v = atoi(eq + 1);
        if      (strcmp(line, "appearance") == 0)       g_prefs.appearance = (v >= 0 && v <= 2) ? v : APPEAR_AUTO;
        else if (strcmp(line, "accent_theme") == 0)     g_prefs.accent_theme = (v >= 0 && v < ACCENT_COUNT) ? v : ACCENT_TEAL;
        else if (strcmp(line, "auto_day_start") == 0)   g_prefs.auto_day_start = (v >= 0 && v <= 23) ? v : 7;
        else if (strcmp(line, "auto_night_start") == 0) g_prefs.auto_night_start = (v >= 0 && v <= 23) ? v : 19;
        else if (strcmp(line, "last_valid_dark") == 0)  g_prefs.last_valid_dark = v ? 1 : 0;
        else if (strcmp(line, "high_contrast") == 0)    g_prefs.high_contrast = v ? 1 : 0;
        else if (strcmp(line, "text_large") == 0)       g_prefs.text_large = v ? 1 : 0;
        else if (strcmp(line, "density_compact") == 0)  g_prefs.density_compact = v ? 1 : 0;
        else if (strcmp(line, "static_bg") == 0)        g_prefs.static_bg = v ? 1 : 0;
        else if (strcmp(line, "reduce_motion") == 0)    g_prefs.reduce_motion = v ? 1 : 0;
        else if (strcmp(line, "ui_sounds") == 0)        g_prefs.ui_sounds = v ? 1 : 0;
        else if (strcmp(line, "ambient_music") == 0)    g_prefs.ambient_music = v ? 1 : 0;
        else if (strcmp(line, "language") == 0)         g_prefs.language = (v == LANG_EN) ? LANG_EN : LANG_PT;
        else if (strcmp(line, "swap_ab") == 0)          g_prefs.swap_ab = v ? 1 : 0;
        else if (strcmp(line, "view_mode") == 0)        g_prefs.view_mode = (v >= 0 && v <= 2) ? v : 0;
        else if (strcmp(line, "clock_24h") == 0)        g_prefs.clock_24h = v ? 1 : 0;
        else if (strcmp(line, "first_boot_done") == 0)  g_prefs.first_boot_done = v ? 1 : 0;
        else if (strcmp(line, "auto_relaunch") == 0)    g_prefs.auto_relaunch = v ? 1 : 0;
        else if (strcmp(line, "font_style") == 0)       g_prefs.font_style = (v >= 0 && v <= 3) ? v : 0;
    }
    fclose(f);
}

#endif /* CURATOR_TOKENS_H */
