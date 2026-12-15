/* Curator World CW05 — "Liga das 20 Insígnias (1989–2008)" + 20-Game First-Person POV Viewer!
 * - 20 Pokémon-style Game Achievement Badges (1 per year 1989–2008), synced directly with
 *   REAL RetroAchievements (`g_ra`) AND real cartridge play sessions!
 * - Every NPC/Friend in Teresina, Japan & USA displays their own earned Game Badges in dialogue!
 * - Full-Screen First-Person View of ALL 20 GAMES: streams era-authentic hardware POV scenes
 *   (1989 Game Boy LCD, 1992 Arcade Cabinet, 1994-1997 Bedroom CRT TV, 2001-2008 Modern TV)
 *   at ZERO permanent RAM and composites each game's real art + CRT scanlines onto the screen!
 * - World Evolution (Era I -> Era V) driven by earned Badges! Zero heap allocs, MIPS32r2 safe. */

enum { CW_BADGE_COUNT = 20 };

typedef struct {
    uint16_t year;
    uint8_t  pov_kind;  /* 0=Game Boy LCD, 1=1992 Arcade Cab, 2=1990s Bedroom CRT, 3=2000s Modern TV */
    uint8_t  act;       /* 0..4 */
    const char *pt_name, *en_name;
    const char *game_label;
    const char *leader_pt, *leader_en;
    const char *rom_primary, *rom_fallback;
    uint16_t col_main, col_hi, col_rim;
    uint8_t  icon_kind; /* 0..7 distinct metallic shapes */
} CwBadgeDef;

