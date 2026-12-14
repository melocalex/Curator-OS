/*
 * ui_locadora.h — MODO LOCADORA (1990s Brazilian Video Game Rental Store 2.5D Experience)
 *
 * Zero-OpenGL 60 FPS MIPS32r2 implementation:
 *   - Real 1990s neighborhood rental-shop photographic backdrop (320x240 .r565 -> 640x480 2x blit <0.5 ms)
 *   - 5 physical 2.5D plastic rental cases standing on the wooden counter with color-coded 3D spines,
 *     plastic specular glare, cast shelf shadows, and yellow "48H #NNN" rental inventory stickers
 *   - [Y] Flip Case: flips the hero rental box to its back cover (gameplay screenshot + specs + post-it)
 *   - Clerk's Note ("Balconista diz") powered by instant <0.05 ms Fable 5.2 pack + curated hook
 *   - Community Comments ("Papo da Galera") cycling real opinions & trivia from CDB3 dossiers ([SELECT])
 *   - 6 themed rental aisles ([L1]/[R1]): Mais Alugados, Sexta 2P, Devolve Segunda, Só 1 Cópia, PT-BR, Caderninho
 */
#ifndef UI_LOCADORA_H
#define UI_LOCADORA_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define LOC_SHELF_COUNT 6
#define LOC_MAX_ITEMS   512

static uint16_t *g_loc_bg_px = NULL;
static uint16_t  g_loc_bg_w  = 0;
static uint16_t  g_loc_bg_h  = 0;
static int       g_loc_bg_tried = 0;

static CouchLLM  g_loc_fbl;
static int       g_loc_fbl_ready = 0;

static int       g_loc_shelf = 0;
static int       g_loc_sel   = 0;
static int       g_loc_flipped = 0;
static int       g_loc_op_idx  = 0;
static int       g_loc_items[LOC_MAX_ITEMS];
static int       g_loc_count = 0;
static int       g_loc_dirty = 1;

static int       g_loc_cached_gi = -1;
static int       g_loc_cached_lang = -1;
static char      g_loc_clerk_note[220];

static void locadora_free_assets(void) {
    free(g_loc_bg_px);
    g_loc_bg_px = NULL;
    g_loc_bg_w = 0;
    g_loc_bg_h = 0;
    g_loc_bg_tried = 0;
    if (g_loc_fbl_ready) {
        couch_llm_free(&g_loc_fbl);
        g_loc_fbl_ready = 0;
    }
    g_loc_cached_gi = -1;
}

static void locadora_ensure_assets(void) {
    if (!g_loc_bg_tried) {
        g_loc_bg_tried = 1;
        char fs[384];
        snprintf(fs, sizeof(fs), "%s/frogui/curator/r565_editorial/locadora_bg.r565", SD_ROOT);
        size_t nb = 0;
        if (res_load_r565_file(fs, 200u * 1024u, &g_loc_bg_px, &g_loc_bg_w, &g_loc_bg_h, &nb) != RES_ST_READY) {
            g_loc_bg_px = NULL;
        }
    }
    if (!g_loc_fbl_ready) {
        char mpath[384];
        snprintf(mpath, sizeof(mpath), "%s/frogui/curator/curator_couch_llm.bin", SD_ROOT);
        if (couch_fbl_init_only(&g_loc_fbl, mpath) == 0) {
            g_loc_fbl_ready = 1;
        }
    }
}

static int loc_str_has(const char *hay, const char *ndl) {
    return (hay && hay[0] && ndl && strcasestr(hay, ndl) != NULL);
}

static int loc_game_score(int gi) {
    int s = 0;
    if (gm_is_masterpiece(gi)) s += 500;
    if (gm_is_classic(gi))     s += 300;
    if (gm_has_cover(gi))      s += 120;
    if (gm_has_ptbr(gi))       s += 45;
    if (ra_has_verified_set(gi)) s += 40;
    if (gm_recent_rank(gi) > 0) s += 30;
    const char *pl = gm_plat_id(gi);
    if (strcmp(pl, "snes") == 0 || strcmp(pl, "sega") == 0) s += 60;
    else if (strcmp(pl, "nes") == 0 || strcmp(pl, "SMS") == 0 || strcmp(pl, "gba") == 0) s += 35;
    /* Deterministic gentle mix so adjacent classics span iconic franchises */
    s += (int)((uint32_t)(gi * 2654435761u) >> 27);
    return s;
}

static int cmp_loc_score_desc(const void *a, const void *b) {
    int ga = *(const int *)a, gb = *(const int *)b;
    int sa = loc_game_score(ga), sb = loc_game_score(gb);
    if (sb != sa) return sb - sa;
    return strcmp(gm_title(ga), gm_title(gb));
}

static int cmp_loc_recent(const void *a, const void *b) {
    int ga = *(const int *)a, gb = *(const int *)b;
    int ra = gm_recent_rank(ga), rb = gm_recent_rank(gb);
    if (ra != rb) return ra - rb;
    return (int)gm_playtime(gb) - (int)gm_playtime(ga);
}

