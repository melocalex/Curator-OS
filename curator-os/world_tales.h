/* Side stories ("causos") and conditional small talk, both authored as data.
 * A tale is a list of steps. Each step waits at a person, an object or a whole room and may
 * ask for a time of day, the weather, a ride, a deadline or a game played first. It can also follow
 * one person around town or offer two places. An answer, or the place chosen, can change later steps.
 * Small talk lets residents react to the letters and lets quiet ones say something new. */
enum { CW_NEED_RAIN=1, CW_NEED_DRY=2, CW_NEED_BIKE=4, CW_NEED_CAR=8, CW_NEED_WEEKEND=16 };
/* Facts about this very moment. The order matches WHEN in curator-world/tales.py. */
enum { CW_F_RAIN, CW_F_HOT, CW_F_NIGHT, CW_F_MORNING, CW_F_WEEKEND, CW_F_INDOOR, CW_F_OUTDOOR, CW_F_NOON,
       CW_F_LATE_NIGHT, CW_F_CROWD, CW_F_CAME, CW_F_BIKE, CW_F_CAR, CW_F_BROKE, CW_F_RICH, CW_F_TAPE,
       CW_F_TAPE_DUE, CW_F_TAPE_LATE, CW_F_FIRST, CW_F_FRIEND, CW_F_AWAY, CW_F_JAPAN, CW_F_USA, CW_F_PLAYED,
       CW_F_ERRAND, CW_F_DELIVERY, CW_F_ALONE, CW_F_WET, CW_F_BADGES, CW_F_DETECTIVE };
/* The first eleven describe the scenery. The rest are about the player and weigh more. */
enum { CW_F_SCENERY=11, CW_STRONG=5 };
enum { CW_ANYWHERE=255 };

static int cw_weekend(void) { return (cw.day+cw.pack->start_day)%7u>=5; }
static int cw_tale_done(int t) {
    return cw.pack->tales[t].count && cw.errands.step[t]>=cw.pack->tales[t].count;
}
/* The step the player can do next, or NULL while the tale is locked or finished. */
static CwTaleStep *cw_tale_step(int t) {
    CwTale *tale=&cw.pack->tales[t];
    int i=cw.errands.step[t];
    if (i>=tale->count || i>=CW_TALE_STEPS) return NULL;
    if (!i && (cw_page()<tale->letters || (tale->after && !cw_tale_done(tale->after-1)))) return NULL;
    return &tale->step[i];
}
/* Whether the second version of this step applies. Forks past the last step read the two letter decisions. */
static int cw_tale_other(int t) {
    int fork=cw_tale_step(t)->fork;
    if (fork>CW_TALE_STEPS) return (cw.hist.letters & (fork==CW_TALE_STEPS+1 ? 32 : 128))!=0;
    return fork && (cw.errands.pick[t] & (1u<<(fork-1)));
}
/* 1 or 2 for the place of the current step that this spot holds, 0 otherwise. With two places, an
 * earlier answer selects one. Without a fork the player chooses by going there. */
