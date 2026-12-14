/*
 * curator_search.h — O(log T) Pre-Indexed Semantic Search & Related-Games Engine (CSX1)
 *
 * Loads /mnt/sdcard/frogui/curator/curator_search.idx (~480 KB) once into RAM at boot (~2 ms).
 * Provides <0.3 ms instant search across 6,120+ games with:
 *   - O(log T) binary search over sorted inverted index terms + prefix expansion
 *   - Multi-term intersection scoring + precomputed per-game relevance weights
 *   - Live user boost: Recently Played, Playtime, Favorites, Save States
 *   - Automatic 1-hop Related Games expansion from precomputed franchise/studio/exhibition graph
 *   - Graceful fallback to gm_search_score() if curator_search.idx is missing
 */
#ifndef CURATOR_SEARCH_H
#define CURATOR_SEARCH_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "curator_model.h"

typedef struct {
    uint32_t str_off;
    uint32_t post_start;
    uint16_t post_count;
    uint16_t pad;
} CsxTerm;

typedef struct {
    uint16_t game_idx;
    uint16_t weight;
} CsxPosting;

typedef struct {
    uint32_t rel_start;
    uint16_t rel_count;
    uint16_t base_score;
} CsxRelHdr;

typedef struct {
    int         loaded;
    uint8_t    *raw;
    size_t      raw_len;
    uint32_t    game_count;
    uint32_t    term_count;
    uint32_t    posting_count;
    uint32_t    str_len;
    uint32_t    rel_edges_cnt;
    const CsxTerm    *terms;
    const CsxPosting *postings;
    const CsxRelHdr  *rel_hdrs;
    const uint16_t   *rel_edges;
    const char       *str_pool;
} CsxIndex;

static CsxIndex g_csx = {0};

static inline uint32_t csx_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void csx_free(void) {
    if (g_csx.raw) free(g_csx.raw);
    memset(&g_csx, 0, sizeof(g_csx));
}

static int csx_load(const char *sd_root) {
    csx_free();
    char path[512];
    snprintf(path, sizeof(path), "%s/frogui/curator/curator_search.idx", sd_root);
    FILE *f = fopen(path, "rb");
    if (!f) {
        /* macOS Studio fallback inside repo curator-data/ */
        snprintf(path, sizeof(path), "curator-data/curator_search.idx");
        f = fopen(path, "rb");
        if (!f) return 0;
    }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long sz = ftell(f);
    if (sz < 32 || sz > 8 * 1024 * 1024) { fclose(f); return 0; }
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return 0; }
    fclose(f);

    if (memcmp(buf, "CSX1", 4) != 0 || csx_u32(buf + 4) != 1u) { free(buf); return 0; }
    uint32_t gc = csx_u32(buf + 8);
    uint32_t tc = csx_u32(buf + 12);
    uint32_t pc = csx_u32(buf + 16);
    uint32_t sl = csx_u32(buf + 20);
    uint32_t rc = csx_u32(buf + 24);
    uint32_t pack_gen = csx_u32(buf + 28);

    if (g_cdb3.loaded) {
        if (gc != g_cdb3.game_count) { free(buf); return 0; }
        if (pack_gen != 0u && g_cdb3.generation != 0u && pack_gen != g_cdb3.generation) {
            free(buf); return 0;
        }
    }

    size_t off_terms = 32u;
    size_t off_posts = off_terms + (size_t)tc * sizeof(CsxTerm);
    size_t off_relh  = off_posts + (size_t)pc * sizeof(CsxPosting);
    size_t off_rele  = off_relh  + (size_t)gc * sizeof(CsxRelHdr);
    size_t off_strs  = off_rele  + (size_t)rc * sizeof(uint16_t);
    if (off_strs + sl > (size_t)sz) { free(buf); return 0; }

    g_csx.raw           = buf;
    g_csx.raw_len       = (size_t)sz;
    g_csx.game_count    = gc;
    g_csx.term_count    = tc;
    g_csx.posting_count = pc;
    g_csx.str_len       = sl;
    g_csx.rel_edges_cnt = rc;
    g_csx.terms         = (const CsxTerm *)(buf + off_terms);
    g_csx.postings      = (const CsxPosting *)(buf + off_posts);
    g_csx.rel_hdrs      = (const CsxRelHdr *)(buf + off_relh);
    g_csx.rel_edges     = (const uint16_t *)(buf + off_rele);
    g_csx.str_pool      = (const char *)(buf + off_strs);
    g_csx.loaded        = 1;
    return 1;
}

