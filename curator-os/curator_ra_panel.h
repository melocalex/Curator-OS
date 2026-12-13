/*
 * curator_ra_panel.h — Per-Game RetroAchievements Panel (Lazy Offline JSON Reader)
 *
 * Reads official cached achievement definitions on demand from:
 *   <SD_ROOT>/frogui/curator/ra_cache/<ra_game_id>.json
 *   (fallback on macOS Studio: cache/ra/offline_cache/patches/<ra_game_id>.json)
 * Cross-checks unlocked status against:
 *   <SD_ROOT>/frogui/curator/ra_pending_awards.tsv  (LOCAL_PENDING / OFFICIAL_SYNCED)
 *
 * Memory discipline:
 *   - Uses ZERO persistent RAM when closed (freed completely on close_ra_panel() & deinit).
 *   - Built for Curator OS v7.4.1 visual language (unified rounded cursor, solid keys, fit_rows).
 */
#ifndef CURATOR_RA_PANEL_H
#define CURATOR_RA_PANEL_H

#define RA_PANEL_MAX_ITEMS 512

typedef struct {
    uint32_t id;
    uint16_t points;
    uint8_t  type;     /* 0=none, 1=progression, 2=win_condition, 3=missable */
    uint8_t  unlocked; /* 0=locked, 1=local_pending, 2=official_synced */
    char     title[76];
    char     desc[168];
} RaAchItem;

static int        g_ra_panel_open     = 0;
static int        g_ra_panel_gi       = -1;
static uint32_t   g_ra_panel_ra_id    = 0;
static int        g_ra_panel_filter   = 0;  /* 0=All, 1=Unlocked, 2=Locked */
static int        g_ra_panel_sel      = 0;
static int        g_ra_panel_scroll   = 0;
static int        g_ra_panel_cnt      = 0;
static int        g_ra_panel_unlocked = 0;
static int        g_ra_panel_total_pts = 0;
static int        g_ra_panel_earned_pts = 0;
static int        g_ra_panel_cached   = 0;  /* 1=offline JSON loaded, 0=not downloaded yet */
static RaAchItem *g_ra_panel_items    = NULL;

static void close_ra_panel(void) {
    if (g_ra_panel_items) {
        free(g_ra_panel_items);
        g_ra_panel_items = NULL;
    }
    g_ra_panel_open = 0;
    g_ra_panel_gi = -1;
    g_ra_panel_ra_id = 0;
    g_ra_panel_cnt = 0;
    g_ra_panel_sel = 0;
    g_ra_panel_scroll = 0;
    g_ra_panel_cached = 0;
}

/* Parse a JSON string value starting at the opening '"' into out[cap], unescaping cleanly. */
static const char *ra_json_parse_str(const char *p, char *out, size_t cap) {
    if (!p || *p != '"') { if (out && cap) out[0] = '\0'; return p; }
    p++;
    size_t j = 0;
    while (*p && *p != '"') {
        unsigned char c = (unsigned char)*p++;
        if (c == '\\' && *p) {
            char e = *p++;
            if (e == '"' || e == '\\' || e == '/') c = (unsigned char)e;
            else if (e == 'n' || e == 'r' || e == 't') c = ' ';
            else if (e == 'u' && p[0] && p[1] && p[2] && p[3]) {
                unsigned code = 0;
                for (int k = 0; k < 4; k++) {
                    char h = p[k];
                    code <<= 4;
                    if (h >= '0' && h <= '9') code |= (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') code |= (unsigned)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') code |= (unsigned)(h - 'A' + 10);
                }
                p += 4;
                if (code < 0x80) {
                    c = (unsigned char)code;
                } else if (code < 0x800 && j + 2 < cap) {
                    out[j++] = (char)(0xC0 | (code >> 6));
                    out[j++] = (char)(0x80 | (code & 0x3F));
                    continue;
                } else if (j + 3 < cap) {
                    out[j++] = (char)(0xE0 | (code >> 12));
                    out[j++] = (char)(0x80 | ((code >> 6) & 0x3F));
                    out[j++] = (char)(0x80 | (code & 0x3F));
                    continue;
                } else {
                    continue;
                }
            } else {
                c = (unsigned char)e;
            }
        }
        if (out && j + 1 < cap) out[j++] = (char)c;
    }
    if (out && cap) out[j] = '\0';
    if (*p == '"') p++;
    return p;
}

