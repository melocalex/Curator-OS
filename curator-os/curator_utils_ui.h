/*
 * curator_utils_ui.h — In-OS Hardware Utilities Modals (Curator OS v5.1)
 *
 * 1. Gaming Journal & Stats Modal (real playtime from playtime.tsv, library breakdown, favorites)
 * 2. Offline Clock Set Modal (edits YYYY-MM-DD HH:MM -> writes /cubegm/time_save.txt)
 * 3. On-Device 24h Health & Crash Log Viewer (reads curator & zhijack logs once on open)
 *
 * ZERO file I/O inside render_*()! All files are read/written strictly on modal open/confirm.
 */
#ifndef CURATOR_UTILS_UI_H
#define CURATOR_UTILS_UI_H

static int g_stats_modal_open = 0;
static int g_clock_modal_open = 0;
static int g_logs_modal_open  = 0;

/* ---- Clock Editor State ---- */
static int g_clk_field = 0; /* 0=Year, 1=Month, 2=Day, 3=Hour, 4=Min */
static int g_clk_y = 2026, g_clk_mo = 12, g_clk_d = 10, g_clk_h = 14, g_clk_mi = 0;

static void util_open_clock_modal(void) {
    time_t now = time(NULL);
    struct tm tmv;
    if (now >= 1577836800 && localtime_r(&now, &tmv)) {
        g_clk_y  = tmv.tm_year + 1900;
        g_clk_mo = tmv.tm_mon + 1;
        g_clk_d  = tmv.tm_mday;
        g_clk_h  = tmv.tm_hour;
        g_clk_mi = tmv.tm_min;
    } else {
        /* Try reading /cubegm/time_save.txt as starting point */
        char p[512];
        snprintf(p, sizeof(p), "%s/cubegm/time_save.txt", SD_ROOT);
        FILE *f = fopen(p, "r");
        if (f) {
            int y=2026, mo=12, d=10, h=12, mi=0, s=0;
            if (fscanf(f, "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) >= 5) {
                g_clk_y = y; g_clk_mo = mo; g_clk_d = d; g_clk_h = h; g_clk_mi = mi;
            }
            fclose(f);
        }
    }
    g_clk_field = 0;
    g_clock_modal_open = 1;
}

static void util_save_clock(void) {
    char p[512], tmp[520], ts[32];
    snprintf(ts, sizeof(ts), "%04d-%02d-%02d %02d:%02d:00",
             g_clk_y, g_clk_mo, g_clk_d, g_clk_h, g_clk_mi);
    snprintf(p, sizeof(p), "%s/cubegm/time_save.txt", SD_ROOT);
    snprintf(tmp, sizeof(tmp), "%s.tmp", p);
    FILE *f = fopen(tmp, "w");
    if (f) {
        fprintf(f, "%s\n", ts);
        fflush(f); fsync(fileno(f)); fclose(f);
        rename(tmp, p);
    }
#ifdef __linux__
    char cmd[96];
    snprintf(cmd, sizeof(cmd), "date -s '%s' >/dev/null 2>&1", ts);
    int rc = system(cmd); (void)rc;
#endif
    clog_write("INFO", "CLOCK_SET value=\"%s\"", ts);
    show_toast(g_prefs.language == LANG_PT ? "Relógio salvo no cartão SD!" : "Clock saved to SD card!");
    g_clock_modal_open = 0;
}

static void render_clock_modal(const CuratorPalette *P) {
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 240 : 185);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 480, mh = 228, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    const char *title = g_prefs.language == LANG_PT ? "Ajustar Relógio Offline" : "Set Offline Clock";
    const char *sub   = g_prefs.language == LANG_PT
        ? "Salvo em /cubegm/time_save.txt (tema Dia/Noite automático e logs 24h)."
        : "Saved to /cubegm/time_save.txt (auto Day/Night schedule & 24h logs).";
    draw_role_text(g_fb, mx + 22, my + 16, mw - 44, title, P->text, TYPE_SECTION);
    draw_role_text(g_fb, mx + 22, my + 44, mw - 44, sub, P->text2, TYPE_META);

    const char *flbl[5] = {
        g_prefs.language == LANG_PT ? "Ano" : "Year",
        g_prefs.language == LANG_PT ? "Mês" : "Month",
        g_prefs.language == LANG_PT ? "Dia" : "Day",
        g_prefs.language == LANG_PT ? "Hora" : "Hour",
        "Min"
    };
    int vals[5] = { g_clk_y, g_clk_mo, g_clk_d, g_clk_h, g_clk_mi };
    int bx = mx + 24, by = my + 82;
    for (int i = 0; i < 5; i++) {
        int fw = (i == 0) ? 94 : 74;
        int foc = (g_clk_field == i);
        fill_rounded(g_fb, bx, by, fw, 66, 8, foc ? P->raised : P->canvas, 255);
        stroke_rounded(g_fb, bx, by, fw, 66, 8, 1, foc ? P->accent : P->border);
        if (foc) draw_focus_ring(g_fb, P, bx, by, fw, 66, 8, 0);
        int lw = typo_measure(TYPE_BADGE, flbl[i]);
        draw_role_text(g_fb, bx + (fw - lw) / 2, by + 8, fw - 8, flbl[i], P->text2, TYPE_BADGE);
        char vb[16];
        if (i == 0) snprintf(vb, sizeof(vb), "%04d", vals[i]);
        else        snprintf(vb, sizeof(vb), "%02d", vals[i]);
        int vw = typo_measure(TYPE_SECTION, vb);
        draw_role_text(g_fb, bx + (fw - vw) / 2, by + 28, fw - 8, vb, foc ? P->accent : P->text, TYPE_SECTION);
        bx += fw + (i == 2 ? 18 : 8);
    }

    const char *hint = g_prefs.language == LANG_PT
        ? "←/→ Campo · ↑/↓ Alterar · A Salvar · B Cancelar"
        : "←/→ Field · ↑/↓ Adjust · A Save · B Cancel";
    draw_role_text(g_fb, mx + 22, my + mh - 34, mw - 44, hint, P->text2, TYPE_META);
}