static const CwBadgeDef cw_badges[CW_BADGE_COUNT] = {
    /* ACT I — 1989-1992 */
    {1989, 0, 0, "Bloco 89",    "Block 89",    "Tetris (GB)",           "Dito · Rebobina",      "Dito · Rebobina",
     "gb_tetris", "gba_tetris", RGB565(72,212,134), RGB565(174,255,206), RGB565(32,118,72), 0},
    {1990, 2, 0, "Estrela 90",  "Star 90",     "Super Mario World",     "Vó Lia / Kyoto",       "Vó Lia / Kyoto",
     "snes_super_mario_world", "gba_super_mario_advance_2_super_mario_world", RGB565(248,204,58), RGB565(255,246,174), RGB565(168,112,24), 1},
    {1991, 2, 0, "Anel 91",     "Ring 91",     "Sonic the Hedgehog",    "Eco Veloz · Akihab.",  "Speedster · Akihab.",
     "gba_sonic_the_hedgehog_genesis", "SMS_sonic_the_hedgehog", RGB565(64,158,246), RGB565(178,228,255), RGB565(28,78,156), 2},
    {1992, 1, 0, "Dragão 92",   "Dragon 92",   "Mortal Kombat",         "Téo · CSU / Chicago",  "Téo · CSU / Chicago",
     "snes_ultimate_mortal_kombat_3", "sega_ultimate_mortal_kombat_3", RGB565(232,68,58), RGB565(255,184,124), RGB565(132,26,26), 3},

    /* ACT II — 1993-1996 */
    {1993, 1, 1, "Escudo 93",   "Slayer 93",   "DOOM",                  "Midway Lab · Chicago", "Midway Lab · Chicago",
     "gba_doom", "32x_doom", RGB565(214,82,62), RGB565(255,196,154), RGB565(118,36,28), 3},
    {1994, 2, 1, "Visor 94",    "Visor 94",    "Super Metroid",         "Caçadora · Taito JP",  "Hunter · Taito JP",
     "snes_super_metroid", "gba_metroid_fusion", RGB565(242,138,48), RGB565(255,224,138), RGB565(142,58,22), 4},
    {1995, 2, 1, "Tempo 95",    "Epoch 95",    "Chrono Trigger",        "Viajante · Kyoto JP",  "Traveler · Kyoto JP",
     "snes_chrono_trigger", "gba_final_fantasy_vi_advance", RGB565(168,108,246), RGB565(228,194,255), RGB565(84,46,152), 5},
    {1996, 0, 1, "Bola 96",     "Master 96",   "Pokémon Red",           "Mercado 96 · Teresina","Market 96 · Teresina",
     "gb_pokemon_red_version", "gb_pokemon_blue_version", RGB565(236,78,78), RGB565(255,244,244), RGB565(136,34,34), 2},

    /* ACT III — 1997-2000 */
    {1997, 2, 2, "Matéria 97",  "Materia 97",  "Final Fantasy",         "Guerreiro · Shibuya",  "Merc · Shibuya",
     "gba_final_fantasy_vi_advance", "gb_final_fantasy_adventure", RGB565(74,218,176), RGB565(198,255,238), RGB565(28,124,96), 1},
    {1998, 0, 2, "Codec 98",    "Codec 98",    "Metal Gear Solid",      "Espião · Tower CD JP", "Spy · Tower CD JP",
     "gb_metal_gear_solid", "nes_metal_gear", RGB565(64,214,198), RGB565(184,255,244), RGB565(24,114,108), 6},
    {1999, 1, 2, "Skate 99",    "Skate 99",    "Tony Hawk Pro Skater",  "Kadu · Píer CA",       "Kadu · CA Pier",
     "gb_tony_hawk_s_pro_skater_2", "gb_tony_hawk_s_pro_skater", RGB565(248,176,52), RGB565(255,236,156), RGB565(152,96,24), 0},
    {2000, 0, 2, "Triforce 00", "Oracle 00",   "Zelda: Oracle",         "Campus Seattle · EUA", "Seattle Campus · USA",
     "gb_the_legend_of_zelda_oracle_of_ages", "gb_zelda_links_awakening", RGB565(244,212,68), RGB565(255,248,188), RGB565(156,124,26), 1},

    /* ACT IV — 2001-2004 */
    {2001, 3, 3, "Volante 01",  "Liberty 01",  "Grand Theft Auto",      "LA E3 Plaza · EUA",    "LA E3 Plaza · USA",
     "gba_grand_theft_auto", "gb_grand_theft_auto_2", RGB565(234,104,132), RGB565(255,204,218), RGB565(136,44,68), 2},
    {2002, 3, 3, "Fusão 02",    "Fusion 02",   "Metroid Fusion",        "E3 Show Floor · LA",   "E3 Show Floor · LA",
     "gba_metroid_fusion", "gba_metroid_zero_mission", RGB565(82,172,248), RGB565(198,236,255), RGB565(34,86,158), 4},
    {2003, 3, 3, "Areias 03",   "Sands 03",    "Prince of Persia",      "Chicago Blvd · EUA",   "Chicago Blvd · USA",
     "gba_prince_of_persia_the_sands_of_time", "snes_prince_of_persia", RGB565(236,178,84), RGB565(255,236,184), RGB565(146,96,34), 5},
    {2004, 3, 3, "Troféu 04",   "Circuit 04",  "Mario Kart Circuit",    "Albertão · Teresina",  "Albertão · Teresina",
     "gba_mario_kart_super_circuit", "snes_super_mario_kart", RGB565(248,96,74), RGB565(255,212,172), RGB565(146,42,32), 1},

    /* ACT V — 2005-2008 */
    {2005, 3, 4, "Eclipse 05",  "Aria 05",     "Castlevania Aria",      "Narita · Tóquio JP",   "Narita · Tokyo JP",
     "gba_castlevania_aria_of_sorrow", "gba_castlevania", RGB565(184,96,238), RGB565(236,194,255), RGB565(94,42,142), 3},
    {2006, 3, 4, "Coroa 06",    "Minish 06",   "Zelda: Minish Cap",     "Estúdio Seattle · EUA","Seattle Studio · USA",
     "gba_the_legend_of_zelda_the_minish_cap", "gba_classic_nes_series_the_legend_of_zelda", RGB565(86,214,118), RGB565(196,255,208), RGB565(38,118,58), 1},
    {2007, 3, 4, "Portal 07",   "Portal 07",   "Kirby & Portal Era",    "Piloto · Terminal EUA","Explorer · USA Gate",
     "gba_kirby_nightmare_in_dream_land", "snes_kirby_super_star", RGB565(255,162,52), RGB565(104,216,255), RGB565(46,118,196), 7},
    {2008, 1, 4, "Lenda 08",    "Legend 08",   "Metal Slug Advance",    "Guardião · Museu PI",  "Guardian · Piauí Mus.",
     "gba_metal_slug_advance", "ngpc_metal_slug_2nd_mission", RGB565(252,216,74), RGB565(255,252,208), RGB565(166,118,22), 6}
};

