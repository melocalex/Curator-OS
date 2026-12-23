/* Curator World CW05 — "A Crônica dos 20 Anos (1989–2008): EUA & Japão"
 * Complete Beginning-to-End 5-Act Story Campaign + 20 Real Playable Game Features (1989–2008)
 * + First-Person Console POV Cutscene Viewer (1989 GB, 1991 Mega Drive, 1997 PS1, 2001-2008 Modern)
 * + Grand Finale Interactive Museum Ceremony & True Ending.
 * Zero per-frame heap allocations. MIPS32r2 safe. Backward-compatible V4 save extension. */

enum { CW_ERAS = 20 };

typedef struct {
    uint16_t year;
    uint8_t  act;       /* 0..4 (Act I..V) */
    uint8_t  room;      /* Teresina room holding this Relic */
    uint8_t  console_id;/* 0=Game Boy 89, 1=Mega Drive 91, 2=PS1 97, 3=Modern 01-08 */
    const char *region; /* "JP", "US", "JP/US" */
    const char *game;
    const char *pow_pt, *pow_en;
    const char *story_pt, *story_en;
} CwEra;

static const CwEra cw_eras[CW_ERAS] = {
    /* ACT I — THE 16-BIT & HANDHELD DAWN (1989–1992 · JAPAN & USA -> TERESINA) */
    {1989, 0, 108, 0, "JP",    "Tetris (Game Boy)",
     "Combo Tetris: 4 relíquias no Ato = +R$15 e +250 XP!",
     "Tetris Line-Clear: 4 relics in an Act = +R$15 & +250 XP!",
     "1989 · Super Potato em Akihabara (Japão): o Game Boy com Tetris acende a Crônica de 20 anos até Teresina!",
     "1989 · Super Potato in Akihabara (Japan): Game Boy & Tetris spark the 20-year Chronicle all the way to Teresina!"},
    {1990, 0, 110, 0, "JP",    "Super Mario World (SNES)",
     "Warp Star: Viagem instantânea dentro do país em que você está!",
     "Warp Star: Fast-travel within the country you are in!",
     "1990 · Kyoto (Japão): onde cartas Hanafuda viraram o Super Famicom! O Eco do Encanador ativa a Warp Star!",
     "1990 · Kyoto (Japan): where Hanafuda cards evolved into Super Famicom! The Plumber Echo awakens Warp Star!"},
    {1991, 0, 107, 1, "JP/US", "Sonic the Hedgehog (Mega Drive)",
     "Spin-Dash: Correr/pedalar cria impulso em alta velocidade!",
     "Spin-Dash: Sprinting/biking triggers high-speed momentum!",
     "1991 · Akihabara (Tóquio): a Sega desafia a Nintendo em 16 bits! O Ouriço Veloz acelera Tóquio e o Parque Piauí!",
     "1991 · Akihabara (Tokyo): Sega challenges Nintendo in 16-bit! The Blue Speedster lights up Tokyo & Parque Piauí!"},
    {1992, 0,  80, 1, "US/BR", "Mortal Kombat (Chicago -> CSU)",
     "Missão 1 CSU: Cartucho Jogável em Teresina & Chicago!",
     "Mission 1 CSU: Playable Cartridge in Teresina & Chicago!",
     "1992 · De Chicago (EUA) direto para a Praça do CSU em Teresina! Téo e o Ninja de Gelo aguardam seu desafio!",
     "1992 · From Chicago (USA) straight to CSU Square in Teresina! Téo & the Frost Ninja await your challenge!"},

    /* ACT II — ARCADE, METROIDVANIA & 16-BIT RPG PEAK (1993–1996) */
    {1993, 1, 116, 1, "US",    "DOOM (id Software · EUA)",
     "Radar Secreto: Minimapa pulsa quando há Relíquias!",
     "Secret Radar: Minimap pulses emerald on relic hunts!",
     "1993 · Midway & id Lab em Chicago (EUA): o FPS 3D revoluciona o PC! O Radar Secreto desperta no seu minimapa!",
     "1993 · Midway & id Lab in Chicago (USA): 3D FPS changes PCs forever! Secret Radar awakens on your minimap!"},
    {1994, 1, 109, 1, "JP",    "Super Metroid (SNES · Japão)",
     "Visor Raio-X: Telemetria global indicando a próxima Relíquia!",
     "X-Ray Visor: Global HUD telemetry to your next Relic!",
     "1994 · Taito Game Center em Akihabara (Japão): a Caçadora Galáctica entrega o Visor Raio-X para cruzar o mapa!",
     "1994 · Taito Game Center in Akihabara (Japan): the Galactic Hunter grants the X-Ray Visor across all 3 nations!"},
    {1995, 1, 111, 1, "JP",    "Chrono Trigger (Square · Japão)",
     "Portal Epoch: Pule entre Manhã, Tarde, Pôr do Sol e Noite!",
     "Epoch Time-Gate: Jump Morning, Noon, Sunset & Night!",
     "1995 · Estúdio Kyoto (Japão): o time dos sonhos cria Chrono Trigger. O Viajante entrega o Portal Epoch!",
     "1995 · Kyoto Studio (Japan): Japan's dream team crafts Chrono Trigger. The Time Swordsman unlocks Epoch!"},
    {1996, 1, 104, 0, "JP/BR", "Pokémon & Mario 64 (1996)",
     "Teresina-Dex & Contador de Estrelas no HUD!",
     "Teresina-Dex & Star Counter on the HUD!",
     "1996 · Do Japão direto para o Mercado Público de Teresina em 1996! A ponte cultural de toda uma geração!",
     "1996 · Straight from Japan to Teresina's 1996 Public Market! The cultural bridge of an entire generation!"},

    /* ACT III — CINEMA, STEALTH & LIVING WORLDS (1997–2000) */
    {1997, 2, 112, 2, "JP",    "Final Fantasy VII (PS1 · Shibuya)",
     "Barra LIMIT BREAK: 100% + X = Turbo + R$10!",
     "LIMIT BREAK Bar: At 100% press X = Turbo + R$10!",
     "1997 · Shibuya Crossing (Tóquio): telões anunciam Final Fantasy VII no PlayStation! Sua Barra Limit desperta!",
     "1997 · Shibuya Crossing (Tokyo): giant screens launch Final Fantasy VII on PS1! Your Limit Gauge awakens!"},
    {1998, 2, 113, 2, "JP",    "Metal Gear Solid & Ocarina (JP)",
     "Codec de Dicas + Ocarina do Sol e da Chuva!",
     "Codec Radio Hints + Ocarina Sun/Storm Weather Song!",
     "1998 · Tower CD em Shibuya (Japão): o Espião da Caixa entrega o Codec e a Ocarina que controla o clima!",
     "1998 · Tower CD in Shibuya (Japan): the Box Spy hands over the Codec & Weather Ocarina!"},
    {1999, 2, 119, 2, "US/JP", "Tony Hawk & Shenmue (Califórnia)",
     "Combos de Manobra (X) + Máquina Gachapon (R$2)!",
     "Street Trick Combos (X) + Capsule Toy Machine (R$2)!",
     "1999 · Píer de Santa Monica (EUA): skate punk da Califórnia e cápsulas Gachapon vindas de Yokosuka no Japão!",
     "1999 · Santa Monica Pier (USA): California skate combos meet Yokosuka's Gachapon toy machines from Japan!"},
    {2000, 2, 120, 2, "US",    "The Sims & Deus Ex (Seattle · EUA)",
     "Barra de Humor: Lazer & Comida recarregam 100% Energia!",
     "Mood Meter: Food & Leisure refill Energy to 100%!",
     "2000 · Campus Seattle & Vale do Silício (EUA): simulação de vida e escolhas livres recarregam seu Humor!",
     "2000 · Seattle & Silicon Valley Campus (USA): life-sims & player choice charge your Mood to 100%!"},

    /* ACT IV — OPEN CITIES, LORE & RPG PROGRESSION (2001–2004) */
    {2001, 3, 117, 3, "US",    "GTA III & Halo: CE (LA E3 · EUA)",
     "Rádio no Corsa 96: Troque 4 estações ao dirigir (R)!",
     "96 Corsa Radio: Cycle 4 stations while driving (R)!",
     "2001 · E3 Plaza em Los Angeles (EUA): cidades abertas 3D e Halo explodem na feira! Seu Corsa 96 ganha 4 rádios!",
     "2001 · E3 Plaza in Los Angeles (USA): open 3D cities & Halo steal the show! Your 96 Corsa gains 4 FM stations!"},
    {2002, 3, 118, 3, "US/JP", "Metroid Prime & Kingdom Hearts",
     "Scanner de Lore + Ponte Criativa Japão & EUA!",
     "Lore Scanner + Japan & USA Creative Bridge!",
     "2002 · E3 Show Floor (Los Angeles): estúdios do Japão e dos EUA se unem em Metroid Prime e Kingdom Hearts!",
     "2002 · E3 Show Floor (Los Angeles): Japanese and American teams unite in Metroid Prime & Kingdom Hearts!"},
    {2003, 3, 115, 3, "US",    "KOTOR & Sands of Time (Chicago)",
     "Areias do Tempo (Voltar 1h) + Karma do Curador!",
     "Sands of Time (Rewind 1h) + Curator Karma Alignment!",
     "2003 · Chicago Arcade Blvd (EUA): RPGs de escolha e controle do tempo — volte 1 hora e encha Limit & Humor!",
     "2003 · Chicago Arcade Blvd (USA): choice RPGs & time rewind — rewind 1 hour and max Limit & Mood!"},
    {2004, 3,  38, 3, "US/BR", "GTA San Andreas & WoW (2004)",
     "Sistema RPG XP & Níveis (LVL 1..20) + Títulos!",
     "Full RPG XP & Leveling (LVL 1..20) + Rank Titles!",
     "2004 · Dos EUA direto para o Estádio Albertão em Teresina: cada missão e viagem sobe seu Nível RPG!",
     "2004 · From the USA to Albertão Stadium in Teresina: every quest, flight & step levels up your RPG Rank!"},

    /* ACT V — MODERN CLASSICS & GRAND FINALE (2005–2008) */
    {2005, 4, 106, 3, "JP",    "Shadow of the Colossus & RE4 (JP)",
     "Raio Solar de Bússola apontando a próxima Relíquia!",
     "Sunlight Compass Beam pointing to your next Relic!",
     "2005 · Aeroporto de Tóquio-Narita (Japão): um raio dourado guia sua jornada de volta entre continentes!",
     "2005 · Tokyo-Narita Airport (Japan): a golden sunlight beam guides your journey across continents!"},
    {2006, 4, 121, 3, "US/JP", "Oblivion & Wii Sports (Seattle)",
     "Descoberta de Locais (+25 XP em cada bairro/cidade nova)!",
     "Landmark Discovery (+25 XP every new district or city)!",
     "2006 · Estúdio Seattle (EUA): exploração livre mundial — cada novo local no Brasil, Japão ou EUA dá +25 XP!",
     "2006 · Seattle Dev Studio (USA): open global discovery — every new spot in Brazil, Japan or USA gives +25 XP!"},
    {2007, 4, 114, 3, "US/JP", "Portal & Mario Galaxy (EUA/JP)",
     "Portal Azul/Laranja: Marque um local e volte de todo o país!",
     "Blue/Orange Portal: Set an anchor & return within the country!",
     "2007 · Terminal Internacional EUA: a Piloto de Portais entrega o Portal Portátil unindo EUA, Japão e Piauí!",
     "2007 · USA International Terminal: the Portal Explorer gifts your Portal Beacon linking USA, Japan & Piauí!"},
    {2008, 4,  73, 3, "BR/US/JP", "Grande Final 1989–2008 (Museu)",
     "GRANDE FINAL: Cerimônia Brasil · Japão · EUA!",
     "GRAND FINALE: Brazil · Japan · USA Ceremony!",
     "2008 · Museu do Piauí (Teresina): volte com as memórias do Japão e dos EUA para celebrar o Grande Final!",
     "2008 · Piauí Museum (Teresina): return with Japan & USA's memories to celebrate the Grand Finale!"}
};

