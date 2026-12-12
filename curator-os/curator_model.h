/*
 * curator_model.h — Unified Compact Index Accessors, Non-Blocking Art Blitter,
 * User State Persistence (with Legacy ID Migration) & Memory Instrumentation (Curator OS v5.0)
 *
 * Replaces the old 33.8 MiB resident `CuratorGame g_games[7200]` array with a 0.75 MiB
 * on-demand CDB3 index + 0.50 MiB byte-budgeted dossier LRU + 1.50 MiB non-blocking .r565 art LRU!
 */
#ifndef CURATOR_MODEL_H
#define CURATOR_MODEL_H

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "curator_tokens.h"
#include "curator_cdb3.h"
#include "curator_res.h"

#define MAX_PLATFORMS 12

typedef struct {
    const char *id;
    const char *name_en;
    const char *name_pt;
    const char *maker;
    int         year;
    const char *core_so;
    const char *summary_en;
    const char *summary_pt;
    const char *museum_id;
} PlatformInfo;

static const PlatformInfo g_platforms[MAX_PLATFORMS] = {
    { "snes", "Super Nintendo", "Super Nintendo", "Nintendo", 1990, "snes9x2005_plus_libretro.so",
      "16-bit summit of hand-crafted pixel art, Mode 7, and Sony SPC700 audio.",
      "O auge 16-bit da pixel art feita à mão, do Mode 7 e do áudio SPC700 da Sony.", "ex_spc700_audio" },
    { "sega", "Mega Drive / Genesis", "Mega Drive", "Sega", 1988, "picodrive_libretro.so",
      "Arcade attitude at home, Motorola 68000 speed, and Tec Toy's Brazilian legacy.",
      "Atitude arcade em casa, velocidade do 68000 e o legado da Tec Toy no Brasil.", "ex_16bit_wars" },
    { "gba",  "Game Boy Advance", "Game Boy Advance", "Nintendo", 2001, "gpsp_libretro.so",
      "A true 32-bit portable powerhouse with timeless RPGs and action adventures.",
      "Um portátil de 32 bits com RPGs e aventuras de ação inesquecíveis.", "ex_portable_adventures" },
    { "gb",   "Game Boy & Color", "Game Boy e Color", "Nintendo", 1989, "gambatte_libretro.so",
      "Clever portable classics proving great design outlasts raw specs.",
      "Clássicos portáteis provando que grande design supera especificações brutas.", "ex_portable_adventures" },
    { "SMS",  "Master System", "Master System", "Sega / Tec Toy", 1985, "picodrive_libretro.so",
      "Sega's 8-bit legend that thrived across Brazil for more than a decade.",
      "A lenda de 8 bits da Sega que viveu por mais de uma década no Brasil.", "ex_tectoy_master" },
    { "gg",   "Game Gear", "Game Gear", "Sega", 1990, "gearsystem_libretro.so",
      "Sega's backlit color handheld bringing bright Master System arcade energy.",
      "O portátil colorido e iluminado da Sega com energia de fliperama.", "ex_portable_adventures" },
    { "nes",  "Nintendo (NES)", "Nintendinho (NES)", "Nintendo", 1983, "fceumm_libretro.so",
      "The 8-bit legend that revived home gaming with Mario, Zelda, Metroid, and Castlevania.",
      "A lenda de 8 bits que revolucionou os videogames com Mario, Zelda, Metroid e Castlevania.", "ex_nes_rebirth" },
    { "32x",  "Sega 32X", "Sega 32X", "Sega", 1994, "picodrive_libretro.so",
      "Sega's 32-bit Genesis expansion delivering bold arcade conversions and vibrant sprites.",
      "A expansão de 32 bits do Mega Drive com conversões arcade ousadas e cores vibrantes.", "ex_16bit_wars" },
    { "ngpc", "Neo Geo Pocket Color", "Neo Geo Pocket Color", "SNK", 1999, "race_libretro.so",
      "SNK's beloved pocket fighter with its iconic clicky micro-switch thumbstick.",
      "O cultuado portátil da SNK com sua alavanca micro-switch e clássicos de luta.", "ex_fighting_evolution" },
    { "ps1",  "PlayStation", "PlayStation (PS1)", "Sony", 1994, "pcsx_rearmed_libretro.so",
      "Sony's 32-bit CD-ROM revolution that defined cinematic RPGs and early 3D classics.",
      "A revolução 32-bit em CD da Sony que definiu RPGs cinematográficos e clássicos 3D.", "ex_2d_to_3d" },
    { "arcade","Arcade (CPS / Neo Geo)", "Fliperama (CPS / Neo Geo)", "Capcom / SNK", 1990, "fbalpha2012_neogeo_libretro.so",
      "Pure coin-op arcade action: Capcom CPS1/CPS2 fighters, beat-'em-ups, and SNK Neo Geo.",
      "Ação pura de fliperama: clássicos de luta e beat 'em up da Capcom e SNK Neo Geo.", "ex_fighting_evolution" },
    { "ports","Native Ports", "Portes Nativos", "Open Source", 2024, "",
      "Native MIPS32 engines and homebrew apps compiled directly for this handheld.",
      "Motores nativos MIPS32 e apps feitos sob medida para este portátil.", "" },
};

enum {
    USTATUS_NONE     = 0,
    USTATUS_WANT     = 1,
    USTATUS_PLAYING  = 2,
    USTATUS_FINISHED = 3
};

static int g_storage_ok = 1;

static inline int gm_count(void) { return g_cdb3.loaded ? (int)g_cdb3.game_count : 0; }

static inline const PlatformInfo *db_platform_info_idx(uint8_t pidx) {
    return (pidx < MAX_PLATFORMS) ? &g_platforms[pidx] : &g_platforms[0];
}
static inline const PlatformInfo *db_platform_info(const char *plat) {
    if (!plat) return &g_platforms[0];
    for (int i = 0; i < MAX_PLATFORMS; i++)
        if (strcasecmp(g_platforms[i].id, plat) == 0) return &g_platforms[i];
    return &g_platforms[0];
}
static inline const char *db_platform_name(const char *plat) {
    const PlatformInfo *pi = db_platform_info(plat);
    return (g_prefs.language == LANG_PT) ? pi->name_pt : pi->name_en;
}
static inline const char *gm_plat_id(int gi) {
    if (gi < 0 || gi >= gm_count()) return "snes";
    return db_platform_info_idx(g_cdb3.games[gi].plat_idx)->id;
}
static inline const char *gm_plat_name(int gi) {
    if (gi < 0 || gi >= gm_count()) return "";
    const PlatformInfo *pi = db_platform_info_idx(g_cdb3.games[gi].plat_idx);
    return (g_prefs.language == LANG_PT) ? pi->name_pt : pi->name_en;
}

