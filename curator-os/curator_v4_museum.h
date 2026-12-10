/*
 * curator_v4_museum.h — Controller-First Museum:
 *   1. 24 Visual Cover-Led Exhibitions (from CDB2, zero giant empty boxes!)
 *   2. "Discover Series / Descubra a Série" (Castlevania dark gothic terror, Mario, Zelda, Mega Man, Sonic...)
 *   3. Interactive Visual Vertical Timeline with Year Picker & Console Filter
 *   4. Honest Catalog Explorer (by Decade / Genre / Studio — separated from editorial exhibitions)
 */
#ifndef CURATOR_V4_MUSEUM_H
#define CURATOR_V4_MUSEUM_H

/* ---- Timeline Data Structures (built cleanly from canonical games + milestones) ---- */
#define MAX_TL_YEARS 32
#define MAX_TL_GAMES 16

typedef struct {
    int  year;
    int  games[MAX_TL_GAMES];
    int  count;
    char milestone_en[96];
    char milestone_pt[96];
} TimelineYear;

static TimelineYear g_tl_years[MAX_TL_YEARS];
static int          g_tl_year_cnt = 0;
static int          g_tl_row_sel[MAX_TL_YEARS];
static int          g_tl_plat_filter = 0; /* 0=All, 1..MAX_PLATFORMS = specific platform */
static int          g_tl_dirty = 1;
static int          g_year_picker_open = 0;
static int          g_year_picker_sel  = 0;

/* Catalog Explorer filter state (Museum Sub-tab 3) */
static int          g_cat_bucket = 0; /* 0..7 preset era/genre/studio slices */

/* Article / Exhibition vertical scroll + cited game focus */
static int          g_article_scroll_px = 0;
static int          g_article_max_px    = 0;
static int          g_article_game_sel  = 0;

static void build_timeline(void) {
    g_tl_year_cnt = 0;
    const char *want_plat = (g_tl_plat_filter > 0 && g_tl_plat_filter <= MAX_PLATFORMS)
                          ? g_platforms[g_tl_plat_filter - 1].id : NULL;

    for (int yr = 1985; yr <= 2006 && g_tl_year_cnt < MAX_TL_YEARS; yr++) {
        TimelineYear ty;
        memset(&ty, 0, sizeof(ty));
        ty.year = yr;

        /* Attach first matching historical milestone for this exact year if present */
        if (g_cdb.loaded) {
            for (uint32_t m = 0; m < g_cdb.hdr.milestone_count; m++) {
                if ((int)g_cdb.milestones[m].year == yr) {
                    strncpy(ty.milestone_en, cdb_str(g_cdb.milestones[m].title_en_str), sizeof(ty.milestone_en) - 1);
                    strncpy(ty.milestone_pt, cdb_str(g_cdb.milestones[m].title_pt_str), sizeof(ty.milestone_pt) - 1);
                    break;
                }
            }
        }

        /* Collect games released in this exact year (prefer covered & curated classics first!) */
        for (int pass = 0; pass < 2 && ty.count < MAX_TL_GAMES; pass++) {
            for (int i = 0; i < g_game_count && ty.count < MAX_TL_GAMES; i++) {
                const CuratorGame *g = &g_games[i];
                if (g->year != yr) continue;
                if (want_plat && strcmp(g->platform, want_plat) != 0) continue;
                int is_top = (g->available && db_game_active_cover(g)[0] &&
                              (g->favorite || (cdb_find_game(g->id) && cdb_find_game(g->id)->gallery_count > 0)));
                if (pass == 0 && !is_top) continue;
                if (pass == 1 && is_top) continue;
                /* Skip duplicate title in same year */
                int dup = 0;
                for (int k = 0; k < ty.count; k++)
                    if (strcasecmp(g_games[ty.games[k]].title, g->title) == 0) dup = 1;
                if (!dup) ty.games[ty.count++] = i;
            }
        }
        if (ty.count > 0) {
            g_tl_years[g_tl_year_cnt++] = ty;
        }
    }
    g_tl_dirty = 0;
}

/* Catalog Explorer slices (honest filter views, clearly separate from curated Exhibitions!) */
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

