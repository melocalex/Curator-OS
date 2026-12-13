/*
 * curator_v7_ra.h — Offline-First RetroAchievements Index, Core Selector & UI Helpers (C99 / MIPS32r2)
 *
 * Loads:
 *   1. /mnt/sdcard/frogui/curator/ra_index.bin (CSP1 kind=7, ~51 KiB, sorted by game_idx, O(log N) lookup)
 *   2. /mnt/sdcard/frogui/curator/ra_profile.tsv (strictly non-secret display summary from Mac Studio)
 *   3. /mnt/sdcard/frogui/curator/ra_user_progress.tsv (per-RA-game Casual unlock count)
 *
 * Strict compliance & honesty:
 *   - NEVER stores or reads passwords or session tokens on the handheld.
 *   - NEVER claims a game is ROM-verified from a title hint alone (bit 2 vs bit 8 strictly separated!).
 *   - NEVER claims offline handheld play uploads unlocks directly without Mac Studio sync.
 *   - Keeps RetroAchievements strictly separate from Curator XP, Archivist Ranks, and Museum Milestones.
 */
#ifndef CURATOR_V7_RA_H
#define CURATOR_V7_RA_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "curator_tokens.h"

/* Flags matching tools/build_ra_index.py */
#define RA_FLAG_ORIG_HASH_SET      (1u << 0)  /* Installed Original ROM hash-verified with official RA set */
#define RA_FLAG_PTBR_HASH_SET      (1u << 1)  /* Installed PT-BR ROM hash-verified with official RA set */
#define RA_FLAG_VERIFIED_ROM_SET   (1u << 2)  /* At least one installed ROM is hash-verified with official set */
#define RA_FLAG_R36HD_CORE_OK      (1u << 3)  /* Compatible RA core installed on R36HD */
#define RA_FLAG_STUDIO_CORE_OK     (1u << 4)  /* Compatible RA core supported in Mac Studio */
#define RA_FLAG_NEEDS_CORE_SWITCH  (1u << 5)  /* RA needs switching from fast default core */
#define RA_FLAG_PTBR_NEEDS_ORIG    (1u << 6)  /* Installed PT-BR unsupported, Original IS supported */
#define RA_FLAG_ROM_MISSING_LOCAL  (1u << 7)  /* ROM not yet present in last hash scan */
#define RA_FLAG_CATALOG_HINT_ONLY  (1u << 8)  /* Unverified catalog title hint (ROM not hashed yet!) */
#define RA_FLAG_DIFF_ROM_NEEDED    (1u << 9)  /* Installed ROM hashed, but RA requires a different revision */

typedef struct {
    uint16_t game_idx;
    uint16_t flags;
    uint32_t ra_game_id;
    uint16_t num_achievements;
    uint16_t points;
    uint8_t  ra_console_id;
    uint8_t  core_id;
    uint16_t reserved;
    uint32_t players_total;
} RaIndexRec;

typedef struct {
    uint32_t ra_game_id;
    uint16_t unlocked_casual;
    uint16_t total_ach;
} RaUserProgRec;

#define RA_MAX_USER_PROG 2048

typedef struct {
    int            loaded;
    uint32_t       count;
    RaIndexRec    *recs;
    size_t         mem_bytes;
    int            verified_set_count;

    /* Non-secret account & offline cache summary written by R36HD Studio */
    int            profile_connected;
    char           username[48];
    int            softcore_points;
    int            hardcore_points;
    int            cached_games;
    int            pending_unlocks;
    char           synced_at[32];

    /* Synced per-game Casual unlock progress */
    RaUserProgRec  prog[RA_MAX_USER_PROG];
    int            prog_count;
} RaStore;

static RaStore g_ra;

static uint16_t ra_rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t ra_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void ra_shutdown(void) {
    free(g_ra.recs);
    memset(&g_ra, 0, sizeof(g_ra));
}

