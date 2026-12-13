/*
 * curator_draw.h — Warm Matte Tactile RGB565 Renderer & Unified Geometric Icons
 *
 * Principles (Sections 3, 4, 6, 7):
 * - 4-unit spacing scale, 8-12px radii, 3 matte surface levels.
 * - Zero scanlines, zero decorative particles, zero pervasive frosted glass.
 * - Unmistakable focus ring separated by a visible theme-surface gap from filled buttons,
 *   plus a contrasting outer ring whenever artwork sits behind it.
 * - One unified geometric icon family + restrained platform silhouette motifs.
 */
#ifndef CURATOR_DRAW_H
#define CURATOR_DRAW_H

#include <stdint.h>
#include <string.h>
#include <math.h>
#include "curator_tokens.h"
#include "curator_typo.h"
#include "font.h"

#define C_W 640
#define C_H 480

/* Active vertical clipping window for scrollable views (prevents any bleed over sticky headers/tabs!) */
static int g_clip_y0 = 0;
static int g_clip_y1 = C_H;

static inline void draw_set_clip_y(int y0, int y1) {
    g_clip_y0 = (y0 < 0) ? 0 : (y0 > C_H ? C_H : y0);
    g_clip_y1 = (y1 > C_H) ? C_H : (y1 < g_clip_y0 ? g_clip_y0 : y1);
}
static inline void draw_reset_clip_y(void) {
    g_clip_y0 = 0;
    g_clip_y1 = C_H;
}

/* RGB565 alpha blend on all three channels at once: the pixel is spread to 0x07E0F81F so every channel
 * has headroom for a 5-bit alpha multiply (2 multiplies per pixel instead of 6 + 3 divides).
 * Alpha is quantized to 1/32 steps, which is below what RGB565 can show on most gradients. */
#define R565_SPREAD(c) ((((uint32_t)(c)) | ((uint32_t)(c) << 16)) & 0x07E0F81Fu)
static inline uint16_t blend565(uint16_t dst, uint16_t src, uint8_t alpha) {
    if (alpha >= 252) return src;
    if (alpha <= 3)   return dst;
    uint32_t a = ((uint32_t)alpha + 4u) >> 3;          /* 1..32 */
    uint32_t r = ((R565_SPREAD(src) * a + R565_SPREAD(dst) * (32u - a)) >> 5) & 0x07E0F81Fu;
    return (uint16_t)(r | (r >> 16));
}
/* Same blend with the constant source term precomputed once per fill (1 multiply per pixel). */
static inline uint16_t blend565_pre(uint16_t dst, uint32_t src_x_a, uint32_t inv_a) {
    uint32_t r = ((src_x_a + R565_SPREAD(dst) * inv_a) >> 5) & 0x07E0F81Fu;
    return (uint16_t)(r | (r >> 16));
}

static inline void put_px(uint16_t *fb, int x, int y, uint16_t col) {
    if ((unsigned)x < C_W && y >= g_clip_y0 && y < g_clip_y1) fb[y * C_W + x] = col;
}

static inline void put_px_a(uint16_t *fb, int x, int y, uint16_t col, uint8_t a) {
    if ((unsigned)x < C_W && y >= g_clip_y0 && y < g_clip_y1)
        fb[y * C_W + x] = blend565(fb[y * C_W + x], col, a);
}

static void fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t col) {
    int x0 = x < 0 ? 0 : x, y0 = y < g_clip_y0 ? g_clip_y0 : y;
    int x1 = x + w > C_W ? C_W : x + w;
    int y1 = y + h > g_clip_y1 ? g_clip_y1 : y + h;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *row = fb + yy * C_W + x0;
        for (int xx = x0; xx < x1; xx++) *row++ = col;
    }
}

static void fill_rect_alpha(uint16_t *fb, int x, int y, int w, int h, uint16_t col, uint8_t a) {
    int x0 = x < 0 ? 0 : x, y0 = y < g_clip_y0 ? g_clip_y0 : y;
    int x1 = x + w > C_W ? C_W : x + w;
    int y1 = y + h > g_clip_y1 ? g_clip_y1 : y + h;
    if (a <= 3) return;
    if (a >= 252) { fill_rect(fb, x, y, w, h, col); return; }
    uint32_t a5 = ((uint32_t)a + 4u) >> 3, sa = R565_SPREAD(col) * a5, inv = 32u - a5;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *row = fb + yy * C_W;
        for (int xx = x0; xx < x1; xx++) row[xx] = blend565_pre(row[xx], sa, inv);
    }
}

/* Exact floor(sqrt(n)) without the FPU/libm (same result as (int)sqrtf for the small radii used here). */
static inline int isqrt_i(int n) {
    if (n <= 0) return 0;
    unsigned v = (unsigned)n, res = 0, bit = 1u << 30;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= res + bit) { v -= res + bit; res = (res >> 1) + bit; }
        else res >>= 1;
        bit >>= 2;
    }
    return (int)res;
}

static void fill_rounded(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t col, uint8_t alpha) {
    if (w <= 0 || h <= 0) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r < 0) r = 0;
    for (int dy = 0; dy < h; dy++) {
        int py = y + dy;
        if (py < g_clip_y0 || py >= g_clip_y1) continue;
        int inset = 0;
        if (dy < r) {
            int cy = r - dy - 1;
            int dx = isqrt_i(r * r - cy * cy);
            inset = r - dx;
        } else if (dy >= h - r) {
            int cy = dy - (h - r);
            int dx = isqrt_i(r * r - cy * cy);
            inset = r - dx;
        }
        int x0 = x + inset;
        int x1 = x + w - inset;
        if (x0 < 0) x0 = 0;
        if (x1 > C_W) x1 = C_W;
        uint16_t *row = fb + py * C_W;
        if (alpha >= 252) {
            for (int xx = x0; xx < x1; xx++) row[xx] = col;
        } else if (alpha > 3) {
            uint32_t a5 = ((uint32_t)alpha + 4u) >> 3, sa = R565_SPREAD(col) * a5, inv = 32u - a5;
            for (int xx = x0; xx < x1; xx++) row[xx] = blend565_pre(row[xx], sa, inv);
        }
    }
}