static inline const char *csx_term_str(uint32_t ti) {
    if (!g_csx.loaded || ti >= g_csx.term_count) return "";
    uint32_t o = g_csx.terms[ti].str_off;
    return (o < g_csx.str_len) ? (g_csx.str_pool + o) : "";
}

/* Lower-bound binary search in O(log T) for first term >= prefix */
static uint32_t csx_lower_bound(const char *prefix) {
    uint32_t lo = 0, hi = g_csx.term_count;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        if (strcmp(csx_term_str(mid), prefix) < 0) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

/* Execute ultra-fast O(log T) indexed search, writing scores[gi] & rel_flags[gi] (1 = added via related graph).
 * Returns count of matching games written into out_idx[] (caller sorts by scores[] descending). */
static int csx_run_search(const char *raw_query, int n_games, int *scores, uint8_t *rel_flags, int *out_idx) {
    if (!g_csx.loaded || !scores || !out_idx || n_games <= 0) return -1;

    char fq[64];
    fold_str_ascii(raw_query, fq, sizeof(fq));

    /* Tokenize query into up to 5 clean alphanumeric words */
    char tok_buf[64];
    char *tokens[5];
    int ntok = 0;
    size_t o = 0;
    for (size_t i = 0; fq[i] && o + 2 < sizeof(tok_buf); i++) {
        char c = fq[i];
        if (isalnum((unsigned char)c)) tok_buf[o++] = c;
        else tok_buf[o++] = ' ';
    }
    tok_buf[o] = '\0';
    char *p = tok_buf;
    while (*p && ntok < 5) {
        while (*p == ' ') p++;
        if (!*p) break;
        tokens[ntok++] = p;
        while (*p && *p != ' ') p++;
        if (*p) *p++ = '\0';
    }

    memset(scores, 0, (size_t)n_games * sizeof(int));
    if (rel_flags) memset(rel_flags, 0, (size_t)n_games);

    /* Empty query: return Recently Played + highest base_score classics immediately! */
    if (ntok == 0) {
        int cnt = 0;
        for (int i = 0; i < n_games; i++) {
            if (gm_hidden(i)) continue;
            int sc = (i < (int)g_csx.game_count) ? (int)g_csx.rel_hdrs[i].base_score : 0;
            uint32_t rr = gm_recent_rank(i);
            if (rr > 0) sc += (500 - (int)(rr * 12));
            if (gm_fav(i)) sc += 200;
            scores[i] = sc + 1;
            out_idx[cnt++] = i;
        }
        return cnt;
    }

    /* Per-token hit counter to reward multi-word intersection */
    static uint8_t s_hits[8192];
    int cap_h = n_games < 8192 ? n_games : 8192;
    memset(s_hits, 0, (size_t)cap_h);

    for (int t = 0; t < ntok; t++) {
        const char *tk = tokens[t];
        size_t tlen = strlen(tk);
        if (tlen == 0) continue;

        /* Track max weight contributed by THIS token per game so prefix matches don't double-count */
        uint32_t start = csx_lower_bound(tk);
        int scanned_terms = 0;
        for (uint32_t ti = start; ti < g_csx.term_count && scanned_terms < 24; ti++) {
            const char *ts = csx_term_str(ti);
            if (strncmp(ts, tk, tlen) != 0) break;
            int is_exact = (ts[tlen] == '\0');
            const CsxTerm *term = &g_csx.terms[ti];
            uint32_t p0 = term->post_start;
            uint32_t pc = term->post_count;
            if (p0 + pc > g_csx.posting_count) break;
            for (uint32_t k = 0; k < pc; k++) {
                uint16_t gi = g_csx.postings[p0 + k].game_idx;
                if (gi >= (uint16_t)n_games || gm_hidden(gi)) continue;
                int w = (int)g_csx.postings[p0 + k].weight;
                if (!is_exact) w = (w * 3) / 4; /* prefix match slightly below exact word */
                int bit = (1 << t);
                if (gi < cap_h && !(s_hits[gi] & bit)) {
                    s_hits[gi] |= (uint8_t)bit;
                    scores[gi] += w;
                } else if (is_exact && scores[gi] < w) {
                    scores[gi] = w;
                }
            }
            scanned_terms++;
        }
    }

    /* Apply personal history boost (Recently Played, Playtime, Favorites, Save States) + multi-token bonus! */
    int top_seeds[4] = { -1, -1, -1, -1 };
    int top_seed_sc[4] = { 0, 0, 0, 0 };
    uint8_t full_mask = (uint8_t)((1u << ntok) - 1u);

    for (int i = 0; i < n_games; i++) {
        if (scores[i] <= 0) continue;
        if (ntok > 1 && i < cap_h) {
            if ((s_hits[i] & full_mask) == full_mask) scores[i] += 350; /* matched EVERY word! */
            else scores[i] = scores[i] / 3; /* partial match ranked well below full match */
        }
        uint32_t rr = gm_recent_rank(i);
        if (rr > 0) {
            int rb = 420 - (int)(rr * 14);
            if (rb < 120) rb = 120;
            scores[i] += rb;
        }
        if (gm_playtime(i) >= 60) scores[i] += 150;
        if (gm_fav(i))            scores[i] += 180;
        if (gm_has_savestate(i))  scores[i] += 90;

        /* Track top 4 strongest matches for 1-hop Related Games expansion */
        int sc = scores[i];
        for (int s = 0; s < 4; s++) {
            if (sc > top_seed_sc[s]) {
                for (int m = 3; m > s; m--) { top_seeds[m] = top_seeds[m - 1]; top_seed_sc[m] = top_seed_sc[m - 1]; }
                top_seeds[s] = i; top_seed_sc[s] = sc;
                break;
            }
        }
    }

    /* 1-hop Related Games expansion: surface closely related games (e.g. Yoshi's Island for "mario")! */
    for (int s = 0; s < 4; s++) {
        int seed = top_seeds[s];
        if (seed < 0 || (uint32_t)seed >= g_csx.game_count) continue;
        const CsxRelHdr *rh = &g_csx.rel_hdrs[seed];
        if (rh->rel_start + rh->rel_count > g_csx.rel_edges_cnt) continue;
        for (uint16_t k = 0; k < rh->rel_count; k++) {
            uint16_t tgi = g_csx.rel_edges[rh->rel_start + k];
            if (tgi >= (uint16_t)n_games || gm_hidden(tgi)) continue;
            if (scores[tgi] == 0) {
                int rsc = 260 + (tgi < (int)g_csx.game_count ? (int)g_csx.rel_hdrs[tgi].base_score : 0);
                if (gm_recent_rank(tgi) > 0) rsc += 260;
                scores[tgi] = rsc;
                if (rel_flags) rel_flags[tgi] = 1; /* mark as "Relacionado"! */
            }
        }
    }

    int cnt = 0;
    for (int i = 0; i < n_games; i++) {
        if (scores[i] > 0) out_idx[cnt++] = i;
    }

    /* Smart typo fallback: if 0 hits and query has '0'/'1' mixed with letters (e.g. "P0KE" -> "POKE"),
     * retry automatically with 0->o and 1->i! */
    if (cnt == 0) {
        char fixed[64];
        int changed = 0, has_alpha = 0;
        for (size_t i = 0; raw_query[i] && i + 1 < sizeof(fixed); i++) {
            char c = raw_query[i];
            if (isalpha((unsigned char)c)) has_alpha = 1;
            fixed[i] = c;
            fixed[i + 1] = '\0';
        }
        if (has_alpha) {
            for (size_t i = 0; fixed[i]; i++) {
                if (fixed[i] == '0') { fixed[i] = 'o'; changed = 1; }
                else if (fixed[i] == '1') { fixed[i] = 'i'; changed = 1; }
            }
            if (changed) return csx_run_search(fixed, n_games, scores, rel_flags, out_idx);
        }
    }
    return cnt;
}

#endif /* CURATOR_SEARCH_H */
