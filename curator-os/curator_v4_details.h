/*
 * curator_v4_details.h — Game Detail Page: Immediate Structured History,
 * 3-4 Image Gallery + Full-Screen Lightbox, and Multi-Perspective Opinions
 *
 * Implements Requirements #4, #7, #8, #9 + User's "Opinions are a must" & Series jump:
 *   - Tabs: Sobre | História | Galeria | Opiniões | Relacionados | Mais
 *   - História: Immediate scrollable structured sections (ZERO 4-line stub, ZERO void!)
 *   - Galeria: Distinct verified screenshots grid + Full-Screen Lightbox (<-/->, counter, caption, source)
 *   - Opiniões: Separated Critic vs Player verified scores + attributed multi-perspective commentary
 *   - Relacionados: Cover-led related games + direct jump to themed "Discover <Series>" page!
 */
#ifndef CURATOR_V4_DETAILS_H
#define CURATOR_V4_DETAILS_H

/* Full-screen Gallery Lightbox Overlay state */
static int g_lightbox_open = 0;
static int g_lightbox_gi   = -1;
static int g_lightbox_idx  = 0;

static void open_gallery_lightbox(int gi, int idx) {
    if (gi < 0 || gi >= g_game_count) return;
    const CdbGame *cg = cdb_find_game(g_games[gi].id);
    if (!cg || cg->gallery_count == 0) return;
    if (idx < 0) idx = 0;
    if (idx >= (int)cg->gallery_count) idx = (int)cg->gallery_count - 1;
    g_lightbox_gi   = gi;
    g_lightbox_idx  = idx;
    g_lightbox_open = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

/* Helper: detect uppercase editorial section heading inside "SECTION||body||SECTION||body" */
static int is_editorial_heading(const char *s, size_t len) {
    if (len < 3 || len > 56) return 0;
    int has_alpha = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 'a' && c <= 'z') return 0;
        if (c >= 'A' && c <= 'Z') has_alpha = 1;
    }
    return has_alpha;
}

/* Render structured "HEADING||Paragraph||HEADING||Paragraph" editorial text smoothly with scroll & clip */
static int draw_structured_story(uint16_t *fb, const CuratorPalette *P,
                                 int x, int y, int w, const char *text,
                                 int clip_y0, int clip_y1) {
    if (!text || !*text) return 0;
    int cy = y;
    const char *p = text;
    while (*p) {
        const char *sep = strstr(p, "||");
        size_t len = sep ? (size_t)(sep - p) : strlen(p);
        while (len > 0 && (*p == ' ' || *p == '\n')) { p++; len--; }
        if (len > 0) {
            char chunk[1024];
            if (len >= sizeof(chunk)) len = sizeof(chunk) - 1;
            memcpy(chunk, p, len);
            chunk[len] = '\0';
            if (is_editorial_heading(chunk, len)) {
                if (cy > y) cy += 8;
                cy += draw_section_hdr_vp(fb, P, x, cy, w, chunk, P->accent, 62, clip_y0, clip_y1);
                cy += 3;
            } else {
                cy += draw_role_wrapped(fb, x, cy, w, 0, chunk, P->text, TYPE_BODY, clip_y0, clip_y1);
                cy += 10;
            }
        }
        if (!sep) break;
        p = sep + 2;
    }
    return cy - y;
}

static const char *gallery_kind_label(uint8_t kind) {
    if (g_prefs.language == LANG_PT) {
        if (kind == 2) return "Tela de título";
        if (kind == 3) return "Cena / Menu";
        if (kind == 4) return "Histórico";
        return "Gameplay";
    }
    if (kind == 2) return "Title screen";
    if (kind == 3) return "Scene / Menu";
    if (kind == 4) return "Historical";
    return "Gameplay";
}

static const char *opinion_kind_label(uint8_t kind) {
    if (kind == CDB_OP_CRITIC_SCORE) return T(STR_CRITIC_SCORE);
    if (kind == CDB_OP_PLAYER_SCORE) return T(STR_PLAYER_SCORE);
    if (kind == CDB_OP_RETRO)        return T(STR_RETROSPECTIVE);
    if (kind == CDB_OP_PLAYER_VIEW)  return T(STR_PLAYER_PERSPECTIVES);
    return T(STR_PERIOD_RECEPTION);
}

