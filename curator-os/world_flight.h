/* The flight between the countries, seen from the pilot's seat. The sea map lies flat under the plane and is drawn row by
 * row in perspective from numbered tiles on the card; what stands on it and the clouds are pictures that grow as they come
 * closer; the cockpit goes on top. Floor pixels are the measure of everything, north is up the map and heading 0. */
typedef struct {
    uint16_t ground[256];
    struct { uint32_t map; uint16_t w, h; } level[4];
    struct { uint32_t map; uint16_t x, y; } field[CW_AIRPORTS]; /* 640x256, twice as fine as the floor */
    uint32_t tiles, art, things, frame, tile_bytes;
    uint16_t tile_count, art_count, thing_count, planes, pad[2];
} CwAir; /* 600 bytes, voo.py */
typedef struct { uint16_t w, h, tall, colors; uint32_t palette, pixels; } CwAirArt;
typedef struct { uint16_t x, y; uint8_t art, size; } CwAirThing; /* size in percent, 128 more: turned round */
typedef struct { float z, a, b, scale; const CwAirArt *art; int rows, turned; } CwSeen; /* rows from the top that show */

static uint16_t cw_air_ground[CW_HAZE][256], cw_air_sky[256], cw_air_cabin[256], cw_air_dye[CW_AIR_ART][256]; /* all in this hour's light */
static int cw_air_low[3]; /* the haze at the horizon */
static int cw_air_tint[4], cw_air_lit[11];

static const CwAir *cw_air(void) { return (const CwAir *)(cw.file + c3_rd32(cw.pack->air_off)); }

/* The whole blob is read and checked once, while the screen is dark: no bad sector can end the flight in the air. */
static int cw_air_ready(void) {
    uint32_t off = c3_rd32(cw.pack->air_off), len = c3_rd32(cw.pack->air_len), crc = ~0u;
    if (cw.air_proved) return 1;
    if ((off & 3) || off > cw.file_len || len > cw.file_len - off || len < sizeof(CwAir) || fseek(cw.disc, (long)off, SEEK_SET)) return 0;
    uint8_t part[4096];
    for (uint32_t left = len, n; left; left -= n) {
        n = left < sizeof(part) ? left : sizeof(part);
        if (fread(part, 1, n, cw.disc) != n) return 0;
        crc = c3_crc32_update(crc, part, n);
    }
    /* A pack from before the three planes counts none: no flight, instead of a cockpit read from the wrong place. */
    return cw.air_proved = ~crc == c3_rd32(cw.pack->air_crc) && cw_air()->planes == CW_PLANES && cw_air()->art_count <= CW_AIR_ART;
}

/* The frame of the plane: per row where one looks out, the colours, the painting. */
static const uint8_t *cw_air_frame(void) {
    const uint8_t *base = (const uint8_t *)cw_air();
    return base + ((const uint32_t *)(base + cw_air()->frame))[cw.fly.plane];
}

static float cw_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float cw_half_turn(float a) { /* the short way round */
    while (a > (float)M_PI) a -= 2 * (float)M_PI;
    while (a < -(float)M_PI) a += 2 * (float)M_PI;
    return a;
}
static float cw_full_turn(float a) {
    while (a < 0) a += 2 * (float)M_PI;
    while (a >= 2 * (float)M_PI) a -= 2 * (float)M_PI;
    return a > 2 * (float)M_PI - .002f ? 0 : a;
}
static float cw_port_x(int i) { return cw.pack->ports[i].x * 32.f; }
static float cw_port_y(int i) { return cw.pack->ports[i].y * 32.f + 16; }
/* The country whose airport is closest. */
static int cw_fly_region(void) {
    int best = 0;
    float least = 1e12f;
    for (int i = 0; i < CW_AIRPORTS; i++) {
        float dx = cw_port_x(i) - cw.fly.x, dy = cw_port_y(i) - cw.fly.y;
        if (dx * dx + dy * dy < least) { least = dx * dx + dy * dy; best = cw_region_of(cw.pack->ports[i].room); }
    }
    return best;
}
static int cw_port_here(void) {
    for (int i = 0; i < CW_AIRPORTS; i++) if (cw.pack->ports[i].room == cw.pos.room) return i;
    return -1;
}

static void cw_fly_start(void) {
    int from = cw_port_here();
    if (from < 0 || !cw_air_ready()) { cw.crossing = 0; nav_pop(); cw_unavailable(); return; }
    int plane = cw.fly.plane;
    memset(&cw.fly, 0, sizeof(cw.fly));
    cw.fly.plane = plane;
    cw.fly.stage = CW_FLY_ROLL;
    cw.fly.from = from;
    cw.fly.to = -1;
    cw.fly.x = cw_port_x(from) - 225;
    cw.fly.y = cw_port_y(from);
    cw.fly.turn = (float)M_PI / 2;
    cw.fly.high = CW_SEAT;
    cw.riding = 0;
    cw_air_lit[0] = -1;
}

/* Arc, straight line, arc: the shortest way onto the line of a runway, from whichever side is nearer. */
static void cw_fly_approach(int port) {
    const float r = 200, last = 420;
    float best = 1e9f;
    for (int k = 0; k < 8; k++) {
        int one = k & 1 ? 1 : -1, two = k & 2 ? 1 : -1, east = k >> 2;
        float to = east ? (float)M_PI / 2 : 3 * (float)M_PI / 2, way = east ? 1 : -1;
        float fx = cw_port_x(port) - way * (200 + last), fy = cw_port_y(port);
        float dx = fx + r * two * cosf(to) - cw.fly.x - r * one * cosf(cw.fly.turn);
        float dy = fy + r * two * sinf(to) - cw.fly.y - r * one * sinf(cw.fly.turn);
        float d = sqrtf(dx * dx + dy * dy), course = atan2f(dx, -dy), straight = d;
        if (one != two) {
            if (d < 2 * r) continue;
            straight = sqrtf(d * d - 4 * r * r);
            course += one * atan2f(2 * r, straight);
        }
        float a = cw_full_turn(one * (course - cw.fly.turn)), b = cw_full_turn(two * (to - course));
        float all = r * (a + b) + straight + last;
        if (all >= best) continue;
        best = all;
        cw.fly.leg[0] = one * a;
        cw.fly.leg[1] = straight;
        cw.fly.leg[2] = two * b;
        cw.fly.leg[3] = last;
        cw.fly.final = to;
    }
    cw.fly.left = best;
    cw.fly.step = 0;
    cw.fly.to = port;
    cw.fly.stage = CW_FLY_LAND;
}

