# Curator OS v7.5 — The Living Gaming Museum, On-Device Offline Neural Network & Offline-First RetroAchievements

> **Curator OS should make you fall in love with a game before you even press Play — and sit beside you on the couch while you play it.**

**Curator OS** is an offline-first, controller-native (`640×480` RGB565 C99) retro gaming console OS, interactive video game museum, **on-device offline neural network & vector AI studio (`Amigo de Sofá / Couch Friend`)**, community-driven discovery engine, and **offline-first RetroAchievements platform** built for the **R36HD** handheld (`HiChip HC16xx MIPS32r2`) and paired with **R36HD Studio** on macOS.

Instead of presenting a plain spreadsheet of ROM filenames, Curator OS turns a handheld library of **6,120 games** into a living cartridge museum — combining **an on-device 4-bit quantized `8.38M` PLE TinyLM neural network (`1.72 MiB` RAM, zero internet, running live in C99 on single-core MIPS32r2) paired with a `32,419`-line `Claude Fable 5.2` curated reaction pack (`< 0.05 ms` mmap lookup) and a `128`-dim functional+graph vector AI Studio**, **full-bleed gameplay photography (`19,215` screenshots · `99.57%` console coverage)**, **one console-style selection cursor, solid action keys & colored controller prompts across every screen**, **bilingual historical dossiers restructured into clean `Story` + `Gameplay` + `Development` + `Sound` + `Legacy` spreads (English & Português do Brasil)**, **5,220 structured community insights**, **464 ranked discoveries (`91` Certified Hidden Gems, `320` Community Discoveries, `198` Forgotten & Curious)**, the **5-Stage `FORGOTTEN MASTERPIECE` Guided Discovery Session (`90` premier titles across all 9 consoles)**, **official `rcheevos 12.5` RetroAchievements integration (`2,776` hash-verified games on R36HD SD — `98.8%` of all available RA sets, dedicated `Achievements` Library tab, and MIPS32r2 in-game RGB565 pop-up proxy)**, **14,339 documented + 13,068 algorithmic game relationships**, **96 creators & studios**, **30 Curator Magazine essays**, **hardware & chiptune exhibits**, **74 verified Brazilian gaming memories**, and **secondary offline Museum Progression** (7 Archivist Ranks, 24 Milestones, 3 Curatorial Missions, and 5 Unlockable Collector Palettes — zero locked games or exhibits).

All public statistics below are synchronized from [`curator-data/discovery_manifest.json`](curator-data/discovery_manifest.json), [`curator-data/ra_compatibility_report.json`](curator-data/ra_compatibility_report.json), and [`docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md`](docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md).

---

## What's New in v7.5 — On-Device Offline Neural Network (`8.38M` PLE TinyLM), Hybrid `Claude Fable 5.2` Pack & AI Studio

Curator OS v7.5 introduces **Amigo de Sofá (Couch Friend)** — a 100% offline, two-tier AI companion and discovery studio engineered specifically for the single-core `HiChip HC16xx MIPS32r2` (`589.82 BogoMIPS`, `169 MB` RAM) handheld with zero internet dependency:

### 1. Two-Tier Offline AI Architecture (`tools/curator_couch_llm.h` + `tools/esp32_ai_llm.h`)
- **Tier 1 — Curated `Claude Fable 5.2` Binary Pack (`curator_fable_pack.bin`, `3.40 MiB`, `FBL1` format):**
  - **`32,419` bespoke, zero-template PT-BR & EN gamer reactions** (`50,039` FNV-1a 64-bit indexed keys) covering all `6,120` catalog games, `3,200` real RetroAchievements unlocks, and `3,500` graph-linked next-game recommendations.
  - Mapped directly via `mmap()` from SD card (`0 KB` heap RAM, **`< 0.05 ms` lookup** on MIPS32r2, zero hallucinations, zero truncation).
