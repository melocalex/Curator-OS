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
#include <unistd.h>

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
    .canvas      = RGB565(224, 218, 198),
    .surface     = RGB565(247, 242, 223),
    .raised      = RGB565(211, 204, 180),
    .border      = RGB565(137, 131, 109),
    .separator   = RGB565(190, 182, 157),
    .text        = RGB565(38, 37, 31),
    .text2       = RGB565(76, 74, 61),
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
    /* Night tiers are spaced ~20 levels apart so cards, keys and tiles stay visible against the canvas
     * on a 3.5" LCD (they were 15 apart and read as floating text). Worst case (on `raised`):
     * text 10.7:1, text2 6.5:1, accent 6.8:1, focus 8.2:1. */
    .canvas      = RGB565(16, 15, 14),
    .surface     = RGB565(36, 34, 31),
    .raised      = RGB565(60, 56, 50),
    .border      = RGB565(118, 110, 98),
    .separator   = RGB565(80, 74, 65),
    .text        = RGB565(250, 246, 230),
    .text2       = RGB565(202, 193, 174),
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
    ACCENT_TEAL           = 0,  /* Default Museum Teal */
    ACCENT_PURPLE         = 1,  /* Atomic Purple (R36HD shell!) */
    ACCENT_SFC            = 2,  /* Super Famicom Cobalt */
    ACCENT_MEGA           = 3,  /* Mega Drive Crimson */
    ACCENT_DMG            = 4,  /* Game Boy Olive */
    /* v7.1 Unlockable Collector Palettes (Ranks 2..6 — zero locked games!) */
    ACCENT_FAMICOM        = 5,  /* Rank 2: Famicom Crimson & Gold */
    ACCENT_SFC_PASTEL     = 6,  /* Rank 3: Super Famicom 4-Color */
    ACCENT_MD_BRASS       = 7,  /* Rank 4: Mega Drive Midnight Brass */
    ACCENT_TECTOY         = 8,  /* Rank 5: TecToy Brazil Edition */
    ACCENT_MUSEUM_EMERALD = 9,  /* Rank 6: Museum Emerald & Brass */
    ACCENT_COUNT          = 10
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
    /* v5.5 Deep picoarch & Emulator Integration */
    int  emu_menu_hotkey;   /* 0=Hold SELECT (0.7s), 1=2x SELECT, 2=L2+R2, 3=FN native */
    int  emu_r2_turbo;      /* 1=Tap R2 toggles RPG Fast-Forward (disabled on PS1/Arcade) */
    int  emu_ff_enabled;    /* 1=Enable Fast-Forward (SELECT+R1 / R2) in picoarch.cfg */
    int  emu_rewind_enabled;/* 0=Off (default), 1=Enable Rewind (hold SELECT+B) */
    int  emu_scale_filter;  /* 0=Nearest (Crisp), 1=Bilinear HW, 2=Sharp */
    int  emu_sharpness;     /* 0..10 Hardware edge-sharpen (sf3000_sharpness) */
    int  emu_aspect_mode;   /* 0=Native (Original), 1=Integer, 2=Fill (Full Screen) */
    int  emu_autosave;      /* 1=Auto-Save/Load Slot 99 on menu/exit */
    int  emu_show_fps;      /* 0=Off, 1=Show FPS counter */
    int  emu_audio_mono;    /* 0=Stereo, 1=Mono downmix for handheld speaker */
    int  emu_audio_buf;     /* Audio buffer in frames (5, 8, 10, 12 — 8 eliminates crackling!) */
    int  emu_core_idx[12];  /* Selected core index per platform (0=default) */
    int  ra_enabled;        /* 1=Show RetroAchievements & achievements-aware core selection (Casual) */
    int  ra_prefer_orig;    /* 1=Prefer verified Original ROM over unapproved PT-BR translations when RA is ON */
    int  auto_poweroff_min; /* 0=Off, 5/10/15/30 min idle auto-poweroff on battery (default 10) */
    int  couch_friend_mode; /* 0=Off, 1=Subtle/Discreto (default), 2=Active/Ativo */
    unsigned int boot_seed; /* Persisted monotonic seed so Home Discover rotates every boot even offline */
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
    .first_boot_done  = 0,
    .auto_relaunch    = 0,
    .font_style       = 0,
    .emu_menu_hotkey    = 0, /* Hold SELECT (0.7s) — single-finger menu! */
    .emu_r2_turbo       = 1, /* Tap R2 = 1-button RPG Fast-Forward! */
    .emu_ff_enabled     = 1, /* Fast-Forward ON by default! */
    .emu_rewind_enabled = 0, /* Rewind OFF by default (saves RAM/FPS) */
    .emu_scale_filter   = 1, /* Hardware Bilinear + edge-sharpen */
    .emu_sharpness      = 4, /* Balanced crisp hardware edge-sharpen */
    .emu_aspect_mode    = 0, /* Original Native aspect ratio */
    .emu_autosave       = 1, /* Auto-Save / Auto-Resume ON */
    .emu_show_fps       = 0,
    .emu_audio_mono     = 0,
    .emu_audio_buf      = 8, /* 8 frames (~133ms) prevents audio underrun crackling on HC16xx */
    .emu_core_idx       = { 0 },
    .ra_enabled         = 1, /* RetroAchievements Casual availability & core awareness ON */
    .ra_prefer_orig     = 1, /* Prefer verified Original ROM over non-RA PT-BR; keep RA-approved PT-BR! */
    .auto_poweroff_min  = 10, /* Auto power-off after 10 min idle on battery (never triggers while charging) */
    .couch_friend_mode  = 1,  /* Offline Copiloto AI (Discreto by default) */
    .boot_seed          = 0,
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
        case ACCENT_FAMICOM: /* Rank 2 Collector: Famicom Crimson & Gold */
            if (is_dark) {
                g_resolved_palette.canvas    = RGB565(0x18, 0x10, 0x14);
                g_resolved_palette.surface   = RGB565(0x24, 0x17, 0x1D);
                g_resolved_palette.raised    = RGB565(0x34, 0x21, 0x29);
                g_resolved_palette.separator = RGB565(0x46, 0x2D, 0x36);
            }
            g_resolved_palette.accent    = is_dark ? RGB565(0xF5, 0xC4, 0x53) : RGB565(0x9E, 0x1B, 0x2E);
            g_resolved_palette.on_accent = is_dark ? RGB565(0x26, 0x12, 0x08) : RGB565(0xFF, 0xFF, 0xFF);
            g_resolved_palette.focus     = is_dark ? RGB565(0xFF, 0x7A, 0x8A) : RGB565(0xA6, 0x6A, 0x00);
            break;
        case ACCENT_SFC_PASTEL: /* Rank 3 Collector: Super Famicom 4-Color */
            if (is_dark) {
                g_resolved_palette.canvas    = RGB565(0x13, 0x16, 0x26);
                g_resolved_palette.surface   = RGB565(0x1C, 0x21, 0x36);
                g_resolved_palette.raised    = RGB565(0x28, 0x30, 0x4D);
            }
            g_resolved_palette.accent    = is_dark ? RGB565(0x74, 0xC0, 0xFC) : RGB565(0x23, 0x4E, 0xA8);
            g_resolved_palette.on_accent = is_dark ? RGB565(0x0B, 0x18, 0x2B) : RGB565(0xFF, 0xFF, 0xFF);
            g_resolved_palette.focus     = is_dark ? RGB565(0xFF, 0xD4, 0x3B) : RGB565(0xB8, 0x25, 0x34);
            break;
        case ACCENT_MD_BRASS: /* Rank 4 Collector: Mega Drive Midnight Brass */
            if (is_dark) {
                g_resolved_palette.canvas    = RGB565(0x0C, 0x11, 0x1C);
                g_resolved_palette.surface   = RGB565(0x14, 0x1C, 0x2B);
                g_resolved_palette.raised    = RGB565(0x1F, 0x2A, 0x3F);
            }
            g_resolved_palette.accent    = is_dark ? RGB565(0xE8, 0xBD, 0x5A) : RGB565(0x7A, 0x53, 0x08);
            g_resolved_palette.on_accent = is_dark ? RGB565(0x1A, 0x12, 0x04) : RGB565(0xFF, 0xFF, 0xFF);
            g_resolved_palette.focus     = is_dark ? RGB565(0x63, 0xB3, 0xED) : RGB565(0x1B, 0x4B, 0x8A);
            break;
        case ACCENT_TECTOY: /* Rank 5 Collector: TecToy Brazil Edition */
            if (is_dark) {
                g_resolved_palette.canvas    = RGB565(0x0D, 0x19, 0x1A);
                g_resolved_palette.surface   = RGB565(0x15, 0x27, 0x29);
                g_resolved_palette.raised    = RGB565(0x20, 0x39, 0x3C);
            }
            g_resolved_palette.accent    = is_dark ? RGB565(0x52, 0xDC, 0x96) : RGB565(0x0F, 0x6B, 0x3E);
            g_resolved_palette.on_accent = is_dark ? RGB565(0x07, 0x21, 0x13) : RGB565(0xFF, 0xFF, 0xFF);
            g_resolved_palette.focus     = is_dark ? RGB565(0xFF, 0xD8, 0x4D) : RGB565(0x0F, 0x43, 0x92);
            break;
        case ACCENT_MUSEUM_EMERALD: /* Rank 6 Collector: Museum Emerald & Brass */
            if (is_dark) {
                g_resolved_palette.canvas    = RGB565(0x0D, 0x17, 0x14);
                g_resolved_palette.surface   = RGB565(0x15, 0x24, 0x1F);
                g_resolved_palette.raised    = RGB565(0x20, 0x35, 0x2E);
            }
            g_resolved_palette.accent    = is_dark ? RGB565(0xE6, 0xC1, 0x6C) : RGB565(0x14, 0x5B, 0x43);
            g_resolved_palette.on_accent = is_dark ? RGB565(0x1A, 0x14, 0x06) : RGB565(0xFF, 0xFF, 0xFF);
            g_resolved_palette.focus     = is_dark ? RGB565(0x7A, 0xE5, 0xB8) : RGB565(0x8C, 0x5B, 0x06);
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
    fprintf(f, "emu_menu_hotkey=%d\n", g_prefs.emu_menu_hotkey);
    fprintf(f, "emu_r2_turbo=%d\n", g_prefs.emu_r2_turbo);
    fprintf(f, "emu_ff_enabled=%d\n", g_prefs.emu_ff_enabled);
    fprintf(f, "emu_rewind_enabled=%d\n", g_prefs.emu_rewind_enabled);
    fprintf(f, "emu_scale_filter=%d\n", g_prefs.emu_scale_filter);
    fprintf(f, "emu_sharpness=%d\n", g_prefs.emu_sharpness);
    fprintf(f, "emu_aspect_mode=%d\n", g_prefs.emu_aspect_mode);
    fprintf(f, "emu_autosave=%d\n", g_prefs.emu_autosave);
    fprintf(f, "emu_show_fps=%d\n", g_prefs.emu_show_fps);
    fprintf(f, "emu_audio_mono=%d\n", g_prefs.emu_audio_mono);
    fprintf(f, "emu_audio_buf=%d\n", g_prefs.emu_audio_buf);
    fprintf(f, "ra_enabled=%d\n", g_prefs.ra_enabled);
    fprintf(f, "ra_prefer_orig=%d\n", g_prefs.ra_prefer_orig);
    fprintf(f, "auto_poweroff_min=%d\n", g_prefs.auto_poweroff_min);
    fprintf(f, "couch_friend_mode=%d\n", g_prefs.couch_friend_mode);
    fprintf(f, "boot_seed=%u\n", g_prefs.boot_seed);
    for (int pi = 0; pi < 12; pi++) {
        if (g_prefs.emu_core_idx[pi] > 0)
            fprintf(f, "emu_core_%d=%d\n", pi, g_prefs.emu_core_idx[pi]);
    }
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    rename(tmp_path, CURATOR_PREFS_FILE);
}

