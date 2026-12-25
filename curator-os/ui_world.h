/* Curator World CW05 — Living World Runtime:
 * - Real time-of-day NPC schedules (Vó Lia sweeps in morning, cooks at midday, plays
 *   Top Gear in afternoon, sits on her sidewalk chair people-watching in evening!)
 * - Autonomous NPC "minds" (organic destination picking, varied speeds & pauses, passersby)
 * - Live 1990s Brazilian street traffic (Corsa, Uno, Fusca, Kombi) with crosswalk yielding
 *   and glowing warm headlight cones at dusk/night!
 * - Multi-zone connected road network (Praça da Faveira <-> Av. Juarez Távora <-> Mercado)
 * - True Y-sorted foreground depth overlays + wind sway + wind/firefly/dust particles
 * Streets joined side by side are one land: the nine maps around the player are resident, the pictures
 * stay on the card. Zero per-frame heap allocations. MIPS32r2 safe. */
#define CW_PACK SD_ROOT "/frogui/curator/curator_world.cwp"
#define CW_SAVE SD_ROOT "/frogui/curator/world-saturday-cw05.sav"

enum {
    CW_ROOMS       = 640,
    CW_NOWHERE     = 65535, /* a room number that names none; behind a gate it is the plane */
    CW_SPRITES     = 256,  /* up to 256 total 4bpp cast frames on disk (lazy-loaded per room!) */
    CW_RES_SPRITES = 80,   /* 18 permanent Hero/Bike + 62 dynamic per-room NPC frames in RAM! */
    CW_PORTRAITS   = 16,   /* up to 16 80x80 portraits on disk (1 active lazy-loaded in RAM!) */
    CW_CARS        = 48,   /* every paint of every model, unused slots stay empty */
    CW_CAR_BYTES   = 557056,
    CW_CAR_SHADE   = 63,   /* palette index of the shadow under a car */
    CW_BUS         = 4,    /* family of the 1996 Teresina Linha 706 bus */
    CW_LANES       = 4,    /* up to 4 live traffic lanes per outdoor room */
    CW_TRAFFIC     = 2 * CW_LANES,
    CW_DOORS       = 16,
    CW_SPOTS       = 40,   /* residents and objects of a room, then the passers-by of the moment */
    CW_OVERLAYS    = 64,
    CW_LAMPS       = 12,
    CW_PANES       = 128,     /* lit windows of a room, */
    CW_PANE_BYTES  = 16384,   /* what they take in the file, */
    CW_GLASS       = 40960,   /* and their pixels in one view */
    CW_NODES       = 1280,
    CW_GAMES       = 24,   /* can be rented, owned and reserved */
    CW_TITLES      = 240,  /* can be played where they stand */
    CW_CABINETS    = 24,
    CW_REELS       = 10,   /* one cartridge scene per console */
    CW_BUS_STOPS   = 32,
    CW_AIRPORTS    = 3,
    CW_MAX_COLS    = 40,
    CW_MAX_ROWS    = 30,
    CW_MAX_BG_W    = 1760,
    CW_MAX_BG_H    = 1120,
    CW_HEAD        = 12,      /* Magic, size and check sum before the catalogue. */
    CW_HERE        = 4,       /* your street among the nine of the land: the middle one */
    CW_REEL_BYTES  = 4 * 400 * 300 * 2
};

typedef struct { uint8_t pt[2], en[2]; } CwLabel;
typedef struct { CwLabel label; uint8_t action, switch_flag, alternate, pad, dest[2]; } CwChoice;
typedef struct { CwLabel speaker, text; CwChoice choice[2]; uint8_t requires_flag, grant, mask_hi, pad, fallback[2]; } CwNode;
typedef struct { uint8_t x, y, w, h; uint16_t room; uint8_t tx, ty, exit_dir, pad; } CwDoor;
typedef struct {
    uint8_t x, y, w, h;
    uint8_t sprite_base, anim_kind, portrait, facing;
    uint8_t patrol_len, patrol_wait, days, pace;  /* days: bit 0 is Monday, 0=every day. pace: 0=normal, 1=kid, 2=stroll */
    uint8_t start_hr, end_hr, frames, identity;              /* schedule window: 0..24 (always if 0..24) */
    uint8_t patrol_x[6], patrol_y[6];
    CwLabel name;
    uint8_t node[4][2];
} CwSpot; /* 40 bytes */
typedef struct {
    uint8_t x[2], y[2], w[2], h[2];
    uint8_t sort_y[2], sway, always_over;  /* sway: half the height of the bare trunk, +128 sheds petals */
    uint8_t data_off[4];
} CwOverlay; /* 16 bytes */
typedef struct {
    uint8_t y[2], dir, speed, families, active, closed_start, closed_end;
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
    uint8_t rivers[4][5]; /* tiles x, y, w, h and 1 for clear or 2 for muddy water */
    uint8_t cabinets[CW_CABINETS][3]; /* where the controls are, in fives of pixels, and the title + 1 */
    uint16_t near[4]; /* the street that goes on past each side + 1, 0 for none, in the order of cw_dx */
    uint8_t pn_bytes[4]; /* the windows that light up at night: the last of ov_bytes, CwPane after CwPane, sorted by owner */
} CwMap; /* fixed layout shared with build.py */
typedef struct {
    uint8_t x[2], y[2], count[2], w, h;
    uint8_t foot;     /* rows down to the street it throws light on, 0 for none */
    uint8_t owner;    /* the overlay it is part of, CW_OVERLAYS for the ground */
    uint8_t light;    /* 0 a lamp behind glass, 1 a lit room, 2 a television, then three bits for when it goes on and three for off */
    uint8_t pad;
    uint8_t strip[][4]; /* row, column, columns, rows */
} CwPane; /* 12 bytes and the strips, windows.py */
typedef struct {
    int room;  /* -1 for none */
    int whole; /* its pictures have been read once and are good: nothing is drawn before that */
    int unit;  /* how far that has come */
    uint32_t crc;
    CwMap map;
} CwSection;
typedef struct { uint8_t indoor /* 2: a home, 3: a small shop, both lent to many doors */, wind_delay, region, pad; uint16_t parent; CwLabel name; uint8_t map_off[4], map_crc[4]; } CwRoomMeta; /* 18 bytes */
typedef struct { uint8_t games[3], social, competitive, curiosity, contact, style; } CwProfile;
typedef struct { uint16_t reply[3], reunion, rain; uint8_t cooldown, days, count; } CwMind;
typedef struct { uint32_t minute, seed; uint16_t room; uint8_t last, remaining; } CwFriend;
typedef struct { uint16_t room; uint8_t tx, ty, dir, mins, line, pad; CwLabel name, desc; } CwBusStop;
typedef struct { uint16_t x, y, room; uint8_t tx, ty, dir, pad; CwLabel name; uint8_t spare[2]; } CwAirport; /* the runway in tiles of the sea map, and where one gets off */
enum { CW_TALES=32, CW_TALE_STEPS=8, CW_LINES=512 };
typedef struct {
    uint16_t room, room2; /* the second place is CW_NOWHERE when there is only one */
    uint8_t spot, start_hr, end_hr, need, minutes, fork, who; /* spot 255 opens on arrival, fork names the step whose second answer selects alt */
    uint8_t spot2, node[2], alt[2];
    CwLabel hint;
    uint8_t play, pad; /* a game to launch first */
} CwTaleStep; /* 22 bytes */
typedef struct {
    CwLabel name;
    uint8_t count, letters, after, reais, friend, trust, pad[2];
    CwTaleStep step[CW_TALE_STEPS];
} CwTale; /* 188 bytes */
typedef struct { uint8_t who, style, region, from, to, answer, after, near, game, pad, node[2], when[4]; } CwTalk; /* 16 bytes */
enum { CW_DAY, CW_NIGHT, CW_INDOOR, CW_RAIN, CW_JAPAN, CW_USA, CW_FORRO, CW_SONGS, CW_PHRASES=6 }; /* order of music.json */
typedef struct { uint8_t lead[32], second[32], chord[8]; } CwPhrase;  /* four bars of eight steps */
typedef struct {
    uint8_t step[2], length, swing, voice[4], order[16], hand[8], drum[8];
    CwPhrase phrase[CW_PHRASES];
} CwScore; /* 472 bytes */
typedef struct { uint16_t palette[16]; uint8_t pixels[80][32]; } CwSprite4;   /* 2,592 B */
typedef struct { uint16_t palette[64]; uint8_t pixels[80][80]; } CwPortrait;  /* 6,528 B */
typedef struct { uint16_t palette[64]; uint8_t w, h, ax, ay, lamp[2][2], wheel[2][2], off[4]; } CwCarArt; /* 144 B, anchor is the middle of the wheels */
typedef struct {
    CwCarArt cars[CW_CARS][2]; /* driving west, driving east */
    uint8_t car_family[CW_CARS], car_pixels[CW_CAR_BYTES];
    CwRoomMeta meta[CW_ROOMS];
    CwNode nodes[CW_NODES];
    uint8_t games[CW_TITLES][2];
    uint8_t edition[4];
    uint16_t room_count;
    uint8_t spawn_x, spawn_y, spawn_dir, spawn_pad;
    CwLabel journal[4][2];
    struct { CwLabel hint; uint8_t until; } milestones[15];
    uint8_t padding;
    uint8_t start[2], ticks, reserved, keys[8][6];
    CwScore scores[CW_SONGS];
    uint8_t live[4]; /* who plays the last song in person, and after which tale */
    uint8_t cut_off[CW_REELS][4], cut_crc[CW_REELS][4], holds[4];
    char strings[1048576]; /* references count units of 16 bytes */
    uint8_t walk_frames, run_frames, bike_frames, gait_px, features, npc_frames[3];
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
    uint16_t exits[CW_ROOMS][CW_DOORS + 4]; /* destination room + 1, zero when unused; the joined sides come last */
    CwTale tales[CW_TALES];
    CwTalk talk[CW_LINES];
    uint8_t folk_off[4], folk_len[4], folk_crc[4];
    CwAirport ports[CW_AIRPORTS];
    uint8_t air_off[4], air_len[4], air_crc[4];
} CwPack;
typedef struct CwFolk CwFolk; /* world_folk.h */
typedef struct { uint16_t tone[28]; uint8_t who, shape, size, head, gait, worn, extra[5][3]; } CwLook;
typedef struct {
    uint32_t opens, expires;
    uint8_t actor, game, ready, pad;
    uint16_t room, spare;
} CwOffer;
enum { CW_OFFERS=8 };
typedef struct {
    CwOffer queue[CW_OFFERS];
    uint8_t count, visits[33], owner[CW_GAMES], paid[CW_GAMES];
} CwSocial;
typedef struct { uint32_t due[CW_GAMES]; uint8_t credits, pad[3]; } CwBag;
typedef struct {
    uint8_t visited[CW_ROOMS / 8];
    uint32_t talked_npcs;
    uint32_t achievements;
    uint16_t bike_steps, rain_steps, heat_steps, games_played;
    uint32_t owned_pirate;
    uint32_t rq_seed;
    uint16_t rq_done, rq_from, rq_to;
    uint8_t reais, rq_kind, rq_game, rq_stage, pad[2];
} CwProgress;
typedef struct {
    uint32_t relics_mask;
    uint32_t xp;
    uint32_t badges_mask;   /* 20 Pokémon-style Game Achievement Badges (1989..2008!) */
    uint16_t tricks, capsules, portal_room;
    uint8_t  act, mood, limit, karma;
    uint8_t  radio_station, weather_override, portal_x, portal_y;
    uint8_t  xray_on, finale_seen, letters, pad[3];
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
typedef struct { uint8_t stage[CW_CASES]; } CwDistricts;

typedef struct {
    uint8_t step[CW_TALES], pick[CW_TALES];
    uint16_t mark[CW_TALES];
    uint8_t heard[CW_LINES/8], track, pad;
} CwErrands;
typedef struct { uint16_t room; uint8_t x, y, dir, stage, node, choice, portrait, pad; } CwPosition;
typedef struct {
    int x, y, prev_x, prev_y;
    int dir, step, step_max, gait;
    int patrol_idx, wait, blocked, reversed;
    int back, away, kerb;  /* on an errand: which way along it, time left behind a door, time spent at the kerb */
    uint32_t rng;
} CwNpcState;
typedef struct {
    int active, x, y, dir, speed, car_id, cooldown, stopped;
    int guest; /* on a lane of the street left behind */
} CwCarState;

enum { CW_CROSS = 12, CW_FADE = 8 };
enum { CW_FLY_ROLL = 1, CW_FLY_AIR, CW_FLY_LAND, CW_FLY_STOP,
       CW_SKY_W = 7 * CW_MAX_COLS * 32, CW_SKY_H = 4 * CW_MAX_ROWS * 32,
       CW_FOCUS = 420, CW_FAR = 4200,        /* how strong the lens is, and where the haze swallows everything */
       CW_SEAT = 11, /* eyes above the runway */ CW_HAZE = 32, CW_SEEN = 320, CW_AIR_ART = 44, CW_AIR_CLOUD = 2, CW_AIR_STAND = 8, /* sun, moon, six clouds, then what stands on the ground */ CW_KM = 4 };
/* Somebody the player has given an answer to: who, to which question, on which day. Kept with the game. */
enum { CW_PEOPLE = 256, CW_LATELY = 48 };
typedef struct { uint16_t who, key, day; uint8_t answer, met; } CwMet;

static struct {
    CwPack *pack;           /* the head of the file, private: what the game writes there never reaches the card */
    const uint8_t *file;    /* the whole pack, mapped once and read-only */
    size_t file_len;
    FILE *disc;
    CwSection land[9];      /* rows from north to south, each from west to east */
    uint16_t *shots;        /* four 400x300 pictures, only while they are shown */
    CwSprite4 *spr_cache;   /* Lazy-loaded 80-slot sprite cache (0..17 Hero/Bike + 18..79 active room NPCs) */
    CwPortrait *port_cache; /* Lazy-loaded 1-slot active portrait cache */
    int16_t spr_map[CW_SPRITES];
    int port_loaded;
    int bg_w, bg_h, view_x, view_y;
    int slack_x, slack_y;   /* what the window still has to catch up after a step into the next street */
    int seam_x, seam_y;     /* how far the land has moved under the rain and the fireflies */
    int save_due;
    CwFolk *folk;
    CwLook look[CW_SPOTS];
    uint16_t passer[CW_SPOTS]; /* entry in the crowd table + 1 for borrowed spots */
    uint16_t citizen[CW_SPOTS]; /* who that is: world_people.h */
    CwMet met[CW_PEOPLE];
    /* A talk with a passer-by, and somebody the player was asked to find: where, until when and for whom. */
    uint16_t sought, sought_room, sender, found, talker, called, lately[CW_LATELY];
    unsigned sought_until;
    int turns, asking, kin, lately_at, stood, last_game, verdicts, hailed, tongue, told, talk_day;
    unsigned page;
    struct { int slot, time, rest, asked, pet, petted, last, last_welcome, x, y; char text[256], from[64]; } say; /* slot -1: a voice from a house */
    uint32_t edition;
    CwPosition pos;
    CwNpcState npc[CW_SPOTS];
    CwCarState traffic[CW_TRAFFIC];
    int moving, step_max, gait, foot, book, pending, failed_save;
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
    CwErrands errands;
    /* What residents notice about the player. Kept for the session only. */
    uint8_t chat[256], said[32];
    uint16_t recent[16];
    int recent_at, line, line_score, here, came, wet, raining, neighbor;
    unsigned since, then;
    int first;
    int tale_row, quest_page, book_tab, ach_page, map_page, minimap_off;
    int hist_idx, hist_shot, hist_shot_ticks, hist_finale, hist_turbo;
    int badge_view, game_pov;
    int bus_menu, bus_idx, bus_ride, bus_dest;
    int air_proved; /* the flight's part of this pack was read and is whole */
    struct {
        int plane, stage, from, to, aim, back, lift, step, wait, veil, chirp;
        float x, y, high, turn, spin, climb, speed, jolt, flown, minutes, left, final, leg[4];
    } fly; /* never saved: whoever stops in the air stands at the airport of departure again */
    int pirate_menu, pirate_idx, pirate_haggled;
    int school_menu, school_idx, school_q;
    int active_node, tip, recommended_by, rival_score;
    int rental, rental_idx, reserved_game;
    unsigned arrived;               /* the arrival scene already shown on this tile */
    int card, reel, elapsed, coin;  /* coin: the card was opened at an arcade cabinet */
    int way_key, way_door, way_hops;
    CwDoor door;
    struct { uint32_t household; uint16_t room; uint8_t x, y; } back; /* the doorstep of the home you are in */
    struct { const CwPane *at; int x, y; } pane[CW_PANES]; /* the lit windows of this frame and where they are, */
    int panes, glazed;
    uint16_t *glass; /* and their CW_GLASS pixels as they are with nobody in front, one window after the other */
} cw;

static void cw_check_achievements(void);
static int cw_heat_level(const CwMap *map);
static const char *cw_weekday_short(void);
static const char *cw_weekday_full(void);
static const char *cw_weekday_vibe(void);
static int cw_popcount32(uint32_t v);
static void cw_blend_rect(int x, int y, int w, int h, uint16_t col, int alpha);
static void cw_rq_ensure_init(void);
static void cw_tale_advance(int t, int second);
static void cw_tale_select(int move);
static void cw_rq_roll(int manual);
enum { CW_ARRIVE, CW_TALK, CW_BROWSE, CW_BUY, CW_CONCERT, CW_QUIZ };
static void cw_rq_on_visit(int room, int event);
static int cw_rq_active_room(void);
static void cw_rq_describe(char *title, size_t tsz, char *hint, size_t hsz);
static void cw_ai_step_social(void);
static void cw_crowd_update(int arriving);
static int cw_folk_way(int i, int tx, int ty);
static void cw_folk_say(int slot, int asked);
static void cw_talk_answer(void);
static int cw_own_press(int slot, unsigned page);
static int cw_named_press(int slot, unsigned page);
static void cw_greet(int foreign);
static int cw_knock(int x, int y);
static void cw_ai_draw_world_bubbles(const CwMap *m, int ox, int oy);
static void cw_fly_input(void);
static int cw_say_y;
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
static int cw_hist_draw_hud_strip(const CuratorPalette *P); /* its right edge */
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
    unsigned off = (unsigned)c3_rd16(ref) * 16u;
    return off < sizeof(cw.pack->strings) ? cw.pack->strings + off : "";
}
static const char *cw_label(CwLabel *s) {
    return cw_string(g_prefs.language == LANG_PT ? s->pt : s->en);
}
static CwMap *cw_map(void) { return &cw.land[CW_HERE].map; }
/* Homes and small shops are few and the doors many: each door lends one out with a family of its own. */
static int cw_shared(int r) { return cw.pack && cw.pack->meta[r].indoor > 1; }
static int cw_places(void) {
    int n = cw.pack ? cw.pack->room_count : 0;
    for (int i = n; i--;) n -= cw_shared(i);
    return n;
}
static int cw_is_visited(int r) {
    return r >= 0 && r < CW_ROOMS && (cw.prog.visited[r >> 3] >> (r & 7) & 1);
}
static void cw_mark_visited(int r) {
    if (r < 0 || r >= CW_ROOMS || cw_shared(r)) return;
    cw.prog.visited[r >> 3] |= 1u << (r & 7);
}
static int cw_visited_count(void) {
    int n = 0;
    for (int i = 0; i < CW_ROOMS / 8; i++) n += cw_popcount32(cw.prog.visited[i]);
    return n;
}

