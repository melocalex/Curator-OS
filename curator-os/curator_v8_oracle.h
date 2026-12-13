/*
 * curator_v8_oracle.h — On-Device "Amigo de Sofá · Oráculo IA" & Offline Vector Mashup
 *
 * Powers three 100% offline AI experiences at 640x480 on R36HD MIPS32r2 & macOS Studio:
 *   Tab 0: Amigo de Sofá (IA)   — Live C99 4-bit PLE TinyLM (slvDev/esp32-ai) pitch & trivia
 *   Tab 1: Troca de Console     — Same vibe on a DIFFERENT console (v8_vectors.bin, <1.5 ms)
 *   Tab 2: Misturar Cartuchos   — Geometric bridge mashup: Game A + Game B (v8_vectors.bin)
 *
 * Memory discipline:
 *   - v8_vectors.bin (~382 KiB) is mmap'd read-only -> 0 KiB heap!
 *   - CouchLLM is loaded lazily ONLY when the modal opens and freed immediately on close -> 0 B idle!
 *   - Zero hallucinated games: every recommendation is a verified playable CDB3 `gi`.
 */
#ifndef CURATOR_V8_ORACLE_H
#define CURATOR_V8_ORACLE_H

#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "curator_tokens.h"
#include "curator_model.h"
#include "curator_couch_llm.h"

#define V8_VEC_DIMS       64
#define V8_ORACLE_MAX_RES 6

typedef struct {
    int            loaded;
    int            fd;
    void          *mmap_ptr;
    size_t         mmap_size;
    uint32_t       num_games;
    uint16_t       dims;
    const int8_t  *vecs; /* [num_games * dims] */
} V8VectorStore;

typedef struct {
    int   gi;
    int   score_pct; /* 0..99 */
} V8Match;

static V8VectorStore g_v8_vec;

/* Modal UI state */
static int      g_v8_oracle_open      = 0;
static int      g_v8_oracle_gi        = -1;
static int      g_v8_oracle_tab       = 0; /* 0=IA Pitch, 1=Console Swap, 2=Cartridge Mashup */
static int      g_v8_oracle_sel       = 0;
static int      g_v8_oracle_partner   = -1;
static int      g_v8_oracle_anchor_i  = 0;
static int      g_v8_oracle_prompt_i  = 0;
static int      g_v8_oracle_llm_ok    = 0;
static char     g_v8_oracle_reply[256];
static char     g_v8_oracle_reply_tag[48];
static V8Match  g_v8_swap_res[V8_ORACLE_MAX_RES];
static int      g_v8_swap_cnt         = 0;
static V8Match  g_v8_mash_res[V8_ORACLE_MAX_RES];
static int      g_v8_mash_cnt         = 0;
static CouchLLM g_v8_llm;

static void v8_vec_init(const char *sd_root) {
    memset(&g_v8_vec, 0, sizeof(g_v8_vec));
    g_v8_vec.fd = -1;
    if (!sd_root) return;
    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/v8_vectors.bin", sd_root);
    int fd = open(p, O_RDONLY);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 16) { close(fd); return; }
    void *mp = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (mp == MAP_FAILED) { close(fd); return; }
    const uint8_t *b = (const uint8_t *)mp;
    if (memcmp(b, "CVEC", 4) != 0) {
        munmap(mp, (size_t)st.st_size);
        close(fd);
        return;
    }
    uint16_t dims = (uint16_t)b[6] | ((uint16_t)b[7] << 8);
    uint32_t ng   = (uint32_t)b[8] | ((uint32_t)b[9] << 8) | ((uint32_t)b[10] << 16) | ((uint32_t)b[11] << 24);
    if (dims != V8_VEC_DIMS || (size_t)st.st_size < 16u + (size_t)ng * (size_t)dims) {
        munmap(mp, (size_t)st.st_size);
        close(fd);
        return;
    }
    g_v8_vec.fd        = fd;
    g_v8_vec.mmap_ptr  = mp;
    g_v8_vec.mmap_size = (size_t)st.st_size;
    g_v8_vec.dims      = dims;
    g_v8_vec.num_games = ng;
    g_v8_vec.vecs      = (const int8_t *)(b + 16);
    g_v8_vec.loaded    = 1;
}

