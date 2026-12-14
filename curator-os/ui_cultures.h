/*
 * ui_cultures.h — ATLAS CULTURAL & SOCIOECONÔMICO DOS GAMES
 *   4 Worlds · 300 Verified Regional Classics · 24 Archival Documentary Photo Interludes · 4 Full-Bleed Room/Street Backdrops
 *
 *   World 0: 🇧🇷 Brasil             (80 games + 6 documentary photos)
 *   World 1: 🇯🇵 Japão              (85 games + 6 documentary photos)
 *   World 2: 🇺🇸 América (EUA)      (75 games + 6 documentary photos)
 *   World 3: 🏴‍☠️ Pirataria & Clones (60 games + 6 documentary photos)
 *
 * Navigation (Two-Zone D-Pad + Chapter Jump):
 *   - [UP] / [L1]/[R1] : Switch between the 4 Flag Country Tabs (Brasil, Japão, América, Pirataria)
 *   - [LEFT]/[RIGHT]   : Glide through games & interleaved 1990s documentary photographs
 *   - [L2]/[R2]        : Chapter Jump directly between Documentary Photo Interludes
 *   - [A]              : Launch Game (or open Full Photo Essay when on a Photo Interlude)
 *   - [X] or [DOWN]    : Enter Full-Screen Scrollable Deep Read (5 chapters + Socio-Economic Context + Real X Voices!)
 *   - [Y]              : Full Game Dossier (SCR_DETAILS)
 *   - [B]              : Exit Deep Read -> Back to Museum
 */
#ifndef UI_CULTURES_H
#define UI_CULTURES_H

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "cultural_atlas_data.h"

#define CULT_WORLD_COUNT 4
#define CULT_MAX_WORLD   128

static int g_cult_world      = 0; /* 0=Brasil, 1=Japão, 2=América, 3=Pirataria */
static int g_cult_sel        = 0; /* selected timeline stop (game OR documentary photo) */
static int g_cult_focus_bar  = 0; /* 0=Timeline/Stage, 1=Top Flag Country Switcher Bar */
static int g_cult_deep       = 0; /* 0=Browse, 1=Scrollable Deep Read */
static int g_cult_scroll     = 0;
static int g_cult_max_sc     = 0;

static int g_cult_resolved_idx[CULT_MAX_WORLD];
static int g_cult_resolved_gi[CULT_MAX_WORLD]; /* -1 for Documentary Photo Interludes */
static int g_cult_resolved_cnt   = 0;
static int g_cult_resolved_world = -1;
static int g_cult_game_counts[CULT_WORLD_COUNT] = {0, 0, 0, 0};
static int g_cult_counts_ready   = 0;

/* Cached full-bleed 320x240 documentary backdrop for the active country */
static uint16_t *g_cult_bg_px    = NULL;
static uint16_t  g_cult_bg_w     = 0;
static uint16_t  g_cult_bg_h     = 0;
static int       g_cult_bg_world = -1;

static void cultures_free_bg(void) {
    free(g_cult_bg_px);
    g_cult_bg_px = NULL;
    g_cult_bg_w = 0;
    g_cult_bg_h = 0;
    g_cult_bg_world = -1;
}

static void cultures_ensure_bg(int world) {
    if (g_cult_bg_world == world) return;
    cultures_free_bg();
    g_cult_bg_world = world;
    const char *stems[CULT_WORLD_COUNT] = {
        "cult_bg_brazil", "cult_bg_japan", "cult_bg_america", "cult_bg_piracy"
    };
    char fs[384];
    snprintf(fs, sizeof(fs), "%s/frogui/curator/r565_editorial/%s.r565",
             SD_ROOT, stems[world % CULT_WORLD_COUNT]);
    size_t nb = 0;
    if (res_load_r565_file(fs, 200u * 1024u, &g_cult_bg_px, &g_cult_bg_w, &g_cult_bg_h, &nb) != RES_ST_READY) {
        g_cult_bg_px = NULL;
    }
}

/* Fast 2x upscale blit of the country's 1990s documentary room/street photograph (<0.4 ms) */
static void cultures_draw_backdrop(const CuratorPalette *P, uint16_t wacc) {
    cultures_ensure_bg(g_cult_world);
    if (g_cult_bg_px && g_cult_bg_w == 320 && g_cult_bg_h == 240) {
        for (int y = 0; y < C_H; y++) {
            const uint16_t *srow = g_cult_bg_px + (y >> 1) * 320;
            uint16_t *drow = g_fb + y * C_W;
            for (int x = 0; x < 320; x++) {
                uint16_t px = srow[x];
                drow[x * 2]     = px;
                drow[x * 2 + 1] = px;
            }
        }
        /* Atmospheric dark scrim preserving rich 1990s photography while keeping 18px copy razor sharp */
        fill_rect_alpha(g_fb, 0, 86, C_W, 264, RGB565(10, 12, 18), 182);
        fill_rect_alpha(g_fb, 0, 350, C_W, C_H - 350, RGB565(10, 12, 16), 215);
    } else {
        fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);
        draw_atmos_stage(g_fb, P, 0, 86, C_W, 264, wacc);
    }
}

