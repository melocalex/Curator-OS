/* Smarter NPC Intelligence & Expressive 16-bit World Reactions for Curator World CW05:
 * - Weather-aware AI (hurry in rain, shade pauses in 39C B-R-O BRO midday heat)
 * - Social NPC-to-NPC sidewalk conversations (pause, face each other, floating '...' bubbles!)
 * - Player proximity awareness (turn to look as you walk/bike past + contextual reaction bubbles)
 * - Live Random Quest '!' markers, music notes on Sanfoneiro, & Sunday Pirate Stall beacon!
 * Zero heap allocations, MIPS32r2 safe. */

static void cw_ai_step_social(void) {
    CwMap *m = cw_map();
    if (!m || cw.book || cw.active_node || cw.crossing || cw.card || cw.bus_menu || cw.bus_ride || cw.pirate_menu || cw.school_menu) return;

    int rain = cw_rain(m);
    int heat = cw_heat_level(m);

    for (int i = 0; i < CW_SPOTS; i++) {
        CwSpot *s = &m->spots[i];
        CwNpcState *n = &cw.npc[i];
        if (!s->sprite_base || !cw_spot_active_now(s)) continue;

        /* 1. Weather-adapted walking pace: hurry during tropical rain, relaxed in 39C heat! */
        int base_step = cw.pack->npc_frames[s->pace < 3 ? s->pace : 0];
        if (n->step>0) continue;
        if (rain) n->step_max = base_step > 6 ? (base_step * 2) / 3 : base_step;
        else if (heat >= 2) n->step_max = base_step + 4;
        else n->step_max = base_step;



        /* 2. Player proximity awareness: nearby paused/idle NPCs turn to look at you! */
        int pdx = cw.pos.x - n->x, pdy = cw.pos.y - n->y;
        int pdist = abs(pdx) + abs(pdy);
        if (pdist >= 1 && pdist <= 2 && (n->wait > 0 || !s->patrol_len)) {
            if (abs(pdx) >= abs(pdy)) n->dir = pdx > 0 ? 2 : 3;
            else n->dir = pdy > 0 ? 0 : 1;
            continue;
        }

        /* 3. Autonomous NPC-to-NPC sidewalk conversations! */
        if (s->patrol_len >= 2 && n->wait == 0 && ((cw.anim_frame + i * 19) & 31) == 0) {
            for (int j = i + 1; j < CW_SPOTS; j++) {
                CwSpot *o = &m->spots[j];
                CwNpcState *on = &cw.npc[j];
                if (!o->sprite_base || !cw_spot_active_now(o) || on->step > 0) continue;
                int dx = on->x - n->x, dy = on->y - n->y;
                if (abs(dx) + abs(dy) <= 2) {
                    cw_spread(s->identity,o->identity);
                    cw_spread(o->identity,s->identity);
                    n->wait = 54;
                    on->wait = 54;
                    if (abs(dx) >= abs(dy)) { n->dir = dx >= 0 ? 2 : 3; on->dir = dx >= 0 ? 3 : 2; }
                    else { n->dir = dy >= 0 ? 0 : 1; on->dir = dy >= 0 ? 1 : 0; }
                    break;
                }
            }
        }
    }
}

/* Draw tiny crisp 16-bit SNES pixel reaction bubbles above NPC heads!
 * kind: 1=Quest '!', 2=Chat '...', 3=Music 'note', 4=Heat sweat, 5=Rain drop, 6=Pirate R$5 */
