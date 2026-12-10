/*
 * curator_cdb.h — Zero-Dependency Binary Indexed DB Reader (CDB1) & Gaming Journal
 *
 * Reads `curator_extra.cdb` (~355 KB) compiled from `curator.sqlite3` in a single
 * contiguous fread() (~2 ms on FAT32 SD) and serves O(log N) binary-search lookups
 * (<0.01 ms on HiChip HC16xx MIPS32r2) with zero SQLite runtime RAM overhead:
 *   - Franchise / Series graph across all 2,647 games
 *   - Internet-backed "If you played X, you'll like Y" recommendations (EN/PT-BR)
 *   - Pocket Move Lists, Cheats & Secret Codes
 *   - RetroAchievements & Offline Curator Medals
 *   - "On This Day in Gaming" dated milestones
 *   - 2-Player / TV Couch Night & "Surprise Me" Quality Gem flags
 *
 * Also persists the player's local Gaming Journal (`journal.tsv`):
 *   - 1..5 star ratings, real launch/session count, and locally checked medal bitmask.
 */
#ifndef CURATOR_CDB_H
#define CURATOR_CDB_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CDB_FLAG_2P_COUCH   0x01
#define CDB_FLAG_GEM_PICK   0x02
#define CDB_FLAG_HAS_RA     0x04
#define CDB_FLAG_HAS_GAL    0x08

#define CDB_EDGE_SERIES     1
#define CDB_EDGE_REC        2

#define CDB_OP_CRITIC_SCORE 1
#define CDB_OP_PLAYER_SCORE 2
#define CDB_OP_PERIOD       3
#define CDB_OP_RETRO        4
#define CDB_OP_PLAYER_VIEW  5

typedef struct __attribute__((packed)) {
    char     magic[4];         /* "CDB2" */
    uint32_t version;          /* 2 */
    uint32_t game_count;
    uint32_t games_offset;
    uint32_t edge_count;
    uint32_t edges_offset;
    uint32_t guide_count;
    uint32_t guides_offset;
    uint32_t ach_count;
    uint32_t achs_offset;
    uint32_t milestone_count;
    uint32_t milestones_offset;
    uint32_t gallery_count;
    uint32_t gallery_offset;
    uint32_t opinion_count;
    uint32_t opinion_offset;
    uint32_t exhibit_count;
    uint32_t exhibits_offset;
    uint32_t exgame_count;
    uint32_t exgames_offset;
    uint32_t strings_offset;
    uint32_t strings_size;
} CdbHeader;

typedef struct __attribute__((packed)) {
    uint32_t id_hash;
    uint32_t id_str;
    uint32_t series_str;
    uint32_t edge_start;
    uint16_t edge_count;
    uint16_t guide_count;
    uint32_t guide_start;
    uint32_t ach_start;
    uint16_t ach_count;
    uint16_t flags;
    uint32_t long_story_en_str;
    uint32_t long_story_pt_str;
    uint32_t gallery_start;
    uint16_t gallery_count;
    uint16_t opinion_count;
    uint32_t opinion_start;
} CdbGame;

typedef struct __attribute__((packed)) {
    uint32_t path_str;
    uint32_t caption_en_str;
    uint32_t caption_pt_str;
    uint32_t source_str;
    uint8_t  kind;       /* 1=gameplay, 2=title, 3=scene/select, 4=historical */
    uint8_t  flags;
    uint16_t pad;
} CdbGalleryItem;

typedef struct __attribute__((packed)) {
    uint8_t  kind;       /* 1=Critic Score, 2=Player Score, 3=Period, 4=Retro, 5=Player View */
    uint8_t  pad;
    uint16_t year;
    uint32_t source_str;
    uint32_t score_str;
    uint32_t edition_str;
    uint32_t text_en_str;
    uint32_t text_pt_str;
} CdbOpinion;

typedef struct __attribute__((packed)) {
    uint32_t id_str;
    uint32_t cat_en_str;
    uint32_t cat_pt_str;
    uint32_t era_str;
    uint32_t title_en_str;
    uint32_t title_pt_str;
    uint32_t hook_en_str;
    uint32_t hook_pt_str;
    uint32_t body_en_str;
    uint32_t body_pt_str;
    uint32_t sources_str;
    uint32_t related_ex_str;
    uint32_t game_start;
    uint16_t game_count;
    uint16_t flags;      /* bit0=has_pt, bit1=brazil_track */
} CdbExhibit;

typedef struct __attribute__((packed)) {
    uint32_t target_id_str;
    uint32_t reason_en_str;
    uint32_t reason_pt_str;
    uint8_t  edge_type;
    uint8_t  score;
    uint16_t pad;
} CdbEdge;