static int cw_badge_find_rom(int b) {
    if (b < 0 || b >= CW_BADGE_COUNT) return -1;
    int gi = cdb3_find_id(cw_badges[b].rom_primary);
    if (gi < 0 && cw_badges[b].rom_fallback) gi = cdb3_find_id(cw_badges[b].rom_fallback);
    return (gi >= 0 && gi < gm_count()) ? gi : -1;
}

static int cw_badge_ra_progress(int b, int *out_total) {
    if (out_total) *out_total = 0;
    int gi = cw_badge_find_rom(b);
    if (gi < 0) return -1;
    const RaIndexRec *rec = ra_lookup_game(gi);
    if (!rec) return -1;
    if (out_total) *out_total = (int)rec->num_achievements;
    return ra_user_unlocked_count(rec->ra_game_id);
}

static int cw_badge_count(void) {
    return cw_popcount32(cw.hist.badges_mask & 0xFFFFFu);
}

/* World Evolution Stage (1..5) driven by earned Game Achievement Badges! */
static int cw_badge_evolution_stage(void) {
    int c = cw_badge_count();
    if (c >= 16) return 5; /* Era V: 2005-2008 League Champion */
    if (c >= 10) return 4; /* Era IV: 2001-2004 USA Direct Flights */
    if (c >= 6)  return 3; /* Era III: 1997-2000 Shibuya & PS1 */
    if (c >= 2)  return 2; /* Era II: 1993-1996 Japan Direct Flights */
    return 1;              /* Era I: 1989-1992 Parque Piauí */
}

static const char *cw_badge_evo_title(int stage) {
    switch (stage) {
        case 5: return cw_lang("ERA V · LIGA 2008",   "ERA V · 2008 LEAGUE");
        case 4: return cw_lang("ERA IV · EUA 01-04",  "ERA IV · USA 01-04");
        case 3: return cw_lang("ERA III · CD 97-00",  "ERA III · CD 97-00");
        case 2: return cw_lang("ERA II · JP 93-96",   "ERA II · JP 93-96");
        default:return cw_lang("ERA I · 89-92",       "ERA I · 89-92");
    }
}

static void cw_badge_award(int b, int announce) {
    if (b < 0 || b >= CW_BADGE_COUNT) return;
    if (cw.hist.badges_mask & (1u << b)) return;
    int old_evo = cw_badge_evolution_stage();
    cw.hist.badges_mask |= (1u << b);
    cw_hist_unlock_era(b, 0);
    cw_hist_add_xp(140, 30);
    int new_evo = cw_badge_evolution_stage();
    cw_save();
    if (announce) {
        char msg[112];
        if (new_evo > old_evo) {
            snprintf(msg, sizeof(msg), cw_lang("EVOLUÇÃO! Insígnia %s -> %s (%d/20)!",
                                               "EVOLVED! %s Badge -> %s (%d/20)!"),
                     cw_lang(cw_badges[b].pt_name, cw_badges[b].en_name),
                     cw_badge_evo_title(new_evo), cw_badge_count());
        } else {
            snprintf(msg, sizeof(msg), cw_lang("INSÍGNIA %s (%s) CONQUISTADA! (%d/20)",
                                               "%s BADGE (%s) EARNED! (%d/20)"),
                     cw_lang(cw_badges[b].pt_name, cw_badges[b].en_name),
                     cw_badges[b].game_label, cw_badge_count());
        }
        show_toast(msg);
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
    }
}

