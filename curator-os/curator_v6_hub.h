/*
 * curator_v6_hub.h — Curator OS v6 Connected Knowledge Experience
 *
 * Implements the three new 640x480 controller-first offline experiences backed by
 * compact pre-baked CSP1 binary packs (~75 KiB combined, ZERO file I/O in render_*()):
 *   1. SCR_VOICES        ("Voz do Sofá & Bastidores", v6_voices.bin, pack_kind=5)
 *      4 curated tabs: Golden Nuggets, Humor & Hot Takes, Memórias do Brasil, Bastidores
 *   2. SCR_ENTITIES      ("Sala dos Criadores & Empresas", v6_entities.bin, pack_kind=4)
 *      2 tabs: Criadores (48) & Empresas (48) with official pre-baked .r565 logos/portraits
 *   3. SCR_ENTITY_DETAIL ("Dossiê da Empresa / Criador")
 *      Official logo/portrait, bio, founding/birth year, and playable chronological SD catalog
 */
#ifndef CURATOR_V6_HUB_H
#define CURATOR_V6_HUB_H

typedef struct {
    uint8_t  kind;         /* 0 = studio, 1 = creator */
    uint16_t year;         /* founded or birth year (0 = unknown) */
    uint16_t game_count;   /* number of linked games in flat_gidx[] */
    uint16_t total_games;  /* total games in full catalog */
    uint32_t game_start;   /* start offset into flat_gidx[] */
    uint32_t name_off;
    uint32_t role_pt_off;
    uint32_t role_en_off;
    uint32_t bio_pt_off;
    uint32_t bio_en_off;
    uint32_t art_off;
} V6Entity;

typedef struct {
    uint16_t game_idx;
    uint8_t  tab;          /* 0=Nuggets, 1=Humor, 2=Brasil, 3=Bastidores */
    uint16_t likes;
    uint32_t lang_off;
    uint32_t hl_pt_off;
    uint32_t hl_en_off;
    uint32_t q_pt_off;
    uint32_t q_en_off;
    uint32_t src_off;
} V6Voice;

typedef struct {
    int        loaded;
    uint32_t   entity_count;
    uint32_t   flat_count;
    uint32_t   n_games;
    V6Entity  *entities;
    uint16_t  *flat_gidx;
    uint16_t  *game_to_studio;
    uint16_t  *game_to_creator;
    char      *str_pool;
    uint32_t   str_len;
    size_t     mem_bytes;
} V6EntitiesPack;

typedef struct {
    int       loaded;
    uint32_t  count;
    V6Voice  *items;
    char     *str_pool;
    uint32_t  str_len;
    uint16_t  tab_start[4];
    uint16_t  tab_count[4];
    size_t    mem_bytes;
} V6VoicesPack;

static V6EntitiesPack g_v6_ent;
static V6VoicesPack   g_v6_voices;

static inline const char *v6_ent_str(uint32_t off) {
    if (!g_v6_ent.loaded || !g_v6_ent.str_pool || off >= g_v6_ent.str_len) return "";
    return g_v6_ent.str_pool + off;
}

static inline const char *v6_voice_str(uint32_t off) {
    if (!g_v6_voices.loaded || !g_v6_voices.str_pool || off >= g_v6_voices.str_len) return "";
    return g_v6_voices.str_pool + off;
}

static size_t v6_mem_usage_bytes(void) {
    return g_v6_ent.mem_bytes + g_v6_voices.mem_bytes;
}

static void v6_free_packs(void) {
    free(g_v6_ent.entities);
    free(g_v6_ent.flat_gidx);
    free(g_v6_ent.game_to_studio);
    free(g_v6_ent.game_to_creator);
    free(g_v6_ent.str_pool);
    memset(&g_v6_ent, 0, sizeof(g_v6_ent));

    free(g_v6_voices.items);
    free(g_v6_voices.str_pool);
    memset(&g_v6_voices, 0, sizeof(g_v6_voices));
}