/* O(1) Resident Index Field Accessors (ZERO disk I/O!) */
static inline const char *gm_id(int gi)    { return (gi >= 0 && gi < gm_count()) ? c3_str(g_cdb3.games[gi].id_str) : ""; }
static inline const char *gm_title(int gi) { return (gi >= 0 && gi < gm_count()) ? c3_str(g_cdb3.games[gi].title_str) : ""; }
static inline const char *gm_sort(int gi)  { return (gi >= 0 && gi < gm_count()) ? c3_str(g_cdb3.games[gi].sort_str) : ""; }
static inline int gm_year(int gi)          { return (gi >= 0 && gi < gm_count()) ? (int)g_cdb3.games[gi].year : 0; }
static inline int gm_plat_idx(int gi)      { return (gi >= 0 && gi < gm_count()) ? (int)g_cdb3.games[gi].plat_idx : 0; }
static inline uint8_t gm_flags(int gi)     { return (gi >= 0 && gi < gm_count()) ? g_cdb3.games[gi].flags : 0; }
static inline int gm_avail(int gi)         { return (gm_flags(gi) & C3F_AVAIL) != 0; }
static inline int gm_has_ptbr(int gi)      { return (gm_flags(gi) & C3F_HAS_PTBR) != 0; }
static inline int gm_has_cover(int gi)     { return (gm_flags(gi) & C3F_HAS_COVER) != 0; }
static inline int gm_is_2p(int gi)         { return (gm_flags(gi) & C3F_COUCH_2P) != 0; }
static inline int gm_is_gem(int gi)        { return (gm_flags(gi) & C3F_GEM_PICK) != 0; }
static inline int gm_is_classic(int gi)    { return (gm_flags(gi) & C3F_CLASSIC) != 0; }
static inline int gm_is_masterpiece(int gi){ return (gm_flags(gi) & C3F_MASTERPIECE) != 0; }
static inline int gm_gal_count(int gi)     { return (gi >= 0 && gi < gm_count()) ? (int)g_cdb3.games[gi].gal_count : 0; }
static inline int gm_gal_state(int gi)     { return (gi >= 0 && gi < gm_count()) ? (int)g_cdb3.games[gi].gal_state : 0; }
static inline int gm_enrich_tier(int gi)   { return (gi >= 0 && gi < gm_count()) ? (int)g_cdb3.games[gi].enrich_tier : 0; }
static inline const char *gm_series(int gi){ return (gi >= 0 && gi < gm_count()) ? c3_series_name(g_cdb3.games[gi].series_id) : ""; }
static inline const char *gm_genre(int gi) { return (gi >= 0 && gi < gm_count()) ? c3_genre_name(g_cdb3.games[gi].genre_id) : ""; }
static inline const char *gm_dev(int gi)   { return (gi >= 0 && gi < gm_count()) ? c3_dev_name(g_cdb3.games[gi].dev_id) : ""; }

/* User State Flags packed cleanly in user_flags byte */
static inline int gm_fav(int gi)           { return (gi >= 0 && gi < gm_count()) ? ((g_cdb3.games[gi].user_flags & 1u) != 0) : 0; }
static inline int gm_status(int gi)        { return (gi >= 0 && gi < gm_count()) ? (int)((g_cdb3.games[gi].user_flags >> 1) & 3u) : 0; }
static inline int gm_prefer_orig(int gi)   { return (gi >= 0 && gi < gm_count()) ? ((g_cdb3.games[gi].user_flags & 8u) != 0) : 0; }
static inline int gm_has_savestate(int gi) { return (gi >= 0 && gi < gm_count()) ? ((g_cdb3.games[gi].user_flags & 16u) != 0) : 0; }
static inline int gm_hidden(int gi)        { return (gi >= 0 && gi < gm_count()) ? ((g_cdb3.games[gi].user_flags & 32u) != 0) : 0; }
static inline int gm_in_shelf(int gi)      { return (gi >= 0 && gi < gm_count()) ? ((g_cdb3.games[gi].user_flags & 64u) != 0) : 0; }
static inline uint32_t gm_recent_rank(int gi) { return (gi >= 0 && gi < gm_count()) ? g_cdb3.games[gi].recent_rank : 0; }
static inline uint32_t gm_playtime(int gi)    { return (gi >= 0 && gi < gm_count()) ? g_cdb3.games[gi].playtime_sec : 0; }

static inline void gm_set_fav(int gi, int v) {
    if (gi < 0 || gi >= gm_count()) return;
    if (v) g_cdb3.games[gi].user_flags |= 1u;
    else   g_cdb3.games[gi].user_flags &= (uint8_t)~1u;
}
static inline void gm_set_status(int gi, int st) {
    if (gi < 0 || gi >= gm_count()) return;
    g_cdb3.games[gi].user_flags = (uint8_t)((g_cdb3.games[gi].user_flags & ~(3u << 1)) | (((uint8_t)(st & 3)) << 1));
}
static inline void gm_set_prefer_orig(int gi, int v) {
    if (gi < 0 || gi >= gm_count()) return;
    if (v) g_cdb3.games[gi].user_flags |= 8u;
    else   g_cdb3.games[gi].user_flags &= (uint8_t)~8u;
}
static inline void gm_set_savestate(int gi, int v) {
    if (gi < 0 || gi >= gm_count()) return;
    if (v) g_cdb3.games[gi].user_flags |= 16u;
    else   g_cdb3.games[gi].user_flags &= (uint8_t)~16u;
}
static inline void gm_set_hidden(int gi, int v) {
    if (gi < 0 || gi >= gm_count()) return;
    if (v) g_cdb3.games[gi].user_flags |= 32u;
    else   g_cdb3.games[gi].user_flags &= (uint8_t)~32u;
}
static inline void gm_set_in_shelf(int gi, int v) {
    if (gi < 0 || gi >= gm_count()) return;
    if (v) g_cdb3.games[gi].user_flags |= 64u;
    else   g_cdb3.games[gi].user_flags &= (uint8_t)~64u;
}

/* Deterministic Pre-Baked .r565 Paths (O(1), ZERO dossier read required for list/grid browsing!) */
static void gm_safe_id(int gi, char *out, size_t sz) {
    const char *id = gm_id(gi);
    size_t j = 0;
    for (size_t i = 0; id[i] && j + 1 < sz && j < 64; i++) {
        unsigned char c = (unsigned char)id[i];
        out[j++] = (isalnum(c) || c == '_' || c == '.' || c == '-') ? (char)c : '_';
    }
    out[j] = '\0';
}

