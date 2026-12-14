# Curator OS v5.6 Production Update — Beyond Emulation Audit, Enrichment Report & Migration Guide

This document audits the Curator OS **v5.6.1 Production Update** (`Track 1` 6,120-game data enrichment and `Track 2` Phases A–D "Beyond Emulation" extensions/implementations) directly against the compiled C99 frontend (`curator-os/`), binary packs (`curator-data/`), and local microSD mirror (`/tmp/r36hd_sd/frogui/curator/`).

---

## 1. Feature Coverage & Redundancy Report (All 13 "Beyond Emulation" Features, Phases A–D)

**Navigation Invariant:** **Zero new permanent top-level tabs** were added. `curator-os/curator_os.c` preserves the exact 4 top tabs (`SCR_HOME`, `SCR_LIBRARY`, `SCR_MUSEUM`, `SCR_SETTINGS` via `STR_NAV_HOME`, `STR_NAV_LIBRARY`, `STR_NAV_MUSEUM`, `STR_NAV_SETTINGS`). All 13 features sit inside existing screens, sub-tabs, and controller-navigable modal overlays with predictable `B` (`btn_back_pressed()`) return and full `g_prefs.swap_ab` support.

| # | Feature (Phase) | Disposition | Pre-Existing v5.6 Symbols | v5.6.1 Extensions / Net-New Symbols | Exact UI Integration Location | Exact Controller Mapping |
|---|---|---|---|---|---|---|
| 1 | **Mystery Cartridge** (Phase A) | **Extended** | `curator_os.c`: `open_surprise_modal()`, `render_surprise_modal()`, `pick_surprise_gem()`, `draw_game_cover()` cartridge motif (`curator_draw.h`) | `curator_discover_ui.h`: `g_surprise_mystery`, `g_mystery_revealed`, `mystery_pick_next()`, `mystery_mask_clue()`, `open_mystery_modal()`; `curator_os.c`: `HIT_SURPRISE_MODE_TOGGLE`, `HIT_MYSTERY_BTN`; `curator_v5_home.h`: `HROW_QUICKPICK` slot 5 | Surprise Me modal (`L2` toggle) + Home `HROW_QUICKPICK` shelf (**row >= 3**) | `[SELECT]` on Home/Library opens modal (`[A]` on Home `HROW_QUICKPICK` slot 5 opens Mystery directly); `[L2]` toggles Mystery <-> What to Play?; `[A]` Reveal -> `[A]` Play / `[Y]` Details / `[SELECT]` Next / `[B]` Close |
| 2 | **What Should We Play?** (Phase A) | **Extended** | `curator_os.c`: `g_surprise_mode`, `surprise_matches_len()`; `curator_v5_home.h`: `HROW_GAME_SHELF` (`Because you played`, `Haven't tried`, `2P Night`) | `curator_discover_ui.h`: `g_wtp_preset` (5 presets: Quick 10m, 2P Couch, Deep Story, Puzzle & Chill, PT-BR Gems), `wtp_matches_preset()`, `wtp_build_picks()` (3-pick shortlist + reason badges), `open_what_to_play_modal()`, `HIT_WTP_PRESET`, `HIT_WTP_PICK`, `HIT_WTP_ACTION`; `curator_v5_home.h`: `HROW_QUICKPICK` | Surprise Me modal (default view) + Home `HROW_QUICKPICK` shelf (**row >= 3**) | `[SELECT]` on Home/Library opens modal (`[A]` on Home `HROW_QUICKPICK` slots 0–4 opens preset); `[L1]` cycle presets; `[R1]`/`[SELECT]` reroll 3 picks; `[D-Pad]` navigate presets/picks/actions; `[A]` Play/Details; `[Y]` Details; `[L2]` Mystery Mode; `[B]` Close |
| 3 | **Secrets & Legends** (Phase A) | **Net-New** *(Content-Gated)* | `museum_exhibitions.json`: `ex_localization_secrets`; `curator_v5_details.h`: `trivia_en/pt`; unused `STR_GUIDES_TAB` | `curator-data/secrets_legends.json` -> `secrets_pack.bin` (`CSP1` `pack_kind=1`); `curator_cdb3.h`: `csp_load_secrets()`, `csp_secrets_prepare()`, `csp_secrets_count()`, `csp_secrets_get()`, `CspSecretView`; `curator_discover_ui.h`: `open_secrets_drawer()`, `render_secrets_drawer()`; `curator_v5_details.h`: `g_det_about_sel == 1`, `DET_MORE_SECRETS` | Game Details `About` interactive badge (`g_det_about_sel == 1`) & `More` row (`DET_MORE_SECRETS`), **rendered only when `csp_secrets_count(gm_id(gi)) > 0`** | On Details `About`: `[UP]` from scroll=0 focuses badges -> `[A]` opens drawer (or Details `More` -> `Secrets & Legends` -> `[A]`); inside drawer: `[LEFT/RIGHT]` cycle entries, `[UP/DOWN]` scroll, `[B]` Close |
| 4 | **Virtual Game Shelf** (Phase A) | **Extended** | `curator_os.c`: `SCR_LIBRARY` `sub_tab == 4` ("My Shelf"); `curator_model.h`: `gm_in_shelf()`, `user_shelves.tsv`; `SCR_CONSOLE` `view_mode` | `curator_discover_ui.h`: `g_shelf_filter`, `g_shelf_grid`, `rebuild_virtual_shelf_list()`, `render_virtual_shelf()`, `act_toggle_shelf_pin()`; `curator_model.h`: `gm_shelf_tag()`, `gm_set_shelf_tag()` (4th col `shelf_tag` in `user_shelves.tsv`); `curator_os.c`: `HIT_SHELF_FILTER`, `HIT_SHELF_VIEW_BTN` | `SCR_LIBRARY` `sub_tab == 4` (warm matte shelf ledges, `RES_VAR_CARD` covers, rating stars, status/PT-BR badges, 5 filter chips, Grid/List toggle) + quick-pin in `SCR_DETAILS` & `SCR_LIBRARY` `sub_tab` 1/3/4 | `[L2]` (guarded `!R2`) quick-pins/unpins in `SCR_DETAILS` and `SCR_LIBRARY` `sub_tab` 1/3/4 (never `SCR_CONSOLE`/`SCR_COLLECTION`/`SCR_MUSEUM`); on `sub_tab == 4`: `[START]` toggles Grid/List, `[UP]` to `focus_zone == 3` + `[LEFT/RIGHT]` filters (`My Shelf`, `Playing`, `Want`, `Finished`, `Favorites`), `[A]` Play, `[Y]` Details |
| 5 | **Curator Journey** (Phase B) | **Net-New** | `curator_v5_museum.h`: `SCR_MUSEUM` `sub_tab == 2` (*Percursos*); `curator_i18n.h`: unused `STR_CONTINUE_JOURNEY` | `curator-data/curator_journeys.json` -> `journeys_pack.bin` (`CSP1` `pack_kind=2`); `curator_cdb3.h`: `csp_load_journeys()`, `csp_journey_count()`, `csp_journey_hdr()`, `csp_journey_stop()`; `curator_model.h`: `user_journeys.tsv` (`#v1`), `user_journeys_load/save()`, `user_journey_advance_state()`, `user_journey_progress()`; `curator_v5_museum.h`: `g_percursos_mode == 2`, `g_journey_active_idx`; `curator_v5_home.h`: `HROW_JOURNEY_SHELF` (**row >= 3**) | `SCR_MUSEUM` `sub_tab == 2` (`g_percursos_mode == 2`: *Guided Journeys*) + Home `Continue your journey` shelf (**row >= 3** once started) | In Museum `sub_tab == 2`: `[Y]` cycles `Series` -> `Genres & Studios` -> `Journeys`; `[A]` opens journey; on stops list: `[A]` launches available game (`JSTEP_PLAYED`) or opens Details (`JSTEP_READ`), `[Y]` opens stop Details (`JSTEP_READ`), `[B]` returns to journeys list |
| 6 | **Play Through History** (Phase B) | **Extended** | `curator_v5_museum.h`: `SCR_MUSEUM` `sub_tab == 1` (Timeline, Year Scrubber, Year Picker, Franchise Evolution); `curator_store_v3.py`: `YEAR_MILESTONES` (19 years) | `curator_store_v3.py`: `YEAR_MILESTONES` expanded to all 28 dated years (1983–2009, 2014); `curator_v5_museum.h`: `g_tl_history_run`, `tl_jump_next_unplayed_milestone()`, played `icon_check` badges on Timeline cards, `"Play Chronologically"` pill (`focus_zone == 3`, `HIT_TL_PLAY_CHRONO`) below Year Scrubber (preserving `(340,96)`/`(590,96)` top bar) | `SCR_MUSEUM` `sub_tab == 1` (Timeline) | `[UP]` from top year row enters `focus_zone == 3` (`Play Chronologically`) -> `[A]` jumps to next unplayed milestone year/game (hiding `year == 0` Undated during history run); `[Y]` Year Picker; `[SELECT]` Franchise Evolution; `[L2]`/`[START]` -/+5 years; `[LEFT/RIGHT]` browse year games; `[A]` Details |
| 7 | **Version Explorer** (Phase B) | **Extended** | `curator_cdb3.h`: `ed_orig`, `ed_ptbr`, `Cdb3Relation`; `curator_v5_details.h`: `More` Row 6 edition toggle (`gm_prefer_orig`) | `curator_store_v3.py`: emits `rel_type = 4` cross-platform ports; `curator_cdb3.h`: `REL_SAME_WORK_PORT = 4`, `cdb3_count_port_relations()`, `cdb3_get_port_relations()`, `cdb3_get_port_relation_rec()`; `curator_discover_ui.h`: `open_version_explorer()`, `render_version_explorer_modal()`; `curator_v5_details.h`: `g_det_about_sel == 0`, `DET_MORE_VERSION_EXP` | Game Details `About` interactive badge (`g_det_about_sel == 0`) & `More` Row 6 -> Version Explorer modal | On Details `About`: `[UP]` from scroll=0 focuses badge -> `[A]` opens modal (or Details `More` Row 6 `[A]`/`[RIGHT]`); inside modal: `[UP/DOWN]` select port/edition, `[LEFT/RIGHT]` on Row 0 toggles Original/PT-BR, `[A]` Play/Details, `[Y]` Details, `[B]` Close |
| 8 | **Gaming Journal** (Phase C) | **Extended** | `curator_model.h`: `JournalEntry.note[160]`, `journal.tsv`, `playtime.tsv`; `curator_utils_ui.h`: static `render_stats_modal()` | `curator_editorial_ui.h`: `open_journal_note_editor()`, `render_note_editor_modal()`, `handle_note_editor_input()` (`KBD_ROWS` + 5 quick retro tags), `open_journal_passport_modal()`, `render_journal_passport_modal()`, `handle_journal_passport_input()`; `curator_model.h`: `journal_set_note()`, `model_sanitize_tsv_field()`; `curator_v5_details.h`: `DET_MORE_JOURNAL_NOTE` | Details `More` -> `Journal Note` modal + `SCR_SETTINGS` row 16 -> 3-tab `Gaming Journal & Passport` modal (`Overview & Recap` \| `Played & Notes` \| `Passport`) | Settings row 16 `[A]` opens modal; `[L1/R1]` or `[LEFT/RIGHT]` switch tabs; Tab 1 (`Played & Notes`): `[UP/DOWN]` scroll, `[A]` Details, `[Y]` Edit Note; Note Editor: `[D-Pad]` tags/`KBD_ROWS`/Save-Clear-Cancel, `[A]` select, `[START]` save, `[B]` cancel |
| 9 | **Gaming Passport** (Phase C) | **Extended** | `curator_v5_museum.h`: `"Jogados X/Y"` / `"◆ COMPLETO"` stamp pills on Exhibitions; `curator_os.c`: Collection stamps | `curator_model.h`: `user_passport.tsv` (`#v1`), `user_passport_reconcile()`, `user_passport_summary()`, `user_passport_has_stamp()`, `passport_active_consoles()`, `gm_is_played_for_stamp()`; `curator_editorial_ui.h`: Tab 2 `Curator Passport` (10 Consoles, 3 Eras, 30 Exhibitions, 9 Collections); `curator_v5_museum.h`: `HIT_MUSEUM_PASSPORT` | Journal & Passport modal Tab 2 (`SCR_SETTINGS` row 16) + `SCR_MUSEUM` `sub_tab == 3` quick action strip (`L2`) | `[L2]` (guarded `!R2`) in Museum `sub_tab == 3` opens Passport tab directly (or Settings row 16 -> `[R1]` twice); `[UP/DOWN]` scroll stamps; `[B]` Close |
| 10 | **Curator Attract Mode** (Phase C) | **Already Covered** *(Minor Extend)* | `curator_os.c`: `render_attract_mode()`, `g_attract_active`, 60s idle (`g_idle_frames == 3600`), `A=Play`, `Y=Details`, `L/R=Next`, `B=Exit`, rotating Exhibition strip | `curator_os.c`: `launch_attract_mode_now()`, `P->is_hc` High Contrast theme compliance in `render_attract_mode()`, `FROG_BTN_X` direct jump to active Museum Exhibition in `retro_run()`, Settings row 17 (`STR_MUSEUM_SHOWCASE`), `START` trigger in Museum `sub_tab == 3` (`HIT_MUSEUM_ATTRACT`) | Full-screen Kiosk overlay (60s idle, `SCR_SETTINGS` row 17, or `SCR_MUSEUM` `sub_tab == 3`) | Wait 60s idle, or Settings row 17 `[A]`, or Museum `sub_tab == 3` `[START]`; inside Attract Mode: `[A]` Play, `[Y]` Details, `[X]` Open shown Exhibition, `[LEFT/RIGHT]` Next game, `[B]`/`[START]`/`[SELECT]` Exit |
| 11 | **Curator Magazine** (Phase D) | **Extended** | `curator-data/museum_exhibitions.json` (30 bilingual essays); `curator_v5_museum.h`: Exhibitions list & virtualized `render_article()` reading `%` | `curator_model.h`: `user_reading.tsv` (`#v1`), `user_reading_load/save/update/restore_scroll()` (proportional clamp on `text_large`/`font_style` change; completed opens at top); `curator_v5_museum.h`: `g_mag_cat` (6 categories), `mag_exhibit_matches_cat()`, `mag_build_list()`, `"Read"` / `"Reading X%"` badges | `SCR_MUSEUM` `sub_tab == 3` (*Exposições / Curator Magazine*) + `SCR_ARTICLE` reader | In Museum `sub_tab == 3`: `[SELECT]` cycles categories (`All`, `Brazil`, `Hardware`, `Genres`, `Music & Studios`, `Franchises`) or `[UP]` to `focus_zone == 3` + `[LEFT/RIGHT]`; `[UP/DOWN]` browse; `[A]` Read/Resume; in Article: `[L1/R1]` page scroll, `[Y]` referenced games, `[B]` save progress & back |
| 12 | **Inside the Machine** (Phase D) | **Extended / Net-New Pack** | `curator_model.h`: `PlatformInfo.museum_id` (defined, never wired); 6 hardware exhibitions in `museum_exhibitions.json` | `curator-data/hardware_profiles.json` -> `hardware_pack.bin` (`CSP1` `pack_kind=3`); `curator_cdb3.h`: `csp_load_hardware()`, `csp_hardware_find()`, `csp_hardware_str()`; `curator_editorial_ui.h`: `open_hardware_modal()`, `render_hardware_modal()`, `handle_hardware_modal_input()`; `curator_os.c`: `HIT_CON_HARDWARE` | `SCR_LIBRARY` `sub_tab == 0` (Consoles cards) + `SCR_CONSOLE` header pill (`L1 · Hardware`) | `[Y]` on Consoles cards (`SCR_LIBRARY` `sub_tab == 0`) or `[L1]` in `SCR_CONSOLE` opens modal; inside modal: `[UP/DOWN]` scroll specs/Brazil context/chips, `[A]` open linked `museum_id` Exhibition, `[Y]` open Sound Museum on `sound_chip_id`, `[B]` Close |
| 13 | **Sound Museum** (Phase D) | **Net-New** *(Honest Scope)* | `curator_audio.h`: 4-voice interpolated sine LUT + stereo mixer; `ex_spc700_audio`, `ex_ym2612_synth`, `ex_maestros_chiptune` | `curator_audio.h`: `SoundMuseumSynth`, `sound_museum_audition/stop/is_playing/get_bars()` (7 fixed-point procedural chip demos: SPC700, YM2612+SN76489, DMG, NES 2A03, SN76489, GBA PWM, NGPC T6W28; 0 alloc, 0 float div); `curator_editorial_ui.h`: `g_sm_chips[7]`, `open_sound_museum()`, `render_sound_museum()`; `curator_os.c`: `do_render` gate (`3565`), `reduce_motion` static bars | Modal launched from `SCR_MUSEUM` `sub_tab == 3` (`Y`), `SCR_ARTICLE` (`START` on music exhibits), & Inside the Machine (`Y`) | Silent on entry (even if `ambient_music == 0`); `[UP/DOWN]` select chip; `[A]` audition/stop procedural synth; `[LEFT/RIGHT]` select showcase game; `[Y]` Play/Details showcase game; `[B]` silence & close |

