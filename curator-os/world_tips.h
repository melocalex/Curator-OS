/* Preserve the underlying dialogue and choice while browsing recommendations. */
static void cw_draw_tip(const CuratorPalette *P,CwNode *node) {
    int id=cw.life.speaker;
    CwBond *bond=&cw.life.people[id];
    char line[384]="";
    int gi=cw_badge_find_rom(cw.tip-1);
    /* What they remember about us comes first, then what they think of this very game. */
    if (cw.rival_score>0 && bond->favorite)
        snprintf(line,sizeof(line),cw_lang("Vi tuas conquistas em %s! ","I saw your achievements in %s! "),
            cw_game_name(bond->favorite-1));
    else if (bond->source && bond->news && cw_now()-cw.life.news_time<1440)
        snprintf(line,sizeof(line),cw_lang("Me contaram que tu jogou %s. ","I heard you played %s. "),cw_game_name(bond->news-1));
    else if (bond->favorite && bond->favorite!=cw.tip)
        snprintf(line,sizeof(line),cw_lang("Lembra de %s? ","Remember %s? "),cw_game_name(bond->favorite-1));
    size_t said=strlen(line);
    snprintf(line+said,sizeof(line)-said,"%s",gi>=0 ? locadora_note(gi) :
        cw_lang("Essa fita sumiu da prateleira.","This one is missing from the shelf."));
    int y=cw.pos.y>=9 ? 12 : 268;
    cw_panel(P,14,y,612,200);
    draw_role_text(g_fb,34,y+14,340,cw_label(&node->speaker),P->accent,TYPE_ACTION);
    const char *relation=bond->rivalry ? cw_lang("Rival","Rival") :
        bond->trust>=12 ? cw_lang("Amizade","Friend") : cw_lang("Conhecido","Acquaintance");
    draw_role_text(g_fb,421,y+15,180,relation,P->focus,TYPE_META);
    if (gi>=0) draw_game_cover(g_fb,P,gi,RES_VAR_CARD,34,y+47,138,103,0);
    draw_role_text(g_fb,188,y+42,412,cw_game_name(cw.tip-1),P->text,TYPE_ACTION);
    draw_role_wrapped_clean(g_fb,188,y+68,412,4,line,P->text2,TYPE_BODY,y,y+160);
    int x=draw_action_hint(g_fb,P,34,y+162,glyph_confirm(),cw_lang("Ver fita","Preview"));
    x=draw_action_hint(g_fb,P,x,y+162,"X",cw_lang("Outra","Another"));
    draw_action_hint(g_fb,P,x,y+162,glyph_back(),cw_lang("Voltar","Back"));
}
