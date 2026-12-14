/* Curator World. CW01 is compiled by curator-world/build.py.
 * All disk fields are byte-aligned except the leading LE RGB565 atlas.
 * One room resident. No filesystem work from the renderer or movement. */
#define CW_PACK SD_ROOT "/frogui/curator/curator_world.cwp"
#define CW_SAVE SD_ROOT "/frogui/curator/world-saturday.sav"
typedef struct { uint8_t pt[2], en[2]; } CwLabel;
typedef struct { CwLabel label; uint8_t action, dest; } CwChoice;
typedef struct { CwLabel speaker, text; CwChoice choice[2]; uint8_t reserved[4]; } CwNode;
typedef struct { uint8_t x,y,room,tx,ty; } CwDoor;
typedef struct { uint8_t x,y,sprite; CwLabel name; uint8_t node[4]; } CwSpot;
typedef struct {
    CwLabel name;
    uint8_t crc[4], floor[18][25];
    CwDoor doors[4];
    CwSpot spots[6];
} CwMap;
typedef struct {
    uint16_t atlas[16][80][64];
    uint16_t portraits[4][48][48];
    CwMap maps[5];
    CwNode nodes[64];
    uint8_t games[4][2];
    char strings[16384];
} CwPack;
typedef struct { uint8_t room,x,y,dir,stage,node,choice,actor; } CwPosition;
/* At 60 Hz a tile takes 8 ticks. A full walk cycle spans three tiles. */
enum { CW_STEP = 8, CW_GAIT = 24, CW_CROSS = 12, CW_FADE = 8 };
static struct {
    CwPack *pack;
    uint16_t *bg;
    uint32_t edition;
    CwPosition pos;
    int moving, gait, book, pending, failed_save;
    int crossing, held_dir;
    CwDoor door;
} cw;
static const int cw_dx[] = {0,0,1,-1}, cw_dy[] = {1,-1,0,0};

static const char *cw_lang(const char *pt, const char *en) {
    return g_prefs.language == LANG_PT ? pt : en;
}
static const char *cw_string(const uint8_t *ref) {
    unsigned off = c3_rd16(ref);
    return off < sizeof(cw.pack->strings) ? cw.pack->strings + off : "";
}
static const char *cw_label(CwLabel *s) {
    return cw_string(g_prefs.language == LANG_PT ? s->pt : s->en);
}
static CwMap *cw_map(void) { return &cw.pack->maps[cw.pos.room]; }
static void cw_close(void) {
    free(cw.pack);
    free(cw.bg);
    memset(&cw, 0, sizeof(cw));
}
static int cw_floor(int room, int x, int y) {
    return (unsigned)room < 5 && (unsigned)x < 25 && (unsigned)y < 18 &&
           cw.pack->maps[room].floor[y][x];
}
static int cw_read_room(int room) {
    FILE *f = fopen(CW_PACK, "rb");
    if (!f) return 0;
    long offset = 12 + sizeof(CwPack) + (room ? 240000 + (room-1)*153600 : 0);
    size_t size = room ? 153600 : 240000;
    int ok = !fseek(f, offset, SEEK_SET) && fread(cw.bg, 1, size, f) == size &&
             c3_crc32((uint8_t *)cw.bg, size) == c3_rd32(cw.pack->maps[room].crc);
    fclose(f);
    return ok;
}

