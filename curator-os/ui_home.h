/*
 * curator_v5_home.h — Vertical Discovery Home Feed + 80+ Discover Series Registry
 * + Random Bottom-Bar Discover Button + Console Cover Mosaics (Curator OS v5.0)
 *
 * 100% powered by CDB3 compact resident index (0.75 MiB) & non-blocking .r565 art manager
 * (ZERO file I/O inside render_home(), ZERO legacy 33 MiB CuratorGame array!).
 */
#ifndef CURATOR_V5_HOME_H
#define CURATOR_V5_HOME_H

typedef enum {
    HROW_HERO = 0,
    HROW_VAULT_PORTALS,
    HROW_AI_NEXT,
    HROW_GAME_SHELF,
    HROW_SPOTLIGHT,
    HROW_SERIES_SHELF,
    HROW_MUSEUM_SHELF,
    HROW_QUICKPICK,
    HROW_JOURNEY_SHELF,
    HROW_END_CTA
} HomeRowKind;

#define HOME_MAX_ROWS  15
#define HOME_MAX_ITEMS 14

typedef struct {
    HomeRowKind kind;
    char        title_en[80];
    char        title_pt[80];
    int         items[HOME_MAX_ITEMS];
    char        sub[HOME_MAX_ITEMS][64];
    int         count;
    int         spotlight_gi;
    int         height;
} HomeRow;

static HomeRow g_home_rows[HOME_MAX_ROWS];
static int     g_home_row_cnt = 0;
static int     g_home_row_sel[HOME_MAX_ROWS];
static int     g_home_scroll_y = 0;
static int     g_home_dirty = 1;
static int     g_home_session_seed = 0;

/* Shared 80+ Discover Series Registry (built from compact CDB3 index — dynamic per-series capacity!) */
#define MAX_SERIES_CATALOG 96
typedef struct {
    char name[64];
    int  games[64];
    int  count;
    int  total_matching; /* true total even if > 64 */
    int  year_min;
    int  year_max;
    const SeriesTheme *theme;
} SeriesBucket;

static SeriesBucket g_series_list[MAX_SERIES_CATALOG];
static int          g_series_count = 0;
static int          g_random_series_idx = 0;

static int pick_random_series(int avoid_idx) {
    if (g_series_count <= 1) return 0;
    static unsigned s_rng = 0;
    static int s_recent[16];
    static int s_recent_n = 0;
    if (s_rng == 0) {
        s_rng = (unsigned)time(NULL) ^ (unsigned)(g_home_session_seed * 2654435761u) ^ 0xA53C91u;
        for (int i = 0; i < 16; i++) s_recent[i] = -1;
    }
    if (avoid_idx >= 0) {
        s_recent[s_recent_n % 16] = avoid_idx;
        s_recent_n++;
    }
    int hist_lim = g_series_count > 20 ? 16 : (g_series_count / 2);
    int cand = 0;
    for (int tries = 0; tries < 48; tries++) {
        s_rng = s_rng * 1664525u + 1013904223u;
        /* Favor bespoke handcrafted franchises (first 56) ~85% of the time */
        int pool = (tries < 28 && g_series_count > 48) ? 56 : g_series_count;
        if (pool > g_series_count) pool = g_series_count;
        cand = (int)((s_rng >> 8) % (unsigned)pool);
        if (cand == avoid_idx) continue;
        /* Skip licensed kids/sports filler in the signature R2 footer discovery pill */
        const char *sn = g_series_list[cand].name;
        if (strcasestr(sn, "spongebob") || strcasestr(sn, "barbie") || strcasestr(sn, "fifa") ||
            strcasestr(sn, "madden") || strcasestr(sn, "power rangers") || strcasestr(sn, "scooby") ||
            strcasestr(sn, "harry potter") || strcasestr(sn, "yu-gi-oh")) continue;
        int seen = 0;
        for (int h = 0; h < hist_lim; h++) {
            if (s_recent[h] == cand) { seen = 1; break; }
        }
        if (!seen) break;
    }
    s_recent[s_recent_n % 16] = cand;
    s_recent_n++;
    return cand;
}

static int game_prestige_tier(int gi) {
    if (gi < 0 || gi >= gm_count()) return 0;
    if (gm_is_masterpiece(gi)) return 2;
    if (gm_is_classic(gi) || gm_is_gem(gi)) return 1;
    return 0;
}

/* Word-boundary case-insensitive substring match (fixes "Mana" matching "Manager", "Pok" matching "Poker"!) */
static int word_match_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !*needle) return 0;
    size_t nlen = strlen(needle);
    const char *p = hay;
    while ((p = strcasestr(p, needle)) != NULL) {
        int left_ok  = (p == hay) || !isalnum((unsigned char)p[-1]);
        int right_ok = (p[nlen] == '\0') || !isalnum((unsigned char)p[nlen]);
        /* Allow plurals/possessives like "Mario's" or "Pokemon" with accented e */
        if (left_ok && (right_ok || p[nlen] == '\'')) return 1;
        p++;
    }
    return 0;
}

static int series_theme_matches_game(const SeriesTheme *th, const char *ser, const char *ttl) {
    /* Explicit false-positive exclusions caught by v5.0 audit */
    if (strcasecmp(th->key, "Sonic") == 0 && (strcasestr(ttl, "Sonic Blast Man") || strcasestr(ttl, "Supersonic"))) return 0;
    if (strcasecmp(th->key, "Super Mario") == 0 && (strcasestr(ttl, "Mario Andretti") || strcasestr(ttl, "Mario Lemieux"))) return 0;
    if (strcasecmp(th->key, "Pokemon") == 0 && (strcasestr(ttl, "Poker") || strcasestr(ttl, "Apokolips"))) return 0;
    if (strcasecmp(th->key, "Mana") == 0 && strcasestr(ttl, "Manager")) return 0;

    if (ser[0] && word_match_ci(ser, th->key)) return 1;
    if (word_match_ci(ttl, th->key)) return 1;
    if (th->alt_key && strlen(th->alt_key) >= 4) {
        if (ser[0] && word_match_ci(ser, th->alt_key)) return 1;
        if (word_match_ci(ttl, th->alt_key)) return 1;
    } else if (strcasecmp(th->key, "Pokemon") == 0) {
        if (strcasestr(ttl, "Pokémon") || strcasestr(ttl, "Pokemon")) return 1;
    }
    if (strcmp(th->key, "Super Mario") == 0 && strcasestr(ttl, "Yoshi's Island")) return 1;
    return 0;
}

static void build_series_catalog(void) {
    g_series_count = 0;
    int n = gm_count();
    /* 1. Seed all 56 handcrafted themed series first using word-boundary matching */
    for (int t = 0; t < SERIES_THEME_COUNT && g_series_count < MAX_SERIES_CATALOG; t++) {
        const SeriesTheme *th = &g_series_themes[t];
        SeriesBucket b;
        memset(&b, 0, sizeof(b));
        strncpy(b.name, th->name_en, sizeof(b.name) - 1);
        b.theme = th;
        b.year_min = 9999; b.year_max = 0;
        for (int i = 0; i < n; i++) {
            if (gm_hidden(i)) continue;
            if (series_theme_matches_game(th, gm_series(i), gm_title(i))) {
                b.total_matching++;
                if (b.count < 64) b.games[b.count++] = i;
                int y = gm_year(i);
                if (y > 0 && y < b.year_min) b.year_min = y;
                if (y > b.year_max) b.year_max = y;
            }
        }
        if (b.count >= 1) {
            for (int a = 0; a < b.count - 1; a++) {
                for (int c = a + 1; c < b.count; c++) {
                    int ya = gm_year(b.games[a]) ? gm_year(b.games[a]) : 9999;
                    int yc = gm_year(b.games[c]) ? gm_year(b.games[c]) : 9999;
                    if (yc < ya || (yc == ya && strcasecmp(gm_title(b.games[c]), gm_title(b.games[a])) < 0)) {
                        int tmp = b.games[a]; b.games[a] = b.games[c]; b.games[c] = tmp;
                    }
                }
            }
            g_series_list[g_series_count++] = b;
        }
    }

    /* 2. Add largest remaining multi-game franchises from CDB3 (sorted by game count DESC!) */
    uint32_t scnt = g_cdb3.loaded ? g_cdb3.series_name_count : 0;
    if (scnt > 0 && g_series_count < MAX_SERIES_CATALOG) {
        uint16_t *counts = (uint16_t *)calloc(scnt, sizeof(uint16_t));
        if (counts) {
            for (int i = 0; i < n; i++) {
                uint16_t sid = g_cdb3.games[i].series_id;
                if (sid < scnt && !gm_hidden(i)) counts[sid]++;
            }
            while (g_series_count < MAX_SERIES_CATALOG) {
                int best_s = -1; uint16_t best_c = 1;
                for (uint32_t s = 0; s < scnt; s++) {
                    if (counts[s] > best_c) { best_c = counts[s]; best_s = (int)s; }
                }
                if (best_s < 0) break;
                counts[best_s] = 0;
                const char *ser = c3_series_name((uint16_t)best_s);
                if (!ser[0]) continue;
                int exists = 0;
                for (int e = 0; e < g_series_count; e++) {
                    if (strcasecmp(g_series_list[e].name, ser) == 0 ||
                        (g_series_list[e].theme && word_match_ci(ser, g_series_list[e].theme->key))) {
                        exists = 1; break;
                    }
                }
                if (exists) continue;
                SeriesBucket b;
                memset(&b, 0, sizeof(b));
                strncpy(b.name, ser, sizeof(b.name) - 1);
                b.theme = series_find_theme(ser);
                b.year_min = 9999; b.year_max = 0;
                const char *first_genre = "";
                for (int i = 0; i < n; i++) {
                    if (g_cdb3.games[i].series_id == (uint16_t)best_s && !gm_hidden(i)) {
                        b.total_matching++;
                        if (b.count < 64) b.games[b.count++] = i;
                        if (!first_genre[0]) first_genre = gm_genre(i);
                        int y = gm_year(i);
                        if (y > 0 && y < b.year_min) b.year_min = y;
                        if (y > b.year_max) b.year_max = y;
                    }
                }
                if (!b.theme) b.theme = series_fallback_theme(ser, first_genre);
                if (b.count >= 2) g_series_list[g_series_count++] = b;
            }
            free(counts);
        }
    }
    if (g_series_count > 0) g_random_series_idx = pick_random_series(-1);
}

static int find_series_for_game(int gi) {
    if (gi < 0 || gi >= gm_count()) return -1;
    for (int s = 0; s < g_series_count; s++) {
        for (int k = 0; k < g_series_list[s].count; k++) {
            if (g_series_list[s].games[k] == gi) return s;
        }
    }
    return -1;
}

