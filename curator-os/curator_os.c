/*
 * curator_os.c — Curator OS: Warm, Contemporary Gaming Library & Interactive Museum
 *
 * A complete controller-first, bilingual (pt-BR & en), accessible (Day / Night /
 * Auto / High Contrast / Enlarged Text reflow / Reduced Motion) Libretro frontend
 * built specifically for the R36HD (640x480 RGB565, MIPS32r2) and Mac Studio Emulator.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <sys/time.h>

#include "libretro.h"
#include "font.h"
#include "input.h"
#include "backlight.h"
#include "curator_tokens.h"
#include "curator_i18n.h"
#include "curator_audio.h"
#include "curator_draw.h"
#include "curator_art.h"
#include "curator_db.h"
#include "curator_cdb.h"

#define SAMPLE_RATE 44100
#define NAV_STACK_MAX 12

/* ---- Libretro callbacks ---- */
static retro_environment_t        env_cb         = NULL;
static retro_video_refresh_t      video_cb       = NULL;
static retro_audio_sample_t       audio_cb       = NULL;
static retro_audio_sample_batch_t audio_batch_cb = NULL;
static retro_input_poll_t         input_poll_cb  = NULL;
static retro_input_state_t        input_state_cb = NULL;

static uint16_t g_fb[C_W * C_H];

static long long now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000LL + tv.tv_usec / 1000LL;
}

/* ---- Navigation & Screen State ---- */
typedef enum {
    SCR_HOME = 0,
    SCR_LIBRARY,
    SCR_CONSOLE,
    SCR_COLLECTION,
    SCR_DETAILS,
    SCR_MUSEUM,
    SCR_ARTICLE,
    SCR_SEARCH,
    SCR_SETTINGS
} ScreenId;

typedef struct {
    ScreenId screen;
    int      nav_tab;       /* 0=Home, 1=Library, 2=Museum, 3=Settings */
    int      param;         /* platform idx, collection idx, game idx, or article idx */
    int      focus_zone;    /* screen-specific zone */
    int      sel;           /* primary list/shelf index */
    int      scroll;        /* scroll offset / reading paragraph offset */
    int      sub_tab;       /* sub-tab (Details tab, Collection filter, Library tab) */
    int      filter_mode;   /* Console filter: 0=All, 1=PT-BR, 2=Fav, 3=Unplayed */
    int      sort_mode;     /* Console sort: 0=Title, 1=Year, 2=Playtime */
} NavState;

static NavState g_st;
static NavState g_stack[NAV_STACK_MAX];
static int      g_stack_top = 0;

/* Filtered/sorted working index list for Console / Library / Search / Collection */
static int  g_list_idx[MAX_GAMES];
static int  g_list_count = 0;
static int  g_list_dirty = 1;

/* Home shelf memory (0=Hero, 1=Because You Played, 2=Favs, 3=Consoles, 4=History & Museum) */
static int  g_home_shelf_sel[5] = {0, 0, 0, 0, 0};

/* Overlays */
static int  g_letter_picker_open = 0;
static int  g_letter_picker_sel  = 0; /* 0='#', 1='A'..26='Z' */
static int  g_letter_present[27];

/* "Surprise Me" Classic Shuffle Modal */
static int  g_surprise_open     = 0;
static int  g_surprise_game_idx = -1;
static int  g_surprise_btn      = 0;  /* 0=Play, 1=Details, 2=Roll again */
static unsigned g_rng_state     = 0x9E3779B9u;

/* OnionOS-Style Quick Game Switcher Modal (L2+R2 or L2 on Home) */
static int  g_switcher_open     = 0;
static int  g_switcher_sel      = 0;
static int  g_switcher_games[6];
static int  g_switcher_cnt      = 0;

/* Scrollable Details viewport tracking */
static int  g_details_scroll_px = 0;
static int  g_details_max_px    = 0;

static int  g_search_kbd_focus = 1; /* 1 = typing on keyboard, 0 = browsing results */
static int  g_search_kbd_r = 0, g_search_kbd_c = 0;
static char g_search_query[64] = "";

/* Settled-selection artwork timer (180 ms debounce per Section 6) */
static int       g_last_art_game = -1;
static long long g_last_art_change_ms = 0;
static int       g_art_pending = 0;

/* Toast notification */
static char g_toast_msg[128] = "";
static int  g_toast_frames   = 0;

/* Error modal (e.g. incompatible save / missing file recovery) */
static int  g_error_modal    = 0; /* 0=none, 1=storage, 2=save_incompat */
static int  g_error_game_idx = -1;

/* Debug/QA state hook (allows automated headless QA harness to inspect/jump cleanly) */
static int  g_force_storage_err = 0;

static void show_toast(const char *msg) {
    if (!msg) return;
    strncpy(g_toast_msg, msg, sizeof(g_toast_msg) - 1);
    g_toast_msg[sizeof(g_toast_msg) - 1] = '\0';
    g_toast_frames = 120;
}

static void nav_push(ScreenId next_scr, int param) {
    if (g_stack_top < NAV_STACK_MAX) g_stack[g_stack_top++] = g_st;
    g_st.screen = next_scr;
    g_st.param  = param;
    g_st.focus_zone = 1; /* content zone */
    g_st.sel    = 0;
    g_st.scroll = 0;
    g_st.sub_tab = 0;
    g_list_dirty = 1;
}

static void nav_pop(void) {
    if (g_stack_top > 0) {
        g_st = g_stack[--g_stack_top];
        g_list_dirty = 1;
    } else if (g_st.screen != SCR_HOME) {
        g_st.screen = SCR_HOME;
        g_st.nav_tab = 0;
        g_st.focus_zone = 1;
        g_st.sel = 0;
        g_st.scroll = 0;
    }
}

static void nav_switch_top_tab(int tab) {
    g_stack_top = 0;
    g_st.nav_tab = tab;
    g_st.focus_zone = 1;
    g_st.sel = 0;
    g_st.scroll = 0;
    g_st.sub_tab = 0;
    g_st.filter_mode = 0;
    g_st.sort_mode = 0;
    g_list_dirty = 1;
    if      (tab == 0) g_st.screen = SCR_HOME;
    else if (tab == 1) g_st.screen = SCR_LIBRARY;
    else if (tab == 2) g_st.screen = SCR_MUSEUM;
    else               g_st.screen = SCR_SETTINGS;
}

/* ---- Semantic Controller Helpers (Section 8: Remappable Confirm / Back) ---- */
static bool btn_confirm_pressed(void) {
    return input_was_pressed(g_prefs.swap_ab ? FROG_BTN_B : FROG_BTN_A);
}
static bool btn_back_pressed(void) {
    return input_was_pressed(g_prefs.swap_ab ? FROG_BTN_A : FROG_BTN_B);
}
static const char *glyph_confirm(void) { return g_prefs.swap_ab ? "B" : "A"; }
static const char *glyph_back(void)    { return g_prefs.swap_ab ? "A" : "B"; }

/* ---- Sorting & List Building ---- */
static int g_sort_cmp_mode = 0;
static int cmp_game_idx(const void *a, const void *b) {
    const CuratorGame *ga = &g_games[*(const int *)a];
    const CuratorGame *gb = &g_games[*(const int *)b];
    if (g_sort_cmp_mode == 1) { /* Year descending, then title */
        if (ga->year != gb->year) return (gb->year - ga->year);
    } else if (g_sort_cmp_mode == 2) { /* Playtime descending, then title */
        if (ga->playtime_sec != gb->playtime_sec)
            return (gb->playtime_sec > ga->playtime_sec) ? 1 : -1;
    }
    int c = strcasecmp(ga->sort_title, gb->sort_title);
    return c ? c : strcasecmp(ga->title, gb->title);
}

static int find_hero_game(void) {
    /* 1. Most recently played game */
    int best = -1, best_rank = 999999;
    for (int i = 0; i < g_game_count; i++) {
        if (g_games[i].recent_rank > 0 && g_games[i].recent_rank < best_rank) {
            best_rank = g_games[i].recent_rank;
            best = i;
        }
    }
    if (best >= 0) return best;
    /* 2. First available favorited classic (e.g. Chrono Trigger PT-BR) */
    for (int i = 0; i < g_game_count; i++)
        if (g_games[i].available && g_games[i].favorite && g_games[i].story_en[0]) return i;
    /* 3. Any available game */
    for (int i = 0; i < g_game_count; i++)
        if (g_games[i].available) return i;
    return -1;
}

static void rebuild_current_list(void) {
    /* Remember currently selected game ID across language/sort/filter changes! */
    int prev_gid = (g_st.sel >= 0 && g_st.sel < g_list_count) ? g_list_idx[g_st.sel] : -1;
    g_list_count = 0;

    if (g_st.screen == SCR_CONSOLE) {
        const char *plat = g_platforms[g_st.param].id;
        for (int i = 0; i < g_game_count; i++) {
            const CuratorGame *g = &g_games[i];
            if (strcmp(g->platform, plat) != 0) continue;
            if (!g->available) continue; /* Console browser shows playable games; Classics view shows Missing! */
            if (g_st.filter_mode == 1 && !g->has_ptbr) continue;
            if (g_st.filter_mode == 2 && !g->favorite) continue;
            if (g_st.filter_mode == 3 && (g->playtime_sec > 0 || g->recent_rank > 0)) continue;
            if (g_st.filter_mode == 4 && !(cdb_game_flags(g->id) & CDB_FLAG_2P_COUCH)) continue;
            g_list_idx[g_list_count++] = i;
        }
        g_sort_cmp_mode = g_st.sort_mode;
        if (g_list_count > 1)
            qsort(g_list_idx, (size_t)g_list_count, sizeof(int), cmp_game_idx);
    } else if (g_st.screen == SCR_COLLECTION) {
        if (g_st.param >= 0 && g_st.param < g_collection_count) {
            const CuratorCollection *c = &g_collections[g_st.param];
            for (int i = 0; i < c->game_count; i++) {
                int gi = c->game_idx[i];
                if (g_st.sub_tab == 1 && !g_games[gi].available) continue;
                if (g_st.sub_tab == 2 &&  g_games[gi].available) continue;
                g_list_idx[g_list_count++] = gi;
            }
        }
    } else if (g_st.screen == SCR_SEARCH) {
        char fq[64];
        fold_str_ascii(g_search_query, fq, sizeof(fq));
        for (int i = 0; i < g_game_count; i++) {
            if (db_game_matches_query(&g_games[i], fq))
                g_list_idx[g_list_count++] = i;
        }
        g_sort_cmp_mode = 0;
        if (g_list_count > 1)
            qsort(g_list_idx, (size_t)g_list_count, sizeof(int), cmp_game_idx);
    } else if (g_st.screen == SCR_LIBRARY && g_st.sub_tab == 1) {
        /* Favorites view inside Library */
        for (int i = 0; i < g_game_count; i++)
            if (g_games[i].favorite) g_list_idx[g_list_count++] = i;
    } else if (g_st.screen == SCR_LIBRARY && g_st.sub_tab == 3) {
        /* Personal status list (Want to play / Playing / Finished) */
        for (int i = 0; i < g_game_count; i++)
            if (g_games[i].status != USTATUS_NONE) g_list_idx[g_list_count++] = i;
    }

    /* Restore previously selected game identity cleanly after resort/language change! */
    if (prev_gid >= 0 && g_list_count > 0) {
        int found = -1;
        for (int i = 0; i < g_list_count; i++) {
            if (g_list_idx[i] == prev_gid) { found = i; break; }
        }
        if (found >= 0) g_st.sel = found;
        else if (g_st.sel >= g_list_count) g_st.sel = g_list_count - 1;
    } else if (g_st.sel >= g_list_count) {
        g_st.sel = g_list_count > 0 ? g_list_count - 1 : 0;
    }
    if (g_st.sel < 0) g_st.sel = 0;
    g_list_dirty = 0;
}

static void compute_letter_buckets(void) {
    memset(g_letter_present, 0, sizeof(g_letter_present));
    for (int i = 0; i < g_list_count; i++) {
        const CuratorGame *g = &g_games[g_list_idx[i]];
        char c = (char)toupper((unsigned char)g->sort_title[0]);
        if (c >= 'A' && c <= 'Z') g_letter_present[c - 'A' + 1] = 1;
        else g_letter_present[0] = 1;
    }
}

static void jump_to_letter_bucket(int bucket) {
    for (int i = 0; i < g_list_count; i++) {
        const CuratorGame *g = &g_games[g_list_idx[i]];
        char c = (char)toupper((unsigned char)g->sort_title[0]);
        int b = (c >= 'A' && c <= 'Z') ? (c - 'A' + 1) : 0;
        if (b == bucket) {
            g_st.sel = i;
            g_st.scroll = (i > 2) ? i - 2 : 0;
            return;
        }
    }
}

/* ---- Platform Statistics ---- */
static int count_platform_games(const char *plat) {
    int n = 0;
    for (int i = 0; i < g_game_count; i++)
        if (g_games[i].available && strcmp(g_games[i].platform, plat) == 0) n++;
    return n;
}

static void count_collection_avail(const CuratorCollection *c, int *have_out, int *tot_out) {
    int h = 0;
    for (int i = 0; i < c->game_count; i++)
        if (g_games[c->game_idx[i]].available) h++;
    if (have_out) *have_out = h;
    if (tot_out)  *tot_out  = c->game_count;
}