static void stroke_rounded(uint16_t *fb, int x, int y, int w, int h, int r, int thick, uint16_t col) {
    if (w <= 0 || h <= 0 || thick <= 0) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (int t = 0; t < thick; t++) {
        int rx = x + t, ry = y + t, rw = w - 2 * t, rh = h - 2 * t;
        int rr = r - t; if (rr < 0) rr = 0;
        if (rw <= 2 || rh <= 2) break;
        for (int xx = rx + rr; xx < rx + rw - rr; xx++) {
            put_px(fb, xx, ry, col);
            put_px(fb, xx, ry + rh - 1, col);
        }
        for (int yy = ry + rr; yy < ry + rh - rr; yy++) {
            put_px(fb, rx, yy, col);
            put_px(fb, rx + rw - 1, yy, col);
        }
        int prev_in = rr;
        for (int dy = 0; dy < rr; dy++) {
            int cy = rr - dy - 1;
            int dx = isqrt_i(rr * rr - cy * cy);
            int cur_in = rr - dx;
            int hi = (dy == 0) ? rr : prev_in;
            if (hi < cur_in) hi = cur_in;
            for (int k = cur_in; k <= hi; k++) {
                put_px(fb, rx + k,          ry + dy, col);
                put_px(fb, rx + rw - 1 - k, ry + dy, col);
                put_px(fb, rx + k,          ry + rh - 1 - dy, col);
                put_px(fb, rx + rw - 1 - k, ry + rh - 1 - dy, col);
            }
            prev_in = cur_in;
        }
    }
}

/* Matte panel with a bottom seam. High contrast uses a full outline. */
static void draw_card(uint16_t *fb, const CuratorPalette *P,
                      int x, int y, int w, int h, int r, int raised) {
    int corner = r > 3 ? 3 : r;
    fill_rounded(fb, x, y, w, h, corner, raised ? P->raised : P->surface, 255);
    if (P->is_hc)
        stroke_rounded(fb, x, y, w, h, corner, 2, P->border);
    else
        fill_rect(fb, x + corner, y + h - 1, w - 2 * corner, 1, P->separator);
}

/* Subtle non-blocking focus micro-pulse & screen transition state (0 allocs, respects reduce_motion!) */
static int g_focus_pulse = 0;
static int g_trans_frames = 0;
static int g_trans_dir = 0; /* +1 forward/down, -1 back/up */
static int g_stage_fade = 0; /* 0..6 non-blocking artwork crossfade on selection change */

/* ---- Selection cursor ----
 * One cursor for every screen: a rounded 3 px ring (4 px in High Contrast) floating 2 px outside the
 * focused item, so the item itself stays untouched. When focus moves it snaps in from a few pixels
 * further out (the 5-frame focus pulse; off under Reduce Motion).
 * Rings are queued and painted by focus_ring_flush() after the screen (and again after overlays), so a
 * neighbour drawn later in the same loop can never cut through the cursor. Colours and the vertical clip
 * are captured at queue time: some screens pass a palette that lives on their stack. */
typedef struct {
    int16_t  x, y, w, h, r, clip_y0, clip_y1;
    uint16_t col, outer;
    uint8_t  thick, over;
} FocusRingReq;
#define FOCUS_RING_MAX 8
static FocusRingReq g_focus_q[FOCUS_RING_MAX];
static int          g_focus_qn = 0;

static void focus_ring_paint(uint16_t *fb, const FocusRingReq *q) {
    int pulse = (!g_prefs.reduce_motion && g_focus_pulse > 0) ? g_focus_pulse : 0;
    int o = 2 + q->thick + pulse;
    int r = (q->r < 4 ? 4 : q->r) + o;
    int sy0 = g_clip_y0, sy1 = g_clip_y1;
    g_clip_y0 = q->clip_y0; g_clip_y1 = q->clip_y1;
    if (q->over)
        stroke_rounded(fb, q->x - o - 1, q->y - o - 1, q->w + 2 * o + 2, q->h + 2 * o + 2, r + 1, 1, q->outer);
    stroke_rounded(fb, q->x - o, q->y - o, q->w + 2 * o, q->h + 2 * o, r, q->thick, q->col);
    g_clip_y0 = sy0; g_clip_y1 = sy1;
}

static void draw_focus_ring(uint16_t *fb, const CuratorPalette *P,
                            int x, int y, int w, int h, int r, int over_artwork) {
    FocusRingReq q;
    q.x = (int16_t)x; q.y = (int16_t)y; q.w = (int16_t)w; q.h = (int16_t)h; q.r = (int16_t)r;
    q.clip_y0 = (int16_t)g_clip_y0; q.clip_y1 = (int16_t)g_clip_y1;
    q.col = P->focus; q.outer = P->focus_outer;
    q.thick = (uint8_t)(P->is_hc ? 4 : 3);
    q.over = (uint8_t)(over_artwork ? 1 : 0);
    if (g_focus_qn < FOCUS_RING_MAX) g_focus_q[g_focus_qn++] = q;
    else focus_ring_paint(fb, &q);
}

/* Topmost cursor painted this frame (overlays flush after the screen, so theirs wins). */
static FocusRingReq g_focus_frame_top;
static int          g_focus_frame_has = 0;

/* Paint queued rings. `end_of_frame` = 1 on the last flush of a rendered frame: only then is the
 * snap-in decided, from the topmost ring, so a screen ring and an overlay ring in the same frame can
 * never look like a "move" to each other (that would re-arm the pulse, and the redraw, forever). */
static void focus_ring_flush(uint16_t *fb, int end_of_frame) {
    for (int i = 0; i < g_focus_qn; i++) focus_ring_paint(fb, &g_focus_q[i]);
    if (g_focus_qn > 0) { g_focus_frame_top = g_focus_q[g_focus_qn - 1]; g_focus_frame_has = 1; }
    g_focus_qn = 0;
    if (!end_of_frame) return;
    /* Snap-in when the cursor lands on a different item (a jump, a new size), not when content scrolls
     * under it by a few pixels. The pulse re-arms the redraw for its frames, then everything is still. */
    static int16_t s_last_x = -1, s_last_y = -1, s_last_w = -1, s_last_h = -1;
    if (g_focus_frame_has) {
        const FocusRingReq *q = &g_focus_frame_top;
        int dx = q->x - s_last_x, dy = q->y - s_last_y;
        if (s_last_w >= 0 && !g_prefs.reduce_motion && g_focus_pulse == 0 &&
            (q->w != s_last_w || q->h != s_last_h || dx > 30 || dx < -30 || dy > 30 || dy < -30))
            g_focus_pulse = 4;
        s_last_x = q->x; s_last_y = q->y; s_last_w = q->w; s_last_h = q->h;
    }
    g_focus_frame_has = 0;
}

