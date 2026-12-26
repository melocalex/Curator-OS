/* Everybody has a story: what happened to them, what they cannot decide, and what came of the player's advice, told on
 * another day. The people of the cast each have one written for them. A passer-by has the one their home and place in the
 * family lead to, unless somebody the player already knows has told it. curator-world/stories.py packs them. */
enum { CW_T_KID=1, CW_T_ADULT=2, CW_T_OLD=4, CW_T_MAN=8, CW_T_WOMAN=16, CW_T_BRAZIL=32, CW_T_PAIR=256, CW_T_SIBLING=512, CW_T_JOB=1024, CW_T_HOUSE=2048 };
enum { CW_PAST, CW_DOUBT, CW_YES, CW_NO, CW_REPLY_YES, CW_REPLY_NO, CW_END_YES, CW_END_NO, CW_GOSSIP };

static int cw_story_traits(unsigned id, const CwCitizen *c) {
    int t = c->role == CW_CHILD ? CW_T_KID : c->role >= CW_GRANDMA ? CW_T_OLD : CW_T_ADULT, trade = c->role == CW_MOTHER;
    const CwHome *h = &cw_town()->home[c->home];
    t |= (c->who & 1 ? CW_T_WOMAN : CW_T_MAN) | CW_T_BRAZIL << h->region;
    for (int m = 0; m < 4; m++) {
        CwCitizen k;
        if (m == c->member || !cw_citizen(cw_kin(id, m), &k)) continue;
        if (c->role == CW_CHILD ? k.role == CW_CHILD : 0) t |= CW_T_SIBLING;
        if (c->role < CW_CHILD ? k.role < CW_CHILD : c->role >= CW_GRANDMA && k.role >= CW_GRANDMA) t |= CW_T_PAIR;
    }
    if (c->role < CW_CHILD) t |= cw_runs_the_house(c) ? CW_T_HOUSE : h->job[trade] < CW_JOBS ? CW_T_JOB : 0;
    return t;
}
/* The story of a person, or -1. */
static int cw_story_of(unsigned id) {
    CwCitizen c;
    const CwStory *all = cw.folk->story;
    const CwMet *m = cw_met(id, 0);
    int person = cw_citizen(id, &c), fits[CW_STORIES], n = 0;
    if (!person) {
        for (int i = 0; id > CW_HEROES && i < CW_STORIES; i++) if (all[i].key && all[i].who == id - CW_HEROES) return i;
        return -1;
    }
    int mine = cw_story_traits(id, &c);
    for (int i = 0; i < CW_STORIES; i++) {
        if (!all[i].key || all[i].who) continue;
        if (m && m->key == all[i].key) return i;
        if ((all[i].fits & mine) == all[i].fits) fits[n++] = i;
    }
    if (!n) return -1;
    /* Neighbours come one after the other in the table of homes, so they never share a story. */
    unsigned start = c.home * 2u + (c.role == CW_CHILD ? c.member & 1 : c.who & 1) + ((id - 1) >> 11) * 7u;
    for (int k = 0; k < n; k++) {
        int i = fits[(start + k) % n], taken = 0;
        for (int j = 0; j < CW_PEOPLE && !taken; j++) taken = cw.met[j].who && cw.met[j].who != id && cw.met[j].key == all[i].key;
        if (!taken) return i;
    }
    return fits[start % n];
}
/* The relative in somebody's story is always the same one: for a child the first grown-up at home, for the others the first child. */
static unsigned cw_story_kin(unsigned id) {
    CwCitizen c, k;
    if (!cw_citizen(id, &c)) return 0;
    for (int m = 0; m < 4; m++) if (m != c.member && cw_citizen(cw_kin(id, m), &k) && (k.role == CW_CHILD) != (c.role == CW_CHILD)) return cw_kin(id, m);
    return 0;
}
static void cw_story_tell(unsigned id, int i, int part, char *out, size_t size) {
    CwCitizen c;
    int person = cw_citizen(id, &c);
    cw_tell(cw_label((CwLabel *)&cw.folk->story[i].part[part]), person ? &c : NULL, cw_story_kin(id), out, size);
}
/* The story whose end somebody has for the player today, or -1. */
static int cw_story_due(unsigned id) {
    const CwMet *m = cw_met(id, 0);
    int i = m && m->answer && m->day != cw.day && !(m->met & CW_DONE) ? cw_story_of(id) : -1;
    return i >= 0 && cw.folk->story[i].key == m->key ? i : -1;
}
/* On a later day: how it went. It is told once. */
static int cw_story_ending(unsigned id, char *out, size_t size) {
    CwMet *m = cw_met(id, 0);
    int i = cw_story_due(id);
    if (i < 0) return 0;
    cw_story_tell(id, i, CW_END_YES + (m->answer - 1), out, size);
    m->met |= CW_DONE;
    m->day = cw.day;
    cw_save();
    return 1;
}
/* A relative who has asked for advice and not yet said how it went. */
static int cw_story_gossip(unsigned id, const CwCitizen *c, char *out, size_t size) {
    for (int m = 0; m < 4; m++) {
        unsigned kin = cw_kin(id, m);
        const CwMet *met = kin == id ? NULL : cw_met(kin, 0);
        int i = met && met->answer && !(met->met & CW_DONE) ? cw_story_of(kin) : -1;
        if (i < 0 || cw.folk->story[i].key != met->key) continue;
        cw_tell(cw_label((CwLabel *)&cw.folk->story[i].part[CW_GOSSIP]), c, kin, out, size);
        return 1;
    }
    return 0;
}
/* The next page of a story when somebody keeps talking: 0 when there is none left, 1 for words, 2 when a box opened. */
static int cw_story_press(int slot, unsigned id, char *out, size_t size) {
    const CwMet *m = cw_met(id, 0);
    int i = m && m->met & CW_DONE ? -1 : cw_story_of(id);
    if (i < 0 || cw.told & 4 || (m && m->answer)) return 0; /* One answer each: a story never takes the place of one they remember. */
    if (!(cw.told & 2)) {
        cw.told |= 2;
        cw_story_tell(id, i, CW_PAST, out, size);
        return 1;
    }
    char text[640], yes[120], no[120];
    cw.told |= 4;
    cw_story_tell(id, i, CW_DOUBT, text, sizeof(text));
    cw_story_tell(id, i, CW_YES, yes, sizeof(yes));
    cw_story_tell(id, i, CW_NO, no, sizeof(no));
    cw_ask(slot, id, cw_story_kin(id), CW_SAYINGS + i, text, yes, no);
    return 2;
}
/* The people of the cast: their own page first, as always, and their story when the player stays to talk. Returns 0 to open the page. */
static int cw_named_press(int slot, unsigned page) {
    unsigned who = cw_map()->spots[slot].identity, id = CW_HEROES + who;
    if (!who || cw_story_of(id) < 0) return 0;
    int told = 0;
    cw.npc[slot].wait = 200;
    if (cw_talk_begins(id)) {
        cw.page = 0;
        told = cw_story_ending(id, cw.say.text, sizeof(cw.say.text));
    }
    if (!told && cw.page != page) { cw.page = page; return 0; }
    if (!told) told = cw_story_press(slot, id, cw.say.text, sizeof(cw.say.text));
    if (told == 1) {
        cw.pos.portrait = 0;
        cw.life.speaker = 0;
        cw.say.slot = slot;
        cw.say.asked = 1;
        cw.say.time = 70 + 4 * (int)strlen(cw.say.text);
    }
    return told;
}
static int cw_own_press(int slot, unsigned page) { return cw_hero_press(slot) || cw_named_press(slot, page); }