/* Native crisp pixel-art National Flags (22x14 px) — zero emoji font glitches! */
static void cult_draw_flag(int world, int x, int y, int w, int h) {
    if (world == 0) {
        /* BRAZIL: Green field, yellow diamond, navy globe + white equatorial band */
        fill_rect(g_fb, x, y, w, h, RGB565(0, 156, 59));
        int cx = x + w / 2, cy = y + h / 2;
        int rx = (w - 4) / 2, ry = (h - 2) / 2;
        for (int dy = -ry; dy <= ry; dy++) {
            int span = (ry > 0) ? (rx * (ry - abs(dy))) / ry : 0;
            if (span > 0) fill_rect(g_fb, cx - span, cy + dy, span * 2 + 1, 1, RGB565(255, 223, 0));
        }
        int r = (h >= 14) ? 3 : 2;
        for (int dy = -r; dy <= r; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                if (dx * dx + dy * dy <= r * r) {
                    uint16_t c = (dy == 0) ? RGB565(255, 255, 255) : RGB565(0, 39, 118);
                    g_fb[(cy + dy) * C_W + (cx + dx)] = c;
                }
            }
        }
    } else if (world == 1) {
        /* JAPAN: Pure white field + crimson rising sun disc */
        fill_rect(g_fb, x, y, w, h, RGB565(248, 248, 248));
        int cx = x + w / 2, cy = y + h / 2;
        int r = (h >= 14) ? 4 : 3;
        for (int dy = -r; dy <= r; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                if (dx * dx + dy * dy <= r * r) {
                    g_fb[(cy + dy) * C_W + (cx + dx)] = RGB565(188, 0, 45);
                }
            }
        }
    } else if (world == 2) {
        /* AMERICA (USA): Red & white horizontal stripes + navy star canton */
        for (int dy = 0; dy < h; dy++) {
            uint16_t c = ((dy / 2) & 1) ? RGB565(245, 245, 245) : RGB565(186, 30, 46);
            fill_rect(g_fb, x, y + dy, w, 1, c);
        }
        int cw = (w * 45) / 100, ch = (h * 56) / 100;
        fill_rect(g_fb, x, y, cw, ch, RGB565(20, 46, 112));
        for (int sy = y + 1; sy < y + ch - 1; sy += 2) {
            for (int sx = x + 1; sx < x + cw - 1; sx += 3) {
                g_fb[sy * C_W + sx] = RGB565(255, 255, 255);
            }
        }
    } else {
        /* PIRACY & CLONES: Charcoal-black banner + golden silicon cartridge/chip emblem */
        fill_rect(g_fb, x, y, w, h, RGB565(24, 22, 26));
        fill_rect(g_fb, x + 5, y + 2, w - 10, h - 5, RGB565(244, 186, 68));
        fill_rect(g_fb, x + 7, y + 4, w - 14, h - 9, RGB565(28, 24, 20));
        for (int px = x + 6; px < x + w - 6; px += 2) {
            fill_rect(g_fb, px, y + h - 3, 1, 2, RGB565(244, 186, 68));
        }
    }
    /* Crisp thin 1px border around every flag */
    fill_rect(g_fb, x, y, w, 1, RGB565(32, 34, 42));
    fill_rect(g_fb, x, y + h - 1, w, 1, RGB565(32, 34, 42));
    fill_rect(g_fb, x, y, 1, h, RGB565(32, 34, 42));
    fill_rect(g_fb, x + w - 1, y, 1, h, RGB565(32, 34, 42));
}

static int cult_find_game(const char *id) {
    if (!id || !id[0]) return -1;
    int n = gm_count();
    for (int i = 0; i < n; i++) {
        if (strcmp(gm_id(i), id) == 0) return i;
    }
    return -1;
}

static void cultures_ensure_counts(void) {
    if (g_cult_counts_ready) return;
    g_cult_counts_ready = 1;
    for (int w = 0; w < CULT_WORLD_COUNT; w++) g_cult_game_counts[w] = 0;
    for (int i = 0; i < CULT_TOTAL_ENTRIES; i++) {
        int w = (int)g_culture_entries[i].world;
        if (w < 0 || w >= CULT_WORLD_COUNT) continue;
        if (g_culture_entries[i].kind == 0 && cult_find_game(g_culture_entries[i].game_id) >= 0) {
            g_cult_game_counts[w]++;
        }
    }
}

static void cultures_resolve_world(int world) {
    cultures_ensure_counts();
    if (world < 0 || world >= CULT_WORLD_COUNT) world = 0;
    if (g_cult_resolved_world == world && g_cult_resolved_cnt > 0) return;
    g_cult_resolved_world = world;
    g_cult_resolved_cnt = 0;
    for (int i = 0; i < CULT_TOTAL_ENTRIES && g_cult_resolved_cnt < CULT_MAX_WORLD; i++) {
        if ((int)g_culture_entries[i].world != world) continue;
        if (g_culture_entries[i].kind == 1) {
            /* Documentary Photo Interlude! */
            g_cult_resolved_idx[g_cult_resolved_cnt] = i;
            g_cult_resolved_gi[g_cult_resolved_cnt]  = -1;
            g_cult_resolved_cnt++;
        } else {
            int gi = cult_find_game(g_culture_entries[i].game_id);
            if (gi >= 0) {
                g_cult_resolved_idx[g_cult_resolved_cnt] = i;
                g_cult_resolved_gi[g_cult_resolved_cnt]  = gi;
                g_cult_resolved_cnt++;
            }
        }
    }
    if (g_cult_sel >= g_cult_resolved_cnt) g_cult_sel = 0;
    if (g_cult_sel < 0) g_cult_sel = 0;
}

static uint16_t culture_world_accent(int world) {
    switch (world) {
        case 0: return RGB565(64, 212, 134);  /* Brazil Emerald */
        case 1: return RGB565(234, 88, 98);   /* Japan Crimson */
        case 2: return RGB565(94, 168, 248);  /* America Cobalt */
        case 3: return RGB565(244, 186, 68);  /* Piracy & Clones Amber */
        default: return RGB565(112, 215, 199);
    }
}

static const char *culture_socio_ribbon(int world, int pt) {
    static const char *r_pt[4] = {
        "1993: Salário mín. ~US$70 · Cartucho import. US$60–90 · Tectoy Manaus & Locadoras R$2",
        "1984–98: Aluguel proibido por lei · Cartucho ¥9.800–11.400 · Akihabara Usados & Ficha ¥100",
        "1988–96: Cartucho US$50 (~9h salário mín.) · Blockbuster US$3/fds · Console Wars & ESRB",
        "Sul Global & Leste: Clones NOAC 60 pinos · Santa Ifigênia/Paraguai · Romhacking PT-BR"
    };
    static const char *r_en[4] = {
        "1993: Min. wage ~$70/mo · Imported cart $60–90 · Manaus Tectoy & $1.50 weekend rentals",
        "1984–98: Rentals banned by law · Retail ¥9,800–11,400 · Akihabara used shops & ¥100 arcades",
        "1988–96: Retail cart $50 (~9h min. wage) · Blockbuster $3/wknd · Console Wars & ESRB",
        "Global South & East: 60-pin NOAC clones · Parallel trade · PT-BR fan translations & archives"
    };
    return pt ? r_pt[world % 4] : r_en[world % 4];
}

