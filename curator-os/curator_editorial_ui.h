/*
 * curator_editorial_ui.h — Phase C & D Editorial & Personal Experience UI (Curator OS v5.6)
 *
 * Implements:
 *   1. Gaming Journal Note Editor Modal (KBD_ROWS + quick retro tags + atomic journal_set_note)
 *   2. 3-Tab Gaming Journal & Passport Modal (Overview & Recap | Played & Notes | Curator Passport)
 *   3. Inside the Machine Modal (hardware_pack.bin + PlatformInfo + Museum exhibit & Sound Museum jump)
 *   4. Sound Museum / Museu do Som (7 chip architectures, fixed-point procedural synth, silent on entry,
 *      reduce_motion static bars, playable showcase games, honest copyright notice)
 *
 * ZERO file I/O inside render_*()! All disk reads/writes & reconciliations run in open/input handlers.
 */
#ifndef CURATOR_EDITORIAL_UI_H
#define CURATOR_EDITORIAL_UI_H

/* ---- 1. Gaming Journal Note Editor State ---- */
static int  g_note_ed_open   = 0;
static int  g_note_ed_gi     = -1;
static char g_note_buf[160]  = "";
static int  g_note_zone      = 1; /* 0 = quick tags, 1 = KBD_ROWS, 2 = bottom buttons */
static int  g_note_tag_sel   = 0;
static int  g_note_kbd_r     = 0;
static int  g_note_kbd_c     = 0;
static int  g_note_btn_sel   = 0; /* 0 = Save, 1 = Clear, 2 = Cancel */

/* ---- 2. 3-Tab Gaming Journal & Passport State ---- */
static int g_journal_tab     = 0; /* 0 = Overview, 1 = Played & Notes, 2 = Passport */
static int g_jplay_list[256];
static int g_jplay_cnt       = 0;
static int g_jplay_sel       = 0;
static int g_jplay_scroll    = 0;
static int g_passport_scroll = 0;
static int g_passport_max_px = 0;

/* ---- 3. Inside the Machine Modal State ---- */
static int g_hw_modal_open   = 0;
static int g_hw_plat_idx     = 0;
static int g_hw_scroll_px    = 0;
static int g_hw_max_px       = 0;

/* ---- 4. Sound Museum State ---- */
static int g_sound_museum_open = 0;
static int g_sm_chip_sel       = 0; /* 0..6 -> chip_id 1..7 */
static int g_sm_showcase_sel   = 0;
static int g_sm_showcase_gi[7][3];

typedef struct {
    uint8_t     chip_id;
    const char *plat_id;
    const char *name;
    const char *arch_en;
    const char *arch_pt;
    const char *notes_en;
    const char *notes_pt;
    const char *composers;
    const char *showcase_ids[3];
} SoundChipProfile;

static const SoundChipProfile g_sm_chips[7] = {
    {
        CSP_CHIP_SPC700, "snes", "Sony SPC700 (Super Nintendo)",
        "8-Ch 16-bit BRR Sampled + 64 KB SRAM + Hardware Echo DSP",
        "8 Canais BRR 16-bit + 64 KB SRAM + DSP de Eco por Hardware",
        "Co-designed by Ken Kutaragi at Sony, the SPC700 runs its own isolated 64 KB RAM subsystem, mixing 8 compressed ADPCM voices with hardware FIR echo.",
        "Projetado por Ken Kutaragi na Sony, o SPC700 opera em subsistema isolado com 64 KB de RAM, mixando 8 vozes ADPCM comprimidas com eco FIR em hardware.",
        "Koji Kondo · Nobuo Uematsu · Yasunori Mitsuda · David Wise",
        { "snes_chrono_trigger", "snes_super_metroid", "snes_donkey_kong_country" }
    },
    {
        CSP_CHIP_YM2612, "sega", "Yamaha YM2612 + SN76489 (Mega Drive)",
        "6-Ch 4-Operator FM Synthesis + 4-Ch PSG Square/Noise",
        "6 Canais Síntese FM 4-Operadores + 4 Canais PSG Onda Quadrada",
        "Paired with a Z80 co-processor, the YM2612 modulates sine operators in real time for metallic bass, brassy leads, and electric percussion.",
        "Acompanhado de um coprocessador Z80, o YM2612 modula operadores senoidais em tempo real criando baixos metálicos, metais sintéticos e percussão marcante.",
        "Yuzo Koshiro · Masato Nakamura · Naofumi Hataya",
        { "sega_streets_of_rage_2", "sega_sonic_the_hedgehog_2", "sega_gunstar_heroes" }
    },
    {
        CSP_CHIP_DMG, "gb", "Sharp LR35902 APU (Game Boy / Color)",
        "2 Pulse (12.5–75% Duty) + 4-bit Wave RAM + LFSR Noise",
        "2 Canais Pulse (Duty Variável) + Wave RAM 4-bit + Ruído LFSR",
        "Four minimalist channels embedded on the handheld CPU silicon: sweepable square leads, programmable 32-sample 4-bit wave bass, and crisp noise percussion.",
        "Quatro canais minimalistas integrados ao chip do portátil: ondas quadradas com sweep, canal Wave programável de 4 bits e ruído para percussão.",
        "Hirokazu Tanaka · Kazumi Totaka · Junichi Masuda",
        { "gb_tetris", "gb_legend_of_zelda_the_links_awakening_dx", "gb_pokemon_red_version" }
    },
    {
        CSP_CHIP_NES_2A03, "nes", "Ricoh 2A03 APU (Nintendo NES)",
        "2 Pulse + 4-bit Quantized Triangle + Noise + 1-bit DPCM",
        "2 Pulse + Triângulo Quantizado 4-bit + Ruído + DPCM 1-bit",
        "Iconic 5-channel architecture pairing variable duty-cycle pulses with a stepped 4-bit triangle bassline and hardware arpeggio chord illusions.",
        "Arquitetura clássica de 5 canais unindo pulsos de ciclo variável, baixo triangular em degraus de 4 bits e arpejos rápidos simulando acordes.",
        "Koji Kondo · Hirokazu Tanaka · Manami Matsumae",
        { "nes_super_mario_bros_3", "nes_mega_man_2", "nes_castlevania_iii_draculas_curse" }
    },
    {
        CSP_CHIP_SN76489, "SMS", "TI SN76489 PSG (Master System / GG)",
        "3 Square Tone Generators + Periodic/White Noise Channel",
        "3 Geradores de Onda Quadrada + Canal de Ruído Periódico/Branco",
        "Direct programmable sound generator giving 8-bit Sega consoles bright square-wave melodies and rhythmic noise; stereo-panned on Game Gear.",
        "Gerador programável que deu aos 8 bits da Sega melodias brilhantes de onda quadrada e percussão em ruído; com estéreo no Game Gear.",
        "Tokuhiko Uwabo · Yuzo Koshiro",
        { "sms_phantasy_star", "sms_alex_kidd_in_miracle_world", "gg_sonic_the_hedgehog" }
    },
    {
        CSP_CHIP_GBA_PWM, "gba", "GBA Dual Direct Sound + DMG Legacy",
        "Dual 8-bit DMA PWM Channels + 4 Classic DMG Channels",
        "2 Canais DMA PWM 8-bit + 4 Canais Clássicos DMG",
        "Software-mixed PCM streams fed via DMA timers to twin 8-bit PWM DACs alongside full backward-compatible Game Boy pulse/wave synthesis.",
        "Fluxos PCM mixados por software via DMA para dois DACs PWM de 8 bits, somados aos canais clássicos de pulso e onda do Game Boy.",
        "Motoi Sakuraba · Yuka Tsujiyoko · Michiru Yamane",
        { "gba_golden_sun", "gba_metroid_fusion", "gba_castlevania_aria_of_sorrow" }
    },
    {
        CSP_CHIP_NGPC_T6W28, "ngpc", "Toshiba T6W28 (Neo Geo Pocket Color)",
        "Dual SN76489-Derived PSG with Independent L/R Stereo",
        "PSG Duplo Derivado do SN76489 com Estéreo L/R Independente",
        "Custom dual-PSG stereo chip paired with a dedicated Z80 sound CPU and twin 8-bit DACs for punchy portable arcade chiptunes.",
        "Chip estéreo dual-PSG customizado com CPU Z80 dedicada de áudio e dois DACs de 8 bits para chiptunes portáteis de fliperama.",
        "SNK Sound Team",
        { "ngpc_snk_vs_capcom_the_match_of_the_millennium", "ngpc_metal_slug_1st_mission", "ngpc_sonic_the_hedgehog_pocket_adventure" }
    }
};

/* ============================================================================
 * 1. GAMING JOURNAL NOTE EDITOR MODAL
 * ============================================================================ */
