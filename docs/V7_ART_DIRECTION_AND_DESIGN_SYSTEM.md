# Curator OS v7 — Phase B: Art Direction Explorations & Design System Specification

## 1. Domain & Emotional Intent

- **Who is holding this console?** Someone picking up a `640×480` handheld at night on the couch or on a commute — not trying to manage a spreadsheet of 6,120 ROMs, but hoping to fall in love with a game they've never played (or rediscover one they loved at age 11).
- **Physical-world vocabulary:** A **curator's exhibition hall after hours** combined with a **wooden rental-shop cartridge wall** and the **opening two-page spread of a beloved 1990s gaming magazine** (*Edge*, *Famitsu*, *Ação Games*).
- **Core anti-defaults rejected:**
  1. No master-detail split-pane spreadsheet tables on discovery screens.
  2. No stacked rows of SaaS filter pills eating 30% of the screen.
  3. No blank dark cartridge placeholders when real gameplay photography (`19,211` `.r565` screenshots) sits on disk.

---

## 2. Three Distinct Art Direction Explorations

### Exploration A — *Premium Retro Console* (Tactile Hardware & Cartridge Stage)
- **Visual Character:** Full-bleed gameplay photography occupying 55–65% of the viewport, anchored by a horizontal sliding cartridge tray along the bottom edge. Warm gold mechanical selection brackets, `-4px` physical cartridge lift on focus, bold geometric display titles (`Chakra Petch Bold`), and immediate `Play` action.
- **Strengths:** Instantly unmistakable as a dedicated game console; fast directional muscle memory; makes artwork the undisputed hero.
- **Weaknesses if used alone:** Can feel too arcade/ephemeral for 30 long-form historical essays, creator biographies, and timeline study.

### Exploration B — *Interactive Gaming Museum* (Atmospheric Exhibition Hall)
- **Visual Character:** Deep cinema-slate / warm-ivory gallery walls, numbered exhibition plaques (`WING 01 · TIMELINE`, `WING 02 · MAGAZINE`), museum grand-hall entrance featuring a curated spotlight exhibit, generous breathing room, crisp portrait framing (`90` official `.r565` logos/portraits), and calm provenance markers.
- **Strengths:** Gives the Museum true architectural gravity and sense of place; elevates Creators, Studios, Hardware, and Sound into real destinations.
- **Weaknesses if used alone:** Too hushed and gallery-like for rapid game browsing or impulsive "Play right now!" sessions.

### Exploration C — *Editorial Gaming Magazine* (Bold Print Storytelling)
- **Visual Character:** Asymmetric editorial spreads, punchy pull headlines (*"Gravity is your greatest weapon."*), dual-typeface pairing (display headlines + clean humanist sans body `Source Sans 3`), clear issue metadata (`ISSUE 01 · BRAZIL & CULTURE`), wide photographic mastheads, and progressive disclosure.
- **Strengths:** Makes players *curious* in 2 seconds; turns dossiers, reviews, and essays into a joy to read on `640×480`.
- **Weaknesses if used alone:** Pure print layouts lack the kinetic responsiveness of a handheld console.

---

## 3. Synthesized Final Direction: **The Living Cartridge Museum (Curator OS v7)**

Curator OS v7 synthesizes all three explorations into **one unified visual language with three intentional environmental registers**:

| Environment | Screens | Dominant Influence | Spatial Signature |
| :--- | :--- | :--- | :--- |
| **PLAY — The Console** | Home, Library, Console Browser | Exploration A (Console) | Full-bleed gameplay hero stage (`gal_f`), zero dead space, immediate `Play`, tactile cartridge shelves & authentic console artwork mosaics. |
| **DISCOVER — The Cartridge Vault** | Hidden Gems Radar, Mystery Cartridge, Brazilian Memory Shelf, Voz do Sofá | Exploration A + C (Vault + Magazine) | Dramatic full-width **Gameplay Spotlight Stage** (`640×275+`) with editorial headline + 3 concise evidence-backed qualities over a **horizontal sliding Cartridge Tray** at the bottom — replacing spreadsheet split-panes. |
| **LEARN — The Living Museum** | Museum Entrance, Curator Magazine, Timeline, Creators/Studios, Sound Museum, Game Details | Exploration B + C (Museum + Magazine) | Photographic exhibition mastheads, **Living Museum Grand Hall** header & wings (zero 3-row pill soup), dual-font editorial typography, and progressive 3-layer Game Details. |

