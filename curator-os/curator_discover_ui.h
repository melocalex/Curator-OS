/*
 * curator_discover_ui.h — Phase A & B Discovery Modals & Virtual Game Shelf (Curator OS v5.6)
 *
 * Implements:
 *   1. Mystery Cartridge + What Should We Play? (5 presets, 3-pick shortlist, blind clue reveal)
 *   2. Secrets & Legends Drawer (content-gated via CSP1 secrets_pack.bin, zero render I/O)
 *   3. Version Explorer Modal (REL_SAME_WORK_PORT cross-platform ports + Original/PT-BR editions)
 *   4. Virtual Game Shelf (matte shelf ledges, cover cards, status/fav filters, grid/list toggle)
 *
 * ZERO file I/O inside render_*()! All dossier & CSP1 prepares run in input/open handlers.
 */
#ifndef CURATOR_DISCOVER_UI_H
#define CURATOR_DISCOVER_UI_H

/* ---- Shared Phase A/B Modal & View State (minimal .bss footprint) ---- */
static int g_surprise_mystery  = 0; /* 0 = What Should We Play?, 1 = Mystery Cartridge */
static int g_mystery_revealed  = 0; /* 0 = clues only, 1 = revealed */
static int g_mystery_clue_step = 0; /* 0 = Era+Quality, 1 = +Editorial Clue (progressive reveal!) */
static int g_wtp_preset       = 0; /* 0..4 decision presets */
static int g_wtp_picks[3]     = { -1, -1, -1 };
static int g_wtp_count        = 0;
static int g_wtp_sel          = 0; /* 0..2 */
static int g_wtp_focus        = 1; /* 0 = preset strip, 1 = picks, 2 = action row */

static int g_secrets_open      = 0;
static int g_secrets_gi        = -1;
static int g_secrets_sel       = 0;
static int g_secrets_scroll_px = 0;
static int g_secrets_max_px    = 0;

static int g_ver_exp_open      = 0;
static int g_ver_exp_gi        = -1;
static int g_ver_exp_sel       = 0;
static int g_ver_exp_scroll    = 0;
static int g_ver_exp_ports[32];
static int g_ver_exp_cnt       = 0;

static int g_shelf_filter      = 0; /* 0=My Shelf, 1=Playing, 2=Want, 3=Finished, 4=Favorites */
static int g_shelf_grid        = 1; /* 1=Visual Shelf Ledges, 0=List */

/* ---- Quick-Pin Helper (ONLY called from SCR_DETAILS and SCR_LIBRARY sub_tab 1/3/4) ---- */
static void act_toggle_shelf_pin(int gi) {
    if (gi < 0 || gi >= gm_count()) return;
    int nv = !gm_in_shelf(gi);
    gm_set_in_shelf(gi, nv);
    db_save_hidden_and_shelf();
    g_list_dirty = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    show_toast(nv ? T(STR_SHELF_PINNED_TOAST) : T(STR_SHELF_UNPINNED_TOAST));
}

/* ---- What Should We Play? + Mystery Cartridge Helpers ---- */
static int wtp_matches_preset(int gi, int preset) {
    if (gi < 0 || gi >= gm_count()) return 0;
    if (!gm_avail(gi) || gm_hidden(gi)) return 0;
    const char *gen = gm_genre(gi);
    if (preset == 0) {
        /* Quick 10m */
        int is_long = (strcasestr(gen, "RPG") || strcasestr(gen, "Role") ||
                       strcasestr(gen, "Adventure") || strcasestr(gen, "Strategy") ||
                       strcasestr(gen, "Simulation"));
        return !is_long;
    } else if (preset == 1) {
        /* 2P Couch */
        return gm_is_2p(gi);
    } else if (preset == 2) {
        /* Deep Story */
        return (strcasestr(gen, "RPG") || strcasestr(gen, "Role") ||
                strcasestr(gen, "Adventure") || strcasestr(gen, "Strategy"));
    } else if (preset == 3) {
        /* Puzzle & Chill */
        return (strcasestr(gen, "Puzzle") || strcasestr(gen, "Board") ||
                strcasestr(gen, "Card") || strcasestr(gen, "Music") ||
                strcasestr(gen, "Rhythm") || strcasestr(gen, "Quiz") ||
                strcasestr(gen, "Simulation"));
    } else if (preset == 4) {
        /* PT-BR Gems */
        return gm_has_ptbr(gi);
    }
    return 1;
}

static int wtp_is_dup_pick(int gi, const int *picks, int cnt) {
    for (int i = 0; i < cnt; i++) {
        if (picks[i] == gi) return 1;
        if (strcasecmp(gm_title(picks[i]), gm_title(gi)) == 0) return 1;
    }
    return 0;
}

static void wtp_build_picks(void) {
    g_wtp_count = 0;
    g_wtp_picks[0] = g_wtp_picks[1] = g_wtp_picks[2] = -1;
    int n = gm_count();
    if (n <= 0) return;

    g_rng_state = g_rng_state * 1664525u + 1013904223u;
    int start = (int)((g_rng_state >> 8) % (unsigned)n);
    int stride = n % 37 ? 37 : 1;

    /* Pass 0: matching preset + covered + classic/gem/masterpiece + unplayed */
    /* Pass 1: matching preset + covered */
    /* Pass 2: matching preset (any) */
    /* Never label an unrelated fallback as a two-player or translated game. */
    for (int pass = 0; pass < 3 && g_wtp_count < 3; pass++) {
        for (int k = 0; k < n && g_wtp_count < 3; k++) {
            int gi = (int)(((unsigned)start + (unsigned)k * (unsigned)stride) % (unsigned)n);
            if (!gm_avail(gi) || gm_hidden(gi)) continue;
            if (wtp_is_dup_pick(gi, g_wtp_picks, g_wtp_count)) continue;
            if (!wtp_matches_preset(gi, g_wtp_preset)) continue;
            if (pass < 2 && !gm_has_cover(gi)) continue;
            if (pass == 0 && !(gm_is_classic(gi) || gm_is_masterpiece(gi) || gm_is_gem(gi))) continue;
            g_wtp_picks[g_wtp_count++] = gi;
        }
    }
    /* No dossier preload: the What-to-Play cards only use the resident index, and Play / Details load
     * their own dossier. Preloading 3 here cost 3 SD reads per reroll and evicted useful cache slots. */
    if (g_wtp_sel >= g_wtp_count) g_wtp_sel = g_wtp_count > 0 ? g_wtp_count - 1 : 0;
}

static int g_mystery_seen[32];
static int g_mystery_seen_cnt = 0;

static int mystery_was_seen(int gi) {
    for (int i = 0; i < g_mystery_seen_cnt; i++) {
        if (g_mystery_seen[i] == gi) return 1;
    }
    return 0;
}

