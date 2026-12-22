/* Curator World CW05 — Living World Runtime:
 * - Real time-of-day NPC schedules (Vó Lia sweeps in morning, cooks at midday, plays
 *   Top Gear in afternoon, sits on her sidewalk chair people-watching in evening!)
 * - Autonomous NPC "minds" (organic destination picking, varied speeds & pauses, passersby)
 * - Live 1990s Brazilian street traffic (Corsa, Uno, Fusca, Kombi) with crosswalk yielding
 *   and glowing warm headlight cones at dusk/night!
 * - Multi-zone connected road network (Praça da Faveira <-> Av. Juarez Távora <-> Mercado)
 * - True Y-sorted foreground depth overlays + wind sway + wind/firefly/dust particles
 * One room resident at a time. Zero per-frame heap allocations. MIPS32r2 safe. */
#define CW_PACK SD_ROOT "/frogui/curator/curator_world.cwp"
#define CW_SAVE SD_ROOT "/frogui/curator/world-saturday-cw05.sav"

enum {
    CW_ROOMS       = 192,
    CW_SPRITES     = 256,  /* up to 256 total 4bpp cast frames on disk (lazy-loaded per room!) */
    CW_RES_SPRITES = 80,   /* 18 permanent Hero/Bike + 62 dynamic per-room NPC frames in RAM! */
    CW_PORTRAITS   = 16,   /* up to 16 80x80 portraits on disk (1 active lazy-loaded in RAM!) */
    CW_CARS        = 5,    /* 4 driving 90s cars + 1996 Teresina Linha 706 Bus (184x84 indexed) */
    CW_CAR_W       = 184,
    CW_CAR_H       = 84,
    CW_LANES       = 4,    /* up to 4 live traffic lanes per outdoor room */
    CW_DOORS       = 12,
    CW_SPOTS       = 24,
    CW_OVERLAYS    = 40,
    CW_LAMPS       = 12,
    CW_NODES       = 640,
    CW_GAMES       = 24,
    CW_BUS_STOPS   = 32,
    CW_MAX_COLS    = 40,
    CW_MAX_ROWS    = 30,
    CW_MAX_BG_W    = 1280,
    CW_MAX_BG_H    = 960,
    CW_BG_CAP      = 960000, /* Tile dictionary and props share the cartridge arena. */
    CW_REEL_BYTES  = 4 * 400 * 300 * 2
};

typedef struct { uint8_t pt[2], en[2]; } CwLabel;
typedef struct { CwLabel label; uint8_t action, switch_flag, alternate, pad, dest[2]; } CwChoice;
typedef struct { CwLabel speaker, text; CwChoice choice[2]; uint8_t requires_flag, grant, mask_hi, pad, fallback[2]; } CwNode;
typedef struct { uint8_t x, y, w, h, room, tx, ty, exit_dir; } CwDoor;
typedef struct {
    uint8_t x, y, w, h;
    uint8_t sprite_base, anim_kind, portrait, facing;
    uint8_t patrol_len, patrol_wait, solid, pace;  /* pace: 0=normal(20), 1=kid(13), 2=stroll(26) */
    uint8_t start_hr, end_hr, frames, identity;              /* schedule window: 0..24 (always if 0..24) */
    uint8_t patrol_x[6], patrol_y[6];
    CwLabel name;
    uint8_t node[4][2];
} CwSpot; /* 40 bytes */
typedef struct {
    uint8_t x[2], y[2], w[2], h[2];
    uint8_t sort_y[2], sway, always_over;
    uint8_t data_off[4];
} CwOverlay; /* 16 bytes */
typedef struct {
    uint8_t y[2], dir, speed, car_mask, active, closed_start, closed_end;
} CwLane; /* 8 bytes */
typedef struct {
    CwLabel name;
    uint8_t w[2], h[2];
    uint8_t cols, rows, indoor, effects;
    uint8_t bg_off[4], bg_crc[4];
    uint8_t ov_off[4], ov_bytes[4], ov_crc[4];
    uint8_t ov_count, slip_stage, rain_start, rain_end;
    uint8_t slip_x[2], slip_y[2];
    uint8_t floor[CW_MAX_ROWS][CW_MAX_COLS];
    CwDoor doors[CW_DOORS];
    CwSpot spots[CW_SPOTS];
    CwOverlay overlays[CW_OVERLAYS];
    CwLane lanes[CW_LANES];
    uint8_t lamps[CW_LAMPS][5];
} CwMap; /* fixed layout shared with build.py */
typedef struct { uint8_t indoor, parent, wind_delay, district; CwLabel name; uint8_t map_off[4], map_crc[4]; } CwRoomMeta; /* 16 bytes */
typedef struct { uint8_t games[3], social, competitive, curiosity, contact, active; } CwProfile;
typedef struct { uint16_t reply[3], reunion, rain; uint8_t cooldown, days, count; } CwMind;
typedef struct { uint32_t minute, seed; uint8_t room, last, remaining, pad; } CwFriend;
typedef struct { uint8_t room, tx, ty, dir, mins, line, pad[2]; CwLabel name, desc; } CwBusStop;
typedef struct { uint16_t palette[16]; uint8_t pixels[80][32]; } CwSprite4;   /* 2,592 B */
typedef struct { uint16_t palette[64]; uint8_t pixels[80][80]; } CwPortrait;  /* 6,528 B */
typedef struct {
    struct { uint16_t palette[64]; uint8_t pixels[CW_CAR_H][CW_CAR_W]; } cars[CW_CARS];
    CwRoomMeta meta[CW_ROOMS];
    CwNode nodes[CW_NODES];
    uint8_t games[CW_GAMES][2];
    uint8_t edition[4], room_count, spawn_x, spawn_y, spawn_dir;
    CwLabel journal[4][2];
    struct { CwLabel hint; uint8_t until; } milestones[15];
    uint8_t padding;
    uint8_t start[2], ticks, reserved, keys[8][6];
    uint8_t scores[4][388];
    uint8_t cut_off[4], cut_crc[4], holds[4];
    char strings[131072];
    uint8_t walk_frames, run_frames, bike_frames, gait_frames, features, npc_frames[3];
    struct { uint8_t id, witness, evidence, reward; } cases[CW_ROOMS];
    CwProfile profiles[256];
    CwMind minds[256];
    uint8_t flag_count, buffer_frames, start_day, capability;
    struct { uint8_t credits, capacity, days, price, count, owner, clerk, pad, games[24]; } rental;
    struct { uint8_t game, visits, hours, pad; uint16_t speaker; } invite[256];
    uint8_t bus_count, bus_pad[3];
    CwBusStop bus[CW_BUS_STOPS];
    uint8_t hist_off[4], hist_crc[4];
    uint8_t spr_off[4], spr_crc[4], spr_count[2], port_count[2];
    uint8_t port_off[4], port_crc[4];
    uint8_t play_off[4], play_crc[4];
} CwPack;
typedef struct {
    uint32_t opens, expires;
    uint8_t actor, game, ready, room;
} CwOffer;
enum { CW_OFFERS=8 };
typedef struct {
    CwOffer queue[CW_OFFERS];
    uint8_t count, visits[33], owner[CW_GAMES], paid[CW_GAMES];
} CwSocial;
typedef struct { uint32_t due[CW_GAMES]; uint8_t credits, pad[3]; } CwBag;
typedef struct {
    uint32_t visited_rooms;
    uint32_t talked_npcs;
    uint32_t achievements;
    uint16_t bike_steps, rain_steps, heat_steps, games_played;
    uint32_t visited_hi;
    uint32_t visited_ex;
    uint32_t visited_ex2;
    uint32_t owned_pirate;
    uint32_t rq_seed;
    uint16_t rq_done;
    uint8_t reais, rq_kind, rq_from, rq_to, rq_game, rq_stage;
} CwProgress;
typedef struct {
    uint32_t relics_mask;
    uint32_t xp;
    uint32_t visited_world; /* rooms 128..159 (Japan & USA expansion!) */
    uint32_t badges_mask;   /* 20 Pokémon-style Game Achievement Badges (1989..2008!) */
    uint16_t tricks, capsules;
    uint8_t  act, mood, limit, karma;
    uint8_t  radio_station, weather_override, portal_room, portal_x;
    uint8_t  portal_y, xray_on, finale_seen, letters;
} CwHistory;
typedef struct {
    uint16_t last_node;
    uint8_t visits, trust, rivalry, news, source, favorite;
    uint32_t last_chat, played;
} CwBond;
typedef struct {
    uint16_t node;
    uint8_t speaker, last_game;
    uint32_t played, suggested, news_time;
    uint8_t news, origin, reputation[3], reserved[3];
    CwBond people[256];
} CwLife;
enum { CW_CASES=48 };
typedef struct {
    uint32_t visited;
    uint8_t stage[CW_CASES];
} CwDistricts;

typedef struct { uint8_t room, x, y, dir, stage, node, choice, portrait; } CwPosition;
typedef struct {
    int x, y, prev_x, prev_y;
    int dir, step, step_max, gait;
    int patrol_idx, wait, blocked, reversed;
    uint32_t rng;
} CwNpcState;
typedef struct {
    int active, x, y, dir, speed, car_id, cooldown, stopped;
} CwCarState;

enum { CW_CROSS = 12, CW_FADE = 8 };

static struct {
    CwPack *pack;
    CwMap cur_map;
    int cur_map_room;
    uint16_t *bg;
    uint16_t *ov_buf; /* Alias inside bg, replaced on room loads. */
    CwSprite4 *spr_cache;   /* Lazy-loaded 80-slot sprite cache (0..17 Hero/Bike + 18..79 active room NPCs) */
    CwPortrait *port_cache; /* Lazy-loaded 1-slot active portrait cache */
    int16_t spr_map[CW_SPRITES];
    int port_loaded;
    int bg_w, bg_h, ov_len;
    uint32_t edition;
    CwPosition pos;
    CwNpcState npc[CW_SPOTS];
    CwCarState traffic[CW_LANES];
    int moving, step_max, gait, book, pending, failed_save;
    int crossing, held_dir, riding;
    int minute, tick, anim_frame, mute;
    uint8_t wind_delay[CW_ROOMS];
    uint32_t flags, car_rng, day, save_stamp;
    CwFriend memory[256];
    CwLife life;
    int turn, streak, last_dir, rain_events, frame_reads, bike_wait, longest_wait, hold_x;
    CwBag bag;
    CwSocial social;
    CwProgress prog;
    CwHistory hist;
    CwDistricts districts;
    int book_tab, ach_page, map_page, minimap_off;
    int hist_idx, hist_shot, hist_shot_ticks, hist_finale, hist_turbo;
    int badge_view, game_pov;
    int bus_menu, bus_idx, bus_ride, bus_dest;
    int pirate_menu, pirate_idx, pirate_haggled;
    int school_menu, school_idx, school_q;
    int active_node, tip, recommended_by, rival_score;
    int rental, rental_idx, reserved_game;
    int card, reel, elapsed;
    CwDoor door;
} cw;