static void gm_art_path(int gi, uint8_t variant, char *out, size_t sz) {
    out[0] = '\0';
    if (gi < 0 || gi >= gm_count()) return;
    if (variant != RES_VAR_HERO && !gm_has_cover(gi)) return;
    char sid[68];
    gm_safe_id(gi, sid, sizeof(sid));
    if (!sid[0]) return;
    const char *sub = (variant == RES_VAR_THUMB) ? "thumb"
                    : (variant == RES_VAR_HERO)  ? "hero"
                    : "card";
    snprintf(out, sz, "/mnt/sdcard/frogui/curator/r565/%s/%s.r565", sub, sid);
}

/* Active ROM path & edition label (from lazy dossier) */
static const char *gm_active_rom_path(int gi, const Cdb3Dossier *d) {
    if (!d || !gm_avail(gi)) return "";
    const char *pt = c3_dstr(d, d->ptbr_path_off);
    const char *og = c3_dstr(d, d->orig_path_off);
    if (gm_has_ptbr(gi) && !gm_prefer_orig(gi) && pt[0]) return pt;
    return og[0] ? og : pt;
}
static const char *gm_active_edition(int gi, const Cdb3Dossier *d) {
    if (d) {
        const char *pt = c3_dstr(d, d->ed_ptbr_off);
        const char *og = c3_dstr(d, d->ed_orig_off);
        if (gm_has_ptbr(gi) && !gm_prefer_orig(gi) && pt[0]) return pt;
        if (og[0]) return og;
    }
    return (gm_has_ptbr(gi) && !gm_prefer_orig(gi)) ? "Português (Brasil)" : "Original";
}

/* Accent-folding ASCII helper for forgiving search */
static void fold_str_ascii(const char *src, char *dst, size_t dst_sz) {
    size_t o = 0;
    const unsigned char *s = (const unsigned char *)src;
    while (*s && o + 1 < dst_sz) {
        unsigned char c = *s;
        if (c < 0x80) {
            dst[o++] = (char)tolower(c);
            s++;
        } else if (c == 0xC3 && s[1]) {
            unsigned char n = s[1];
            char r = ' ';
            if      ((n >= 0x80 && n <= 0x85) || (n >= 0xA0 && n <= 0xA5)) r = 'a';
            else if (n == 0x87 || n == 0xA7)                                r = 'c';
            else if ((n >= 0x88 && n <= 0x8B) || (n >= 0xA8 && n <= 0xAB)) r = 'e';
            else if ((n >= 0x8C && n <= 0x8F) || (n >= 0xAC && n <= 0xAF)) r = 'i';
            else if (n == 0x91 || n == 0xB1)                                r = 'n';
            else if ((n >= 0x92 && n <= 0x96) || (n >= 0xB2 && n <= 0xB6)) r = 'o';
            else if ((n >= 0x99 && n <= 0x9C) || (n >= 0xB9 && n <= 0xBC)) r = 'u';
            dst[o++] = r;
            s += 2;
        } else {
            s++;
        }
    }
    dst[o] = '\0';
}

/* Smart Relevance Scorer across full 6,120+ resident CDB3 index (~1.5 ms in RAM, ZERO disk I/O!).
 * Ranks: exact/word-boundary title + associated series/franchise + recently played / playtime / favorites
 *        + Masterpiece/Classic prestige + PT-BR + developer/genre + common retro aliases (dk, smw, ff, sf2...). */
static const char *search_expand_alias(const char *q) {
    if (!q || !*q) return NULL;
    if (strcmp(q, "dk") == 0 || strcmp(q, "dkc") == 0) return "donkey kong";
    if (strcmp(q, "smw") == 0) return "super mario world";
    if (strcmp(q, "smb") == 0 || strcmp(q, "smb3") == 0) return "super mario bros";
    if (strcmp(q, "smrpg") == 0) return "super mario rpg";
    if (strcmp(q, "alttp") == 0 || strcmp(q, "lttp") == 0) return "link to the past";
    if (strcmp(q, "ff") == 0) return "final fantasy";
    if (strcmp(q, "sf") == 0 || strcmp(q, "sf2") == 0) return "street fighter";
    if (strcmp(q, "mk") == 0) return "mortal kombat";
    if (strcmp(q, "mmx") == 0) return "mega man x";
    if (strcmp(q, "mm") == 0) return "mega man";
    if (strcmp(q, "iss") == 0) return "international superstar soccer";
    if (strcmp(q, "sotn") == 0) return "symphony of the night";
    if (strcmp(q, "poke") == 0) return "pokemon";
    if (strcmp(q, "kof") == 0) return "king of fighters";
    if (strcmp(q, "ct") == 0) return "chrono trigger";
    return NULL;
}

static int str_has_word_match(const char *hay, const char *needle) {
    const char *p = strstr(hay, needle);
    if (!p) return 0;
    size_t nlen = strlen(needle);
    int left_ok  = (p == hay || !isalnum((unsigned char)p[-1]));
    int right_ok = (!p[nlen] || !isalnum((unsigned char)p[nlen]));
    return (left_ok && right_ok) ? 2 : (left_ok ? 1 : 0);
}

static int gm_search_score_single(int gi, const char *q) {
    if (!q || !*q) return 1;
    int score = 0;
    char buf[160];

    /* 1. Title & Sort-Title match (highest precision) */
    fold_str_ascii(gm_title(gi), buf, sizeof(buf));
    if (strcmp(buf, q) == 0) {
        score += 700;
    } else if (strncmp(buf, q, strlen(q)) == 0) {
        score += 520;
    } else {
        int wm = str_has_word_match(buf, q);
        if (wm == 2)      score += 420; /* whole word in title ("super mario world" for "mario") */
        else if (wm == 1) score += 320; /* word prefix in title */
        else if (strstr(buf, q) || strstr(gm_sort(gi), q)) score += 160;
    }

    /* 2. Associated Series / Franchise match (groups Mario / Yoshi / Luigi / Zelda / Sonic together!) */
    const char *ser = gm_series(gi);
    if (ser[0]) {
        fold_str_ascii(ser, buf, sizeof(buf));
        int swm = str_has_word_match(buf, q);
        if (swm == 2)      score += 360;
        else if (swm == 1) score += 260;
        else if (strstr(buf, q)) score += 180;
    }

    /* 3. Developer & Genre match (lets you search "capcom", "nintendo", "rpg", "corrida") */
    const char *dev = gm_dev(gi);
    if (dev[0]) {
        fold_str_ascii(dev, buf, sizeof(buf));
        if (strstr(buf, q)) score += 150;
    }
    const char *gen = gm_genre(gi);
    if (gen[0]) {
        fold_str_ascii(gen, buf, sizeof(buf));
        if (strstr(buf, q)) score += 110;
    }

    if (score == 0) return 0;

    /* 4. Personal relevance boost: Recently Played, Playtime, Favorites & Availability */
    uint32_t rr = gm_recent_rank(gi);
    if (rr > 0) {
        int rboost = 280 - (int)(rr * 10);
        if (rboost < 80) rboost = 80;
        score += rboost;
    }
    if (gm_playtime(gi) >= 60) score += 110;
    if (gm_fav(gi))            score += 120;
    if (gm_has_savestate(gi))  score += 60;

    /* 5. Editorial quality & Playability boost */
    if (gm_avail(gi))          score += 90;
    if (gm_is_masterpiece(gi)) score += 180;
    else if (gm_is_classic(gi))score += 110;
    else if (gm_is_gem(gi))    score += 70;
    if (gm_has_ptbr(gi))       score += 45;
    if (gm_has_cover(gi))      score += 25;

    return score;
}

