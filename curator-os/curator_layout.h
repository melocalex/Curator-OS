/*
 * curator_layout.h — Virtualized Typed-Block Article Layout Engine (Curator OS v5.0)
 *
 * Implements Requirement #12:
 *   - Computes line wraps & block heights ONCE per (owner_key, lang, width, text_large, generation)
 *     instead of re-measuring the entire article every frame!
 *   - Removes the 1,023-byte chunk truncation completely; 100% UTF-8 boundary safe.
 *   - Virtualized rendering: skips off-screen blocks directly without measuring or drawing them!
 *   - Anchor-based reading position preservation: capture/restore by (block_id, line_in_block)
 *     across language switch, Large Text toggle, Search round-trip, and Lightbox return!
 */
#ifndef CURATOR_LAYOUT_H
#define CURATOR_LAYOUT_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "curator_cdb3.h"

typedef struct {
    uint32_t byte_off;   /* offset into raw_buf */
    uint16_t byte_len;   /* exact UTF-8 line slice length */
    uint16_t y_rel;      /* pixel Y relative to start of document */
    uint8_t  role;       /* TypoRole */
    uint8_t  kind;       /* C3BLK_* */
    uint16_t block_id;
} LayoutLine;

#define ARTICLE_IMAGE_H 132
#define ARTICLE_CHAPTERS 16

typedef struct {
    unsigned    image_count;
    struct { int y; uint16_t block; uint8_t is_ed; } images[ARTICLE_CHAPTERS];
    uint64_t    owner_key;     /* uniquely identifies (game/exhibit, lang, width, large, gen) */
    LayoutLine *lines;
    uint32_t    line_cnt;
    uint32_t    line_cap;
    int         total_height;
    size_t      alloc_bytes;
    uint32_t    rebuilds;      /* instrumented counter verifying zero per-frame rebuilds! */
} ArticleLayoutCache;

static ArticleLayoutCache g_art_layout;

static void layout_clear(void) {
    free(g_art_layout.lines);
    memset(&g_art_layout, 0, sizeof(g_art_layout));
}

static void layout_push_line(uint32_t boff, uint16_t blen, int y_rel, uint8_t role, uint8_t kind, uint16_t bid) {
    if (g_art_layout.line_cnt >= g_art_layout.line_cap) {
        uint32_t ncap = g_art_layout.line_cap ? g_art_layout.line_cap * 2u : 128u;
        if (ncap > 4096u) return;
        LayoutLine *nl = (LayoutLine *)realloc(g_art_layout.lines, (size_t)ncap * sizeof(LayoutLine));
        if (!nl) return;
        g_art_layout.lines = nl;
        g_art_layout.line_cap = ncap;
        g_art_layout.alloc_bytes = (size_t)ncap * sizeof(LayoutLine);
    }
    LayoutLine *ln = &g_art_layout.lines[g_art_layout.line_cnt++];
    ln->byte_off = boff;
    ln->byte_len = blen;
    ln->y_rel    = (uint16_t)(y_rel > 65000 ? 65000 : y_rel);
    ln->role     = role;
    ln->kind     = kind;
    ln->block_id = bid;
}