static void v8_oracle_close(void) {
    g_v8_oracle_open = 0;
    if (g_v8_oracle_llm_ok) {
        couch_llm_free(&g_v8_llm);
        g_v8_oracle_llm_ok = 0;
    }
}

static void v8_vec_shutdown(void) {
    v8_oracle_close();
    if (g_v8_vec.mmap_ptr && g_v8_vec.mmap_ptr != MAP_FAILED) {
        munmap(g_v8_vec.mmap_ptr, g_v8_vec.mmap_size);
        g_v8_vec.mmap_ptr = NULL;
    }
    if (g_v8_vec.fd >= 0) { close(g_v8_vec.fd); g_v8_vec.fd = -1; }
    g_v8_vec.loaded = 0;
}

/* Fast integer dot product of two 64-dim int8 unit vectors -> scaled [-16129, +16129] */
static inline int32_t v8_dot64(const int8_t *a, const int8_t *b) {
    int32_t s = 0;
    for (int i = 0; i < V8_VEC_DIMS; i++) s += (int32_t)a[i] * (int32_t)b[i];
    return s;
}

/* Prevent returning exact same title/franchise clone in Mashup & Console Swap */
static int v8_same_title_prefix(int a, int b) {
    if (a < 0 || b < 0) return 0;
    const char *ta = gm_title(a), *tb = gm_title(b);
    if (!ta || !tb) return 0;
    int match = 0;
    for (int i = 0; i < 8 && ta[i] && tb[i]; i++) {
        if (tolower((unsigned char)ta[i]) == tolower((unsigned char)tb[i])) match++;
        else break;
    }
    return (match >= 7);
}

static void v8_compute_console_swap(int gi) {
    g_v8_swap_cnt = 0;
    if (!g_v8_vec.loaded || gi < 0 || (uint32_t)gi >= g_v8_vec.num_games) return;
    const int8_t *va = g_v8_vec.vecs + (size_t)gi * V8_VEC_DIMS;
    int pa = gm_plat_idx(gi);
    int n = gm_count();
    if ((uint32_t)n > g_v8_vec.num_games) n = (int)g_v8_vec.num_games;

    int32_t best_sc[V8_ORACLE_MAX_RES];
    int     best_gi[V8_ORACLE_MAX_RES];
    for (int k = 0; k < V8_ORACLE_MAX_RES; k++) { best_sc[k] = -1000000; best_gi[k] = -1; }

    for (int j = 0; j < n; j++) {
        if (j == gi || !gm_avail(j) || gm_hidden(j)) continue;
        if (gm_plat_idx(j) == pa) continue;
        if (v8_same_title_prefix(gi, j)) continue;
        int32_t d = v8_dot64(va, g_v8_vec.vecs + (size_t)j * V8_VEC_DIMS);
        if (d > best_sc[V8_ORACLE_MAX_RES - 1]) {
            int pos = V8_ORACLE_MAX_RES - 1;
            while (pos > 0 && d > best_sc[pos - 1]) {
                best_sc[pos] = best_sc[pos - 1];
                best_gi[pos] = best_gi[pos - 1];
                pos--;
            }
            best_sc[pos] = d;
            best_gi[pos] = j;
        }
    }
    for (int k = 0; k < V8_ORACLE_MAX_RES; k++) {
        if (best_gi[k] < 0) break;
        int pct = (best_sc[k] * 100) / (127 * 127);
        if (pct < 1) pct = 1;
        if (pct > 99) pct = 99;
        g_v8_swap_res[g_v8_swap_cnt].gi = best_gi[k];
        g_v8_swap_res[g_v8_swap_cnt].score_pct = pct;
        g_v8_swap_cnt++;
    }
}

