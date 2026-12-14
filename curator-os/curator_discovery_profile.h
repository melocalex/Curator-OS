/* Small, offline discovery history. Only stable catalog IDs go to disk.
 * Keep the startup snapshot fixed so changing language or text size cannot
 * replace the three games while the player is looking at them. */
#ifndef CURATOR_DISCOVERY_PROFILE_H
#define CURATOR_DISCOVERY_PROFILE_H

enum { REC_HOME, REC_VAULT, REC_MYSTERY, REC_CHANNELS, REC_DEPTH = 18 };
typedef struct { int games[REC_DEPTH], count; } RecentPicks;
static RecentPicks rec_history[REC_CHANNELS], rec_previous[REC_CHANNELS];
static int rec_dirty;
#define REC_PATH SD_ROOT "/frogui/curator/discovery_history.tsv"

static int rec_previous_has(int channel, int gi) {
    const RecentPicks *r = &rec_previous[channel];
    for (int i = 0; i < r->count; i++) if (r->games[i] == gi) return 1;
    return 0;
}

static void rec_note(int channel, int gi) {
    if (!gm_avail(gi) || gm_hidden(gi)) return;
    RecentPicks *r = &rec_history[channel];
    int i = 0;
    while (i < r->count && r->games[i] != gi) i++;
    if (i == 0 && r->count) return;
    if (i == REC_DEPTH) i--;
    else if (i == r->count) r->count++;
    memmove(r->games + 1, r->games, i * sizeof(int));
    r->games[0] = gi;
    rec_dirty = 1;
}

static void rec_load(void) {
    memset(rec_history, 0, sizeof(rec_history));
    FILE *f = fopen(REC_PATH, "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            int c = line[0] - '0';
            if (c < 0 || c >= REC_CHANNELS || line[1] != '\t') continue;
            line[strcspn(line, "\r\n")] = 0;
            rec_note(c, cdb3_find_id(line + 2));
        }
        fclose(f);
    }
    memcpy(rec_previous, rec_history, sizeof(rec_previous));
    rec_dirty = 0;
}

static void rec_flush(void) {
    if (!rec_dirty || !g_storage_ok || g_force_storage_err) return;
    FILE *f = fopen(REC_PATH ".tmp", "w");
    if (!f) return;
    fprintf(f, "#v1\n");
    for (int c = 0; c < REC_CHANNELS; c++)
        for (int i = rec_history[c].count - 1; i >= 0; i--)
            fprintf(f, "%d\t%s\n", c, gm_id(rec_history[c].games[i]));
    int ok = !ferror(f) && fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (fclose(f) == 0 && ok && rename(REC_PATH ".tmp", REC_PATH) == 0)
        rec_dirty = 0;
    else remove(REC_PATH ".tmp");
}

/* A favourite and recent play count more than time alone. No inferred taste
 * on a fresh profile and no duration claims based on genre alone. */
static int rec_genre, rec_anchor, rec_played, rec_platforms;
static void rec_profile(void) {
    unsigned weights[256] = {0};
    int anchor_score[256] = {0}, anchors[256] = {0}, platforms[MAX_PLATFORMS] = {0};
    rec_genre = rec_anchor = -1;
    rec_played = rec_platforms = 0;
    for (int i = 0; i < gm_count(); i++) {
        if (!gm_avail(i) || gm_hidden(i)) continue;
        int played = gm_is_played_for_stamp(i);
        if (!played && !gm_fav(i)) continue;
        int plat = gm_plat_idx(i);
        if (played) {
            rec_played++;
            if (plat >= 0 && plat < MAX_PLATFORMS && !platforms[plat]++) rec_platforms++;
        }
        int genre = g_cdb3.games[i].genre_id;
        if (genre > 255 || !gm_genre(i)[0]) continue;
        int score = 1 + 4 * !!gm_fav(i) + 2 * (gm_playtime(i) >= 1800) +
                    3 * (gm_recent_rank(i) > 0 && gm_recent_rank(i) <= 5);
        weights[genre] += score;
        if (score > anchor_score[genre]) { anchors[genre] = i; anchor_score[genre] = score; }
        if (rec_genre < 0 || weights[genre] > weights[rec_genre]) rec_genre = genre;
    }
    if (rec_genre >= 0) rec_anchor = anchors[rec_genre];
}
#endif