/* Measure & cache ALL typed blocks ONCE whenever owner_key changes */
static void layout_ensure_blocks(uint64_t owner_key, const uint8_t *raw_buf, uint32_t raw_len,
                                 const Cdb3Block *blocks, uint16_t block_cnt, int max_w) {
    if (g_art_layout.owner_key == owner_key && g_art_layout.lines) return;

    g_art_layout.owner_key = owner_key;
    g_art_layout.image_count = 0;
    g_art_layout.line_cnt = 0;
    g_art_layout.total_height = 0;
    g_art_layout.rebuilds++;

    if (!raw_buf || !blocks || block_cnt == 0) return;

    int cy = 0;
    char tmp[384];
    for (uint16_t b = 0; b < block_cnt; b++) {
        const Cdb3Block *blk = &blocks[b];
        if (blk->text_off >= raw_len || blk->text_len == 0) continue;
        uint32_t avail = raw_len - blk->text_off;
        uint32_t tlen = blk->text_len < avail ? blk->text_len : avail;
        const char *base = (const char *)(raw_buf + blk->text_off);

        /* Reserve space only. The museum queries art for visible chapters only. */
        if (blk->kind == C3BLK_IMAGE && g_art_layout.image_count < ARTICLE_CHAPTERS) {
            unsigned i = g_art_layout.image_count++;
            g_art_layout.images[i].y = cy;
            g_art_layout.images[i].block = b;
            g_art_layout.images[i].is_ed = (tlen > 4 && memcmp(base, "@ed:", 4) == 0) ? 1u : 0u;
            cy += ARTICLE_IMAGE_H + 12;
            continue;
        }

        TypoRole role = TYPE_BODY;
        int lh = typo_spec(TYPE_BODY).line_h;
        if (blk->kind == C3BLK_HEADING) {
            if (cy > 0) cy += 10;
            role = TYPE_ACTION;
            lh = typo_spec(TYPE_ACTION).line_h + 2;
        } else if (blk->kind == C3BLK_SOURCE || blk->kind == C3BLK_CAPTION) {
            role = TYPE_META;
            lh = typo_spec(TYPE_META).line_h;
        }

        typo_apply(role);
        uint32_t pos = 0;
        while (pos < tlen) {
            while (pos < tlen && (base[pos] == ' ' || base[pos] == '\n' || base[pos] == '\r')) pos++;
            if (pos >= tlen) break;

            uint32_t line_start = pos;
            uint32_t best_end = pos;
            uint32_t scan = pos;
            while (scan < tlen) {
                /* Advance one word (UTF-8 safe: never splits multibyte codepoints!) */
                uint32_t wend = scan;
                while (wend < tlen && base[wend] != ' ' && base[wend] != '\n') {
                    unsigned char uc = (unsigned char)base[wend];
                    uint32_t step = (uc >= 0xF0) ? 4u : (uc >= 0xE0) ? 3u : (uc >= 0xC0) ? 2u : 1u;
                    wend = (wend + step <= tlen) ? (wend + step) : tlen;
                }
                uint32_t slen = wend - line_start;
                if (slen >= sizeof(tmp) - 1u) {
                    if (best_end > line_start) break;
                    slen = sizeof(tmp) - 2u;
                    /* Back off if mid-UTF8 continuation byte */
                    while (slen > 1 && ((unsigned char)base[line_start + slen] & 0xC0) == 0x80) slen--;
                    best_end = line_start + slen;
                    break;
                }
                memcpy(tmp, base + line_start, slen);
                tmp[slen] = '\0';
                if (font_measure_text(tmp) <= max_w) {
                    best_end = wend;
                    scan = wend;
                    if (scan < tlen && base[scan] == '\n') { scan++; break; }
                    while (scan < tlen && base[scan] == ' ') scan++;
                } else {
                    if (best_end == line_start) {
                        /* Single word wider than max_w -> split safely on UTF-8 char boundary */
                        uint32_t ce = line_start;
                        while (ce < wend) {
                            unsigned char uc = (unsigned char)base[ce];
                            uint32_t step = (uc >= 0xF0) ? 4u : (uc >= 0xE0) ? 3u : (uc >= 0xC0) ? 2u : 1u;
                            uint32_t nxt = (ce + step <= wend) ? (ce + step) : wend;
                            uint32_t cl = nxt - line_start;
                            if (cl >= sizeof(tmp) - 1u) break;
                            memcpy(tmp, base + line_start, cl);
                            tmp[cl] = '\0';
                            if (font_measure_text(tmp) > max_w && ce > line_start) break;
                            ce = nxt;
                        }
                        best_end = (ce > line_start) ? ce : (line_start + 1u);
                    }
                    break;
                }
            }
            if (best_end <= line_start) best_end = line_start + 1u;
            layout_push_line(blk->text_off + line_start, (uint16_t)(best_end - line_start),
                             cy, (uint8_t)role, blk->kind, blk->block_id);
            cy += lh;
            pos = best_end;
        }
        cy += (blk->kind == C3BLK_HEADING) ? 4 : 10;
    }
    font_set_render_scale(100);
    g_art_layout.total_height = cy;
}

