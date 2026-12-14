/*
 * curator_v7_progression.h — Offline Museum Progression, Curator Ranks,
 * 24 Handcrafted Retro Milestones, 3 Offline Curatorial Missions &
 * 5 Unlockable Collector Palettes (Curator OS v7.1)
 *
 * Design principles:
 *   - 100% offline, deterministic, computed from real SD activity (playtime, finished games,
 *     Discovery Vault gems, Brazilian Memory Vault, Passport stamps, Curator Magazine, Journeys,
 *     Journal notes, Mystery Cartridge reveals, and completed Missions).
 *   - ZERO wall-clock daily streaks (R36HD has no RTC battery!).
 *   - ZERO games or Museum wings ever locked — ranks only unlock optional Collector Palettes & Crests.
 *   - ZERO disk I/O inside render_*(); all state recomputed on load and on player actions.
 */
#ifndef CURATOR_V7_PROGRESSION_H
#define CURATOR_V7_PROGRESSION_H

#define PROG_RANK_COUNT      7
#define PROG_MILESTONE_COUNT 24
#define PROG_MISSION_COUNT   3

typedef struct {
    int         min_xp;
    const char *en;
    const char *pt;
    const char *reward_en;
    const char *reward_pt;
} ProgRankDef;

static const ProgRankDef g_prog_ranks[PROG_RANK_COUNT] = {
    {    0, "Visitor",             "Visitante",             "5 Core Palettes",                "5 Paletas Base" },
    {  100, "Cartridge Hunter",    "Caçador de Cartuchos",  "Famicom Crimson & Gold Theme",   "Tema Famicom Carmesim & Ouro" },
    {  250, "Rental Shop Regular", "Cliente da Locadora",   "Super Famicom 4-Color Theme",    "Tema Super Famicom 4-Cores" },
    {  500, "Field Historian",     "Historiador de Campo",  "Mega Drive Midnight Brass Theme","Tema Mega Drive Latão Noturno" },
    {  850, "Senior Archivist",    "Arquivista Sênior",     "TecToy Brazil Edition Theme",    "Tema TecToy Edição Brasil" },
    { 1300, "Museum Director",     "Diretor do Museu",      "Museum Emerald & Brass Theme",   "Tema Museu Esmeralda & Latão" },
    { 2000, "Living Legend",       "Lenda Viva",            "Master Archivist Crest",         "Brasão Mestre Arquivista" },
};

typedef struct {
    const char *title_en;
    const char *title_pt;
    const char *desc_en;
    const char *desc_pt;
    int         target;
} ProgMilestoneDef;

