/* What people say about themselves and about what is going on around them. The lines are in curator-world/world/falas.json
 * and sayings.py packs them. A press says a line at the edge of the screen; insisting opens a box with something to decide.
 * Some questions are remembered for good, by the person who asked. */
enum { CW_ASK=CW_NODES-1, CW_SCRATCH=sizeof(((CwPack*)0)->strings)-4096 }; /* the box borrows the last node and the last page of text */
enum { CW_REMARK, CW_CHOICE, CW_QUESTION, CW_CALL, CW_KNOCK, CW_HELLO }; /* kinds: when spoken to, with two answers, with two answers to remember, unasked, from behind a door, when greeted */
enum { CW_ACT_NONE, CW_ACT_PLAY, CW_ACT_FIND, CW_ACT_COIN };
/* Facts about the speaker. sayings.py lists them in the same order. */
enum { CW_V_KID, CW_V_ADULT, CW_V_OLD, CW_V_MAN, CW_V_WOMAN, CW_V_BRAZIL, CW_V_JAPAN, CW_V_USA, CW_V_VISITOR, CW_V_LOCAL, CW_V_BASIC=CW_V_LOCAL,
       CW_V_FAN, CW_V_KIN_HERE, CW_V_KIN_OUT, CW_V_NEW, CW_V_KNOWN, CW_V_SENT, CW_V_FOUND, CW_V_WORKS, CW_V_STUDIES, CW_V_SHOPS, CW_V_STROLLS,
       CW_V_PRAYS, CW_V_BUYS, CW_V_RESTS, CW_V_BUS, CW_V_KERB, CW_V_GROUP, CW_V_RUN, CW_V_CLOSE, CW_V_KIN, CW_V_JOB,
       CW_V_BACK /* just played something */, CW_V_SAME /* and it is their favourite */, CW_V_RIVAL /* on the other console */, CW_V_OWN /* on theirs */,
       CW_V_TASTE, CW_V_KINMET /* the family has talked about you */, CW_V_THERE, CW_V_KIN_LOOSE /* out, and not at work or school */,
       CW_V_CLUE /* a hero has not told theirs yet */, CW_V_LIA /* enough of them have */, CW_V_AGAIN /* greeted over and over */,
       CW_V_SAID_PT, CW_V_SAID_JP, CW_V_SAID_EN /* greeted in the language of another country */ };
enum { CW_TOLD = 128, CW_DONE = 64, CW_CLUES = 4 }; /* in CwMet.met: the clue was told, the story is over; how many clues give the mystery away */
#define CW_BIT(fact) ((uint64_t)1 << (fact))
static uint64_t cw_mine(const CwSaying *v) { return v->mine[0] | (uint64_t)v->mine[1] << 32; }

/* Consoles by catalogue name, then as people call them in each country. */
static const char *const cw_consoles[7][4] = {
    {"nes", "Nintendinho", "Famicom", "NES"}, {"SMS", "Master System", "Mark III", "Master System"},
    {"snes", "Super Nintendo", "Super Famicom", "Super Nintendo"}, {"sega", "Mega Drive", "Mega Drive", "Genesis"},
    {"gb", "Game Boy", "Game Boy", "Game Boy"}, {"gg", "Game Gear", "Game Gear", "Game Gear"}, {"32x", "32X", "Super 32X", "32X"}};
static const char *const cw_tastes[8][3] = {
    {"Platform", "jogo de plataforma", "platform games"}, {"Racing", "jogo de corrida", "racing games"}, {"Sport", "jogo de esporte", "sports games"},
    {"Role", "RPG", "RPGs"}, {"Fight", "jogo de luta", "fighting games"}, {"Puzzle", "quebra-cabeça", "puzzle games"},
    {"Shoot", "jogo de nave", "shooters"}, {"Adventure", "aventura", "adventure games"}};
static struct { uint16_t game[7][96]; uint8_t count[7], lacking, ready; } cw_loved; /* lacking: a bit for each console without one on the card, which holds those the card lacks */

