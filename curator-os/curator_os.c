/*
 * curator_os.c — Curator OS v5.0: On-Demand Indexed Gaming Library & Full-Library Museum
 *
 * Key v5.0 Architecture Highlights:
 *   - Compact CDB3 resident index (~0.75 MiB for 6,125+ games across 9 consoles + ports — ZERO MAX_GAMES cap!)
 *   - On-demand lazy game dossiers & exhibition bodies via fseeko/fread into a 0.50 MiB byte-budgeted LRU
 *   - Non-blocking budgeted .r565 resource manager (ZERO file I/O or image decode inside render_*()!)
 *   - Cached virtualized typed-block layout engine (ZERO 1,023B truncation, ZERO per-frame full-article measure!)
 *   - Full-Library 4-Mode Museum (Acervo 100% of library | Dynamic Timeline + Undated | Percursos 80+ Series | Exposições)
 *   - Consoles Classics Menu (fast Classics filter + curated Essentials for ALL 9 consoles incl. NES, 32X & NGPC!)
 *   - All 5 navigation bugs resolved (Home->Exhibit->Back, History->Search->Back anchor, unified Fav, LargeText reflow, offline fallback)
 *   - Real instrumented memory reporting + OS RSS telemetry (< 10 MiB total frontend budget!)
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/time.h>
#if defined(__APPLE__)
#include <mach/mach.h>
#endif

#include "libretro.h"
#include "font.h"
#include "input.h"
#include "backlight.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

#include "curator_tokens.h"
#include "curator_i18n.h"
#include "curator_audio.h"
#include "curator_draw.h"
#include "curator_cdb3.h"
#include "ra.h"
#include "curator_res.h"
#include "curator_model.h"
#include "curator_emu.h"
#include "curator_search.h"
#include "curator_layout.h"
#include "curator_series.h"
#include "curator_log.h"
#include "curator_ipc.h"

#define SAMPLE_RATE   44100
#define NAV_STACK_MAX 16

/* ---- Libretro callbacks ---- */
static retro_environment_t        env_cb         = NULL;
static retro_video_refresh_t      video_cb       = NULL;
static retro_audio_sample_t       audio_cb       = NULL;
static retro_audio_sample_batch_t audio_batch_cb = NULL;
static retro_input_poll_t         input_poll_cb  = NULL;
static retro_input_state_t        input_state_cb = NULL;

static uint16_t g_fb[C_W * C_H]; /* 640x480 RGB565 = 614,400 B (0.586 MiB) */
#include "curator_hw_power.h"
#ifdef __linux__
static CuratorFbShm *g_fb_shm = NULL;
static int           g_fb_shm_fd = -1;
#endif
static int  g_usb_modal_open = 0;
static int  g_emu_modal_open = 0;
static int  g_emu_modal_sel = 0;
static int  g_emu_modal_scroll = 0;
static EmuSaveInfo g_det_save_info;
static int  g_pending_mtp_launch = 0;
static char g_usb_state[24] = "off"; /* "off" | "waiting" | "ready" | "connected" | "error" */
static uint32_t g_usb_poll_tick = 0;

static void usb_fb_shm_init(void) {
#ifdef __linux__
    if (g_fb_shm) return;
    int fd = open(CURATOR_FB_SHM_PATH, O_RDWR | O_CREAT, 0666);
    if (fd < 0) return;
    if (ftruncate(fd, (off_t)sizeof(CuratorFbShm)) != 0) { close(fd); return; }
    void *p = mmap(NULL, sizeof(CuratorFbShm), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) { close(fd); return; }
    g_fb_shm = (CuratorFbShm *)p;
    g_fb_shm_fd = fd;
    g_fb_shm->magic  = CURATOR_FB_MAGIC;
    g_fb_shm->width  = C_W;
    g_fb_shm->height = C_H;
    g_fb_shm->active = 1;
    __sync_synchronize();
#endif
}

static void usb_fb_shm_deinit(void) {
#ifdef __linux__
    if (g_fb_shm) {
        g_fb_shm->active = 0;
        __sync_synchronize();
        munmap(g_fb_shm, sizeof(CuratorFbShm));
        g_fb_shm = NULL;
    }
    if (g_fb_shm_fd >= 0) { close(g_fb_shm_fd); g_fb_shm_fd = -1; }
#endif
}

static void usb_fb_shm_publish(void) {
#ifdef __linux__
    /* Only mirror while the USB bridge is running: skips a 600 KiB copy per drawn frame and leaves
     * the tmpfs pages untouched (not resident) when USB Live is off. */
    if (!g_fb_shm || strcmp(g_usb_state, "off") == 0) return;
    memcpy(g_fb_shm->pixels, g_fb, sizeof(g_fb));
    __sync_synchronize();
    g_fb_shm->seq++;
#endif
}

static int usb_refresh_state(void) {
#ifdef __linux__
    char buf[24] = "off";
    FILE *f = fopen(CURATOR_USB_STATE_PATH, "r");
    if (f) {
        if (fgets(buf, sizeof(buf), f)) {
            char *nl = strpbrk(buf, "\r\n ");
            if (nl) *nl = '\0';
        }
        fclose(f);
    }
    if (strcmp(buf, g_usb_state) != 0) {
        snprintf(g_usb_state, sizeof(g_usb_state), "%s", buf);
        return 1;
    }
#endif
    return 0;
}

static void usb_live_set_enabled(int enable) {
    char flagp[512];
    snprintf(flagp, sizeof(flagp), "%s/frogui/curator/usb_live_boot", SD_ROOT);
    if (enable) {
        FILE *f = fopen(flagp, "w");
        if (f) { fputs("1\n", f); fclose(f); }
#ifdef __linux__
        snprintf(g_usb_state, sizeof(g_usb_state), "waiting");
        (void)!system("/bin/sh /mnt/sdcard/cubegm/usb_live_bridge.sh start >/dev/null 2>&1 &");
#else
        snprintf(g_usb_state, sizeof(g_usb_state), "ready");
#endif
    } else {
        unlink(flagp);
#ifdef __linux__
        (void)!system("/bin/sh /mnt/sdcard/cubegm/usb_live_bridge.sh stop >/dev/null 2>&1 &");
#endif
        snprintf(g_usb_state, sizeof(g_usb_state), "off");
    }
}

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
    SCR_SERIES_DETAIL,
    SCR_VOICES,
    SCR_ENTITIES,
    SCR_ENTITY_DETAIL,
    SCR_RADAR,
    SCR_BRAZIL_SHELF,
    SCR_FM_SESSION,
    SCR_LOCADORA,
    SCR_WORLD
} ScreenId;

static int g_input_lock_frames = 0;

/* Identity-Anchored Navigation State (Requirement #15!) */
typedef struct {
    ScreenId screen;
    int      nav_tab;       /* 0=Home, 1=Library, 2=Museum, 3=Settings */
    int      param;         /* platform idx, collection idx, game idx, exhibit idx, or series idx */
    int      focus_zone;
    int      museum_wing;
    int      sel;
    int      scroll;
    int      sub_tab;
    int      filter_mode;   /* Console filter: 0=All, 1=Classics, 2=PT-BR, 3=Fav, 4=Unplayed, 5=2P */
    int      sort_mode;     /* Console sort: 0=Title, 1=Year, 2=Playtime */
    int      anchor_game;   /* Stable game index for focus restoration across sort/lang/reflow */
    uint16_t anchor_block_id;
    uint16_t anchor_line_off;
    int      saved_scroll_px;
    int      oracle_return; /* anchor + 1 on the frame under a Co-Pilot dossier */
} NavState;

static NavState g_st;
static NavState g_stack[NAV_STACK_MAX];
static int      g_stack_top = 0;

/* Dynamic working index list + smart search relevance scores (ZERO fixed MAX_GAMES cap!) */
static int     *g_list_idx      = NULL;
static int     *g_search_scores = NULL;
static uint8_t *g_search_rel    = NULL;
static int      g_list_cap      = 0;
static int      g_list_count    = 0;
static int      g_list_dirty    = 1;

static void ensure_list_capacity(int need) {
    if (need <= g_list_cap) return;
    int ncap = need < 64 ? 64 : need;
    int *nl = (int *)realloc(g_list_idx, (size_t)ncap * sizeof(int));
    int *ns = (int *)realloc(g_search_scores, (size_t)ncap * sizeof(int));
    uint8_t *nr = (uint8_t *)realloc(g_search_rel, (size_t)ncap);
    if (nl) g_list_idx = nl;
    if (ns) g_search_scores = ns;
    if (nr) g_search_rel = nr;
    if (nl && ns && nr) g_list_cap = ncap;
}

/* Overlays */
static int      g_letter_picker_open = 0;
static int      g_letter_picker_sel  = 0;
static int      g_letter_present[27];
static int      g_surprise_open      = 0;
static int      g_surprise_game_idx  = -1;
static int      g_surprise_btn       = 0;
static unsigned g_rng_state          = 0x9E3779B9u;
static int      g_switcher_open      = 0;
static int      g_switcher_sel       = 0;
static int      g_switcher_games[6];
static int      g_switcher_cnt       = 0;

/* Scrollable Details viewport + anchor restoration flag */
static int g_details_scroll_px      = 0;
static int g_details_max_px         = 0;
static int g_restore_anchor_pending = 0;

static int  g_search_kbd_focus = 1;
static int  g_search_kbd_r = 0, g_search_kbd_c = 0;
static char g_search_query[64] = "";

static char g_toast_msg[128] = "";
static int  g_toast_frames   = 0;

/* Big-list Turbo Scroll + Floating Giant Letter Overlay (Acervo, Console Browser, Percursos, Coleções) */
static int  g_turbo_hold_frames    = 0;
static int  g_turbo_dir            = 0; /* -1=up, +1=down */
static int  g_turbo_overlay_frames = 0;
static char g_turbo_letter[4]      = "";
static int  g_turbo_pos            = 0;
static int  g_turbo_tot            = 0;

static char game_sort_letter(int gi) {
    if (gi < 0 || gi >= gm_count()) return '#';
    char c = (char)toupper((unsigned char)gm_sort(gi)[0]);
    return (c >= 'A' && c <= 'Z') ? c : '#';
}

/* Accelerating vertical movement for large game lists (> 24 items).
 * Short press: 1 row. Held > 0.6s: 4 rows/tick + floating letter. Held > 1.2s: jump by letter! */
static int biglist_turbo_step(int dir, int step_row, int is_az_sorted) {
    if (g_list_count <= 0) return 0;
    int delta = step_row;
    int turbo_lvl = 0;
    if (g_list_count > 24 && g_turbo_hold_frames >= 70) {
        turbo_lvl = 2;
    } else if (g_list_count > 24 && g_turbo_hold_frames >= 30) {
        turbo_lvl = 1;
        delta = step_row * 4;
    }

    int old_sel = g_st.sel;
    if (turbo_lvl == 2 && is_az_sorted) {
        char cur_ch = game_sort_letter(g_list_idx[g_st.sel]);
        int target = g_st.sel + dir * step_row;
        while (target >= 0 && target < g_list_count) {
            if (game_sort_letter(g_list_idx[target]) != cur_ch) break;
            target += dir * step_row;
        }
        if (target < 0) target = 0;
        if (target >= g_list_count) target = g_list_count - 1;
        /* If jumping backwards, land on the first item of that letter bucket */
        if (dir < 0 && target > 0) {
            char lc = game_sort_letter(g_list_idx[target]);
            while (target > 0 && game_sort_letter(g_list_idx[target - 1]) == lc) target--;
        }
        g_st.sel = target;
    } else {
        int next = g_st.sel + dir * (turbo_lvl == 2 ? step_row * 10 : delta);
        if (next < 0) next = 0;
        if (next >= g_list_count) next = g_list_count - 1;
        g_st.sel = next;
    }

    if (turbo_lvl > 0 && g_st.sel < g_list_count) {
        char lc = game_sort_letter(g_list_idx[g_st.sel]);
        g_turbo_letter[0] = lc;
        g_turbo_letter[1] = '\0';
        g_turbo_pos = g_st.sel + 1;
        g_turbo_tot = g_list_count;
        g_turbo_overlay_frames = 24;
    }
    return (g_st.sel != old_sel);
}

static void render_turbo_letter_overlay(const CuratorPalette *P) {
    if (g_turbo_overlay_frames <= 0 || !g_turbo_letter[0]) return;
    g_turbo_overlay_frames--;
    int bw = 112, bh = 86;
    int bx = (C_W - bw) / 2, by = (C_H - bh) / 2;
    fill_rounded(g_fb, bx - 2, by - 2, bw + 4, bh + 4, 16, P->accent, 210);
    fill_rounded(g_fb, bx, by, bw, bh, 14, P->surface, 242);
    int lw = typo_measure(TYPE_HERO_TITLE, g_turbo_letter);
    draw_role_text(g_fb, bx + (bw - lw) / 2, by + 12, bw - 12, g_turbo_letter, P->accent, TYPE_HERO_TITLE);
    char cnt[24];
    snprintf(cnt, sizeof(cnt), "%d / %d", g_turbo_pos, g_turbo_tot);
    int cw = typo_measure(TYPE_BADGE, cnt);
    draw_role_text(g_fb, bx + (bw - cw) / 2, by + 56, bw - 12, cnt, P->text2, TYPE_BADGE);
}

static int  g_error_modal    = 0;
static int  g_error_game_idx = -1;
static int  g_force_storage_err = 0;

static void show_toast(const char *msg) {
    if (!msg) return;
    strncpy(g_toast_msg, msg, sizeof(g_toast_msg) - 1);
    g_toast_msg[sizeof(g_toast_msg) - 1] = '\0';
    g_toast_frames = 120;
}

static void nav_push(ScreenId next_scr, int param) {
    /* Capture exact reading anchor before leaving Details/History! (Bug Fix #2: História -> Busca -> Voltar!) */
    if (g_st.screen == SCR_DETAILS) {
        g_st.saved_scroll_px = g_details_scroll_px;
        if (g_st.sub_tab == 1) {
            layout_capture_anchor(g_details_scroll_px, &g_st.anchor_block_id, &g_st.anchor_line_off);
        }
    }
    if (g_stack_top < NAV_STACK_MAX) g_stack[g_stack_top++] = g_st;
    g_st.oracle_return = 0;
    g_st.screen = next_scr;
    g_st.param  = param;
    g_st.focus_zone = 1;
    g_st.sel    = 0;
    g_st.scroll = 0;
    g_st.sub_tab = 0;
    g_st.anchor_block_id = 0;
    g_st.anchor_line_off = 0;
    g_st.saved_scroll_px = 0;
    g_details_scroll_px = 0;
    g_list_dirty = 1;
    g_input_lock_frames = 3;
}

static void rebuild_virtual_shelf_list(void);
static void article_save_reading_progress(int save_disk);
static void close_sound_museum(void);

static void restore_copilot(void);
static void nav_pop(void) {
    g_input_lock_frames = 3;
    /* Leaving a game/article releases large Hero & Lightbox buffers immediately (Requirement #10!) */
    if (g_st.screen == SCR_DETAILS) res_release_large_slots();
    if (g_st.screen == SCR_ARTICLE) {
        article_save_reading_progress(1);
        c3_exhibit_body_clear();
    }
    if (g_stack_top > 0) {
        g_st = g_stack[--g_stack_top]; /* Restores exact nav_tab too -> fixes Home->Exhibit->Back! */
        if (g_st.oracle_return) restore_copilot();
        g_details_scroll_px = g_st.saved_scroll_px;
        if (g_st.screen == SCR_DETAILS && g_st.sub_tab == 1 && g_st.anchor_block_id > 0)
            g_restore_anchor_pending = 1;
        g_list_dirty = 1;
    } else if (g_st.screen != SCR_HOME) {
        g_st.screen = SCR_HOME;
        g_st.nav_tab = 0;
        g_st.focus_zone = 1;
        g_st.sel = 0;
        g_st.scroll = 0;
    }
}

static void cw_close(void);
static void nav_switch_top_tab(int tab) {
    cw_close();
    if (g_st.screen == SCR_ARTICLE) article_save_reading_progress(1);
    close_sound_museum();
    res_release_large_slots();
    c3_exhibit_body_clear();
    g_stack_top = 0;
    g_st.oracle_return = 0;
    g_st.nav_tab = tab;
    g_st.focus_zone = 1;
    g_st.sel = 0;
    g_st.scroll = 0;
    g_st.sub_tab = 0;
    g_st.museum_wing = 0;
    g_st.filter_mode = 0;
    g_st.sort_mode = 0;
    g_list_dirty = 1;
    g_input_lock_frames = 3;
    if      (tab == 0) g_st.screen = SCR_HOME;
    else if (tab == 1) g_st.screen = SCR_LIBRARY;
    else if (tab == 2) g_st.screen = SCR_MUSEUM;
    else               g_st.screen = SCR_SETTINGS;
}

/* ---- Semantic Controller Helpers ---- */
static bool btn_confirm_pressed(void) { return input_was_pressed(g_prefs.swap_ab ? FROG_BTN_B : FROG_BTN_A); }
static bool btn_back_pressed(void)    { return input_was_pressed(g_prefs.swap_ab ? FROG_BTN_A : FROG_BTN_B); }
static const char *glyph_confirm(void) { return g_prefs.swap_ab ? "B" : "A"; }
static const char *glyph_back(void)    { return g_prefs.swap_ab ? "A" : "B"; }

/* ---- Sorting & List Building (Dynamic — ZERO MAX_GAMES cap!) ---- */
static int g_sort_cmp_mode = 0;
static int cmp_game_idx(const void *a, const void *b) {
    int ia = *(const int *)a, ib = *(const int *)b;
    if (g_sort_cmp_mode == 4 && g_search_scores) {
        /* Smart Relevance Search: score descending (played + franchise + exact match + prestige) */
        int sa = (ia >= 0 && ia < g_list_cap) ? g_search_scores[ia] : 0;
        int sb = (ib >= 0 && ib < g_list_cap) ? g_search_scores[ib] : 0;
        if (sa != sb) return sb - sa;
    } else if (g_sort_cmp_mode == 3) {
        /* Classics First: Masterpieces -> Classics -> Gems -> A-Z (ALL games stay below!) */
        int ta = gm_is_masterpiece(ia) ? 3 : gm_is_classic(ia) ? 2 : gm_is_gem(ia) ? 1 : 0;
        int tb = gm_is_masterpiece(ib) ? 3 : gm_is_classic(ib) ? 2 : gm_is_gem(ib) ? 1 : 0;
        if (ta != tb) return tb - ta;
    } else if (g_sort_cmp_mode == 1) {
        int ya = gm_year(ia), yb = gm_year(ib);
        if (ya != yb) return (yb - ya);
    } else if (g_sort_cmp_mode == 2) {
        uint32_t pa = gm_playtime(ia), pb = gm_playtime(ib);
        if (pa != pb) return (pb > pa) ? 1 : -1;
    }
    int c = strcasecmp(gm_sort(ia), gm_sort(ib));
    return c ? c : strcasecmp(gm_title(ia), gm_title(ib));
}

static int find_hero_game(void) {
    int n = gm_count();
    int best = -1;
    uint32_t best_rank = 0xFFFFFFFFu;
    for (int i = 0; i < n; i++) {
        uint32_t rr = gm_recent_rank(i);
        if (rr > 0 && rr < best_rank && gm_avail(i) && !gm_hidden(i)) { best_rank = rr; best = i; }
    }
    if (best >= 0) return best;
    for (int i = 0; i < n; i++)
        if (gm_avail(i) && !gm_hidden(i) && gm_fav(i) && gm_has_cover(i)) return i;
    return -1;
}

static void rebuild_current_list(void) {
    if (g_st.screen == SCR_MUSEUM) return; /* Museum Acervo/Percursos manage their own list lazily */
    int n = gm_count();
    ensure_list_capacity(n);
    int prev_gid = (g_st.sel >= 0 && g_st.sel < g_list_count && g_list_idx) ? g_list_idx[g_st.sel] : -1;
    g_list_count = 0;
    if (!g_list_idx || n == 0) { g_list_dirty = 0; return; }

    if (g_st.screen == SCR_CONSOLE) {
        int pidx = g_st.param;
        for (int i = 0; i < n; i++) {
            if (gm_plat_idx(i) != pidx || !gm_avail(i) || gm_hidden(i)) continue;
            /* Filter modes: 0=All, 1=Classics (FAST BEST GAMES!), 2=PT-BR, 3=Fav, 4=Unplayed, 5=2P */
            if (g_st.filter_mode == 1 && !(gm_is_classic(i) || gm_is_masterpiece(i) || gm_is_gem(i))) continue;
            if (g_st.filter_mode == 2 && !gm_has_ptbr(i)) continue;
            if (g_st.filter_mode == 3 && !gm_fav(i)) continue;
            if (g_st.filter_mode == 4 && (gm_playtime(i) > 0 || gm_recent_rank(i) > 0)) continue;
            if (g_st.filter_mode == 5 && !gm_is_2p(i)) continue;
            if (g_st.filter_mode == 6 && !ra_has_verified_set(i)) continue;
            g_list_idx[g_list_count++] = i;
        }
        g_sort_cmp_mode = g_st.sort_mode;
        if (g_list_count > 1) qsort(g_list_idx, (size_t)g_list_count, sizeof(int), cmp_game_idx);
    } else if (g_st.screen == SCR_COLLECTION) {
        if (g_cdb3.loaded && g_st.param >= 0 && (uint32_t)g_st.param < g_cdb3.col_count) {
            const Cdb3CollectionHdr *ch = &g_cdb3.cols[g_st.param];
            for (uint16_t k = 0; k < ch->game_count; k++) {
                int gi = (int)g_cdb3.col_games[ch->game_start + k];
                if (gi < 0 || gi >= n) continue;
                if (g_st.sub_tab == 1 && !gm_avail(gi)) continue;
                if (g_st.sub_tab == 2 &&  gm_avail(gi)) continue;
                g_list_idx[g_list_count++] = gi;
            }
        }
    } else if (g_st.screen == SCR_SEARCH) {
        if (g_csx.loaded && g_search_scores && n <= g_list_cap) {
            /* Ultra-fast O(log T) pre-indexed semantic search + related-games graph (~0.3 ms in RAM!) */
            int cnt = csx_run_search(g_search_query, n, g_search_scores, g_search_rel, g_list_idx);
            if (cnt >= 0) g_list_count = cnt;
            /* If a brand-new substring wasn't in the term table (e.g. mid-word substring), fall back smoothly */
            if (g_list_count == 0 && g_search_query[0]) {
                char fq[64];
                fold_str_ascii(g_search_query, fq, sizeof(fq));
                char *q = fq;
                while (*q == ' ') q++;
                size_t ql = strlen(q);
                while (ql > 0 && q[ql - 1] == ' ') q[--ql] = '\0';
                for (int i = 0; i < n; i++) {
                    if (gm_hidden(i)) continue;
                    int sc = gm_search_score(i, q);
                    if (sc > 0) {
                        g_search_scores[i] = sc;
                        if (g_search_rel) g_search_rel[i] = 0;
                        g_list_idx[g_list_count++] = i;
                    }
                }
            }
        } else {
            char fq[64];
            fold_str_ascii(g_search_query, fq, sizeof(fq));
            char *q = fq;
            while (*q == ' ') q++;
            size_t ql = strlen(q);
            while (ql > 0 && q[ql - 1] == ' ') q[--ql] = '\0';
            if (g_search_scores && n <= g_list_cap) memset(g_search_scores, 0, (size_t)n * sizeof(int));
            if (g_search_rel && n <= g_list_cap) memset(g_search_rel, 0, (size_t)n);
            for (int i = 0; i < n; i++) {
                if (gm_hidden(i)) continue;
                int sc = *q ? gm_search_score(i, q)
                            : ((gm_recent_rank(i) > 0 ? (400 - (int)gm_recent_rank(i) * 10) : 0)
                               + (gm_is_masterpiece(i) ? 200 : gm_is_classic(i) ? 100 : 0) + (gm_avail(i) ? 50 : 0));
                if (sc > 0 || !*q) {
                    if (g_search_scores && i < g_list_cap) g_search_scores[i] = sc + 1;
                    g_list_idx[g_list_count++] = i;
                }
            }
        }
        g_sort_cmp_mode = 4;
        if (g_list_count > 1) qsort(g_list_idx, (size_t)g_list_count, sizeof(int), cmp_game_idx);
    } else if (g_st.screen == SCR_LIBRARY && g_st.sub_tab == 1) {
        for (int i = 0; i < n; i++) if (gm_fav(i)) g_list_idx[g_list_count++] = i;
    } else if (g_st.screen == SCR_LIBRARY && g_st.sub_tab == 3) {
        for (int i = 0; i < n; i++) if (gm_status(i) != USTATUS_NONE) g_list_idx[g_list_count++] = i;
    } else if (g_st.screen == SCR_LIBRARY && g_st.sub_tab == 4) {
        rebuild_virtual_shelf_list();
    } else if (g_st.screen == SCR_LIBRARY && g_st.sub_tab == 5) {
        for (int i = 0; i < n; i++) {
            if (!gm_hidden(i) && ra_has_verified_set(i)) g_list_idx[g_list_count++] = i;
        }
    }

    if (prev_gid >= 0 && g_list_count > 0) {
        int found = -1;
        for (int i = 0; i < g_list_count; i++) if (g_list_idx[i] == prev_gid) { found = i; break; }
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
        char c = (char)toupper((unsigned char)gm_sort(g_list_idx[i])[0]);
        if (c >= 'A' && c <= 'Z') g_letter_present[c - 'A' + 1] = 1;
        else g_letter_present[0] = 1;
    }
}

static void jump_to_letter_bucket(int bucket) {
    for (int i = 0; i < g_list_count; i++) {
        char c = (char)toupper((unsigned char)gm_sort(g_list_idx[i])[0]);
        int b = (c >= 'A' && c <= 'Z') ? (c - 'A' + 1) : 0;
        if (b == bucket) {
            g_st.sel = i;
            int cols = 1;
            if (g_st.screen == SCR_MUSEUM && g_st.sub_tab == 0) cols = g_prefs.text_large ? 2 : 3;
            else if (g_st.screen == SCR_CONSOLE && g_prefs.view_mode == 1 && !g_prefs.text_large) cols = 4;
            int row = i / cols;
            g_st.scroll = (row > 0) ? row : 0;
            g_turbo_letter[0] = (bucket == 0) ? '#' : (char)('A' + bucket - 1);
            g_turbo_letter[1] = '\0';
            g_turbo_pos = i + 1;
            g_turbo_tot = g_list_count;
            g_turbo_overlay_frames = 22;
            return;
        }
    }
}

/* O(1) cached per-platform count (eliminates 49,000+ scans/frame on Library -> Consoles!) */
static int count_platform_games(int plat_idx) {
    if (plat_idx < 0 || plat_idx >= MAX_PLATFORMS) return 0;
    return g_plat_avail_cnt[plat_idx];
}

static void count_collection_avail(int col_idx, int *have, int *tot) {
    *have = 0; *tot = 0;
    if (!g_cdb3.loaded || col_idx < 0 || (uint32_t)col_idx >= g_cdb3.col_count) return;
    const Cdb3CollectionHdr *ch = &g_cdb3.cols[col_idx];
    *tot = (int)ch->game_count;
    for (uint16_t k = 0; k < ch->game_count; k++) {
        int gi = (int)g_cdb3.col_games[ch->game_start + k];
        if (gi >= 0 && gi < gm_count() && gm_avail(gi)) (*have)++;
    }
}

static int count_collection_played(int col_idx) {
    int played = 0;
    if (!g_cdb3.loaded || col_idx < 0 || (uint32_t)col_idx >= g_cdb3.col_count) return 0;
    const Cdb3CollectionHdr *ch = &g_cdb3.cols[col_idx];
    for (uint16_t k = 0; k < ch->game_count; k++) {
        int gi = (int)g_cdb3.col_games[ch->game_start + k];
        if (gi >= 0 && gi < gm_count() && (gm_playtime(gi) > 0 || gm_recent_rank(gi) > 0)) played++;
    }
    return played;
}

static int g_surprise_mode = 0; /* 0=Any, 1=Quick 10 min, 2=Long Session */

static int surprise_matches_len(int gi, int mode) {
    if (mode == 0) return 1;
    const char *gen = gm_genre(gi);
    int is_long = (strcasestr(gen, "RPG") || strcasestr(gen, "Role") ||
                   strcasestr(gen, "Adventure") || strcasestr(gen, "Strategy") ||
                   strcasestr(gen, "Simulation"));
    return (mode == 2) ? is_long : !is_long;
}

static int pick_surprise_gem(int avoid_idx) {
    int n = gm_count();
    if (n <= 0) return -1;
    g_rng_state = g_rng_state * 1664525u + 1013904223u;
    int start = (int)((g_rng_state >> 8) % (unsigned)n);
    for (int pass = 0; pass < 3; pass++) {
        for (int k = 0; k < n; k++) {
            int i = (start + k) % n;
            if (i == avoid_idx || !gm_avail(i) || gm_hidden(i) || !gm_has_cover(i)) continue;
            if (pass < 2 && !surprise_matches_len(i, g_surprise_mode)) continue;
            if (pass == 0 && !(gm_is_classic(i) || gm_is_masterpiece(i) || gm_is_gem(i))) continue;
            return i;
        }
    }
    return start;
}

static void open_switcher_modal(void) {
    g_switcher_cnt = 0;
    int n = gm_count();
    for (uint32_t r = 1; r <= 12 && g_switcher_cnt < 6; r++) {
        for (int i = 0; i < n && g_switcher_cnt < 6; i++) {
            if (gm_avail(i) && gm_recent_rank(i) == r) g_switcher_games[g_switcher_cnt++] = i;
        }
    }
    for (int i = 0; i < n && g_switcher_cnt < 6; i++) {
        if (!gm_avail(i) || !gm_fav(i)) continue;
        int dup = 0;
        for (int k = 0; k < g_switcher_cnt; k++) if (g_switcher_games[k] == i) dup = 1;
        if (!dup) g_switcher_games[g_switcher_cnt++] = i;
    }
    for (int i = 0; i < n && g_switcher_cnt < 6; i++) {
        if (!gm_avail(i) || !gm_is_masterpiece(i)) continue;
        int dup = 0;
        for (int k = 0; k < g_switcher_cnt; k++) if (g_switcher_games[k] == i) dup = 1;
        if (!dup) g_switcher_games[g_switcher_cnt++] = i;
    }
    if (g_switcher_cnt == 0) { show_toast(g_prefs.language == LANG_PT ? "Nenhum jogo recente ainda" : "No recent games yet"); return; }
    g_switcher_sel = 0;
    g_switcher_open = 1;
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

/* ---- Launch Contract (Preserves exact R36HD zhijack.sh + Studio frogui_launch.txt!) ---- */
static void v8_extract_game_hint(int gi, int pt, char *out, size_t cap);
static int  v8_pick_next_for_game(int gi);
static int  v8_get_home_ai_rec(int hero_fallback_gi, int *out_last_gi, int *out_next_gi, char *out_pitch, size_t cap);
#include "curator_discovery_profile.h"
static void cw_accepted_launch(int gi);
static void attempt_launch_game(int gi) {
    if (gi < 0 || gi >= gm_count()) return;
    if (g_force_storage_err || !g_storage_ok) {
        clog_write("ERR", "LAUNCH_BLOCKED id=%s reason=storage_unavailable", gm_id(gi));
        g_error_modal = 1; g_error_game_idx = gi;
        curator_sfx(CSFX_ERROR, g_prefs.ui_sounds);
        return;
    }
    if (!gm_avail(gi)) {
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        nav_push(SCR_DETAILS, gi);
        return;
    }
    const Cdb3Dossier *d = cdb3_get_dossier(gi);
    const char *rom_mnt = gm_active_rom_path(gi, d);
    if (!rom_mnt[0]) {
        clog_write("ERR", "LAUNCH_FAIL id=%s plat=%s reason=empty_rom_path", gm_id(gi), gm_plat_id(gi));
        g_error_modal = 3; g_error_game_idx = gi;
        curator_sfx(CSFX_ERROR, g_prefs.ui_sounds);
        return;
    }
    char fs_rom[512];
    res_resolve_fs_path(rom_mnt, fs_rom, sizeof(fs_rom));
    struct stat st_rom;
    if (access(fs_rom, R_OK) != 0 || stat(fs_rom, &st_rom) != 0) {
        clog_write("ERR", "LAUNCH_FAIL id=%s plat=%s reason=missing_rom path=%s", gm_id(gi), gm_plat_id(gi), rom_mnt);
        g_error_modal = 3; g_error_game_idx = gi;
        curator_sfx(CSFX_ERROR, g_prefs.ui_sounds);
        return;
    }

    const PlatformInfo *pi = db_platform_info_idx((uint8_t)gm_plat_idx(gi));
    const char *eff_core_so = emu_resolve_core_so(gi);
    int is_port = (strcmp(pi->id, "ports") == 0 || !eff_core_so[0]);
    char core_mnt[256] = {0}, fs_core[512] = {0};
    struct stat st_core;
    memset(&st_core, 0, sizeof(st_core));
    if (!is_port) {
        snprintf(core_mnt, sizeof(core_mnt), "/mnt/sdcard/cubegm/cores/%s", eff_core_so);
        snprintf(fs_core, sizeof(fs_core), "%s/cubegm/cores/%s", SD_ROOT, eff_core_so);
        if (access(fs_core, R_OK) != 0 || stat(fs_core, &st_core) != 0) {
            clog_write("ERR", "LAUNCH_FAIL id=%s plat=%s reason=missing_core core=%s", gm_id(gi), pi->id, core_mnt);
            g_error_modal = 4; g_error_game_idx = gi;
            curator_sfx(CSFX_ERROR, g_prefs.ui_sounds);
            return;
        }
        /* Sync Curator OS video filter, sharpness, aspect, RPG turbo, rewind, autosave & PT-BR menu to picoarch! */
        emu_sync_before_launch(gi, rom_mnt);
    }

    rec_flush();
    /* 1. Update recent rank & user status FIRST (before triggering launcher SIGKILL!) */
    int n = gm_count();
    for (int i = 0; i < n; i++) {
        if (g_cdb3.games[i].recent_rank > 0) {
            g_cdb3.games[i].recent_rank++;
            if (g_cdb3.games[i].recent_rank > 30) g_cdb3.games[i].recent_rank = 0; /* bounded! */
        }
    }
    g_cdb3.games[gi].recent_rank = 1;
    db_save_user_status();

    /* Advance any already-started Guided Journey containing this game to JSTEP_PLAYED */
    if (csp_journey_count() > 0 && g_user_journey_count > 0) {
        const char *gid = gm_id(gi);
        int j_dirty = 0;
        for (int ji = 0; ji < csp_journey_count(); ji++) {
            const CspJourneyHdr *jh = csp_journey_hdr(ji);
            if (!jh) continue;
            const char *jid = csp_journey_str(jh->id_off);
            int started = 0;
            for (int u = 0; u < g_user_journey_count; u++) {
                if (strcmp(g_user_journeys[u].journey_id, jid) == 0 && g_user_journeys[u].step_state > 0) {
                    started = 1; break;
                }
            }
            if (!started) continue;
            for (int s = 0; s < (int)jh->stop_count; s++) {
                const CspJourneyStop *st = csp_journey_stop(ji, s);
                if (!st) continue;
                int sgi = cdb3_find_id(csp_journey_str(st->game_id_off));
                if (sgi == gi && user_journey_advance_state(jid, gid, JSTEP_PLAYED, 0)) j_dirty = 1;
            }
        }
        if (j_dirty) user_journeys_save(SD_ROOT);
    }

    /* 2. Update TreeFrogUI recent.txt & write PLAY log BEFORE renaming frogui_launch.txt (fixes 2.2 race!) */
    char rec_path[512], rtmp[520];
    snprintf(rec_path, sizeof(rec_path), "%s/frogui/recent.txt", SD_ROOT);
    snprintf(rtmp, sizeof(rtmp), "%s.tmp", rec_path);
    FILE *rf = fopen(rtmp, "w");
    if (rf) {
        fprintf(rf, "%s|%s|%s\n", is_port ? "standalone" : core_mnt, gm_title(gi), rom_mnt);
        FILE *old = fopen(rec_path, "r");
        if (old) {
            char line[512];
            int kept = 1;
            while (fgets(line, sizeof(line), old) && kept < 20) {
                if (strstr(line, rom_mnt)) continue;
                fputs(line, rf);
                kept++;
            }
            fclose(old);
        }
        fflush(rf); fsync(fileno(rf)); fclose(rf);
        rename(rtmp, rec_path);
    }

    clog_write("PLAY", "LAUNCH id=%s title=\"%s\" plat=%s ed=%s core=%s (%ldKB) rom=%s (%ldKB)",
               gm_id(gi), gm_title(gi), pi->id,
               gm_use_ptbr(gi) ? "PT-BR" : "ORIG",
               is_port ? "standalone" : eff_core_so, (long)(st_core.st_size / 1024),
               rom_mnt, (long)(st_rom.st_size / 1024));

    /* 3. Engage transparent RA + Offline Couch Friend AI proxy when RA or Couch Friend is active! */
    char final_core_mnt[256];
    snprintf(final_core_mnt, sizeof(final_core_mnt), "%s", core_mnt);
    if (!is_port) {
        char proxy_core[256], couch_hint[88], next_hint[88];
        int pt_l = (g_prefs.language == LANG_PT);
        v8_extract_game_hint(gi, pt_l, couch_hint, sizeof(couch_hint));
        int next_gi = v8_pick_next_for_game(gi);
        next_hint[0] = '\0';
        if (next_gi >= 0) v8_extract_game_hint(next_gi, pt_l, next_hint, sizeof(next_hint));
        if (ra_prepare_proxy_launch(SD_ROOT, gi, gm_id(gi), gm_use_ptbr(gi),
                                    core_mnt, pt_l,
                                    gm_title(gi), pi->id, couch_hint,
                                    next_gi,
                                    next_gi >= 0 ? gm_title(next_gi) : "",
                                    next_gi >= 0 ? gm_plat_id(next_gi) : "",
                                    next_hint,
                                    proxy_core, sizeof(proxy_core))) {
            snprintf(final_core_mnt, sizeof(final_core_mnt), "%s", proxy_core);
            clog_write("PLAY", "RA_COUCH_PROXY_ENGAGED id=%s real_core=%s couch=%d next_gi=%d",
                       gm_id(gi), core_mnt, g_prefs.couch_friend_mode, next_gi);
        }
    }

    /* 4. Rename frogui_launch.txt LAST so zhijack.sh never SIGKILLs us mid-write! */
    char lf[512], ltmp[520];
    snprintf(lf, sizeof(lf), "%s/cubegm/frogui_launch.txt", SD_ROOT);
    snprintf(ltmp, sizeof(ltmp), "%s.tmp", lf);
    FILE *f = fopen(ltmp, "w");
    if (f) {
        if (is_port) fprintf(f, "standalone\n%s\n", rom_mnt);
        else         fprintf(f, "%s\n%s\n", final_core_mnt, rom_mnt);
        int ok=!ferror(f) && !fflush(f) && !fsync(fileno(f));
        if (fclose(f) || !ok || rename(ltmp,lf)) {
            remove(ltmp);
            g_error_modal=1; g_error_game_idx=gi;
            return;
        }
        cw_accepted_launch(gi);
    } else {
        clog_write("ERR", "LAUNCH_FAIL id=%s reason=cannot_write_launch_file path=%s", gm_id(gi), ltmp);
        return;
    }

    curator_sfx(CSFX_LAUNCH, g_prefs.ui_sounds);
    if (env_cb) env_cb(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
}

/* ---- Interactive Hit-Rect Registry ---- */
typedef enum {
    HIT_NONE = 0,
    HIT_TOP_TAB,
    HIT_TOP_SEARCH,
    HIT_TOP_THEME,
    HIT_HOME_REFRESH,
    HIT_HOME_PICK,
    HIT_HOME_HERO_PLAY,
    HIT_HOME_HERO_DETAIL,
    HIT_HOME_SPOT_PLAY,
    HIT_HOME_SPOT_STORY,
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
    HIT_DET_REL_ROW,
    HIT_DET_MORE_ROW,
    HIT_DET_RA_CARD,
    HIT_MUSEUM_SUBTAB,
    HIT_MUSEUM_WING,
    HIT_MUSEUM_ROW,
    HIT_ACERVO_PLAT_BTN,
    HIT_ACERVO_QUICK_BTN,
    HIT_PERCURSOS_MODE,
    HIT_PERCURSOS_QUICK_BTN,
    HIT_SERIES_CARD,
    HIT_SERIES_GAME,
    HIT_TL_YEAR_BTN,
    HIT_TL_PLAT_BTN,
    HIT_TL_SERIES_BTN,
    HIT_TL_CLEAR_BTN,
    HIT_TL_CHIP,
    HIT_TL_JUMP_PREV,
    HIT_TL_JUMP_NEXT,
    HIT_TL_GAME,
    HIT_CAT_SLICE,
    HIT_CAT_GAME,
    HIT_YEAR_CELL,
    HIT_TL_SERIES_CELL,
    HIT_ARTICLE_GAME,
    HIT_SEARCH_KEY,
    HIT_SEARCH_ROW,
    HIT_SETTING_ROW,
    HIT_EMU_ROW,
    HIT_LETTER_CELL,
    HIT_SURPRISE_BTN,
    HIT_SWITCHER_ROW,
    HIT_ERROR_BTN,
    HIT_RANDOM_SERIES,
    HIT_ATTRACT_PLAY,
    HIT_ATTRACT_DETAILS,
    HIT_ATTRACT_EXHIBIT,
    HIT_SURPRISE_MODE_TOGGLE,
    HIT_WTP_PRESET,
    HIT_WTP_PICK,
    HIT_WTP_ACTION,
    HIT_MYSTERY_BTN,
    HIT_LOCADORA_SHELF,
    HIT_LOCADORA_STEP,
    HIT_LOCADORA_PLAY,
    HIT_LOCADORA_NEXT_OP,
    HIT_SHELF_FILTER,
    HIT_SHELF_VIEW_BTN,
    HIT_DET_VERSION_BADGE,
    HIT_DET_SECRETS_BADGE,
    HIT_DET_STUDIO_BADGE,
    HIT_DET_CREATOR_BADGE,
    HIT_V6_VOICE_TAB,
    HIT_V6_VOICE_ITEM,
    HIT_V6_VOICE_PLAY,
    HIT_V6_VOICE_DOSSIER,
    HIT_V6_ENT_TAB,
    HIT_V6_ENT_ITEM,
    HIT_V6_ENT_GAME,
    HIT_MUSEUM_VOICES,
    HIT_MUSEUM_ENTITIES,
    HIT_MUSEUM_RADAR,
    HIT_MUSEUM_BRAZIL,
    HIT_VAULT_MUSEUM,
    HIT_V6_RADAR_ITEM,
    HIT_V6_RADAR_PLAY,
    HIT_V6_RADAR_DOSSIER,
    HIT_V6_BR_TAB,
    HIT_V6_BR_ITEM,
    HIT_V6_BR_PLAY,
    HIT_V6_BR_DOSSIER,
    HIT_LANG_WELCOME_PICK,
    HIT_VER_EXP_ROW,
    HIT_TL_PLAY_CHRONO,
    HIT_JOURNEY_CARD,
    HIT_JOURNEY_STOP,
    HIT_JOURNEY_BACK,
    HIT_NOTE_KEY,
    HIT_NOTE_TAG,
    HIT_NOTE_BTN,
    HIT_JOURNAL_TAB,
    HIT_JOURNAL_ROW,
    HIT_JOURNAL_EDIT_NOTE,
    HIT_HW_EXHIBIT,
    HIT_HW_SOUND,
    HIT_SM_CHIP,
    HIT_SM_PLAY,
    HIT_SM_GAME,
    HIT_CON_HARDWARE,
    HIT_MAG_CAT,
    HIT_MUSEUM_PASSPORT,
    HIT_PROG_MISSION,
    HIT_FM_OPEN,
    HIT_FM_ACTION,
    HIT_FM_CONN,
    HIT_MUSEUM_SOUND,
    HIT_MUSEUM_ATTRACT,
    HIT_V8_ORACLE_TAB,
    HIT_V8_ORACLE_ROW,
    HIT_V8_ORACLE_ACT,
    HIT_V8_ORACLE_CHIP,
    HIT_V8_ORACLE_PRESET,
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
    if (g_hit_count < MAX_HIT_RECTS) g_hits[g_hit_count++] = (HitRect){ x, y, w, h, act, a, b };
}

/* ---- Shared Chrome: Compact 38px Console Header (Quiet, Frameless, Content-First!) ---- */
static void render_top_bar(const CuratorPalette *P) {
    fill_rect(g_fb, 0, 0, C_W, 38, P->surface);
    fill_rect(g_fb, 0, 38, C_W, 1, P->separator);

    const StrId nav_ids[4] = { STR_NAV_HOME, STR_NAV_LIBRARY, STR_NAV_MUSEUM, STR_NAV_SETTINGS };
    /* Two-tone, nine-pixel star for the handheld header. */
    static const unsigned crest[9] = {16, 56, 56, 511, 238, 124, 108, 198, 130};
    for (int row = 0; row < 9; row++)
        for (int col = 0; col < 9; col++)
            if (crest[row] & (1u << col))
                fill_rect(g_fb, 8 + col * 2, 10 + row * 2, 2, 2, row < 4 ? P->focus : P->accent);
    int x = 35;
    for (int i = 0; i < 4; i++) {
        const char *lbl = T(nav_ids[i]);
        int bw = typo_measure(TYPE_ACTION, lbl) + 12;
        draw_index_tab(g_fb, P, x, 4, bw, 30, lbl, g_st.nav_tab == i, g_st.focus_zone == 0 && g_st.nav_tab == i);
        hit_add(x, 2, bw, 34, HIT_TOP_TAB, i, 0);
        x += bw + 4;
    }

    struct tm tmv;
    char clk[16];
    if (curator_clock_is_valid(&tmv)) snprintf(clk, sizeof(clk), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    else snprintf(clk, sizeof(clk), "--:--");
    int cw = typo_measure(TYPE_META, clk);
    draw_role_text(g_fb, C_W - 14 - cw, 11, cw + 4, clk, P->text2, TYPE_META);

    int right_edge = render_top_battery(P, C_W - 22 - cw);

    const char *mode_s = P->is_hc ? "HC" : (P->is_dark ? T(STR_NIGHT) : T(STR_DAY));
    int mw = typo_measure(TYPE_META, mode_s);
    int mx = right_edge - mw - 14;
    fill_rounded(g_fb, mx, 7, mw + 14, 24, 6, P->raised, 255);
    if (P->is_hc) stroke_rounded(g_fb, mx, 7, mw + 14, 24, 6, 1, P->border);
    draw_role_text(g_fb, mx + 7, 10, mw + 4, mode_s, P->text, TYPE_META);
    hit_add(mx - 2, 3, mw + 18, 32, HIT_TOP_THEME, 0, 0);

    int sx = mx - 34;
    /* Subtle USB Live status badge when bridge is active */
    if (strcmp(g_usb_state, "ready") == 0 || strcmp(g_usb_state, "connected") == 0) {
        int conn = (strcmp(g_usb_state, "connected") == 0);
        const char *ulbl = conn ? "USB LIVE" : "USB";
        int uw = typo_measure(TYPE_BADGE, ulbl) + 18;
        int ux = mx - 8 - uw;
        if (ux > x + 38) {
            fill_rounded(g_fb, ux, 8, uw, 22, 6, conn ? P->positive : P->raised, 255);
            if (!conn) stroke_rounded(g_fb, ux, 8, uw, 22, 6, 1, P->accent);
            fill_rounded(g_fb, ux + 5, 16, 6, 6, 3, conn ? P->on_accent : P->accent, 255);
            draw_role_text(g_fb, ux + 14, 12, uw - 16, ulbl, conn ? P->on_accent : P->accent, TYPE_BADGE);
            sx = ux - 34;
        }
    }
    if (sx > x + 4) {
        fill_rounded(g_fb, sx, 7, 26, 24, 6, P->raised, 255);
        if (P->is_hc) stroke_rounded(g_fb, sx, 7, 26, 24, 6, 1, P->border);
        icon_search(g_fb, sx + 7, 13, P->text);
        hit_add(sx - 2, 3, 30, 32, HIT_TOP_SEARCH, 0, 0);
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

static void act_open_details_tab(int gi, int tab);
static void act_open_exhibit(int ei);
static void act_open_series(int si);
static void act_toggle_favorite(int gi);

#define CURATOR_V6_DISC_DATA_ONLY
#include "ui_discovery.h"
#undef CURATOR_V6_DISC_DATA_ONLY
#include "progression.h"
#include "curator_discover_ui.h"
#include "ui_home.h"
static const char *locadora_note(int gi);
#include "ui_world.h"
static void cw_accepted_launch(int gi) {
    if (!cw.pack || g_st.screen!=SCR_WORLD) return;
    cw.prog.games_played++;
    for (int i=0;i<CW_BADGE_COUNT;i++) if (cw_badge_find_rom(i)==gi) {
        if (i==3 && cw.pos.room==80) cw.prog.owned_pirate|=1u<<31;
        cw_game_played(i);
        cw_badge_award(i,0);
        break;
    }
    cw_tale_played(gi);
    cw_check_achievements();
    cw_save();
}

/* ---- SCREEN 2: LIBRARY (All 9 Consoles + Ports with Pixel-Art Controllers + Cover Mosaics!) ---- */
static void render_library(const CuratorPalette *P) {
    int large = g_prefs.text_large;
    int y = 52;

    const char *sub_lbls[6] = {
        T(STR_CONSOLES), T(STR_FAVORITES), T(STR_COLLECTIONS), T(STR_WANT_TO_PLAY),
        g_prefs.language == LANG_PT ? "Prateleira" : "Shelf",
        g_prefs.language == LANG_PT ? "Conquistas" : "Achievements"
    };
    int tx = 14;
    for (int i = 0; i < 6; i++) {
        const char *lbl = sub_lbls[i];
        int tw = typo_measure(TYPE_ACTION, lbl) + 14;
        int active = (g_st.sub_tab == i);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        draw_index_tab(g_fb, P, tx, y, tw, 28, lbl, active, foc);
        hit_add(tx, y, tw, 28, HIT_LIB_SUBTAB, i, 0);
        tx += tw + 4;
    }

    int body_y = y + 36;
    int body_h = C_H - 36 - body_y;

    if (g_st.sub_tab == 0) {
        int cols = large ? 1 : 2;
        int row_h = large ? 66 : 80;
        int gap = 9;
        int cw = (C_W - 38 - (cols - 1) * gap) / cols;
        int vis_rows = fit_rows(body_h, row_h, gap);
        if (vis_rows < 1) vis_rows = 1;
        if (g_st.sel >= MAX_PLATFORMS) g_st.sel = MAX_PLATFORMS - 1;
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
                uint16_t tint = platform_accent_color(pi->id, P->is_dark);
                int sleeve = large ? 74 : 92;
                draw_card(g_fb, P, cx, cy, cw, row_h, 3, foc);
                fill_rect(g_fb, cx, cy, sleeve, row_h, P->is_hc ? P->canvas : blend565(P->surface, tint, 62));
                fill_rect(g_fb, cx, cy, sleeve, 3, tint);
                int text_x = cx + sleeve + 12, text_w = cw - sleeve - 22;
                int game = g_plat_mosaic[idx][0];
                if (large || g_prefs.static_bg || P->is_hc || game < 0) {
                    draw_console_controller(g_fb, P, pi->id, cx + (sleeve - 44) / 2, cy + (row_h - 32) / 2 - 2, 44, 32);
                    for (int j = 0; j < 3; j++)
                        fill_rect(g_fb, cx + 9, cy + row_h - 10 + 2*j, sleeve - 18, 1, tint);
                    if (large && !P->is_hc && !g_prefs.static_bg && game >= 0) {
                        draw_console_cover_mosaic(P, idx, cx + cw - 160, cy + 6, 154, row_h - 12);
                        text_w -= 160;
                    }
                } else {
                    draw_game_cover(g_fb, P, game, RES_VAR_THUMB, cx, cy + 3, sleeve, row_h - 3, 1);
                    draw_console_controller(g_fb, P, pi->id, cx + cw - 52, cy + row_h - 35, 44, 32);
                }
                char count[48], maker[80];
                i18n_fmt_games_count(count_platform_games(idx), count, sizeof(count));
                snprintf(maker, sizeof(maker), "%s  ·  %d", pi->maker, pi->year);
                draw_role_text(g_fb, text_x, cy + 5, text_w, maker, P->text2, TYPE_BADGE);
                draw_role_text(g_fb, text_x, cy + 22, text_w, db_platform_name(pi->id), P->text, TYPE_SECTION);
                draw_role_text(g_fb, text_x, cy + row_h - 20, text_w, count, P->text2, TYPE_META);
                if (foc) draw_focus_frame(g_fb, P, cx, cy, cw, row_h, 3, 0);
                hit_add(cx, cy, cw, row_h, HIT_LIB_ITEM, idx, 0);
            }
        }
        int tot_rows = (MAX_PLATFORMS + cols - 1) / cols;
        draw_scrollbar(g_fb, P, C_W - 14, body_y, body_h, g_st.scroll, tot_rows, vis_rows);

    } else if (g_st.sub_tab == 2) {
        int col_cnt = g_cdb3.loaded ? (int)g_cdb3.col_count : 0;
        int row_h = large ? 76 : 68, gap = 8;
        int vis = fit_rows(body_h, row_h, gap);
        if (vis < 1) vis = 1;
        if (g_st.sel >= col_cnt) g_st.sel = col_cnt > 0 ? col_cnt - 1 : 0;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        for (int i = 0; i < vis && g_st.scroll + i < col_cnt; i++) {
            int ci = g_st.scroll + i;
            const Cdb3CollectionHdr *ch = &g_cdb3.cols[ci];
            int cy = body_y + i * (row_h + gap);
            int foc = (g_st.focus_zone == 1 && g_st.sel == ci);
            draw_card(g_fb, P, 16, cy, C_W - 38, row_h, 10, foc);
            fill_rounded(g_fb, 16, cy, 6, row_h, 3, platform_accent_color(db_platform_info_idx((uint8_t)ch->plat_idx)->id, P->is_dark), 255);
            if (foc) draw_focus_ring(g_fb, P, 16, cy, C_W - 38, row_h, 10, 0);

            int have = 0, tot = 0;
            count_collection_avail(ci, &have, &tot);
            int played = count_collection_played(ci);
            int complete = (tot > 0 && played >= tot);
            char prog[64];
            if (complete)
                snprintf(prog, sizeof(prog), "★ %s %d/%d", g_prefs.language == LANG_PT ? "COMPLETO" : "STAMPED", played, tot);
            else
                snprintf(prog, sizeof(prog), "%s %d/%d", g_prefs.language == LANG_PT ? "Jogados" : "Played", played, tot);
            int pw = typo_measure(TYPE_BADGE, prog) + 14;
            draw_role_text(g_fb, 32, cy + 8, C_W - 60 - pw, g_prefs.language == LANG_PT ? c3_str(ch->title_pt_str) : c3_str(ch->title_en_str), P->text, TYPE_ACTION);
            fill_rounded(g_fb, C_W - 28 - pw, cy + 8, pw, 20, 5, complete ? P->positive : (played > 0 ? P->accent : P->raised), 255);
            draw_role_text(g_fb, C_W - 28 - pw + 7, cy + 10, pw - 10, prog, (complete || played > 0) ? P->on_accent : P->text2, TYPE_BADGE);
            draw_role_text(g_fb, 32, cy + 36, C_W - 60, g_prefs.language == LANG_PT ? c3_str(ch->rat_pt_str) : c3_str(ch->rat_en_str), P->text2, TYPE_META);
            hit_add(16, cy, C_W - 38, row_h, HIT_LIB_ITEM, ci, 0);
        }
        draw_scrollbar(g_fb, P, C_W - 14, body_y, body_h, g_st.scroll, col_cnt, vis);

    } else if (g_st.sub_tab == 4) {
        if (g_list_dirty) rebuild_current_list();
        render_virtual_shelf(P, body_y, body_h);
    } else {
        if (g_list_dirty) rebuild_current_list();
        if (g_list_count == 0) {
            draw_card(g_fb, P, 16, body_y, C_W - 32, 86, 10, 0);
            draw_role_text(g_fb, 32, body_y + 30, C_W - 64, T(STR_NO_SEARCH_RESULTS), P->text2, TYPE_BODY);
        } else {
            int row_h = large ? 48 : 42;
            int vis = fit_rows(body_h, row_h, 4);
            if (vis < 1) vis = 1;
            if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
            if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
            for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
                int idx = g_st.scroll + i;
                int gi = g_list_idx[idx];
                int cy = body_y + i * (row_h + 4);
                int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
                fill_rounded(g_fb, 16, cy, C_W - 38, row_h, 8, foc ? P->raised : P->surface, 255);
                if (foc) draw_focus_ring(g_fb, P, 16, cy, C_W - 38, row_h, 8, 0);
                draw_game_art(g_fb, P, gi, RES_VAR_THUMB, 24, cy + 5, row_h - 10, row_h - 10, 1);
                draw_role_text(g_fb, 24 + row_h, cy + 5, C_W - 230, gm_title(gi), P->text, TYPE_ACTION);
                if (g_st.sub_tab == 5) {
                    const RaIndexRec *ra_r = ra_lookup_game(gi);
                    char rasub[96], rabadge[48];
                    snprintf(rasub, sizeof(rasub), "%s · %s", gm_plat_name(gi),
                             ra_r ? ra_recommended_core_name(ra_r->core_id) : "");
                    draw_role_text(g_fb, 24 + row_h, cy + 23, 280, rasub, P->text2, TYPE_META);
                    if (ra_r) {
                        int unl = ra_user_unlocked_count(ra_r->ra_game_id);
                        if (unl >= 0) snprintf(rabadge, sizeof(rabadge), "%d/%u · %u pts", unl, (unsigned)ra_r->num_achievements, (unsigned)ra_r->points);
                        else          snprintf(rabadge, sizeof(rabadge), "%u %s · %u pts", (unsigned)ra_r->num_achievements, g_prefs.language == LANG_PT ? "conq." : "ach.", (unsigned)ra_r->points);
                    } else {
                        snprintf(rabadge, sizeof(rabadge), "RA");
                    }
                    int rw = typo_measure(TYPE_BADGE, rabadge);
                    draw_role_text(g_fb, C_W - 30 - rw, cy + 12, rw + 4, rabadge, P->warning, TYPE_BADGE);
                } else {
                    draw_role_text(g_fb, 24 + row_h, cy + 23, 260, gm_plat_name(gi), P->text2, TYPE_META);
                    const char *av = gm_avail(gi) ? (gm_has_ptbr(gi) ? "PT-BR" : T(STR_AVAILABLE)) : T(STR_NOT_IN_LIBRARY);
                    draw_role_text(g_fb, C_W - 155, cy + 12, 124, av, gm_avail(gi) ? P->positive : P->warning, TYPE_BADGE);
                }
                hit_add(16, cy, C_W - 38, row_h, HIT_LIB_ITEM, idx, 0);
            }
            draw_scrollbar(g_fb, P, C_W - 14, body_y, body_h, g_st.scroll, g_list_count, vis);
        }
    }

    int on_item = g_st.focus_zone == 1;
    int on_game = on_item && (g_st.sub_tab == 1 || g_st.sub_tab == 3 || g_st.sub_tab == 4 || g_st.sub_tab == 5) && g_list_count;
    render_footer(P, on_game ? T(STR_PLAY) : T(STR_CONFIRM),
                  on_item && g_st.sub_tab == 0 ? "Hardware" : on_game ? T(STR_GAME_DETAILS) : NULL,
                  T(STR_SEARCH), T(STR_BACK));
    draw_random_discover_pill(P, C_H - 32, 0);
}

/* ---- SCREEN 3: CONSOLE BROWSER (Fast Classics Filter + Pixel-Art Controller + Virtualized List!) ---- */
static void render_console_browser(const CuratorPalette *P) {
    if (g_list_dirty) rebuild_current_list();
    const PlatformInfo *pi = db_platform_info_idx((uint8_t)g_st.param);
    int large = g_prefs.text_large;
    int pt = (g_prefs.language == LANG_PT);

    /* Row 1 (y=47..73): Clean console title + Inside the Machine pill + live counter on right */
    int hy = 47;
    fill_rounded(g_fb, 14, hy + 2, 4, 22, 2, platform_accent_color(pi->id, P->is_dark), 255);
    draw_console_controller(g_fb, P, pi->id, 22, hy + 1, 38, 24);
    const char *pname = db_platform_name(pi->id);

    char cnt_s[48];
    if (g_list_count > 0)
        snprintf(cnt_s, sizeof(cnt_s), "%d / %d %s", g_st.sel + 1, g_list_count, pt ? "jogos" : "games");
    else
        i18n_fmt_games_count(g_list_count, cnt_s, sizeof(cnt_s));
    int cnt_w = typo_measure(TYPE_META, cnt_s);
    draw_role_text(g_fb, C_W - 14 - cnt_w, hy + 5, cnt_w + 4, cnt_s, P->text2, TYPE_META);

    const char *hw_lbl = "L1 · Hardware";
    int hw_w = typo_measure(TYPE_BADGE, hw_lbl) + 14;
    int hw_x = C_W - 22 - cnt_w - hw_w;
    if (hw_x > 260) {
        fill_rounded(g_fb, hw_x, hy + 2, hw_w, 22, 6, P->raised, 255);
        stroke_rounded(g_fb, hw_x, hy + 2, hw_w, 22, 6, 1, P->border);
        draw_role_text(g_fb, hw_x + 7, hy + 5, hw_w - 10, hw_lbl, P->accent, TYPE_BADGE);
        hit_add(hw_x, hy, hw_w, 26, HIT_CON_HARDWARE, g_st.param, 0);
        draw_role_text(g_fb, 70, hy + 1, hw_x - 78, pname, P->text, TYPE_SECTION);
    } else {
        draw_role_text(g_fb, 70, hy + 1, 370, pname, P->text, TYPE_SECTION);
    }

    /* Row 2 (y=76..106, 30px tall!): 4 LARGE, crystal-clear buttons spanning full 612px width (Zone 2) */
    const char *flt_val = g_st.filter_mode == 0 ? T(STR_ALL)
                        : g_st.filter_mode == 1 ? T(STR_CLASSICS)
                        : g_st.filter_mode == 2 ? T(STR_PTBR_ONLY)
                        : g_st.filter_mode == 3 ? T(STR_FAVORITES)
                        : g_st.filter_mode == 4 ? T(STR_UNPLAYED)
                        : g_st.filter_mode == 5 ? T(STR_COUCH_2P) : (pt ? "Conquistas RA" : "RA Sets");
    const char *srt_val = g_st.sort_mode == 3 ? (pt ? "Clássicos" : "Classics")
                        : g_st.sort_mode == 0 ? "A-Z"
                        : g_st.sort_mode == 1 ? T(STR_SORT_YEAR) : T(STR_SORT_PLAYTIME);
    char tb_buf[4][48];
    snprintf(tb_buf[0], sizeof(tb_buf[0]), "L2 · A-Z");
    snprintf(tb_buf[1], sizeof(tb_buf[1]), "%s: %s", pt ? "Filtro" : "Filter", flt_val);
    snprintf(tb_buf[2], sizeof(tb_buf[2]), "%s: %s", pt ? "Ordem" : "Sort", srt_val);
    snprintf(tb_buf[3], sizeof(tb_buf[3]), "SEL · %s", g_prefs.view_mode ? (pt ? "Grade" : "Grid") : (pt ? "Lista" : "List"));

    int tb_y = 76, tb_h = 30, tb_gap = 8;
    int tb_widths[4] = { 106, 178, 178, 126 }; /* 106+178+178+126 + 24 = 612px exact! */
    int tx = 14;
    for (int i = 0; i < 4; i++) {
        int bw = tb_widths[i];
        int active = (i == 1 && g_st.filter_mode > 0) || (i == 3 && g_prefs.view_mode);
        int foc = (g_st.focus_zone == 2 && g_st.sub_tab == i);
        /* Toolbar actions are keys, not tabs: an engaged filter / grid view lights up in accent. */
        draw_menu_command(g_fb, P, tx, tb_y, bw, tb_h - 2, tb_buf[i], foc, TYPE_ACTION, active, 0);
        hit_add(tx, tb_y, bw, tb_h, HIT_CON_TOOLBAR, i, 0);
        tx += bw + tb_gap;
    }

    int cy0 = 112, ch = C_H - 36 - cy0; /* 332px tall -> 8 crisp game rows or 8 large grid covers! */
    if (g_list_count == 0) {
        draw_card(g_fb, P, 14, cy0, C_W - 28, 96, 10, 0);
        draw_role_text(g_fb, 30, cy0 + 22, C_W - 60, T(STR_NO_SEARCH_RESULTS), P->text, TYPE_ACTION);
        draw_role_text(g_fb, 30, cy0 + 50, C_W - 60, T(STR_RESET_FILTERS), P->accent, TYPE_META);
    } else if (g_prefs.view_mode == 1 && !large) {
        /* 4-Column Full-Space Cover Grid View (2 full rows x 4 cols = 8 big covers!) */
        int cols = 4, gap = 8;
        int cw = (C_W - 36 - gap * (cols - 1)) / cols;
        int row_h = (ch - gap) / 2; /* ~177px tall per card! */
        int vis_rows = 2;
        int cur_row = g_st.sel / cols;
        if (cur_row < g_st.scroll) g_st.scroll = cur_row;
        if (cur_row >= g_st.scroll + vis_rows) g_st.scroll = cur_row - vis_rows + 1;
        for (int r = 0; r < vis_rows; r++) {
            for (int c = 0; c < cols; c++) {
                int idx = (g_st.scroll + r) * cols + c;
                if (idx >= g_list_count) break;
                int gi = g_list_idx[idx];
                int cx = 14 + c * (cw + gap), ry = cy0 + r * (row_h + gap);
                int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
                draw_card(g_fb, P, cx, ry, cw, row_h, 8, foc);
                if (foc) draw_focus_ring(g_fb, P, cx, ry, cw, row_h, 8, 0);
                draw_game_art(g_fb, P, gi, RES_VAR_CARD, cx + 6, ry + 6, cw - 12, row_h - 44, 0);
                draw_role_text(g_fb, cx + 8, ry + row_h - 34, cw - 16, gm_title(gi), P->text, TYPE_BADGE);
                int yr = gm_year(gi);
                int has_ra = (g_prefs.ra_enabled && ra_has_verified_set(gi));
                char subg[40];
                if (yr > 0) snprintf(subg, sizeof(subg), "%d%s%s", yr, gm_has_ptbr(gi) ? " · PT-BR" : "", has_ra ? " · RA" : "");
                else        snprintf(subg, sizeof(subg), "%s%s", gm_has_ptbr(gi) ? "PT-BR" : gm_plat_name(gi), has_ra ? " · RA" : "");
                draw_role_text(g_fb, cx + 8, ry + row_h - 17, cw - 16, subg, P->text2, TYPE_BADGE);
                hit_add(cx, ry, cw, row_h, HIT_CON_ROW, idx, 0);
            }
        }
        draw_scrollbar(g_fb, P, C_W - 12, cy0, ch, g_st.scroll, (g_list_count + cols - 1) / cols, vis_rows);
    } else if (large) {
        int row_h = 46;
        int vis = fit_rows(ch, row_h, 4);
        if (vis < 1) vis = 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
        for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
            int idx = g_st.scroll + i, gi = g_list_idx[idx];
            int ry = cy0 + i * (row_h + 4);
            int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
            fill_rounded(g_fb, 14, ry, C_W - 34, row_h, 8, foc ? P->raised : P->surface, 255);
            if (foc) draw_focus_ring(g_fb, P, 14, ry, C_W - 34, row_h, 8, 0);
            draw_game_art(g_fb, P, gi, RES_VAR_THUMB, 22, ry + 5, 36, 36, 1);
            draw_role_text(g_fb, 66, ry + 10, C_W - 156, gm_title(gi), P->text, TYPE_ACTION);
            if (gm_has_ptbr(gi)) draw_role_text(g_fb, C_W - 82, ry + 13, 60, "PT-BR", P->positive, TYPE_BADGE);
            hit_add(14, ry, C_W - 34, row_h, HIT_CON_ROW, idx, 0);
        }
        draw_scrollbar(g_fb, P, C_W - 12, cy0, ch, g_st.scroll, g_list_count, vis);
    } else {
        /* Optimized Split View: 8 spacious game rows on left (364px) + rich clean preview on right (236px)! */
        int list_w = 364, prev_x = 14 + list_w + 10, prev_w = C_W - prev_x - 14;
        int row_h = g_prefs.density_compact ? 31 : 38;
        int stride = row_h + 3;
        int vis = ch / stride;
        if (vis < 1) vis = 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

        for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
            int idx = g_st.scroll + i, gi = g_list_idx[idx];
            int ry = cy0 + i * stride;
            int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
            fill_rounded(g_fb, 14, ry, list_w, row_h, 8, foc ? P->raised : P->surface, 255);
            if (P->is_hc) stroke_rounded(g_fb, 14, ry, list_w, row_h, 8, 1, foc ? P->focus : P->border);
            if (foc) draw_focus_ring(g_fb, P, 14, ry, list_w, row_h, 8, 0);

            int text_x = 22;
            if (!g_prefs.density_compact) {
                draw_game_art(g_fb, P, gi, RES_VAR_THUMB, 20, ry + 4, 29, 29, 1);
                text_x = 56;
            }
            int yr = gm_year(gi);
            int right_x = 14 + list_w - 8;
            if (gm_fav(gi)) {
                icon_star(g_fb, right_x - 12, ry + row_h / 2 - 6, P->warning, 1);
                right_x -= 16;
            }
            if (g_prefs.ra_enabled && ra_has_verified_set(gi)) {
                draw_role_text(g_fb, right_x - 20, ry + row_h / 2 - 7, 20, "RA", P->warning, TYPE_BADGE);
                right_x -= 24;
            }
            if (gm_has_ptbr(gi)) {
                draw_role_text(g_fb, right_x - 38, ry + row_h / 2 - 7, 38, "PT-BR", P->positive, TYPE_BADGE);
                right_x -= 42;
            } else if (yr > 0) {
                char ys[8];
                snprintf(ys, sizeof(ys), "%d", yr);
                draw_role_text(g_fb, right_x - 32, ry + row_h / 2 - 7, 32, ys, P->text2, TYPE_BADGE);
                right_x -= 36;
            }
            draw_role_text(g_fb, text_x, ry + (g_prefs.density_compact ? 6 : 9),
                           right_x - text_x - 4, gm_title(gi), P->text, TYPE_META);
            hit_add(14, ry, list_w, row_h, HIT_CON_ROW, idx, 0);
        }
        draw_scrollbar(g_fb, P, 14 + list_w + 3, cy0, ch, g_st.scroll, g_list_count, vis);

        /* Right Preview Panel: Clean badge bar ABOVE cover (never overlapping box art!) + full synopsis! */
        int cur_gi = g_list_idx[g_st.sel];
        draw_card(g_fb, P, prev_x, cy0, prev_w, ch, 10, 0);
        hit_add(prev_x, cy0, prev_w, ch, HIT_CON_PREVIEW, cur_gi, 0);

        char mline[128] = "";
        const char *dev = gm_dev(cur_gi);
        int yr = gm_year(cur_gi);
        int is2p = gm_is_2p(cur_gi);
        if (dev[0] && yr > 0) snprintf(mline, sizeof(mline), "%d · %s%s", yr, dev, is2p ? " · 2P" : "");
        else if (yr > 0)      snprintf(mline, sizeof(mline), "%d · %s%s", yr, gm_plat_name(cur_gi), is2p ? " · 2P" : "");
        else                  snprintf(mline, sizeof(mline), "%s%s", gm_plat_name(cur_gi), is2p ? " · 2P" : "");

        char cpath[160];
        gm_art_path(cur_gi, RES_VAR_CARD, cpath, sizeof(cpath));
        const ResImgSlot *pslot = NULL;
        int pst = cpath[0] ? res_art_query(cpath, RES_VAR_CARD, 0, &pslot) : RES_ST_MISSING;
        const Cdb3Dossier *pd = cdb3_render_dossier(cur_gi, 8);
        const char *hk = pd ? ((g_prefs.language == LANG_PT && pd->hook_pt_off) ? c3_dstr(pd, pd->hook_pt_off) : c3_dstr(pd, pd->hook_en_off)) : "";
        int ptier = game_prestige_tier(cur_gi);

        /* Top strip inside preview card: prestige badge cleanly ABOVE cover art (never overlaps!) */
        int art_y = cy0 + 10;
        if (ptier > 0) {
            draw_classic_badge(g_fb, P, prev_x + 10, cy0 + 8, ptier >= 2);
            art_y = cy0 + 32;
        }

        if (pst == RES_ST_READY && pslot) {
            int art_h = (ptier > 0) ? 148 : 170;
            res_blit_contained_ex(g_fb, P, pslot, prev_x + 10, art_y, prev_w - 20, art_h, 1, gm_has_cover(cur_gi));
            int ty = art_y + art_h + 8;
            int th = draw_role_wrapped(g_fb, prev_x + 10, ty, prev_w - 20, 2, gm_title(cur_gi), P->text, TYPE_ACTION, ty, ty + 42);
            ty += (th > 0 ? th + 2 : 21);
            draw_role_text(g_fb, prev_x + 10, ty, prev_w - 20, mline, P->text2, TYPE_META);
            ty += 20;
            if (hk[0]) draw_role_wrapped_clean(g_fb, prev_x + 10, ty, prev_w - 20, 4, hk, P->text2, TYPE_BADGE, ty, cy0 + ch - 22);
        } else if (pst == RES_ST_PENDING) {
            int art_h = (ptier > 0) ? 148 : 170;
            fill_rounded(g_fb, prev_x + 10, art_y, prev_w - 20, art_h, 8, P->raised, 255);
            int ty = art_y + art_h + 8;
            draw_role_text(g_fb, prev_x + 10, ty, prev_w - 20, gm_title(cur_gi), P->text, TYPE_ACTION);
            draw_role_text(g_fb, prev_x + 10, ty + 21, prev_w - 20, mline, P->text2, TYPE_META);
        } else {
            uint16_t acc = platform_accent_color(gm_plat_id(cur_gi), P->is_dark);
            int ty = art_y + 6;
            fill_rounded(g_fb, prev_x + 12, ty, 4, 22, 2, acc, 255);
            draw_role_text(g_fb, prev_x + 22, ty + 2, prev_w - 32, gm_plat_name(cur_gi), P->text2, TYPE_META);
            ty += 32;
            ty += draw_role_wrapped(g_fb, prev_x + 12, ty, prev_w - 24, 3, gm_title(cur_gi), P->text, TYPE_SECTION, ty, ty + 84) + 6;
            draw_role_text(g_fb, prev_x + 12, ty, prev_w - 24, mline, P->text2, TYPE_META);
            ty += 22;
            if (hk[0]) draw_role_wrapped(g_fb, prev_x + 12, ty, prev_w - 24, 5, hk, P->text2, TYPE_META, ty, cy0 + ch - 28);
        }

        if (gm_has_ptbr(cur_gi)) {
            int by = cy0 + ch - 20;
            draw_mini_br_flag(g_fb, prev_x + 10, by + 2, 16, 11);
            draw_role_text(g_fb, prev_x + 31, by, 100, pt ? "Tradução PT-BR" : "PT-BR Patch", P->positive, TYPE_BADGE);
        }
    }

    int on_game = g_st.focus_zone == 1 && g_list_count;
    render_footer(P, on_game ? T(STR_PLAY) : T(STR_CONFIRM), on_game ? T(STR_GAME_DETAILS) : NULL,
                  T(STR_SEARCH), T(STR_BACK));
    draw_random_discover_pill(P, C_H - 32, 0);
}

/* ---- SCREEN 4: EDITORIAL CLASSICS COLLECTION (All / Available / Missing) ---- */
static void render_collection(const CuratorPalette *P) {
    if (g_list_dirty) rebuild_current_list();
    if (!g_cdb3.loaded || g_st.param < 0 || (uint32_t)g_st.param >= g_cdb3.col_count) return;
    const Cdb3CollectionHdr *ch = &g_cdb3.cols[g_st.param];
    int large = g_prefs.text_large;

    int have = 0, tot = 0;
    count_collection_avail(g_st.param, &have, &tot);

    int hy = 50;
    draw_role_text(g_fb, 16, hy, C_W - 32, g_prefs.language == LANG_PT ? c3_str(ch->title_pt_str) : c3_str(ch->title_en_str), P->text, TYPE_SECTION);
    char meta[128], prog[64];
    i18n_fmt_classics_progress(have, tot, prog, sizeof(prog));
    snprintf(meta, sizeof(meta), "%s  ·  %s %s", prog, c3_str(ch->editor_str), c3_str(ch->rev_str));
    draw_role_text(g_fb, 16, hy + 24, C_W - 32, meta, P->positive, TYPE_META);
    draw_role_text(g_fb, 16, hy + 42, C_W - 32, g_prefs.language == LANG_PT ? c3_str(ch->rat_pt_str) : c3_str(ch->rat_en_str), P->text2, TYPE_BADGE);

    const StrId ft[3] = { STR_ALL, STR_AVAILABLE, STR_MISSING };
    int ty = hy + 64, tx = 16;
    for (int i = 0; i < 3; i++) {
        int bw = typo_measure(TYPE_ACTION, T(ft[i])) + 18;
        int act = (g_st.sub_tab == i);
        draw_index_tab(g_fb, P, tx, ty, bw, 24, T(ft[i]), act, act && g_st.focus_zone == 2);
        hit_add(tx, ty, bw, 24, HIT_COL_SUBTAB, i, 0);
        tx += bw + 8;
    }

    int ly = ty + 32, lh = C_H - 36 - ly;
    int row_h = large ? 54 : 46;
    int vis = fit_rows(lh, row_h, 4);
    if (vis < 1) vis = 1;
    if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
    if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

    for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
        int idx = g_st.scroll + i, gi = g_list_idx[idx];
        int ry = ly + i * (row_h + 4);
        int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
        fill_rounded(g_fb, 16, ry, C_W - 38, row_h, 8, foc ? P->raised : P->surface, 255);
        if (foc) draw_focus_ring(g_fb, P, 16, ry, C_W - 38, row_h, 8, 0);
        draw_game_art(g_fb, P, gi, RES_VAR_THUMB, 24, ry + 5, row_h - 10, row_h - 10, 1);
        draw_role_text(g_fb, 26 + row_h, ry + 6, C_W - 220, gm_title(gi), gm_avail(gi) ? P->text : P->text2, TYPE_ACTION);
        char s2[64];
        int yr = gm_year(gi);
        if (yr > 0) snprintf(s2, sizeof(s2), "%d · %s", yr, gm_dev(gi)[0] ? gm_dev(gi) : gm_plat_name(gi));
        else        snprintf(s2, sizeof(s2), "%s", gm_plat_name(gi));
        draw_role_text(g_fb, 26 + row_h, ry + 25, C_W - 220, s2, P->text2, TYPE_META);
        const char *badge = gm_avail(gi) ? T(STR_AVAILABLE_ON_DEVICE) : T(STR_NOT_IN_LIBRARY);
        draw_role_text(g_fb, C_W - 180, ry + row_h / 2 - 7, 148, badge, gm_avail(gi) ? P->positive : P->warning, TYPE_BADGE);
        hit_add(16, ry, C_W - 38, row_h, HIT_COL_ROW, idx, 0);
    }
    draw_scrollbar(g_fb, P, C_W - 14, ly, lh, g_st.scroll, g_list_count, vis);

    const char *c_hint = (g_list_count > 0 && g_st.sel < g_list_count && gm_avail(g_list_idx[g_st.sel])) ? T(STR_PLAY) : T(STR_MISSING_PLAY_HINT);
    render_footer(P, g_st.focus_zone == 1 ? c_hint : T(STR_CONFIRM),
                  g_st.focus_zone == 1 && g_list_count ? T(STR_GAME_DETAILS) : NULL, T(STR_SEARCH), T(STR_BACK));
}

static void act_open_fm_session(int stage);
#include "ui_hub.h"
#include "ui_discovery.h"
#include "ui_ra_panel.h"
#include "ai_studio.h"
#include "ui_details.h"
#include "ui_museum.h"
#include "curator_utils_ui.h"

/* ---- Shared On-Screen Keyboard (reused by Search & Gaming Journal Note Editor!) ---- */
static const char *const KBD_ROWS[4] = {
    "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ0123", "456789 _<>"
};

#include "ui_cultures.h"
#include "curator_editorial_ui.h"
#include "ui_session.h"
#include "ui_locadora.h"

static void article_save_reading_progress(int save_disk) {
    if (g_st.screen != SCR_ARTICLE || !g_cdb3.loaded ||
        g_st.param < 0 || (uint32_t)g_st.param >= g_cdb3.exhibit_count) return;
    const char *eid = c3_str(g_cdb3.exhibits[g_st.param].id_str);
    if (g_article_restore_pending) return;
    int px = g_article_return_px >= 0 ? g_article_return_px : g_article_scroll_px;
    int comp = g_article_max_px > 0 && px >= g_article_max_px - 16;
    user_reading_update(eid, px, g_article_max_px, comp, save_disk);
}

/* ---- SCREEN 8: SEARCH (Full 6,125+ Catalog Instant Resident Index Search!) ---- */

static void render_search(const CuratorPalette *P) {
    if (g_list_dirty) rebuild_current_list();
    draw_card(g_fb, P, 16, 52, C_W - 32, 42, 10, 0);
    icon_search(g_fb, 28, 66, P->accent);
    if (g_search_query[0]) {
        char qdisp[80]; snprintf(qdisp, sizeof(qdisp), "%s_", g_search_query);
        draw_role_text(g_fb, 50, 62, C_W - 180, qdisp, P->text, TYPE_SECTION);
    } else {
        draw_role_text(g_fb, 50, 63, C_W - 180, T(STR_SEARCH_PLACEHOLDER), P->text2, TYPE_BODY);
    }
    char cnt[48]; i18n_fmt_games_count(g_list_count, cnt, sizeof(cnt));
    draw_role_text(g_fb, C_W - 130, 65, 106, cnt, P->accent, TYPE_META);

    int ky = 106;
    draw_card(g_fb, P, 16, ky, 316, 196, 10, 0);
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 10; c++) {
            char ch = KBD_ROWS[r][c];
            const char *lbl; char one[2] = { ch, '\0' };
            if (ch == ' ') lbl = "CLR"; else if (ch == '_') lbl = "SPC";
            else if (ch == '<') lbl = "DEL"; else if (ch == '>') lbl = "OK"; else lbl = one;
            int bx = 24 + c * 30, by = ky + 12 + r * 44;
            int foc = (g_search_kbd_focus && g_search_kbd_r == r && g_search_kbd_c == c);
            int is_digit = (ch >= '0' && ch <= '9');
            int is_ctrl  = (ch == ' ' || ch == '_' || ch == '<' || ch == '>');
            uint16_t kbg = foc ? P->accent : (is_digit ? P->canvas : (is_ctrl ? P->surface : P->raised));
            fill_rounded(g_fb, bx, by, 26, 36, 2, kbg, 255);
            fill_rect(g_fb, bx + 2, by + 32, 22, 3, P->separator);
            if (foc) draw_focus_ring(g_fb, P, bx, by, 26, 36, 2, 1);
            TypoRole kr = is_ctrl ? TYPE_BADGE : TYPE_ACTION;
            int tw = typo_measure(kr, lbl);
            uint16_t kfg = foc ? P->on_accent : (is_digit ? P->text2 : (is_ctrl ? P->accent : P->text));
            draw_role_text(g_fb, bx + (26 - tw) / 2, by + 9, 24, lbl, kfg, kr);
            /* Slash inside digit '0' so it is NEVER confused with letter 'O' in Chakra Petch! */
            if (ch == '0') {
                for (int d = -3; d <= 3; d++) {
                    int px = bx + 13 - d, py = by + 18 + d;
                    if (px >= 0 && px < C_W && py >= 0 && py < C_H) g_fb[py * C_W + px] = kfg;
                }
            }
            hit_add(bx, by, 26, 36, HIT_SEARCH_KEY, r, c);
        }
    }

    int rx = 344, rw = C_W - rx - 16, rh = C_H - 38 - ky;
    draw_card(g_fb, P, rx, ky, rw, rh, 10, 0);
    if (g_list_count == 0) {
        draw_role_wrapped(g_fb, rx + 14, ky + 24, rw - 28, 3, T(STR_NO_SEARCH_RESULTS), P->text2, TYPE_BODY, ky, ky + rh);
        draw_secondary_btn(g_fb, P, rx + 14, ky + 96, rw - 28, 34, T(STR_CLEAR_SEARCH), !g_search_kbd_focus, 0);
    } else {
        int row_h = 42, vis = fit_rows(rh - 16, row_h, 4);
        if (vis < 1) vis = 1;
        if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
        if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;
        for (int i = 0; i < vis && g_st.scroll + i < g_list_count; i++) {
            int idx = g_st.scroll + i, gi = g_list_idx[idx];
            int ry = ky + 8 + i * (row_h + 4);
            int foc = (!g_search_kbd_focus && g_st.sel == idx);
            fill_rounded(g_fb, rx + 8, ry, rw - 16, row_h, 7, foc ? P->raised : P->canvas, 255);
            if (foc) draw_focus_ring(g_fb, P, rx + 8, ry, rw - 16, row_h, 7, 0);
            draw_game_art(g_fb, P, gi, RES_VAR_THUMB, rx + 13, ry + 5, 28, 32, 1);
            draw_role_text(g_fb, rx + 47, ry + 4, rw - 62, gm_title(gi), P->text, TYPE_META);
            char ssub[80];
            int is_rel = (g_search_rel && gi < g_list_cap && g_search_rel[gi]);
            const char *tag = gm_recent_rank(gi) > 0 ? (g_prefs.language == LANG_PT ? " · Jogado" : " · Played")
                            : is_rel                 ? (g_prefs.language == LANG_PT ? " · Relacionado" : " · Related")
                            : gm_has_ptbr(gi)        ? " · PT-BR"
                            : gm_is_masterpiece(gi)  ? (g_prefs.language == LANG_PT ? " · Obra-Prima" : " · Masterpiece") : "";
            snprintf(ssub, sizeof(ssub), "%s%s", gm_plat_name(gi), tag);
            draw_role_text(g_fb, rx + 47, ry + 23, rw - 62, ssub,
                           gm_recent_rank(gi) > 0 ? P->accent : (is_rel ? P->warning : (gm_has_ptbr(gi) ? P->positive : P->text2)), TYPE_BADGE);
            hit_add(rx + 8, ry, rw - 16, row_h, HIT_SEARCH_ROW, idx, 0);
        }
    }
    const char *confirm = g_search_kbd_focus ? T(STR_CONFIRM) : g_list_count ? T(STR_PLAY) : T(STR_CLEAR_SEARCH);
    if (g_search_kbd_focus) {
        int fy = C_H - 32;
        fill_rect(g_fb, 0, fy, C_W, 32, P->surface);
        int x = draw_action_hint(g_fb, P, 14, fy + 7, glyph_confirm(), confirm);
        if (g_list_count)
            x = draw_action_hint(g_fb, P, x, fy + 7, "START", g_prefs.language == LANG_PT ? "Resultados" : "Results");
        draw_action_hint(g_fb, P, x, fy + 7, glyph_back(), T(STR_BACK));
    } else {
        render_footer(P, confirm, g_list_count ? T(STR_GAME_DETAILS) : NULL, T(STR_SEARCH), T(STR_BACK));
    }
}

/* Live hot-reloadable Console Typography Selector (0=ChakraPetch, 1=Nunito, 2=GamePocket, 3=SourceSans3) */
static const char *curator_apply_font_style(int style) {
    int ok = 0;
    const char *used = "fallback";
    if (style == 0) {
        /* Curator OS v7 Dual-Font Editorial Pairing:
         * Display Headlines/Titles/Actions = Chakra Petch Bold (console identity)
         * Long-Form Editorial Body/Meta    = Source Sans 3 Regular (magazine readability) */
        ok = font_load_dual("SourceSans3-Regular.ttf", "ChakraPetch-Bold.ttf");
        if (!ok) ok = font_load_dual("ChakraPetch-Medium.ttf", "ChakraPetch-Bold.ttf");
        if (ok) used = "CuratorV7-Dual";
    } else if (style == 1) {
        ok = font_load_dual("alium_Nunito.ttf", "alium_Nunito.ttf");
        if (ok) used = "Nunito";
    } else if (style == 2) {
        ok = font_load_dual("GamePocket-Regular-ZeroKern.ttf", "GamePocket-Regular-ZeroKern.ttf");
        if (ok) used = "GamePocket";
    } else if (style == 3) {
        ok = font_load_dual("SourceSans3-Regular.ttf", "SourceSans3-Semibold.ttf");
        if (ok) used = "SourceSans3";
    }
    if (!ok) {
        if (font_load_dual("alium_Nunito.ttf", "alium_Nunito.ttf")) used = "Nunito";
        else if (font_load_dual("SourceSans3-Regular.ttf", "SourceSans3-Semibold.ttf")) used = "SourceSans3";
        else font_load_from_settings("alium_Nunito.ttf");
    }
    memset(g_ellip_cache, 0, sizeof(g_ellip_cache));
    layout_clear();
    g_home_dirty = 1;
    font_set_size(22);
    return used;
}

/* ---- SCREEN 9: SETTINGS (with Live RAM, 24h Logs, Font Style, Grid View & In-OS Hardware Utilities!) ---- */
#define SETTINGS_COUNT 27

static void trigger_safe_shutdown(const char *reason) {
    curator_prefs_save();
    char lf[512], ltmp[520];
    snprintf(lf, sizeof(lf), "%s/cubegm/frogui_launch.txt", SD_ROOT);
    snprintf(ltmp, sizeof(ltmp), "%s.tmp", lf);
    FILE *f = fopen(ltmp, "w");
    if (f) {
        fprintf(f, "standalone\n/mnt/sdcard/cubegm/shutdown.sh\n");
        fflush(f); fsync(fileno(f)); fclose(f);
        rename(ltmp, lf);
    }
    clog_write("INFO", "UTIL_LAUNCH shutdown.sh reason=%s batt=%d%% chg=%d",
               reason ? reason : "manual", hw_power_pct(), hw_power_is_charging());
    if (env_cb) env_cb(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
}

static void render_settings(const CuratorPalette *P) {
    int large = g_prefs.text_large;
    draw_role_text(g_fb, 16, 52, 260, T(STR_NAV_SETTINGS), P->text, TYPE_SECTION);

    /* Honest live instrumented RAM + 24h diagnostic log + live battery ADC readout */
    size_t own_kb = (g_cdb3.mem_index_bytes + g_cdb3.mem_dossier_bytes + g_cdb3.mem_exhibit_bytes +
                     g_res.mem_cover_bytes + g_res.mem_hero_bytes + g_res.mem_lightbox_bytes +
                     g_art_layout.alloc_bytes + g_ra.mem_bytes + sizeof(g_fb)) / 1024u;
    int log_files = 0; uint32_t log_bytes = 0;
    clog_get_stats(&log_files, &log_bytes);
    char info[160];
    if (hw_power_pct() >= 0) {
        snprintf(info, sizeof(info), "BAT: %d%%%s · RAM: %zu KB · %d %s · Logs: %d",
                 hw_power_pct(),
                 hw_power_is_charging() ? (g_prefs.language == LANG_PT ? " (Carreg.)" : " (Chg)") : "",
                 own_kb, gm_count(), g_prefs.language == LANG_PT ? "jogos" : "games", log_files);
    } else {
        snprintf(info, sizeof(info), "RAM: %zu KB · %d %s · Logs 24h: %d (%u KB)",
                 own_kb, gm_count(), g_prefs.language == LANG_PT ? "jogos" : "games",
                 log_files, (unsigned)((log_bytes + 1023u) / 1024u));
    }
    int iw = typo_measure(TYPE_BADGE, info);
    draw_role_text(g_fb, C_W - 18 - iw, 58, iw + 4, info, P->text2, TYPE_BADGE);

    int pt = (g_prefs.language == LANG_PT);
    const char *font_names_pt[4] = { "Console Gamer (Chakra)", "Portátil (Nunito)", "Retrô (GamePocket)", "Editorial (Source)" };
    const char *font_names_en[4] = { "Console Gamer (Chakra)", "Handheld (Nunito)", "Retro (GamePocket)", "Editorial (Source)" };
    const char *labels[SETTINGS_COUNT] = {
        pt ? "Emulação, Filtros & Atalhos"  : "Emulation, Filters & Hotkeys",
        T(STR_APPEARANCE), T(STR_ACCENT_THEME),
        pt ? "Fonte do Sistema"             : "System Font",
        T(STR_SCHEDULE), T(STR_LANGUAGE),
        T(STR_HIGH_CONTRAST), T(STR_TEXT_SIZE), T(STR_DENSITY),
        pt ? "Visualização de Console"      : "Console View Mode",
        T(STR_BACKGROUNDS),
        T(STR_REDUCE_MOTION), T(STR_UI_SOUNDS), T(STR_AMBIENT_MUSIC), T(STR_SWAP_AB),
        pt ? "Retomar último jogo ao ligar" : "Boot straight to last game",
        pt ? "Diário Gamer & Passaporte"    : "Gaming Journal & Passport",
        "RetroAchievements (Casual)",
        T(STR_MUSEUM_SHOWCASE),
        pt ? "Ajustar Relógio Offline"      : "Set Offline Clock",
        pt ? "Saúde & Logs (Últimas 24h)"   : "Health & Crash Logs (24h)",
        pt ? "Modo USB Live (Espelhar Mac)" : "USB Live Mode (Mac Mirror)",
        pt ? "USB MTP (Transferir Arquivos)" : "USB MTP (File Transfer)",
        T(STR_CLEAR_ART_CACHE),
        pt ? "Auto-desligar (inativo)"      : "Auto Power-Off (Idle)",
        pt ? "Copiloto (IA Offline)"        : "Co-Pilot (Offline AI)",
        T(STR_POWER_SHUTDOWN)
    };
    char vals[SETTINGS_COUNT][64];
    snprintf(vals[0], sizeof(vals[0]), "%s >", pt ? "Configurar" : "Configure");
    snprintf(vals[1], sizeof(vals[1]), "%s", g_prefs.appearance == APPEAR_DAY ? T(STR_DAY) : g_prefs.appearance == APPEAR_NIGHT ? T(STR_NIGHT) : T(STR_AUTOMATIC));
    snprintf(vals[2], sizeof(vals[2]), "%s%s",
             prog_palette_name(g_prefs.accent_theme % ACCENT_COUNT, pt),
             (g_prog.collector_unlocked < 5) ? (pt ? " (+temas)" : " (+unlocks)") : "");
    snprintf(vals[3], sizeof(vals[3]), "%s", (pt ? font_names_pt : font_names_en)[g_prefs.font_style % 4]);
    snprintf(vals[4], sizeof(vals[4]), "%02d:00 – %02d:00", g_prefs.auto_day_start, g_prefs.auto_night_start);
    snprintf(vals[5], sizeof(vals[5]), "%s", pt ? T(STR_LANG_NAME_PT) : T(STR_LANG_NAME_EN));
    snprintf(vals[6], sizeof(vals[6]), "%s", g_prefs.high_contrast ? T(STR_ON) : T(STR_OFF));
    snprintf(vals[7], sizeof(vals[7]), "%s", g_prefs.text_large ? T(STR_LARGE) : T(STR_STANDARD));
    snprintf(vals[8], sizeof(vals[8]), "%s", g_prefs.density_compact ? T(STR_COMPACT) : T(STR_STANDARD));
    snprintf(vals[9], sizeof(vals[9]), "%s", g_prefs.view_mode ? (pt ? "Grade de Capas" : "Cover Grid") : (pt ? "Lista + Preview" : "List + Preview"));
    snprintf(vals[10], sizeof(vals[10]), "%s", g_prefs.static_bg ? T(STR_STATIC) : T(STR_ARTWORK));
    snprintf(vals[11], sizeof(vals[11]), "%s", g_prefs.reduce_motion ? T(STR_ON) : T(STR_OFF));
    snprintf(vals[12], sizeof(vals[12]), "%s", g_prefs.ui_sounds ? T(STR_QUIET) : T(STR_OFF));
    snprintf(vals[13], sizeof(vals[13]), "%s", g_prefs.ambient_music ? T(STR_ON) : T(STR_OFF));
    /* Row 14 displays the current controller glyphs. */
    snprintf(vals[15], sizeof(vals[15]), "%s", g_prefs.auto_relaunch ? T(STR_ON) : T(STR_OFF));
    snprintf(vals[16], sizeof(vals[16]), "%s", pt ? "Abrir >" : "Open >");
    if (g_prefs.ra_enabled) {
        if (g_ra.profile_connected && g_ra.username[0])
            snprintf(vals[17], sizeof(vals[17]), "%s (%d)", g_ra.username, g_ra.verified_set_count);
        else
            snprintf(vals[17], sizeof(vals[17]), pt ? "Ligado (%d ROMs)" : "On (%d ROMs)", g_ra.verified_set_count);
    } else {
        snprintf(vals[17], sizeof(vals[17]), "%s", T(STR_OFF));
    }
    snprintf(vals[18], sizeof(vals[18]), "%s", pt ? "Iniciar >" : "Launch >");
    snprintf(vals[19], sizeof(vals[19]), "%s", pt ? "Ajustar >" : "Set >");
    snprintf(vals[20], sizeof(vals[20]), "%d %s >", log_files, pt ? "arq." : "files");
    snprintf(vals[21], sizeof(vals[21]), "%s >",
             strcmp(g_usb_state, "connected") == 0 ? (pt ? "Conectado" : "Connected") :
             strcmp(g_usb_state, "ready") == 0     ? (pt ? "Ativo" : "Active") :
             strcmp(g_usb_state, "waiting") == 0   ? (pt ? "Iniciando" : "Starting") :
                                                     (pt ? "Desligado" : "Off"));
    snprintf(vals[22], sizeof(vals[22]), "MTP >");
    snprintf(vals[23], sizeof(vals[23]), ">");
    if (g_prefs.auto_poweroff_min <= 0) snprintf(vals[24], sizeof(vals[24]), "%s", T(STR_OFF));
    else snprintf(vals[24], sizeof(vals[24]), "%d min", g_prefs.auto_poweroff_min);
    snprintf(vals[25], sizeof(vals[25]), "%s", couch_mode_label(g_prefs.couch_friend_mode, pt));
    snprintf(vals[26], sizeof(vals[26]), ">");

    int by = 86, bh = C_H - 38 - by, row_h = large ? 42 : 36;
    int vis = fit_rows(bh, row_h, 4); if (vis < 1) vis = 1;
    if (g_st.sel < g_st.scroll) g_st.scroll = g_st.sel;
    if (g_st.sel >= g_st.scroll + vis) g_st.scroll = g_st.sel - vis + 1;

    for (int i = 0; i < vis && g_st.scroll + i < SETTINGS_COUNT; i++) {
        int idx = g_st.scroll + i, ry = by + i * (row_h + 4);
        int foc = (g_st.focus_zone == 1 && g_st.sel == idx);
        fill_rect(g_fb, 16, ry, C_W - 38, row_h, foc ? P->raised : P->canvas);
        fill_rect(g_fb, 16, ry + row_h - 1, C_W - 38, 1, P->separator);
        if (foc) draw_focus_ring(g_fb, P, 16, ry, C_W - 38, row_h, 0, 0);
        if (idx == 14) {
            int vx = C_W - 32 - 58 - typo_measure(TYPE_META, T(STR_CONFIRM)) - typo_measure(TYPE_META, T(STR_BACK));
            int vy = ry + (row_h - 18) / 2;
            draw_role_text(g_fb, 30, ry + (large ? 9 : 7), vx - 44, labels[idx], foc ? P->text : P->text2, TYPE_ACTION);
            int next = draw_action_hint(g_fb, P, vx, vy, glyph_confirm(), T(STR_CONFIRM));
            draw_action_hint(g_fb, P, next, vy, glyph_back(), T(STR_BACK));
            hit_add(16, ry, C_W - 38, row_h, HIT_SETTING_ROW, idx, 0);
            continue;
        }
        int vw = typo_measure(TYPE_ACTION, vals[idx]);
        if (vw > 232) vw = 232;
        int vx = C_W - 32 - vw;
        draw_role_text(g_fb, 30, ry + (large ? 9 : 7), vx - 44, labels[idx], foc ? P->text : P->text2, TYPE_ACTION);
        draw_role_text(g_fb, vx, ry + (large ? 9 : 7), vw + 4, vals[idx], foc ? P->accent : P->text, TYPE_ACTION);
        hit_add(16, ry, C_W - 38, row_h, HIT_SETTING_ROW, idx, 0);
    }
    draw_scrollbar(g_fb, P, C_W - 14, by, bh, g_st.scroll, SETTINGS_COUNT, vis);
    render_footer(P, T(STR_CONFIRM), NULL, T(STR_SEARCH), T(STR_BACK));
}

/* ---- OVERLAYS ---- */
static void render_letter_picker(const CuratorPalette *P) {
    modal_scrim(g_fb, P, P->is_hc ? 230 : 165);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 420, mh = 256, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 12, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);
    draw_role_text(g_fb, mx + 18, my + 12, mw - 36, T(STR_JUMP_TO_LETTER), P->text, TYPE_SECTION);

    for (int i = 0; i < 27; i++) {
        int r = i / 7, c = i % 7, bx = mx + 18 + c * 56, by = my + 48 + r * 48;
        char lbl[2] = { i == 0 ? '#' : (char)('A' + i - 1), '\0' };
        int avail = g_letter_present[i], foc = (g_letter_picker_sel == i);
        fill_rounded(g_fb, bx, by, 48, 40, 8, foc ? P->accent : (avail ? P->raised : P->canvas), 255);
        stroke_rounded(g_fb, bx, by, 48, 40, 8, 1, avail ? P->border : P->separator);
        if (foc) draw_focus_ring(g_fb, P, bx, by, 48, 40, 8, 1);
        int tw = typo_measure(TYPE_ACTION, lbl);
        draw_role_text(g_fb, bx + (48 - tw) / 2, by + 9, 44, lbl, foc ? P->on_accent : (avail ? P->text : P->disabled), TYPE_ACTION);
        if (avail) hit_add(bx, by, 48, 40, HIT_LETTER_CELL, i, 0);
    }
}

static void render_switcher_modal(const CuratorPalette *P) {
    if (g_switcher_cnt <= 0) return;
    modal_scrim(g_fb, P, P->is_hc ? 240 : 185);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 584, mh = 292, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);
    draw_role_text(g_fb, mx + 20, my + 12, 300, T(STR_QUICK_SWITCHER), P->text, TYPE_SECTION);

    int vis = (g_switcher_cnt < 3) ? g_switcher_cnt : 3;
    int first = (g_switcher_sel >= vis) ? g_switcher_sel - vis + 1 : 0;
    int gap = 12, cw = (mw - 40 - gap * (vis - 1)) / vis, cy = my + 48, ch = 196;
    for (int k = 0; k < vis && first + k < g_switcher_cnt; k++) {
        int idx = first + k, gi = g_switcher_games[idx];
        int cx = mx + 20 + k * (cw + gap), foc = (idx == g_switcher_sel);
        draw_card(g_fb, P, cx, cy, cw, ch, 10, foc);
        if (foc) draw_focus_ring(g_fb, P, cx, cy, cw, ch, 10, 0);
        draw_game_art(g_fb, P, gi, RES_VAR_CARD, cx + 10, cy + 10, cw - 20, 118, 0);
        draw_role_text(g_fb, cx + 10, cy + 136, cw - 20, gm_title(gi), P->text, TYPE_META);
        draw_role_text(g_fb, cx + 10, cy + 156, cw - 20, gm_plat_name(gi), P->text2, TYPE_BADGE);
        draw_role_text(g_fb, cx + 10, cy + 174, cw - 20, gm_has_savestate(gi) ? T(STR_SESSION_SAVED) : T(STR_PLAY),
                       gm_has_savestate(gi) ? P->positive : P->accent, TYPE_BADGE);
        hit_add(cx, cy, cw, ch, HIT_SWITCHER_ROW, idx, 0);
    }
    char hint[120];
    snprintf(hint, sizeof(hint), "%s: %s  ·  Y: %s  ·  %s: %s", glyph_confirm(), T(STR_PLAY),
             T(STR_GAME_DETAILS), glyph_back(), T(STR_BACK));
    draw_role_text(g_fb, mx + 20, my + mh - 30, mw - 40, hint, P->text2, TYPE_META);
}

static void render_error_modal(const CuratorPalette *P) {
    modal_scrim(g_fb, P, P->is_hc ? 240 : 180);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 460, mh = 180, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 12, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);
    fill_rounded(g_fb, mx, my, 6, mh, 3, P->error, 255);
    const char *t = (g_error_modal == 1) ? T(STR_STORAGE_DISCONNECTED) : T(STR_SAVE_INCOMPATIBLE);
    const char *d = (g_error_modal == 1) ? T(STR_STORAGE_DISCONNECTED_DESC) : T(STR_SAVE_INCOMPATIBLE_DESC);
    const char *a = (g_error_modal == 1) ? T(STR_RETRY_STORAGE) : T(STR_LAUNCH_NORMAL);
    /* Codes 3 and 4: the card is fine, one file is missing. Say which, and do not offer "Retry storage". */
    int file_missing = (g_error_modal == 3 || g_error_modal == 4);
    int pt = (g_prefs.language == LANG_PT);
    if (g_error_modal == 3) {
        t = pt ? "Arquivo do jogo não encontrado" : "Game file not found";
        d = pt ? "A ROM deste jogo não está no cartão SD. Confira a pasta roms ou reconstrua a biblioteca no Studio."
               : "This game's ROM is not on the SD card. Check the roms folder or rebuild the library in Studio.";
    } else if (g_error_modal == 4) {
        t = pt ? "Emulador não encontrado" : "Emulator core not found";
        d = pt ? "O núcleo deste console não está em cubegm/cores no cartão SD."
               : "The core for this console is missing from cubegm/cores on the SD card.";
    }
    draw_role_text(g_fb, mx + 24, my + 18, mw - 40, t, P->error, TYPE_SECTION);
    draw_role_wrapped(g_fb, mx + 24, my + 50, mw - 40, 3, d, P->text, TYPE_BODY, my + 46, my + mh - 54);
    if (file_missing) {
        draw_primary_btn(g_fb, P, mx + 24, my + mh - 50, 210, 34, T(STR_BACK), 1, 0);
        hit_add(mx + 24, my + mh - 50, 210, 34, HIT_ERROR_BTN, 1, 0);
        return;
    }
    draw_primary_btn(g_fb, P, mx + 24, my + mh - 50, 210, 34, a, 1, 0);
    hit_add(mx + 24, my + mh - 50, 210, 34, HIT_ERROR_BTN, 0, 0);
    draw_secondary_btn(g_fb, P, mx + 246, my + mh - 50, 140, 34, T(STR_BACK), 0, 0);
    hit_add(mx + 246, my + mh - 50, 140, 34, HIT_ERROR_BTN, 1, 0);
}

static void render_usb_modal(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    int conn = (strcmp(g_usb_state, "connected") == 0);
    int ready = (strcmp(g_usb_state, "ready") == 0);
    int on = (conn || ready || strcmp(g_usb_state, "waiting") == 0);

    modal_scrim(g_fb, P, P->is_hc ? 235 : 185);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);
    int mw = 520, mh = 286, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);
    fill_rounded(g_fb, mx, my, 6, mh, 3, conn ? P->positive : (on ? P->accent : P->border), 255);

    draw_role_text(g_fb, mx + 24, my + 18, mw - 140,
                   pt ? "Modo USB Ativo · R36HD Live" : "USB Mode Active · R36HD Live",
                   P->text, TYPE_SECTION);

    const char *badge = conn  ? (pt ? "CONECTADO AO MAC" : "CONNECTED TO MAC")
                      : ready ? (pt ? "AGUARDANDO MAC" : "WAITING FOR MAC")
                      : on    ? (pt ? "INICIANDO..." : "STARTING...")
                              : (pt ? "DESLIGADO" : "OFF");
    int bw = typo_measure(TYPE_BADGE, badge) + 18;
    fill_rounded(g_fb, mx + mw - 20 - bw, my + 18, bw, 24, 6,
                 conn ? P->positive : (on ? P->accent : P->raised), 255);
    draw_role_text(g_fb, mx + mw - 11 - bw, my + 22, bw - 12, badge,
                   (conn || on) ? P->on_accent : P->text2, TYPE_BADGE);

    const char *desc = conn
        ? (pt ? "Espelhamento de tela ao vivo e controle remoto pelo Mac (R36HD Studio) estão ativos. Você pode fechar esta janela com B e navegar normalmente pelo Curator OS!"
              : "Live screen mirroring and remote control from Mac (R36HD Studio) are active. Press B to close this window and browse Curator OS normally!")
        : on
        ? (pt ? "Conecte um cabo USB-C de dados na porta DATA/OTG do R36HD ao seu Mac e abra a aba 'R36HD Ao Vivo' no R36HD Studio. O cartão SD permanece montado e seguro."
              : "Plug a USB-C data cable into the R36HD DATA/OTG port and your Mac, then open 'Live R36HD' in R36HD Studio. The SD card stays safely mounted.")
        : (pt ? "A ponte USB Live está desligada (porta USB em modo Host para controles externos). Pressione A para ativar o Modo USB Live."
              : "USB Live Bridge is off (USB port in Host mode for external controllers). Press A to enable USB Live Mode.");

    draw_role_wrapped(g_fb, mx + 24, my + 58, mw - 48, 4, desc, P->text, TYPE_BODY, my + 54, my + 186);

    char tech[128];
    snprintf(tech, sizeof(tech), "USB-C Direto · 169.254.99.2 · 480 Mbps · %s",
             pt ? "SD Montado · Sem Reinício" : "SD Mounted · No Reboot");
    fill_rounded(g_fb, mx + 24, my + 184, mw - 48, 30, 8, P->raised, 255);
    draw_role_text(g_fb, mx + 36, my + 191, mw - 72, tech, P->text2, TYPE_META);

    draw_primary_btn(g_fb, P, mx + 24, my + mh - 52, 230, 36,
                     on ? (pt ? "X: Desligar USB Live" : "X: Turn Off USB Live")
                        : (pt ? "A: Ativar Modo USB"   : "A: Enable USB Mode"), 1, 0);
    draw_secondary_btn(g_fb, P, mx + 268, my + mh - 52, 228, 36,
                       pt ? "B: Voltar ao Sistema" : "B: Back to OS", 0, 0);
}

static void render_mtp_splash(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);
    int mw = 520, mh = 230, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 16, 0);
    fill_rounded(g_fb, mx, my, 8, mh, 4, P->accent, 255);
    draw_role_text(g_fb, mx + 28, my + 28, mw - 56,
                   pt ? "Modo USB MTP Ativo" : "USB MTP Mode Active", P->accent, TYPE_HERO_TITLE);
    draw_role_wrapped(g_fb, mx + 28, my + 76, mw - 56, 4,
                      pt ? "O R36HD está pronto para transferência de arquivos via USB-C (MTP) com o cartão SD montado.\n\nDesconecte o cabo ou pressione B no aparelho para voltar ao Curator OS."
                         : "R36HD is ready for USB-C file transfer (MTP) with the SD card safely mounted.\n\nUnplug the cable or press B on the handheld to return to Curator OS.",
                      P->text, TYPE_BODY, my + 72, my + mh - 20);
}

/* ---- Deep Emulation, Filters, Save States, RPG Turbo & Per-Console Core Modal (v5.5) ---- */
#define EMU_MODAL_COUNT 20
static const int g_emu_modal_plats[9] = { 0, 1, 2, 3, 4, 5, 6, 9, 10 }; /* snes, sega, gba, gb, SMS, gg, nes, ps1, arcade */

static void render_emu_modal(const CuratorPalette *P) {
    int pt = (g_prefs.language == LANG_PT);
    modal_scrim(g_fb, P, P->is_hc ? 240 : 195);
    hit_add(0, 0, C_W, C_H, HIT_MODAL_CLOSE, 0, 0);

    int mw = 596, mh = 436, mx = (C_W - mw) / 2, my = (C_H - mh) / 2;
    draw_card(g_fb, P, mx, my, mw, mh, 14, 0);
    hit_add(mx, my, mw, mh, HIT_NONE, 0, 0);

    draw_role_text(g_fb, mx + 18, my + 12, mw - 36,
                   pt ? "Emulação, Filtros & Atalhos" : "Emulation, Filters & Hotkeys",
                   P->accent, TYPE_SECTION);

    /* Quick hotkey summary bar right under title */
    char guide[160];
    snprintf(guide, sizeof(guide),
             pt ? "Menu: %s  ·  Turbo RPG: %s  ·  Rewind: SEL+B"
                : "Menu: %s  ·  RPG Turbo: %s  ·  Rewind: SEL+B",
             emu_hotkey_label(g_prefs.emu_menu_hotkey, pt),
             g_prefs.emu_r2_turbo ? "R2 / SEL+R1" : "SEL+R1");
    draw_role_text(g_fb, mx + 18, my + 38, mw - 36, guide, P->text2, TYPE_META);
    fill_rect(g_fb, mx + 14, my + 58, mw - 28, 1, P->separator);

    const char *labels[EMU_MODAL_COUNT];
    char vals[EMU_MODAL_COUNT][80];

    labels[0] = pt ? "Abrir Menu no Jogo"          : "In-Game Menu Hotkey";
    labels[1] = pt ? "Turbo RPG (Fast-Forward)"    : "RPG Turbo (Fast-Forward)";
    labels[2] = pt ? "Turbo RPG em 1 botão (R2)"   : "1-Button RPG Turbo (R2)";
    labels[3] = pt ? "Rewind (Voltar no tempo)"    : "Rewind (Hold SEL+B)";
    labels[4] = pt ? "Auto-Save & Continuar"       : "Auto-Save & Resume";
    labels[5] = pt ? "Filtro de Vídeo (Escala)"    : "Video Scale Filter";
    labels[6] = pt ? "Nitidez por Hardware (HW)"   : "Hardware Edge-Sharpen";
    labels[7] = pt ? "Proporção da Tela"           : "Aspect Ratio";
    labels[8] = pt ? "Mostrar FPS no Jogo"         : "Show In-Game FPS";
    labels[9] = pt ? "Áudio Mono (Alto-falante)"   : "Mono Audio (Speaker)";
    labels[10] = pt ? "Buffer de Áudio (Anti-estalo)" : "Audio Buffer (Anti-Crackle)";

    snprintf(vals[0], sizeof(vals[0]), "%s", emu_hotkey_label(g_prefs.emu_menu_hotkey, pt));
    snprintf(vals[1], sizeof(vals[1]), "%s", g_prefs.emu_ff_enabled ? (pt ? "Ligado (5x-10x)" : "On (5x-10x)") : T(STR_OFF));
    snprintf(vals[2], sizeof(vals[2]), "%s", g_prefs.emu_r2_turbo ? (pt ? "Ligado (8/16-bit)" : "On (8/16-bit)") : T(STR_OFF));
    snprintf(vals[3], sizeof(vals[3]), "%s", g_prefs.emu_rewind_enabled ? T(STR_ON) : T(STR_OFF));
    snprintf(vals[4], sizeof(vals[4]), "%s", g_prefs.emu_autosave ? (pt ? "Ligado (Slot 99)" : "On (Slot 99)") : T(STR_OFF));
    snprintf(vals[5], sizeof(vals[5]), "%s", emu_filter_label(g_prefs.emu_scale_filter, pt));
    snprintf(vals[6], sizeof(vals[6]), "%d / 10%s", g_prefs.emu_sharpness, g_prefs.emu_sharpness == 0 ? (pt ? " (Suave)" : " (Soft)") : "");
    snprintf(vals[7], sizeof(vals[7]), "%s", emu_aspect_label(g_prefs.emu_aspect_mode, pt));
    snprintf(vals[8], sizeof(vals[8]), "%s", g_prefs.emu_show_fps ? T(STR_ON) : T(STR_OFF));
    snprintf(vals[9], sizeof(vals[9]), "%s", g_prefs.emu_audio_mono ? (pt ? "Mono" : "Mono") : (pt ? "Estéreo" : "Stereo"));
    snprintf(vals[10], sizeof(vals[10]), "%d frames", g_prefs.emu_audio_buf);

    char plat_lbls[9][64];
    for (int p = 0; p < 9; p++) {
        int pidx = g_emu_modal_plats[p];
        const PlatformInfo *pi = db_platform_info_idx((uint8_t)pidx);
        const EmuPlatCores *pc = emu_find_plat_cores(pi->id);
        snprintf(plat_lbls[p], sizeof(plat_lbls[p]), "%s %s",
                 pt ? "Emulador:" : "Core:", pt ? pi->name_pt : pi->name_en);
        labels[11 + p] = plat_lbls[p];
        int ci = g_prefs.emu_core_idx[pidx];
        const char *so = pi->core_so;
        if (pc && ci >= 0 && ci < pc->count) so = pc->choices[ci].so_name;
        snprintf(vals[11 + p], sizeof(vals[11 + p]), "%s", emu_core_pretty_label(pi->id, so, pt));
    }

    int list_y = my + 66, list_h = mh - 102, row_h = 34, stride = 38;
    int vis = list_h / stride;
    if (vis < 1) vis = 1;
    if (g_emu_modal_sel < 0) g_emu_modal_sel = 0;
    if (g_emu_modal_sel >= EMU_MODAL_COUNT) g_emu_modal_sel = EMU_MODAL_COUNT - 1;
    if (g_emu_modal_sel < g_emu_modal_scroll) g_emu_modal_scroll = g_emu_modal_sel;
    if (g_emu_modal_sel >= g_emu_modal_scroll + vis) g_emu_modal_scroll = g_emu_modal_sel - vis + 1;

    for (int i = 0; i < vis && g_emu_modal_scroll + i < EMU_MODAL_COUNT; i++) {
        int idx = g_emu_modal_scroll + i;
        int ry = list_y + i * stride;
        int foc = (g_emu_modal_sel == idx);
        fill_rounded(g_fb, mx + 14, ry, mw - 38, row_h, 8, foc ? P->raised : P->canvas, 255);
        if (foc) draw_focus_ring(g_fb, P, mx + 14, ry, mw - 38, row_h, 8, 0);
        draw_role_text(g_fb, mx + 26, ry + 7, 290, labels[idx], P->text, TYPE_ACTION);
        int vw = typo_measure(TYPE_ACTION, vals[idx]);
        if (vw > mw - 340) vw = mw - 340;
        draw_role_text(g_fb, mx + mw - 34 - vw, ry + 7, vw + 4, vals[idx], foc ? P->accent : P->text2, TYPE_ACTION);
        hit_add(mx + 14, ry, mw - 38, row_h, HIT_EMU_ROW, idx, 0);
    }
    draw_scrollbar(g_fb, P, mx + mw - 14, list_y, list_h, g_emu_modal_scroll, EMU_MODAL_COUNT, vis);

    char fh[96];
    snprintf(fh, sizeof(fh),
             pt ? "←/→ ou %s Alterar  ·  %s Fechar e Salvar" : "←/→ or %s Change  ·  %s Save & Close",
             glyph_confirm(), glyph_back());
    draw_role_text(g_fb, mx + 18, my + mh - 26, mw - 36, fh, P->text2, TYPE_META);
}

static void act_apply_emu_option(int idx, int dir) {
    if (idx == 0)      g_prefs.emu_menu_hotkey = (g_prefs.emu_menu_hotkey + dir + 4) % 4;
    else if (idx == 1) g_prefs.emu_ff_enabled = !g_prefs.emu_ff_enabled;
    else if (idx == 2) g_prefs.emu_r2_turbo = !g_prefs.emu_r2_turbo;
    else if (idx == 3) g_prefs.emu_rewind_enabled = !g_prefs.emu_rewind_enabled;
    else if (idx == 4) { g_prefs.emu_autosave = !g_prefs.emu_autosave; g_home_dirty = 1; }
    else if (idx == 5) g_prefs.emu_scale_filter = (g_prefs.emu_scale_filter + dir + 3) % 3;
    else if (idx == 6) {
        int s = g_prefs.emu_sharpness + dir * 2;
        if (s < 0) s = 10; else if (s > 10) s = 0;
        g_prefs.emu_sharpness = s;
    }
    else if (idx == 7) g_prefs.emu_aspect_mode = (g_prefs.emu_aspect_mode + dir + 3) % 3;
    else if (idx == 8) g_prefs.emu_show_fps = !g_prefs.emu_show_fps;
    else if (idx == 9) g_prefs.emu_audio_mono = !g_prefs.emu_audio_mono;
    else if (idx == 10) {
        static const int bufs[4] = { 5, 8, 10, 12 };
        int bi = 1;
        for (int k = 0; k < 4; k++) if (bufs[k] == g_prefs.emu_audio_buf) { bi = k; break; }
        g_prefs.emu_audio_buf = bufs[(bi + dir + 4) % 4];
    }
    else if (idx >= 11 && idx < EMU_MODAL_COUNT) {
        int pidx = g_emu_modal_plats[idx - 11];
        const PlatformInfo *pi = db_platform_info_idx((uint8_t)pidx);
        const EmuPlatCores *pc = emu_find_plat_cores(pi->id);
        if (pc && pc->count > 1) {
            int cur = g_prefs.emu_core_idx[pidx];
            for (int step = 1; step <= pc->count; step++) {
                int cand = (cur + dir * step + pc->count * 4) % pc->count;
                if (emu_core_file_exists(pc->choices[cand].so_name)) {
                    g_prefs.emu_core_idx[pidx] = cand;
                    break;
                }
            }
        }
    }
    curator_prefs_save();
    emu_sync_frogui_settings(g_prefs.emu_scale_filter);
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

static void act_apply_det_more(int gi, int row, int dir) {
    if (gi < 0 || gi >= gm_count()) return;
    int pt = (g_prefs.language == LANG_PT);
    const Cdb3Dossier *d = cdb3_get_dossier(gi);
    const char *rom_mnt = gm_active_rom_path(gi, d);
    DetMoreRowKind row_kinds[DET_MORE_MAX];
    int total_more = det_build_more_rows(gi, row_kinds, DET_MORE_MAX);
    if (row < 0 || row >= total_more) return;
    DetMoreRowKind rk = row_kinds[row];

    if (rk == DET_MORE_SAVESTATE) {
        if (g_det_save_info.has_autosave && rom_mnt[0]) {
            if (emu_archive_autosave(rom_mnt)) {
                emu_scan_savestates(rom_mnt, &g_det_save_info);
                gm_set_savestate(gi, g_det_save_info.has_autosave || g_det_save_info.manual_count > 0);
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                show_toast(pt ? "Auto-Save arquivado (.bak) · Próximo início do zero!"
                              : "Auto-Save archived (.bak) · Next launch starts fresh!");
            }
        } else {
            show_toast(pt ? "Abra o jogo e use o Menu para criar Save States"
                          : "Launch game and open Menu to create Save States");
        }
    } else if (rk == DET_MORE_RA) {
        const RaIndexRec *ra_r = ra_lookup_game(gi);
        if (ra_r && ra_r->ra_game_id > 0) {
            open_ra_panel(gi);
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        } else if (ra_r && (ra_r->flags & RA_FLAG_DIFF_ROM_NEEDED)) {
            show_toast(pt ? "Hash da ROM difere do RA oficial (outra revisão necessária)"
                          : "Installed ROM hash differs from official RA set");
        } else {
            show_toast(pt ? "Conecte o SD no R36HD Studio para verificar o hash desta ROM"
                          : "Connect SD in R36HD Studio to verify this ROM hash");
        }
    } else if (rk == DET_MORE_CORE) {
        const EmuPlatCores *pc = emu_find_plat_cores(gm_plat_id(gi));
        if (!pc || pc->count <= 1) {
            show_toast(pt ? "Apenas 1 emulador disponível para este console" : "Only 1 core available for this console");
            return;
        }
        EmuGameOverride *ovr = emu_get_override(gm_id(gi), 1);
        if (!ovr) return;
        int cur = -1; /* -1 = platform default */
        if (ovr->core_so[0]) {
            for (int i = 0; i < pc->count; i++)
                if (strcmp(pc->choices[i].so_name, ovr->core_so) == 0) { cur = i; break; }
        }
        int total = pc->count + 1;
        for (int step = 1; step <= total; step++) {
            int nxt = ((cur + 1) + dir * step + total * 4) % total - 1;
            if (nxt < 0) {
                ovr->core_so[0] = '\0';
                break;
            } else if (emu_core_file_exists(pc->choices[nxt].so_name)) {
                snprintf(ovr->core_so, sizeof(ovr->core_so), "%s", pc->choices[nxt].so_name);
                break;
            }
        }
        emu_save_overrides();
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    } else if (rk == DET_MORE_FILTER) {
        EmuGameOverride *ovr = emu_get_override(gm_id(gi), 1);
        if (ovr) {
            ovr->scale_filter = ((ovr->scale_filter + 1) + dir + 4) % 4 - 1;
            emu_save_overrides();
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
    } else if (rk == DET_MORE_ASPECT) {
        EmuGameOverride *ovr = emu_get_override(gm_id(gi), 1);
        if (ovr) {
            ovr->aspect_mode = ((ovr->aspect_mode + 1) + dir + 4) % 4 - 1;
            emu_save_overrides();
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
    } else if (rk == DET_MORE_STATUS) {
        gm_set_status(gi, (gm_status(gi) + dir + 4) % 4);
        db_save_user_status();
        g_list_dirty = 1;
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    } else if (rk == DET_MORE_RATING) {
        JournalEntry *je = journal_get(gm_id(gi), 1);
        if (je) { je->stars = (uint8_t)((je->stars + dir + 6) % 6); journal_save(SD_ROOT); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
    } else if (rk == DET_MORE_VERSION_EXP) {
        if (dir < 0 && gm_has_ptbr(gi)) {
            gm_set_prefer_orig(gi, !gm_prefer_orig(gi));
            db_save_user_status();
            emu_scan_savestates(gm_active_rom_path(gi, d), &g_det_save_info);
            gm_set_savestate(gi, g_det_save_info.has_autosave || g_det_save_info.manual_count > 0);
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            show_toast(gm_active_edition(gi, d));
        } else if (cdb3_count_port_relations(d) > 0 || !gm_has_ptbr(gi)) {
            open_version_explorer(gi);
        } else {
            gm_set_prefer_orig(gi, !gm_prefer_orig(gi));
            db_save_user_status();
            emu_scan_savestates(gm_active_rom_path(gi, d), &g_det_save_info);
            gm_set_savestate(gi, g_det_save_info.has_autosave || g_det_save_info.manual_count > 0);
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            show_toast(gm_active_edition(gi, d));
        }
    } else if (rk == DET_MORE_SHELF) {
        act_toggle_shelf_pin(gi);
    } else if (rk == DET_MORE_JOURNAL_NOTE) {
        open_journal_note_editor(gi);
    } else if (rk == DET_MORE_SECRETS) {
        open_secrets_drawer(gi);
    } else if (rk == DET_MORE_HIDE) {
        gm_set_hidden(gi, !gm_hidden(gi)); db_save_hidden_and_shelf(); db_rebuild_platform_cache(); g_list_dirty = 1;
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        show_toast(gm_hidden(gi) ? (pt ? "Jogo ocultado da Biblioteca" : "Hidden from Library")
                                 : (pt ? "Jogo visível novamente" : "Visible in Library again"));
    } else if (rk == DET_MORE_COUCH_ORACLE) {
        v8_oracle_open(gi, 0);
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    }
}

/* ---- Unified Application Actions (Controller == Click, ZERO Divergence!) ---- */
static void act_toggle_favorite(int gi) {
    if (gi < 0 || gi >= gm_count()) return;
    int nv = !gm_fav(gi);
    gm_set_fav(gi, nv);
    g_home_dirty = 1;
    g_list_dirty = 1;
    db_save_user_status();
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    show_toast(nv ? (g_prefs.language == LANG_PT ? "Adicionado aos favoritos" : "Added to favorites")
                  : (g_prefs.language == LANG_PT ? "Removido dos favoritos"   : "Removed from favorites"));
}

static void launch_attract_mode_now(void);

static void act_open_exhibit(int ei) {
    if (!g_cdb3.loaded || ei < 0 || (uint32_t)ei >= g_cdb3.exhibit_count) return;
    if (g_st.screen == SCR_ARTICLE) article_save_reading_progress(1);
    (void)cdb3_get_exhibit_body(ei);   /* read here, in input handling: render_article never touches the card */
    g_article_scroll_px = 0;
    g_article_return_px = -1;
    g_article_restore_pending = 1;
    g_article_game_sel = 0;
    ui_trigger_transition(1);
    curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
    nav_push(SCR_ARTICLE, ei);
}

static void act_open_series(int si) {
    if (si < 0 || si >= g_series_count) return;
    ui_trigger_transition(1);
    curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
    nav_push(SCR_SERIES_DETAIL, si);
}

static void act_open_details_tab(int gi, int tab) {
    if (gi < 0 || gi >= gm_count()) return;
    const Cdb3Dossier *d = cdb3_get_dossier(gi); /* read here, in input handling: render_details never touches the card */
    (void)csp_secrets_prepare(gm_id(gi));
    gm_probe_save_state(gi, NULL, 0);
    emu_scan_savestates(gm_active_rom_path(gi, d), &g_det_save_info);
    if (g_det_save_info.has_autosave || g_det_save_info.manual_count > 0)
        gm_set_savestate(gi, 1);
    gm_scan_user_screenshots(gi);
    ui_trigger_transition(1);
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    nav_push(SCR_DETAILS, gi);
    g_st.sub_tab = tab;
    g_st.focus_zone = (tab == 0) ? 1 : 3;
    g_details_scroll_px = 0;
    g_det_about_sel = -1;
}

static void copilot_dossier(int gi) {
    if (gi < 0 || gi >= gm_count()) return;
    g_st.oracle_return = g_v8_oracle_gi + 1;
    v8_oracle_close();
    act_open_details_tab(gi, 0);
}

static void restore_copilot(void) {
    /* Avoid resuming a different Co-Pilot opened inside the new dossier. */
    int origin = g_st.oracle_return - 1;
    g_st.oracle_return = 0;
    if (g_v8_oracle_gi != origin || !gm_avail(origin)) return;
    g_v8_oracle_open = 1;
    if (g_v8_oracle_tab == 3 && !g_v8_oracle_reply[0]) v8_oracle_generate_pitch();
}

static void act_open_random_series(int target_si) {
    if (g_series_count <= 0) return;
    if (target_si < 0 || target_si >= g_series_count) target_si = g_random_series_idx;
    g_random_series_idx = pick_random_series(target_si);
    if (g_st.screen == SCR_SERIES_DETAIL) {
        g_st.param = target_si;
        g_st.sub_tab = 0;
        g_st.sel = 0;
        g_st.scroll = 0;
        g_input_lock_frames = 3;
        ui_trigger_transition(1);
        curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
    } else {
        act_open_series(target_si);
    }
}

static void act_activate_home_item(int ri, int col) {
    if (ri < 0 || ri >= g_home_row_cnt) return;
    const HomeRow *row = &g_home_rows[ri];
    g_st.focus_zone = 1; g_st.sel = ri;
    if (col >= 0 && col < row->count) g_home_row_sel[ri] = col;

    if (row->kind == HROW_HERO && col >= 0 && col < row->count) {
        attempt_launch_game(row->items[col]);
    } else if (row->kind == HROW_SPOTLIGHT && row->spotlight_gi >= 0) {
        if (col == 0) attempt_launch_game(row->spotlight_gi);
        else          act_open_details_tab(row->spotlight_gi, 1);
    } else if (row->kind == HROW_GAME_SHELF && col >= 0 && col < row->count) {
        attempt_launch_game(row->items[col]);
    } else if (row->kind == HROW_JOURNEY_SHELF && col >= 0 && col < row->count) {
        int gi = row->items[col];
        const CspJourneyHdr *jh = csp_journey_hdr(row->spotlight_gi);
        if (jh && gi >= 0 && gi < gm_count()) {
            if (user_journey_advance_state(csp_journey_str(jh->id_off), gm_id(gi), JSTEP_READ, 1))
                g_home_dirty = 1;
        }
        act_open_details_tab(gi, 0);
    } else if (row->kind == HROW_VAULT_PORTALS && col >= 0 && col < row->count) {
        switch (col) {
            case HOME_MYSTERY:
                if (v6_disc_radar_count()) act_open_fm_session(0);
                else open_mystery_modal();
                break;
            case HOME_VAULT: act_open_radar(0); break;
            case HOME_MUSEUM: vault_open_museum(); break;
            case HOME_COPILOT:
                if (g_home_rows[0].kind == HROW_HERO)
                    v8_oracle_open(g_home_rows[0].items[g_home_row_sel[0]], 0);
                break;
            case HOME_PASSPORT: open_journal_passport_modal(2); break;
            case HOME_TROPHIES:
                nav_push(SCR_LIBRARY, 0);
                g_st.nav_tab = 1;
                g_st.sub_tab = 5;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                break;
            case HOME_WORLD: cw_open(); break;
            case HOME_LOCADORA:
                locadora_open(0);
                curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
                break;
        }
    } else if (row->kind == HROW_AI_NEXT && row->spotlight_gi >= 0) {
        if (col == 0) attempt_launch_game(row->spotlight_gi);
        else          v8_oracle_open(row->spotlight_gi, 0);
    } else if (row->kind == HROW_QUICKPICK && col >= 0 && col < row->count) {
        if (col == 5)      open_mystery_modal();
        else if (col == 6) act_open_voices(0);
        else if (col == 7) act_open_entities(0);
        else if (col == 8) act_open_radar(0);
        else if (col == 9) act_open_cultures_world(0);
        else               open_what_to_play_modal(col);
    } else if (row->kind == HROW_SERIES_SHELF && col >= 0 && col < row->count) {
        act_open_series(row->items[col]);
    } else if (row->kind == HROW_MUSEUM_SHELF && col >= 0 && col < row->count) {
        act_open_exhibit(row->items[col]);
    } else if (row->kind == HROW_END_CTA) {
        nav_switch_top_tab(1);
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
    }
}

static void act_apply_setting(int idx, int dir) {
    switch (idx) {
        case 0:
            g_emu_modal_open = 1;
            g_emu_modal_sel = 0;
            g_emu_modal_scroll = 0;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            return;
        case 1: g_prefs.appearance = (g_prefs.appearance + dir + 3) % 3; break;
        case 2: {
            int next_t = g_prefs.accent_theme;
            for (int tries = 0; tries < ACCENT_COUNT; tries++) {
                next_t = (next_t + dir + ACCENT_COUNT) % ACCENT_COUNT;
                if (prog_palette_unlocked(next_t)) break;
            }
            g_prefs.accent_theme = next_t;
            emu_sync_picoarch_skin();
            break;
        }
        case 3:
            g_prefs.font_style = (g_prefs.font_style + dir + 4) % 4;
            curator_apply_font_style(g_prefs.font_style);
            break;
        case 4: g_prefs.auto_day_start = (g_prefs.auto_day_start + dir + 24) % 24; break;
        case 5:
            g_prefs.language = (g_prefs.language == LANG_PT) ? LANG_EN : LANG_PT;
            emu_sync_frogui_settings(g_prefs.emu_scale_filter);
            g_list_dirty = 1; g_home_dirty = 1; layout_clear(); break;
        case 6: g_prefs.high_contrast = !g_prefs.high_contrast; break;
        case 7:
            /* Bug Fix #4: Large Text immediately rebuilds Home feed & block layout! */
            g_prefs.text_large = !g_prefs.text_large;
            g_home_dirty = 1; layout_clear(); break;
        case 8: g_prefs.density_compact = !g_prefs.density_compact; break;
        case 9: g_prefs.view_mode = !g_prefs.view_mode; break;
        case 10: g_prefs.static_bg = !g_prefs.static_bg; break;
        case 11: g_prefs.reduce_motion = !g_prefs.reduce_motion; break;
        case 12: g_prefs.ui_sounds = !g_prefs.ui_sounds; break;
        case 13: g_prefs.ambient_music = !g_prefs.ambient_music; break;
        case 14: g_prefs.swap_ab = !g_prefs.swap_ab; break;
        case 15:
            g_prefs.auto_relaunch = !g_prefs.auto_relaunch;
            emu_sync_frogui_settings(g_prefs.emu_scale_filter);
            break;
        case 16: open_journal_passport_modal(0); return;
        case 17:
            g_prefs.ra_enabled = !g_prefs.ra_enabled;
            show_toast(g_prefs.ra_enabled
                ? (g_prefs.language == LANG_PT ? "RetroAchievements (Casual) ligado · Sync via R36HD Studio"
                                               : "RetroAchievements (Casual) ON · Sync via R36HD Studio")
                : (g_prefs.language == LANG_PT ? "RetroAchievements desligado · Emulador padrão sem alterações"
                                               : "RetroAchievements OFF · Default emulator unchanged"));
            break;
        case 18: launch_attract_mode_now(); return;
        case 19: util_open_clock_modal(); break;
        case 20: util_open_logs_modal(); break;
        case 21: {
            usb_refresh_state();
            if (strcmp(g_usb_state, "off") == 0 || strcmp(g_usb_state, "error") == 0) {
                usb_live_set_enabled(1);
            }
            g_usb_modal_open = 1;
            clog_write("INFO", "UTIL_OPEN usb_live_modal state=%s", g_usb_state);
            break;
        }
        case 22: {
            /* Stop USB live bridge synchronously first, then show visible MTP splash */
            char flagp[512];
            snprintf(flagp, sizeof(flagp), "%s/frogui/curator/usb_live_boot", SD_ROOT);
            unlink(flagp);
#ifdef __linux__
            (void)!system("/bin/sh /mnt/sdcard/cubegm/usb_live_bridge.sh stop >/dev/null 2>&1");
#endif
            snprintf(g_usb_state, sizeof(g_usb_state), "off");
            g_pending_mtp_launch = 4;
            clog_write("INFO", "UTIL_LAUNCH usb_mtp.sh (with splash)");
            break;
        }
        case 23: res_clear_all(); show_toast(T(STR_CACHE_CLEARED)); break;
        case 24: {
            static const int mins[5] = { 0, 5, 10, 15, 30 };
            int cur = 2;
            for (int i = 0; i < 5; i++) if (mins[i] == g_prefs.auto_poweroff_min) { cur = i; break; }
            g_prefs.auto_poweroff_min = mins[(cur + (dir >= 0 ? 1 : 4)) % 5];
            break;
        }
        case 25: {
            g_prefs.couch_friend_mode = (g_prefs.couch_friend_mode + (dir >= 0 ? 1 : 2)) % 3;
            show_toast(g_prefs.couch_friend_mode == 0
                ? (g_prefs.language == LANG_PT ? "Copiloto desligado" : "Co-Pilot OFF")
                : g_prefs.couch_friend_mode == 2
                    ? (g_prefs.language == LANG_PT ? "Copiloto: Ativo (reage mais nas fases e chefões)"
                                                   : "Co-Pilot: Active (more commentary during gameplay)")
                    : (g_prefs.language == LANG_PT ? "Copiloto: Discreto (comenta só nos momentos-chave)"
                                                   : "Co-Pilot: Subtle (key moments only)"));
            break;
        }
        case 26: {
            trigger_safe_shutdown("settings");
            break;
        }
    }
    curator_prefs_save();
    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
}

/* ---- Input Handling ---- */
static void open_archive_wing(int wing) {
    g_st.focus_zone = 4;
    g_st.museum_wing = wing;
    switch (wing) {
        case 0: case 1: act_open_entities(wing); break;
        case 2: act_open_voices(0); break;
        case 3: act_open_cultures_world(0); break;
        case 4: open_sound_museum(1); break;
        case 5: locadora_open(0); break;
    }
}

static void handle_input(void) {
    input_update();
    if (g_input_lock_frames > 0) { g_input_lock_frames--; return; }

    /* 0. First-Run Language Picker (strictly highest priority on initial boot!) */
    if (g_lang_welcome_open) {
        handle_lang_welcome_input();
        return;
    }

    /* 0b. Lightbox */
    if (g_lightbox_open) {
        const Cdb3Dossier *d = (g_lightbox_gi >= 0) ? cdb3_get_dossier(g_lightbox_gi) : NULL;
        int gcnt = (d ? (int)d->gallery_cnt : 0) + g_user_shot_cnt;
        if (btn_back_pressed() || btn_confirm_pressed()) {
            g_lightbox_open = 0; res_slot_free(&g_res.lightbox, &g_res.mem_lightbox_bytes);
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_LEFT) && gcnt > 1) {
            g_lightbox_idx = (g_lightbox_idx + gcnt - 1) % gcnt; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_RIGHT) && gcnt > 1) {
            g_lightbox_idx = (g_lightbox_idx + 1) % gcnt; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        return;
    }

    /* 0a. In-OS Hardware Utility Modals (Emulation / USB Live / Clock / 24h Logs / Gaming Journal Stats) */
    if (g_emu_modal_open) {
        if (btn_back_pressed()) { g_emu_modal_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_UP) && g_emu_modal_sel > 0) { g_emu_modal_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_DOWN) && g_emu_modal_sel + 1 < EMU_MODAL_COUNT) { g_emu_modal_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed() || input_was_pressed(FROG_BTN_RIGHT) || input_was_pressed(FROG_BTN_LEFT)) {
            act_apply_emu_option(g_emu_modal_sel, input_was_pressed(FROG_BTN_LEFT) ? -1 : 1);
        }
        return;
    }
    if (g_usb_modal_open) {
        if (btn_back_pressed()) { g_usb_modal_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        else if (input_was_pressed(FROG_BTN_X)) {
            int is_on = (strcmp(g_usb_state, "off") != 0 && strcmp(g_usb_state, "error") != 0);
            usb_live_set_enabled(!is_on);
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        } else if (btn_confirm_pressed()) {
            if (strcmp(g_usb_state, "off") == 0 || strcmp(g_usb_state, "error") == 0) {
                usb_live_set_enabled(1);
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            } else {
                g_usb_modal_open = 0;
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            }
        }
        return;
    }
    if (g_note_ed_open) {
        (void)handle_note_editor_input();
        return;
    }
    if (g_sound_museum_open) {
        (void)handle_sound_museum_input();
        return;
    }
    if (g_hw_modal_open) {
        (void)handle_hardware_modal_input();
        return;
    }
    if (g_stats_modal_open) {
        (void)handle_journal_passport_input();
        return;
    }
    if (g_logs_modal_open) {
        if (btn_back_pressed()) { g_logs_modal_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_UP) && g_log_scroll > 0) g_log_scroll--;
        else if (input_repeat(FROG_BTN_DOWN)) g_log_scroll++;
        return;
    }
    if (g_clock_modal_open) {
        if (btn_back_pressed()) { g_clock_modal_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed()) { util_save_clock(); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_LEFT))  { g_clk_field = (g_clk_field + 4) % 5; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT)) { g_clk_field = (g_clk_field + 1) % 5; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_UP) || input_repeat(FROG_BTN_DOWN)) {
            int delta = input_repeat(FROG_BTN_UP) ? 1 : -1;
            if      (g_clk_field == 0) { g_clk_y += delta;  if (g_clk_y < 2024) g_clk_y = 2035; if (g_clk_y > 2035) g_clk_y = 2024; }
            else if (g_clk_field == 1) { g_clk_mo = ((g_clk_mo - 1 + delta + 12) % 12) + 1; }
            else if (g_clk_field == 2) { g_clk_d  = ((g_clk_d  - 1 + delta + 31) % 31) + 1; }
            else if (g_clk_field == 3) { g_clk_h  = (g_clk_h  + delta + 24) % 24; }
            else                       { g_clk_mi = (g_clk_mi + delta + 60) % 60; }
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        }
        return;
    }

    /* 0b. Year Picker (ONLY active non-empty years under active filters, 6-column grid!) */
    if (g_year_picker_open) {
        tl_ensure_ready();
        int ac = g_tl_active_cnt;
        if (btn_back_pressed() || ac <= 0) { g_year_picker_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
        if (input_repeat(FROG_BTN_LEFT) && g_year_picker_sel > 0) { g_year_picker_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_year_picker_sel + 1 < ac) { g_year_picker_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_UP) && g_year_picker_sel >= 6) { g_year_picker_sel -= 6; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_DOWN) && g_year_picker_sel + 6 < ac) { g_year_picker_sel += 6; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed() && g_year_picker_sel < ac) {
            g_st.sel = g_year_picker_sel; g_st.scroll = g_year_picker_sel;
            g_st.focus_zone = 1; g_year_picker_open = 0;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
        return;
    }

    /* 0c. Timeline Franchise Evolution Picker (choose any series to see year-by-year evolution!) */
    if (g_tl_series_picker_open) {
        int total = g_series_count + 1;
        if (btn_back_pressed()) { g_tl_series_picker_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
        if (input_repeat(FROG_BTN_LEFT) && g_tl_series_picker_sel > 0) { g_tl_series_picker_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_tl_series_picker_sel + 1 < total) { g_tl_series_picker_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_UP) && g_tl_series_picker_sel >= 2) { g_tl_series_picker_sel -= 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_DOWN) && g_tl_series_picker_sel + 2 < total) { g_tl_series_picker_sel += 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_L1)) {
            g_tl_series_picker_sel -= 10;
            if (g_tl_series_picker_sel < 0) g_tl_series_picker_sel = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_R1)) {
            g_tl_series_picker_sel += 10;
            if (g_tl_series_picker_sel >= total) g_tl_series_picker_sel = total - 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (btn_confirm_pressed() && g_tl_series_picker_sel < total) {
            int chosen = g_tl_series_picker_sel;
            g_tl_series_picker_open = 0;
            tl_select_series_filter(chosen);
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
        return;
    }

    if (g_error_modal) {
        if (btn_back_pressed()) { g_error_modal = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed()) {
            int retry_storage = (g_error_modal == 1);
            g_error_modal = 0;
            if (retry_storage) { g_force_storage_err = 0; db_load_all(); }
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
        return;
    }

    if (g_st.screen == SCR_WORLD) { cw_input(); return; }

    if (g_v8_oracle_open) {
        int gi = g_v8_oracle_gi;
        const V8Match *res = (g_v8_oracle_tab == 0) ? g_v8_tag_res
                           : (g_v8_oracle_tab == 1) ? g_v8_mash_res : g_v8_swap_res;
        int rcnt = (g_v8_oracle_tab == 0) ? g_v8_tag_cnt
                 : (g_v8_oracle_tab == 1) ? g_v8_mash_cnt : g_v8_swap_cnt;
        if (btn_back_pressed()) {
            v8_oracle_close();
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_L1)) {
            g_v8_oracle_tab = (g_v8_oracle_tab + 3) % 4;
            g_v8_oracle_sel = 0; g_v8_oracle_scroll = 0;
            if (g_v8_oracle_tab == 3 && !g_v8_oracle_reply[0]) v8_oracle_generate_pitch();
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_R1)) {
            g_v8_oracle_tab = (g_v8_oracle_tab + 1) % 4;
            g_v8_oracle_sel = 0; g_v8_oracle_scroll = 0;
            if (g_v8_oracle_tab == 3 && !g_v8_oracle_reply[0]) v8_oracle_generate_pitch();
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (g_v8_oracle_tab == 0) {
            if (!g_v8_oracle_zone && input_was_pressed(FROG_BTN_Y)) {
                g_v8_tag_mask = 0; v8_compute_tag_query(); g_v8_oracle_sel = 0; g_v8_oracle_scroll = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            } else if (g_v8_oracle_zone == 0) {
                if (input_repeat(FROG_BTN_LEFT) && g_v8_chip_sel > 0) { g_v8_chip_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_repeat(FROG_BTN_RIGHT) && g_v8_chip_sel + 1 < V8_TAG_COUNT) { g_v8_chip_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_repeat(FROG_BTN_DOWN)) {
                    if (g_v8_chips[g_v8_chip_sel].row < 2) {
                        int want_r = g_v8_chips[g_v8_chip_sel].row + 1;
                        for (int ci = 0; ci < V8_TAG_COUNT; ci++) if (g_v8_chips[ci].row == want_r) { g_v8_chip_sel = ci; break; }
                    } else if (rcnt > 0) {
                        g_v8_oracle_zone = 1; g_v8_oracle_sel = 0;
                    }
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                } else if (input_repeat(FROG_BTN_UP) && g_v8_chips[g_v8_chip_sel].row > 0) {
                    int want_r = g_v8_chips[g_v8_chip_sel].row - 1;
                    for (int ci = 0; ci < V8_TAG_COUNT; ci++) if (g_v8_chips[ci].row == want_r) { g_v8_chip_sel = ci; break; }
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                } else if (btn_confirm_pressed() || input_was_pressed(FROG_BTN_X)) {
                    g_v8_tag_mask ^= (1u << g_v8_chips[g_v8_chip_sel].bit);
                    v8_compute_tag_query(); g_v8_oracle_sel = 0; g_v8_oracle_scroll = 0;
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                } else if (input_was_pressed(FROG_BTN_START) && rcnt > 0) {
                    int tgi = res[0].gi; v8_oracle_close(); if (gm_avail(tgi)) attempt_launch_game(tgi);
                }
            } else {
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_v8_oracle_sel > 0) g_v8_oracle_sel--; else g_v8_oracle_zone = 0;
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                } else if (input_repeat(FROG_BTN_DOWN) && g_v8_oracle_sel + 1 < rcnt) {
                    g_v8_oracle_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                } else if (input_was_pressed(FROG_BTN_Y) && g_v8_oracle_sel >= 0 && g_v8_oracle_sel < rcnt) {
                    copilot_dossier(res[g_v8_oracle_sel].gi);
                } else if ((btn_confirm_pressed() || input_was_pressed(FROG_BTN_START)) && g_v8_oracle_sel >= 0 && g_v8_oracle_sel < rcnt) {
                    int tgi = res[g_v8_oracle_sel].gi; v8_oracle_close(); if (gm_avail(tgi)) attempt_launch_game(tgi);
                }
            }
        } else if (g_v8_oracle_tab == 3) {
            if (oracle_followup >= 0 && (btn_confirm_pressed() || input_was_pressed(FROG_BTN_Y))) {
                int target = oracle_followup;
                if (btn_confirm_pressed()) { v8_oracle_close(); attempt_launch_game(target); }
                else copilot_dossier(target);
            } else if (input_was_pressed(FROG_BTN_SELECT)) {
                g_v8_oracle_prompt_i++;
                v8_oracle_generate_pitch();
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            } else if (input_was_pressed(FROG_BTN_X)) {
                g_prefs.couch_friend_mode = (g_prefs.couch_friend_mode + 1) % 3;
                curator_prefs_save();
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            } else if (input_was_pressed(FROG_BTN_START) && gi >= 0 && gm_avail(gi)) {
                v8_oracle_close();
                attempt_launch_game(gi);
            }
        } else {
            if (input_repeat(FROG_BTN_UP) && g_v8_oracle_sel > 0) {
                g_v8_oracle_sel--;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_repeat(FROG_BTN_DOWN) && g_v8_oracle_sel + 1 < rcnt) {
                g_v8_oracle_sel++;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (g_v8_oracle_tab == 1 && input_was_pressed(FROG_BTN_X)) {
                g_v8_oracle_anchor_i = (g_v8_oracle_anchor_i + 1) % V8_PRESET_COUNT;
                g_v8_oracle_partner = v8_find_preset_gi(g_v8_oracle_anchor_i, gi);
                if (g_v8_oracle_partner >= 0) v8_compute_mashup(gi, g_v8_oracle_partner);
                g_v8_oracle_sel = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            } else if (input_was_pressed(FROG_BTN_Y) && g_v8_oracle_sel >= 0 && g_v8_oracle_sel < rcnt) {
                int target_gi = res[g_v8_oracle_sel].gi;
                copilot_dossier(target_gi);
            } else if ((btn_confirm_pressed() || input_was_pressed(FROG_BTN_START)) && g_v8_oracle_sel >= 0 && g_v8_oracle_sel < rcnt) {
                int target_gi = res[g_v8_oracle_sel].gi;
                v8_oracle_close();
                if (gm_avail(target_gi)) attempt_launch_game(target_gi);
            }
        }
        return;
    }

    if (g_ra_panel_open) {
        int gi = g_ra_panel_gi;
        int pt = (g_prefs.language == LANG_PT);
        int view[RA_PANEL_MAX_ITEMS];
        int vcnt = ra_panel_build_view(view, RA_PANEL_MAX_ITEMS);
        if (btn_back_pressed()) {
            close_ra_panel();
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_START) && gi >= 0 && gm_avail(gi)) {
            close_ra_panel();
            attempt_launch_game(gi);
        } else if (input_was_pressed(FROG_BTN_L1)) {
            g_ra_panel_filter = (g_ra_panel_filter + 2) % 3;
            g_ra_panel_sel = 0; g_ra_panel_scroll = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_R1)) {
            g_ra_panel_filter = (g_ra_panel_filter + 1) % 3;
            g_ra_panel_sel = 0; g_ra_panel_scroll = 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_UP) && g_ra_panel_sel > 0) {
            g_ra_panel_sel--;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_DOWN) && g_ra_panel_sel + 1 < vcnt) {
            g_ra_panel_sel++;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_LEFT) && vcnt > 0) {
            g_ra_panel_sel = (g_ra_panel_sel >= 5) ? g_ra_panel_sel - 5 : 0;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_RIGHT) && vcnt > 0) {
            g_ra_panel_sel = (g_ra_panel_sel + 5 < vcnt) ? g_ra_panel_sel + 5 : vcnt - 1;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_X) && gi >= 0) {
            const RaIndexRec *ra_r = ra_lookup_game(gi);
            int act_ptbr = gm_use_ptbr(gi);
            if (ra_r && (ra_r->flags & RA_FLAG_VERIFIED_ROM_SET)) {
                if (act_ptbr && !(ra_r->flags & RA_FLAG_PTBR_HASH_SET) && (ra_r->flags & RA_FLAG_ORIG_HASH_SET)) {
                    gm_set_prefer_orig(gi, !gm_prefer_orig(gi));
                    db_save_user_status();
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    show_toast(pt ? "Edição alterada para Original (compatível com RA!)"
                                  : "Switched to verified Original ROM (RA compatible!)");
                } else {
                    const char *rso = ra_recommended_core_so(ra_r->core_id);
                    if (rso[0]) {
                        EmuGameOverride *o = emu_get_override(gm_id(gi), 1);
                        if (o) { snprintf(o->core_so, sizeof(o->core_so), "%s", rso); emu_save_overrides(); }
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                        char tb[120];
                        snprintf(tb, sizeof(tb), pt ? "Core RA ativado: %s (Casual)" : "RA Core set: %s (Casual)",
                                 ra_recommended_core_name(ra_r->core_id));
                        show_toast(tb);
                    }
                }
            }
        }
        return;
    }

    if (g_secrets_open) {
        int cnt = csp_secrets_count(gm_id(g_secrets_gi));
        if (btn_back_pressed()) { g_secrets_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        else if (input_was_pressed(FROG_BTN_LEFT) && cnt > 1) {
            g_secrets_sel = (g_secrets_sel + cnt - 1) % cnt; g_secrets_scroll_px = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_RIGHT) && cnt > 1) {
            g_secrets_sel = (g_secrets_sel + 1) % cnt; g_secrets_scroll_px = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_UP) && g_secrets_scroll_px > 0) {
            g_secrets_scroll_px -= 36; if (g_secrets_scroll_px < 0) g_secrets_scroll_px = 0;
        } else if (input_repeat(FROG_BTN_DOWN) && g_secrets_scroll_px < g_secrets_max_px) {
            g_secrets_scroll_px += 36; if (g_secrets_scroll_px > g_secrets_max_px) g_secrets_scroll_px = g_secrets_max_px;
        }
        return;
    }

    if (g_ver_exp_open) {
        int total_rows = 1 + g_ver_exp_cnt;
        int sel_tgi = (g_ver_exp_sel == 0) ? g_ver_exp_gi : ((g_ver_exp_sel - 1 < g_ver_exp_cnt) ? g_ver_exp_ports[g_ver_exp_sel - 1] : -1);
        if (btn_back_pressed()) { g_ver_exp_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_UP) && g_ver_exp_sel > 0) { g_ver_exp_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_DOWN) && g_ver_exp_sel + 1 < total_rows) { g_ver_exp_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if ((input_was_pressed(FROG_BTN_LEFT) || input_was_pressed(FROG_BTN_RIGHT)) &&
                 g_ver_exp_sel == 0 && g_ver_exp_gi >= 0 && gm_has_ptbr(g_ver_exp_gi)) {
            const Cdb3Dossier *d = cdb3_get_dossier(g_ver_exp_gi);
            gm_set_prefer_orig(g_ver_exp_gi, !gm_prefer_orig(g_ver_exp_gi));
            db_save_user_status();
            emu_scan_savestates(gm_active_rom_path(g_ver_exp_gi, d), &g_det_save_info);
            gm_set_savestate(g_ver_exp_gi, g_det_save_info.has_autosave || g_det_save_info.manual_count > 0);
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            show_toast(gm_active_edition(g_ver_exp_gi, d));
        } else if (input_was_pressed(FROG_BTN_Y) && sel_tgi >= 0) {
            g_ver_exp_open = 0; act_open_details_tab(sel_tgi, 0);
        } else if (btn_confirm_pressed() && sel_tgi >= 0) {
            g_ver_exp_open = 0;
            if (gm_avail(sel_tgi)) attempt_launch_game(sel_tgi);
            else act_open_details_tab(sel_tgi, 0);
        }
        return;
    }

    if (g_surprise_open) {
        if (btn_back_pressed()) { g_surprise_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
        if (!input_is_pressed(FROG_BTN_R2) && input_was_pressed(FROG_BTN_L2)) {
            g_surprise_mystery = !g_surprise_mystery;
            if (g_surprise_mystery) mystery_pick_next();
            else { wtp_build_picks(); g_wtp_focus = 1; g_wtp_sel = 0; g_surprise_btn = 0; }
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            return;
        }
        if (g_surprise_mystery) {
            if (!g_mystery_revealed) {
                if (input_was_pressed(FROG_BTN_LEFT) && g_surprise_btn > 0) { g_surprise_btn--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_RIGHT) && g_surprise_btn < 1) { g_surprise_btn++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_R1) && g_mystery_clue_step == 0) { g_mystery_clue_step = 1; curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_SELECT)) { mystery_pick_next(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_Y)) { g_surprise_mystery = 0; wtp_build_picks(); g_wtp_focus = 1; g_wtp_sel = 0; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
                else if (btn_confirm_pressed()) {
                    if (g_surprise_btn == 0) { g_mystery_revealed = 1; g_surprise_btn = 0; ui_trigger_stage_fade(); curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds); }
                    else { mystery_pick_next(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                }
            } else {
                int gi = g_surprise_game_idx;
                int avail = (gi >= 0 && gm_avail(gi));
                if (input_was_pressed(FROG_BTN_LEFT) && g_surprise_btn > (avail ? 0 : 1)) { g_surprise_btn--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_RIGHT) && g_surprise_btn < 2) { g_surprise_btn++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_SELECT)) { mystery_pick_next(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_Y) && gi >= 0) { g_surprise_open = 0; act_open_details_tab(gi, 0); }
                else if (btn_confirm_pressed()) {
                    if (g_surprise_btn == 0 && avail) { g_surprise_open = 0; prog_on_mystery_launch(); attempt_launch_game(gi); }
                    else if (g_surprise_btn <= 1 && gi >= 0) { g_surprise_open = 0; act_open_details_tab(gi, 0); }
                    else { mystery_pick_next(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                }
            }
        } else {
            int sel_gi = (g_wtp_sel >= 0 && g_wtp_sel < g_wtp_count) ? g_wtp_picks[g_wtp_sel] : -1;
            if (input_was_pressed(FROG_BTN_L1) || input_was_pressed(FROG_BTN_R1)) {
                g_wtp_preset = (g_wtp_preset + (input_was_pressed(FROG_BTN_R1) ? 1 : 4)) % 5;
                wtp_build_picks(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_was_pressed(FROG_BTN_SELECT)) {
                wtp_build_picks(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_was_pressed(FROG_BTN_Y) && sel_gi >= 0) {
                g_surprise_open = 0; act_open_details_tab(sel_gi, 0);
            } else if (g_wtp_focus == 0) {
                if (input_was_pressed(FROG_BTN_LEFT)) { g_wtp_preset = (g_wtp_preset + 4) % 5; wtp_build_picks(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_RIGHT)) { g_wtp_preset = (g_wtp_preset + 1) % 5; wtp_build_picks(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) { g_wtp_focus = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            } else if (g_wtp_focus == 1) {
                if (input_was_pressed(FROG_BTN_UP)) { g_wtp_focus = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_DOWN)) { g_wtp_focus = 2; g_surprise_btn = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_LEFT) && g_wtp_sel > 0) { g_wtp_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_RIGHT) && g_wtp_sel + 1 < g_wtp_count) { g_wtp_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (btn_confirm_pressed() && sel_gi >= 0) {
                    g_surprise_open = 0;
                    if (gm_avail(sel_gi)) attempt_launch_game(sel_gi);
                    else act_open_details_tab(sel_gi, 0);
                }
            } else {
                if (input_was_pressed(FROG_BTN_UP)) { g_wtp_focus = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_LEFT) && g_surprise_btn > 0) { g_surprise_btn--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_RIGHT) && g_surprise_btn < 2) { g_surprise_btn++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (btn_confirm_pressed()) {
                    if (g_surprise_btn == 0 && sel_gi >= 0) {
                        g_surprise_open = 0;
                        if (gm_avail(sel_gi)) attempt_launch_game(sel_gi);
                        else act_open_details_tab(sel_gi, 0);
                    } else if (g_surprise_btn == 1 && sel_gi >= 0) {
                        g_surprise_open = 0; act_open_details_tab(sel_gi, 0);
                    } else {
                        wtp_build_picks(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                    }
                }
            }
        }
        return;
    }

    if (g_switcher_open) {
        if (btn_back_pressed()) { g_switcher_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_LEFT) && g_switcher_sel > 0) { g_switcher_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_switcher_sel + 1 < g_switcher_cnt) { g_switcher_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_was_pressed(FROG_BTN_Y) && g_switcher_sel < g_switcher_cnt) { int gi = g_switcher_games[g_switcher_sel]; g_switcher_open = 0; act_open_details_tab(gi, 0); }
        else if (btn_confirm_pressed() && g_switcher_sel < g_switcher_cnt) { int gi = g_switcher_games[g_switcher_sel]; g_switcher_open = 0; attempt_launch_game(gi); }
        return;
    }

    if (g_letter_picker_open) {
        if (btn_back_pressed()) { g_letter_picker_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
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
            g_letter_picker_open = 0; g_st.focus_zone = 1;
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
        return;
    }

    /* Global Shortcuts */
    if ((g_st.screen == SCR_HOME && input_was_pressed(FROG_BTN_L2)) ||
        (input_is_pressed(FROG_BTN_L2) && input_was_pressed(FROG_BTN_R2))) {
        open_switcher_modal(); return;
    }
    if (!input_is_pressed(FROG_BTN_L2) && input_was_pressed(FROG_BTN_R2) && g_series_count > 0 &&
        (g_st.screen == SCR_HOME || g_st.screen == SCR_LIBRARY || g_st.screen == SCR_CONSOLE ||
         g_st.screen == SCR_MUSEUM || g_st.screen == SCR_SERIES_DETAIL)) {
        act_open_random_series(g_random_series_idx); return;
    }
    if ((g_st.screen == SCR_HOME || g_st.screen == SCR_LIBRARY) && input_was_pressed(FROG_BTN_SELECT)) {
        open_what_to_play_modal(g_wtp_preset); return;
    }
    if (input_was_pressed(FROG_BTN_X)) {
        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        g_search_kbd_focus = 1;
        if (g_st.screen != SCR_SEARCH) nav_push(SCR_SEARCH, 0);
        return;
    }

    if (g_st.screen == SCR_HOME || g_st.screen == SCR_LIBRARY || g_st.screen == SCR_MUSEUM || g_st.screen == SCR_SETTINGS) {
        if (input_was_pressed(FROG_BTN_L1) && g_st.nav_tab > 0) { nav_switch_top_tab(g_st.nav_tab - 1); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return; }
        if (input_was_pressed(FROG_BTN_R1) && g_st.nav_tab < 3) { nav_switch_top_tab(g_st.nav_tab + 1); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return; }
    }

    /* Track continuous UP/DOWN hold for Big-List Turbo Scroll */
    if (input_is_pressed(FROG_BTN_DOWN)) {
        if (g_turbo_dir == 1) g_turbo_hold_frames++; else { g_turbo_dir = 1; g_turbo_hold_frames = 1; }
    } else if (input_is_pressed(FROG_BTN_UP)) {
        if (g_turbo_dir == -1) g_turbo_hold_frames++; else { g_turbo_dir = -1; g_turbo_hold_frames = 1; }
    } else {
        g_turbo_dir = 0; g_turbo_hold_frames = 0;
    }

    if (g_st.focus_zone == 0) {
        if (btn_back_pressed()) { g_st.focus_zone = 1; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
        if (input_was_pressed(FROG_BTN_LEFT) && g_st.nav_tab > 0) { nav_switch_top_tab(g_st.nav_tab - 1); g_st.focus_zone = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.nav_tab < 3) { nav_switch_top_tab(g_st.nav_tab + 1); g_st.focus_zone = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) { g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        return;
    }

    /* Screen-specific Navigation */
    if (g_st.screen == SCR_HOME) {
        if (g_home_dirty) build_home_feed();
        if (g_st.sel >= g_home_row_cnt) g_st.sel = g_home_row_cnt > 0 ? g_home_row_cnt - 1 : 0;
        const HomeRow *row = g_home_row_cnt > 0 ? &g_home_rows[g_st.sel] : NULL;
        if (btn_back_pressed() && g_st.sel > 0) {
            g_st.sel = 0;
            g_home_scroll_y = 0;
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            return;
        }
        if (row && row->kind == HROW_HERO && gm_count() > row->count && input_was_pressed(FROG_BTN_START)) {
            home_refresh_picks();
            return;
        }
        if (input_repeat(FROG_BTN_UP)) {
            if (g_st.sel > 0) {
                int prev_col = g_home_row_sel[g_st.sel];
                g_st.sel--;
                if (g_home_rows[g_st.sel].kind == HROW_GAME_SHELF && row && row->kind == HROW_GAME_SHELF) {
                    int maxc = g_home_rows[g_st.sel].count - 1;
                    g_home_row_sel[g_st.sel] = (prev_col <= maxc) ? prev_col : maxc;
                }
            } else g_st.focus_zone = 0;
            ui_trigger_focus_pulse();
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_home_row_cnt) {
            int prev_col = g_home_row_sel[g_st.sel], from_hero = (g_st.sel == 0);
            g_st.sel++;
            if (from_hero) g_home_row_sel[g_st.sel] = 0;
            else if (g_home_rows[g_st.sel].kind == HROW_GAME_SHELF && row && row->kind == HROW_GAME_SHELF) {
                int maxc = g_home_rows[g_st.sel].count - 1;
                g_home_row_sel[g_st.sel] = (prev_col <= maxc) ? prev_col : maxc;
            }
            ui_trigger_focus_pulse();
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_LEFT) && row && g_home_row_sel[g_st.sel] > 0) {
            if (row->kind == HROW_HERO) { g_home_manual_pick = 1; home_moves++; ui_trigger_stage_fade(); }
            g_home_row_sel[g_st.sel]--; ui_trigger_focus_pulse(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_repeat(FROG_BTN_RIGHT) && row && g_home_row_sel[g_st.sel] + 1 < row->count) {
            if (row->kind == HROW_HERO) { g_home_manual_pick = 1; home_moves++; ui_trigger_stage_fade(); }
            g_home_row_sel[g_st.sel]++; ui_trigger_focus_pulse(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (input_was_pressed(FROG_BTN_Y) && row) {
            int col = g_home_row_sel[g_st.sel];
            if (row->kind == HROW_HERO && col < row->count) act_open_details_tab(row->items[col], 0);
            else if ((row->kind == HROW_SPOTLIGHT || row->kind == HROW_AI_NEXT) && row->spotlight_gi >= 0) act_open_details_tab(row->spotlight_gi, 0);
            else if ((row->kind == HROW_GAME_SHELF || row->kind == HROW_JOURNEY_SHELF) && col >= 0 && col < row->count) act_open_details_tab(row->items[col], 0);
        } else if (btn_confirm_pressed() && row) {
            act_activate_home_item(g_st.sel, g_home_row_sel[g_st.sel]);
        }
    } else if (g_st.screen == SCR_LIBRARY) {
        if (btn_back_pressed() && g_st.focus_zone != 3) {
            if (g_stack_top) nav_pop();
            else nav_switch_top_tab(0);
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            return;
        }
        if (g_st.focus_zone == 2) {
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) { g_st.sub_tab--; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 5) { g_st.sub_tab++; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
            else if (input_was_pressed(FROG_BTN_UP)) g_st.focus_zone = 0;
            else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) g_st.focus_zone = 1;
        } else if (g_st.sub_tab == 4 && g_st.focus_zone == 3) {
            if (input_was_pressed(FROG_BTN_LEFT)) { g_shelf_filter = (g_shelf_filter + 4) % 5; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_RIGHT)) { g_shelf_filter = (g_shelf_filter + 1) % 5; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_UP)) { g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) { g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_START)) { g_shelf_grid = !g_shelf_grid; g_st.scroll = 0; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
            else if (btn_back_pressed()) { g_st.focus_zone = 1; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        } else {
            if (!input_is_pressed(FROG_BTN_R2) && input_was_pressed(FROG_BTN_L2) &&
                (g_st.sub_tab == 1 || g_st.sub_tab == 3 || g_st.sub_tab == 4 || g_st.sub_tab == 5) &&
                g_st.sel >= 0 && g_st.sel < g_list_count) {
                act_toggle_shelf_pin(g_list_idx[g_st.sel]);
                return;
            }
            if (g_st.sub_tab == 4 && input_was_pressed(FROG_BTN_START)) {
                g_shelf_grid = !g_shelf_grid; g_st.scroll = 0; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return;
            }
            int max_n = (g_st.sub_tab == 0) ? MAX_PLATFORMS
                      : (g_st.sub_tab == 2) ? (int)g_cdb3.col_count : g_list_count;
            int step = (g_st.sub_tab == 0 && !g_prefs.text_large) ? 2
                     : (g_st.sub_tab == 4 && g_shelf_grid) ? (g_prefs.text_large ? 2 : 4) : 1;
            if (input_repeat(FROG_BTN_UP)) {
                if (g_st.sel >= step) { g_st.sel -= step; ui_trigger_focus_pulse(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else { g_st.focus_zone = (g_st.sub_tab == 4) ? 3 : 2; ui_trigger_focus_pulse(); }
            }
            else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + step < max_n) { g_st.sel += step; ui_trigger_focus_pulse(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (g_st.sub_tab == 0 && !g_prefs.text_large && input_was_pressed(FROG_BTN_LEFT) && (g_st.sel % 2) == 1) { g_st.sel--; ui_trigger_focus_pulse(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (g_st.sub_tab == 0 && !g_prefs.text_large && input_was_pressed(FROG_BTN_RIGHT) && (g_st.sel % 2) == 0 && g_st.sel + 1 < max_n) { g_st.sel++; ui_trigger_focus_pulse(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (g_st.sub_tab == 4 && g_shelf_grid && input_repeat(FROG_BTN_LEFT) && g_st.sel > 0) { g_st.sel--; ui_trigger_focus_pulse(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (g_st.sub_tab == 4 && g_shelf_grid && input_repeat(FROG_BTN_RIGHT) && g_st.sel + 1 < max_n) { g_st.sel++; ui_trigger_focus_pulse(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_Y) && g_st.sub_tab == 0 && g_st.sel < MAX_PLATFORMS) {
                open_hardware_modal(g_st.sel);
                return;
            }
            else if (input_was_pressed(FROG_BTN_Y) && (g_st.sub_tab == 1 || g_st.sub_tab == 3 || g_st.sub_tab == 4 || g_st.sub_tab == 5) && g_st.sel < g_list_count) act_open_details_tab(g_list_idx[g_st.sel], 0);
            else if (btn_confirm_pressed() && g_st.sel < max_n) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                if (g_st.sub_tab == 0) {
                    nav_push(SCR_CONSOLE, g_st.sel);
                    g_st.sort_mode = 3; /* Classics First when opening any console! */
                    g_list_dirty = 1;
                }
                else if (g_st.sub_tab == 2) nav_push(SCR_COLLECTION, g_st.sel);
                else attempt_launch_game(g_list_idx[g_st.sel]);
            }
        }
    } else if (g_st.screen == SCR_CONSOLE) {
        if (btn_back_pressed()) { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
        if (input_was_pressed(FROG_BTN_L1)) { open_hardware_modal(g_st.param); return; }
        if (input_was_pressed(FROG_BTN_SELECT)) {
            g_prefs.view_mode = !g_prefs.view_mode; curator_prefs_save(); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            show_toast(g_prefs.view_mode ? (g_prefs.language == LANG_PT ? "Visualização: Grade de Capas" : "View: Cover Grid")
                                         : (g_prefs.language == LANG_PT ? "Visualização: Lista + Preview" : "View: List + Preview"));
            return;
        }
        if (input_was_pressed(FROG_BTN_L2) || input_was_pressed(FROG_BTN_START)) {
            if (g_st.sort_mode != 0) { g_st.sort_mode = 0; rebuild_current_list(); }
            compute_letter_buckets(); g_letter_picker_open = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return;
        }
        if (g_st.focus_zone == 2) {
            if (g_st.sub_tab > 3) g_st.sub_tab = 3;
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) g_st.sub_tab--;
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 3) g_st.sub_tab++;
            else if (input_was_pressed(FROG_BTN_DOWN)) g_st.focus_zone = 1;
            else if (btn_confirm_pressed()) {
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                if (g_st.sub_tab == 0) { if (g_st.sort_mode != 0) { g_st.sort_mode = 0; rebuild_current_list(); } compute_letter_buckets(); g_letter_picker_open = 1; }
                else if (g_st.sub_tab == 1) { g_st.filter_mode = (g_st.filter_mode + 1) % 7; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
                else if (g_st.sub_tab == 2) { g_st.sort_mode = (g_st.sort_mode + 1) % 4; g_list_dirty = 1; }
                else if (g_st.sub_tab == 3) { g_prefs.view_mode = !g_prefs.view_mode; curator_prefs_save(); }
            }
        } else {
            int grid = (g_prefs.view_mode == 1 && !g_prefs.text_large);
            int is_az = (g_st.sort_mode == 0);
            if (grid) {
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_st.sel >= 4) { biglist_turbo_step(-1, 4, is_az); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else g_st.focus_zone = 2;
                } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_list_count) {
                    if (biglist_turbo_step(1, 4, is_az)) curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                } else if (input_repeat(FROG_BTN_LEFT) && g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_repeat(FROG_BTN_RIGHT) && g_st.sel + 1 < g_list_count) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < g_list_count) act_open_details_tab(g_list_idx[g_st.sel], 0);
                else if (btn_confirm_pressed() && g_st.sel < g_list_count) attempt_launch_game(g_list_idx[g_st.sel]);
            } else {
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_st.sel > 0) { biglist_turbo_step(-1, 1, is_az); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else g_st.focus_zone = 2;
                } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_list_count) {
                    if (biglist_turbo_step(1, 1, is_az)) curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                } else if (input_repeat(FROG_BTN_LEFT)) { g_st.sel = (g_st.sel >= 8) ? g_st.sel - 8 : 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_repeat(FROG_BTN_RIGHT)) { g_st.sel = (g_st.sel + 8 < g_list_count) ? g_st.sel + 8 : (g_list_count > 0 ? g_list_count - 1 : 0); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < g_list_count) act_open_details_tab(g_list_idx[g_st.sel], 0);
                else if (btn_confirm_pressed() && g_st.sel < g_list_count) attempt_launch_game(g_list_idx[g_st.sel]);
            }
        }
    } else if (g_st.screen == SCR_COLLECTION) {
        if (btn_back_pressed()) { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
        if ((input_was_pressed(FROG_BTN_L2) || input_was_pressed(FROG_BTN_START)) && g_list_count > 10) {
            compute_letter_buckets(); g_letter_picker_open = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return;
        }
        if (g_st.focus_zone == 2) {
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) { g_st.sub_tab--; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 2) { g_st.sub_tab++; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
            else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) g_st.focus_zone = 1;
        } else {
            if (input_repeat(FROG_BTN_UP)) { if (g_st.sel > 0) biglist_turbo_step(-1, 1, 0); else g_st.focus_zone = 2; }
            else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_list_count) biglist_turbo_step(1, 1, 0);
            else if (input_repeat(FROG_BTN_LEFT)) { g_st.sel = (g_st.sel >= 6) ? g_st.sel - 6 : 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_repeat(FROG_BTN_RIGHT)) { g_st.sel = (g_st.sel + 6 < g_list_count) ? g_st.sel + 6 : (g_list_count > 0 ? g_list_count - 1 : 0); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < g_list_count) act_open_details_tab(g_list_idx[g_st.sel], 0);
            else if (btn_confirm_pressed() && g_st.sel < g_list_count) attempt_launch_game(g_list_idx[g_st.sel]);
        }
    } else if (g_st.screen == SCR_DETAILS) {
        int gi = g_st.param;
        const Cdb3Dossier *d = cdb3_get_dossier(gi);
        int ser_idx = find_series_for_game(gi);
        if (btn_back_pressed()) { g_details_scroll_px = 0; g_det_about_sel = -1; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
        if (!input_is_pressed(FROG_BTN_R2) && input_was_pressed(FROG_BTN_L2)) {
            act_toggle_shelf_pin(gi); return;
        }
        if (input_was_pressed(FROG_BTN_SELECT) && g_prefs.ra_enabled && ra_lookup_game(gi) != NULL) {
            open_ra_panel(gi);
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
            return;
        }
        if (input_was_pressed(FROG_BTN_L1) && g_st.sub_tab > 0) {
            g_st.sub_tab--; g_st.scroll = 0; g_details_scroll_px = 0; g_det_about_sel = -1;
            if (g_st.sub_tab == 1 || g_st.sub_tab == 2 || g_st.sub_tab == 3) g_st.focus_zone = 3;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
        }
        if (input_was_pressed(FROG_BTN_R1) && g_st.sub_tab < 5) {
            g_st.sub_tab++; g_st.scroll = 0; g_details_scroll_px = 0; g_det_about_sel = -1;
            if (g_st.sub_tab == 1 || g_st.sub_tab == 2 || g_st.sub_tab == 3) g_st.focus_zone = 3;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
        }
        if (g_st.focus_zone == 1) {
            /* The Favorite button is drawn only on the About tab of an available game. Elsewhere the
             * header has one button, so focus must not move to (or stay on) an invisible second one. */
            int hdr_btns = (g_st.sub_tab == 0 && gm_avail(gi)) ? 2 : 1;
            if (g_st.sel >= hdr_btns) g_st.sel = hdr_btns - 1;
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sel > 0) g_st.sel--;
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sel + 1 < hdr_btns) g_st.sel++;
            else if (input_was_pressed(FROG_BTN_DOWN)) g_st.focus_zone = 2;
            else if (btn_confirm_pressed()) {
                if (g_st.sel == 0) {
                    if (gm_avail(gi)) attempt_launch_game(gi);
                    else { gm_set_status(gi, gm_status(gi) == USTATUS_WANT ? USTATUS_NONE : USTATUS_WANT); db_save_user_status(); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
                } else act_toggle_favorite(gi);
            }
        } else if (g_st.focus_zone == 2) {
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) { g_st.sub_tab--; g_st.scroll = 0; g_details_scroll_px = 0; g_det_about_sel = -1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 5) { g_st.sub_tab++; g_st.scroll = 0; g_details_scroll_px = 0; g_det_about_sel = -1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_UP)) g_st.focus_zone = 1;
            else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) { g_st.focus_zone = 3; g_st.scroll = 0; g_det_about_sel = -1; }
        } else if (g_st.focus_zone == 3) {
            if (g_st.sub_tab == 0) {
                int port_cnt = cdb3_count_port_relations(d);
                int sec_cnt  = csp_secrets_count(gm_id(gi));
                int st_ei    = v6_studio_for_game(gi);
                int cr_ei    = v6_creator_for_game(gi);
                int chips[4], n_chips = 0;
                if (port_cnt > 0) chips[n_chips++] = 0;
                if (sec_cnt > 0)  chips[n_chips++] = 1;
                if (st_ei >= 0)   chips[n_chips++] = 2;
                if (cr_ei >= 0)   chips[n_chips++] = 3;
                int cur_ci = -1;
                for (int k = 0; k < n_chips; k++) if (chips[k] == g_det_about_sel) cur_ci = k;

                if (input_repeat(FROG_BTN_UP)) {
                    if (cur_ci >= 0) {
                        /* Already on the horizontal chip strip -> UP returns cleanly to the Tab bar */
                        g_det_about_sel = -1; g_st.focus_zone = 2;
                    } else if (g_details_scroll_px > 0) {
                        g_details_scroll_px -= 38; if (g_details_scroll_px < 0) g_details_scroll_px = 0;
                    } else if (n_chips > 0) {
                        /* Focus the leftmost chip (Versions / Secrets / Studio / Creator) */
                        g_det_about_sel = chips[0];
                    } else {
                        g_st.focus_zone = 2;
                    }
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                } else if (input_repeat(FROG_BTN_DOWN)) {
                    if (cur_ci >= 0) {
                        g_det_about_sel = -1;
                        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                    } else if (g_details_scroll_px < g_details_max_px) {
                        g_details_scroll_px += 38; if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
                    }
                } else if (input_was_pressed(FROG_BTN_LEFT)) {
                    if (cur_ci > 0) { g_det_about_sel = chips[cur_ci - 1]; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else if (g_st.sub_tab > 0) { g_st.sub_tab--; g_st.scroll = 0; g_details_scroll_px = 0; g_det_about_sel = -1; }
                } else if (input_was_pressed(FROG_BTN_RIGHT)) {
                    if (cur_ci >= 0 && cur_ci + 1 < n_chips) { g_det_about_sel = chips[cur_ci + 1]; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else if (g_st.sub_tab < 5) { g_st.sub_tab++; g_st.scroll = 0; g_details_scroll_px = 0; g_det_about_sel = -1; }
                } else if (btn_confirm_pressed()) {
                    if (g_det_about_sel == 0 && port_cnt > 0) open_version_explorer(gi);
                    else if (g_det_about_sel == 1 && sec_cnt > 0) open_secrets_drawer(gi);
                    else if (g_det_about_sel == 2 && st_ei >= 0) act_open_entity_detail(st_ei);
                    else if (g_det_about_sel == 3 && cr_ei >= 0) act_open_entity_detail(cr_ei);
                }
            } else if (g_st.sub_tab == 1 || g_st.sub_tab == 3) {
                if (input_repeat(FROG_BTN_UP)) {
                    if (g_details_scroll_px > 0) { g_details_scroll_px -= 38; if (g_details_scroll_px < 0) g_details_scroll_px = 0; }
                    else g_st.focus_zone = 2;
                } else if (input_repeat(FROG_BTN_DOWN) && g_details_scroll_px < g_details_max_px) {
                    g_details_scroll_px += 38; if (g_details_scroll_px > g_details_max_px) g_details_scroll_px = g_details_max_px;
                } else if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) { g_st.sub_tab--; g_st.scroll = 0; g_details_scroll_px = 0; }
                else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 5) { g_st.sub_tab++; g_st.scroll = 0; g_details_scroll_px = 0; }
                else if (btn_confirm_pressed() && g_st.sub_tab == 1 && d && d->gallery_cnt > 0) open_gallery_lightbox(gi, 0);
            } else if (g_st.sub_tab == 2) {
                int raw_g = (d ? (int)d->gallery_cnt : 0) + g_user_shot_cnt;
                int gcnt = raw_g > 4 ? 4 : raw_g;
                if (input_repeat(FROG_BTN_UP)) { if (g_st.scroll >= 2) g_st.scroll -= 2; else g_st.focus_zone = 2; }
                else if (input_repeat(FROG_BTN_DOWN) && g_st.scroll + 2 < gcnt) g_st.scroll += 2;
                else if (input_repeat(FROG_BTN_LEFT) && (g_st.scroll % 2) == 1) g_st.scroll--;
                else if (input_repeat(FROG_BTN_RIGHT) && (g_st.scroll % 2) == 0 && g_st.scroll + 1 < gcnt) g_st.scroll++;
                else if (btn_confirm_pressed() && gcnt > 0) open_gallery_lightbox(gi, g_st.scroll);
            } else if (g_st.sub_tab == 4) {
                int rcnt = d ? (int)d->relations_cnt : 0;
                int acnt = v6_disc_adj_count(gi);
                int total_rows = rcnt + acnt + (ser_idx >= 0 ? 1 : 0);
                if (input_repeat(FROG_BTN_UP)) { if (g_st.scroll > 0) g_st.scroll--; else g_st.focus_zone = 2; }
                else if (input_repeat(FROG_BTN_DOWN) && g_st.scroll + 1 < total_rows) g_st.scroll++;
                else if (btn_confirm_pressed() && g_st.scroll < total_rows) {
                    if (ser_idx >= 0 && g_st.scroll == 0) act_open_series(ser_idx);
                    else {
                        int r = g_st.scroll - (ser_idx >= 0 ? 1 : 0);
                        if (d && r >= 0 && r < rcnt) {
                            act_open_details_tab((int)d->relations[r].target_idx, 0);
                        } else {
                            const V6AdjRec *ar = v6_disc_adj_get(gi, r - rcnt);
                            if (ar) act_open_details_tab((int)ar->target_idx, 0);
                        }
                    }
                }
            } else {
                DetMoreRowKind row_kinds[DET_MORE_MAX];
                int total_more = det_build_more_rows(gi, row_kinds, DET_MORE_MAX);
                if (input_repeat(FROG_BTN_UP)) { if (g_st.scroll > 0) g_st.scroll--; else g_st.focus_zone = 2; }
                else if (input_repeat(FROG_BTN_DOWN) && g_st.scroll + 1 < total_more) g_st.scroll++;
                else if (btn_confirm_pressed() || input_was_pressed(FROG_BTN_LEFT) || input_was_pressed(FROG_BTN_RIGHT)) {
                    int dir = input_was_pressed(FROG_BTN_LEFT) ? -1 : 1;
                    act_apply_det_more(gi, g_st.scroll, dir);
                }
            }
        }
    } else if (g_st.screen == SCR_MUSEUM) {
        if (btn_back_pressed()) {
            if (g_st.sub_tab == 2 && g_percursos_mode == 2 && g_journey_active_idx >= 0) {
                g_journey_active_idx = -1; g_st.sel = 0; g_st.scroll = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return;
            }
            if (g_st.focus_zone == 3) { g_st.focus_zone = 1; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return; }
            if (g_stack_top > 0) nav_pop();
            else nav_switch_top_tab(0);
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return;
        }
        if (g_st.focus_zone == 2) {
            if (input_was_pressed(FROG_BTN_LEFT) && g_st.sub_tab > 0) { g_st.sub_tab--; g_st.sel = 0; g_st.scroll = 0; g_journey_active_idx = -1; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_RIGHT) && g_st.sub_tab < 3) { g_st.sub_tab++; g_st.sel = 0; g_st.scroll = 0; g_journey_active_idx = -1; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_UP)) g_st.focus_zone = 0;
            else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed())
                g_st.focus_zone = g_st.sub_tab == 0 ? 4 : 1;
            return;
        }
        if (g_st.focus_zone == 4 && g_st.sub_tab == 0) {
            if (input_repeat(FROG_BTN_LEFT) && g_st.museum_wing > 0) g_st.museum_wing--;
            else if (input_repeat(FROG_BTN_RIGHT) && g_st.museum_wing < 5) g_st.museum_wing++;
            else if (input_was_pressed(FROG_BTN_UP)) g_st.focus_zone = 2;
            else if (input_was_pressed(FROG_BTN_DOWN)) g_st.focus_zone = 1;
            else if (btn_confirm_pressed()) { open_archive_wing(g_st.museum_wing); return; }
            else return;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            return;
        }

        if (g_st.sub_tab == 0) {
            /* MODE 0: ACERVO (100% of library, global A-Z, Turbo Scroll + Floating Letter + L2/START A-Z + SELECT Filter!) */
            if (g_list_dirty) rebuild_acervo_list();
            if (input_was_pressed(FROG_BTN_L2) && g_list_count > 0) {
                compute_letter_buckets(); g_letter_picker_open = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return;
            }
            if (input_was_pressed(FROG_BTN_SELECT)) {
                g_acervo_quick_filter = (g_acervo_quick_filter + 1) % 3;
                g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                const char *qn_pt[3] = { "Acervo: Todos os jogos", "Acervo: Somente Clássicos", "Acervo: Somente PT-BR" };
                const char *qn_en[3] = { "Collection: All games",  "Collection: Classics only", "Collection: PT-BR only" };
                show_toast((g_prefs.language == LANG_PT ? qn_pt : qn_en)[g_acervo_quick_filter]);
                return;
            }
            if (input_was_pressed(FROG_BTN_START)) {
                g_acervo_plat_filter = (g_acervo_plat_filter + 1) % (MAX_PLATFORMS + 1);
                g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return;
            }
            int cols = g_prefs.text_large ? 2 : 3;
            if (input_repeat(FROG_BTN_UP)) {
                if (g_st.sel >= cols) { biglist_turbo_step(-1, cols, 1); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else g_st.focus_zone = 4;
            } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_list_count) {
                if (biglist_turbo_step(1, cols, 1)) curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_repeat(FROG_BTN_LEFT) && g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_repeat(FROG_BTN_RIGHT) && g_st.sel + 1 < g_list_count) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < g_list_count) act_open_details_tab(g_list_idx[g_st.sel], 0);
            else if (btn_confirm_pressed() && g_st.sel < g_list_count) attempt_launch_game(g_list_idx[g_st.sel]);
        } else if (g_st.sub_tab == 1) {
            /* MODE 1: SMART VISUAL TIMELINE (Zero empty years + Fast Year Jump + Franchise Evolution + Play Through History!) */
            tl_ensure_ready();
            int ac = g_tl_active_cnt;
            if (input_was_pressed(FROG_BTN_START) && ac > 0) {
                g_year_picker_sel = (g_st.sel < ac) ? g_st.sel : 0;
                g_year_picker_open = 1;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return;
            }
            if (input_was_pressed(FROG_BTN_SELECT)) {
                g_tl_series_picker_sel = g_tl_series_filter;
                g_tl_series_picker_open = 1;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return;
            }
            if (input_was_pressed(FROG_BTN_L2)) {
                tl_cycle_plat_filter();
                return;
            }
            if (g_st.focus_zone == 3) {
                if (input_repeat(FROG_BTN_UP)) { g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_repeat(FROG_BTN_DOWN)) { g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (btn_confirm_pressed()) { tl_jump_next_unplayed_milestone(); }
                return;
            }
            if (input_repeat(FROG_BTN_UP)) {
                if (g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else g_st.focus_zone = 3;
            } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < ac) {
                g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (ac > 0 && g_st.sel < ac) {
                int yi = g_tl_active_years[g_st.sel];
                if (input_repeat(FROG_BTN_LEFT) && g_tl_row_sel && g_tl_row_sel[yi] > 0) {
                    g_tl_row_sel[yi]--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                } else if (input_repeat(FROG_BTN_RIGHT) && g_tl_row_sel && g_tl_row_sel[yi] + 1 < tl_year_filtered_count(yi)) {
                    g_tl_row_sel[yi]++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                } else if ((btn_confirm_pressed() || input_was_pressed(FROG_BTN_Y)) && g_tl_row_sel) {
                    int gi = tl_year_nth_game(yi, g_tl_row_sel[yi]);
                    if (gi >= 0 && btn_confirm_pressed() && gm_avail(gi)) attempt_launch_game(gi);
                    else if (gi >= 0) act_open_details_tab(gi, 0);
                }
            }
        } else if (g_st.sub_tab == 2) {
            /* MODE 2: PERCURSOS (80+ Discover Series | Genre/Studio Pathways | Guided Journeys!) */
            if (input_was_pressed(FROG_BTN_START) && !(g_percursos_mode == 2 && g_journey_active_idx >= 0)) {
                g_percursos_mode = (g_percursos_mode + 1) % 3;
                g_journey_active_idx = -1;
                g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1; g_list_dirty = 1;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return;
            }
            if (g_percursos_mode == 0) {
                int cols = g_prefs.text_large ? 1 : 2;
                if (input_repeat(FROG_BTN_UP)) { if (g_st.sel >= cols) g_st.sel -= cols; else g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + cols < g_series_count) { g_st.sel += cols; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (cols == 2 && input_was_pressed(FROG_BTN_LEFT) && (g_st.sel % 2) == 1) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (cols == 2 && input_was_pressed(FROG_BTN_RIGHT) && (g_st.sel % 2) == 0 && g_st.sel + 1 < g_series_count) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (btn_confirm_pressed() && g_st.sel < g_series_count) act_open_series(g_st.sel);
            } else if (g_percursos_mode == 2) {
                int jcnt = csp_journey_count();
                if (g_journey_active_idx < 0 || g_journey_active_idx >= jcnt) {
                    if (input_repeat(FROG_BTN_UP)) { if (g_st.sel > 0) g_st.sel--; else g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < jcnt) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else if (btn_confirm_pressed() && g_st.sel < jcnt) {
                        g_journey_active_idx = g_st.sel; g_st.sel = 0; g_st.scroll = 0;
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    }
                } else {
                    const CspJourneyHdr *jh = csp_journey_hdr(g_journey_active_idx);
                    int scnt = jh ? (int)jh->stop_count : 0;
                    const char *jid = jh ? csp_journey_str(jh->id_off) : "";
                    if (input_repeat(FROG_BTN_UP)) { if (g_st.sel > 0) g_st.sel--; else g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < scnt) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < scnt) {
                        const CspJourneyStop *st = csp_journey_stop(g_journey_active_idx, g_st.sel);
                        int gi = st ? cdb3_find_id(csp_journey_str(st->game_id_off)) : -1;
                        if (gi >= 0) {
                            if (user_journey_advance_state(jid, gm_id(gi), JSTEP_READ, 1)) g_home_dirty = 1;
                            act_open_details_tab(gi, 0);
                        }
                    } else if (btn_confirm_pressed() && g_st.sel < scnt) {
                        const CspJourneyStop *st = csp_journey_stop(g_journey_active_idx, g_st.sel);
                        int gi = st ? cdb3_find_id(csp_journey_str(st->game_id_off)) : -1;
                        if (gi >= 0) {
                            if (gm_avail(gi)) {
                                if (user_journey_advance_state(jid, gm_id(gi), JSTEP_PLAYED, 1)) g_home_dirty = 1;
                                attempt_launch_game(gi);
                            } else {
                                if (user_journey_advance_state(jid, gm_id(gi), JSTEP_READ, 1)) g_home_dirty = 1;
                                act_open_details_tab(gi, 0);
                            }
                        }
                    }
                }
            } else {
                if (g_list_dirty) rebuild_percursos_slice_list();
                if (input_was_pressed(FROG_BTN_L2) && g_list_count > 0) {
                    compute_letter_buckets(); g_letter_picker_open = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return;
                }
                if (input_was_pressed(FROG_BTN_SELECT)) {
                    g_percursos_quick_filter = (g_percursos_quick_filter + 1) % 3;
                    g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    const char *qn_pt[3] = { "Filtro: Todos", "Filtro: Clássicos", "Filtro: PT-BR" };
                    const char *qn_en[3] = { "Filter: All",   "Filter: Classics",  "Filter: PT-BR" };
                    show_toast((g_prefs.language == LANG_PT ? qn_pt : qn_en)[g_percursos_quick_filter]);
                    return;
                }
                if (g_st.focus_zone == 3) {
                    if (input_repeat(FROG_BTN_UP)) { if (g_cat_bucket > 0) { g_cat_bucket--; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; } else g_st.focus_zone = 2; }
                    else if (input_repeat(FROG_BTN_DOWN) && g_cat_bucket < 7) { g_cat_bucket++; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
                    else if (input_was_pressed(FROG_BTN_RIGHT) || btn_confirm_pressed()) g_st.focus_zone = 1;
                } else {
                    if (input_repeat(FROG_BTN_UP)) {
                        if (g_st.sel > 0) { biglist_turbo_step(-1, 1, 1); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                        else g_st.focus_zone = 2;
                    } else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_list_count) {
                        if (biglist_turbo_step(1, 1, 1)) curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                    } else if (input_was_pressed(FROG_BTN_LEFT)) { g_st.focus_zone = 3; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else if (input_repeat(FROG_BTN_RIGHT) && g_list_count > 0) {
                        g_st.sel = (g_st.sel + 8 < g_list_count) ? g_st.sel + 8 : g_list_count - 1;
                        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                    } else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < g_list_count) act_open_details_tab(g_list_idx[g_st.sel], 0);
                    else if (btn_confirm_pressed() && g_st.sel < g_list_count) attempt_launch_game(g_list_idx[g_st.sel]);
                }
            }
        } else {
            /* MODE 3: CURATOR MAGAZINE (Category Filters + Sound Museum + Passport + Showcase) */
            int ecnt = mag_build_list();
            if (input_was_pressed(FROG_BTN_Y)) {
                open_sound_museum(1); return;
            }
            if (!input_is_pressed(FROG_BTN_R2) && input_was_pressed(FROG_BTN_L2)) {
                open_journal_passport_modal(2); return;
            }
            if (input_was_pressed(FROG_BTN_START)) {
                launch_attract_mode_now(); return;
            }
            if (input_was_pressed(FROG_BTN_SELECT)) {
                g_mag_cat = mag_next_category(1); g_st.sel = 0; g_st.scroll = 0;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
            }
            if (g_st.focus_zone == 3) {
                if (input_was_pressed(FROG_BTN_LEFT)) { g_mag_cat = mag_next_category(-1); g_st.sel = 0; g_st.scroll = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_RIGHT)) { g_mag_cat = mag_next_category(1); g_st.sel = 0; g_st.scroll = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_UP)) { g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                else if (input_was_pressed(FROG_BTN_DOWN) || btn_confirm_pressed()) { g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                return;
            }
            if (input_repeat(FROG_BTN_UP)) { if (g_st.sel > 0) g_st.sel--; else g_st.focus_zone = 3; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < ecnt) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (btn_confirm_pressed() && g_st.sel >= 0 && g_st.sel < ecnt) act_open_exhibit(mag_idx[g_st.sel]);
        }
    } else if (g_st.screen == SCR_ARTICLE) {
        (void)cdb3_get_exhibit_body(g_st.param);   /* cache hit after the first frame */
        const Cdb3ExhibitHdr *ex = (g_cdb3.loaded && g_st.param >= 0 && (uint32_t)g_st.param < g_cdb3.exhibit_count) ? &g_cdb3.exhibits[g_st.param] : NULL;
        int gcnt = ex ? (int)ex->game_count : 0;
        if (g_article_return_px >= 0 && (btn_back_pressed() || input_was_pressed(FROG_BTN_Y) ||
            input_was_pressed(FROG_BTN_L1) || input_was_pressed(FROG_BTN_R1) ||
            (g_article_game_sel < 2 && input_repeat(FROG_BTN_UP)))) {
            g_article_scroll_px = g_article_return_px;
            g_article_return_px = -1;
            g_st.focus_zone = 1;
            return;
        }
        if (btn_back_pressed()) { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return; }
        int feature = ex && (ex->flags & CDB3_EXH_FEATURE) && cdb3_peek_exhibit_body(g_st.param);
        if (feature && !g_article_restore_pending) {
            int gi = article_game(ex, article_chapter());
            if (input_was_pressed(FROG_BTN_L2) || input_was_pressed(FROG_BTN_R2)) {
                article_jump_chapter(input_was_pressed(FROG_BTN_L2) ? -1 : 1);
                article_save_reading_progress(0);
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return;
            }
            if (gi >= 0 && (btn_confirm_pressed() || input_was_pressed(FROG_BTN_Y))) {
                article_save_reading_progress(1);
                if (btn_confirm_pressed() && gm_avail(gi)) attempt_launch_game(gi);
                else act_open_details_tab(gi, 0);
                return;
            }
        }
        if (ex && input_was_pressed(FROG_BTN_START)) {
            int sm_chip = article_sound_chip_for_exhibit(c3_str(ex->id_str));
            if (sm_chip > 0) { open_sound_museum(sm_chip); return; }
        }
        if (!feature && input_was_pressed(FROG_BTN_Y) && gcnt > 0) { g_article_return_px = g_article_scroll_px; g_st.focus_zone = 2; g_article_scroll_px = g_article_max_px; article_save_reading_progress(1); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return; }
        /* Fast Page-Up / Page-Down with L1 / R1 for effortless long-form reading */
        if (input_repeat(FROG_BTN_L1)) {
            g_st.focus_zone = 1;
            g_article_scroll_px -= 260;
            if (g_article_scroll_px < 0) g_article_scroll_px = 0;
            article_save_reading_progress(0);
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
        }
        if (input_repeat(FROG_BTN_R1)) {
            g_st.focus_zone = 1;
            g_article_scroll_px += 260;
            if (g_article_scroll_px > g_article_max_px) g_article_scroll_px = g_article_max_px;
            article_save_reading_progress(g_article_scroll_px >= g_article_max_px - 16 ? 1 : 0);
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return;
        }
        if (g_st.focus_zone == 1) {
            if (input_repeat(FROG_BTN_DOWN)) {
                if (g_article_scroll_px < g_article_max_px) {
                    g_article_scroll_px += 42; if (g_article_scroll_px > g_article_max_px) g_article_scroll_px = g_article_max_px;
                    article_save_reading_progress(g_article_scroll_px >= g_article_max_px - 16 ? 1 : 0);
                } else if (!feature && gcnt > 0) {
                    g_st.focus_zone = 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
            } else if (input_repeat(FROG_BTN_UP) && g_article_scroll_px > 0) {
                g_article_scroll_px -= 42; if (g_article_scroll_px < 0) g_article_scroll_px = 0;
                article_save_reading_progress(0);
            } else if (input_repeat(FROG_BTN_LEFT)) {
                g_article_scroll_px -= 260; if (g_article_scroll_px < 0) g_article_scroll_px = 0;
                article_save_reading_progress(0);
            } else if (input_repeat(FROG_BTN_RIGHT)) {
                g_article_scroll_px += 260; if (g_article_scroll_px > g_article_max_px) g_article_scroll_px = g_article_max_px;
                article_save_reading_progress(g_article_scroll_px >= g_article_max_px - 16 ? 1 : 0);
            } else if (!feature && btn_confirm_pressed() && gcnt > 0) {
                g_article_return_px = g_article_scroll_px;
                g_st.focus_zone = 2; g_article_scroll_px = g_article_max_px;
                article_save_reading_progress(1);
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
        } else {
            if (input_repeat(FROG_BTN_UP)) { if (g_article_game_sel >= 2) g_article_game_sel -= 2; else g_st.focus_zone = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_repeat(FROG_BTN_DOWN) && g_article_game_sel + 2 < gcnt) { g_article_game_sel += 2; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_LEFT) && (g_article_game_sel % 2) == 1) { g_article_game_sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (input_was_pressed(FROG_BTN_RIGHT) && (g_article_game_sel % 2) == 0 && g_article_game_sel + 1 < gcnt) { g_article_game_sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
            else if (btn_confirm_pressed() && ex && g_article_game_sel < gcnt) {
                article_save_reading_progress(1);
                int gi = (int)g_cdb3.exhibit_games[ex->game_start + g_article_game_sel];
                if (gi >= 0 && gi < gm_count()) act_open_details_tab(gi, 0);
            }
        }
    } else if (g_st.screen == SCR_SERIES_DETAIL) {
        if (g_st.param < 0 || g_st.param >= g_series_count) { nav_pop(); return; }
        const SeriesBucket *sb = &g_series_list[g_st.param];
        if (btn_back_pressed()) {
            if (g_st.sub_tab) { g_st.sel = g_st.sub_tab - 1; g_st.sub_tab = 0; }
            else nav_pop();
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
            return;
        }
        if (g_st.sub_tab && sb->count > 1) {
            int dir = input_repeat(FROG_BTN_RIGHT) ? 1 : input_repeat(FROG_BTN_LEFT) ? -1 : 0;
            if (dir) {
                do { g_st.sel = (g_st.sel + sb->count + dir) % sb->count; } while (g_st.sel == g_st.sub_tab - 1);
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            } else if (input_was_pressed(FROG_BTN_Y)) act_open_details_tab(sb->games[g_st.sel], 0);
            else if (btn_confirm_pressed() && gm_avail(sb->games[g_st.sel])) attempt_launch_game(sb->games[g_st.sel]);
            return;
        }
        if (input_was_pressed(FROG_BTN_START) && sb->count > 1) {
            g_st.sub_tab = g_st.sel + 1;
            g_st.sel = (g_st.sel + 1) % sb->count;
            curator_sfx(CSFX_MUSEUM, g_prefs.ui_sounds);
            return;
        }
        int cols = g_prefs.text_large ? 2 : 3;
        if (input_repeat(FROG_BTN_UP) && g_st.sel >= cols) { g_st.sel -= cols; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + cols < sb->count) { g_st.sel += cols; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_LEFT) && g_st.sel > 0) { g_st.sel--; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_repeat(FROG_BTN_RIGHT) && g_st.sel + 1 < sb->count) { g_st.sel++; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
        else if (input_was_pressed(FROG_BTN_SELECT)) {
            int sf = g_st.param + 1;
            nav_push(SCR_MUSEUM, 0);
            g_st.nav_tab = 2;
            g_st.sub_tab = 1;
            tl_select_series_filter(sf);
            curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        }
        else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < sb->count) act_open_details_tab(sb->games[g_st.sel], 0);
        else if (btn_confirm_pressed() && g_st.sel < sb->count) attempt_launch_game(sb->games[g_st.sel]);
    } else if (g_st.screen == SCR_SEARCH) {
        if (btn_back_pressed()) { if (!g_search_kbd_focus) g_search_kbd_focus = 1; else { curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); } return; }
        if (g_search_kbd_focus) {
            if (input_repeat(FROG_BTN_LEFT))  g_search_kbd_c = (g_search_kbd_c + 9) % 10;
            if (input_repeat(FROG_BTN_RIGHT)) g_search_kbd_c = (g_search_kbd_c + 1) % 10;
            if (input_repeat(FROG_BTN_UP))    g_search_kbd_r = (g_search_kbd_r + 3) % 4;
            if (input_repeat(FROG_BTN_DOWN))  g_search_kbd_r = (g_search_kbd_r + 1) % 4;
            if (input_was_pressed(FROG_BTN_START) && g_list_count > 0) { g_search_kbd_focus = 0; return; }
            if (btn_confirm_pressed()) {
                char ch = KBD_ROWS[g_search_kbd_r][g_search_kbd_c];
                size_t l = strlen(g_search_query);
                if (ch == ' ') g_search_query[0] = '\0';
                else if (ch == '_') { if (l + 1 < sizeof(g_search_query)) { g_search_query[l] = ' '; g_search_query[l + 1] = '\0'; } }
                else if (ch == '<') { if (l > 0) g_search_query[l - 1] = '\0'; }
                else if (ch == '>') { g_search_kbd_focus = 0; return; }
                else if (l + 1 < sizeof(g_search_query)) { g_search_query[l] = ch; g_search_query[l + 1] = '\0'; }
                g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
            }
        } else {
            if (input_repeat(FROG_BTN_UP) && g_st.sel > 0) g_st.sel--;
            else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < g_list_count) g_st.sel++;
            else if (input_was_pressed(FROG_BTN_Y) && g_st.sel < g_list_count) act_open_details_tab(g_list_idx[g_st.sel], 0);
            else if (btn_confirm_pressed()) {
                if (g_list_count == 0) { g_search_query[0] = '\0'; g_list_dirty = 1; g_search_kbd_focus = 1; }
                else attempt_launch_game(g_list_idx[g_st.sel]);
            }
        }
    } else if (g_st.screen == SCR_VOICES) {
        handle_voices_input();
    } else if (g_st.screen == SCR_ENTITIES) {
        handle_entities_input();
    } else if (g_st.screen == SCR_ENTITY_DETAIL) {
        handle_entity_detail_input();
    } else if (g_st.screen == SCR_RADAR) {
        handle_radar_input();
    } else if (g_st.screen == SCR_BRAZIL_SHELF) {
        handle_cultures_input();
    } else if (g_st.screen == SCR_FM_SESSION) {
        handle_fm_session_input();
    } else if (g_st.screen == SCR_LOCADORA) {
        handle_locadora_input();
    } else if (g_st.screen == SCR_SETTINGS) {
        if (input_repeat(FROG_BTN_UP)) { if (g_st.sel > 0) g_st.sel--; else g_st.focus_zone = 0; }
        else if (input_repeat(FROG_BTN_DOWN) && g_st.sel + 1 < SETTINGS_COUNT) g_st.sel++;
        else if (btn_back_pressed()) { nav_switch_top_tab(0); curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
        else if (btn_confirm_pressed() || input_was_pressed(FROG_BTN_RIGHT) || input_was_pressed(FROG_BTN_LEFT)) {
            act_apply_setting(g_st.sel, input_was_pressed(FROG_BTN_LEFT) ? -1 : 1);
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
    info->library_name = "Curator OS"; info->library_version = "7.2.0";
    info->valid_extensions = ""; info->need_fullpath = false;
}
void retro_get_system_av_info(struct retro_system_av_info *info) {
    memset(info, 0, sizeof(*info));
    info->geometry.base_width = info->geometry.max_width = C_W;
    info->geometry.base_height = info->geometry.max_height = C_H;
    info->geometry.aspect_ratio = 4.0f / 3.0f;
    info->timing.fps = 60.0;
    info->timing.sample_rate = (double)SAMPLE_RATE;
}
void retro_set_controller_port_device(unsigned port, unsigned device) { (void)port; (void)device; }

void retro_init(void) {
    clog_init(SD_ROOT);
    curator_prefs_load();
    input_init();
    usb_fb_shm_init();
    usb_refresh_state();
    font_init();
    const char *loaded_font = curator_apply_font_style(g_prefs.font_style);

    db_load_all();
    v6_load_packs();
    v6_disc_load();
    ra_init(SD_ROOT);
    v8_vec_init(SD_ROOT);
    prog_load(SD_ROOT);
    prog_recompute(0);
    csx_load(SD_ROOT);
    journal_load(SD_ROOT);
    emu_load_overrides();
    emu_sync_frogui_settings(g_prefs.emu_scale_filter);
    emu_sync_picoarch_skin();
    ensure_list_capacity(gm_count());

    memset(&g_st, 0, sizeof(g_st));
    g_st.screen = SCR_HOME; g_st.nav_tab = 0; g_st.focus_zone = 1;
    g_stack_top = 0; g_list_dirty = 1;
    g_letter_picker_open = g_surprise_open = g_switcher_open = g_lightbox_open = g_year_picker_open = g_tl_series_picker_open = g_error_modal = 0;
    g_lang_welcome_open = (g_prefs.first_boot_done == 0) ? 1 : 0;
    g_lang_welcome_sel  = (g_prefs.language == LANG_PT) ? 1 : 0;
    g_tl_dirty = 1;
    g_details_scroll_px = g_home_scroll_y = 0;
    g_article_last_large = g_prefs.text_large;
    g_article_last_font  = g_prefs.font_style;
    g_prefs.boot_seed = (g_prefs.boot_seed + 1u) * 1664525u + 1013904223u;
    curator_prefs_save();
    g_home_session_seed = (int)(((unsigned)time(NULL) ^ g_prefs.boot_seed) % 10000u);
    g_rng_state ^= (unsigned)time(NULL) ^ (unsigned)clock() ^ g_prefs.boot_seed;
    g_home_pick_seed = g_rng_state * 2654435761u;
    g_home_manual_pick = 0;
    g_home_hero_timer = 0;
    g_home_seen_next = g_home_seen_count = 0;
    g_fm_pool_cnt = g_fm_seen_head = g_fm_seen_cnt = 0;
    memset(g_home_row_sel, 0, sizeof(g_home_row_sel));
    stage_game = -1; stage_frame = home_moves = 0; home_first_set = 1;
    g_world_available = access(CW_PACK, R_OK) == 0;
    home_logos = access(SD_ROOT "/frogui/curator/r565/logo", R_OK) == 0;
    rec_load();
    rec_profile();
    build_series_catalog();
    build_home_feed();
    museum_ensure_tl_state();

    clog_write("INFO", "BOOT v6.0 cdb3=%s games=%d years=%u exhibits=%u series=%d v6_ent=%u v6_voices=%u index=%zuKB font=%s lang=%s theme=%d hotkey=%d r2turbo=%d",
               g_cdb3.loaded ? "ok" : "MISSING", gm_count(),
               g_cdb3.loaded ? (unsigned)g_cdb3.year_count : 0u,
               g_cdb3.loaded ? (unsigned)g_cdb3.exhibit_count : 0u,
               g_series_count, (unsigned)g_v6_ent.entity_count, (unsigned)g_v6_voices.count,
               g_cdb3.mem_index_bytes / 1024u,
               loaded_font,
               g_prefs.language == LANG_PT ? "PT-BR" : "EN", g_prefs.appearance,
               g_prefs.emu_menu_hotkey, g_prefs.emu_r2_turbo);
}

/* ---- Device Frame-Time & Linux VmRSS/VmHWM Telemetry + Idle Attract Mode (v5.2) ---- */
static uint64_t g_ft_frames = 0, g_ft_sum_us = 0, g_ft_min_us = 0xFFFFFFFFu, g_ft_max_us = 0;
static uint32_t g_idle_frames = 0;
static int      g_attract_active = 0;
static int      g_attract_gi = -1;

/* Redraw-on-change. The screen is static between inputs, so drawing it 60 times a second only
 * burns the single core and the battery. A frame is drawn while g_redraw_frames > 0; anything that
 * can change the picture re-arms it. REDRAW_MAX_GAP bounds how long a missed trigger could leave a
 * stale picture. Build with -DCURATOR_NO_IDLE_SKIP to draw every frame (used to compare output). */
#define REDRAW_SETTLE_FRAMES 3
#define REDRAW_MAX_GAP       120
static uint32_t g_prev_raw = 0;
static int      g_redraw_frames = REDRAW_SETTLE_FRAMES;
static int      g_frames_since_render = 0;
static long     g_last_minute = -1;
static uint64_t g_render_count = 0;
static int      g_in_render = 0;   /* 1 only while render_*() runs; file I/O in that window is a bug */

static void launch_attract_mode_now(void) {
    g_attract_active = 1;
    g_idle_frames = 0;
    g_attract_gi = pick_surprise_gem(g_attract_gi);
    if (g_attract_gi >= 0) (void)cdb3_get_dossier(g_attract_gi);
    g_redraw_frames = REDRAW_SETTLE_FRAMES;
    g_input_lock_frames = 3;
    curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds);
}

static uint64_t monotonic_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000L);
}

static size_t read_os_rss_bytes(size_t *out_hwm) {
    if (out_hwm) *out_hwm = 0;
#if defined(__APPLE__)
    struct mach_task_basic_info ti;
    mach_msg_type_number_t cnt = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&ti, &cnt) == KERN_SUCCESS)
        return (size_t)ti.resident_size;
    return 0;
#elif defined(__linux__)
    size_t rss = 0, hwm = 0;
    FILE *f = fopen("/proc/self/status", "r");
    if (f) {
        char line[128];
        while (fgets(line, sizeof(line), f)) {
            unsigned long kb = 0;
            if (sscanf(line, "VmRSS: %lu kB", &kb) == 1) rss = (size_t)kb * 1024u;
            else if (sscanf(line, "VmHWM: %lu kB", &kb) == 1) hwm = (size_t)kb * 1024u;
        }
        fclose(f);
    }
    if (out_hwm) *out_hwm = hwm;
    return rss;
#else
    return 0;
#endif
}

void retro_deinit(void) {
    cw_close();
    rec_flush();
    locadora_free_assets();
    close_ra_panel();
    ra_shutdown();
    v8_vec_shutdown();
    if (g_st.screen == SCR_ARTICLE) article_save_reading_progress(1);
    close_sound_museum();
    size_t hwm_b = 0;
    size_t rss_b = read_os_rss_bytes(&hwm_b);
    uint64_t avg_us = g_ft_frames ? (g_ft_sum_us / g_ft_frames) : 0;
    uint64_t min_us = (g_ft_min_us == 0xFFFFFFFFu) ? 0 : g_ft_min_us;
    clog_write("INFO", "EXIT frames=%llu ft_min=%lluus ft_avg=%lluus ft_max=%lluus rss=%zuKB hwm=%zuKB r565=%u png_fb=%u evict=%u",
               (unsigned long long)g_ft_frames, (unsigned long long)min_us, (unsigned long long)avg_us,
               (unsigned long long)g_ft_max_us, rss_b / 1024u, hwm_b / 1024u,
               g_res.r565_hits, g_res.png_fallbacks, g_res.evictions);
    res_clear_all();
    layout_clear();
    v6_free_packs();
    v6_disc_free();
    cdb3_close();
    journal_free();
    free(g_list_idx); g_list_idx = NULL; g_list_cap = g_list_count = 0;
    free(g_tl_row_sel); g_tl_row_sel = NULL; g_tl_row_cap = 0;
    usb_fb_shm_deinit();
    input_deinit();
}

void retro_reset(void) { g_stack_top = 0; nav_switch_top_tab(0); }

bool retro_load_game(const struct retro_game_info *game) {
    (void)game;
    enum retro_pixel_format fmt = RETRO_PIXEL_FORMAT_RGB565;
    if (env_cb) env_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &fmt);
    return true;
}
void retro_unload_game(void) {}

static void render_attract_mode(const CuratorPalette *P) {
    /* Rich Museum Kiosk Showcase — honors P->is_hc High Contrast tokens,
     * interactive [A] Jogar agora + [Y] Ver história + [X] Exposição + clickable exhibition card! */
    hit_clear();
    uint16_t c_bg    = P->is_hc ? P->canvas    : RGB565(9, 13, 21);
    uint16_t c_card  = P->is_hc ? P->surface   : RGB565(18, 25, 38);
    uint16_t c_card2 = P->is_hc ? P->raised    : RGB565(26, 36, 54);
    uint16_t c_fg    = P->is_hc ? P->text      : RGB565(246, 249, 252);
    uint16_t c_fg2   = P->is_hc ? P->text2     : RGB565(182, 198, 218);
    uint16_t c_acc   = P->is_hc ? P->accent    : RGB565(112, 215, 199);
    uint16_t c_onacc = P->is_hc ? P->on_accent : RGB565(10, 26, 24);
    uint16_t c_sep   = P->is_hc ? P->border    : RGB565(42, 54, 74);
    int pt = (g_prefs.language == LANG_PT);

    int gi = g_attract_gi;   /* picked and preloaded in retro_run, outside the render pass */
    fill_rect(g_fb, 0, 0, C_W, C_H, c_bg);

    /* Top cinema header bar with subtle branding + live clock */
    fill_rect(g_fb, 0, 0, C_W, 34, c_card);
    fill_rect(g_fb, 0, 33, C_W, 1, c_sep);
    draw_role_text(g_fb, 24, 8, 320, pt ? "CURATOR OS  ·  MODO MUSEU" : "CURATOR OS  ·  MUSEUM SHOWCASE", c_acc, TYPE_BADGE);
    struct tm tmv;
    char clk[16];
    if (curator_clock_is_valid(&tmv)) snprintf(clk, sizeof(clk), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    else snprintf(clk, sizeof(clk), "--:--");
    int clkw = typo_measure(TYPE_ACTION, clk);
    draw_role_text(g_fb, C_W - 24 - clkw, 6, clkw + 4, clk, c_fg, TYPE_ACTION);

    if (gi >= 0) {
        const Cdb3Dossier *d = cdb3_render_dossier(gi, 0);
        uint16_t pacc = platform_accent_color(gm_plat_id(gi), 1);

        /* Left framed artwork showcase card — load full-res original PNG via unused lightbox slot
         * (zero 150px->270px upscaling blur!), falling back cleanly to .r565 card while loading! */
        fill_rounded(g_fb, 24, 46, 210, 276, 12, c_card, 255);
        stroke_rounded(g_fb, 24, 46, 210, 276, 12, 1, pacc);
        int drew_hd = 0;
        if (d) {
            const char *hd_cov = (gm_use_ptbr(gi) && d->ptbr_cov_off)
                               ? c3_dstr(d, d->ptbr_cov_off) : c3_dstr(d, d->orig_cov_off);
            if (!hd_cov[0] && d->orig_cov_off) hd_cov = c3_dstr(d, d->orig_cov_off);
            if (hd_cov[0]) {
                const ResImgSlot *hslot = NULL;
                if (res_art_query(hd_cov, RES_VAR_LIGHTBOX, 0, &hslot) == RES_ST_READY && hslot) {
                    res_blit_contained(g_fb, P, hslot, 36, 58, 186, 252, 0);
                    drew_hd = 1;
                }
            }
        }
        if (!drew_hd) draw_game_art(g_fb, P, gi, RES_VAR_CARD, 36, 58, 186, 252, 0);
        int ptier = game_prestige_tier(gi);
        if (ptier > 0) draw_classic_badge(g_fb, P, 34, 56, ptier >= 2);
        hit_add(24, 46, 210, 276, HIT_ATTRACT_PLAY, gi, 0);

        /* Right metadata + tightly composed narrative + Play Now CTA */
        int tx = 252, tw = C_W - tx - 24;
        char meta_top[120];
        int yr = gm_year(gi);
        const char *dev = gm_dev(gi);
        if (yr > 0 && dev[0]) snprintf(meta_top, sizeof(meta_top), "%s  ·  %d  ·  %s", gm_plat_name(gi), yr, dev);
        else if (yr > 0)      snprintf(meta_top, sizeof(meta_top), "%s  ·  %d", gm_plat_name(gi), yr);
        else                  snprintf(meta_top, sizeof(meta_top), "%s", gm_plat_name(gi));
        draw_role_text(g_fb, tx, 48, tw, meta_top, c_acc, TYPE_META);

        int ty = 70;
        ty += draw_role_wrapped(g_fb, tx, ty, tw, 2, gm_title(gi), c_fg, TYPE_HERO_TITLE, 66, 134);
        ty += 6;

        /* Compact info pills (PT-BR / Verified Score / Genre) */
        int px = tx;
        char sc_b[64];
        if (find_verified_score_badge(d, sc_b, sizeof(sc_b))) {
            int sw = typo_measure(TYPE_BADGE, sc_b) + 14;
            fill_rounded(g_fb, px, ty, sw, 20, 5, c_card2, 255);
            draw_role_text(g_fb, px + 7, ty + 2, sw - 10, sc_b, c_acc, TYPE_BADGE);
            px += sw + 8;
        }
        if (gm_has_ptbr(gi)) {
            fill_rounded(g_fb, px, ty, 58, 20, 5, P->is_hc ? P->positive_bg : RGB565(22, 68, 46), 255);
            draw_role_text(g_fb, px + 9, ty + 2, 44, "PT-BR", P->is_hc ? P->positive : RGB565(132, 238, 174), TYPE_BADGE);
            px += 66;
        }
        if (gm_genre(gi)[0] && px < C_W - 110) {
            int gw = typo_measure(TYPE_BADGE, gm_genre(gi)) + 14;
            if (px + gw <= C_W - 24) {
                fill_rounded(g_fb, px, ty, gw, 20, 5, c_card2, 255);
                draw_role_text(g_fb, px + 7, ty + 2, gw - 10, gm_genre(gi), c_fg2, TYPE_BADGE);
            }
        }
        ty += 28;

        if (d) {
            const char *hk = (pt && d->hook_pt_off) ? c3_dstr(d, d->hook_pt_off) : c3_dstr(d, d->hook_en_off);
            const char *tr = (pt && d->trivia_pt_off) ? c3_dstr(d, d->trivia_pt_off) : c3_dstr(d, d->trivia_en_off);
            if (hk[0]) {
                ty += draw_role_wrapped_clean(g_fb, tx, ty, tw, 4, hk, c_fg, TYPE_BODY, ty - 2, 266);
                ty += 6;
            }
            if (tr[0] && ty + 22 < 268) {
                draw_role_wrapped_clean(g_fb, tx, ty, tw, 2, tr, c_fg2, TYPE_META, ty - 2, 268);
            }
        }

        /* Vibrant Direct-Play CTA Buttons right inside Attract Mode! */
        int btn_y = 282;
        const char *play_lbl = pt ? "A  Jogar agora" : "A  Play now";
        int bw1 = typo_measure(TYPE_ACTION, play_lbl) + 38;
        if (bw1 < 164) bw1 = 164;
        fill_rounded(g_fb, tx, btn_y, bw1, 38, 9, c_acc, 255);
        icon_play(g_fb, tx + 12, btn_y + 13, c_onacc);
        draw_role_text(g_fb, tx + 28, btn_y + 9, bw1 - 34, play_lbl, c_onacc, TYPE_ACTION);
        hit_add(tx, btn_y, bw1, 38, HIT_ATTRACT_PLAY, gi, 0);

        const char *det_lbl = pt ? "Y  Ver história" : "Y  View story";
        int bw2 = tw - bw1 - 10;
        if (bw2 >= 110) {
            fill_rounded(g_fb, tx + bw1 + 10, btn_y, bw2, 38, 9, c_card2, 255);
            stroke_rounded(g_fb, tx + bw1 + 10, btn_y, bw2, 38, 9, 1, c_sep);
            int dlw = typo_measure(TYPE_ACTION, det_lbl);
            draw_role_text(g_fb, tx + bw1 + 10 + (bw2 - dlw) / 2, btn_y + 9, bw2 - 12, det_lbl, c_fg, TYPE_ACTION);
            hit_add(tx + bw1 + 10, btn_y, bw2, 38, HIT_ATTRACT_DETAILS, gi, 0);
        }
    }

    /* Full-width Museum Exhibition Fact Strip */
    if (g_cdb3.loaded && g_cdb3.exhibit_count > 0) {
        uint32_t ei = (g_idle_frames / 360u) % g_cdb3.exhibit_count;
        const Cdb3ExhibitHdr *ex = &g_cdb3.exhibits[ei];
        fill_rounded(g_fb, 24, 338, C_W - 48, 96, 11, c_card, 255);
        fill_rounded(g_fb, 24, 338, 5, 96, 2, c_acc, 255);
        stroke_rounded(g_fb, 24, 338, C_W - 48, 96, 11, 1, c_sep);
        const char *et = pt ? c3_str(ex->title_pt_str) : c3_str(ex->title_en_str);
        const char *eh = pt ? c3_str(ex->hook_pt_str) : c3_str(ex->hook_en_str);
        char ex_eye[128];
        snprintf(ex_eye, sizeof(ex_eye), "%s  ·  %s", pt ? "EXPOSIÇÃO DO MUSEU" : "MUSEUM EXHIBITION", c3_str(ex->era_str));
        draw_role_text(g_fb, 40, 346, C_W - 80, ex_eye, c_acc, TYPE_BADGE);
        draw_role_text(g_fb, 40, 364, C_W - 80, et, c_fg, TYPE_ACTION);
        draw_role_wrapped_clean(g_fb, 40, 386, C_W - 80, 2, eh, c_fg2, TYPE_META, 382, 430);
        hit_add(24, 338, C_W - 48, 96, HIT_ATTRACT_EXHIBIT, (int)ei, 0);
    }

    /* Clean cinema bottom hint bar */
    fill_rect(g_fb, 0, C_H - 32, C_W, 32, c_card);
    fill_rect(g_fb, 0, C_H - 32, C_W, 1, c_sep);
    draw_role_text(g_fb, 20, C_H - 23, C_W - 40,
                   pt ? "[A] Jogar   ·   [Y] História   ·   [X] Exposição   ·   [←/→] Próximo   ·   [B] Voltar"
                      : "[A] Play   ·   [Y] Story   ·   [X] Exhibit   ·   [←/→] Next   ·   [B] Back",
                   c_fg2, TYPE_BADGE);
}

int curator_handle_click(int x, int y);

void retro_run(void) {
    uint64_t t_start = monotonic_us();
    uint32_t raw = 0;
    if (input_state_cb) {
        if (input_poll_cb) input_poll_cb();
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
    raw = input_get_raw_state();

    /* Poll remote USB 640x480 clicks from Mac R36HD Studio */
    int vcx = 0, vcy = 0, got_vclick = 0;
    if (input_poll_virt_click(&vcx, &vcy)) {
        got_vclick = 1;
        g_idle_frames = 0;
        int handled = curator_handle_click(vcx, vcy);
        if (g_attract_active && !handled) { g_attract_active = 0; g_input_lock_frames = 2; }
    }

    if (g_attract_active && raw != 0) {
        /* Interactive Attract Mode controls: A=Play Now, Y=Details, X=Open Exhibit, Left/Right=Next game, B/other=Wake! */
        input_update();
        if (input_was_pressed(FROG_BTN_X) && g_cdb3.loaded && g_cdb3.exhibit_count > 0) {
            uint32_t ei = (g_idle_frames / 360u) % g_cdb3.exhibit_count;
            g_attract_active = 0; g_idle_frames = 0; g_input_lock_frames = 4;
            res_slot_free(&g_res.lightbox, &g_res.mem_lightbox_bytes);
            act_open_exhibit((int)ei);
        } else if (btn_confirm_pressed() && g_attract_gi >= 0) {
            int gi = g_attract_gi;
            g_attract_active = 0; g_idle_frames = 0; g_input_lock_frames = 4;
            attempt_launch_game(gi);
        } else if (input_was_pressed(FROG_BTN_Y) && g_attract_gi >= 0) {
            int gi = g_attract_gi;
            g_attract_active = 0; g_idle_frames = 0; g_input_lock_frames = 4;
            act_open_details_tab(gi, 0);
        } else if (input_was_pressed(FROG_BTN_RIGHT) || input_was_pressed(FROG_BTN_LEFT)) {
            g_attract_gi = pick_surprise_gem(g_attract_gi);
            (void)cdb3_get_dossier(g_attract_gi);
            g_redraw_frames = REDRAW_SETTLE_FRAMES;
            curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
        } else if (btn_back_pressed() || input_was_pressed(FROG_BTN_START) || input_was_pressed(FROG_BTN_SELECT)) {
            g_attract_active = 0; g_idle_frames = 0; g_input_lock_frames = 4;
            res_slot_free(&g_res.lightbox, &g_res.mem_lightbox_bytes);
            curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
        }
    } else if (raw != 0 || got_vclick) {
        g_idle_frames = 0;
        g_home_hero_timer = 0;
    } else {
        g_idle_frames++;
        if (g_idle_frames == 3600 && g_st.screen != SCR_WORLD) g_attract_active = 1; /* 60s idle -> Museum Attract Mode */
    }

    /* Refresh USB bridge status from tmpfs (~0.5s) and battery/charging ADC (~2s) */
    int usb_st_changed = 0;
    if ((++g_usb_poll_tick % 30u) == 0) usb_st_changed = usb_refresh_state();
    int batt_changed = hw_power_poll();

    /* Automatic Idle Power-Off on battery (disabled while charging or connected to Mac USB Live) */
    int idle_po_secs = -1;
    if (g_prefs.auto_poweroff_min > 0 && !hw_power_is_charging() &&
        strcmp(g_usb_state, "connected") != 0) {
        uint32_t limit_frames = (uint32_t)g_prefs.auto_poweroff_min * 60u * 60u;
        if (g_idle_frames >= limit_frames) {
            trigger_safe_shutdown("idle_timeout");
            return;
        }
        if (g_idle_frames + 1800u >= limit_frames) {
            idle_po_secs = (int)((limit_frames - g_idle_frames + 59u) / 60u);
        }
    }

    /* Pending USB MTP splash countdown: draw visible "Modo USB MTP Ativo" screen before exit */
    if (g_pending_mtp_launch > 0) {
        const CuratorPalette *P = curator_active_palette();
        render_mtp_splash(P);
        usb_fb_shm_publish();
        if (video_cb) video_cb(g_fb, C_W, C_H, C_W * sizeof(uint16_t));
        g_pending_mtp_launch--;
        if (g_pending_mtp_launch == 0) {
            char lf[512], ltmp[520];
            snprintf(lf, sizeof(lf), "%s/cubegm/frogui_launch.txt", SD_ROOT);
            snprintf(ltmp, sizeof(ltmp), "%s.tmp", lf);
            FILE *f = fopen(ltmp, "w");
            if (f) {
                fprintf(f, "standalone\n/mnt/sdcard/cubegm/usb_mtp.sh\n");
                fflush(f); fsync(fileno(f)); fclose(f);
                rename(ltmp, lf);
            }
            if (env_cb) env_cb(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
        }
        return;
    }

    /* 1. Input & State Transition */
    if (!g_attract_active) handle_input();
    if (g_st.screen==SCR_WORLD && !g_error_modal && cw_tick() && !g_redraw_frames) g_redraw_frames=1;

    /* 2. Per-frame work that may touch the SD card. All of it runs OUTSIDE drawing. */
    res_begin_frame(g_cdb3.generation);
    int q_before = g_res.q_cnt;
    res_pump_io(3, 2500);
    int art_changed = (g_res.q_cnt != q_before);
    int dossier_ready = cdb3_service_requests();
    int v8_ai_ready = g_v8_oracle_open ? v8_oracle_poll_async() : 0;
    if (g_attract_active && (g_attract_gi < 0 || (g_idle_frames % 360) == 0)) {
        g_attract_gi = pick_surprise_gem(g_attract_gi);   /* next slide: pick and load it here */
        (void)cdb3_get_dossier(g_attract_gi);
        g_redraw_frames = REDRAW_SETTLE_FRAMES;
    }
    if (!g_attract_active && g_st.screen == SCR_HOME && g_home_dirty) build_home_feed();
    int home_hero_ticked = 0;
    if (!g_attract_active && g_st.screen == SCR_HOME && g_st.focus_zone == 1 && g_st.sel == 0 && raw == 0 && !got_vclick &&
        !g_v8_oracle_open && !g_stats_modal_open && !g_surprise_open && !g_lang_welcome_open &&
        !g_switcher_open && !g_error_modal && !g_hw_modal_open && !g_letter_picker_open &&
        !g_lightbox_open && !g_clock_modal_open && !g_logs_modal_open && !g_note_ed_open &&
        !g_sound_museum_open) {
        home_hero_ticked = home_hero_auto_tick();
    }

    /* Advance artwork only after a pause. Never advance the selected game. */
    int gallery_game = -1;
    if (!g_attract_active && !g_prefs.static_bg && !g_prefs.high_contrast && !g_prefs.reduce_motion &&
        !g_lightbox_open && !g_surprise_open && !g_v8_oracle_open && !g_stats_modal_open &&
        !g_error_modal && !g_switcher_open && !g_lang_welcome_open && !g_emu_modal_open &&
        !g_ra_panel_open && !g_ver_exp_open && !g_secrets_open) {
        if (g_st.screen == SCR_RADAR && g_st.sel >= 0 && g_st.sel < vault_count[g_st.sub_tab])
            gallery_game = vault_items[g_st.sub_tab][g_st.sel];
        else if (g_st.screen == SCR_DETAILS && g_st.focus_zone == 1) gallery_game = g_st.param;
        else if (g_st.screen == SCR_HOME && g_st.sel == 0 && g_st.focus_zone == 1 &&
                 g_home_row_cnt && g_home_rows[0].kind == HROW_HERO)
            gallery_game = g_home_rows[0].items[g_home_row_sel[0]];
    }
    static unsigned gallery_ticks;
    if (gallery_game != stage_game || raw || got_vclick) {
        stage_game = gallery_game; stage_frame = 0; gallery_ticks = 0;
    }
    int shots = gm_gal_count(stage_game);
    if (shots > 1 && !(stage_game == stage_resume && g_st.screen == SCR_HOME) && ++gallery_ticks >= 210) {
        stage_frame = (stage_frame + 1) % shots;
        gallery_ticks = 0;
        ui_trigger_stage_fade();
    }

    /* 3. Can the picture have changed since the last drawn frame? */
    const CuratorPalette *P = curator_active_palette();
    long minute_now = (long)(time(NULL) / 60);
    int changed = (g_st.screen == SCR_WORLD)
               || (raw != 0) || (raw != g_prev_raw) || (g_input_lock_frames > 0)
               || got_vclick || usb_st_changed || batt_changed || home_hero_ticked
               || (idle_po_secs >= 0 && (g_idle_frames % 30u) == 0)
               || art_changed || (g_res.q_cnt > 0)             /* art arrived or is still queued */
               || dossier_ready || (g_c3_req_cnt > 0)          /* text arrived or is still wanted */
               || v8_ai_ready || (g_v8_oracle_open && g_v8_llm_busy)
               || (g_toast_frames > 0)
               || (g_turbo_overlay_frames > 0)
               || (g_focus_pulse > 0)
               || (g_trans_frames > 0)
               || (g_stage_fade > 0)
               /* g_list_dirty / g_home_dirty are NOT triggers: they are only ever set by input, which
                * already re-arms the redraw, and they stay set on screens that have no list to rebuild. */
               || (minute_now != g_last_minute);               /* clock in the top bar, day/night switch */
    /* Animated screens: Series backdrop at 30 Hz; Sound Museum uses ultra-fast partial-rect
     * VU-bar repaint at 10 Hz (<0.2 ms on MIPS 74Kc) so full-screen redraws NEVER cause ALSA audio crackle! */
    int anim = !g_attract_active && !g_prefs.reduce_motion && (g_usb_poll_tick & 1u)
            && ((g_st.screen == SCR_SERIES_DETAIL && !P->is_hc && !g_prefs.static_bg)
                || g_st.screen == SCR_LOCADORA);
    int sm_bars_only = !g_attract_active && !g_prefs.reduce_motion && !changed
            && g_redraw_frames == 0 && g_sound_museum_open && sound_museum_is_playing()
            && ((g_usb_poll_tick % 6u) == 0);
    if (anim && g_redraw_frames == 0) g_redraw_frames = 1;
    g_prev_raw = raw;
    g_last_minute = minute_now;
    if (changed) { g_redraw_frames = REDRAW_SETTLE_FRAMES; sm_bars_only = 0; }
    if (++g_frames_since_render >= REDRAW_MAX_GAP && g_redraw_frames == 0 && !sm_bars_only) g_redraw_frames = 1;
#ifdef CURATOR_NO_IDLE_SKIP
    g_redraw_frames = REDRAW_SETTLE_FRAMES;
    sm_bars_only = 0;
#endif
    int do_render = (g_redraw_frames > 0);
    if (do_render) {
        g_redraw_frames--; g_frames_since_render = 0; g_render_count++;
        if (g_focus_pulse > 0) g_focus_pulse--;
        if (g_trans_frames > 0) g_trans_frames--;
        if (g_stage_fade > 0) g_stage_fade--;
    }

    /* 4. Render pass. No file I/O in here: dossiers and art are cache lookups only. */
    g_in_render = 1;
    if (sm_bars_only && !do_render) {
        render_sound_museum_bars_only(P);
        g_frames_since_render = 0;
    } else if (!do_render) {
        /* Nothing changed: g_fb still holds the last picture and is presented again below. */
    } else if (g_attract_active) {
        render_attract_mode(P);
        if (idle_po_secs >= 0) render_idle_poweroff_banner(P, idle_po_secs);
    } else if (g_lightbox_open) {
        hit_clear();
        render_lightbox(P); /* Skip hidden Details page — saves 178,584 blended px/frame! */
        if (idle_po_secs >= 0) render_idle_poweroff_banner(P, idle_po_secs);
    } else {
        hit_clear();
        fill_rect(g_fb, 0, 0, C_W, C_H, P->canvas);
        /* Large modals cover 78-88% of the screen: the screen behind them is not drawn at all and the
         * margin becomes a flat dimmed canvas (modal_scrim). Saves a full screen render plus a 307,200-px
         * blend per frame, and the hidden screen can no longer fight the modal for the hero image slot. */
        g_modal_bg_flat = g_surprise_open || g_secrets_open || g_ver_exp_open || g_stats_modal_open ||
                          g_hw_modal_open || g_sound_museum_open || g_note_ed_open || g_logs_modal_open ||
                          g_emu_modal_open || g_ra_panel_open || g_v8_oracle_open;

        if (g_modal_bg_flat) {
            /* screen intentionally skipped */
        } else {
        if (g_st.screen != SCR_DETAILS && g_st.screen != SCR_SERIES_DETAIL &&
            g_st.screen != SCR_HOME && g_st.screen != SCR_ARTICLE &&
            g_st.screen != SCR_VOICES && g_st.screen != SCR_ENTITIES &&
            g_st.screen != SCR_ENTITY_DETAIL && g_st.screen != SCR_RADAR &&
            g_st.screen != SCR_BRAZIL_SHELF && g_st.screen != SCR_FM_SESSION &&
            g_st.screen != SCR_LOCADORA && g_st.screen != SCR_WORLD) {
            render_top_bar(P);
        }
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
            case SCR_VOICES:        render_voices(P); break;
            case SCR_ENTITIES:      render_entities(P); break;
            case SCR_ENTITY_DETAIL: render_entity_detail(P); break;
            case SCR_RADAR:         render_radar(P); break;
            case SCR_BRAZIL_SHELF:  render_cultures_atlas(P); break;
            case SCR_FM_SESSION:    render_fm_session(P); break;
            case SCR_LOCADORA:      render_locadora(P); break;
            case SCR_WORLD:         cw_draw(P); break;
        }
        }
        focus_ring_flush(g_fb, 0);   /* screen cursor goes under any overlay */

        if (g_letter_picker_open)    render_letter_picker(P);
        if (g_year_picker_open)      render_year_picker(P);
        if (g_tl_series_picker_open) render_tl_series_picker(P);
        if (g_surprise_open)         render_surprise_modal(P);
        if (g_switcher_open)         render_switcher_modal(P);
        if (g_secrets_open)          render_secrets_drawer(P);
        if (g_ra_panel_open)         render_ra_panel(P);
        if (g_v8_oracle_open)        render_v8_oracle(P);
        if (g_ver_exp_open)          render_version_explorer_modal(P);
        if (g_error_modal)           render_error_modal(P);
        if (g_stats_modal_open)   render_journal_passport_modal(P);
        if (g_hw_modal_open)      render_hardware_modal(P);
        if (g_sound_museum_open)  render_sound_museum(P);
        if (g_note_ed_open)       render_note_editor_modal(P);
        if (g_clock_modal_open)   render_clock_modal(P);
        if (g_logs_modal_open)    render_logs_modal(P);
        if (g_usb_modal_open)     render_usb_modal(P);
        if (g_emu_modal_open)     render_emu_modal(P);
        if (g_lang_welcome_open)  render_lang_welcome_modal(P);
        if (g_turbo_overlay_frames > 0) render_turbo_letter_overlay(P);

        if (g_toast_frames > 0) {
            g_toast_frames--;
            int tw = typo_measure(TYPE_ACTION, g_toast_msg) + 28;
            if (tw > C_W - 40) tw = C_W - 40;
            int tx = (C_W - tw) / 2, ty = C_H - 72;
            if (g_st.screen == SCR_WORLD && !cw.book) /* clear of dialogue, prompt and map */
                ty = cw.active_node && !cw.tip && cw_box_y > 60 ? cw_box_y - 38 : cw.active_node ? ty - 118 : ty - 54 < cw_say_y - 34 ? ty - 54 : cw_say_y - 34;
            fill_rounded(g_fb, tx, ty, tw, 30, 8, P->text, 255);
            draw_role_text(g_fb, tx + 14, ty + 6, tw - 28, g_toast_msg, P->canvas, TYPE_ACTION);
        }
        if (idle_po_secs >= 0) render_idle_poweroff_banner(P, idle_po_secs);
    }
    if (do_render) focus_ring_flush(g_fb, 1);   /* overlay / attract / lightbox cursors; decides snap-in */
    g_in_render = 0;

    uint64_t dt_us = monotonic_us() - t_start;
    g_ft_frames++;
    g_ft_sum_us += dt_us;
    if (dt_us < g_ft_min_us) g_ft_min_us = dt_us;
    if (dt_us > g_ft_max_us) g_ft_max_us = dt_us;

    cw_score_prepare(g_st.screen==SCR_WORLD && !sound_museum_is_playing());
    curator_audio_step(g_prefs.ui_sounds, g_st.screen!=SCR_WORLD && g_prefs.ambient_music &&
                       !sound_museum_is_playing(), audio_batch_cb, audio_cb);
    if (do_render || (sm_bars_only && (g_usb_poll_tick % 30u) == 0)) usb_fb_shm_publish();
    if (video_cb) video_cb(g_fb, C_W, C_H, C_W * sizeof(uint16_t));

#ifdef __linux__
    /* Exact 60.00 Hz monotonic frame pacer anchored to t_start (includes video_cb & audio_batch_cb):
     * Never double-sleeps when picoarch already synced on audio/vsync, eliminating menu audio underruns! */
    static uint64_t s_next_frame_us = 0;
    uint64_t now_us = monotonic_us();
    uint64_t frame_elapsed = now_us - t_start;
    if (s_next_frame_us == 0 || now_us > s_next_frame_us + 50000ULL) {
        s_next_frame_us = t_start + 16667ULL;
    } else {
        if (frame_elapsed < 15500ULL && now_us < s_next_frame_us) {
            uint64_t rem = s_next_frame_us - now_us;
            if (rem > 16500ULL) rem = 16500ULL;
            usleep((useconds_t)rem);
        }
        s_next_frame_us += 16667ULL;
    }
#endif
}

/* ---- Exact 640x480 Pointer Click Dispatch (100% Unified with Controller Actions!) ---- */
int curator_handle_click(int x, int y) {
    g_redraw_frames = REDRAW_SETTLE_FRAMES;
    for (int i = g_hit_count - 1; i >= 0; i--) {
        const HitRect *h = &g_hits[i];
        if (x < h->x || x >= h->x + h->w || y < h->y || y >= h->y + h->h) continue;
        switch (h->act) {
            case HIT_NONE: return 1;
            case HIT_MODAL_CLOSE:
                g_letter_picker_open = g_year_picker_open = g_tl_series_picker_open = g_surprise_open = g_switcher_open = g_error_modal = g_lightbox_open = 0;
                g_stats_modal_open = g_clock_modal_open = g_logs_modal_open = g_usb_modal_open = g_emu_modal_open = g_secrets_open = g_ver_exp_open = 0;
                g_note_ed_open = g_hw_modal_open = 0;
                close_ra_panel();
                v8_oracle_close();
                close_sound_museum();
                res_slot_free(&g_res.lightbox, &g_res.mem_lightbox_bytes);
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return 1;
            case HIT_V8_ORACLE_TAB:
                if (g_v8_oracle_open) {
                    g_v8_oracle_tab = h->a % 4;
                    g_v8_oracle_sel = 0; g_v8_oracle_scroll = 0;
                    if (g_v8_oracle_tab == 3 && !g_v8_oracle_reply[0]) v8_oracle_generate_pitch();
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_V8_ORACLE_CHIP:
                if (g_v8_oracle_open && h->a >= 0 && h->a < V8_TAG_COUNT) {
                    g_v8_chip_sel = h->a;
                    g_v8_oracle_zone = 0;
                    g_v8_tag_mask ^= (1u << g_v8_chips[h->a].bit);
                    v8_compute_tag_query();
                    g_v8_oracle_sel = 0; g_v8_oracle_scroll = 0;
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_V8_ORACLE_PRESET:
                if (g_v8_oracle_open && h->a >= 0 && h->a < V8_PRESET_COUNT) {
                    g_v8_oracle_anchor_i = h->a;
                    g_v8_oracle_partner = v8_find_preset_gi(h->a, g_v8_oracle_gi);
                    if (g_v8_oracle_partner >= 0) v8_compute_mashup(g_v8_oracle_gi, g_v8_oracle_partner);
                    g_v8_oracle_sel = 0;
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_V8_ORACLE_ROW:
                if (g_v8_oracle_open) {
                    const V8Match *res = (g_v8_oracle_tab == 0) ? g_v8_tag_res
                                       : (g_v8_oracle_tab == 1) ? g_v8_mash_res : g_v8_swap_res;
                    int rcnt = (g_v8_oracle_tab == 0) ? g_v8_tag_cnt
                             : (g_v8_oracle_tab == 1) ? g_v8_mash_cnt : g_v8_swap_cnt;
                    if (h->a >= 0 && h->a < rcnt) {
                        int target_gi = res[h->a].gi;
                        g_v8_oracle_sel = h->a;
                        copilot_dossier(target_gi);
                    }
                }
                return 1;
            case HIT_V8_ORACLE_ACT:
                if (g_v8_oracle_open) {
                    if (h->a == 0) {
                        g_v8_oracle_prompt_i++;
                        v8_oracle_generate_pitch();
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    } else if (h->a == 1) {
                        g_prefs.couch_friend_mode = (g_prefs.couch_friend_mode + 1) % 3;
                        curator_prefs_save();
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    } else if (h->a == 2) {
                        g_v8_oracle_anchor_i = (g_v8_oracle_anchor_i + 1) % V8_PRESET_COUNT;
                        g_v8_oracle_partner = v8_find_preset_gi(g_v8_oracle_anchor_i, g_v8_oracle_gi);
                        if (g_v8_oracle_partner >= 0) v8_compute_mashup(g_v8_oracle_gi, g_v8_oracle_partner);
                        g_v8_oracle_sel = 0;
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    } else if (h->a == 3) {
                        int play_gi = g_v8_oracle_gi;
                        if (g_v8_oracle_tab < 3) {
                            const V8Match *res = (g_v8_oracle_tab == 0) ? g_v8_tag_res
                                               : (g_v8_oracle_tab == 1) ? g_v8_mash_res : g_v8_swap_res;
                            int rcnt = (g_v8_oracle_tab == 0) ? g_v8_tag_cnt
                                     : (g_v8_oracle_tab == 1) ? g_v8_mash_cnt : g_v8_swap_cnt;
                            if (g_v8_oracle_sel < 0 || g_v8_oracle_sel >= rcnt) return 1;
                            play_gi = res[g_v8_oracle_sel].gi;
                        }
                        v8_oracle_close();
                        if (play_gi >= 0 && gm_avail(play_gi)) attempt_launch_game(play_gi);
                    } else if (h->a == 4) {
                        v8_oracle_close();
                        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
                    } else if (h->a == 5) {
                        g_v8_tag_mask = 0;
                        v8_compute_tag_query();
                        g_v8_oracle_sel = 0; g_v8_oracle_scroll = 0;
                        curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                    } else if (h->a == 6 && h->b >= 0 && h->b < gm_count()) {
                        copilot_dossier(h->b);
                    }
                }
                return 1;
            case HIT_TOP_TAB: nav_switch_top_tab(h->a); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_TOP_SEARCH:
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                g_search_kbd_focus = 1;
                if (g_st.screen != SCR_SEARCH) nav_push(SCR_SEARCH, 0);
                return 1;
            case HIT_TOP_THEME:
                if (g_prefs.high_contrast) g_prefs.high_contrast = 0;
                else g_prefs.appearance = curator_active_palette()->is_dark ? APPEAR_DAY : APPEAR_NIGHT;
                curator_prefs_save(); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
            case HIT_HOME_REFRESH: home_refresh_picks(); return 1;
            case HIT_HOME_PICK:
                g_home_manual_pick = 1;
                g_st.sel = 0;
                g_st.focus_zone = 1;
                g_home_row_sel[0] = h->a;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_HOME_HERO_PLAY:   act_activate_home_item(0, h->a); return 1;
            case HIT_HOME_HERO_DETAIL: act_open_details_tab(h->a, 0); return 1;
            case HIT_HOME_SPOT_PLAY:   attempt_launch_game(h->a); return 1;
            case HIT_HOME_SPOT_STORY:  act_open_details_tab(h->a, 1); return 1;
            case HIT_HOME_SHELF_ITEM:  act_activate_home_item(h->a, h->b); return 1;
            case HIT_LIB_SUBTAB: g_st.focus_zone = 1; g_st.sub_tab = h->a; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_LIB_ITEM:
                g_st.focus_zone = 1; g_st.sel = h->a; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                if (g_st.sub_tab == 0) { nav_push(SCR_CONSOLE, h->a); g_st.sort_mode = 3; g_list_dirty = 1; }
                else if (g_st.sub_tab == 2) nav_push(SCR_COLLECTION, h->a);
                else if (h->a < g_list_count) act_open_details_tab(g_list_idx[h->a], 0);
                return 1;
            case HIT_CON_TOOLBAR:
                g_st.focus_zone = 2; g_st.sub_tab = h->a; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                if (h->a == 0) { if (g_st.sort_mode != 0) { g_st.sort_mode = 0; rebuild_current_list(); } compute_letter_buckets(); g_letter_picker_open = 1; }
                else if (h->a == 1) { g_st.filter_mode = (g_st.filter_mode + 1) % 7; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; }
                else if (h->a == 2) { g_st.sort_mode = (g_st.sort_mode + 1) % 4; g_list_dirty = 1; }
                else if (h->a == 3) { g_prefs.view_mode = !g_prefs.view_mode; curator_prefs_save(); }
                return 1;
            case HIT_CON_ROW:
                g_st.focus_zone = 1;
                if (g_st.sel == h->a && h->a < g_list_count) act_open_details_tab(g_list_idx[h->a], 0);
                else { g_st.sel = h->a; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                return 1;
            case HIT_CON_PREVIEW: act_open_details_tab(h->a, 0); return 1;
            case HIT_COL_SUBTAB: g_st.focus_zone = 1; g_st.sub_tab = h->a; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_COL_ROW: g_st.focus_zone = 1; g_st.sel = h->a; if (h->a < g_list_count) act_open_details_tab(g_list_idx[h->a], 0); return 1;
            case HIT_DET_BACK:
                if (g_st.screen == SCR_ARTICLE) article_save_reading_progress(1);
                g_details_scroll_px = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); nav_pop(); return 1;
            case HIT_DET_PLAY:
                if (g_st.param >= 0 && g_st.param < gm_count()) {
                    g_st.focus_zone = 1; g_st.sel = 0;
                    if (gm_avail(g_st.param)) attempt_launch_game(g_st.param);
                    else { gm_set_status(g_st.param, gm_status(g_st.param) == USTATUS_WANT ? USTATUS_NONE : USTATUS_WANT); db_save_user_status(); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
                }
                return 1;
            case HIT_DET_FAV: g_st.focus_zone = 1; g_st.sel = 1; act_toggle_favorite(g_st.param); return 1;
            case HIT_DET_TAB: g_st.sub_tab = h->a; g_st.focus_zone = (h->a == 1 || h->a == 2 || h->a == 3) ? 3 : 2; g_st.scroll = 0; g_details_scroll_px = 0; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_DET_SERIES: act_open_series(h->a); return 1;
            case HIT_DET_GALLERY_IMG: open_gallery_lightbox(g_st.param, h->a); return 1;
            case HIT_LIGHTBOX_NAV: {
                const Cdb3Dossier *d = (g_lightbox_gi >= 0) ? cdb3_get_dossier(g_lightbox_gi) : NULL;
                int gcnt = (d ? (int)d->gallery_cnt : 0) + g_user_shot_cnt;
                if (gcnt > 1) { g_lightbox_idx = (g_lightbox_idx + h->a + gcnt) % gcnt; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                return 1;
            }
            case HIT_DET_REL_ROW: act_open_details_tab(h->a, 0); return 1;
            case HIT_DET_MORE_ROW:
                if (g_st.param >= 0 && g_st.param < gm_count()) {
                    g_st.focus_zone = 3; g_st.scroll = h->a;
                    act_apply_det_more(g_st.param, h->a, 1);
                }
                return 1;
            case HIT_DET_RA_CARD:
                if (h->a >= 0 && h->a < gm_count()) {
                    open_ra_panel(h->a);
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_MUSEUM_WING: open_archive_wing(h->a); return 1;
            case HIT_MUSEUM_SUBTAB: g_st.sub_tab = h->a; g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_MUSEUM_ROW:
                g_st.focus_zone = 1;
                if (g_st.sub_tab == 3) g_st.sel = h->b;
                else g_st.sel = h->a;
                act_open_exhibit(h->a); return 1;
            case HIT_ACERVO_PLAT_BTN: g_acervo_plat_filter = (g_acervo_plat_filter + 1) % (MAX_PLATFORMS + 1); g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
            case HIT_ACERVO_QUICK_BTN: g_acervo_quick_filter = (g_acervo_quick_filter + 1) % 3; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
            case HIT_PERCURSOS_MODE: g_percursos_mode = h->a; g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_PERCURSOS_QUICK_BTN: g_percursos_quick_filter = (g_percursos_quick_filter + 1) % 3; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
            case HIT_SERIES_CARD: g_st.focus_zone = 1; g_st.sel = h->a; act_open_series(h->a); return 1;
            case HIT_SERIES_GAME: g_st.sel = h->b; act_open_details_tab(h->a, 0); return 1;
            case HIT_TL_YEAR_BTN:
                tl_ensure_ready();
                if (g_tl_active_cnt > 0) {
                    g_year_picker_sel = (g_st.sel < g_tl_active_cnt) ? g_st.sel : 0;
                    g_year_picker_open = 1;
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_TL_PLAT_BTN:
                tl_cycle_plat_filter();
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
            case HIT_TL_SERIES_BTN:
                g_tl_series_picker_sel = g_tl_series_filter;
                g_tl_series_picker_open = 1;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
            case HIT_TL_CLEAR_BTN:
                g_tl_plat_filter = 0;
                g_tl_series_filter = 0;
                g_tl_history_run = 0;
                g_tl_dirty = 1;
                tl_ensure_ready();
                g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1;
                show_toast(g_prefs.language == LANG_PT ? "Filtros limpos" : "Filters cleared");
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return 1;
            case HIT_TL_CHIP:
                tl_ensure_ready();
                if (h->a >= 0 && h->a < g_tl_active_cnt) {
                    g_st.sel = h->a; g_st.scroll = h->a; g_st.focus_zone = 1;
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_TL_JUMP_PREV:
                tl_ensure_ready();
                if (g_tl_active_cnt > 0) {
                    g_st.sel = (g_st.sel >= 5) ? g_st.sel - 5 : 0;
                    g_st.scroll = g_st.sel; g_st.focus_zone = 1;
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_TL_JUMP_NEXT:
                tl_ensure_ready();
                if (g_tl_active_cnt > 0) {
                    g_st.sel = (g_st.sel + 5 < g_tl_active_cnt) ? g_st.sel + 5 : g_tl_active_cnt - 1;
                    g_st.scroll = g_st.sel; g_st.focus_zone = 1;
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_TL_GAME: {
                tl_ensure_ready();
                if (h->a >= 0 && h->a < g_tl_active_cnt) {
                    int yi = g_tl_active_years[h->a];
                    g_st.sel = h->a;
                    if (g_tl_row_sel && yi < g_tl_row_cap) g_tl_row_sel[yi] = h->b;
                    int gi = tl_year_nth_game(yi, h->b);
                    if (gi >= 0) act_open_details_tab(gi, 0);
                }
                return 1;
            }
            case HIT_CAT_SLICE: g_cat_bucket = h->a; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_CAT_GAME: g_st.sel = h->a; if (h->a < g_list_count) act_open_details_tab(g_list_idx[h->a], 0); return 1;
            case HIT_YEAR_CELL: g_st.sel = h->a; g_st.scroll = h->a; g_st.focus_zone = 1; g_year_picker_open = 0; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
            case HIT_TL_SERIES_CELL: g_tl_series_picker_open = 0; tl_select_series_filter(h->a); ui_trigger_transition(1); curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds); return 1;
            case HIT_ARTICLE_GAME: article_save_reading_progress(1); act_open_details_tab(h->a, 0); return 1;
            case HIT_SEARCH_KEY: {
                g_search_kbd_focus = 1; g_search_kbd_r = h->a; g_search_kbd_c = h->b;
                char ch = KBD_ROWS[h->a][h->b]; size_t l = strlen(g_search_query);
                if (ch == ' ') g_search_query[0] = '\0';
                else if (ch == '_') { if (l + 1 < sizeof(g_search_query)) { g_search_query[l] = ' '; g_search_query[l + 1] = '\0'; } }
                else if (ch == '<') { if (l > 0) g_search_query[l - 1] = '\0'; }
                else if (ch == '>') { g_search_kbd_focus = 0; return 1; }
                else if (l + 1 < sizeof(g_search_query)) { g_search_query[l] = ch; g_search_query[l + 1] = '\0'; }
                g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            }
            case HIT_SEARCH_ROW: g_search_kbd_focus = 0; g_st.sel = h->a; if (h->a < g_list_count) act_open_details_tab(g_list_idx[h->a], 0); return 1;
            case HIT_SETTING_ROW: g_st.focus_zone = 1; g_st.sel = h->a; act_apply_setting(h->a, 1); return 1;
            case HIT_EMU_ROW: g_emu_modal_sel = h->a; act_apply_emu_option(h->a, 1); return 1;
            case HIT_LETTER_CELL: jump_to_letter_bucket(h->a); g_letter_picker_open = 0; g_st.focus_zone = 1; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
            case HIT_SURPRISE_BTN:
                g_surprise_btn = h->a;
                if (h->a == 0) { g_surprise_open = 0; attempt_launch_game(g_surprise_game_idx); }
                else if (h->a == 1) { g_surprise_open = 0; act_open_details_tab(g_surprise_game_idx, 0); }
                else { g_surprise_game_idx = pick_surprise_gem(g_surprise_game_idx); (void)cdb3_get_dossier(g_surprise_game_idx); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                return 1;
            case HIT_SWITCHER_ROW: if (h->a < g_switcher_cnt) { int gi = g_switcher_games[h->a]; g_switcher_open = 0; attempt_launch_game(gi); } return 1;
            case HIT_ERROR_BTN: g_error_modal = 0; if (h->a == 0) { g_force_storage_err = 0; db_load_all(); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); } else curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return 1;
            case HIT_RANDOM_SERIES: act_open_random_series(h->a); return 1;
            case HIT_ATTRACT_PLAY:
                g_attract_active = 0; g_idle_frames = 0; g_input_lock_frames = 3;
                if (h->a >= 0 && h->a < gm_count()) attempt_launch_game(h->a);
                return 1;
            case HIT_ATTRACT_DETAILS:
                g_attract_active = 0; g_idle_frames = 0; g_input_lock_frames = 3;
                if (h->a >= 0 && h->a < gm_count()) act_open_details_tab(h->a, 0);
                return 1;
            case HIT_ATTRACT_EXHIBIT:
                g_attract_active = 0; g_idle_frames = 0; g_input_lock_frames = 3;
                act_open_exhibit(h->a);
                return 1;
            case HIT_SURPRISE_MODE_TOGGLE:
                g_surprise_mystery = !g_surprise_mystery;
                if (g_surprise_mystery) mystery_pick_next();
                else { wtp_build_picks(); g_wtp_focus = 1; g_wtp_sel = 0; g_surprise_btn = 0; }
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                return 1;
            case HIT_WTP_PRESET:
                g_wtp_preset = h->a % 5; g_wtp_focus = 1; g_wtp_sel = 0;
                wtp_build_picks(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_WTP_PICK:
                if (g_wtp_sel == h->a && h->a < g_wtp_count) {
                    int gi = g_wtp_picks[h->a];
                    g_surprise_open = 0;
                    if (gm_avail(gi)) attempt_launch_game(gi);
                    else act_open_details_tab(gi, 0);
                } else {
                    g_wtp_focus = 1; g_wtp_sel = h->a; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_WTP_ACTION: {
                int gi = (g_wtp_sel >= 0 && g_wtp_sel < g_wtp_count) ? g_wtp_picks[g_wtp_sel] : -1;
                g_surprise_btn = h->a;
                if (h->a == 0 && gi >= 0) {
                    g_surprise_open = 0;
                    if (gm_avail(gi)) attempt_launch_game(gi); else act_open_details_tab(gi, 0);
                } else if (h->a == 1 && gi >= 0) {
                    g_surprise_open = 0; act_open_details_tab(gi, 0);
                } else {
                    wtp_build_picks(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            }
            case HIT_MYSTERY_BTN:
                if (!g_mystery_revealed) {
                    if (h->a == 0) { g_mystery_revealed = 1; g_surprise_btn = 0; curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds); }
                    else { mystery_pick_next(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                } else {
                    int gi = g_surprise_game_idx;
                    if (h->a == 0 && gi >= 0 && gm_avail(gi)) { g_surprise_open = 0; attempt_launch_game(gi); }
                    else if (h->a <= 1 && gi >= 0) { g_surprise_open = 0; act_open_details_tab(gi, 0); }
                    else { mystery_pick_next(); curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                }
                return 1;
            case HIT_SHELF_FILTER:
                g_shelf_filter = h->a % 5; g_st.sel = 0; g_st.scroll = 0; g_list_dirty = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_SHELF_VIEW_BTN:
                g_shelf_grid = !g_shelf_grid; g_st.scroll = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
            case HIT_DET_VERSION_BADGE:
                open_version_explorer(h->a); return 1;
            case HIT_DET_SECRETS_BADGE:
                open_secrets_drawer(h->a); return 1;
            case HIT_DET_STUDIO_BADGE:
            case HIT_DET_CREATOR_BADGE:
                act_open_entity_detail(h->a); return 1;
            case HIT_V6_VOICE_TAB:
                g_st.sub_tab = h->a % 4; g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_V6_VOICE_ITEM:
                g_st.focus_zone = 1; g_st.sel = h->a;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_V6_VOICE_PLAY:
                if (h->a >= 0 && h->a < gm_count()) attempt_launch_game(h->a);
                return 1;
            case HIT_V6_VOICE_DOSSIER:
                if (h->a >= 0 && h->a < gm_count()) act_open_details_tab(h->a, 0);
                return 1;
            case HIT_V6_ENT_TAB:
                g_st.sub_tab = h->a & 1; g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_V6_ENT_ITEM:
                g_st.focus_zone = 1; g_st.sel = h->b;
                act_open_entity_detail(h->a); return 1;
            case HIT_V6_ENT_GAME:
                if (g_st.sel == h->b && h->a >= 0 && h->a < gm_count()) act_open_details_tab(h->a, 0);
                else { g_st.sel = h->b; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                return 1;
            case HIT_MUSEUM_VOICES:
                act_open_voices(0); return 1;
            case HIT_MUSEUM_ENTITIES:
                act_open_entities(h->a); return 1;
            case HIT_MUSEUM_RADAR:
                act_open_radar(0); return 1;
            case HIT_MUSEUM_BRAZIL:
                act_open_cultures_world(0); return 1;
            case HIT_VAULT_MUSEUM: vault_open_museum(); return 1;
            case HIT_V6_RADAR_ITEM:
                vault_focus(h->b, h->a);
                return 1;
            case HIT_V6_RADAR_PLAY:
                if (h->a >= 0 && h->a < gm_count()) attempt_launch_game(h->a);
                return 1;
            case HIT_V6_RADAR_DOSSIER:
                if (h->a >= 0 && h->a < gm_count()) act_open_details_tab(h->a, 0);
                return 1;
            case HIT_V6_BR_TAB:
                if (h->a == 200) {
                    g_cult_deep = 1; g_cult_scroll = 0;
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
                }
                if (h->a == 100 || h->a == 101) {
                    g_cult_mode = (h->a == 101) ? 1 : 0;
                    g_cult_deep = 0; g_cult_scroll = 0;
                    curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds); return 1;
                }
                g_cult_world = h->a % CULT_WORLD_COUNT; g_cult_game_sel = 0; g_cult_photo_sel = 0;
                g_cult_deep = 0; g_cult_scroll = 0;
                g_cult_resolved_world = -1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_V6_BR_ITEM:
                if (g_cult_mode == 1) g_cult_photo_sel = h->a;
                else                  g_cult_game_sel = h->a;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); return 1;
            case HIT_V6_BR_PLAY:
                if (h->a >= 0 && h->a < gm_count()) attempt_launch_game(h->a);
                return 1;
            case HIT_V6_BR_DOSSIER:
                if (h->a >= 0 && h->a < gm_count()) act_open_details_tab(h->a, 0);
                return 1;
            case HIT_LANG_WELCOME_PICK:
                g_lang_welcome_sel = (h->a == 0) ? 0 : 1;
                apply_lang_welcome_choice(g_lang_welcome_sel);
                return 1;
            case HIT_VER_EXP_ROW: {
                int tgi = (h->a == 0) ? g_ver_exp_gi : ((h->a - 1 < g_ver_exp_cnt) ? g_ver_exp_ports[h->a - 1] : -1);
                if (g_ver_exp_sel == h->a && tgi >= 0) {
                    g_ver_exp_open = 0;
                    if (gm_avail(tgi)) attempt_launch_game(tgi);
                    else act_open_details_tab(tgi, 0);
                } else {
                    g_ver_exp_sel = h->a; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            }
            case HIT_TL_PLAY_CHRONO:
                tl_jump_next_unplayed_milestone(); return 1;
            case HIT_JOURNEY_CARD:
                g_journey_active_idx = h->a; g_st.sel = 0; g_st.scroll = 0;
                curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); return 1;
            case HIT_JOURNEY_BACK:
                g_journey_active_idx = -1; g_st.sel = 0; g_st.scroll = 0;
                curator_sfx(CSFX_BACK, g_prefs.ui_sounds); return 1;
            case HIT_JOURNEY_STOP: {
                const CspJourneyHdr *jh = csp_journey_hdr(g_journey_active_idx);
                const CspJourneyStop *st = csp_journey_stop(g_journey_active_idx, h->a);
                int gi = st ? cdb3_find_id(csp_journey_str(st->game_id_off)) : -1;
                if (jh && gi >= 0) {
                    const char *jid = csp_journey_str(jh->id_off);
                    g_st.sel = h->a;
                    if (gm_avail(gi)) {
                        if (user_journey_advance_state(jid, gm_id(gi), JSTEP_PLAYED, 1)) g_home_dirty = 1;
                        attempt_launch_game(gi);
                    } else {
                        if (user_journey_advance_state(jid, gm_id(gi), JSTEP_READ, 1)) g_home_dirty = 1;
                        act_open_details_tab(gi, 0);
                    }
                }
                return 1;
            }
            case HIT_NOTE_KEY:
                g_note_zone = 1; g_note_kbd_r = h->a; g_note_kbd_c = h->b;
                note_ed_press_key(h->a, h->b);
                return 1;
            case HIT_NOTE_TAG:
                g_note_zone = 0; g_note_tag_sel = h->a;
                note_ed_append_tag(h->a);
                return 1;
            case HIT_NOTE_BTN:
                g_note_zone = 2; g_note_btn_sel = h->a;
                if (h->a == 0) note_ed_save_and_close();
                else if (h->a == 1) { g_note_buf[0] = '\0'; curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
                else { g_note_ed_open = 0; curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
                return 1;
            case HIT_JOURNAL_TAB:
                g_journal_tab = h->a % 4;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_JOURNAL_ROW:
                if (h->a >= 0 && h->a < g_jplay_cnt) {
                    if (g_jplay_sel == h->a) {
                        int gi = g_jplay_list[h->a];
                        g_stats_modal_open = 0;
                        act_open_details_tab(gi, 0);
                    } else {
                        g_jplay_sel = h->a;
                        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                    }
                }
                return 1;
            case HIT_JOURNAL_EDIT_NOTE:
                open_journal_note_editor(h->a);
                return 1;
            case HIT_HW_EXHIBIT:
                g_hw_modal_open = 0;
                act_open_exhibit(h->a);
                return 1;
            case HIT_HW_SOUND:
                g_hw_modal_open = 0;
                open_sound_museum(h->a);
                return 1;
            case HIT_SM_CHIP:
                if (h->a >= 0 && h->a < 7) {
                    g_sm_chip_sel = h->a;
                    g_sm_showcase_sel = 0;
                    if (sound_museum_is_playing()) sound_museum_audition(g_sm_chips[g_sm_chip_sel].chip_id);
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_SM_PLAY:
                if (sound_museum_is_playing()) {
                    sound_museum_stop();
                    curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
                } else {
                    sound_museum_audition(g_sm_chips[g_sm_chip_sel].chip_id);
                    curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_SM_GAME:
                if (h->a >= 0 && h->a < gm_count()) {
                    close_sound_museum();
                    if (gm_avail(h->a)) attempt_launch_game(h->a);
                    else act_open_details_tab(h->a, 0);
                }
                return 1;
            case HIT_CON_HARDWARE:
                open_hardware_modal(h->a);
                return 1;
            case HIT_MAG_CAT:
                g_mag_cat = h->a % MAG_CAT_COUNT; g_st.sel = 0; g_st.scroll = 0; g_st.focus_zone = 1;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_MUSEUM_PASSPORT:
                open_journal_passport_modal(h->a >= 0 && h->a <= 3 ? h->a : 2);
                return 1;
            case HIT_PROG_MISSION:
                prog_activate_mission(h->a);
                return 1;
            case HIT_FM_OPEN:
                act_open_fm_session(h->a);
                return 1;
            case HIT_FM_ACTION: {
                const V6RadarItem *ri = fm_current_radar(g_st.param);
                int fgi = ri ? (int)ri->game_idx : -1;
                g_st.sel = h->a;
                if (g_st.sub_tab == FM_STAGE_INVITE) {
                    if (h->a == 0) { g_st.sub_tab = FM_STAGE_REVEAL; g_st.sel = 0; g_fm_how_open = 0; if (fgi >= 0) fm_prepare_game(fgi); ui_trigger_stage_fade(); curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds); }
                    else if (h->a == 1) { g_fm_how_open = !g_fm_how_open; curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds); }
                    else { nav_pop(); curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
                } else if (g_st.sub_tab == FM_STAGE_REVEAL) {
                    if (h->a == 0 && fgi >= 0 && gm_avail(fgi)) attempt_launch_game(fgi);
                    else if (h->a == 1) { g_st.sub_tab = FM_STAGE_MATTERS; g_st.sel = 0; if (fgi >= 0) fm_prepare_game(fgi); ui_trigger_stage_fade(); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
                    else { g_st.param = fm_pick_next_pos(g_st.param, 1); g_st.sel = 0; ui_trigger_stage_fade(); curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds); }
                } else if (g_st.sub_tab == FM_STAGE_MATTERS) {
                    if (h->a == 0) { g_st.sub_tab = FM_STAGE_MUSEUM; g_st.sel = 0; g_st.scroll = 0; if (fgi >= 0) fm_build_connections(fgi); ui_trigger_stage_fade(); curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds); }
                    else if (h->a == 1 && fgi >= 0 && gm_avail(fgi)) attempt_launch_game(fgi);
                    else { g_st.sub_tab = FM_STAGE_REVEAL; g_st.sel = 1; ui_trigger_stage_fade(); curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
                } else if (g_st.sub_tab == FM_STAGE_OUTRO) {
                    if (h->a == 0 && fgi >= 0 && gm_avail(fgi)) attempt_launch_game(fgi);
                    else if (h->a == 1 && fgi >= 0) fm_toggle_shelf(fgi);
                    else if (h->a == 2 && fgi >= 0) act_open_details_tab(fgi, 0);
                    else if (h->a == 3) { g_st.param = fm_pick_next_pos(g_st.param, 1); g_st.sub_tab = FM_STAGE_REVEAL; g_st.sel = 0; ui_trigger_stage_fade(); curator_sfx(CSFX_DISCOVER, g_prefs.ui_sounds); }
                    else { nav_pop(); curator_sfx(CSFX_BACK, g_prefs.ui_sounds); }
                }
                return 1;
            }
            case HIT_FM_CONN: {
                const V6RadarItem *ri = fm_current_radar(g_st.param);
                int fgi = ri ? (int)ri->game_idx : -1;
                g_st.sel = h->a;
                if (fgi >= 0) fm_activate_connection(h->a, fgi);
                return 1;
            }
            case HIT_MUSEUM_SOUND:
                open_sound_museum(h->a > 0 ? h->a : 1);
                return 1;
            case HIT_MUSEUM_ATTRACT:
                launch_attract_mode_now();
                return 1;
            case HIT_LOCADORA_SHELF:
                g_loc_shelf = h->a % LOC_SHELF_COUNT;
                g_loc_sel = 0;
                locadora_rebuild_shelf();
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            case HIT_LOCADORA_STEP:
                if (g_loc_count > 0) {
                    g_loc_sel = (g_loc_sel + h->a + g_loc_count) % g_loc_count;
                    g_loc_flipped = 0; g_loc_op_idx = 0;
                    curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                }
                return 1;
            case HIT_LOCADORA_PLAY:
                if (h->a >= 0 && h->a < gm_count()) {
                    curator_sfx(CSFX_LAUNCH, g_prefs.ui_sounds);
                    attempt_launch_game(h->a);
                }
                return 1;
            case HIT_LOCADORA_NEXT_OP:
                g_loc_op_idx++;
                curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
                return 1;
            default: break;
        }
    }
    return 0;
}

/* ---- Instrumented QA & Memory Audit Export Hooks (Requirement #13!) ---- */
void curator_qa_set_prefs(int appearance, int lang, int hc, int text_large, int storage_err) {
    g_redraw_frames = REDRAW_SETTLE_FRAMES;
    g_prefs.appearance = appearance;
    g_prefs.language = lang;
    g_prefs.high_contrast = hc;
    g_prefs.text_large = text_large;
    g_lang_welcome_open = 0;
    g_force_storage_err = storage_err;
    g_list_dirty = 1;
    g_home_dirty = 1;
    layout_clear();
}

int curator_qa_world_version(void) { return cw.pack ? cw.pack->capability : 0; }
#ifdef CW_PREVIEW
/* Play one song from its first bar, alone, into out. Returns the samples in one turn of the song. */
int curator_qa_score(int song,int16_t *out,int frames) {
    if (!cw.pack || song<0 || song>=CW_SONGS) return 0;
    int loop=0;
    const CwScore *s=&cw.pack->scores[song];
    if (!cw_cycle[0][64]) cw_cycles();
    memset(&cw_song,0,sizeof(cw_song));
    cw_song.theme=song;
    cw_song.gain=cw_song.target=3200;
    for (int i=0;i<frames;i++) {
        int32_t l=0,r=0;
        cw_sample(&l,&r);
        out[2*i]=(int16_t)(l>32767 ? 32767 : l<-32768 ? -32768 : l);
        out[2*i+1]=(int16_t)(r>32767 ? 32767 : r<-32768 ? -32768 : r);
    }
    loop=(s->step[0]|s->step[1]<<8)*64*s->length;
    memset(&cw_song,0,sizeof(cw_song));
    return loop;
}
int curator_qa_song(void) { return cw_song.target ? cw_song.theme : -1; }
int curator_qa_world_failure(int stage) {
    cw_fault=stage;
    int ok=cw_save();
    cw_fault=0;
    return ok;
}
int curator_qa_world_external(int i) {
    if (i<0 || i>=CW_TITLES || !cw.pack || !cw_host_play) return 0;
    int gi=cdb3_find_id(cw_string(cw.pack->games[i]));
    if (gi<0 || gi>=gm_count()) return 0;
    CwPosition before=cw.pos;
    cw.card=gi+1;
    cw_finish_reel(1);
    return !cw.card && !memcmp(&before,&cw.pos,sizeof(before));
}
/* Put the play panel of any catalog game on screen. Returns its console, or -1. */
int curator_qa_world_card(const char *id) {
    int gi=cw.pack ? cdb3_find_id(id) : -1;
    if (gi<0 || gi>=gm_count()) return -1;
    cw.active_node=cw.pos.node=cw.reel=cw.elapsed=0;
    cw.card=gi+1;
    return cw_reel_of(gi);
}
int curator_qa_world_offers(void) {
    return cw.social.count+(cw.social.count && cw.social.queue[0].ready ? 256 : 0);
}
int curator_qa_world_bag(void) { return cw.bag.credits | (cw_bag_count()<<8) | (cw.reserved_game<<16); }
int curator_qa_world_reads(void) { return cw.frame_reads; }
/* Where the hero and the window are. The last two say how far the land has moved since the last door. */
int curator_qa_world_where(int *out) {
    if (!cw.pack) return 0;
    int row[14] = {cw.pos.room, cw.pos.x, cw.pos.y, cw.pos.dir, cw.moving, cw.step_max, cw.gait, cw.riding, cw.held_dir, cw.save_due,
                   cw.view_x, cw.view_y, cw.seam_x, cw.seam_y};
    memcpy(out, row, sizeof(row));
    return 1;
}
/* The land alone: ground, props and lamps with the window anywhere, without people, cars, weather or signs. Returns how many streets it shows. */
int curator_qa_world_bare(int ox, int oy, int frame, uint16_t *out) {
    CwDrawItem items[9 * CW_OVERLAYS];
    int seen = 0, now = cw.anim_frame, sky = cw.hist.weather_override;
    for (int i = 0; i < 9; i++) {
        if (cw.land[i].room < 0) continue;
        if (!cw.land[i].whole && !cw_prove_all(&cw.land[i])) return -1;
        seen += cw_in_sight(i, ox, oy);
    }
    cw.anim_frame = frame;
    cw.hist.weather_override = 1;
    cw_draw_land(ox, oy);
    int n = cw_queue_props(items, 0, ox, oy);
    cw_sort_items(items, n);
    for (int i = 0; i < n; i++) cw_blit_overlay(&cw.land[items[i].x], items[i].idx, ox - cw_land_u(items[i].x), oy - cw_land_v(items[i].x));
    cw_light(ox, oy);
    cw.anim_frame = now;
    cw.hist.weather_override = sky;
    if (out) memcpy(out, g_fb, C_W * C_H * 2);
    return seen;
}
/* This very moment drawn once more, or as it would be with no light in any window. Returns how many windows are lit. */
int curator_qa_world_view(int dark, uint16_t *out) {
    uint8_t kept[9][4];
    for (int i = 0; i < 9; i++) {
        memcpy(kept[i], cw.land[i].map.pn_bytes, 4);
        if (dark) memset(cw.land[i].map.pn_bytes, 0, 4);
    }
    cw_draw(curator_active_palette());
    for (int i = 0; i < 9; i++) memcpy(cw.land[i].map.pn_bytes, kept[i], 4);
    if (out) memcpy(out, g_fb, C_W * C_H * 2);
    return cw.panes;
}
/* Every car: on the move or not, floor x and y, direction, screen x, guest. */
void curator_qa_world_cars(int *out) {
    for (int i = 0; i < CW_TRAFFIC; i++) {
        const CwCarState *c = &cw.traffic[i];
        int row[6] = {c->active, c->x, c->y, c->dir, cw_px(c->x, c->y) - cw.view_x, c->guest};
        memcpy(out + 6 * i, row, sizeof(row));
    }
}
int curator_qa_tip(void) { return cw.tip | (cw.game_pov<<8); }
int curator_qa_bond(int id) {
    if (id<0 || id>255) return -1;
    CwBond *b=&cw.life.people[id];
    return b->trust | (b->rivalry<<8) | (b->favorite<<16) | (b->source<<24);
}
int curator_qa_dialogue(void) { return cw.active_node; }
int curator_qa_world_save(void) { return cw_save(); }
int curator_qa_world_searches(void) { return cw_searches; }
int curator_qa_world_wait(void) { return cw.longest_wait; }
int curator_qa_world_sheltered(int i) {
    if (i<0 || i>=CW_SPOTS || !cw_spot_active_now(&cw_map()->spots[i])) return 0;
    return cw_rain(cw_map()) && (cw_map()->floor[cw.npc[i].y][cw.npc[i].x]&8);
}
int curator_qa_world_friend(int i) {
    if (!cw.pack || i<0 || i>=CW_SPOTS) return -1;
    CwSpot *s=&cw_map()->spots[i];
    if (!s->identity || !cw_spot_active_now(s)) return -1;
    int fresh=cw_new_visit(s);
    int node=(int)cw_greeting(s,c3_rd16(s->node[cw.pos.stage]));
    if (fresh) cw_visit(s);
    return node;
}
int curator_qa_world_ride(void) { return (cw.riding << 8) | cw.step_max; }
int curator_qa_world_restore(void) {
    CwPosition pos = cw.pos;
    cw.flags = 0;
    cw_restore();
    return !memcmp(&pos,&cw.pos,sizeof(pos)) && cw_read_room(cw.pos.room);
}
int curator_qa_world_progress(void) {
    return (int)(cw.flags << 16) | (cw.reel << 9) | (!!cw.card << 8) | (cw.active_node & 255);
}
void curator_qa_world_restart(void) {
    cw.flags = 0;
    cw.day = 0;
    cw.arrived = 0;
    memset(&cw.errands,0,sizeof(cw.errands));
    /* Nobody remembers earlier visits, so nobody has a tape on hold for them either. */
    memset(&cw.social,0,sizeof(cw.social));
    memset(&cw.life,0,sizeof(cw.life));
    memset(cw.memory,0,sizeof(cw.memory));
    memset(cw.chat,0,sizeof(cw.chat));
    memset(cw.said,0,sizeof(cw.said));
    memset(cw.recent,0,sizeof(cw.recent));
    cw.here=cw.came=cw.wet=cw.raining=0;
    cw.active_node = cw.pos.node = cw.pos.stage = cw.pos.choice = cw.card = cw.reel = 0;
}
int curator_qa_world_grid(uint8_t *grid) {
    if (!cw.pack) return -1;
    for (int y = 0; y < cw_map()->rows; y++)
        for (int x = 0; x < cw_map()->cols; x++)
            grid[y * cw_map()->cols + x] = cw_floor(cw.pos.room,x,y);
    return (cw.pos.room << 16) | (cw.pos.y << 8) | cw.pos.x;
}
/* Exercise real game functions without advancing the player's persisted clock. */
int curator_qa_life_soak(void) {
    if (!cw.pack) return 0;
    CwLife life=cw.life;
    CwBag bag=cw.bag;
    CwSocial social=cw.social;
    unsigned day=cw.day;
    int minute=cw.minute, ok=1;
    memset(&cw.social,0,sizeof(cw.social));
    memset(&cw.bag,0,sizeof(cw.bag));
    memset(&cw.life,0,sizeof(cw.life));
    unsigned available=0;
    for(int b=0;b<20;b++) if(cw_badge_find_rom(b)>=0) available|=1u<<b;
    unsigned cycle=0;
    int last=0;
    const int shops[]={25,26,48,82};
    for(int d=0;d<30 && ok;d++) {
        cw.day=day+d;
        for(int shift=0;shift<3;shift++) {
            cw.minute=shift*480;
            int pick=cw_suggest(1+(d%8));
            if (!pick || ((available&(available-1)) && pick==last)) { ok=0; break; }
            unsigned bit=1u<<(pick-1);
            if ((cycle&bit) || !(available&bit)) { ok=0; break; }
            cycle|=bit;
            if (cycle==available) cycle=0;
            last=pick;
            for(int j=0;j<4;j++) {
                int n,count=0;
                const uint8_t *list=cw_stock_list(shops[j],&n);
                for(int i=0;i<n;i++) count+=cw_local_loan(shops[j],list[i]);
                if (count!=1) ok=0;
            }
        }
    }
    for(int j=0;j<4;j++) {
        int n;
        int game=cw_stock_list(shops[j],&n)[0];
        cw.social.owner[game]=shops[j];
        cw.bag.due[game]=cw_now()+1440;
        cw_reconcile(0);
        if (!cw.bag.due[game] || cw.social.owner[game]!=shops[j]) ok=0;
        cw.bag.due[game]=0;
    }
    cw.life=life;
    cw.social=social;
    cw.bag=bag;
    cw.day=day;
    cw.minute=minute;
    return ok;
}
int curator_qa_objectives(void) {
    CwProgress before=cw.prog;
    int ok=1;
    const int kinds[]={CW_RQ_CART,CW_RQ_CONCERT,CW_RQ_SCHOOL,CW_RQ_MARKET};
    const int events[]={CW_BROWSE,CW_CONCERT,CW_QUIZ,CW_TALK};
    for (int j=0;j<4;j++) {
        cw.prog.rq_kind=kinds[j];
        cw.prog.rq_stage=2;
        cw.prog.rq_to=2;
        cw.prog.rq_done=1;
        cw_rq_on_visit(2,CW_ARRIVE);
        cw_rq_on_visit(3,events[j]);
        ok &= cw.prog.rq_done==1;
        cw_rq_on_visit(2,events[j]);
        ok &= cw.prog.rq_done==2;
    }
    cw.prog=before;
    return ok;
}
int curator_qa_case(void) {
    int slot=cw.pack->cases[cw.pos.room].id-1;
    return slot>=0 && slot<CW_CASES ? cw.districts.stage[slot] | (cw.game_pov<<8) : -1;
}
int curator_qa_letters(void) { return cw.hist.letters; }
/* The remark used in the last conversation (index+1) | its score << 16, and the facts seen by one spot. */
int curator_qa_line(void) { return cw.line | (cw.line_score<<16); }
unsigned curator_qa_facts(int spot) { return cw_facts(&cw_map()->spots[spot]); }
const char *curator_qa_text(void) { return cw_say(&cw.pack->nodes[cw.active_node].text); }
int curator_qa_tape(int game,int minutes) { return cw.bag.due[game]=minutes ? cw_now()+minutes : 0; }
int curator_qa_page(int page) {
    if (page<0 || page>CW_PAGES) return 0;
    cw.hist.letters=(cw.hist.letters&160)|page;
    return 1;
}
/* Replace both letter decisions, given as bits 32 and 128. */
int curator_qa_decide(int bits) { return cw.hist.letters=(cw.hist.letters&95)|(bits&160); }
const char *curator_qa_ending(void) { return cw_letter_ending(0); }
/* Steps done, answers, tracked slot and wallet for one side story. */
int curator_qa_tale(int slot) {
    if (slot<1 || slot>CW_TALES) return -1;
    return cw.errands.step[slot-1] | (cw.errands.pick[slot-1]<<8) | (cw.errands.track<<16) | (cw.prog.reais<<24);
}
int curator_qa_tale_set(int slot,int step,int pick,int age) {
    if (slot<1 || slot>CW_TALES || step<0 || step>cw.pack->tales[slot-1].count) return 0;
    cw.errands.step[slot-1]=step;
    cw.errands.pick[slot-1]=pick;
    cw.errands.mark[slot-1]=(uint16_t)(cw_now()-age);
    cw.errands.track=step ? slot : 0;
    return 1;
}
/* Exit index | remaining rooms << 8 for the current goal. 255 means no exit is needed. */
int curator_qa_guide(void) {
    cw.way_key=0;
    cw_guide_update();
    return (cw.way_door&255) | (cw.way_hops<<8) | (int)((unsigned)cw_guide_goal()<<16);
}
int curator_qa_ride(int kind) { return cw.riding=kind; }
int curator_qa_face(int dir) { return cw.pos.dir=dir&3; }
int curator_qa_weekend(void) {
    while (!cw_weekend()) cw.day++;
    return cw.day;
}
int curator_qa_letter_pick(int spot) {
    if (spot<0 || spot>=CW_SPOTS || !cw_map()->spots[spot].w) return -1;
    cw_collect_letter(spot);
    return cw.hist.letters;
}
int curator_qa_world_scene(int room, int hour, int x, int y) {
    if (!cw.pack || !cw_floor_static(room,x,y)) return 0;
    cw.pos = (CwPosition){room,x,y,1,0,0,0,0};
    cw.minute = hour * 60;
    cw.tip=cw.recommended_by=0;
    cw.active_node = cw.rental = cw.reserved_game = cw.riding = cw.crossing = cw.moving = cw.book = cw.card = cw.reel = 0;
    return cw_read_room(room);
}
/* Use the power of one year of the chronicle with every relic in hand; returns the room one stands in afterwards. */
int curator_qa_world_power(int era) {
    if (!cw.pack || (unsigned)era >= CW_ERAS) return -1;
    cw_hist_ensure_init();
    cw.hist.relics_mask = (1u << CW_ERAS) - 1;
    cw.hist_idx = era;
    cw_hist_activate_selected();
    return cw.pos.room;
}
/* Which plane one flies; one of them instead of -1 is taken for the next flight that curator_qa_world_fly starts. */
int curator_qa_world_plane(int plane) {
    if ((unsigned)plane < CW_PLANES) cw.fly.plane = plane;
    return cw.fly.plane;
}
/* The plane in the air at x,y (floor pixels of the sea map), having left the airport port. */
int curator_qa_world_fly(int port, float x, float y, float high, float turn, int minute) {
    if (!cw.pack || (unsigned)port >= CW_AIRPORTS) return 0;
    const CwAirport *p = &cw.pack->ports[port];
    if (!curator_qa_world_scene(p->room, 0, p->tx, p->ty)) return 0;
    cw_fly_start();
    cw.minute = minute;
    if (cw.fly.stage && high > 0) {
        cw.fly.stage = CW_FLY_AIR;
        cw.fly.x = x; cw.fly.y = y; cw.fly.high = high; cw.fly.turn = turn;
        cw.fly.speed = 2.4f; cw.fly.flown = 2000;
    }
    return cw.fly.stage;
}
/* The transit board as if someone had asked for it here; returns how many stops it lists. */
int curator_qa_world_stops(void) {
    uint8_t stops[CW_BUS_STOPS];
    if (!cw.pack) return 0;
    cw.bus_menu = 1;
    cw.bus_idx = 0;
    return cw_bus_list(stops);
}
int curator_qa_world_flight(float *out) {
    float row[10] = {cw.fly.stage, cw.fly.x, cw.fly.y, cw.fly.high, cw.fly.turn, cw.fly.speed, cw.fly.from, cw.fly.to, cw.fly.flown, cw.minute + 1440.f * cw.day};
    memcpy(out, row, sizeof(row));
    return cw.pack ? cw.pack->ports[cw.fly.from].room : 0;
}
/* Turn the player and return the title of the cabinet there, as a catalogue index + 1. */
int curator_qa_world_cabinet(int dir) {
    if (!cw.pack || dir < 0 || dir > 3) return 0;
    cw.pos.dir = dir;
    return cw_cabinet() + 1;
}
/* Move inside the borrowed home the player already entered. */
int curator_qa_enter_home(int x, int y, int dir) {
    if (!cw_household() || !cw_floor_static(cw.pos.room, x, y)) return 0;
    cw.pos.x = x;
    cw.pos.y = y;
    cw.pos.dir = dir;
    return 1;
}
/* Weekday 0 is Monday. Returns how many passers-by are out. */
int curator_qa_crowd(int room, int weekday, int hour) {
    if (!cw.pack || (unsigned)room >= cw.pack->room_count) return -1;
    while (cw_weekday() != weekday) cw.day++;
    cw.pos = (CwPosition){room, 0, 0, 1, 0, 0, 0, 0};
    cw.minute = hour * 60;
    if (!cw_read_room(room)) return -1;
    int n = 0;
    for (int i = 0; i < CW_SPOTS; i++) n += cw.passer[i] != 0;
    return n;
}
/* Who stands in a spot now: tile, facing, kind (1 passer-by, 2 resident, 3 animal), identity, talk group, who or petted, step, screen x and y. */
int curator_qa_person(int i, int *out) {
    if (!cw.pack || (unsigned)i >= CW_SPOTS) return 0;
    const CwSpot *s = &cw_map()->spots[i];
    if (!s->sprite_base || !cw_spot_active_now(s)) return 0;
    const CwPasser *p = cw.passer[i] ? &cw.folk->crowd[cw.passer[i] - 1] : NULL;
    const CwNpcState *n = &cw.npc[i];
    int part = n->step ? 32 * (n->step_max - n->step) / n->step_max : 32;
    int mx = n->prev_x * 32 + 16 + (n->x - n->prev_x) * part, my = n->prev_y * 32 + 30 + (n->y - n->prev_y) * part;
    int row[10] = {cw.npc[i].x, cw.npc[i].y, cw.npc[i].dir, p ? 1 : cw_animal(s) ? 3 : 2, s->identity,
                  p && p->talk ? cw.passer[i] - p->order : 0, p ? cw.look[i].who : cw.say.pet && cw.say.petted == i, cw.npc[i].step,
                   cw_px(mx, my) - cw.view_x, cw_py(mx, my) - cw.view_y};
    memcpy(out, row, sizeof(row));
    return 1;
}
/* Who a passer-by is: number, home, role, age, sex and generation, then where their day puts them now and what for. */
int curator_qa_citizen(int i, int *out) {
    CwCitizen c;
    if (!cw.pack || (unsigned)i >= CW_SPOTS || !cw.passer[i] || !cw_citizen(cw.citizen[i], &c)) return 0;
    CwWhere w = cw_whereabouts(cw.citizen[i], cw.day, cw.minute / 60 % 24);
    int row[8] = {cw.citizen[i], cw_town()->home[c.home].room, c.role, c.age, c.who, w.room, w.doing, c.member};
    memcpy(out, row, sizeof(row));
    return 1;
}
/* The box made up for a passer-by: speaker, words and both answers. Empty while no such box is open. */
const char *curator_qa_box(int part) {
    if (!cw.pack || cw.active_node != CW_ASK) return "";
    CwNode *n = &cw.pack->nodes[CW_ASK];
    return cw_label(part == 0 ? &n->speaker : part == 1 ? &n->text : &n->choice[part - 2].label);
}
/* The game whose card is open in the world, or nothing. */
const char *curator_qa_open_game(void) { return cw.pack && cw.card ? gm_title(cw.card - 1) : ""; }
/* A page of the story of a person: their number, or 0xFF00 and the identity of somebody of the cast. */
const char *curator_qa_story(int id, int part) {
    static char out[640];
    int i = cw.pack ? cw_story_of(id) : -1;
    if (i < 0) return "";
    if (part == CW_GOSSIP) {
        CwCitizen c;
        unsigned kin = cw_story_kin(id);
        if (!cw_citizen(kin, &c)) return "";
        cw_tell(cw_label((CwLabel *)&cw.folk->story[i].part[part]), &c, id, out, sizeof(out));
    } else cw_story_tell(id, i, part, out, sizeof(out));
    return out;
}
/* What somebody says about a relative who is still making up their mind, or nothing. */
const char *curator_qa_gossip(int id) {
    static char out[256];
    CwCitizen c;
    return cw.pack && cw_citizen(id, &c) && cw_story_gossip(id, &c, out, sizeof(out)) ? out : "";
}
/* How many classics of a console on the card people can love. "hide" first takes every game of that console off the card; console -1 puts them all back. */
int curator_qa_loved(int console, int hide) {
    static uint8_t had[8192];
    CwCitizen c;
    for (int gi = 0; gi < gm_count() && gi < 8192; gi++) {
        uint8_t *flags = &g_cdb3.games[gi].flags;
        if (console < 0) { *flags |= had[gi]; had[gi] = 0; }
        else if (hide && *flags & C3F_AVAIL && !strcmp(gm_plat_id(gi), cw_consoles[console % 7][0])) { had[gi] = C3F_AVAIL; *flags &= ~C3F_AVAIL; }
    }
    memset(&cw_loved, 0, sizeof(cw_loved));
    if (cw_citizen(1, &c)) cw_love(&c);
    return console < 0 || cw_loved.lacking >> console % 7 & 1 ? 0 : cw_loved.count[console % 7];
}
/* Any words as a citizen would say them, about somebody of their family. */
const char *curator_qa_tell(const char *text, int id) {
    static char out[640];
    CwCitizen c;
    if (!cw.pack || !cw_citizen(id, &c)) return "";
    cw_tell(text, &c, cw_pick_kin(id, CW_KIN_ANY), out, sizeof(out));
    return out;
}
/* Which story somebody has: its number, -1 without one, -2 when there is no such person. */
int curator_qa_story_of(int id) {
    CwCitizen c;
    return !cw.pack || (id < CW_HEROES && !cw_citizen(id, &c)) ? -2 : cw_story_of(id);
}
/* What a passer-by remembers of the player, in the words they will use. */
const char *curator_qa_memory(int i) {
    static char out[256];
    if (!cw.pack || (unsigned)i >= CW_SPOTS || !cw.passer[i]) return "";
    CwCitizen c;
    cw_citizen(cw.citizen[i], &c);
    const char *t = cw_saying_memory(cw.citizen[i]);
    int due = cw_story_due(cw.citizen[i]);
    if (due >= 0) cw_story_tell(cw.citizen[i], due, CW_END_YES + (cw_met(cw.citizen[i], 0)->answer - 1), out, sizeof(out));
    if (due >= 0) return out;
    if (!t) return "";
    cw_tell(t, &c, cw_pick_kin(cw.citizen[i], CW_KIN_ANY), out, sizeof(out));
    return out;
}
/* Walk up to a front door and knock: returns 1 when somebody answers. */
int curator_qa_knock(int home, int hour) {
    if (!cw.pack || home >= cw_town()->doors) return -1;
    const CwHome *h = &cw_town()->home[home];
    cw.pos = (CwPosition){h->room, h->x, h->y + 1, 1, 0, 0, 0, 0};
    cw.minute = hour * 60;
    if (!cw_read_room(h->room)) return -1;
    cw.say.time = 0;
    return cw_knock(h->x, h->y);
}
/* A car in the street: place, way (1 is left), speed, whether it is giving way, half its length. */
int curator_qa_car(int i, int *out) {
    if (!cw.pack || (unsigned)i >= CW_TRAFFIC || !cw.traffic[i].active) return 0;
    const CwCarState *c = &cw.traffic[i];
    int row[6] = {c->x, c->y, c->dir, c->speed, c->stopped, cw.pack->cars[c->car_id][0].w / 2};
    memcpy(out, row, sizeof(row));
    return 1;
}
const char *curator_qa_said(int *slot, int *asked) {
    *slot = cw.say.slot;
    *asked = cw.say.asked;
    return cw.say.time ? cw.say.text : "";
}
/* A sheet for review, drawn by the same code as the game: the hero, then fifty-nine generated people. */
void curator_qa_folk_sheet(uint16_t *out, int seed, int pose, int dress, int region) {
    fill_rect(g_fb, 0, 0, C_W, C_H, RGB565(206, 176, 148));
    cw_character(1, 28, 88, 0, 0);
    for (int i = 1; i < 60; i++) {
        CwLook look;
        cw_folk_look(&look, (seed + i) * 7 % 13 % 6, dress, region, cw_mix(seed + i));
        cw_folk_draw(&look, pose < 0 ? i * 5 % 9 : pose, 28 + i % 12 * 53, 88 + i / 12 * 95, 0);
    }
    memcpy(out, g_fb, C_W * C_H * 2);
}
int curator_qa_world_tick(int ticks) {
    if (!cw.pack) return -1;
    int moved = 0;
    while (ticks-- > 0) {
        cw_update_world_life();
        if (cw_searches>2) return -1;
        for (int i = 0; i < CW_SPOTS; i++) {
            CwSpot *spot = &cw_map()->spots[i];
            CwNpcState *n = &cw.npc[i];
            if (!spot->sprite_base || !cw_spot_active_now(spot)) continue;
            if (!cw_floor_static(cw.pos.room,n->x,n->y) || cw_npc_at(n->x,n->y,i)) return -1;
            if (n->step) {
                if ((cw_map()->floor[n->y][n->x]&3) == 2) return -1;
                if (abs(n->prev_x-n->x)+abs(n->prev_y-n->y) != 1) return -1;
                if (i < 31) moved |= 1 << i;
            }
        }
    }
    return moved;
}
#endif

void curator_qa_goto(int screen, int param, int sub_tab, int sel) {
    if (screen == SCR_WORLD) { if (g_world_available && !cw.pack) cw_open(); return; }
    cw_close();
    g_redraw_frames = REDRAW_SETTLE_FRAMES;
    g_letter_picker_open = g_surprise_open = g_switcher_open = g_error_modal = g_lightbox_open = g_year_picker_open = g_tl_series_picker_open = g_secrets_open = g_ver_exp_open = 0;
    close_ra_panel();
    g_lang_welcome_open = 0;
    g_note_ed_open = g_hw_modal_open = g_stats_modal_open = 0;
    close_sound_museum();
    g_details_scroll_px = 0;
    g_det_about_sel = -1;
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
    if (screen == SCR_DETAILS && param >= 0 && param < gm_count()) {
        (void)cdb3_get_dossier(param);
        (void)csp_secrets_prepare(gm_id(param));
    }
    g_list_dirty = 1;
    rebuild_current_list();
}

int curator_qa_game_count(void)        { return gm_count(); }
int curator_qa_list_count(void)        { return g_list_count; }
int curator_qa_screen(void)            { return (int)g_st.screen; }
int curator_qa_nav_tab(void)           { return g_st.nav_tab; }
int curator_qa_sel(void)               { return g_st.sel; }
int curator_qa_subtab(void)            { return g_st.sub_tab; }
int curator_qa_focus_zone(void)        { return g_st.focus_zone; }
int curator_qa_series_count(void)      { return g_series_count; }
int curator_qa_random_series_idx(void) { return g_random_series_idx; }
int curator_qa_find_game(const char *id) { return cdb3_find_id(id); }
int curator_qa_blocked_launch_game(void) { return g_error_modal ? g_error_game_idx : -1; }
int curator_qa_copilot_pick(void) { return g_v8_oracle_open ? oracle_followup : -1; }
int curator_qa_copilot_game(void) { return g_v8_oracle_open ? g_v8_oracle_gi : -1; }
int curator_qa_vault_count(void) { return g_st.screen == SCR_RADAR ? vault_count[g_st.sub_tab] : 0; }
int curator_qa_stage_frame(void) { return stage_frame; }
int curator_qa_gallery_count(void) { return gm_gal_count(stage_game); }
int curator_qa_home_history(void) { return rec_previous[REC_HOME].count; }
int curator_qa_home_previous(int gi) { return rec_previous_has(REC_HOME, gi); }
int curator_qa_vault_filter(void) { return g_vault_qual_filter; }
int curator_qa_preview_game(void) {
    if (g_st.screen == SCR_SERIES_DETAIL && g_st.param >= 0 && g_st.param < g_series_count &&
        g_st.sel >= 0 && g_st.sel < g_series_list[g_st.param].count) return g_series_list[g_st.param].games[g_st.sel];
    if (g_st.screen == SCR_RADAR && g_st.sel >= 0 && g_st.sel < vault_count[g_st.sub_tab])
        return vault_items[g_st.sub_tab][g_st.sel];
    if (g_st.screen == SCR_DETAILS) return g_st.param;
    if (g_st.screen == SCR_HOME && g_st.sel == 0 && g_home_rows[0].kind == HROW_HERO)
        return g_home_rows[0].items[g_home_row_sel[0]];
    return -1;
}
int curator_qa_year_count(void)        { return g_cdb3.loaded ? (int)g_cdb3.year_count : 0; }
int curator_qa_layout_rebuilds(void)   { return (int)g_art_layout.rebuilds; }
void curator_qa_open_series(int si)    { g_redraw_frames = REDRAW_SETTLE_FRAMES; act_open_series(si); }
void curator_qa_open_exhibit(int ei)   { g_redraw_frames = REDRAW_SETTLE_FRAMES; act_open_exhibit(ei); }
void curator_qa_open_lightbox(int gi, int idx) { g_redraw_frames = REDRAW_SETTLE_FRAMES; open_gallery_lightbox(gi, idx); }
void curator_qa_open_modal(int which) {
    g_redraw_frames = REDRAW_SETTLE_FRAMES;
    g_stats_modal_open = g_clock_modal_open = g_logs_modal_open = g_note_ed_open = g_hw_modal_open = 0;
    close_sound_museum();
    if (which == 1) open_journal_passport_modal(0);
    else if (which == 2) util_open_clock_modal();
    else if (which == 3) util_open_logs_modal();
    else if (which == 4) open_journal_passport_modal(2);
    else if (which == 5) open_hardware_modal(0);
    else if (which == 6) open_sound_museum(1);
}
void curator_qa_set_filter(int f)      { g_redraw_frames = REDRAW_SETTLE_FRAMES; g_st.filter_mode = f; g_list_dirty = 1; rebuild_current_list(); }
void curator_qa_set_details_scroll(int px, int zone) { g_redraw_frames = REDRAW_SETTLE_FRAMES; g_details_scroll_px = px; g_st.focus_zone = zone; }
int curator_qa_in_render(void)         { return g_in_render; }
unsigned long long curator_qa_render_count(void) { return (unsigned long long)g_render_count; }
int curator_qa_details_scroll(void)    { return g_details_scroll_px; }
int curator_qa_v6_studio_for_game(int gi)  { return v6_studio_for_game(gi); }
int curator_qa_v6_creator_for_game(int gi) { return v6_creator_for_game(gi); }
int curator_qa_v6_entity_count(void)       { return (int)g_v6_ent.entity_count; }
int curator_qa_v6_voice_count(int tab)     { return v6_voices_tab_count(tab); }
int curator_qa_v6_radar_count(void)        { return v6_disc_radar_count(); }
int curator_qa_v6_cat_count(int cat)       { return v6_disc_cat_count(cat); }
int curator_qa_v6_brazil_count(void)       { return v6_disc_brazil_count(); }
int curator_qa_v6_adj_count(int gi)        { return v6_disc_adj_count(gi); }
void curator_qa_open_radar(int tab)        { g_stats_modal_open = g_surprise_open = g_lang_welcome_open = 0; g_redraw_frames = REDRAW_SETTLE_FRAMES; vault_session = 0x5A5A1233u; act_open_radar(tab); }
void curator_qa_open_brazil(int tab)       { g_stats_modal_open = g_surprise_open = g_lang_welcome_open = 0; g_redraw_frames = REDRAW_SETTLE_FRAMES; act_open_cultures_world(tab); }
void curator_qa_open_mystery(void)         { g_lang_welcome_open = 0; g_redraw_frames = REDRAW_SETTLE_FRAMES; open_mystery_modal(); }
void curator_qa_mystery_next(void)         { g_redraw_frames = REDRAW_SETTLE_FRAMES; mystery_pick_next(); }
void curator_qa_mystery_reveal(void)       { g_redraw_frames = REDRAW_SETTLE_FRAMES; g_mystery_revealed = 1; }
int curator_qa_mystery_game(void)          { return g_surprise_game_idx; }
void curator_qa_open_lang_welcome(int sel) { g_redraw_frames = REDRAW_SETTLE_FRAMES; g_lang_welcome_sel = sel ? 1 : 0; g_lang_welcome_open = 1; }
int curator_qa_lang_welcome_open(void)     { return g_lang_welcome_open; }
int curator_qa_get_language(void)          { return g_prefs.language; }
int curator_qa_prog_xp(void)               { return g_prog.total_xp; }
int curator_qa_prog_rank(void)             { return g_prog.rank_idx + 1; }
int curator_qa_prog_milestones(void)       { return g_prog.milestones_earned; }
void curator_qa_open_passport(int tab)     { g_surprise_open = g_lang_welcome_open = 0; g_redraw_frames = REDRAW_SETTLE_FRAMES; open_journal_passport_modal(tab); }
void curator_qa_set_accent(int theme)      { g_prefs.accent_theme = (theme >= 0 && theme < ACCENT_COUNT) ? theme : 0; g_redraw_frames = REDRAW_SETTLE_FRAMES; }
void curator_qa_open_fm_session(int stage) { g_stats_modal_open = g_surprise_open = g_lang_welcome_open = 0; g_redraw_frames = REDRAW_SETTLE_FRAMES; act_open_fm_session(stage); }
int  curator_qa_fm_count(void)             { return fm_pool_count(); }
int  curator_qa_fm_game(void)              { const V6RadarItem *ri = fm_current_radar(g_st.param); return ri ? (int)ri->game_idx : -1; }
int  curator_qa_fm_stage(void)             { return (g_st.screen == SCR_FM_SESSION) ? g_st.sub_tab : -1; }
int  curator_qa_fm_conn_count(void)        { int gi = curator_qa_fm_game(); if (gi >= 0) fm_build_connections(gi); return g_fm_conn_cnt; }
void curator_qa_fm_select_pos(int pos)     { g_st.param = pos; g_redraw_frames = REDRAW_SETTLE_FRAMES; int gi = curator_qa_fm_game(); if (gi >= 0) fm_prepare_game(gi); }
int curator_qa_active_rom(int gi, char *out, int out_sz) {
    if (!out || out_sz <= 0) return 0;
    out[0] = '\0';
    if (gi < 0 || gi >= gm_count()) return 0;
    const Cdb3Dossier *d = cdb3_get_dossier(gi);
    const char *p = gm_active_rom_path(gi, d);
    return snprintf(out, (size_t)out_sz, "%s", p ? p : "");
}

/* Writes a clean JSON memory breakdown + OS RSS (macOS & Linux VmRSS/VmHWM) + frame timing into `out`! */
int curator_qa_mem_report(char *out, int out_sz) {
    size_t hwm_bytes = 0;
    size_t rss_bytes = read_os_rss_bytes(&hwm_bytes);
    size_t idx_b   = g_cdb3.mem_index_bytes + (size_t)g_list_cap * sizeof(int) + (size_t)g_tl_row_cap * sizeof(int);
    size_t dos_b   = g_cdb3.mem_dossier_bytes + g_cdb3.mem_exhibit_bytes + g_art_layout.alloc_bytes;
    size_t cov_b   = g_res.mem_cover_bytes;
    size_t hero_b  = g_res.mem_hero_bytes;
    size_t lb_b    = g_res.mem_lightbox_bytes;
    size_t fb_b    = sizeof(g_fb);
    size_t csp_b   = csp_mem_usage_bytes();
    size_t v6_b    = v6_mem_usage_bytes();
    size_t disc_b  = v6_disc_mem_usage_bytes();
    size_t model_b = model_mem_usage_bytes();
    size_t synth_b = sound_museum_mem_bytes();
    size_t discovery_b = sizeof(vault_items) + sizeof(vault_seen) + sizeof(vault_positions)
                       + sizeof(rec_history) + sizeof(rec_previous);
    size_t state_b = sizeof(cw) + sizeof(cw_fields) + sizeof(cw_air_ground) + sizeof(cw_air_dye) + sizeof(cw_air_sky) + sizeof(cw_air_cabin) + discovery_b + sizeof(g_res) + sizeof(g_cdb3) + sizeof(g_home_rows) + sizeof(g_series_list) + sizeof(g_hits) + sizeof(g_jplay_list) + model_b + synth_b + v6_b + disc_b;
    size_t own_tot = idx_b + dos_b + cov_b + hero_b + lb_b + fb_b + state_b
                   + (cw.shots ? CW_REEL_BYTES : 0) /* The pack is mapped from the card, not held in memory. */
                   + (cw.spr_cache ? CW_RES_SPRITES * sizeof(CwSprite4) : 0)
                   + (cw.port_cache ? sizeof(CwPortrait) : 0)
                   + (cw.glass ? CW_GLASS * sizeof(*cw.glass) : 0)
                   + (cw.folk ? c3_rd32(cw.pack->folk_len) : 0);
    uint64_t avg_us = g_ft_frames ? (g_ft_sum_us / g_ft_frames) : 0;

    return snprintf(out, (size_t)out_sz,
        "{\"games\":%d,\"years\":%u,\"exhibits\":%u,\"series\":%d,"
        "\"index_bytes\":%zu,\"dossier_layout_bytes\":%zu,\"covers_bytes\":%zu,"
        "\"hero_bytes\":%zu,\"lightbox_bytes\":%zu,\"fb_bytes\":%zu,\"state_bytes\":%zu,"
        "\"csp_bytes\":%zu,\"v6_disc_bytes\":%zu,\"v6_disc_load_us\":%llu,\"model_bytes\":%zu,\"audio_synth_bytes\":%zu,"
        "\"own_total_bytes\":%zu,\"io_peak_bytes\":%zu,\"host_rss_bytes\":%zu,\"host_hwm_bytes\":%zu,"
        "\"frame_avg_us\":%llu,\"frame_max_us\":%llu,"
        "\"r565_hits\":%u,\"png_fallbacks\":%u,\"neg_hits\":%u,\"evictions\":%u,"
        "\"dossier_disk_reads\":%u,\"dossier_cache_hits\":%u,\"layout_rebuilds\":%u}",
        gm_count(), g_cdb3.year_count, g_cdb3.exhibit_count, g_series_count,
        idx_b, dos_b, cov_b, hero_b, lb_b, fb_b, state_b,
        csp_b, disc_b, (unsigned long long)g_v6_disc.load_us, model_b, synth_b,
        own_tot, g_res.mem_io_peak_bytes, rss_bytes, hwm_bytes,
        (unsigned long long)avg_us, (unsigned long long)g_ft_max_us,
        g_res.r565_hits, g_res.png_fallbacks, g_res.neg_hits, g_res.evictions,
        g_cdb3.dossier_disk_reads, g_cdb3.dossier_cache_hits, g_art_layout.rebuilds);
}

unsigned retro_get_region(void)                                    { return RETRO_REGION_NTSC; }
size_t   retro_serialize_size(void)                                { return 0; }
bool     retro_serialize(void *d, size_t s)                        { (void)d; (void)s; return false; }
bool     retro_unserialize(const void *d, size_t s)                { (void)d; (void)s; return false; }
void     retro_cheat_reset(void)                                   {}
void     retro_cheat_set(unsigned i, bool e, const char *c)        { (void)i; (void)e; (void)c; }
void    *retro_get_memory_data(unsigned id)                        { (void)id; return NULL; }
size_t   retro_get_memory_size(unsigned id)                        { (void)id; return 0; }
bool     retro_load_game_special(unsigned t, const struct retro_game_info *i, size_t n) { (void)t; (void)i; (void)n; return false; }