---

## 2. Honest Incomplete Content & Editorial Integrity Inventory

All counts below are verified directly against `curator-data/v5_coverage_report.json` (`generation: 1797067422`) and the JSON/TSV files in `curator-data/`. **Zero fabricated facts, reviews, ratings, quotes, or unverified cheat codes were added.**

1. **Undated Games (`1,155 / 6,120` remaining):**
   - `4,965` games have verified release years strictly inside `PLATFORM_COMMERCIAL_LIFE` (`year_provenance.json`: `3,574` `libretro-database`, `400` `platform_release_row`, `969` `wikidata_p577`, `22` `wikipedia_infobox`).
   - The remaining **`1,155` games** lack a verifiable year and remain in the honest `year == 0` (*Undated / Sem ano*) Timeline bucket (and are skipped during active *Play Through History* chronological runs).
2. **Stories, Hooks & Deep Dossiers (`curator-data/catalog.tsv`, `deep_dossiers.json`, `multi_source_harvest.json`):**
   - `deep_dossiers.json`: **`2,921` games** have full multi-section dossiers (`41` curated + `2,880` Wikipedia CC BY-SA: **`873` bilingual EN+PT**, **`2,007` `verified_en_only`**). **`3,199` games** have no multi-section dossier.
   - `catalog.tsv` (`6,120` games): **`1,157` games** lack `story_en` (`4,963` present), **`2,965` games** lack `story_pt` (`3,155` present), and **`1,148`** lack both `story_en` and `story_pt`; **`1,152` games** lack `hook_en` (`4,968` present) and **`2,995` games** lack `hook_pt` (`3,125` present).
   - `multi_source_harvest.json` (`6,120` entries): **`2,187` games** have no `wiki_title`/`qid`/`extract_en` (Libretro DB-only); **`1,155` true empty EN stubs** have both `harvest.extract_en` and `catalog.story_en` empty where no verifiable video-game article exists.
   - `enrichment_tiers` (`sum == 6,120`): `curated_dossier: 41`, `wikipedia_cc_by_sa_dossier: 2,880`, `researched: 2,020`, **`basic_inventory: 1,179`**.
   - **Bilingual honesty:** English text is never copied into PT-BR fields (`blocks_pt = []` in `curator_store_v3.py` when `story_pt` is empty), so PT-BR mode renders the explicit `STR_ARTICLE_EN_FALLBACK` notice when only verified EN text exists, and `Details -> About` renders the honest pending-research notice on `basic_inventory` games.
