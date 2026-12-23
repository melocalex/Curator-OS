/* Smarter NPC Intelligence & Expressive 16-bit World Reactions for Curator World CW05:
 * - Weather-aware AI (hurry in rain, shade pauses in 39C B-R-O BRO midday heat)
 * - Social NPC-to-NPC sidewalk conversations (pause, face each other, floating '...' bubbles!)
 * - Player proximity awareness (turn to look as you walk/bike past + contextual reaction bubbles)
 * - Live Random Quest '!' markers, music notes on Sanfoneiro, & Sunday Pirate Stall beacon!
 * Zero heap allocations, MIPS32r2 safe. */

/* Who has the floor in a group: they take turns. */
static int cw_folk_turn(int i) {
    if (!cw.passer[i]) return 0;
    const CwPasser *p = &cw.folk->crowd[cw.passer[i] - 1];
    return p->talk && (cw.anim_frame / 110 + cw.passer[i] - p->order) % p->size == p->order;
}
/* A remark from the shared small talk, chosen by what is true now. Overheard talk only knows the scenery. */
/* What people say to whoever walks into their home or shop. */
static const char *cw_welcome(uint32_t pick) {
    static const char *const said[5][8][2] = {
        {{"Entra, a casa é tua! Só não repara a bagunça.", "Come in, make yourself at home! Never mind the mess."},
         {"Senta aí que o café já tá passando.", "Have a seat, the coffee is almost ready."},
         {"Tu é lá da casa da Vó Lia, né? Cresceu demais!", "You're from Grandma Lia's house, right? Look how you've grown!"},
         {"Tem cajuína gelada na geladeira. Pode pegar.", "There's cold cajuína in the fridge. Help yourself."},
         {"Limpa o pé no tapete, viu? Acabei de passar pano.", "Wipe your feet on the mat. I just mopped."},
         {"Com esse calor, ventilador é gente da família.", "In this heat, the fan is part of the family."},
         {"Se for jogar, baixa o volume que o neném dormiu.", "If you're going to play, keep it down. The baby is asleep."},
         {"Almoça com a gente! Onde come um, comem dez.", "Stay for lunch! If there's food for one, there's food for ten."}},
        {{"Que visita boa! Tira o sapato e entra.", "What a nice surprise! Shoes off and come in."},
         {"Quer chá? Acabei de fazer.", "Would you like some tea? I just made it."},
         {"Você veio do Brasil? Tão longe!", "You came from Brazil? So far away!"},
         {"Meu irmão não larga esse videogame.", "My brother never puts that game down."},
         {"Cuidado com a cabeça na viga.", "Mind your head on that beam."},
         {"A novela já vai começar. Senta aqui.", "My show is about to start. Sit here."},
         {"Leva uma tangerina. Ou três.", "Take a tangerine. Or three."},
         {"As paredes são finas. Fala baixinho.", "The walls are thin. Speak softly."}},
        {{"Pode entrar! Tem biscoito saindo do forno.", "Come on in! Cookies are coming out of the oven."},
         {"Se veio pelo videogame, já tem fila.", "If you came for the video game, there's a line."},
         {"Fica pro jantar? Hoje tem macarrão com queijo.", "Staying for dinner? It's mac and cheese tonight."},
         {"A TV a cabo caiu de novo.", "The cable is out again."},
         {"Brasil? Meu primo torce pelo Romário!", "Brazil? My cousin is a huge Romário fan!"},
         {"Telefone ocupado: alguém está na internet.", "The phone's busy. Somebody is on the internet."},
         {"Você é do bairro novo?", "Are you from the new block?"},
         {"Pega um refrigerante na geladeira.", "Grab a soda from the fridge."}},
        {{"Irasshaimase! Fica à vontade.", "Irasshaimase! Take your time."},
         {"O de hoje está fresquinho.", "Today's batch is very fresh."},
         {"Chuva? Os guarda-chuvas ficam na porta.", "Rain? The umbrellas are by the door."},
         {"Venho aqui todo dia depois do trabalho.", "I come here every day after work."},
         {"Aqui a gente faz barulho comendo. É elogio!", "Slurping is fine here. It's a compliment!"},
         {"A revista nova chegou de manhã.", "The new magazine came in this morning."},
         {"Faltou uma moeda? Paga amanhã.", "One coin short? Pay me tomorrow."},
         {"Esse sabor só tem no inverno.", "They only make this flavor in winter."}},
        {{"Oi! Já te atendo.", "Hey there! Be right with you."},
         {"A torta de hoje é de maçã.", "Today's pie is apple."},
         {"Café? O refil é de graça.", "Coffee? Refills are free."},
         {"O fliperama do fundo come moeda.", "The arcade machine in the back eats quarters."},
         {"Trabalho aqui desde que abriu.", "I've worked here since the day it opened."},
         {"Procurando cartão-postal?", "Looking for a postcard?"},
         {"Batata frita com milk-shake. Confia.", "Dip the fries in the milkshake. Trust me."},
         {"Volte sempre!", "Come back soon!"}}};
    int shop = cw.pack->meta[cw.pos.room].indoor == 3, r = cw_region();
    const char *const *line = said[shop ? r + 2 : r][pick & 7];
    return cw_lang(line[0], line[1]);
}