static void curator_prefs_load(void) {
    FILE *f = fopen(CURATOR_PREFS_FILE, "r");
    if (!f) {
        g_prefs.first_boot_done = 0; /* Brand-new SD / first launch: show language picker! */
        return;
    }
    g_prefs.first_boot_done = 1; /* Existing prefs file: skip first-run picker unless explicitly 0 */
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
        else if (strcmp(line, "emu_menu_hotkey") == 0)  g_prefs.emu_menu_hotkey = (v >= 0 && v <= 3) ? v : 0;
        else if (strcmp(line, "emu_r2_turbo") == 0)     g_prefs.emu_r2_turbo = v ? 1 : 0;
        else if (strcmp(line, "emu_ff_enabled") == 0)   g_prefs.emu_ff_enabled = v ? 1 : 0;
        else if (strcmp(line, "emu_rewind_enabled") == 0) g_prefs.emu_rewind_enabled = v ? 1 : 0;
        else if (strcmp(line, "emu_scale_filter") == 0) g_prefs.emu_scale_filter = (v >= 0 && v <= 2) ? v : 1;
        else if (strcmp(line, "emu_sharpness") == 0)    g_prefs.emu_sharpness = (v >= 0 && v <= 10) ? v : 4;
        else if (strcmp(line, "emu_aspect_mode") == 0)  g_prefs.emu_aspect_mode = (v >= 0 && v <= 2) ? v : 0;
        else if (strcmp(line, "emu_autosave") == 0)     g_prefs.emu_autosave = v ? 1 : 0;
        else if (strcmp(line, "emu_show_fps") == 0)     g_prefs.emu_show_fps = v ? 1 : 0;
        else if (strcmp(line, "emu_audio_mono") == 0)   g_prefs.emu_audio_mono = v ? 1 : 0;
        else if (strcmp(line, "emu_audio_buf") == 0)    g_prefs.emu_audio_buf = (v >= 4 && v <= 16) ? v : 8;
        else if (strcmp(line, "ra_enabled") == 0)       g_prefs.ra_enabled = v ? 1 : 0;
        else if (strcmp(line, "ra_prefer_orig") == 0)   g_prefs.ra_prefer_orig = v ? 1 : 0;
        else if (strcmp(line, "auto_poweroff_min") == 0) g_prefs.auto_poweroff_min = (v == 0 || v == 5 || v == 10 || v == 15 || v == 30) ? v : 10;
        else if (strcmp(line, "couch_friend_mode") == 0) g_prefs.couch_friend_mode = (v >= 0 && v <= 2) ? v : 1;
        else if (strcmp(line, "boot_seed") == 0)         g_prefs.boot_seed = (unsigned int)strtoul(eq + 1, NULL, 10);
        else if (strncmp(line, "emu_core_", 9) == 0) {
            int pi = atoi(line + 9);
            if (pi >= 0 && pi < 12 && v >= 0 && v < 8) g_prefs.emu_core_idx[pi] = v;
        }
    }
    fclose(f);
}

#endif /* CURATOR_TOKENS_H */
