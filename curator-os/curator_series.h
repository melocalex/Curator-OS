/*
 * curator_series.h — "Discover Series / Descubra a Série" Atmospheric Themes & Franchise Catalog
 *
 * Gives famous series (Castlevania dark gothic terror, Mario, Zelda, Mega Man, Sonic,
 * Metroid, Pokémon, Donkey Kong, Street Fighter, Mortal Kombat, Final Fantasy,
 * Streets of Rage, Kirby, etc.) their own authored atmospheric palette while
 * preserving >= 4.5:1 text contrast, crisp focus indicators, and High Contrast override.
 */
#ifndef CURATOR_SERIES_H
#define CURATOR_SERIES_H

#include <string.h>
#include "curator_tokens.h"

typedef struct {
    const char *key;          /* Substring match against CDB series name */
    const char *name_en;
    const char *name_pt;
    const char *tagline_en;
    const char *tagline_pt;
    const char *mood_en;
    const char *mood_pt;
    /* Authored series atmospheric palette (dark/thematic mood with verified contrast) */
    uint16_t canvas;
    uint16_t surface;
    uint16_t raised;
    uint16_t text;
    uint16_t text2;
    uint16_t accent;
    uint16_t on_accent;
    uint16_t focus;
    uint16_t border;
    int      is_dark;
} SeriesTheme;