/* The console somebody grew up with or has at home. */
static int cw_console_of(const CwCitizen *c) {
    static const uint8_t home[8] = {2, 2, 2, 3, 3, 3, 1, 0}, first[4] = {0, 1, 0, 1};
    int family = home[c->house >> 20 & 7];
    if (c->role == CW_CHILD) return c->seed >> 13 & 3 ? family : 4 + (c->seed >> 15 & 1);
    if (c->role >= CW_GRANDMA) return c->seed >> 13 & 1 ? family : 4;
    return c->seed >> 13 & 1 ? family : first[c->seed >> 15 & 3];
}
/* The game somebody loves, on the card or not: a classic of their console, more or less of the kind they like. */
static int cw_love(const CwCitizen *c) {
    for (int away = 0; away < 2 && !cw_loved.ready; away++) {
        for (int p = 0; p < 6 && away; p++) cw_loved.lacking |= !cw_loved.count[p] << p; /* Nobody has a 32X. */
        for (int gi = 0; gi < gm_count() && (!away || cw_loved.lacking); gi++) {
            /* American leagues mean little to most of these people. */
            static const char *const leagues[] = {"Madden", "NFL", "NHL", "MLB", "NCAA", "Rugby", "Baseball", "Hockey", "Golf", "Cricket", "Bass"};
            int foreign = 0;
            if (gm_avail(gi) == away || !(gm_is_classic(gi) || gm_is_masterpiece(gi)) || gm_year(gi) < 1980 || gm_year(gi) > 1996 || strlen(gm_title(gi)) > 34) continue;
            for (unsigned k = 0; k < sizeof(leagues) / sizeof(leagues[0]); k++) foreign |= strstr(gm_title(gi), leagues[k]) != NULL;
            for (int p = 0; p < 7 && !foreign; p++)
                if ((!away || cw_loved.lacking >> p & 1) && !strcmp(gm_plat_id(gi), cw_consoles[p][0]) && cw_loved.count[p] < 96) cw_loved.game[p][cw_loved.count[p]++] = gi;
        }
    }
    cw_loved.ready = 1;
    int p = cw_console_of(c), n = cw_loved.count[p], gi = -1, high = -1;
    for (int k = 0; k < 8 && n; k++) {
        int one = cw_loved.game[p][cw_mix(c->seed + k * 7919u) % (unsigned)n];
        int score = 2 * gm_is_masterpiece(one) + !!strstr(gm_genre(one), cw_tastes[c->seed >> 17 & 7][0]);
        if (score > high) { gi = one; high = score; }
    }
    return gi;
}
/* The same, or -1 when the card has none for them. */
static int cw_favourite(const CwCitizen *c) {
    int gi = cw_love(c);
    return cw_loved.lacking >> cw_console_of(c) & 1 ? -1 : gi;
}
/* The year someone first held a controller. */
static int cw_began(const CwCitizen *c) {
    return c->role == CW_CHILD ? 1996 - c->age + 6 : c->role >= CW_GRANDMA ? 1990 + c->seed % 5 : 1982 + c->seed % 7;
}

static const char *cw_kin_word(const CwCitizen *me, const CwCitizen *kin) {
    static const char *const word[10][2] = {
        {"minha mãe", "my mom"}, {"meu pai", "my dad"}, {"meu irmão", "my brother"}, {"minha irmã", "my sister"}, {"minha vó", "my grandma"},
        {"meu vô", "my grandpa"}, {"meu marido", "my husband"}, {"minha mulher", "my wife"}, {"meu filho", "my son"}, {"minha filha", "my daughter"}};
    static const char *const grand[2][2] = {{"meu neto", "my grandson"}, {"minha neta", "my granddaughter"}};
    int girl = kin->who & 1, k;
    if (me->role == CW_CHILD) k = kin->role == CW_MOTHER ? 0 : kin->role == CW_FATHER ? 1 : kin->role == CW_CHILD ? 2 + girl : 4 + !girl;
    else if (kin->role == CW_CHILD) {
        if (me->role >= CW_GRANDMA) return cw_lang(grand[girl][0], grand[girl][1]);
        k = 8 + girl;
    } else if (me->role >= CW_GRANDMA && kin->role < CW_CHILD) k = 8 + girl;
    else if (kin->role >= CW_GRANDMA && me->role < CW_CHILD) k = !girl;
    else k = 6 + girl;
    return cw_lang(word[k][0], word[k][1]);
}
/* What a relative is up to, ready to follow their name. */
static void cw_kin_doing(unsigned kin, char *out, size_t size) {
    static const char *const doing[][2] = {
        [CW_SLEEPS]={"tá dormindo", "is asleep"}, [CW_COOKS]={"tá em casa fazendo %s", "is at home making %s"}, [CW_EATS]={"tá em casa, comendo", "is at home, eating"},
        [CW_PLAYS]={"tá em casa jogando", "is at home playing"}, [CW_WATCHES]={"tá em casa vendo TV", "is at home watching TV"}, [CW_INSIDE]={"tá em casa", "is at home"},
        [CW_WORKS]={"tá no trabalho", "is at work"}, [CW_STUDIES]={"tá na escola", "is at school"}, [CW_SHOPS]={"foi fazer compra", "went shopping"},
        [CW_STROLLS]={"foi passear", "went for a walk"}, [CW_PRAYS]={"foi pra missa", "went to church"}, [CW_NEARBY]={"tá aqui por perto", "is around here"}};
    if (cw_is_here(kin)) { snprintf(out, size, "%s", cw_lang("tá bem ali", "is right over there")); return; }
    CwWhere w = cw_whereabouts(kin, cw.day, cw.minute / 60 % 24);
    int elsewhere = w.doing == CW_NEARBY && w.room != cw.pos.room;
    int used = snprintf(out, size, elsewhere ? cw_lang("tá na porta de casa", "is out by the front door") : cw_lang(doing[w.doing][0], doing[w.doing][1]),
                        cw.minute < 15 * 60 ? cw_lang("o almoço", "lunch") : cw_lang("a janta", "dinner"));
    if (w.room != CW_NOWHERE && (w.doing != CW_NEARBY || elsewhere) && used < (int)size)
        snprintf(out + used, size - used, w.doing == CW_STUDIES ? " (%s)" : ", %s", cw_label((CwLabel *)&cw_town()->say[w.room]));
}