/* The runway one could land on now, or -1. */
static int cw_fly_near(void) {
    int best = -1;
    float least = 1100 * 1100;
    for (int i = 0; i < CW_AIRPORTS; i++) {
        float dx = cw_port_x(i) - cw.fly.x, dy = cw_port_y(i) - cw.fly.y, d = dx * dx + dy * dy;
        if (d < least && (i != cw.fly.from || cw.fly.flown > 900)) { least = d; best = i; }
    }
    return best;
}

static void cw_fly_clock(float way) {
    cw.fly.flown += way;
    cw.fly.minutes += way / (16 * cw_planes[cw.fly.plane].fast);
    while (cw.fly.minutes >= 1) {
        cw.fly.minutes -= 1;
        if (++cw.minute >= 1440) { cw.minute = 0; cw.day++; }
    }
}

static void cw_fly_land_step(void) {
    float way = cw.fly.speed, most = way / 200;
    float *leg = &cw.fly.leg[cw.fly.step];
    cw.fly.spin *= .9f;
    if (cw.fly.step == 0 || cw.fly.step == 2) {
        float turn = cw_clampf(*leg, -most, most);
        cw.fly.turn += turn;
        cw.fly.spin += turn * .1f;
        if (fabsf(*leg -= turn) < 1e-4f) cw.fly.step++;
    } else if ((*leg -= way) <= 0) {
        if (cw.fly.step == 1) cw.fly.step++;
        else if (cw.fly.high > CW_SEAT + .5f) *leg = 0;
    }
    if (cw.fly.step == 3) { /* What the arcs left over disappears on the last straight. */
        cw.fly.turn += cw_half_turn(cw.fly.final - cw.fly.turn) * .06f;
        cw.fly.y += (cw_port_y(cw.fly.to) - cw.fly.y) * .04f;
    }
    if (cw.fly.left > 0) {
        cw.fly.left -= way;
        float to = CW_SEAT + (cw.fly.left > 0 ? cw.fly.left : 0) * .2f, need = (cw.fly.high - CW_SEAT) * way / (cw.fly.left > way ? cw.fly.left : way);
        float down = cw.fly.high - to;
        down = cw_clampf(down, 0, need > 1.1f ? need : 1.1f);
        cw.fly.high -= down;
        cw.fly.climb += (-down - cw.fly.climb) * .08f;
        cw.fly.speed += (2.1f - cw.fly.speed) * .02f;
        if (cw.fly.left <= 0) {
            cw.fly.high = CW_SEAT;
            cw.fly.jolt = 1;
            cw.fly.chirp = 9000;
        }
        return;
    }
    cw.fly.climb *= .9f;
    if ((cw.fly.speed -= .0058f) <= .05f) {
        cw.fly.speed = 0;
        cw.fly.stage = CW_FLY_STOP;
        cw.fly.wait = CW_CROSS;
    }
}

/* How fast to climb to clear what stands ahead: Mount Fuji, a skyline. */
static float cw_fly_over(void) {
    const uint8_t *base = (const uint8_t *)cw_air();
    const CwAirArt *art = (const CwAirArt *)(base + cw_air()->art);
    const CwAirThing *thing = (const CwAirThing *)(base + cw_air()->things);
    float fx = sinf(cw.fly.turn), fy = -cosf(cw.fly.turn), most = 0;
    for (int i = 0; i < cw_air()->thing_count; i++) {
        const CwAirArt *w = &art[thing[i].art];
        float tall = w->tall * (thing[i].size & 127) * .01f, dx = thing[i].x - cw.fly.x, dy = thing[i].y - cw.fly.y;
        float ahead = dx * fx + dy * fy, half = tall * w->w / w->h * .5f, side = fabsf(dx * fy - dy * fx);
        if (ahead < 0 || ahead > 700 || side > half) continue;
        float rate = (tall * (1 - side / half) + 40 - cw.fly.high) * cw.fly.speed / (ahead > 60 ? ahead - 50 : 10) * 1.2f;
        if (rate > most) most = rate;
    }
    return most > 3 ? 3 : most;
}