3. **Secrets & Legends (`curator-data/secrets_legends.json` -> `secrets_pack.bin`):**
   - Strictly limited to **`39` verified sourced games / `45` entries** (`20` `VERIFIED_FACT`, `11` `REGIONAL_DIFF`, `9` `VERIFIED_CODE`, `5` `UNCONFIRMED_DEBUNKED`), every entry carrying `game_id`, `platform`, `revision`, `tag`, `source_url`, and complete EN/PT sentences validated by `tools/validate_harvest.py --strict`.
   - Games without verified sourced entries hide the `Secrets & Legends` badge and `More` row completely (zero empty filler drawers).
4. **Press Reception (`curator-data/verified_opinions.json`):**
   - **`121` games** (`139` attributed review excerpts), all marked `tier: "via_wikipedia"` (`reviews_games_verified_direct_link: 0`), after purging score-boundary, platform-exclusion, and cross-platform mismatches. Games without sourced scores show no synthetic ratings.
5. **Media & Gallery (`v5_coverage_report.json`):**
   - **`5,888` validated covers** (`6,107` `.r565` variants baked); **`1,358` games** have verified gallery screenshots (`17` with `3+` images); **`4,762` games** have no gallery screenshots (collapsed cleanly in `Details -> About` and honestly reported in `Gallery`).