/* ---- Safe Game Launch (respecting availability, storage, and session integrity) ---- */
static void attempt_launch_game(int gi) {
    if (gi < 0 || gi >= g_game_count) return;
    CuratorGame *g = &g_games[gi];
    if (!g->available) {
        /* Section 8: On an unavailable historical entry, Confirm opens Details! */
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        nav_push(SCR_DETAILS, gi);
        return;
    }
    if (g_force_storage_err || !g_storage_ok || !db_path_exists_local(db_game_active_path(g))) {
        curator_sfx(CSFX_ERROR, g_prefs.ui_sounds);
        g_error_modal = 1;
        g_error_game_idx = gi;
        return;
    }
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    if (db_launch_game(g)) {
        JournalEntry *je = journal_get(g->id, 1);
        if (je) { je->launches++; journal_save(SD_ROOT); }
        if (env_cb) env_cb(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
    } else {
        curator_sfx(CSFX_ERROR, g_prefs.ui_sounds);
        g_error_modal = 1;
        g_error_game_idx = gi;
    }
}

/* Pick a high-quality unplayed local classic for "Surprise Me" */
static int pick_surprise_gem(int avoid_idx) {
    int pool[256], cnt = 0;
    for (int i = 0; i < g_game_count && cnt < 256; i++) {
        if (!g_games[i].available || i == avoid_idx) continue;
        if (cdb_game_flags(g_games[i].id) & CDB_FLAG_GEM_PICK) pool[cnt++] = i;
    }
    if (cnt == 0) {
        for (int i = 0; i < g_game_count && cnt < 256; i++)
            if (g_games[i].available && i != avoid_idx) pool[cnt++] = i;
    }
    if (cnt == 0) return -1;
    g_rng_state ^= (unsigned)now_ms();
    g_rng_state = g_rng_state * 1664525u + 1013904223u;
    return pool[g_rng_state % (unsigned)cnt];
}

static void open_surprise_modal(void) {
    g_surprise_game_idx = pick_surprise_gem(g_surprise_game_idx);
    if (g_surprise_game_idx >= 0) {
        g_surprise_btn = 0;
        g_surprise_open = 1;
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    }
}

static void open_switcher_modal(void) {
    g_switcher_cnt = 0;
    /* Collect up to 6 most recently played available games (fallback to top favorites) */
    for (int r = 1; r <= 20 && g_switcher_cnt < 6; r++) {
        for (int i = 0; i < g_game_count && g_switcher_cnt < 6; i++) {
            if (g_games[i].available && g_games[i].recent_rank == r)
                g_switcher_games[g_switcher_cnt++] = i;
        }
    }
    if (g_switcher_cnt < 4) {
        for (int i = 0; i < g_game_count && g_switcher_cnt < 4; i++) {
            if (!g_games[i].available || !g_games[i].favorite) continue;
            int dup = 0;
            for (int k = 0; k < g_switcher_cnt; k++) if (g_switcher_games[k] == i) dup = 1;
            if (!dup) g_switcher_games[g_switcher_cnt++] = i;
        }
    }
    if (g_switcher_cnt > 0) {
        g_switcher_sel = 0;
        g_switcher_open = 1;
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    }
}

/* ---- Exact 640x480 Pointer Hit-Rect Registry (for R36HD Studio click support) ---- */
typedef enum {
    HIT_NONE = 0,
    HIT_TOP_TAB,
    HIT_TOP_SEARCH,
    HIT_TOP_THEME,
    HIT_HOME_HERO_PLAY,
    HIT_HOME_HERO_DETAIL,
    HIT_HOME_SHELF_TAB,
    HIT_HOME_SHELF_ITEM,
    HIT_LIB_SUBTAB,
    HIT_LIB_ITEM,
    HIT_CON_TOOLBAR,
    HIT_CON_ROW,
    HIT_CON_PREVIEW,
    HIT_COL_SUBTAB,
    HIT_COL_ROW,
    HIT_DET_BACK,
    HIT_DET_PLAY,
    HIT_DET_FAV,
    HIT_DET_TAB,
    HIT_DET_STORY_OPEN,
    HIT_DET_REL_ROW,
    HIT_DET_MEDAL_ROW,
    HIT_DET_MORE_ROW,
    HIT_MUSEUM_ROW,
    HIT_ARTICLE_GAME,
    HIT_SEARCH_KEY,
    HIT_SEARCH_ROW,
    HIT_SETTING_ROW,
    HIT_LETTER_CELL,
    HIT_SURPRISE_BTN,
    HIT_SWITCHER_ROW,
    HIT_ERROR_BTN,
    HIT_MODAL_CLOSE
} HitAction;

typedef struct {
    int x, y, w, h;
    HitAction act;
    int a, b;
} HitRect;

#define MAX_HIT_RECTS 128
static HitRect g_hits[MAX_HIT_RECTS];
static int     g_hit_count = 0;

static void hit_clear(void) { g_hit_count = 0; }
static void hit_add(int x, int y, int w, int h, HitAction act, int a, int b) {
    if (g_hit_count < MAX_HIT_RECTS) {
        g_hits[g_hit_count++] = (HitRect){ x, y, w, h, act, a, b };
    }
}

/* ---- Shared Chrome: Top Nav Bar + Compact Status Strip + Footer Action Bar ---- */
static void render_top_bar(const CuratorPalette *P) {
    fill_rect(g_fb, 0, 0, C_W, 44, P->surface);
    fill_rect(g_fb, 0, 44, C_W, 1, P->separator);

    const StrId nav_ids[4] = { STR_NAV_HOME, STR_NAV_LIBRARY, STR_NAV_MUSEUM, STR_NAV_SETTINGS };
    int x = 14;
    for (int i = 0; i < 4; i++) {
        const char *lbl = T(nav_ids[i]);
        int active = (g_st.nav_tab == i);
        int focused = (g_st.focus_zone == 0 && g_st.nav_tab == i);
        TypoRole role = active ? TYPE_ACTION : TYPE_BODY;
        int tw = typo_measure(role, lbl);
        int bw = tw + 18;
        if (active) {
            fill_rounded(g_fb, x, 8, bw, 28, 8, P->raised, 255);
            fill_rounded(g_fb, x + 8, 34, bw - 16, 3, 1, P->accent, 255);
        }
        if (focused) draw_focus_ring(g_fb, P, x, 8, bw, 28, 8, 0);
        draw_role_text(g_fb, x + 9, 13, tw + 4, lbl, active ? P->text : P->text2, role);
        hit_add(x, 4, bw, 36, HIT_TOP_TAB, i, 0);
        x += bw + 6;
    }

    /* Right side: compact search indicator + time + Day/Night dot */
    struct tm tmv;
    char clk[16];
    if (curator_clock_is_valid(&tmv)) {
        snprintf(clk, sizeof(clk), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    } else {
        snprintf(clk, sizeof(clk), "--:--");
    }
    int cw = typo_measure(TYPE_META, clk);
    draw_role_text(g_fb, C_W - 14 - cw, 14, cw + 4, clk, P->text2, TYPE_META);

    /* Subtle Day / Night / HC badge (clickable to toggle Day/Night!) */
    const char *mode_s = P->is_hc ? "HC" : (P->is_dark ? T(STR_NIGHT) : T(STR_DAY));
    int mw = typo_measure(TYPE_BADGE, mode_s);
    int mx = C_W - 22 - cw - mw - 12;
    fill_rounded(g_fb, mx, 11, mw + 12, 22, 6, P->raised, 255);
    stroke_rounded(g_fb, mx, 11, mw + 12, 22, 6, 1, P->separator);
    draw_role_text(g_fb, mx + 6, 15, mw + 4, mode_s, P->text2, TYPE_BADGE);
    hit_add(mx - 2, 6, mw + 16, 32, HIT_TOP_THEME, 0, 0);

    /* Search shortcut icon */
    int sx = mx - 28;
    if (sx > x + 6) {
        icon_search(g_fb, sx, 15, P->text2);
        hit_add(sx - 6, 6, 26, 32, HIT_TOP_SEARCH, 0, 0);
    }
}

static void render_footer(const CuratorPalette *P,
                          const char *c_lbl, const char *y_lbl,
                          const char *x_lbl, const char *b_lbl) {
    int fy = C_H - 32;
    fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
    fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
    int x = 14;
    if (c_lbl && *c_lbl) x = draw_action_hint(g_fb, P, x, fy + 7, glyph_confirm(), c_lbl);
    if (y_lbl && *y_lbl) x = draw_action_hint(g_fb, P, x, fy + 7, "Y", y_lbl);
    if (x_lbl && *x_lbl) x = draw_action_hint(g_fb, P, x, fy + 7, "X", x_lbl);
    if (b_lbl && *b_lbl) x = draw_action_hint(g_fb, P, x, fy + 7, glyph_back(), b_lbl);
}

/* ---- SCREEN 1: HOME (Return to play immediately + Curated Discovery) ---- */
static void render_home(const CuratorPalette *P) {
    int hero_gi = find_hero_game();
    int y = 54;
    int large = g_prefs.text_large;

    /* Disconnected storage recovery banner (Section 20) */
    if (g_force_storage_err || !g_storage_ok) {
        draw_card(g_fb, P, 16, y, C_W - 32, 64, 10, 0);
        fill_rounded(g_fb, 16, y, 6, 64, 3, P->error, 255);
        draw_text_ellipsized(g_fb, 32, y + 8, C_W - 60, T(STR_STORAGE_DISCONNECTED), P->error, large ? 78 : 72);
        draw_text_ellipsized(g_fb, 32, y + 32, C_W - 60, T(STR_STORAGE_DISCONNECTED_DESC), P->text2, large ? 66 : 62);
        y += 74;
    }

    /* Dominant Last-Played Hero Card (~44% usable screen height, focused on boot!) */
    int hero_h = large ? 198 : 184;
    draw_card(g_fb, P, 16, y, C_W - 32, hero_h, 12, 0);

    if (hero_gi >= 0) {
        const CuratorGame *hg = &g_games[hero_gi];
        uint16_t pacc = platform_accent_color(hg->platform, P->is_dark);
        fill_rounded(g_fb, 16, y, 6, hero_h, 3, pacc, 255);

        /* Artwork on left (preserving proportions) */
        int aw = large ? 148 : 162, ah = hero_h - 24;
        draw_art_frame(g_fb, P, db_game_active_cover(hg), hg->title, hg->platform,
                       32, y + 12, aw, ah, 1, 0);
        hit_add(32, y + 12, aw, ah, HIT_HOME_HERO_DETAIL, hero_gi, 0);

        /* Metadata & Primary Action on right */
        int rx = 32 + aw + 18;
        int rw = (C_W - 32) - (rx - 16) - 16;

        /* Eyebrow: Platform + Year + Session status */
        char eye[128];
        if (hg->year > 0)
            snprintf(eye, sizeof(eye), "%s  ·  %d", db_platform_name(hg->platform), hg->year);
        else
            snprintf(eye, sizeof(eye), "%s", db_platform_name(hg->platform));
        draw_role_text(g_fb, rx, y + 14, rw, eye, P->text2, TYPE_META);

        /* Title (clean Semibold hierarchy!) */
        draw_role_text(g_fb, rx, y + 36, rw, hg->title, P->text, TYPE_SECTION);

        /* Edition / Playtime / Session line (never fabricates playtime or fake dates!) */
        char meta[160];
        if (hg->playtime_sec > 0) {
            char pt[40];
            i18n_fmt_playtime(hg->playtime_sec, pt, sizeof(pt));
            snprintf(meta, sizeof(meta), "%s  ·  %s", db_game_active_edition(hg), pt);
        } else {
            snprintf(meta, sizeof(meta), "%s  ·  %s", db_game_active_edition(hg),
                     hg->has_savestate ? T(STR_SESSION_SAVED) : T(STR_NO_SESSION_SAVED));
        }
        draw_role_text(g_fb, rx, y + (large ? 68 : 64), rw, meta, P->positive, TYPE_META);

        /* Concise hook (only when curated) */
        const char *hk = (g_prefs.language == LANG_PT && hg->hook_pt[0]) ? hg->hook_pt : hg->hook_en;
        if (hk[0] && !large) {
            draw_role_wrapped(g_fb, rx, y + 88, rw, 2, hk, P->text2, TYPE_META, y + 86, y + hero_h - 48);
        }

        /* Primary CTA + Secondary Details CTA (auto-expands cleanly for Portuguese strings!) */
        int btn_y = y + hero_h - 46;
        int hero_focused = (g_st.focus_zone == 1 && g_st.sel == 0);
        const char *cta = (!g_storage_ok || g_force_storage_err) ? T(STR_RETRY_STORAGE)
                        : (hg->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY));
        int cta_need = typo_measure(TYPE_ACTION, cta) + 28;
        int bw1 = large ? (rw * 62 / 100) : 176;
        if (cta_need > bw1) bw1 = cta_need;
        if (bw1 > rw - 110) bw1 = rw - 110;
        draw_primary_btn(g_fb, P, rx, btn_y, bw1, 34, cta,
                         hero_focused && g_home_shelf_sel[0] == 0, 0);
        hit_add(rx, btn_y, bw1, 34, HIT_HOME_HERO_PLAY, hero_gi, 0);
        int bw2 = rw - bw1 - 12;
        if (bw2 >= 80) {
            draw_secondary_btn(g_fb, P, rx + bw1 + 12, btn_y, bw2, 34, T(STR_GAME_DETAILS),
                               hero_focused && g_home_shelf_sel[0] == 1, 0);
            hit_add(rx + bw1 + 12, btn_y, bw2, 34, HIT_HOME_HERO_DETAIL, hero_gi, 0);
        }
    }

    /* Below Hero: Curated Discovery Shelves (Because You Played, Favorites, Consoles, History & Museum) */
    int sy = y + hero_h + 14;
    int shelf_idx = (g_st.focus_zone == 1 && g_st.sel > 0) ? g_st.sel : 1; /* 1=Recs, 2=Favs, 3=Consoles, 4=Museum */
    const StrId shelf_titles[4] = { STR_BECAUSE_YOU_PLAYED, STR_FAVORITES, STR_EXPLORE_CONSOLE, STR_FROM_MUSEUM };

    /* Shelf tabs header */
    int sx = 18;
    for (int s = 0; s < 4; s++) {
        int active = (shelf_idx == s + 1);
        const char *st = T(shelf_titles[s]);
        TypoRole srole = active ? TYPE_ACTION : TYPE_META;
        int tw = typo_measure(srole, st);
        draw_role_text(g_fb, sx, sy, tw + 6, st, active ? P->text : P->text2, srole);
        if (active) fill_rounded(g_fb, sx, sy + 21, tw, 3, 1, P->accent, 255);
        hit_add(sx - 4, sy - 4, tw + 10, 28, HIT_HOME_SHELF_TAB, s + 1, 0);
        sx += tw + 16;
    }

    int card_y = sy + 28;
    int card_h = (C_H - 36) - card_y;
    if (card_h < 90) card_h = 90;
    int row_focused = (g_st.focus_zone == 1 && g_st.sel == shelf_idx);

    if (shelf_idx == 1) {
        /* Shelf 1: "Because you played <Hero>" — live graph recommendations from curator_extra.cdb! */
        int recs[12], rcnt = 0;
        const char *reasons[12];
        if (hero_gi >= 0) {
            const CdbGame *cg = cdb_find_game(g_games[hero_gi].id);
            if (cg) {
                for (uint16_t e = 0; e < cg->edge_count && rcnt < 12; e++) {
                    const CdbEdge *ed = &g_cdb.edges[cg->edge_start + e];
                    int gi = db_find_by_id(cdb_str(ed->target_id_str));
                    if (gi >= 0 && g_games[gi].available) {
                        recs[rcnt] = gi;
                        reasons[rcnt] = (g_prefs.language == LANG_PT && ed->reason_pt_str)
                                      ? cdb_str(ed->reason_pt_str) : cdb_str(ed->reason_en_str);
                        rcnt++;
                    }
                }
            }
        }
        /* Fallback to curated gems if hero has no CDB edges */
        if (rcnt == 0) {
            for (int i = 0; i < g_game_count && rcnt < 8; i++) {
                if (i != hero_gi && g_games[i].available && (cdb_game_flags(g_games[i].id) & CDB_FLAG_GEM_PICK)) {
                    recs[rcnt] = i;
                    reasons[rcnt] = T(STR_ESSENTIAL_CLASSICS);
                    rcnt++;
                }
            }
        }
        int cur = g_home_shelf_sel[1];
        if (cur >= rcnt) cur = rcnt > 0 ? rcnt - 1 : 0;
        g_home_shelf_sel[1] = cur;
        int vis = large ? 2 : 3;
        int first = (cur >= vis) ? cur - vis + 1 : 0;
        int gap = 12;
        int cw = (C_W - 32 - gap * (vis - 1)) / vis;
        for (int k = 0; k < vis && first + k < rcnt; k++) {
            int gi = recs[first + k];
            const CuratorGame *g = &g_games[gi];
            int cx = 16 + k * (cw + gap);
            int foc = row_focused && (first + k == cur);
            draw_card(g_fb, P, cx, card_y, cw, card_h, 10, foc);
            if (foc) draw_focus_ring(g_fb, P, cx, card_y, cw, card_h, 10, 0);
            draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                           cx + 10, card_y + 8, cw - 20, card_h - 54, 1, 0);
            draw_role_text(g_fb, cx + 10, card_y + card_h - 42, cw - 20, g->title, P->text, TYPE_ACTION);
            draw_role_text(g_fb, cx + 10, card_y + card_h - 21, cw - 20, reasons[first + k], P->text2, TYPE_META);
            hit_add(cx, card_y, cw, card_h, HIT_HOME_SHELF_ITEM, 1, gi);
        }
    } else if (shelf_idx == 2) {
        /* Shelf 2: Favorites — 3 generous readable cards (no cramped truncation!) */
        int favs[32], fcnt = 0;
        for (int i = 0; i < g_game_count && fcnt < 32; i++)
            if (g_games[i].favorite && g_games[i].available) favs[fcnt++] = i;
        int cur = g_home_shelf_sel[2];
        if (cur >= fcnt) cur = fcnt > 0 ? fcnt - 1 : 0;
        g_home_shelf_sel[2] = cur;
        int vis = large ? 2 : 3;
        int first = (cur >= vis) ? cur - vis + 1 : 0;
        int gap = 12;
        int cw = (C_W - 32 - gap * (vis - 1)) / vis;
        for (int k = 0; k < vis && first + k < fcnt; k++) {
            int gi = favs[first + k];
            const CuratorGame *g = &g_games[gi];
            int cx = 16 + k * (cw + gap);
            int foc = row_focused && (first + k == cur);
            draw_card(g_fb, P, cx, card_y, cw, card_h, 10, foc);
            if (foc) draw_focus_ring(g_fb, P, cx, card_y, cw, card_h, 10, 0);
            draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                           cx + 10, card_y + 8, cw - 20, card_h - 52, 1, 0);
            draw_role_wrapped(g_fb, cx + 10, card_y + card_h - 40, cw - 20, 2,
                              g->title, P->text, TYPE_META, card_y + card_h - 42, card_y + card_h - 2);
            hit_add(cx, card_y, cw, card_h, HIT_HOME_SHELF_ITEM, 2, gi);
        }
    } else if (shelf_idx == 3) {
        /* Shelf 3: Explore a Console */
        int cur = g_home_shelf_sel[3];
        if (cur >= MAX_PLATFORMS) cur = MAX_PLATFORMS - 1;
        int vis = large ? 3 : 4;
        int first = (cur >= vis) ? cur - vis + 1 : 0;
        int gap = 10;
        int cw = (C_W - 32 - gap * (vis - 1)) / vis;
        for (int k = 0; k < vis && first + k < MAX_PLATFORMS; k++) {
            int pi = first + k;
            int cx = 16 + k * (cw + gap);
            int foc = row_focused && (pi == cur);
            draw_card(g_fb, P, cx, card_y, cw, card_h, 10, foc);
            fill_rounded(g_fb, cx + 10, card_y + 10, cw - 20, 5, 2,
                         platform_accent_color(g_platforms[pi].id, P->is_dark), 255);
            if (foc) draw_focus_ring(g_fb, P, cx, card_y, cw, card_h, 10, 0);
            draw_text_ellipsized(g_fb, cx + 10, card_y + 24, cw - 20,
                                 db_platform_name(g_platforms[pi].id), P->text, large ? 74 : 68);
            char cnt[40];
            i18n_fmt_games_count(count_platform_games(g_platforms[pi].id), cnt, sizeof(cnt));
            draw_text_ellipsized(g_fb, cx + 10, card_y + 52, cw - 20, cnt, P->text2, 60);
            char yr[32];
            snprintf(yr, sizeof(yr), "%s · %d", g_platforms[pi].maker, g_platforms[pi].year);
            draw_text_ellipsized(g_fb, cx + 10, card_y + card_h - 24, cw - 20, yr, P->text2, 56);
            hit_add(cx, card_y, cw, card_h, HIT_HOME_SHELF_ITEM, 3, pi);
        }
    } else {
        /* Shelf 4: On This Day in Gaming (left card) + From the Museum (right card) */
        int cur = g_home_shelf_sel[4];
        int total_items = 1 + g_museum_count;
        if (cur >= total_items) cur = total_items - 1;
        g_home_shelf_sel[4] = cur;
        int vis = 2;
        int first = (cur >= vis) ? cur - vis + 1 : 0;
        int gap = 12;
        int cw = (C_W - 32 - gap) / 2;
        for (int k = 0; k < vis && first + k < total_items; k++) {
            int item = first + k;
            int cx = 16 + k * (cw + gap);
            int foc = row_focused && (item == cur);
            draw_card(g_fb, P, cx, card_y, cw, card_h, 10, foc);
            if (foc) draw_focus_ring(g_fb, P, cx, card_y, cw, card_h, 10, 0);
            if (item == 0) {
                const CdbMilestone *ms = cdb_today_milestone(0);
                if (ms) {
                    char tag[64];
                    snprintf(tag, sizeof(tag), "%s · %02d/%02d/%d", T(STR_ON_THIS_DAY), ms->day, ms->month, ms->year);
                    const char *mt = (g_prefs.language == LANG_PT) ? cdb_str(ms->title_pt_str) : cdb_str(ms->title_en_str);
                    const char *mb = (g_prefs.language == LANG_PT) ? cdb_str(ms->body_pt_str) : cdb_str(ms->body_en_str);
                    draw_text_ellipsized(g_fb, cx + 12, card_y + 10, cw - 24, tag, P->warning, 56);
                    draw_text_ellipsized(g_fb, cx + 12, card_y + 30, cw - 24, mt, P->text, large ? 72 : 66);
                    draw_wrapped_text(g_fb, cx + 12, card_y + 54, cw - 24, 3, 16, mb, P->text2, 56);
                }
            } else {
                const MuseumArticle *m = &g_museum[item - 1];
                const char *mt = (g_prefs.language == LANG_PT && m->title_pt[0]) ? m->title_pt : m->title_en;
                const char *ms = (g_prefs.language == LANG_PT && m->sub_pt[0]) ? m->sub_pt : m->sub_en;
                char tag[48];
                snprintf(tag, sizeof(tag), "%s  ·  %s", i18n_localize_category(m->category), m->era);
                draw_text_ellipsized(g_fb, cx + 12, card_y + 10, cw - 24, tag, P->accent, 58);
                draw_text_ellipsized(g_fb, cx + 12, card_y + 30, cw - 24, mt, P->text, large ? 74 : 68);
                draw_wrapped_text(g_fb, cx + 12, card_y + 56, cw - 24, 3, 16, ms, P->text2, 58);
            }
            hit_add(cx, card_y, cw, card_h, HIT_HOME_SHELF_ITEM, 4, item);
        }
    }

    /* Custom Home footer with real SEL glyph for Surprise Me (not B!) */
    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_CONFIRM));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "Y", T(STR_GAME_DETAILS));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "X", T(STR_SEARCH));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "SEL", T(STR_SURPRISE_ME));
        draw_action_hint(g_fb, P, fx, fy + 7, "L2", T(STR_QUICK_SWITCHER));
    }
}

/* ---- SCREEN 2: LIBRARY HUB (Consoles · Favorites · Collections · Status) ---- */
static void render_library(const CuratorPalette *P) {
    int large = g_prefs.text_large;
    int y = 54;

    /* Sub-tabs: Consoles | Favorites | Collections | My List */
    const StrId subs[4] = { STR_CONSOLES, STR_FAVORITES, STR_COLLECTIONS, STR_WANT_TO_PLAY };
    int tx = 16;
    for (int i = 0; i < 4; i++) {
        const char *lbl = T(subs[i]);
        font_set_render_scale(large ? 74 : 68);
        int tw = font_measure_text(lbl) + 18;
        font_set_render_scale(100);
        int active = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        fill_rounded(g_fb, tx, y, tw, 28, 8, active ? P->accent : P->surface, 255);
        if (!active) stroke_rounded(g_fb, tx, y, tw, 28, 8, 1, P->border);
        if (foc) draw_focus_ring(g_fb, P, tx, y, tw, 28, 8, active);
        font_set_render_scale(large ? 74 : 68);
        font_draw_text(g_fb, C_W, C_H, tx + 9, y + 5, lbl, active ? P->on_accent : P->text);
        font_set_render_scale(100);
        hit_add(tx, y, tw, 28, HIT_LIB_SUBTAB, i, 0);
        tx += tw + 8;
    }

    int body_y = y + 38;
    int body_h = C_H - 36 - body_y;

    if (g_st.sub_tab == 0) {
        /* Consoles grid (2 columns in Standard, 1 column in Large text reflow!) */
        int cols = large ? 1 : 2;
        int row_h = large ? 66 : 80;
        int gap = 10;
        int cw = (C_W - 32 - (cols - 1) * gap) / cols;
        int vis_rows = body_h / (row_h + gap);
        if (vis_rows < 1) vis_rows = 1;
        int cur_row = g_st.sel / cols;
        if (cur_row < g_st.scroll) g_st.scroll = cur_row;
        if (cur_row >= g_st.scroll + vis_rows) g_st.scroll = cur_row - vis_rows + 1;

        for (int r = 0; r < vis_rows; r++) {
            for (int c = 0; c < cols; c++) {
                int idx = (g_st.scroll + r) * cols + c;
                if (idx >= MAX_PLATFORMS) break;
                const PlatformInfo *pi = &g_platforms[idx];
                int cx = 16 + c * (cw + gap);
                int cy = body_y + r * (row_h + gap);
                int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
                draw_card(g_fb, P, cx, cy, cw, row_h, 10, foc);
                fill_rounded(g_fb, cx, cy, 6, row_h, 3, platform_accent_color(pi->id, P->is_dark), 255);
                if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, row_h, 10, 0);

                draw_text_ellipsized(g_fb, cx + 16, cy + 10, cw - 28,
                                     db_platform_name(pi->id), P->text, large ? 84 : 78);
                char cnt[48];
                i18n_fmt_games_count(count_platform_games(pi->id), cnt, sizeof(cnt));
                char sub[96];
                snprintf(sub, sizeof(sub), "%s · %d · %s", pi->maker, pi->year, cnt);
                draw_text_ellipsized(g_fb, cx + 16, cy + (large ? 38 : 36), cw - 28, sub, P->text2, 62);
                if (!large) {
                    const char *sm = (g_prefs.language == LANG_PT) ? pi->summary_pt : pi->summary_en;
                    draw_text_ellipsized(g_fb, cx + 16, cy + 56, cw - 28, sm, P->text2, 56);
                }
                hit_add(cx, cy, cw, row_h, HIT_LIB_ITEM, idx, 0);
            }
        }
    } else if (g_st.sub_tab == 2) {
        /* Editorial Collections list with truthful Available vs Total progress */
        int row_h = large ? 76 : 68;
        int gap = 8;
        int vis = body_h / (row_h + gap);
        if (vis < 1) vis = 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        for (int i = 0; i < vis && g_st.scroll + i < g_collection_count; i++) {
            int ci = g_st.scroll + i;
            const CuratorCollection *col = &g_collections[ci];
            int cy = body_y + i * (row_h + gap);
            int foc = (g_st.focus_zone == 1 && g_st.sel == ci);
            draw_card(g_fb, P, 16, cy, C_W - 32, row_h, 10, foc);
            fill_rounded(g_fb, 16, cy, 6, row_h, 3, platform_accent_color(col->platform, P->is_dark), 255);
            if (foc) draw_focus_ring(g_fb, P, 16, cy, C_W - 32, row_h, 10, 0);

            const char *ct = (g_prefs.language == LANG_PT) ? col->title_pt : col->title_en;
            const char *cr = (g_prefs.language == LANG_PT) ? col->rationale_pt : col->rationale_en;
            int have = 0, tot = 0;
            count_collection_avail(col, &have, &tot);
            char prog[64];
            i18n_fmt_classics_progress(have, tot, prog, sizeof(prog));

            draw_text_ellipsized(g_fb, 32, cy + 8, C_W - 220, ct, P->text, large ? 82 : 76);
            draw_text_ellipsized(g_fb, C_W - 210, cy + 10, 184, prog, P->positive, 58);
            draw_text_ellipsized(g_fb, 32, cy + (large ? 40 : 38), C_W - 60, cr, P->text2, 60);
            hit_add(16, cy, C_W - 32, row_h, HIT_LIB_ITEM, ci, 0);
        }
    } else {
        /* Favorites (sub_tab=1) or Personal Status (sub_tab=3) */
        if (g_list_dirty) rebuild_current_list();
        if (g_list_count == 0) {
            draw_card(g_fb, P, 16, body_y, C_W - 32, 90, 10, 0);
            draw_text_ellipsized(g_fb, 32, body_y + 32, C_W - 64,
                                 T(STR_NO_SEARCH_RESULTS), P->text2, 74);
        } else {
            int row_h = large ? 48 : 42;
            int vis = body_h / (row_h + 4);
            if (vis < 1) vis = 1;
            if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
            if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
            for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
                int idx = g_st.scroll + i;
                const CuratorGame *g = &g_games[g_list_idx[idx]];
                int cy = body_y + i * (row_h + 4);
                int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
                fill_rounded(g_fb, 16, cy, C_W - 32, row_h, 8, foc ? P->raised : P->surface, 255);
                stroke_rounded(g_fb, 16, cy, C_W - 32, row_h, 8, 1, foc ? P->focus : P->separator);
                if (foc) draw_focus_ring(g_fb, P, 16, cy, C_W - 32, row_h, 8, 0);
                draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                               24, cy + 5, row_h - 10, row_h - 10, 1, 1);
                draw_text_ellipsized(g_fb, 24 + row_h, cy + 6, C_W - 220, g->title, P->text, large ? 78 : 70);
                draw_text_ellipsized(g_fb, 24 + row_h, cy + (large ? 28 : 24), 260,
                                     db_platform_name(g->platform), P->text2, 58);
                const char *av = g->available ? (g->has_ptbr ? "PT-BR" : T(STR_AVAILABLE)) : T(STR_NOT_IN_LIBRARY);
                draw_text_ellipsized(g_fb, C_W - 155, cy + 12, 130, av,
                                     g->available ? P->positive : P->warning, 58);
                hit_add(16, cy, C_W - 32, row_h, HIT_LIB_ITEM, idx, 0);
            }
        }
    }

    render_footer(P, T(STR_CONFIRM), (g_st.sub_tab == 1 || g_st.sub_tab == 3) ? T(STR_GAME_DETAILS) : NULL,
                  T(STR_SEARCH), T(STR_BACK));
}