static int gm_search_score(int gi, const char *folded_q) {
    if (!folded_q || !*folded_q) return 1;
    const char *alias = search_expand_alias(folded_q);
    int s = gm_search_score_single(gi, folded_q);
    if (alias) {
        int sa = gm_search_score_single(gi, alias);
        if (sa > s) s = sa;
    }
    if (s > 0) return s;

    /* Multi-word fallback: all space-separated tokens must match somewhere */
    if (strchr(folded_q, ' ')) {
        char tmp[64];
        snprintf(tmp, sizeof(tmp), "%s", folded_q);
        int sum = 0, toks = 0;
        char *p = tmp;
        while (p && *p) {
            while (*p == ' ') p++;
            if (!*p) break;
            char *sp = strchr(p, ' ');
            if (sp) *sp = '\0';
            int ts = gm_search_score_single(gi, p);
            if (ts <= 0) return 0;
            sum += ts;
            toks++;
            p = sp ? (sp + 1) : NULL;
        }
        return (toks > 0) ? (sum / toks) : 0;
    }
    return 0;
}

static int gm_matches_query(int gi, const char *folded_q) {
    return gm_search_score(gi, folded_q) > 0;
}

/* ---- User Status Persistence (Atomic Write + Legacy ID Migration!) ---- */
static void db_save_user_status(void) {
    char tmp[512], dst[512];
    snprintf(dst, sizeof(dst), "%s/frogui/curator/user_status.tsv", SD_ROOT);
    snprintf(tmp, sizeof(tmp), "%s.tmp", dst);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "id\tfavorite\tstatus\tprefer_orig\trecent_rank\tplaytime_sec\n");
    int n = gm_count();
    for (int i = 0; i < n; i++) {
        if (gm_fav(i) || gm_status(i) != USTATUS_NONE || gm_prefer_orig(i) ||
            gm_recent_rank(i) > 0 || gm_playtime(i) > 0) {
            fprintf(f, "%s\t%d\t%d\t%d\t%u\t%u\n",
                    gm_id(i), gm_fav(i), gm_status(i), gm_prefer_orig(i),
                    gm_recent_rank(i), gm_playtime(i));
        }
    }
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    rename(tmp, dst);
}

static void db_load_user_status(void) {
    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/user_status.tsv", SD_ROOT);
    FILE *f = fopen(p, "r");
    if (f) {
        char line[512];
        if (fgets(line, sizeof(line), f)) {
            while (fgets(line, sizeof(line), f)) {
                char id[64] = "";
                int fav = 0, st = 0, po = 0;
                unsigned rr = 0, pt = 0;
                if (sscanf(line, "%63[^\t]\t%d\t%d\t%d\t%u\t%u", id, &fav, &st, &po, &rr, &pt) >= 2) {
                    int idx = cdb3_find_id(id); /* automatically resolves legacy migrated IDs! */
                    if (idx >= 0) {
                        gm_set_fav(idx, fav);
                        gm_set_status(idx, st);
                        gm_set_prefer_orig(idx, po);
                        g_cdb3.games[idx].recent_rank = rr;
                        g_cdb3.games[idx].playtime_sec = pt;
                    }
                }
            }
        }
        fclose(f);
    }

    /* Also seed from TreeFrogUI /mnt/sdcard/frogui/recent.txt if present */
    char rp[512];
    snprintf(rp, sizeof(rp), "%s/frogui/recent.txt", SD_ROOT);
    FILE *rf = fopen(rp, "r");
    if (rf) {
        char line[512];
        uint32_t rank = 1;
        while (fgets(line, sizeof(line), rf) && rank <= 16) {
            size_t l = strlen(line);
            while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
            if (!l) continue;
            const char *slash = strrchr(line, '/');
            const char *fn = slash ? slash + 1 : line;
            char clean[128];
            strncpy(clean, fn, sizeof(clean) - 1); clean[sizeof(clean) - 1] = '\0';
            char *dot = strrchr(clean, '.'); if (dot) *dot = '\0';
            char *par = strchr(clean, '('); if (par) *par = '\0';
            char folded[128]; fold_str_ascii(clean, folded, sizeof(folded));
            while (strlen(folded) > 0 && folded[strlen(folded) - 1] == ' ') folded[strlen(folded) - 1] = '\0';
            if (strlen(folded) >= 3) {
                int n = gm_count();
                for (int i = 0; i < n; i++) {
                    if (gm_avail(i) && strstr(gm_sort(i), folded)) {
                        if (g_cdb3.games[i].recent_rank == 0) g_cdb3.games[i].recent_rank = rank;
                        break;
                    }
                }
            }
            rank++;
        }
        fclose(rf);
    }
}

/* ---- Fast Filtered Art Blitter (ZERO floats, ZERO div in inner loop, 1:1 memcpy + packed-RGB565 bilinear/box!) ---- */
static inline uint32_t r565_pack32(uint16_t c) {
    return ((uint32_t)c | ((uint32_t)c << 16)) & 0x07E0F81Fu;
}
static inline uint16_t r565_unpack32(uint32_t p) {
    return (uint16_t)(p | (p >> 16));
}

