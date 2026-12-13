/*
 * curator_v6_discovery.h — Curator OS v6.1 Community-Driven Discovery Engine
 *
 * Dual-section header:
 *   1. Define CURATOR_V6_DISC_DATA_ONLY before including to expose structs,
 *      controlled quality vocabulary, and O(1) binary loader (`v6_discovery.bin`, CSP1 kind=6).
 *   2. Include normally after curator_v6_hub.h to expose:
 *      - SCR_RADAR        ("Radar de Pérolas / Hidden Gems Radar")
 *      - SCR_BRAZIL_SHELF ("Memórias do Brasil / Brazilian Memory Shelf")
 *
 * ZERO file I/O inside render_*(). All structures parsed via MIPS32-safe c3_rd16/c3_rd32.
 */
#ifndef CURATOR_V6_DISC_DATA_H
#define CURATOR_V6_DISC_DATA_H

#define V6_QUAL_COUNT 14

typedef struct {
    uint16_t comm_qual_mask;  /* community-evidenced qualities (bits 0..13) */
    uint16_t edit_qual_mask;  /* editorial-evidenced qualities (bits 0..13) */
    uint8_t  gem_score;       /* 0..99 (0 = not a hidden gem candidate) */
    uint8_t  gem_conf;        /* 0=none, 1=low, 2=medium, 3=high */
    uint8_t  br_conf;         /* 0=none, 1=1 voice (not qualified), 2=med, 3=high */
    uint8_t  pos_voices;      /* independent positive community voices */
    uint8_t  adj_count;       /* algorithmic shared-quality recommendations (0..4) */
    uint8_t  flags;           /* bit0=unverified_claim, bit1=conflicting, bit2=has_press */
    uint32_t adj_start;       /* start index into g_v6_disc.adj[] */
    uint32_t why_pt_off;      /* "Why People Love It" PT synthesis */
    uint32_t why_en_off;      /* "Why People Love It" EN synthesis */
} V6GameDisc;

typedef struct {
    uint16_t game_idx;
    uint16_t qual_mask;
    uint8_t  gem_score;
    uint8_t  conf_tier;       /* 2=medium, 3=high */
    uint8_t  pos_voices;
    uint8_t  obscurity;
    uint32_t why_pt_off;
    uint32_t why_en_off;
    uint32_t evid_pt_off;
    uint32_t evid_en_off;
} V6RadarItem;

typedef struct {
    uint16_t game_idx;
    uint8_t  br_conf;         /* 2=medium, 3=high */
    uint8_t  br_voices;
    uint32_t basis_pt_off;
    uint32_t basis_en_off;
    uint32_t story_pt_off;
    uint32_t story_en_off;
} V6BrazilItem;

typedef struct {
    uint16_t target_idx;
    uint16_t shared_qual_mask;
    uint8_t  score;
    uint8_t  reason_code;     /* 0=shared_qualities, 1=same_genre+qualities, 2=hidden_gem+qualities */
} V6AdjRec;

typedef struct {
    int           loaded;
    uint32_t      n_games;
    uint32_t      radar_cnt;
    uint32_t      brazil_cnt;
    uint32_t      adj_cnt;
    V6GameDisc   *games;
    V6RadarItem  *radar;
    V6BrazilItem *brazil;
    V6AdjRec     *adj;
    char         *str_pool;
    uint32_t      str_len;
    size_t        mem_bytes;
    uint64_t      load_us;
} V6DiscoveryPack;

static V6DiscoveryPack g_v6_disc;

static const char *v6_qual_label(int bit, int pt) {
    static const char *const PT[V6_QUAL_COUNT] = {
        "Trilha marcante",
        "Pixel art primorosa",
        "Plataforma subestimado",
        "Combate desafiador",
        "Excelente cooperativo",
        "Mecânicas únicas",
        "Atmosfera envolvente",
        "História cativante",
        "Level design criativo",
        "Curto e memorável",
        "Chefes memoráveis",
        "Clássico cult",
        "Memória brasileira",
        "Feito técnico"
    };
    static const char *const EN[V6_QUAL_COUNT] = {
        "Great soundtrack",
        "Beautiful pixel art",
        "Underrated platformer",
        "Challenging combat",
        "Excellent co-op",
        "Unique mechanics",
        "Strong atmosphere",
        "Compelling story",
        "Innovative level design",
        "Short & memorable",
        "Excellent boss fights",
        "Cult classic",
        "Brazilian nostalgia",
        "Hardware achievement"
    };
    if (bit < 0 || bit >= V6_QUAL_COUNT) return "";
    return pt ? PT[bit] : EN[bit];
}

static inline const char *v6_disc_str(uint32_t off) {
    if (!g_v6_disc.loaded || !g_v6_disc.str_pool || off >= g_v6_disc.str_len) return "";
    return g_v6_disc.str_pool + off;
}

static size_t v6_disc_mem_usage_bytes(void) {
    return g_v6_disc.mem_bytes;
}

static void v6_disc_free(void) {
    free(g_v6_disc.games);
    free(g_v6_disc.radar);
    free(g_v6_disc.brazil);
    free(g_v6_disc.adj);
    free(g_v6_disc.str_pool);
    memset(&g_v6_disc, 0, sizeof(g_v6_disc));
}

