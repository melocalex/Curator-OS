# Changelog

All notable changes to **Curator OS** and **R36HD Studio** are documented here. All performance numbers distinguish real HiChip HC16xx MIPS32r2 R36HD hardware telemetry from macOS Studio preview measurements.

## [v7.5.0] — 2026-12-14

### Copiloto IA Offline (`8.38M` Natural + `38.4K` Fable 5.2), Vitrine Dinâmica, Segurança do Studio & CI

- **On-Device Offline `8.38M` Natural PLE TinyLM (`tools/esp32_ai_llm.h`, `tools/curator_couch_llm.h`, `tools/train_couch_llm_natural.py`):**
  - Vendored MIT-licensed `slvDev/esp32-ai` Gemma-style Per-Layer Embeddings (PLE) 4-bit group-32 quantized C99 runtime (`d_model=256, 6 layers, 8 heads, ffn=640, ple_dim=96, vocab=4096`), `mmap`-backed from SD (`4.51 MiB` weights + `23.0 KiB` `CTK1` tokenizer + `1.72 MiB` fixed scratch RAM).
  - Retrained on `74,570` zero-encyclopedia-copy natural PT-BR & EN gamer reactions (`4 epochs`, final `loss=0.1123`), eliminating stiff dossier/Wikipedia echoing while preserving entity fidelity across `<START>`, `<QUIET>`, `<LIFE>`, `<BOSS>`, `<ZONE>`, `<ACH>`, and `<NEXT>`.
  - Verified via blind 2,000-output head-to-head benchmark ([`docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md`](docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md)) that **`8.38M` beat `15.42M` PLE-Heavy** on identical data (`loss 0.0862` vs `0.0949`, score `6.60/10` vs `6.55/10`, `1.49×` faster, `1.84×` smaller).
  - Verified live on physical **R36HD (`HiChip HC16xx MIPS 74Kc V4.12`, `589.82 BogoMIPS`)**: non-blocking background `pthread` generates live neural responses in **`27.1–27.8 s`** with zero UI freeze (`153 ms` on macOS arm64 C99 host).
- **Hybrid `Claude Fable 5.2` Curated Binary Pack (`tools/distill_couch_fable.py`, `tools/distill_fable_missing_starts.py`, `tools/build_fable_pack.py`, `curator_fable_pack.bin` `4.16 MiB`):**
  - Expanded to **`38,400` validated reactions** (`38,398` unique strings, `70,811` FNV-1a keys with runtime `%.40s` title aliasing, `0 KB` heap RAM, **`< 0.05 ms` lookup**), achieving **`99.90%` PT-BR (`6,114/6,120`)** and **`99.79%` EN (`6,107/6,120`)** instant `<START>` coverage across the entire catalog, seamlessly falling back to the `8.38M` natural neural net for unseen live events.
- **Auto-Rotating Home Classics Showcase, Separate `Volte a jogar` Shelf & UI Polish (`curator-os/curator_v5_home.h`, `curator_os.c`, `curator_model.h`, `curator_v8_oracle.h`):**
  - Separated the Home Hero Spotlight into a pure 3-console rotating Classics carousel (8-second smooth auto-advance with bottom progress bar, pausing on any input and under Reduce Motion) and moved **`Volte a jogar` / `Continue Playing`** into its own dedicated row below `Explorar`.
  - Eagerly preloaded Home pick thumbnails (`0` dark flash after game exit), persisted `boot_seed` in `prefs.cfg` so offline R36HD boots rotate fresh classics even without RTC/NTP, sanitized raw Libretro DB `?` suffixes in `gm_dev()`, and fixed Estúdio IA PT-BR diacritics, singular `"1 tag"` pluralization, and quote clipping.
- **R36HD Studio Security Hardening, Simulator Lock Fix & Repo Hygiene (`server.py`, `emulator.py`, `tests/test_server.py`, `scripts/bootstrap.sh`, `.github/workflows/ci.yml`):**
  - Fixed 3 high-priority security issues in `server.py`: strict `Content-Type: application/json` + `Origin`/`Host`/`Sec-Fetch-Site` checks blocking CSRF & DNS rebinding on all `POST`/WebSocket endpoints; `Path.resolve()` + `is_relative_to()` path-traversal protection on `/api/rom`, `/api/bios`, `/api/cover`, `/api/eject`; `safe_json_for_script()` escaping `</script>` XSS in `/emu-frame` + removed `cheevos_password` injection.
  - Fixed `emulator.py` `FROGUI_LOCK` session preemption so reloading or opening a second browser tab never black-screens the live simulator.
  - Removed all hardcoded `/Users/alex/...` paths across 28 tracked files (using `Path(__file__)` + `CURATOR_SD_ROOT`), removed 6 dead unreferenced C headers (`curator_art.h`, `curator_cdb.h`, `curator_db.h`, `curator_v4_*.h`), added pinned `scripts/bootstrap.sh`, fixed `.gitignore` (`*.md`), added GitHub Actions CI (`pytest` + `py_compile` + Linux `-Wall -Wextra`), and streamlined `README.md` + `VERSION` (`7.5.0`).
  - Automated acceptance: **`21/21` `pytest tests`**, **`7/7` `test_ra_integration.py`**, **`18/18` `test_v72_final_polish.py`** (`cold=2.44 MiB`, `peak=3.57 MiB`, `avg=348 us`, `png=0`), and **`curator_mac_usb.ko` ABI gate PASS**.

## [v7.4.1] — 2026-12-13

### Crisp Box-Art Covers

- **No fractional resampling of box art (`res_blit_contained_ex`, `curator_model.h`):** covers were drawn by stretching the baked card (e.g. `105×150` → `120×172` in the Forgotten Masterpiece Reveal) with bilinear filtering, which blurred them and turned the RGB565 dither into grain. Box-art covers now draw `1:1` centred in their slot when the fit is between `0.9×` and `1.5×` (cropping a few edge pixels when slightly larger), use exact whole-factor pixel doubling at `2×`+, and keep smooth filtering only outside those ranges.
- Applies to box art only (shelves, Forgotten Masterpiece, Mystery Cartridge, Game Details hero, console preview). Gameplay screenshots, creator portraits and gallery images keep filling their boxes.
- Trade-off: some covers appear slightly smaller inside larger slots. Re-baking `card` variants closer to the largest slot (~`136×180`) would make them both sharp and full-size.

## [v7.4.0] — 2026-12-13

### Console Cursor & Keys, Night Legibility, No Repeated Information + Render/IO Performance

- **One selection cursor everywhere (`curator_draw.h`):** the stepped corner brackets, the `▶` menu triangle and the decorative gold bracket frames around covers are gone. Every focusable item now uses a single rounded 3 px ring (4 px in High Contrast) floating 2 px outside the item, painted after the screen and again after overlays so neighbours can never cut through it. It snaps in over 4 frames when focus jumps to another item (off under Reduce Motion).
- **Real buttons again:** primary / secondary actions (Play, Favorite, Learn the story, modal actions, console toolbar `L2 / Filter / Sort / SEL`, Museum wing portals) render as solid keys with a bottom lip instead of floating text.
- **Night palette spacing:** canvas / surface / raised / separator tiers spaced ~20 levels apart so cards, tiles and keys stay visible. Worst-case contrast on `raised`: text 10.7:1, text2 6.5:1, accent 6.8:1, focus 8.2:1.
- **Aligned grids:** Archive and Home shelves give every game the same tile and the same title type role (no lift, no font-size jump on focus); Archive's double selector removed.
- **No repeated information:** Home hero pick strip no longer repeats the featured title; Exhibitions preview shows the teaser and cited-game count while compact rows carry category, era and title; Spotlight no longer shows the same screenshot twice.
- **Wasted rows fixed:** visible-row math counted a trailing gap and dropped the last row in ~18 lists (`fit_rows()`); e.g. Creator detail now shows 4 games instead of 3.
- **Performance (macOS sim verified, device timing not yet measured):**
  - Stage backdrop inner loop: per-call column tables, zero per-pixel integer division (byte-identical output).
  - `blend565` on packed RGB565 (2 multiplies, constant-colour fills 1 multiply per pixel).
  - Large modals skip rendering the hidden screen behind them (flat dimmed margin), removing a full screen render + 307,200-px blend per frame and the hero-image slot contention.
  - Table-driven CRC32; sorted id index for `cdb3_find_id` (binary search, 12 KiB); integer `isqrt` for rounded corners.
  - Series and Sound Museum redraw at 30 Hz and only while something moves; USB mirror copy only while the bridge is running (Linux path, compile-verified).
  - What-to-Play no longer preloads 3 unused dossiers per reroll.

