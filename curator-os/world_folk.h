/* Passers-by. Nobody here has a name in the cast: each one is put together from the layers in
 * curator-world/assets/gente_camadas.png, with clothes, skin and hair coloured when they show up.
 * Who, where and when comes from curator-world/world/crowds.json. They borrow the spots a room leaves free,
 * marked by sprite base 255, and change only where the player cannot see it. Nothing is saved. */
enum { CW_FOLK=255, CW_PIECES=512, CW_SHAPES=14, CW_CROWD=4096 };
enum { CW_SKIN, CW_HAIR, CW_TOP, CW_LOW, CW_SHOE, CW_TRIM };                        /* ramps */
enum { CW_BACKPACK, CW_SATCHEL, CW_BAG, CW_STRIPES, CW_BADGE, CW_FLOWERS,           /* worn on the body */
       CW_GLASSES, CW_SHADES, CW_MOUSTACHE, CW_BEARD, CW_CAP, CW_STRAW };           /* worn on the face */
enum { CW_MAN, CW_WOMAN, CW_BOY, CW_GIRL, CW_OLDMAN, CW_OLDWOMAN };
enum { CW_CASUAL, CW_SCHOOL, CW_CHURCH, CW_BALL, CW_SHOPPING, CW_TRIP, CW_BEACH };
enum { CW_VISIT_BUY=1, CW_VISIT_REST, CW_VISIT_BUS, CW_VISIT_LOOK, CW_VISIT_SHOP, CW_VISIT_HOME };
enum { CW_NORMAL, CW_KID, CW_STROLL, CW_ELDER, CW_HURRY, CW_LADEN };
typedef struct { uint8_t w, h; int8_t ax; uint8_t ay; uint32_t off; } CwPiece;
typedef struct {
    uint8_t x, y, facing, from, to, days, chance, who, gait, dress, talk, size, order, stops, px[4], py[4];
    uint8_t visit[2]; /* on an errand, what for at the first and at the last stop: a CW_VISIT << 2 | facing */
} CwPasser; /* 24 bytes */
typedef struct { uint8_t frames, reach, rise, pause; } CwGait;
/* Something to say, made by curator-world/sayings.py. */
enum { CW_SAYINGS=512 };
typedef struct {
    uint32_t when, mine[2]; /* what must be true, about the moment and about the speaker */
    uint16_t key;           /* stands for the line in saves */
    uint8_t kind, who, act[2], game, doing;
    CwLabel text, pick[2], reply[2], later[2];
} CwSaying; /* 48 bytes */
/* Somebody's story, made by curator-world/stories.py: past, doubt, two answers, two replies, two endings, what a relative says. */
enum { CW_STORIES=320 };
typedef struct { uint16_t key, fits; uint8_t who, act[2], pad; CwLabel part[9]; } CwStory; /* 44 bytes */
/* Homes and the names of places, made by curator-world/families.py. */
enum { CW_HOMES=512, CW_JOBS=48 };
enum { CW_MARKET, CW_SQUARE, CW_PARK, CW_CHURCHES, CW_SCHOOLS, CW_POST }; /* near a home, then where two people work */
typedef struct { uint16_t room, near[7]; uint8_t x, y, region, city, job[2], pad[2]; CwLabel where; } CwHome; /* 28 bytes */
typedef struct {
    CwHome home[CW_HOMES]; /* first the front doors on the map, then families from other districts */
    CwLabel job[CW_JOBS][2];
    struct { CwLabel surname[24][3], origin[12]; } from[3];
    CwLabel say[CW_ROOMS];
    uint8_t city[CW_ROOMS];
    uint16_t homes, doors;
} CwTown;
struct CwFolk {
    CwPiece piece[CW_PIECES];
    uint16_t body[CW_SHAPES][9], worn[CW_SHAPES][6][9], head[2][6][3], face[2][6][6][3];
    uint8_t neck[CW_SHAPES][3], pad[2];
    uint16_t ramp[6][16][3];
    uint8_t ramps[6], pad2[2];
    CwGait gait[6];
    CwLabel names[3][6][12];
    uint8_t not_human[32], animal[32];
    uint16_t first[CW_ROOMS + 1], pad3;
    CwPasser crowd[CW_CROWD];
    CwTown town;
    CwSaying saying[CW_SAYINGS];
    CwStory story[CW_STORIES];
    uint8_t pixels[];
};

