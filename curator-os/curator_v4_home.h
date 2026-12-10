/*
 * curator_v4_home.h — Vertical Discovery Home Feed + "Conheça este jogo" Editorial Spotlights
 *
 * Implements Requirements #2 & #3:
 *   - Dominant Last-Played Hero at top (Continue only with valid save state, else Play + Details)
 *   - Pressing DOWN from Play OR Details moves smoothly to Row 1 (first discovery shelf)
 *   - Vertical scrollable feed of deduplicated shelves + interleaved "Discover this game" spotlights
 *   - Memorized horizontal column per shelf; UP/DOWN preserves nearest column
 *   - Smart franchise subtitle formatting (no indistinguishable "The Legend of Zelda - Or..." cards!)
 *   - Atmospheric "Discover Series" shelf linking directly to Castlevania / Mario / Zelda / Mega Man / etc.
 *   - Honest end-of-feed CTA to Explore the full Library (no fake infinite loop, no surprise console menu)
 */
#ifndef CURATOR_V4_HOME_H
#define CURATOR_V4_HOME_H

typedef enum {
    HROW_HERO = 0,
    HROW_GAME_SHELF,
    HROW_SPOTLIGHT,
    HROW_SERIES_SHELF,
    HROW_MUSEUM_SHELF,
    HROW_END_CTA
} HomeRowKind;

#define HOME_MAX_ROWS  12
#define HOME_MAX_ITEMS 14

typedef struct {
    HomeRowKind kind;
    char        title_en[80];
    char        title_pt[80];
    int         items[HOME_MAX_ITEMS]; /* game indices, series indices, or exhibit indices */
    char        sub[HOME_MAX_ITEMS][64];
    int         count;
    int         spotlight_gi;
    int         height;
} HomeRow;

static HomeRow g_home_rows[HOME_MAX_ROWS];
static int     g_home_row_cnt = 0;
static int     g_home_row_sel[HOME_MAX_ROWS]; /* memorized horizontal col per row */
static int     g_home_scroll_y = 0;
static int     g_home_dirty = 1;
static int     g_home_session_seed = 0;

/* Shared Series Registry built once from CDB2 + catalog (ordered with flagship themed series first!) */
#define MAX_SERIES_CATALOG 96
typedef struct {
    char name[64];
    int  games[48];
    int  count;
    int  year_min;
    int  year_max;
    const SeriesTheme *theme;
} SeriesBucket;

static SeriesBucket g_series_list[MAX_SERIES_CATALOG];
static int          g_series_count = 0;
static int          g_random_series_idx = 0;

static int pick_random_series(int avoid_idx) {
    if (g_series_count <= 0) return 0;
    if (g_series_count == 1) return 0;
    static unsigned s_rng = 0;
    if (s_rng == 0) s_rng = (unsigned)time(NULL) ^ (unsigned)(g_home_session_seed * 2654435761u) ^ 0xA53C91u;
    int cand = 0;
    for (int tries = 0; tries < 8; tries++) {
        s_rng = s_rng * 1664525u + 1013904223u;
        cand = (int)((s_rng >> 8) % (unsigned)g_series_count);
        if (cand != avoid_idx) break;
    }
    return cand;
}

/* Determine prestige tier: 2 = Masterpiece (flagship critic/player score or collection+gallery),
 * 1 = Classic (in any editorial collection or gem pick), 0 = standard. */
static int game_prestige_tier(int gi) {
    if (gi < 0 || gi >= g_game_count) return 0;
    const CuratorGame *g = &g_games[gi];
    const CdbGame *cg = cdb_find_game(g->id);
    int in_col = 0;
    for (int c = 0; c < g_collection_count && !in_col; c++) {
        for (int k = 0; k < g_collections[c].game_count; k++) {
            if (g_collections[c].game_idx[k] == gi) { in_col = 1; break; }
        }
    }
    int has_score = 0;
    if (cg && cg->opinion_count > 0) {
        for (uint16_t i = 0; i < cg->opinion_count; i++) {
            const char *sc = cdb_str(g_cdb.opinions[cg->opinion_start + i].score_str);
            if (sc && *sc) { has_score = 1; break; }
        }
    }
    if (has_score || (in_col && cg && cg->gallery_count >= 3)) return 2;
    if (in_col || (cg && (cg->flags & CDB_FLAG_GEM_PICK))) return 1;
    return 0;
}