/* ---- 24h On-Device Health & Crash Log Viewer ---- */
#define LOG_VIEW_MAX_LINES 80
static char g_log_lines[LOG_VIEW_MAX_LINES][112];
static int  g_log_line_cnt = 0;
static int  g_log_scroll = 0;
static int  g_log_err_cnt = 0;

static void util_append_tail_file(const char *path, const char *tag, int max_add) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    /* Read up to last 8 KB */
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz > 8192) fseek(f, sz - 8192, SEEK_SET);
    else fseek(f, 0, SEEK_SET);

    char tmp[32][112];
    int tc = 0;
    char buf[256];
    while (fgets(buf, sizeof(buf), f)) {
        size_t l = strlen(buf);
        while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) buf[--l] = '\0';
        if (l == 0) continue;
        snprintf(tmp[tc % 32], sizeof(tmp[0]), "[%s] %s", tag, buf);
        tc++;
    }
    fclose(f);

    int take = tc < max_add ? tc : max_add;
    if (take > 32) take = 32;
    int start = tc - take;
    for (int i = 0; i < take && g_log_line_cnt < LOG_VIEW_MAX_LINES; i++) {
        const char *ln = tmp[(start + i) % 32];
        snprintf(g_log_lines[g_log_line_cnt], sizeof(g_log_lines[0]), "%s", ln);
        if (strstr(ln, "[ERR") || strstr(ln, "ERROR") || strstr(ln, "CRASH") || strstr(ln, "FAIL"))
            g_log_err_cnt++;
        g_log_line_cnt++;
    }
}

static void util_open_logs_modal(void) {
    g_log_line_cnt = 0;
    g_log_err_cnt = 0;
    /* 1. Latest Curator OS frontend log */
    char dirp[384], newest[512] = "";
    snprintf(dirp, sizeof(dirp), "%s/frogui/curator/logs", SD_ROOT);
    DIR *d = opendir(dirp);
    if (d) {
        time_t best_mt = 0;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;
            char full[512];
            snprintf(full, sizeof(full), "%s/%s", dirp, de->d_name);
            struct stat st;
            if (stat(full, &st) == 0 && S_ISREG(st.st_mode) && st.st_mtime >= best_mt) {
                best_mt = st.st_mtime;
                snprintf(newest, sizeof(newest), "%s", full);
            }
        }
        closedir(d);
    }
    if (newest[0]) util_append_tail_file(newest, "UI", 28);

    /* 2. Latest hardware boot & crash logs */
    char p[512];
    snprintf(p, sizeof(p), "%s/cubegm/logs/zhijack.log", SD_ROOT);
    util_append_tail_file(p, "HW", 26);
    snprintf(p, sizeof(p), "%s/cubegm/logs/last_picoarch_crash.log", SD_ROOT);
    util_append_tail_file(p, "CRASH", 12);
    snprintf(p, sizeof(p), "%s/cubegm/logs/last_game.log", SD_ROOT);
    util_append_tail_file(p, "GAME", 12);

    if (g_log_line_cnt == 0) {
        snprintf(g_log_lines[0], sizeof(g_log_lines[0]), "%s",
                 g_prefs.language == LANG_PT ? "Nenhum log encontrado nas últimas 24h." : "No logs recorded in the last 24h.");
        g_log_line_cnt = 1;
    }
    g_log_scroll = g_log_line_cnt > 14 ? g_log_line_cnt - 14 : 0;
    g_logs_modal_open = 1;
}