/* Material codes shared with curator-world/art/folk.py. */
enum { CW_M_INK=1, CW_M_SKIN=2, CW_M_HAIR=5, CW_M_WHITE=8, CW_M_GOLD=9, CW_M_TOP=11, CW_M_LOW=14, CW_M_LEG=17, CW_M_SHOE=19, CW_M_A=22, CW_M_B=25 };

static int cw_human(const CwSpot *s) {
    return s->sprite_base == CW_FOLK || (s->identity && !(cw.folk->not_human[s->identity >> 3] >> (s->identity & 7) & 1));
}
static int cw_animal(const CwSpot *s) { return s->sprite_base != CW_FOLK && cw.folk->animal[s->identity >> 3] >> (s->identity & 7) & 1; }
static uint32_t cw_mix(uint32_t h) {
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu;
    return h ^ (h >> 16);
}
static int cw_folk_roll(uint32_t *h, int n) { return (int)(cw_rand(h) % (unsigned)n); }
static int cw_apart(const uint16_t *a, const uint16_t *b) {
    int d = 0;
    for (int i = 1; i < 3; i++)
        d += 2 * abs((a[i] >> 11) - (b[i] >> 11)) + abs((a[i] >> 5 & 63) - (b[i] >> 5 & 63)) + 2 * abs((a[i] & 31) - (b[i] & 31));
    return d;
}
static void cw_wear(CwLook *k, int what, int a, int b) {
    if (k->worn < (int)(sizeof(k->extra) / sizeof(k->extra[0]))) {
        k->extra[k->worn][0] = what;
        k->extra[k->worn][1] = a;
        k->extra[k->worn++][2] = b;
    }
}
/* Everything about how someone looks follows from one number. Combinations that read badly at this size are
 * refused here: clothes close to the skin, white shorts, dark glasses under a hat, a grey beard on the young. */
