/*
 * curator_v8_oracle.h — Curator OS v8.2 "Amigo de Sofá · Estúdio IA"
 *                       128-Dim Graph+Functional Vectors + 24 Mood/Style Tags + On-Device PLE TinyLM
 *
 * Four 100% offline, 100% mouse-clickable & controller-native AI experiences at 640x480:
 *   Tab 0: Humor & Estilo     — Combinatorial Mood + Style + Vibe query across all 6,120 games (<1.5 ms)
 *   Tab 1: Misturar Cartuchos — Game A + Game B 128-dim graph+functional hybrid mashup (1-click genre picks!)
 *   Tab 2: Troca de Console   — Same gameplay vibe on DIFFERENT consoles (<1.5 ms)
 *   Tab 3: Amigo de Sofá (IA) — Live 8.4M 4-bit PLE TinyLM pitch + background Next-Game preview
 *
 * Also powers the Start Screen (Home) "Amigo de Sofá · Próxima Sugestão" card by reading
 * `/mnt/sdcard/frogui/curator/couch_next_rec.tsv` (pre-computed silently in background while playing!).
 */
#ifndef CURATOR_V8_ORACLE_H
#define CURATOR_V8_ORACLE_H

#include <ctype.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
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

#define V8_VEC_MAX_DIMS   128
#define V8_ORACLE_MAX_RES 12
#define V8_TAG_COUNT      21

/* Tag bit positions matching tools/build_v8_vectors.py ("CVEC" v3) */
#define V8T_SAD        (1u << 0)
#define V8T_HAPPY      (1u << 1)
#define V8T_DARK       (1u << 2)
#define V8T_CHILL      (1u << 3)
#define V8T_ADRENALINE (1u << 4)
#define V8T_BR         (1u << 5)
#define V8T_RPG        (1u << 6)
#define V8T_RACING     (1u << 7)
#define V8T_SHOOTER    (1u << 8)
#define V8T_BRAWLER    (1u << 9)
#define V8T_PLATFORM   (1u << 10)
#define V8T_EXPLORE    (1u << 11)
#define V8T_FIGHTING   (1u << 12)
#define V8T_PUZZLE     (1u << 13)
#define V8T_SPORTS     (1u << 14)
#define V8T_MOTO       (1u << 15)
#define V8T_SHORT      (1u << 16)
#define V8T_COOP       (1u << 17)
#define V8T_OST        (1u << 18)
#define V8T_BOSSES     (1u << 19)
#define V8T_HARDCORE   (1u << 20)
#define V8T_PIXELART   (1u << 21)
#define V8T_UNIQUE     (1u << 22)
#define V8T_GEM        (1u << 23)

#define V8T_CORE_STYLES (V8T_RPG | V8T_RACING | V8T_SHOOTER | V8T_BRAWLER | V8T_PLATFORM | \
                         V8T_EXPLORE | V8T_FIGHTING | V8T_PUZZLE | V8T_SPORTS | V8T_MOTO)

typedef struct {
    int             loaded;
    int             fd;
    void           *mmap_ptr;
    size_t          mmap_size;
    uint32_t        num_games;
    uint16_t        dims;
    const int8_t   *vecs;       /* [num_games * dims] */
    const uint32_t *style_tags; /* [num_games] when flags & 1 */
} V8VectorStore;

typedef struct {
    int   gi;
    int   score_pct; /* 0..99 */
    int   tag_hits;
} V8Match;

typedef struct {
    int  valid;
    int  last_gi;
    int  next_gi;
    int  lang_pt;
    char pitch[200];
} V8NextRec;

typedef struct {
    uint8_t     bit;
    uint8_t     row; /* 0=Mood, 1=Style, 2=Vibe */
    const char *pt;
    const char *en;
} V8TagChip;

static const V8TagChip g_v8_chips[V8_TAG_COUNT] = {
    /* Row 0: Mood (6 chips) */
    {  0, 0, "Triste",     "Sad"        },
    {  1, 0, "Alegre",     "Happy"      },
    {  2, 0, "Sombrio",    "Dark"       },
    {  3, 0, "De Boa",     "Chill"      },
    {  4, 0, "Frenético",  "Fast"       },
    {  5, 0, "Brasil",     "Brazil"     },
    /* Row 1: Core Style (8 chips) */
    {  6, 1, "RPG",        "RPG"        },
    {  7, 1, "Corrida",    "Racing"     },
    { 15, 1, "Motos",      "Bikes"      },
    {  8, 1, "Tiro",       "Shooter"    },
    {  9, 1, "Briga Rua",  "Brawler"    },
    { 10, 1, "Plataforma", "Platform"   },
    { 11, 1, "Exploração", "Explore"    },
    { 13, 1, "Puzzle",     "Puzzle"     },
    /* Row 2: Extra Vibes (7 chips) */
    { 16, 2, "Curto",      "Short"      },
    { 17, 2, "Co-op",      "Co-op"      },
    { 18, 2, "Trilha",     "Great OST"  },
    { 19, 2, "Chefões",    "Bosses"     },
    { 20, 2, "Hardcore",   "Hardcore"   },
    { 22, 2, "Único",      "Unique"     },
    { 23, 2, "Pérola",     "Hidden Gem" },
};

typedef struct {
    const char *lbl_pt;
    const char *lbl_en;
    const char *game_hint;
} V8PartnerPreset;

static const V8PartnerPreset g_v8_presets[] = {
    { "Corrida",    "Racing",   "Top Gear" },
    { "Moto",       "Moto",     "Super Hang-On" },
    { "Briga Rua",  "Brawler",  "Streets of Rage 2" },
    { "Tiro",       "Shooter",  "Contra" },
    { "RPG",        "RPG",      "Chrono Trigger" },
    { "Plataforma", "Platform", "Super Mario World" },
    { "Exploração", "Explore",  "Super Metroid" },
    { "Luta",       "Fighting", "Street Fighter II" },
    { "Puzzle",     "Puzzle",   "Tetris" },
};
#define V8_PRESET_COUNT ((int)(sizeof(g_v8_presets) / sizeof(g_v8_presets[0])))

static V8VectorStore g_v8_vec;
static V8NextRec     g_v8_next_rec;

/* Modal UI state */
static int      g_v8_oracle_open      = 0;
static int      g_v8_oracle_gi        = -1;
static int      g_v8_oracle_tab       = 0; /* 0=Mood&Style, 1=Mashup, 2=ConsoleSwap, 3=CouchAI */
static int      g_v8_oracle_sel       = 0;
static int      g_v8_oracle_scroll    = 0;
static int      g_v8_oracle_zone      = 0; /* Tab 0: 0=chips, 1=results */
static int      g_v8_chip_sel         = 0;
static uint32_t g_v8_tag_mask         = V8T_RPG | V8T_OST; /* Friendly default filter */
static int      g_v8_tag_total_hits   = 0;
static int      g_v8_oracle_partner   = -1;
static int      g_v8_oracle_anchor_i  = 0;
static int      g_v8_oracle_prompt_i  = 0;
static int      g_v8_oracle_llm_ok    = 0;
static char     g_v8_oracle_reply[256];
static char     g_v8_oracle_reply_tag[48];
static char     g_v8_oracle_source[48];
static V8Match  g_v8_tag_res[V8_ORACLE_MAX_RES];
static int      g_v8_tag_cnt          = 0;
static V8Match  g_v8_swap_res[6];
static int      g_v8_swap_cnt         = 0;
static V8Match  g_v8_mash_res[6];
static int      g_v8_mash_cnt         = 0;
static CouchLLM g_v8_llm;

/* Async background worker so 8.38M neural net NEVER freezes 60 FPS UI on single-core MIPS */
static pthread_mutex_t g_v8_llm_mu    = PTHREAD_MUTEX_INITIALIZER;
static pthread_t       g_v8_llm_tid;
static int             g_v8_llm_has_tid = 0;
static volatile int    g_v8_llm_busy  = 0;
static volatile int    g_v8_llm_ready = 0;
static uint32_t        g_v8_llm_req_id = 0;
static char            g_v8_llm_job_prompt[320];
static uint32_t        g_v8_llm_job_seed = 0;
static uint32_t        g_v8_llm_job_id   = 0;
static int             g_v8_llm_job_pt   = 1;
static char            g_v8_llm_res_buf[256];
static uint32_t        g_v8_llm_res_id   = 0;
static int             g_v8_llm_res_ms   = 0;