static void rebuild_catalog_explorer_list(void) {
    const CatSlice *cs = &g_cat_slices[g_cat_bucket % 8];
    g_list_count = 0;
    for (int i = 0; i < g_game_count && g_list_count < MAX_GAMES; i++) {
        const CuratorGame *g = &g_games[i];
        if (!g->available) continue;
        int ok = 0;
        if (cs->y0 > 0) {
            ok = (g->year >= cs->y0 && g->year <= cs->y1);
        } else if (cs->match_genre) {
            ok = (g->genre[0] && strcasestr(g->genre, cs->match_genre) != NULL);
            if (!ok && strcmp(cs->match_genre, "Fight") == 0 && g->genre[0] && strcasestr(g->genre, "Beat") != NULL) ok = 1;
        } else if (cs->match_dev) {
            ok = (g->dev[0] && strcasestr(g->dev, cs->match_dev) != NULL) ||
                 (g->pub[0] && strcasestr(g->pub, cs->match_dev) != NULL);
            if (!ok && strcmp(cs->match_dev, "Capcom") == 0 && g->dev[0] && strcasestr(g->dev, "Square") != NULL) ok = 1;
        }
        if (ok) g_list_idx[g_list_count++] = i;
    }
    g_sort_cmp_mode = 0;
    if (g_list_count > 1) qsort(g_list_idx, (size_t)g_list_count, sizeof(int), cmp_game_idx);
    if (g_st.sel >= g_list_count) g_st.sel = g_list_count > 0 ? g_list_count - 1 : 0;
    g_list_dirty = 0;
}