static const char *cw_hist_rank_title(int lvl) {
    if (lvl >= 18) return cw_lang("Lenda Suprema 89-08", "Supreme Legend 89-08");
    if (lvl >= 15) return cw_lang("Mestre Curador",      "Master Curator");
    if (lvl >= 12) return cw_lang("Viajante das Eras",   "Era Traveler");
    if (lvl >= 9)  return cw_lang("Guardião 16-Bit",     "16-Bit Guardian");
    if (lvl >= 6)  return cw_lang("Caçador de Fitas",    "Cartridge Hunter");
    if (lvl >= 3)  return cw_lang("Explorador do Piauí", "Piauí Explorer");
    return cw_lang("Calouro da Locadora", "Rental Rookie");
}

static int cw_hist_level(void) {
    int lvl = 1 + (int)(cw.hist.xp / 180u);
    return lvl > 20 ? 20 : lvl;
}

static int cw_hist_count(void) {
    return cw_popcount32(cw.hist.relics_mask & 0xFFFFFu);
}

static int cw_hist_has(int idx) {
    return (idx >= 0 && idx < CW_ERAS) && ((cw.hist.relics_mask & (1u << idx)) != 0);
}

static void cw_hist_ensure_init(void) {
    if (cw.hist.mood == 0 && cw.hist.xp == 0 && cw.hist.karma == 0 && cw.hist.portal_room == 0) {
        cw.hist.mood = 85;
        cw.hist.karma = 50;
        cw.hist.portal_room = CW_NOWHERE;
    }
}

