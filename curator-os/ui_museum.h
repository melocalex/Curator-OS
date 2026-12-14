/*
 * curator_v5_museum.h — Full-Library 4-Mode Controller-First Museum (Curator OS v5.0)
 *
 * Implements Requirements #2, #8, #10, #11, #12, #15:
 *   Sub-tab 0: Acervo (Todos os meus jogos) — 100% of ALL library games navigable by covers
 *              and names! Invariant: set(library_ids) == set(museum_acervo_ids).
 *   Sub-tab 1: Linha do tempo (Timeline) — ALL real release years from CDB3 + "Data não
 *              identificada" (Undated, year=0), paginated across ALL games per year (NO 16 cap!).
 *   Sub-tab 2: Percursos (Pathways) — 80+ themed Discover Series (Castlevania, Mega Man, Mario,
 *              Zelda, Sonic...) + Genre/Studio/Co-op indexed pathways across the full library.
 *   Sub-tab 3: Exposições (Exhibitions) — 25 researched editorial exhibitions with platform-
 *              qualified game links, lazy on-demand bodies & virtualized block rendering!
 *   - Graceful fallback if CDB3 is absent (never renders empty dead cards!).
 */
#ifndef CURATOR_V5_MUSEUM_H
#define CURATOR_V5_MUSEUM_H

/* Dynamic Timeline horizontal selection (grows to match g_cdb3.year_count, NO 32-year cap!) */
static int *g_tl_row_sel = NULL;
static int  g_tl_row_cap = 0;
static int  g_tl_plat_filter = 0;   /* 0=All, 1..MAX_PLATFORMS */
static int  g_tl_series_filter = 0; /* 0=All, 1..g_series_count (Franchise Evolution!) */
static uint8_t *g_tl_series_mask = NULL;
static int      g_tl_series_mask_cap = 0;
static int  g_tl_active_years[128];
static int  g_tl_active_cnt = 0;
static int  g_tl_dirty = 1;
static int  g_year_picker_open = 0;
static int  g_year_picker_sel  = 0;
static int  g_tl_series_picker_open   = 0;
static int  g_tl_series_picker_sel    = 0;
static int  g_tl_series_picker_scroll = 0;

/* Acervo (Full Collection) platform & quick filter (0=All 100% of library!) */
static int  g_acervo_plat_filter  = 0; /* 0=All, 1..MAX_PLATFORMS */
static int  g_acervo_quick_filter = 0; /* 0=All, 1=Classics, 2=PT-BR */

/* Percursos mode: 0 = 80+ Discover Series, 1 = Indexed Genre/Studio/Co-op Slices, 2 = Guided Journeys */
static int  g_percursos_mode         = 0;
static int  g_cat_bucket             = 0;
static int  g_percursos_quick_filter = 0; /* 0=All, 1=Classics, 2=PT-BR */
static int  g_journey_active_idx     = -1; /* -1 = journey list, >= 0 = active journey stops */
static int  g_tl_history_run         = 0; /* 1 = hide Undated (year==0) during chronological run */

/* Exhibition vertical scroll & cited-game focus */
static int  g_article_scroll_px = 0;
static int  g_article_max_px    = 0;
static int  g_article_game_sel  = 0;
static int  g_article_restore_pending = 0;
static int  g_article_last_large = -1;
static int  g_article_last_font  = -1;

/* Curator Magazine category filter (sub_tab == 3) */
static int g_mag_cat = 0;
static uint16_t mag_idx[CDB3_MAX_EXHIBITS];
static const StrId mag_cats[] = {
    STR_MAG_ALL, STR_MAG_LOCADORA, STR_MAG_FEATURES, STR_MAG_ECONOMY, STR_MAG_BRAZIL,
    STR_MAG_HARDWARE, STR_MAG_GENRES, STR_MAG_MUSIC, STR_MAG_FRANCHISES
};
#define MAG_CAT_COUNT ((int)(sizeof(mag_cats) / sizeof(mag_cats[0])))

static int mag_exhibit_matches_cat(int ei, int cat) {
    if (!g_cdb3.loaded || ei < 0 || (uint32_t)ei >= g_cdb3.exhibit_count) return 0;
    if (mag_cats[cat] == STR_MAG_ALL) return 1;
    const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[ei];
    const char *cat_en = c3_str(ex->cat_en_str);
    if (mag_cats[cat] == STR_MAG_LOCADORA) return strcasestr(cat_en, "Rental") != NULL;
    if (mag_cats[cat] == STR_MAG_FEATURES) return (ex->flags & CDB3_EXH_FEATURE) != 0;
    if (mag_cats[cat] == STR_MAG_ECONOMY) return strcasestr(cat_en, "Economy") != NULL;
    if (mag_cats[cat] == STR_MAG_BRAZIL) return ((ex->flags & 1u) != 0 || strcasestr(cat_en, "Brazil") != NULL);
    if (mag_cats[cat] == STR_MAG_HARDWARE) return (strcasestr(cat_en, "Hardware") || strcasestr(cat_en, "Audio") ||
                          strcasestr(cat_en, "Visual") || strcasestr(cat_en, "Handheld") ||
                          strcasestr(cat_en, "Console") || strcasestr(cat_en, "Philosophy"));
    if (mag_cats[cat] == STR_MAG_GENRES) return (strcasestr(cat_en, "Genre") || strcasestr(cat_en, "Design") ||
                          strcasestr(cat_en, "Multiplayer") || strcasestr(cat_en, "Arcade") ||
                          strcasestr(cat_en, "Speed") || strcasestr(cat_en, "Mood") ||
                          strcasestr(cat_en, "Strategy") || strcasestr(cat_en, "History"));
    if (mag_cats[cat] == STR_MAG_MUSIC) return (strcasestr(cat_en, "Music") || strcasestr(cat_en, "Audio") ||
                          strcasestr(cat_en, "Creators") || strcasestr(cat_en, "Philosophy"));
    if (mag_cats[cat] == STR_MAG_FRANCHISES) return (strcasestr(cat_en, "Franchise") || strcasestr(cat_en, "Cultural") ||
                          strcasestr(cat_en, "Licensed") || strcasestr(cat_en, "Curator"));
    return 1;
}

static int mag_build_list(void) {
    if (!g_cdb3.loaded) return 0;
    int cnt = 0;
    for (uint32_t i = 0; i < g_cdb3.exhibit_count; i++) {
        int ei = (int)((i + (unsigned)g_home_session_seed) % g_cdb3.exhibit_count);
        if (mag_exhibit_matches_cat(ei, g_mag_cat)) mag_idx[cnt++] = (uint16_t)ei;
    }
    return cnt;
}

/* Older stores may not have any features. Never strand a reader in an empty filter. */
static int mag_next_category(int direction) {
    int cat = g_mag_cat;
    do {
        cat = (cat + direction + MAG_CAT_COUNT) % MAG_CAT_COUNT;
        if (!cat) break;
        for (uint32_t i = 0; i < g_cdb3.exhibit_count; i++)
            if (mag_exhibit_matches_cat((int)i, cat)) return cat;
    } while (cat != g_mag_cat);
    return cat;
}

static int article_sound_chip_for_exhibit(const char *ex_id) {
    if (!ex_id || !*ex_id) return 0;
    if (strcmp(ex_id, "ex_spc700_audio") == 0) return CSP_CHIP_SPC700;
    if (strcmp(ex_id, "ex_ym2612_synth") == 0) return CSP_CHIP_YM2612;
    if (strcmp(ex_id, "ex_maestros_chiptune") == 0) return CSP_CHIP_NES_2A03;
    return 0;
}

static void museum_ensure_tl_state(void) {
    int yc = g_cdb3.loaded ? (int)g_cdb3.year_count : 0;
    if (yc > g_tl_row_cap) {
        int *ns = (int *)realloc(g_tl_row_sel, (size_t)yc * sizeof(int));
        if (ns) {
            for (int i = g_tl_row_cap; i < yc; i++) ns[i] = 0;
            g_tl_row_sel = ns;
            g_tl_row_cap = yc;
        }
    }
}

static inline int tl_game_matches(int gi) {
    if (!g_cdb3.loaded || gi < 0 || (uint32_t)gi >= g_cdb3.game_count) return 0;
    if (g_tl_plat_filter > 0 && g_cdb3.games[gi].plat_idx != g_tl_plat_filter - 1) return 0;
    if (g_tl_series_filter > 0) {
        if (!g_tl_series_mask || gi >= g_tl_series_mask_cap || !g_tl_series_mask[gi]) return 0;
    }
    return 1;
}

/* Count games in year bucket yi respecting active console + franchise evolution filters */
static int tl_year_filtered_count(int yi) {
    if (!g_cdb3.loaded || yi < 0 || (uint32_t)yi >= g_cdb3.year_count) return 0;
    const Cdb3YearBucket *yb = &g_cdb3.years[yi];
    if (g_tl_plat_filter == 0 && g_tl_series_filter == 0) return (int)yb->count;
    int c = 0;
    for (uint32_t k = 0; k < yb->count; k++) {
        uint32_t gi = g_cdb3.year_games[yb->first_idx + k];
        if (tl_game_matches((int)gi)) c++;
    }
    return c;
}

static int tl_year_nth_game(int yi, int nth) {
    if (!g_cdb3.loaded || yi < 0 || (uint32_t)yi >= g_cdb3.year_count || nth < 0) return -1;
    const Cdb3YearBucket *yb = &g_cdb3.years[yi];
    if (g_tl_plat_filter == 0 && g_tl_series_filter == 0) {
        if ((uint32_t)nth >= yb->count) return -1;
        return (int)g_cdb3.year_games[yb->first_idx + (uint32_t)nth];
    }
    int seen = 0;
    for (uint32_t k = 0; k < yb->count; k++) {
        uint32_t gi = g_cdb3.year_games[yb->first_idx + k];
        if (tl_game_matches((int)gi)) {
            if (seen == nth) return (int)gi;
            seen++;
        }
    }
    return -1;
}

static const char *tl_series_display_name(int si) {
    if (si < 0 || si >= g_series_count) return "";
    const SeriesBucket *sb = &g_series_list[si];
    if (sb->theme && sb->theme->key[0] != '*')
        return (g_prefs.language == LANG_PT) ? sb->theme->name_pt : sb->theme->name_en;
    return sb->name;
}

/* Rebuild active non-empty year list (ZERO empty 0/0 rows when filtering console or franchise!) */
static void tl_rebuild_active_years(void) {
    museum_ensure_tl_state();
    g_tl_active_cnt = 0;
    if (!g_cdb3.loaded || g_cdb3.year_count == 0) { g_tl_dirty = 0; return; }
    if (g_tl_series_filter < 0 || g_tl_series_filter > g_series_count) g_tl_series_filter = 0;

    if (g_tl_series_filter > 0) {
        int n = gm_count();
        if (n > g_tl_series_mask_cap) {
            uint8_t *nm = (uint8_t *)realloc(g_tl_series_mask, (size_t)n);
            if (nm) { g_tl_series_mask = nm; g_tl_series_mask_cap = n; }
        }
        if (g_tl_series_mask && g_tl_series_mask_cap >= n) {
            memset(g_tl_series_mask, 0, (size_t)n);
            const SeriesBucket *sb = &g_series_list[g_tl_series_filter - 1];
            for (int k = 0; k < sb->count; k++) {
                int gi = sb->games[k];
                if (gi >= 0 && gi < n) g_tl_series_mask[gi] = 1;
            }
            for (int i = 0; i < n; i++) {
                if (gm_hidden(i) || g_tl_series_mask[i]) continue;
                if (sb->theme && sb->theme->key[0] != '*') {
                    if (series_theme_matches_game(sb->theme, gm_series(i), gm_title(i)))
                        g_tl_series_mask[i] = 1;
                } else if (gm_series(i)[0] && strcasecmp(gm_series(i), sb->name) == 0) {
                    g_tl_series_mask[i] = 1;
                }
            }
        }
    }

    int yc = (int)g_cdb3.year_count;
    for (int yi = 0; yi < yc && g_tl_active_cnt < 128; yi++) {
        if (g_tl_history_run && g_cdb3.years[yi].year == 0) continue;
        if (tl_year_filtered_count(yi) > 0) g_tl_active_years[g_tl_active_cnt++] = yi;
    }
    g_tl_dirty = 0;
}

