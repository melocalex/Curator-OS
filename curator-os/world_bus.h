/* 1996 Teresina City Bus Transit System (Linha 706 / 401):
 * Interactive stop selector + animated Teresina bus ride across city districts!
 * Zero heap allocations, MIPS32r2 safe. */

enum { CW_BUS_RIDE_FRAMES = 72 };

static void cw_bus_arrive(void) {
    if (!cw.pack || cw.bus_dest < 0 || cw.bus_dest >= cw.pack->bus_count) {
        cw.bus_ride = 0;
        return;
    }
    const CwBusStop *st = &cw.pack->bus[cw.bus_dest];
    int adv = st->mins ? st->mins : 10;
    cw.minute += adv;
    while (cw.minute >= 1440) { cw.minute -= 1440; cw.day++; }
    cw.tick = 0;
    cw.riding = 0;
    cw.active_node = cw.pos.node = cw.pos.choice = 0;
    int was_vis = cw_is_visited(st->room);
    if (cw_floor_static(st->room, st->tx, st->ty) && cw_read_room(st->room)) {
        cw.pos.room = st->room;
        cw.pos.x = st->tx;
        cw.pos.y = st->ty;
        cw.pos.dir = st->dir < 4 ? st->dir : 0;
        cw_dispatch_offers();
        cw_community_tick();
        cw_rq_on_visit(cw.pos.room, 0);
        cw_hist_on_enter_room(cw.pos.room, !was_vis);
        cw_check_achievements();
        cw_save();
        char msg[96];
        snprintf(msg, sizeof(msg), "%s: %s",
                 cw_lang("Desembarque", "Arrived at"),
                 cw_label((CwLabel *)&st->name));
        show_toast(msg);
    }
    cw.bus_ride = 0;
    cw.bus_menu = 0;
    curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
}

static void cw_bus_input(void) {
    if (cw.bus_ride > 0) {
        if (btn_confirm_pressed() && cw.bus_ride > 12) cw.bus_ride = 1;
        if (--cw.bus_ride == 0) cw_bus_arrive();
        return;
    }
    int count = cw.pack ? cw.pack->bus_count : 0;
    if (!count) { cw.bus_menu = 0; return; }
    if (input_was_pressed(FROG_BTN_UP)) {
        cw.bus_idx = (cw.bus_idx + count - 1) % count;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    }
    if (input_was_pressed(FROG_BTN_DOWN)) {
        cw.bus_idx = (cw.bus_idx + 1) % count;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    }
    if (btn_back_pressed()) {
        cw.bus_menu = 0;
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        return;
    }
    if (btn_confirm_pressed()) {
        const CwBusStop *st = &cw.pack->bus[cw.bus_idx];
        if (st->room == cw.pos.room) {
            show_toast(cw_lang("Você já está nesta parada!", "You are already at this stop!"));
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            return;
        }
        /* Evolution Badge Gates on Direct International Flights! (JP: 2+ Badges, USA: 6+ Badges) */
        if (st->line >= 250) {
            int need = (st->room >= 114) ? 6 : 2;
            if (cw_badge_count() < need) {
                char msg[108];
                snprintf(msg, sizeof(msg),
                         cw_lang("Voo bloqueado! Conquiste %d Insígnias jogando clássicos na aba 89-08!",
                                 "Flight locked! Earn %d Game Badges by playing classics in tab 89-08!"),
                         need);
                show_toast(msg);
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
                return;
            }
        }
        cw.bus_dest = cw.bus_idx;
        cw.bus_ride = g_prefs.reduce_motion ? 8 : CW_BUS_RIDE_FRAMES;
        cw.bus_menu = 0;
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    }
}

