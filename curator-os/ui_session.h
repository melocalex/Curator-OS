/*
 * curator_v7_session.h — "FORGOTTEN MASTERPIECE" 5-Stage Guided Discovery Session
 * (Curator OS v7.2 — The Living Gaming Museum)
 *
 * Lives INSIDE the existing Discovery Vault (`SCR_FM_SESSION`, NOT a separate app!).
 * Reuses the existing v7 Discovery Engine (`v6_discovery.bin` `cat_mask & 8` Forgotten
 * Masterpiece mood adapter — ZERO second recommendation algorithm, ZERO extra heap!).
 *
 * 5 Guided Stages (`g_st.sub_tab = 0..4`, preserved automatically by nav_push/nav_pop!):
 *   0 = Stage 1: Invitation ("FORGOTTEN MASTERPIECE" + How Curator Chooses)
 *   1 = Stage 2: The Reveal (Rare cartridge spotlight + Play / Explore Further)
 *   2 = Stage 3: Why It Matters (Qualities + Historical Significance + Community + Verified Detail)
 *   3 = Stage 4: Museum Connections (ONLY real verified IDs: Studio, Creator, Timeline, Related,
 *                Magazine, Version Explorer, Sound Museum — Back always restores Stage 4!)
 *   4 = Stage 5: Play or Continue Exploring (Play Now, Save to Shelf, Enter Museum, Another, Finish)
 *
 * Controller Contract:
 *   D-Pad: navigate | A: confirm | B: back | START: Play Now (when available)
 *   SELECT: next candidate | L1/R1: prev/next candidate | R2: quick Save to Shelf
 */
#ifndef CURATOR_V7_SESSION_H
#define CURATOR_V7_SESSION_H

enum {
    FM_STAGE_INVITE  = 0,
    FM_STAGE_REVEAL  = 1,
    FM_STAGE_MATTERS = 2,
    FM_STAGE_MUSEUM  = 3,
    FM_STAGE_OUTRO   = 4
};

typedef enum {
    FM_CONN_STUDIO = 0,
    FM_CONN_CREATOR,
    FM_CONN_TIMELINE,
    FM_CONN_RELATED,
    FM_CONN_MAGAZINE,
    FM_CONN_VERSIONS,
    FM_CONN_SOUND,
    FM_CONN_NEXT_STAGE
} FmConnKind;

typedef struct {
    FmConnKind kind;
    int        arg;
    char       label[72];
    char       sub[88];
    uint16_t   accent_role; /* 0=accent, 1=positive, 2=warning */
} FmConn;

#define FM_MAX_POOL 128
#define FM_SEEN_MAX 32

static int  g_fm_pool[FM_MAX_POOL];   /* indices into g_v6_disc.radar */
static int  g_fm_pool_cnt   = 0;
static int  g_fm_seen[FM_SEEN_MAX];   /* anti-repeat ring of game_idx */
static int  g_fm_seen_cnt   = 0;
static int  g_fm_seen_head  = 0;
static int  g_fm_how_open   = 0;      /* Stage 1 inline "How Curator Chooses" card */
static FmConn g_fm_conns[8];
static int  g_fm_conn_cnt   = 0;

static void fm_ensure_pool(void) {
    if (g_fm_pool_cnt > 0) return;
    int total = v6_disc_radar_count();
    /* Pass 1: premier Forgotten Masterpiece adapter items (cat_mask & 8), interleaved by platform! */
    static const char *const plat_pref[9] = { "sega", "snes", "nes", "gba", "SMS", "gb", "32x", "gg", "ngpc" };
    int used[600];
    memset(used, 0, sizeof(used));
    int added = 1;
    while (added && g_fm_pool_cnt < FM_MAX_POOL) {
        added = 0;
        for (int p = 0; p < 9 && g_fm_pool_cnt < FM_MAX_POOL; p++) {
            for (int i = 0; i < total && i < 600; i++) {
                if (used[i]) continue;
                const V6RadarItem *ri = v6_disc_radar_get(i);
                if (!ri || ri->game_idx >= (uint16_t)gm_count()) continue;
                int gi = (int)ri->game_idx;
                if (!gm_avail(gi) || gm_hidden(gi)) continue;
                if ((ri->cat_mask & 8) == 0) continue;
                if (strcasecmp(gm_plat_id(gi), plat_pref[p]) != 0) continue;
                used[i] = 1;
                g_fm_pool[g_fm_pool_cnt++] = i;
                added = 1;
                break;
            }
        }
    }
    /* Pass 2: any remaining (cat_mask & 8); fall back to Certified Gems (cat_mask & 1) ONLY if pool is empty */
    for (int i = 0; i < total && i < 600 && g_fm_pool_cnt < FM_MAX_POOL; i++) {
        if (used[i]) continue;
        const V6RadarItem *ri = v6_disc_radar_get(i);
        if (!ri || ri->game_idx >= (uint16_t)gm_count()) continue;
        if (!gm_avail((int)ri->game_idx) || gm_hidden(ri->game_idx)) continue;
        if ((ri->cat_mask & 8u) == 0) continue;
        used[i] = 1;
        g_fm_pool[g_fm_pool_cnt++] = i;
    }
    if (g_fm_pool_cnt == 0) {
        for (int i = 0; i < total && i < 600 && g_fm_pool_cnt < FM_MAX_POOL; i++) {
            const V6RadarItem *ri = v6_disc_radar_get(i);
            if (!ri || ri->game_idx >= (uint16_t)gm_count() || !gm_avail((int)ri->game_idx) || gm_hidden(ri->game_idx)) continue;
            if ((ri->cat_mask & 1u) == 0) continue;
            g_fm_pool[g_fm_pool_cnt++] = i;
        }
    }
}

static int fm_pool_count(void) {
    fm_ensure_pool();
    return g_fm_pool_cnt;
}

static const V6RadarItem *fm_current_radar(int pos) {
    fm_ensure_pool();
    if (g_fm_pool_cnt <= 0) return NULL;
    int p = ((pos % g_fm_pool_cnt) + g_fm_pool_cnt) % g_fm_pool_cnt;
    return v6_disc_radar_get(g_fm_pool[p]);
}

static int fm_was_seen(int gi) {
    if (rec_previous_has(REC_MYSTERY, gi) && g_fm_pool_cnt > REC_DEPTH + g_fm_seen_cnt) return 1;
    for (int i = 0; i < g_fm_seen_cnt; i++) {
        if (g_fm_seen[i] == gi) return 1;
    }
    return 0;
}

