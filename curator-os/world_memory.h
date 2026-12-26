/* Every save is one record, versioned and checksummed. */
typedef struct {
    uint32_t edition, version, clock, day;
    CwPosition pos;
    uint16_t pad;
    CwFriend memory[256];
    CwBag bag;
    CwSocial social;
    CwProgress prog;
    CwHistory hist;
    CwDistricts districts;
    CwLife life;
    CwErrands errands;
    CwMet met[CW_PEOPLE];
    uint32_t checksum;
} CwSave;

/* Before V8 a room was one byte. These records are frozen: V1 to V6 are a V7 cut short, and the first saves of all
 * end before the version. */
typedef struct { uint32_t minute, seed; uint8_t room, last, remaining, pad; } CwFriend7;
typedef struct {
    uint32_t edition;
    struct { uint8_t room, x, y, dir, stage, node, choice, portrait; } pos;
    uint32_t crc, clock, clock_crc, version, day;
    CwFriend7 memory[33];
    CwBag bag;
    struct { struct { uint32_t opens, expires; uint8_t actor, game, ready, room; } queue[8]; uint8_t rest[82]; } social;
    struct {
        uint32_t visited, talked_npcs, achievements;
        uint16_t steps[4];
        uint32_t visited_hi[3], owned_pirate, rq_seed;
        uint16_t rq_done;
        uint8_t reais, rq_kind, rq_from, rq_to, rq_game, rq_stage;
    } prog;
    struct {
        uint32_t relics_mask, xp, visited, badges_mask;
        uint16_t tricks, capsules;
        uint8_t act, mood, limit, karma, radio_station, weather_override, portal_room, portal_x, portal_y, xray_on, finale_seen, letters;
    } hist;
    struct { uint32_t visited; uint8_t stage[48]; } districts;
    CwFriend7 extra[256-33];
    CwLife life;
    struct { uint8_t step[32], pick[32]; uint16_t mark[32]; uint8_t heard[64], track, visited[3]; } errands;
    uint32_t checksum;
} CwSave7;
_Static_assert(sizeof(CwSave7)==7836 && sizeof(CwSave)>sizeof(CwSave7), "a save is told apart by its length");

/* CRC over a record ending in its CRC has a fixed residue. */
static uint32_t cw_stamp(const CwSave *s,size_t len) {
    const uint8_t *p=(const uint8_t*)s;
    uint32_t h=2166136261u;
    for(size_t i=0;i<len;i++) h=(h^p[i])*16777619u;
    return h?h:1;
}
#ifdef CW_PREVIEW
static int cw_fault;
#define CW_FAIL(stage) (cw_fault==(stage))
#else
#define CW_FAIL(stage) 0
#endif

static void cw_old_friends(CwFriend *to, const CwFriend7 *from, int n) {
    for (int i=0;i<n;i++) to[i]=(CwFriend){from[i].minute,from[i].seed,from[i].room,from[i].last,from[i].remaining};
}