static void render_logs_modal(const CuratorPalette *P) {
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 245 : 210);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 604, mh = 420, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 12, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    char hdr[96];
    snprintf(hdr, sizeof(hdr), g_prefs.language == LANG_PT
             ? "Saúde e Logs (Últimas 24h) · %d linhas · %d alertas"
             : "Health & Logs (Last 24h) · %d lines · %d alerts",
             g_log_line_cnt, g_log_err_cnt);
    draw_role_text(g_fb, mx + 18, my + 12, mw - 36, hdr, P->text, TYPE_ACTION);

    int ly = my + 40, lh = mh - 76, row_h = 22;
    int vis = lh / row_h;
    if (g_log_scroll > g_log_line_cnt - vis) g_log_scroll = g_log_line_cnt - vis;
    if (g_log_scroll < 0) g_log_scroll = 0;

    fill_rounded(g_fb, mx + 14, ly, mw - 36, lh, 6, P->canvas, 255);
    for (int i = 0; i < vis && g_log_scroll + i < g_log_line_cnt; i++) {
        const char *ln = g_log_lines[g_log_scroll + i];
        uint16_t col = P->text2;
        if (strstr(ln, "[ERR") || strstr(ln, "ERROR") || strstr(ln, "CRASH") || strstr(ln, "FAIL")) col = P->error;
        else if (strstr(ln, "[PLAY]") || strstr(ln, "GAME_START") || strstr(ln, "BOOT")) col = P->positive;
        draw_role_text(g_fb, mx + 22, ly + 4 + i * row_h, mw - 52, ln, col, TYPE_BADGE);
    }
    draw_scrollbar(g_fb, P, mx + mw - 18, ly, lh, g_log_scroll, g_log_line_cnt, vis);

    const char *hint = g_prefs.language == LANG_PT
        ? "↑/↓ Rolar · B Fechar · Salvos em /frogui/curator/logs e /cubegm/logs/history"
        : "↑/↓ Scroll · B Close · Stored in /frogui/curator/logs & /cubegm/logs/history";
    draw_role_text(g_fb, mx + 18, my + mh - 28, mw - 36, hint, P->text2, TYPE_BADGE);
}