static void fm_mark_seen(int gi) {
    if (gi < 0 || fm_was_seen(gi)) return;
    rec_note(REC_MYSTERY, gi);
    g_fm_seen[g_fm_seen_head] = gi;
    g_fm_seen_head = (g_fm_seen_head + 1) % FM_SEEN_MAX;
    if (g_fm_seen_cnt < FM_SEEN_MAX) g_fm_seen_cnt++;
}

static int fm_pick_next_pos(int cur_pos, int dir) {
    fm_ensure_pool();
    if (g_fm_pool_cnt <= 0) return 0;
    int step = (dir < 0) ? -1 : 1;
    /* Prefer unseen candidates so sessions never loop repetitively */
    if (dir > 0) {
        for (int tries = 1; tries <= g_fm_pool_cnt; tries++) {
            int p = (cur_pos + tries) % g_fm_pool_cnt;
            const V6RadarItem *ri = v6_disc_radar_get(g_fm_pool[p]);
            if (ri && !fm_was_seen((int)ri->game_idx)) {
                fm_mark_seen((int)ri->game_idx);
                return p;
            }
        }
    }
    int p = ((cur_pos + step) % g_fm_pool_cnt + g_fm_pool_cnt) % g_fm_pool_cnt;
    const V6RadarItem *ri = v6_disc_radar_get(g_fm_pool[p]);
    if (ri) fm_mark_seen((int)ri->game_idx);
    return p;
}

static int fm_find_exhibit_for_game(int gi) {
    if (!g_cdb3.loaded || gi < 0 || gi >= gm_count()) return -1;
    for (uint32_t ei = 0; ei < g_cdb3.exhibit_count; ei++) {
        const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[ei];
        for (uint16_t k = 0; k < ex->game_count; k++) {
            if ((int)g_cdb3.exhibit_games[ex->game_start + k] == gi) return (int)ei;
        }
    }
    return -1;
}

static int fm_chip_for_plat(const char *pid) {
    if (!pid || !*pid) return 0;
    if (strcasecmp(pid, "snes") == 0) return CSP_CHIP_SPC700;
    if (strcasecmp(pid, "sega") == 0 || strcasecmp(pid, "32x") == 0) return CSP_CHIP_YM2612;
    if (strcasecmp(pid, "nes") == 0)  return CSP_CHIP_NES_2A03;
    if (strcasecmp(pid, "gb") == 0)   return CSP_CHIP_DMG;
    if (strcasecmp(pid, "gba") == 0)  return CSP_CHIP_GBA_PWM;
    if (strcasecmp(pid, "ngpc") == 0) return CSP_CHIP_NGPC_T6W28;
    if (strcasecmp(pid, "SMS") == 0 || strcasecmp(pid, "gg") == 0) return CSP_CHIP_SN76489;
    return 0;
}

static void fm_prepare_game(int gi) {
    if (gi < 0 || gi >= gm_count()) return;
    (void)cdb3_get_dossier(gi);
    (void)csp_secrets_prepare(gm_id(gi));
}

static void fm_build_connections(int gi) {
    g_fm_conn_cnt = 0;
    if (gi < 0 || gi >= gm_count()) return;
    int pt = (g_prefs.language == LANG_PT);
    const Cdb3Dossier *d = cdb3_render_dossier(gi, 0);

    /* 1. Studio Hall (ONLY when verified Studio entity exists!) */
    int st_ei = v6_studio_for_game(gi);
    if (st_ei >= 0 && (uint32_t)st_ei < g_v6_ent.entity_count && g_fm_conn_cnt < 7) {
        const V6Entity *er = &g_v6_ent.entities[st_ei];
        FmConn *c = &g_fm_conns[g_fm_conn_cnt++];
        c->kind = FM_CONN_STUDIO; c->arg = st_ei; c->accent_role = 0;
        snprintf(c->label, sizeof(c->label), pt ? "Estúdio: %s" : "Studio Hall: %s", v6_ent_str(er->name_off));
        snprintf(c->sub, sizeof(c->sub), pt ? "%u jogos jogáveis no acervo · História do estúdio"
                                            : "%u playable games on SD · Studio history & catalog",
                 (unsigned)er->game_count);
    }

    /* 2. Creator Hall (ONLY when verified Creator entity exists!) */
    int cr_ei = v6_creator_for_game(gi);
    if (cr_ei >= 0 && (uint32_t)cr_ei < g_v6_ent.entity_count && g_fm_conn_cnt < 7) {
        const V6Entity *er = &g_v6_ent.entities[cr_ei];
        FmConn *c = &g_fm_conns[g_fm_conn_cnt++];
        c->kind = FM_CONN_CREATOR; c->arg = cr_ei; c->accent_role = 2;
        snprintf(c->label, sizeof(c->label), pt ? "Criador: %s" : "Creator Hall: %s", v6_ent_str(er->name_off));
        snprintf(c->sub, sizeof(c->sub), pt ? "%s · %u jogos no acervo" : "%s · %u games on SD",
                 v6_ent_str(pt ? er->role_pt_off : er->role_en_off), (unsigned)er->game_count);
    }

    /* 3. Historical Timeline (ONLY when verified release year > 0!) */
    int yr = gm_year(gi);
    if (yr > 0 && g_fm_conn_cnt < 7) {
        FmConn *c = &g_fm_conns[g_fm_conn_cnt++];
        c->kind = FM_CONN_TIMELINE; c->arg = yr; c->accent_role = 1;
        snprintf(c->label, sizeof(c->label), pt ? "Linha do Tempo: %d" : "Historical Timeline: %d", yr);
        snprintf(c->sub, sizeof(c->sub), pt ? "Veja o que mais estava saindo em %d no Museu"
                                            : "Explore what else launched in %d across the Museum", yr);
    }

    /* 4. Related Games (ONLY when documented relations or algorithmic matches exist!) */
    int doc_rels = d ? (int)d->relations_cnt : 0;
    int adj_rels = v6_disc_adj_count(gi);
    if ((doc_rels > 0 || adj_rels > 0) && g_fm_conn_cnt < 7) {
        FmConn *c = &g_fm_conns[g_fm_conn_cnt++];
        c->kind = FM_CONN_RELATED; c->arg = gi; c->accent_role = 0;
        snprintf(c->label, sizeof(c->label), pt ? "Jogos Relacionados & Similares" : "Related & Similar Games");
        if (doc_rels > 0 && adj_rels > 0)
            snprintf(c->sub, sizeof(c->sub), pt ? "%d ligações documentadas + %d sugestões por qualidade"
                                                : "%d documented links + %d shared-quality recommendations", doc_rels, adj_rels);
        else if (doc_rels > 0)
            snprintf(c->sub, sizeof(c->sub), pt ? "%d conexões históricas documentadas" : "%d documented historical connections", doc_rels);
        else
            snprintf(c->sub, sizeof(c->sub), pt ? "%d sugestões por qualidades em comum" : "%d shared-quality recommendations on SD", adj_rels);
    }

    /* 5. Curator Magazine (ONLY when an existing exhibition genuinely cites this game!) */
    int ex_i = fm_find_exhibit_for_game(gi);
    if (ex_i >= 0 && g_fm_conn_cnt < 7) {
        const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[ex_i];
        FmConn *c = &g_fm_conns[g_fm_conn_cnt++];
        c->kind = FM_CONN_MAGAZINE; c->arg = ex_i; c->accent_role = 2;
        snprintf(c->label, sizeof(c->label), pt ? "Revista: %s" : "Magazine: %s",
                 pt ? c3_str(ex->title_pt_str) : c3_str(ex->title_en_str));
        snprintf(c->sub, sizeof(c->sub), pt ? "Ensaio editorial que cita este título" : "Curator Magazine essay citing this title");
    }

    /* 6. Version Explorer (ONLY when cross-platform ports or dual EN/PT-BR ROMs exist!) */
    int ports = d ? cdb3_count_port_relations(d) : 0;
    int has_dual = (d && d->orig_path_off && d->ptbr_path_off &&
                    c3_dstr(d, d->orig_path_off)[0] && c3_dstr(d, d->ptbr_path_off)[0]);
    if ((ports > 0 || has_dual) && g_fm_conn_cnt < 7) {
        FmConn *c = &g_fm_conns[g_fm_conn_cnt++];
        c->kind = FM_CONN_VERSIONS; c->arg = gi; c->accent_role = 0;
        snprintf(c->label, sizeof(c->label), pt ? "Explorador de Versões" : "Version Explorer");
        if (ports > 0)
            snprintf(c->sub, sizeof(c->sub), pt ? "Compare %d outra(s) versões de console" : "Compare %d cross-platform console edition(s)", ports);
        else
            snprintf(c->sub, sizeof(c->sub), pt ? "Alterne entre Original e Português (Brasil)" : "Switch between Original and PT-BR editions");
    }

    /* 7. Sound Museum (ONLY when platform maps to a real Sound Museum chip!) */
    int chip = fm_chip_for_plat(gm_plat_id(gi));
    if (chip > 0 && g_fm_conn_cnt < 7) {
        FmConn *c = &g_fm_conns[g_fm_conn_cnt++];
        c->kind = FM_CONN_SOUND; c->arg = chip; c->accent_role = 1;
        snprintf(c->label, sizeof(c->label), pt ? "Museu do Som (%s)" : "Sound Museum (%s)", gm_plat_name(gi));
        snprintf(c->sub, sizeof(c->sub), pt ? "Ouça a síntese original do chip de áudio" : "Audition the console's authentic audio chip");
    }

    /* Always finish with explicit forward CTA into Stage 5 */
    {
        FmConn *c = &g_fm_conns[g_fm_conn_cnt++];
        c->kind = FM_CONN_NEXT_STAGE; c->arg = 0; c->accent_role = 1;
        snprintf(c->label, sizeof(c->label), pt ? "Seguir para Jogar ou Salvar >" : "Continue to Play or Save >");
        snprintf(c->sub, sizeof(c->sub), pt ? "Jogar agora, salvar na prateleira ou ver outra obra-prima"
                                            : "Launch immediately, save to shelf, or reveal another gem");
    }
}

