/* Virtual minutes, day/night LUT, radial lamps, wind/leaf/firefly/dust particles,
 * and 5-voice procedural music for Curator World CW05. Zero per-frame heap allocs. */
static int cw_fly_region(void);
static int cw_tick(void) {
    if (!cw.pack) return 0;
    cw.anim_frame++;
    if (!cw_land_work()) { nav_pop(); cw_unavailable(); return 1; }
    cw.slack_x -= cw.slack_x / 8 + (cw.slack_x > 0) - (cw.slack_x < 0);
    cw.slack_y -= cw.slack_y / 8 + (cw.slack_y > 0) - (cw.slack_y < 0);
    if (cw.fly.stage) return 1; /* the clock of the flight runs with the way flown */
    if (cw.book || cw.active_node || cw.crossing || cw.card) return 0;
    cw_notice();
    cw_tale_arrive();
    if (++cw.tick < cw.pack->ticks) return 0;
    cw.tick = 0;
    int raining=cw_rain(cw_map());
    if (++cw.minute==1440) { cw.minute=0; cw.day++; }
    cw_dispatch_offers();
    cw_community_tick();
    cw_tale_minute();
    if (!raining && cw_rain(cw_map())) cw.rain_events++;
    /* Live 1996 Teresina World Situations triggered cleanly on key clock milestones! */
    {
        int wd = (int)((cw.day + cw.pack->start_day) % 7u);
        if (wd < 5 && cw.minute == 7 * 60 + 30)
            show_toast(cw_lang("Trimmm! 07:30 · Hora da aula na Escola da Antonieta!", "Ring! 07:30 · School class starts on Antonieta!"));
        else if (wd == 5 && cw.minute == 19 * 60)
            show_toast(cw_lang("Sáb 19:00 · Noite da Pizza acesa na Praça do CSU!", "Sat 19:00 · Saturday Pizza Night live at CSU Square!"));
        else if (wd == 6 && cw.minute == 9 * 60)
            show_toast(cw_lang("Dom 09:00 · Beto abriu as Fitas Piratas na frente do Mercado!", "Sun 09:00 · Beto opened the Pirate Cart Stall at Market!"));
        else if (wd == 6 && cw.minute == 11 * 60)
            show_toast(cw_lang("Dom 11:00 · Churrasco na Casa do Tio começou!", "Sun 11:00 · Uncle's Sunday Barbecue just fired up!"));
        else if (wd == 6 && cw.minute == 18 * 60)
            show_toast(cw_lang("Dom 18:00 · Carrinho de Cachorro-Quente ligado na Praça!", "Sun 18:00 · Sunday Hotdog Cart sizzling on the Square!"));
        else if (cw.minute == 20 * 60)
            show_toast(cw_lang("20:00 · Show ao Vivo na Arena da Potycabana & Clube dos Diários!", "20:00 · Live Concert at Potycabana Arena & Clube dos Diários!"));
    }
    return 1;
}

/* Keys carry red, green, blue and lamp intensity in percent. Interpolate through midnight. */
static void cw_tint(int *out) {
    int i = 0;
    while (i < 7 && c3_rd16(cw.pack->keys[i + 1]) <= cw.minute) i++;
    const uint8_t *a = cw.pack->keys[i], *b = cw.pack->keys[(i + 1) % 8];
    int start = c3_rd16(a), end = i == 7 ? 1440 : c3_rd16(b);
    for (int k = 0; k < 4; k++)
        out[k] = a[k + 2] + (b[k + 2] - a[k + 2]) * (cw.minute - start) / (end > start ? end - start : 1);
}

/* One turn is 64 steps, the result runs from -127 to 127. */
static int cw_wave(int turn) {
    static const int8_t quarter[17] = {0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117, 122, 125, 126, 127};
    int t = turn & 31, v = quarter[t <= 16 ? t : 32 - t];
    return turn & 32 ? -v : v;
}

/* 0 when nothing moves, otherwise the strength of the wind in this room. */
static int cw_wind(const CwMap *m) {
    return g_prefs.reduce_motion || m->indoor ? 0 : m->effects & 3;
}

/* How far the top of a tall tree leans, in 1/256 px. Gusts cross the street from the west, eight pixels a
   frame, and reach the next street later. */
static int cw_breeze(const CwSection *s, int x, int seed) {
    int distance = cw.wind_delay[s->room];
    int t = cw.anim_frame + 720 - (distance == 255 ? 0 : 18 * distance) - (x >> 3);
    int p = t % 330, gust = p > 0 && p < 160 ? cw_wave(p / 5) : 0;
    return cw_wind(&s->map) * (cw_wave(t / 2 + seed * 11) * 2 + gust * 5 + (gust * cw_wave(t * 3 / 2 + seed * 7) >> 6));
}