static void mystery_mark_seen(int gi) {
    if (gi < 0) return;
    if (g_mystery_seen_cnt < 32) {
        g_mystery_seen[g_mystery_seen_cnt++] = gi;
    } else {
        memmove(&g_mystery_seen[0], &g_mystery_seen[1], 31 * sizeof(int));
        g_mystery_seen[31] = gi;
    }
}

static void mystery_pick_next(void) {
    /* Experience E: Surprise Me — Hidden Gem Edition!
     * Pull primarily from Hidden Gems Radar (local available ROMs, avoiding repeats). */
    int chosen = -1;
    int rcnt = v6_disc_radar_count();
    if (rcnt > 0) {
        int cands[180], ccnt = 0;
        for (int i = 0; i < rcnt && ccnt < 180; i++) {
            const V6RadarItem *ri = v6_disc_radar_get(i);
            if (!ri || ri->game_idx >= (uint16_t)gm_count()) continue;
            int gi = (int)ri->game_idx;
            if (!gm_avail(gi) || gm_hidden(gi) || gi == g_surprise_game_idx) continue;
            if (!mystery_was_seen(gi)) cands[ccnt++] = gi;
        }
        if (ccnt == 0) {
            /* Reset ring buffer if player already cycled through all Radar gems */
            g_mystery_seen_cnt = 0;
            for (int i = 0; i < rcnt && ccnt < 180; i++) {
                const V6RadarItem *ri = v6_disc_radar_get(i);
                if (!ri || ri->game_idx >= (uint16_t)gm_count()) continue;
                int gi = (int)ri->game_idx;
                if (gm_avail(gi) && !gm_hidden(gi) && gi != g_surprise_game_idx) cands[ccnt++] = gi;
            }
        }
        if (ccnt > 0) {
            g_rng_state = g_rng_state * 1664525u + 1013904223u;
            chosen = cands[(g_rng_state >> 8) % (unsigned)ccnt];
        }
    }
    if (chosen < 0) chosen = pick_surprise_gem(g_surprise_game_idx);
    g_surprise_game_idx = chosen;
    mystery_mark_seen(chosen);
    if (g_surprise_game_idx >= 0) (void)cdb3_get_dossier(g_surprise_game_idx);
    g_mystery_revealed = 0;
    g_mystery_clue_step = 0;
    g_surprise_btn = 0;
    ui_trigger_stage_fade();
}