static void ra_load_profile_and_progress(const char *sd_root) {
    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/ra_profile.tsv", sd_root);
    FILE *f = fopen(p, "r");
    if (f) {
        char line[160];
        while (fgets(line, sizeof(line), f)) {
            char *nl = strpbrk(line, "\r\n");
            if (nl) *nl = '\0';
            if (strncmp(line, "connected=", 10) == 0) g_ra.profile_connected = atoi(line + 10);
            else if (strncmp(line, "username=", 9) == 0) snprintf(g_ra.username, sizeof(g_ra.username), "%s", line + 9);
            else if (strncmp(line, "softcore_points=", 16) == 0) g_ra.softcore_points = atoi(line + 16);
            else if (strncmp(line, "hardcore_points=", 16) == 0) g_ra.hardcore_points = atoi(line + 16);
            else if (strncmp(line, "cached_games=", 13) == 0) g_ra.cached_games = atoi(line + 13);
            else if (strncmp(line, "pending_unlocks=", 16) == 0) g_ra.pending_unlocks = atoi(line + 16);
            else if (strncmp(line, "synced_at=", 10) == 0) snprintf(g_ra.synced_at, sizeof(g_ra.synced_at), "%s", line + 10);
        }
        fclose(f);
    }

    g_ra.prog_count = 0;
    snprintf(p, sizeof(p), "%s/frogui/curator/ra_user_progress.tsv", sd_root);
    f = fopen(p, "r");
    if (f) {
        char line[128];
        while (fgets(line, sizeof(line), f) && g_ra.prog_count < RA_MAX_USER_PROG) {
            unsigned long rid = 0;
            unsigned uc = 0, ta = 0;
            if (sscanf(line, "%lu\t%u\t%u", &rid, &uc, &ta) == 3 && rid > 0) {
                RaUserProgRec *pr = &g_ra.prog[g_ra.prog_count++];
                pr->ra_game_id = (uint32_t)rid;
                pr->unlocked_casual = (uint16_t)(uc > 65535u ? 65535u : uc);
                pr->total_ach = (uint16_t)(ta > 65535u ? 65535u : ta);
            }
        }
        fclose(f);
    }
}

static int ra_init(const char *sd_root) {
    ra_shutdown();
    if (!sd_root || !sd_root[0]) return 0;

    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/ra_index.bin", sd_root);
    FILE *f = fopen(p, "rb");
    if (!f) {
        ra_load_profile_and_progress(sd_root);
        return 0;
    }

    uint8_t hdr[28];
    if (fread(hdr, 1, 28, f) != 28 || memcmp(hdr, "CSP1", 4) != 0) {
        fclose(f);
        return 0;
    }
    uint16_t kind = ra_rd16(hdr + 6);
    uint32_t count = ra_rd32(hdr + 12);
    if (kind != 7 || count == 0 || count > 20000) {
        fclose(f);
        return 0;
    }

    size_t body_sz = (size_t)count * 20u;
    uint8_t *raw = (uint8_t *)malloc(body_sz);
    if (!raw) { fclose(f); return 0; }
    if (fread(raw, 1, body_sz, f) != body_sz) {
        free(raw);
        fclose(f);
        return 0;
    }
    fclose(f);

    g_ra.recs = (RaIndexRec *)malloc((size_t)count * sizeof(RaIndexRec));
    if (!g_ra.recs) { free(raw); return 0; }

    int verified = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *q = raw + (size_t)i * 20u;
        RaIndexRec *r = &g_ra.recs[i];
        r->game_idx         = ra_rd16(q + 0);
        r->flags            = ra_rd16(q + 2);
        r->ra_game_id       = ra_rd32(q + 4);
        r->num_achievements = ra_rd16(q + 8);
        r->points           = ra_rd16(q + 10);
        r->ra_console_id    = q[12];
        r->core_id          = q[13];
        r->reserved         = ra_rd16(q + 14);
        r->players_total    = ra_rd32(q + 16);
        if (r->flags & RA_FLAG_VERIFIED_ROM_SET) verified++;
    }
    free(raw);

    g_ra.count = count;
    g_ra.verified_set_count = verified;
    g_ra.mem_bytes = (size_t)count * sizeof(RaIndexRec);
    g_ra.loaded = 1;

    ra_load_profile_and_progress(sd_root);
    return 1;
}

/* O(log N) lookup by CDB3 game index */
static const RaIndexRec *ra_lookup_game(int gi) {
    if (!g_ra.loaded || !g_ra.recs || gi < 0 || g_ra.count == 0) return NULL;
    uint32_t lo = 0, hi = g_ra.count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        uint16_t k = g_ra.recs[mid].game_idx;
        if (k == (uint16_t)gi) return &g_ra.recs[mid];
        if (k < (uint16_t)gi) lo = mid + 1u;
        else hi = mid;
    }
    return NULL;
}

