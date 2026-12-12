/*
 * curator_emu.h — Deep picoarch & Libretro Core Integration for Curator OS v5.5
 *
 * Bridges Curator OS settings & per-game overrides directly with:
 *   1. /mnt/sdcard/frogui/settings.txt (filter, autosave_autoload, auto_resume, language)
 *   2. /mnt/sdcard/picoarch/<sys>/picoarch.cfg & <RomStem>.cfg
 *      (scale_filter, sf3000_sharpness, scale_size, ff_enabled, rewind_enabled,
 *       show_fps, audio_mono) — preserving any existing core-specific options!
 *   3. /mnt/sdcard/picoarch/<sys>/<RomStem>.st9 (Auto-Save Slot 99) & .st0..st8 (manual slots)
 *   4. /mnt/sdcard/frogui/curator/game_overrides.tsv (per-game core, filter & aspect)
 *   5. /mnt/sdcard/cubegm/skin/skin.txt (clean Curator OS accent color for picoarch menu)
 */
#ifndef CURATOR_EMU_H
#define CURATOR_EMU_H

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "curator_tokens.h"
#include "curator_model.h"

#define EMU_MAX_CORES_PER_PLAT 5
#define EMU_MAX_GAME_OVERRIDES 256

typedef struct {
    const char *so_name;
    const char *label_pt;
    const char *label_en;
} EmuCoreChoice;

typedef struct {
    const char   *plat_id;
    int           count;
    EmuCoreChoice choices[EMU_MAX_CORES_PER_PLAT];
} EmuPlatCores;

static const EmuPlatCores g_emu_plat_cores[] = {
    { "snes", 4, {
        { "snes9x2005_plus_libretro.so", "Snes9x 2005+ (Rápido)",   "Snes9x 2005+ (Fast)" },
        { "snes9x2010_libretro.so",      "Snes9x 2010 (1.52)",      "Snes9x 2010 (1.52)" },
        { "snes9x-Z_libretro.so",        "Snes9x-Z (1.63 Preciso)", "Snes9x-Z (1.63 Accurate)" },
        { "snes9x2002_libretro.so",      "Snes9x 2002 (Turbo)",     "Snes9x 2002 (Turbo)" },
    }},
    { "sega", 2, {
        { "picodrive_libretro.so",       "PicoDrive (Rápido)",      "PicoDrive (Fast)" },
        { "genesis_plus_gx_libretro.so", "Genesis Plus GX (Preciso)","Genesis Plus GX (Accurate)" },
    }},
    { "gba", 2, {
        { "gpsp_libretro.so",            "gpSP (Rápido / Turbo 10x)","gpSP (Fast / 10x Turbo)" },
        { "mgba_libretro.so",            "mGBA (0.11 Preciso)",     "mGBA (0.11 Accurate)" },
    }},
    { "gb", 3, {
        { "gambatte_libretro.so",        "Gambatte (Padrão)",       "Gambatte (Default)" },
        { "gearboy_libretro.so",         "Gearboy",                 "Gearboy" },
        { "tgbdual_libretro.so",         "TGB Dual",                "TGB Dual" },
    }},
    { "SMS", 3, {
        { "picodrive_libretro.so",       "PicoDrive (Rápido)",      "PicoDrive (Fast)" },
        { "genesis_plus_gx_libretro.so", "Genesis Plus GX (FM)",    "Genesis Plus GX (FM)" },
        { "gearsystem_libretro.so",      "Gearsystem",              "Gearsystem" },
    }},
    { "gg", 3, {
        { "gearsystem_libretro.so",      "Gearsystem (Padrão)",     "Gearsystem (Default)" },
        { "genesis_plus_gx_libretro.so", "Genesis Plus GX",         "Genesis Plus GX" },
        { "picodrive_libretro.so",       "PicoDrive (Rápido)",      "PicoDrive (Fast)" },
    }},
    { "nes", 3, {
        { "fceumm_libretro.so",          "FCEUmm (Padrão)",         "FCEUmm (Default)" },
        { "nestopia_libretro.so",        "Nestopia (1.53 Preciso)", "Nestopia (1.53 Accurate)" },
        { "quicknes_libretro.so",        "QuickNES (Turbo)",        "QuickNES (Turbo)" },
    }},
    { "32x", 1, {
        { "picodrive_libretro.so",       "PicoDrive (32X)",         "PicoDrive (32X)" },
    }},
    { "ngpc", 1, {
        { "race_libretro.so",            "RACE (NGPC)",             "RACE (NGPC)" },
    }},
    { "ps1", 2, {
        { "pcsx_rearmed_libretro.so",    "PCSX ReARMed (Padrão)",   "PCSX ReARMed (Default)" },
        { "qpsx_libretro.so",            "QPSX / PCSX4All",         "QPSX / PCSX4All" },
    }},
    { "arcade", 5, {
        { "fbalpha2012_neogeo_libretro.so","FBA 2012 Neo Geo",      "FBA 2012 Neo Geo" },
        { "fbneo_libretro.so",             "FinalBurn Neo",         "FinalBurn Neo" },
        { "fbalpha2012_cps1_libretro.so",  "FBA 2012 CPS-1",        "FBA 2012 CPS-1" },
        { "fbalpha2012_cps2_libretro.so",  "FBA 2012 CPS-2",        "FBA 2012 CPS-2" },
        { "mame2000_libretro.so",          "MAME 2000",             "MAME 2000" },
    }},
};
#define EMU_PLAT_CORES_COUNT ((int)(sizeof(g_emu_plat_cores) / sizeof(g_emu_plat_cores[0])))

