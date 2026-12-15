/* Reverse distance fields shared across patrols. Costs favour sidewalks. */
enum { CW_CELLS=CW_MAX_COLS*CW_MAX_ROWS };
typedef struct { int valid, goal; uint16_t dist[CW_CELLS]; } CwField;
static CwField cw_fields[2];
static int cw_cursor, cw_searches;
static void cw_reset_paths(void) {
    cw_fields[0].valid=cw_fields[1].valid=0;
    cw_cursor=0;
}
static int cw_blocked(int x,int y,int actor) {
    if (cw.pos.x==x && cw.pos.y==y) return 1;
    if (cw.moving && cw.pos.x-cw_dx[cw.pos.dir]==x && cw.pos.y-cw_dy[cw.pos.dir]==y) return 1;
    return cw_npc_at(x,y,actor);
}
/* Before entering a straight one-tile passage, check its entire length.
 * The first actor to step inside holds both ends of its current step. */
static int cw_passage_busy(int x,int y,int dir,int actor) {
    int dx=cw_dx[dir],dy=cw_dy[dir];
    while (cw_floor_static(cw.pos.room,x,y)) {
        if (cw_floor_static(cw.pos.room,x-dy,y+dx) || cw_floor_static(cw.pos.room,x+dy,y-dx)) break;
        if (cw_blocked(x,y,actor)) return 1;
        x+=dx;
        y+=dy;
    }
    return 0;
}
static int cw_route(int actor,int tx,int ty) {
    CwMap *m=cw_map();
    CwNpcState *n=&cw.npc[actor];
    if (!cw_floor_static(cw.pos.room,tx,ty)) return -1;
    int goal=ty*CW_MAX_COLS+tx;
    CwField *field=NULL;
    int avoid=n->blocked>=3;
    for(int i=0;!avoid && i<2;i++)
        if (cw_fields[i].valid && cw_fields[i].goal==goal) field=&cw_fields[i];
    if (!field) {
        if (cw_searches>=2) return -2;
        cw_searches++;
        field=&cw_fields[cw_cursor++ & 1];
        field->goal=goal;
        field->valid=!avoid;
        memset(field->dist,255,sizeof(field->dist));
        uint16_t queue[CW_CELLS];
        uint8_t queued[CW_CELLS]={0};
        int head=0,tail=1;
        queue[0]=goal;
        field->dist[goal]=0;
        queued[goal]=1;
        while(head<tail && head<4*CW_CELLS) {
            int pos=queue[head++%CW_CELLS],x=pos%CW_MAX_COLS,y=pos/CW_MAX_COLS;
            queued[pos]=0;
            int cost=field->dist[pos]+((m->floor[y][x]&3)==3?3:1);
            for(int d=0;d<4;d++) {
                int u=x+cw_dx[d],v=y+cw_dy[d],next=v*CW_MAX_COLS+u;
                if (!cw_floor_static(cw.pos.room,u,v) || (m->floor[v][u]&3)==2 ||
                    cost>=field->dist[next] || (avoid && cw_blocked(u,v,actor))) continue;
                field->dist[next]=cost;
                if (!queued[next]) {
                    queue[tail++%CW_CELLS]=next;
                    queued[next]=1;
                }
            }
        }
    }
    int best=-1,score=65535;
    for(int d=0;d<4;d++) {
        int u=n->x+cw_dx[d],v=n->y+cw_dy[d];
        if (!cw_floor_static(cw.pos.room,u,v) || (m->floor[v][u]&3)==2) continue;
        int risk=(m->floor[v][u]&3)==3;
        int cost=field->dist[v*CW_MAX_COLS+u]+1+2*risk;
        if (cost>field->dist[n->y*CW_MAX_COLS+n->x] || cw_blocked(u,v,actor) || cw_passage_busy(u,v,d,actor)) continue;
        if (n->reversed && u==n->prev_x && v==n->prev_y && (u!=tx || v!=ty)) continue;
        if (2*cost+risk<score) { best=d; score=2*cost+risk; }
    }
    return best;
}