static void locadora_rebuild_shelf(void) {
    g_loc_count = 0;
    int n = gm_count();
    for (int i = 0; i < n && g_loc_count < LOC_MAX_ITEMS; i++) {
        if (!gm_avail(i)) continue;
        const char *g = gm_genre(i);
        int keep = 0;
        switch (g_loc_shelf) {
            case 0: /* Mais Alugados (Classics & Masterpieces) */
                keep = (gm_is_masterpiece(i) || gm_is_classic(i)) && gm_has_cover(i);
                break;
            case 1: /* Sexta à Noite (2P / Couch Action, Fighting, Racing, Sports) */
                keep = (gm_is_classic(i) || gm_is_masterpiece(i) || gm_is_gem(i)) && gm_has_cover(i) &&
                       (loc_str_has(g, "Fight") || loc_str_has(g, "Beat") || loc_str_has(g, "Rac") ||
                        loc_str_has(g, "Sport") || loc_str_has(g, "Soccer") || loc_str_has(g, "Shoot") ||
                        loc_str_has(g, "Action"));
                break;
            case 2: /* Devolve na Segunda (RPGs & Deep Adventures) */
                keep = gm_has_cover(i) &&
                       (loc_str_has(g, "RPG") || loc_str_has(g, "Role") || loc_str_has(g, "Adventure") ||
                        loc_str_has(g, "Strategy") || loc_str_has(g, "Tactic")) &&
                       (gm_is_classic(i) || gm_is_masterpiece(i) || gm_is_gem(i) || gm_has_ptbr(i));
                break;
            case 3: /* Só 1 Cópia (Hidden Gems) */
                keep = gm_is_gem(i) && gm_has_cover(i);
                break;
            case 4: /* Fitas em Português (PT-BR) */
                keep = gm_has_ptbr(i) && gm_has_cover(i);
                break;
            case 5: /* Caderninho da Locadora (Recent / Played) */
                keep = (gm_recent_rank(i) > 0 || gm_playtime(i) > 0);
                break;
        }
        if (keep) g_loc_items[g_loc_count++] = i;
    }

    /* Fallback if Caderninho or a filtered shelf is empty on a fresh profile */
    if (g_loc_count == 0) {
        for (int i = 0; i < n && g_loc_count < 60; i++) {
            if (gm_avail(i) && gm_has_cover(i) && (gm_is_masterpiece(i) || gm_is_classic(i)))
                g_loc_items[g_loc_count++] = i;
        }
    }
    if (g_loc_count > 1) {
        qsort(g_loc_items, (size_t)g_loc_count, sizeof(int),
              g_loc_shelf == 5 ? cmp_loc_recent : cmp_loc_score_desc);
    }
    if (g_loc_sel >= g_loc_count) g_loc_sel = 0;
    if (g_loc_sel < 0) g_loc_sel = 0;
    g_loc_dirty = 0;
    g_loc_flipped = 0;
    g_loc_op_idx = 0;
    g_loc_cached_gi = -1;
}

static void locadora_open(int shelf_idx) {
    if (shelf_idx >= 0 && shelf_idx < LOC_SHELF_COUNT) g_loc_shelf = shelf_idx;
    g_loc_dirty = 1;
    g_loc_flipped = 0;
    g_loc_op_idx = 0;
    locadora_ensure_assets();
    locadora_rebuild_shelf();
    nav_push(SCR_LOCADORA, g_loc_shelf);
}

static void locadora_refresh_clerk_note(int gi) {
    int pt = (g_prefs.language == LANG_PT);
    if (gi == g_loc_cached_gi && pt == g_loc_cached_lang) return;
    g_loc_cached_gi = gi;
    g_loc_cached_lang = pt;
    g_loc_clerk_note[0] = '\0';
    if (gi < 0) return;

    /* 1. Try instant Fable 5.2 rental-shop reaction from curator_fable_pack.bin (<0.05 ms!) */
    if (g_loc_fbl_ready) {
        char plat_up[24];
        const char *praw = gm_plat_id(gi);
        size_t pi = 0;
        for (; praw && praw[pi] && pi + 1 < sizeof(plat_up); pi++)
            plat_up[pi] = (char)toupper((unsigned char)praw[pi]);
        plat_up[pi] = '\0';

        char prompt[256];
        snprintf(prompt, sizeof(prompt), "%s %.48s | %.16s | <START> <OUT>",
                 pt ? "<PT>" : "<EN>", gm_title(gi), plat_up);
        uint32_t seed = (uint32_t)(gi * 2654435761u) ^ (uint32_t)(g_loc_shelf * 131u);
        if (couch_fbl_lookup_only(&g_loc_fbl, prompt, g_loc_clerk_note, sizeof(g_loc_clerk_note), seed) >= 12) {
            return;
        }
    }

    /* 2. Fallback to curated dossier hook */
    const Cdb3Dossier *dos = cdb3_get_dossier(gi);
    if (dos) {
        const char *hk = pt ? c3_dstr(dos, dos->hook_pt_off) : c3_dstr(dos, dos->hook_en_off);
        if (hk && hk[0]) {
            snprintf(g_loc_clerk_note, sizeof(g_loc_clerk_note), "%s", hk);
            return;
        }
    }
    snprintf(g_loc_clerk_note, sizeof(g_loc_clerk_note), "%s",
             pt ? "Clássico disputado na prateleira — leva pra casa e devolve só na segunda!"
                : "Hot weekend rental — grab this cartridge before someone else does!");
}