/* Vibrant Random "Discover <Series>" Quick-Open Pill Button pinned at bottom-right! Returns left X of pill. */
static int draw_random_discover_pill(const CuratorPalette *P, int fy, int is_next_mode) {
    if (g_series_count <= 0) return C_W - 10;
    if (g_random_series_idx < 0 || g_random_series_idx >= g_series_count) g_random_series_idx = 0;
    const SeriesBucket *sb = &g_series_list[g_random_series_idx];
    const char *sname = (sb->theme && sb->theme->key[0] != '*')
        ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en)
        : sb->name;
    char lbl[72];
    if (is_next_mode)
        snprintf(lbl, sizeof(lbl), "%s: %s", g_prefs.language == LANG_PT ? "Próxima" : "Next", sname);
    else
        snprintf(lbl, sizeof(lbl), "%s %s", g_prefs.language == LANG_PT ? "Descubra" : "Discover", sname);

    int max_text_w = 182;
    int tw = typo_measure(TYPE_BADGE, lbl);
    if (tw > max_text_w) tw = max_text_w;
    int pill_w = 24 + 14 + tw + 12;
    int px = C_W - 10 - pill_w;
    int py = fy + 4;
    int ph = 24;

    uint16_t bg  = (!P->is_hc && sb->theme) ? sb->theme->surface   : P->raised;
    uint16_t acc = (!P->is_hc && sb->theme) ? sb->theme->accent    : P->accent;
    uint16_t fg  = (!P->is_hc && sb->theme) ? sb->theme->text      : P->text;
    uint16_t oac = (!P->is_hc && sb->theme) ? sb->theme->on_accent : P->on_accent;
    fill_rounded(g_fb, px, py, pill_w, ph, 7, bg, 255);
    stroke_rounded(g_fb, px, py, pill_w, ph, 7, 1, acc);
    fill_rounded(g_fb, px + 3, py + 3, 22, 18, 4, acc, 255);
    draw_role_text(g_fb, px + 6, py + 4, 18, "R2", oac, TYPE_BADGE);
    icon_star(g_fb, px + 28, py + 6, acc, 1);
    draw_role_text(g_fb, px + 42, py + 4, max_text_w, lbl, fg, TYPE_BADGE);
    hit_add(px, fy, pill_w + 10, 32, HIT_RANDOM_SERIES, g_random_series_idx, 0);
    return px;
}

static int home_is_dup(int gi, const int *used, int used_cnt) {
    for (int i = 0; i < used_cnt; i++) {
        if (used[i] == gi) return 1;
        if (strcasecmp(gm_title(used[i]), gm_title(gi)) == 0) return 1;
    }
    return 0;
}

static int find_verified_score_badge(const Cdb3Dossier *d, char *out, size_t sz) {
    if (out && sz) out[0] = '\0';
    if (!d || d->opinions_cnt == 0) return 0;
    for (uint16_t i = 0; i < d->opinions_cnt; i++) {
        if (d->opinions[i].kind == C3OP_ATTRIBUTED_PLAYER) continue;
        const char *src = c3_dstr(d, d->opinions[i].source_off);
        if (strncmp(src, "X · ", 4) == 0) continue;
        const char *sc = c3_dstr(d, d->opinions[i].score_off);
        if (sc[0]) {
            snprintf(out, sz, "%s · %s", src, sc);
            return 1;
        }
    }
    return 0;
}

static int pick_spotlight_game(const int *used, int used_cnt, int offset) {
    int n = gm_count();
    int pool[128], pcnt = 0;
    for (int i = 0; i < n && pcnt < 128; i++) {
        if (!gm_avail(i) || gm_hidden(i) || !gm_has_cover(i) || home_is_dup(i, used, used_cnt)) continue;
        if (gm_gal_count(i) > 0 || gm_is_masterpiece(i) || (gm_is_classic(i) && gm_enrich_tier(i) >= 1))
            pool[pcnt++] = i;
    }
    if (pcnt == 0) {
        for (int i = 0; i < n && pcnt < 128; i++)
            if (gm_avail(i) && gm_has_cover(i) && !home_is_dup(i, used, used_cnt)) pool[pcnt++] = i;
    }
    if (pcnt == 0) return -1;
    int idx = (g_home_session_seed + offset * 7) % pcnt;
    if (idx < 0) idx += pcnt;
    return pool[idx];
}

/* Horizontal input pins the feature until START asks for a new set. */
enum HomeDestination {
    HOME_MYSTERY, HOME_VAULT, HOME_MUSEUM, HOME_COPILOT, HOME_PASSPORT, HOME_TROPHIES, HOME_LOCADORA, HOME_WORLD,
    HOME_DESTINATIONS
};

#define HOME_PICK_COUNT 3
#define HOME_HERO_ROTATE_FRAMES 480 /* 8.0s per classic spotlight at 60 FPS */
static int g_world_available;
static int g_home_pick_radar[HOME_PICK_COUNT];
static int g_home_personal_pick;
static unsigned g_home_pick_seed;
static int g_home_seen[18], g_home_seen_count, g_home_seen_next;
static uint32_t g_home_hero_timer = 0;
static int g_home_manual_pick;
static char g_home_pitch[200];
static int home_first_set, home_moves, home_logos;

/* A .sav contains cartridge data, not a resumable emulator state. Use the
 * same PicoArch slot and preference as the launcher. Never change a save. */
static void home_find_resume(int gi) {
    stage_resume = -1;
    stage_save_shot[0] = 0;
    if (gi < 0 || !gm_recent_rank(gi) || !g_prefs.emu_autosave) return;
    const Cdb3Dossier *d = cdb3_get_dossier(gi);
    EmuSaveInfo si;
    emu_scan_savestates(gm_active_rom_path(gi, d), &si);
    if (!si.has_autosave) return;
    stage_resume = gi;
    char path[528];
    snprintf(path, sizeof(path), "%s.png", si.autosave_path);
    if (strlen(path) < sizeof(stage_save_shot) && access(path, R_OK) == 0)
        memcpy(stage_save_shot, path, strlen(path) + 1);
}

static void home_add_pick(HomeRow *row, int gi, int radar, const char *label) {
    int slot = row->count++;
    row->items[slot] = gi;
    g_home_pick_radar[slot] = radar;
    snprintf(row->sub[slot], sizeof(row->sub[slot]), "%s", label);
}

static void home_preload_pick_thumbs(const HomeRow *row) {
    if (!row || row->count <= 0) return;
    for (int i = 0; i < row->count; i++) {
        char tpath[160];
        gm_art_path(row->items[i], RES_VAR_THUMB, tpath, sizeof(tpath));
        if (tpath[0]) res_enqueue(tpath, RES_VAR_THUMB, 0, g_res.generation);
    }
    res_pump_io(row->count, 16000);
}

static void home_build_picks(HomeRow *row) {
    int pt = g_prefs.language == LANG_PT;
    row->count = 0;
    const char *labels_pt[] = { "PÉROLA DO ACERVO", "DA COMUNIDADE", "VALE REDESCOBRIR" };
    const char *labels_en[] = { "HIDDEN GEM", "COMMUNITY PICK", "REDISCOVER" };
    int pool = v6_disc_radar_count();
    for (int category = 0; category < HOME_PICK_COUNT; category++) {
        int best = -1, best_score = -1;
        /* Reservoir sampling breaks score ties without favouring games after
           a long run of ineligible entries in the catalog. Rebuilds stay stable. */
        unsigned rng = g_home_pick_seed ^ ((category + 1u) * 2654435761u);
        unsigned ties = 0;
        for (int k = 0; k < pool; k++) {
            const V6RadarItem *item = v6_disc_radar_get(k);
            int gi = item->game_idx;
            if (home_first_set && stage_resume == gi) continue;
            if (!(item->cat_mask & (1 << category)) || !gm_avail(gi) || gm_hidden(gi) ||
                home_is_dup(gi, row->items, row->count)) continue;
            int new_platform = 1;
            for (int j = 0; j < row->count; j++)
                if (gm_plat_idx(gi) == gm_plat_idx(row->items[j])) new_platform = 0;
            int score = 2 * (gm_gal_count(gi) > 0 || gm_is_masterpiece(gi))
                      + 2 * new_platform
                      + (!gm_recent_rank(gi) && !gm_playtime(gi));
            if (rec_genre >= 0 && category != 1)
                score += 4 * ((g_cdb3.games[gi].genre_id == rec_genre) == (category == 0));
            if (!rec_previous_has(REC_HOME, gi)) score += 10;
            if (!home_is_dup(gi, g_home_seen, g_home_seen_count)) score += 20;
            if (score < best_score) continue;
            if (score > best_score) { ties = 0; best_score = score; }
            rng = rng * 1664525u + 1013904223u;
            ties++;
            if ((rng >> 8) % ties == 0) best = k;
        }
        if (best >= 0)
            home_add_pick(row, v6_disc_radar_get(best)->game_idx, best,
                          pt ? labels_pt[category] : labels_en[category]);
    }
    if (home_first_set && stage_resume >= 0) {
        if (row->count == HOME_PICK_COUNT) row->count--;
        home_add_pick(row, stage_resume, -1, pt ? "CONTINUAR JOGANDO" : "RESUME PLAYING");
    }
    int n = gm_count();
    for (int reuse = 0; reuse < 2 && row->count < HOME_PICK_COUNT; reuse++) {
        for (int i = 0; i < n && row->count < HOME_PICK_COUNT; i++) {
            int gi = (g_home_pick_seed % n + i) % n;
            if (!gm_avail(gi) || gm_hidden(gi) || home_is_dup(gi, row->items, row->count)) continue;
            if (!reuse && (home_is_dup(gi, g_home_seen, g_home_seen_count) || rec_previous_has(REC_HOME, gi))) continue;
            home_add_pick(row, gi, -1, pt ? "NA BIBLIOTECA" : "IN YOUR LIBRARY");
        }
    }
    row->spotlight_gi = row->count ? row->items[0] : -1;
    for (int i = 0; i < row->count; i++)
        if (row->items[i] != stage_resume) rec_note(REC_HOME, row->items[i]);
}

