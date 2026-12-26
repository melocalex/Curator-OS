/* Sunday Pirate Games Stall in front of Mercado Público do Parque Piauí!
 * "Banca do Beto · Fitas Paralelas de Domingo — R$ 5 (ou R$ 3 na pechincha!)"
 * Bought cartridges stay permanently in cw.prog.owned_pirate & play at Beto's CRT TV OR at home!
 * Zero heap allocations, MIPS32r2 safe. */

typedef struct {
    uint8_t game_idx;
    const char *pt_bootleg, *en_bootleg;
    const char *pt_pitch, *en_pitch;
} CwPirateOffer;

static const CwPirateOffer cw_pirate_catalog[12] = {
    { 3, "Ronaldinho Soccer 97 (Hack)",  "Ronaldinho Soccer 97 (Bootleg)", "Narração pirata! Testa na TV!",   "Bootleg commentary! Test on CRT!" },
    {12, "Super Mario 64 (16-Bit!)",     "Super Mario 64 (16-Bit Hack!)",  "Capa do 64, chip de Super!",      "N64 cover art, SNES board inside!" },
    { 0, "Top Gear Turbo 2000",          "Top Gear Turbo 2000",            "Fita paralela sem parafuso!",     "Loose cart, zero screws, works!" },
    {21, "Sonic 4 Especial · Mega",      "Sonic 4 Special · Genesis",      "Direto do Paraguai pro Mercado!", "Fresh off the Sunday market box!" },
    {14, "Street Fighter Rodoviária",    "Street Fighter Bus-Station Ed.", "Solta Hadouken no ar!",           "Rainbow edition arcade chaos!" },
    { 6, "999-in-1 Super Fita",          "999-in-1 Super Cartridge",       "Tem Bomberman repetido 900x!",    "Bomberman repeated 900 times!" },
    { 9, "Chrono 96 (Bateria Nova!)",    "Chrono 96 (Fresh Battery!)",     "Salva certinho, garanto!",        "Saves cleanly, I swear!" },
    {22, "Mortal Kombat 5 Turbo",        "Mortal Kombat 5 Turbo",          "Fita preta pesada, relíquia!",    "Heavy black bootleg shell!" },
    { 7, "Mario Kart Teresina GP",       "Mario Kart Teresina GP",         "Preço de domingo de manhã!",    "Sunday morning special!" },
    {13, "Donkey Kong 4 (Sem Label)",    "Donkey Kong 4 (No Label)",       "Rasgou o adesivo mas pega!",      "Torn sticker, boots first try!" },
    { 1, "Streets of Rage 99",           "Streets of Rage 99",             "Pancadaria clássica na feira!",   "Classic Sunday market brawler!" },
    {16, "Zelda Dourada (Paralela)",     "Gold-Painted Zelda (Bootleg)",   "Pintada de spray dourado!",       "Spray-painted gold plastic!" }
};

static int cw_pirate_slot_index(int row) {
    /* Rotate 6 of the 12 hilarious bootleg carts each Sunday week! */
    int rot = (int)((cw.day / 7u) * 3u);
    return (rot + row * 2) % 12;
}

static int cw_pirate_price(void) {
    /* Beto rewards neighbors who bring back rentals on time. */
    return (cw.pirate_haggled ? 3 : 5) - (cw.life.reputation[0]>=4);
}

static void cw_pirate_launch_game(int game) {
    if (game < 0 || game >= CW_GAMES) return;
    int gi = cdb3_find_id(cw_string(cw.pack->games[game]));
    if (gi < 0 || gi >= gm_count()) {
        show_toast(cw_lang("Fita ausente no catálogo", "Game missing from catalog"));
        return;
    }
    /* Classic 1996 Brazilian pirate cart quirk: blow into the pins! */
    if (((cw.anim_frame + game) % 5) == 0) {
        show_toast(cw_lang("Tela azul! Assoprou a fita... pegou de primeira!",
                           "Blue screen! Blew on the pins... booted right up!"));
    }
    cw_check_achievements();
    cw.pirate_menu = 0;
    cw.card = gi + 1;
    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
}