static void build_series_catalog(void) {
    g_series_count = 0;
    /* 1. Seed all 56 handcrafted themed series first in curated order so Castlevania, Mega Man,
     *    Super Mario, Zelda, Sonic, Metroid & 50+ iconic series shine! */
    for (int t = 0; t < SERIES_THEME_COUNT && g_series_count < MAX_SERIES_CATALOG; t++) {
        const SeriesTheme *th = &g_series_themes[t];
        SeriesBucket b;
        memset(&b, 0, sizeof(b));
        strncpy(b.name, th->name_en, sizeof(b.name) - 1);
        b.theme = th;
        b.year_min = 9999; b.year_max = 0;
        for (int i = 0; i < g_game_count && b.count < 48; i++) {
            const CuratorGame *g = &g_games[i];
            const char *ser = cdb_game_series(g->id);
            int hit = 0;
            if (ser[0] && strcasestr(ser, th->key)) hit = 1;
            else if (strcasestr(g->title, th->key)) hit = 1;
            else if (th->alt_key && ser[0] && strcasestr(ser, th->alt_key)) hit = 1;
            else if (th->alt_key && strcasestr(g->title, th->alt_key)) hit = 1;
            else if (strcmp(th->key, "Super Mario") == 0 && strcasestr(g->title, "Yoshi's Island")) hit = 1;
            if (hit) {
                b.games[b.count++] = i;
                if (g->year > 0 && g->year < b.year_min) b.year_min = g->year;
                if (g->year > b.year_max) b.year_max = g->year;
            }
        }
        if (b.count >= 1) {
            /* Sort chronologically (earliest release first!) */
            for (int a = 0; a < b.count - 1; a++) {
                for (int c = a + 1; c < b.count; c++) {
                    int ya = g_games[b.games[a]].year ? g_games[b.games[a]].year : 9999;
                    int yc = g_games[b.games[c]].year ? g_games[b.games[c]].year : 9999;
                    if (yc < ya || (yc == ya && strcasecmp(g_games[b.games[c]].title, g_games[b.games[a]].title) < 0)) {
                        int tmp = b.games[a]; b.games[a] = b.games[c]; b.games[c] = tmp;
                    }
                }
            }
            g_series_list[g_series_count++] = b;
        }
    }

    /* 2. Add any other multi-game franchises from CDB2 so we always exceed 50+ Discover Series! */
    for (int i = 0; i < g_game_count && g_series_count < MAX_SERIES_CATALOG; i++) {
        const char *ser = cdb_game_series(g_games[i].id);
        if (!ser || !*ser) continue;
        int exists = 0;
        for (int s = 0; s < g_series_count; s++) {
            if (strcasecmp(g_series_list[s].name, ser) == 0 ||
                (g_series_list[s].theme && (strcasestr(ser, g_series_list[s].theme->key) ||
                 (g_series_list[s].theme->alt_key && strcasestr(ser, g_series_list[s].theme->alt_key))))) {
                exists = 1; break;
            }
        }
        if (exists) continue;
        SeriesBucket b;
        memset(&b, 0, sizeof(b));
        strncpy(b.name, ser, sizeof(b.name) - 1);
        b.theme = series_find_theme(ser);
        b.year_min = 9999; b.year_max = 0;
        for (int j = i; j < g_game_count && b.count < 48; j++) {
            const char *s2 = cdb_game_series(g_games[j].id);
            if (s2[0] && strcasecmp(s2, ser) == 0) {
                b.games[b.count++] = j;
                if (g_games[j].year > 0 && g_games[j].year < b.year_min) b.year_min = g_games[j].year;
                if (g_games[j].year > b.year_max) b.year_max = g_games[j].year;
            }
        }
        if (b.count >= 2) {
            g_series_list[g_series_count++] = b;
        }
    }
    if (g_series_count > 0) g_random_series_idx = pick_random_series(-1);
}

/* Vibrant Random "Discover <Series>" Quick-Open Pill Button pinned at the right of the bottom bar! */
static void draw_random_discover_pill(const CuratorPalette *P, int fy, int is_next_mode) {
    if (g_series_count <= 0) return;
    if (g_random_series_idx < 0 || g_random_series_idx >= g_series_count)
        g_random_series_idx = 0;
    const SeriesBucket *sb = &g_series_list[g_random_series_idx];
    const char *sname = sb->theme
        ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en)
        : sb->name;
    char lbl[72];
    if (is_next_mode) {
        snprintf(lbl, sizeof(lbl), "%s: %s",
                 g_prefs.language == LANG_PT ? "Próxima" : "Next", sname);
    } else {
        snprintf(lbl, sizeof(lbl), "%s %s",
                 g_prefs.language == LANG_PT ? "Descubra" : "Discover", sname);
    }
    int max_text_w = 182;
    int tw = typo_measure(TYPE_BADGE, lbl);
    if (tw > max_text_w) tw = max_text_w;
    int pill_w = 24 + 14 + tw + 12; /* [R2] + star + text + pad */
    int px = C_W - 10 - pill_w;
    int py = fy + 4;
    int ph = 24;

    uint16_t bg = (!P->is_hc && sb->theme) ? sb->theme->surface : P->raised;
    uint16_t acc = (!P->is_hc && sb->theme) ? sb->theme->accent : P->accent;
    uint16_t fg = (!P->is_hc && sb->theme) ? sb->theme->text : P->text;
    fill_rounded(g_fb, px, py, pill_w, ph, 7, bg, 255);
    stroke_rounded(g_fb, px, py, pill_w, ph, 7, 1, acc);
    /* [R2] mini cap inside the pill */
    fill_rounded(g_fb, px + 3, py + 3, 22, 18, 4, acc, 255);
    draw_role_text(g_fb, px + 6, py + 4, 18, "R2", (!P->is_hc && sb->theme) ? sb->theme->on_accent : P->on_accent, TYPE_BADGE);
    icon_star(g_fb, px + 28, py + 6, acc, 1);
    draw_role_text(g_fb, px + 42, py + 4, max_text_w, lbl, fg, TYPE_BADGE);
    hit_add(px, fy, pill_w + 10, 32, HIT_RANDOM_SERIES, g_random_series_idx, 0);
}