static void act_open_cultures_world(int world) {
    if (world < 0 || world >= CULT_WORLD_COUNT) world = 0;
    g_cult_world = world;
    g_cult_sel = 0;
    g_cult_focus_bar = 0;
    g_cult_deep = 0;
    g_cult_scroll = 0;
    g_cult_resolved_world = -1;
    cultures_resolve_world(world);
    nav_push(SCR_BRAZIL_SHELF, 0);
    g_st.sub_tab = world;
    g_st.sel = 0;
    g_st.scroll = 0;
    g_st.focus_zone = 1;
    ui_trigger_stage_fade();
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void act_open_brazil_shelf(int tab) {
    act_open_cultures_world(tab);
}

/* Jump to the next (+1) or previous (-1) Documentary Photo Interlude in the current world! */
static void cultures_jump_photo(int dir) {
    if (g_cult_resolved_cnt <= 1) return;
    for (int step = 1; step < g_cult_resolved_cnt; step++) {
        int idx = (g_cult_sel + dir * step + g_cult_resolved_cnt * 4) % g_cult_resolved_cnt;
        if (g_cult_resolved_gi[idx] < 0) {
            g_cult_sel = idx;
            g_cult_scroll = 0;
            ui_trigger_stage_fade();
            curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
            return;
        }
    }
}

static int cult_measure_wrapped_h(const char *txt, int max_w, int max_lines, TypoRole role) {
    if (!txt || !txt[0]) return 0;
    return draw_role_wrapped_clean(g_fb, 0, -4000, max_w, max_lines, txt, 0, role, 0, 0);
}

/* Query an editorial documentary photo (224x126 .r565) cleanly via Curator's resource cache */
static const ResImgSlot *cult_query_photo(const char *stem) {
    if (!stem || !stem[0]) return NULL;
    char p[256];
    snprintf(p, sizeof(p), "/mnt/sdcard/frogui/curator/r565_editorial/%s.r565", stem);
    const ResImgSlot *slot = NULL;
    if (res_art_query(p, RES_VAR_CARD, 1, &slot) == RES_ST_READY && slot && slot->pixels) {
        return slot;
    }
    return NULL;
}

/* =========================================================================
 * MODE 1A: FULL-SCREEN DOCUMENTARY PHOTO & SOCIO-ECONOMIC ESSAY READER
 * ========================================================================= */
static void render_cultures_photo_deep(const CuratorPalette *P, const CultureEntry *ce) {
    int pt = (g_prefs.language == LANG_PT);
    uint16_t wacc = culture_world_accent(g_cult_world);
    const char *title = pt ? ce->local_name : ce->piracy_en;

    fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);
    int vp_top = 34, vp_bot = C_H - 34, vp_h = vp_bot - vp_top;
    int y = vp_top - g_cult_scroll;

    /* Large crisp documentary photograph banner (320x180 centered-left + socio-economic card right!) */
    int photo_h = 166;
    if (y + photo_h > vp_top && y < vp_bot) {
        const ResImgSlot *pslot = cult_query_photo(ce->photo);
        int pw = 276, ph = 155;
        int px = 18, py = y + 6;
        if (py >= vp_top - ph && py < vp_bot) {
            int cy0 = py < vp_top ? vp_top : py;
            int cy1 = (py + ph) > vp_bot ? vp_bot : (py + ph);
            if (pslot && cy1 > cy0) {
                int old0 = g_clip_y0, old1 = g_clip_y1;
                g_clip_y0 = vp_top; g_clip_y1 = vp_bot;
                res_blit_contained(g_fb, P, pslot, px, py, pw, ph, 0);
                stroke_rounded(g_fb, px, py, pw, ph, 4, 2, wacc);
                g_clip_y0 = old0; g_clip_y1 = old1;
            }
        }
        int rx = px + pw + 16, rw = C_W - rx - 18;
        if (y + 10 >= vp_top && y + 32 <= vp_bot) {
            cult_draw_flag(g_cult_world, rx, y + 10, 22, 14);
            draw_role_text(g_fb, rx + 28, y + 10, rw - 28,
                           pt ? ce->tag_pt : ce->tag_en, wacc, TYPE_BADGE);
        }
        int th = draw_role_wrapped(g_fb, rx, y + 32, rw, 3, title,
                                   P->text, TYPE_SECTION, vp_top, vp_bot);
        /* Socio-Economic Hard Metric Box */
        int my = y + 40 + th;
        const char *met = pt ? ce->country_pt : ce->country_en;
        int mh = cult_measure_wrapped_h(met, rw - 16, 4, TYPE_BADGE) + 14;
        if (my >= vp_top && my + mh <= vp_bot) {
            fill_rounded(g_fb, rx, my, rw, mh, 6, P->surface, 255);
            stroke_rounded(g_fb, rx, my, rw, mh, 6, 1, wacc);
            draw_role_wrapped_clean(g_fb, rx + 8, my + 7, rw - 16, 4, met, wacc, TYPE_BADGE, vp_top, vp_bot);
        }
    }
    y += photo_h + 14;

    int tx = 20, tw = C_W - 44;
    struct { const char *kpt; const char *ken; const char *bpt; const char *ben; uint16_t col; } secs[2] = {
        { "01 · CONTEXTO HISTÓRICO & COTIDIANO", "01 · HISTORICAL & EVERYDAY CONTEXT", ce->first_pt, ce->first_en, wacc },
        { "02 · IMPACTO SOCIOECONÔMICO & CULTURA", "02 · SOCIO-ECONOMIC & CULTURAL IMPACT", ce->comm_pt, ce->comm_en, RGB565(242, 194, 92) }
    };
    for (int s = 0; s < 2; s++) {
        const char *b = pt ? secs[s].bpt : secs[s].ben;
        int bh = cult_measure_wrapped_h(b, tw, 12, TYPE_BODY);
        if (y >= vp_top && y + 18 <= vp_bot) {
            fill_rect(g_fb, tx, y + 2, 4, 14, secs[s].col);
            draw_role_text(g_fb, tx + 11, y, tw - 12, pt ? secs[s].kpt : secs[s].ken, secs[s].col, TYPE_BADGE);
        }
        y += 22;
        if (y + bh > vp_top && y < vp_bot) {
            draw_role_wrapped_clean(g_fb, tx, y, tw, 12, b, P->text, TYPE_BODY, vp_top, vp_bot);
        }
        y += bh + 18;
    }

    int total_h = (y + g_cult_scroll) - vp_top + 16;
    g_cult_max_sc = total_h > vp_h ? (total_h - vp_h) : 0;
    if (g_cult_scroll > g_cult_max_sc) g_cult_scroll = g_cult_max_sc;

    /* Sticky Top Header & Footer */
    fill_rect(g_fb, 0, 0, C_W, vp_top, P->surface);
    fill_rect(g_fb, 0, vp_top - 1, C_W, 1, P->separator);
    cult_draw_flag(g_cult_world, 12, 10, 20, 13);
    draw_role_text(g_fb, 38, 7, 460, title, P->text, TYPE_ACTION);
    hit_add(0, 0, 380, vp_top, HIT_DET_BACK, 0, 0);

    {
        int fy = vp_bot;
        fill_rect(g_fb, 0, fy, C_W, C_H - fy, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 12;
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "UP/DN", pt ? "Ler" : "Scroll");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "L/R", pt ? "Próx. Item" : "Next Item");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "L2/R2", pt ? "Próx. Foto" : "Next Photo");
        draw_action_hint(g_fb, P, fx, fy + 6, glyph_back(), pt ? "Voltar" : "Back");
    }
}

/* =========================================================================
 * MODE 1B: FULL-SCREEN SCROLLABLE GAME DEEP DIVE (5 Chapters + Socio-Eco + Real X Voices!)
 * ========================================================================= */