static void render_details(const CuratorPalette *P) {
    if (g_st.param < 0 || g_st.param >= g_game_count) return;
    const CuratorGame *g = &g_games[g_st.param];
    const CdbGame *cg_meta = cdb_find_game(g->id);
    const JournalEntry *je = journal_get(g->id, 0);
    int large = g_prefs.text_large;

    /* 1. Compact Contextual Header (y = 0..31) */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    char ctx_hdr[120];
    snprintf(ctx_hdr, sizeof(ctx_hdr), "< %s", db_platform_name(g->platform));
    draw_role_text(g_fb, 16, 7, 260, ctx_hdr, P->text2, TYPE_META);
    hit_add(0, 0, 260, 32, HIT_DET_BACK, 0, 0);

    struct tm tmv;
    char clk[16];
    if (curator_clock_is_valid(&tmv)) snprintf(clk, sizeof(clk), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    else snprintf(clk, sizeof(clk), "--:--");
    int clkw = typo_measure(TYPE_META, clk);
    draw_role_text(g_fb, C_W - 16 - clkw, 7, clkw + 4, clk, P->text2, TYPE_META);

    int ser_idx = find_series_for_game(g_st.param);
    int ptier = game_prestige_tier(g_st.param);
    const char *ser_top = cdb_game_series(g->id);
    int right_edge = C_W - 26 - clkw;
    if (ptier > 0) {
        int bw_est = (ptier >= 2) ? 108 : 88;
        draw_classic_badge(g_fb, P, right_edge - bw_est, 6, ptier >= 2);
        right_edge -= (bw_est + 10);
    }
    if (ser_top[0]) {
        int sw = typo_measure(TYPE_META, ser_top);
        if (sw < 190 && right_edge - sw > 170) {
            int sx = right_edge - sw;
            draw_role_text(g_fb, sx, 7, sw + 4, ser_top, P->accent, TYPE_META);
            if (ser_idx >= 0) hit_add(sx - 4, 0, sw + 10, 32, HIT_DET_SERIES, ser_idx, 0);
        }
    }

    /* 2. ADAPTIVE 5-STATE HEADER (y = 32..hero_bottom):
     *    Secondary tabs (sub_tab != 0) ALWAYS collapse to a compact 54px header
     *    so História, Galeria, Opiniões, Relacionados & Mais own the full screen! */
    int hero_y = 32;
    int hero_h = 0;
    int btn_foc = (g_st.focus_zone == 1);

    char sub[128];
    if (g->year > 0 && g->dev[0])
        snprintf(sub, sizeof(sub), "%d  ·  %s  ·  %s", g->year, db_platform_name(g->platform), g->dev);
    else if (g->dev[0])
        snprintf(sub, sizeof(sub), "%s  ·  %s", db_platform_name(g->platform), g->dev);
    else if (g->year > 0)
        snprintf(sub, sizeof(sub), "%d  ·  %s", g->year, db_platform_name(g->platform));
    else
        snprintf(sub, sizeof(sub), "%s", db_platform_name(g->platform));

    ArtSlot *cov_slot = NULL;
    int has_cov = (art_check_state(db_game_active_cover(g), 1, &cov_slot) == ART_LOADED && cov_slot != NULL);

    if (g_st.sub_tab != 0) {
        /* Compact 54px header on ALL secondary tabs! */
        hero_h = 54;
        fill_rect(g_fb, 0, hero_y, C_W, hero_h, P->surface);
        fill_rect(g_fb, 0, hero_y, 5, hero_h, (!P->is_hc && ptier >= 2) ? RGB565(214, 158, 36) : platform_accent_color(g->platform, P->is_dark));
        int tx0 = 16;
        if (has_cov) {
            art_blit_contained(g_fb, P, cov_slot, 14, hero_y + 7, 42, 40, 0);
            tx0 = 64;
        }
        draw_role_text(g_fb, tx0, hero_y + 6, C_W - tx0 - 130, g->title, P->text, TYPE_SECTION);
        draw_role_text(g_fb, tx0, hero_y + 30, C_W - tx0 - 130, sub, P->text2, TYPE_META);
        if (g->available) {
            const char *act = g->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
            draw_primary_btn_ex(g_fb, P, C_W - 118, hero_y + 11, 102, 32, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 0);
            hit_add(C_W - 118, hero_y + 11, 102, 32, HIT_DET_PLAY, 0, 0);
        }
    } else {
        int has_hero = draw_hero_banner(g_fb, P, g->id, hero_y, 200);
        if (has_hero && has_cov) {
            hero_h = 200;
            int cov_w = 108, cov_h = 108;
            int cov_x = 18, cov_y = hero_y + hero_h - cov_h - 10;
            art_blit_contained(g_fb, P, cov_slot, cov_x, cov_y, cov_w, cov_h, 1);

            int rx = cov_x + cov_w + 16, rw = C_W - rx - 18;
            int t_single = (typo_measure(TYPE_HERO_TITLE, g->title) <= rw);
            int title_y = t_single ? (hero_y + hero_h - 96) : (hero_y + hero_h - 122);
            draw_role_wrapped(g_fb, rx, title_y, rw, 2, g->title, P->text, TYPE_HERO_TITLE, hero_y, hero_y + hero_h - 58);
            draw_role_text(g_fb, rx, hero_y + hero_h - 65, rw - 80, sub, P->text2, TYPE_META);

            if (je && je->stars > 0) {
                for (int s = 0; s < 5; s++)
                    icon_star(g_fb, C_W - 90 + s * 14, hero_y + hero_h - 63, s < je->stars ? P->warning : P->separator, s < je->stars);
            }

            int btn_y = hero_y + hero_h - 42;
            if (g->available) {
                const char *act = g->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                int pw = typo_measure(TYPE_ACTION, act) + 44;
                if (pw < 176) pw = 176; if (pw > 236) pw = 236;
                draw_primary_btn_ex(g_fb, P, rx, btn_y, pw, 34, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 1);
                hit_add(rx, btn_y, pw, 34, HIT_DET_PLAY, 0, 0);
                const char *fav_s = g->favorite ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                                : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                int fw = typo_measure(TYPE_ACTION, fav_s) + 40;
                if (fw < 114) fw = 114;
                draw_secondary_btn(g_fb, P, rx + pw + 10, btn_y, fw, 34, fav_s, btn_foc && g_st.sel == 1, 0);
                icon_star(g_fb, rx + pw + 18, btn_y + 11, g->favorite ? P->warning : P->text2, g->favorite);
                hit_add(rx + pw + 10, btn_y, fw, 34, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, rx, btn_y, 174, 34, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(rx, btn_y, 174, 34, HIT_DET_PLAY, 0, 0);
                draw_secondary_btn(g_fb, P, rx + 184, btn_y, 114, 34,
                                   g->favorite ? T(STR_REMOVE_FAVORITE) : T(STR_ADD_FAVORITE), btn_foc && g_st.sel == 1, 0);
                hit_add(rx + 184, btn_y, 114, 34, HIT_DET_FAV, 0, 0);
            }
        } else if (has_hero) {
            hero_h = 200;
            int tx0 = 20, tw0 = C_W - 40;
            int t_single = (typo_measure(TYPE_HERO_TITLE, g->title) <= tw0);
            int title_y = t_single ? (hero_y + hero_h - 96) : (hero_y + hero_h - 122);
            draw_role_wrapped(g_fb, tx0, title_y, tw0, 2, g->title, P->text, TYPE_HERO_TITLE, hero_y, hero_y + hero_h - 58);
            draw_role_text(g_fb, tx0, hero_y + hero_h - 65, tw0, sub, P->text2, TYPE_META);
            int btn_y = hero_y + hero_h - 42;
            if (g->available) {
                const char *act = g->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                int pw = typo_measure(TYPE_ACTION, act) + 44; if (pw < 180) pw = 180;
                draw_primary_btn_ex(g_fb, P, tx0, btn_y, pw, 34, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 1);
                hit_add(tx0, btn_y, pw, 34, HIT_DET_PLAY, 0, 0);
                const char *fav_s = g->favorite ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                                : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                draw_secondary_btn(g_fb, P, tx0 + pw + 10, btn_y, 122, 34, fav_s, btn_foc && g_st.sel == 1, 0);
                icon_star(g_fb, tx0 + pw + 18, btn_y + 11, g->favorite ? P->warning : P->text2, g->favorite);
                hit_add(tx0 + pw + 10, btn_y, 122, 34, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, tx0, btn_y, 180, 34, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(tx0, btn_y, 180, 34, HIT_DET_PLAY, 0, 0);
            }
        } else if (has_cov) {
            hero_h = large ? 152 : 140;
            fill_rect(g_fb, 0, hero_y, C_W, hero_h, P->surface);
            fill_rect(g_fb, 0, hero_y, 5, hero_h, (!P->is_hc && ptier >= 2) ? RGB565(214, 158, 36) : platform_accent_color(g->platform, P->is_dark));
            int aw = 102, ah = hero_h - 18;
            art_blit_contained(g_fb, P, cov_slot, 20, hero_y + 9, aw, ah, 1);
            int rx = 20 + aw + 18, rw = C_W - rx - 18;
            int th = draw_role_wrapped(g_fb, rx, hero_y + 10, rw, 2, g->title, P->text, TYPE_HERO_TITLE, hero_y, hero_y + 74);
            draw_role_text(g_fb, rx, hero_y + 14 + th, rw, sub, P->text2, TYPE_META);
            if (!g->available) draw_role_text(g_fb, rx, hero_y + 32 + th, rw, T(STR_NOT_IN_LIBRARY), P->warning, TYPE_META);
            int btn_y = hero_y + hero_h - 42;
            if (g->available) {
                const char *act = g->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                int pw = typo_measure(TYPE_ACTION, act) + 40;
                if (pw < 176) pw = 176; if (pw > rw - 134) pw = rw - 134;
                draw_primary_btn_ex(g_fb, P, rx, btn_y, pw, 34, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 0);
                hit_add(rx, btn_y, pw, 34, HIT_DET_PLAY, 0, 0);
                const char *fav_s = g->favorite ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                                : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                int fw = typo_measure(TYPE_ACTION, fav_s) + 40; if (fw < 114) fw = 114;
                draw_secondary_btn(g_fb, P, rx + pw + 10, btn_y, fw, 34, fav_s, btn_foc && g_st.sel == 1, 0);
                icon_star(g_fb, rx + pw + 18, btn_y + 11, g->favorite ? P->warning : P->text2, g->favorite);
                hit_add(rx + pw + 10, btn_y, fw, 34, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, rx, btn_y, 174, 34, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(rx, btn_y, 174, 34, HIT_DET_PLAY, 0, 0);
                draw_secondary_btn(g_fb, P, rx + 184, btn_y, 114, 34,
                                   g->favorite ? T(STR_REMOVE_FAVORITE) : T(STR_ADD_FAVORITE), btn_foc && g_st.sel == 1, 0);
                hit_add(rx + 184, btn_y, 114, 34, HIT_DET_FAV, 0, 0);
            }
        } else {
            hero_h = large ? 124 : 114;
            fill_rect(g_fb, 0, hero_y, C_W, hero_h, P->surface);
            fill_rect(g_fb, 0, hero_y, 5, hero_h, platform_accent_color(g->platform, P->is_dark));
            int rx = 22, rw = C_W - 44;
            int th = draw_role_wrapped(g_fb, rx, hero_y + 10, rw, 2, g->title, P->text, TYPE_HERO_TITLE, hero_y, hero_y + 66);
            draw_role_text(g_fb, rx, hero_y + 12 + th, rw, sub, P->text2, TYPE_META);
            int btn_y = hero_y + hero_h - 40;
            if (g->available) {
                const char *act = g->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                draw_primary_btn_ex(g_fb, P, rx, btn_y, 176, 32, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 0);
                hit_add(rx, btn_y, 176, 32, HIT_DET_PLAY, 0, 0);
                const char *fav_s = g->favorite ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                                : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                draw_secondary_btn(g_fb, P, rx + 186, btn_y, 122, 32, fav_s, btn_foc && g_st.sel == 1, 0);
                icon_star(g_fb, rx + 194, btn_y + 10, g->favorite ? P->warning : P->text2, g->favorite);
                hit_add(rx + 186, btn_y, 122, 32, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, rx, btn_y, 176, 32, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(rx, btn_y, 176, 32, HIT_DET_PLAY, 0, 0);
                draw_role_text(g_fb, rx + 190, btn_y + 8, rw - 190, T(STR_NOT_IN_LIBRARY), P->warning, TYPE_META);
            }
        }
    }

    /* 3. LIGHTWEIGHT UNDERLINE LOCAL TABS: Sobre | História | Galeria | Opiniões | Relacionados | Mais */
    int ty = hero_y + hero_h;
    fill_rect(g_fb, 0, ty, C_W, 32, P->canvas);
    fill_rect(g_fb, 0, ty + 31, C_W, 1, P->separator);

    char gal_lbl[32];
    if (cg_meta && cg_meta->gallery_count > 0)
        snprintf(gal_lbl, sizeof(gal_lbl), "%s (%d)", T(STR_GALLERY_TAB), (int)cg_meta->gallery_count);
    else
        snprintf(gal_lbl, sizeof(gal_lbl), "%s", T(STR_GALLERY_TAB));

    const char *tab_lbls[6];
    tab_lbls[0] = (g_prefs.language == LANG_PT) ? "Sobre" : "About";
    tab_lbls[1] = T(STR_STORY_TAB);
    tab_lbls[2] = gal_lbl;
    tab_lbls[3] = T(STR_OPINIONS_TAB);
    tab_lbls[4] = (g_prefs.language == LANG_PT) ? "Relacionados" : "Related";
    tab_lbls[5] = (g_prefs.language == LANG_PT) ? "Mais" : "More";

    int tx = 18;
    for (int i = 0; i < 6; i++) {
        int bw = typo_measure(TYPE_ACTION, tab_lbls[i]) + 8;
        int act = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        if (foc) {
            fill_rounded(g_fb, tx - 4, ty + 3, bw + 8, 24, 6, P->raised, 255);
            stroke_rounded(g_fb, tx - 4, ty + 3, bw + 8, 24, 6, 2, P->focus);
        }
        draw_role_text(g_fb, tx + 4, ty + 6, bw, tab_lbls[i], act ? P->text : P->text2, TYPE_ACTION);
        if (act) fill_rounded(g_fb, tx + 2, ty + 28, bw - 4, 3, 1, P->accent, 255);
        hit_add(tx - 4, ty, bw + 10, 32, HIT_DET_TAB, i, 0);
        tx += bw + 12;
    }

    /* 4. BODY AREA */
    int by = ty + 32;
    int bh = C_H - 32 - by;
    int body_foc = (g_st.focus_zone == 3);
    int clip_y0 = by + 6;
    int clip_y1 = by + bh - 6;
    int view_h  = clip_y1 - clip_y0;
    int content_w = C_W - 52;

    if (g_st.sub_tab == 0) {
        /* TAB 0: SOBRE — Hook + Verified Score Pill (if real) + Quick Gallery Strip + Player Opinion Preview + Specs */
        const char *hk  = (g_prefs.language == LANG_PT && g->hook_pt[0]) ? g->hook_pt : g->hook_en;
        const char *pl  = (g_prefs.language == LANG_PT && g->player_pt[0]) ? g->player_pt : g->player_en;
        const char *tr  = (g_prefs.language == LANG_PT && g->trivia_pt[0]) ? g->trivia_pt : g->trivia_en;
        int cy = clip_y0 - g_details_scroll_px;
        int start_y = cy;

        if (hk[0]) {
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, hk, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 10;
        }
        /* Verified score pill strip if real attributed scores exist */
        char sc_b[96];
        if (find_verified_score_badge(g->id, sc_b, sizeof(sc_b))) {
            if (cy + 26 > clip_y0 && cy < clip_y1) {
                int sw = typo_measure(TYPE_META, sc_b) + 22;
                fill_rounded(g_fb, 20, cy, sw, 24, 6, P->raised, 255);
                draw_role_text(g_fb, 30, cy + 3, sw - 16, sc_b, P->positive, TYPE_META);
                hit_add(20, cy, sw, 24, HIT_DET_TAB, 3, 0);
            }
            cy += 32;
        }
        /* Inline verified screenshots preview strip (up to 3 clickable thumbs!) */
        if (cg_meta && cg_meta->gallery_count > 0) {
            int gcnt = (cg_meta->gallery_count > 3) ? 3 : (int)cg_meta->gallery_count;
            int thumb_h = 84, gap = 10;
            int thumb_w = (content_w - gap * 2) / 3;
            if (cy + thumb_h > clip_y0 && cy < clip_y1) {
                for (int i = 0; i < gcnt; i++) {
                    const CdbGalleryItem *gi = &g_cdb.gallery[cg_meta->gallery_start + i];
                    int gx = 20 + i * (thumb_w + gap);
                    draw_art_frame(g_fb, P, cdb_str(gi->path_str), g->title, g->platform, gx, cy, thumb_w, thumb_h, 1, 0);
                    hit_add(gx, cy, thumb_w, thumb_h, HIT_DET_GALLERY_IMG, i, 0);
                }
            }
            cy += thumb_h + 12;
        }
        if (pl[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_PLAYER_PERSPECTIVES), P->warning, 62, clip_y0, clip_y1);
            cy += 2;
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, pl, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 10;
        }
        if (tr[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_DID_YOU_KNOW), P->accent, 62, clip_y0, clip_y1);
            cy += 2;
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, tr, P->text2, TYPE_BODY, clip_y0, clip_y1);
            cy += 10;
        }
        /* Technical Specs & Sources */
        char spec[380] = "", loc_dates[96] = "";
        i18n_localize_dates(g->release_date, loc_dates, sizeof(loc_dates));
        snprintf(spec, sizeof(spec), "%s%s%s%s%s%s%s",
                 g->dev[0] ? (g_prefs.language == LANG_PT ? "Estúdio: " : "Developer: ") : "", g->dev,
                 g->pub[0] ? (g_prefs.language == LANG_PT ? "  ·  Editora: " : "  ·  Publisher: ") : "", g->pub,
                 (g->dev[0] || g->pub[0]) ? "\n" : "",
                 g->genre[0] ? g->genre : "",
                 (cg_meta && (cg_meta->flags & CDB_FLAG_2P_COUCH)) ? "  ·  2P / TV" : "");
        if (loc_dates[0]) {
            strncat(spec, "\n", sizeof(spec) - strlen(spec) - 1);
            strncat(spec, T(STR_RELEASE_DATES), sizeof(spec) - strlen(spec) - 1);
            strncat(spec, ": ", sizeof(spec) - strlen(spec) - 1);
            strncat(spec, loc_dates, sizeof(spec) - strlen(spec) - 1);
        }
        if (g->sources[0]) {
            strncat(spec, "\n", sizeof(spec) - strlen(spec) - 1);
            strncat(spec, T(STR_SOURCES), sizeof(spec) - strlen(spec) - 1);
            strncat(spec, ": ", sizeof(spec) - strlen(spec) - 1);
            strncat(spec, g->sources, sizeof(spec) - strlen(spec) - 1);
        }
        if (spec[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_GAME_SPEC), P->text2, 58, clip_y0, clip_y1);
            cy += 2;
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, spec, P->text2, TYPE_META, clip_y0, clip_y1);
        }
        int total_h = cy - start_y + 8;
        g_details_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
        if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
        draw_scrollbar(g_fb, P, C_W - 14, clip_y0, view_h, g_details_scroll_px, total_h, view_h);

    } else if (g_st.sub_tab == 1) {
        /* TAB 1: HISTÓRIA — IMMEDIATE FULL SCROLLABLE STRUCTURED READING (ZERO 4-line stub! ZERO empty void!) */
        int cy = clip_y0 - g_details_scroll_px;
        int start_y = cy;

        const char *lst = NULL;
        if (cg_meta) {
            lst = (g_prefs.language == LANG_PT && cg_meta->long_story_pt_str) ? cdb_str(cg_meta->long_story_pt_str)
                : (cg_meta->long_story_en_str ? cdb_str(cg_meta->long_story_en_str) : NULL);
        }
        const char *st = (lst && lst[0]) ? lst
                       : ((g_prefs.language == LANG_PT && g->story_pt[0]) ? g->story_pt : g->story_en);

        if (st && st[0]) {
            cy += draw_structured_story(g_fb, P, 20, cy, content_w, st, clip_y0, clip_y1);
        } else {
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, T(STR_NO_HISTORY_YET), P->text2, TYPE_BODY, clip_y0, clip_y1);
            cy += 12;
        }

        /* Inline contextual gameplay image inside the story flow (if available) */
        if (cg_meta && cg_meta->gallery_count > 0) {
            const CdbGalleryItem *img = &g_cdb.gallery[cg_meta->gallery_start];
            int iw = 240, ih = 136;
            if (cy + ih + 22 > clip_y0 && cy < clip_y1) {
                draw_art_frame(g_fb, P, cdb_str(img->path_str), g->title, g->platform, 20, cy, iw, ih, 1, 0);
                hit_add(20, cy, iw, ih, HIT_DET_GALLERY_IMG, 0, 0);
                const char *cap = (g_prefs.language == LANG_PT) ? cdb_str(img->caption_pt_str) : cdb_str(img->caption_en_str);
                draw_role_wrapped(g_fb, 20 + iw + 14, cy + 6, content_w - iw - 14, 3, cap, P->text, TYPE_META, clip_y0, clip_y1);
                draw_role_wrapped(g_fb, 20 + iw + 14, cy + 56, content_w - iw - 14, 2, cdb_str(img->source_str), P->text2, TYPE_BADGE, clip_y0, clip_y1);
            }
            cy += ih + 14;
        }

        const char *rec = (g_prefs.language == LANG_PT && g->reception_pt[0]) ? g->reception_pt : g->reception_en;
        const char *pl  = (g_prefs.language == LANG_PT && g->player_pt[0]) ? g->player_pt : g->player_en;
        if (rec[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_PERIOD_RECEPTION), P->positive, 62, clip_y0, clip_y1);
            cy += 2;
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, rec, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 10;
        }
        if (pl[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_PLAYER_PERSPECTIVES), P->warning, 62, clip_y0, clip_y1);
            cy += 2;
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, pl, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 10;
        }
        if (g->sources[0]) {
            char src[220];
            snprintf(src, sizeof(src), "%s: %s", T(STR_SOURCES), g->sources);
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, src, P->text2, TYPE_META, clip_y0, clip_y1);
            cy += 8;
        }

        int total_h = cy - start_y + 8;
        g_details_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
        if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
        draw_scrollbar(g_fb, P, C_W - 14, clip_y0, view_h, g_details_scroll_px, total_h, view_h);

    } else if (g_st.sub_tab == 2) {
        /* TAB 2: GALERIA — 2x2 Verified Distinct Image Grid + Full-Screen Lightbox Trigger! */
        int gcnt = cg_meta ? (int)cg_meta->gallery_count : 0;
        if (gcnt == 0) {
            draw_role_wrapped(g_fb, 20, clip_y0 + 16, content_w, 3, T(STR_NO_GALLERY_YET), P->text2, TYPE_BODY, clip_y0, clip_y1);
            const char *note = (g_prefs.language == LANG_PT)
                ? "Execute prepare_gallery_media.py no R36HD Studio para baixar capturas verificadas de gameplay e tela de título."
                : "Run prepare_gallery_media.py in R36HD Studio to archive verified gameplay and title screenshots.";
            draw_role_wrapped(g_fb, 20, clip_y0 + 52, content_w, 3, note, P->text2, TYPE_META, clip_y0, clip_y1);
        } else {
            if (g_st.scroll >= gcnt) g_st.scroll = gcnt - 1;
            if (g_st.scroll < 0) g_st.scroll = 0;
            int cols = 2, gap = 12;
            int cw = (C_W - 40 - gap) / cols;
            int ch = (view_h - gap - 28) / 2;
            if (ch < 108) ch = 108;
            for (int i = 0; i < gcnt && i < 4; i++) {
                const CdbGalleryItem *it = &g_cdb.gallery[cg_meta->gallery_start + i];
                int r = i / 2, c = i % 2;
                int gx = 20 + c * (cw + gap);
                int gy = clip_y0 + r * (ch + gap);
                int foc = body_foc && (g_st.scroll == i);
                draw_card(g_fb, P, gx, gy, cw, ch, 10, foc);
                if (foc) draw_focus_ring(g_fb, P, gx, gy, cw, ch, 10, 0);
                draw_art_frame(g_fb, P, cdb_str(it->path_str), g->title, g->platform,
                               gx + 8, gy + 8, cw - 16, ch - 42, 1, 0);
                const char *cap = (g_prefs.language == LANG_PT) ? cdb_str(it->caption_pt_str) : cdb_str(it->caption_en_str);
                draw_role_text(g_fb, gx + 10, gy + ch - 30, cw - 86, cap, P->text, TYPE_META);
                draw_role_text(g_fb, gx + cw - 74, gy + ch - 29, 66, gallery_kind_label(it->kind), P->accent, TYPE_BADGE);
                hit_add(gx, gy, cw, ch, HIT_DET_GALLERY_IMG, i, 0);
            }
            /* Bottom provenance line for focused gallery item */
            const CdbGalleryItem *cur_it = &g_cdb.gallery[cg_meta->gallery_start + g_st.scroll];
            char prov[160];
            snprintf(prov, sizeof(prov), "%d / %d  ·  %s", g_st.scroll + 1, gcnt, cdb_str(cur_it->source_str));
            draw_role_text(g_fb, 20, clip_y1 - 20, content_w, prov, P->text2, TYPE_META);
        }

    } else if (g_st.sub_tab == 3) {
        /* TAB 3: OPINIÕES — Attributed Critic & Player Scores + Multi-Perspective Commentary! */
        int ocnt = cg_meta ? (int)cg_meta->opinion_count : 0;
        int cy = clip_y0 - g_details_scroll_px;
        int start_y = cy;

        if (ocnt == 0) {
            draw_role_wrapped(g_fb, 20, clip_y0 + 16, content_w, 3, T(STR_NO_OPINIONS_YET), P->text2, TYPE_BODY, clip_y0, clip_y1);
        } else {
            for (int i = 0; i < ocnt; i++) {
                const CdbOpinion *op = &g_cdb.opinions[cg_meta->opinion_start + i];
                const char *src  = cdb_str(op->source_str);
                const char *sc   = cdb_str(op->score_str);
                const char *ed   = cdb_str(op->edition_str);
                const char *txt  = (g_prefs.language == LANG_PT && op->text_pt_str)
                                 ? cdb_str(op->text_pt_str) : cdb_str(op->text_en_str);
                uint16_t kcol = (op->kind == CDB_OP_CRITIC_SCORE || op->kind == CDB_OP_PERIOD) ? P->positive
                              : (op->kind == CDB_OP_PLAYER_SCORE || op->kind == CDB_OP_PLAYER_VIEW) ? P->warning
                              : P->accent;

                /* Header strip: Kind · Source · Year + Score Pill if present */
                char hdr[140];
                if (op->year > 0) snprintf(hdr, sizeof(hdr), "%s  ·  %s (%d)", opinion_kind_label(op->kind), src, op->year);
                else              snprintf(hdr, sizeof(hdr), "%s  ·  %s", opinion_kind_label(op->kind), src);

                if (cy + 24 > clip_y0 && cy < clip_y1) {
                    draw_role_text(g_fb, 20, cy, content_w - (sc[0] ? 110 : 0), hdr, kcol, TYPE_ACTION);
                    if (sc[0]) {
                        int sw = typo_measure(TYPE_ACTION, sc) + 18;
                        fill_rounded(g_fb, 20 + content_w - sw, cy - 2, sw, 22, 6, kcol, 255);
                        draw_role_text(g_fb, 20 + content_w - sw + 9, cy, sw - 14, sc, P->on_accent, TYPE_ACTION);
                    }
                }
                cy += 23;
                if (ed[0]) {
                    if (cy + 18 > clip_y0 && cy < clip_y1)
                        draw_role_text(g_fb, 20, cy, content_w, ed, P->text2, TYPE_BADGE);
                    cy += 18;
                }
                if (txt[0]) {
                    cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, txt, P->text, TYPE_BODY, clip_y0, clip_y1);
                }
                if (cy + 8 > clip_y0 && cy < clip_y1)
                    fill_rect(g_fb, 20, cy + 4, content_w, 1, P->separator);
                cy += 14;
            }
        }
        int total_h = cy - start_y + 8;
        g_details_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
        if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
        draw_scrollbar(g_fb, P, C_W - 14, clip_y0, view_h, g_details_scroll_px, total_h, view_h);

    } else if (g_st.sub_tab == 4) {
        /* TAB 4: RELACIONADOS — Direct "Discover <Series>" Banner + Cover-Led Related Games! */
        int top_y = clip_y0;
        if (ser_idx >= 0) {
            const SeriesBucket *sb = &g_series_list[ser_idx];
            char sbtn[96];
            snprintf(sbtn, sizeof(sbtn), "%s: %s (%d)",
                     T(STR_DISCOVER_SERIES),
                     sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en) : sb->name,
                     sb->count);
            int sfoc = body_foc && (g_st.scroll == 0);
            uint16_t sbg = (!P->is_hc && sb->theme) ? sb->theme->surface : P->raised;
            uint16_t sfg = (!P->is_hc && sb->theme) ? sb->theme->text : P->text;
            uint16_t sac = (!P->is_hc && sb->theme) ? sb->theme->accent : P->accent;
            fill_rounded(g_fb, 20, top_y, C_W - 44, 34, 8, sbg, 255);
            fill_rounded(g_fb, 20, top_y, 5, 34, 2, sac, 255);
            if (sfoc) draw_focus_ring(g_fb, P, 20, top_y, C_W - 44, 34, 8, 0);
            draw_role_text(g_fb, 34, top_y + 7, C_W - 100, sbtn, sfg, TYPE_ACTION);
            hit_add(20, top_y, C_W - 44, 34, HIT_DET_SERIES, ser_idx, 0);
            top_y += 42;
        }

        int rel_idx[12], rel_type[12], rcnt = 0;
        const char *rel_reason[12];
        if (cg_meta && cg_meta->edge_count > 0) {
            for (uint16_t e = 0; e < cg_meta->edge_count && rcnt < 12; e++) {
                const CdbEdge *ed = &g_cdb.edges[cg_meta->edge_start + e];
                int gi = db_find_by_id(cdb_str(ed->target_id_str));
                if (gi >= 0) {
                    rel_idx[rcnt] = gi;
                    rel_type[rcnt] = ed->edge_type;
                    rel_reason[rcnt] = (g_prefs.language == LANG_PT && ed->reason_pt_str)
                                     ? cdb_str(ed->reason_pt_str) : cdb_str(ed->reason_en_str);
                    rcnt++;
                }
            }
        }
        int total_rows = rcnt + (ser_idx >= 0 ? 1 : 0);
        if (total_rows == 0) {
            draw_role_text(g_fb, 20, top_y + 10, content_w, T(STR_NO_HISTORY_YET), P->text2, TYPE_BODY);
        } else {
            int row_h = 46;
            int list_h = clip_y1 - top_y;
            int vis = list_h / (row_h + 4); if (vis < 1) vis = 1;
            int rel_sel = (ser_idx >= 0) ? (g_st.scroll - 1) : g_st.scroll;
            if (rel_sel < 0) rel_sel = 0;
            int first = (rel_sel >= vis) ? rel_sel - vis + 1 : 0;
            for (int i = 0; i < vis && first + i < rcnt; i++) {
                int idx = first + i;
                const CuratorGame *rg = &g_games[rel_idx[idx]];
                int ry = top_y + i * (row_h + 4);
                int f = body_foc && (g_st.scroll == idx + (ser_idx >= 0 ? 1 : 0));
                fill_rounded(g_fb, 20, ry, C_W - 44, row_h, 8, f ? P->raised : P->surface, 255);
                if (f) draw_focus_ring(g_fb, P, 20, ry, C_W - 44, row_h, 8, 0);
                draw_art_frame(g_fb, P, db_game_active_cover(rg), rg->title, rg->platform, 26, ry + 5, 36, 36, 1, 1);
                const char *tag = (rel_type[idx] == CDB_EDGE_SERIES) ? T(STR_IN_THIS_SERIES) : T(STR_IF_YOU_LIKED);
                uint16_t tcol = (rel_type[idx] == CDB_EDGE_SERIES) ? P->accent : P->positive;
                draw_role_text(g_fb, 70, ry + 5, 310, rg->title, P->text, TYPE_ACTION);
                draw_role_text(g_fb, C_W - 196, ry + 6, 162, tag, tcol, TYPE_BADGE);
                draw_role_text(g_fb, 70, ry + 24, C_W - 108, rel_reason[idx], P->text2, TYPE_META);
                hit_add(20, ry, C_W - 44, row_h, HIT_DET_REL_ROW, rel_idx[idx], 0);
            }
        }

    } else {
        /* TAB 5: MAIS — Personal Status, 5-Star Rating, Edition Switcher + Codes & Medals summary */
        const StrId st_names[4] = { STR_STATUS_NONE, STR_WANT_TO_PLAY, STR_PLAYING, STR_FINISHED };
        int stars = je ? (int)je->stars : 0;
        int launches = je ? (int)je->launches : 0;
        char rows[4][128];
        snprintf(rows[0], sizeof(rows[0]), "%s:  %s",
                 g_prefs.language == LANG_PT ? "Status pessoal" : "Personal status", T(st_names[g->status & 3]));
        snprintf(rows[1], sizeof(rows[1]), "%s:  %d / 5", T(STR_YOUR_RATING), stars);
        snprintf(rows[2], sizeof(rows[2]), "%s:  %s", T(STR_EDITION_ACTIVE),
                 g->available ? db_game_active_edition(g) : T(STR_NOT_IN_LIBRARY));
        snprintf(rows[3], sizeof(rows[3]), "%s: %d  ·  %s: %d",
                 T(STR_SESSIONS), launches,
                 T(STR_TROPHIES_TAB), cg_meta ? (int)cg_meta->ach_count : 0);

        for (int i = 0; i < 4; i++) {
            int ry = clip_y0 + i * 36;
            int f = body_foc && (g_st.scroll == i);
            fill_rounded(g_fb, 20, ry, C_W - 40, 32, 8, f ? P->raised : P->surface, 255);
            if (f) draw_focus_ring(g_fb, P, 20, ry, C_W - 40, 32, 8, 0);
            draw_role_text(g_fb, 34, ry + 6, C_W - 180, rows[i], P->text, TYPE_ACTION);
            if (i == 1) {
                for (int s = 0; s < 5; s++)
                    icon_star(g_fb, C_W - 118 + s * 16, ry + 9, s < stars ? P->warning : P->separator, s < stars);
            }
            hit_add(20, ry, C_W - 40, 32, HIT_DET_MORE_ROW, i, 0);
        }
        /* Show Pocket Codes/Cheats underneath if this game has guides */
        if (cg_meta && cg_meta->guide_count > 0) {
            const CdbGuide *gu = &g_cdb.guides[cg_meta->guide_start];
            const char *gt = (g_prefs.language == LANG_PT && gu->title_pt_str) ? cdb_str(gu->title_pt_str) : cdb_str(gu->title_en_str);
            const char *gb = (g_prefs.language == LANG_PT && gu->body_pt_str)  ? cdb_str(gu->body_pt_str)  : cdb_str(gu->body_en_str);
            int gy = clip_y0 + 152;
            draw_role_text(g_fb, 20, gy, content_w, gt, P->accent, TYPE_ACTION);
            draw_role_wrapped(g_fb, 20, gy + 22, content_w, 5, gb, P->text, TYPE_META, gy + 20, clip_y1);
        }
    }

    /* Footer */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_CONFIRM));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", g_prefs.language == LANG_PT ? "Abas" : "Tabs");
        if (g_st.sub_tab == 0 || g_st.sub_tab == 1 || g_st.sub_tab == 3)
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "D-Pad", T(STR_SCROLL_HINT));
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