/* Local hours, including intervals that wrap through midnight + 1998 Ocarina Weather Song override! */
static int cw_rain(const CwMap *map) {
    if (map->indoor) return 0;
    if (cw.hist.weather_override == 1) return 0;
    if (cw.hist.weather_override == 2) return 2;
    int h = cw.minute / 60, a = map->rain_start, b = map->rain_end;
    if (!(a < b ? h >= a && h < b : h >= a || h < b)) return 0;
    int strength=(map->effects >> 2) & 3;
    return strength && cw.day ? 1+(int)((cw.day*2654435761u)>>16)%3 : strength;
}

static void cw_shower(int strength, int wind, int ox, int oy) {
    unsigned tick = cw.anim_frame;
    int far_x = ox + cw.seam_x, far_y = oy + cw.seam_y;
    for (int i = 0; i < strength * 51; ++i) {
        unsigned seed = i * 2654435761u;
        int x = (int)((seed + tick * wind - (unsigned)far_x) % 704u) - 32;
        int y = (int)(((seed >> 8) + tick * (7 + i % 4) - (unsigned)far_y) % 544u) - 32;
        for (int j = 0; j < 5 + i % 5; j++) {
            int px = x + (j * wind >> 3), py = y + j;
            if ((unsigned)px >= C_W || (unsigned)py >= C_H) continue;
            if (cw_floor_under(px+ox,py+oy)&8) continue;
            uint16_t *p = g_fb + py*C_W + px;
            *p = blend565(*p, RGB565(198,224,242), 95 + j * 14);
        }
    }
    /* Subtle raindrop puddle ripples on open wet ground */
    for (int i = 0; i < strength * 6; ++i) {
        int phase = (int)((tick + i * 19) % 24);
        if (phase > 12) continue;
        unsigned h = (unsigned)((i + (tick / 24) * 13) * 1103515245u);
        int rx = (int)(h % (unsigned)(C_W - 24)) + 12;
        int ry = 180 + (int)((h >> 9) % (unsigned)(C_H - 200));
        int floor = cw_floor_under(rx + ox, ry + oy);
        if (!(floor & 8) && (floor & 3)) {
            int r = 2 + phase / 3;
            uint16_t col = RGB565(196, 224, 246);
            int a = 135 - phase * 9;
            if (rx - r >= 0 && rx + r < C_W) {
                g_fb[ry * C_W + rx - r] = blend565(g_fb[ry * C_W + rx - r], col, a);
                g_fb[ry * C_W + rx + r] = blend565(g_fb[ry * C_W + rx + r], col, a);
            }
            if (ry - 1 >= 0 && ry + 1 < C_H) {
                g_fb[(ry - 1) * C_W + rx] = blend565(g_fb[(ry - 1) * C_W + rx], col, a / 2);
                g_fb[(ry + 1) * C_W + rx] = blend565(g_fb[(ry + 1) * C_W + rx], col, a / 2);
            }
        }
    }
}

/* Ambient wind petals/leaves + translucent breeze wisps outdoors, fireflies at dusk/night,
 * and floating golden sunlit dust motes indoors. */