static int v8_find_anchor_gi(int idx, int exclude_gi) {
    static const char *anchors[] = {
        "Streets of Rage 2",
        "Chrono Trigger",
        "Super Metroid",
        "Castlevania - Aria of Sorrow",
        "Top Gear",
        "Sonic The Hedgehog 2",
        "Contra",
        "The Legend of Zelda - A Link to the Past",
        "Mega Man X",
        "Donkey Kong Country",
        "Breath of Fire II",
        "Pokemon - Emerald Version",
    };
    int acnt = (int)(sizeof(anchors) / sizeof(anchors[0]));
    int n = gm_count();
    for (int tries = 0; tries < acnt; tries++) {
        const char *want = anchors[(idx + tries) % acnt];
        for (int j = 0; j < n; j++) {
            if (j == exclude_gi || !gm_avail(j)) continue;
            if (strcasecmp(gm_title(j), want) == 0) return j;
        }
        for (int j = 0; j < n; j++) {
            if (j == exclude_gi || !gm_avail(j)) continue;
            if (strstr(gm_title(j), want) != NULL) return j;
        }
    }
    /* Deterministic diverse fallback */
    if (n > 2) {
        int pick = ((idx * 397) + 17) % n;
        if (pick == exclude_gi) pick = (pick + 1) % n;
        return pick;
    }
    return -1;
}

static void v8_compute_mashup(int gi_a, int gi_b) {
    g_v8_mash_cnt = 0;
    if (!g_v8_vec.loaded || gi_a < 0 || gi_b < 0 ||
        (uint32_t)gi_a >= g_v8_vec.num_games || (uint32_t)gi_b >= g_v8_vec.num_games) return;
    const int8_t *va = g_v8_vec.vecs + (size_t)gi_a * V8_VEC_DIMS;
    const int8_t *vb = g_v8_vec.vecs + (size_t)gi_b * V8_VEC_DIMS;
    int n = gm_count();
    if ((uint32_t)n > g_v8_vec.num_games) n = (int)g_v8_vec.num_games;

    int32_t best_sc[V8_ORACLE_MAX_RES];
    int     best_gi[V8_ORACLE_MAX_RES];
    for (int k = 0; k < V8_ORACLE_MAX_RES; k++) { best_sc[k] = -1000000; best_gi[k] = -1; }

    for (int j = 0; j < n; j++) {
        if (j == gi_a || j == gi_b || !gm_avail(j) || gm_hidden(j)) continue;
        if (v8_same_title_prefix(gi_a, j) || v8_same_title_prefix(gi_b, j)) continue;
        const int8_t *vj = g_v8_vec.vecs + (size_t)j * V8_VEC_DIMS;
        int32_t da = v8_dot64(va, vj);
        int32_t db = v8_dot64(vb, vj);
        /* Geometric bridge score: rewards candidates sharing REAL DNA with BOTH A and B! */
        int32_t mn = (da < db) ? da : db;
        int32_t sc = (da + db) / 2 + mn;
        if (sc > best_sc[V8_ORACLE_MAX_RES - 1]) {
            int pos = V8_ORACLE_MAX_RES - 1;
            while (pos > 0 && sc > best_sc[pos - 1]) {
                best_sc[pos] = best_sc[pos - 1];
                best_gi[pos] = best_gi[pos - 1];
                pos--;
            }
            best_sc[pos] = sc;
            best_gi[pos] = j;
        }
    }
    for (int k = 0; k < V8_ORACLE_MAX_RES; k++) {
        if (best_gi[k] < 0) break;
        /* Max theoretical sc is 2 * 16129 = 32258 */
        int pct = (best_sc[k] * 100) / (127 * 127 * 2);
        if (pct < 1) pct = 1;
        if (pct > 99) pct = 99;
        g_v8_mash_res[g_v8_mash_cnt].gi = best_gi[k];
        g_v8_mash_res[g_v8_mash_cnt].score_pct = pct;
        g_v8_mash_cnt++;
    }
}