static int cw_tale_here(int t,int spot) {
    const CwTaleStep *s=cw_tale_step(t);
    if (!s) return 0;
    if (s->who) return spot!=CW_ANYWHERE && cw_map()->spots[spot].sprite_base && cw_map()->spots[spot].identity==s->who;
    int two=s->room2!=CW_NOWHERE, only=two && s->fork ? 1+cw_tale_other(t) : 0;
    if (only!=2 && s->room==cw.pos.room && s->spot==spot) return 1;
    return two && only!=1 && s->room2==cw.pos.room && s->spot2==spot ? 2 : 0;
}
static int cw_tale_hours(const CwTaleStep *s) {
    int h=cw.minute/60;
    if (s->start_hr==0 && s->end_hr==24) return 1;
    return s->start_hr<s->end_hr ? h>=s->start_hr && h<s->end_hr : h>=s->start_hr || h<s->end_hr;
}
/* A story never waits for a game that this card cannot start. */
static int cw_tale_startable(int gi) {
    if (gi<0 || gi>=gm_count()) return 0;
#ifdef __APPLE__
    if (cw_host_play) return 1;
#endif
    return gm_avail(gi);
}
/* Explain the first unmet condition. Returns 0 when the step can happen now. */
static int cw_tale_blocked(int t,char *why,size_t size) {
    const CwTaleStep *s=cw_tale_step(t);
    int rain=cw_rain(cw_map())>0, gi=s->play ? cw_rental_title(s->play-1) : -1;
    *why=0;
    if (cw_tale_startable(gi) && !(cw.errands.pick[t] & (1u<<cw.errands.step[t])))
        snprintf(why,size,cw_lang("Jogue %s primeiro.","Play %s first."),gm_title(gi));
    else if (!cw_tale_hours(s))
        snprintf(why,size,cw_lang("Volte das %uh às %uh.","Come back from %02u:00 to %02u:00."),s->start_hr,s->end_hr);
    else if ((s->need&CW_NEED_WEEKEND) && !cw_weekend())
        snprintf(why,size,"%s",cw_lang("Só no fim de semana.","Weekends only."));
    else if ((s->need&CW_NEED_RAIN) && !rain)
        snprintf(why,size,"%s",cw_lang("Espere a chuva começar.","Wait for the rain."));
    else if ((s->need&CW_NEED_DRY) && rain)
        snprintf(why,size,"%s",cw_lang("Espere a chuva passar.","Wait for the rain to stop."));
    else if ((s->need&CW_NEED_BIKE) && cw.riding!=1)
        snprintf(why,size,"%s",cw_lang("Chegue de bicicleta (L).","Arrive by bike (L)."));
    else if ((s->need&CW_NEED_CAR) && cw.riding!=2)
        snprintf(why,size,"%s",cw_lang("Chegue de Corsa.","Arrive in the Corsa."));
    return *why!=0;
}
static int cw_tale_at(int spot) {
    char why[64];
    int found=-1, best=0;
    /* Several stories can wait at one person: first the one being followed, then those already begun. */
    for (int t=0;t<CW_TALES;t++) if (cw_tale_here(t,spot)) {
        int rank=cw_tale_blocked(t,why,sizeof(why)) ? 1 : cw.errands.track==t+1 ? 4 : cw.errands.step[t] ? 3 : 2;
        if (rank>best) { found=t; best=rank; }
    }
    return found;
}
static unsigned cw_tale_node(int t,int spot) {
    const CwTaleStep *s=cw_tale_step(t);
    return cw_tale_here(t,spot)==2 || cw_tale_other(t) ? c3_rd16(s->alt) : c3_rd16(s->node);
}
/* A launched game counts for the step that waits for it. That step's answer bit is free until it is done.
 * The caller saves. */
static void cw_tale_played(int gi) {
    for (int t=0;t<CW_TALES;t++) {
        const CwTaleStep *s=cw_tale_step(t);
        if (s && s->play && cw_rental_title(s->play-1)==gi) cw.errands.pick[t]|=1u<<cw.errands.step[t];
    }
}
/* Dialogue for the current step held by this spot, or 0 to keep the usual conversation. */
static unsigned cw_tale_talk(int spot) {
    char why[64];
    int t=cw_tale_at(spot);
    if (t<0) return 0;
    if (cw_tale_blocked(t,why,sizeof(why))) {
        if (cw.errands.step[t]) show_toast(why);
        return 0;
    }
    return cw_tale_node(t,spot);
}
static void cw_tale_advance(int t,int second) {
    const CwTaleStep *s=cw_tale_step(t);
    if (!s) return;
    CwTale *tale=&cw.pack->tales[t];
    CwErrands errands=cw.errands;
    uint8_t reais=cw.prog.reais, trust=cw.life.people[tale->friend].trust;
    int i=cw.errands.step[t]++;
    cw.errands.pick[t]=(cw.errands.pick[t]&~(1u<<i)) | (second ? 1u<<i : 0);
    cw.errands.mark[t]=(uint16_t)cw_now();
    cw.errands.track=t+1;
    int done=cw_tale_done(t);
    if (done) {
        cw.errands.track=0;
        cw.prog.reais=reais+tale->reais>255 ? 255 : reais+tale->reais;
        if (tale->friend) cw.life.people[tale->friend].trust=trust+tale->trust>100 ? 100 : trust+tale->trust;
    }
    if (!cw_save()) {
        cw.errands=errands;
        cw.prog.reais=reais;
        cw.life.people[tale->friend].trust=trust;
        return;
    }
    char note[128];
    if (done) snprintf(note,sizeof(note),cw_lang("%s · completo! +R$%u","%s · complete! +R$%u"),cw_label(&tale->name),tale->reais);
    else snprintf(note,sizeof(note),"%s",cw_label(&tale->step[i+1].hint));
    show_toast(note);
    curator_sfx(done ? CSFX_MUSEUM : CSFX_CONFIRM,g_prefs.ui_sounds);
}
/* Steps that only ask to arrive somewhere open by themselves once the hero stops. */
static void cw_tale_arrive(void) {
    char why[64];
    if (cw.moving || cw.bus_menu || cw.bus_ride || cw.rental || cw.school_menu || cw.pirate_menu ||
        cw.hist_shot || cw.hist_finale || cw.game_pov) return;
    int t=cw_tale_at(CW_ANYWHERE);
    if (t<0 || cw_tale_blocked(t,why,sizeof(why))) return;
    unsigned scene=cw_tale_node(t,CW_ANYWHERE)<<21 | cw.pos.room<<11 | cw.pos.y<<6 | cw.pos.x;
    if (cw.arrived==scene) return;
    cw.arrived=scene;  /* Left with B, it comes back after a step. */
    cw.pos.portrait=0;
    cw.life.speaker=0;
    cw_begin_node(scene>>21);
}
/* A missed deadline sends the tale back to whoever gave the task. */
static void cw_tale_minute(void) {
    for (int t=0;t<CW_TALES;t++) {
        const CwTaleStep *s=cw_tale_step(t);
        int i=cw.errands.step[t];
        if (!s || !i || !s->minutes) continue;
        int spent=(int16_t)((uint16_t)cw_now()-cw.errands.mark[t]);
        if (spent<0) cw.errands.mark[t]=(uint16_t)cw_now();
        if (spent<=s->minutes) continue;
        cw.errands.step[t]=i-1;
        cw.errands.pick[t]&=~(1u<<(i-1));
        show_toast(cw_lang("Passou do tempo. Volte e tente de novo.","Time ran out. Go back and try again."));
    }
}

