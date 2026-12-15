/* Virtual minutes, day/night LUT, radial lamps, wind/leaf/firefly/dust particles,
 * and 5-voice procedural music for Curator World CW05. Zero per-frame heap allocs. */
static int cw_tick(void) {
    if (!cw.pack) return 0;
    cw.anim_frame++;
    if (cw.book || cw.active_node || cw.crossing || cw.card) return 0;
    if (++cw.tick < cw.pack->ticks) return 0;
    cw.tick = 0;
    int raining=cw_rain(cw_map());
    if (++cw.minute==1440) { cw.minute=0; cw.day++; }
    cw_dispatch_offers();
    cw_community_tick();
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

/* Gentle sinusoidal breeze offset (-1..+2 px) for swaying tree canopies. */
static int cw_wind_sway(int seed) {
    int strength = cw_map()->effects & 3;
    if (g_prefs.reduce_motion || !strength || cw_map()->indoor) return 0;
    /* Smooth 16-entry wave table with occasional stronger gusts */
    static const int8_t wave[16] = {0, 0, 1, 1, 2, 2, 1, 1, 0, 0, -1, -1, -1, 0, 0, 1};
    /* A wave reaches successive canopies before dying away. */
    int distance=cw.wind_delay[cw.pos.room];
    int local=cw.anim_frame+720-(distance==255?0:18*distance);
    int idx = (local / 9 + seed * 3) & 15;
    int gust = ((local / 180) & 3) == 1 ? 1 : 0;
    return (wave[idx] + (wave[idx] > 0 ? gust : 0)) * strength / 2;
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
    for (int i = 0; i < strength * 51; ++i) {
        unsigned seed = i * 2654435761u;
        int x = (int)((seed + tick * wind - (unsigned)ox) % 704u) - 32;
        int y = (int)(((seed >> 8) + tick * (7 + i % 4) - (unsigned)oy) % 544u) - 32;
        for (int j = 0; j < 5 + i % 5; j++) {
            int px = x + (j * wind >> 3), py = y + j;
            if ((unsigned)px >= C_W || (unsigned)py >= C_H) continue;
            int u=(px+ox)/32,v=(py+oy)/32;
            if (v<CW_MAX_ROWS && u<CW_MAX_COLS && (cw_map()->floor[v][u]&8)) continue;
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
        int u = (rx + ox) / 32, v = (ry + oy) / 32;
        if (v < CW_MAX_ROWS && u < CW_MAX_COLS && !(cw_map()->floor[v][u] & 8) && (cw_map()->floor[v][u] & 3)) {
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
    if ((map->effects & 128) && !rain) {
        uint16_t glint = night ? RGB565(172, 212, 240) : RGB565(228, 248, 255);
        int drift_w = (f / 2);
        for (int i = 0; i < 34; i++) {
            unsigned h = (unsigned)(i * 2654435761u + 37u);
            int wx = (int)((h % (unsigned)cw.bg_w) + (unsigned)(drift_w * (1 + (i & 1)))) % cw.bg_w;
            int wy = 128 + (int)((h >> 9) % (unsigned)(cw.bg_h > 160 ? cw.bg_h - 144 : 16));
            int sx = wx - ox, sy = wy - oy;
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
    if (night && oy < 44) {
        for (int i = 0; i < 22; i++) {
            int x = (i*257 + 41) % 1280 - ox;
            int y = (i*17 + 13) % 26 - oy;
            if ((unsigned)x < C_W && (unsigned)y < C_H) {
                uint16_t *p = &g_fb[y*C_W+x];
                if ((*p & 31) > (*p >> 11))
                    *p = blend565(*p, RGB565(255,248,211), 130+((f/3+i*17)&63));
            }
        }
    }

    /* Gentle drifting faveira blossoms in warm Teresina sun, and golden fireflies at dusk/night */
    static const int8_t arc[32] = {0,2,4,6,7,8,9,10,10,10,9,8,7,6,4,2,0,-2,-4,-6,-7,-8,-9,-10,-10,-10,-9,-8,-7,-6,-4,-2};
    static const int8_t flutter[16] = {0, 1, 2, 2, 1, 0, -1, -2, -2, -1, 0, 1, 1, 0, -1, -1};
    int gust = (f % 420) < 120;
    int drift = (f / 420) * 110 + ((f % 420) < 120 ? f % 420 : 110);
    if (night ? (map->effects & 32) : (!wind || (map->effects & 16))) return;
    int count = night ? 22 : (6 + wind * 2);
    for (int i = 0; i < count; i++) {
        unsigned h = (unsigned)(i * 1103515245u + 12345u);
        if (night) {
            /* Warm golden fireflies hovering lazily under the square trees */
            int wx = (int)(h % (unsigned)(C_W + 120)) - (ox / 2);
            int wy = 190 + (int)((h >> 9) % 260) - (oy / 2);
            int x = (wx + flutter[(f / 8 + i) & 15] * 4 + C_W * 4) % C_W;
            int y = (wy + flutter[(f / 6 + i * 3) & 15] * 3 + C_H * 4) % C_H;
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
    uint16_t lut[3][64];
    for (int k = 0; k < 3; k++) {
        int gain = ambient + (100 - ambient) * tint[k] / 100;
        if (gain < 0) gain = 0;
        int limit = k == 1 ? 63 : 31;
        for (int c = 0; c <= limit; c++) {
            int v = (c * gain + 50) / 100;
            if (v > limit) v = limit;
            lut[k][c] = v << (k == 0 ? 11 : k == 1 ? 5 : 0);
        }
    }
    for (int i = 0; i < C_W * C_H; i++) {
        unsigned c = g_fb[i];
        g_fb[i] = lut[0][c >> 11] | lut[1][(c >> 5) & 63] | lut[2][c & 31];
    }
    if (!tint[3]) return;
    for (int i = 0; i < CW_LAMPS; i++) {
        uint8_t *l = cw_map()->lamps[i];
        int radius = l[4], cx = c3_rd16(l) - ox, cy = c3_rd16(l + 2) - oy;
        if (!radius) continue;
        int scale = (tint[3] * 65536) / (radius * radius);
        for (int y = -radius; y <= radius; y++) {
            if ((unsigned)(y + cy) >= C_H) continue;
            int span = radius * radius - y * y;
            for (int x = -radius; x <= radius; x++) {
                if ((unsigned)(x + cx) >= C_W || x * x >= span) continue;
                uint16_t *p = g_fb + (cy + y) * C_W + cx + x;
                int a = ((span - x * x) * scale) >> 16;
                a = a * a / 100;
                int r = (*p >> 11) + a / 6, g = ((*p >> 5) & 63) + a / 5, b = (*p & 31) + a / 32;
                *p = ((r > 31 ? 31 : r) << 11) | ((g > 63 ? 63 : g) << 5) | (b > 31 ? 31 : b);
            }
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

/* The mixer keeps only the ringing notes on exit, never a pointer to an unloaded pack. */
static struct {
    uint32_t pos, duration, step, phase[5], pitch[5];
    int gain, target, theme;
} cw_song;

static void cw_note(void) {
    int th = (cw_song.theme >= 0 && cw_song.theme < 4) ? cw_song.theme : 0;
    const uint8_t *score = cw.pack->scores[th];
    uint32_t beat = cw_song.step % 8;
    const uint8_t *bar = score + 4 + (cw_song.step / 8) * 48;
    cw_song.duration = c3_rd32(score);
    if (cw_song.duration < 8000 || cw_song.duration > 30000) cw_song.duration = 15000;
    static const int pick[8] = {0, 2, 3, 1, 0, 3, 2, 1};
    cw_song.pitch[0] = (beat == 0 || beat == 4) ? c3_rd32(bar) : 0;
    cw_song.pitch[1] = (beat == 1 || beat == 4 || beat == 7) ? c3_rd32(bar + 4) : 0;
    cw_song.pitch[2] = cw_song.pitch[1] ? c3_rd32(bar + 8) : 0;
    cw_song.pitch[3] = pick[beat] ? c3_rd32(bar + 4 * pick[beat]) : 0;
    cw_song.pitch[4] = c3_rd32(bar + 16 + 4 * beat);
    cw_song.step = (cw_song.step + 1) % 64;
    cw_song.pos = 0;
}

static void cw_sample(int32_t *left, int32_t *right) {
    if (cw_song.gain < cw_song.target) cw_song.gain++;
    else if (cw_song.gain > cw_song.target) cw_song.gain--;
    if (!cw_song.gain) return;
    if (cw_song.pos >= cw_song.duration) {
        if (!cw_song.target || !cw.pack) return;
        cw_note();
    }
    uint32_t pos = cw_song.pos++;
    int env = cs_smooth_env(pos, cw_song.duration, cw_song.theme == 2 ? 260 : 380);
    int l = 0, r = 0;
    for (int i = 0; i < 5; i++) {
        if (!cw_song.pitch[i]) continue;
        uint32_t ph = (cw_song.phase[i] += cw_song.pitch[i]);
        int harm = (cw_song.theme == 2 && i == 4) ? (cs_sin(ph * 3u) >> 2) :
                   (cw_song.theme == 3) ? (cs_sin(ph * 2u) >> 4) : (cs_sin(ph * (i == 4 ? 3u : 2u)) >> 3);
        int wave = cs_sin(ph) + harm;
        int v = (wave * env) >> (i == 4 ? 11 : i == 0 ? 12 : 13);
        l += i == 3 ? v / 2 : v;
        r += i == 1 || i == 2 ? v / 2 : v;
    }
    *left += (l * cw_song.gain) >> 12;
    *right += (r * cw_song.gain) >> 12;
}

static void cw_score_prepare(int world) {
    cw_song.target = 0;
    if (world && cw.pack && !cw.mute && !cw.reel) {
        int tint[4];
        cw_tint(tint);
        int want = (cw.riding == 2) ? (int)(cw.hist.radio_station & 3) :
                   (cw_map()->indoor ? 2 : cw_rain(cw_map()) ? 3 : (tint[3] >= 60 ? 1 : 0));
        if (want != cw_song.theme) {
            cw_song.theme = want;
            cw_song.step = 0;
            cw_song.pos = cw_song.duration;
        }
        cw_song.target = cw.active_node ? 1400 : 3200;
    }
    cs_score_sample = (cw_song.target || cw_song.gain) ? cw_sample : NULL;
}