typedef struct __attribute__((packed)) {
    uint32_t title_en_str;
    uint32_t title_pt_str;
    uint32_t body_en_str;
    uint32_t body_pt_str;
} CdbGuide;

typedef struct __attribute__((packed)) {
    uint32_t ra_id;
    uint32_t title_en_str;
    uint32_t title_pt_str;
    uint32_t desc_en_str;
    uint32_t desc_pt_str;
    uint16_t points;
    uint8_t  unlocked_ra;
    uint8_t  source_type; /* 1=RetroAchievements, 2=Curator Challenge */
} CdbAch;

typedef struct __attribute__((packed)) {
    uint8_t  month;
    uint8_t  day;
    uint16_t year;
    uint32_t title_en_str;
    uint32_t title_pt_str;
    uint32_t body_en_str;
    uint32_t body_pt_str;
    uint32_t linked_game_id_str;
} CdbMilestone;

typedef struct {
    uint8_t  *buf;
    size_t    size;
    CdbHeader hdr;
    const CdbGame        *games;
    const CdbEdge        *edges;
    const CdbGuide       *guides;
    const CdbAch         *achs;
    const CdbMilestone   *milestones;
    const CdbGalleryItem *gallery;
    const CdbOpinion     *opinions;
    const CdbExhibit     *exhibits;
    const uint32_t       *exgames;
    const char           *strings;
    int                   loaded;
} CuratorCdb;

static CuratorCdb g_cdb = {0};

static inline uint32_t cdb_fnv1a(const char *s) {
    uint32_t h = 0x811C9DC5u;
    if (!s) return h;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h ^= (uint32_t)(*p);
        h *= 0x01000193u;
    }
    return h;
}

static inline const char *cdb_str(uint32_t off) {
    if (!g_cdb.loaded || !off || off >= g_cdb.hdr.strings_size) return "";
    return g_cdb.strings + off;
}

static void cdb_free(void) {
    if (g_cdb.buf) { free(g_cdb.buf); g_cdb.buf = NULL; }
    memset(&g_cdb, 0, sizeof(g_cdb));
}

static int cdb_load(const char *path) {
    cdb_free();
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < (long)sizeof(CdbHeader) || sz > 16 * 1024 * 1024) {
        fclose(f);
        return 0;
    }
    g_cdb.buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!g_cdb.buf) { fclose(f); return 0; }
    if (fread(g_cdb.buf, 1, (size_t)sz, f) != (size_t)sz) {
        fclose(f); cdb_free(); return 0;
    }
    fclose(f);
    g_cdb.buf[sz] = '\0';
    g_cdb.size = (size_t)sz;
    memcpy(&g_cdb.hdr, g_cdb.buf, sizeof(CdbHeader));

    if (memcmp(g_cdb.hdr.magic, "CDB2", 4) != 0 || g_cdb.hdr.version != 2) {
        cdb_free(); return 0;
    }
    if ((size_t)g_cdb.hdr.strings_offset + g_cdb.hdr.strings_size > g_cdb.size) {
        cdb_free(); return 0;
    }
    g_cdb.games      = (const CdbGame        *)(g_cdb.buf + g_cdb.hdr.games_offset);
    g_cdb.edges      = (const CdbEdge        *)(g_cdb.buf + g_cdb.hdr.edges_offset);
    g_cdb.guides     = (const CdbGuide       *)(g_cdb.buf + g_cdb.hdr.guides_offset);
    g_cdb.achs       = (const CdbAch         *)(g_cdb.buf + g_cdb.hdr.achs_offset);
    g_cdb.milestones = (const CdbMilestone   *)(g_cdb.buf + g_cdb.hdr.milestones_offset);
    g_cdb.gallery    = (const CdbGalleryItem *)(g_cdb.buf + g_cdb.hdr.gallery_offset);
    g_cdb.opinions   = (const CdbOpinion     *)(g_cdb.buf + g_cdb.hdr.opinion_offset);
    g_cdb.exhibits   = (const CdbExhibit     *)(g_cdb.buf + g_cdb.hdr.exhibits_offset);
    g_cdb.exgames    = (const uint32_t       *)(g_cdb.buf + g_cdb.hdr.exgames_offset);
    g_cdb.strings    = (const char           *)(g_cdb.buf + g_cdb.hdr.strings_offset);
    g_cdb.loaded = 1;
    return 1;
}

