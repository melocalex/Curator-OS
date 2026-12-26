/* The people behind the passers-by. Everyone lives somewhere, in a family of three or four, with an age, a place they
 * come from, work or school, a console and a favourite game. Nothing of this is stored: it all follows from the number of
 * the home, so a person is the same today and next month. Homes and places come from curator-world/families.py. */
enum { CW_MOTHER=1, CW_FATHER, CW_CHILD, CW_GRANDMA, CW_GRANDPA };
enum { CW_SLEEPS, CW_COOKS, CW_EATS, CW_PLAYS, CW_WATCHES, CW_INSIDE /* what comes before is done at home */, CW_WORKS, CW_STUDIES,
       CW_SHOPS, CW_STROLLS, CW_PRAYS, CW_NEARBY };
enum { CW_COPIES=32 }; /* of each home from another district: a district has many houses */
typedef struct { uint8_t who, role, age, member; uint16_t home; uint32_t house, seed; } CwCitizen;
typedef struct { uint16_t room, doing; } CwWhere;

static const CwTown *cw_town(void) { return &cw.folk->town; }
/* Fills in a person, or returns 0 if nobody has this number. */
static int cw_citizen(unsigned id, CwCitizen *c) {
    static const uint8_t families[8][4] = {
        {CW_MOTHER, CW_FATHER, CW_CHILD, 0}, {CW_MOTHER, CW_FATHER, CW_CHILD, CW_CHILD}, {CW_MOTHER, CW_FATHER, CW_CHILD, CW_CHILD},
        {CW_MOTHER, CW_FATHER, CW_CHILD, CW_GRANDMA}, {CW_MOTHER, CW_FATHER, CW_CHILD, CW_GRANDPA}, {CW_MOTHER, CW_CHILD, CW_CHILD, CW_GRANDMA},
        {CW_FATHER, CW_CHILD, CW_GRANDMA, 0}, {CW_CHILD, CW_GRANDPA, CW_GRANDMA, 0}};
    memset(c, 0, sizeof(*c));
    if (!id--) return 0;
    unsigned copy = id >> 11;
    c->home = id >> 2 & 511;
    c->member = id & 3;
    if (c->home >= cw_town()->homes) return 0;
    const CwHome *h = &cw_town()->home[c->home];
    c->house = cw_mix((h->room == CW_NOWHERE ? 0xd0000000u + copy * 512u + c->home : (uint32_t)(h->room << 16 | h->x << 8 | h->y)) + 1u) | 1;
    const uint8_t *family = families[c->house >> 4 & 7];
    c->role = family[c->member];
    if (!c->role) return 0;
    c->seed = cw_mix(c->house + 7919u * (c->member + 1u));
    int parents = 30 + (c->house >> 7) % 14, first = family[0] == CW_CHILD ? 0 : c->member && family[c->member - 1] == CW_CHILD ? -3 : 0;
    c->age = c->role == CW_CHILD ? 9 + (c->house >> 12) % 5 + first : c->role == CW_MOTHER ? parents : c->role == CW_FATHER ? parents + c->seed % 7 :
             parents + 24 + c->seed % 9;
    c->who = c->role == CW_MOTHER ? CW_WOMAN : c->role == CW_FATHER ? CW_MAN : c->role == CW_GRANDMA ? CW_OLDWOMAN : c->role == CW_GRANDPA ? CW_OLDMAN :
             c->seed & 1 ? CW_GIRL : CW_BOY;
    return 1;
}
static unsigned cw_kin(unsigned id, int member) { return ((id - 1) & ~3u) + member + 1; }
static CwLabel *cw_first_name(const CwCitizen *c) {
    /* Two children of a family never share a name. */
    return &cw.folk->names[cw_town()->home[c->home].region][c->who][(c->house / 97u + c->member * 5u) % 12];
}
/* Who goes to work and who runs the house. Grandparents run it for whoever raises a child alone. */
static int cw_runs_the_house(const CwCitizen *c) {
    static const uint8_t runs[8] = {0, 0, 0, 0, 0, 3, 2, 2}; /* member */
    int shape = c->house >> 4 & 7;
    return c->member == (shape < 5 ? (c->house >> 16) % 5 < 2 : runs[shape]);
}
/* Where someone is on a day at an hour, and what for. Whole families go out together. */
static CwWhere cw_whereabouts(unsigned id, unsigned day, int hour) {
    CwCitizen c;
    if (!cw_citizen(id, &c)) return (CwWhere){CW_NOWHERE, CW_SLEEPS};
    const CwHome *h = &cw_town()->home[c.home];
    int week = (day + cw.pack->start_day) % 7u, kid = c.role == CW_CHILD, old = c.role >= CW_GRANDMA, runs = cw_runs_the_house(&c), br = !h->region;
    /* People have habits: three weeks in four, a family spends the same day of the week the same way. */
    unsigned habit = cw_mix(c.house + day) & 3 ? (unsigned)week : 7 + day;
    uint32_t today = cw_mix(c.house + habit * 104729u), mine = cw_mix(c.seed + habit * 40503u);
#define CW_IS_AT(place, what) return (CwWhere){(place), (what)}
    if (hour < 6 || hour >= (kid ? 22 : 23)) CW_IS_AT(CW_NOWHERE, CW_SLEEPS);
    if (week < 5) {
        if (kid && (br ? (c.house >> 9 & 1 ? hour >= 7 && hour < 12 : hour >= 13 && hour < 18) : hour >= 8 && hour < 15)) CW_IS_AT(h->near[CW_SCHOOLS], CW_STUDIES);
        if (!kid && !runs && !old && hour >= 8 && hour < 18 && hour != 12) CW_IS_AT(h->near[CW_POST + (c.role == CW_MOTHER)], CW_WORKS);
    } else if (week == 5) {
        if (!kid && !runs && !old && hour >= 8 && hour < 12 && c.seed >> 5 & 1) CW_IS_AT(h->near[CW_POST + (c.role == CW_MOTHER)], CW_WORKS);
        if (hour >= 16 && hour < 21 && today % 5 < 3) CW_IS_AT(h->near[today >> 5 & 1 ? CW_SQUARE : CW_PARK], CW_STROLLS);
    } else {
        if (hour >= 8 && hour < 10 && h->near[CW_CHURCHES] != CW_NOWHERE && today >> 3 & 1) CW_IS_AT(h->near[CW_CHURCHES], CW_PRAYS);
        if (hour >= 15 && hour < 19 && today % 5 < 3) CW_IS_AT(h->near[today >> 5 & 1 ? CW_SQUARE : CW_PARK], CW_STROLLS);
    }
    if (runs) { /* The house is never left alone for long. */
        if (hour == 11 || hour == 18) CW_IS_AT(CW_NOWHERE, CW_COOKS);
        if (hour >= 8 && hour < 10 && mine % 3 == 0 && week < 6) CW_IS_AT(h->near[CW_MARKET], CW_SHOPS);
        if (hour >= 16 && hour < 18 && mine >> 4 & 1) CW_IS_AT(h->room, CW_NEARBY);
    } else if (old) {
        if ((hour >= 6 && hour < 9) || (hour >= 16 && hour < 18)) CW_IS_AT(h->near[mine >> 4 & 1 ? CW_SQUARE : CW_PARK], CW_STROLLS);
    } else if (hour >= 17 && hour < 19 && mine >> 6 & 1) CW_IS_AT(h->near[CW_MARKET], CW_SHOPS);
    if (hour == 12 || hour == 19 || hour == 6) CW_IS_AT(CW_NOWHERE, CW_EATS);
    if (kid) {
        if (hour >= 9 && hour < 18 && mine >> (hour / 2) & 1) CW_IS_AT(mine >> 12 & 1 ? h->near[CW_SQUARE] : h->room, mine >> 12 & 1 ? CW_STROLLS : CW_NEARBY);
        CW_IS_AT(CW_NOWHERE, CW_PLAYS);
    }
    if (hour >= 20 && hour < 22 && week > 2 && week < 6 && today >> 8 & 1) CW_IS_AT(h->near[CW_SQUARE], CW_STROLLS);
#undef CW_IS_AT
    return (CwWhere){CW_NOWHERE, mine >> 9 & 3 ? CW_WATCHES : CW_PLAYS};
}

