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
#include "curator_series.h"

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
    SCR_SETTINGS,
    SCR_SERIES_DETAIL
} ScreenId;

/* Zero button-bleed guard across screen & modal transitions (Requirement #1) */
static int g_input_lock_frames = 0;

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
    g_st.focus_zone = 1; /* Always give immediate visible focus to content! */
    g_st.sel    = 0;
    g_st.scroll = 0;
    g_st.sub_tab = 0;
    g_details_scroll_px = 0;
    g_list_dirty = 1;
    g_input_lock_frames = 3;
}

static void nav_pop(void) {
    g_input_lock_frames = 3;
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
    g_input_lock_frames = 3;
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
    HIT_HOME_SPOT_PLAY,
    HIT_HOME_SPOT_STORY,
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
    HIT_DET_SERIES,
    HIT_DET_GALLERY_IMG,
    HIT_LIGHTBOX_NAV,
    HIT_DET_STORY_OPEN,
    HIT_DET_REL_ROW,
    HIT_DET_MEDAL_ROW,
    HIT_DET_MORE_ROW,
    HIT_MUSEUM_SUBTAB,
    HIT_MUSEUM_ROW,
    HIT_SERIES_CARD,
    HIT_SERIES_GAME,
    HIT_TL_YEAR_BTN,
    HIT_TL_PLAT_BTN,
    HIT_TL_GAME,
    HIT_CAT_SLICE,
    HIT_CAT_GAME,
    HIT_YEAR_CELL,
    HIT_ARTICLE_GAME,
    HIT_SEARCH_KEY,
    HIT_SEARCH_ROW,
    HIT_SETTING_ROW,
    HIT_LETTER_CELL,
    HIT_SURPRISE_BTN,
    HIT_SWITCHER_ROW,
    HIT_ERROR_BTN,
    HIT_RANDOM_SERIES,
    HIT_MODAL_CLOSE
} HitAction;

typedef struct {
    int x, y, w, h;
    HitAction act;
    int a, b;
} HitRect;

#define MAX_HIT_RECTS 256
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

#include "curator_v4_home.h"