/* Console-authentic plastic clamshell spine colors */
static void loc_spine_colors(const char *plat, uint16_t *body, uint16_t *hi, uint16_t *stripe) {
    if (!plat) plat = "";
    if (strcmp(plat, "snes") == 0) {
        *body = RGB565(98, 92, 138); *hi = RGB565(142, 134, 186); *stripe = RGB565(224, 72, 72);
    } else if (strcmp(plat, "sega") == 0 || strcmp(plat, "32x") == 0) {
        *body = RGB565(24, 26, 32); *hi = RGB565(64, 68, 80); *stripe = RGB565(212, 42, 42);
    } else if (strcmp(plat, "nes") == 0) {
        *body = RGB565(74, 74, 80); *hi = RGB565(118, 118, 126); *stripe = RGB565(218, 52, 44);
    } else if (strcmp(plat, "SMS") == 0 || strcmp(plat, "gg") == 0) {
        *body = RGB565(34, 66, 128); *hi = RGB565(70, 114, 188); *stripe = RGB565(232, 68, 60);
    } else if (strcmp(plat, "gba") == 0) {
        *body = RGB565(64, 52, 136); *hi = RGB565(108, 92, 188); *stripe = RGB565(250, 198, 70);
    } else {
        *body = RGB565(56, 76, 86); *hi = RGB565(96, 124, 138); *stripe = RGB565(112, 215, 199);
    }
}

/* Fast 2x background blit of 320x240 locadora_bg.r565 -> 640x480 with warm vignette */
static void loc_draw_backdrop(const CuratorPalette *P) {
    if (g_loc_bg_px && g_loc_bg_w == 320 && g_loc_bg_h == 240) {
        for (int sy = 0; sy < 240; sy++) {
            const uint16_t *srow = g_loc_bg_px + sy * 320;
            uint16_t *d0 = g_fb + (sy * 2) * C_W;
            uint16_t *d1 = d0 + C_W;
            for (int sx = 0; sx < 320; sx++) {
                uint16_t px = srow[sx];
                d0[sx * 2]     = px;
                d0[sx * 2 + 1] = px;
                d1[sx * 2]     = px;
                d1[sx * 2 + 1] = px;
            }
        }
        /* Gentle dark scrim on top & bottom so header tabs & counter card read effortlessly */
        fill_rect_alpha(g_fb, 0, 0, C_W, 84, RGB565(10, 8, 12), 165);
        fill_rect_alpha(g_fb, 0, 290, C_W, C_H - 290, RGB565(12, 9, 8), 160);
    } else {
        /* Warm wooden fallback if locadora_bg.r565 is absent */
        fill_rect(g_fb, 0, 0, C_W, 290, P->canvas);
        fill_rect(g_fb, 0, 290, C_W, C_H - 290, RGB565(46, 30, 18));
        fill_rect(g_fb, 0, 288, C_W, 4, RGB565(120, 82, 46));
    }
}