static void cw_fly_input(void) {
    int right = input_is_pressed(FROG_BTN_RIGHT) - input_is_pressed(FROG_BTN_LEFT), up = input_is_pressed(FROG_BTN_UP) - input_is_pressed(FROG_BTN_DOWN);
    int fast = input_is_pressed(g_prefs.swap_ab ? FROG_BTN_A : FROG_BTN_B);
    if (cw.crossing) { cw.crossing--; return; }
    /* Not while the landing fades out: the terminal is a moment away. */
    if (cw.fly.stage != CW_FLY_STOP && (input_was_pressed(FROG_BTN_Y) || input_was_pressed(FROG_BTN_START))) {
        cw.book = 1;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }
    cw.fly.jolt *= .94f;
    switch (cw.fly.stage) {
    case CW_FLY_ROLL:
        cw.fly.speed += .0058f;
        cw.fly.jolt = .12f + cw.fly.speed * .1f;
        if (cw.fly.speed >= 2) { cw.fly.stage = CW_FLY_AIR; cw.fly.lift = 90; }
        break;
    case CW_FLY_AIR: {
        const CwPlane *plane = &cw_planes[cw.fly.plane];
        float swing = .0105f * plane->nimble, spin = right * swing, climb = up * 1.1f, dx = CW_SKY_W / 2 - cw.fly.x, dy = CW_SKY_H / 2 - cw.fly.y;
        if (cw.fly.lift) { cw.fly.lift--; climb = .9f; spin *= .3f; }
        /* Nothing but sea past the edge: the plane comes round by itself until it looks inland again. */
        float edge = 1e9f, side[4] = {cw.fly.x, CW_SKY_W - cw.fly.x, cw.fly.y, CW_SKY_H - cw.fly.y}, off = cw_half_turn(atan2f(dx, -dy) - cw.fly.turn);
        for (int i = 0; i < 4; i++) if (side[i] < edge) edge = side[i];
        if (!cw.fly.back && edge < 140 && fabsf(off) > 1) {
            cw.fly.back = off > 0 ? 1 : -1;
            show_toast(cw_lang("Só mar por aqui. Vamos voltar.", "Nothing but sea out here. Turning back."));
        } else if (cw.fly.back && fabsf(off) < .35f) cw.fly.back = 0;
        if (cw.fly.back) spin = cw.fly.back * swing;
        cw.fly.spin += (spin - cw.fly.spin) * .05f;
        cw.fly.turn = cw_half_turn(cw.fly.turn + cw.fly.spin);
        if ((cw.fly.high < 45 && !cw.fly.lift && climb < .3f)) climb = .3f;
        if (cw.fly.high > 420 && climb > 0) climb = 0;
        float over = cw_fly_over();
        if (over > 0 && climb < over) climb = over;
        cw.fly.climb += (climb - cw.fly.climb) * .05f;
        cw.fly.high += cw.fly.climb;
        cw.fly.speed += ((fast ? 5.2f : 2.4f) * plane->fast - cw.fly.speed) * .02f;
        int near = cw_fly_near();
        if (near >= 0 && btn_confirm_pressed()) { cw_fly_approach(near); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
        break;
    }
    case CW_FLY_LAND: cw_fly_land_step(); break;
    case CW_FLY_STOP:
        if (--cw.fly.wait <= 0) {
            const CwAirport *p = &cw.pack->ports[cw.fly.to];
            cw_arrive(p->room, p->tx, p->ty, p->dir, cw_label((CwLabel *)&p->name));
            cw.crossing = CW_CROSS - 1; /* the terminal fades in */
            return;
        }
        break;
    }
    cw.fly.x += sinf(cw.fly.turn) * cw.fly.speed;
    cw.fly.y -= cosf(cw.fly.turn) * cw.fly.speed;
    cw_fly_clock(cw.fly.speed);
}

/* ------------------------------------------------------------------------------------------------ the picture */

/* Sky at the top and at the horizon by hour. */
static void cw_air_colors(int minute, int *top, int *low) {
    static const struct { uint16_t at; uint8_t c[6]; } key[] = {
        {0, {10, 14, 38, 30, 40, 78}}, {290, {12, 16, 44, 40, 46, 88}}, {350, {66, 84, 146, 246, 172, 124}}, {450, {74, 146, 220, 198, 228, 240}},
        {960, {74, 146, 220, 198, 228, 240}}, {1050, {90, 100, 168, 252, 170, 100}}, {1130, {22, 26, 64, 78, 62, 110}}, {1440, {10, 14, 38, 30, 40, 78}}};
    int i = 0;
    while (minute >= key[i + 1].at) i++;
    int span = key[i + 1].at - key[i].at, t = minute - key[i].at;
    for (int k = 0; k < 6; k++) (k < 3 ? top : low - 3)[k] = key[i].c[k] + (key[i + 1].c[k] - key[i].c[k]) * t / span;
}

/* A colour behind so many steps of haze. */
static uint16_t cw_air_far(int r, int g, int b, int f) {
    int n = CW_HAZE - 1;
    if (r > 255) r = 255; /* a low sun makes more than white */
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return RGB565((r * (n - f) + cw_air_low[0] * f) / n, (g * (n - f) + cw_air_low[1] * f) / n, (b * (n - f) + cw_air_low[2] * f) / n);
}

/* Every colour of the flight for this hour: the ground in steps of haze, the sky, the cockpit. */
static void cw_air_light(void) {
    const CwAir *air = cw_air();
    int tint[4], top[3], low[3], glitter = g_prefs.reduce_motion ? 0 : cw.anim_frame / 14 & 3;
    cw_tint(tint);
    cw_air_colors(cw.minute, top, low);
    int now[11] = {tint[0], tint[1], tint[2], tint[3], top[0], top[1], top[2], low[0], low[1], low[2], glitter};
    if (!memcmp(now, cw_air_lit, sizeof(now))) return;
    int same = !memcmp(now, cw_air_lit, 10 * sizeof(int)); /* only the sea glitters on */
    memcpy(cw_air_lit, now, sizeof(now));
    memcpy(cw_air_tint, tint, sizeof(tint));
    for (int i = 0; i < 256 && !same; i++) {
        int k = i > 200 ? 256 : i * 256 / 200;
        cw_air_sky[i] = RGB565(low[0] + (top[0] - low[0]) * k / 256, low[1] + (top[1] - low[1]) * k / 256, low[2] + (top[2] - low[2]) * k / 256);
    }
    memcpy(cw_air_low, low, sizeof(low));
    for (int i = same ? 253 : 0; i < (same ? 255 : 256); i++) {
        int c = air->ground[i], shine = 0, rgb[3];
        if (i >= 253 && i < 255) shine = (glitter & 1) == i - 253 ? 34 : glitter & 2 ? 12 : 4;
        rgb[0] = ((c >> 11) * 255 / 31 + shine) * tint[0] / 100;
        rgb[1] = ((c >> 5 & 63) * 255 / 63 + shine) * tint[1] / 100;
        rgb[2] = ((c & 31) * 255 / 31 + shine) * tint[2] / 100;
        int lamp = i == 255 ? tint[3] : 0;
        if (lamp) { rgb[0] += (255 - rgb[0]) * lamp / 100; rgb[1] += (206 - rgb[1]) * lamp / 100; rgb[2] += (112 - rgb[2]) * lamp / 100; }
        for (int h = 0; h < CW_HAZE; h++) {
            int f = lamp > 30 ? h * 2 / 3 : h;
            cw_air_ground[h][i] = cw_air_far(rgb[0], rgb[1], rgb[2], f);
        }
    }
    if (same) return;
    const CwAirArt *art = (const CwAirArt *)((const uint8_t *)air + air->art);
    for (int k = 0; k < air->art_count; k++) {
        const uint16_t *colors = (const uint16_t *)((const uint8_t *)air + art[k].palette);
        for (int i = 1; i < art[k].colors; i++) {
            int c = colors[i], rgb[3] = {(c >> 11) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31};
            for (int j = 0; j < 3; j++) rgb[j] = k < CW_AIR_CLOUD ? rgb[j] : k < CW_AIR_STAND ? rgb[j] * (tint[j] + 20) / 120 : rgb[j] * tint[j] / 100; /* clouds keep some light of their own */
            if (i == 1 && k >= CW_AIR_STAND && tint[3] > 20) { rgb[0] += (255 - rgb[0]) * tint[3] / 100; rgb[1] += (214 - rgb[1]) * tint[3] / 100; rgb[2] += (128 - rgb[2]) * tint[3] / 100; }
            cw_air_dye[k][i] = cw_air_far(rgb[0], rgb[1], rgb[2], 0);
        }
    }
    const uint16_t *cabin = (const uint16_t *)(cw_air_frame() + C_H * 4);
    for (int i = 0; i < 256; i++) { /* the lamps of the panel keep it readable at night */
        int c = cabin[i], part[3] = {(c >> 11) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31};
        for (int k = 0; k < 3; k++) { int t = tint[k] + tint[3] * (k ? 12 : 18) / 100; part[k] = part[k] * (t > 100 ? 100 : t) / 100; }
        cw_air_cabin[i] = RGB565(part[0], part[1], part[2]);
    }
}

static int cw_air_haze(float z) {
    float q = z * (1.f / CW_FAR);
    int h = (int)((CW_HAZE - 1) * q * (.7f + .3f * q) + .5f);
    return h < CW_HAZE ? h : CW_HAZE - 1;
}

/* n texels from u,v on in 16.16; past the map it is sea for ever. */
static void cw_air_span(uint16_t *d, int n, uint32_t u, uint32_t v, uint32_t du, uint32_t dv, int k, const uint16_t *ink) {
    const CwAir *air = cw_air();
    const uint8_t *base = (const uint8_t *)air, *tiles = base + air->tiles;
    const uint16_t *map = (const uint16_t *)(base + air->level[k].map);
    unsigned w = air->level[k].w, h = air->level[k].h;
    uint32_t ue = u + du * (n - 1), ve = v + dv * (n - 1);
    if ((u >> 21) < w && (ue >> 21) < w && (v >> 21) < h && (ve >> 21) < h) {
        for (int i = 0; i < n; i++, u += du, v += dv)
            d[i] = ink[tiles[(uint32_t)map[(v >> 21) * w + (u >> 21)] << 10 | (v >> 11 & 0x3e0) | (u >> 16 & 31)]];
        return;
    }
    static const uint8_t first[4] = {0, 16, 20, 21}, turn[4] = {3, 1, 0, 0};
    for (int i = 0; i < n; i++, u += du, v += dv) {
        unsigned x = u >> 21, y = v >> 21, t = x < w && y < h ? map[y * w + x] : first[k] + (y & turn[k]) * (turn[k] + 1u) + (x & turn[k]);
        d[i] = ink[tiles[t << 10 | (v >> 11 & 0x3e0) | (u >> 16 & 31)]];
    }
}

/* An airfield lies over the coarse map where it is not clear. */
static void cw_air_field(uint16_t *d, int n, float x, float y, float dx, float dy, int f, const uint16_t *ink) {
    const CwAir *air = cw_air();
    const uint8_t *base = (const uint8_t *)air, *tiles = base + air->tiles;
    const uint16_t *map = (const uint16_t *)(base + air->field[f].map);
    int32_t u = (int32_t)((x - air->field[f].x) * 131072.f), v = (int32_t)((y - air->field[f].y) * 131072.f), du = (int32_t)(dx * 131072.f), dv = (int32_t)(dy * 131072.f);
    for (int i = 0; i < n; i++, u += du, v += dv) {
        if ((uint32_t)u >= 1280u << 16 || (uint32_t)v >= 512u << 16) continue;
        int c = tiles[(uint32_t)map[(v >> 21) * 40 + (u >> 21)] << 10 | (v >> 11 & 0x3e0) | (u >> 16 & 31)];
        if (c) d[i] = ink[c];
    }
}

typedef struct { float x, y, h, fx, fy, c, s, cx, cy; int field; } CwView; /* place, heading, tilt, where the horizon turns */

static void cw_air_row(const CwView *q, uint16_t *row, int y, int x0, int x1) {
    float dy = y + .5f - q->cy, least = q->h * CW_FOCUS / CW_FAR;
    float b0 = dy * q->c + (x0 + .5f - q->cx) * q->s; /* below the horizon, at x0 */
    int g0 = x0, g1 = x1;
    if (fabsf(q->s) < 1e-4f) { if (b0 < least) g0 = x1; }
    else {
        float at = x0 + (least - b0) / q->s;
        int cut = at < x0 ? x0 : at > x1 ? x1 : (int)at;
        if (q->s > 0) g0 = cut; else g1 = cut;
    }
    int32_t e = (int32_t)(cw_clampf(least - b0, -9000, 9000) * 65536), de = (int32_t)(-q->s * 65536);
    if (g0 >= g1) g0 = g1 = x1;
    for (int part = 0; part < 2; part++) {
        int a = part ? g1 : x0, z = part ? x1 : g0;
        int32_t up = e + de * (a - x0);
        if (!de) { uint16_t c = cw_air_sky[up < 0 ? 0 : up >> 16 > 255 ? 255 : up >> 16]; for (; a < z; a++) row[a] = c; }
        else for (; a < z; a++, up += de) row[a] = cw_air_sky[up < 0 ? 0 : up >> 16 > 255 ? 255 : up >> 16];
    }
    /* Exact every 16 pixels, straight in between, and closer where the haze changes fast; a level row is exact from end to end. */
    float slope = fabsf(q->s);
    float a = (g0 + .5f - q->cx) * q->c - dy * q->s, b = b0 + (g0 - x0) * q->s;
    float hb = q->h / (b < least ? least : b), u = q->x + (q->fx * CW_FOCUS - q->fy * a) * hb, v = q->y + (q->fy * CW_FOCUS + q->fx * a) * hb;
    for (int x = g0; x < g1;) {
        int n = !de ? x1 : b * .1f >= slope * 16 ? 16 : b * .1f <= slope * 4 ? 4 : (int)(b * .1f / slope);
        if (n > g1 - x) n = g1 - x;
        a += n * q->c;
        b += n * q->s;
        float z = hb;
        hb = q->h / (b < least ? least : b);
        z = (z + hb) * (CW_FOCUS / 2.f);
        float u2 = q->x + (q->fx * CW_FOCUS - q->fy * a) * hb, v2 = q->y + (q->fy * CW_FOCUS + q->fx * a) * hb;
        float du = (u2 - u) / n, dv = (v2 - v) / n, rough = z * z * z / (q->h * (CW_FOCUS * (float)CW_FOCUS * CW_FOCUS)); /* a pixel's size, squared */
        int k = rough < 9 ? 0 : rough < 40 ? 1 : rough < 160 ? 2 : 3;
        const uint16_t *ink = cw_air_ground[cw_air_haze(z)];
        float one = 32768.f / (1 << k);
        cw_air_span(row + x, n, (uint32_t)(int32_t)(u * one), (uint32_t)(int32_t)(v * one), (uint32_t)(int32_t)(du * one), (uint32_t)(int32_t)(dv * one), k, ink);
        if (q->field >= 0 && k == 0) cw_air_field(row + x, n, u, v, du, dv, q->field, ink);
        x += n;
        u = u2;
        v = v2;
    }
}

/* A picture that stands upright in the world: grown by scale, turned with the horizon, its foot at a,b. */
static void cw_air_sprite(const CwView *q, const uint16_t (*pane)[2], const CwSeen *s, int haze) {
    const uint8_t *base = (const uint8_t *)cw_air(), *pixels = base + s->art->pixels;
    int kind = (int)(s->art - (const CwAirArt *)(base + cw_air()->art));
    const uint16_t *dye = cw_air_dye[kind];
    static const uint16_t sieve[17] = {0xFFFF, 0xFFFE, 0xFBFE, 0xFBFA, 0xFAFA, 0xFADA, 0x7ADA, 0x7A5A, 0x5A5A, 0x5A58, 0x5258, 0x5250, 0x5050, 0x5040, 0x1040, 0x0040, 0};
    int thin = s->scale < 5 ? 0 : s->scale < 8 ? (int)((s->scale - 5) * 16 / 3) : 16; /* too close: it dissolves */
    if (thin == 16) return;
    uint16_t ink[256], low = RGB565(cw_air_low[0], cw_air_low[1], cw_air_low[2]);
    int w = s->art->w, h = s->art->h, far = haze * 255 / (CW_HAZE - 1);
    for (int i = 1; i < s->art->colors; i++) ink[i] = blend565(dye[i], low, far);
    if (kind >= CW_AIR_STAND && cw_air_tint[3] > 20) ink[1] = blend565(dye[1], low, far / 2); /* lit windows carry farther */
    float wide = w * s->scale * .5f, tall = h * s->scale, x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < 4; i++) {
        float a = s->a + (i & 1 ? wide : -wide), b = s->b - (i & 2 ? tall : 0), x = q->cx + a * q->c + b * q->s, y = q->cy - a * q->s + b * q->c;
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    float one = 1 / s->scale, du = (s->turned ? -q->c : q->c) * one, dv = q->s * one;
    int from = y0 < 0 ? 0 : (int)y0, to = y1 > C_H - 1 ? C_H - 1 : (int)y1;
    for (int y = from; y <= to; y++) {
        int l = pane[y][0], r = pane[y][1];
        if (l >= r) continue;
        if (x0 > l) l = (int)x0;
        if (x1 < r) r = (int)x1 + 1;
        float dy = y + .5f - q->cy, dx = l + .5f - q->cx;
        float u = (dx * q->c - dy * q->s - s->a + wide) * one, v = h + (dx * q->s + dy * q->c - s->b) * one;
        if (s->turned) u = w - u;
        /* Only the part of the row inside the picture. */
        float in = 0, out = r - l;
        for (int k = 0; k < 2; k++) {
            float p = k ? v : u, d = k ? dv : du, most = k ? s->rows : w;
            if (fabsf(d) < 1e-6f) { if (p < 0 || p >= most) out = 0; continue; }
            float t0 = -p / d, t1 = (most - .01f - p) / d;
            if (t0 > t1) { float swap = t0; t0 = t1; t1 = swap; }
            if (t0 > in) in = t0;
            if (t1 < out) out = t1;
        }
        int i = (int)ceilf(in), n = (int)floorf(out) + 1;
        if (n > r - l) n = r - l;
        uint16_t *d = g_fb + y * C_W + l;
        int keep = sieve[thin] >> (y & 3) * 4 & 15;
        int32_t U = (int32_t)((u + du * i) * 65536), V = (int32_t)((v + dv * i) * 65536), dU = (int32_t)(du * 65536), dV = (int32_t)(dv * 65536);
        for (; i < n; i++, U += dU, V += dV) {
            if ((uint32_t)U >= (uint32_t)w << 16 || (uint32_t)V >= (uint32_t)h << 16) continue;
            int c = pixels[(V >> 16) * w + (U >> 16)];
            if (c && (keep == 15 || keep >> ((l + i) & 3) & 1)) d[i] = ink[c];
        }
    }
}

/* Where a point of the world is on the glass; a and b are measured along and down from the tilted horizon. */
static int cw_air_point(const CwView *q, float x, float y, float z, float *a, float *b, float *far) {
    float rx = x - q->x, ry = y - q->y, ahead = rx * q->fx + ry * q->fy;
    *far = ahead;
    if (ahead < 14) return 0;
    float k = CW_FOCUS / ahead;
    *a = (-rx * q->fy + ry * q->fx) * k;
    *b = (q->h - z) * k;
    return 1;
}

static void cw_air_dot(const CwView *q, const uint16_t (*pane)[2], float a, float b, int size, uint16_t c, int glow) {
    int x = (int)(q->cx + a * q->c + b * q->s) - size / 2, y = (int)(q->cy - a * q->s + b * q->c) - size / 2;
    for (int j = -glow; j < size + glow; j++) {
        if (y + j < 0 || y + j >= C_H) continue;
        for (int i = -glow; i < size + glow; i++) {
            if (x + i < pane[y + j][0] || x + i >= pane[y + j][1]) continue;
            uint16_t *d = &g_fb[(y + j) * C_W + x + i];
            int core = i >= 0 && j >= 0 && i < size && j < size;
            *d = core ? c : blend565(*d, c, 70);
        }
    }
}

static void cw_air_stars(const CwView *q, const uint16_t (*pane)[2]) {
    int bright = cw_air_tint[3];
    if (bright < 45) return;
    for (unsigned i = 0; i < 110; i++) {
        uint32_t r = cw_mix(i * 7919u + 17);
        float side = cw_half_turn((r & 1023) * (2 * (float)M_PI / 1024) - cw.fly.turn);
        if (fabsf(side) > 1) continue;
        cw_air_dot(q, pane, tanf(side) * CW_FOCUS, -(float)(14 + (r >> 10) % 250), 1 + (r >> 20 & 7) / 6, (r >> 24 & 3) ? RGB565(196, 206, 240) : RGB565(255, 238, 200), 0);
    }
}

/* The sun goes from east to west by day, the moon by night. */
static void cw_air_sun(const CwView *q, const uint16_t (*pane)[2]) {
    int day = cw.minute >= 330 && cw.minute < 1110;
    float part = day ? (cw.minute - 330) / 780.f : ((cw.minute + 330) % 1440) / 660.f;
    float side = cw_half_turn((float)M_PI * (.5f + part) - cw.fly.turn), up = sinf(part * (float)M_PI) * 190 - 6;
    if (fabsf(side) > 1) return;
    const CwAirArt *art = (const CwAirArt *)((const uint8_t *)cw_air() + cw_air()->art) + !day;
    float edge = q->h * CW_FOCUS / CW_FAR, deep = art->h * .5f - up; /* where the ground begins, and how far under it the disc hangs */
    CwSeen disc = {0, tanf(side) * CW_FOCUS, edge + deep, 1, art, deep > 0 ? art->h - (int)deep : art->h};
    if (disc.rows > 0) cw_air_sprite(q, pane, &disc, day && up < 70 ? 9 : 0);
}

static void cw_air_lamps(const CwView *q, const uint16_t (*pane)[2]) {
    int lamp = cw_air_tint[3];
    for (int p = 0; p < CW_AIRPORTS; p++) {
        float dx = cw_port_x(p) - q->x, dy = cw_port_y(p) - q->y;
        if (dx * dx + dy * dy > 2200.f * 2200) continue;
        for (int i = -12; i <= 12; i++)
            for (int side = -1; side <= 1; side++) {
                int end = i == -12 || i == 12;
                float a, b, z;
                if (side == 0 && !end) continue;
                if (!cw_air_point(q, cw_port_x(p) + i * 20.7f, cw_port_y(p) + side * (end ? 18 : 33), 1, &a, &b, &z)) continue;
                int size = (int)cw_clampf(460 / z, 1, 5);
                uint16_t c = end ? ((i < 0) == (q->fx > 0) ? RGB565(120, 255, 150) : RGB565(255, 96, 80)) : RGB565(255, 240, 186);
                if (lamp < 25) c = end ? c : RGB565(246, 246, 232);
                cw_air_dot(q, pane, a, b, size, c, lamp > 40 ? size : 0);
            }
    }
}

static uint32_t cw_air_cell(int x, int y) { return cw_mix((uint32_t)(x + 512) << 12 ^ (uint32_t)(y + 512)); }

/* Everything upright, the farthest first. */
static void cw_air_upright(const CwView *q, const uint16_t (*pane)[2]) {
    const CwAir *air = cw_air();
    const uint8_t *base = (const uint8_t *)air;
    const CwAirArt *art = (const CwAirArt *)(base + air->art);
    const CwAirThing *thing = (const CwAirThing *)(base + air->things);
    CwSeen seen[CW_SEEN];
    int n = 0;
    for (int i = 0; i < air->thing_count && n < CW_SEEN; i++) {
        float a, b, z;
        const CwAirArt *w = &art[thing[i].art];
        float tall = w->tall * (thing[i].size & 127) * .01f;
        if (!cw_air_point(q, thing[i].x, thing[i].y, 0, &a, &b, &z) || z > 4000) continue;
        float scale = tall * CW_FOCUS / (z * w->h);
        if (tall * CW_FOCUS / z < 4 || fabsf(a) > 380 + w->w * scale) continue;
        seen[n++] = (CwSeen){z, a, b, scale, w, w->h, thing[i].size >> 7};
    }
    int gx = (int)floorf(q->x / 620), gy = (int)floorf(q->y / 620);
    float drift = g_prefs.reduce_motion ? 0 : cw.fly.flown * .03f;
    cw.fly.veil = 0;
    for (int j = -4; j <= 4; j++)
        for (int i = -4; i <= 4 && n < CW_SEEN; i++) {
            uint32_t r = cw_air_cell(gx + i, gy + j);
            if ((r & 15) > 8) continue;
            const CwAirArt *w = &art[CW_AIR_CLOUD + (r >> 4 & 255) % 6];
            float a, b, z, x = (gx + i) * 620 + (r >> 12 & 511) + drift, y = (gy + j) * 620 + (r >> 21 & 511), foot = 170 + (r >> 6 & 127) * 1.5f;
            if (!cw_air_point(q, x, y, foot, &a, &b, &z) || z > 2480) continue;
            float scale = w->tall * 1.7f * CW_FOCUS / (z * w->h);
            if (fabsf(a) > 380 + w->w * scale) continue;
            if (z < 110) { /* into the cloud */
                if (fabsf(a) < w->w * scale * .45f && b > -30 && b - w->h * scale < 30) { int v = (int)((110 - z) * 3); if (v > cw.fly.veil) cw.fly.veil = v; }
                if (z < 50) continue;
            }
            seen[n++] = (CwSeen){z, a, b, scale, w, w->h};
        }
    for (int i = 1; i < n; i++) {
        CwSeen s = seen[i];
        int j = i;
        for (; j && seen[j - 1].z < s.z; j--) seen[j] = seen[j - 1];
        seen[j] = s;
    }
    for (int i = 0; i < n; i++) { /* a cloud comes out of the haze before the last cell of clouds ends */
        int haze = cw_air_haze(seen[i].z), late = (int)((seen[i].z - 1300) * (CW_HAZE - 1) / 1180);
        cw_air_sprite(q, pane, &seen[i], seen[i].art < art + CW_AIR_STAND && late > haze ? late : haze);
    }
}

static void cw_air_needle(int x, int y, float turn, int len, uint16_t c) {
    float s = sinf(turn), k = -cosf(turn);
    for (int i = -6; i <= len; i++) {
        int w = i < len - 8 ? 3 : 2;
        fill_rect(g_fb, x + (int)lroundf(s * i) - 1, y + (int)lroundf(k * i) - 1, w, w, c);
    }
}

static int cw_air_km(int port) {
    float dx = cw_port_x(port) - cw.fly.x, dy = cw_port_y(port) - cw.fly.y;
    return (int)(sqrtf(dx * dx + dy * dy) * CW_KM / 10) * 10;
}

/* A plate with the name and the distance of an airport, over it or at the side where it is. */
static void cw_air_sign(const CuratorPalette *P, const CwView *q, int port, int slot) {
    float rx = cw_port_x(port) - q->x, ry = cw_port_y(port) - q->y;
    float ahead = rx * q->fx + ry * q->fy, side = -rx * q->fy + ry * q->fx, a = ahead > 1 ? side * CW_FOCUS / ahead : 9999;
    char km[24], text[72];
    const CwPlane *plane = &cw_planes[cw.fly.plane];
    int d = cw_air_km(port), x, y = plane->top + slot * 30, left = plane->left, right = plane->right; /* clear of ribbon, charm and struts */
    if (d >= 1000) snprintf(km, sizeof(km), cw_lang("%d.%03d km", "%d,%03d km"), d / 1000, d % 1000);
    else snprintf(km, sizeof(km), "%d km", d);
    snprintf(text, sizeof(text), "%s  %s", cw_label(&cw.pack->ports[port].name), km);
    int w = typo_measure(TYPE_META, text) + 20, out = fabsf(a) > 205;
    if (out) {
        x = side < 0 ? left : right - w - 16;
        w += 16;
    } else {
        int px = (int)(q->cx + a * q->c);
        x = px - w / 2;
        x = x < left ? left : x > right - w ? right - w : x;
        int foot = (int)(q->cy - a * q->s);
        for (int yy = y + 26; yy < foot - 4; yy += 6) cw_blend_rect(px, yy, 2, 3, P->focus, 170);
    }
    cw_blend_rect(x, y, w, 26, RGB565(16, 22, 38), 176);
    draw_role_text(g_fb, x + 10 + (out && side < 0 ? 16 : 0), y + 5, w, text, RGB565(255, 246, 214), TYPE_META);
    if (out) for (int j = 0; j < 7; j++) fill_rect(g_fb, side < 0 ? x + 6 + j : x + w - 8 - j, y + 13 - j, 2, 2 * j + 1, P->focus);
}

static void cw_air_panel(void) {
    const CwPlane *plane = &cw_planes[cw.fly.plane];
    const uint16_t *dial = plane->dial;
    const uint8_t *s = cw_air_frame() + C_H * 4 + 512;
    for (int y = 0; y < C_H; y++) s = cw_row(s, C_W, g_fb + y * C_W, 0, C_W, cw_air_cabin);
    uint16_t cream = RGB565(255, 238, 196), red = RGB565(240, 92, 62);
    const float low = -2.35f, wide = 4.7f;
    cw_air_needle(dial[0], plane->y, low + wide * cw_clampf(cw.fly.speed / (6 * plane->fast), 0, 1), 26, red);
    cw_air_needle(dial[1], plane->y, low + wide * cw_clampf((cw.fly.high - CW_SEAT) / 430, 0, 1), 26, cream);
    for (int i = 0; i < CW_AIRPORTS; i++) { /* the airports ride on the rim of the compass */
        float a = atan2f(cw_port_x(i) - cw.fly.x, cw.fly.y - cw_port_y(i)) - cw.fly.turn;
        int near = cw.fly.stage == CW_FLY_LAND ? i == cw.fly.to : i == cw.fly.aim;
        fill_rect(g_fb, dial[2] + (int)(sinf(a) * 28) - 2, plane->y - (int)(cosf(a) * 28) - 2, 5, 5, near ? RGB565(255, 206, 80) : RGB565(120, 190, 220));
    }
    cw_air_needle(dial[2], plane->y, -cw.fly.turn, 20, red);
    cw_air_needle(dial[3], plane->y, (cw.minute % 720) * (2 * (float)M_PI / 720), 16, cream);
    cw_air_needle(dial[3], plane->y, (cw.minute % 60) * (2 * (float)M_PI / 60), 25, cream);
}

static void cw_fly_draw(const CuratorPalette *P) {
    const uint16_t (*pane)[2] = (const uint16_t (*)[2])cw_air_frame();
    float calm = g_prefs.reduce_motion ? 0 : 1, bank = cw.fly.spin * 34 * calm;
    if (cw.crossing) { if (cw.crossing == CW_CROSS) { memset(g_fb, 0, sizeof(g_fb)); return; } }
    CwView q = {cw.fly.x, cw.fly.y, cw.fly.high, sinf(cw.fly.turn), -cosf(cw.fly.turn), cosf(bank), sinf(bank), C_W / 2, 158 + cw.fly.climb * 26 * calm, -1};
    float shake = cw.fly.jolt * calm;
    q.cy += shake * cw_wave(cw.anim_frame * 11) * .024f + shake * cw_wave(cw.anim_frame * 17) * .018f;
    for (int i = 0; i < CW_AIRPORTS; i++) {
        float dx = cw_port_x(i) - q.x, dy = cw_port_y(i) - q.y;
        if (dx * dx + dy * dy < 1900.f * 1900) q.field = i;
    }
    cw_air_light();
    for (int y = 0; y < C_H; y++)
        if (pane[y][0] < pane[y][1]) cw_air_row(&q, g_fb + y * C_W, y, pane[y][0], pane[y][1]);
    cw_air_stars(&q, pane);
    cw_air_sun(&q, pane);
    cw_air_lamps(&q, pane);
    cw_air_upright(&q, pane);
    if (cw.fly.veil > 0) {
        const int *low = cw_air_low;
        int v = cw.fly.veil > 215 ? 215 : cw.fly.veil;
        for (int y = 0; y < C_H; y++)
            if (pane[y][0] < pane[y][1]) cw_blend_rect(pane[y][0], y, pane[y][1] - pane[y][0], 1, RGB565((low[0] + 255) / 2, (low[1] + 255) / 2, (low[2] + 255) / 2), v);
    }
    int near = cw.fly.stage == CW_FLY_AIR ? cw_fly_near() : -1, slot = 0;
    cw.fly.aim = near;
    if (near < 0) /* the closest one that is not behind you */
        for (int i = 0; i < CW_AIRPORTS; i++) if (i != cw.fly.from && (cw.fly.aim < 0 || cw_air_km(i) < cw_air_km(cw.fly.aim))) cw.fly.aim = i;
    if (cw.fly.stage == CW_FLY_AIR)
        for (int i = 0; i < CW_AIRPORTS; i++) if (i != cw.fly.from || cw.fly.flown > 1400) cw_air_sign(P, &q, i, slot++);
    cw_air_panel();
    int aim = cw.fly.stage == CW_FLY_LAND || cw.fly.stage == CW_FLY_STOP ? cw.fly.to : cw.fly.aim;
    if (aim >= 0) {
        char line[24];
        const char *name = cw_label(&cw.pack->ports[aim].name), *cut = strstr(name, " ·");
        snprintf(line, sizeof(line), "%.*s", cut ? (int)(cut - name) : (int)strlen(name), name);
        uint16_t green = RGB565(126, 240, 188);
        int line_y = cw_planes[cw.fly.plane].y - 21;
        draw_role_text(g_fb, 320 - typo_measure(TYPE_META, line) / 2, line_y, 104, line, green, TYPE_META);
        int d = cw_air_km(aim);
        if (d >= 1000) snprintf(line, sizeof(line), cw_lang("%d.%03d km", "%d,%03d km"), d / 1000, d % 1000);
        else snprintf(line, sizeof(line), "%d km", d);
        draw_role_text(g_fb, 320 - typo_measure(TYPE_META, line) / 2, line_y + 23, 104, line, green, TYPE_META);
    }
    if (near >= 0) {
        char line[72];
        snprintf(line, sizeof(line), cw_lang("Pousar em %s", "Land at %s"), cw_label(&cw.pack->ports[near].name));
        int w = typo_measure(TYPE_META, line) + 56;
        cw_panel(P, 320 - w / 2, 307, w, 42); /* on the padding, clear of the runway ahead */
        draw_action_hint(g_fb, P, 333 - w / 2, 318, glyph_confirm(), line);
    } else if (cw.fly.stage == CW_FLY_AIR && cw.fly.flown < 1500) {
        char line[64];
        snprintf(line, sizeof(line), cw_lang("Direcional: pilotar  ·  %c: mais rápido", "D-pad: steer  ·  %c: faster"), g_prefs.swap_ab ? 'A' : 'B');
        int w = typo_measure(TYPE_META, line) + 28;
        cw_blend_rect(320 - w / 2, 313, w, 28, RGB565(16, 22, 38), 176);
        draw_role_text(g_fb, 334 - w / 2, 319, w, line, RGB565(255, 246, 214), TYPE_META);
    }
    if (cw.crossing) cw_dim(abs(cw.crossing - CW_CROSS));
    else if (cw.fly.stage == CW_FLY_STOP) cw_dim(cw.fly.wait);
    else if (cw.book) cw_book(P);
}