static uint8_t *v6_read_csp1_file(const char *path, uint16_t expect_kind,
                                  uint32_t *out_flags, uint32_t *out_entries,
                                  uint32_t *out_sub, uint32_t *out_str_len,
                                  size_t *out_body_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseeko(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    off_t fsz = ftello(f);
    if (fsz < 28 || fsz > 2 * 1024 * 1024) { fclose(f); return NULL; }
    if (fseeko(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }

    uint8_t *raw = (uint8_t *)malloc((size_t)fsz);
    if (!raw) { fclose(f); return NULL; }
    if (fread(raw, 1, (size_t)fsz, f) != (size_t)fsz) {
        free(raw); fclose(f); return NULL;
    }
    fclose(f);

    if (memcmp(raw, "CSP1", 4) != 0) { free(raw); return NULL; }
    uint16_t ver  = c3_rd16(raw + 4);
    uint16_t kind = c3_rd16(raw + 6);
    if (ver != 1 || kind != expect_kind) { free(raw); return NULL; }

    uint32_t flags   = c3_rd32(raw + 8);
    uint32_t entries = c3_rd32(raw + 12);
    uint32_t sub_cnt = c3_rd32(raw + 16);
    uint32_t str_len = c3_rd32(raw + 20);
    uint32_t crc     = c3_rd32(raw + 24);

    if (28u + str_len > (size_t)fsz) { free(raw); return NULL; }
    if (c3_crc32(raw + 28, (size_t)fsz - 28u) != crc) { free(raw); return NULL; }

    *out_flags    = flags;
    *out_entries  = entries;
    *out_sub      = sub_cnt;
    *out_str_len  = str_len;
    *out_body_len = (size_t)fsz - 28u - str_len;
    return raw;
}

static void v6_load_packs(void) {
    v6_free_packs();
    char path[512];

    /* 1. Load v6_entities.bin (CSP1 kind=4) */
    snprintf(path, sizeof(path), "%s/frogui/curator/v6_entities.bin", SD_ROOT);
    uint32_t flags = 0, entries = 0, sub_cnt = 0, str_len = 0;
    size_t body_len = 0;
    uint8_t *raw = v6_read_csp1_file(path, 4, &flags, &entries, &sub_cnt, &str_len, &body_len);
    if (raw) {
        uint32_t n_games = flags;
        size_t need_body = (size_t)entries * 40u + (size_t)sub_cnt * 2u + (size_t)n_games * 4u;
        if (entries <= 512 && sub_cnt <= 32768 && n_games <= 65535 && body_len >= need_body && str_len > 0) {
            V6Entity *ents = (V6Entity *)calloc(entries ? entries : 1, sizeof(V6Entity));
            uint16_t *flat = (uint16_t *)calloc(sub_cnt ? sub_cnt : 1, sizeof(uint16_t));
            uint16_t *g2s  = (uint16_t *)malloc((n_games ? n_games : 1) * sizeof(uint16_t));
            uint16_t *g2c  = (uint16_t *)malloc((n_games ? n_games : 1) * sizeof(uint16_t));
            char     *pool = (char *)malloc(str_len + 1u);
            if (ents && flat && g2s && g2c && pool) {
                const uint8_t *p = raw + 28;
                for (uint32_t i = 0; i < entries; i++) {
                    ents[i].kind        = p[0];
                    ents[i].year        = c3_rd16(p + 2);
                    ents[i].game_count  = c3_rd16(p + 4);
                    ents[i].total_games = c3_rd16(p + 6);
                    ents[i].game_start  = c3_rd32(p + 8);
                    ents[i].name_off    = c3_rd32(p + 12);
                    ents[i].role_pt_off = c3_rd32(p + 16);
                    ents[i].role_en_off = c3_rd32(p + 20);
                    ents[i].bio_pt_off  = c3_rd32(p + 24);
                    ents[i].bio_en_off  = c3_rd32(p + 28);
                    ents[i].art_off     = c3_rd32(p + 32);
                    if (ents[i].game_start + ents[i].game_count > sub_cnt) {
                        ents[i].game_start = 0;
                        ents[i].game_count = 0;
                    }
                    p += 40;
                }
                for (uint32_t i = 0; i < sub_cnt; i++) { flat[i] = c3_rd16(p); p += 2; }
                for (uint32_t i = 0; i < n_games; i++) { g2s[i]  = c3_rd16(p); p += 2; }
                for (uint32_t i = 0; i < n_games; i++) { g2c[i]  = c3_rd16(p); p += 2; }
                memcpy(pool, raw + 28 + body_len, str_len);
                pool[str_len] = '\0';

                g_v6_ent.loaded          = 1;
                g_v6_ent.entity_count    = entries;
                g_v6_ent.flat_count      = sub_cnt;
                g_v6_ent.n_games         = n_games;
                g_v6_ent.entities        = ents;
                g_v6_ent.flat_gidx       = flat;
                g_v6_ent.game_to_studio  = g2s;
                g_v6_ent.game_to_creator = g2c;
                g_v6_ent.str_pool        = pool;
                g_v6_ent.str_len         = str_len;
                g_v6_ent.mem_bytes       = (size_t)entries * sizeof(V6Entity)
                                         + (size_t)sub_cnt * sizeof(uint16_t)
                                         + (size_t)n_games * 4u + str_len + 1u;
            } else {
                free(ents); free(flat); free(g2s); free(g2c); free(pool);
            }
        }
        free(raw);
    }

    /* 2. Load v6_voices.bin (CSP1 kind=5) */
    snprintf(path, sizeof(path), "%s/frogui/curator/v6_voices.bin", SD_ROOT);
    raw = v6_read_csp1_file(path, 5, &flags, &entries, &sub_cnt, &str_len, &body_len);
    if (raw) {
        size_t need_body = (size_t)entries * 32u;
        if (entries <= 2048 && body_len >= need_body && str_len > 0) {
            V6Voice *items = (V6Voice *)calloc(entries ? entries : 1, sizeof(V6Voice));
            char    *pool  = (char *)malloc(str_len + 1u);
            if (items && pool) {
                const uint8_t *p = raw + 28;
                for (int t = 0; t < 4; t++) { g_v6_voices.tab_start[t] = 0; g_v6_voices.tab_count[t] = 0; }
                for (uint32_t i = 0; i < entries; i++) {
                    items[i].game_idx  = c3_rd16(p + 0);
                    items[i].tab       = p[2];
                    items[i].likes     = c3_rd16(p + 4);
                    items[i].lang_off  = c3_rd32(p + 8);
                    items[i].hl_pt_off = c3_rd32(p + 12);
                    items[i].hl_en_off = c3_rd32(p + 16);
                    items[i].q_pt_off  = c3_rd32(p + 20);
                    items[i].q_en_off  = c3_rd32(p + 24);
                    items[i].src_off   = c3_rd32(p + 28);
                    p += 32;
                    if (items[i].tab < 4) {
                        if (g_v6_voices.tab_count[items[i].tab] == 0)
                            g_v6_voices.tab_start[items[i].tab] = (uint16_t)i;
                        g_v6_voices.tab_count[items[i].tab]++;
                    }
                }
                memcpy(pool, raw + 28 + body_len, str_len);
                pool[str_len] = '\0';

                g_v6_voices.loaded    = 1;
                g_v6_voices.count     = entries;
                g_v6_voices.items     = items;
                g_v6_voices.str_pool  = pool;
                g_v6_voices.str_len   = str_len;
                g_v6_voices.mem_bytes = (size_t)entries * sizeof(V6Voice) + str_len + 1u;
            } else {
                free(items); free(pool);
            }
        }
        free(raw);
    }
}

static int v6_studio_for_game(int gi) {
    if (!g_v6_ent.loaded || gi < 0 || (uint32_t)gi >= g_v6_ent.n_games) return -1;
    uint16_t ei = g_v6_ent.game_to_studio[gi];
    return (ei < g_v6_ent.entity_count) ? (int)ei : -1;
}

static int v6_creator_for_game(int gi) {
    if (!g_v6_ent.loaded || gi < 0 || (uint32_t)gi >= g_v6_ent.n_games) return -1;
    uint16_t ei = g_v6_ent.game_to_creator[gi];
    return (ei < g_v6_ent.entity_count) ? (int)ei : -1;
}

static const V6Entity *v6_entity_get(int ei) {
    if (!g_v6_ent.loaded || ei < 0 || (uint32_t)ei >= g_v6_ent.entity_count) return NULL;
    return &g_v6_ent.entities[ei];
}

static int v6_entity_count_kind(int kind) {
    if (!g_v6_ent.loaded) return 0;
    int c = 0;
    for (uint32_t i = 0; i < g_v6_ent.entity_count; i++)
        if (g_v6_ent.entities[i].kind == (uint8_t)kind) c++;
    return c;
}

static int v6_entity_nth_of_kind(int kind, int nth) {
    if (!g_v6_ent.loaded || nth < 0) return -1;
    int seen = 0;
    for (uint32_t i = 0; i < g_v6_ent.entity_count; i++) {
        if (g_v6_ent.entities[i].kind == (uint8_t)kind) {
            if (seen == nth) return (int)i;
            seen++;
        }
    }
    return -1;
}

static int v6_voices_tab_count(int tab) {
    if (!g_v6_voices.loaded || tab < 0 || tab >= 4) return 0;
    return (int)g_v6_voices.tab_count[tab];
}

static const V6Voice *v6_voices_tab_get(int tab, int nth) {
    if (!g_v6_voices.loaded || tab < 0 || tab >= 4) return NULL;
    if (nth < 0 || nth >= (int)g_v6_voices.tab_count[tab]) return NULL;
    uint32_t idx = (uint32_t)g_v6_voices.tab_start[tab] + (uint32_t)nth;
    if (idx >= g_v6_voices.count) return NULL;
    return &g_v6_voices.items[idx];
}

/* ---- Visual Helper: Entity Portrait/Logo with Crisp Initials Monogram Fallback ---- */
static void v6_draw_entity_avatar(const CuratorPalette *P, const V6Entity *ent,
                                  int x, int y, int w, int h, int focused) {
    if (!ent) return;
    const char *art = v6_ent_str(ent->art_off);
    int drew_art = 0;
    if (art[0]) {
        const ResImgSlot *slot = NULL;
        int st = res_art_query(art, RES_VAR_CARD, 1, &slot);
        if (st == RES_ST_READY && slot) {
            /* Light backdrop behind transparent-derived studio logos so dark emblems stay crisp! */
            uint16_t pad_bg = (ent->kind == 0 && !P->is_hc) ? RGB565(242, 245, 249) : P->canvas;
            fill_rounded(g_fb, x, y, w, h, 8, pad_bg, 255);
            res_blit_contained(g_fb, P, slot, x + 3, y + 3, w - 6, h - 6, 0);
            stroke_rounded(g_fb, x, y, w, h, 8, 1, focused ? P->accent : P->separator);
            drew_art = 1;
        }
    }
    if (!drew_art) {
        uint16_t acc = (ent->kind == 0) ? P->accent : P->warning;
        uint16_t bg  = P->is_hc ? P->canvas : blend565(P->raised, acc, P->is_dark ? 38 : 24);
        fill_rounded(g_fb, x, y, w, h, 8, bg, 255);
        stroke_rounded(g_fb, x, y, w, h, 8, 1, focused ? P->accent : P->border);
        /* Extract 1-2 clean uppercase initials */
        const char *nm = v6_ent_str(ent->name_off);
        char ini[4] = { '?', '\0', '\0', '\0' };
        int ic = 0, next_w = 1;
        for (const char *q = nm; *q && ic < 2; q++) {
            unsigned char ch = (unsigned char)*q;
            if (ch == ' ' || ch == '-' || ch == '/') { next_w = 1; continue; }
            if (next_w && isalnum(ch)) {
                ini[ic++] = (char)toupper(ch);
                next_w = 0;
            }
        }
        if (ic == 0 && nm[0]) { ini[0] = (char)toupper((unsigned char)nm[0]); ini[1] = '\0'; }
        else ini[ic] = '\0';
        int iw = typo_measure(TYPE_SECTION, ini);
        draw_role_text(g_fb, x + (w - iw) / 2, y + (h - 20) / 2, w - 4, ini, acc, TYPE_SECTION);
    }
}

/* ---- Navigation Helpers ---- */
static void act_open_voices(int tab) {
    if (tab < 0 || tab > 3) tab = 0;
    ui_trigger_transition(1);
    curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
    nav_push(SCR_VOICES, tab);
    g_st.sub_tab = tab;
    g_st.sel = 0;
    g_st.scroll = 0;
    g_st.focus_zone = 1;
}

static void act_open_entities(int kind_tab) {
    /* kind_tab: 0 = Criadores (kind=1), 1 = Empresas (kind=0) */
    if (kind_tab < 0 || kind_tab > 1) kind_tab = 0;
    ui_trigger_transition(1);
    curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
    nav_push(SCR_ENTITIES, kind_tab);
    g_st.sub_tab = kind_tab;
    g_st.sel = 0;
    g_st.scroll = 0;
    g_st.focus_zone = 1;
}

static void act_open_entity_detail(int ei) {
    if (!v6_entity_get(ei)) return;
    ui_trigger_transition(1);
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    nav_push(SCR_ENTITY_DETAIL, ei);
    g_st.sel = 0;
    g_st.scroll = 0;
    g_st.focus_zone = 1;
}

/* ---- SCREEN A: SCR_VOICES ("Voz do Sofá & Bastidores") ---- */
static void render_voices(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    int tab = g_st.sub_tab;
    if (tab < 0 || tab > 3) tab = 0;

    /* 1. Compact Contextual Header (y = 0..31) */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    draw_role_text(g_fb, 16, 7, 360,
                   pt ? "< Voz do Sofá & Bastidores" : "< Voices & Behind the Scenes",
                   P->text, TYPE_ACTION);
    hit_add(0, 0, 260, 32, HIT_DET_BACK, 0, 0);

    struct tm tmv;
    char clk[16];
    if (curator_clock_is_valid(&tmv)) snprintf(clk, sizeof(clk), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    else snprintf(clk, sizeof(clk), "--:--");
    int clkw = typo_measure(TYPE_META, clk);
    draw_role_text(g_fb, C_W - 16 - clkw, 7, clkw + 4, clk, P->text2, TYPE_META);

    /* 2. 4 Curated Theme Tabs (y = 32..66) */
    fill_rect(g_fb, 0, 32, C_W, 34, P->canvas);
    fill_rect(g_fb, 0, 65, C_W, 1, P->separator);
    const char *tabs_pt[4] = { "Pérolas", "Humor", "Brasil", "Bastidores" };
    const char *tabs_en[4] = { "Gems", "Humor", "Brazil", "Dev Stories" };
    int tx = 14;
    for (int i = 0; i < 4; i++) {
        char lbl[40];
        snprintf(lbl, sizeof(lbl), "%s (%d)", (pt ? tabs_pt : tabs_en)[i], v6_voices_tab_count(i));
        int bw = typo_measure(TYPE_ACTION, lbl) + 14;
        int act = (tab == i);
        int foc = (g_st.focus_zone == 2 && tab == i);
        if (act) {
            fill_rounded(g_fb, tx, 36, bw, 25, 7, P->raised, 255);
            fill_rounded(g_fb, tx + 6, 62, bw - 12, 3, 1, P->accent, 255);
        }
        if (foc) draw_focus_frame(g_fb, P, tx, 36, bw, 25, 7, 0);
        draw_role_text(g_fb, tx + 7, 40, bw - 10, lbl, act ? P->text : P->text2, TYPE_ACTION);
        hit_add(tx, 33, bw, 32, HIT_V6_VOICE_TAB, i, 0);
        tx += bw + 6;
    }

    int cnt = v6_voices_tab_count(tab);
    if (cnt <= 0) {
        draw_role_wrapped(g_fb, 24, 96, C_W - 48, 3,
                          pt ? "Pacote de vozes da comunidade ainda não disponível no SD."
                             : "Community voices pack not yet available on SD.",
                          P->text2, TYPE_BODY, 80, 300);
        render_footer(P, NULL, NULL, NULL, T(STR_BACK));
        return;
    }

    if (g_st.sel < 0) g_st.sel = 0;
    if (g_st.sel >= cnt) g_st.sel = cnt - 1;

    /* 3. Left Rail: Scrollable List of Stories (x=14..242, y=72..442) */
    int ly = 72, lh = 370;
    int row_h = 56, gap = 5;
    int vis = lh / (row_h + gap);
    if (vis < 1) vis = 1;
    if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
    if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
    if (g_st.scroll < 0) g_st.scroll = 0;

    for (int i = 0; i < vis && g_st.scroll + i < cnt; i++) {
        int idx = g_st.scroll + i;
        const V6Voice *v = v6_voices_tab_get(tab, idx);
        if (!v) continue;
        int gi = (int)v->game_idx;
        int ry = ly + i * (row_h + gap);
        int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
        int sel_row = (g_st.sel == idx);

        fill_rounded(g_fb, 14, ry, 224, row_h, 8, sel_row ? P->raised : P->surface, 255);
        if (foc) draw_focus_frame(g_fb, P, 14, ry, 224, row_h, 8, 0);
        else if (sel_row) fill_rounded(g_fb, 14, ry + 8, 4, row_h - 16, 2, P->accent, 255);

        if (gi >= 0 && gi < gm_count()) {
            draw_game_cover(g_fb, P, gi, RES_VAR_THUMB, 22, ry + 6, 36, 44, 0);
            draw_role_text(g_fb, 64, ry + 7, 166, gm_title(gi), sel_row ? P->text : P->text2, TYPE_META);
            char meta[64];
            if (v->likes > 0)
                snprintf(meta, sizeof(meta), "%s · %s · %u %s", gm_plat_name(gi), v6_voice_str(v->lang_off),
                         (unsigned)v->likes,
                         pt ? (v->likes == 1 ? "curtida" : "curtidas") : (v->likes == 1 ? "like" : "likes"));
            else
                snprintf(meta, sizeof(meta), "%s · %s", gm_plat_name(gi), tab == 3 ? (pt ? "Bastidores" : "Story") : v6_voice_str(v->lang_off));
            draw_role_text(g_fb, 64, ry + 29, 166, meta, sel_row ? P->accent : P->text2, TYPE_BADGE);
        }
        hit_add(14, ry, 224, row_h, HIT_V6_VOICE_ITEM, idx, 0);
    }
    draw_scrollbar(g_fb, P, 242, ly, lh, g_st.scroll, cnt, vis);

    /* 4. Right Showcase Stage (x=254..626, y=72..442) */
    const V6Voice *cur = v6_voices_tab_get(tab, g_st.sel);
    if (cur && (int)cur->game_idx < gm_count()) {
        int gi = (int)cur->game_idx;
        /* v7 Living Voices Stage: real gameplay backdrop behind top header + brass-framed cover! */
        int sx = 254, sy = 72, sw = C_W - sx - 14, sh = 370;
        draw_card(g_fb, P, sx, sy, sw, sh, 12, 0);
        draw_game_stage_backdrop(g_fb, P, gi, sx + 2, sy + 2, sw - 4, 128, 1);

        /* Top Game Identity Strip */
        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, sx + 14, sy + 14, 84, 108, 0);
        draw_brass_brackets(g_fb, sx + 11, sy + 11, 90, 114, tab == 2 ? P->positive : P->focus);
        int tx0 = sx + 110, tw0 = sw - 124;

        char top_meta[96];
        int yr = gm_year(gi);
        if (yr > 0) snprintf(top_meta, sizeof(top_meta), "%s  ·  %d", gm_plat_name(gi), yr);
        else        snprintf(top_meta, sizeof(top_meta), "%s", gm_plat_name(gi));
        draw_role_text(g_fb, tx0, sy + 14, tw0, top_meta, P->accent, TYPE_BADGE);

        int ty_cur = sy + 32;
        ty_cur += draw_role_wrapped(g_fb, tx0, ty_cur, tw0, 2, gm_title(gi), P->text, TYPE_SECTION, sy + 28, sy + 92);

        /* Provenance Pill (Language + Likes or Verified Dev Story) */
        char prov[80];
        const char *lg = v6_voice_str(cur->lang_off);
        if (tab == 3 && cur->likes == 0)
            snprintf(prov, sizeof(prov), "%s", pt ? "Bastidores verificados" : "Verified dev story");
        else if (tab == 3 && cur->likes > 0)
            snprintf(prov, sizeof(prov), "%s (%s)  ·  %u %s", pt ? "Dica X" : "X Tip", lg[0] ? lg : "EN", (unsigned)cur->likes,
                     pt ? (cur->likes == 1 ? "curtida" : "curtidas") : (cur->likes == 1 ? "like" : "likes"));
        else if (cur->likes > 0)
            snprintf(prov, sizeof(prov), "X (%s)  ·  %u %s", lg[0] ? lg : "EN", (unsigned)cur->likes,
                     pt ? (cur->likes == 1 ? "curtida" : "curtidas") : (cur->likes == 1 ? "like" : "likes"));
        else
            snprintf(prov, sizeof(prov), "%s (%s)", pt ? "Comunidade X" : "X Community", lg[0] ? lg : "EN");
        int pw = typo_measure(TYPE_BADGE, prov) + 16;
        if (pw > tw0) pw = tw0;
        int py_p = (ty_cur + 4 > sy + 96) ? sy + 96 : ty_cur + 4;
        fill_rounded(g_fb, tx0, py_p, pw, 22, 6, P->raised, 255);
        stroke_rounded(g_fb, tx0, py_p, pw, 22, 6, 1, P->border);
        draw_role_text(g_fb, tx0 + 8, py_p + 3, pw - 12, prov, tab == 2 ? P->positive : P->warning, TYPE_BADGE);

        /* Editorial Quote / Anecdote Card */
        int qx = sx + 14, qy = sy + 134, qw = sw - 28, qh = 174;
        fill_rounded(g_fb, qx, qy, qw, qh, 9, P->canvas, 255);
        fill_rounded(g_fb, qx, qy + 8, 4, qh - 16, 2, tab == 2 ? P->positive : P->accent, 255);

        const char *hl = pt ? v6_voice_str(cur->hl_pt_off) : v6_voice_str(cur->hl_en_off);
        const char *qt = pt ? v6_voice_str(cur->q_pt_off)  : v6_voice_str(cur->q_en_off);
        int q_text_y = qy + 10;
        if (tab == 3 && hl[0] && strcasecmp(hl, gm_title(gi)) != 0) {
            draw_role_text(g_fb, qx + 14, q_text_y, qw - 24, hl, P->accent, TYPE_ACTION);
            q_text_y += 24;
        }
        draw_role_wrapped_clean(g_fb, qx + 14, q_text_y, qw - 24, 8, qt, P->text, TYPE_BODY, qy + 6, qy + qh - 6);

        /* Bottom Action Buttons: [A] Jogar agora  +  [Y] Abrir dossiê */
        int btn_y = sy + sh - 46;
        int b1w = 166;
        int b2w = sw - 28 - b1w - 10;
        draw_primary_btn(g_fb, P, sx + 14, btn_y, b1w, 34, pt ? "Jogar agora" : "Play now", 0, 0);
        icon_play(g_fb, sx + 26, btn_y + 11, P->on_accent);
        hit_add(sx + 14, btn_y, b1w, 34, HIT_V6_VOICE_PLAY, gi, 0);

        draw_secondary_btn(g_fb, P, sx + 14 + b1w + 10, btn_y, b2w, 34, pt ? "Abrir dossiê" : "Open dossier", 0, 0);
        hit_add(sx + 14 + b1w + 10, btn_y, b2w, 34, HIT_V6_VOICE_DOSSIER, gi, 0);
    }

    /* 5. Footer */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", pt ? "Dossiê" : "Dossier");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", pt ? "Tema" : "Theme");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", pt ? "Aleatório" : "Shuffle");
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

/* ---- SCREEN B: SCR_ENTITIES ("Sala dos Criadores & Empresas") ---- */
static void render_entities(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    int tab = g_st.sub_tab & 1; /* 0 = Criadores (kind=1), 1 = Empresas (kind=0) */
    int want_kind = (tab == 0) ? 1 : 0;

    /* 1. Header */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    draw_role_text(g_fb, 16, 7, 380,
                   pt ? "< Sala dos Criadores & Empresas" : "< Creators & Studios Hall",
                   P->text, TYPE_ACTION);
    hit_add(0, 0, 280, 32, HIT_DET_BACK, 0, 0);

    struct tm tmv;
    char clk[16];
    if (curator_clock_is_valid(&tmv)) snprintf(clk, sizeof(clk), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    else snprintf(clk, sizeof(clk), "--:--");
    int clkw = typo_measure(TYPE_META, clk);
    draw_role_text(g_fb, C_W - 16 - clkw, 7, clkw + 4, clk, P->text2, TYPE_META);

    /* 2. Tabs: Criadores | Empresas */
    fill_rect(g_fb, 0, 32, C_W, 34, P->canvas);
    fill_rect(g_fb, 0, 65, C_W, 1, P->separator);
    int n_cr = v6_entity_count_kind(1);
    int n_st = v6_entity_count_kind(0);
    char tlbl[2][48];
    snprintf(tlbl[0], sizeof(tlbl[0]), "%s (%d)", pt ? "Criadores" : "Creators", n_cr);
    snprintf(tlbl[1], sizeof(tlbl[1]), "%s (%d)", pt ? "Empresas & Estúdios" : "Studios & Publishers", n_st);

    int tx = 16;
    for (int i = 0; i < 2; i++) {
        int bw = typo_measure(TYPE_ACTION, tlbl[i]) + 20;
        int act = (tab == i);
        int foc = (g_st.focus_zone == 2 && tab == i);
        if (act) {
            fill_rounded(g_fb, tx, 36, bw, 25, 7, P->raised, 255);
            fill_rounded(g_fb, tx + 6, 62, bw - 12, 3, 1, P->accent, 255);
        }
        if (foc) draw_focus_frame(g_fb, P, tx, 36, bw, 25, 7, 0);
        draw_role_text(g_fb, tx + 10, 40, bw - 12, tlbl[i], act ? P->text : P->text2, TYPE_ACTION);
        hit_add(tx, 33, bw, 32, HIT_V6_ENT_TAB, i, 0);
        tx += bw + 10;
    }

    int cnt = (tab == 0) ? n_cr : n_st;
    if (cnt <= 0) {
        draw_role_wrapped(g_fb, 24, 96, C_W - 48, 3,
                          pt ? "Pacote de criadores e estúdios ainda não encontrado no SD."
                             : "Creators and studios pack not yet available on SD.",
                          P->text2, TYPE_BODY, 80, 300);
        render_footer(P, NULL, NULL, NULL, T(STR_BACK));
        return;
    }

    if (g_st.sel < 0) g_st.sel = 0;
    if (g_st.sel >= cnt) g_st.sel = cnt - 1;

    /* 3. 2-Column Editorial Grid (4 visible rows = 8 cards per viewport) */
    int cols = 2, rows_vis = 4;
    int card_w = 294, card_h = 84, gap_x = 12, gap_y = 8;
    int gy0 = 74;
    int cur_row = g_st.sel / cols;
    int tot_rows = (cnt + cols - 1) / cols;
    if (cur_row < g_st.scroll) g_st.scroll = cur_row;
    if (cur_row >= g_st.scroll + rows_vis) g_st.scroll = cur_row - rows_vis + 1;
    if (g_st.scroll < 0) g_st.scroll = 0;

    for (int r = 0; r < rows_vis && (g_st.scroll + r) < tot_rows; r++) {
        for (int c = 0; c < cols; c++) {
            int idx = (g_st.scroll + r) * cols + c;
            if (idx >= cnt) break;
            int ei = v6_entity_nth_of_kind(want_kind, idx);
            const V6Entity *ent = v6_entity_get(ei);
            if (!ent) continue;

            int cx = 16 + c * (card_w + gap_x);
            int cy = gy0 + r * (card_h + gap_y);
            int foc = (g_st.focus_zone == 1 && g_st.sel == idx);

            fill_rounded(g_fb, cx, cy, card_w, card_h, 10, foc ? P->raised : P->surface, 255);
            if (foc) {
                draw_focus_frame(g_fb, P, cx, cy, card_w, card_h, 10, 0);
                draw_brass_brackets(g_fb, cx - 2, cy - 2, card_w + 4, card_h + 4, P->focus);
            } else if (P->is_hc) stroke_rounded(g_fb, cx, cy, card_w, card_h, 10, 1, P->separator);

            v6_draw_entity_avatar(P, ent, cx + 10, cy + 10, 64, 64, foc);

            int tx0 = cx + 84, tw0 = card_w - 94;
            const char *role = pt ? v6_ent_str(ent->role_pt_off) : v6_ent_str(ent->role_en_off);
            char eyeline[80];
            if (ent->year > 0) snprintf(eyeline, sizeof(eyeline), "%s · %u", role, (unsigned)ent->year);
            else               snprintf(eyeline, sizeof(eyeline), "%s", role);
            draw_role_text(g_fb, tx0, cy + 10, tw0, eyeline, foc ? P->accent : P->text2, TYPE_BADGE);
            draw_role_text(g_fb, tx0, cy + 28, tw0, v6_ent_str(ent->name_off), P->text, TYPE_ACTION);

            char gcnt[64];
            if (pt) snprintf(gcnt, sizeof(gcnt), "%u %s no SD", (unsigned)ent->total_games, ent->total_games == 1 ? "jogo" : "jogos");
            else    snprintf(gcnt, sizeof(gcnt), "%u %s on SD", (unsigned)ent->total_games, ent->total_games == 1 ? "game" : "games");
            draw_role_text(g_fb, tx0, cy + 54, tw0, gcnt, foc ? P->positive : P->text2, TYPE_META);

            hit_add(cx, cy, card_w, card_h, HIT_V6_ENT_ITEM, ei, idx);
        }
    }
    draw_scrollbar(g_fb, P, C_W - 12, gy0, rows_vis * (card_h + gap_y), g_st.scroll, tot_rows, rows_vis);

    /* 4. Footer */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), pt ? "Explorar" : "Explore");
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", pt ? "Criadores / Empresas" : "Creators / Studios");
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

/* ---- SCREEN C: SCR_ENTITY_DETAIL ("Dossiê da Empresa / Criador") ---- */
static void render_entity_detail(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    int ei = g_st.param;
    const V6Entity *ent = v6_entity_get(ei);
    if (!ent) {
        draw_role_text(g_fb, 24, 96, C_W - 48, pt ? "Entidade não encontrada." : "Entity not found.", P->text2, TYPE_BODY);
        render_footer(P, NULL, NULL, NULL, T(STR_BACK));
        return;
    }

    /* 1. Header */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    char hdr[112];
    snprintf(hdr, sizeof(hdr), "< %s",
             ent->kind == 0 ? (pt ? "Empresas & Estúdios" : "Studios & Publishers")
                            : (pt ? "Sala dos Criadores" : "Creators Hall"));
    draw_role_text(g_fb, 16, 7, 360, hdr, P->text2, TYPE_META);
    hit_add(0, 0, 260, 32, HIT_DET_BACK, 0, 0);

    struct tm tmv;
    char clk[16];
    if (curator_clock_is_valid(&tmv)) snprintf(clk, sizeof(clk), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    else snprintf(clk, sizeof(clk), "--:--");
    int clkw = typo_measure(TYPE_META, clk);
    draw_role_text(g_fb, C_W - 16 - clkw, 7, clkw + 4, clk, P->text2, TYPE_META);

    /* 2. Hero Bio Band (y = 38..172) */
    int hy = 38, hh = 134;
    fill_rounded(g_fb, 16, hy, C_W - 32, hh, 12, P->surface, 255);
    fill_rounded(g_fb, 16, hy, 5, hh, 2, ent->kind == 0 ? P->accent : P->warning, 255);
    if (P->is_hc) stroke_rounded(g_fb, 16, hy, C_W - 32, hh, 12, 1, P->border);

    v6_draw_entity_avatar(P, ent, 32, hy + 20, 94, 94, 1);

    int rx = 142, rw = C_W - rx - 28;
    const char *role = pt ? v6_ent_str(ent->role_pt_off) : v6_ent_str(ent->role_en_off);
    char eye[120];
    if (ent->year > 0)
        snprintf(eye, sizeof(eye), "%s  ·  %s %u  ·  %u %s",
                 role,
                 ent->kind == 0 ? (pt ? "Fundado em" : "Founded") : (pt ? "Nasc." : "Born"),
                 (unsigned)ent->year, (unsigned)ent->total_games,
                 ent->total_games == 1 ? (pt ? "jogo no SD" : "game on SD") : (pt ? "jogos no SD" : "games on SD"));
    else
        snprintf(eye, sizeof(eye), "%s  ·  %u %s", role, (unsigned)ent->total_games,
                 ent->total_games == 1 ? (pt ? "jogo no SD" : "game on SD") : (pt ? "jogos no SD" : "games on SD"));
    draw_role_text(g_fb, rx, hy + 10, rw, eye, ent->kind == 0 ? P->accent : P->warning, TYPE_BADGE);
    draw_role_text(g_fb, rx, hy + 28, rw, v6_ent_str(ent->name_off), P->text, TYPE_HERO_TITLE);

    const char *bio = pt ? v6_ent_str(ent->bio_pt_off) : v6_ent_str(ent->bio_en_off);
    if (!bio[0]) {
        bio = pt ? "Obras deste acervo disponíveis para jogar offline neste aparelho."
                 : "Catalog works available to play offline right on this handheld.";
    }
    draw_role_wrapped(g_fb, rx, hy + 62, rw, 3, bio, P->text2, TYPE_META, hy + 58, hy + hh - 8);

    /* 3. Playable Chronological Game Catalog (y = 180..444) */
    int cnt = (int)ent->game_count;
    char shdr[80];
    snprintf(shdr, sizeof(shdr), "%s", pt ? "JOGOS NO SEU CARTÃO SD" : "PLAYABLE GAMES ON YOUR SD");
    char scnt[24];
    snprintf(scnt, sizeof(scnt), "%d / %d", cnt > 0 ? (g_st.sel + 1) : 0, cnt);
    draw_shelf_heading(g_fb, P, 18, 180, shdr, scnt, 1);

    int ly = 206, lh = 236;
    int row_h = 54, gap = 6;
    int vis = lh / (row_h + gap);
    if (vis < 1) vis = 1;
    if (g_st.sel < 0) g_st.sel = 0;
    if (g_st.sel >= cnt) g_st.sel = cnt > 0 ? cnt - 1 : 0;
    if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
    if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
    if (g_st.scroll < 0) g_st.scroll = 0;

    for (int i = 0; i < vis && g_st.scroll + i < cnt; i++) {
        int idx = g_st.scroll + i;
        int gi = (int)g_v6_ent.flat_gidx[ent->game_start + (uint32_t)idx];
        if (gi < 0 || gi >= gm_count()) continue;
        int ry = ly + i * (row_h + gap);
        int foc = (g_st.sel == idx);

        fill_rounded(g_fb, 16, ry, C_W - 40, row_h, 9, foc ? P->raised : P->surface, 255);
        if (foc) draw_focus_frame(g_fb, P, 16, ry, C_W - 40, row_h, 9, 0);
        else if (P->is_hc) stroke_rounded(g_fb, 16, ry, C_W - 40, row_h, 9, 1, P->separator);

        draw_game_cover(g_fb, P, gi, RES_VAR_THUMB, 24, ry + 5, 38, 44, 0);
        draw_role_text(g_fb, 72, ry + 7, C_W - 210, gm_title(gi), P->text, TYPE_ACTION);

        char sub[96];
        int yr = gm_year(gi);
        const char *gn = gm_genre(gi);
        if (yr > 0 && gn[0]) snprintf(sub, sizeof(sub), "%d · %s · %s", yr, gm_plat_name(gi), gn);
        else if (yr > 0)     snprintf(sub, sizeof(sub), "%d · %s", yr, gm_plat_name(gi));
        else                 snprintf(sub, sizeof(sub), "%s", gm_plat_name(gi));
        draw_role_text(g_fb, 72, ry + 29, C_W - 210, sub, P->text2, TYPE_META);

        if (gm_has_ptbr(gi)) {
            int bx = C_W - 146;
            fill_rounded(g_fb, bx, ry + 17, 46, 20, 5, P->positive_bg, 255);
            draw_role_text(g_fb, bx + 6, ry + 19, 36, "PT-BR", P->positive, TYPE_BADGE);
        }
        const char *cta = foc ? (pt ? "A Jogar >" : "A Play >") : (pt ? "Abrir" : "Open");
        int cw = typo_measure(TYPE_BADGE, cta);
        draw_role_text(g_fb, C_W - 34 - cw, ry + 19, cw + 4, cta, foc ? P->accent : P->text2, TYPE_BADGE);
        hit_add(16, ry, C_W - 40, row_h, HIT_V6_ENT_GAME, gi, idx);
    }
    draw_scrollbar(g_fb, P, C_W - 14, ly, lh, g_st.scroll, cnt, vis);

    /* 4. Footer */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", pt ? "Dossiê do jogo" : "Game dossier");
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

/* ---- Input Handlers for the 3 New v6 Screens ---- */
static void handle_voices_input(void) {
    if (btn_back_pressed()) { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
    if (input_was_pressed(FROG_BTN_L1)) {
        g_st.sub_tab = (g_st.sub_tab + 3) % 4;
        g_st.sel = 0; g_st.scroll = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    if (input_was_pressed(FROG_BTN_R1)) {
        g_st.sub_tab = (g_st.sub_tab + 1) % 4;
        g_st.sel = 0; g_st.scroll = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    int tab = g_st.sub_tab;
    int cnt = v6_voices_tab_count(tab);

    if (g_st.focus_zone == 2) {
        if (input_was_pressed(FROG_BTN_LEFT)) { g_st.sub_tab = (tab + 3) % 4; g_st.sel = 0; g_st.scroll = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_was_pressed(FROG_BTN_RIGHT)) { g_st.sub_tab = (tab + 1) % 4; g_st.sel = 0; g_st.scroll = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) { g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        return;
    }

    if (input_was_pressed(FROG_BTN_SELECT) && cnt > 1) {
        g_rng_state = g_rng_state * 1664525u + 1013904223u;
        int nxt = (int)((g_rng_state >> 8) % (unsigned)cnt);
        if (nxt == g_st.sel) nxt = (nxt + 1) % cnt;
        g_st.sel = nxt;
        g_st.focus_zone = 1;
        curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
        return;
    }
    if (input_was_pressed(FROG_BTN_L2) && cnt > 1) {
        g_st.sel = (g_st.sel >= 6) ? g_st.sel - 6 : 0;
        g_st.focus_zone = 1;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }
    if (input_was_pressed(FROG_BTN_R2) && cnt > 1) {
        g_st.sel = (g_st.sel + 6 < cnt) ? g_st.sel + 6 : cnt - 1;
        g_st.focus_zone = 1;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }

    if (input_repeat(FROG_BTN_UP)) {
        if (g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else { g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
    } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < cnt) {
        g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_LEFT)) {
        g_st.sub_tab = (tab + 3) % 4; g_st.sel = 0; g_st.scroll = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_RIGHT)) {
        g_st.sub_tab = (tab + 1) % 4; g_st.sel = 0; g_st.scroll = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_Y)) {
        const V6Voice *v = v6_voices_tab_get(tab, g_st.sel);
        if (v && (int)v->game_idx < gm_count()) act_open_details_tab((int)v->game_idx, 0);
    } else if (btn_confirm_pressed()) {
        const V6Voice *v = v6_voices_tab_get(tab, g_st.sel);
        if (v && (int)v->game_idx < gm_count()) attempt_launch_game((int)v->game_idx);
    }
}

static void handle_entities_input(void) {
    if (btn_back_pressed()) { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
    if (input_was_pressed(FROG_BTN_L1) || input_was_pressed(FROG_BTN_R1)) {
        g_st.sub_tab = (g_st.sub_tab + 1) & 1;
        g_st.sel = 0; g_st.scroll = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
    }
    int tab = g_st.sub_tab & 1;
    int want_kind = (tab == 0) ? 1 : 0;
    int cnt = v6_entity_count_kind(want_kind);

    if (g_st.focus_zone == 2) {
        if (input_was_pressed(FROG_BTN_LEFT) || input_was_pressed(FROG_BTN_RIGHT)) {
            g_st.sub_tab = (tab + 1) & 1; g_st.sel = 0; g_st.scroll = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) {
            g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        return;
    }

    if (input_was_pressed(FROG_BTN_SELECT) && cnt > 1) {
        g_rng_state = g_rng_state * 1664525u + 1013904223u;
        int nxt = (int)((g_rng_state >> 8) % (unsigned)cnt);
        if (nxt == g_st.sel) nxt = (nxt + 1) % cnt;
        g_st.sel = nxt;
        g_st.focus_zone = 1;
        curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
        return;
    }
    if (input_was_pressed(FROG_BTN_L2) && cnt > 1) {
        g_st.sel = (g_st.sel >= 6) ? g_st.sel - 6 : 0;
        g_st.focus_zone = 1;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }
    if (input_was_pressed(FROG_BTN_R2) && cnt > 1) {
        g_st.sel = (g_st.sel + 6 < cnt) ? g_st.sel + 6 : cnt - 1;
        g_st.focus_zone = 1;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }

    if (input_repeat(FROG_BTN_UP)) {
        if (g_st.sel >= 2) { g_st.sel -= 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else { g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
    } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 2 < cnt) {
        g_st.sel += 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_repeat(FROG_BTN_LEFT) && (g_st.sel % 2) == 1) {
        g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_repeat(FROG_BTN_RIGHT) && (g_st.sel % 2) == 0 && g_st.sel + 1 < cnt) {
        g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (btn_confirm_pressed()) {
        int ei = v6_entity_nth_of_kind(want_kind, g_st.sel);
        if (ei >= 0) act_open_entity_detail(ei);
    }
}

static void handle_entity_detail_input(void) {
    if (btn_back_pressed()) { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
    const V6Entity *ent = v6_entity_get(g_st.param);
    if (!ent) return;
    int cnt = (int)ent->game_count;
    if (cnt <= 0) return;

    if (input_repeat(FROG_BTN_UP) && g_st.sel > 0) {
        g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < cnt) {
        g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_repeat(FROG_BTN_LEFT)) {
        g_st.sel = (g_st.sel >= 4) ? g_st.sel - 4 : 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_repeat(FROG_BTN_RIGHT)) {
        g_st.sel = (g_st.sel + 4 < cnt) ? g_st.sel + 4 : cnt - 1;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_Y)) {
        int gi = (int)g_v6_ent.flat_gidx[ent->game_start + (uint32_t)g_st.sel];
        if (gi >= 0 && gi < gm_count()) act_open_details_tab(gi, 0);
    } else if (btn_confirm_pressed()) {
        int gi = (int)g_v6_ent.flat_gidx[ent->game_start + (uint32_t)g_st.sel];
        if (gi >= 0 && gi < gm_count()) attempt_launch_game(gi);
    }
}

#endif /* CURATOR_V6_HUB_H */