static const EmuPlatCores *emu_find_plat_cores(const char *plat_id) {
    if (!plat_id) return NULL;
    for (int i = 0; i < EMU_PLAT_CORES_COUNT; i++) {
        if (strcasecmp(g_emu_plat_cores[i].plat_id, plat_id) == 0)
            return &g_emu_plat_cores[i];
    }
    return NULL;
}

static int emu_core_file_exists(const char *so_name) {
    if (!so_name || !so_name[0]) return 0;
    char p[512];
    snprintf(p, sizeof(p), "%s/cubegm/cores/%s", SD_ROOT, so_name);
    return (access(p, R_OK) == 0);
}

/* ---- Per-Game Overrides (core_so, scale_filter, aspect_mode) ---- */
typedef struct {
    char id[64];
    char core_so[64];     /* "" = inherit platform default */
    int  scale_filter;    /* -1 = inherit global, 0=Nearest, 1=Bilinear, 2=Sharp */
    int  aspect_mode;     /* -1 = inherit global, 0=Native, 1=Integer, 2=Fill */
} EmuGameOverride;

static EmuGameOverride g_emu_ovr[EMU_MAX_GAME_OVERRIDES];
static int             g_emu_ovr_cnt = 0;

static EmuGameOverride *emu_get_override(const char *game_id, int create) {
    if (!game_id || !game_id[0]) return NULL;
    for (int i = 0; i < g_emu_ovr_cnt; i++) {
        if (strcmp(g_emu_ovr[i].id, game_id) == 0) return &g_emu_ovr[i];
    }
    if (!create || g_emu_ovr_cnt >= EMU_MAX_GAME_OVERRIDES) return NULL;
    EmuGameOverride *o = &g_emu_ovr[g_emu_ovr_cnt++];
    memset(o, 0, sizeof(*o));
    snprintf(o->id, sizeof(o->id), "%s", game_id);
    o->scale_filter = -1;
    o->aspect_mode  = -1;
    return o;
}

static void emu_load_overrides(void) {
    g_emu_ovr_cnt = 0;
    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/game_overrides.tsv", SD_ROOT);
    FILE *f = fopen(p, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || strncmp(line, "id\t", 3) == 0) continue;
        char id[64] = "", core[64] = "";
        int sf = -1, am = -1;
        /* Parse tab-separated fields (allow empty core field) */
        char *p1 = strchr(line, '\t');
        if (!p1) continue;
        *p1 = '\0';
        snprintf(id, sizeof(id), "%s", line);
        char *p2 = strchr(p1 + 1, '\t');
        if (!p2) continue;
        *p2 = '\0';
        snprintf(core, sizeof(core), "%s", p1 + 1);
        if (sscanf(p2 + 1, "%d\t%d", &sf, &am) < 1) continue;
        EmuGameOverride *o = emu_get_override(id, 1);
        if (o) {
            snprintf(o->core_so, sizeof(o->core_so), "%s", core);
            o->scale_filter = sf;
            o->aspect_mode  = am;
        }
    }
    fclose(f);
}

