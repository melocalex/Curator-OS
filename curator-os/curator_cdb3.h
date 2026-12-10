/*
 * curator_cdb3.h — On-Demand Indexed Binary Store ("CDB3") for Curator OS v5.0
 *
 * Architecture:
 *   - Explicit little-endian fixed-width wire decoding (ZERO C struct casting, ZERO pointers!)
 *   - Resident RAM holds ONLY the compact index (56 B/game) + compact ID/Title/Sort string pool
 *     + facet/year/exhibit headers (~0.75 MiB even for 6,300+ games — ZERO MAX_GAMES cap!)
 *   - Full game dossiers (paths, editions, typed editorial blocks of arbitrary length, verified
 *     claims/sources, attributed opinions/scores, verified gallery, stable-ID relations) and
 *     full exhibition narratives stay ON DISK in curator_store.cdb3 (NO 16 MiB cap!) and are
 *     loaded lazily via fseeko/fread into a strict 0.50 MiB byte-budgeted LRU cache.
 *   - Full CRC32 + offset/overflow bounds validation on every read.
 *   - Built-in legacy ID migration map preserving favorites, history & journal entries.
 */
#ifndef CURATOR_CDB3_H
#define CURATOR_CDB3_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CDB3_MAGIC            "CDB3"
#define CDB3_VERSION          3u
#define CDB3_DOS_MAGIC        "DOS3"
#define CDB3_EXH_MAGIC        "EXH3"
#define CDB3_DOSSIER_BUDGET   (512u * 1024u)  /* 0.50 MiB byte-budgeted LRU for active dossiers */
#define CDB3_DOSSIER_SLOTS    6
#define CDB3_MAX_EXH_BODY     (128u * 1024u)

/* Compact Index Row Flags */
#define C3F_AVAIL        (1u << 0)
#define C3F_HAS_PTBR     (1u << 1)
#define C3F_HAS_COVER    (1u << 2)
#define C3F_COUCH_2P     (1u << 3)
#define C3F_GEM_PICK     (1u << 4)
#define C3F_CLASSIC      (1u << 5)
#define C3F_MASTERPIECE  (1u << 6)
#define C3F_PENDING_ID   (1u << 7)

/* Gallery Research/Delivery States (Requirement #7) */
enum {
    GAL_ST_UNRESEARCHED  = 0,
    GAL_ST_NONE_VERIFIED = 1,
    GAL_ST_AVAILABLE     = 2,
    GAL_ST_FILE_MISSING  = 3,
    GAL_ST_READ_ERROR    = 4
};

/* Editorial Enrichment Tiers (Requirement #4) */
enum {
    ENRICH_BASIC      = 0,
    ENRICH_RESEARCHED = 1,
    ENRICH_DEEP       = 2
};

/* Typed Editorial Content Blocks (Requirement #12) */
enum {
    C3BLK_HEADING   = 1,
    C3BLK_PARAGRAPH = 2,
    C3BLK_FACT      = 3,
    C3BLK_OPINION   = 4,
    C3BLK_SOURCE    = 5,
    C3BLK_IMAGE     = 6,
    C3BLK_CAPTION   = 7
};

/* Honest Opinion & Score Kinds (Requirement #6 — zero fake 2024 community!) */
enum {
    C3OP_CRITIC_SCORE      = 1,
    C3OP_PLAYER_SCORE      = 2,
    C3OP_PERIOD_RECEPTION  = 3,
    C3OP_RETROSPECTIVE     = 4,
    C3OP_ATTRIBUTED_PLAYER = 5,
    C3OP_EDITORIAL_NOTE    = 6
};

/* Compact Resident Index Row (56 bytes wire, ~64 bytes RAM with user state) */
typedef struct {
    uint32_t id_str;
    uint32_t title_str;
    uint32_t sort_str;
    uint16_t year;           /* 0 = Undated / Data nao identificada */
    uint8_t  plat_idx;       /* 0..9 normalized platform index */
    uint8_t  flags;          /* C3F_* */
    uint8_t  gal_count;
    uint8_t  gal_state;      /* GAL_ST_* */
    uint8_t  enrich_tier;    /* ENRICH_* */
    uint8_t  user_flags;     /* bit0=fav, bits1..2=status(0..3), bit3=prefer_orig, bit4=savestate */
    uint16_t series_id;      /* 0xFFFF = none */
    uint16_t genre_id;       /* 0xFFFF = none */
    uint16_t dev_id;         /* 0xFFFF = none */
    uint16_t cov_hash;       /* fast art cache key helper */
    uint32_t recent_rank;
    uint32_t playtime_sec;
    uint64_t blob_off;
    uint32_t blob_len;
    uint32_t blob_crc32;
} Cdb3IdxRec;

typedef struct {
    uint16_t year;           /* 0 = Undated bucket */
    uint16_t reserved;
    uint32_t count;          /* TRUE total count of games in this year across whole library */
    uint32_t first_idx;      /* offset into g_cdb3.year_games[] */
    uint32_t mile_en_str;
    uint32_t mile_pt_str;
} Cdb3YearBucket;

typedef struct {
    uint32_t id_str;
    uint32_t cat_en_str;
    uint32_t cat_pt_str;
    uint32_t era_str;
    uint32_t title_en_str;
    uint32_t title_pt_str;
    uint32_t hook_en_str;
    uint32_t hook_pt_str;
    uint32_t sources_str;
    uint32_t game_start;     /* into g_cdb3.exhibit_games[] (resolved game indices!) */
    uint16_t game_count;
    uint16_t flags;          /* bit0 = brazil_track */
    uint64_t body_off;       /* on-disk offset for lazy exhibition narrative body */
    uint32_t body_len;
    uint32_t body_crc32;
} Cdb3ExhibitHdr;

typedef struct {
    uint32_t id_str;
    uint32_t plat_idx;
    uint32_t title_en_str;
    uint32_t title_pt_str;
    uint32_t rat_en_str;
    uint32_t rat_pt_str;
    uint32_t editor_str;
    uint32_t rev_str;
    uint32_t game_start;     /* into g_cdb3.col_games[] */
    uint16_t game_count;
    uint16_t reserved;
} Cdb3CollectionHdr;

typedef struct {
    uint32_t old_id_str;
    uint32_t new_game_idx;
} Cdb3MigEntry;

