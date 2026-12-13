/*
 * curator_v6_discovery.h — Curator OS v7 Living Cartridge Museum Discovery Vault
 *
 * Dual-section header:
 *   1. Define CURATOR_V6_DISC_DATA_ONLY before including to expose structs,
 *      16 controlled discoverable qualities, and O(1) binary loader (`v6_discovery.bin`, CSP1 kind=6, ver=2).
 *   2. Include normally after curator_v6_hub.h to expose:
 *      - SCR_RADAR        ("Discovery Vault / Cofre de Descobertas" — 3 Categories + Full-Bleed Gameplay Stage + Cartridge Tray)
 *      - SCR_BRAZIL_SHELF ("Brazilian Memory Vault / Estante do Brasil" — Full-Bleed Gameplay Stage + Cartridge Tray)
 *      - First-Run Language Picker Modal ("English / Português (Brasil)")
 *
 * ZERO file I/O inside render_*(). All structures parsed via MIPS32-safe c3_rd16/c3_rd32.
 */
#ifndef CURATOR_V6_DISC_DATA_H
#define CURATOR_V6_DISC_DATA_H

#define V6_QUAL_COUNT 16

typedef struct {
    uint16_t comm_qual_mask;  /* community-evidenced qualities (bits 0..15) */
    uint16_t edit_qual_mask;  /* editorial-evidenced qualities (bits 0..15) */
    uint8_t  gem_score;       /* 0..99 */
    uint8_t  gem_conf;        /* 0=none, 1=single_voice/editorial, 2=medium, 3=high */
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
    uint8_t  conf_tier;       /* 1=single_voice/editorial, 2=medium, 3=high */
    uint8_t  pos_voices;
    uint8_t  obscurity;
    uint8_t  cat_mask;        /* bit0=Certified Hidden Gems, bit1=Community Discoveries, bit2=Forgotten & Curious */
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
        "Feito técnico",
        "Ação arcade afiada",
        "Versão memorável"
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
        "Hardware achievement",
        "Tight arcade feel",
        "Standout edition"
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
    if (fsz < 44 || fsz > 3 * 1024 * 1024) { fclose(f); return; }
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
    if ((ver != 1 && ver != 2) || kind != 6 || 28u + str_len > (size_t)fsz) { free(raw); return; }
    if (c3_crc32(raw + 28, (size_t)fsz - 28u) != crc) { free(raw); return; }

    size_t body_len = (size_t)fsz - 28u - str_len;
    if (body_len < 16u) { free(raw); return; }

    const uint8_t *p = raw + 28;
    uint32_t n_games    = c3_rd32(p + 0);
    uint32_t radar_cnt  = c3_rd32(p + 4);
    uint32_t brazil_cnt = c3_rd32(p + 8);
    uint32_t adj_cnt    = c3_rd32(p + 12);
    p += 16;

    size_t rad_rec_sz = (ver >= 2) ? 28u : 24u;
    size_t need = 16u + (size_t)n_games * 24u + (size_t)radar_cnt * rad_rec_sz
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
        radar[i].game_idx   = c3_rd16(p + 0);
        radar[i].qual_mask  = c3_rd16(p + 2);
        radar[i].gem_score  = p[4];
        radar[i].conf_tier  = p[5];
        radar[i].pos_voices = p[6];
        radar[i].obscurity  = p[7];
        if (ver >= 2) {
            radar[i].cat_mask    = p[8];
            radar[i].why_pt_off  = c3_rd32(p + 12);
            radar[i].why_en_off  = c3_rd32(p + 16);
            radar[i].evid_pt_off = c3_rd32(p + 20);
            radar[i].evid_en_off = c3_rd32(p + 24);
            p += 28;
        } else {
            radar[i].cat_mask    = 1;
            radar[i].why_pt_off  = c3_rd32(p + 8);
            radar[i].why_en_off  = c3_rd32(p + 12);
            radar[i].evid_pt_off = c3_rd32(p + 16);
            radar[i].evid_en_off = c3_rd32(p + 20);
            p += 24;
        }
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

static inline int v6_disc_cat_count(int cat_idx) {
    if (!g_v6_disc.loaded) return 0;
    uint8_t bit = (uint8_t)(1u << (cat_idx % 3));
    int n = 0;
    for (uint32_t i = 0; i < g_v6_disc.radar_cnt; i++) {
        if (g_v6_disc.radar[i].cat_mask & bit) n++;
    }
    return n;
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
 * DISCOVER ENVIRONMENT — THE CARTRIDGE VAULT (`SCR_RADAR`)
 *   3 Honest Categories: Certified Hidden Gems | Community Discoveries | Forgotten & Curious
 *   Visual Craft: Full-width cinematic gameplay backdrop (`gal_f`) spotlighting the active game,
 *                 editorial headline, 3 evidence-backed qualities, direct Play/Dossier/Museum CTA,
 *                 over a tactile horizontal sliding Cartridge Display Tray at the bottom!
 * ============================================================================ */
#define V7_VAULT_CATS  3
#define V7_QUAL_FILTS  8

static int g_vault_qual_filter = 0; /* 0=All, 1=OST, 2=Pixel, 3=Combat, 4=Co-op, 5=Mechanics, 6=Arcade, 7=Hardware */

static uint16_t v7_vault_qual_mask(int qf) {
    switch (qf) {
        case 1: return (uint16_t)(1u << 0);
        case 2: return (uint16_t)(1u << 1);
        case 3: return (uint16_t)((1u << 3) | (1u << 10));
        case 4: return (uint16_t)(1u << 4);
        case 5: return (uint16_t)((1u << 5) | (1u << 8));
        case 6: return (uint16_t)((1u << 14) | (1u << 9));
        case 7: return (uint16_t)((1u << 13) | (1u << 15));
        default: return 0xFFFFu;
    }
}

static const char *v7_vault_qual_name(int qf, int pt) {
    static const char *const PT[V7_QUAL_FILTS] = {
        "Todas", "Trilha", "Pixel Art", "Combate", "Co-op", "Mecânicas", "Arcade", "Hardware"
    };
    static const char *const EN[V7_QUAL_FILTS] = {
        "All Qualities", "Soundtrack", "Pixel Art", "Combat", "Co-op", "Mechanics", "Arcade", "Hardware"
    };
    if (qf < 0 || qf >= V7_QUAL_FILTS) qf = 0;
    return pt ? PT[qf] : EN[qf];
}

/* Build category-filtered list (for Tabs 1 & 2, lead with fresh non-certified titles first
 * so every Vault wing immediately opens onto distinct games while preserving multi-membership!) */
static int v7_vault_filtered_list(int cat_tab, int qf, int *out_idx, int cap) {
    int n = 0;
    int total = v6_disc_radar_count();
    uint8_t cbit = (uint8_t)(1u << (cat_tab % V7_VAULT_CATS));
    uint16_t fmask = v7_vault_qual_mask(qf);

    for (int pass = 0; pass < 2 && n < cap; pass++) {
        for (int i = 0; i < total && n < cap; i++) {
            const V6RadarItem *ri = v6_disc_radar_get(i);
            if (!ri || ri->game_idx >= (uint16_t)gm_count()) continue;
            if (!gm_avail((int)ri->game_idx)) continue;
            if ((ri->cat_mask & cbit) == 0) continue;
            if (qf != 0 && (ri->qual_mask & fmask) == 0) continue;
            if (cat_tab == 0) {
                if (pass == 1) break;
                out_idx[n++] = i;
            } else if (cat_tab == 1) {
                int is_cert = (ri->cat_mask & 1) != 0;
                if ((pass == 0 && !is_cert) || (pass == 1 && is_cert))
                    out_idx[n++] = i;
            } else {
                int is_pure_curious = ((ri->cat_mask & 3) == 0);
                if ((pass == 0 && is_pure_curious) || (pass == 1 && !is_pure_curious))
                    out_idx[n++] = i;
            }
        }
    }
    return n;
}

static void act_open_radar(int tab) {
    nav_push(SCR_RADAR, 0);
    g_st.sub_tab = (tab >= 0 && tab < V7_VAULT_CATS) ? tab : 0;
    g_st.sel = 0;
    g_st.scroll = 0;
    g_st.focus_zone = 1;
    g_vault_qual_filter = 0;
    ui_trigger_stage_fade();
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

/* Reusable tactile horizontal Cartridge Display Tray (used by Discovery Vault & Brazilian Memory Vault!) */
static void draw_vault_cartridge_tray(const CuratorPalette *P, const int *game_indices,
                                      const uint8_t *scores, int cnt, int sel, int *io_scroll,
                                      int hit_action, int y0, int tray_h, int focused_zone) {
    int vis = 5;
    if (sel < 0) sel = 0;
    if (sel >= cnt) sel = cnt > 0 ? cnt - 1 : 0;
    int first = *io_scroll;
    if (sel < first) first = sel;
    if (sel >= first + vis) first = sel - vis + 1;
    if (first < 0) first = 0;
    if (cnt > vis && first > cnt - vis) first = cnt - vis;
    *io_scroll = first;

    /* Subtle dark vault tray rail */
    fill_rect(g_fb, 0, y0, C_W, tray_h, P->is_hc ? P->canvas : blend565(P->canvas, P->surface, 95));
    fill_rect(g_fb, 0, y0, C_W, 1, P->separator);

    int gap = 10, pad_x = 16;
    int cw = (C_W - pad_x * 2 - gap * (vis - 1)) / vis; /* ~113px per cartridge */
    int ch = tray_h - 14;
    for (int k = 0; k < vis && first + k < cnt; k++) {
        int pos = first + k;
        int gi = game_indices[pos];
        if (gi < 0 || gi >= gm_count()) continue;
        int foc = (focused_zone && sel == pos);
        int cx = pad_x + k * (cw + gap);
        int cy = y0 + 9 - (foc ? 5 : 0); /* Tactile -5px cartridge lift on selection! */
        uint16_t pacc = platform_accent_color(gm_plat_id(gi), P->is_dark);

        fill_rounded(g_fb, cx, cy, cw, ch, 8, foc ? P->raised : P->surface, 255);
        fill_rounded(g_fb, cx + 6, cy + 3, cw - 12, 3, 1, pacc, 255);
        if (foc) {
            draw_focus_frame(g_fb, P, cx, cy, cw, ch, 8, 0);
            draw_brass_brackets(g_fb, cx - 2, cy - 2, cw + 4, ch + 4, P->focus);
        } else if (P->is_hc) {
            stroke_rounded(g_fb, cx, cy, cw, ch, 8, 1, P->separator);
        }

        /* Artwork (box art OR real gameplay thumbnail — ZERO blank boxes across 99.57% of catalog!) */
        int art_h = ch - 42;
        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cx + 6, cy + 8, cw - 12, art_h, 0);

        draw_role_text(g_fb, cx + 6, cy + ch - 30, cw - 12, gm_title(gi), foc ? P->text : P->text2, TYPE_BADGE);
        char sub[32];
        (void)scores;
        const char *pid = gm_plat_id(gi);
        char pup[12];
        int pi = 0;
        for (; pid[pi] && pi < 10; pi++) pup[pi] = (char)toupper((unsigned char)pid[pi]);
        pup[pi] = '\0';
        if (strcmp(pup, "SEGA") == 0) strcpy(pup, "MD");
        int gyr = gm_year(gi);
        if (gyr > 0)
            snprintf(sub, sizeof(sub), "%s · %d", pup, gyr);
        else
            snprintf(sub, sizeof(sub), "%s", pup);
        draw_role_text(g_fb, cx + 6, cy + ch - 16, cw - 12, sub, foc ? P->accent : P->text2, TYPE_BADGE);

        hit_add(cx, cy, cw, ch, hit_action, pos, 0);
    }

    /* Subtle position rail indicator */
    if (cnt > vis) {
        int bar_w = C_W - 32;
        int thumb_w = (bar_w * vis) / cnt;
        if (thumb_w < 24) thumb_w = 24;
        int thumb_x = 16 + ((bar_w - thumb_w) * first) / (cnt - vis);
        fill_rect(g_fb, 16, y0 + tray_h - 3, bar_w, 2, P->separator);
        fill_rect(g_fb, thumb_x, y0 + tray_h - 3, thumb_w, 2, P->accent);
    }
}

static void render_radar(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    int tab = g_st.sub_tab % V7_VAULT_CATS;

    /* 1. Top Bar: Vault Identity + 3 Honest Discovery Category Tabs (ZERO cramped 7-pill row!) */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    char hdr[96];
    snprintf(hdr, sizeof(hdr), pt ? "< Cofre de Descobertas · %d jogos" : "< Discovery Vault · %d games",
             v6_disc_radar_count());
    draw_role_text(g_fb, 16, 7, 360, hdr, P->text, TYPE_ACTION);
    hit_add(0, 0, 290, 32, HIT_DET_BACK, 0, 0);

    /* Right L2 Quality Filter + brass START Forgotten Masterpiece Session portal! */
    char qf_lbl[48];
    snprintf(qf_lbl, sizeof(qf_lbl), "L2 · %s", v7_vault_qual_name(g_vault_qual_filter, pt));
    int qfw = typo_measure(TYPE_BADGE, qf_lbl) + 14;
    int qfx = C_W - 14 - qfw;
    fill_rounded(g_fb, qfx, 5, qfw, 22, 6, g_vault_qual_filter ? P->accent : P->raised, 255);
    draw_role_text(g_fb, qfx + 7, 8, qfw - 10, qf_lbl,
                   g_vault_qual_filter ? P->on_accent : P->text2, TYPE_BADGE);

    const char *fm_lbl = pt ? "START · Obra-Prima" : "START · Masterpiece";
    int fmw = typo_measure(TYPE_BADGE, fm_lbl) + 16;
    int fmx = qfx - 8 - fmw;
    if (fmx > 250) {
        fill_rounded(g_fb, fmx, 5, fmw, 22, 6, P->raised, 255);
        stroke_rounded(g_fb, fmx, 5, fmw, 22, 6, 1, P->focus);
        draw_role_text(g_fb, fmx + 8, 8, fmw - 10, fm_lbl, P->focus, TYPE_BADGE);
        hit_add(fmx, 0, fmw, 32, HIT_FM_OPEN, 0, 0);
    }

    /* Category Bar (3 spacious tabs: Certified Hidden Gems | Community Discoveries | Forgotten & Curious) */
    fill_rect(g_fb, 0, 32, C_W, 32, P->canvas);
    fill_rect(g_fb, 0, 63, C_W, 1, P->separator);
    int c0 = v6_disc_cat_count(0), c1 = v6_disc_cat_count(1), c2 = v6_disc_cat_count(2);
    char tlbl[3][48];
    if (pt) {
        snprintf(tlbl[0], sizeof(tlbl[0]), "Pérolas Certificadas (%d)", c0);
        snprintf(tlbl[1], sizeof(tlbl[1]), "Comunidade (%d)", c1);
        snprintf(tlbl[2], sizeof(tlbl[2]), "Esquecidos & Curiosos (%d)", c2);
    } else {
        snprintf(tlbl[0], sizeof(tlbl[0]), "Certified Gems (%d)", c0);
        snprintf(tlbl[1], sizeof(tlbl[1]), "Community Picks (%d)", c1);
        snprintf(tlbl[2], sizeof(tlbl[2]), "Forgotten & Curious (%d)", c2);
    }
    int tx = 16;
    for (int i = 0; i < V7_VAULT_CATS; i++) {
        int bw = typo_measure(TYPE_ACTION, tlbl[i]) + 16;
        int act = (tab == i);
        int foc = (g_st.focus_zone == 2 && tab == i);
        if (act) fill_rounded(g_fb, tx, 35, bw, 24, 6, P->raised, 255);
        if (foc) draw_focus_frame(g_fb, P, tx, 35, bw, 24, 6, 0);
        draw_role_text(g_fb, tx + 8, 38, bw - 10, tlbl[i], act ? P->text : P->text2, TYPE_ACTION);
        if (act) fill_rounded(g_fb, tx + 6, 60, bw - 12, 3, 1, P->focus, 255);
        hit_add(tx, 32, bw, 31, HIT_V6_RADAR_TAB, i, 0);
        tx += bw + 10;
    }

    static int s_rad_list[600];
    static int s_rad_games[600];
    static uint8_t s_rad_scores[600];
    int cnt = v7_vault_filtered_list(tab, g_vault_qual_filter, s_rad_list, 600);
    if (cnt <= 0) {
        draw_role_wrapped(g_fb, 28, 120, C_W - 56, 3,
                          pt ? "Nenhum jogo encontrado neste filtro. Pressione L2 para voltar a Todas as Qualidades."
                             : "No games match this quality filter. Press L2 to reset to All Qualities.",
                          P->text2, TYPE_BODY, 100, 300);
        render_footer(P, NULL, NULL, NULL, T(STR_BACK));
        return;
    }
    for (int i = 0; i < cnt; i++) {
        const V6RadarItem *ri = v6_disc_radar_get(s_rad_list[i]);
        s_rad_games[i]  = ri ? (int)ri->game_idx : -1;
        s_rad_scores[i] = ri ? ri->gem_score : 0;
    }
    if (g_st.sel < 0) g_st.sel = 0;
    if (g_st.sel >= cnt) g_st.sel = cnt - 1;

    /* 2. FULL-WIDTH CINEMATIC GAMEPLAY SPOTLIGHT STAGE (y=64..322, 640x258!) */
    const V6RadarItem *sel_r = v6_disc_radar_get(s_rad_list[g_st.sel]);
    int stage_y = 64, stage_h = 258;
    if (sel_r) {
        int gi = (int)sel_r->game_idx;
        uint16_t pacc = platform_accent_color(gm_plat_id(gi), P->is_dark);
        int has_bg = draw_game_stage_backdrop(g_fb, P, gi, 0, stage_y, C_W, stage_h, 1);
        if (!has_bg) draw_atmos_stage(g_fb, P, 0, stage_y, C_W, stage_h, pacc);

        /* Right-side framed authentic Cover / Gameplay Plaque inside museum vitrine */
        int cov_w = 104, cov_h = 132;
        int cov_x = C_W - cov_w - 20, cov_y = stage_y + 16;
        fill_rounded(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, 6, P->surface, 200);
        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cov_x, cov_y, cov_w, cov_h, 0);
        draw_brass_brackets(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, P->focus);

        /* Left Editorial Storytelling Column (x=22..498) */
        int lx = 22, lw = cov_x - lx - 18;

        /* Honest Category + Confidence Kicker (NEVER hides weak evidence!) */
        const char *kicker = "";
        uint16_t kcol = P->accent;
        if (tab == 0) {
            kicker = (sel_r->conf_tier >= 3)
                ? (pt ? "PÉROLA CERTIFICADA · ALTA CONFIANÇA" : "CERTIFIED HIDDEN GEM · HIGH CONFIDENCE")
                : (pt ? "PÉROLA CERTIFICADA · CONFIANÇA MÉDIA" : "CERTIFIED HIDDEN GEM · MEDIUM CONFIDENCE");
            kcol = P->positive;
        } else if (tab == 1) {
            kicker = (sel_r->pos_voices >= 2)
                ? (pt ? "DESCOBERTA DA COMUNIDADE · MÚLTIPLAS VOZES" : "COMMUNITY DISCOVERY · MULTIPLE VOICES")
                : (pt ? "DESCOBERTA DA COMUNIDADE · 1 RELATO DETALHADO" : "COMMUNITY DISCOVERY · 1 DETAILED VOICE");
            kcol = (sel_r->pos_voices >= 2) ? P->accent : P->warning;
        } else {
            kicker = pt ? "ESQUECIDO & CURIOSO · ACERVO HISTÓRICO" : "FORGOTTEN & CURIOUS · ARCHIVAL SPOTLIGHT";
            kcol = P->warning;
        }
        fill_rect(g_fb, lx, stage_y + 15, 3, 14, kcol);
        draw_role_text(g_fb, lx + 10, stage_y + 14, lw - 10, kicker, kcol, TYPE_BADGE);

        /* Bold Console Display Title + Platform/Year */
        int th = draw_role_wrapped(g_fb, lx, stage_y + 34, lw, 2, gm_title(gi), P->text, TYPE_HERO_TITLE, stage_y + 30, stage_y + 96);
        char pmeta[96];
        int yr = gm_year(gi);
        if (yr > 0) snprintf(pmeta, sizeof(pmeta), "%s  ·  %d  ·  %s  ·  #%d / %d",
                             gm_plat_name(gi), yr, gm_genre(gi), g_st.sel + 1, cnt);
        else        snprintf(pmeta, sizeof(pmeta), "%s  ·  %s  ·  #%d / %d",
                             gm_plat_name(gi), gm_genre(gi), g_st.sel + 1, cnt);
        draw_role_text(g_fb, lx, stage_y + 36 + th, lw, pmeta, P->text2, TYPE_META);

        /* Editorial Magazine Headline ("Why should I play this?") in warm Source Sans 3! */
        int hy = stage_y + 60 + th;
        const char *why_s = pt ? v6_disc_str(sel_r->why_pt_off) : v6_disc_str(sel_r->why_en_off);
        draw_role_wrapped_clean(g_fb, lx, hy, lw, 2, why_s, P->text, TYPE_BODY, hy - 2, stage_y + 162);

        /* Up to 3 Concise Evidence-Backed Quality Tags + Transparent Evidence Line */
        int qy = stage_y + 166;
        int qx = lx, drawn_q = 0;
        for (int b = 0; b < V6_QUAL_COUNT && drawn_q < 3; b++) {
            if (!(sel_r->qual_mask & (uint16_t)(1u << b))) continue;
            const char *ql = v6_qual_label(b, pt);
            int qw = typo_measure(TYPE_BADGE, ql) + 14;
            if (qx + qw > C_W - 20) break;
            fill_rounded(g_fb, qx, qy, qw, 20, 5, P->raised, 235);
            stroke_rounded(g_fb, qx, qy, qw, 20, 5, 1, P->accent);
            draw_role_text(g_fb, qx + 7, qy + 2, qw - 10, ql, P->accent, TYPE_BADGE);
            qx += qw + 6;
            drawn_q++;
        }
        const char *ev_s = pt ? v6_disc_str(sel_r->evid_pt_off) : v6_disc_str(sel_r->evid_en_off);
        draw_role_text(g_fb, lx, stage_y + 192, C_W - 44, ev_s, P->positive, TYPE_BADGE);

        /* Tactile Action Bar: Play | Dossier | Museum */
        int by = stage_y + stage_h - 42;
        draw_primary_btn_ex(g_fb, P, lx, by, 134, 32, T(STR_PLAY), 1, TYPE_ACTION, 1);
        icon_play(g_fb, lx + 12, by + 10, P->on_accent);
        hit_add(lx, by, 134, 32, HIT_V6_RADAR_PLAY, gi, 0);

        draw_secondary_btn(g_fb, P, lx + 144, by, 146, 32, T(STR_GAME_DETAILS), 0, 0);
        hit_add(lx + 144, by, 146, 32, HIT_V6_RADAR_DOSSIER, gi, 0);

        const char *mus_lbl = pt ? "X · Museu" : "X · Museum";
        draw_secondary_btn(g_fb, P, lx + 300, by, 126, 32, mus_lbl, 0, 0);
        hit_add(lx + 300, by, 126, 32, HIT_TOP_TAB, 2, 0);
    }

    /* 3. BOTTOM HORIZONTAL SLIDING CARTRIDGE DISPLAY TRAY (y=322..448, 5 tactile cartridges!) */
    draw_vault_cartridge_tray(P, s_rad_games, s_rad_scores, cnt, g_st.sel, &g_st.scroll,
                              HIT_V6_RADAR_ITEM, 322, 126, g_st.focus_zone == 1);

    /* 4. Footer */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", pt ? "Categoria" : "Category");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L2", pt ? "Qualidade" : "Quality");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", pt ? "Próxima" : "Next Gem");
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

static void handle_radar_input(void) {
    if (btn_back_pressed()) { nav_pop(); ui_trigger_transition(-1); curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
    static int s_rad_list[600];
    int cnt = v7_vault_filtered_list(g_st.sub_tab % V7_VAULT_CATS, g_vault_qual_filter, s_rad_list, 600);

    if (input_was_pressed(FROG_BTN_L1) || (g_st.focus_zone == 2 && input_was_pressed(FROG_BTN_LEFT))) {
        g_st.sub_tab = (g_st.sub_tab + V7_VAULT_CATS - 1) % V7_VAULT_CATS;
        g_st.sel = 0; g_st.scroll = 0;
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    if (input_was_pressed(FROG_BTN_R1) || (g_st.focus_zone == 2 && input_was_pressed(FROG_BTN_RIGHT))) {
        g_st.sub_tab = (g_st.sub_tab + 1) % V7_VAULT_CATS;
        g_st.sel = 0; g_st.scroll = 0;
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    if (input_was_pressed(FROG_BTN_L2)) {
        g_vault_qual_filter = (g_vault_qual_filter + 1) % V7_QUAL_FILTS;
        g_st.sel = 0; g_st.scroll = 0;
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    if (input_was_pressed(FROG_BTN_START)) {
        act_open_fm_session(0);
        return;
    }
    if (input_was_pressed(FROG_BTN_X)) {
        nav_switch_top_tab(2);
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return;
    }
    if (g_st.focus_zone == 2) {
        if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) { g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        return;
    }
    if (cnt <= 0) return;

    /* Horizontal Cartridge Tray navigation (LEFT/RIGHT glides smoothly; UP focuses category bar; DOWN jumps +5!) */
    if (input_repeat(FROG_BTN_LEFT)) {
        if (g_st.sel > 0) { g_st.sel--; ui_trigger_focus_pulse(); ui_trigger_stage_fade(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
    } else if (input_repeat(FROG_BTN_RIGHT) && g_st.sel + 1 < cnt) {
        g_st.sel++; ui_trigger_focus_pulse(); ui_trigger_stage_fade(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_UP)) {
        g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < cnt) {
        g_st.sel += 5;
        if (g_st.sel >= cnt) g_st.sel = cnt - 1;
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_SELECT) && cnt > 1) {
        g_rng_state = g_rng_state * 1664525u + 1013904223u;
        int nxt = (int)((g_rng_state >> 8) % (unsigned)cnt);
        if (nxt == g_st.sel) nxt = (g_st.sel + 1) % cnt;
        g_st.sel = nxt;
        ui_trigger_stage_fade();
        curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < cnt) {
        const V6RadarItem *ri = v6_disc_radar_get(s_rad_list[g_st.sel]);
        if (ri) act_open_details_tab((int)ri->game_idx, 0);
    } else if (btn_confirm_pressed() && g_st.sel < cnt) {
        const V6RadarItem *ri = v6_disc_radar_get(s_rad_list[g_st.sel]);
        if (ri) attempt_launch_game((int)ri->game_idx);
    }
}

/* ============================================================================
 * EXPERIENCE D: SCR_BRAZIL_SHELF ("Brazilian Memory Vault / Estante do Brasil")
 *   Upgraded to v7 Full-Bleed Gameplay Stage + Horizontal Cartridge Tray!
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
    ui_trigger_stage_fade();
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void render_brazil_shelf(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    int tab = g_st.sub_tab % 3;

    /* 1. Header */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    draw_role_text(g_fb, 16, 7, 440,
                   pt ? "< Memórias do Brasil · TecToy & Locadoras"
                      : "< Brazilian Memory Shelf · TecToy & Rental Era",
                   P->text, TYPE_ACTION);
    hit_add(0, 0, 340, 32, HIT_DET_BACK, 0, 0);

    char cnt_hdr[32];
    snprintf(cnt_hdr, sizeof(cnt_hdr), pt ? "%d jogos" : "%d games", v6_disc_brazil_count());
    int cw_h = typo_measure(TYPE_BADGE, cnt_hdr);
    draw_role_text(g_fb, C_W - 16 - cw_h, 8, cw_h + 6, cnt_hdr, P->positive, TYPE_BADGE);

    /* 2. Tabs */
    fill_rect(g_fb, 0, 32, C_W, 32, P->canvas);
    fill_rect(g_fb, 0, 63, C_W, 1, P->separator);
    const char *tabs_pt[3] = { "Todas as Memórias", "História BR & TecToy", "Comunidade BR" };
    const char *tabs_en[3] = { "All Memories", "Verified BR History", "BR Community Voices" };
    int tx = 16;
    for (int i = 0; i < 3; i++) {
        const char *lbl = pt ? tabs_pt[i] : tabs_en[i];
        int bw = typo_measure(TYPE_ACTION, lbl) + 16;
        int act = (tab == i);
        int foc = (g_st.focus_zone == 2 && tab == i);
        if (act) fill_rounded(g_fb, tx, 35, bw, 24, 6, P->raised, 255);
        if (foc) draw_focus_frame(g_fb, P, tx, 35, bw, 24, 6, 0);
        draw_role_text(g_fb, tx + 8, 38, bw - 10, lbl, act ? P->text : P->text2, TYPE_ACTION);
        if (act) fill_rounded(g_fb, tx + 6, 60, bw - 12, 3, 1, P->positive, 255);
        hit_add(tx, 32, bw, 31, HIT_V6_BR_TAB, i, 0);
        tx += bw + 10;
    }

    int list_idx[128], game_idx[128];
    uint8_t br_v[128];
    int cnt = v6_brazil_filtered_list(tab, list_idx, 128);
    if (cnt <= 0) {
        draw_role_wrapped(g_fb, 24, 110, C_W - 48, 3,
                          pt ? "Nenhum título brasileiro verificado neste filtro."
                             : "No verified Brazilian titles in this filter.",
                          P->text2, TYPE_BODY, 80, 300);
        render_footer(P, NULL, NULL, NULL, T(STR_BACK));
        return;
    }
    for (int i = 0; i < cnt; i++) {
        const V6BrazilItem *bi = v6_disc_brazil_get(list_idx[i]);
        game_idx[i] = bi ? (int)bi->game_idx : -1;
        br_v[i] = bi ? bi->br_voices : 0;
    }
    if (g_st.sel < 0) g_st.sel = 0;
    if (g_st.sel >= cnt) g_st.sel = cnt - 1;

    /* 3. FULL-WIDTH BRAZILIAN MEMORY GAMEPLAY STAGE (y=64..322, 640x258) */
    const V6BrazilItem *sel_b = v6_disc_brazil_get(list_idx[g_st.sel]);
    int stage_y = 64, stage_h = 258;
    if (sel_b) {
        int gi = (int)sel_b->game_idx;
        uint16_t pacc = platform_accent_color(gm_plat_id(gi), P->is_dark);
        int has_bg = draw_game_stage_backdrop(g_fb, P, gi, 0, stage_y, C_W, stage_h, 1);
        if (!has_bg) draw_atmos_stage(g_fb, P, 0, stage_y, C_W, stage_h, pacc);

        int cov_w = 104, cov_h = 132;
        int cov_x = C_W - cov_w - 20, cov_y = stage_y + 16;
        fill_rounded(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, 6, P->surface, 200);
        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cov_x, cov_y, cov_w, cov_h, 0);
        draw_brass_brackets(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, P->positive);

        int lx = 22, lw = cov_x - lx - 18;
        const char *basis = pt ? v6_disc_str(sel_b->basis_pt_off) : v6_disc_str(sel_b->basis_en_off);
        fill_rect(g_fb, lx, stage_y + 15, 3, 14, P->positive);
        draw_role_text(g_fb, lx + 10, stage_y + 14, lw - 10, basis, P->positive, TYPE_BADGE);

        int th = draw_role_wrapped(g_fb, lx, stage_y + 34, lw, 2, gm_title(gi), P->text, TYPE_HERO_TITLE, stage_y + 30, stage_y + 96);
        char pmeta[96];
        int yr = gm_year(gi);
        if (yr > 0) snprintf(pmeta, sizeof(pmeta), "%s  ·  %d  ·  %s  ·  #%d / %d",
                             gm_plat_name(gi), yr, gm_dev(gi), g_st.sel + 1, cnt);
        else        snprintf(pmeta, sizeof(pmeta), "%s  ·  %s  ·  #%d / %d",
                             gm_plat_name(gi), gm_dev(gi), g_st.sel + 1, cnt);
        draw_role_text(g_fb, lx, stage_y + 36 + th, lw, pmeta, P->text2, TYPE_META);

        int sy_t = stage_y + 62 + th;
        const char *story = pt ? v6_disc_str(sel_b->story_pt_off) : v6_disc_str(sel_b->story_en_off);
        draw_role_wrapped_clean(g_fb, lx, sy_t, lw, 4, story, P->text, TYPE_BODY, sy_t - 2, stage_y + 206);

        int by = stage_y + stage_h - 42;
        if (gm_avail(gi)) {
            draw_primary_btn_ex(g_fb, P, lx, by, 134, 32, T(STR_PLAY), 1, TYPE_ACTION, 1);
            icon_play(g_fb, lx + 12, by + 10, P->on_accent);
            hit_add(lx, by, 134, 32, HIT_V6_BR_PLAY, gi, 0);
            draw_secondary_btn(g_fb, P, lx + 144, by, 152, 32, T(STR_GAME_DETAILS), 0, 0);
            hit_add(lx + 144, by, 152, 32, HIT_V6_BR_DOSSIER, gi, 0);
        } else {
            draw_primary_btn_ex(g_fb, P, lx, by, 176, 32, T(STR_GAME_DETAILS), 1, TYPE_ACTION, 1);
            hit_add(lx, by, 176, 32, HIT_V6_BR_DOSSIER, gi, 0);
        }
    }

    /* 4. BOTTOM CARTRIDGE DISPLAY TRAY */
    draw_vault_cartridge_tray(P, game_idx, br_v, cnt, g_st.sel, &g_st.scroll,
                              HIT_V6_BR_ITEM, 322, 126, g_st.focus_zone == 1);

    /* 5. Footer */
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
    if (btn_back_pressed()) { nav_pop(); ui_trigger_transition(-1); curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
    int list_idx[128];
    int cnt = v6_brazil_filtered_list(g_st.sub_tab % 3, list_idx, 128);

    if (input_was_pressed(FROG_BTN_L1) || (g_st.focus_zone == 2 && input_was_pressed(FROG_BTN_LEFT))) {
        g_st.sub_tab = (g_st.sub_tab + 2) % 3;
        g_st.sel = 0; g_st.scroll = 0;
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    if (input_was_pressed(FROG_BTN_R1) || (g_st.focus_zone == 2 && input_was_pressed(FROG_BTN_RIGHT))) {
        g_st.sub_tab = (g_st.sub_tab + 1) % 3;
        g_st.sel = 0; g_st.scroll = 0;
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    if (g_st.focus_zone == 2) {
        if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) { g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        return;
    }
    if (cnt <= 0) return;

    if (input_repeat(FROG_BTN_LEFT)) {
        if (g_st.sel > 0) { g_st.sel--; ui_trigger_focus_pulse(); ui_trigger_stage_fade(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
    } else if (input_repeat(FROG_BTN_RIGHT) && g_st.sel + 1 < cnt) {
        g_st.sel++; ui_trigger_focus_pulse(); ui_trigger_stage_fade(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_UP)) {
        g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < cnt) {
        g_st.sel += 5;
        if (g_st.sel >= cnt) g_st.sel = cnt - 1;
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_SELECT) && cnt > 1) {
        g_rng_state = g_rng_state * 1664525u + 1013904223u;
        int nxt = (int)((g_rng_state >> 8) % (unsigned)cnt);
        if (nxt == g_st.sel) nxt = (g_st.sel + 1) % cnt;
        g_st.sel = nxt;
        ui_trigger_stage_fade();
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

    draw_role_text(g_fb, mx + 38, my + 16, mw - 64, "CURATOR OS v7  ·  WELCOME / BEM-VINDO", P->accent, TYPE_BADGE);
    draw_role_text(g_fb, mx + 38, my + 34, mw - 64, "Choose your language  /  Escolha seu idioma", P->text, TYPE_SECTION);

    int cy = my + 78, cw = 262, ch = 178, gap = 16;
    int cx0 = mx + 24;
    for (int i = 0; i < 2; i++) {
        int cx = cx0 + i * (cw + gap);
        int foc = (g_lang_welcome_sel == i);
        fill_rounded(g_fb, cx, cy, cw, ch, 12, foc ? P->raised : P->surface, 255);
        fill_rounded(g_fb, cx, cy, cw, 5, 2, foc ? P->accent : P->border, 255);
        if (foc) {
            draw_focus_frame(g_fb, P, cx, cy, cw, ch, 12, 0);
            draw_brass_brackets(g_fb, cx - 2, cy - 2, cw + 4, ch + 4, P->focus);
        } else {
            stroke_rounded(g_fb, cx, cy, cw, ch, 12, 1, P->border);
        }

        const char *tag   = (i == 0) ? "EN  ·  INTERNATIONAL" : "PT-BR  ·  BRASIL";
        const char *title = (i == 0) ? "English" : "Português (Brasil)";
        const char *desc  = (i == 0)
            ? "Full console interface, 6,120 dossiers, Discovery Vault, Living Museum & Community Voices in English."
            : "Interface completa, 6.120 dossiês, Cofre de Descobertas, Museu Vivo e Memórias do Brasil em português.";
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