/* ---- SCREEN 3: CONSOLE BROWSER (55/45 split or Single-Column Large Reflow + Letter Picker!) ---- */
static void render_console_browser(const CuratorPalette *P) {
    if (g_list_dirty) rebuild_current_list();
    const PlatformInfo *pi = &g_platforms[g_st.param];
    int large = g_prefs.text_large;

    /* Compact Platform Identity Header (y = 50..88) */
    int hy = 50;
    fill_rounded(g_fb, 16, hy, 5, 34, 2, platform_accent_color(pi->id, P->is_dark), 255);
    draw_text_ellipsized(g_fb, 28, hy, 250, db_platform_name(pi->id), P->text, large ? 88 : 82);

    char sub[80];
    i18n_fmt_games_count(g_list_count, sub, sizeof(sub));
    draw_text_ellipsized(g_fb, 28, hy + 22, 240, sub, P->text2, 58);

    /* Visible Controller-Operable Toolbar (Zone 2): [A-Z] [Filter] [Classics] [Sort] */
    const char *az_lbl = (g_st.sort_mode == 0) ? T(STR_JUMP_TO_LETTER) : T(STR_BROWSE_AZ);
    const char *flt_lbl = g_st.filter_mode == 0 ? T(STR_ALL)
                        : g_st.filter_mode == 1 ? T(STR_PTBR_ONLY)
                        : g_st.filter_mode == 2 ? T(STR_FAVORITES)
                        : g_st.filter_mode == 3 ? T(STR_UNPLAYED) : T(STR_COUCH_2P);
    const char *srt_lbl = g_st.sort_mode == 0 ? T(STR_SORT_TITLE)
                        : g_st.sort_mode == 1 ? T(STR_SORT_YEAR) : T(STR_SORT_PLAYTIME);
    const char *tb_labels[4] = { az_lbl, flt_lbl, T(STR_CLASSICS), srt_lbl };
    int tb_y = 92;
    int tx = 16;
    for (int i = 0; i < 4; i++) {
        font_set_render_scale(60);
        int bw = font_measure_text(tb_labels[i]) + 16;
        font_set_render_scale(100);
        int active = (i == 1 && g_st.filter_mode > 0);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        fill_rounded(g_fb, tx, tb_y, bw, 24, 7, active ? P->accent : P->surface, 255);
        if (!active) stroke_rounded(g_fb, tx, tb_y, bw, 24, 7, 1, P->border);
        if (foc) draw_focus_ring(g_fb, P, tx, tb_y, bw, 24, 7, active);
        font_set_render_scale(60);
        font_draw_text(g_fb, C_W, C_H, tx + 8, tb_y + 4, tb_labels[i], active ? P->on_accent : P->text);
        font_set_render_scale(100);
        hit_add(tx, tb_y, bw, 24, HIT_CON_TOOLBAR, i, 0);
        tx += bw + 7;
    }

    /* Main Content Area (y = 124 .. C_H - 38) */
    int cy0 = 124;
    int ch  = C_H - 38 - cy0;

    if (g_list_count == 0) {
        draw_card(g_fb, P, 16, cy0, C_W - 32, 100, 10, 0);
        draw_text_ellipsized(g_fb, 32, cy0 + 24, C_W - 64, T(STR_NO_SEARCH_RESULTS), P->text, 76);
        draw_text_ellipsized(g_fb, 32, cy0 + 54, C_W - 64, T(STR_RESET_FILTERS), P->accent, 66);
    } else if (large) {
        /* Section 7 Reflow: Large Text uses a readable single-column layout (no squeezed panels!) */
        int row_h = 48;
        int vis = ch / (row_h + 4);
        if (vis < 1) vis = 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        int settled_list = (now_ms() - g_last_art_change_ms >= 180) ? 1 : 0;
        int decoded_this_frame = 0;
        for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
            int idx = g_st.scroll + i;
            const CuratorGame *g = &g_games[g_list_idx[idx]];
            int ry = cy0 + i * (row_h + 4);
            int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
            fill_rounded(g_fb, 16, ry, C_W - 32, row_h, 8, foc ? P->raised : P->surface, 255);
            stroke_rounded(g_fb, 16, ry, C_W - 32, row_h, 8, foc ? 2 : 1, foc ? P->focus : P->separator);
            if (foc) draw_focus_ring(g_fb, P, 16, ry, C_W - 32, row_h, 8, 0);
            int can_dec = 0;
            if (settled_list && !decoded_this_frame && !art_get_slot(db_game_active_cover(g), 0)) {
                can_dec = 1; decoded_this_frame = 1;
            }
            draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                           24, ry + 6, 36, 36, can_dec, 1);
            draw_text_ellipsized(g_fb, 68, ry + 10, C_W - 160, g->title, P->text, 84);
            if (g->has_ptbr) draw_text_ellipsized(g_fb, C_W - 84, ry + 14, 60, "PT-BR", P->positive, 64);
            hit_add(16, ry, C_W - 32, row_h, HIT_CON_ROW, idx, 0);
        }
    } else {
        /* Standard 55% Left List / 45% Right Preview Split */
        int list_w = 340;
        int prev_x = 16 + list_w + 12;
        int prev_w = C_W - prev_x - 16;

        int row_h = g_prefs.density_compact ? 30 : 38;
        int vis = ch / (row_h + 3);
        if (vis < 1) vis = 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        int settled_rows = (now_ms() - g_last_art_change_ms >= 180) ? 1 : 0;
        int row_dec = 0;
        for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
            int idx = g_st.scroll + i;
            const CuratorGame *g = &g_games[g_list_idx[idx]];
            int ry = cy0 + i * (row_h + 3);
            int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
            fill_rounded(g_fb, 16, ry, list_w, row_h, 8, foc ? P->raised : P->surface, 255);
            if (P->is_hc)
                stroke_rounded(g_fb, 16, ry, list_w, row_h, 8, 1, foc ? P->focus : P->border);
            else if (foc)
                stroke_rounded(g_fb, 16, ry, list_w, row_h, 8, 1, P->separator);
            if (foc) draw_focus_ring(g_fb, P, 16, ry, list_w, row_h, 8, 0);

            int text_x = 24;
            if (!g_prefs.density_compact) {
                /* Progressive 1-per-frame decode once scroll settles -> all 7 thumbnails fill in! */
                int can_dec = 0;
                if (settled_rows && !row_dec && !art_get_slot(db_game_active_cover(g), 0)) {
                    can_dec = 1; row_dec = 1;
                }
                draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                               22, ry + 4, 30, 30, can_dec, 1);
                text_x = 58;
            }
            int right_pad = g->has_ptbr ? 54 : (g->favorite ? 24 : 10);
            draw_text_ellipsized(g_fb, text_x, ry + (g_prefs.density_compact ? 6 : 9),
                                 list_w - (text_x - 16) - right_pad, g->title, P->text, 66);
            if (g->favorite) icon_star(g_fb, 16 + list_w - 20, ry + row_h / 2 - 6, P->warning, 1);
            if (g->has_ptbr) draw_text_ellipsized(g_fb, 16 + list_w - (g->favorite ? 64 : 46),
                                                  ry + row_h / 2 - 7, 42, "PT-BR", P->positive, 52);
            hit_add(16, ry, list_w, row_h, HIT_CON_ROW, idx, 0);
        }

        /* Right Preview Panel (45% width): clean art OR intentional non-duplicate no-cover layout! */
        int cur_gi = g_list_idx[g_st.sel];
        const CuratorGame *cg = &g_games[cur_gi];
        long long tnow = now_ms();
        if (cur_gi != g_last_art_game) {
            g_last_art_game = cur_gi;
            g_last_art_change_ms = tnow;
        }
        int settled = (tnow - g_last_art_change_ms >= 180) ? 1 : 0;
        g_art_pending = settled ? 0 : 1;

        draw_card(g_fb, P, prev_x, cy0, prev_w, ch, 10, 0);
        hit_add(prev_x, cy0, prev_w, ch, HIT_CON_PREVIEW, cur_gi, 0);
        ArtSlot *pslot = NULL;
        int pst = art_check_state(db_game_active_cover(cg), settled, &pslot);
        const char *ser = cdb_game_series(cg->id);
        int is2p = (cdb_game_flags(cg->id) & CDB_FLAG_2P_COUCH) != 0;
        char mline[128] = "";
        if (cg->dev[0] && cg->year > 0) snprintf(mline, sizeof(mline), "%d · %s%s", cg->year, cg->dev, is2p ? " · 2P" : "");
        else if (cg->year > 0)          snprintf(mline, sizeof(mline), "%d · %s%s", cg->year, db_platform_name(cg->platform), is2p ? " · 2P" : "");
        else if (ser[0])                snprintf(mline, sizeof(mline), "%s%s", ser, is2p ? " · 2P" : "");
        else                            snprintf(mline, sizeof(mline), "%s%s", db_platform_name(cg->platform), is2p ? " · 2P" : "");
        const char *hk = (g_prefs.language == LANG_PT && cg->hook_pt[0]) ? cg->hook_pt : cg->hook_en;

        if (pst == ART_LOADED && pslot) {
            int art_h = ch - 122;
            if (art_h < 100) art_h = 100;
            art_blit_contained(g_fb, P, pslot, prev_x + 12, cy0 + 12, prev_w - 24, art_h, 1);
            int ty = cy0 + art_h + 18;
            draw_role_text(g_fb, prev_x + 12, ty, prev_w - 24, cg->title, P->text, TYPE_ACTION);
            draw_role_text(g_fb, prev_x + 12, ty + 21, prev_w - 24, mline, P->text2, TYPE_META);
            if (hk[0])
                draw_role_wrapped(g_fb, prev_x + 12, ty + 41, prev_w - 24, 2, hk, P->text2, TYPE_META, ty + 39, cy0 + ch - 24);
        } else if (pst == ART_LOADING) {
            int art_h = ch - 122;
            if (art_h < 100) art_h = 100;
            fill_rounded(g_fb, prev_x + 12, cy0 + 12, prev_w - 24, art_h, 8, P->raised, 255);
            int ty = cy0 + art_h + 18;
            draw_role_text(g_fb, prev_x + 12, ty, prev_w - 24, cg->title, P->text, TYPE_ACTION);
            draw_role_text(g_fb, prev_x + 12, ty + 21, prev_w - 24, mline, P->text2, TYPE_META);
        } else {
            /* Clean No-Cover Preview: small platform badge + full 2-3 line Title ONCE + verified info! */
            uint16_t acc = platform_accent_color(cg->platform, P->is_dark);
            fill_rounded(g_fb, prev_x + 14, cy0 + 16, 4, 24, 2, acc, 255);
            draw_role_text(g_fb, prev_x + 26, cy0 + 19, prev_w - 40, db_platform_name(cg->platform), P->text2, TYPE_META);
            int ty = cy0 + 48;
            int th = draw_role_wrapped(g_fb, prev_x + 14, ty, prev_w - 28, 3, cg->title, P->text, TYPE_SECTION, ty, ty + 84);
            ty += th + 8;
            draw_role_text(g_fb, prev_x + 14, ty, prev_w - 28, mline, P->text2, TYPE_META);
            ty += 22;
            if (cg->genre[0]) {
                draw_role_text(g_fb, prev_x + 14, ty, prev_w - 28, cg->genre, P->accent, TYPE_META);
                ty += 22;
            }
            if (hk[0]) {
                ty += draw_role_wrapped(g_fb, prev_x + 14, ty, prev_w - 28, 4, hk, P->text2, TYPE_META, ty, cy0 + ch - 46);
            }
            const char *nc = (g_prefs.language == LANG_PT) ? "Capa indisponível" : "Cover unavailable";
            draw_role_text(g_fb, prev_x + 14, cy0 + ch - 40, prev_w - 28, nc, P->disabled, TYPE_META);
        }

        /* Index + mini Brazil flag if translated */
        int by = cy0 + ch - 24;
        if (cg->has_ptbr) {
            draw_mini_br_flag(g_fb, prev_x + 13, by + 2, 18, 12);
            draw_text_ellipsized(g_fb, prev_x + 37, by, 72, "PT-BR", P->positive, 56);
        }
        char idxs[24];
        snprintf(idxs, sizeof(idxs), "%d / %d", g_st.sel + 1, g_list_count);
        font_set_render_scale(56);
        int iw = font_measure_text(idxs);
        font_draw_text(g_fb, C_W, C_H, prev_x + prev_w - 12 - iw, by, idxs, P->text2);
        font_set_render_scale(100);
    }

    render_footer(P, T(STR_PLAY), T(STR_GAME_DETAILS), T(STR_SEARCH), T(STR_BACK));
}

/* ---- SCREEN 4: EDITORIAL CLASSICS (All / Available / Missing — Honest, Never Fake Play!) ---- */
static void render_collection(const CuratorPalette *P) {
    if (g_list_dirty) rebuild_current_list();
    if (g_st.param < 0 || g_st.param >= g_collection_count) return;
    const CuratorCollection *col = &g_collections[g_st.param];
    int large = g_prefs.text_large;

    int have = 0, tot = 0;
    count_collection_avail(col, &have, &tot);

    /* Editorial Header Card */
    int hy = 50;
    const char *ct = (g_prefs.language == LANG_PT) ? col->title_pt : col->title_en;
    const char *cr = (g_prefs.language == LANG_PT) ? col->rationale_pt : col->rationale_en;
    draw_text_ellipsized(g_fb, 16, hy, C_W - 32, ct, P->text, large ? 86 : 80);

    char meta[128];
    char prog[64];
    i18n_fmt_classics_progress(have, tot, prog, sizeof(prog));
    snprintf(meta, sizeof(meta), "%s  ·  %s %s", prog, col->editor, col->rev);
    draw_text_ellipsized(g_fb, 16, hy + 24, C_W - 32, meta, P->positive, 58);
    draw_text_ellipsized(g_fb, 16, hy + 42, C_W - 32, cr, P->text2, 56);

    /* Filter tabs: All | Available | Missing */
    const StrId ft[3] = { STR_ALL, STR_AVAILABLE, STR_MISSING };
    int ty = hy + 64, tx = 16;
    for (int i = 0; i < 3; i++) {
        font_set_render_scale(64);
        int bw = font_measure_text(T(ft[i])) + 18;
        font_set_render_scale(100);
        int act = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        fill_rounded(g_fb, tx, ty, bw, 24, 7, act ? P->accent : P->surface, 255);
        if (!act) stroke_rounded(g_fb, tx, ty, bw, 24, 7, 1, P->border);
        if (foc) draw_focus_ring(g_fb, P, tx, ty, bw, 24, 7, act);
        font_set_render_scale(64);
        font_draw_text(g_fb, C_W, C_H, tx + 9, ty + 3, T(ft[i]), act ? P->on_accent : P->text);
        font_set_render_scale(100);
        hit_add(tx, ty, bw, 24, HIT_COL_SUBTAB, i, 0);
        tx += bw + 8;
    }

    int ly = ty + 32;
    int lh = C_H - 36 - ly;
    int row_h = large ? 54 : 46;
    int vis = lh / (row_h + 4);
    if (vis < 1) vis = 1;
    if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
    if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

    for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
        int idx = g_st.scroll + i;
        const CuratorGame *g = &g_games[g_list_idx[idx]];
        int ry = ly + i * (row_h + 4);
        int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
        fill_rounded(g_fb, 16, ry, C_W - 32, row_h, 8, foc ? P->raised : P->surface, 255);
        stroke_rounded(g_fb, 16, ry, C_W - 32, row_h, 8, 1, foc ? P->focus : P->separator);
        if (foc) draw_focus_ring(g_fb, P, 16, ry, C_W - 32, row_h, 8, 0);

        if (g->available) icon_check(g_fb, 26, ry + row_h / 2 - 6, P->positive);
        else              icon_lock(g_fb, 26, ry + row_h / 2 - 6, P->warning);

        draw_text_ellipsized(g_fb, 48, ry + 6, C_W - 230, g->title,
                             g->available ? P->text : P->text2, large ? 76 : 70);
        const char *hk = (g_prefs.language == LANG_PT && g->hook_pt[0]) ? g->hook_pt : g->hook_en;
        draw_text_ellipsized(g_fb, 48, ry + (large ? 30 : 25), C_W - 230, hk, P->text2, 56);

        const char *badge = g->available ? T(STR_AVAILABLE_ON_DEVICE) : T(STR_NOT_IN_LIBRARY);
        draw_text_ellipsized(g_fb, C_W - 178, ry + row_h / 2 - 7, 152, badge,
                             g->available ? P->positive : P->warning, 54);
        hit_add(16, ry, C_W - 32, row_h, HIT_COL_ROW, idx, 0);
    }

    const char *c_hint = T(STR_GAME_DETAILS);
    if (g_list_count > 0 && g_st.sel < g_list_count) {
        c_hint = g_games[g_list_idx[g_st.sel]].available ? T(STR_PLAY) : T(STR_MISSING_PLAY_HINT);
    }
    render_footer(P, c_hint, T(STR_GAME_DETAILS), NULL, T(STR_BACK));
}

/* ---- SCREEN 5: IMMERSIVE GAME DETAIL PAGE + FULL-SCREEN STORY READER ----
 * Layout (640x480):
 *   0-31   : Compact contextual header (back to console/library + quiet clock)
 *  32-255  : 224px Visual Hero (authentic 640x224 landscape scene w/ scrim OR
 *            intentional portrait/missing-art matte fallback; collapses to 38px
 *            reading bar in Story Reader Mode!)
 * 256-287  : Lightweight underline local tabs (no noisy pill borders)
 * 288-447  : Calm borderless editorial content with Source Sans 3 Regular/Semibold
 * 448-479  : Contextual controller footer
 */