/* ---- SCREEN 6: REBUILT CONTROLLER-FIRST MUSEUM ---- */
static void render_museum(const CuratorPalette *P) {
    int large = g_prefs.text_large;

    /* Sub-tabs bar (Zone 2): Exposições | Descubra a série | Linha do tempo | Explorar catálogo */
    const StrId mtabs[4] = { STR_EXHIBITIONS_TAB, STR_DISCOVER_SERIES, STR_TIMELINE_TAB, STR_CATALOG_TAB };
    int ty = 52, tx = 16;
    for (int i = 0; i < 4; i++) {
        const char *lbl = T(mtabs[i]);
        int tw = typo_measure(TYPE_ACTION, lbl) + 16;
        int act = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        fill_rounded(g_fb, tx, ty, tw, 28, 8, act ? P->accent : P->surface, 255);
        if (!act) stroke_rounded(g_fb, tx, ty, tw, 28, 8, 1, P->separator);
        if (foc) draw_focus_ring(g_fb, P, tx, ty, tw, 28, 8, act);
        draw_role_text(g_fb, tx + 8, ty + 5, tw - 12, lbl, act ? P->on_accent : P->text, TYPE_ACTION);
        hit_add(tx, ty, tw, 28, HIT_MUSEUM_SUBTAB, i, 0);
        tx += tw + 8;
    }

    int body_y = ty + 36;
    int body_h = C_H - 36 - body_y;

    if (g_st.sub_tab == 0) {
        /* SUB-TAB 0: 24 VISUAL COVER-LED EXHIBITIONS FROM CDB2! */
        int ecnt = (g_cdb.loaded && g_cdb.hdr.exhibit_count > 0) ? (int)g_cdb.hdr.exhibit_count : g_museum_count;
        int row_h = large ? 96 : 86;
        int gap = 8;
        int vis = body_h / (row_h + gap);
        if (vis < 1) vis = 1;
        if (g_st.sel >= ecnt) g_st.sel = ecnt > 0 ? ecnt - 1 : 0;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        for (int i = 0; i < vis && g_st.scroll + i < ecnt; i++) {
            int ei = g_st.scroll + i;
            int ry = body_y + i * (row_h + gap);
            int foc = (g_st.focus_zone == 1 && g_st.sel == ei);
            draw_card(g_fb, P, 16, ry, C_W - 38, row_h, 10, foc);
            if (foc) draw_focus_ring(g_fb, P, 16, ry, C_W - 38, row_h, 10, 0);

            if (g_cdb.loaded && g_cdb.hdr.exhibit_count > 0) {
                const CdbExhibit *ex = &g_cdb.exhibits[ei];
                /* Left: Visual 2-Cover Collage from the exhibition's cited games! */
                int cov_area = 122;
                int drawn = 0;
                for (uint16_t k = 0; k < ex->game_count && drawn < 2; k++) {
                    int gi = db_find_by_id(cdb_str(g_cdb.exgames[ex->game_start + k]));
                    if (gi >= 0 && db_game_active_cover(&g_games[gi])[0]) {
                        draw_art_frame(g_fb, P, db_game_active_cover(&g_games[gi]),
                                       g_games[gi].title, g_games[gi].platform,
                                       24 + drawn * 58, ry + 8, 54, row_h - 16, 1, 0);
                        drawn++;
                    }
                }
                int rx = (drawn > 0) ? (24 + cov_area) : 28;
                int rw = (C_W - 38) - (rx - 16) - 12;

                char tag[96];
                const char *cat = (g_prefs.language == LANG_PT) ? cdb_str(ex->cat_pt_str) : cdb_str(ex->cat_en_str);
                snprintf(tag, sizeof(tag), "%s  ·  %s  ·  %d %s",
                         cat, cdb_str(ex->era_str), (int)ex->game_count,
                         g_prefs.language == LANG_PT ? "jogos" : "games");
                draw_role_text(g_fb, rx, ry + 8, rw, tag, P->accent, TYPE_BADGE);

                const char *et = (g_prefs.language == LANG_PT) ? cdb_str(ex->title_pt_str) : cdb_str(ex->title_en_str);
                const char *eh = (g_prefs.language == LANG_PT) ? cdb_str(ex->hook_pt_str)  : cdb_str(ex->hook_en_str);
                draw_role_text(g_fb, rx, ry + 26, rw, et, P->text, TYPE_ACTION);
                draw_role_wrapped(g_fb, rx, ry + 48, rw, 2, eh, P->text2, TYPE_META, ry + 44, ry + row_h - 4);
            }
            hit_add(16, ry, C_W - 38, row_h, HIT_MUSEUM_ROW, ei, 0);
        }
        draw_scrollbar(g_fb, P, C_W - 14, body_y, body_h, g_st.scroll, ecnt, vis);

    } else if (g_st.sub_tab == 1) {
        /* SUB-TAB 1: DISCOVER SERIES (Atmospheric themed grid: Castlevania, Mario, Zelda, Mega Man, Sonic...) */
        int cols = large ? 1 : 2;
        int row_h = large ? 86 : 94;
        int gap = 10;
        int cw = (C_W - 38 - (cols - 1) * gap) / cols;
        int vis_rows = body_h / (row_h + gap);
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
                int cy = body_y + r * (row_h + gap);
                int foc = (g_st.focus_zone == 1 && g_st.sel == si);

                uint16_t bg  = (!P->is_hc && sb->theme) ? sb->theme->surface : (foc ? P->raised : P->surface);
                uint16_t fg  = (!P->is_hc && sb->theme) ? sb->theme->text    : P->text;
                uint16_t fg2 = (!P->is_hc && sb->theme) ? sb->theme->text2   : P->text2;
                uint16_t acc = (!P->is_hc && sb->theme) ? sb->theme->accent  : P->accent;
                fill_rounded(g_fb, cx, cy, cw, row_h, 10, bg, 255);
                fill_rounded(g_fb, cx, cy, 6, row_h, 3, acc, 255);
                if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, row_h, 10, 0);

                /* 2 representative covers on right */
                int cov_x = cx + cw - 102;
                for (int m = 0; m < 2 && m < sb->count; m++) {
                    const CuratorGame *mg = &g_games[sb->games[m]];
                    draw_art_frame(g_fb, P, db_game_active_cover(mg), mg->title, mg->platform,
                                   cov_x + m * 48, cy + 12, 44, row_h - 24, 1, 1);
                }

                int tw = cw - 122;
                const char *sname = sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en) : sb->name;
                const char *mood  = sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->mood_pt : sb->theme->mood_en) : "";
                if (mood[0]) draw_role_text(g_fb, cx + 14, cy + 8, tw, mood, acc, TYPE_BADGE);
                draw_role_text(g_fb, cx + 14, cy + (mood[0] ? 25 : 14), tw, sname, fg, TYPE_SECTION);

                char meta[64];
                if (sb->year_max > 0 && sb->year_min < 9999)
                    snprintf(meta, sizeof(meta), "%d–%d · %d %s", sb->year_min, sb->year_max, sb->count,
                             g_prefs.language == LANG_PT ? "jogos" : "games");
                else
                    i18n_fmt_games_count(sb->count, meta, sizeof(meta));
                draw_role_text(g_fb, cx + 14, cy + row_h - 24, tw, meta, fg2, TYPE_META);
                hit_add(cx, cy, cw, row_h, HIT_SERIES_CARD, si, 0);
            }
        }
        int tot_rows = (g_series_count + cols - 1) / cols;
        draw_scrollbar(g_fb, P, C_W - 14, body_y, body_h, g_st.scroll, tot_rows, vis_rows);

    } else if (g_st.sub_tab == 2) {
        /* SUB-TAB 2: VISUAL VERTICAL TIMELINE WITH YEAR JUMP & CONSOLE FILTER! */
        if (g_tl_dirty) build_timeline();

        /* Top toolbar: [Ir para o ano] [Console: Todos/SNES/...] */
        int bar_y = body_y;
        int jy_w = typo_measure(TYPE_META, T(STR_JUMP_TO_YEAR)) + 20;
        int f_yr = (g_st.focus_zone == 3 && g_st.filter_mode == 0);
        fill_rounded(g_fb, 16, bar_y, jy_w, 24, 6, P->surface, 255);
        stroke_rounded(g_fb, 16, bar_y, jy_w, 24, 6, 1, f_yr ? P->focus : P->border);
        draw_role_text(g_fb, 26, bar_y + 3, jy_w - 16, T(STR_JUMP_TO_YEAR), P->text, TYPE_META);
        hit_add(16, bar_y, jy_w, 24, HIT_TL_YEAR_BTN, 0, 0);

        char flt_s[64];
        snprintf(flt_s, sizeof(flt_s), "%s: %s",
                 g_prefs.language == LANG_PT ? "Console" : "Console",
                 g_tl_plat_filter == 0 ? T(STR_ALL) : db_platform_name(g_platforms[g_tl_plat_filter - 1].id));
        int fw = typo_measure(TYPE_META, flt_s) + 20;
        int f_pl = (g_st.focus_zone == 3 && g_st.filter_mode == 1);
        fill_rounded(g_fb, 24 + jy_w, bar_y, fw, 24, 6, g_tl_plat_filter ? P->accent : P->surface, 255);
        stroke_rounded(g_fb, 24 + jy_w, bar_y, fw, 24, 6, 1, f_pl ? P->focus : P->border);
        draw_role_text(g_fb, 34 + jy_w, bar_y + 3, fw - 16, flt_s, g_tl_plat_filter ? P->on_accent : P->text, TYPE_META);
        hit_add(24 + jy_w, bar_y, fw, 24, HIT_TL_PLAT_BTN, 0, 0);

        int ly = bar_y + 32;
        int lh = C_H - 36 - ly;
        int row_h = 148;
        int vis = lh / (row_h + 8);
        if (vis < 1) vis = 1;
        if (g_st.sel >= g_tl_year_cnt) g_st.sel = g_tl_year_cnt > 0 ? g_tl_year_cnt - 1 : 0;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        for (int i = 0; i < vis && g_st.scroll + i < g_tl_year_cnt; i++) {
            int yi = g_st.scroll + i;
            const TimelineYear *tyr = &g_tl_years[yi];
            int ry = ly + i * (row_h + 8);
            int rfoc = (g_st.focus_zone == 1 && g_st.sel == yi);

            /* Year badge + historical milestone header */
            char ybuf[16];
            snprintf(ybuf, sizeof(ybuf), "%d", tyr->year);
            fill_rounded(g_fb, 16, ry, 58, 24, 6, rfoc ? P->accent : P->raised, 255);
            draw_role_text(g_fb, 26, ry + 3, 44, ybuf, rfoc ? P->on_accent : P->text, TYPE_ACTION);
            const char *ms = (g_prefs.language == LANG_PT) ? tyr->milestone_pt : tyr->milestone_en;
            if (ms[0]) {
                draw_role_text(g_fb, 84, ry + 3, C_W - 140, ms, P->text2, TYPE_META);
            } else {
                char gc[40]; i18n_fmt_games_count(tyr->count, gc, sizeof(gc));
                draw_role_text(g_fb, 84, ry + 3, C_W - 140, gc, P->text2, TYPE_META);
            }

            /* Horizontal game cover shelf for this year */
            int cur_g = g_tl_row_sel[yi];
            if (cur_g >= tyr->count) cur_g = tyr->count > 0 ? tyr->count - 1 : 0;
            g_tl_row_sel[yi] = cur_g;
            int gvis = large ? 2 : 4;
            int first = (cur_g >= gvis) ? cur_g - gvis + 1 : 0;
            int gap = 10;
            int cw = (C_W - 38 - gap * (gvis - 1)) / gvis;
            int cy = ry + 30, ch = row_h - 30;
            for (int k = 0; k < gvis && first + k < tyr->count; k++) {
                int gi = tyr->games[first + k];
                const CuratorGame *g = &g_games[gi];
                int cx = 16 + k * (cw + gap);
                int cfoc = rfoc && (first + k == cur_g);
                draw_card(g_fb, P, cx, cy, cw, ch, 8, cfoc);
                if (cfoc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 8, 0);
                draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                               cx + 6, cy + 6, cw - 12, ch - 44, 1, 0);
                char eye[48], st[80];
                format_card_title(g->title, cdb_game_series(g->id), eye, sizeof(eye), st, sizeof(st));
                draw_role_text(g_fb, cx + 8, cy + ch - 35, cw - 16, st, P->text, TYPE_META);
                draw_role_text(g_fb, cx + 8, cy + ch - 17, cw - 16, db_platform_name(g->platform), P->text2, TYPE_BADGE);
                hit_add(cx, cy, cw, ch, HIT_TL_GAME, yi, first + k);
            }
        }
        draw_scrollbar(g_fb, P, C_W - 14, ly, lh, g_st.scroll, g_tl_year_cnt, vis);

    } else {
        /* SUB-TAB 3: HONEST CATALOG EXPLORER (Decade / Genre / Studio — distinct from Exhibitions!) */
        if (g_list_dirty) rebuild_catalog_explorer_list();

        /* Left column: 8 slices (200px), Right column: real filtered game rows with covers */
        int lw = 196;
        for (int i = 0; i < 8; i++) {
            int sy = body_y + i * 38;
            int act = (g_cat_bucket == i);
            int foc = (g_st.focus_zone == 3 && g_cat_bucket == i);
            fill_rounded(g_fb, 16, sy, lw, 34, 8, act ? P->accent : P->surface, 255);
            if (foc) draw_focus_ring(g_fb, P, 16, sy, lw, 34, 8, act);
            const char *lbl = (g_prefs.language == LANG_PT) ? g_cat_slices[i].pt : g_cat_slices[i].en;
            draw_role_text(g_fb, 26, sy + 7, lw - 20, lbl, act ? P->on_accent : P->text, TYPE_META);
            hit_add(16, sy, lw, 34, HIT_CAT_SLICE, i, 0);
        }

        int rx = 16 + lw + 12, rw = C_W - rx - 20;
        int row_h = 44;
        int vis = body_h / (row_h + 4);
        if (vis < 1) vis = 1;
        if (g_st.sel >= g_list_count) g_st.sel = g_list_count > 0 ? g_list_count - 1 : 0;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
            int idx = g_st.scroll + i;
            const CuratorGame *g = &g_games[g_list_idx[idx]];
            int ry = body_y + i * (row_h + 4);
            int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
            fill_rounded(g_fb, rx, ry, rw, row_h, 8, foc ? P->raised : P->surface, 255);
            if (foc) draw_focus_ring(g_fb, P, rx, ry, rw, row_h, 8, 0);
            draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform, rx + 6, ry + 5, 34, 34, 1, 1);
            draw_role_text(g_fb, rx + 46, ry + 5, rw - 60, g->title, P->text, TYPE_ACTION);
            char m[64];
            if (g->year > 0) snprintf(m, sizeof(m), "%d · %s", g->year, db_platform_name(g->platform));
            else             snprintf(m, sizeof(m), "%s", db_platform_name(g->platform));
            draw_role_text(g_fb, rx + 46, ry + 23, rw - 60, m, P->text2, TYPE_META);
            hit_add(rx, ry, rw, row_h, HIT_CAT_GAME, idx, 0);
        }
        draw_scrollbar(g_fb, P, C_W - 14, body_y, body_h, g_st.scroll, g_list_count, vis);
    }

        /* Footer + Random "Discover <Series>" Quick-Open Pill Button */
        {
            int fy = C_H - 32;
            fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
            fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
            int fx = 14;
            fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_CONFIRM));
            if (g_st.sub_tab == 2)
                fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_JUMP_TO_YEAR));
            else if (g_st.sub_tab == 3)
                fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_FILTER));
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", g_prefs.language == LANG_PT ? "Seções" : "Sections");
            draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
            draw_random_discover_pill(P, fy, 0);
        }
}