/* Clears what an old save lacks and brings the rest to today's record, keeping its version for cw_restore. */
static int cw_read_old(CwSave7 *o, size_t len, CwSave *s) {
    static const uint16_t ends[]={offsetof(CwSave7,version),offsetof(CwSave7,social),offsetof(CwSave7,prog),offsetof(CwSave7,hist),
                                  offsetof(CwSave7,districts),offsetof(CwSave7,extra),offsetof(CwSave7,errands),offsetof(CwSave7,checksum)};
    unsigned v=0;
    if (len!=ends[0]) do if (++v>7) return 0; while (len!=ends[v]+4u);
    uint32_t crc;
    memcpy(&crc,(uint8_t*)o+ends[v],4);
    if ((v && (o->version!=v || crc!=c3_crc32((uint8_t*)o,ends[v]))) ||
        o->crc!=c3_crc32((uint8_t*)o,12) || o->clock_crc!=c3_crc32((uint8_t*)&o->clock,4)) return 0;
    memset((uint8_t*)o+ends[v],0,sizeof(*o)-ends[v]);
    memset(s,0,sizeof(*s));
    s->edition=o->edition;
    s->version=v;
    s->clock=o->clock;
    s->day=o->day;
    s->pos=(CwPosition){o->pos.room,o->pos.x,o->pos.y,o->pos.dir,o->pos.stage,o->pos.node,o->pos.choice,o->pos.portrait,0};
    cw_old_friends(s->memory,o->memory,33);
    cw_old_friends(s->memory+33,o->extra,256-33);
    s->bag=o->bag;
    for (int i=0;i<CW_OFFERS;i++)
        s->social.queue[i]=(CwOffer){o->social.queue[i].opens,o->social.queue[i].expires,o->social.queue[i].actor,
                                     o->social.queue[i].game,o->social.queue[i].ready,0,o->social.queue[i].room,0};
    _Static_assert(offsetof(CwSocial,paid)+CW_GAMES-offsetof(CwSocial,count)==sizeof(o->social.rest),"counts, owners and prices");
    memcpy(&s->social.count,o->social.rest,sizeof(o->social.rest));
    const uint32_t seen[]={o->prog.visited,o->prog.visited_hi[0],o->prog.visited_hi[1],o->prog.visited_hi[2],o->hist.visited,o->districts.visited,
                           o->errands.visited[0]|o->errands.visited[1]<<8|o->errands.visited[2]<<16};
    for (int r=0;r<216;r++) s->prog.visited[r>>3]|=(seen[r>>5]>>(r&31)&1)<<(r&7);
    s->prog.talked_npcs=o->prog.talked_npcs;
    s->prog.achievements=o->prog.achievements;
    s->prog.bike_steps=o->prog.steps[0];
    s->prog.rain_steps=o->prog.steps[1];
    s->prog.heat_steps=o->prog.steps[2];
    s->prog.games_played=o->prog.steps[3];
    s->prog.owned_pirate=o->prog.owned_pirate;
    s->prog.rq_seed=o->prog.rq_seed;
    s->prog.rq_done=o->prog.rq_done;
    s->prog.rq_from=o->prog.rq_from;
    s->prog.rq_to=o->prog.rq_to;
    s->prog.reais=o->prog.reais;
    s->prog.rq_kind=o->prog.rq_kind;
    s->prog.rq_game=o->prog.rq_game;
    s->prog.rq_stage=o->prog.rq_stage;
    s->hist=(CwHistory){o->hist.relics_mask,o->hist.xp,o->hist.badges_mask,o->hist.tricks,o->hist.capsules,
                        o->hist.portal_room==255 ? CW_NOWHERE : o->hist.portal_room,o->hist.act,o->hist.mood,o->hist.limit,o->hist.karma,
                        o->hist.radio_station,o->hist.weather_override,o->hist.portal_x,o->hist.portal_y,o->hist.xray_on,
                        o->hist.finale_seen,o->hist.letters,{0}};
    memcpy(s->districts.stage,o->districts.stage,sizeof(s->districts.stage));
    s->life=o->life;
    memcpy(&s->errands,&o->errands,offsetof(CwErrands,pad));
    return 1;
}

static int cw_read_save(const char *name, CwSave *s, uint32_t *stamp) {
    FILE *f = fopen(name, "rb");
    if (!f) { *stamp=0; return 0; }
    memset(s,0,sizeof(*s));
    size_t len = fread(s,1,sizeof(*s),f);
    int end = fgetc(f)==EOF && !ferror(f);
    fclose(f);
    *stamp=cw_stamp(s,len);
    if (!end) return 0;
    if (len==sizeof(*s)) {
        if (s->version!=8 || s->checksum!=c3_crc32((uint8_t*)s,sizeof(*s)-4)) return 0;
    } else {
        CwSave7 old;
        memcpy(&old,s,sizeof(old));
        if (!cw_read_old(&old,len,s)) return 0;
    }
    for (int i=0;i<CW_CASES;i++) if (s->districts.stage[i]>3) return 0;
    return s->edition==cw.edition && (s->clock&65535)<1440 && (s->clock>>17) < (1u<<cw.pack->flag_count) &&
           s->social.count<=CW_OFFERS && s->life.last_game<=20 && s->life.news<=20 && s->errands.track<=CW_TALES;
}

