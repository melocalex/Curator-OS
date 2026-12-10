/*
 * curator_db.h — Offline Indexed Catalog, Collections, Museum, User Status & Saves
 *
 * Separates canonical Games, Platform/Region/PT-BR Editions, Local Files, and
 * Resumable Sessions. Preserves all existing TreeFrogUI saves, favorites.txt,
 * playtime.txt, and recent.txt while adding atomic user_status persistence.
 */
#ifndef CURATOR_DB_H
#define CURATOR_DB_H

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include "curator_tokens.h"

#define MAX_GAMES       7200
#define MAX_COLLECTIONS 24
#define MAX_COL_GAMES   32
#define MAX_MUSEUM      24
#define MAX_MUS_GAMES   12
#define MAX_PLATFORMS   10

enum {
    USTATUS_NONE    = 0,
    USTATUS_WANT    = 1,
    USTATUS_PLAYING = 2,
    USTATUS_FINISHED = 3
};

typedef struct {
    char id[56];
    char platform[12];
    char title[120];
    char sort_title[120];
    char aliases[96];
    char dev[48];
    char pub[48];
    int  year;
    char genre[32];
    char players[12];
    uint8_t available;      /* 1 = verified local file on SD, 0 = historical missing classic */
    uint8_t has_ptbr;       /* 1 = PT-BR edition available */
    uint8_t prefer_orig;    /* 0 = prefer PT-BR if available, 1 = user selected Original */
    uint8_t favorite;
    uint8_t status;         /* USTATUS_* */
    uint8_t has_savestate;  /* 1 = verified compatible .state file exists */
    long    playtime_sec;
    int     recent_rank;    /* 0 = not recent, 1 = most recent, 2 = 2nd, ... */
    char orig_path[224];
    char ptbr_path[224];
    char orig_cover[224];
    char ptbr_cover[224];
    char ed_orig[32];
    char ed_ptbr[32];
    char hook_en[200];
    char hook_pt[200];
    char story_en[560];
    char story_pt[560];
    char trivia_en[260];
    char trivia_pt[260];
    char sources[128];
    char related[200];
    char release_date[64];
    char reception_en[240];
    char reception_pt[240];
    char player_en[240];
    char player_pt[240];
} CuratorGame;

typedef struct {
    char id[40];
    char platform[12];
    char title_en[72];
    char title_pt[72];
    char rationale_en[200];
    char rationale_pt[200];
    char editor[40];
    char rev[16];
    int  game_idx[MAX_COL_GAMES];
    int  game_count;
} CuratorCollection;

typedef struct {
    char id[40];
    char category[24];
    char era[24];
    char lang_status[16];   /* "both" or "en_only" */
    char title_en[96];
    char title_pt[96];
    char sub_en[160];
    char sub_pt[160];
    char body_en[1500];
    char body_pt[1500];
    char sources[128];
    int  game_idx[MAX_MUS_GAMES];
    int  game_count;
} MuseumArticle;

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
      "O auge 16-bit da pixel art feita à mão, do Mode 7 e do áudio SPC700 da Sony.", "mus_snes_history" },
    { "sega", "Mega Drive / Genesis", "Mega Drive", "Sega", 1988, "picodrive_libretro.so",
      "Arcade attitude at home, Motorola 68000 speed, and Tec Toy's Brazilian legacy.",
      "Atitude arcade em casa, velocidade do 68000 e o legado da Tec Toy no Brasil.", "mus_megadrive_history" },
    { "gba",  "Game Boy Advance", "Game Boy Advance", "Nintendo", 2001, "gpsp_libretro.so",
      "A true 32-bit portable powerhouse with timeless RPGs and action adventures.",
      "Um portátil de 32 bits com RPGs e aventuras de ação inesquecíveis.", "mus_portable_evolution" },
    { "gb",   "Game Boy & Color", "Game Boy e Color", "Nintendo", 1989, "gambatte_libretro.so",
      "Clever portable classics proving great design outlasts raw specs.",
      "Clássicos portáteis provando que grande design supera especificações brutas.", "mus_portable_evolution" },
    { "SMS",  "Master System", "Master System", "Sega / Tec Toy", 1985, "picodrive_libretro.so",
      "Sega's 8-bit legend that thrived across Brazil for more than a decade.",
      "A lenda de 8 bits da Sega que viveu por mais de uma década no Brasil.", "mus_tectoy_brazil" },
    { "gg",   "Game Gear", "Game Gear", "Sega", 1990, "gearsystem_libretro.so",
      "Sega's backlit color handheld bringing bright Master System arcade energy.",
      "O portátil colorido e iluminado da Sega com energia de fliperama.", "mus_portable_evolution" },
    { "nes",  "Nintendo (NES)", "Nintendinho (NES)", "Nintendo", 1983, "fceumm_libretro.so",
      "The 8-bit legend that revived home gaming with Mario, Zelda, Metroid, and Castlevania.",
      "A lenda de 8 bits que revolucionou os videogames com Mario, Zelda, Metroid e Castlevania.", "mus_nes_birth" },
    { "32x",  "Sega 32X", "Sega 32X", "Sega", 1994, "picodrive_libretro.so",
      "Sega's 32-bit Genesis expansion delivering bold arcade conversions and vibrant sprites.",
      "A expansão de 32 bits do Mega Drive com conversões arcade ousadas e cores vibrantes.", "mus_megadrive_history" },
    { "ngpc", "Neo Geo Pocket Color", "Neo Geo Pocket Color", "SNK", 1999, "race_libretro.so",
      "SNK's beloved pocket fighter with its iconic clicky micro-switch thumbstick.",
      "O cultuado portátil da SNK com sua alavanca micro-switch e clássicos de luta.", "mus_portable_evolution" },
    { "ports","Native Ports", "Portes Nativos", "Open Source", 2024, "",
      "Native MIPS32 engines and homebrew apps compiled directly for this handheld.",
      "Motores nativos MIPS32 e apps feitos sob medida para este portátil.", "" },
};