static int ra_user_unlocked_count(uint32_t ra_game_id) {
    if (ra_game_id == 0 || g_ra.prog_count <= 0) return -1;
    for (int i = 0; i < g_ra.prog_count; i++) {
        if (g_ra.prog[i].ra_game_id == ra_game_id) return (int)g_ra.prog[i].unlocked_casual;
    }
    return -1;
}

static int ra_has_verified_set(int gi) {
    const RaIndexRec *r = ra_lookup_game(gi);
    return (r && (r->flags & RA_FLAG_VERIFIED_ROM_SET) && r->num_achievements > 0) ? 1 : 0;
}

/* Returns 1 when RA is ON + ra_prefer_orig is ON, Original ROM is RA-verified,
 * and the PT-BR translation is NOT approved on RetroAchievements.
 * RA-approved PT-BR translations (53 titles) and non-RA games still default to PT-BR! */
static int ra_ptbr_blocked_by_ra(int gi) {
    if (!g_prefs.ra_enabled || !g_prefs.ra_prefer_orig) return 0;
    const RaIndexRec *r = ra_lookup_game(gi);
    if (!r) return 0;
    return ((r->flags & RA_FLAG_ORIG_HASH_SET) && !(r->flags & RA_FLAG_PTBR_HASH_SET)) ? 1 : 0;
}

static const char *ra_recommended_core_so(uint8_t core_id) {
    switch (core_id) {
        case 1: return "fceumm_libretro.so";
        case 2: return "snes9x-Z_libretro.so";
        case 3: return "gambatte_libretro.so";
        case 4: return "mgba_libretro.so";
        case 5: return "genesis_plus_gx_libretro.so";
        case 6: return "picodrive_libretro.so";
        case 7: return "mednafen_ngp_libretro.so";
        default: return "";
    }
}

static const char *ra_recommended_core_name(uint8_t core_id) {
    switch (core_id) {
        case 1: return "FCEUmm";
        case 2: return "Snes9x";
        case 3: return "Gambatte";
        case 4: return "mGBA";
        case 5: return "Genesis Plus GX";
        case 6: return "PicoDrive";
        case 7: return "Beetle NeoPop (Studio)";
        default: return "—";
    }
}

static int ra_core_is_ra_capable(const char *core_so) {
    if (!core_so || !core_so[0]) return 0;
    return (strstr(core_so, "fceumm") != NULL ||
            strstr(core_so, "snes9x-Z") != NULL ||
            strstr(core_so, "snes9x_libretro") != NULL ||
            strstr(core_so, "gambatte") != NULL ||
            strstr(core_so, "mgba") != NULL ||
            strstr(core_so, "genesis_plus_gx") != NULL ||
            strstr(core_so, "picodrive") != NULL ||
            strstr(core_so, "mednafen_ngp") != NULL);
}

/* Lookup verified 32-char RA hash on demand from SD ra_hashes.tsv (0 bytes permanent RAM!) */
static int ra_lookup_disk_hash(const char *sd_root, const char *game_id, int want_ptbr, char out_hash[40]) {
    out_hash[0] = '\0';
    if (!sd_root || !game_id || !game_id[0]) return 0;
    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/ra_hashes.tsv", sd_root);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    size_t glen = strlen(game_id);
    char line[256];
    int found = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, game_id, glen) == 0 && line[glen] == '\t') {
            char *h1 = line + glen + 1;
            char *tab = strchr(h1, '\t');
            char *h2 = NULL;
            if (tab) { *tab = '\0'; h2 = tab + 1; }
            char *nl = h2 ? strpbrk(h2, "\r\n") : strpbrk(h1, "\r\n");
            if (nl) *nl = '\0';
            const char *pick = (want_ptbr && h2 && strlen(h2) == 32) ? h2 : h1;
            if (strlen(pick) == 32) {
                snprintf(out_hash, 40, "%s", pick);
                found = 1;
            }
            break;
        }
    }
    fclose(f);
    return found;
}

/* Prepare transparent Libretro RA + Offline Couch Friend AI proxy launch!
 * Engages when:
 *   (A) RA is enabled + verified ROM + RA-capable core + offline patch cached -> Full RA + Couch Friend!
 *   (B) Couch Friend mode > 0 + offline PLE TinyLM present on SD             -> Couch-Only Companion mode!
 * Otherwise returns 0 so direct core launch runs untouched with zero overhead. */
