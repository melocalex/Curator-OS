/* Multiple specialty Teresina locadoras share the rental bag!
 * - loja (2): Rebobina (Parque Piauí SNES/classic collection)
 * - fliperama (25): Fliperama Centro (Arcade & Fighting)
 * - galeria (26): Galeria 16-Bit (RPGs, Adventure & Rares)
 * - locadora_promorar (48): Mega Vídeo Sul (Sega 16-bit & Action)
 * - locadora_csu (82): Vídeo Clube CSU (Sports, Racing & Co-op) */
static void cw_panel(const CuratorPalette *, int,int,int,int);
static int cw_is_rental_shop(int room) {
    return room == cw.pack->rental.owner || room == 25 || room == 26 || room == 48 || room == 82;
}
static const char *cw_rental_shop_name(void) {
    if (cw.pos.room == 48) return cw_lang("Mega Vídeo · Sega & Ação", "Mega Vídeo · Sega & Action");
    if (cw.pos.room == 26) return cw_lang("Galeria 16-Bit · RPGs & Raros", "16-Bit Gallery · RPGs & Rares");
    if (cw.pos.room == 25) return cw_lang("Fliperama · Arcade & Luta", "Arcade · Fighters & Classics");
    if (cw.pos.room == 82) return cw_lang("Vídeo Clube CSU · Coop & Esporte", "CSU Video Club · Sports & Co-op");
    return cw_lang("Rebobina", "Rebobina");
}
static int cw_bag_count(void) {
    int n=0;
    for(int i=0;i<CW_GAMES;i++) n+=cw.bag.due[i]!=0;
    return n;
}
static int cw_shelf_game(int index) {
    static const uint8_t shelf_mega[6]   = {21, 1, 15, 11, 20, 10};
    static const uint8_t shelf_rpg[6]    = {9, 16, 19, 17, 13, 18};
    static const uint8_t shelf_arcade[6] = {14, 22, 8, 23, 1, 10};
    static const uint8_t shelf_csu[8]    = {3, 7, 6, 0, 2, 5, 12, 4};
    if (cw.rental == 8) {
        int n = 0;
        int shop = cw_is_rental_shop(cw.pos.room);
        for (int g = 0; g < CW_GAMES; g++) {
            int rented = cw.bag.due[g] != 0;
            int pirate = !shop && ((cw.prog.owned_pirate & (1u << g)) != 0);
            if (!rented && !pirate) continue;
            if (shop && cw.social.owner[g] != cw.pos.room) continue;
            if (n++ == index) return g;
        }
        return -1;
    }
    const uint8_t *list = cw.pack->rental.games;
    int len = cw.pack->rental.count;
    if (cw.pos.room == 48) { list = shelf_mega; len = 6; }
    else if (cw.pos.room == 26) { list = shelf_rpg; len = 6; }
    else if (cw.pos.room == 25) { list = shelf_arcade; len = 6; }
    else if (cw.pos.room == 82) { list = shelf_csu; len = 8; }
    int n = 0;
    for (int i = 0; i < len; i++) {
        unsigned game = list[i];
        if (game < CW_GAMES && !cw.bag.due[game] && n++ == index) return (int)game;
    }
    return -1;
}
static int cw_rental_title(int game) {
    if (game<0) return -1;
    return cdb3_find_id(cw_string(cw.pack->games[game]));
}
static void cw_rental_input(void) {
    int shop=cw_is_rental_shop(cw.pos.room);
    int game=cw_shelf_game(cw.rental_idx);
    if (btn_back_pressed()) {
        if (cw.reserved_game) cw.reserved_game=0;
        else cw.rental=0;
        return;
    }
    if (game<0) return;
    if (!cw.reserved_game) {
        if (input_was_pressed(FROG_BTN_UP) && cw.rental_idx>0) cw.rental_idx--;
        if (input_was_pressed(FROG_BTN_DOWN) && cw_shelf_game(cw.rental_idx+1)>=0) cw.rental_idx++;
        if (game!=cw_shelf_game(cw.rental_idx)) return;
    }
    int offer=cw_offer_index(game);
    if (shop && cw.rental==7 && offer>=0 && !cw.reserved_game && input_was_pressed(FROG_BTN_X)) {
        CwSocial prior=cw.social;
        cw_drop_offer(offer);
        if (!cw_save()) cw.social=prior;
        else show_toast(cw_lang("Reserva cancelada","Hold cancelled"));
        return;
    }
    if (!btn_confirm_pressed()) return;
    if (offer>=0 && !cw.social.queue[offer].ready) {
        show_toast(cw_lang("Retire às 8h ou cancele a reserva","Pick up at 8 AM or cancel the hold"));
        return;
    }
    int gi=cw_rental_title(game);
    if (!shop || cw.rental==7) {
        if (gi<0 || gi>=gm_count()) { show_toast(cw_lang("Fita ausente","Unavailable")); return; }
        if (!shop) { cw.card=gi+1; return; }
    }
    if (!cw.reserved_game) { cw.reserved_game=game+1; return; }
    if (cw.reserved_game!=game+1) { cw.reserved_game=0; return; }
    cw.reserved_game=0;
    CwBag prior=cw.bag;
    CwSocial previous=cw.social;
    unsigned now=cw.day*1440u+cw.minute;
    if (cw.rental==7) {
        unsigned fee=offer>=0 ? 0 : cw.pack->rental.price;
        if (cw.bag.due[game] || cw.bag.credits<fee || cw_bag_count()>=cw.pack->rental.capacity) {
            show_toast(cw_lang("Confira as fichas e a mochila","Check tokens and bag"));
            return;
        }
        cw.bag.credits-=fee;
        cw.social.paid[game]=fee;
        cw.social.owner[game]=cw.pos.room;
        cw_drop_offer(offer);
        cw.bag.due[game]=now+cw.pack->rental.days*1440u;
    } else {
        if (!cw.bag.due[game] || cw.social.owner[game]!=cw.pos.room) return;
        if (cw.bag.due[game]>=now && cw.bag.credits<=255-cw.social.paid[game])
            cw.bag.credits+=cw.social.paid[game];
        cw.social.paid[game]=cw.social.owner[game]=0;
        cw.bag.due[game]=0;
    }
    if (!cw_save()) { cw.bag=prior; cw.social=previous; return; }
    cw.rental=0;
    curator_sfx(CSFX_CONFIRM,g_prefs.ui_sounds);
}
static void cw_rental_draw(const CuratorPalette *P) {
    char line[128];
    int shop=cw_is_rental_shop(cw.pos.room);
    cw_panel(P,54,48,532,384);
    snprintf(line,sizeof(line),cw_lang("%s · %u fichas · Mochila %d/%u","%s · %u tokens · Bag %d/%u"),
             cw_rental_shop_name(),cw.bag.credits,cw_bag_count(),cw.pack->rental.capacity);
    draw_role_text(g_fb,78,72,480,line,P->accent,TYPE_ACTION);
    if (cw_shelf_game(0)<0)
        draw_role_text(g_fb,78,132,480,cw_lang("Nenhuma fita aqui.","No games here."),P->text,TYPE_BODY);
    int start=cw.rental_idx>5?cw.rental_idx-5:0;
    for(int row=0;row<6;row++) {
        int game=cw_shelf_game(start+row);
        if (game<0) break;
        int gi=cw_rental_title(game);
        const char *name=gi>=0 && gi<gm_count()?gm_title(gi):cw_lang("Indisponível","Unavailable");
        int focus=cw.rental_idx==start+row;
        int offer=cw_offer_index(game);
        int is_pirate = !shop && cw.rental == 8 && !cw.bag.due[game] && ((cw.prog.owned_pirate & (1u << game)) != 0);
        const char *tag=is_pirate?cw_lang("Feira · ","Bootleg · "):offer<0?"":cw.social.queue[offer].ready?cw_lang("Grátis · ","Free · "):cw_lang("Reserva · ","Hold · ");
        snprintf(line,sizeof(line),"%s %s%s",focus?">":" ",tag,name);
        draw_role_text(g_fb,80,118+row*34,470,line,focus?P->focus:P->text,TYPE_ACTION);
    }
    int game=cw_shelf_game(cw.rental_idx);
    if (game>=0) {
        if (cw.rental==8) {
            if (!shop && !cw.bag.due[game] && ((cw.prog.owned_pirate & (1u << game)) != 0)) {
                snprintf(line,sizeof(line),"%s",cw_lang("Fita paralela de domingo · Sua para sempre!","Sunday bootleg cart · Yours forever!"));
            } else {
                int left=(int)cw.bag.due[game]-(int)(cw.day*1440u+cw.minute);
                snprintf(line,sizeof(line),cw_lang("Prazo restante   %dh %02dmin","Due in   %dh %02dmin"),left/60,left%60);
                if (left<0) snprintf(line,sizeof(line),"%s",cw_lang("Atrasada","Overdue"));
            }
        } else if (cw_offer_index(game)>=0) {
            CwOffer *o=&cw.social.queue[cw_offer_index(game)];
            const char *who=cw_label(&cw.pack->nodes[cw.pack->invite[o->actor].speaker].speaker);
            snprintf(line,sizeof(line),o->ready?cw_lang("Por conta de %s · %u dias","From %s · %u days"):
                     cw_lang("%s · Retire amanhã às %uh","%s · Tomorrow at %u AM"),who,o->ready?cw.pack->rental.days:8);
        } else snprintf(line,sizeof(line),cw_lang("%u ficha   •   %u dias","%u token   •   %u days"),cw.pack->rental.price,cw.pack->rental.days);
        draw_role_text(g_fb,80,333,470,line,P->text,TYPE_META);
        const char *action=cw.reserved_game?cw_lang("Confirmar","Confirm"):!shop?cw_lang("Jogar","Play"):
                           cw.rental==8?cw_lang("Devolver","Return"):cw_lang("Alugar","Rent");
        int hold=cw_offer_index(game);
        if (hold<0 || cw.social.queue[hold].ready)
            draw_action_hint(g_fb,P,80,378,glyph_confirm(),action);
        if (hold>=0 && !cw.reserved_game)
            draw_action_hint(g_fb,P,212,378,"X",cw_lang("Cancelar","Cancel"));
    }
    draw_action_hint(g_fb,P,425,378,glyph_back(),cw_lang("Voltar","Back"));
}