static CuratorGame      *g_games = NULL;
static int               g_game_count = 0;
static CuratorCollection g_collections[MAX_COLLECTIONS];
static int               g_collection_count = 0;
static MuseumArticle     g_museum[MAX_MUSEUM];
static int               g_museum_count = 0;
static int               g_storage_ok = 1;

static const PlatformInfo *db_platform_info(const char *plat) {
    for (int i = 0; i < MAX_PLATFORMS; i++)
        if (strcmp(g_platforms[i].id, plat) == 0) return &g_platforms[i];
    return &g_platforms[0];
}

static const char *db_platform_name(const char *plat) {
    const PlatformInfo *pi = db_platform_info(plat);
    return (g_prefs.language == LANG_PT) ? pi->name_pt : pi->name_en;
}

/* Active ROM path respecting user's chosen edition (defaults to PT-BR when available) */
static const char *db_game_active_path(const CuratorGame *g) {
    if (!g || !g->available) return "";
    if (!g->prefer_orig && g->ptbr_path[0]) return g->ptbr_path;
    if (g->orig_path[0]) return g->orig_path;
    return g->ptbr_path;
}

static const char *db_game_active_cover(const CuratorGame *g) {
    if (!g) return "";
    if (!g->prefer_orig && g->ptbr_cover[0]) return g->ptbr_cover;
    if (g->orig_cover[0]) return g->orig_cover;
    return g->ptbr_cover;
}

static const char *db_game_active_edition(const CuratorGame *g) {
    if (!g || !g->available) return "";
    if (!g->prefer_orig && g->ptbr_path[0]) return g->ed_ptbr[0] ? g->ed_ptbr : "Português (Brasil)";
    return g->ed_orig[0] ? g->ed_orig : "Original";
}

/* Verify local file existence at runtime (handles disconnected SD honestly!) */
static int db_path_exists_local(const char *mnt_path) {
    if (!mnt_path || !*mnt_path) return 0;
    char fs[512];
#ifdef __APPLE__
    if (strncmp(mnt_path, "/mnt/sdcard/", 12) == 0)
        snprintf(fs, sizeof(fs), "%s/%s", SD_ROOT, mnt_path + 12);
    else
        snprintf(fs, sizeof(fs), "%s", mnt_path);
#else
    snprintf(fs, sizeof(fs), "%s", mnt_path);
#endif
    return access(fs, R_OK) == 0;
}