static void render_details(const CuratorPalette *P) {
    if (g_st.param < 0 || g_st.param >= g_game_count) return;
    const CuratorGame *g = &g_games[g_st.param];
    const CdbGame *cg_meta = cdb_find_game(g->id);
    const JournalEntry *je = journal_get(g->id, 0);
    int large = g_prefs.text_large;
    int reader_mode = (g_st.sub_tab == 1 && g_st.focus_zone == 3);

    /* 1. Compact Contextual Header (y = 0..31, replaces global nav bar on Game Page!) */
    fill_rect(g_fb, 0, 0, C_W, 32, P->surface);
    fill_rect(g_fb, 0, 31, C_W, 1, P->separator);
    char ctx_hdr[120];
    snprintf(ctx_hdr, sizeof(ctx_hdr), "< %s", db_platform_name(g->platform));
    draw_role_text(g_fb, 16, 7, 260, ctx_hdr, P->text2, TYPE_META);
    hit_add(0, 0, 260, 32, HIT_DET_BACK, 0, 0);

    struct tm tmv;
    char clk[16];
    if (curator_clock_is_valid(&tmv)) snprintf(clk, sizeof(clk), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    else snprintf(clk, sizeof(clk), "--:--");
    int clkw = typo_measure(TYPE_META, clk);
    draw_role_text(g_fb, C_W - 16 - clkw, 7, clkw + 4, clk, P->text2, TYPE_META);

    const char *ser_top = cdb_game_series(g->id);
    if (ser_top[0]) {
        int sw = typo_measure(TYPE_META, ser_top);
        if (sw < 220) draw_role_text(g_fb, C_W - 30 - clkw - sw, 7, sw + 4, ser_top, P->accent, TYPE_META);
    }

    /* 2. FULL-SCREEN STORY READER MODE (when reading History -> Hero collapses to 38px!) */
    if (reader_mode) {
        int hy = 32;
        fill_rect(g_fb, 0, hy, C_W, 40, P->canvas);
        fill_rect(g_fb, 0, hy + 39, C_W, 1, P->separator);
        fill_rect(g_fb, 0, hy, 4, 40, platform_accent_color(g->platform, P->is_dark));

        char rtitle[140];
        snprintf(rtitle, sizeof(rtitle), "%s  ·  %s", g->title, T(STR_STORY_TAB));
        draw_role_text(g_fb, 18, hy + 9, C_W - 110, rtitle, P->text, TYPE_SECTION);

        int pct = (g_details_max_px > 0) ? (g_details_scroll_px * 100 / g_details_max_px) : 100;
        if (pct > 100) pct = 100;
        char pbuf[16];
        snprintf(pbuf, sizeof(pbuf), "%d%%", pct);
        int pw = typo_measure(TYPE_META, pbuf);
        draw_role_text(g_fb, C_W - 20 - pw, hy + 12, pw + 4, pbuf, P->accent, TYPE_META);

        int clip_y0 = 78;
        int clip_y1 = C_H - 38;
        int view_h  = clip_y1 - clip_y0;
        int content_w = C_W - 56;
        int cy = clip_y0 - g_details_scroll_px;
        int start_y = cy;

        /* Prefer unlimited-length structured story from CDB1, fallback to catalog story */
        const char *lst = NULL;
        if (cg_meta) {
            lst = (g_prefs.language == LANG_PT && cg_meta->long_story_pt_str) ? cdb_str(cg_meta->long_story_pt_str)
                : (cg_meta->long_story_en_str ? cdb_str(cg_meta->long_story_en_str) : NULL);
        }
        const char *st = (lst && lst[0]) ? lst
                       : ((g_prefs.language == LANG_PT && g->story_pt[0]) ? g->story_pt : g->story_en);
        const char *tr = (g_prefs.language == LANG_PT && g->trivia_pt[0]) ? g->trivia_pt : g->trivia_en;
        const char *pl = (g_prefs.language == LANG_PT && g->player_pt[0]) ? g->player_pt : g->player_en;

        if (st && st[0]) {
            cy += draw_role_wrapped(g_fb, 22, cy, content_w, 0, st, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 14;
        } else {
            cy += draw_role_wrapped(g_fb, 22, cy, content_w, 0, T(STR_NO_HISTORY_YET), P->text2, TYPE_BODY, clip_y0, clip_y1);
            cy += 14;
        }
        if (tr[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 22, cy, content_w, T(STR_DID_YOU_KNOW), P->positive, 64, clip_y0, clip_y1);
            cy += 4;
            cy += draw_role_wrapped(g_fb, 22, cy, content_w, 0, tr, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 14;
        }
        if (pl[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 22, cy, content_w, T(STR_PLAYERS_SAY), P->warning, 64, clip_y0, clip_y1);
            cy += 4;
            cy += draw_role_wrapped(g_fb, 22, cy, content_w, 0, pl, P->text2, TYPE_BODY, clip_y0, clip_y1);
            cy += 14;
        }
        if (g->sources[0]) {
            char src[200];
            snprintf(src, sizeof(src), "%s: %s", T(STR_SOURCES), g->sources);
            cy += draw_role_wrapped(g_fb, 22, cy, content_w, 0, src, P->text2, TYPE_META, clip_y0, clip_y1);
            cy += 8;
        }
        int total_h = cy - start_y;
        g_details_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
        if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
        draw_scrollbar(g_fb, P, C_W - 18, clip_y0, view_h, g_details_scroll_px, total_h, view_h);
        {
            int fy = C_H - 32;
            fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
            fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
            int fx = 14;
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "D-Pad", T(STR_SCROLL_HINT));
            draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
        }
        return;
    }

    /* 2. ADAPTIVE 5-STATE HEADER (y = 32..hero_bottom):
     *   - Secondary Tab active (sub_tab != 0) : ALWAYS compact 56px header -> max room for task!
     *   - About + Cover & Hero Scene          : 204px atmospheric scene + foreground cover on left + title/actions on right
     *   - About + Cover ONLY                  : Compact 144px header (tight cover + grouped title/meta/actions, zero void!)
     *   - About + Hero Scene ONLY             : 204px atmospheric scene + strong title/actions (no invented cover)
     *   - About + NO Artwork                  : Compact 114px header (platform strip + full 2-line title + actions)
     */
    int hero_y = 32;
    int hero_h = 0;
    int btn_foc = (g_st.focus_zone == 1);

    /* Compact 1-line metadata: "1995 · Super Nintendo · Square" */
    char sub[128];
    if (g->year > 0 && g->dev[0])
        snprintf(sub, sizeof(sub), "%d  ·  %s  ·  %s", g->year, db_platform_name(g->platform), g->dev);
    else if (g->dev[0])
        snprintf(sub, sizeof(sub), "%s  ·  %s", db_platform_name(g->platform), g->dev);
    else if (g->year > 0)
        snprintf(sub, sizeof(sub), "%d  ·  %s", g->year, db_platform_name(g->platform));
    else
        snprintf(sub, sizeof(sub), "%s", db_platform_name(g->platform));

    ArtSlot *cov_slot = NULL;
    int has_cov = (art_check_state(db_game_active_cover(g), 1, &cov_slot) == ART_LOADED && cov_slot != NULL);

    if (g_st.sub_tab != 0) {
        /* RULE 5: Secondary tab open -> compact 54px header so Related / Codes / Trophies / More own the screen! */
        hero_h = 54;
        fill_rect(g_fb, 0, hero_y, C_W, hero_h, P->surface);
        fill_rect(g_fb, 0, hero_y, 4, hero_h, platform_accent_color(g->platform, P->is_dark));
        int tx0 = 16;
        if (has_cov) {
            art_blit_contained(g_fb, P, cov_slot, 14, hero_y + 7, 42, 40, 0);
            tx0 = 64;
        }
        draw_role_text(g_fb, tx0, hero_y + 7, C_W - tx0 - 130, g->title, P->text, TYPE_SECTION);
        draw_role_text(g_fb, tx0, hero_y + 30, C_W - tx0 - 130, sub, P->text2, TYPE_META);
        if (g->available) {
            const char *act = g->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
            draw_primary_btn_ex(g_fb, P, C_W - 118, hero_y + 11, 102, 32, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 0);
            hit_add(C_W - 118, hero_y + 11, 102, 32, HIT_DET_PLAY, 0, 0);
        }
    } else {
        int has_hero = draw_hero_banner(g_fb, P, g->id, hero_y, 204);
        if (has_hero && has_cov) {
            /* RULE 1: Cover + Scene -> Atmospheric scene behind, authentic foreground cover on left, title+actions on right! */
            hero_h = 204;
            int cov_w = 108, cov_h = 108;
            int cov_x = 18, cov_y = hero_y + hero_h - cov_h - 10;
            art_blit_contained(g_fb, P, cov_slot, cov_x, cov_y, cov_w, cov_h, 1);

            int rx = cov_x + cov_w + 16;
            int rw = C_W - rx - 18;
            int t_single = (typo_measure(TYPE_HERO_TITLE, g->title) <= rw);
            int title_y = t_single ? (hero_y + hero_h - 98) : (hero_y + hero_h - 124);
            draw_role_wrapped(g_fb, rx, title_y, rw, 2, g->title, P->text, TYPE_HERO_TITLE, hero_y, hero_y + hero_h - 60);
            draw_role_text(g_fb, rx, hero_y + hero_h - 66, rw - 80, sub, P->text2, TYPE_META);

            if (je && je->stars > 0) {
                for (int s = 0; s < 5; s++)
                    icon_star(g_fb, C_W - 90 + s * 14, hero_y + hero_h - 64, s < je->stars ? P->warning : P->separator, s < je->stars);
            }

            int btn_y = hero_y + hero_h - 44;
            if (g->available) {
                const char *act = g->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                int pw = typo_measure(TYPE_ACTION, act) + 44;
                if (pw < 176) pw = 176;
                if (pw > 240) pw = 240;
                draw_primary_btn_ex(g_fb, P, rx, btn_y, pw, 36, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 1);
                hit_add(rx, btn_y, pw, 36, HIT_DET_PLAY, 0, 0);

                const char *fav_s = g->favorite ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                                : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                int fw = typo_measure(TYPE_ACTION, fav_s) + 40;
                if (fw < 114) fw = 114;
                draw_secondary_btn(g_fb, P, rx + pw + 10, btn_y, fw, 36, fav_s, btn_foc && g_st.sel == 1, 0);
                icon_star(g_fb, rx + pw + 18, btn_y + 12, g->favorite ? P->warning : P->text2, g->favorite);
                hit_add(rx + pw + 10, btn_y, fw, 36, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, rx, btn_y, 174, 36, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(rx, btn_y, 174, 36, HIT_DET_PLAY, 0, 0);
                draw_secondary_btn(g_fb, P, rx + 184, btn_y, 114, 36,
                                   g->favorite ? T(STR_REMOVE_FAVORITE) : T(STR_ADD_FAVORITE), btn_foc && g_st.sel == 1, 0);
                hit_add(rx + 184, btn_y, 114, 36, HIT_DET_FAV, 0, 0);
                draw_role_text(g_fb, rx, hero_y + hero_h - 66, rw, T(STR_NOT_IN_LIBRARY), P->warning, TYPE_META);
            }
        } else if (has_hero) {
            /* RULE 3: Scene ONLY -> 204px scene + strong full-width title & actions (never invent a fake cover!) */
            hero_h = 204;
            int tx0 = 20, tw0 = C_W - 40;
            int t_single = (typo_measure(TYPE_HERO_TITLE, g->title) <= tw0);
            int title_y = t_single ? (hero_y + hero_h - 98) : (hero_y + hero_h - 124);
            draw_role_wrapped(g_fb, tx0, title_y, tw0, 2, g->title, P->text, TYPE_HERO_TITLE, hero_y, hero_y + hero_h - 60);
            draw_role_text(g_fb, tx0, hero_y + hero_h - 66, tw0, sub, P->text2, TYPE_META);
            int btn_y = hero_y + hero_h - 44;
            if (g->available) {
                const char *act = g->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                int pw = typo_measure(TYPE_ACTION, act) + 44;
                if (pw < 180) pw = 180;
                draw_primary_btn_ex(g_fb, P, tx0, btn_y, pw, 36, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 1);
                hit_add(tx0, btn_y, pw, 36, HIT_DET_PLAY, 0, 0);
                const char *fav_s = g->favorite ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                                : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                draw_secondary_btn(g_fb, P, tx0 + pw + 10, btn_y, 122, 36, fav_s, btn_foc && g_st.sel == 1, 0);
                icon_star(g_fb, tx0 + pw + 18, btn_y + 12, g->favorite ? P->warning : P->text2, g->favorite);
                hit_add(tx0 + pw + 10, btn_y, 122, 36, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, tx0, btn_y, 180, 36, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(tx0, btn_y, 180, 36, HIT_DET_PLAY, 0, 0);
            }
        } else if (has_cov) {
            /* RULE 2: Cover ONLY (e.g. 3 Ninjas Kick Back!) -> Compact 144px header, title & buttons grouped tightly! */
            hero_h = large ? 156 : 144;
            fill_rect(g_fb, 0, hero_y, C_W, hero_h, P->surface);
            fill_rect(g_fb, 0, hero_y, 5, hero_h, platform_accent_color(g->platform, P->is_dark));

            int aw = 104, ah = hero_h - 20;
            art_blit_contained(g_fb, P, cov_slot, 20, hero_y + 10, aw, ah, 1);

            int rx = 20 + aw + 18;
            int rw = C_W - rx - 18;
            int th = draw_role_wrapped(g_fb, rx, hero_y + 12, rw, 2, g->title, P->text, TYPE_HERO_TITLE, hero_y, hero_y + 78);
            int sy = hero_y + 16 + th;
            draw_role_text(g_fb, rx, sy, rw, sub, P->text2, TYPE_META);
            if (!g->available) {
                draw_role_text(g_fb, rx, sy + 18, rw, T(STR_NOT_IN_LIBRARY), P->warning, TYPE_META);
            }

            int btn_y = hero_y + hero_h - 44;
            if (g->available) {
                const char *act = g->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                int pw = typo_measure(TYPE_ACTION, act) + 40;
                if (pw < 176) pw = 176;
                if (pw > rw - 134) pw = rw - 134;
                draw_primary_btn_ex(g_fb, P, rx, btn_y, pw, 34, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 0);
                hit_add(rx, btn_y, pw, 34, HIT_DET_PLAY, 0, 0);
                const char *fav_s = g->favorite ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                                : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                int fw = typo_measure(TYPE_ACTION, fav_s) + 40;
                if (fw < 114) fw = 114;
                draw_secondary_btn(g_fb, P, rx + pw + 10, btn_y, fw, 34, fav_s, btn_foc && g_st.sel == 1, 0);
                icon_star(g_fb, rx + pw + 18, btn_y + 11, g->favorite ? P->warning : P->text2, g->favorite);
                hit_add(rx + pw + 10, btn_y, fw, 34, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, rx, btn_y, 174, 34, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(rx, btn_y, 174, 34, HIT_DET_PLAY, 0, 0);
                draw_secondary_btn(g_fb, P, rx + 184, btn_y, 114, 34,
                                   g->favorite ? T(STR_REMOVE_FAVORITE) : T(STR_ADD_FAVORITE), btn_foc && g_st.sel == 1, 0);
                hit_add(rx + 184, btn_y, 114, 34, HIT_DET_FAV, 0, 0);
            }
        } else {
            /* RULE 4: NO artwork at all -> Compact 116px typographic header (ZERO empty placeholder rectangle!) */
            hero_h = large ? 128 : 116;
            fill_rect(g_fb, 0, hero_y, C_W, hero_h, P->surface);
            fill_rect(g_fb, 0, hero_y, 5, hero_h, platform_accent_color(g->platform, P->is_dark));
            int rx = 22, rw = C_W - 44;
            int th = draw_role_wrapped(g_fb, rx, hero_y + 10, rw, 2, g->title, P->text, TYPE_HERO_TITLE, hero_y, hero_y + 68);
            draw_role_text(g_fb, rx, hero_y + 12 + th, rw, sub, P->text2, TYPE_META);
            int btn_y = hero_y + hero_h - 42;
            if (g->available) {
                const char *act = g->has_savestate ? T(STR_CONTINUE_PLAYING) : T(STR_PLAY);
                draw_primary_btn_ex(g_fb, P, rx, btn_y, 176, 32, act, btn_foc && g_st.sel == 0, TYPE_ACTION, 0);
                hit_add(rx, btn_y, 176, 32, HIT_DET_PLAY, 0, 0);
                const char *fav_s = g->favorite ? (g_prefs.language == LANG_PT ? "Favorito" : "Favorited")
                                                : (g_prefs.language == LANG_PT ? "Favoritar" : "Favorite");
                draw_secondary_btn(g_fb, P, rx + 186, btn_y, 122, 32, fav_s, btn_foc && g_st.sel == 1, 0);
                icon_star(g_fb, rx + 194, btn_y + 10, g->favorite ? P->warning : P->text2, g->favorite);
                hit_add(rx + 186, btn_y, 122, 32, HIT_DET_FAV, 0, 0);
            } else {
                draw_secondary_btn(g_fb, P, rx, btn_y, 176, 32, T(STR_WANT_TO_PLAY), btn_foc && g_st.sel == 0, 0);
                hit_add(rx, btn_y, 176, 32, HIT_DET_PLAY, 0, 0);
                draw_role_text(g_fb, rx + 190, btn_y + 8, rw - 190, T(STR_NOT_IN_LIBRARY), P->warning, TYPE_META);
            }
        }
    }

    /* 3. LIGHTWEIGHT UNDERLINE LOCAL TABS (32px, zero heavy pill borders, "Códigos" in PT-BR!) */
    int ty = hero_y + hero_h;
    fill_rect(g_fb, 0, ty, C_W, 32, P->canvas);
    fill_rect(g_fb, 0, ty + 31, C_W, 1, P->separator);

    const char *tab_lbls[6];
    tab_lbls[0] = (g_prefs.language == LANG_PT) ? "Sobre" : "About";
    tab_lbls[1] = T(STR_STORY_TAB);
    tab_lbls[2] = (g_prefs.language == LANG_PT) ? "Relacionados" : "Related";
    tab_lbls[3] = (g_prefs.language == LANG_PT) ? "Códigos" : "Codes";
    tab_lbls[4] = T(STR_TROPHIES_TAB);
    tab_lbls[5] = (g_prefs.language == LANG_PT) ? "Mais" : "More";

    int tx = 20;
    for (int i = 0; i < 6; i++) {
        int bw = typo_measure(TYPE_ACTION, tab_lbls[i]) + 10;
        int act = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        if (foc) {
            fill_rounded(g_fb, tx - 4, ty + 3, bw + 8, 24, 6, P->raised, 255);
            stroke_rounded(g_fb, tx - 4, ty + 3, bw + 8, 24, 6, 2, P->focus);
        }
        draw_role_text(g_fb, tx + 4, ty + 6, bw, tab_lbls[i], act ? P->text : P->text2, TYPE_ACTION);
        if (act) fill_rounded(g_fb, tx + 2, ty + 28, bw - 4, 3, 1, P->accent, 255);
        hit_add(tx - 4, ty, bw + 12, 32, HIT_DET_TAB, i, 0);
        tx += bw + 14;
    }

    /* 4. CALM BORDERLESS EDITORIAL CONTENT AREA (y = 288..447) */
    int by = ty + 32;
    int bh = C_H - 32 - by;
    int body_foc = (g_st.focus_zone == 3);
    int clip_y0 = by + 6;
    int clip_y1 = by + bh - 6;
    int view_h  = clip_y1 - clip_y0;
    int content_w = C_W - 56;

    if (g_st.sub_tab == 0) {
        /* TAB 0: ABOUT / OVERVIEW — Invitation hook + Reception + Players Say + Did You Know + Localized Specs */
        const char *hk  = (g_prefs.language == LANG_PT && g->hook_pt[0]) ? g->hook_pt : g->hook_en;
        const char *rec = (g_prefs.language == LANG_PT && g->reception_pt[0]) ? g->reception_pt : g->reception_en;
        const char *pl  = (g_prefs.language == LANG_PT && g->player_pt[0]) ? g->player_pt : g->player_en;
        const char *tr  = (g_prefs.language == LANG_PT && g->trivia_pt[0]) ? g->trivia_pt : g->trivia_en;
        int cy = clip_y0 - g_details_scroll_px;
        int start_y = cy;

        if (hk[0]) {
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, hk, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 12;
        } else {
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, T(STR_NO_HISTORY_YET), P->text2, TYPE_BODY, clip_y0, clip_y1);
            cy += 12;
        }
        if (rec[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_RECEPTION), P->positive, 62, clip_y0, clip_y1);
            cy += 2;
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, rec, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 12;
        }
        if (pl[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_PLAYERS_SAY), P->warning, 62, clip_y0, clip_y1);
            cy += 2;
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, pl, P->text, TYPE_BODY, clip_y0, clip_y1);
            cy += 12;
        }
        if (tr[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_DID_YOU_KNOW), P->accent, 62, clip_y0, clip_y1);
            cy += 2;
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, tr, P->text2, TYPE_BODY, clip_y0, clip_y1);
            cy += 12;
        }
        char spec[420] = "", loc_dates[96] = "";
        i18n_localize_dates(g->release_date, loc_dates, sizeof(loc_dates));
        const char *ser = cdb_game_series(g->id);
        int single_p = (strcmp(g->players, "1") == 0);
        const char *pl_unit = !g->players[0] ? ""
                            : (g_prefs.language == LANG_PT)
                              ? (single_p ? " jogador" : " jogadores")
                              : (single_p ? " player" : " players");
        snprintf(spec, sizeof(spec), "%s%s%s%s%s%s%s%s%s%s",
                 g->dev[0] ? (g_prefs.language == LANG_PT ? "Estúdio: " : "Developer: ") : "", g->dev,
                 g->pub[0] ? (g_prefs.language == LANG_PT ? "  ·  Editora: " : "  ·  Publisher: ") : "", g->pub,
                 (g->dev[0] || g->pub[0]) ? "\n" : "",
                 ser[0] ? T(STR_FRANCHISE) : "", ser[0] ? ": " : "", ser, ser[0] ? "\n" : "",
                 loc_dates[0] ? T(STR_RELEASE_DATES) : "");
        if (loc_dates[0]) {
            strncat(spec, ": ", sizeof(spec) - strlen(spec) - 1);
            strncat(spec, loc_dates, sizeof(spec) - strlen(spec) - 1);
            strncat(spec, "\n", sizeof(spec) - strlen(spec) - 1);
        }
        if (g->genre[0] || g->players[0]) {
            char gp[96];
            snprintf(gp, sizeof(gp), "%s%s%s%s%s",
                     g->genre, (g->genre[0] && g->players[0]) ? "  ·  " : "",
                     g->players, pl_unit,
                     (cg_meta && (cg_meta->flags & CDB_FLAG_2P_COUCH)) ? "  ·  2P / TV" : "");
            strncat(spec, gp, sizeof(spec) - strlen(spec) - 1);
        }
        if (g->sources[0]) {
            strncat(spec, "\n", sizeof(spec) - strlen(spec) - 1);
            strncat(spec, T(STR_SOURCES), sizeof(spec) - strlen(spec) - 1);
            strncat(spec, ": ", sizeof(spec) - strlen(spec) - 1);
            strncat(spec, g->sources, sizeof(spec) - strlen(spec) - 1);
        }
        if (spec[0]) {
            cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_GAME_SPEC), P->text2, 58, clip_y0, clip_y1);
            cy += 2;
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, spec, P->text2, TYPE_META, clip_y0, clip_y1);
        }
        cy += 6;

        int total_h = cy - start_y;
        g_details_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
        if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
        draw_scrollbar(g_fb, P, C_W - 18, clip_y0, view_h, g_details_scroll_px, total_h, view_h);
    } else if (g_st.sub_tab == 1) {
        /* TAB 1 PREVIEW: Teaser + clear prompt to enter full-screen Story Reader Mode! */
        const char *lst = NULL;
        if (cg_meta) {
            lst = (g_prefs.language == LANG_PT && cg_meta->long_story_pt_str) ? cdb_str(cg_meta->long_story_pt_str)
                : (cg_meta->long_story_en_str ? cdb_str(cg_meta->long_story_en_str) : NULL);
        }
        const char *st = (lst && lst[0]) ? lst
                       : ((g_prefs.language == LANG_PT && g->story_pt[0]) ? g->story_pt : g->story_en);
        int cy = clip_y0;
        if (st && st[0]) {
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 4, st, P->text, TYPE_BODY, clip_y0, clip_y1 - 36);
            const char *open_r = (g_prefs.language == LANG_PT)
                               ? "Pressione A ou ↓ para abrir o modo leitura completo"
                               : "Press A or ↓ to open full-screen reading mode";
            draw_role_text(g_fb, 20, clip_y1 - 24, content_w, open_r, P->accent, TYPE_ACTION);
            hit_add(16, clip_y0, C_W - 32, view_h, HIT_DET_STORY_OPEN, 0, 0);
        } else {
            draw_role_wrapped(g_fb, 20, cy, content_w, 4, T(STR_NO_HISTORY_YET), P->text2, TYPE_BODY, clip_y0, clip_y1);
        }
    } else if (g_st.sub_tab == 2) {
        /* TAB 2: SERIES & "IF YOU PLAY THIS, YOU'LL LIKE" (borderless quiet rows!) */
        int rel_idx[12], rel_type[12], rcnt = 0;
        const char *rel_reason[12];
        if (cg_meta && cg_meta->edge_count > 0) {
            for (uint16_t e = 0; e < cg_meta->edge_count && rcnt < 12; e++) {
                const CdbEdge *ed = &g_cdb.edges[cg_meta->edge_start + e];
                int gi = db_find_by_id(cdb_str(ed->target_id_str));
                if (gi >= 0) {
                    rel_idx[rcnt] = gi;
                    rel_type[rcnt] = ed->edge_type;
                    rel_reason[rcnt] = (g_prefs.language == LANG_PT && ed->reason_pt_str)
                                     ? cdb_str(ed->reason_pt_str) : cdb_str(ed->reason_en_str);
                    rcnt++;
                }
            }
        }
        if (rcnt == 0) {
            draw_role_text(g_fb, 20, clip_y0 + 12, content_w, T(STR_NO_HISTORY_YET), P->text2, TYPE_BODY);
        } else {
            int row_h = 44;
            int vis = view_h / (row_h + 4);
            if (vis < 1) vis = 1;
            if (g_st.scroll >= rcnt) g_st.scroll = rcnt - 1;
            int first = (g_st.scroll >= vis) ? g_st.scroll - vis + 1 : 0;
            for (int i = 0; i < vis && first + i < rcnt; i++) {
                int idx = first + i;
                const CuratorGame *rg = &g_games[rel_idx[idx]];
                int ry = clip_y0 + i * (row_h + 4);
                int f = body_foc && (g_st.scroll == idx);
                fill_rounded(g_fb, 20, ry, C_W - 48, row_h, 8, f ? P->raised : P->surface, 255);
                if (P->is_hc) stroke_rounded(g_fb, 20, ry, C_W - 48, row_h, 8, 1, f ? P->focus : P->border);
                if (f) draw_focus_ring(g_fb, P, 20, ry, C_W - 48, row_h, 8, 0);

                const char *tag = (rel_type[idx] == CDB_EDGE_SERIES) ? T(STR_IN_THIS_SERIES) : T(STR_IF_YOU_LIKED);
                uint16_t tcol = (rel_type[idx] == CDB_EDGE_SERIES) ? P->accent : P->positive;
                draw_role_text(g_fb, 32, ry + 4, 340, rg->title, P->text, TYPE_ACTION);
                draw_role_text(g_fb, C_W - 210, ry + 5, 174, tag, tcol, TYPE_BADGE);
                draw_role_text(g_fb, 32, ry + 23, C_W - 84, rel_reason[idx], P->text2, TYPE_META);
                hit_add(20, ry, C_W - 48, row_h, HIT_DET_REL_ROW, rel_idx[idx], 0);
            }
            draw_scrollbar(g_fb, P, C_W - 18, clip_y0, view_h, first * (row_h + 4), rcnt * (row_h + 4), vis * (row_h + 4));
        }
    } else if (g_st.sub_tab == 3) {
        /* TAB 3: POCKET MOVE LISTS, CHEATS & SECRET CODES (scrollable!) */
        int cy = clip_y0 - g_details_scroll_px;
        int start_y = cy;
        if (cg_meta && cg_meta->guide_count > 0) {
            for (uint16_t k = 0; k < cg_meta->guide_count; k++) {
                const CdbGuide *gu = &g_cdb.guides[cg_meta->guide_start + k];
                const char *gt = (g_prefs.language == LANG_PT && gu->title_pt_str) ? cdb_str(gu->title_pt_str) : cdb_str(gu->title_en_str);
                const char *gb = (g_prefs.language == LANG_PT && gu->body_pt_str)  ? cdb_str(gu->body_pt_str)  : cdb_str(gu->body_en_str);
                cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, gt, P->accent, 62, clip_y0, clip_y1);
                cy += 2;
                cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, gb, P->text, TYPE_BODY, clip_y0, clip_y1);
                cy += 10;
            }
        } else {
            cy += draw_section_hdr_vp(g_fb, P, 20, cy, content_w, T(STR_NO_GUIDES_YET), P->accent, 62, clip_y0, clip_y1);
            cy += 2;
            const char *qctrl = (g_prefs.language == LANG_PT)
                ? "Controles rápidos no console:\n• D-Pad: Movimento  |  A / B / X / Y: Ações do jogo\n• L1 / R1: Ombros  |  Select + Start: Menu do emulador e Save States"
                : "Quick Handheld Controls:\n• D-Pad: Movement  |  A / B / X / Y: Game actions\n• L1 / R1: Shoulders  |  Select + Start: Emulator menu & Save States";
            cy += draw_role_wrapped(g_fb, 20, cy, content_w, 0, qctrl, P->text, TYPE_BODY, clip_y0, clip_y1);
        }
        int total_h = cy - start_y;
        g_details_max_px = (total_h > view_h) ? (total_h - view_h) : 0;
        if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
        draw_scrollbar(g_fb, P, C_W - 18, clip_y0, view_h, g_details_scroll_px, total_h, view_h);
    } else if (g_st.sub_tab == 4) {
        /* TAB 4: RETROACHIEVEMENTS & OFFLINE CURATOR MEDALS */
        int acnt = (cg_meta) ? (int)cg_meta->ach_count : 0;
        if (acnt == 0) {
            draw_role_wrapped(g_fb, 20, clip_y0 + 10, content_w, 0, T(STR_NO_TROPHIES_YET), P->text2, TYPE_BODY, clip_y0, clip_y1);
        } else {
            int row_h = 42;
            int vis = view_h / (row_h + 4);
            if (vis < 1) vis = 1;
            if (g_st.scroll >= acnt) g_st.scroll = acnt - 1;
            int first = (g_st.scroll >= vis) ? g_st.scroll - vis + 1 : 0;
            uint32_t mask = je ? je->medal_mask : 0;
            for (int i = 0; i < vis && first + i < acnt; i++) {
                int idx = first + i;
                const CdbAch *ac = &g_cdb.achs[cg_meta->ach_start + idx];
                int done = ac->unlocked_ra || ((idx < 32) && ((mask >> idx) & 1u));
                int ry = clip_y0 + i * (row_h + 4);
                int f = body_foc && (g_st.scroll == idx);
                fill_rounded(g_fb, 20, ry, C_W - 48, row_h, 8, f ? P->raised : P->surface, 255);
                if (P->is_hc) stroke_rounded(g_fb, 20, ry, C_W - 48, row_h, 8, 1, f ? P->focus : P->border);
                if (f) draw_focus_ring(g_fb, P, 20, ry, C_W - 48, row_h, 8, 0);

                fill_rounded(g_fb, 30, ry + 12, 18, 18, 4, done ? P->positive : P->canvas, 255);
                stroke_rounded(g_fb, 30, ry + 12, 18, 18, 4, 1, done ? P->positive : P->border);
                if (done) icon_check(g_fb, 32, ry + 14, P->on_accent);

                const char *at = (g_prefs.language == LANG_PT && ac->title_pt_str) ? cdb_str(ac->title_pt_str) : cdb_str(ac->title_en_str);
                const char *ad = (g_prefs.language == LANG_PT && ac->desc_pt_str)  ? cdb_str(ac->desc_pt_str)  : cdb_str(ac->desc_en_str);
                draw_role_text(g_fb, 56, ry + 3, 410, at, done ? P->positive : P->text, TYPE_ACTION);
                draw_role_text(g_fb, 56, ry + 22, C_W - 140, ad, P->text2, TYPE_META);

                char pts[24];
                snprintf(pts, sizeof(pts), "%s%u pts", ac->source_type == 1 ? "RA " : "", (unsigned)ac->points);
                draw_role_text(g_fb, C_W - 102, ry + 5, 68, pts, P->warning, TYPE_BADGE);
            }
            draw_scrollbar(g_fb, P, C_W - 18, clip_y0, view_h, first * (row_h + 4), acnt * (row_h + 4), vis * (row_h + 4));
        }
    } else {
        /* TAB 5: MORE — PERSONAL JOURNAL, 5-STAR RATING & EDITION SWITCHER */
        const StrId st_names[4] = { STR_STATUS_NONE, STR_WANT_TO_PLAY, STR_PLAYING, STR_FINISHED };
        int stars = je ? (int)je->stars : 0;
        int launches = je ? (int)je->launches : 0;
        char rows[4][128];
        snprintf(rows[0], sizeof(rows[0]), "%s:  %s",
                 g_prefs.language == LANG_PT ? "Status pessoal" : "Personal status",
                 T(st_names[g->status & 3]));
        snprintf(rows[1], sizeof(rows[1]), "%s:  %d / 5", T(STR_YOUR_RATING), stars);
        snprintf(rows[2], sizeof(rows[2]), "%s:  %s", T(STR_EDITION_ACTIVE),
                 g->available ? db_game_active_edition(g) : T(STR_NOT_IN_LIBRARY));
        char pt[48];
        if (g->playtime_sec > 0) i18n_fmt_playtime(g->playtime_sec, pt, sizeof(pt));
        else snprintf(pt, sizeof(pt), "%s", g_prefs.language == LANG_PT ? "Ainda não registrado" : "Not yet recorded");
        snprintf(rows[3], sizeof(rows[3]), "%s: %d  ·  %s: %s",
                 T(STR_SESSIONS), launches,
                 g_prefs.language == LANG_PT ? "Tempo" : "Time", pt);

        for (int i = 0; i < 4; i++) {
            int ry = clip_y0 + i * 36;
            int f = body_foc && (g_st.scroll == i);
            fill_rounded(g_fb, 20, ry, C_W - 40, 32, 8, f ? P->raised : P->surface, 255);
            if (P->is_hc) stroke_rounded(g_fb, 20, ry, C_W - 40, 32, 8, 1, f ? P->focus : P->border);
            if (f) draw_focus_ring(g_fb, P, 20, ry, C_W - 40, 32, 8, 0);
            draw_role_text(g_fb, 34, ry + 6, C_W - 180, rows[i], P->text, TYPE_ACTION);
            if (i == 1) {
                for (int s = 0; s < 5; s++)
                    icon_star(g_fb, C_W - 118 + s * 16, ry + 9, s < stars ? P->warning : P->separator, s < stars);
            }
            hit_add(20, ry, C_W - 40, 32, HIT_DET_MORE_ROW, i, 0);
        }
    }

    {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        fill_rect(g_fb, 0, fy, C_W, 1, P->separator);
        int fx = 14;
        fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_CONFIRM));
        fx = draw_action_hint(g_fb, P, fx, fy + 7, "L/R", g_prefs.language == LANG_PT ? "Abas" : "Tabs");
        if (g_st.sub_tab == 0 || g_st.sub_tab == 3)
            fx = draw_action_hint(g_fb, P, fx, fy + 7, "D-Pad", T(STR_SCROLL_HINT));
        else if (g_st.sub_tab == 4)
            fx = draw_action_hint(g_fb, P, fx, fy + 7, glyph_confirm(), T(STR_MEDAL_TOGGLE_HINT));
        draw_action_hint(g_fb, P, fx, fy + 7, glyph_back(), T(STR_BACK));
    }
}

