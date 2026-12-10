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
    if (s_rng == 0) s_rng = (unsigned)time(NULL) ^ (unsigned)(g_home_session_seed * 2654435761u) ^ 0xA53C91u;
    int cand = 0;
    for (int tries = 0; tries < 8; tries++) {
        s_rng = s_rng * 1664525u + 1013904223u;
        cand = (int)((s_rng >> 8) % (unsigned)g_series_count);
        if (cand != avoid_idx) break;
    }
    return cand;
}

static int game_prestige_tier(int gi) {
    if (gi < 0 || gi >= gm_count()) return 0;
    if (gm_is_masterpiece(gi)) return 2;
    if (gm_is_classic(gi) || gm_is_gem(gi)) return 1;
    return 0;
}

static void build_series_catalog(void) {
    g_series_count = 0;
    int n = gm_count();
    /* 1. Seed all 56 handcrafted themed series first in curated order */
    for (int t = 0; t < SERIES_THEME_COUNT && g_series_count < MAX_SERIES_CATALOG; t++) {
        const SeriesTheme *th = &g_series_themes[t];
        SeriesBucket b;
        memset(&b, 0, sizeof(b));
        strncpy(b.name, th->name_en, sizeof(b.name) - 1);
        b.theme = th;
        b.year_min = 9999; b.year_max = 0;
        for (int i = 0; i < n; i++) {
            const char *ser = gm_series(i);
            const char *ttl = gm_title(i);
            int hit = 0;
            if (ser[0] && strcasestr(ser, th->key)) hit = 1;
            else if (strcasestr(ttl, th->key)) hit = 1;
            else if (th->alt_key && ser[0] && strcasestr(ser, th->alt_key)) hit = 1;
            else if (th->alt_key && strcasestr(ttl, th->alt_key)) hit = 1;
            else if (strcmp(th->key, "Super Mario") == 0 && strcasestr(ttl, "Yoshi's Island")) hit = 1;
            if (hit) {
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

    /* 2. Add additional multi-game franchises from CDB3 series facet table */
    for (uint32_t s = 0; s < g_cdb3.series_name_count && g_series_count < MAX_SERIES_CATALOG; s++) {
        const char *ser = c3_series_name((uint16_t)s);
        if (!ser[0]) continue;
        int exists = 0;
        for (int e = 0; e < g_series_count; e++) {
            if (strcasecmp(g_series_list[e].name, ser) == 0 ||
                (g_series_list[e].theme && (strcasestr(ser, g_series_list[e].theme->key) ||
                 (g_series_list[e].theme->alt_key && strcasestr(ser, g_series_list[e].theme->alt_key))))) {
                exists = 1; break;
            }
        }
        if (exists) continue;
        SeriesBucket b;
        memset(&b, 0, sizeof(b));
        strncpy(b.name, ser, sizeof(b.name) - 1);
        b.theme = series_find_theme(ser);
        b.year_min = 9999; b.year_max = 0;
        for (int i = 0; i < n; i++) {
            if (g_cdb3.games[i].series_id == (uint16_t)s) {
                b.total_matching++;
                if (b.count < 64) b.games[b.count++] = i;
                int y = gm_year(i);
                if (y > 0 && y < b.year_min) b.year_min = y;
                if (y > b.year_max) b.year_max = y;
            }
        }
        if (b.count >= 2) g_series_list[g_series_count++] = b;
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

/* Vibrant Random "Discover <Series>" Quick-Open Pill Button pinned at bottom-right! */
static void draw_random_discover_pill(const CuratorPalette *P, int fy, int is_next_mode) {
    if (g_series_count <= 0) return;
    if (g_random_series_idx < 0 || g_random_series_idx >= g_series_count) g_random_series_idx = 0;
    const SeriesBucket *sb = &g_series_list[g_random_series_idx];
    const char *sname = sb->theme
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
        const char *sc = c3_dstr(d, d->opinions[i].score_off);
        if (sc[0]) {
            snprintf(out, sz, "%s · %s", c3_dstr(d, d->opinions[i].source_off), sc);
            return 1;
        }
    }
    return 0;
}

static int pick_spotlight_game(const int *used, int used_cnt, int offset) {
    int n = gm_count();
    int pool[128], pcnt = 0;
    for (int i = 0; i < n && pcnt < 128; i++) {
        if (!gm_avail(i) || !gm_has_cover(i) || home_is_dup(i, used, used_cnt)) continue;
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

static void build_home_feed(void) {
    g_home_row_cnt = 0;
    int n = gm_count();
    int used[128], ucnt = 0;
    int large = g_prefs.text_large;

    int hero_gi = find_hero_game();
    if (hero_gi >= 0) {
        used[ucnt++] = hero_gi;
        gm_probe_save_state(hero_gi, g_hero_save_label, sizeof(g_hero_save_label));
    }

    /* ROW 0: Dominant Last-Played Hero */
    {
        HomeRow *r = &g_home_rows[g_home_row_cnt++];
        memset(r, 0, sizeof(*r));
        r->kind = HROW_HERO;
        r->spotlight_gi = hero_gi;
        r->count = 2;
        r->height = large ? 196 : 182;
    }

    /* ROW 1: "Because you played <Hero>" (if real history + relations) OR "Curated for you" */
    if (hero_gi >= 0 && g_home_row_cnt < HOME_MAX_ROWS) {
        HomeRow r;
        memset(&r, 0, sizeof(r));
        r.kind = HROW_GAME_SHELF;
        r.height = large ? 176 : 164;
        int has_history = (gm_recent_rank(hero_gi) > 0 || gm_playtime(hero_gi) > 0);
        const Cdb3Dossier *hd = has_history ? cdb3_get_dossier(hero_gi) : NULL;
        if (has_history && hd && hd->relations_cnt > 0) {
            snprintf(r.title_en, sizeof(r.title_en), "Because you played %s", gm_title(hero_gi));
            snprintf(r.title_pt, sizeof(r.title_pt), "Porque você jogou %s", gm_title(hero_gi));
            for (uint16_t e = 0; e < hd->relations_cnt && r.count < 10; e++) {
                int gi = (int)hd->relations[e].target_idx;
                if (gi >= 0 && gi < n && gm_avail(gi) && !home_is_dup(gi, used, ucnt)) {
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
            for (int i = 0; i < n && r.count < 10; i++) {
                if (!gm_avail(i) || !gm_has_cover(i) || home_is_dup(i, used, ucnt)) continue;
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
            if (!gm_avail(idx) || gm_recent_rank(idx) > 0 || gm_playtime(idx) > 0) continue;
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

    /* ROW 3: Editorial Spotlight #1 — "Conheça este jogo / Discover this game" */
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
            if (gm_fav(i) && gm_avail(i)) {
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
                if (gi >= 0 && gi < n && gm_avail(gi) && gm_has_cover(gi) && !home_is_dup(gi, used, ucnt)) {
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
                if (!gm_avail(i) || !gm_has_cover(i) || !gm_is_2p(i) || home_is_dup(i, used, ucnt)) continue;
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
    g_home_dirty = 0;
}

/* 2-Cover Representative Mosaic for Library Console Cards (ZERO disk I/O!) */
static void draw_console_cover_mosaic(const CuratorPalette *P, uint8_t plat_idx, int x, int y, int w, int h) {
    int n = gm_count();
    int found[2] = {-1, -1}, fc = 0;
    for (int i = 0; i < n && fc < 2; i++) {
        if (gm_avail(i) && gm_plat_idx(i) == plat_idx && gm_has_cover(i) &&
            (gm_is_masterpiece(i) || gm_is_classic(i))) {
            found[fc++] = i;
        }
    }
    if (fc < 2) {
        for (int i = 0; i < n && fc < 2; i++) {
            if (gm_avail(i) && gm_plat_idx(i) == plat_idx && gm_has_cover(i) && i != found[0])
                found[fc++] = i;
        }
    }
    int cw = (w - 6) / 2;
    for (int k = 0; k < fc; k++) {
        draw_game_art(g_fb, P, found[k], RES_VAR_THUMB, x + k * (cw + 6), y, cw, h, 1);
    }
}

static int home_row_top_y(int row_idx) {
    int y = 52;
    if (g_force_storage_err || !g_storage_ok) y += 72;
    for (int i = 0; i < row_idx && i < g_home_row_cnt; i++) y += g_home_rows[i].height + 12;
    return y;
}

static void home_ensure_row_visible(int row_idx) {
    if (row_idx <= 0) { g_home_scroll_y = 0; return; }
    int ry = home_row_top_y(row_idx);
    int rh = g_home_rows[row_idx].height;
    int vp_top = 48, vp_bot = C_H - 36;
    int screen_y = ry - g_home_scroll_y;
    if (screen_y < vp_top) g_home_scroll_y = ry - vp_top;
    else if (screen_y + rh > vp_bot) g_home_scroll_y = ry + rh - vp_bot + 6;
    if (g_home_scroll_y < 0) g_home_scroll_y = 0;
}

static void render_home(const CuratorPalette *P) {
    if (g_home_dirty) build_home_feed();
    int large = g_prefs.text_large;
    if (g_st.sel >= g_home_row_cnt) g_st.sel = g_home_row_cnt > 0 ? g_home_row_cnt - 1 : 0;
    if (g_st.focus_zone == 1) home_ensure_row_visible(g_st.sel);

    int vp_top = 45, vp_bot = C_H - 33;
    int y = 52 - g_home_scroll_y;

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
            int gi = row->spotlight_gi;
            const Cdb3Dossier *hd = cdb3_get_dossier(gi);
            draw_card(g_fb, P, 16, y, C_W - 32, rh, 12, 0);
            fill_rounded(g_fb, 16, y, 6, rh, 3, platform_accent_color(gm_plat_id(gi), P->is_dark), 255);

            int aw = large ? 142 : 158, ah = rh - 24;
            draw_game_art(g_fb, P, gi, RES_VAR_CARD, 30, y + 12, aw, ah, 0);
            hit_add(30, y + 12, aw, ah, HIT_HOME_HERO_DETAIL, gi, 0);

            int rx = 30 + aw + 16;
            int rw = (C_W - 32) - (rx - 16) - 14;
            int htier = game_prestige_tier(gi);
            char eye[128];
            int yr = gm_year(gi);
            if (yr > 0) snprintf(eye, sizeof(eye), "%s  ·  %d", gm_plat_name(gi), yr);
            else        snprintf(eye, sizeof(eye), "%s", gm_plat_name(gi));
            draw_role_text(g_fb, rx, y + 12, htier ? rw - 114 : rw, eye, P->text2, TYPE_META);
            if (htier > 0) draw_classic_badge(g_fb, P, C_W - 142, y + 10, htier >= 2);
            draw_role_text(g_fb, rx, y + 33, rw, gm_title(gi), P->text, TYPE_SECTION);

            char meta[160];
            if (gm_playtime(gi) > 0 && gm_has_savestate(gi) && g_hero_save_label[0]) {
                char pt[40]; i18n_fmt_playtime(gm_playtime(gi), pt, sizeof(pt));
                snprintf(meta, sizeof(meta), "%s · %s · %s", gm_active_edition(gi, hd), pt, g_hero_save_label);
            } else if (gm_playtime(gi) > 0) {
                char pt[40]; i18n_fmt_playtime(gm_playtime(gi), pt, sizeof(pt));
                snprintf(meta, sizeof(meta), "%s  ·  %s", gm_active_edition(gi, hd), pt);
            } else if (gm_has_savestate(gi) && g_hero_save_label[0]) {
                snprintf(meta, sizeof(meta), "%s  ·  %s", gm_active_edition(gi, hd), g_hero_save_label);
            } else {
                snprintf(meta, sizeof(meta), "%s  ·  %s", gm_active_edition(gi, hd),
                         gm_has_savestate(gi) ? T(STR_SESSION_SAVED) : T(STR_NO_SESSION_SAVED));
            }
            draw_role_text(g_fb, rx, y + 60, rw, meta, P->positive, TYPE_META);

            if (hd && !large) {
                const char *hk = (g_prefs.language == LANG_PT && hd->hook_pt_off)
                               ? c3_dstr(hd, hd->hook_pt_off) : c3_dstr(hd, hd->hook_en_off);
                if (hk[0]) draw_role_wrapped(g_fb, rx, y + 84, rw, 2, hk, P->text2, TYPE_META, vp_top, y + rh - 48);
            }

            int btn_y = y + rh - 44;
            const char *cta = (!g_storage_ok || g_force_storage_err) ? T(STR_RETRY_STORAGE)
                            : (gm_has_savestate(gi) ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY));
            int bw1 = typo_measure(TYPE_ACTION, cta) + 40;
            if (bw1 < 164) bw1 = 164;
            if (bw1 > rw - 116) bw1 = rw - 116;
            draw_primary_btn(g_fb, P, rx, btn_y, bw1, 34, cta, row_foc && cur_col == 0, 0);
            icon_play(g_fb, rx + 12, btn_y + 11, P->on_accent);
            hit_add(rx, btn_y, bw1, 34, HIT_HOME_HERO_PLAY, gi, 0);

            int bw2 = rw - bw1 - 10;
            if (bw2 >= 80) {
                draw_secondary_btn(g_fb, P, rx + bw1 + 10, btn_y, bw2, 34, T(STR_GAME_DETAILS),
                                   row_foc && cur_col == 1, 0);
                hit_add(rx + bw1 + 10, btn_y, bw2, 34, HIT_HOME_HERO_DETAIL, gi, 0);
            }
        } else if (visible && row->kind == HROW_SPOTLIGHT && row->spotlight_gi >= 0) {
            int gi = row->spotlight_gi;
            const Cdb3Dossier *sd = cdb3_get_dossier(gi);
            draw_card(g_fb, P, 16, y, C_W - 32, rh, 12, row_foc);
            fill_rounded(g_fb, 16, y, 6, rh, 3, P->accent, 255);

            int cov_w = 104, cov_h = rh - 24;
            draw_game_art(g_fb, P, gi, RES_VAR_CARD, 28, y + 12, cov_w, cov_h, 0);

            int rx = 28 + cov_w + 14;
            int has_gal = (sd && sd->gallery_cnt > 0);
            int gal_w = (has_gal && !large) ? 132 : 0;
            int rw = (C_W - 32) - (rx - 16) - (gal_w ? gal_w + 18 : 14);

            char badge[120], sc_b[64];
            if (find_verified_score_badge(sd, sc_b, sizeof(sc_b)))
                snprintf(badge, sizeof(badge), "%s  ·  %s", T(STR_DISCOVER_GAME), sc_b);
            else
                snprintf(badge, sizeof(badge), "%s  ·  %s", T(STR_DISCOVER_GAME), gm_plat_name(gi));
            draw_role_text(g_fb, rx, y + 10, rw, badge, P->accent, TYPE_BADGE);
            draw_role_text(g_fb, rx, y + 28, rw, gm_title(gi), P->text, TYPE_SECTION);

            int stier = game_prestige_tier(gi);
            if (stier > 0 && gal_w == 0) draw_classic_badge(g_fb, P, C_W - 142, y + 10, stier >= 2);

            if (sd) {
                const char *hk = (g_prefs.language == LANG_PT && sd->hook_pt_off)
                               ? c3_dstr(sd, sd->hook_pt_off) : c3_dstr(sd, sd->hook_en_off);
                const char *tr = (g_prefs.language == LANG_PT && sd->trivia_pt_off)
                               ? c3_dstr(sd, sd->trivia_pt_off) : c3_dstr(sd, sd->trivia_en_off);
                int ny = y + 54;
                if (hk[0]) { ny += draw_role_wrapped(g_fb, rx, ny, rw, 2, hk, P->text, TYPE_META, vp_top, y + rh - 52); ny += 4; }
                if (tr[0] && ny + 20 < y + rh - 46)
                    draw_role_wrapped(g_fb, rx, ny, rw, 2, tr, P->text2, TYPE_META, vp_top, y + rh - 46);
            }

            if (gal_w > 0 && sd && sd->gallery_cnt > 0) {
                int gx = C_W - 28 - gal_w;
                const char *gp = c3_dstr(sd, sd->gallery[0].thumb_r565_off);
                if (!gp[0]) gp = c3_dstr(sd, sd->gallery[0].path_off);
                draw_path_art(g_fb, P, gp, RES_VAR_CARD, gx, y + 14, gal_w, 96, 1);
                char gcap[48];
                snprintf(gcap, sizeof(gcap), "%s (%d)", T(STR_GALLERY_TAB), (int)sd->gallery_cnt);
                draw_role_text(g_fb, gx, y + 114, gal_w, gcap, P->text2, TYPE_BADGE);
            }

            int btn_y = y + rh - 42;
            int b1w = 128;
            int b2w = typo_measure(TYPE_ACTION, T(STR_LEARN_STORY)) + 28;
            if (b2w < 164) b2w = 164;
            draw_primary_btn(g_fb, P, rx, btn_y, b1w, 32, T(STR_PLAY), row_foc && cur_col == 0, 0);
            icon_play(g_fb, rx + 12, btn_y + 10, P->on_accent);
            hit_add(rx, btn_y, b1w, 32, HIT_HOME_SPOT_PLAY, gi, 0);
            draw_secondary_btn(g_fb, P, rx + b1w + 10, btn_y, b2w, 32, T(STR_LEARN_STORY), row_foc && cur_col == 1, 0);
            hit_add(rx + b1w + 10, btn_y, b2w, 32, HIT_HOME_SPOT_STORY, gi, 0);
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
                int cx = 16 + k * (cw + gap);
                int foc = row_foc && (first + k == cur_col);
                draw_card(g_fb, P, cx, cy, cw, ch, 10, foc);
                if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);
                draw_game_art(g_fb, P, gi, RES_VAR_CARD, cx + 8, cy + 6, cw - 16, ch - 52, 0);

                char eye[64], st[96];
                format_card_title(gm_title(gi), gm_series(gi), eye, sizeof(eye), st, sizeof(st));
                if (eye[0]) {
                    draw_role_text(g_fb, cx + 10, cy + ch - 44, cw - 20, eye, P->text2, TYPE_BADGE);
                    draw_role_text(g_fb, cx + 10, cy + ch - 27, cw - 20, st, P->text, TYPE_ACTION);
                } else {
                    draw_role_text(g_fb, cx + 10, cy + ch - 42, cw - 20, gm_title(gi), P->text, TYPE_ACTION);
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
                uint16_t bg  = (!P->is_hc && sb->theme) ? sb->theme->surface : (foc ? P->raised : P->surface);
                uint16_t fg  = (!P->is_hc && sb->theme) ? sb->theme->text    : P->text;
                uint16_t fg2 = (!P->is_hc && sb->theme) ? sb->theme->text2   : P->text2;
                uint16_t acc = (!P->is_hc && sb->theme) ? sb->theme->accent  : P->accent;
                fill_rounded(g_fb, cx, cy, cw, ch, 10, bg, 255);
                fill_rounded(g_fb, cx, cy, cw, 5, 2, acc, 255);
                if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);

                int mw = (cw - 24) / 2;
                for (int m = 0; m < 2 && m < sb->count; m++) {
                    draw_game_art(g_fb, P, sb->games[m], RES_VAR_THUMB,
                                  cx + 10 + m * (mw + 4), cy + 12, mw, ch - 58, 1);
                }
                const char *sname = sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en) : sb->name;
                draw_role_text(g_fb, cx + 10, cy + ch - 42, cw - 20, sname, fg, TYPE_ACTION);
                char gcnt[48];
                i18n_fmt_games_count(sb->total_matching, gcnt, sizeof(gcnt));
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
                const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[ei];
                int cx = 16 + k * (cw + gap);
                int foc = row_foc && (first + k == cur_col);
                draw_card(g_fb, P, cx, cy, cw, ch, 10, foc);
                if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);

                int tx = cx + 12;
                if (ex->game_count > 0 && ex->game_start < g_cdb3.exhibit_games_cnt) {
                    int gi = (int)g_cdb3.exhibit_games[ex->game_start];
                    if (gi >= 0 && gi < gm_count()) {
                        draw_game_art(g_fb, P, gi, RES_VAR_THUMB, cx + 10, cy + 12, 68, ch - 24, 0);
                        tx = cx + 86;
                    }
                }
                int tw = (cx + cw) - tx - 10;
                char tag[64];
                snprintf(tag, sizeof(tag), "%s · %s",
                         g_prefs.language == LANG_PT ? c3_str(ex->cat_pt_str) : c3_str(ex->cat_en_str),
                         c3_str(ex->era_str));
                draw_role_text(g_fb, tx, cy + 10, tw, tag, P->accent, TYPE_BADGE);
                const char *et = g_prefs.language == LANG_PT ? c3_str(ex->title_pt_str) : c3_str(ex->title_en_str);
                draw_role_wrapped(g_fb, tx, cy + 28, tw, 3, et, P->text, TYPE_ACTION, vp_top, cy + ch - 8);
                hit_add(cx, cy, cw, ch, HIT_HOME_SHELF_ITEM, ri, first + k);
            }
        } else if (visible && row->kind == HROW_END_CTA) {
            draw_card(g_fb, P, 16, y, C_W - 32, rh, 12, row_foc);
            if (row_foc) draw_focus_ring(g_fb, P, 16, y, C_W - 32, rh, 12, 0);
            char sub_l[80];
            i18n_fmt_games_count(gm_count(), sub_l, sizeof(sub_l));
            draw_role_text(g_fb, 32, y + 14, C_W - 240, T(STR_EXPLORE_FULL_LIBRARY), P->text, TYPE_SECTION);
            draw_role_text(g_fb, 32, y + 44, C_W - 240, sub_l, P->text2, TYPE_META);
            draw_primary_btn(g_fb, P, C_W - 196, y + 24, 164, 34, T(STR_NAV_LIBRARY), row_foc, 0);
            hit_add(16, y, C_W - 32, rh, HIT_TOP_TAB, 1, 0);
        }

        y += rh + 12;
    }

    render_top_bar(P);
    if (g_home_row_cnt > 1)
        draw_scrollbar(g_fb, P, C_W - 8, 50, C_H - 90, g_home_scroll_y, total_h, C_H - 84);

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

#endif /* CURATOR_V5_HOME_H */