/* Check whether a verified picoarch/libretro save state exists for this ROM */
static int db_check_savestate_for(const char *mnt_path) {
    if (!mnt_path || !*mnt_path) return 0;
    const char *base = strrchr(mnt_path, '/');
    base = base ? base + 1 : mnt_path;
    char stem[192];
    strncpy(stem, base, sizeof(stem) - 1);
    stem[sizeof(stem) - 1] = '\0';
    char *dot = strrchr(stem, '.');
    if (dot) *dot = '\0';

    /* Check standard TreeFrogUI / picoarch auto-state locations */
    char cand[512];
    snprintf(cand, sizeof(cand), "%s/roms/save/%s.state.auto", SD_ROOT, stem);
    if (access(cand, R_OK) == 0) return 1;
    snprintf(cand, sizeof(cand), "%s/roms/save/%s.state", SD_ROOT, stem);
    if (access(cand, R_OK) == 0) return 1;
    snprintf(cand, sizeof(cand), "%s/roms/save/%s.st0", SD_ROOT, stem);
    if (access(cand, R_OK) == 0) return 1;
    return 0;
}

static int db_find_by_id(const char *id) {
    if (!id || !*id) return -1;
    for (int i = 0; i < g_game_count; i++)
        if (strcmp(g_games[i].id, id) == 0) return i;
    return -1;
}

static int db_find_by_path(const char *p) {
    if (!p || !*p) return -1;
    /* Normalize /tmp/r36hd_sd -> /mnt/sdcard for comparison */
    char norm[256];
    size_t slen = strlen(SD_ROOT);
    if (strncmp(p, SD_ROOT "/", slen + 1) == 0)
        snprintf(norm, sizeof(norm), "/mnt/sdcard/%s", p + slen + 1);
    else
        snprintf(norm, sizeof(norm), "%s", p);
    for (int i = 0; i < g_game_count; i++) {
        if ((g_games[i].orig_path[0] && strcmp(g_games[i].orig_path, norm) == 0) ||
            (g_games[i].ptbr_path[0] && strcmp(g_games[i].ptbr_path, norm) == 0))
            return i;
    }
    return -1;
}

/* Split TSV line into up to max_cols pointers in-place */
static int tsv_split(char *line, char **cols, int max_cols) {
    int n = 0;
    char *p = line;
    line[strcspn(line, "\r\n")] = '\0';
    while (n < max_cols) {
        cols[n++] = p;
        char *tab = strchr(p, '\t');
        if (!tab) break;
        *tab = '\0';
        p = tab + 1;
    }
    return n;
}

/* Atomic save of user status, favorites & preferred edition (never touches ROM saves!) */
static void db_save_user_status(void) {
    char tmp[512], dst[512];
    snprintf(dst, sizeof(dst), "%s/frogui/curator/user_status.tsv", SD_ROOT);
    snprintf(tmp, sizeof(tmp), "%s.tmp", dst);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    for (int i = 0; i < g_game_count; i++) {
        CuratorGame *g = &g_games[i];
        if (g->favorite || g->status != USTATUS_NONE || g->prefer_orig) {
            fprintf(f, "%s\t%d\t%d\t%d\n", g->id, g->favorite, g->status, g->prefer_orig);
        }
    }
    fclose(f);
    rename(tmp, dst);
}