static const ProgMilestoneDef g_prog_milestone_defs[PROG_MILESTONE_COUNT] = {
    { "First Cartridge",       "Primeiro Cartucho",      "Play your first game",                 "Jogue seu primeiro título",            1 },
    { "Weekend Explorer",      "Explorador de FDS",      "Play 5 different games",               "Jogue 5 títulos diferentes",           5 },
    { "Arcade Regular",        "Frequentador do Fliper", "Play 15 different games",              "Jogue 15 títulos diferentes",         15 },
    { "First Credits Rolled",  "Primeiros Créditos",     "Mark 1 game as Finished",              "Marque 1 jogo como Finalizado",        1 },
    { "Veteran Finisher",      "Veterano dos Finais",    "Mark 5 games as Finished",             "Marque 5 jogos como Finalizados",      5 },
    { "Vault Diver",           "Mergulho no Cofre",      "Play 1 Discovery Vault game",          "Jogue 1 título do Cofre de Pérolas",   1 },
    { "Hidden Gem Hunter",     "Caçador de Pérolas",     "Play 5 Discovery Vault games",         "Jogue 5 títulos do Cofre",             5 },
    { "True Connoisseur",      "Verdadeiro Curador",     "Play 10 Discovery Vault games",        "Jogue 10 títulos do Cofre",           10 },
    { "Certified Taste",       "Gosto Certificado",      "Play 3 Certified Hidden Gems",         "Jogue 3 Pérolas Certificadas",         3 },
    { "Friday Rental Night",   "Sexta na Locadora",      "Play 3 Brazilian Memory games",        "Jogue 3 Memórias do Brasil",           3 },
    { "Child of TecToy",       "Filho da TecToy",        "Play 3 Master System games",           "Jogue 3 clássicos de Master System",   3 },
    { "Time Traveler",         "Viajante do Tempo",      "Play 1980s, 1990s & 2000s games",      "Jogue títulos dos anos 80, 90 e 2000", 3 },
    { "Console Collector",     "Colecionador Multi",     "Play across 5 consoles",               "Jogue em 5 consoles diferentes",       5 },
    { "Hardware Historian",    "Historiador de Hardware","Play across 8 consoles",               "Jogue em 8 consoles diferentes",       8 },
    { "Mystery Gambler",       "Aposta no Escuro",       "Play a Mystery Cartridge reveal",      "Jogue um Cartucho Misterioso",         1 },
    { "Blind Faith",           "Fé no Curador",          "Play 3 Mystery Cartridge reveals",     "Jogue 3 Cartuchos Misteriosos",        3 },
    { "Cover to Cover",        "Capa a Capa",            "Finish 1 Curator Magazine essay",      "Leia 1 ensaio da Revista até o fim",   1 },
    { "Avid Reader",           "Leitor Assíduo",         "Finish 5 Curator Magazine essays",     "Leia 5 ensaios da Revista",            5 },
    { "Guided Tourist",        "Turista Guiado",         "Complete 1 Curator Journey stop",      "Conclua 1 parada de Jornada",          1 },
    { "Journey Master",        "Mestre das Jornadas",    "Complete 5 Curator Journey stops",     "Conclua 5 paradas de Jornadas",        5 },
    { "The Critic",            "O Crítico",              "Rate or note 3 games in Journal",      "Avalie ou anote 3 jogos no Diário",    3 },
    { "Dedicated Player",      "Jogador Dedicado",       "Log 60+ minutes of real playtime",     "Acumule 60+ minutos de jogo real",    60 },
    { "Marathon Historian",    "Maratonista Retrô",      "Log 5+ hours of real playtime",        "Acumule 5+ horas de jogo real",      300 },
    { "Mission Achiever",      "Cumpridor de Missões",   "Complete 3 Curatorial Missions",       "Conclua 3 Missões Curatoriais",        3 },
};

typedef enum {
    PMISS_VAULT_GAME = 0,
    PMISS_BRAZIL_GAME = 1,
    PMISS_MAGAZINE_OR_MYSTERY = 2
} ProgMissionKind;

typedef struct {
    ProgMissionKind kind;
    int             target_idx;  /* game_idx for GAME missions, exhibit_idx for MAGAZINE, -1 for MYSTERY */
    int             completed;
    char            title_en[88];
    char            title_pt[88];
    char            sub_en[88];
    char            sub_pt[88];
} ProgMission;

typedef struct {
    /* Persisted counters */
    int      mystery_launches;
    int      missions_completed;
    uint32_t mission_seed, mission_week;
    int      seen_rank;
    uint32_t seen_milestones_mask;

    /* Live recomputed totals */
    int      total_xp;
    int      rank_idx;           /* 0 .. PROG_RANK_COUNT - 1 */
    int      next_rank_xp;       /* 0 if max rank */
    int      rank_floor_xp;
    uint32_t milestones_mask;
    int      milestones_earned;
    int      milestone_prog[PROG_MILESTONE_COUNT];
    int      collector_unlocked; /* 0..5 unlockable collector palettes */

    /* Active 3 offline Curatorial Missions */
    ProgMission missions[PROG_MISSION_COUNT];
    int      loaded;
} CuratorProgression;

static CuratorProgression g_prog;
static int g_prog_ui_sel = 0;    /* Tab 3 focus: 0..2 = Missions, 3 = Milestones scroll mode */
static int g_prog_ms_scroll = 0; /* Milestones scroll offset in px */
static int g_prog_ms_max_px = 0;

/* Collector Palette Unlock Rule (indices 0..4 always unlocked; 5..9 unlock at Ranks 2..6!) */
static inline int prog_palette_req_rank(int accent_idx) {
    if (accent_idx < 5) return 0; /* Rank 1 (0-based 0) */
    int req = accent_idx - 4;     /* 5->1 (Rank 2), 6->2 (Rank 3), ..., 9->5 (Rank 6) */
    return (req < PROG_RANK_COUNT) ? req : (PROG_RANK_COUNT - 1);
}