/* Full-screen modal dim. When the frame skipped the screen behind a large modal (g_modal_bg_flat), the
 * framebuffer is plain canvas, so the dim is one flat colour instead of a per-pixel blend. */
static int g_modal_bg_flat = 0;
static void modal_scrim(uint16_t *fb, const CuratorPalette *P, uint8_t a) {
    if (g_modal_bg_flat) fill_rect(fb, 0, 0, C_W, C_H, blend565(P->canvas, P->scrim, a));
    else                 fill_rect_alpha(fb, 0, 0, C_W, C_H, P->scrim, a);
}

/* Number of rows of height `row` separated by `gap` that fit in `avail` px (the last row needs no gap). */
static inline int fit_rows(int avail, int row, int gap) {
    int n = (avail + gap) / (row + gap);
    return n < 1 ? 1 : n;
}

/* 512-entry O(1) Ellipsized-String Cache (eliminates quadratic re-shaping & double-shaping!) */
#define ELLIP_CACHE_SZ 512
typedef struct {
    uint64_t hash;
    int16_t  max_w;
    uint8_t  role;
    uint8_t  large;
    uint8_t  font_style;
    uint8_t  clipped;
    char     out[160];
} EllipCacheEntry;
static EllipCacheEntry g_ellip_cache[ELLIP_CACHE_SZ];

static inline void ui_trigger_focus_pulse(void) {
    if (!g_prefs.reduce_motion) g_focus_pulse = 5;
}
static inline void ui_trigger_transition(int dir) {
    if (!g_prefs.reduce_motion) { g_trans_frames = 5; g_trans_dir = dir; }
}
static inline void ui_trigger_stage_fade(void) {
    if (!g_prefs.reduce_motion) g_stage_fade = 6;
}

static inline uint64_t ellip_fnv1a(const char *s) {
    uint64_t h = 14695981039346656037ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h ^= (uint64_t)(*p);
        h *= 1099511628211ULL;
    }
    return h;
}