static void cw_folk_look(CwLook *k, int who, int dress, int region, uint32_t seed) {
    const CwFolk *f = cw.folk;
    uint32_t h = cw_mix(seed);
    int kid = who == CW_BOY || who == CW_GIRL, old = who >= CW_OLDMAN, woman = who & 1;
    static const uint8_t skins[3][8] = {{0, 1, 1, 2, 2, 3, 3, 4}, {0, 0, 5, 5, 0, 5, 0, 5}, {5, 5, 0, 0, 1, 2, 3, 4}};
    static const uint8_t hers[] = {0, 1, 3, 4, 3, 0}, his[] = {1, 2, 2, 5, 5, 2};
    memset(k, 0, sizeof(*k));
    k->who = who;
    int skin = skins[region][cw_folk_roll(&h, 8)];
    int hair = old ? 4 + cw_folk_roll(&h, 2) : region == 1 ? cw_folk_roll(&h, 8) / 5 : cw_folk_roll(&h, 9) / 4;
    if (!old && region != 1 && (skin == 5 || !skin) && !cw_folk_roll(&h, region ? 3 : 7)) hair = 3;
    int row = old ? (woman ? 4 : 5) : woman ? hers[cw_folk_roll(&h, 6)] : his[cw_folk_roll(&h, 6)];
    if (kid && row == 5) row = 2;
    if (region == 1 && row == 1) row = woman ? 3 : 2;
    int bare = !woman ? 0 : cw_folk_roll(&h, 10); /* women: trousers, shorts, skirt or dress */
    int longer = cw_folk_roll(&h, 100) < (old || region ? 75 : dress == CW_BALL || dress == CW_BEACH ? 5 : 50);
    int skirt = woman && (bare >= 6 || (old && !longer));
    int gown = woman && !kid && cw_folk_roll(&h, 3), shirt = !woman && !kid && (old || !cw_folk_roll(&h, 3));
    int top = cw_folk_roll(&h, f->ramps[CW_TOP]), low = cw_folk_roll(&h, f->ramps[CW_LOW]), shoe = cw_folk_roll(&h, f->ramps[CW_SHOE]);
    if (dress == CW_SCHOOL) { top = 4; low = 0; gown = shirt = 0; skirt = woman && kid && bare > 4; longer = !skirt && bare != 1; }
    if (dress == CW_CHURCH) { longer = 1; shirt = !woman && !kid; skirt = woman; gown = woman && !kid; }
    if (dress == CW_BALL) { gown = shirt = skirt = 0; top = seed & 1 ? 0 : 3; low = seed & 1 ? 4 : 1; }
    if (dress == CW_BEACH) shirt = 0;
    if (skirt) longer = 0;
    const uint16_t *flesh = f->ramp[CW_SKIN][skin];
    for (int tries = 0; tries < 8 && dress != CW_SCHOOL; tries++) {
        if (cw_apart(f->ramp[CW_LOW][low], flesh) >= 59 && (low != 4 || longer || skirt || dress == CW_BALL)) break;
        low = (low + 3) % f->ramps[CW_LOW];
    }
    for (int tries = 0; tries < 8 && dress != CW_SCHOOL && cw_apart(f->ramp[CW_TOP][top], flesh) < 50; tries++)
        top = (top + 5) % f->ramps[CW_TOP];
    int wide = !kid && cw_folk_roll(&h, 10) < (old ? 5 : 3);
    int teen = !kid && !old && (dress == CW_SCHOOL || cw_folk_roll(&h, 100) < 14);
    if (teen) gown = shirt = 0;
    k->shape = kid ? skirt : teen ? 2 + skirt : 4 + 5 * wide + (shirt ? 4 : 2 * !!gown + skirt);
    k->size = !kid;
    k->head = row;

    uint16_t *t = k->tone;
    t[CW_M_INK] = RGB565(20, 12, 18);
    t[CW_M_WHITE] = RGB565(252, 252, 252);
    t[CW_M_GOLD] = RGB565(196, 136, 24);
    t[CW_M_GOLD + 1] = RGB565(250, 206, 70);
    const uint16_t *same = gown && skirt && cw_folk_roll(&h, 3) ? f->ramp[CW_TOP][top] : f->ramp[CW_LOW][low];
    for (int i = 0; i < 3; i++) {
        t[CW_M_SKIN + i] = flesh[i];
        t[CW_M_HAIR + i] = f->ramp[CW_HAIR][hair][i];
        t[CW_M_TOP + i] = f->ramp[CW_TOP][top][i];
        t[CW_M_LOW + i] = same[i];
        t[CW_M_SHOE + i] = f->ramp[CW_SHOE][shoe][i];
    }
    t[CW_M_LEG] = longer ? same[0] : flesh[0];
    t[CW_M_LEG + 1] = longer ? same[1] : flesh[2];
    /* Flip-flops: a dark sole and strap, and the foot itself. */
    if (!region && dress != CW_SCHOOL && dress != CW_CHURCH && dress != CW_BALL && (dress == CW_BEACH || cw_folk_roll(&h, 5) < 2)) {
        t[CW_M_SHOE] = f->ramp[CW_SHOE][shoe][1];
        t[CW_M_SHOE + 1] = flesh[1];
        t[CW_M_SHOE + 2] = flesh[2];
    }

    int c1 = cw_folk_roll(&h, f->ramps[CW_TOP]), c2 = cw_folk_roll(&h, f->ramps[CW_TOP]), hat = 0;
    if (c1 == top) c1 = (c1 + 4) % f->ramps[CW_TOP];
    if (shirt || gown) {
        if (gown && !cw_folk_roll(&h, 3) && dress != CW_SCHOOL) cw_wear(k, CW_FLOWERS, 4, 3);
    } else if (dress == CW_BALL) {
        if (seed & 1) cw_wear(k, CW_STRIPES, 5, 5);
    } else if (dress == CW_SCHOOL) cw_wear(k, CW_BADGE, 1, 1);
    else {
        int print = cw_folk_roll(&h, 10);
        if (print < 2) cw_wear(k, CW_STRIPES, c1, c1);
        else if (print < 5) cw_wear(k, CW_BADGE, c1, c2);
    }
    if (dress == CW_SHOPPING) cw_wear(k, CW_BAG, 4, 1);
    else if ((dress == CW_SCHOOL || dress == CW_TRIP) && k->shape < 4) cw_wear(k, CW_BACKPACK, c1, c2);
    else if (dress == CW_TRIP || (dress != CW_BALL && dress != CW_BEACH && !cw_folk_roll(&h, woman ? 4 : 7))) cw_wear(k, CW_SATCHEL, 10, 3);
    if (!woman && (row == 2 || row == 5) && dress != CW_CHURCH) {
        if (old) hat = cw_folk_roll(&h, 2) ? CW_STRAW : 0;
        else if (!cw_folk_roll(&h, region ? 5 : 3)) hat = CW_CAP;
        if (region == 1 && hat == CW_STRAW) hat = 0;
    }
    int glass = cw_folk_roll(&h, 100), beard = 0;
    if (!woman && !kid && (row == 1 || row == 2 || row == 5)) {
        if (old || cw_folk_roll(&h, 3) == 0) cw_wear(k, CW_MOUSTACHE, 0, 0);
        else if (!hat && row != 1 && !teen && !cw_folk_roll(&h, 4)) { cw_wear(k, CW_BEARD, 0, 0); beard = 1; }
    }
    if (glass < (old ? 40 : 12)) cw_wear(k, CW_GLASSES, 0, 0);
    else if (!old && !kid && !hat && !beard && glass < (dress == CW_BEACH ? 50 : 20)) cw_wear(k, CW_SHADES, 0, 0);
    if (hat) cw_wear(k, hat, c1, c2);
}