6. **Hardware Profiles & Curator Journeys (`hardware_profiles.json`, `curator_journeys.json`):**
   - `curator_journeys.json`: **`6` curated bilingual journeys / `35` stops** (`35` unique games).
   - `hardware_profiles.json`: **`10` verified platform profiles** (`snes`, `sega`, `gba`, `gb`, `SMS`, `gg`, `nes`, `32x`, `ngpc`, `ports`). `ps1` and `arcade` currently have `0` catalog games in `v5_coverage_report.json` and fall back cleanly to `PlatformInfo` metadata; `ports` sets `museum_id: ""` and `sound_chip_id: 0` so no broken links are shown.
7. **Sound Museum (`curator-os/curator_audio.h`):**
   - Uses **original fixed-point procedural chip synthesis** (`g_sm_lead_notes`, `g_sm_bass_notes`, `g_sm_arp_notes`, `uint32_t` phase accumulators + LUTs, zero heap allocation, zero float division) to demonstrate 7 chip topologies (`SPC700`, `YM2612 + SN76489`, `Game Boy DMG`, `NES 2A03`, `SN76489`, `GBA PWM`, `NGPC T6W28`). **No copyrighted `.spc`/`.vgm`/`.mp3` soundtrack rips or game melodies are bundled.**

---

## 3. Track 1 Data Enrichment Before -> After Summary