/* Draw a physical 2.5D plastic rental clamshell case tightly matched to the cover's TRUE proportions! */
static void loc_draw_case_3d(const CuratorPalette *P, int gi, int cx, int bottom_y,
                             int max_w, int max_h, int spine_w, int spine_left, int is_hero, int flipped) {
    int pt = (g_prefs.language == LANG_PT);

    /* Query actual cover image first so the 3D case wraps its EXACT real aspect ratio (ZERO black bars!) */
    char cov_p[256] = {0};
    const ResImgSlot *cov_slot = NULL;
    gm_art_path(gi, RES_VAR_CARD, cov_p, sizeof(cov_p));
    if (cov_p[0]) {
        /* Sync-load hero + immediate neighbors so all visible 3D cases know exact art proportions */
        (void)res_art_query(cov_p, RES_VAR_CARD, (is_hero || max_w >= 115) ? 1 : 0, &cov_slot);
    }

    /* Detect any baked letterbox/pillarbox black borders inside the loaded R565 card */
    int crop_x0 = 0, crop_y0 = 0, crop_w = 0, crop_h = 0;
    int nat_w = 116, nat_h = 160;
    if (cov_slot && cov_slot->pixels && cov_slot->w > 8 && cov_slot->h > 8) {
        int sw = (int)cov_slot->w, sh = (int)cov_slot->h;
        int y0_b = 0, y1_b = sh - 1, x0_b = 0, x1_b = sw - 1;
        while (y0_b < sh / 3) {
            int lit = 0;
            const uint16_t *row = cov_slot->pixels + y0_b * sw;
            for (int x = 2; x < sw - 2; x += 4) {
                uint16_t p = row[x];
                if (((p >> 11) & 31) > 2 || ((p >> 5) & 63) > 4 || (p & 31) > 2) { lit = 1; break; }
            }
            if (lit) break;
            y0_b++;
        }
        while (y1_b > (sh * 2) / 3) {
            int lit = 0;
            const uint16_t *row = cov_slot->pixels + y1_b * sw;
            for (int x = 2; x < sw - 2; x += 4) {
                uint16_t p = row[x];
                if (((p >> 11) & 31) > 2 || ((p >> 5) & 63) > 4 || (p & 31) > 2) { lit = 1; break; }
            }
            if (lit) break;
            y1_b--;
        }
        while (x0_b < sw / 3) {
            int lit = 0;
            for (int y = y0_b + 2; y < y1_b - 2; y += 4) {
                uint16_t p = cov_slot->pixels[y * sw + x0_b];
                if (((p >> 11) & 31) > 2 || ((p >> 5) & 63) > 4 || (p & 31) > 2) { lit = 1; break; }
            }
            if (lit) break;
            x0_b++;
        }
        while (x1_b > (sw * 2) / 3) {
            int lit = 0;
            for (int y = y0_b + 2; y < y1_b - 2; y += 4) {
                uint16_t p = cov_slot->pixels[y * sw + x1_b];
                if (((p >> 11) & 31) > 2 || ((p >> 5) & 63) > 4 || (p & 31) > 2) { lit = 1; break; }
            }
            if (lit) break;
            x1_b--;
        }
        crop_x0 = x0_b; crop_y0 = y0_b;
        crop_w = x1_b - x0_b + 1;
        crop_h = y1_b - y0_b + 1;
        if (crop_w < 16 || crop_h < 16) {
            crop_x0 = 0; crop_y0 = 0; crop_w = sw; crop_h = sh;
        }
        nat_w = crop_w;
        nat_h = crop_h;
    } else {
        const char *pl = gm_plat_id(gi);
        if (strcmp(pl, "snes") == 0) { nat_w = 148; nat_h = 104; }
        else if (strcmp(pl, "gb") == 0 || strcmp(pl, "gba") == 0 || strcmp(pl, "ngpc") == 0) { nat_w = 124; nat_h = 124; }
        else { nat_w = 114; nat_h = 158; }
    }

    /* Fit tightly inside (max_w - pad*2, max_h - pad*2) preserving exact native proportions */
    int pad = is_hero ? 4 : 3;
    int avail_w = max_w - pad * 2;
    int avail_h = max_h - pad * 2;
    int art_w = avail_w;
    int art_h = (nat_h * avail_w) / nat_w;
    if (art_h > avail_h) {
        art_h = avail_h;
        art_w = (nat_w * avail_h) / nat_h;
    }
    if (art_w < 54) art_w = 54;
    if (art_h < 54) art_h = 54;

    /* For flipped back cover, ensure enough vertical space for screenshot + yellow note */
    if (is_hero && flipped && art_h < 136) {
        art_h = 136;
        if (art_w < 138) art_w = 138;
    }

    int w = art_w + pad * 2;
    int h = art_h + pad * 2;
    int total_w = w + spine_w;
    int x0 = cx - total_w / 2;
    int y0 = bottom_y - h;
    int face_x = spine_left ? (x0 + spine_w) : x0;
    int spine_x = spine_left ? x0 : (x0 + w);

    uint16_t sp_body, sp_hi, sp_stripe;
    loc_spine_colors(gm_plat_id(gi), &sp_body, &sp_hi, &sp_stripe);

    /* 1. Grounded contact + cast shadow on the wooden counter */
    fill_rounded(g_fb, x0 - 4, bottom_y - 3, total_w + 14, 10, 4, RGB565(8, 5, 4), is_hero ? 195 : 145);
    fill_rounded(g_fb, x0 + 6, y0 + 6, total_w, h, 4, RGB565(8, 5, 4), is_hero ? 115 : 80);

    /* 2. 3D Extruded Plastic Spine matching the exact box height */
    fill_rect(g_fb, spine_x, y0 + 2, spine_w, h - 4, sp_body);
    fill_rect(g_fb, spine_x + 1, y0 + 1, spine_w - 2, 2, sp_hi);
    fill_rect(g_fb, spine_x + (spine_left ? 1 : spine_w - 2), y0 + 2, 2, h - 4, sp_hi);
    fill_rect(g_fb, spine_x + 1, y0 + 12, spine_w - 2, 6, sp_stripe);
    fill_rect(g_fb, spine_x + 1, bottom_y - 18, spine_w - 2, 4, RGB565(242, 212, 92));
    int hinge_x = spine_left ? face_x : (face_x + w - 1);
    fill_rect(g_fb, hinge_x, y0, 2, h, RGB565(12, 12, 16));

    /* 3. Tight Plastic Clamshell Outer Frame (zero wasted black margin!) */
    uint16_t shell_c = RGB565(24, 24, 30);
    fill_rounded(g_fb, face_x, y0, w, h, 4, shell_c, 255);
    int art_x = face_x + pad, art_y = y0 + pad;

    if (is_hero && flipped) {
        /* BACK COVER VIEW: gameplay screenshot + technical specs + yellow sticky note! */
        fill_rect(g_fb, art_x, art_y, art_w, art_h, RGB565(22, 28, 42));
        char gp[160];
        gm_gameplay_path(gi, 0, gp, sizeof(gp));
        const ResImgSlot *slot = NULL;
        int shot_h = (art_h * 48) / 100;
        if (gp[0] && res_art_query(gp, RES_VAR_CARD, 1, &slot) == RES_ST_READY && slot) {
            res_blit_contained(g_fb, P, slot, art_x + 3, art_y + 3, art_w - 6, shot_h, 0);
        } else {
            draw_game_cover(g_fb, P, gi, RES_VAR_CARD, art_x + 3, art_y + 3, art_w - 6, shot_h, 0);
        }
        stroke_rounded(g_fb, art_x + 3, art_y + 3, art_w - 6, shot_h, 2, 1, RGB565(100, 120, 150));

        int sy = art_y + shot_h + 6;
        char spec[64];
        int yr = gm_year(gi);
        snprintf(spec, sizeof(spec), "%s · %d", gm_plat_name(gi), yr > 0 ? yr : 1994);
        draw_role_text(g_fb, art_x + 5, sy, art_w - 10, spec, RGB565(246, 206, 98), TYPE_BADGE);
        sy += 17;

        int ny = sy, nh = art_y + art_h - ny - 3;
        if (nh >= 26) {
            fill_rounded(g_fb, art_x + 4, ny, art_w - 8, nh, 3, RGB565(246, 224, 126), 255);
            fill_rect(g_fb, art_x + 4, ny, art_w - 8, 4, RGB565(214, 182, 74));
            const char *gn = gm_genre(gi);
            char btxt[96];
            snprintf(btxt, sizeof(btxt), "%s · %s",
                     gn[0] ? gn : (pt ? "Clássico" : "Classic"),
                     ra_has_verified_set(gi) ? (pt ? "Conquistas RA" : "RA Trophies")
                                             : (pt ? "Fita Testada" : "Tested Cart"));
            draw_role_wrapped_clean(g_fb, art_x + 8, ny + 7, art_w - 16, 2, btxt,
                                    RGB565(34, 24, 12), TYPE_BADGE, ny, ny + nh);
        }
    } else {
        /* FRONT COVER VIEW: full-bleed cover art loyal to the exact non-black card proportions! */
        if (cov_slot && cov_slot->pixels && crop_w > 0 && crop_h > 0) {
            int sw = (int)cov_slot->w;
            for (int dy = 0; dy < art_h; dy++) {
                int py = art_y + dy;
                if (py < 0 || py >= C_H) continue;
                int sy = crop_y0 + (dy * crop_h) / art_h;
                const uint16_t *srow = cov_slot->pixels + sy * sw;
                uint16_t *drow = g_fb + py * C_W;
                for (int dx = 0; dx < art_w; dx++) {
                    int px = art_x + dx;
                    if (px < 0 || px >= C_W) continue;
                    int sx = crop_x0 + (dx * crop_w) / art_w;
                    drow[px] = srow[sx];
                }
            }
        } else {
            draw_game_cover(g_fb, P, gi, RES_VAR_CARD, art_x, art_y, art_w, art_h, 0);
        }

        /* Subtle glossy plastic sheen across the top & right edge */
        fill_rect_alpha(g_fb, art_x, art_y, art_w, 5, RGB565(255, 255, 255), is_hero ? 36 : 20);
        fill_rect_alpha(g_fb, art_x + art_w - 18, art_y + 5, 13, art_h - 10, RGB565(255, 255, 255), is_hero ? 20 : 10);

        if (!is_hero) {
            fill_rect_alpha(g_fb, x0, y0, total_w, h, RGB565(12, 10, 16), 86);
        } else {
            /* Authentic Yellow Rental Inventory Sticker on top-right of hero box! */
            char code[24];
            snprintf(code, sizeof(code), "#%03d", (gi * 37 + 11) % 999);
            int sw = 48, sh = 30;
            int sx = face_x + w - sw - 5, sy = y0 + 5;
            fill_rounded(g_fb, sx, sy, sw, sh, 3, RGB565(252, 218, 86), 245);
            stroke_rounded(g_fb, sx, sy, sw, sh, 3, 1, RGB565(168, 122, 24));
            draw_role_text(g_fb, sx + 5, sy + 1, sw - 6, "48H", RGB565(148, 24, 18), TYPE_BADGE);
            draw_role_text(g_fb, sx + 5, sy + 15, sw - 6, code, RGB565(28, 22, 14), TYPE_BADGE);

            /* Gold RA trophy pill on bottom-left (never collides with baked PT-BR cover flag!) */
            if (ra_has_verified_set(gi)) {
                fill_rounded(g_fb, art_x + 4, art_y + art_h - 21, 28, 17, 3, RGB565(242, 186, 54), 245);
                draw_role_text(g_fb, art_x + 9, art_y + art_h - 19, 22, "RA", RGB565(24, 18, 8), TYPE_BADGE);
            }
        }
    }

    /* Warm golden spotlight rim on selected cartridge */
    if (is_hero) {
        stroke_rounded(g_fb, x0 - 1, y0 - 1, total_w + 2, h + 2, 5, 2, RGB565(255, 214, 112));
    } else {
        stroke_rounded(g_fb, face_x, y0, w, h, 4, 1, RGB565(64, 58, 52));
    }
}