static void cw_folk_blit(int id, int x, int y, int flip, const uint16_t *tone) {
    if (!id || id >= CW_PIECES) return;
    const CwPiece *p = &cw.folk->piece[id];
    const uint8_t *src = cw.folk->pixels + p->off;
    int left = flip ? x + p->ax - p->w : x - p->ax, top = y - p->ay;
    for (int j = 0; j < p->h; j++, src += p->w) {
        if ((unsigned)(top + j) >= C_H) continue;
        uint16_t *dst = g_fb + (top + j) * C_W;
        for (int i = 0; i < p->w; i++) {
            int px = left + (flip ? p->w - 1 - i : i);
            if (src[i] && (unsigned)px < C_W) dst[px] = tone[src[i]];
        }
    }
}
/* Poses 0..8: front, back and side, three each. The side ones face right. */
static void cw_folk_draw(CwLook *k, int pose, int x, int y, int flip) {
    const CwFolk *f = cw.folk;
    int view = pose / 3, neck = y - f->neck[k->shape][view];
    if (x < -40 || x >= C_W + 40 || y < 0 || y >= C_H + 90) return;
    for (int pass = 0; pass < 2; pass++) {
        if (pass) cw_folk_blit(f->body[k->shape][pose], x, y, flip, k->tone);
        for (int i = 0; i < k->worn; i++) {
            int what = k->extra[i][0], under = what == CW_BACKPACK && view == 2;
            if (what >= CW_GLASSES || under == pass) continue;
            memcpy(k->tone + CW_M_A, f->ramp[CW_TOP][k->extra[i][1]], 6);
            memcpy(k->tone + CW_M_B, f->ramp[CW_TOP][k->extra[i][2]], 6);
            cw_folk_blit(f->worn[k->shape][what][pose], x, y, flip, k->tone);
        }
    }
    cw_folk_blit(f->head[k->size][k->head][view], x, neck, flip, k->tone);
    for (int i = 0; i < k->worn; i++) {
        int what = k->extra[i][0];
        if (what < CW_GLASSES) continue;
        const uint16_t (*trim)[3] = f->ramp[CW_TRIM];
        memcpy(k->tone + CW_M_A, what == CW_CAP ? f->ramp[CW_TOP][k->extra[i][1]] : what == CW_STRAW ? trim[0] : trim[1], 6);
        memcpy(k->tone + CW_M_B, what == CW_CAP ? f->ramp[CW_TOP][k->extra[i][2]] : what == CW_STRAW ? trim[2] : trim[1], 6);
        cw_folk_blit(f->face[k->size][what - CW_GLASSES][k->head][view], x, neck, flip, k->tone);
    }
}