static void cw_hist_add_xp(uint32_t amount, int charge_limit) {
    cw_hist_ensure_init();
    int old_lvl = cw_hist_level();
    cw.hist.xp += amount;
    if (charge_limit) {
        int lim = (int)cw.hist.limit + charge_limit;
        cw.hist.limit = (uint8_t)(lim > 100 ? 100 : lim);
    }
    int new_lvl = cw_hist_level();
    if (new_lvl > old_lvl) {
        char msg[96];
        snprintf(msg, sizeof(msg), cw_lang("LEVEL UP! Nível %d · %s!", "LEVEL UP! Level %d · %s!"),
                 new_lvl, cw_hist_rank_title(new_lvl));
        show_toast(msg);
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
    }
}

/* Open a streamed 400x300 RGB565 First-Person Console POV Shot (0=GB89, 1=MD91, 2=PS1-97, 3=Modern01-08) */
static void cw_hist_open_console_shot(int console_id) {
    if (!cw.pack || console_id < 0 || console_id > 3) return;
    if (!cw_show_shots(cw.pack->hist_off, cw.pack->hist_crc)) {
        show_toast(cw_lang("Cena de console indisponível neste pack", "Console shot unavailable in pack"));
        return;
    }
    cw.hist_shot = console_id + 1; /* 1..4 */
    cw.hist_shot_ticks = 0;
    curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
}

static void cw_hist_close_console_shot(void) {
    cw.hist_shot = 0;
    cw_hide_shots();
}

/* Unlock a 1989-2008 Relic, check Tetris 4-in-a-row Act bonus, and update Act progress! */
static int cw_hist_unlock_era(int idx, int show_banner) {
    if (idx < 0 || idx >= CW_ERAS) return 0;
    cw_hist_ensure_init();
    if (cw_hist_has(idx)) return 0;
    cw.hist.relics_mask |= (1u << idx);
    cw_hist_add_xp(120, 25);
    /* Update highest reached Act (0..5) */
    int cnt = cw_hist_count();
    int act_done = 0;
    for (int a = 0; a < 5; a++) {
        uint32_t amask = 0xFu << (a * 4);
        if ((cw.hist.relics_mask & amask) == amask) act_done++;
    }
    if (act_done > (int)cw.hist.act) cw.hist.act = (uint8_t)act_done;

    /* 1989 Tetris Feature: completing all 4 relics in this Era's Act triggers a TETRIS Line-Clear Bonus! */
    int a = cw_eras[idx].act;
    uint32_t amask = 0xFu << (a * 4);
    int tetris_clear = ((cw.hist.relics_mask & amask) == amask);
    if (tetris_clear) {
        cw_rq_ensure_init();
        if (cw.prog.reais <= 240) cw.prog.reais += 15;
        cw_hist_add_xp(250, 40);
    }
    if (cw.hist.karma < 98) cw.hist.karma += 2;
    cw_save();
    if (show_banner) {
        char msg[112];
        if (tetris_clear) {
            snprintf(msg, sizeof(msg), cw_lang("TETRIS! Ato %d completo! %u %s (+R$15 · %d/20)",
                                               "TETRIS! Act %d cleared! %u %s (+R$15 · %d/20)"),
                     a + 1, cw_eras[idx].year, cw_eras[idx].game, cnt);
        } else {
            snprintf(msg, sizeof(msg), cw_lang("Relíquia %u [%s] · %s (%d/20)!",
                                               "Relic %u [%s] · %s (%d/20)!"),
                     cw_eras[idx].year, cw_eras[idx].region, cw_eras[idx].game, cnt);
        }
        show_toast(msg);
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
    }
    return 1;
}