static void home_refresh_picks_ex(int play_sfx) {
    HomeRow *row = &g_home_rows[0];
    if (row->kind != HROW_HERO || !row->count) return;
    int capacity = (int)(sizeof(g_home_seen) / sizeof(g_home_seen[0]));
    for (int i = 0; i < row->count; i++) {
        g_home_seen[g_home_seen_next] = row->items[i];
        g_home_seen_next = (g_home_seen_next + 1) % capacity;
        if (g_home_seen_count < capacity) g_home_seen_count++;
    }
    g_home_pick_seed = g_home_pick_seed * 1664525u + 1013904223u;
    home_first_set = 0;
    home_moves++;
    ui_trigger_stage_fade();
    home_build_picks(row);
    home_preload_pick_thumbs(row);
    if (row->count > 0) (void)cdb3_get_dossier(row->items[0]);
    g_home_row_sel[0] = 0;
    g_home_hero_timer = 0;
    if (play_sfx) curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
}

static void home_refresh_picks(void) {
    g_home_manual_pick = 0;
    home_refresh_picks_ex(1);
}

static int home_hero_auto_tick(void) {
    if (g_home_manual_pick || g_prefs.reduce_motion || g_home_row_cnt <= 0) return 0;
    HomeRow *row = &g_home_rows[0];
    if (row->kind != HROW_HERO || row->count <= 1) return 0;
    g_home_hero_timer++;
    if (g_home_hero_timer >= HOME_HERO_ROTATE_FRAMES) {
        g_home_hero_timer = 0;
        if (g_home_row_sel[0] + 1 < row->count) {
            g_home_row_sel[0]++;
            ui_trigger_stage_fade();
            int gi = row->items[g_home_row_sel[0]];
            (void)cdb3_get_dossier(gi);
        } else {
            home_refresh_picks_ex(0);
        }
        return 1;
    }
    return (g_home_hero_timer % 12u) == 0 ? 1 : 0;
}