/* Fills in the words between braces, and keeps one side of [he|she] by who is speaking. */
static void cw_tell(const char *t, const CwCitizen *c, unsigned kin, char *out, size_t size) {
    size_t used = 0;
    char word[160];
    CwCitizen k;
    const CwHome *h = c ? &cw_town()->home[c->home] : NULL;
    while (*t && used + 1 < size) {
        const char *end = *t == '{' ? strchr(t, '}') : NULL;
        if (c && *t == '[') {
            const char *bar = strchr(t, '|'), *close = strchr(t, ']');
            if (bar && close && bar < close) {
                const char *from = c->who & 1 ? bar + 1 : t + 1, *to = c->who & 1 ? close : bar;
                while (from < to && used + 1 < size) out[used++] = *from++;
                t = close + 1;
                continue;
            }
        }
        if (!end) { out[used++] = *t++; continue; }
        size_t n = end - t - 1;
        const char *key = t + 1;
        *word = 0;
#define CW_IS(name) (n == sizeof(name) - 1 && !memcmp(key, name, n))
        if (CW_IS("played")) snprintf(word, sizeof(word), "%s", cw_game_name(cw.life.news - 1));
        else if (CW_IS("here")) snprintf(word, sizeof(word), "%s", cw_label((CwLabel *)&cw_town()->say[cw.pos.room]));
        else if (CW_IS("other")) snprintf(word, sizeof(word), "%s", cw.neighbor >= 0 ? cw_label(&cw_map()->spots[cw.neighbor].name) : cw_lang("o pessoal", "everyone"));
        else if (CW_IS("last")) snprintf(word, sizeof(word), "%s", gm_title(cw.last_game));
        else if (!c) ;
        else if (CW_IS("me")) snprintf(word, sizeof(word), "%s", cw_label(cw_first_name(c)));
        else if (CW_IS("sur")) snprintf(word, sizeof(word), "%s", cw_label((CwLabel *)&cw_town()->from[h->region].surname[(c->house >> 8) % 24][0]));
        else if (CW_IS("age")) snprintf(word, sizeof(word), "%d", c->age);
        else if (CW_IS("since")) snprintf(word, sizeof(word), "%d", cw_began(c));
        else if (CW_IS("home")) snprintf(word, sizeof(word), "%s", cw_label((CwLabel *)&h->where));
        else if (CW_IS("origin")) snprintf(word, sizeof(word), "%s", cw_label((CwLabel *)&cw_town()->from[h->region].origin[c->house / 131u % 12]));
        else if (CW_IS("job")) snprintf(word, sizeof(word), "%s", h->job[c->role == CW_MOTHER] < CW_JOBS ? cw_label((CwLabel *)&cw_town()->job[h->job[c->role == CW_MOTHER]][c->who & 1]) : "");
        else if (CW_IS("work")) snprintf(word, sizeof(word), "%s", h->near[CW_POST + (c->role == CW_MOTHER)] != CW_NOWHERE ? cw_label((CwLabel *)&cw_town()->say[h->near[CW_POST + (c->role == CW_MOTHER)]]) : "");
        else if (CW_IS("game")) snprintf(word, sizeof(word), "%s", gm_title(cw_love(c)));
        else if (CW_IS("console")) snprintf(word, sizeof(word), "%s", cw_consoles[cw_console_of(c)][1 + h->region]);
        else if (CW_IS("taste")) snprintf(word, sizeof(word), "%s", cw_tastes[c->seed >> 17 & 7][g_prefs.language == LANG_PT ? 1 : 2]);
        else if (cw_citizen(kin, &k)) {
            if (CW_IS("kin")) snprintf(word, sizeof(word), "%s", cw_kin_word(c, &k));
            else if (CW_IS("kinname")) snprintf(word, sizeof(word), "%s", cw_label(cw_first_name(&k)));
            else if (CW_IS("kindoing")) cw_kin_doing(kin, word, sizeof(word));
            else if (CW_IS("kinsur")) snprintf(word, sizeof(word), "%s", cw_label((CwLabel *)&cw_town()->from[cw_town()->home[k.home].region].surname[(k.house >> 8) % 24][0]));
            else if (CW_IS("kingame")) snprintf(word, sizeof(word), "%s", gm_title(cw_love(&k)));
        }
#undef CW_IS
        int first = !used || (used > 1 && out[used - 1] == ' ' && strchr(".!?", out[used - 2]));
        size_t len = strlen(word);
        if (len > size - used - 1) len = size - used - 1;
        memcpy(out + used, word, len);
        if (first && word[0] >= 'a' && word[0] <= 'z') out[used] -= 32; /* A sentence may begin with a filled-in word. */
        used += len;
        t = end + 1;
    }
    out[used] = 0;
}