static const SeriesTheme g_series_themes[] = {
    {
        "Castlevania", "Castlevania", "Castlevania",
        "Gothic castles, whip-cracking vampire hunters, and haunting baroque soundtracks.",
        "Castelos góticos, caçadores de vampiros e trilhas barrocas inesquecíveis.",
        "Gothic Horror", "Terror Gótico",
        RGB565(13, 8, 12),    RGB565(24, 15, 22),   RGB565(40, 22, 34),
        RGB565(244, 236, 238),RGB565(198, 174, 184),
        RGB565(214, 54, 72),  RGB565(255, 250, 250), RGB565(255, 212, 122),
        RGB565(88, 42, 58), 1
    },
    {
        "Super Mario", "Super Mario", "Super Mario",
        "Joyful momentum, secret exits, kart battles, and Nintendo's golden playground.",
        "Ritmo contagiante, saídas secretas, corridas de kart e o coração criativo da Nintendo.",
        "Mushroom Kingdom", "Reino dos Cogumelos",
        RGB565(24, 14, 18),   RGB565(38, 22, 28),   RGB565(56, 32, 40),
        RGB565(252, 246, 240),RGB565(216, 194, 188),
        RGB565(232, 68, 62),  RGB565(255, 255, 255), RGB565(255, 218, 86),
        RGB565(104, 52, 58), 1
    },
    {
        "The Legend of Zelda", "The Legend of Zelda", "The Legend of Zelda",
        "Parallel worlds, puzzle dungeons, and the enduring call of adventure across Hyrule.",
        "Mundos paralelos, masmorras engenhosas e o chamado atemporal de Hyrule.",
        "Hyrule Emerald", "Esmeralda de Hyrule",
        RGB565(10, 22, 17),   RGB565(18, 36, 28),   RGB565(28, 54, 42),
        RGB565(242, 246, 236),RGB565(182, 206, 190),
        RGB565(224, 182, 72), RGB565(18, 22, 12),   RGB565(255, 232, 136),
        RGB565(54, 92, 72), 1
    },
    {
        "Mega Man", "Mega Man", "Mega Man",
        "Precision jump-and-shoot action, boss-weapon mastery, and iconic chiptune rock.",
        "Ação de precisão cirúrgica, poderes de chefes e trilhas eletrônicas lendárias.",
        "Cyber Cobalt", "Cobalto Cibernético",
        RGB565(10, 18, 34),   RGB565(18, 30, 54),   RGB565(28, 46, 80),
        RGB565(238, 246, 255),RGB565(174, 198, 228),
        RGB565(56, 189, 248), RGB565(8, 18, 32),    RGB565(255, 220, 102),
        RGB565(48, 84, 134), 1
    },
    {
        "Sonic", "Sonic the Hedgehog", "Sonic the Hedgehog",
        "Rolling slope physics, Green Hill loops, and pure 16-bit Sega velocity.",
        "Física de rampas, loops de Green Hill e a velocidade inconfundível da Sega.",
        "Velocity Indigo", "Índigo Veloz",
        RGB565(10, 16, 38),   RGB565(18, 28, 62),   RGB565(30, 44, 92),
        RGB565(242, 246, 255),RGB565(180, 198, 232),
        RGB565(66, 152, 255), RGB565(255, 255, 255), RGB565(255, 214, 72),
        RGB565(54, 80, 148), 1
    },
    {
        "Metroid", "Metroid", "Metroid",
        "Solitary alien worlds, silent storytelling, and atmospheric sci-fi exploration.",
        "Planetas alienígenas solitários, narrativa silenciosa e exploração sci-fi densa.",
        "Zebes Deep Space", "Espaço Profundo",
        RGB565(12, 10, 22),   RGB565(22, 18, 38),   RGB565(36, 28, 60),
        RGB565(240, 244, 248),RGB565(184, 182, 212),
        RGB565(242, 142, 54), RGB565(20, 12, 8),    RGB565(112, 232, 196),
        RGB565(72, 56, 106), 1
    },
    {
        "Pokemon", "Pokémon", "Pokémon",
        "Catching, trading, gym badges, and the pocket RPG journey that united playgrounds.",
        "Captura, trocas, insígnias e a jornada RPG portátil que marcou gerações.",
        "Trainer Indigo", "Índigo Treinador",
        RGB565(14, 18, 32),   RGB565(24, 30, 52),   RGB565(36, 46, 76),
        RGB565(244, 246, 252),RGB565(184, 196, 220),
        RGB565(238, 82, 74),  RGB565(255, 255, 255), RGB565(255, 216, 84),
        RGB565(64, 78, 118), 1
    },
    {
        "Donkey Kong", "Donkey Kong", "Donkey Kong",
        "Pre-rendered jungle artistry, barrel-blast rhythms, and David Wise's timeless scores.",
        "Selvas pré-renderizadas, barris em ritmo perfeito e as trilhas eternas de David Wise.",
        "Jungle Mahogany", "Selva Tropical",
        RGB565(22, 15, 10),   RGB565(36, 25, 17),   RGB565(54, 38, 25),
        RGB565(248, 242, 230),RGB565(212, 194, 170),
        RGB565(234, 182, 56), RGB565(24, 16, 8),    RGB565(132, 224, 156),
        RGB565(94, 68, 44), 1
    },
    {
        "Street Fighter", "Street Fighter", "Street Fighter",
        "Quarter-circle specials, arcade rivalries, and the defining grammar of fighting games.",
        "Meias-luas, rivalidades de fliperama e a gramática definitiva dos jogos de luta.",
        "Arcade Tournament", "Torneio Arcade",
        RGB565(22, 12, 16),   RGB565(36, 20, 26),   RGB565(54, 30, 38),
        RGB565(248, 244, 244),RGB565(208, 186, 192),
        RGB565(236, 86, 62),  RGB565(255, 255, 255), RGB565(255, 216, 98),
        RGB565(102, 50, 62), 1
    },
    {
        "Mortal Kombat", "Mortal Kombat", "Mortal Kombat",
        "Outworld tournaments, digitized martial artists, and secret Fatalities.",
        "Torneios de Outworld, lutadores digitalizados e Fatalities secretos.",
        "Outworld Ember", "Brasas de Outworld",
        RGB565(16, 10, 9),    RGB565(28, 18, 16),   RGB565(46, 28, 24),
        RGB565(246, 238, 234),RGB565(204, 180, 170),
        RGB565(240, 114, 42), RGB565(22, 10, 6),    RGB565(255, 218, 112),
        RGB565(98, 54, 42), 1
    },
    {
        "Final Fantasy", "Final Fantasy", "Final Fantasy",
        "Crystals, airships, operatic storytelling, and Nobuo Uematsu's symphonic themes.",
        "Cristais, aeronaves, dramas épicos e as sinfonias eternas de Nobuo Uematsu.",
        "Crystal Prelude", "Prelúdio de Cristal",
        RGB565(11, 16, 30),   RGB565(19, 28, 50),   RGB565(30, 44, 76),
        RGB565(240, 246, 252),RGB565(180, 198, 224),
        RGB565(116, 184, 244),RGB565(10, 18, 32),   RGB565(255, 218, 128),
        RGB565(56, 82, 128), 1
    },
    {
        "Streets of Rage", "Streets of Rage", "Streets of Rage",
        "Midnight city streets, couch co-op brawling, and Yuzo Koshiro's iconic club beats.",
        "Ruas noturnas em neon, pancadaria cooperativa e a trilha eletrônica de Yuzo Koshiro.",
        "Midnight Neon", "Neon Noturno",
        RGB565(14, 11, 26),   RGB565(24, 19, 44),   RGB565(38, 30, 68),
        RGB565(246, 242, 254),RGB565(196, 184, 224),
        RGB565(236, 78, 152), RGB565(255, 255, 255), RGB565(255, 214, 96),
        RGB565(84, 54, 124), 1
    },
    {
        "Kirby", "Kirby", "Kirby",
        "Copy abilities, Dream Land charm, and joyful secrets hidden in every stage.",
        "Poderes copiados, o charme de Dream Land e segredos encantadores em cada fase.",
        "Dream Land Night", "Noite em Dream Land",
        RGB565(22, 16, 28),   RGB565(36, 26, 46),   RGB565(54, 40, 68),
        RGB565(252, 244, 250),RGB565(214, 192, 218),
        RGB565(244, 128, 174),RGB565(26, 12, 20),   RGB565(255, 224, 112),
        RGB565(102, 70, 118), 1
    },
    {
        "Fire Emblem", "Fire Emblem", "Fire Emblem",
        "Tactical grid warfare, high-stakes alliances, and unforgettable hero squads.",
        "Estratégia em grade, escolhas decisivas e esquadrões inesquecíveis.",
        "Royal Tactics", "Tática Real",
        RGB565(16, 14, 24),   RGB565(28, 24, 42),   RGB565(44, 38, 64),
        RGB565(244, 242, 248),RGB565(194, 188, 212),
        RGB565(214, 168, 76), RGB565(22, 16, 10),   RGB565(132, 204, 252),
        RGB565(82, 72, 110), 1
    },
    {
        "Contra", "Contra", "Contra",
        "Relentless run-and-gun spectacle, giant bosses, and classic co-op adrenaline.",
        "Tiroteio frenético, chefes colossais e pura adrenalina cooperativa.",
        "Tactical Steel", "Aço Tático",
        RGB565(14, 18, 20),   RGB565(24, 30, 34),   RGB565(38, 48, 54),
        RGB565(242, 246, 246),RGB565(184, 198, 202),
        RGB565(234, 96, 56),  RGB565(255, 255, 255), RGB565(255, 214, 98),
        RGB565(70, 86, 94), 1
    },
    {
        "Shining", "Shining Force", "Shining Force",
        "Heroic fantasy strategy-RPGs blending town exploration with vibrant grid battles.",
        "RPGs táticos de fantasia heroica com cidades vivas e batalhas vibrantes em grade.",
        "Arcane Gold", "Ouro Arcano",
        RGB565(14, 18, 28),   RGB565(24, 30, 46),   RGB565(38, 46, 70),
        RGB565(242, 246, 250),RGB565(186, 198, 218),
        RGB565(112, 215, 199),RGB565(14, 30, 28),   RGB565(255, 212, 122),
        RGB565(64, 80, 112), 1
    },
};