/* Auto-sync all 20 Badges against REAL RetroAchievements (`g_ra`) & in-world milestones! */
static void cw_badges_sync(int announce) {
    for (int b = 0; b < CW_BADGE_COUNT; b++) {
        if (cw.hist.badges_mask & (1u << b)) continue;
        int total = 0;
        if (cw_badge_ra_progress(b, &total) > 0) cw_badge_award(b, announce);
    }
    if ((cw.prog.owned_pirate & (1u << 31)) && !(cw.hist.badges_mask & (1u << 3))) cw_badge_award(3, announce);
    if (cw.pos.stage >= 2 && !(cw.hist.badges_mask & (1u << 1))) cw_badge_award(1, announce);
    if (cw_has_flag(4) && !(cw.hist.badges_mask & (1u << 0))) cw_badge_award(0, announce);
    if (cw.prog.bike_steps >= 40 && !(cw.hist.badges_mask & (1u << 2))) cw_badge_award(2, announce);
}

/* Open Full-Screen FIRST-PERSON GAME VIEW for ANY of the 20 Games (streams playing_pov.png at 0 RAM!) */
static void cw_badge_open_game_pov(int badge_idx) {
    if (!cw.pack || !cw.bg || badge_idx < 0 || badge_idx >= CW_BADGE_COUNT) return;
    uint32_t off = c3_rd32(cw.pack->play_off);
    uint32_t crc = c3_rd32(cw.pack->play_crc);
    if (!off || !crc) {
        show_toast(cw_lang("Visão 1ª Pessoa indisponível neste pack", "1st-Person Game POV unavailable"));
        return;
    }
    FILE *f = fopen(CW_PACK, "rb");
    if (!f) return;
    int ok = !fseek(f, (long)off, SEEK_SET) &&
             fread(cw.bg, CW_REEL_BYTES, 1, f) == 1 &&
             c3_crc32((uint8_t *)cw.bg, CW_REEL_BYTES) == crc;
    fclose(f);
    if (ok) {
        cw.game_pov = badge_idx + 1; /* 1..20 */
        cw.book = 0;
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
    } else {
        cw_read_room(cw.pos.room);
    }
}

static void cw_badge_close_game_pov(void) {
    cw.game_pov = 0;
    cw_read_room(cw.pos.room); /* Restore room terrain cleanly! */
}

static void cw_badge_launch_from_pov(int badge_idx) {
    if (badge_idx < 0 || badge_idx >= CW_BADGE_COUNT) return;
    int gi = cw_badge_find_rom(badge_idx);
    cw.prog.games_played++;
    cw_badge_award(badge_idx, 1);
    cw_check_achievements();
    cw_badge_close_game_pov();
    if (gi >= 0 && gi < gm_count()) {
        cw.card = gi + 1;
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
    } else {
        show_toast(cw_lang("Insígnia registrada! Cartucho pronto no catálogo!",
                           "Badge recorded! Cartridge ready in catalog!"));
    }
}