static void cw_check_achievements(void);
static int cw_heat_level(const CwMap *map);
static const char *cw_weekday_short(void);
static const char *cw_weekday_full(void);
static const char *cw_weekday_vibe(void);
static int cw_popcount32(uint32_t v);
static void cw_rq_ensure_init(void);
static void cw_rq_roll(int manual);
enum { CW_ARRIVE, CW_TALK, CW_BROWSE, CW_BUY, CW_CONCERT, CW_QUIZ };
static void cw_rq_on_visit(int room, int event);
static uint8_t cw_rq_active_room(void);
static void cw_rq_describe(char *title, size_t tsz, char *hint, size_t hsz);
static void cw_ai_step_social(void);
static void cw_ai_draw_world_bubbles(const CwMap *m, int ox, int oy);
static void cw_pirate_input(void);
static void cw_pirate_draw(const CuratorPalette *P);
static void cw_school_input(void);
static void cw_school_draw(const CuratorPalette *P);
static int cw_hist_unlock_era(int idx, int show_banner);
static void cw_hist_on_enter_room(int room, int newly_visited);
static void cw_hist_open_console_shot(int console_id);
static void cw_hist_close_console_shot(void);
static int cw_hist_try_overworld_action(void);
static void cw_hist_cycle_radio(void);
static void cw_hist_activate_selected(void);
static void cw_book_history(const CuratorPalette *P);
static void cw_hist_draw_console_shot(const CuratorPalette *P);
static void cw_hist_draw_finale(const CuratorPalette *P);
static void cw_hist_draw_hud_strip(const CuratorPalette *P);
static int cw_hist_has(int idx);
static int cw_hist_next_relic(void);
static void cw_badges_sync(int announce);
static void cw_badge_award(int b, int announce);
static int cw_badge_count(void);
static int cw_badge_evolution_stage(void);
static const char *cw_badge_evo_title(int stage);
static void cw_badge_open_game_pov(int badge_idx);
static void cw_badge_close_game_pov(void);
static void cw_badge_launch_from_pov(int badge_idx);
static void cw_badge_draw_game_pov(const CuratorPalette *P);
static void cw_badges_draw_npc_strip(const char *speaker, int right_x, int y);
static void cw_book_badge_case(const CuratorPalette *P);

static const int cw_dx[] = {0, 0, 1, -1}, cw_dy[] = {1, -1, 0, 0};

static const char *cw_lang(const char *pt, const char *en) {
    return g_prefs.language == LANG_PT ? pt : en;
}
static const char *cw_string(const uint8_t *ref) {
    unsigned off = (unsigned)c3_rd16(ref) * 2u;
    return off < sizeof(cw.pack->strings) ? cw.pack->strings + off : "";
}
static const char *cw_label(CwLabel *s) {
    return cw_string(g_prefs.language == LANG_PT ? s->pt : s->en);
}
static CwMap *cw_map(void) { return &cw.cur_map; }
static int cw_is_visited(int r) {
    if (r < 0 || r >= CW_ROOMS) return 0;
    if (r < 32) return (cw.prog.visited_rooms & (1u << r)) != 0;
    if (r < 64) return (cw.prog.visited_hi & (1u << (r - 32))) != 0;
    if (r < 96) return (cw.prog.visited_ex & (1u << (r - 64))) != 0;
    if (r < 128) return (cw.prog.visited_ex2 & (1u << (r - 96))) != 0;
    if (r>=160) return (cw.districts.visited & (1u<<(r-160)))!=0;
    return (cw.hist.visited_world & (1u << (r - 128))) != 0;
}
static void cw_mark_visited(int r) {
    if (r < 0 || r >= CW_ROOMS) return;
    if (r < 32) cw.prog.visited_rooms |= (1u << r);
    else if (r < 64) cw.prog.visited_hi |= (1u << (r - 32));
    else if (r < 96) cw.prog.visited_ex |= (1u << (r - 64));
    else if (r < 128) cw.prog.visited_ex2 |= (1u << (r - 96));
    else if (r>=160) cw.districts.visited |= 1u<<(r-160);
    else cw.hist.visited_world |= (1u << (r - 128));
}
static int cw_visited_count(void) {
    return cw_popcount32(cw.prog.visited_rooms) + cw_popcount32(cw.prog.visited_hi) +
           cw_popcount32(cw.prog.visited_ex) + cw_popcount32(cw.prog.visited_ex2) +
           cw_popcount32(cw.hist.visited_world)+cw_popcount32(cw.districts.visited);
}

static uint32_t cw_rand(uint32_t *st) {
    *st = (*st) * 1664525u + 1013904223u;
    return (*st) >> 16;
}

static int cw_spot_active_now(const CwSpot *s) {
    if (!s->w) return 0;
    unsigned days=cw.pack->minds[s->identity].days;
    if ((days&127) && !(days & (1u<<((cw.day+cw.pack->start_day)%7)))) return 0;
    if (s->start_hr == 0 && (s->end_hr == 0 || s->end_hr >= 24)) return 1;
    int hr = (cw.minute / 60) % 24;
    if (s->start_hr < s->end_hr) return hr >= s->start_hr && hr < s->end_hr;
    return hr >= s->start_hr || hr < s->end_hr; /* wraps midnight e.g. 22..6 */
}

static void cw_close(void) {
    res_cover_budget = RES_COVER_BUDGET;
    free(cw.pack);
    free(cw.bg);
    free(cw.spr_cache);
    free(cw.port_cache);
    memset(&cw, 0, sizeof(cw));
}

static void cw_init_room_actors(void) {
    memset(cw.npc, 0, sizeof(cw.npc));
    memset(cw.traffic, 0, sizeof(cw.traffic));
    CwMap *m = cw_map();
    for (int i = 0; i < CW_SPOTS; i++) {
        CwSpot *s = &m->spots[i];
        cw.npc[i].x = cw.npc[i].prev_x = s->x;
        cw.npc[i].y = cw.npc[i].prev_y = s->y;
        cw.npc[i].dir = s->facing;
        cw.npc[i].step_max = cw.pack->npc_frames[s->pace < 3 ? s->pace : 0];
        cw.npc[i].wait = (i * 17) % 36;
        cw.npc[i].rng = 0x9E3779B9u ^ (uint32_t)((cw.pos.room + 1) * 131 + i * 977);
    }
    cw.car_rng ^= 0x85EBCA6Bu + (uint32_t)((cw.pos.room + 1) * 7919 + cw.minute * 53 + cw.anim_frame * 17);
    unsigned used_cars = 0;
    for (int i = 0; i < CW_LANES; i++) {
        CwLane *ln = &m->lanes[i];
        if (!ln->active) continue;
        cw.traffic[i].y = c3_rd16(ln->y);
        cw.traffic[i].dir = ln->dir; /* 0=right, 1=left */
        cw.traffic[i].speed = ln->speed ? ln->speed : 4;
        unsigned mask = ln->car_mask ? ln->car_mask : 0x0Fu;
        int start = ((mask & 16u) && !(used_cars & 16u) && (cw_rand(&cw.car_rng) % 3u) == 0u)
                    ? 4 : (int)(cw_rand(&cw.car_rng) % CW_CARS);
        int chosen = start;
        for (int k = 0; k < CW_CARS; k++) {
            int cand = (start + k) % CW_CARS;
            if ((mask & (1u << cand)) && !(used_cars & (1u << cand))) { chosen = cand; break; }
        }
        if (!(mask & (1u << chosen))) {
            for (int k = 0; k < CW_CARS; k++) if (mask & (1u << k)) { chosen = k; break; }
        }
        used_cars |= 1u << chosen;
        cw.traffic[i].car_id = chosen;
        /* Stagger lanes so varied 90s cars appear quickly in both directions */
        cw.traffic[i].active = (i == 0);
        cw.traffic[i].x = ln->dir ? cw.bg_w + CW_CAR_W : -CW_CAR_W;
        cw.traffic[i].cooldown = 35 + i * 75 + (int)(cw_rand(&cw.car_rng) % 50);
    }
}

static int cw_read_map_only(int room, CwMap *out) {
    if (!cw.pack || (unsigned)room >= cw.pack->room_count) return 0;
    const CwRoomMeta *rm = &cw.pack->meta[room];
    FILE *f = fopen(CW_PACK, "rb");
    if (!f) return 0;
    int ok = !fseek(f, (long)c3_rd32(rm->map_off), SEEK_SET) &&
             fread(out, sizeof(CwMap), 1, f) == 1 &&
             c3_crc32((uint8_t *)out, sizeof(CwMap)) == c3_rd32(rm->map_crc);
    fclose(f);
    return ok;
}

static int cw_floor_static(int room, int x, int y) {
    if ((unsigned)room >= cw.pack->room_count) return 0;
    if (room != cw.cur_map_room) {
        CwMap tmp;
        if (!cw_read_map_only(room, &tmp)) return 0;
        return (unsigned)x < tmp.cols && (unsigned)y < tmp.rows && tmp.floor[y][x];
    }
    CwMap *m = &cw.cur_map;
    return (unsigned)x < m->cols && (unsigned)y < m->rows && m->floor[y][x];
}

static int cw_npc_at(int x, int y, int ignore_idx) {
    CwMap *m = cw_map();
    for (int i = 0; i < CW_SPOTS; i++) {
        if (i == ignore_idx || !m->spots[i].sprite_base || !cw_spot_active_now(&m->spots[i])) continue;
        if (cw.npc[i].x == x && cw.npc[i].y == y) return 1;
        if (cw.npc[i].step > 0 && cw.npc[i].prev_x == x && cw.npc[i].prev_y == y) return 1;
    }
    return 0;
}

static int cw_floor(int room, int x, int y) {
    if (!cw_floor_static(room, x, y)) return 0;
    if (room == cw.pos.room && cw_npc_at(x, y, -1)) return 0;
    return 1;
}

#include "world_routes.h"
static int cw_read_room(int room) {
    cw_reset_paths();
    if ((unsigned)room >= cw.pack->room_count) return 0;
    if (cw.pack->cases[room].id>CW_CASES || cw.pack->cases[room].witness>=CW_SPOTS ||
        cw.pack->cases[room].evidence>=CW_SPOTS) return 0;
    const CwRoomMeta *rm = &cw.pack->meta[room];
    FILE *f = fopen(CW_PACK, "rb");
    if (!f) return 0;
    CwMap next_map;
    int ok = !fseek(f, (long)c3_rd32(rm->map_off), SEEK_SET) &&
             fread(&next_map, sizeof(CwMap), 1, f) == 1 &&
             c3_crc32((uint8_t *)&next_map, sizeof(CwMap)) == c3_rd32(rm->map_crc);
    if (!ok) { fclose(f); return 0; }
    CwMap *m = &next_map;
    int rw = c3_rd16(m->w), rh = c3_rd16(m->h);
    size_t bg_bytes = c3_rd32(m->ov_off) - c3_rd32(m->bg_off);
    size_t header = 512 + 2 * m->cols * m->rows;
    size_t ov_bytes = (size_t)c3_rd32(m->ov_bytes);
    if (rw < C_W || rh < C_H || rw > CW_MAX_BG_W || rh > CW_MAX_BG_H ||
        rw != m->cols * 32 || rh != m->rows * 32 || bg_bytes < header ||
        bg_bytes > CW_BG_CAP || ov_bytes > CW_BG_CAP - bg_bytes ||
        (bg_bytes - header) % 1024) { fclose(f); return 0; }
    cw.ov_buf = cw.bg + bg_bytes / 2;

    cw.frame_reads+=1+(ov_bytes>0);
    ok = !fseek(f, (long)c3_rd32(m->bg_off), SEEK_SET) &&
         fread(cw.bg, 1, bg_bytes, f) == bg_bytes &&
         c3_crc32((uint8_t *)cw.bg, bg_bytes) == c3_rd32(m->bg_crc);
    for (int i = 0; ok && i < m->cols * m->rows; i++)
        ok = cw.bg[256 + i] < (bg_bytes - header) / 1024;
    if (ok && ov_bytes > 0) {
        ok = !fseek(f, (long)c3_rd32(m->ov_off), SEEK_SET) &&
             fread(cw.ov_buf, 1, ov_bytes, f) == ov_bytes &&
             c3_crc32((uint8_t *)cw.ov_buf, ov_bytes) == c3_rd32(m->ov_crc);
    }
    /* Lazy-load ONLY the unique NPC sprites present in this room into cw.spr_cache[18..79]! */
    if (ok && cw.spr_cache) {
        for (int i = 18; i < CW_SPRITES; i++) cw.spr_map[i] = -1;
        int next_slot = 18;
        uint32_t soff = c3_rd32(cw.pack->spr_off);
        unsigned scnt = c3_rd16(cw.pack->spr_count);
        for (int i = 0; i < CW_SPOTS && next_slot < CW_RES_SPRITES; i++) {
            CwSpot *sp = &next_map.spots[i];
            if (!sp->sprite_base) continue;
            int cnt = sp->frames ? sp->frames : 1;
            for (int k = 0; k < cnt && next_slot < CW_RES_SPRITES; k++) {
                unsigned gid = (unsigned)sp->sprite_base + (unsigned)k;
                if (gid < 18 || gid >= scnt || gid >= CW_SPRITES || cw.spr_map[gid] >= 0) continue;
                if (!fseek(f, (long)(soff + gid * (uint32_t)sizeof(CwSprite4)), SEEK_SET) &&
                    fread(&cw.spr_cache[next_slot], sizeof(CwSprite4), 1, f) == 1) {
                    cw.spr_map[gid] = (int16_t)next_slot++;
                }
            }
        }
    }
    fclose(f);
    if (ok) {
        cw.cur_map = next_map;
        cw.cur_map_room = room;
        cw.bg_w = rw;
        cw.bg_h = rh;
        cw.ov_len = (int)ov_bytes;
        cw.pos.room = (uint8_t)room;
        cw_mark_visited(room);
        cw_init_room_actors();
    }
    return ok;
}