static void build_home_feed(void) {
    g_home_row_cnt = 0;
    int n = gm_count();
    int used[128], ucnt = 0;
    int large = g_prefs.text_large;

    HomeRow *lead = &g_home_rows[0];
    memset(lead, 0, sizeof(*lead));
    lead->kind = HROW_HERO;
    g_home_personal_pick = find_hero_game();
    home_find_resume(g_home_personal_pick);
    home_build_picks(lead);
    int hero_gi = lead->count ? lead->items[0] : -1;
    if (hero_gi >= 0) {
        g_home_row_cnt++;
        lead->height = 290;
        for (int i = 0; i < lead->count; i++) used[ucnt++] = lead->items[i];
        home_preload_pick_thumbs(lead);
    }

    /* Destinations share the first viewport with the featured selection. */
    if (g_home_row_cnt < HOME_MAX_ROWS && hero_gi >= 0) {
        HomeRow r = {0};
        r.kind = HROW_VAULT_PORTALS;
        r.height = 94;
        r.count = HOME_DESTINATIONS - !g_world_available;
        int pt = g_prefs.language == LANG_PT;
        int vault_total = 0;
        for (int i = 0; i < v6_disc_radar_count(); i++) {
            const V6RadarItem *rec = v6_disc_radar_get(i);
            if ((rec->cat_mask & 7) && gm_avail(rec->game_idx) && !gm_hidden(rec->game_idx)) vault_total++;
        }
        snprintf(r.sub[1], sizeof(r.sub[1]), pt ? "%d descobertas" : "%d discoveries", vault_total);
        i18n_fmt_games_count(n, r.sub[2], sizeof(r.sub[2]));
        g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 2: Dedicated "Volte a jogar / Continue Playing" shelf (separate from the Classics Showcase!) */
    if (g_home_row_cnt < HOME_MAX_ROWS && n > 0) {
        int rec_idx[32], rec_cnt = 0;
        for (int i = 0; i < n && rec_cnt < 32; i++) {
            if (!gm_avail(i) || gm_hidden(i)) continue;
            if (gm_recent_rank(i) > 0) rec_idx[rec_cnt++] = i;
        }
        for (int a = 0; a < rec_cnt; a++) {
            for (int b = a + 1; b < rec_cnt; b++) {
                if (gm_recent_rank(rec_idx[b]) < gm_recent_rank(rec_idx[a])) {
                    int t = rec_idx[a]; rec_idx[a] = rec_idx[b]; rec_idx[b] = t;
                }
            }
        }
        /* Append favorites / playing backlog so "Volte a jogar" feels rich even after 1 session */
        for (int i = 0; i < n && rec_cnt < HOME_MAX_ITEMS; i++) {
            if (!gm_avail(i) || gm_hidden(i)) continue;
            if ((gm_fav(i) || gm_status(i) == USTATUS_PLAYING) && !home_is_dup(i, rec_idx, rec_cnt))
                rec_idx[rec_cnt++] = i;
        }
        if (rec_cnt >= 1) {
            HomeRow r;
            memset(&r, 0, sizeof(r));
            r.kind = HROW_GAME_SHELF;
            r.height = large ? 176 : 164;
            snprintf(r.title_en, sizeof(r.title_en), "Continue Playing");
            snprintf(r.title_pt, sizeof(r.title_pt), "Volte a jogar");
            for (int k = 0; k < rec_cnt && r.count < HOME_MAX_ITEMS; k++) {
                int gi = rec_idx[k];
                r.items[r.count] = gi;
                uint32_t pt_s = gm_playtime(gi);
                if (pt_s >= 3600)
                    snprintf(r.sub[r.count], sizeof(r.sub[0]), "%uh%02um · %s",
                             (unsigned)(pt_s / 3600), (unsigned)((pt_s % 3600) / 60), gm_plat_name(gi));
                else if (pt_s >= 60)
                    snprintf(r.sub[r.count], sizeof(r.sub[0]), "%u min · %s", (unsigned)(pt_s / 60), gm_plat_name(gi));
                else if (gm_recent_rank(gi) > 0)
                    snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s · %s",
                             g_prefs.language == LANG_PT ? "Recente" : "Recent", gm_plat_name(gi));
                else
                    snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s · %s",
                             g_prefs.language == LANG_PT ? "Favorito" : "Favorite", gm_plat_name(gi));
                r.count++;
                if (ucnt < 128 && !home_is_dup(gi, used, ucnt)) used[ucnt++] = gi;
            }
            if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
        }
    }

    /* Cache the card with its launch target for the life of the feed. */
    if (g_home_row_cnt < HOME_MAX_ROWS && n > 0) {
        int lgi = -1, ngi = -1;

        int anchor_gi = (g_home_personal_pick >= 0) ? g_home_personal_pick : hero_gi;
        if (v8_get_home_ai_rec(anchor_gi, &lgi, &ngi, g_home_pitch, sizeof(g_home_pitch)) && ngi >= 0 && gm_avail(ngi) && !gm_hidden(ngi)) {
            HomeRow r;
            memset(&r, 0, sizeof(r));
            r.kind = HROW_AI_NEXT;
            r.height = large ? 124 : 114;
            r.spotlight_gi = ngi;
            r.items[0] = ngi;
            r.items[1] = lgi;
            r.count = 2; /* col 0 = Jogar, col 1 = Estúdio IA */
            g_home_rows[g_home_row_cnt++] = r;
        }
    }

    /* One short route from the preferred genre to a different one via
       a shared editorial quality. Three choices, all playable immediately. */
    if (rec_anchor >= 0 && g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow route = {0};
        route.kind = HROW_GAME_SHELF;
        route.height = large ? 176 : 164;
        snprintf(route.title_pt, sizeof(route.title_pt), "Copiloto · A partir de %s", gm_title(rec_anchor));
        snprintf(route.title_en, sizeof(route.title_en), "Co-Pilot · From %s", gm_title(rec_anchor));
        const V6GameDisc *src = v6_disc_for_game(rec_anchor);
        unsigned mask = src ? src->comm_qual_mask | src->edit_qual_mask : 0;
        for (int leg = 0; leg < 3; leg++) {
            for (int i = 0; i < n; i++) {
                int gi = (g_home_session_seed + i + leg * 137) % n;
                if (gi == rec_anchor || !gm_avail(gi) || gm_hidden(gi) || gm_is_played_for_stamp(gi) ||
                    home_is_dup(gi, used, ucnt) || home_is_dup(gi, route.items, route.count)) continue;
                const V6GameDisc *other = v6_disc_for_game(gi);
                unsigned shared = other ? mask & (other->comm_qual_mask | other->edit_qual_mask) : 0;
                int same = g_cdb3.games[gi].genre_id == rec_genre;
                if ((leg == 0 && !same) || (leg == 1 && !shared) ||
                    (leg == 2 && (same || !gm_is_gem(gi)))) continue;
                int slot = route.count++;
                route.items[slot] = gi;
                if (leg == 1) v6_format_qual_list(shared, g_prefs.language == LANG_PT, 1, route.sub[slot], sizeof(route.sub[slot]));
                else snprintf(route.sub[slot], sizeof(route.sub[slot]), "%s",
                              leg == 0 ? gm_genre(gi) : (g_prefs.language == LANG_PT ? "Outro gênero" : "New genre"));
                break;
            }
        }
        if (route.count >= 2) {
            g_home_rows[g_home_row_cnt++] = route;
            for (int i = 0; i < route.count && ucnt < 128; i++) used[ucnt++] = route.items[i];
        }
    }

    /* ROW 4: "Because you played <Last>" (if real history + relations) OR "Curated for you" */
    int rel_gi = (g_home_personal_pick >= 0) ? g_home_personal_pick : hero_gi;
    if (rel_gi >= 0 && g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_GAME_SHELF;
        r.height = large ? 176 : 164;
        int has_history = (gm_recent_rank(rel_gi) > 0 || gm_playtime(rel_gi) > 0);
        const Cdb3Dossier *hd = has_history ? cdb3_get_dossier(rel_gi) : NULL;
        if (has_history && hd && hd->relations_cnt > 0) {
            snprintf(r.title_en, sizeof(r.title_en), "Because you played %s", gm_title(rel_gi));
            snprintf(r.title_pt, sizeof(r.title_pt), "Porque você jogou %s", gm_title(rel_gi));
            for (uint16_t e = 0; e < hd->relations_cnt && r.count < 10; e++) {
                int gi = (int)hd->relations[e].target_idx;
                if (gi >= 0 && gi < n && gm_avail(gi) && !gm_hidden(gi) && !home_is_dup(gi, used, ucnt)) {
                    r.items[r.count] = gi;
                    const char *rs = (g_prefs.language == LANG_PT && hd->relations[e].reason_pt_off)
                                   ? c3_dstr(hd, hd->relations[e].reason_pt_off)
                                   : c3_dstr(hd, hd->relations[e].reason_en_off);
                    strncpy(r.sub[r.count], rs[0] ? rs : gm_plat_name(gi), sizeof(r.sub[0]) - 1);
                    r.count++;
                    if (ucnt < 128) used[ucnt++] = gi;
                }
            }
        }
        if (r.count < 3) {
            snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_CURATOR_SELECTION]);
            snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_CURATOR_SELECTION]);
            for (int offset = 0; offset < n && r.count < 10; offset++) {
                int i = (offset + g_home_session_seed) % n;
                if (!gm_avail(i) || gm_hidden(i) || !gm_has_cover(i) || home_is_dup(i, used, ucnt)) continue;
                if (gm_is_masterpiece(i) || gm_is_gem(i)) {
                    r.items[r.count] = i;
                    snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s", gm_plat_name(i));
                    r.count++;
                    if (ucnt < 128) used[ucnt++] = i;
                }
            }
        }
        if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 2: "Games you haven't tried yet" (unplayed covered classics across all 9 consoles!) */
    if (g_home_row_cnt < HOME_MAX_ROWS && n > 0) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_GAME_SHELF;
        r.height = large ? 176 : 164;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_HAVENT_TRIED_YET]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_HAVENT_TRIED_YET]);
        for (int i = 0; i < n && r.count < 10; i++) {
            int idx = (i * 17 + g_home_session_seed * 13) % n;
            if (!gm_avail(idx) || gm_hidden(idx) || gm_recent_rank(idx) > 0 || gm_playtime(idx) > 0) continue;
            if (!gm_has_cover(idx) || gm_enrich_tier(idx) < 1 || home_is_dup(idx, used, ucnt)) continue;
            r.items[r.count] = idx;
            int y = gm_year(idx);
            if (y > 0) snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s · %d", gm_plat_name(idx), y);
            else       snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s", gm_plat_name(idx));
            r.count++;
            if (ucnt < 128) used[ucnt++] = idx;
        }
        if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 3+: Editorial Spotlight #1 — "Conheça este jogo / Discover this game" */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        int sp1 = pick_spotlight_game(used, ucnt, 0);
        if (sp1 >= 0) {
            HomeRow *r = &g_home_rows[g_home_row_cnt++];
            memset(r, 0, sizeof(*r));
            r->kind = HROW_SPOTLIGHT;
            r->spotlight_gi = sp1;
            r->count = 2;
            r->height = large ? 198 : 186;
            if (ucnt < 128) used[ucnt++] = sp1;
        }
    }

    /* Phase B (strictly row >= 3): "Continue your journey" shelf if any Guided Journey is started */
    if (g_home_row_cnt >= 3 && g_home_row_cnt < HOME_MAX_ROWS && csp_journey_count() > 0) {
        int jcnt = csp_journey_count();
        int best_j = -1;
        for (int ji = 0; ji < jcnt; ji++) {
            int vis = 0, ply = 0, tot = 0;
            user_journey_progress(ji, &vis, &ply, &tot);
            if ((vis > 0 || ply > 0) && tot > 0 && ply < tot) { best_j = ji; break; }
            if ((vis > 0 || ply > 0) && best_j < 0) best_j = ji;
        }
        if (best_j >= 0) {
            const CspJourneyHdr *jh = csp_journey_hdr(best_j);
            if (jh && jh->stop_count > 0) {
                HomeRow r;
                memset(&r, 0, sizeof(r));
                r.kind = HROW_JOURNEY_SHELF;
                r.spotlight_gi = best_j;
                r.height = large ? 176 : 164;
                snprintf(r.title_en, sizeof(r.title_en), "%s: %s",
                         STR_EN[STR_CONTINUE_JOURNEY], csp_journey_str(jh->title_en_off));
                snprintf(r.title_pt, sizeof(r.title_pt), "%s: %s",
                         STR_PT[STR_CONTINUE_JOURNEY], csp_journey_str(jh->title_pt_off));
                const char *jid = csp_journey_str(jh->id_off);
                for (int s = 0; s < (int)jh->stop_count && r.count < HOME_MAX_ITEMS; s++) {
                    const CspJourneyStop *st = csp_journey_stop(best_j, s);
                    if (!st) continue;
                    int gi = cdb3_find_id(csp_journey_str(st->game_id_off));
                    if (gi >= 0 && gi < n) {
                        int jst = user_journey_get_state(jid, gm_id(gi));
                        if ((gm_playtime(gi) > 0 || gm_recent_rank(gi) > 0) && jst < JSTEP_PLAYED) jst = JSTEP_PLAYED;
                        r.items[r.count] = gi;
                        snprintf(r.sub[r.count], sizeof(r.sub[0]), "#%d · %s", (int)st->step_num,
                                 jst == JSTEP_PLAYED ? T(STR_JOURNEY_PLAYED)
                                 : (jst == JSTEP_READ ? T(STR_JOURNEY_READ) : T(STR_JOURNEY_UNVISITED)));
                        r.count++;
                    }
                }
                if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
            }
        }
    }

    /* Phase A (strictly row >= 3): "What Should We Play? & Mystery Cartridge" Quick-Pick shelf */
    if (g_home_row_cnt >= 3 && g_home_row_cnt < HOME_MAX_ROWS && n > 0) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_QUICKPICK;
        r.height = large ? 112 : 102;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_WHAT_TO_PLAY]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_WHAT_TO_PLAY]);
        r.count = 10;
        for (int i = 0; i < 10; i++) r.items[i] = i; /* 0..4 presets, 5=Mystery, 6=Voz do Sofá, 7=Criadores & Empresas, 8=Radar de Pérolas, 9=Memórias do Brasil */
        g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 4: "Descubra a série / Discover series" */
    if (g_series_count > 0 && g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_SERIES_SHELF;
        r.height = large ? 168 : 156;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_DISCOVER_SERIES]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_DISCOVER_SERIES]);
        for (int s = 0; s < g_series_count && r.count < HOME_MAX_ITEMS; s++) r.items[r.count++] = s;
        g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 5: Favorites (ONLY if user actually has favorites!) */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_GAME_SHELF;
        r.height = large ? 176 : 164;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_FAVORITES]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_FAVORITES]);
        for (int i = 0; i < n && r.count < 12; i++) {
            if (gm_fav(i) && gm_avail(i) && !gm_hidden(i)) {
                r.items[r.count] = i;
                snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s", gm_plat_name(i));
                r.count++;
            }
        }
        if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 6: Essential Classics available on this device */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_GAME_SHELF;
        r.height = large ? 176 : 164;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_ESSENTIAL_CLASSICS]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_ESSENTIAL_CLASSICS]);
        for (uint32_t c = 0; c < g_cdb3.col_count && r.count < 10; c++) {
            const Cdb3CollectionHdr *ch = &g_cdb3.cols[c];
            for (uint16_t k = 0; k < ch->game_count && r.count < 10; k++) {
                int gi = (int)g_cdb3.col_games[ch->game_start + k];
                if (gi >= 0 && gi < n && gm_avail(gi) && !gm_hidden(gi) && gm_has_cover(gi) && !home_is_dup(gi, used, ucnt)) {
                    r.items[r.count] = gi;
                    int y = gm_year(gi);
                    if (y > 0) snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s · %d", gm_plat_name(gi), y);
                    else       snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s", gm_plat_name(gi));
                    r.count++;
                    if (ucnt < 128) used[ucnt++] = gi;
                    break; /* diversify across consoles! */
                }
            }
        }
        if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 7: Editorial Spotlight #2 */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        int sp2 = pick_spotlight_game(used, ucnt, 3);
        if (sp2 >= 0) {
            HomeRow *r = &g_home_rows[g_home_row_cnt++];
            memset(r, 0, sizeof(*r));
            r->kind = HROW_SPOTLIGHT;
            r->spotlight_gi = sp2;
            r->count = 2;
            r->height = large ? 198 : 186;
            if (ucnt < 128) used[ucnt++] = sp2;
        }
    }

    /* ROW 8: TV / 2-Player Couch Night (Mini-HDMI + OTG USB Controller — prioritizes 2P Classics!) */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_GAME_SHELF;
        r.height = large ? 176 : 164;
        snprintf(r.title_en, sizeof(r.title_en), "TV / 2-Player Night (Mini-HDMI)");
        snprintf(r.title_pt, sizeof(r.title_pt), "Noite a Dois · TV (Mini-HDMI)");
        for (int pass = 0; pass < 2 && r.count < 10; pass++) {
            for (int i = 0; i < n && r.count < 10; i++) {
                if (!gm_avail(i) || gm_hidden(i) || !gm_has_cover(i) || !gm_is_2p(i) || home_is_dup(i, used, ucnt)) continue;
                if (pass == 0 && !(gm_is_classic(i) || gm_is_masterpiece(i))) continue;
                r.items[r.count] = i;
                snprintf(r.sub[r.count], sizeof(r.sub[0]), "2P · %s", gm_plat_name(i));
                r.count++;
                if (ucnt < 128) used[ucnt++] = i;
            }
        }
        if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 9: Discoveries from the Museum */
    if (g_cdb3.loaded && g_cdb3.exhibit_count > 0 && g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_MUSEUM_SHELF;
        r.height = large ? 156 : 146;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_MUSEUM_DISCOVERIES]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_MUSEUM_DISCOVERIES]);
        uint32_t ec = g_cdb3.exhibit_count > 10 ? 10 : g_cdb3.exhibit_count;
        for (uint32_t e = 0; e < ec; e++) r.items[r.count++] = (int)e;
        g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 10: Honest End-of-Feed CTA -> Explore Full Library */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow *r = &g_home_rows[g_home_row_cnt++];
        memset(r, 0, sizeof(*r));
        r->kind = HROW_END_CTA;
        r->count = 1;
        r->height = 84;
    }
    /* Load what the visible feed needs while we are outside the render pass. */
    for (int i = 0; i < g_home_row_cnt; i++) {
        if ((g_home_rows[i].kind == HROW_HERO || g_home_rows[i].kind == HROW_SPOTLIGHT) &&
            g_home_rows[i].spotlight_gi >= 0)
            (void)cdb3_get_dossier(g_home_rows[i].spotlight_gi);
    }
    g_home_dirty = 0;
}

/* 2-Screenshot Representative Mosaic for Library Console Cards (authentic gameplay per console!) */
static void draw_console_cover_mosaic(const CuratorPalette *P, uint8_t plat_idx, int x, int y, int w, int h) {
    if (plat_idx >= MAX_PLATFORMS) return;
    int cw = (w - 6) / 2;
    for (int k = 0; k < 2; k++) {
        int gi = g_plat_mosaic[plat_idx][k];
        if (gi < 0) continue;
        char gp[160];
        gm_gameplay_path(gi, 0, gp, sizeof(gp));
        if (gp[0]) {
            draw_path_art(g_fb, P, gp, RES_VAR_THUMB, x + k * (cw + 6), y, cw, h, 1);
        } else {
            draw_game_art(g_fb, P, gi, RES_VAR_THUMB, x + k * (cw + 6), y, cw, h, 1);
        }
    }
}