static void res_blit_contained(uint16_t *fb, const CuratorPalette *P, const ResImgSlot *slot,
                               int x, int y, int w, int h, int with_shadow) {
    if (!slot || !slot->pixels || slot->w == 0 || slot->h == 0 || w <= 2 || h <= 2) return;
    int sw = (int)slot->w, sh = (int)slot->h;
    int dw = w, dh = (w * sh) / sw;
    if (dh > h) { dh = h; dw = (h * sw) / sh; }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    int ox = x + (w - dw) / 2;
    int oy = y + (h - dh) / 2;
    if (with_shadow && !P->is_hc) {
        fill_rect_alpha(fb, ox + 2, oy + dh, dw, 2, P->shadow, 70);
        fill_rect_alpha(fb, ox + dw, oy + 2, 2, dh, P->shadow, 70);
    }
    const uint16_t *src = slot->pixels;
    if (dw == sw && dh == sh) {
        int x0 = ox < 0 ? -ox : 0;
        int cw = dw - x0;
        if (ox + x0 + cw > C_W) cw = C_W - (ox + x0);
        if (cw > 0) {
            for (int py = 0; py < dh; py++) {
                int dy = oy + py;
                if (dy < 0 || dy >= C_H) continue;
                memcpy(&fb[dy * C_W + ox + x0], &src[py * sw + x0], (size_t)cw * sizeof(uint16_t));
            }
        }
    } else if (slot->variant == RES_VAR_LIGHTBOX || sw < 2 || sh < 2) {
        /* Crisp pixel-art nearest-neighbor for full-screen Lightbox screenshots */
        uint32_t step_x = ((uint32_t)sw << 16) / (uint32_t)dw;
        uint32_t step_y = ((uint32_t)sh << 16) / (uint32_t)dh;
        uint32_t sy_fp = 0;
        int x0 = ox < 0 ? -ox : 0;
        int x1 = dw;
        if (ox + x1 > C_W) x1 = C_W - ox;
        uint32_t sx_start = (uint32_t)x0 * step_x;
        for (int py = 0; py < dh; py++, sy_fp += step_y) {
            int dy = oy + py;
            if (dy < 0 || dy >= C_H) continue;
            int sy = (int)(sy_fp >> 16);
            if (sy >= sh) sy = sh - 1;
            const uint16_t *srow = src + sy * sw;
            uint16_t *drow = fb + dy * C_W + ox;
            uint32_t sx_fp = sx_start;
            for (int px = x0; px < x1; px++, sx_fp += step_x) {
                drow[px] = srow[sx_fp >> 16];
            }
        }
    } else {
        /* Smooth integer-only RGB565 filtering for box covers & gallery thumbs (ZERO jagged text!) */
        uint32_t step_x = ((uint32_t)sw << 16) / (uint32_t)dw;
        uint32_t step_y = ((uint32_t)sh << 16) / (uint32_t)dh;
        int x0 = ox < 0 ? -ox : 0;
        int x1 = dw;
        if (ox + x1 > C_W) x1 = C_W - ox;
        int32_t max_sx = (sw - 1) << 16;
        int32_t max_sy = (sh - 1) << 16;
        int32_t sy_fp = (int32_t)(step_y >> 1) - 32768;
        int32_t sx_start = (int32_t)((int64_t)x0 * (int64_t)step_x + (int64_t)(step_x >> 1) - 32768);

        if (step_x > 131072u || step_y > 131072u) {
            /* >2x downscale: 4-tap supersampled box average (eliminates dropped scanlines/aliasing) */
            int32_t qx = (int32_t)(step_x >> 2);
            int32_t qy = (int32_t)(step_y >> 2);
            for (int py = 0; py < dh; py++, sy_fp += (int32_t)step_y) {
                int dy = oy + py;
                if (dy < 0 || dy >= C_H) continue;
                int32_t ya = sy_fp - qy; if (ya < 0) ya = 0; else if (ya > max_sy) ya = max_sy;
                int32_t yb = sy_fp + qy; if (yb < 0) yb = 0; else if (yb > max_sy) yb = max_sy;
                const uint16_t *r0 = src + (ya >> 16) * sw;
                const uint16_t *r1 = src + (yb >> 16) * sw;
                uint16_t *drow = fb + dy * C_W + ox;
                int32_t sx_fp = sx_start;
                for (int px = x0; px < x1; px++, sx_fp += (int32_t)step_x) {
                    int32_t xa = sx_fp - qx; if (xa < 0) xa = 0; else if (xa > max_sx) xa = max_sx;
                    int32_t xb = sx_fp + qx; if (xb < 0) xb = 0; else if (xb > max_sx) xb = max_sx;
                    int ix0 = xa >> 16, ix1 = xb >> 16;
                    uint32_t sum = r565_pack32(r0[ix0]) + r565_pack32(r0[ix1])
                                 + r565_pack32(r1[ix0]) + r565_pack32(r1[ix1]) + 0x00401002u;
                    drow[px] = r565_unpack32((sum >> 2) & 0x07E0F81Fu);
                }
            }
        } else {
            /* 0.5x..2x+ scale: pixel-center aligned 4-tap bilinear RGB565 (zero overflow, zero floats!) */
            for (int py = 0; py < dh; py++, sy_fp += (int32_t)step_y) {
                int dy = oy + py;
                if (dy < 0 || dy >= C_H) continue;
                int32_t cy = sy_fp;
                if (cy < 0) cy = 0; else if (cy > max_sy) cy = max_sy;
                int iy0 = cy >> 16;
                int iy1 = (iy0 + 1 < sh) ? (iy0 + 1) : iy0;
                uint32_t wy = (uint32_t)((cy >> 11) & 31);
                uint32_t iy = 32u - wy;
                const uint16_t *r0 = src + iy0 * sw;
                const uint16_t *r1 = src + iy1 * sw;
                uint16_t *drow = fb + dy * C_W + ox;
                int32_t sx_fp = sx_start;
                for (int px = x0; px < x1; px++, sx_fp += (int32_t)step_x) {
                    int32_t cx = sx_fp;
                    if (cx < 0) cx = 0; else if (cx > max_sx) cx = max_sx;
                    int ix0 = cx >> 16;
                    int ix1 = (ix0 + 1 < sw) ? (ix0 + 1) : ix0;
                    uint32_t wx = (uint32_t)((cx >> 11) & 31);
                    uint32_t ix = 32u - wx;
                    uint32_t top = ((r565_pack32(r0[ix0]) * ix + r565_pack32(r0[ix1]) * wx + 0x02008010u) >> 5) & 0x07E0F81Fu;
                    uint32_t bot = ((r565_pack32(r1[ix0]) * ix + r565_pack32(r1[ix1]) * wx + 0x02008010u) >> 5) & 0x07E0F81Fu;
                    uint32_t res = ((top * iy + bot * wy + 0x02008010u) >> 5) & 0x07E0F81Fu;
                    drow[px] = r565_unpack32(res);
                }
            }
        }
    }
    stroke_rounded(fb, ox, oy, dw, dh, 3, 1, P->is_hc ? P->border : P->separator);
}