static void cw_ai_draw_bubble(int cx, int top_y, int kind) {
    int bx = cx - 7, by = top_y - 16;
    if (bx < 2 || bx > C_W - 18 || by < 2 || by > C_H - 18) return;
    int bob = ((cw.anim_frame / 10) & 1);
    by -= bob;

    uint16_t border = RGB565(34, 24, 42);
    uint16_t bg     = (kind == 1 || kind == 6) ? RGB565(255, 224, 92) : RGB565(248, 246, 236);
    fill_rect(g_fb, bx + 1, by, 13, 12, border);
    fill_rect(g_fb, bx, by + 1, 15, 10, border);
    fill_rect(g_fb, bx + 1, by + 1, 13, 10, bg);
    /* Little tail triangle pointing down to head */
    fill_rect(g_fb, cx - 1, by + 12, 3, 2, border);
    fill_rect(g_fb, cx, by + 11, 1, 2, bg);

    if (kind == 1) {
        /* Bold quest '!' */
        uint16_t ink = RGB565(184, 34, 34);
        fill_rect(g_fb, cx - 1, by + 2, 2, 5, ink);
        fill_rect(g_fb, cx - 1, by + 8, 2, 2, ink);
    } else if (kind == 2) {
        /* Animated '...' chat dots */
        int step = (cw.anim_frame / 12) % 3;
        for (int k = 0; k < 3; k++) {
            uint16_t dc = (k == step) ? RGB565(48, 122, 214) : RGB565(88, 92, 108);
            fill_rect(g_fb, bx + 3 + k * 4, by + 5, 2, 2, dc);
        }
    } else if (kind == 3) {
        /* Musical note for Sanfoneiro! */
        uint16_t mc = RGB565(168, 56, 178);
        fill_rect(g_fb, cx + 1, by + 2, 2, 6, mc);
        fill_rect(g_fb, cx + 2, by + 2, 3, 2, mc);
        fill_rect(g_fb, cx - 2, by + 7, 4, 3, mc);
    } else if (kind == 4) {
        /* Midday 40C heat drop */
        uint16_t hc = RGB565(238, 106, 46);
        fill_rect(g_fb, cx, by + 2, 1, 2, hc);
        fill_rect(g_fb, cx - 1, by + 4, 3, 4, hc);
        fill_rect(g_fb, cx, by + 8, 1, 1, hc);
    } else if (kind == 5) {
        /* Rain droplet */
        uint16_t rc = RGB565(46, 148, 224);
        fill_rect(g_fb, cx, by + 2, 1, 2, rc);
        fill_rect(g_fb, cx - 1, by + 4, 3, 4, rc);
    } else if (kind == 6) {
        /* Pirate Market cartridge / '$' beacon */
        uint16_t pc = RGB565(26, 98, 52);
        fill_rect(g_fb, cx - 2, by + 2, 5, 2, pc);
        fill_rect(g_fb, cx - 2, by + 5, 5, 2, pc);
        fill_rect(g_fb, cx - 2, by + 8, 5, 2, pc);
        fill_rect(g_fb, cx, by + 1, 1, 10, pc);
    }
}

static void cw_ai_draw_world_bubbles(const CwMap *m, int ox, int oy) {
    if (!m || cw.book || cw.active_node || cw.card || cw.bus_menu || cw.bus_ride || cw.pirate_menu || cw.school_menu) return;
    int rq_room = cw_rq_active_room();
    int rain = cw_rain(m);
    int heat = cw_heat_level(m);
    int sunday = ((cw.day + cw.pack->start_day) % 7u) == 6u;

    for (int i = 0; i < CW_SPOTS; i++) {
        const CwSpot *s = &m->spots[i];
        if (!s->sprite_base || !cw_spot_active_now(s)) continue;
        const CwNpcState *n = &cw.npc[i];
        int sx = n->x * 32 + 16 - ox;
        int sy = n->y * 32 + 30 - oy;
        if (sx < -16 || sx >= C_W + 16 || sy < 48 || sy >= C_H + 40) continue;

        int kind = 0;
        /* Priority 1: Active Random Quest target room marker! */
        int cid=cw.pack->cases[cw.pos.room].id;
        if (cid && cid<=CW_CASES && cw.pack->cases[cw.pos.room].witness==i &&
            (cw.districts.stage[cid-1]==0 || cw.districts.stage[cid-1]==2)) kind=1;
        if (!kind && cw.life.people[s->identity].source && cw_now()-cw.life.news_time<1440) kind=2;
        if (cw.pos.room == rq_room && i == 0) {
            kind = 1;
        }
        /* Priority 2: Sunday Pirate Game Vendor beacon in front of Market! */
        if (!kind && cw.pos.room == 5 && sunday && s->x == 16 && s->y == 19) {
            kind = 6;
        }
        /* Priority 3: Live Concert musicians & Mestre Sanfoneiro musical notes! */
        if (!kind && ((cw.pos.room == 80 && s->x == 25 && s->y == 20) || cw.pos.room == 88 || cw.pos.room == 89)) {
            kind = 3;
        }
        /* Priority 4: Sidewalk NPC-to-NPC chat bubble when two NPCs pause near each other */
        if (!kind && n->step == 0 && n->wait > 20 && s->patrol_len >= 2) {
            for (int j = 0; j < CW_SPOTS; j++) {
                if (j == i || !m->spots[j].sprite_base || !cw_spot_active_now(&m->spots[j])) continue;
                if (abs(cw.npc[j].x - n->x) + abs(cw.npc[j].y - n->y) <= 2) { kind = 2; break; }
            }
        }
        /* Priority 5: Subtle weather bubble (periodic so screen stays clean!) */
        if (!kind && !m->indoor && ((cw.anim_frame / 90 + i) & 7) == 0) {
            if (rain) kind = 5;
            else if (heat >= 2) kind = 4;
        }
        if (kind) cw_ai_draw_bubble(sx, sy - 64, kind);
    }
}