/* ---- SCREEN 6 & 7: INTERACTIVE GAMING MUSEUM & ARTICLE READER ---- */
static void render_museum(const CuratorPalette *P) {
    int large = g_prefs.text_large;
    draw_text_ellipsized(g_fb, 16, 52, C_W - 32, T(STR_NAV_MUSEUM), P->text, large ? 88 : 82);
    draw_text_ellipsized(g_fb, 16, 78, C_W - 32, T(STR_MUSEUM_SUB), P->text2, 60);

    int by = 104;
    int bh = C_H - 36 - by;
    int row_h = large ? 76 : 66;
    int gap = 8;
    int vis = bh / (row_h + gap);
    if (vis < 1) vis = 1;
    if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
    if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

    for (int i = 0; i < vis && g_st.scroll + i < g_museum_count; i++) {
        int mi = g_st.scroll + i;
        const MuseumArticle *m = &g_museum[mi];
        int ry = by + i * (row_h + gap);
        int foc = (g_st.focus_zone == 1 && g_st.sel == mi);
        draw_card(g_fb, P, 16, ry, C_W - 32, row_h, 10, foc);
        if (foc) draw_focus_ring(g_fb, P, 16, ry, C_W - 32, row_h, 10, 0);

        const char *mt = (g_prefs.language == LANG_PT && m->title_pt[0]) ? m->title_pt : m->title_en;
        const char *ms = (g_prefs.language == LANG_PT && m->sub_pt[0]) ? m->sub_pt : m->sub_en;
        char era_loc[32];
        strncpy(era_loc, m->era, sizeof(era_loc) - 1); era_loc[sizeof(era_loc) - 1] = '\0';
        if (g_prefs.language == LANG_PT) {
            char *pr = strstr(era_loc, "Present");
            if (pr) strcpy(pr, "Atual");
        }
        char tag[64];
        snprintf(tag, sizeof(tag), "%s  ·  %s", i18n_localize_category(m->category), era_loc);
        draw_text_ellipsized(g_fb, 30, ry + 8, 220, tag, P->accent, 56);
        if (g_prefs.language == LANG_PT && strcmp(m->lang_status, "en_only") == 0) {
            draw_text_ellipsized(g_fb, C_W - 150, ry + 8, 124, T(STR_READ_IN_ENGLISH), P->warning, 54);
        }
        draw_text_ellipsized(g_fb, 30, ry + 26, C_W - 60, mt, P->text, large ? 78 : 72);
        draw_text_ellipsized(g_fb, 30, ry + (large ? 50 : 45), C_W - 60, ms, P->text2, 58);
        hit_add(16, ry, C_W - 32, row_h, HIT_MUSEUM_ROW, mi, 0);
    }
    render_footer(P, T(STR_CONFIRM), NULL, T(STR_SEARCH), T(STR_BACK));
}

static void render_article(const CuratorPalette *P) {
    if (g_st.param < 0 || g_st.param >= g_museum_count) return;
    const MuseumArticle *m = &g_museum[g_st.param];
    int large = g_prefs.text_large;

    int y = 52;
    int pt_fallback = (g_prefs.language == LANG_PT && !m->body_pt[0]);
    const char *mt = (g_prefs.language == LANG_PT && m->title_pt[0]) ? m->title_pt : m->title_en;
    const char *body = (g_prefs.language == LANG_PT && m->body_pt[0]) ? m->body_pt : m->body_en;

    char tag[64];
    snprintf(tag, sizeof(tag), "%s  ·  %s", i18n_localize_category(m->category), m->era);
    draw_role_text(g_fb, 16, y, 300, tag, P->accent, TYPE_META);
    draw_role_text(g_fb, 16, y + 18, C_W - 32, mt, P->text, TYPE_SECTION);

    int card_y = y + 48;
    int card_h = C_H - 128 - card_y;
    draw_card(g_fb, P, 16, card_y, C_W - 32, card_h, 10, 0);

    int ry = card_y + 10;
    if (pt_fallback) {
        fill_rounded(g_fb, 28, ry, C_W - 56, 24, 6, P->warning_bg, 255);
        draw_text_ellipsized(g_fb, 36, ry + 4, C_W - 72, T(STR_ARTICLE_EN_FALLBACK), P->warning, 56);
        ry += 30;
    }

    /* Paragraph pagination via g_st.scroll (0 = full start, 1 = 2nd paragraph, 2 = 3rd...) */
    const char *p = body;
    for (int skip = 0; skip < g_st.scroll && p; skip++) {
        const char *nxt = strstr(p, "||");
        if (nxt) p = nxt + 2;
        else break;
    }
    draw_role_wrapped(g_fb, 28, ry, C_W - 56, large ? 6 : 8, p, P->text, TYPE_BODY, ry, card_y + card_h - 24);

    char src[180];
    snprintf(src, sizeof(src), "%s: %s", T(STR_SOURCES), m->sources);
    draw_text_ellipsized(g_fb, 28, card_y + card_h - 20, C_W - 56, src, P->text2, 52);

    /* Linked Playable / Historical Games Shelf (focus_zone == 2) */
    int gy = card_y + card_h + 10;
    draw_text_ellipsized(g_fb, 16, gy, C_W - 32, T(STR_REFERENCED_GAMES), P->text2, 60);
    int gx = 16;
    int vis = 3;
    int cw = (C_W - 32 - 16) / vis;
    int first = (g_st.sel >= vis) ? g_st.sel - vis + 1 : 0;
    for (int k = 0; k < vis && first + k < m->game_count; k++) {
        int gi = m->game_idx[first + k];
        const CuratorGame *g = &g_games[gi];
        int foc = (g_st.focus_zone == 2 && g_st.sel == first + k);
        draw_card(g_fb, P, gx, gy + 22, cw, 50, 8, foc);
        if (foc) draw_focus_ring(g_fb, P, gx, gy + 22, cw, 50, 8, 0);
        draw_text_ellipsized(g_fb, gx + 10, gy + 28, cw - 20, g->title, P->text, 62);
        draw_text_ellipsized(g_fb, gx + 10, gy + 50, cw - 20,
                             g->available ? T(STR_AVAILABLE_ON_DEVICE) : T(STR_NOT_IN_LIBRARY),
                             g->available ? P->positive : P->warning, 52);
        hit_add(gx, gy + 22, cw, 50, HIT_ARTICLE_GAME, gi, 0);
        gx += cw + 8;
    }

    render_footer(P, (g_st.focus_zone == 2) ? T(STR_GAME_DETAILS) : T(STR_REFERENCED_GAMES),
                  NULL, NULL, T(STR_BACK));
}

/* ---- SCREEN 8: FORGIVING LOCAL SEARCH + CONTROLLER KEYBOARD ---- */
static const char *const KBD_ROWS[4] = {
    "ABCDEFGHIJ",
    "KLMNOPQRST",
    "UVWXYZ0123",
    "456789 _<>" /* _ = Space, < = Backspace, > = Done/Results */
};