/* O(log N) lookup by canonical game_id */
static const CdbGame *cdb_find_game(const char *game_id) {
    if (!g_cdb.loaded || !game_id || !*game_id || g_cdb.hdr.game_count == 0) return NULL;
    uint32_t h = cdb_fnv1a(game_id);
    int lo = 0, hi = (int)g_cdb.hdr.game_count - 1;
    while (lo <= hi) {
        int mid = lo + ((hi - lo) >> 1);
        uint32_t mh = g_cdb.games[mid].id_hash;
        if (mh < h) { lo = mid + 1; }
        else if (mh > h) { hi = mid - 1; }
        else {
            /* Scan around mid in case of identical hash */
            int k = mid;
            while (k > 0 && g_cdb.games[k - 1].id_hash == h) k--;
            while (k < (int)g_cdb.hdr.game_count && g_cdb.games[k].id_hash == h) {
                if (strcmp(cdb_str(g_cdb.games[k].id_str), game_id) == 0)
                    return &g_cdb.games[k];
                k++;
            }
            return NULL;
        }
    }
    return NULL;
}

static inline uint16_t cdb_game_flags(const char *game_id) {
    const CdbGame *cg = cdb_find_game(game_id);
    return cg ? cg->flags : 0;
}

static inline const char *cdb_game_series(const char *game_id) {
    const CdbGame *cg = cdb_find_game(game_id);
    return cg ? cdb_str(cg->series_str) : "";
}

/* Pick the best "On This Day in Gaming" milestone for current calendar date (or deterministic rotation) */
static __attribute__((unused)) const CdbMilestone *cdb_today_milestone(int offset) {
    if (!g_cdb.loaded || g_cdb.hdr.milestone_count == 0) return NULL;
    int best = 0;
    time_t now = time(NULL);
    struct tm tmv;
    if (now >= 1704067200 && localtime_r(&now, &tmv)) {
        int today_doy = (tmv.tm_mon + 1) * 31 + tmv.tm_mday;
        int best_dist = 9999;
        for (uint32_t i = 0; i < g_cdb.hdr.milestone_count; i++) {
            int doy = g_cdb.milestones[i].month * 31 + g_cdb.milestones[i].day;
            int d = abs(doy - today_doy);
            if (d > 186) d = 372 - d;
            if (d < best_dist) { best_dist = d; best = (int)i; }
        }
    }
    int idx = (best + offset) % (int)g_cdb.hdr.milestone_count;
    if (idx < 0) idx += (int)g_cdb.hdr.milestone_count;
    return &g_cdb.milestones[idx];
}

/* ---- Local Gaming Journal Persistence (stars 0..5, launches, offline medal bitmask) ---- */
typedef struct {
    char     game_id[56];
    uint8_t  stars;        /* 0 = unrated, 1..5 */
    uint16_t launches;     /* real launch count */
    uint32_t medal_mask;   /* local offline trophy checklist bits (0..31) */
} JournalEntry;

#define MAX_JOURNAL 1024
static JournalEntry g_journal[MAX_JOURNAL];
static int          g_journal_count = 0;

static JournalEntry *journal_get(const char *game_id, int create) {
    if (!game_id || !*game_id) return NULL;
    for (int i = 0; i < g_journal_count; i++) {
        if (strcmp(g_journal[i].game_id, game_id) == 0) return &g_journal[i];
    }
    if (!create || g_journal_count >= MAX_JOURNAL) return NULL;
    JournalEntry *e = &g_journal[g_journal_count++];
    memset(e, 0, sizeof(*e));
    strncpy(e->game_id, game_id, sizeof(e->game_id) - 1);
    return e;
}

static void journal_load(const char *sd_root) {
    g_journal_count = 0;
    char path[512];
    snprintf(path, sizeof(path), "%s/frogui/curator/journal.tsv", sd_root);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f) && g_journal_count < MAX_JOURNAL) {
        if (line[0] == '#' || line[0] == '\n') continue;
        char id[56] = {0};
        unsigned st = 0, ln = 0, mm = 0;
        if (sscanf(line, "%55[^\t]\t%u\t%u\t%x", id, &st, &ln, &mm) >= 2) {
            JournalEntry *e = journal_get(id, 1);
            if (e) {
                e->stars = (uint8_t)(st <= 5 ? st : 5);
                e->launches = (uint16_t)ln;
                e->medal_mask = (uint32_t)mm;
            }
        }
    }
    fclose(f);
}

static void journal_save(const char *sd_root) {
    char path[512], tmp[512];
    snprintf(path, sizeof(path), "%s/frogui/curator/journal.tsv", sd_root);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "# game_id\tstars\tlaunches\tmedal_mask_hex\n");
    for (int i = 0; i < g_journal_count; i++) {
        JournalEntry *e = &g_journal[i];
        if (e->stars || e->launches || e->medal_mask) {
            fprintf(f, "%s\t%u\t%u\t%x\n", e->game_id, e->stars, e->launches, e->medal_mask);
        }
    }
    fclose(f);
    rename(tmp, path);
}

#endif /* CURATOR_CDB_H */