## [v7.3.0] — 2026-12-13

### Offline-First RetroAchievements (`2,501` Verified Games + MIPS32r2 In-Game Pop-Ups), Cartridge Shelf Visual Overhaul (`design/estante-de-cartuchos`) & Dossier Polish

- **Offline-First RetroAchievements Integration (`docs/RA_ARCHITECTURE_ADR.md`, `tools/build_ra_index.py`, `tools/ra_hash_bridge.c`, `tools/ra_runner.c`, `tools/curator_ra_proxy.c`, `ra_service.py`, `curator-os/curator_v7_ra.h`):**
  - Integrated upstream MIT-licensed `RetroAchievements/rcheevos` (`v12.5`) strictly in **Casual mode (`h=0`)** with honest client identity `CuratorOS-Studio/7.3` (zero RetroArch impersonation, zero GPL code, zero plaintext password persistence, `chmod 0600` connect tokens in R36HD Studio).
  - Hashed all **6,037 Original + 355 PT-BR ROMs (`6,392` files)** from the physical R36HD SD card using official `rc_hash` (extracting `.zip` payloads, never hashing containers) against `8,508` official RA hashes: **`2,501` verified official achievement sets** (`2,485` R36HD core-compatible + `16` NGPC via Studio; `53` PT-BR hashes supported; `203` PT-BR variants flagged with verified Original available; `310` requiring a different ROM revision), compiled into compact `ra_index.bin` (`54.9 KiB`, O(log N) lookup).
  - Built **Transparent Libretro Proxy Core (`curator_ra_proxy_libretro.so`, `477 KiB` MIPS32r2 + `.dylib` macOS)** enabling real **60 FPS RGB565 golden trophy achievement pop-ups directly inside games offline on R36HD** without modifying stock `picoarch`, recording crash-safe SHA-256 checksummed `LOCAL_PENDING` Casual unlocks to `ra_pending_awards.tsv` for official 14-day Casual sync in **R36HD Studio** (`server.py`, `emulator.py`, `static/index.html` RetroAchievements tab).
  - Added dedicated **`Achievements` / `Conquistas`** Library tab (`sub_tab == 5`), per-console `RA` filter & badge, Game Details `About` & `More` RA cards with explicit PT-BR vs Original hash notices and per-game core switcher, separate Passport RA summary, and Settings Casual toggle.
- **Visual Consistency Overhaul (`design/estante-de-cartuchos` merged cleanly):**
  - Integrated playable 3-slot Home discovery selection with `[START]` rotation, unified colored controller action prompts (`A Play` / `Y Game details` / `B Back`), cartridge selection brackets across Home/Vault/Library/Museum, and D-pad Museum wing navigation.
- **Live QA Polish & Dossier Restructure (`curator_draw.h`, `curator_model.h`, `curator_layout.h`, `curator_v5_details.h`, `curator_store_v3.py`, `tools/build_v6_packs.py`, `tools/fix_duplicate_boxarts.py`):**
  - Restructured all `6,120` dossiers into clean `Story` / `Gameplay` / `Development` / `Sound & Music` / `Around the World` / `Legacy` sections with AI-boilerplate scrubbing and cross-section deduplication; fixed vertical scroll clipping, Day-mode readability scrims, `1,108` exact per-console box arts (`425 -> 8` cross-console collisions), and `Voz do Sofá` filtering (`585` verified cards).
- **Verification & Builds:** Built macOS (`frogui_real.dylib` `931K`, `curator_ra_proxy_libretro.dylib` `352K`) + R36HD MIPS32r2 (`frogui_libretro_mips.so` `1.7M`, `curator_ra_proxy_libretro.so` `477K`, `curator_usb_bridge_mips` `32K`, `curator_mac_usb.ko` `10K` ABI gate PASS); passed **all 6 automated suites (`79/79` checks)**: `test_v72_final_polish.py` (**18/18**), `test_ra_integration.py` (**7/7**), `test_v61_discovery_eval.py` (**PASS**), `test_v6_vertical_slice.py` (**23/23**), `test_v56_features.py` (**21/21**), `test_console_overhaul.py` (**10/10**); cold boot `2.53 MiB`, stress peak `4.09 MiB <= 4.30 MiB`, `0` PNG fallbacks.

## [v7.2.0] — 2026-12-13

### Final Polish & Experience Integration — 5-Stage `FORGOTTEN MASTERPIECE` Guided Discovery Session & Zero-Leak Audit

- **5-Stage `FORGOTTEN MASTERPIECE` Guided Discovery Session (`curator-os/curator_v7_session.h`, `curator-os/curator_v6_discovery.h`, `curator-os/curator_os.c`, `tools/build_discovery_engine.py`):**
  - Added an offline mood-specific adapter (`cat_mask |= 8`) reusing the existing Discovery Engine (zero second algorithm, zero new top-level tabs) to surface **90 locally playable Forgotten Masterpieces** balanced across **all 9 consoles** (`32x, SMS, gb, gba, gg, nes, ngpc, sega, snes`) with verified gameplay art and clean bilingual editorial hooks (`v6_discovery.bin` `478.3 KiB` disk / `452.8 KiB` RAM).
  - Implemented `SCR_FM_SESSION` accessible directly from Discovery Vault (`START · Masterpiece`) with 5 progressive stages: **Stage 1 Invitation** (+ inline *How Curator Chooses*), **Stage 2 The Reveal** (rare-cartridge vitrine, concise hook, player praise, evidence strength), **Stage 3 Why It Matters** (2-column magazine spread separating gameplay craft, historical dossier blocks, community perspective, and verified trivia/secrets), **Stage 4 Museum Connections** (real Studio Hall, Creator Hall, Timeline Year, Related Games, Magazine, Version Explorer, and Sound Museum links with exact `[B]` Back restoration at `0 B` extra `NavState` footprint), and **Stage 5 Play or Continue Exploring** (`Play Now`, `[R2]` Save to Shelf, Enter Museum, `[SELECT]` Next Masterpiece with `32`-game anti-repeat).
- **Editorial & Blockbuster Integrity Audit (`curator-data/deep_dossiers.json`, `tools/build_discovery_engine.py`, `curator_store.cdb3`):**
  - Aligned `CANONICAL_BLOCKBUSTER_IDS` to exact `catalog.tsv` short IDs and fixed hyphenated `Pokemon - ...` regex filtering → **`0` household blockbuster leaks** verified across all `448` Discovery Vault titles (`91` Certified Hidden Gems, `320` Community Discoveries, `183` Forgotten & Curious, `90` Forgotten Masterpieces; `74` Brazilian Memory Vault).
  - Rewrote **31** Wikipedia-boilerplate lead hooks (`hook_en` / `hook_pt`), cleaned **54** malformed nested quote strings, and fixed `why_play_en`/`why_play_pt` to trim real editorial hooks cleanly instead of falling back to generic templates.