/* ---- SCREEN 7: RICH SCROLLABLE EXHIBITION VIEW (ZERO empty white box, real cited game covers!) ---- */
static void render_article(const CuratorPalette *P) {
    if (!g_cdb.loaded || g_st.param < 0 || g_st.param >= (int)g_cdb.hdr.exhibit_count) return;
    const CdbExhibit *ex = &g_cdb.exhibits[g_st.param];

    int clip_y0 = 46;
    int clip_y1 = C_H - 34;
    int view_h  = clip_y1 - clip_y0;
    int content_w = C_W - 48;

    int cy = clip_y0 + 8 - g_article_scroll_px;
    int start_y = cy;

    /* 1. Exhibition Header: Category · Era + Strong Title + Hook */
    char tag[80];
    snprintf(tag, sizeof(tag), "%s  ·  %s",
             g_prefs.language == LANG_PT ? cdb_str(ex->cat_pt_str) : cdb_str(ex->cat_en_str),
             cdb_str(ex->era_str));
    if (cy + 20 > clip_y0 && cy < clip_y1)
        draw_role_text(g_fb, 20, cy, content_w, tag, P->accent, TYPE_META);
    cy += 20;

    const char *et = (g_prefs.language == LANG_PT) ? cdb_str(ex->title_pt_str) : cdb_str(ex->title_en_str);
    cy += draw_role_wrapped(g_fb, 20, cy, content_w, 2, et, P->text, TYPE_HERO_TITLE, clip_y0, clip_y1);
    cy += 6;

    const char *eh = (g_prefs.language == LANG_PT) ? cdb_str(ex->hook_pt_str) : cdb_str(ex->hook_en_str);
    if (eh[0]) {
        cy += draw_role_wrapped(g_fb, 20, cy, content_w, 2, eh, P->text2, TYPE_BODY, clip_y0, clip_y1);
        cy += 10;
    }

    /* 2. Visual Cover Strip of Representative Games (immediately grounds the exhibit visually!) */
    if (ex->game_count > 0) {
        int show_n = (ex->game_count > 4) ? 4 : (int)ex->game_count;
        int strip_h = 84, gap = 10;
        int sw = (content_w - gap * (show_n - 1)) / show_n;
        if (cy + strip_h > clip_y0 && cy < clip_y1) {
            for (int k = 0; k < show_n; k++) {
                int gi = db_find_by_id(cdb_str(g_cdb.exgames[ex->game_start + k]));
                if (gi >= 0) {
                    int sx = 20 + k * (sw + gap);
                    draw_art_frame(g_fb, P, db_game_active_cover(&g_games[gi]),
                                   g_games[gi].title, g_games[gi].platform, sx, cy, sw, strip_h, 1, 0);
                    hit_add(sx, cy, sw, strip_h, HIT_ARTICLE_GAME, gi, 0);
                }
            }
        }
        cy += strip_h + 14;
    }

    /* 3. Structured Multi-Section Editorial Narrative */
    const char *body = (g_prefs.language == LANG_PT) ? cdb_str(ex->body_pt_str) : cdb_str(ex->body_en_str);
    cy += draw_structured_story(g_fb, P, 20, cy, content_w, body, clip_y0, clip_y1);
    cy += 6;

    /* 4. Referenced Games Visual Cover Cards (Zone 2 — focusable via D-Pad!) */
    if (ex->game_count > 0) {
        cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_REFERENCED_GAMES), P->accent, 64, clip_y0, clip_y1);
        cy += 6;

        int cols = 2, gap = 10;
        int cw = (content_w - gap) / cols;
        int ch = 64;
        if (g_article_game_sel >= (int)ex->game_count) g_article_game_sel = (int)ex->game_count - 1;
        if (g_article_game_sel < 0) g_article_game_sel = 0;

        for (uint16_t k = 0; k < ex->game_count; k++) {
            int gi = db_find_by_id(cdb_str(g_cdb.exgames[ex->game_start + k]));
            if (gi < 0) continue;
            const CuratorGame *g = &g_games[gi];
            int r = k / 2, c = k % 2;
            int gx = 20 + c * (cw + gap);
            int gy = cy + r * (ch + 8);
            int gfoc = (g_st.focus_zone == 2 && g_article_game_sel == (int)k);
            if (gy + ch > clip_y0 && gy < clip_y1) {
                draw_card(g_fb, P, gx, gy, cw, ch, 8, gfoc);
                if (gfoc) draw_focus_ring(g_fb, P, gx, gy, cw, ch, 8, 0);
                draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform, gx + 8, gy + 8, 46, ch - 16, 1, 1);
                draw_role_text(g_fb, gx + 60, gy + 8, cw - 68, g->title, P->text, TYPE_ACTION);
                draw_role_text(g_fb, gx + 60, gy + 28, cw - 68, db_platform_name(g->platform), P->text2, TYPE_BADGE);
                draw_role_text(g_fb, gx + 60, gy + 44, cw - 68,
                               g->available ? T(STR_AVAILABLE_ON_DEVICE) : T(STR_NOT_IN_LIBRARY),
                               g->available ? P->positive : P->warning, TYPE_BADGE);
                hit_add(gx, gy, cw, ch, HIT_ARTICLE_GAME, gi, 0);
            }
        }
        int rows = ((int)ex->game_count + 1) / 2;
        cy += rows * (ch + 8) + 8;
    }

    /* 5. Verifiable Sources */
    const char *src = cdb_str(ex->sources_str);
    if (src[0]) {
        char sbuf[260];
        snprintf(sbuf, sizeof(sbuf), "%s: %s", T(STR_SOURCES), src);
        cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, sbuf, P->text2, TYPE_META, clip_y0, clip_y1);
        cy += 12;
    }

    int total_h = cy - start_y + 16;
    g_article_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
    if (g_article_scroll_px > g_article_max_px) g_article_scroll_px = g_article_max_px;

    /* Repaint crisp Top Bar + Scrollbar + Footer */
    render_top_bar(P);
    draw_scrollbar(g_fb, P, C_W - 14, clip_y0, view_h, g_article_scroll_px, total_h, view_h);

    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        if (g_st.focus_zone == 2)
            fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_GAME_DETAILS));
        else
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "D-Pad", T(STR_SCROLL_HINT));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_REFERENCED_GAMES));
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