static void db_load_all(void) {
    if (!g_games) g_games = (CuratorGame *)calloc(MAX_GAMES, sizeof(CuratorGame));
    if (!g_games) return;
    g_game_count = 0;
    g_collection_count = 0;
    g_museum_count = 0;

    char roms_dir[512];
    snprintf(roms_dir, sizeof(roms_dir), "%s/roms", SD_ROOT);
    g_storage_ok = (access(roms_dir, R_OK) == 0) ? 1 : 0;

    /* 1. Load catalog.tsv */
    char path[512];
    snprintf(path, sizeof(path), "%s/frogui/curator/catalog.tsv", SD_ROOT);
    FILE *f = fopen(path, "r");
    if (f) {
        static char line[4096];
        char *cols[36];
        int first = 1;
        while (fgets(line, sizeof(line), f) && g_game_count < MAX_GAMES) {
            if (first) { first = 0; continue; }
            int n = tsv_split(line, cols, 31);
            if (n < 18) continue;
            CuratorGame *g = &g_games[g_game_count++];
            memset(g, 0, sizeof(CuratorGame));
            strncpy(g->id,         cols[0], sizeof(g->id) - 1);
            strncpy(g->platform,   cols[1], sizeof(g->platform) - 1);
            strncpy(g->title,      cols[2], sizeof(g->title) - 1);
            strncpy(g->sort_title, cols[3], sizeof(g->sort_title) - 1);
            strncpy(g->aliases,    cols[4], sizeof(g->aliases) - 1);
            strncpy(g->dev,        cols[5], sizeof(g->dev) - 1);
            strncpy(g->pub,        cols[6], sizeof(g->pub) - 1);
            g->year = atoi(cols[7]);
            strncpy(g->genre,      cols[8], sizeof(g->genre) - 1);
            strncpy(g->players,    cols[9], sizeof(g->players) - 1);
            g->available = (uint8_t)(atoi(cols[10]) ? 1 : 0);
            g->has_ptbr  = (uint8_t)(atoi(cols[11]) ? 1 : 0);
            strncpy(g->orig_path,  cols[12], sizeof(g->orig_path) - 1);
            strncpy(g->ptbr_path,  cols[13], sizeof(g->ptbr_path) - 1);
            strncpy(g->orig_cover, cols[14], sizeof(g->orig_cover) - 1);
            strncpy(g->ptbr_cover, cols[15], sizeof(g->ptbr_cover) - 1);
            strncpy(g->ed_orig,    cols[16], sizeof(g->ed_orig) - 1);
            strncpy(g->ed_ptbr,    cols[17], sizeof(g->ed_ptbr) - 1);
            if (n > 18) strncpy(g->hook_en,   cols[18], sizeof(g->hook_en) - 1);
            if (n > 19) strncpy(g->hook_pt,   cols[19], sizeof(g->hook_pt) - 1);
            if (n > 20) strncpy(g->story_en,  cols[20], sizeof(g->story_en) - 1);
            if (n > 21) strncpy(g->story_pt,  cols[21], sizeof(g->story_pt) - 1);
            if (n > 22) strncpy(g->trivia_en, cols[22], sizeof(g->trivia_en) - 1);
            if (n > 23) strncpy(g->trivia_pt, cols[23], sizeof(g->trivia_pt) - 1);
            if (n > 24) strncpy(g->sources,   cols[24], sizeof(g->sources) - 1);
            if (n > 25) strncpy(g->related,      cols[25], sizeof(g->related) - 1);
            if (n > 26) strncpy(g->release_date, cols[26], sizeof(g->release_date) - 1);
            if (n > 27) strncpy(g->reception_en, cols[27], sizeof(g->reception_en) - 1);
            if (n > 28) strncpy(g->reception_pt, cols[28], sizeof(g->reception_pt) - 1);
            if (n > 29) strncpy(g->player_en,    cols[29], sizeof(g->player_en) - 1);
            if (n > 30) strncpy(g->player_pt,    cols[30], sizeof(g->player_pt) - 1);
        }
        fclose(f);
    }

    /* 2. Merge existing TreeFrogUI favorites.txt (preserves user's 33 Golden Classics!) */
    snprintf(path, sizeof(path), "%s/frogui/favorites.txt", SD_ROOT);
    f = fopen(path, "r");
    if (f) {
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = '\0';
            char *p1 = strchr(line, '|');
            if (!p1) continue;
            char *p2 = strchr(p1 + 1, '|');
            if (!p2) continue;
            int idx = db_find_by_path(p2 + 1);
            if (idx >= 0) g_games[idx].favorite = 1;
        }
        fclose(f);
    }

    /* 3. Merge existing recent.txt */
    snprintf(path, sizeof(path), "%s/frogui/recent.txt", SD_ROOT);
    f = fopen(path, "r");
    if (f) {
        char line[512];
        int rank = 1;
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = '\0';
            char *p1 = strchr(line, '|');
            if (!p1) continue;
            char *p2 = strchr(p1 + 1, '|');
            if (!p2) continue;
            int idx = db_find_by_path(p2 + 1);
            if (idx >= 0 && g_games[idx].recent_rank == 0) {
                g_games[idx].recent_rank = rank++;
                g_games[idx].has_savestate = (uint8_t)db_check_savestate_for(db_game_active_path(&g_games[idx]));
            }
        }
        fclose(f);
    }

    /* 4. Merge existing playtime.txt */
    snprintf(path, sizeof(path), "%s/frogui/playtime.txt", SD_ROOT);
    f = fopen(path, "r");
    if (f) {
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = '\0';
            char *sep = strrchr(line, '|');
            if (!sep) sep = strrchr(line, '\t');
            if (!sep) continue;
            *sep = '\0';
            long secs = atol(sep + 1);
            int idx = db_find_by_path(line);
            if (idx >= 0 && secs > 0) g_games[idx].playtime_sec += secs;
        }
        fclose(f);
    }

    /* 5. Merge Curator user_status.tsv (overrides favorite/status/edition cleanly) */
    snprintf(path, sizeof(path), "%s/frogui/curator/user_status.tsv", SD_ROOT);
    f = fopen(path, "r");
    if (f) {
        char line[256];
        char *cols[6];
        while (fgets(line, sizeof(line), f)) {
            int n = tsv_split(line, cols, 4);
            if (n < 4) continue;
            int idx = db_find_by_id(cols[0]);
            if (idx >= 0) {
                g_games[idx].favorite    = (uint8_t)(atoi(cols[1]) ? 1 : 0);
                g_games[idx].status      = (uint8_t)(atoi(cols[2]) & 3);
                g_games[idx].prefer_orig = (uint8_t)(atoi(cols[3]) ? 1 : 0);
            }
        }
        fclose(f);
    }

    /* 6. Load collections.tsv */
    snprintf(path, sizeof(path), "%s/frogui/curator/collections.tsv", SD_ROOT);
    f = fopen(path, "r");
    if (f) {
        static char line[2048];
        char *cols[12];
        int first = 1;
        while (fgets(line, sizeof(line), f) && g_collection_count < MAX_COLLECTIONS) {
            if (first) { first = 0; continue; }
            int n = tsv_split(line, cols, 9);
            if (n < 9) continue;
            CuratorCollection *c = &g_collections[g_collection_count++];
            memset(c, 0, sizeof(CuratorCollection));
            strncpy(c->id,           cols[0], sizeof(c->id) - 1);
            strncpy(c->platform,     cols[1], sizeof(c->platform) - 1);
            strncpy(c->title_en,     cols[2], sizeof(c->title_en) - 1);
            strncpy(c->title_pt,     cols[3], sizeof(c->title_pt) - 1);
            strncpy(c->rationale_en, cols[4], sizeof(c->rationale_en) - 1);
            strncpy(c->rationale_pt, cols[5], sizeof(c->rationale_pt) - 1);
            strncpy(c->editor,       cols[6], sizeof(c->editor) - 1);
            strncpy(c->rev,          cols[7], sizeof(c->rev) - 1);
            char *p = cols[8];
            while (p && *p && c->game_count < MAX_COL_GAMES) {
                char *bar = strchr(p, '|');
                if (bar) *bar = '\0';
                int idx = db_find_by_id(p);
                if (idx >= 0) c->game_idx[c->game_count++] = idx;
                p = bar ? bar + 1 : NULL;
            }
        }
        fclose(f);
    }

    /* 7. Load museum.tsv */
    snprintf(path, sizeof(path), "%s/frogui/curator/museum.tsv", SD_ROOT);
    f = fopen(path, "r");
    if (f) {
        static char line[4096];
        char *cols[14];
        int first = 1;
        while (fgets(line, sizeof(line), f) && g_museum_count < MAX_MUSEUM) {
            if (first) { first = 0; continue; }
            int n = tsv_split(line, cols, 12);
            if (n < 12) continue;
            MuseumArticle *m = &g_museum[g_museum_count++];
            memset(m, 0, sizeof(MuseumArticle));
            strncpy(m->id,          cols[0], sizeof(m->id) - 1);
            strncpy(m->category,    cols[1], sizeof(m->category) - 1);
            strncpy(m->era,         cols[2], sizeof(m->era) - 1);
            strncpy(m->lang_status, cols[3], sizeof(m->lang_status) - 1);
            strncpy(m->title_en,    cols[4], sizeof(m->title_en) - 1);
            strncpy(m->title_pt,    cols[5], sizeof(m->title_pt) - 1);
            strncpy(m->sub_en,      cols[6], sizeof(m->sub_en) - 1);
            strncpy(m->sub_pt,      cols[7], sizeof(m->sub_pt) - 1);
            strncpy(m->body_en,     cols[8], sizeof(m->body_en) - 1);
            strncpy(m->body_pt,     cols[9], sizeof(m->body_pt) - 1);
            strncpy(m->sources,     cols[10], sizeof(m->sources) - 1);
            char *p = cols[11];
            while (p && *p && m->game_count < MAX_MUS_GAMES) {
                char *bar = strchr(p, '|');
                if (bar) *bar = '\0';
                int idx = db_find_by_id(p);
                if (idx >= 0) m->game_idx[m->game_count++] = idx;
                p = bar ? bar + 1 : NULL;
            }
        }
        fclose(f);
    }
}