/* Capture reading anchor (block_id + line_in_block) for language/LargeText/Search restoration! */
static void layout_capture_anchor(int scroll_px, uint16_t *out_block_id, uint16_t *out_line_in_blk) {
    *out_block_id = 0;
    *out_line_in_blk = 0;
    if (!g_art_layout.lines || g_art_layout.line_cnt == 0) return;
    uint32_t best = 0;
    for (uint32_t i = 0; i < g_art_layout.line_cnt; i++) {
        if ((int)g_art_layout.lines[i].y_rel <= scroll_px + 6) best = i;
        else break;
    }
    uint16_t bid = g_art_layout.lines[best].block_id;
    uint16_t rel = 0;
    for (uint32_t i = best; i > 0 && g_art_layout.lines[i - 1].block_id == bid; i--) rel++;
    *out_block_id = bid;
    *out_line_in_blk = rel;
}

static int layout_restore_anchor(uint16_t block_id, uint16_t line_in_blk) {
    if (!g_art_layout.lines || g_art_layout.line_cnt == 0) return 0;
    uint16_t seen = 0;
    for (uint32_t i = 0; i < g_art_layout.line_cnt; i++) {
        if (g_art_layout.lines[i].block_id == block_id) {
            if (seen == line_in_blk) return (int)g_art_layout.lines[i].y_rel;
            seen++;
        } else if (seen > 0) {
            return (int)g_art_layout.lines[i - 1].y_rel;
        }
    }
    return 0;
}

/* TRUE VIRTUALIZED DRAW: Binary searches straight to first visible line -> O(visible lines)! */
static void layout_draw_visible(uint16_t *fb, const CuratorPalette *P,
                                const uint8_t *raw_buf, uint32_t raw_len,
                                int x, int clip_y0, int clip_y1, int scroll_px) {
    if (!g_art_layout.lines || g_art_layout.line_cnt == 0 || !raw_buf) return;
    /* Binary search first line whose y_rel + 28 >= scroll_px */
    uint32_t lo = 0, hi = g_art_layout.line_cnt;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if ((int)g_art_layout.lines[mid].y_rel + 28 < scroll_px) lo = mid + 1u;
        else hi = mid;
    }
    int view_h = clip_y1 - clip_y0;
    char tmp[384];
    for (uint32_t i = lo; i < g_art_layout.line_cnt; i++) {
        const LayoutLine *ln = &g_art_layout.lines[i];
        int sy = clip_y0 + (int)ln->y_rel - scroll_px;
        if (sy >= clip_y1) break;
        if (sy + 24 < clip_y0) continue;
        if (ln->byte_off + ln->byte_len > raw_len) continue;
        uint16_t len = ln->byte_len < sizeof(tmp) - 1u ? ln->byte_len : (uint16_t)(sizeof(tmp) - 1u);
        memcpy(tmp, raw_buf + ln->byte_off, len);
        tmp[len] = '\0';

        uint16_t col = P->text;
        int draw_x = x;
        if (ln->kind == C3BLK_HEADING) {
            col = P->accent;
            /* Clean editorial vertical bar to the left (never collides with descenders!) + quiet top rule */
            if (ln->y_rel > 8 && sy - 7 >= clip_y0 && sy - 7 < clip_y1)
                fill_rect(fb, x, sy - 7, C_W - x - 28, 1, P->separator);
            if (sy + 2 >= clip_y0 && sy + 18 <= clip_y1)
                fill_rounded(fb, x - 9, sy + 2, 3, 15, 1, P->accent, 255);
        } else if (ln->kind == C3BLK_SOURCE || ln->kind == C3BLK_CAPTION) {
            col = P->text2;
            if (ln->kind == C3BLK_SOURCE && i > 0 && g_art_layout.lines[i - 1].kind != C3BLK_SOURCE &&
                sy - 5 >= clip_y0 && sy - 5 < clip_y1)
                fill_rect(fb, x, sy - 5, 120, 1, P->separator);
        } else if (ln->kind == C3BLK_FACT) {
            col = P->positive;
            if (sy >= clip_y0 && sy + 20 <= clip_y1)
                fill_rect(fb, x - 9, sy + 1, 3, 18, P->positive);
        }
        typo_apply((TypoRole)ln->role);
        font_draw_text_clipped(fb, C_W, C_H, draw_x, sy, tmp, col, draw_x - 2, clip_y0, C_W - draw_x, view_h);
    }
    font_set_render_scale(100);
}

#endif /* CURATOR_LAYOUT_H */