static void emu_save_overrides(void) {
    char dst[512], tmp[520];
    snprintf(dst, sizeof(dst), "%s/frogui/curator/game_overrides.tsv", SD_ROOT);
    snprintf(tmp, sizeof(tmp), "%s.tmp", dst);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "id\tcore_so\tscale_filter\taspect_mode\n");
    for (int i = 0; i < g_emu_ovr_cnt; i++) {
        EmuGameOverride *o = &g_emu_ovr[i];
        if (o->core_so[0] || o->scale_filter >= 0 || o->aspect_mode >= 0) {
            fprintf(f, "%s\t%s\t%d\t%d\n", o->id, o->core_so, o->scale_filter, o->aspect_mode);
        }
    }
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    rename(tmp, dst);
}

/* Resolve the effective libretro .so filename for a game (per-game > per-platform > default) */
static const char *emu_resolve_core_so(int gi) {
    const PlatformInfo *pi = db_platform_info_idx((uint8_t)gm_plat_idx(gi));
    if (!pi || !pi->core_so[0]) return "";
    EmuGameOverride *o = emu_get_override(gm_id(gi), 0);
    if (o && o->core_so[0] && emu_core_file_exists(o->core_so)) return o->core_so;
    const EmuPlatCores *pc = emu_find_plat_cores(pi->id);
    int pidx = gm_plat_idx(gi);
    if (pc && pidx >= 0 && pidx < MAX_PLATFORMS) {
        int ci = g_prefs.emu_core_idx[pidx];
        if (ci >= 0 && ci < pc->count && emu_core_file_exists(pc->choices[ci].so_name))
            return pc->choices[ci].so_name;
    }
    return pi->core_so;
}

static const char *emu_core_pretty_label(const char *plat_id, const char *so_name, int pt) {
    const EmuPlatCores *pc = emu_find_plat_cores(plat_id);
    if (pc && so_name && so_name[0]) {
        for (int i = 0; i < pc->count; i++) {
            if (strcmp(pc->choices[i].so_name, so_name) == 0)
                return pt ? pc->choices[i].label_pt : pc->choices[i].label_en;
        }
    }
    return (so_name && so_name[0]) ? so_name : (pt ? "Padrão" : "Default");
}

/* ---- Label Helpers ---- */
static const char *emu_hotkey_label(int mode, int pt) {
    switch (mode) {
        case 0: return pt ? "Segurar SELECT (0.7s)" : "Hold SELECT (0.7s)";
        case 1: return pt ? "2x SELECT (toque duplo)" : "Double-tap SELECT";
        case 2: return pt ? "SELECT + L2 (1 mão)" : "SELECT + L2 (1-hand)";
        default: return pt ? "Botão FN (Padrão)" : "FN Button (Default)";
    }
}

static const char *emu_filter_label(int sf, int pt) {
    switch (sf) {
        case 0: return pt ? "Pixel Nítido (Nearest)" : "Crisp Pixel (Nearest)";
        case 2: return pt ? "Sharp (Nítido Rápido)"  : "Sharp (Fast Crisp)";
        default: return pt ? "Bilinear HW (Suave)"   : "HW Bilinear (Smooth)";
    }
}

static const char *emu_aspect_label(int am, int pt) {
    switch (am) {
        case 1: return pt ? "Pixel Exato (Integer)" : "Pixel-Perfect (Integer)";
        case 2: return pt ? "Tela Cheia (Fill)"     : "Full Screen (Fill)";
        default: return pt ? "Original (Native)"    : "Original (Native)";
    }
}

