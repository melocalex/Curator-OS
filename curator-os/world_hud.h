/* Polished cartographic HUD minimap, full 24-room 1996 Parque Piauí neighborhood map,
 * weekday/climate helpers, and 16 persistent internal achievements. Zero heap allocs. */

enum { CW_ACH_COUNT = 16 };

typedef struct {
    const char *pt_name, *en_name;
    const char *pt_desc, *en_desc;
} CwAchInfo;

static const CwAchInfo cw_ach_table[CW_ACH_COUNT] = {
    {"Primeiro Rolê",         "First Stroll",        "Visite 3 ruas do bairro",          "Visit 3 neighborhood streets"},
    {"Bairro Todo",           "Whole Neighborhood",  "Explore 11 ruas de Teresina",      "Explore 11 Teresina streets"},
    {"Freguês Fiel",          "Regular Customer",    "Entre em 8 lojas e espaços",       "Enter 8 shops and buildings"},
    {"Conhece Todo Mundo",    "Knows Everyone",      "Converse com 8 moradores",         "Talk to 8 different neighbors"},
    {"Só no Pedal",           "On Two Wheels",       "Pedale 40 quadras de bicicleta",   "Ride 40 tiles by bicycle"},
    {"Chuva de Caju",         "Teresina Rain",       "Caminhe na chuva da tarde",        "Walk outside in afternoon rain"},
    {"Sol de 40 Graus",       "40C Teresina Sun",    "Encare o calor do meio-dia",       "Brave the midday Teresina heat"},
    {"Noite na Praça",        "Square at Night",     "Passeie na praça após 20h",        "Visit the square after 20:00"},
    {"Sócio da Rebobina",     "Video Club Member",   "Alugue uma fita na Locadora",      "Rent a cartridge at Rebobina"},
    {"Memória de Vó",         "Grandma's Memory",    "Conclua a corrida da Vó Lia",      "Complete Vó Lia's racing story"},
    {"Fita Devolvida",        "Lost Tape Found",     "Complete A Fita Perdida",          "Complete The Lost Tape mission"},
    {"Rádio Sintonizado",     "Radio Tuned",         "Complete Chiado no Rádio",         "Complete Radio Static mission"},
    {"Caça ao Tesouro",       "Treasure Hunt",       "Complete a pista da Nanda",        "Complete Nanda's clue hunt"},
    {"Dia de Feira",          "Market Day",          "Entre no Mercado Público",         "Visit the Public Market Hall"},
    {"Semana no Bairro",      "Week in the Hood",    "Viva 3 ou mais dias no bairro",    "Experience 3+ days in the neighborhood"},
    {"Cartucho Encaixado",    "Cartridge In",        "Abra um cartucho pelo mundo",      "Open a game cartridge in-world"}
};

static int cw_weekday(void) {
    return (int)((cw.day + cw.pack->start_day) % 7u);
}