/* Find a key inside a single flat JSON object [obj_start .. obj_end) and extract string/uint. */
static const char *ra_json_obj_find_val(const char *obj_start, const char *obj_end, const char *key) {
    size_t klen = strlen(key);
    const char *p = obj_start;
    int in_str = 0, esc = 0;
    while (p < obj_end) {
        if (esc) { esc = 0; p++; continue; }
        if (*p == '\\' && in_str) { esc = 1; p++; continue; }
        if (*p == '"') {
            if (!in_str) {
                if (p + 1 + klen < obj_end && memcmp(p + 1, key, klen) == 0 && p[1 + klen] == '"') {
                    const char *q = p + 2 + klen;
                    while (q < obj_end && (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r')) q++;
                    if (q < obj_end && *q == ':') {
                        q++;
                        while (q < obj_end && (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r')) q++;
                        return q;
                    }
                }
            }
            in_str = !in_str;
        }
        p++;
    }
    return NULL;
}

static uint32_t ra_json_obj_u32(const char *s, const char *e, const char *key, uint32_t defv) {
    const char *v = ra_json_obj_find_val(s, e, key);
    if (!v || v >= e) return defv;
    if (*v < '0' || *v > '9') return defv;
    return (uint32_t)strtoul(v, NULL, 10);
}

static void ra_json_obj_str(const char *s, const char *e, const char *key, char *out, size_t cap) {
    if (cap) out[0] = '\0';
    const char *v = ra_json_obj_find_val(s, e, key);
    if (!v || v >= e || *v != '"') return;
    ra_json_parse_str(v, out, cap);
}

/* Mark unlocked status (1=LOCAL_PENDING, 2=OFFICIAL_SYNCED) from ra_pending_awards.tsv */
static void ra_panel_apply_journal(uint32_t ra_game_id) {
    char jpath[512];
    snprintf(jpath, sizeof(jpath), "%s/frogui/curator/ra_pending_awards.tsv", SD_ROOT);
    FILE *f = fopen(jpath, "r");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || strncmp(line, "event_id", 8) == 0) continue;
        /* Columns: event_id \t ra_game_id \t ach_id \t rom_hash \t core \t ts \t status \t ... */
        char *cols[8] = {0};
        int nc = 0;
        char *p = line;
        cols[nc++] = p;
        while (*p && nc < 8) {
            if (*p == '\t') { *p = '\0'; cols[nc++] = p + 1; }
            p++;
        }
        if (nc < 7) continue;
        uint32_t gid = (uint32_t)strtoul(cols[1], NULL, 10);
        if (gid != ra_game_id) continue;
        uint32_t aid = (uint32_t)strtoul(cols[2], NULL, 10);
        uint8_t st = 0;
        if (strncmp(cols[6], "OFFICIAL_SYNCED", 15) == 0) st = 2;
        else if (strncmp(cols[6], "LOCAL_PENDING", 13) == 0) st = 1;
        if (!st) continue;
        for (int i = 0; i < g_ra_panel_cnt; i++) {
            if (g_ra_panel_items[i].id == aid && st > g_ra_panel_items[i].unlocked) {
                g_ra_panel_items[i].unlocked = st;
                break;
            }
        }
    }
    fclose(f);
}

static void open_ra_panel(int gi) {
    close_ra_panel();
    if (gi < 0 || gi >= gm_count()) return;
    const RaIndexRec *ra_r = ra_lookup_game(gi);
    if (!ra_r || ra_r->ra_game_id == 0) return;

    g_ra_panel_open = 1;
    g_ra_panel_gi = gi;
    g_ra_panel_ra_id = ra_r->ra_game_id;
    g_ra_panel_filter = 0;
    g_ra_panel_sel = 0;
    g_ra_panel_scroll = 0;
    g_ra_panel_cnt = 0;
    g_ra_panel_unlocked = 0;
    g_ra_panel_total_pts = 0;
    g_ra_panel_earned_pts = 0;
    g_ra_panel_cached = 0;

    char path[512];
    snprintf(path, sizeof(path), "%s/frogui/curator/ra_cache/%u.json", SD_ROOT, (unsigned)ra_r->ra_game_id);
    FILE *f = fopen(path, "rb");
#if defined(__APPLE__)
    if (!f) {
        snprintf(path, sizeof(path), "cache/ra/offline_cache/patches/%u.json", (unsigned)ra_r->ra_game_id);
        f = fopen(path, "rb");
    }
#endif
    if (!f) {
        g_ra_panel_total_pts = (int)ra_r->points;
        return;
    }

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 16 || sz > 2 * 1024 * 1024) { fclose(f); return; }

    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[nr] = '\0';

    const char *ak = strstr(buf, "\"Achievements\"");
    const char *arr = ak ? strchr(ak, '[') : NULL;
    if (arr) {
        g_ra_panel_cached = 1;
        g_ra_panel_items = (RaAchItem *)calloc(RA_PANEL_MAX_ITEMS, sizeof(RaAchItem));
        if (g_ra_panel_items) {
            const char *p = arr + 1;
            int in_str = 0, esc = 0, depth = 0;
            const char *obj_s = NULL;
            while (*p && g_ra_panel_cnt < RA_PANEL_MAX_ITEMS) {
                char c = *p;
                if (esc) { esc = 0; p++; continue; }
                if (c == '\\' && in_str) { esc = 1; p++; continue; }
                if (c == '"') { in_str = !in_str; p++; continue; }
                if (!in_str) {
                    if (c == ']' && depth == 0) break;
                    if (c == '{') {
                        if (depth == 0) obj_s = p;
                        depth++;
                    } else if (c == '}') {
                        depth--;
                        if (depth == 0 && obj_s) {
                            const char *obj_e = p + 1;
                            uint32_t id = ra_json_obj_u32(obj_s, obj_e, "ID", 0);
                            uint32_t flags = ra_json_obj_u32(obj_s, obj_e, "Flags", 0);
                            uint32_t pts = ra_json_obj_u32(obj_s, obj_e, "Points", 0);
                            if (flags == 3 && pts > 0 && id != 0 && id != 101000001u) {
                                RaAchItem *it = &g_ra_panel_items[g_ra_panel_cnt];
                                it->id = id;
                                it->points = (uint16_t)pts;
                                ra_json_obj_str(obj_s, obj_e, "Title", it->title, sizeof(it->title));
                                ra_json_obj_str(obj_s, obj_e, "Description", it->desc, sizeof(it->desc));
                                char tbuf[32];
                                ra_json_obj_str(obj_s, obj_e, "Type", tbuf, sizeof(tbuf));
                                if (strcmp(tbuf, "progression") == 0) it->type = 1;
                                else if (strcmp(tbuf, "win_condition") == 0) it->type = 2;
                                else if (strcmp(tbuf, "missable") == 0) it->type = 3;
                                else it->type = 0;
                                if (strncmp(it->title, "Warning:", 8) != 0) {
                                    g_ra_panel_total_pts += (int)pts;
                                    g_ra_panel_cnt++;
                                }
                            }
                            obj_s = NULL;
                        }
                    }
                }
                p++;
            }
            ra_panel_apply_journal(ra_r->ra_game_id);
            for (int i = 0; i < g_ra_panel_cnt; i++) {
                if (g_ra_panel_items[i].unlocked) {
                    g_ra_panel_unlocked++;
                    g_ra_panel_earned_pts += g_ra_panel_items[i].points;
                }
            }
        }
    }
    free(buf);
}

static int ra_panel_build_view(int *out_idx, int cap) {
    int n = 0;
    for (int i = 0; i < g_ra_panel_cnt && n < cap; i++) {
        int u = g_ra_panel_items[i].unlocked != 0;
        if (g_ra_panel_filter == 1 && !u) continue;
        if (g_ra_panel_filter == 2 && u) continue;
        out_idx[n++] = i;
    }
    return n;
}

static void render_ra_panel(const CuratorPalette *P) {
    if (!g_ra_panel_open || g_ra_panel_gi < 0 || g_ra_panel_gi >= gm_count()) return;
    int gi = g_ra_panel_gi;
    int pt = (g_prefs.language == LANG_PT);
    const RaIndexRec *ra_r = ra_lookup_game(gi);

    int mx = 16, my = 14, mw = C_W - 32, mh = C_H - 28;
    fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);
    draw_card(g_fb, P, mx, my, mw, mh, 12, 0);
    stroke_rounded(g_fb, mx, my, mw, mh, 12, 1, P->border);

    /* Header: Title + Console + Casual Progress Bar */
    char hdr[96];
    snprintf(hdr, sizeof(hdr), "%s", gm_title(gi));
    draw_role_text(g_fb, mx + 18, my + 12, mw - 230, hdr, P->text, TYPE_SECTION);

    int unl_disp = g_ra_panel_unlocked;
    if (ra_r) {
        int synced_u = ra_user_unlocked_count(ra_r->ra_game_id);
        if (synced_u > unl_disp) unl_disp = synced_u;
    }
    int tot_disp = g_ra_panel_cnt > 0 ? g_ra_panel_cnt : (ra_r ? (int)ra_r->num_achievements : 0);

    char stat[96];
    snprintf(stat, sizeof(stat), pt ? "Casual · %d/%d · %d pts" : "Casual · %d/%d · %d pts",
             unl_disp, tot_disp, g_ra_panel_total_pts);
    int sw = typo_measure(TYPE_BADGE, stat);
    draw_role_text(g_fb, mx + mw - 18 - sw, my + 16, sw + 4, stat, P->positive, TYPE_BADGE);

    char sub[128];
    const char *rcore = ra_r ? ra_recommended_core_name(ra_r->core_id) : "";
    snprintf(sub, sizeof(sub), "%s · %s%s",
             db_platform_name(gm_plat_id(gi)),
             rcore[0] ? rcore : "RetroAchievements",
             g_ra_panel_cached ? (pt ? " · Cache offline pronto" : " · Offline cache ready")
                               : (pt ? " · Baixe no Studio" : " · Cache via Studio"));
    draw_role_text(g_fb, mx + 18, my + 40, mw - 190, sub, P->text2, TYPE_META);

    /* Progress bar right of subtitle */
    int pb_w = 140, pb_x = mx + mw - 18 - pb_w, pb_y = my + 45;
    fill_rounded(g_fb, pb_x, pb_y, pb_w, 8, 4, P->raised, 255);
    if (tot_disp > 0 && unl_disp > 0) {
        int fw = (unl_disp * pb_w) / tot_disp;
        if (fw < 8) fw = 8;
        if (fw > pb_w) fw = pb_w;
        fill_rounded(g_fb, pb_x, pb_y, fw, 8, 4, P->positive, 255);
    }

    /* Filter tabs */
    int tab_y = my + 66;
    char t0[32], t1[36], t2[36];
    snprintf(t0, sizeof(t0), pt ? "Todas (%d)" : "All (%d)", g_ra_panel_cnt);
    snprintf(t1, sizeof(t1), pt ? "Desbloqueadas (%d)" : "Unlocked (%d)", g_ra_panel_unlocked);
    snprintf(t2, sizeof(t2), pt ? "Faltam (%d)" : "Locked (%d)", g_ra_panel_cnt - g_ra_panel_unlocked);
    const char *tlbls[3] = { t0, t1, t2 };
    int tx = mx + 18;
    for (int t = 0; t < 3; t++) {
        int tw = typo_measure(TYPE_ACTION, tlbls[t]) + 18;
        draw_index_tab(g_fb, P, tx, tab_y, tw, 26, tlbls[t], g_ra_panel_filter == t, 0);
        tx += tw + 8;
    }
    fill_rect(g_fb, mx + 14, tab_y + 28, mw - 28, 1, P->separator);

    int list_y = tab_y + 34;
    int foot_y = my + mh - 34;
    int list_h = foot_y - list_y - 6;

    if (!g_ra_panel_cached) {
        int cy = list_y + 42;
        draw_card(g_fb, P, mx + 28, cy, mw - 56, 130, 10, 1);
        draw_role_text(g_fb, mx + 46, cy + 20, mw - 92,
                       pt ? "Definições offline ainda não baixadas para este jogo"
                          : "Offline definitions not downloaded for this game yet",
                       P->text, TYPE_ACTION);
        char hint[192];
        snprintf(hint, sizeof(hint),
                 pt ? "Este jogo possui %d conquistas oficiais (%d pts). Conecte o SD no Mac e use R36HD Studio -> RetroAchievements -> Preparar Cache Offline."
                    : "This game has %d official achievements (%d pts). Connect your SD to Mac and run R36HD Studio -> RetroAchievements -> Prepare Offline Cache.",
                 tot_disp, g_ra_panel_total_pts);
        draw_role_wrapped(g_fb, mx + 46, cy + 50, mw - 92, 3, hint, P->text2, TYPE_BODY, cy + 48, cy + 120);
    } else {
        int view[RA_PANEL_MAX_ITEMS];
        int vcnt = ra_panel_build_view(view, RA_PANEL_MAX_ITEMS);
        if (g_ra_panel_sel >= vcnt) g_ra_panel_sel = vcnt > 0 ? vcnt - 1 : 0;
        if (g_ra_panel_sel < 0) g_ra_panel_sel = 0;

        if (vcnt == 0) {
            const char *emp = (g_ra_panel_filter == 1)
                ? (pt ? "Nenhuma conquista desbloqueada ainda — aperte START para jogar!"
                      : "No achievements unlocked yet — press START to play!")
                : (pt ? "Todas as conquistas deste jogo já foram concluídas!"
                      : "Every achievement for this game is unlocked!");
            draw_role_text(g_fb, mx + 28, list_y + 48, mw - 56, emp, P->text2, TYPE_BODY);
        } else {
            int row_h = 54, gap = 6, stride = row_h + gap;
            int vis = fit_rows(list_h, row_h, gap);
            if (vis < 1) vis = 1;
            if (g_ra_panel_sel < g_ra_panel_scroll) g_ra_panel_scroll = g_ra_panel_sel;
            if (g_ra_panel_sel >= g_ra_panel_scroll + vis) g_ra_panel_scroll = g_ra_panel_sel - vis + 1;

            int rw = mw - 42;
            for (int k = 0; k < vis && g_ra_panel_scroll + k < vcnt; k++) {
                int idx = view[g_ra_panel_scroll + k];
                const RaAchItem *it = &g_ra_panel_items[idx];
                int ry = list_y + k * stride;
                int foc = (g_ra_panel_scroll + k == g_ra_panel_sel);

                draw_card(g_fb, P, mx + 18, ry, rw, row_h, 8, foc);
                if (foc) draw_focus_ring(g_fb, P, mx + 18, ry, rw, row_h, 8, 0);

                /* Left status / points medallion (40x36) */
                int bx = mx + 26, by = ry + 9;
                uint16_t bbg = it->unlocked ? P->positive : P->raised;
                uint16_t bfg = it->unlocked ? P->on_accent : P->text2;
                fill_rounded(g_fb, bx, by, 40, 36, 7, bbg, 255);
                if (!it->unlocked) stroke_rounded(g_fb, bx, by, 40, 36, 7, 1, P->border);
                char ptxt[12];
                if (it->unlocked) snprintf(ptxt, sizeof(ptxt), "OK");
                else snprintf(ptxt, sizeof(ptxt), "+%u", (unsigned)it->points);
                int ptw = typo_measure(TYPE_BADGE, ptxt);
                draw_role_text(g_fb, bx + (40 - ptw) / 2, by + 10, 38, ptxt, bfg, TYPE_BADGE);

                /* Right badges: Status/Points + Optional Type tag */
                int rx = mx + 18 + rw - 10;
                char rpts[24];
                if (it->unlocked == 2) snprintf(rpts, sizeof(rpts), pt ? "OFICIAL · +%u" : "OFFICIAL · +%u", (unsigned)it->points);
                else if (it->unlocked == 1) snprintf(rpts, sizeof(rpts), pt ? "PENDENTE · +%u" : "PENDING · +%u", (unsigned)it->points);
                else snprintf(rpts, sizeof(rpts), "%u %s", (unsigned)it->points, it->points == 1 ? "pt" : "pts");
                int rpw = typo_measure(TYPE_BADGE, rpts) + 12;
                rx -= rpw;
                fill_rounded(g_fb, rx, ry + 7, rpw, 19, 5, it->unlocked ? P->positive_bg : P->raised, 255);
                draw_role_text(g_fb, rx + 6, ry + 9, rpw - 8, rpts, it->unlocked ? P->positive : P->text2, TYPE_BADGE);

                if (it->type > 0) {
                    const char *tl = (it->type == 1) ? (pt ? "História" : "Story")
                                   : (it->type == 2) ? (pt ? "Final" : "Win")
                                                     : (pt ? "Perdível" : "Missable");
                    int tlw = typo_measure(TYPE_BADGE, tl) + 12;
                    rx -= tlw + 6;
                    uint16_t tbg = (it->type == 3) ? P->warning_bg : P->raised;
                    uint16_t tfg = (it->type == 3) ? P->warning : P->accent;
                    fill_rounded(g_fb, rx, ry + 7, tlw, 19, 5, tbg, 255);
                    draw_role_text(g_fb, rx + 6, ry + 9, tlw - 8, tl, tfg, TYPE_BADGE);
                }

                /* Title & description */
                int tx0 = bx + 48;
                int title_w = rx - tx0 - 8;
                if (title_w < 80) title_w = 80;
                draw_role_text(g_fb, tx0, ry + 7, title_w, it->title, P->text, TYPE_ACTION);
                draw_role_text(g_fb, tx0, ry + 29, rw - 66, it->desc, P->text2, TYPE_META);
            }
            draw_scrollbar(g_fb, P, mx + mw - 14, list_y, list_h, g_ra_panel_scroll, vcnt, vis);
        }
    }

    /* Footer with solid v7.4.0 console action hints */
    fill_rect(g_fb, mx + 12, foot_y - 2, mw - 24, 1, P->separator);
    int fx = mx + 18;
    if (gm_avail(gi)) fx = draw_action_hint(g_fb, P, fx, foot_y + 5, "START", T(STR_PLAY));
    fx = draw_action_hint(g_fb, P, fx, foot_y + 5, "L/R", pt ? "Filtro" : "Filter");
    fx = draw_action_hint(g_fb, P, fx, foot_y + 5, "X", pt ? "Ativar Core RA" : "Use RA Core");
    draw_action_hint(g_fb, P, fx, foot_y + 5, glyph_back(), pt ? "Fechar" : "Close");
}

#endif /* CURATOR_RA_PANEL_H */