/* Next uncollected 1989-2008 Relic index (0..19, or -1 if all 20 collected!) */
static int cw_hist_next_relic(void) {
    for (int i = 0; i < CW_ERAS; i++) {
        if (!cw_hist_has(i)) return i;
    }
    return -1;
}

/* Called whenever the player enters a room! Handles 2006 Oblivion Discovery, 2000 Sims Mood, & Relic Recovery! */
static void cw_hist_on_enter_room(int room, int newly_visited) {
    cw_hist_ensure_init();
    /* 2000 The Sims Feature: visiting food/leisure hubs refreshes Mood/Energy to 100%! */
    if (room == 83 || room == 87 || room == 102 || room == 104 || room == 12 || room == 28 || room == 23) {
        cw.hist.mood = 100;
    } else if (cw.hist.mood > 25) {
        cw.hist.mood -= 1;
    }

    /* Check if this room holds an uncollected 1989-2008 Relic (except 1992 MK which unlocks via Téo!) */
    int unlocked_any = 0;
    for (int i = 0; i < CW_ERAS; i++) {
        if (i == 3) continue; /* 1992 Mortal Kombat unlocks when meeting Téo at Praça do CSU! */
        if (cw_eras[i].room == room && !cw_hist_has(i)) {
            unlocked_any = cw_hist_unlock_era(i, 1);
            break;
        }
    }
    /* 2006 Oblivion Feature: First-time Landmark Discovery XP burst! */
    if (newly_visited && !unlocked_any && cw.pack && room > 0 && room < cw.pack->room_count) {
        cw_hist_add_xp(25, 8);
        char msg[96];
        snprintf(msg, sizeof(msg), cw_lang("* Descoberto: %s (+25 XP)", "* Discovered: %s (+25 XP)"),
                 cw_label(&cw.pack->meta[room].name));
        show_toast(msg);
    }
}

/* Overworld X-button powers: 1997 FF7 Limit Break, 1999 THPS Street Tricks, 2001 GTA Corsa Radio! */
static int cw_hist_try_overworld_action(void) {
    cw_hist_ensure_init();
    /* 1997 Final Fantasy VII LIMIT BREAK at 100%! */
    if (cw_hist_has(8) && cw.hist.limit >= 100) {
        cw.hist.limit = 0;
        cw.hist_turbo = 360; /* 6 seconds of blazing turbo aura */
        cw_rq_ensure_init();
        if (cw.prog.reais <= 245) cw.prog.reais += 10;
        cw_hist_add_xp(80, 0);
        cw_save();
        show_toast(cw_lang("LIMIT BREAK! Brisa de Teresina! +R$10 · Turbo 1997!",
                           "LIMIT BREAK! Teresina Gale! +R$10 · 1997 Turbo!"));
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        return 1;
    }
    /* 1999 Tony Hawk Street Trick Combo when biking or at parks! */
    if (cw_hist_has(10) && (cw.riding == 1 || cw.pos.room == 67 || cw.pos.room == 80 || cw.pos.room == 0)) {
        static const char *tricks[4] = {"Ollie!", "Kickflip!", "360 Shuvit!", "Heelflip 99!"};
        int t = cw.hist.tricks % 4;
        if (cw.hist.tricks < 65000) cw.hist.tricks++;
        cw_hist_add_xp(15, 10);
        char msg[84];
        snprintf(msg, sizeof(msg), cw_lang("Combo %ux · %s (+15 XP)", "Combo %ux · %s (+15 XP)"),
                 (unsigned)((cw.hist.tricks % 9) + 1), tricks[t]);
        show_toast(msg);
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        return 1;
    }
    return 0;
}

/* Cycle 2001 GTA III Corsa 96 Car Radio Stations! */
static void cw_hist_cycle_radio(void) {
    static const char *st_pt[4] = {
        "Rádio 96.1 · FM Teresina 1996",
        "Rádio 99.5 · Forró & Baião PI",
        "Rádio 102.3 · Arcade Synth 90s",
        "Rádio 105.7 · Clássicos 16-Bit"
    };
    static const char *st_en[4] = {
        "Radio 96.1 · Teresina FM 1996",
        "Radio 99.5 · Piauí Forró Hits",
        "Radio 102.3 · 90s Arcade Synth",
        "Radio 105.7 · 16-Bit Classics"
    };
    cw.hist.radio_station = (cw.hist.radio_station + 1) & 3;
    show_toast(cw_lang(st_pt[cw.hist.radio_station], st_en[cw.hist.radio_station]));
    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
}