static const CwGait *cw_gait_of(int i) { return &cw.folk->gait[cw.look[i].gait]; }
/* Frames to cross one tile at this person's own pace. */
static int cw_pace_of(int i, const CwSpot *s) {
    return s->sprite_base == CW_FOLK ? cw_gait_of(i)->frames : cw.pack->npc_frames[s->pace < 3 ? s->pace : 0];
}
/* Quarter of the stride someone is in, from the ground covered so far: step, pass, other step, pass. */
static int cw_stride(int i, const CwSpot *s, int covered) {
    int reach = s->sprite_base == CW_FOLK ? cw_gait_of(i)->reach : s->pace == 1 ? 20 : 24;
    return ((cw.npc[i].gait + covered) % (2 * reach) * 2 / reach + 1) & 3;
}

static int cw_in_view(int x, int y) {
    int mx = x * 32 + 16, my = y * 32 + 30, sx = cw_px(mx, my) - cw.view_x, sy = cw_py(mx, my) - cw.view_y;
    return sx > -48 && sx < C_W + 48 && sy > -8 && sy < C_H + 96;
}
/* Who lives behind this door; zero in every place that is not a borrowed home. */
static uint32_t cw_household(void) { return cw_shared(cw.pos.room) ? cw.back.household : 0; }
/* After midnight people are still living the night of the day before. */
static int cw_passer_out(const CwPasser *p, unsigned group, uint32_t household, int rain) {
    int hr = cw.minute / 60 % 24, wrap = p->from >= p->to, late = wrap && hr < p->to;
    if (wrap ? hr < p->from && !late : hr < p->from || hr >= p->to) return 0;
    unsigned today = cw.day + cw.pack->start_day + (late ? 6 : 0);
    int chance = rain ? p->chance / 2 : p->chance;
    return (p->days >> (today % 7) & 1) && cw_mix(group * 7919u + cw.day * 104729u + household) % 100 < (unsigned)chance;
}
static int cw_passer_due(const CwPasser *p, unsigned group) {
    return cw_passer_out(p, group, cw_household(), !cw_map()->indoor && cw_rain(cw_map()));
}
#include "world_people.h"
static void cw_passer_enter(int slot, int entry, const CwPasser *p, unsigned id, int x, int y, int stop) {
    CwSpot *s = &cw_map()->spots[slot];
    CwNpcState *n = &cw.npc[slot];
    CwLook *k = &cw.look[slot];
    CwCitizen c;
    cw_citizen(id, &c);
    uint32_t seed = c.seed;
    int who = c.who;
    cw_folk_look(k, who, p->dress, cw_town()->home[c.home].region, seed);
    k->gait = p->gait < 6 ? p->gait : who >= CW_OLDMAN ? CW_ELDER : who >= CW_BOY ? CW_KID : p->dress == CW_SHOPPING || p->dress == CW_TRIP ? CW_LADEN :
              seed >> 9 & 1 ? CW_STROLL : CW_NORMAL;
    memset(s, 0, sizeof(*s));
    memset(n, 0, sizeof(*n));
    s->x = n->x = n->prev_x = x;
    s->y = n->y = n->prev_y = y;
    s->w = s->h = 1;
    s->sprite_base = CW_FOLK;
    s->facing = n->dir = p->facing;
    s->name = *cw_first_name(&c);
    if (p->stops) {
        s->anim_kind = 4;
        s->patrol_len = p->stops;
        memcpy(s->patrol_x, p->px, 4);
        memcpy(s->patrol_y, p->py, 4);
        n->patrol_idx = stop;
    }
    n->step_max = cw_gait_of(slot)->frames;
    n->rng = seed + cw.day;
    n->wait = seed >> 20 & 31;
    cw.passer[slot] = entry + 1;
    cw.citizen[slot] = id;
}
/* Fill the free spots with whoever is out at this hour. Away from a room change, nobody pops in or out of view. */
static void cw_crowd_update(int arriving) {
    const CwFolk *f = cw.folk;
    CwMap *m = cw_map();
    int from = f->first[cw.pos.room], to = f->first[cw.pos.room + 1];
    for (int i = 0; i < CW_SPOTS; i++) {
        if (!cw.passer[i]) continue;
        const CwPasser *p = &f->crowd[cw.passer[i] - 1];
        if (cw_passer_due(p, cw.passer[i] - 1 - p->order) || (!cw.npc[i].away && cw_in_view(cw.npc[i].x, cw.npc[i].y))) continue;
        memset(&m->spots[i], 0, sizeof(CwSpot));
        cw.passer[i] = 0;
    }
    int total = to - from, start = total ? (int)(cw_mix(cw.day * 31u + cw.pos.room) % (unsigned)total) : 0;
    int room = 0, afoot = 0;
    for (int i = 0; i < CW_SPOTS; i++) {
        room += !m->spots[i].w || cw.passer[i];
        afoot += cw.passer[i] && m->spots[i].patrol_len;
    }
    /* When there are more people than places, half of the places are for whoever walks. */
    for (int k = 0; k < 2 * total; k++) {
        int e = from + (start + k) % total;
        const CwPasser *p = &f->crowd[e];
        if (p->order || (k < total && (!p->stops || 2 * afoot >= room)) || !cw_passer_due(p, e)) continue;
        int slots[8], x[8], y[8], n = 0, stop = 0, ok = 1;
        uint16_t id[8];
        for (int i = 0; i < CW_SPOTS && ok; i++) {
            ok = cw.passer[i] - 1 != e;
            if (n < p->size && n < 8 && !m->spots[i].w) slots[n++] = i;
        }
        if (!ok || n < p->size) continue;
        for (int i = 0; i < n && ok; i++) {
            x[i] = p[i].x;
            y[i] = p[i].y;
            /* Already on the way, somewhere between two stops, and rather close to whoever arrives. */
            for (int roll = 0; p->stops && roll < (arriving ? 3 : 1); roll++) {
                uint32_t r = cw_mix(e * 6151u + cw.day * 12289u + cw.minute + roll * 769u);
                int a = r % (p->stops - !!p->visit[0]), b = (a + 1) % p->stops, t = r >> 8 & 15;
                if (p->visit[0] && !(r >> 12 & 3)) { /* Already there. */
                    a = b = r >> 14 & 1 ? p->stops - 1 : 0;
                }
                x[i] = p->px[a] + (p->px[b] - p->px[a]) * t / 15;
                y[i] = p->py[a] + (p->py[b] - p->py[a]) * t / 15;
                stop = b;
                if (abs(x[i] - (cw.crossing ? cw.door.tx : cw.pos.x)) < 9) break;
            }
            ok = (cw_map()->floor[y[i]][x[i]] & 3) == 1 && !cw_blocked(x[i], y[i], -1) &&
                 (arriving ? abs(x[i] - cw.door.tx) + abs(y[i] - cw.door.ty) > 1 : !cw_in_view(x[i], y[i]));
        }
        for (int i = 0; i < n && ok; i++) ok = (id[i] = cw_cast(p + i, e + i, id, i)) != 0;
        for (int i = 0; i < n && ok; i++) cw_passer_enter(slots[i], e + i, p + i, id[i], x[i], y[i], stop);
        if (ok) afoot += p->stops != 0;
    }
}
/* An errand goes to and fro between its two ends; anything else goes round and round. */
static int cw_on_errand(int i) { return cw.passer[i] && cw.folk->crowd[cw.passer[i] - 1].visit[0]; }
static void cw_folk_turn_back(int i) {
    CwNpcState *n = &cw.npc[i];
    int len = cw_map()->spots[i].patrol_len;
    if (cw_on_errand(i)) {
        n->back = n->patrol_idx == len - 1 ? 1 : n->patrol_idx ? !n->back : 0;
        n->patrol_idx += n->back ? -1 : 1;
    } else n->patrol_idx = (n->patrol_idx + 1) % len;
}
/* Still standing where the last visit was? Then turning back would only begin the same visit again. */
static int cw_folk_leaving(int i) {
    const CwNpcState *n = &cw.npc[i];
    const CwSpot *s = &cw_map()->spots[i];
    int last = s->patrol_len - 1, stop = n->back ? last : 0;
    return cw_on_errand(i) && n->patrol_idx == (n->back ? last - 1 : 1) && n->x == s->patrol_x[stop] && n->y == s->patrol_y[stop];
}
/* Reaching a stop of an errand. At a corner the walk goes on; at either end there is something to do.
 * Whoever goes in through a door is out of the street for a while. Returns 1 while they are busy. */