static void v6_disc_load(void) {
    v6_disc_free();
    uint64_t t0 = 0;
    {
        struct timespec ts;
        if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
            t0 = (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
    }

    char path[512];
    snprintf(path, sizeof(path), "%s/frogui/curator/v6_discovery.bin", SD_ROOT);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    if (fseeko(f, 0, SEEK_END) != 0) { fclose(f); return; }
    off_t fsz = ftello(f);
    if (fsz < 44 || fsz > 2 * 1024 * 1024) { fclose(f); return; }
    if (fseeko(f, 0, SEEK_SET) != 0) { fclose(f); return; }

    uint8_t *raw = (uint8_t *)malloc((size_t)fsz);
    if (!raw) { fclose(f); return; }
    if (fread(raw, 1, (size_t)fsz, f) != (size_t)fsz) { free(raw); fclose(f); return; }
    fclose(f);

    if (memcmp(raw, "CSP1", 4) != 0) { free(raw); return; }
    uint16_t ver  = c3_rd16(raw + 4);
    uint16_t kind = c3_rd16(raw + 6);
    uint32_t str_len = c3_rd32(raw + 20);
    uint32_t crc     = c3_rd32(raw + 24);
    if (ver != 1 || kind != 6 || 28u + str_len > (size_t)fsz) { free(raw); return; }
    if (c3_crc32(raw + 28, (size_t)fsz - 28u) != crc) { free(raw); return; }

    size_t body_len = (size_t)fsz - 28u - str_len;
    if (body_len < 16u) { free(raw); return; }

    const uint8_t *p = raw + 28;
    uint32_t n_games    = c3_rd32(p + 0);
    uint32_t radar_cnt  = c3_rd32(p + 4);
    uint32_t brazil_cnt = c3_rd32(p + 8);
    uint32_t adj_cnt    = c3_rd32(p + 12);
    p += 16;

    size_t need = 16u + (size_t)n_games * 24u + (size_t)radar_cnt * 24u
                + (size_t)brazil_cnt * 20u + (size_t)adj_cnt * 8u;
    if (n_games > 65535u || radar_cnt > 1024u || brazil_cnt > 512u || adj_cnt > 65535u ||
        body_len < need || str_len == 0) {
        free(raw);
        return;
    }

    V6GameDisc   *games  = (V6GameDisc *)calloc(n_games ? n_games : 1, sizeof(V6GameDisc));
    V6RadarItem  *radar  = (V6RadarItem *)calloc(radar_cnt ? radar_cnt : 1, sizeof(V6RadarItem));
    V6BrazilItem *brazil = (V6BrazilItem *)calloc(brazil_cnt ? brazil_cnt : 1, sizeof(V6BrazilItem));
    V6AdjRec     *adj    = (V6AdjRec *)calloc(adj_cnt ? adj_cnt : 1, sizeof(V6AdjRec));
    char         *pool   = (char *)malloc(str_len + 1u);
    if (!games || !radar || !brazil || !adj || !pool) {
        free(games); free(radar); free(brazil); free(adj); free(pool); free(raw);
        return;
    }

    for (uint32_t i = 0; i < n_games; i++) {
        games[i].comm_qual_mask = c3_rd16(p + 0);
        games[i].edit_qual_mask = c3_rd16(p + 2);
        games[i].gem_score      = p[4];
        games[i].gem_conf       = p[5];
        games[i].br_conf        = p[6];
        games[i].pos_voices     = p[7];
        games[i].adj_count      = p[8];
        games[i].flags          = p[9];
        games[i].adj_start      = c3_rd32(p + 12);
        games[i].why_pt_off     = c3_rd32(p + 16);
        games[i].why_en_off     = c3_rd32(p + 20);
        if (games[i].adj_start + games[i].adj_count > adj_cnt) {
            games[i].adj_start = 0;
            games[i].adj_count = 0;
        }
        p += 24;
    }
    for (uint32_t i = 0; i < radar_cnt; i++) {
        radar[i].game_idx    = c3_rd16(p + 0);
        radar[i].qual_mask   = c3_rd16(p + 2);
        radar[i].gem_score   = p[4];
        radar[i].conf_tier   = p[5];
        radar[i].pos_voices  = p[6];
        radar[i].obscurity   = p[7];
        radar[i].why_pt_off  = c3_rd32(p + 8);
        radar[i].why_en_off  = c3_rd32(p + 12);
        radar[i].evid_pt_off = c3_rd32(p + 16);
        radar[i].evid_en_off = c3_rd32(p + 20);
        p += 24;
    }
    for (uint32_t i = 0; i < brazil_cnt; i++) {
        brazil[i].game_idx     = c3_rd16(p + 0);
        brazil[i].br_conf      = p[2];
        brazil[i].br_voices    = p[3];
        brazil[i].basis_pt_off = c3_rd32(p + 4);
        brazil[i].basis_en_off = c3_rd32(p + 8);
        brazil[i].story_pt_off = c3_rd32(p + 12);
        brazil[i].story_en_off = c3_rd32(p + 16);
        p += 20;
    }
    for (uint32_t i = 0; i < adj_cnt; i++) {
        adj[i].target_idx       = c3_rd16(p + 0);
        adj[i].shared_qual_mask = c3_rd16(p + 2);
        adj[i].score            = p[4];
        adj[i].reason_code      = p[5];
        p += 8;
    }
    memcpy(pool, raw + 28 + body_len, str_len);
    pool[str_len] = '\0';
    free(raw);

    g_v6_disc.loaded     = 1;
    g_v6_disc.n_games    = n_games;
    g_v6_disc.radar_cnt  = radar_cnt;
    g_v6_disc.brazil_cnt = brazil_cnt;
    g_v6_disc.adj_cnt    = adj_cnt;
    g_v6_disc.games      = games;
    g_v6_disc.radar      = radar;
    g_v6_disc.brazil     = brazil;
    g_v6_disc.adj        = adj;
    g_v6_disc.str_pool   = pool;
    g_v6_disc.str_len    = str_len;
    g_v6_disc.mem_bytes  = (size_t)n_games * sizeof(V6GameDisc)
                         + (size_t)radar_cnt * sizeof(V6RadarItem)
                         + (size_t)brazil_cnt * sizeof(V6BrazilItem)
                         + (size_t)adj_cnt * sizeof(V6AdjRec)
                         + str_len + 1u;
    {
        struct timespec ts;
        if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0 && t0 > 0) {
            uint64_t t1 = (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
            g_v6_disc.load_us = (t1 >= t0) ? (t1 - t0) : 0;
        }
    }
}

static inline const V6GameDisc *v6_disc_for_game(int gi) {
    if (!g_v6_disc.loaded || gi < 0 || (uint32_t)gi >= g_v6_disc.n_games) return NULL;
    return &g_v6_disc.games[gi];
}

static inline int v6_disc_radar_count(void) {
    return g_v6_disc.loaded ? (int)g_v6_disc.radar_cnt : 0;
}

static inline const V6RadarItem *v6_disc_radar_get(int idx) {
    if (!g_v6_disc.loaded || idx < 0 || (uint32_t)idx >= g_v6_disc.radar_cnt) return NULL;
    return &g_v6_disc.radar[idx];
}

static inline const V6RadarItem *v6_disc_radar_find_game(int gi) {
    if (!g_v6_disc.loaded || gi < 0) return NULL;
    for (uint32_t i = 0; i < g_v6_disc.radar_cnt; i++) {
        if ((int)g_v6_disc.radar[i].game_idx == gi) return &g_v6_disc.radar[i];
    }
    return NULL;
}

static inline int v6_disc_brazil_count(void) {
    return g_v6_disc.loaded ? (int)g_v6_disc.brazil_cnt : 0;
}

static inline const V6BrazilItem *v6_disc_brazil_get(int idx) {
    if (!g_v6_disc.loaded || idx < 0 || (uint32_t)idx >= g_v6_disc.brazil_cnt) return NULL;
    return &g_v6_disc.brazil[idx];
}

static inline int v6_disc_adj_count(int gi) {
    const V6GameDisc *gd = v6_disc_for_game(gi);
    return gd ? (int)gd->adj_count : 0;
}

static inline const V6AdjRec *v6_disc_adj_get(int gi, int k) {
    const V6GameDisc *gd = v6_disc_for_game(gi);
    if (!gd || k < 0 || k >= (int)gd->adj_count) return NULL;
    uint32_t idx = gd->adj_start + (uint32_t)k;
    if (idx >= g_v6_disc.adj_cnt) return NULL;
    return &g_v6_disc.adj[idx];
}

/* Format up to `max_q` controlled quality labels from a bitmask into `out` */
static void v6_format_qual_list(uint16_t mask, int pt, int max_q, char *out, size_t sz) {
    if (!out || sz == 0) return;
    out[0] = '\0';
    int n = 0;
    size_t pos = 0;
    for (int b = 0; b < V6_QUAL_COUNT && n < max_q; b++) {
        if (!(mask & (uint16_t)(1u << b))) continue;
        const char *lbl = v6_qual_label(b, pt);
        if (!lbl[0]) continue;
        int w = snprintf(out + pos, sz - pos, "%s%s", n > 0 ? " · " : "", lbl);
        if (w < 0 || pos + (size_t)w >= sz) break;
        pos += (size_t)w;
        n++;
    }
}

#endif /* CURATOR_V6_DISC_DATA_H */

#ifndef CURATOR_V6_DISC_DATA_ONLY
#ifndef CURATOR_V6_DISC_UI_H
#define CURATOR_V6_DISC_UI_H

/* ============================================================================
 * EXPERIENCE A: SCR_RADAR ("Radar de Pérolas / Hidden Gems Radar")
 * ============================================================================ */
#define V6_RADAR_FILT_CNT 7

static uint16_t v6_radar_filter_mask(int tab) {
    switch (tab) {
        case 1: return (uint16_t)(1u << 0);                        /* Soundtrack */
        case 2: return (uint16_t)(1u << 1);                        /* Pixel Art */
        case 3: return (uint16_t)((1u << 3) | (1u << 10));         /* Combat & Bosses */
        case 4: return (uint16_t)(1u << 4);                        /* Co-op */
        case 5: return (uint16_t)((1u << 5) | (1u << 8));          /* Mechanics & Levels */
        case 6: return (uint16_t)((1u << 11) | (1u << 13));        /* Cult & Hardware */
        default: return 0xFFFFu;                                   /* All Gems */
    }
}

static int v6_radar_filtered_list(int tab, int *out_idx, int cap) {
    int n = 0;
    int total = v6_disc_radar_count();
    uint16_t fmask = v6_radar_filter_mask(tab);
    for (int i = 0; i < total && n < cap; i++) {
        const V6RadarItem *ri = v6_disc_radar_get(i);
        if (!ri || ri->game_idx >= (uint16_t)gm_count()) continue;
        if (!gm_avail((int)ri->game_idx)) continue;
        if (tab != 0 && (ri->qual_mask & fmask) == 0) continue;
        out_idx[n++] = i;
    }
    return n;
}

static void act_open_radar(int tab) {
    nav_push(SCR_RADAR, 0);
    g_st.sub_tab = (tab >= 0 && tab < V6_RADAR_FILT_CNT) ? tab : 0;
    g_st.sel = 0;
    g_st.scroll = 0;
    g_st.focus_zone = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void render_radar(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    int tab = g_st.sub_tab;
    if (tab < 0 || tab >= V6_RADAR_FILT_CNT) tab = 0;

    /* 1. Header */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    draw_role_text(g_fb, 16, 7, 390,
                   pt ? "< Radar de Pérolas · Descoberta" : "< Hidden Gems Radar · Discovery",
                   P->text, TYPE_ACTION);
    hit_add(0, 0, 300, 32, HIT_DET_BACK, 0, 0);

    char cnt_hdr[32];
    snprintf(cnt_hdr, sizeof(cnt_hdr), pt ? "%d joias" : "%d gems", v6_disc_radar_count());
    int cw_h = typo_measure(TYPE_BADGE, cnt_hdr);
    draw_role_text(g_fb, C_W - 16 - cw_h, 8, cw_h + 6, cnt_hdr, P->accent, TYPE_BADGE);

    /* 2. Controlled Quality Filter Strip (L/R or focus_zone=2) */
    fill_rect(g_fb, 0, 32, C_W, 32, P->canvas);
    fill_rect(g_fb, 0, 63, C_W, 1, P->separator);
    static const char *const FL_PT[V6_RADAR_FILT_CNT] = {
        "Todas", "Trilha", "Pixel Art", "Combate", "Co-op", "Mecânicas", "Cult"
    };
    static const char *const FL_EN[V6_RADAR_FILT_CNT] = {
        "All", "OST", "Pixel Art", "Combat", "Co-op", "Mechanics", "Cult"
    };
    int tx = 14;
    for (int i = 0; i < V6_RADAR_FILT_CNT; i++) {
        const char *lbl = pt ? FL_PT[i] : FL_EN[i];
        int bw = typo_measure(TYPE_BADGE, lbl) + 16;
        int act = (tab == i);
        int foc = (g_st.focus_zone == 2 && tab == i);
        if (act) {
            fill_rounded(g_fb, tx, 36, bw, 22, 6, P->accent, 255);
        } else {
            fill_rounded(g_fb, tx, 36, bw, 22, 6, P->surface, 255);
            stroke_rounded(g_fb, tx, 36, bw, 22, 6, 1, P->border);
        }
        if (foc) draw_focus_frame(g_fb, P, tx, 36, bw, 22, 6, 0);
        draw_role_text(g_fb, tx + 8, 39, bw - 10, lbl, act ? P->on_accent : P->text2, TYPE_BADGE);
        hit_add(tx, 33, bw, 28, HIT_V6_RADAR_TAB, i, 0);
        tx += bw + 6;
    }

    int list_idx[256];
    int cnt = v6_radar_filtered_list(tab, list_idx, 256);
    if (cnt <= 0) {
        draw_role_wrapped(g_fb, 24, 96, C_W - 48, 3,
                          pt ? "Nenhuma pérola qualificada neste filtro com ROM disponível."
                             : "No qualified hidden gems in this filter with an available ROM.",
                          P->text2, TYPE_BODY, 80, 300);
        render_footer(P, NULL, NULL, NULL, T(STR_BACK));
        return;
    }

    if (g_st.sel < 0) g_st.sel = 0;
    if (g_st.sel >= cnt) g_st.sel = cnt - 1;
    int vis = 7;
    if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
    if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
    if (g_st.scroll < 0) g_st.scroll = 0;

    /* 3. Left List (x=14..242) + Right "Why Should I Play This?" Stage (x=254..626) */
    int ly = 72, lw = 226, row_h = 48, gap = 5;
    for (int i = 0; i < vis && (g_st.scroll + i) < cnt; i++) {
        int pos = g_st.scroll + i;
        const V6RadarItem *ri = v6_disc_radar_get(list_idx[pos]);
        if (!ri) continue;
        int gi = (int)ri->game_idx;
        int ry = ly + i * (row_h + gap);
        int foc = (g_st.focus_zone == 1 && g_st.sel == pos);
        fill_rounded(g_fb, 14, ry, lw, row_h, 8, foc ? P->raised : P->surface, 255);
        if (foc) draw_focus_frame(g_fb, P, 14, ry, lw, row_h, 8, 0);
        else if (P->is_hc) stroke_rounded(g_fb, 14, ry, lw, row_h, 8, 1, P->separator);

        draw_game_cover(g_fb, P, gi, RES_VAR_THUMB, 20, ry + 5, 36, 38, 0);
        draw_role_text(g_fb, 62, ry + 6, lw - 70, gm_title(gi), foc ? P->text : P->text2, TYPE_META);
        char sub[48];
        snprintf(sub, sizeof(sub), "%s · %u pts", gm_plat_name(gi), (unsigned)ri->gem_score);
        draw_role_text(g_fb, 62, ry + 26, lw - 70, sub, ri->conf_tier >= 3 ? P->positive : P->warning, TYPE_BADGE);
        hit_add(14, ry, lw, row_h, HIT_V6_RADAR_ITEM, pos, 0);
    }
    draw_scrollbar(g_fb, P, 243, ly, vis * (row_h + gap), g_st.scroll, cnt, vis);

    /* Right Showcase Stage: "Why should I play this?" */
    const V6RadarItem *sel_r = v6_disc_radar_get(list_idx[g_st.sel]);
    if (sel_r) {
        int gi = (int)sel_r->game_idx;
        int sx = 254, sy = 72, sw = C_W - sx - 14, sh = C_H - 36 - sy - 4;
        fill_rounded(g_fb, sx, sy, sw, sh, 12, P->surface, 255);
        stroke_rounded(g_fb, sx, sy, sw, sh, 12, 1, P->border);

        /* Top media + title + confidence badge */
        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, sx + 14, sy + 14, 88, 112, 1);
        int rx = sx + 114, rw = sw - 128;

        const char *conf_lbl = (sel_r->conf_tier >= 3)
            ? (pt ? "ALTA CONFIANÇA" : "HIGH CONFIDENCE")
            : (pt ? "CONFIANÇA MÉDIA" : "MEDIUM CONFIDENCE");
        uint16_t conf_bg = (sel_r->conf_tier >= 3) ? P->positive_bg : P->warning_bg;
        uint16_t conf_fg = (sel_r->conf_tier >= 3) ? P->positive    : P->warning;
        int cbw = typo_measure(TYPE_BADGE, conf_lbl) + 14;
        fill_rounded(g_fb, rx, sy + 14, cbw, 20, 5, conf_bg, 255);
        draw_role_text(g_fb, rx + 7, sy + 16, cbw - 10, conf_lbl, conf_fg, TYPE_BADGE);

        char sc_p[24];
        snprintf(sc_p, sizeof(sc_p), "Radar %u", (unsigned)sel_r->gem_score);
        int spw = typo_measure(TYPE_BADGE, sc_p) + 12;
        if (rx + cbw + 6 + spw <= sx + sw - 12) {
            fill_rounded(g_fb, rx + cbw + 6, sy + 14, spw, 20, 5, P->raised, 255);
            draw_role_text(g_fb, rx + cbw + 12, sy + 16, spw - 8, sc_p, P->accent, TYPE_BADGE);
        }

        draw_role_wrapped(g_fb, rx, sy + 40, rw, 2, gm_title(gi), P->text, TYPE_SECTION, sy + 38, sy + 92);
        char pmeta[80];
        int yr = gm_year(gi);
        if (yr > 0) snprintf(pmeta, sizeof(pmeta), "%s · %d · %s", gm_plat_name(gi), yr, gm_genre(gi));
        else        snprintf(pmeta, sizeof(pmeta), "%s · %s", gm_plat_name(gi), gm_genre(gi));
        draw_role_text(g_fb, rx, sy + 94, rw, pmeta, P->text2, TYPE_BADGE);

        /* Controlled Quality Chips */
        int qx = sx + 14, qy = sy + 136;
        int drawn_q = 0;
        for (int b = 0; b < V6_QUAL_COUNT && drawn_q < 3; b++) {
            if (!(sel_r->qual_mask & (uint16_t)(1u << b))) continue;
            const char *ql = v6_qual_label(b, pt);
            int qw = typo_measure(TYPE_BADGE, ql) + 14;
            if (qx + qw > sx + sw - 14) break;
            fill_rounded(g_fb, qx, qy, qw, 20, 5, P->raised, 255);
            stroke_rounded(g_fb, qx, qy, qw, 20, 5, 1, P->accent);
            draw_role_text(g_fb, qx + 7, qy + 2, qw - 10, ql, P->accent, TYPE_BADGE);
            qx += qw + 6;
            drawn_q++;
        }

        /* "Why should I play this?" box */
        int wy = sy + 166;
        fill_rounded(g_fb, sx + 14, wy, sw - 28, 128, 8, P->raised, 255);
        fill_rect(g_fb, sx + 14, wy + 8, 3, 112, P->accent);
        draw_role_text(g_fb, sx + 26, wy + 8, sw - 46,
                       pt ? "POR QUE JOGAR ISSO?" : "WHY SHOULD I PLAY THIS?",
                       P->accent, TYPE_BADGE);
        const char *why_s = pt ? v6_disc_str(sel_r->why_pt_off) : v6_disc_str(sel_r->why_en_off);
        draw_role_wrapped_clean(g_fb, sx + 26, wy + 28, sw - 46, 4, why_s, P->text, TYPE_META, wy + 26, wy + 102);

        const char *ev_s = pt ? v6_disc_str(sel_r->evid_pt_off) : v6_disc_str(sel_r->evid_en_off);
        draw_role_text(g_fb, sx + 26, wy + 105, sw - 46, ev_s, P->positive, TYPE_BADGE);

        /* Direct Play + Dossier action buttons */
        int by = sy + sh - 46;
        draw_primary_btn(g_fb, P, sx + 14, by, 152, 34, T(STR_PLAY), 1, 0);
        hit_add(sx + 14, by, 152, 34, HIT_V6_RADAR_PLAY, gi, 0);
        draw_secondary_btn(g_fb, P, sx + 176, by, sw - 190, 34, T(STR_GAME_DETAILS), 0, 0);
        hit_add(sx + 176, by, sw - 190, 34, HIT_V6_RADAR_DOSSIER, gi, 0);
    }

    /* 4. Footer */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", pt ? "Qualidade" : "Quality");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", pt ? "Aleatório" : "Shuffle");
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

static void handle_radar_input(void) {
    if (btn_back_pressed()) { nav_pop(); curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
    int list_idx[256];
    int cnt = v6_radar_filtered_list(g_st.sub_tab, list_idx, 256);

    if (input_was_pressed(FROG_BTN_L1) || (g_st.focus_zone == 2 && input_was_pressed(FROG_BTN_LEFT))) {
        g_st.sub_tab = (g_st.sub_tab + V6_RADAR_FILT_CNT - 1) % V6_RADAR_FILT_CNT;
        g_st.sel = 0; g_st.scroll = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    if (input_was_pressed(FROG_BTN_R1) || (g_st.focus_zone == 2 && input_was_pressed(FROG_BTN_RIGHT))) {
        g_st.sub_tab = (g_st.sub_tab + 1) % V6_RADAR_FILT_CNT;
        g_st.sel = 0; g_st.scroll = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    if (g_st.focus_zone == 2) {
        if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) { g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        return;
    }
    if (cnt <= 0) return;

    if (input_repeat(FROG_BTN_UP)) {
        if (g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else { g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
    } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < cnt) {
        g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_SELECT) && cnt > 1) {
        g_rng_state = g_rng_state * 1664525u + 1013904223u;
        int nxt = (int)((g_rng_state >> 8) % (unsigned)cnt);
        if (nxt == g_st.sel) nxt = (g_st.sel + 1) % cnt;
        g_st.sel = nxt;
        curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < cnt) {
        const V6RadarItem *ri = v6_disc_radar_get(list_idx[g_st.sel]);
        if (ri) act_open_details_tab((int)ri->game_idx, 0);
    } else if (btn_confirm_pressed() && g_st.sel < cnt) {
        const V6RadarItem *ri = v6_disc_radar_get(list_idx[g_st.sel]);
        if (ri) attempt_launch_game((int)ri->game_idx);
    }
}

/* ============================================================================
 * EXPERIENCE D: SCR_BRAZIL_SHELF ("Memórias do Brasil / Brazilian Memory Shelf")
 * ============================================================================ */
static int v6_brazil_filtered_list(int tab, int *out_idx, int cap) {
    int n = 0;
    int total = v6_disc_brazil_count();
    for (int i = 0; i < total && n < cap; i++) {
        const V6BrazilItem *bi = v6_disc_brazil_get(i);
        if (!bi || bi->game_idx >= (uint16_t)gm_count()) continue;
        const char *bas = v6_disc_str(bi->basis_pt_off);
        int is_hist = (strstr(bas, "História BR") != NULL);
        if (tab == 1 && !is_hist) continue;
        if (tab == 2 && is_hist) continue;
        out_idx[n++] = i;
    }
    return n;
}

static void act_open_brazil_shelf(int tab) {
    nav_push(SCR_BRAZIL_SHELF, 0);
    g_st.sub_tab = (tab >= 0 && tab < 3) ? tab : 0;
    g_st.sel = 0;
    g_st.scroll = 0;
    g_st.focus_zone = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void render_brazil_shelf(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    int tab = g_st.sub_tab % 3;

    /* 1. Header */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    draw_role_text(g_fb, 16, 7, 420,
                   pt ? "< Memórias do Brasil · TecToy & Locadoras"
                      : "< Brazilian Memory Shelf · TecToy & Rental Era",
                   P->text, TYPE_ACTION);
    hit_add(0, 0, 320, 32, HIT_DET_BACK, 0, 0);

    char cnt_hdr[32];
    snprintf(cnt_hdr, sizeof(cnt_hdr), pt ? "%d jogos" : "%d games", v6_disc_brazil_count());
    int cw_h = typo_measure(TYPE_BADGE, cnt_hdr);
    draw_role_text(g_fb, C_W - 16 - cw_h, 8, cw_h + 6, cnt_hdr, P->positive, TYPE_BADGE);

    /* 2. Tabs: Todas | História BR / TecToy | Comunidade BR */
    fill_rect(g_fb, 0, 32, C_W, 32, P->canvas);
    fill_rect(g_fb, 0, 63, C_W, 1, P->separator);
    const char *tabs_pt[3] = { "Todas as Memórias", "História BR & TecToy", "Relatos da Comunidade BR" };
    const char *tabs_en[3] = { "All Memories", "Verified BR History", "BR Community Voices" };
    int tx = 14;
    for (int i = 0; i < 3; i++) {
        const char *lbl = pt ? tabs_pt[i] : tabs_en[i];
        int bw = typo_measure(TYPE_BADGE, lbl) + 18;
        int act = (tab == i);
        int foc = (g_st.focus_zone == 2 && tab == i);
        fill_rounded(g_fb, tx, 36, bw, 22, 6, act ? P->positive : P->surface, 255);
        if (!act) stroke_rounded(g_fb, tx, 36, bw, 22, 6, 1, P->border);
        if (foc) draw_focus_frame(g_fb, P, tx, 36, bw, 22, 6, 0);
        draw_role_text(g_fb, tx + 9, 39, bw - 12, lbl, act ? P->on_accent : P->text2, TYPE_BADGE);
        hit_add(tx, 33, bw, 28, HIT_V6_BR_TAB, i, 0);
        tx += bw + 8;
    }

    int list_idx[128];
    int cnt = v6_brazil_filtered_list(tab, list_idx, 128);
    if (cnt <= 0) {
        draw_role_wrapped(g_fb, 24, 96, C_W - 48, 3,
                          pt ? "Nenhum título brasileiro verificado neste filtro."
                             : "No verified Brazilian titles in this filter.",
                          P->text2, TYPE_BODY, 80, 300);
        render_footer(P, NULL, NULL, NULL, T(STR_BACK));
        return;
    }

    if (g_st.sel < 0) g_st.sel = 0;
    if (g_st.sel >= cnt) g_st.sel = cnt - 1;
    int vis = 7;
    if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
    if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
    if (g_st.scroll < 0) g_st.scroll = 0;

    /* 3. Left List + Right Brazilian Heritage Showcase */
    int ly = 72, lw = 226, row_h = 48, gap = 5;
    for (int i = 0; i < vis && (g_st.scroll + i) < cnt; i++) {
        int pos = g_st.scroll + i;
        const V6BrazilItem *bi = v6_disc_brazil_get(list_idx[pos]);
        if (!bi) continue;
        int gi = (int)bi->game_idx;
        int ry = ly + i * (row_h + gap);
        int foc = (g_st.focus_zone == 1 && g_st.sel == pos);
        fill_rounded(g_fb, 14, ry, lw, row_h, 8, foc ? P->raised : P->surface, 255);
        if (foc) draw_focus_frame(g_fb, P, 14, ry, lw, row_h, 8, 0);
        else if (P->is_hc) stroke_rounded(g_fb, 14, ry, lw, row_h, 8, 1, P->separator);

        draw_game_cover(g_fb, P, gi, RES_VAR_THUMB, 20, ry + 5, 36, 38, 0);
        draw_role_text(g_fb, 62, ry + 6, lw - 70, gm_title(gi), foc ? P->text : P->text2, TYPE_META);
        char sub[48];
        if (bi->br_voices > 0)
            snprintf(sub, sizeof(sub), "%s · %u BR", gm_plat_name(gi), (unsigned)bi->br_voices);
        else
            snprintf(sub, sizeof(sub), "%s · TecToy/BR", gm_plat_name(gi));
        draw_role_text(g_fb, 62, ry + 26, lw - 70, sub, bi->br_conf >= 3 ? P->positive : P->warning, TYPE_BADGE);
        hit_add(14, ry, lw, row_h, HIT_V6_BR_ITEM, pos, 0);
    }
    draw_scrollbar(g_fb, P, 243, ly, vis * (row_h + gap), g_st.scroll, cnt, vis);

    const V6BrazilItem *sel_b = v6_disc_brazil_get(list_idx[g_st.sel]);
    if (sel_b) {
        int gi = (int)sel_b->game_idx;
        int sx = 254, sy = 72, sw = C_W - sx - 14, sh = C_H - 36 - sy - 4;
        fill_rounded(g_fb, sx, sy, sw, sh, 12, P->surface, 255);
        stroke_rounded(g_fb, sx, sy, sw, sh, 12, 1, P->border);

        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, sx + 14, sy + 14, 88, 112, 1);
        int rx = sx + 114, rw = sw - 128;

        const char *basis = pt ? v6_disc_str(sel_b->basis_pt_off) : v6_disc_str(sel_b->basis_en_off);
        int bbw = typo_measure(TYPE_BADGE, basis) + 14;
        if (bbw > rw) bbw = rw;
        fill_rounded(g_fb, rx, sy + 14, bbw, 20, 5, P->positive_bg, 255);
        draw_role_text(g_fb, rx + 7, sy + 16, bbw - 10, basis, P->positive, TYPE_BADGE);

        draw_role_wrapped(g_fb, rx, sy + 40, rw, 2, gm_title(gi), P->text, TYPE_SECTION, sy + 38, sy + 92);
        char pmeta[80];
        int yr = gm_year(gi);
        if (yr > 0) snprintf(pmeta, sizeof(pmeta), "%s · %d · %s", gm_plat_name(gi), yr, gm_dev(gi));
        else        snprintf(pmeta, sizeof(pmeta), "%s · %s", gm_plat_name(gi), gm_dev(gi));
        draw_role_text(g_fb, rx, sy + 94, rw, pmeta, P->text2, TYPE_BADGE);

        int wy = sy + 142;
        fill_rounded(g_fb, sx + 14, wy, sw - 28, 150, 8, P->raised, 255);
        fill_rect(g_fb, sx + 14, wy + 8, 3, 134, P->positive);
        draw_role_text(g_fb, sx + 26, wy + 8, sw - 46,
                       pt ? "MEMÓRIA BRASILEIRA VERIFICADA" : "VERIFIED BRAZILIAN MEMORY",
                       P->positive, TYPE_BADGE);
        const char *story = pt ? v6_disc_str(sel_b->story_pt_off) : v6_disc_str(sel_b->story_en_off);
        draw_role_wrapped_clean(g_fb, sx + 26, wy + 28, sw - 46, 5, story, P->text, TYPE_META, wy + 26, wy + 138);

        int by = sy + sh - 46;
        if (gm_avail(gi)) {
            draw_primary_btn(g_fb, P, sx + 14, by, 152, 34, T(STR_PLAY), 1, 0);
            hit_add(sx + 14, by, 152, 34, HIT_V6_BR_PLAY, gi, 0);
            draw_secondary_btn(g_fb, P, sx + 176, by, sw - 190, 34, T(STR_GAME_DETAILS), 0, 0);
            hit_add(sx + 176, by, sw - 190, 34, HIT_V6_BR_DOSSIER, gi, 0);
        } else {
            draw_primary_btn(g_fb, P, sx + 14, by, sw - 28, 34, T(STR_GAME_DETAILS), 1, 0);
            hit_add(sx + 14, by, sw - 28, 34, HIT_V6_BR_DOSSIER, gi, 0);
        }
    }

    /* 4. Footer */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", pt ? "Filtro" : "Filter");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", pt ? "Aleatório" : "Shuffle");
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

static void handle_brazil_shelf_input(void) {
    if (btn_back_pressed()) { nav_pop(); curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
    int list_idx[128];
    int cnt = v6_brazil_filtered_list(g_st.sub_tab % 3, list_idx, 128);

    if (input_was_pressed(FROG_BTN_L1) || (g_st.focus_zone == 2 && input_was_pressed(FROG_BTN_LEFT))) {
        g_st.sub_tab = (g_st.sub_tab + 2) % 3;
        g_st.sel = 0; g_st.scroll = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    if (input_was_pressed(FROG_BTN_R1) || (g_st.focus_zone == 2 && input_was_pressed(FROG_BTN_RIGHT))) {
        g_st.sub_tab = (g_st.sub_tab + 1) % 3;
        g_st.sel = 0; g_st.scroll = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    if (g_st.focus_zone == 2) {
        if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) { g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        return;
    }
    if (cnt <= 0) return;

    if (input_repeat(FROG_BTN_UP)) {
        if (g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else { g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
    } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < cnt) {
        g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_SELECT) && cnt > 1) {
        g_rng_state = g_rng_state * 1664525u + 1013904223u;
        int nxt = (int)((g_rng_state >> 8) % (unsigned)cnt);
        if (nxt == g_st.sel) nxt = (g_st.sel + 1) % cnt;
        g_st.sel = nxt;
        curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < cnt) {
        const V6BrazilItem *bi = v6_disc_brazil_get(list_idx[g_st.sel]);
        if (bi) act_open_details_tab((int)bi->game_idx, 0);
    } else if (btn_confirm_pressed() && g_st.sel < cnt) {
        const V6BrazilItem *bi = v6_disc_brazil_get(list_idx[g_st.sel]);
        if (bi) {
            if (gm_avail((int)bi->game_idx)) attempt_launch_game((int)bi->game_idx);
            else act_open_details_tab((int)bi->game_idx, 0);
        }
    }
}

/* ============================================================================
 * FIRST-RUN LANGUAGE PICKER MODAL (Shown automatically on first boot!)
 * ============================================================================ */
static int g_lang_welcome_open = 0;
static int g_lang_welcome_sel  = 0; /* 0 = English, 1 = Português (Brasil) */

static void apply_lang_welcome_choice(int sel) {
    g_prefs.language = (sel == 0) ? LANG_EN : LANG_PT;
    g_prefs.first_boot_done = 1;
    curator_prefs_save();
    emu_sync_frogui_settings(g_prefs.emu_scale_filter);
    g_list_dirty = 1;
    g_home_dirty = 1;
    layout_clear();
    g_lang_welcome_open = 0;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void render_lang_welcome_modal(const CuratorPalette *P) {
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 245 : 210);
    hit_add(0, 0, C_W, C_H, HIT_NONE, 0, 0);

    int mw = 588, mh = 344, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    fill_rect(g_fb, mx + 24, my + 16, 4, 42, P->accent);

    draw_role_text(g_fb, mx + 38, my + 16, mw - 64, "CURATOR OS v6.1  ·  WELCOME / BEM-VINDO", P->accent, TYPE_BADGE);
    draw_role_text(g_fb, mx + 38, my + 34, mw - 64, "Choose your language  /  Escolha seu idioma", P->text, TYPE_SECTION);

    int cy = my + 78, cw = 262, ch = 178, gap = 16;
    int cx0 = mx + 24;
    for (int i = 0; i < 2; i++) {
        int cx = cx0 + i * (cw + gap);
        int foc = (g_lang_welcome_sel == i);
        fill_rounded(g_fb, cx, cy, cw, ch, 12, foc ? P->raised : P->surface, 255);
        fill_rounded(g_fb, cx, cy, cw, 5, 2, foc ? P->accent : P->border, 255);
        if (foc) draw_focus_frame(g_fb, P, cx, cy, cw, ch, 12, 0);
        else     stroke_rounded(g_fb, cx, cy, cw, ch, 12, 1, P->border);

        const char *tag   = (i == 0) ? "EN  ·  INTERNATIONAL" : "PT-BR  ·  BRASIL";
        const char *title = (i == 0) ? "English" : "Português (Brasil)";
        const char *desc  = (i == 0)
            ? "Full interface, 6,120 dossiers, Hidden Gems Radar, Community Voices & Interactive Museum in English."
            : "Interface completa, 6.120 dossiês, Radar de Pérolas, Voz do Sofá e Memórias do Brasil em português.";
        const char *cta   = (i == 0) ? "A · Start in English" : "A · Começar em Português";

        draw_role_text(g_fb, cx + 16, cy + 16, cw - 32, tag, foc ? P->accent : P->text2, TYPE_BADGE);
        draw_role_text(g_fb, cx + 16, cy + 38, cw - 32, title, P->text, TYPE_HERO_TITLE);
        draw_role_wrapped_clean(g_fb, cx + 16, cy + 74, cw - 32, 3, desc, P->text2, TYPE_META, cy + 70, cy + 138);

        int by = cy + ch - 34;
        fill_rounded(g_fb, cx + 14, by, cw - 28, 24, 6, foc ? P->accent : P->canvas, 255);
        int tw = typo_measure(TYPE_BADGE, cta);
        draw_role_text(g_fb, cx + (cw - tw) / 2, by + 4, cw - 32, cta, foc ? P->on_accent : P->text2, TYPE_BADGE);
        hit_add(cx, cy, cw, ch, HIT_LANG_WELCOME_PICK, i, 0);
    }

    draw_role_text(g_fb, mx + 24, my + mh - 64, mw - 48,
                   "You can switch language anytime in Settings  ·  Você pode trocar depois em Ajustes",
                   P->text2, TYPE_BADGE);

    int fy = my + mh - 36;
    fill_rect(g_fb, mx + 14, fy, mw - 28, 1, P->separator);
    int fx = mx + 24;
    fx = draw_action_hint(g_fb, P, fx, fy + 8, "L/R", "Select / Selecionar");
    draw_action_hint(g_fb, P, fx, fy + 8, glyph_confirm(), "Confirm / Confirmar");
}

static void handle_lang_welcome_input(void) {
    if (input_was_pressed(FROG_BTN_LEFT) || input_was_pressed(FROG_BTN_L1)) {
        if (g_lang_welcome_sel != 0) {
            g_lang_welcome_sel = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
    } else if (input_was_pressed(FROG_BTN_RIGHT) || input_was_pressed(FROG_BTN_R1)) {
        if (g_lang_welcome_sel != 1) {
            g_lang_welcome_sel = 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
    } else if (btn_confirm_pressed() || input_was_pressed(FROG_BTN_START)) {
        apply_lang_welcome_choice(g_lang_welcome_sel);
    }
}

#endif /* CURATOR_V6_DISC_UI_H */
#endif /* !CURATOR_V6_DISC_DATA_ONLY */