static void tl_jump_next_unplayed_milestone(void) {
    g_tl_history_run = 1;
    tl_rebuild_active_years();
    if (g_tl_active_cnt <= 0) {
        show_toast(T(STR_ALL_MILESTONES_PLAYED));
        return;
    }
    for (int ai = 0; ai < g_tl_active_cnt; ai++) {
        int yi = g_tl_active_years[ai];
        if (g_cdb3.years[yi].year == 0) continue;
        int ycnt = tl_year_filtered_count(yi);
        int best_nth = -1;
        for (int pass = 0; pass < 2 && best_nth < 0; pass++) {
            for (int k = 0; k < ycnt; k++) {
                int gi = tl_year_nth_game(yi, k);
                if (gi < 0 || !gm_avail(gi) || gm_is_played_for_stamp(gi)) continue;
                if (pass == 0 && !(gm_is_masterpiece(gi) || gm_is_classic(gi) || gm_is_gem(gi))) continue;
                best_nth = k;
                break;
            }
        }
        if (best_nth >= 0) {
            int gi = tl_year_nth_game(yi, best_nth);
            g_st.sel = ai;
            g_st.scroll = ai;
            if (g_tl_row_sel && yi < g_tl_row_cap) g_tl_row_sel[yi] = best_nth;
            g_st.focus_zone = 1;
            char msg[96];
            snprintf(msg, sizeof(msg), "%u · %s", (unsigned)g_cdb3.years[yi].year, gm_title(gi));
            show_toast(msg);
            curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
            return;
        }
    }
    show_toast(T(STR_ALL_MILESTONES_PLAYED));
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void tl_ensure_ready(void) {
    museum_ensure_tl_state();
    if (g_tl_dirty) tl_rebuild_active_years();
}

static void tl_cycle_plat_filter(void) {
    tl_ensure_ready();
    int start = g_tl_plat_filter;
    for (int step = 1; step <= MAX_PLATFORMS + 1; step++) {
        int cand = (start + step) % (MAX_PLATFORMS + 1);
        g_tl_plat_filter = cand;
        tl_rebuild_active_years();
        if (cand == 0 || g_tl_active_cnt > 0) break;
    }
    g_st.sel = 0; g_st.scroll = 0;
}

static void tl_select_series_filter(int sfilt) {
    if (sfilt < 0 || sfilt > g_series_count) sfilt = 0;
    g_tl_series_filter = sfilt;
    tl_rebuild_active_years();
    int cleared_plat = 0;
    if (g_tl_active_cnt == 0 && g_tl_plat_filter > 0) {
        g_tl_plat_filter = 0;
        cleared_plat = 1;
        tl_rebuild_active_years();
    }
    g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1;
    char msg[96];
    if (g_tl_series_filter > 0) {
        const char *sn = tl_series_display_name(g_tl_series_filter - 1);
        if (cleared_plat)
            snprintf(msg, sizeof(msg), "%s: %s (%s)",
                     g_prefs.language == LANG_PT ? "Evolução" : "Evolution", sn,
                     g_prefs.language == LANG_PT ? "todos os consoles" : "all consoles");
        else
            snprintf(msg, sizeof(msg), "%s: %s",
                     g_prefs.language == LANG_PT ? "Evolução" : "Evolution", sn);
    } else {
        snprintf(msg, sizeof(msg), "%s",
                 g_prefs.language == LANG_PT ? "Linha do tempo: Todas as franquias" : "Timeline: All franchises");
    }
    show_toast(msg);
}

/* Rebuild Acervo (100% of library when g_acervo_plat_filter == 0!) into g_list_idx
 * O(N) linear scan with ZERO qsort — CDB3 already stores games pre-sorted by sort_title! */
static void rebuild_acervo_list(void) {
    int n = gm_count();
    ensure_list_capacity(n);
    g_list_count = 0;
    if (!g_list_idx) { g_list_dirty = 0; return; }
    for (int i = 0; i < n; i++) {
        if (g_acervo_plat_filter > 0 && gm_plat_idx(i) != g_acervo_plat_filter - 1) continue;
        if (g_acervo_quick_filter == 1 && !(gm_is_classic(i) || gm_is_masterpiece(i) || gm_is_gem(i))) continue;
        if (g_acervo_quick_filter == 2 && !gm_has_ptbr(i)) continue;
        g_list_idx[g_list_count++] = i;
    }
    if (g_st.sel >= g_list_count) g_st.sel = g_list_count > 0 ? g_list_count - 1 : 0;
    if (g_st.sel < 0) g_st.sel = 0;
    g_list_dirty = 0;
}

typedef struct {
    const char *en;
    const char *pt;
    const char *match_genre;
    const char *match_dev;
    int         y0, y1;
} CatSlice;

static const CatSlice g_cat_slices[8] = {
    { "1980s Pioneers",     "Pioneiros dos Anos 80", NULL,       NULL,       1980, 1989 },
    { "1990s Golden Age",   "Era de Ouro (Anos 90)", NULL,       NULL,       1990, 1999 },
    { "2000s Portables",    "Portáteis (Anos 2000)", NULL,       NULL,       2000, 2009 },
    { "RPGs",               "RPGs",                  "RPG",      NULL,       0,    0    },
    { "Platformers",        "Plataforma",            "Platform", NULL,       0,    0    },
    { "Fighting & Beat'em", "Luta e Beat 'em Up",    "Fight",    NULL,       0,    0    },
    { "Nintendo Studios",   "Estúdios Nintendo",     NULL,       "Nintendo", 0,    0    },
    { "Capcom & Square",    "Capcom e Square",       NULL,       "Capcom",   0,    0    },
};

static void rebuild_percursos_slice_list(void) {
    const CatSlice *cs = &g_cat_slices[g_cat_bucket % 8];
    int n = gm_count();
    ensure_list_capacity(n);
    g_list_count = 0;
    if (!g_list_idx) { g_list_dirty = 0; return; }
    for (int i = 0; i < n; i++) {
        int ok = 0;
        if (cs->y0 > 0) {
            int yr = gm_year(i);
            ok = (yr >= cs->y0 && yr <= cs->y1);
        } else if (cs->match_genre) {
            const char *gn = gm_genre(i);
            ok = (gn[0] && strcasestr(gn, cs->match_genre) != NULL);
            if (!ok && strcmp(cs->match_genre, "Fight") == 0 && gn[0] && strcasestr(gn, "Beat") != NULL) ok = 1;
        } else if (cs->match_dev) {
            const char *dv = gm_dev(i);
            ok = (dv[0] && strcasestr(dv, cs->match_dev) != NULL);
            if (!ok && strcmp(cs->match_dev, "Capcom") == 0 && dv[0] && strcasestr(dv, "Square") != NULL) ok = 1;
        }
        if (ok) {
            if (g_percursos_quick_filter == 1 && !(gm_is_classic(i) || gm_is_masterpiece(i) || gm_is_gem(i))) continue;
            if (g_percursos_quick_filter == 2 && !gm_has_ptbr(i)) continue;
            g_list_idx[g_list_count++] = i;
        }
    }
    g_sort_cmp_mode = 0;
    if (g_list_count > 1) qsort(g_list_idx, (size_t)g_list_count, sizeof(int), cmp_game_idx);
    if (g_st.sel >= g_list_count) g_st.sel = g_list_count > 0 ? g_list_count - 1 : 0;
    if (g_st.sel < 0) g_st.sel = 0;
    g_list_dirty = 0;
}

/* ---- SCREEN 6: FULL-LIBRARY 4-MODE MUSEUM ---- */
static void render_museum(const CuratorPalette *P) {
    int large = g_prefs.text_large;

    /* Honest fallback when CDB3 store is missing or SD disconnected (Requirement #15!) */
    if (!g_cdb3.loaded || gm_count() == 0) {
        draw_card(g_fb, P, 20, 64, C_W - 40, 140, 12, 0);
        fill_rounded(g_fb, 20, 64, 6, 140, 3, P->warning, 255);
        draw_role_text(g_fb, 38, 78, C_W - 76,
                       g_prefs.language == LANG_PT ? "Acervo do Museu indisponível" : "Museum index unavailable",
                       P->text, TYPE_SECTION);
        draw_role_wrapped(g_fb, 38, 108, C_W - 76, 3,
                          g_prefs.language == LANG_PT
                              ? "Verifique se o cartão SD está inserido e contém /frogui/curator/curator_store.cdb3."
                              : "Check that the SD card is inserted and contains /frogui/curator/curator_store.cdb3.",
                          P->text2, TYPE_BODY, 104, 194);
        render_footer(P, NULL, NULL, NULL, T(STR_BACK));
        return;
    }

    /* Museum Destination Strip (y = 39..75): Distinctive Gallery Masthead with Live Counts */
    fill_rect(g_fb, 0, 39, C_W, 37, P->surface);
    fill_rect(g_fb, 0, 76, C_W, 1, P->separator);
    char mtab_buf[4][40];
    snprintf(mtab_buf[0], sizeof(mtab_buf[0]), "%s (%d)", g_prefs.language == LANG_PT ? "Acervo" : "Archive", gm_count());
    snprintf(mtab_buf[1], sizeof(mtab_buf[1]), "%s", T(STR_TIMELINE_TAB));
    snprintf(mtab_buf[2], sizeof(mtab_buf[2]), "%s (%d)", g_prefs.language == LANG_PT ? "Percursos" : "Series", g_series_count);
    snprintf(mtab_buf[3], sizeof(mtab_buf[3]), "%s (%u)", T(STR_EXHIBITIONS_TAB), (unsigned)g_cdb3.exhibit_count);

    int ty = 43, tx = 16;
    for (int i = 0; i < 4; i++) {
        int tw = typo_measure(TYPE_ACTION, mtab_buf[i]) + 18;
        int act = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        draw_index_tab(g_fb, P, tx, ty, tw, 28, mtab_buf[i], act, foc);
        hit_add(tx, 39, tw, 37, HIT_MUSEUM_SUBTAB, i, 0);
        tx += tw + 8;
    }
    /* Compact live Curator Rank & Passport crest badge on right of masthead when horizontal space permits */
    {
        char plbl[40];
        snprintf(plbl, sizeof(plbl), "◆ %s %d · %d XP",
                 g_prefs.language == LANG_PT ? "Nv" : "Rk", g_prog.rank_idx + 1, g_prog.total_xp);
        int pw = typo_measure(TYPE_BADGE, plbl) + 16;
        int px = C_W - 14 - pw;
        if (px >= tx + 4) {
            /* Accent, not the cursor colour: this badge is never the selection. */
            fill_rounded(g_fb, px, ty + 2, pw, 23, 6, P->raised, 255);
            stroke_rounded(g_fb, px, ty + 2, pw, 23, 6, 1, P->separator);
            draw_role_text(g_fb, px + 8, ty + 6, pw - 12, plbl, P->accent, TYPE_BADGE);
            hit_add(px, 39, pw, 37, HIT_MUSEUM_PASSPORT, 3, 0);
        }
    }

    int body_y = 84;

    if (g_st.sub_tab == 0) {
        /* MODE 0: LIVING MUSEUM GRAND HALL + ACERVO (100% of ALL library games, virtualized!) */
        if (g_list_dirty) rebuild_acervo_list();
        int pt = (g_prefs.language == LANG_PT);

        /* Living Museum Wing Portals Strip (y = 82..106): Immediate sense of place across all wings! */
        {
            int wy = body_y - 2, wx = 16;
            const char *names_pt[] = { "Criadores", "Estúdios", "Vozes", "Culturas", "Som", "Locadora" };
            const char *names_en[] = { "Creators", "Studios", "Voices", "Cultures", "Sound", "Rental" };
            int gap_w = 5;
            int pw = (C_W - 32 - gap_w * 5) / 6;
            for (int w = 0; w < 6; w++) {
                int x = wx + w * (pw + gap_w);
                int focused = g_st.focus_zone == 4 && g_st.museum_wing == w;
                draw_secondary_btn(g_fb, P, x, wy, pw, 24,
                                   pt ? names_pt[w] : names_en[w], focused, 0);
                hit_add(x, wy, pw, 24, HIT_MUSEUM_WING, w, 0);
            }
        }

        int bar_y = body_y + 28;
        /* Archive counter + [SELECT: Todos/Clássicos/PT-BR] + [Y · Console: Todos] */
        char hdr[96];
        if (g_list_count > 0)
            snprintf(hdr, sizeof(hdr), "%s · %d / %d",
                     pt ? "Acervo A–Z" : "Collection A–Z",
                     g_st.sel + 1, g_list_count);
        else
            snprintf(hdr, sizeof(hdr), "%s · 0",
                     pt ? "Acervo A–Z" : "Collection A–Z");
        draw_role_text(g_fb, 18, bar_y + 2, 236, hdr, P->text, TYPE_ACTION);

        char flt[64];
        snprintf(flt, sizeof(flt), "START · %s",
                 g_acervo_plat_filter == 0 ? (pt ? "Console: Todos" : "Console: All")
                                           : db_platform_name(g_platforms[g_acervo_plat_filter - 1].id));
        int fw = typo_measure(TYPE_META, flt) + 16;
        int fx_plat = C_W - 18 - fw;
        fill_rounded(g_fb, fx_plat, bar_y, fw, 24, 6, g_acervo_plat_filter ? P->accent : P->surface, 255);
        stroke_rounded(g_fb, fx_plat, bar_y, fw, 24, 6, 1, P->separator);
        draw_role_text(g_fb, fx_plat + 8, bar_y + 3, fw - 12, flt, g_acervo_plat_filter ? P->on_accent : P->text, TYPE_META);
        hit_add(fx_plat, bar_y, fw, 24, HIT_ACERVO_PLAT_BTN, 0, 0);

        const char *qnames_pt[3] = { "Todos", "Clássicos", "PT-BR" };
        const char *qnames_en[3] = { "All",   "Classics",  "PT-BR" };
        char qflt[48];
        snprintf(qflt, sizeof(qflt), "SEL · %s",
                 (pt ? qnames_pt : qnames_en)[g_acervo_quick_filter % 3]);
        int qw = typo_measure(TYPE_META, qflt) + 16;
        int fx_q = fx_plat - 6 - qw;
        fill_rounded(g_fb, fx_q, bar_y, qw, 24, 6, g_acervo_quick_filter ? P->accent : P->surface, 255);
        stroke_rounded(g_fb, fx_q, bar_y, qw, 24, 6, 1, P->separator);
        draw_role_text(g_fb, fx_q + 8, bar_y + 3, qw - 12, qflt, g_acervo_quick_filter ? P->on_accent : P->text, TYPE_META);
        hit_add(fx_q, bar_y, qw, 24, HIT_ACERVO_QUICK_BTN, 0, 0);

        int gy0 = bar_y + 30;
        int gh  = C_H - 36 - gy0;
        int cols = large ? 2 : 3;
        int gap = 8;
        int cw = (C_W - 38 - gap * (cols - 1)) / cols;
        int ch = 142;
        int vis_rows = (gh + gap) / (ch + gap);
        if (vis_rows < 1) vis_rows = 1;
        if (g_st.sel >= g_list_count) g_st.sel = g_list_count > 0 ? g_list_count - 1 : 0;
        int cur_row = g_st.sel / cols;
        if (cur_row < g_st.scroll) g_st.scroll = cur_row;
        if (cur_row >= g_st.scroll + vis_rows) g_st.scroll = cur_row - vis_rows + 1;

        for (int r = 0; r < vis_rows; r++) {
            for (int c = 0; c < cols; c++) {
                int idx = (g_st.scroll + r) * cols + c;
                if (idx >= g_list_count) break;
                int gi = g_list_idx[idx];
                int cx = 16 + c * (cw + gap);
                int cy = gy0 + r * (ch + gap);
                int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
                int iy = cy;
                /* Every exhibit sits on the same tile so the grid reads as a grid whatever the art's
                 * aspect; the focused tile lifts to `raised` and gets the shared cursor. Same type role
                 * in both states so titles never jump. */
                fill_rounded(g_fb, cx, iy, cw, ch, 8, foc ? P->raised : P->surface, 255);
                if (P->is_hc) stroke_rounded(g_fb, cx, iy, cw, ch, 8, 1, P->separator);
                if (foc) draw_focus_frame(g_fb, P, cx, iy, cw, ch, 8, 0);
                draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cx + 6, iy + 6, cw - 12, ch - 50, 0);
                draw_role_text(g_fb, cx + 8, iy + ch - 40, cw - 16, gm_title(gi), foc ? P->text : P->text2, TYPE_ACTION);
                char m[64];
                int yr = gm_year(gi);
                if (yr > 0) snprintf(m, sizeof(m), "%d · %s", yr, gm_plat_name(gi));
                else        snprintf(m, sizeof(m), "%s", gm_plat_name(gi));
                draw_role_text(g_fb, cx + 8, iy + ch - 20, cw - 16, m, foc ? P->accent : P->text2, TYPE_BADGE);
                hit_add(cx, cy, cw, ch, HIT_CAT_GAME, idx, 0);
            }
        }
        int tot_rows = (g_list_count + cols - 1) / cols;
        draw_scrollbar(g_fb, P, C_W - 14, gy0, gh, g_st.scroll, tot_rows, vis_rows);

    } else if (g_st.sub_tab == 1) {
        /* MODE 1: SMART VISUAL TIMELINE — Auto-skips empty years + Year Scrubber + Franchise Evolution! */
        tl_ensure_ready();
        int ac = g_tl_active_cnt;
        const SeriesBucket *active_sb = (g_tl_series_filter > 0 && g_tl_series_filter <= g_series_count)
                                      ? &g_series_list[g_tl_series_filter - 1] : NULL;
        uint16_t evo_acc = (active_sb && active_sb->theme && !P->is_hc) ? active_sb->theme->accent : P->accent;
        uint16_t evo_on  = (active_sb && active_sb->theme && !P->is_hc) ? active_sb->theme->on_accent : P->on_accent;

        /* Row 1: Action Toolbar — [START · Ano]  [Console: ...]  [SEL · Evolução: ...]  [×] */
        int bar_y = body_y - 2;
        int bx = 16;

        char yr_btn[32];
        snprintf(yr_btn, sizeof(yr_btn), "START · %s", g_prefs.language == LANG_PT ? "Ano" : "Year");
        int jy_w = typo_measure(TYPE_META, yr_btn) + 18;
        fill_rounded(g_fb, bx, bar_y, jy_w, 26, 6, P->surface, 255);
        stroke_rounded(g_fb, bx, bar_y, jy_w, 26, 6, 1, P->separator);
        draw_role_text(g_fb, bx + 9, bar_y + 4, jy_w - 14, yr_btn, P->text, TYPE_META);
        hit_add(bx, bar_y, jy_w, 26, HIT_TL_YEAR_BTN, 0, 0);
        bx += jy_w + 6;

        char flt_s[48];
        snprintf(flt_s, sizeof(flt_s), "L2 · %s",
                 g_tl_plat_filter == 0 ? T(STR_ALL) : db_platform_name(g_platforms[g_tl_plat_filter - 1].id));
        int fw = typo_measure(TYPE_META, flt_s) + 18;
        if (fw > 192) fw = 192;
        fill_rounded(g_fb, bx, bar_y, fw, 26, 6, g_tl_plat_filter ? P->accent : P->surface, 255);
        stroke_rounded(g_fb, bx, bar_y, fw, 26, 6, 1, P->separator);
        draw_role_text(g_fb, bx + 9, bar_y + 4, fw - 16, flt_s, g_tl_plat_filter ? P->on_accent : P->text, TYPE_META);
        hit_add(bx, bar_y, fw, 26, HIT_TL_PLAT_BTN, 0, 0);
        bx += fw + 6;

        int clear_w = (g_tl_plat_filter || g_tl_series_filter) ? 62 : 0;
        int max_sw = (C_W - 18 - clear_w - (clear_w ? 6 : 0)) - bx;
        char ser_s[64];
        if (active_sb)
            snprintf(ser_s, sizeof(ser_s), "SEL · %s: %s",
                     g_prefs.language == LANG_PT ? "Evolução" : "Evolution",
                     tl_series_display_name(g_tl_series_filter - 1));
        else
            snprintf(ser_s, sizeof(ser_s), "SEL · %s",
                     g_prefs.language == LANG_PT ? "Evolução: Todas" : "Evolution: All");
        int sw = typo_measure(TYPE_META, ser_s) + 18;
        if (sw > max_sw) sw = max_sw;
        if (sw < 90) sw = 90;
        fill_rounded(g_fb, bx, bar_y, sw, 26, 6, active_sb ? evo_acc : P->surface, 255);
        stroke_rounded(g_fb, bx, bar_y, sw, 26, 6, 1, active_sb ? evo_acc : P->separator);
        draw_role_text(g_fb, bx + 9, bar_y + 4, sw - 16, ser_s, active_sb ? evo_on : P->text, TYPE_META);
        hit_add(bx, bar_y, sw, 26, HIT_TL_SERIES_BTN, 0, 0);

        if (clear_w > 0) {
            int clx = C_W - 18 - clear_w;
            const char *clbl = (g_prefs.language == LANG_PT) ? "Limpar" : "Reset";
            fill_rounded(g_fb, clx, bar_y, clear_w, 26, 6, P->raised, 255);
            stroke_rounded(g_fb, clx, bar_y, clear_w, 26, 6, 1, P->border);
            int cltw = typo_measure(TYPE_BADGE, clbl);
            draw_role_text(g_fb, clx + (clear_w - cltw) / 2, bar_y + 6, clear_w - 8, clbl, P->text2, TYPE_BADGE);
            hit_add(clx, bar_y, clear_w, 26, HIT_TL_CLEAR_BTN, 0, 0);
        }

        if (g_st.sel >= ac) g_st.sel = ac > 0 ? ac - 1 : 0;
        if (g_st.sel < 0) g_st.sel = 0;

        /* Row 2: Interactive Chronological Year Scrubber Strip (< 1990 1991 [1992] 1993 ... >) */
        int scrub_y = bar_y + 30;
        fill_rounded(g_fb, 16, scrub_y, C_W - 34, 24, 6, P->surface, 255);
        stroke_rounded(g_fb, 16, scrub_y, C_W - 34, 24, 6, 1, P->separator);
        if (ac > 0) {
            /* Left quick jump button (<) */
            int has_prev = (g_st.sel > 0);
            fill_rounded(g_fb, 19, scrub_y + 2, 24, 20, 4, has_prev ? P->raised : P->surface, 255);
            draw_role_text(g_fb, 27, scrub_y + 4, 14, "<", has_prev ? P->text : P->disabled, TYPE_META);
            hit_add(19, scrub_y + 2, 24, 20, HIT_TL_JUMP_PREV, 0, 0);

            /* Right quick jump button (>) */
            int rx_arr = C_W - 18 - 27;
            int has_next = (g_st.sel + 1 < ac);
            fill_rounded(g_fb, rx_arr, scrub_y + 2, 24, 20, 4, has_next ? P->raised : P->surface, 255);
            draw_role_text(g_fb, rx_arr + 8, scrub_y + 4, 14, ">", has_next ? P->text : P->disabled, TYPE_META);
            hit_add(rx_arr, scrub_y + 2, 24, 20, HIT_TL_JUMP_NEXT, 0, 0);

            /* Up to 9 centered active-year pills */
            int strip_x0 = 47;
            int strip_w  = rx_arr - strip_x0 - 4;
            int max_chips = 9;
            int show_chips = (ac < max_chips) ? ac : max_chips;
            int start_ai = g_st.sel - show_chips / 2;
            if (start_ai < 0) start_ai = 0;
            if (start_ai + show_chips > ac) start_ai = ac - show_chips;
            if (start_ai < 0) start_ai = 0;

            int chip_gap = 4;
            int chip_w = (strip_w - chip_gap * (max_chips - 1)) / max_chips;
            if (chip_w < 50) chip_w = 50;
            for (int k = 0; k < show_chips; k++) {
                int ai = start_ai + k;
                int yi = g_tl_active_years[ai];
                const Cdb3YearBucket *yb = &g_cdb3.years[yi];
                int cx = strip_x0 + k * (chip_w + chip_gap);
                int act = (ai == g_st.sel);
                char cb[16];
                if (yb->year > 0) snprintf(cb, sizeof(cb), "%u", (unsigned)yb->year);
                else              snprintf(cb, sizeof(cb), "%s", g_prefs.language == LANG_PT ? "S/ano" : "N/A");
                if (act) {
                    fill_rounded(g_fb, cx, scrub_y + 2, chip_w, 20, 4, evo_acc, 255);
                } else {
                    fill_rounded(g_fb, cx, scrub_y + 2, chip_w, 20, 4, P->raised, 180);
                }
                int ctw = typo_measure(TYPE_BADGE, cb);
                draw_role_text(g_fb, cx + (chip_w - ctw) / 2, scrub_y + 5, chip_w - 4, cb,
                               act ? evo_on : P->text2, TYPE_BADGE);
                hit_add(cx, scrub_y + 2, chip_w, 20, HIT_TL_CHIP, ai, 0);
            }
        } else {
            draw_role_text(g_fb, 28, scrub_y + 4, C_W - 64,
                           g_prefs.language == LANG_PT ? "Nenhum ano com jogos neste filtro" : "No years matching this filter",
                           P->text2, TYPE_META);
        }

        /* Row 3: Play Through History ("Play Chronologically / Próximo Marco" pill at focus_zone == 3) */
        int run_y = scrub_y + 28;
        {
            int chrono_foc = (g_st.focus_zone == 3);
            const char *clbl = T(STR_PLAY_CHRONOLOGICALLY);
            int cw = typo_measure(TYPE_BADGE, clbl) + 34;
            fill_rounded(g_fb, 16, run_y, cw, 24, 6, chrono_foc ? P->accent : P->raised, 255);
            if (chrono_foc) draw_focus_ring(g_fb, P, 16, run_y, cw, 24, 6, 0);
            else            stroke_rounded(g_fb, 16, run_y, cw, 24, 6, 1, P->border);
            icon_play(g_fb, 24, run_y + 6, chrono_foc ? P->on_accent : P->accent);
            draw_role_text(g_fb, 38, run_y + 5, cw - 26, clbl, chrono_foc ? P->on_accent : P->text, TYPE_BADGE);
            hit_add(16, run_y, cw, 24, HIT_TL_PLAY_CHRONO, 0, 0);

            int played_yrs = 0, real_yrs = 0;
            for (int ai = 0; ai < ac; ai++) {
                int yi = g_tl_active_years[ai];
                if (g_cdb3.years[yi].year == 0) continue;
                real_yrs++;
                int ycnt = tl_year_filtered_count(yi);
                for (int k = 0; k < ycnt; k++) {
                    int gi = tl_year_nth_game(yi, k);
                    if (gi >= 0 && gm_is_played_for_stamp(gi)) { played_yrs++; break; }
                }
            }
            char prog[64];
            snprintf(prog, sizeof(prog), "%s: %d / %d",
                     g_prefs.language == LANG_PT ? "Marcos jogados" : "Milestones played",
                     played_yrs, real_yrs);
            draw_role_text(g_fb, 24 + cw, run_y + 5, C_W - 42 - cw, prog, P->text2, TYPE_BADGE);
        }

        int ly = scrub_y + 56;
        int lh = C_H - 34 - ly;
        int row_h = 132;
        int row_gap = 6;
        int vis = (lh + row_gap) / (row_h + row_gap);
        if (vis < 1) vis = 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
        if (g_st.scroll < 0) g_st.scroll = 0;

        if (ac == 0) {
            draw_card(g_fb, P, 16, ly + 8, C_W - 36, 118, 10, 0);
            draw_role_text(g_fb, 32, ly + 24, C_W - 68,
                           g_prefs.language == LANG_PT ? "Nenhum jogo encontrado para esta combinação" : "No games match this filter combination",
                           P->text, TYPE_SECTION);
            draw_role_text(g_fb, 32, ly + 56, C_W - 68,
                           g_prefs.language == LANG_PT ? "Clique em Limpar ou troque o console/franquia acima." : "Click Reset or switch the console/franchise above.",
                           P->text2, TYPE_META);
            fill_rounded(g_fb, 32, ly + 84, 150, 28, 7, P->accent, 255);
            draw_role_text(g_fb, 46, ly + 89, 130,
                           g_prefs.language == LANG_PT ? "Limpar filtros" : "Reset filters",
                           P->on_accent, TYPE_ACTION);
            hit_add(32, ly + 84, 150, 28, HIT_TL_CLEAR_BTN, 0, 0);
        } else {
            /* Subtle vertical evolution spine along the left edge connecting visible years */
            if (active_sb && ac > 1 && vis > 1 && g_st.scroll + 1 < ac) {
                fill_rect(g_fb, 8, ly + 12, 3, row_h + row_gap, evo_acc);
                fill_rounded(g_fb, 6, ly + 8, 7, 7, 3, evo_acc, 255);
                fill_rounded(g_fb, 6, ly + row_h + row_gap + 8, 7, 7, 3, evo_acc, 255);
            }
            for (int i = 0; i < vis && g_st.scroll + i < ac; i++) {
                int ai = g_st.scroll + i;
                int yi = g_tl_active_years[ai];
                const Cdb3YearBucket *yb = &g_cdb3.years[yi];
                int ycnt = tl_year_filtered_count(yi);
                int ry = ly + i * (row_h + row_gap);
                int rfoc = (g_st.focus_zone == 1 && g_st.sel == ai);

                char ybuf[32];
                if (yb->year > 0) snprintf(ybuf, sizeof(ybuf), "%u", (unsigned)yb->year);
                else              snprintf(ybuf, sizeof(ybuf), "%s", g_prefs.language == LANG_PT ? "Sem ano" : "Undated");
                TypoRole yrole = rfoc ? TYPE_SECTION : TYPE_ACTION;
                int ybw = typo_measure(yrole, ybuf) + 18;
                fill_rounded(g_fb, 16, ry, ybw, 26, 6, rfoc ? evo_acc : P->raised, 255);
                if (!rfoc && active_sb) stroke_rounded(g_fb, 16, ry, ybw, 26, 6, 1, evo_acc);
                draw_role_text(g_fb, 25, ry + (rfoc ? 1 : 4), ybw - 12, ybuf, rfoc ? evo_on : P->text, yrole);

                /* True filtered year count + milestone (or Evolution progress!) */
                char info[160];
                const char *ms = (g_prefs.language == LANG_PT) ? c3_str(yb->mile_pt_str) : c3_str(yb->mile_en_str);
                int cur_g = g_tl_row_sel ? g_tl_row_sel[yi] : 0;
                if (cur_g >= ycnt) cur_g = ycnt > 0 ? ycnt - 1 : 0;
                if (g_tl_row_sel) g_tl_row_sel[yi] = cur_g;
                if (active_sb) {
                    if (ms[0]) snprintf(info, sizeof(info), "%d/%d · %s · %s",
                                        ycnt ? cur_g + 1 : 0, ycnt,
                                        tl_series_display_name(g_tl_series_filter - 1), ms);
                    else       snprintf(info, sizeof(info), "%d/%d · %s (%d/%d %s)",
                                        ycnt ? cur_g + 1 : 0, ycnt,
                                        tl_series_display_name(g_tl_series_filter - 1),
                                        ai + 1, ac, g_prefs.language == LANG_PT ? "marcos" : "years");
                } else {
                    if (ms[0]) snprintf(info, sizeof(info), "%d/%d · %s", ycnt ? cur_g + 1 : 0, ycnt, ms);
                    else       snprintf(info, sizeof(info), "%d/%d %s", ycnt ? cur_g + 1 : 0, ycnt,
                                        g_prefs.language == LANG_PT ? "jogos" : "games");
                }
                int end = C_W - 20;
                for (int p = 0; p < MAX_PLATFORMS && end > 420; p++) {
                    if (!yb->year || g_platforms[p].year != yb->year || !count_platform_games(p)) continue;
                    end -= 50;
                    draw_console_controller(g_fb, P, g_platforms[p].id, end, ry - 3, 44, 32);
                }
                draw_role_text(g_fb, 24 + ybw, ry + 5, end - 24 - ybw, info, rfoc ? P->text : P->text2, TYPE_META);

                int gvis = large ? 2 : 4;
                int first = (cur_g >= gvis) ? cur_g - gvis + 1 : 0;
                int gap = 10;
                int cw = (C_W - 38 - gap * (gvis - 1)) / gvis;
                int cy = ry + 30, ch = row_h - 30;
                for (int k = 0; k < gvis && first + k < ycnt; k++) {
                    int gi = tl_year_nth_game(yi, first + k);
                    if (gi < 0) continue;
                    int cx = 16 + k * (cw + gap);
                    int cfoc = rfoc && (first + k == cur_g);
                    int iy = cy + ((cfoc && !g_prefs.reduce_motion) ? -2 : 0);
                    /* Frameless game covers in Timeline: active release stands out unmistakably! */
                    if (cfoc) {
                        fill_rounded(g_fb, cx - 2, iy - 2, cw + 4, ch + 4, 9, P->raised, 255);
                        draw_focus_frame(g_fb, P, cx - 2, iy - 2, cw + 4, ch + 4, 9, 0);
                    } else if (P->is_hc) {
                        stroke_rounded(g_fb, cx, iy, cw, ch, 8, 1, P->separator);
                    }
                    draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cx + 4, iy + 3, cw - 8, ch - 40, 0);
                    if (gm_is_played_for_stamp(gi)) {
                        int bx = cx + cw - 24, by_b = iy + 6;
                        fill_rounded(g_fb, bx, by_b, 18, 18, 5, P->positive, 240);
                        icon_check(g_fb, bx + 3, by_b + 1, P->on_accent);
                    }
                    char eye[48], st[80];
                    format_card_title(gm_title(gi), gm_series(gi), eye, sizeof(eye), st, sizeof(st));
                    draw_role_text(g_fb, cx + 4, iy + ch - 34, cw - 8, st, cfoc ? P->text : P->text2, cfoc ? TYPE_ACTION : TYPE_META);
                    draw_role_text(g_fb, cx + 4, iy + ch - 16, cw - 8, gm_plat_name(gi), cfoc ? evo_acc : P->disabled, TYPE_BADGE);
                    hit_add(cx, cy, cw, ch, HIT_TL_GAME, ai, first + k);
                }
            }
            draw_scrollbar(g_fb, P, C_W - 14, ly, lh, g_st.scroll, ac, vis);
        }

    } else if (g_st.sub_tab == 2) {
        /* MODE 2: PERCURSOS — 80+ Discover Series + Genre/Studio Pathways + Guided Curator Journeys! */
        char m0[32], m2[40];
        snprintf(m0, sizeof(m0), "%s (%d)", g_prefs.language == LANG_PT ? "Séries" : "Series", g_series_count);
        const char *m1 = g_prefs.language == LANG_PT ? "Gêneros e Estúdios" : "Genres & Studios";
        snprintf(m2, sizeof(m2), "%s (%d)", g_prefs.language == LANG_PT ? "Jornadas" : "Journeys", csp_journey_count());
        int w0 = typo_measure(TYPE_META, m0) + 16;
        int w1 = typo_measure(TYPE_META, m1) + 16;
        int w2 = typo_measure(TYPE_META, m2) + 16;
        fill_rounded(g_fb, 16, body_y, w0, 24, 6, g_percursos_mode == 0 ? P->accent : P->surface, 255);
        draw_role_text(g_fb, 24, body_y + 3, w0 - 12, m0, g_percursos_mode == 0 ? P->on_accent : P->text, TYPE_META);
        hit_add(16, body_y, w0, 24, HIT_PERCURSOS_MODE, 0, 0);
        int x1 = 22 + w0;
        fill_rounded(g_fb, x1, body_y, w1, 24, 6, g_percursos_mode == 1 ? P->accent : P->surface, 255);
        draw_role_text(g_fb, x1 + 8, body_y + 3, w1 - 12, m1, g_percursos_mode == 1 ? P->on_accent : P->text, TYPE_META);
        hit_add(x1, body_y, w1, 24, HIT_PERCURSOS_MODE, 1, 0);
        int x2 = x1 + w1 + 6;
        fill_rounded(g_fb, x2, body_y, w2, 24, 6, g_percursos_mode == 2 ? P->accent : P->surface, 255);
        draw_role_text(g_fb, x2 + 8, body_y + 3, w2 - 12, m2, g_percursos_mode == 2 ? P->on_accent : P->text, TYPE_META);
        hit_add(x2, body_y, w2, 24, HIT_PERCURSOS_MODE, 2, 0);

        if (g_percursos_mode == 1) {
            if (g_list_dirty) rebuild_percursos_slice_list();
            const char *pq_pt[3] = { "Todos", "Clássicos", "PT-BR" };
            const char *pq_en[3] = { "All",   "Classics",  "PT-BR" };
            char qf[48];
            snprintf(qf, sizeof(qf), "SEL · %s", (g_prefs.language == LANG_PT ? pq_pt : pq_en)[g_percursos_quick_filter % 3]);
            int qw = typo_measure(TYPE_META, qf) + 14;
            int qx = C_W - 18 - qw;
            fill_rounded(g_fb, qx, body_y, qw, 24, 6, g_percursos_quick_filter ? P->accent : P->surface, 255);
            stroke_rounded(g_fb, qx, body_y, qw, 24, 6, 1, P->separator);
            draw_role_text(g_fb, qx + 7, body_y + 3, qw - 10, qf, g_percursos_quick_filter ? P->on_accent : P->text, TYPE_META);
            hit_add(qx, body_y, qw, 24, HIT_PERCURSOS_QUICK_BTN, 0, 0);

            char pcnt[32];
            snprintf(pcnt, sizeof(pcnt), "%d / %d", g_list_count ? g_st.sel + 1 : 0, g_list_count);
            int pw = typo_measure(TYPE_META, pcnt);
            draw_role_text(g_fb, qx - 10 - pw, body_y + 4, pw + 4, pcnt, P->text2, TYPE_META);
        }

        int py = body_y + 32;
        int ph = C_H - 36 - py;
        if (g_percursos_mode == 0) {
            int cols = large ? 1 : 2;
            int row_h = large ? 84 : 90;
            int gap = 8;
            int cw = (C_W - 38 - (cols - 1) * gap) / cols;
            int vis_rows = fit_rows(ph, row_h, gap);
            if (vis_rows < 1) vis_rows = 1;
            if (g_st.sel >= g_series_count) g_st.sel = g_series_count > 0 ? g_series_count - 1 : 0;
            int cur_row = g_st.sel / cols;
            if (cur_row < g_st.scroll) g_st.scroll = cur_row;
            if (cur_row >= g_st.scroll + vis_rows) g_st.scroll = cur_row - vis_rows + 1;

            for (int r = 0; r < vis_rows; r++) {
                for (int c = 0; c < cols; c++) {
                    int si = (g_st.scroll + r) * cols + c;
                    if (si >= g_series_count) break;
                    const SeriesBucket *sb = &g_series_list[si];
                    int cx = 16 + c * (cw + gap);
                    int cy = py + r * (row_h + gap);
                    int foc = (g_st.focus_zone == 1 && g_st.sel == si);
                    uint16_t bg  = (!P->is_hc && sb->theme) ? sb->theme->surface : (foc ? P->raised : P->surface);
                    uint16_t fg  = (!P->is_hc && sb->theme) ? sb->theme->text    : P->text;
                    uint16_t fg2 = (!P->is_hc && sb->theme) ? sb->theme->text2   : P->text2;
                    uint16_t acc = (!P->is_hc && sb->theme) ? sb->theme->accent  : P->accent;
                    fill_rounded(g_fb, cx, cy, cw, row_h, 10, bg, 255);
                    fill_rounded(g_fb, cx, cy, 6, row_h, 3, acc, 255);
                    if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, row_h, 10, 0);

                    int cov_x = cx + cw - 100;
                    for (int m = 0; m < 2 && m < sb->count; m++)
                        draw_game_art(g_fb, P, sb->games[m], RES_VAR_THUMB, cov_x + m * 46, cy + 12, 42, row_h - 24, 1);

                    int tw = cw - 120;
                    const char *sname = (sb->theme && sb->theme->key[0] != '*') ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en) : sb->name;
                    const char *mood  = sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->mood_pt : sb->theme->mood_en) : "";
                    if (mood[0]) draw_role_text(g_fb, cx + 14, cy + 8, tw, mood, acc, TYPE_BADGE);
                    draw_role_text(g_fb, cx + 14, cy + (mood[0] ? 25 : 14), tw, sname, fg, TYPE_ACTION);
                    char meta[64];
                    if (sb->year_max > 0 && sb->year_min < 9999)
                        snprintf(meta, sizeof(meta), "%d–%d · %d %s", sb->year_min, sb->year_max, sb->total_matching,
                                 g_prefs.language == LANG_PT ? "jogos" : "games");
                    else
                        i18n_fmt_games_count(sb->total_matching, meta, sizeof(meta));
                    draw_role_text(g_fb, cx + 14, cy + row_h - 23, tw, meta, fg2, TYPE_META);
                    hit_add(cx, cy, cw, row_h, HIT_SERIES_CARD, si, 0);
                }
            }
            int tot_rows = (g_series_count + cols - 1) / cols;
            draw_scrollbar(g_fb, P, C_W - 14, py, ph, g_st.scroll, tot_rows, vis_rows);
        } else if (g_percursos_mode == 2) {
            /* MODE 2.2: GUIDED CURATOR JOURNEYS (Phase B — CSP1 journeys_pack.bin + user_journeys.tsv!) */
            int pt = (g_prefs.language == LANG_PT);
            int jcnt = csp_journey_count();
            if (jcnt <= 0) {
                draw_card(g_fb, P, 16, py + 6, C_W - 32, 88, 10, 0);
                draw_role_text(g_fb, 32, py + 32, C_W - 64, T(STR_NO_JOURNEYS_YET), P->text2, TYPE_BODY);
            } else if (g_journey_active_idx < 0 || g_journey_active_idx >= jcnt) {
                /* Journey Overview List */
                int row_h = large ? 96 : 86, gap = 8;
                int vis = fit_rows(ph, row_h, gap);
                if (vis < 1) vis = 1;
                if (g_st.sel >= jcnt) g_st.sel = jcnt - 1;
                if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
                if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

                for (int i = 0; i < vis && g_st.scroll + i < jcnt; i++) {
                    int ji = g_st.scroll + i;
                    const CspJourneyHdr *jh = csp_journey_hdr(ji);
                    if (!jh) continue;
                    int ry = py + i * (row_h + gap);
                    int foc = (g_st.focus_zone == 1 && g_st.sel == ji);
                    draw_card(g_fb, P, 16, ry, C_W - 38, row_h, 10, foc);
                    fill_rounded(g_fb, 16, ry, 5, row_h, 2, P->accent, 255);
                    if (foc) draw_focus_ring(g_fb, P, 16, ry, C_W - 38, row_h, 10, 0);

                    /* Up to 2 stop covers on left */
                    int drawn = 0;
                    for (int s = 0; s < (int)jh->stop_count && drawn < 2; s++) {
                        const CspJourneyStop *st = csp_journey_stop(ji, s);
                        if (!st) continue;
                        int gi = cdb3_find_id(csp_journey_str(st->game_id_off));
                        if (gi >= 0) {
                            draw_game_cover(g_fb, P, gi, RES_VAR_THUMB, 26 + drawn * 52, ry + 10, 48, row_h - 20, 0);
                            drawn++;
                        }
                    }
                    int rx = (drawn > 0) ? (26 + drawn * 52 + 8) : 30;
                    int rw = C_W - 34 - rx;

                    int visited = 0, played = 0, total = 0;
                    user_journey_progress(ji, &visited, &played, &total);
                    int complete = (total > 0 && played >= total);
                    char pbuf[48];
                    if (complete)
                        snprintf(pbuf, sizeof(pbuf), "★ %s", T(STR_JOURNEY_COMPLETE));
                    else
                        snprintf(pbuf, sizeof(pbuf), "%d/%d %s · %d %s",
                                 played, total, T(STR_JOURNEY_PLAYED), total, T(STR_JOURNEY_STOPS));
                    int pw = typo_measure(TYPE_BADGE, pbuf) + 14;
                    fill_rounded(g_fb, C_W - 30 - pw, ry + 8, pw, 20, 5,
                                 complete ? P->positive : (visited > 0 ? P->accent : P->raised), 255);
                    draw_role_text(g_fb, C_W - 23 - pw, ry + 10, pw - 10, pbuf,
                                   (complete || visited > 0) ? P->on_accent : P->text2, TYPE_BADGE);

                    const char *era = csp_journey_str(jh->era_off);
                    draw_role_text(g_fb, rx, ry + 8, rw - pw - 12, era[0] ? era : T(STR_GUIDED_JOURNEYS), P->accent, TYPE_BADGE);
                    const char *jtitle = pt ? csp_journey_str(jh->title_pt_off) : csp_journey_str(jh->title_en_off);
                    if (!jtitle[0]) jtitle = csp_journey_str(jh->title_en_off);
                    draw_role_text(g_fb, rx, ry + 26, rw - 8, jtitle, P->text, TYPE_ACTION);
                    const char *jdesc = pt ? csp_journey_str(jh->desc_pt_off) : csp_journey_str(jh->desc_en_off);
                    if (!jdesc[0]) jdesc = csp_journey_str(jh->desc_en_off);
                    draw_role_wrapped_clean(g_fb, rx, ry + 48, rw - 8, 2, jdesc, P->text2, TYPE_META, ry + 45, ry + row_h - 4);
                    hit_add(16, ry, C_W - 38, row_h, HIT_JOURNEY_CARD, ji, 0);
                }
                draw_scrollbar(g_fb, P, C_W - 14, py, ph, g_st.scroll, jcnt, vis);
            } else {
                /* Active Journey Stops View */
                int ji = g_journey_active_idx;
                const CspJourneyHdr *jh = csp_journey_hdr(ji);
                int scnt = jh ? (int)jh->stop_count : 0;
                const char *jid = jh ? csp_journey_str(jh->id_off) : "";
                int visited = 0, played = 0, total = 0;
                user_journey_progress(ji, &visited, &played, &total);

                fill_rounded(g_fb, 16, py, C_W - 32, 40, 8, P->surface, 255);
                stroke_rounded(g_fb, 16, py, C_W - 32, 40, 8, 1, P->separator);
                const char *back_lbl = pt ? "< Jornadas" : "< Journeys";
                int bw = typo_measure(TYPE_BADGE, back_lbl) + 14;
                fill_rounded(g_fb, 22, py + 8, bw, 24, 6, P->raised, 255);
                draw_role_text(g_fb, 29, py + 12, bw - 10, back_lbl, P->accent, TYPE_BADGE);
                hit_add(22, py + 8, bw, 24, HIT_JOURNEY_BACK, 0, 0);

                const char *jtitle = jh ? (pt ? csp_journey_str(jh->title_pt_off) : csp_journey_str(jh->title_en_off)) : "";
                char jhdr[96];
                snprintf(jhdr, sizeof(jhdr), "%s (%d/%d %s)", jtitle, played, total, T(STR_JOURNEY_PLAYED));
                draw_role_text(g_fb, 30 + bw, py + 10, C_W - 56 - bw, jhdr, P->text, TYPE_ACTION);

                int sy0 = py + 48, sh = ph - 48;
                int row_h = large ? 72 : 64, gap = 6;
                int vis = fit_rows(sh, row_h, gap);
                if (vis < 1) vis = 1;
                if (g_st.sel >= scnt) g_st.sel = scnt > 0 ? scnt - 1 : 0;
                if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
                if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

                for (int i = 0; i < vis && g_st.scroll + i < scnt; i++) {
                    int s = g_st.scroll + i;
                    const CspJourneyStop *st = csp_journey_stop(ji, s);
                    if (!st) continue;
                    const char *gid = csp_journey_str(st->game_id_off);
                    int gi = cdb3_find_id(gid);
                    const char *cid = (gi >= 0) ? gm_id(gi) : gid;
                    int jst = user_journey_get_state(jid, cid);
                    if (gi >= 0 && gm_is_played_for_stamp(gi) && jst < JSTEP_PLAYED) jst = JSTEP_PLAYED;

                    int ry = sy0 + i * (row_h + gap);
                    int foc = (g_st.focus_zone == 1 && g_st.sel == s);
                    fill_rounded(g_fb, 16, ry, C_W - 38, row_h, 9, foc ? P->raised : P->surface, 255);
                    if (foc) draw_focus_ring(g_fb, P, 16, ry, C_W - 38, row_h, 9, 0);

                    /* Step circle badge */
                    char snum[8];
                    snprintf(snum, sizeof(snum), "%d", (int)st->step_num);
                    fill_rounded(g_fb, 24, ry + row_h / 2 - 12, 24, 24, 12,
                                 jst == JSTEP_PLAYED ? P->positive : (jst == JSTEP_READ ? P->accent : P->raised), 255);
                    draw_role_text(g_fb, 32, ry + row_h / 2 - 7, 16, snum,
                                   jst > JSTEP_UNVISITED ? P->on_accent : P->text, TYPE_BADGE);

                    if (gi >= 0) draw_game_art(g_fb, P, gi, RES_VAR_THUMB, 54, ry + 8, 44, row_h - 16, 1);

                    int tx = (gi >= 0) ? 106 : 56;
                    int tw = C_W - 30 - tx;
                    const char *st_lbl = (gi >= 0 && !gm_avail(gi)) ? T(STR_NOT_IN_LIBRARY)
                                       : (jst == JSTEP_PLAYED)      ? T(STR_JOURNEY_PLAYED)
                                       : (jst == JSTEP_READ)        ? T(STR_JOURNEY_READ)
                                                                    : T(STR_JOURNEY_UNVISITED);
                    int sw = typo_measure(TYPE_BADGE, st_lbl) + 12;
                    uint16_t sbg = (jst == JSTEP_PLAYED) ? P->positive_bg : (jst == JSTEP_READ ? P->raised : P->canvas);
                    uint16_t sfg = (gi >= 0 && !gm_avail(gi)) ? P->warning : (jst == JSTEP_PLAYED ? P->positive : (jst == JSTEP_READ ? P->accent : P->text2));
                    fill_rounded(g_fb, C_W - 28 - sw, ry + 7, sw, 18, 5, sbg, 255);
                    draw_role_text(g_fb, C_W - 22 - sw, ry + 9, sw - 8, st_lbl, sfg, TYPE_BADGE);

                    const char *gtitle = (gi >= 0) ? gm_title(gi) : gid;
                    draw_role_text(g_fb, tx, ry + 6, tw - sw - 12, gtitle, P->text, TYPE_ACTION);
                    const char *prompt = pt ? csp_journey_str(st->prompt_pt_off) : csp_journey_str(st->prompt_en_off);
                    if (!prompt[0]) prompt = csp_journey_str(st->prompt_en_off);
                    draw_role_wrapped_clean(g_fb, tx, ry + 26, tw - 6, 2, prompt, P->text2, TYPE_BADGE, ry + 24, ry + row_h - 3);
                    hit_add(16, ry, C_W - 38, row_h, HIT_JOURNEY_STOP, s, 0);
                }
                draw_scrollbar(g_fb, P, C_W - 14, sy0, sh, g_st.scroll, scnt, vis);
            }
        } else {
            if (g_list_dirty) rebuild_percursos_slice_list();
            int lw = 196;
            for (int i = 0; i < 8; i++) {
                int sy = py + i * 36;
                int act = (g_cat_bucket == i);
                int foc = (g_st.focus_zone == 3 && g_cat_bucket == i);
                fill_rounded(g_fb, 16, sy, lw, 32, 8, act ? P->accent : P->surface, 255);
                if (foc) draw_focus_ring(g_fb, P, 16, sy, lw, 32, 8, act);
                draw_role_text(g_fb, 26, sy + 6, lw - 20, g_prefs.language == LANG_PT ? g_cat_slices[i].pt : g_cat_slices[i].en,
                               act ? P->on_accent : P->text, TYPE_META);
                hit_add(16, sy, lw, 32, HIT_CAT_SLICE, i, 0);
            }
            int rx = 16 + lw + 12, rw = C_W - rx - 20;
            int row_h = 42;
            int vis = fit_rows(ph, row_h, 4);
            if (vis < 1) vis = 1;
            if (g_st.sel >= g_list_count) g_st.sel = g_list_count > 0 ? g_list_count - 1 : 0;
            if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
            if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
            for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
                int idx = g_st.scroll + i;
                int gi = g_list_idx[idx];
                int ry = py + i * (row_h + 4);
                int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
                fill_rounded(g_fb, rx, ry, rw, row_h, 8, foc ? P->raised : P->surface, 255);
                if (foc) draw_focus_ring(g_fb, P, rx, ry, rw, row_h, 8, 0);
                draw_game_art(g_fb, P, gi, RES_VAR_THUMB, rx + 6, ry + 4, 34, 34, 1);
                draw_role_text(g_fb, rx + 46, ry + 5, rw - 56, gm_title(gi), P->text, TYPE_ACTION);
                char m[64];
                int yr = gm_year(gi);
                if (yr > 0) snprintf(m, sizeof(m), "%d · %s", yr, gm_plat_name(gi));
                else        snprintf(m, sizeof(m), "%s", gm_plat_name(gi));
                draw_role_text(g_fb, rx + 46, ry + 23, rw - 56, m, P->text2, TYPE_META);
                hit_add(rx, ry, rw, row_h, HIT_CAT_GAME, idx, 0);
            }
            draw_scrollbar(g_fb, P, C_W - 14, py, ph, g_st.scroll, g_list_count, vis);
        }

    } else {
        /* MODE 3: CURATOR MAGAZINE (Category Pills + Reading Bookmarks + Sound Museum & Passport Entries) */
        /* v7 LIVING MUSEUM — Decluttered Magazine Cover Stage (replaces 3 stacked SaaS pill rows!) */
        int pt = (g_prefs.language == LANG_PT);
        int cat_y = body_y - 2;
        int ecnt = mag_build_list();
        if (g_st.sel >= ecnt) g_st.sel = ecnt > 0 ? ecnt - 1 : 0;

        /* Single refined editorial header strip: Magazine Issue Filter + clean Museum Wing portals */
        {
            char flbl[48];
            snprintf(flbl, sizeof(flbl), "SEL · %s (%d)", T(mag_cats[g_mag_cat]), ecnt);
            int fw = typo_measure(TYPE_BADGE, flbl) + 16;
            int foc_c = (g_st.focus_zone == 3);
            fill_rounded(g_fb, 16, cat_y, fw, 24, 6, P->accent, 255);
            if (foc_c) draw_focus_ring(g_fb, P, 16, cat_y, fw, 24, 6, 1);
            draw_role_text(g_fb, 24, cat_y + 4, fw - 10, flbl, P->on_accent, TYPE_BADGE);
            hit_add(16, cat_y, fw, 24, HIT_MAG_CAT, mag_next_category(1), 0);

            int ax = 16 + fw + 8;
            struct { const char *pt; const char *en; int hit; int arg; uint16_t col; } wings[5] = {
                { "Criadores", "Creators", HIT_MUSEUM_ENTITIES, 0, P->warning },
                { "Vozes",     "Voices",   HIT_MUSEUM_VOICES,   0, P->positive },
                { "Cofre",     "Vault",    HIT_MUSEUM_RADAR,    0, P->accent },
                { "Culturas",  "Cultures", HIT_MUSEUM_BRAZIL,   0, P->positive },
                { "Y · Som",   "Y · Sound",HIT_MUSEUM_SOUND,    1, P->accent },
            };
            for (int w = 0; w < 5; w++) {
                const char *wl = pt ? wings[w].pt : wings[w].en;
                int ww = typo_measure(TYPE_BADGE, wl) + 14;
                if (ax + ww > C_W - 14) break;
                fill_rounded(g_fb, ax, cat_y, ww, 24, 6, P->surface, 255);
                stroke_rounded(g_fb, ax, cat_y, ww, 24, 6, 1, P->separator);
                draw_role_text(g_fb, ax + 7, cat_y + 4, ww - 10, wl, wings[w].col, TYPE_BADGE);
                hit_add(ax, cat_y, ww, 24, wings[w].hit, wings[w].arg, 0);
                ax += ww + 6;
            }
        }

        /* Featured Selected Exhibition Masthead Cover Stage (real gameplay photography!) */
        int feat_y = cat_y + 28, feat_h = large ? 124 : 130;
        if (ecnt > 0 && g_st.sel >= 0 && g_st.sel < ecnt) {
            int fei = mag_idx[g_st.sel];
            const Cdb3ExhibitHdr *fex = &g_cdb3.exhibits[fei];
            int lead_gi = (fex->game_count > 0 && g_cdb3.exhibit_games[fex->game_start] < g_cdb3.game_count)
                        ? (int)g_cdb3.exhibit_games[fex->game_start] : -1;
            int has_bg = (lead_gi >= 0) ? draw_game_stage_backdrop(g_fb, P, lead_gi, 16, feat_y, C_W - 32, feat_h, 1) : 0;
            if (!has_bg) draw_atmos_stage(g_fb, P, 16, feat_y, C_W - 32, feat_h, P->accent);
            /* Preview of the focused essay, not a second selection: the cursor lives on the list row. */
            stroke_rounded(g_fb, 16, feat_y, C_W - 32, feat_h, 10, 1, P->separator);

            if (lead_gi >= 0) {
                draw_game_cover(g_fb, P, lead_gi, RES_VAR_CARD, C_W - 120, feat_y + 12, 90, feat_h - 24, 0);
            }
            int tx0 = 30, tw0 = C_W - 166;
            /* Preview pane: the focused row right below already names the essay (category, era, title),
             * so this pane shows what the row cannot: the teaser and how many cited games it walks through. */
            char fmeta[96];
            snprintf(fmeta, sizeof(fmeta), "CURATOR MAGAZINE · #%02d  ·  %u %s",
                     fei + 1, (unsigned)fex->game_count, pt ? "jogos citados" : "games featured");
            fill_rect(g_fb, tx0, feat_y + 15, 3, 13, P->accent);
            draw_role_text(g_fb, tx0 + 9, feat_y + 14, tw0 - 10, fmeta, P->accent, TYPE_BADGE);

            const char *fhk = pt ? c3_str(fex->hook_pt_str) : c3_str(fex->hook_en_str);
            if (!fhk[0]) fhk = pt ? c3_str(fex->title_pt_str) : c3_str(fex->title_en_str);
            int hk_lines = (feat_h - 50) / typo_spec(TYPE_BODY).line_h;
            draw_role_wrapped_clean(g_fb, tx0, feat_y + 38, tw0, hk_lines, fhk, P->text, TYPE_BODY,
                                    feat_y + 34, feat_y + feat_h - 6);
            hit_add(16, feat_y, C_W - 32, feat_h, HIT_MUSEUM_ROW, fei, g_st.sel);
        }

        int list_y = feat_y + feat_h + 6;
        int list_h = C_H - 36 - list_y;
        /* Compact index rows (cover pair + category/era + title): the hook is already shown in the
         * preview above, so repeating it per row only cost a row of space. */
        int row_h = large ? 60 : 52;
        int gap = 6;
        int vis = fit_rows(list_h, row_h, gap);
        if (vis < 1) vis = 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        for (int i = 0; i < vis && g_st.scroll + i < ecnt; i++) {
            int pos_i = g_st.scroll + i;
            int ei = mag_idx[pos_i];
            const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[ei];
            int ry = list_y + i * (row_h + gap);
            int foc = (g_st.focus_zone == 1 && g_st.sel == pos_i);
            /* LEARN MODE: Editorial Exhibition Index — clean hairlines, NO repetitive boxes around unfocused essays! */
            if (foc) {
                fill_rounded(g_fb, 16, ry, C_W - 38, row_h, 10, P->raised, 255);
                fill_rounded(g_fb, 16, ry, 4, row_h, 2, P->accent, 255);
                draw_focus_frame(g_fb, P, 16, ry, C_W - 38, row_h, 10, 0);
            } else {
                fill_rect(g_fb, 18, ry + row_h + 3, C_W - 42, 1, P->separator);
            }

            int drawn = 0;
            int picked[2] = { -1, -1 };
            /* Pass 1: prefer cited games that have real cover artwork! */
            for (uint16_t k = 0; k < ex->game_count && drawn < 2; k++) {
                uint32_t gi = g_cdb3.exhibit_games[ex->game_start + k];
                if (gi < g_cdb3.game_count && gm_has_cover((int)gi)) {
                    picked[drawn++] = (int)gi;
                }
            }
            /* Pass 2: fallback only if fewer than 2 cited games had cover flags */
            for (uint16_t k = 0; k < ex->game_count && drawn < 2; k++) {
                uint32_t gi = g_cdb3.exhibit_games[ex->game_start + k];
                if (gi < g_cdb3.game_count && (int)gi != picked[0]) {
                    picked[drawn++] = (int)gi;
                }
            }
            for (int d = 0; d < drawn; d++) {
                draw_game_cover(g_fb, P, picked[d], RES_VAR_THUMB, 24 + d * 44, ry + 5, 40, row_h - 10, 0);
            }
            int rx = (drawn > 0) ? 118 : 28;
            int rw = (C_W - 38) - (rx - 16) - 12;
            /* Museum Passport: count how many games in this exhibition the player has actually played! */
            int played_n = 0;
            for (uint16_t k = 0; k < ex->game_count; k++) {
                uint32_t gi = g_cdb3.exhibit_games[ex->game_start + k];
                if (gi < g_cdb3.game_count && (gm_playtime((int)gi) > 0 || gm_recent_rank((int)gi) > 0)) played_n++;
            }
            /* Reading Status Pill (Read / Reading X%) + Passport Stamp Pill */
            const UserReadingEntry *ur = user_reading_get(c3_str(ex->id_str));
            int right_edge = C_W - 30;
            {
                char stmp[40];
                int complete = (ex->game_count > 0 && played_n >= (int)ex->game_count);
                if (complete)
                    snprintf(stmp, sizeof(stmp), "◆ %s %d/%u", pt ? "COMPLETO" : "STAMPED", played_n, (unsigned)ex->game_count);
                else
                    snprintf(stmp, sizeof(stmp), "%s %d/%u", pt ? "Jogados" : "Played", played_n, (unsigned)ex->game_count);
                int sw = typo_measure(TYPE_BADGE, stmp) + 12;
                int sx = right_edge - sw;
                fill_rounded(g_fb, sx, ry + 5, sw, 18, 5, complete ? P->positive : (played_n > 0 ? P->accent : P->raised), 255);
                draw_role_text(g_fb, sx + 6, ry + 7, sw - 8, stmp, (complete || played_n > 0) ? P->on_accent : P->text2, TYPE_BADGE);
                right_edge = sx - 6;
            }
            if (ur && (ur->completed || ur->pct > 0)) {
                char rbuf[28];
                if (ur->completed) snprintf(rbuf, sizeof(rbuf), "%s", T(STR_BADGE_READ));
                else               snprintf(rbuf, sizeof(rbuf), "%s %u%%", T(STR_BADGE_READING), (unsigned)ur->pct);
                int rbw = typo_measure(TYPE_BADGE, rbuf) + 12;
                int rbx = right_edge - rbw;
                if (rbx > rx + 70) {
                    fill_rounded(g_fb, rbx, ry + 5, rbw, 18, 5, ur->completed ? P->positive_bg : P->raised, 255);
                    draw_role_text(g_fb, rbx + 6, ry + 7, rbw - 8, rbuf, ur->completed ? P->positive : P->accent, TYPE_BADGE);
                    right_edge = rbx - 6;
                }
            }
            char tag[112];
            snprintf(tag, sizeof(tag), "%s · %s",
                     pt ? c3_str(ex->cat_pt_str) : c3_str(ex->cat_en_str),
                     c3_str(ex->era_str));
            draw_role_text(g_fb, rx, ry + 6, right_edge - rx - 4, tag, P->accent, TYPE_BADGE);
            draw_role_text(g_fb, rx, ry + row_h - 27, rw,
                           pt ? c3_str(ex->title_pt_str) : c3_str(ex->title_en_str),
                           foc ? P->text : P->text2, TYPE_ACTION);
            hit_add(16, ry, C_W - 38, row_h, HIT_MUSEUM_ROW, ei, pos_i);
        }
        draw_scrollbar(g_fb, P, C_W - 14, list_y, list_h, g_st.scroll, ecnt, vis);
    }

    /* Footer + Random Bottom Discover Pill */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int pill_x = draw_random_discover_pill(P, fy, 0);
        int fx = 12;
        int wing_focus = g_st.sub_tab == 0 && g_st.focus_zone == 4;
        int pt = g_prefs.language == LANG_PT;
        const char *action = wing_focus ? (pt ? "Entrar" : "Enter")
                           : g_st.focus_zone == 1 && (g_st.sub_tab <= 1 ||
                             (g_st.sub_tab == 2 && g_percursos_mode == 1)) ? T(STR_PLAY)
                           : g_st.sub_tab == 3 ? (pt ? "Ler" : "Read") : T(STR_CONFIRM);
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), action);
        if (wing_focus) {
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "D-Pad", pt ? "Escolher ala" : "Choose wing");
        } else if (g_st.sub_tab == 0) {
            if (g_st.focus_zone == 1 && fx + 105 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
            if (fx + 56 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "L2", "A-Z");
            if (fx + 74 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "X", T(STR_SEARCH));
        } else if (g_st.sub_tab == 1) {
            if (g_st.focus_zone == 1) fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
            if (fx + 98 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", g_prefs.language == LANG_PT ? "Evolução" : "Evolution");
            if (fx + 90 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "START", pt ? "Ano" : "Year");
        } else if (g_st.sub_tab == 2) {
            if (g_percursos_mode == 2 && g_journey_active_idx >= 0) {
                if (fx + 74 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
            } else {
                if (g_percursos_mode == 1 && g_st.focus_zone == 1)
                    fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
                if (fx + 104 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "START", pt ? "Modo" : "Mode");
                if (g_percursos_mode == 1 && fx + 56 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "L2", "A-Z");
                if (fx + 74 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "X", T(STR_SEARCH));
            }
        } else {
            if (fx + 86 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", g_prefs.language == LANG_PT ? "Som" : "Sound");
            if (fx + 76 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", g_prefs.language == LANG_PT ? "Tema" : "Filter");
            if (fx + 74 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "X", T(STR_SEARCH));
        }
        if (fx + 72 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", "Menu");
        if (fx + 62 < pill_x) draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

/* ---- SCREEN 7: LAZY VIRTUALIZED EXHIBITION VIEWER ---- */
/* A chapter's picture, footer and controller actions share one catalog index. */
static int g_article_body_y;
static int g_article_return_px = -1;
static int article_game(const Cdb3ExhibitHdr *ex, int pos) {
    if (!ex || pos < 0 || pos >= ex->game_count) return -1;
    uint32_t gi = g_cdb3.exhibit_games[ex->game_start + pos];
    return gi < g_cdb3.game_count ? (int)gi : -1;
}

static int article_chapter(void) {
    int k = 0;
    int gslot = 0;
    for (unsigned i = 0; i < g_art_layout.image_count; i++) {
        if (g_art_layout.images[i].is_ed) continue;
        if (g_article_body_y + g_art_layout.images[i].y <= g_article_scroll_px + 32) k = gslot;
        gslot++;
    }
    return k;
}

static void article_jump_chapter(int dir) {
    int dest = dir > 0 ? g_article_max_px : 0;
    for (unsigned i = 0; i < g_art_layout.image_count; i++) {
        int y = g_article_body_y + g_art_layout.images[i].y;
        if (dir > 0 && y > g_article_scroll_px + 32) { dest = y; break; }
        if (dir < 0 && y < g_article_scroll_px - 32) dest = y;
    }
    g_article_scroll_px = dest > g_article_max_px ? g_article_max_px : dest;
}

static void article_draw_photos(const CuratorPalette *P, const Cdb3ExhibitHdr *ex,
                                const Cdb3ExhibitBody *eb, const Cdb3Block *blocks,
                                int cy, int top, int bottom) {
    int pt = g_prefs.language == LANG_PT;
    int total_game_chapters = 0;
    for (unsigned i = 0; i < g_art_layout.image_count; i++) {
        const Cdb3Block *b0 = blocks + g_art_layout.images[i].block;
        if (b0->text_off < eb->raw_len && b0->text_len <= eb->raw_len - b0->text_off &&
            b0->text_len > 4 && memcmp(eb->raw_buf + b0->text_off, "@ed:", 4) == 0)
            continue;
        total_game_chapters++;
    }
    int game_slot = 0;
    for (unsigned i = 0; i < g_art_layout.image_count; i++) {
        const Cdb3Block *b = blocks + g_art_layout.images[i].block;
        if (b->text_off >= eb->raw_len || b->text_len > eb->raw_len - b->text_off) continue;
        const char *caption = (const char *)eb->raw_buf + b->text_off;
        int is_ed = (b->text_len > 4 && memcmp(caption, "@ed:", 4) == 0);
        int cur_game_slot = is_ed ? -1 : game_slot++;

        int y = cy + g_art_layout.images[i].y;
        if (y + ARTICLE_IMAGE_H <= top || y >= bottom) continue;

        int old0 = g_clip_y0, old1 = g_clip_y1;
        g_clip_y0 = top; g_clip_y1 = bottom;
        fill_rect(g_fb, 26, y, 584, 1, P->separator);

        if (is_ed) {
            /* Editorial 16:9 archival photograph (/frogui/curator/r565_editorial/<name>.r565) */
            char ed_name[48] = {0};
            const char *bar = strchr(caption + 4, '|');
            size_t nlen = bar ? (size_t)(bar - (caption + 4)) : strlen(caption + 4);
            if (nlen >= sizeof(ed_name)) nlen = sizeof(ed_name) - 1;
            memcpy(ed_name, caption + 4, nlen);
            ed_name[nlen] = '\0';
            const char *ed_cap = bar ? (bar + 1) : "";

            char ed_path[256];
            snprintf(ed_path, sizeof(ed_path), "/mnt/sdcard/frogui/curator/r565_editorial/%s.r565", ed_name);
            const ResImgSlot *slot = NULL;
            if (res_art_query(ed_path, RES_VAR_CARD, 1, &slot) == RES_ST_READY && slot) {
                res_blit_contained(g_fb, P, slot, 26, y + 6, 224, 126, 0);
                stroke_rounded(g_fb, 26, y + 6, 224, 126, 4, 1, P->border);
            } else {
                fill_rounded(g_fb, 26, y + 6, 224, 126, 4, P->raised, 255);
            }
            int is_cul = (strncmp(ed_name, "cul_", 4) == 0);
            draw_role_text(g_fb, 264, y + 10, 344,
                           is_cul ? (pt ? "ACERVO EDITORIAL · CULTURAS & HISTÓRIA" : "EDITORIAL ARCHIVE · CULTURES & HISTORY")
                                  : (pt ? "ACERVO EDITORIAL · ERA DAS LOCADORAS"   : "EDITORIAL ARCHIVE · RENTAL ERA"),
                           P->accent, TYPE_BADGE);
            draw_role_wrapped_clean(g_fb, 264, y + 34, 344, 4, ed_cap,
                                    P->text, TYPE_BODY, top, bottom);
            g_clip_y0 = old0; g_clip_y1 = old1;
            continue;
        }

        int gi = article_game(ex, cur_game_slot);
        if (gi < 0) { g_clip_y0 = old0; g_clip_y1 = old1; continue; }
        char path[160], label[96];
        gm_gameplay_path(gi, 0, path, sizeof(path));
        const ResImgSlot *slot = NULL;
        if (path[0] && res_art_query(path, RES_VAR_CARD, 1, &slot) == RES_ST_READY && slot)
            res_blit_contained(g_fb, P, slot, 26, y + 7, 160, 120, 0);
        else draw_game_cover(g_fb, P, gi, RES_VAR_CARD, 26, y + 7, 160, 120, 1);
        snprintf(label, sizeof(label), "%s %02d / %02d   ·   %s",
                 pt ? "CAPÍTULO" : "CHAPTER", cur_game_slot + 1,
                 total_game_chapters > 0 ? total_game_chapters : 1, gm_plat_name(gi));
        draw_role_text(g_fb, 202, y + 9, 406, label, P->accent, TYPE_BADGE);
        int h = draw_role_wrapped_clean(g_fb, 202, y + 32, 406, 2, gm_title(gi),
                                        P->text, TYPE_ACTION, top, bottom);
        if (strcmp(caption, gm_title(gi)) != 0)
            draw_role_wrapped_clean(g_fb, 202, y + 36 + h, 406, 2, caption,
                                    P->text2, TYPE_META, top, bottom);
        g_clip_y0 = old0; g_clip_y1 = old1;
        int y0 = y < top ? top : y;
        int y1 = y + ARTICLE_IMAGE_H > bottom ? bottom : y + ARTICLE_IMAGE_H;
        hit_add(26, y0, 584, y1 - y0, HIT_ARTICLE_GAME, gi, 0);
    }
}

static void render_article(const CuratorPalette *P) {
    if (!g_cdb3.loaded || g_st.param < 0 || (uint32_t)g_st.param >= g_cdb3.exhibit_count) return;
    const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[g_st.param];
    const Cdb3ExhibitBody *eb = cdb3_peek_exhibit_body(g_st.param);   /* loaded in input handling */

    int feature = eb && (ex->flags & CDB3_EXH_FEATURE);
    int clip_y0 = 39, clip_y1 = C_H - (feature ? 64 : 34), view_h = clip_y1 - clip_y0, content_w = C_W - 56;
    int cy = clip_y0 + 10 - g_article_scroll_px;
    int start_y = cy;

    /* v7 Curator Magazine Photographic Masthead Stage (real gameplay art behind display headline!) */
    const char *et = (g_prefs.language == LANG_PT) ? c3_str(ex->title_pt_str) : c3_str(ex->title_en_str);
    const char *eh = (g_prefs.language == LANG_PT) ? c3_str(ex->hook_pt_str)  : c3_str(ex->hook_en_str);
    int lead_gi = (ex->game_count > 0 && g_cdb3.exhibit_games[ex->game_start] < g_cdb3.game_count)
                ? (int)g_cdb3.exhibit_games[ex->game_start] : -1;
    int head_est = 30 + draw_role_wrapped(g_fb, 26, -9999, content_w, 3, et, P->text, TYPE_HERO_TITLE, -1, 0) + 10
                 + (eh[0] ? draw_role_wrapped(g_fb, 26, -9999, content_w, 0, eh, P->text2, TYPE_BODY, -1, 0) + 22 : 12);
    if (cy + head_est > clip_y0 && cy - 10 < clip_y1) {
        int my0 = (cy - 10) < clip_y0 ? clip_y0 : (cy - 10);
        int my1 = (cy + head_est) > clip_y1 ? clip_y1 : (cy + head_est);
        if (my1 > my0) {
            int has_bg = (lead_gi >= 0) ? draw_game_stage_backdrop(g_fb, P, lead_gi, 0, my0, C_W - 14, my1 - my0, 2) : 0;
            if (!has_bg) draw_atmos_stage(g_fb, P, 0, my0, C_W - 14, my1 - my0, P->accent);
        }
    }

    char tag[96];
    snprintf(tag, sizeof(tag), g_prefs.language == LANG_PT ? "CURATOR  ·  EDIÇÃO %02d  ·  %s  ·  %s" : "CURATOR  ·  ISSUE %02d  ·  %s  ·  %s",
             g_st.param + 1,
             g_prefs.language == LANG_PT ? c3_str(ex->cat_pt_str) : c3_str(ex->cat_en_str),
             c3_str(ex->era_str));
    if (cy + 20 > clip_y0 && cy < clip_y1) {
        fill_rounded(g_fb, 17, cy + 2, 3, 14, 1, P->focus, 255);
        draw_role_text(g_fb, 26, cy, content_w, tag, P->focus, TYPE_BADGE);
    }
    cy += 22;

    cy += draw_role_wrapped(g_fb, 26, cy, content_w, 3, et, P->text, TYPE_HERO_TITLE, clip_y0, clip_y1);
    cy += 8;

    /* Untruncated editorial introduction (max_lines = 0 — never cuts mid-sentence!) */
    if (eh[0]) { cy += draw_role_wrapped(g_fb, 26, cy, content_w, 0, eh, P->text2, TYPE_BODY, clip_y0, clip_y1); cy += 14; }
    if (cy - 6 >= clip_y0 && cy - 6 < clip_y1)
        fill_rect(g_fb, 26, cy - 6, content_w, 2, P->focus);

    /* Sound Museum direct link on Music exhibitions */
    int sm_chip = article_sound_chip_for_exhibit(c3_str(ex->id_str));
    if (sm_chip > 0) {
        if (cy + 30 > clip_y0 && cy < clip_y1) {
            char sm_b[64];
            snprintf(sm_b, sizeof(sm_b), "START · %s", T(STR_SOUND_MUSEUM));
            int sw = typo_measure(TYPE_BADGE, sm_b) + 18;
            fill_rounded(g_fb, 26, cy, sw, 24, 6, P->raised, 255);
            stroke_rounded(g_fb, 26, cy, sw, 24, 6, 1, P->accent);
            draw_role_text(g_fb, 35, cy + 4, sw - 14, sm_b, P->accent, TYPE_BADGE);
            hit_add(26, cy, sw, 24, HIT_MUSEUM_SOUND, sm_chip, 0);
        }
        cy += 32;
    }

    /* Visual cover strip (cleanly framed, zero boxed clutter) */
    if (!feature && ex->game_count > 0) {
        int show_n = ex->game_count > 4 ? 4 : (int)ex->game_count;
        int strip_h = 84, gap = 10, sw = (content_w - gap * (show_n - 1)) / show_n;
        if (cy + strip_h > clip_y0 && cy < clip_y1) {
            for (int k = 0; k < show_n; k++) {
                int gi = (int)g_cdb3.exhibit_games[ex->game_start + k];
                if (gi >= 0 && gi < gm_count()) {
                    int sx = 26 + k * (sw + gap);
                    draw_game_cover(g_fb, P, gi, RES_VAR_CARD, sx, cy, sw, strip_h, 0);
                    hit_add(sx, cy, sw, strip_h, HIT_ARTICLE_GAME, gi, 0);
                }
            }
        }
        cy += strip_h + 16;
    }

    /* Virtualized cached typed-block exhibition narrative (ZERO per-frame re-measure!) */
    if (eb) {
        int use_pt = (g_prefs.language == LANG_PT);
        const Cdb3Block *blks = (use_pt && eb->blocks_pt_cnt > 0) ? eb->blocks_pt : eb->blocks_en;
        uint16_t bcnt = (use_pt && eb->blocks_pt_cnt > 0) ? eb->blocks_pt_cnt : eb->blocks_en_cnt;
        uint64_t okey = ((uint64_t)(uint32_t)g_st.param << 24) ^ ((uint64_t)(use_pt ? 1 : 0) << 20)
                      ^ ((uint64_t)(g_prefs.text_large ? 1 : 0) << 19) ^ ((uint64_t)content_w << 4)
                      ^ (uint64_t)g_cdb3.generation ^ 0x2000000000000000ULL;
        layout_ensure_blocks(okey, eb->raw_buf, eb->raw_len, blks, bcnt, content_w);
        g_article_body_y = cy + g_article_scroll_px - clip_y0;
        if (feature) article_draw_photos(P, ex, eb, blks, cy, clip_y0, clip_y1);
        int local_scroll = clip_y0 - cy;
        layout_draw_visible(g_fb, P, eb->raw_buf, eb->raw_len, 26, clip_y0, clip_y1, local_scroll);
        cy += g_art_layout.total_height + 10;
    }

    /* Referenced Games Visual Cover Cards (Zone 2) */
    if (!feature && ex->game_count > 0) {
        cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_REFERENCED_GAMES), P->accent, 64, clip_y0, clip_y1);
        cy += 6;
        int cols = 2, gap = 10, cw = (content_w - gap) / cols, ch = 64;
        if (g_article_game_sel >= (int)ex->game_count) g_article_game_sel = (int)ex->game_count - 1;
        if (g_article_game_sel < 0) g_article_game_sel = 0;
        for (uint16_t k = 0; k < ex->game_count; k++) {
            int gi = (int)g_cdb3.exhibit_games[ex->game_start + k];
            if (gi < 0 || gi >= gm_count()) continue;
            int r = k / 2, c = k % 2;
            int gx = 20 + c * (cw + gap), gy = cy + r * (ch + 8);
            int gfoc = (g_st.focus_zone == 2 && g_article_game_sel == (int)k);
            if (gy + ch > clip_y0 && gy < clip_y1) {
                draw_card(g_fb, P, gx, gy, cw, ch, 8, gfoc);
                if (gfoc) draw_focus_ring(g_fb, P, gx, gy, cw, ch, 8, 0);
                draw_game_art(g_fb, P, gi, RES_VAR_THUMB, gx + 8, gy + 8, 46, ch - 16, 1);
                draw_role_text(g_fb, gx + 60, gy + 8, cw - 68, gm_title(gi), P->text, TYPE_ACTION);
                draw_role_text(g_fb, gx + 60, gy + 28, cw - 68, gm_plat_name(gi), P->text2, TYPE_BADGE);
                draw_role_text(g_fb, gx + 60, gy + 44, cw - 68,
                               gm_avail(gi) ? T(STR_AVAILABLE_ON_DEVICE) : T(STR_NOT_IN_LIBRARY),
                               gm_avail(gi) ? P->positive : P->warning, TYPE_BADGE);
                hit_add(gx, gy, cw, ch, HIT_ARTICLE_GAME, gi, 0);
            }
        }
        cy += (((int)ex->game_count + 1) / 2) * (ch + 8) + 8;
    }

    int total_h = cy - start_y + 16;
    g_article_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
    if (g_article_restore_pending) {
        int layout_changed = (g_article_last_large >= 0 &&
            (g_article_last_large != g_prefs.text_large || g_article_last_font != g_prefs.font_style));
        g_article_scroll_px = user_reading_restore_scroll(c3_str(ex->id_str), g_article_max_px, layout_changed ? 1 : 0);
        g_article_restore_pending = 0;
        g_article_last_large = g_prefs.text_large;
        g_article_last_font  = g_prefs.font_style;
    }
    if (g_article_scroll_px > g_article_max_px) g_article_scroll_px = g_article_max_px;

    render_top_bar(P);
    draw_scrollbar(g_fb, P, C_W - 14, clip_y0, view_h, g_article_scroll_px, total_h, view_h);

    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        if (feature) {
            int pt = g_prefs.language == LANG_PT;
            int gi = article_game(ex, article_chapter());
            fill_rect(g_fb, 0, fy - 32, C_W, 32, P->surface);
            fill_rect(g_fb, 0, fy - 32, C_W, 1, P->separator);
            if (gi >= 0) {
                if (gm_avail(gi))
                    fx = draw_action_hint(g_fb, P, fx, fy - 24, glyph_confirm(), T(STR_PLAY));
                draw_role_text(g_fb, fx + 4, fy - 25, C_W - fx - 150, gm_title(gi), P->text, TYPE_ACTION);
                draw_action_hint(g_fb, P, C_W - 132, fy - 24, "Y", pt ? "Ficha" : "Details");
            }
            fx = draw_action_hint(g_fb, P, 14, fy + 7, "L/R", pt ? "Página" : "Page");
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "L2/R2", pt ? "Capítulo" : "Chapter");
        } else {
            if (g_st.focus_zone == 2) fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_GAME_DETAILS));
            else                      fx = draw_action_hint(g_fb, P, fx, fy + 7, "D-Pad", g_prefs.language == LANG_PT ? "Rolar" : "Scroll");
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", g_prefs.language == LANG_PT ? "Página" : "Page");
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", g_prefs.language == LANG_PT ? "Jogos" : "Games");
        }
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
        /* Reading progress percentage pill (or Read badge) on right side of footer */
        const UserReadingEntry *ur_cur = user_reading_get(c3_str(ex->id_str));
        int pct = (g_article_max_px > 0) ? ((g_article_scroll_px * 100) / g_article_max_px) : 100;
        if (pct > 100) pct = 100;
        char pbuf[28];
        if (ur_cur && ur_cur->completed)
            snprintf(pbuf, sizeof(pbuf), "%s · %d%%", T(STR_BADGE_READ), pct);
        else
            snprintf(pbuf, sizeof(pbuf), "%d%%", pct);
        int pw = typo_measure(TYPE_BADGE, pbuf) + 14;
        fill_rounded(g_fb, C_W - 14 - pw, fy + 6, pw, 20, 6, (ur_cur && ur_cur->completed) ? P->positive_bg : P->raised, 255);
        draw_role_text(g_fb, C_W - 14 - pw + 7, fy + 8, pw - 10, pbuf, (ur_cur && ur_cur->completed) ? P->positive : P->accent, TYPE_BADGE);
    }
}