/* The edition binds numeric conversation IDs to their own script. */
typedef struct { uint32_t edition; CwPosition pos; uint32_t crc; } CwSave;
static int cw_save(void) {
    CwSave s = {cw.edition, cw.pos, 0};
    s.crc = c3_crc32((uint8_t *)&s, sizeof(s)-4);
    FILE *f = fopen(CW_SAVE ".tmp", "wb");
    int ok = f && fwrite(&s, sizeof(s), 1, f) == 1 && !fflush(f) && !fsync(fileno(f));
    if (f && fclose(f)) ok = 0;
    if (ok && !rename(CW_SAVE ".tmp", CW_SAVE)) return 1;
    remove(CW_SAVE ".tmp");
    show_toast(cw_lang("Não foi possível salvar no cartão", "Could not save to card"));
    return 0;
}
static void cw_restore(void) {
    cw.pos = (CwPosition){0,12,12,1,0,0,0,0};
    FILE *f = fopen(CW_SAVE, "rb");
    if (!f) return;
    CwSave s;
    int ok = fread(&s, sizeof(s), 1, f) == 1;
    fclose(f);
    if (!ok || s.edition != cw.edition || s.crc != c3_crc32((uint8_t *)&s, sizeof(s)-4)) return;
    CwPosition p = s.pos;
    if (cw_floor(p.room,p.x,p.y) && p.dir < 4 && p.stage < 4 && p.node < 64 &&
        p.choice < 2 && p.actor < 16) cw.pos = p;
}
static void cw_unavailable(void) {
    cw_close();
    show_toast(cw_lang("Confira o pacote Curator World", "Check the Curator World pack"));
}
static void cw_open(void) {
    cw_close();
    res_release_large_slots();
    FILE *f = fopen(CW_PACK, "rb");
    uint8_t hdr[12];
    cw.pack = malloc(sizeof(CwPack));
    cw.bg = malloc(240000);
    int ok = cw.pack && cw.bg && f && fread(hdr, 1, 12, f) == 12 &&
             !memcmp(hdr,"CW01",4) && c3_rd32(hdr+4) == sizeof(CwPack) &&
             fread(cw.pack, sizeof(CwPack), 1, f) == 1 &&
             c3_crc32((uint8_t *)cw.pack, sizeof(CwPack)) == c3_rd32(hdr+8);
    if (f) fclose(f);
    if (!ok) { cw_unavailable(); return; }
    cw.pack->strings[sizeof(cw.pack->strings)-1] = 0;
    /* Atlas and room art can change without invalidating saves. */
    cw.edition = c3_crc32((uint8_t *)cw.pack->nodes, sizeof(cw.pack->nodes));
    cw_restore();
    if (!cw_read_room(cw.pos.room)) { cw_unavailable(); return; }
    nav_push(SCR_WORLD, 0);
    curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
}