/* Runs every frame: remembers where the player came from and whether they got wet on the way. */
static void cw_notice(void) {
    if (cw.here!=cw.pos.room+1) {
        cw.came=cw.here && cw_shared(cw.here-1) ? 0 : cw.here; /* A lent home has no name to tell. */
        cw.wet=cw.here && cw.raining && cw_map()->indoor;
        cw.here=cw.pos.room+1;
    }
    cw.raining=cw_rain(cw_map())>0;
}
static unsigned cw_facts(const CwSpot *who) {
    int h=cw.minute/60, tapes=0, due=0, late=0, others=0, errand=0, solved=0, japan=0, usa=0;
    unsigned now=cw_now(), f=0;
    for (int g=0;g<CW_GAMES;g++) if (cw.bag.due[g]) {
        tapes=1;
        if (cw.bag.due[g]<now) late=1;
        else if (cw.bag.due[g]-now<1440) due=1;
    }
    cw.neighbor=-1;
    for (int i=0;i<CW_SPOTS;i++) {
        const CwSpot *s=&cw_map()->spots[i];
        if (s==who || !s->sprite_base || !cw_spot_active_now(s) || !cw_human(s)) continue;
        others++;
        if (cw.neighbor<0 || (s->identity && !cw_map()->spots[cw.neighbor].identity)) cw.neighbor=i;
    }
    for (int t=0;t<CW_TALES;t++) errand|=cw.errands.step[t] && !cw_tale_done(t);
    for (int i=0;i<CW_CASES;i++) solved+=cw.districts.stage[i]==3;
    for (int r=0;r<cw.pack->room_count;r++) if (cw_is_visited(r)) {
        int region=cw_region_of(r);
        japan|=region==1;
        usa|=region==2;
    }
    const uint8_t on[]={
        [CW_F_RAIN]=cw_rain(cw_map())>0, [CW_F_HOT]=cw_heat_level(cw_map())>=2, [CW_F_NIGHT]=h>=19 || h<5,
        [CW_F_MORNING]=h>=5 && h<11, [CW_F_WEEKEND]=cw_weekend(), [CW_F_INDOOR]=cw_map()->indoor,
        [CW_F_OUTDOOR]=!cw_map()->indoor, [CW_F_NOON]=h>=11 && h<14, [CW_F_LATE_NIGHT]=h>=23 || h<5,
        [CW_F_CROWD]=others>=3, [CW_F_CAME]=cw.came>0, [CW_F_BIKE]=cw.riding==1, [CW_F_CAR]=cw.riding==2,
        [CW_F_BROKE]=cw.prog.reais<5, [CW_F_RICH]=cw.prog.reais>=60, [CW_F_TAPE]=tapes, [CW_F_TAPE_DUE]=due,
        [CW_F_TAPE_LATE]=late, [CW_F_FIRST]=cw.first, [CW_F_FRIEND]=cw.life.people[who->identity].trust>=30,
        [CW_F_AWAY]=cw.since>=3*1440, [CW_F_JAPAN]=japan, [CW_F_USA]=usa,
        [CW_F_PLAYED]=cw.life.news && now-cw.life.news_time<1440, [CW_F_ERRAND]=errand,
        [CW_F_DELIVERY]=cw.prog.rq_kind && cw.prog.rq_stage>0, [CW_F_ALONE]=!others, [CW_F_WET]=cw.wet,
        [CW_F_BADGES]=cw_popcount32(cw.hist.badges_mask)>=5, [CW_F_DETECTIVE]=solved>=3 };
    for (unsigned i=0;i<sizeof(on);i++) f|=(unsigned)(on[i]!=0)<<i;
    return f;
}
/* 0 means the line does not fit. Otherwise, the more it knows about this moment, the higher it scores. */
static int cw_line_score(const CwTalk *line,int k,unsigned id,unsigned facts) {
    int page=cw_page();
    unsigned answer=(cw.hist.letters&32 ? 1 : 2) | (cw.hist.letters&128 ? 4 : 8), when=c3_rd32(line->when);
    if (!c3_rd16(line->node) || (when&facts)!=when || page<line->from || page>line->to) return 0;
    if (line->who && (line->who!=id || (cw.errands.heard[k>>3] & (1u<<(k&7))))) return 0;
    if ((line->answer&answer)!=line->answer || (line->after && !cw_tale_done(line->after-1))) return 0;
    if (line->style && line->style!=cw.pack->profiles[id].style) return 0;
    if (line->region && line->region!=cw_region()+1) return 0;
    if (line->game && (line->game!=cw.life.news || !(facts & (1u<<CW_F_PLAYED)))) return 0;
    for (int i=0;i<16;i++) if (cw.recent[i]==k+1) return 0;
    if (line->near) {
        int seen=0;
        for (int i=0;i<CW_SPOTS;i++) {
            const CwSpot *s=&cw_map()->spots[i];
            seen|=s->identity==line->near && s->sprite_base && cw_spot_active_now(s);
        }
        if (!seen) return 0;
    }
    return 1 + (line->who ? 8 : 0) + (line->near ? 4 : 0) + (line->game ? 4 : 0) + (line->style ? 1 : 0) +
           (line->region ? 1 : 0) + (line->from || line->to<31 ? 2 : 0) +
           cw_popcount32(when & ((1u<<CW_F_SCENERY)-1)) + 4*cw_popcount32(when>>CW_F_SCENERY);
}
/* A remark about this moment. Before the person's own line it works as an opening, so nothing is hidden. */
static unsigned cw_talk(const CwSpot *s,unsigned node) {
    unsigned id=s->identity;
    const CwNode *n=&cw.pack->nodes[node];
    cw.line=cw.line_score=0;
    if (!id || node>=CW_NODES || n->grant || n->mask_hi || n->requires_flag) return node;
    unsigned facts=cw_facts(s);
    int start=(int)((id*31+cw.chat[id]*7+cw.day)%CW_LINES), best=-1, high=0;
    for (int j=0;j<CW_LINES;j++) {
        int k=(start+j)%CW_LINES, score=cw_line_score(&cw.pack->talk[k],k,id,facts);
        if (score>high) { best=k; high=score; }
    }
    int spoken=cw.said[id>>3]>>(id&7)&1, serves=n->choice[0].action || n->choice[1].action;
    int turn=cw.chat[id]++&1, strong=high>=CW_STRONG;
    int use=best>=0 && (!spoken ? strong : serves ? strong && !turn : strong || turn || !cw.pack->minds[id].count);
    if (!use || !spoken || serves) cw.said[id>>3]|=1u<<(id&7);
    if (!use) return node;
    const CwTalk *line=&cw.pack->talk[best];
    if (line->who) cw.errands.heard[best>>3]|=1u<<(best&7);
    if (line->near) for (int i=0;i<CW_SPOTS;i++) if (cw_map()->spots[i].identity==line->near) cw.neighbor=i;
    cw.recent[cw.recent_at++&15]=best+1;
    cw.line=best+1;
    cw.line_score=high;
    cw.then=!spoken || serves ? node : 0;
    return c3_rd16(line->node);
}
/* Fill {game}, {neighbor} and {place} with what is true right now. Names stop at the first " ·".
 * A conversation reopened from a save no longer knows the neighbor or the last place. */
static const char *cw_say(CwLabel *label) {
    static char out[384];
    const char *t=cw_label(label);
    if (!strchr(t,'{')) return t;
    size_t used=0;
    while (*t && used+1<sizeof(out)) {
        const char *word=NULL;
        size_t skip=0;
        if (!strncmp(t,"{game}",6)) { word=cw_game_name(cw.life.news-1); skip=6; }
        else if (!strncmp(t,"{neighbor}",10)) { word=cw.neighbor>=0 ? cw_label(&cw_map()->spots[cw.neighbor].name) : cw_lang("o pessoal","everyone"); skip=10; }
        else if (!strncmp(t,"{place}",7)) { word=cw_label(&cw.pack->meta[cw.came ? cw.came-1 : cw.pos.room].name); skip=7; }
        if (!word) { out[used++]=*t++; continue; }
        const char *end=strstr(word," \xC2\xB7");
        size_t len=end ? (size_t)(end-word) : strlen(word);
        if (len>=sizeof(out)-used) len=sizeof(out)-used-1;
        memcpy(out+used,word,len);
        used+=len;
        t+=skip;
    }
    out[used]=0;
    return out;
}
