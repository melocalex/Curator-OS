/* The shelf owns one copy per stable game ID. A hold never charges the player. */
static void cw_panel(const CuratorPalette *, int,int,int,int);
static int cw_bag_count(void) {
    int n=0;
    for(int i=0;i<CW_GAMES;i++) n+=cw.bag.due[i]!=0;
    return n;
}
static int cw_shelf_game(int index) {
    int n=0;
    for(int i=0;i<cw.pack->rental.count;i++) {
        unsigned game=cw.pack->rental.games[i];
        if (game<CW_GAMES && (!!cw.bag.due[game])==(cw.rental==8) && n++==index) return game;
    }
    return -1;
}
static int cw_rental_title(int game) {
    if (game<0) return -1;
    return cdb3_find_id(cw_string(cw.pack->games[game]));
}
static void cw_rental_input(void) {
    int shop=cw.pos.room==cw.pack->rental.owner;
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
    if (!btn_confirm_pressed()) return;
    int gi=cw_rental_title(game);
    if (!shop || cw.rental==7) {
        if (gi<0 || gi>=gm_count()) { show_toast(cw_lang("Fita ausente","Unavailable")); return; }
        if (!shop) { cw.card=gi+1; return; }
    }
    if (!cw.reserved_game) { cw.reserved_game=game+1; return; }
    if (cw.reserved_game!=game+1) { cw.reserved_game=0; return; }
    cw.reserved_game=0;
    CwBag prior=cw.bag;
    unsigned now=cw.day*1440u+cw.minute;
    if (cw.rental==7) {
        if (cw.bag.credits<cw.pack->rental.price || cw_bag_count()>=cw.pack->rental.capacity) {
            show_toast(cw_lang("Confira as fichas e a mochila","Check tokens and bag"));
            return;
        }
        cw.bag.credits-=cw.pack->rental.price;
        cw.bag.due[game]=now+cw.pack->rental.days*1440u;
    } else {
        if (cw.bag.due[game]>=now && cw.bag.credits<=255-cw.pack->rental.price)
            cw.bag.credits+=cw.pack->rental.price;
        cw.bag.due[game]=0;
    }
    if (!cw_save()) { cw.bag=prior; return; }
    cw.rental=0;
    curator_sfx(CSFX_CONFIRM,g_prefs.ui_sounds);
}
static void cw_rental_draw(const CuratorPalette *P) {
    char line[128];
    int shop=cw.pos.room==cw.pack->rental.owner;
    cw_panel(P,54,48,532,384);
    snprintf(line,sizeof(line),cw_lang("Rebobina   •   %u fichas   •   Mochila %d/%u","Rebobina   •   %u tokens   •   Bag %d/%u"),
             cw.bag.credits,cw_bag_count(),cw.pack->rental.capacity);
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
        snprintf(line,sizeof(line),"%s %s",focus?">":" ",name);
        draw_role_text(g_fb,80,118+row*34,470,line,focus?P->focus:P->text,TYPE_ACTION);
    }
    int game=cw_shelf_game(cw.rental_idx);
    if (game>=0) {
        if (cw.rental==8) {
            int left=(int)cw.bag.due[game]-(int)(cw.day*1440u+cw.minute);
            snprintf(line,sizeof(line),cw_lang("Prazo restante   %dh %02dmin","Due in   %dh %02dmin"),left/60,left%60);
            if (left<0) snprintf(line,sizeof(line),"%s",cw_lang("Atrasada","Overdue"));
        } else snprintf(line,sizeof(line),cw_lang("%u ficha   •   %u dias","%u token   •   %u days"),cw.pack->rental.price,cw.pack->rental.days);
        draw_role_text(g_fb,80,333,470,line,P->text,TYPE_META);
        const char *action=cw.reserved_game?cw_lang("Confirmar","Confirm"):!shop?cw_lang("Jogar","Play"):
                           cw.rental==8?cw_lang("Devolver","Return"):cw_lang("Alugar","Rent");
        draw_action_hint(g_fb,P,80,378,glyph_confirm(),action);
    }
    draw_action_hint(g_fb,P,335,378,glyph_back(),cw_lang("Voltar","Back"));
}
