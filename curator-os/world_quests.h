/* Procedural Random Quests & 1996 Pocket Economy (R$) for Curator World CW05.
 * Persisted cleanly inside CwProgress (zero heap allocs, MIPS32r2 safe, V1/V2 save compatible). */

enum {
    CW_RQ_ERRAND  = 0,
    CW_RQ_CART    = 1,
    CW_RQ_MARKET  = 2,
    CW_RQ_TOUR    = 3,
    CW_RQ_RITUAL  = 4,
    CW_RQ_PIRATE  = 5,
    CW_RQ_CONCERT = 6,
    CW_RQ_SCHOOL  = 7,
    CW_RQ_CAR     = 8,
    CW_RQ_MAFUA   = 9
};

static uint32_t cw_rq_hash(uint32_t s) {
    s ^= s >> 16;
    s *= 0x7feb352du;
    s ^= s >> 15;
    s *= 0x846ca68bu;
    return s ^ (s >> 16);
}

static void cw_rq_ensure_init(void) {
    if (!cw.pack) return;
    if (cw.prog.reais == 0 && cw.prog.owned_pirate == 0 && cw.prog.rq_done == 0 && !cw.prog.rq_seed) {
        cw.prog.reais = 15; /* Starting 1996 weekend pocket money: R$ 15! */
    }
    if (!cw.prog.rq_seed) {
        cw.prog.rq_seed = 0x19960001u ^ (cw.day * 97u + 13u);
    }
}

static void cw_rq_roll(int manual) {
    if (!cw.pack) return;
    cw_rq_ensure_init();
    uint32_t h = cw_rq_hash(cw.prog.rq_seed + cw.day * 31u + cw.prog.rq_done * 131u + (manual ? (uint32_t)cw.anim_frame + 7u : 0u));
    cw.prog.rq_seed = h ? h : 0x19960007u;

    /* Authentic 1996 Teresina room pools (validated against room_count) */
    static const uint8_t errand_from[5] = {12, 13, 6, 23, 83};  /* Padaria, Farmacia, Mercado, Lanchonete, Pizzaria */
    static const uint8_t errand_to[6]   = {1, 87, 81, 85, 2, 16}; /* Vo Lia, Quintal Tio, CSU, Hospital, Rebobina, Escola */
    static const uint8_t locadoras[5]   = {2, 48, 26, 25, 82};  /* Rebobina, Mega Video, Galeria, Fliperama, CSU Video */
    static const uint8_t markets[5]     = {5, 6, 62, 104, 105}; /* Mercado PP, Mercado In, Central, Armazem, Ala Central, Boxes 16-Bit */
    static const uint8_t tours[13]      = {84, 67, 57, 42, 69, 72, 38, 76, 64, 79, 100, 101, 103}; /* + Caixa d'Agua, Clube 100, Fabrica Brahma */
    static const uint8_t rituals[6]     = {83, 87, 80, 60, 0, 102}; /* Pizzaria, Quintal Tio, Praca CSU, Paroquia, Faveira, Piscina Clube 100 */
    static const uint8_t concerts[3]    = {88, 89, 98};         /* Arena Shows, Clube dos Diarios, Camarim Arena */
    static const uint8_t schools[4]     = {16, 37, 90, 97};     /* Escola, Colegio SJ, Patio Escola, Quadra Futsal */
    static const uint8_t drives[5]      = {44, 66, 27, 94, 96}; /* Ponte Poty, Wall Ferraz, Frei Serafim, Picarra, Metro Dirceu */
    static const uint8_t mafuas[4]      = {95, 91, 92, 99};     /* Mercado Mafua, Troca-Troca, Zoobotanico, Beco Troca */

    int wd = (int)((cw.day + cw.pack->start_day) % 7u);
    int kind = (int)(h % 10u);
    if (wd == 6 && ((h >> 3) % 3u) == 0u) kind = CW_RQ_PIRATE;
    else if (wd < 5 && ((h >> 3) % 4u) == 0u) kind = CW_RQ_SCHOOL;

    uint8_t from = 0, to = 0;
    if (kind == CW_RQ_ERRAND) {
        from = errand_from[(h >> 4) % 5u];
        to   = errand_to[(h >> 8) % 6u];
    } else if (kind == CW_RQ_CART) {
        from = locadoras[(h >> 4) % 5u];
        to   = from;
    } else if (kind == CW_RQ_MARKET) {
        from = markets[(h >> 4) % 5u];
        to   = from;
    } else if (kind == CW_RQ_TOUR) {
        from = tours[(h >> 4) % 13u];
        to   = from;
    } else if (kind == CW_RQ_RITUAL) {
        from = rituals[(h >> 4) % 6u];
        to   = from;
    } else if (kind == CW_RQ_CONCERT) {
        from = concerts[(h >> 4) % 3u];
        to   = from;
    } else if (kind == CW_RQ_SCHOOL) {
        from = schools[(h >> 4) % 4u];
        to   = from;
    } else if (kind == CW_RQ_CAR) {
        from = drives[(h >> 4) % 5u];
        to   = from;
    } else if (kind == CW_RQ_MAFUA) {
        from = mafuas[(h >> 4) % 4u];
        to   = from;
    } else {
        from = 5;
        to   = 5;
    }
    if (from >= cw.pack->room_count) from = 0;
    if (to >= cw.pack->room_count) to = 0;
    if (kind==CW_RQ_TOUR && to == cw.pos.room) {
        from = tours[0]==cw.pos.room ? tours[1] : tours[0];
        to = from;
    }

    cw.prog.rq_kind  = (uint8_t)kind;
    cw.prog.rq_from  = from;
    cw.prog.rq_to    = to;
    cw.prog.rq_stage = (kind == CW_RQ_ERRAND) ? 1 : 2; /* 1=pickup, 2=deliver/visit */
    cw.prog.rq_game  = (uint8_t)((h >> 12) % CW_GAMES);
}