static void open_journal_note_editor(int gi) {
    if (gi < 0 || gi >= gm_count()) return;
    g_note_ed_gi = gi;
    const JournalEntry *je = journal_get(gm_id(gi), 0);
    if (je && je->note[0]) snprintf(g_note_buf, sizeof(g_note_buf), "%s", je->note);
    else g_note_buf[0] = '\0';
    g_note_zone = 1;
    g_note_tag_sel = 0;
    g_note_kbd_r = 0;
    g_note_kbd_c = 0;
    g_note_btn_sel = 0;
    g_note_ed_open = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void note_ed_append_tag(int tag_idx) {
    static const char *const tags_en[5] = {
        "Completed 100%", "Co-op Favorite", "Great OST", "Boss Tip", "Hard!"
    };
    static const char *const tags_pt[5] = {
        "100% Concluído", "Favorito Co-op", "Ótima Trilha", "Dica de Chefe", "Difícil!"
    };
    if (tag_idx < 0 || tag_idx >= 5) return;
    const char *tag = (g_prefs.language == LANG_PT) ? tags_pt[tag_idx] : tags_en[tag_idx];
    size_t cur = strlen(g_note_buf);
    if (cur == 0) {
        snprintf(g_note_buf, sizeof(g_note_buf), "%s", tag);
    } else if (cur + 2 + strlen(tag) < sizeof(g_note_buf)) {
        strcat(g_note_buf, ", ");
        strcat(g_note_buf, tag);
    }
    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
}

static void note_ed_save_and_close(void) {
    if (g_note_ed_gi >= 0 && g_note_ed_gi < gm_count()) {
        journal_set_note(gm_id(g_note_ed_gi), g_note_buf);
        show_toast(T(STR_NOTE_SAVED));
    }
    g_note_ed_open = 0;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void note_ed_press_key(int r, int c) {
    if (r < 0 || r >= 4 || c < 0 || c >= 10) return;
    char ch = KBD_ROWS[r][c];
    size_t l = strlen(g_note_buf);
    if (ch == ' ') {
        g_note_buf[0] = '\0';
    } else if (ch == '_') {
        if (l + 1 < sizeof(g_note_buf)) { g_note_buf[l] = ' '; g_note_buf[l + 1] = '\0'; }
    } else if (ch == '<') {
        if (l > 0) {
            l--;
            while (l > 0 && ((unsigned char)g_note_buf[l] & 0xC0) == 0x80) l--;
            g_note_buf[l] = '\0';
        }
    } else if (ch == '>') {
        note_ed_save_and_close();
        return;
    } else if (l + 1 < sizeof(g_note_buf)) {
        g_note_buf[l] = ch;
        g_note_buf[l + 1] = '\0';
    }
    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
}

static int handle_note_editor_input(void) {
    if (!g_note_ed_open) return 0;
    if (btn_back_pressed()) {
        g_note_ed_open = 0;
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        return 1;
    }
    if (input_was_pressed(FROG_BTN_START)) {
        note_ed_save_and_close();
        return 1;
    }
    if (g_note_zone == 0) {
        if (input_repeat(FROG_BTN_LEFT) && g_note_tag_sel > 0) { g_note_tag_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_note_tag_sel < 4) { g_note_tag_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_DOWN)) { g_note_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed()) { note_ed_append_tag(g_note_tag_sel); }
    } else if (g_note_zone == 1) {
        if (input_repeat(FROG_BTN_LEFT)) { g_note_kbd_c = (g_note_kbd_c + 9) % 10; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT)) { g_note_kbd_c = (g_note_kbd_c + 1) % 10; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_UP)) {
            if (g_note_kbd_r > 0) g_note_kbd_r--;
            else g_note_zone = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_DOWN)) {
            if (g_note_kbd_r < 3) g_note_kbd_r++;
            else g_note_zone = 2;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (btn_confirm_pressed()) {
            note_ed_press_key(g_note_kbd_r, g_note_kbd_c);
        }
    } else {
        if (input_repeat(FROG_BTN_LEFT) && g_note_btn_sel > 0) { g_note_btn_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_note_btn_sel < 2) { g_note_btn_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_UP)) { g_note_zone = 1; g_note_kbd_r = 3; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed()) {
            if (g_note_btn_sel == 0) note_ed_save_and_close();
            else if (g_note_btn_sel == 1) { g_note_buf[0] = '\0'; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
            else { g_note_ed_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        }
    }
    return 1;
}

static void render_note_editor_modal(const CuratorPalette *P) {
    if (!g_note_ed_open || g_note_ed_gi < 0 || g_note_ed_gi >= gm_count()) return;
    int pt = (g_prefs.language == LANG_PT);
    modal_scrim(g_fb, P, P->is_hc ? 245 : 205);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    int mw = 576, mh = 416, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    draw_role_text(g_fb, mx + 20, my + 12, mw - 40, T(STR_JOURNAL_NOTE), P->accent, TYPE_SECTION);
    draw_role_text(g_fb, mx + 20, my + 36, mw - 40, gm_title(g_note_ed_gi), P->text, TYPE_ACTION);

    /* Text field */
    int fx = mx + 20, fy = my + 64, fw = mw - 40, fh = 42;
    fill_rounded(g_fb, fx, fy, fw, fh, 8, P->canvas, 255);
    stroke_rounded(g_fb, fx, fy, fw, fh, 8, 1, P->accent);
    if (g_note_buf[0]) {
        char disp[168];
        snprintf(disp, sizeof(disp), "%s_", g_note_buf);
        draw_role_text(g_fb, fx + 12, fy + 10, fw - 24, disp, P->text, TYPE_ACTION);
    } else {
        draw_role_text(g_fb, fx + 12, fy + 11, fw - 24,
                       pt ? "Digite uma nota ou escolha uma tag rápida..." : "Type a note or pick a quick retro tag...",
                       P->text2, TYPE_META);
    }

    /* Quick Retro Note Tags */
    static const char *const tags_en[5] = { "Completed 100%", "Co-op Favorite", "Great OST", "Boss Tip", "Hard!" };
    static const char *const tags_pt[5] = { "100% Concluído", "Favorito Co-op", "Ótima Trilha", "Dica de Chefe", "Difícil!" };
    int tx = mx + 20, ty = fy + 50;
    for (int i = 0; i < 5; i++) {
        const char *tl = pt ? tags_pt[i] : tags_en[i];
        int tw = typo_measure(TYPE_BADGE, tl) + 14;
        if (tx + tw > mx + mw - 18) break;
        int foc = (g_note_zone == 0 && g_note_tag_sel == i);
        fill_rounded(g_fb, tx, ty, tw, 24, 6, foc ? P->accent : P->raised, 255);
        if (foc) draw_focus_ring(g_fb, P, tx, ty, tw, 24, 6, 0);
        else stroke_rounded(g_fb, tx, ty, tw, 24, 6, 1, P->separator);
        draw_role_text(g_fb, tx + 7, ty + 4, tw - 10, tl, foc ? P->on_accent : P->text, TYPE_BADGE);
        hit_add(tx, ty, tw, 24, HIT_NOTE_TAG, i, 0);
        tx += tw + 7;
    }

    /* On-Screen Keyboard reusing KBD_ROWS */
    int ky = ty + 34;
    int kw = 10 * 50 + 16;
    int kx = mx + (mw - kw) / 2;
    fill_rounded(g_fb, kx, ky, kw, 190, 10, P->canvas, 255);
    stroke_rounded(g_fb, kx, ky, kw, 190, 10, 1, P->separator);
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 10; c++) {
            char ch = KBD_ROWS[r][c];
            const char *lbl; char one[2] = { ch, '\0' };
            if (ch == ' ') lbl = "CLR";
            else if (ch == '_') lbl = "SPC";
            else if (ch == '<') lbl = "DEL";
            else if (ch == '>') lbl = "OK";
            else lbl = one;
            int bx = kx + 10 + c * 50, by = ky + 10 + r * 44;
            int foc = (g_note_zone == 1 && g_note_kbd_r == r && g_note_kbd_c == c);
            int is_ctrl = (ch == ' ' || ch == '_' || ch == '<' || ch == '>');
            fill_rounded(g_fb, bx, by, 44, 38, 6, foc ? P->accent : (is_ctrl ? P->surface : P->raised), 255);
            if (!foc) stroke_rounded(g_fb, bx, by, 44, 38, 6, 1, P->separator);
            if (foc) draw_focus_ring(g_fb, P, bx, by, 44, 38, 6, 1);
            TypoRole kr = is_ctrl ? TYPE_BADGE : TYPE_ACTION;
            int tw = typo_measure(kr, lbl);
            draw_role_text(g_fb, bx + (44 - tw) / 2, by + 10, 40, lbl, foc ? P->on_accent : (is_ctrl ? P->accent : P->text), kr);
            hit_add(bx, by, 44, 38, HIT_NOTE_KEY, r, c);
        }
    }

    /* Action Buttons */
    int ay = my + mh - 66;
    const char *save_lbl = pt ? "Salvar Nota" : "Save Note";
    const char *clr_lbl  = pt ? "Limpar" : "Clear";
    const char *can_lbl  = T(STR_BACK);
    draw_primary_btn(g_fb, P, mx + 20, ay, 184, 34, save_lbl, g_note_zone == 2 && g_note_btn_sel == 0, 0);
    hit_add(mx + 20, ay, 184, 34, HIT_NOTE_BTN, 0, 0);
    draw_secondary_btn(g_fb, P, mx + 216, ay, 150, 34, clr_lbl, g_note_zone == 2 && g_note_btn_sel == 1, 0);
    hit_add(mx + 216, ay, 150, 34, HIT_NOTE_BTN, 1, 0);
    draw_secondary_btn(g_fb, P, mx + 378, ay, 178, 34, can_lbl, g_note_zone == 2 && g_note_btn_sel == 2, 0);
    hit_add(mx + 378, ay, 178, 34, HIT_NOTE_BTN, 2, 0);

    draw_role_text(g_fb, mx + 20, my + mh - 24, mw - 40,
                   pt ? "START Salvar  ·  A Selecionar  ·  B Cancelar" : "START Save  ·  A Select  ·  B Cancel",
                   P->text2, TYPE_BADGE);
}

/* ============================================================================
 * 2. 3-TAB GAMING JOURNAL & CURATOR PASSPORT MODAL
 * ============================================================================ */