/* Draw Full-Screen First-Person View of the Selected Game (Real Hardware Hands + Live Game on CRT/LCD!) */
static void cw_badge_draw_game_pov(const CuratorPalette *P) {
    int b = cw.game_pov - 1;
    if (b < 0 || b >= CW_BADGE_COUNT) { cw_badge_close_game_pov(); return; }
    const CwBadgeDef *d = &cw_badges[b];
    int slot = d->pov_kind & 3;
    const uint16_t *frame = cw.bg + slot * 400 * 300;
    for (int y = 0; y < C_H; y++) {
        const uint16_t *row = frame + (y * 5 / 8) * 400;
        for (int x = 0; x < C_W; x++) g_fb[y * C_W + x] = row[x * 5 / 8];
    }

    /* Pixel-measured inner glass rectangles for each of the 4 First-Person hardware POVs! */
    static const int scr[4][4] = {
        {214, 120, 220, 170}, /* 0: 1989 Game Boy LCD */
        {189, 137, 253, 186}, /* 1: 1992 Arcade Cabinet CRT */
        {214,  65, 216, 167}, /* 2: 1994-1997 Bedroom CRT TV */
        {190,  70, 250, 175}  /* 3: 2001-2008 Modern Flat-Panel TV */
    };
    int sx = scr[slot][0], sy = scr[slot][1], sw = scr[slot][2], sh = scr[slot][3];
    fill_rect(g_fb, sx, sy, sw, sh, slot == 0 ? RGB565(34, 62, 34) : RGB565(14, 18, 28));

    /* Composite THIS EXACT GAME's real artwork right onto the glowing glass screen! */
    int gi = cw_badge_find_rom(b);
    if (gi >= 0 && gi < gm_count()) {
        draw_game_cover(g_fb, P, gi, RES_VAR_CARD, sx + 4, sy + 4, sw - 8, sh - 8, 0);
    } else {
        draw_role_text(g_fb, sx + 16, sy + sh / 2 - 12, sw - 32, d->game_label, P->focus, TYPE_ACTION);
    }

    /* Authentic CRT / Game Boy LCD scanlines & soft glass reflection! */
    for (int y = sy; y < sy + sh; y += 2) {
        uint16_t *row = g_fb + y * C_W;
        uint16_t tint = slot == 0 ? RGB565(24, 52, 22) : RGB565(8, 10, 16);
        int a = slot == 0 ? 48 : 38;
        for (int x = sx; x < sx + sw; x++) row[x] = blend565(row[x], tint, a);
    }
    /* Diagonal CRT glass reflection highlight */
    for (int k = 0; k < 28; k++) {
        int gx = sx + 8 + k, gy = sy + 6 + k / 2;
        if (gx < sx + sw - 4 && gy < sy + sh - 4)
            g_fb[gy * C_W + gx] = blend565(g_fb[gy * C_W + gx], RGB565(255, 255, 255), 55);
    }

    /* Compact translucent bottom HUD strip with Badge status, RA count & direct Play button! */
    int has = (cw.hist.badges_mask & (1u << b)) != 0;
    int ra_tot = 0, ra_got = cw_badge_ra_progress(b, &ra_tot);
    cw_panel(P, 20, 366, 600, 102);

    char hdr[96];
    snprintf(hdr, sizeof(hdr), "#%d/20 · %u · %s — %s",
             b + 1, d->year, d->game_label, cw_lang(d->pt_name, d->en_name));
    draw_role_text(g_fb, 38, 376, 564, hdr, has ? P->focus : P->text, TYPE_ACTION);

    char sub[112];
    if (ra_tot > 0 && ra_got >= 0) {
        snprintf(sub, sizeof(sub), cw_lang("Líder: %s · RetroAchievements: %d/%d · %s",
                                           "Master: %s · RetroAchievements: %d/%d · %s"),
                 cw_lang(d->leader_pt, d->leader_en), ra_got, ra_tot,
                 has ? cw_lang("INSÍGNIA CONQUISTADA!", "BADGE EARNED!") : cw_lang("Jogue p/ conquistar!", "Play to earn!"));
    } else {
        snprintf(sub, sizeof(sub), cw_lang("Líder: %s · %s", "Master: %s · %s"),
                 cw_lang(d->leader_pt, d->leader_en),
                 has ? cw_lang("INSÍGNIA CONQUISTADA!", "BADGE EARNED!") : cw_lang("Aperte A para jogar e conquistar!", "Press A to play & earn Badge!"));
    }
    draw_role_text(g_fb, 38, 404, 564, sub, has ? P->positive : RGB565(252, 206, 86), TYPE_META);

    int fx = draw_action_hint(g_fb, P, 38, 430, glyph_confirm(), cw_lang("Jogar Agora!", "Play Now!"));
    fx = draw_action_hint(g_fb, P, fx, 430, "<>", cw_lang("Trocar Jogo (20)", "Next Game (20)"));
    fx = draw_action_hint(g_fb, P, fx, 430, "L", cw_lang("Console", "Console"));
    draw_action_hint(g_fb, P, fx, 430, glyph_back(), cw_lang("Voltar", "Back"));
}

