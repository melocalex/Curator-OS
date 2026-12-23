/* Native social decisions. Profile IDs are append-only cast IDs, zero means scenery. */
static int cw_badge_find_rom(int b);
static int cw_badge_ra_progress(int b,int *total);
static const char *cw_game_name(int b);
static unsigned cw_region_of(int r) { return cw.pack->meta[r].region; } /* 0 Brazil, 1 Japan, 2 United States */
static unsigned cw_region(void) { return cw_region_of(cw.pos.room); }

static void cw_bond(int id) {
    if (!id) return;
    CwBond *p=&cw.life.people[id];
    unsigned now=cw_now()+1;
    cw.since=p->last_chat && now>p->last_chat ? now-p->last_chat : 0;
    cw.first=!p->last_chat;
    if (!p->last_chat || (now>=p->last_chat && now-p->last_chat>=240)) {
        int gain=1+cw.pack->profiles[id].social/30;
        p->trust=p->trust+gain>100 ? 100 : p->trust+gain;
        p->last_chat=now;
    }
}

/* Catch up in at most three hops, even when a bus ride or sleeping skips time.
 * A contact only hears about launches from their own social chain. */
static void cw_spread(int from,int to) {
    if (!from || !to || !cw.life.news || cw_now()-cw.life.news_time>=1440) return;
    CwBond *a=&cw.life.people[from], *b=&cw.life.people[to];
    if (a->news==cw.life.news && !b->news) {
        b->news=a->news;
        b->source=from;
    }
}
static void cw_community_tick(void) {
    unsigned elapsed=cw_now()-cw.life.news_time;
    if (!cw.life.news || elapsed>=1440) return;
    int from=cw.life.origin;
    for (unsigned hop=1;from && hop<=3 && elapsed>=hop*60;hop++) {
        int to=cw.pack->profiles[from].contact;
        cw_spread(from,to);
        from=to;
    }
}

static void cw_game_played(int b) {
    if ((unsigned)b>=20) return;
    cw.life.played|=1u<<b;
    int id=cw.active_node ? cw.life.speaker : 0;
    if (!id) return;
    CwBond *p=&cw.life.people[id];
    int first=!(p->played & (1u<<b));
    p->played|=1u<<b;
    p->favorite=b+1;
    if (first) {
        int bonus=(cw.recommended_by==id && cw.tip==b+1) ? 6 : 2;
        p->trust=p->trust+bonus>100 ? 100 : p->trust+bonus;
        if (cw.pack->profiles[id].competitive>=70 && p->rivalry<100) p->rivalry++;
        if (cw.life.reputation[cw_region()]<100) cw.life.reputation[cw_region()]++;
    }
    for (int i=1;i<256;i++) cw.life.people[i].news=cw.life.people[i].source=0;
    p->news=cw.life.news=b+1;
    cw.life.origin=id;
    cw.life.news_time=cw_now();
}

/* Score only on request. One global shuffle cycle, then prefer unseen games
 * for this relationship. Never spend a recommendation on a missing ROM. */
static int cw_suggest(int id) {
    const CwProfile *style=&cw.pack->profiles[id];
    CwBond *p=&cw.life.people[id];
    unsigned available=0;
    for(int b=0;b<20;b++) if(cw_badge_find_rom(b)>=0) available|=1u<<b;
    if (!available) return 0;
    unsigned pool=available & ~cw.life.suggested;
    if (!pool) { cw.life.suggested=0; pool=available; }
    if ((pool & (pool-1)) && cw.life.last_game) pool &= ~(1u<<(cw.life.last_game-1));
    int best=-1, high=-1;
    for(int b=0;b<20;b++) if(pool & (1u<<b)) {
        int score=!(cw.life.played&(1u<<b)) ? 130 : 0;
        for(int k=0;k<3;k++) if(style->games[k]==b) score+=95-20*k;
        if (!(p->played & (1u<<b))) score+=style->curiosity/4;
        if (p->news==b+1 && cw_now()-cw.life.news_time<1440) score+=35;
        if (cw.life.reputation[cw_region()]>=4 && style->games[1]==b) score+=25;
        if (p->trust>=12 && (b==6 || b==8 || b==16)) score+=20;
        score+=(id*17+b*7+cw.day*11)%17;
        if (score>high) { best=b; high=score; }
    }
    if(best<0) return 0;
    cw.life.suggested|=1u<<best;

    cw.life.last_game=best+1;
    return best+1;
}

static void cw_tip_next(void) {
    int id=cw.life.speaker;
    cw.tip=cw_suggest(id);
    cw.rival_score=0;
    if (cw.life.people[id].favorite && cw.pack->profiles[id].competitive>=70)
        cw.rival_score=cw_badge_ra_progress(cw.life.people[id].favorite-1,NULL);
    if (!cw.tip) show_toast(cw_lang("Nenhuma fita disponível.","No games available."));
}

/* Pick among authored, reachable waypoints. Never route towards the player tile. */
static int cw_next_stop(const CwSpot *s,CwNpcState *n,uint32_t seed) {
    const CwProfile *style=&cw.pack->profiles[s->identity];
    int best=(n->patrol_idx+1)%s->patrol_len, high=-999;
    int weather=cw_rain(cw_map()) || cw_heat_level(cw_map())>=2;
    for (int j=0;j<s->patrol_len;j++) {
        int x=s->patrol_x[j],y=s->patrol_y[j];
        if (j==n->patrol_idx || (x==cw.pos.x && y==cw.pos.y)) continue;
        int dist=abs(x-cw.pos.x)+abs(y-cw.pos.y);
        int score=(int)((seed>>(j*4))&15)*style->curiosity/30;
        if (weather && (cw_map()->floor[y][x]&8)) score+=100;
        if (dist<=3) score+=style->social/2+cw.life.people[s->identity].trust/4;
        if (j==0 && (cw.minute/60==12 || cw.minute/60>=20)) score+=32;
        if (j==(n->patrol_idx+1)%s->patrol_len) score+=12;
        if (score>high) { best=j; high=score; }
    }
    return best;
}