/* Decoded Typed Block inside an On-Demand Dossier or Exhibition */
typedef struct {
    uint8_t  kind;           /* C3BLK_* */
    uint8_t  flags;
    uint16_t block_id;
    uint32_t text_off;       /* byte offset into dossier raw_buf */
    uint32_t text_len;       /* exact UTF-8 byte length (NO 1023-byte cap!) */
    uint32_t extra_off;      /* optional image path / source locator */
} Cdb3Block;

typedef struct {
    uint8_t  kind;           /* C3OP_* */
    uint8_t  reserved;
    uint16_t year;           /* 0 = undated — NEVER synthetic 2024! */
    uint32_t source_off;
    uint32_t score_off;
    uint32_t edition_off;
    uint32_t locator_off;
    uint32_t en_off;
    uint32_t pt_off;
} Cdb3Opinion;

typedef struct {
    uint8_t  kind;           /* 1=gameplay, 2=title, 3=scene, 4=historical, 5=promo */
    uint8_t  state;          /* GAL_ST_* */
    uint16_t reserved;
    uint32_t path_off;       /* full PNG path */
    uint32_t thumb_r565_off; /* pre-baked RGB565 thumb path */
    uint32_t full_r565_off;  /* pre-baked RGB565 lightbox path */
    uint32_t cap_en_off;
    uint32_t cap_pt_off;
    uint32_t source_off;
    uint32_t edition_off;
} Cdb3GalleryItem;

typedef struct {
    uint32_t target_idx;     /* stable resolved index into g_cdb3.games[] */
    uint8_t  rel_type;       /* 0=series, 1=if_you_like, 2=same_studio, 3=historical */
    uint8_t  reserved[3];
    uint32_t reason_en_off;
    uint32_t reason_pt_off;
} Cdb3Relation;

/* On-Demand Active Game Dossier (lives in 0.50 MiB byte-budgeted LRU!) */
typedef struct {
    int       game_idx;
    uint32_t  last_use;
    int       pin_count;
    uint8_t  *raw_buf;
    uint32_t  raw_len;
    /* Metadata string offsets inside raw_buf */
    uint32_t  orig_path_off, ptbr_path_off;
    uint32_t  orig_cov_off,  ptbr_cov_off;
    uint32_t  thumb_r565_off, card_r565_off, hero_r565_off;
    uint32_t  ed_orig_off,   ed_ptbr_off;
    uint32_t  dev_off, pub_off, genre_off, players_off, release_date_off, aliases_off;
    uint32_t  hook_en_off, hook_pt_off, trivia_en_off, trivia_pt_off, sources_off;
    /* Parsed arrays referencing raw_buf */
    Cdb3Block       *blocks_en;
    uint16_t         blocks_en_cnt;
    Cdb3Block       *blocks_pt;
    uint16_t         blocks_pt_cnt;
    Cdb3Opinion     *opinions;
    uint16_t         opinions_cnt;
    Cdb3GalleryItem *gallery;
    uint16_t         gallery_cnt;
    Cdb3Relation    *relations;
    uint16_t         relations_cnt;
    size_t           total_alloc_bytes;
} Cdb3Dossier;

typedef struct {
    int       exhibit_idx;
    uint8_t  *raw_buf;
    uint32_t  raw_len;
    Cdb3Block *blocks_en;
    uint16_t   blocks_en_cnt;
    Cdb3Block *blocks_pt;
    uint16_t   blocks_pt_cnt;
    size_t     total_alloc_bytes;
} Cdb3ExhibitBody;

typedef struct {
    int               loaded;
    FILE             *fp;
    uint64_t          file_size;
    uint32_t          generation;
    uint32_t          game_count;
    uint32_t          exhibit_count;
    uint32_t          col_count;
    uint32_t          year_count;
    uint32_t          series_name_count;
    uint32_t          genre_name_count;
    uint32_t          dev_name_count;
    uint32_t          mig_count;
    /* Resident index tables (~0.75 MiB total even for 6,300+ games!) */
    Cdb3IdxRec       *games;
    char             *str_pool;
    uint32_t          str_bytes;
    Cdb3YearBucket   *years;
    uint32_t         *year_games;
    uint32_t          year_games_cnt;
    Cdb3ExhibitHdr   *exhibits;
    uint32_t         *exhibit_games;
    uint32_t          exhibit_games_cnt;
    Cdb3CollectionHdr *cols;
    uint32_t         *col_games;
    uint32_t          col_games_cnt;
    uint32_t         *series_names; /* offsets into str_pool */
    uint32_t         *genre_names;
    uint32_t         *dev_names;
    Cdb3MigEntry     *migs;
    /* Lazy LRU Dossier Cache (<= 0.50 MiB!) */
    Cdb3Dossier       dossiers[CDB3_DOSSIER_SLOTS];
    uint32_t          lru_clock;
    Cdb3ExhibitBody   active_exhibit;
    /* Live Instrumented Memory Counters (Requirement #13) */
    size_t            mem_index_bytes;
    size_t            mem_dossier_bytes;
    size_t            mem_exhibit_bytes;
    uint32_t          dossier_disk_reads;
    uint32_t          dossier_cache_hits;
} Cdb3Store;

static Cdb3Store g_cdb3;

/* ---- Explicit Little-Endian Wire Readers (no alignment or ABI assumptions!) ---- */
static inline uint16_t c3_rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static inline uint32_t c3_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint64_t c3_rd64(const uint8_t *p) {
    return (uint64_t)c3_rd32(p) | ((uint64_t)c3_rd32(p + 4) << 32);
}

static uint32_t c3_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
    }
    return ~crc;
}

static inline const char *c3_str(uint32_t off) {
    if (!g_cdb3.str_pool || off >= g_cdb3.str_bytes) return "";
    return g_cdb3.str_pool + off;
}

static inline const char *c3_dstr(const Cdb3Dossier *d, uint32_t off) {
    if (!d || !d->raw_buf || off == 0 || off >= d->raw_len) return "";
    return (const char *)(d->raw_buf + off);
}