static inline int prog_palette_unlocked(int accent_idx) {
    if (accent_idx < 5) return 1;
    return g_prog.rank_idx >= prog_palette_req_rank(accent_idx);
}

static const char *prog_palette_name(int accent_idx, int pt) {
    switch (accent_idx) {
        case ACCENT_TEAL:           return T(STR_ACCENT_TEAL);
        case ACCENT_PURPLE:         return T(STR_ACCENT_PURPLE);
        case ACCENT_SFC:            return T(STR_ACCENT_SFC);
        case ACCENT_MEGA:           return T(STR_ACCENT_MEGA);
        case ACCENT_DMG:            return T(STR_ACCENT_DMG);
        case ACCENT_FAMICOM:        return pt ? "Famicom Carmesim & Ouro" : "Famicom Crimson & Gold";
        case ACCENT_SFC_PASTEL:     return pt ? "Super Famicom 4-Cores"   : "Super Famicom 4-Color";
        case ACCENT_MD_BRASS:       return pt ? "Mega Drive Latão"        : "Mega Drive Midnight Brass";
        case ACCENT_TECTOY:         return pt ? "TecToy Edição Brasil"    : "TecToy Brazil Edition";
        case ACCENT_MUSEUM_EMERALD: return pt ? "Museu Esmeralda & Latão" : "Museum Emerald & Brass";
        default:                    return T(STR_ACCENT_TEAL);
    }
}

static void prog_save(const char *sd_root) {
    if (!sd_root || !*sd_root) return;
    char dst[512], tmp[520];
    snprintf(dst, sizeof(dst), "%s/frogui/curator/user_progression.tsv", sd_root);
    snprintf(tmp, sizeof(tmp), "%s.tmp", dst);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "#v1\n");
    fprintf(f, "mystery_launches\t%d\n", g_prog.mystery_launches);
    fprintf(f, "missions_completed\t%d\n", g_prog.missions_completed);
    fprintf(f, "mission_seed\t%u\n", (unsigned)g_prog.mission_seed);
    fprintf(f, "mission_week\t%u\n", (unsigned)g_prog.mission_week);
    /* A title can be played between two frontend processes. Preserve the
       offered targets by stable ID so the next boot can award the mission. */
    for (int i = 0; i < PROG_MISSION_COUNT; i++) {
        int target = g_prog.missions[i].target_idx;
        if (target < 0) continue;
        const char *id = i == 2 ? c3_str(g_cdb3.exhibits[target].id_str) : gm_id(target);
        fprintf(f, "target%d\t%s\n", i, id);
    }
    fprintf(f, "seen_rank\t%d\n", g_prog.seen_rank);
    fprintf(f, "seen_milestones_mask\t%u\n", (unsigned)g_prog.seen_milestones_mask);
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    rename(tmp, dst);
}

static int prog_restored;
static void prog_load(const char *sd_root) {
    memset(&g_prog, 0, sizeof(g_prog));
    prog_restored = 0;
    for (int i = 0; i < PROG_MISSION_COUNT; i++) g_prog.missions[i].target_idx = -1;
    g_prog.mission_seed = 701u;
    if (!sd_root || !*sd_root) { g_prog.loaded = 1; return; }
    char path[512];
    snprintf(path, sizeof(path), "%s/frogui/curator/user_progression.tsv", sd_root);
    FILE *f = fopen(path, "r");
    if (!f) { g_prog.loaded = 1; return; }
    char line[160];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        char *tab = strchr(line, '\t');
        if (!tab) continue;
        *tab = '\0';
        if (!strncmp(line, "target", 6) && strlen(line) == 7 && line[6] >= '0' && line[6] <= '2') {
            int i = line[6] - '0';
            ProgMission *m = &g_prog.missions[i];
            char *id = tab + 1;
            id[strcspn(id, "\r\n")] = 0;
            m->kind = i == 0 ? PMISS_VAULT_GAME : i == 1 ? PMISS_BRAZIL_GAME : PMISS_MAGAZINE_OR_MYSTERY;
            if (i != 2) m->target_idx = cdb3_find_id(id);
            else for (uint32_t e = 0; e < g_cdb3.exhibit_count; e++)
                if (!strcmp(id, c3_str(g_cdb3.exhibits[e].id_str))) { m->target_idx = (int)e; break; }
            prog_restored = 1;
            continue;
        }
        unsigned long v = strtoul(tab + 1, NULL, 10);
        if (!strcmp(line, "mission_week")) g_prog.mission_week = (uint32_t)v;
        if      (strcmp(line, "mystery_launches") == 0)     g_prog.mystery_launches = (int)v;
        else if (strcmp(line, "missions_completed") == 0)   g_prog.missions_completed = (int)v;
        else if (strcmp(line, "mission_seed") == 0)         g_prog.mission_seed = (uint32_t)(v ? v : 701u);
        else if (strcmp(line, "seen_rank") == 0)            g_prog.seen_rank = (int)v;
        else if (strcmp(line, "seen_milestones_mask") == 0) g_prog.seen_milestones_mask = (uint32_t)v;
    }
    fclose(f);
    g_prog.loaded = 1;
}