static void cw_pirate_input(void) {
    int sunday = ((cw.day + cw.pack->start_day) % 7u) == 6u;
    if (btn_back_pressed()) {
        cw.pirate_menu = 0;
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        return;
    }
    /* If player visits Mon-Sat, let them press A to wait until Sunday morning right here! */
    if (!sunday) {
        if (btn_confirm_pressed()) {
            while (((cw.day + cw.pack->start_day) % 7u) != 6u) cw.day++;
            cw.minute = 9 * 60 + 30;
            cw.pirate_haggled = 0;
            cw.pirate_idx = 0;
            cw_save();
            show_toast(cw_lang("Domingo 09:30! Beto abriu a banca de fitas!",
                               "Sunday 09:30! Beto opened the pirate game stall!"));
            curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        }
        return;
    }

    if (input_was_pressed(FROG_BTN_UP)) {
        cw.pirate_idx = (cw.pirate_idx + 5) % 6;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    }
    if (input_was_pressed(FROG_BTN_DOWN)) {
        cw.pirate_idx = (cw.pirate_idx + 1) % 6;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    }
    /* X: Haggle with Beto for R$ 3! */
    if (input_was_pressed(FROG_BTN_X)) {
        if (cw.pirate_haggled) {
            show_toast(cw_lang("Beto: Já baixei o preço, assim eu fico no prejuízo!",
                               "Beto: I already gave you a discount, I'll go broke!"));
        } else {
            cw.pirate_haggled = 1;
            show_toast(cw_lang("Beto: Fechado! Desconto pra quem é do bairro!",
                               "Beto: Deal! A discount for the neighborhood!"));
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
        return;
    }
    int slot = cw_pirate_slot_index(cw.pirate_idx);
    const CwPirateOffer *of = &cw_pirate_catalog[slot];
    int game = of->game_idx;
    int owned = (cw.prog.owned_pirate & (1u << game)) != 0;

    /* Y: Test cartridge live on Beto's portable 14-inch CRT TV before buying! */
    if (input_was_pressed(FROG_BTN_Y)) {
        cw_pirate_launch_game(game);
        return;
    }
    /* A: Buy permanently (or play right away if already owned!) */
    if (btn_confirm_pressed()) {
        if (owned) {
            cw_pirate_launch_game(game);
            return;
        }
        int price = cw_pirate_price();
        if (cw.prog.reais < price) {
            show_toast(cw_lang("Falta grana! Faça missões aleatórias para ganhar R$6!",
                               "Not enough R$! Complete random quests to earn R$6!"));
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            return;
        }
        cw.prog.reais -= (uint8_t)price;
        cw.prog.owned_pirate |= (1u << game);
        cw_rq_on_visit(cw.pos.room, CW_BUY);
        cw_check_achievements();
        cw_save();
        char msg[112];
        snprintf(msg, sizeof(msg), cw_lang("Comprou %s! Jogue na TV de casa!", "Bought %s! Play on your TV at home!"),
                 cw_lang(of->pt_bootleg, of->en_bootleg));
        show_toast(msg);
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
    }
}

static void cw_pirate_draw(const CuratorPalette *P) {
    int sunday = ((cw.day + cw.pack->start_day) % 7u) == 6u;
    cw_panel(P, 46, 52, 548, 376);

    /* Colorful 1996 Brazilian Sunday Market tarp banner! */
    fill_rect(g_fb, 60, 66, 520, 38, RGB565(32, 86, 152));
    fill_rect(g_fb, 60, 102, 520, 3, RGB565(252, 206, 68));
    draw_role_text(g_fb, 74, 73, 354,
                   cw_lang("Banca do Beto · Fitas de Domingo", "Beto's Stall · Sunday Bootleg Carts"),
                   RGB565(255, 236, 122), TYPE_ACTION);
    char wallet[48];
    snprintf(wallet, sizeof(wallet), "R$ %u · %s", (unsigned)cw.prog.reais, cw_weekday_short());
    draw_role_text(g_fb, 456, 75, 114, wallet, RGB565(142, 246, 168), TYPE_META);

    if (!sunday) {
        draw_role_wrapped_clean(
            g_fb, 74, 134, 492, 5,
            cw_lang("O Beto das Fitas só monta a banca de cartuchos paralelos aos DOMINGOS na frente do Mercado do Parque Piauí! Hoje a lona azul está dobrada.",
                    "Beto only sets up his bootleg cartridge table on SUNDAYS right in front of Parque Piauí Market! Today the blue tarp is packed away."),
            P->text, TYPE_BODY, 120, 260);
        draw_role_wrapped_clean(
            g_fb, 74, 248, 492, 3,
            cw_lang("Dica: Aperte A aqui para descansar e acordar no Domingo de feira às 09:30 (ou use R no Caderno para avançar dias)!",
                    "Tip: Press A here to jump straight to Sunday Market morning at 09:30 (or press R in Notebook to advance days)!"),
            P->focus, TYPE_BODY, 240, 340);
        int fx = draw_action_hint(g_fb, P, 70, 378, glyph_confirm(), cw_lang("Ir para Domingo 09:30", "Skip to Sunday 09:30"));
        draw_action_hint(g_fb, P, fx, 378, glyph_back(), cw_lang("Voltar", "Back"));
        return;
    }

    int price = cw_pirate_price();
    char sub[96];
    snprintf(sub, sizeof(sub),
             cw_lang("Frente do Mercado · Fita R$%d (Sua coleção: %d/24) · Testa na TVzinha!",
                     "Market Front · Cart R$%d (Owned: %d/24) · Test live on CRT!"),
             price, cw_popcount32(cw.prog.owned_pirate));
    draw_role_text(g_fb, 68, 112, 504, sub, P->text2, TYPE_META);

    for (int row = 0; row < 6; row++) {
        int slot = cw_pirate_slot_index(row);
        const CwPirateOffer *of = &cw_pirate_catalog[slot];
        int owned = (cw.prog.owned_pirate & (1u << of->game_idx)) != 0;
        int sel = (row == cw.pirate_idx);
        int ry = 134 + row * 36;
        uint16_t border = sel ? P->focus : (owned ? RGB565(82, 186, 112) : RGB565(56, 64, 82));
        uint16_t bg = sel ? P->raised : RGB565(28, 34, 46);
        fill_rect(g_fb, 66, ry, 508, 33, border);
        fill_rect(g_fb, 68, ry + 2, 504, 29, bg);

        /* Tiny colorful bootleg cartridge icon */
        uint16_t cart_c = (row & 1) ? RGB565(132, 138, 152) : RGB565(52, 58, 70);
        fill_rect(g_fb, 76, ry + 8, 18, 18, cart_c);
        fill_rect(g_fb, 79, ry + 11, 12, 9, owned ? RGB565(98, 224, 132) : RGB565(242, 186, 62));

        draw_role_text(g_fb, 104, ry + 3, 330, cw_lang(of->pt_bootleg, of->en_bootleg),
                       sel ? P->focus : (owned ? P->positive : P->text), TYPE_META);
        draw_role_text(g_fb, 104, ry + 17, 330, cw_lang(of->pt_pitch, of->en_pitch),
                       RGB565(152, 162, 180), TYPE_META);

        char tag[32];
        if (owned) snprintf(tag, sizeof(tag), "%s", cw_lang("Sua · Jogar", "Owned · Play"));
        else snprintf(tag, sizeof(tag), "R$ %d", price);
        draw_role_text(g_fb, 452, ry + 10, 112, tag,
                       owned ? P->positive : (sel ? RGB565(255, 224, 92) : P->text), TYPE_META);
    }

    int fx = draw_action_hint(g_fb, P, 66, 378, glyph_confirm(), cw_lang("Comprar/Jogar", "Buy/Play"));
    fx = draw_action_hint(g_fb, P, fx, 378, "Y", cw_lang("Testar na TV", "Test CRT"));
    fx = draw_action_hint(g_fb, P, fx, 378, "X", cw_lang("Pechinchar", "Haggle"));
    draw_action_hint(g_fb, P, fx, 378, glyph_back(), cw_lang("Sair", "Leave"));
}