/* Somebody of the family: anybody at all, who can be found somewhere else right now, who is out for a walk, or who is right here. */
enum { CW_KIN_ANY, CW_KIN_OUT, CW_KIN_LOOSE, CW_KIN_HERE };
static unsigned cw_pick_kin(unsigned id, int which) {
    CwCitizen c;
    for (int k = 0; k < 4; k++) {
        unsigned kin = cw_kin(id, (k + cw.turns + cw.day) & 3);
        if (kin == id || !cw_citizen(kin, &c)) continue;
        if (which == CW_KIN_ANY || (which == CW_KIN_HERE && cw_is_here(kin))) return kin;
        CwWhere w = cw_whereabouts(kin, cw.day, cw.minute / 60 % 24);
        if (which == CW_KIN_HERE || (which == CW_KIN_LOOSE && (w.doing == CW_WORKS || w.doing == CW_STUDIES))) continue;
        if (w.room == CW_NOWHERE || w.room == cw.pos.room || cw_town()->city[w.room] != cw_town()->city[cw.pos.room] || cw_is_here(kin)) continue;
        for (int e = cw.folk->first[w.room]; e < cw.folk->first[w.room + 1]; e++)
            if (!cw.folk->crowd[e].order && cw_passer_out(&cw.folk->crowd[e], e, 0, 1)) return kin;
    }
    return 0;
}
/* The relative a line is about. */
static unsigned cw_saying_kin(const CwSaying *v, unsigned id) {
    uint64_t f = cw_mine(v);
    return cw_pick_kin(id, f >> CW_V_KIN_LOOSE & 1 ? CW_KIN_LOOSE : f >> CW_V_KIN_OUT & 1 ? CW_KIN_OUT : f >> CW_V_KIN_HERE & 1 ? CW_KIN_HERE : CW_KIN_ANY);
}
static uint64_t cw_saying_facts(int slot, unsigned id) {
    CwCitizen c;
    const CwNpcState *n = &cw.npc[slot];
    uint64_t f = CW_BIT(CW_V_BRAZIL + cw_region());
    int run = cw.moving && !cw.riding && cw.step_max == cw.pack->run_frames;
    if (cw_met(id, 0) && cw_met(id, 0)->day != cw.day) f |= CW_BIT(CW_V_KNOWN);
    if (run) f |= CW_BIT(CW_V_RUN);
    if (n->kerb) f |= CW_BIT(CW_V_KERB);
    if (cw.stood > 240) f |= CW_BIT(CW_V_CLOSE);
    if (cw.hailed > 700) f |= CW_BIT(CW_V_AGAIN);
    if (cw.tongue) f |= CW_BIT(CW_V_SAID_PT + cw.tongue - 1);
    if (!cw_citizen(id, &c)) {
        int told = 0;
        for (int i = 0; i < CW_PEOPLE; i++) told += cw.met[i].who >= CW_HEROES && cw.met[i].met & CW_TOLD;
        if (told >= CW_CLUES) f |= CW_BIT(CW_V_LIA);
        if (cw_met(id, 0) && !(cw_met(id, 0)->met & CW_TOLD)) f |= CW_BIT(CW_V_CLUE);
        if (cw.last_game >= 0) f |= CW_BIT(CW_V_BACK);
        return f;
    }
    const CwHome *h = &cw_town()->home[c.home];
    const CwPasser *p = &cw.folk->crowd[cw.passer[slot] - 1];
    CwWhere w = cw_whereabouts(id, cw.day, cw.minute / 60 % 24);
    f |= CW_BIT(c.role == CW_CHILD ? CW_V_KID : c.role >= CW_GRANDMA ? CW_V_OLD : CW_V_ADULT);
    f |= CW_BIT(c.who & 1 ? CW_V_WOMAN : CW_V_MAN);
    if (h->room == CW_NOWHERE) f |= CW_BIT(CW_V_VISITOR);
    if (h->room == cw.pos.room) f |= CW_BIT(CW_V_LOCAL);
    if (cw_favourite(&c) >= 0) f |= CW_BIT(CW_V_FAN);
    if (cw_pick_kin(id, 0)) f |= CW_BIT(CW_V_KIN);
    if (cw_pick_kin(id, CW_KIN_OUT)) f |= CW_BIT(CW_V_KIN_OUT);
    if (cw_pick_kin(id, CW_KIN_LOOSE)) f |= CW_BIT(CW_V_KIN_LOOSE);
    for (int m = 0; m < 4; m++) {
        if (cw_kin(id, m) == id) continue;
        if (cw_is_here(cw_kin(id, m))) f |= CW_BIT(CW_V_KIN_HERE);
        if (cw_met(cw_kin(id, m), 0)) f |= CW_BIT(CW_V_KINMET);
    }
    if (id == cw.sought) f |= CW_BIT(CW_V_SENT);
    if (id == cw.found) f |= CW_BIT(CW_V_FOUND);
    if (c.role < CW_CHILD && !cw_runs_the_house(&c) && h->job[c.role == CW_MOTHER] < CW_JOBS) f |= CW_BIT(CW_V_JOB);
    if (w.room == cw.pos.room && w.doing > CW_INSIDE && w.doing < CW_NEARBY) f |= CW_BIT(CW_V_WORKS + w.doing - CW_WORKS);
    if (p->talk && p->size > 1) f |= CW_BIT(CW_V_GROUP);
    if (w.room == cw.pos.room) f |= CW_BIT(CW_V_THERE);
    if (cw.last_game >= 0) {
        int mine = cw_favourite(&c), on = cw_console_of(&c), it = -1;
        for (int k = 0; k < 7; k++) if (!strcmp(gm_plat_id(cw.last_game), cw_consoles[k][0])) it = k;
        f |= CW_BIT(CW_V_BACK);
        if (mine == cw.last_game) f |= CW_BIT(CW_V_SAME);
        if (it == on) f |= CW_BIT(CW_V_OWN);
        if (it != on && it >= 0 && it < 4 && on < 4 && (it ^ on) & 1) f |= CW_BIT(CW_V_RIVAL);
        if (strstr(gm_genre(cw.last_game), cw_tastes[c.seed >> 17 & 7][0])) f |= CW_BIT(CW_V_TASTE);
    }
    for (int e = 0; e < 2 && !n->step; e++) {
        int what = p->visit[e] >> 2, last = e ? p->stops - 1 : 0;
        if (what && n->x == p->px[last] && n->y == p->py[last] && what <= CW_VISIT_BUS) f |= CW_BIT(CW_V_BUYS + what - CW_VISIT_BUY);
    }
    return f;
}
/* The line that knows most about this moment, among those not heard lately. */
static int cw_saying_pick(int kind, int slot, unsigned id, int famous, uint64_t need) {
    uint64_t mine = cw_saying_facts(slot, id) | (cw.turns ? 0 : CW_BIT(CW_V_NEW));
    uint32_t facts = cw_facts(&cw_map()->spots[slot]), roll = cw_mix(cw.anim_frame * 31u + id + cw.turns);
    int best = -1, high = 0;
    for (int i = 0; i < CW_SAYINGS; i++) {
        const CwSaying *v = &cw.folk->saying[i];
        uint64_t known = cw_mine(v);
        if (!v->key || v->kind != kind || v->who != famous || (v->when & facts) != v->when || (known & mine) != known || (known & need) != need) continue;
        int stale = 0; /* Never twice in one conversation, nor right after somebody else said it. */
        for (int k = 0; k < CW_LATELY && k < cw.lately_at && !stale; k++) if (cw.lately[(cw.lately_at - 1 - k) % CW_LATELY] == i + 1) stale = CW_LATELY - k;
        if (stale && CW_LATELY - stale <= (cw.turns > 5 ? cw.turns : 5)) continue;
        known &= ~(CW_BIT(CW_V_FAN) | CW_BIT(CW_V_KIN) | CW_BIT(CW_V_JOB)); /* True of almost everybody. */
        int score = 1 + 4 * cw_popcount32(v->when) + 4 * (cw_popcount32((uint32_t)known >> (CW_V_BASIC + 1)) + cw_popcount32((uint32_t)(known >> 32))) + cw_popcount32((uint32_t)known & ((2u << CW_V_BASIC) - 1)) + cw_rand(&roll) % 7;
        score = stale ? 1 + (CW_LATELY - stale) / 8 : score + 8;
        if (score > high) { best = i; high = score; }
    }
    return best;
}
static void cw_saying_heard(int v) {
    cw.lately[cw.lately_at++ % CW_LATELY] = v + 1;
    /* A handful of opinions about the last game, then the street moves on. */
    if (cw_mine(&cw.folk->saying[v]) >> CW_V_BACK & 1 && ++cw.verdicts >= 5) cw.last_game = -1;
}