/* GameCover: aspect-preserving cover image with explicit, non-repetitive missing-art cartridge motif */
static int draw_game_cover(uint16_t *fb, const CuratorPalette *P, int gi, uint8_t variant,
                           int x, int y, int w, int h, int compact) {
    char pbuf[160];
    gm_art_path(gi, variant, pbuf, sizeof(pbuf));
    const ResImgSlot *slot = NULL;
    int st = pbuf[0] ? res_art_query(pbuf, variant, compact ? 1 : 0, &slot) : RES_ST_MISSING;
    if (st == RES_ST_READY && slot) {
        res_blit_contained(fb, P, slot, x, y, w, h, !compact);
        return 1;
    }
    /* Explicit non-jumping cartridge placeholder — never duplicates title text already shown below! */
    uint16_t acc = platform_accent_color(gm_plat_id(gi), P->is_dark);
    if (compact) {
        fill_rounded(fb, x, y, w, h, 5, P->raised, 255);
        if (st == RES_ST_MISSING) {
            fill_rounded(fb, x + 3, y + h - 5, w - 6, 2, 1, acc, 180);
        }
        return 0;
    }
    uint16_t bg = P->is_hc ? P->surface : blend565(P->surface, acc, P->is_dark ? 22 : 12);
    fill_rounded(fb, x, y, w, h, 8, bg, 255);
    stroke_rounded(fb, x, y, w, h, 8, 1, P->is_hc ? P->border : P->separator);
    fill_rounded(fb, x + 8, y + 6, w - 16, 3, 1, acc, 255);

    const char *pid = gm_plat_id(gi);
    char tag[10];
    size_t j = 0;
    for (size_t i = 0; pid[i] && j < 5; i++) tag[j++] = (char)toupper((unsigned char)pid[i]);
    tag[j] = '\0';

    if (w >= 68 && h >= 64) {
        /* Crisp minimalist cartridge silhouette + platform monogram (zero repeated title clutter!) */
        int cw = w / 2; if (cw > 52) cw = 52; if (cw < 28) cw = 28;
        int ch = (cw * 3) / 4;
        int cx = x + (w - cw) / 2;
        int cy = y + (h - ch) / 2 - 4;
        stroke_rounded(fb, cx, cy, cw, ch, 4, 2, acc);
        fill_rect(fb, cx + 5, cy + 5, cw - 10, ch / 2 - 3, blend565(bg, acc, 65));
        int tw = typo_measure(TYPE_BADGE, tag);
        draw_role_text(fb, x + (w - tw) / 2, cy + ch + 4, w - 10, tag, P->text2, TYPE_BADGE);
    } else if (w >= 36 && h >= 44) {
        int tw = typo_measure(TYPE_BADGE, tag);
        draw_role_text(fb, x + (w - tw) / 2, y + h / 2 - 4, w - 6, tag, P->text2, TYPE_BADGE);
    }
    return 0;
}

/* Draw game cover art non-blockingly using pre-baked .r565 (thumb or card)! */
static void draw_game_art(uint16_t *fb, const CuratorPalette *P, int gi, uint8_t variant,
                          int x, int y, int w, int h, int compact) {
    (void)draw_game_cover(fb, P, gi, variant, x, y, w, h, compact);
}

/* Draw arbitrary image path non-blockingly (gallery thumb, lightbox, or hero!) */
static int draw_path_art(uint16_t *fb, const CuratorPalette *P, const char *path,
                         uint8_t variant, int x, int y, int w, int h, int with_shadow) {
    const ResImgSlot *slot = NULL;
    int st = (path && *path) ? res_art_query(path, variant, 0, &slot) : RES_ST_MISSING;
    if (st == RES_ST_READY && slot) {
        res_blit_contained(fb, P, slot, x, y, w, h, with_shadow);
        return RES_ST_READY;
    }
    fill_rounded(fb, x, y, w, h, 8, P->raised, 255);
    return st;
}

/* Draw full-bleed atmospheric hero banner with bottom gradient scrim (ZERO I/O in render!) */
static int draw_game_hero_banner(uint16_t *fb, const CuratorPalette *P, int gi, int y0, int h) {
    if (P->is_hc || g_prefs.static_bg) return 0;
    char hpath[160];
    gm_art_path(gi, RES_VAR_HERO, hpath, sizeof(hpath));
    const ResImgSlot *slot = NULL;
    if (!hpath[0] || res_art_query(hpath, RES_VAR_HERO, 0, &slot) != RES_ST_READY || !slot || !slot->pixels)
        return 0;

    for (int py = 0; py < h; py++) {
        int dy = y0 + py;
        if (dy < 0 || dy >= C_H) continue;
        int sy = (py * (int)slot->h) / h;
        /* Protective vertical fade into P->canvas so Details title & metadata pass high contrast
         * in BOTH Day (bright scrim) and Night (dark scrim) themes over any screenshot! */
        int base_fade = 0;
        if (py > h / 5) {
            int t = ((py - h / 5) * 255) / (h - h / 5);
            if (t > 255) t = 255;
            /* Linear+quadratic blend gives >= 82% canvas protection across the title/meta band */
            base_fade = (t * 110 + (t * t * 145) / 255) / 255;
            if (base_fade > 255) base_fade = 255;
        }
        uint16_t *dst_row = fb + dy * C_W;
        const uint16_t *src_row = slot->pixels + sy * slot->w;
        int sw = (int)slot->w;
        for (int px = 0; px < C_W; px++) {
            int sx = (px * sw) / C_W;
            uint16_t src = src_row[sx];
            int f = base_fade;
            /* Extra subtle protection behind the right-side title & metadata block (py >= h-128, px >= 132) */
            if (py >= h - 128 && px >= 132) {
                int extra = ((py - (h - 128)) * 96) / 128;
                f += extra;
                if (f > 248) f = 248;
            }
            dst_row[px] = f ? blend565(src, P->canvas, (uint8_t)f) : src;
        }
    }
    return 1;
}

/* ---- Dynamic Personal Journal (stars & notes — ZERO fixed MAX_JOURNAL cap, migration-safe!) ---- */
typedef struct {
    char    game_id[64];
    uint8_t stars;      /* 0..5 */
    uint8_t completed;
    char    note[160];
} JournalEntry;

static JournalEntry *g_journal = NULL;
static int           g_journal_count = 0;
static int           g_journal_cap   = 0;