/* Extract a clean <= 72 char complete-word / first-sentence hint from CDB3 dossier */
static void v8_extract_game_hint(int gi, int pt, char *out, size_t cap) {
    out[0] = '\0';
    const Cdb3Dossier *d = cdb3_render_dossier(gi, 0);
    const char *src = NULL;
    if (d) {
        if (pt && d->hook_pt_off) src = c3_dstr(d, d->hook_pt_off);
        else if (!pt && d->hook_en_off) src = c3_dstr(d, d->hook_en_off);
        else if (d->hook_pt_off) src = c3_dstr(d, d->hook_pt_off);
        else if (d->hook_en_off) src = c3_dstr(d, d->hook_en_off);
    }
    if (!src || !src[0]) return;
    size_t lim = (cap > 75 ? 74 : cap - 1);
    size_t j = 0;
    int hit_end = 0;
    for (size_t i = 0; src[i] && j < lim; i++) {
        char c = src[i];
        if (c == '\n' || c == '\r') c = ' ';
        out[j++] = c;
        if (j > 22 && (c == '.' || c == '!' || c == '?')) { hit_end = 1; break; }
    }
    out[j] = '\0';
    if (!hit_end && j == lim && src[j] && src[j] != ' ') {
        /* Trim cleanly back to last space so we never cut a word in half! */
        while (j > 16 && out[j - 1] != ' ') j--;
        while (j > 0 && (out[j - 1] == ' ' || out[j - 1] == ',' || out[j - 1] == '-')) j--;
        out[j] = '\0';
    }
}

static void v8_oracle_generate_pitch(void) {
    int gi = g_v8_oracle_gi;
    int pt = (g_prefs.language == LANG_PT);
    g_v8_oracle_reply[0] = '\0';

    static const char *ev_tags[3] = { "<START>", "<QUIET>", "<ZONE>" };
    static const char *lbl_pt[3]  = { "Abertura de sofá", "Papo de locadora", "Clima de fase" };
    static const char *lbl_en[3]  = { "Couch intro", "Retro lore drop", "Stage hype" };
    int idx = g_v8_oracle_prompt_i % 3;
    snprintf(g_v8_oracle_reply_tag, sizeof(g_v8_oracle_reply_tag), "%s", pt ? lbl_pt[idx] : lbl_en[idx]);

    if (!g_v8_oracle_llm_ok) {
        char mp[512], tp[512];
        snprintf(mp, sizeof(mp), "%s/frogui/curator/curator_couch_llm.bin", SD_ROOT);
        snprintf(tp, sizeof(tp), "%s/frogui/curator/curator_couch_tok.bin", SD_ROOT);
        if (couch_llm_init(&g_v8_llm, mp, tp) == 0) {
            g_v8_oracle_llm_ok = 1;
        }
    }
    if (!g_v8_oracle_llm_ok) {
        snprintf(g_v8_oracle_reply, sizeof(g_v8_oracle_reply), "%s",
                 pt ? "Modelo offline (curator_couch_llm.bin) nao encontrado no cartao SD."
                    : "Offline model (curator_couch_llm.bin) not found on SD card.");
        return;
    }

    char hint[80], plat_up[24];
    v8_extract_game_hint(gi, pt, hint, sizeof(hint));
    const char *praw = gm_plat_id(gi);
    size_t pi = 0;
    for (; praw && praw[pi] && pi + 1 < sizeof(plat_up); pi++) plat_up[pi] = (char)toupper((unsigned char)praw[pi]);
    plat_up[pi] = '\0';

    char prompt[300];
    const char *lt = pt ? "<PT>" : "<EN>";
    if (idx == 2) {
        snprintf(prompt, sizeof(prompt), "%s %.40s | %.12s | <ZONE> | Stage 1 <OUT>", lt, gm_title(gi), plat_up);
    } else if (hint[0]) {
        snprintf(prompt, sizeof(prompt), "%s %.40s | %.12s | %s | %.72s <OUT>", lt, gm_title(gi), plat_up, ev_tags[idx], hint);
    } else {
        snprintf(prompt, sizeof(prompt), "%s %.40s | %.12s | %s <OUT>", lt, gm_title(gi), plat_up, ev_tags[idx]);
    }
    uint32_t seed = (uint32_t)time(NULL) ^ ((uint32_t)gi * 2654435761u) ^ ((uint32_t)g_v8_oracle_prompt_i * 40503u);
    int n = couch_llm_generate(&g_v8_llm, prompt, g_v8_oracle_reply, sizeof(g_v8_oracle_reply), 56, 0.25f, seed);
    if (n <= 0) {
        snprintf(g_v8_oracle_reply, sizeof(g_v8_oracle_reply), "%s",
                 pt ? "Opa! Puxa o controle e bora mandar ver nesse classico."
                    : "Grab the pad and jump right into this classic!");
    }
}