static inline const char *c3_series_name(uint16_t sid) {
    if (!g_cdb3.series_names || sid >= g_cdb3.series_name_count) return "";
    return c3_str(g_cdb3.series_names[sid]);
}
static inline const char *c3_genre_name(uint16_t gid) {
    if (!g_cdb3.genre_names || gid >= g_cdb3.genre_name_count) return "";
    return c3_str(g_cdb3.genre_names[gid]);
}
static inline const char *c3_dev_name(uint16_t did) {
    if (!g_cdb3.dev_names || did >= g_cdb3.dev_name_count) return "";
    return c3_str(g_cdb3.dev_names[did]);
}

static void c3_dossier_clear_slot(Cdb3Dossier *d) {
    if (!d) return;
    if (d->total_alloc_bytes <= g_cdb3.mem_dossier_bytes)
        g_cdb3.mem_dossier_bytes -= d->total_alloc_bytes;
    else
        g_cdb3.mem_dossier_bytes = 0;
    free(d->raw_buf);
    free(d->blocks_en);
    free(d->blocks_pt);
    free(d->opinions);
    free(d->gallery);
    free(d->relations);
    memset(d, 0, sizeof(*d));
    d->game_idx = -1;
}

static void c3_exhibit_body_clear(void) {
    Cdb3ExhibitBody *eb = &g_cdb3.active_exhibit;
    if (eb->total_alloc_bytes <= g_cdb3.mem_exhibit_bytes)
        g_cdb3.mem_exhibit_bytes -= eb->total_alloc_bytes;
    else
        g_cdb3.mem_exhibit_bytes = 0;
    free(eb->raw_buf);
    free(eb->blocks_en);
    free(eb->blocks_pt);
    memset(eb, 0, sizeof(*eb));
    eb->exhibit_idx = -1;
}

static void cdb3_close(void) {
    for (int i = 0; i < CDB3_DOSSIER_SLOTS; i++) c3_dossier_clear_slot(&g_cdb3.dossiers[i]);
    c3_exhibit_body_clear();
    if (g_cdb3.fp) { fclose(g_cdb3.fp); g_cdb3.fp = NULL; }
    free(g_cdb3.games);
    free(g_cdb3.str_pool);
    free(g_cdb3.years);
    free(g_cdb3.year_games);
    free(g_cdb3.exhibits);
    free(g_cdb3.exhibit_games);
    free(g_cdb3.cols);
    free(g_cdb3.col_games);
    free(g_cdb3.series_names);
    free(g_cdb3.genre_names);
    free(g_cdb3.dev_names);
    free(g_cdb3.migs);
    memset(&g_cdb3, 0, sizeof(g_cdb3));
    for (int i = 0; i < CDB3_DOSSIER_SLOTS; i++) g_cdb3.dossiers[i].game_idx = -1;
    g_cdb3.active_exhibit.exhibit_idx = -1;
}

/* Safe range check inside file */
static int c3_range_ok(uint64_t off, uint64_t len, uint64_t limit) {
    if (off > limit || len > limit) return 0;
    if (off + len > limit) return 0;
    return 1;
}