static void cw_draw_wind_and_particles(const CwMap *map, int ox, int oy) {
    if (g_prefs.reduce_motion) return;
    int tint[4];
    cw_tint(tint);
    int f = cw.anim_frame;

    if (map->indoor) {
        if ((map->effects & 64) || tint[3] >= 48) return;
        /* 16 warm sunlit dust motes lazily floating inside the window sunbeam */
        for (int i = 0; i < 16; i++) {
            unsigned h = (unsigned)(i * 2654435761u);
            int base_x = 90 + (int)(h % 220);
            int base_y = 70 + (int)((h >> 8) % 210);
            int x = base_x + ((f / 4 + i * 19) % 44) - 22;
            int y = base_y + ((f / 6 + i * 13) % 30) - 15;
            if ((unsigned)x >= C_W - 2 || (unsigned)y >= C_H - 2) continue;
            int pulse = ((f + i * 23) & 63);
            if (pulse > 50) continue;
            uint16_t col = RGB565(255, 238, 178);
            g_fb[y * C_W + x] = blend565(g_fb[y * C_W + x], col, 110);
            if (i & 1) g_fb[y * C_W + x + 1] = blend565(g_fb[y * C_W + x + 1], col, 72);
        }
        return;
    }

    int rain = cw_rain(map);
    int wind = map->effects & 3;
    int night = tint[3] >= 48;

    /* Real-time sparkling water shimmer over Rio Poty & Rio Parnaíba tiles (bit 128) */
    for (int k = 0; k < 9 && !rain; k++) {
        map = &cw.land[k].map;
        if (cw.land[k].room < 0 || !(map->effects & 128) || (k != CW_HERE && !cw_in_sight(k, ox, oy))) continue;
        int left = ox - cw_land_u(k), top = oy - cw_land_v(k);
        uint16_t glint = night ? RGB565(172, 212, 240) : RGB565(228, 248, 255);
        int drift_w = (f / 2);
        for (int i = 0; i < 34; i++) {
            unsigned h = (unsigned)(i * 2654435761u + 37u);
            int wide = map->cols * 32, tall = map->rows * 32;
            int wx = (int)((h % (unsigned)wide) + (unsigned)(drift_w * (1 + (i & 1)))) % wide;
            int wy = (int)((h >> 9) % (unsigned)tall);
            int sx = cw_px(wx, wy) - left, sy = cw_py(wx, wy) - top;
            if ((unsigned)sx >= C_W - 14 || (unsigned)sy >= C_H - 2) continue;
            int u = wx / 32, v = wy / 32;
            if (u >= CW_MAX_COLS || v >= CW_MAX_ROWS || map->floor[v][u]) continue;
            uint16_t cur = g_fb[sy * C_W + sx];
            int cr = cur >> 11, cg = (cur >> 5) & 63, cb = cur & 31;
            if (cb <= cr + 1 || cg < 14) continue; /* only shimmer on river-water pixels */
            int phase = (f / 3 + i * 7) & 31;
            if (phase > 20) continue;
            int len = 4 + (phase < 10 ? phase / 2 : (20 - phase) / 2);
            int alpha = night ? 85 : 135;
            for (int k = 0; k < len && sx + k < C_W; k++) {
                uint16_t *p = &g_fb[sy * C_W + sx + k];
                *p = blend565(*p, glint, (k == 0 || k == len - 1) ? alpha / 2 : alpha);
            }
        }
    }

    if (rain) {
        cw_shower(rain,wind,ox,oy);
        return;
    }
    /* Gentle drifting faveira blossoms in warm Teresina sun, and golden fireflies at dusk/night */
    static const int8_t arc[32] = {0,2,4,6,7,8,9,10,10,10,9,8,7,6,4,2,0,-2,-4,-6,-7,-8,-9,-10,-10,-10,-9,-8,-7,-6,-4,-2};
    static const int8_t flutter[16] = {0, 1, 2, 2, 1, 0, -1, -2, -2, -1, 0, 1, 1, 0, -1, -1};
    int gust = (f % 420) < 120;
    int drift = (f / 420) * 110 + ((f % 420) < 120 ? f % 420 : 110);
    int still = cw_map()->effects;
    if (night ? (still & 32) : (!wind || (still & 16))) return;
    int count = night ? 22 : (6 + wind * 2);
    for (int i = 0; i < count; i++) {
        unsigned h = (unsigned)(i * 1103515245u + 12345u);
        if (night) {
            /* Warm golden fireflies hovering lazily under the square trees */
            int wx = (int)(h % (unsigned)(C_W + 120)) - (ox + cw.seam_x) / 2;
            int wy = 190 + (int)((h >> 9) % 260) - (oy + cw.seam_y) / 2;
            int x = (wx + flutter[(f / 8 + i) & 15] * 4 + C_W * 16) % C_W;
            int y = (wy + flutter[(f / 6 + i * 3) & 15] * 3 + C_H * 32) % C_H;
            int glow = ((f + i * 17) & 63);
            if (glow > 38) continue;
            uint16_t c = RGB565(255, 236, 118);
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    int px = x + dx, py = y + dy;
                    if ((unsigned)px >= C_W || (unsigned)py >= C_H) continue;
                    int a = (dx == 0 && dy == 0) ? 230 : 90;
                    g_fb[py * C_W + px] = blend565(g_fb[py * C_W + px], c, a);
                }
            }
        } else {
            /* Soft warm golden faveira petals gently floating on the breeze */
            int speed = 1 + (i & 1) + (gust ? 1 : 0);
            int sx = ((int)(h % 800) + (f * speed) / 2 + drift * wind / 2) % (C_W + 64) - 32;
            int sy = ((int)((h >> 8) % 600) + (f * (1 + (i & 1))) / 3 + arc[(f / 6 + i * 2) & 31]) % (C_H + 32) - 16;
            if ((unsigned)sx >= C_W - 4 || (unsigned)sy >= C_H - 4) continue;
            uint16_t c = (i & 1) ? RGB565(252, 218, 96) : RGB565(244, 192, 82);
            g_fb[sy * C_W + sx] = blend565(g_fb[sy * C_W + sx], c, 195);
            g_fb[sy * C_W + sx + 1] = blend565(g_fb[sy * C_W + sx + 1], c, 175);
            g_fb[(sy + 1) * C_W + sx] = blend565(g_fb[(sy + 1) * C_W + sx], c, 150);
            g_fb[(sy + 1) * C_W + sx + 1] = blend565(g_fb[(sy + 1) * C_W + sx + 1], c, 120);
        }
    }
}

enum { CW_KEEP, CW_GLOW, CW_SHOW };
/* The pixels of a lit window that are in view, from place n of cw.glass on. Keep what is drawn there. Later let it glow through
   the table of its lamp where it is still the same, and through that of the night where something stands in front. Then show it. */