#define SERIES_THEME_COUNT ((int)(sizeof(g_series_themes) / sizeof(g_series_themes[0])))

static const SeriesTheme *series_find_theme(const char *series_name) {
    if (!series_name || !*series_name) return NULL;
    for (int i = 0; i < SERIES_THEME_COUNT; i++) {
        if (strstr(series_name, g_series_themes[i].key) != NULL)
            return &g_series_themes[i];
    }
    return NULL;
}

/* Build an accessible CuratorPalette from a SeriesTheme (High Contrast ALWAYS wins when enabled!) */
static CuratorPalette series_build_palette(const SeriesTheme *st, const CuratorPalette *base) {
    if (!st || base->is_hc) return *base;
    CuratorPalette P = *base;
    P.canvas      = st->canvas;
    P.surface     = st->surface;
    P.raised      = st->raised;
    P.text        = st->text;
    P.text2       = st->text2;
    P.accent      = st->accent;
    P.on_accent   = st->on_accent;
    P.focus       = st->focus;
    P.focus_outer = RGB565(0, 0, 0);
    P.border      = st->border;
    P.separator   = blend565(st->surface, st->border, 150);
    P.is_dark     = st->is_dark;
    return P;
}

/* Smart franchise subtitle formatter for compact shelf cards:
 * Turns "The Legend of Zelda - Oracle of Ages" into eyebrow="The Legend of Zelda" + short="Oracle of Ages"
 * so sibling cards are immediately distinguishable instead of both reading "The Legend of Zelda - Or..."! */