- **Unified Authoritative Manifest & Verification (`docs/V72_FINAL_AUDIT_AND_RELEASE.md`, `tools/test_v72_final_polish.py`, `docs/screenshots/v72_final/`):**
  - Synchronized all public counts across `README.md`, `CHANGELOG.md`, `docs/V72_FINAL_AUDIT_AND_RELEASE.md`, and `curator-data/discovery_manifest.json` (`schema_version: "7.2.0"`).
  - Built macOS (`914 KB`) + R36HD MIPS32r2 (`1.7 MB`) + `curator_mac_usb.ko` (ABI gate PASS); passed **all 5 automated C99 suites** (`test_v72_final_polish.py` **12/12**, `test_v61_discovery_eval.py` **PASS**, `test_v6_vertical_slice.py` **23/23**, `test_v56_features.py` **21/21**, `test_console_overhaul.py` **10/10**; `cold=2.80 MiB`, `session_peak=3.73 MiB`, `stress_peak=4.06 MiB <= 4.30 MiB`, `0` PNG fallbacks, `0` CJK tofu) and visually verified all `14` native `640×480` captures in `docs/screenshots/v72_final/`.

## [v7.1] — 2026-12-13

### Targeted X Research Wave 2 (`112` Certified Gems) & Offline Museum Progression (Ranks, 24 Milestones, Missions & 5 Collector Themes)

- **Targeted X Research Wave 2 (`tools/dossier_pipeline/run_x_wave2_borderline.py`, `tools/dossier_pipeline/translate_x_posts_batch.py`, `tools/build_discovery_engine.py`, `tools/build_v6_packs.py`):**
  - Queried all `274` borderline candidates on X (`EN/PT/JA/ES/FR` alias & original-title queries, `max_results=15`): **`134 / 274` games (`48.9%`)** recovered `+385` brand-new posts (`\$6.22`), translated and noise-filtered via Anthropic Haiku 5.5 Batch (`+482` real gaming posts, `53` off-topic filtered, `\$0.1703`).
  - **Discovery Coverage Jump:** Structured insights `4,747 -> 5,220` (`1,934` games), **Certified Hidden Gems `78 -> 112` (`+43.6%`)**, Forgotten & Curious `184 -> 191`, **Brazilian Memory Vault `63 -> 74`** (`51` high-confidence), `v6_discovery.bin` (`464.0 KiB` / `438.4 KiB` RAM), `v6_voices.bin` (`246.7 KiB`).
  - Added automatic CJK/emoji scrubbing in `_smart_trim()` guaranteeing `0` font tofu leaks across all bilingual discovery strings.
- **100% Offline Museum Progression & Collector Rewards (`curator-os/curator_v7_progression.h`, `curator-os/curator_tokens.h`, `curator-os/curator_editorial_ui.h`, `curator-os/curator_v5_museum.h`, `curator-os/curator_os.c`):**
  - **Curator XP & 7 Archivist Ranks:** Real deterministic XP from playtime, finished games, Discovery Vault & Brazil Vault play, Passport stamps, Curator Magazine essays, Journeys, Journal notes, Mystery Cartridge reveals, and completed Missions (*Visitor → Living Legend*), persisted in `#v1 user_progression.tsv`.
  - **24 Handcrafted Museum Milestones:** Genuine retro-gaming milestones (*First Cartridge*, *Vault Diver*, *Certified Taste*, *Friday Rental Night*, *Child of TecToy*, *Time Traveler*, *Console Collector*, *Mystery Gambler*, *Cover to Cover*, *Journey Master*, *The Critic*, etc.) with subtle `◆` unlock toasts.
  - **3 Interactive Offline Curatorial Missions:** Displayed in **Journal & Passport Tab 3 (`Missions & Trophies`)**; press `A` to jump straight to that unplayed Certified Gem, Brazilian Classic, Magazine Essay, or Mystery Cartridge, or `SELECT` to reroll anytime (zero broken wall-clock daily streaks on RTC-less R36HD hardware).
  - **5 Unlockable Collector Palettes:** Ranks 2–6 unlock full console themes (*Famicom Crimson & Gold*, *Super Famicom 4-Color*, *Mega Drive Midnight Brass*, *TecToy Brazil Edition*, *Museum Emerald & Brass*) selectable in Settings → Accent Theme while keeping all games and Museum wings 100% unlocked from day 1.
- **Verification & Build:** Built macOS (`881 KB`) + R36HD MIPS32r2 (`1.7 MB`) + `curator_mac_usb.ko` (ABI gate PASS); passed **all 4 regression suites** (`test_v61_discovery_eval.py` PASS, `test_v6_vertical_slice.py` 23/23, `test_v56_features.py` 21/21, `test_console_overhaul.py` 10/10, `PEAK=4.04 MiB`, `0` PNG fallbacks, `0` CJK tofu) and visually verified `18..21` native `640×480` captures.

## [v7.0] — 2026-12-12

### The Living Cartridge Museum & 3-Category Discovery Vault (`76 -> 453` Games)

- **Discovery Funnel Audit & 3-Category Engine Rebuild (`tools/build_discovery_engine.py`, `v6_discovery.bin` v2 `453.8 KiB` / `428.2 KiB` RAM):**
  - Audited why v6.1 qualified only `76` games ([`docs/V7_DISCOVERY_FUNNEL_AUDIT.md`](docs/V7_DISCOVERY_FUNNEL_AUDIT.md)), replaced blanket franchise regex bans with release-level `CANONICAL_BLOCKBUSTER_IDS` + `MASS_LICENSE_NOISE_RE`, and expanded controlled qualities to **16 bits** (`uint16_t`: added `tight_arcade_feel` and `standout_port`).
  - Expanded coverage from `76` to **453 unique discoveries** across **all 9 consoles** and **all 3 decades** split into 3 honest categories: **Certified Hidden Gems (`78`)**, **Community Discoveries (`322`)** with transparent voice-count labeling (`MULTIPLE VOICES` vs `1 DETAILED VOICE`), and **Forgotten & Curious (`184`)**, plus **`13,068`** algorithmic *"If You Love This, Try..."* links across `3,546` games (`0` popular blockbuster leaks, `0` unsupported explanations, `0` CJK tofu).
  - Exported ranked borderline X research plan (`275` candidates, top `150` estimated at `\$2.25` — `\$0.00` spent) to [`docs/V7_X_RESEARCH_OPPORTUNITIES.md`](docs/V7_X_RESEARCH_OPPORTUNITIES.md).
- **Art Direction & Living Cartridge Museum Visual Redesign (`curator_draw.h`, `curator_model.h`, `curator_os.c`, `curator_v5_home.h`, `curator_v5_details.h`, `curator_v5_museum.h`, `curator_v6_discovery.h`, `curator_v6_hub.h`, `curator_discover_ui.h`):**
  - Wired `19,211` pre-baked `.r565` gameplay screenshots (`6,071 / 6,097` console games = `99.57%`) into full-bleed `draw_game_stage_backdrop()` (`gal_f`, smooth seamless directional veil + 6-frame `g_stage_fade` crossfade) and `draw_game_cover()` (`gal_t` fallback), eliminating blank gray boxes across Archive, Timeline (`8/8` visible in 1983–84), Library (`16/16` matched console thumbnails), Discovery Vault, Brazil Vault, Voices, Exhibitions, and Game Details.
  - Enabled **Dual-Font Console + Print Magazine Typography** (`font_load_dual("SourceSans3-Regular.ttf", "ChakraPetch-Bold.ttf")`) at `0 B` extra RAM and added brass museum vitrine corner brackets (`draw_brass_brackets`).
  - Redesigned **Home** (full-bleed hero + 3 first-viewport portals: *Discovery Vault*, *Living Museum*, *Mystery Cartridge*; suppressed duplicate 1-card Recent row), **Discovery Vault** & **Brazilian Memory Vault** (full-width `640×258` gameplay spotlight + sliding 5-cartridge horizontal **Cartridge Display Tray**), **Museum Grand Hall** (5-wing entrance bar), **Curator Magazine** (Featured Cover Stage + gameplay photography article mastheads), and **Mystery Cartridge** (`R1` progressive extra-evidence clue + full-bleed gameplay reveal).