static void cw_scratch(uint8_t *ref, int at, const char *text, size_t size) {
    snprintf(cw.pack->strings + CW_SCRATCH + at, size, "%s", text);
    ref[0] = (CW_SCRATCH + at) >> 4 & 255;
    ref[1] = (CW_SCRATCH + at) >> 12;
}
/* Puts words into the box that every conversation uses. */
static void cw_box(const char *speaker, const char *text, const char *yes, const char *no) {
    CwNode *n = &cw.pack->nodes[CW_ASK];
    memset(n, 0, sizeof(*n));
    CwLabel *label[4] = {&n->speaker, &n->text, &n->choice[0].label, &n->choice[1].label};
    const char *say[4] = {speaker, text, yes, no};
    static const uint16_t at[5] = {0, 128, 1024, 1280, 1536};
    for (int i = 0; i < 4; i++) {
        cw_scratch(label[i]->pt, at[i], say[i], at[i + 1] - at[i]);
        memcpy(label[i]->en, label[i]->pt, 2);
    }
    cw.active_node = CW_ASK;
    cw.pos.node = cw.pos.choice = 0;
}
/* Somebody asks: the box with two answers. */
static void cw_ask(int slot, unsigned id, unsigned kin, int asking, const char *text, const char *yes, const char *no) {
    CwCitizen c;
    char who[128];
    if (cw_citizen(id, &c)) {
        cw_tell(c.role >= CW_GRANDMA ? "{me}" : "{me} {sur}", &c, 0, who, sizeof(who));
        cw.pos.portrait = 0;
        cw.life.speaker = 0;
    } else {
        snprintf(who, sizeof(who), "%s", cw_label(&cw_map()->spots[slot].name));
    }
    cw.tip = cw.recommended_by = 0;
    cw.say.time = 0;
    cw.say.slot = slot;
    cw.asking = asking + 1;
    cw.kin = kin;
    cw_box(who, text, yes, no);
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}
static void cw_saying_open(int v, int slot, unsigned id, unsigned kin) {
    const CwSaying *line = &cw.folk->saying[v];
    CwCitizen c;
    char text[640], yes[120], no[120];
    int person = cw_citizen(id, &c);
    cw_tell(cw_label((CwLabel *)&line->text), person ? &c : NULL, kin, text, sizeof(text));
    cw_tell(cw_label((CwLabel *)&line->pick[0]), person ? &c : NULL, kin, yes, sizeof(yes));
    cw_tell(cw_label((CwLabel *)&line->pick[1]), person ? &c : NULL, kin, no, sizeof(no));
    cw_saying_heard(v);
    cw_ask(slot, id, kin, v, text, yes, no);
}
/* The player chose, or closed the last word. */
static void cw_talk_answer(void) {
    int v = cw.asking - 1, pick = cw.pos.choice;
    cw.asking = 0;
    cw.active_node = cw.pos.node = cw.pos.choice = 0;
    if (v < 0) { cw.pos.portrait = 0; return; }
    const CwSaying *line = v < CW_SAYINGS ? &cw.folk->saying[v] : NULL;
    const CwStory *story = line ? NULL : &cw.folk->story[v - CW_SAYINGS];
    CwCitizen c;
    int person = cw_citizen(cw.talker, &c), act = line ? line->act[pick] : story->act[pick], kept = story || line->kind == CW_QUESTION;
    if (kept) {
        CwMet *m = cw_met(cw.talker, 1);
        m->key = line ? line->key : story->key;
        m->answer = pick + 1;
        m->day = cw.day;
        if ((m->met & (CW_DONE - 1)) < CW_DONE - 1) m->met++;
    }
    if (act == CW_ACT_FIND && cw.kin) {
        cw.sought = cw.kin;
        cw.sought_room = cw_whereabouts(cw.kin, cw.day, cw.minute / 60 % 24).room;
        cw.sought_until = cw_now() + 240;
        cw.sender = cw.talker;
    }
    if (act == CW_ACT_COIN && cw.prog.reais < 250) cw.prog.reais += 2;
    if (act == CW_ACT_PLAY) {
        int gi = person ? cw_favourite(&c) : line && line->game ? cdb3_find_id(cw_string(cw.pack->games[line->game - 1])) : -1;
        if (gi >= 0) { cw.card = gi + 1; cw.pos.portrait = 0; }
    }
    char who[128], text[640];
    snprintf(who, sizeof(who), "%s", cw_label(&cw.pack->nodes[CW_ASK].speaker));
    cw_tell(cw_label((CwLabel *)(line ? &line->reply[pick] : &story->part[4 + pick])), person ? &c : NULL, cw.kin, text, sizeof(text));
    if (!cw.card && *text) cw_box(who, text, "", "");
    else if (*text && cw.say.slot >= 0) { /* Said to your back, once the game card is closed. */
        snprintf(cw.say.text, sizeof(cw.say.text), "%s", text);
        cw.say.asked = 1;
        cw.say.time = 70 + 4 * (int)strlen(cw.say.text);
    }
    if (kept || act == CW_ACT_COIN) cw_save();
}
/* What someone remembers of the player: the answer to their question, brought up again. */
static const char *cw_saying_memory(unsigned id) {
    const CwMet *m = cw_met(id, 0);
    if (!m || !m->answer || m->day == cw.day) return NULL;
    for (int i = 0; i < CW_SAYINGS; i++)
        if (cw.folk->saying[i].key == m->key) return cw_label((CwLabel *)&cw.folk->saying[i].later[(m->answer - 1) & 1]);
    return NULL;
}
/* Whether the player has just turned to this person, today. */
static int cw_talk_begins(unsigned id) {
    if (cw.talker == id && cw.talk_day == (int)cw.day) return 0;
    cw.talker = id;
    cw.talk_day = cw.day;
    cw.turns = cw.told = 0;
    return 1;
}
static int cw_story_ending(unsigned id, char *out, size_t size);
static int cw_story_gossip(unsigned id, const CwCitizen *c, char *out, size_t size);
static int cw_story_press(int slot, unsigned id, char *out, size_t size);
/* One more press on a passer-by. Returns their words for the edge of the screen, or NULL when a box opened or there is nothing new. */
/* A hero of the cast. They speak for themselves from the first word; the page about their game comes when the player stays to talk. Returns 0 to open that page. */
static int cw_hero_press(int slot) {
    unsigned who = cw_map()->spots[slot].identity, id = CW_HEROES + who;
    int v = -1, any = 0;
    for (int i = 0; who && i < CW_SAYINGS && !any; i++) any = cw.folk->saying[i].who == who;
    if (!any) return 0;
    CwMet *m = cw_met(id, 0);
    if (!m) {
        if (!(m = cw_met(id, 1))) return 0;
        m->day = cw.day;
    }
    cw_talk_begins(id);
    cw.npc[slot].wait = 200;
    if (cw.turns % 6 == 5) { cw.turns++; return 0; } /* Now and then the page about their game, with its console and its chronicle. */
    const char *text = cw.turns ? NULL : cw_saying_memory(id);
    if (text) m->day = cw.day;
    else {
        if (!(cw.turns & 1)) v = cw_saying_pick(CW_REMARK, slot, id, who, 0);
        if (v < 0 && !m->answer) v = cw_saying_pick(CW_QUESTION, slot, id, who, 0);
        if (v < 0) v = cw_saying_pick(CW_CHOICE, slot, id, who, 0);
        if (v < 0) v = cw_saying_pick(CW_REMARK, slot, id, who, 0);
        if (v < 0) return 0;
        text = cw_label((CwLabel *)&cw.folk->saying[v].text);
    }
    cw.turns++;
    cw.life.speaker = 0;
    if (v >= 0 && cw.folk->saying[v].kind != CW_REMARK) { cw_saying_open(v, slot, id, 0); return 1; }
    if (v >= 0 && cw_mine(&cw.folk->saying[v]) >> CW_V_CLUE & 1) { m->met |= CW_TOLD; cw_save(); }
    cw.pos.portrait = 0;
    cw_tell(text, NULL, 0, cw.say.text, sizeof(cw.say.text));
    if (v >= 0) cw_saying_heard(v); /* After the words: the fifth verdict forgets the game they name. */
    cw.say.slot = slot;
    cw.say.asked = 1;
    cw.say.time = 70 + 4 * (int)strlen(cw.say.text);
    return 1;
}
static const char *cw_saying_press(int slot) {
    static char out[256];
    unsigned id = cw.citizen[slot];
    CwCitizen c;
    if (!cw_citizen(id, &c)) return NULL;
    cw_talk_begins(id);
    cw.npc[slot].wait = 200; /* Nobody walks off in the middle of a talk. */
    int v = -1;
    if (!cw.turns) {
        const char *memory = cw_saying_memory(id);
        if (id == cw.sought) v = cw_saying_pick(CW_REMARK, slot, id, 0, CW_BIT(CW_V_SENT));
        else if (id == cw.found) v = cw_saying_pick(CW_CHOICE, slot, id, 0, CW_BIT(CW_V_FOUND));
        if (id == cw.sought) { cw.found = cw.sender; cw.sought = 0; }
        else if (id == cw.found && v >= 0) {
            cw.found = 0;
            cw.turns++;
            cw_saying_open(v, slot, id, cw_saying_kin(&cw.folk->saying[v], id));
            return NULL;
        } else if (cw_story_ending(id, out, sizeof(out))) {
            cw.turns++;
            return out;
        } else if (memory) {
            cw_met(id, 0)->day = cw.day;
            cw_tell(memory, &c, cw_pick_kin(id, 0), out, sizeof(out));
            cw.turns++;
            return out;
        }
    } else {
        int page = 0;
        if (!(cw.told & 1)) {
            cw.told |= 1;
            page = cw_story_gossip(id, &c, out, sizeof(out));
        }
        if (!page) page = cw_story_press(slot, id, out, sizeof(out));
        if (page) return page == 1 ? out : NULL;
    }
    if (cw.turns & 1) { /* Insisting: something to decide. Once their story is over, people may have another question. */
        int asks = c.seed >> 22 & 3, known = cw_met(id, 0) && cw_met(id, 0)->answer && !(cw_met(id, 0)->met & CW_DONE);
        if (!known && asks) v = cw_saying_pick(CW_QUESTION, slot, id, 0, 0);
        if (v < 0) v = cw_saying_pick(CW_CHOICE, slot, id, 0, 0);
        if (v >= 0) {
            cw.turns++;
            cw_saying_open(v, slot, id, cw_saying_kin(&cw.folk->saying[v], id));
            return NULL;
        }
    }
    if (v < 0) v = cw_saying_pick(CW_REMARK, slot, id, 0, 0);
    cw.turns++;
    if (v < 0) return NULL;
    cw_tell(cw_label((CwLabel *)&cw.folk->saying[v].text), &c, cw_saying_kin(&cw.folk->saying[v], id), out, sizeof(out));
    cw_saying_heard(v);
    return out;
}

