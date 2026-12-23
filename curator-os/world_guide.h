/* Route guide. The pack lists the exits of every room, so one breadth-first pass from the
 * destination finds which door of the current room is closest to it. The compiler rejects
 * doors without a way back, so distances hold in both directions. */
static CwTaleStep *cw_guide_tale(void) {
    return cw.errands.track ? cw_tale_step(cw.errands.track-1) : NULL;
}
/* A step that follows a person has no fixed room. The player works it out from the hint. */
static int cw_guide_goal(void) {
    const CwTaleStep *tale=cw_guide_tale();
    if (tale) return tale->who ? -1 : tale->room2!=CW_NOWHERE && tale->fork && cw_tale_other(cw.errands.track-1) ? tale->room2 : tale->room;
    int i=cw_page();
    if (i>=CW_PAGES) return cw_rq_active_room();
    return (cw.hist.letters&64) ? -1 : cw_letters[i].room;
}
/* The other room while the player may still choose between two places, or -1. */
static int cw_guide_rival(void) {
    const CwTaleStep *tale=cw_guide_tale();
    return tale && !tale->fork && !tale->who && tale->room2!=CW_NOWHERE ? tale->room2 : -1;
}
/* The nearest tile from which one can step over a joined side, and how far it is, or -1. */
static int cw_seam(int side,int *x,int *y) {
    const CwMap *m=cw_map();
    int best=-1, across=side<2;
    for (int i=0;i<(across ? m->cols : m->rows);i++) {
        int a=across ? i : side==2 ? m->cols-1 : 0, b=across ? (side ? 0 : m->rows-1) : i, u=a+cw_dx[side], v=b+cw_dy[side];
        const CwSection *s=cw_land_at(&u,&v);
        int far=abs(a-cw.pos.x)+abs(b-cw.pos.y);
        if (!m->floor[b][a] || !s || !s->map.floor[v][u] || (best>=0 && far>=best)) continue;
        best=far;
        *x=a;
        *y=b;
    }
    return best;
}
static void cw_guide_update(void) {
    int goal=cw_guide_goal(), rival=cw_guide_rival();
    if (rival==cw.pos.room || (rival>=0 && goal>=0 && cw_region_of(goal)!=cw_region() && cw_region_of(rival)==cw_region())) goal=rival;
    int key=(cw.pos.room<<20 | (goal&1023)<<10 | (rival&1023))+1;
    if (cw.way_key==key) return;
    cw.way_key=key;
    cw.way_door=-1;
    cw.way_hops=0;
    if (goal<0 || goal>=cw.pack->room_count || goal==cw.pos.room) return;
    int fly=cw_region_of(goal)!=cw_region();
    if (fly) { /* A goal in another country: to the airport here, and there to the gate. */
        for (int i=0;i<CW_AIRPORTS;i++) if (cw_region_of(cw.pack->ports[i].room)==cw_region()) goal=cw.pack->ports[i].room;
        if (goal==cw.pos.room) {
            for (int d=0,near=CW_CELLS;d<CW_DOORS;d++) {
                const CwDoor *gate=&cw_map()->doors[d];
                int far=abs(gate->x-cw.pos.x)+abs(gate->y-cw.pos.y);
                if (!gate->w || gate->room!=CW_NOWHERE || far>=near) continue;
                near=far;
                cw.way_door=d;
                cw.way_hops=1;
            }
            return;
        }
    }
    uint16_t dist[CW_ROOMS],queue[CW_ROOMS];
    memset(dist,255,sizeof(dist));
    int head=0,tail=1;
    queue[0]=goal;
    dist[goal]=0;
    if (rival>=0 && rival!=goal && !fly) { queue[tail++]=rival; dist[rival]=0; }
    while (head<tail) {
        int room=queue[head++];
        for (int d=0;d<CW_DOORS+4;d++) {
            int next=cw.pack->exits[room][d]-1;
            if (next<0 || next>=cw.pack->room_count || dist[next]!=CW_NOWHERE) continue;
            dist[next]=dist[room]+1;
            queue[tail++]=next;
        }
    }
    int best=CW_NOWHERE*CW_CELLS;
    for (int d=0;d<CW_DOORS;d++) {
        const CwDoor *door=&cw_map()->doors[d];
        if (!door->w || door->room>=cw.pack->room_count) continue;
        /* Equal routes go through the exit nearest to the player. */
        int cost=dist[door->room]*CW_CELLS+abs(door->x-cw.pos.x)+abs(door->y-cw.pos.y);
        if (cost>=best) continue;
        best=cost;
        cw.way_door=d;
        cw.way_hops=dist[door->room]+1+fly;
    }
    for (int d=0;d<4;d++) { /* A joined side is an exit as wide as the floor on it. */
        int room=cw_map()->near[d]-1, x, y, far=room<0 ? -1 : cw_seam(d,&x,&y);
        if (far<0 || dist[room]*CW_CELLS+far>=best) continue;
        best=dist[room]*CW_CELLS+far;
        cw.way_door=CW_DOORS+d;
        cw.way_hops=dist[room]+1+fly;
    }
}
/* The person or object holding the current letter, in the room where it waits. */
static int cw_guide_letter(int spot) {
    int i=cw_page();
    return i<CW_PAGES && !(cw.hist.letters&64) && cw.pos.room==cw_letters[i].room && cw_letter_spot(i,spot) &&
           cw_map()->spots[spot].sprite_base!=CW_FOLK;
}
/* Anyone or anything worth a visit here: a letter, a side story or an open district case. */
static int cw_guide_spot(int spot) {
    char why[64];
    int id=cw.pack->cases[cw.pos.room].id, t=cw_tale_at(spot);
    if (cw_guide_letter(spot) || (t>=0 && !cw_tale_blocked(t,why,sizeof(why)))) return 1;
    return id && id<=CW_CASES && cw.districts.stage[id-1]==1 && cw.pack->cases[cw.pos.room].evidence==spot;
}
static void cw_guide_draw(const CuratorPalette *P) {
    CwTaleStep *tale=cw_guide_tale();
    int i=cw_page(), found=!tale && i<CW_PAGES && (cw.hist.letters&64);
    int goal=cw_guide_goal();
    char line[112];
    if (found) snprintf(line,sizeof(line),"%s",cw_lang("Carta nova · Y","New letter · Y"));
    else if (tale && tale->who) snprintf(line,sizeof(line),"%s",cw_label(&tale->hint));
    else {
        if (goal<0 || goal>=cw.pack->room_count) return;
        char why[64];
        const char *place=tale ? cw_label(&cw.pack->tales[cw.errands.track-1].name) : i<CW_PAGES ? cw_letters[i].place : cw_label(&cw.pack->meta[goal].name);
        if (cw.way_door>=0)
            snprintf(line,sizeof(line),cw_lang("%s · faltam %d","%s · %d away"),place,cw.way_hops);
        else if (tale && cw_tale_blocked(cw.errands.track-1,why,sizeof(why))) snprintf(line,sizeof(line),"%s",why);
        else {
            const CwSpot *late=NULL;
            for (int s=0;s<CW_SPOTS;s++) {
                const CwSpot *spot=&cw_map()->spots[s];
                if (!spot->w || !(tale ? cw_tale_here(cw.errands.track-1,s) : cw_guide_letter(s))) continue;
                if (cw_spot_active_now(spot)) { late=NULL; break; }
                late=spot;
            }
            if (late) snprintf(line,sizeof(line),cw_lang("%s · das %uh às %uh","%s · %02u:00 to %02u:00"),place,late->start_hr,late->end_hr);
            else snprintf(line,sizeof(line),cw_lang("%s · aqui","%s · here"),place);
        }
    }
    int w=typo_measure(TYPE_META,line)+34;
    if (w>320) w=320;
    cw_blend_rect(12,44,w,22,RGB565(18,28,40),205);
    draw_role_text(g_fb,34,47,w-28,line,P->positive,TYPE_META);
    if (found || cw.way_door<0) {
        for (int j=0;j<5;j++) fill_rect(g_fb,23-j,49+j,2*j+1,1,P->positive);
        for (int j=0;j<4;j++) fill_rect(g_fb,20+j,54+j,7-2*j,1,P->positive);
        return;
    }
    int dx, dy;
    if (cw.way_door<CW_DOORS) {
        const CwDoor *door=&cw_map()->doors[cw.way_door];
        dx=2*(door->x-cw.pos.x)+door->w-1;
        dy=2*(door->y-cw.pos.y)+door->h-1;
    } else {
        int side=cw.way_door-CW_DOORS, x=0, y=0;
        cw_seam(side,&x,&y);
        dx=x+cw_dx[side]-cw.pos.x;
        dy=y+cw_dy[side]-cw.pos.y;
    }
    for (int j=0;j<6;j++) {
        if (abs(dx)>=abs(dy)) fill_rect(g_fb,dx>0?26-j:20+j,54-j,1,2*j+1,P->positive);
        else fill_rect(g_fb,23-j,dy>0?57-j:51+j,2*j+1,1,P->positive);
    }
}
