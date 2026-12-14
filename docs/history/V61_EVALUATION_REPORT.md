# Curator OS v6.1 — Real-World Evaluation, Memory & Performance Report

**Date:** 2026-12-12  
**Suite:** [`tools/test_v61_discovery_eval.py`](../tools/test_v61_discovery_eval.py) + [`tools/test_console_overhaul.py`](../tools/test_console_overhaul.py) + [`tools/test_v56_features.py`](../tools/test_v56_features.py) + [`tools/test_v6_vertical_slice.py`](../tools/test_v6_vertical_slice.py)  
**Measurement Note:** All numbers below are real outputs measured directly from the compiled C99 frontend (`build/frogui_real.dylib` on macOS Studio QA against the 6,120-game SD dataset) and the offline data compilers (`build_discovery_engine.py`, `curator_store_v3.py`, `harvest_screenshots.py`). Physical HiChip HC16xx MIPS32r2 telemetry is cited separately and clearly labeled.

---

## 1. 111-Game Diverse Cohort Evaluation (10 Required Cohorts)

Evaluated **111 unique games** spanning all 10 required real-world test cohorts:

| Cohort | Games Tested | What Was Verified | Result |
| :--- | ---: | :--- | :---: |
| Popular classics (*SMW, Chrono Trigger, Sonic 2, ALTTP, SF2, Super Metroid, DKC, Mega Man 2, Aria of Sorrow, Pokémon Emerald*) | 10 | **0 / 10** leaked into Hidden Gems Radar (`0%` false-positive rate on household blockbusters) | **PASS** |
| Obscure & cult hidden gems (*Goof Troop, Arcus Odyssey, Klonoa, Knuckles' Chaotix, Journey to Silius, Demon's Crest, StarTropics, etc.*) | 14 | Every entry has bilingual *"Why should I play this?"*, controlled qualities, confidence tier, and evidence basis | **PASS** |
| Games with very few opinions (`1` post) | 12 | Single non-specific opinion never promoted to `high` confidence or Brazilian shelf | **PASS** |
| Games with conflicting opinions (positive + negative) | 12 | Conflicting flag (`flags & 2`) and honest mixed-note disclosure preserved | **PASS** |
| Games with zero community evidence | 12 | `0` fabricated opinions; `0` zero-evidence games claiming community voices | **PASS** |
| Different console versions (*Aladdin, Shadowrun, MK II, Earthworm Jim, Cool Spot, Sonic 1*) | 13 | Exact platform separation; `0` cross-platform insight contaminations; distinct documented port edges | **PASS** |
| Brazilian regional releases (*Mônica, Chapolim, Sítio, 20 em 1, Show do Milhão, Top Gear, Phantasy Star SMS, ISS Deluxe, etc.*) | 11 | Verified on Brazilian Memory Shelf with explicit historical vs. community evidence separation | **PASS** |
| Multilingual / Japanese rescued titles (`JA / ES / FR`) | 12 | `0` CJK/emoji font tofu leaks; original language code preserved (`JA / ES / FR`) | **PASS** |
| Franchise sequels (*Mega Man 2/3/5, Sonic 2/3, DKC 2/3, Top Gear 2/3000, SoR 3, Golden Sun TLA, BoF II*) | 11 | Distinct canonical IDs; `0` duplicated title suggestions | **PASS** |
| Ambiguous titles (*Aladdin, Batman Returns, Jurassic Park, Lion King, Alien 3, RoboCop*) | 12 | `0` invalid or mismatched game IDs across all 4,747 structured insights | **PASS** |

---

## 2. Quality, Accuracy & Anti-Viral Invariants

| Evaluation Metric | Measured Value | Target / Rule |
| :--- | ---: | :--- |
| False-positive popular classics in Hidden Gems Radar | **0** | `0` |
| Unsupported Radar explanations (missing `why_play` / evidence / qualities) | **0** | `0` |
| Duplicated title suggestions in Hidden Gems Radar | **0** | `0` |
| Invalid or orphan `game_id` mappings (insights + radar + Brazil + opinions) | **0** | `0` |
| Platform-contaminated insights or recommendations | **0** | `0` |
| Single-isolated-PT-tweet leaks into Brazilian Memory Shelf | **0** | `0` |
| CJK / Emoji tofu leaks in v6.1 discovery strings | **0** | `0` |
| Anti-viral dominance test (`1` viral post w/ `5,000` likes vs `10` independent detailed recs w/ `5` likes each) | **33.70 vs. 89.72** | `10 indep >> 1 viral` (**PASS**) |
| Mystery Cartridge — Hidden Gem Edition anti-repeat (`12` consecutive draws) | **12 / 12 unique** | `12 / 12` (**PASS**) |
| First-Run Language Picker (`EN` & `PT-BR` selection + modal dismissal) | **PASS (both)** | Clean apply + persist |

---

## 3. Discovery Engine & Screenshot Coverage