/* Forgiving case- and Portuguese-accent-folding substring matcher for local search */
static void fold_str_ascii(const char *in, char *out, size_t sz) {
    size_t w = 0;
    const unsigned char *p = (const unsigned char *)in;
    while (*p && w + 1 < sz) {
        if (*p < 0x80) {
            out[w++] = (char)tolower(*p++);
        } else if (*p == 0xC3 && p[1]) {
            unsigned char b = p[1];
            char c = ' ';
            if      (b >= 0x80 && b <= 0x85) c = 'a';
            else if (b >= 0xA0 && b <= 0xA5) c = 'a';
            else if (b == 0x87 || b == 0xA7) c = 'c';
            else if (b >= 0x88 && b <= 0x8B) c = 'e';
            else if (b >= 0xA8 && b <= 0xAB) c = 'e';
            else if (b >= 0x8C && b <= 0x8F) c = 'i';
            else if (b >= 0xAC && b <= 0xAF) c = 'i';
            else if (b >= 0x92 && b <= 0x96) c = 'o';
            else if (b >= 0xB2 && b <= 0xB6) c = 'o';
            else if (b >= 0x99 && b <= 0x9C) c = 'u';
            else if (b >= 0xB9 && b <= 0xBC) c = 'u';
            else if (b == 0x91 || b == 0xB1) c = 'n';
            out[w++] = c;
            p += 2;
        } else {
            p++;
        }
    }
    out[w] = '\0';
}