/* Activate the selected 1989–2008 Relic's signature mechanic inside Notebook Tab 4 (História 89-08)! */
static void cw_hist_activate_selected(void) {
    cw_hist_ensure_init();
    int idx = cw.hist_idx;
    if (idx < 0 || idx >= CW_ERAS) return;
    const CwEra *e = &cw_eras[idx];

    /* If standing in the relic's room right now, recover it! */
    if (!cw_hist_has(idx) && cw.pos.room == e->room) {
        cw_hist_unlock_era(idx, 1);
        return;
    }
    if (!cw_hist_has(idx)) {
        /* 1998 Codec Hint: tell player exact Teresina location for this Relic! */
        char msg[108];
        const char *rname = (e->room < cw.pack->room_count) ? cw_label(&cw.pack->meta[e->room].name) : "Teresina";
        snprintf(msg, sizeof(msg), cw_lang("Codec %u: Procure em %s!", "Codec %u: Search at %s!"),
                 e->year, rname);
        show_toast(msg);
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }

    /* Specific iconic active powers per landmark year! */
    if (idx == 5) { /* 1994 Super Metroid X-Ray Visor */
        cw.hist.xray_on ^= 1;
        show_toast(cw.hist.xray_on ? cw_lang("Visor Raio-X 1994 ATIVADO!", "1994 X-Ray Visor ENABLED!")
                                   : cw_lang("Visor Raio-X desligado", "X-Ray Visor OFF"));
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        return;
    }
    if (idx == 6) { /* 1995 Chrono Trigger Epoch Time-Gate */
        static const int hrs[4] = {9, 14, 17, 20};
        int cur_h = cw.minute / 60;
        int next_h = hrs[0];
        for (int k = 0; k < 4; k++) if (hrs[k] > cur_h) { next_h = hrs[k]; break; }
        cw.minute = next_h * 60 + (next_h == 17 ? 30 : 0);
        cw.tick = 0;
        cw_dispatch_offers();
        show_toast(cw_lang("Portal Epoch 1995: Tempo saltou para novo horário!", "1995 Epoch Gate: Jumped to new time of day!"));
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        return;
    }
    if (idx == 9) { /* 1998 Ocarina of Time Weather Song */
        cw.hist.weather_override = (cw.hist.weather_override + 1) % 3;
        show_toast(cw.hist.weather_override == 1 ? cw_lang("Ocarina 1998: Canção do Sol (Céu Limpo!)", "1998 Ocarina: Sun's Song (Clear Sky!)")
                 : cw.hist.weather_override == 2 ? cw_lang("Ocarina 1998: Canção das Tempestades (Chuva!)", "1998 Ocarina: Song of Storms (Rain!)")
                 : cw_lang("Ocarina 1998: Clima natural de Teresina", "1998 Ocarina: Natural Teresina weather"));
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        return;
    }
    if (idx == 10) { /* 1999 Shenmue Gachapon Capsule Toy Machine (R$2) */
        cw_rq_ensure_init();
        if (cw.prog.reais < 2) {
            show_toast(cw_lang("Precisa de R$2 para a Máquina Gachapon 1999!", "Need R$2 for 1999 Gachapon Machine!"));
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            return;
        }
        cw.prog.reais -= 2;
        uint32_t bit = (cw.anim_frame + cw.hist.xp + cw.day * 7u) % 16u;
        cw.hist.capsules |= (uint16_t)(1u << bit);
        cw_hist_add_xp(30, 10);
        cw_save();
        char msg[96];
        snprintf(msg, sizeof(msg), cw_lang("Gachapon 1999! Miniatura #%u coletada (%d/16)!",
                                           "1999 Gachapon! Capsule Toy #%u (%d/16)!"),
                 (unsigned)(bit + 1), cw_popcount32(cw.hist.capsules));
        show_toast(msg);
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        return;
    }
    if (idx == 14) { /* 2003 Sands of Time Rewind */
        cw.minute = (cw.minute + 1380) % 1440;
        cw.hist.mood = 100;
        cw.hist.limit = 100;
        show_toast(cw_lang("Areias do Tempo 2003: -1h · Energia e Limit 100%!",
                           "2003 Sands of Time: -1h · Mood & Limit 100%!"));
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        return;
    }
    if (idx == 18) { /* 2007 Portal Blue/Orange Beacon */
        /* Only the plane crosses the sea: a portal left in another country is given up for a new one here. */
        if (cw.hist.portal_room >= cw.pack->room_count || cw.hist.portal_room == cw.pos.room || cw_region_of(cw.hist.portal_room) != cw_region()) {
            if (cw_map()->indoor) {
                show_toast(cw_lang("Saia para a rua para abrir o Portal Azul!", "Step outdoors to place Blue Portal!"));
                return;
            }
            cw.hist.portal_room = cw.pos.room;
            cw.hist.portal_x = cw.pos.x;
            cw.hist.portal_y = cw.pos.y;
            cw_save();
            show_toast(cw_lang("Portal Azul 2007 marcado aqui! Use novamente de longe para voltar!",
                               "2007 Blue Portal placed here! Activate from afar to warp back!"));
            curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        } else if (cw.hist.portal_room < cw.pack->room_count &&
                   cw_floor_static(cw.hist.portal_room, cw.hist.portal_x, cw.hist.portal_y)) {
            if (!cw_land(cw.hist.portal_room, cw.hist.portal_x, cw.hist.portal_y)) return;
            cw.pos.room = cw.hist.portal_room;
            cw.pos.x = cw.hist.portal_x;
            cw.pos.y = cw.hist.portal_y;
            cw.book = 0;
            cw_save();
            show_toast(cw_lang("Portal Laranja -> Azul! Teleporte 2007 concluído!",
                               "Orange -> Blue Portal! 2007 Warp complete!"));
            curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        }
        return;
    }
    if (idx == 19) { /* 2008 Grand Finale Ceremony! */
        cw.book = 0;
        cw.hist_finale = 1;
        cw.hist.finale_seen = 1;
        cw_save();
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        return;
    }
    /* 1990 Warp Star / Default: Open this Era's First-Person Console Shot OR Warp directly to its room! */
    if (cw_hist_has(1) && e->room < cw.pack->room_count && e->room != cw.pos.room && cw_region_of(e->room) != cw_region())
        show_toast(cw_lang("A Warp Star não cruza o mar: para lá, só de avião!", "The Warp Star can't cross the sea: only the plane can!"));
    else if (cw_hist_has(1) && e->room < cw.pack->room_count && e->room != cw.pos.room) {
        /* Find first walkable tile in target room */
        CwMap tmp;
        if (cw_read_map_only(e->room, &tmp)) {
            int tx = 9, ty = 11, found = 0;
            if (tmp.floor[ty][tx]) found = 1;
            for (int y = 6; y < tmp.rows && !found; y++)
                for (int x = 2; x < tmp.cols - 2 && !found; x++)
                    if (tmp.floor[y][x] == 1) { tx = x; ty = y; found = 1; }
            if (found) {
                if (!cw_land(e->room, tx, ty)) return;
                cw.pos.room = e->room;
                cw.pos.x = (uint8_t)tx;
                cw.pos.y = (uint8_t)ty;
                cw.book = 0;
                cw.riding = 0;
                cw_save();
                show_toast(cw_lang("Warp Star 1990! Viagem estelar concluída!", "1990 Warp Star! Fast-travel complete!"));
                curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
                return;
            }
        }
    }
    cw.book = 0;
    cw_hist_open_console_shot(e->console_id);
}