static void prog_build_missions(void) {
    uint32_t seed = g_prog.mission_seed ? g_prog.mission_seed : 701u;

    /* Slot 0: Unplayed Certified Hidden Gem from Discovery Vault */
    {
        ProgMission *m = &g_prog.missions[0];
        memset(m, 0, sizeof(*m));
        m->kind = PMISS_VAULT_GAME;
        m->target_idx = -1;
        int rcnt = v6_disc_radar_count();
        int picked_gi = -1;
        for (int pass = 0; pass < 2 && picked_gi < 0; pass++) {
            for (int k = 0; k < rcnt; k++) {
                int idx = (int)((seed * 17u + (uint32_t)k) % (uint32_t)(rcnt > 0 ? rcnt : 1));
                const V6RadarItem *ri = v6_disc_radar_get(idx);
                if (!ri || ri->game_idx >= (uint16_t)gm_count()) continue;
                int gi = (int)ri->game_idx;
                if (!gm_avail(gi) || gm_hidden(gi)) continue;
                if (pass == 0 && (ri->cat_mask & 1) == 0) continue;
                if (gm_is_played_for_stamp(gi)) continue;
                picked_gi = gi;
                break;
            }
        }
        m->target_idx = picked_gi;
        if (picked_gi >= 0) {
            snprintf(m->title_en, sizeof(m->title_en), "Discover: %s", gm_title(picked_gi));
            snprintf(m->title_pt, sizeof(m->title_pt), "Descubra: %s", gm_title(picked_gi));
            snprintf(m->sub_en, sizeof(m->sub_en), "Certified Gem (%s) · +35 XP", gm_plat_name(picked_gi));
            snprintf(m->sub_pt, sizeof(m->sub_pt), "Pérola Certificada (%s) · +35 XP", gm_plat_name(picked_gi));
        } else {
            snprintf(m->title_en, sizeof(m->title_en), "Explore the Discovery Vault");
            snprintf(m->title_pt, sizeof(m->title_pt), "Explore o Cofre de Pérolas");
            snprintf(m->sub_en, sizeof(m->sub_en), "Play any unplayed hidden gem · +35 XP");
            snprintf(m->sub_pt, sizeof(m->sub_pt), "Jogue qualquer pérola ainda não jogada · +35 XP");
        }
    }

    /* Slot 1: Unplayed Brazilian Memory Vault classic */
    {
        ProgMission *m = &g_prog.missions[1];
        memset(m, 0, sizeof(*m));
        m->kind = PMISS_BRAZIL_GAME;
        m->target_idx = -1;
        int bcnt = v6_disc_brazil_count();
        int picked_gi = -1;
        for (int k = 0; k < bcnt; k++) {
            int idx = (int)((seed * 13u + (uint32_t)k + 3u) % (uint32_t)(bcnt > 0 ? bcnt : 1));
            const V6BrazilItem *bi = v6_disc_brazil_get(idx);
            if (!bi || bi->game_idx >= (uint16_t)gm_count()) continue;
            int gi = (int)bi->game_idx;
            if (!gm_avail(gi) || gm_hidden(gi) || gm_is_played_for_stamp(gi) || gi == g_prog.missions[0].target_idx) continue;
            picked_gi = gi;
            break;
        }
        m->target_idx = picked_gi;
        if (picked_gi >= 0) {
            snprintf(m->title_en, sizeof(m->title_en), "Brazil Classic: %s", gm_title(picked_gi));
            snprintf(m->title_pt, sizeof(m->title_pt), "Clássico BR: %s", gm_title(picked_gi));
            snprintf(m->sub_en, sizeof(m->sub_en), "Brazilian Memory Vault (%s) · +35 XP", gm_plat_name(picked_gi));
            snprintf(m->sub_pt, sizeof(m->sub_pt), "Memórias do Brasil (%s) · +35 XP", gm_plat_name(picked_gi));
        } else {
            snprintf(m->title_en, sizeof(m->title_en), "Visit Brazilian Memory Vault");
            snprintf(m->title_pt, sizeof(m->title_pt), "Visite Memórias do Brasil");
            snprintf(m->sub_en, sizeof(m->sub_en), "Play any TecToy or rental classic · +35 XP");
            snprintf(m->sub_pt, sizeof(m->sub_pt), "Jogue um clássico TecToy ou de locadora · +35 XP");
        }
    }

    /* Slot 2: Unread Curator Magazine Essay OR Mystery Cartridge */
    {
        ProgMission *m = &g_prog.missions[2];
        memset(m, 0, sizeof(*m));
        m->kind = PMISS_MAGAZINE_OR_MYSTERY;
        m->target_idx = -1;
        if ((seed & 1u) && g_cdb3.loaded && g_cdb3.exhibit_count > 0) {
            uint32_t ecnt = g_cdb3.exhibit_count;
            int picked_ei = -1;
            for (uint32_t k = 0; k < ecnt; k++) {
                uint32_t ei = (seed * 11u + k) % ecnt;
                const char *eid = c3_str(g_cdb3.exhibits[ei].id_str);
                const UserReadingEntry *ur = user_reading_find(eid, 0);
                if (ur && ur->completed) continue;
                picked_ei = (int)ei;
                break;
            }
            if (picked_ei >= 0) {
                m->target_idx = picked_ei;
                const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[picked_ei];
                snprintf(m->title_en, sizeof(m->title_en), "Read Essay: %s", c3_str(ex->title_en_str));
                snprintf(m->title_pt, sizeof(m->title_pt), "Leia o Ensaio: %s", c3_str(ex->title_pt_str));
                snprintf(m->sub_en, sizeof(m->sub_en), "Curator Magazine · +35 XP");
                snprintf(m->sub_pt, sizeof(m->sub_pt), "Revista do Curador · +35 XP");
            }
        }
        if (m->target_idx < 0) {
            snprintf(m->title_en, sizeof(m->title_en), "Spin & Play Mystery Cartridge");
            snprintf(m->title_pt, sizeof(m->title_pt), "Gire & Jogue Cartucho Misterioso");
            snprintf(m->sub_en, sizeof(m->sub_en), "Reveal by clues and launch it · +35 XP");
            snprintf(m->sub_pt, sizeof(m->sub_pt), "Revele pelas pistas e jogue · +35 XP");
        }
    }
}