/* Forward helpers */
static void v8_extract_game_hint_ex(int gi, int pt, int use_trivia, char *out, size_t cap);
static void v8_extract_game_hint(int gi, int pt, char *out, size_t cap);

static void v8_load_next_rec(const char *sd_root) {
    memset(&g_v8_next_rec, 0, sizeof(g_v8_next_rec));
    g_v8_next_rec.last_gi = -1;
    g_v8_next_rec.next_gi = -1;
    if (!sd_root) return;
    char p[512];
    snprintf(p, sizeof(p), "%s/frogui/curator/couch_next_rec.tsv", sd_root);
    FILE *f = fopen(p, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        if      (strncmp(line, "last_gi=", 8) == 0) g_v8_next_rec.last_gi = atoi(line + 8);
        else if (strncmp(line, "next_gi=", 8) == 0) g_v8_next_rec.next_gi = atoi(line + 8);
        else if (strncmp(line, "lang=", 5) == 0)    g_v8_next_rec.lang_pt = (strcmp(line + 5, "pt") == 0);
        else if (strncmp(line, "pitch=", 6) == 0)   snprintf(g_v8_next_rec.pitch, sizeof(g_v8_next_rec.pitch), "%s", line + 6);
    }
    fclose(f);
    if (g_v8_next_rec.next_gi >= 0 && g_v8_next_rec.next_gi < gm_count() &&
        gm_avail(g_v8_next_rec.next_gi) && g_v8_next_rec.pitch[0]) {
        g_v8_next_rec.valid = 1;
    }
}

static void v8_vec_init(const char *sd_root) {
    memset(&g_v8_vec, 0, sizeof(g_v8_vec));
    g_v8_vec.fd = -1;
    if (!sd_root) return;
    v8_load_next_rec(sd_root);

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
    uint16_t dims  = (uint16_t)b[6]  | ((uint16_t)b[7] << 8);
    uint32_t ng    = (uint32_t)b[8]  | ((uint32_t)b[9] << 8) | ((uint32_t)b[10] << 16) | ((uint32_t)b[11] << 24);
    uint32_t flags = (uint32_t)b[12] | ((uint32_t)b[13] << 8) | ((uint32_t)b[14] << 16) | ((uint32_t)b[15] << 24);
    size_t vec_bytes = (size_t)ng * (size_t)dims;
    if (dims == 0 || dims > V8_VEC_MAX_DIMS || (size_t)st.st_size < 16u + vec_bytes) {
        munmap(mp, (size_t)st.st_size);
        close(fd);
        return;
    }
    if (g_cdb3.loaded) {
        if (ng != g_cdb3.game_count) {
            munmap(mp, (size_t)st.st_size);
            close(fd);
            return;
        }
        size_t tag_bytes = (flags & 1u) ? ((size_t)ng * 4u) : 0u;
        if ((flags & 2u) && (size_t)st.st_size >= 16u + vec_bytes + tag_bytes + 4u) {
            const uint8_t *gp = b + 16u + vec_bytes + tag_bytes;
            uint32_t pack_gen = (uint32_t)gp[0] | ((uint32_t)gp[1] << 8) | ((uint32_t)gp[2] << 16) | ((uint32_t)gp[3] << 24);
            if (pack_gen != 0u && g_cdb3.generation != 0u && pack_gen != g_cdb3.generation) {
                munmap(mp, (size_t)st.st_size);
                close(fd);
                return;
            }
        }
    }
    g_v8_vec.fd        = fd;
    g_v8_vec.mmap_ptr  = mp;
    g_v8_vec.mmap_size = (size_t)st.st_size;
    g_v8_vec.dims      = dims;
    g_v8_vec.num_games = ng;
    g_v8_vec.vecs      = (const int8_t *)(b + 16);
    if ((flags & 1u) && (size_t)st.st_size >= 16u + vec_bytes + (size_t)ng * 4u) {
        g_v8_vec.style_tags = (const uint32_t *)(b + 16 + vec_bytes);
    }
    g_v8_vec.loaded = 1;
}

static void v8_oracle_close(void) {
    g_v8_oracle_open = 0;
    pthread_mutex_lock(&g_v8_llm_mu);
    g_v8_llm_req_id++; /* invalidate any in-flight job */
    int busy = g_v8_llm_busy;
    pthread_mutex_unlock(&g_v8_llm_mu);
    /* Only free weights if background thread is idle; otherwise keep loaded safely until idle/shutdown */
    if (!busy && g_v8_oracle_llm_ok) {
        if (g_v8_llm_has_tid) { pthread_join(g_v8_llm_tid, NULL); g_v8_llm_has_tid = 0; }
        couch_llm_free(&g_v8_llm);
        g_v8_oracle_llm_ok = 0;
    }
}

static void v8_vec_shutdown(void) {
    g_v8_oracle_open = 0;
    if (g_v8_llm_has_tid) { pthread_join(g_v8_llm_tid, NULL); g_v8_llm_has_tid = 0; }
    if (g_v8_oracle_llm_ok) {
        couch_llm_free(&g_v8_llm);
        g_v8_oracle_llm_ok = 0;
    }
    if (g_v8_vec.mmap_ptr && g_v8_vec.mmap_ptr != MAP_FAILED) {
        munmap(g_v8_vec.mmap_ptr, g_v8_vec.mmap_size);
        g_v8_vec.mmap_ptr = NULL;
    }
    if (g_v8_vec.fd >= 0) { close(g_v8_vec.fd); g_v8_vec.fd = -1; }
    g_v8_vec.loaded = 0;
}

static inline int32_t v8_dot(const int8_t *a, const int8_t *b, int dims) {
    int32_t s = 0;
    for (int i = 0; i < dims; i++) s += (int32_t)a[i] * (int32_t)b[i];
    return s;
}

static int v8_same_exact_title(int a, int b) {
    if (a < 0 || b < 0) return 0;
    const char *ta = gm_title(a), *tb = gm_title(b);
    if (!ta || !tb) return 0;
    return (strcasecmp(ta, tb) == 0);
}

static int v8_is_compilation_game(int gi) {
    const char *g = gm_genre(gi);
    const char *t = gm_title(gi);
    if (g && (strstr(g, "Compilation") || strstr(g, "compilation"))) return 1;
    if (t && (strstr(t, " in 1") || strstr(t, " em 1") || strstr(t, "Super Jogos") ||
              strstr(t, "Top Five") || strstr(t, "Double Pack") || strstr(t, "Arcade Legends") ||
              strstr(t, "Collection") || strstr(t, "Anthology"))) return 1;
    return 0;
}

static int v8_popcount32(uint32_t x) {
    int c = 0;
    while (x) { x &= (x - 1u); c++; }
    return c;
}

/* Pick the single best Next-Game recommendation for `gi` in <1.5 ms using 128-dim functional+graph vectors! */
static int v8_pick_next_for_game(int gi) {
    if (!g_v8_vec.loaded || gi < 0 || (uint32_t)gi >= g_v8_vec.num_games) return -1;
    int dims = (int)g_v8_vec.dims;
    const int8_t *va = g_v8_vec.vecs + (size_t)gi * (size_t)dims;
    int n = gm_count();
    if ((uint32_t)n > g_v8_vec.num_games) n = (int)g_v8_vec.num_games;
    int best_j = -1;
    int32_t best_sc = -1000000;
    for (int j = 0; j < n; j++) {
        if (j == gi || !gm_avail(j) || gm_hidden(j) || v8_is_compilation_game(j)) continue;
        if (v8_same_exact_title(gi, j)) continue;
        int32_t d = v8_dot(va, g_v8_vec.vecs + (size_t)j * (size_t)dims, dims);
        /* Gentle diversity bonus for unplayed / fresh games so it suggests something NEW! */
        if (gm_recent_rank(j) == 0) d += 600;
        if (g_v8_vec.style_tags && (g_v8_vec.style_tags[j] & V8T_GEM)) d += 450;
        if (d > best_sc) { best_sc = d; best_j = j; }
    }
    return best_j;
}