static int cw_save(void) {
    CwSave s = {0}, old;
    uint32_t stamp;
    int valid = cw_read_save(CW_SAVE,&old,&stamp);
    if (stamp!=cw.save_stamp) {
        show_toast(cw_lang("Save mudou. Reabra o mundo.","Save changed. Reopen World."));
        return 0;
    }
    s.edition=cw.edition;
    s.pos=cw.pos;
    int home=cw_shared(cw.pos.room) && cw.back.household; /* A home is kept as its doorstep. */
    if (home) {
        s.pos.room=cw.back.room;
        s.pos.x=cw.back.x;
        s.pos.y=cw.back.y;
        s.pos.dir=s.pos.node=0;
    }
    s.clock=cw.minute | (cw.mute<<16) | (cw.flags<<17);
    s.version=8;
    s.life=cw.life;
    s.life.node=home || cw.active_node==CW_NODES-1 ? 0 : cw.active_node; /* The box made up on the spot is gone with the power. */
    if (!s.life.node) s.life.speaker=0;
    s.districts=cw.districts;
    s.errands=cw.errands;
    memcpy(s.met,cw.met,sizeof(s.met));
    s.social=cw.social;
    s.prog=cw.prog;
    s.hist=cw.hist;
    s.day=cw.day;
    memcpy(s.memory,cw.memory,sizeof(s.memory));
    s.bag=cw.bag;
    s.checksum=c3_crc32((uint8_t*)&s,sizeof(s)-4);
    FILE *f=fopen(CW_SAVE ".tmp","wb");
    int ok=f && !CW_FAIL(1) && fwrite(&s,sizeof(s),1,f)==1 && !CW_FAIL(2) && !fflush(f) && !CW_FAIL(3) && !fsync(fileno(f));
    if (f && fclose(f)) ok=0;
    if (ok && valid && (CW_FAIL(4) || rename(CW_SAVE,CW_SAVE ".bak"))) ok=0;
    if (ok && !CW_FAIL(5) && !rename(CW_SAVE ".tmp",CW_SAVE)) {
        cw.save_stamp=cw_stamp(&s,sizeof(s));
        return 1;
    }
    if (ok && valid) rename(CW_SAVE ".bak",CW_SAVE);
    remove(CW_SAVE ".tmp");
    show_toast(cw_lang("Não foi possível salvar no cartão","Could not save to card"));
    return 0;
}

/* The game the player opened last, anywhere in the console. People have opinions about it. */
static int cw_last_played(void) {
    int last=-1, high=1<<30;
    for (int gi=0;gi<gm_count();gi++) {
        int rank=gm_recent_rank(gi);
        if (rank>0 && rank<high && !gm_hidden(gi)) { high=rank; last=gi; }
    }
    return last;
}