static uint8_t cw_rq_active_room(void) {
    if (!cw.pack) return 255;
    cw_rq_ensure_init();
    if (!cw.prog.rq_stage) cw_rq_roll(0);
    return cw.prog.rq_stage == 1 ? cw.prog.rq_from : cw.prog.rq_to;
}

static void cw_rq_describe(char *title, size_t tsz, char *hint, size_t hsz) {
    if (!cw.pack) { title[0] = hint[0] = 0; return; }
    cw_rq_ensure_init();
    if (!cw.prog.rq_stage) cw_rq_roll(0);

    const char *r_from = cw.prog.rq_from < cw.pack->room_count ? cw_label(&cw.pack->meta[cw.prog.rq_from].name) : "";
    const char *r_to   = cw.prog.rq_to   < cw.pack->room_count ? cw_label(&cw.pack->meta[cw.prog.rq_to].name)   : "";
    int kind = cw.prog.rq_kind;

    if (kind == CW_RQ_ERRAND) {
        snprintf(title, tsz, "%s", cw_lang("Entrega Rápida · +R$6", "Quick Delivery · +R$6"));
        if (cw.prog.rq_stage == 1)
            snprintf(hint, hsz, cw_lang("1/2 Fale com alguém em: %s", "1/2 Pick up parcel at: %s"), r_from);
        else
            snprintf(hint, hsz, cw_lang("2/2 Fale com alguém em: %s", "2/2 Deliver now to: %s"), r_to);
    } else if (kind == CW_RQ_CART) {
        snprintf(title, tsz, "%s", cw_lang("Caça à Fita 16-Bit · +R$6", "16-Bit Cartridge Hunt · +R$6"));
        snprintf(hint, hsz, cw_lang("Abra a prateleira em: %s", "Check stock at: %s"), r_to);
    } else if (kind == CW_RQ_MARKET) {
        snprintf(title, tsz, "%s", cw_lang("Pesquisa de preços · +R$6", "Market survey · +R$6"));
        snprintf(hint, hsz, cw_lang("Converse com alguém em: %s", "Talk to someone at: %s"), r_to);
    } else if (kind == CW_RQ_TOUR) {
        snprintf(title, tsz, "%s", cw_lang("Rolê por Teresina · +R$6", "Teresina Explorer · +R$6"));
        snprintf(hint, hsz, cw_lang("Visite: %s", "Visit: %s"), r_to);
    } else if (kind == CW_RQ_RITUAL) {
        snprintf(title, tsz, "%s", cw_lang("Tradição do Bairro · +R$6", "Local Tradition · +R$6"));
        snprintf(hint, hsz, cw_lang("Curta o movimento em: %s", "Join the crowd at: %s"), r_to);
    } else if (kind == CW_RQ_CONCERT) {
        snprintf(title, tsz, "%s", cw_lang("Show ao Vivo em Teresina · +R$6", "Live Teresina Concert · +R$6"));
        snprintf(hint, hsz, cw_lang("Curta o show das 20h em: %s", "Catch the 8PM show at: %s"), r_to);
    } else if (kind == CW_RQ_SCHOOL) {
        snprintf(title, tsz, "%s", cw_lang("Hora da Escola (Quiz) · +R$6", "School Time Quiz · +R$6"));
        snprintf(hint, hsz, cw_lang("Participe da aula em: %s", "Attend class at: %s"), r_to);
    } else if (kind == CW_RQ_CAR) {
        snprintf(title, tsz, "%s", cw_lang("Volta de Corsa 96 · +R$6", "96 Corsa Road Trip · +R$6"));
        snprintf(hint, hsz, cw_lang("Pegue o Corsa e cruze: %s", "Drive the Corsa across: %s"), r_to);
    } else if (kind == CW_RQ_MAFUA) {
        snprintf(title, tsz, "%s", cw_lang("Roteiro Cultural · +R$6", "Cultural Explorer · +R$6"));
        snprintf(hint, hsz, cw_lang("Explore novidades em: %s", "Explore highlights at: %s"), r_to);
    } else {
        snprintf(title, tsz, "%s", cw_lang("Feira de Fitas (Domingo) · +R$6", "Sunday Bootleg Stall · +R$6"));
        snprintf(hint, hsz, "%s", cw_lang("Compre uma fita do Beto no domingo.", "Buy a tape from Beto on Sunday."));
    }
}