static int ra_prepare_proxy_launch(
    const char *sd_root, int gi, const char *game_id, int active_is_ptbr,
    const char *real_core_mnt, int lang_pt,
    const char *game_title, const char *game_plat, const char *game_hint,
    int next_gi, const char *next_title, const char *next_plat, const char *next_hint,
    char *out_core_mnt, size_t out_cap
) {
    if (!sd_root || !real_core_mnt || !real_core_mnt[0]) return 0;

    char fs_proxy[512];
    snprintf(fs_proxy, sizeof(fs_proxy), "%s/cubegm/cores/curator_ra_proxy_libretro.so", sd_root);
    if (access(fs_proxy, R_OK) != 0) return 0;

    /* 1. Check Full RA eligibility (respects exact ROM hash & core memory capability) */
    int use_ra = 0;
    const RaIndexRec *r = NULL;
    char rhash[40] = "";
    if (g_prefs.ra_enabled) {
        r = ra_lookup_game(gi);
        if (r && (r->flags & RA_FLAG_VERIFIED_ROM_SET) && r->ra_game_id > 0) {
            int variant_ok = active_is_ptbr ? ((r->flags & RA_FLAG_PTBR_HASH_SET) != 0)
                                            : ((r->flags & RA_FLAG_ORIG_HASH_SET) != 0);
            if (variant_ok && ra_core_is_ra_capable(real_core_mnt)) {
                char fs_patch[512];
                snprintf(fs_patch, sizeof(fs_patch), "%s/frogui/curator/ra_cache/%u.json",
                         sd_root, (unsigned)r->ra_game_id);
                if (access(fs_patch, R_OK) == 0 && ra_lookup_disk_hash(sd_root, game_id, active_is_ptbr, rhash)) {
                    use_ra = 1;
                }
            }
        }
    }

    /* 2. Check Offline Couch Friend PLE TinyLM eligibility */
    int use_couch = 0;
    if (g_prefs.couch_friend_mode > 0) {
        char fs_m[512], fs_t[512];
        snprintf(fs_m, sizeof(fs_m), "%s/frogui/curator/curator_couch_llm.bin", sd_root);
        snprintf(fs_t, sizeof(fs_t), "%s/frogui/curator/curator_couch_tok.bin", sd_root);
        if (access(fs_m, R_OK) == 0 && access(fs_t, R_OK) == 0) {
            use_couch = 1;
        }
    }

    if (!use_ra && !use_couch) return 0;

    char cfg_dst[512], cfg_tmp[520];
    snprintf(cfg_dst, sizeof(cfg_dst), "%s/frogui/curator/ra_launch.cfg", sd_root);
    snprintf(cfg_tmp, sizeof(cfg_tmp), "%s.tmp", cfg_dst);
    FILE *f = fopen(cfg_tmp, "w");
    if (!f) return 0;
    fprintf(f, "real_core=%s\n", real_core_mnt);
    if (use_ra && r) {
        fprintf(f, "patch_path=/mnt/sdcard/frogui/curator/ra_cache/%u.json\n", (unsigned)r->ra_game_id);
        fprintf(f, "journal_path=/mnt/sdcard/frogui/curator/ra_pending_awards.tsv\n");
        fprintf(f, "ra_hash=%s\n", rhash);
        fprintf(f, "console_id=%u\n", (unsigned)r->ra_console_id);
        fprintf(f, "ra_game_id=%u\n", (unsigned)r->ra_game_id);
    }
    fprintf(f, "lang=%s\n", lang_pt ? "pt" : "en");
    fprintf(f, "couch_mode=%d\n", use_couch ? g_prefs.couch_friend_mode : 0);
    if (use_couch) {
        fprintf(f, "couch_model=/mnt/sdcard/frogui/curator/curator_couch_llm.bin\n");
        fprintf(f, "couch_tok=/mnt/sdcard/frogui/curator/curator_couch_tok.bin\n");
        if (game_title && game_title[0]) fprintf(f, "game_title=%s\n", game_title);
        if (game_plat  && game_plat[0])  fprintf(f, "game_plat=%s\n",  game_plat);
        if (game_hint  && game_hint[0])  fprintf(f, "game_hint=%s\n",  game_hint);
        fprintf(f, "cur_gi=%d\n", gi);
        if (next_gi >= 0 && next_title && next_title[0]) {
            fprintf(f, "next_gi=%d\n", next_gi);
            fprintf(f, "next_title=%s\n", next_title);
            if (next_plat && next_plat[0]) fprintf(f, "next_plat=%s\n", next_plat);
            if (next_hint && next_hint[0]) fprintf(f, "next_hint=%s\n", next_hint);
            fprintf(f, "next_rec_path=/mnt/sdcard/frogui/curator/couch_next_rec.tsv\n");
        }
    }
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    rename(cfg_tmp, cfg_dst);

    snprintf(out_core_mnt, out_cap, "/mnt/sdcard/cubegm/cores/curator_ra_proxy_libretro.so");
    return 1;
}