static JournalEntry *journal_get(const char *game_id, int create) {
    if (!game_id || !*game_id) return NULL;
    for (int i = 0; i < g_journal_count; i++) {
        if (strcmp(g_journal[i].game_id, game_id) == 0) return &g_journal[i];
    }
    if (!create) return NULL;
    if (g_journal_count >= g_journal_cap) {
        int ncap = g_journal_cap ? g_journal_cap * 2 : 32;
        JournalEntry *nj = (JournalEntry *)realloc(g_journal, (size_t)ncap * sizeof(JournalEntry));
        if (!nj) return NULL;
        g_journal = nj;
        g_journal_cap = ncap;
    }
    JournalEntry *e = &g_journal[g_journal_count++];
    memset(e, 0, sizeof(*e));
    strncpy(e->game_id, game_id, sizeof(e->game_id) - 1);
    return e;
}

static void journal_load(const char *sd_root) {
    g_journal_count = 0;
    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/journal.tsv", sd_root);
    FILE *f = fopen(p, "r");
    if (!f) return;
    char line[512];
    if (fgets(line, sizeof(line), f)) {
        while (fgets(line, sizeof(line), f)) {
            char id[64] = "", note[160] = "";
            int st = 0, comp = 0;
            if (sscanf(line, "%63[^\t]\t%d\t%d\t%159[^\r\n]", id, &st, &comp, note) >= 2) {
                /* Resolve migrated legacy IDs cleanly so zero journal ratings are lost! */
                int gi = cdb3_find_id(id);
                const char *cid = (gi >= 0) ? gm_id(gi) : id;
                JournalEntry *e = journal_get(cid, 1);
                if (e) {
                    e->stars = (uint8_t)(st < 0 ? 0 : (st > 5 ? 5 : st));
                    e->completed = (uint8_t)(comp ? 1 : 0);
                    strncpy(e->note, note, sizeof(e->note) - 1);
                }
            }
        }
    }
    fclose(f);
}

static void journal_save(const char *sd_root) {
    char tmp[512], dst[512];
    snprintf(dst, sizeof(dst), "%s/frogui/curator/journal.tsv", sd_root);
    snprintf(tmp, sizeof(tmp), "%s.tmp", dst);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "id\tstars\tcompleted\tnote\n");
    for (int i = 0; i < g_journal_count; i++) {
        const JournalEntry *e = &g_journal[i];
        if (e->stars || e->completed || e->note[0])
            fprintf(f, "%s\t%u\t%u\t%s\n", e->game_id, (unsigned)e->stars, (unsigned)e->completed, e->note);
    }
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    rename(tmp, dst);
}

static void journal_free(void) {
    free(g_journal);
    g_journal = NULL;
    g_journal_count = g_journal_cap = 0;
}

/* ---- Real Playtime Tracking, Weekly Recap & Personal Screenshots (v5.2) ---- */
static uint32_t g_total_playtime_secs  = 0;
static int      g_total_played_games   = 0;
static uint32_t g_weekly_playtime_secs = 0;
static int      g_weekly_sessions      = 0;
static char     g_hero_save_label[48]  = {0};
static char     g_user_shots[4][256];
static int      g_user_shot_cnt        = 0;

static void db_extract_stem(const char *path, char *out, size_t sz) {
    out[0] = '\0';
    if (!path || !*path) return;
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    snprintf(out, sz, "%s", base);
    char *dot = strrchr(out, '.');
    if (dot && dot > out) *dot = '\0';
}

/* Scan user's own handheld screenshots on SD for this game (called ONCE on Details open, ZERO render I/O!) */
static void gm_scan_user_screenshots(int gi) {
    g_user_shot_cnt = 0;
    if (gi < 0 || gi >= gm_count() || !gm_avail(gi)) return;
    const Cdb3Dossier *d = cdb3_get_dossier(gi);
    const char *rom = gm_active_rom_path(gi, d);
    if (!rom || !*rom) return;
    char stem[160];
    db_extract_stem(rom, stem, sizeof(stem));
    if (!stem[0]) return;
    size_t slen = strlen(stem);
    static const char *sdirs[3] = { "frogui/screenshots", "roms/save/screenshots", "cubegm/screenshots" };
    for (int di = 0; di < 3 && g_user_shot_cnt < 4; di++) {
        char dpath[512];
        snprintf(dpath, sizeof(dpath), "%s/%s", SD_ROOT, sdirs[di]);
        DIR *dp = opendir(dpath);
        if (!dp) continue;
        struct dirent *de;
        while ((de = readdir(dp)) != NULL && g_user_shot_cnt < 4) {
            if (de->d_name[0] == '.') continue;
            if (strncasecmp(de->d_name, stem, slen) != 0) continue;
            const char *ext = strrchr(de->d_name, '.');
            if (!ext || (strcasecmp(ext, ".png") != 0 && strcasecmp(ext, ".jpg") != 0 && strcasecmp(ext, ".r565") != 0)) continue;
            snprintf(g_user_shots[g_user_shot_cnt], sizeof(g_user_shots[0]), "%s/%s", dpath, de->d_name);
            g_user_shot_cnt++;
        }
        closedir(dp);
    }
}

/* ---- Cached Platform Counts & Cover Mosaics (O(1) on Library -> ZERO per-frame 49k scans!) ---- */
static int g_plat_avail_cnt[MAX_PLATFORMS];
static int g_plat_mosaic[MAX_PLATFORMS][2];
static char g_hero_state_shot[256] = {0};

static void db_rebuild_platform_cache(void) {
    for (int p = 0; p < MAX_PLATFORMS; p++) {
        g_plat_avail_cnt[p] = 0;
        g_plat_mosaic[p][0] = g_plat_mosaic[p][1] = -1;
    }
    int n = gm_count();
    for (int i = 0; i < n; i++) {
        if (!gm_avail(i) || gm_hidden(i)) continue;
        int p = gm_plat_idx(i);
        if (p < 0 || p >= MAX_PLATFORMS) continue;
        g_plat_avail_cnt[p]++;
        if (gm_has_cover(i) && (gm_is_masterpiece(i) || gm_is_classic(i))) {
            if (g_plat_mosaic[p][0] < 0) g_plat_mosaic[p][0] = i;
            else if (g_plat_mosaic[p][1] < 0) g_plat_mosaic[p][1] = i;
        }
    }
    for (int i = 0; i < n; i++) {
        if (!gm_avail(i) || gm_hidden(i) || !gm_has_cover(i)) continue;
        int p = gm_plat_idx(i);
        if (p < 0 || p >= MAX_PLATFORMS) continue;
        if (g_plat_mosaic[p][0] < 0) g_plat_mosaic[p][0] = i;
        else if (g_plat_mosaic[p][1] < 0 && g_plat_mosaic[p][0] != i) g_plat_mosaic[p][1] = i;
    }
}