- **Language-Aware Default ROM Selection (`curator_model.h`, `curator_os.c`, `curator_discover_ui.h`):**
  - Selecting **English (`LANG_EN`)** now automatically defaults all `295` dual-ROM games to their **Original (English/World)** ROM (`orig_path`, e.g., `Chrono Trigger (USA).zip`) while gracefully falling back to `ptbr_path` only on Brazil-only exclusives (e.g., TecToy's *Mônica no Castelo do Dragão*), and selecting **Português (Brasil) (`LANG_PT`)** automatically defaults to the PT-BR ROM (`ptbr_path`). Per-game overrides in *Version Explorer* (`←/→`) remain preserved in both languages.
- **Verification & Documentation:**
  - Wrote [`docs/V7_VISUAL_AUDIT.md`](docs/V7_VISUAL_AUDIT.md), [`docs/V7_ART_DIRECTION_AND_DESIGN_SYSTEM.md`](docs/V7_ART_DIRECTION_AND_DESIGN_SYSTEM.md), [`docs/V7_BEFORE_AFTER_EVALUATION.md`](docs/V7_BEFORE_AFTER_EVALUATION.md), updated English [`README.md`](README.md), and captured 13 BEFORE + 17 AFTER native `640×480` screenshots (`docs/screenshots/v7_before/`, `docs/screenshots/v7_after/`).
  - Built macOS (`831 KB`) + R36HD MIPS32r2 (`1.6 MB`) + `curator_mac_usb.ko` (ABI gate PASS) and passed **all 4 regression suites**: `test_v61_discovery_eval.py` (113 games, **PASS**), `test_v6_vertical_slice.py` (**23/23**), `test_v56_features.py` (**21/21**), `test_console_overhaul.py` (**10/10**), `avg_frame=514 us` (`0.51 ms`), `own=3.65 MiB` (`4.03 MiB` peak), `0` PNG fallbacks.

## [v6.1] — 2026-12-12

### Community-Driven Discovery Engine, First-Run Language Picker & 99.57% Screenshot Coverage (19,211 Verified Images)

- **First-Run Language Picker (`curator-os/curator_v6_discovery.h`, `curator-os/curator_tokens.h`, `curator-os/curator_os.c`):**
  - Automatically prompts new users on first launch (when `curator_prefs.cfg` does not exist yet) to select **English** or **Português (Brasil)** via D-Pad/L/R + `A`, persisting `language` and `first_boot_done=1` atomically to SD.
- **Deterministic Offline Discovery Engine (`tools/build_discovery_engine.py`, `v6_discovery.bin` CSP1 `kind=6`, `289.9 KiB` / `273.2 KiB` RAM / `2.26 ms` load):**
  - Extracted **4,747 deduplicated structured community insights** across **1,922 games** (`curator-data/community_insights.json`) with exact game IDs, original language codes (`EN/PT/JA/ES/FR`), real `source_post_id` & permalinks, **14 controlled discoverable qualities**, and compliant original bilingual editorial summaries (zero verbatim redistribution of restricted third-party social posts on GitHub).
  - Normalized 281 lowercase tags in `curator-data/secrets_legends.json` to uppercase `VERIFIED_FACT` / `UNCONFIRMED_DEBUNKED`, expanding `secrets_pack.bin` to `277` games / `326` entries (automatically lazy-loaded on demand to keep resident `csp_bytes` at `36.0 KiB < 64 KiB`).
  - Published SHA-256 versioned distribution manifest ([`curator-data/discovery_manifest.json`](curator-data/discovery_manifest.json)).
- **Five Connected `640×480` Discovery Experiences (`curator-os/curator_v6_discovery.h`, `curator_v5_details.h`, `curator_discover_ui.h`, `curator_v5_home.h`, `curator_v5_museum.h`):**
  - **A. Hidden Gems Radar (`SCR_RADAR`):** 76 qualified overlooked gems (`10 high`, `66 medium`, `0` household blockbuster false positives, anti-viral dominance cap: `1` viral `5,000`-like post `33.70` vs. `10` independent recs `89.72`), 7 controlled-quality filter tabs, *"Why should I play this?"* showcase, confidence badge, evidence basis, direct Play & Dossier actions.
  - **B. Why People Love It (`SCR_DETAILS` `About` & `Opinions`):** Controlled quality chips (`comm_qual_mask` vs. `edit_qual_mask`) and community synthesis cleanly separated from historical narrative and press reviews.
  - **C. If You Love This, Try... (`SCR_DETAILS` `Related`):** Combines `14,339` documented relations with `8,560` algorithmic shared-quality local recommendations across `2,540` games, explicitly distinguishing `Documented` vs. `If you love this · Algorithmic match`.
  - **D. The Brazilian Memory Shelf (`SCR_BRAZIL_SHELF`):** 63 gated titles celebrating TecToy, rental-shop classics, and multi-voice Brazilian memories (`0` single-isolated-PT-tweet leaks).
  - **E. Surprise Me — Hidden Gem Edition (`Mystery Cartridge`):** Connected to Hidden Gems Radar with a 32-game anti-repeat ring buffer (`12/12` unique draws verified) and controlled quality + masked editorial clues before reveal.
- **Massive Screenshot Harvest (`tools/harvest_screenshots.py`, `curator-data/gallery_manifest.json`):**
  - Raised verified screenshot coverage from `1,358` (`22.3%`) to **6,071 / 6,097 console games (`99.57%`)** — **19,211 perceptually deduplicated (`64-bit aHash`) screenshots** (`6,001` with `>=2`, `4,472` with `>=3`, `2,667` with `4`), including **1,291 real gameplay captures** from headless emulation of 550 unmatched local ROMs.
  - Increased baked official `.r565` entity logos & creator portraits from `76` to **90 / 96 (`93.8%`)**.
- **Verification & Documentation:**
  - Wrote full English [`README.md`](README.md) (explicit Implemented / Experimental / Planned matrix + SHA-256 database verification), [`docs/V61_DISCOVERY_DATAFLOW_AUDIT.md`](docs/V61_DISCOVERY_DATAFLOW_AUDIT.md), [`docs/V61_EVALUATION_REPORT.md`](docs/V61_EVALUATION_REPORT.md), and [`docs/V61_EDITORIAL_PROVENANCE.md`](docs/V61_EDITORIAL_PROVENANCE.md).
  - Passed **all 4 automated suites**: `test_v61_discovery_eval.py` (111 diverse games, **PASS**), `test_console_overhaul.py` (**10/10**), `test_v56_features.py` (**21/21**), `test_v6_vertical_slice.py` (**23/23**), with `own=2.68–3.72 MiB`, `csp=36.0 KiB`, and `0` PNG fallbacks.

## [v6.0] — 2026-12-12

### Connected Knowledge Experience — 6,120 Bilingual Dossiers, Voz do Sofá (720 Cards), Creators & Studios Hall (76 `.r565` Logos/Portraits) & 14,339 Local Relationships

- **6,120-Game Resumable Dossier & Community Pipeline (`tools/dossier_pipeline/`, `tools/build_v6_packs.py`, `tools/fetch_missing_entity_art.py`):**
  - Built end-to-end resumable multi-provider pipeline (`Gemini`, `Anthropic Batch + Prompt Caching`, `X API v2 Full Archive`, `Wikidata/Wikimedia Commons`) with strict v1/v2.1 schema validation, deterministic game identity resolver (`resolver.py`), alias learning, and zero-key dry-run mode (`.env.example`).
  - Reached **100% catalog editorial coverage (`6,120 / 6,120` games)** in `curator-data/deep_dossiers.json` (`41` human-curated + `6,079` bilingual PT-BR/EN dossiers) with structured `audio`, `world`, and `versions` sections added to `curator_store_v3.py`.
  - Harvested **7,165 real X community posts** across all 6,120 games (`EN/PT` + Wave 1E multi-language `JA/ES/FR` rescue recovering `265` games at `11.8%` recovery rate / `\$0.0149` per rescued game), then cleaned, noise-filtered (`1,295` off-topic posts dropped), and translated into natural bilingual **PT-BR + EN** (`5,534` clean posts) preserving original language provenance (`X · Original: JA/EN/PT/ES/FR`) with **zero CJK/emoji font leaks**.
  - Exported complete open JSON knowledge base in `curator-data/` (`deep_dossiers.json`, `verified_opinions.json`, `relations_v21.json`, `entities_v6.json`, `voices_v6.json`, `secrets_legends.json`, `curator_journeys.json`, `entity_art_attribution.json`).
- **Three New Offline 640×480 Connected Screens (`curator-os/curator_v6_hub.h`, `curator-os/curator_os.c`, `curator-os/curator_v5_details.h`, `curator-os/curator_v5_home.h`, `curator-os/curator_v5_museum.h`):**
  - **Voz do Sofá & Bastidores (`SCR_VOICES`, `v6_voices.bin` `231.8 KiB`):** 720 bilingual cards across 4 tabs (`Pérolas 180`, `Humor 180`, `Brasil 180`, `Bastidores 180`) with `A` Play Now, `Y` Open Dossier, `SELECT` Random Shuffle, and `L2/R2` fast page jump.
  - **Sala dos Criadores & Empresas (`SCR_ENTITIES` + `SCR_ENTITY_DETAIL`, `v6_entities.bin` `42.9 KiB`):** 48 Studios + 48 Creators with **76 pre-baked white-composited `.r565` logos & portraits** (*TecToy, Sega, Nintendo, Capcom, Konami, Treasure, Rare, Square, Miyamoto, Yuzo Koshiro, Shinji Mikami…*), bilingual bios, and playable chronological SD catalogs.
  - **Bidirectional Game Details Links & Brazil Lineage:** Clickable `Estúdio: ... >` and `Criador: ... >` chips on every game's `Sobre` tab (`3,867` games linked to specialized Studios, `286+` to Creators), 14,339 local related-game edges (*Mônica* ↔ *Wonder Boy*, *Chapolim* ↔ *Ghost House*, *Aladdin SNES* ↔ *Mega Drive*), and 3 new Curator Journeys (`9` total / `51` stops).
- **Verification & Build:** Built for macOS (`781 KB`) + R36HD MIPS32r2 (`1.6 MB`) + `curator_mac_usb.ko` (ABI gate pass); passed `test_console_overhaul.py` (10/10), `test_v56_features.py` (21/21), and `test_v6_vertical_slice.py` (`0` PNG fallbacks, peak tracked pools `3.47 MiB`).

## [v5.6.1] — 2026-12-12

### Production Update — 6,120-Game Data Enrichment & "Beyond Emulation" Phases A–D
See [`docs/V56_BEYOND_EMULATION_AUDIT.md`](docs/V56_BEYOND_EMULATION_AUDIT.md) for the complete 13-feature redundancy matrix, verified coverage numbers, honest incomplete-content inventory, and SD backup/rollback guide.

- **Track 1 — 6,120-Game Verifiable Data Enrichment (`tools/enrich_library_v56.py`, `tools/validate_harvest.py`, `curator_store_v3.py`, `tools/build_search_index.py`):**
  - Enriched and strictly audited all 6,120 canonical games across Wikipedia (CC BY-SA), Wikidata (CC0), and Libretro DB (`0` rejections across `12,240` harvest/catalog checks): dated games rose `3,974 → 4,965` (`+991`, leaving `1,155` honestly undated), deep dossiers rose `254 → 2,921` (`41` curated + `2,880` Wikipedia CC BY-SA: `873` bilingual EN+PT, `2,007` `verified_en_only`), `multi_source_harvest.json` aligned 1:1 at `6,120` (`3,933` `wiki_title`/`extract_en`, `1,343` `wiki_pt_title`, `1,287` `extract_pt`, `1,256` `Wikipedia PT` sources in `catalog.tsv`, `1,155` true empty EN stubs honestly un-filled), `verified_opinions.json` holds `121` games (`139` `via_wikipedia` reviews after strict boundary/platform purge), and `enrichment_tiers` totals `41 + 2,880 + 2,020 + 1,179 = 6,120`.
  - Fixed `blocks_pt = []` fallback in `curator_store_v3.py` when `story_pt` is absent, baked `6,107` `.r565` variants, emitted `3,722` `REL_SAME_WORK_PORT` (`rel_type = 4`) cross-platform links, regenerated `curator_store.cdb3` (`18.52 MiB`, `850,216 B` / `0.811 MiB` resident index) and `curator_search.idx` (`504,858 B`, `8,267` terms, `60,676` postings, `20,357` edges), and atomically synced `/tmp/r36hd_sd/frogui/curator/`.
- **Track 2 — "Beyond Emulation" Phases A–D (Zero New Top-Level Tabs; Compact `CSP1` Packs `48,703 B < 64 KiB`):**
  - **Phase A (`curator-os/curator_discover_ui.h`):** Extended Surprise Me into **What Should We Play?** (5 presets, 3-pick shortlist, reason badges, Home `HROW_QUICKPICK` at row >= 3) + **Mystery Cartridge** (`L2` blind clue reveal), added content-gated **Secrets & Legends** (`secrets_pack.bin`: `39` games / `45` sourced entries), and upgraded **Virtual Game Shelf** (`SCR_LIBRARY` `sub_tab == 4` matte shelf ledges, filter chips, `[L2]` quick-pin).
  - **Phase B (`curator-os/curator_v5_museum.h`, `curator-os/curator_discover_ui.h`):** Added **Curator Journeys** (`journeys_pack.bin`: `6` bilingual journeys, `35` stops, `user_journeys.tsv`, Home `HROW_JOURNEY_SHELF` at row >= 3), extended **Play Through History** (all `28` dated years in `YEAR_MILESTONES`, played checkmarks, `"Play Chronologically"` run), and added **Version Explorer** (`REL_SAME_WORK_PORT` cross-platform ports + Original/PT-BR switcher).
  - **Phase C (`curator-os/curator_editorial_ui.h`, `curator-os/curator_os.c`):** Added on-screen **Gaming Journal Note Editor** (`KBD_ROWS` + quick retro tags) and interactive 3-tab **Journal & Curator Passport** modal (`user_passport.tsv`), plus **Curator Attract Mode** High-Contrast support, Settings/`[START]` launch, and `[X]` exhibit jump.
  - **Phase D (`curator-os/curator_editorial_ui.h`, `curator-os/curator_audio.h`, `curator-os/curator_v5_museum.h`):** Upgraded **Curator Magazine** with 6 category filters and `user_reading.tsv` bookmarks, wired **Inside the Machine** (`hardware_pack.bin`: `10` console profiles linked to `PlatformInfo.museum_id`), and added **Sound Museum** (7 fixed-point procedural chip demos, silent on entry, `reduce_motion` static bars, `do_render` gate).
- **User Data Safety & Migration (`curator-os/curator_model.h`, `curator-os/curator_tokens.h`, `curator-os/curator_cdb3.h`):**
  - Separated replaceable `.cdb3`/`.idx`/`CSP1` packs from user state (`favorites.txt` read-only seeding, `recent.txt`, `user_status.tsv`, `user_shelves.tsv`, `journal.tsv`, `playtime.tsv`, `user_journeys.tsv`, `user_reading.tsv`, `user_passport.tsv`, `prefs.cfg`, `game_overrides.tsv`) with `cdb3_find_id()` legacy ID migration and atomic `tmp -> fflush -> fsync -> rename` writes.

## [v5.6] — 2026-12-12

### Console Identity Overhaul — PLAY / DISCOVER / LEARN Visual Grammar, Frameless Shelves & Editorial Craft
- **Three Complementary Visual Languages (`curator-os/curator_draw.h`, `curator-os/curator_layout.h`, `curator-os/curator_model.h`, `curator-os/curator_os.c`):**
  - Replaced repetitive dashboard boxes with role-based, zero-allocation C99 drawing primitives: `draw_game_cover()` (aspect-preserving art + minimalist cartridge silhouette placeholder eliminating repeated titles), `draw_focus_frame()` (theme-independent focus indicator with non-blocking 5-frame subtle micro-pulse), `draw_atmos_stage()`, `draw_shelf_heading()`, `draw_role_wrapped_clean()` (eliminates mid-word/dangling-connector truncation), `draw_source_ref()`, and `draw_review_excerpt()`.
  - Slimmed global console top bar from `44px → 38px` with frameless inactive tabs, clean accent underline, and `font_style`-keyed ellipsization cache safety.
  - Upgraded **LEARN** reading typography in `curator_layout.h`: replaced descender-colliding heading underlines with crisp `3×15px` left editorial bars + subtle section hairlines and `C3BLK_FACT` callouts.
- **Home Overhaul (`curator-os/curator_v5_home.h`):**
  - Full-bleed cinematic **PLAY** boot hero (`draw_game_hero_banner` + atmospheric fallback stage, large `26/29px` title, authentic cover, WCAG-verified status contrast in both Day & Night, dominant Play/Continue CTA).
  - Frameless **DISCOVER** 4-box shelves (unfocused covers sit quiet directly on the canvas; ONLY the focused cover lifts `-3px` with `FocusFrame` + raised halo).
  - Magazine-style full-width **Editorial Feature** band with clean non-truncated hook and verified trivia callout.
- **Game Details Overhaul (`curator-os/curator_v5_details.h`):**
  - Distinct layouts per tab: cinematic **Overview** (dynamic compact no-cover height fixing long 2-line title overlap, collapsing missing local gallery slabs cleanly, editorial `Você sabia?` callout), compact `46px`-header **History** reader, frameless **Gallery**, editorial **`ReviewExcerpt`** cards (left accent bar, publication/year, right score pill, quiet provenance), and cover-led **Related Games** with meaningful relationship tags.
- **Museum Overhaul (`curator-os/curator_v5_museum.h`):**
  - Live-count **Museum Destination Masthead** (`Acervo (6120) | Linha do tempo | Percursos (96) | Exposições (30)`), frameless **Acervo** & **Timeline** game covers, expressive active-year typography + vertical **Franchise Evolution** spine, hairline-separated **Exhibitions** index, and a tinted **Magazine Masthead** exhibition reader with untruncated introduction.
- **Playful Microinteractions & Regression Suite (`curator-os/curator_audio.h`, `tools/test_console_overhaul.py`):**
  - Added distinct `CSFX_DISCOVER` bell interval chime on discovery transitions alongside instant non-blocking focus feedback.
  - Added automated 10-flow controller navigation, 16-fixture visual (Day/Night/HC/PT/EN/Large), and 10-stage memory regression suite (`tools/test_console_overhaul.py` — **10/10 PASS**, peak tracked pools `3.07 MiB`, covers `1504 KB <= 1536 KB`, `0` PNG fallbacks).

## [v5.5] — 2026-12-12

### Smart Museum Timeline (Year Scrubber + Franchise Evolution), Deep `picoarch` Integration, Single-Finger Hotkeys & Semantic Search
- **Interactive Museum Timeline & Franchise Evolution Mode ([`curator-os/curator_v5_museum.h`](curator-os/curator_v5_museum.h), [`curator-os/curator_os.c`](curator-os/curator_os.c), [`curator-os/curator_model.h`](curator-os/curator_model.h)):**
  - **Zero Empty Years:** Automatically filters out `0/0` years whenever a Console or Franchise filter is active (e.g. filtering `Console: Super Nintendo` starts cleanly at `1990`, and `Console:` only cycles platforms with matching games).
  - **Interactive Chronological Year Scrubber:** Added a clickable `< 1985 1988 [1990] 1991 ... >` strip right below the Timeline toolbar + `L2`/`START` 5-year fast-jump shortcuts + filtered **`Y · Ano`** modal showing exact game counts per active year.
  - **Franchise Evolution Across Years (`SEL · Evolução`):** Added a 2-column scrollable Franchise Evolution picker covering all 96 library series (with each franchise's theme accent, vertical evolution spine, and one-press `SELECT` shortcut directly from any Discover Series showcase).
  - **Exhibition Thumbnails & Cover Placeholders:** Prioritized cited games with real box art for Exhibition preview thumbnails, replaced missing-glyph `★` stamps with `◆`, and upgraded compact missing-cover placeholders to crisp bordered cards with platform tags.
- **Deep Emulation, Filters, Save States & Per-Console Core Settings ([`curator-os/curator_emu.h`](curator-os/curator_emu.h), [`curator-os/curator_os.c`](curator-os/curator_os.c), [`curator-os/curator_tokens.h`](curator-os/curator_tokens.h)):**
  - Added top-level **`Emulação, Filtros & Atalhos`** panel in *Settings* syncing directly to `/mnt/sdcard/frogui/settings.txt`, `/mnt/sdcard/picoarch/<sys>/picoarch.cfg`, per-game `<RomStem>.cfg`, and `/mnt/sdcard/cubegm/skin/skin.txt` (preserving all existing core-specific options).
  - Full control over **Video Scale Filter** (`Bilinear HW`, `Pixel Nítido / Nearest`, `Sharp`), **Hardware Edge-Sharpen** (`sf3000_sharpness` `0–10`), **Aspect Ratio** (`Original / Native`, `Pixel Exato / Integer`, `Tela Cheia / Fill`), **RPG Turbo Fast-Forward** (`ff_enabled = 1`, `SELECT+R1` & 1-button `R2`), **Rewind** (`SELECT+B`), **Auto-Save / Auto-Resume (Slot 99)**, **In-Game FPS**, **Mono Speaker Downmix**, **Audio Buffer (`5 / 8 / 10 / 12 frames`)**, and **Per-Console Default Emulator (Core)** selection across all installed cores.
  - Enhanced **Details › `Mais` tab ([`curator-os/curator_v5_details.h`](curator-os/curator_v5_details.h))** with real `/mnt/sdcard/picoarch/<folder>/` Save State discovery (`.st9` Auto-Save, `.st0..st8` manual slots, `.sav` SRAM), safe **"Iniciar do zero"** (archives `.st9 → .st9.bak` without losing data), and per-game **Emulator**, **Video Filter**, and **Aspect Ratio** overrides (`game_overrides.tsv`).
- **Ergonomic Single-Finger In-Game Hotkey Helper ([`tools/curator_hotkeyd.c`](tools/curator_hotkeyd.c), [`tools/zhijack_r36hd.sh`](tools/zhijack_r36hd.sh)):**
  - Built 7.6 KB MIPS32r2 helper daemon launched by `zhijack.sh` only during gameplay (`<0.1%` CPU on `/tmp/joy_key` SHM) supporting **Hold `SELECT` (0.7s)** (default), **Double-tap `SELECT`**, **`SELECT + L2` (1-hand safe on PS1!)**, or native **`FN`** to open the in-game `picoarch` menu, plus **1-button `R2` RPG Fast-Forward toggle** (automatically disabled on PS1/Arcade).
- **Per-Game Semantic Search Indexer & `O(log T)` Search Engine ([`tools/build_search_index.py`](tools/build_search_index.py), [`curator-os/curator_search.h`](curator-os/curator_search.h)):**
  - Indexed all **6,120 games** game-by-game into both a full **SQLite + FTS5** database (`search_index.sqlite`) and an ultra-compact **`482 KB` CSX1 binary inverted index + related-games graph** (`curator_search.idx`: `8,184` sorted terms, `59,045` weighted postings, `18,604` related edges) loaded once in RAM on R36HD for `<0.3 ms` binary search with zero disk I/O.
  - Supports PT-BR & EN semantic concepts (`futebol`, `corrida`, `luta`, `rpg`, `nave`, `terror`, `puzzle`, `tectoy`, `brasil`, `2p`, `coop`), retro aliases (`dk`, `smw`, `smb`, `ff`, `sf2`, `mmx`, `kof`, `iss`, `sotn`), franchise/universe grouping, live **Recently Played / Favorites / Save State** boost, 1-hop **Related Games** expansion (`· Jogado` / `· Relacionado` tags + thumbnails), and a dedicated **"Jogados recentemente"** shelf right under the Home Hero.
- **Space-Optimized Console Game List & Cover Grid (`render_console_browser`):**
  - Collapsed header + filter bar into a single compact 32 px top strip (+44 px reclaimed vertically → **9 visible games** in List+Preview with inline year/PT-BR/fav indicators, or **8 large covers** in 4×2 Grid mode).
  - Moved the `◆ OBRA-PRIMA` / `★ CLÁSSICO` prestige badge into a clean strip **above** the preview cover art (zero box-art obstruction) with expanded multi-line synopsis space.
- **Audio Anti-Crackle Fixes (Emulator + Menu + Live USB Mirror):**
  - Eliminated 614,400 MIPS32 integer divisions per frame in [`tools/curator_usb_bridge.c`](tools/curator_usb_bridge.c) `capture_fb0()` using precomputed row/col LUTs + periodic `sched_yield()`, preventing live mirroring from starving emulator audio during gameplay.
  - Added `audio_buffer_size = 8` default in synced `picoarch.cfg` and anchored `retro_run()` 60.00 Hz pacing to `t_start` so it never double-sleeps on top of `picoarch`'s audio/vsync sync.
- **Cross-Compiled & Hardware-Verified Updated MIPS32r2 Libretro Cores (deployed OTA over USB-C with stock backups in `/mnt/sdcard/cubegm/cores/backup_stock/`):**
  - **FCEUmm (NES):** `e6111e6` (2024-06) → **`fb919fb` (2026-11)**
  - **Snes9x 2005 Plus (SNES):** `fa25aaf` (2025-08) → **`a79dfe9` (2026-09)**
  - **gpSP (GBA, MIPS32r2 dynarec):** `v1.1.0-2db57b1` (2026-06) → **`v1.1.0-5819380` (2026-09)**
  - **PicoDrive (MD / SMS / 32X):** `2.05-f0d4a01` (2026-04) → **`2.05-1890c29` (2026-09)**
  - **Genesis Plus GX (MD / SMS / GG):** `v1.7.4 162c343` (2026-05) → **`v1.7.4 51348f6` (2026-11)**
  - **RACE (NGPC):** `v2.16 2c543a6` (2026-04) → **`v2.16 c660d9a` (2026-11)**

## [v5.4] — 2026-12-12

### Live Hardware Polish, Click-Free Audio, Console Typography & Deep Museum Exhibitions
- **Audio Crackling Fix (Root Cause Eliminated on R36HD):**
  - Added exact **60.00 Hz monotonic frame pacing** in `retro_run()` ([`curator-os/curator_os.c`](curator-os/curator_os.c)), eliminating the 104 FPS idle spin that previously overfed ~76.4 kHz of samples into the 44.1 kHz `driver_r36sx.so` I2S audio buffer.
  - Rewrote [`curator-os/curator_audio.h`](curator-os/curator_audio.h) with a branchless linearly interpolated sine LUT, 4-voice polyphonic SFX mixer (eliminating hard waveform phase-reset pops on rapid D-pad presses), independent two-tone envelopes, smooth BGM gain ramp, and clean zero-filled silence output.
- **Console-Grade Typography Selector (`Settings › Fonte do Sistema`):**
  - Added live hot-reloadable font switching (`font_style` preference in [`curator-os/curator_tokens.h`](curator-os/curator_tokens.h)) with **`Console Gamer (Chakra Petch)`** as default alongside `Portátil (Nunito)`, `Retrô (GamePocket)`, and `Editorial (Source Sans 3)`.
- **Navigation & Big-List Fast Travel Across 6,120 Games:**
  - Fixed top-bar `L1`/`R1` tab cycling so pressing `R1` 3× from *Início* reliably reaches *Configurações* without getting trapped inside *Museu* sub-tabs.
  - Pre-sorted `curator_store.cdb3` globally A–Z in [`curator_store_v3.py`](curator_store_v3.py) so *Museu › Acervo* opens in 0 ms in true alphabetical order (instead of Sega 32X first).
  - Added progressive **Turbo Scroll + Floating Giant Letter Card**, universal `L2`/`START` A–Z Letter Picker, `SELECT` Quick Filter (`Todos → Clássicos → PT-BR`), live position counters (`1 / 6120`), page jumps (`←`/`→`), and universal `X` Search across *Museu › Acervo*, *Console Browser*, *Percursos › Gêneros e Estúdios*, and *Coleções*.
- **Museu › Exposições (5× Deeper Multi-Chapter Reading) & Curated Dossiers:**
  - Expanded [`curator-data/museum_exhibitions.json`](curator-data/museum_exhibitions.json) to **30 multi-chapter historical essays** (`13,036` words in PT-BR + full EN — 5–6 chapters each, including 5 new essays on the YM2612 FM chip, Gunpei Yokoi, Arcade-to-Home heritage, Censorship & Localization, and 8/16-bit Composers) with `L1`/`R1` page scroll and reading progress `%`.
  - Expanded non-Wikipedia curated dossiers to **41 games** (adding *Ghost House*, *Aladdin SMS*, *Wonder Boy in Monster Land*, *ISS Deluxe*, *Super Mario RPG*, *EarthBound*, *Secret of Mana*, *Yoshi's Island*, *Shinobi III*, *Tetris*, *Link's Awakening*).
- **Museum Kiosk Attract Mode (HD Covers + `[A] Jogar agora`):**
  - Redesigned `render_attract_mode()` with full-resolution cover PNGs via the idle lightbox slot (eliminating 150px→270px upscaling blur), explicit cinema-light Day/Night contrast, top clock bar, rich hook + trivia, and direct interactive **`[A] Jogar agora`**, **`[Y] Ver história`**, and **`[←/→] Próximo jogo`** controls.
- **Discover Series (`curator-os/curator_series.h`) & UI Polish:**
  - Added 6 dedicated animated scenes (`SCENE_NINJA`, `SCENE_MANA_TREE`, `SCENE_MIRACLE`, `SCENE_ARENA`, `SCENE_BOMBER`, `SCENE_SCIFI_RADAR`), upgraded `SCENE_STAR_DREAM` to a real 5-point Warp Star with layered clouds, eliminated all wrong IP leaks (Alex Kidd, Mana, Shinobi, Soccer), added 10 genre-aware fallbacks (0 blank banners across all 96 series!), and added a 16-item anti-repeat ring buffer to `R2`.
  - Scrubbed **100% of CJK/Japanese/Hepburn strings** (`7,635 → 0` text characters) from `curator_store.cdb3`, fixed `OBRA-PRIMA` threshold (`>= 88/100`), fixed empty `História` blocks when PT text is absent, fixed Console Cards count truncation, strengthened Details hero gradient scrim, formatted player counts (`1 jogador`), and prevented duplicate title/eyebrow on Home shelves.
- **USB-C OTA Uploader (`tools/push_over_usb.py`) & Trackpad Scroll (`static/index.html`):**
  - Added MD5-verified gzipped live OTA deployment over the direct USB-C bridge (`frogui_libretro.so`, fonts, and `curator_store.cdb3` without removing the SD card) plus trackpad/mouse wheel navigation in R36HD Studio's live USB tab.

## [v5.3] — 2026-12-12

### Direct USB-C Live Screen Mirror, Remote Control & Hardware Bring-Up
- **Custom MIPS32r2 Kernel Module ([`tools/curator_mac_usb.c`](tools/curator_mac_usb.c) → `curator_mac_usb.ko`):**
  - Lightweight 7.8 KB Linux `4.4.186-release` (`preempt MIPS32_R2 32BIT`, `CONFIG_MODVERSIONS=n`) USB host driver with every struct size/offset verified directly against the stock R36HD `vmlinux.uImage` and `usb_f_mtp.ko`.
  - Binds directly to an Apple Silicon MacBook in USB-C Device Mode (`05ac:1905` `AppleUSBDeviceNCM`, `en3`/`en4`) over a plain **USB-C ↔ USB-C cable** — no USB-A hub or adapter required, while keeping `/mnt/sdcard` safely mounted.
  - Exposes `/dev/mac_usb` using Linux MIPS32 `$a2` (`$6`) `__copy_user` ABI and includes an automated build gate in [`build_curator.sh`](build_curator.sh) rejecting any `$gp` (`$28`, `current_thread_info`), `$k0/$k1`, or external `R_MIPS_26` instruction.
- **480 Mbps CDC-NCM Ethernet + Chunked UDP Live Bridge ([`tools/curator_usb_bridge.c`](tools/curator_usb_bridge.c), [`tools/usb_live_bridge.sh`](tools/usb_live_bridge.sh), [`usb_bridge.py`](usb_bridge.py)):**
  - Implements CDC-NCM 1.0 (`NCMH`/`NCM0`, 60-byte minimum Ethernet padding, up to 9 frames packed per 16 KiB NTB), ARP, ICMP echo, and chunked UDP (`COS1`/`COSU` on port `7777` with `169.254.255.255` link-local broadcast support for macOS `IP_BOUND_IF`).
  - Streams `640×480` RGB565 Curator OS frames from `/tmp/curator_fb` SHM (`curator_ipc.h`) with fast 16-bit RLE compression (~40–90 KiB/frame, unchanged-frame skip) and `/dev/fb0` fallback during gameplay.
  - Injects virtual controller buttons and `640×480` screen clicks via `/tmp/curator_virt_joy` SHM (with automatic deadman release timeout; OR'd into `frogui-src/input.c` alongside physical `/tmp/joy_key` SHM), plus live `CMD_EXEC` shell diagnostics.
- **R36HD Studio Live Hardware Viewer ([`server.py`](server.py), [`static/index.html`](static/index.html)):**
  - New **R36HD Real USB (Ao Vivo)** tab in R36HD Studio (`http://127.0.0.1:8765/`) with live `640×480` RLE565 canvas mirroring, direct click-on-screen control, handheld & keyboard remote controls, 1-click pixel-perfect PNG screenshot capture (`/api/device/screenshot.png`), and live remote shell terminal (`/api/device/exec`).
- **On-Device USB Status UI & Safe MTP Launch ([`curator-os/curator_os.c`](curator-os/curator_os.c), [`tools/zhijack_r36hd.sh`](tools/zhijack_r36hd.sh)):**
  - Added subtle top-bar **`USB`** / **`USB LIVE`** status pill and full **"Modo USB Ativo · R36HD Live"** status modal in *Settings › USB Live Mode (Mac)* with live connection readout and toggle (`X` / `A`).
  - Added visible **"Modo USB MTP Ativo"** LCD splash before handing off to `usb_mtp.sh` (with synchronous live-bridge teardown to prevent gadget conflicts) and replaced Mass Storage boot-loop rescue (which triggered `icube` watchdog reboots) with safe live-bridge rescue.
- **Real Physical R36HD Hardware Verification (Stock `169 MB` RAM, `dtb.bin` restored):**
  - Resolved MIPS32 `dlopen` blocker (`_ZNSt3__15mutex4lockEv`) by compiling `harfbuzz.o` with `-DHB_NO_MT` + post-link symbol gate in [`build_curator.sh`](build_curator.sh).
  - Measured on physical R36HD across `49,416` frames: **`ft_min = 27–32 µs`**, **`ft_avg = 0.87–1.78 ms`** (solid 60 FPS), `VmRSS = 8.6–22.3 MiB`, `0` PNG fallbacks, `69–79 MB` free RAM during SNES/32X/GBA gameplay.
  - Fixed `record_playtime()` in [`tools/zhijack_r36hd.sh`](tools/zhijack_r36hd.sh) so the very first played game atomically creates `playtime.tsv`.

## [v5.2] — 2026-12-11

### Crisp Cover Scaling & Strict Data Provenance Gate
- **Packed-RGB565 Bilinear + 4-Tap Supersampled Cover Blitter (`curator-os/curator_model.h`) & Bayer-Dithered Baker (`tools/bake_r565.c`):**
  - Replaced nearest-neighbor cover scaling with exact `8.8` bilinear interpolation on upscaling and 4-tap area supersampling on downscaling, eliminating blocky text and aliased logos on `640×480` covers and idle attract mode.
- **Strict Harvest Validation (`tools/validate_harvest.py --strict`, `0` shipped rejections):**
  - Split dossiers cleanly into `31` authored Curated Dossiers (`Curated Dossier · Sources Cited`) and `215` verified `Wikipedia (CC BY-SA)` dossiers (EN + PT-BR, platform & title matched, complete sentences).
  - Verified `3,974 / 6,120` release years via ROM `CRC32` (`libretro-database`) and platform release rows strictly inside each console's commercial life (`1983–2008` + Undated).
  - Attributed `204` historical press scores across `169` games explicitly as `via Wikipedia` and verified `1,358` same-platform galleries (`17` with `3+` distinct images) + automatic personal SD screenshot scanning.
- **Console Magic Features:**
  - Real Resume from `roms/save/states` + `.state.png` preview + optional `auto_relaunch` boot-to-last-game, real playtime tracking (`playtime.tsv` + Gaming Journal & 7-day recap), Museum Passports (`Played X/Y` stamps), 5 FPS Idle Attract Mode, Cover Grid View (`view_mode`), Hide Game / Hide Non-Classics / My Shelf, Session-Length Surprise Me (`Any`/`10 Min`/`Long`), Classics-First console sort, and 0 FPS idle dirty-redraw.

## [v5.0] — 2026-12-10

### CDB3 On-Demand Engine & Full-Library 4-Mode Museum
- Replaced static RAM-heavy catalog arrays with indexed `curator_store.cdb3` (~`0.8 MiB` resident index for `6,120+` games, `0.50 MiB` byte-budgeted LRU for on-demand dossiers & exhibitions) and non-blocking `.r565` resource manager (`0` SD I/O inside `render_*()`).
- Launched 4-mode Museum (100% library *Acervo*, dynamic *Timeline* + Undated, *Percursos* with 96 animated franchise showcases, and *Exposições*) with `Source Sans 3` Regular/Semibold typography, Day/Night/Auto + High Contrast themes, and full EN/PT-BR parity.