static void cw_folk_say(int slot, int asked) {
    CwSpot *s = &cw_map()->spots[slot];
    static const uint8_t manner[6][2] = {{1, 3}, {1, 3}, {2, 5}, {4, 5}, {1, 1}, {1, 1}};
    /* Identity 0 is nobody, so its profile can hold the manner of speaking of the moment. */
    cw.pack->profiles[0].style = manner[cw.look[slot].who][cw.day + slot & 1];
    cw.first = 0;
    cw.since = 0;
    if (asked && !(cw_household() && cw.say.last_welcome != slot + 1)) {
        const char *own = cw_saying_press(slot);
        if (cw.active_node) return;
        if (own) {
            snprintf(cw.say.text, sizeof(cw.say.text), "%s", own);
            cw.say.slot = slot;
            cw.say.asked = 1;
            cw.say.time = 70 + 4 * (int)strlen(cw.say.text);
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            return;
        }
    }
    unsigned facts = cw_facts(s);
    if (!asked) facts &= (1u << CW_F_CAME) - 1;
    int start = (int)(cw_mix(cw.anim_frame + slot) % CW_LINES), best = -1, high = 0;
    for (int j = 0; j < CW_LINES; j++) {
        int k = (start + j) % CW_LINES, score = cw_line_score(&cw.pack->talk[k], k, 0, facts);
        if (score > high && k + 1 != cw.say.last && strlen(cw_label(&cw.pack->nodes[c3_rd16(cw.pack->talk[k].node)].text)) < sizeof(cw.say.text) - 60) { best = k; high = score; }
    }
    const char *text;
    int hr = cw.minute / 60;
    if (asked && cw_household() && cw.say.last_welcome != slot + 1) { /* The first word is a welcome. */
        text = cw_welcome(cw_household() + cw.day + slot * 3u);
        cw.say.last_welcome = slot + 1;
    } else if (best >= 0) {
        /* What is overheard stays available to the people with a name. */
        if (asked) cw.recent[cw.recent_at++ & 15] = best + 1;
        cw.say.last = best + 1;
        text = cw_say(&cw.pack->nodes[c3_rd16(cw.pack->talk[best].node)].text);
    } else if (!asked) return;
    else if (cw_region() == 1) text = hr < 11 ? "Ohayou!" : hr < 18 ? "Konnichiwa!" : "Konbanwa!";
    else if (cw_region() == 2) text = hr < 11 ? "Morning!" : hr < 18 ? "Hey there!" : "Good evening!";
    else text = hr >= 5 && hr < 12 ? cw_lang("Bom dia!", "Good morning!") : hr >= 12 && hr < 18 ? cw_lang("Boa tarde!", "Good afternoon!") : cw_lang("Boa noite!", "Good evening!");
    snprintf(cw.say.text, sizeof(cw.say.text), "%s", text);
    cw.say.slot = slot;
    cw.say.asked = asked;
    cw.say.time = 70 + 4 * (int)strlen(cw.say.text);
    if (asked) curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}
static void cw_overhear(void) {
    if (cw.say.pet) cw.say.pet--;
    if (cw.say.time) {
        cw.say.rest = 260;
        if (!--cw.say.time) cw.say.asked = 0;
        int at_x = cw.say.slot < 0 ? cw.say.x : cw.npc[cw.say.slot].x, at_y = cw.say.slot < 0 ? cw.say.y : cw.npc[cw.say.slot].y;
        if (abs(at_x - cw.pos.x) + abs(at_y - cw.pos.y) > 6) cw.say.time = 0;
        return;
    }
    cw.stood = cw.moving ? 0 : cw.stood + 1;
    if (cw.say.rest) { cw.say.rest--; return; }
    if (cw.anim_frame % 6 == 0) cw_saying_call();
    if (cw.say.time) return;
    for (int i = 0; i < CW_SPOTS; i++)
        if (cw_folk_turn(i) && abs(cw.npc[i].x - cw.pos.x) <= 3 && abs(cw.npc[i].y - cw.pos.y) <= 3) {
            cw_folk_say(i, 0);
            cw.say.rest = 260;
            return;
        }
}
/* What people say runs as a caption along the edge of the screen, between the button hint and the map, so it never
 * covers the street, whoever speaks or the player. It moves to the top while the player walks down there. */