static void open_surprise_modal(void) {
    if (gm_count() <= 0) return;
    if (g_surprise_mystery) {
        mystery_pick_next();
        if (g_surprise_game_idx < 0) return;
    } else {
        wtp_build_picks();
        /* An empty preset can still switch to another style with L/R. */
        g_wtp_focus = 1;
        g_wtp_sel = 0;
    }
    g_surprise_btn = 0;
    g_surprise_open = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void open_what_to_play_modal(int preset) {
    if (preset >= 0 && preset < 5) g_wtp_preset = preset;
    g_surprise_mystery = 0;
    open_surprise_modal();
}

static void open_mystery_modal(void) {
    g_surprise_mystery = 1;
    open_surprise_modal();
}

/* Masks any title word (>= 4 chars) inside a mystery clue so it never spoils the reveal! */
static void mystery_mask_clue(const char *src, const char *title, char *out, size_t sz) {
    if (!out || sz == 0) return;
    if (!src || !*src) { out[0] = '\0'; return; }
    snprintf(out, sz, "%s", src);
    if (!title || !*title) return;

    char twords[8][32];
    int tw_cnt = 0;
    const char *p = title;
    while (*p && tw_cnt < 8) {
        while (*p && !isalnum((unsigned char)*p)) p++;
        const char *ws = p;
        while (*p && isalnum((unsigned char)*p)) p++;
        int wl = (int)(p - ws);
        if (wl >= 4 && wl < 31) {
            memcpy(twords[tw_cnt], ws, (size_t)wl);
            twords[tw_cnt][wl] = '\0';
            tw_cnt++;
        }
    }
    for (int w = 0; w < tw_cnt; w++) {
        size_t wlen = strlen(twords[w]);
        char *hit;
        while ((hit = strcasestr(out, twords[w])) != NULL) {
            size_t tail_len = strlen(hit + wlen);
            if ((size_t)(hit - out) + 4u + tail_len + 1u <= sz) {
                memmove(hit + 4, hit + wlen, tail_len + 1u);
                memcpy(hit, "____", 4);
            } else {
                memset(hit, '_', wlen);
                break;
            }
        }
    }
}

static void draw_reason_badge_pill(const CuratorPalette *P, int x, int y, const char *lbl, uint16_t bg, uint16_t fg, int max_right) {
    int bw = typo_measure(TYPE_BADGE, lbl) + 12;
    if (x + bw > max_right) return;
    fill_rounded(g_fb, x, y, bw, 18, 5, bg, 255);
    draw_role_text(g_fb, x + 6, y + 2, bw - 8, lbl, fg, TYPE_BADGE);
}

static void render_surprise_modal(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    modal_scrim(g_fb, P, P->is_hc ? 240 : 185);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    int mw = 596, mh = 408, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    /* Top modal title + Mode toggle pill (What Should We Play? <-> Mystery Cartridge) */
    const char *hdr_title = g_surprise_mystery ? T(STR_MYSTERY_MODE) : T(STR_WHAT_TO_PLAY);
    draw_role_text(g_fb, mx + 20, my + 12, 310, hdr_title, P->accent, TYPE_SECTION);

    const char *mode_lbl = g_surprise_mystery
        ? (pt ? "L2 · O Que Jogar?" : "L2 · What to Play?")
        : (pt ? "L2 · Cartucho Misterioso" : "L2 · Mystery Mode");
    int mpw = typo_measure(TYPE_BADGE, mode_lbl) + 18;
    int mpx = mx + mw - 20 - mpw;
    fill_rounded(g_fb, mpx, my + 12, mpw, 24, 6, P->raised, 255);
    stroke_rounded(g_fb, mpx, my + 12, mpw, 24, 6, 1, P->accent);
    draw_role_text(g_fb, mpx + 9, my + 16, mpw - 14, mode_lbl, P->accent, TYPE_BADGE);
    hit_add(mpx, my + 12, mpw, 24, HIT_SURPRISE_MODE_TOGGLE, 0, 0);

    if (g_surprise_mystery) {
        /* ---- MYSTERY CARTRIDGE MODE ---- */
        int gi = g_surprise_game_idx;
        if (gi < 0 || gi >= gm_count()) return;
        const Cdb3Dossier *sd = cdb3_render_dossier(gi, 0);
        uint16_t pacc = platform_accent_color(gm_plat_id(gi), P->is_dark);

        if (!g_mystery_revealed) {
            /* Blind Clue State: Mysterious Cartridge Silhouette + Progressive Verifiable Clues */
            int cw = 166, ch = 236, cx = mx + 22, cy = my + 50;
            draw_platform_motif(g_fb, P, gm_plat_id(gi), cx, cy, cw, ch);
            stroke_rounded(g_fb, cx, cy, cw, ch, 10, 2, pacc);
            int qw = typo_measure(TYPE_HERO_TITLE, "???");
            draw_role_text(g_fb, cx + (cw - qw) / 2, cy + ch - 68, cw - 16, "???", P->focus, TYPE_HERO_TITLE);
            int uw = typo_measure(TYPE_BADGE, T(STR_MYSTERY_UNIDENTIFIED));
            if (uw > cw - 16) uw = cw - 16;
            draw_role_text(g_fb, cx + (cw - uw) / 2, cy + ch - 30, cw - 16, T(STR_MYSTERY_UNIDENTIFIED), P->text2, TYPE_BADGE);

            int rx = cx + cw + 18, rw = mx + mw - 22 - rx;
            /* Clue 1: Era & Console */
            char clue1[96];
            int yr = gm_year(gi);
            if (yr > 0) snprintf(clue1, sizeof(clue1), "%s  ·  %d", gm_plat_name(gi), yr);
            else        snprintf(clue1, sizeof(clue1), "%s", gm_plat_name(gi));
            fill_rounded(g_fb, rx, cy, rw, 52, 8, P->raised, 255);
            fill_rect(g_fb, rx, cy + 8, 3, 36, pacc);
            draw_role_text(g_fb, rx + 12, cy + 7, rw - 24, T(STR_MYSTERY_CLUE_ERA), P->accent, TYPE_BADGE);
            draw_role_text(g_fb, rx + 12, cy + 25, rw - 24, clue1, P->text, TYPE_ACTION);

            /* Clue 2: Controlled Discovery Qualities (from Discovery Vault!) */
            const V6RadarItem *rad_i = v6_disc_radar_find_game(gi);
            const V6GameDisc  *gd_i  = v6_disc_for_game(gi);
            const char *gen = gm_genre(gi);
            char qbuf[112] = "";
            if (rad_i) v6_format_qual_list(rad_i->qual_mask, pt, 2, qbuf, sizeof(qbuf));
            else if (gd_i) v6_format_qual_list(gd_i->comm_qual_mask | gd_i->edit_qual_mask, pt, 2, qbuf, sizeof(qbuf));
            const char *dev = sd && sd->dev_off ? c3_dstr(sd, sd->dev_off) : gm_dev(gi);
            char clue2[160];
            if (qbuf[0])          snprintf(clue2, sizeof(clue2), "%s", qbuf);
            else if (gen[0] && dev[0]) snprintf(clue2, sizeof(clue2), "%s  ·  %s", gen, dev);
            else if (gen[0])      snprintf(clue2, sizeof(clue2), "%s", gen);
            else if (dev[0])      snprintf(clue2, sizeof(clue2), "%s", dev);
            else                  snprintf(clue2, sizeof(clue2), "%s", pt ? "Arquivo verificado" : "Verified archive");
            fill_rounded(g_fb, rx, cy + 60, rw, 52, 8, P->raised, 255);
            fill_rect(g_fb, rx, cy + 68, 3, 36, P->positive);
            draw_role_text(g_fb, rx + 12, cy + 67, rw - 24,
                           rad_i ? (pt ? "PISTA 2 · QUALIDADE DO COFRE" : "CLUE 2 · VAULT SIGNATURE QUALITY")
                                 : T(STR_MYSTERY_CLUE_GENRE),
                           rad_i ? P->positive : P->accent, TYPE_BADGE);
            draw_role_text(g_fb, rx + 12, cy + 85, rw - 24, clue2, P->text, TYPE_ACTION);

            /* Clue 3: Masked Vault Editorial Headline / Archival Clue (progressive unlock via R1/X or shown cleanly!) */
            const char *raw_hint = "";
            if (rad_i) {
                raw_hint = pt ? v6_disc_str(rad_i->why_pt_off) : v6_disc_str(rad_i->why_en_off);
            }
            if (!raw_hint[0] && sd) {
                raw_hint = (pt && sd->trivia_pt_off) ? c3_dstr(sd, sd->trivia_pt_off)
                         : (sd->trivia_en_off)       ? c3_dstr(sd, sd->trivia_en_off)
                         : (pt && sd->hook_pt_off)   ? c3_dstr(sd, sd->hook_pt_off)
                         :                             c3_dstr(sd, sd->hook_en_off);
            }
            char masked[220];
            if (raw_hint[0]) {
                mystery_mask_clue(raw_hint, gm_title(gi), masked, sizeof(masked));
            } else {
                snprintf(masked, sizeof(masked), "%s%s%s",
                         gm_is_masterpiece(gi) ? (pt ? "Obra-prima do acervo" : "Library Masterpiece")
                         : gm_is_classic(gi)   ? (pt ? "Clássico do catálogo" : "Catalog Classic")
                                               : (pt ? "Disponível neste aparelho" : "Available on this device"),
                         gm_has_ptbr(gi) ? " · PT-BR" : "",
                         gm_is_2p(gi) ? " · 2P" : "");
            }
            fill_rounded(g_fb, rx, cy + 120, rw, 114, 8, P->raised, 255);
            fill_rect(g_fb, rx, cy + 128, 3, 98, P->focus);
            draw_role_text(g_fb, rx + 12, cy + 128, rw - 24,
                           g_mystery_clue_step > 0 ? (pt ? "PISTA 3 · EVIDÊNCIA COMPLETA" : "CLUE 3 · FULL EVIDENCE REVEALED")
                                                   : T(STR_MYSTERY_CLUE_HINT),
                           P->focus, TYPE_BADGE);
            draw_role_wrapped_clean(g_fb, rx + 12, cy + 148, rw - 24, 3, masked, P->text, TYPE_BODY, cy + 146, cy + 210);
            if (g_mystery_clue_step > 0 && rad_i) {
                const char *ev = pt ? v6_disc_str(rad_i->evid_pt_off) : v6_disc_str(rad_i->evid_en_off);
                draw_role_text(g_fb, rx + 12, cy + 212, rw - 24, ev, P->positive, TYPE_BADGE);
            } else {
                draw_role_text(g_fb, rx + 12, cy + 212, rw - 24,
                               pt ? "R1 · Revelar evidência extra  ·  A · Abrir cartucho!"
                                  : "R1 · Reveal extra evidence  ·  A · Flip cartridge!",
                               P->text2, TYPE_BADGE);
            }

            /* Action buttons */
            int by = my + mh - 74;
            draw_primary_btn(g_fb, P, mx + 22, by, 210, 36, T(STR_MYSTERY_REVEAL), g_surprise_btn == 0, 0);
            hit_add(mx + 22, by, 210, 36, HIT_MYSTERY_BTN, 0, 0);
            draw_secondary_btn(g_fb, P, mx + 244, by, 180, 36, T(STR_MYSTERY_NEXT), g_surprise_btn == 1, 0);
            hit_add(mx + 244, by, 180, 36, HIT_MYSTERY_BTN, 2, 0);
        } else {
            /* Revealed State: FULL-BLEED GAMEPLAY STAGE BACKDROP INSIDE THE MODAL + FRAMED COVER! */
            draw_game_stage_backdrop(g_fb, P, gi, mx + 6, my + 44, mw - 12, 248, 1);
            int cw = 152, ch = 200, cx = mx + 22, cy = my + 58;
            fill_rounded(g_fb, cx - 3, cy - 3, cw + 6, ch + 6, 6, P->surface, 205);
            draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cx, cy, cw, ch, 0);

            int rx = cx + cw + 18, rw = mx + mw - 22 - rx;
            draw_role_wrapped(g_fb, rx, cy, rw, 2, gm_title(gi), P->text, TYPE_HERO_TITLE, cy, cy + 66);
            char sub[128];
            int yr = gm_year(gi);
            const char *dev = sd && sd->dev_off ? c3_dstr(sd, sd->dev_off) : gm_dev(gi);
            if (yr > 0 && dev[0]) snprintf(sub, sizeof(sub), "%s  ·  %s  ·  %d", gm_plat_name(gi), dev, yr);
            else if (yr > 0)      snprintf(sub, sizeof(sub), "%s  ·  %d", gm_plat_name(gi), yr);
            else                  snprintf(sub, sizeof(sub), "%s", gm_plat_name(gi));
            draw_role_text(g_fb, rx, cy + 68, rw, sub, P->text2, TYPE_META);

            /* Honest trait badges */
            int bx = rx, by_b = cy + 92;
            if (gm_is_2p(gi)) {
                draw_reason_badge_pill(P, bx, by_b, T(STR_BADGE_2P), P->raised, P->accent, rx + rw);
                bx += typo_measure(TYPE_BADGE, T(STR_BADGE_2P)) + 18;
            }
            if (gm_has_ptbr(gi)) {
                draw_reason_badge_pill(P, bx, by_b, T(STR_BADGE_PTBR), P->positive_bg, P->positive, rx + rw);
                bx += typo_measure(TYPE_BADGE, T(STR_BADGE_PTBR)) + 18;
            }
            if (gm_playtime(gi) == 0 && gm_recent_rank(gi) == 0) {
                draw_reason_badge_pill(P, bx, by_b, T(STR_BADGE_UNPLAYED), P->raised, P->text2, rx + rw);
                bx += typo_measure(TYPE_BADGE, T(STR_BADGE_UNPLAYED)) + 18;
            }
            if (gm_is_classic(gi) || gm_is_masterpiece(gi)) {
                draw_reason_badge_pill(P, bx, by_b, T(STR_BADGE_CLASSIC), P->warning_bg, P->warning, rx + rw);
            }

            const char *hk = sd ? ((pt && sd->hook_pt_off) ? c3_dstr(sd, sd->hook_pt_off) : c3_dstr(sd, sd->hook_en_off)) : "";
            draw_role_wrapped_clean(g_fb, rx, cy + 122, rw, 3, hk[0] ? hk : T(STR_ESSENTIAL_CLASSICS), P->text, TYPE_BODY, cy + 120, cy + ch - 4);

            int by = my + mh - 74;
            int avail = gm_avail(gi);
            if (avail) {
                draw_primary_btn(g_fb, P, mx + 22, by, 148, 36, T(STR_PLAY), g_surprise_btn == 0, 0);
                hit_add(mx + 22, by, 148, 36, HIT_MYSTERY_BTN, 0, 0);
                draw_secondary_btn(g_fb, P, mx + 182, by, 168, 36, T(STR_GAME_DETAILS), g_surprise_btn == 1, 0);
                hit_add(mx + 182, by, 168, 36, HIT_MYSTERY_BTN, 1, 0);
                draw_secondary_btn(g_fb, P, mx + 362, by, 174, 36, T(STR_MYSTERY_NEXT), g_surprise_btn == 2, 0);
                hit_add(mx + 362, by, 174, 36, HIT_MYSTERY_BTN, 2, 0);
            } else {
                draw_primary_btn(g_fb, P, mx + 22, by, 180, 36, T(STR_GAME_DETAILS), g_surprise_btn == 0 || g_surprise_btn == 1, 0);
                hit_add(mx + 22, by, 180, 36, HIT_MYSTERY_BTN, 1, 0);
                draw_secondary_btn(g_fb, P, mx + 214, by, 180, 36, T(STR_MYSTERY_NEXT), g_surprise_btn == 2, 0);
                hit_add(mx + 214, by, 180, 36, HIT_MYSTERY_BTN, 2, 0);
            }
        }
        draw_role_text(g_fb, mx + 22, my + mh - 28, mw - 44,
                       pt ? "A Confirmar  ·  Y Detalhes  ·  SEL Próximo  ·  L2 Modo  ·  B Fechar"
                          : "A Confirm  ·  Y Details  ·  SEL Next  ·  L2 Mode  ·  B Close",
                       P->text2, TYPE_BADGE);
        return;
    }

    /* ---- WHAT SHOULD WE PLAY? (5 Presets + 3-Pick Shortlist) ---- */
    static const StrId preset_ids[5] = {
        STR_PRESET_QUICK10, STR_PRESET_COUCH2P, STR_PRESET_DEEP_STORY, STR_PRESET_PUZZLE_CHILL, STR_PRESET_PTBR_GEMS
    };
    int py = my + 48, px = mx + 20;
    for (int p = 0; p < 5; p++) {
        const char *plbl = T(preset_ids[p]);
        int pw = typo_measure(TYPE_BADGE, plbl) + 16;
        int act = (g_wtp_preset == p);
        int foc = (g_wtp_focus == 0 && act);
        fill_rounded(g_fb, px, py, pw, 26, 6, act ? P->accent : P->raised, 255);
        if (foc) draw_focus_ring(g_fb, P, px, py, pw, 26, 6, act);
        draw_role_text(g_fb, px + 8, py + 5, pw - 12, plbl, act ? P->on_accent : P->text, TYPE_BADGE);
        hit_add(px, py, pw, 26, HIT_WTP_PRESET, p, 0);
        px += pw + 8;
    }

    if (!g_wtp_count) {
        draw_role_text(g_fb, mx + 20, py + 70, mw - 40,
                       pt ? "Sem jogos neste estilo. Use L/R para trocar." : "No matches. Use L/R to change styles.",
                       P->text, TYPE_ACTION);
        return;
    }
    /* 3-Pick Shortlist Cards */
    int cy = py + 38, ch = 236;
    int gap = 12, cw = (mw - 40 - gap * 2) / 3;
    for (int k = 0; k < g_wtp_count && k < 3; k++) {
        int gi = g_wtp_picks[k];
        if (gi < 0 || gi >= gm_count()) continue;
        int cx = mx + 20 + k * (cw + gap);
        int foc = (g_wtp_focus == 1 && g_wtp_sel == k);
        int sel = (g_wtp_sel == k);
        draw_card(g_fb, P, cx, cy, cw, ch, 10, sel);
        if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);
        else if (sel) stroke_rounded(g_fb, cx, cy, cw, ch, 10, 1, P->accent);

        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cx + 10, cy + 10, cw - 20, 126, 0);
        draw_role_wrapped(g_fb, cx + 10, cy + 142, cw - 20, 2, gm_title(gi), P->text, TYPE_ACTION, cy + 140, cy + 186);

        char sub[64];
        int yr = gm_year(gi);
        if (yr > 0) snprintf(sub, sizeof(sub), "%s · %d", gm_plat_name(gi), yr);
        else        snprintf(sub, sizeof(sub), "%s", gm_plat_name(gi));
        draw_role_text(g_fb, cx + 10, cy + 188, cw - 20, sub, P->text2, TYPE_BADGE);

        /* Up to 2 honest reason badges */
        int bx = cx + 10, by_b = cy + 208;
        int bcnt = 0;
        if (gm_is_2p(gi) && bcnt < 2) {
            draw_reason_badge_pill(P, bx, by_b, T(STR_BADGE_2P), P->raised, P->accent, cx + cw - 8);
            bx += typo_measure(TYPE_BADGE, T(STR_BADGE_2P)) + 16; bcnt++;
        }
        if (gm_has_ptbr(gi) && bcnt < 2) {
            draw_reason_badge_pill(P, bx, by_b, T(STR_BADGE_PTBR), P->positive_bg, P->positive, cx + cw - 8);
            bx += typo_measure(TYPE_BADGE, T(STR_BADGE_PTBR)) + 16; bcnt++;
        }
        if (gm_playtime(gi) == 0 && gm_recent_rank(gi) == 0 && bcnt < 2) {
            draw_reason_badge_pill(P, bx, by_b, T(STR_BADGE_UNPLAYED), P->raised, P->text2, cx + cw - 8);
            bx += typo_measure(TYPE_BADGE, T(STR_BADGE_UNPLAYED)) + 16; bcnt++;
        }
        if ((gm_is_classic(gi) || gm_is_masterpiece(gi)) && bcnt < 2) {
            draw_reason_badge_pill(P, bx, by_b, T(STR_BADGE_CLASSIC), P->warning_bg, P->warning, cx + cw - 8);
        }

        hit_add(cx, cy, cw, ch, HIT_WTP_PICK, k, 0);
    }

    /* Action buttons row */
    int ay = cy + ch + 12;
    int sel_gi = (g_wtp_sel >= 0 && g_wtp_sel < g_wtp_count) ? g_wtp_picks[g_wtp_sel] : -1;
    int avail = (sel_gi >= 0 && gm_avail(sel_gi));
    if (avail) {
        draw_primary_btn(g_fb, P, mx + 20, ay, 166, 34, T(STR_PLAY), g_wtp_focus == 2 && g_surprise_btn == 0, 0);
        hit_add(mx + 20, ay, 166, 34, HIT_WTP_ACTION, 0, 0);
    } else {
        draw_secondary_btn(g_fb, P, mx + 20, ay, 166, 34, T(STR_GAME_DETAILS), g_wtp_focus == 2 && g_surprise_btn == 0, 0);
        hit_add(mx + 20, ay, 166, 34, HIT_WTP_ACTION, 1, 0);
    }
    draw_secondary_btn(g_fb, P, mx + 198, ay, 174, 34, T(STR_GAME_DETAILS), g_wtp_focus == 2 && g_surprise_btn == 1, 0);
    hit_add(mx + 198, ay, 174, 34, HIT_WTP_ACTION, 1, 0);
    draw_secondary_btn(g_fb, P, mx + 384, ay, 192, 34, T(STR_REROLL_PICKS), g_wtp_focus == 2 && g_surprise_btn == 2, 0);
    hit_add(mx + 384, ay, 192, 34, HIT_WTP_ACTION, 2, 0);

    int fy = my + mh - 26;
    int fx = draw_action_hint(g_fb, P, mx + 20, fy, glyph_confirm(), g_wtp_focus == 1 ? T(STR_PLAY) : T(STR_CONFIRM));
    fx = draw_action_hint(g_fb, P, fx, fy, "Y", pt ? "Detalhes" : "Details");
    fx = draw_action_hint(g_fb, P, fx, fy, "L/R", pt ? "Estilo" : "Style");
    fx = draw_action_hint(g_fb, P, fx, fy, "SEL", pt ? "Sortear" : "Shuffle");
    fx = draw_action_hint(g_fb, P, fx, fy, "L2", pt ? "Mistério" : "Mystery");
    draw_action_hint(g_fb, P, fx, fy, glyph_back(), T(STR_BACK));
}

