/*
 * curator_v5_details.h — Game Detail Page: On-Demand Dossier + Virtualized Typed-Block History
 * + Verified Multi-State Gallery & Lightbox + Honest Attributed Opinions (Curator OS v5.0)
 *
 * Implements Requirements #4, #5, #6, #7, #10, #11, #12:
 *   - Lazy loads ONLY the active game's dossier from curator_store.cdb3 (0.50 MiB LRU)
 *   - Uses cached virtualized `curator_layout.h` for History (ZERO per-frame measuring,
 *     ZERO 1,023-byte limit, 100% UTF-8 safe, anchor restoration across Search/Lang/LargeText!)
 *   - Honest opinion attribution (separating Critic Score, Player Score, Period Reception,
 *     Retrospective, Attributed Player & Undated Editorial Note — ZERO fake 2024!)
 *   - Honest Gallery states (Available / Unresearched / None Verified / File Missing)
 *   - ZERO file I/O inside render_details() or render_lightbox()!
 */
#ifndef CURATOR_V5_DETAILS_H
#define CURATOR_V5_DETAILS_H

static int g_lightbox_open = 0;
static int g_lightbox_gi   = -1;
static int g_lightbox_idx  = 0;
static int g_det_about_sel = -1; /* -1 = body scroll default, 0 = Version Explorer, 1 = Secrets, 2 = Studio, 3 = Creator */

typedef enum {
    DET_MORE_SAVESTATE = 0,
    DET_MORE_CORE,
    DET_MORE_RA,           /* RetroAchievements compatibility, core switch & Original/PT-BR notice */
    DET_MORE_FILTER,
    DET_MORE_ASPECT,
    DET_MORE_STATUS,
    DET_MORE_RATING,
    DET_MORE_VERSION_EXP,  /* Row 6: Active Edition / Version Explorer */
    DET_MORE_SHELF,
    DET_MORE_JOURNAL_NOTE, /* Hook for M4 Journal Note editor */
    DET_MORE_SECRETS,      /* Conditional: ONLY when csp_secrets_count(id) > 0 */
    DET_MORE_HIDE,
    DET_MORE_COUCH_ORACLE  /* On-device PLE TinyLM Pitch + Offline Vector Console Swap & Mashup */
} DetMoreRowKind;

#define DET_MORE_MAX 14

static int det_build_more_rows(int gi, DetMoreRowKind *out_kinds, int max_rows) {
    if (!out_kinds || max_rows <= 0) return 0;
    int cnt = 0;
    if (cnt < max_rows) out_kinds[cnt++] = DET_MORE_SAVESTATE;
    if (cnt < max_rows) out_kinds[cnt++] = DET_MORE_CORE;
    if (cnt < max_rows) out_kinds[cnt++] = DET_MORE_FILTER;
    if (cnt < max_rows) out_kinds[cnt++] = DET_MORE_ASPECT;
    if (cnt < max_rows) out_kinds[cnt++] = DET_MORE_STATUS;
    if (cnt < max_rows) out_kinds[cnt++] = DET_MORE_RATING;
    if (cnt < max_rows) out_kinds[cnt++] = DET_MORE_VERSION_EXP; /* Row 6 */
    if (cnt < max_rows) out_kinds[cnt++] = DET_MORE_SHELF;
    if (cnt < max_rows) out_kinds[cnt++] = DET_MORE_JOURNAL_NOTE; /* Row 8 */
    if (gi >= 0 && gi < gm_count() && csp_secrets_count(gm_id(gi)) > 0 && cnt < max_rows)
        out_kinds[cnt++] = DET_MORE_SECRETS; /* Row 9 when present */
    if (cnt < max_rows) out_kinds[cnt++] = DET_MORE_HIDE;
    if (g_prefs.ra_enabled && gi >= 0 && gi < gm_count() && ra_lookup_game(gi) != NULL && cnt < max_rows)
        out_kinds[cnt++] = DET_MORE_RA;
    if (cnt < max_rows)
        out_kinds[cnt++] = DET_MORE_COUCH_ORACLE;
    return cnt;
}