/* ---- FULL-SCREEN GALLERY LIGHTBOX OVERLAY (<- / -> prev/next, counter, caption, provenance!) ---- */
static void render_lightbox(const CuratorPalette *P) {
    if (!g_lightbox_open || g_lightbox_gi < 0 || g_lightbox_gi >= g_game_count) return;
    const CuratorGame *g = &g_games[g_lightbox_gi];
    const CdbGame *cg = cdb_find_game(g->id);
    if (!cg || cg->gallery_count == 0) { g_lightbox_open = 0; return; }
    if (g_lightbox_idx >= (int)cg->gallery_count) g_lightbox_idx = (int)cg->gallery_count - 1;
    const CdbGalleryItem *it = &g_cdb.gallery[cg->gallery_start + g_lightbox_idx];

    fill_rect(g_fb, 0, 0, C_W, C_H, RGB565(10, 12, 16));
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    /* Top bar: Title + Counter ("2 / 4") */
    fill_rect(g_fb, 0, 0, C_W, 36, RGB565(18, 22, 30));
    draw_role_text(g_fb, 18, 8, C_W - 140, g->title, RGB565(242, 245, 250), TYPE_ACTION);
    char cnt[32];
    snprintf(cnt, sizeof(cnt), "%d / %d  ·  %s", g_lightbox_idx + 1, (int)cg->gallery_count, gallery_kind_label(it->kind));
    uint16_t lb_acc = RGB565(112, 215, 199);
    int cw = typo_measure(TYPE_META, cnt);
    draw_role_text(g_fb, C_W - 18 - cw, 9, cw + 4, cnt, lb_acc, TYPE_META);

    /* Center image frame (580 x 356) */
    GalleryViewSlot *gs = gallery_get_slot(cdb_str(it->path_str));
    if (gs && gs->err == 0 && gs->rgb565) {
        gallery_blit_contained(g_fb, P, gs, 30, 44, C_W - 60, 354);
    } else {
        const char *msg = (gs && gs->err == 1)
            ? (g_prefs.language == LANG_PT ? "Arquivo de imagem ausente no cartão SD." : "Image file missing on SD card.")
            : (g_prefs.language == LANG_PT ? "Falha ao carregar imagem." : "Failed to decode image.");
        draw_role_text(g_fb, 60, 210, C_W - 120, msg, P->warning, TYPE_BODY);
    }

    /* Clickable Left/Right arrows when multiple images exist */
    if (cg->gallery_count > 1) {
        fill_rounded(g_fb, 8, 200, 28, 44, 6, RGB565(28, 34, 46), 220);
        draw_role_text(g_fb, 17, 212, 16, "<", RGB565(242, 245, 250), TYPE_ACTION);
        hit_add(4, 180, 44, 84, HIT_LIGHTBOX_NAV, -1, 0);

        fill_rounded(g_fb, C_W - 36, 200, 28, 44, 6, RGB565(28, 34, 46), 220);
        draw_role_text(g_fb, C_W - 26, 212, 16, ">", RGB565(242, 245, 250), TYPE_ACTION);
        hit_add(C_W - 48, 180, 44, 84, HIT_LIGHTBOX_NAV, 1, 0);
    }

    /* Bottom Caption + Source Provenance bar */
    fill_rect(g_fb, 0, C_H - 72, C_W, 72, RGB565(18, 22, 30));
    fill_rect(g_fb, 0, C_H - 72, C_W, 1, RGB565(48, 56, 72));
    const char *cap = (g_prefs.language == LANG_PT) ? cdb_str(it->caption_pt_str) : cdb_str(it->caption_en_str);
    draw_role_text(g_fb, 18, C_H - 64, C_W - 36, cap, RGB565(242, 245, 250), TYPE_ACTION);
    draw_role_text(g_fb, 18, C_H - 42, C_W - 220, cdb_str(it->source_str), RGB565(176, 188, 206), TYPE_META);
    char hints[64];
    snprintf(hints, sizeof(hints), "←/→  ·  %s: %s", glyph_back(), T(STR_BACK));
    int hw = typo_measure(TYPE_META, hints);
    draw_role_text(g_fb, C_W - 18 - hw, C_H - 42, hw + 4, hints, lb_acc, TYPE_META);
}

#endif /* CURATOR_V4_DETAILS_H */