/* Check & advance active Random Quest when arriving at a room or chatting with a neighbor! */
static void cw_rq_on_visit(int room, int event) {
    if (!cw.pack) return;
    cw_rq_ensure_init();
    if (!cw.prog.rq_stage) cw_rq_roll(0);
    static const uint8_t objective[] = {
        CW_TALK, CW_BROWSE, CW_TALK, CW_ARRIVE, CW_ARRIVE,
        CW_BUY, CW_CONCERT, CW_QUIZ, CW_ARRIVE, CW_ARRIVE
    };
    unsigned kind=cw.prog.rq_kind;
    if (kind>=sizeof(objective) || objective[kind]!=event) return;
    if (kind==CW_RQ_CAR && cw.riding!=2) return;
    if (kind==CW_RQ_PIRATE && (cw.day+cw.pack->start_day)%7u!=6u) return;

    if (cw.prog.rq_stage == 1 && room == cw.prog.rq_from) {
        cw.prog.rq_stage = 2;
        char msg[112];
        const char *dest = cw.prog.rq_to < cw.pack->room_count ? cw_label(&cw.pack->meta[cw.prog.rq_to].name) : "";
        snprintf(msg, sizeof(msg), cw_lang("Encomenda pega! Leve para: %s", "Parcel picked up! Take to: %s"), dest);
        show_toast(msg);
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }

    if (cw.prog.rq_stage == 2 && room == cw.prog.rq_to) {
        cw.prog.reais = cw.prog.reais>249 ? 255 : cw.prog.reais+6;
        if (cw.prog.rq_done < 65000) cw.prog.rq_done++;
        cw_rq_roll(0);
        char msg[112];
        snprintf(msg, sizeof(msg),
                 cw_lang("Missão concluída! +R$6 (Carteira: R$%u)", "Quest done! +R$6 (Wallet: R$%u)"),
                 (unsigned)cw.prog.reais);
        show_toast(msg);
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
    }
}