static CwDoor *cw_door(int x, int y) {
    for (int i=0; i<4; i++) {
        CwDoor *d = &cw_map()->doors[i];
        if (d->x && d->y == y && (d->x == x || (cw.pos.room && x == d->x-1))) return d;
    }
    return NULL;
}
static void cw_enter(const CwDoor *d) {
    cw.door = *d;
    cw.crossing = 2*CW_CROSS;
    cw.held_dir = cw.pos.dir+1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void cw_cross(void) {
    /* Display a fully dark frame before touching the SD. */
    if (--cw.crossing != CW_CROSS-1) return;
    const CwDoor *d = &cw.door;
    if (!cw_floor(d->room, d->tx, d->ty) || !cw_read_room(d->room)) {
        nav_pop();
        cw_unavailable();
        return;
    }
    cw.pos.room = d->room;
    cw.pos.x = d->tx;
    cw.pos.y = d->ty;
    /* Face away from the matching door, including the side of the newsstand. */
    cw.pos.dir = d->room ? 1 : 0;
    for (int i=0; i<4; i++) {
        if (cw_door(d->tx-cw_dx[i], d->ty-cw_dy[i])) {
            cw.pos.dir = i;
            break;
        }
    }
    cw_save();
}
static CwSpot *cw_near(void) {
    CwSpot *near = NULL;
    for (int i=0; i<6; i++) {
        CwSpot *s = &cw_map()->spots[i];
        int dx = s->x-cw.pos.x, dy = s->y-cw.pos.y;
        if (!s->x) continue;
        if (s->sprite && dx==2*cw_dx[cw.pos.dir] && dy==2*cw_dy[cw.pos.dir] &&
            cw_floor(cw.pos.room,cw.pos.x+dx/2,cw.pos.y+dy/2)) near = s;
        if (abs(dx)+abs(dy)!=1) continue;
        if (dx == cw_dx[cw.pos.dir] && dy == cw_dy[cw.pos.dir]) return s;
        near = s;
    }
    return near;
}
static void cw_answer(void) {
    CwChoice *c = &cw.pack->nodes[cw.pos.node].choice[cw.pos.choice];
    if (c->action >= 4) {
        if (c->dest >= 4) return;
        int gi = cdb3_find_id(cw_string(cw.pack->games[c->dest]));
        if (gi < 0 || gi >= gm_count()) {
            show_toast(cw_lang("Fita ausente no catálogo", "Game missing from catalog"));
            return;
        }
        if (!cw_save()) return;
        if (c->action == 4) act_open_details_tab(gi, 0);
        else attempt_launch_game(gi);
        return;
    }
    if (c->dest >= 64) return;
    cw.pos.node = c->dest;
    cw.pos.choice = 0;
    if (c->action) {
        cw.pos.stage = c->action;
        cw_save();
    }
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static int cw_direction(void) {
    return input_is_pressed(FROG_BTN_DOWN) ? 0 : input_is_pressed(FROG_BTN_UP) ? 1 :
           input_is_pressed(FROG_BTN_RIGHT) ? 2 : input_is_pressed(FROG_BTN_LEFT) ? 3 : -1;
}
static void cw_input(void) {
    /* Carry the gait across tile boundaries and turns, even while the camera scrolls. */
    cw.gait = (cw.moving || cw.crossing) ? (cw.gait+1)%CW_GAIT : 0;
    int dir = cw_direction();
    if (cw.held_dir != dir+1) cw.held_dir = 0;
    if (cw.crossing) { cw_cross(); return; }
    int a = btn_confirm_pressed(), b = btn_back_pressed();
    int y = input_was_pressed(FROG_BTN_Y) || input_was_pressed(FROG_BTN_START);
    if (cw.moving) {
        if (a || b || y) cw.pending = a ? 1 : b ? 2 : 3;
        if (--cw.moving) return;
        a = cw.pending == 1; b = cw.pending == 2; y = cw.pending == 3;
        cw.pending = 0;
    }
    if (cw.book) {
        if (b || y) { cw.book = 0; cw.failed_save = 0; }
        else if (a) {
            if (cw.failed_save || cw_save()) { nav_pop(); cw_close(); }
            else cw.failed_save = 1;
        }
        return;
    }
    if (cw.pos.node) {
        CwNode *n = &cw.pack->nodes[cw.pos.node];
        if (b) {
            cw.pos.node = cw.pos.choice = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (a) cw_answer();
        else if (*cw_label(&n->choice[1].label) &&
                 (input_was_pressed(FROG_BTN_UP) || input_was_pressed(FROG_BTN_DOWN))) {
            cw.pos.choice ^= 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        return;
    }
    if (b || y) { cw.book = 1; return; }
    if (a) {
        CwSpot *s = cw_near();
        if (s) {
            cw.pos.actor = s->sprite;
            uint8_t node = s->node[cw.pos.stage];
            cw.pos.node = node < 64 ? node : 0;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        } else {
            CwDoor *d = cw_door(cw.pos.x + cw_dx[cw.pos.dir], cw.pos.y + cw_dy[cw.pos.dir]);
            if (d) cw_enter(d);
        }
        return;
    }
    if (dir < 0 || cw.held_dir) return;
    cw.pos.dir = dir;
    int tx = cw.pos.x + cw_dx[dir], ty = cw.pos.y + cw_dy[dir];
    CwDoor *d = cw_door(tx, ty);
    if (d) { cw_enter(d); return; }
    if (!cw_floor(cw.pos.room,tx,ty)) return;
    cw.pos.x = tx;
    cw.pos.y = ty;
    cw.moving = CW_STEP;
}


/* Feet are anchored at the bottom of a 16px cell. Mirror the side walk. */
static void cw_portrait(int frame, int x, int y) {
    if (frame < 12 || frame > 15) return;
    for (int j=0; j<48; j++) {
        for (int i=0; i<48; i++) {
            uint16_t c = cw.pack->portraits[frame-12][j][i];
            if (c) fill_rect(g_fb,x+i*2,y+j*2,2,2,c);
        }
    }
}
static void cw_character(int frame, int x, int y, int flip) {
    x *= 2; y *= 2;
    if ((unsigned)frame >= 16 || x < -32 || x >= C_W+32 || y < 0 || y >= C_H+80) return;
    /* The counter lip masks Dito's apron. */
    int clerk = frame == 13 && cw.pos.room == 2;
    if (clerk) { x -= 20; y = 201; }
    if (!clerk) for (int j=-3; j<=3; j++) {
        int r = 20-j*j;
        for (int i=-r; i<r; i++) {
            if ((unsigned)(x+i)>=C_W || (unsigned)(y+j-1)>=C_H) continue;
            uint16_t *p = &g_fb[(y+j-1)*C_W+x+i];
            *p = blend565(RGB565(46,19,36),*p,125);
        }
    }
    for (int j=0; j<80; j++) {
        /* A one-pixel rise at mid-stride. The contact shadow stays on the floor. */
        int rise = frame < 12 && !(frame & 1) && (cw.moving || cw.crossing) && !g_prefs.reduce_motion;
        int py = y+j-80-rise;
        if ((unsigned)py >= C_H || (clerk && py >= 175)) continue;
        for (int i=0; i<64; i++) {
            int px = x+i-32;
            uint16_t c = cw.pack->atlas[frame][j][flip ? 63-i : i];
            if (c && (unsigned)px < C_W) g_fb[py*C_W+px] = c;
        }
    }
}
static void cw_panel(const CuratorPalette *P, int x, int y, int w, int h) {
    /* Stepped corners and an inset keyline, like a cartridge text window. */
    fill_rect(g_fb,x+4,y,w-8,h,P->canvas);
    fill_rect(g_fb,x,y+4,w,h-8,P->canvas);
    fill_rect(g_fb,x+5,y+2,w-10,h-4,P->text);
    fill_rect(g_fb,x+2,y+5,w-4,h-10,P->text);
    fill_rect(g_fb,x+6,y+4,w-12,h-8,P->surface);
    fill_rect(g_fb,x+4,y+6,w-8,h-12,P->surface);
}
static void cw_dialogue(const CuratorPalette *P) {
    CwNode *n = &cw.pack->nodes[cw.pos.node];
    int opts = *cw_label(&n->choice[0].label) ? (*cw_label(&n->choice[1].label) ? 2 : 1) : 0;
    int face = cw.pos.actor != 0, x = face ? 126 : 34;
    int option = typo_spec(TYPE_ACTION).line_h + 6;
    int text_height = draw_role_wrapped_clean(g_fb,0,-4000,604-x,5,cw_label(&n->text),0,TYPE_BODY,0,0);
    int height = 54 + text_height;
    if (height < 106 && face) height = 106;
    int total = height + option*opts + 38;
    /* Keep the square and living room in view during conversations. */
    int top = face && cw.pos.actor != 13 && cw.pos.y >= 9;
    int y = top ? 8 : 472 - total;
    int bottom = y + total;
    cw_panel(P,14,y,612,total);
    if (face) cw_portrait(cw.pos.actor,24,y+10);
    draw_role_text(g_fb,x,y+14,604-x,cw_label(&n->speaker),P->accent,TYPE_ACTION);
    draw_role_wrapped_clean(g_fb,x,y+44,604-x,5,cw_label(&n->text),P->text,TYPE_BODY,y,bottom);
    for (int i=0; i<opts; i++) {
        int cy = y+height+i*option;
        if (cw.pos.choice == i) {
            fill_rect(g_fb,x,cy,604-x,option,P->raised);
            for (int j=0;j<6;j++) fill_rect(g_fb,x+8+j*2,cy+option/2-6+j,2,12-2*j,P->focus);
        }
        draw_role_text(g_fb,x+28,cy+3,574-x,cw_label(&n->choice[i].label),
                       cw.pos.choice == i ? P->focus : P->text, TYPE_ACTION);
    }
    int fx = draw_action_hint(g_fb,P,x,bottom-32,glyph_confirm(),opts ? cw_lang("Escolher","Choose") : cw_lang("Fechar","Close"));
    if (opts) draw_action_hint(g_fb,P,fx,bottom-32,glyph_back(),cw_lang("Sair da conversa","End chat"));
}
static void cw_book(const CuratorPalette *P) {
    const char *hint[] = {
        cw_lang("A vó Lia quer lembrar de uma corrida. Entre na locadora do meio da praça e pergunte ao Dito.",
                "Lia remembers a race. Ask Dito at the video store in the middle of the square."),
        cw_lang("Leve Top Gear e a ficha até a casa da vó Lia, à esquerda da locadora. Escute a história dela.",
                "Take Top Gear and the slip to Lia’s house, left of the store. Listen to her story."),
        cw_lang("A ficha da vó Lia ficou na vitrine da locadora. Passe por lá pra ver quem mais assinou.",
                "Lia’s slip is in the store window. See who else signed it."),
        cw_lang("A ficha da vó Lia ficou no mural do seu quarto, na casa à direita da locadora.",
                "Lia’s slip is on your bedroom board in the house to the right of the store.")
    };
    cw_panel(P,46,94,548,292);
    draw_role_text(g_fb,72,120,500,cw.pos.stage<2 ? cw_lang("Sábado de manhã","Saturday morning") :
                   cw_lang("Sábado à tarde","Saturday afternoon"),P->accent,TYPE_ACTION);
    draw_role_text(g_fb,72,155,500,cw_label(&cw_map()->name),P->text,TYPE_ACTION);
    draw_role_wrapped_clean(g_fb,72,199,492,5,hint[cw.pos.stage],P->text,TYPE_BODY,100,335);
    int fx = draw_action_hint(g_fb,P,72,342,glyph_back(),cw_lang("Voltar","Back"));
    draw_action_hint(g_fb,P,fx,342,glyph_confirm(),cw.failed_save ?
                     cw_lang("Sair sem salvar","Exit without saving") : cw_lang("Salvar e sair","Save and exit"));
}
/* Scale packed channels separately, without another full-screen buffer. */
static void cw_dim(int light) {
    if (light >= CW_FADE) return;
    for (int i=0; i<C_W*C_H; i++) {
        unsigned c = g_fb[i];
        g_fb[i] = ((((c & 0xf81f)*light)/CW_FADE) & 0xf81f) |
                  ((((c & 0x07e0)*light)/CW_FADE) & 0x07e0);
    }
}
static void cw_draw(const CuratorPalette *P) {
    if (!cw.pack) return;
    int dir = cw.pos.dir, step = g_prefs.reduce_motion ? 0 : cw.moving;
    int remaining = 16*step/CW_STEP;
    int px = cw.pos.x*16+8 - cw_dx[dir]*remaining;
    int py = cw.pos.y*16+15 - cw_dy[dir]*remaining;
    int light = abs(cw.crossing-CW_CROSS);
    if (!light) { memset(g_fb,0,sizeof(g_fb)); return; }
    int ox = cw.pos.room ? 0 : px-160, oy = cw.pos.room ? 0 : py-166;
    ox = ox < 0 ? 0 : ox > 80 ? 80 : ox;
    oy = oy < 0 ? 0 : oy > 60 ? 60 : oy;
    /* The camera rests while the player walks through the doorway. */
    if (cw.crossing && !g_prefs.reduce_motion) {
        int advance = CW_CROSS-light;
        int shift = cw.crossing > CW_CROSS ? advance : -advance;
        px += cw_dx[dir]*shift;
        py += cw_dy[dir]*shift;
        if (cw.pos.room) px += (160-px)*advance/CW_CROSS;
    }
    int stride = cw.pos.room ? 320 : 400;
    for (int y=0; y<240; y++) {
        uint16_t *dst = &g_fb[y*2*C_W], *src = cw.bg + (y+oy)*stride + ox;
        for (int x=0; x<320; x++) dst[2*x] = dst[2*x+1] = src[x];
        memcpy(dst+C_W, dst, C_W*sizeof(uint16_t));
    }
    if ((!cw.pos.room && cw.pos.stage==2) || (cw.pos.room==3 && cw.pos.stage==3)) {
        int x = ((cw.pos.room ? 238 : 233)-ox)*2, y = ((cw.pos.room ? 44 : 106)-oy)*2;
        fill_rect(g_fb,x-2,y-2,26,32,RGB565(92,49,34));
        fill_rect(g_fb,x,y,22,28,RGB565(255,240,189));
        fill_rect(g_fb,x+8,y-2,6,6,RGB565(242,65,49));
        for (int j=0;j<3;j++) fill_rect(g_fb,x+4,y+9+j*5,14-2*j,2,RGB565(83,74,100));
    }
    for (int pass=0; pass<2; pass++) {
        for (int i=0; i<6; i++) {
            CwSpot *s = &cw_map()->spots[i];
            int feet = s->y*16+15;
            if (s->sprite && (feet>py)==pass)
                cw_character(s->sprite,s->x*16+8-ox,feet-oy,0);
        }
        if (!pass) {
            int pose = 0;
            if (!g_prefs.reduce_motion && (cw.moving || cw.crossing)) {
                /* Heel strike, passing pose, opposite heel strike, passing pose. */
                pose = cw.gait < 7 ? 1 : cw.gait < 12 ? 2 : cw.gait < 19 ? 3 : 0;
            }
            int frame = (dir>1 ? 2 : dir)*4 + pose;
            cw_character(frame,px-ox,py-oy,dir==3);
        }
    }
    if (cw.crossing) { cw_dim(light); return; }
    /* Keep the room exit visible even on dark palettes. */
    if (cw.pos.room && !cw.pos.node && !cw.book) {
        for (int j=0; j<6; j++) {
            fill_rect(g_fb,308+2*j,450+2*j,26-4*j,8,P->canvas);
        }
        for (int j=0; j<5; j++) fill_rect(g_fb,311+2*j,452+2*j,20-4*j,2,P->focus);
    }
    if (cw.book) { cw_book(P); return; }
    if (cw.pos.node) { cw_dialogue(P); return; }
    CwSpot *spot = cw_near();
    CwDoor *door = cw_door(cw.pos.x+cw_dx[dir],cw.pos.y+cw_dy[dir]);
    const char *label = cw_lang("Caderno","Notebook");
    if (spot) label = cw_label(&spot->name);
    else if (door && door->room < 5) label = cw_label(&cw.pack->maps[door->room].name);
    int w = typo_measure(TYPE_META,label)+56;
    int y = py-oy > 198 && px-ox < w/2+22 ? 12 : 426;
    cw_panel(P,12,y,w,42);
    draw_action_hint(g_fb,P,25,y+11,spot || door ? glyph_confirm() : "Y",label);
}