static void render_search(const CuratorPalette *P) {
    if (g_list_dirty) rebuild_current_list();

    /* Query input box */
    draw_card(g_fb, P, 16, 52, C_W - 32, 42, 10, 0);
    icon_search(g_fb, 28, 66, P->accent);
    if (g_search_query[0]) {
        char qdisp[80];
        snprintf(qdisp, sizeof(qdisp), "%s_", g_search_query);
        draw_text_ellipsized(g_fb, 50, 62, C_W - 180, qdisp, P->text, 78);
    } else {
        draw_text_ellipsized(g_fb, 50, 63, C_W - 180, T(STR_SEARCH_PLACEHOLDER), P->text2, 68);
    }
    char cnt[48];
    i18n_fmt_games_count(g_list_count, cnt, sizeof(cnt));
    draw_text_ellipsized(g_fb, C_W - 130, 65, 106, cnt, P->accent, 62);

    /* Left: Controller Keyboard (320px), Right: Instant Live Results (276px) */
    int ky = 106;
    draw_card(g_fb, P, 16, ky, 316, 196, 10, 0);
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 10; c++) {
            char ch = KBD_ROWS[r][c];
            const char *lbl;
            char one[2] = { ch, '\0' };
            if (ch == ' ') lbl = "CLR";
            else if (ch == '_') lbl = "SPC";
            else if (ch == '<') lbl = "DEL";
            else if (ch == '>') lbl = "OK";
            else lbl = one;
            int bx = 24 + c * 30;
            int by = ky + 12 + r * 44;
            int foc = (g_search_kbd_focus && g_search_kbd_r == r && g_search_kbd_c == c);
            fill_rounded(g_fb, bx, by, 26, 36, 6, foc ? P->accent : P->raised, 255);
            if (foc) draw_focus_ring(g_fb, P, bx, by, 26, 36, 6, 1);
            font_set_render_scale(ch < '0' || ch == '_' || ch == '<' || ch == '>' ? 48 : 66);
            int tw = font_measure_text(lbl);
            font_draw_text(g_fb, C_W, C_H, bx + (26 - tw) / 2, by + 9, lbl,
                           foc ? P->on_accent : P->text);
            font_set_render_scale(100);
            hit_add(bx, by, 26, 36, HIT_SEARCH_KEY, r, c);
        }
    }

    /* Right: Live filtered results */
    int rx = 344, rw = C_W - rx - 16, rh = C_H - 38 - ky;
    draw_card(g_fb, P, rx, ky, rw, rh, 10, 0);
    if (g_list_count == 0) {
        draw_wrapped_text(g_fb, rx + 14, ky + 24, rw - 28, 3, 20, T(STR_NO_SEARCH_RESULTS), P->text2, 66);
        draw_secondary_btn(g_fb, P, rx + 14, ky + 96, rw - 28, 34, T(STR_CLEAR_SEARCH), !g_search_kbd_focus, 64);
    } else {
        int row_h = 42;
        int vis = (rh - 16) / (row_h + 4);
        if (vis < 1) vis = 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
        for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
            int idx = g_st.scroll + i;
            const CuratorGame *g = &g_games[g_list_idx[idx]];
            int ry = ky + 8 + i * (row_h + 4);
            int foc = (!g_search_kbd_focus && g_st.sel == idx);
            fill_rounded(g_fb, rx + 8, ry, rw - 16, row_h, 7, foc ? P->raised : P->canvas, 255);
            if (foc) draw_focus_ring(g_fb, P, rx + 8, ry, rw - 16, row_h, 7, 0);
            draw_text_ellipsized(g_fb, rx + 16, ry + 5, rw - 32, g->title, P->text, 62);
            draw_text_ellipsized(g_fb, rx + 16, ry + 23, rw - 32, db_platform_name(g->platform), P->text2, 52);
            hit_add(rx + 8, ry, rw - 16, row_h, HIT_SEARCH_ROW, idx, 0);
        }
    }

    render_footer(P, T(STR_CONFIRM), g_search_kbd_focus ? T(STR_NAV_LIBRARY) : T(STR_GAME_DETAILS),
                  T(STR_CLEAR_SEARCH), T(STR_BACK));
}

/* ---- SCREEN 9: SETTINGS (Appearance, Accent, Schedule, Language, A11y, Storage & Power) ---- */
#define SETTINGS_COUNT 14

static void render_settings(const CuratorPalette *P) {
    int large = g_prefs.text_large;
    draw_text_ellipsized(g_fb, 16, 52, 300, T(STR_NAV_SETTINGS), P->text, large ? 86 : 80);

    /* Honest clock / cache readout on top-right */
    char info[96];
    snprintf(info, sizeof(info), "Cache: %zu KB / 24", curator_art_cache_bytes() / 1024);
    draw_text_ellipsized(g_fb, C_W - 180, 58, 164, info, P->text2, 56);

    const StrId acc_names[ACCENT_COUNT] = {
        STR_ACCENT_TEAL, STR_ACCENT_PURPLE, STR_ACCENT_SFC, STR_ACCENT_MEGA, STR_ACCENT_DMG
    };
    const char *labels[SETTINGS_COUNT] = {
        T(STR_APPEARANCE),
        T(STR_ACCENT_THEME),
        T(STR_SCHEDULE),
        T(STR_LANGUAGE),
        T(STR_HIGH_CONTRAST),
        T(STR_TEXT_SIZE),
        T(STR_DENSITY),
        T(STR_BACKGROUNDS),
        T(STR_REDUCE_MOTION),
        T(STR_UI_SOUNDS),
        T(STR_AMBIENT_MUSIC),
        T(STR_SWAP_AB),
        T(STR_CLEAR_ART_CACHE),
        T(STR_POWER_SHUTDOWN)
    };
    char vals[SETTINGS_COUNT][64];
    snprintf(vals[0], sizeof(vals[0]), "%s",
             g_prefs.appearance == APPEAR_DAY ? T(STR_DAY)
             : g_prefs.appearance == APPEAR_NIGHT ? T(STR_NIGHT) : T(STR_AUTOMATIC));
    snprintf(vals[1], sizeof(vals[1]), "%s", T(acc_names[g_prefs.accent_theme % ACCENT_COUNT]));
    snprintf(vals[2], sizeof(vals[2]), "%02d:00 – %02d:00",
             g_prefs.auto_day_start, g_prefs.auto_night_start);
    snprintf(vals[3], sizeof(vals[3]), "%s",
             g_prefs.language == LANG_PT ? T(STR_LANG_NAME_PT) : T(STR_LANG_NAME_EN));
    snprintf(vals[4], sizeof(vals[4]), "%s", g_prefs.high_contrast ? T(STR_ON) : T(STR_OFF));
    snprintf(vals[5], sizeof(vals[5]), "%s", g_prefs.text_large ? T(STR_LARGE) : T(STR_STANDARD));
    snprintf(vals[6], sizeof(vals[6]), "%s", g_prefs.density_compact ? T(STR_COMPACT) : T(STR_STANDARD));
    snprintf(vals[7], sizeof(vals[7]), "%s", g_prefs.static_bg ? T(STR_STATIC) : T(STR_ARTWORK));
    snprintf(vals[8], sizeof(vals[8]), "%s", g_prefs.reduce_motion ? T(STR_ON) : T(STR_OFF));
    snprintf(vals[9], sizeof(vals[9]), "%s", g_prefs.ui_sounds ? T(STR_QUIET) : T(STR_OFF));
    snprintf(vals[10], sizeof(vals[10]), "%s", g_prefs.ambient_music ? T(STR_ON) : T(STR_OFF));
    snprintf(vals[11], sizeof(vals[11]), "%s", g_prefs.swap_ab ? "B = OK / A = Back" : "A = OK / B = Back");
    snprintf(vals[12], sizeof(vals[12]), ">");
    snprintf(vals[13], sizeof(vals[13]), ">");

    int by = 86;
    int bh = C_H - 38 - by;
    int row_h = large ? 42 : 36;
    int vis = bh / (row_h + 4);
    if (vis < 1) vis = 1;
    if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
    if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

    for (int i = 0; i < vis && g_st.scroll + i < SETTINGS_COUNT; i++) {
        int idx = g_st.scroll + i;
        int ry = by + i * (row_h + 4);
        int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
        fill_rounded(g_fb, 16, ry, C_W - 32, row_h, 8, foc ? P->raised : P->surface, 255);
        stroke_rounded(g_fb, 16, ry, C_W - 32, row_h, 8, 1, foc ? P->focus : P->separator);
        if (foc) draw_focus_ring(g_fb, P, 16, ry, C_W - 32, row_h, 8, 0);

        draw_text_ellipsized(g_fb, 28, ry + (large ? 9 : 7), 340, labels[idx], P->text, large ? 74 : 68);
        font_set_render_scale(large ? 72 : 66);
        int vw = font_measure_text(vals[idx]);
        font_draw_text(g_fb, C_W, C_H, C_W - 28 - vw, ry + (large ? 9 : 7), vals[idx],
                       foc ? P->accent : P->text2);
        font_set_render_scale(100);
        hit_add(16, ry, C_W - 32, row_h, HIT_SETTING_ROW, idx, 0);
    }

    render_footer(P, T(STR_CONFIRM), NULL, NULL, T(STR_BACK));
}

/* ---- OVERLAY: CONTROLLER-OPERABLE A–Z LETTER PICKER MODAL ---- */
static void render_letter_picker(const CuratorPalette *P) {
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 230 : 165);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 420, mh = 256;
    int mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 12, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);
    draw_text_ellipsized(g_fb, mx + 18, my + 12, mw - 36, T(STR_JUMP_TO_LETTER), P->text, 78);

    const int cols = 7;
    for (int i = 0; i < 27; i++) {
        int r = i / cols, c = i % cols;
        int bx = mx + 18 + c * 56;
        int by = my + 48 + r * 48;
        char lbl[2] = { i == 0 ? '#' : (char)('A' + i - 1), '\0' };
        int avail = g_letter_present[i];
        int foc = (g_letter_picker_sel == i);
        fill_rounded(g_fb, bx, by, 48, 40, 8, foc ? P->accent : (avail ? P->raised : P->canvas), 255);
        stroke_rounded(g_fb, bx, by, 48, 40, 8, 1, avail ? P->border : P->separator);
        if (foc) draw_focus_ring(g_fb, P, bx, by, 48, 40, 8, 1);
        font_set_render_scale(74);
        int tw = font_measure_text(lbl);
        font_draw_text(g_fb, C_W, C_H, bx + (48 - tw) / 2, by + 8, lbl,
                       foc ? P->on_accent : (avail ? P->text : P->disabled));
        font_set_render_scale(100);
        if (avail) hit_add(bx, by, 48, 40, HIT_LETTER_CELL, i, 0);
    }
}

/* ---- OVERLAY: "SURPRISE ME" CLASSIC SHUFFLE MODAL ---- */
static void render_surprise_modal(const CuratorPalette *P) {
    if (g_surprise_game_idx < 0 || g_surprise_game_idx >= g_game_count) return;
    const CuratorGame *g = &g_games[g_surprise_game_idx];
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 235 : 175);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 520, mh = 256;
    int mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);
    fill_rounded(g_fb, mx, my, 6, mh, 3, platform_accent_color(g->platform, P->is_dark), 255);

    draw_text_ellipsized(g_fb, mx + 22, my + 12, mw - 44, T(STR_TONIGHTS_PICK), P->accent, 64);
    draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                   mx + 22, my + 42, 128, 148, 1, 0);

    int rx = mx + 166, rw = mw - 186;
    draw_text_ellipsized(g_fb, rx, my + 42, rw, g->title, P->text, 82);
    char sub[120];
    if (g->dev[0] && g->year > 0) snprintf(sub, sizeof(sub), "%s · %s · %d", db_platform_name(g->platform), g->dev, g->year);
    else snprintf(sub, sizeof(sub), "%s · %s", db_platform_name(g->platform), db_game_active_edition(g));
    draw_text_ellipsized(g_fb, rx, my + 70, rw, sub, P->text2, 58);

    const char *hk = (g_prefs.language == LANG_PT && g->hook_pt[0]) ? g->hook_pt
                   : (g->hook_en[0] ? g->hook_en : T(STR_ESSENTIAL_CLASSICS));
    draw_wrapped_text(g_fb, rx, my + 96, rw, 4, 18, hk, P->text, 58);

    int by = my + mh - 48;
    draw_primary_btn(g_fb, P, mx + 22, by, 140, 34, T(STR_PLAY), g_surprise_btn == 0, 66);
    hit_add(mx + 22, by, 140, 34, HIT_SURPRISE_BTN, 0, 0);
    draw_secondary_btn(g_fb, P, mx + 174, by, 160, 34, T(STR_GAME_DETAILS), g_surprise_btn == 1, 64);
    hit_add(mx + 174, by, 160, 34, HIT_SURPRISE_BTN, 1, 0);
    draw_secondary_btn(g_fb, P, mx + 346, by, 152, 34, T(STR_ROLL_AGAIN), g_surprise_btn == 2, 64);
    hit_add(mx + 346, by, 152, 34, HIT_SURPRISE_BTN, 2, 0);
}

/* ---- OVERLAY: ONIONOS-STYLE QUICK GAME SWITCHER CAROUSEL ---- */
static void render_switcher_modal(const CuratorPalette *P) {
    if (g_switcher_cnt <= 0) return;
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 240 : 185);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 584, mh = 292;
    int mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    draw_text_ellipsized(g_fb, mx + 20, my + 12, 300, T(STR_QUICK_SWITCHER), P->text, 78);
    char cnt[48];
    snprintf(cnt, sizeof(cnt), "%d / %d", g_switcher_sel + 1, g_switcher_cnt);
    draw_text_ellipsized(g_fb, mx + mw - 86, my + 16, 66, cnt, P->text2, 60);

    int vis = (g_switcher_cnt < 3) ? g_switcher_cnt : 3;
    int first = (g_switcher_sel >= vis) ? g_switcher_sel - vis + 1 : 0;
    int gap = 12;
    int cw = (mw - 40 - gap * (vis - 1)) / vis;
    int cy = my + 48, ch = 196;
    for (int k = 0; k < vis && first + k < g_switcher_cnt; k++) {
        int idx = first + k;
        const CuratorGame *g = &g_games[g_switcher_games[idx]];
        int cx = mx + 20 + k * (cw + gap);
        int foc = (idx == g_switcher_sel);
        draw_card(g_fb, P, cx, cy, cw, ch, 10, foc);
        if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);
        draw_art_frame(g_fb, P, db_game_active_cover(g), g->title, g->platform,
                       cx + 10, cy + 10, cw - 20, 118, 1, 0);
        draw_text_ellipsized(g_fb, cx + 10, cy + 136, cw - 20, g->title, P->text, 64);
        draw_text_ellipsized(g_fb, cx + 10, cy + 156, cw - 20, db_platform_name(g->platform), P->text2, 54);
        draw_text_ellipsized(g_fb, cx + 10, cy + 174, cw - 20,
                             g->has_savestate ? T(STR_SESSION_SAVED) : T(STR_PLAY),
                             g->has_savestate ? P->positive : P->accent, 52);
        hit_add(cx, cy, cw, ch, HIT_SWITCHER_ROW, idx, 0);
    }

    char hint[120];
    snprintf(hint, sizeof(hint), "A: %s  ·  Y: %s  ·  B: %s",
             T(STR_PLAY), T(STR_GAME_DETAILS), T(STR_BACK));
    draw_text_ellipsized(g_fb, mx + 20, my + mh - 30, mw - 40, hint, P->text2, 58);
}

/* ---- OVERLAY: STORAGE / INCOMPATIBLE SAVE RECOVERY MODAL ---- */
static void render_error_modal(const CuratorPalette *P) {
    fill_rect_alpha(g_fb, 0, 0, C_W, C_H, P->scrim, P->is_hc ? 240 : 180);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 460, mh = 180;
    int mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 12, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);
    fill_rounded(g_fb, mx, my, 6, mh, 3, P->error, 255);
    const char *t = (g_error_modal == 1) ? T(STR_STORAGE_DISCONNECTED) : T(STR_SAVE_INCOMPATIBLE);
    const char *d = (g_error_modal == 1) ? T(STR_STORAGE_DISCONNECTED_DESC) : T(STR_SAVE_INCOMPATIBLE_DESC);
    const char *a = (g_error_modal == 1) ? T(STR_RETRY_STORAGE) : T(STR_LAUNCH_NORMAL);
    draw_text_ellipsized(g_fb, mx + 24, my + 18, mw - 40, t, P->error, 78);
    draw_wrapped_text(g_fb, mx + 24, my + 50, mw - 40, 3, 20, d, P->text, 64);
    draw_primary_btn(g_fb, P, mx + 24, my + mh - 50, 210, 34, a, 1, 66);
    hit_add(mx + 24, my + mh - 50, 210, 34, HIT_ERROR_BTN, 0, 0);
    draw_secondary_btn(g_fb, P, mx + 246, my + mh - 50, 140, 34, T(STR_BACK), 0, 66);
    hit_add(mx + 246, my + mh - 50, 140, 34, HIT_ERROR_BTN, 1, 0);
}