static int find_series_for_game(int gi) {
    if (gi < 0 || gi >= g_game_count) return -1;
    for (int s = 0; s < g_series_count; s++) {
        for (int k = 0; k < g_series_list[s].count; k++) {
            if (g_series_list[s].games[k] == gi) return s;
        }
    }
    return -1;
}

/* Helper: check if a game title is a near-duplicate of any already-used game in recent shelves */
static int home_is_dup(int gi, const int *used, int used_cnt) {
    for (int i = 0; i < used_cnt; i++) {
        if (used[i] == gi) return 1;
        /* Avoid putting e.g. SNES Aladdin right next to GBA Aladdin in the same shelf */
        if (strcasecmp(g_games[used[i]].title, g_games[gi].title) == 0) return 1;
    }
    return 0;
}

static int pick_spotlight_game(const int *used, int used_cnt, int offset) {
    /* Prefer available games that have: cover + gallery screenshot + verified opinion/story! */
    int pool[128], pcnt = 0;
    for (int i = 0; i < g_game_count && pcnt < 128; i++) {
        const CuratorGame *g = &g_games[i];
        if (!g->available || home_is_dup(i, used, used_cnt)) continue;
        if (!db_game_active_cover(g)[0]) continue;
        const CdbGame *cg = cdb_find_game(g->id);
        if (!cg) continue;
        if (cg->gallery_count > 0 && (g->hook_pt[0] || g->hook_en[0]) && (g->trivia_pt[0] || g->trivia_en[0])) {
            pool[pcnt++] = i;
        }
    }
    if (pcnt == 0) {
        for (int i = 0; i < g_game_count && pcnt < 128; i++) {
            if (g_games[i].available && !home_is_dup(i, used, used_cnt) && db_game_active_cover(&g_games[i])[0])
                pool[pcnt++] = i;
        }
    }
    if (pcnt == 0) return -1;
    int idx = (g_home_session_seed + offset * 7) % pcnt;
    if (idx < 0) idx += pcnt;
    return pool[idx];
}