static void render_library(const CuratorPalette *P) {
    int large = g_prefs.text_large;
    int y = 54;

    /* Sub-tabs: Consoles | Favorites | Collections | My List */
    const StrId subs[4] = { STR_CONSOLES, STR_FAVORITES, STR_COLLECTIONS, STR_WANT_TO_PLAY };
    int tx = 16;
    for (int i = 0; i < 4; i++) {
        const char *lbl = T(subs[i]);
        int tw = typo_measure(TYPE_ACTION, lbl) + 18;
        int active = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        fill_rounded(g_fb, tx, y, tw, 28, 8, active ? P->accent : P->surface, 255);
        if (!active) stroke_rounded(g_fb, tx, y, tw, 28, 8, 1, P->separator);
        if (foc) draw_focus_ring(g_fb, P, tx, y, tw, 28, 8, active);
        draw_role_text(g_fb, tx + 9, y + 5, tw - 14, lbl, active ? P->on_accent : P->text, TYPE_ACTION);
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

                int text_x = cx + 16;
                int text_w = large ? (cw - 82) : (cw - 146);
                if (!large) {
                    /* Handcrafted pixel-art controller on left + 2-cover mosaic on right! */
                    draw_console_controller(g_fb, P, pi->id, cx + 10, cy + 12, 44, 30);
                    text_x = cx + 56;
                    draw_console_cover_mosaic(P, pi->id, cx + cw - 86, cy + 10, 78, row_h - 20);
                } else {
                    draw_console_controller(g_fb, P, pi->id, cx + 12, cy + 18, 44, 30);
                    text_x = cx + 62;
                }
                draw_role_text(g_fb, text_x, cy + 12, text_w,
                               db_platform_name(pi->id), P->text, large ? TYPE_SECTION : TYPE_ACTION);
                char cnt[48];
                i18n_fmt_games_count(count_platform_games(pi->id), cnt, sizeof(cnt));
                char sub[96];
                snprintf(sub, sizeof(sub), "%s · %d · %s", pi->maker, pi->year, cnt);
                draw_role_text(g_fb, text_x, cy + (large ? 38 : 34), text_w, sub, P->text2, TYPE_META);
                if (!large) {
                    const char *sm = (g_prefs.language == LANG_PT) ? pi->summary_pt : pi->summary_en;
                    draw_role_text(g_fb, cx + 14, cy + 56, cw - 108, sm, P->text2, TYPE_BADGE);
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
    draw_random_discover_pill(P, C_H - 32, 0);
}

/* ---- SCREEN 3: CONSOLE BROWSER (55/45 split or Single-Column Large Reflow + Letter Picker!) ---- */
static void render_console_browser(const CuratorPalette *P) {
    if (g_list_dirty) rebuild_current_list();
    const PlatformInfo *pi = &g_platforms[g_st.param];
    int large = g_prefs.text_large;

    /* Compact Platform Identity Header (y = 50..88) with iconic pixel-art controller sprite! */
    int hy = 50;
    fill_rounded(g_fb, 16, hy, 5, 34, 2, platform_accent_color(pi->id, P->is_dark), 255);
    draw_console_controller(g_fb, P, pi->id, 26, hy + 2, 44, 30);
    draw_role_text(g_fb, 76, hy, 310, db_platform_name(pi->id), P->text, TYPE_SECTION);

    char sub[80];
    i18n_fmt_games_count(g_list_count, sub, sizeof(sub));
    draw_role_text(g_fb, 76, hy + 22, 310, sub, P->text2, TYPE_META);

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
        int bw = typo_measure(TYPE_META, tb_labels[i]) + 16;
        int active = (i == 1 && g_st.filter_mode > 0);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        fill_rounded(g_fb, tx, tb_y, bw, 24, 7, active ? P->accent : P->surface, 255);
        if (!active) stroke_rounded(g_fb, tx, tb_y, bw, 24, 7, 1, P->separator);
        if (foc) draw_focus_ring(g_fb, P, tx, tb_y, bw, 24, 7, active);
        draw_role_text(g_fb, tx + 8, tb_y + 3, bw - 12, tb_labels[i], active ? P->on_accent : P->text, TYPE_META);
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

        /* Index + mini Brazil flag + Classic/Masterpiece badge if applicable */
        int by = cy0 + ch - 24;
        int ptier = game_prestige_tier(cur_gi);
        if (ptier > 0 && pst == ART_LOADED) {
            draw_classic_badge(g_fb, P, prev_x + 14, cy0 + 14, ptier >= 2);
        }
        if (cg->has_ptbr) {
            draw_mini_br_flag(g_fb, prev_x + 13, by + 2, 18, 12);
            draw_role_text(g_fb, prev_x + 37, by, 72, "PT-BR", P->positive, TYPE_BADGE);
        }
        char idxs[24];
        snprintf(idxs, sizeof(idxs), "%d / %d", g_st.sel + 1, g_list_count);
        int iw = typo_measure(TYPE_BADGE, idxs);
        draw_role_text(g_fb, prev_x + prev_w - 12 - iw, by, iw + 4, idxs, P->text2, TYPE_BADGE);
    }

    render_footer(P, T(STR_PLAY), T(STR_GAME_DETAILS), T(STR_SEARCH), T(STR_BACK));
    draw_random_discover_pill(P, C_H - 32, 0);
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
        int bw = typo_measure(TYPE_META, T(ft[i])) + 18;
        int act = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        fill_rounded(g_fb, tx, ty, bw, 24, 7, act ? P->accent : P->surface, 255);
        if (!act) stroke_rounded(g_fb, tx, ty, bw, 24, 7, 1, P->separator);
        if (foc) draw_focus_ring(g_fb, P, tx, ty, bw, 24, 7, act);
        draw_role_text(g_fb, tx + 9, ty + 3, bw - 12, T(ft[i]), act ? P->on_accent : P->text, TYPE_META);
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

#include "curator_v4_details.h"
#include "curator_v4_museum.h"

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

        draw_role_text(g_fb, 28, ry + (large ? 9 : 7), 340, labels[idx], P->text, TYPE_ACTION);
        int vw = typo_measure(TYPE_ACTION, vals[idx]);
        draw_role_text(g_fb, C_W - 28 - vw, ry + (large ? 9 : 7), vw + 4, vals[idx],
                       foc ? P->accent : P->text2, TYPE_ACTION);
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

/* ---- Unified Action Helpers (Controller Confirm == Pointer Click — Requirement #1) ---- */
static void act_open_exhibit(int ei) {
    if (!g_cdb.loaded || ei < 0 || ei >= (int)g_cdb.hdr.exhibit_count) return;
    g_article_scroll_px = 0;
    g_article_game_sel = 0;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    g_st.nav_tab = 2;
    nav_push(SCR_ARTICLE, ei);
}

static void act_open_series(int si) {
    if (si < 0 || si >= g_series_count) return;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    nav_push(SCR_SERIES_DETAIL, si);
}

static void act_open_details_tab(int gi, int tab) {
    if (gi < 0 || gi >= g_game_count) return;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    nav_push(SCR_DETAILS, gi);
    g_st.sub_tab = tab;
    g_st.focus_zone = (tab == 1 || tab == 2 || tab == 3) ? 3 : 1;
    g_details_scroll_px = 0;
}

static void act_activate_home_item(int ri, int col) {
    if (ri < 0 || ri >= g_home_row_cnt) return;
    const HomeRow *row = &g_home_rows[ri];
    if (col < 0) col = 0;
    if (col >= row->count) col = row->count - 1;
    g_st.focus_zone = 1;
    g_st.sel = ri;
    g_home_row_sel[ri] = col;

    if (row->kind == HROW_HERO && row->spotlight_gi >= 0) {
        if (col == 1) act_open_details_tab(row->spotlight_gi, 0);
        else attempt_launch_game(row->spotlight_gi);
    } else if (row->kind == HROW_SPOTLIGHT && row->spotlight_gi >= 0) {
        if (col == 1) act_open_details_tab(row->spotlight_gi, 1); /* "Conhecer a história" -> História tab! */
        else attempt_launch_game(row->spotlight_gi);
    } else if (row->kind == HROW_GAME_SHELF && col >= 0 && col < row->count) {
        act_open_details_tab(row->items[col], 0);
    } else if (row->kind == HROW_SERIES_SHELF && col >= 0 && col < row->count) {
        act_open_series(row->items[col]);
    } else if (row->kind == HROW_MUSEUM_SHELF && col >= 0 && col < row->count) {
        act_open_exhibit(row->items[col]);
    } else if (row->kind == HROW_END_CTA) {
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        nav_switch_top_tab(1);
    }
}

/* ---- INPUT HANDLER (Strict Focus Map, Zero Button-Bleed, 100% Controller-First) ---- */
static void handle_input(void) {
    input_update();
    if (g_input_lock_frames > 0) {
        g_input_lock_frames--;
        return;
    }

    /* 0. Full-Screen Gallery Lightbox Overlay (highest priority!) */
    if (g_lightbox_open) {
        const CdbGame *cg = (g_lightbox_gi >= 0 && g_lightbox_gi < g_game_count)
                          ? cdb_find_game(g_games[g_lightbox_gi].id) : NULL;
        int gcnt = cg ? (int)cg->gallery_count : 0;
        if (btn_back_pressed() || btn_confirm_pressed()) {
            g_lightbox_open = 0;
            g_input_lock_frames = 3;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_LEFT) && gcnt > 1) {
            g_lightbox_idx = (g_lightbox_idx - 1 + gcnt) % gcnt;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_RIGHT) && gcnt > 1) {
            g_lightbox_idx = (g_lightbox_idx + 1) % gcnt;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        return;
    }

    /* 0b. Timeline "Jump to Year" Picker Modal */
    if (g_year_picker_open) {
        if (btn_back_pressed()) {
            g_year_picker_open = 0;
            g_input_lock_frames = 3;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            return;
        }
        int max_y = g_tl_year_cnt > 25 ? 25 : g_tl_year_cnt;
        if (input_repeat(FROG_BTN_LEFT) && g_year_picker_sel > 0) { g_year_picker_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_year_picker_sel + 1 < max_y) { g_year_picker_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_UP) && g_year_picker_sel >= 5) { g_year_picker_sel -= 5; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_DOWN) && g_year_picker_sel + 5 < max_y) { g_year_picker_sel += 5; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed() && g_year_picker_sel < g_tl_year_cnt) {
            g_st.sel = g_year_picker_sel;
            g_st.scroll = g_year_picker_sel;
            g_st.focus_zone = 1;
            g_year_picker_open = 0;
            g_input_lock_frames = 3;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
        return;
    }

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

    /* Global Random "Discover <Series>" shortcut (R2 when L2 is not held, on Home/Library/Console/Museum/Series!) */
    if (!input_is_pressed(FROG_BTN_L2) && input_was_pressed(FROG_BTN_R2) && g_series_count > 0 &&
        (g_st.screen == SCR_HOME || g_st.screen == SCR_LIBRARY || g_st.screen == SCR_CONSOLE ||
         g_st.screen == SCR_MUSEUM || g_st.screen == SCR_SERIES_DETAIL)) {
        int target_si = g_random_series_idx;
        g_random_series_idx = pick_random_series(target_si);
        if (g_st.screen == SCR_SERIES_DETAIL) {
            /* Surf cleanly between random Discover Series without deepening Back stack! */
            g_st.param = target_si;
            g_st.sel = 0;
            g_st.scroll = 0;
            g_input_lock_frames = 3;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        } else {
            act_open_series(target_si);
        }
        return;
    }

    /* Global Surprise Me shortcut (Select on Home or Library) */
    if ((g_st.screen == SCR_HOME || g_st.screen == SCR_LIBRARY) && input_was_pressed(FROG_BTN_SELECT)) {
        open_surprise_modal();
        return;
    }

    /* Global Search utility shortcut (X) — except on Search, Settings, or Timeline where X filters console */
    if (input_was_pressed(FROG_BTN_X) && g_st.screen != SCR_SEARCH && g_st.screen != SCR_SETTINGS &&
        !(g_st.screen == SCR_MUSEUM && g_st.sub_tab == 2)) {
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        g_search_kbd_focus = 1;
        nav_push(SCR_SEARCH, 0);
        return;
    }

    /* Shoulder L1 / R1 switch top 4 destinations on Home, Library, Settings (and Museum Zone 0).
     * Inside Museum content (Zones 1/2/3), L1/R1 smoothly switch Museum's 4 sub-sections! */
    if (g_st.screen == SCR_HOME || g_st.screen == SCR_LIBRARY || g_st.screen == SCR_SETTINGS ||
        (g_st.screen == SCR_MUSEUM && g_st.focus_zone == 0)) {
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
        if (g_home_dirty) build_home_feed();
        if (g_st.sel >= g_home_row_cnt) g_st.sel = g_home_row_cnt > 0 ? g_home_row_cnt - 1 : 0;
        const HomeRow *row = (g_home_row_cnt > 0) ? &g_home_rows[g_st.sel] : NULL;

        if (input_repeat(FROG_BTN_UP)) {
            if (g_st.sel > 0) {
                int prev_col = g_home_row_sel[g_st.sel];
                g_st.sel--;
                /* Preserve nearest horizontal column when switching between shelves */
                if (g_home_rows[g_st.sel].kind == HROW_GAME_SHELF && row && row->kind == HROW_GAME_SHELF) {
                    int maxc = g_home_rows[g_st.sel].count - 1;
                    g_home_row_sel[g_st.sel] = (prev_col <= maxc) ? prev_col : maxc;
                }
            } else {
                g_st.focus_zone = 0;
            }
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_DOWN)) {
            if (g_st.sel + 1 < g_home_row_cnt) {
                int prev_col = g_home_row_sel[g_st.sel];
                int from_hero = (g_st.sel == 0);
                g_st.sel++;
                if (from_hero) {
                    /* Requirement #2: DOWN from Play OR Details -> first game of first shelf! */
                    g_home_row_sel[g_st.sel] = 0;
                } else if (g_home_rows[g_st.sel].kind == HROW_GAME_SHELF && row && row->kind == HROW_GAME_SHELF) {
                    int maxc = g_home_rows[g_st.sel].count - 1;
                    g_home_row_sel[g_st.sel] = (prev_col <= maxc) ? prev_col : maxc;
                }
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
        } else if (input_repeat(FROG_BTN_LEFT) && row) {
            if (g_home_row_sel[g_st.sel] > 0) {
                g_home_row_sel[g_st.sel]--;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
        } else if (input_repeat(FROG_BTN_RIGHT) && row) {
            if (g_home_row_sel[g_st.sel] + 1 < row->count) {
                g_home_row_sel[g_st.sel]++;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
        } else if (input_was_pressed(FROG_BTN_Y) && row) {
            int col = g_home_row_sel[g_st.sel];
            if ((row->kind == HROW_HERO || row->kind == HROW_SPOTLIGHT) && row->spotlight_gi >= 0) {
                act_open_details_tab(row->spotlight_gi, 0);
            } else if (row->kind == HROW_GAME_SHELF && col >= 0 && col < row->count) {
                act_open_details_tab(row->items[col], 0);
            }
        } else if (btn_confirm_pressed() && row) {
            act_activate_home_item(g_st.sel, g_home_row_sel[g_st.sel]);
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
        /* Shoulder L2 quick jump to A-Z Letter Picker (R2 opens Random Discover Series!) */
        if (input_was_pressed(FROG_BTN_L2)) {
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
        int ser_idx = find_series_for_game(g_st.param);
        if (btn_back_pressed()) {
            g_details_scroll_px = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            nav_pop();
            return;
        }
        /* L1/R1 always jump cleanly between the 6 Details tabs:
         * 0=Sobre, 1=História, 2=Galeria, 3=Opiniões, 4=Relacionados, 5=Mais */
        if (input_was_pressed(FROG_BTN_L1) && g_st.sub_tab > 0) {
            g_st.sub_tab--; g_st.scroll = 0; g_details_scroll_px = 0;
            if (g_st.sub_tab == 1 || g_st.sub_tab == 2 || g_st.sub_tab == 3) g_st.focus_zone = 3;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
        }
        if (input_was_pressed(FROG_BTN_R1) && g_st.sub_tab < 5) {
            g_st.sub_tab++; g_st.scroll = 0; g_details_scroll_px = 0;
            if (g_st.sub_tab == 1 || g_st.sub_tab == 2 || g_st.sub_tab == 3) g_st.focus_zone = 3;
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
                    g_home_dirty = 1;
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
                /* Immediate smooth vertical scrolling in Sobre, História & Opiniões! */
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_details_scroll_px > 0) {
                        g_details_scroll_px -= 38;
                        if (g_details_scroll_px < 0) g_details_scroll_px = 0;
                    } else {
                        g_st.focus_zone = 2;
                    }
                } else if (input_repeat(FROG_BTN_DOWN)) {
                    if (g_details_scroll_px < g_details_max_px) {
                        g_details_scroll_px += 38;
                        if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
                    }
                } else if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) {
                    g_st.sub_tab--; g_st.scroll = 0; g_details_scroll_px = 0;
                } else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 5) {
                    g_st.sub_tab++; g_st.scroll = 0; g_details_scroll_px = 0;
                } else if (btn_confirm_pressed() && g_st.sub_tab == 1 && cg && cg->gallery_count > 0) {
                    open_gallery_lightbox(g_st.param, 0);
                }
            } else if (g_st.sub_tab == 2) {
                /* Galeria: 2x2 screenshot grid + Confirm opens Full-Screen Lightbox! */
                int gcnt = cg ? (int)cg->gallery_count : 0;
                if (gcnt > 4) gcnt = 4;
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_st.scroll >= 2) g_st.scroll -= 2;
                    else g_st.focus_zone = 2;
                } else if (input_repeat(FROG_BTN_DOWN) && g_st.scroll + 2 < gcnt) {
                    g_st.scroll += 2;
                } else if (input_repeat(FROG_BTN_LEFT) && (g_st.scroll % 2) == 1) {
                    g_st.scroll--;
                } else if (input_repeat(FROG_BTN_RIGHT) && (g_st.scroll % 2) == 0 && g_st.scroll + 1 < gcnt) {
                    g_st.scroll++;
                } else if (btn_confirm_pressed() && gcnt > 0) {
                    open_gallery_lightbox(g_st.param, g_st.scroll);
                }
            } else if (g_st.sub_tab == 4) {
                /* Relacionados: optional "Discover <Series>" row 0 + related games */
                int rcnt = 0, rel_idx[12];
                if (cg) {
                    for (uint16_t e = 0; e < cg->edge_count && rcnt < 12; e++) {
                        int gi = db_find_by_id(cdb_str(g_cdb.edges[cg->edge_start + e].target_id_str));
                        if (gi >= 0) rel_idx[rcnt++] = gi;
                    }
                }
                int total_rows = rcnt + (ser_idx >= 0 ? 1 : 0);
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_st.scroll > 0) g_st.scroll--;
                    else g_st.focus_zone = 2;
                } else if (input_repeat(FROG_BTN_DOWN) && g_st.scroll + 1 < total_rows) {
                    g_st.scroll++;
                } else if (btn_confirm_pressed() && g_st.scroll < total_rows) {
                    if (ser_idx >= 0 && g_st.scroll == 0) {
                        act_open_series(ser_idx);
                    } else {
                        int r = g_st.scroll - (ser_idx >= 0 ? 1 : 0);
                        if (r >= 0 && r < rcnt) act_open_details_tab(rel_idx[r], 0);
                    }
                }
            } else {
                /* Tab 5: Mais — Personal Status, 5-Star Rating & Edition Switcher */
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
        /* 100% Controller-First Museum (Requirement #1, #10, #11)! */
        if (btn_back_pressed()) {
            if (g_st.focus_zone == 3) { g_st.focus_zone = 1; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
            nav_switch_top_tab(0);
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            return;
        }
        /* L1 / R1 smoothly switch Museum's 4 sections (Exposições | Descubra a série | Linha do tempo | Catálogo) */
        if (input_was_pressed(FROG_BTN_L1) && g_st.sub_tab > 0) {
            g_st.sub_tab--; g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1; g_list_dirty = 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
        }
        if (input_was_pressed(FROG_BTN_R1) && g_st.sub_tab < 3) {
            g_st.sub_tab++; g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1; g_list_dirty = 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
        }
        if (g_st.focus_zone == 2) {
            /* Sub-tab strip focused via D-Pad UP */
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) {
                g_st.sub_tab--; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 3) {
                g_st.sub_tab++; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_was_pressed(FROG_BTN_UP)) {
                g_st.focus_zone = 0;
            } else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) {
                g_st.focus_zone = 1;
            }
            return;
        }

        if (g_st.sub_tab == 0) {
            /* 24 Visual Exhibitions */
            int ecnt = (g_cdb.loaded && g_cdb.hdr.exhibit_count > 0) ? (int)g_cdb.hdr.exhibit_count : g_museum_count;
            if (input_repeat(FROG_BTN_UP)) {
                if (g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else g_st.focus_zone = 2;
            } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < ecnt) {
                g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (btn_confirm_pressed() && g_st.sel < ecnt) {
                act_open_exhibit(g_st.sel);
            }
        } else if (g_st.sub_tab == 1) {
            /* Discover Series (Castlevania, Mario, Zelda, Mega Man, Sonic...) */
            int cols = g_prefs.text_large ? 1 : 2;
            if (input_repeat(FROG_BTN_UP)) {
                if (g_st.sel >= cols) { g_st.sel -= cols; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else g_st.focus_zone = 2;
            } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + cols < g_series_count) {
                g_st.sel += cols; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (cols == 2 && input_was_pressed(FROG_BTN_LEFT) && (g_st.sel % 2) == 1) {
                g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (cols == 2 && input_was_pressed(FROG_BTN_RIGHT) && (g_st.sel % 2) == 0 && g_st.sel + 1 < g_series_count) {
                g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (btn_confirm_pressed() && g_st.sel < g_series_count) {
                act_open_series(g_st.sel);
            }
        } else if (g_st.sub_tab == 2) {
            /* Interactive Visual Vertical Timeline */
            if (g_tl_dirty) build_timeline();
            if (input_was_pressed(FROG_BTN_Y) && g_tl_year_cnt > 0) {
                g_year_picker_sel = g_st.sel < g_tl_year_cnt ? g_st.sel : 0;
                g_year_picker_open = 1;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                return;
            }
            if (input_was_pressed(FROG_BTN_X)) {
                g_tl_plat_filter = (g_tl_plat_filter + 1) % (MAX_PLATFORMS + 1);
                g_tl_dirty = 1; g_st.sel = 0; g_st.scroll = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                return;
            }
            if (input_repeat(FROG_BTN_UP)) {
                if (g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else g_st.focus_zone = 2;
            } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_tl_year_cnt) {
                g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_repeat(FROG_BTN_LEFT) && g_st.sel < g_tl_year_cnt) {
                if (g_tl_row_sel[g_st.sel] > 0) { g_tl_row_sel[g_st.sel]--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            } else if (input_repeat(FROG_BTN_RIGHT) && g_st.sel < g_tl_year_cnt) {
                if (g_tl_row_sel[g_st.sel] + 1 < g_tl_years[g_st.sel].count) { g_tl_row_sel[g_st.sel]++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            } else if (btn_confirm_pressed() && g_st.sel < g_tl_year_cnt) {
                int gi = g_tl_years[g_st.sel].games[g_tl_row_sel[g_st.sel]];
                act_open_details_tab(gi, 0);
            }
        } else {
            /* Honest Catalog Explorer */
            if (g_list_dirty) rebuild_catalog_explorer_list();
            if (input_was_pressed(FROG_BTN_Y)) {
                g_st.focus_zone = (g_st.focus_zone == 3) ? 1 : 3;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return;
            }
            if (g_st.focus_zone == 3) {
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_cat_bucket > 0) { g_cat_bucket--; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else g_st.focus_zone = 2;
                } else if (input_repeat(FROG_BTN_DOWN) && g_cat_bucket < 7) {
                    g_cat_bucket++; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                } else if (input_was_pressed(FROG_BTN_RIGHT) || btn_confirm_pressed()) {
                    g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
            } else {
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_st.sel > 0) g_st.sel--;
                    else g_st.focus_zone = 2;
                } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_list_count) {
                    g_st.sel++;
                } else if (input_was_pressed(FROG_BTN_LEFT)) {
                    g_st.focus_zone = 3;
                } else if (btn_confirm_pressed() && g_st.sel < g_list_count) {
                    act_open_details_tab(g_list_idx[g_st.sel], 0);
                }
            }
        }
    } else if (g_st.screen == SCR_ARTICLE) {
        /* Rich Scrollable Exhibition View — seamless controller flow to cited games & back! */
        const CdbExhibit *ex = (g_cdb.loaded && g_st.param >= 0 && g_st.param < (int)g_cdb.hdr.exhibit_count)
                             ? &g_cdb.exhibits[g_st.param] : NULL;
        int gcnt = ex ? (int)ex->game_count : 0;
        if (btn_back_pressed()) {
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            nav_pop();
            return;
        }
        if (input_was_pressed(FROG_BTN_Y) && gcnt > 0) {
            g_st.focus_zone = 2;
            g_article_scroll_px = g_article_max_px;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            return;
        }
        if (g_st.focus_zone == 1) {
            if (input_repeat(FROG_BTN_DOWN)) {
                if (g_article_scroll_px < g_article_max_px) {
                    g_article_scroll_px += 42;
                    if (g_article_scroll_px > g_article_max_px) g_article_scroll_px = g_article_max_px;
                } else if (gcnt > 0) {
                    g_st.focus_zone = 2;
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
            } else if (input_repeat(FROG_BTN_UP) && g_article_scroll_px > 0) {
                g_article_scroll_px -= 42;
                if (g_article_scroll_px < 0) g_article_scroll_px = 0;
            } else if (btn_confirm_pressed() && gcnt > 0) {
                g_st.focus_zone = 2;
                g_article_scroll_px = g_article_max_px;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
        } else {
            /* Zone 2: Cited Games visual cover cards */
            if (input_repeat(FROG_BTN_UP)) {
                if (g_article_game_sel >= 2) g_article_game_sel -= 2;
                else g_st.focus_zone = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_repeat(FROG_BTN_DOWN) && g_article_game_sel + 2 < gcnt) {
                g_article_game_sel += 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_was_pressed(FROG_BTN_LEFT) && (g_article_game_sel % 2) == 1) {
                g_article_game_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_was_pressed(FROG_BTN_RIGHT) && (g_article_game_sel % 2) == 0 && g_article_game_sel + 1 < gcnt) {
                g_article_game_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (btn_confirm_pressed() && ex && g_article_game_sel < gcnt) {
                int gi = db_find_by_id(cdb_str(g_cdb.exgames[ex->game_start + g_article_game_sel]));
                if (gi >= 0) act_open_details_tab(gi, 0);
            }
        }
    } else if (g_st.screen == SCR_SERIES_DETAIL) {
        /* Atmospheric "Discover <Series>" Showcase (Castlevania, Mario, Zelda, Mega Man...) */
        if (btn_back_pressed()) { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
        if (g_st.param < 0 || g_st.param >= g_series_count) return;
        const SeriesBucket *sb = &g_series_list[g_st.param];
        int cols = g_prefs.text_large ? 2 : 3;
        if (input_repeat(FROG_BTN_UP) && g_st.sel >= cols) { g_st.sel -= cols; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + cols < sb->count) { g_st.sel += cols; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_LEFT) && g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_st.sel + 1 < sb->count) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < sb->count) { attempt_launch_game(sb->games[g_st.sel]); }
        else if (btn_confirm_pressed() && g_st.sel < sb->count) { act_open_details_tab(sb->games[g_st.sel], 0); }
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
                case 3: g_prefs.language = (g_prefs.language == LANG_PT) ? LANG_EN : LANG_PT; g_list_dirty = 1; g_home_dirty = 1; break;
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
    g_lightbox_open = 0;
    g_year_picker_open = 0;
    g_error_modal = 0;
    g_details_scroll_px = 0;
    g_home_scroll_y = 0;
    g_home_session_seed = (int)(time(NULL) % 10000);
    memset(g_home_row_sel, 0, sizeof(g_home_row_sel));
    memset(g_tl_row_sel, 0, sizeof(g_tl_row_sel));
    build_series_catalog();
    build_home_feed();
    build_timeline();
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

    if (g_st.screen != SCR_DETAILS && g_st.screen != SCR_SERIES_DETAIL) render_top_bar(P);

    switch (g_st.screen) {
        case SCR_HOME:          render_home(P); break;
        case SCR_LIBRARY:       render_library(P); break;
        case SCR_CONSOLE:       render_console_browser(P); break;
        case SCR_COLLECTION:    render_collection(P); break;
        case SCR_DETAILS:       render_details(P); break;
        case SCR_MUSEUM:        render_museum(P); break;
        case SCR_ARTICLE:       render_article(P); break;
        case SCR_SEARCH:        render_search(P); break;
        case SCR_SETTINGS:      render_settings(P); break;
        case SCR_SERIES_DETAIL: render_series_detail(P); break;
    }

    if (g_letter_picker_open) render_letter_picker(P);
    if (g_year_picker_open)   render_year_picker(P);
    if (g_surprise_open)      render_surprise_modal(P);
    if (g_switcher_open)      render_switcher_modal(P);
    if (g_error_modal)        render_error_modal(P);
    if (g_lightbox_open)      render_lightbox(P);

    if (g_toast_frames > 0) {
        g_toast_frames--;
        int tw = typo_measure(TYPE_ACTION, g_toast_msg) + 28;
        if (tw > C_W - 40) tw = C_W - 40;
        int tx = (C_W - tw) / 2, ty = C_H - 72;
        fill_rounded(g_fb, tx, ty, tw, 30, 8, P->text, 255);
        draw_role_text(g_fb, tx + 14, ty + 6, tw - 28, g_toast_msg, P->canvas, TYPE_ACTION);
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
                g_year_picker_open = 0;
                g_surprise_open = 0;
                g_switcher_open = 0;
                g_error_modal = 0;
                g_lightbox_open = 0;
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
                act_activate_home_item(0, 0);
                return 1;
            case HIT_HOME_HERO_DETAIL:
                act_activate_home_item(0, 1);
                return 1;
            case HIT_HOME_SPOT_PLAY:
                attempt_launch_game(h->a);
                return 1;
            case HIT_HOME_SPOT_STORY:
                act_open_details_tab(h->a, 1);
                return 1;
            case HIT_HOME_SHELF_ITEM:
                act_activate_home_item(h->a, h->b);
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
                g_details_scroll_px = 0;
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
                nav_pop();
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
                    g_home_dirty = 1;
                    db_save_user_status();
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    show_toast(g->favorite ? T(STR_REMOVE_FAVORITE) : T(STR_ADD_FAVORITE));
                }
                return 1;
            case HIT_DET_TAB:
                g_st.sub_tab = h->a;
                g_st.focus_zone = (h->a == 1 || h->a == 2 || h->a == 3) ? 3 : 2;
                g_st.scroll = 0;
                g_details_scroll_px = 0;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_DET_SERIES:
                act_open_series(h->a);
                return 1;
            case HIT_DET_GALLERY_IMG:
                open_gallery_lightbox(g_st.param, h->a);
                return 1;
            case HIT_LIGHTBOX_NAV: {
                const CdbGame *cg = (g_lightbox_gi >= 0 && g_lightbox_gi < g_game_count)
                                  ? cdb_find_game(g_games[g_lightbox_gi].id) : NULL;
                int gcnt = cg ? (int)cg->gallery_count : 0;
                if (gcnt > 1) {
                    g_lightbox_idx = (g_lightbox_idx + h->a + gcnt) % gcnt;
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            }
            case HIT_MUSEUM_SUBTAB:
                g_st.sub_tab = h->a;
                g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1; g_list_dirty = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_MUSEUM_ROW:
                g_st.focus_zone = 1; g_st.sel = h->a;
                act_open_exhibit(h->a);
                return 1;
            case HIT_SERIES_CARD:
                g_st.focus_zone = 1; g_st.sel = h->a;
                act_open_series(h->a);
                return 1;
            case HIT_SERIES_GAME:
                g_st.sel = h->b;
                act_open_details_tab(h->a, 0);
                return 1;
            case HIT_TL_YEAR_BTN:
                g_year_picker_sel = g_st.sel < g_tl_year_cnt ? g_st.sel : 0;
                g_year_picker_open = 1;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                return 1;
            case HIT_TL_PLAT_BTN:
                g_tl_plat_filter = (g_tl_plat_filter + 1) % (MAX_PLATFORMS + 1);
                g_tl_dirty = 1; g_st.sel = 0; g_st.scroll = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                return 1;
            case HIT_TL_GAME:
                g_st.sel = h->a;
                g_tl_row_sel[h->a] = h->b;
                if (h->a < g_tl_year_cnt && h->b < g_tl_years[h->a].count)
                    act_open_details_tab(g_tl_years[h->a].games[h->b], 0);
                return 1;
            case HIT_CAT_SLICE:
                g_cat_bucket = h->a;
                g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_CAT_GAME:
                g_st.sel = h->a;
                if (h->a < g_list_count) act_open_details_tab(g_list_idx[h->a], 0);
                return 1;
            case HIT_YEAR_CELL:
                g_st.sel = h->a; g_st.scroll = h->a;
                g_st.focus_zone = 1; g_year_picker_open = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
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
            case HIT_ARTICLE_GAME:
                act_open_details_tab(h->a, 0);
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
                    case 3: g_prefs.language = (g_prefs.language == LANG_PT) ? LANG_EN : LANG_PT; g_list_dirty = 1; g_home_dirty = 1; break;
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
            case HIT_RANDOM_SERIES: {
                int target_si = h->a;
                if (target_si < 0 || target_si >= g_series_count) target_si = g_random_series_idx;
                g_random_series_idx = pick_random_series(target_si);
                if (g_st.screen == SCR_SERIES_DETAIL) {
                    g_st.param = target_si;
                    g_st.sel = 0;
                    g_st.scroll = 0;
                    g_input_lock_frames = 3;
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                } else {
                    act_open_series(target_si);
                }
                return 1;
            }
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
int curator_qa_screen(void) { return (int)g_st.screen; }
int curator_qa_sel(void) { return g_st.sel; }
int curator_qa_subtab(void) { return g_st.sub_tab; }
int curator_qa_focus_zone(void) { return g_st.focus_zone; }
int curator_qa_series_count(void) { return g_series_count; }
int curator_qa_random_series_idx(void) { return g_random_series_idx; }
int curator_qa_find_game(const char *id) { return db_find_by_id(id); }
void curator_qa_open_lightbox(int gi, int idx) { open_gallery_lightbox(gi, idx); }
void curator_qa_open_series(int si) { act_open_series(si); }
void curator_qa_set_home_row(int row) { if (row >= 0 && row < g_home_row_cnt) { g_st.sel = row; home_ensure_row_visible(row); } }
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