static const char *cw_weekday_short(void) {
    static const char *pt[7] = {"Seg", "Ter", "Qua", "Qui", "Sex", "Sáb", "Dom"};
    static const char *en[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    int d = cw_weekday();
    return g_prefs.language == LANG_PT ? pt[d] : en[d];
}

static const char *cw_weekday_full(void) {
    static const char *pt[7] = {"Segunda", "Terça", "Quarta", "Quinta", "Sexta", "Sábado", "Domingo"};
    static const char *en[7] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
    int d = cw_weekday();
    return g_prefs.language == LANG_PT ? pt[d] : en[d];
}

static const char *cw_weekday_vibe(void) {
    int d = cw_weekday();
    int hr = (cw.minute / 60) % 24;
    if (d == 5) { /* Saturday */
        if (hr < 12) return cw_lang("Feira cheia no Mercado e pão quente na Av. Juarez", "Busy market morning & warm bread on Juarez Ave");
        if (hr < 18) return cw_lang("Pelada na Quadra 61, CSU e 5 locadoras abertas!", "Soccer at Block 61, CSU & 5 video rental shops open!");
        return cw_lang("Sábado à noite · Noite da Pizza na Pizzaria do CSU!", "Saturday night · Pizza Night at the CSU Pizzeria!");
    }
    if (d == 6) { /* Sunday */
        if (hr < 11) return cw_lang("Domingo de manhã · Missa na Paróquia e bike na Orla", "Sunday morning · Parish mass & riverside biking");
        if (hr < 17) return cw_lang("Domingo de sol · Churrasco na Casa do Tio no Parque Piauí!", "Sunny Sunday · Uncle's Backyard BBQ in Parque Piauí!");
        return cw_lang("Domingo à noite · Carrinho de Cachorro-Quente na Praça!", "Sunday night · Hotdog Cart sizzling on the Square!");
    }
    if (hr < 12) return cw_lang("Dia útil · Aula na Escola da Antonieta e ônibus cheio", "Weekday · School open on Antonieta & busy bus stop");
    if (hr < 18) return cw_lang("Tarde de comércio aberto na Av. Juarez e Celso Pinheiro", "Shops humming along Juarez & Celso Pinheiro Aves");
    return cw_lang("Fim de expediente · Vizinhos conversando na calçada", "After work · Neighbors chatting on the sidewalk");
}

/* Teresina heat index: peaks 12:00..15:00 when not raining outdoors. */
static int cw_heat_level(const CwMap *map) {
    /* The heat is Teresina's own. */
    if (!map || map->indoor || cw.pack->meta[cw.pos.room].region || cw_rain(map)) return 0;
    int hr = (cw.minute / 60) % 24;
    if (hr >= 12 && hr < 15) return 2;
    if (hr == 11 || hr == 15) return 1;
    return 0;
}

static int cw_popcount32(uint32_t v) {
    int c = 0;
    while (v) { v &= v - 1; c++; }
    return c;
}

static void cw_unlock_ach(int id) {
    if (id < 0 || id >= CW_ACH_COUNT) return;
    if (cw.prog.achievements & (1u << id)) return;
    cw.prog.achievements |= (1u << id);
    char msg[96];
    snprintf(msg, sizeof(msg), "%s: %s",
             cw_lang("Conquista", "Achievement"),
             cw_lang(cw_ach_table[id].pt_name, cw_ach_table[id].en_name));
    show_toast(msg);
    curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
}

static void cw_check_achievements(void) {
    if (!cw.pack) return;
    cw_mark_visited(cw.pos.room);

    int streets = 0, indoors = 0;
    for (int i = 0; i < cw.pack->room_count && i < CW_ROOMS; i++) {
        if (!cw_is_visited(i)) continue;
        if (cw.pack->meta[i].indoor) indoors++;
        else streets++;
    }
    if (streets >= 3) cw_unlock_ach(0);
    if (streets >= 11) cw_unlock_ach(1);
    if (indoors >= 8) cw_unlock_ach(2);
    if (!(cw.prog.achievements & (1u<<3))) {
        int known=0;
        for (int id=1;id<256 && known<8;id++)
            if (cw.life.people[id].last_chat || (id<32 && (cw.prog.talked_npcs&(1u<<id)))) known++;
        if (known>=8) cw_unlock_ach(3);
    }
    if (cw.prog.bike_steps >= 40) cw_unlock_ach(4);
    if (cw.prog.rain_steps >= 8) cw_unlock_ach(5);
    if (cw.prog.heat_steps >= 12) cw_unlock_ach(6);
    if (cw.pos.room == 0 && ((cw.minute / 60) >= 20 || (cw.minute / 60) < 5)) cw_unlock_ach(7);
    for (int g = 0; g < CW_GAMES; g++) {
        if (cw.bag.due[g]) { cw_unlock_ach(8); break; }
    }
    if (cw.pos.stage >= 2) cw_unlock_ach(9);
    if (cw_has_flag(4)) cw_unlock_ach(10);
    if (cw_has_flag(6)) cw_unlock_ach(11);
    if (cw_has_flag(9)) cw_unlock_ach(12);
    if (cw.pos.room == 6) cw_unlock_ach(13);
    if (cw.day >= 2) cw_unlock_ach(14);
    if (cw.prog.games_played >= 1) cw_unlock_ach(15);
}

/* Soft translucent rectangle helper for sleek HUD overlays */
static void cw_blend_rect(int x, int y, int w, int h, uint16_t col, int alpha) {
    if (w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > C_W ? C_W : x + w;
    int y1 = y + h > C_H ? C_H : y + h;
    for (int py = y0; py < y1; py++) {
        uint16_t *row = g_fb + py * C_W;
        for (int px = x0; px < x1; px++) row[px] = blend565(row[px], col, alpha);
    }
}

static int cw_tale_known(int t) {
    return cw.pack->tales[t].count && (cw.errands.step[t] || cw_tale_step(t));
}
static void cw_tale_select(int move) {
    for (int i=0,t=cw.tale_row;i<CW_TALES;i++) {
        t=(t+move+CW_TALES)%CW_TALES;
        if (cw_tale_known(t)) { cw.tale_row=t; return; }
    }
}
static void cw_book_tales(const CuratorPalette *P) {
    int known=0, done=0, total=0, place=0;
    if (!cw_tale_known(cw.tale_row)) cw_tale_select(1);
    for (int t=0;t<CW_TALES;t++) {
        total+=cw.pack->tales[t].count>0;
        if (!cw_tale_known(t)) continue;
        if (t==cw.tale_row) place=known;
        known++;
        done+=cw_tale_done(t);
    }
    char sum[64];
    snprintf(sum,sizeof(sum),cw_lang("%d de %d completos","%d of %d complete"),done,total);
    draw_role_text(g_fb,72,112,300,cw_lang("Causos do bairro","Neighborhood stories"),P->accent,TYPE_ACTION);
    draw_role_text(g_fb,408,114,164,sum,P->focus,TYPE_META);
    if (!known) {
        draw_role_wrapped_clean(g_fb,72,150,490,4,cw_lang("Procure quem estiver com um balão amarelo.","Look for people with a yellow bubble."),P->text,TYPE_BODY,140,300);
        return;
    }
    int first=place>7 ? place-7 : 0, row=0;
    for (int t=0;t<CW_TALES;t++) {
        if (!cw_tale_known(t)) continue;
        int at=row++-first;
        if (at<0 || at>=8) continue;
        CwTale *tale=&cw.pack->tales[t];
        int over=cw_tale_done(t), step=cw.errands.step[t], y=136+at*22;
        char mark[16];
        snprintf(mark,sizeof(mark),"%d/%d",over ? tale->count : step,tale->count);
        fill_rect(g_fb,66,y,508,20,t==cw.tale_row ? P->raised : RGB565(28,32,42));
        fill_rect(g_fb,73,y+6,8,8,over ? RGB565(104,224,128) : step ? RGB565(252,206,78) : RGB565(82,88,102));
        draw_role_text(g_fb,88,y+2,360,cw_label(&tale->name),t==cw.tale_row ? P->focus : over ? P->positive : P->text,TYPE_META);
        if (cw.errands.track==t+1) draw_role_text(g_fb,440,y+2,80,cw_lang("Seguindo","Tracked"),P->positive,TYPE_META);
        draw_role_text(g_fb,532,y+2,40,mark,P->text2,TYPE_META);
    }
    CwTaleStep *next=cw_tale_step(cw.tale_row);
    if (next) draw_role_wrapped_clean(g_fb,72,318,492,2,cw_label(&next->hint),P->text,TYPE_BODY,314,362);
}

/* Quest timeline tab inside Notebook (8 story missions starting with Mortal Kombat at CSU + Live Procedural Random Quest!) */
static void cw_book_quests(const CuratorPalette *P) {
    if (cw.quest_page) { cw_book_tales(P); return; }
    draw_role_text(g_fb, 72, 112, 340,
                   cw_lang("Missões · História & Aleatórias", "Quests · Story & Random"),
                   P->accent, TYPE_ACTION);
    int st[8];
    st[0] = (cw.prog.owned_pirate & (1u << 31)) ? 2 : 1; /* Mission #1: Mortal Kombat at CSU Square! */
    st[1] = cw.pos.stage >= 2 ? 2 : (cw.pos.stage >= 1 ? 1 : 0);
    st[2] = cw_has_flag(4) ? 2 : (cw_has_flag(1) ? 1 : 0);
    st[3] = cw_has_flag(6) ? 2 : (cw_has_flag(5) ? 1 : 0);
    st[4] = cw_has_flag(9) ? 2 : ((cw_has_flag(7) || cw_has_flag(8)) ? 1 : 0);
    st[5] = cw_has_flag(11) ? 2 : (cw_has_flag(10) ? 1 : 0);
    st[6] = cw_has_flag(13) ? 2 : (cw_has_flag(12) ? 1 : 0);
    st[7] = cw_has_flag(15) ? 2 : (cw_has_flag(14) ? 1 : 0);

    static const struct { const char *pt, *en, *where_pt, *where_en; } q[8] = {
        {"1. Mortal Kombat na Praça do CSU!",  "1. Mortal Kombat at CSU Square!",  "Praça do CSU -> Téo",        "CSU Square -> Téo"},
        {"A Corrida da Vó (Top Gear)",       "Grandma's Race (Top Gear)",      "Locadora -> Vó Lia",         "Rebobina -> Lia"},
        {"A Fita Perdida (Streets of Rage)", "The Lost Tape (Streets of Rage)","Dito -> Mercado -> Box",      "Dito -> Market -> Stall"},
        {"Chiado no Rádio (F-Zero)",         "Radio Static (F-Zero)",          "Padaria -> Eletrônica",      "Bakery -> Electronics"},
        {"Caça ao Tesouro (Bomberman 2)",    "Treasure Hunt (Bomberman 2)",    "Escola + Oficina -> Venda",  "School + Shop -> Store"},
        {"Feira da Cajuína (Mario Kart)",    "Market Cajuína (Mario Kart)",    "Feira -> Comercial",         "Market -> General Store"},
        {"Sol de 40°C (Sunset Riders)",      "40C Sun (Sunset Riders)",        "Banca -> Farmácia",          "Newsstand -> Pharmacy"},
        {"Segredo da Mangueira (Chrono)",    "Mango Tree Secret (Chrono)",     "Mercado Púb. -> Praça",      "Market Hall -> Square"}
    };
    int done_cnt = 0;
    for (int i = 0; i < 8; i++) if (st[i] == 2) done_cnt++;
    for (int i = 0; i < 8; i++) {
        int by = 134 + i * 21;
        uint16_t bg = st[i] == 2 ? RGB565(34, 54, 44) : st[i] == 1 ? P->raised : RGB565(28, 32, 42);
        uint16_t dot = st[i] == 2 ? RGB565(104, 224, 128) : st[i] == 1 ? RGB565(252, 206, 78) : RGB565(82, 88, 102);
        fill_rect(g_fb, 66, by, 508, 19, bg);
        fill_rect(g_fb, 73, by + 5, 8, 8, dot);
        draw_role_text(g_fb, 88, by + 1, 290, cw_lang(q[i].pt, q[i].en),
                       st[i] == 2 ? P->positive : (st[i] == 1 ? P->focus : P->text), TYPE_META);
        draw_role_text(g_fb, 384, by + 1, 184, cw_lang(q[i].where_pt, q[i].where_en), P->text2, TYPE_META);
    }

    /* Highlighted Active Procedural Random Quest Card + Pocket Money (R$) */
    char rqt[80], rqh[96];
    cw_rq_describe(rqt, sizeof(rqt), rqh, sizeof(rqh));
    fill_rect(g_fb, 66, 308, 508, 48, RGB565(242, 192, 74));
    fill_rect(g_fb, 68, 310, 504, 44, RGB565(30, 44, 58));
    draw_role_text(g_fb, 76, 314, 320, rqt, RGB565(255, 228, 104), TYPE_META);
    draw_role_text(g_fb, 396, 314, 170, cw_lang("X: Nova Missão", "X: Reroll Quest"), P->accent, TYPE_META);
    draw_role_text(g_fb, 76, 333, 490, rqh, P->text, TYPE_META);

    char sum[96];
    snprintf(sum, sizeof(sum), cw_lang("R$%u · Side: %u · Hist: %d/8", "R$%u · Side: %u · Main: %d/8"),
             (unsigned)cw.prog.reais, (unsigned)cw.prog.rq_done, done_cnt);
    draw_role_text(g_fb, 384, 114, 192, sum, P->focus, TYPE_META);
}

/* Parent outdoor block for indoor rooms (precomputed in CwRoomMeta!) */
static int cw_parent_street(int room) {
    if (!cw.pack || room < 0 || room >= cw.pack->room_count) return 0;
    if (cw_shared(room) && cw.back.household) return cw.back.room;
    return cw.pack->meta[room].parent;
}

/* Sleek, compact, translucent cartographic radar in bottom-right corner (toggled with R).
 * Never overlaps storefronts or roofs; shows crisp streets, sidewalks, shops, N/S/E/W exits,
 * live cars, NPCs, and a glowing directional player marker. */
static void cw_draw_minimap(const CuratorPalette *P) {
    (void)P;
    const CwMap *m = cw_map();
    if (m->indoor || cw.minimap_off) return;

    int scale = 2;
    int mw = m->cols * scale;  /* 80 px */
    int mh = m->rows * scale;  /* 48 or 60 px */
    int pad = 5;
    int hdr = 11;
    int box_w = mw + pad * 2;
    int box_h = mh + pad * 2 + hdr;
    int bx = C_W - box_w - 10;
    int by = C_H - box_h - 10;
    int x0 = bx + pad;
    int y0 = by + hdr + pad - 2;

    /* Translucent dark slate card with subtle warm-gold cartographic hairline border */
    cw_blend_rect(bx + 2, by + 2, box_w, box_h, RGB565(8, 10, 16), 115); /* soft drop shadow */
    cw_blend_rect(bx, by, box_w, box_h, RGB565(20, 24, 34), 210);
    uint16_t rim_out = RGB565(212, 178, 114);
    uint16_t rim_in  = RGB565(42, 48, 64);
    fill_rect(g_fb, bx + 1, by, box_w - 2, 1, rim_out);
    fill_rect(g_fb, bx + 1, by + box_h - 1, box_w - 2, 1, rim_out);
    fill_rect(g_fb, bx, by + 1, 1, box_h - 2, rim_out);
    fill_rect(g_fb, bx + box_w - 1, by + 1, 1, box_h - 2, rim_out);
    fill_rect(g_fb, bx + 1, by + 1, box_w - 2, 1, rim_in);
    fill_rect(g_fb, bx + 1, by + hdr, box_w - 2, 1, RGB565(56, 64, 82));

    /* Tiny crisp pixel "N" compass glyph (top-left of header) */
    {
        uint16_t ng = RGB565(250, 214, 104);
        int nx = bx + 6, ny = by + 3;
        fill_rect(g_fb, nx, ny, 1, 5, ng);
        fill_rect(g_fb, nx + 1, ny + 1, 1, 1, ng);
        fill_rect(g_fb, nx + 2, ny + 2, 1, 1, ng);
        fill_rect(g_fb, nx + 3, ny, 1, 5, ng);
        /* Tiny north-pointer triangle next to N */
        fill_rect(g_fb, nx + 7, ny, 1, 1, RGB565(242, 110, 82));
        fill_rect(g_fb, nx + 6, ny + 1, 3, 2, RGB565(242, 110, 82));
        fill_rect(g_fb, nx + 7, ny + 3, 1, 2, RGB565(176, 186, 206));
        /* Weather/time indicator gem beside compass (rain=cyan, heat=ember, night=violet, day=gold) */
        int hr = (cw.minute / 60) % 24;
        uint16_t wc = cw_rain(m) ? RGB565(98, 224, 248) :
                      cw_heat_level(m) >= 2 ? RGB565(255, 134, 62) :
                      (hr >= 19 || hr < 6) ? RGB565(158, 146, 248) : RGB565(255, 224, 96);
        fill_rect(g_fb, nx + 13, ny + 1, 3, 3, wc);
    }

    /* Detect N/S/E/W street connections to light up compass indicators in header */
    int has_n = 0, has_s = 0, has_w = 0, has_e = 0;
    for (int i = 0; i < CW_DOORS; i++) {
        const CwDoor *d = &m->doors[i];
        if (!d->w || d->room >= cw.pack->room_count || cw.pack->meta[d->room].indoor) continue;
        if (d->x == 0) has_w = 1;
        else if (d->x >= m->cols - 1) has_e = 1;
        else if (d->h == 1 && d->y <= 11) has_n = 1;
        else if (d->h == 1 && d->y >= m->rows - 2) has_s = 1;
    }
    has_s |= m->near[0];
    has_n |= m->near[1];
    has_e |= m->near[2];
    has_w |= m->near[3];
    /* Mini 4-way diamond indicator in header center */
    {
        int cx = bx + box_w / 2, cy = by + 5;
        uint16_t on = RGB565(98, 232, 224), off = RGB565(56, 62, 76);
        fill_rect(g_fb, cx - 1, cy - 3, 2, 2, has_n ? on : off);
        fill_rect(g_fb, cx - 1, cy + 1, 2, 2, has_s ? on : off);
        fill_rect(g_fb, cx - 4, cy - 1, 2, 2, has_w ? on : off);
        fill_rect(g_fb, cx + 2, cy - 1, 2, 2, has_e ? on : off);
    }
    /* Tiny "R" toggle glyph on header right */
    {
        uint16_t rg = RGB565(168, 178, 198);
        int rx = bx + box_w - 9, ry = by + 3;
        fill_rect(g_fb, rx, ry, 1, 5, rg);
        fill_rect(g_fb, rx + 1, ry, 2, 1, rg);
        fill_rect(g_fb, rx + 3, ry + 1, 1, 1, rg);
        fill_rect(g_fb, rx + 1, ry + 2, 2, 1, rg);
        fill_rect(g_fb, rx + 2, ry + 3, 1, 1, rg);
        fill_rect(g_fb, rx + 3, ry + 4, 1, 1, rg);
    }

    /* Over a joined side the land goes on: there the map slides along with you. */
    int from_x = cw.pos.x - m->cols / 2, from_y = cw.pos.y - m->rows / 2;
    if ((from_x < 0 && !m->near[3]) || (from_x > 0 && !m->near[2])) from_x = 0;
    if ((from_y < 0 && !m->near[1]) || (from_y > 0 && !m->near[0])) from_y = 0;

    /* Crisp cartographic map surface */
    for (int v = 0; v < m->rows; v++) {
        for (int u = 0; u < m->cols; u++) {
            int x = u + from_x, y = v + from_y;
            const CwSection *part = cw_joined() ? cw_land_at(&x, &y) : &cw.land[CW_HERE];
            if (!part) continue;
            m = &part->map;
            uint8_t f = m->floor[y][x] & 3;
            uint16_t col;
            if (!f) {
                int water = cw_water(m, x, y);
                if (water) col = water == 2 ? RGB565(84, 124, 118) : RGB565(46, 136, 166);
                else if (y < 6) col = RGB565(34, 42, 58);
                else if (y > 12 && y < m->rows - 4 && x > 4 && x < m->cols - 5) col = RGB565(58, 108, 72);
                else col = RGB565(72, 58, 66);
            } else if (f == 2) {
                col = RGB565(52, 58, 70); /* clean charcoal asphalt */
            } else if (f == 3) {
                col = RGB565(222, 214, 194); /* crisp crosswalk */
            } else {
                col = RGB565(188, 172, 142); /* warm sandstone sidewalk */
            }
            fill_rect(g_fb, x0 + u * scale, y0 + v * scale, scale, scale, col);
            /* Subtle road centerline dash */
            if (f == 2 && (x & 3) < 2 && y > 0 && y < m->rows - 1 &&
                (m->floor[y - 1][x] & 3) == 2 && (m->floor[y + 1][x] & 3) == 2) {
                g_fb[(y0 + v * scale) * C_W + (x0 + u * scale)] = RGB565(118, 126, 142);
            }
        }
    }
    m = cw_map();

    /* Subtle map inner frame */
    fill_rect(g_fb, x0 - 1, y0 - 1, mw + 2, 1, RGB565(46, 52, 68));
    fill_rect(g_fb, x0 - 1, y0 + mh, mw + 2, 1, RGB565(46, 52, 68));
    fill_rect(g_fb, x0 - 1, y0, 1, mh, RGB565(46, 52, 68));
    fill_rect(g_fb, x0 + mw, y0, 1, mh, RGB565(46, 52, 68));

    /* Doors: warm gold shop entrances, pulsing turquoise street exits */
    int pulse = (cw.anim_frame / 16) & 1;
    for (int i = 0; i < 9 * CW_DOORS; i++) {
        int k = i / CW_DOORS;
        const CwDoor *d = &cw.land[k].map.doors[i % CW_DOORS];
        if (cw.land[k].room < 0 || !d->w || d->room >= cw.pack->room_count) continue;
        int x = d->x - from_x + (k % 3 - 1) * CW_MAX_COLS, y = d->y - from_y + (k / 3 - 1) * CW_MAX_ROWS;
        if ((unsigned)x >= m->cols || (unsigned)y >= m->rows) continue;
        int indoor = cw.pack->meta[d->room].indoor;
        if (cw_shared(d->room)) continue; /* Every house opens; the map keeps to the places with a name. */
        uint16_t dc = indoor ? RGB565(255, 202, 76) :
                      (pulse ? RGB565(104, 242, 232) : RGB565(64, 194, 196));
        int dw = d->w * scale, dh = d->h * scale;
        if (k == CW_HERE && i % CW_DOORS == cw.way_door) {
            dc = pulse ? P->positive : RGB565(255, 255, 255);
            dw = dw < 5 ? 5 : dw;
            dh = dh < 5 ? 5 : dh;
        }
        fill_rect(g_fb, x0 + x * scale, y0 + y * scale, dw < 3 ? 3 : dw, dh < 3 ? 3 : dh, dc);
    }
    if (cw.way_door >= CW_DOORS) { /* The way goes on over a joined side. */
        int x, y;
        cw_seam(cw.way_door - CW_DOORS, &x, &y);
        fill_rect(g_fb, x0 + (x - from_x) * scale - 1, y0 + (y - from_y) * scale - 1, 5, 5, pulse ? P->positive : RGB565(255, 255, 255));
    }

    /* Live cars (sleek coral pips) */
    for (int i = 0; i < CW_TRAFFIC; i++) {
        if (!cw.traffic[i].active) continue;
        int cx = (cw.traffic[i].x * scale) / 32 - 1 - from_x * scale;
        int cy = (cw.traffic[i].y * scale) / 32 - 1 - from_y * scale;
        if (cx >= 0 && cx < mw - 3 && cy >= 0 && cy < mh - 1)
            fill_rect(g_fb, x0 + cx, y0 + cy, 4, 2, RGB565(242, 108, 84));
    }

    /* Active NPCs (crisp sky-blue pips) */
    for (int i = 0; i < CW_SPOTS; i++) {
        const CwSpot *s = &m->spots[i];
        if (!s->sprite_base || s->sprite_base == CW_FOLK || !cw_spot_active_now(s)) continue;
        int nx = x0 + (cw.npc[i].x - from_x) * scale;
        int ny = y0 + (cw.npc[i].y - from_y) * scale;
        if (nx >= x0 && nx < x0 + mw - 1 && ny >= y0 && ny < y0 + mh - 1)
            fill_rect(g_fb, nx, ny, 2, 2, RGB565(102, 204, 255));
    }

    /* Crisp white-outlined sunlit-gold player marker */
    {
        int px = x0 + (cw.pos.x - from_x) * scale;
        int py = y0 + (cw.pos.y - from_y) * scale;
        uint16_t core = pulse ? RGB565(255, 238, 86) : RGB565(255, 168, 52);
        fill_rect(g_fb, px - 1, py - 1, 4, 4, RGB565(255, 255, 255));
        fill_rect(g_fb, px, py, 2, 2, core);
        /* Tiny facing tick */
        int fx = px + cw_dx[cw.pos.dir] * 2;
        int fy = py + cw_dy[cw.pos.dir] * 2;
        if (fx >= x0 && fx < x0 + mw - 1 && fy >= y0 && fy < y0 + mh - 1)
            fill_rect(g_fb, fx, fy, 2, 2, RGB565(255, 246, 152));
    }

    /* 1993 DOOM Secret Radar: pulse an emerald beacon dot in header when current room holds an uncollected Relic! */
    if (cw_hist_has(4) && pulse) {
        int nxt = cw_hist_next_relic();
        if (nxt >= 0) {
            fill_rect(g_fb, bx + box_w - 17, by + 3, 4, 4, RGB565(92, 244, 152));
        }
    }
}

/* Full 32-Room Teresina 1996 Map (Page 1: Parque Piauí, Page 2: Wider Teresina & Bus 706!) */
static void cw_book_map(const CuratorPalette *P) {
    int cur = cw_parent_street(cw.pos.room);
    int in_parque = (cur < 24 || (cur >= 32 && cur <= 37) || cur == 60 || cur == 61 || cur == 71 ||
                     cur == 80 || cur == 81 || cur == 82 || cur == 83 || cur == 86 || cur == 87 || cur == 90);
    int page = (cw.map_page ^ (in_parque ? 0 : 1)) & 1;

    draw_role_text(g_fb, 72, 114, 340,
                   page ? cw_lang("Teresina 1996 · 2 Rios, Pontes & Ônibus", "Teresina 1996 · Rivers, Bridges & Bus")
                        : cw_lang("Parque Piauí · Norte, Praça & Sul", "Parque Piauí · North, Square & South"),
                   P->accent, TYPE_ACTION);
    draw_role_text(g_fb, 412, 116, 166,
                   cw_lang(page ? "Cidade (L/R: Bairro)" : "Bairro (L/R: Cidade)",
                           page ? "City (L/R: Hood)" : "Hood (L/R: City)"),
                   P->text2, TYPE_META);

    fill_rect(g_fb, 62, 134, 516, 194, RGB565(22, 26, 36));
    fill_rect(g_fb, 63, 135, 514, 192, RGB565(26, 31, 42));

    if (page == 1) {
        /* Page 2: Full 72-Room Teresina 1996 City Map (Parnaíba + Poty Rivers, 4 Bridges & 16 Bus Stops!) */
        static const struct {
            uint8_t room;
            int x, y, w, h;
            const char *pt, *en, *sub;
        } city[18] = {
            /* Row 0: North, Historic Centro & UFPI */
            {64,  68, 138, 74, 34, "P.Metál.",   "Steel Br.",  "Parnaíba"},
            {57, 148, 138, 82, 34, "Theatro 4S", "Theater 4S", "Catedral"},
            {51, 236, 138, 82, 34, "S.Benedito", "S.Benedito", "Karnak"},
            {30, 338, 138, 72, 34, "Pqe Cid.",   "City Park",  "Aerop."},
            {42, 416, 138, 76, 34, "Encontro",   "Rivers Pk",  "Poti 401"},
            {69, 498, 138, 72, 34, "UFPI",       "UFPI",       "Ininga"},

            /* Row 1: Main East-West Spine (Centro -> Frei Serafim -> Ponte Poty -> Beira-Rio -> Zona Leste -> Potycabana) */
            {24,  68, 184, 80, 36, "Centro",     "Downtown",   "M.Centr."},
            {27, 154, 184, 82, 36, "Frei Seraf.", "Frei Seraf.", "Sorvet."},
            {44, 242, 184, 72, 36, "P. do Poty", "Poty Br.",   "Rio Poty"},
            {29, 320, 184, 80, 36, "Beira-Rio",  "Poty Shore", "Raul L."},
            {49, 406, 184, 78, 36, "Z. Leste",   "East Side",  "Shopping"},
            {67, 490, 184, 80, 36, "Potycab.",   "Potycab.",   "Orla 405"},

            /* Row 2: South Zone (Promorar <-> Saci <-> Parque Piauí <-> Albertão/P.Wall Ferraz <-> Lourival <-> Rodoviária) */
            {47,  68, 244, 76, 38, "Promorar",   "Promorar",   "Term."},
            {45, 150, 244, 72, 38, "Saci",       "Saci",       "Praça"},
            {20, 228, 244, 88, 38, "Pqe Piauí",  "Pqe Piauí",  "CSU · Tio"},
            {38, 322, 244, 78, 38, "Albertão",   "Albertão",   "Hospital"},
            {52, 406, 244, 78, 38, "Lourival",   "Lourival",   "B.Vista"},
            {59, 490, 244, 80, 38, "Rodoviária", "Bus Term.",  "Dirceu"}
        };

        /* Rio Parnaíba strip on West + Rio Poty bisecting Centro/Sul from Zona Leste */
        fill_rect(g_fb, 64, 136, 5, 92, RGB565(74, 118, 112));
        fill_rect(g_fb, 272, 136, 10, 106, RGB565(38, 126, 154));

        /* Walking avenues */
        uint16_t walk = RGB565(104, 114, 132);
        for (int i = 0; i < 5; i++) fill_rect(g_fb, city[6 + i].x + city[6 + i].w, 200, 6, 4, walk);
        for (int i = 0; i < 5; i++) fill_rect(g_fb, city[12 + i].x + city[12 + i].w, 261, 6, 4, walk);
        fill_rect(g_fb, 104, 172, 4, 12, walk);  /* P.Metalica <-> Centro */
        fill_rect(g_fb, 188, 172, 4, 12, walk);  /* Theatro <-> Centro/Frei */
        fill_rect(g_fb, 254, 172, 4, 12, walk);  /* S.Benedito <-> Frei */
        fill_rect(g_fb, 366, 172, 4, 12, walk);  /* Pqe Cidade <-> Beira-Rio */
        fill_rect(g_fb, 410, 153, 6, 4, walk);   /* Pqe Cidade <-> Encontro */
        fill_rect(g_fb, 492, 153, 6, 4, walk);   /* Encontro <-> UFPI */
        fill_rect(g_fb, 530, 172, 4, 12, walk);  /* UFPI <-> Z.Leste/Potycabana */

        /* Golden Bus 706 / 401 / 405 transit trunk */
        uint16_t bus_c = RGB565(248, 198, 62);
        fill_rect(g_fb, 106, 229, 424, 4, bus_c);
        fill_rect(g_fb, 106, 220, 4, 24, bus_c);
        fill_rect(g_fb, 270, 220, 4, 24, bus_c);
        fill_rect(g_fb, 360, 220, 4, 24, bus_c);
        fill_rect(g_fb, 526, 220, 4, 24, bus_c);
        draw_role_text(g_fb, 72, 294, 500,
                       cw_lang("96 Locais · Corsa 96 · Shows ao Vivo · Escola · 5 Locadoras · Fitas Dom.",
                               "96 Places · 96 Corsa · Live Concerts · School · 5 Video Shops · Bootlegs"),
                       RGB565(252, 218, 102), TYPE_META);

        for (int pass = 0; pass < 18; pass++) {
            int r = city[pass].room;
            int bx = city[pass].x, by = city[pass].y, bw = city[pass].w, bh = city[pass].h;
            int here = (r == 20) ? in_parque :
                       (r == 24) ? (cur == 24 || cur == 40 || cur == 62 || cur == 74 || cur == 94) :
                       (r == 57) ? (cur == 57 || cur == 65 || cur == 89 || cur == 91) :
                       (r == 51) ? (cur == 51 || cur == 72) :
                       (r == 30) ? (cur == 30 || cur == 76 || cur == 95) :
                       (r == 69) ? (cur == 69 || cur == 92) :
                       (r == 67) ? (cur == 67 || cur == 88) :
                       (r == 45) ? (cur == 45 || cur == 78) :
                       (r == 59) ? (cur == 59 || cur == 79 || cur == 93) :
                       (r == 38) ? (cur == 38 || cur == 66 || cur == 84 || cur == 85) :
                       (r == 52) ? (cur == 52 || cur == 54) :
                       (r == 49) ? (cur == 49 || cur == 56) : (cur == r);
            int visited = (r == 20) ? 1 :
                          (r == 24) ? (cw_is_visited(24) || cw_is_visited(40) || cw_is_visited(62) || cw_is_visited(74) || cw_is_visited(94)) :
                          (r == 57) ? (cw_is_visited(57) || cw_is_visited(65) || cw_is_visited(89) || cw_is_visited(91)) :
                          (r == 51) ? (cw_is_visited(51) || cw_is_visited(72)) :
                          (r == 30) ? (cw_is_visited(30) || cw_is_visited(76) || cw_is_visited(95)) :
                          (r == 69) ? (cw_is_visited(69) || cw_is_visited(92)) :
                          (r == 67) ? (cw_is_visited(67) || cw_is_visited(88)) :
                          (r == 45) ? (cw_is_visited(45) || cw_is_visited(78)) :
                          (r == 59) ? (cw_is_visited(59) || cw_is_visited(79) || cw_is_visited(93)) :
                          (r == 38) ? (cw_is_visited(38) || cw_is_visited(66) || cw_is_visited(84) || cw_is_visited(85)) :
                          (r == 52) ? (cw_is_visited(52) || cw_is_visited(54)) :
                          (r == 49) ? (cw_is_visited(49) || cw_is_visited(56)) : cw_is_visited(r);
            int is_park = (r == 29 || r == 30 || r == 42 || r == 38 || r == 44 || r == 64 || r == 67);
            uint16_t border = here ? P->focus : (visited ? (is_park ? RGB565(98, 204, 128) : P->accent) : RGB565(74, 82, 98));
            uint16_t fill = here ? P->raised : (visited ? (is_park ? RGB565(34, 58, 46) : RGB565(38, 50, 66)) : RGB565(30, 34, 46));
            fill_rect(g_fb, bx, by, bw, bh, border);
            fill_rect(g_fb, bx + 1, by + 1, bw - 2, bh - 2, fill);
            draw_role_text(g_fb, bx + 4, by + 2, bw - 8, cw_lang(city[pass].pt, city[pass].en),
                           here ? P->focus : (visited ? P->text : P->text2), TYPE_META);
            draw_role_text(g_fb, bx + 4, by + 16, bw - 8, city[pass].sub, RGB565(146, 156, 174), TYPE_META);
            if (here && ((cw.anim_frame / 14) & 1))
                fill_rect(g_fb, bx + bw - 7, by + 4, 4, 4, RGB565(255, 224, 92));
        }
        char stats[112];
        int vis = cw_visited_count();
        snprintf(stats, sizeof(stats), cw_lang("Teresina: %d/%d locais · Atual: %s",
                                               "Teresina: %d/%d places · Here: %s"),
                 vis, cw_places(), cw_label(&cw_map()->name));
        draw_role_text(g_fb, 66, 330, 508, stats, P->text, TYPE_META);
        return;
    }

    /* All 17 outdoor Parque Piauí streets arranged in real Google Maps N/S/E/W layout! */
    static const struct {
        uint8_t room;
        int x, y, w, h;
        const char *pt, *en, *sub;
    } nodes[17] = {
        {71,  68, 140,  76, 35, "Integr.",      "Integr.",     "706"},
        {34, 150, 140,  78, 35, "BR-316",       "BR-316",      "Wall F."},
        {20, 234, 140,  94, 35, "Parada 706",   "Bus Stop",    "Ônibus"},
        {19, 334, 140, 114, 35, "Celso Pinh.",  "Celso Pin.",  "Lanchon."},
        {32, 454, 140, 116, 35, "Walfrido S.",  "Walfrido",    "Armazém"},

        { 5, 118, 187, 126, 35, "Mercado",      "Market",      "Mercado Púb."},
        { 4, 256, 187, 134, 35, "Av. Juarez",   "Juarez Ave",  "5 Lojas"},
        { 0, 402, 187, 168, 35, "Pça Faveira",  "Faveira Sq",  "Casa · Loc · Vó"},

        {35,  68, 234,  62, 35, "Alcid.",       "Alcid.",      "Q.49"},
        {11, 135, 234,  52, 35, "Q.33",         "B.33",        "Frutas"},
        { 8, 192, 234,  52, 35, "Q.30",         "B.30",        "Ofic."},
        {21, 249, 234,  62, 35, "15 Nov",       "15 Nov",      "Sul"},
        { 9, 316, 234,  52, 35, "Q.27",         "B.27",        "Venda"},
        {10, 373, 234,  58, 35, "Anton.",       "Anton.",      "Escola"},
        {36, 436, 234,  62, 35, "Rondon",       "Rondon",      "S.José"},
        {60, 503, 234,  67, 35, "Paróq.",       "Parish",      "Igreja"},

        {22, 248, 281, 240, 35, "Quadra 61 · Campinho", "Block 61 · Field", "Futebol · Terra"}
    };

    /* Road corridors (horizontal avenues + vertical N/S cross-streets!) */
    uint16_t road = RGB565(96, 104, 120);
    fill_rect(g_fb, 144, 155, 6, 5, road);     /* integr <-> br316 */
    fill_rect(g_fb, 228, 155, 6, 5, road);     /* br316 <-> parada */
    fill_rect(g_fb, 328, 155, 6, 5, road);     /* parada <-> celso */
    fill_rect(g_fb, 448, 155, 6, 5, road);     /* celso <-> walfrido */
    fill_rect(g_fb, 244, 202, 12, 5, road);    /* mercado <-> juarez */
    fill_rect(g_fb, 390, 202, 12, 5, road);    /* juarez <-> vila */
    for (int i = 8; i < 15; i++) fill_rect(g_fb, nodes[i].x + nodes[i].w, 250, 5, 4, road);
    /* Vertical N/S links */
    fill_rect(g_fb, 166, 175, 5, 59, road);    /* br316 <-> alcides */
    fill_rect(g_fb, 240, 175, 5, 12, road);    /* parada <-> mercado */
    fill_rect(g_fb, 356, 175, 5, 12, road);    /* celso <-> juarez */
    fill_rect(g_fb, 424, 175, 5, 12, road);    /* celso <-> vila */
    fill_rect(g_fb, 476, 175, 5, 59, road);    /* walfrido <-> rondon */
    fill_rect(g_fb, 176, 222, 5, 12, road);    /* mercado <-> q33 */
    fill_rect(g_fb, 290, 222, 5, 12, road);    /* vila <-> rua_sul */
    fill_rect(g_fb, 290, 269, 5, 12, road);    /* rua_sul <-> praca_sul */
    fill_rect(g_fb, 408, 269, 5, 12, road);    /* antonieta <-> praca_sul */

    int q_mark[CW_ROOMS] = {0};
    if (cw.pos.stage < 2) q_mark[0] = 1;
    if (!cw_has_flag(4))  { q_mark[0] = 1; q_mark[5] = 1; }
    if (!cw_has_flag(6))  q_mark[4] = 1;
    if (!cw_has_flag(9))  { q_mark[10] = 1; q_mark[8] = 1; q_mark[9] = 1; }
    if (!cw_has_flag(11)) { q_mark[5] = 1; q_mark[4] = 1; }
    if (!cw_has_flag(13)) q_mark[4] = 1;
    if (!cw_has_flag(15)) { q_mark[5] = 1; q_mark[0] = 1; }

    for (int i = 0; i < 17; i++) {
        int r = nodes[i].room;
        int visited = cw_is_visited(r);
        int here = (cur == r);
        int is_park = (r == 0 || r == 22);
        uint16_t border = here ? P->focus : (visited ? (is_park ? RGB565(98, 204, 128) : P->accent) : RGB565(74, 82, 98));
        uint16_t fill = here ? P->raised :
                        (visited ? (is_park ? RGB565(34, 58, 46) : RGB565(38, 50, 66)) : RGB565(30, 34, 46));
        fill_rect(g_fb, nodes[i].x, nodes[i].y, nodes[i].w, nodes[i].h, border);
        fill_rect(g_fb, nodes[i].x + 1, nodes[i].y + 1, nodes[i].w - 2, nodes[i].h - 2, fill);
        draw_role_text(g_fb, nodes[i].x + 4, nodes[i].y + 2, nodes[i].w - 8,
                       cw_lang(nodes[i].pt, nodes[i].en), here ? P->focus : (visited ? P->text : P->text2), TYPE_META);
        draw_role_text(g_fb, nodes[i].x + 4, nodes[i].y + 16, nodes[i].w - 8,
                       nodes[i].sub, RGB565(146, 156, 174), TYPE_META);
        if (here && ((cw.anim_frame / 14) & 1)) {
            fill_rect(g_fb, nodes[i].x + nodes[i].w - 10, nodes[i].y + 4, 6, 6, RGB565(255, 224, 92));
        } else if (q_mark[r] && !here) {
            fill_rect(g_fb, nodes[i].x + nodes[i].w - 8, nodes[i].y + 4, 4, 4, RGB565(252, 186, 72));
        }
    }
    char stats[112];
    int vis = cw_visited_count();
    snprintf(stats, sizeof(stats), cw_lang("Locais: %d/%d · Atual: %s · N/S/L/O contínuo",
                                           "Places: %d/%d · Here: %s · Full N/S/E/W"),
             vis, cw_places(), cw_label(&cw_map()->name));
    draw_role_text(g_fb, 66, 330, 508, stats, P->text, TYPE_META);
}

/* Achievements list inside Notebook tab 3 */
static void cw_book_achievements(const CuratorPalette *P) {
    int done = cw_popcount32(cw.prog.achievements);
    char hdr[64];
    snprintf(hdr, sizeof(hdr), cw_lang("Conquistas do Bairro (%d/%d)", "Neighborhood Achievements (%d/%d)"), done, CW_ACH_COUNT);
    draw_role_text(g_fb, 72, 124, 490, hdr, P->accent, TYPE_ACTION);
    int page = cw.ach_page & 1;
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 2; col++) {
            int idx = page * 8 + row * 2 + col;
            int unlocked = (cw.prog.achievements & (1u << idx)) != 0;
            int bx = 66 + col * 256;
            int by = 158 + row * 42;
            fill_rect(g_fb, bx, by, 246, 36, unlocked ? P->raised : RGB565(28, 32, 42));
            fill_rect(g_fb, bx + 6, by + 11, 12, 12, unlocked ? RGB565(252, 206, 78) : RGB565(72, 76, 90));
            draw_role_text(g_fb, bx + 24, by + 3, 216,
                           cw_lang(cw_ach_table[idx].pt_name, cw_ach_table[idx].en_name),
                           unlocked ? P->focus : P->text2, TYPE_META);
            draw_role_text(g_fb, bx + 24, by + 19, 216,
                           cw_lang(cw_ach_table[idx].pt_desc, cw_ach_table[idx].en_desc),
                           unlocked ? P->text : RGB565(108, 114, 128), TYPE_META);
        }
    }
    char pg[48];
    snprintf(pg, sizeof(pg), cw_lang("Página %d/2 (L/R troca)", "Page %d/2 (L/R switches)"), page + 1);
    draw_role_text(g_fb, 72, 334, 490, pg, P->text2, TYPE_META);
}