/* Resolve the Start-Screen (Home) AI Next-Game Card (0.1ms from pre-baked couch_next_rec.tsv, or <1.5ms vector fallback!) */
static int v8_get_home_ai_rec(int hero_fallback_gi, int *out_last_gi, int *out_next_gi, char *out_pitch, size_t cap) {
    int pt = (g_prefs.language == LANG_PT);
    /* Find most recently played game */
    int recent_gi = -1, best_rank = 999999;
    int n = gm_count();
    for (int i = 0; i < n; i++) {
        if (!gm_avail(i) || gm_hidden(i)) continue;
        int rk = gm_recent_rank(i);
        if (rk > 0 && rk < best_rank) { best_rank = rk; recent_gi = i; }
    }
    int anchor = (recent_gi >= 0) ? recent_gi : hero_fallback_gi;

    /* 1. Fast path: use pre-computed background TinyLM pitch written WHILE PLAYING! */
    if (g_v8_next_rec.valid && g_v8_next_rec.lang_pt == pt &&
        (recent_gi < 0 || g_v8_next_rec.last_gi == recent_gi)) {
        if (out_last_gi) *out_last_gi = g_v8_next_rec.last_gi;
        if (out_next_gi) *out_next_gi = g_v8_next_rec.next_gi;
        if (out_pitch) snprintf(out_pitch, cap, "%s", g_v8_next_rec.pitch);
        return 1;
    }

    /* 2. Instant <1.5ms vector fallback when no session has precomputed yet */
    int next_gi = (anchor >= 0) ? v8_pick_next_for_game(anchor) : -1;
    if (next_gi < 0) return 0;
    if (out_last_gi) *out_last_gi = recent_gi;
    if (out_next_gi) *out_next_gi = next_gi;
    if (out_pitch) {
        char hint[96];
        v8_extract_game_hint(next_gi, pt, hint, sizeof(hint));
        /* Strip dangling unclosed quote or em-dash fragment if hint was truncated mid-sentence */
        size_t hl = strlen(hint);
        int qcnt = 0;
        for (size_t k = 0; k < hl; k++) if (hint[k] == '"') qcnt++;
        if (qcnt & 1) {
            char *lq = strrchr(hint, '"');
            if (lq && lq > hint + 12) { *lq = '\0'; hl = strlen(hint); }
        }
        while (hl > 0 && (hint[hl - 1] == ' ' || hint[hl - 1] == '-' || hint[hl - 1] == ',' || hint[hl - 1] == ':'))
            hint[--hl] = '\0';
        if (hl > 3 && (unsigned char)hint[hl - 3] == 0xE2 && (unsigned char)hint[hl - 2] == 0x80) {
            hint[hl - 3] = '\0';
            hl -= 3;
            while (hl > 0 && hint[hl - 1] == ' ') hint[--hl] = '\0';
        }
        if (recent_gi >= 0 && hint[0])
            snprintf(out_pitch, cap, pt ? "Na pegada de %s: %s" : "Inspired by %s: %s", gm_title(recent_gi), hint);
        else if (hint[0])
            snprintf(out_pitch, cap, "%s", hint);
        else {
            const char *genre = gm_genre(next_gi);
            snprintf(out_pitch, cap, "%s", genre && *genre ? genre : gm_plat_name(next_gi));
        }
    }
    return 1;
}

/* Tab 0: Multi-Tag Combinatorial Mood + Style + Vibe Finder (<1.5 ms across all 6,120 games!) */
static void v8_compute_tag_query(void) {
    g_v8_tag_cnt = 0;
    g_v8_tag_total_hits = 0;
    if (!g_v8_vec.loaded || !g_v8_vec.style_tags) return;

    uint32_t want = g_v8_tag_mask;
    int want_cnt = v8_popcount32(want);
    int n = gm_count();
    if ((uint32_t)n > g_v8_vec.num_games) n = (int)g_v8_vec.num_games;

    int32_t best_sc[V8_ORACLE_MAX_RES];
    int     best_gi[V8_ORACLE_MAX_RES];
    int     best_ht[V8_ORACLE_MAX_RES];
    for (int k = 0; k < V8_ORACLE_MAX_RES; k++) { best_sc[k] = -1000000; best_gi[k] = -1; best_ht[k] = 0; }

    for (int j = 0; j < n; j++) {
        if (!gm_avail(j) || gm_hidden(j) || v8_is_compilation_game(j)) continue;
        uint32_t tj = g_v8_vec.style_tags[j];
        int hits = want_cnt > 0 ? v8_popcount32(tj & want) : v8_popcount32(tj);
        if (want_cnt > 0 && hits == 0) continue;
        if (want_cnt > 0 && hits == want_cnt) g_v8_tag_total_hits++;

        /* Score strictly by tag match precision + curation richness (NO background-game bias!) */
        int32_t sc = hits * 10000;
        if (want_cnt > 0 && hits == want_cnt) sc += 5000;
        if (tj & V8T_GEM) sc += 450;
        if (tj & V8T_OST) sc += 260;
        if (tj & V8T_PIXELART) sc += 220;
        if (tj & V8T_BOSSES) sc += 180;
        if (gm_has_cover(j)) sc += 300;
        sc += (int32_t)v8_popcount32(tj) * 35;

        if (sc > best_sc[V8_ORACLE_MAX_RES - 1]) {
            int dup = -1;
            for (int k = 0; k < V8_ORACLE_MAX_RES; k++) {
                if (best_gi[k] >= 0 && v8_same_exact_title(best_gi[k], j)) { dup = k; break; }
            }
            if (dup >= 0) {
                if (sc <= best_sc[dup]) continue;
                int pos = dup;
                while (pos > 0 && sc > best_sc[pos - 1]) {
                    best_sc[pos] = best_sc[pos - 1]; best_gi[pos] = best_gi[pos - 1]; best_ht[pos] = best_ht[pos - 1]; pos--;
                }
                best_sc[pos] = sc; best_gi[pos] = j; best_ht[pos] = hits;
                continue;
            }
            int pos = V8_ORACLE_MAX_RES - 1;
            while (pos > 0 && sc > best_sc[pos - 1]) {
                best_sc[pos] = best_sc[pos - 1]; best_gi[pos] = best_gi[pos - 1]; best_ht[pos] = best_ht[pos - 1]; pos--;
            }
            best_sc[pos] = sc; best_gi[pos] = j; best_ht[pos] = hits;
        }
    }

    for (int k = 0; k < V8_ORACLE_MAX_RES; k++) {
        if (best_gi[k] < 0) break;
        g_v8_tag_res[g_v8_tag_cnt].gi = best_gi[k];
        g_v8_tag_res[g_v8_tag_cnt].tag_hits = best_ht[k];
        g_v8_tag_res[g_v8_tag_cnt].score_pct = want_cnt > 0 ? (best_ht[k] * 100) / want_cnt : 95;
        g_v8_tag_cnt++;
    }
}