static int cw_say_y = C_H; /* the top of the caption, or the bottom of the screen without one */
static void cw_draw_say(const CwMap *m, int ox, int oy) {
    cw_say_y = C_H;
    if (!cw.say.time || (cw.say.slot >= 0 && !m->spots[cw.say.slot].w)) return;
    char line[340];
    const char *name = cw.say.slot < 0 ? cw.say.from : cw_label((CwLabel *)&m->spots[cw.say.slot].name);
    const char *dot = strstr(name, " · "); /* "Garçom Tonho · Pizzaria" speaks as Garçom Tonho, "Eco 1991 · Ouriço Veloz (JP)" as Ouriço Veloz. */
    if (dot && (isdigit((unsigned char)*name) || !strncmp(name, "Eco ", 4))) { name = dot + 4; dot = NULL; }
    int len = dot ? (int)(dot - name) : (int)strcspn(name, "(");
    if (!dot && name[len]) len--;
    snprintf(line, sizeof(line), "%.*s%s%s", len, name, *name ? ": " : "", cw.say.text);
    int wide = typo_measure(TYPE_META, line), left = 136, most = 372;
    if (wide > most) wide = most;
    int tall = draw_role_wrapped_clean(g_fb, 0, -4000, wide + 4, 5, line, 0, TYPE_META, 0, 0);
    int mx = cw.pos.x * 32 + 16, my = cw.pos.y * 32 + 30, x = left + (most - wide) / 2, y = C_H - 20 - tall;
    if (cw_py(mx, my) - oy > y - 14 && abs(cw_px(mx, my) - ox - C_W / 2) < most / 2 + 30) y = 84;
    else cw_say_y = y - 6;
    fill_rect_alpha(g_fb, x - 2, y - 6, wide + 28, tall + 12, RGB565(14, 18, 30), 196);
    draw_role_wrapped_clean(g_fb, x + 10, y, wide + 4, 5, line, RGB565(250, 246, 232), TYPE_META, y, y + tall + 6);
}

static void cw_ai_step_social(void) {
    CwMap *m = cw_map();
    if (!m || cw.book || cw.active_node || cw.crossing || cw.card || cw.bus_menu || cw.bus_ride || cw.pirate_menu || cw.school_menu) return;

    int rain = cw_rain(m);
    int heat = cw_heat_level(m);

    for (int i = 0; i < CW_SPOTS; i++) {
        CwSpot *s = &m->spots[i];
        CwNpcState *n = &cw.npc[i];
        if (!s->sprite_base || !cw_spot_active_now(s)) continue;

        /* 1. Weather-adapted walking pace: hurry during tropical rain, relaxed in 39C heat! */
        int base_step = cw_pace_of(i, s);
        if (n->step>0) continue;
        if (rain) n->step_max = base_step > 6 ? (base_step * 2) / 3 : base_step;
        else if (heat >= 2) n->step_max = base_step + 4;
        else n->step_max = base_step;



        /* Passers-by mind their own talk and only turn to whoever speaks to them. */
        if (s->sprite_base == CW_FOLK && !s->patrol_len) n->dir = s->facing;
        if (s->sprite_base == CW_FOLK && cw.say.time && cw.say.asked && cw.say.slot == i) {
            int dx = cw.pos.x - n->x, dy = cw.pos.y - n->y;
            n->dir = abs(dx) >= abs(dy) ? (dx > 0 ? 2 : 3) : (dy > 0 ? 0 : 1);
            n->wait = 20;
        }
        if (s->sprite_base == CW_FOLK && !s->patrol_len) continue;

        /* 2. Player proximity awareness: nearby paused/idle NPCs turn to look at you! */
        int pdx = cw.pos.x - n->x, pdy = cw.pos.y - n->y;
        int pdist = abs(pdx) + abs(pdy);
        if (s->sprite_base != CW_FOLK && pdist >= 1 && pdist <= 2 && (n->wait > 0 || !s->patrol_len)) {
            if (abs(pdx) >= abs(pdy)) n->dir = pdx > 0 ? 2 : 3;
            else n->dir = pdy > 0 ? 0 : 1;
            continue;
        }

        /* 3. Autonomous NPC-to-NPC sidewalk conversations, between people who know each other. */
        if (s->patrol_len >= 2 && n->wait == 0 && s->identity && cw_human(s) && ((cw.anim_frame + i * 19) & 31) == 0) {
            for (int j = i + 1; j < CW_SPOTS; j++) {
                CwSpot *o = &m->spots[j];
                CwNpcState *on = &cw.npc[j];
                if (!o->sprite_base || !cw_spot_active_now(o) || on->step > 0 || !o->identity || !cw_human(o)) continue;
                int dx = on->x - n->x, dy = on->y - n->y;
                if (abs(dx) + abs(dy) <= 2) {
                    cw_spread(s->identity,o->identity);
                    cw_spread(o->identity,s->identity);
                    n->wait = 54;
                    on->wait = 54;
                    if (abs(dx) >= abs(dy)) { n->dir = dx >= 0 ? 2 : 3; on->dir = dx >= 0 ? 3 : 2; }
                    else { n->dir = dy >= 0 ? 0 : 1; on->dir = dy >= 0 ? 1 : 0; }
                    break;
                }
            }
        }
    }
    cw_overhear();
    cw_greet_tick();
}