static uint32_t cw_rand(uint32_t *st) {
    *st = (*st) * 1664525u + 1013904223u;
    return (*st) >> 16;
}

static int cw_spot_active_now(const CwSpot *s) {
    if (!s->w || (s->days && !(s->days >> (cw.day+cw.pack->start_day)%7 & 1))) return 0;
    if (s->sprite_base == 255) {
        ptrdiff_t i = s - cw_map()->spots; /* Outside it, somebody of the street next door. */
        if (i >= 0 && i < CW_SPOTS && cw.npc[i].away) return 0; /* A passer-by behind a door. */
    }
    unsigned days=cw.pack->minds[s->identity].days;
    if ((days&127) && !(days & (1u<<((cw.day+cw.pack->start_day)%7)))) return 0;
    if (s->start_hr == 0 && (s->end_hr == 0 || s->end_hr >= 24)) return 1;
    int hr = (cw.minute / 60) % 24;
    if (s->start_hr < s->end_hr) return hr >= s->start_hr && hr < s->end_hr;
    return hr >= s->start_hr || hr < s->end_hr; /* wraps midnight e.g. 22..6 */
}

static void cw_close(void) {
    res_cover_budget = RES_COVER_BUDGET;
    if (cw.file) munmap((void *)cw.file, cw.file_len);
    if (cw.disc) fclose(cw.disc);
    free(cw.shots);
    free(cw.spr_cache);
    free(cw.port_cache);
    free(cw.glass);
    free(cw.folk);
    memset(&cw, 0, sizeof(cw));
}

/* Streets lean and interiors do not. The grid stays square: only the picture is tilted, and the
   ground was painted that way by curator-world/street.py. The first two turn a map point into a canvas
   point, the other two turn it back. */
static int cw_tilted(void) { return cw.bg_w != cw_map()->cols * 32; }
static int cw_px(int x, int y) { return cw_tilted() ? x + ((cw_map()->rows * 32 - y) >> 1) : x; }
static int cw_py(int x, int y) { return cw_tilted() ? y + (x >> 3) : y; }
static int cw_mx(int u, int v) { return cw_tilted() ? (2 * u + v - cw_map()->rows * 32) * 8 / 17 : u; }
static int cw_my(int u, int v) { return cw_tilted() ? v - (cw_mx(u, v) >> 3) : v; }

/* Joined streets are all 40x30 and slanted. The corner of the picture of a street of the land, counted from yours. */
static int cw_land_u(int i) { return (i % 3 - 1) * CW_MAX_COLS * 32 - (i / 3 - 1) * CW_MAX_ROWS * 16; }
static int cw_land_v(int i) { return (i / 3 - 1) * CW_MAX_ROWS * 32 + (i % 3 - 1) * CW_MAX_COLS * 4; }
static int cw_joined(void) {
    const uint16_t *near = cw_map()->near;
    return near[0] | near[1] | near[2] | near[3];
}
/* The street and the tile there for a tile that may lie past the edges, or none. */
static const CwSection *cw_land_at(int *x, int *y) {
    int gx = (*x >= CW_MAX_COLS) - (*x < 0), gy = (*y >= CW_MAX_ROWS) - (*y < 0);
    const CwSection *s = &cw.land[CW_HERE + gx + 3 * gy];
    *x -= gx * CW_MAX_COLS;
    *y -= gy * CW_MAX_ROWS;
    return s->room < 0 || (unsigned)*x >= CW_MAX_COLS || (unsigned)*y >= CW_MAX_ROWS ? NULL : s;
}
/* The floor under a point of the picture of your street or of one around it. */
static int cw_floor_under(int u, int v) {
    int x = cw_mx(u, v) >> 5, y = cw_my(u, v) >> 5;
    const CwSection *s = cw_land_at(&x, &y);
    return s ? s->map.floor[y][x] : 0;
}

/* Where a car on this line of the street is out of the picture. Over a joined side: past the edge and out of sight. */
static int cw_lane_end(int y, int east) {
    const CwMap *m = cw_map();
    if (m->near[east ? 2 : 3]) {
        int seen = cw.view_x - ((m->rows * 32 - y) >> 1), edge = east ? m->cols * 32 : 0;
        if (east) return (seen + C_W > edge ? seen + C_W : edge) + 140;
        return (seen < edge ? seen : edge) - 140;
    }
    int past = cw_tilted() ? (east ? y : m->rows * 32 - y) >> 1 : 0;
    return east ? m->cols * 32 + past + 140 : -past - 140;
}

/* Any car of the allowed families that is not on the street yet. The bus passes one time in three. */
static int cw_pick_car(unsigned families, uint64_t busy) {
    int bus = cw_rand(&cw.car_rng) % 3u == 0, count = 0, spare = 0;
    while (count < CW_CARS && cw.pack->cars[count][0].w) count++;
    int start = count ? (int)(cw_rand(&cw.car_rng) % (unsigned)count) : 0;
    for (int k = 0; k < count; k++) {
        int c = (start + k) % count, family = cw.pack->car_family[c];
        if (!(families >> family & 1) || (busy >> c & 1)) continue;
        if ((family == CW_BUS) == bus) return c;
        spare = c;
    }
    return spare;
}

static void cw_init_people(void) {
    memset(cw.npc, 0, sizeof(cw.npc));
    memset(cw.passer, 0, sizeof(cw.passer));
    memset(&cw.say, 0, sizeof(cw.say));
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
}

static void cw_init_traffic(void) {
    memset(cw.traffic, 0, sizeof(cw.traffic));
    CwMap *m = cw_map();
    cw.car_rng ^= 0x85EBCA6Bu + (uint32_t)((cw.pos.room + 1) * 7919 + cw.minute * 53 + cw.anim_frame * 17);
    uint64_t busy = 0;
    for (int i = 0; i < CW_TRAFFIC; i++) {
        CwLane *ln = &m->lanes[i % CW_LANES];
        CwCarState *c = &cw.traffic[i];
        if (!ln->active) continue;
        c->y = c3_rd16(ln->y);
        c->dir = ln->dir; /* 0=right, 1=left */
        c->speed = ln->speed ? ln->speed : 4;
        c->car_id = cw_pick_car(ln->families, busy);
        busy |= (uint64_t)1 << c->car_id;
        /* Stagger the lanes so different cars appear quickly in both directions */
        c->active = i == 0;
        c->x = cw_lane_end(c->y, ln->dir);
        c->cooldown = 35 + i * 75 + (int)(cw_rand(&cw.car_rng) % 50);
    }
}

/* Cars drive on when the hero steps into the next street: a lane that goes on takes its car over, the others leave
   as guests on their own line. */
