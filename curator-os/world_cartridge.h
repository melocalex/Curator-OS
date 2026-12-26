/* First-person cartridge insertion cutscene & real game launch (CW05). */
#ifdef __APPLE__
static int (*cw_host_play)(const char *);
void curator_world_set_player(int (*callback)(const char *)) { cw_host_play = callback; }
#endif

/* Every console has its own scene. Same order as CW_REELS in build.py; the first one stands in for the rest. */
static int cw_reel_of(int gi) {
    static const char *const console[CW_REELS] = {"snes", "sega", "gba", "gb", "sms", "gg", "nes", "32x", "ngpc", "ports"};
    for (int i = 0; i < CW_REELS; i++)
        if (!strcasecmp(gm_plat_id(gi), console[i])) return i;
    return 0;
}

static void cw_finish_reel(int launch) {
    int gi = cw.card - 1;
    cw.card = cw.reel = cw.elapsed = cw.coin = 0;
    cw_hide_shots();
    g_input_lock_frames = 4;
    if (!launch) return;
#ifdef __APPLE__
    if (cw_host_play && cw_host_play(gm_id(gi))) { cw_accepted_launch(gi); return; }
#endif
    attempt_launch_game(gi);
}

static void cw_play_input(void) {
    if (btn_back_pressed()) {
        if (cw.reel) cw_finish_reel(0);
        else cw.card = cw.coin = 0;
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
    } else if (cw.reel) {
        if (++cw.elapsed < cw.pack->holds[cw.reel - 1]) return;
        cw.elapsed = 0;
        if (cw.reel == 4) { cw_finish_reel(1); return; }
        if (++cw.reel == 3) curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        if (cw.reel == 4) curator_sfx(CSFX_LAUNCH, g_prefs.ui_sounds);
    } else if (btn_confirm_pressed() && cw_save()) {
        if (g_prefs.reduce_motion || cw.coin) { cw_finish_reel(1); return; }
        int reel = cw_reel_of(cw.card - 1);
        if (!cw_show_shots(cw.pack->cut_off[reel], cw.pack->cut_crc[reel])) {
            cw_finish_reel(0);
            show_toast(cw_lang("Falha na cena do cartucho", "Cartridge scene unavailable"));
            return;
        }
        cw.reel = 1;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    }
}