static void build_home_feed(void) {
    g_home_row_cnt = 0;
    int used[128], ucnt = 0;
    int large = g_prefs.text_large;

    int hero_gi = find_hero_game();
    if (hero_gi >= 0) used[ucnt++] = hero_gi;

    /* ROW 0: Dominant Last-Played Hero */
    {
        HomeRow *r = &g_home_rows[g_home_row_cnt++];
        memset(r, 0, sizeof(*r));
        r->kind = HROW_HERO;
        r->spotlight_gi = hero_gi;
        r->count = 2; /* 0=Play/Continue, 1=Game details */
        r->height = large ? 196 : 182;
    }

    /* ROW 1: "Because you played <Hero>" (only if real play history/relations) OR "Curated for you" */
    if (hero_gi >= 0 && g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_GAME_SHELF;
        r.height = large ? 176 : 164;
        int has_history = (g_games[hero_gi].recent_rank > 0 || g_games[hero_gi].playtime_sec > 0);
        const CdbGame *hcg = cdb_find_game(g_games[hero_gi].id);
        if (has_history && hcg && hcg->edge_count > 0) {
            snprintf(r.title_en, sizeof(r.title_en), "Because you played %s", g_games[hero_gi].title);
            snprintf(r.title_pt, sizeof(r.title_pt), "Porque você jogou %s", g_games[hero_gi].title);
            for (uint16_t e = 0; e < hcg->edge_count && r.count < 10; e++) {
                const CdbEdge *ed = &g_cdb.edges[hcg->edge_start + e];
                int gi = db_find_by_id(cdb_str(ed->target_id_str));
                if (gi >= 0 && g_games[gi].available && !home_is_dup(gi, used, ucnt)) {
                    r.items[r.count] = gi;
                    const char *rs = (g_prefs.language == LANG_PT && ed->reason_pt_str)
                                   ? cdb_str(ed->reason_pt_str) : cdb_str(ed->reason_en_str);
                    strncpy(r.sub[r.count], rs, sizeof(r.sub[0]) - 1);
                    r.count++;
                    if (ucnt < 128) used[ucnt++] = gi;
                }
            }
        }
        if (r.count < 3) {
            snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_CURATOR_SELECTION]);
            snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_CURATOR_SELECTION]);
            for (int i = 0; i < g_game_count && r.count < 10; i++) {
                const CuratorGame *g = &g_games[i];
                if (!g->available || home_is_dup(i, used, ucnt) || !db_game_active_cover(g)[0]) continue;
                const CdbGame *cg = cdb_find_game(g->id);
                if (cg && (cg->gallery_count > 0 || (cg->flags & CDB_FLAG_GEM_PICK))) {
                    r.items[r.count] = i;
                    snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s", db_platform_name(g->platform));
                    r.count++;
                    if (ucnt < 128) used[ucnt++] = i;
                }
            }
        }
        if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 2: "Games you haven't tried yet" (unplayed gems with covers, deduplicated) */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_GAME_SHELF;
        r.height = large ? 176 : 164;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_HAVENT_TRIED_YET]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_HAVENT_TRIED_YET]);
        for (int i = 0; i < g_game_count && r.count < 10; i++) {
            int idx = (i + g_home_session_seed * 13) % g_game_count;
            const CuratorGame *g = &g_games[idx];
            if (!g->available || g->recent_rank > 0 || g->playtime_sec > 0) continue;
            if (home_is_dup(idx, used, ucnt) || !db_game_active_cover(g)[0]) continue;
            if (!g->hook_pt[0] && !g->hook_en[0]) continue;
            r.items[r.count] = idx;
            snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s · %d", db_platform_name(g->platform), g->year);
            r.count++;
            if (ucnt < 128) used[ucnt++] = idx;
        }
        if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 3: Editorial Spotlight Module #1 — "Conheça este jogo / Discover this game" */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        int sp1 = pick_spotlight_game(used, ucnt, 0);
        if (sp1 >= 0) {
            HomeRow *r = &g_home_rows[g_home_row_cnt++];
            memset(r, 0, sizeof(*r));
            r->kind = HROW_SPOTLIGHT;
            r->spotlight_gi = sp1;
            r->count = 2; /* 0=Play, 1=Read its story */
            r->height = large ? 198 : 186;
            if (ucnt < 128) used[ucnt++] = sp1;
        }
    }

    /* ROW 4: "Descubra a série / Discover series" (Castlevania, Super Mario, Zelda, Mega Man, Sonic, Metroid...) */
    if (g_series_count > 0 && g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_SERIES_SHELF;
        r.height = large ? 168 : 156;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_DISCOVER_SERIES]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_DISCOVER_SERIES]);
        for (int s = 0; s < g_series_count && r.count < HOME_MAX_ITEMS; s++) {
            r.items[r.count++] = s;
        }
        g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 5: Favorites (ONLY shown if user actually has favorites!) */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_GAME_SHELF;
        r.height = large ? 176 : 164;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_FAVORITES]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_FAVORITES]);
        for (int i = 0; i < g_game_count && r.count < 12; i++) {
            if (g_games[i].favorite && g_games[i].available) {
                r.items[r.count] = i;
                snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s", db_platform_name(g_games[i].platform));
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
        for (int c = 0; c < g_collection_count && r.count < 10; c++) {
            for (int k = 0; k < g_collections[c].game_count && r.count < 10; k++) {
                int gi = g_collections[c].game_idx[k];
                if (g_games[gi].available && !home_is_dup(gi, used, ucnt) && db_game_active_cover(&g_games[gi])[0]) {
                    r.items[r.count] = gi;
                    snprintf(r.sub[r.count], sizeof(r.sub[0]), "%s · %d", db_platform_name(g_games[gi].platform), g_games[gi].year);
                    r.count++;
                    if (ucnt < 128) used[ucnt++] = gi;
                }
            }
        }
        if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 7: Editorial Spotlight Module #2 — "Conheça este jogo / Discover this game" */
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

    /* ROW 8: Play Together (2P / Couch Co-op) */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_GAME_SHELF;
        r.height = large ? 176 : 164;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_PLAY_TOGETHER]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_PLAY_TOGETHER]);
        for (int i = 0; i < g_game_count && r.count < 10; i++) {
            const CuratorGame *g = &g_games[i];
            if (!g->available || home_is_dup(i, used, ucnt) || !db_game_active_cover(g)[0]) continue;
            if (cdb_game_flags(g->id) & CDB_FLAG_2P_COUCH) {
                r.items[r.count] = i;
                snprintf(r.sub[r.count], sizeof(r.sub[0]), "2P · %s", db_platform_name(g->platform));
                r.count++;
                if (ucnt < 128) used[ucnt++] = i;
            }
        }
        if (r.count > 0) g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 9: Discoveries from the Museum (visual cover-led exhibition shelf!) */
    if (g_cdb.loaded && g_cdb.hdr.exhibit_count > 0 && g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_MUSEUM_SHELF;
        r.height = large ? 156 : 146;
        snprintf(r.title_en, sizeof(r.title_en), "%s", STR_EN[STR_MUSEUM_DISCOVERIES]);
        snprintf(r.title_pt, sizeof(r.title_pt), "%s", STR_PT[STR_MUSEUM_DISCOVERIES]);
        int n = (int)g_cdb.hdr.exhibit_count;
        if (n > 10) n = 10;
        for (int e = 0; e < n; e++) r.items[r.count++] = e;
        g_home_rows[g_home_row_cnt++] = r;
    }

    /* ROW 10: Honest End-of-Feed CTA -> Explore the full Library */
    if (g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow *r = &g_home_rows[g_home_row_cnt++];
        memset(r, 0, sizeof(*r));
        r->kind = HROW_END_CTA;
        r->count = 1;
        r->height = 84;
    }

    g_home_dirty = 0;
}

/* Helper: find first numeric verified score string (Critic or Player) for a game */
static int find_verified_score_badge(const char *game_id, char *out, size_t sz) {
    if (out && sz) out[0] = '\0';
    const CdbGame *cg = cdb_find_game(game_id);
    if (!cg || !cg->opinion_count) return 0;
    for (uint16_t i = 0; i < cg->opinion_count; i++) {
        const CdbOpinion *op = &g_cdb.opinions[cg->opinion_start + i];
        const char *sc = cdb_str(op->score_str);
        if (sc && *sc) {
            snprintf(out, sz, "%s · %s", cdb_str(op->source_str), sc);
            return 1;
        }
    }
    return 0;
}