/* ---- INPUT HANDLER (Strict Focus Map, Predictable Navigation) ---- */
static void handle_input(void) {
    input_update();

    /* 1. Error recovery modal */
    if (g_error_modal) {
        if (btn_back_pressed()) {
            g_error_modal = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (btn_confirm_pressed()) {
            g_error_modal = 0;
            g_force_storage_err = 0;
            db_load_all();
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
        return;
    }

    /* 1b. "Surprise Me" Classic Shuffle Modal */
    if (g_surprise_open) {
        if (btn_back_pressed()) {
            g_surprise_open = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_LEFT) && g_surprise_btn > 0) {
            g_surprise_btn--;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_RIGHT) && g_surprise_btn < 2) {
            g_surprise_btn++;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (btn_confirm_pressed()) {
            if (g_surprise_btn == 0) {
                g_surprise_open = 0;
                attempt_launch_game(g_surprise_game_idx);
            } else if (g_surprise_btn == 1) {
                g_surprise_open = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, g_surprise_game_idx);
            } else {
                g_surprise_game_idx = pick_surprise_gem(g_surprise_game_idx);
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
        }
        return;
    }

    /* 1c. OnionOS-Style Quick Game Switcher Modal */
    if (g_switcher_open) {
        if (btn_back_pressed()) {
            g_switcher_open = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_LEFT) && g_switcher_sel > 0) {
            g_switcher_sel--;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_RIGHT) && g_switcher_sel + 1 < g_switcher_cnt) {
            g_switcher_sel++;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_Y) && g_switcher_sel < g_switcher_cnt) {
            int gi = g_switcher_games[g_switcher_sel];
            g_switcher_open = 0;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            nav_push(SCR_DETAILS, gi);
        } else if (btn_confirm_pressed() && g_switcher_sel < g_switcher_cnt) {
            int gi = g_switcher_games[g_switcher_sel];
            g_switcher_open = 0;
            attempt_launch_game(gi);
        }
        return;
    }

    /* 2. A-Z Letter Picker Modal */
    if (g_letter_picker_open) {
        if (btn_back_pressed()) {
            g_letter_picker_open = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            return;
        }
        int dir = input_repeat(FROG_BTN_RIGHT) ? 1 : input_repeat(FROG_BTN_LEFT) ? -1
                : input_repeat(FROG_BTN_DOWN)  ? 7 : input_repeat(FROG_BTN_UP)   ? -7 : 0;
        if (dir != 0) {
            int cur = g_letter_picker_sel;
            for (int tries = 0; tries < 27; tries++) {
                cur = (cur + dir + 27) % 27;
                if (g_letter_present[cur]) { g_letter_picker_sel = cur; break; }
            }
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        if (btn_confirm_pressed()) {
            jump_to_letter_bucket(g_letter_picker_sel);
            g_letter_picker_open = 0;
            g_st.focus_zone = 1;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
        return;
    }

    /* Global Quick Game Switcher shortcut (L2 on Home, or L2+R2 anywhere) */
    if ((g_st.screen == SCR_HOME && input_was_pressed(FROG_BTN_L2)) ||
        (input_is_pressed(FROG_BTN_L2) && input_was_pressed(FROG_BTN_R2))) {
        open_switcher_modal();
        return;
    }

    /* Global Surprise Me shortcut (Select on Home or Library) */
    if ((g_st.screen == SCR_HOME || g_st.screen == SCR_LIBRARY) && input_was_pressed(FROG_BTN_SELECT)) {
        open_surprise_modal();
        return;
    }

    /* Global Search utility shortcut (X) from main destinations */
    if (input_was_pressed(FROG_BTN_X) && g_st.screen != SCR_SEARCH && g_st.screen != SCR_SETTINGS) {
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        g_search_kbd_focus = 1;
        nav_push(SCR_SEARCH, 0);
        return;
    }

    /* Shoulder L1 / R1 switch top 4 destinations when on root destinations */
    if (g_st.screen == SCR_HOME || g_st.screen == SCR_LIBRARY ||
        g_st.screen == SCR_MUSEUM || g_st.screen == SCR_SETTINGS) {
        if (input_was_pressed(FROG_BTN_L1) && g_st.nav_tab > 0) {
            nav_switch_top_tab(g_st.nav_tab - 1);
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            return;
        }
        if (input_was_pressed(FROG_BTN_R1) && g_st.nav_tab < 3) {
            nav_switch_top_tab(g_st.nav_tab + 1);
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            return;
        }
    }

    /* Top Nav Bar Focus Zone (Zone 0) — reachable via D-Pad UP without needing L1/R1! */
    if (g_st.focus_zone == 0) {
        if (input_was_pressed(FROG_BTN_LEFT) && g_st.nav_tab > 0) {
            nav_switch_top_tab(g_st.nav_tab - 1);
            g_st.focus_zone = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.nav_tab < 3) {
            nav_switch_top_tab(g_st.nav_tab + 1);
            g_st.focus_zone = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) {
            g_st.focus_zone = 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        return;
    }

    /* ---- Screen-specific Navigation ---- */
    if (g_st.screen == SCR_HOME) {
        int hero_gi = find_hero_game();
        if (input_was_pressed(FROG_BTN_UP)) {
            if (g_st.sel > 0) g_st.sel--;
            else g_st.focus_zone = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_DOWN)) {
            if (g_st.sel < 4) g_st.sel++;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_LEFT)) {
            if (g_home_shelf_sel[g_st.sel] > 0) g_home_shelf_sel[g_st.sel]--;
        } else if (input_repeat(FROG_BTN_RIGHT)) {
            int max_i = (g_st.sel == 0) ? 1 : (g_st.sel == 1) ? 11 : (g_st.sel == 3) ? MAX_PLATFORMS - 1
                      : (g_st.sel == 4) ? g_museum_count : 20;
            if (g_home_shelf_sel[g_st.sel] < max_i) g_home_shelf_sel[g_st.sel]++;
        } else if (input_was_pressed(FROG_BTN_Y)) {
            if (g_st.sel == 0 && hero_gi >= 0) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, hero_gi);
            } else if (g_st.sel == 1 && hero_gi >= 0) {
                const CdbGame *cg = cdb_find_game(g_games[hero_gi].id);
                if (cg) {
                    int idx = 0;
                    for (uint16_t e = 0; e < cg->edge_count; e++) {
                        int gi = db_find_by_id(cdb_str(g_cdb.edges[cg->edge_start + e].target_id_str));
                        if (gi >= 0 && g_games[gi].available) {
                            if (idx == g_home_shelf_sel[1]) { curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); nav_push(SCR_DETAILS, gi); return; }
                            idx++;
                        }
                    }
                }
            } else if (g_st.sel == 2) {
                int favs[32], fcnt = 0;
                for (int i = 0; i < g_game_count && fcnt < 32; i++)
                    if (g_games[i].favorite && g_games[i].available) favs[fcnt++] = i;
                if (g_home_shelf_sel[2] < fcnt) { curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); nav_push(SCR_DETAILS, favs[g_home_shelf_sel[2]]); }
            }
        } else if (btn_confirm_pressed()) {
            if (g_st.sel == 0 && hero_gi >= 0) {
                if (g_home_shelf_sel[0] == 1) { curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); nav_push(SCR_DETAILS, hero_gi); }
                else attempt_launch_game(hero_gi);
            } else if (g_st.sel == 1) {
                int recs[12], rcnt = 0;
                if (hero_gi >= 0) {
                    const CdbGame *cg = cdb_find_game(g_games[hero_gi].id);
                    if (cg) {
                        for (uint16_t e = 0; e < cg->edge_count && rcnt < 12; e++) {
                            int gi = db_find_by_id(cdb_str(g_cdb.edges[cg->edge_start + e].target_id_str));
                            if (gi >= 0 && g_games[gi].available) recs[rcnt++] = gi;
                        }
                    }
                }
                if (rcnt == 0) {
                    for (int i = 0; i < g_game_count && rcnt < 8; i++)
                        if (i != hero_gi && g_games[i].available && (cdb_game_flags(g_games[i].id) & CDB_FLAG_GEM_PICK)) recs[rcnt++] = i;
                }
                if (g_home_shelf_sel[1] < rcnt) {
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    nav_push(SCR_DETAILS, recs[g_home_shelf_sel[1]]);
                }
            } else if (g_st.sel == 2) {
                int favs[32], fcnt = 0;
                for (int i = 0; i < g_game_count && fcnt < 32; i++)
                    if (g_games[i].favorite && g_games[i].available) favs[fcnt++] = i;
                if (g_home_shelf_sel[2] < fcnt) attempt_launch_game(favs[g_home_shelf_sel[2]]);
            } else if (g_st.sel == 3) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                g_st.nav_tab = 1;
                nav_push(SCR_CONSOLE, g_home_shelf_sel[3]);
            } else if (g_st.sel == 4) {
                if (g_home_shelf_sel[4] == 0) {
                    const CdbMilestone *ms = cdb_today_milestone(0);
                    int gi = ms ? db_find_by_id(cdb_str(ms->linked_game_id_str)) : -1;
                    if (gi >= 0) { curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); nav_push(SCR_DETAILS, gi); }
                } else if (g_home_shelf_sel[4] - 1 < g_museum_count) {
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    g_st.nav_tab = 2;
                    nav_push(SCR_ARTICLE, g_home_shelf_sel[4] - 1);
                }
            }
        }
    } else if (g_st.screen == SCR_LIBRARY) {
        if (g_st.focus_zone == 2) {
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) { g_st.sub_tab--; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 3) { g_st.sub_tab++; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
            else if (input_was_pressed(FROG_BTN_UP)) g_st.focus_zone = 0;
            else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) g_st.focus_zone = 1;
        } else {
            int max_n = (g_st.sub_tab == 0) ? MAX_PLATFORMS
                      : (g_st.sub_tab == 2) ? g_collection_count : g_list_count;
            int step = (g_st.sub_tab == 0 && !g_prefs.text_large) ? 2 : 1;
            if (input_repeat(FROG_BTN_UP)) {
                if (g_st.sel >= step) g_st.sel -= step;
                else g_st.focus_zone = 2;
            } else if (input_repeat(FROG_BTN_DOWN)) {
                if (g_st.sel + step < max_n) g_st.sel += step;
            } else if (g_st.sub_tab == 0 && !g_prefs.text_large && input_was_pressed(FROG_BTN_LEFT) && (g_st.sel % 2) == 1) {
                g_st.sel--;
            } else if (g_st.sub_tab == 0 && !g_prefs.text_large && input_was_pressed(FROG_BTN_RIGHT) && (g_st.sel % 2) == 0 && g_st.sel + 1 < max_n) {
                g_st.sel++;
            } else if (input_was_pressed(FROG_BTN_Y) && (g_st.sub_tab == 1 || g_st.sub_tab == 3) && g_st.sel < g_list_count) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, g_list_idx[g_st.sel]);
            } else if (btn_confirm_pressed() && g_st.sel < max_n) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                if (g_st.sub_tab == 0) nav_push(SCR_CONSOLE, g_st.sel);
                else if (g_st.sub_tab == 2) nav_push(SCR_COLLECTION, g_st.sel);
                else attempt_launch_game(g_list_idx[g_st.sel]);
            } else if (btn_back_pressed()) {
                nav_switch_top_tab(0);
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            }
        }
    } else if (g_st.screen == SCR_CONSOLE) {
        if (btn_back_pressed()) { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
        /* Shoulder L2/R2 quick jump to A-Z Letter Picker */
        if (input_was_pressed(FROG_BTN_L2) || input_was_pressed(FROG_BTN_R2)) {
            if (g_st.sort_mode != 0) { g_st.sort_mode = 0; rebuild_current_list(); }
            compute_letter_buckets();
            g_letter_picker_open = 1;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            return;
        }
        if (g_st.focus_zone == 2) {
            /* Visible toolbar: [A-Z] [Filter] [Classics] [Sort] */
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) g_st.sub_tab--;
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 3) g_st.sub_tab++;
            else if (input_was_pressed(FROG_BTN_DOWN)) g_st.focus_zone = 1;
            else if (btn_confirm_pressed()) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                if (g_st.sub_tab == 0) {
                    if (g_st.sort_mode != 0) { g_st.sort_mode = 0; rebuild_current_list(); }
                    compute_letter_buckets();
                    g_letter_picker_open = 1;
                } else if (g_st.sub_tab == 1) {
                    g_st.filter_mode = (g_st.filter_mode + 1) % 5;
                    g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
                } else if (g_st.sub_tab == 2) {
                    /* Open first editorial collection for this console */
                    const char *pid = g_platforms[g_st.param].id;
                    for (int c = 0; c < g_collection_count; c++) {
                        if (strcmp(g_collections[c].platform, pid) == 0) {
                            nav_push(SCR_COLLECTION, c);
                            return;
                        }
                    }
                    show_toast(T(STR_NO_HISTORY_YET));
                } else if (g_st.sub_tab == 3) {
                    g_st.sort_mode = (g_st.sort_mode + 1) % 3;
                    g_list_dirty = 1;
                }
            }
        } else {
            if (input_repeat(FROG_BTN_UP)) {
                if (g_st.sel > 0) g_st.sel--;
                else g_st.focus_zone = 2;
            } else if (input_repeat(FROG_BTN_DOWN)) {
                if (g_st.sel + 1 < g_list_count) g_st.sel++;
            } else if (input_repeat(FROG_BTN_LEFT)) {
                g_st.sel = (g_st.sel >= 8) ? g_st.sel - 8 : 0;
            } else if (input_repeat(FROG_BTN_RIGHT)) {
                g_st.sel = (g_st.sel + 8 < g_list_count) ? g_st.sel + 8 : (g_list_count > 0 ? g_list_count - 1 : 0);
            } else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < g_list_count) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, g_list_idx[g_st.sel]);
            } else if (btn_confirm_pressed() && g_st.sel < g_list_count) {
                attempt_launch_game(g_list_idx[g_st.sel]);
            }
        }
    } else if (g_st.screen == SCR_COLLECTION) {
        if (btn_back_pressed()) { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
        if (g_st.focus_zone == 2) {
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) { g_st.sub_tab--; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 2) { g_st.sub_tab++; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
            else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) g_st.focus_zone = 1;
        } else {
            if (input_repeat(FROG_BTN_UP)) { if (g_st.sel > 0) g_st.sel--; else g_st.focus_zone = 2; }
            else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_list_count) g_st.sel++;
            else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < g_list_count) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, g_list_idx[g_st.sel]);
            } else if (btn_confirm_pressed() && g_st.sel < g_list_count) {
                attempt_launch_game(g_list_idx[g_st.sel]);
            }
        }
    } else if (g_st.screen == SCR_DETAILS) {
        CuratorGame *g = &g_games[g_st.param];
        const CdbGame *cg = cdb_find_game(g->id);
        if (btn_back_pressed()) {
            if (g_st.sub_tab == 1 && g_st.focus_zone == 3) {
                /* Exit Full-Screen Story Reader back to Game Page tabs (preserving scroll position!) */
                g_st.focus_zone = 2;
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
                return;
            }
            g_details_scroll_px = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            nav_pop();
            return;
        }
        /* L1/R1 always jump cleanly between the 6 Details tabs! */
        if (input_was_pressed(FROG_BTN_L1) && g_st.sub_tab > 0) {
            g_st.sub_tab--; g_st.scroll = 0; g_details_scroll_px = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
        }
        if (input_was_pressed(FROG_BTN_R1) && g_st.sub_tab < 5) {
            g_st.sub_tab++; g_st.scroll = 0; g_details_scroll_px = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
        }
        if (g_st.focus_zone == 1) {
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sel > 0) g_st.sel--;
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sel < 1) g_st.sel++;
            else if (input_was_pressed(FROG_BTN_DOWN)) g_st.focus_zone = 2;
            else if (btn_confirm_pressed()) {
                if (g_st.sel == 0) {
                    if (g->available) attempt_launch_game(g_st.param);
                    else {
                        g->status = (g->status == USTATUS_WANT) ? USTATUS_NONE : USTATUS_WANT;
                        db_save_user_status();
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                        show_toast(g->status == USTATUS_WANT ? T(STR_WANT_TO_PLAY) : T(STR_STATUS_NONE));
                    }
                } else {
                    g->favorite = !g->favorite;
                    db_save_user_status();
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    show_toast(g->favorite ? T(STR_REMOVE_FAVORITE) : T(STR_ADD_FAVORITE));
                }
            }
        } else if (g_st.focus_zone == 2) {
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) { g_st.sub_tab--; g_st.scroll = 0; g_details_scroll_px = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 5) { g_st.sub_tab++; g_st.scroll = 0; g_details_scroll_px = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_UP)) g_st.focus_zone = 1;
            else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) {
                g_st.focus_zone = 3; g_st.scroll = 0;
            }
        } else if (g_st.focus_zone == 3) {
            if (g_st.sub_tab == 0 || g_st.sub_tab == 1 || g_st.sub_tab == 3) {
                /* Smooth vertical text-section scrolling! */
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_details_scroll_px > 0) {
                        g_details_scroll_px -= 36;
                        if (g_details_scroll_px < 0) g_details_scroll_px = 0;
                    } else {
                        g_st.focus_zone = 2;
                    }
                } else if (input_repeat(FROG_BTN_DOWN)) {
                    if (g_details_scroll_px < g_details_max_px) {
                        g_details_scroll_px += 36;
                        if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
                    }
                } else if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) {
                    g_st.sub_tab--; g_st.scroll = 0; g_details_scroll_px = 0;
                } else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 5) {
                    g_st.sub_tab++; g_st.scroll = 0; g_details_scroll_px = 0;
                }
            } else if (g_st.sub_tab == 2) {
                /* Related / Series & "If You Like" clickable list */
                int rcnt = 0, rel_idx[12];
                if (cg) {
                    for (uint16_t e = 0; e < cg->edge_count && rcnt < 12; e++) {
                        int gi = db_find_by_id(cdb_str(g_cdb.edges[cg->edge_start + e].target_id_str));
                        if (gi >= 0) rel_idx[rcnt++] = gi;
                    }
                }
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_st.scroll > 0) g_st.scroll--;
                    else g_st.focus_zone = 2;
                } else if (input_repeat(FROG_BTN_DOWN) && g_st.scroll + 1 < rcnt) {
                    g_st.scroll++;
                } else if (btn_confirm_pressed() && g_st.scroll < rcnt) {
                    g_details_scroll_px = 0;
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    nav_push(SCR_DETAILS, rel_idx[g_st.scroll]);
                }
            } else if (g_st.sub_tab == 4) {
                /* RetroAchievements & Offline Curator Medals checklist */
                int acnt = cg ? (int)cg->ach_count : 0;
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_st.scroll > 0) g_st.scroll--;
                    else g_st.focus_zone = 2;
                } else if (input_repeat(FROG_BTN_DOWN) && g_st.scroll + 1 < acnt) {
                    g_st.scroll++;
                } else if (btn_confirm_pressed() && g_st.scroll < acnt && g_st.scroll < 32) {
                    JournalEntry *je = journal_get(g->id, 1);
                    if (je) {
                        je->medal_mask ^= (1u << g_st.scroll);
                        journal_save(SD_ROOT);
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    }
                }
            } else {
                /* Tab 5: Journal, 5-Star Rating & Editions */
                if (input_was_pressed(FROG_BTN_UP)) {
                    if (g_st.scroll > 0) g_st.scroll--;
                    else g_st.focus_zone = 2;
                } else if (input_was_pressed(FROG_BTN_DOWN) && g_st.scroll < 3) {
                    g_st.scroll++;
                } else if (btn_confirm_pressed() || input_was_pressed(FROG_BTN_LEFT) || input_was_pressed(FROG_BTN_RIGHT)) {
                    int dir = input_was_pressed(FROG_BTN_LEFT) ? -1 : 1;
                    if (g_st.scroll == 0) {
                        g->status = (uint8_t)((g->status + dir + 4) % 4);
                        db_save_user_status();
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    } else if (g_st.scroll == 1) {
                        JournalEntry *je = journal_get(g->id, 1);
                        if (je) {
                            je->stars = (uint8_t)((je->stars + dir + 6) % 6);
                            journal_save(SD_ROOT);
                            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                        }
                    } else if (g_st.scroll == 2 && g->has_ptbr && g->orig_path[0]) {
                        g->prefer_orig = !g->prefer_orig;
                        db_save_user_status();
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                        show_toast(db_game_active_edition(g));
                    }
                }
            }
        }
    } else if (g_st.screen == SCR_MUSEUM) {
        if (input_repeat(FROG_BTN_UP)) {
            if (g_st.sel > 0) g_st.sel--;
            else g_st.focus_zone = 0;
        } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_museum_count) {
            g_st.sel++;
        } else if (btn_confirm_pressed() && g_st.sel < g_museum_count) {
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            nav_push(SCR_ARTICLE, g_st.sel);
        } else if (btn_back_pressed()) {
            nav_switch_top_tab(0);
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        }
    } else if (g_st.screen == SCR_ARTICLE) {
        const MuseumArticle *m = &g_museum[g_st.param];
        if (btn_back_pressed()) { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
        if (g_st.focus_zone == 1) {
            if (input_was_pressed(FROG_BTN_DOWN)) {
                if (g_st.scroll < 2) g_st.scroll++;
                else if (m->game_count > 0) g_st.focus_zone = 2;
            } else if (input_was_pressed(FROG_BTN_UP) && g_st.scroll > 0) {
                g_st.scroll--;
            } else if (btn_confirm_pressed() && m->game_count > 0) {
                g_st.focus_zone = 2;
            }
        } else {
            if (input_was_pressed(FROG_BTN_UP)) g_st.focus_zone = 1;
            else if (input_was_pressed(FROG_BTN_LEFT) && g_st.sel > 0) g_st.sel--;
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sel + 1 < m->game_count) g_st.sel++;
            else if (btn_confirm_pressed() && g_st.sel < m->game_count) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, m->game_idx[g_st.sel]);
            }
        }
    } else if (g_st.screen == SCR_SEARCH) {
        if (btn_back_pressed()) {
            if (!g_search_kbd_focus) g_search_kbd_focus = 1;
            else { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); }
            return;
        }
        if (input_was_pressed(FROG_BTN_X)) {
            g_search_query[0] = '\0'; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
            return;
        }
        if (g_search_kbd_focus) {
            if (input_repeat(FROG_BTN_LEFT))  g_search_kbd_c = (g_search_kbd_c + 9) % 10;
            if (input_repeat(FROG_BTN_RIGHT)) g_search_kbd_c = (g_search_kbd_c + 1) % 10;
            if (input_repeat(FROG_BTN_UP))    g_search_kbd_r = (g_search_kbd_r + 3) % 4;
            if (input_repeat(FROG_BTN_DOWN))  g_search_kbd_r = (g_search_kbd_r + 1) % 4;
            if (input_was_pressed(FROG_BTN_Y) && g_list_count > 0) { g_search_kbd_focus = 0; return; }
            if (btn_confirm_pressed()) {
                char ch = KBD_ROWS[g_search_kbd_r][g_search_kbd_c];
                size_t l = strlen(g_search_query);
                if (ch == ' ') { g_search_query[0] = '\0'; }
                else if (ch == '_') { if (l + 1 < sizeof(g_search_query)) { g_search_query[l] = ' '; g_search_query[l+1] = '\0'; } }
                else if (ch == '<') { if (l > 0) g_search_query[l-1] = '\0'; }
                else if (ch == '>') { g_search_kbd_focus = 0; return; }
                else if (l + 1 < sizeof(g_search_query)) { g_search_query[l] = ch; g_search_query[l+1] = '\0'; }
                g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
        } else {
            if (input_repeat(FROG_BTN_UP) && g_st.sel > 0) g_st.sel--;
            else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_list_count) g_st.sel++;
            else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < g_list_count) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, g_list_idx[g_st.sel]);
            } else if (btn_confirm_pressed()) {
                if (g_list_count == 0) { g_search_query[0] = '\0'; g_list_dirty = 1; g_search_kbd_focus = 1; }
                else attempt_launch_game(g_list_idx[g_st.sel]);
            }
        }
    } else if (g_st.screen == SCR_SETTINGS) {
        if (input_repeat(FROG_BTN_UP)) {
            if (g_st.sel > 0) g_st.sel--;
            else g_st.focus_zone = 0;
        } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < SETTINGS_COUNT) {
            g_st.sel++;
        } else if (btn_back_pressed()) {
            nav_switch_top_tab(0);
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (btn_confirm_pressed() || input_was_pressed(FROG_BTN_RIGHT) || input_was_pressed(FROG_BTN_LEFT)) {
            int dir = input_was_pressed(FROG_BTN_LEFT) ? -1 : 1;
            switch (g_st.sel) {
                case 0: g_prefs.appearance = (g_prefs.appearance + dir + 3) % 3; break;
                case 1: g_prefs.accent_theme = (g_prefs.accent_theme + dir + ACCENT_COUNT) % ACCENT_COUNT; break;
                case 2: g_prefs.auto_day_start = (g_prefs.auto_day_start + dir + 24) % 24; break;
                case 3: g_prefs.language = (g_prefs.language == LANG_PT) ? LANG_EN : LANG_PT; g_list_dirty = 1; break;
                case 4: g_prefs.high_contrast = !g_prefs.high_contrast; break;
                case 5: g_prefs.text_large = !g_prefs.text_large; break;
                case 6: g_prefs.density_compact = !g_prefs.density_compact; break;
                case 7: g_prefs.static_bg = !g_prefs.static_bg; break;
                case 8: g_prefs.reduce_motion = !g_prefs.reduce_motion; break;
                case 9: g_prefs.ui_sounds = !g_prefs.ui_sounds; break;
                case 10: g_prefs.ambient_music = !g_prefs.ambient_music; break;
                case 11: g_prefs.swap_ab = !g_prefs.swap_ab; break;
                case 12: curator_art_clear_cache(); show_toast(T(STR_CACHE_CLEARED)); break;
                case 13: {
                    char lf[512];
                    snprintf(lf, sizeof(lf), "%s/cubegm/frogui_launch.txt", SD_ROOT);
                    FILE *f = fopen(lf, "w");
                    if (f) { fprintf(f, "builtin\n%s/cubegm/shutdown.sh\n", SD_ROOT); fclose(f); }
                    if (env_cb) env_cb(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
                    break;
                }
            }
            curator_prefs_save();
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
    }
}

/* ---- Libretro Core Lifecycle ---- */
void retro_set_environment(retro_environment_t cb) { env_cb = cb; }
void retro_set_video_refresh(retro_video_refresh_t cb) { video_cb = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb) { audio_cb = cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_batch_cb = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { input_poll_cb = cb; }
void retro_set_input_state(retro_input_state_t cb) { input_state_cb = cb; }

unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_get_system_info(struct retro_system_info *info) {
    memset(info, 0, sizeof(*info));
    info->library_name     = "Curator OS";
    info->library_version  = "1.0.0";
    info->valid_extensions = "";
    info->need_fullpath    = false;
}
void retro_get_system_av_info(struct retro_system_av_info *info) {
    memset(info, 0, sizeof(*info));
    info->geometry.base_width   = C_W;
    info->geometry.base_height  = C_H;
    info->geometry.max_width    = C_W;
    info->geometry.max_height   = C_H;
    info->geometry.aspect_ratio = 4.0f / 3.0f;
    info->timing.fps            = 60.0;
    info->timing.sample_rate    = (double)SAMPLE_RATE;
}
void retro_set_controller_port_device(unsigned port, unsigned device) { (void)port; (void)device; }

void retro_init(void) {
    curator_prefs_load();
    input_init();
    font_init();
    if (!font_load_dual("SourceSans3-Regular.ttf", "SourceSans3-Semibold.ttf")) {
        font_load_from_settings("alium_Nunito.ttf");
    }
    font_set_size(22);
    db_load_all();
    {
        char cdb_path[512];
        snprintf(cdb_path, sizeof(cdb_path), "%s/frogui/curator/curator_extra.cdb", SD_ROOT);
        cdb_load(cdb_path);
        journal_load(SD_ROOT);
    }
    memset(&g_st, 0, sizeof(g_st));
    g_st.screen = SCR_HOME;
    g_st.nav_tab = 0;
    g_st.focus_zone = 1;
    g_stack_top = 0;
    g_list_dirty = 1;
    g_letter_picker_open = 0;
    g_surprise_open = 0;
    g_switcher_open = 0;
    g_error_modal = 0;
    g_details_scroll_px = 0;
}

void retro_deinit(void) {
    curator_art_clear_cache();
    cdb_free();
    free(g_games);
    g_games = NULL;
    g_game_count = 0;
    input_deinit();
}

void retro_reset(void) {
    g_stack_top = 0;
    nav_switch_top_tab(0);
}

bool retro_load_game(const struct retro_game_info *game) {
    (void)game;
    enum retro_pixel_format fmt = RETRO_PIXEL_FORMAT_RGB565;
    if (env_cb) env_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &fmt);
    return true;
}

void retro_unload_game(void) {}

void retro_run(void) {
    /* Feed libretro controller state into input.c (OR'd with cubevol shm on MIPS hardware!) */
    if (input_state_cb) {
        if (input_poll_cb) input_poll_cb();
        uint32_t raw = 0;
        #define RB(id, bit) if (input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, (id))) raw |= (1u << (bit))
        RB(RETRO_DEVICE_ID_JOYPAD_UP, 4);    RB(RETRO_DEVICE_ID_JOYPAD_DOWN, 6);
        RB(RETRO_DEVICE_ID_JOYPAD_LEFT, 7);  RB(RETRO_DEVICE_ID_JOYPAD_RIGHT, 5);
        RB(RETRO_DEVICE_ID_JOYPAD_A, 13);    RB(RETRO_DEVICE_ID_JOYPAD_B, 14);
        RB(RETRO_DEVICE_ID_JOYPAD_X, 12);    RB(RETRO_DEVICE_ID_JOYPAD_Y, 15);
        RB(RETRO_DEVICE_ID_JOYPAD_L, 10);    RB(RETRO_DEVICE_ID_JOYPAD_R, 11);
        RB(RETRO_DEVICE_ID_JOYPAD_L2, 8);    RB(RETRO_DEVICE_ID_JOYPAD_R2, 9);
        RB(RETRO_DEVICE_ID_JOYPAD_START, 3); RB(RETRO_DEVICE_ID_JOYPAD_SELECT, 0);
        #undef RB
        input_set_ext_raw(raw);
    }

    handle_input();

    /* Resolve active palette BEFORE painting frame (zero flash in Night/Auto mode!) */
    const CuratorPalette *P = curator_active_palette();
    hit_clear();
    fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);

    if (g_st.screen != SCR_DETAILS) render_top_bar(P);

    switch (g_st.screen) {
        case SCR_HOME:       render_home(P); break;
        case SCR_LIBRARY:    render_library(P); break;
        case SCR_CONSOLE:    render_console_browser(P); break;
        case SCR_COLLECTION: render_collection(P); break;
        case SCR_DETAILS:    render_details(P); break;
        case SCR_MUSEUM:     render_museum(P); break;
        case SCR_ARTICLE:    render_article(P); break;
        case SCR_SEARCH:     render_search(P); break;
        case SCR_SETTINGS:   render_settings(P); break;
    }

    if (g_letter_picker_open) render_letter_picker(P);
    if (g_surprise_open)      render_surprise_modal(P);
    if (g_switcher_open)      render_switcher_modal(P);
    if (g_error_modal)        render_error_modal(P);

    if (g_toast_frames > 0) {
        g_toast_frames--;
        font_set_render_scale(66);
        int tw = font_measure_text(g_toast_msg) + 28;
        font_set_render_scale(100);
        if (tw > C_W - 40) tw = C_W - 40;
        int tx = (C_W - tw) / 2, ty = C_H - 72;
        fill_rounded(g_fb, tx, ty, tw, 30, 8, P->text, 255);
        draw_text_ellipsized(g_fb, tx + 14, ty + 6, tw - 28, g_toast_msg, P->canvas, 66);
    }

    curator_audio_step(g_prefs.ui_sounds, g_prefs.ambient_music, audio_batch_cb, audio_cb);
    if (video_cb) video_cb(g_fb, C_W, C_H, C_W * sizeof(uint16_t));
}