static void render_locadora(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    locadora_ensure_assets();
    if (g_loc_dirty) locadora_rebuild_shelf();

    /* 1. 1990s Brazilian Rental Store Photographic Backdrop */
    loc_draw_backdrop(P);

    /* 2. Top Rental Store Neon Marquee & Aisle Tabs (y = 0..76) */
    {
        draw_role_text(g_fb, 18, 10, 310,
                       pt ? "LOCADORA CURATOR · ANOS 90" : "CURATOR VIDEO RENTAL · 90s",
                       RGB565(255, 214, 112), TYPE_ACTION);

        char cnt[48];
        snprintf(cnt, sizeof(cnt), "%s %d / %d",
                 pt ? "FITA" : "TAPE", g_loc_count > 0 ? g_loc_sel + 1 : 0, g_loc_count);
        int cw = typo_measure(TYPE_BADGE, cnt) + 16;
        fill_rounded(g_fb, C_W - 18 - cw, 9, cw, 22, 6, RGB565(32, 24, 20), 230);
        stroke_rounded(g_fb, C_W - 18 - cw, 9, cw, 22, 6, 1, RGB565(240, 186, 78));
        draw_role_text(g_fb, C_W - 10 - cw, 12, cw - 8, cnt, RGB565(255, 232, 168), TYPE_BADGE);

        const char *aisles_pt[LOC_SHELF_COUNT] = {
            "Mais Alugados", "Sexta 2P", "Devolve Seg.", "Só 1 Cópia", "PT-BR", "Caderninho"
        };
        const char *aisles_en[LOC_SHELF_COUNT] = {
            "Top Rentals", "Friday 2P", "Weekend RPG", "Rare Gems", "PT-BR", "My Log"
        };
        int ax = 16, ay = 40;
        for (int s = 0; s < LOC_SHELF_COUNT; s++) {
            const char *lbl = pt ? aisles_pt[s] : aisles_en[s];
            int tw = typo_measure(TYPE_BADGE, lbl) + 16;
            if (ax + tw > C_W - 12) break;
            int act = (s == g_loc_shelf);
            fill_rounded(g_fb, ax, ay, tw, 24, 6,
                         act ? RGB565(242, 186, 68) : RGB565(28, 22, 24), act ? 255 : 210);
            stroke_rounded(g_fb, ax, ay, tw, 24, 6, 1,
                           act ? RGB565(255, 234, 158) : RGB565(92, 76, 66));
            draw_role_text(g_fb, ax + 8, ay + 4, tw - 12, lbl,
                           act ? RGB565(24, 16, 8) : RGB565(222, 212, 198), TYPE_BADGE);
            hit_add(ax, ay, tw, 24, HIT_LOCADORA_SHELF, s, 0);
            ax += tw + 6;
        }
    }

    if (g_loc_count == 0) {
        draw_role_text(g_fb, 180, 200, 300,
                       pt ? "Nenhuma fita disponível nesta prateleira." : "No cartridges on this shelf.",
                       P->text, TYPE_BODY);
        render_footer(P, NULL, NULL, NULL, T(STR_BACK));
        return;
    }

    /* 3. 5-Box Physical 2.5D Rental Shelf Carousel standing on the counter (y = 84..286) */
    int shelf_y = 282;
    int draw_order[5] = { -2, 2, -1, 1, 0 };
    for (int k = 0; k < 5; k++) {
        int off = draw_order[k];
        if (g_loc_count < 3 && (off == -2 || off == 2)) continue;
        if (g_loc_count < 2 && off != 0) continue;
        int idx = (g_loc_sel + off + g_loc_count * 4) % g_loc_count;
        int gi = g_loc_items[idx];
        if (off == -2) {
            loc_draw_case_3d(P, gi, 58, shelf_y - 12, 92, 108, 9, 1, 0, 0);
        } else if (off == 2) {
            loc_draw_case_3d(P, gi, C_W - 58, shelf_y - 12, 92, 108, 9, 0, 0, 0);
        } else if (off == -1) {
            loc_draw_case_3d(P, gi, 166, shelf_y - 6, 124, 144, 12, 1, 0, 0);
            hit_add(104, shelf_y - 150, 124, 146, HIT_LOCADORA_STEP, -1, 0);
        } else if (off == 1) {
            loc_draw_case_3d(P, gi, C_W - 166, shelf_y - 6, 124, 144, 12, 0, 0, 0);
            hit_add(C_W - 228, shelf_y - 150, 124, 146, HIT_LOCADORA_STEP, 1, 0);
        } else {
            loc_draw_case_3d(P, gi, C_W / 2, shelf_y, 198, 194, 16, 1, 1, g_loc_flipped);
            hit_add(C_W / 2 - 105, shelf_y - 194, 210, 194, HIT_LOCADORA_PLAY, gi, 0);
        }
    }

    /* 4. BALCÃO DA LOCADORA — Clerk's Note + Community Opinions Card (y = 294..444) */
    int gi = g_loc_items[g_loc_sel];
    locadora_refresh_clerk_note(gi);
    const Cdb3Dossier *dos = cdb3_get_dossier(gi);

    int cy = 294, ch = 148;
    fill_rounded(g_fb, 14, cy, C_W - 28, ch, 10, RGB565(20, 16, 18), 236);
    stroke_rounded(g_fb, 14, cy, C_W - 28, ch, 10, 1, RGB565(138, 104, 62));
    /* Vertical wooden divider between Balconista (left) and Papo da Galera (right) */
    fill_rect(g_fb, 342, cy + 12, 1, ch - 24, RGB565(84, 66, 48));

    /* Left half: Title, platform/year, & Balconista comment */
    {
        draw_role_text(g_fb, 26, cy + 8, 308, gm_title(gi), RGB565(255, 248, 232), TYPE_SECTION);
        char meta[96];
        int yr = gm_year(gi);
        const char *gn = gm_genre(gi);
        snprintf(meta, sizeof(meta), "%s%s%s%s%s",
                 gm_plat_name(gi),
                 yr > 0 ? " · " : "",
                 yr > 0 ? (snprintf(meta + 64, 16, "%d", yr), meta + 64) : "",
                 gn[0] ? " · " : "",
                 gn[0] ? gn : "");
        /* Rebuild meta cleanly without overlap */
        if (yr > 0 && gn[0]) snprintf(meta, sizeof(meta), "%s · %d · %s", gm_plat_name(gi), yr, gn);
        else if (yr > 0)     snprintf(meta, sizeof(meta), "%s · %d", gm_plat_name(gi), yr);
        else                 snprintf(meta, sizeof(meta), "%s", gm_plat_name(gi));
        draw_role_text(g_fb, 26, cy + 32, 308, meta, RGB565(234, 198, 122), TYPE_META);

        /* Balconista badge */
        fill_rounded(g_fb, 26, cy + 56, 128, 18, 4, RGB565(46, 36, 22), 255);
        draw_role_text(g_fb, 32, cy + 58, 118,
                       pt ? "BALCONISTA DIZ:" : "CLERK'S NOTE:",
                       RGB565(112, 215, 199), TYPE_BADGE);

        draw_role_wrapped_clean(g_fb, 26, cy + 78, 306, 3, g_loc_clerk_note,
                                RGB565(242, 240, 234), TYPE_META, cy + 74, cy + ch - 6);
    }

    /* Right half: Papo da Galera (Real Community Opinions + Trivia!) */
    {
        int rx = 356, rw = C_W - 26 - rx;
        int op_cnt = (dos && dos->opinions_cnt > 0) ? (int)dos->opinions_cnt : 0;
        const char *triv = dos ? (pt ? c3_dstr(dos, dos->trivia_pt_off) : c3_dstr(dos, dos->trivia_en_off)) : "";
        int has_triv = (triv && triv[0]);
        /* Build ordered indices preferring authentic player/community quotes over dry score notices */
        int op_order[32];
        int ord_cnt = 0;
        if (dos && op_cnt > 0) {
            for (int pass = 0; pass < 2; pass++) {
                for (int oi = 0; oi < op_cnt && ord_cnt < 32; oi++) {
                    const char *q = pt ? c3_dstr(dos, dos->opinions[oi].pt_off) : c3_dstr(dos, dos->opinions[oi].en_off);
                    int is_dry = (!q || strncmp(q, "Nota registrada", 15) == 0 || strncmp(q, "Nota histórica", 14) == 0 ||
                                  strncmp(q, "Recorded score", 14) == 0 || strncmp(q, "Historical score", 16) == 0);
                    if ((pass == 0 && !is_dry) || (pass == 1 && is_dry)) op_order[ord_cnt++] = oi;
                }
            }
        }
        int total_notes = ord_cnt + (has_triv ? 1 : 0);

        char rhdr[64];
        if (total_notes > 0) {
            int cur_n = (g_loc_op_idx % total_notes) + 1;
            snprintf(rhdr, sizeof(rhdr), "%s (%d/%d)",
                     pt ? "PAPO DA GALERA" : "PLAYER COMMENTS", cur_n, total_notes);
        } else {
            snprintf(rhdr, sizeof(rhdr), "%s", pt ? "MEMÓRIA DE LOCADORA" : "RENTAL SHOP NOTE");
        }
        draw_role_text(g_fb, rx, cy + 10, rw, rhdr, RGB565(255, 206, 98), TYPE_BADGE);

        const char *quote = NULL;
        const char *author = NULL;
        if (total_notes > 0) {
            int slot = g_loc_op_idx % total_notes;
            if (slot < ord_cnt && dos) {
                const Cdb3Opinion *op = &dos->opinions[op_order[slot]];
                quote = pt ? c3_dstr(dos, op->pt_off) : c3_dstr(dos, op->en_off);
                if (!quote || !quote[0]) quote = c3_dstr(dos, op->en_off);
                author = c3_dstr(dos, op->source_off);
            } else if (has_triv) {
                quote = triv;
                author = pt ? "Curiosidade de Balcão" : "Shop Trivia";
            }
        }
        if (!quote || !quote[0]) {
            quote = pt ? "Fita muito procurada nos fins de semana. Aperte Y para virar a caixa ou A para alugar!"
                       : "A weekend shelf favorite. Press Y to flip the case or A to rent and play!";
            author = pt ? "Caderninho Curator" : "Curator Rental Log";
        }

        draw_role_wrapped_clean(g_fb, rx, cy + 32, rw, 4, quote,
                                RGB565(224, 232, 244), TYPE_META, cy + 30, cy + ch - 24);
        if (author && author[0]) {
            char byline[72];
            snprintf(byline, sizeof(byline), "— %s", author);
            draw_role_text(g_fb, rx, cy + ch - 22, rw, byline, RGB565(152, 186, 182), TYPE_BADGE);
        }
        hit_add(rx, cy, rw, ch, HIT_LOCADORA_NEXT_OP, 0, 0);
    }

    /* 5. Tactile Footer Bar (y = 448..480) */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, RGB565(16, 13, 14));
        fill_rect(g_fb, 0, fy, C_W, 1, RGB565(104, 78, 48));
        int fx = 12;
        fx = draw_action_hint(g_fb, P, fx, fy + 6, glyph_confirm(), pt ? "Alugar" : "Rent");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "Y", g_loc_flipped ? (pt ? "Frente" : "Front") : (pt ? "Virar" : "Flip"));
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "X", pt ? "Dica" : "Pick");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "SEL", pt ? "Papo" : "Quote");
        fx = draw_action_hint(g_fb, P, fx, fy + 6, "L/R", pt ? "Setor" : "Aisle");
        draw_action_hint(g_fb, P, fx, fy + 6, glyph_back(), T(STR_BACK));
    }
}