static int cw_pane(int step, int i, int n, uint16_t (*lamp)[64], uint16_t (*night)[3][64], uint8_t (*pool)[C_W / 4]) {
    const CwPane *w = cw.pane[i].at;
    for (int k = 0; k < c3_rd16(w->count); k++) {
        const uint8_t *s = w->strip[k];
        int a = cw.pane[i].x + s[1], b = a + s[2], y = cw.pane[i].y + s[0], end = y + s[3];
        if (a < 0) a = 0;
        if (b > C_W) b = C_W;
        if (a >= b) continue;
        for (y = y < 0 ? 0 : y; y < end && y < C_H && n + b - a <= CW_GLASS; y++) {
            uint16_t *p = g_fb + y * C_W + a, *q = cw.glass + n;
            if (step == CW_KEEP) memcpy(q, p, (b - a) * sizeof(*p));
            if (step == CW_SHOW) memcpy(p, q, (b - a) * sizeof(*p));
            for (int x = a; step == CW_GLOW && x < b; x++, p++, q++) {
                uint16_t (*t)[64] = *p == *q ? lamp : night[pool[y / 4][x / 4]];
                *q = t[0][*p >> 11] | t[1][(*p >> 5) & 63] | t[2][*p & 31];
            }
            n += b - a;
        }
    }
    return n;
}

/* Remember the lit windows of something that has just been drawn. They go on one by one from 18:00 to 19:30 and most go out
   from 22:30 to 01:00. */
static void cw_glaze(const CwSection *s, int owner, int ox, int oy) {
    int now = (cw.minute + 360) % 1440, bytes = c3_rd32(s->map.pn_bytes);
    if (now >= 720 || !bytes) return;
    const uint8_t *end = cw.file + c3_rd32(s->map.ov_off) + c3_rd32(s->map.ov_bytes);
    const CwPane *w = (const CwPane *)(end - bytes);
    for (; (const uint8_t *)w < end && w->owner <= owner; w = (const CwPane *)(w->strip + c3_rd16(w->count))) {
        int x = c3_rd16(w->x) - ox, y = c3_rd16(w->y) - oy, on = w->light >> 2 & 7, off = w->light >> 5;
        if (w->owner != owner || now < on * 90 / 7 || (off < 7 && now >= 270 + off * 25)) continue;
        if (x >= C_W || y >= C_H || x + w->w <= 0 || y + w->h <= 0 || cw.panes == CW_PANES) continue;
        cw.pane[cw.panes].at = w;
        cw.pane[cw.panes].x = x;
        cw.pane[cw.panes].y = y;
        cw.glazed = cw_pane(CW_KEEP, cw.panes++, cw.glazed, NULL, NULL, NULL);
    }
}