/* ---- SCREEN 10: ATMOSPHERIC "DISCOVER <SERIES>" SHOWCASE (Castlevania Dark Gothic Terror, Mario, Mega Man...) ---- */
static void render_series_detail(const CuratorPalette *base_P) {
    if (g_st.param < 0 || g_st.param >= g_series_count) return;
    const SeriesBucket *sb = &g_series_list[g_st.param];
    /* Apply the Series' own atmospheric palette (e.g. Castlevania Gothic Crimson/Obsidian),
     * automatically deferring to High Contrast when accessibility mode is on! */
    CuratorPalette SP = series_build_palette(sb->theme, base_P);
    const CuratorPalette *P = &SP;

    fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);

    /* Top contextual back bar */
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

    /* Grand 120px Atmospheric Series Banner (y = 32..152) with bespoke 60 FPS animated pixel-art scene!
     * (Huge Dracula's Vampire Castle + 5 flapping bats, Mega Man shooting buster plasma, Mario ? block...) */
    static unsigned s_series_frame = 0;
    s_series_frame++;
    int ban_h = 120;
    fill_rect(g_fb, 0, 32, C_W, ban_h, P->surface);
    series_draw_backdrop(g_fb, P, sb->theme, 32, ban_h, s_series_frame);
    fill_rect(g_fb, 0, 32, 6, ban_h, P->accent);
    fill_rect(g_fb, 0, 32 + ban_h, C_W, 1, P->separator);

    const char *sname = sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en) : sb->name;
    const char *stag  = sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->tagline_pt : sb->theme->tagline_en) : "";
    int left_text_w = 322; /* Keep right half open so Vampire Castle / Mega Man / Mario art shines unobstructed! */
    draw_role_text(g_fb, 20, 42, left_text_w, sname, P->text, TYPE_HERO_TITLE);

    char meta[96];
    if (sb->year_max > 0 && sb->year_min < 9999)
        snprintf(meta, sizeof(meta), "%d – %d  ·  %d %s", sb->year_min, sb->year_max, sb->count,
                 g_prefs.language == LANG_PT ? "jogos na coleção" : "games in collection");
    else
        i18n_fmt_games_count(sb->count, meta, sizeof(meta));
    draw_role_text(g_fb, 20, 76, left_text_w, meta, P->accent, TYPE_META);
    if (stag[0])
        draw_role_wrapped(g_fb, 20, 98, left_text_w, 2, stag, P->text2, TYPE_META, 96, 148);

    /* Chronological Visual Cover Grid of ALL Games in this Series! */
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
            const CuratorGame *g = &g_games[gi];
            int cx = 16 + c * (cw + gap);
            int cy = gy0 + r * (ch + gap);
            int foc = (g_st.sel == idx);
            fill_rounded(g_fb, cx, cy, cw, ch, 10, foc ? P->raised : P->surface, 255);
            stroke_rounded(g_fb, cx, cy, cw, ch, 10, 1, foc ? P->focus : P->border);
            if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);
            draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                           cx + 8, cy + 8, cw - 16, ch - 52, 1, 0);
            char eye[48], st[80];
            format_card_title(g->title, sb->name, eye, sizeof(eye), st, sizeof(st));
            draw_role_text(g_fb, cx + 10, cy + ch - 40, cw - 20, st, P->text, TYPE_ACTION);
            char sub[64];
            if (g->year > 0) snprintf(sub, sizeof(sub), "%d · %s", g->year, db_platform_name(g->platform));
            else             snprintf(sub, sizeof(sub), "%s", db_platform_name(g->platform));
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
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_GAME_DETAILS));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_PLAY));
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
        draw_random_discover_pill(P, fy, 1);
    }
}