static void journal_rebuild_played_list(void) {
    g_jplay_cnt = 0;
    int n = gm_count();
    for (int i = 0; i < n && g_jplay_cnt < 256; i++) {
        const JournalEntry *je = journal_get(gm_id(i), 0);
        int has_note = (je && je->note[0] != '\0');
        int has_rate = (je && (je->stars > 0 || je->completed > 0));
        if (gm_playtime(i) > 0 || gm_recent_rank(i) > 0 || gm_status(i) != USTATUS_NONE || has_note || has_rate) {
            g_jplay_list[g_jplay_cnt++] = i;
        }
    }
    /* Sort: noted/played first, then playtime desc, then recent_rank asc */
    for (int a = 0; a < g_jplay_cnt; a++) {
        for (int b = a + 1; b < g_jplay_cnt; b++) {
            int ia = g_jplay_list[a], ib = g_jplay_list[b];
            const JournalEntry *ja = journal_get(gm_id(ia), 0);
            const JournalEntry *jb = journal_get(gm_id(ib), 0);
            int na = (ja && ja->note[0]) ? 1 : 0;
            int nb = (jb && jb->note[0]) ? 1 : 0;
            uint32_t pa = gm_playtime(ia), pb = gm_playtime(ib);
            int swap = 0;
            if (nb != na) swap = (nb > na);
            else if (pb != pa) swap = (pb > pa);
            else {
                uint32_t ra = gm_recent_rank(ia) ? gm_recent_rank(ia) : 9999u;
                uint32_t rb = gm_recent_rank(ib) ? gm_recent_rank(ib) : 9999u;
                if (rb < ra) swap = 1;
            }
            if (swap) { g_jplay_list[a] = ib; g_jplay_list[b] = ia; }
        }
    }
    if (g_jplay_sel >= g_jplay_cnt) g_jplay_sel = g_jplay_cnt > 0 ? g_jplay_cnt - 1 : 0;
    if (g_jplay_sel < 0) g_jplay_sel = 0;
    g_jplay_scroll = 0;
}

static void open_journal_passport_modal(int tab) {
    user_passport_reconcile(1);
    rec_profile();
    prog_recompute(1);
    journal_rebuild_played_list();
    g_journal_tab = (tab >= 0 && tab <= 3) ? tab : 0;
    g_passport_scroll = 0;
    g_passport_max_px = 0;
    g_prog_ui_sel = 0;
    g_prog_ms_scroll = 0;
    g_prog_ms_max_px = 0;
    g_stats_modal_open = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void prog_activate_mission(int m_idx) {
    if (m_idx < 0 || m_idx >= PROG_MISSION_COUNT) return;
    const ProgMission *m = &g_prog.missions[m_idx];
    g_stats_modal_open = 0;
    if ((m->kind == PMISS_VAULT_GAME || m->kind == PMISS_BRAZIL_GAME) && m->target_idx >= 0 && m->target_idx < gm_count()) {
        act_open_details_tab(m->target_idx, 0);
    } else if (m->kind == PMISS_VAULT_GAME) {
        act_open_radar(0);
    } else if (m->kind == PMISS_BRAZIL_GAME) {
        act_open_brazil_shelf(0);
    } else if (m->kind == PMISS_MAGAZINE_OR_MYSTERY && m->target_idx >= 0 && (uint32_t)m->target_idx < g_cdb3.exhibit_count) {
        act_open_exhibit(m->target_idx);
    } else {
        open_mystery_modal();
    }
}

static int handle_journal_passport_input(void) {
    if (!g_stats_modal_open) return 0;
    if (btn_back_pressed()) {
        g_stats_modal_open = 0;
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        return 1;
    }
    if (input_was_pressed(FROG_BTN_L1) || input_was_pressed(FROG_BTN_LEFT)) {
        g_journal_tab = (g_journal_tab + 3) % 4;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return 1;
    }
    if (input_was_pressed(FROG_BTN_R1) || input_was_pressed(FROG_BTN_RIGHT)) {
        g_journal_tab = (g_journal_tab + 1) % 4;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return 1;
    }
    if (g_journal_tab == 0) {
        if (btn_confirm_pressed()) {
            g_stats_modal_open = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        }
    } else if (g_journal_tab == 1) {
        if (input_repeat(FROG_BTN_UP) && g_jplay_sel > 0) {
            g_jplay_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_DOWN) && g_jplay_sel + 1 < g_jplay_cnt) {
            g_jplay_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_Y) && g_jplay_sel >= 0 && g_jplay_sel < g_jplay_cnt) {
            open_journal_note_editor(g_jplay_list[g_jplay_sel]);
        } else if (btn_confirm_pressed() && g_jplay_sel >= 0 && g_jplay_sel < g_jplay_cnt) {
            int gi = g_jplay_list[g_jplay_sel];
            g_stats_modal_open = 0;
            act_open_details_tab(gi, 0);
        }
    } else if (g_journal_tab == 2) {
        if (input_repeat(FROG_BTN_UP) && g_passport_scroll > 0) {
            g_passport_scroll -= 36; if (g_passport_scroll < 0) g_passport_scroll = 0;
        } else if (input_repeat(FROG_BTN_DOWN) && g_passport_scroll < g_passport_max_px) {
            g_passport_scroll += 36; if (g_passport_scroll > g_passport_max_px) g_passport_scroll = g_passport_max_px;
        }
    } else if (g_journal_tab == 3) {
        if (input_was_pressed(FROG_BTN_SELECT)) {
            prog_reroll_missions();
            curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_UP)) {
            if (g_prog_ui_sel == 3 && g_prog_ms_scroll > 0) {
                g_prog_ms_scroll -= 34; if (g_prog_ms_scroll < 0) g_prog_ms_scroll = 0;
            } else if (g_prog_ui_sel > 0) {
                g_prog_ui_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
        } else if (input_repeat(FROG_BTN_DOWN)) {
            if (g_prog_ui_sel < 3) {
                g_prog_ui_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (g_prog_ms_scroll < g_prog_ms_max_px) {
                g_prog_ms_scroll += 34; if (g_prog_ms_scroll > g_prog_ms_max_px) g_prog_ms_scroll = g_prog_ms_max_px;
            }
        } else if (btn_confirm_pressed() && g_prog_ui_sel >= 0 && g_prog_ui_sel < PROG_MISSION_COUNT) {
            prog_activate_mission(g_prog_ui_sel);
        }
    }
    return 1;
}