/* Hand-drawn 14x14 pixel-art metallic Pokémon-style Gym Badge emblem! */
static void cw_draw_badge_icon(int b, int x, int y, int earned) {
    if (b < 0 || b >= CW_BADGE_COUNT) return;
    const CwBadgeDef *d = &cw_badges[b];
    uint16_t main_c = earned ? d->col_main : RGB565(44, 50, 64);
    uint16_t hi_c   = earned ? d->col_hi   : RGB565(64, 72, 88);
    uint16_t rim_c  = earned ? d->col_rim  : RGB565(26, 30, 40);
    int gleam = earned && (((cw.anim_frame / 14 + b * 3) & 7) == 0);

    fill_rect(g_fb, x + 2, y,     10, 14, rim_c);
    fill_rect(g_fb, x,     y + 2, 14, 10, rim_c);
    fill_rect(g_fb, x + 2, y + 2, 10, 10, main_c);
    fill_rect(g_fb, x + 1, y + 3, 12,  8, main_c);

    switch (d->icon_kind) {
        case 0: fill_rect(g_fb, x + 3, y + 4, 8, 2, hi_c); fill_rect(g_fb, x + 6, y + 6, 2, 4, hi_c); break;
        case 1: fill_rect(g_fb, x + 6, y + 3, 2, 8, hi_c); fill_rect(g_fb, x + 3, y + 6, 8, 2, hi_c); break;
        case 2: fill_rect(g_fb, x + 4, y + 4, 6, 6, hi_c); fill_rect(g_fb, x + 6, y + 6, 2, 2, main_c); break;
        case 3: fill_rect(g_fb, x + 5, y + 3, 4, 8, hi_c); fill_rect(g_fb, x + 4, y + 5, 6, 4, hi_c); break;
        case 4: fill_rect(g_fb, x + 3, y + 4, 8, 4, hi_c); fill_rect(g_fb, x + 5, y + 8, 4, 2, hi_c); break;
        case 5: fill_rect(g_fb, x + 4, y + 3, 6, 2, hi_c); fill_rect(g_fb, x + 6, y + 5, 2, 4, hi_c); fill_rect(g_fb, x + 4, y + 9, 6, 2, hi_c); break;
        case 6: fill_rect(g_fb, x + 3, y + 5, 2, 5, hi_c); fill_rect(g_fb, x + 6, y + 3, 2, 8, hi_c); fill_rect(g_fb, x + 9, y + 5, 2, 4, hi_c); break;
        default: fill_rect(g_fb, x + 3, y + 4, 3, 6, earned ? RGB565(84,214,255) : hi_c); fill_rect(g_fb, x + 8, y + 4, 3, 6, earned ? RGB565(255,168,58) : hi_c); break;
    }
    if (gleam) fill_rect(g_fb, x + 3, y + 3, 2, 2, RGB565(255, 255, 255));
}

