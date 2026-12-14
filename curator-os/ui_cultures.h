/*
 * ui_cultures.h — ATLAS CULTURAL DOS GAMES (Brasil · Japão · América · Pirataria & Clones)
 *
 * Two-level deep cultural & emotional archive (rendered inside SCR_BRAZIL_SHELF so
 * Museum Wing 3 & all existing navigation/tests remain 100% compatible):
 *
 *   MODE 0 (Shelf Browse):
 *     - 4 World Tabs ([L1]/[R1]): Brasil (36), Japão (42), América (34), Pirataria (26) = 138 titles
 *     - Atmospheric gameplay stage with cover art, emotional "First Play" opening hook,
 *       live count of real community X/press voices in CDB3, and 7-cover filmstrip.
 *     - [A] Enter Deep Read   [X] Play Now   [Y] Full Game Dossier
 *
 *   MODE 1 (Full-Screen Scrollable Deep Dive — opened via [A]):
 *     - Smooth vertical magazine reader ([UP]/[DOWN]) with 5 full-width 18px chapters:
 *         1. A Primeira Vez (What people felt the first time they played it)
 *         2. Na Comunidade & Imprensa (Locadoras, game centers, Blockbuster, magazines)
 *         3. Espelho do País (How it mirrored Brazil, Japan, or America)
 *         4. Pirataria, Clones & Acesso (Historical & cultural journalism, zero piracy links)
 *         5. Vozes Reais da Comunidade (Up to 6 live player quotes & press reviews from CDB3/X!)
 *     - [A] Play Now   [Y] Full Dossier   [L1]/[R1] Next/Prev Game   [B] Back to Shelf
 */
#ifndef UI_CULTURES_H
#define UI_CULTURES_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cultural_atlas_data.h"

#define CULT_WORLD_COUNT 4
#define CULT_MAX_WORLD   64

static int g_cult_world  = 0; /* 0=Brasil, 1=Japão, 2=América, 3=Pirataria */
static int g_cult_sel    = 0; /* selected entry within current world */
static int g_cult_deep   = 0; /* 0=Shelf Browse, 1=Scrollable Deep Read */
static int g_cult_scroll = 0; /* vertical scroll px in Deep Read */
static int g_cult_max_sc = 0; /* computed max scroll px */