| Dataset / Index | Measured Coverage | Notes |
| :--- | :--- | :--- |
| Canonical Catalog (`catalog.tsv` / `curator_store.cdb3`) | **6,120 / 6,120** (`100.0%`) | `41` manually curated + `6,079` bilingual PT-BR/EN dossiers (`invariant = 0`) |
| Structured Community Insights (`community_insights.json`) | **4,747 insights** across **1,922 games** | Derived from EN/PT/JA/ES/FR posts; real `source_post_id` & original editorial summaries |
| Hidden Gems Radar (`v6_discovery.bin` / `hidden_gems_radar.json`) | **76 qualified gems** (`10 high`, `66 medium` = `1.24%` of catalog) | High-precision filter: positive evidence + obscurity + non-blockbuster gates |
| Brazilian Memory Shelf (`v6_discovery.bin` / `brazil_memory_shelf.json`) | **63 verified games** (`40 high`, `23 medium`) | Verified BR history (TecToy/Brazil) OR `>=2` independent BR community voices |
| Algorithmic *"If You Love This, Try..."* Links (`v6_discovery.bin`) | **8,560 local links** across **2,540 games** | Strictly local SD games, separated from `14,339` documented relations |
| Verified Game Screenshots (`gallery_manifest.json` + `.r565`) | **6,071 / 6,097 console games (`99.57%`)** — **19,211 images** | `6,001` (`>=2`), `4,472` (`>=3`), `2,667` (`=4`), including `1,291` real headless-emulated captures (`550` ROMs) |
| Studios & Creators Hall (`v6_entities.bin`) | **96 entities** (`48` studios + `48` creators), **90 `.r565` logos/portraits** | `3,902` games linked to Studios + `273` to Creators |
| Secrets & Legends (`secrets_pack.bin`, normalized tags) | **277 games / 326 entries** (`133.7 KiB` on disk, lazy-loaded) | Automatically uses lazy on-demand disk reads (`>44 KiB`), keeping resident CSP1 at `36.0 KiB` |

---

## 4. Measured Memory & Performance (Compiled C99 Runtime)

### A. Discovery Engine Evaluation Run (`tools/test_v61_discovery_eval.py`, macOS Studio QA)

| Metric | Measured Value | Budget / Guardrail |
| :--- | ---: | :--- |
| `v6_discovery.bin` on-disk size | **289.9 KiB** (`296,870 B`) | Compact offline CSP1 pack |
| `v6_discovery.bin` RAM footprint (`v6_disc_bytes`) | **273.2 KiB** (`279,707 B`) | Resident O(1) lookup for all 6,120 games |
| `v6_discovery.bin` cold load latency (`v6_disc_load_us`) | **2.26 ms** (`2,257 µs`) | `< 10 ms` |
| Resident CSP1 packs (`csp_bytes`, lazy `secrets_pack.bin`) | **36.0 KiB** (`36,905 B`) | `< 64 KiB` (**PASS**) |
| Resident CDB3 catalog index (`index_bytes`) | **854.4 KiB** (`874,921 B`) | `< 1.0 MiB` |
| Total tracked frontend memory (`own_total_bytes`) | **2.68 MiB** (`2,811,503 B`) | `< 4.8 MiB` (**PASS**) |
| Average frame render time (`frame_avg_us`) | **0.235 ms** (`235 µs`) | `16.67 ms` @ 60 FPS |
| Runtime PNG fallbacks (`png_fallbacks`) | **0** (`19` native `.r565` hits) | `0` (**PASS**) |

### B. Full Regression Suite Summary

| Automated Test Suite | Result | Peak Tracked RAM (`own_total_bytes`) | `csp_bytes` | PNG Fallbacks |
| :--- | :---: | ---: | ---: | ---: |
| `tools/test_v61_discovery_eval.py` (111 games + 5 experiences + First-Run Language Picker) | **PASS** | `2.68 MiB` | `36.0 KiB` | `0` |
| `tools/test_v6_vertical_slice.py` (96 entities, 720 voices, 10-game slice) | **23 / 23 PASS** | `2.82 MiB` | `37.5 KiB` | `0` |
| `tools/test_v56_features.py` (Beyond Emulation Phases A–D, migration, lazy secrets) | **21 / 21 PASS** | `3.41 MiB` | `36.0 KiB` | `0` |
| `tools/test_console_overhaul.py` (10 navigation flows + 10 lifecycle stages) | **10 / 10 PASS** | `3.72 MiB` | `36.0 KiB` | `0` |
| **Physical R36HD MIPS32r2 Hardware Baseline (v5.5–v6.0)** | **Verified** | `8.6–22.3 MiB VmRSS` (`69–79 MB` free in-game) | — | `0` (`0.87–1.78 ms` avg frame) |

*Note: v6.1 binaries (`build/frogui_libretro_mips.so`, `1.6 MB`; `build/curator_usb_bridge_mips`, `32 KB`; `build/curator_mac_usb.ko`, `10 KB` with zero-`$gp` ABI gate pass) have been cross-compiled cleanly and are ready for deployment onto the physical R36HD handheld via USB-C OTA or SD card.*