/* Draw the 1996 Teresina City Bus transit board (scrollable for up to 12 stops!) */
static void cw_bus_draw_menu(const CuratorPalette *P) {
    int count = cw.pack ? cw.pack->bus_count : 0;
    cw_panel(P, 48, 56, 544, 368);

    /* Route header banner (classic blue/gold 1996 Teresina transit bar) */
    fill_rect(g_fb, 62, 70, 516, 36, RGB565(24, 58, 108));
    fill_rect(g_fb, 62, 104, 516, 3, RGB565(250, 204, 72));
    draw_role_text(g_fb, 76, 77, 360,
                   cw_lang("Ônibus, Metrô & Voos (BR · JP · EUA)", "Bus, Metro & Flights (BR · JP · USA)"),
                   RGB565(255, 232, 118), TYPE_ACTION);
    char clk[32];
    snprintf(clk, sizeof(clk), "%s %02d:%02d", cw_weekday_short(), (cw.minute / 60) % 24, cw.minute % 60);
    draw_role_text(g_fb, 462, 79, 108, clk, RGB565(230, 240, 255), TYPE_META);

    char sub[72];
    snprintf(sub, sizeof(sub), cw_lang("Escolha o destino (%d/%d paradas):", "Choose destination (%d/%d stops):"),
             cw.bus_idx + 1, count);
    draw_role_text(g_fb, 68, 114, 504, sub, P->text2, TYPE_META);

    int vis_rows = 4;
    int top = cw.bus_idx - vis_rows + 1;
    if (top < 0) top = 0;
    if (count > vis_rows && top > count - vis_rows) top = count - vis_rows;

    for (int row = 0; row < vis_rows && top + row < count; row++) {
        int i = top + row;
        CwBusStop *st = &cw.pack->bus[i];
        int sel = (i == cw.bus_idx);
        int here = (st->room == cw.pos.room);
        int vis = cw_is_visited(st->room);
        int ry = 140 + row * 54;
        uint16_t bg = sel ? P->raised : RGB565(28, 34, 46);
        uint16_t border = sel ? P->focus : (here ? RGB565(104, 214, 152) : RGB565(56, 64, 82));
        fill_rect(g_fb, 66, ry, 498, 48, border);
        fill_rect(g_fb, 68, ry + 2, 494, 44, bg);

        /* Transit badge: AIR (International Flight BR/JP/US!), M1 (Metrô), 706/401/405 (City Bus) */
        int is_flight = (st->line >= 250);
        int is_metro = (!is_flight && st->line >= 200);
        unsigned lno = st->line < 100 ? (700u + st->line) : (300u + st->line);
        uint16_t badge_c = here ? RGB565(42, 118, 78) :
                           is_flight ? RGB565(18, 122, 146) :
                           is_metro ? RGB565(178, 42, 48) :
                           (lno == 401 ? RGB565(132, 74, 38) :
                            lno == 405 ? RGB565(34, 108, 92) : RGB565(32, 78, 144));
        fill_rect(g_fb, 76, ry + 9, 46, 30, badge_c);
        char lnum[12];
        if (is_flight) snprintf(lnum, sizeof(lnum), "VOO");
        else if (is_metro) snprintf(lnum, sizeof(lnum), "M1");
        else snprintf(lnum, sizeof(lnum), "%u", lno);
        draw_role_text(g_fb, is_flight ? 81 : is_metro ? 87 : 83, ry + 15, 38, lnum, RGB565(255, 232, 118), TYPE_META);

        /* Destination name & district description */
        draw_role_text(g_fb, 134, ry + 5, 300, cw_label(&st->name),
                       sel ? P->focus : P->text, TYPE_ACTION);
        draw_role_text(g_fb, 134, ry + 26, 316, cw_label(&st->desc), P->text2, TYPE_META);

        /* Travel time, Badge gate, or "Aqui / Here" badge */
        char tag[32];
        int flight_need = is_flight ? ((st->room >= 114) ? 6 : 2) : 0;
        if (here) snprintf(tag, sizeof(tag), "%s", cw_lang("Aqui", "Here"));
        else if (flight_need && cw_badge_count() < flight_need)
            snprintf(tag, sizeof(tag), cw_lang("%d+ Insíg.", "%d+ Badges"), flight_need);
        else snprintf(tag, sizeof(tag), "+%u min%s", (unsigned)st->mins, vis ? " · OK" : "");
        draw_role_text(g_fb, 456, ry + 15, 102, tag,
                       here ? P->positive : (flight_need && cw_badge_count() < flight_need) ? RGB565(242, 118, 96) :
                       (sel ? RGB565(255, 224, 92) : P->text2), TYPE_META);
    }

    /* Clean scrollbar when more than 4 stops exist */
    if (count > vis_rows) {
        int track_y = 140, track_h = 210;
        fill_rect(g_fb, 570, track_y, 5, track_h, RGB565(34, 40, 54));
        int thumb_h = (track_h * vis_rows) / count;
        int thumb_y = track_y + ((track_h - thumb_h) * top) / (count - vis_rows);
        fill_rect(g_fb, 570, thumb_y, 5, thumb_h, P->focus);
    }

    int fx = draw_action_hint(g_fb, P, 66, 374, "^v", cw_lang("Parada", "Stop"));
    fx = draw_action_hint(g_fb, P, fx, 374, glyph_confirm(), cw_lang("Embarcar", "Board bus"));
    draw_action_hint(g_fb, P, fx, 374, glyph_back(), cw_lang("Voltar", "Cancel"));
}