/* ---- Secrets & Legends Drawer (Content-Gated CSP1 Reader, Zero Render I/O) ---- */
static void open_secrets_drawer(int gi) {
    if (gi < 0 || gi >= gm_count()) return;
    (void)csp_secrets_prepare(gm_id(gi));
    g_secrets_gi = gi;
    g_secrets_sel = 0;
    g_secrets_scroll_px = 0;
    g_secrets_max_px = 0;
    g_secrets_open = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static const char *secret_tag_label(uint8_t tag) {
    if (tag == CSP_SEC_VERIFIED_CODE)      return T(STR_TAG_VERIFIED_CODE);
    if (tag == CSP_SEC_REGIONAL_DIFF)      return T(STR_TAG_REGIONAL_DIFF);
    if (tag == CSP_SEC_UNCONFIRMED_DEBUNKED) return T(STR_TAG_UNCONFIRMED);
    return T(STR_TAG_VERIFIED_FACT);
}

static uint16_t secret_tag_fg(const CuratorPalette *P, uint8_t tag) {
    if (tag == CSP_SEC_VERIFIED_CODE)        return P->positive;
    if (tag == CSP_SEC_REGIONAL_DIFF)        return P->accent;
    if (tag == CSP_SEC_UNCONFIRMED_DEBUNKED) return P->warning;
    return P->text;
}

static uint16_t secret_tag_bg(const CuratorPalette *P, uint8_t tag) {
    if (tag == CSP_SEC_VERIFIED_CODE)        return P->positive_bg;
    if (tag == CSP_SEC_UNCONFIRMED_DEBUNKED) return P->warning_bg;
    return P->raised;
}

static void render_secrets_drawer(const CuratorPalette *P) {
    if (!g_secrets_open || g_secrets_gi < 0 || g_secrets_gi >= gm_count()) return;
    int pt = (g_prefs.language == LANG_PT);
    int gi = g_secrets_gi;
    int cnt = csp_secrets_count(gm_id(gi));
    if (cnt > 0 && g_secrets_sel >= cnt) g_secrets_sel = cnt - 1;
    if (g_secrets_sel < 0) g_secrets_sel = 0;

    modal_scrim(g_fb, P, P->is_hc ? 240 : 195);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    int mw = 584, mh = 412, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);
    fill_rounded(g_fb, mx, my, 5, mh, 2, P->accent, 255);

    draw_role_text(g_fb, mx + 20, my + 12, 340, T(STR_SECRETS_LEGENDS), P->accent, TYPE_SECTION);
    if (cnt > 0) {
        char cbuf[32];
        snprintf(cbuf, sizeof(cbuf), "%d / %d", g_secrets_sel + 1, cnt);
        int cw = typo_measure(TYPE_ACTION, cbuf);
        draw_role_text(g_fb, mx + mw - 20 - cw, my + 14, cw + 4, cbuf, P->text2, TYPE_ACTION);
    }
    draw_role_text(g_fb, mx + 20, my + 38, mw - 40, gm_title(gi), P->text, TYPE_ACTION);
    fill_rect(g_fb, mx + 16, my + 64, mw - 32, 1, P->separator);

    int clip_y0 = my + 74, clip_y1 = my + mh - 40;
    int view_h = clip_y1 - clip_y0;
    if (cnt <= 0) {
        draw_role_wrapped(g_fb, mx + 20, clip_y0 + 12, mw - 40, 3, T(STR_NO_SECRETS_YET), P->text2, TYPE_BODY, clip_y0, clip_y1);
        g_secrets_max_px = 0;
    } else {
        CspSecretView sv;
        if (!csp_secrets_get(gm_id(gi), g_secrets_sel, &sv)) {
            draw_role_wrapped(g_fb, mx + 20, clip_y0 + 12, mw - 40, 3, T(STR_NO_SECRETS_YET), P->text2, TYPE_BODY, clip_y0, clip_y1);
            g_secrets_max_px = 0;
        } else {
            int cy = clip_y0 - g_secrets_scroll_px;
            int start_y = cy;

            /* Tag pill */
            const char *tlbl = secret_tag_label(sv.tag);
            int tw = typo_measure(TYPE_BADGE, tlbl) + 16;
            if (cy + 24 > clip_y0 && cy < clip_y1) {
                fill_rounded(g_fb, mx + 20, cy, tw, 22, 6, secret_tag_bg(P, sv.tag), 255);
                draw_role_text(g_fb, mx + 28, cy + 4, tw - 12, tlbl, secret_tag_fg(P, sv.tag), TYPE_BADGE);
            }
            cy += 30;

            /* Platform & Revision line */
            char pr[160];
            if (sv.platform[0] && sv.revision[0]) snprintf(pr, sizeof(pr), "%s: %s · %s", T(STR_SECRET_PLATFORM_REV), sv.platform, sv.revision);
            else if (sv.platform[0])             snprintf(pr, sizeof(pr), "%s: %s", T(STR_SECRET_PLATFORM_REV), sv.platform);
            else                                 snprintf(pr, sizeof(pr), "%s: %s", T(STR_SECRET_PLATFORM_REV), sv.revision);
            if (cy + 20 > clip_y0 && cy < clip_y1)
                draw_role_text(g_fb, mx + 20, cy, mw - 48, pr, P->text2, TYPE_META);
            cy += 24;

            /* Honest language fallback notice if PT-BR text is absent */
            const char *body = (pt && sv.text_pt[0]) ? sv.text_pt : sv.text_en;
            if (pt && !sv.text_pt[0] && sv.text_en[0]) {
                if (cy + 20 > clip_y0 && cy < clip_y1)
                    draw_role_text(g_fb, mx + 20, cy, mw - 48, T(STR_ARTICLE_EN_FALLBACK), P->warning, TYPE_BADGE);
                cy += 22;
            }

            if (body[0]) {
                cy += draw_role_wrapped(g_fb, mx + 20, cy, mw - 48, 0, body, P->text, TYPE_BODY, clip_y0, clip_y1);
                cy += 12;
            }

            if (sv.source_url[0]) {
                char sl[256];
                snprintf(sl, sizeof(sl), "%s: %s", T(STR_SECRET_SOURCE), sv.source_url);
                cy += draw_role_wrapped(g_fb, mx + 20, cy, mw - 48, 2, sl, P->text2, TYPE_BADGE, clip_y0, clip_y1);
            }

            int total_h = cy - start_y + 10;
            g_secrets_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
            if (g_secrets_scroll_px > g_secrets_max_px) g_secrets_scroll_px = g_secrets_max_px;
            draw_scrollbar(g_fb, P, mx + mw - 14, clip_y0, view_h, g_secrets_scroll_px, total_h, view_h);
        }
    }

    draw_role_text(g_fb, mx + 20, my + mh - 28, mw - 40,
                   cnt > 1 ? (pt ? "←/→ Registro  ·  ↑/↓ Rolar  ·  B Fechar" : "←/→ Record  ·  ↑/↓ Scroll  ·  B Close")
                           : (pt ? "↑/↓ Rolar  ·  B Fechar" : "↑/↓ Scroll  ·  B Close"),
                   P->text2, TYPE_BADGE);
}