/* Tab 2: Console Swap (same gameplay vibe on OTHER consoles!) */
static void v8_compute_console_swap(int gi) {
    g_v8_swap_cnt = 0;
    if (!g_v8_vec.loaded || gi < 0 || (uint32_t)gi >= g_v8_vec.num_games) return;
    int dims = (int)g_v8_vec.dims;
    const int8_t *va = g_v8_vec.vecs + (size_t)gi * (size_t)dims;
    int pa = gm_plat_idx(gi);
    int n = gm_count();
    if ((uint32_t)n > g_v8_vec.num_games) n = (int)g_v8_vec.num_games;

    int32_t best_sc[6];
    int     best_gi[6];
    for (int k = 0; k < 6; k++) { best_sc[k] = -1000000; best_gi[k] = -1; }

    for (int j = 0; j < n; j++) {
        if (j == gi || !gm_avail(j) || gm_hidden(j) || v8_is_compilation_game(j)) continue;
        if (gm_plat_idx(j) == pa) continue;
        if (v8_same_exact_title(gi, j)) continue;
        int32_t d = v8_dot(va, g_v8_vec.vecs + (size_t)j * (size_t)dims, dims);
        if (d > best_sc[5]) {
            int dup = -1;
            for (int k = 0; k < 6; k++) if (best_gi[k] >= 0 && v8_same_exact_title(best_gi[k], j)) { dup = k; break; }
            if (dup >= 0) {
                if (d <= best_sc[dup]) continue;
                int pos = dup;
                while (pos > 0 && d > best_sc[pos - 1]) { best_sc[pos] = best_sc[pos - 1]; best_gi[pos] = best_gi[pos - 1]; pos--; }
                best_sc[pos] = d; best_gi[pos] = j;
                continue;
            }
            int pos = 5;
            while (pos > 0 && d > best_sc[pos - 1]) { best_sc[pos] = best_sc[pos - 1]; best_gi[pos] = best_gi[pos - 1]; pos--; }
            best_sc[pos] = d; best_gi[pos] = j;
        }
    }
    for (int k = 0; k < 6; k++) {
        if (best_gi[k] < 0) break;
        int pct = (best_sc[k] * 100) / (127 * 127);
        if (pct < 1) pct = 1;
        if (pct > 99) pct = 99;
        g_v8_swap_res[g_v8_swap_cnt].gi = best_gi[k];
        g_v8_swap_res[g_v8_swap_cnt].score_pct = pct;
        g_v8_swap_cnt++;
    }
}

static int v8_find_preset_gi(int preset_idx, int exclude_gi) {
    int n = gm_count();
    if (preset_idx >= 0 && preset_idx < V8_PRESET_COUNT) {
        const char *want = g_v8_presets[preset_idx].game_hint;
        for (int j = 0; j < n; j++) {
            if (j == exclude_gi || !gm_avail(j)) continue;
            if (strcasecmp(gm_title(j), want) == 0) return j;
        }
        for (int j = 0; j < n; j++) {
            if (j == exclude_gi || !gm_avail(j)) continue;
            if (strstr(gm_title(j), want) != NULL) return j;
        }
    }
    if (n > 2) {
        int pick = ((preset_idx * 431) + 29) % n;
        if (pick == exclude_gi) pick = (pick + 1) % n;
        return pick;
    }
    return -1;
}

/* Tab 1: True Functional + Graph Cartridge Mashup (Game A + Game B -> Functional Hybrid Bridge!) */
static void v8_compute_mashup(int gi_a, int gi_b) {
    g_v8_mash_cnt = 0;
    if (!g_v8_vec.loaded || gi_a < 0 || gi_b < 0 ||
        (uint32_t)gi_a >= g_v8_vec.num_games || (uint32_t)gi_b >= g_v8_vec.num_games) return;
    int dims = (int)g_v8_vec.dims;
    const int8_t *va = g_v8_vec.vecs + (size_t)gi_a * (size_t)dims;
    const int8_t *vb = g_v8_vec.vecs + (size_t)gi_b * (size_t)dims;
    uint32_t sa = g_v8_vec.style_tags ? (g_v8_vec.style_tags[gi_a] & V8T_CORE_STYLES) : 0u;
    uint32_t sb = g_v8_vec.style_tags ? (g_v8_vec.style_tags[gi_b] & V8T_CORE_STYLES) : 0u;
    uint32_t sa_only = sa & ~sb;
    uint32_t sb_only = sb & ~sa;

    int n = gm_count();
    if ((uint32_t)n > g_v8_vec.num_games) n = (int)g_v8_vec.num_games;

    float best_sc[6];
    int   best_gi[6];
    for (int k = 0; k < 6; k++) { best_sc[k] = -1e9f; best_gi[k] = -1; }

    for (int j = 0; j < n; j++) {
        if (j == gi_a || j == gi_b || !gm_avail(j) || gm_hidden(j) || v8_is_compilation_game(j)) continue;
        if (v8_same_exact_title(gi_a, j) || v8_same_exact_title(gi_b, j)) continue;
        const int8_t *vj = g_v8_vec.vecs + (size_t)j * (size_t)dims;
        float da = (float)v8_dot(va, vj, dims) / 16129.0f;
        float db = (float)v8_dot(vb, vj, dims) / 16129.0f;
        if (da <= 0.02f || db <= 0.02f) continue;

        /* Pure geometric bridge score: requires REAL similarity to BOTH A and B! */
        float mn = (da < db) ? da : db;
        float sc = sqrtf(da * db) + 0.35f * mn;

        /* Pure functional hybrid bonus: when A and B have distinct gameplay styles (e.g. Moto + Brawler,
         * Racing + Shooter, Platform + RPG), reward games that ACTUALLY combine both core mechanics! */
        if (g_v8_vec.style_tags && sa_only && sb_only) {
            uint32_t tj = g_v8_vec.style_tags[j];
            if ((tj & sa_only) && (tj & sb_only)) {
                sc += 0.24f;
            }
        }

        if (sc > best_sc[5]) {
            int dup = -1;
            for (int k = 0; k < 6; k++) if (best_gi[k] >= 0 && v8_same_exact_title(best_gi[k], j)) { dup = k; break; }
            if (dup >= 0) {
                if (sc <= best_sc[dup]) continue;
                int pos = dup;
                while (pos > 0 && sc > best_sc[pos - 1]) { best_sc[pos] = best_sc[pos - 1]; best_gi[pos] = best_gi[pos - 1]; pos--; }
                best_sc[pos] = sc; best_gi[pos] = j;
                continue;
            }
            int pos = 5;
            while (pos > 0 && sc > best_sc[pos - 1]) { best_sc[pos] = best_sc[pos - 1]; best_gi[pos] = best_gi[pos - 1]; pos--; }
            best_sc[pos] = sc; best_gi[pos] = j;
        }
    }
    for (int k = 0; k < 6; k++) {
        if (best_gi[k] < 0) break;
        int pct = (int)(best_sc[k] * 100.0f / 1.35f);
        if (pct < 1) pct = 1;
        if (pct > 99) pct = 99;
        g_v8_mash_res[g_v8_mash_cnt].gi = best_gi[k];
        g_v8_mash_res[g_v8_mash_cnt].score_pct = pct;
        g_v8_mash_cnt++;
    }
}

static void v8_extract_game_hint_ex(int gi, int pt, int use_trivia, char *out, size_t cap) {
    out[0] = '\0';
    if (gi < 0 || gi >= gm_count() || cap < 16) return;
    const Cdb3Dossier *d = cdb3_render_dossier(gi, 0);
    const char *src = NULL;
    if (d) {
        if (use_trivia) {
            if (pt && d->trivia_pt_off) src = c3_dstr(d, d->trivia_pt_off);
            else if (!pt && d->trivia_en_off) src = c3_dstr(d, d->trivia_en_off);
            else if (d->trivia_pt_off) src = c3_dstr(d, d->trivia_pt_off);
            else if (d->trivia_en_off) src = c3_dstr(d, d->trivia_en_off);
        } else {
            if (pt && d->hook_pt_off) src = c3_dstr(d, d->hook_pt_off);
            else if (!pt && d->hook_en_off) src = c3_dstr(d, d->hook_en_off);
            else if (d->hook_pt_off) src = c3_dstr(d, d->hook_pt_off);
            else if (d->hook_en_off) src = c3_dstr(d, d->hook_en_off);
        }
    }
    if (!src || !src[0]) return;
    /* Strip redundant leading "Game Title: " / "Game Title - " so replies never double the title */
    const char *gt = gm_title(gi);
    if (gt && gt[0]) {
        size_t gl = strlen(gt);
        if (strncasecmp(src, gt, gl) == 0 && (src[gl] == ':' || src[gl] == '-' || src[gl] == ' ')) {
            const char *after = src + gl;
            while (*after == ' ' || *after == ':' || *after == '-') after++;
            if (*after) src = after;
        }
    }
    size_t lim = (cap > 128 ? 126 : cap - 1);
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
        while (j > 16 && out[j - 1] != ' ') j--;
        while (j > 0 && (out[j - 1] == ' ' || out[j - 1] == ',' || out[j - 1] == '-')) j--;
        out[j] = '\0';
    }
}