static int cw_folk_errand(int i) {
    static const uint16_t time[7] = {0, 100, 280, 380, 160, 300, 500};
    CwNpcState *n = &cw.npc[i];
    CwSpot *s = &cw_map()->spots[i];
    if (!cw_on_errand(i) || n->x != s->patrol_x[n->patrol_idx] || n->y != s->patrol_y[n->patrol_idx]) return 0;
    int last = n->patrol_idx == s->patrol_len - 1;
    if (n->patrol_idx && !last) {
        n->patrol_idx += n->back ? -1 : 1;
        return 0;
    }
    int visit = cw.folk->crowd[cw.passer[i] - 1].visit[last], what = visit >> 2, span = time[what] + cw_rand(&n->rng) % time[what];
    cw_folk_turn_back(i);
    n->dir = visit & 3;
    if (what < CW_VISIT_SHOP) n->wait = span;
    else {
        n->away = span;
        if (what == CW_VISIT_SHOP && cw.look[i].shape != 0 && !(n->rng >> 9 & 1)) cw_wear(&cw.look[i], CW_BAG, 4, 1);
    }
    return 1;
}
/* Out again through the same door, once nobody stands on the doorstep. */
static void cw_folk_out(int i) {
    CwNpcState *n = &cw.npc[i];
    if (--n->away) return;
    n->dir = 0;
    if (cw_blocked(n->x, n->y, i)) n->away = 20;
}
/* Before stepping off the pavement: look both ways and let the cars by. Nobody waits forever, since in the end
 * a driver gives way. Returns 1 while waiting. */