/* ---- SCREEN 10: ATMOSPHERIC "DISCOVER <SERIES>" SHOWCASE (60 FPS Pixel-Art Scenes!) ---- */
/* The first selection stays pinned in sub_tab; the cursor controls the right
 * game. Both are restored through the normal nav stack after a dossier. */
static void series_compare(const CuratorPalette *P, const SeriesBucket *sb) {
    int pt = g_prefs.language == LANG_PT;
    fill_rect(g_fb, 0, 32, C_W, C_H - 32, P->canvas);
    int anchor = g_st.sub_tab - 1;
    int gi[2] = {sb->games[anchor], sb->games[g_st.sel]};
    draw_role_text(g_fb, 16, 43, 600, pt ? "Lado a lado" : "Side by side", P->text, TYPE_HERO_TITLE);
    for (int k = 0; k < 2; k++) {
        int x = 16 + k * 310, game = gi[k];
        fill_rect(g_fb, x, 84, 298, 294, k ? P->raised : P->surface);
        char path[160];
        gm_gameplay_path(game, 0, path, sizeof(path));
        if (!path[0] || draw_path_art(g_fb, P, path, RES_VAR_CARD, x, 84, 298, 153, 0) >= RES_ST_MISSING)
            draw_game_cover(g_fb, P, game, RES_VAR_CARD, x, 84, 298, 153, 0);
        char meta[100];
        if (gm_year(game)) snprintf(meta, sizeof(meta), "%d · %s", gm_year(game), gm_plat_name(game));
        else snprintf(meta, sizeof(meta), "%s", gm_plat_name(game));
        draw_role_text(g_fb, x + 12, 246, 274, meta, P->accent, TYPE_META);
        draw_role_wrapped_clean(g_fb, x + 12, 269, 274, 2, gm_title(game), P->text, TYPE_SECTION, 269, 327);
        draw_role_text(g_fb, x + 12, 327, 274, gm_dev(game), P->text2, TYPE_META);
        draw_role_text(g_fb, x + 12, 350, 274, gm_genre(game), P->text2, TYPE_META);
        if (k) draw_focus_frame(g_fb, P, x, 84, 298, 294, 2, 0);
    }
    const V6GameDisc *a = v6_disc_for_game(gi[0]), *b = v6_disc_for_game(gi[1]);
    char common[144] = {0};
    if (a && b) v6_format_qual_list((a->comm_qual_mask | a->edit_qual_mask) &
                                     (b->comm_qual_mask | b->edit_qual_mask), pt, 2, common, sizeof(common));
    draw_role_text(g_fb, 18, 394, 600, common[0] ? (pt ? "Em comum" : "In common") :
                   (pt ? "Franquia" : "Series"), P->accent, TYPE_BADGE);
    draw_role_text(g_fb, 18, 413, 600, common[0] ? common : sb->name, P->text, TYPE_ACTION);
    int x = draw_action_hint(g_fb, P, 16, 454, "◀ ▶", pt ? "Trocar" : "Change");
    if (gm_avail(gi[1])) x = draw_action_hint(g_fb, P, x, 454, glyph_confirm(), T(STR_PLAY));
    x = draw_action_hint(g_fb, P, x, 454, "Y", T(STR_GAME_DETAILS));
    draw_action_hint(g_fb, P, x, 454, glyph_back(), T(STR_BACK));
}