/* Every NPC / Friend in Teresina, Japan & USA carries their own Game Achievement Badges! */
static uint32_t cw_npc_badge_mask(const char *speaker) {
    if (!speaker || !speaker[0]) return 0;
    if (strstr(speaker, "Téo") || strstr(speaker, "Ninja")) return (1u<<3)|(1u<<2)|(1u<<4);
    if (strstr(speaker, "Dito") || strstr(speaker, "Potato")) return (1u<<0)|(1u<<1)|(1u<<2)|(1u<<7);
    if (strstr(speaker, "Lia")) return (1u<<1)|(1u<<0)|(1u<<15);
    if (strstr(speaker, "Encanador") || strstr(speaker, "Plumber") || strstr(speaker, "Kyoto")) return (1u<<1)|(1u<<6)|(1u<<11);
    if (strstr(speaker, "Ouriço") || strstr(speaker, "Speedster") || strstr(speaker, "Akihabara")) return (1u<<2)|(1u<<0)|(1u<<10);
    if (strstr(speaker, "Caçadora") || strstr(speaker, "Hunter") || strstr(speaker, "Taito")) return (1u<<5)|(1u<<13)|(1u<<4);
    if (strstr(speaker, "Viajante") || strstr(speaker, "Chrono")) return (1u<<6)|(1u<<8)|(1u<<14);
    if (strstr(speaker, "Guerreiro") || strstr(speaker, "Merc") || strstr(speaker, "Shibuya")) return (1u<<8)|(1u<<9)|(1u<<16);
    if (strstr(speaker, "Espião") || strstr(speaker, "Spy") || strstr(speaker, "Beto")) return (1u<<9)|(1u<<5)|(1u<<12);
    if (strstr(speaker, "Portais") || strstr(speaker, "Portal") || strstr(speaker, "E3")) return (1u<<18)|(1u<<12)|(1u<<13)|(1u<<19);
    if (strstr(speaker, "Guardião") || strstr(speaker, "Santuário") || strstr(speaker, "Museu")) return (1u<<0)|(1u<<3)|(1u<<6)|(1u<<8)|(1u<<18)|(1u<<19);
    unsigned h = 0;
    for (const char *p = speaker; *p; p++) h = h * 31u + (unsigned char)*p;
    return (1u << (h % 20u)) | (1u << ((h >> 4) % 20u)) | (1u << ((h >> 8) % 20u));
}

/* Draw the NPC's own Game Achievement Badges right in the dialogue header! */
static void cw_badges_draw_npc_strip(const char *speaker, int right_x, int y) {
    uint32_t mask = cw_npc_badge_mask(speaker);
    if (!mask) return;
    int shown = 0;
    for (int b = 0; b < CW_BADGE_COUNT && shown < 6; b++) if (mask & (1u << b)) shown++;
    int bx = right_x - shown * 13 - 44;
    if (bx < 280) return;
    draw_role_text(g_fb, bx, y + 1, 44, cw_lang("Insíg.", "Badges"), RGB565(172, 186, 212), TYPE_META);
    int px = bx + 44, drawn = 0;
    for (int b = 0; b < CW_BADGE_COUNT && drawn < 6; b++) {
        if (!(mask & (1u << b))) continue;
        fill_rect(g_fb, px + 1, y + 2, 8, 10, cw_badges[b].col_rim);
        fill_rect(g_fb, px,     y + 3, 10, 8, cw_badges[b].col_rim);
        fill_rect(g_fb, px + 2, y + 3, 6, 8, cw_badges[b].col_main);
        fill_rect(g_fb, px + 1, y + 4, 8, 6, cw_badges[b].col_main);
        fill_rect(g_fb, px + 4, y + 5, 2, 2, cw_badges[b].col_hi);
        px += 13;
        drawn++;
    }
}