Executed via `tools/enrich_library_v56.py` (with resumable 50-item atomic checkpointing), `tools/validate_harvest.py --strict --sd /tmp/r36hd_sd`, `curator_store_v3.py`, and `tools/build_search_index.py`:

| Metric | Baseline (Pre-M1, `c93366d`) | Post-Repair (Verified on Disk) | Delta / Notes |
|---|---:|---:|---|
| Canonical catalog (`catalog.tsv`) | `6,120` | `6,120` | Exact parity (`available_on_sd: 6,120`) |
| Verified dated games (`year_provenance.json`) | `3,974` | `4,965` | **+991** (`3,574` libretro-db, `400` platform_release_row, `969` Wikidata `P577`, `22` Wikipedia lead) |
| Undated games remaining (`year == 0`) | `2,146` | `1,155` | **-991** undated games |
| `multi_source_harvest.json` entries | `5,264` (`861` absent) | `6,120` (`3,932` Wikidata, `6,120` Libretro, `2,187` Libretro-only) | Canonical 1:1 with `catalog.tsv` (`5` stale non-catalog IDs removed) |
| `harvest` `wiki_title` / `extract_en` | `3,972` / `3,972` | `3,933` / `3,933` | Disambiguations & non-games purged; genuine disambiguated games recovered |
| `harvest` `wiki_pt_title` / `extract_pt` | `1,337` / `530` | `1,343` / `1,287` | **+6** `wiki_pt_title` / **+757** verified `extract_pt` |
| True empty EN stubs (`extract_en` & `story_en` both empty) | `1,073` (+`1,078` partial `harvest`-empty) | `1,155` | Honestly left empty where no verifiable video-game article exists (no filler) |
| `catalog.tsv` `dev` / `pub` / `genre` / `players` | `5,364` / `5,452` / `5,476` / `3,417` | `5,760` / `5,804` / `5,914` / `3,577` | **+396** / **+352** / **+438** / **+160** |
| `catalog.tsv` `story_en` / `hook_en` | `5,007` / `5,012` | `4,963` / `4,968` | Purged non-game/disambig stubs & fixed `1,260` truncated endings |
| `catalog.tsv` `story_pt` / `hook_pt` | `2,747` / `2,755` | `3,155` / `3,125` | **+408** PT stories / **+370** PT hooks (`1,256` `Wikipedia PT` sources in `catalog.tsv`) |
| Deep dossiers (`deep_dossiers.json`) | `254` (`41` curated + `213` wiki) | `2,921` (`41` curated + `2,880` wiki: `873` EN+PT, `2,007` EN-only) | **+2,667** dossiers (`0` disambig/non-game; per-section PT checked) |
| `enrichment_tiers` sum | `6,102` (18 gap) | `6,120` (`41 + 2,880 + 2,020 + 1,179`) | **6,120 / 6,120 exact** |
| Verified press scores (`verified_opinions.json`) | `169` games | `121` games (`139` reviews, `via_wikipedia`) | Purged score-boundary, `except <plat>`, & cross-platform mismatches |
| Cross-platform ports (`rel_type = 4`) | `0` | `3,722` | **+3,722** |
| `validated_covers` / `r565_variants_baked` | `5,873` / `0` | `5,888` / `6,107` | **+15** covers / **+6,107** baked |
| `timeline_years_count` | `27` | `29` | **+2** (`invariant_library_minus_museum == 0`, `invariant_library_minus_timeline_all == 0`) |
| `curator_store.cdb3` disk / resident index | `12.04 MiB` / `842,577 B` (`0.804 MiB`) | `18.52 MiB` (`19,417,809 B`) / `850,216 B` (`0.811 MiB`) | +6.48 MiB on disk / +7.5 KiB index |
| `curator_search.idx` (`CSX1`) | `493,186 B` (`8,184` terms, `59,045` postings, `18,604` edges) | `504,858 B` (`8,267` terms, `60,676` postings, `20,357` edges) | `game_count == 6,120` exact (`493.0 KiB`) |
| `CSP1` binary packs (`secrets` + `journeys` + `hardware`) | `—` | `23,160 B` + `14,046 B` + `11,497 B` = **`48,703 B`** (`47.56 KiB`) | `< 64 KiB` budget verified |