/* ---- Version Explorer Modal (REL_SAME_WORK_PORT + Original/PT-BR Edition Switcher) ---- */
static void open_version_explorer(int gi) {
    if (gi < 0 || gi >= gm_count()) return;
    const Cdb3Dossier *d = cdb3_get_dossier(gi);
    g_ver_exp_cnt = d ? cdb3_get_port_relations(d, g_ver_exp_ports, 32) : 0;
    g_ver_exp_gi = gi;
    g_ver_exp_sel = 0;
    g_ver_exp_scroll = 0;
    g_ver_exp_open = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void render_version_explorer_modal(const CuratorPalette *P) {
    if (!g_ver_exp_open || g_ver_exp_gi < 0 || g_ver_exp_gi >= gm_count()) return;
    int pt = (g_prefs.language == LANG_PT);
    int gi = g_ver_exp_gi;
    const Cdb3Dossier *d = cdb3_render_dossier(gi, 0);

    modal_scrim(g_fb, P, P->is_hc ? 240 : 195);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    int mw = 592, mh = 408, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    draw_role_text(g_fb, mx + 20, my + 12, mw - 40, T(STR_VERSION_EXPLORER), P->accent, TYPE_SECTION);
    draw_role_text(g_fb, mx + 20, my + 38, mw - 40, gm_title(gi), P->text, TYPE_ACTION);

    int total_rows = 1 + g_ver_exp_cnt;
    if (g_ver_exp_sel >= total_rows) g_ver_exp_sel = total_rows - 1;
    if (g_ver_exp_sel < 0) g_ver_exp_sel = 0;

    int ly = my + 66, lh = mh - 104, row_h = 68, stride = 74;
    int vis = lh / stride;
    if (vis < 1) vis = 1;
    if (g_ver_exp_sel < g_ver_exp_scroll) g_ver_exp_scroll = g_ver_exp_sel;
    if (g_ver_exp_sel >= g_ver_exp_scroll + vis) g_ver_exp_scroll = g_ver_exp_sel - vis + 1;

    for (int i = 0; i < vis && g_ver_exp_scroll + i < total_rows; i++) {
        int r = g_ver_exp_scroll + i;
        int tgi = (r == 0) ? gi : g_ver_exp_ports[r - 1];
        if (tgi < 0 || tgi >= gm_count()) continue;
        int ry = ly + i * stride;
        int foc = (g_ver_exp_sel == r);
        uint16_t pacc = platform_accent_color(gm_plat_id(tgi), P->is_dark);

        fill_rounded(g_fb, mx + 18, ry, mw - 42, row_h, 9, foc ? P->raised : P->canvas, 255);
        fill_rounded(g_fb, mx + 18, ry, 5, row_h, 2, pacc, 255);
        if (foc) draw_focus_ring(g_fb, P, mx + 18, ry, mw - 42, row_h, 9, 0);

        draw_game_cover(g_fb, P, tgi, RES_VAR_THUMB, mx + 28, ry + 6, 48, row_h - 12, 1);

        int tx = mx + 86, tw = mw - 120;
        char top[128];
        int yr = gm_year(tgi);
        const char *dev = gm_dev(tgi);
        if (yr > 0 && dev[0]) snprintf(top, sizeof(top), "%s · %d · %s", gm_plat_name(tgi), yr, dev);
        else if (yr > 0)      snprintf(top, sizeof(top), "%s · %d", gm_plat_name(tgi), yr);
        else                  snprintf(top, sizeof(top), "%s", gm_plat_name(tgi));
        draw_role_text(g_fb, tx, ry + 6, tw - 120, top, pacc, TYPE_BADGE);

        if (r == 0) {
            int cw = typo_measure(TYPE_BADGE, T(STR_CURRENT_VERSION)) + 12;
            fill_rounded(g_fb, mx + mw - 32 - cw, ry + 6, cw, 18, 5, P->accent, 255);
            draw_role_text(g_fb, mx + mw - 26 - cw, ry + 8, cw - 8, T(STR_CURRENT_VERSION), P->on_accent, TYPE_BADGE);
        } else {
            const char *av = gm_avail(tgi) ? T(STR_AVAILABLE) : T(STR_NOT_IN_LIBRARY);
            int aw = typo_measure(TYPE_BADGE, av) + 12;
            fill_rounded(g_fb, mx + mw - 32 - aw, ry + 6, aw, 18, 5, gm_avail(tgi) ? P->positive_bg : P->raised, 255);
            draw_role_text(g_fb, mx + mw - 26 - aw, ry + 8, aw - 8, av, gm_avail(tgi) ? P->positive : P->text2, TYPE_BADGE);
        }

        draw_role_text(g_fb, tx, ry + 24, tw, gm_title(tgi), P->text, TYPE_ACTION);

        char bot[128];
        if (r == 0) {
            int has_both = (d && d->orig_path_off && d->ptbr_path_off &&
                            c3_dstr(d, d->orig_path_off)[0] && c3_dstr(d, d->ptbr_path_off)[0]);
            snprintf(bot, sizeof(bot), "%s%s%s",
                     gm_active_edition(gi, d),
                     has_both ? (pt ? "  (←/→ Trocar Original / PT-BR)" : "  (←/→ Switch Orig / PT-BR)") : "",
                     gm_has_savestate(gi) ? (pt ? " · Save pronto" : " · Save ready") : "");
        } else {
            const Cdb3Relation *rel = d ? cdb3_get_port_relation_rec(d, r - 1) : NULL;
            const char *rs = rel ? ((pt && rel->reason_pt_off) ? c3_dstr(d, rel->reason_pt_off) : c3_dstr(d, rel->reason_en_off)) : "";
            snprintf(bot, sizeof(bot), "%s%s%s",
                     rs[0] ? rs : T(STR_CROSS_PLATFORM_PORTS),
                     gm_has_ptbr(tgi) ? " · PT-BR" : "",
                     gm_has_savestate(tgi) ? (pt ? " · Save" : " · Save") : "");
        }
        draw_role_text(g_fb, tx, ry + 45, tw, bot, P->text2, TYPE_BADGE);
        hit_add(mx + 18, ry, mw - 42, row_h, HIT_VER_EXP_ROW, r, 0);
    }

    if (g_ver_exp_cnt == 0 && !gm_has_ptbr(gi)) {
        draw_role_text(g_fb, mx + 22, ly + row_h + 16, mw - 44, T(STR_NO_OTHER_VERSIONS), P->text2, TYPE_META);
    }
    draw_scrollbar(g_fb, P, mx + mw - 14, ly, lh, g_ver_exp_scroll, total_rows, vis);

    int sel_tgi = (g_ver_exp_sel == 0) ? gi : g_ver_exp_ports[g_ver_exp_sel - 1];
    int can_play = (sel_tgi >= 0 && sel_tgi < gm_count() && gm_avail(sel_tgi));
    draw_role_text(g_fb, mx + 20, my + mh - 28, mw - 40,
                   can_play
                       ? (pt ? "A Jogar  ·  Y Detalhes  ·  ←/→ Edição  ·  B Fechar" : "A Play  ·  Y Details  ·  ←/→ Edition  ·  B Close")
                       : (pt ? "A Detalhes  ·  ←/→ Edição  ·  B Fechar" : "A Details  ·  ←/→ Edition  ·  B Close"),
                   P->text2, TYPE_BADGE);
}

/* ---- Virtual Game Shelf (SCR_LIBRARY sub_tab == 4) ---- */
static void rebuild_virtual_shelf_list(void) {
    int n = gm_count();
    ensure_list_capacity(n);
    g_list_count = 0;
    if (!g_list_idx) return;
    for (int i = 0; i < n; i++) {
        if (gm_hidden(i)) continue;
        int match = 0;
        if (g_shelf_filter == 0)      match = gm_in_shelf(i);
        else if (g_shelf_filter == 1) match = (gm_status(i) == USTATUS_PLAYING);
        else if (g_shelf_filter == 2) match = (gm_status(i) == USTATUS_WANT);
        else if (g_shelf_filter == 3) match = (gm_status(i) == USTATUS_FINISHED);
        else if (g_shelf_filter == 4) match = gm_fav(i);
        if (match) g_list_idx[g_list_count++] = i;
    }
}

static void render_virtual_shelf(const CuratorPalette *P, int body_y, int body_h) {
    int pt = (g_prefs.language == LANG_PT);
    int large = g_prefs.text_large;

    /* Shelf Filter Chips + Grid/List Toggle */
    const char *flbls[5] = {
        T(STR_MY_SHELF), T(STR_PLAYING), T(STR_WANT_TO_PLAY), T(STR_FINISHED), T(STR_FAVORITES)
    };
    int fx = 16;
    for (int f = 0; f < 5; f++) {
        int fw = typo_measure(TYPE_BADGE, flbls[f]) + 14;
        int act = (g_shelf_filter == f);
        int foc = (g_st.focus_zone == 3 && act);
        fill_rounded(g_fb, fx, body_y, fw, 24, 6, act ? P->accent : P->surface, 255);
        if (!act) stroke_rounded(g_fb, fx, body_y, fw, 24, 6, 1, P->separator);
        if (foc) draw_focus_ring(g_fb, P, fx, body_y, fw, 24, 6, act);
        draw_role_text(g_fb, fx + 7, body_y + 4, fw - 10, flbls[f], act ? P->on_accent : P->text, TYPE_BADGE);
        hit_add(fx, body_y, fw, 24, HIT_SHELF_FILTER, f, 0);
        fx += fw + 6;
    }

    const char *vlbl = g_shelf_grid ? T(STR_VIEW_GRID) : T(STR_VIEW_LIST);
    int vw = typo_measure(TYPE_BADGE, vlbl) + 14;
    int vx = C_W - 18 - vw;
    fill_rounded(g_fb, vx, body_y, vw, 24, 6, P->raised, 255);
    stroke_rounded(g_fb, vx, body_y, vw, 24, 6, 1, P->separator);
    draw_role_text(g_fb, vx + 7, body_y + 4, vw - 10, vlbl, P->text, TYPE_BADGE);
    hit_add(vx, body_y, vw, 24, HIT_SHELF_VIEW_BTN, 0, 0);

    int sy = body_y + 30;
    int sh = body_h - 30;

    if (g_list_count == 0) {
        draw_card(g_fb, P, 16, sy + 6, C_W - 32, 92, 10, 0);
        const char *emp = (g_shelf_filter == 0) ? T(STR_SHELF_EMPTY)
                        : (pt ? "Nenhum jogo nesta categoria ainda." : "No games in this shelf filter yet.");
        draw_role_wrapped(g_fb, 32, sy + 26, C_W - 64, 2, emp, P->text2, TYPE_BODY, sy, sy + 92);
        return;
    }

    if (g_shelf_grid) {
        int cols = large ? 2 : 4;
        int gap = 10;
        int cw = (C_W - 38 - gap * (cols - 1)) / cols;
        int row_h = (sh - 12) / 2;
        int vis_rows = 2;
        if (g_st.sel >= g_list_count) g_st.sel = g_list_count - 1;
        int cur_row = g_st.sel / cols;
        if (cur_row < g_st.scroll) g_st.scroll = cur_row;
        if (cur_row >= g_st.scroll + vis_rows) g_st.scroll = cur_row - vis_rows + 1;

        for (int r = 0; r < vis_rows; r++) {
            int ry = sy + r * (row_h + 8);
            int row_has_items = ((g_st.scroll + r) * cols < g_list_count);
            if (!row_has_items) break;

            /* Warm Matte Shelf Ledge beneath each row of game boxes */
            int ledge_y = ry + row_h - 8;
            fill_rounded(g_fb, 14, ledge_y, C_W - 32, 8, 3, P->raised, 255);
            fill_rect(g_fb, 14, ledge_y + 7, C_W - 32, 2, P->separator);

            for (int c = 0; c < cols; c++) {
                int idx = (g_st.scroll + r) * cols + c;
                if (idx >= g_list_count) break;
                int gi = g_list_idx[idx];
                int cx = 16 + c * (cw + gap);
                int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
                int lift = (foc && !g_prefs.reduce_motion) ? -3 : 0;
                int iy = ry + lift;

                draw_card(g_fb, P, cx, iy, cw, row_h - 8, 9, foc);
                if (foc) draw_focus_frame(g_fb, P, cx, iy, cw, row_h - 8, 9, 0);

                int art_h = row_h - 54;
                draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cx + 6, iy + 5, cw - 12, art_h, 0);

                /* Rating stars or PT-BR/status badge on top-right of card */
                const JournalEntry *je = journal_get(gm_id(gi), 0);
                if (je && je->stars > 0) {
                    for (int s = 0; s < je->stars && s < 5; s++)
                        icon_star(g_fb, cx + 8 + s * 11, iy + art_h - 10, P->warning, 1);
                } else if (gm_has_ptbr(gi)) {
                    fill_rounded(g_fb, cx + cw - 44, iy + 7, 36, 15, 4, P->positive_bg, 230);
                    draw_role_text(g_fb, cx + cw - 40, iy + 8, 30, "PTBR", P->positive, TYPE_BADGE);
                }

                draw_role_text(g_fb, cx + 7, iy + art_h + 7, cw - 14, gm_title(gi), foc ? P->text : P->text2, TYPE_META);
                const char *st_lbl = gm_status(gi) == USTATUS_FINISHED ? T(STR_FINISHED)
                                   : gm_status(gi) == USTATUS_PLAYING  ? T(STR_PLAYING)
                                   : gm_status(gi) == USTATUS_WANT     ? T(STR_WANT_TO_PLAY)
                                   : gm_plat_name(gi);
                draw_role_text(g_fb, cx + 7, iy + art_h + 25, cw - 14, st_lbl,
                               gm_status(gi) == USTATUS_FINISHED ? P->positive : (foc ? P->accent : P->text2), TYPE_BADGE);
                hit_add(cx, ry, cw, row_h - 8, HIT_LIB_ITEM, idx, 0);
            }
        }
        draw_scrollbar(g_fb, P, C_W - 14, sy, sh, g_st.scroll, (g_list_count + cols - 1) / cols, vis_rows);
    } else {
        int row_h = large ? 48 : 42;
        int vis = fit_rows(sh, row_h, 4);
        if (vis < 1) vis = 1;
        if (g_st.sel >= g_list_count) g_st.sel = g_list_count - 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
        for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
            int idx = g_st.scroll + i, gi = g_list_idx[idx];
            int cy = sy + i * (row_h + 4);
            int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
            fill_rounded(g_fb, 16, cy, C_W - 38, row_h, 8, foc ? P->raised : P->surface, 255);
            if (foc) draw_focus_ring(g_fb, P, 16, cy, C_W - 38, row_h, 8, 0);
            draw_game_art(g_fb, P, gi, RES_VAR_THUMB, 24, cy + 5, row_h - 10, row_h - 10, 1);
            draw_role_text(g_fb, 24 + row_h, cy + 5, C_W - 220, gm_title(gi), P->text, TYPE_ACTION);
            draw_role_text(g_fb, 24 + row_h, cy + 23, 220, gm_plat_name(gi), P->text2, TYPE_META);
            const char *av = gm_avail(gi) ? (gm_has_ptbr(gi) ? "PT-BR" : T(STR_AVAILABLE)) : T(STR_NOT_IN_LIBRARY);
            draw_role_text(g_fb, C_W - 155, cy + 12, 124, av, gm_avail(gi) ? P->positive : P->warning, TYPE_BADGE);
            hit_add(16, cy, C_W - 38, row_h, HIT_LIB_ITEM, idx, 0);
        }
        draw_scrollbar(g_fb, P, C_W - 14, sy, sh, g_st.scroll, g_list_count, vis);
    }
}

#endif /* CURATOR_DISCOVER_UI_H */