/* Draw the 20-Badge Pokémon-Style Velvet Case (2 rows x 10 Badges) inside Notebook Tab 5! */
static void cw_book_badge_case(const CuratorPalette *P) {
    cw_badges_sync(0);
    int sel = cw.hist_idx;
    if (sel < 0 || sel >= CW_BADGE_COUNT) sel = 0;
    int earned_cnt = cw_badge_count();
    int evo = cw_badge_evolution_stage();
    const CwBadgeDef *d = &cw_badges[sel];
    int has = (cw.hist.badges_mask & (1u << sel)) != 0;

    char top[112];
    snprintf(top, sizeof(top), cw_lang("Estojo de 20 Insígnias · %d/20 · %s",
                                       "20-Game Badge Case · %d/20 · %s"),
             earned_cnt, cw_badge_evo_title(evo));
    draw_role_text(g_fb, 66, 112, 508, top, P->focus, TYPE_META);

    /* Velvet 20-Slot Pokémon-Style Badge Case (2 rows of 10 metallic emblems!) */
    fill_rect(g_fb, 66, 134, 508, 92, RGB565(198, 162, 74));
    fill_rect(g_fb, 68, 136, 504, 88, RGB565(24, 20, 40));
    for (int b = 0; b < CW_BADGE_COUNT; b++) {
        int col = b % 10, row = b / 10;
        int sx = 76 + col * 49;
        int sy = 142 + row * 40;
        int is_sel = (b == sel);
        int ok = (cw.hist.badges_mask & (1u << b)) != 0;
        fill_rect(g_fb, sx, sy, 43, 35, is_sel ? P->focus : (ok ? cw_badges[b].col_rim : RGB565(40, 44, 58)));
        fill_rect(g_fb, sx + 2, sy + 2, 39, 31, ok ? RGB565(34, 30, 56) : RGB565(18, 20, 32));
        cw_draw_badge_icon(b, sx + 14, sy + 4, ok);
        char yr[4];
        snprintf(yr, sizeof(yr), "%02u", cw_badges[b].year % 100u);
        draw_role_text(g_fb, sx + 11, sy + 18, 24, yr, is_sel ? P->focus : (ok ? RGB565(242, 228, 152) : P->text2), TYPE_META);
    }

    /* Selected Badge Dossier (Game + Leader + Real RA Progress + Evolution!) */
    fill_rect(g_fb, 66, 232, 508, 124, has ? d->col_main : RGB565(64, 72, 92));
    fill_rect(g_fb, 68, 234, 504, 120, RGB565(22, 28, 42));

    char hdr[96];
    snprintf(hdr, sizeof(hdr), "%u · %s (%s)",
             d->year, cw_lang(d->pt_name, d->en_name), d->game_label);
    draw_role_text(g_fb, 78, 240, 484, hdr, has ? P->focus : P->text, TYPE_ACTION);

    int ra_tot = 0, ra_got = cw_badge_ra_progress(sel, &ra_tot);
    char sub[112];
    if (ra_tot > 0 && ra_got >= 0) {
        snprintf(sub, sizeof(sub), cw_lang("Líder: %s · RetroAchievements: %d/%d", "Master: %s · RA Unlocks: %d/%d"),
                 cw_lang(d->leader_pt, d->leader_en), ra_got, ra_tot);
    } else {
        snprintf(sub, sizeof(sub), cw_lang("Líder: %s · %s", "Master: %s · %s"),
                 cw_lang(d->leader_pt, d->leader_en),
                 has ? cw_lang("CONQUISTADA!", "EARNED!") : cw_lang("Veja em 1ª Pessoa & Jogue p/ conquistar!", "View in 1st-Person & Play to earn!"));
    }
    draw_role_text(g_fb, 78, 268, 484, sub, has ? P->positive : RGB565(252, 198, 86), TYPE_META);

    fill_rect(g_fb, 76, 290, 488, 32, RGB565(32, 42, 60));
    draw_role_text(g_fb, 84, 297, 472, cw_lang(cw_eras[sel].pow_pt, cw_eras[sel].pow_en), RGB565(255, 234, 126), TYPE_META);

    draw_role_text(g_fb, 78, 328, 484,
                   cw_lang("<> Insígnia · A: Visão 1ª Pessoa & Jogar · R: Linha 89-08 · L: Console",
                           "<> Badge · A: 1st-Person View & Play · R: 89-08 Timeline · L: Console"),
                   P->text2, TYPE_META);
}