static void cw_hand_over_traffic(int dx, int dy) {
    CwCarState old[CW_TRAFFIC];
    memcpy(old, cw.traffic, sizeof(old));
    for (int i = 0; i < CW_TRAFFIC; i++) cw.traffic[i].active = cw.traffic[i].guest = 0;
    for (int guests = 0; guests < 2; guests++)
        for (int i = 0; i < CW_TRAFFIC; i++) {
            CwCarState c = old[i];
            if (!c.active) continue;
            c.x -= dx;
            c.y -= dy;
            for (int k = 0; k < CW_TRAFFIC; k++) {
                const CwLane *ln = &cw_map()->lanes[k % CW_LANES];
                int same = ln->active && c3_rd16(ln->y) == c.y && ln->dir == c.dir;
                if (cw.traffic[k].active || (!same && !guests)) continue;
                c.guest = !same;
                cw.traffic[k] = c;
                old[i].active = 0;
                break;
            }
        }
}

static int cw_read_map_only(int room, CwMap *out) {
    if (!cw.pack || (unsigned)room >= cw.pack->room_count) return 0;
    const CwRoomMeta *rm = &cw.pack->meta[room];
    return !fseek(cw.disc, (long)c3_rd32(rm->map_off), SEEK_SET) &&
           fread(out, sizeof(CwMap), 1, cw.disc) == 1 &&
           c3_crc32((uint8_t *)out, sizeof(CwMap)) == c3_rd32(rm->map_crc);
}

static int cw_floor_static(int room, int x, int y) {
    if ((unsigned)room >= cw.pack->room_count) return 0;
    if (room != cw.land[CW_HERE].room) {
        CwMap tmp;
        if (!cw_read_map_only(room, &tmp)) return 0;
        return (unsigned)x < tmp.cols && (unsigned)y < tmp.rows && tmp.floor[y][x];
    }
    CwMap *m = cw_map();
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
/* Packed pictures: a byte below 128 is followed by that many colours plus one, from 128 up by one colour to repeat. Colour 0 is clear. */
static const uint8_t *cw_row(const uint8_t *s, int w, uint16_t *dst, int from, int to, const uint16_t *palette) {
    for (int x = 0; x < w;) {
        int t = *s++, end = x + (t & 127) + 1;
        int a = x > from ? x : from, b = end < to ? end : to;
        if (t & 128) {
            uint8_t ink = *s++;
            uint16_t c = palette[ink];
            if (ink) for (int i = a; i < b; i++) dst[i - from] = c;
        } else {
            for (int i = a; i < b; i++) dst[i - from] = palette[s[i - x]];
            s += end - x;
        }
        x = end;
    }
    return s;
}

static uint16_t cw_texel(const uint8_t *s, int w, int x, int y, const uint16_t *palette) {
    uint16_t c = 0;
    while (y-- > 0) s = cw_row(s, w, NULL, 0, 0, palette);
    cw_row(s, w, &c, x, x + 1, palette);
    return c;
}

/* Every row fills its width exactly and stays inside the buffer, so drawing needs no checks. */
static int cw_rows_ok(const uint8_t *s, const uint8_t *end, int w, int h) {
    while (h-- > 0)
        for (int x = 0; x < w;) {
            if (s >= end) return 0;
            int t = *s++, size = t & 128 ? 1 : (t & 127) + 1;
            x += (t & 127) + 1;
            if (x > w || size > end - s) return 0;
            s += size;
        }
    return 1;
}

/* 1 clear and 2 muddy river, on tiles nobody walks on. */
static int cw_water(const CwMap *m, int x, int y) {
    for (int i = 4; i--;) {
        const uint8_t *r = m->rivers[i];
        if (x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3]) return r[4];
    }
    return 0;
}

/* The map of a street, and whether its pictures can be where it says. */
static int cw_read_section(CwSection *s, int room) {
    const CwMap *m = &s->map;
    s->room = -1;
    s->whole = s->unit = 0;
    if (!cw_read_map_only(room, &s->map)) return 0;
    int w = c3_rd16(m->w), h = c3_rd16(m->h), refs = (w >> 5) * (h >> 5);
    uint32_t bg = c3_rd32(m->bg_off), ov = c3_rd32(m->ov_off), ov_bytes = c3_rd32(m->ov_bytes), head = 512 + 4 * refs;
    if (w < C_W || h < C_H || w > CW_MAX_BG_W || h > CW_MAX_BG_H || ((w | h) & 31) || w < m->cols * 32 || h < m->rows * 32 ||
        m->ov_count > CW_OVERLAYS || ((bg | ov) & 3) || ov > cw.file_len || ov_bytes > cw.file_len - ov ||
        c3_rd32(m->pn_bytes) > ov_bytes || c3_rd32(m->pn_bytes) > CW_PANE_BYTES ||
        bg > ov || ov - bg < head || ov - bg > head + refs * 32u * 33u) return 0; /* a row of a tile never takes more than 33 bytes */
    s->room = room;
    return 1;
}

/* Every window lies in the picture, belongs to something that is there, and has its strips inside. */
static int cw_panes_ok(const CwMap *m, const uint8_t *p, uint32_t left) {
    for (int last = 0; left;) {
        const CwPane *w = (const CwPane *)p;
        uint32_t size = left < sizeof(*w) ? left + 1 : sizeof(*w) + 4u * c3_rd16(w->count);
        if (size > left || c3_rd16(w->x) + w->w > c3_rd16(m->w) || c3_rd16(w->y) + w->h > c3_rd16(m->h) ||
            w->owner < last || (w->owner >= m->ov_count && w->owner != CW_OVERLAYS) || (w->light & 3) > 2) return 0;
        for (int i = 0; i < c3_rd16(w->count); i++)
            if (w->strip[i][0] + w->strip[i][3] > w->h || w->strip[i][1] + w->strip[i][2] > w->w) return 0;
        last = w->owner;
        p += size;
        left -= size;
    }
    return 1;
}

/* Read the pictures of a street from the file and check them, up to 4 KB, a row of tiles or a prop at a time. A bad
   sector there ends in the message, on the mapping it would end the frontend. 1: there is more, 0: all good, -1: bad. */
static int cw_prove(CwSection *s, int units) {
    const CwMap *m = &s->map;
    uint32_t off[2] = {c3_rd32(m->bg_off), c3_rd32(m->ov_off)}, len[2] = {off[1] - off[0], c3_rd32(m->ov_bytes)};
    const uint8_t *ground = cw.file + off[0], *props = cw.file + off[1];
    const uint32_t *cells = (const uint32_t *)(ground + 512);
    int across = c3_rd16(m->w) >> 5, down = c3_rd16(m->h) >> 5;
    int first = (len[0] + 4095) / 4096, pieces = first + (len[1] + 4095) / 4096;
    for (; units--; s->unit++) {
        int u = s->unit, ok = 1;
        if (u < pieces) {
            uint8_t part[4096];
            int k = u >= first;
            uint32_t at = 4096u * (u - k * first), n = len[k] - at < 4096 ? len[k] - at : 4096;
            ok = !fseek(cw.disc, (long)(off[k] + at), SEEK_SET) && fread(part, 1, n, cw.disc) == n;
            if (ok) s->crc = c3_crc32_update(at ? s->crc : ~0u, part, n);
            if (at + n == len[k]) ok = ok && ~s->crc == c3_rd32(k ? m->ov_crc : m->bg_crc);
            cw.frame_reads++;
        } else if (u < pieces + down) {
            for (int i = (u - pieces) * across; ok && i < (u - pieces + 1) * across; i++)
                ok = cells[i] >= 512u + 4 * across * down && cells[i] < len[0] && cw_rows_ok(ground + cells[i], props, 32, 32);
        } else if (u < pieces + down + m->ov_count) {
            const CwOverlay *ov = &m->overlays[u - pieces - down];
            uint32_t at = c3_rd32(ov->data_off);
            int w = c3_rd16(ov->w), h = c3_rd16(ov->h);
            ok = w && h && !(at & 1) && len[1] >= 512 && at <= len[1] - 512 && cw_rows_ok(props + at + 512, props + len[1], w, h);
        } else {
            s->whole = cw_panes_ok(m, props + len[1] - c3_rd32(m->pn_bytes), c3_rd32(m->pn_bytes));
            return s->whole - 1;
        }
        if (!ok) return -1;
    }
    return 1;
}
static int cw_prove_all(CwSection *s) {
    int more = 1;
    while (more > 0) more = cw_prove(s, 64);
    return !more;
}

/* Let the kernel read ahead without waiting for it. */
static void cw_fetch(uint32_t off, uint32_t len) {
    uint32_t skip = off & 16383; /* whole pages, of 4 or 16 KB */
    madvise((void *)(cw.file + off - skip), len + skip, MADV_WILLNEED);
}

/* The streets around this one: the four over its sides, then the corners, which a neighbour's neighbour leads to. */
static int cw_look_around(void) {
    static const uint8_t cell[8] = {7, 1, 5, 3, 8, 6, 2, 0}; /* S N E W, SE SW NE NW */
    for (int k = 0; k < 8; k++) {
        CwSection *s = &cw.land[cell[k]];
        int room = k < 4 ? cw_map()->near[k] - 1 : -1;
        if (k > 3) {
            int down = (k - 4) >> 1, across = 2 + (k & 1);
            const CwSection *v = &cw.land[cell[down]], *h = &cw.land[cell[across]];
            if (v->room >= 0) room = v->map.near[across] - 1;
            if (h->room >= 0 && room < 0) room = h->map.near[down] - 1;
        }
        if (s->room == room) continue;
        s->room = -1;
        if (room < 0) continue;
        if (!cw_read_section(s, room) || s->map.indoor || c3_rd16(s->map.w) != CW_MAX_BG_W || c3_rd16(s->map.h) != CW_MAX_BG_H ||
            s->map.cols != CW_MAX_COLS || s->map.rows != CW_MAX_ROWS) return 0;
        cw_fetch(c3_rd32(s->map.bg_off), c3_rd32(s->map.ov_off) + c3_rd32(s->map.ov_bytes) - c3_rd32(s->map.bg_off));
        for (int i = 0; i < CW_SPOTS; i++) { /* The step over the edge reads the people who live there. */
            const CwSpot *p = &s->map.spots[i];
            if (p->sprite_base && p->sprite_base + p->frames <= c3_rd16(cw.pack->spr_count))
                cw_fetch(c3_rd32(cw.pack->spr_off) + p->sprite_base * (uint32_t)sizeof(CwSprite4), p->frames * (uint32_t)sizeof(CwSprite4));
        }
    }
    return 1;
}

/* Lazy-load ONLY the unique NPC sprites present in this room into cw.spr_cache[18..79]! */
static void cw_load_cast(void) {
    for (int i = 18; i < CW_SPRITES; i++) cw.spr_map[i] = -1;
    int next_slot = 18;
    uint32_t soff = c3_rd32(cw.pack->spr_off);
    unsigned scnt = c3_rd16(cw.pack->spr_count);
    for (int i = 0; i < CW_SPOTS && next_slot < CW_RES_SPRITES; i++) {
        CwSpot *sp = &cw_map()->spots[i];
        if (!sp->sprite_base) continue;
        int cnt = sp->frames ? sp->frames : 1;
        for (int k = 0; k < cnt && next_slot < CW_RES_SPRITES; k++) {
            unsigned gid = (unsigned)sp->sprite_base + (unsigned)k;
            if (gid < 18 || gid >= scnt || gid >= CW_SPRITES || cw.spr_map[gid] >= 0) continue;
            if (!fseek(cw.disc, (long)(soff + gid * (uint32_t)sizeof(CwSprite4)), SEEK_SET) &&
                fread(&cw.spr_cache[next_slot], sizeof(CwSprite4), 1, cw.disc) == 1) {
                cw.spr_map[gid] = (int16_t)next_slot++;
            }
        }
    }
}

static int cw_read_room(int room) {
    cw_reset_paths();
    cw.fly.stage = 0;
    if ((unsigned)room >= cw.pack->room_count) return 0;
    if (cw.pack->cases[room].id>CW_CASES || cw.pack->cases[room].witness>=CW_SPOTS ||
        cw.pack->cases[room].evidence>=CW_SPOTS) return 0;
    CwSection *here = &cw.land[CW_HERE];
    if (!cw_read_section(here, room) || !cw_prove_all(here) || !cw_look_around()) return 0;
    cw_load_cast();
    if (cw_shared(room) && cw.back.household) { /* The way out is the doorstep you came from. */
        CwDoor *out = &cw_map()->doors[0];
        out->room = cw.back.room;
        out->tx = cw.back.x;
        out->ty = cw.back.y;
        out->exit_dir = 0;
        cw.pack->exits[room][0] = cw.back.room + 1;
    }
    cw.bg_w = c3_rd16(cw_map()->w);
    cw.bg_h = c3_rd16(cw_map()->h);
    cw.slack_x = cw.slack_y = cw.seam_x = cw.seam_y = 0;
    cw.pos.room = (uint16_t)room;
    cw_mark_visited(room);
    cw_init_people();
    cw_init_traffic();
    cw_crowd_update(1);
    return 1;
}