/* ---- Save State Discovery (/mnt/sdcard/picoarch/<folder>/<RomStem>.st9 + .st0..st8 + .sav) ---- */
typedef struct {
    int    has_autosave;       /* .st9 (Slot 99 auto-save) exists */
    int    manual_count;       /* count of .st0..st8 */
    int    has_sram;           /* .sav exists */
    time_t latest_mtime;
    char   sys_folder[64];
    char   rom_stem[192];
    char   autosave_path[512];
} EmuSaveInfo;

/* Extract <sys_folder> and <rom_stem> from rom_mnt = "/mnt/sdcard/roms/<folder>/<name>.<ext>" */
static int emu_parse_rom_stem(const char *rom_mnt, char *out_folder, size_t fsz, char *out_stem, size_t ssz) {
    out_folder[0] = '\0';
    out_stem[0] = '\0';
    if (!rom_mnt || !rom_mnt[0]) return 0;
    const char *slash = strrchr(rom_mnt, '/');
    if (!slash || slash == rom_mnt) return 0;
    const char *fname = slash + 1;
    const char *prev = slash - 1;
    while (prev > rom_mnt && *prev != '/') prev--;
    const char *fstart = (*prev == '/') ? (prev + 1) : prev;
    size_t flen = (size_t)(slash - fstart);
    if (flen == 0 || flen >= fsz) return 0;
    memcpy(out_folder, fstart, flen);
    out_folder[flen] = '\0';

    const char *dot = strrchr(fname, '.');
    size_t slen = dot ? (size_t)(dot - fname) : strlen(fname);
    if (slen == 0) return 0;
    if (slen >= ssz) slen = ssz - 1;
    memcpy(out_stem, fname, slen);
    out_stem[slen] = '\0';
    return 1;
}

static void emu_scan_savestates(const char *rom_mnt, EmuSaveInfo *info) {
    memset(info, 0, sizeof(*info));
    if (!emu_parse_rom_stem(rom_mnt, info->sys_folder, sizeof(info->sys_folder),
                            info->rom_stem, sizeof(info->rom_stem)))
        return;

    struct stat st;
    snprintf(info->autosave_path, sizeof(info->autosave_path),
             "%s/picoarch/%s/%s.st9", SD_ROOT, info->sys_folder, info->rom_stem);
    if (stat(info->autosave_path, &st) == 0 && st.st_size > 0) {
        info->has_autosave = 1;
        if (st.st_mtime > info->latest_mtime) info->latest_mtime = st.st_mtime;
    }

    char p[512];
    for (int slot = 0; slot <= 8; slot++) {
        snprintf(p, sizeof(p), "%s/picoarch/%s/%s.st%d", SD_ROOT, info->sys_folder, info->rom_stem, slot);
        if (stat(p, &st) == 0 && st.st_size > 0) {
            info->manual_count++;
            if (st.st_mtime > info->latest_mtime) info->latest_mtime = st.st_mtime;
        }
    }

    snprintf(p, sizeof(p), "%s/picoarch/%s/%s.sav", SD_ROOT, info->sys_folder, info->rom_stem);
    if (stat(p, &st) == 0 && st.st_size > 0) {
        info->has_sram = 1;
        if (st.st_mtime > info->latest_mtime) info->latest_mtime = st.st_mtime;
    }
}

/* Safely archive Auto-Save (.st9 -> .st9.bak) when user picks "Start Fresh" (never destroys data!) */
static int emu_archive_autosave(const char *rom_mnt) {
    EmuSaveInfo si;
    emu_scan_savestates(rom_mnt, &si);
    if (!si.has_autosave) return 0;
    char bak[520];
    snprintf(bak, sizeof(bak), "%s.bak", si.autosave_path);
    return (rename(si.autosave_path, bak) == 0);
}

/* ---- Config Sync Helpers (Key=Value Preserving Atomic Writers!) ---- */