static void render_cultures_deep_read(const CuratorPalette *P, const CultureEntry *ce, int gi) {
    int pt = (g_prefs.language == LANG_PT);
    uint16_t wacc = culture_world_accent(g_cult_world);

    fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);

    int vp_top = 34;
    int vp_bot = C_H - 34;
    int vp_h   = vp_bot - vp_top;
    int y = vp_top - g_cult_scroll;

    /* 1. Magazine Masthead Hero Banner (height 142px) */
    int mast_h = 142;
    if (y + mast_h > vp_top && y < vp_bot) {
        int my = y;
        int vis_y0 = my < vp_top ? vp_top : my;
        int vis_y1 = (my + mast_h) > vp_bot ? vp_bot : (my + mast_h);
        if (vis_y1 > vis_y0) {
            int has_bg = draw_game_stage_backdrop(g_fb, P, gi, 0, vis_y0, C_W, vis_y1 - vis_y0, 1);
            if (!has_bg) draw_atmos_stage(g_fb, P, 0, vis_y0, C_W, vis_y1 - vis_y0, wacc);
            fill_rect_alpha(g_fb, 0, vis_y0, C_W, vis_y1 - vis_y0, RGB565(12, 14, 20), 125);
        }
        if (my + 10 >= vp_top && my + 130 <= vp_bot) {
            int cov_w = 96, cov_h = 120;
            int cov_x = C_W - cov_w - 22, cov_y = my + 11;
            fill_rounded(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, 6, P->surface, 230);
            stroke_rounded(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, 6, 1, wacc);
            draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cov_x, cov_y, cov_w, cov_h, 0);
        }
        int lx = 20, lw = C_W - 156;
        if (my + 14 >= vp_top && my + 32 <= vp_bot) {
            cult_draw_flag(g_cult_world, lx, my + 15, 20, 13);
            draw_role_text(g_fb, lx + 26, my + 14, lw - 26,
                           pt ? ce->tag_pt : ce->tag_en, wacc, TYPE_BADGE);
        }
        int th = draw_role_wrapped(g_fb, lx, my + 36, lw, 2, ce->local_name,
                                   P->text, TYPE_HERO_TITLE, vp_top, vp_bot);
        char meta[112];
        int yr = gm_year(gi);
        const char *dev = gm_dev(gi);
        if (yr > 0 && dev[0]) snprintf(meta, sizeof(meta), "%s · %d · %s", gm_plat_name(gi), yr, dev);
        else if (yr > 0)      snprintf(meta, sizeof(meta), "%s · %d", gm_plat_name(gi), yr);
        else                  snprintf(meta, sizeof(meta), "%s", gm_plat_name(gi));
        if (my + 40 + th >= vp_top && my + 60 + th <= vp_bot) {
            draw_role_text(g_fb, lx, my + 40 + th, lw, meta, P->text2, TYPE_META);
        }
        if (my + mast_h - 1 >= vp_top && my + mast_h <= vp_bot) {
            fill_rect(g_fb, 0, my + mast_h - 1, C_W, 1, P->separator);
        }
    }
    y += mast_h + 10;

    /* Socio-Economic Context Strip inside Deep Read */
    {
        const char *srib = culture_socio_ribbon(g_cult_world, pt);
        int sh = 26;
        if (y >= vp_top && y + sh <= vp_bot) {
            fill_rounded(g_fb, 20, y, C_W - 44, sh, 5, P->surface, 255);
            stroke_rounded(g_fb, 20, y, C_W - 44, sh, 5, 1, wacc);
            draw_role_text(g_fb, 28, y + 5, C_W - 60, srib, wacc, TYPE_BADGE);
        }
        y += sh + 14;
    }

    /* 2. Four Rich Editorial Chapters */
    struct {
        const char *kicker_pt;
        const char *kicker_en;
        const char *text_pt;
        const char *text_en;
        uint16_t    col;
    } chapters[4] = {
        {
            g_cult_world == 3 ? "01 · A EXPERIÊNCIA & O FENÔMENO" : "01 · A PRIMEIRA VEZ — O QUE SENTIAM AO JOGAR",
            g_cult_world == 3 ? "01 · THE PHENOMENON" : "01 · FIRST PLAY — WHAT PEOPLE FELT",
            ce->first_pt, ce->first_en, wacc
        },
        {
            g_cult_world == 3 ? "02 · NAS RUAS, FEIRAS & FLIPERAMAS" : "02 · NA COMUNIDADE, LOCADORAS & IMPRENSA",
            g_cult_world == 3 ? "02 · STREETS, MARKETS & ARCADES" : "02 · INSIDE THE COMMUNITY & PRESS",
            ce->comm_pt, ce->comm_en, RGB565(112, 215, 199)
        },
        {
            g_cult_world == 3 ? "03 · CONTEXTO SOCIOECONÔMICO & MEMÓRIA" : "03 · ESPELHO DO PAÍS & ECONOMIA DA ÉPOCA",
            g_cult_world == 3 ? "03 · SOCIO-ECONOMIC CONTEXT & MEMORY" : "03 · COUNTRY MIRROR & ERA ECONOMICS",
            ce->country_pt, ce->country_en, RGB565(242, 194, 92)
        },
        {
            g_cult_world == 3 ? "04 · TRAVAS TÉCNICAS, ÉTICA & PRESERVAÇÃO" : "04 · PIRATARIA, CLONES & ACESSO NA ÉPOCA",
            g_cult_world == 3 ? "04 · HARDWARE LOCKS, ETHICS & PRESERVATION" : "04 · PIRACY, CLONES & ACCESS IN THAT ERA",
            ce->piracy_pt, ce->piracy_en, RGB565(234, 134, 108)
        }
    };

    int tx = 20, tw = C_W - 44;
    for (int c = 0; c < 4; c++) {
        const char *kicker = pt ? chapters[c].kicker_pt : chapters[c].kicker_en;
        const char *body   = pt ? chapters[c].text_pt   : chapters[c].text_en;
        int bh = cult_measure_wrapped_h(body, tw, 12, TYPE_BODY);

        if (y >= vp_top && y + 16 <= vp_bot) {
            fill_rect(g_fb, tx, y + 2, 4, 14, chapters[c].col);
            draw_role_text(g_fb, tx + 11, y, tw - 12, kicker, chapters[c].col, TYPE_BADGE);
        }
        y += 22;
        if (y + bh > vp_top && y < vp_bot) {
            draw_role_wrapped_clean(g_fb, tx, y, tw, 12, body, P->text, TYPE_BODY, vp_top, vp_bot);
        }
        y += bh + 18;
        if (y - 6 >= vp_top && y - 6 < vp_bot) {
            fill_rect(g_fb, tx, y - 6, tw, 1, P->separator);
        }
    }

    /* 3. Chapter 05: REAL COMMUNITY VOICES FROM X & VINTAGE PRESS */
    const Cdb3Dossier *dos = cdb3_get_dossier(gi);
    int raw_cnt = (dos && dos->opinions_cnt > 0) ? (int)dos->opinions_cnt : 0;
    int op_order[32];
    int ord_cnt = 0;
    if (dos && raw_cnt > 0) {
        for (int pass = 0; pass < 2; pass++) {
            for (int oi = 0; oi < raw_cnt && ord_cnt < 32; oi++) {
                const char *q = pt ? c3_dstr(dos, dos->opinions[oi].pt_off) : c3_dstr(dos, dos->opinions[oi].en_off);
                int is_dry = (!q || strncmp(q, "Nota registrada", 15) == 0 || strncmp(q, "Nota histórica", 14) == 0 ||
                              strncmp(q, "Recorded score", 14) == 0 || strncmp(q, "Historical score", 16) == 0);
                if ((pass == 0 && !is_dry) || (pass == 1 && is_dry)) op_order[ord_cnt++] = oi;
            }
        }
    }
    int op_cnt = ord_cnt > 6 ? 6 : ord_cnt;

    if (op_cnt > 0) {
        if (y >= vp_top && y + 18 <= vp_bot) {
            char vhdr[80];
            snprintf(vhdr, sizeof(vhdr),
                     pt ? "05 · VOZES REAIS DA COMUNIDADE (%d RELATOS DO ARQUIVO)"
                        : "05 · REAL COMMUNITY VOICES (%d ARCHIVED QUOTES)",
                     raw_cnt);
            fill_rect(g_fb, tx, y + 2, 4, 14, wacc);
            draw_role_text(g_fb, tx + 11, y, tw - 12, vhdr, wacc, TYPE_BADGE);
        }
        y += 24;

        for (int k = 0; k < op_cnt; k++) {
            const Cdb3Opinion *op = &dos->opinions[op_order[k]];
            const char *qtxt = pt ? c3_dstr(dos, op->pt_off) : c3_dstr(dos, op->en_off);
            if (!qtxt || !qtxt[0]) qtxt = c3_dstr(dos, op->en_off);
            const char *src = c3_dstr(dos, op->source_off);
            if (!qtxt || !qtxt[0]) continue;

            int qh = cult_measure_wrapped_h(qtxt, tw - 24, 6, TYPE_META);
            int card_h = qh + 38;

            if (y + card_h > vp_top && y < vp_bot) {
                int cy0 = y < vp_top ? vp_top : y;
                int cy1 = (y + card_h) > vp_bot ? vp_bot : (y + card_h);
                if (cy1 > cy0) {
                    fill_rect(g_fb, tx, cy0, tw, cy1 - cy0, P->surface);
                    fill_rect(g_fb, tx, cy0, 3, cy1 - cy0, wacc);
                }
                draw_role_wrapped_clean(g_fb, tx + 12, y + 8, tw - 24, 6, qtxt,
                                        P->text, TYPE_META, vp_top, vp_bot);
                if (y + qh + 14 >= vp_top && y + qh + 32 <= vp_bot) {
                    char attr[96];
                    snprintf(attr, sizeof(attr), "— %s", (src && src[0]) ? src : "Comunidade");
                    draw_role_text(g_fb, tx + 12, y + qh + 14, tw - 24, attr, wacc, TYPE_BADGE);
                }
            }
            y += card_h + 10;
        }
    }

    int total_h = (y + g_cult_scroll) - vp_top + 16;
    g_cult_max_sc = total_h > vp_h ? (total_h - vp_h) : 0;
    if (g_cult_scroll > g_cult_max_sc) g_cult_scroll = g_cult_max_sc;

    if (g_cult_max_sc > 0) {
        int sb_x = C_W - 8, sb_y = vp_top + 6, sb_h = vp_h - 12;
        fill_rect(g_fb, sb_x, sb_y, 3, sb_h, P->separator);
        int thumb_h = (vp_h * sb_h) / total_h;
        if (thumb_h < 20) thumb_h = 20;
        int thumb_y = sb_y + (g_cult_scroll * (sb_h - thumb_h)) / g_cult_max_sc;
        fill_rect(g_fb, sb_x, thumb_y, 3, thumb_h, wacc);
    }

    fill_rect(g_fb, 0, 0, C_W, vp_top, P->surface);
    fill_rect(g_fb, 0, vp_top - 1, C_W, 1, P->separator);
    cult_draw_flag(g_cult_world, 12, 10, 20, 13);
    draw_role_text(g_fb, 38, 7, 450, ce->local_name, P->text, TYPE_ACTION);
    hit_add(0, 0, 380, vp_top, HIT_DET_BACK, 0, 0);

    char pos_lbl[40];
    int pct = g_cult_max_sc > 0 ? (g_cult_scroll * 100) / g_cult_max_sc : 100;
    snprintf(pos_lbl, sizeof(pos_lbl), "#%d/%d · %d%%", g_cult_sel + 1, g_cult_resolved_cnt, pct);
    int pw = typo_measure(TYPE_BADGE, pos_lbl);
    draw_role_text(g_fb, C_W - 14 - pw, 9, pw + 6, pos_lbl, wacc, TYPE_BADGE);

    {
        int fy = vp_bot;
        fill_rect(g_fb, 0, fy, C_W, C_H - fy, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 12;
        fx = draw_action_hint(g_fb, P, fx, fy + 6, glyph_confirm(), T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "Y", pt ? "Ficha" : "Dossier");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "UP/DN", pt ? "Ler" : "Scroll");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "L/R", pt ? "Próx." : "Next");
        draw_action_hint(g_fb, P, fx, fy + 6, glyph_back(), pt ? "Lista" : "List");
    }
}