/* Four 400x300 pictures: a cartridge scene, the consoles or the games in play. In memory only while they are shown. */
static void cw_hide_shots(void) {
    free(cw.shots);
    cw.shots = NULL;
}
static int cw_show_shots(const uint8_t *off, const uint8_t *crc) {
    if (!cw.shots) cw.shots = malloc(CW_REEL_BYTES);
    int ok = cw.shots && !fseek(cw.disc, (long)c3_rd32(off), SEEK_SET) && fread(cw.shots, CW_REEL_BYTES, 1, cw.disc) == 1 &&
             c3_crc32((uint8_t *)cw.shots, CW_REEL_BYTES) == c3_rd32(crc);
    if (!ok) cw_hide_shots();
    return ok;
}

#include "world_offers.h"
#include "world_memory.h"
#include "world_life.h"
#include "world_folk.h"

static void cw_unavailable(void) {
    cw_close();
    show_toast(cw_lang("Confira o pacote Curator World", "Check the Curator World pack"));
}

/* Reading a room replaces the picture in use, so a failure can only leave the world. */
static int cw_load_room(int room) {
    if (cw_read_room(room)) return 1;
    nav_pop();
    cw_unavailable();
    return 0;
}

/* The corner of the window when it follows this point of the floor. A side without a neighbour stops it at the end of
   the picture, or, in a land, where the slanted edge would come into view, unless that would hide the hero. */
static void cw_camera(int mx, int my, int *ox, int *oy) {
    int px = cw_px(mx, my), py = cw_py(mx, my), x = px - C_W / 2, y = py - C_H / 2 - (cw_map()->indoor ? 12 : 66);
    int w = cw.bg_w - C_W, h = cw.bg_h - C_H;
    const uint16_t *near = cw_map()->near;
    if (!cw_joined()) {
        *ox = x < 0 ? 0 : x > w ? w : x;
        *oy = y < 0 ? 0 : y > h ? h : y;
        return;
    }
    int tall = near[0] | near[1], wide = near[2] | near[3];
    for (int k = 0; k < 2; k++) { /* One limit moves the other. */
        int west = tall ? 480 - (y >> 1) : 0, east = tall ? w - 240 - ((y + 1) >> 1) : w;
        if (!near[3] && x < west) x = west;
        if (!near[2] && x > east) x = east;
        int north = wide ? (x + 166) >> 3 : 0, south = wide ? h - 160 + (x >> 3) : h;
        if (!near[1] && y < north) y = north;
        if (!near[0] && y > south) y = south;
    }
    x += cw.slack_x;
    y += cw.slack_y;
    *ox = x < px - 568 ? px - 568 : x > px - 72 ? px - 72 : x;
    *oy = y < py - 440 ? py - 440 : y > py - 90 ? py - 90 : y;
}
/* The point of the floor under the hero's feet. */
static void cw_feet(int *mx, int *my) {
    int dir = cw.pos.dir, step = g_prefs.reduce_motion ? 0 : cw.moving;
    int rem = 32 * step / (cw.step_max > 0 ? cw.step_max : cw.pack->walk_frames);
    *mx = cw.pos.x * 32 + 16 - cw_dx[dir] * rem;
    *my = cw.pos.y * 32 + 30 - cw_dy[dir] * rem;
}

/* Whether a window here shows any of a street around yours. The filler past an edge counts where nothing is joined. */
static int cw_in_sight(int i, int ox, int oy) {
    static const uint16_t all[4] = {1, 1, 1, 1};
    const uint16_t *near = cw.land[i].room < 0 ? all : cw.land[i].map.near;
    int u = ox - cw_land_u(i), v = oy - cw_land_v(i), r = u + C_W - 1, b = v + C_H - 1;
    return r >= 0 && u < CW_MAX_BG_W && b >= 0 && v < CW_MAX_BG_H &&
           !(near[3] && 2 * r + b < 960) && !(near[2] && 2 * u + v >= 3680) &&
           !(near[1] && 2 * u > 16 * b + 960) && !(near[0] && 2 * r <= 16 * v - 15360);
}

/* Between two frames: read a little more of the nearest street around, or all of one that comes into view. */
static int cw_land_work(void) {
    int mx, my, ox, oy, next = 0, best = 1 << 20;
    if (!cw_joined()) return 1;
    cw_feet(&mx, &my);
    cw_camera(mx, my, &ox, &oy);
    for (int i = 0; i < 9; i++) {
        CwSection *s = &cw.land[i];
        if (s->room < 0 || s->whole) continue;
        if (cw_in_sight(i, ox, oy) && !cw_prove_all(s)) return 0;
        int gx = i % 3 - 1, gy = i / 3 - 1, dx = gx > 0 ? CW_MAX_COLS * 32 - mx : gx ? mx : 0, dy = gy > 0 ? CW_MAX_ROWS * 32 - my : gy ? my : 0;
        if (gx && gx == cw_dx[cw.pos.dir]) dx >>= 2; /* What lies ahead comes into view first. */
        if (gy && gy == cw_dy[cw.pos.dir]) dy >>= 2;
        if (!s->whole && dx + dy < best) { best = dx + dy; next = i + 1; }
    }
    /* A car needs 90 frames for a street, two new ones have up to 340 pieces each. While a door fades in there is time for more. */
    return !next || cw_prove(&cw.land[next - 1], cw.crossing ? 64 : 8) >= 0;
}

/* Land away from any door: passers-by keep clear of the tile. */
static int cw_land(int room, int x, int y) {
    cw.door.tx = (uint8_t)x;
    cw.door.ty = (uint8_t)y;
    return cw_load_room(room);
}

/* The pack stays on the card and the kernel brings in the pages in use, instead of 2 MB of heap. */
static int cw_map_pack(void) {
    _Static_assert(_Alignof(CwPack) <= 4, "the pack follows a 12 byte header");
    struct stat st;
    if (fstat(fileno(cw.disc), &st) || st.st_size < (off_t)(CW_HEAD + sizeof(CwPack))) return 0;
    uint8_t *p = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fileno(cw.disc), 0);
    if (p == MAP_FAILED) return 0;
    cw.file = p;
    cw.file_len = st.st_size;
    cw.pack = (CwPack *)(p + CW_HEAD);
    return !mprotect(p, CW_HEAD + sizeof(CwPack), PROT_READ | PROT_WRITE);
}