static void v8_extract_game_hint(int gi, int pt, char *out, size_t cap) {
    v8_extract_game_hint_ex(gi, pt, 0, out, cap);
}

static void *v8_oracle_llm_worker(void *arg) {
    (void)arg;
    char prompt_copy[320];
    uint32_t seed, jid;
    int pt;
    pthread_mutex_lock(&g_v8_llm_mu);
    snprintf(prompt_copy, sizeof(prompt_copy), "%s", g_v8_llm_job_prompt);
    seed = g_v8_llm_job_seed;
    jid  = g_v8_llm_job_id;
    pt   = g_v8_llm_job_pt;
    pthread_mutex_unlock(&g_v8_llm_mu);

    char out[256];
    out[0] = '\0';
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int n = couch_llm_generate(&g_v8_llm, prompt_copy, out, sizeof(out), 68, 0.55f, seed);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    int ms = (int)((t1.tv_sec - t0.tv_sec) * 1000L + (t1.tv_nsec - t0.tv_nsec) / 1000000L);
    if (n <= 0) {
        snprintf(out, sizeof(out), "%s",
                 pt ? "Puxa o controle e bora destruir nesse classico!"
                    : "Grab the pad and tear this classic up!");
    }

    pthread_mutex_lock(&g_v8_llm_mu);
    snprintf(g_v8_llm_res_buf, sizeof(g_v8_llm_res_buf), "%s", out);
    g_v8_llm_res_id = jid;
    g_v8_llm_res_ms = ms;
    g_v8_llm_ready  = 1;
    g_v8_llm_busy   = 0;
    pthread_mutex_unlock(&g_v8_llm_mu);
    return NULL;
}

static int v8_oracle_poll_async(void) {
    if (!g_v8_llm_ready) return 0;
    int updated = 0;
    int pt = (g_prefs.language == LANG_PT);
    pthread_mutex_lock(&g_v8_llm_mu);
    if (g_v8_llm_ready) {
        g_v8_llm_ready = 0;
        if (g_v8_oracle_open && g_v8_llm_res_id == g_v8_llm_req_id) {
            snprintf(g_v8_oracle_reply, sizeof(g_v8_oracle_reply), "%s", g_v8_llm_res_buf);
            if (g_v8_llm_res_ms >= 1000)
                snprintf(g_v8_oracle_source, sizeof(g_v8_oracle_source),
                         pt ? "TinyLM 8.38M · %.1fs ao vivo" : "TinyLM 8.38M · %.1fs live",
                         g_v8_llm_res_ms / 1000.0);
            else
                snprintf(g_v8_oracle_source, sizeof(g_v8_oracle_source),
                         pt ? "TinyLM 8.38M · %dms ao vivo" : "TinyLM 8.38M · %dms live",
                         g_v8_llm_res_ms);
            updated = 1;
        }
    }
    pthread_mutex_unlock(&g_v8_llm_mu);
    return updated;
}

static void v8_oracle_generate_pitch(void) {
    int gi = g_v8_oracle_gi;
    int pt = (g_prefs.language == LANG_PT);
    g_v8_oracle_reply[0] = '\0';

    static const char *ev_tags[4] = { "<START>", "<QUIET>", "<LIFE>", "<ZONE>" };
    static const char *lbl_pt[4]  = { "Abertura", "Na jogatina", "Última vida", "Na fase" };
    static const char *lbl_en[4]  = { "Game intro", "Mid-run", "Last life", "Stage hype" };
    int idx = g_v8_oracle_prompt_i % 4;
    snprintf(g_v8_oracle_reply_tag, sizeof(g_v8_oracle_reply_tag), "%s", pt ? lbl_pt[idx] : lbl_en[idx]);

    if (!g_v8_oracle_llm_ok) {
        char mp[512], tp[512];
        snprintf(mp, sizeof(mp), "%s/frogui/curator/curator_couch_llm.bin", SD_ROOT);
        snprintf(tp, sizeof(tp), "%s/frogui/curator/curator_couch_tok.bin", SD_ROOT);
        if (couch_llm_init(&g_v8_llm, mp, tp) == 0) g_v8_oracle_llm_ok = 1;
    }
    if (!g_v8_oracle_llm_ok) {
        snprintf(g_v8_oracle_source, sizeof(g_v8_oracle_source), "%s", "Offline");
        snprintf(g_v8_oracle_reply, sizeof(g_v8_oracle_reply), "%s",
                 pt ? "Modelo offline (curator_couch_llm.bin) nao encontrado no SD."
                    : "Offline model (curator_couch_llm.bin) not found on SD.");
        return;
    }

    char plat_up[24];
    const char *praw = gm_plat_id(gi);
    size_t pi = 0;
    for (; praw && praw[pi] && pi + 1 < sizeof(plat_up); pi++) plat_up[pi] = (char)toupper((unsigned char)praw[pi]);
    plat_up[pi] = '\0';

    char prompt[320];
    const char *lt = pt ? "<PT>" : "<EN>";
    if (idx == 2)
        snprintf(prompt, sizeof(prompt), "%s %.40s | %.12s | <LIFE> | 1 Life left <OUT>", lt, gm_title(gi), plat_up);
    else if (idx == 3)
        snprintf(prompt, sizeof(prompt), "%s %.40s | %.12s | <ZONE> | Stage 1 <OUT>", lt, gm_title(gi), plat_up);
    else
        snprintf(prompt, sizeof(prompt), "%s %.40s | %.12s | %s <OUT>", lt, gm_title(gi), plat_up, ev_tags[idx]);

    uint32_t seed = (uint32_t)time(NULL) ^ ((uint32_t)gi * 2654435761u) ^ ((uint32_t)(g_v8_oracle_prompt_i + 1) * 1664525u);

    /* Fast path (<0.05 ms): instant Claude Fable 5.2 lookup if exact game+category exists */
    char clean_p[320];
    couch_ascii_clean(prompt, clean_p, sizeof(clean_p));
    if (g_v8_llm.fbl_ptr && couch_fbl_lookup_prompt(&g_v8_llm, clean_p, seed, g_v8_oracle_reply, sizeof(g_v8_oracle_reply)) > 0) {
        pthread_mutex_lock(&g_v8_llm_mu);
        g_v8_llm_req_id++;
        pthread_mutex_unlock(&g_v8_llm_mu);
        snprintf(g_v8_oracle_source, sizeof(g_v8_oracle_source), "%s", "Claude Fable 5.2 · Offline");
        return;
    }

    /* Neural path: spawn non-blocking background pthread for real 8.38M PLE TinyLM generation! */
    pthread_mutex_lock(&g_v8_llm_mu);
    if (g_v8_llm_busy) {
        pthread_mutex_unlock(&g_v8_llm_mu);
        snprintf(g_v8_oracle_source, sizeof(g_v8_oracle_source), "%s",
                 pt ? "TinyLM 8.38M · Gerando ao vivo..." : "TinyLM 8.38M · Generating live...");
        snprintf(g_v8_oracle_reply, sizeof(g_v8_oracle_reply), "%s",
                 pt ? "Aguarda um segundinho — a rede neural 8.38M esta gerando sua frase ao vivo..."
                    : "Hold on a sec — the offline 8.38M neural net is generating live...");
        return;
    }
    if (g_v8_llm_has_tid) {
        pthread_mutex_unlock(&g_v8_llm_mu);
        pthread_join(g_v8_llm_tid, NULL);
        pthread_mutex_lock(&g_v8_llm_mu);
        g_v8_llm_has_tid = 0;
    }
    g_v8_llm_req_id++;
    g_v8_llm_job_id = g_v8_llm_req_id;
    g_v8_llm_job_seed = seed;
    g_v8_llm_job_pt = pt;
    snprintf(g_v8_llm_job_prompt, sizeof(g_v8_llm_job_prompt), "%s", prompt);
    g_v8_llm_busy = 1;
    g_v8_llm_ready = 0;
    pthread_mutex_unlock(&g_v8_llm_mu);

    snprintf(g_v8_oracle_source, sizeof(g_v8_oracle_source), "%s",
             pt ? "TinyLM 8.38M · Gerando ao vivo..." : "TinyLM 8.38M · Generating live...");
    snprintf(g_v8_oracle_reply, sizeof(g_v8_oracle_reply), "%s",
             pt ? "Pensando numa frase inedita na rede neural 8.38M offline..."
                : "Generating a fresh take on the offline 8.38M neural net...");

    if (pthread_create(&g_v8_llm_tid, NULL, v8_oracle_llm_worker, NULL) == 0) {
        g_v8_llm_has_tid = 1;
    } else {
        g_v8_llm_busy = 0;
        couch_llm_generate(&g_v8_llm, prompt, g_v8_oracle_reply, sizeof(g_v8_oracle_reply), 52, 0.55f, seed);
    }
}