static void act_open_fm_session(int stage) {
    fm_ensure_pool();
    nav_push(SCR_FM_SESSION, 0);
    g_st.sub_tab = (stage >= 0 && stage <= 4) ? stage : FM_STAGE_INVITE;
    static int last_start = -1;
    int start = 0;
    if (g_fm_pool_cnt > 1) {
        g_rng_state = g_rng_state * 1664525u + 1013904223u;
        int offset = (int)((g_rng_state >> 8) % (unsigned)g_fm_pool_cnt);
        start = fm_pick_next_pos(offset, 1);
        if (start == last_start) start = fm_pick_next_pos(start, 1);
    }
    last_start = start;
    g_st.param   = start;
    g_st.sel     = 0;
    g_st.scroll  = 0;
    g_fm_how_open = 0;
    const V6RadarItem *ri = fm_current_radar(start);
    if (ri) {
        fm_mark_seen((int)ri->game_idx);
        fm_prepare_game((int)ri->game_idx);
    }
    ui_trigger_stage_fade();
    curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
}

static void fm_toggle_shelf(int gi) {
    if (gi < 0 || gi >= gm_count()) return;
    int now = !gm_in_shelf(gi);
    gm_set_in_shelf(gi, now);
    db_save_hidden_and_shelf();
    int pt = (g_prefs.language == LANG_PT);
    show_toast(now ? (pt ? "Salvo na Minha Prateleira!" : "Saved to My Shelf!")
                   : (pt ? "Removido da Prateleira" : "Removed from My Shelf"));
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void fm_jump_timeline_year(int year) {
    nav_push(SCR_MUSEUM, 0);
    g_st.nav_tab = 2;
    g_st.sub_tab = 1;
    g_st.focus_zone = 1;
    g_tl_plat_filter = 0;
    g_tl_series_filter = 0;
    g_tl_dirty = 1;
    tl_ensure_ready();
    int found = 0;
    for (int i = 0; i < g_tl_active_cnt; i++) {
        if ((int)g_cdb3.years[g_tl_active_years[i]].year == year) {
            found = i;
            break;
        }
    }
    g_st.sel = found;
    g_st.scroll = found;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void fm_activate_connection(int idx, int gi) {
    if (idx < 0 || idx >= g_fm_conn_cnt) return;
    const FmConn *c = &g_fm_conns[idx];
    switch (c->kind) {
        case FM_CONN_STUDIO:
        case FM_CONN_CREATOR:
            act_open_entity_detail(c->arg);
            break;
        case FM_CONN_TIMELINE:
            fm_jump_timeline_year(c->arg);
            break;
        case FM_CONN_RELATED:
            act_open_details_tab(gi, 4);
            break;
        case FM_CONN_MAGAZINE:
            act_open_exhibit(c->arg);
            break;
        case FM_CONN_VERSIONS:
            open_version_explorer(gi);
            break;
        case FM_CONN_SOUND:
            open_sound_museum(c->arg);
            break;
        case FM_CONN_NEXT_STAGE:
            g_st.sub_tab = FM_STAGE_OUTRO;
            g_st.sel = 0;
            ui_trigger_stage_fade();
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            break;
    }
}

static void render_fm_session(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    fm_ensure_pool();
    const V6RadarItem *ri = fm_current_radar(g_st.param);
    int gi = ri ? (int)ri->game_idx : -1;
    int stage = g_st.sub_tab;
    if (stage < 0) stage = 0;
    if (stage > 4) stage = 4;

    /* 1. Top Guided Session Bar with 5-Stage Progress Pips (y = 0..34) */
    fill_rect(g_fb, 0, 0, C_W, 34, P->surface);
    fill_rect(g_fb, 0, 33, C_W, 1, P->separator);
    draw_role_text(g_fb, 16, 8, 280,
                   pt ? "< Obra-Prima Esquecida" : "< Forgotten Masterpiece",
                   P->focus, TYPE_ACTION);
    hit_add(0, 0, 230, 34, HIT_DET_BACK, 0, 0);

    static const char *const st_en[] = {"Invitation", "Reveal", "The story", "Museum", "Play"};
    static const char *const st_pt[] = {"Convite", "Revelação", "História", "Museu", "Jogar"};
    char progress[64];
    snprintf(progress, sizeof(progress), "%d/5   %s", stage + 1, pt ? st_pt[stage] : st_en[stage]);
    draw_role_text(g_fb, C_W - 184, 8, 128, progress, P->text2, TYPE_META);
    for (int i = 0; i < 5; i++)
        fill_rect(g_fb, C_W - 52 + i * 8, 14, 5, 6, i <= stage ? P->focus : P->separator);

    int body_y = 34, body_h = C_H - 32 - body_y;
    if (gi < 0 || !ri) {
        draw_role_wrapped(g_fb, 32, 120, C_W - 64, 3,
                          pt ? "Nenhuma obra-prima disponível no cartão SD." : "No Forgotten Masterpiece candidates available on SD.",
                          P->text2, TYPE_BODY, 100, 300);
        render_footer(P, NULL, NULL, NULL, T(STR_BACK));
        return;
    }

    const Cdb3Dossier *d = cdb3_render_dossier(gi, 0);
    uint16_t pacc = platform_accent_color(gm_plat_id(gi), P->is_dark);

    if (stage == FM_STAGE_INVITE) {
        /* ================================================================
         * STAGE 1 — INVITATION ("FORGOTTEN MASTERPIECE")
         * ================================================================ */
        /* Printed sleeve at left, sealed mystery cartridge at right (never spoil the cover before Stage 2!). */
        const int split = 394;
        fill_rect(g_fb, 0, body_y, split, body_h, P->canvas);
        draw_atmos_stage(g_fb, P, split, body_y, C_W - split, body_h, pacc);
        int pw = 158, ph = 202, px = split + (C_W - split - pw)/2, py = body_y + 68;
        fill_rounded(g_fb, px, py, pw, ph, 10, P->surface, 240);
        stroke_rounded(g_fb, px, py, pw, ph, 10, 2, P->focus);
        /* Cartridge grip ridges at top */
        for (int g = 0; g < 3; g++) fill_rect(g_fb, px + 26, py + 12 + g * 5, pw - 52, 2, P->separator);
        /* Sealed label plate */
        fill_rounded(g_fb, px + 16, py + 38, pw - 32, ph - 66, 7, P->raised, 255);
        stroke_rounded(g_fb, px + 16, py + 38, pw - 32, ph - 66, 7, 1, P->border);
        {
            int qw = typo_measure(TYPE_HERO_TITLE, "?");
            draw_role_text(g_fb, px + (pw - qw) / 2, py + 64, qw + 4, "?", P->focus, TYPE_HERO_TITLE);
            const char *sl = pt ? "CARTUCHO SELADO" : "SEALED CARTRIDGE";
            int slw = typo_measure(TYPE_BADGE, sl);
            draw_role_text(g_fb, px + (pw - slw) / 2, py + 124, slw + 4, sl, P->text2, TYPE_BADGE);
            const char *sp = db_platform_name(gm_plat_id(gi));
            int spw = typo_measure(TYPE_META, sp);
            draw_role_text(g_fb, px + (pw - spw) / 2, py + 144, pw - 40, sp, P->accent, TYPE_META);
        }
        fill_rect(g_fb, 0, C_H - 106, C_W, 74, P->surface);
        int lx = 24, lw = split - 2 * lx;
        char kbuf[80];
        snprintf(kbuf, sizeof(kbuf), pt ? "%d CARTUCHOS NA COLEÇÃO" : "%d CARTRIDGES IN THE COLLECTION", g_fm_pool_cnt);
        fill_rect(g_fb, lx, body_y + 48, 3, 14, P->focus);
        draw_role_text(g_fb, lx + 10, body_y + 47, lw - 10, kbuf, P->focus, TYPE_BADGE);

        draw_role_wrapped(g_fb, lx, body_y + 72, lw, 2,
                          pt ? "OBRA-PRIMA\nESQUECIDA" : "FORGOTTEN\nMASTERPIECE",
                          P->text, TYPE_HERO_TITLE, body_y + 68, body_y + 150);

        draw_role_wrapped_clean(g_fb, lx, body_y + 152, lw, 2,
                                pt ? "Qual cartucho você deixou passar?"
                                   : "Which cartridge did you miss?",
                                P->text, TYPE_SECTION, body_y + 148, body_y + 206);

        if (g_fm_how_open) {
            fill_rounded(g_fb, lx, body_y + 214, lw, 92, 8, P->surface, 238);
            stroke_rounded(g_fb, lx, body_y + 214, lw, 92, 8, 1, P->focus);
            draw_role_text(g_fb, lx + 12, body_y + 221, lw - 24,
                           pt ? "COMO O CURADOR ESCOLHE" : "HOW CURATOR CHOOSES", P->focus, TYPE_BADGE);
            draw_role_wrapped_clean(g_fb, lx + 12, body_y + 239, lw - 24, 4,
                                    pt ? "Cruza vozes independentes da comunidade, qualidades comprovadas, crítica/história verificada e baixa fama de massa. Nenhum jogo entra só por ser raro."
                                       : "Combines independent player voices, evidence-backed qualities, verified historical merit, and defensible obscurity. Obscurity alone never qualifies.",
                                    P->text2, TYPE_META, body_y + 236, body_y + 304);
        } else {
            draw_role_wrapped_clean(g_fb, lx, body_y + 218, lw, 3,
                                    pt ? "Revele o jogo. Você pode jogar na hora ou conhecer sua história no Museu."
                                       : "Reveal the game. Play it now or follow its story into the Museum.",
                                    P->text2, TYPE_META, body_y + 214, body_y + 290);
        }

        int by = C_H - 96;
        draw_primary_btn_ex(g_fb, P, lx, by, 184, 38, pt ? "Iniciar Descoberta" : "Start Discovery", g_st.sel == 0, TYPE_ACTION, 1);
        hit_add(lx, by, 184, 38, HIT_FM_ACTION, 0, 0);
        draw_secondary_btn(g_fb, P, lx + 194, by, 184, 38, pt ? "Como Escolhemos" : "How Curator Chooses", g_st.sel == 1, 0);
        hit_add(lx + 194, by, 184, 38, HIT_FM_ACTION, 1, 0);
        draw_secondary_btn(g_fb, P, lx + 388, by, 96, 38, T(STR_BACK), g_st.sel == 2, 0);
        hit_add(lx + 388, by, 96, 38, HIT_FM_ACTION, 2, 0);

        render_footer(P, T(STR_CONFIRM), NULL, NULL, T(STR_BACK));

    } else if (stage == FM_STAGE_REVEAL) {
        /* ================================================================
         * STAGE 2 — THE REVEAL (Rare Cartridge Spotlight!)
         * ================================================================ */
        int has_bg = draw_game_stage_backdrop(g_fb, P, gi, 0, body_y, C_W, body_h, 1);
        if (!has_bg) draw_atmos_stage(g_fb, P, 0, body_y, C_W, body_h, pacc);

        /* Right Framed Rare Cartridge Vitrine */
        int cov_w = 136, cov_h = 172;
        int cov_x = C_W - cov_w - 24, cov_y = body_y + 26;
        fill_rounded(g_fb, cov_x - 4, cov_y - 4, cov_w + 8, cov_h + 8, 8, P->surface, 210);
        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cov_x, cov_y, cov_w, cov_h, 0);

        /* Candidate counter pill under cover */
        char cnt_s[32];
        snprintf(cnt_s, sizeof(cnt_s), "#%d / %d", (g_st.param % g_fm_pool_cnt) + 1, g_fm_pool_cnt);
        int cw_p = typo_measure(TYPE_BADGE, cnt_s) + 14;
        fill_rounded(g_fb, cov_x + (cov_w - cw_p) / 2, cov_y + cov_h + 10, cw_p, 20, 5, P->surface, 220);
        draw_role_text(g_fb, cov_x + (cov_w - cw_p) / 2 + 7, cov_y + cov_h + 12, cw_p - 8, cnt_s, P->focus, TYPE_BADGE);

        int lx = 24, lw = cov_x - lx - 22;
        const char *kicker = (ri->cat_mask & 1)
            ? ((ri->conf_tier >= 3) ? (pt ? "PÉROLA CERTIFICADA · ALTA CONFIANÇA" : "CERTIFIED HIDDEN GEM · HIGH CONFIDENCE")
                                    : (pt ? "PÉROLA CERTIFICADA · CONFIANÇA MÉDIA" : "CERTIFIED HIDDEN GEM · MEDIUM CONFIDENCE"))
            : (pt ? "DESCOBERTA DA COMUNIDADE · MÚLTIPLAS VOZES" : "COMMUNITY DISCOVERY · MULTIPLE VOICES");
        fill_rect(g_fb, lx, body_y + 22, 3, 14, P->positive);
        draw_role_text(g_fb, lx + 10, body_y + 21, lw - 10, kicker, P->positive, TYPE_BADGE);

        int th = draw_role_wrapped(g_fb, lx, body_y + 42, lw, 2, gm_title(gi), P->text, TYPE_HERO_TITLE, body_y + 38, body_y + 108);
        char meta[112];
        int yr = gm_year(gi);
        const char *gen = gm_genre(gi);
        if (yr > 0 && gen[0]) snprintf(meta, sizeof(meta), "%s  ·  %d  ·  %s", gm_plat_name(gi), yr, gen);
        else if (yr > 0)      snprintf(meta, sizeof(meta), "%s  ·  %d", gm_plat_name(gi), yr);
        else                  snprintf(meta, sizeof(meta), "%s", gm_plat_name(gi));
        draw_role_text(g_fb, lx, body_y + 44 + th, lw, meta, P->text2, TYPE_META);

        /* Editorial Hook */
        const char *why = v6_disc_str(pt ? ri->why_pt_off : ri->why_en_off);
        if (!why[0]) why = v6_disc_str(ri->why_en_off);
        int wy = body_y + 70 + th;
        draw_role_wrapped_clean(g_fb, lx, wy, lw, 3, why, P->text, TYPE_BODY, wy - 2, body_y + 240);

        /* Top 3 Controlled Qualities */
        int qy = body_y + 248, qx = lx, qdrawn = 0;
        for (int b = 0; b < V6_QUAL_COUNT && qdrawn < 3; b++) {
            if ((ri->qual_mask & (uint16_t)(1u << b)) == 0) continue;
            const char *ql = v6_qual_label(b, pt);
            int qw = typo_measure(TYPE_BADGE, ql) + 14;
            if (qx + qw > lx + lw) break;
            fill_rounded(g_fb, qx, qy, qw, 21, 5, P->raised, 235);
            stroke_rounded(g_fb, qx, qy, qw, 21, 5, 1, P->accent);
            draw_role_text(g_fb, qx + 7, qy + 3, qw - 8, ql, P->accent, TYPE_BADGE);
            qx += qw + 6;
            qdrawn++;
        }

        /* Supporting Evidence Strength */
        const char *ev = v6_disc_str(pt ? ri->evid_pt_off : ri->evid_en_off);
        if (ev[0]) draw_role_text(g_fb, lx, qy + 28, lw, ev, P->positive, TYPE_BADGE);

        /* Tactile Actions */
        int by = C_H - 90;
        draw_primary_btn_ex(g_fb, P, lx, by, 152, 38, T(STR_PLAY), g_st.sel == 0, TYPE_ACTION, 1);
        hit_add(lx, by, 152, 38, HIT_FM_ACTION, 0, 0);

        draw_secondary_btn(g_fb, P, lx + 162, by, 174, 38, pt ? "Explorar Mais >" : "Explore Further >", g_st.sel == 1, 0);
        hit_add(lx + 162, by, 174, 38, HIT_FM_ACTION, 1, 0);

        draw_secondary_btn(g_fb, P, lx + 346, by, 140, 38, pt ? "Outra Obra" : "Next Gem", g_st.sel == 2, 0);
        hit_add(lx + 346, by, 140, 38, HIT_FM_ACTION, 2, 0);

        /* Footer with exact Session Controller Contract */
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 12;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "START", T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_CONFIRM));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", pt ? "Trocar" : "Prev/Next");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "R2", pt ? "Prateleira" : "Shelf");
        (void)draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));

    } else if (stage == FM_STAGE_MATTERS) {
        /* ================================================================
         * STAGE 3 — WHY IT MATTERS (Magazine 2-Column Editorial Spread!)
         * ================================================================ */
        int has_bg = draw_game_stage_backdrop(g_fb, P, gi, 0, body_y, C_W, 92, 2);
        if (!has_bg) draw_atmos_stage(g_fb, P, 0, body_y, C_W, 92, pacc);
        fill_rect(g_fb, 0, body_y + 92, C_W, body_h - 92, P->canvas);
        fill_rect(g_fb, 0, body_y + 92, C_W, 1, P->separator);

        /* Compact Masthead Strip */
        draw_game_cover(g_fb, P, gi, RES_VAR_THUMB, 20, body_y + 12, 64, 68, 0);
        draw_role_text(g_fb, 98, body_y + 12, C_W - 116,
                       pt ? "POR QUE ESTE JOGO IMPORTA" : "WHY IT MATTERS", P->focus, TYPE_BADGE);
        draw_role_text(g_fb, 98, body_y + 30, C_W - 116, gm_title(gi), P->text, TYPE_SECTION);
        char msub[96];
        snprintf(msub, sizeof(msub), "%s  ·  %d  ·  %s", gm_plat_name(gi), gm_year(gi), gm_dev(gi));
        draw_role_text(g_fb, 98, body_y + 56, C_W - 116, msub, P->text2, TYPE_META);

        /* 2-Column Magazine Spread (y = body_y + 102 .. C_H - 96) */
        int col_y = body_y + 102;
        int col_w = (C_W - 48) / 2; /* 296px each */
        int lx = 18, rx = lx + col_w + 12;

        /* LEFT COL: Signature Qualities + Community Perspective */
        fill_rounded(g_fb, lx, col_y, col_w, 108, 8, P->surface, 255);
        fill_rounded(g_fb, lx, col_y, 3, 108, 1, P->accent, 255);
        draw_role_text(g_fb, lx + 12, col_y + 8, col_w - 20,
                       pt ? "QUALIDADES COMPROVADAS" : "SIGNATURE QUALITIES", P->accent, TYPE_BADGE);
        int qx = lx + 12, qy = col_y + 28, qn = 0;
        for (int b = 0; b < V6_QUAL_COUNT && qn < 4; b++) {
            if ((ri->qual_mask & (uint16_t)(1u << b)) == 0) continue;
            const char *ql = v6_qual_label(b, pt);
            int qw = typo_measure(TYPE_BADGE, ql) + 12;
            if (qx + qw > lx + col_w - 10) { qx = lx + 12; qy += 24; }
            if (qy + 20 > col_y + 100) break;
            fill_rounded(g_fb, qx, qy, qw, 20, 5, P->raised, 255);
            draw_role_text(g_fb, qx + 6, qy + 3, qw - 8, ql, P->text, TYPE_BADGE);
            qx += qw + 6;
            qn++;
        }

        fill_rounded(g_fb, lx, col_y + 116, col_w, 130, 8, P->surface, 255);
        fill_rounded(g_fb, lx, col_y + 116, 3, 130, 1, P->positive, 255);
        draw_role_text(g_fb, lx + 12, col_y + 124, col_w - 20,
                       pt ? "PERSPECTIVA DA COMUNIDADE" : "COMMUNITY PERSPECTIVE", P->positive, TYPE_BADGE);
        const V6GameDisc *gd = v6_disc_for_game(gi);
        const char *c_why = gd ? v6_disc_str(pt ? gd->why_pt_off : gd->why_en_off) : "";
        if (!c_why[0]) c_why = v6_disc_str(pt ? ri->evid_pt_off : ri->evid_en_off);
        draw_role_wrapped_clean(g_fb, lx + 12, col_y + 144, col_w - 22, 4, c_why, P->text, TYPE_META, col_y + 142, col_y + 240);

        /* RIGHT COL: Historical Significance (from real CDB3 dossier paragraph blocks!) + Surprising Verified Detail */
        const char *hist = "";
        if (d) {
            const Cdb3Block *blks = (pt && d->blocks_pt_cnt > 0) ? d->blocks_pt : d->blocks_en;
            uint16_t bcnt = (pt && d->blocks_pt_cnt > 0) ? d->blocks_pt_cnt : d->blocks_en_cnt;
            for (uint16_t bi = 0; bi < bcnt; bi++) {
                if (blks[bi].kind == C3BLK_PARAGRAPH) {
                    const char *bt = c3_dstr(d, blks[bi].text_off);
                    if (bt[0] && strlen(bt) >= 35) { hist = bt; break; }
                }
            }
            if (!hist[0]) hist = c3_dstr(d, pt ? d->hook_pt_off : d->hook_en_off);
            if (!hist[0]) hist = c3_dstr(d, d->hook_en_off);
        }
        const char *detail_txt = "";
        const char *detail_hdr = pt ? "DETALHE VERIFICADO" : "VERIFIED SURPRISING DETAIL";
        CspSecretView sv;
        if (csp_secrets_count(gm_id(gi)) > 0 && csp_secrets_get(gm_id(gi), 0, &sv)) {
            detail_txt = (pt && sv.text_pt && sv.text_pt[0]) ? sv.text_pt : (sv.text_en ? sv.text_en : "");
            detail_hdr = pt ? "SEGREDO DOCUMENTADO" : "DOCUMENTED SECRET";
        }
        if (!detail_txt[0] && d) {
            detail_txt = c3_dstr(d, pt ? d->trivia_pt_off : d->trivia_en_off);
            if (!detail_txt[0]) detail_txt = c3_dstr(d, d->trivia_en_off);
        }

        int h_box = detail_txt[0] ? 124 : 246;
        fill_rounded(g_fb, rx, col_y, col_w, h_box, 8, P->surface, 255);
        fill_rounded(g_fb, rx, col_y, 3, h_box, 1, P->focus, 255);
        draw_role_text(g_fb, rx + 12, col_y + 8, col_w - 20,
                       pt ? "SIGNIFICADO HISTÓRICO & ARTÍSTICO" : "HISTORICAL & ARTISTIC MERIT", P->focus, TYPE_BADGE);
        draw_role_wrapped_clean(g_fb, rx + 12, col_y + 28, col_w - 22, detail_txt[0] ? 4 : 8,
                                hist[0] ? hist : v6_disc_str(pt ? ri->why_pt_off : ri->why_en_off),
                                P->text, TYPE_META, col_y + 26, col_y + h_box - 6);

        if (detail_txt[0]) {
            fill_rounded(g_fb, rx, col_y + 132, col_w, 114, 8, P->surface, 255);
            fill_rounded(g_fb, rx, col_y + 132, 3, 114, 1, P->warning, 255);
            draw_role_text(g_fb, rx + 12, col_y + 140, col_w - 20, detail_hdr, P->warning, TYPE_BADGE);
            draw_role_wrapped_clean(g_fb, rx + 12, col_y + 160, col_w - 22, 4, detail_txt, P->text2, TYPE_META, col_y + 158, col_y + 242);
        }

        /* Stage 3 Action Bar */
        int by = C_H - 80;
        draw_primary_btn_ex(g_fb, P, 18, by, 214, 36, pt ? "Conexões no Museu >" : "Museum Connections >", g_st.sel == 0, TYPE_ACTION, 0);
        hit_add(18, by, 214, 36, HIT_FM_ACTION, 0, 0);
        draw_secondary_btn(g_fb, P, 242, by, 144, 36, T(STR_PLAY), g_st.sel == 1, 0);
        hit_add(242, by, 144, 36, HIT_FM_ACTION, 1, 0);
        draw_secondary_btn(g_fb, P, 396, by, 120, 36, T(STR_BACK), g_st.sel == 2, 0);
        hit_add(396, by, 120, 36, HIT_FM_ACTION, 2, 0);

        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 12;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "START", T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_CONFIRM));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", pt ? "Trocar" : "Prev/Next");
        (void)draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));

    } else if (stage == FM_STAGE_MUSEUM) {
        /* ================================================================
         * STAGE 4 — MUSEUM CONNECTIONS (ONLY real verified IDs!)
         * ================================================================ */
        fm_build_connections(gi);
        if (g_st.sel >= g_fm_conn_cnt) g_st.sel = g_fm_conn_cnt > 0 ? g_fm_conn_cnt - 1 : 0;

        int has_bg = draw_game_stage_backdrop(g_fb, P, gi, 0, body_y, C_W, 84, 2);
        if (!has_bg) draw_atmos_stage(g_fb, P, 0, body_y, C_W, 84, pacc);
        fill_rect(g_fb, 0, body_y + 84, C_W, body_h - 84, P->canvas);
        fill_rect(g_fb, 0, body_y + 84, C_W, 1, P->separator);

        draw_game_cover(g_fb, P, gi, RES_VAR_THUMB, 20, body_y + 10, 58, 64, 0);
        draw_role_text(g_fb, 92, body_y + 12, C_W - 110,
                       pt ? "CONEXÕES REAIS NO MUSEU · B VOLTA PARA ESTA SESSÃO"
                          : "VERIFIED MUSEUM CONNECTIONS · BACK RETURNS TO THIS SESSION", P->focus, TYPE_BADGE);
        draw_role_text(g_fb, 92, body_y + 30, C_W - 110, gm_title(gi), P->text, TYPE_SECTION);
        draw_role_text(g_fb, 92, body_y + 56, C_W - 110,
                       pt ? "Explore qualquer ala conectada a este título ou siga para jogar."
                          : "Enter any real Museum wing connected to this title, or continue to Play.", P->text2, TYPE_META);

        int ly = body_y + 94, lh = C_H - 36 - ly;
        int row_h = 44, gap = 6;
        int vis = fit_rows(lh, row_h, gap);
        if (vis < 1) vis = 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        for (int i = 0; i < vis && g_st.scroll + i < g_fm_conn_cnt; i++) {
            int idx = g_st.scroll + i;
            const FmConn *c = &g_fm_conns[idx];
            int ry = ly + i * (row_h + gap);
            int foc = (g_st.sel == idx);
            uint16_t acc = (c->accent_role == 1) ? P->positive : ((c->accent_role == 2) ? P->warning : P->accent);
            fill_rounded(g_fb, 18, ry, C_W - 42, row_h, 8, foc ? P->raised : P->surface, 255);
            fill_rounded(g_fb, 18, ry, 4, row_h, 2, acc, 255);
            if (foc) draw_focus_frame(g_fb, P, 18, ry, C_W - 42, row_h, 8, 0);
            else stroke_rounded(g_fb, 18, ry, C_W - 42, row_h, 8, 1, P->separator);

            draw_role_text(g_fb, 32, ry + 5, C_W - 140, c->label, P->text, TYPE_ACTION);
            draw_role_text(g_fb, 32, ry + 24, C_W - 140, c->sub, P->text2, TYPE_BADGE);
            const char *go = (c->kind == FM_CONN_NEXT_STAGE) ? (pt ? "Seguir >" : "Next >") : (pt ? "Abrir >" : "Open >");
            int gw = typo_measure(TYPE_BADGE, go) + 14;
            fill_rounded(g_fb, C_W - 34 - gw, ry + 12, gw, 20, 5, foc ? acc : P->raised, 255);
            draw_role_text(g_fb, C_W - 27 - gw, ry + 14, gw - 8, go, foc ? P->on_accent : acc, TYPE_BADGE);
            hit_add(18, ry, C_W - 42, row_h, HIT_FM_CONN, idx, 0);
        }
        draw_scrollbar(g_fb, P, C_W - 14, ly, lh, g_st.scroll, g_fm_conn_cnt, vis);

        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 12;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), pt ? "Abrir Ala" : "Enter Wing");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "START", T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "R2", pt ? "Prateleira" : "Shelf");
        (void)draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));

    } else {
        /* ================================================================
         * STAGE 5 — PLAY OR CONTINUE EXPLORING
         * ================================================================ */
        int has_bg = draw_game_stage_backdrop(g_fb, P, gi, 0, body_y, C_W, body_h, 1);
        if (!has_bg) draw_atmos_stage(g_fb, P, 0, body_y, C_W, body_h, pacc);

        int cov_w = 154, cov_h = 198, cov_x = 28, cov_y = body_y + 38;
        fill_rounded(g_fb, cov_x - 4, cov_y - 4, cov_w + 8, cov_h + 8, 8, P->surface, 215);
        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cov_x, cov_y, cov_w, cov_h, 0);

        int rx = cov_x + cov_w + 26, rw = C_W - rx - 24;
        fill_rect(g_fb, rx, body_y + 30, 3, 14, P->focus);
        draw_role_text(g_fb, rx + 10, body_y + 29, rw - 10,
                       pt ? "PRONTO PARA JOGAR OU EXPLORAR" : "READY TO PLAY OR CONTINUE", P->focus, TYPE_BADGE);
        draw_role_text(g_fb, rx, body_y + 48, rw, gm_title(gi), P->text, TYPE_SECTION);
        char sline[96];
        snprintf(sline, sizeof(sline), "%s  ·  %s", gm_plat_name(gi), gm_active_edition(gi, d));
        draw_role_text(g_fb, rx, body_y + 74, rw, sline, P->text2, TYPE_META);

        int in_sh = gm_in_shelf(gi);
        const char *opts[5] = {
            pt ? "Jogar Agora" : "Play Now",
            in_sh ? (pt ? "◆ Salvo na Minha Prateleira" : "◆ Saved to My Shelf")
                  : (pt ? "Salvar na Prateleira (R2)" : "Save to Shelf (R2)"),
            pt ? "Entrar no Dossiê do Museu" : "Enter Museum Dossier",
            pt ? "Outra Obra-Prima Esquecida" : "Another Forgotten Masterpiece",
            pt ? "Encerrar Sessão" : "Finish Session"
        };
        int oy = body_y + 106;
        for (int i = 0; i < 5; i++) {
            int ry = oy + i * 44;
            int foc = (g_st.sel == i);
            if (i == 0) {
                draw_primary_btn_ex(g_fb, P, rx, ry, rw, 38, opts[i], foc, TYPE_ACTION, 1);
            } else {
                fill_rounded(g_fb, rx, ry, rw, 36, 8, foc ? P->raised : P->surface, 238);
                if (foc) draw_focus_frame(g_fb, P, rx, ry, rw, 36, 8, 0);
                else stroke_rounded(g_fb, rx, ry, rw, 36, 8, 1, P->separator);
                draw_role_text(g_fb, rx + 14, ry + 8, rw - 28, opts[i],
                               (i == 1 && in_sh) ? P->positive : (foc ? P->text : P->text2), TYPE_ACTION);
            }
            hit_add(rx, ry, rw, 38, HIT_FM_ACTION, i, 0);
        }

        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 12;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "START", T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_CONFIRM));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "R2", pt ? "Prateleira" : "Shelf");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", pt ? "Outra" : "Another");
        (void)draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