- **Tier 2 — On-Device `8.38M` 4-Bit PLE TinyLM Neural Network (`curator_couch_llm.bin`, `4.53 MiB` + `22.8 KiB` `CTK1` BPE tokenizer):**
  - Built on MIT-licensed [`slvDev/esp32-ai`](https://github.com/slvDev/esp32-ai) Gemma-style **Per-Layer Embeddings (PLE)** 4-bit group-32 quantized transformer (`d_model=256, 6 layers, 8 heads, ffn=640, ple_dim=96, vocab=4096, seq_len=144`), requiring only **`1.72 MiB` fixed C99 scratch RAM** (`0` per-frame allocations).
  - Runs live on an **asynchronous background `pthread`** (`nice +10` in-game, non-blocking worker in **Estúdio IA**) whenever a dynamic gameplay moment (`RichPresence`, boss, zone, achievement) or fresh variation isn't in Tier 1 — so the UI stays responsive with **zero freezes** and **zero FPS drop** (`0.52 ms/frame` on live SNES emulation).
  - **Two-stage C99 sampling (`top_k=12 / temp=0.75` on opening token, `top_k=4 / temp=0.22` afterwards):** maximizes opening variety while keeping game titles and achievement names accurate.
  - **Verified Live on Physical R36HD Hardware (`MIPS 74Kc V4.12`, `589.82 BogoMIPS`):** **`27.1–27.8 s`** per live neural generation asynchronously in background (`157.4 ms` avg on macOS arm64 C99 host) while keeping live USB-C mirroring and controller navigation active at `0` disconnects.
- **Blind Head-to-Head Benchmark (`8.38M` vs `15.42M` PLE-Heavy — [`docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md`](docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md)):**
  - Evaluated over `100` fixed events × `10` seeds = **`2,000` unmodified C99 outputs** on the exact same `59,138`-pair corpus: **`8.38M` outperformed `15.42M`** (`loss 0.0862` vs `0.0949`, rubric `6.60/10` vs `6.55/10`, `302` vs `277` unique openings, `0` corporate clichés, `0` PT/EN bleed) while running **`1.49×` faster**, using **`1.84×` less SD storage**, and **`1.25×` less RAM**.

### 2. Live In-Game Speech Bubble & Background Next-Game Precomputation (`tools/curator_ra_proxy.c`)
- Hooks into live RetroAchievements `RichPresencePatch` memory reads (`2,508` games) at `1 Hz` to react organically to game start, zone changes, last-life panic, boss fights, and achievement unlocks inside a crisp 3-line RGB565 bottom speech bubble (configurable in Settings: `Off / Subtle / Companion`).
- At frame `600` (~10s into a play session), silently pre-computes a personalized `<NEXT>` recommendation on the background thread and writes `/mnt/sdcard/frogui/curator/couch_next_rec.tsv` so the **Start Screen (Home) `AMIGO DE SOFÁ (IA)` card** opens in `< 1 ms` with zero menu lag.

### 3. Estúdio IA Offline — 4-Tab Vector & Neural Discovery Studio (`curator-os/curator_v8_oracle.h`, `v8_vectors.bin` `789 KiB`)
- **Tab 1 — Humor & Estilo (Mood & Style):** `21` interactive clickable + controller chips (`Triste / Alegre / Sombrio / De Boa / Frenético / Brasil` + `8` core gameplay styles + `7` vibes) over strict field-separated 24-bit bitmasks (`< 1 ms` scan across all `6,120` games).
- **Tab 2 — Misturar Cartuchos (Game Mashup):** Combines any Game A + Game B using `128`-dim functional + knowledge-graph (`14,339` edges) vectors with a cross-style hybrid bonus (e.g., *Super Hang-On* + *Streets of Rage 2* → ***Road Rash / Road Rash II***; *Super Mario World* + *Top Gear* → ***Super Mario Kart***).
- **Tab 3 — Trocar Console (Console Swap):** Surfaces spiritual cousins on different consoles in `< 1.5 ms`.
- **Tab 4 — Amigo IA:** Live hybrid **Claude Fable 5.2 + TinyLM 8.38M** card cycling `Abertura de sofá`, `Papo de locadora` (distinct dossier trivia), `Última vida`, and `Clima de fase`, showing exact engine & live latency badge (`Claude Fable 5.2 · Offline` vs `TinyLM 8.38M · Xs ao vivo`).

| Physical R36HD Live Hardware (`TinyLM 8.38M` Running on MIPS32r2) | Live SNES In-Game Speech Bubble (`Claude Fable 5.2` Hybrid) |
|---|---|
| ![Physical R36HD TinyLM 8.38M Live](docs/screenshots/v75/01_r36hd_hardware_tinylm_live.png) | ![SNES In-Game Fable 5.2 Bubble](docs/screenshots/v75/02_snes_ingame_fable52_bubble.png) |

| Home — `Estúdio IA` Portal & Precomputed `AMIGO DE SOFÁ` Card | Estúdio IA — Combinatorial Mood & Style (`21` Chips) |
|---|---|
| ![Home AI Card](docs/screenshots/v75/03_home_ai_studio_card.png) | ![Mood and Style](docs/screenshots/v75/04_ai_studio_mood_style.png) |

| Estúdio IA — 128-Dim Game Mashup (*Moto + Brawler → Road Rash*) |
|---|
| ![Game Mashup Road Rash](docs/screenshots/v75/05_ai_studio_mashup_roadrash.png) |

---

## Visual Tour — Real Native `640×480` Output (Curator OS v7.4 / v7.5)

Every screenshot below was captured directly from the compiled C99 frontend (`640×480` RGB565 — zero desktop mockups), here from the v7.4 macOS build:

### Home, Discovery Vault & First-Run Language Picker

| First-Run Language Picker | Home — Play, Discover & Living Museum |
|---|---|
| ![First-Run Language Picker](docs/screenshots/v74/00_first_run_language.png) | ![Curator OS v7.4 Home](docs/screenshots/v74/01_home.png) |

| Discovery Vault — Tactile Cartridge Vitrine (464 Games) | Discovery Vault — Community & Curious Shelves |
|---|---|
| ![Discovery Vault](docs/screenshots/v74/02_discovery_vault.png) | ![Discovery Vault Community](docs/screenshots/v74/02b_vault_community.png) |

### Forgotten Masterpiece — 5-Stage Guided Discovery Session (`90` Titles Across All 9 Consoles)

| Stage 1 — Invitation (`START · Masterpiece`) | Stage 1 — How Curator Chooses (Transparent Criteria) |
|---|---|
| ![Forgotten Masterpiece Invitation](docs/screenshots/v74/03_fm_invitation.png) | ![How Curator Chooses](docs/screenshots/v74/03b_fm_how_curator_chooses.png) |

| Stage 2 — The Reveal (EN) | Stage 2 — The Reveal (PT-BR Live Switch) |
|---|---|
| ![Forgotten Masterpiece Reveal EN](docs/screenshots/v74/04_fm_reveal.png) | ![Forgotten Masterpiece Reveal PT-BR](docs/screenshots/v74/04b_fm_reveal_ptbr.png) |

| Stage 3 — Why It Matters (Magazine Spread) | Stage 4 — Verified Museum Connections (`B` Restores Session) |
|---|---|
| ![Why It Matters](docs/screenshots/v74/05_fm_why_it_matters.png) | ![Museum Connections](docs/screenshots/v74/06_fm_museum_connections.png) |

| Stage 5 — Play Now, Save to Shelf (`R2`) or Keep Exploring | Mystery Cartridge — Progressive Clues & Reveal |
|---|---|
| ![Play or Continue Exploring](docs/screenshots/v74/12_fm_stage5_play_and_shelf.png) | ![Mystery Revealed](docs/screenshots/v74/16_mystery_revealed.png) |

### Living Museum, Game Details, Magazine, Voz do Sofá & Passport

| Living Museum — Archive & 5 Exhibition Wings | Game Details — Artwork-First Dossier & Why People Love It |
|---|---|
| ![Museum Archive](docs/screenshots/v74/07_museum_grand_hall.png) | ![Game Details](docs/screenshots/v74/08_game_details.png) |

| Curator Magazine — Essay Preview & 30 Bilingual Essays | Voz do Sofá — Player Memories & Dev Stories |
|---|---|
| ![Curator Magazine](docs/screenshots/v74/09_magazine.png) | ![Voz do Sofa](docs/screenshots/v74/10_voz_do_sofa.png) |

| Brazilian Memory Vault — 74 Verified Classics | Creators & Studios Hall (90/96 Baked Logos & Portraits) |
|---|---|
| ![Brazilian Memory Vault](docs/screenshots/v74/13_brazil_shelf.png) | ![Studios Hall](docs/screenshots/v74/11_studio_hall.png) |

| Gaming Passport, Milestones & Curatorial Missions | Collector Themes — TecToy Brazil Edition |
|---|---|
| ![Passport and Milestones](docs/screenshots/v74/11b_passport_milestones.png) | ![TecToy Brazil Theme](docs/screenshots/v74/21_theme_tectoy_brazil.png) |

---

## What's New in v7.4 — Console Cursor & Keys, Night Legibility, No Repeated Information + Performance

- **One selection cursor everywhere:** the stepped corner brackets, the `▶` menu triangle and the gold bracket frames around covers are replaced by a single rounded ring floating just outside the focused item (cyan in High Contrast). It is painted after the screen, so neighbouring items never cut through it, and snaps in over 4 frames when focus jumps (off under *Reduce Motion*).
- **Real buttons again:** Play, Favorite, *Learn the story*, modal actions, the console toolbar (`L2 · A-Z`, Filter, Sort, `SEL` view) and the Museum wing portals are solid keys instead of floating text.
- **Night mode legibility:** night surfaces are spaced further apart so cards, tiles and keys no longer melt into the background (worst case on raised surfaces: text `10.7:1`, secondary text `6.5:1`).
- **Aligned grids:** Archive and Home shelves put every game on the same tile with the same title size; the Archive double selector is gone.
- **No repeated information:** the Home pick strip no longer repeats the featured title, the Magazine preview shows the teaser while the rows carry title/category/era, and Spotlight no longer shows the same screenshot twice.
- **No wasted rows:** lists stopped dropping their last visible row (e.g. Creator pages show 4 games instead of 3).
- **Performance (verified in the macOS build; R36HD timings not yet measured):** division-free full-bleed backdrop loop, packed RGB565 blending, large modals no longer render the hidden screen behind them, table-driven CRC32, binary-search game id lookup, 30 Hz redraw for animated screens only while they move, USB mirror copy only while the bridge runs.

| v7.3 — Archive (Night) | v7.4 — Archive (Night) |
|---|---|
| ![v7.3 Archive](docs/screenshots/v74/before_v73_archive.png) | ![v7.4 Archive](docs/screenshots/v74/after_v74_archive.png) |

| v7.3 — Magazine (Night) | v7.4 — Magazine (Night) |
|---|---|
| ![v7.3 Magazine](docs/screenshots/v74/before_v73_exhibitions.png) | ![v7.4 Magazine](docs/screenshots/v74/after_v74_exhibitions.png) |

| v7.3 — Creator Page (3 of 28 games visible) | v7.4 — Creator Page (4 of 28 games visible) |
|---|---|
| ![v7.3 Creator](docs/screenshots/v74/before_v73_creator.png) | ![v7.4 Creator](docs/screenshots/v74/after_v74_creator.png) |

| Day Theme — Archive (v7.4) |
|---|
| ![v7.4 Archive Day](docs/screenshots/v74/22_archive_day.png) |

---

## What's New in v7.3 — Offline-First RetroAchievements, Cartridge Shelf Overhaul & Dossier Polish

### 1. Offline-First RetroAchievements (`rcheevos 12.5` MIT + MIPS32r2 In-Game Pop-Up Proxy)
- **Architecture & Compliance ([`docs/RA_ARCHITECTURE_ADR.md`](docs/RA_ARCHITECTURE_ADR.md)):** Hybrid offline-first integration using upstream MIT-licensed `RetroAchievements/rcheevos` (`v12.5`). Strictly **Casual mode (`h=0`)** only until official Hardcore approval; honest client User-Agent `CuratorOS-Studio/7.3` (never impersonates RetroArch); zero passwords stored (`chmod 0600` connect tokens in Studio only); offline unlocks are persisted as `LOCAL_PENDING` with SHA-256 checksums and are never presented as `OFFICIAL_SYNCED` until acknowledged by the RetroAchievements server.
- **Full Physical SD Catalog Hash Audit (`tools/build_ra_index.py` + `tools/ra_hash_bridge.c`):** Hashed **6,037 Original + 355 PT-BR ROMs (`6,392` files)** directly from the physical R36HD SD card (always extracting payloads from `.zip` archives, never hashing containers) against **8,508 official RA hashes**:

| Platform | Catalog | Orig Hashed | PT-BR Hashed | Verified Official RA Sets | PT-BR Supported | PT-BR Needs Orig | Different ROM Rev Needed | Recommended RA Core |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| **NES** | 757 | 757 | 0 | **555** | 0 | 0 | 2 | `FCEUmm` (default) |
| **Game Boy / Color** | 1,189 | 1,188 | 1 | **525** | 0 | 0 | 2 | `Gambatte` (default) |
| **Game Boy Advance** | 1,598 | 1,598 | 91 | **504** | 16 | 51 | 8 | `mGBA` (opt-in vs `gpSP`) |
| **SNES** | 989 | 987 | 117 | **486** | 6 | 93 | 6 | `Snes9x` (`snes9x-Z`) |
| **Mega Drive / Genesis** | 896 | 880 | 105 | **419** | 15 | 77 | 8 | `Genesis Plus GX` |
| **Master System** | 323 | 282 | 41 | **138** | 16 | 0 | 2 | `Genesis Plus GX` |
| **Game Gear** | 273 | 273 | 0 | **110** | 0 | 0 | 1 | `Genesis Plus GX` |
| **Sega 32X** | 32 | 32 | 0 | **22** | 0 | 0 | 0 | `PicoDrive` (default) |
| **Neo Geo Pocket Color** | 40 | 40 | 0 | **17** | 0 | 0 | 6 | `Beetle NeoPop` (Studio) |
| **Total (Console Catalog)** | **6,097** | **6,037** | **355** | **2,776** | **53** | **221** | **35** | `2,759` R36HD + `17` Studio |

- **Real In-Game RGB565 Achievement Pop-Ups on R36HD Offline (`tools/curator_ra_proxy.c` → `curator_ra_proxy_libretro.so`, `477 KiB` MIPS32r2):** Transparent Libretro proxy core loaded by stock `picoarch` (preserving 100% of R36HD audio, controls, hotkeys, save states, and SRAM). Evaluates cached official sets at 60 FPS, composites a golden RGB565 trophy toast banner directly into the game framebuffer, and atomically appends `LOCAL_PENDING` entries to `/mnt/sdcard/frogui/curator/ra_pending_awards.tsv` for authorized 14-day Casual sync via **R36HD Studio**.
- **Native Curator OS UI (`curator-os/curator_v7_ra.h`, `ra_index.bin` `54.9 KiB`):** Dedicated **`Achievements` / `Conquistas`** Library tab listing all `2,776` verified games across all consoles, per-console `RA` filter & badge, Game Details `About` & `More` RA card with explicit PT-BR vs Original hash notice and per-game RA core toggle, separate Passport summary (zero mixing with Curator XP/Milestones), and Settings Casual toggle.

| In-Game RGB565 Achievement Pop-Up (Chrono Trigger) | Dedicated `Achievements` Library Tab (`2,776` Verified Games) |
|---|---|
| ![In-Game RA Pop-Up](docs/screenshots/v73_ra/ra_06_ingame_popup_chrono.png) | ![Achievements Library Tab](docs/screenshots/v73_ra/ra_03b_library_achievements_tab.png) |

| Game Details — Verified RA Card & PT-BR Hash Notice | Settings — RetroAchievements (Casual) & Live RAM |
|---|---|
| ![Game Details RA](docs/screenshots/v73_ra/ra_01_details_sobre_chrono.png) | ![Settings RA](docs/screenshots/v73_ra/ra_04_settings_ra.png) |

### 2. Visual Consistency Overhaul (`design/estante-de-cartuchos`) & Dossier QA Polish
- **Unified Cartridge Shelf & Playable Home:** Merged all 4 commits from `design/estante-de-cartuchos` — playable 3-slot Home discovery selection with `[START]` rotation, unified colored controller action prompts (`A Play`, `Y Game details`, `B Back`), crisp cartridge selection brackets across every shelf, and D-pad wing navigation in the Living Museum.
- **Dossier Restructure & Live QA Fixes:** Restructured all `6,120` dossiers into clean `Story` / `Gameplay` / `Development` / `Sound & Music` / `Around the World` / `Legacy` sections (scrubbing AI boilerplate & deduplicating paragraphs), enforced global vertical clipping across all scrollable views (`draw_set_clip_y`), repaired `1,108` exact per-console box arts (`425 -> 8` collisions), and filtered `Voz do Sofá` to `585` clean community cards.
- **Verification (`79/79` Automated Checks Across 6 Suites):** `test_v72_final_polish.py` (**18/18**), `test_ra_integration.py` (**7/7**), `test_v61_discovery_eval.py` (**PASS**), `test_v6_vertical_slice.py` (**23/23**), `test_v56_features.py` (**21/21**), `test_console_overhaul.py` (**10/10**); cold boot **`2.53 MiB`**, stress peak **`4.09 MiB <= 4.30 MiB`**, **`0` PNG fallbacks**.

---

## What's New in v7.2 — Final Polish & Forgotten Masterpiece Session

- **5-Stage `FORGOTTEN MASTERPIECE` Guided Discovery Session (`curator-os/curator_v7_session.h`):**
  - Launched directly inside the Discovery Vault (`START · Masterpiece`) — no extra top-level app, no second recommendation algorithm.
  - Powered by an offline mood-specific adapter (`cat_mask |= 8` in `tools/build_discovery_engine.py`) selecting **90 locally playable Forgotten Masterpieces** balanced across **all 9 consoles** (`32x, SMS, gb, gba, gg, nes, ngpc, sega, snes`) with verified gameplay screenshots and clean bilingual hooks.
  - Guides players naturally from **Invitation** → **The Reveal** → **Why It Matters** (magazine spread separating gameplay craft, historical dossier blocks, community perspective, and verified trivia/secrets) → **Museum Connections** (real Studio Hall, Creator Hall, Timeline Year, Related Games, Magazine, Version Explorer, and Sound Museum links where `B` always restores your exact Stage 4 session) → **Play Now / Save to Shelf (`R2`) / Another Candidate (`SELECT`, 32-game anti-repeat)**.
- **Zero Household Blockbuster Leaks & Editorial Polish:**
  - Audited and aligned exact catalog IDs in `CANONICAL_BLOCKBUSTER_IDS` + hyphen-tolerant license filtering → **`0` household blockbuster leaks** verified across all 448 Discovery Vault titles (`91` Certified Hidden Gems, `320` Community Discoveries, `183` Forgotten & Curious, `90` Forgotten Masterpieces).
  - Rewrote **31** Wikipedia-boilerplate lead hooks across flagship/top discovery dossiers, cleaned **54** malformed nested quote strings, and replaced generic Discovery Vault fallback blurbs with trimmed editorial hooks.
- **One Authoritative Manifest & 5 Automated C99 Acceptance Suites:**
  - All public metrics across `README.md`, `CHANGELOG.md`, `docs/V72_FINAL_AUDIT_AND_RELEASE.md`, and `curator-data/discovery_manifest.json` now match `schema_version: "7.2.0"` with zero stale counts.
  - Added [`tools/test_v72_final_polish.py`](tools/test_v72_final_polish.py) (**12 / 12 PASS**) verifying end-to-end Forgotten Masterpiece flow, Museum Back-stack restoration, `R2` shelf persistence, anti-repeat diversity, and memory budgets.

---

## Feature Status Matrix (Honest Implementation Disclosure)

| Feature | Status | Details & Evidence |
|---|---|---|
| **Offline-First `640×480` C99 Console OS** | **Implemented** | Native macOS (`frogui_real.dylib`) + R36HD MIPS32r2 (`frogui_libretro_mips.so`), 100% offline from SD card |
| **Supported Systems (9 Consoles + Ports)** | **Implemented** | NES, SNES, Mega Drive/Genesis, Master System, Game Gear, Sega 32X, Game Boy / GBC, GBA, Neo Geo Pocket Color + Ports (`6,120` catalog entries) |
| **First-Run Language Picker (EN / PT-BR)** | **Implemented** | Prompts on first boot when `curator_prefs.cfg` is absent; instant live switching in Settings (`LANG_EN=0`, `LANG_PT=1`) |
| **Language-Aware Default ROM Selection** | **Implemented** | English automatically launches Original (`USA`/World) ROMs across all `295` dual-ROM titles; PT-BR launches PT-BR translations; per-game override in *Version Explorer* |
| **Discovery Vault (3 Categories · 448 Games)** | **Implemented** | `v6_discovery.bin` v2 (`478.3 KiB` disk / `452.8 KiB` RAM): **`91` Certified** + **`320` Community** + **`183` Forgotten & Curious** (`16` controlled qualities, anti-viral dominance cap, `0` blockbuster leaks) |
| **Forgotten Masterpiece Guided Session (5 Stages)** | **Implemented** | `SCR_FM_SESSION` (`90` locally playable titles across all `9` consoles, verified Museum Connections with exact `B` Back restoration, `R2` Save to Shelf, `32`-game anti-repeat) |
| **Why People Love It & If You Love This, Try...** | **Implemented** | Controlled quality chips on `About` & `Opinions`; `14,339` documented + `13,068` algorithmic local links (`3,553` games) on `Related` |
| **Brazilian Memory Vault (TecToy & Locadoras)** | **Implemented** | **`74` gated titles** (`51` high + `23` medium confidence, `0` isolated single-tweet leaks) with full-bleed stage & Cartridge Display Tray |
| **Surprise Me — Mystery Cartridge** | **Implemented** | Connected to Discovery Vault with `32`-game anti-repeat ring (`12/12` unique verified), `R1` progressive extra clue, and full-bleed gameplay reveal |
| **Living Museum & Historical Timeline** | **Implemented** | 5-wing Grand Hall, `6,120`-game Archive, `29`-year Timeline (`1983–2008`) with Play Through History, `96` Series, Gaming Passport |
| **Curator Magazine (30 Bilingual Essays)** | **Implemented** | Featured Cover Stage, gameplay photography mastheads, playable cartridge strip, reading bookmarks, Attract Mode |
| **Curator Journeys (Guided Historical Routes)** | **Implemented** | `9` curated bilingual journeys (`51` playable stops) persisted in `#v1 user_journeys.tsv` |
| **Voz do Sofá (720 Community Cards)** | **Implemented** | `4` thematic tabs (`Gems 180`, `Humor 180`, `Brazil 180`, `Dev Stories 180`) preserving original language provenance (`EN/PT/JA/ES/FR`) |
| **Creators & Studios Hall (96 Entities)** | **Implemented** | `48` Creators + `48` Studios with `90 / 96` (`93.8%`) pre-baked official `.r565` logos & portraits and bidirectional Game Details links |
| **Secrets & Legends + Version Explorer** | **Implemented** | `277` games / `326` sourced entries (`VERIFIED_FACT` vs `UNCONFIRMED_DEBUNKED`, lazy-loaded `secrets_pack.bin`); cross-platform edition comparison |
| **Inside the Machine & Sound Museum** | **Implemented** | `10` hardware exhibits + real-time 16-bit PCM chiptune synthesizer (silent on entry, zero exit leak, Reduce Motion respected) |
| **Secondary Offline Museum Progression** | **Implemented** | `7` Archivist Ranks, `24` Milestones, `3` Rerollable Curatorial Missions, `5` Unlockable Collector Palettes (`user_progression.tsv`, zero locked games/exhibits, zero calendar streaks) |
| **Accessibility & Themes** | **Implemented** | Night, Warm Day Parchment, High Contrast (`#000000`), Large Text, Reduce Motion, Static Backgrounds, UI Sounds mute |
| **On-Device Offline Neural Network (`8.38M` PLE TinyLM)** | **Implemented** | 4-bit quantized C99 Gemma-PLE transformer (`4.53 MiB` mmap + `1.72 MiB` RAM), async background `pthread`, verified live on physical R36HD MIPS32r2 (`27.1–27.8s` live generation, zero UI freeze) |
| **Hybrid `Claude Fable 5.2` Reaction Pack (`FBL1`)** | **Implemented** | `32,419` curated zero-template PT-BR/EN reactions (`3.40 MiB` mmap, `0 KB` heap RAM, `< 0.05 ms` lookup) with automatic fallback to `8.38M` TinyLM |
| **Estúdio IA Offline (`v8_vectors.bin`)** | **Implemented** | 4-tab studio (`Humor & Estilo` 21 chips, `Misturar` 128-dim graph+functional mashup, `Trocar Console`, `Amigo IA`) + Home precomputed next-game card |
| **Direct USB-C Live Mirror (`curator_mac_usb.ko`)** | **Implemented** | Raw CDC-NCM USB-C live 640×480 screen mirroring (up to `25.7 FPS`), remote controller injection, and shell diagnostics verified on physical R36HD hardware |

---

## Architecture & Performance Benchmarks

All measurements below were recorded directly by our 5 automated C99 telemetry suites on the compiled **v7.2.0** native macOS library (`frogui_real.dylib`). **Physical HiChip HC16xx MIPS32r2 timings are not extrapolated from macOS host numbers** and should be profiled directly on R36HD hardware.

- **Binary Storage:** `curator_store.cdb3` (`55 MB` lazy-loaded dossiers + `CSX1` instant search), `journeys_pack.bin` (`15 KiB`) + `hardware_pack.bin` (`11 KiB`) (`36.9 KiB` resident CSP1), lazy `secrets_pack.bin` (`131 KiB` on demand), `v6_voices.bin` (`247 KiB`), `v6_entities.bin` (`44 KiB`), `v6_discovery.bin` v2 (`478.3 KiB` disk / `452.8 KiB` RAM).
- **Tracked Frontend Memory Footprint:**
  - Cold boot: **`2.80 MiB`** (`2,933,014 B`)
  - Forgotten Masterpiece full 5-stage session + Museum wing round-trip: **`3.73 MiB`** (`3,911,896 B`)
  - 10-stage full-app stress suite (`test_console_overhaul.py`): **`4.06 MiB` peak** (under the `4.30 MiB` R36HD tracked pool cap; `PEAK Covers = 1,508 KiB <= 1,536 KiB`; **`0` PNG decode fallbacks** — 100% pre-baked `.r565`).
- **Frame Timing (macOS C99 host preview):** **`0.50–0.80 ms`** (`496–800 us`) average across all screens (`0.77 ms` average across the Forgotten Masterpiece session). On physical R36HD hardware, Settings exposes *Reduce Motion* and *Static Backgrounds*.
- **Automated C99 Verification (5 / 5 Suites PASS):**
  - `tools/test_v72_final_polish.py`: **12 / 12 PASS**
  - `tools/test_v61_discovery_eval.py`: **PASS** (`112` diverse games across `10` cohorts, `0` blockbuster leaks, `0` CJK tofu, `12/12` Mystery anti-repeat)
  - `tools/test_v6_vertical_slice.py`: **23 / 23 PASS**
  - `tools/test_v56_features.py`: **21 / 21 PASS**
  - `tools/test_console_overhaul.py`: **10 / 10 PASS**

---

## Knowledge Database Distribution & Offline Verification

The complete redistributable knowledge database is versioned directly in [`curator-data/`](curator-data/) with SHA-256 integrity hashes in [`curator-data/discovery_manifest.json`](curator-data/discovery_manifest.json) (`schema_version: "7.2.0"`) — **no AI keys, X API credits, or ROM scraping are needed to use or rebuild Curator OS**:

- **Included (Open / Redistributable):** `catalog.tsv` (`6,120` games), `deep_dossiers.json` (`6,120` bilingual dossiers), `community_insights.json` (`5,220` structured insights with `source_post_id` attribution and original bilingual editorial summaries — zero restricted verbatim third-party social dumps), `hidden_gems_radar.json` (`448` discoveries across 3 categories + `90` Forgotten Masterpieces), `brazil_memory_shelf.json` (`74` verified titles), `relations_v21.json` (`14,339` edges), `entities_v6.json` (`96` creators & studios), `voices_v6.json` (`720` cards), `secrets_legends.json` (`326` sourced entries), `curator_journeys.json` (`9` journeys), `exhibitions.tsv` (`30` essays), `verified_opinions.json`, `gallery_manifest.json`, and `entity_art_attribution.json`.
- **Never Included in GitHub:** ROMs, BIOS files, API credentials, private caches, `.sqlite3`, pre-baked `.r565` binaries, compiled `.so`/`.dylib`/`.ko` binaries, or raw verbatim social exports.

### Verify Database Integrity & Rebuild Offline Packs

```bash
# 1. Verify all 18 SHA-256 hashes in curator-data/discovery_manifest.json
python3 - <<'PY'
import hashlib, json
from pathlib import Path
m = json.loads(Path("curator-data/discovery_manifest.json").read_text())
for name, info in m["files"].items():
    h = hashlib.sha256((Path("curator-data") / name).read_bytes()).hexdigest()
    assert h == info["sha256"], f"Mismatch on {name}"
print(f"Verified {len(m['files'])} files cleanly (schema {m['schema_version']})")
PY

# 2. Rebuild offline CDB3 & discovery packs (zero API calls)
python3 curator_store_v3.py
python3 tools/build_discovery_engine.py

# 3. Compile Curator OS for macOS + R36HD MIPS32r2 + USB kernel module
./build_curator.sh both

# 4. Run all 5 automated C99 regression & acceptance suites
python3 tools/test_v72_final_polish.py
python3 tools/test_v61_discovery_eval.py
python3 tools/test_v6_vertical_slice.py
python3 tools/test_v56_features.py
python3 tools/test_console_overhaul.py

# 5. Launch R36HD Studio live interactive web preview (http://localhost:8765)
python3 server.py --port 8765
```

---

## Hardware Compatibility & Installation (R36HD / TreeFrogUI)

1. Build the MIPS32r2 frontend: `./build_curator.sh mips` → produces `build/frogui_libretro_mips.so`.
2. Copy compiled offline packs (`curator_store.cdb3`, `journeys_pack.bin`, `hardware_pack.bin`, `secrets_pack.bin`, `v6_voices.bin`, `v6_entities.bin`, `v6_discovery.bin`) and your locally baked `r565/` media into `/mnt/sdcard/frogui/curator/`.
3. Deploy `frogui_libretro_mips.so` to your R36HD SD card alongside your own legally owned ROMs.
4. On first boot, select **English** or **Português (Brasil)** in the First-Run Language Picker and explore.

---

## Documentation & Audits

- [`docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md`](docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md) — Blind 2,000-output C99 head-to-head benchmark (`8.38M` vs `15.42M` PLE-Heavy)
- [`docs/RA_ARCHITECTURE_ADR.md`](docs/RA_ARCHITECTURE_ADR.md) — Offline-first RetroAchievements architecture decision record
- [`docs/V72_FINAL_AUDIT_AND_RELEASE.md`](docs/V72_FINAL_AUDIT_AND_RELEASE.md) — v7.2.0 final audit, Forgotten Masterpiece session architecture, 5-suite test matrix & honest limitations
- [`docs/V7_VISUAL_AUDIT.md`](docs/V7_VISUAL_AUDIT.md) — Evidence-based BEFORE visual critique across 13 native screens
- [`docs/V7_ART_DIRECTION_AND_DESIGN_SYSTEM.md`](docs/V7_ART_DIRECTION_AND_DESIGN_SYSTEM.md) — Three art-direction explorations & final Living Cartridge Museum design system
- [`docs/V7_DISCOVERY_FUNNEL_AUDIT.md`](docs/V7_DISCOVERY_FUNNEL_AUDIT.md) — Exact 6,120-game funnel drop-off analysis
- [`docs/V7_BEFORE_AFTER_EVALUATION.md`](docs/V7_BEFORE_AFTER_EVALUATION.md) — BEFORE vs AFTER visual, performance, and regression report
- [`docs/V7_X_RESEARCH_OPPORTUNITIES.md`](docs/V7_X_RESEARCH_OPPORTUNITIES.md) — Borderline candidate research plan & budget audit
- [`docs/V61_EDITORIAL_PROVENANCE.md`](docs/V61_EDITORIAL_PROVENANCE.md) — Data provenance, licensing, and evidence separation standards
- [`CHANGELOG.md`](CHANGELOG.md) — Version history

---

## Contributing

Contributions to bilingual essays, verified regional/Brazilian gaming histories, creator/studio attributions, or C99 visual polish are welcome. Keep all manually curated dossiers protected, never commit copyrighted ROMs/BIOS/keys/raw social scrapes, and run `./build_curator.sh both` plus all 5 regression suites before opening a pull request.