static int home_row_top_y(int row_idx) {
    int y = 39;
    if (g_force_storage_err || !g_storage_ok) y += 72;
    for (int i = 0; i < row_idx && i < g_home_row_cnt; i++) y += g_home_rows[i].height + 14;
    return y;
}

static void home_ensure_row_visible(int row_idx) {
    /* Keep the feature and shortcuts together. Deeper rows start below the
       header until the last page, where we keep the final shelf in view. */
    int scroll = 0;
    if (row_idx > 0) {
        int top = home_row_top_y(row_idx);
        if (g_home_rows[row_idx].kind == HROW_VAULT_PORTALS)
            scroll = top + g_home_rows[row_idx].height - 437;
        else {
            int last = home_row_top_y(g_home_row_cnt) - 14 - 437;
            scroll = top - 51;
            if (scroll > last) scroll = last;
        }
    }
    g_home_scroll_y = scroll > 0 ? scroll : 0;
}

/* Original 16-pixel sprites. Each row is a run of ink, highlight and shadow pixels. */
static void home_draw_sprite(const CuratorPalette *P, int index, int x, int y, int scale) {
    static const char *const sprites[HOME_DESTINATIONS][14] = {
        [HOME_MYSTERY] = {
            "       ++     + ", "   +  +++    +++", "  +++ +##+    + ", "   + +####+     ",
            "    +##++##+    ", "  ++##+  +##++  ", "++##++    ++##++", "  **##+  +##**  ",
            "    *##++##*    ", "     *####*  +  ", " +    *##*  +++ ", "+++    **    +  ",
            " +     **       ", "       **       "
        },
        [HOME_VAULT] = {
            "   ++++++++++   ", "  +##+####+##+  ", " +##+######+##+ ", " +**+******+**+ ",
            " ++++++++++++++ ", " ****++++++**** ", "     +####+     ", " ++++#+  +#++++ ",
            " +###*+**+*###+ ", " +#**+****+**#+ ", " +###*####*###+ ", " +***+****+***+ ",
            " ************** ", "  **        **  "
        },
        [HOME_MUSEUM] = {
            "       ++       ", "     ++##++     ", "   ++##++##++   ", " ++##########++ ",
            "++++++++++++++++", " ************** ", "  +#   +#   +#  ", "  +#   +#   +#  ",
            "  +#   +#   +#  ", "  +#   +#   +#  ", "  +#   +#   +#  ", " +##+ +##+ +##+ ",
            "++++++++++++++++", "****************"
        },
        [HOME_COPILOT] = {
            "       ++       ", "       ##       ", "       **       ", "   ++++++++++   ",
            "  +##########+  ", " +#**********#+ ", "##*          *##", "##* ++    ++ *##",
            "**# ++    ++ #**", "  +*        *+  ", "  *##++++++##*  ", "   **********   ",
            "     ##  ##     ", "    ***  ***    "
        },
        [HOME_PASSPORT] = {
            "   ++++++++++   ", "  +##########+  ", "  +#*#######**  ", "  +#*##+++###*  ",
            "  +#*#+###+##*  ", "  +#*#+###+##*  ", "  +#*##+++###*  ", "  +#*########*  ",
            "  +#*#+++++##*  ", "  +#*########*  ", "  +#**********  ", "  ++########+   ",
            "   +++++++++++  ", "    **********  "
        },
        [HOME_TROPHIES] = {
            "   ++++++++++   ", "   +########*   ", "++++#+######*+++", "+  +#+######*  *",
            "+  +#+######*  *", " * +########* * ", "  **+######***  ", "     *####*     ",
            "      ****      ", "       +*       ", "       +*       ", "     ++##++     ",
            "    +######*    ", "    ********    "
        },
        [HOME_LOCADORA] = {
            "  ++++++++++++  ", " +############+ ", " +#++++++++++#+ ", " +#+########+#+ ",
            " +#+##++++##+#+ ", " +#+########+#+ ", " +#+##++++##+#+ ", " +#+########+#+ ",
            " +#**********#+ ", " +############+ ", " +##+######+##+ ", " +##+######+##+ ",
            "  **++++++++**  ", "   **********   "
        },
        [HOME_WORLD] = {
            "       ++       ", "      +##+ **   ", "     +####+**   ", "    +######+*   ",
            "   +########+   ", "  +##########+  ", " +************+ ", "  ++++++++++++  ",
            "  +###+**+###+  ", "  +###+**+###+  ", "  +###+**+###+  ", "  +###+**+###+  ",
            "  ++++****++++  ", " ************** "
        }
    };
    const uint16_t hues[] = {P->accent, P->warning, P->text2, P->positive, P->error, P->focus, P->warning, P->positive};
    uint16_t mid = P->is_hc ? P->text : hues[index];
    uint16_t shade = P->is_hc ? P->accent : blend565(mid, P->canvas, 95);
    for (int r = 0; r < 14; r++) {
        const char *line = sprites[index][r];
        for (int i = 0; line[i]; i++) {
            if (line[i] == ' ') continue;
            uint16_t color = line[i] == '+' ? P->text : line[i] == '#' ? mid : shade;
            fill_rect(g_fb, x + i * scale, y + r * scale, scale, scale, color);
        }
    }
}

static void home_draw_destinations(const CuratorPalette *P, const HomeRow *row,
                                   int ri, int y, int focused, int column) {
    int pt = g_prefs.language == LANG_PT;
    int pool = v6_disc_radar_count() > 0;
    const char *labels[] = {
        pool ? (pt ? "Obra-prima" : "Masterpiece") : (pt ? "Mistério" : "Mystery"),
        pt ? "Baú" : "Vault", pt ? "Museu" : "Museum", pt ? "Copiloto" : "Co-Pilot",
        pt ? "Passaporte" : "Passport", pt ? "Conquistas" : "Trophies",
        pt ? "Locadora" : "Rental", pt ? "Mundo" : "World"
    };
    const char *notes[] = {
        pool ? (pt ? "Revelar uma obra-prima esquecida" : "Reveal a forgotten masterpiece")
             : (pt ? "Revelar um cartucho misterioso" : "Reveal a mystery cartridge"),
        row->sub[1], row->sub[2],
        pt ? "Combinar estilos e descobrir jogos parecidos" : "Mix styles and find similar games",
        pt ? "Ver carimbos, missões e progresso" : "View stamps, missions and progress",
        pt ? "Encontrar jogos com conquistas" : "Browse games with achievements",
        pt ? "Escolher fitas na prateleira anos 90 com comentários" : "Browse 90s rental shelves with 3D cases & notes",
        pt ? "Curator World · Um sábado na Vila da Linha" : "Curator World · Saturday in Vila da Linha"
    };
    int total = 0, x = 14;
    if (g_world_available) {
        for (int k = 0; k < row->count; k++) total += typo_measure(TYPE_BADGE, labels[k]);
    }
    for (int k = 0; k < row->count; k++) {
        int cell = (C_W - 28) / row->count, active = focused && column == k;
        if (g_world_available) {
            cell = typo_measure(TYPE_BADGE, labels[k]) + (C_W - 28 - total) / row->count;
            if (k == row->count-1) cell = C_W - 14 - x;
        }
        if (active) fill_rect(g_fb, x, y, cell, 65, P->raised);
        home_draw_sprite(P, k, x + cell / 2 - 16, y + 7, 2);
        TypoRole role = typo_measure(TYPE_ACTION, labels[k]) <= cell - 4 ? TYPE_ACTION : TYPE_BADGE;
        int tw = typo_measure(role, labels[k]);
        draw_role_text(g_fb, x + (cell - tw) / 2, y + 39, cell, labels[k],
                       active ? P->focus : P->text, role);
        if (active) fill_rect(g_fb, x + 8, y + 62, cell - 16, 3, P->focus);
        hit_add(x, y, cell, 66, HIT_HOME_SHELF_ITEM, ri, k);
        x += cell;
    }
    if (focused) {
        int tw = typo_measure(TYPE_META, notes[column]);
        draw_role_text(g_fb, (C_W - tw) / 2, y + 72, C_W - 30, notes[column], P->text2, TYPE_META);
    } else {
        const char *next = home_moves >= 5 ? (pt ? "SELECT para escolher por tempo ou estilo" : "SELECT to choose by time or style")
                         : ri + 1 < g_home_row_cnt && g_home_rows[ri+1].kind == HROW_GAME_SHELF
                         ? (pt ? "Continuar jogando" : "Continue playing")
                         : (pt ? "Mais descobertas" : "More to explore");
        int tx = (C_W - typo_measure(TYPE_META, next)) / 2;
        for (int i = 0; i < 4; i++)
            fill_rect(g_fb, tx - 14 + i, y + 80 + i, 8 - 2 * i, 1, P->accent);
        draw_role_text(g_fb, tx, y + 72, C_W - tx, next, P->text2, TYPE_META);
    }
}