/* Helper: draw 2 miniature representative covers for a Console Card in Library! */
static void draw_console_cover_mosaic(const CuratorPalette *P, const char *plat_id, int x, int y, int w, int h) {
    int found[2] = {-1, -1}, fc = 0;
    for (int i = 0; i < g_game_count && fc < 2; i++) {
        const CuratorGame *g = &g_games[i];
        if (!g->available || strcmp(g->platform, plat_id) != 0) continue;
        if (db_game_active_cover(g)[0] && (g->favorite || g->story_en[0])) {
            found[fc++] = i;
        }
    }
    if (fc < 2) {
        for (int i = 0; i < g_game_count && fc < 2; i++) {
            if (g_games[i].available && strcmp(g_games[i].platform, plat_id) == 0 &&
                db_game_active_cover(&g_games[i])[0] && i != found[0]) {
                found[fc++] = i;
            }
        }
    }
    int cw = (w - 6) / 2;
    for (int k = 0; k < fc; k++) {
        const CuratorGame *g = &g_games[found[k]];
        draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                       x + k * (cw + 6), y, cw, h, 1, 1);
    }
}

/* Helper: get top Y of a Home row */
static int home_row_top_y(int row_idx) {
    int y = 52;
    if (g_force_storage_err || !g_storage_ok) y += 72;
    for (int i = 0; i < row_idx && i < g_home_row_cnt; i++) {
        y += g_home_rows[i].height + 12;
    }
    return y;
}

static void home_ensure_row_visible(int row_idx) {
    if (row_idx <= 0) { g_home_scroll_y = 0; return; }
    int ry = home_row_top_y(row_idx);
    int rh = g_home_rows[row_idx].height;
    int vp_top = 48;
    int vp_bot = C_H - 36;
    int screen_y = ry - g_home_scroll_y;
    if (screen_y < vp_top) {
        g_home_scroll_y = ry - vp_top;
    } else if (screen_y + rh > vp_bot) {
        g_home_scroll_y = ry + rh - vp_bot + 6;
    }
    if (g_home_scroll_y < 0) g_home_scroll_y = 0;
}