/* Draw Notebook Tab 4: "História 89-08" Interactive 20-Year US & Japan Chronicle! */
static void cw_book_history(const CuratorPalette *P) {
    cw_hist_ensure_init();
    int idx = cw.hist_idx;
    if (idx < 0 || idx >= CW_ERAS) idx = 0;
    const CwEra *e = &cw_eras[idx];
    int unlocked = cw_hist_has(idx);
    int cnt = cw_hist_count();
    int lvl = cw_hist_level();

    /* Top RPG Status Strip (Level, Relics, Mood, Limit, Karma, Capsules) */
    char top[112];
    snprintf(top, sizeof(top), cw_lang("LVL %d %s · Relíquias %d/20 · Humor %u%% · Limit %u%%",
                                       "LVL %d %s · Relics %d/20 · Mood %u%% · Limit %u%%"),
             lvl, cw_hist_rank_title(lvl), cnt, (unsigned)cw.hist.mood, (unsigned)cw.hist.limit);
    draw_role_text(g_fb, 66, 112, 508, top, P->focus, TYPE_META);

    /* 20-Year Timeline Bar (1989..2008) color-coded by Act I..V! */
    static const uint16_t act_col[5] = {
        RGB565(72, 168, 232),  /* Act I: 89-92 Dawn */
        RGB565(92, 206, 124),  /* Act II: 93-96 16-Bit Peak */
        RGB565(242, 174, 76),  /* Act III: 97-00 Cinema/3D */
        RGB565(222, 102, 134), /* Act IV: 01-04 Open Worlds */
        RGB565(192, 134, 248)  /* Act V: 05-08 Modern Classics */
    };
    for (int i = 0; i < CW_ERAS; i++) {
        int bx = 66 + i * 25;
        int sel = (i == idx);
        int has = cw_hist_has(i);
        uint16_t c = has ? act_col[cw_eras[i].act] : RGB565(42, 48, 62);
        fill_rect(g_fb, bx, sel ? 132 : 136, 22, sel ? 20 : 14, sel ? P->focus : c);
        if (sel) fill_rect(g_fb, bx + 2, 134, 18, 16, has ? c : RGB565(58, 66, 86));
        char yr[4];
        snprintf(yr, sizeof(yr), "%02u", cw_eras[i].year % 100u);
        draw_role_text(g_fb, bx + 2, sel ? 135 : 136, 20, yr, sel ? RGB565(18, 20, 28) : (has ? RGB565(18, 22, 28) : P->text2), TYPE_META);
    }

    /* Active Year Chronicle Dossier Card */
    fill_rect(g_fb, 66, 158, 508, 196, unlocked ? act_col[e->act] : RGB565(64, 72, 92));
    fill_rect(g_fb, 68, 160, 504, 192, RGB565(24, 30, 44));

    char hdr[96];
    snprintf(hdr, sizeof(hdr), "%u [%s] · Ato %d · %s",
             e->year, e->region, e->act + 1, e->game);
    draw_role_text(g_fb, 78, 166, 484, hdr, unlocked ? P->focus : P->text, TYPE_ACTION);

    const char *rname = (e->room < cw.pack->room_count) ? cw_label(&cw.pack->meta[e->room].name) : "Teresina";
    char loc[96];
    snprintf(loc, sizeof(loc), cw_lang("Local em Teresina: %s · %s", "Teresina Location: %s · %s"),
             rname, unlocked ? cw_lang("DESBLOQUEADO", "UNLOCKED") : cw_lang("BUSCAR NO MAPA", "FIND ON MAP"));
    draw_role_text(g_fb, 78, 192, 484, loc, unlocked ? P->positive : RGB565(252, 196, 86), TYPE_META);

    /* Feature Box */
    fill_rect(g_fb, 76, 212, 488, 38, RGB565(34, 44, 62));
    draw_role_text(g_fb, 84, 214, 472, cw_lang("Poder da Era:", "Era Mechanic:"), P->accent, TYPE_META);
    draw_role_text(g_fb, 84, 231, 472, cw_lang(e->pow_pt, e->pow_en), RGB565(255, 234, 126), TYPE_META);

    /* Story Piece */
    draw_role_wrapped_clean(g_fb, 78, 256, 484, 3, cw_lang(e->story_pt, e->story_en), P->text, TYPE_META, 252, 326);

    /* Action Legend */
    draw_role_text(g_fb, 78, 326, 484,
                   cw_lang("<> Ano · A: Usar Poder · R: Estojo 20 Insígnias · L: Console 1ªP",
                           "<> Year · A: Use Power · R: 20-Badge Case · L: 1stP Console"),
                   P->text2, TYPE_META);
}