static void cw_restore(void) {
    cw.pos=(CwPosition){0,cw.pack->spawn_x,cw.pack->spawn_y,cw.pack->spawn_dir,0,0,0,0,0};
    cw.minute=c3_rd16(cw.pack->start)%1440;
    cw.flags=cw.day=cw.mute=0;
    cw.tip=cw.recommended_by=cw.active_node=0;
    memset(&cw.life,0,sizeof(cw.life));
    memset(cw.memory,0,sizeof(cw.memory));
    memset(&cw.social,0,sizeof(cw.social));
    memset(&cw.bag,0,sizeof(cw.bag));
    memset(&cw.prog,0,sizeof(cw.prog));
    memset(&cw.districts,0,sizeof(cw.districts));
    memset(&cw.hist,0,sizeof(cw.hist));
    memset(&cw.errands,0,sizeof(cw.errands));
    memset(cw.chat,0,sizeof(cw.chat));
    memset(cw.said,0,sizeof(cw.said));
    memset(cw.recent,0,sizeof(cw.recent));
    memset(cw.met,0,sizeof(cw.met));
    memset(cw.lately,0,sizeof(cw.lately));
    cw.last_game=cw_last_played();
    cw.verdicts=cw.sought=cw.found=cw.talker=cw.called=cw.turns=cw.asking=cw.stood=cw.hailed=cw.tongue=cw.told=cw.page=0;
    cw.here=cw.came=cw.wet=cw.raining=0;
    cw.bag.credits=cw.pack->rental.credits;
    CwSave s;
    uint32_t ignored;
    if (!cw_read_save(CW_SAVE,&s,&cw.save_stamp) && !cw_read_save(CW_SAVE ".bak",&s,&ignored)) return;
    cw.minute=s.clock&65535;
    cw.mute=(s.clock>>16)&1;
    cw.flags=s.clock>>17;
    cw.day=s.day;
    if (s.version) {
        cw.bag=s.bag;
        cw.social=s.social;
        cw.prog=s.prog;
        cw.hist=s.hist;
        cw.districts=s.districts;
        cw.errands=s.errands;
        memcpy(cw.met,s.met,sizeof(cw.met));
        cw_reconcile(s.version==1);
    }
    memcpy(cw.memory,s.memory,sizeof(s.memory));
    if (s.version>=6) cw.life=s.life;
    else {
        cw.life.node=s.pos.node;
        for (int i=1;i<=32;i++) {
            cw.life.people[i].last_node=s.memory[i].last;
            cw.life.people[i].visits=s.social.visits[i];
        }
    }
    unsigned node=cw.life.node;
    CwPosition p=s.pos;
    if (p.stage>=4 || p.room>=cw.pack->room_count || p.dir>=4) return;
    if (!cw_floor_static(p.room,p.x,p.y)) {
        CwMap tmp;
        if (!cw_read_map_only(p.room, &tmp)) return;
        CwMap *m=&tmp;
        int best=1000, x0=p.x, y0=p.y;
        for (int y=0;y<CW_MAX_ROWS;y++) for(int x=0;x<CW_MAX_COLS;x++) {
            int dist=abs(x0-x)+abs(y0-y);
            if (dist<best && m->floor[y][x] && (m->floor[y][x]&3)!=2) {
                best=dist; p.x=x; p.y=y;
            }
        }
        if (best==1000) return;
        node=0;
    }
    if (node>=CW_NODES || p.portrait>CW_PORTRAITS || !*cw_label(&cw.pack->nodes[node].text))
        node=p.portrait=0;
    if (p.choice>1 || !*cw_label(&cw.pack->nodes[node].choice[p.choice].label)) p.choice=0;
    cw.pos=p;
    cw.active_node=node;
}

static int cw_rain(const CwMap *map);

/* Only opt-in residents vary their opening. Quest nodes always take precedence. */
static unsigned cw_greeting(const CwSpot *s, unsigned node) {
    unsigned id=s->identity;
    if (!id || node>=CW_NODES || cw.pack->nodes[node].grant || cw.pack->nodes[node].mask_hi || cw.pack->nodes[node].requires_flag) return node;
    const CwMind *mind=&cw.pack->minds[id];
    CwFriend *f=&cw.memory[id];
    unsigned now=cw.day*1440u+cw.minute;
    unsigned last=cw.life.people[id].last_node;
    int repeat=f->room && now-f->minute < mind->cooldown;
    if (f->room && f->room!=cw.pos.room+1 && mind->reunion && last!=mind->reunion)
        node=mind->reunion;
    else if (mind->rain && cw_rain(cw_map()) && last!=mind->rain)
        node=mind->rain;
    else if (repeat && mind->count && mind->count<=3) {
        if (!f->remaining) f->remaining=(1u<<mind->count)-1;
        unsigned choices=f->remaining;
        if (choices&(choices-1))
            for(int i=0;i<mind->count;i++) if (mind->reply[i]==last) choices &= ~(1u<<i);
        if (!f->seed) f->seed=0x9e3779b9u ^ id;
        unsigned start=cw_rand(&f->seed)%mind->count;
        for (int i=0;i<mind->count;i++) {
            unsigned k=(start+i)%mind->count;
            if (choices&(1u<<k)) {
                f->remaining &= ~(1u<<k);
                node=mind->reply[k];
                break;
            }
        }
    }
    f->room=cw.pos.room+1;
    f->minute=now;
    cw.life.people[id].last_node=node;
    return node;
}