/* The home behind the door you came through, plus one. */
static int cw_home_here(void) {
    if (!cw_shared(cw.pos.room) || cw.pack->meta[cw.pos.room].indoor != 2) return 0;
    for (int i = 0; i < cw_town()->doors; i++) {
        const CwHome *h = &cw_town()->home[i];
        if ((cw_mix((uint32_t)(h->room << 16 | h->x << 8 | h->y) + 1u) | 1) == cw.back.household) return i + 1;
    }
    return 0;
}
static int cw_is_here(unsigned id) {
    for (int i = 0; i < CW_SPOTS; i++) if (cw.passer[i] && cw.citizen[i] == id) return 1;
    return 0;
}
/* Everyone whose day brings them to this room now. Counted again when the hour or the room changes. */
static struct { uint32_t key; int count; uint16_t id[240]; } cw_out;
static void cw_count_heads(void) {
    int hour = cw.minute / 60 % 24, home = cw_home_here();
    uint32_t key = cw_mix(cw.day * 24u + hour) ^ cw_mix(cw.pos.room * 977u + home + 5u);
    if (cw_out.key == key) return;
    cw_out.key = key;
    cw_out.count = 0;
    for (int h = home ? home - 1 : 0; h < (home ? home : cw_town()->homes); h++) {
        if (!home && cw_town()->home[h].city != cw_town()->city[cw.pos.room]) continue;
        for (int m = 0; m < 4 && cw_out.count < (int)(sizeof(cw_out.id) / sizeof(cw_out.id[0])); m++) {
            unsigned id = h * 4 + m + 1;
            CwCitizen c;
            if (!cw_citizen(id, &c)) break;
            CwWhere w = cw_whereabouts(id, cw.day, hour);
            if (home ? w.doing < CW_INSIDE : w.room == cw.pos.room) cw_out.id[cw_out.count++] = id;
        }
    }
}
/* Who takes a place in the crowd: someone the player was sent to find, then the family of whoever they are with, then
 * anyone whose day brings them here, and at last a visitor from another district, the same one every week. */