static void handle_fm_session_input(void) {
    fm_ensure_pool();
    const V6RadarItem *ri = fm_current_radar(g_st.param);
    int gi = ri ? (int)ri->game_idx : -1;
    int stage = g_st.sub_tab;

    /* Global Session Controller Contract (Stages 2..5): START=Play, SELECT/R1=Next, L1=Prev, R2=Save to Shelf! */
    if (stage >= FM_STAGE_REVEAL && gi >= 0) {
        if (input_was_pressed(FROG_BTN_START) && gm_avail(gi)) {
            attempt_launch_game(gi);
            return;
        }
        if (input_was_pressed(FROG_BTN_R2)) {
            fm_toggle_shelf(gi);
            return;
        }
        if (input_was_pressed(FROG_BTN_SELECT) || input_was_pressed(FROG_BTN_R1)) {
            g_st.param = fm_pick_next_pos(g_st.param, 1);
            g_st.sub_tab = FM_STAGE_REVEAL;
            g_st.sel = 0; g_st.scroll = 0;
            const V6RadarItem *nri = fm_current_radar(g_st.param);
            if (nri) fm_prepare_game((int)nri->game_idx);
            ui_trigger_stage_fade();
            curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
            return;
        }
        if (input_was_pressed(FROG_BTN_L1)) {
            g_st.param = fm_pick_next_pos(g_st.param, -1);
            g_st.sub_tab = FM_STAGE_REVEAL;
            g_st.sel = 0; g_st.scroll = 0;
            const V6RadarItem *nri = fm_current_radar(g_st.param);
            if (nri) fm_prepare_game((int)nri->game_idx);
            ui_trigger_stage_fade();
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            return;
        }
    }

    if (btn_back_pressed()) {
        if (stage == FM_STAGE_INVITE && g_fm_how_open) {
            g_fm_how_open = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (stage > FM_STAGE_INVITE) {
            g_st.sub_tab = stage - 1;
            g_st.sel = 0; g_st.scroll = 0;
            ui_trigger_stage_fade();
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else {
            nav_pop();
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        }
        return;
    }

    if (stage == FM_STAGE_INVITE) {
        if (input_repeat(FROG_BTN_LEFT) && g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_st.sel < 2) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed()) {
            if (g_st.sel == 0) {
                g_st.sub_tab = FM_STAGE_REVEAL; g_st.sel = 0; g_fm_how_open = 0;
                if (gi >= 0) fm_prepare_game(gi);
                ui_trigger_stage_fade();
                curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
            } else if (g_st.sel == 1) {
                g_fm_how_open = !g_fm_how_open;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else {
                nav_pop();
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            }
        }
    } else if (stage == FM_STAGE_REVEAL) {
        if (input_repeat(FROG_BTN_LEFT) && g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_st.sel < 2) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed()) {
            if (g_st.sel == 0 && gi >= 0 && gm_avail(gi)) {
                attempt_launch_game(gi);
            } else if (g_st.sel == 1) {
                g_st.sub_tab = FM_STAGE_MATTERS; g_st.sel = 0;
                if (gi >= 0) fm_prepare_game(gi);
                ui_trigger_stage_fade();
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            } else {
                g_st.param = fm_pick_next_pos(g_st.param, 1);
                g_st.sel = 0;
                const V6RadarItem *nri = fm_current_radar(g_st.param);
                if (nri) fm_prepare_game((int)nri->game_idx);
                ui_trigger_stage_fade();
                curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
            }
        }
    } else if (stage == FM_STAGE_MATTERS) {
        if (input_repeat(FROG_BTN_LEFT) && g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_st.sel < 2) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed()) {
            if (g_st.sel == 0) {
                g_st.sub_tab = FM_STAGE_MUSEUM; g_st.sel = 0; g_st.scroll = 0;
                if (gi >= 0) fm_build_connections(gi);
                ui_trigger_stage_fade();
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            } else if (g_st.sel == 1 && gi >= 0 && gm_avail(gi)) {
                attempt_launch_game(gi);
            } else {
                g_st.sub_tab = FM_STAGE_REVEAL; g_st.sel = 1;
                ui_trigger_stage_fade();
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            }
        }
    } else if (stage == FM_STAGE_MUSEUM) {
        fm_build_connections(gi);
        if (input_repeat(FROG_BTN_UP) && g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_fm_conn_cnt) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed()) {
            fm_activate_connection(g_st.sel, gi);
        }
    } else {
        if (input_repeat(FROG_BTN_UP) && g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_DOWN) && g_st.sel < 4) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed()) {
            if (g_st.sel == 0 && gi >= 0 && gm_avail(gi)) {
                attempt_launch_game(gi);
            } else if (g_st.sel == 1 && gi >= 0) {
                fm_toggle_shelf(gi);
            } else if (g_st.sel == 2 && gi >= 0) {
                act_open_details_tab(gi, 0);
            } else if (g_st.sel == 3) {
                g_st.param = fm_pick_next_pos(g_st.param, 1);
                g_st.sub_tab = FM_STAGE_REVEAL; g_st.sel = 0;
                const V6RadarItem *nri = fm_current_radar(g_st.param);
                if (nri) fm_prepare_game((int)nri->game_idx);
                ui_trigger_stage_fade();
                curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
            } else {
                nav_pop();
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            }
        }
    }
}

#endif /* CURATOR_V7_SESSION_H */