static int g_cult_resolved_idx[CULT_MAX_WORLD];
static int g_cult_resolved_gi[CULT_MAX_WORLD];
static int g_cult_resolved_cnt   = 0;
static int g_cult_resolved_world = -1;
static int g_cult_world_counts[CULT_WORLD_COUNT] = {0, 0, 0, 0};
static int g_cult_counts_ready   = 0;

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
    for (int w = 0; w < CULT_WORLD_COUNT; w++) g_cult_world_counts[w] = 0;
    for (int i = 0; i < CULT_TOTAL_ENTRIES; i++) {
        int w = (int)g_culture_entries[i].world;
        if (w >= 0 && w < CULT_WORLD_COUNT && cult_find_game(g_culture_entries[i].game_id) >= 0) {
            g_cult_world_counts[w]++;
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
        int gi = cult_find_game(g_culture_entries[i].game_id);
        if (gi >= 0) {
            g_cult_resolved_idx[g_cult_resolved_cnt] = i;
            g_cult_resolved_gi[g_cult_resolved_cnt]  = gi;
            g_cult_resolved_cnt++;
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

static void act_open_cultures_world(int world) {
    if (world < 0 || world >= CULT_WORLD_COUNT) world = 0;
    g_cult_world = world;
    g_cult_sel = 0;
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

/* Helper: measure wrapped line count cleanly using exact 18px font metrics */
static int cult_measure_wrapped_h(const char *txt, int max_w, int max_lines, TypoRole role) {
    if (!txt || !txt[0]) return 0;
    /* Draw outside viewport (y = -4000, clip_top = 0, clip_bot = 0) to get exact height! */
    return draw_role_wrapped_clean(g_fb, 0, -4000, max_w, max_lines, txt, 0, role, 0, 0);
}

/* =========================================================================
 * MODE 1: FULL-SCREEN SCROLLABLE MAGAZINE DEEP DIVE
 * ========================================================================= */
static void render_cultures_deep_read(const CuratorPalette *P, const CultureEntry *ce, int gi) {
    int pt = (g_prefs.language == LANG_PT);
    uint16_t wacc = culture_world_accent(g_cult_world);

    /* Dark warm archival canvas */
    fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);

    int vp_top = 34;
    int vp_bot = C_H - 34;
    int vp_h   = vp_bot - vp_top;
    int y = vp_top - g_cult_scroll;

    /* 1. Magazine Masthead Hero Banner (height 142px) */
    int mast_h = 142;
    if (y + mast_h > vp_top && y < vp_bot) {
        int my = y;
        /* Clamp backdrop cleanly inside viewport */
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
            fill_rect(g_fb, lx, my + 15, 3, 14, wacc);
            draw_role_text(g_fb, lx + 10, my + 14, lw - 10,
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
    y += mast_h + 14;

    /* 2. Four Rich Editorial Chapters (18px TYPE_BODY, full width 592px!) */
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
            g_cult_world == 3 ? "03 · IMPACTO CULTURAL & MEMÓRIA" : "03 · ESPELHO DO PAÍS & DA CULTURA",
            g_cult_world == 3 ? "03 · CULTURAL IMPACT & MEMORY" : "03 · MIRROR OF THE COUNTRY & CULTURE",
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

        if (y >= vp_top - 24 && y < vp_bot) {
            if (y >= vp_top && y + 16 <= vp_bot) {
                fill_rect(g_fb, tx, y + 2, 4, 14, chapters[c].col);
                draw_role_text(g_fb, tx + 11, y, tw - 12, kicker, chapters[c].col, TYPE_BADGE);
            }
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

    /* 3. Chapter 05: REAL COMMUNITY VOICES FROM X & VINTAGE PRESS (Live from CDB3!) */
    const Cdb3Dossier *dos = cdb3_get_dossier(gi);
    int raw_cnt = (dos && dos->opinions_cnt > 0) ? (int)dos->opinions_cnt : 0;
    int op_order[32];
    int ord_cnt = 0;
    if (dos && raw_cnt > 0) {
        /* Prefer authentic player & X quotes ahead of dry score summaries */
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

    /* Right-edge reading progress scrollbar */
    if (g_cult_max_sc > 0) {
        int sb_x = C_W - 8, sb_y = vp_top + 6, sb_h = vp_h - 12;
        fill_rect(g_fb, sb_x, sb_y, 3, sb_h, P->separator);
        int thumb_h = (vp_h * sb_h) / total_h;
        if (thumb_h < 20) thumb_h = 20;
        int thumb_y = sb_y + (g_cult_scroll * (sb_h - thumb_h)) / g_cult_max_sc;
        fill_rect(g_fb, sb_x, thumb_y, 3, thumb_h, wacc);
    }

    /* Sticky Top Header (drawn last so scrolled content clips cleanly underneath!) */
    fill_rect(g_fb, 0, 0, C_W, vp_top, P->surface);
    fill_rect(g_fb, 0, vp_top - 1, C_W, 1, P->separator);
    char top_lbl[120];
    snprintf(top_lbl, sizeof(top_lbl), "< %s", ce->local_name);
    draw_role_text(g_fb, 14, 7, 460, top_lbl, P->text, TYPE_ACTION);
    hit_add(0, 0, 380, vp_top, HIT_DET_BACK, 0, 0);

    char pos_lbl[40];
    int pct = g_cult_max_sc > 0 ? (g_cult_scroll * 100) / g_cult_max_sc : 100;
    snprintf(pos_lbl, sizeof(pos_lbl), "#%d/%d · %d%%", g_cult_sel + 1, g_cult_resolved_cnt, pct);
    int pw = typo_measure(TYPE_BADGE, pos_lbl);
    draw_role_text(g_fb, C_W - 14 - pw, 9, pw + 6, pos_lbl, wacc, TYPE_BADGE);

    /* Sticky Bottom Footer */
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
 * MODE 0: REGIONAL SHELF BROWSER (Brasil 36 · Japão 42 · América 34 · Pirataria 26)
 * ========================================================================= */
static void render_cultures_atlas(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    cultures_resolve_world(g_cult_world);

    if (g_cult_resolved_cnt <= 0) {
        fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);
        draw_role_text(g_fb, 24, 120, C_W - 48,
                       pt ? "Nenhum título catalogado nesta ala." : "No catalog titles in this wing.",
                       P->text2, TYPE_BODY);
        {
            int fy = C_H - 32;
            fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
            fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
            draw_action_hint(g_fb, P, 14, fy + 7, glyph_back(), T(STR_BACK));
        }
        return;
    }

    int ei = g_cult_resolved_idx[g_cult_sel];
    int gi = g_cult_resolved_gi[g_cult_sel];
    const CultureEntry *ce = &g_culture_entries[ei];

    if (g_cult_deep) {
        render_cultures_deep_read(P, ce, gi);
        return;
    }

    uint16_t wacc = culture_world_accent(g_cult_world);

    /* 1. Top Header (y = 0..32) */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    const char *hdr_pt[4] = {
        "< Atlas Cultural · Brasil (TecToy & Locadoras)",
        "< Atlas Cultural · Japão (Famicom & Famitsu)",
        "< Atlas Cultural · América (Console Wars & Arcades)",
        "< Atlas Cultural · Pirataria, Clones & Preservação"
    };
    const char *hdr_en[4] = {
        "< Cultural Atlas · Brazil (Tectoy & Rentals)",
        "< Cultural Atlas · Japan (Famicom & Famitsu)",
        "< Cultural Atlas · America (Console Wars & Arcades)",
        "< Cultural Atlas · Piracy, Clones & Preservation"
    };
    draw_role_text(g_fb, 14, 7, 500, pt ? hdr_pt[g_cult_world] : hdr_en[g_cult_world], P->text, TYPE_ACTION);
    hit_add(0, 0, 380, 32, HIT_DET_BACK, 0, 0);

    char cnt_hdr[32];
    snprintf(cnt_hdr, sizeof(cnt_hdr), "%d / %d", g_cult_sel + 1, g_cult_resolved_cnt);
    int cw_h = typo_measure(TYPE_BADGE, cnt_hdr);
    draw_role_text(g_fb, C_W - 16 - cw_h, 8, cw_h + 6, cnt_hdr, wacc, TYPE_BADGE);

    /* 2. World Switcher Bar (y = 32..64) with live counts per region! */
    fill_rect(g_fb, 0, 32, C_W, 32, P->canvas);
    fill_rect(g_fb, 0, 63, C_W, 1, P->separator);
    const char *w_pt[4] = { "Brasil", "Japão", "América", "Pirataria" };
    const char *w_en[4] = { "Brazil", "Japan", "America", "Piracy" };
    int wx = 14;
    for (int w = 0; w < CULT_WORLD_COUNT; w++) {
        char wlbl[40];
        snprintf(wlbl, sizeof(wlbl), "%s (%d)", pt ? w_pt[w] : w_en[w], g_cult_world_counts[w]);
        int bw = typo_measure(TYPE_BADGE, wlbl) + 18;
        int act = (g_cult_world == w);
        uint16_t ac = culture_world_accent(w);
        fill_rounded(g_fb, wx, 36, bw, 24, 6, act ? ac : P->surface, 255);
        stroke_rounded(g_fb, wx, 36, bw, 24, 6, 1, act ? ac : P->separator);
        draw_role_text(g_fb, wx + 9, 40, bw - 12, wlbl,
                       act ? RGB565(14, 16, 20) : P->text2, TYPE_BADGE);
        hit_add(wx, 34, bw, 28, HIT_V6_BR_TAB, w, 0);
        wx += bw + 8;
    }

    /* 3. FULL-WIDTH CULTURAL STAGE (y = 64..342, height 278px) */
    int stage_y = 64, stage_h = 278;
    {
        int has_bg = draw_game_stage_backdrop(g_fb, P, gi, 0, stage_y, C_W, stage_h, 1);
        if (!has_bg) draw_atmos_stage(g_fb, P, 0, stage_y, C_W, stage_h, wacc);
        fill_rect_alpha(g_fb, 0, stage_y, C_W, stage_h, RGB565(10, 12, 18), 118);

        /* Right Cover Card */
        int cov_w = 114, cov_h = 148;
        int cov_x = C_W - cov_w - 16, cov_y = stage_y + 14;
        fill_rounded(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, 6, P->surface, 225);
        stroke_rounded(g_fb, cov_x - 3, cov_y - 3, cov_w + 6, cov_h + 6, 6, 1, wacc);
        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, cov_x, cov_y, cov_w, cov_h, 0);

        /* Left Editorial Column */
        int lx = 18, lw = cov_x - lx - 16;
        fill_rect(g_fb, lx, stage_y + 13, 3, 14, wacc);
        draw_role_text(g_fb, lx + 10, stage_y + 12, lw - 10,
                       pt ? ce->tag_pt : ce->tag_en, wacc, TYPE_BADGE);

        TypoRole trole = (typo_measure(TYPE_HERO_TITLE, ce->local_name) <= lw) ? TYPE_HERO_TITLE : TYPE_SECTION;
        int th = draw_role_wrapped(g_fb, lx, stage_y + 32, lw, 2, ce->local_name,
                                   P->text, trole, stage_y + 28, stage_y + 84);

        char pmeta[112];
        int yr = gm_year(gi);
        const char *dev = gm_dev(gi);
        if (yr > 0 && dev[0])
            snprintf(pmeta, sizeof(pmeta), "%s · %d · %s", gm_plat_name(gi), yr, dev);
        else if (yr > 0)
            snprintf(pmeta, sizeof(pmeta), "%s · %d", gm_plat_name(gi), yr);
        else
            snprintf(pmeta, sizeof(pmeta), "%s", gm_plat_name(gi));
        draw_role_text(g_fb, lx, stage_y + 34 + th, lw, pmeta, P->text2, TYPE_META);

        /* Kicker + Emotional "First Play" Opening Hook (5 lines, 18px TYPE_BODY!) */
        int ky = stage_y + 58 + th;
        const char *k_txt = (g_cult_world == 3)
            ? (pt ? "O FENÔMENO & A EXPERIÊNCIA:" : "THE PHENOMENON & FEELING:")
            : (pt ? "A PRIMEIRA VEZ & A COMUNIDADE:" : "FIRST PLAY & COMMUNITY FEELING:");
        draw_role_text(g_fb, lx, ky, lw, k_txt, wacc, TYPE_BADGE);

        int by_txt = ky + 20;
        int body_max_y = stage_y + stage_h - 46;
        draw_role_wrapped_clean(g_fb, lx, by_txt, lw, 5,
                                pt ? ce->first_pt : ce->first_en,
                                P->text, TYPE_BODY, by_txt - 2, body_max_y);

        /* Live Real Community Voices badge under the cover art */
        const Cdb3Dossier *dos = cdb3_get_dossier(gi);
        int ops = (dos && dos->opinions_cnt > 0) ? (int)dos->opinions_cnt : 0;
        char vbadge[48];
        if (ops > 0) {
            snprintf(vbadge, sizeof(vbadge), pt ? "+%d vozes reais" : "+%d real voices", ops);
        } else {
            snprintf(vbadge, sizeof(vbadge), pt ? "4 capítulos" : "4 chapters");
        }
        int vbw = typo_measure(TYPE_BADGE, vbadge) + 12;
        if (vbw > cov_w + 8) vbw = cov_w + 8;
        int vbx = cov_x + (cov_w - vbw) / 2;
        int vby = cov_y + cov_h + 10;
        fill_rounded(g_fb, vbx, vby, vbw, 22, 5, RGB565(24, 28, 38), 240);
        stroke_rounded(g_fb, vbx, vby, vbw, 22, 5, 1, wacc);
        draw_role_text(g_fb, vbx + 6, vby + 3, vbw - 8, vbadge, wacc, TYPE_BADGE);

        /* Action Buttons (y = stage_y + stage_h - 40) */
        int ay = stage_y + stage_h - 40;
        if (gm_avail(gi)) {
            draw_face_command(g_fb, P, lx, ay + 3, glyph_confirm()[0], T(STR_PLAY), 1, 118);
            hit_add(lx, ay, 118, 34, HIT_V6_BR_PLAY, gi, 0);
        }
        draw_face_command(g_fb, P, lx + 126, ay + 3, 'X',
                          pt ? "Ler Relatos" : "Deep Read", 1, 152);
        hit_add(lx + 126, ay, 152, 34, HIT_V6_BR_TAB, 200, 0);
        draw_face_command(g_fb, P, lx + 286, ay + 3, 'Y',
                          pt ? "Ficha" : "Dossier", 1, 108);
        hit_add(lx + 286, ay, 108, 34, HIT_V6_BR_DOSSIER, gi, 0);
    }

    /* 4. BOTTOM COVER FILMSTRIP (y = 346..442) */
    {
        int strip_y = 346, strip_h = 96;
        fill_rect(g_fb, 0, strip_y, C_W, strip_h, P->canvas);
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
            int ggi = g_cult_resolved_gi[idx];
            int cx = x0 + k * (cw + gap);
            int cy = strip_y + 8;
            int act = (idx == g_cult_sel);
            fill_rounded(g_fb, cx, cy, cw, ch, 5, P->surface, 255);
            draw_game_cover(g_fb, P, ggi, RES_VAR_CARD, cx + 3, cy + 3, cw - 6, ch - 6, 0);
            if (act) {
                stroke_rounded(g_fb, cx - 2, cy - 2, cw + 4, ch + 4, 6, 2, wacc);
            } else {
                fill_rect_alpha(g_fb, cx, cy, cw, ch, RGB565(10, 12, 18), 96);
                stroke_rounded(g_fb, cx, cy, cw, ch, 5, 1, P->separator);
            }
            hit_add(cx, cy, cw, ch, HIT_V6_BR_ITEM, idx, 0);
        }
    }

    /* 5. Footer */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 12;
        fx = draw_action_hint(g_fb, P, fx, fy + 6, glyph_confirm(), T(STR_PLAY));
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "X", pt ? "Ler Relatos" : "Deep Read");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "Y", pt ? "Ficha" : "Dossier");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "L/R", pt ? "Região" : "Region");
        draw_action_hint(g_fb, P, fx, fy + 6, glyph_back(), T(STR_BACK));
    }
}

static void handle_cultures_input(void) {
    cultures_resolve_world(g_cult_world);

    /* MODE 1: Scrollable Deep Dive Reader input */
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
            if (btn_confirm_pressed()) {
                if (gm_avail(gi)) attempt_launch_game(gi);
                return;
            }
            if (input_was_pressed(FROG_BTN_Y)) {
                act_open_details_tab(gi, 0);
                return;
            }
        }
        return;
    }

    /* MODE 0: Regional Shelf Browser input */
    if (btn_back_pressed()) {
        nav_pop();
        ui_trigger_transition(-1);
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        return;
    }
    if (input_was_pressed(FROG_BTN_L1)) {
        g_cult_world = (g_cult_world + CULT_WORLD_COUNT - 1) % CULT_WORLD_COUNT;
        g_cult_sel = 0;
        g_cult_resolved_world = -1;
        cultures_resolve_world(g_cult_world);
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }
    if (input_was_pressed(FROG_BTN_R1)) {
        g_cult_world = (g_cult_world + 1) % CULT_WORLD_COUNT;
        g_cult_sel = 0;
        g_cult_resolved_world = -1;
        cultures_resolve_world(g_cult_world);
        ui_trigger_stage_fade();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }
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
            if (gm_avail(gi)) attempt_launch_game(gi);
            else act_open_details_tab(gi, 0);
            return;
        }
        if (input_was_pressed(FROG_BTN_X) || input_was_pressed(FROG_BTN_DOWN)) {
            g_cult_deep = 1;
            g_cult_scroll = 0;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            return;
        }
        if (input_was_pressed(FROG_BTN_Y)) {
            act_open_details_tab(gi, 0);
            return;
        }
    }
}

#endif /* UI_CULTURES_H */