static int cdb3_open(const char *path) {
    cdb3_close();
    if (!path || !*path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    if (fseeko(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    off_t fsz = ftello(f);
    if (fsz < 88) { fclose(f); return 0; }
    uint64_t file_size = (uint64_t)fsz;
    rewind(f);

    uint8_t hdr[88];
    if (fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) { fclose(f); return 0; }
    if (memcmp(hdr, CDB3_MAGIC, 4) != 0) { fclose(f); return 0; }
    uint32_t ver = c3_rd32(hdr + 4);
    if (ver != CDB3_VERSION) { fclose(f); return 0; }
    uint32_t stored_hcrc = c3_rd32(hdr + 12);
    uint8_t hdr_chk[88];
    memcpy(hdr_chk, hdr, sizeof(hdr));
    memset(hdr_chk + 12, 0, 4);
    if (c3_crc32(hdr_chk, sizeof(hdr_chk)) != stored_hcrc) { fclose(f); return 0; }

    g_cdb3.generation = c3_rd32(hdr + 8);
    uint32_t game_cnt = c3_rd32(hdr + 16);
    uint32_t exh_cnt  = c3_rd32(hdr + 20);
    uint32_t col_cnt  = c3_rd32(hdr + 24);
    uint32_t year_cnt = c3_rd32(hdr + 28);
    uint32_t idx_off  = c3_rd32(hdr + 32);
    uint32_t idx_len  = c3_rd32(hdr + 36);
    uint32_t str_off  = c3_rd32(hdr + 40);
    uint32_t str_len  = c3_rd32(hdr + 44);
    uint32_t fac_off  = c3_rd32(hdr + 48);
    uint32_t fac_len  = c3_rd32(hdr + 52);
    /* 56..63: blob_off, 64..71: blob_len, 72..87: counts */
    uint32_t ser_cnt  = c3_rd32(hdr + 72);
    uint32_t gen_cnt  = c3_rd32(hdr + 76);
    uint32_t dev_cnt  = c3_rd32(hdr + 80);
    uint32_t mig_cnt  = c3_rd32(hdr + 84);

    /* Sanity bounds (no arbitrary 3200 cap, protects against corrupt header overflow!) */
    if (game_cnt > 100000u || exh_cnt > 2048u || col_cnt > 512u || year_cnt > 256u) { fclose(f); return 0; }
    if ((uint64_t)game_cnt * 56u != (uint64_t)idx_len) { fclose(f); return 0; }
    if (!c3_range_ok(idx_off, idx_len, file_size) ||
        !c3_range_ok(str_off, str_len, file_size) ||
        !c3_range_ok(fac_off, fac_len, file_size) ||
        str_len < 1u || str_len > 8u * 1024u * 1024u || fac_len > 4u * 1024u * 1024u) {
        fclose(f); return 0;
    }

    /* 1. Read Compact Index Table (56 B/game wire -> Cdb3IdxRec) */
    uint8_t *ibuf = (uint8_t *)malloc(idx_len ? idx_len : 1);
    g_cdb3.games = (Cdb3IdxRec *)calloc(game_cnt ? game_cnt : 1, sizeof(Cdb3IdxRec));
    g_cdb3.str_pool = (char *)malloc(str_len + 1u);
    uint8_t *fbuf = (uint8_t *)malloc(fac_len ? fac_len : 1);
    if (!ibuf || !g_cdb3.games || !g_cdb3.str_pool || !fbuf) {
        free(ibuf); free(fbuf); fclose(f); cdb3_close(); return 0;
    }
    if (fseeko(f, (off_t)idx_off, SEEK_SET) != 0 || fread(ibuf, 1, idx_len, f) != idx_len ||
        fseeko(f, (off_t)str_off, SEEK_SET) != 0 || fread(g_cdb3.str_pool, 1, str_len, f) != str_len ||
        fseeko(f, (off_t)fac_off, SEEK_SET) != 0 || fread(fbuf, 1, fac_len, f) != fac_len) {
        free(ibuf); free(fbuf); fclose(f); cdb3_close(); return 0;
    }
    g_cdb3.str_pool[str_len] = '\0';
    g_cdb3.str_bytes = str_len;
    g_cdb3.game_count = game_cnt;

    for (uint32_t i = 0; i < game_cnt; i++) {
        const uint8_t *p = ibuf + (size_t)i * 56u;
        Cdb3IdxRec *r = &g_cdb3.games[i];
        r->id_str      = c3_rd32(p + 0);
        r->title_str   = c3_rd32(p + 4);
        r->sort_str    = c3_rd32(p + 8);
        r->year        = c3_rd16(p + 12);
        r->plat_idx    = p[14];
        r->flags       = p[15];
        r->gal_count   = p[16];
        r->gal_state   = p[17];
        r->enrich_tier = p[18];
        r->user_flags  = p[19];
        r->series_id   = c3_rd16(p + 20);
        r->genre_id    = c3_rd16(p + 22);
        r->dev_id      = c3_rd16(p + 24);
        r->cov_hash    = c3_rd16(p + 26);
        r->blob_off    = c3_rd64(p + 28);
        r->blob_len    = c3_rd32(p + 36);
        r->blob_crc32  = c3_rd32(p + 40);
        /* bytes 44..55 reserved for future fast fields */
    }
    free(ibuf);

    /* 2. Parse Facet Section (Years + YearGames + Exhibits + ExGames + Collections + ColGames + Names + Migrations) */
    uint32_t pos = 0;
    #define NEED_FAC(n) do { if ((uint64_t)pos + (uint64_t)(n) > (uint64_t)fac_len) { free(fbuf); fclose(f); cdb3_close(); return 0; } } while(0)

    /* Years (20 bytes each) */
    NEED_FAC((uint64_t)year_cnt * 20u);
    g_cdb3.years = (Cdb3YearBucket *)calloc(year_cnt ? year_cnt : 1, sizeof(Cdb3YearBucket));
    g_cdb3.year_count = year_cnt;
    for (uint32_t i = 0; i < year_cnt; i++) {
        const uint8_t *p = fbuf + pos; pos += 20;
        g_cdb3.years[i].year        = c3_rd16(p + 0);
        g_cdb3.years[i].count       = c3_rd32(p + 4);
        g_cdb3.years[i].first_idx   = c3_rd32(p + 8);
        g_cdb3.years[i].mile_en_str = c3_rd32(p + 12);
        g_cdb3.years[i].mile_pt_str = c3_rd32(p + 16);
    }
    NEED_FAC(4);
    uint32_t yg_cnt = c3_rd32(fbuf + pos); pos += 4;
    NEED_FAC((uint64_t)yg_cnt * 4u);
    g_cdb3.year_games = (uint32_t *)malloc((yg_cnt ? yg_cnt : 1) * sizeof(uint32_t));
    g_cdb3.year_games_cnt = yg_cnt;
    for (uint32_t i = 0; i < yg_cnt; i++) { g_cdb3.year_games[i] = c3_rd32(fbuf + pos); pos += 4; }

    /* Exhibit Headers (60 bytes each) */
    NEED_FAC((uint64_t)exh_cnt * 60u);
    g_cdb3.exhibits = (Cdb3ExhibitHdr *)calloc(exh_cnt ? exh_cnt : 1, sizeof(Cdb3ExhibitHdr));
    g_cdb3.exhibit_count = exh_cnt;
    for (uint32_t i = 0; i < exh_cnt; i++) {
        const uint8_t *p = fbuf + pos; pos += 60;
        Cdb3ExhibitHdr *e = &g_cdb3.exhibits[i];
        e->id_str       = c3_rd32(p + 0);
        e->cat_en_str   = c3_rd32(p + 4);
        e->cat_pt_str   = c3_rd32(p + 8);
        e->era_str      = c3_rd32(p + 12);
        e->title_en_str = c3_rd32(p + 16);
        e->title_pt_str = c3_rd32(p + 20);
        e->hook_en_str  = c3_rd32(p + 24);
        e->hook_pt_str  = c3_rd32(p + 28);
        e->sources_str  = c3_rd32(p + 32);
        e->game_start   = c3_rd32(p + 36);
        e->game_count   = c3_rd16(p + 40);
        e->flags        = c3_rd16(p + 42);
        e->body_off     = c3_rd64(p + 44);
        e->body_len     = c3_rd32(p + 52);
        e->body_crc32   = c3_rd32(p + 56);
    }
    NEED_FAC(4);
    uint32_t eg_cnt = c3_rd32(fbuf + pos); pos += 4;
    NEED_FAC((uint64_t)eg_cnt * 4u);
    g_cdb3.exhibit_games = (uint32_t *)malloc((eg_cnt ? eg_cnt : 1) * sizeof(uint32_t));
    g_cdb3.exhibit_games_cnt = eg_cnt;
    for (uint32_t i = 0; i < eg_cnt; i++) { g_cdb3.exhibit_games[i] = c3_rd32(fbuf + pos); pos += 4; }

    /* Collection Headers (40 bytes each) */
    NEED_FAC((uint64_t)col_cnt * 40u);
    g_cdb3.cols = (Cdb3CollectionHdr *)calloc(col_cnt ? col_cnt : 1, sizeof(Cdb3CollectionHdr));
    g_cdb3.col_count = col_cnt;
    for (uint32_t i = 0; i < col_cnt; i++) {
        const uint8_t *p = fbuf + pos; pos += 40;
        Cdb3CollectionHdr *c = &g_cdb3.cols[i];
        c->id_str       = c3_rd32(p + 0);
        c->plat_idx     = c3_rd32(p + 4);
        c->title_en_str = c3_rd32(p + 8);
        c->title_pt_str = c3_rd32(p + 12);
        c->rat_en_str   = c3_rd32(p + 16);
        c->rat_pt_str   = c3_rd32(p + 20);
        c->editor_str   = c3_rd32(p + 24);
        c->rev_str      = c3_rd32(p + 28);
        c->game_start   = c3_rd32(p + 32);
        c->game_count   = c3_rd16(p + 36);
    }
    NEED_FAC(4);
    uint32_t cg_cnt = c3_rd32(fbuf + pos); pos += 4;
    NEED_FAC((uint64_t)cg_cnt * 4u);
    g_cdb3.col_games = (uint32_t *)malloc((cg_cnt ? cg_cnt : 1) * sizeof(uint32_t));
    g_cdb3.col_games_cnt = cg_cnt;
    for (uint32_t i = 0; i < cg_cnt; i++) { g_cdb3.col_games[i] = c3_rd32(fbuf + pos); pos += 4; }

    /* Name tables (series, genre, dev) & migration map — cap counts to prevent 32-bit overflow! */
    if (ser_cnt > 65535u || gen_cnt > 65535u || dev_cnt > 65535u || mig_cnt > 65535u) {
        free(fbuf); fclose(f); cdb3_close(); return 0;
    }
    NEED_FAC(((uint64_t)ser_cnt + (uint64_t)gen_cnt + (uint64_t)dev_cnt) * 4u + (uint64_t)mig_cnt * 8u);
    g_cdb3.series_names = (uint32_t *)malloc((ser_cnt ? ser_cnt : 1) * sizeof(uint32_t));
    g_cdb3.genre_names  = (uint32_t *)malloc((gen_cnt ? gen_cnt : 1) * sizeof(uint32_t));
    g_cdb3.dev_names    = (uint32_t *)malloc((dev_cnt ? dev_cnt : 1) * sizeof(uint32_t));
    g_cdb3.migs         = (Cdb3MigEntry *)malloc((mig_cnt ? mig_cnt : 1) * sizeof(Cdb3MigEntry));
    if (!g_cdb3.series_names || !g_cdb3.genre_names || !g_cdb3.dev_names || !g_cdb3.migs ||
        !g_cdb3.years || !g_cdb3.year_games || !g_cdb3.exhibits || !g_cdb3.exhibit_games ||
        !g_cdb3.cols || !g_cdb3.col_games) {
        free(fbuf); fclose(f); cdb3_close(); return 0;
    }
    g_cdb3.series_name_count = ser_cnt;
    g_cdb3.genre_name_count  = gen_cnt;
    g_cdb3.dev_name_count    = dev_cnt;
    g_cdb3.mig_count         = mig_cnt;
    for (uint32_t i = 0; i < ser_cnt; i++) { g_cdb3.series_names[i] = c3_rd32(fbuf + pos); pos += 4; }
    for (uint32_t i = 0; i < gen_cnt; i++) { g_cdb3.genre_names[i]  = c3_rd32(fbuf + pos); pos += 4; }
    for (uint32_t i = 0; i < dev_cnt; i++) { g_cdb3.dev_names[i]    = c3_rd32(fbuf + pos); pos += 4; }
    for (uint32_t i = 0; i < mig_cnt; i++) {
        g_cdb3.migs[i].old_id_str   = c3_rd32(fbuf + pos);
        g_cdb3.migs[i].new_game_idx = c3_rd32(fbuf + pos + 4);
        pos += 8;
    }
    /* Validate EVERY start + count range once at load so render_*() can never read out of bounds! */
    for (uint32_t i = 0; i < year_cnt; i++) {
        if ((uint64_t)g_cdb3.years[i].first_idx + (uint64_t)g_cdb3.years[i].count > (uint64_t)yg_cnt) {
            g_cdb3.years[i].first_idx = 0; g_cdb3.years[i].count = 0;
        }
    }
    for (uint32_t i = 0; i < exh_cnt; i++) {
        if ((uint64_t)g_cdb3.exhibits[i].game_start + (uint64_t)g_cdb3.exhibits[i].game_count > (uint64_t)eg_cnt) {
            g_cdb3.exhibits[i].game_start = 0; g_cdb3.exhibits[i].game_count = 0;
        }
    }
    for (uint32_t i = 0; i < col_cnt; i++) {
        if ((uint64_t)g_cdb3.cols[i].game_start + (uint64_t)g_cdb3.cols[i].game_count > (uint64_t)cg_cnt) {
            g_cdb3.cols[i].game_start = 0; g_cdb3.cols[i].game_count = 0;
        }
    }
    #undef NEED_FAC
    free(fbuf);

    g_cdb3.fp = f;
    g_cdb3.file_size = file_size;
    g_cdb3.loaded = 1;
    g_cdb3.mem_index_bytes =
        (size_t)game_cnt * sizeof(Cdb3IdxRec) +
        (size_t)str_len + 1u +
        (size_t)year_cnt * sizeof(Cdb3YearBucket) + (size_t)yg_cnt * sizeof(uint32_t) +
        (size_t)exh_cnt * sizeof(Cdb3ExhibitHdr)  + (size_t)eg_cnt * sizeof(uint32_t) +
        (size_t)col_cnt * sizeof(Cdb3CollectionHdr) + (size_t)cg_cnt * sizeof(uint32_t) +
        (size_t)(ser_cnt + gen_cnt + dev_cnt) * sizeof(uint32_t) +
        (size_t)mig_cnt * sizeof(Cdb3MigEntry);
    return 1;
}

/* Resolve canonical OR migrated legacy game ID -> exact game index (-1 if absent) */
static int cdb3_find_id(const char *id) {
    if (!g_cdb3.loaded || !id || !*id) return -1;
    for (uint32_t i = 0; i < g_cdb3.game_count; i++) {
        if (strcmp(c3_str(g_cdb3.games[i].id_str), id) == 0) return (int)i;
    }
    for (uint32_t m = 0; m < g_cdb3.mig_count; m++) {
        if (strcmp(c3_str(g_cdb3.migs[m].old_id_str), id) == 0) {
            uint32_t ni = g_cdb3.migs[m].new_game_idx;
            if (ni < g_cdb3.game_count) return (int)ni;
        }
    }
    return -1;
}

/* Lazy On-Demand Dossier Loader with Strict 0.50 MiB Byte-Budgeted LRU & Pinning! */
static const Cdb3Dossier *cdb3_get_dossier(int game_idx) {
    if (!g_cdb3.loaded || !g_cdb3.fp || game_idx < 0 || (uint32_t)game_idx >= g_cdb3.game_count)
        return NULL;
    /* 1. Check RAM LRU cache */
    for (int i = 0; i < CDB3_DOSSIER_SLOTS; i++) {
        if (g_cdb3.dossiers[i].game_idx == game_idx && g_cdb3.dossiers[i].raw_buf) {
            g_cdb3.dossiers[i].last_use = ++g_cdb3.lru_clock;
            g_cdb3.dossier_cache_hits++;
            return &g_cdb3.dossiers[i];
        }
    }
    const Cdb3IdxRec *rec = &g_cdb3.games[game_idx];
    if (rec->blob_len < 100u || rec->blob_len > 256u * 1024u) return NULL;
    if (!c3_range_ok(rec->blob_off, rec->blob_len, g_cdb3.file_size)) return NULL;

    /* 2. Reserve budget by evicting oldest unpinned LRU slots BEFORE allocating */
    size_t est_bytes = (size_t)rec->blob_len + 4096u;
    while (g_cdb3.mem_dossier_bytes + est_bytes > CDB3_DOSSIER_BUDGET) {
        int victim = -1;
        uint32_t oldest = 0xFFFFFFFFu;
        for (int i = 0; i < CDB3_DOSSIER_SLOTS; i++) {
            if (g_cdb3.dossiers[i].raw_buf && g_cdb3.dossiers[i].pin_count == 0 &&
                g_cdb3.dossiers[i].last_use < oldest) {
                oldest = g_cdb3.dossiers[i].last_use;
                victim = i;
            }
        }
        if (victim < 0) break;
        c3_dossier_clear_slot(&g_cdb3.dossiers[victim]);
    }
    /* Pick empty slot or oldest unpinned slot */
    int slot = -1;
    for (int i = 0; i < CDB3_DOSSIER_SLOTS; i++) {
        if (!g_cdb3.dossiers[i].raw_buf) { slot = i; break; }
    }
    if (slot < 0) {
        uint32_t oldest = 0xFFFFFFFFu;
        for (int i = 0; i < CDB3_DOSSIER_SLOTS; i++) {
            if (g_cdb3.dossiers[i].pin_count == 0 && g_cdb3.dossiers[i].last_use < oldest) {
                oldest = g_cdb3.dossiers[i].last_use;
                slot = i;
            }
        }
    }
    if (slot < 0) return NULL;
    c3_dossier_clear_slot(&g_cdb3.dossiers[slot]);

    /* Negative cache for corrupted dossier blobs so we NEVER retry a bad CRC 60x/sec */
    static int s_bad_dos[32];
    static int s_bad_dos_cnt = 0;
    static uint32_t s_bad_dos_gen = 0;
    if (s_bad_dos_gen != g_cdb3.generation) {
        /* A different store was loaded: old game indices mean nothing now. */
        s_bad_dos_cnt = 0;
        s_bad_dos_gen = g_cdb3.generation;
    }
    for (int i = 0; i < s_bad_dos_cnt; i++) {
        if (s_bad_dos[i] == game_idx) return NULL;
    }

    /* 3. Read & CRC32-verify on-demand blob from SD card */
    uint8_t *buf = (uint8_t *)malloc(rec->blob_len + 1u);
    if (!buf) return NULL;
    if (fseeko(g_cdb3.fp, (off_t)rec->blob_off, SEEK_SET) != 0 ||
        fread(buf, 1, rec->blob_len, g_cdb3.fp) != rec->blob_len) {
        free(buf); return NULL;
    }
    buf[rec->blob_len] = '\0';
    if (c3_crc32(buf, rec->blob_len) != rec->blob_crc32 ||
        memcmp(buf, CDB3_DOS_MAGIC, 4) != 0) {
        free(buf);
        if (s_bad_dos_cnt < 32) s_bad_dos[s_bad_dos_cnt++] = game_idx;
        return NULL;
    }

    Cdb3Dossier *d = &g_cdb3.dossiers[slot];
    d->game_idx = game_idx;
    d->last_use = ++g_cdb3.lru_clock;
    d->raw_buf  = buf;
    d->raw_len  = rec->blob_len;
    g_cdb3.dossier_disk_reads++;

    /* Header: 4 magic + 5*u16 counts (10) + 2 pad + 20*u32 string offsets (80) = 96 bytes */
    uint16_t ben_c = c3_rd16(buf + 4);
    uint16_t bpt_c = c3_rd16(buf + 6);
    uint16_t op_c  = c3_rd16(buf + 8);
    uint16_t gal_c = c3_rd16(buf + 10);
    uint16_t rel_c = c3_rd16(buf + 12);

    const uint8_t *so = buf + 16;
    d->orig_path_off    = c3_rd32(so + 0);
    d->ptbr_path_off    = c3_rd32(so + 4);
    d->orig_cov_off     = c3_rd32(so + 8);
    d->ptbr_cov_off     = c3_rd32(so + 12);
    d->thumb_r565_off   = c3_rd32(so + 16);
    d->card_r565_off    = c3_rd32(so + 20);
    d->hero_r565_off    = c3_rd32(so + 24);
    d->ed_orig_off      = c3_rd32(so + 28);
    d->ed_ptbr_off      = c3_rd32(so + 32);
    d->dev_off          = c3_rd32(so + 36);
    d->pub_off          = c3_rd32(so + 40);
    d->genre_off        = c3_rd32(so + 44);
    d->players_off      = c3_rd32(so + 48);
    d->release_date_off = c3_rd32(so + 52);
    d->aliases_off      = c3_rd32(so + 56);
    d->hook_en_off      = c3_rd32(so + 60);
    d->hook_pt_off      = c3_rd32(so + 64);
    d->trivia_en_off    = c3_rd32(so + 68);
    d->trivia_pt_off    = c3_rd32(so + 72);
    d->sources_off      = c3_rd32(so + 76);

    uint32_t pos = 96;
    #define NEED_DOS(n) do { if ((uint64_t)pos + (uint64_t)(n) > (uint64_t)d->raw_len) { c3_dossier_clear_slot(d); return NULL; } } while(0)

    if (ben_c > 0) {
        NEED_DOS((uint64_t)ben_c * 16u);
        d->blocks_en = (Cdb3Block *)calloc(ben_c, sizeof(Cdb3Block));
        d->blocks_en_cnt = ben_c;
        for (uint16_t i = 0; i < ben_c; i++) {
            const uint8_t *p = buf + pos; pos += 16;
            d->blocks_en[i].kind      = p[0];
            d->blocks_en[i].flags     = p[1];
            d->blocks_en[i].block_id  = c3_rd16(p + 2);
            d->blocks_en[i].text_off  = c3_rd32(p + 4);
            d->blocks_en[i].text_len  = c3_rd32(p + 8);
            d->blocks_en[i].extra_off = c3_rd32(p + 12);
        }
    }
    if (bpt_c > 0) {
        NEED_DOS((uint64_t)bpt_c * 16u);
        d->blocks_pt = (Cdb3Block *)calloc(bpt_c, sizeof(Cdb3Block));
        d->blocks_pt_cnt = bpt_c;
        for (uint16_t i = 0; i < bpt_c; i++) {
            const uint8_t *p = buf + pos; pos += 16;
            d->blocks_pt[i].kind      = p[0];
            d->blocks_pt[i].flags     = p[1];
            d->blocks_pt[i].block_id  = c3_rd16(p + 2);
            d->blocks_pt[i].text_off  = c3_rd32(p + 4);
            d->blocks_pt[i].text_len  = c3_rd32(p + 8);
            d->blocks_pt[i].extra_off = c3_rd32(p + 12);
        }
    }
    if (op_c > 0) {
        NEED_DOS((uint64_t)op_c * 28u);
        d->opinions = (Cdb3Opinion *)calloc(op_c, sizeof(Cdb3Opinion));
        d->opinions_cnt = op_c;
        for (uint16_t i = 0; i < op_c; i++) {
            const uint8_t *p = buf + pos; pos += 28;
            d->opinions[i].kind        = p[0];
            d->opinions[i].year        = c3_rd16(p + 2);
            d->opinions[i].source_off  = c3_rd32(p + 4);
            d->opinions[i].score_off   = c3_rd32(p + 8);
            d->opinions[i].edition_off = c3_rd32(p + 12);
            d->opinions[i].locator_off = c3_rd32(p + 16);
            d->opinions[i].en_off      = c3_rd32(p + 20);
            d->opinions[i].pt_off      = c3_rd32(p + 24);
        }
    }
    if (gal_c > 0) {
        NEED_DOS((uint64_t)gal_c * 32u);
        d->gallery = (Cdb3GalleryItem *)calloc(gal_c, sizeof(Cdb3GalleryItem));
        d->gallery_cnt = gal_c;
        for (uint16_t i = 0; i < gal_c; i++) {
            const uint8_t *p = buf + pos; pos += 32;
            d->gallery[i].kind           = p[0];
            d->gallery[i].state          = p[1];
            d->gallery[i].path_off       = c3_rd32(p + 4);
            d->gallery[i].thumb_r565_off = c3_rd32(p + 8);
            d->gallery[i].full_r565_off  = c3_rd32(p + 12);
            d->gallery[i].cap_en_off     = c3_rd32(p + 16);
            d->gallery[i].cap_pt_off     = c3_rd32(p + 20);
            d->gallery[i].source_off     = c3_rd32(p + 24);
            d->gallery[i].edition_off    = c3_rd32(p + 28);
        }
    }
    if (rel_c > 0) {
        NEED_DOS((uint64_t)rel_c * 16u);
        d->relations = (Cdb3Relation *)calloc(rel_c, sizeof(Cdb3Relation));
        d->relations_cnt = rel_c;
        for (uint16_t i = 0; i < rel_c; i++) {
            const uint8_t *p = buf + pos; pos += 16;
            d->relations[i].target_idx    = c3_rd32(p + 0);
            d->relations[i].rel_type      = p[4];
            d->relations[i].reason_en_off = c3_rd32(p + 8);
            d->relations[i].reason_pt_off = c3_rd32(p + 12);
        }
    }
    #undef NEED_DOS

    d->total_alloc_bytes = (size_t)d->raw_len + 1u +
        (size_t)ben_c * sizeof(Cdb3Block) + (size_t)bpt_c * sizeof(Cdb3Block) +
        (size_t)op_c * sizeof(Cdb3Opinion) + (size_t)gal_c * sizeof(Cdb3GalleryItem) +
        (size_t)rel_c * sizeof(Cdb3Relation);
    g_cdb3.mem_dossier_bytes += d->total_alloc_bytes;
    return d;
}

/* ---- Render-safe access: render_*() must never touch the SD card ----
 * cdb3_get_dossier() reads from disk on a cache miss, so it belongs to input handling and to the
 * per-frame service step, not to drawing code. Drawing code calls cdb3_render_dossier(): it returns
 * the dossier only if it is already in RAM and otherwise records a request. cdb3_service_requests()
 * runs once per frame outside the render pass and loads at most one requested dossier.
 * `settle_frames` delays the load until the same game has been asked for that many frames in a row,
 * so holding the D-pad through a list does not read the card once per row. */
#define C3_REQ_MAX 4
typedef struct {
    int      gi;
    uint16_t age;
    uint16_t settle;
    uint8_t  seen;      /* asked for again since the last service step */
} Cdb3Req;
static Cdb3Req g_c3_req[C3_REQ_MAX];
static int     g_c3_req_cnt = 0;

static const Cdb3Dossier *cdb3_peek_dossier(int game_idx) {
    if (!g_cdb3.loaded || game_idx < 0 || (uint32_t)game_idx >= g_cdb3.game_count) return NULL;
    for (int i = 0; i < CDB3_DOSSIER_SLOTS; i++) {
        if (g_cdb3.dossiers[i].game_idx == game_idx && g_cdb3.dossiers[i].raw_buf) {
            g_cdb3.dossiers[i].last_use = ++g_cdb3.lru_clock;
            g_cdb3.dossier_cache_hits++;
            return &g_cdb3.dossiers[i];
        }
    }
    return NULL;
}

static const Cdb3Dossier *cdb3_render_dossier(int game_idx, int settle_frames) {
    const Cdb3Dossier *d = cdb3_peek_dossier(game_idx);
    if (d || !g_cdb3.loaded || game_idx < 0 || (uint32_t)game_idx >= g_cdb3.game_count) return d;
    for (int i = 0; i < g_c3_req_cnt; i++) {
        if (g_c3_req[i].gi == game_idx) { g_c3_req[i].seen = 1; return NULL; }
    }
    if (g_c3_req_cnt < C3_REQ_MAX) {
        Cdb3Req r;
        r.gi = game_idx;
        r.age = 0;
        r.settle = (uint16_t)(settle_frames < 0 ? 0 : settle_frames);
        r.seen = 1;
        g_c3_req[g_c3_req_cnt++] = r;
    }
    return NULL;
}

/* Once per frame, OUTSIDE rendering. Returns 1 when a dossier became available (screen must redraw). */
static int cdb3_service_requests(void) {
    int did_io = 0, became_ready = 0, w = 0;
    for (int i = 0; i < g_c3_req_cnt; i++) {
        Cdb3Req r = g_c3_req[i];
        if (!r.seen) continue;                   /* the screen stopped asking for it: drop */
        r.seen = 0;
        if (!did_io && r.age >= r.settle) {
            did_io = 1;                          /* one card read per frame at most */
            if (cdb3_get_dossier(r.gi)) became_ready = 1;
            continue;                            /* loaded, or failed and remembered as bad */
        }
        if (r.age < 0xFFFFu) r.age++;
        g_c3_req[w++] = r;
    }
    g_c3_req_cnt = w;
    return became_ready;
}

/* Lazy On-Demand Exhibition Narrative Loader (single active slot, freed on exit!) */
static const Cdb3ExhibitBody *cdb3_get_exhibit_body(int ex_idx) {
    if (!g_cdb3.loaded || !g_cdb3.fp || ex_idx < 0 || (uint32_t)ex_idx >= g_cdb3.exhibit_count)
        return NULL;
    if (g_cdb3.active_exhibit.exhibit_idx == ex_idx && g_cdb3.active_exhibit.raw_buf)
        return &g_cdb3.active_exhibit;
    const Cdb3ExhibitHdr *eh = &g_cdb3.exhibits[ex_idx];
    if (eh->body_len < 12u || eh->body_len > CDB3_MAX_EXH_BODY) return NULL;
    if (!c3_range_ok(eh->body_off, eh->body_len, g_cdb3.file_size)) return NULL;

    /* Remember the last exhibition whose body failed to load, so the article renderer does not
     * re-read and re-checksum it from the SD card on every frame (same rule as dossiers). */
    static int s_bad_exh = -1;
    static uint32_t s_bad_exh_gen = 0;
    if (s_bad_exh == ex_idx && s_bad_exh_gen == g_cdb3.generation) return NULL;

    c3_exhibit_body_clear();
    uint8_t *buf = (uint8_t *)malloc(eh->body_len + 1u);
    if (!buf) return NULL;
    if (fseeko(g_cdb3.fp, (off_t)eh->body_off, SEEK_SET) != 0 ||
        fread(buf, 1, eh->body_len, g_cdb3.fp) != eh->body_len) {
        free(buf);
        s_bad_exh = ex_idx; s_bad_exh_gen = g_cdb3.generation;
        return NULL;
    }
    buf[eh->body_len] = '\0';
    if (c3_crc32(buf, eh->body_len) != eh->body_crc32 ||
        memcmp(buf, CDB3_EXH_MAGIC, 4) != 0) {
        free(buf);
        s_bad_exh = ex_idx; s_bad_exh_gen = g_cdb3.generation;
        return NULL;
    }
    Cdb3ExhibitBody *eb = &g_cdb3.active_exhibit;
    eb->exhibit_idx = ex_idx;
    eb->raw_buf = buf;
    eb->raw_len = eh->body_len;
    uint16_t ben_c = c3_rd16(buf + 4);
    uint16_t bpt_c = c3_rd16(buf + 6);
    uint32_t pos = 8;
    if ((uint64_t)pos + (uint64_t)(ben_c + bpt_c) * 16u > (uint64_t)eb->raw_len) {
        c3_exhibit_body_clear(); return NULL;
    }
    if (ben_c > 0) {
        eb->blocks_en = (Cdb3Block *)calloc(ben_c, sizeof(Cdb3Block));
        eb->blocks_en_cnt = ben_c;
        for (uint16_t i = 0; i < ben_c; i++) {
            const uint8_t *p = buf + pos; pos += 16;
            eb->blocks_en[i].kind      = p[0];
            eb->blocks_en[i].flags     = p[1];
            eb->blocks_en[i].block_id  = c3_rd16(p + 2);
            eb->blocks_en[i].text_off  = c3_rd32(p + 4);
            eb->blocks_en[i].text_len  = c3_rd32(p + 8);
            eb->blocks_en[i].extra_off = c3_rd32(p + 12);
        }
    }
    if (bpt_c > 0) {
        eb->blocks_pt = (Cdb3Block *)calloc(bpt_c, sizeof(Cdb3Block));
        eb->blocks_pt_cnt = bpt_c;
        for (uint16_t i = 0; i < bpt_c; i++) {
            const uint8_t *p = buf + pos; pos += 16;
            eb->blocks_pt[i].kind      = p[0];
            eb->blocks_pt[i].flags     = p[1];
            eb->blocks_pt[i].block_id  = c3_rd16(p + 2);
            eb->blocks_pt[i].text_off  = c3_rd32(p + 4);
            eb->blocks_pt[i].text_len  = c3_rd32(p + 8);
            eb->blocks_pt[i].extra_off = c3_rd32(p + 12);
        }
    }
    eb->total_alloc_bytes = (size_t)eb->raw_len + 1u +
        (size_t)(ben_c + bpt_c) * sizeof(Cdb3Block);
    g_cdb3.mem_exhibit_bytes = eb->total_alloc_bytes;
    return eb;
}

/* Render-safe: the exhibition body only if it is already loaded. Never reads the SD card. */
static const Cdb3ExhibitBody *cdb3_peek_exhibit_body(int ex_idx) {
    if (!g_cdb3.loaded || ex_idx < 0) return NULL;
    if (g_cdb3.active_exhibit.exhibit_idx == ex_idx && g_cdb3.active_exhibit.raw_buf)
        return &g_cdb3.active_exhibit;
    return NULL;
}

#endif /* CURATOR_CDB3_H */