static void v8_oracle_open(int gi, int initial_tab) {
    if (gi < 0 || gi >= gm_count()) return;
    g_v8_oracle_gi = gi;
    g_v8_oracle_tab = initial_tab % 3;
    g_v8_oracle_sel = 0;
    g_v8_oracle_prompt_i = 0;
    g_v8_oracle_anchor_i = (gi % 12);
    g_v8_oracle_partner = v8_find_anchor_gi(g_v8_oracle_anchor_i, gi);
    v8_compute_console_swap(gi);
    if (g_v8_oracle_partner >= 0) v8_compute_mashup(gi, g_v8_oracle_partner);
    v8_oracle_generate_pitch();
    g_v8_oracle_open = 1;
}

static const char *couch_mode_label(int mode, int pt) {
    switch (mode) {
        case 0: return pt ? "Desligado"   : "Off";
        case 2: return pt ? "Companheiro" : "Companion";
        default: return pt ? "Discreto"   : "Subtle";
    }
}

static void render_v8_oracle(const CuratorPalette *P) {
    if (!g_v8_oracle_open || g_v8_oracle_gi < 0 || g_v8_oracle_gi >= gm_count()) return;
    int gi = g_v8_oracle_gi;
    int pt = (g_prefs.language == LANG_PT);

    modal_scrim(g_fb, P, P->is_hc ? 235 : 175);
    int mx = 26, my = 20, mw = C_W - 52, mh = C_H - 40;
    fill_rounded(g_fb, mx, my, mw, mh, 12, P->surface, 255);
    stroke_rounded(g_fb, mx, my, mw, mh, 12, 1, P->border);

    /* Top accent strip */
    fill_rect(g_fb, mx + 12, my, mw - 24, 3, P->accent);

    /* Header: Cover + Title + Mode badge */
    draw_game_cover(g_fb, P, gi, RES_VAR_THUMB, mx + 14, my + 12, 38, 38, 0);
    draw_role_text(g_fb, mx + 60, my + 11, mw - 210,
                   pt ? "Amigo de Sofá · IA Offline" : "Couch Friend · Offline AI",
                   P->accent, TYPE_BADGE);
    draw_role_text(g_fb, mx + 60, my + 27, mw - 210, gm_title(gi), P->text, TYPE_SECTION);

    char mstr[48];
    snprintf(mstr, sizeof(mstr), "%s: %s", pt ? "No jogo" : "In-game", couch_mode_label(g_prefs.couch_friend_mode, pt));
    int mw_b = typo_measure(TYPE_BADGE, mstr);
    fill_rounded(g_fb, mx + mw - mw_b - 26, my + 16, mw_b + 14, 22, 6, P->raised, 255);
    draw_role_text(g_fb, mx + mw - mw_b - 19, my + 21, mw_b + 4, mstr,
                   g_prefs.couch_friend_mode > 0 ? P->positive : P->text2, TYPE_BADGE);

    /* 3 Tabs */
    const char *tabs[3] = {
        pt ? "Amigo de Sofá (IA)" : "Couch Friend (AI)",
        pt ? "Troca de Console"   : "Console Swap",
        pt ? "Misturar Cartuchos" : "Cartridge Mashup"
    };
    int ty = my + 58, tx = mx + 14;
    for (int t = 0; t < 3; t++) {
        int tw = typo_measure(TYPE_ACTION, tabs[t]) + 22;
        int act = (g_v8_oracle_tab == t);
        fill_rounded(g_fb, tx, ty, tw, 28, 7, act ? P->accent : P->raised, 255);
        draw_role_text(g_fb, tx + 11, ty + 6, tw - 16, tabs[t], act ? P->canvas : P->text2, TYPE_ACTION);
        tx += tw + 8;
    }
    fill_rect(g_fb, mx + 14, ty + 34, mw - 28, 1, P->separator);

    int cy = ty + 44;
    int ch = my + mh - 36 - cy;

    if (g_v8_oracle_tab == 0) {
        /* TAB 0: Live On-Device PLE TinyLM Couch Friend Speech Card */
        fill_rounded(g_fb, mx + 16, cy, mw - 32, 138, 10, P->raised, 255);
        stroke_rounded(g_fb, mx + 16, cy, mw - 32, 138, 10, 1, P->accent);
        fill_rect(g_fb, mx + 16, cy + 12, 4, 114, P->accent);

        char tag[96];
        snprintf(tag, sizeof(tag), "TinyLM 2.0M (4-bit PLE · 100%% Offline)  ·  %s", g_v8_oracle_reply_tag);
        draw_role_text(g_fb, mx + 30, cy + 12, mw - 64, tag, P->accent, TYPE_BADGE);

        draw_role_wrapped_clean(g_fb, mx + 30, cy + 38, mw - 64, 4, g_v8_oracle_reply, P->text, TYPE_BODY, cy, cy + 132);

        /* Info box below explaining live RAM-Sense during gameplay */
        int iy = cy + 150;
        fill_rounded(g_fb, mx + 16, iy, mw - 32, ch - 154, 10, P->canvas, 255);
        stroke_rounded(g_fb, mx + 16, iy, mw - 32, ch - 154, 10, 1, P->border);
        const char *info_hdr = pt ? "Como o Amigo de Sofá funciona enquanto você joga:"
                                  : "How Couch Friend works while you play:";
        const char *info_body = pt
            ? "Roda 100% offline em segundo plano (sem perder 60 FPS). Em 2.508 jogos com RetroAchievements ele lê fase, chefão e última vida direto da RAM para reagir com você!"
            : "Runs 100% offline on a low-priority thread (locked 60 FPS). Across 2,508 RA games it reads live stage, boss fights and last life from RAM to cheer you on!";
        draw_role_text(g_fb, mx + 28, iy + 12, mw - 56, info_hdr, P->text, TYPE_ACTION);
        draw_role_wrapped_clean(g_fb, mx + 28, iy + 36, mw - 56, 4, info_body, P->text2, TYPE_META, iy, iy + ch - 156);
    } else {
        /* TAB 1 (Console Swap) or TAB 2 (Cartridge Mashup) */
        const V8Match *res = (g_v8_oracle_tab == 1) ? g_v8_swap_res : g_v8_mash_res;
        int rcnt = (g_v8_oracle_tab == 1) ? g_v8_swap_cnt : g_v8_mash_cnt;
        if (g_v8_oracle_sel >= rcnt) g_v8_oracle_sel = rcnt > 0 ? rcnt - 1 : 0;

        char sub_line[160];
        if (g_v8_oracle_tab == 1) {
            snprintf(sub_line, sizeof(sub_line),
                     pt ? "Mesma pegada de %s (%s), mas em OUTROS consoles:"
                        : "Same vibe as %s (%s), on OTHER consoles:",
                     gm_title(gi), gm_plat_name(gi));
        } else {
            const char *pname = (g_v8_oracle_partner >= 0) ? gm_title(g_v8_oracle_partner) : "?";
            snprintf(sub_line, sizeof(sub_line),
                     pt ? "Fusão: %s  +  %s   (X: Trocar 2º cartucho)"
                        : "Mashup: %s  +  %s   (X: Swap 2nd cartridge)",
                     gm_title(gi), pname);
        }
        draw_role_text(g_fb, mx + 16, cy, mw - 32, sub_line, P->text2, TYPE_META);

        int ly = cy + 24;
        int row_h = 42, stride = 45;
        if (rcnt == 0) {
            draw_role_text(g_fb, mx + 16, ly + 12, mw - 32,
                           pt ? "Índice vetorial v8_vectors.bin não encontrado no SD."
                              : "Vector index v8_vectors.bin not found on SD.",
                           P->text2, TYPE_BODY);
        } else {
            for (int i = 0; i < rcnt; i++) {
                int rgi = res[i].gi;
                int ry = ly + i * stride;
                int foc = (g_v8_oracle_sel == i);
                fill_rounded(g_fb, mx + 16, ry, mw - 32, row_h, 8, foc ? P->raised : P->canvas, 255);
                if (foc) draw_focus_frame(g_fb, P, mx + 16, ry, mw - 32, row_h, 8, 0);
                else     stroke_rounded(g_fb, mx + 16, ry, mw - 32, row_h, 8, 1, P->separator);

                draw_game_cover(g_fb, P, rgi, RES_VAR_THUMB, mx + 22, ry + 4, 34, 34, 0);
                draw_role_text(g_fb, mx + 64, ry + 5, mw - 160, gm_title(rgi), P->text, TYPE_ACTION);

                char meta[96];
                int yr = gm_year(rgi);
                const char *gn = gm_genre(rgi);
                if (yr > 0 && gn && gn[0]) snprintf(meta, sizeof(meta), "%s · %d · %s", gm_plat_name(rgi), yr, gn);
                else if (yr > 0)           snprintf(meta, sizeof(meta), "%s · %d", gm_plat_name(rgi), yr);
                else if (gn && gn[0])      snprintf(meta, sizeof(meta), "%s · %s", gm_plat_name(rgi), gn);
                else                       snprintf(meta, sizeof(meta), "%s", gm_plat_name(rgi));
                draw_role_text(g_fb, mx + 64, ry + 23, mw - 160, meta, P->text2, TYPE_META);

                char pct[24];
                snprintf(pct, sizeof(pct), "%d%%", res[i].score_pct);
                int pw = typo_measure(TYPE_ACTION, pct);
                draw_role_text(g_fb, mx + mw - 26 - pw, ry + 11, pw + 4, pct,
                               foc ? P->accent : P->positive, TYPE_ACTION);
            }
        }
    }

    /* Footer controls */
    int fy = my + mh - 30;
    fill_rect(g_fb, mx + 14, fy - 4, mw - 28, 1, P->separator);
    int fx = mx + 16;
    fx = draw_action_hint(g_fb, P, fx, fy, "L/R", pt ? "Abas" : "Tabs");
    if (g_v8_oracle_tab == 0) {
        fx = draw_action_hint(g_fb, P, fx, fy, "Y", pt ? "Nova frase IA" : "New AI take");
        fx = draw_action_hint(g_fb, P, fx, fy, "X", pt ? "Modo no jogo" : "In-game mode");
        fx = draw_action_hint(g_fb, P, fx, fy, "START", pt ? "Jogar" : "Play");
    } else {
        fx = draw_action_hint(g_fb, P, fx, fy, glyph_confirm(), pt ? "Ver jogo" : "Open game");
        if (g_v8_oracle_tab == 2) fx = draw_action_hint(g_fb, P, fx, fy, "X", pt ? "Outro 2º jogo" : "Swap 2nd game");
        fx = draw_action_hint(g_fb, P, fx, fy, "START", pt ? "Jogar" : "Play");
    }
    draw_action_hint(g_fb, P, fx, fy, glyph_back(), pt ? "Fechar" : "Close");
}

#endif /* CURATOR_V8_ORACLE_H */