/* Draw tiny crisp 16-bit SNES pixel reaction bubbles above NPC heads!
 * kind: 1=Quest '!', 2=Chat '...', 3=Music 'note', 4=Heat sweat, 5=Rain drop, 6=Pirate R$5, 7=Heart */
static void cw_ai_draw_bubble(int cx, int top_y, int kind) {
    int bx = cx - 7, by = top_y - 16;
    if (bx < 2 || bx > C_W - 18 || by < 2 || by > C_H - 18) return;
    int bob = ((cw.anim_frame / 10) & 1);
    by -= bob;

    uint16_t border = RGB565(34, 24, 42);
    uint16_t bg     = (kind == 1 || kind == 6) ? RGB565(255, 224, 92) : RGB565(248, 246, 236);
    fill_rect(g_fb, bx + 1, by, 13, 12, border);
    fill_rect(g_fb, bx, by + 1, 15, 10, border);
    fill_rect(g_fb, bx + 1, by + 1, 13, 10, bg);
    /* Little tail triangle pointing down to head */
    fill_rect(g_fb, cx - 1, by + 12, 3, 2, border);
    fill_rect(g_fb, cx, by + 11, 1, 2, bg);

    if (kind == 1) {
        /* Bold quest '!' */
        uint16_t ink = RGB565(184, 34, 34);
        fill_rect(g_fb, cx - 1, by + 2, 2, 5, ink);
        fill_rect(g_fb, cx - 1, by + 8, 2, 2, ink);
    } else if (kind == 2) {
        /* Animated '...' chat dots */
        int step = (cw.anim_frame / 12) % 3;
        for (int k = 0; k < 3; k++) {
            uint16_t dc = (k == step) ? RGB565(48, 122, 214) : RGB565(88, 92, 108);
            fill_rect(g_fb, bx + 3 + k * 4, by + 5, 2, 2, dc);
        }
    } else if (kind == 3) {
        /* Musical note for Sanfoneiro! */
        uint16_t mc = RGB565(168, 56, 178);
        fill_rect(g_fb, cx + 1, by + 2, 2, 6, mc);
        fill_rect(g_fb, cx + 2, by + 2, 3, 2, mc);
        fill_rect(g_fb, cx - 2, by + 7, 4, 3, mc);
    } else if (kind == 4) {
        /* Midday 40C heat drop */
        uint16_t hc = RGB565(238, 106, 46);
        fill_rect(g_fb, cx, by + 2, 1, 2, hc);
        fill_rect(g_fb, cx - 1, by + 4, 3, 4, hc);
        fill_rect(g_fb, cx, by + 8, 1, 1, hc);
    } else if (kind == 5) {
        /* Rain droplet */
        uint16_t rc = RGB565(46, 148, 224);
        fill_rect(g_fb, cx, by + 2, 1, 2, rc);
        fill_rect(g_fb, cx - 1, by + 4, 3, 4, rc);
    } else if (kind == 7) {
        /* Someone is a good dog */
        uint16_t red = RGB565(222, 52, 84);
        fill_rect(g_fb, cx - 4, by + 3, 3, 3, red);
        fill_rect(g_fb, cx + 1, by + 3, 3, 3, red);
        fill_rect(g_fb, cx - 3, by + 4, 6, 3, red);
        fill_rect(g_fb, cx - 2, by + 7, 4, 1, red);
        fill_rect(g_fb, cx - 1, by + 8, 2, 1, red);
    } else if (kind == 6) {
        /* Pirate Market cartridge / '$' beacon */
        uint16_t pc = RGB565(26, 98, 52);
        fill_rect(g_fb, cx - 2, by + 2, 5, 2, pc);
        fill_rect(g_fb, cx - 2, by + 5, 5, 2, pc);
        fill_rect(g_fb, cx - 2, by + 8, 5, 2, pc);
        fill_rect(g_fb, cx, by + 1, 1, 10, pc);
    }
}