static void cw_open(void) {
    cw_close();
    /* Drop stale Home requests. World only shows one cartridge at a time. */
    res_clear_all();
    res_cover_budget = 512u * 1024u;
    FILE *f = cw.disc = fopen(CW_PACK, "rb");
    uint8_t hdr[CW_HEAD];
    if (f) setvbuf(f, NULL, _IONBF, 0); /* Every read is a whole piece already. */
    int ok = f && cw_map_pack();
    cw.spr_cache = malloc(CW_RES_SPRITES * sizeof(CwSprite4));
    cw.port_cache = malloc(sizeof(CwPortrait));
    cw.glass = malloc(CW_GLASS * sizeof(*cw.glass));
    ok = ok && cw.spr_cache && cw.port_cache && cw.glass && fread(hdr, 1, CW_HEAD, f) == CW_HEAD &&
             !memcmp(hdr, "CW05", 4) && c3_rd32(hdr + 4) == sizeof(CwPack);
    /* Read the catalogue from the file first: a bad sector there ends in the message, on the mapping it would end the frontend. */
    uint8_t part[4096];
    for (size_t left = sizeof(CwPack), n; ok && left; left -= n) {
        n = left < sizeof(part) ? left : sizeof(part);
        ok = fread(part, 1, n, f) == n;
    }
    ok = ok && c3_crc32((uint8_t *)cw.pack, sizeof(CwPack)) == c3_rd32(hdr + 8);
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
        size_t folk = c3_rd32(cw.pack->folk_len);
        cw.folk = folk > sizeof(CwFolk) && folk < 1u << 20 ? malloc(folk) : NULL;
        ok = ok && cw.folk && !fseek(f, (long)c3_rd32(cw.pack->folk_off), SEEK_SET) && fread(cw.folk, 1, folk, f) == folk &&
             c3_crc32((uint8_t *)cw.folk, folk) == c3_rd32(cw.pack->folk_crc);
    }
    for (int i = 0; i < 9; i++) cw.land[i].room = -1;
    if (!ok || !cw.pack->room_count || cw.pack->room_count > CW_ROOMS ||
        cw.pack->spawn_dir > 3 || !cw_floor_static(0, cw.pack->spawn_x, cw.pack->spawn_y)) {
        cw_unavailable();
        return;
    }
    cw.pack->strings[sizeof(cw.pack->strings) - 1] = 0;
    if (cw.pack->capability!=2 || cw.pack->flag_count>15 || !cw.pack->walk_frames || !cw.pack->run_frames || !cw.pack->bike_frames || !cw.pack->gait_px) {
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

/* Brazil's, Japan's and America's plane: how each one flies and sounds, and where Antigravity painted its dials. */
typedef struct {
    const char *pt, *en, *go_pt, *go_en;
    float fast, nimble;             /* against the twin-prop */
    uint8_t hum, rise, soft, wind;  /* engine: Hz at rest, Hz more per speed, how much the tone and the rush of air are turned down */
    uint16_t dial[4];               /* speed, height, compass, clock: x; all on the line y */
    uint16_t y, left, right, top;   /* where the signs of the airports may stand in the window */
} CwPlane;
enum { CW_PLANES = 3 };
static const CwPlane cw_planes[CW_PLANES] = {
    {"Bimotor", "Twin-prop", "Pilotar o bimotor", "Fly the twin-prop", 1, 1, 68, 13, 0, 4, {128, 224, 416, 512}, 418, 62, 526, 66},
    {"Jato", "Jet", "Pilotar o jato", "Fly the jet", 1.3f, .95f, 150, 24, 1, 3, {88, 184, 456, 552}, 420, 98, 542, 80},
    {"Biplano", "Biplane", "Pilotar o biplano", "Fly the biplane", .8f, 1.3f, 46, 10, 0, 3, {104, 208, 433, 537}, 422, 110, 530, 54},
};
static void cw_board(int plane);
static int cw_gate_plane(const CwDoor *gate);
static void cw_enter(const CwDoor *d) {
    if (d->room == CW_NOWHERE) { cw_board(cw_gate_plane(d)); return; }
    if (cw.pack->meta[d->room].indoor == 2 && (cw.minute < 6 * 60 || cw.minute >= 23 * 60)) {
        cw.held_dir = cw.pos.dir + 1;
        show_toast(cw_lang("Luz apagada. Todo mundo dormindo.", "Lights out. Everyone is asleep."));
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        return;
    }
    cw.door = *d;
    cw.crossing = 2 * CW_CROSS;
    cw.held_dir = (cw_map()->indoor || cw.pack->meta[d->room].indoor) ? cw.pos.dir + 1 : 0;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void cw_fly_start(void);
/* The plane behind a gate: the first gate has that of the country, the second the next one. */
static int cw_gate_plane(const CwDoor *gate) {
    int before = 0;
    for (const CwDoor *d = cw_map()->doors; d != gate; d++) before += d->w && d->room == CW_NOWHERE;
    return (int)(cw_region() + before) % CW_PLANES;
}
/* The doors of the plane close: the step into the dark ends in the cockpit. */
static void cw_board(int plane) {
    cw.fly.plane = plane;
    cw.active_node = cw.pos.node = cw.pos.choice = 0;
    cw.pos.portrait = 0;
    cw_save();
    cw.door.room = CW_NOWHERE;
    cw.crossing = 2 * CW_CROSS;
    curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
}

static void cw_cross(void) {
    if (--cw.crossing != CW_CROSS - 1) return;
    const CwDoor *d = &cw.door;
    if (d->room == CW_NOWHERE) { cw_fly_start(); return; }
    int from_outdoor = !cw_map()->indoor;
    int was_vis = cw_is_visited(d->room);
    if (cw_shared(d->room)) {
        cw.back.room = cw.pos.room;
        cw.back.x = cw.pos.x;
        cw.back.y = cw.pos.y;
        cw.back.household = cw_mix((cw.pos.room << 16 | d->x << 8 | d->y) + 1u) | 1;
    }
    if (!cw_floor_static(d->room, d->tx, d->ty) || !cw_read_room(d->room)) {
        nav_pop();
        cw_unavailable();
        return;
    }
    cw.pos.room = d->room;
    int land_x = d->tx, land_y = d->ty;
    /* A street goes on where you left it: the exit's first tile lands on tx,ty and the rest keep their place beside it. */
    if (from_outdoor && !cw_map()->indoor) {
        int x = land_x, y = land_y;
        if (d->exit_dir > 1) y += cw.pos.y - d->y; else x += cw.pos.x - d->x;
        if (cw_floor_static(cw.pos.room, x, y)) { land_x = x; land_y = y; }
    }
    if (cw_map()->indoor || ((cw_map()->floor[land_y][land_x]&4) && cw.riding == 1)) cw.riding = 0;
    cw.pos.x = land_x;
    cw.pos.y = land_y;
    cw.pos.dir = d->exit_dir < 4 ? d->exit_dir : (d->room ? 1 : 0);
    cw_rq_on_visit(cw.pos.room, 0);
    cw_hist_on_enter_room(cw.pos.room, !was_vis && !cw_shared(cw.pos.room));
    cw_check_achievements();
    cw_save();
}

/* The joined side this tile lies past, when one can step on it there, or -1. */
static int cw_onward(int x, int y) {
    const CwMap *m = cw_map();
    int side = y >= m->rows ? 0 : y < 0 ? 1 : x >= m->cols ? 2 : x < 0 ? 3 : -1;
    if (side < 0 || !m->near[side]) return -1;
    const CwSection *s = cw_land_at(&x, &y);
    if (!s || !s->map.floor[y][x]) return -1;
    for (int i = 0; i < CW_SPOTS; i++) { /* Its people start to live when you arrive, each at home. */
        const CwSpot *p = &s->map.spots[i];
        if (p->sprite_base && p->x == x && p->y == y && cw_spot_active_now(p)) return -1;
    }
    return side;
}
/* Step onto tile x,y over a joined side: that street becomes yours and everything else keeps going. */
static int cw_go_on(int side, int x, int y) {
    int gx = cw_dx[side], gy = cw_dy[side], step = gx + 3 * gy, mx, my, ax, ay, bx, by;
    int fx = gx * CW_MAX_COLS * 32, fy = gy * CW_MAX_ROWS * 32, u = cw_land_u(CW_HERE + step), v = cw_land_v(CW_HERE + step);
    cw_feet(&mx, &my);
    cw_camera(mx, my, &ax, &ay);
    for (int i = 0; i < CW_SPOTS; i++) /* Passers-by only borrow their spots. */
        if (cw.passer[i]) memset(&cw_map()->spots[i], 0, sizeof(CwSpot));
    for (int k = 0; k < 9; k++) {
        int i = step > 0 ? k : 8 - k;
        if ((unsigned)(i % 3 + gx) < 3 && (unsigned)(i / 3 + gy) < 3) cw.land[i] = cw.land[i + step];
        else cw.land[i].room = -1;
    }
    CwSection *here = &cw.land[CW_HERE];
    if ((!here->whole && !cw_prove_all(here)) || !cw_look_around()) {
        nav_pop();
        cw_unavailable();
        return 0;
    }
    int known = cw_is_visited(here->room);
    cw.pos.room = here->room;
    cw.pos.x = x;
    cw.pos.y = y;
    cw.view_x -= u;
    cw.view_y -= v;
    /* The new street may stop the window elsewhere: it glides there. */
    cw.slack_x = cw.slack_y = 0;
    cw_camera(mx - fx, my - fy, &bx, &by);
    cw.slack_x = ax - u - bx;
    cw.slack_y = ay - v - by;
    cw.seam_x = (cw.seam_x + u) % 14080; /* The rain repeats every 704x544 pixels, the fireflies every 1280x960. */
    cw.seam_y = (cw.seam_y + v) % 16320;
    cw_load_cast();
    cw_reset_paths();
    cw_init_people();
    cw_hand_over_traffic(fx, fy);
    cw_crowd_update(0);
    cw_mark_visited(here->room);
    cw_rq_on_visit(here->room, 0);
    cw_hist_on_enter_room(here->room, !known);
    cw_check_achievements();
    cw.save_due = 1; /* The card waits until you stand still. */
    return 1;
}

/* Keep accidental direct allocations out of the simulation hot path. */
#define malloc(...) CW_ALLOCATION_FORBIDDEN
#define calloc(...) CW_ALLOCATION_FORBIDDEN
#define realloc(...) CW_ALLOCATION_FORBIDDEN
static void cw_update_world_life(void) {
    if (cw.book || cw.active_node || cw.crossing || cw.card) return;
    CwMap *m = cw_map();

    cw_searches=0;
    if (cw.anim_frame % 60 == 0) cw_crowd_update(0);
    for (int i = 0; i < CW_SPOTS; i++) {
        CwSpot *s = &m->spots[i];
        CwNpcState *n = &cw.npc[i];
        if (n->away) { cw_folk_out(i); continue; }
        if (!s->sprite_base || !cw_spot_active_now(s)) continue;
        if (s->anim_kind != 2 && s->anim_kind != 4) continue;
        if (!n->step && n->wait==0 && abs(n->x-cw.pos.x)+abs(n->y-cw.pos.y)>24 &&
            ((cw_rand(&n->rng)+i)&3)) { n->wait=3; }
        if (s->patrol_len < 2) continue;

        if (n->step > 0) {
            n->step--;
            continue;
        }
        if (n->wait > 0) {
            n->wait--;
            continue;
        }
        if (s->sprite_base == CW_FOLK && cw_folk_errand(i)) continue;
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
                n->wait = s->sprite_base == CW_FOLK ? cw_gait_of(i)->pause + (int)(r % 60) : 35 + (int)(r % 65);
            } else {
                n->patrol_idx=cw_next_stop(s,n,r);
                int base_w = s->patrol_wait ? s->patrol_wait : 40;
                n->wait = (base_w / 2) + (int)((r >> 5) % (uint32_t)(base_w + 30));
            }
            n->dir = 0;
            continue;
        }
        int dir = s->sprite_base == CW_FOLK ? cw_folk_way(i, tx, ty) : cw_route(i, tx, ty);
        if (dir == -2) continue;
        if (dir < 0) {
            n->wait=6;
            if (++n->blocked < 6) continue;
            n->blocked=n->reversed=0;
            if (s->sprite_base == CW_FOLK) { if (!cw_folk_leaving(i)) cw_folk_turn_back(i); }
            else n->patrol_idx = (n->patrol_idx + 1) % s->patrol_len;
            continue;
        }
        int nx = n->x + cw_dx[dir], ny = n->y + cw_dy[dir];
        if (cw_kerb(n, nx, ny, dir)) continue;
        n->blocked=0;
        n->reversed=nx==n->prev_x && ny==n->prev_y;
        n->prev_x = n->x;
        n->prev_y = n->y;
        n->x = nx;
        n->y = ny;
        n->dir = dir;
        n->step = n->step_max ? n->step_max : 18;
        n->gait = (n->gait + 32) % 5040; /* a multiple of every stride */
    }

    /* 2. Live 90s Brazilian Street Traffic! */
    int pl_x = cw.pos.x * 32 + 16;
    int pl_y = cw.pos.y * 32 + 30;
    int hr = (cw.minute / 60) % 24;
    int night_quiet = (hr >= 22 || hr < 6);
    for (int i = 0; i < CW_TRAFFIC; i++) {
        CwLane *ln = &m->lanes[i % CW_LANES];
        CwCarState *c = &cw.traffic[i], *mate = &cw.traffic[(i + CW_LANES) % CW_TRAFFIC];
        if (!ln->active && !c->guest) continue;
        if (!c->guest && ln->closed_start!=ln->closed_end && (ln->closed_start<ln->closed_end ?
            hr>=ln->closed_start && hr<ln->closed_end : hr>=ln->closed_start || hr<ln->closed_end)) {
            c->active=0;
            c->cooldown=20;
            continue;
        }
        if (!c->active) {
            if (--c->cooldown > 0) continue;
            c->y = c3_rd16(ln->y);
            c->dir = ln->dir;
            c->speed = ln->speed ? ln->speed : 4;
            if (mate->active && abs(mate->x - cw_lane_end(c->y, c->dir)) < 320) continue;
            uint64_t busy = (uint64_t)1 << c->car_id;
            for (int o = 0; o < CW_TRAFFIC; o++)
                if (cw.traffic[o].active) busy |= (uint64_t)1 << cw.traffic[o].car_id;
            c->active = 1;
            c->x = cw_lane_end(c->y, c->dir);
            c->car_id = cw_pick_car(ln->families, busy);
            continue;
        }
        /* Politely yield to whoever stands in the lane ahead, and to the car in front */
        int nose = cw.pack->cars[c->car_id][0].w / 2;
        c->stopped = 0;
        for (int j = -1; j < CW_SPOTS; ++j) {
            if (j >= 0 && (!m->spots[j].sprite_base || !cw_spot_active_now(&m->spots[j]))) continue;
            int x = j < 0 ? pl_x : cw.npc[j].x * 32 + 16;
            int y = j < 0 ? pl_y : cw.npc[j].y * 32 + 30;
            int ahead = (x - c->x) * (c->dir ? -1 : 1);
            int crossing=(m->floor[y/32][x/32]&3)==3;
            if (abs(y - c->y) < (crossing?96:34) && ahead > -12 &&
                ahead < nose + (crossing?48:24) + c->speed * 5) {
                c->stopped = 1;
                break;
            }
        }
        int gap = (mate->x - c->x) * (c->dir ? -1 : 1);
        if (mate->active && mate->y == c->y && gap > 0 && gap < 2 * nose + 70) c->stopped = 1;
        if (!c->stopped && !g_prefs.reduce_motion) {
            c->x += c->dir ? -c->speed : c->speed;
        }
        if (c->dir ? c->x < cw_lane_end(c->y, 0) : c->x > cw_lane_end(c->y, 1)) {
            c->active = c->guest = 0;
            c->cooldown = (night_quiet ? 320 : 60) + (int)(cw_rand(&cw.car_rng) % 150);
        }
    }
}
#undef malloc
#undef calloc
#undef realloc


/* Whoever serves behind a counter answers along its whole width, as in any shop. */
static int cw_counter(const CwSpot *s) {
    int dx = cw_dx[cw.pos.dir], dy = cw_dy[cw.pos.dir];
    int along = (s->x - cw.pos.x) * dx + (s->y - cw.pos.y) * dy;
    int aside = abs((s->x - cw.pos.x) * dy) + abs((s->y - cw.pos.y) * dx);
    if (!s->sprite_base || s->patrol_len || along < 2 || along > 3 || aside > 2) return 0;
    for (int k = 1; k < along; k++)
        if (cw_floor_static(cw.pos.room, cw.pos.x + k * dx, cw.pos.y + k * dy)) return 0;
    return 1;
}

/* Who hears you: the one you face, then whoever you face over a gap or a counter, then someone at your side. */
static CwSpot *cw_near(void) {
    CwMap *m = cw_map();
    CwSpot *near = NULL, *server = NULL, *ahead = NULL;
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
        if (cw_counter(s) && (!server || abs(s->x - cw.pos.x) + abs(s->y - cw.pos.y) <
                              abs(server->x - cw.pos.x) + abs(server->y - cw.pos.y))) server = s;
        if (s->sprite_base && !s->patrol_len &&
            f2x >= sx && f2x < sx + sw && f2y >= sy && f2y < sy + sh) {
            ahead = s;
        }
        if (cw.pos.x >= sx - 1 && cw.pos.x <= sx + sw &&
            cw.pos.y >= sy - 1 && cw.pos.y <= sy + sh) {
            int cx = cw.pos.x < sx ? sx : (cw.pos.x >= sx + sw ? sx + sw - 1 : cw.pos.x);
            int cy = cw.pos.y < sy ? sy : (cw.pos.y >= sy + sh ? sy + sh - 1 : cw.pos.y);
            if (abs(cw.pos.x - cx) + abs(cw.pos.y - cy) == 1) near = s;
        }
    }
    return ahead ? ahead : server ? server : near;
}

/* The arcade cabinet whose controls are in front of you: its game, or -1. Whoever or whatever stands right there comes first. */
static int cw_cabinet(void) {
    const CwMap *m = cw_map();
    int tx = cw.pos.x + cw_dx[cw.pos.dir], ty = cw.pos.y + cw_dy[cw.pos.dir], best = 44 * 44, title = 0;
    if (!m->cabinets[0][2] || cw_door(tx, ty)) return -1;
    for (int i = 0; i < CW_CABINETS && m->cabinets[i][2]; i++) {
        int dx = m->cabinets[i][0] * 5 - tx * 32 - 16, dy = m->cabinets[i][1] * 5 - ty * 32 - 16;
        if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; title = m->cabinets[i][2]; }
    }
    if (!title) return -1;
    const CwSpot *s = cw_near();
    if (s && (s->sprite_base ? cw.npc[s - m->spots].x == tx && cw.npc[s - m->spots].y == ty
                             : tx >= s->x && tx < s->x + s->w && ty >= s->y && ty < s->y + s->h)) return -1;
    int gi = cdb3_find_id(cw_string(cw.pack->games[title - 1]));
    return gi < gm_count() ? gi : -1;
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
        cw.say.time = 0; /* The page takes the word from the caption. */
        cw.pos.node = node < 255u ? (uint8_t)node : 0;
        unsigned grant=n->grant & 127;
        if (grant && grant <= 15 && !cw_has_flag(grant)) {
            cw.flags |= 1u << (grant - 1);
            cw_save();
        }
        if (n->pad) cw_tale_advance((n->pad&127)-1,n->pad>>7);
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
    if (cw.active_node == CW_NODES - 1) { cw_talk_answer(); return; } /* A box made up on the spot, not a page of the script. */
    CwChoice *c = &cw.pack->nodes[cw.active_node].choice[cw.pos.choice];
    unsigned cdest = c3_rd16(c->dest);
    if (c->action==7 || c->action==8) {
        if (c->action==7) cw_rq_on_visit(cw.pos.room,CW_BROWSE);
        cw.rental=c->action;
        cw.rental_idx=cw.reserved_game=0;
        return;
    }
    if (c->action==20) {
        cw.active_node = cw.pos.node = cw.pos.choice = 0;
        /* Open the reply first, so the save made by this step brings it back too. */
        if (cdest) cw_begin_node(cdest);
        else cw.pos.portrait = 0;
        cw_tale_advance(c->alternate-1,c->switch_flag);
        return;
    }
    if (c->action == 21) { cw_board((int)cw_region()); return; }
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
            if (cw.pack->bus[i].line >= 200 && cw.pack->bus[i].room != cw.pos.room && cw_region_of(cw.pack->bus[i].room) == cw_region()) { cw.bus_idx = i; break; }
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
            if (cw.pack->bus[i].room != cw.pos.room && cw_region_of(cw.pack->bus[i].room) == cw_region()) { cw.bus_idx = i; break; }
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
        if (game >= CW_TITLES) return;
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
    /* A remark about the moment leads into what this person had to say. */
    if (!cdest && cw.then) {
        unsigned then = cw.then;
        cw.then = 0;
        cw_begin_node(then);
    }
    if (c->switch_flag && !c->action) cw_save();
    if (c->action) {
        cw.pos.stage = c->action;
        cw_save();
    }
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