static void render_home(const CuratorPalette *P) {
    if (g_home_dirty) build_home_feed();
    int large = g_prefs.text_large;
    if (g_st.sel >= g_home_row_cnt) g_st.sel = g_home_row_cnt > 0 ? g_home_row_cnt - 1 : 0;
    if (g_st.focus_zone == 1) home_ensure_row_visible(g_st.sel);

    int vp_top = 45;
    int vp_bot = C_H - 33;
    int y = 52 - g_home_scroll_y;

    /* Disconnected storage recovery banner */
    if (g_force_storage_err || !g_storage_ok) {
        if (y + 64 > vp_top && y < vp_bot) {
            draw_card(g_fb, P, 16, y, C_W - 32, 62, 10, 0);
            fill_rounded(g_fb, 16, y, 6, 62, 3, P->error, 255);
            draw_role_text(g_fb, 32, y + 8, C_W - 60, T(STR_STORAGE_DISCONNECTED), P->error, TYPE_ACTION);
            draw_role_text(g_fb, 32, y + 32, C_W - 60, T(STR_STORAGE_DISCONNECTED_DESC), P->text2, TYPE_META);
        }
        y += 72;
    }

    int total_h = 8;
    for (int ri = 0; ri < g_home_row_cnt; ri++) {
        const HomeRow *row = &g_home_rows[ri];
        int rh = row->height;
        total_h += rh + 12;
        int visible = (y + rh > vp_top && y < vp_bot);
        int row_foc = (g_st.focus_zone == 1 && g_st.sel == ri);
        int cur_col = g_home_row_sel[ri];
        if (cur_col >= row->count) cur_col = row->count > 0 ? row->count - 1 : 0;
        if (cur_col < 0) cur_col = 0;
        g_home_row_sel[ri] = cur_col;

        if (visible && row->kind == HROW_HERO && row->spotlight_gi >= 0) {
            const CuratorGame *hg = &g_games[row->spotlight_gi];
            draw_card(g_fb, P, 16, y, C_W - 32, rh, 12, 0);
            fill_rounded(g_fb, 16, y, 6, rh, 3, platform_accent_color(hg->platform, P->is_dark), 255);

            int aw = large ? 142 : 158, ah = rh - 24;
            draw_art_frame(g_fb, P, db_game_active_cover(hg), hg->title, hg->platform,
                           30, y + 12, aw, ah, 1, 0);
            hit_add(30, y + 12, aw, ah, HIT_HOME_HERO_DETAIL, row->spotlight_gi, 0);

            int rx = 30 + aw + 16;
            int rw = (C_W - 32) - (rx - 16) - 14;
            int htier = game_prestige_tier(row->spotlight_gi);
            char eye[128];
            if (hg->year > 0) snprintf(eye, sizeof(eye), "%s  ·  %d", db_platform_name(hg->platform), hg->year);
            else snprintf(eye, sizeof(eye), "%s", db_platform_name(hg->platform));
            draw_role_text(g_fb, rx, y + 12, htier ? rw - 114 : rw, eye, P->text2, TYPE_META);
            if (htier > 0) {
                draw_classic_badge(g_fb, P, C_W - 142, y + 10, htier >= 2);
            }
            draw_role_text(g_fb, rx, y + 33, rw, hg->title, P->text, TYPE_SECTION);

            char meta[160];
            if (hg->playtime_sec > 0) {
                char pt[40]; i18n_fmt_playtime(hg->playtime_sec, pt, sizeof(pt));
                snprintf(meta, sizeof(meta), "%s  ·  %s", db_game_active_edition(hg), pt);
            } else {
                snprintf(meta, sizeof(meta), "%s  ·  %s", db_game_active_edition(hg),
                         hg->has_savestate ? T(STR_SESSION_SAVED) : T(STR_NO_SESSION_SAVED));
            }
            draw_role_text(g_fb, rx, y + 60, rw, meta, P->positive, TYPE_META);

            const char *hk = (g_prefs.language == LANG_PT && hg->hook_pt[0]) ? hg->hook_pt : hg->hook_en;
            if (hk[0] && !large) {
                draw_role_wrapped(g_fb, rx, y + 84, rw, 2, hk, P->text2, TYPE_META, vp_top, y + rh - 48);
            }

            int btn_y = y + rh - 44;
            const char *cta = (!g_storage_ok || g_force_storage_err) ? T(STR_RETRY_STORAGE)
                            : (hg->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY));
            int bw1 = typo_measure(TYPE_ACTION, cta) + 34;
            if (bw1 < 164) bw1 = 164;
            if (bw1 > rw - 116) bw1 = rw - 116;
            draw_primary_btn(g_fb, P, rx, btn_y, bw1, 34, cta, row_foc && cur_col == 0, 0);
            icon_play(g_fb, rx + 12, btn_y + 11, P->on_accent);
            hit_add(rx, btn_y, bw1, 34, HIT_HOME_HERO_PLAY, row->spotlight_gi, 0);

            int bw2 = rw - bw1 - 10;
            if (bw2 >= 80) {
                draw_secondary_btn(g_fb, P, rx + bw1 + 10, btn_y, bw2, 34, T(STR_GAME_DETAILS),
                                   row_foc && cur_col == 1, 0);
                hit_add(rx + bw1 + 10, btn_y, bw2, 34, HIT_HOME_HERO_DETAIL, row->spotlight_gi, 0);
            }
        } else if (visible && row->kind == HROW_SPOTLIGHT && row->spotlight_gi >= 0) {
            /* "Conheça este jogo / Discover this game" Editorial Spotlight Card */
            const CuratorGame *sg = &g_games[row->spotlight_gi];
            const CdbGame *scg = cdb_find_game(sg->id);
            draw_card(g_fb, P, 16, y, C_W - 32, rh, 12, row_foc);
            fill_rounded(g_fb, 16, y, 6, rh, 3, P->accent, 255);

            /* Left: Recognizable Cover + contextual gameplay thumbnail when available */
            int cov_w = 104, cov_h = rh - 24;
            draw_art_frame(g_fb, P, db_game_active_cover(sg), sg->title, sg->platform,
                           28, y + 12, cov_w, cov_h, 1, 0);

            int rx = 28 + cov_w + 14;
            int has_gal = (scg && scg->gallery_count > 0);
            int gal_w = (has_gal && !large) ? 132 : 0;
            int rw = (C_W - 32) - (rx - 16) - (gal_w ? gal_w + 18 : 14);

            /* Top eyebrow: "CONHEÇA ESTE JOGO · <Score Badge if verified>" + Classic prestige tag */
            char badge[120], sc_b[64];
            if (find_verified_score_badge(sg->id, sc_b, sizeof(sc_b)))
                snprintf(badge, sizeof(badge), "%s  ·  %s", T(STR_DISCOVER_GAME), sc_b);
            else
                snprintf(badge, sizeof(badge), "%s  ·  %s", T(STR_DISCOVER_GAME), db_platform_name(sg->platform));
            draw_role_text(g_fb, rx, y + 10, rw, badge, P->accent, TYPE_BADGE);
            draw_role_text(g_fb, rx, y + 28, rw, sg->title, P->text, TYPE_SECTION);
            {
                int stier = game_prestige_tier(row->spotlight_gi);
                if (stier > 0 && gal_w == 0) {
                    draw_classic_badge(g_fb, P, C_W - 142, y + 10, stier >= 2);
                }
            }

            const char *hk = (g_prefs.language == LANG_PT && sg->hook_pt[0]) ? sg->hook_pt : sg->hook_en;
            const char *tr = (g_prefs.language == LANG_PT && sg->trivia_pt[0]) ? sg->trivia_pt : sg->trivia_en;
            int ny = y + 54;
            if (hk[0]) {
                ny += draw_role_wrapped(g_fb, rx, ny, rw, 2, hk, P->text, TYPE_META, vp_top, y + rh - 52);
                ny += 4;
            }
            if (tr[0] && ny + 20 < y + rh - 46) {
                draw_role_wrapped(g_fb, rx, ny, rw, 2, tr, P->text2, TYPE_META, vp_top, y + rh - 46);
            }

            /* Right gameplay thumbnail preview if present */
            if (gal_w > 0 && scg && scg->gallery_count > 0) {
                int gx = C_W - 28 - gal_w;
                draw_art_frame(g_fb, P, cdb_str(g_cdb.gallery[scg->gallery_start].path_str),
                               sg->title, sg->platform, gx, y + 14, gal_w, 96, 1, 0);
                char gcap[48];
                snprintf(gcap, sizeof(gcap), "%s (%d)", T(STR_GALLERY_TAB), (int)scg->gallery_count);
                draw_role_text(g_fb, gx, y + 114, gal_w, gcap, P->text2, TYPE_BADGE);
            }

            /* Two clear actions: Play + Read its story */
            int btn_y = y + rh - 42;
            int b1w = 128;
            int b2w = typo_measure(TYPE_ACTION, T(STR_LEARN_STORY)) + 28;
            if (b2w < 164) b2w = 164;
            draw_primary_btn(g_fb, P, rx, btn_y, b1w, 32, T(STR_PLAY), row_foc && cur_col == 0, 0);
            icon_play(g_fb, rx + 12, btn_y + 10, P->on_accent);
            hit_add(rx, btn_y, b1w, 32, HIT_HOME_SPOT_PLAY, row->spotlight_gi, 0);
            draw_secondary_btn(g_fb, P, rx + b1w + 10, btn_y, b2w, 32, T(STR_LEARN_STORY), row_foc && cur_col == 1, 0);
            hit_add(rx + b1w + 10, btn_y, b2w, 32, HIT_HOME_SPOT_STORY, row->spotlight_gi, 0);
        } else if (visible && row->kind == HROW_GAME_SHELF) {
            const char *stitle = (g_prefs.language == LANG_PT) ? row->title_pt : row->title_en;
            draw_role_text(g_fb, 18, y, C_W - 80, stitle, row_foc ? P->text : P->text2, TYPE_ACTION);
            char cnt_s[24];
            snprintf(cnt_s, sizeof(cnt_s), "%d / %d", cur_col + 1, row->count);
            if (row_foc) draw_role_text(g_fb, C_W - 64, y + 2, 48, cnt_s, P->accent, TYPE_BADGE);

            int cy = y + 24, ch = rh - 26;
            int vis = large ? 2 : 3;
            int first = (cur_col >= vis) ? cur_col - vis + 1 : 0;
            int gap = 12;
            int cw = (C_W - 32 - gap * (vis - 1)) / vis;

            for (int k = 0; k < vis && first + k < row->count; k++) {
                int gi = row->items[first + k];
                const CuratorGame *g = &g_games[gi];
                int cx = 16 + k * (cw + gap);
                int foc = row_foc && (first + k == cur_col);
                draw_card(g_fb, P, cx, cy, cw, ch, 10, foc);
                if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);
                draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                               cx + 8, cy + 6, cw - 16, ch - 52, 1, 0);

                /* Smart franchise subtitle formatting so sibling Zelda/Mario games are distinct! */
                char eye[64], st[96];
                format_card_title(g->title, cdb_game_series(g->id), eye, sizeof(eye), st, sizeof(st));
                if (eye[0]) {
                    draw_role_text(g_fb, cx + 10, cy + ch - 44, cw - 20, eye, P->text2, TYPE_BADGE);
                    draw_role_text(g_fb, cx + 10, cy + ch - 27, cw - 20, st, P->text, TYPE_ACTION);
                } else {
                    draw_role_text(g_fb, cx + 10, cy + ch - 42, cw - 20, g->title, P->text, TYPE_ACTION);
                    draw_role_text(g_fb, cx + 10, cy + ch - 21, cw - 20, row->sub[first + k], P->text2, TYPE_META);
                }
                hit_add(cx, cy, cw, ch, HIT_HOME_SHELF_ITEM, ri, first + k);
            }
        } else if (visible && row->kind == HROW_SERIES_SHELF) {
            const char *stitle = (g_prefs.language == LANG_PT) ? row->title_pt : row->title_en;
            draw_role_text(g_fb, 18, y, C_W - 80, stitle, row_foc ? P->text : P->text2, TYPE_ACTION);
            int cy = y + 24, ch = rh - 26;
            int vis = large ? 2 : 3;
            int first = (cur_col >= vis) ? cur_col - vis + 1 : 0;
            int gap = 12;
            int cw = (C_W - 32 - gap * (vis - 1)) / vis;
            for (int k = 0; k < vis && first + k < row->count; k++) {
                int si = row->items[first + k];
                const SeriesBucket *sb = &g_series_list[si];
                int cx = 16 + k * (cw + gap);
                int foc = row_foc && (first + k == cur_col);
                /* Paint each Series card with its own atmospheric swatch (e.g., Castlevania dark crimson!) */
                uint16_t bg = (!P->is_hc && sb->theme) ? sb->theme->surface : (foc ? P->raised : P->surface);
                uint16_t fg = (!P->is_hc && sb->theme) ? sb->theme->text    : P->text;
                uint16_t fg2 = (!P->is_hc && sb->theme) ? sb->theme->text2  : P->text2;
                uint16_t acc = (!P->is_hc && sb->theme) ? sb->theme->accent : P->accent;
                fill_rounded(g_fb, cx, cy, cw, ch, 10, bg, 255);
                fill_rounded(g_fb, cx, cy, cw, 5, 2, acc, 255);
                if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);

                /* Mini 2-cover preview inside the atmospheric series card */
                int mw = (cw - 24) / 2;
                for (int m = 0; m < 2 && m < sb->count; m++) {
                    const CuratorGame *mg = &g_games[sb->games[m]];
                    draw_art_frame(g_fb, P, db_game_active_cover(mg), mg->title, mg->platform,
                                   cx + 10 + m * (mw + 4), cy + 12, mw, ch - 58, 1, 1);
                }
                const char *sname = sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en) : sb->name;
                draw_role_text(g_fb, cx + 10, cy + ch - 42, cw - 20, sname, fg, TYPE_ACTION);
                char gcnt[48];
                i18n_fmt_games_count(sb->count, gcnt, sizeof(gcnt));
                draw_role_text(g_fb, cx + 10, cy + ch - 22, cw - 20, gcnt, fg2, TYPE_BADGE);
                hit_add(cx, cy, cw, ch, HIT_HOME_SHELF_ITEM, ri, first + k);
            }
        } else if (visible && row->kind == HROW_MUSEUM_SHELF) {
            const char *stitle = (g_prefs.language == LANG_PT) ? row->title_pt : row->title_en;
            icon_book(g_fb, 18, y + 3, row_foc ? P->accent : P->text2);
            draw_role_text(g_fb, 36, y, C_W - 96, stitle, row_foc ? P->text : P->text2, TYPE_ACTION);
            int cy = y + 24, ch = rh - 26;
            int vis = 2;
            int first = (cur_col >= vis) ? cur_col - vis + 1 : 0;
            int gap = 12;
            int cw = (C_W - 32 - gap) / 2;
            for (int k = 0; k < vis && first + k < row->count; k++) {
                int ei = row->items[first + k];
                const CdbExhibit *ex = &g_cdb.exhibits[ei];
                int cx = 16 + k * (cw + gap);
                int foc = row_foc && (first + k == cur_col);
                draw_card(g_fb, P, cx, cy, cw, ch, 10, foc);
                if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);

                /* Representative cover thumbnail on left of Museum card */
                int tx = cx + 12;
                if (ex->game_count > 0) {
                    int gi = db_find_by_id(cdb_str(g_cdb.exgames[ex->game_start]));
                    if (gi >= 0) {
                        draw_art_frame(g_fb, P, db_game_active_cover(&g_games[gi]),
                                       g_games[gi].title, g_games[gi].platform,
                                       cx + 10, cy + 12, 68, ch - 24, 1, 0);
                        tx = cx + 86;
                    }
                }
                int tw = (cx + cw) - tx - 10;
                char tag[64];
                snprintf(tag, sizeof(tag), "%s · %s",
                         g_prefs.language == LANG_PT ? cdb_str(ex->cat_pt_str) : cdb_str(ex->cat_en_str),
                         cdb_str(ex->era_str));
                draw_role_text(g_fb, tx, cy + 10, tw, tag, P->accent, TYPE_BADGE);
                const char *et = g_prefs.language == LANG_PT ? cdb_str(ex->title_pt_str) : cdb_str(ex->title_en_str);
                draw_role_wrapped(g_fb, tx, cy + 28, tw, 3, et, P->text, TYPE_ACTION, vp_top, cy + ch - 8);
                hit_add(cx, cy, cw, ch, HIT_HOME_SHELF_ITEM, ri, first + k);
            }
        } else if (visible && row->kind == HROW_END_CTA) {
            draw_card(g_fb, P, 16, y, C_W - 32, rh, 12, row_foc);
            if (row_foc) draw_focus_ring(g_fb, P, 16, y, C_W - 32, rh, 12, 0);
            char sub_l[80];
            i18n_fmt_games_count(g_game_count, sub_l, sizeof(sub_l));
            draw_role_text(g_fb, 32, y + 14, C_W - 240, T(STR_EXPLORE_FULL_LIBRARY), P->text, TYPE_SECTION);
            draw_role_text(g_fb, 32, y + 44, C_W - 240, sub_l, P->text2, TYPE_META);
            draw_primary_btn(g_fb, P, C_W - 196, y + 24, 164, 34, T(STR_NAV_LIBRARY), row_foc, 0);
            hit_add(16, y, C_W - 32, rh, HIT_TOP_TAB, 1, 0);
        }

        y += rh + 12;
    }

    /* Repaint Top Bar cleanly over any scrolled Home pixels so top chrome is always crisp! */
    render_top_bar(P);

    /* Subtle vertical feed progress indicator on right margin */
    if (g_home_row_cnt > 1) {
        draw_scrollbar(g_fb, P, C_W - 8, 50, C_H - 90, g_home_scroll_y, total_h, C_H - 84);
    }

    /* Contextual Home Footer + Random "Discover <Series>" Quick-Open Pill Button! */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_CONFIRM));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "X", T(STR_SEARCH));
        draw_action_hint(g_fb, P, fx, fy + 7, "SEL", T(STR_SURPRISE_ME));
        draw_random_discover_pill(P, fy, 0);
    }
}

#endif /* CURATOR_V4_HOME_H */