/* Full-Screen First-Person Console POV Shot Viewer (1989 GB, 1991 Mega Drive, 1997 PS1, 2001-2008 Modern!) */
static void cw_hist_draw_console_shot(const CuratorPalette *P) {
    int slot = cw.hist_shot - 1;
    if (slot < 0 || slot > 3) { cw_hist_close_console_shot(); return; }
    const uint16_t *frame = cw.shots + slot * 400 * 300;
    for (int y = 0; y < C_H; y++) {
        const uint16_t *row = frame + (y * 5 / 8) * 400;
        for (int x = 0; x < C_W; x++) g_fb[y * C_W + x] = row[x * 5 / 8];
    }
    static const struct { const char *t_pt, *t_en, *d_pt, *d_en; } caps[4] = {
        {"1989 · GAME BOY (JAPÃO)", "1989 · GAME BOY (JAPAN)",
         "Encaixar Tetris na tela verde portátil mudou o mundo inteiro — do Japão direto pro recreio em Teresina!",
         "Snapping Tetris into the green dot-matrix screen changed gaming forever — from Japan to Teresina!"},
        {"1991 · MEGA DRIVE / GENESIS (JAPÃO & EUA)", "1991 · MEGA DRIVE / GENESIS (JAPAN & USA)",
         "16-BIT em alta velocidade! A rivalidade Sega vs Nintendo incendiou as locadoras do Brasil nos anos 90!",
         "16-BIT Blast Processing! Sega vs Nintendo lit up video rental shops across Brazil in the 90s!"},
        {"1997 · PLAYSTATION 1 (JAPÃO & MUNDO)", "1997 · PLAYSTATION 1 (JAPAN & WORLD)",
         "A era do CD-ROM! Final Fantasy VII, Metal Gear Solid e mundos cinematográficos nas TVs de tubo!",
         "The CD-ROM revolution! Final Fantasy VII, Metal Gear Solid, and cinematic worlds on CRT TVs!"},
        {"2001–2008 · A ERA MODERNA (EUA & JAPÃO)", "2001–2008 · THE MODERN ERA (USA & JAPAN)",
         "Cidades abertas, portais, RPGs colossais e a ponte eterna entre o cartucho de 1989 e o futuro!",
         "Open cities, portals, colossal RPGs, and the timeless bridge from 1989 cartridges to the future!"}
    };
    cw_panel(P, 26, 356, 588, 110);
    draw_role_text(g_fb, 42, 368, 556, cw_lang(caps[slot].t_pt, caps[slot].t_en), P->focus, TYPE_ACTION);
    draw_role_wrapped_clean(g_fb, 42, 396, 556, 2, cw_lang(caps[slot].d_pt, caps[slot].d_en), P->text, TYPE_META, 390, 434);
    draw_action_hint(g_fb, P, 42, 434, glyph_confirm(), cw_lang("Próximo Console · B: Voltar", "Next Console · B: Return"));
}