static void prog_reroll_missions(void) {
    g_prog.mission_seed = g_prog.mission_seed * 1664525u + 1013904223u;
    if (g_prog.mission_seed == 0) g_prog.mission_seed = 701u;
    prog_build_missions();
    prog_save(SD_ROOT);
}

static void prog_recompute(int allow_toast) {
    if (!g_cdb3.loaded) return;
    if (!g_prog.loaded) prog_load(SD_ROOT);

    /* First check if any currently active target mission was just completed! */
    int mission_just_done = 0;
    if (prog_restored || g_prog.missions[0].title_en[0]) {
        for (int k = 0; k < PROG_MISSION_COUNT; k++) {
            ProgMission *m = &g_prog.missions[k];
            if (m->kind == PMISS_VAULT_GAME || m->kind == PMISS_BRAZIL_GAME) {
                if (m->target_idx >= 0 && gm_is_played_for_stamp(m->target_idx)) {
                    g_prog.missions_completed++;
                    mission_just_done = 1;
                }
            } else if (m->kind == PMISS_MAGAZINE_OR_MYSTERY && m->target_idx >= 0 &&
                       (uint32_t)m->target_idx < g_cdb3.exhibit_count) {
                const char *eid = c3_str(g_cdb3.exhibits[m->target_idx].id_str);
                const UserReadingEntry *ur = user_reading_find(eid, 0);
                if (ur && ur->completed) {
                    g_prog.missions_completed++;
                    mission_just_done = 1;
                }
            }
        }
        if (mission_just_done) {
            g_prog.mission_seed = g_prog.mission_seed * 1664525u + 1013904223u;
        }
    }
    /* ISO weeks keep a Sunday/Monday boundary through the new year.
       With an invalid clock retain the current picks and manual reroll. */
    int refresh = !g_prog.missions[0].title_en[0] && !prog_restored;
    prog_restored = 0;
    struct tm local;
    char iso[12];
    if (curator_clock_is_valid(&local) && strftime(iso, sizeof(iso), "%G%V", &local) == 6) {
        uint32_t week = (uint32_t)strtoul(iso, NULL, 10);
        if (week != g_prog.mission_week) {
            g_prog.mission_week = week;
            g_prog.mission_seed = week * 2654435761u;
            refresh = 1;
        }
    }
    prog_build_missions();

    /* Scan real SD activity across catalog */
    int n = gm_count();
    int played_cnt = 0, finished_cnt = 0, vault_played = 0, cert_played = 0, br_played = 0, sms_played = 0;
    int noted_cnt = 0;
    uint32_t total_sec = 0;
    int con_seen[MAX_PLATFORMS];
    memset(con_seen, 0, sizeof(con_seen));
    int era_seen[3] = { 0, 0, 0 };

    for (int i = 0; i < n; i++) {
        uint32_t pt_s = gm_playtime(i);
        total_sec += pt_s;
        int fin = (gm_status(i) == USTATUS_FINISHED);
        if (fin) finished_cnt++;
        const JournalEntry *je = journal_get(gm_id(i), 0);
        if (je && (je->stars > 0 || je->note[0])) noted_cnt++;

        if (gm_is_played_for_stamp(i)) {
            played_cnt++;
            int pi = gm_plat_idx(i);
            if (pi >= 0 && pi < MAX_PLATFORMS) con_seen[pi] = 1;
            if (strcmp(gm_plat_id(i), "SMS") == 0) sms_played++;
            int yr = gm_year(i);
            if (yr >= 1980 && yr <= 1989) era_seen[0] = 1;
            else if (yr >= 1990 && yr <= 1999) era_seen[1] = 1;
            else if (yr >= 2000 && yr <= 2009) era_seen[2] = 1;

            const V6RadarItem *ri = v6_disc_radar_find_game(i);
            if (ri) {
                vault_played++;
                if (ri->cat_mask & 1) cert_played++;
            }
            const V6GameDisc *gd = v6_disc_for_game(i);
            if (gd && gd->br_conf >= 2) br_played++;
        }
    }

    int con_cnt = 0;
    for (int p = 0; p < MAX_PLATFORMS; p++) if (con_seen[p]) con_cnt++;
    int era_cnt = era_seen[0] + era_seen[1] + era_seen[2];

    int essays_done = 0;
    for (int i = 0; i < g_user_reading_count; i++) {
        if (g_user_reading[i].completed) essays_done++;
    }
    int jstops_done = 0;
    for (int i = 0; i < g_user_journey_count; i++) {
        if (g_user_journeys[i].step_state >= JSTEP_PLAYED) jstops_done++;
    }
    PassportSummary ps;
    user_passport_summary(&ps);

    int total_mins = (int)(total_sec / 60u);
    if (g_total_playtime_secs / 60u > (uint32_t)total_mins) total_mins = (int)(g_total_playtime_secs / 60u);

    /* Real XP formula (100% deterministic from genuine exploration & play!) */
    int xp = played_cnt * 10
           + finished_cnt * 50
           + vault_played * 25
           + br_played * 20
           + ps.total_earned * 30
           + essays_done * 15
           + jstops_done * 40
           + noted_cnt * 10
           + g_prog.mystery_launches * 20
           + g_prog.missions_completed * 35;

    g_prog.total_xp = xp;
    int rk = 0;
    for (int r = 0; r < PROG_RANK_COUNT; r++) {
        if (xp >= g_prog_ranks[r].min_xp) rk = r;
    }
    g_prog.rank_idx = rk;
    g_prog.rank_floor_xp = g_prog_ranks[rk].min_xp;
    g_prog.next_rank_xp = (rk + 1 < PROG_RANK_COUNT) ? g_prog_ranks[rk + 1].min_xp : 0;
    g_prog.collector_unlocked = (rk >= 5) ? 5 : rk;

    /* Evaluate all 24 Handcrafted Museum Milestones */
    int prog_vals[PROG_MILESTONE_COUNT] = {
        played_cnt, played_cnt, played_cnt,
        finished_cnt, finished_cnt,
        vault_played, vault_played, vault_played, cert_played,
        br_played, sms_played,
        era_cnt, con_cnt, con_cnt,
        g_prog.mystery_launches, g_prog.mystery_launches,
        essays_done, essays_done,
        jstops_done, jstops_done,
        noted_cnt, total_mins, total_mins,
        g_prog.missions_completed
    };

    uint32_t mask = 0;
    int earned = 0;
    for (int i = 0; i < PROG_MILESTONE_COUNT; i++) {
        g_prog.milestone_prog[i] = prog_vals[i];
        if (prog_vals[i] >= g_prog_milestone_defs[i].target) {
            mask |= (1u << i);
            earned++;
        }
    }
    g_prog.milestones_mask = mask;
    g_prog.milestones_earned = earned;

    int dirty = mission_just_done || refresh;
    int pt = (g_prefs.language == LANG_PT);
    if (allow_toast) {
        if (rk > g_prog.seen_rank) {
            char tb[120];
            snprintf(tb, sizeof(tb), pt ? "◆ Novo Nível: %s! (%s)" : "◆ Rank Up: %s! (%s)",
                     pt ? g_prog_ranks[rk].pt : g_prog_ranks[rk].en,
                     pt ? g_prog_ranks[rk].reward_pt : g_prog_ranks[rk].reward_en);
            show_toast(tb);
            curator_sfx(CSFX_REWARD, g_prefs.ui_sounds);
            g_prog.seen_rank = rk;
            dirty = 1;
        } else if ((mask & ~g_prog.seen_milestones_mask) != 0) {
            uint32_t newly = mask & ~g_prog.seen_milestones_mask;
            for (int i = 0; i < PROG_MILESTONE_COUNT; i++) {
                if (newly & (1u << i)) {
                    char tb[120];
                    snprintf(tb, sizeof(tb), pt ? "◆ Conquista: %s" : "◆ Milestone: %s",
                             pt ? g_prog_milestone_defs[i].title_pt : g_prog_milestone_defs[i].title_en);
                    show_toast(tb);
                    curator_sfx(CSFX_REWARD, g_prefs.ui_sounds);
                    break;
                }
            }
            g_prog.seen_milestones_mask |= mask;
            dirty = 1;
        } else if (mission_just_done) {
            show_toast(pt ? "◆ Missão Curatorial concluída! (+35 XP)" : "◆ Curatorial Mission complete! (+35 XP)");
        }
    } else {
        /* Cold boot baseline: record already-earned state silently without spamming toasts */
        if (rk > g_prog.seen_rank) { g_prog.seen_rank = rk; dirty = 1; }
        if ((mask & ~g_prog.seen_milestones_mask) != 0) { g_prog.seen_milestones_mask |= mask; dirty = 1; }
    }
    if (dirty) prog_save(SD_ROOT);
}

static void prog_on_mystery_launch(void) {
    g_prog.mystery_launches++;
    /* If Slot 2 is currently the Mystery Cartridge mission, award completion too! */
    if (g_prog.missions[2].kind == PMISS_MAGAZINE_OR_MYSTERY && g_prog.missions[2].target_idx < 0) {
        g_prog.missions_completed++;
        g_prog.mission_seed = g_prog.mission_seed * 1664525u + 1013904223u;
    }
    prog_save(SD_ROOT);
    prog_recompute(1);
}

#endif /* CURATOR_V7_PROGRESSION_H */