**Sources, Attribution & SD Sync:**
- **Attributions:** Wikipedia EN & PT (`Wikipedia (CC BY-SA)`), Wikidata (`CC0 1.0`, properties `P577`, `P178`, `P123`, `P136`, `P179`, `enwiki`/`ptwiki` sitelinks), Libretro Database / No-Intro `.dat` (`Libretro DB`), and `Curator OS Editorial`.
- **SD Mirror Sync:** Updated artifacts (`curator_store.cdb3`, `curator_search.idx`, `catalog.tsv`, `secrets_pack.bin`, `journeys_pack.bin`, `hardware_pack.bin`, and `r565/` variants) were atomically synced to `/tmp/r36hd_sd/frogui/curator/`, keeping the live Studio preview (`http://127.0.0.1:8765/`) in sync while leaving all user files untouched.
- **Validation Gate:** `python3 tools/validate_harvest.py --strict --sd /tmp/r36hd_sd` passed with **0 rejections**.

---

## 4. User Data Separation, Migration & Rollback Notes

### 4.1 Replaceable Editorial Packs vs. Preserved User State

| Category | Exact Paths (on SD `<SD_ROOT>/frogui/...` or `curator-data/`) | Ownership & Lifecycle |
|---|---|---|
| **Replaceable Editorial Packs** | `frogui/curator/curator_store.cdb3`, `frogui/curator/curator_search.idx`, `frogui/curator/secrets_pack.bin`, `frogui/curator/journeys_pack.bin`, `frogui/curator/hardware_pack.bin` (+ `curator-data/catalog.tsv`, `curator-data/search_index.sqlite`) | Generated by `curator_store_v3.py` & `tools/build_search_index.py` (`.gitignore`d binaries). Safe to overwrite or roll back without touching personal data. |
| **Preserved User State (Existing)** | `frogui/favorites.txt` *(read-only seeding)*, `frogui/recent.txt`, `frogui/curator/user_status.tsv`, `frogui/curator/user_shelves.tsv`, `frogui/curator/journal.tsv`, `frogui/curator/playtime.tsv`, `frogui/curator/prefs.cfg`, `frogui/curator/game_overrides.tsv` | Owned exclusively by the player & runtime (`curator_model.h`, `curator_tokens.h`, `curator_emu.h`, `curator_os.c`, `zhijack_r36hd.sh`). Never overwritten by catalog rebuilds. |
| **Preserved User State (New `#v1` Files)** | `frogui/curator/user_journeys.tsv`, `frogui/curator/user_reading.tsv`, `frogui/curator/user_passport.tsv` | Versioned `#v1` TSVs in `curator_model.h` (`user_journeys_load/save`, `user_reading_load/save`, `user_passport_load/save`). Timestamps store `0` whenever `!curator_clock_is_valid()`. |