#include "world_rental.h"
#include "world_letters.h"
#include "world_tales.h"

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
    if (cw.fly.stage && !cw.book) { cw_fly_input(); return; }
    if (!cw.fly.stage) {
        cw_update_world_life();
        cw_ai_step_social();
    }
    if (cw.moving || cw.crossing) {
        int pace = cw.step_max > 0 ? cw.step_max : cw.pack->walk_frames;
        cw.gait += 32 * 60 / pace;
    } else if (cw.gait) {
        /* The next walk starts with the other foot. */
        cw.foot ^= 2;
        cw.gait = 0;
    }
    int dir = cw_direction();
    if (cw.held_dir != dir + 1) cw.held_dir = 0;
    if (cw.crossing) { cw_cross(); return; }
    int a = btn_confirm_pressed(), b = btn_back_pressed();
    int y = input_was_pressed(FROG_BTN_Y) || input_was_pressed(FROG_BTN_START);
    int bike = input_was_pressed(FROG_BTN_L1);
    if (!cw.book && !cw.active_node && !cw.card && !cw.rental && !cw.reel) {
        if (input_was_pressed(FROG_BTN_R2)) cw_greet(0);
        else if (input_was_pressed(FROG_BTN_L2)) cw_greet(1);
    }
    if (!cw.book && !cw.active_node && !cw.moving && dir<0 && input_is_pressed(FROG_BTN_X)) {
        if (++cw.hold_x==30) bike=1;
    } else cw.hold_x=0;
    if (cw.moving) {
        if (dir>=0 && dir!=cw.pos.dir && cw.moving<=6) cw.turn=dir+1;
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
        if (cw.book_tab == 1 && (input_was_pressed(FROG_BTN_LEFT) || input_was_pressed(FROG_BTN_RIGHT))) {
            cw.quest_page ^= 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            return;
        }
        if (cw.book_tab == 1 && cw.quest_page) {
            int t = cw.tale_row;
            if (input_was_pressed(FROG_BTN_L1)) cw_tale_select(-1);
            else if (input_was_pressed(FROG_BTN_R1)) cw_tale_select(1);
            else if (a && cw_tale_step(t)) cw.errands.track = cw.errands.track == t + 1 ? 0 : t + 1;
            else if (b || y) cw.book = 0;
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
            cw.active_node = cw.pos.node = cw.pos.choice = cw.then = 0;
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
    if (y) {
        cw.book = 1;
        if (cw.hist.letters&64) cw.book_tab = 5;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        return;
    }
    if (a) {
        int cabinet = cw_cabinet();
        if (cabinet >= 0) {
            cw.card = cabinet + 1;
            cw.coin = 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            return;
        }
        CwSpot *s = cw_door(cw.pos.x + cw_dx[cw.pos.dir], cw.pos.y + cw_dy[cw.pos.dir]) ? NULL : cw_near();
        if (s) {
            int idx = (int)(s - cw_map()->spots);
            if (idx >= 0 && idx < CW_SPOTS && (s->anim_kind == 2 || s->anim_kind == 4))
                cw.npc[idx].dir = cw.pos.dir ^ 1;
            if (s->sprite_base == CW_FOLK) { cw_folk_say(idx, 1); return; }
            if (cw_animal(s)) { cw.say.petted = idx; cw.say.pet = 110; }
            cw.pos.portrait = s->portrait;
            cw.life.speaker=cw_animal(s) ? 0 : s->identity; /* A dog has no game to recommend. */
            cw.tip=cw.recommended_by=0;
            cw_community_tick();
            cw_bond(s->identity);
            int visit=cw_new_visit(s);
            cw.then = 0;
            unsigned base = c3_rd16(s->node[cw.pos.stage]), told = cw_tale_talk(idx);
            unsigned node = told ? told : cw_greeting(s, base);
            if (s->identity && s->identity < 32) cw.prog.talked_npcs |= (1u << s->identity);
            int section=cw.pack->cases[cw.pos.room].id-1;
            int own = section<0 && (told ? cw_named_press(idx, told) : cw_own_press(idx, base)); /* Something about themselves, rather than their page. */
            if (section<0 && !told && !own && cw_human(s)) node = cw_talk(s, node);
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
            if (section>=0) own = told ? cw_named_press(idx, node) : cw_own_press(idx, node);
            if (!own) cw_begin_node(node);
            cw_collect_letter(idx);
            if (s->identity) cw_rq_on_visit(cw.pos.room, CW_TALK);
            cw_hist_on_enter_room(cw.pos.room, 0);
            cw_check_achievements();
            if (visit && cw_visit(s)) cw_save();
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        } else {
            CwDoor *d = cw_door(cw.pos.x + cw_dx[cw.pos.dir], cw.pos.y + cw_dy[cw.pos.dir]);
            if (d) cw_enter(d);
            else if (cw.pos.dir == 1) cw_knock(cw.pos.x, cw.pos.y - 1);
        }
        return;
    }
    if (dir < 0 || cw.held_dir) {
        cw.streak=0;
        if (cw.save_due) { cw.save_due=0; cw_save(); }
        return;
    }
    cw.pos.dir = dir;
    int tx = cw.pos.x + cw_dx[dir], ty = cw.pos.y + cw_dy[dir];
    CwDoor *d = cw_door(tx, ty);
    if (d) { cw_enter(d); return; }
    int side = cw_onward(tx, ty);
    if (side >= 0) {
        cw_land_at(&tx, &ty);
        if (!cw_go_on(side, tx, ty)) return;
    }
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
                 cw_door(sx + cw_dx[dir], sy + cw_dy[dir]) || cw_onward(sx + cw_dx[dir], sy + cw_dy[dir]) >= 0)) {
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
    cw.gait = (cw.gait + 960) / 1920 * 1920; /* A foot lands on every tile, whatever the pace. */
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

static void cw_draw_car(const CwCarState *c, int ox, int oy) {
    if (!c->active || (unsigned)c->car_id >= CW_CARS) return;
    const CwCarArt *a = &cw.pack->cars[c->car_id][!c->dir];
    uint32_t off = c3_rd32(a->off);
    if (off + (uint32_t)(a->w * a->h) > CW_CAR_BYTES) return;
    int x0 = cw_px(c->x, c->y) - ox - a->ax, y0 = cw_py(c->x, c->y) - oy - a->ay;
    int from = x0 < 0 ? -x0 : 0, to = x0 + a->w > C_W ? C_W - x0 : a->w;
    for (int j = 0; j < a->h; j++) {
        const uint8_t *row = cw.pack->car_pixels + off + j * a->w;
        int py = y0 + j;
        for (int i = from; i < to; i++) {
            if (!row[i]) continue;
            if (row[i] == CW_CAR_SHADE) {
                if ((unsigned)py < C_H) g_fb[py * C_W + x0 + i] = blend565(g_fb[py * C_W + x0 + i], RGB565(38, 22, 54), 92);
            } else if ((unsigned)py < C_H) g_fb[py * C_W + x0 + i] = a->palette[row[i] & 63];
        }
    }
    /* A dark spoke turns with the road under the wheels. */
    static const int8_t spokes[4][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}};
    const int8_t *s = spokes[(c->dir ? -c->x : c->x) / 6 & 3];
    for (int k = 0; k < 2; k++)
        for (int r = s[0] && s[1] ? -2 : -3; r <= (s[0] && s[1] ? 2 : 3); r++) {
            int px = x0 + a->wheel[k][0] + s[0] * r, py = y0 + a->wheel[k][1] + s[1] * r;
            if (r && (unsigned)px < C_W && (unsigned)py < C_H) g_fb[py * C_W + px] = RGB565(52, 40, 52);
        }
}

/* Lamps shine over the night tint, so they are drawn after it: a beam lying on the asphalt, then the two
   lamps at the end of the car we can see, white when it comes from the west and red when it drives away. */
static void cw_headlights(const CwCarState *c, int ox, int oy, int dusk) {
    if (!c->active || (unsigned)c->car_id >= CW_CARS) return;
    const CwCarArt *a = &cw.pack->cars[c->car_id][!c->dir];
    int way = c->dir ? -1 : 1, sx = cw_px(c->x, c->y) - ox, sy = cw_py(c->x, c->y) - oy;
    if (sx < -260 || sx > C_W + 260) return;
    /* The light grows out of the bumper, widens and fades down the street, with no edge anywhere. */
    int nose = a->w / 2 - 22;
    for (int dy = -56; dy <= 56; dy++) {
        int py = sy + dy;
        if ((unsigned)py >= C_H) continue;
        for (int i = 0; i < 145; i++) {
            int dx = way * (nose + i) - dy / 2, along = (2 * dx + dy) * 8 / 17;
            int far = way * along - nose, off = dy - along / 8, wide = 14 + far / 5;
            if ((unsigned)(sx + dx) >= C_W || far < 0 || far >= 136 || off <= -wide || off >= wide) continue;
            int soft = 256 - 256 * off * off / (wide * wide);
            int glow = (far < 40 ? far * 6 : 240) * (136 - far) / 136 * soft / 256 * soft / 256 * dusk / 170;
            uint16_t *p = &g_fb[py * C_W + sx + dx];
            int r = (*p >> 11) + (glow * 9 >> 6), g = ((*p >> 5) & 63) + (glow >> 2), b = (*p & 31) + (glow >> 4);
            *p = ((r > 31 ? 31 : r) << 11) | ((g > 63 ? 63 : g) << 5) | (b > 31 ? 31 : b);
        }
    }
    uint16_t tone = c->dir ? RGB565(255, 60, 40) : RGB565(255, 250, 214);
    for (int k = 0; k < 2; k++) {
        int x = sx - a->ax + a->lamp[k][0], y = sy - a->ay + a->lamp[k][1];
        for (int j = -7; j <= 7; j++)
            for (int i = -7; i <= 7; i++) {
                int far = i * i + j * j;
                if (far > 52 || (unsigned)(x + i) >= C_W || (unsigned)(y + j) >= C_H) continue;
                uint16_t *p = &g_fb[(y + j) * C_W + x + i];
                *p = blend565(*p, tone, far < 7 ? 235 : 130 - 2 * far);
            }
    }
}

static int cw_wind(const CwMap *m);
static int cw_breeze(const CwSection *s, int x, int seed);
static int cw_wave(int turn);
static void cw_glaze(const CwSection *s, int owner, int ox, int oy);

