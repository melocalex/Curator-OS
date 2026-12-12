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

/* Percursos mode: 0 = 80+ Discover Series, 1 = Indexed Genre/Studio/Co-op Slices */
static int  g_percursos_mode         = 0;
static int  g_cat_bucket             = 0;
static int  g_percursos_quick_filter = 0; /* 0=All, 1=Classics, 2=PT-BR */

/* Exhibition vertical scroll & cited-game focus */
static int  g_article_scroll_px = 0;
static int  g_article_max_px    = 0;
static int  g_article_game_sel  = 0;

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
        if (tl_year_filtered_count(yi) > 0) g_tl_active_years[g_tl_active_cnt++] = yi;
    }
    g_tl_dirty = 0;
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
        if (act) {
            fill_rounded(g_fb, tx, ty, tw, 27, 7, P->raised, 255);
            fill_rounded(g_fb, tx + 6, 73, tw - 12, 3, 1, P->accent, 255);
        }
        if (foc) draw_focus_frame(g_fb, P, tx, ty, tw, 27, 7, 0);
        draw_role_text(g_fb, tx + 9, ty + 4, tw - 12, mtab_buf[i], act ? P->text : P->text2, TYPE_ACTION);
        hit_add(tx, 39, tw, 37, HIT_MUSEUM_SUBTAB, i, 0);
        tx += tw + 8;
    }

    int body_y = 84;
    int body_h = C_H - 36 - body_y;

    if (g_st.sub_tab == 0) {
        /* MODE 0: ACERVO — "Todos os meus jogos" (100% of ALL library games, virtualized!) */
        if (g_list_dirty) rebuild_acervo_list();

        /* Top bar: [Acervo · 12 / 6120] + [SELECT: Todos/Clássicos/PT-BR] + [Y · Console: Todos] */
        char hdr[96];
        if (g_list_count > 0)
            snprintf(hdr, sizeof(hdr), "%s · %d / %d",
                     g_prefs.language == LANG_PT ? "Acervo A–Z" : "Collection A–Z",
                     g_st.sel + 1, g_list_count);
        else
            snprintf(hdr, sizeof(hdr), "%s · 0",
                     g_prefs.language == LANG_PT ? "Acervo A–Z" : "Collection A–Z");
        draw_role_text(g_fb, 18, body_y + 2, 236, hdr, P->text, TYPE_ACTION);

        char flt[64];
        snprintf(flt, sizeof(flt), "Y · %s",
                 g_acervo_plat_filter == 0 ? (g_prefs.language == LANG_PT ? "Console: Todos" : "Console: All")
                                           : db_platform_name(g_platforms[g_acervo_plat_filter - 1].id));
        int fw = typo_measure(TYPE_META, flt) + 16;
        int fx_plat = C_W - 18 - fw;
        fill_rounded(g_fb, fx_plat, body_y, fw, 24, 6, g_acervo_plat_filter ? P->accent : P->surface, 255);
        stroke_rounded(g_fb, fx_plat, body_y, fw, 24, 6, 1, P->separator);
        draw_role_text(g_fb, fx_plat + 8, body_y + 3, fw - 12, flt, g_acervo_plat_filter ? P->on_accent : P->text, TYPE_META);
        hit_add(fx_plat, body_y, fw, 24, HIT_ACERVO_PLAT_BTN, 0, 0);

        const char *qnames_pt[3] = { "Todos", "Clássicos", "PT-BR" };
        const char *qnames_en[3] = { "All",   "Classics",  "PT-BR" };
        char qflt[48];
        snprintf(qflt, sizeof(qflt), "SEL · %s",
                 (g_prefs.language == LANG_PT ? qnames_pt : qnames_en)[g_acervo_quick_filter % 3]);
        int qw = typo_measure(TYPE_META, qflt) + 16;
        int fx_q = fx_plat - 6 - qw;
        fill_rounded(g_fb, fx_q, body_y, qw, 24, 6, g_acervo_quick_filter ? P->accent : P->surface, 255);
        stroke_rounded(g_fb, fx_q, body_y, qw, 24, 6, 1, P->separator);
        draw_role_text(g_fb, fx_q + 8, body_y + 3, qw - 12, qflt, g_acervo_quick_filter ? P->on_accent : P->text, TYPE_META);
        hit_add(fx_q, body_y, qw, 24, HIT_ACERVO_QUICK_BTN, 0, 0);

        int gy0 = body_y + 30;
        int gh  = C_H - 36 - gy0;
        int cols = large ? 2 : 3;
        int gap = 8;
        int cw = (C_W - 38 - gap * (cols - 1)) / cols;
        int ch = large ? 148 : 154;
        int vis_rows = gh / (ch + gap);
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
                int iy = cy + ((foc && !g_prefs.reduce_motion) ? -2 : 0);
                /* Frameless quiet archive covers; ONLY the focused box elevates into raised surface + FocusFrame! */
                if (foc) {
                    fill_rounded(g_fb, cx - 2, iy - 2, cw + 4, ch + 4, 10, P->raised, 255);
                    draw_focus_frame(g_fb, P, cx - 2, iy - 2, cw + 4, ch + 4, 10, 0);
                } else if (P->is_hc) {
                    stroke_rounded(g_fb, cx, iy, cw, ch, 8, 1, P->separator);
                }
                draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cx + 6, iy + 4, cw - 12, ch - 48, 0);
                draw_role_text(g_fb, cx + 6, iy + ch - 40, cw - 12, gm_title(gi), foc ? P->text : P->text2, foc ? TYPE_ACTION : TYPE_META);
                char m[64];
                int yr = gm_year(gi);
                if (yr > 0) snprintf(m, sizeof(m), "%d · %s", yr, gm_plat_name(gi));
                else        snprintf(m, sizeof(m), "%s", gm_plat_name(gi));
                draw_role_text(g_fb, cx + 6, iy + ch - 20, cw - 12, m, foc ? P->accent : P->disabled, TYPE_BADGE);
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

        /* Row 1: Action Toolbar — [Y · Ano]  [Console: ...]  [SEL · Evolução: ...]  [×] */
        int bar_y = body_y - 2;
        int bx = 16;

        char yr_btn[32];
        snprintf(yr_btn, sizeof(yr_btn), "Y · %s", g_prefs.language == LANG_PT ? "Ano" : "Year");
        int jy_w = typo_measure(TYPE_META, yr_btn) + 18;
        fill_rounded(g_fb, bx, bar_y, jy_w, 26, 6, P->surface, 255);
        stroke_rounded(g_fb, bx, bar_y, jy_w, 26, 6, 1, P->separator);
        draw_role_text(g_fb, bx + 9, bar_y + 4, jy_w - 14, yr_btn, P->text, TYPE_META);
        hit_add(bx, bar_y, jy_w, 26, HIT_TL_YEAR_BTN, 0, 0);
        bx += jy_w + 6;

        char flt_s[48];
        snprintf(flt_s, sizeof(flt_s), "Console: %s",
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

        int ly = scrub_y + 28;
        int lh = C_H - 34 - ly;
        int row_h = 142;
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
                draw_role_text(g_fb, 24 + ybw, ry + 5, C_W - 44 - ybw, info, rfoc ? P->text : P->text2, TYPE_META);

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
        /* MODE 2: PERCURSOS — 80+ Animated Discover Series + Indexed Genre/Studio Pathways! */
        char m0[32];
        snprintf(m0, sizeof(m0), "%s (%d)", g_prefs.language == LANG_PT ? "Séries" : "Series", g_series_count);
        const char *m1 = g_prefs.language == LANG_PT ? "Gêneros e Estúdios" : "Genres & Studios";
        int w0 = typo_measure(TYPE_META, m0) + 18, w1 = typo_measure(TYPE_META, m1) + 18;
        fill_rounded(g_fb, 16, body_y, w0, 24, 6, g_percursos_mode == 0 ? P->accent : P->surface, 255);
        draw_role_text(g_fb, 25, body_y + 3, w0 - 14, m0, g_percursos_mode == 0 ? P->on_accent : P->text, TYPE_META);
        hit_add(16, body_y, w0, 24, HIT_PERCURSOS_MODE, 0, 0);
        fill_rounded(g_fb, 24 + w0, body_y, w1, 24, 6, g_percursos_mode == 1 ? P->accent : P->surface, 255);
        draw_role_text(g_fb, 33 + w0, body_y + 3, w1 - 14, m1, g_percursos_mode == 1 ? P->on_accent : P->text, TYPE_META);
        hit_add(24 + w0, body_y, w1, 24, HIT_PERCURSOS_MODE, 1, 0);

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
            int vis_rows = ph / (row_h + gap);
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
            int vis = ph / (row_h + 4);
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
        /* MODE 3: 25 PLATFORM-QUALIFIED EDITORIAL EXHIBITIONS */
        int ecnt = (int)g_cdb3.exhibit_count;
        int row_h = large ? 96 : 86;
        int gap = 8;
        int vis = body_h / (row_h + gap);
        if (vis < 1) vis = 1;
        if (g_st.sel >= ecnt) g_st.sel = ecnt > 0 ? ecnt - 1 : 0;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        for (int i = 0; i < vis && g_st.scroll + i < ecnt; i++) {
            int ei = g_st.scroll + i;
            const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[ei];
            int ry = body_y + i * (row_h + gap);
            int foc = (g_st.focus_zone == 1 && g_st.sel == ei);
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
                draw_game_cover(g_fb, P, picked[d], RES_VAR_THUMB, 24 + d * 58, ry + 8, 54, row_h - 16, 0);
            }
            int rx = (drawn > 0) ? 146 : 28;
            int rw = (C_W - 38) - (rx - 16) - 12;
            /* Museum Passport: count how many games in this exhibition the player has actually played! */
            int played_n = 0;
            for (uint16_t k = 0; k < ex->game_count; k++) {
                uint32_t gi = g_cdb3.exhibit_games[ex->game_start + k];
                if (gi < g_cdb3.game_count && (gm_playtime((int)gi) > 0 || gm_recent_rank((int)gi) > 0)) played_n++;
            }
            char tag[112];
            snprintf(tag, sizeof(tag), "%s · %s",
                     g_prefs.language == LANG_PT ? c3_str(ex->cat_pt_str) : c3_str(ex->cat_en_str),
                     c3_str(ex->era_str));
            draw_role_text(g_fb, rx, ry + 6, rw - 118, tag, P->accent, TYPE_BADGE);
            /* Visual Museum Passport Stamp Pill (top-right of Exhibition card) */
            {
                char stmp[40];
                int complete = (ex->game_count > 0 && played_n >= (int)ex->game_count);
                if (complete)
                    snprintf(stmp, sizeof(stmp), "◆ %s %d/%u", g_prefs.language == LANG_PT ? "COMPLETO" : "STAMPED", played_n, (unsigned)ex->game_count);
                else
                    snprintf(stmp, sizeof(stmp), "%s %d/%u", g_prefs.language == LANG_PT ? "Jogados" : "Played", played_n, (unsigned)ex->game_count);
                int sw = typo_measure(TYPE_BADGE, stmp) + 12;
                int sx = (C_W - 22) - sw - 8;
                fill_rounded(g_fb, sx, ry + 5, sw, 18, 5, complete ? P->positive : (played_n > 0 ? P->accent : P->raised), 255);
                draw_role_text(g_fb, sx + 6, ry + 7, sw - 8, stmp, (complete || played_n > 0) ? P->on_accent : P->text2, TYPE_BADGE);
            }
            draw_role_text(g_fb, rx, ry + 23, rw,
                           g_prefs.language == LANG_PT ? c3_str(ex->title_pt_str) : c3_str(ex->title_en_str),
                           P->text, TYPE_ACTION);
            draw_role_wrapped_clean(g_fb, rx, ry + 45, rw, 2,
                                    g_prefs.language == LANG_PT ? c3_str(ex->hook_pt_str) : c3_str(ex->hook_en_str),
                                    P->text2, TYPE_META, ry + 42, ry + row_h - 1);
            hit_add(16, ry, C_W - 38, row_h, HIT_MUSEUM_ROW, ei, 0);
        }
        draw_scrollbar(g_fb, P, C_W - 14, body_y, body_h, g_st.scroll, ecnt, vis);
    }

    /* Footer + Random Bottom Discover Pill */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int pill_x = draw_random_discover_pill(P, fy, 0);
        int fx = 12;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), g_st.sub_tab == 3 ? (g_prefs.language == LANG_PT ? "Ler" : "Read") : T(STR_CONFIRM));
        if (g_st.sub_tab == 0) {
            if (fx + 76 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", "Console");
            if (fx + 56 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "L2", "A-Z");
            if (fx + 74 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "X", T(STR_SEARCH));
        } else if (g_st.sub_tab == 1) {
            if (fx + 70 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", g_prefs.language == LANG_PT ? "Ano" : "Year");
            if (fx + 98 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", g_prefs.language == LANG_PT ? "Evolução" : "Evolution");
            if (fx + 66 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "L2", g_prefs.language == LANG_PT ? "Pular" : "Jump");
        } else if (g_st.sub_tab == 2) {
            if (fx + 68 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", g_prefs.language == LANG_PT ? "Modo" : "Mode");
            if (g_percursos_mode == 1 && fx + 56 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "L2", "A-Z");
            if (fx + 74 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "X", T(STR_SEARCH));
        } else {
            if (fx + 74 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "X", T(STR_SEARCH));
        }
        if (fx + 72 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", g_prefs.language == LANG_PT ? "Abas" : "Tabs");
        if (fx + 62 < pill_x) draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

/* ---- SCREEN 7: LAZY VIRTUALIZED EXHIBITION VIEWER ---- */
static void render_article(const CuratorPalette *P) {
    if (!g_cdb3.loaded || g_st.param < 0 || (uint32_t)g_st.param >= g_cdb3.exhibit_count) return;
    const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[g_st.param];
    const Cdb3ExhibitBody *eb = cdb3_peek_exhibit_body(g_st.param);   /* loaded in input handling */

    int clip_y0 = 39, clip_y1 = C_H - 34, view_h = clip_y1 - clip_y0, content_w = C_W - 56;
    int cy = clip_y0 + 10 - g_article_scroll_px;
    int start_y = cy;

    /* Magazine-Style Opening Masthead Stage (scrolls naturally with the essay!) */
    const char *et = (g_prefs.language == LANG_PT) ? c3_str(ex->title_pt_str) : c3_str(ex->title_en_str);
    const char *eh = (g_prefs.language == LANG_PT) ? c3_str(ex->hook_pt_str)  : c3_str(ex->hook_en_str);
    int head_est = 30 + draw_role_wrapped(g_fb, 26, -9999, content_w, 3, et, P->text, TYPE_HERO_TITLE, -1, 0) + 10
                 + (eh[0] ? draw_role_wrapped(g_fb, 26, -9999, content_w, 0, eh, P->text2, TYPE_BODY, -1, 0) + 22 : 12);
    if (cy + head_est > clip_y0 && cy - 10 < clip_y1) {
        int my0 = (cy - 10) < clip_y0 ? clip_y0 : (cy - 10);
        int my1 = (cy + head_est) > clip_y1 ? clip_y1 : (cy + head_est);
        if (my1 > my0) draw_atmos_stage(g_fb, P, 0, my0, C_W - 14, my1 - my0, P->accent);
        if (cy + head_est >= clip_y0 && cy + head_est < clip_y1)
            fill_rect(g_fb, 26, cy + head_est - 1, content_w, 1, P->separator);
    }

    char tag[80];
    snprintf(tag, sizeof(tag), "%s  ·  %s",
             g_prefs.language == LANG_PT ? c3_str(ex->cat_pt_str) : c3_str(ex->cat_en_str),
             c3_str(ex->era_str));
    if (cy + 20 > clip_y0 && cy < clip_y1) {
        fill_rounded(g_fb, 17, cy + 2, 3, 14, 1, P->accent, 255);
        draw_role_text(g_fb, 26, cy, content_w, tag, P->accent, TYPE_META);
    }
    cy += 22;

    cy += draw_role_wrapped(g_fb, 26, cy, content_w, 3, et, P->text, TYPE_HERO_TITLE, clip_y0, clip_y1);
    cy += 8;

    /* Untruncated editorial introduction (max_lines = 0 — never cuts mid-sentence!) */
    if (eh[0]) { cy += draw_role_wrapped(g_fb, 26, cy, content_w, 0, eh, P->text2, TYPE_BODY, clip_y0, clip_y1); cy += 14; }

    /* Visual cover strip (cleanly framed, zero boxed clutter) */
    if (ex->game_count > 0) {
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
        int local_scroll = clip_y0 - cy;
        layout_draw_visible(g_fb, P, eb->raw_buf, eb->raw_len, 26, clip_y0, clip_y1, local_scroll);
        cy += g_art_layout.total_height + 10;
    }

    /* Referenced Games Visual Cover Cards (Zone 2) */
    if (ex->game_count > 0) {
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
    if (g_article_scroll_px > g_article_max_px) g_article_scroll_px = g_article_max_px;

    render_top_bar(P);
    draw_scrollbar(g_fb, P, C_W - 14, clip_y0, view_h, g_article_scroll_px, total_h, view_h);

    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        if (g_st.focus_zone == 2) fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_GAME_DETAILS));
        else                      fx = draw_action_hint(g_fb, P, fx, fy + 7, "D-Pad", g_prefs.language == LANG_PT ? "Rolar" : "Scroll");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", g_prefs.language == LANG_PT ? "Página" : "Page");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", g_prefs.language == LANG_PT ? "Jogos" : "Games");
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
        /* Reading progress percentage pill on right side of footer */
        int pct = (g_article_max_px > 0) ? ((g_article_scroll_px * 100) / g_article_max_px) : 100;
        if (pct > 100) pct = 100;
        char pbuf[24];
        snprintf(pbuf, sizeof(pbuf), "%d%%", pct);
        int pw = typo_measure(TYPE_BADGE, pbuf) + 14;
        fill_rounded(g_fb, C_W - 14 - pw, fy + 6, pw, 20, 6, P->raised, 255);
        draw_role_text(g_fb, C_W - 14 - pw + 7, fy + 8, pw - 10, pbuf, P->accent, TYPE_BADGE);
    }
}

/* ---- SCREEN 10: ATMOSPHERIC "DISCOVER <SERIES>" SHOWCASE (60 FPS Pixel-Art Scenes!) ---- */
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

    if (sb->theme) {
        const char *mood = (g_prefs.language == LANG_PT) ? sb->theme->mood_pt : sb->theme->mood_en;
        int mw = typo_measure(TYPE_BADGE, mood);
        draw_role_text(g_fb, C_W - 16 - mw, 8, mw + 4, mood, P->accent, TYPE_BADGE);
    }

    static unsigned s_series_frame = 0;
    s_series_frame++;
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
    int vis_rows = gh / (ch + gap);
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
        int pill_x = draw_random_discover_pill(P, fy, 1);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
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
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 235 : 175);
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
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 235 : 185);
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