static void cw_light(int ox, int oy) {
    int tint[4];
    cw_tint(tint);
    int rain = cw_rain(cw_map());
    int heat = cw_heat_level(cw_map());
    tint[0] += heat * 4 - 6 * rain;
    tint[1] += heat - 4 * rain;
    tint[2] -= heat * 4 + 2 * rain;
    if (tint[0] == 100 && tint[1] == 100 && tint[2] == 100 && !tint[3]) return;
    int ambient = cw_map()->indoor ? 50 : 0;
    if (curator_active_palette()->is_hc && ambient < 60) ambient = 60;
    /* Lamps give the colours of the day back, with a warm cast. How much is kept in 32 steps for blocks of 4x4
       pixels; outdoors the pool lies on the slanted ground below the lamp. */
    static const uint8_t lit[3] = {112, 96, 64};
    uint8_t pool[C_H / 4][C_W / 4];
    memset(pool, 0, sizeof(pool));
    for (int i = 0; tint[3] && i < 9 * CW_LAMPS; i++) {
        int k = i / CW_LAMPS;
        const uint8_t *l = cw.land[k].map.lamps[i % CW_LAMPS];
        int radius = l[4], slant = !cw_map()->indoor;
        if (!radius || cw.land[k].room < 0) continue;
        /* The foot of a street lamp is far below its head, that of a door or lantern close. */
        int cx = c3_rd16(l) - ox + cw_land_u(k), cy = c3_rd16(l + 2) - oy + cw_land_v(k) + slant * (radius < 96 ? radius / 2 : 88);
        int wide = radius * 8 / 5, reach = radius * radius * (slant ? 33 : 23) / 16, share = (256 << 14) / reach;
        int x0 = (cx - wide) / 4, x1 = (cx + wide) / 4, y0 = (cy - wide) / 4, y1 = (cy + wide) / 4;
        for (int by = y0 < 0 ? 0 : y0; by <= y1 && by < C_H / 4; by++)
            for (int bx = x0 < 0 ? 0 : x0; bx <= x1 && bx < C_W / 4; bx++) {
                int x = bx * 4 + 2 - cx, y = by * 4 + 2 - cy;
                int u = slant ? x + y / 2 : x, v = slant ? (y - x / 8) * 4 / 3 : y, far = u * u + v * v;
                if (far >= reach) continue;
                int near = 256 - (far * share >> 14), sum = pool[by][bx] + (near * near >> 8) * tint[3] * 31 / 25600;
                pool[by][bx] = sum > 31 ? 31 : sum;
            }
    }
    /* Light from a window falls forward on the street, 40 pixels far, and gets wider and weaker. */
    for (int i = 0; i < cw.panes; i++) {
        const CwPane *w = cw.pane[i].at;
        int cx = cw.pane[i].x + w->w / 2, cy = cw.pane[i].y + w->foot;
        for (int by = cy < 0 ? 0 : cy / 4; w->foot && by < (cy + 44) / 4 && by < C_H / 4; by++)
            for (int bx = cx < w->w + 40 ? 0 : (cx - w->w - 40) / 4; bx < (cx + w->w) / 4 && bx < C_W / 4; bx++) {
                int x = bx * 4 + 2 - cx, down = by * 4 + 2 - cy - x / 8, side = w->w / 2 + down / 3 - abs(x + down / 2);
                if (down < 0 || down >= 40 || side <= 0) continue;
                int sum = pool[by][bx] + (side > 10 ? 10 : side) * (40 - down) / 40;
                pool[by][bx] = sum > 31 ? 31 : sum;
            }
    }
    uint16_t lut[32][3][64];
    for (int s = 0; s < (tint[3] ? 32 : 1); s++)
        for (int k = 0; k < 3; k++) {
            int gain = tint[k] + (lit[k] - tint[k]) * s / 31;
            gain = ambient + (100 - ambient) * gain / 100;
            if (gain < 0) gain = 0;
            int limit = k == 1 ? 63 : 31;
            for (int c = 0; c <= limit; c++) {
                int v = (c * gain + 50) / 100;
                if (v > limit) v = limit;
                lut[s][k][c] = v << (k == 0 ? 11 : k == 1 ? 5 : 0);
            }
        }
    /* Red, green and blue in percent, then what the light behind the pane adds: blue glass would swallow a warm lamp. */
    static const uint8_t lamp[3][6] = {{90, 65, 50, 49, 29, 4}, {112, 96, 64, 0, 0, 0}, {50, 60, 60, 16, 27, 43}};
    uint16_t glow[3][3][64];
    for (int c = 0; cw.panes && c < 9 * 64; c++) {
        int k = c / 64 % 3, limit = k == 1 ? 63 : 31, v = ((c & 63) * lamp[c / 192][k] + limit * lamp[c / 192][k + 3] + 50) / 100;
        glow[c / 192][k][c & 63] = (v > limit ? limit : v) << (k == 0 ? 11 : k == 1 ? 5 : 0);
    }
    for (int i = 0, n = 0; i < cw.panes; i++) n = cw_pane(CW_GLOW, i, n, glow[cw.pane[i].at->light & 3], lut, pool);
    uint16_t *p = g_fb;
    for (int y = 0; y < C_H; y++)
        for (int bx = 0; bx < C_W / 4; bx++) {
            uint16_t (*t)[64] = lut[pool[y / 4][bx]];
            for (int n = 0; n < 4; n++, p++) *p = t[0][*p >> 11] | t[1][(*p >> 5) & 63] | t[2][*p & 31];
        }
    for (int i = 0, n = 0; i < cw.panes; i++) n = cw_pane(CW_SHOW, i, n, NULL, NULL, NULL);
    if (!tint[3]) return;
    /* The lamp itself shines. */
    for (int i = 0; i < 9 * CW_LAMPS; i++) {
        int k = i / CW_LAMPS;
        const uint8_t *l = cw.land[k].map.lamps[i % CW_LAMPS];
        int cx = c3_rd16(l) - ox + cw_land_u(k), cy = c3_rd16(l + 2) - oy + cw_land_v(k);
        if (!l[4] || cw.land[k].room < 0) continue;
        for (int y = -14; y <= 14; y++)
            for (int x = -14; x <= 14; x++) {
                int near = 256 - ((x * x + y * y) * 256) / 225;
                if (near <= 0 || (unsigned)(x + cx) >= C_W || (unsigned)(y + cy) >= C_H) continue;
                near = (near * near >> 8) * tint[3] / 100;
                uint16_t *q = g_fb + (cy + y) * C_W + cx + x;
                int r = (*q >> 11) + (near * 14 >> 8), g = ((*q >> 5) & 63) + (near * 21 >> 8), b = (*q & 31) + (near >> 6);
                *q = ((r > 31 ? 31 : r) << 11) | ((g > 63 ? 63 : g) << 5) | (b > 31 ? 31 : b);
            }
    }
    /* Silky additive volumetric concert spotlights at Arena de Shows (88) & Clube dos Diários (89)! */
    if (!g_prefs.reduce_motion && (cw.pos.room == 88 || cw.pos.room == 89) && (tint[3] >= 35 || (cw.minute / 60) >= 18)) {
        static const int beam_rgb[3][3] = {
            {6, 26, 18},   /* electric cyan */
            {18, 9, 17},   /* neon magenta */
            {18, 28, 7}    /* warm stage gold */
        };
        int f = cw.anim_frame;
        for (int b = 0; b < 3; b++) {
            int top_x = 175 + b * 145;
            int sway = (int)(((f / 2 + b * 43) % 120) - 60);
            if (sway < -30) sway = -60 - sway;
            else if (sway > 30) sway = 60 - sway;
            for (int y = 44; y < 328; y++) {
                int t = y - 44;
                int cx = top_x + (sway * t) / 140;
                int half = 10 + t / 6;
                int v_str = (t < 24) ? (t * 255) / 24 : (255 * (284 - t)) / 260;
                if (v_str <= 8) continue;
                int x0 = cx - half < 0 ? 0 : cx - half;
                int x1 = cx + half >= C_W ? C_W - 1 : cx + half;
                uint16_t *row = g_fb + y * C_W;
                for (int px = x0; px <= x1; px++) {
                    int dist = abs(px - cx);
                    int h_str = ((half - dist) * (half - dist) * 255) / ((half + 1) * (half + 1));
                    int str = (v_str * h_str) >> 8;
                    if (str <= 2) continue;
                    unsigned c = row[px];
                    int r = (int)(c >> 11) + ((beam_rgb[b][0] * str) >> 8);
                    int g = (int)((c >> 5) & 63) + ((beam_rgb[b][1] * str) >> 8);
                    int bl = (int)(c & 31) + ((beam_rgb[b][2] * str) >> 8);
                    row[px] = ((r > 31 ? 31 : r) << 11) | ((g > 63 ? 63 : g) << 5) | (bl > 31 ? 31 : bl);
                }
            }
        }
    }
}

