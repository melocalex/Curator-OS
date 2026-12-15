/* First-person cartridge insertion cutscene & real game launch (CW05). */
#ifdef __APPLE__
static int (*cw_host_play)(const char *);
void curator_world_set_player(int (*callback)(const char *)) { cw_host_play = callback; }
#endif

/* Reuse the room background buffer for four 400x300 frames (960 KB). */
static int cw_load_reel(void) {
    long offset = (long)c3_rd32(cw.pack->cut_off);
    FILE *f = fopen(CW_PACK, "rb");
    int ok = f && !fseek(f, offset, SEEK_SET) && fread(cw.bg, 1, CW_REEL_BYTES, f) == CW_REEL_BYTES &&
             c3_crc32((uint8_t *)cw.bg, CW_REEL_BYTES) == c3_rd32(cw.pack->cut_crc);
    if (f) fclose(f);
    return ok;
}

static void cw_finish_reel(int launch) {
    int gi = cw.card - 1;
    cw.card = cw.reel = cw.elapsed = 0;
    if (!cw_read_room(cw.pos.room)) { nav_pop(); cw_unavailable(); return; }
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
        else cw.card = 0;
        curator_sfx(CSFX_BACK, g_prefs.ui_sounds);
    } else if (cw.reel) {
        if (++cw.elapsed < cw.pack->holds[cw.reel - 1]) return;
        cw.elapsed = 0;
        if (cw.reel == 4) { cw_finish_reel(1); return; }
        if (++cw.reel == 3) curator_sfx(CSFX_CONFIRM, g_prefs.ui_sounds);
        if (cw.reel == 4) curator_sfx(CSFX_LAUNCH, g_prefs.ui_sounds);
    } else if (btn_confirm_pressed() && cw_save()) {
        if (g_prefs.reduce_motion) { cw_finish_reel(1); return; }
        if (!cw_load_reel()) {
            cw_finish_reel(0);
            show_toast(cw_lang("Falha na cena do cartucho", "Cartridge scene unavailable"));
            return;
        }
        cw.reel = 1;
        curator_sfx(CSFX_FOCUS_SOFT, g_prefs.ui_sounds);
    }
}