### 4.2 Legacy ID Migration & Atomic Write Guarantees
- **Identity Preservation (`id_migration.json` + `cdb3_find_id()`):** `curator_store_v3.py` writes `curator-data/id_migration.json` deterministically (`sort_keys=True`, currently `1,223` old-to-canonical mappings) and embeds the `old_id_str -> new_game_idx` table directly inside `curator_store.cdb3`. On load, `cdb3_find_id()` (`curator-os/curator_cdb3.h:618-630`) checks exact canonical `id_str` first and falls back to `g_cdb3.migs[]`. Every game-keyed user loader (`db_load_user_status()`, `favorites.txt` seeding, `journal_load()`, `db_load_hidden_and_shelf()`, `user_journeys_load()`, `user_journey_set_state()`, `user_journey_progress()`) resolves through `cdb3_find_id()`, so favorites, playtime, ratings, notes, shelf pins, and journey progress survive catalog ID updates.
- **Read-Only `favorites.txt` Seeding:** `db_load_user_status()` (`curator-os/curator_model.h:425-528`) reads `<SD_ROOT>/frogui/favorites.txt` only to seed `favorite = 1` when `user_status.tsv` has no explicit entry for that game, and **never** modifies or overwrites `favorites.txt`.
- **Atomic Write Pattern:** All user-state saves (`db_save_user_status()`, `db_save_hidden_and_shelf()`, `journal_save()`, `user_journeys_save()`, `user_reading_save()`, `user_passport_save()`, `curator_prefs_save()`, `emu_save_overrides()`, `recent.txt`, `frogui_launch.txt`) and all Python store/pack outputs (`curator_store_v3.py:atomic_write_bytes`, `tools/build_search_index.py`) write to a same-filesystem `.tmp` file, call `fflush()` + `fsync(fileno(f))` + `fclose()`, and atomically swap via `rename()` / `os.replace()`.