static int cw_kerb(CwNpcState *n, int x, int y, int dir) {
    CwMap *m = cw_map();
    int close = 0;
    if (dir < 2 && (m->floor[y][x] & 3) == 3 && (m->floor[n->y][n->x] & 3) != 3)
        for (int i = 0; i < CW_TRAFFIC; i++) {
            const CwCarState *c = &cw.traffic[i];
            int v = y, half = cw.pack->cars[c->car_id][0].w / 2, gap = (x * 32 + 16 - c->x) * (c->dir ? -1 : 1);
            while ((m->floor[v][x] & 3) == 3 && v != c->y / 32) v += cw_dy[dir];
            if (!c->active || v != c->y / 32) continue; /* Not a lane of this crossing. */
            close |= abs(gap) < half + 20 || (gap > 0 && gap < half + 70 * c->speed && !c->stopped);
        }
    if (!close || n->kerb >= 40) { n->kerb = 0; return 0; }
    static const uint8_t look[4] = {2, 3, 3, 2};
    n->dir = n->kerb % 12 < 4 ? dir : look[n->kerb / 4 & 3];
    n->kerb++;
    n->wait = 8;
    return 1;
}
/* Passers-by walk straight lines checked by the build, so they need no search: around whoever is in the way, then
 * back to their line. */
static int cw_folk_way(int i, int tx, int ty) {
    CwNpcState *n = &cw.npc[i];
    const CwSpot *s = &cw_map()->spots[i];
    int dx = tx - n->x, dy = ty - n->y;
    if (abs(dx) + abs(dy) < 3 && cw_blocked(tx, ty, i) && !cw_folk_leaving(i)) { /* Someone is standing right there: close enough. */
        cw_folk_turn_back(i);
        return -2;
    }
    int upright = s->patrol_x[(n->patrol_idx + (n->back ? 1 : s->patrol_len - 1)) % s->patrol_len] == tx, side = n->rng >> 7 & 1;
    int across = dx > 0 ? 2 : dx ? 3 : -1, along = dy > 0 ? 0 : dy ? 1 : -1; /* upright: a line up or down the map */
    int tries[4] = {upright ? across : along, upright ? along : across, -1, -1};
    if (n->blocked >= 2) {
        tries[2] = upright ? 2 + side : side;
        tries[3] = upright ? 3 - side : !side;
    }
    for (int k = 0; k < 4; k++) {
        if (tries[k] < 0) continue;
        int u = n->x + cw_dx[tries[k]], v = n->y + cw_dy[tries[k]];
        if (k != 1 && u == n->prev_x && v == n->prev_y) continue; /* Going around, never straight back. */
        if (cw_floor_static(cw.pos.room, u, v) && (cw_map()->floor[v][u] & 3) != 2 && !cw_blocked(u, v, i)) return tries[k];
    }
    if (n->blocked >= 5) { /* A dead end: the way back is open again. */
        n->prev_x = n->x;
        n->prev_y = n->y;
    }
    return -1;
}