enum { CW_HEROES = 0xFF00 }; /* above every citizen: the characters of the cast, by identity */
static CwMet *cw_met(unsigned who, int make) {
    CwMet *old = NULL;
    for (int i = 0; i < CW_PEOPLE; i++) {
        CwMet *m = &cw.met[i];
        if (m->who == who) return m;
        if (!m->who) { old = m; break; }
        if (!(m->who > CW_HEROES && m->met & 128) && (!old || m->day < old->day)) old = m; /* A hero who told a clue is never forgotten. */
    }
    if (!make || !old) return NULL;
    memset(old, 0, sizeof(*old));
    old->who = who;
    return old;
}
static unsigned cw_cast(const CwPasser *p, int entry, const uint16_t *mates, int with) {
    CwCitizen c;
    int wanted = cw.sought && cw.sought_room == cw.pos.room && cw_now() < cw.sought_until && !cw_is_here(cw.sought);
    for (int i = 0; i < with; i++) wanted &= mates[i] != cw.sought;
    if (wanted) return cw.sought;
    cw_count_heads();
    int start = cw_out.count ? (int)(cw_mix(entry * 31u + cw.day) % (unsigned)cw_out.count) : 0;
    for (int pass = with ? 0 : 1; pass < 3; pass++) /* The family first, then the people you know, then anybody. */
        for (int k = 0; k < cw_out.count; k++) {
            unsigned id = cw_out.id[(start + k) % cw_out.count];
            int taken = cw_is_here(id);
            for (int i = 0; i < with; i++) taken |= mates[i] == id;
            if (taken || !cw_citizen(id, &c)) continue;
            if (!pass && cw_kin(id, 0) != cw_kin(mates[0], 0)) continue;
            if (pass == 1 && !cw_met(id, 0)) continue;
            if (p->who >> c.who & 1 || cw_home_here()) return id;
        }
    if (cw_home_here()) return 0; /* Only the family is at home. */
    int first = cw_town()->doors, city = cw_town()->city[cw.pos.room], n = 0;
    while (first < cw_town()->homes && cw_town()->home[first].city != city) first++;
    while (first + n < cw_town()->homes && cw_town()->home[first + n].city == city) n++;
    uint32_t seed = cw_mix(entry * 6151u + (cw.day + cw.pack->start_day) % 7u * 769u);
    for (int k = 0; k < 160 && n; k++) {
        unsigned r = cw_mix(seed + k * 104729u), id = ((1 + (r >> 8) % (CW_COPIES - 1)) << 11) + ((first + (r >> 16) % n) << 2) + (r & 3) + 1;
        if (k < 4 && with && mates[0] > 2048) id = cw_kin(mates[0], k);
        int taken = cw_is_here(id);
        for (int i = 0; i < with; i++) taken |= mates[i] == id;
        if (!taken && cw_citizen(id, &c) && p->who >> c.who & 1) return id;
    }
    return 0;
}