#include "world_offers.h"
#include "world_memory.h"
#include "world_life.h"

static void cw_unavailable(void) {
    cw_close();
    show_toast(cw_lang("Confira o pacote Curator World", "Check the Curator World pack"));
}

static void cw_open(void) {
    cw_close();
    /* Drop stale Home requests. World only shows one cartridge at a time. */
    res_clear_all();
    res_cover_budget = 512u * 1024u;
    FILE *f = fopen(CW_PACK, "rb");
    uint8_t hdr[12];
    cw.pack = malloc(sizeof(CwPack));
    cw.bg = malloc(CW_BG_CAP);
    cw.spr_cache = malloc(CW_RES_SPRITES * sizeof(CwSprite4));
    cw.port_cache = malloc(sizeof(CwPortrait));
    int ok = cw.pack && cw.bg && cw.spr_cache && cw.port_cache && f && fread(hdr, 1, 12, f) == 12 &&
             !memcmp(hdr, "CW05", 4) && c3_rd32(hdr + 4) == sizeof(CwPack) &&
             fread(cw.pack, sizeof(CwPack), 1, f) == 1 &&
             c3_crc32((uint8_t *)cw.pack, sizeof(CwPack)) == c3_rd32(hdr + 8);
    if (ok) {
        /* Stream permanent Hero + Bike frames (0..17) once on world open; all NPC sprites lazy-load per room! */
        uint32_t soff = c3_rd32(cw.pack->spr_off);
        unsigned scnt = c3_rd16(cw.pack->spr_count);
        unsigned hero_n = scnt < 18u ? scnt : 18u;
        for (int i = 0; i < CW_SPRITES; i++) cw.spr_map[i] = -1;
        if (hero_n && !fseek(f, (long)soff, SEEK_SET) &&
            fread(cw.spr_cache, sizeof(CwSprite4), hero_n, f) == hero_n) {
            for (unsigned i = 0; i < hero_n; i++) cw.spr_map[i] = (int16_t)i;
        } else {
            ok = 0;
        }
        cw.port_loaded = 0;
    }
    if (f) fclose(f);
    cw.cur_map_room = -1;
    if (!ok || !cw.pack->room_count || cw.pack->room_count > CW_ROOMS ||
        cw.pack->spawn_dir > 3 || !cw_floor_static(0, cw.pack->spawn_x, cw.pack->spawn_y)) {
        cw_unavailable();
        return;
    }
    cw.pack->strings[sizeof(cw.pack->strings) - 1] = 0;
    if (cw.pack->capability!=2 || cw.pack->flag_count>15 || !cw.pack->walk_frames || !cw.pack->run_frames || !cw.pack->bike_frames || !cw.pack->gait_frames) {
        cw_unavailable();
        return;
    }
    if (!cw.pack->rental.count || cw.pack->rental.count>CW_GAMES) { cw_unavailable(); return; }
    for (int i = 0; i < CW_ROOMS; i++) cw.wind_delay[i] = cw.pack->meta[i].wind_delay;
    cw.edition = c3_rd32(cw.pack->edition);
    cw_restore();
    if (!cw_read_room(cw.pos.room)) { cw_unavailable(); return; }
    cw_badges_sync(0);
    cw_check_achievements();
    nav_push(SCR_WORLD, 0);
    if (!(cw.prog.owned_pirate & (1u << 31)) && cw.pos.room == 0 && cw.pos.stage == 0) {
        show_toast(cw_lang("Missão 1: Vá à Praça do CSU encontrar o Téo — ele pegou Mortal Kombat!",
                           "Mission 1: Go to CSU Square to meet Téo — he just got Mortal Kombat!"));
    }
    curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
}

static CwDoor *cw_door(int x, int y) {
    CwMap *m = cw_map();
    for (int i = 0; i < CW_DOORS; i++) {
        CwDoor *d = &m->doors[i];
        if (d->w && x >= d->x && x < d->x + d->w && y >= d->y && y < d->y + d->h) return d;
    }
    return NULL;
}