/* Persist Hidden Games & User Custom Shelf (atomic write) */
static void db_save_hidden_and_shelf(void) {
    char p[512], tmp[520];
    snprintf(p, sizeof(p), "%s/frogui/curator/user_shelves.tsv", SD_ROOT);
    snprintf(tmp, sizeof(tmp), "%s.tmp", p);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    int n = gm_count();
    for (int i = 0; i < n; i++) {
        if (gm_hidden(i) || gm_in_shelf(i))
            fprintf(f, "%s\t%d\t%d\n", gm_id(i), gm_hidden(i), gm_in_shelf(i));
    }
    fflush(f); fsync(fileno(f)); fclose(f);
    rename(tmp, p);
}

static void db_load_hidden_and_shelf(void) {
    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/user_shelves.tsv", SD_ROOT);
    FILE *f = fopen(p, "r");
    if (!f) return;
    char line[160];
    while (fgets(line, sizeof(line), f)) {
        char id[96] = ""; int hid = 0, sh = 0;
        if (sscanf(line, "%95[^\t]\t%d\t%d", id, &hid, &sh) >= 2) {
            int gi = cdb3_find_id(id);
            if (gi >= 0) { gm_set_hidden(gi, hid); gm_set_in_shelf(gi, sh); }
        }
    }
    fclose(f);
}

/* On-demand save-state / SRAM + state-screenshot probe (checks cubegm/states, roms/save/states & cubegm/saves!) */
static int gm_probe_save_state(int gi, char *out_label, size_t label_sz) {
    if (out_label && label_sz) out_label[0] = '\0';
    g_hero_state_shot[0] = '\0';
    if (gi < 0 || gi >= gm_count() || !gm_avail(gi)) return 0;
    const Cdb3Dossier *d = cdb3_get_dossier(gi);
    const char *rom = gm_active_rom_path(gi, d);
    if (!rom || !*rom) return 0;
    char stem[160];
    db_extract_stem(rom, stem, sizeof(stem));
    if (!stem[0]) return 0;

    static const char *dirs[3] = { "roms/save/states", "cubegm/states", "cubegm/saves" };
    static const char *exts[5] = { ".state", ".state.auto", ".state0", ".srm", ".sav" };
    time_t best_mt = 0;
    int found = 0;
    for (int di = 0; di < 3 && !found; di++) {
        for (int ei = 0; ei < 5; ei++) {
            char cand[512];
            snprintf(cand, sizeof(cand), "%s/%s/%s%s", SD_ROOT, dirs[di], stem, exts[ei]);
            struct stat st;
            if (stat(cand, &st) == 0 && st.st_size > 0) {
                found = 1;
                best_mt = st.st_mtime;
                /* Check for matching state screenshot (.state.png / .png) */
                char shot[520];
                snprintf(shot, sizeof(shot), "%s.png", cand);
                struct stat sst;
                if (stat(shot, &sst) == 0 && sst.st_size > 200) {
                    snprintf(g_hero_state_shot, sizeof(g_hero_state_shot), "%s", shot);
                }
                break;
            }
        }
    }
    gm_set_savestate(gi, found);
    if (found && out_label && label_sz) {
        if (best_mt >= 1577836800) {
            struct tm tmv;
            if (localtime_r(&best_mt, &tmv)) {
                snprintf(out_label, label_sz, "Save: %02d/%02d %02d:%02d",
                         tmv.tm_mday, tmv.tm_mon + 1, tmv.tm_hour, tmv.tm_min);
                return 1;
            }
        }
        snprintf(out_label, label_sz, "%s", g_prefs.language == LANG_PT ? "Save pronto" : "Save ready");
    }
    return found;
}

/* Load real hardware playtime recorded by zhijack.sh into /frogui/curator/playtime.tsv */
static void db_load_playtime(void) {
    g_total_playtime_secs = 0;
    g_total_played_games = 0;
    g_weekly_playtime_secs = 0;
    g_weekly_sessions = 0;
    time_t now = time(NULL);
    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/playtime.tsv", SD_ROOT);
    FILE *f = fopen(p, "r");
    if (!f) return;
    char line[384];
    int rank_next = 1;
    while (fgets(line, sizeof(line), f)) {
        char rom_base[192] = "";
        unsigned long secs = 0, last_ep = 0, sess = 0;
        if (sscanf(line, "%191[^\t]\t%lu\t%lu\t%lu", rom_base, &secs, &last_ep, &sess) < 2) continue;
        if (!rom_base[0] || secs == 0) continue;
        g_total_playtime_secs += (uint32_t)secs;
        g_total_played_games++;
        if (now >= 1577836800 && last_ep >= 1577836800 && (time_t)last_ep <= now + 86400 && (now - (time_t)last_ep) <= 7 * 86400) {
            g_weekly_playtime_secs += (uint32_t)secs;
            g_weekly_sessions += (sess > 0 ? (int)sess : 1);
        }
        /* Normalize stem for fast matching against game titles in resident index */
        char stem[192];
        db_extract_stem(rom_base, stem, sizeof(stem));
        char clean[192];
        size_t j = 0;
        for (size_t i = 0; stem[i] && stem[i] != '(' && stem[i] != '[' && j + 1 < sizeof(clean); i++)
            clean[j++] = stem[i];
        while (j > 0 && clean[j - 1] == ' ') j--;
        clean[j] = '\0';
        if (!clean[0]) continue;
        int n = gm_count();
        for (int i = 0; i < n; i++) {
            if (strcasecmp(gm_title(i), clean) == 0) {
                g_cdb3.games[i].playtime_sec = (uint32_t)secs;
                if (g_cdb3.games[i].recent_rank == 0)
                    g_cdb3.games[i].recent_rank = (uint32_t)(rank_next++);
                break;
            }
        }
    }
    fclose(f);
}

/* Load CDB3 store + user state + real playtime (NO legacy giant 33 MiB array!) */
static void db_load_all(void) {
    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/curator_store.cdb3", SD_ROOT);
    if (!cdb3_open(p)) {
        g_storage_ok = 0;
        return;
    }
    g_storage_ok = 1;
    db_load_user_status();
    db_load_hidden_and_shelf();
    db_load_playtime();
    db_rebuild_platform_cache();
}

#endif /* CURATOR_MODEL_H */