/* Full-Screen 1989–2008 Grand Finale Ceremony & True Ending Epilogue! */
static void cw_hist_draw_finale(const CuratorPalette *P) {
    /* Deep starry indigo gradient */
    for (int y = 0; y < C_H; y++) {
        int r = 12 + y / 28, g = 16 + y / 24, b = 38 + y / 12;
        fill_rect(g_fb, 0, y, C_W, 1, RGB565(r, g, b));
    }
    /* Twinkling golden stars */
    for (int i = 0; i < 40; i++) {
        int sx = (i * 197 + 31) % (C_W - 8) + 4;
        int sy = (i * 73 + 17) % (C_H - 8) + 4;
        if (((cw.anim_frame / 8 + i) & 7) < 5)
            fill_rect(g_fb, sx, sy, 2, 2, RGB565(255, 232, 134));
    }
    cw_panel(P, 38, 32, 564, 416);
    draw_role_text(g_fb, 58, 50, 524,
                   cw_lang("GRANDE FINAL · A CRÔNICA DOS 20 ANOS (1989–2008)",
                           "GRAND FINALE · THE 20-YEAR CHRONICLE (1989–2008)"),
                   RGB565(255, 224, 96), TYPE_SECTION);
    draw_role_text(g_fb, 58, 86, 524,
                   cw_lang("EUA & Japão — Da Locadora do Parque Piauí ao Museu da Memória",
                           "USA & Japan — From Parque Piauí Rental Shop to the Museum of Memory"),
                   P->accent, TYPE_ACTION);
    draw_role_wrapped_clean(g_fb, 58, 122, 524, 6,
        cw_lang("De um cartucho de Tetris no Game Boy (1989) e Mortal Kombat na Praça do CSU (1992), "
                "passando por Super Metroid, Chrono Trigger, Final Fantasy VII, Metal Gear Solid, "
                "Tony Hawk, GTA, Shadow of the Colossus e Portal até 2008 — você salvou o Apagão da Memória "
                "e conectou EUA, Japão e Teresina para sempre! O Museu do Piauí celebra você como Guardião Supremo!",
                "From a Game Boy Tetris cart (1989) and Mortal Kombat at CSU Square (1992), through "
                "Super Metroid, Chrono Trigger, Final Fantasy VII, Metal Gear Solid, Tony Hawk, GTA, "
                "Shadow of the Colossus, and Portal up to 2008 — you stopped the Memory Wipe and linked "
                "USA, Japan, and Teresina forever! Piauí Museum honors you as Supreme Guardian!"),
        P->text, TYPE_META, 116, 282);

    char stat[128];
    snprintf(stat, sizeof(stat),
             cw_lang("Nível %d (%s) · Relíquias: %d/20 · Locais: %d/%d · R$%u · Cápsulas: %d/16",
                     "Level %d (%s) · Relics: %d/20 · Places: %d/%d · R$%u · Capsules: %d/16"),
             cw_hist_level(), cw_hist_rank_title(cw_hist_level()), cw_hist_count(),
             cw_visited_count(), cw.pack ? cw_places() : 106,
             (unsigned)cw.prog.reais, cw_popcount32(cw.hist.capsules));
    fill_rect(g_fb, 58, 286, 524, 34, RGB565(32, 48, 66));
    draw_role_text(g_fb, 68, 294, 504, stat, RGB565(132, 236, 168), TYPE_META);

    draw_role_text(g_fb, 58, 336, 524,
                   cw_lang("Modo Novo Jogo+ Liberado: Explore Teresina com todos os 20 poderes ativos!",
                           "New Game+ Unlocked: Explore Teresina with all 20 historical powers active!"),
                   P->focus, TYPE_META);
    draw_action_hint(g_fb, P, 58, 386, glyph_confirm(), cw_lang("Voltar ao Mundo Livre · L: Ver Consoles 1ª Pessoa",
                                                                "Return to Open World · L: Watch 1st-Person Consoles"));
}

    /* Compact Overworld RPG Strip (Evolution Era, 20 Badges, R$, FF7 Limit Bar, X-Ray Telemetry!) */
    static int cw_hist_draw_hud_strip(const CuratorPalette *P) {
        cw_hist_ensure_init();
        int bcnt = cw_badge_count();
        int evo = cw_badge_evolution_stage();
        char strip[64];
        snprintf(strip, sizeof(strip), "E%d   %d/20 · R$%u", evo, bcnt, (unsigned)cw.prog.reais);
        int w = typo_measure(TYPE_META, strip) + 56;
        cw_panel(P, 12, 10, w, 30);
        draw_role_text(g_fb, 20, 16, w - 48, strip, P->focus, TYPE_META);
        /* Crisp 5x5 golden pixel badge gem between Era and Badge count! */
        {
            char ebuf[12];
            snprintf(ebuf, sizeof(ebuf), "E%d", evo);
            int sx = 20 + typo_measure(TYPE_META, ebuf) + 6;
            int sy = 21;
            uint16_t gold = RGB565(255, 222, 74);
            fill_rect(g_fb, sx + 2, sy,     1, 5, gold);
            fill_rect(g_fb, sx,     sy + 2, 5, 1, gold);
            fill_rect(g_fb, sx + 1, sy + 1, 3, 3, gold);
        }
        /* Mini 1997 FF7 Limit Break bar inside the pill */
        int bx = 12 + w - 40;
        fill_rect(g_fb, bx, 21, 30, 7, RGB565(24, 28, 40));
        int fill = (cw.hist.limit * 28) / 100;
        uint16_t lc = cw.hist.limit >= 100 ? RGB565(255, 214, 72) : RGB565(84, 196, 242);
        if (fill > 0) fill_rect(g_fb, bx + 1, 22, fill, 5, lc);

        /* 1994 Super Metroid X-Ray Visor / 2005 Colossus Golden Guide Banner! */
        if (cw.hist.xray_on || cw_hist_has(16)) {
            int nxt = cw_hist_next_relic();
            if (nxt >= 0 && cw.pack && cw_eras[nxt].room < cw.pack->room_count) {
                char guide[96];
                unsigned land = cw_region_of(cw_eras[nxt].room);
                if (land == cw_region())
                    snprintf(guide, sizeof(guide), cw_lang("Próxima relíquia: %s", "Next relic: %s"),
                             cw_label(&cw.pack->meta[cw_eras[nxt].room].name));
                else  /* A place abroad on this line reads as where we are. */
                    snprintf(guide, sizeof(guide), "%s", land == 1 ? cw_lang("Próxima relíquia: voe ao Japão", "Next relic: fly to Japan") :
                             land == 2 ? cw_lang("Próxima relíquia: voe aos EUA", "Next relic: fly to the USA") :
                             cw_lang("Próxima relíquia: volte ao Brasil", "Next relic: fly back to Brazil"));
                int gw = typo_measure(TYPE_META, guide) + 20;
                if (gw > 320) gw = 320;
                cw_blend_rect(12, 68, gw, 20, RGB565(18, 28, 40), 185);
                draw_role_text(g_fb, 18, 71, gw - 10, guide, RGB565(255, 224, 102), TYPE_META);
            }
        }
        return 12 + w;
    }