static void cw_enter(const CwDoor *d) {
    cw.door = *d;
    cw.crossing = 2 * CW_CROSS;
    cw.held_dir = (cw_map()->indoor || cw.pack->meta[d->room].indoor) ? cw.pos.dir + 1 : 0;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void cw_cross(void) {
    if (--cw.crossing != CW_CROSS - 1) return;
    const CwDoor *d = &cw.door;
    int from_outdoor = !cw_map()->indoor;
    int from_road = from_outdoor && (cw_map()->floor[cw.pos.y][cw.pos.x] & 3) == 2;
    int was_vis = cw_is_visited(d->room);
    if (!cw_floor_static(d->room, d->tx, d->ty) || !cw_read_room(d->room)) {
        nav_pop();
        cw_unavailable();
        return;
    }
    cw.pos.room = d->room;
    int land_x = d->tx, land_y = d->ty;
    /* Preserve road-lane continuity when cruising East/West between outdoor streets! */
    if (from_road && !cw_map()->indoor && (d->exit_dir == 2 || d->exit_dir == 3)) {
        if ((cw_map()->floor[land_y][land_x] & 3) != 2) {
            for (int dy = 1; dy <= 5; dy++) {
                if (land_y + dy < cw_map()->rows && (cw_map()->floor[land_y + dy][land_x] & 3) == 2 && !cw_npc_at(land_x, land_y + dy, -1)) {
                    land_y += dy; break;
                }
                if (land_y - dy >= 0 && (cw_map()->floor[land_y - dy][land_x] & 3) == 2 && !cw_npc_at(land_x, land_y - dy, -1)) {
                    land_y -= dy; break;
                }
            }
        }
    }
    if (cw_map()->indoor || ((cw_map()->floor[land_y][land_x]&4) && cw.riding == 1)) cw.riding = 0;
    cw.pos.x = land_x;
    cw.pos.y = land_y;
    cw.pos.dir = d->exit_dir < 4 ? d->exit_dir : (d->room ? 1 : 0);
    cw_rq_on_visit(cw.pos.room, 0);
    cw_hist_on_enter_room(cw.pos.room, !was_vis);
    cw_check_achievements();
    cw_save();
}

/* Keep accidental direct allocations out of the simulation hot path. */
#define malloc(...) CW_ALLOCATION_FORBIDDEN
#define calloc(...) CW_ALLOCATION_FORBIDDEN
#define realloc(...) CW_ALLOCATION_FORBIDDEN
static void cw_update_world_life(void) {
    if (cw.book || cw.active_node || cw.crossing || cw.card) return;
    CwMap *m = cw_map();

    cw_searches=0;
    for (int i = 0; i < CW_SPOTS; i++) {
        CwSpot *s = &m->spots[i];
        CwNpcState *n = &cw.npc[i];
        if (!s->sprite_base || !cw_spot_active_now(s)) continue;
        if (s->anim_kind != 2 && s->anim_kind != 4) continue;
        if (!n->step && n->wait==0 && abs(n->x-cw.pos.x)+abs(n->y-cw.pos.y)>24 &&
            ((cw_rand(&n->rng)+i)&3)) { n->wait=3; }
        if (s->patrol_len < 2) continue;

        if (n->step > 0) {
            n->step--;
            n->gait = (n->gait + 1) % 32;
            continue;
        }
        if (n->wait > 0) {
            n->wait--;
            continue;
        }
        int tx = s->patrol_x[n->patrol_idx];
        int ty = s->patrol_y[n->patrol_idx];
        /* A vendor can wait under the awning at the first waypoint. */
        if ((cw.pack->minds[s->identity].days&128) && cw_rain(m)) {
            tx=s->patrol_x[0];
            ty=s->patrol_y[0];
            if (n->x==tx && n->y==ty) { n->wait=30; continue; }
        }
        if (n->x == tx && n->y == ty) {
            /* Autonomous decision: kids & residents organically pick their next spot & pause! */
            n->reversed=0;
            uint32_t r = cw_rand(&n->rng);
            if (s->anim_kind == 4) {
                /* Street passerby: turns around at far end after pausing briefly */
                n->patrol_idx = (n->patrol_idx + 1) % s->patrol_len;
                n->wait = 35 + (int)(r % 65);
            } else {
                n->patrol_idx=cw_next_stop(s,n,r);
                int base_w = s->patrol_wait ? s->patrol_wait : 40;
                n->wait = (base_w / 2) + (int)((r >> 5) % (uint32_t)(base_w + 30));
            }
            n->dir = 0;
            continue;
        }
        int dir = cw_route(i, tx, ty);
        if (dir == -2) continue;
        if (dir < 0) {
            n->wait=6;
            if (++n->blocked < 6) continue;
            n->blocked=n->reversed=0;
            n->patrol_idx = (n->patrol_idx + 1) % s->patrol_len;
            continue;
        }
        int nx = n->x + cw_dx[dir], ny = n->y + cw_dy[dir];
        n->blocked=0;
        n->reversed=nx==n->prev_x && ny==n->prev_y;
        n->prev_x = n->x;
        n->prev_y = n->y;
        n->x = nx;
        n->y = ny;
        n->dir = dir;
        n->step = n->step_max ? n->step_max : 18;
    }

    /* 2. Live 90s Brazilian Street Traffic! */
    int pl_x = cw.pos.x * 32 + 16;
    int pl_y = cw.pos.y * 32 + 30;
    int hr = (cw.minute / 60) % 24;
    int night_quiet = (hr >= 22 || hr < 6);
    for (int i = 0; i < CW_LANES; i++) {
        CwLane *ln = &m->lanes[i];
        CwCarState *c = &cw.traffic[i];
        if (!ln->active) continue;
        if (ln->closed_start!=ln->closed_end && (ln->closed_start<ln->closed_end ?
            hr>=ln->closed_start && hr<ln->closed_end : hr>=ln->closed_start || hr<ln->closed_end)) {
            c->active=0;
            c->cooldown=20;
            continue;
        }
        if (!c->active) {
            if (--c->cooldown <= 0) {
                c->active = 1;
                c->dir = ln->dir;
                c->x = c->dir ? cw.bg_w + CW_CAR_W / 2 + 24 : -(CW_CAR_W / 2 + 24);
                /* Pick a varied 90s car (Corsa, Uno, Fusca, Kombi) avoiding repeats & other active lanes */
                unsigned mask = ln->car_mask ? ln->car_mask : 0x0Fu;
                unsigned busy = 1u << c->car_id;
                for (int o = 0; o < CW_LANES; o++)
                    if (o != i && cw.traffic[o].active) busy |= 1u << cw.traffic[o].car_id;
                int start = ((mask & 16u) && !(busy & 16u) && (cw_rand(&cw.car_rng) % 3u) == 0u)
                    ? 4 : (int)(cw_rand(&cw.car_rng) % CW_CARS);
                int chosen = -1;
                for (int k = 0; k < CW_CARS; k++) {
                    int cand = (start + k) % CW_CARS;
                    if ((mask & (1u << cand)) && !(busy & (1u << cand))) { chosen = cand; break; }
                }
                if (chosen < 0) {
                    for (int k = 1; k <= CW_CARS; k++) {
                        int cand = (c->car_id + k) % CW_CARS;
                        if (mask & (1u << cand)) { chosen = cand; break; }
                    }
                }
                if (chosen >= 0) c->car_id = chosen;
            }
            continue;
        }
        /* Politely yield if a pedestrian is standing in the lane ahead of the car */
        c->stopped = 0;
        for (int j = -1; j < CW_SPOTS; ++j) {
            if (j >= 0 && (!m->spots[j].sprite_base || !cw_spot_active_now(&m->spots[j]))) continue;
            int x = j < 0 ? pl_x : cw.npc[j].x * 32 + 16;
            int y = j < 0 ? pl_y : cw.npc[j].y * 32 + 30;
            int ahead = (x - c->x) * (c->dir ? -1 : 1);
            int crossing=(m->floor[y/32][x/32]&3)==3;
            if (abs(y - c->y) < (crossing?96:34) && ahead > -12 &&
                ahead < CW_CAR_W / 2 + (crossing?48:24) + c->speed * 5) {
                c->stopped = 1;
                break;
            }
        }
        if (!c->stopped && !g_prefs.reduce_motion) {
            c->x += c->dir ? -c->speed : c->speed;
        }
        if ((!c->dir && c->x > cw.bg_w + CW_CAR_W) || (c->dir && c->x < -CW_CAR_W)) {
            c->active = 0;
            c->cooldown = (night_quiet ? 320 : 90) + (int)(cw_rand(&cw.car_rng) % 150);
        }
    }
}
#undef malloc
#undef calloc
#undef realloc


static CwSpot *cw_near(void) {
    CwMap *m = cw_map();
    CwSpot *near = NULL;
    int fx = cw.pos.x + cw_dx[cw.pos.dir], fy = cw.pos.y + cw_dy[cw.pos.dir];
    int f2x = cw.pos.x + 2 * cw_dx[cw.pos.dir], f2y = cw.pos.y + 2 * cw_dy[cw.pos.dir];
    for (int i = 0; i < CW_SPOTS; i++) {
        CwSpot *s = &m->spots[i];
        if (!cw_spot_active_now(s)) continue;
        int sx = s->sprite_base ? cw.npc[i].x : s->x;
        int sy = s->sprite_base ? cw.npc[i].y : s->y;
        int sw = s->sprite_base ? 1 : s->w;
        int sh = s->sprite_base ? 1 : s->h;
        if (fx >= sx && fx < sx + sw && fy >= sy && fy < sy + sh) return s;
        if (s->sprite_base && !s->patrol_len &&
            f2x >= sx && f2x < sx + sw && f2y >= sy && f2y < sy + sh) {
            near = s;
        }
        if (cw.pos.x >= sx - 1 && cw.pos.x <= sx + sw &&
            cw.pos.y >= sy - 1 && cw.pos.y <= sy + sh) {
            int cx = cw.pos.x < sx ? sx : (cw.pos.x >= sx + sw ? sx + sw - 1 : cw.pos.x);
            int cy = cw.pos.y < sy ? sy : (cw.pos.y >= sy + sh ? sy + sh - 1 : cw.pos.y);
            if (abs(cw.pos.x - cx) + abs(cw.pos.y - cy) == 1) near = s;
        }
    }
    return near;
}

#include "world_cartridge.h"

static int cw_has_flag(unsigned id) {
    return id && id <= 15 && (cw.flags & (1u << (id - 1)));
}

static int cw_spot_at(int tx, int ty) {
    CwMap *m = cw_map();
    for (int i = 0; i < CW_SPOTS; i++) {
        CwSpot *s = &m->spots[i];
        if (!cw_spot_active_now(s)) continue;
        int sx = s->sprite_base ? cw.npc[i].x : s->x;
        int sy = s->sprite_base ? cw.npc[i].y : s->y;
        int sw = s->sprite_base ? 1 : s->w;
        int sh = s->sprite_base ? 1 : s->h;
        if (tx >= sx && tx < sx + sw && ty >= sy && ty < sy + sh) return 1;
    }
    return 0;
}

static void cw_begin_node(unsigned node) {
    cw.active_node = cw.pos.node = cw.pos.choice = 0;
    for (int depth = 0; node && node < CW_NODES && depth < CW_NODES; depth++) {
        const CwNode *n = &cw.pack->nodes[node];
        /* Bit 15 selects all-of dependencies. Old records carry a single flag ID. */
        unsigned mask = ((n->mask_hi & 127u) << 8) | n->requires_flag;
        int locked = (n->mask_hi & 128) ? ((n->grant & 128) ? !(cw.flags & mask) : (cw.flags & mask)!=mask) :
                     n->requires_flag && !cw_has_flag(n->requires_flag);
        if (locked) {
            node = c3_rd16(n->fallback);
            continue;
        }
        cw.active_node = (int)node;
        cw.pos.node = node < 255u ? (uint8_t)node : 0;
        unsigned grant=n->grant & 127;
        if (grant && grant <= 15 && !cw_has_flag(grant)) {
            cw.flags |= 1u << (grant - 1);
            cw_save();
        }
        break;
    }
}

static void cw_toggle_bike(void) {
    if (!(cw.pack->features & 1) || cw_map()->indoor || (cw_map()->floor[cw.pos.y][cw.pos.x]&4)) return;
    cw.riding = cw.riding ? 0 : 1;
    cw.gait = 0;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void cw_answer(void) {
    CwChoice *c = &cw.pack->nodes[cw.active_node].choice[cw.pos.choice];
    unsigned cdest = c3_rd16(c->dest);
    if (c->action==7 || c->action==8) {
        if (c->action==7) cw_rq_on_visit(cw.pos.room,CW_BROWSE);
        cw.rental=c->action;
        cw.rental_idx=cw.reserved_game=0;
        return;
    }
    if (c->action == 11) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        if (cw_map()->indoor) {
            show_toast(cw_lang("Saia para a rua para dirigir o Corsa 96!", "Step outside to drive the 96 Corsa!"));
            return;
        }
        cw.riding = (cw.riding == 2) ? 0 : 2;
        cw.gait = 0;
        show_toast(cw.riding == 2
                   ? cw_lang("Corsa 96 ligado! X buzina · L desce do carro", "96 Corsa started! X honks · L exits car")
                   : cw_lang("Corsa 96 estacionado!", "96 Corsa parked!"));
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        return;
    }
    if (c->action == 12) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        cw_rq_ensure_init();
        cw.school_menu = 1;
        cw.school_idx = 0;
        cw.school_q = (int)((cw.day + cw.prog.rq_done) % 8u);
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        return;
    }
    if (c->action == 13) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        cw.minute = 20 * 60;
        cw.tick = 0;
        cw_rq_on_visit(cw.pos.room, CW_CONCERT);
        cw_save();
        show_toast(cw_lang("20:00 · Luzes acesas! Show ao Vivo em Teresina!", "20:00 · Spotlights on! Live Teresina Concert!"));
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        return;
    }
    if (c->action == 18) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        cw_hist_open_console_shot((int)(cdest & 3u));
        return;
    }
    if (c->action == 17) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        cw_hist_unlock_era(19, 0);
        cw.hist_finale = 1;
        cw.hist.finale_seen = 1;
        cw_save();
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        return;
    }
    if (c->action == 16) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        cw.book = 1;
        cw.book_tab = 4;
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        return;
    }
    if (c->action == 15 || c->action == 19) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        cw_badge_open_game_pov(c->action==15?3:(int)cdest);
        return;
    }
    if (c->action == 14) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        cw.bus_menu = 1;
        cw.bus_idx = 0;
        for (int i = 0; i < cw.pack->bus_count; i++) {
            if (cw.pack->bus[i].line >= 200 && cw.pack->bus[i].room != cw.pos.room) { cw.bus_idx = i; break; }
        }
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        return;
    }
    if (c->action == 10) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        cw_rq_ensure_init();
        cw.pirate_menu = 1;
        cw.pirate_idx = 0;
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        return;
    }
    if (c->action == 9) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        cw.bus_menu = 1;
        cw.bus_idx = 0;
        for (int i = 0; i < cw.pack->bus_count; i++) {
            if (cw.pack->bus[i].room != cw.pos.room) { cw.bus_idx = i; break; }
        }
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        return;
    }
    if (c->action == 6) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        cw_toggle_bike();
        return;
    }
    if (c->action >= 4) {
        int game=cw_has_flag(c->switch_flag) ? c->alternate : (int)cdest;
        if (game >= CW_GAMES) return;
        int gi = cdb3_find_id(cw_string(cw.pack->games[game]));
        if (gi < 0 || gi >= gm_count()) {
            show_toast(cw_lang("Fita ausente no catálogo", "Game missing from catalog"));
            return;
        }
        if (c->action == 4) {
            if (cw_save()) act_open_details_tab(gi, 0);
        } else {
            cw.card = gi + 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        return;
    }
    if (cdest >= CW_NODES) return;
    if (c->switch_flag && c->switch_flag<=cw.pack->flag_count)
        cw.flags |= 1u << (c->switch_flag-1);
    cw_begin_node(cdest);
    if (c->switch_flag && !c->action) cw_save();
    if (c->action) {
        cw.pos.stage = c->action;
        cw_save();
    }
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

#include "world_rental.h"
#include "world_letters.h"

static int cw_direction(void) {
    /* Most recent edge wins a chord, then retain heading while held. */
    static const int buttons[4]={FROG_BTN_DOWN,FROG_BTN_UP,FROG_BTN_RIGHT,FROG_BTN_LEFT};
    for(int i=0;i<4;i++) if (input_was_pressed(buttons[i])) return i;
    if (cw.pos.dir<4 && input_is_pressed(buttons[cw.pos.dir])) return cw.pos.dir;
    return input_is_pressed(FROG_BTN_DOWN) ? 0 : input_is_pressed(FROG_BTN_UP) ? 1 :
           input_is_pressed(FROG_BTN_RIGHT) ? 2 : input_is_pressed(FROG_BTN_LEFT) ? 3 : -1;
}

static void cw_bus_input(void);
static void cw_bus_draw_menu(const CuratorPalette *P);
static void cw_bus_draw_ride(const CuratorPalette *P);

static void cw_input(void) {
    if (cw.game_pov) {
        if (btn_back_pressed()) {
            cw_badge_close_game_pov();
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (btn_confirm_pressed()) {
            cw_badge_launch_from_pov(cw.game_pov - 1);
        } else if (input_was_pressed(FROG_BTN_RIGHT)) {
            cw.game_pov = (cw.game_pov % 20) + 1;
            cw.hist_idx = cw.game_pov - 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_LEFT)) {
            cw.game_pov = ((cw.game_pov + 18) % 20) + 1;
            cw.hist_idx = cw.game_pov - 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_L1)) {
            int idx = cw.game_pov - 1;
            int cid = (idx < 2) ? 0 : (idx < 8) ? 1 : (idx < 12) ? 2 : 3;
            if (idx == 7) cid = 0;
            cw.game_pov = 0;
            cw_hist_open_console_shot(cid);
        }
        return;
    }
    if (cw.hist_shot) {
        cw.hist_shot_ticks++;
        if (btn_back_pressed()) {
            cw_hist_close_console_shot();
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (btn_confirm_pressed() || input_was_pressed(FROG_BTN_RIGHT)) {
            cw.hist_shot = (cw.hist_shot % 4) + 1;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_LEFT)) {
            cw.hist_shot = ((cw.hist_shot + 2) % 4) + 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        return;
    }
    if (cw.hist_finale) {
        if (input_was_pressed(FROG_BTN_L1)) {
            cw.hist_finale = 0;
            cw_hist_open_console_shot(0);
        } else if (btn_confirm_pressed() || btn_back_pressed()) {
            cw.hist_finale = 0;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
        return;
    }
    if (cw.hist_turbo > 0) cw.hist_turbo--;
    if (cw.card) { cw_play_input(); return; }
    if (cw.school_menu) { cw_school_input(); return; }
    if (cw.pirate_menu) { cw_pirate_input(); return; }
    if (cw.bus_menu || cw.bus_ride) { cw_bus_input(); return; }
    if (cw.rental) { cw_rental_input(); return; }
    cw_update_world_life();
    cw_ai_step_social();
    cw.gait = (cw.moving || cw.crossing) ? (cw.gait + 1) % cw.pack->gait_frames : 0;
    int dir = cw_direction();
    if (cw.held_dir != dir + 1) cw.held_dir = 0;
    if (cw.crossing) { cw_cross(); return; }
    int a = btn_confirm_pressed(), b = btn_back_pressed();
    int y = input_was_pressed(FROG_BTN_Y) || input_was_pressed(FROG_BTN_START);
    int bike = input_was_pressed(FROG_BTN_L1);
    if (!cw.book && !cw.active_node && !cw.moving && dir<0 && input_is_pressed(FROG_BTN_X)) {
        if (++cw.hold_x==30) bike=1;
    } else cw.hold_x=0;
    if (cw.moving) {
        if (dir>=0 && dir!=cw.pos.dir && cw.moving<=3) cw.turn=dir+1;
        if (cw.moving<=cw.pack->buffer_frames && (a || b || y || bike)) cw.pending = a ? 1 : b ? 2 : y ? 3 : 4;
        if (--cw.moving) return;
        a = cw.pending == 1; b = cw.pending == 2; y = cw.pending == 3;
        if (cw.turn && dir<0) dir=cw.turn-1;
        cw.turn=0;
        bike = cw.pending == 4;
        cw.pending = 0;
    }
    if (cw.book) {
        if (input_was_pressed(FROG_BTN_UP)) {
            cw.book_tab = (cw.book_tab + 5) % 6;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        if (input_was_pressed(FROG_BTN_DOWN)) {
            cw.book_tab = (cw.book_tab + 1) % 6;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        if (cw.book_tab==5) { cw_letter_input(a,b||y); return; }
        if (cw.book_tab == 4) {
            if (input_was_pressed(FROG_BTN_RIGHT)) {
                cw.hist_idx = (cw.hist_idx + 1) % 20;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
            if (input_was_pressed(FROG_BTN_LEFT)) {
                cw.hist_idx = (cw.hist_idx + 19) % 20;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
            if (input_was_pressed(FROG_BTN_R1)) {
                cw.badge_view ^= 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return;
            }
            if (input_was_pressed(FROG_BTN_L1)) {
                int cid = (cw.hist_idx < 2) ? 0 : (cw.hist_idx < 8) ? 1 : (cw.hist_idx < 12) ? 2 : 3;
                if (cw.hist_idx == 7) cid = 0;
                cw.book = 0;
                cw_hist_open_console_shot(cid);
                return;
            }
            if (input_was_pressed(FROG_BTN_X)) {
                int nxt = cw_hist_next_relic();
                if (nxt >= 0) {
                    cw.hist_idx = nxt;
                    cw_hist_activate_selected();
                } else {
                    show_toast(cw_lang("Todas as 20 Relíquias 1989–2008 completas! Vá ao Museu!",
                                       "All 20 Relics 1989–2008 complete! Visit the Museum!"));
                }
                return;
            }
            if (a) {
                if (!cw.badge_view) cw_badge_open_game_pov(cw.hist_idx);
                else cw_hist_activate_selected();
                return;
            }
            if (b || y) { cw.book = 0; cw.failed_save = 0; }
            return;
        }
        if (cw.book_tab == 2 && (input_was_pressed(FROG_BTN_L1) || input_was_pressed(FROG_BTN_R1) ||
                                 input_was_pressed(FROG_BTN_LEFT) || input_was_pressed(FROG_BTN_RIGHT))) {
            cw.map_page ^= 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (cw.book_tab == 3 && (input_was_pressed(FROG_BTN_L1) || input_was_pressed(FROG_BTN_R1) ||
                                 input_was_pressed(FROG_BTN_LEFT) || input_was_pressed(FROG_BTN_RIGHT))) {
            cw.ach_page ^= 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else {
            if (input_was_pressed(FROG_BTN_RIGHT)) {
                if (cw.minute>=1380) cw.day++;
                cw.minute = (cw.minute + 60) % 1440;
                cw.tick = 0;
                cw_check_achievements();
            }
            if (input_was_pressed(FROG_BTN_LEFT)) {
                if (cw.minute<60 && cw.day) cw.day--;
                cw.minute = (cw.minute + 1380) % 1440;
                cw.tick = 0;
            }
            if (input_was_pressed(FROG_BTN_R1)) {
                cw.day++;
                cw.tick = 0;
                cw_check_achievements();
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
        }
        cw_dispatch_offers();
        cw_community_tick();
        if (input_was_pressed(FROG_BTN_X)) {
            if (cw.book_tab == 1) {
                cw_rq_roll(1);
                show_toast(cw_lang("Nova missão aleatória sorteada!", "Rolled a fresh random quest!"));
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            } else {
                cw.mute ^= 1;
            }
        }
        if (b || y) { cw.book = 0; cw.failed_save = 0; }
        else if (a) {
            if (cw.failed_save || cw_save()) { nav_pop(); cw_close(); }
            else cw.failed_save = 1;
        }
        return;
    }
    if (cw.active_node) {
        CwNode *n = &cw.pack->nodes[cw.active_node];
        if (cw.tip) {
            if (b) cw.tip=0;
            else if (a) {
                cw_badge_open_game_pov(cw.tip-1);
                if (cw.game_pov) cw.recommended_by=cw.life.speaker;
            } else if (input_was_pressed(FROG_BTN_X)) cw_tip_next();
            return;
        }
        if (cw.life.speaker && input_was_pressed(FROG_BTN_X)) { cw_tip_next(); return; }
        if (b) {
            cw.active_node = cw.pos.node = cw.pos.choice = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (a) cw_answer();
        else if (*cw_label(&n->choice[1].label) &&
                 (input_was_pressed(FROG_BTN_UP) || input_was_pressed(FROG_BTN_DOWN))) {
            cw.pos.choice ^= 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        return;
    }
    if (bike) { cw_toggle_bike(); return; }
    if (cw.riding == 2 && input_was_pressed(FROG_BTN_X)) {
        show_toast(cw_lang("BI-BII! Corsa 96 na avenida! (R: Trocar Rádio)", "HONK! 96 Corsa cruising! (R: Cycle Radio)"));
        curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
        return;
    }
    if (cw.riding == 2 && input_was_pressed(FROG_BTN_R1)) {
        cw_hist_cycle_radio();
        return;
    }
    if (cw.riding != 2 && input_was_pressed(FROG_BTN_X)) {
        if (cw_hist_try_overworld_action()) return;
    }
    if (input_was_pressed(FROG_BTN_R1)) { cw.minimap_off ^= 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return; }
    if (y) { cw.book = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return; }
    if (a) {
        CwSpot *s = cw_door(cw.pos.x + cw_dx[cw.pos.dir], cw.pos.y + cw_dy[cw.pos.dir]) ? NULL : cw_near();
        if (s) {
            int idx = (int)(s - cw_map()->spots);
            if (idx >= 0 && idx < CW_SPOTS && (s->anim_kind == 2 || s->anim_kind == 4))
                cw.npc[idx].dir = cw.pos.dir ^ 1;
            cw.pos.portrait = s->portrait;
            cw.life.speaker=s->identity;
            cw.tip=cw.recommended_by=0;
            cw_community_tick();
            cw_bond(s->identity);
            int visit=cw_new_visit(s);
            unsigned node = cw_greeting(s, c3_rd16(s->node[cw.pos.stage]));
            if (s->identity && s->identity < 32) cw.prog.talked_npcs |= (1u << s->identity);
            int section=cw.pack->cases[cw.pos.room].id-1;
            if (section>=0 && section<CW_CASES) {
                unsigned reward=cw.pack->cases[cw.pos.room].reward;
                uint8_t *stage=&cw.districts.stage[section];
                unsigned prior=*stage, old_balance=cw.prog.reais;
                if (idx==cw.pack->cases[cw.pos.room].witness) {
                    node=c3_rd16(s->node[*stage>=2 ? 1 : 0]);
                    if (!*stage) *stage=1;
                    else if (*stage==2) *stage=3;
                } else if (idx==cw.pack->cases[cw.pos.room].evidence) {
                    CwSpot *witness=&cw_map()->spots[cw.pack->cases[cw.pos.room].witness];
                    if (!cw_spot_active_now(witness) && (*stage==0 || *stage==2)) {
                        char note[96];
                        snprintf(note,sizeof(note),cw_lang("%s atende das %uh às %uh.","%s is here from %02u:00 to %02u:00."),
                            cw_label(&witness->name),witness->start_hr,witness->end_hr);
                        show_toast(note);
                        return;
                    }
                    if (!*stage) {
                        show_toast(cw_lang("Fale com a pessoa aqui perto.","Talk to the person nearby first."));
                        return;
                    }
                    if (*stage==1) *stage=2;
                }
                if (*stage!=prior) {
                    if (*stage==3) cw.prog.reais=old_balance+reward>255 ? 255 : old_balance+reward;
                    if (!cw_save()) {
                        if (*stage==3 && old_balance<255) cw.prog.reais=old_balance;
                        *stage=prior;
                        return;
                    }
                    if (*stage==3) show_toast(cw_lang("Pista resolvida!","Case solved!"));
                }
            }
            cw_begin_node(node);
            cw_collect_letter(idx);
            if (s->identity) cw_rq_on_visit(cw.pos.room, CW_TALK);
            cw_hist_on_enter_room(cw.pos.room, 0);
            cw_check_achievements();
            if (visit && cw_visit(s)) cw_save();
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        } else {
            CwDoor *d = cw_door(cw.pos.x + cw_dx[cw.pos.dir], cw.pos.y + cw_dy[cw.pos.dir]);
            if (d) cw_enter(d);
        }
        return;
    }
    if (dir < 0 || cw.held_dir) { cw.streak=0; return; }
    cw.pos.dir = dir;
    int tx = cw.pos.x + cw_dx[dir], ty = cw.pos.y + cw_dy[dir];
    CwDoor *d = cw_door(tx, ty);
    if (d) { cw_enter(d); return; }
    if (cw.riding && !cw_floor(cw.pos.room,tx,ty)) {
        if (++cw.bike_wait>cw.longest_wait) cw.longest_wait=cw.bike_wait;
    } else cw.bike_wait=0;
    if (!cw_floor(cw.pos.room, tx, ty)) {
        /* Stop cleanly facing interactive spots/NPCs/cars; corner-slide only around scenic obstacles */
        if (cw_spot_at(tx, ty)) return;
        static const int perp[4][2] = {{2, 3}, {2, 3}, {0, 1}, {0, 1}};
        int slid = 0;
        for (int s = 0; s < 2; s++) {
            int pd = perp[dir][s];
            int sx = cw.pos.x + cw_dx[pd], sy = cw.pos.y + cw_dy[pd];
            if (cw_floor(cw.pos.room, sx, sy) &&
                (cw_floor(cw.pos.room, sx + cw_dx[dir], sy + cw_dy[dir]) ||
                 cw_door(sx + cw_dx[dir], sy + cw_dy[dir]))) {
                cw.pos.dir = pd;
                tx = sx; ty = sy;
                slid = 1;
                break;
            }
        }
        if (!slid) return;
    }
    int run = input_is_pressed(g_prefs.swap_ab ? FROG_BTN_A : FROG_BTN_B) || input_is_pressed(FROG_BTN_X);
    cw.pos.x = tx;
    cw.pos.y = ty;
    int terrain=cw_map()->floor[ty][tx];
    if ((terrain&4) && cw.riding == 1) cw.riding=0;
    if (cw.last_dir!=cw.pos.dir) cw.streak=0;
    cw.last_dir=cw.pos.dir;
    cw.step_max=cw.riding==2?4:cw.riding?cw.pack->bike_frames:run?cw.pack->run_frames:cw.pack->walk_frames;
    if (cw.riding && cw.streak<3) cw.step_max+=(2-cw.streak);
    if (cw.streak<3) cw.streak++;
    if ((cw.hist_turbo > 0 || (cw_hist_has(2) && (run || cw.riding) && cw.streak >= 3)) && cw.step_max > 3)
        cw.step_max--;
    if (cw.hist.limit < 100 && ((cw.anim_frame & 7) == 0)) cw.hist.limit++;
    if (!(terrain&8) && cw_rain(cw_map())) cw.step_max+=((terrain&3)==2?2:1);
    if (cw.riding && cw.prog.bike_steps < 65000) cw.prog.bike_steps++;
    if (!cw_map()->indoor && cw_rain(cw_map()) && cw.prog.rain_steps < 65000) cw.prog.rain_steps++;
    if (!cw_map()->indoor && cw_heat_level(cw_map()) >= 2 && cw.prog.heat_steps < 65000) cw.prog.heat_steps++;
    cw_check_achievements();
    cw.moving = cw.step_max;
}

static void cw_shadow(int cx, int cy, int rx, int ry, int alpha) {
    if (!(cw.pack->features & 2)) return;
    if (rx <= 0 || ry <= 0 || cx + rx < 0 || cx - rx >= C_W || cy + ry < 0 || cy - ry >= C_H) return;
    int rx2 = rx * rx, ry2 = ry * ry, lim = rx2 * ry2;
    uint16_t ink = RGB565(26, 20, 34);
    for (int dy = -ry; dy <= ry; dy++) {
        int py = cy + dy;
        if ((unsigned)py >= C_H) continue;
        uint16_t *row = g_fb + py * C_W;
        int dy2_rx2 = dy * dy * rx2;
        for (int dx = -rx; dx <= rx; dx++) {
            int px = cx + dx;
            if ((unsigned)px >= C_W) continue;
            if (dx * dx * ry2 + dy2_rx2 <= lim)
                row[px] = blend565(row[px], ink, alpha);
        }
    }
}

static void cw_portrait(int pid, int x, int y) {
    unsigned pcnt = cw.pack ? c3_rd16(cw.pack->port_count) : 0;
    if (!cw.port_cache || pid < 1 || (unsigned)pid > pcnt || pid > CW_PORTRAITS) return;
    if (cw.port_loaded != pid) {
        uint32_t poff = c3_rd32(cw.pack->port_off);
        FILE *f = fopen(CW_PACK, "rb");
        if (!f) return;
        int ok = !fseek(f, (long)(poff + (uint32_t)(pid - 1) * (uint32_t)sizeof(CwPortrait)), SEEK_SET) &&
                 fread(cw.port_cache, sizeof(CwPortrait), 1, f) == 1;
        fclose(f);
        if (!ok) return;
        cw.port_loaded = pid;
    }
    for (int j = 0; j < 80; j++) {
        for (int i = 0; i < 80; i++) {
            uint8_t idx = cw.port_cache->pixels[j][i];
            uint16_t c = cw.port_cache->palette[idx & 63];
            if (c && (unsigned)(x + i) < C_W && (unsigned)(y + j) < C_H)
                g_fb[(y + j) * C_W + x + i] = c;
        }
    }
}

static void cw_character(int frame, int x, int y, int flip, int rise) {
    if (!cw.spr_cache || (unsigned)frame >= CW_SPRITES || x < -32 || x >= C_W + 32 || y < 0 || y >= C_H + 80) return;
    int slot = cw.spr_map[frame];
    if (slot < 0 || slot >= CW_RES_SPRITES) return;
    const CwSprite4 *sp = &cw.spr_cache[slot];
    cw_shadow(x, y - 3, 13, 5, 92);
    for (int j = 0; j < 80; j++) {
        int py = y + j - 80 - rise;
        if ((unsigned)py >= C_H) continue;
        for (int i = 0; i < 64; i++) {
            int px = x + i - 32;
            int sx = flip ? 63 - i : i;
            uint8_t byte = sp->pixels[j][sx >> 1];
            uint8_t idx = (sx & 1) ? (byte >> 4) : (byte & 15);
            uint16_t c = sp->palette[idx];
            if (c && (unsigned)px < C_W) g_fb[py * C_W + px] = c;
        }
    }
}

static void cw_draw_car(const CwCarState *c, int ox, int oy, int dusk) {
    if (!c->active || (unsigned)c->car_id >= CW_CARS) return;
    int sx = c->x - ox, sy = c->y - oy;
    int flip = c->dir; /* sprite faces right; flip=1 drives left! */
    int bump = (!c->stopped && ((cw.anim_frame / 5) & 1) && !g_prefs.reduce_motion) ? 1 : 0;

    /* At dusk/night, project warm golden headlight cone onto the road ahead! */
    if (dusk >= 35) {
        int front_x = flip ? sx - CW_CAR_W / 2 + 4 : sx + CW_CAR_W / 2 - 4;
        int beam_y = sy - 18;
        int dir_sign = flip ? -1 : 1;
        for (int k = 0; k < 68; k++) {
            int px = front_x + k * dir_sign;
            if ((unsigned)px >= C_W) continue;
            int spread = 6 + k / 4;
            int strength = ((68 - k) * dusk) / 140;
            for (int dy = -spread; dy <= spread; dy++) {
                int py = beam_y + dy;
                if ((unsigned)py >= C_H) continue;
                int fall = strength * (spread - abs(dy) + 1) / (spread + 1);
                if (fall < 4) continue;
                uint16_t *p = &g_fb[py * C_W + px];
                *p = blend565(*p, RGB565(255, 240, 170), fall > 125 ? 125 : fall);
            }
        }
    }

    cw_shadow(sx, sy - 6, CW_CAR_W / 2 - 14, 9, 105);

    for (int j = 0; j < CW_CAR_H; j++) {
        int py = sy + j - CW_CAR_H - bump;
        if ((unsigned)py >= C_H) continue;
        for (int i = 0; i < CW_CAR_W; i++) {
            int px = sx + i - CW_CAR_W / 2;
            uint8_t cidx = cw.pack->cars[c->car_id].pixels[j][flip ? (CW_CAR_W - 1 - i) : i];
            uint16_t col = cw.pack->cars[c->car_id].palette[cidx & 63];
            if (col && (unsigned)px < C_W) g_fb[py * C_W + px] = col;
        }
    }
}

static int cw_wind_sway(int seed);

static void cw_blit_overlay(const CwOverlay *ov, int ox, int oy, int idx) {
    int ow = c3_rd16(ov->w), oh = c3_rd16(ov->h);
    int dx = c3_rd16(ov->x) - ox;
    int wind = ov->sway ? cw_wind_sway(idx) : 0;
    int dy = c3_rd16(ov->y) - oy;
    uint32_t off = c3_rd32(ov->data_off);
    if (!ow || !oh || ow > CW_MAX_BG_W || oh > CW_MAX_BG_H || (off & 1) ||
        off > (uint32_t)cw.ov_len || 512u + (unsigned)(ow * oh) > (uint32_t)cw.ov_len - off) return;
    if (dx >= C_W + 2 || dx + ow <= -2 || dy >= C_H || dy + oh <= 0) return;
    const uint16_t *src = (const uint16_t *)((const uint8_t *)cw.ov_buf + off);
    for (int j = 0; j < oh; j++) {
        int py = dy + j;
        if ((unsigned)py >= C_H) continue;
        int row_x = dx + (j < oh/2 ? wind : j < oh*3/4 ? wind/2 : 0);
        const uint8_t *row = (const uint8_t *)(src + 256) + j * ow;
        uint16_t *dst = g_fb + py * C_W;
        for (int i = 0; i < ow; i++) {
            int px = row_x + i;
            uint16_t c = src[row[i]];
            if (c && (unsigned)px < C_W) dst[px] = c;
        }
    }
}

static void cw_panel(const CuratorPalette *P, int x, int y, int w, int h) {
    fill_rect(g_fb, x + 4, y, w - 8, h, P->canvas);
    fill_rect(g_fb, x, y + 4, w, h - 8, P->canvas);
    fill_rect(g_fb, x + 5, y + 2, w - 10, h - 4, P->text);
    fill_rect(g_fb, x + 2, y + 5, w - 4, h - 10, P->text);
    fill_rect(g_fb, x + 6, y + 4, w - 12, h - 8, P->surface);
    fill_rect(g_fb, x + 4, y + 6, w - 8, h - 12, P->surface);
}

#include "world_tips.h"
static void cw_dialogue(const CuratorPalette *P) {
    CwNode *n = &cw.pack->nodes[cw.active_node];
    if (cw.tip) { cw_draw_tip(P,n); return; }
    int opts = *cw_label(&n->choice[0].label) ? (*cw_label(&n->choice[1].label) ? 2 : 1) : 0;
    int face = cw.pos.portrait != 0, x = face ? 126 : 34;
    int option = typo_spec(TYPE_ACTION).line_h + 6;
    int text_height = draw_role_wrapped_clean(g_fb, 0, -4000, 604 - x, 5, cw_label(&n->text), 0, TYPE_BODY, 0, 0);
    int height = 54 + text_height;
    if (height < 106 && face) height = 106;
    int total = height + option * opts + 38;
    int top = face && cw.pos.y >= 9;
    int y = top ? 8 : 472 - total;
    int bottom = y + total;
    cw_panel(P, 14, y, 612, total);
    if (face) cw_portrait(cw.pos.portrait, 32, y + 14);
    draw_role_text(g_fb, x, y + 14, 340, cw_label(&n->speaker), P->accent, TYPE_ACTION);
    cw_badges_draw_npc_strip(cw_label(&n->speaker), 604, y + 14);
    draw_role_wrapped_clean(g_fb, x, y + 44, 604 - x, 5, cw_label(&n->text), P->text, TYPE_BODY, y, bottom);
    for (int i = 0; i < opts; i++) {
        int cy = y + height + i * option;
        if (cw.pos.choice == i) {
            fill_rect(g_fb, x, cy, 604 - x, option, P->raised);
            for (int j = 0; j < 6; j++) fill_rect(g_fb, x + 8 + j * 2, cy + option / 2 - 6 + j, 2, 12 - 2 * j, P->focus);
        }
        draw_role_text(g_fb, x + 28, cy + 3, 574 - x, cw_label(&n->choice[i].label),
                       cw.pos.choice == i ? P->focus : P->text, TYPE_ACTION);
    }
    int fx = draw_action_hint(g_fb, P, x, bottom - 32, glyph_confirm(), opts ? cw_lang("Escolher", "Choose") : cw_lang("Fechar", "Close"));
    if (opts) fx=draw_action_hint(g_fb,P,fx,bottom-32,glyph_back(),cw_lang("Sair","Leave"));
    if (cw.life.speaker) draw_action_hint(g_fb,P,fx,bottom-32,"X",cw_lang("Pedir dica","Game tip"));
}

static void cw_book_quests(const CuratorPalette *P);
static void cw_book_map(const CuratorPalette *P);
static void cw_book_achievements(const CuratorPalette *P);

static void cw_book(const CuratorPalette *P) {
    CwLabel *journal = cw.pack->journal[cw.pos.stage];
    cw_panel(P, 46, 62, 548, 356);
    /* Top tabs: Diário / Missões / Mapa / Troféus / 89-08 */
    static const char *tabs_pt[6] = {"Diário", "Missões", "Mapa", "Troféus", "89-08", "Cartas"};
    static const char *tabs_en[6] = {"Journal", "Quests", "Map", "Trophies", "89-08", "Letters"};
    for (int t = 0; t < 6; t++) {
        int tx = 56 + t * 67;
        int active = cw.book_tab == t;
        fill_rect(g_fb, tx, 76, 65, 24, active ? P->raised : RGB565(26, 30, 40));
        draw_role_text(g_fb, tx + 5, 80, 64, g_prefs.language == LANG_PT ? tabs_pt[t] : tabs_en[t],
                       active ? P->focus : P->text2, TYPE_META);
    }
    char clock[48];
    int hr = (cw.minute / 60) % 24;
    snprintf(clock, sizeof(clock), "%s %02d:%02d", cw_weekday_short(), hr, cw.minute % 60);
    draw_role_text(g_fb, 462, 80, 120, clock, P->focus, TYPE_META);

    if (cw.book_tab==5) {
        int i=cw_page(), found=cw.hist.letters&64;
        if (i>=CW_PAGES) {
            draw_role_text(g_fb,72,130,490,cw_lang("As duas finais","Two finals"),P->accent,TYPE_ACTION);
            const char *end=(cw.hist.letters&32)?
                cw_lang("Você cobriu o endereço. Bia confiou a você o original da fita. No museu, ela mesma narra a revanche.",
                        "You hid the address. Bia entrusted you with the original tape. She narrates the rematch at the museum."):
                cw_lang("A revista publicou o endereço. Bia pediu o original de volta. No museu, o segundo controle ficou sem legenda.",
                        "The magazine printed the address. Bia took the original back. The second controller has no caption.");
            draw_role_wrapped_clean(g_fb,72,176,490,6,end,P->text,TYPE_BODY,160,340);
        } else {
            const CwLetter *page=&cw_letters[i];
            char title[100];
            snprintf(title,sizeof(title),"%02d.%d   %s",i/2+1,i%2+1,page->place);
            draw_role_text(g_fb,72,120,498,title,P->accent,TYPE_ACTION);
            const char *line=found?cw_lang(page->pt,page->en):
                cw_lang("Procure a pista neste local. Converse ou examine o objeto indicado e volte à aba Cartas.",
                        "Talk or inspect the clue at this location, then return to Letters.");
            draw_role_wrapped_clean(g_fb,72,162,490,6,line,P->text,TYPE_BODY,150,328);
            if (found) {
                int x=draw_action_hint(g_fb,P,72,332,glyph_confirm(),i==3?cw_lang("Enviar","Send"):cw_lang("Avançar","Next"));
                if (i==3) x=draw_action_hint(g_fb,P,x,332,"L",cw_lang("Ocultar endereço","Redact"));
                draw_action_hint(g_fb,P,x,332,"X",cw_lang("Jogar","Play"));
            }
        }
        draw_action_hint(g_fb,P,72,368,glyph_back(),cw_lang("Voltar","Back"));
        return;
    }
    if (cw.book_tab == 1) {
        cw_book_quests(P);
    } else if (cw.book_tab == 2) {
        cw_book_map(P);
    } else if (cw.book_tab == 3) {
        cw_book_achievements(P);
    } else if (cw.book_tab == 4) {
        if (!cw.badge_view) cw_book_badge_case(P);
        else cw_book_history(P);
    } else {
        int music_x = draw_action_hint(g_fb, P, 66, 112, "<>", cw_lang("Hora", "Hour"));
        int day_x = draw_action_hint(g_fb, P, music_x, 112, "R", cw_lang("+1 Dia", "+1 Day"));
        draw_action_hint(g_fb, P, day_x, 112, "X", cw.mute ? cw_lang("Música off", "Muted") : cw_lang("Música on", "Music"));
        char dayline[80];
        const char *wx = cw_rain(cw_map()) ? cw_lang("Chuva de tarde", "Afternoon rain") :
                         cw_heat_level(cw_map()) >= 2 ? cw_lang("Calor 39°C", "Heat 39C") :
                         cw_lang("Brisa de Teresina", "Teresina breeze");
        snprintf(dayline, sizeof(dayline), "%s · %s %u · %s", cw_weekday_full(), cw_lang("Dia", "Day"), cw.day + 1, wx);
        draw_role_text(g_fb, 72, 148, 500, dayline, P->accent, TYPE_ACTION);
        if (!cw_map()->indoor && (cw.pack->features & 1))
            draw_action_hint(g_fb, P, 396, 178, "L", cw_lang("Bicicleta","Bicycle"));
        draw_role_text(g_fb, 72, 178, 310, cw_label(&cw_map()->name), P->text, TYPE_ACTION);
        draw_role_text(g_fb, 72, 202, 496, cw_weekday_vibe(), P->text2, TYPE_META);
        const char *task = NULL;
        for (int i = 0; i < 15; i++)
            if (cw_has_flag(i+1) && !cw_has_flag(cw.pack->milestones[i].until) &&
                *cw_label(&cw.pack->milestones[i].hint)) task = cw_label(&cw.pack->milestones[i].hint);
        draw_role_wrapped_clean(g_fb, 72, 224, 492, task ? 3 : 4, cw_label(&journal[1]), P->text, TYPE_BODY, 110, task ? 290 : 326);
        if (task) draw_role_wrapped_clean(g_fb, 72, 290, 492, 2, task, P->focus, TYPE_BODY, 288, 332);
        if (cw.social.count) {
            char note[160];
            cw_offer_note(note,sizeof(note));
            draw_role_text(g_fb,72,334,492,note,P->accent,TYPE_META);
        } else {
            char prog_line[96];
            snprintf(prog_line, sizeof(prog_line),
                     cw_lang("Explorado: %d/%d locais · Conquistas: %d/16 · Fitas jogadas: %u",
                             "Explored: %d/%d places · Trophies: %d/16 · Games opened: %u"),
                     cw_visited_count(), cw.pack->room_count,
                     cw_popcount32(cw.prog.achievements), (unsigned)cw.prog.games_played);
            draw_role_text(g_fb, 72, 336, 496, prog_line, P->accent, TYPE_META);
        }
    }
    int fx = draw_action_hint(g_fb, P, 66, 368, "^v", cw_lang("Abas", "Tabs"));
    fx = draw_action_hint(g_fb, P, fx, 368, glyph_back(), cw_lang("Voltar", "Back"));
    if (cw.book_tab == 4) {
        fx = draw_action_hint(g_fb, P, fx, 368, glyph_confirm(),
                              !cw.badge_view ? cw_lang("1ª Pessoa", "1st-Person") : cw_lang("Usar Poder", "Use Power"));
        draw_action_hint(g_fb, P, fx, 368, "R", !cw.badge_view ? cw_lang("Linha 89-08", "89-08 Era") : cw_lang("20 Insíg.", "20 Badges"));
    } else {
        draw_action_hint(g_fb, P, fx, 368, glyph_confirm(), cw.failed_save ?
                         cw_lang("Sair sem salvar", "Exit without saving") : cw_lang("Salvar e sair", "Save and exit"));
    }
}

static void cw_dim(int light) {
    if (light >= CW_FADE) return;
    for (int i = 0; i < C_W * C_H; i++) {
        unsigned c = g_fb[i];
        g_fb[i] = ((((c & 0xf81f) * light) / CW_FADE) & 0xf81f) |
                  ((((c & 0x07e0) * light) / CW_FADE) & 0x07e0);
    }
}

#include "world_atmosphere.h"
#include "world_quests.h"
#include "world_ai.h"
#include "world_hud.h"
#include "world_bus.h"
#include "world_pirate.h"
#include "world_school.h"
#include "world_history.h"
#include "world_badges.h"

static void cw_preview(const CuratorPalette *P) {
    int gi = cw.card - 1;
    cw_panel(P, 324, 26, 302, 428);
    draw_role_text(g_fb, 346, 47, 255, gm_plat_name(gi), P->accent, TYPE_ACTION);
    draw_game_cover(g_fb, P, gi, RES_VAR_CARD, 348, 82, 254, 186, 0);
    draw_role_wrapped_clean(g_fb, 346, 285, 254, 2, gm_title(gi), P->text, TYPE_SECTION, 280, 350);
    draw_action_hint(g_fb, P, 346, 365, glyph_confirm(), cw_lang("Encaixar e jogar", "Insert and play"));
    draw_action_hint(g_fb, P, 346, 404, glyph_back(), cw_lang("Voltar", "Back"));
}

typedef struct { int kind, idx, y, x, frame, flip, rise; } CwDrawItem;

static void cw_draw(const CuratorPalette *P) {
    if (!cw.pack) return;
    if (cw.game_pov) { cw_badge_draw_game_pov(P); return; }
    if (cw.hist_shot) { cw_hist_draw_console_shot(P); return; }
    if (cw.hist_finale) { cw_hist_draw_finale(P); return; }
    if (cw.bus_ride) { cw_bus_draw_ride(P); return; }
    if (cw.reel) {
        const uint16_t *frame = cw.bg + (cw.reel - 1) * 400 * 300;
        for (int y = 0; y < C_H; y++) {
            const uint16_t *row = frame + (y * 5 / 8) * 400;
            for (int x = 0; x < C_W; x++) g_fb[y * C_W + x] = row[x * 5 / 8];
        }
        if (cw.reel == 4) cw_dim(cw.pack->holds[3] - cw.elapsed);
        return;
    }

    int dir = cw.pos.dir, step = g_prefs.reduce_motion ? 0 : cw.moving;
    int smax_p = cw.step_max > 0 ? cw.step_max : cw.pack->walk_frames;
    int rem = 32 * step / smax_p;
    int px = cw.pos.x * 32 + 16 - cw_dx[dir] * rem;
    int py = cw.pos.y * 32 + 30 - cw_dy[dir] * rem;
    int light = abs(cw.crossing - CW_CROSS);
    if (!light) { memset(g_fb, 0, sizeof(g_fb)); return; }

    int max_ox = cw.bg_w > C_W ? cw.bg_w - C_W : 0;
    int max_oy = cw.bg_h > C_H ? cw.bg_h - C_H : 0;
    int ox = px - C_W / 2;
    int oy = py - C_H / 2 - (cw_map()->indoor ? 12 : 66);
    if (ox < 0) ox = 0;
    if (ox > max_ox) ox = max_ox;
    if (oy < 0) oy = 0;
    if (oy > max_oy) oy = max_oy;

    if (cw.crossing && !g_prefs.reduce_motion) {
        int advance = CW_CROSS - light;
        int shift = cw.crossing > CW_CROSS ? advance * 2 : -advance * 2;
        px += cw_dx[dir] * shift;
        py += cw_dy[dir] * shift;
    }

    CwMap *map = cw_map();
    const uint16_t *refs = cw.bg + 256;
    const uint8_t *tiles = (const uint8_t *)(refs + map->cols * map->rows);
    for (int y = 0; y < C_H; y++) {
        const uint16_t *row = refs + ((oy + y) >> 5) * map->cols;
        uint16_t *dst = g_fb + y * C_W;
        for (int x = ox; x < ox + C_W;) {
            int count = 32 - (x & 31);
            if (count > ox + C_W - x) count = ox + C_W - x;
            const uint8_t *src = tiles + 1024 * row[x >> 5] + 32 * ((oy + y) & 31) + (x & 31);
            for (int j = 0; j < count; j++) *dst++ = cw.bg[src[j]];
            x += count;
        }
    }

    if (map->slip_stage && cw.pos.stage == map->slip_stage) {
        int x = c3_rd16(map->slip_x) - ox, y = c3_rd16(map->slip_y) - oy;
        fill_rect(g_fb, x - 2, y - 2, 26, 32, RGB565(92, 49, 34));
        fill_rect(g_fb, x, y, 22, 28, RGB565(255, 240, 189));
        fill_rect(g_fb, x + 8, y - 2, 6, 6, RGB565(242, 65, 49));
        for (int j = 0; j < 3; j++) fill_rect(g_fb, x + 4, y + 9 + j * 5, 14 - 2 * j, 2, RGB565(83, 74, 100));
    }

    int tint[4];
    cw_tint(tint);

    /* Y-sorted queue: Player + scheduled NPCs + moving 90s cars + Y-sorted overlays! */
    CwDrawItem items[CW_SPOTS + CW_OVERLAYS + CW_LANES + 1];
    int nitems = 0;

    {
        int pose = 0;
        if (!g_prefs.reduce_motion && (cw.moving || cw.crossing))
            pose = (1 + 4 * cw.gait / cw.pack->gait_frames) & 3;
        int frame = (dir > 1 ? 2 : dir) * 4 + pose;
        if (cw.riding) frame = 12 + (dir > 1 ? 2 : dir) * 2 + (pose >> 1);
        int rise = !cw.riding && !(frame & 1) && (cw.moving || cw.crossing) && !g_prefs.reduce_motion;
        items[nitems++] = (CwDrawItem){0, -1, py, px, frame, dir == 3, rise};
    }

    for (int i = 0; i < CW_SPOTS; i++) {
        CwSpot *s = &map->spots[i];
        if (!s->sprite_base || !cw_spot_active_now(s)) continue;
        CwNpcState *ns = &cw.npc[i];
        int smax = ns->step_max ? ns->step_max : 18;
        int nx = ns->x * 32 + 16;
        int ny = ns->y * 32 + 30;
        if (ns->step > 0 && !g_prefs.reduce_motion) {
            nx = (ns->prev_x * 32 + 16) + ((ns->x - ns->prev_x) * 32 * (smax - ns->step)) / smax;
            ny = (ns->prev_y * 32 + 30) + ((ns->y - ns->prev_y) * 32 * (smax - ns->step)) / smax;
        }
        int frame = s->sprite_base, flip = 0, rise = 0;
        if (s->anim_kind == 1) {
            /* 4-frame sweeping with broom (Vó Lia morning!) */
            frame = s->sprite_base + ((cw.anim_frame / 16) & 3);
        } else if (s->anim_kind == 3) {
            /* 2-frame seated people-watching & waving (Vó Lia evening!) */
            frame = s->sprite_base + (((cw.anim_frame / 70) % 5 == 0) ? 1 : 0);
        } else if (s->anim_kind == 2 || s->anim_kind == 4 || (s->frames == 6 && s->facing)) {
            int facing = ns->dir < 2 ? ns->dir : 2;
            int moving = !g_prefs.reduce_motion && ns->step > 0;
            int phase = moving ? (ns->step <= smax / 2) : (facing == 2 ? 1 : 0);
            frame += facing * 2 + phase;
            flip = ns->dir == 3;
            rise = moving && ns->step > smax / 4 && ns->step <= (smax * 3) / 4;
        }
        if (frame >= s->sprite_base + s->frames || frame >= CW_SPRITES)
            frame = s->sprite_base;
        items[nitems++] = (CwDrawItem){0, i, ny, nx, frame, flip, rise};
    }

    for (int i = 0; i < CW_LANES; i++) {
        if (cw.traffic[i].active)
            items[nitems++] = (CwDrawItem){2, i, cw.traffic[i].y, 0, 0, 0, 0};
    }

    for (int i = 0; i < map->ov_count && i < CW_OVERLAYS; i++) {
        if (!map->overlays[i].always_over)
            items[nitems++] = (CwDrawItem){1, i, c3_rd16(map->overlays[i].sort_y), 0, 0, 0, 0};
    }

    for (int i = 1; i < nitems; i++) {
        CwDrawItem key = items[i];
        int j = i - 1;
        while (j >= 0 && items[j].y > key.y) { items[j + 1] = items[j]; j--; }
        items[j + 1] = key;
    }
    for (int i = 0; i < nitems; i++) {
        if (items[i].kind == 0) {
            if (items[i].idx == -1 && cw.riding == 2) {
                /* Render player driving the real 1996 Silver Corsa! */
                CwCarState pcar = {1, items[i].x, items[i].y + 10, (cw.pos.dir == 3 || cw.pos.dir == 1) ? 1 : 0, 4, 0, 0, !cw.moving};
                cw_draw_car(&pcar, ox, oy, tint[3]);
            } else {
                cw_character(items[i].frame, items[i].x - ox, items[i].y - oy, items[i].flip, items[i].rise);
            }
        } else if (items[i].kind == 1)
            cw_blit_overlay(&map->overlays[items[i].idx], ox, oy, items[i].idx);
        else
            cw_draw_car(&cw.traffic[items[i].idx], ox, oy, tint[3]);
    }

    /* Always-over swaying tree canopies & counters */
    for (int i = 0; i < map->ov_count && i < CW_OVERLAYS; i++) {
        if (map->overlays[i].always_over)
            cw_blit_overlay(&map->overlays[i], ox, oy, i);
    }

    cw_draw_wind_and_particles(map, ox, oy);
    cw_light(ox, oy);
    cw_ai_draw_world_bubbles(map, ox, oy);
    if (cw.crossing) { cw_dim(light); return; }

    /* Subtle exit chevron for interior bottom doors & street edge connectors */
    if (!cw.active_node && !cw.book && !cw.card) {
        for (int i = 0; i < CW_DOORS; i++) {
            CwDoor *door = &map->doors[i];
            if (!door->w) continue;
            if (map->indoor && door->y >= 12) {
                int x = door->x * 32 + door->w * 16 - ox;
                for (int j = 0; j < 6; j++) fill_rect(g_fb, x - 12 + 2 * j, 450 + 2 * j, 26 - 4 * j, 8, P->canvas);
                for (int j = 0; j < 5; j++) fill_rect(g_fb, x - 9 + 2 * j, 452 + 2 * j, 20 - 4 * j, 2, P->focus);
            } else if (!map->indoor && cw.pack->meta[door->room].indoor) {
                /* A brass threshold identifies accessible doors without floating labels. */
                int x = door->x * 32 + door->w * 16 - ox;
                int y = (door->y+1)*32 - oy;
                if (x>=20 && x<C_W-20 && y>0 && y<C_H-7) {
                    fill_rect(g_fb,x-19,y,38,5,RGB565(102,59,41));
                    fill_rect(g_fb,x-17,y+1,34,2,RGB565(250,193,94));
                }
            } else if (!map->indoor && (door->x <= 2 || door->x >= map->cols - 3)) {
                /* Gentle pulsing street-edge arrow showing the road continues East/West! */
                int cy = door->y * 32 + door->h * 16 - oy;
                int pulse = ((cw.anim_frame / 18) & 1) * 3;
                if (cy > 40 && cy < C_H - 40) {
                    if (door->x <= 2 && ox <= 32) {
                        int ax = 12 - pulse;
                        for (int j = 0; j < 7; j++) fill_rect(g_fb, ax + j * 2, cy - j * 2, 3, j * 4 + 2, P->focus);
                    } else if (door->x >= map->cols - 3 && ox >= max_ox - 32) {
                        int ax = C_W - 14 + pulse;
                        for (int j = 0; j < 7; j++) fill_rect(g_fb, ax - j * 2, cy - j * 2, 3, j * 4 + 2, P->focus);
                    }
                }
            } else if (!map->indoor && door->h == 1 && (door->y <= 11 || door->y >= map->rows - 2)) {
                /* Gentle pulsing UP/DOWN cross-street arrow leading North (behind) or South (below)! */
                int cx = door->x * 32 + door->w * 16 - ox;
                int pulse = ((cw.anim_frame / 18) & 1) * 3;
                if (cx > 36 && cx < C_W - 36) {
                    if (door->y <= 11) {
                        int ay = door->y * 32 - oy - 6 - pulse;
                        if (ay >= 10 && ay < C_H - 40) {
                            for (int j = 0; j < 6; j++)
                                fill_rect(g_fb, cx - j * 2 - 1, ay + j * 2, j * 4 + 3, 2, P->focus);
                        }
                    } else if (oy >= max_oy - 32) {
                        int ay = C_H - 14 + pulse;
                        for (int j = 0; j < 6; j++)
                            fill_rect(g_fb, cx - j * 2 - 1, ay - j * 2, j * 4 + 3, 2, P->focus);
                    }
                }
            }
        }
    }

    if (cw.card) { cw_preview(P); return; }
    if (cw.school_menu) { cw_school_draw(P); return; }
    if (cw.pirate_menu) { cw_pirate_draw(P); return; }
    if (cw.bus_menu) { cw_bus_draw_menu(P); return; }
    if (cw.book) { cw_book(P); return; }
    if (cw.rental) { cw_rental_draw(P); return; }
    if (cw.active_node) { cw_dialogue(P); return; }

    /* Compact bottom-right cartographic radar outdoors (toggle with R / E) */
    cw_draw_minimap(P);

    /* Top-left compact RPG Chronicle HUD Strip (LV, ★ Relics, R$, FF7 Limit, X-Ray/Colossus Guide!) */
    cw_hist_draw_hud_strip(P);

    /* Top-right Weekday, Clock, Weather & Location Pill */
    {
        char badge[84];
        const char *wx = cw_rain(map) ? cw_lang(" · Chuva", " · Rain") :
                         cw_heat_level(map) >= 2 ? cw_lang(" · 39°C", " · 39C") : "";
        snprintf(badge, sizeof(badge), "%s %02d:%02d%s · %s",
                 cw_weekday_short(), cw.minute / 60, cw.minute % 60, wx, cw_label(&map->name));
        int bw = typo_measure(TYPE_META, badge) + 34;
        if (bw > C_W - 24) bw = C_W - 24;
        cw_panel(P, C_W - bw - 12, 10, bw, 34);
        draw_role_text(g_fb, C_W - bw + 1, 18, bw - 24, badge, P->text, TYPE_META);
    }

    /* Bottom-left contextual prompt */
    CwSpot *spot = cw_near();
    CwDoor *door = cw_door(cw.pos.x + cw_dx[dir], cw.pos.y + cw_dy[dir]);
    if (door) spot = NULL;
    const char *label = cw_lang("Caderno", "Notebook");
    int bike_hint = cw.riding && !spot && !door;
    if (bike_hint) label = cw.riding == 2 ? cw_lang("Sair do Corsa (X: Buzina)", "Exit Car (X: Honk)") : cw_lang("Descer", "Dismount");
    if (spot) label = cw_label(&spot->name);
    else if (door && door->room < cw.pack->room_count) label = cw_label(&cw.pack->meta[door->room].name);
    int w = typo_measure(TYPE_META, label) + 56;
    int y = py - oy > 396 && px - ox < w + 28 ? 54 : 426;
    cw_panel(P, 12, y, w, 42);
    draw_action_hint(g_fb, P, 25, y + 11, spot || door ? glyph_confirm() : bike_hint ? "L" : "Y", label);
}