/* Seven short songs in phrases of four bars, eight steps to the bar. A tune with its second voice, a chord,
 * a bass and a drum line with the zabumba, its thin stick and the triangle. Every voice is one cycle of
 * sound read from a small table, and the song runs at 22,050 Hz, so it costs a few table reads and no division.
 * The mixer keeps only the ringing notes on exit, never a pointer to an unloaded pack. */
enum { CW_TUNE, CW_SECOND, CW_CHORD, CW_BASS=5, CW_VOICES };
enum { CW_REST, CW_HOLD };                                    /* note bytes below any real pitch */
enum { CW_KICK=1, CW_STICK=2, CW_CLOSED=4, CW_OPEN=8 };        /* drum bits */
/* Loudness of harmonics 1 to 8, then how fast a note rises, fades and stops (powers of two) and where it rests. */
static const struct { uint8_t harmonic[8], rise, fade, stop, rest; } cw_timbre[7] = {
    {{64,50,42,26,24,12,10, 6}, 7,12, 8,190},   /* reed: accordion */
    {{64,40,24,12, 8, 4, 2, 0}, 5,13, 9,  0},   /* viola */
    {{64,18,34, 6,16, 3, 8, 2}, 5,12, 9,  0},   /* koto */
    {{64,46,14,22, 0, 8, 0, 5}, 7,13, 8,210},   /* organ */
    {{64, 0,21, 0,13, 0, 9, 0}, 5,12, 8, 90},   /* chip */
    {{64,34,14, 5, 0, 0, 0, 0}, 6,12, 8, 40},   /* bass */
    {{64,12, 5, 1, 0, 0, 0, 0}, 9,13,10,200},   /* flute */
};
static int16_t cw_cycle[7][257];
typedef struct { uint32_t phase, inc; int level, goal, peak; uint8_t rate, wave; } CwVoice;
static struct {
    uint32_t pos, duration, step, seed, low, ring[2], odd;
    int gain, target, theme, thump, crack, shine, shine_rate, left[2], right[2];
    CwVoice voice[CW_VOICES];
} cw_song;

static void cw_cycles(void) {
    for (int w=0;w<7;w++) {
        int peak=1, sum[256];
        for (int i=0;i<256;i++) {
            sum[i]=0;
            for (int h=0;h<8;h++) sum[i]+=cw_timbre[w].harmonic[h]*(cs_sin((uint32_t)i*(h+1u)<<24)>>4);
            if (abs(sum[i])>peak) peak=abs(sum[i]);
        }
        for (int i=0;i<257;i++) cw_cycle[w][i]=(int16_t)((int64_t)sum[i&255]*24000/peak);
    }
}

static void cw_note(CwVoice *v,int note,int wave) {
    /* Phase steps for the octave from C8, halved once for each octave below it. */
    static const uint32_t top[12]={407681904,431923931,457607465,484818220,513647012,544190053,
                                   576549277,610832681,647154683,685636503,726406571,769600953};
    v->inc=top[note%12]>>(8-note/12);                /* and doubled for the half rate */
    v->wave=wave;
    v->goal=v->peak=1<<20;
    v->rate=cw_timbre[wave].rise;
}
static void cw_release(CwVoice *v) {
    v->goal=v->peak=0;
    v->rate=cw_timbre[v->wave].stop;
}