static void cw_ai_draw_world_bubbles(const CwMap *m, int ox, int oy) {
    if (!m || cw.book || cw.active_node || cw.card || cw.bus_menu || cw.bus_ride || cw.pirate_menu || cw.school_menu) return;
    int rq_room = cw_rq_active_room();
    int rain = cw_rain(m);
    int heat = cw_heat_level(m);
    int sunday = ((cw.day + cw.pack->start_day) % 7u) == 6u;

    for (int i = 0; i < CW_SPOTS; i++) {
        const CwSpot *s = &m->spots[i];
        if (!cw_spot_active_now(s)) continue;
        if (!s->sprite_base) {
            if (s->w && cw_guide_spot(i)) {
                int mx = s->x * 32 + s->w * 16, my = s->y * 32, top = cw_py(mx, my) - oy;
                cw_ai_draw_bubble(cw_px(mx, my) - ox, top < 56 ? 56 : top, 1);
            }
            continue;
        }
        const CwNpcState *n = &cw.npc[i];
        int mx = n->x * 32 + 16, my = n->y * 32 + 30;
        int sx = cw_px(mx, my) - ox;
        int sy = cw_py(mx, my) - oy;
        if (sx < -16 || sx >= C_W + 16 || sy < 48 || sy >= C_H + 40) continue;

        int kind = 0;
        /* Priority 1: Active Random Quest target room marker! */
        int cid=cw.pack->cases[cw.pos.room].id;
        if (cid && cid<=CW_CASES && cw.pack->cases[cw.pos.room].witness==i &&
            (cw.districts.stage[cid-1]==0 || cw.districts.stage[cid-1]==2)) kind=1;
        if (cw.say.time ? cw.say.slot == i : cw_folk_turn(i)) kind = 2;
        if (cw.passer[i] && (cw.citizen[i] == cw.sought || cw.citizen[i] == cw.found)) kind = 1;
        if (cw.say.pet && cw.say.petted == i) kind = 7;
        if (!kind && cw.life.people[s->identity].source && cw_now()-cw.life.news_time<1440) kind=2;
        if ((cw.pos.room == rq_room && i == 0) || cw_guide_spot(i)) {
            kind = 1;
        }
        /* Priority 2: Sunday Pirate Game Vendor beacon in front of Market! */
        if (!kind && cw.pos.room == 5 && sunday && s->x == 16 && s->y == 19) {
            kind = 6;
        }
        /* Priority 3: Live Concert musicians & Mestre Sanfoneiro musical notes! */
        if (!kind && ((cw.pos.room == 80 && s->x == 25 && s->y == 20) || cw.pos.room == 88 || cw.pos.room == 89)) {
            kind = 3;
        }
        /* Priority 4: Sidewalk NPC-to-NPC chat bubble when two NPCs pause near each other */
        if (!kind && n->step == 0 && n->wait > 20 && s->patrol_len >= 2 && s->identity && cw_human(s)) {
            for (int j = 0; j < CW_SPOTS; j++) {
                if (j == i || !m->spots[j].sprite_base || !cw_spot_active_now(&m->spots[j]) || !cw_human(&m->spots[j])) continue;
                if (abs(cw.npc[j].x - n->x) + abs(cw.npc[j].y - n->y) <= 2) { kind = 2; break; }
            }
        }
        /* Priority 5: Subtle weather bubble (periodic so screen stays clean!) */
        if (!kind && !m->indoor && s->sprite_base != CW_FOLK && ((cw.anim_frame / 90 + i) & 7) == 0) {
            if (rain) kind = 5;
            else if (heat >= 2) kind = 4;
        }
        if (kind) cw_ai_draw_bubble(sx, sy - (kind == 7 ? 40 : 64), kind);
    }
    cw_draw_hail(m, ox, oy);
    cw_draw_say(m, ox, oy);
}