/* Plants lean from the foot, further with every row, and the leaves above the bare trunk also tremble. */
static void cw_blit_overlay(const CwSection *street, int idx, int ox, int oy) {
    const CwOverlay *ov = &street->map.overlays[idx];
    int ow = c3_rd16(ov->w), oh = c3_rd16(ov->h);
    int left = c3_rd16(ov->x), dx = left - ox;
    int dy = c3_rd16(ov->y) - oy;
    const uint16_t *palette = (const uint16_t *)(cw.file + c3_rd32(street->map.ov_off) + c3_rd32(ov->data_off));
    const uint8_t *pixels = (const uint8_t *)(palette + 256), *s = pixels;
    int wind = ov->sway ? cw_wind(&street->map) : 0, lean = 0, bend = 0, trunk = (ov->sway & 127) * 2;
    if (wind) {
        lean = cw_breeze(street, left, idx) * (oh < 128 ? oh : 128) / 128;
        bend = lean * 4096 / (oh * oh);
    }
    for (int j = 0; j < oh && dy + j < C_H; j++) {
        if (dy + j < 0) { s = cw_row(s, ow, NULL, 0, 0, palette); continue; }
        int row_x = dx, up = oh - j;
        if (wind) {
            int shift = (bend * up * up) >> 12;
            if (up > trunk) shift += cw_wave(cw.anim_frame * 2 + j * 5 + idx * 23) * (110 + abs(lean) / 8) >> 7;
            row_x += (shift + 128) >> 8;
        }
        int from = row_x < 0 ? -row_x : 0;
        s = cw_row(s, ow, g_fb + (dy + j) * C_W + row_x + from, from, C_W - row_x, palette);
    }
    cw_glaze(street, idx, ox, oy);
    if (!wind || !(ov->sway & 128)) return;
    for (int k = 0; k < 6; k++) { /* petals take their colour from the crown and settle around the foot */
        int age = cw.anim_frame + k * 57 + idx * 31, t = age % 230;
        unsigned h = (unsigned)(age / 230 * 7 + k + idx * 5) * 2654435761u;
        int u = ow / 5 + (int)(h % (unsigned)(ow * 3 / 5)), v = oh / 5 + (int)((h >> 9) % (unsigned)(oh / 3));
        uint16_t c = cw_texel(pixels, ow, u, v, palette);
        if ((c >> 11) < 20) continue;
        int fall = t * 3 / 4, rest = oh - 4 + (int)((h >> 20) % 14) - v;
        if (fall > rest) fall = rest;
        int x = dx + u + fall * wind / 3 + (fall < rest ? cw_wave(t * 2 + k * 20) >> 5 : 0), y = dy + v + fall;
        if (x < 0 || x >= C_W - 2 || y < 0 || y >= C_H - 1) continue;
        g_fb[y * C_W + x] = g_fb[y * C_W + x + 1] = c;
        if (fall < rest) g_fb[(y + 1) * C_W + x + ((t >> 3) & 1)] = c;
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
static int cw_box_y; /* top of the last dialogue box, so that notices stay above it */
static void cw_dialogue(const CuratorPalette *P) {
    CwNode *n = &cw.pack->nodes[cw.active_node];
    if (cw.tip) { cw_draw_tip(P,n); return; }
    int opts = *cw_label(&n->choice[0].label) ? (*cw_label(&n->choice[1].label) ? 2 : 1) : 0;
    int face = cw.pos.portrait != 0, x = face ? 126 : 34;
    int option = typo_spec(TYPE_ACTION).line_h + 6;
    int text_height = draw_role_wrapped_clean(g_fb, 0, -4000, 604 - x, 5, cw_say(&n->text), 0, TYPE_BODY, 0, 0);
    int height = 54 + text_height;
    if (height < 106 && face) height = 106;
    int total = height + option * opts + 38;
    int top = face && cw.pos.y >= 9;
    int y = cw_box_y = top ? 8 : 472 - total;
    int bottom = y + total;
    cw_panel(P, 14, y, 612, total);
    if (face) cw_portrait(cw.pos.portrait, 32, y + 14);
    const char *speaker = cw_label(&n->speaker);
    CwSpot *facing = *speaker ? NULL : cw_near();
    if (facing) speaker = cw_label(&facing->name);
    draw_role_text(g_fb, x, y + 14, 340, speaker, P->accent, TYPE_ACTION);
    cw_badges_draw_npc_strip(speaker, 604, y + 14);
    draw_role_wrapped_clean(g_fb, x, y + 44, 604 - x, 5, cw_say(&n->text), P->text, TYPE_BODY, y, bottom);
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
            draw_role_text(g_fb,72,130,490,cw_letter_ending(1),P->accent,TYPE_ACTION);
            draw_role_wrapped_clean(g_fb,72,176,490,6,cw_letter_ending(0),P->text,TYPE_BODY,160,340);
        } else {
            const CwLetter *page=&cw_letters[i];
            char title[100];
            snprintf(title,sizeof(title),"%02d.%d   %s",i/2+1,i%2+1,page->place);
            draw_role_text(g_fb,72,120,498,title,P->accent,TYPE_ACTION);
            const char *line=found?cw_letter_text(i):
                cw_lang("Siga a seta verde até este lugar. Converse ou examine o que estiver marcado e abra o caderno.",
                        "Follow the green arrow to this place. Talk to or inspect whoever is marked, then open the notebook.");
            draw_role_wrapped_clean(g_fb,72,162,490,6,line,P->text,TYPE_BODY,150,328);
            if (found) {
                int x=draw_action_hint(g_fb,P,72,332,glyph_confirm(),i==3?cw_lang("Enviar","Send"):i==15?cw_lang("As duas","Both"):cw_lang("Avançar","Next"));
                if (cw_letter_choice(i)) x=draw_action_hint(g_fb,P,x,332,"L",i==3?cw_lang("Ocultar endereço","Redact"):cw_lang("Só a revanche","Only the rematch"));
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
                     cw_visited_count(), cw_places(),
                     cw_popcount32(cw.prog.achievements), (unsigned)cw.prog.games_played);
            draw_role_text(g_fb, 72, 336, 496, prog_line, P->accent, TYPE_META);
        }
    }
    int fx = draw_action_hint(g_fb, P, 66, 368, "^v", cw_lang("Abas", "Tabs"));
    fx = draw_action_hint(g_fb, P, fx, 368, glyph_back(), cw_lang("Voltar", "Back"));
    if (cw.book_tab == 1) fx = draw_action_hint(g_fb, P, fx, 368, "<>", cw.quest_page ? cw_lang("Missões", "Quests") : cw_lang("Causos", "Stories"));
    if (cw.book_tab == 1 && cw.quest_page) {
        fx = draw_action_hint(g_fb, P, fx, 368, "L/R", cw_lang("Lista", "List"));
        draw_action_hint(g_fb, P, fx, 368, glyph_confirm(), cw_lang("Seguir", "Track"));
    } else if (cw.book_tab == 4) {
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
#include "world_guide.h"
#include "world_sayings.h"
#include "world_stories.h"
#include "world_greet.h"
#include "world_ai.h"
#include "world_hud.h"
#include "world_bus.h"
#include "world_flight.h"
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
    draw_action_hint(g_fb, P, 346, 365, glyph_confirm(),
                     cw.coin ? cw_lang("Pôr ficha e jogar", "Insert coin") : cw_lang("Encaixar e jogar", "Insert and play"));
    draw_action_hint(g_fb, P, 346, 404, glyph_back(), cw_lang("Voltar", "Back"));
}

typedef struct { int kind, idx, y, x, frame, flip, rise; } CwDrawItem;

/* The ground of one street. Joined sides cut it along the slanted edge, so that no filler hides a neighbour: every
   row of the window gets the stretch from lo to hi, and together the streets cover each pixel once. */
static void cw_draw_ground(int i, int ox, int oy) {
    const CwMap *m = &cw.land[i].map;
    const uint16_t *near = m->near;
    int w = c3_rd16(m->w), h = c3_rd16(m->h), u0 = ox - cw_land_u(i), v0 = oy - cw_land_v(i);
    const uint8_t *ground = cw.file + c3_rd32(m->bg_off);
    const uint16_t *paint = (const uint16_t *)ground;
    const uint32_t *cells = (const uint32_t *)(ground + 512);
    for (int r = v0 < 0 ? 0 : v0 >> 5; r < h >> 5 && r * 32 - v0 < C_H; r++) {
        int y = r * 32 - v0, lo[32], hi[32], left = C_W, right = 0;
        int top = y < 0 ? -y : 0, end = y + 32 > C_H ? C_H - y : 32;
        for (int j = top; j < end; j++) {
            int v = r * 32 + j, a = 0, b = w;
            if (near[3] && a < (961 - v) >> 1) a = (961 - v) >> 1;
            if (near[0] && a < 8 * v - 7679) a = 8 * v - 7679;
            if (near[2] && b > (3681 - v) >> 1) b = (3681 - v) >> 1;
            if (near[1] && b > 8 * v + 481) b = 8 * v + 481;
            lo[j] = a > u0 ? a - u0 : 0;
            hi[j] = b < u0 + C_W ? b - u0 : C_W;
            if (lo[j] >= hi[j]) continue;
            if (lo[j] < left) left = lo[j];
            if (hi[j] > right) right = hi[j];
        }
        for (int c = (u0 + left) >> 5; c * 32 - u0 < right; c++) {
            int x = c * 32 - u0;
            const uint8_t *s = ground + cells[r * (w >> 5) + c];
            for (int j = 0; j < end; j++) {
                int from = j < top || lo[j] <= x ? 0 : lo[j] - x;
                s = j < top ? cw_row(s, 32, NULL, 0, 0, paint)
                            : cw_row(s, 32, g_fb + (y + j) * C_W + x + from, from, hi[j] - x, paint);
            }
        }
    }
}

/* What stands in the streets around, cut to the window and ready to be sorted with people and cars by where it touches
   the ground. Something whose foot is past a joined side belongs to the neighbour. */
static int cw_queue_props(CwDrawItem *items, int n, int ox, int oy) {
    for (int i = 0; i < 9; i++) {
        const CwSection *s = &cw.land[i];
        if (s->room < 0 || !s->whole) continue;
        const uint16_t *near = s->map.near;
        int u = ox - cw_land_u(i), v = oy - cw_land_v(i);
        for (int k = 0; k < s->map.ov_count; k++) {
            const CwOverlay *ov = &s->map.overlays[k];
            int x = c3_rd16(ov->x), y = c3_rd16(ov->y), w = c3_rd16(ov->w), foot = c3_rd16(ov->sort_y);
            if (x - u >= C_W + 8 || x - u + w <= -8 || y - v >= C_H || y - v + c3_rd16(ov->h) <= 0) continue;
            int fx = x + w / 2 - ((CW_MAX_ROWS * 32 - foot) >> 1);
            if ((near[0] && foot > CW_MAX_ROWS * 32) || (near[2] && fx >= CW_MAX_COLS * 32) || (near[3] && fx < 0)) continue;
            /* Canopies and counters go over everything. */
            items[n++] = (CwDrawItem){1, k, ov->always_over ? 1 << 20 : foot + (i / 3 - 1) * CW_MAX_ROWS * 32, i, 0, 0, 0};
        }
    }
    return n;
}
static void cw_sort_items(CwDrawItem *items, int n) {
    for (int i = 1; i < n; i++) {
        CwDrawItem key = items[i];
        int j = i - 1;
        while (j >= 0 && items[j].y > key.y) { items[j + 1] = items[j]; j--; }
        items[j + 1] = key;
    }
}
static void cw_draw_land(int ox, int oy) {
    if (cw_joined()) /* Black where a street is missing at a corner. */
        for (int i = 0; i < 9; i++)
            if (cw.land[i].room < 0 && cw_in_sight(i, ox, oy)) { memset(g_fb, 0, sizeof(g_fb)); break; }
    for (int i = 0; i < 9; i++)
        if (cw.land[i].room >= 0 && cw.land[i].whole && (i == CW_HERE || cw_in_sight(i, ox, oy))) cw_draw_ground(i, ox, oy);
    cw.panes = cw.glazed = 0;
    for (int i = 0; i < 9; i++)
        if (cw.land[i].room >= 0 && cw.land[i].whole) cw_glaze(&cw.land[i], CW_OVERLAYS, ox - cw_land_u(i), oy - cw_land_v(i));
}

static void cw_draw(const CuratorPalette *P) {
    if (!cw.pack) return;
    if (cw.game_pov) { cw_badge_draw_game_pov(P); return; }
    if (cw.hist_shot) { cw_hist_draw_console_shot(P); return; }
    if (cw.hist_finale) { cw_hist_draw_finale(P); return; }
    if (cw.bus_ride) { cw_bus_draw_ride(P); return; }
    if (cw.fly.stage) { cw_fly_draw(P); return; }
    if (cw.reel) {
        const uint16_t *frame = cw.shots + (cw.reel - 1) * 400 * 300;
        for (int y = 0; y < C_H; y++) {
            const uint16_t *row = frame + (y * 5 / 8) * 400;
            for (int x = 0; x < C_W; x++) g_fb[y * C_W + x] = row[x * 5 / 8];
        }
        if (cw.reel == 4) cw_dim(cw.pack->holds[3] - cw.elapsed);
        return;
    }

    int dir = cw.pos.dir, smax_p = cw.step_max > 0 ? cw.step_max : cw.pack->walk_frames, mx, my, ox, oy;
    cw_feet(&mx, &my);
    int px = cw_px(mx, my), py = cw_py(mx, my);
    int light = abs(cw.crossing - CW_CROSS);
    if (!light) { memset(g_fb, 0, sizeof(g_fb)); return; }

    cw_camera(mx, my, &ox, &oy);
    cw.view_x = ox;
    cw.view_y = oy;

    if (cw.crossing && !g_prefs.reduce_motion) {
        int advance = CW_CROSS - light;
        int shift = cw.crossing > CW_CROSS ? advance * 2 : -advance * 2;
        mx += cw_dx[dir] * shift;
        my += cw_dy[dir] * shift;
        px = cw_px(mx, my);
        py = cw_py(mx, my);
    }

    CwMap *map = cw_map();
    cw_draw_land(ox, oy);

    if (map->slip_stage && cw.pos.stage == map->slip_stage) {
        int slip_x = c3_rd16(map->slip_x), slip_y = c3_rd16(map->slip_y);
        int x = cw_px(slip_x, slip_y) - ox, y = cw_py(slip_x, slip_y) - oy;
        fill_rect(g_fb, x - 2, y - 2, 26, 32, RGB565(92, 49, 34));
        fill_rect(g_fb, x, y, 22, 28, RGB565(255, 240, 189));
        fill_rect(g_fb, x + 8, y - 2, 6, 6, RGB565(242, 65, 49));
        for (int j = 0; j < 3; j++) fill_rect(g_fb, x + 4, y + 9 + j * 5, 14 - 2 * j, 2, RGB565(83, 74, 100));
    }

    int tint[4];
    cw_tint(tint);

    /* Y-sorted queue: Player + scheduled NPCs + moving 90s cars + Y-sorted overlays! */
    CwDrawItem items[CW_SPOTS + 9 * CW_OVERLAYS + CW_TRAFFIC + 1];
    int nitems = 0;

    {
        int pose = 0;
        if (!g_prefs.reduce_motion && (cw.moving || cw.crossing))
            /* One full stride per gait_px pixels. Running and pedalling take longer strides. */
            pose = (1 + cw.foot + 4 * cw.gait / (60 * (cw.riding || smax_p <= cw.pack->run_frames ? cw.pack->gait_px * 3 / 2 : cw.pack->gait_px))) & 3;
        int frame = (dir > 1 ? 2 : dir) * 4 + pose;
        if (cw.riding) frame = 12 + (dir > 1 ? 2 : dir) * 2 + (pose >> 1);
        int rise = !cw.riding && !(frame & 1) && (cw.moving || cw.crossing) && !g_prefs.reduce_motion;
        items[nitems++] = (CwDrawItem){0, -1, my, mx, frame, dir == 3, rise};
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
        int moving = !g_prefs.reduce_motion && ns->step > 0, stride = cw_stride(i, s, 32 * (smax - ns->step) / smax);
        if (s->sprite_base == CW_FOLK) {
            int view = ns->dir < 2 ? ns->dir : 2;
            frame = 3 * view + (!moving ? view < 2 ? 1 : 2 : view < 2 ? stride & 1 ? 1 : stride : stride & 1);
            if (moving && (stride & 1)) rise = cw_gait_of(i)->rise;
            if (cw.folk->crowd[cw.passer[i] - 1].talk) {
                nx += ns->dir == 2 ? -6 : ns->dir == 3 ? 6 : 0; /* Elbow room. */
                rise = !g_prefs.reduce_motion && cw_folk_turn(i) && cw.anim_frame / 9 % 5 % 2; /* Whoever has the floor puts the body into it. */
            }
            items[nitems++] = (CwDrawItem){0, i, ny, nx, frame, ns->dir == 3, rise};
            continue;
        }
        if (s->anim_kind == 1) {
            /* 4-frame sweeping with broom (Vó Lia morning!) */
            static const uint8_t sweep[8] = {0, 0, 1, 2, 3, 3, 2, 1};
            frame = s->sprite_base + sweep[(cw.anim_frame / 7) & 7];
            flip = (cw.anim_frame / 224) & 1;
        } else if (s->anim_kind == 3) {
            /* 2-frame seated people-watching & waving (Vó Lia evening!) */
            frame = s->sprite_base + (((cw.anim_frame / 70) % 5 == 0) ? 1 : 0);
            if (cw_animal(s)) /* A tail wags in bursts, and all the time while being petted. */
                frame = s->sprite_base + ((cw.anim_frame / 7 & 1) && (cw.anim_frame / 70 % 4 == 0 || (cw.say.pet && cw.say.petted == i)));
        } else if (s->anim_kind == 2 || s->anim_kind == 4 || (s->frames == 6 && s->facing)) {
            int facing = ns->dir < 2 ? ns->dir : 2;
            int phase = moving ? (facing == 2 ? stride & 1 : stride >> 1) : (facing == 2 ? 1 : 0);
            frame += facing * 2 + phase;
            flip = ns->dir == 3;
            rise = moving && (stride & 1);
        }
        if (frame >= s->sprite_base + s->frames || frame >= CW_SPRITES)
            frame = s->sprite_base;
        items[nitems++] = (CwDrawItem){0, i, ny, nx, frame, flip, rise};
    }

    for (int i = 0; i < CW_TRAFFIC; i++) {
        if (cw.traffic[i].active)
            items[nitems++] = (CwDrawItem){2, i, cw.traffic[i].y + 14, 0, 0, 0, 0};
    }

    nitems = cw_queue_props(items, nitems, ox, oy);
    cw_sort_items(items, nitems);
    for (int i = 0; i < nitems; i++) {
        if (items[i].kind == 0) {
            if (items[i].idx == -1 && cw.riding == 2) {
                /* Render player driving the real 1996 Silver Corsa! */
                CwCarState pcar = {1, items[i].x, items[i].y - 14, (cw.pos.dir == 3 || cw.pos.dir == 1) ? 1 : 0, 4, 0, 0, !cw.moving};
                cw_draw_car(&pcar, ox, oy);
            } else if (items[i].idx >= 0 && map->spots[items[i].idx].sprite_base == CW_FOLK) {
                int x = cw_px(items[i].x, items[i].y) - ox, y = cw_py(items[i].x, items[i].y) - oy;
                cw_shadow(x, y - 3, 13, 5, 92);
                cw_folk_draw(&cw.look[items[i].idx], items[i].frame, x, y - items[i].rise, items[i].flip);
            } else {
                cw_character(items[i].frame, cw_px(items[i].x, items[i].y) - ox, cw_py(items[i].x, items[i].y) - oy, items[i].flip, items[i].rise);
            }
        } else if (items[i].kind == 1)
            cw_blit_overlay(&cw.land[items[i].x], items[i].idx, ox - cw_land_u(items[i].x), oy - cw_land_v(items[i].x));
        else
            cw_draw_car(&cw.traffic[items[i].idx], ox, oy);
    }

    cw_draw_wind_and_particles(map, ox, oy);
    cw_light(ox, oy);
    if (tint[3] >= 35) {
        for (int i = 0; i < CW_TRAFFIC; i++) cw_headlights(&cw.traffic[i], ox, oy, tint[3]);
        if (cw.riding == 2) {
            CwCarState own = {1, mx, my - 14, dir == 3 || dir == 1, 4, 0, 0, 0};
            cw_headlights(&own, ox, oy, tint[3]);
        }
    }
    cw_ai_draw_world_bubbles(map, ox, oy);
    if (cw.crossing) { cw_dim(light); return; }

    /* Subtle exit chevron for interior bottom doors & street edge connectors */
    if (!cw.active_node && !cw.book && !cw.card) {
        cw_guide_update();
        for (int i = 0, gate = 0; i < CW_DOORS; i++) {
            CwDoor *door = &map->doors[i];
            if (!door->w) continue;
            uint16_t mark = i == cw.way_door ? P->positive : P->focus;
            if (door->room == CW_NOWHERE) { /* a gate in the side wall: its number, and an arrow out to the plane */
                char plate[40];
                int west = door->x < map->cols / 2, y = door->y * 32 + door->h * 16 - oy, tip = (west ? 6 - ox : map->cols * 32 - 7 - ox) + (west ? -1 : 1) * ((cw.anim_frame / 18) & 1) * 3;
                snprintf(plate, sizeof(plate), cw_lang("Portão %d · %s", "Gate %d · %s"), ++gate, cw_lang(cw_planes[cw_gate_plane(door)].pt, cw_planes[cw_gate_plane(door)].en));
                int w = typo_measure(TYPE_META, plate) + 16, x = west ? 4 - ox : map->cols * 32 - 4 - ox - w;
                cw_blend_rect(x, y - 56, w, 24, RGB565(18, 28, 40), 205);
                draw_role_text(g_fb, x + 8, y - 52, w, plate, mark, TYPE_META);
                for (int j = 0; j < 8; j++) fill_rect(g_fb, west ? tip + j * 2 : tip - j * 2, y - j * 2 - 2, 2, j * 4 + 4, P->canvas);
                for (int j = 0; j < 7; j++) fill_rect(g_fb, west ? tip + 2 + j * 2 : tip - 2 - j * 2, y - j * 2, 2, j * 4 + 1, mark);
            } else if (map->indoor && door->y >= 12) {
                if (cw_say_y < C_H) continue; /* Somebody is speaking there. */
                int x = door->x * 32 + door->w * 16 - ox;
                for (int j = 0; j < 6; j++) fill_rect(g_fb, x - 12 + 2 * j, 450 + 2 * j, 26 - 4 * j, 8, P->canvas);
                for (int j = 0; j < 5; j++) fill_rect(g_fb, x - 9 + 2 * j, 452 + 2 * j, 20 - 4 * j, 2, mark);
            } else if (!map->indoor && cw.pack->meta[door->room].indoor) {
                /* The open door and its mat are painted on the street; only the guided one gets an arrow. */
                int dx = door->x * 32 + door->w * 16, dy = (door->y+1)*32;
                int x = cw_px(dx, dy) - ox, y = cw_py(dx, dy) - oy;
                if (x>=20 && x<C_W-20 && y>0 && y<C_H-7) {
                    if (i==cw.way_door && y>40) {
                        int ay=y-22+((cw.anim_frame/18)&1)*3;
                        for (int j=0;j<7;j++) fill_rect(g_fb,x-14+2*j,ay+2*j,28-4*j,4,P->canvas);
                        for (int j=0;j<6;j++) fill_rect(g_fb,x-11+2*j,ay+1+2*j,22-4*j,2,mark);
                    }
                }
            } else if (!map->indoor && (door->x <= 2 || door->x >= map->cols - 3)) {
                /* Gentle pulsing street-edge arrow showing the road continues East/West! */
                int ex = door->x <= 2 ? 0 : map->cols * 32, ey = door->y * 32 + door->h * 16;
                int cx = cw_px(ex, ey) - ox, cy = cw_py(ex, ey) - oy;
                int pulse = ((cw.anim_frame / 18) & 1) * 3;
                if (cy > 40 && cy < C_H - 40 && cx > -32 && cx < C_W + 32) {
                    if (door->x <= 2) {
                        int ax = (cx < 12 ? 12 : cx) - pulse;
                        for (int j = 0; j < 7; j++) fill_rect(g_fb, ax + j * 2, cy - j * 2, 3, j * 4 + 2, mark);
                    } else {
                        int ax = (cx > C_W - 14 ? C_W - 14 : cx) + pulse;
                        for (int j = 0; j < 7; j++) fill_rect(g_fb, ax - j * 2, cy - j * 2, 3, j * 4 + 2, mark);
                    }
                }
            } else if (!map->indoor && door->h == 1 && (door->y <= 11 || door->y >= map->rows - 2)) {
                /* Gentle pulsing UP/DOWN cross-street arrow leading North (behind) or South (below)! */
                int ex = door->x * 32 + door->w * 16, ey = (door->y + (door->y > 11)) * 32;
                int cx = cw_px(ex, ey) - ox, cy = cw_py(ex, ey) - oy;
                int pulse = ((cw.anim_frame / 18) & 1) * 3;
                if (cx > 36 && cx < C_W - 36) {
                    if (door->y <= 11) {
                        int ay = cy - 6 - pulse;
                        if (ay >= 10 && ay < C_H - 40) {
                            for (int j = 0; j < 6; j++)
                                fill_rect(g_fb, cx - j * 2 - 1, ay + j * 2, j * 4 + 3, 2, mark);
                        }
                    } else if (cy < C_H + 32 && (cw_say_y == C_H || cy < cw_say_y)) {
                        int ay = (cy > C_H - 14 ? C_H - 14 : cy) + pulse;
                        for (int j = 0; j < 6; j++)
                            fill_rect(g_fb, cx - j * 2 - 1, ay - j * 2, j * 4 + 3, 2, mark);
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
    int strip = cw_hist_draw_hud_strip(P);
    cw_guide_draw(P);

    /* Top-right Weekday, Clock, Weather & Location Pill */
    {
        char badge[84];
        const char *wx = cw_rain(map) ? cw_lang(" · Chuva", " · Rain") :
                         cw_heat_level(map) >= 2 ? cw_lang(" · 39°C", " · 39C") : "";
        snprintf(badge, sizeof(badge), "%s %02d:%02d%s · %s",
                 cw_weekday_short(), cw.minute / 60, cw.minute % 60, wx, cw_label(&map->name));
        if (cw_shared(cw.pos.room) && cw.back.household) {
            size_t n = strlen(badge);
            const char *street = cw_label(&cw.pack->meta[cw.back.room].name), *rest = strstr(street, " ·");
            snprintf(badge + n, sizeof(badge) - n, " · %.*s", rest ? (int)(rest - street) : (int)strlen(street), street);
        }
        int bw = typo_measure(TYPE_META, badge) + 34;
        if (bw > C_W - 18 - strip) bw = C_W - 18 - strip;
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
    int cabinet = cw_cabinet();
    if (cabinet >= 0) label = gm_title(cabinet);
    else if (spot) label = cw_label(&spot->name);
    else if (door && door->room == CW_NOWHERE) label = cw_lang(cw_planes[cw_gate_plane(door)].go_pt, cw_planes[cw_gate_plane(door)].go_en);
    else if (door && door->room < cw.pack->room_count) label = cw_label(&cw.pack->meta[door->room].name);
    int w = typo_measure(TYPE_META, label) + 56;
    if (cw.say.time && w > 118 && (spot || door || cabinet >= 0 || bike_hint)) { /* A long name would run under the caption. */
        label = cabinet >= 0 ? cw_lang("Jogar", "Play") : spot && spot->sprite_base ? cw_lang("Falar", "Talk") : spot ? cw_lang("Ver", "Look") :
                door ? cw_lang("Entrar", "Enter") : cw_lang("Descer", "Get off");
        w = typo_measure(TYPE_META, label) + 56;
    }
    int y = py - oy > 396 && px - ox < w + 28 ? 94 : 426;
    cw_panel(P, 12, y, w, 42);
    draw_action_hint(g_fb, P, 25, y + 11, spot || door || cabinet >= 0 ? glyph_confirm() : bike_hint ? "L" : "Y", label);
}