---

## 4. Concrete Design System Specification (C99 `640×480` RGB565)

### Color World (Preserving WCAG 2.2 Day / Night / High Contrast)
- **Night (Cinema Gallery):** Canvas `#101722` (deep ink), Surface `#192332` (exhibition slate), Raised `#263449`, Accent `#70D7C7` (museum teal), Focus `#FFD27A` (warm brass/gold), Positive `#8AD8AE`, Scrim `#0B1018`.
- **Day (Warm Print Magazine):** Canvas `#F4F1E9` (archival paper), Surface `#FFFDF8`, Raised `#E8E3DA`, Accent `#0B6B62`, Focus `#8A3D00` (warm ochre).
- **High Contrast Override:** `#000000` canvas, `#FFFFFF` borders, `#00F0FF` focus ring, opaque scrims (`alpha=255`).
- **60/30/10 Rule:** ~60% gameplay photography & neutral canvas, ~30% subtle tonal surfaces (relying on tonal shifts & soft directional scrims instead of heavy rounded-box borders), ~10% purposeful accent/brass focus.

### Dual-Font Typography System (`curator_typo.h` + `font.h`)
- **Display Voice (`TYPE_HERO_TITLE`, `TYPE_SECTION`, `TYPE_ACTION`):** User's console display font (`Chakra Petch Bold` by default) — tight, confident, unmistakably console-native.
- **Editorial Reading Voice (`TYPE_BODY`, `TYPE_META`):** `Source Sans 3` (loaded as secondary FreeType body face when `font_style == 0` and `fonts/SourceSans3-Regular.ttf` is available!) — warm, highly legible on `640×480` for essays, dossiers, and player memories. Preserves all 4 user `font_style` overrides and `Large Text` live reflow!

### Reusable v7 Visual Primitives (`curator_draw.h` / `curator_v7_ui.h`)
1. **`draw_game_stage_backdrop()`:** Renders a game's pre-baked `r565/gal_f/<gid>_0.r565` full-bleed gameplay screenshot (cover-cropped with pixel clarity) and applies a directional cinema scrim into `P->canvas` so white/cream typography always passes WCAG contrast — works for **6,071 / 6,097 (`99.57%`)** console games!
2. **`draw_game_cover()` (Upgraded with `gal_t` Fallback):** Uses authentic box art when available, and seamlessly falls back to `r565/gal_t/<gid>_0.r565` gameplay screenshot before ever drawing a blank cartridge silhouette!
3. **`draw_cartridge_tile()`:** Tactile cartridge/exhibit selector with `-4px` focused vertical lift, warm brass corner focus ticks, subtle platform spine stripe, and zero noisy double borders.
4. **`draw_editorial_plaque()`:** Clean museum/magazine kicker + bold headline + quiet hairline separator (replacing heavy rounded boxes).
5. **`draw_vault_stage()`:** Shared spotlight showcase used by Hidden Gems Vault, Brazilian Memory Vault, and Voices — gameplay photography hero, editorial headline, evidence-backed quality pills, confidence indicator, and direct action bar.

### Tactile Motion & Audio Language (60 FPS, Interruptible, `reduce_motion` & Mute Safe)
- **Stage Crossfade (`g_stage_fade`, 6 frames):** Smooth dark-veiled ease-in when moving between games in the Vault / Home / Details — immediately reset & non-blocking on rapid D-Pad input.
- **Selection Lift & Pulse (`g_focus_pulse`, 5 frames):** Crisp `-4px` cartridge lift + subtle brass corner glow.
- **Progressive Mystery Reveal (`g_mystery_stage = 0..3`):** Step-by-step clue suspense (`Era` → `Controlled Quality` → `Masked Editorial Hook` → `Full Gameplay & Cover Reveal`), skippable anytime with `START` / `X`, paired with soft ascending chime (`CSFX_DISCOVER`).
- **Audio Restraint:** Subtle quiet focus tick, warm chime on reveal/discovery, tactile latch on confirm, muted cleanly when `ui_sounds == 0`.