/* ---- OVERLAY: TIMELINE "JUMP TO YEAR" PICKER MODAL ---- */
static void render_year_picker(const CuratorPalette *P) {
    if (!g_year_picker_open || g_tl_year_cnt == 0) return;
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 235 : 175);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 460, mh = 250;
    int mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 12, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);
    draw_role_text(g_fb, mx + 18, my + 12, mw - 36, T(STR_JUMP_TO_YEAR), P->text, TYPE_SECTION);

    int cols = 5;
    for (int i = 0; i < g_tl_year_cnt && i < 25; i++) {
        int r = i / cols, c = i % cols;
        int bx = mx + 18 + c * 86;
        int by = my + 48 + r * 38;
        int foc = (g_year_picker_sel == i);
        fill_rounded(g_fb, bx, by, 78, 32, 7, foc ? P->accent : P->raised, 255);
        if (foc) draw_focus_ring(g_fb, P, bx, by, 78, 32, 7, 1);
        char ybuf[12];
        snprintf(ybuf, sizeof(ybuf), "%d", g_tl_years[i].year);
        int tw = typo_measure(TYPE_ACTION, ybuf);
        draw_role_text(g_fb, bx + (78 - tw) / 2, by + 6, 70, ybuf, foc ? P->on_accent : P->text, TYPE_ACTION);
        hit_add(bx, by, 78, 32, HIT_YEAR_CELL, i, 0);
    }
}

#endif /* CURATOR_V4_MUSEUM_H */