/* Knocking on a house: whoever is at home answers from inside. When they are all out, somebody next door knows where. */
static int cw_knock(int x, int y) {
    const CwTown *t = cw_town();
    int here = -1, hour = cw.minute / 60 % 24;
    for (int i = 0; i < t->doors && here < 0; i++)
        if (t->home[i].room == cw.pos.room && t->home[i].y == y && (t->home[i].x == x || t->home[i].x + 1 == x)) here = i;
    if (here < 0) return 0;
    static const int8_t next[5] = {0, 1, -1, 2, -2};
    *cw.say.from = 0;
    snprintf(cw.say.text, sizeof(cw.say.text), "%s", cw_lang("Ninguém responde. Só um ventilador ligado lá dentro.", "No answer. Just a fan humming inside."));
    for (int k = 0; k < 5; k++) {
        int h = here + next[k], who = -1, busy = -1;
        if (h < 0 || h >= t->doors || t->home[h].room != cw.pos.room) continue;
        CwCitizen c;
        for (int m = 0; m < 4; m++) {
            unsigned id = h * 4 + m + 1;
            if (!cw_citizen(id, &c)) break;
            int doing = cw_whereabouts(id, cw.day, hour).doing;
            if (doing < CW_INSIDE && (who < 0 || doing == CW_COOKS)) { who = id; busy = doing; }
        }
        if (who < 0) continue;
        int best = -1, high = 0;
        uint32_t roll = cw_mix(cw.anim_frame * 31u + who);
        for (int i = 0; i < CW_SAYINGS; i++) {
            const CwSaying *v = &cw.folk->saying[i];
            uint64_t known = cw_mine(v), mine = CW_BIT(CW_V_BRAZIL + cw_region());
            if (!v->key || v->kind != CW_KNOCK || v->doing != (k ? 15 : busy + 1) || (known & mine) != known) continue;
            int score = 1 + cw_rand(&roll) % 7;
            for (int j = 0; j < CW_LATELY; j++) if (cw.lately[j] == i + 1) score = 1;
            if (score > high) { best = i; high = score; }
        }
        if (best < 0) break;
        cw_saying_heard(best);
        cw_citizen(who, &c);
        cw_tell(cw_label((CwLabel *)&cw.folk->saying[best].text), &c, k ? here * 4 + 1 + (cw.anim_frame >> 3) % 3 : cw_pick_kin(who, 0), cw.say.text, sizeof(cw.say.text));
        snprintf(cw.say.from, sizeof(cw.say.from), cw_lang(k ? "%s, da casa ao lado" : "%s, lá de dentro", k ? "%s, next door" : "%s, from inside"), cw_label(cw_first_name(&c)));
        break;
    }
    cw.say.slot = -1;
    cw.say.x = cw.pos.x;
    cw.say.y = cw.pos.y;
    cw.say.asked = 1;
    cw.say.time = 70 + 4 * (int)strlen(cw.say.text);
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    return 1;
}
/* Nobody waits to be spoken to: people call out when something happens beside them. */
static void cw_saying_call(void) {
    for (int i = 0; i < CW_SPOTS; i++) {
        if (!cw.passer[i] || cw.npc[i].away || abs(cw.npc[i].x - cw.pos.x) + abs(cw.npc[i].y - cw.pos.y) > 2) continue;
        unsigned id = cw.citizen[i];
        CwCitizen c;
        if (!cw_citizen(id, &c)) continue;
        uint64_t mine = cw_saying_facts(i, id), told = CW_BIT(CW_V_RUN) | CW_BIT(CW_V_KERB) | CW_BIT(CW_V_CLOSE) | CW_BIT(CW_V_SAME) | CW_BIT(CW_V_RIVAL);
        if (!(mine & told) && !cw.riding && id != cw.sought) continue;
        if (cw.called == id && !(mine & CW_BIT(CW_V_CLOSE))) continue; /* Once is enough. */
        int v = cw_saying_pick(CW_CALL, i, id, 0, 0);
        if (v < 0) continue;
        cw.called = id;
        cw.stood = 0;
        cw_tell(cw_label((CwLabel *)&cw.folk->saying[v].text), &c, cw_saying_kin(&cw.folk->saying[v], id), cw.say.text, sizeof(cw.say.text));
        cw_saying_heard(v);
        cw.say.slot = i;
        cw.say.asked = 0;
        cw.say.time = 70 + 4 * (int)strlen(cw.say.text);
        if (!cw.npc[i].step) {
            int dx = cw.pos.x - cw.npc[i].x, dy = cw.pos.y - cw.npc[i].y;
            cw.npc[i].dir = abs(dx) > abs(dy) ? dx > 0 ? 2 : 3 : dy > 0 ? 0 : 1;
        }
        return;
    }
}