/* =========================================================================
 * MODE 0: DOCUMENTARY CULTURAL ATLAS BROWSER (Flags + Socio-Economic Ribbon + Interleaved Photos!)
 * ========================================================================= */
static void render_cultures_atlas(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    cultures_resolve_world(g_cult_world);

    if (g_cult_resolved_cnt <= 0) {
        fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);
        draw_role_text(g_fb, 24, 120, C_W - 48,
                       pt ? "Nenhum título catalogado nesta ala." : "No catalog titles in this wing.",
                       P->text2, TYPE_BODY);
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        draw_action_hint(g_fb, P, 14, fy + 7, glyph_back(), T(STR_BACK));
        return;
    }

    int ei = g_cult_resolved_idx[g_cult_sel];
    int gi = g_cult_resolved_gi[g_cult_sel];
    const CultureEntry *ce = &g_culture_entries[ei];

    if (g_cult_deep) {
        if (ce->kind == 1 || gi < 0) render_cultures_photo_deep(P, ce);
        else                         render_cultures_deep_read(P, ce, gi);
        return;
    }

    uint16_t wacc = culture_world_accent(g_cult_world);

    /* 0. Full-Bleed 1990s Documentary Room/Street Photographic Backdrop! */
    cultures_draw_backdrop(P, wacc);

    /* 1. Top Header (y = 0..30) */
    fill_rect(g_fb, 0, 0, C_W, 30, RGB565(18, 20, 26));
    fill_rect(g_fb, 0, 29, C_W, 1, P->separator);
    cult_draw_flag(g_cult_world, 12, 8, 20, 13);
    const char *hdr_pt[4] = {
        "Atlas Cultural · Brasil (Tectoy, Inflação & Locadoras)",
        "Atlas Cultural · Japão (Bolha, Akihabara & Game Centers)",
        "Atlas Cultural · América (Console Wars & Blockbuster)",
        "Atlas Cultural · Pirataria, Clones & Preservação"
    };
    const char *hdr_en[4] = {
        "Cultural Atlas · Brazil (Tectoy, Inflation & Rentals)",
        "Cultural Atlas · Japan (Bubble Era, Akihabara & Arcades)",
        "Cultural Atlas · America (Console Wars & Blockbuster)",
        "Cultural Atlas · Piracy, Clones & Preservation"
    };
    draw_role_text(g_fb, 38, 6, 480, pt ? hdr_pt[g_cult_world] : hdr_en[g_cult_world], P->text, TYPE_ACTION);
    hit_add(0, 0, 380, 30, HIT_DET_BACK, 0, 0);

    char cnt_hdr[36];
    snprintf(cnt_hdr, sizeof(cnt_hdr), "%d / %d", g_cult_sel + 1, g_cult_resolved_cnt);
    int cw_h = typo_measure(TYPE_BADGE, cnt_hdr);
    draw_role_text(g_fb, C_W - 14 - cw_h, 7, cw_h + 6, cnt_hdr, wacc, TYPE_BADGE);

    /* 2. FLAG COUNTRY SWITCHER BAR (y = 30..62) — [UP] to focus OR [L1]/[R1] anytime! */
    fill_rect(g_fb, 0, 30, C_W, 32, RGB565(14, 16, 22));
    const char *w_pt[4] = { "Brasil", "Japão", "América", "Pirataria" };
    const char *w_en[4] = { "Brazil", "Japan", "America", "Piracy" };
    int tab_gap = 6, tab_w = (C_W - 24 - tab_gap * 3) / 4;
    for (int w = 0; w < CULT_WORLD_COUNT; w++) {
        int tx = 12 + w * (tab_w + tab_gap);
        int act = (g_cult_world == w);
        uint16_t ac = culture_world_accent(w);
        fill_rounded(g_fb, tx, 33, tab_w, 26, 6, act ? ac : RGB565(24, 27, 36), 255);
        stroke_rounded(g_fb, tx, 33, tab_w, 26, 6, (act && g_cult_focus_bar) ? 2 : 1,
                       (act && g_cult_focus_bar) ? RGB565(255, 255, 255) : (act ? ac : P->separator));
        cult_draw_flag(w, tx + 6, 39, 20, 14);
        char wlbl[36];
        snprintf(wlbl, sizeof(wlbl), "%s (%d)", pt ? w_pt[w] : w_en[w], g_cult_game_counts[w]);
        draw_role_text(g_fb, tx + 31, 38, tab_w - 34, wlbl,
                       act ? RGB565(12, 14, 18) : P->text, TYPE_BADGE);
        hit_add(tx, 32, tab_w, 28, HIT_V6_BR_TAB, w, 0);
    }

    /* 3. SOCIO-ECONOMIC CONTEXT RIBBON (y = 62..86) */
    fill_rect(g_fb, 0, 62, C_W, 24, RGB565(22, 24, 32));
    fill_rect(g_fb, 0, 62, 4, 24, wacc);
    fill_rect(g_fb, 0, 85, C_W, 1, P->separator);
    draw_role_text(g_fb, 12, 66, C_W - 24, culture_socio_ribbon(g_cult_world, pt),
                   RGB565(240, 224, 178), TYPE_BADGE);

    /* 4. MAIN CENTER STAGE (y = 86..350, height 264px) */
    int stage_y = 86, stage_h = 264;
    if (ce->kind == 1 || gi < 0) {
        /* DOCUMENTARY PHOTOGRAPH INTERLUDE STAGE! */
        const ResImgSlot *pslot = cult_query_photo(ce->photo);
        int pw = 256, ph = 144;
        int px = C_W - pw - 16, py = stage_y + 18;
        fill_rounded(g_fb, px - 4, py - 4, pw + 8, ph + 8, 6, RGB565(24, 20, 16), 245);
        if (pslot) {
            res_blit_contained(g_fb, P, pslot, px, py, pw, ph, 0);
        }
        stroke_rounded(g_fb, px - 4, py - 4, pw + 8, ph + 8, 6, 2, RGB565(246, 202, 86));

        /* Socio-economic hard metric badge right beneath the documentary photograph */
        const char *met = pt ? ce->country_pt : ce->country_en;
        int my = py + ph + 10;
        fill_rounded(g_fb, px - 4, my, pw + 8, 38, 5, RGB565(20, 22, 30), 240);
        stroke_rounded(g_fb, px - 4, my, pw + 8, 38, 5, 1, wacc);
        draw_role_wrapped_clean(g_fb, px + 4, my + 4, pw - 4, 2, met, wacc, TYPE_BADGE, my, my + 38);

        /* Left Documentary Essay Column */
        int lx = 18, lw = px - lx - 18;
        fill_rect(g_fb, lx, stage_y + 14, 3, 14, RGB565(246, 202, 86));
        draw_role_text(g_fb, lx + 10, stage_y + 13, lw - 10,
                       pt ? ce->tag_pt : ce->tag_en, RGB565(246, 202, 86), TYPE_BADGE);

        const char *ptitle = pt ? ce->local_name : ce->piracy_en;
        int th = draw_role_wrapped(g_fb, lx, stage_y + 33, lw, 2, ptitle,
                                   P->text, TYPE_SECTION, stage_y + 30, stage_y + 84);

        int by = stage_y + 40 + th;
        int avail_h = (stage_y + stage_h - 48) - by;
        int max_l = avail_h / typo_spec(TYPE_BODY).line_h;
        if (max_l < 2) max_l = 2;
        if (max_l > 5) max_l = 5;
        draw_role_wrapped_clean(g_fb, lx, by, lw, max_l,
                                pt ? ce->first_pt : ce->first_en,
                                P->text, TYPE_BODY, by - 2, stage_y + stage_h - 48);

        int ay = stage_y + stage_h - 38;
        draw_face_command(g_fb, P, lx, ay + 2, glyph_confirm()[0],
                          pt ? "Abrir Reportagem & Foto" : "Open Photo Essay", 1, 224);
        hit_add(lx, ay, 224, 34, HIT_V6_BR_TAB, 200, 0);
    } else {
        /* GAME CULTURAL MEMORY STAGE! */
        int cov_w = 114, cov_h = 148;
        int cov_x = C_W - cov_w - 16, cov_y = stage_y + 14;
        fill_rounded(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, 6, P->surface, 235);
        stroke_rounded(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, 6, 2, wacc);
        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cov_x, cov_y, cov_w, cov_h, 0);

        int lx = 18, lw = cov_x - lx - 16;
        fill_rect(g_fb, lx, stage_y + 12, 3, 14, wacc);
        draw_role_text(g_fb, lx + 10, stage_y + 11, lw - 10,
                       pt ? ce->tag_pt : ce->tag_en, wacc, TYPE_BADGE);

        TypoRole trole = (typo_measure(TYPE_HERO_TITLE, ce->local_name) <= lw) ? TYPE_HERO_TITLE : TYPE_SECTION;
        int th = draw_role_wrapped(g_fb, lx, stage_y + 30, lw, 2, ce->local_name,
                                   P->text, trole, stage_y + 26, stage_y + 80);

        char pmeta[112];
        int yr = gm_year(gi);
        const char *dev = gm_dev(gi);
        if (yr > 0 && dev[0]) snprintf(pmeta, sizeof(pmeta), "%s · %d · %s", gm_plat_name(gi), yr, dev);
        else if (yr > 0)      snprintf(pmeta, sizeof(pmeta), "%s · %d", gm_plat_name(gi), yr);
        else                  snprintf(pmeta, sizeof(pmeta), "%s", gm_plat_name(gi));
        draw_role_text(g_fb, lx, stage_y + 32 + th, lw, pmeta, RGB565(222, 224, 232), TYPE_META);

        int ky = stage_y + 54 + th;
        const char *k_txt = (g_cult_world == 3)
            ? (pt ? "O FENÔMENO & CONTEXTO SOCIAL:" : "PHENOMENON & SOCIAL CONTEXT:")
            : (pt ? "A PRIMEIRA VEZ & A COMUNIDADE:" : "FIRST PLAY & COMMUNITY FEELING:");
        draw_role_text(g_fb, lx, ky, lw, k_txt, wacc, TYPE_BADGE);

        int by_txt = ky + 18;
        int body_max_y = stage_y + stage_h - 42;
        draw_role_wrapped_clean(g_fb, lx, by_txt, lw, 5,
                                pt ? ce->first_pt : ce->first_en,
                                P->text, TYPE_BODY, by_txt - 2, body_max_y);

        /* Live Real Community Voices badge under the cover art */
        const Cdb3Dossier *dos = cdb3_get_dossier(gi);
        int ops = (dos && dos->opinions_cnt > 0) ? (int)dos->opinions_cnt : 0;
        char vbadge[48];
        if (ops > 0) snprintf(vbadge, sizeof(vbadge), pt ? "+%d vozes reais" : "+%d real voices", ops);
        else         snprintf(vbadge, sizeof(vbadge), pt ? "4 capítulos" : "4 chapters");
        int vbw = typo_measure(TYPE_BADGE, vbadge) + 12;
        if (vbw > cov_w + 8) vbw = cov_w + 8;
        int vbx = cov_x + (cov_w - vbw) / 2;
        int vby = cov_y + cov_h + 10;
        fill_rounded(g_fb, vbx, vby, vbw, 22, 5, RGB565(20, 24, 34), 245);
        stroke_rounded(g_fb, vbx, vby, vbw, 22, 5, 1, wacc);
        draw_role_text(g_fb, vbx + 6, vby + 3, vbw - 8, vbadge, wacc, TYPE_BADGE);

        /* Action Buttons */
        int ay = stage_y + stage_h - 38;
        if (gm_avail(gi)) {
            draw_face_command(g_fb, P, lx, ay + 2, glyph_confirm()[0], T(STR_PLAY), 1, 114);
            hit_add(lx, ay, 114, 34, HIT_V6_BR_PLAY, gi, 0);
        }
        draw_face_command(g_fb, P, lx + 122, ay + 2, 'X',
                          pt ? "Ler Relatos" : "Deep Read", 1, 148);
        hit_add(lx + 122, ay, 148, 34, HIT_V6_BR_TAB, 200, 0);
        draw_face_command(g_fb, P, lx + 278, ay + 2, 'Y',
                          pt ? "Ficha" : "Dossier", 1, 108);
        hit_add(lx + 278, ay, 108, 34, HIT_V6_BR_DOSSIER, gi, 0);
    }

    /* 5. INTERLEAVED VISUAL FILMSTRIP: COVERS + ARCHIVAL DOCUMENTARY PHOTOS! (y = 350..446) */
    {
        int strip_y = 350;
        fill_rect(g_fb, 0, strip_y, C_W, 1, P->separator);

        int vis = 7;
        int cw = 76, ch = 80, gap = 10;
        int total_w = vis * cw + (vis - 1) * gap;
        int x0 = (C_W - total_w) / 2;
        int start = g_cult_sel - vis / 2;
        if (start > g_cult_resolved_cnt - vis) start = g_cult_resolved_cnt - vis;
        if (start < 0) start = 0;

        for (int k = 0; k < vis && (start + k) < g_cult_resolved_cnt; k++) {
            int idx = start + k;
            int eidx = g_cult_resolved_idx[idx];
            int ggi  = g_cult_resolved_gi[idx];
            const CultureEntry *it = &g_culture_entries[eidx];
            int cx = x0 + k * (cw + gap);
            int cy = strip_y + 8;
            int act = (idx == g_cult_sel && !g_cult_focus_bar);

            if (it->kind == 1 || ggi < 0) {
                /* ARCHIVAL PHOTOGRAPH CARD RIGHT BETWEEN GAMES! */
                fill_rounded(g_fb, cx, cy, cw, ch, 5, RGB565(36, 28, 16), 255);
                const ResImgSlot *ps = cult_query_photo(it->photo);
                if (ps) {
                    res_blit_contained(g_fb, P, ps, cx + 3, cy + 4, cw - 6, ch - 24, 0);
                }
                fill_rect(g_fb, cx + 3, cy + ch - 19, cw - 6, 16, RGB565(246, 202, 86));
                draw_role_text(g_fb, cx + 10, cy + ch - 18, cw - 12,
                               pt ? "FOTO" : "PHOTO", RGB565(22, 16, 8), TYPE_BADGE);
                if (act) {
                    stroke_rounded(g_fb, cx - 2, cy - 2, cw + 4, ch + 4, 6, 2, RGB565(255, 224, 118));
                } else {
                    fill_rect_alpha(g_fb, cx, cy, cw, ch, RGB565(12, 10, 8), 72);
                    stroke_rounded(g_fb, cx, cy, cw, ch, 5, 1, RGB565(184, 144, 58));
                }
            } else {
                fill_rounded(g_fb, cx, cy, cw, ch, 5, P->surface, 255);
                draw_game_cover(g_fb, P, ggi, RES_VAR_CARD, cx + 3, cy + 3, cw - 6, ch - 6, 0);
                if (act) {
                    stroke_rounded(g_fb, cx - 2, cy - 2, cw + 4, ch + 4, 6, 2, wacc);
                } else {
                    fill_rect_alpha(g_fb, cx, cy, cw, ch, RGB565(10, 12, 18), 96);
                    stroke_rounded(g_fb, cx, cy, cw, ch, 5, 1, P->separator);
                }
            }
            hit_add(cx, cy, cw, ch, HIT_V6_BR_ITEM, idx, 0);
        }
    }

    /* 6. Tactile Footer */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, RGB565(16, 18, 24));
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 10;
        fx = draw_action_hint(g_fb, P, fx, fy + 6, glyph_confirm(),
                              (ce->kind == 1) ? (pt ? "Abrir Foto" : "Open Photo") : T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "X", pt ? "Relatos" : "Deep Read");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "L/R", pt ? "País" : "Country");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "L2/R2", pt ? "Fotos" : "Photos");
        draw_action_hint(g_fb, P, fx, fy + 6, glyph_back(), T(STR_BACK));
    }
}