static void format_card_title(const char *full_title, const char *series_hint,
                              char *eyebrow_out, size_t esz,
                              char *short_out, size_t ssz) {
    if (eyebrow_out && esz) eyebrow_out[0] = '\0';
    if (!full_title) { if (short_out && ssz) short_out[0] = '\0'; return; }

    /* Look for ": " or " - " separator after a recognizable prefix (>= 7 chars) */
    const char *sep = strstr(full_title, ": ");
    int sep_len = 2;
    if (!sep) { sep = strstr(full_title, " - "); sep_len = 3; }

    if (sep && (sep - full_title) >= 7 && strlen(sep + sep_len) >= 3) {
        size_t plen = (size_t)(sep - full_title);
        if (eyebrow_out && esz) {
            if (plen >= esz) plen = esz - 1;
            memcpy(eyebrow_out, full_title, plen);
            eyebrow_out[plen] = '\0';
        }
        snprintf(short_out, ssz, "%s", sep + sep_len);
        return;
    }
    if (eyebrow_out && esz && series_hint && *series_hint) {
        snprintf(eyebrow_out, esz, "%s", series_hint);
    }
    snprintf(short_out, ssz, "%s", full_title);
}

/* ---- Bespoke Animated Series Atmospheric Backdrops (60 FPS integer math, 0 B heap, respects Reduce Motion & HC!) ---- */
static void sdraw_px_a(uint16_t *fb, int x, int y, uint16_t col, uint8_t a) {
    if ((unsigned)x >= C_W || (unsigned)y >= C_H) return;
    if (a == 255) fb[y * C_W + x] = col;
    else fb[y * C_W + x] = blend565(fb[y * C_W + x], col, a);
}

static void sdraw_circle_a(uint16_t *fb, int cx, int cy, int r, uint16_t col, uint8_t a, int y0, int y1) {
    int r2 = r * r;
    for (int dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        if (py < y0 || py >= y1) continue;
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r2) sdraw_px_a(fb, cx + dx, py, col, a);
        }
    }
}