static int db_game_matches_query(const CuratorGame *g, const char *folded_q) {
    if (!folded_q || !*folded_q) return 1;
    char hay[320];
    char raw[320];
    snprintf(raw, sizeof(raw), "%s %s %s %s %s",
             g->title, g->aliases, g->dev, g->genre, g->platform);
    fold_str_ascii(raw, hay, sizeof(hay));
    return strstr(hay, folded_q) != NULL;
}

/* Write standard TreeFrogUI launch file so BOTH physical R36HD (zhijack.sh) AND
 * Mac Studio Emulator (emulator.py) launch the game seamlessly! Also records recent.txt. */
static int db_launch_game(CuratorGame *g) {
    if (!g || !g->available) return 0;
    const char *rom_mnt = db_game_active_path(g);
    if (!rom_mnt || !*rom_mnt || !db_path_exists_local(rom_mnt)) return 0;

    /* Update recent_rank in memory and persist recent.txt */
    for (int i = 0; i < g_game_count; i++)
        if (g_games[i].recent_rank > 0) g_games[i].recent_rank++;
    g->recent_rank = 1;

    const PlatformInfo *pi = db_platform_info(g->platform);
    char launch_path[512];
    snprintf(launch_path, sizeof(launch_path), "%s/cubegm/frogui_launch.txt", SD_ROOT);
    FILE *f = fopen(launch_path, "w");
    if (!f) return 0;

    if (strcmp(g->platform, "ports") == 0) {
        fprintf(f, "standalone\n%s\n", rom_mnt);
    } else {
        fprintf(f, "%s/cubegm/cores/%s\n%s\n", SD_ROOT, pi->core_so, rom_mnt);
    }
    fclose(f);

    /* Update recent.txt (prepend this game, keep up to 20 entries) */
    char rec_path[512], tmp_path[512];
    snprintf(rec_path, sizeof(rec_path), "%s/frogui/recent.txt", SD_ROOT);
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", rec_path);
    FILE *rf = fopen(tmp_path, "w");
    if (rf) {
        fprintf(rf, "/mnt/sdcard/cubegm/cores/%s|%s|%s\n", pi->core_so, g->title, rom_mnt);
        FILE *old = fopen(rec_path, "r");
        if (old) {
            char line[512];
            int kept = 1;
            while (fgets(line, sizeof(line), old) && kept < 20) {
                if (strstr(line, rom_mnt)) continue;
                fputs(line, rf);
                kept++;
            }
            fclose(old);
        }
        fclose(rf);
        rename(tmp_path, rec_path);
    }
    return 1;
}

#endif /* CURATOR_DB_H */
