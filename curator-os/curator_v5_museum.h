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
static int  g_tl_plat_filter = 0; /* 0=All, 1..MAX_PLATFORMS */
static int  g_year_picker_open = 0;
static int  g_year_picker_sel  = 0;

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

/* Count games in year bucket yi respecting optional console filter (O(count) fast scan) */
static int tl_year_filtered_count(int yi) {
    if (!g_cdb3.loaded || yi < 0 || (uint32_t)yi >= g_cdb3.year_count) return 0;
    const Cdb3YearBucket *yb = &g_cdb3.years[yi];
    if (g_tl_plat_filter == 0) return (int)yb->count;
    int target_p = g_tl_plat_filter - 1;
    int c = 0;
    for (uint32_t k = 0; k < yb->count; k++) {
        uint32_t gi = g_cdb3.year_games[yb->first_idx + k];
        if (gi < g_cdb3.game_count && g_cdb3.games[gi].plat_idx == target_p) c++;
    }
    return c;
}

static int tl_year_nth_game(int yi, int nth) {
    if (!g_cdb3.loaded || yi < 0 || (uint32_t)yi >= g_cdb3.year_count || nth < 0) return -1;
    const Cdb3YearBucket *yb = &g_cdb3.years[yi];
    if (g_tl_plat_filter == 0) {
        if ((uint32_t)nth >= yb->count) return -1;
        return (int)g_cdb3.year_games[yb->first_idx + (uint32_t)nth];
    }
    int target_p = g_tl_plat_filter - 1;
    int seen = 0;
    for (uint32_t k = 0; k < yb->count; k++) {
        uint32_t gi = g_cdb3.year_games[yb->first_idx + k];
        if (gi < g_cdb3.game_count && g_cdb3.games[gi].plat_idx == target_p) {
            if (seen == nth) return (int)gi;
            seen++;
        }
    }
    return -1;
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

    /* 4 Complementary Museum Modes (Requirement #2): Acervo | Linha do tempo | Percursos | Exposições */
    const char *mtabs[4] = {
        g_prefs.language == LANG_PT ? "Acervo"         : "Collection",
        T(STR_TIMELINE_TAB),
        g_prefs.language == LANG_PT ? "Percursos"      : "Pathways",
        T(STR_EXHIBITIONS_TAB)
    };
    int ty = 50, tx = 16;
    for (int i = 0; i < 4; i++) {
        int tw = typo_measure(TYPE_ACTION, mtabs[i]) + 18;
        int act = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        fill_rounded(g_fb, tx, ty, tw, 28, 8, act ? P->accent : P->surface, 255);
        if (!act) stroke_rounded(g_fb, tx, ty, tw, 28, 8, 1, P->separator);
        if (foc) draw_focus_ring(g_fb, P, tx, ty, tw, 28, 8, act);
        draw_role_text(g_fb, tx + 9, ty + 5, tw - 12, mtabs[i], act ? P->on_accent : P->text, TYPE_ACTION);
        hit_add(tx, ty, tw, 28, HIT_MUSEUM_SUBTAB, i, 0);
        tx += tw + 8;
    }

    int body_y = ty + 36;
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
                draw_card(g_fb, P, cx, cy, cw, ch, 9, foc);
                if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 9, 0);
                draw_game_art(g_fb, P, gi, RES_VAR_CARD, cx + 8, cy + 6, cw - 16, ch - 54, 0);
                draw_role_text(g_fb, cx + 10, cy + ch - 43, cw - 20, gm_title(gi), P->text, TYPE_ACTION);
                char m[64];
                int yr = gm_year(gi);
                if (yr > 0) snprintf(m, sizeof(m), "%d · %s", yr, gm_plat_name(gi));
                else        snprintf(m, sizeof(m), "%s", gm_plat_name(gi));
                draw_role_text(g_fb, cx + 10, cy + ch - 22, cw - 20, m, P->text2, TYPE_BADGE);
                hit_add(cx, cy, cw, ch, HIT_CAT_GAME, idx, 0);
            }
        }
        int tot_rows = (g_list_count + cols - 1) / cols;
        draw_scrollbar(g_fb, P, C_W - 14, gy0, gh, g_st.scroll, tot_rows, vis_rows);

    } else if (g_st.sub_tab == 1) {
        /* MODE 1: DYNAMIC VISUAL TIMELINE (ALL release years + Undated year=0, ZERO 16-game cap!) */
        museum_ensure_tl_state();
        int yc = (int)g_cdb3.year_count;

        int bar_y = body_y;
        int jy_w = typo_measure(TYPE_META, T(STR_JUMP_TO_YEAR)) + 20;
        fill_rounded(g_fb, 16, bar_y, jy_w, 24, 6, P->surface, 255);
        stroke_rounded(g_fb, 16, bar_y, jy_w, 24, 6, 1, P->separator);
        draw_role_text(g_fb, 26, bar_y + 3, jy_w - 16, T(STR_JUMP_TO_YEAR), P->text, TYPE_META);
        hit_add(16, bar_y, jy_w, 24, HIT_TL_YEAR_BTN, 0, 0);

        char flt_s[64];
        snprintf(flt_s, sizeof(flt_s), "Console: %s",
                 g_tl_plat_filter == 0 ? T(STR_ALL) : db_platform_name(g_platforms[g_tl_plat_filter - 1].id));
        int fw = typo_measure(TYPE_META, flt_s) + 20;
        fill_rounded(g_fb, 24 + jy_w, bar_y, fw, 24, 6, g_tl_plat_filter ? P->accent : P->surface, 255);
        stroke_rounded(g_fb, 24 + jy_w, bar_y, fw, 24, 6, 1, P->separator);
        draw_role_text(g_fb, 34 + jy_w, bar_y + 3, fw - 16, flt_s, g_tl_plat_filter ? P->on_accent : P->text, TYPE_META);
        hit_add(24 + jy_w, bar_y, fw, 24, HIT_TL_PLAT_BTN, 0, 0);

        int ly = bar_y + 32;
        int lh = C_H - 36 - ly;
        int row_h = 148;
        int vis = lh / (row_h + 8);
        if (vis < 1) vis = 1;
        if (g_st.sel >= yc) g_st.sel = yc > 0 ? yc - 1 : 0;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        for (int i = 0; i < vis && g_st.scroll + i < yc; i++) {
            int yi = g_st.scroll + i;
            const Cdb3YearBucket *yb = &g_cdb3.years[yi];
            int ycnt = tl_year_filtered_count(yi);
            int ry = ly + i * (row_h + 8);
            int rfoc = (g_st.focus_zone == 1 && g_st.sel == yi);

            char ybuf[32];
            if (yb->year > 0) snprintf(ybuf, sizeof(ybuf), "%u", (unsigned)yb->year);
            else              snprintf(ybuf, sizeof(ybuf), "%s", g_prefs.language == LANG_PT ? "Sem ano" : "Undated");
            int ybw = typo_measure(TYPE_ACTION, ybuf) + 18;
            fill_rounded(g_fb, 16, ry, ybw, 24, 6, rfoc ? P->accent : P->raised, 255);
            draw_role_text(g_fb, 25, ry + 3, ybw - 12, ybuf, rfoc ? P->on_accent : P->text, TYPE_ACTION);

            /* True total year count + milestone! */
            char info[140];
            const char *ms = (g_prefs.language == LANG_PT) ? c3_str(yb->mile_pt_str) : c3_str(yb->mile_en_str);
            int cur_g = g_tl_row_sel ? g_tl_row_sel[yi] : 0;
            if (cur_g >= ycnt) cur_g = ycnt > 0 ? ycnt - 1 : 0;
            if (g_tl_row_sel) g_tl_row_sel[yi] = cur_g;
            if (ms[0]) snprintf(info, sizeof(info), "%d/%d · %s", ycnt ? cur_g + 1 : 0, ycnt, ms);
            else       snprintf(info, sizeof(info), "%d/%d %s", ycnt ? cur_g + 1 : 0, ycnt,
                                g_prefs.language == LANG_PT ? "jogos" : "games");
            draw_role_text(g_fb, 24 + ybw, ry + 4, C_W - 44 - ybw, info, P->text2, TYPE_META);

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
                draw_card(g_fb, P, cx, cy, cw, ch, 8, cfoc);
                if (cfoc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 8, 0);
                draw_game_art(g_fb, P, gi, RES_VAR_CARD, cx + 6, cy + 6, cw - 12, ch - 44, 0);
                char eye[48], st[80];
                format_card_title(gm_title(gi), gm_series(gi), eye, sizeof(eye), st, sizeof(st));
                draw_role_text(g_fb, cx + 8, cy + ch - 35, cw - 16, st, P->text, TYPE_META);
                draw_role_text(g_fb, cx + 8, cy + ch - 17, cw - 16, gm_plat_name(gi), P->text2, TYPE_BADGE);
                hit_add(cx, cy, cw, ch, HIT_TL_GAME, yi, first + k);
            }
        }
        draw_scrollbar(g_fb, P, C_W - 14, ly, lh, g_st.scroll, yc, vis);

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
            draw_card(g_fb, P, 16, ry, C_W - 38, row_h, 10, foc);
            if (foc) draw_focus_ring(g_fb, P, 16, ry, C_W - 38, row_h, 10, 0);

            int drawn = 0;
            for (uint16_t k = 0; k < ex->game_count && drawn < 2; k++) {
                uint32_t gi = g_cdb3.exhibit_games[ex->game_start + k];
                if (gi < g_cdb3.game_count) {
                    draw_game_art(g_fb, P, (int)gi, RES_VAR_THUMB, 24 + drawn * 58, ry + 8, 54, row_h - 16, 0);
                    drawn++;
                }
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
                    snprintf(stmp, sizeof(stmp), "★ %s %d/%u", g_prefs.language == LANG_PT ? "COMPLETO" : "STAMPED", played_n, (unsigned)ex->game_count);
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
            draw_role_wrapped(g_fb, rx, ry + 45, rw, 2,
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
            if (fx + 76 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", g_prefs.language == LANG_PT ? "Ano" : "Year");
            if (fx + 74 < pill_x) fx = draw_action_hint(g_fb, P, fx, fy + 7, "X", T(STR_SEARCH));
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

    int clip_y0 = 46, clip_y1 = C_H - 34, view_h = clip_y1 - clip_y0, content_w = C_W - 48;
    int cy = clip_y0 + 8 - g_article_scroll_px;
    int start_y = cy;

    char tag[80];
    snprintf(tag, sizeof(tag), "%s  ·  %s",
             g_prefs.language == LANG_PT ? c3_str(ex->cat_pt_str) : c3_str(ex->cat_en_str),
             c3_str(ex->era_str));
    if (cy + 20 > clip_y0 && cy < clip_y1) draw_role_text(g_fb, 20, cy, content_w, tag, P->accent, TYPE_META);
    cy += 20;

    const char *et = (g_prefs.language == LANG_PT) ? c3_str(ex->title_pt_str) : c3_str(ex->title_en_str);
    cy += draw_role_wrapped(g_fb, 20, cy, content_w, 2, et, P->text, TYPE_HERO_TITLE, clip_y0, clip_y1);
    cy += 6;

    const char *eh = (g_prefs.language == LANG_PT) ? c3_str(ex->hook_pt_str) : c3_str(ex->hook_en_str);
    if (eh[0]) { cy += draw_role_wrapped(g_fb, 20, cy, content_w, 2, eh, P->text2, TYPE_BODY, clip_y0, clip_y1); cy += 10; }

    /* Visual cover strip */
    if (ex->game_count > 0) {
        int show_n = ex->game_count > 4 ? 4 : (int)ex->game_count;
        int strip_h = 84, gap = 10, sw = (content_w - gap * (show_n - 1)) / show_n;
        if (cy + strip_h > clip_y0 && cy < clip_y1) {
            for (int k = 0; k < show_n; k++) {
                int gi = (int)g_cdb3.exhibit_games[ex->game_start + k];
                if (gi >= 0 && gi < gm_count()) {
                    int sx = 20 + k * (sw + gap);
                    draw_game_art(g_fb, P, gi, RES_VAR_CARD, sx, cy, sw, strip_h, 0);
                    hit_add(sx, cy, sw, strip_h, HIT_ARTICLE_GAME, gi, 0);
                }
            }
        }
        cy += strip_h + 14;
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
        layout_draw_visible(g_fb, P, eb->raw_buf, eb->raw_len, 20, clip_y0, clip_y1, local_scroll);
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
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
        draw_random_discover_pill(P, fy, 1);
    }
}

/* ---- OVERLAY: DYNAMIC TIMELINE "JUMP TO YEAR" PICKER MODAL ---- */
static void render_year_picker(const CuratorPalette *P) {
    if (!g_year_picker_open || !g_cdb3.loaded || g_cdb3.year_count == 0) return;
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 235 : 175);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int cols = 6;
    int yc = (int)g_cdb3.year_count;
    int max_vis = 36; /* 6x6 grid fits ALL 34+ years + Undated! */
    int page_start = (g_year_picker_sel / max_vis) * max_vis;
    int show = (yc - page_start > max_vis) ? max_vis : (yc - page_start);
    int mw2 = 528, mh2 = 312;
    int mx2 = (C_W - mw2) / 2, my2 = (C_H - mh2) / 2;
    draw_card(g_fb, P, mx2, my2, mw2, mh2, 12, 0);
    hit_add(mx2, my2, mw2, mh2, HIT_NONE, 0, 0);
    draw_role_text(g_fb, mx2 + 18, my2 + 12, mw2 - 36, T(STR_JUMP_TO_YEAR), P->text, TYPE_SECTION);

    for (int k = 0; k < show; k++) {
        int i = page_start + k;
        int r = k / cols, c = k % cols;
        int bx = mx2 + 18 + c * 83;
        int by = my2 + 48 + r * 41;
        int foc = (g_year_picker_sel == i);
        fill_rounded(g_fb, bx, by, 76, 34, 7, foc ? P->accent : P->raised, 255);
        if (foc) draw_focus_ring(g_fb, P, bx, by, 76, 34, 7, 1);
        char ybuf[16];
        if (g_cdb3.years[i].year > 0) snprintf(ybuf, sizeof(ybuf), "%u", (unsigned)g_cdb3.years[i].year);
        else                          snprintf(ybuf, sizeof(ybuf), "%s", g_prefs.language == LANG_PT ? "S/ ano" : "N/A");
        int tw = typo_measure(TYPE_ACTION, ybuf);
        draw_role_text(g_fb, bx + (76 - tw) / 2, by + 7, 70, ybuf, foc ? P->on_accent : P->text, TYPE_ACTION);
        hit_add(bx, by, 76, 34, HIT_YEAR_CELL, i, 0);
    }
}

#endif /* CURATOR_V5_MUSEUM_H */