/* Format concise, 100% honest status line for Game Details Sobre / Mais */
static void ra_format_game_summary(int gi, int pt, int active_is_ptbr, char *out_title, size_t tcap, char *out_sub, size_t scap) {
    const RaIndexRec *r = ra_lookup_game(gi);
    if (!r || r->ra_game_id == 0) {
        snprintf(out_title, tcap, "%s", pt ? "RetroAchievements: Sem set oficial para esta ROM"
                                           : "RetroAchievements: No official set for this ROM");
        snprintf(out_sub, scap, "%s", pt ? "ROM verificada localmente sem conquistas cadastradas."
                                         : "Local ROM checked with no matching official set.");
        return;
    }

    int unl = ra_user_unlocked_count(r->ra_game_id);

    if (r->flags & RA_FLAG_VERIFIED_ROM_SET) {
        if (unl >= 0) {
            snprintf(out_title, tcap, pt ? "RetroAchievements · %d/%u conquistas (%u pts · Casual)"
                                         : "RetroAchievements · %d/%u achievements (%u pts · Casual)",
                     unl, (unsigned)r->num_achievements, (unsigned)r->points);
        } else {
            snprintf(out_title, tcap, pt ? "RetroAchievements · %u conquistas (%u pts · Casual)"
                                         : "RetroAchievements · %u achievements (%u pts · Casual)",
                     (unsigned)r->num_achievements, (unsigned)r->points);
        }

        if (active_is_ptbr && !(r->flags & RA_FLAG_PTBR_HASH_SET) && (r->flags & RA_FLAG_ORIG_HASH_SET)) {
            snprintf(out_sub, scap, pt ? "Tradução PT-BR sem hash RA · Original verificada (%s) — troque em Mais"
                                       : "PT-BR translation hash unsupported · Original verified (%s) — switch in More",
                     ra_recommended_core_name(r->core_id));
        } else {
            const char *core_lbl = ra_recommended_core_name(r->core_id);
            if (r->flags & RA_FLAG_NEEDS_CORE_SWITCH) {
                snprintf(out_sub, scap, pt ? "ROM verificada (rcheevos) · Core RA: %s · Offline R36HD / Sync Mac Studio"
                                           : "ROM hash verified (rcheevos) · RA Core: %s · R36HD Offline / Mac Studio Sync",
                         core_lbl);
            } else {
                snprintf(out_sub, scap, pt ? "ROM verificada (rcheevos) · Core RA: %s (padrão) · Modo Casual"
                                           : "ROM hash verified (rcheevos) · RA Core: %s (default) · Casual Mode",
                         core_lbl);
            }
        }
    } else if (r->flags & RA_FLAG_DIFF_ROM_NEEDED) {
        snprintf(out_title, tcap, pt ? "RetroAchievements · %u conquistas (outra revisão de ROM)"
                                     : "RetroAchievements · %u achievements (different ROM revision)",
                 (unsigned)r->num_achievements);
        snprintf(out_sub, scap, "%s", pt ? "O hash da ROM instalada difere das revisões aceitas pelo RA."
                                         : "Your installed ROM hash does not match an official RA revision.");
    } else if (r->flags & RA_FLAG_CATALOG_HINT_ONLY) {
        snprintf(out_title, tcap, pt ? "RetroAchievements · %u conquistas (hash pendente)"
                                     : "RetroAchievements · %u achievements (hash pending)",
                 (unsigned)r->num_achievements);
        snprintf(out_sub, scap, "%s", pt ? "Conecte o SD no R36HD Studio para verificar o hash exato desta ROM."
                                         : "Connect SD in R36HD Studio to verify this ROM's exact rcheevos hash.");
    } else {
        snprintf(out_title, tcap, "%s", pt ? "RetroAchievements · Reconhecido (0 conquistas)"
                                           : "RetroAchievements · Recognized (0 achievements)");
        snprintf(out_sub, scap, "%s", pt ? "Jogo cadastrado no RA, ainda sem conjunto oficial publicado."
                                         : "Game exists on RA with no official set published yet.");
    }
}

#endif /* CURATOR_V7_RA_H */