static void handle_locadora_input(void) {
    if (btn_back_pressed()) {
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        locadora_free_assets();
        nav_pop();
        return;
    }
    if (g_loc_count == 0) return;

    if (input_was_pressed(FROG_BTN_LEFT)) {
        g_loc_sel = (g_loc_sel - 1 + g_loc_count) % g_loc_count;
        g_loc_flipped = 0;
        g_loc_op_idx = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_RIGHT)) {
        g_loc_sel = (g_loc_sel + 1) % g_loc_count;
        g_loc_flipped = 0;
        g_loc_op_idx = 0;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_L1)) {
        g_loc_shelf = (g_loc_shelf - 1 + LOC_SHELF_COUNT) % LOC_SHELF_COUNT;
        g_loc_sel = 0;
        locadora_rebuild_shelf();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_R1)) {
        g_loc_shelf = (g_loc_shelf + 1) % LOC_SHELF_COUNT;
        g_loc_sel = 0;
        locadora_rebuild_shelf();
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_Y)) {
        g_loc_flipped = !g_loc_flipped;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_SELECT)) {
        g_loc_op_idx++;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_was_pressed(FROG_BTN_X)) {
        /* Clerk's Surprise Recommendation! */
        if (g_loc_count > 1) {
            int nxt = (int)((g_loc_sel + 3 + ((uint32_t)time(NULL) ^ (g_usb_poll_tick * 17u))) % (uint32_t)g_loc_count);
            if (nxt == g_loc_sel) nxt = (g_loc_sel + 1) % g_loc_count;
            g_loc_sel = nxt;
            g_loc_flipped = 0;
            g_loc_op_idx = 0;
            curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
        }
    } else if (input_was_pressed(FROG_BTN_START)) {
        int gi = g_loc_items[g_loc_sel];
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        nav_push(SCR_DETAILS, gi);
    } else if (btn_confirm_pressed()) {
        int gi = g_loc_items[g_loc_sel];
        curator_sfx(CSFX_LAUNCH, g_prefs.ui_sounds);
        attempt_launch_game(gi);
    }
}

#endif /* UI_LOCADORA_H */
