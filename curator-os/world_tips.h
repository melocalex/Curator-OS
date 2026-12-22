/* Preserve the underlying dialogue and choice while browsing recommendations. */
static void cw_draw_tip(const CuratorPalette *P,CwNode *node) {
    int id=cw.life.speaker;
    CwBond *bond=&cw.life.people[id];
    const CwProfile *style=&cw.pack->profiles[id];
    char line[256];
    const char *name=cw_game_name(cw.tip-1);
    if (cw.rival_score>0 && bond->favorite)
        snprintf(line,sizeof(line),cw_lang("Vi tuas conquistas em %s! Topa outro desafio em %s?",
            "I saw your achievements in %s! Ready to try %s?"),cw_game_name(bond->favorite-1),name);
    else if (bond->source && bond->news && cw_now()-cw.life.news_time<1440)
        snprintf(line,sizeof(line),cw_lang("Me contaram que tu jogou %s. Já experimentou %s?",
            "I heard you played %s. Have you tried %s?"),cw_game_name(bond->news-1),name);
    else if (bond->favorite && bond->favorite!=cw.tip)
        snprintf(line,sizeof(line),cw_lang("Lembra de %s? Hoje eu separei outra fita pra ti. Que tal %s?",
            "Remember %s? I picked another game for you today. How about %s?"),cw_game_name(bond->favorite-1),name);
    else if (style->competitive>=70)
        snprintf(line,sizeof(line),cw_lang("Bora disputar uma partida de %s? Quero ver até onde tu chega!",
            "Up for a round of %s? Let's see how far you get!"),name);
    else if (style->curiosity>=80)
        snprintf(line,sizeof(line),cw_lang("Vai de %s. Explora os cantinhos e depois me conta o que tu achou.",
            "Try %s. Explore every corner and tell me what you find."),name);
    else
        snprintf(line,sizeof(line),cw_lang("Leva %s hoje. Quando tu voltar, me conta se gostou.",
            "Take %s today. Tell me how you liked it next time."),name);
    int y=cw.pos.y>=9 ? 12 : 268;
    cw_panel(P,14,y,612,200);
    draw_role_text(g_fb,34,y+14,340,cw_label(&node->speaker),P->accent,TYPE_ACTION);
    const char *relation=bond->rivalry ? cw_lang("Rival","Rival") :
        bond->trust>=12 ? cw_lang("Amizade","Friend") : cw_lang("Conhecido","Acquaintance");
    draw_role_text(g_fb,421,y+15,180,relation,P->focus,TYPE_META);
    int gi=cw_badge_find_rom(cw.tip-1);
    if (gi>=0) draw_game_cover(g_fb,P,gi,RES_VAR_CARD,34,y+47,138,103,0);
    draw_role_wrapped_clean(g_fb,188,y+48,412,4,line,P->text,TYPE_BODY,y,y+155);
    int x=draw_action_hint(g_fb,P,34,y+162,glyph_confirm(),cw_lang("Ver fita","Preview"));
    x=draw_action_hint(g_fb,P,x,y+162,"X",cw_lang("Outra","Another"));
    draw_action_hint(g_fb,P,x,y+162,glyph_back(),cw_lang("Voltar","Back"));
}