/* Typo-role text helpers (cached ellipsization + zero redundant font-size resets!) */
static void draw_role_text(uint16_t *fb, int x, int y, int max_w,
                           const char *text, uint16_t col, TypoRole role) {
    if (!text || !*text || max_w < 12) return;
    uint64_t h = ellip_fnv1a(text);
    uint32_t slot = (uint32_t)((h ^ ((uint64_t)role * 2654435761ULL) ^ ((uint64_t)(uint32_t)max_w * 40503ULL)) & (ELLIP_CACHE_SZ - 1));
    EllipCacheEntry *ce = &g_ellip_cache[slot];
    uint8_t lg = (uint8_t)(g_prefs.text_large ? 1 : 0);
    uint8_t fs = (uint8_t)(g_prefs.font_style & 7);

    typo_apply(role);
    int use_yclip = (g_clip_y0 > 0 || g_clip_y1 < C_H);
    if (ce->hash == h && ce->max_w == (int16_t)max_w && ce->role == (uint8_t)role && ce->large == lg && ce->font_style == fs) {
        const char *s = (!ce->clipped) ? text : (ce->out[0] ? ce->out : text);
        if (use_yclip) {
            font_draw_text_clipped(fb, C_W, C_H, x, y, s, col, x, g_clip_y0, max_w + 4, g_clip_y1 - g_clip_y0);
        } else if (!ce->clipped || ce->out[0]) {
            font_draw_text(fb, C_W, C_H, x, y, s, col);
        } else {
            font_draw_text_clipped(fb, C_W, C_H, x, y, text, col, x, y - 4, max_w, 40);
        }
        return;
    }

    if (font_measure_text(text) <= max_w) {
        ce->hash = h; ce->max_w = (int16_t)max_w; ce->role = (uint8_t)role;
        ce->large = lg; ce->font_style = fs; ce->clipped = 0; ce->out[0] = '\0';
        if (use_yclip)
            font_draw_text_clipped(fb, C_W, C_H, x, y, text, col, x, g_clip_y0, max_w + 4, g_clip_y1 - g_clip_y0);
        else
            font_draw_text(fb, C_W, C_H, x, y, text, col);
        return;
    }
    /* Binary search for UTF-8 prefix that fits with "..." (O(log N) instead of O(N)!) */
    char buf[156];
    strncpy(buf, text, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    /* Search over the list of UTF-8 character boundaries, not raw byte offsets. Snapping a byte
     * midpoint back to a boundary could land below `lo` and never advance: with `hi` on a
     * continuation byte (any "·", "é", "ç") the old loop spun forever and froze the UI. */
    size_t len = strlen(buf), best = 0;
    uint8_t bnd[160];
    int nb = 0;
    for (size_t i = 1; i <= len; i++) {
        if (i == len || ((unsigned char)buf[i] & 0xC0) != 0x80) bnd[nb++] = (uint8_t)i;
    }
    char tmp[160];
    int lo = 0, hi = nb - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        snprintf(tmp, sizeof(tmp), "%.*s...", (int)bnd[mid], buf);
        if (font_measure_text(tmp) <= max_w) {
            best = bnd[mid];
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    ce->hash = h; ce->max_w = (int16_t)max_w; ce->role = (uint8_t)role;
    ce->large = lg; ce->font_style = fs; ce->clipped = 1;
    if (best > 0) {
        snprintf(ce->out, sizeof(ce->out), "%.*s...", (int)best, buf);
        if (use_yclip)
            font_draw_text_clipped(fb, C_W, C_H, x, y, ce->out, col, x, g_clip_y0, max_w + 4, g_clip_y1 - g_clip_y0);
        else
            font_draw_text(fb, C_W, C_H, x, y, ce->out, col);
    } else {
        ce->out[0] = '\0';
        if (use_yclip)
            font_draw_text_clipped(fb, C_W, C_H, x, y, text, col, x, g_clip_y0, max_w, g_clip_y1 - g_clip_y0);
        else
            font_draw_text_clipped(fb, C_W, C_H, x, y, text, col, x, y - 4, max_w, 40);
    }
}

/* Typo-role multi-line wrapped text (with optional max_lines; 0 = unlimited, clipped to [clip_y0, clip_y1]) */
/* A selectable menu command carries the cursor; its entire original hit area stays active. */
static void draw_menu_command(uint16_t *fb, const CuratorPalette *P, int x, int y,
                              int w, int h, const char *label, int focus, TypoRole role,
                              int primary, int artwork) {
    /* Solid console-style key: primary = accent cap, secondary = raised cap, both with a 2 px darker
     * bottom lip so they read as pressable over any background (photography included). Focus is the
     * shared cursor ring around the key. */
    if (w < 16 || h < 12) return;
    int r = h >= 28 ? 8 : 6;
    uint16_t cap = primary ? P->accent : (focus ? P->raised : P->surface);
    uint16_t ink = primary ? P->on_accent : P->text;
    uint16_t lip = blend565(cap, P->is_dark ? RGB565(0, 0, 0) : P->text, P->is_dark ? 120 : 70);
    if (P->is_hc) lip = P->border;
    fill_rounded(fb, x, y + 2, w, h - 2, r, lip, 255);
    fill_rounded(fb, x, y, w, h - 2, r, cap, 255);
    if (!primary) stroke_rounded(fb, x, y, w, h - 2, r, 1, P->is_hc ? P->border : P->separator);
    int width = w - 16;
    int tw = typo_measure(role, label);
    if (tw > width) tw = width;
    int tx = x + (w - tw) / 2;
    int ty = y + (h - 2 - typo_spec(role).line_h) / 2;
    draw_role_text(fb, tx, ty, width, label, (primary || focus) ? ink : P->text2, role);
    if (focus) draw_focus_ring(fb, P, x, y, w, h, r, artwork);
}

static void draw_primary_btn_ex(uint16_t *fb, const CuratorPalette *P, int x, int y,
                                int w, int h, const char *label, int focus, TypoRole role, int artwork) {
    draw_menu_command(fb, P, x, y, w, h, label, focus, role, 1, artwork);
}

static void draw_primary_btn(uint16_t *fb, const CuratorPalette *P, int x, int y,
                             int w, int h, const char *label, int focus, int text_scale) {
    (void)text_scale;
    draw_menu_command(fb, P, x, y, w, h, label, focus, TYPE_ACTION, 1, 0);
}

static void draw_secondary_btn(uint16_t *fb, const CuratorPalette *P, int x, int y,
                               int w, int h, const char *label, int focus, int text_scale) {
    (void)text_scale;
    draw_menu_command(fb, P, x, y, w, h, label, focus, TYPE_ACTION, 0, 0);
}

static int draw_role_wrapped(uint16_t *fb, int x, int y, int max_w, int max_lines,
                             const char *text, uint16_t col, TypoRole role,
                             int clip_y0, int clip_y1) {
    if (!text || !*text || max_w < 40) return 0;
    TypoSpec sp = typo_spec(role);
    typo_apply(role);
    int cur_y = y, lines = 0;
    const char *p = text;
    while (*p && (max_lines <= 0 || lines < max_lines)) {
        if (p[0] == '|' && p[1] == '|') { p += 2; cur_y += sp.line_h / 2 + 2; continue; }
        if (*p == '\n') { p++; cur_y += 2; continue; }
        char line[256] = "";
        int line_len = 0;
        while (*p && *p != '\n') {
            if (p[0] == '|' && p[1] == '|') break;
            if (line_len == 0 && *p == ' ') { p++; continue; }
            const char *wstart = p;
            while (*p && *p != ' ' && *p != '\n' && !(p[0] == '|' && p[1] == '|')) p++;
            int wlen = (int)(p - wstart);
            if (wlen <= 0) break;
            char cand[256];
            if (line_len == 0) snprintf(cand, sizeof(cand), "%.*s", wlen, wstart);
            else               snprintf(cand, sizeof(cand), "%s %.*s", line, wlen, wstart);
            if (font_measure_text(cand) <= max_w || line_len == 0) {
                strncpy(line, cand, sizeof(line) - 1);
                line[sizeof(line) - 1] = '\0';
                line_len = (int)strlen(line);
                if (*p == ' ') p++;
            } else {
                p = wstart;
                break;
            }
        }
        if (line_len > 0) {
            if (cur_y + sp.line_h > clip_y0 && cur_y < clip_y1) {
                font_draw_text_clipped(fb, C_W, C_H, x, cur_y, line, col,
                                       x, clip_y0, max_w + 4, clip_y1 - clip_y0);
            }
            cur_y += sp.line_h;
            lines++;
        }
        if (*p == '\n') p++;
    }
    font_set_render_scale(100);
    return cur_y - y;
}

/* Clean text helper that ellipsizes gracefully without breaking UTF-8 accents */
static __attribute__((unused)) void draw_text_ellipsized(uint16_t *fb, int x, int y, int max_w,
                                 const char *text, uint16_t col, int scale) {
    if (!text || !*text || max_w < 12) return;
    font_set_render_scale(scale);
    if (font_measure_text(text) <= max_w) {
        font_draw_text(fb, C_W, C_H, x, y, text, col);
        font_set_render_scale(100);
        return;
    }
    char buf[256];
    strncpy(buf, text, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    size_t len = strlen(buf);
    while (len > 3) {
        /* Step back cleanly over UTF-8 continuation bytes */
        len--;
        while (len > 0 && ((unsigned char)buf[len] & 0xC0) == 0x80) len--;
        buf[len] = '\0';
        char tmp[260];
        snprintf(tmp, sizeof(tmp), "%s...", buf);
        if (font_measure_text(tmp) <= max_w) {
            font_draw_text(fb, C_W, C_H, x, y, tmp, col);
            font_set_render_scale(100);
            return;
        }
    }
    font_draw_text_clipped(fb, C_W, C_H, x, y, text, col, x, y - 4, max_w, 36);
    font_set_render_scale(100);
}

/* Word-wrapped multiline reader (for Game Details stories & Museum exhibits!).
 * Returns total Y height consumed. Supports "||" paragraph breaks. */
static __attribute__((unused)) int draw_wrapped_text(uint16_t *fb, int x, int y, int max_w, int max_lines,
                             int line_h, const char *text, uint16_t col, int scale) {
    if (!text || !*text || max_w < 40 || max_lines <= 0) return 0;
    font_set_render_scale(scale);
    int lines_drawn = 0;
    int cur_y = y;
    const char *p = text;

    while (*p && lines_drawn < max_lines) {
        /* Handle explicit "||" paragraph break */
        if (p[0] == '|' && p[1] == '|') {
            p += 2;
            cur_y += line_h / 2;
            continue;
        }
        char line[256] = "";
        int line_len = 0;
        while (*p) {
            if (p[0] == '|' && p[1] == '|') break;
            /* Skip leading spaces at start of line */
            if (line_len == 0 && *p == ' ') { p++; continue; }
            /* Grab next word */
            const char *wstart = p;
            while (*p && *p != ' ' && !(p[0] == '|' && p[1] == '|')) p++;
            int wlen = (int)(p - wstart);
            if (wlen <= 0) break;

            char cand[256];
            if (line_len == 0)
                snprintf(cand, sizeof(cand), "%.*s", wlen, wstart);
            else
                snprintf(cand, sizeof(cand), "%s %.*s", line, wlen, wstart);

            if (font_measure_text(cand) <= max_w || line_len == 0) {
                strncpy(line, cand, sizeof(line) - 1);
                line[sizeof(line) - 1] = '\0';
                line_len = (int)strlen(line);
                if (*p == ' ') p++;
            } else {
                p = wstart; /* put word back for next line */
                break;
            }
        }
        if (line_len > 0) {
            font_draw_text_clipped(fb, C_W, C_H, x, cur_y, line, col, x, cur_y - 4, max_w + 4, line_h + 6);
            cur_y += line_h;
            lines_drawn++;
        }
    }
    font_set_render_scale(100);
    return cur_y - y;
}

/* Viewport-clipped scrollable wrapped text (supports '\n' and "||" breaks).
 * Always returns total virtual height in px so callers know exact scroll max! */
static __attribute__((unused)) int draw_wrapped_text_vp(uint16_t *fb, int x, int y, int max_w, int line_h,
                                const char *text, uint16_t col, int scale,
                                int clip_y0, int clip_y1) {
    if (!text || !*text || max_w < 40) return 0;
    font_set_render_scale(scale);
    int cur_y = y;
    const char *p = text;

    while (*p) {
        if (p[0] == '|' && p[1] == '|') {
            p += 2;
            cur_y += line_h / 2 + 2;
            continue;
        }
        if (*p == '\n') {
            p++;
            cur_y += 2;
            continue;
        }
        char line[256] = "";
        int line_len = 0;
        while (*p && *p != '\n') {
            if (p[0] == '|' && p[1] == '|') break;
            if (line_len == 0 && *p == ' ') { p++; continue; }
            const char *wstart = p;
            while (*p && *p != ' ' && *p != '\n' && !(p[0] == '|' && p[1] == '|')) p++;
            int wlen = (int)(p - wstart);
            if (wlen <= 0) break;

            char cand[256];
            if (line_len == 0)
                snprintf(cand, sizeof(cand), "%.*s", wlen, wstart);
            else
                snprintf(cand, sizeof(cand), "%s %.*s", line, wlen, wstart);

            if (font_measure_text(cand) <= max_w || line_len == 0) {
                strncpy(line, cand, sizeof(line) - 1);
                line[sizeof(line) - 1] = '\0';
                line_len = (int)strlen(line);
                if (*p == ' ') p++;
            } else {
                p = wstart;
                break;
            }
        }
        if (line_len > 0) {
            if (cur_y + line_h > clip_y0 && cur_y < clip_y1) {
                font_draw_text_clipped(fb, C_W, C_H, x, cur_y, line, col,
                                       x, clip_y0, max_w + 4, clip_y1 - clip_y0);
            }
            cur_y += line_h;
        }
        if (*p == '\n') p++;
    }
    font_set_render_scale(100);
    return cur_y - y;
}

/* Sleek matte scrollbar indicator (only shown when content overflows viewport) */
static void draw_scrollbar(uint16_t *fb, const CuratorPalette *P,
                           int x, int y, int h, int scroll_px, int content_h, int view_h) {
    if (content_h <= view_h || h < 20) return;
    fill_rounded(fb, x, y, 5, h, 2, P->separator, 255);
    int thumb_h = (h * view_h) / content_h;
    if (thumb_h < 18) thumb_h = 18;
    if (thumb_h > h) thumb_h = h;
    int max_scroll = content_h - view_h;
    int sp = scroll_px < 0 ? 0 : (scroll_px > max_scroll ? max_scroll : scroll_px);
    int thumb_y = y + ((h - thumb_h) * sp) / (max_scroll > 0 ? max_scroll : 1);
    fill_rounded(fb, x, thumb_y, 5, thumb_h, 2, P->accent, 255);
}

/* Viewport-clipped section heading inside scrollable cards */
static int draw_section_hdr_vp(uint16_t *fb, const CuratorPalette *P,
                               int x, int y, int w, const char *label, uint16_t col,
                               int scale, int clip_y0, int clip_y1) {
    if (y + 20 > clip_y0 && y < clip_y1) {
        if (y - 3 >= clip_y0 && y - 3 < clip_y1)
            fill_rect(fb, x, y - 3, w, 1, P->separator);
        font_set_render_scale(scale);
        font_draw_text_clipped(fb, C_W, C_H, x, y + 1, label, col,
                               x, clip_y0, w, clip_y1 - clip_y0);
        font_set_render_scale(100);
    }
    return 22;
}

/* ---- Unified Geometric Icon Family (14x14 crisp vector-style primitives) ---- */
static void icon_play(uint16_t *fb, int x, int y, uint16_t col) {
    /* Crisp right-pointing ▶ play triangle */
    for (int i = 0; i < 9; i++) {
        int h = 11 - (i * 10) / 8;
        if (h < 1) h = 1;
        int yy = y + 6 - h / 2;
        for (int j = 0; j < h; j++) put_px(fb, x + 2 + i, yy + j, col);
    }
}

static void icon_star(uint16_t *fb, int x, int y, uint16_t col, int filled) {
    /* Clean 12x12 diamond-star badge */
    int cx = x + 6, cy = y + 6;
    for (int dy = -5; dy <= 5; dy++) {
        for (int dx = -5; dx <= 5; dx++) {
            int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
            int in = (adx + ady <= 5) || (adx <= 1 && ady <= 5) || (ady <= 1 && adx <= 5);
            if (!in) continue;
            if (filled || adx + ady >= 4) put_px(fb, cx + dx, cy + dy, col);
        }
    }
}

static __attribute__((unused)) void icon_check(uint16_t *fb, int x, int y, uint16_t col) {
    for (int i = 0; i < 4; i++) {
        put_px(fb, x + 2 + i, y + 6 + i, col);
        put_px(fb, x + 2 + i, y + 7 + i, col);
    }
    for (int i = 0; i < 7; i++) {
        put_px(fb, x + 5 + i, y + 9 - i, col);
        put_px(fb, x + 5 + i, y + 10 - i, col);
    }
}

static void icon_book(uint16_t *fb, int x, int y, uint16_t col) {
    stroke_rounded(fb, x + 1, y + 2, 6, 10, 1, 1, col);
    stroke_rounded(fb, x + 6, y + 2, 6, 10, 1, 1, col);
}

static void icon_search(uint16_t *fb, int x, int y, uint16_t col) {
    stroke_rounded(fb, x + 1, y + 1, 9, 9, 4, 2, col);
    for (int i = 0; i < 4; i++) {
        put_px(fb, x + 8 + i, y + 8 + i, col);
        put_px(fb, x + 9 + i, y + 8 + i, col);
    }
}

static __attribute__((unused)) void icon_lock(uint16_t *fb, int x, int y, uint16_t col) {
    stroke_rounded(fb, x + 3, y + 1, 6, 6, 3, 1, col);
    fill_rounded(fb, x + 2, y + 6, 8, 6, 2, col, 255);
}

/* Crisp mini Brazil flag indicator (used on translated game details, NOT in language selector!) */
static void draw_mini_br_flag(uint16_t *fb, int x, int y, int w, int h) {
    if (w < 12 || h < 8) return;
    uint16_t c_g = RGB565(0, 156, 59), c_y = RGB565(255, 223, 0),
             c_b = RGB565(0, 39, 118), c_w = RGB565(255, 255, 255);
    stroke_rounded(fb, x - 1, y - 1, w + 2, h + 2, 2, 1, c_w);
    float cx = (w - 1) * 0.5f, cy = (h - 1) * 0.5f;
    float rx = w * 0.40f, ry = h * 0.39f, gr = h * 0.27f;
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            float dx = i - cx, dy = j - cy;
            uint16_t c = c_g;
            if ((fabsf(dx) / rx + fabsf(dy) / ry) <= 1.0f) {
                c = c_y;
                if (dx * dx + dy * dy <= gr * gr) {
                    c = c_b;
                    if (fabsf(dy - (dx * 0.22f - gr * 0.08f)) <= 0.72f) c = c_w;
                }
            }
            put_px(fb, x + i, y + j, c);
        }
    }
}

/* Restrained geometric cartridge/console motif for Missing-Art fallbacks & Console headers */
static __attribute__((unused)) void draw_platform_motif(uint16_t *fb, const CuratorPalette *P,
                                const char *plat, int x, int y, int w, int h) {
    uint16_t acc = platform_accent_color(plat, P->is_dark);
    fill_rounded(fb, x, y, w, h, 8, P->raised, 255);
    /* Top platform accent stripe */
    fill_rounded(fb, x + 8, y + 8, w - 16, 4, 2, acc, 255);
    /* Minimal cartridge / handheld silhouette centered in upper half */
    int cw = w / 2; if (cw > 64) cw = 64; if (cw < 28) cw = 28;
    int ch = cw * 3 / 4;
    int cx = x + (w - cw) / 2;
    int cy = y + h / 2 - ch / 2 - 8;
    stroke_rounded(fb, cx, cy, cw, ch, 5, 2, acc);
    fill_rect(fb, cx + 6, cy + 6, cw - 12, ch / 2 - 4, blend565(P->raised, acc, 70));
    /* Subtle grip ridges */
    for (int i = 0; i < 3; i++)
        fill_rect(fb, cx + 8, cy + ch - 10 + i * 3, cw - 16, 1, acc);
}

/* Face-button sprites use a pixel alphabet that remains readable at native resolution. */
static int draw_face_command(uint16_t *fb, const CuratorPalette *P, int x, int y,
                             char letter, const char *label, int prominent, int max_w) {
    static const struct { char letter; uint8_t pixels[7]; uint16_t color; } faces[] = {
        { 'A', {14,17,17,31,17,17,17}, RGB565(247,135,114) },
        { 'B', {30,17,17,30,17,17,30}, RGB565(249,207,105) },
        { 'X', {17,17,10,4,10,17,17},  RGB565(137,192,248) },
        { 'Y', {17,17,10,4,4,4,4},     RGB565(143,214,149) }
    };
    int i = 0;
    while (i < 3 && faces[i].letter != letter) i++;
    int size = prominent ? 24 : 18;
    int scale = prominent ? 2 : 1;
    uint16_t face = P->is_hc ? P->text : faces[i].color;
    uint16_t ink = P->is_hc ? P->canvas : RGB565(23,24,28);
    fill_rounded(fb, x, y + 2, size, size, size / 2, blend565(face, ink, 150), 255);
    fill_rounded(fb, x, y, size, size, size / 2, face, 255);
    int gx = x + (size - 5 * scale) / 2, gy = y + (size - 7 * scale) / 2;
    for (int r = 0; r < 7; r++)
        for (int c = 0; c < 5; c++)
            if (faces[i].pixels[r] & (16 >> c))
                fill_rect(fb, gx + c * scale, gy + r * scale, scale, scale, ink);
    TypoRole role = prominent ? TYPE_ACTION : TYPE_META;
    int lx = x + size + (prominent ? 8 : 5);
    int ty = y + (size - typo_spec(role).line_h) / 2;
    int width = max_w - (lx - x);
    draw_role_text(fb, lx, ty, width, label, prominent ? P->text : P->text2, role);
    int tw = typo_measure(role, label);
    return lx + (tw < width ? tw : width) + 12;
}

static int draw_action_hint(uint16_t *fb, const CuratorPalette *P,
                            int x, int y, const char *glyph, const char *label) {
    if (glyph[0] && !glyph[1] && strchr("ABXY", glyph[0]))
        return draw_face_command(fb, P, x, y, glyph[0], label, 0, C_W - x);
    typo_apply(TYPE_BADGE);
    int gtw = font_measure_text(glyph);
    int gw = gtw + 10;
    if (gw < 20) gw = 20;
    fill_rounded(fb, x, y + 2, gw, 18, 3, P->border, 255);
    fill_rounded(fb, x, y, gw, 18, 3, P->raised, 255);
    if (P->is_hc) stroke_rounded(fb, x, y, gw, 18, 3, 1, P->border);
    int bl = 0, ch = 0;
    font_cap_metrics(&bl, &ch);
    int gty = y + (18 - ch) / 2 - (bl - ch);
    font_draw_text(fb, C_W, C_H, x + (gw - gtw) / 2, gty, glyph, P->text);

    typo_apply(TYPE_META);
    int lx = x + gw + 5;
    font_cap_metrics(&bl, &ch);
    int lty = y + (18 - ch) / 2 - (bl - ch);
    font_draw_text(fb, C_W, C_H, lx, lty, label, P->text2);
    int lw = font_measure_text(label);
    font_set_render_scale(100);
    return lx + lw + 12;
}

/* ============================================================================
 * STAGE 1 ROLE-BASED CONSOLE VISUAL PRIMITIVES (Zero Heap Allocations!)
 * Distinct visual grammar for PLAY, DISCOVER, and LEARN modes.
 * ============================================================================ */

/* Shared focus treatment for screen-level components. */
static void draw_focus_frame(uint16_t *fb, const CuratorPalette *P,
                             int x, int y, int w, int h, int r, int over_artwork) {
    draw_focus_ring(fb, P, x, y, w, h, r, over_artwork);
}

/* A continuous index strip for navigation in system and editorial screens. */
static void draw_index_tab(uint16_t *fb, const CuratorPalette *P, int x, int y, int w, int h,
                           const char *label, int active, int focused) {
    if (active) {
        fill_rect(fb, x, y, w, h, P->raised);
        fill_rect(fb, x, y + h - 3, w, 3, P->accent);
    }
    if (focused) draw_focus_ring(fb, P, x, y, w, h, 2, 0);
    draw_role_text(fb, x + 5, y + (h - typo_spec(TYPE_ACTION).line_h)/2,
                   w - 10, label, active ? P->text : P->text2, TYPE_ACTION);
}

/* Fast integer atmospheric horizontal/vertical stage gradient (ZERO live blur, pure RGB565!) */
static void draw_atmos_stage(uint16_t *fb, const CuratorPalette *P,
                             int x, int y, int w, int h, uint16_t tint_col) {
    if (P->is_hc || g_prefs.static_bg) {
        fill_rect(fb, x, y, w, h, P->surface);
        return;
    }
    uint16_t top_col = blend565(P->surface, tint_col, P->is_dark ? 58 : 28);
    uint16_t mid_col = blend565(P->canvas,  tint_col, P->is_dark ? 28 : 14);
    for (int dy = 0; dy < h; dy++) {
        int py = y + dy;
        if (py < 0 || py >= C_H) continue;
        uint8_t t = (uint8_t)((dy * 255) / (h > 1 ? h - 1 : 1));
        uint16_t row_col = (t < 150) ? blend565(top_col, mid_col, (uint8_t)((t * 255) / 150))
                                     : blend565(mid_col, P->canvas, (uint8_t)(((t - 150) * 255) / 105));
        int x0 = x < 0 ? 0 : x;
        int x1 = x + w > C_W ? C_W : x + w;
        uint16_t *row = fb + py * C_W + x0;
        for (int xx = x0; xx < x1; xx++) *row++ = row_col;
    }
}

/* ShelfHeading: Clean console shelf header with subtle active accent tick & right progress counter */
static void draw_shelf_heading(uint16_t *fb, const CuratorPalette *P,
                               int x, int y, const char *title, const char *counter, int focused) {
    if (focused) fill_rounded(fb, x, y + 3, 4, 15, 2, P->accent, 255);
    draw_role_text(fb, focused ? x + 10 : x, y, C_W - x - 90, title, focused ? P->text : P->text2, TYPE_ACTION);
    if (counter && counter[0] && focused) {
        int cw = typo_measure(TYPE_BADGE, counter);
        draw_role_text(fb, C_W - 18 - cw, y + 3, cw + 4, counter, P->accent, TYPE_BADGE);
    }
}

/* Clean wrapped text that NEVER leaves a truncated mid-word or dangling preposition when max_lines hits! */
static int draw_role_wrapped_clean(uint16_t *fb, int x, int y, int max_w, int max_lines,
                                   const char *text, uint16_t col, TypoRole role,
                                   int clip_y0, int clip_y1) {
    if (!text || !*text || max_w < 40) return 0;
    TypoSpec sp = typo_spec(role);
    typo_apply(role);
    int cur_y = y, lines = 0;
    const char *p = text;
    while (*p && (max_lines <= 0 || lines < max_lines)) {
        if (p[0] == '|' && p[1] == '|') { p += 2; cur_y += sp.line_h / 2 + 2; continue; }
        if (*p == '\n') { p++; cur_y += 2; continue; }
        char line[256] = "";
        int line_len = 0;
        while (*p && *p != '\n') {
            if (p[0] == '|' && p[1] == '|') break;
            if (line_len == 0 && *p == ' ') { p++; continue; }
            const char *wstart = p;
            while (*p && *p != ' ' && *p != '\n' && !(p[0] == '|' && p[1] == '|')) p++;
            int wlen = (int)(p - wstart);
            if (wlen <= 0) break;
            char cand[256];
            if (line_len == 0) snprintf(cand, sizeof(cand), "%.*s", wlen, wstart);
            else               snprintf(cand, sizeof(cand), "%s %.*s", line, wlen, wstart);
            if (font_measure_text(cand) <= max_w || line_len == 0) {
                strncpy(line, cand, sizeof(line) - 1);
                line[sizeof(line) - 1] = '\0';
                line_len = (int)strlen(line);
                if (*p == ' ') p++;
            } else {
                p = wstart;
                break;
            }
        }
        /* If this is the final allowed line and more text remains, cleanly ellipsize without dangling connectors */
        if (max_lines > 0 && lines + 1 == max_lines && *p != '\0') {
            while (*p == ' ' || *p == '\n') p++;
            if (*p != '\0' && line_len > 0) {
                /* Trim trailing punctuation/spaces and short dangling connectors ("e", "de", "da", "do", "dos", "a", "o", "em") */
                for (int trim = 0; trim < 3 && line_len > 8; trim++) {
                    while (line_len > 0 && (line[line_len - 1] == ' ' || line[line_len - 1] == ',' ||
                                            line[line_len - 1] == ';' || line[line_len - 1] == '-'))
                        line[--line_len] = '\0';
                    const char *sp_last = strrchr(line, ' ');
                    if (!sp_last) break;
                    const char *lw = sp_last + 1;
                    int drop = (strlen(lw) <= 2 || strcasecmp(lw, "dos") == 0 || strcasecmp(lw, "das") == 0 ||
                                strcasecmp(lw, "com") == 0 || strcasecmp(lw, "que") == 0 || strcasecmp(lw, "the") == 0 ||
                                strcasecmp(lw, "and") == 0 || strcasecmp(lw, "for") == 0);
                    char test[264];
                    snprintf(test, sizeof(test), "%s...", line);
                    if (!drop && font_measure_text(test) <= max_w) break;
                    line_len = (int)(sp_last - line);
                    line[line_len] = '\0';
                }
                while (line_len > 0 && (line[line_len - 1] == ' ' || line[line_len - 1] == ',' || line[line_len - 1] == '.'))
                    line[--line_len] = '\0';
                if (line_len + 4 < (int)sizeof(line)) strcat(line, "...");
            }
        }
        if (line_len > 0) {
            if (cur_y + sp.line_h > clip_y0 && cur_y < clip_y1) {
                font_draw_text_clipped(fb, C_W, C_H, x, cur_y, line, col,
                                       x, clip_y0, max_w + 4, clip_y1 - clip_y0);
            }
            cur_y += sp.line_h;
            lines++;
        }
        if (*p == '\n') p++;
    }
    font_set_render_scale(100);
    return cur_y - y;
}

/* SourceReference: Compact, readable editorial attribution pill (no bulky box!) */
static int draw_source_ref(uint16_t *fb, const CuratorPalette *P,
                           int x, int y, int w, const char *badge, const char *detail,
                           int is_wiki, int clip_y0, int clip_y1) {
    int h = 22;
    if (y + h > clip_y0 && y < clip_y1) {
        int bx = x;
        if (badge && badge[0]) {
            int bw = typo_measure(TYPE_BADGE, badge) + 14;
            fill_rounded(fb, bx, y, bw, 19, 5, is_wiki ? P->raised : P->positive_bg, 255);
            draw_role_text(fb, bx + 7, y + 2, bw - 10, badge, is_wiki ? P->text2 : P->positive, TYPE_BADGE);
            bx += bw + 8;
        }
        if (detail && detail[0] && bx < x + w - 40) {
            draw_role_text(fb, bx, y + 2, (x + w) - bx, detail, P->text2, TYPE_BADGE);
        }
    }
    return h + 4;
}

/* ReviewExcerpt: Distinct editorial opinion block (left accent bar, right score pill, quiet source) */
static int draw_review_excerpt(uint16_t *fb, const CuratorPalette *P,
                               int x, int y, int w,
                               const char *kind_lbl, const char *pub, unsigned year,
                               const char *score, const char *edition, const char *via_tag,
                               const char *body, int clip_y0, int clip_y1) {
    /* Measure body height cleanly first so we can draw the subtle background wash + left bar */
    int pad_x = 14, inner_w = w - pad_x - 12;
    int body_h = 0;
    if (body && body[0]) {
        /* Fast line count via dry-run outside clip range */
        body_h = draw_role_wrapped(fb, x + pad_x, -9999, inner_w, 0, body, P->text, TYPE_BODY, -1, 0);
    }
    int has_prov = ((edition && edition[0]) || (via_tag && via_tag[0]));
    int total_h = 10 + 24 + (body_h ? body_h + 6 : 0) + (has_prov ? 18 : 0) + 8;

    if (y + total_h > clip_y0 && y < clip_y1) {
        int y0 = y < clip_y0 ? clip_y0 : y;
        int y1 = (y + total_h) > clip_y1 ? clip_y1 : (y + total_h);
        if (y1 > y0) {
            fill_rect(fb, x, y0, w, y1 - y0, P->surface);
            uint16_t bar_c = (score && score[0]) ? P->positive : P->accent;
            fill_rect(fb, x, y0, 3, y1 - y0, bar_c);
            if (P->is_hc) stroke_rounded(fb, x, y0, w, y1 - y0, 4, 1, P->border);
        }
        /* Top row: Publication + Year on left, crisp Score pill on right */
        int sc_w = 0;
        if (score && score[0]) {
            sc_w = typo_measure(TYPE_ACTION, score) + 18;
            if (y + 8 >= clip_y0 && y + 30 <= clip_y1) {
                fill_rounded(fb, x + w - 12 - sc_w, y + 8, sc_w, 24, 6, P->positive_bg, 255);
                if (P->is_hc) stroke_rounded(fb, x + w - 12 - sc_w, y + 8, sc_w, 24, 6, 1, P->positive);
                draw_role_text(fb, x + w - 12 - sc_w + 9, y + 11, sc_w - 14, score, P->positive, TYPE_ACTION);
            }
        }
        char pub_hdr[128];
        if (pub && pub[0] && year > 0) snprintf(pub_hdr, sizeof(pub_hdr), "%s  ·  %u", pub, year);
        else if (pub && pub[0])        snprintf(pub_hdr, sizeof(pub_hdr), "%s", pub);
        else                           snprintf(pub_hdr, sizeof(pub_hdr), "%s", kind_lbl ? kind_lbl : "");
        if (y + 10 >= clip_y0 && y + 30 <= clip_y1)
            draw_role_text(fb, x + pad_x, y + 10, inner_w - (sc_w ? sc_w + 10 : 0), pub_hdr, P->text, TYPE_ACTION);

        int cy = y + 36;
        if (body && body[0]) {
            cy += draw_role_wrapped(fb, x + pad_x, cy, inner_w, 0, body, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 6;
        }
        if (has_prov && cy + 16 > clip_y0 && cy < clip_y1) {
            char prov[160];
            snprintf(prov, sizeof(prov), "%s%s%s%s%s",
                     (kind_lbl && kind_lbl[0]) ? kind_lbl : "",
                     (kind_lbl && kind_lbl[0] && edition && edition[0]) ? " · " : "",
                     (edition && edition[0]) ? edition : "",
                     (via_tag && via_tag[0]) ? " · " : "",
                     (via_tag && via_tag[0]) ? via_tag : "");
            draw_role_text(fb, x + pad_x, cy, inner_w, prov, P->text2, TYPE_BADGE);
        }
    }
    return total_h + 10;
}

#endif /* CURATOR_DRAW_H */