static void open_gallery_lightbox(int gi, int idx) {
    if (gi < 0 || gi >= gm_count()) return;
    const Cdb3Dossier *d = cdb3_get_dossier(gi);
    if (!d || d->gallery_cnt == 0) return;
    if (idx < 0) idx = 0;
    if (idx >= (int)d->gallery_cnt) idx = (int)d->gallery_cnt - 1;
    g_lightbox_gi   = gi;
    g_lightbox_idx  = idx;
    g_lightbox_open = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static const char *gallery_kind_label(uint8_t kind) {
    if (g_prefs.language == LANG_PT) {
        if (kind == 2) return "Tela de título";
        if (kind == 3) return "Cena / Menu";
        if (kind == 4) return "Documento histórico";
        if (kind == 5) return "Arte promocional";
        return "Gameplay";
    }
    if (kind == 2) return "Title screen";
    if (kind == 3) return "Scene / Menu";
    if (kind == 4) return "Historical artifact";
    if (kind == 5) return "Promo artwork";
    return "Gameplay";
}

static const char *opinion_kind_label(uint8_t kind) {
    if (kind == C3OP_CRITIC_SCORE)      return T(STR_CRITIC_SCORE);
    if (kind == C3OP_PLAYER_SCORE)      return T(STR_PLAYER_SCORE);
    if (kind == C3OP_RETROSPECTIVE)     return T(STR_RETROSPECTIVE);
    if (kind == C3OP_ATTRIBUTED_PLAYER) return T(STR_PLAYER_PERSPECTIVES);
    if (kind == C3OP_EDITORIAL_NOTE)    return g_prefs.language == LANG_PT ? "Nota editorial" : "Editorial note";
    return T(STR_PERIOD_RECEPTION);
}

static void render_details(const CuratorPalette *P) {
    int gi = g_st.param;
    if (gi < 0 || gi >= gm_count()) return;
    const Cdb3Dossier *d = cdb3_render_dossier(gi, 0);
    const JournalEntry *je = journal_get(gm_id(gi), 0);
    int large = g_prefs.text_large;

    /* 1. Compact Contextual Header (y = 0..31) */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    char ctx_hdr[120];
    snprintf(ctx_hdr, sizeof(ctx_hdr), "< %s", gm_plat_name(gi));
    draw_role_text(g_fb, 16, 7, 240, ctx_hdr, P->text2, TYPE_META);
    hit_add(0, 0, 240, 32, HIT_DET_BACK, 0, 0);

    struct tm tmv;
    char clk[16];
    if (curator_clock_is_valid(&tmv)) snprintf(clk, sizeof(clk), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    else snprintf(clk, sizeof(clk), "--:--");
    int clkw = typo_measure(TYPE_META, clk);
    draw_role_text(g_fb, C_W - 16 - clkw, 7, clkw + 4, clk, P->text2, TYPE_META);

    int ser_idx = find_series_for_game(gi);
    int ptier = game_prestige_tier(gi);
    const char *ser_top = gm_series(gi);
    int right_edge = C_W - 26 - clkw;
    if (ptier > 0) {
        int bw_est = (ptier >= 2) ? 108 : 88;
        draw_classic_badge(g_fb, P, right_edge - bw_est, 6, ptier >= 2);
        right_edge -= (bw_est + 10);
    }
    if (ser_top[0] && strcasecmp(ser_top, gm_title(gi)) != 0) {
        int sw = typo_measure(TYPE_META, ser_top);
        if (sw < 190 && right_edge - sw > 170) {
            int sx = right_edge - sw;
            draw_role_text(g_fb, sx, 7, sw + 4, ser_top, P->accent, TYPE_META);
            if (ser_idx >= 0) hit_add(sx - 4, 0, sw + 10, 32, HIT_DET_SERIES, ser_idx, 0);
        }
    }

    /* 2. ADAPTIVE HEADER (y = 32..hero_bottom) */
    int hero_y = 32, hero_h = 0;
    int btn_foc = (g_st.focus_zone == 1);
    const char *dev = d ? c3_dstr(d, d->dev_off) : gm_dev(gi);
    int yr = gm_year(gi);
    char sub[128];
    if (yr > 0 && dev[0])      snprintf(sub, sizeof(sub), "%d  ·  %s  ·  %s", yr, gm_plat_name(gi), dev);
    else if (dev[0])           snprintf(sub, sizeof(sub), "%s  ·  %s", gm_plat_name(gi), dev);
    else if (yr > 0)           snprintf(sub, sizeof(sub), "%d  ·  %s", yr, gm_plat_name(gi));
    else                       snprintf(sub, sizeof(sub), "%s", gm_plat_name(gi));

    char cov_path[160];
    gm_art_path(gi, RES_VAR_CARD, cov_path, sizeof(cov_path));
    const ResImgSlot *cov_slot = NULL;
    int cov_st = cov_path[0] ? res_art_query(cov_path, RES_VAR_CARD, 0, &cov_slot) : RES_ST_MISSING;
    int cov_box = gm_has_cover(gi);   /* box art: drawn crisp (no fractional resample) */
    if (cov_st == RES_ST_MISSING && gm_gal_count(gi) > 0) {
        gm_gameplay_path(gi, 0, cov_path, sizeof(cov_path));
        cov_st = cov_path[0] ? res_art_query(cov_path, RES_VAR_CARD, 0, &cov_slot) : RES_ST_MISSING;
        cov_box = 0;
    }
    int has_cov = (cov_st == RES_ST_READY && cov_slot != NULL);
    int avail = gm_avail(gi);
    int fav = gm_fav(gi);

    if (g_st.sub_tab != 0) {
        /* Compact 46px contextual reading/browsing header on secondary tabs (reclaims reading height!) */
        hero_h = 46;
        fill_rect(g_fb, 0, hero_y, C_W, hero_h, P->surface);
        fill_rect(g_fb, 0, hero_y, 4, hero_h, (!P->is_hc && ptier >= 2) ? RGB565(214, 158, 36) : platform_accent_color(gm_plat_id(gi), P->is_dark));
        int tx0 = 16;
        if (has_cov) { res_blit_contained(g_fb, P, cov_slot, 14, hero_y + 5, 36, 36, 0); tx0 = 58; }
        draw_role_text(g_fb, tx0, hero_y + 4, C_W - tx0 - 126, gm_title(gi), P->text, TYPE_ACTION);
        draw_role_text(g_fb, tx0, hero_y + 24, C_W - tx0 - 126, sub, P->text2, TYPE_BADGE);
        if (avail) {
            const char *act = (g_prefs.emu_autosave && g_det_save_info.has_autosave) ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
            draw_primary_btn_ex(g_fb, P, C_W - 114, hero_y + 8, 98, 30, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 0);
            hit_add(C_W - 114, hero_y + 8, 98, 30, HIT_DET_PLAY, 0, 0);
        }
    } else {
        int has_hero = draw_game_stage_backdrop(g_fb, P, gi, 0, hero_y, C_W, 200, 0);
        if (!has_hero) has_hero = draw_game_hero_banner(g_fb, P, gi, hero_y, 200);
        if (has_hero && has_cov) {
            hero_h = 200;
            /* draw_game_stage_backdrop blends bottom into P->canvas, so P->text/P->text2 guarantee high contrast in Day & Night! */
            uint16_t h_title = P->text;
            uint16_t h_sub   = P->text2;
            int cov_w = 108, cov_h = 108;
            int cov_x = 18, cov_y = hero_y + hero_h - cov_h - 10;
            fill_rounded(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, 6, P->surface, 200);
            res_blit_contained_ex(g_fb, P, cov_slot, cov_x, cov_y, cov_w, cov_h, 1, cov_box);
            int rx = 18 + cov_w + 16, rw = C_W - rx - 18;
            int t_single = (typo_measure(TYPE_HERO_TITLE, gm_title(gi)) <= rw);
            int title_y = t_single ? (hero_y + hero_h - 96) : (hero_y + hero_h - 122);
            draw_role_wrapped(g_fb, rx, title_y, rw, 2, gm_title(gi), h_title, TYPE_HERO_TITLE, hero_y, hero_y + hero_h - 58);
            draw_role_text(g_fb, rx, hero_y + hero_h - 65, rw - 80, sub, h_sub, TYPE_META);
            if (je && je->stars > 0) {
                for (int s = 0; s < 5; s++)
                    icon_star(g_fb, C_W - 90 + s * 14, hero_y + hero_h - 63, s < je->stars ? P->warning : P->separator, s < je->stars);
            }
            int btn_y = hero_y + hero_h - 42;
            if (avail) {
                const char *act = (g_prefs.emu_autosave && g_det_save_info.has_autosave) ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                int pw = typo_measure(TYPE_ACTION, act) + 44;
                if (pw < 176) pw = 176; if (pw > 236) pw = 236;
                draw_primary_btn_ex(g_fb, P, rx, btn_y, pw, 34, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 1);
                hit_add(rx, btn_y, pw, 34, HIT_DET_PLAY, 0, 0);
                const char *fav_s = fav ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                        : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                int fw = typo_measure(TYPE_ACTION, fav_s) + 40; if (fw < 114) fw = 114;
                draw_secondary_btn(g_fb, P, rx + pw + 10, btn_y, fw, 34, fav_s, btn_foc && g_st.sel == 1, 0);
                hit_add(rx + pw + 10, btn_y, fw, 34, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, rx, btn_y, 174, 34, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(rx, btn_y, 174, 34, HIT_DET_PLAY, 0, 0);
            }
        } else if (has_cov || cov_st == RES_ST_PENDING) {
            hero_h = large ? 156 : 144;
            draw_atmos_stage(g_fb, P, 0, hero_y, C_W, hero_h, platform_accent_color(gm_plat_id(gi), P->is_dark));
            int aw = 106, ah = hero_h - 18;
            if (has_cov) res_blit_contained_ex(g_fb, P, cov_slot, 20, hero_y + 9, aw, ah, 1, cov_box);
            else         fill_rounded(g_fb, 20, hero_y + 9, aw, ah, 8, P->raised, 255);
            int rx = 20 + aw + 18, rw = C_W - rx - 18;
            int th = draw_role_wrapped(g_fb, rx, hero_y + 10, rw, 2, gm_title(gi), P->text, TYPE_HERO_TITLE, hero_y, hero_y + 74);
            draw_role_text(g_fb, rx, hero_y + 14 + th, rw, sub, P->text2, TYPE_META);
            int btn_y = hero_y + hero_h - 42;
            if (avail) {
                const char *act = (g_prefs.emu_autosave && g_det_save_info.has_autosave) ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                int pw = typo_measure(TYPE_ACTION, act) + 44;
                if (pw < 176) pw = 176; if (pw > rw - 134) pw = rw - 134;
                draw_primary_btn_ex(g_fb, P, rx, btn_y, pw, 34, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 0);
                hit_add(rx, btn_y, pw, 34, HIT_DET_PLAY, 0, 0);
                const char *fav_s = fav ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                        : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                int fw = typo_measure(TYPE_ACTION, fav_s) + 40; if (fw < 114) fw = 114;
                draw_secondary_btn(g_fb, P, rx + pw + 10, btn_y, fw, 34, fav_s, btn_foc && g_st.sel == 1, 0);
                hit_add(rx + pw + 10, btn_y, fw, 34, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, rx, btn_y, 174, 34, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(rx, btn_y, 174, 34, HIT_DET_PLAY, 0, 0);
            }
        } else {
            /* Clean No-Image Compact Stage (dynamic height prevents long 2-line titles from colliding with buttons!) */
            int rx = 22, rw = C_W - 44;
            int th_est = draw_role_wrapped(g_fb, rx, -9999, rw, 2, gm_title(gi), P->text, TYPE_HERO_TITLE, -1, 0);
            hero_h = 10 + th_est + 26 + 44;
            if (hero_h < (large ? 124 : 114)) hero_h = large ? 124 : 114;
            draw_atmos_stage(g_fb, P, 0, hero_y, C_W, hero_h, platform_accent_color(gm_plat_id(gi), P->is_dark));
            int th = draw_role_wrapped_clean(g_fb, rx, hero_y + 10, rw, 2, gm_title(gi), P->text, TYPE_HERO_TITLE, hero_y, hero_y + hero_h - 60);
            draw_role_text(g_fb, rx, hero_y + 13 + th, rw, sub, P->text2, TYPE_META);
            int btn_y = hero_y + hero_h - 40;
            if (avail) {
                const char *act = (g_prefs.emu_autosave && g_det_save_info.has_autosave) ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                draw_primary_btn_ex(g_fb, P, rx, btn_y, 176, 32, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 0);
                hit_add(rx, btn_y, 176, 32, HIT_DET_PLAY, 0, 0);
                const char *fav_s = fav ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                        : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                draw_secondary_btn(g_fb, P, rx + 186, btn_y, 122, 32, fav_s, btn_foc && g_st.sel == 1, 0);
                hit_add(rx + 186, btn_y, 122, 32, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, rx, btn_y, 176, 32, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(rx, btn_y, 176, 32, HIT_DET_PLAY, 0, 0);
            }
        }
    }

    /* 3. LOCAL TABS: Sobre | História | Galeria | Opiniões | Relacionados | Mais */
    int ty = hero_y + hero_h;
    fill_rect(g_fb, 0, ty, C_W, 32, P->canvas);
    fill_rect(g_fb, 0, ty + 31, C_W, 1, P->separator);

    char gal_lbl[32];
    int gcnt = d ? (int)d->gallery_cnt : 0;
    if (gcnt > 0) snprintf(gal_lbl, sizeof(gal_lbl), "%s (%d)", T(STR_GALLERY_TAB), gcnt);
    else          snprintf(gal_lbl, sizeof(gal_lbl), "%s", T(STR_GALLERY_TAB));

    const char *tab_lbls[6] = {
        g_prefs.language == LANG_PT ? "Sobre" : "About",
        T(STR_STORY_TAB),
        gal_lbl,
        T(STR_OPINIONS_TAB),
        g_prefs.language == LANG_PT ? "Relacionados" : "Related",
        g_prefs.language == LANG_PT ? "Mais" : "More"
    };
    int tx = 18;
    for (int i = 0; i < 6; i++) {
        int bw = typo_measure(TYPE_ACTION, tab_lbls[i]) + 8;
        int act = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        draw_index_tab(g_fb, P, tx - 4, ty + 2, bw + 10, 29, tab_lbls[i], act, foc);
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
        /* TAB 0: SOBRE (hard-clipped to [clip_y0, clip_y1] so scrolled images/badges NEVER bleed over tabs!) */
        draw_set_clip_y(clip_y0, clip_y1);
        int cy = clip_y0 - g_details_scroll_px;
        int start_y = cy;
        int port_cnt = cdb3_count_port_relations(d);
        int sec_cnt  = csp_secrets_count(gm_id(gi));
        int st_ei    = v6_studio_for_game(gi);
        int cr_ei    = v6_creator_for_game(gi);
        if (port_cnt > 0 || sec_cnt > 0 || st_ei >= 0 || cr_ei >= 0) {
            int bx = 20;
            int max_bx = 20 + content_w;
            int row_used = 0;
            if (port_cnt > 0) {
                char vlbl[48];
                snprintf(vlbl, sizeof(vlbl), "%s (%d)", T(STR_VERSION_EXPLORER), port_cnt + 1);
                int vw = typo_measure(TYPE_BADGE, vlbl) + 16;
                int vfoc = (body_foc && g_det_about_sel == 0);
                if (cy + 26 > clip_y0 && cy < clip_y1) {
                    fill_rounded(g_fb, bx, cy, vw, 24, 6, vfoc ? P->accent : P->raised, 255);
                    if (vfoc) draw_focus_ring(g_fb, P, bx, cy, vw, 24, 6, 0);
                    else      stroke_rounded(g_fb, bx, cy, vw, 24, 6, 1, P->border);
                    draw_role_text(g_fb, bx + 8, cy + 4, vw - 12, vlbl, vfoc ? P->on_accent : P->accent, TYPE_BADGE);
                    hit_add(bx, cy, vw, 24, HIT_DET_VERSION_BADGE, gi, 0);
                }
                bx += vw + 8;
                row_used = 1;
            }
            if (sec_cnt > 0) {
                char slbl[48];
                snprintf(slbl, sizeof(slbl), "%s (%d)", T(STR_SECRETS_LEGENDS), sec_cnt);
                int sw = typo_measure(TYPE_BADGE, slbl) + 16;
                if (row_used && bx + sw > max_bx) { cy += 28; bx = 20; }
                int sfoc = (body_foc && g_det_about_sel == 1);
                if (cy + 26 > clip_y0 && cy < clip_y1) {
                    fill_rounded(g_fb, bx, cy, sw, 24, 6, sfoc ? P->accent : P->raised, 255);
                    if (sfoc) draw_focus_ring(g_fb, P, bx, cy, sw, 24, 6, 0);
                    else      stroke_rounded(g_fb, bx, cy, sw, 24, 6, 1, P->border);
                    draw_role_text(g_fb, bx + 8, cy + 4, sw - 12, slbl, sfoc ? P->on_accent : P->warning, TYPE_BADGE);
                    hit_add(bx, cy, sw, 24, HIT_DET_SECRETS_BADGE, gi, 0);
                }
                bx += sw + 8;
                row_used = 1;
            }
            if (st_ei >= 0) {
                const V6Entity *se = v6_entity_get(st_ei);
                if (se) {
                    char elbl[64];
                    snprintf(elbl, sizeof(elbl), "%s: %s >",
                             g_prefs.language == LANG_PT ? "Estúdio" : "Studio", v6_ent_str(se->name_off));
                    int ew = typo_measure(TYPE_BADGE, elbl) + 16;
                    if (ew > 240) ew = 240;
                    if (row_used && bx + ew > max_bx) { cy += 28; bx = 20; }
                    int efoc = (body_foc && g_det_about_sel == 2);
                    if (cy + 26 > clip_y0 && cy < clip_y1) {
                        fill_rounded(g_fb, bx, cy, ew, 24, 6, efoc ? P->accent : P->raised, 255);
                        if (efoc) draw_focus_ring(g_fb, P, bx, cy, ew, 24, 6, 0);
                        else      stroke_rounded(g_fb, bx, cy, ew, 24, 6, 1, P->accent);
                        draw_role_text(g_fb, bx + 8, cy + 4, ew - 12, elbl, efoc ? P->on_accent : P->accent, TYPE_BADGE);
                        hit_add(bx, cy, ew, 24, HIT_DET_STUDIO_BADGE, st_ei, 0);
                    }
                    bx += ew + 8;
                    row_used = 1;
                }
            }
            if (cr_ei >= 0) {
                const V6Entity *ce = v6_entity_get(cr_ei);
                if (ce) {
                    char clbl[64];
                    snprintf(clbl, sizeof(clbl), "%s: %s >",
                             g_prefs.language == LANG_PT ? "Criador" : "Creator", v6_ent_str(ce->name_off));
                    int cw = typo_measure(TYPE_BADGE, clbl) + 16;
                    if (cw > 240) cw = 240;
                    if (row_used && bx + cw > max_bx) { cy += 28; bx = 20; }
                    int cfoc = (body_foc && g_det_about_sel == 3);
                    if (cy + 26 > clip_y0 && cy < clip_y1) {
                        fill_rounded(g_fb, bx, cy, cw, 24, 6, cfoc ? P->accent : P->raised, 255);
                        if (cfoc) draw_focus_ring(g_fb, P, bx, cy, cw, 24, 6, 0);
                        else      stroke_rounded(g_fb, bx, cy, cw, 24, 6, 1, P->warning);
                        draw_role_text(g_fb, bx + 8, cy + 4, cw - 12, clbl, cfoc ? P->on_accent : P->warning, TYPE_BADGE);
                        hit_add(bx, cy, cw, 24, HIT_DET_CREATOR_BADGE, cr_ei, 0);
                    }
                }
            }
            cy += 32;
        }
        const char *hk = d ? ((g_prefs.language == LANG_PT && d->hook_pt_off) ? c3_dstr(d, d->hook_pt_off) : c3_dstr(d, d->hook_en_off)) : "";
        const char *tr = d ? ((g_prefs.language == LANG_PT && d->trivia_pt_off) ? c3_dstr(d, d->trivia_pt_off) : c3_dstr(d, d->trivia_en_off)) : "";
        if (hk[0]) {
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, hk, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 10;
        }
        /* RetroAchievements Native Progress Bar (clean player-facing 1-liner; tech core details live in Mais!) */
        if (g_prefs.ra_enabled) {
            const RaIndexRec *ra_r = ra_lookup_game(gi);
            if (ra_r && ra_r->ra_game_id > 0) {
                int pt_ra = (g_prefs.language == LANG_PT);
                int act_ptbr = gm_use_ptbr(gi);
                int verified = (ra_r->flags & RA_FLAG_VERIFIED_ROM_SET) != 0;
                int ptbr_warn = (verified && act_ptbr && !(ra_r->flags & RA_FLAG_PTBR_HASH_SET) && (ra_r->flags & RA_FLAG_ORIG_HASH_SET));
                int unl = ra_user_unlocked_count(ra_r->ra_game_id);
                char ra_t[120], ra_warn[128] = "";
                if (verified) {
                    if (unl >= 0)
                        snprintf(ra_t, sizeof(ra_t), pt_ra ? "Conquistas · %d/%u (%u pts)" : "Achievements · %d/%u (%u pts)",
                                 unl, (unsigned)ra_r->num_achievements, (unsigned)ra_r->points);
                    else
                        snprintf(ra_t, sizeof(ra_t), pt_ra ? "Conquistas · %u (%u pts)" : "Achievements · %u (%u pts)",
                                 (unsigned)ra_r->num_achievements, (unsigned)ra_r->points);
                    if (ptbr_warn)
                        snprintf(ra_warn, sizeof(ra_warn), "%s",
                                 pt_ra ? "Tradução PT-BR sem RA · aperte SEL para usar a Original"
                                       : "PT-BR translation has no RA · press SEL to switch to Original");
                } else {
                    snprintf(ra_t, sizeof(ra_t), pt_ra ? "Conquistas · %u (%u pts)" : "Achievements · %u (%u pts)",
                             (unsigned)ra_r->num_achievements, (unsigned)ra_r->points);
                    snprintf(ra_warn, sizeof(ra_warn), "%s",
                             pt_ra ? "Esta revisão de ROM não corresponde ao set oficial"
                                   : "This ROM revision does not match the official RA set");
                }
                int ch_ra = ra_warn[0] ? 50 : 34;
                if (cy + ch_ra > clip_y0 && cy < clip_y1) {
                    uint16_t acc_c = (verified && !ptbr_warn) ? P->positive : P->warning;
                    fill_rounded(g_fb, 20, cy, content_w, ch_ra, 8, P->surface, 255);
                    fill_rounded(g_fb, 20, cy, 4, ch_ra, 2, acc_c, 255);
                    stroke_rounded(g_fb, 20, cy, content_w, ch_ra, 8, 1, P->separator);
                    const char *ra_cta = pt_ra ? "SEL: Ver lista >" : "SEL: View list >";
                    int ctaw = typo_measure(TYPE_BADGE, ra_cta);
                    draw_role_text(g_fb, 32, cy + 9, content_w - ctaw - 34, ra_t, acc_c, TYPE_BADGE);
                    draw_role_text(g_fb, 20 + content_w - 12 - ctaw, cy + 9, ctaw + 4, ra_cta, P->accent, TYPE_BADGE);
                    if (ra_warn[0])
                        draw_role_text(g_fb, 32, cy + 28, content_w - 20, ra_warn, P->text2, TYPE_META);
                    hit_add(20, cy, content_w, ch_ra, HIT_DET_RA_CARD, gi, 0);
                }
                cy += ch_ra + 10;
            }
        }
        /* Experience B: "Why People Love It" — Controlled Qualities + Community Synthesis (visually separate from history!) */
        {
            const V6GameDisc *gd = v6_disc_for_game(gi);
            int pt_l = (g_prefs.language == LANG_PT);
            uint16_t all_qm = gd ? (uint16_t)(gd->comm_qual_mask | gd->edit_qual_mask) : 0;
            if (all_qm != 0) {
                int qx = 20, qdrawn = 0;
                for (int b = 0; b < V6_QUAL_COUNT && qdrawn < 4; b++) {
                    if (!(all_qm & (uint16_t)(1u << b))) continue;
                    int is_comm = (gd->comm_qual_mask & (uint16_t)(1u << b)) != 0;
                    const char *ql = v6_qual_label(b, pt_l);
                    int qw = typo_measure(TYPE_BADGE, ql) + 14;
                    if (qx + qw > 20 + content_w) break;
                    if (cy + 22 > clip_y0 && cy < clip_y1) {
                        fill_rounded(g_fb, qx, cy, qw, 20, 5, is_comm ? P->positive_bg : P->raised, 255);
                        if (!is_comm) stroke_rounded(g_fb, qx, cy, qw, 20, 5, 1, P->border);
                        draw_role_text(g_fb, qx + 7, cy + 2, qw - 10, ql, is_comm ? P->positive : P->text2, TYPE_BADGE);
                    }
                    qx += qw + 6;
                    qdrawn++;
                }
                if (qdrawn > 0) cy += 26;
            }
            const char *why_c = gd ? (pt_l ? v6_disc_str(gd->why_pt_off) : v6_disc_str(gd->why_en_off)) : "";
            if (why_c[0]) {
                int wh = draw_role_wrapped(g_fb, 34, -9999, content_w - 22, 0, why_c, P->text, TYPE_META, -1, 0);
                int box_h = 24 + wh + 10;
                if (cy + box_h > clip_y0 && cy < clip_y1) {
                    int y0 = cy < clip_y0 ? clip_y0 : cy;
                    int y1 = (cy + box_h) > clip_y1 ? clip_y1 : (cy + box_h);
                    if (y1 > y0) {
                        fill_rect(g_fb, 20, y0, content_w, y1 - y0, P->surface);
                        fill_rect(g_fb, 20, y0, 3, y1 - y0, gd->pos_voices > 0 ? P->positive : P->text2);
                    }
                    if (cy + 5 >= clip_y0 && cy + 22 <= clip_y1) {
                        const char *hdr_w = (gd->pos_voices > 0)
                            ? (pt_l ? "POR QUE OS JOGADORES AMAM · PERSPECTIVA DA COMUNIDADE"
                                    : "WHY PEOPLE LOVE IT · COMMUNITY PERSPECTIVE")
                            : (pt_l ? "DESTAQUES EDITORIAIS · BASE HISTÓRICA"
                                    : "EDITORIAL HIGHLIGHTS · HISTORICAL BASIS");
                        draw_role_text(g_fb, 34, cy + 5, content_w - 22, hdr_w,
                                       gd->pos_voices > 0 ? P->positive : P->text2, TYPE_BADGE);
                    }
                    draw_role_wrapped(g_fb, 34, cy + 22, content_w - 22, 0, why_c, P->text, TYPE_META, clip_y0, clip_y1);
                }
                cy += box_h + 10;
            }
        }
        char sc_b[96];
        if (find_verified_score_badge(d, sc_b, sizeof(sc_b))) {
            if (cy + 26 > clip_y0 && cy < clip_y1) {
                int sw = typo_measure(TYPE_META, sc_b) + 22;
                fill_rounded(g_fb, 20, cy, sw, 24, 6, P->raised, 255);
                draw_role_text(g_fb, 30, cy + 3, sw - 16, sc_b, P->positive, TYPE_META);
                hit_add(20, cy, sw, 24, HIT_DET_TAB, 3, 0);
            }
            cy += 32;
        }
        if (d && d->gallery_cnt > 0) {
            /* Only render verified gallery strip if at least 1 asset is READY or PENDING (never 3 blank dark slabs!) */
            int valid_k[3], valid_n = 0;
            for (int k = 0; k < (int)d->gallery_cnt && valid_n < 3; k++) {
                const char *gp = c3_dstr(d, d->gallery[k].thumb_r565_off);
                if (!gp[0]) gp = c3_dstr(d, d->gallery[k].path_off);
                const ResImgSlot *gslot = NULL;
                int gst = gp[0] ? res_art_query(gp, RES_VAR_CARD, 1, &gslot) : RES_ST_MISSING;
                if (gst == RES_ST_READY || gst == RES_ST_PENDING) valid_k[valid_n++] = k;
            }
            if (valid_n > 0) {
                int gw = (content_w - (valid_n - 1) * 10) / valid_n;
                if (gw > 184) gw = 184;
                int gh = 92;
                if (cy + gh > clip_y0 && cy < clip_y1) {
                    for (int vi = 0; vi < valid_n; vi++) {
                        int k = valid_k[vi];
                        int gx = 20 + vi * (gw + 10);
                        const char *gp = c3_dstr(d, d->gallery[k].thumb_r565_off);
                        if (!gp[0]) gp = c3_dstr(d, d->gallery[k].path_off);
                        draw_path_art(g_fb, P, gp, RES_VAR_CARD, gx, cy, gw, gh, 1);
                        int hy0 = cy < clip_y0 ? clip_y0 : cy;
                        int hy1 = (cy + gh) > clip_y1 ? clip_y1 : (cy + gh);
                        if (hy1 > hy0) hit_add(gx, hy0, gw, hy1 - hy0, HIT_DET_GALLERY_IMG, k, 0);
                    }
                }
                cy += gh + 12;
            }
        }
        if (tr[0]) {
            /* Editorial Trivia Callout — left accent bar, quiet surface wash (no noisy rounded box!) */
            int tr_h = draw_role_wrapped(g_fb, 34, -9999, content_w - 22, 0, tr, P->text2, TYPE_BODY, -1, 0);
            int box_h = 26 + tr_h + 10;
            if (cy + box_h > clip_y0 && cy < clip_y1) {
                int y0 = cy < clip_y0 ? clip_y0 : cy;
                int y1 = (cy + box_h) > clip_y1 ? clip_y1 : (cy + box_h);
                if (y1 > y0) {
                    fill_rect(g_fb, 20, y0, content_w, y1 - y0, P->surface);
                    fill_rect(g_fb, 20, y0, 3, y1 - y0, P->accent);
                }
                if (cy + 6 >= clip_y0 && cy + 24 <= clip_y1)
                    draw_role_text(g_fb, 34, cy + 6, content_w - 22, T(STR_DID_YOU_KNOW), P->accent, TYPE_BADGE);
                draw_role_wrapped(g_fb, 34, cy + 25, content_w - 22, 0, tr, P->text, TYPE_BODY, clip_y0, clip_y1);
            }
            cy += box_h + 10;
        }
        if (!hk[0] && !tr[0]) {
            const char *msg = (g_prefs.language == LANG_PT)
                ? "Ficha básica do acervo. Pesquisa editorial detalhada ainda pendente para este título."
                : "Basic inventory record. Detailed editorial research is still pending for this title.";
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, msg, P->text2, TYPE_BODY, clip_y0, clip_y1);
            cy += 10;
        }
        /* Compact Technical Specs Strip */
        if (d) {
            char sp_line[220];
            char ply_fmt[48] = "";
            const char *pub = c3_dstr(d, d->pub_off);
            const char *gen = c3_dstr(d, d->genre_off);
            const char *ply = c3_dstr(d, d->players_off);
            if (ply[0]) {
                int only_num = 1;
                for (const char *q = ply; *q; q++) {
                    if (!isdigit((unsigned char)*q) && *q != '-' && *q != '+' && *q != ' ') { only_num = 0; break; }
                }
                if (only_num) {
                    int single = (strcmp(ply, "1") == 0);
                    if (g_prefs.language == LANG_PT)
                        snprintf(ply_fmt, sizeof(ply_fmt), "%s %s", ply, single ? "jogador" : "jogadores");
                    else
                        snprintf(ply_fmt, sizeof(ply_fmt), "%s %s", ply, single ? "player" : "players");
                } else {
                    snprintf(ply_fmt, sizeof(ply_fmt), "%s", ply);
                }
            }
            snprintf(sp_line, sizeof(sp_line), "%s%s%s%s%s",
                     gen[0] ? gen : gm_plat_name(gi),
                     pub[0] ? "  ·  " : "", pub,
                     ply_fmt[0] ? "  ·  " : "", ply_fmt);
            if (cy + 20 > clip_y0 && cy < clip_y1)
                draw_role_text(g_fb, 20, cy, content_w, sp_line, P->text2, TYPE_META);
            cy += 24;
        }
        int total_h = cy - start_y + 12;
        g_details_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
        if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
        draw_reset_clip_y();
        draw_scrollbar(g_fb, P, C_W - 14, clip_y0, view_h, g_details_scroll_px, total_h, view_h);

    } else if (g_st.sub_tab == 1) {
        /* TAB 1: VIRTUALIZED TYPED-BLOCK HISTORY READER (ZERO 1023B cap, ZERO per-frame measuring!) */
        int use_pt = (g_prefs.language == LANG_PT);
        const Cdb3Block *blks = NULL;
        uint16_t bcnt = 0;
        int fallback_lang_notice = 0;
        if (d) {
            if (use_pt && d->blocks_pt_cnt > 0)      { blks = d->blocks_pt; bcnt = d->blocks_pt_cnt; }
            else if (!use_pt && d->blocks_en_cnt > 0){ blks = d->blocks_en; bcnt = d->blocks_en_cnt; }
            else if (d->blocks_en_cnt > 0)           { blks = d->blocks_en; bcnt = d->blocks_en_cnt; fallback_lang_notice = 1; }
            else if (d->blocks_pt_cnt > 0)           { blks = d->blocks_pt; bcnt = d->blocks_pt_cnt; fallback_lang_notice = 1; }
        }
        int has_prose = 0;
        if (d && blks && bcnt > 0) {
            for (uint16_t b = 0; b < bcnt; b++) {
                if (blks[b].kind != C3BLK_SOURCE && blks[b].text_len >= 12) { has_prose = 1; break; }
            }
        }
        if (d && blks && bcnt > 0 && has_prose) {
            int top_off = clip_y0;
            /* Explicit on-screen tier & license attribution via SourceReference primitive! */
            const char *src_all = c3_dstr(d, d->sources_off);
            int is_wiki = (strstr(src_all, "Wikipedia") != NULL || strstr(src_all, "wikipedia") != NULL || strstr(src_all, "CC BY-SA") != NULL);
            if (is_wiki || gm_enrich_tier(gi) >= 2) {
                const char *badge_lbl = is_wiki
                    ? "Wikipedia (CC BY-SA)"
                    : (use_pt ? "Dossiê Curado · Fontes Citadas" : "Curated Dossier · Sources Cited");
                top_off += draw_source_ref(g_fb, P, 26, top_off, content_w - 8, badge_lbl, NULL, is_wiki, clip_y0, clip_y1);
            }
            if (fallback_lang_notice) {
                const char *fl = use_pt
                    ? "Tradução em PT-BR pendente — exibindo texto original em inglês."
                    : "English version pending — showing Portuguese text.";
                draw_role_text(g_fb, 26, top_off, content_w - 8, fl, P->warning, TYPE_BADGE);
                top_off += 20;
            }
            int read_w = content_w - 10;
            uint64_t okey = ((uint64_t)(uint32_t)gi << 24) ^ ((uint64_t)(use_pt ? 1 : 0) << 20)
                          ^ ((uint64_t)(large ? 1 : 0) << 19) ^ ((uint64_t)read_w << 4)
                          ^ (uint64_t)g_cdb3.generation ^ 0x1000000000000000ULL;
            layout_ensure_blocks(okey, d->raw_buf, d->raw_len, blks, bcnt, read_w);

            /* If returning from Search or language toggle with an anchor, restore once! */
            if (g_restore_anchor_pending) {
                g_details_scroll_px = layout_restore_anchor(g_st.anchor_block_id, g_st.anchor_line_off);
                g_restore_anchor_pending = 0;
            }
            top_off += 4;
            int vh = clip_y1 - top_off;
            g_details_max_px = (g_art_layout.total_height > vh) ? (g_art_layout.total_height - vh) : 0;
            if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
            if (g_details_scroll_px < 0) g_details_scroll_px = 0;

            draw_set_clip_y(top_off, clip_y1);
            layout_draw_visible(g_fb, P, d->raw_buf, d->raw_len, 26, top_off, clip_y1, g_details_scroll_px);
            draw_reset_clip_y();
            draw_scrollbar(g_fb, P, C_W - 14, top_off, vh, g_details_scroll_px, g_art_layout.total_height, vh);
        } else {
            const char *nh = (g_prefs.language == LANG_PT)
                ? "Ainda não há artigo histórico verificado para este jogo. Ele permanece acessível no Acervo e pronto para jogar."
                : "No verified historical article yet for this game. It remains accessible in the Collection and ready to play.";
            draw_role_wrapped(g_fb, 20, clip_y0 + 8, content_w, 4, nh, P->text2, TYPE_BODY, clip_y0, clip_y1);
            g_details_max_px = 0;
        }

    } else if (g_st.sub_tab == 2) {
        /* TAB 2: VERIFIED GALLERY + USER PERSONAL SCREENSHOTS (2x2 Grid + Honest Distinct Media States!) */
        int db_gcnt = d ? (int)d->gallery_cnt : 0;
        int total_g = db_gcnt + g_user_shot_cnt;
        if (total_g > 0) {
            int n = total_g > 4 ? 4 : total_g;
            int gap = 12, cw = (content_w - gap) / 2, ch = (view_h - gap) / 2;
            if (g_st.scroll >= n) g_st.scroll = n - 1;
            for (int k = 0; k < n; k++) {
                int r = k / 2, c = k % 2;
                int gx = 20 + c * (cw + gap), gy = clip_y0 + r * (ch + gap);
                int foc = (body_foc && g_st.scroll == k);
                if (foc) {
                    fill_rounded(g_fb, gx - 2, gy - 2, cw + 4, ch + 4, 9, P->raised, 255);
                    draw_focus_frame(g_fb, P, gx - 2, gy - 2, cw + 4, ch + 4, 9, 0);
                } else if (P->is_hc) {
                    stroke_rounded(g_fb, gx, gy, cw, ch, 8, 1, P->separator);
                }
                if (d && k < db_gcnt) {
                    const char *gp = c3_dstr(d, d->gallery[k].thumb_r565_off);
                    if (!gp[0]) gp = c3_dstr(d, d->gallery[k].path_off);
                    draw_path_art(g_fb, P, gp, RES_VAR_CARD, gx + 4, gy + 4, cw - 8, ch - 28, 1);
                    const char *cap = (g_prefs.language == LANG_PT && d->gallery[k].cap_pt_off)
                                    ? c3_dstr(d, d->gallery[k].cap_pt_off) : c3_dstr(d, d->gallery[k].cap_en_off);
                    draw_role_text(g_fb, gx + 6, gy + ch - 21, cw - 12,
                                   cap[0] ? cap : gallery_kind_label(d->gallery[k].kind), foc ? P->text : P->text2, TYPE_BADGE);
                } else {
                    int uk = k - db_gcnt;
                    if (uk >= 0 && uk < g_user_shot_cnt) {
                        draw_path_art(g_fb, P, g_user_shots[uk], RES_VAR_CARD, gx + 4, gy + 4, cw - 8, ch - 28, 1);
                        draw_role_text(g_fb, gx + 6, gy + ch - 21, cw - 12,
                                       g_prefs.language == LANG_PT ? "Captura pessoal (SD)" : "Personal capture (SD)",
                                       P->accent, TYPE_BADGE);
                    }
                }
                hit_add(gx, gy, cw, ch, HIT_DET_GALLERY_IMG, k, 0);
            }
        } else {
            int gs = gm_gal_state(gi);
            const char *msg;
            if (gs == GAL_ST_NONE_VERIFIED)
                msg = g_prefs.language == LANG_PT ? "Pesquisado: nenhuma captura verificada desta edição foi encontrada."
                                                  : "Researched: no verified screenshots were found for this edition.";
            else if (gs == GAL_ST_FILE_MISSING)
                msg = g_prefs.language == LANG_PT ? "Arquivos de galeria ausentes no cartão SD."
                                                  : "Gallery image files are missing from the SD card.";
            else
                msg = g_prefs.language == LANG_PT ? "Galeria ainda não pesquisada para este título (capa preservada)."
                                                  : "Gallery not yet researched for this title (cover preserved).";
            draw_role_wrapped(g_fb, 20, clip_y0 + 10, content_w, 3, msg, P->text2, TYPE_BODY, clip_y0, clip_y1);
        }
        g_details_max_px = 0;

    } else if (g_st.sub_tab == 3) {
        /* TAB 3: LEARN MODE — Why People Love It Synthesis + Distinct ReviewExcerpts (hard-clipped!) */
        draw_set_clip_y(clip_y0, clip_y1);
        int cy = clip_y0 - g_details_scroll_px;
        int start_y = cy;
        {
            const V6GameDisc *gd = v6_disc_for_game(gi);
            int pt_l = (g_prefs.language == LANG_PT);
            const char *why_c = gd ? (pt_l ? v6_disc_str(gd->why_pt_off) : v6_disc_str(gd->why_en_off)) : "";
            if (gd && why_c[0]) {
                int wh = draw_role_wrapped(g_fb, 34, -9999, content_w - 22, 0, why_c, P->text, TYPE_META, -1, 0);
                int box_h = 26 + wh + 10;
                if (cy + box_h > clip_y0 && cy < clip_y1) {
                    int y0 = cy < clip_y0 ? clip_y0 : cy;
                    int y1 = (cy + box_h) > clip_y1 ? clip_y1 : (cy + box_h);
                    if (y1 > y0) {
                        fill_rect(g_fb, 20, y0, content_w, y1 - y0, P->raised);
                        fill_rect(g_fb, 20, y0, 3, y1 - y0, P->positive);
                    }
                    if (cy + 6 >= clip_y0 && cy + 22 <= clip_y1) {
                        draw_role_text(g_fb, 34, cy + 6, content_w - 22,
                                       pt_l ? "POR QUE OS JOGADORES AMAM · SÍNTESE DE QUALIDADES"
                                            : "WHY PEOPLE LOVE IT · QUALITY SYNTHESIS",
                                       P->positive, TYPE_BADGE);
                    }
                    draw_role_wrapped(g_fb, 34, cy + 24, content_w - 22, 0, why_c, P->text, TYPE_META, clip_y0, clip_y1);
                }
                cy += box_h + 10;
            }
        }
        if (d && d->opinions_cnt > 0) {
            for (uint16_t i = 0; i < d->opinions_cnt; i++) {
                const Cdb3Opinion *op = &d->opinions[i];
                const char *src  = c3_dstr(d, op->source_off);
                const char *sc   = c3_dstr(d, op->score_off);
                const char *ed   = c3_dstr(d, op->edition_off);
                const char *loc  = c3_dstr(d, op->locator_off);
                const char *txt  = (g_prefs.language == LANG_PT && op->pt_off) ? c3_dstr(d, op->pt_off) : c3_dstr(d, op->en_off);
                int is_via_wiki  = (strstr(loc, "wikipedia.org") != NULL);
                int is_x_post    = (strncmp(src, "X · ", 4) == 0 || strstr(loc, "x.com/") != NULL);
                int pt_l         = (g_prefs.language == LANG_PT);
                /* Humanize internal category tags (NEVER expose raw snake_case like hidden_gem / dev_trivia!) */
                const char *ed_clean = ed;
                if (strcmp(ed, "hidden_gem") == 0)           ed_clean = pt_l ? "Pérola esquecida" : "Hidden gem";
                else if (strcmp(ed, "dev_trivia") == 0)      ed_clean = pt_l ? "Curiosidade" : "Development trivia";
                else if (strcmp(ed, "tip_secret") == 0)      ed_clean = pt_l ? "Dica da comunidade" : "Community tip";
                else if (strcmp(ed, "funny_hot_take") == 0)  ed_clean = pt_l ? "Comentário divertido" : "Player hot take";
                else if (strcmp(ed, "brazil_memory") == 0)   ed_clean = pt_l ? "Memória do Brasil" : "Brazilian memory";
                else if (strcmp(ed, "version_compare") == 0) ed_clean = pt_l ? "Comparação de versões" : "Version comparison";
                else if (strcmp(ed, "player_opinion") == 0)  ed_clean = pt_l ? "Opinião de jogador" : "Player opinion";
                /* Localize "68 likes" -> "68 curtidas" (and singular "1 curtida") in PT-BR */
                char sc_loc[48];
                const char *sc_disp = sc;
                if (is_x_post && pt_l && sc[0]) {
                    unsigned lv = 0;
                    if (sscanf(sc, "%u likes", &lv) == 1 || sscanf(sc, "%u like", &lv) == 1) {
                        snprintf(sc_loc, sizeof(sc_loc), "%u %s", lv, lv == 1 ? "curtida" : "curtidas");
                        sc_disp = sc_loc;
                    }
                }
                const char *tier_tag = is_x_post
                    ? (pt_l ? "Comunidade no X" : "X Community")
                    : is_via_wiki
                        ? "via Wikipedia"
                        : (pt_l ? "Crítica verificada" : "Verified review");
                cy += draw_review_excerpt(g_fb, P, 20, cy, content_w,
                                          opinion_kind_label(op->kind), src, (unsigned)op->year,
                                          sc_disp, ed_clean, tier_tag, txt, clip_y0, clip_y1);
            }
        } else {
            const char *no_op = (g_prefs.language == LANG_PT)
                ? "Ainda não há avaliações ou críticas com procedência verificada para esta edição. Ausência de dados não equivale a nota zero."
                : "No verified reviews or ratings yet for this edition. Missing data does not mean a zero score.";
            cy += draw_role_wrapped(g_fb, 20, cy + 6, content_w, 4, no_op, P->text2, TYPE_BODY, clip_y0, clip_y1);
        }
        int total_h = cy - start_y + 12;
        g_details_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
        if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
        draw_reset_clip_y();
        draw_scrollbar(g_fb, P, C_W - 14, clip_y0, view_h, g_details_scroll_px, total_h, view_h);

    } else if (g_st.sub_tab == 4) {
        /* TAB 4: DISCOVER MODE — Documented Relations + Experience C ("If You Love This, Try...") */
        int row_y = clip_y0;
        int row_h = 72, gap = 8;
        int vis = fit_rows(view_h, row_h, gap);
        if (vis < 1) vis = 1;
        int rel_cnt = d ? (int)d->relations_cnt : 0;
        int adj_cnt = v6_disc_adj_count(gi);
        int total_rows = rel_cnt + adj_cnt + (ser_idx >= 0 ? 1 : 0);
        if (g_st.scroll >= total_rows) g_st.scroll = total_rows > 0 ? total_rows - 1 : 0;
        int first = (g_st.scroll >= vis) ? g_st.scroll - vis + 1 : 0;

        for (int i = 0; i < vis && first + i < total_rows; i++) {
            int row = first + i;
            int ry = row_y + i * (row_h + gap);
            int foc = (body_foc && g_st.scroll == row);
            if (ser_idx >= 0 && row == 0) {
                const SeriesBucket *sb = &g_series_list[ser_idx];
                uint16_t bg  = (!P->is_hc && sb->theme) ? sb->theme->surface : P->raised;
                uint16_t acc = (!P->is_hc && sb->theme) ? sb->theme->accent  : P->accent;
                uint16_t fg  = (!P->is_hc && sb->theme) ? sb->theme->text    : P->text;
                uint16_t fg2 = (!P->is_hc && sb->theme) ? sb->theme->text2   : P->text2;
                fill_rounded(g_fb, 20, ry, content_w, row_h, 10, bg, 255);
                fill_rounded(g_fb, 20, ry, 5, row_h, 2, acc, 255);
                if (foc) draw_focus_frame(g_fb, P, 20, ry, content_w, row_h, 10, 0);
                /* Preview up to 2 franchise covers on right */
                for (int m = 0; m < 2 && m < sb->count; m++)
                    draw_game_cover(g_fb, P, sb->games[m], RES_VAR_THUMB, 20 + content_w - 110 + m * 50, ry + 8, 46, row_h - 16, 1);
                draw_role_text(g_fb, 34, ry + 10, content_w - 150, T(STR_DISCOVER_SERIES), acc, TYPE_BADGE);
                char sl[96];
                snprintf(sl, sizeof(sl), "%s", sb->theme ? (g_prefs.language == LANG_PT ? sb->theme->name_pt : sb->theme->name_en) : sb->name);
                draw_role_text(g_fb, 34, ry + 27, content_w - 150, sl, fg, TYPE_SECTION);
                char sub_s[64];
                if (sb->year_max > 0 && sb->year_min < 9999)
                    snprintf(sub_s, sizeof(sub_s), "%d–%d · %d %s", sb->year_min, sb->year_max, sb->total_matching,
                             sb->total_matching == 1
                                 ? (g_prefs.language == LANG_PT ? "jogo na coleção" : "game in library")
                                 : (g_prefs.language == LANG_PT ? "jogos na coleção" : "games in library"));
                else
                    i18n_fmt_games_count(sb->total_matching, sub_s, sizeof(sub_s));
                draw_role_text(g_fb, 34, ry + 51, content_w - 150, sub_s, fg2, TYPE_BADGE);
                hit_add(20, ry, content_w, row_h, HIT_DET_SERIES, ser_idx, 0);
            } else {
                int rel_off = row - (ser_idx >= 0 ? 1 : 0);
                if (d && rel_off >= 0 && rel_off < rel_cnt) {
                    int tgi = (int)d->relations[rel_off].target_idx;
                    if (tgi < 0 || tgi >= gm_count()) continue;
                    if (foc) {
                        fill_rounded(g_fb, 20, ry, content_w, row_h, 9, P->raised, 255);
                        draw_focus_frame(g_fb, P, 20, ry, content_w, row_h, 9, 0);
                    } else {
                        fill_rect(g_fb, 20, ry + row_h + 3, content_w, 1, P->separator);
                    }
                    draw_game_cover(g_fb, P, tgi, RES_VAR_CARD, 26, ry + 5, 62, row_h - 10, 0);
                    int is_port = (d->relations[rel_off].rel_type == REL_SAME_WORK_PORT);
                    int same_ser = (gm_series(gi)[0] && gm_series(tgi)[0] && strcasecmp(gm_series(gi), gm_series(tgi)) == 0);
                    int same_dev = (gm_dev(gi)[0] && gm_dev(tgi)[0] && strcasecmp(gm_dev(gi), gm_dev(tgi)) == 0);
                    const char *rel_tag = is_port  ? (g_prefs.language == LANG_PT ? "Documentado · Outra versão" : "Documented · Other version")
                                        : same_ser ? (g_prefs.language == LANG_PT ? "Documentado · Mesma franquia" : "Documented · Same franchise")
                                        : same_dev ? (g_prefs.language == LANG_PT ? "Documentado · Mesmo estúdio" : "Documented · Same developer")
                                                   : (g_prefs.language == LANG_PT ? "Documentado · Relacionado" : "Documented · Related");
                    char meta_r[96];
                    int tyr = gm_year(tgi);
                    if (tyr > 0) snprintf(meta_r, sizeof(meta_r), "%s  ·  %s · %d", rel_tag, gm_plat_name(tgi), tyr);
                    else         snprintf(meta_r, sizeof(meta_r), "%s  ·  %s", rel_tag, gm_plat_name(tgi));
                    draw_role_text(g_fb, 98, ry + 6, content_w - 110, meta_r, foc ? P->accent : P->text2, TYPE_BADGE);
                    draw_role_text(g_fb, 98, ry + 22, content_w - 110, gm_title(tgi), P->text, TYPE_ACTION);
                    const char *rs = (g_prefs.language == LANG_PT && d->relations[rel_off].reason_pt_off)
                                   ? c3_dstr(d, d->relations[rel_off].reason_pt_off) : c3_dstr(d, d->relations[rel_off].reason_en_off);
                    if (rs[0])
                        draw_role_wrapped_clean(g_fb, 98, ry + 43, content_w - 110, 1, rs, P->text2, TYPE_META, clip_y0, clip_y1);
                    hit_add(20, ry, content_w, row_h, HIT_DET_REL_ROW, tgi, 0);
                } else {
                    /* Experience C: Algorithmic Shared-Quality Local Recommendation ("If You Love This, Try...") */
                    int ak = rel_off - rel_cnt;
                    const V6AdjRec *ar = v6_disc_adj_get(gi, ak);
                    if (!ar) continue;
                    int tgi = (int)ar->target_idx;
                    if (tgi < 0 || tgi >= gm_count()) continue;
                    int pt_l = (g_prefs.language == LANG_PT);
                    if (foc) {
                        fill_rounded(g_fb, 20, ry, content_w, row_h, 9, P->raised, 255);
                        draw_focus_frame(g_fb, P, 20, ry, content_w, row_h, 9, 0);
                    } else {
                        fill_rect(g_fb, 20, ry + row_h + 3, content_w, 1, P->separator);
                    }
                    draw_game_cover(g_fb, P, tgi, RES_VAR_CARD, 26, ry + 5, 62, row_h - 10, 0);
                    const char *sim_tag = (ar->reason_code == 2)
                        ? (pt_l ? "Se curtiu este · Pérola similar" : "If you love this · Similar gem")
                        : (pt_l ? "Se curtiu este · Similaridade algorítmica" : "If you love this · Algorithmic match");
                    char meta_r[96];
                    int tyr = gm_year(tgi);
                    if (tyr > 0) snprintf(meta_r, sizeof(meta_r), "%s  ·  %s · %d", sim_tag, gm_plat_name(tgi), tyr);
                    else         snprintf(meta_r, sizeof(meta_r), "%s  ·  %s", sim_tag, gm_plat_name(tgi));
                    draw_role_text(g_fb, 98, ry + 6, content_w - 110, meta_r, P->positive, TYPE_BADGE);
                    draw_role_text(g_fb, 98, ry + 22, content_w - 110, gm_title(tgi), P->text, TYPE_ACTION);
                    char qline[128], full_q[160];
                    v6_format_qual_list(ar->shared_qual_mask, pt_l, 3, qline, sizeof(qline));
                    snprintf(full_q, sizeof(full_q), "%s: %s",
                             pt_l ? "Qualidades em comum" : "Shared qualities",
                             qline[0] ? qline : gm_genre(tgi));
                    draw_role_wrapped_clean(g_fb, 98, ry + 43, content_w - 110, 1, full_q, P->text2, TYPE_META, clip_y0, clip_y1);
                    hit_add(20, ry, content_w, row_h, HIT_DET_REL_ROW, tgi, 0);
                }
            }
        }
        if (total_rows == 0) {
            draw_role_text(g_fb, 20, clip_y0 + 10, content_w,
                           g_prefs.language == LANG_PT ? "Nenhuma relação verificada cadastrada ainda." : "No verified related titles yet.",
                           P->text2, TYPE_BODY);
        }
        draw_scrollbar(g_fb, P, C_W - 14, clip_y0, view_h, first, total_rows, vis);
        g_details_max_px = 0;

    } else {
        /* TAB 5: MAIS — Dynamic rows (Save States, Core/Filter/Aspect, Status, Rating, Version Explorer, Shelf, Journal Note, conditional Secrets, Hide) */
        int pt = (g_prefs.language == LANG_PT);
        const char *st_names[4] = { T(STR_STATUS_NONE), T(STR_WANT_TO_PLAY), T(STR_PLAYING), T(STR_FINISHED) };
        int st = gm_status(gi);
        int stars = je ? je->stars : 0;
        EmuGameOverride *ovr = emu_get_override(gm_id(gi), 0);

        DetMoreRowKind row_kinds[DET_MORE_MAX];
        int total_more = det_build_more_rows(gi, row_kinds, DET_MORE_MAX);
        int row_h = 38, stride = 42;
        int vis = (clip_y1 - clip_y0) / stride;
        if (vis < 1) vis = 1;
        if (g_st.scroll < 0) g_st.scroll = 0;
        if (g_st.scroll >= total_more) g_st.scroll = total_more > 0 ? total_more - 1 : 0;
        int first = 0;
        if (g_st.scroll >= vis) first = g_st.scroll - vis + 1;
        if (first + vis > total_more) first = total_more - vis;
        if (first < 0) first = 0;

        int port_cnt = cdb3_count_port_relations(d);
        int sec_cnt  = csp_secrets_count(gm_id(gi));
        const char *plat_id = gm_plat_id(gi);

        for (int k = 0; k < vis && first + k < total_more; k++) {
            int i = first + k;
            DetMoreRowKind rk = row_kinds[i];
            const char *lbl = "";
            char val[96] = "";
            int is_pos = 0;

            switch (rk) {
                case DET_MORE_SAVESTATE:
                    lbl = "Save States";
                    if (g_det_save_info.has_autosave && g_det_save_info.manual_count > 0)
                        snprintf(val, sizeof(val), pt ? "Auto-Save + %d slots (A: Zerar)" : "Auto-Save + %d slots (A: Fresh)", g_det_save_info.manual_count);
                    else if (g_det_save_info.has_autosave)
                        snprintf(val, sizeof(val), "%s", pt ? "Auto-Save ativo (A: Iniciar do zero)" : "Auto-Save ready (A: Start fresh)");
                    else if (g_det_save_info.manual_count > 0)
                        snprintf(val, sizeof(val), pt ? "%d slot(s) manual" : "%d manual slot(s)", g_det_save_info.manual_count);
                    else if (g_det_save_info.has_sram)
                        snprintf(val, sizeof(val), "%s", pt ? "Save de cartucho (.sav)" : "Cartridge SRAM (.sav)");
                    else
                        snprintf(val, sizeof(val), "%s", pt ? "Nenhum ainda" : "None yet");
                    is_pos = g_det_save_info.has_autosave;
                    break;
                case DET_MORE_CORE:
                    lbl = pt ? "Emulador deste jogo" : "Game emulator (core)";
                    if (ovr && ovr->core_so[0]) snprintf(val, sizeof(val), "%s", emu_core_pretty_label(plat_id, ovr->core_so, pt));
                    else {
                        const char *eff = emu_resolve_core_so(gi);
                        snprintf(val, sizeof(val), "%s (%s)", pt ? "Padrão" : "Default", emu_core_pretty_label(plat_id, eff, pt));
                    }
                    break;
                case DET_MORE_RA: {
                    const RaIndexRec *ra_r = ra_lookup_game(gi);
                    int act_ptbr = gm_use_ptbr(gi);
                    lbl = "RetroAchievements (Casual)";
                    if (ra_r && (ra_r->flags & RA_FLAG_VERIFIED_ROM_SET)) {
                        int unl = ra_user_unlocked_count(ra_r->ra_game_id);
                        const char *rcore = ra_recommended_core_name(ra_r->core_id);
                        if (act_ptbr && !(ra_r->flags & RA_FLAG_PTBR_HASH_SET) && (ra_r->flags & RA_FLAG_ORIG_HASH_SET)) {
                            snprintf(val, sizeof(val), pt ? "PT-BR sem RA · A: Conquistas >" : "PT-BR no RA · A: View list >");
                        } else if (unl >= 0) {
                            snprintf(val, sizeof(val), pt ? "%d/%u · A: Ver conquistas >" : "%d/%u · A: View list >", unl, (unsigned)ra_r->num_achievements);
                            is_pos = 1;
                        } else {
                            snprintf(val, sizeof(val), pt ? "%u conq. · A: Ver conquistas >" : "%u ach. · A: View list >", (unsigned)ra_r->num_achievements);
                            is_pos = 1;
                        }
                    } else if (ra_r && (ra_r->flags & RA_FLAG_DIFF_ROM_NEEDED)) {
                        snprintf(val, sizeof(val), "%s", pt ? "Outra revisão de ROM necessária" : "Different ROM revision needed");
                    } else {
                        snprintf(val, sizeof(val), "%s", pt ? "Hash pendente (verifique no Studio)" : "Hash pending (scan in Studio)");
                    }
                    break;
                }
                case DET_MORE_FILTER:
                    lbl = pt ? "Filtro de vídeo" : "Video filter";
                    if (ovr && ovr->scale_filter >= 0) snprintf(val, sizeof(val), "%s", emu_filter_label(ovr->scale_filter, pt));
                    else snprintf(val, sizeof(val), "%s", pt ? "Padrão Global" : "Global Default");
                    break;
                case DET_MORE_ASPECT:
                    lbl = pt ? "Proporção da tela" : "Aspect ratio";
                    if (ovr && ovr->aspect_mode >= 0) snprintf(val, sizeof(val), "%s", emu_aspect_label(ovr->aspect_mode, pt));
                    else snprintf(val, sizeof(val), "%s", pt ? "Padrão Global" : "Global Default");
                    break;
                case DET_MORE_STATUS:
                    lbl = pt ? "Status pessoal" : "Personal status";
                    snprintf(val, sizeof(val), "%s", st_names[st % 4]);
                    break;
                case DET_MORE_RATING:
                    lbl = pt ? "Sua avaliação" : "Your rating";
                    snprintf(val, sizeof(val), "%d / 5", stars);
                    break;
                case DET_MORE_VERSION_EXP:
                    lbl = T(STR_VERSION_EXPLORER);
                    if (port_cnt > 0)
                        snprintf(val, sizeof(val), "%s (+%d) >", gm_active_edition(gi, d), port_cnt);
                    else
                        snprintf(val, sizeof(val), "%s >", gm_active_edition(gi, d));
                    break;
                case DET_MORE_SHELF:
                    lbl = T(STR_MY_SHELF);
                    snprintf(val, sizeof(val), "%s", gm_in_shelf(gi) ? T(STR_ON) : T(STR_OFF));
                    is_pos = gm_in_shelf(gi);
                    break;
                case DET_MORE_JOURNAL_NOTE:
                    lbl = T(STR_JOURNAL_NOTE);
                    if (je && je->note[0]) snprintf(val, sizeof(val), "%s", je->note);
                    else snprintf(val, sizeof(val), "%s >", T(STR_EDIT_NOTE));
                    break;
                case DET_MORE_SECRETS:
                    lbl = T(STR_SECRETS_LEGENDS);
                    snprintf(val, sizeof(val), "%d >", sec_cnt);
                    break;
                case DET_MORE_HIDE:
                    lbl = pt ? "Ocultar da Biblioteca" : "Hide from Library";
                    snprintf(val, sizeof(val), "%s", gm_hidden(gi) ? T(STR_ON) : T(STR_OFF));
                    break;
                case DET_MORE_COUCH_ORACLE:
                    lbl = pt ? "Copiloto · Estúdio IA" : "Co-Pilot · AI Studio";
                    snprintf(val, sizeof(val), "%s", pt ? "Pitch IA + Misturar >" : "AI Pitch + Mashup >");
                    is_pos = 1;
                    break;
            }

            int ry = clip_y0 + k * stride;
            int foc = (body_foc && g_st.scroll == i);
            draw_card(g_fb, P, 20, ry, content_w - 10, row_h, 8, foc);
            if (foc) draw_focus_ring(g_fb, P, 20, ry, content_w - 10, row_h, 8, 0);
            draw_role_text(g_fb, 34, ry + 9, 230, lbl, P->text, TYPE_ACTION);
            int vw = typo_measure(TYPE_ACTION, val);
            int max_vw = content_w - 270;
            if (vw > max_vw) vw = max_vw;
            uint16_t vc = foc ? P->accent : (is_pos ? P->positive : P->text2);
            draw_role_text(g_fb, 20 + content_w - 24 - vw, ry + 9, vw + 4, val, vc, TYPE_ACTION);
            hit_add(20, ry, content_w - 10, row_h, HIT_DET_MORE_ROW, i, 0);
        }
        draw_scrollbar(g_fb, P, C_W - 14, clip_y0, clip_y1 - clip_y0, first, total_more, vis);
        g_details_max_px = 0;
    }

    /* Footer */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_CONFIRM));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", g_prefs.language == LANG_PT ? "Abas" : "Tabs");
        if (g_prefs.ra_enabled && ra_lookup_game(gi) != NULL)
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", g_prefs.language == LANG_PT ? "Conquistas" : "Achievements");
        else
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "L2", gm_in_shelf(gi) ? T(STR_SHELF_UNPIN) : T(STR_QUICK_PIN));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "D-Pad", T(STR_SCROLL_HINT));
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

/* Full-Screen Non-Blocking Gallery Lightbox (Single 0.375 MiB slot — DB + Personal SD Captures!) */
static void render_lightbox(const CuratorPalette *P) {
    if (!g_lightbox_open || g_lightbox_gi < 0 || g_lightbox_gi >= gm_count()) return;
    const Cdb3Dossier *d = cdb3_render_dossier(g_lightbox_gi, 0);
    int db_gcnt = d ? (int)d->gallery_cnt : 0;
    int total_g = db_gcnt + g_user_shot_cnt;
    if (total_g == 0) { g_lightbox_open = 0; return; }
    if (g_lightbox_idx < 0) g_lightbox_idx = 0;
    if (g_lightbox_idx >= total_g) g_lightbox_idx = total_g - 1;

    fill_rect(g_fb, 0, 0, C_W, C_H, RGB565(12, 16, 22));
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    const char *fp = "", *cap = "", *src = "";
    if (d && g_lightbox_idx < db_gcnt) {
        const Cdb3GalleryItem *im = &d->gallery[g_lightbox_idx];
        fp = c3_dstr(d, im->full_r565_off);
        if (!fp[0]) fp = c3_dstr(d, im->path_off);
        cap = (g_prefs.language == LANG_PT && im->cap_pt_off) ? c3_dstr(d, im->cap_pt_off) : c3_dstr(d, im->cap_en_off);
        if (!cap[0]) cap = gallery_kind_label(im->kind);
        src = c3_dstr(d, im->source_off);
    } else {
        int uk = g_lightbox_idx - db_gcnt;
        if (uk >= 0 && uk < g_user_shot_cnt) {
            fp  = g_user_shots[uk];
            cap = g_prefs.language == LANG_PT ? "Captura pessoal no aparelho" : "Personal gameplay capture";
            src = "SD /screenshots/";
        }
    }
    draw_path_art(g_fb, P, fp, RES_VAR_LIGHTBOX, 40, 44, 560, 344, 0);

    /* Top bar: Title + Counter */
    uint16_t hi = RGB565(112, 215, 199);
    draw_role_text(g_fb, 18, 10, 440, gm_title(g_lightbox_gi), RGB565(242, 246, 250), TYPE_ACTION);
    char cnt[32];
    snprintf(cnt, sizeof(cnt), "%d / %d", g_lightbox_idx + 1, total_g);
    int cw = typo_measure(TYPE_ACTION, cnt);
    draw_role_text(g_fb, C_W - 18 - cw, 10, cw + 4, cnt, hi, TYPE_ACTION);

    /* Bottom caption & source provenance */
    draw_role_text(g_fb, 20, 400, C_W - 40, cap, RGB565(240, 244, 248), TYPE_BODY);
    if (src[0]) draw_role_text(g_fb, 20, 424, C_W - 40, src, RGB565(168, 184, 200), TYPE_BADGE);

    /* Left/Right tap arrows */
    if (total_g > 1) {
        fill_rounded(g_fb, 6, 200, 28, 48, 8, RGB565(28, 36, 48), 220);
        draw_role_text(g_fb, 15, 213, 14, "<", hi, TYPE_SECTION);
        hit_add(0, 160, 44, 128, HIT_LIGHTBOX_NAV, -1, 0);

        fill_rounded(g_fb, C_W - 34, 200, 28, 48, 8, RGB565(28, 36, 48), 220);
        draw_role_text(g_fb, C_W - 25, 213, 14, ">", hi, TYPE_SECTION);
        hit_add(C_W - 44, 160, 44, 128, HIT_LIGHTBOX_NAV, 1, 0);
    }

    char lb_hint[96];
    snprintf(lb_hint, sizeof(lb_hint),
             g_prefs.language == LANG_PT ? "←/→ Trocar imagem  ·  %s Fechar" : "←/→ Switch image  ·  %s Close",
             glyph_back());
    draw_role_text(g_fb, 20, 452, C_W - 40, lb_hint, hi, TYPE_META);
}

#endif /* CURATOR_V5_DETAILS_H */