/* Update key=value entries in /mnt/sdcard/frogui/settings.txt without losing any other lines */
static void emu_sync_frogui_settings(int eff_filter) {
    char path[512], tmp[520];
    snprintf(path, sizeof(path), "%s/frogui/settings.txt", SD_ROOT);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);

    const char *flt_str  = (eff_filter == 0) ? "nearest" : "bilinear";
    const char *auto_str = g_prefs.emu_autosave ? "on" : "off";
    const char *res_str  = g_prefs.auto_relaunch ? "on" : "off";
    const char *lang_str = (g_prefs.language == LANG_PT) ? "pt_BR" : "en_US";

    int seen_flt = 0, seen_aa = 0, seen_uaa = 0, seen_ar = 0, seen_lang = 0;

    FILE *out = fopen(tmp, "w");
    if (!out) return;

    FILE *in = fopen(path, "r");
    if (in) {
        char line[512];
        while (fgets(line, sizeof(line), in)) {
            if (strncmp(line, "filter=", 7) == 0) {
                fprintf(out, "filter=%s\n", flt_str); seen_flt = 1;
            } else if (strncmp(line, "autosave_autoload=", 18) == 0) {
                fprintf(out, "autosave_autoload=%s\n", auto_str); seen_aa = 1;
            } else if (strncmp(line, "user_autosave_autoload=", 23) == 0) {
                fprintf(out, "user_autosave_autoload=%s\n", auto_str); seen_uaa = 1;
            } else if (strncmp(line, "auto_resume=", 12) == 0) {
                fprintf(out, "auto_resume=%s\n", res_str); seen_ar = 1;
            } else if (strncmp(line, "language=", 9) == 0) {
                fprintf(out, "language=%s\n", lang_str); seen_lang = 1;
            } else {
                fputs(line, out);
            }
        }
        fclose(in);
    }

    if (!seen_flt)  fprintf(out, "filter=%s\n", flt_str);
    if (!seen_aa)   fprintf(out, "autosave_autoload=%s\n", auto_str);
    if (!seen_uaa)  fprintf(out, "user_autosave_autoload=%s\n", auto_str);
    if (!seen_ar)   fprintf(out, "auto_resume=%s\n", res_str);
    if (!seen_lang) fprintf(out, "language=%s\n", lang_str);

    fflush(out);
    fsync(fileno(out));
    fclose(out);
    rename(tmp, path);
}

/* Update key = val entries in a picoarch .cfg file while preserving core-specific options */
static void emu_write_picoarch_cfg(const char *cfg_path, int scale_filter, int aspect_mode,
                                   int sharpness, int ff_en, int rw_en, int show_fps, int mono, int audio_buf) {
    char tmp[520];
    snprintf(tmp, sizeof(tmp), "%s.tmp", cfg_path);

    const char *sf_str = (scale_filter == 0) ? "Nearest" : (scale_filter == 2) ? "Sharp" : "Bilinear";
    const char *ss_str = (aspect_mode == 1)  ? "Integer" : (aspect_mode == 2)  ? "Fill"  : "Native";

    /* Preserve non-managed lines (core options, cheats, custom binds) */
    static const char *managed[] = {
        "scale_filter", "scale_size", "sf3000_sharpness", "ff_enabled",
        "rewind_enabled", "show_fps", "audio_mono", "audio_buffer_size", NULL
    };

    FILE *out = fopen(tmp, "w");
    if (!out) return;

    FILE *in = fopen(cfg_path, "r");
    if (in) {
        char line[512];
        while (fgets(line, sizeof(line), in)) {
            int skip = 0;
            const char *s = line;
            while (*s == ' ' || *s == '\t') s++;
            for (int i = 0; managed[i]; i++) {
                size_t klen = strlen(managed[i]);
                if (strncmp(s, managed[i], klen) == 0 && (s[klen] == ' ' || s[klen] == '=' || s[klen] == '\t')) {
                    skip = 1;
                    break;
                }
            }
            if (!skip) fputs(line, out);
        }
        fclose(in);
    }

    if (audio_buf < 4 || audio_buf > 16) audio_buf = 8;
    fprintf(out, "scale_filter = %s\n", sf_str);
    fprintf(out, "scale_size = %s\n", ss_str);
    fprintf(out, "sf3000_sharpness = %d\n", sharpness);
    fprintf(out, "ff_enabled = %d\n", ff_en ? 1 : 0);
    fprintf(out, "rewind_enabled = %d\n", rw_en ? 1 : 0);
    fprintf(out, "show_fps = %d\n", show_fps ? 1 : 0);
    fprintf(out, "audio_mono = %d\n", mono ? 1 : 0);
    fprintf(out, "audio_buffer_size = %d\n", audio_buf);

    fflush(out);
    fsync(fileno(out));
    fclose(out);
    rename(tmp, cfg_path);
}