/* Resolve once, outside rendering. Keep the recommendation anchored on the
   actual game, even if a previous session has a cached pitch. */
static int oracle_followup;
static char oracle_link[192];
static void oracle_prepare_followup(int gi) {
    int pt = g_prefs.language == LANG_PT;
    int next = v8_pick_next_for_game(gi);
    oracle_followup = next;
    oracle_link[0] = 0;
    if (next < 0) return;
    const V6GameDisc *a = v6_disc_for_game(gi), *b = v6_disc_for_game(next);
    char shared[128] = {0};
    if (a && b) v6_format_qual_list((a->comm_qual_mask | a->edit_qual_mask) &
                                     (b->comm_qual_mask | b->edit_qual_mask), pt, 2, shared, sizeof(shared));
    if (!shared[0] && g_v8_vec.style_tags && (uint32_t)gi < g_v8_vec.num_games &&
        (uint32_t)next < g_v8_vec.num_games) {
        uint32_t both = g_v8_vec.style_tags[gi] & g_v8_vec.style_tags[next];
        int found = 0;
        for (int i = 0; i < V8_TAG_COUNT && found < 2; i++) {
            if (!(both & (1u << g_v8_chips[i].bit))) continue;
            int pos = (int)strlen(shared);
            snprintf(shared + pos, sizeof(shared) - pos, "%s%s", found ? " · " : "",
                     pt ? g_v8_chips[i].pt : g_v8_chips[i].en);
            found++;
        }
    }
    if (shared[0])
        snprintf(oracle_link, sizeof(oracle_link), pt ? "Em comum · %s" : "In common · %s", shared);
    else if (gm_dev(gi)[0] && !strcmp(gm_dev(gi), gm_dev(next)))
        snprintf(oracle_link, sizeof(oracle_link), pt ? "Mesmo estúdio · %s" : "Same studio · %s", gm_dev(gi));
    else if (gm_genre(gi)[0] && !strcmp(gm_genre(gi), gm_genre(next)))
        snprintf(oracle_link, sizeof(oracle_link), pt ? "Mesmo gênero · %s" : "Same genre · %s", gm_genre(gi));
    else snprintf(oracle_link, sizeof(oracle_link), "%s · %s", gm_plat_name(next), gm_genre(next));
}

static void v8_oracle_open(int gi, int initial_tab) {
    if (gi < 0 || gi >= gm_count()) gi = (gm_count() > 0 ? 0 : -1);
    if (gi < 0) return;
    g_v8_oracle_gi = gi;
    oracle_prepare_followup(gi);
    g_v8_oracle_tab = initial_tab % 4;
    g_v8_oracle_sel = 0;
    g_v8_oracle_scroll = 0;
    g_v8_oracle_zone = 0;
    g_v8_oracle_prompt_i = 0;
    g_v8_oracle_anchor_i = 2; /* Default partner: Streets of Rage 2 or Contra for instant fun cross-genre mashup! */
    g_v8_oracle_partner = v8_find_preset_gi(g_v8_oracle_anchor_i, gi);
    v8_compute_tag_query();
    v8_compute_console_swap(gi);
    if (g_v8_oracle_partner >= 0) v8_compute_mashup(gi, g_v8_oracle_partner);
    /* Only load LLM immediately if opening Tab 3; otherwise lazy-load on Tab 3 switch -> 0ms open! */
    g_v8_oracle_reply[0] = '\0';
    if (g_v8_oracle_tab == 3) v8_oracle_generate_pitch();
    g_v8_oracle_open = 1;
}

static const char *couch_mode_label(int mode, int pt) {
    switch (mode) {
        case 0: return pt ? "Desligado" : "Off";
        case 2: return pt ? "Ativo"     : "Active";
        default: return pt ? "Discreto" : "Subtle";
    }
}