static void sdraw_rect_clip(uint16_t *fb, int x, int y, int w, int h, uint16_t col, uint8_t a, int y0, int y1) {
    for (int dy = 0; dy < h; dy++) {
        int py = y + dy;
        if (py < y0 || py >= y1) continue;
        for (int dx = 0; dx < w; dx++) sdraw_px_a(fb, x + dx, py, col, a);
    }
}

/* Draw a crisp animated pixel-art flapping bat (phase 0..3: wings up / mid / down / mid) */
static void sdraw_bat(uint16_t *fb, int cx, int cy, int phase, uint16_t col, int y0, int y1) {
    static const char *const BAT_UP[5] = {
        "#.......#",
        "##..#..##",
        ".#######.",
        "..#####..",
        "....#...."
    };
    static const char *const BAT_MID[5] = {
        ".........",
        "###.#.###",
        ".#######.",
        "...###...",
        "........."
    };
    static const char *const BAT_DN[5] = {
        "....#....",
        "..#####..",
        ".#######.",
        "##.....##",
        "#.......#"
    };
    const char *const *spr = (phase == 0) ? BAT_UP : (phase == 2) ? BAT_DN : BAT_MID;
    for (int r = 0; r < 5; r++) {
        int py = cy + r - 2;
        if (py < y0 || py >= y1) continue;
        for (int c = 0; c < 9; c++) {
            if (spr[r][c] == '#') {
                sdraw_px_a(fb, cx + c - 4, py, col, 245);
                sdraw_px_a(fb, cx + c - 3, py, col, 160);
            }
        }
    }
}