/* Start whatever the next step of the song asks for. */
static void cw_step(void) {
    static const uint8_t shape[5][3]={{0,4,7},{0,3,7},{0,4,10},{0,3,10},{0,7,0}};
    const CwScore *s=&cw.pack->scores[cw_song.theme];
    unsigned step=cw_song.step, beat=step&7, at=step&31;
    const CwPhrase *p=&s->phrase[s->order[step>>5]%CW_PHRASES];
    int even=s->step[0]|s->step[1]<<8, late=even/64*s->swing/2, drum=s->drum[beat], hand=s->hand[beat];
    int root=p->chord[at>>2]&15, kind=(p->chord[at>>2]>>4)%5;
    cw_song.duration=beat&1 ? even-late : even+late;
    cw_song.pos=0;
    for (int i=CW_TUNE;i<=CW_SECOND;i++) {
        int note=(i ? p->second : p->lead)[at];
        if (note==CW_REST) cw_release(&cw_song.voice[i]);
        else if (note!=CW_HOLD) cw_note(&cw_song.voice[i],note,s->voice[i]);
    }
    for (int i=0;i<3;i++) {
        CwVoice *v=&cw_song.voice[CW_CHORD+i];
        if (hand>>4==1 || hand>>4==i+2) cw_note(v,53+(root+shape[kind][i]+7)%12,s->voice[2]);
        else if (hand>>4==5 && !i) cw_note(v,65+(root+7)%12,s->voice[2]);
        else if (!(hand>>4) && cw_timbre[v->wave].rest) cw_release(v);
    }
    if (hand&15) {
        int low=40+(root+8)%12;
        cw_note(&cw_song.voice[CW_BASS],(hand&15)==1 ? low : (hand&15)==2 ? low+(low>44 ? -5 : 7) : low+12,s->voice[3]);
    }
    if (drum&CW_KICK) { cw_song.thump=1<<20; cw_song.low=0; }
    if (drum&CW_STICK) cw_song.crack=1<<20;
    if (drum&(CW_CLOSED|CW_OPEN)) { cw_song.shine=drum&CW_OPEN ? 1<<20 : 3<<18; cw_song.shine_rate=drum&CW_OPEN ? 11 : 8; }
    cw_song.step=(step+1)%(s->length*32u);
}

static inline int cw_ring(CwVoice *v) {
    v->level+=(v->goal-v->level)>>v->rate;
    if (v->peak && v->level>v->peak-(v->peak>>4)) {
        v->peak=0;
        v->goal=cw_timbre[v->wave].rest<<12;
        v->rate=cw_timbre[v->wave].fade;
    }
    uint32_t ph=v->phase+=v->inc;
    const int16_t *w=&cw_cycle[v->wave][ph>>24];
    return ((w[0]+(((w[1]-w[0])*(int)((ph>>16)&255))>>8))*(v->level>>9))>>11;
}

/* One sample of the song at 22,050 Hz. */
static void cw_blend(void) {
    cw_song.left[0]=cw_song.left[1]; cw_song.right[0]=cw_song.right[1];
    if (cw_song.pos >= cw_song.duration) {
        if (!cw_song.target || !cw.pack) return;
        cw_step();
    }
    cw_song.pos++;
    CwVoice *v=cw_song.voice;
    int tune=cw_ring(v+CW_TUNE), second=cw_ring(v+CW_SECOND);
    int chord=cw_ring(v+CW_CHORD), high=cw_ring(v+CW_CHORD+1)+cw_ring(v+CW_CHORD+2);
    int middle=(tune>>2)+(tune>>4)+(cw_ring(v+CW_BASS)>>2);
    int l=middle+(second>>3)+(chord>>3)+(high>>3), r=middle+(second>>2)+(chord>>3)+(high>>4);
    if (cw_song.thump) {
        /* A skin tuned near 58 Hz that starts almost an octave higher. */
        cw_song.low+=11300000u+(uint32_t)(cw_song.thump>>8)*2400u;
        int hit=(cs_sin(cw_song.low)*(cw_song.thump>>9))>>13;
        l+=hit; r+=hit;
        if ((cw_song.thump-=(cw_song.thump>>11)+16)<0) cw_song.thump=0;
    }
    if (cw_song.crack) {
        cw_song.seed=cw_song.seed*1664525u+1013904223u;
        int hit=(((int32_t)cw_song.seed>>17)*(cw_song.crack>>9))>>14;
        l+=hit; r+=hit>>1;
        if ((cw_song.crack-=(cw_song.crack>>8)+16)<0) cw_song.crack=0;
    }
    if (cw_song.shine) {
        cw_song.ring[0]+=856000000u;                /* 4.4 kHz and a partial that does not belong to it */
        cw_song.ring[1]+=1406000000u;
        int hit=((cs_sin(cw_song.ring[0])+cs_sin(cw_song.ring[1]))*(cw_song.shine>>9))>>16;
        l+=hit>>1; r+=hit;
        if ((cw_song.shine-=(cw_song.shine>>cw_song.shine_rate)+16)<0) cw_song.shine=0;
    }
    cw_song.left[1]=l>>2; cw_song.right[1]=r>>2;     /* leaves room for the interface sounds */
}

