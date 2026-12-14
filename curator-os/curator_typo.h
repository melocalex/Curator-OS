/*
 * curator_typo.h — Centralized Semantic Typography Roles (Source Sans 3 Regular + Semibold)
 *
 * Replaces scattered arbitrary font_set_render_scale() percentages with five
 * explicit, FreeType-rasterized typographic roles tuned for 640x480 handheld reading:
 *   - Hero Title : 26 px Semibold (Large: 29 px), 2-line wrap allowed, never ellipsized on Details
 *   - Section    : 19 px Semibold (Large: 22 px)
 *   - Body       : 16 px Regular  (Large: 19 px), generous 22-23 px line height
 *   - Action/Nav : 15 px Semibold (Large: 18 px)
 *   - Meta       : 13 px Regular  (Large: 15 px)
 */
#ifndef CURATOR_TYPO_H
#define CURATOR_TYPO_H

#include "font.h"
#include "curator_tokens.h"

typedef enum {
    TYPE_HERO_TITLE = 0, /* 26 px Semibold (Large: 29 px) */
    TYPE_SECTION,        /* 19 px Semibold (Large: 22 px) */
    TYPE_BODY,           /* 16 px Regular  (Large: 19 px) */
    TYPE_ACTION,         /* 15 px Semibold (Large: 18 px) */
    TYPE_META,           /* 13 px Regular  (Large: 15 px) */
    TYPE_BADGE           /* 12 px Semibold (Large: 14 px) */
} TypoRole;

typedef struct {
    int px;
    int semibold;
    int line_h;
} TypoSpec;

static inline TypoSpec typo_spec(TypoRole role) {
    int lg = g_prefs.text_large;
    switch (role) {
        case TYPE_HERO_TITLE: return (TypoSpec){ lg ? 30 : 27, 1, lg ? 34 : 30 };
        case TYPE_SECTION:    return (TypoSpec){ lg ? 23 : 20, 1, lg ? 27 : 24 };
        case TYPE_BODY:       return (TypoSpec){ lg ? 21 : 18, 0, lg ? 28 : 25 };
        case TYPE_ACTION:     return (TypoSpec){ lg ? 19 : 16, 1, lg ? 23 : 20 };
        case TYPE_META:       return (TypoSpec){ lg ? 17 : 15, 0, lg ? 22 : 20 };
        case TYPE_BADGE:      return (TypoSpec){ lg ? 15 : 13, 1, lg ? 19 : 17 };
        default:              return (TypoSpec){ 18, 0, 25 };
    }
}

static inline void typo_apply(TypoRole role) {
    TypoSpec s = typo_spec(role);
    font_set_px(s.px, s.semibold);
}

static inline int typo_measure(TypoRole role, const char *text) {
    if (!text || !*text) return 0;
    typo_apply(role);
    return font_measure_text(text);
}

#endif /* CURATOR_TYPO_H */