### 4.3 Step-by-Step SD Backup & Rollback Commands (`backups/sd_curator_pre_v56/`)

A verified **143 MB** pre-v5.6 snapshot exists at `backups/sd_curator_pre_v56/` (containing `curator_store.cdb3`, `curator_search.idx`, `prefs.cfg`, `user_status.tsv`, `logs/`, and `r565/`).

#### 1. Back Up Current SD User State Before Making Changes
```bash
SD=/tmp/r36hd_sd   # or /Volumes/R36HD for the physical microSD card
STAMP=$(date +%Y%m%d_%H%M%S)
mkdir -p "backups/sd_user_${STAMP}"
cp -a "$SD/frogui/favorites.txt" "$SD/frogui/recent.txt" "backups/sd_user_${STAMP}/" 2>/dev/null || true
for f in user_status.tsv user_shelves.tsv journal.tsv playtime.tsv user_journeys.tsv user_reading.tsv user_passport.tsv prefs.cfg game_overrides.tsv; do
  [ -f "$SD/frogui/curator/$f" ] && cp -a "$SD/frogui/curator/$f" "backups/sd_user_${STAMP}/"
done
```

#### 2. Roll Back Replaceable Editorial Store & Index to Pre-v5.6 (Preserving User State)
Use atomic `.tmp` + `mv` swaps so `curator_store.cdb3` and `curator_search.idx` roll back cleanly **without overwriting** your current `user_*.tsv`, `journal.tsv`, `playtime.tsv`, `prefs.cfg`, `favorites.txt`, or `recent.txt`:
```bash
SD=/tmp/r36hd_sd   # or /Volumes/R36HD
BK=backups/sd_curator_pre_v56

# Verify backup integrity before restoring
ls -lh "$BK/curator_store.cdb3" "$BK/curator_search.idx"

# Atomically restore pre-v5.6 CDB3 store & CSX1 search index
cp "$BK/curator_store.cdb3" "$SD/frogui/curator/curator_store.cdb3.tmp" && mv "$SD/frogui/curator/curator_store.cdb3.tmp" "$SD/frogui/curator/curator_store.cdb3"
cp "$BK/curator_search.idx" "$SD/frogui/curator/curator_search.idx.tmp" && mv "$SD/frogui/curator/curator_search.idx.tmp" "$SD/frogui/curator/curator_search.idx"

# Remove v5.6.1 CSP1 sidecar packs (v5.6 / pre-v5.6 binaries ignore them; clean removal keeps state tidy)
rm -f "$SD/frogui/curator/secrets_pack.bin" "$SD/frogui/curator/journeys_pack.bin" "$SD/frogui/curator/hardware_pack.bin"
```

#### 3. Optional Full Pre-v5.6 Snapshot Restore (Including `prefs.cfg` & `user_status.tsv`)
Only run this if you explicitly want to revert preferences and `user_status.tsv` back to the pre-v5.6 snapshot as well:
```bash
SD=/tmp/r36hd_sd   # or /Volumes/R36HD
BK=backups/sd_curator_pre_v56
cp "$BK/prefs.cfg" "$SD/frogui/curator/prefs.cfg.tmp" && mv "$SD/frogui/curator/prefs.cfg.tmp" "$SD/frogui/curator/prefs.cfg"
cp "$BK/user_status.tsv" "$SD/frogui/curator/user_status.tsv.tmp" && mv "$SD/frogui/curator/user_status.tsv.tmp" "$SD/frogui/curator/user_status.tsv"
```
