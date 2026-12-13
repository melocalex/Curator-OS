# Curator OS v7 — Phase A: Evidence-Based Visual & Interaction Audit

**Baseline Inspected:** Curator OS v6.1 (`commit 9e753fb`, `build/frogui_real.dylib`, native `640×480` RGB565)  
**BEFORE Capture Set:** [`docs/screenshots/v7_before/`](screenshots/v7_before/) (`01_home.png` – `13_brazil_shelf.png`)  
**Baseline Telemetry (`before_metrics.json`):** `own_total_bytes = 2.94 MiB`, `avg_frame = 259 µs`, `csp_bytes = 36.0 KiB`, `png_fallbacks = 0`.

---

## 1. Objective Observed Defects (Verified Directly in Native `640×480` Captures)

| Screen (`v7_before/`) | Observed Defect | Evidence in Pixels | Root Cause in Code |
| :--- | :--- | :--- | :--- |
| **All Screens** (`02`, `04`, `05`, `06`, `07`, `09`, `12`, `13`) | **Severe underuse of 19,211 verified gameplay screenshots** — massive blank dark cartridge placeholders across `50%+` of visible cards | `05_museum_archive.png`: 4/6 blank boxes; `06_timeline.png`: 7/8 blank NES boxes; `04_hidden_gems_radar.png`: 5/7 blank rows; `09_voz_do_sofa.png`: *Alien Soldier* & *Metal Storm* blank; `13_brazil_shelf.png`: *Sítio* hero blank | `draw_game_cover()` only queries box covers (`r565/card/`, `3,041` games) and never falls back to `r565/gal_t/<gid>_0.r565` (`6,071` games). `draw_game_hero_banner()` only checks `r565/hero/` (`27` files!) instead of `r565/gal_f/<gid>_0.r565` (`19,211` files!). |
| **Library** (`02_library.png`) | **Broken/mismatched console cover mosaic** | `Master System` and `Sega 32X` show 2 blank boxes each; `Nintendo (NES)` displays Game Gear cover artwork! | `draw_console_cover_mosaic()` cache indexing / fallback mismatch + ignoring `gal_t` gameplay thumbnails. |
| **Home** (`01_home.png`) | **Empty void & duplicated single-card shelf in first viewport** | `Chrono Trigger` is Hero AND the sole item in `Recently Played` below it, leaving 75% of the bottom half empty black space; Hidden Gems Radar and Museum have zero first-viewport visual invitation; `R2` footer pill promotes *SpongeBob SquarePants*. | `build_home_feed()` places `Recently Played` immediately under Hero even when it contains 1 duplicate item; `HROW_QUICKPICK` is buried at row `>= 3`; `pick_random_series()` allows licensed tie-in series. |
| **Hidden Gems Radar** (`04_hidden_gems_radar.png`), **Voz do Sofá** (`09`), **Brazil Shelf** (`13`) | **Repetitive SaaS master-detail split-pane layout** | Three major discovery screens share the exact same left-column table (`226px`) + right rounded card (`372px`) spreadsheet geometry, making discovery feel like an email client or database browser instead of a cartridge vault. | `render_radar()`, `render_voices()`, and `render_brazil_shelf()` reuse identical split-pane card templates with small thumbnails (`36×38` / `88×112`). |
| **Museum — Archive** (`05_museum_archive.png`) | **No sense of place on Museum entry** | Pressing `Museum` drops the player into an alphabetical grid starting at `007 - Everything or Nothing` and `10-Pin Bowling` (with 4 blank boxes). | Museum defaults directly to raw A–Z `sub_tab == 0` with no exhibition landing / grand hall entrance. |
| **Museum — Exhibitions** (`07_magazine_list.png`) | **Three stacked rows of toolbar chips/pills (140px chrome)** | Sub-tabs (`Archive/Timeline/Series/Exhibitions/Passport`) + 6 category filter pills + 7 action pills (`Sound/Passport/Showcase/Creators/Voices/Radar/Brazil`) consume ~30% of screen height before any content appears. | Ad-hoc features were appended as extra button rows in `render_museum()`. |
| **Curator Magazine** (`08_magazine_article.png`) | **Flat banded masthead + futuristic font on long-form prose** | Stepped green horizontal bands behind the title instead of authentic featured game photography; `Chakra Petch` used for multi-paragraph essay body text reduces long-form editorial warmth. | `render_article()` draws flat stepped color strips instead of a gameplay backdrop; single global font face used for both display headlines and body paragraphs. |
| **Mystery Cartridge** (`12_mystery_cartridge.png`) | **Instant 1-click reveal lacks dramatic pacing** | All 3 clues appear statically at once in stacked boxes; pressing `A` immediately swaps the cover without progressive clue suspense or gameplay backdrop reveal. | `g_mystery_revealed` is a single `0/1` boolean instead of a skippable progressive stage (`0 → 1 → 2 → revealed`). |
| **Typography & Transitions** (Global) | **Tab-switching feel & uniform voice** | Screen transitions lack directional continuity or artwork fade-in; every label, headline, and paragraph shares the same geometric font weight rhythm. | `g_trans_frames` is minimal; `font.h` binds one active TTF face globally. |

---

## 2. Strengths to Strictly Preserve (Do Not Downgrade!)

- **Speed & Stability:** `259 µs` avg frame time (`60 FPS`), `2.94 MiB` total RAM, `0` PNG fallbacks, `0` file I/O in `render_*()`.
- **Accessibility:** Authored WCAG 2.2 Day / Night / High-Contrast (`#000000`) palettes, Large Text live reflow, Reduce Motion toggle, and bilingual `EN` / `PT-BR` + First-Run Language Picker.
- **Data Integrity & Provenance:** Strict separation between historical narrative, press scores, documented relations, algorithmic shared-quality matches, and community insights — never hide weak evidence behind theatrics.
- **Complete Feature Depth:** Every existing Museum mode (Archive, Timeline, Franchise Evolution, 96 Series, 9 Journeys, 30 Essays, 96 Creators/Studios, Sound Museum, Inside the Machine, Passport, Version Explorer, Secrets) must remain 100% accessible and tested.