static void render_journal_passport_modal(const CuratorPalette *P) {
    if (!g_stats_modal_open) return;
    int pt = (g_prefs.language == LANG_PT);
    modal_scrim(g_fb, P, P->is_hc ? 245 : 200);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    int mw = 596, mh = 428, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    const char *title = pt ? "Diário Gamer & Passaporte" : "Gaming Journal & Passport";
    draw_role_text(g_fb, mx + 20, my + 12, 340, title, P->text, TYPE_SECTION);

    /* 4-Tab Strip: Overview | Played & Notes | Passport | Missions & Trophies */
    const char *tabs[4] = {
        pt ? "Resumo" : "Overview", T(STR_TAB_PLAYED_NOTES), T(STR_TAB_PASSPORT),
        pt ? "Missões" : "Missions"
    };
    int tx = mx + 20, ty = my + 42;
    for (int t = 0; t < 4; t++) {
        int tw = typo_measure(TYPE_ACTION, tabs[t]) + 12;
        int available = (mw - 40 - 3 * 6) / 4;
        if (tw > available) tw = available;
        draw_index_tab(g_fb, P, tx, ty, tw, 24, tabs[t], g_journal_tab == t, 0);
        hit_add(tx, ty, tw, 24, HIT_JOURNAL_TAB, t, 0);
        tx += tw + 6;
    }

    int body_y = ty + 32, body_h = (my + mh - 34) - body_y;
    fill_rect(g_fb, mx + 16, body_y - 4, mw - 32, 1, P->separator);

    if (g_journal_tab == 0) {
        /* TAB 0: Overview & Recap */
        int n = gm_count(), favs = 0, ptbr = 0, classics = 0, covers = 0, finished = 0, shelf = 0, noted = 0;
        int top_gi[4] = {-1, -1, -1, -1};
        for (int i = 0; i < n; i++) {
            if (gm_fav(i)) favs++;
            if (gm_has_ptbr(i)) ptbr++;
            if (gm_is_classic(i) || gm_is_masterpiece(i)) classics++;
            if (gm_has_cover(i)) covers++;
            if (gm_status(i) == USTATUS_FINISHED) finished++;
            if (gm_in_shelf(i)) shelf++;
            const JournalEntry *je = journal_get(gm_id(i), 0);
            if (je && je->note[0]) noted++;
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
        char pt_str[40];
        if (g_total_playtime_secs > 0) i18n_fmt_playtime(g_total_playtime_secs, pt_str, sizeof(pt_str));
        else snprintf(pt_str, sizeof(pt_str), "0 min");

        const char *k_lbl[4] = {
            pt ? "Tempo Jogado" : "Total Playtime",
            pt ? "Acervo Total" : "Total Library",
            pt ? "Em Português" : "PT-BR Editions",
            pt ? "Favoritos" : "Favorites"
        };
        char k_val[4][32];
        snprintf(k_val[0], sizeof(k_val[0]), "%s", pt_str);
        snprintf(k_val[1], sizeof(k_val[1]), "%d", n);
        snprintf(k_val[2], sizeof(k_val[2]), "%d", ptbr);
        snprintf(k_val[3], sizeof(k_val[3]), "%d", favs);

        /* v7.1 Curator Rank & XP Progress Crest Card */
        int rk = g_prog.rank_idx;
        int rcard_y = body_y + 2, rcard_h = 54;
        fill_rounded(g_fb, mx + 20, rcard_y, mw - 40, rcard_h, 8, P->raised, 255);
        fill_rounded(g_fb, mx + 20, rcard_y, 4, rcard_h, 2, P->focus, 255);
        char rttl[96], rxp[96], rsub[112];
        snprintf(rttl, sizeof(rttl), "◆ %s %d · %s",
                 pt ? "Nível" : "Rank", rk + 1,
                 pt ? g_prog_ranks[rk].pt : g_prog_ranks[rk].en);
        if (g_prog.next_rank_xp > 0)
            snprintf(rxp, sizeof(rxp), "%d / %d XP", g_prog.total_xp, g_prog.next_rank_xp);
        else
            snprintf(rxp, sizeof(rxp), "%d XP · MAX", g_prog.total_xp);
        draw_role_text(g_fb, mx + 32, rcard_y + 6, 330, rttl, P->text, TYPE_ACTION);
        int rxw = typo_measure(TYPE_BADGE, rxp);
        draw_role_text(g_fb, mx + mw - 30 - rxw, rcard_y + 8, rxw + 4, rxp, P->focus, TYPE_BADGE);

        /* Brass XP Bar */
        int bx0 = mx + 32, by0 = rcard_y + 28, bw0 = mw - 64;
        fill_rounded(g_fb, bx0, by0, bw0, 6, 3, P->canvas, 255);
        int fill_w = bw0;
        if (g_prog.next_rank_xp > g_prog.rank_floor_xp) {
            int span = g_prog.next_rank_xp - g_prog.rank_floor_xp;
            int got = g_prog.total_xp - g_prog.rank_floor_xp;
            if (got < 0) got = 0; if (got > span) got = span;
            fill_w = (bw0 * got) / span;
        }
        if (fill_w > 0) fill_rounded(g_fb, bx0, by0, fill_w, 6, 3, P->focus, 255);

        if (rk + 1 < PROG_RANK_COUNT)
            snprintf(rsub, sizeof(rsub), pt
                     ? "Conquistas: %d/%d · Temas Colecionador: %d/5 · Próx.: %s"
                     : "Milestones: %d/%d · Collector Themes: %d/5 · Next: %s",
                     g_prog.milestones_earned, PROG_MILESTONE_COUNT, g_prog.collector_unlocked,
                     pt ? g_prog_ranks[rk + 1].reward_pt : g_prog_ranks[rk + 1].reward_en);
        else
            snprintf(rsub, sizeof(rsub), pt
                     ? "Conquistas: %d/%d · Todos os 5 Temas Colecionador desbloqueados!"
                     : "Milestones: %d/%d · All 5 Collector Themes unlocked!",
                     g_prog.milestones_earned, PROG_MILESTONE_COUNT);
        draw_role_text(g_fb, mx + 32, rcard_y + 37, mw - 64, rsub, P->text2, TYPE_BADGE);

        int cw = (mw - 40 - 24) / 4, cy = rcard_y + rcard_h + 8;
        for (int i = 0; i < 4; i++) {
            int cx = mx + 20 + i * (cw + 8);
            fill_rounded(g_fb, cx, cy, cw, 54, 8, P->raised, 255);
            draw_role_text(g_fb, cx + 10, cy + 5, cw - 16, k_lbl[i], P->text2, TYPE_BADGE);
            draw_role_text(g_fb, cx + 10, cy + 23, cw - 16, k_val[i], i == 0 ? P->accent : P->text, TYPE_SECTION);
        }

        char sub2[160];
        snprintf(sub2, sizeof(sub2), pt
                 ? "Capas: %d/%d · Clássicos: %d · Finalizados: %d · Prateleira: %d · Notas: %d"
                 : "Covers: %d/%d · Classics: %d · Finished: %d · Shelf: %d · Notes: %d",
                 covers, n, classics, finished, shelf, noted);
        if (rec_played > 0) {
            snprintf(sub2, sizeof(sub2), pt ? "%d jogos em %d consoles · %d finalizados · %d notas" :
                     "%d games on %d consoles · %d finished · %d notes", rec_played, rec_platforms, finished, noted);
        }
        draw_role_text(g_fb, mx + 20, cy + 62, mw - 40, sub2, P->text2, TYPE_META);

        /* Weekly Recap (Honest clock check: zero fabricated dates when !curator_clock_is_valid()) */
        char wk_line[144];
        int clk_ok = curator_clock_is_valid(NULL) ? 1 : 0;
        if (clk_ok) {
            char wk_pt[40];
            if (g_weekly_playtime_secs > 0) i18n_fmt_playtime(g_weekly_playtime_secs, wk_pt, sizeof(wk_pt));
            else snprintf(wk_pt, sizeof(wk_pt), "0 min");
            snprintf(wk_line, sizeof(wk_line), pt
                     ? "Resumo da Semana (7d): %s em %d sessões"
                     : "Weekly Recap (7d): %s across %d sessions",
                     wk_pt, g_weekly_sessions);
        } else {
            snprintf(wk_line, sizeof(wk_line), pt
                     ? "Relógio offline não ajustado — totais reais acumulados (%d jogos)"
                     : "Clock unverified — showing real accumulated totals (%d games played)",
                     g_total_played_games);
        }
        fill_rounded(g_fb, mx + 20, cy + 84, mw - 40, 24, 6, P->raised, 255);
        draw_role_text(g_fb, mx + 30, cy + 88, mw - 60, wk_line,
                       (clk_ok && g_weekly_sessions > 0) ? P->positive : P->text2, TYPE_BADGE);

        draw_role_text(g_fb, mx + 20, cy + 116, mw - 40,
                       pt ? "Mais jogados no aparelho" : "Most played on this device",
                       P->accent, TYPE_ACTION);
        int ry = cy + 140;
        if (top_gi[0] < 0) {
            draw_role_text(g_fb, mx + 20, ry, mw - 40,
                           pt ? "O tempo real de jogo é registrado automaticamente no R36HD."
                              : "Real playtime is tracked automatically as you play on your R36HD.",
                           P->text2, TYPE_META);
        } else {
            for (int k = 0; k < 3 && top_gi[k] >= 0; k++) {
                int gi = top_gi[k];
                char ptb[40]; i18n_fmt_playtime(gm_playtime(gi), ptb, sizeof(ptb));
                char row[140];
                snprintf(row, sizeof(row), "%d. %s (%s) — %s", k + 1, gm_title(gi), gm_plat_name(gi), ptb);
                draw_role_text(g_fb, mx + 20, ry + k * 21, mw - 40, row, P->text, TYPE_META);
            }
        }
    } else if (g_journal_tab == 1) {
        /* TAB 1: Played & Notes (Scrollable) */
        if (g_jplay_cnt <= 0) {
            draw_role_wrapped(g_fb, mx + 24, body_y + 18, mw - 48, 3, T(STR_NO_NOTES_YET), P->text2, TYPE_BODY, body_y, body_y + body_h);
        } else {
            int row_h = 56, stride = 60;
            int vis = body_h / stride;
            if (vis < 1) vis = 1;
            if (g_jplay_sel >= g_jplay_cnt) g_jplay_sel = g_jplay_cnt - 1;
            if (g_jplay_sel < g_jplay_scroll) g_jplay_scroll = g_jplay_sel;
            if (g_jplay_sel >= g_jplay_scroll + vis) g_jplay_scroll = g_jplay_sel - vis + 1;

            for (int k = 0; k < vis && g_jplay_scroll + k < g_jplay_cnt; k++) {
                int idx = g_jplay_scroll + k;
                int gi = g_jplay_list[idx];
                int ry = body_y + 2 + k * stride;
                int foc = (g_jplay_sel == idx);
                fill_rounded(g_fb, mx + 18, ry, mw - 44, row_h, 8, foc ? P->raised : P->canvas, 255);
                if (foc) draw_focus_ring(g_fb, P, mx + 18, ry, mw - 44, row_h, 8, 0);
                else stroke_rounded(g_fb, mx + 18, ry, mw - 44, row_h, 8, 1, P->separator);

                draw_game_art(g_fb, P, gi, RES_VAR_THUMB, mx + 24, ry + 6, 40, row_h - 12, 1);

                const JournalEntry *je = journal_get(gm_id(gi), 0);
                int tx0 = mx + 72, tw0 = mw - 180;
                draw_role_text(g_fb, tx0, ry + 5, tw0, gm_title(gi), P->text, TYPE_ACTION);

                /* Right status / stars / playtime */
                char right[64] = "";
                if (gm_playtime(gi) > 0) i18n_fmt_playtime(gm_playtime(gi), right, sizeof(right));
                else if (gm_status(gi) == USTATUS_FINISHED) snprintf(right, sizeof(right), "%s", T(STR_FINISHED));
                else if (gm_status(gi) == USTATUS_PLAYING)  snprintf(right, sizeof(right), "%s", T(STR_PLAYING));
                else if (gm_status(gi) == USTATUS_WANT)     snprintf(right, sizeof(right), "%s", T(STR_WANT_TO_PLAY));
                if (right[0]) {
                    int rw = typo_measure(TYPE_BADGE, right);
                    draw_role_text(g_fb, mx + mw - 34 - rw, ry + 7, rw + 4, right, P->accent, TYPE_BADGE);
                }
                if (je && je->stars > 0) {
                    for (int s = 0; s < je->stars && s < 5; s++)
                        icon_star(g_fb, mx + mw - 102 + s * 13, ry + 26, P->warning, 1);
                }

                if (je && je->note[0]) {
                    draw_role_text(g_fb, tx0, ry + 28, mw - 184, je->note, foc ? P->text : P->text2, TYPE_META);
                } else {
                    draw_role_text(g_fb, tx0, ry + 28, mw - 184, gm_plat_name(gi), P->text2, TYPE_BADGE);
                }
                hit_add(mx + 18, ry, mw - 44, row_h, HIT_JOURNAL_ROW, idx, 0);
            }
            draw_scrollbar(g_fb, P, mx + mw - 14, body_y, body_h, g_jplay_scroll, g_jplay_cnt, vis);
        }
    } else if (g_journal_tab == 2) {
        /* TAB 2: Curator Passport */
        PassportSummary ps;
        user_passport_summary(&ps);
        int clip_y0 = body_y, clip_y1 = body_y + body_h;
        draw_set_clip_y(clip_y0, clip_y1);
        int cy = clip_y0 + 4 - g_passport_scroll;
        int start_y = cy;

        /* Passport Summary Header + Live Curator Rank Crest */
        char psum[96], prk[64];
        snprintf(psum, sizeof(psum), "%s: %d / %d", T(STR_CURATOR_PASSPORT), ps.total_earned, ps.total_possible);
        snprintf(prk, sizeof(prk), "◆ %s %d · %d XP", pt ? "Nível" : "Rank", g_prog.rank_idx + 1, g_prog.total_xp);
        if (cy + 28 > clip_y0 && cy < clip_y1) {
            fill_rounded(g_fb, mx + 20, cy, mw - 48, 28, 7, P->raised, 255);
            int rkw = typo_measure(TYPE_BADGE, prk);
            draw_role_text(g_fb, mx + 30, cy + 5, mw - 84 - rkw, psum, P->accent, TYPE_ACTION);
            draw_role_text(g_fb, mx + mw - 38 - rkw, cy + 7, rkw + 4, prk, P->focus, TYPE_BADGE);
        }
        cy += 36;

        /* Section 1: Console Stamps (10 active consoles) */
        char shdr1[80];
        snprintf(shdr1, sizeof(shdr1), "%s (%d/%d)", T(STR_STAMPS_CONSOLES), ps.consoles_earned, ps.consoles_total);
        cy += draw_section_hdr_vp(g_fb, P, mx + 20, cy, mw - 48, shdr1, P->accent, 75, clip_y0, clip_y1) + 4;
        int cpidx[MAX_PLATFORMS];
        int ccnt = passport_active_consoles(cpidx, MAX_PLATFORMS);
        int cw2 = (mw - 56) / 2;
        for (int k = 0; k < ccnt; k++) {
            int r = k / 2, c = k % 2;
            int bx = mx + 20 + c * (cw2 + 8), by = cy + r * 43;
            if (by + 39 > clip_y0 && by < clip_y1) {
                char sid[48];
                snprintf(sid, sizeof(sid), "con_%s", g_platforms[cpidx[k]].id);
                uint32_t ep = 0;
                int got = user_passport_has_stamp(sid, &ep);
                fill_rounded(g_fb, bx, by, cw2, 39, 3, got ? P->positive_bg : P->canvas, 255);
                stroke_rounded(g_fb, bx, by, cw2, 39, 3, 1, got ? P->positive : P->separator);
                const char *st = got ? T(STR_STAMP_EARNED) : T(STR_STAMP_LOCKED);
                char dt[24];
                if (got && ep >= 1704067200u && curator_clock_is_valid(NULL)) {
                    time_t t = (time_t)ep; struct tm tmv;
                    if (localtime_r(&t, &tmv)) {
                        snprintf(dt, sizeof(dt), "%04d-%02d-%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
                        st = dt;
                    }
                }
                const char *id = g_platforms[cpidx[k]].id;
                draw_console_controller(g_fb, P, id, bx + 4, by + 3, 44, 32);
                fill_rect(g_fb, bx + 50, by + 6, 2, 27, got ? P->positive : P->separator);
                draw_role_text(g_fb, bx + 60, by + 2, cw2 - 68, db_platform_name(id),
                               got ? P->text : P->text2, TYPE_BADGE);
                draw_role_text(g_fb, bx + 60, by + 19, cw2 - 68, st, got ? P->positive : P->text2, TYPE_BADGE);
            }
        }
        cy += ((ccnt + 1) / 2) * 43 + 10;

        /* Section 2: Era Stamps (80s / 90s / 00s) */
        char shdr2[80];
        snprintf(shdr2, sizeof(shdr2), "%s (%d/%d)", T(STR_STAMPS_ERAS), ps.eras_earned, ps.eras_total);
        cy += draw_section_hdr_vp(g_fb, P, mx + 20, cy, mw - 48, shdr2, P->accent, 75, clip_y0, clip_y1) + 4;
        static const char *const era_ids[3] = { "era_80s", "era_90s", "era_00s" };
        static const StrId era_strs[3] = { STR_ERA_80S, STR_ERA_90S, STR_ERA_00S };
        int ew = (mw - 64) / 3;
        for (int e = 0; e < 3; e++) {
            int bx = mx + 20 + e * (ew + 8);
            if (cy + 40 > clip_y0 && cy < clip_y1) {
                int got = user_passport_has_stamp(era_ids[e], NULL);
                fill_rounded(g_fb, bx, cy, ew, 38, 6, got ? P->positive_bg : P->canvas, 255);
                stroke_rounded(g_fb, bx, cy, ew, 38, 6, 1, got ? P->positive : P->separator);
                draw_role_text(g_fb, bx + 8, cy + 4, ew - 16, T(era_strs[e]), got ? P->text : P->text2, TYPE_BADGE);
                draw_role_text(g_fb, bx + 8, cy + 20, ew - 16, got ? T(STR_STAMP_EARNED) : T(STR_STAMP_LOCKED),
                               got ? P->positive : P->disabled, TYPE_BADGE);
            }
        }
        cy += 48;

        /* Section 3: Exhibition Stamps */
        char shdr3[80];
        snprintf(shdr3, sizeof(shdr3), "%s (%d/%d)", T(STR_STAMPS_EXHIBITIONS), ps.exhibits_earned, ps.exhibits_total);
        cy += draw_section_hdr_vp(g_fb, P, mx + 20, cy, mw - 48, shdr3, P->accent, 75, clip_y0, clip_y1) + 4;
        for (int ei = 0; ei < ps.exhibits_total; ei++) {
            int r = ei / 2, c = ei % 2;
            int bx = mx + 20 + c * (cw2 + 8), by = cy + r * 26;
            if (by + 22 > clip_y0 && by < clip_y1) {
                const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[ei];
                int got = user_passport_has_stamp(c3_str(ex->id_str), NULL);
                fill_rounded(g_fb, bx, by, cw2, 22, 5, got ? P->positive_bg : P->canvas, 255);
                draw_role_text(g_fb, bx + 8, by + 3, cw2 - 36,
                               pt ? c3_str(ex->title_pt_str) : c3_str(ex->title_en_str),
                               got ? P->text : P->text2, TYPE_BADGE);
                draw_role_text(g_fb, bx + cw2 - 24, by + 3, 18, got ? "◆" : "·",
                               got ? P->positive : P->disabled, TYPE_BADGE);
            }
        }
        cy += ((ps.exhibits_total + 1) / 2) * 26 + 10;

        /* Section 4: Collection Stamps */
        char shdr4[80];
        snprintf(shdr4, sizeof(shdr4), "%s (%d/%d)", T(STR_STAMPS_COLLECTIONS), ps.collections_earned, ps.collections_total);
        cy += draw_section_hdr_vp(g_fb, P, mx + 20, cy, mw - 48, shdr4, P->accent, 75, clip_y0, clip_y1) + 4;
        for (int ci = 0; ci < ps.collections_total; ci++) {
            int r = ci / 2, c = ci % 2;
            int bx = mx + 20 + c * (cw2 + 8), by = cy + r * 26;
            if (by + 22 > clip_y0 && by < clip_y1) {
                const Cdb3CollectionHdr *ch = &g_cdb3.cols[ci];
                int got = user_passport_has_stamp(c3_str(ch->id_str), NULL);
                fill_rounded(g_fb, bx, by, cw2, 22, 5, got ? P->positive_bg : P->canvas, 255);
                draw_role_text(g_fb, bx + 8, by + 3, cw2 - 36,
                               pt ? c3_str(ch->title_pt_str) : c3_str(ch->title_en_str),
                               got ? P->text : P->text2, TYPE_BADGE);
                draw_role_text(g_fb, bx + cw2 - 24, by + 3, 18, got ? "◆" : "·",
                               got ? P->positive : P->disabled, TYPE_BADGE);
            }
        }
        cy += ((ps.collections_total + 1) / 2) * 26 + 10;

        /* Section 5: Optional RetroAchievements Summary (strictly separate from Curator XP & Museum Milestones!) */
        {
            const char *ra_hdr = pt ? "RetroAchievements (Opcional · Separado do Museu)"
                                    : "RetroAchievements (Optional · Separate from Museum)";
            cy += draw_section_hdr_vp(g_fb, P, mx + 20, cy, mw - 48, ra_hdr, P->warning, 75, clip_y0, clip_y1) + 4;
            if (cy + 50 > clip_y0 && cy < clip_y1) {
                fill_rounded(g_fb, mx + 20, cy, mw - 48, 48, 7, P->canvas, 255);
                stroke_rounded(g_fb, mx + 20, cy, mw - 48, 48, 7, 1, P->separator);
                char r1[128], r2[128];
                if (g_ra.profile_connected && g_ra.username[0]) {
                    snprintf(r1, sizeof(r1), pt ? "Conta: %s · %d pts Casual · %d ROMs verificadas"
                                                : "Account: %s · %d Casual pts · %d verified ROMs",
                             g_ra.username, g_ra.softcore_points, g_ra.verified_set_count);
                } else {
                    snprintf(r1, sizeof(r1), pt ? "Offline · %d ROMs verificadas (rcheevos) · Modo Casual"
                                                : "Offline · %d verified ROMs (rcheevos) · Casual Mode",
                             g_ra.verified_set_count);
                }
                snprintf(r2, sizeof(r2), pt ? "Cache offline: %d jogos · Pendentes p/ sync: %d · Use R36HD Studio no Mac"
                                            : "Offline cache: %d games · Pending sync: %d · Use R36HD Studio on Mac",
                         g_ra.cached_games, g_ra.pending_unlocks);
                draw_role_text(g_fb, mx + 30, cy + 7, mw - 68, r1, P->text, TYPE_BADGE);
                draw_role_text(g_fb, mx + 30, cy + 25, mw - 68, r2, P->text2, TYPE_META);
            }
            cy += 56;
        }

        int total_h = cy - start_y;
        g_passport_max_px = (total_h > body_h) ? (total_h - body_h) : 0;
        if (g_passport_scroll > g_passport_max_px) g_passport_scroll = g_passport_max_px;
        draw_reset_clip_y();
        draw_scrollbar(g_fb, P, mx + mw - 14, clip_y0, body_h, g_passport_scroll, total_h, body_h);
    } else {
        /* TAB 3: v7.1 Offline Curatorial Missions (Top) + 24 Handcrafted Museum Milestones (Bottom) */
        int my0 = body_y + 2;
        char mhdr[80];
        int weekly = g_prog.mission_week && curator_clock_is_valid(NULL);
        snprintf(mhdr, sizeof(mhdr), pt ? "%s · %d concluídas" : "%s · %d completed",
                 weekly ? (pt ? "Missões da semana" : "Weekly missions") : (pt ? "Missões" : "Missions"),
                 g_prog.missions_completed);
        draw_role_text(g_fb, mx + 20, my0, mw - 40, mhdr, P->focus, TYPE_BADGE);
        my0 += 18;

        for (int k = 0; k < PROG_MISSION_COUNT; k++) {
            const ProgMission *m = &g_prog.missions[k];
            int ry = my0 + k * 42;
            int foc = (g_prog_ui_sel == k);
            uint16_t acc = (k == 0) ? P->positive : ((k == 1) ? P->warning : P->accent);
            fill_rounded(g_fb, mx + 20, ry, mw - 40, 38, 7, foc ? P->raised : P->canvas, 255);
            fill_rounded(g_fb, mx + 20, ry, 4, 38, 2, acc, 255);
            if (foc) {
                draw_focus_frame(g_fb, P, mx + 20, ry, mw - 40, 38, 7, 0);
            } else {
                stroke_rounded(g_fb, mx + 20, ry, mw - 40, 38, 7, 1, P->separator);
            }
            const char *mttl = pt ? m->title_pt : m->title_en;
            const char *msub = pt ? m->sub_pt   : m->sub_en;
            draw_role_text(g_fb, mx + 32, ry + 3, mw - 122, mttl, P->text, TYPE_META);
            draw_role_text(g_fb, mx + 32, ry + 21, mw - 122, msub, P->text2, TYPE_BADGE);
            if (foc) draw_action_hint(g_fb, P, mx + mw - 83, ry + 9, glyph_confirm(), pt ? "Ir" : "Go");
            hit_add(mx + 20, ry, mw - 40, 38, HIT_PROG_MISSION, k, 0);
        }

        int msy0 = my0 + PROG_MISSION_COUNT * 42 + 6;
        char t_hdr[80];
        snprintf(t_hdr, sizeof(t_hdr), pt ? "Conquistas do Museu (%d / %d)" : "Museum Milestones (%d / %d)",
                 g_prog.milestones_earned, PROG_MILESTONE_COUNT);
        draw_role_text(g_fb, mx + 20, msy0, mw - 40, t_hdr, g_prog_ui_sel == 3 ? P->focus : P->accent, TYPE_BADGE);
        int clip_y0 = msy0 + 18, clip_y1 = body_y + body_h;
        int clip_h = clip_y1 - clip_y0;
        int cw2 = (mw - 56) / 2;
        int row_h = 34;
        int rows_n = (PROG_MILESTONE_COUNT + 1) / 2;
        int total_h = rows_n * (row_h + 4);
        g_prog_ms_max_px = (total_h > clip_h) ? (total_h - clip_h) : 0;
        if (g_prog_ms_scroll > g_prog_ms_max_px) g_prog_ms_scroll = g_prog_ms_max_px;

        for (int i = 0; i < PROG_MILESTONE_COUNT; i++) {
            int r = i / 2, c = i % 2;
            int bx = mx + 20 + c * (cw2 + 8);
            int by = clip_y0 + r * (row_h + 4) - g_prog_ms_scroll;
            if (by + row_h <= clip_y0 || by >= clip_y1) continue;
            int got = (g_prog.milestones_mask & (1u << i)) != 0;
            fill_rounded(g_fb, bx, by, cw2, row_h, 6, got ? P->positive_bg : P->canvas, 255);
            stroke_rounded(g_fb, bx, by, cw2, row_h, 6, 1, got ? P->positive : P->separator);
            const char *mt = pt ? g_prog_milestone_defs[i].title_pt : g_prog_milestone_defs[i].title_en;
            const char *md = pt ? g_prog_milestone_defs[i].desc_pt  : g_prog_milestone_defs[i].desc_en;
            char pbuf[20];
            if (got) snprintf(pbuf, sizeof(pbuf), "◆");
            else     snprintf(pbuf, sizeof(pbuf), "%d/%d", g_prog.milestone_prog[i], g_prog_milestone_defs[i].target);
            int pw = typo_measure(TYPE_BADGE, pbuf);
            draw_role_text(g_fb, bx + 8, by + 3, cw2 - pw - 18, mt, got ? P->text : P->text2, TYPE_BADGE);
            draw_role_text(g_fb, bx + cw2 - pw - 8, by + 3, pw + 4, pbuf, got ? P->focus : P->disabled, TYPE_BADGE);
            draw_role_text(g_fb, bx + 8, by + 18, cw2 - 14, md, got ? P->positive : P->disabled, TYPE_BADGE);
        }
        draw_scrollbar(g_fb, P, mx + mw - 14, clip_y0, clip_h, g_prog_ms_scroll, total_h, clip_h);
    }

    int fy = my + mh - 27;
    int fx = draw_action_hint(g_fb, P, mx + 20, fy, "L/R", pt ? "Abas" : "Tabs");
    if (g_journal_tab == 1 || g_journal_tab == 3)
        fx = draw_action_hint(g_fb, P, fx, fy, glyph_confirm(), pt ? "Abrir" : "Open");
    if (g_journal_tab == 1) fx = draw_action_hint(g_fb, P, fx, fy, "Y", pt ? "Nota" : "Note");
    if (g_journal_tab == 3) fx = draw_action_hint(g_fb, P, fx, fy, "SEL", pt ? "Trocar" : "Reroll");
    draw_action_hint(g_fb, P, fx, fy, glyph_back(), pt ? "Fechar" : "Close");
}

/* ============================================================================
 * 3. INSIDE THE MACHINE MODAL (hardware_pack.bin + PlatformInfo + Museum/Sound)
 * ============================================================================ */
static int find_exhibit_idx_by_id(const char *ex_id) {
    if (!g_cdb3.loaded || !ex_id || !*ex_id) return -1;
    for (uint32_t i = 0; i < g_cdb3.exhibit_count; i++) {
        if (strcmp(c3_str(g_cdb3.exhibits[i].id_str), ex_id) == 0) return (int)i;
    }
    return -1;
}

static void open_sound_museum(int chip_id);

static void open_hardware_modal(int plat_idx) {
    if (plat_idx < 0 || plat_idx >= MAX_PLATFORMS) plat_idx = 0;
    g_hw_plat_idx = plat_idx;
    g_hw_scroll_px = 0;
    g_hw_max_px = 0;
    g_hw_modal_open = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static int handle_hardware_modal_input(void) {
    if (!g_hw_modal_open) return 0;
    const PlatformInfo *pi = db_platform_info_idx((uint8_t)g_hw_plat_idx);
    const CspHardwareProfile *hp = csp_hardware_find(pi->id);
    const char *mid = (hp && hp->museum_id_off) ? csp_hardware_str(hp->museum_id_off) : pi->museum_id;
    int ex_idx = find_exhibit_idx_by_id(mid);
    int chip_id = hp ? (int)hp->sound_chip_id : 0;

    if (btn_back_pressed()) {
        g_hw_modal_open = 0;
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        return 1;
    }
    if (input_repeat(FROG_BTN_UP) && g_hw_scroll_px > 0) {
        g_hw_scroll_px -= 36; if (g_hw_scroll_px < 0) g_hw_scroll_px = 0;
    } else if (input_repeat(FROG_BTN_DOWN) && g_hw_scroll_px < g_hw_max_px) {
        g_hw_scroll_px += 36; if (g_hw_scroll_px > g_hw_max_px) g_hw_scroll_px = g_hw_max_px;
    } else if (input_was_pressed(FROG_BTN_Y) && chip_id > 0) {
        g_hw_modal_open = 0;
        open_sound_museum(chip_id);
    } else if (btn_confirm_pressed() && ex_idx >= 0) {
        g_hw_modal_open = 0;
        act_open_exhibit(ex_idx);
    }
    return 1;
}

static void render_hardware_modal(const CuratorPalette *P) {
    if (!g_hw_modal_open) return;
    int pt = (g_prefs.language == LANG_PT);
    const PlatformInfo *pi = db_platform_info_idx((uint8_t)g_hw_plat_idx);
    const CspHardwareProfile *hp = csp_hardware_find(pi->id);
    uint16_t pacc = platform_accent_color(pi->id, P->is_dark);

    modal_scrim(g_fb, P, P->is_hc ? 245 : 200);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    int mw = 596, mh = 428, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);
    fill_rounded(g_fb, mx, my, 6, mh, 3, pacc, 255);

    draw_console_controller(g_fb, P, pi->id, mx + 20, my + 14, 46, 30);
    draw_role_text(g_fb, mx + 76, my + 11, mw - 100, T(STR_INSIDE_MACHINE), pacc, TYPE_BADGE);
    char hdr[96];
    snprintf(hdr, sizeof(hdr), "%s · %s (%d)", db_platform_name(pi->id), pi->maker, pi->year);
    draw_role_text(g_fb, mx + 76, my + 28, mw - 100, hdr, P->text, TYPE_SECTION);
    fill_rect(g_fb, mx + 18, my + 58, mw - 36, 1, P->separator);

    int clip_y0 = my + 66, clip_y1 = my + mh - 74, view_h = clip_y1 - clip_y0;
    int cy = clip_y0 - g_hw_scroll_px;
    int start_y = cy;
    int cw = mw - 48;

    if (hp) {
        const char *spec_lbls[5] = {
            T(STR_HW_CPU), T(STR_HW_AUDIO), T(STR_HW_VIDEO), T(STR_HW_MEDIA), T(STR_HW_LAUNCH)
        };
        const char *spec_vals[5] = {
            csp_hardware_str(hp->cpu_off),
            csp_hardware_str(hp->audio_chip_off),
            csp_hardware_str(hp->video_palette_off),
            csp_hardware_str(hp->media_off),
            csp_hardware_str(hp->launch_years_off)
        };
        for (int s = 0; s < 5; s++) {
            if (!spec_vals[s][0]) continue;
            int vh = draw_role_wrapped(g_fb, mx + 148, -9999, cw - 134, 0, spec_vals[s], P->text, TYPE_META, -1, 0);
            int rh = (vh > 20 ? vh : 20) + 12;
            if (cy + rh > clip_y0 && cy < clip_y1) {
                fill_rounded(g_fb, mx + 20, cy, cw, rh, 7, P->canvas, 255);
                draw_role_text(g_fb, mx + 30, cy + 6, 114, spec_lbls[s], pacc, TYPE_BADGE);
                draw_role_wrapped(g_fb, mx + 148, cy + 5, cw - 134, 0, spec_vals[s], P->text, TYPE_META, clip_y0, clip_y1);
            }
            cy += rh + 5;
        }
        const char *br = pt ? csp_hardware_str(hp->brazil_pt_off) : csp_hardware_str(hp->brazil_en_off);
        if (!br[0]) br = csp_hardware_str(hp->brazil_en_off);
        if (br[0]) {
            cy += 4;
            cy += draw_section_hdr_vp(g_fb, P, mx + 20, cy, cw, T(STR_HW_BRAZIL), pacc, 75, clip_y0, clip_y1);
            cy += draw_role_wrapped(g_fb, mx + 20, cy, cw, 0, br, P->text, TYPE_BODY, clip_y0, clip_y1) + 8;
        }
        const char *ch = pt ? csp_hardware_str(hp->chips_pt_off) : csp_hardware_str(hp->chips_en_off);
        if (!ch[0]) ch = csp_hardware_str(hp->chips_en_off);
        if (ch[0]) {
            cy += draw_section_hdr_vp(g_fb, P, mx + 20, cy, cw, T(STR_HW_CHIPS), pacc, 75, clip_y0, clip_y1);
            cy += draw_role_wrapped(g_fb, mx + 20, cy, cw, 0, ch, P->text2, TYPE_META, clip_y0, clip_y1) + 8;
        }
        const char *src = csp_hardware_str(hp->source_url_off);
        if (src[0]) {
            char sline[256];
            snprintf(sline, sizeof(sline), "%s: %s", T(STR_SOURCES), src);
            cy += draw_role_wrapped(g_fb, mx + 20, cy, cw, 2, sline, P->text2, TYPE_BADGE, clip_y0, clip_y1) + 4;
        }
    } else {
        /* Honest fallback when hardware_pack.bin is absent or platform is Native Ports */
        const char *sm = pt ? pi->summary_pt : pi->summary_en;
        cy += draw_role_wrapped(g_fb, mx + 20, cy + 6, cw, 0, sm, P->text, TYPE_BODY, clip_y0, clip_y1) + 10;
        char core_line[128];
        snprintf(core_line, sizeof(core_line), "%s: %s",
                 pt ? "Núcleo padrão" : "Default core",
                 pi->core_so[0] ? pi->core_so : (pt ? "Nativo MIPS32" : "Native MIPS32"));
        if (cy + 20 > clip_y0 && cy < clip_y1)
            draw_role_text(g_fb, mx + 20, cy, cw, core_line, P->text2, TYPE_META);
        cy += 26;
        const char *honest = pt
            ? "Ficha técnica estendida indisponível para este sistema (hardware_pack.bin ausente ou sistema nativo)."
            : "Extended hardware profile unavailable for this platform (hardware_pack.bin absent or native ports).";
        cy += draw_role_wrapped(g_fb, mx + 20, cy, cw, 3, honest, P->text2, TYPE_META, clip_y0, clip_y1);
    }

    int total_h = cy - start_y + 8;
    g_hw_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
    if (g_hw_scroll_px > g_hw_max_px) g_hw_scroll_px = g_hw_max_px;
    draw_scrollbar(g_fb, P, mx + mw - 14, clip_y0, view_h, g_hw_scroll_px, total_h, view_h);

    /* Action buttons */
    const char *mid = (hp && hp->museum_id_off) ? csp_hardware_str(hp->museum_id_off) : pi->museum_id;
    int ex_idx = find_exhibit_idx_by_id(mid);
    int chip_id = hp ? (int)hp->sound_chip_id : 0;
    int ay = my + mh - 66;
    int bx = mx + 20;
    if (ex_idx >= 0) {
        draw_primary_btn(g_fb, P, bx, ay, 240, 34, T(STR_HW_OPEN_EXHIBIT), 1, 0);
        hit_add(bx, ay, 240, 34, HIT_HW_EXHIBIT, ex_idx, 0);
        bx += 252;
    }
    if (chip_id > 0) {
        char slbl[64];
        snprintf(slbl, sizeof(slbl), "Y · %s", T(STR_SOUND_MUSEUM));
        draw_secondary_btn(g_fb, P, bx, ay, 210, 34, slbl, 0, 0);
        hit_add(bx, ay, 210, 34, HIT_HW_SOUND, chip_id, 0);
    }

    draw_role_text(g_fb, mx + 20, my + mh - 24, mw - 40,
                   pt ? "↑/↓ Rolar · A Exposição · Y Museu do Som · B Fechar" : "↑/↓ Scroll · A Exhibit · Y Sound Museum · B Close",
                   P->text2, TYPE_BADGE);
}

/* ============================================================================
 * 4. SOUND MUSEUM / MUSEU DO SOM (Interactive Procedural Chip Synth View)
 * ============================================================================ */
static void sound_museum_resolve_showcase(void) {
    int n = gm_count();
    for (int c = 0; c < 7; c++) {
        for (int k = 0; k < 3; k++) {
            int gi = cdb3_find_id(g_sm_chips[c].showcase_ids[k]);
            if (gi < 0 && n > 0) {
                /* Honest fallback to an available classic on that exact platform */
                for (int i = 0; i < n; i++) {
                    if (!gm_avail(i) || gm_hidden(i)) continue;
                    if (strcasecmp(gm_plat_id(i), g_sm_chips[c].plat_id) != 0) continue;
                    if (!(gm_is_masterpiece(i) || gm_is_classic(i))) continue;
                    int dup = 0;
                    for (int p = 0; p < k; p++) if (g_sm_showcase_gi[c][p] == i) dup = 1;
                    if (!dup) { gi = i; break; }
                }
            }
            g_sm_showcase_gi[c][k] = gi;
        }
    }
}

static void open_sound_museum(int chip_id) {
    /* Strict Silence on Entry: NEVER auto-play! Audition starts ONLY on explicit [A] press. */
    sound_museum_stop();
    sound_museum_resolve_showcase();
    g_sm_chip_sel = (chip_id >= 1 && chip_id <= 7) ? (chip_id - 1) : 0;
    g_sm_showcase_sel = 0;
    g_sound_museum_open = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void close_sound_museum(void) {
    sound_museum_stop();
    g_sound_museum_open = 0;
}

static int handle_sound_museum_input(void) {
    if (!g_sound_museum_open) return 0;
    if (btn_back_pressed()) {
        close_sound_museum();
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        return 1;
    }
    if (input_repeat(FROG_BTN_UP) && g_sm_chip_sel > 0) {
        g_sm_chip_sel--;
        g_sm_showcase_sel = 0;
        if (sound_museum_is_playing()) sound_museum_audition(g_sm_chips[g_sm_chip_sel].chip_id);
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_repeat(FROG_BTN_DOWN) && g_sm_chip_sel < 6) {
        g_sm_chip_sel++;
        g_sm_showcase_sel = 0;
        if (sound_museum_is_playing()) sound_museum_audition(g_sm_chips[g_sm_chip_sel].chip_id);
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_repeat(FROG_BTN_LEFT) && g_sm_showcase_sel > 0) {
        g_sm_showcase_sel--;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (input_repeat(FROG_BTN_RIGHT) && g_sm_showcase_sel < 2) {
        g_sm_showcase_sel++;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    } else if (btn_confirm_pressed()) {
        if (sound_museum_is_playing()) {
            sound_museum_stop();
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else {
            sound_museum_audition(g_sm_chips[g_sm_chip_sel].chip_id);
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
    } else if (input_was_pressed(FROG_BTN_Y)) {
        int gi = g_sm_showcase_gi[g_sm_chip_sel][g_sm_showcase_sel];
        if (gi >= 0 && gi < gm_count()) {
            close_sound_museum();
            if (gm_avail(gi)) attempt_launch_game(gi);
            else act_open_details_tab(gi, 0);
        }
    }
    return 1;
}

static void render_sound_museum_bars_only(const CuratorPalette *P) {
    if (!g_sound_museum_open) return;
    const SoundChipProfile *cp = &g_sm_chips[g_sm_chip_sel % 7];
    uint16_t pacc = platform_accent_color(cp->plat_id, P->is_dark);
    int mw = 612, mh = 440, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    int lx = mx + 14, lw = 204, ly = my + 60;
    int rx = lx + lw + 14, rw = mx + mw - 16 - rx;
    int vx = rx, vy = ly + 42, vw = rw, vh = 78;
    int playing = sound_museum_is_playing();
    int bars[4] = { 0, 0, 0, 0 };
    if (playing) {
        if (g_prefs.reduce_motion) {
            bars[0] = 74; bars[1] = 52; bars[2] = 66; bars[3] = 38;
        } else {
            sound_museum_get_bars(bars);
        }
    }
    int bw = (vw - 24 - 18) / 4;
    int max_bh = vh - 26;
    for (int c = 0; c < 4; c++) {
        int bx = vx + 12 + c * (bw + 6);
        int bh = (bars[c] * max_bh) / 100;
        if (playing && bh < 6) bh = 6;
        fill_rounded(g_fb, bx, vy + 8, bw, max_bh, 4, P->surface, 255);
        if (bh > 0) {
            uint16_t bcol = (c == 0) ? pacc : (c == 1) ? P->accent : (c == 2) ? P->positive : P->warning;
            fill_rounded(g_fb, bx, vy + 8 + (max_bh - bh), bw, bh, 4, bcol, 255);
        }
    }
}

static void render_sound_museum(const CuratorPalette *P) {
    if (!g_sound_museum_open) return;
    int pt = (g_prefs.language == LANG_PT);
    const SoundChipProfile *cp = &g_sm_chips[g_sm_chip_sel % 7];
    uint16_t pacc = platform_accent_color(cp->plat_id, P->is_dark);

    modal_scrim(g_fb, P, P->is_hc ? 250 : 210);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    int mw = 612, mh = 440, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    draw_role_text(g_fb, mx + 18, my + 10, 320, T(STR_SOUND_MUSEUM), P->accent, TYPE_SECTION);
    draw_role_text(g_fb, mx + 18, my + 34, mw - 36, T(STR_SOUND_MUSEUM_SUB), P->text2, TYPE_BADGE);
    fill_rect(g_fb, mx + 14, my + 52, mw - 28, 1, P->separator);

    /* Left Chip Selector List */
    int lx = mx + 14, lw = 204, ly = my + 60;
    for (int i = 0; i < 7; i++) {
        int ry = ly + i * 48;
        int foc = (g_sm_chip_sel == i);
        uint16_t acc = platform_accent_color(g_sm_chips[i].plat_id, P->is_dark);
        fill_rounded(g_fb, lx, ry, lw, 43, 8, foc ? P->raised : P->canvas, 255);
        fill_rounded(g_fb, lx, ry, 4, 43, 2, acc, 255);
        if (foc) draw_focus_ring(g_fb, P, lx, ry, lw, 43, 8, 0);
        else stroke_rounded(g_fb, lx, ry, lw, 43, 8, 1, P->separator);
        draw_role_text(g_fb, lx + 12, ry + 5, lw - 18, g_sm_chips[i].name, foc ? P->text : P->text2, TYPE_BADGE);
        const char *sub_arch = pt ? g_sm_chips[i].arch_pt : g_sm_chips[i].arch_en;
        draw_role_text(g_fb, lx + 12, ry + 22, lw - 18, sub_arch, foc ? acc : P->disabled, TYPE_BADGE);
        hit_add(lx, ry, lw, 43, HIT_SM_CHIP, i, 0);
    }

    /* Right Architecture & Live RGB565 Channel Visualizer */
    int rx = lx + lw + 14, rw = mx + mw - 16 - rx;
    draw_role_text(g_fb, rx, ly, rw, cp->name, P->text, TYPE_ACTION);
    draw_role_text(g_fb, rx, ly + 21, rw, pt ? cp->arch_pt : cp->arch_en, pacc, TYPE_BADGE);

    int playing = sound_museum_is_playing();
    int bars[4] = { 0, 0, 0, 0 };
    if (playing) {
        if (g_prefs.reduce_motion) {
            /* Static stepped bars when reduce_motion == 1 */
            bars[0] = 74; bars[1] = 52; bars[2] = 66; bars[3] = 38;
        } else {
            sound_museum_get_bars(bars);
        }
    }

    int vx = rx, vy = ly + 42, vw = rw, vh = 78;
    fill_rounded(g_fb, vx, vy, vw, vh, 8, P->canvas, 255);
    stroke_rounded(g_fb, vx, vy, vw, vh, 8, 1, playing ? pacc : P->separator);
    const char *ch_lbl[4] = { "CH1", "CH2", "CH3", "CH4" };
    int bw = (vw - 24 - 18) / 4;
    for (int c = 0; c < 4; c++) {
        int bx = vx + 12 + c * (bw + 6);
        int max_bh = vh - 26;
        int bh = (bars[c] * max_bh) / 100;
        if (playing && bh < 6) bh = 6;
        fill_rounded(g_fb, bx, vy + 8, bw, max_bh, 4, P->surface, 255);
        if (bh > 0) {
            uint16_t bcol = (c == 0) ? pacc : (c == 1) ? P->accent : (c == 2) ? P->positive : P->warning;
            fill_rounded(g_fb, bx, vy + 8 + (max_bh - bh), bw, bh, 4, bcol, 255);
        }
        draw_role_text(g_fb, bx + (bw - 24) / 2, vy + vh - 17, 30, ch_lbl[c], P->text2, TYPE_BADGE);
    }

    /* Audition Toggle Button + Status */
    int ay = vy + vh + 8;
    const char *ab_lbl = playing ? T(STR_SOUND_STOP) : T(STR_SOUND_AUDITION);
    draw_primary_btn(g_fb, P, rx, ay, 196, 30, ab_lbl, 1, 0);
    hit_add(rx, ay, 196, 30, HIT_SM_PLAY, 0, 0);
    if (!playing) {
        draw_role_text(g_fb, rx + 206, ay + 6, rw - 208, T(STR_SOUND_SILENT_READY), P->text2, TYPE_BADGE);
    } else {
        draw_role_text(g_fb, rx + 206, ay + 6, rw - 208,
                       pt ? "Sintetizando em tempo real" : "Synthesizing live",
                       P->positive, TYPE_BADGE);
    }

    /* Hardware & Composer Liner Notes */
    int ny = ay + 38;
    const char *notes = pt ? cp->notes_pt : cp->notes_en;
    ny += draw_role_wrapped(g_fb, rx, ny, rw, 3, notes, P->text, TYPE_META, ny, ny + 56) + 4;
    draw_role_text(g_fb, rx, ny, rw, cp->composers, pacc, TYPE_BADGE);
    ny += 20;

    /* Playable Showcase Games (attempt_launch_game ONLY when gm_avail) */
    draw_role_text(g_fb, rx, ny, rw,
                   pt ? "Jogos de referência (←/→ Escolher · Y Jogar):" : "Showcase games (←/→ Select · Y Launch):",
                   P->text2, TYPE_BADGE);
    ny += 18;
    int gw = (rw - 12) / 3;
    for (int k = 0; k < 3; k++) {
        int gi = g_sm_showcase_gi[g_sm_chip_sel][k];
        int gx = rx + k * (gw + 6);
        int gfoc = (g_sm_showcase_sel == k);
        int avail = (gi >= 0 && gi < gm_count() && gm_avail(gi));
        fill_rounded(g_fb, gx, ny, gw, 36, 6, gfoc ? P->raised : P->canvas, 255);
        stroke_rounded(g_fb, gx, ny, gw, 36, 6, 1, gfoc ? pacc : P->separator);
        if (gi >= 0 && gi < gm_count()) {
            draw_role_text(g_fb, gx + 6, ny + 4, gw - 12, gm_title(gi), P->text, TYPE_BADGE);
            draw_role_text(g_fb, gx + 6, ny + 19, gw - 12,
                           avail ? (pt ? "Disponível · Y" : "Playable · Y") : T(STR_NOT_IN_LIBRARY),
                           avail ? P->positive : P->text2, TYPE_BADGE);
            hit_add(gx, ny, gw, 36, HIT_SM_GAME, gi, 0);
        } else {
            draw_role_text(g_fb, gx + 6, ny + 10, gw - 12, "—", P->disabled, TYPE_BADGE);
        }
    }

    /* Honest Copyright Notice */
    draw_role_text(g_fb, mx + 18, my + mh - 42, mw - 36, T(STR_SOUND_HONEST_NOTICE), P->text2, TYPE_BADGE);
    draw_role_text(g_fb, mx + 18, my + mh - 23, mw - 36,
                   pt ? "↑/↓ Chip · A Ouvir/Parar · ←/→ Jogo · Y Jogar faixa original · B Fechar"
                      : "↑/↓ Chip · A Audition/Stop · ←/→ Game · Y Launch game · B Close",
                   P->text2, TYPE_BADGE);
}

#endif /* CURATOR_EDITORIAL_UI_H */