/* Draw the animated 1996 Teresina City Bus cruising across town! */
static void cw_bus_draw_ride(const CuratorPalette *P) {
    int total = g_prefs.reduce_motion ? 8 : CW_BUS_RIDE_FRAMES;
    int t = total - cw.bus_ride;
    int hr = (cw.minute / 60) % 24;
    int night = (hr >= 19 || hr < 6);
    int dusk = (hr >= 17 && hr < 19);

    /* Sky gradient (sunny Teresina blue, warm sunset, or deep starry night) */
    for (int y = 0; y < 270; y++) {
        int r, g, b;
        if (night) { r = 14 + y / 18; g = 18 + y / 14; b = 42 + y / 10; }
        else if (dusk) { r = 218 - y / 3; g = 114 + y / 6; b = 104 + y / 4; }
        else { r = 68 + y / 3; g = 146 + y / 4; b = 228; }
        if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
        fill_rect(g_fb, 0, y, C_W, 1, RGB565(r, g, b));
    }

    /* Distant scrolling Teresina skyline & palm/faveira trees */
    uint16_t hill_c = night ? RGB565(24, 34, 48) : dusk ? RGB565(98, 66, 84) : RGB565(92, 146, 98);
    uint16_t bldg_c = night ? RGB565(32, 40, 58) : dusk ? RGB565(126, 86, 86) : RGB565(198, 166, 134);
    uint16_t roof_c = night ? RGB565(46, 36, 46) : RGB565(184, 96, 62);
    fill_rect(g_fb, 0, 224, C_W, 48, hill_c);
    int scroll = t * 7;
    for (int i = -1; i < 10; i++) {
        int bx = i * 96 - (scroll % 96);
        int bh = 36 + ((i * 29) & 31);
        fill_rect(g_fb, bx, 250 - bh, 64, bh, bldg_c);
        fill_rect(g_fb, bx - 2, 246 - bh, 68, 6, roof_c);
        /* Lit windows at night */
        if (night) {
            fill_rect(g_fb, bx + 12, 256 - bh, 12, 10, RGB565(252, 214, 98));
            fill_rect(g_fb, bx + 38, 256 - bh, 12, 10, RGB565(252, 214, 98));
        }
        /* Tree between buildings */
        int tx = bx + 74;
        fill_rect(g_fb, tx + 6, 226, 6, 26, RGB565(92, 64, 44));
        fill_rect(g_fb, tx - 4, 206, 26, 24, night ? RGB565(28, 56, 42) : RGB565(72, 152, 74));
    }

    int is_flight = (cw.pack && cw.bus_dest >= 0 && cw.bus_dest < cw.pack->bus_count &&
                     cw.pack->bus[cw.bus_dest].line >= 250);
    int is_metro = (!is_flight && cw.pack && cw.bus_dest >= 0 && cw.bus_dest < cw.pack->bus_count &&
                    cw.pack->bus[cw.bus_dest].line >= 200);
    if (is_flight) {
        /* International Flight above fluffy Pacific/Atlantic clouds! */
        for (int y = 0; y < C_H; y++) {
            int r = 24 + y / 4, g = 86 + y / 4, b = 186 + y / 7;
            if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
            fill_rect(g_fb, 0, y, C_W, 1, RGB565(r, g, b));
        }
        int cscroll = t * 14;
        for (int i = -1; i < 9; i++) {
            int cx = i * 110 - (cscroll % 110);
            int cy = 280 + ((i * 29) & 47);
            fill_rect(g_fb, cx, cy, 88, 22, RGB565(242, 248, 255));
            fill_rect(g_fb, cx + 14, cy - 10, 56, 14, RGB565(250, 252, 255));
        }
        int px = 176 + (t < 14 ? (t - 14) * 14 : (t > total - 14 ? (t - (total - 14)) * 16 : 0));
        int py = 186 + (((t / 6) & 1) ? 2 : 0);
        /* 1996 Retro Jetliner (white fuselage, royal blue/gold stripe, swept wing & tail!) */
        fill_rect(g_fb, px, py + 12, 248, 42, RGB565(242, 246, 252));
        fill_rect(g_fb, px + 244, py + 20, 26, 28, RGB565(234, 240, 248));
        fill_rect(g_fb, px + 266, py + 28, 12, 16, RGB565(224, 232, 242));
        fill_rect(g_fb, px, py + 34, 262, 7, RGB565(26, 82, 164));
        fill_rect(g_fb, px, py + 41, 256, 4, RGB565(248, 202, 64));
        fill_rect(g_fb, px - 14, py - 24, 38, 44, RGB565(26, 82, 164));
        fill_rect(g_fb, px - 6, py - 18, 24, 10, RGB565(248, 202, 64));
        fill_rect(g_fb, px + 96, py + 48, 92, 18, RGB565(198, 208, 224));
        fill_rect(g_fb, px + 114, py + 62, 40, 12, RGB565(132, 146, 168));
        for (int w = 0; w < 10; w++)
            fill_rect(g_fb, px + 36 + w * 18, py + 22, 10, 8, RGB565(64, 118, 168));
        fill_rect(g_fb, px + 236, py + 18, 22, 12, RGB565(48, 86, 134));
    } else if (is_metro) {
        fill_rect(g_fb, 0, 268, C_W, 24, night ? RGB565(74, 72, 78) : RGB565(168, 162, 154));
        fill_rect(g_fb, 0, 292, C_W, 118, night ? RGB565(52, 48, 46) : RGB565(116, 102, 88));
        fill_rect(g_fb, 0, 410, C_W, 70, night ? RGB565(42, 46, 52) : RGB565(142, 136, 124));
        int rscroll = t * 22;
        for (int i = -1; i < 24; i++) {
            int dx = i * 32 - (rscroll % 32);
            fill_rect(g_fb, dx, 336, 12, 34, RGB565(74, 52, 38)); /* wooden sleepers */
        }
        fill_rect(g_fb, 0, 342, C_W, 4, RGB565(198, 206, 218)); /* upper steel rail */
        fill_rect(g_fb, 0, 362, C_W, 4, RGB565(186, 194, 206)); /* lower steel rail */
    } else {
        fill_rect(g_fb, 0, 268, C_W, 24, night ? RGB565(92, 86, 82) : RGB565(222, 196, 152));
        fill_rect(g_fb, 0, 290, C_W, 8, RGB565(146, 140, 132));
        fill_rect(g_fb, 0, 298, C_W, 114, RGB565(56, 60, 68));
        fill_rect(g_fb, 0, 412, C_W, 68, night ? RGB565(78, 74, 72) : RGB565(204, 180, 138));
        int rscroll = t * 18;
        for (int i = -1; i < 10; i++) {
            int dx = i * 96 - (rscroll % 96);
            fill_rect(g_fb, dx, 352, 48, 5, RGB565(232, 224, 206));
        }
    }

    /* 16-bit 1996 Teresina Metrô Train OR City Bus (flights already drew jetliner above!) */
    if (!is_flight) {
    int bx = 155 + (t < 12 ? (t - 12) * 14 : (t > total - 12 ? (t - (total - 12)) * 16 : 0));
    int bump = ((t / (is_metro ? 4 : 3)) & 1) * (is_metro ? 1 : 2);
    int by = 248 + bump;
    /* Ground shadow */
    cw_blend_rect(bx + 10, 350, is_metro ? 316 : 268, 16, RGB565(14, 16, 22), 135);
    /* Night headlight beam */
    if (night) {
        int hx = bx + (is_metro ? 334 : 286);
        for (int k = 0; k < 84; k++) {
            int spread = 6 + k / 4;
            cw_blend_rect(hx + k, by + 72 - spread / 2, 1, spread, RGB565(255, 238, 154), 95 - k);
        }
    }
    if (is_metro) {
        /* 1996 Metrô de Teresina diesel train car (classic yellow top, crimson stripe, royal blue hull!) */
        fill_rect(g_fb, bx, by + 6, 334, 92, RGB565(246, 206, 64));     /* yellow upper hull */
        fill_rect(g_fb, bx + 4, by, 324, 8, RGB565(202, 208, 218));     /* brushed steel roof */
        fill_rect(g_fb, bx, by + 56, 334, 42, RGB565(26, 72, 146));     /* deep blue lower hull */
        fill_rect(g_fb, bx, by + 50, 334, 8, RGB565(198, 42, 48));      /* iconic crimson stripe */
        fill_rect(g_fb, bx, by + 94, 334, 8, RGB565(44, 48, 56));       /* steel bogie skirt */
        for (int w = 0; w < 6; w++) {
            int wx = bx + 16 + w * 46;
            fill_rect(g_fb, wx, by + 16, 38, 28, RGB565(36, 52, 72));
            fill_rect(g_fb, wx + 2, by + 18, 34, 24, night ? RGB565(238, 212, 128) : RGB565(138, 198, 232));
            fill_rect(g_fb, wx + 2, by + 18, 34, 5, night ? RGB565(254, 236, 174) : RGB565(204, 236, 250));
        }
        fill_rect(g_fb, bx + 296, by + 16, 34, 32, RGB565(94, 160, 212)); /* cab windshield */
        fill_rect(g_fb, bx + 324, by + 72, 10, 12, RGB565(255, 244, 168)); /* bright train lamp */
        for (int b = 0; b < 4; b++) {
            int wx = bx + (b < 2 ? 36 + b * 36 : 232 + (b - 2) * 36);
            fill_rect(g_fb, wx, by + 90, 24, 20, RGB565(34, 38, 46));
            fill_rect(g_fb, wx + 5, by + 95, 14, 10, RGB565(154, 162, 176));
        }
    } else {
        /* Bus chassis */
        fill_rect(g_fb, bx, by + 6, 286, 94, RGB565(242, 236, 218));
        fill_rect(g_fb, bx + 4, by, 276, 8, RGB565(228, 222, 206));
        fill_rect(g_fb, bx, by + 56, 286, 44, RGB565(28, 78, 156));
        fill_rect(g_fb, bx, by + 52, 286, 7, RGB565(248, 198, 56));
        fill_rect(g_fb, bx, by + 94, 286, 8, RGB565(56, 62, 74));
        for (int w = 0; w < 5; w++) {
            int wx = bx + 16 + w * 46;
            fill_rect(g_fb, wx, by + 16, 38, 30, RGB565(42, 58, 78));
            fill_rect(g_fb, wx + 2, by + 18, 34, 26, night ? RGB565(234, 206, 124) : RGB565(138, 196, 228));
            fill_rect(g_fb, wx + 2, by + 18, 34, 6, night ? RGB565(252, 232, 168) : RGB565(196, 232, 248));
        }
        fill_rect(g_fb, bx + 250, by + 16, 32, 34, RGB565(92, 156, 206));
        fill_rect(g_fb, bx + 244, by + 6, 34, 9, RGB565(24, 30, 42));
        fill_rect(g_fb, bx + 248, by + 9, 26, 3, RGB565(252, 212, 76));
        fill_rect(g_fb, bx + 278, by + 74, 8, 10, RGB565(255, 244, 164));
        fill_rect(g_fb, bx, by + 76, 6, 10, RGB565(232, 62, 52));
        for (int w = 0; w < 2; w++) {
            int wx = bx + (w == 0 ? 52 : 210);
            fill_rect(g_fb, wx, by + 84, 34, 28, RGB565(28, 30, 36));
            fill_rect(g_fb, wx + 6, by + 90, 22, 16, RGB565(166, 174, 188));
            fill_rect(g_fb, wx + 13, by + 95, 8, 6, RGB565(78, 84, 96));
        }
    }
    }

    /* Bottom Transit Banner + Route Progress Bar */
    cw_panel(P, 68, 396, 504, 68);
    if (cw.pack && cw.bus_dest >= 0 && cw.bus_dest < cw.pack->bus_count) {
        CwBusStop *st = &cw.pack->bus[cw.bus_dest];
        char line[96];
        if (is_flight) {
            snprintf(line, sizeof(line), cw_lang("Voo Internacional · Rumo a %s...", "International Flight · Flying to %s..."),
                     cw_label(&st->name));
        } else if (is_metro) {
            snprintf(line, sizeof(line), cw_lang("Metrô de Teresina · Rumo a %s...", "Teresina Metro · Riding to %s..."),
                     cw_label(&st->name));
        } else {
            unsigned lno = st->line < 100 ? (700u + st->line) : (300u + st->line);
            snprintf(line, sizeof(line), cw_lang("Linha %u · Indo para %s...", "Line %u · Riding to %s..."),
                     lno, cw_label(&st->name));
        }
        draw_role_text(g_fb, 86, 408, 468, line, P->focus, TYPE_ACTION);
    }
    fill_rect(g_fb, 86, 438, 468, 10, RGB565(34, 40, 54));
    int prog = (464 * t) / (total > 0 ? total : 1);
    fill_rect(g_fb, 88, 440, prog, 6, RGB565(252, 206, 78));
}
