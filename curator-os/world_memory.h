/* CW05's first 24 bytes remain readable. Extra state is versioned and checksummed. */
typedef struct {
    uint32_t edition;
    CwPosition pos;
    uint32_t crc, clock, clock_crc;
    uint32_t version, day;
    CwFriend memory[33];
    CwBag bag;
    CwSocial social;
    CwProgress prog;
    CwHistory hist;
    CwDistricts districts;
    CwFriend extra[256-33];
    CwLife life;
    uint32_t checksum;
} CwSave;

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

static int cw_read_save(const char *name, CwSave *s, uint32_t *stamp) {
    FILE *f = fopen(name, "rb");
    if (!f) { *stamp=0; return 0; }
    memset(s,0,sizeof(*s));
    size_t len = fread(s,1,sizeof(*s),f);
    int end = fgetc(f)==EOF && !ferror(f);
    fclose(f);
    *stamp=cw_stamp(s,len);
    const size_t v5=offsetof(CwSave,extra)+4;
    const size_t v4=offsetof(CwSave,districts)+4;
    const size_t v3=offsetof(CwSave,hist)+4;
    const size_t v2=offsetof(CwSave,prog)+4;
    const size_t v1=offsetof(CwSave,social)+4;
    if (!end || (len!=24 && len!=v1 && len!=v2 && len!=v3 && len!=v4 && len!=v5 && len!=sizeof(*s))) return 0;
    if (s->edition!=cw.edition || s->crc!=c3_crc32((uint8_t*)s,12) ||
        s->clock_crc!=c3_crc32((uint8_t*)&s->clock,4) || (s->clock&65535)>=1440 ||
        (s->clock>>17) >= (1u<<cw.pack->flag_count)) return 0;
    if (len==24) return 1;
    if (len==v1) {
        uint32_t crc;
        memcpy(&crc,(uint8_t*)s+len-4,4);
        memset(&s->social,0,sizeof(s->social));
        memset(&s->prog,0,sizeof(s->prog));
        memset(&s->hist,0,sizeof(s->hist));
        return s->version==1 && crc==c3_crc32((uint8_t*)s,len-4);
    }
    if (len==v2) {
        uint32_t crc;
        memcpy(&crc,(uint8_t*)s+len-4,4);
        memset(&s->prog,0,sizeof(s->prog));
        memset(&s->hist,0,sizeof(s->hist));
        return s->version==2 && s->social.count<=CW_OFFERS && crc==c3_crc32((uint8_t*)s,len-4);
    }
    if (len==v3) {
        uint32_t crc;
        memcpy(&crc,(uint8_t*)s+len-4,4);
        memset(&s->hist,0,sizeof(s->hist));
        return s->version==3 && s->social.count<=CW_OFFERS && crc==c3_crc32((uint8_t*)s,len-4);
    }
    if (len==v4) {
        uint32_t crc;
        memcpy(&crc,(uint8_t*)s+len-4,4);
        memset(&s->districts,0,sizeof(s->districts));
        return s->version==4 && s->social.count<=CW_OFFERS && crc==c3_crc32((uint8_t*)s,len-4);
    }
    for (int i=0;i<CW_CASES;i++) if (s->districts.stage[i]>3) return 0;
    if (len==v5) {
        uint32_t crc;
        memcpy(&crc,(uint8_t*)s+len-4,4);
        memset(s->extra,0,sizeof(s->extra));
        return s->version==5 && s->social.count<=CW_OFFERS && crc==c3_crc32((uint8_t*)s,len-4);
    }
    return s->life.last_game<=20 && s->life.news<=20 && s->version==6 && s->social.count<=CW_OFFERS &&
           s->checksum==c3_crc32((uint8_t*)s,sizeof(*s)-4);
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
    s.crc=c3_crc32((uint8_t*)&s,12);
    s.clock=cw.minute | (cw.mute<<16) | (cw.flags<<17);
    s.clock_crc=c3_crc32((uint8_t*)&s.clock,4);
    s.version=6;
    s.life=cw.life;
    s.life.node=cw.active_node;
    if (!cw.active_node) s.life.speaker=0;
    memcpy(s.extra,cw.memory+33,sizeof(s.extra));
    s.districts=cw.districts;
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

static void cw_restore(void) {
    cw.pos=(CwPosition){0,cw.pack->spawn_x,cw.pack->spawn_y,cw.pack->spawn_dir,0,0,0,0};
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
        cw_reconcile(s.version==1);
    }
    memcpy(cw.memory,s.memory,sizeof(s.memory));
    if (s.version==6) {
        cw.life=s.life;
        memcpy(cw.memory+33,s.extra,sizeof(s.extra));
    } else {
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