/* ---- Gaming Journal & Personal Stats Modal ---- */
static void render_stats_modal(const CuratorPalette *P) {
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 240 : 195);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 544, mh = 340, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    const char *title = g_prefs.language == LANG_PT ? "Diário Gamer & Estatísticas" : "Gaming Journal & Stats";
    draw_role_text(g_fb, mx + 22, my + 14, mw - 44, title, P->text, TYPE_SECTION);

    int n = gm_count(), favs = 0, ptbr = 0, classics = 0, covers = 0, finished = 0, abandoned = 0, shelf = 0;
    int top_gi[4] = {-1, -1, -1, -1};
    for (int i = 0; i < n; i++) {
        if (gm_fav(i)) favs++;
        if (gm_has_ptbr(i)) ptbr++;
        if (gm_is_classic(i) || gm_is_masterpiece(i)) classics++;
        if (gm_has_cover(i)) covers++;
        if (gm_status(i) == USTATUS_FINISHED) finished++;
        if (gm_in_shelf(i)) shelf++;
        if (gm_playtime(i) > 0 && gm_playtime(i) < 300) abandoned++;
        if (gm_playtime(i) > 0) {
            for (int k = 0; k < 4; k++) {
                if (top_gi[k] < 0 || gm_playtime(i) > gm_playtime(top_gi[k])) {
                    for (int m = 3; m > k; m--) top_gi[m] = top_gi[m - 1];
                    top_gi[k] = i;
                    break;
                }
            }
        }
    }

    /* 4 Stat Cards Row */
    char pt_str[40];
    if (g_total_playtime_secs > 0) i18n_fmt_playtime(g_total_playtime_secs, pt_str, sizeof(pt_str));
    else snprintf(pt_str, sizeof(pt_str), "0 min");

    const char *k_lbl[4] = {
        g_prefs.language == LANG_PT ? "Tempo Jogado" : "Total Playtime",
        g_prefs.language == LANG_PT ? "Acervo Total" : "Total Library",
        g_prefs.language == LANG_PT ? "Em Português" : "PT-BR Editions",
        g_prefs.language == LANG_PT ? "Favoritos" : "Favorites"
    };
    char k_val[4][32];
    snprintf(k_val[0], sizeof(k_val[0]), "%s", pt_str);
    snprintf(k_val[1], sizeof(k_val[1]), "%d", n);
    snprintf(k_val[2], sizeof(k_val[2]), "%d", ptbr);
    snprintf(k_val[3], sizeof(k_val[3]), "%d", favs);

    int cw = (mw - 44 - 24) / 4, cy = my + 52;
    for (int i = 0; i < 4; i++) {
        int cx = mx + 22 + i * (cw + 8);
        fill_rounded(g_fb, cx, cy, cw, 64, 8, P->raised, 255);
        draw_role_text(g_fb, cx + 10, cy + 8, cw - 16, k_lbl[i], P->text2, TYPE_BADGE);
        draw_role_text(g_fb, cx + 10, cy + 28, cw - 16, k_val[i], i == 0 ? P->accent : P->text, TYPE_SECTION);
    }

    char sub2[160];
    snprintf(sub2, sizeof(sub2), g_prefs.language == LANG_PT
             ? "Capas: %d/%d · Clássicos: %d · Concluídos: %d · <5min: %d · Prateleira: %d"
             : "Covers: %d/%d · Classics: %d · Finished: %d · <5min: %d · Shelf: %d",
             covers, n, classics, finished, abandoned, shelf);
    draw_role_text(g_fb, mx + 22, cy + 74, mw - 44, sub2, P->text2, TYPE_META);

    /* Weekly Recap Strip (last 7 days from playtime.tsv) */
    {
        char wk_pt[40], wk_line[128];
        if (g_weekly_playtime_secs > 0) i18n_fmt_playtime(g_weekly_playtime_secs, wk_pt, sizeof(wk_pt));
        else snprintf(wk_pt, sizeof(wk_pt), "0 min");
        snprintf(wk_line, sizeof(wk_line), g_prefs.language == LANG_PT
                 ? "Resumo da Semana (7d): %s em %d sessões"
                 : "Weekly Recap (7d): %s across %d sessions",
                 wk_pt, g_weekly_sessions);
        fill_rounded(g_fb, mx + 22, cy + 96, mw - 44, 24, 6, P->raised, 255);
        draw_role_text(g_fb, mx + 32, cy + 99, mw - 64, wk_line, g_weekly_sessions > 0 ? P->positive : P->text2, TYPE_BADGE);
    }

    const char *most_hdr = g_prefs.language == LANG_PT ? "Mais jogados no aparelho" : "Most played on this device";
    draw_role_text(g_fb, mx + 22, cy + 128, mw - 44, most_hdr, P->accent, TYPE_ACTION);
    int ry = cy + 154;
    if (top_gi[0] < 0) {
        const char *none = g_prefs.language == LANG_PT
            ? "O tempo real de jogo será registrado automaticamente ao jogar no R36HD."
            : "Real playtime is tracked automatically as you play games on your R36HD.";
        draw_role_text(g_fb, mx + 22, ry, mw - 44, none, P->text2, TYPE_META);
    } else {
        for (int k = 0; k < 4 && top_gi[k] >= 0; k++) {
            int gi = top_gi[k];
            char pt[40]; i18n_fmt_playtime(gm_playtime(gi), pt, sizeof(pt));
            char row[128];
            snprintf(row, sizeof(row), "%d. %s (%s) — %s", k + 1, gm_title(gi), gm_plat_name(gi), pt);
            draw_role_text(g_fb, mx + 22, ry + k * 24, mw - 44, row, P->text, TYPE_META);
        }
    }

    draw_role_text(g_fb, mx + 22, my + mh - 30, mw - 44,
                   g_prefs.language == LANG_PT ? "A / B  Fechar" : "A / B  Close", P->text2, TYPE_META);
}

#endif /* CURATOR_UTILS_UI_H */