/* ---- Exact 640x480 Pointer Click Dispatch (called by R36HD Studio browser canvas!) ---- */
int curator_handle_click(int x, int y) {
    for (int i = g_hit_count - 1; i >= 0; i--) {
        const HitRect *h = &g_hits[i];
        if (x < h->x || x >= h->x + h->w || y < h->y || y >= h->y + h->h) continue;
        switch (h->act) {
            case HIT_NONE:
                return 1; /* absorbed by modal card */
            case HIT_MODAL_CLOSE:
                g_letter_picker_open = 0;
                g_surprise_open = 0;
                g_switcher_open = 0;
                g_error_modal = 0;
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
                return 1;
            case HIT_TOP_TAB:
                nav_switch_top_tab(h->a);
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_TOP_SEARCH:
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                g_search_kbd_focus = 1;
                nav_push(SCR_SEARCH, 0);
                return 1;
            case HIT_TOP_THEME:
                if (g_prefs.high_contrast) {
                    g_prefs.high_contrast = 0;
                } else {
                    const CuratorPalette *P = curator_active_palette();
                    g_prefs.appearance = P->is_dark ? APPEAR_DAY : APPEAR_NIGHT;
                }
                curator_prefs_save();
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                return 1;
            case HIT_HOME_HERO_PLAY:
                g_st.focus_zone = 1; g_st.sel = 0; g_home_shelf_sel[0] = 0;
                attempt_launch_game(h->a);
                return 1;
            case HIT_HOME_HERO_DETAIL:
                g_st.focus_zone = 1; g_st.sel = 0; g_home_shelf_sel[0] = 1;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, h->a);
                return 1;
            case HIT_HOME_SHELF_TAB:
                g_st.focus_zone = 1;
                g_st.sel = h->a;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_HOME_SHELF_ITEM:
                g_st.focus_zone = 1;
                g_st.sel = h->a;
                if (h->a == 1 || h->a == 2) {
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    nav_push(SCR_DETAILS, h->b);
                } else if (h->a == 3) {
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    g_st.nav_tab = 1;
                    nav_push(SCR_CONSOLE, h->b);
                } else if (h->a == 4) {
                    if (h->b == 0) {
                        const CdbMilestone *ms = cdb_today_milestone(0);
                        int gi = ms ? db_find_by_id(cdb_str(ms->linked_game_id_str)) : -1;
                        if (gi >= 0) { curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); nav_push(SCR_DETAILS, gi); }
                    } else if (h->b - 1 < g_museum_count) {
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                        g_st.nav_tab = 2;
                        nav_push(SCR_ARTICLE, h->b - 1);
                    }
                }
                return 1;
            case HIT_LIB_SUBTAB:
                g_st.focus_zone = 1;
                g_st.sub_tab = h->a;
                g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_LIB_ITEM:
                g_st.focus_zone = 1;
                g_st.sel = h->a;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                if (g_st.sub_tab == 0) nav_push(SCR_CONSOLE, h->a);
                else if (g_st.sub_tab == 2) nav_push(SCR_COLLECTION, h->a);
                else if (h->a < g_list_count) nav_push(SCR_DETAILS, g_list_idx[h->a]);
                return 1;
            case HIT_CON_TOOLBAR:
                g_st.focus_zone = 2;
                g_st.sub_tab = h->a;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                if (h->a == 0) {
                    if (g_st.sort_mode != 0) { g_st.sort_mode = 0; rebuild_current_list(); }
                    compute_letter_buckets();
                    g_letter_picker_open = 1;
                } else if (h->a == 1) {
                    g_st.filter_mode = (g_st.filter_mode + 1) % 5;
                    g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
                } else if (h->a == 2) {
                    const char *pid = g_platforms[g_st.param].id;
                    for (int c = 0; c < g_collection_count; c++) {
                        if (strcmp(g_collections[c].platform, pid) == 0) {
                            nav_push(SCR_COLLECTION, c);
                            return 1;
                        }
                    }
                    show_toast(T(STR_NO_HISTORY_YET));
                } else if (h->a == 3) {
                    g_st.sort_mode = (g_st.sort_mode + 1) % 3;
                    g_list_dirty = 1;
                }
                return 1;
            case HIT_CON_ROW:
                g_st.focus_zone = 1;
                if (g_st.sel == h->a && h->a < g_list_count) {
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    nav_push(SCR_DETAILS, g_list_idx[h->a]);
                } else {
                    g_st.sel = h->a;
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_CON_PREVIEW:
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, h->a);
                return 1;
            case HIT_COL_SUBTAB:
                g_st.focus_zone = 1;
                g_st.sub_tab = h->a;
                g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_COL_ROW:
                g_st.focus_zone = 1;
                g_st.sel = h->a;
                if (h->a < g_list_count) {
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    nav_push(SCR_DETAILS, g_list_idx[h->a]);
                }
                return 1;
            case HIT_DET_BACK:
                if (g_st.sub_tab == 1 && g_st.focus_zone == 3) {
                    g_st.focus_zone = 2;
                    curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
                } else {
                    g_details_scroll_px = 0;
                    curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
                    nav_pop();
                }
                return 1;
            case HIT_DET_PLAY:
                if (g_st.param >= 0 && g_st.param < g_game_count) {
                    CuratorGame *g = &g_games[g_st.param];
                    g_st.focus_zone = 1; g_st.sel = 0;
                    if (g->available) {
                        attempt_launch_game(g_st.param);
                    } else {
                        g->status = (g->status == USTATUS_WANT) ? USTATUS_NONE : USTATUS_WANT;
                        db_save_user_status();
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                        show_toast(g->status == USTATUS_WANT ? T(STR_WANT_TO_PLAY) : T(STR_STATUS_NONE));
                    }
                }
                return 1;
            case HIT_DET_FAV:
                if (g_st.param >= 0 && g_st.param < g_game_count) {
                    CuratorGame *g = &g_games[g_st.param];
                    g_st.focus_zone = 1; g_st.sel = 1;
                    g->favorite = !g->favorite;
                    db_save_user_status();
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    show_toast(g->favorite ? T(STR_REMOVE_FAVORITE) : T(STR_ADD_FAVORITE));
                }
                return 1;
            case HIT_DET_TAB:
                g_st.sub_tab = h->a;
                g_st.focus_zone = 2;
                g_st.scroll = 0;
                g_details_scroll_px = 0;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_DET_STORY_OPEN:
                g_st.focus_zone = 3;
                g_details_scroll_px = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                return 1;
            case HIT_DET_REL_ROW:
                g_details_scroll_px = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, h->a);
                return 1;
            case HIT_DET_MORE_ROW:
                if (g_st.param >= 0 && g_st.param < g_game_count) {
                    CuratorGame *g = &g_games[g_st.param];
                    g_st.focus_zone = 3; g_st.scroll = h->a;
                    if (h->a == 0) {
                        g->status = (uint8_t)((g->status + 1) % 4);
                        db_save_user_status();
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    } else if (h->a == 1) {
                        JournalEntry *je = journal_get(g->id, 1);
                        if (je) {
                            je->stars = (uint8_t)((je->stars + 1) % 6);
                            journal_save(SD_ROOT);
                            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                        }
                    } else if (h->a == 2 && g->has_ptbr && g->orig_path[0]) {
                        g->prefer_orig = !g->prefer_orig;
                        db_save_user_status();
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                        show_toast(db_game_active_edition(g));
                    }
                }
                return 1;
            case HIT_MUSEUM_ROW:
                g_st.focus_zone = 1; g_st.sel = h->a;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_ARTICLE, h->a);
                return 1;
            case HIT_ARTICLE_GAME:
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                nav_push(SCR_DETAILS, h->a);
                return 1;
            case HIT_SEARCH_KEY: {
                g_search_kbd_focus = 1;
                g_search_kbd_r = h->a; g_search_kbd_c = h->b;
                char ch = KBD_ROWS[h->a][h->b];
                size_t l = strlen(g_search_query);
                if (ch == ' ') { g_search_query[0] = '\0'; }
                else if (ch == '_') { if (l + 1 < sizeof(g_search_query)) { g_search_query[l] = ' '; g_search_query[l+1] = '\0'; } }
                else if (ch == '<') { if (l > 0) g_search_query[l-1] = '\0'; }
                else if (ch == '>') { g_search_kbd_focus = 0; return 1; }
                else if (l + 1 < sizeof(g_search_query)) { g_search_query[l] = ch; g_search_query[l+1] = '\0'; }
                g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            }
            case HIT_SEARCH_ROW:
                g_search_kbd_focus = 0;
                g_st.sel = h->a;
                if (h->a < g_list_count) {
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    nav_push(SCR_DETAILS, g_list_idx[h->a]);
                }
                return 1;
            case HIT_SETTING_ROW:
                g_st.focus_zone = 1;
                g_st.sel = h->a;
                switch (h->a) {
                    case 0: g_prefs.appearance = (g_prefs.appearance + 1) % 3; break;
                    case 1: g_prefs.accent_theme = (g_prefs.accent_theme + 1) % ACCENT_COUNT; break;
                    case 2: g_prefs.auto_day_start = (g_prefs.auto_day_start + 1) % 24; break;
                    case 3: g_prefs.language = (g_prefs.language == LANG_PT) ? LANG_EN : LANG_PT; g_list_dirty = 1; break;
                    case 4: g_prefs.high_contrast = !g_prefs.high_contrast; break;
                    case 5: g_prefs.text_large = !g_prefs.text_large; break;
                    case 6: g_prefs.density_compact = !g_prefs.density_compact; break;
                    case 7: g_prefs.static_bg = !g_prefs.static_bg; break;
                    case 8: g_prefs.reduce_motion = !g_prefs.reduce_motion; break;
                    case 9: g_prefs.ui_sounds = !g_prefs.ui_sounds; break;
                    case 10: g_prefs.ambient_music = !g_prefs.ambient_music; break;
                    case 11: g_prefs.swap_ab = !g_prefs.swap_ab; break;
                    case 12: curator_art_clear_cache(); show_toast(T(STR_CACHE_CLEARED)); break;
                    default: break;
                }
                curator_prefs_save();
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                return 1;
            case HIT_LETTER_CELL:
                jump_to_letter_bucket(h->a);
                g_letter_picker_open = 0;
                g_st.focus_zone = 1;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                return 1;
            case HIT_SURPRISE_BTN:
                g_surprise_btn = h->a;
                if (h->a == 0) { g_surprise_open = 0; attempt_launch_game(g_surprise_game_idx); }
                else if (h->a == 1) { g_surprise_open = 0; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); nav_push(SCR_DETAILS, g_surprise_game_idx); }
                else { g_surprise_game_idx = pick_surprise_gem(g_surprise_game_idx); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                return 1;
            case HIT_SWITCHER_ROW:
                if (h->a < g_switcher_cnt) {
                    int gi = g_switcher_games[h->a];
                    g_switcher_open = 0;
                    attempt_launch_game(gi);
                }
                return 1;
            case HIT_ERROR_BTN:
                g_error_modal = 0;
                if (h->a == 0) { g_force_storage_err = 0; db_load_all(); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
                else { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
                return 1;
            default:
                break;
        }
    }
    return 0;
}

/* ---- Optional QA Export Hooks (for automated native-scale screenshot matrix & acceptance tests) ---- */
void curator_qa_set_prefs(int appearance, int lang, int hc, int text_large, int storage_err) {
    g_prefs.appearance = appearance;
    g_prefs.language = lang;
    g_prefs.high_contrast = hc;
    g_prefs.text_large = text_large;
    g_force_storage_err = storage_err;
    g_list_dirty = 1;
}

void curator_qa_goto(int screen, int param, int sub_tab, int sel) {
    g_letter_picker_open = 0;
    g_surprise_open = 0;
    g_switcher_open = 0;
    g_error_modal = 0;
    g_details_scroll_px = 0;
    g_st.screen = (ScreenId)screen;
    g_st.param = param;
    g_st.sub_tab = sub_tab;
    g_st.sel = sel;
    g_st.scroll = 0;
    g_st.focus_zone = 1;
    if (screen == SCR_HOME) g_st.nav_tab = 0;
    else if (screen == SCR_LIBRARY || screen == SCR_CONSOLE || screen == SCR_COLLECTION) g_st.nav_tab = 1;
    else if (screen == SCR_MUSEUM || screen == SCR_ARTICLE) g_st.nav_tab = 2;
    else if (screen == SCR_SETTINGS) g_st.nav_tab = 3;
    g_list_dirty = 1;
    rebuild_current_list();
}

void curator_qa_set_details_scroll(int px, int zone) {
    g_details_scroll_px = px;
    g_st.focus_zone = zone;
}
void curator_qa_set_accent(int acc) { g_prefs.accent_theme = acc % ACCENT_COUNT; }
void curator_qa_open_surprise(int gi) { g_surprise_game_idx = gi; g_surprise_btn = 0; g_surprise_open = 1; }
void curator_qa_open_switcher(void) { open_switcher_modal(); }

void curator_qa_open_letter_picker(void) {
    if (g_st.screen == SCR_CONSOLE) {
        compute_letter_buckets();
        g_letter_picker_open = 1;
        g_letter_picker_sel = 3; /* 'C' */
    }
}

void curator_qa_set_search(const char *q) {
    strncpy(g_search_query, q ? q : "", sizeof(g_search_query) - 1);
    g_search_query[sizeof(g_search_query) - 1] = '\0';
    g_search_kbd_focus = 0;
    g_list_dirty = 1;
    rebuild_current_list();
}

int curator_qa_list_count(void) { return g_list_count; }
int curator_qa_game_count(void) { return g_game_count; }
size_t curator_qa_art_bytes(void) { return curator_art_cache_bytes(); }

unsigned retro_get_region(void)                                    { return RETRO_REGION_NTSC; }
size_t   retro_serialize_size(void)                                { return 0; }
bool     retro_serialize(void *d, size_t s)                        { (void)d; (void)s; return false; }
bool     retro_unserialize(const void *d, size_t s)                { (void)d; (void)s; return false; }
void     retro_cheat_reset(void)                                   {}
void     retro_cheat_set(unsigned i, bool e, const char *c)        { (void)i; (void)e; (void)c; }
void    *retro_get_memory_data(unsigned id)                        { (void)id; return NULL; }
size_t   retro_get_memory_size(unsigned id)                        { (void)id; return 0; }
bool     retro_load_game_special(unsigned t,
             const struct retro_game_info *i, size_t n)            { (void)t; (void)i; (void)n; return false; }