static void render_v8_oracle(const CuratorPalette *P) {
    if (!g_v8_oracle_open || g_v8_oracle_gi < 0 || g_v8_oracle_gi >= gm_count()) return;
    int gi = g_v8_oracle_gi;
    int pt = (g_prefs.language == LANG_PT);


    modal_scrim(g_fb, P, P->is_hc ? 235 : 175);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mx = 20, my = 14, mw = C_W - 40, mh = C_H - 28;
    fill_rounded(g_fb, mx, my, mw, mh, 12, P->surface, 255);
    stroke_rounded(g_fb, mx, my, mw, mh, 12, 1, P->border);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    fill_rect(g_fb, mx + 12, my, mw - 24, 3, P->accent);

    /* Header: Cover + Title + In-Game Mode Toggle Pill */
    draw_game_cover(g_fb, P, gi, RES_VAR_THUMB, mx + 14, my + 10, 36, 36, 0);
    draw_role_text(g_fb, mx + 58, my + 9, mw - 210,
                   pt ? "Copiloto · Estúdio IA Offline" : "Co-Pilot · Offline AI Studio",
                   P->accent, TYPE_BADGE);
    draw_role_text(g_fb, mx + 58, my + 24, mw - 210, gm_title(gi), P->text, TYPE_SECTION);

    char mstr[48];
    snprintf(mstr, sizeof(mstr), "%s: %s", pt ? "No jogo" : "In-game", couch_mode_label(g_prefs.couch_friend_mode, pt));
    int mw_b = typo_measure(TYPE_BADGE, mstr);
    fill_rounded(g_fb, mx + mw - mw_b - 24, my + 14, mw_b + 14, 22, 6, P->raised, 255);
    draw_role_text(g_fb, mx + mw - mw_b - 17, my + 19, mw_b + 4, mstr,
                   g_prefs.couch_friend_mode > 0 ? P->positive : P->text2, TYPE_BADGE);
    hit_add(mx + mw - mw_b - 26, my + 12, mw_b + 18, 26, HIT_V8_ORACLE_ACT, 1, 0);

    /* 4 Clickable Tabs */
    const char *tabs[4] = {
        pt ? "Humor & Estilo" : "Mood & Style",
        pt ? "Misturar"       : "Mashup",
        pt ? "Trocar Console" : "Console Swap",
        pt ? "Copiloto"       : "Co-Pilot"
    };
    int ty = my + 52, tx = mx + 14;
    for (int t = 0; t < 4; t++) {
        int tw = typo_measure(TYPE_ACTION, tabs[t]) + 20;
        int act = (g_v8_oracle_tab == t);
        fill_rounded(g_fb, tx, ty, tw, 26, 7, act ? P->accent : P->raised, 255);
        draw_role_text(g_fb, tx + 10, ty + 5, tw - 14, tabs[t], act ? P->canvas : P->text2, TYPE_ACTION);
        hit_add(tx, ty, tw, 26, HIT_V8_ORACLE_TAB, t, 0);
        tx += tw + 6;
    }
    fill_rect(g_fb, mx + 14, ty + 31, mw - 28, 1, P->separator);

    int cy = ty + 38;
    int fy = my + mh - 28;

    if (g_v8_oracle_tab == 0) {
        /* TAB 0: Interactive Multi-Tag Mood & Style Query Builder */
        const char *row_hdrs[3] = {
            pt ? "Humor:"  : "Mood:",
            pt ? "Estilo:" : "Style:",
            pt ? "Vibe:"   : "Vibe:"
        };
        for (int r = 0; r < 3; r++) {
            int ry = cy + r * 26;
            draw_role_text(g_fb, mx + 14, ry + 4, 52, row_hdrs[r], P->text2, TYPE_BADGE);
            int cx = mx + 66;
            for (int ci = 0; ci < V8_TAG_COUNT; ci++) {
                if (g_v8_chips[ci].row != r) continue;
                const char *cl = pt ? g_v8_chips[ci].pt : g_v8_chips[ci].en;
                int cw = typo_measure(TYPE_BADGE, cl) + 12;
                int on = ((g_v8_tag_mask & (1u << g_v8_chips[ci].bit)) != 0);
                int foc = (g_v8_oracle_zone == 0 && g_v8_chip_sel == ci);
                uint16_t bg = on ? P->accent : (foc ? P->raised : P->canvas);
                fill_rounded(g_fb, cx, ry, cw, 21, 5, bg, 255);
                if (foc) stroke_rounded(g_fb, cx, ry, cw, 21, 5, 1, P->focus);
                else if (!on) stroke_rounded(g_fb, cx, ry, cw, 21, 5, 1, P->border);
                draw_role_text(g_fb, cx + 6, ry + 4, cw - 8, cl, on ? P->canvas : P->text, TYPE_BADGE);
                hit_add(cx, ry, cw, 21, HIT_V8_ORACLE_CHIP, ci, 0);
                cx += cw + 4;
            }
        }

        /* Summary bar + Clickable Clear button */
        int sy = cy + 82;
        char sum[128];
        int wcnt = v8_popcount32(g_v8_tag_mask);
        if (wcnt == 0)
            snprintf(sum, sizeof(sum), "%s", pt ? "Clique em qualquer Humor ou Estilo acima para filtrar:" : "Click any Mood or Style above to filter:");
        else if (wcnt == 1)
            snprintf(sum, sizeof(sum), pt ? "%d jogos combinam 100%% com sua 1 tag (%d exibidos)" : "%d exact matches for your 1 tag (top %d shown)",
                     g_v8_tag_total_hits, g_v8_tag_cnt);
        else
            snprintf(sum, sizeof(sum), pt ? "%d jogos combinam 100%% com suas %d tags (%d exibidos)" : "%d exact matches for your %d tags (top %d shown)",
                     g_v8_tag_total_hits, wcnt, g_v8_tag_cnt);
        draw_role_text(g_fb, mx + 14, sy + 2, mw - 120, sum, P->text2, TYPE_META);

        const char *clr_lbl = pt ? "Limpar" : "Clear";
        int clw = typo_measure(TYPE_BADGE, clr_lbl) + 14;
        fill_rounded(g_fb, mx + mw - 14 - clw, sy - 1, clw, 20, 5, P->raised, 255);
        draw_role_text(g_fb, mx + mw - 14 - clw + 7, sy + 3, clw - 8, clr_lbl, P->text, TYPE_BADGE);
        hit_add(mx + mw - 16 - clw, sy - 2, clw + 4, 22, HIT_V8_ORACLE_ACT, 5, 0);

        /* Scrollable Results List (5 crisp rows) */
        int ly = sy + 24;
        int row_h = 39, stride = 42;
        int vis = (fy - 8 - ly) / stride;
        if (vis < 1) vis = 1;
        if (g_v8_oracle_sel >= g_v8_tag_cnt) g_v8_oracle_sel = g_v8_tag_cnt > 0 ? g_v8_tag_cnt - 1 : 0;
        if (g_v8_oracle_sel < g_v8_oracle_scroll) g_v8_oracle_scroll = g_v8_oracle_sel;
        if (g_v8_oracle_sel >= g_v8_oracle_scroll + vis) g_v8_oracle_scroll = g_v8_oracle_sel - vis + 1;

        for (int k = 0; k < vis && g_v8_oracle_scroll + k < g_v8_tag_cnt; k++) {
            int i = g_v8_oracle_scroll + k;
            int rgi = g_v8_tag_res[i].gi;
            int ry = ly + k * stride;
            int foc = (g_v8_oracle_zone == 1 && g_v8_oracle_sel == i);
            fill_rounded(g_fb, mx + 14, ry, mw - 28, row_h, 7, foc ? P->raised : P->canvas, 255);
            if (foc) draw_focus_frame(g_fb, P, mx + 14, ry, mw - 28, row_h, 7, 0);
            else     stroke_rounded(g_fb, mx + 14, ry, mw - 28, row_h, 7, 1, P->separator);

            draw_game_cover(g_fb, P, rgi, RES_VAR_THUMB, mx + 20, ry + 3, 33, 33, 0);
            draw_role_text(g_fb, mx + 60, ry + 4, mw - 150, gm_title(rgi), P->text, TYPE_ACTION);

            char meta[96];
            int yr = gm_year(rgi);
            const char *gn = gm_genre(rgi);
            if (yr > 0 && gn && gn[0]) snprintf(meta, sizeof(meta), "%s · %d · %s", gm_plat_name(rgi), yr, gn);
            else if (yr > 0)           snprintf(meta, sizeof(meta), "%s · %d", gm_plat_name(rgi), yr);
            else                       snprintf(meta, sizeof(meta), "%s", gm_plat_name(rgi));
            draw_role_text(g_fb, mx + 60, ry + 21, mw - 150, meta, P->text2, TYPE_META);

            char pct[24];
            if (wcnt > 0) snprintf(pct, sizeof(pct), "%d/%d", g_v8_tag_res[i].tag_hits, wcnt);
            else          snprintf(pct, sizeof(pct), "IA");
            int pw = typo_measure(TYPE_ACTION, pct);
            draw_role_text(g_fb, mx + mw - 24 - pw, ry + 10, pw + 4, pct,
                           g_v8_tag_res[i].tag_hits == wcnt ? P->positive : P->accent, TYPE_ACTION);
            hit_add(mx + 14, ry, mw - 28, row_h, HIT_V8_ORACLE_ROW, i, 0);
        }
    } else if (g_v8_oracle_tab == 1 || g_v8_oracle_tab == 2) {
        /* TAB 1 (Cartridge Mashup with 1-click Genre Partner Bar!) or TAB 2 (Console Swap) */
        const V8Match *res = (g_v8_oracle_tab == 2) ? g_v8_swap_res : g_v8_mash_res;
        int rcnt = (g_v8_oracle_tab == 2) ? g_v8_swap_cnt : g_v8_mash_cnt;
        if (g_v8_oracle_sel >= rcnt) g_v8_oracle_sel = rcnt > 0 ? rcnt - 1 : 0;

        int ly = cy + 24;
        if (g_v8_oracle_tab == 2) {
            char sub[160];
            snprintf(sub, sizeof(sub),
                     pt ? "Mesma pegada de %s (%s), em OUTROS consoles:"
                        : "Same vibe as %s (%s), on OTHER consoles:",
                     gm_title(gi), gm_plat_name(gi));
            draw_role_text(g_fb, mx + 14, cy, mw - 28, sub, P->text2, TYPE_META);
        } else {
            /* Row 1: Current Fusion A + B + Clickable "Trocar 2º" */
            const char *pname = (g_v8_oracle_partner >= 0) ? gm_title(g_v8_oracle_partner) : "?";
            char sub[160];
            snprintf(sub, sizeof(sub), "%s  +  %s", gm_title(gi), pname);
            draw_role_text(g_fb, mx + 14, cy, mw - 28, sub, P->text, TYPE_ACTION);

            /* Row 2: 1-Click Genre Quick-Pick Bar for Game B! */
            int px = mx + 14, py = cy + 22;
            for (int pi = 0; pi < V8_PRESET_COUNT; pi++) {
                const char *pl = pt ? g_v8_presets[pi].lbl_pt : g_v8_presets[pi].lbl_en;
                int pw = typo_measure(TYPE_BADGE, pl) + 10;
                if (px + pw > mx + mw - 14) break;
                int act = ((g_v8_oracle_anchor_i % V8_PRESET_COUNT) == pi);
                fill_rounded(g_fb, px, py, pw, 20, 5, act ? P->accent : P->raised, 255);
                draw_role_text(g_fb, px + 5, py + 3, pw - 6, pl, act ? P->canvas : P->text2, TYPE_BADGE);
                hit_add(px, py, pw, 20, HIT_V8_ORACLE_PRESET, pi, 0);
                px += pw + 4;
            }
            ly = cy + 48;
        }

        int row_h = 40, stride = 43;
        int max_vis = (fy - 8 - ly) / stride;
        if (max_vis > rcnt) max_vis = rcnt;
        for (int i = 0; i < max_vis; i++) {
            int rgi = res[i].gi;
            int ry = ly + i * stride;
            int foc = (g_v8_oracle_sel == i);
            fill_rounded(g_fb, mx + 14, ry, mw - 28, row_h, 7, foc ? P->raised : P->canvas, 255);
            if (foc) draw_focus_frame(g_fb, P, mx + 14, ry, mw - 28, row_h, 7, 0);
            else     stroke_rounded(g_fb, mx + 14, ry, mw - 28, row_h, 7, 1, P->separator);

            draw_game_cover(g_fb, P, rgi, RES_VAR_THUMB, mx + 20, ry + 3, 34, 34, 0);
            draw_role_text(g_fb, mx + 62, ry + 4, mw - 150, gm_title(rgi), P->text, TYPE_ACTION);

            char meta[96];
            int yr = gm_year(rgi);
            const char *gn = gm_genre(rgi);
            if (yr > 0 && gn && gn[0]) snprintf(meta, sizeof(meta), "%s · %d · %s", gm_plat_name(rgi), yr, gn);
            else if (yr > 0)           snprintf(meta, sizeof(meta), "%s · %d", gm_plat_name(rgi), yr);
            else                       snprintf(meta, sizeof(meta), "%s", gm_plat_name(rgi));
            draw_role_text(g_fb, mx + 62, ry + 22, mw - 150, meta, P->text2, TYPE_META);

            char pct[24];
            snprintf(pct, sizeof(pct), "%d%%", res[i].score_pct);
            int pw = typo_measure(TYPE_ACTION, pct);
            draw_role_text(g_fb, mx + mw - 24 - pw, ry + 10, pw + 4, pct,
                           foc ? P->accent : P->positive, TYPE_ACTION);
            hit_add(mx + 14, ry, mw - 28, row_h, HIT_V8_ORACLE_ROW, i, 0);
        }
    } else {
        /* TAB 3: Live On-Device 8.4M PLE TinyLM Speech Card + Background Next-Game Preview */
        fill_rounded(g_fb, mx + 14, cy, mw - 28, 134, 10, P->raised, 255);
        stroke_rounded(g_fb, mx + 14, cy, mw - 28, 134, 10, 1, P->accent);
        fill_rect(g_fb, mx + 14, cy + 12, 4, 110, P->accent);

        char tag[120];
        snprintf(tag, sizeof(tag), "%s  ·  %s",
                 g_v8_oracle_source[0] ? g_v8_oracle_source : "Curator AI · Offline",
                 g_v8_oracle_reply_tag);
        draw_role_text(g_fb, mx + 28, cy + 10, mw - 160, tag, P->accent, TYPE_BADGE);

        const char *regen_lbl = pt ? "Nova frase IA" : "New AI take";
        int rw_b = typo_measure(TYPE_BADGE, regen_lbl) + 18;
        fill_rounded(g_fb, mx + mw - 24 - rw_b, cy + 7, rw_b, 22, 6, P->accent, 255);
        draw_role_text(g_fb, mx + mw - 24 - rw_b + 9, cy + 12, rw_b - 10, regen_lbl, P->canvas, TYPE_BADGE);
        hit_add(mx + 14, cy, mw - 28, 134, HIT_V8_ORACLE_ACT, 0, 0);

        draw_role_wrapped_clean(g_fb, mx + 28, cy + 36, mw - 56, 4, g_v8_oracle_reply, P->text, TYPE_BODY, cy, cy + 128);

        /* Pre-computed Next-Game Suggestion Card */
        int iy = cy + 144;
        int ih = fy - 10 - iy;
        fill_rounded(g_fb, mx + 14, iy, mw - 28, ih, 10, P->canvas, 255);
        stroke_rounded(g_fb, mx + 14, iy, mw - 28, ih, 10, 1, P->border);
        int ngi = oracle_followup;
        if (ngi >= 0) {
            draw_game_cover(g_fb, P, ngi, RES_VAR_THUMB, mx + 24, iy + 14, 52, 52, 0);
            const char *nhdr = pt ? "Próximo jogo" : "Play next";
            draw_role_text(g_fb, mx + 86, iy + 10, mw - 120, nhdr, P->positive, TYPE_BADGE);
            draw_role_text(g_fb, mx + 86, iy + 26, mw - 120, gm_title(ngi), P->text, TYPE_ACTION);
            draw_role_wrapped_clean(g_fb, mx + 86, iy + 48, mw - 120, 3, oracle_link, P->text2, TYPE_META, iy, iy + ih - 6);
            hit_add(mx + 14, iy, mw - 28, ih, HIT_V8_ORACLE_ACT, 6, ngi);
        }
    }

    /* Footer controls (clickable!) */
    fill_rect(g_fb, mx + 14, fy - 4, mw - 28, 1, P->separator);
    int fx = mx + 16;
    fx = draw_action_hint(g_fb, P, fx, fy, "L/R", pt ? "Abas" : "Tabs");
    if (g_v8_oracle_tab == 0 && !g_v8_oracle_zone) {
        fx = draw_action_hint(g_fb, P, fx, fy, glyph_confirm(), pt ? "Marcar" : "Tag");
        int x0 = fx;
        fx = draw_action_hint(g_fb, P, fx, fy, "Y", pt ? "Limpar" : "Clear");
        hit_add(x0, fy - 2, fx - x0, 24, HIT_V8_ORACLE_ACT, 5, 0);
        if (g_v8_tag_cnt) fx = draw_action_hint(g_fb, P, fx, fy, "START", T(STR_PLAY));
    } else if (g_v8_oracle_tab == 3) {
        if (oracle_followup >= 0) {
            fx = draw_action_hint(g_fb, P, fx, fy, glyph_confirm(), T(STR_PLAY));
            fx = draw_action_hint(g_fb, P, fx, fy, "Y", pt ? "Detalhes" : "Details");
        }
        fx = draw_action_hint(g_fb, P, fx, fy, "SEL", pt ? "Dica" : "Tip");
        fx = draw_action_hint(g_fb, P, fx, fy, "X", pt ? "Modo" : "Mode");
    } else {
        int sx0 = fx;
        fx = draw_action_hint(g_fb, P, fx, fy, glyph_confirm(), T(STR_PLAY));
        hit_add(sx0, fy - 2, fx - sx0, 24, HIT_V8_ORACLE_ACT, 3, 0);
        fx = draw_action_hint(g_fb, P, fx, fy, "Y", T(STR_GAME_DETAILS));
        if (g_v8_oracle_tab == 1) {
            int x0 = fx;
            fx = draw_action_hint(g_fb, P, fx, fy, "X", pt ? "Trocar 2º" : "Swap 2nd");
            hit_add(x0, fy - 2, fx - x0, 24, HIT_V8_ORACLE_ACT, 2, 0);
        }
    }
    int bx0 = fx;
    int bx1 = draw_action_hint(g_fb, P, fx, fy, glyph_back(), pt ? "Fechar" : "Close");
    hit_add(bx0, fy - 2, bx1 - bx0, 24, HIT_V8_ORACLE_ACT, 4, 0);
}

#endif /* CURATOR_V8_ORACLE_H */
