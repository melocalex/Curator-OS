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
    if (g_cdb3.loaded) {
        if (n_games != g_cdb3.game_count) { free(raw); return; }
        if (body_len >= need + 8u && memcmp(raw + 28u + need, "CGEN", 4) == 0) {
            uint32_t pack_gen = c3_rd32(raw + 28u + need + 4u);
            if (pack_gen != 0u && g_cdb3.generation != 0u && pack_gen != g_cdb3.generation) {
                free(raw);
                return;
            }
        }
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
 *   Three curated collections followed by shelves derived from the local index.
 *   Visual Craft: Full-width cinematic gameplay backdrop (`gal_f`) spotlighting the active game,
 *                 editorial headline, 3 evidence-backed qualities, direct Play/Dossier/Museum CTA,
 *                 over a tactile horizontal sliding Cartridge Display Tray at the bottom!
 * ============================================================================ */
enum {
    VAULT_GEMS, VAULT_COMMUNITY, VAULT_CURIOUS, VAULT_NEW, VAULT_BR, VAULT_DUO,
    VAULT_PIXEL, VAULT_MUSIC, VAULT_EARLY, VAULT_RISK, VAULT_QUICK, VAULT_LONG,
    VAULT_BONUS, V7_VAULT_CATS
};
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
/* Move the opening cartridge each time the Vault is entered. Keep both
   priority groups intact, and keep the order stable through filters and Back. */
static unsigned vault_session;
static int v7_vault_filtered_list(int cat_tab, int qf, uint16_t *out_idx, int cap) {
    int n = 0;
    int total = v6_disc_radar_count();
    uint8_t cbit = (uint8_t)(1u << (cat_tab % V7_VAULT_CATS));
    uint16_t fmask = v7_vault_qual_mask(qf);

    for (int pass = 0; pass < 2 && n < cap; pass++) {
        int first = n;
        for (int i = 0; i < total && n < cap; i++) {
            const V6RadarItem *ri = v6_disc_radar_get(i);
            if (!ri || ri->game_idx >= (uint16_t)gm_count()) continue;
            if (!gm_avail((int)ri->game_idx) || gm_hidden((int)ri->game_idx)) continue;
            if ((ri->cat_mask & cbit) == 0) continue;
            if (qf != 0 && (ri->qual_mask & fmask) == 0) continue;
            if (cat_tab == 0) {
                if (pass == 1) break;
                out_idx[n++] = ri->game_idx;
            } else if (cat_tab == 1) {
                int is_cert = (ri->cat_mask & 1) != 0;
                if ((pass == 0 && !is_cert) || (pass == 1 && is_cert))
                    out_idx[n++] = ri->game_idx;
            } else {
                int is_pure_curious = ((ri->cat_mask & 3) == 0);
                if ((pass == 0 && is_pure_curious) || (pass == 1 && !is_pure_curious))
                    out_idx[n++] = ri->game_idx;
            }
        }
        if (n > first + 1) {
            int fresh = 0;
            for (int j = first; j < n; j++)
                fresh += !rec_previous_has(REC_VAULT, out_idx[j]);
            int lead = first + (int)(vault_session % (unsigned)(n - first));
            if (fresh >= 6) {
                int choice = (int)(vault_session % (unsigned)fresh);
                for (int j = first; j < n; j++) {
                    if (rec_previous_has(REC_VAULT, out_idx[j])) continue;
                    if (choice-- == 0) { lead = j; break; }
                }
            }
            int tmp = out_idx[first];
            out_idx[first] = out_idx[lead];
            out_idx[lead] = tmp;
            unsigned seed = vault_session ^ (2654435761u * (cat_tab + 1u));
            for (int j = n - 1; j > first + 1; j--) {
                seed = seed * 1664525u + 1013904223u;
                int k = first + 1 + (int)((seed >> 8) % (unsigned)(j - first));
                tmp = out_idx[k]; out_idx[k] = out_idx[j]; out_idx[j] = tmp;
            }
        }
    }
    return n;
}

/* Indices only. Art is requested for the two visible shelves. */
enum { VAULT_CAP = 600 };
static uint8_t vault_seen[V7_VAULT_CATS][(VAULT_CAP + 7) / 8];
static uint16_t vault_items[V7_VAULT_CATS][VAULT_CAP];
static int vault_count[V7_VAULT_CATS];
static int vault_cursor[V7_VAULT_CATS];
static unsigned vault_hold;

static int vault_positions[V7_QUAL_FILTS][V7_VAULT_CATS];

static const char *vault_title(int r, int pt) {
    static const char *const titles[V7_VAULT_CATS][2] = {
        {"Certified gems", "Pérolas certificadas"}, {"Community picks", "Da comunidade"},
        {"Forgotten & curious", "Esquecidos e curiosos"}, {"Still unplayed", "Nunca joguei"},
        {"Brazilian memories", "Brasil nostalgia"}, {"Two on the couch", "Sofá para dois"},
        {"Pixel art", "Arte em pixels"}, {"Standout soundtracks", "Trilhas marcantes"},
        {"Early studio work", "Primeiros jogos dos estúdios"},
        {"Outside your routine", "Fora da sua rotina"}, {"Quick rounds", "Partidas rápidas"},
        {"Long adventures", "Aventuras longas"}, {"Collector picks", "Seleção do colecionador"}
    };
    return titles[r][pt];
}

static void vault_add(int row, int gi) {
    if (vault_count[row] < VAULT_CAP) vault_items[row][vault_count[row]++] = (uint16_t)gi;
}

static int vault_next_row(int row, int dir, int wrap) {
    int r = row;
    for (int i = 1; i < V7_VAULT_CATS; i++) {
        r += dir;
        if (r < 0 || r >= V7_VAULT_CATS) {
            if (!wrap) break;
            r = dir > 0 ? 0 : V7_VAULT_CATS - 1;
        }
        if (vault_count[r]) return r;
    }
    return row;
}

static void vault_mark(int r, int pos) {
    if (pos < 0 || pos >= vault_count[r]) return;
    vault_seen[r][pos >> 3] |= 1u << (pos & 7);
    rec_note(REC_VAULT, vault_items[r][pos]);
}

/* Fill all thematic rows in a single catalog pass. Restrict claims to indexed
   evidence. "Early" means earliest dated work in this library for a studio
   with later titles, never a claim about its worldwide debut. */
static void vault_refresh(void) {
    vault_hold = 0;
    memset(vault_count, 0, sizeof(vault_count));
    memset(vault_seen, 0, sizeof(vault_seen));
    int qf = g_vault_qual_filter;
    for (int row = 0; row < VAULT_NEW; row++)
        vault_count[row] = v7_vault_filtered_list(row, qf, vault_items[row], VAULT_CAP);
    int n = gm_count();
    unsigned devs = g_cdb3.dev_name_count;
    typedef struct { uint16_t first, last; } Span;
    Span *years = devs ? calloc(devs, sizeof(Span)) : NULL;
    if (years) for (int i = 0; i < n; i++) {
        unsigned dev = g_cdb3.games[i].dev_id;
        int year = gm_year(i);
        if (!year || dev >= devs || !gm_avail(i) || gm_hidden(i)) continue;
        if (!years[dev].first || year < years[dev].first) years[dev].first = year;
        if (year > years[dev].last) years[dev].last = year;
    }
    /* Visit the catalog exactly once. Avoid a wall of adjacent editions
       when the SD index is alphabetical, including on small libraries. */
    int start = n ? (int)(vault_session % (unsigned)n) : 0;
    int stride = n % 127 ? 127 : n % 37 ? 37 : 1;
    for (int i = 0; i < n; i++) {
        int gi = (start + i * stride) % n;
        if (gi > UINT16_MAX || !gm_avail(gi) || gm_hidden(gi)) continue;
        const V6GameDisc *gd = v6_disc_for_game(gi);
        unsigned mask = gd ? gd->comm_qual_mask | gd->edit_qual_mask : 0;
        if (qf && !(mask & v7_vault_qual_mask(qf))) continue;
        int fresh = !gm_is_played_for_stamp(gi);
        if (fresh) vault_add(VAULT_NEW, gi);
        if (gd && gd->br_conf >= 2) vault_add(VAULT_BR, gi);
        if (gm_is_2p(gi)) vault_add(VAULT_DUO, gi);
        if (mask & v7_vault_qual_mask(2)) vault_add(VAULT_PIXEL, gi);
        if (mask & v7_vault_qual_mask(1)) vault_add(VAULT_MUSIC, gi);
        unsigned dev = g_cdb3.games[gi].dev_id;
        if (years && dev < devs && years[dev].first < years[dev].last &&
            gm_year(gi) == years[dev].first) vault_add(VAULT_EARLY, gi);
        if (fresh && g_cdb3.games[gi].genre_id != UINT16_MAX &&
            (rec_genre >= 0 ? g_cdb3.games[gi].genre_id != rec_genre : gm_is_gem(gi)))
            vault_add(VAULT_RISK, gi);
        if (mask & v7_vault_qual_mask(6)) vault_add(VAULT_QUICK, gi);
        if (gm_genre(gi)[0] && surprise_matches_len(gi, 2)) vault_add(VAULT_LONG, gi);
        if (g_prog.rank_idx >= 1 && gm_is_masterpiece(gi) && fresh) vault_add(VAULT_BONUS, gi);
    }
    free(years);
    for (int r = VAULT_NEW; r < V7_VAULT_CATS; r++) {
        unsigned seed = vault_session ^ ((r + 1u) * 2654435761u);
        for (int i = vault_count[r] - 1; i > 0; i--) {
            seed = seed * 1664525u + 1013904223u;
            int other = (int)((seed >> 8) % (unsigned)(i + 1));
            uint16_t tmp = vault_items[r][i];
            vault_items[r][i] = vault_items[r][other];
            vault_items[r][other] = tmp;
        }
    }
    for (int r = 0; r < V7_VAULT_CATS; r++) {
        int pos = vault_positions[qf][r];
        vault_cursor[r] = pos < vault_count[r] ? pos : 0;
    }
    if (!vault_count[g_st.sub_tab]) g_st.sub_tab = vault_next_row(g_st.sub_tab, 1, 1);
    g_st.sel = vault_cursor[g_st.sub_tab];
    vault_mark(g_st.sub_tab, g_st.sel);
}

static void act_open_radar(int tab) {
    nav_push(SCR_RADAR, 0);
    g_st.sub_tab = (tab >= 0 && tab < V7_VAULT_CATS) ? tab : 0;
    g_vault_qual_filter = 0;
    vault_session = vault_session ? vault_session + 1u : g_rng_state;
    memset(vault_positions, 0, sizeof(vault_positions));
    vault_refresh();
    ui_trigger_stage_fade();
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void vault_focus(int row, int pos) {
    vault_cursor[g_st.sub_tab] = g_st.sel;
    g_st.sub_tab = row;
    g_st.sel = pos;
    vault_cursor[row] = pos;
    vault_positions[g_vault_qual_filter][row] = pos;
    vault_mark(row, pos);
    ui_trigger_stage_fade();
    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
}

/* Sample uniformly from unvisited positions without rearranging the shelves.
   Reset only this row on exhaustion, keeping the current game out of the draw. */
static int vault_shuffle(int row, int pos, int n) {
    uint8_t *seen = vault_seen[row];
    int left = 0;
    for (int i = 0; i < n; i++)
        if (!(seen[i >> 3] & (1u << (i & 7)))) left++;
    if (!left) {
        memset(seen, 0, sizeof(vault_seen[row]));
        seen[pos >> 3] = 1u << (pos & 7);
        left = n - 1;
    }
    g_rng_state = g_rng_state * 1664525u + 1013904223u;
    int choice = (int)((g_rng_state >> 8) % (unsigned)left);
    for (int i = 0; i < n; i++)
        if (!(seen[i >> 3] & (1u << (i & 7))) && choice-- == 0) return i;
    return pos;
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

static void vault_open_museum(void) {
    nav_push(SCR_MUSEUM, 0);
    g_st.nav_tab = 2;
    ui_trigger_transition(1);
    curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
}

static void render_radar(const CuratorPalette *P) {
    const int pt = g_prefs.language == LANG_PT;
    const int tab = g_st.sub_tab, count = vault_count[tab];
    fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);
    draw_role_text(g_fb, 16, 7, 220, pt ? "< Baú de jogos" : "< Game Vault", P->text, TYPE_ACTION);
    hit_add(0, 0, 220, 32, HIT_DET_BACK, 0, 0);
    int total = 0, current = 0;
    for (int r = 0; r < V7_VAULT_CATS; r++) if (vault_count[r]) {
        total++;
        if (r <= tab) current++;
    }
    char position[72];
    snprintf(position, sizeof(position), "%d/%d  ·  %s", current, total, v7_vault_qual_name(g_vault_qual_filter, pt));
    draw_role_text(g_fb, 235, 8, 190, position, P->text2, TYPE_META);
    draw_action_hint(g_fb, P, 430, 6, "START", pt ? "Obra-prima" : "Masterpiece");
    hit_add(430, 0, 210, 32, HIT_FM_OPEN, 0, 0);

    if (count && g_st.sel >= 0 && g_st.sel < count) {
        int gi = vault_items[tab][g_st.sel];
        const V6RadarItem *item = tab < VAULT_NEW ? v6_disc_radar_find_game(gi) : NULL;
        if (!draw_game_stage_backdrop(g_fb, P, gi, 320, 32, 320, 136, STAGE_FEATURE))
            draw_game_cover(g_fb, P, gi, RES_VAR_CARD, 398, 32, 226, 132, 0);
        draw_role_text(g_fb, 16, 40, 360, gm_plat_name(gi), P->accent, TYPE_META);
        int title_h = draw_role_wrapped_clean(g_fb, 16, 61, 360, 2, gm_title(gi),
                                              P->text, TYPE_SECTION, 60, 125);
        int ty = 66 + title_h;
        int lines = (165 - ty) / typo_spec(TYPE_META).line_h;
        const V6GameDisc *gd = v6_disc_for_game(gi);
        const char *why = item ? v6_disc_str(pt ? item->why_pt_off : item->why_en_off)
                        : gd ? v6_disc_str(pt ? gd->why_pt_off : gd->why_en_off) : "";
        char note[160];
        if (tab == VAULT_EARLY) {
            snprintf(note, sizeof(note), pt ? "%s · %d · Primeiro ano no acervo" : "%s · %d · Earliest year in the library",
                     gm_dev(gi), gm_year(gi));
            why = note;
        } else if (tab == VAULT_RISK && rec_anchor >= 0) {
            snprintf(note, sizeof(note), pt ? "Depois de %s, experimente outro gênero · %s" :
                                              "After %s, try a different genre · %s",
                     gm_title(rec_anchor), gm_genre(gi));
            why = note;
        } else if (!item) {
            const Cdb3Dossier *d = cdb3_render_dossier(gi, 0);
            why = d ? c3_dstr(d, pt ? d->hook_pt_off : d->hook_en_off) : "";
            if (!why[0] && gd) {
                v6_format_qual_list(gd->comm_qual_mask | gd->edit_qual_mask, pt, 3, note, sizeof(note));
                why = note;
            }
            if (!why[0]) why = gm_genre(gi);
        }
        if (lines > 0)
            draw_role_wrapped_clean(g_fb, 16, ty, 360, lines > 3 ? 3 : lines,
                                    why, P->text2, TYPE_META, ty, 165);
    } else {
        draw_role_text(g_fb, 16, 72, 608, pt ? "Sem jogos nesta fileira." : "No games on this shelf.", P->text, TYPE_SECTION);
    }

    int rows[2] = {tab, vault_next_row(tab, 1, 0)};
    if (rows[1] == tab) rows[0] = vault_next_row(tab, -1, 0);
    const int visible = g_prefs.text_large ? 3 : 4;
    const int w = (C_W - 32 - 10 * (visible - 1)) / visible;
    for (int line = 0; line < 2; line++) {
        if (line && rows[0] == rows[1]) break;
        int r = rows[line], top = 170 + 138 * line, n = vault_count[r];
        int pos = r == tab ? g_st.sel : vault_cursor[r];
        int first = pos > 0 ? pos - 1 : 0;
        if (first + visible > n) first = n > visible ? n - visible : 0;
        char counter[30];
        snprintf(counter, sizeof(counter), "%d / %d", n ? pos + 1 : 0, n);
        draw_shelf_heading(g_fb, P, 16, top, vault_title(r, pt), counter, r == tab);
        for (int k = 0; k < visible && first + k < n; k++) {
            int i = first + k, x = 16 + (w + 10)*k, y = top + 28;
            int gi = vault_items[r][i];
            int focus = r == tab && i == pos;
            fill_rect(g_fb, x, y, w, 80, P->surface);
            char shot[160];
            gm_gameplay_path(gi, 0, shot, sizeof(shot));
            if (!shot[0] || draw_path_art(g_fb, P, shot, RES_VAR_CARD, x, y, w, 80, 0) >= RES_ST_MISSING)
                draw_game_cover(g_fb, P, gi, RES_VAR_CARD, x, y, w, 80, 0);
            if (focus) draw_focus_frame(g_fb, P, x, y, w, 80, 3, 0);
            draw_role_text(g_fb, x, y + 85, w, gm_title(gi), focus ? P->text : P->text2, TYPE_META);
            hit_add(x, y, w, 108, HIT_V6_RADAR_ITEM, i, r);
        }
    }
    int x = 12;
    fill_rect(g_fb, 0, 448, C_W, 32, P->surface);
    if (count && g_st.sel >= 0 && g_st.sel < count) {
        int gi = vault_items[tab][g_st.sel];
        int left = x;
        x = draw_action_hint(g_fb, P, x, 455, glyph_confirm(), T(STR_PLAY));
        hit_add(left, 448, x - left, 32, HIT_V6_RADAR_PLAY, gi, 0);
        left = x;
        x = draw_action_hint(g_fb, P, x, 455, "Y", T(STR_GAME_DETAILS));
        hit_add(left, 448, x - left, 32, HIT_V6_RADAR_DOSSIER, gi, 0);
    }
    x = draw_action_hint(g_fb, P, x, 455, "X", T(STR_SEARCH));
    int left = x;
    x = draw_action_hint(g_fb, P, x, 455, "R2", pt ? "Museu" : "Museum");
    hit_add(left, 448, x - left, 32, HIT_VAULT_MUSEUM, 0, 0);
    x = draw_action_hint(g_fb, P, x, 455, "L2", pt ? "Filtro" : "Filter");
    x = draw_action_hint(g_fb, P, x, 455, "SEL", pt ? "Sortear" : "Shuffle");
    draw_action_hint(g_fb, P, x, 455, glyph_back(), T(STR_BACK));
}

static void handle_radar_input(void) {
    int row = g_st.sub_tab, pos = g_st.sel, n = vault_count[row];
    if (input_was_pressed(FROG_BTN_R2)) { vault_open_museum(); return; }
    if (btn_back_pressed()) { nav_pop(); curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
    if (input_was_pressed(FROG_BTN_START)) { act_open_fm_session(0); return; }
    if (input_was_pressed(FROG_BTN_L2)) {
        g_vault_qual_filter = (g_vault_qual_filter + 1) % V7_QUAL_FILTS;
        vault_refresh();
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }
    int next = row;
    if (input_repeat(FROG_BTN_UP)) next = vault_next_row(row, -1, 0);
    else if (input_repeat(FROG_BTN_DOWN)) next = vault_next_row(row, 1, 0);
    else if (input_was_pressed(FROG_BTN_L1)) next = vault_next_row(row, -1, 1);
    else if (input_was_pressed(FROG_BTN_R1)) next = vault_next_row(row, 1, 1);
    if (next != row) { vault_focus(next, vault_cursor[next]); return; }
    if (!n) return;
    if (input_is_pressed(FROG_BTN_LEFT) || input_is_pressed(FROG_BTN_RIGHT)) vault_hold++;
    else vault_hold = 0;
    int jump = n < 24 ? 1 : vault_hold > 85 ? 9 : vault_hold > 35 ? 4 : 1;
    if (input_repeat(FROG_BTN_LEFT) && n > 1) vault_focus(row, (pos + n - jump) % n);
    else if (input_repeat(FROG_BTN_RIGHT) && n > 1) vault_focus(row, (pos + jump) % n);
    else if (input_was_pressed(FROG_BTN_SELECT) && n > 1) {
        vault_focus(row, vault_shuffle(row, pos, n));
    } else {
        int gi = vault_items[row][pos];
        if (input_was_pressed(FROG_BTN_Y)) act_open_details_tab(gi, 0);
        else if (btn_confirm_pressed()) attempt_launch_game(gi);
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
        draw_index_tab(g_fb, P, tx, 34, bw, 29, lbl, act, foc);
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
            draw_face_command(g_fb, P, lx, by + 4, glyph_confirm()[0], T(STR_PLAY), 1, 134);
            hit_add(lx, by, 134, 32, HIT_V6_BR_PLAY, gi, 0);
            draw_face_command(g_fb, P, lx + 144, by + 4, 'Y', T(STR_GAME_DETAILS), 1, 152);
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
    modal_scrim(g_fb, P, P->is_hc ? 245 : 210);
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