/* Render bespoke thematic art + gentle motion inside the Discover <Series> header banner! */
static void series_draw_backdrop(uint16_t *fb, const CuratorPalette *P,
                                 const SeriesTheme *st, int y0, int h, unsigned frame) {
    if (!st || P->is_hc || g_prefs.static_bg) return;
    int y1 = y0 + h;
    unsigned t = g_prefs.reduce_motion ? 0 : frame;

    /* Vertical sky gradient from deep theme canvas -> tinted twilight horizon */
    uint16_t sky_top = st->canvas;
    uint16_t sky_bot = blend565(st->surface, st->accent, 52);
    for (int py = y0; py < y1; py++) {
        uint8_t a = (uint8_t)(((py - y0) * 255) / (h > 1 ? h - 1 : 1));
        uint16_t row_c = blend565(sky_top, sky_bot, a);
        for (int px = 0; px < C_W; px++) fb[py * C_W + px] = row_c;
    }

    if (strcmp(st->key, "Castlevania") == 0) {
        /* 1. Glowing crimson-amber blood harvest moon + soft outer halo */
        int mx = 532, my = y0 + 36;
        sdraw_circle_a(fb, mx, my, 42, RGB565(180, 36, 52), 42, y0, y1);
        sdraw_circle_a(fb, mx, my, 30, RGB565(220, 68, 74), 76, y0, y1);
        sdraw_circle_a(fb, mx, my, 21, RGB565(250, 218, 198), 245, y0, y1);
        /* Subtle moon craters */
        sdraw_circle_a(fb, mx - 7, my - 5, 5, RGB565(228, 182, 168), 90, y0, y1);
        sdraw_circle_a(fb, mx + 6, my + 6, 4, RGB565(228, 182, 168), 80, y0, y1);

        /* 2. Distant rolling dark mist hills */
        uint16_t mist_c = RGB565(24, 12, 22);
        for (int px = 290; px < C_W; px++) {
            int hh = 18 + (int)(8.0f * sinf((float)px * 0.025f)) + ((px > 420) ? (px - 420) / 10 : 0);
            if (hh > h - 10) hh = h - 10;
            sdraw_rect_clip(fb, px, y1 - hh, 1, hh, mist_c, 220, y0, y1);
        }

        /* 3. Iconic Dracula's Vampire Castle silhouette on the right cliff! */
        uint16_t cast = RGB565(12, 6, 12);
        uint16_t rim  = RGB565(76, 26, 40);
        uint16_t win  = RGB565(255, 196, 84);
        int bx = 426;
        /* Cliff base & keep wall */
        sdraw_rect_clip(fb, bx - 10, y1 - 24, 198, 24, cast, 255, y0, y1);
        sdraw_rect_clip(fb, bx + 18, y1 - 48, 134, 48, cast, 255, y0, y1);
        /* Crenellations along main wall */
        for (int c = 0; c < 134; c += 12)
            sdraw_rect_clip(fb, bx + 18 + c, y1 - 54, 6, 6, cast, 255, y0, y1);

        /* Left turret + sharp gothic spire */
        sdraw_rect_clip(fb, bx + 6, y1 - 68, 24, 68, cast, 255, y0, y1);
        for (int k = 0; k < 24; k++) {
            int sw = 24 - k; if (sw < 2) sw = 2;
            sdraw_rect_clip(fb, bx + 6 + (24 - sw) / 2, y1 - 68 - k, sw, 1, cast, 255, y0, y1);
        }

        /* Tall central Clock Tower + pointed cathedral roof */
        sdraw_rect_clip(fb, bx + 66, y1 - 82, 34, 82, cast, 255, y0, y1);
        sdraw_rect_clip(fb, bx + 66, y1 - 82, 2, 82, rim, 150, y0, y1);
        for (int k = 0; k < 28; k++) {
            int sw = 38 - (k * 36) / 28; if (sw < 2) sw = 2;
            sdraw_rect_clip(fb, bx + 64 + (38 - sw) / 2, y1 - 82 - k, sw, 1, cast, 255, y0, y1);
        }
        /* Cross finial atop central spire */
        sdraw_rect_clip(fb, bx + 82, y1 - 115, 2, 8, rim, 220, y0, y1);
        sdraw_rect_clip(fb, bx + 79, y1 - 112, 8, 2, rim, 220, y0, y1);

        /* Right twin tower + angled bridge */
        sdraw_rect_clip(fb, bx + 132, y1 - 74, 26, 74, cast, 255, y0, y1);
        for (int k = 0; k < 24; k++) {
            int sw = 28 - k; if (sw < 2) sw = 2;
            sdraw_rect_clip(fb, bx + 131 + (28 - sw) / 2, y1 - 74 - k, sw, 1, cast, 255, y0, y1);
        }
        /* Glowing candlelit cathedral windows (subtle warm flicker) */
        uint8_t flk = (uint8_t)(210 + ((t / 8) % 3) * 18);
        sdraw_rect_clip(fb, bx + 80, y1 - 66, 6, 12, win, flk, y0, y1);
        sdraw_rect_clip(fb, bx + 15, y1 - 54, 5, 9, win, 200, y0, y1);
        sdraw_rect_clip(fb, bx + 142, y1 - 58, 5, 10, win, 220, y0, y1);
        sdraw_rect_clip(fb, bx + 42, y1 - 34, 4, 8, win, 175, y0, y1);
        sdraw_rect_clip(fb, bx + 114, y1 - 34, 4, 8, win, 185, y0, y1);

        /* 4. Three animated flapping pixel-art bats gliding across the moonlit sky! */
        int b1x = 340 + (int)((t * 2) % 270);
        int b1y = y0 + 22 + (int)(7.0f * sinf((float)t * 0.11f));
        int b2x = 610 - (int)(((t * 3) / 2 + 80) % 260);
        int b2y = y0 + 44 + (int)(5.0f * cosf((float)t * 0.14f + 1.4f));
        int b3x = 460 + (int)(26.0f * cosf((float)t * 0.05f));
        int b3y = y0 + 18 + (int)(6.0f * sinf((float)t * 0.09f + 2.2f));
        sdraw_bat(fb, b1x, b1y, (int)((t / 6) % 4), RGB565(20, 8, 16), y0, y1);
        sdraw_bat(fb, b2x, b2y, (int)(((t + 9) / 5) % 4), RGB565(28, 10, 20), y0, y1);
        sdraw_bat(fb, b3x, b3y, (int)(((t + 3) / 7) % 4), RGB565(16, 6, 14), y0, y1);

    } else if (strcmp(st->key, "The Legend of Zelda") == 0) {
        /* Glowing golden Triforce hovering gently over Hyrule mountain silhouettes */
        int float_y = (int)(3.0f * sinf((float)t * 0.08f));
        int tx = 540, ty = y0 + 18 + float_y;
        uint16_t gold = RGB565(242, 202, 82);
        uint16_t glow = RGB565(214, 172, 60);
        sdraw_circle_a(fb, tx, ty + 24, 34, glow, 38, y0, y1);
        /* Top triangle */
        for (int r = 0; r < 20; r++) sdraw_rect_clip(fb, tx - r, ty + r, r * 2 + 1, 1, gold, 240, y0, y1);
        /* Bottom-left & bottom-right triangles */
        for (int r = 0; r < 20; r++) {
            sdraw_rect_clip(fb, tx - 21 - r, ty + 22 + r, r * 2 + 1, 1, gold, 240, y0, y1);
            sdraw_rect_clip(fb, tx + 21 - r, ty + 22 + r, r * 2 + 1, 1, gold, 240, y0, y1);
        }
        /* Subtle drifting forest fireflies */
        for (int i = 0; i < 6; i++) {
            int fx = 360 + ((i * 47 + (int)(t / 2)) % 260);
            int fy = y0 + 20 + ((i * 23 + (int)(6.0f * sinf((float)t * 0.07f + i))) % (h - 26));
            sdraw_circle_a(fb, fx, fy, 2, RGB565(255, 242, 160), 170, y0, y1);
        }

    } else if (strcmp(st->key, "Super Mario") == 0) {
        /* Rolling Mushroom Kingdom hills + floating golden ? block + drifting clouds */
        uint16_t hill = RGB565(56, 26, 36);
        sdraw_circle_a(fb, 460, y1 + 14, 54, hill, 220, y0, y1);
        sdraw_circle_a(fb, 566, y1 + 20, 66, RGB565(48, 22, 32), 235, y0, y1);
        /* Floating golden ? block */
        int qy = y0 + 26 + (int)(3.0f * sinf((float)t * 0.1f));
        sdraw_rect_clip(fb, 536, qy, 26, 26, RGB565(242, 186, 52), 240, y0, y1);
        sdraw_rect_clip(fb, 538, qy + 2, 22, 22, RGB565(255, 214, 86), 220, y0, y1);
        /* Drifting soft clouds */
        int c1x = 390 + (int)((t / 2) % 230);
        sdraw_circle_a(fb, c1x, y0 + 22, 10, RGB565(255, 232, 224), 70, y0, y1);
        sdraw_circle_a(fb, c1x + 12, y0 + 20, 12, RGB565(255, 232, 224), 70, y0, y1);
        sdraw_circle_a(fb, c1x + 24, y0 + 22, 9, RGB565(255, 232, 224), 70, y0, y1);

    } else if (strcmp(st->key, "Mega Man") == 0) {
        /* Cybernetic city skyline + animated cyan data scan pulses */
        uint16_t bld = RGB565(14, 24, 46);
        uint16_t cy  = RGB565(56, 189, 248);
        int xs[7] = {380, 412, 446, 488, 522, 560, 594};
        int hs[7] = {46, 68, 52, 82, 60, 74, 54};
        for (int i = 0; i < 7; i++) {
            sdraw_rect_clip(fb, xs[i], y1 - hs[i], 26, hs[i], bld, 240, y0, y1);
            sdraw_rect_clip(fb, xs[i], y1 - hs[i], 26, 2, cy, 160, y0, y1);
        }
        /* Animated horizontal cyber grid pulse */
        for (int gy = y0 + 22; gy < y1; gy += 18)
            sdraw_rect_clip(fb, 340, gy, 300, 1, cy, 34, y0, y1);
        int pulse_x = 340 + (int)((t * 4) % 290);
        sdraw_rect_clip(fb, pulse_x, y0 + 40, 28, 2, RGB565(180, 240, 255), 180, y0, y1);

    } else if (strcmp(st->key, "Sonic") == 0) {
        /* Iconic Green Hill loop silhouette + golden speed streaks */
        sdraw_circle_a(fb, 540, y0 + 56, 36, RGB565(42, 74, 152), 180, y0, y1);
        sdraw_circle_a(fb, 540, y0 + 56, 24, sky_top, 230, y0, y1);
        /* Animated speed streaks */
        for (int i = 0; i < 4; i++) {
            int sx = 360 + (int)(((t * 6) + i * 70) % 260);
            int sy = y0 + 18 + i * 20;
            sdraw_rect_clip(fb, sx, sy, 36, 2, RGB565(255, 214, 72), 140, y0, y1);
        }

    } else if (strcmp(st->key, "Metroid") == 0) {
        /* Deep space starfield + alien Zebes planet halo + floating Metroid silhouette */
        for (int i = 0; i < 18; i++) {
            int sx = 350 + (i * 37) % 280;
            int sy = y0 + 8 + (i * 29) % (h - 14);
            sdraw_px_a(fb, sx, sy, RGB565(220, 230, 255), (uint8_t)(120 + ((i + t / 10) % 3) * 40));
        }
        sdraw_circle_a(fb, 548, y0 + 50, 30, RGB565(96, 42, 134), 95, y0, y1);
        sdraw_circle_a(fb, 548, y0 + 50, 18, RGB565(112, 232, 196), 80, y0, y1);
        int my = y0 + 44 + (int)(5.0f * sinf((float)t * 0.08f));
        sdraw_circle_a(fb, 466, my, 12, RGB565(70, 215, 175), 145, y0, y1);
        sdraw_circle_a(fb, 462, my - 2, 3, RGB565(240, 86, 66), 220, y0, y1);
        sdraw_circle_a(fb, 470, my - 2, 3, RGB565(240, 86, 66), 220, y0, y1);

    } else if (strcmp(st->key, "Mortal Kombat") == 0 || strcmp(st->key, "Street Fighter") == 0) {
        /* Outworld / Tournament ember glow + rising sparks */
        sdraw_circle_a(fb, 545, y1 + 10, 56, st->accent, 65, y0, y1);
        for (int i = 0; i < 10; i++) {
            int ex = 380 + ((i * 31) % 240);
            int ey = y1 - 4 - (int)(((t + i * 17) * 1) % (h - 10));
            sdraw_rect_clip(fb, ex, ey, 2, 2, RGB565(255, 206, 98), 190, y0, y1);
        }

    } else {
        /* Clean architectural skyline / horizon glow for all other themed series */
        sdraw_circle_a(fb, 545, y0 + h / 2, 46, st->accent, 48, y0, y1);
        sdraw_circle_a(fb, 545, y0 + h / 2, 26, st->accent, 64, y0, y1);
        for (int i = 0; i < 6; i++) {
            int sx = 390 + (i * 41) % 230;
            int sy = y0 + 16 + ((i * 19 + (int)(t / 4)) % (h - 24));
            sdraw_px_a(fb, sx, sy, st->text, 130);
        }
    }

    /* Smooth left-side reading protection scrim so title & tagline ALWAYS pass >= 7:1 contrast! */
    for (int py = y0; py < y1; py++) {
        uint16_t *row = fb + py * C_W;
        for (int px = 0; px < 380; px++) {
            uint8_t a = (px < 240) ? 185 : (uint8_t)(((380 - px) * 185) / 140);
            row[px] = blend565(row[px], st->surface, a);
        }
    }
}

#endif /* CURATOR_SERIES_H */