static void handle_cultures_input(void) {
    cultures_resolve_world(g_cult_world);

    /* MODE 1: Scrollable Deep Dive Reader (Game OR Photo Essay) */
    if (g_cult_deep) {
        if (btn_back_pressed()) {
            g_cult_deep = 0;
            g_cult_scroll = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            return;
        }
        if (input_repeat(FROG_BTN_DOWN)) {
            g_cult_scroll += 54;
            if (g_cult_scroll > g_cult_max_sc) g_cult_scroll = g_cult_max_sc;
            return;
        }
        if (input_repeat(FROG_BTN_UP)) {
            g_cult_scroll -= 54;
            if (g_cult_scroll < 0) g_cult_scroll = 0;
            return;
        }
        if (input_was_pressed(FROG_BTN_L2)) { cultures_jump_photo(-1); return; }
        if (input_was_pressed(FROG_BTN_R2)) { cultures_jump_photo(1); return; }
        if (g_cult_resolved_cnt > 0) {
            if (input_was_pressed(FROG_BTN_L1) || input_was_pressed(FROG_BTN_LEFT)) {
                g_cult_sel = (g_cult_sel + g_cult_resolved_cnt - 1) % g_cult_resolved_cnt;
                g_cult_scroll = 0;
                ui_trigger_stage_fade();
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return;
            }
            if (input_was_pressed(FROG_BTN_R1) || input_was_pressed(FROG_BTN_RIGHT)) {
                g_cult_sel = (g_cult_sel + 1) % g_cult_resolved_cnt;
                g_cult_scroll = 0;
                ui_trigger_stage_fade();
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return;
            }
            int gi = g_cult_resolved_gi[g_cult_sel];
            if (gi >= 0 && btn_confirm_pressed()) {
                if (gm_avail(gi)) attempt_launch_game(gi);
                return;
            }
            if (gi >= 0 && input_was_pressed(FROG_BTN_Y)) {
                act_open_details_tab(gi, 0);
                return;
            }
        }
        return;
    }

    /* MODE 0: Browse View (Zone 1: Top Flag Bar | Zone 0: Filmstrip + Photos) */
    if (btn_back_pressed()) {
        cultures_free_bg();
        nav_pop();
        ui_trigger_transition(-1);
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        return;
    }

    /* Country switch via L1/R1 works from anywhere! */
    if (input_was_pressed(FROG_BTN_L1) || (g_cult_focus_bar && input_was_pressed(FROG_BTN_LEFT))) {
        g_cult_world = (g_cult_world + CULT_WORLD_COUNT - 1) % CULT_WORLD_COUNT;
        g_cult_sel = 0;
        g_cult_resolved_world = -1;
        cultures_resolve_world(g_cult_world);
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }
    if (input_was_pressed(FROG_BTN_R1) || (g_cult_focus_bar && input_was_pressed(FROG_BTN_RIGHT))) {
        g_cult_world = (g_cult_world + 1) % CULT_WORLD_COUNT;
        g_cult_sel = 0;
        g_cult_resolved_world = -1;
        cultures_resolve_world(g_cult_world);
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }

    /* Effortless Flag Bar Focus via UP / DOWN */
    if (g_cult_focus_bar) {
        if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) {
            g_cult_focus_bar = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        return;
    }
    if (input_was_pressed(FROG_BTN_UP)) {
        g_cult_focus_bar = 1;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }

    /* Chapter Jump straight between Documentary Photo Interludes! */
    if (input_was_pressed(FROG_BTN_L2)) { cultures_jump_photo(-1); return; }
    if (input_was_pressed(FROG_BTN_R2)) { cultures_jump_photo(1); return; }

    if (g_cult_resolved_cnt > 0) {
        if (input_repeat(FROG_BTN_LEFT)) {
            g_cult_sel = (g_cult_sel + g_cult_resolved_cnt - 1) % g_cult_resolved_cnt;
            ui_trigger_stage_fade();
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            return;
        }
        if (input_repeat(FROG_BTN_RIGHT)) {
            g_cult_sel = (g_cult_sel + 1) % g_cult_resolved_cnt;
            ui_trigger_stage_fade();
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            return;
        }
        if (input_was_pressed(FROG_BTN_SELECT) && g_cult_resolved_cnt > 1) {
            g_rng_state = g_rng_state * 1664525u + 1013904223u;
            int nxt = (int)((g_rng_state >> 8) % (unsigned)g_cult_resolved_cnt);
            if (nxt == g_cult_sel) nxt = (g_cult_sel + 1) % g_cult_resolved_cnt;
            g_cult_sel = nxt;
            ui_trigger_stage_fade();
            curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
            return;
        }
        int gi = g_cult_resolved_gi[g_cult_sel];
        if (btn_confirm_pressed()) {
            if (gi < 0) {
                /* On Documentary Photo Interlude: A opens Full Photo Essay! */
                g_cult_deep = 1;
                g_cult_scroll = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            } else if (gm_avail(gi)) {
                attempt_launch_game(gi);
            } else {
                act_open_details_tab(gi, 0);
            }
            return;
        }
        if (input_was_pressed(FROG_BTN_X) || input_was_pressed(FROG_BTN_DOWN)) {
            g_cult_deep = 1;
            g_cult_scroll = 0;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            return;
        }
        if (gi >= 0 && input_was_pressed(FROG_BTN_Y)) {
            act_open_details_tab(gi, 0);
            return;
        }
    }
}

#endif /* UI_CULTURES_H */