static void cw_sample(int32_t *left, int32_t *right) {
    if (cw_song.gain < cw_song.target) cw_song.gain++;
    else if (cw_song.gain > cw_song.target) cw_song.gain--;
    if (!cw_song.gain) return;
    int l=cw_song.left[1], r=cw_song.right[1];
    if (cw_song.odd^=1) {                             /* halfway between two samples of the song */
        cw_blend();
        l=(l+cw_song.left[1])>>1; r=(r+cw_song.right[1])>>1;
    }
    *left += (l * cw_song.gain) >> 12;
    *right += (r * cw_song.gain) >> 12;
}

/* The accordionist plays in person once his story has given him his instrument back. */
static int cw_band(void) {
    if (!cw.pack->live[1] || !cw_tale_done(cw.pack->live[1]-1)) return 0;
    for (int i=0;i<CW_SPOTS;i++) {
        const CwSpot *s=&cw_map()->spots[i];
        if (s->sprite_base && s->identity==cw.pack->live[0] && cw_spot_active_now(s)) return 1;
    }
    return 0;
}

/* Two propellers a little apart, the air along the hull, and the wheels when they touch the ground. */
static struct { uint32_t step, turn[2], seed; int loud, gain, air, chirp, soft, rush; } cw_motor;
static void cw_fly_sample(int32_t *left, int32_t *right) {
    cw_sample(left, right);
    if (cw_motor.gain < cw_motor.loud) cw_motor.gain++;
    else if (cw_motor.gain > cw_motor.loud) cw_motor.gain--;
    cw_motor.turn[0] += cw_motor.step;
    cw_motor.turn[1] += cw_motor.step + cw_motor.step / 90;
    cw_motor.seed = cw_motor.seed * 1664525u + 1013904223u;
    int noise = (int32_t)cw_motor.seed >> 18;
    cw_motor.air += (noise * 16 - cw_motor.air) >> 5;
    int a = cs_sin(cw_motor.turn[0]) + (cs_sin(cw_motor.turn[0] * 2) >> 1) + (cs_sin(cw_motor.turn[0] * 5) >> 2);
    int b = cs_sin(cw_motor.turn[1]) + (cs_sin(cw_motor.turn[1] * 2) >> 1) + (cs_sin(cw_motor.turn[1] * 4) >> 1);
    int wind = cw_motor.air >> cw_motor.rush, wheels = cw_motor.chirp ? (noise * (cw_motor.chirp >> 4)) >> 11 : 0;
    if (cw_motor.chirp) cw_motor.chirp--;
    *left += (((((a >> 4) + (b >> 5)) >> cw_motor.soft) + wind) * cw_motor.gain >> 12) + wheels;
    *right += (((((b >> 4) + (a >> 5)) >> cw_motor.soft) + wind) * cw_motor.gain >> 12) + wheels;
}

static void cw_score_prepare(int world) {
    cw_song.target = 0;
    if (world && cw.pack && !cw.mute && !cw.reel) {
        static const uint8_t radio[4]={CW_DAY,CW_FORRO,CW_INDOOR,CW_JAPAN};
        int tint[4];
        cw_tint(tint);
        int here = cw_region();
        if (cw.fly.stage) here = cw_fly_region(); /* the music of the country below */
        int want = cw.riding == 2 ? radio[cw.hist.radio_station & 3] : here == 1 ? CW_JAPAN : here == 2 ? CW_USA :
                   cw.fly.stage ? (tint[3] >= 60 ? CW_NIGHT : CW_DAY) : cw_band() ? CW_FORRO : cw_map()->indoor ? CW_INDOOR : cw_rain(cw_map()) ? CW_RAIN : tint[3] >= 60 ? CW_NIGHT : CW_DAY;
        /* Let the old song fade before the new one starts from its first bar. */
        if (want == cw_song.theme && cw_cycle[0][64]) cw_song.target = cw.active_node ? 1400 : 3200;
        else if (!cw_song.gain) {
            if (!cw_cycle[0][64]) cw_cycles();
            memset(&cw_song,0,sizeof(cw_song));
            cw_song.theme = want;
            cw_song.target = cw.active_node ? 1400 : 3200;
        }
    }
    int flying = world && cw.pack && cw.fly.stage && g_prefs.ui_sounds;
    cw_motor.loud = flying && !cw.crossing ? cw.fly.stage == CW_FLY_STOP ? 500 : 1500 + (int)(cw.fly.speed / cw_planes[cw.fly.plane].fast * 420) : 0;
    if (flying) {
        const CwPlane *plane = &cw_planes[cw.fly.plane];
        cw_motor.step = (uint32_t)((plane->hum + cw.fly.speed * plane->rise) * CS_HZ(1.));
        cw_motor.soft = plane->soft;
        cw_motor.rush = plane->wind;
    }
    if (cw.fly.chirp) { cw_motor.chirp = flying ? cw.fly.chirp : 0; cw.fly.chirp = 0; }
    cs_score_sample = flying || cw_motor.gain ? cw_fly_sample : (cw_song.target || cw_song.gain) ? cw_sample : NULL;
}