static void render_home(const CuratorPalette *P) {
    int large = g_prefs.text_large;
    if (g_st.sel >= g_home_row_cnt) g_st.sel = g_home_row_cnt > 0 ? g_home_row_cnt - 1 : 0;
    if (g_st.focus_zone == 1) home_ensure_row_visible(g_st.sel);

    int vp_top = 39, vp_bot = C_H - 33;
    int y = 39 - g_home_scroll_y;

    if (g_force_storage_err || !g_storage_ok) {
        if (y + 64 > vp_top && y < vp_bot) {
            draw_card(g_fb, P, 16, y + 6, C_W - 32, 60, 10, 0);
            fill_rounded(g_fb, 16, y + 6, 5, 60, 2, P->error, 255);
            draw_role_text(g_fb, 32, y + 14, C_W - 60, T(STR_STORAGE_DISCONNECTED), P->error, TYPE_ACTION);
            draw_role_text(g_fb, 32, y + 38, C_W - 60, T(STR_STORAGE_DISCONNECTED_DESC), P->text2, TYPE_META);
        }
        y += 72;
    }

    int total_h = 8;
    for (int ri = 0; ri < g_home_row_cnt; ri++) {
        const HomeRow *row = &g_home_rows[ri];
        int rh = row->height;
        total_h += rh + 14;
        int visible = (y + rh > vp_top && y < vp_bot);
        int row_foc = (g_st.focus_zone == 1 && g_st.sel == ri);
        int cur_col = g_home_row_sel[ri];
        if (cur_col >= row->count) cur_col = row->count > 0 ? row->count - 1 : 0;
        if (cur_col < 0) cur_col = 0;
        g_home_row_sel[ri] = cur_col;

        if (visible && row->kind == HROW_HERO && row->spotlight_gi >= 0) {
            int pt = g_prefs.language == LANG_PT;
            int gi = row->items[cur_col];
            const V6RadarItem *item = v6_disc_radar_get(g_home_pick_radar[cur_col]);
            const Cdb3Dossier *d = cdb3_render_dossier(gi, 0);
            int rail_y = y + rh - 69;
            int art_x = 260, text_w = 328;
            int stage_h = rail_y - y - 5;
            if (!draw_game_stage_backdrop(g_fb, P, gi, art_x, y, C_W - art_x, stage_h, STAGE_FEATURE))
                draw_game_cover(g_fb, P, gi, RES_VAR_CARD, 364, y + 8, 260, stage_h - 16, 0);

            /* Local optional title plates. Preserve the accessible text title. */
            if (home_logos && !P->is_hc && !g_prefs.static_bg && gi != stage_resume) {
                char sid[68], path[160];
                gm_safe_id(gi, sid, sizeof(sid));
                snprintf(path, sizeof(path), "/mnt/sdcard/frogui/curator/r565/logo/%s.r565", sid);
                const ResImgSlot *logo = NULL;
                if (res_art_query(path, RES_VAR_CARD, 1, &logo) == RES_ST_READY && logo)
                    res_blit_contained(g_fb, P, logo, C_W - 160, y + 8, 144, 46, 0);
            }
            char meta[120];
            int yr = gm_year(gi);
            if (yr) snprintf(meta, sizeof(meta), "%s  ·  %d", gm_plat_name(gi), yr);
            else snprintf(meta, sizeof(meta), "%s", gm_plat_name(gi));
            fill_rect(g_fb, 18, y + 16, 4, 12, P->accent);
            const char *tag = row->sub[cur_col];
            char why_tag[144];
            if (rec_anchor >= 0 && rec_anchor != gi && gi != stage_resume &&
                g_cdb3.games[gi].genre_id == rec_genre) {
                snprintf(why_tag, sizeof(why_tag), pt ? "NO ESTILO DE %s" : "LIKE %s", gm_title(rec_anchor));
                tag = why_tag;
            } else if (rec_anchor >= 0 && gi != stage_resume && cur_col == 2 && gm_genre(gi)[0]) {
                tag = pt ? "FORA DA SUA ROTINA" : "TRY A NEW GENRE";
            }
            draw_role_text(g_fb, 29, y + 13, text_w - 12, tag, P->accent, TYPE_BADGE);
            int title_h = draw_role_wrapped_clean(g_fb, 18, y + 36, text_w, 2, gm_title(gi),
                                                  P->text, TYPE_HERO_TITLE, vp_top, rail_y - 60);
            int my = y + 39 + title_h;
            draw_role_text(g_fb, 18, my, text_w, meta, P->text2, TYPE_META);
            const char *reason = item ? v6_disc_str(pt ? item->why_pt_off : item->why_en_off) : "";
            if (!reason[0] && d) reason = c3_dstr(d, pt ? d->hook_pt_off : d->hook_en_off);
            if (!reason[0]) reason = gm_genre(gi);
            int actions_y = rail_y - 43;
            size_t title_len = strlen(gm_title(gi));
            if (title_len && !strncmp(reason, gm_title(gi), title_len) &&
                !strncmp(reason + title_len, ": ", 2))
                reason += title_len + 2;
            const char *quote = strstr(reason, " — “");
            char excerpt[512];
            if (quote && quote - reason < (int)sizeof(excerpt)) {
                snprintf(excerpt, sizeof(excerpt), "%.*s", (int)(quote - reason), reason);
                reason = excerpt;
            }
            char sentence[512];
            if (reason[0] >= 'a' && reason[0] <= 'z') {
                snprintf(sentence, sizeof(sentence), "%s", reason);
                sentence[0] -= 'a' - 'A';
                reason = sentence;
            }
            int reason_y = my + 22;
            int lines = (actions_y - reason_y) / typo_spec(TYPE_BODY).line_h;
            if (lines > 3) lines = 3;
            if (lines > 0)
                draw_role_wrapped_clean(g_fb, 18, reason_y, text_w, lines, reason,
                                        P->text, TYPE_BODY, vp_top, actions_y);

            if (row_foc) {
                const char *play = (!g_storage_ok || g_force_storage_err) ? T(STR_RETRY_STORAGE)
                                 : gi == stage_resume ? (pt ? "Continuar" : "Resume") : T(STR_PLAY);
                int next_x = draw_face_command(g_fb, P, 18, actions_y + 2, glyph_confirm()[0],
                                               play, 1, text_w / 2);
                hit_add(14, actions_y - 2, next_x - 18, 32, HIT_HOME_HERO_PLAY, cur_col, 0);
                draw_face_command(g_fb, P, next_x, actions_y + 2, 'Y', T(STR_GAME_DETAILS),
                                  1, text_w + 18 - next_x);
                hit_add(next_x, actions_y - 2, text_w + 18 - next_x, 32, HIT_HOME_HERO_DETAIL, gi, 0);
            } else {
                char info[160];
                snprintf(info, sizeof(info), "%s%s", gm_active_edition(gi, d),
                         gm_is_2p(gi) ? (pt ? "  ·  2 jogadores" : "  ·  2 players") : "");
                draw_role_text(g_fb, 18, actions_y + 5, text_w, info, P->accent, TYPE_META);
            }

            int width = (C_W - 32 - (row->count - 1) * 10) / row->count;
            for (int k = 0; k < row->count; k++) {
                int x = 16 + k * (width + 10), selected = k == cur_col;
                int game = row->items[k];
                fill_rect(g_fb, x, rail_y, width, 60, selected ? P->raised : P->surface);
                draw_game_cover(g_fb, P, game, RES_VAR_THUMB, x + 5, rail_y + 6, 48, 48, 1);
                int label_x = x + 60;
                draw_role_text(g_fb, label_x, rail_y + 7, width - 66, game == stage_resume ? (pt ? "Retomar" : "Resume") : gm_plat_name(game),
                               selected ? P->accent : P->text2, TYPE_BADGE);
                draw_role_text(g_fb, label_x, rail_y + 27, width - 66, gm_title(game),
                               selected ? P->text : P->text2, TYPE_ACTION);
                if (selected) {
                    int progress = g_home_manual_pick || g_prefs.reduce_motion ? width
                                 : (int)(width * g_home_hero_timer / HOME_HERO_ROTATE_FRAMES);
                    fill_rect(g_fb, x, rail_y + 57, progress, 3, P->accent);
                    if (row_foc) draw_focus_frame(g_fb, P, x, rail_y, width, 60, 2, 0);
                }
                hit_add(x, rail_y, width, 60, HIT_HOME_PICK, k, 0);
            }
        } else if (visible && row->kind == HROW_VAULT_PORTALS) {
            home_draw_destinations(P, row, ri, y, row_foc, cur_col);
        } else if (visible && row->kind == HROW_AI_NEXT && row->spotlight_gi >= 0) {
            /* Use the same game and pitch as the controller actions. */
            int pt = (g_prefs.language == LANG_PT);
            int lgi = row->items[1], ngi = row->spotlight_gi;
            uint16_t card_bg = P->is_hc ? P->surface : blend565(P->surface, P->accent, P->is_dark ? 18 : 10);
            fill_rect(g_fb, 16, y, C_W - 32, rh, card_bg);
            fill_rect(g_fb, 16, y + 12, 4, rh - 24, P->accent);

            int cov = rh - 22;
            draw_game_cover(g_fb, P, ngi, RES_VAR_CARD, 28, y + 11, cov, cov, 0);
            int tx = 28 + cov + 14;
            int bw_col = 128;
            int tw = C_W - 32 - (tx - 16) - bw_col - 14;

            char hdr[128];
            if (lgi >= 0)
                snprintf(hdr, sizeof(hdr), pt ? "COPILOTO · Depois de %s" : "CO-PILOT · After %s", gm_title(lgi));
            else
                snprintf(hdr, sizeof(hdr), "%s", pt ? "COPILOTO · Sugestão pra agora" : "CO-PILOT · Pick for right now");
            draw_role_text(g_fb, tx, y + 10, tw, hdr, P->accent, TYPE_BADGE);

            char ttl[112];
            int yr = gm_year(ngi);
            if (yr > 0) snprintf(ttl, sizeof(ttl), "%s · %d", gm_plat_name(ngi), yr);
            else snprintf(ttl, sizeof(ttl), "%s", gm_plat_name(ngi));
            draw_role_text(g_fb, tx, y + 27, tw, gm_title(ngi), P->text, TYPE_ACTION);
            draw_role_text(g_fb, tx, y + 49, tw, ttl, P->text2, TYPE_META);
            draw_role_wrapped_clean(g_fb, tx, y + 69, tw, 2, g_home_pitch, P->text, TYPE_META, y, y + rh - 3);

            /* 2 Clickable + Controller Action Buttons on the Right */
            int bx = C_W - 26 - bw_col;
            int f0 = (row_foc && cur_col == 0);
            int f1 = (row_foc && cur_col == 1);
            draw_primary_btn(g_fb, P, bx, y + 18, bw_col, 34, T(STR_PLAY), f0, 0);
            hit_add(bx, y + 18, bw_col, 34, HIT_HOME_SHELF_ITEM, ri, 0);
            draw_secondary_btn(g_fb, P, bx, y + 60, bw_col, 34, pt ? "Copiloto" : "Co-Pilot", f1, 0);
            hit_add(bx, y + 60, bw_col, 34, HIT_HOME_SHELF_ITEM, ri, 1);
        } else if (visible && row->kind == HROW_SPOTLIGHT && row->spotlight_gi >= 0) {
            /* EDITORIAL FEATURE — Magazine-Style Band (Distinct from Game Shelves & Hero!) */
            int gi = row->spotlight_gi;
            const Cdb3Dossier *sd = cdb3_render_dossier(gi, 0);
            uint16_t band_bg = P->is_hc ? P->surface : blend565(P->surface, P->accent, P->is_dark ? 16 : 8);
            fill_rect(g_fb, 0, y, C_W, rh, band_bg);
            fill_rect(g_fb, 0, y, C_W, 1, P->separator);
            fill_rect(g_fb, 0, y + rh - 1, C_W, 1, P->separator);
            fill_rect(g_fb, 0, y, 5, rh, P->accent);

            int cov_w = 104, cov_h = rh - 24;
            draw_game_cover(g_fb, P, gi, RES_VAR_CARD, 18, y + 12, cov_w, cov_h, 0);

            /* Only reserve right gallery column if a real screenshot asset actually exists or is loading */
            int gal_w = 0;
            const char *gp = "";
            /* Without box art the cover slot already shows screenshot #0, so the side column uses #1
             * (or is dropped) instead of printing the same picture twice. */
            int gk = gm_has_cover(gi) ? 0 : 1;
            if (sd && sd->gallery_cnt > gk && !large) {
                gp = c3_dstr(sd, sd->gallery[gk].thumb_r565_off);
                if (!gp[0]) gp = c3_dstr(sd, sd->gallery[gk].path_off);
                const ResImgSlot *gslot = NULL;
                int gst = gp[0] ? res_art_query(gp, RES_VAR_CARD, 1, &gslot) : RES_ST_MISSING;
                if (gst == RES_ST_READY || gst == RES_ST_PENDING) gal_w = 136;
            }

            int rx = 18 + cov_w + 16;
            int rw = C_W - rx - (gal_w ? gal_w + 26 : 18);

            char badge[120], sc_b[64];
            if (find_verified_score_badge(sd, sc_b, sizeof(sc_b)))
                snprintf(badge, sizeof(badge), "%s  ·  %s", T(STR_DISCOVER_GAME), sc_b);
            else
                snprintf(badge, sizeof(badge), "%s  ·  %s", T(STR_DISCOVER_GAME), gm_plat_name(gi));
            draw_role_text(g_fb, rx, y + 10, rw, badge, P->accent, TYPE_BADGE);
            draw_role_text(g_fb, rx, y + 28, rw, gm_title(gi), P->text, TYPE_SECTION);

            if (sd) {
                const char *hk = (g_prefs.language == LANG_PT && sd->hook_pt_off)
                               ? c3_dstr(sd, sd->hook_pt_off) : c3_dstr(sd, sd->hook_en_off);
                const char *tr = (g_prefs.language == LANG_PT && sd->trivia_pt_off)
                               ? c3_dstr(sd, sd->trivia_pt_off) : c3_dstr(sd, sd->trivia_en_off);
                int ny = y + 54;
                if (hk[0]) { ny += draw_role_wrapped_clean(g_fb, rx, ny, rw, 2, hk, P->text, TYPE_META, vp_top, y + rh - 50); ny += 5; }
                if (tr[0] && ny + 18 < y + rh - 44) {
                    fill_rect(g_fb, rx, ny + 2, 2, 16, P->positive);
                    draw_role_wrapped_clean(g_fb, rx + 8, ny, rw - 8, 2, tr, P->text2, TYPE_BADGE, vp_top, y + rh - 44);
                }
            }

            if (gal_w > 0 && gp[0]) {
                int gx = C_W - 18 - gal_w;
                draw_path_art(g_fb, P, gp, RES_VAR_CARD, gx, y + 16, gal_w, 96, 1);
                char gcap[48];
                snprintf(gcap, sizeof(gcap), "%s (%d)", T(STR_GALLERY_TAB), (int)sd->gallery_cnt);
                draw_role_text(g_fb, gx, y + 116, gal_w, gcap, P->text2, TYPE_BADGE);
            }

            int btn_y = y + rh - 42;
            int b1w = 128;
            int b2w = typo_measure(TYPE_ACTION, T(STR_LEARN_STORY)) + 28;
            if (b2w < 164) b2w = 164;
            draw_primary_btn(g_fb, P, rx, btn_y, b1w, 32, T(STR_PLAY), row_foc && cur_col == 0, 0);
            hit_add(rx, btn_y, b1w, 32, HIT_HOME_SPOT_PLAY, gi, 0);
            draw_secondary_btn(g_fb, P, rx + b1w + 10, btn_y, b2w, 32, T(STR_LEARN_STORY), row_foc && cur_col == 1, 0);
            hit_add(rx + b1w + 10, btn_y, b2w, 32, HIT_HOME_SPOT_STORY, gi, 0);
        } else if (visible && (row->kind == HROW_GAME_SHELF || row->kind == HROW_JOURNEY_SHELF)) {
            /* DISCOVER MODE — Tactile Frameless Game-Box Shelf (No Repetitive Boxes Around Unfocused Covers!) */
            const char *stitle = (g_prefs.language == LANG_PT) ? row->title_pt : row->title_en;
            char cnt_s[24];
            snprintf(cnt_s, sizeof(cnt_s), "%d / %d", cur_col + 1, row->count);
            draw_shelf_heading(g_fb, P, 18, y, stitle, cnt_s, row_foc);

            int cy = y + 25, ch = rh - 26;
            int vis = large ? 2 : 4;
            int first = (cur_col >= vis) ? cur_col - vis + 1 : 0;
            int gap = 10;
            int cw = (C_W - 34 - gap * (vis - 1)) / vis;
            for (int k = 0; k < vis && first + k < row->count; k++) {
                int gi = row->items[first + k];
                int cx = 16 + k * (cw + gap);
                int foc = row_foc && (first + k == cur_col);
                int iy = cy;

                /* Same tile under every box (art aspects vary a lot); the focused one lifts to `raised`
                 * and gets the cursor. Same type role in both states so the row never jumps. */
                fill_rounded(g_fb, cx, iy, cw, ch, 8, foc ? P->raised : P->surface, 255);
                if (P->is_hc) stroke_rounded(g_fb, cx, iy, cw, ch, 8, 1, P->separator);
                if (foc) draw_focus_frame(g_fb, P, cx, iy, cw, ch, 8, 0);

                int art_h = ch - 44;
                draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cx + 5, iy + 5, cw - 10, art_h, 0);

                char eye[64], st[96];
                format_card_title(gm_title(gi), gm_series(gi), eye, sizeof(eye), st, sizeof(st));
                const char *disp_title = (st[0]) ? st : gm_title(gi);
                draw_role_text(g_fb, cx + 7, iy + art_h + 8, cw - 14, disp_title,
                               foc ? P->text : P->text2, TYPE_ACTION);
                {
                    const char *sub_txt = ((foc || row->kind == HROW_JOURNEY_SHELF) && row->sub[first + k][0])
                                        ? row->sub[first + k] : gm_plat_name(gi);
                    draw_role_text(g_fb, cx + 7, iy + art_h + 26, cw - 14, sub_txt, foc ? P->accent : P->text2, TYPE_BADGE);
                }
                hit_add(cx, cy, cw, ch, HIT_HOME_SHELF_ITEM, ri, first + k);
            }
        } else if (visible && row->kind == HROW_QUICKPICK) {
            const char *stitle = (g_prefs.language == LANG_PT) ? row->title_pt : row->title_en;
            char cnt_s[24];
            snprintf(cnt_s, sizeof(cnt_s), "%d / %d", cur_col + 1, row->count);
            draw_shelf_heading(g_fb, P, 18, y, stitle, cnt_s, row_foc);

            static const StrId qp_lbls[6] = {
                STR_PRESET_QUICK10, STR_PRESET_COUCH2P, STR_PRESET_DEEP_STORY,
                STR_PRESET_PUZZLE_CHILL, STR_PRESET_PTBR_GEMS, STR_MYSTERY_MODE
            };
            int cy = y + 25, ch = rh - 26;
            int vis = large ? 2 : 3;
            int first = (cur_col >= vis) ? cur_col - vis + 1 : 0;
            int gap = 10;
            int cw = (C_W - 34 - gap * (vis - 1)) / vis;
            for (int k = 0; k < vis && first + k < row->count; k++) {
                int slot = first + k;
                int cx = 16 + k * (cw + gap);
                int foc = row_foc && (slot == cur_col);
                int is_mys       = (slot == 5);
                int is_v6_voices = (slot == 6);
                int is_v6_ent    = (slot == 7);
                int is_v6_radar  = (slot == 8);
                int is_v6_br     = (slot == 9);
                uint16_t bar_c = is_mys ? P->warning : ((is_v6_voices || is_v6_br) ? P->positive : P->accent);
                fill_rounded(g_fb, cx, cy, cw, ch, 10, foc ? P->raised : P->surface, 255);
                fill_rounded(g_fb, cx, cy, 5, ch, 2, bar_c, 255);
                if (foc) draw_focus_frame(g_fb, P, cx, cy, cw, ch, 10, 0);
                else if (P->is_hc) stroke_rounded(g_fb, cx, cy, cw, ch, 10, 1, P->separator);

                const char *eyelbl = is_v6_radar  ? (g_prefs.language == LANG_PT ? "DESCOBERTA v6.1" : "DISCOVERY v6.1")
                                   : is_v6_br     ? (g_prefs.language == LANG_PT ? "ESTANTE BRASILEIRA" : "BRAZILIAN SHELF")
                                   : is_v6_voices ? (g_prefs.language == LANG_PT ? "COMUNIDADE & CAUSOS" : "VOICES & STORIES")
                                   : is_v6_ent    ? (g_prefs.language == LANG_PT ? "MUSEU CONECTADO" : "CONNECTED MUSEUM")
                                   : is_mys       ? (g_prefs.language == LANG_PT ? "DESAFIO · PÉROLA" : "HIDDEN GEM BLIND")
                                                  : (g_prefs.language == LANG_PT ? "3 SUGESTÕES" : "3 PICKS");
                const char *title_lbl = is_v6_radar  ? (g_prefs.language == LANG_PT ? "Radar de Pérolas" : "Hidden Gems Radar")
                                      : is_v6_br     ? (g_prefs.language == LANG_PT ? "Memórias do Brasil" : "Brazilian Memories")
                                      : is_v6_voices ? (g_prefs.language == LANG_PT ? "Voz do Sofá" : "Couch Voices")
                                      : is_v6_ent    ? (g_prefs.language == LANG_PT ? "Criadores & Empresas" : "Creators & Studios")
                                                     : T(qp_lbls[slot]);
                const char *sub_lbl = is_v6_radar  ? (g_prefs.language == LANG_PT ? "Joias explicadas por evidência >" : "Evidence-backed gems >")
                                    : is_v6_br     ? (g_prefs.language == LANG_PT ? "TecToy, locadoras e relatos >" : "TecToy, rentals & memories >")
                                    : is_v6_voices ? (g_prefs.language == LANG_PT ? "Pérolas, humor e Brasil >" : "Gems, humor & Brazil >")
                                    : is_v6_ent    ? (g_prefs.language == LANG_PT ? "Estúdios, autores e logos >" : "Studios, authors & logos >")
                                    : is_mys       ? (g_prefs.language == LANG_PT ? "Pistas de pérolas sem capa" : "Hidden gem clues & reveal")
                                                   : (g_prefs.language == LANG_PT ? "Abrir seleção >" : "Open shortlist >");
                draw_role_text(g_fb, cx + 14, cy + 10, cw - 22, eyelbl, bar_c, TYPE_BADGE);
                draw_role_text(g_fb, cx + 14, cy + 30, cw - 22, title_lbl, P->text, TYPE_ACTION);
                draw_role_text(g_fb, cx + 14, cy + ch - 22, cw - 22, sub_lbl, P->text2, TYPE_BADGE);
                hit_add(cx, cy, cw, ch, HIT_HOME_SHELF_ITEM, ri, slot);
            }
        } else if (visible && row->kind == HROW_SERIES_SHELF) {
            const char *stitle = (g_prefs.language == LANG_PT) ? row->title_pt : row->title_en;
            char cnt_s[24];
            snprintf(cnt_s, sizeof(cnt_s), "%d / %d", cur_col + 1, row->count);
            draw_shelf_heading(g_fb, P, 18, y, stitle, cnt_s, row_foc);

            int cy = y + 25, ch = rh - 26;
            int vis = large ? 2 : 3;
            int first = (cur_col >= vis) ? cur_col - vis + 1 : 0;
            int gap = 12;
            int cw = (C_W - 34 - gap * (vis - 1)) / vis;
            for (int k = 0; k < vis && first + k < row->count; k++) {
                int si = row->items[first + k];
                const SeriesBucket *sb = &g_series_list[si];
                int cx = 16 + k * (cw + gap);
                int foc = row_foc && (first + k == cur_col);
                int iy = cy + ((foc && !g_prefs.reduce_motion) ? -2 : 0);
                uint16_t bg  = (!P->is_hc && sb->theme) ? sb->theme->surface : (foc ? P->raised : P->surface);
                uint16_t fg  = (!P->is_hc && sb->theme) ? sb->theme->text    : P->text;
                uint16_t fg2 = (!P->is_hc && sb->theme) ? sb->theme->text2   : P->text2;
                uint16_t acc = (!P->is_hc && sb->theme) ? sb->theme->accent  : P->accent;
                fill_rounded(g_fb, cx, iy, cw, ch, 10, bg, 255);
                fill_rounded(g_fb, cx, iy, cw, 4, 2, acc, 255);
                if (foc) draw_focus_frame(g_fb, P, cx, iy, cw, ch, 10, 0);

                int mw = (cw - 24) / 2;
                for (int m = 0; m < 2 && m < sb->count; m++) {
                    draw_game_art(g_fb, P, sb->games[m], RES_VAR_THUMB,
                                  cx + 10 + m * (mw + 4), iy + 11, mw, ch - 56, 1);
                }
                const char *sname = (sb->theme && sb->theme->key[0] != '*') ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en) : sb->name;
                draw_role_text(g_fb, cx + 10, iy + ch - 41, cw - 20, sname, fg, TYPE_ACTION);
                char gcnt[48];
                i18n_fmt_games_count(sb->total_matching, gcnt, sizeof(gcnt));
                draw_role_text(g_fb, cx + 10, iy + ch - 21, cw - 20, gcnt, fg2, TYPE_BADGE);
                hit_add(cx, cy, cw, ch, HIT_HOME_SHELF_ITEM, ri, first + k);
            }
        } else if (visible && row->kind == HROW_MUSEUM_SHELF) {
            /* LEARN PREVIEW — Clean Editorial Tiles (Borderless Quiet Surface, Focus Lift) */
            const char *stitle = (g_prefs.language == LANG_PT) ? row->title_pt : row->title_en;
            char cnt_s[24];
            snprintf(cnt_s, sizeof(cnt_s), "%d / %d", cur_col + 1, row->count);
            draw_shelf_heading(g_fb, P, 18, y, stitle, cnt_s, row_foc);

            int cy = y + 25, ch = rh - 26;
            int vis = 2;
            int first = (cur_col >= vis) ? cur_col - vis + 1 : 0;
            int gap = 12;
            int cw = (C_W - 34 - gap) / 2;
            for (int k = 0; k < vis && first + k < row->count; k++) {
                int ei = row->items[first + k];
                const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[ei];
                int cx = 16 + k * (cw + gap);
                int foc = row_foc && (first + k == cur_col);
                fill_rounded(g_fb, cx, cy, cw, ch, 8, foc ? P->raised : P->surface, 255);
                fill_rect(g_fb, cx, cy + 10, 3, ch - 20, foc ? P->accent : P->separator);
                if (foc) draw_focus_frame(g_fb, P, cx, cy, cw, ch, 8, 0);

                int tx = cx + 12;
                int picked_gi = -1;
                for (uint16_t j = 0; j < ex->game_count; j++) {
                    uint32_t cgi = g_cdb3.exhibit_games[ex->game_start + j];
                    if (cgi < g_cdb3.game_count && gm_has_cover((int)cgi)) { picked_gi = (int)cgi; break; }
                }
                if (picked_gi < 0 && ex->game_count > 0) picked_gi = (int)g_cdb3.exhibit_games[ex->game_start];
                if (picked_gi >= 0 && picked_gi < gm_count()) {
                    draw_game_cover(g_fb, P, picked_gi, RES_VAR_THUMB, cx + 10, cy + 12, 66, ch - 24, 0);
                    tx = cx + 84;
                }
                int tw = (cx + cw) - tx - 10;
                char tag[64];
                snprintf(tag, sizeof(tag), "%s · %s",
                         g_prefs.language == LANG_PT ? c3_str(ex->cat_pt_str) : c3_str(ex->cat_en_str),
                         c3_str(ex->era_str));
                draw_role_text(g_fb, tx, cy + 10, tw, tag, P->accent, TYPE_BADGE);
                const char *et = g_prefs.language == LANG_PT ? c3_str(ex->title_pt_str) : c3_str(ex->title_en_str);
                draw_role_wrapped_clean(g_fb, tx, cy + 28, tw, 3, et, P->text, TYPE_ACTION, vp_top, cy + ch - 8);
                hit_add(cx, cy, cw, ch, HIT_HOME_SHELF_ITEM, ri, first + k);
            }
        } else if (visible && row->kind == HROW_END_CTA) {
            fill_rect(g_fb, 16, y, C_W - 32, 1, P->separator);
            if (row_foc) {
                fill_rounded(g_fb, 16, y + 6, C_W - 32, rh - 10, 10, P->raised, 255);
                draw_focus_frame(g_fb, P, 16, y + 6, C_W - 32, rh - 10, 10, 0);
            }
            char sub_l[80];
            i18n_fmt_games_count(gm_count(), sub_l, sizeof(sub_l));
            draw_role_text(g_fb, 28, y + 16, C_W - 230, T(STR_EXPLORE_FULL_LIBRARY), P->text, TYPE_SECTION);
            draw_role_text(g_fb, 28, y + 44, C_W - 230, sub_l, P->text2, TYPE_META);
            draw_primary_btn(g_fb, P, C_W - 192, y + 24, 164, 34, T(STR_NAV_LIBRARY), row_foc, 0);
            hit_add(16, y + 6, C_W - 32, rh - 10, HIT_TOP_TAB, 1, 0);
        }

        y += rh + 14;
    }

    render_top_bar(P);
    if (g_home_scroll_y > 0)
        draw_scrollbar(g_fb, P, C_W - 8, 44, C_H - 84, g_home_scroll_y, total_h, C_H - 76);

    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        if (g_st.focus_zone == 1 && g_home_rows[g_st.sel].kind == HROW_VAULT_PORTALS) {
            int pt = g_prefs.language == LANG_PT;
            int x = draw_action_hint(g_fb, P, 14, fy + 7, "◀ ▶", pt ? "Escolher destino" : "Choose destination");
            x = draw_action_hint(g_fb, P, x, fy + 7, glyph_confirm(), pt ? "Entrar" : "Enter");
            x = draw_action_hint(g_fb, P, x, fy + 7, "X", T(STR_SEARCH));
            draw_action_hint(g_fb, P, x, fy + 7, glyph_back(), T(STR_BACK));
            return;
        }
        if (g_st.focus_zone == 1 && g_home_rows[g_st.sel].kind == HROW_HERO) {
            const HomeRow *lead = &g_home_rows[g_st.sel];
            int x = 14;
            if (lead->count > 1)
                x = draw_action_hint(g_fb, P, x, fy + 7, "◀ ▶", g_prefs.language == LANG_PT ? "Escolher jogo" : "Pick a game");
            x = draw_action_hint(g_fb, P, x, fy + 7, "X", T(STR_SEARCH));
            x = draw_action_hint(g_fb, P, x, fy + 7, "SEL", T(STR_SURPRISE_ME));
            if (gm_count() > lead->count) {
                int end = draw_action_hint(g_fb, P, x, fy + 7, "START", g_prefs.language == LANG_PT ? "Trocar jogos" : "New picks");
                hit_add(x, fy, end - x, 32, HIT_HOME_REFRESH, 0, 0);
            }
            return;
        }
        int pill_left = draw_random_discover_pill(P, fy, 0);
        int max_x = pill_left - 8;
        int fx = 14;
        const char *h_keys[4] = { glyph_confirm(), "Y", "X", glyph_back() };
        HomeRowKind kind = g_home_rows[g_st.sel].kind;
        int game = g_st.focus_zone == 1 && (kind == HROW_GAME_SHELF ||
                   ((kind == HROW_AI_NEXT || kind == HROW_SPOTLIGHT) && g_home_row_sel[g_st.sel] == 0));
        int info = g_st.focus_zone == 1 && (game || kind == HROW_JOURNEY_SHELF || kind == HROW_SPOTLIGHT || kind == HROW_AI_NEXT);
        const char *h_lbls[4] = { game ? T(STR_PLAY) : T(STR_CONFIRM), info ? T(STR_GAME_DETAILS) : NULL,
                                  T(STR_SEARCH), g_st.sel > 0 ? T(STR_BACK) : NULL };
        for (int hi = 0; hi < 4; hi++) {
            if (!h_lbls[hi]) continue;
            int kw = typo_measure(TYPE_BADGE, h_keys[hi]) + 10;
            if (kw < 20) kw = 20;
            int need = kw + 5 + typo_measure(TYPE_META, h_lbls[hi]);
            if (fx + need <= max_x)
                fx = draw_action_hint(g_fb, P, fx, fy + 7, h_keys[hi], h_lbls[hi]);
        }
    }
}

#endif /* CURATOR_V5_HOME_H */