/* Keep picoarch in-game menu skin clean & matching Curator OS accent (fixes parse error too!) */
static void emu_sync_picoarch_skin(void) {
    char dir[512], path[512], tmp[520];
    snprintf(dir, sizeof(dir), "%s/cubegm/skin", SD_ROOT);
    mkdir(dir, 0777);
    snprintf(path, sizeof(path), "%s/skin.txt", dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    const char *sel_hex = "0x0B6B62"; /* Curator Teal */
    switch (g_prefs.accent_theme) {
        case ACCENT_PURPLE: sel_hex = "0x6B41C6"; break;
        case ACCENT_SFC:    sel_hex = "0x1A4B9C"; break;
        case ACCENT_MEGA:   sel_hex = "0x9A2135"; break;
        case ACCENT_DMG:    sel_hex = "0x2D5E2E"; break;
        default:            sel_hex = "0x0B6B62"; break;
    }
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "text_color=0xFFFFFF\n");
    fprintf(f, "selection_color=0xFFFFFF\n");
    fprintf(f, "sel_text_color=%s\n", sel_hex);
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    rename(tmp, path);
}

/* Called right before launching a game in picoarch so every setting is guaranteed active! */
static void emu_sync_before_launch(int gi, const char *rom_mnt) {
    int eff_filter = g_prefs.emu_scale_filter;
    int eff_aspect = g_prefs.emu_aspect_mode;
    int eff_sharp  = g_prefs.emu_sharpness;

    EmuGameOverride *o = emu_get_override(gm_id(gi), 0);
    if (o) {
        if (o->scale_filter >= 0) eff_filter = o->scale_filter;
        if (o->aspect_mode  >= 0) eff_aspect = o->aspect_mode;
    }

    emu_sync_frogui_settings(eff_filter);
    emu_sync_picoarch_skin();

    char folder[64], stem[192];
    if (!emu_parse_rom_stem(rom_mnt, folder, sizeof(folder), stem, sizeof(stem))) return;

    char pdir[512], cfg[512];
    snprintf(pdir, sizeof(pdir), "%s/picoarch", SD_ROOT);
    mkdir(pdir, 0777);
    snprintf(pdir, sizeof(pdir), "%s/picoarch/%s", SD_ROOT, folder);
    mkdir(pdir, 0777);

    /* Always write the per-system picoarch.cfg so defaults are consistent */
    snprintf(cfg, sizeof(cfg), "%s/picoarch.cfg", pdir);
    emu_write_picoarch_cfg(cfg, eff_filter, eff_aspect, eff_sharp,
                           g_prefs.emu_ff_enabled, g_prefs.emu_rewind_enabled,
                           g_prefs.emu_show_fps, g_prefs.emu_audio_mono, g_prefs.emu_audio_buf);

    /* If a per-game .cfg already exists OR this game has custom overrides, sync it too! */
    snprintf(cfg, sizeof(cfg), "%s/%s.cfg", pdir, stem);
    if (access(cfg, F_OK) == 0 || (o && (o->scale_filter >= 0 || o->aspect_mode >= 0))) {
        emu_write_picoarch_cfg(cfg, eff_filter, eff_aspect, eff_sharp,
                               g_prefs.emu_ff_enabled, g_prefs.emu_rewind_enabled,
                               g_prefs.emu_show_fps, g_prefs.emu_audio_mono, g_prefs.emu_audio_buf);
    }
}

#endif /* CURATOR_EMU_H */