static void render_series_detail(const CuratorPalette *base_P) {
    if (g_st.param < 0 || g_st.param >= g_series_count) return;
    const SeriesBucket *sb = &g_series_list[g_st.param];
    CuratorPalette SP = series_build_palette(sb->theme, base_P);
    const CuratorPalette *P = &SP;

    fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    char bhdr[80];
    snprintf(bhdr, sizeof(bhdr), "< %s", T(STR_DISCOVER_SERIES));
    draw_role_text(g_fb, 16, 7, 260, bhdr, P->text2, TYPE_META);
    hit_add(0, 0, 260, 32, HIT_DET_BACK, 0, 0);

    if (g_st.sub_tab > 0 && g_st.sub_tab <= sb->count && g_st.sel < sb->count) {
        series_compare(base_P, sb);
        return;
    }
    if (sb->theme) {
        const char *mood = (g_prefs.language == LANG_PT) ? sb->theme->mood_pt : sb->theme->mood_en;
        int mw = typo_measure(TYPE_BADGE, mood);
        draw_role_text(g_fb, C_W - 16 - mw, 8, mw + 4, mood, P->accent, TYPE_BADGE);
    }

    /* Wall-clock frame counter (not a render counter): the backdrop is redrawn at 30 Hz, motion speed stays the same. */
    unsigned s_series_frame = g_usb_poll_tick;
    int ban_h = 120;
    fill_rect(g_fb, 0, 32, C_W, ban_h, P->surface);
    series_draw_backdrop(g_fb, P, sb->theme, 32, ban_h, s_series_frame);
    fill_rect(g_fb, 0, 32, 6, ban_h, P->accent);
    fill_rect(g_fb, 0, 32 + ban_h, C_W, 1, P->separator);

    const char *sname = sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en) : sb->name;
    const char *stag  = sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->tagline_pt : sb->theme->tagline_en) : "";
    int left_text_w = 322;
    draw_role_text(g_fb, 20, 42, left_text_w, sname, P->text, TYPE_HERO_TITLE);

    char meta[96];
    if (sb->year_max > 0 && sb->year_min < 9999)
        snprintf(meta, sizeof(meta), "%d – %d  ·  %d %s", sb->year_min, sb->year_max, sb->total_matching,
                 g_prefs.language == LANG_PT ? "jogos na coleção" : "games in collection");
    else
        i18n_fmt_games_count(sb->total_matching, meta, sizeof(meta));
    draw_role_text(g_fb, 20, 76, left_text_w, meta, P->accent, TYPE_META);
    if (stag[0]) draw_role_wrapped(g_fb, 20, 98, left_text_w, 2, stag, P->text2, TYPE_META, 96, 148);

    int gy0 = 158, gh = C_H - 36 - gy0;
    int cols = g_prefs.text_large ? 2 : 3;
    int gap = 8;
    int cw = (C_W - 38 - gap * (cols - 1)) / cols;
    int ch = 134;
    int vis_rows = fit_rows(gh, ch, gap);
    if (vis_rows < 1) vis_rows = 1;
    if (g_st.sel >= sb->count) g_st.sel = sb->count > 0 ? sb->count - 1 : 0;
    int cur_row = g_st.sel / cols;
    if (cur_row < g_st.scroll) g_st.scroll = cur_row;
    if (cur_row >= g_st.scroll + vis_rows) g_st.scroll = cur_row - vis_rows + 1;

    for (int r = 0; r < vis_rows; r++) {
        for (int c = 0; c < cols; c++) {
            int idx = (g_st.scroll + r) * cols + c;
            if (idx >= sb->count) break;
            int gi = sb->games[idx];
            int cx = 16 + c * (cw + gap);
            int cy = gy0 + r * (ch + gap);
            int foc = (g_st.sel == idx);
            fill_rounded(g_fb, cx, cy, cw, ch, 10, foc ? P->raised : P->surface, 255);
            stroke_rounded(g_fb, cx, cy, cw, ch, 10, 1, foc ? P->focus : P->border);
            if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);
            draw_game_art(g_fb, P, gi, RES_VAR_CARD, cx + 8, cy + 8, cw - 16, ch - 52, 0);
            char eye[48], st[80];
            format_card_title(gm_title(gi), sb->name, eye, sizeof(eye), st, sizeof(st));
            draw_role_text(g_fb, cx + 10, cy + ch - 40, cw - 20, st, P->text, TYPE_ACTION);
            char sub[64];
            int yr = gm_year(gi);
            if (yr > 0) snprintf(sub, sizeof(sub), "%d · %s", yr, gm_plat_name(gi));
            else        snprintf(sub, sizeof(sub), "%s", gm_plat_name(gi));
            draw_role_text(g_fb, cx + 10, cy + ch - 20, cw - 20, sub, P->text2, TYPE_BADGE);
            hit_add(cx, cy, cw, ch, HIT_SERIES_GAME, gi, idx);
        }
    }
    int tot_rows = (sb->count + cols - 1) / cols;
    draw_scrollbar(g_fb, P, C_W - 14, gy0, gh, g_st.scroll, tot_rows, vis_rows);

    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int pill_x = C_W - 4;
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
        if (sb->count > 1) fx = draw_action_hint(g_fb, P, fx, fy + 7, "START", g_prefs.language == LANG_PT ? "Comparar" : "Compare");
        if (fx + 98 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", g_prefs.language == LANG_PT ? "Evolução" : "Timeline");
        if (fx + 62 < pill_x) draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

/* ---- OVERLAY: SMART TIMELINE "JUMP TO YEAR" PICKER (ONLY ACTIVE YEARS WITH COUNTS!) ---- */
static void render_year_picker(const CuratorPalette *P) {
    if (!g_year_picker_open || !g_cdb3.loaded) return;
    tl_ensure_ready();
    int ac = g_tl_active_cnt;
    if (ac <= 0) { g_year_picker_open = 0; return; }
    modal_scrim(g_fb, P, P->is_hc ? 235 : 175);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int cols = 6;
    int max_vis = 36;
    if (g_year_picker_sel >= ac) g_year_picker_sel = ac - 1;
    if (g_year_picker_sel < 0) g_year_picker_sel = 0;
    int page_start = (g_year_picker_sel / max_vis) * max_vis;
    int show = (ac - page_start > max_vis) ? max_vis : (ac - page_start);
    int rows = (show + cols - 1) / cols;
    if (rows < 1) rows = 1;
    int mw2 = 534;
    int mh2 = 66 + rows * 46;
    if (mh2 < 140) mh2 = 140;
    if (mh2 > 360) mh2 = 360;
    int mx2 = (C_W - mw2) / 2, my2 = (C_H - mh2) / 2;
    draw_card(g_fb, P, mx2, my2, mw2, mh2, 12, 0);
    hit_add(mx2, my2, mw2, mh2, HIT_NONE, 0, 0);

    char hdr[96];
    if (g_tl_series_filter > 0)
        snprintf(hdr, sizeof(hdr), "%s · %s", T(STR_JUMP_TO_YEAR), tl_series_display_name(g_tl_series_filter - 1));
    else if (g_tl_plat_filter > 0)
        snprintf(hdr, sizeof(hdr), "%s · %s", T(STR_JUMP_TO_YEAR), db_platform_name(g_platforms[g_tl_plat_filter - 1].id));
    else
        snprintf(hdr, sizeof(hdr), "%s (%d)", T(STR_JUMP_TO_YEAR), ac);
    draw_role_text(g_fb, mx2 + 18, my2 + 12, mw2 - 36, hdr, P->text, TYPE_SECTION);

    for (int k = 0; k < show; k++) {
        int ai = page_start + k;
        int yi = g_tl_active_years[ai];
        int cnt = tl_year_filtered_count(yi);
        int r = k / cols, c = k % cols;
        int bx = mx2 + 18 + c * 84;
        int by = my2 + 48 + r * 46;
        int foc = (g_year_picker_sel == ai);
        fill_rounded(g_fb, bx, by, 78, 40, 7, foc ? P->accent : P->raised, 255);
        if (foc) draw_focus_ring(g_fb, P, bx, by, 78, 40, 7, 1);
        char ybuf[16], cbuf[16];
        if (g_cdb3.years[yi].year > 0) snprintf(ybuf, sizeof(ybuf), "%u", (unsigned)g_cdb3.years[yi].year);
        else                           snprintf(ybuf, sizeof(ybuf), "%s", g_prefs.language == LANG_PT ? "S/ ano" : "N/A");
        snprintf(cbuf, sizeof(cbuf), "%d %s", cnt, cnt == 1 ? (g_prefs.language == LANG_PT ? "jogo" : "game") : (g_prefs.language == LANG_PT ? "jogos" : "games"));
        int tw = typo_measure(TYPE_ACTION, ybuf);
        draw_role_text(g_fb, bx + (78 - tw) / 2, by + 3, 72, ybuf, foc ? P->on_accent : P->text, TYPE_ACTION);
        int cw2 = typo_measure(TYPE_BADGE, cbuf);
        draw_role_text(g_fb, bx + (78 - cw2) / 2, by + 22, 72, cbuf, foc ? P->on_accent : P->text2, TYPE_BADGE);
        hit_add(bx, by, 78, 40, HIT_YEAR_CELL, ai, 0);
    }
}

/* ---- OVERLAY: TIMELINE FRANCHISE EVOLUTION PICKER ("Evolução ao longo dos anos") ---- */
static void render_tl_series_picker(const CuratorPalette *P) {
    if (!g_tl_series_picker_open || !g_cdb3.loaded) return;
    modal_scrim(g_fb, P, P->is_hc ? 235 : 185);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    int total = g_series_count + 1; /* 0 = All franchises, 1..g_series_count = franchise evolution */
    int cols = 2, vis_rows = 5;
    if (g_tl_series_picker_sel >= total) g_tl_series_picker_sel = total - 1;
    if (g_tl_series_picker_sel < 0) g_tl_series_picker_sel = 0;
    int cur_row = g_tl_series_picker_sel / cols;
    if (cur_row < g_tl_series_picker_scroll) g_tl_series_picker_scroll = cur_row;
    if (cur_row >= g_tl_series_picker_scroll + vis_rows) g_tl_series_picker_scroll = cur_row - vis_rows + 1;
    if (g_tl_series_picker_scroll < 0) g_tl_series_picker_scroll = 0;

    int mw = 564, mh = 366;
    int mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 12, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    draw_role_text(g_fb, mx + 18, my + 12, mw - 36,
                   g_prefs.language == LANG_PT ? "Evolução de franquias ao longo dos anos" : "Franchise evolution across the years",
                   P->text, TYPE_SECTION);
    draw_role_text(g_fb, mx + 18, my + 36, mw - 36,
                   g_prefs.language == LANG_PT ? "Escolha uma série para ver cada lançamento ano a ano (L1/R1 troca página)"
                                               : "Pick a series to inspect every release year by year (L1/R1 page)",
                   P->text2, TYPE_BADGE);

    int gy = my + 58;
    int row_h = 50, gap = 7;
    int cw = (mw - 48 - gap) / cols;
    for (int r = 0; r < vis_rows; r++) {
        for (int c = 0; c < cols; c++) {
            int idx = (g_tl_series_picker_scroll + r) * cols + c;
            if (idx >= total) break;
            int bx = mx + 18 + c * (cw + gap);
            int by = gy + r * (row_h + gap);
            int foc = (g_tl_series_picker_sel == idx);
            int active = (g_tl_series_filter == idx);
            uint16_t acc = P->accent;
            const char *name = (g_prefs.language == LANG_PT) ? "Todas as franquias (Visão geral)" : "All franchises (Overview)";
            char sub[64];
            if (idx == 0) {
                snprintf(sub, sizeof(sub), "%d %s", gm_count(), g_prefs.language == LANG_PT ? "jogos · linha do tempo completa" : "games · complete timeline");
            } else {
                const SeriesBucket *sb = &g_series_list[idx - 1];
                if (sb->theme && !P->is_hc) acc = sb->theme->accent;
                name = tl_series_display_name(idx - 1);
                if (sb->year_max > 0 && sb->year_min < 9999)
                    snprintf(sub, sizeof(sub), "%d–%d · %d %s", sb->year_min, sb->year_max, sb->total_matching,
                             g_prefs.language == LANG_PT ? "jogos" : "games");
                else
                    snprintf(sub, sizeof(sub), "%d %s", sb->total_matching,
                             g_prefs.language == LANG_PT ? "jogos" : "games");
            }
            fill_rounded(g_fb, bx, by, cw, row_h, 8, active ? P->accent : (foc ? P->raised : P->surface), 255);
            stroke_rounded(g_fb, bx, by, cw, row_h, 8, 1, active ? P->accent : P->separator);
            fill_rounded(g_fb, bx, by, 5, row_h, 3, active ? P->on_accent : acc, 255);
            if (foc) draw_focus_ring(g_fb, P, bx, by, cw, row_h, 8, active);
            draw_role_text(g_fb, bx + 12, by + 6, cw - 18, name, active ? P->on_accent : P->text, TYPE_ACTION);
            draw_role_text(g_fb, bx + 12, by + 28, cw - 18, sub, active ? P->on_accent : P->text2, TYPE_BADGE);
            hit_add(bx, by, cw, row_h, HIT_TL_SERIES_CELL, idx, 0);
        }
    }
    int tot_rows = (total + cols - 1) / cols;
    draw_scrollbar(g_fb, P, mx + mw - 12, gy, vis_rows * (row_h + gap) - gap, g_tl_series_picker_scroll, tot_rows, vis_rows);

    int fy = my + mh - 24;
    draw_role_text(g_fb, mx + 18, fy, mw - 36,
                   g_prefs.language == LANG_PT ? "A Confirmar  ·  L1/R1 Página  ·  B Fechar" : "A Confirm  ·  L1/R1 Page  ·  B Close",
                   P->text2, TYPE_BADGE);
}

#endif /* CURATOR_V5_MUSEUM_H */
