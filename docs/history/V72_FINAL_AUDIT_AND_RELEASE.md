# Curator OS v7.2.0 — Final Audit, Verification & Release Notes

**Baseline Audited:** `v7.1` (`c7496bc96ec97362d079bd25e89c2a340b3d3ab7`)  
**Release Version:** `7.2.0` (`discovery_manifest.json` schema `7.2.0`, `info->library_version = "7.2.0"`)  
**Paid API Spend in This Finishing Pass:** `$0.00` (zero X or Anthropic calls)

---

## 1. Real Audit Findings Fixed in v7.2.0

Before implementing any new UI flow, the v7.1 catalog, discovery outputs, editorial copy, and documentation were audited end to end:

1. **Household Blockbuster ID Mismatch (Fixed):** `CANONICAL_BLOCKBUSTER_IDS` in `tools/build_discovery_engine.py` contained long slug variants (`snes_the_legend_of_zelda_a_link_to_the_past`, `sega_sonic_the_hedgehog_2`) while `catalog.tsv` uses canonical short IDs (`snes_zelda_alttp`, `sega_sonic_2`, `snes_super_mario_rpg`, `sms_alex_kidd`, `SMS_phantasy_star`, `snes_top_gear`, `sega_streets_of_rage`, etc.), and hyphenated titles like `Pokemon - Blue Version` slipped past the license regex. Aligning exact catalog IDs and tightening `MASS_LICENSE_NOISE_RE` reduced household blockbuster leaks in Discovery Vault and Forgotten Masterpiece to **`0`**.
2. **Wikipedia-Lead Boilerplate & Malformed Quotes (Fixed):** Replaced **31** `"X is a 199X video game developed by..."` boilerplate hooks (`hook_en` and `hook_pt`) across flagship and top discovery entries (*Chrono Trigger*, *Plok!*, *A Link to the Past*, *Super Metroid*, *Mega Man 2*, *Sonic 2*, *Gunstar Heroes*, *Phantasy Star IV*, *Aria of Sorrow*, *Metroid Fusion*, *Golden Sun*, etc.) and cleaned **54** malformed nested quote artifacts (`“"` / `""`) in `curator-data/deep_dossiers.json`, rebuilding `curator_store.cdb3` cleanly (`invariant_library_minus_museum = 0`, `orphan_opinion_ids = []`).
3. **Generic Discovery Vault Fallback Copy (Fixed):** Updated `why_play_en` / `why_play_pt` generation to preserve and cleanly trim genuine editorial hooks instead of collapsing into generic `"Overlooked <console> gem praised for..."` templates.
4. **Stale Cross-Document Numbers (Fixed):** Eliminated contradictory v6.1 / v7.0 / v7.1 counts across `README.md`, `CHANGELOG.md`, and release docs by anchoring every public count to one authoritative manifest: [`curator-data/discovery_manifest.json`](../curator-data/discovery_manifest.json) (`schema_version: "7.2.0"`).

---

## 2. Authoritative Dataset & Discovery Counts (`schema_version: "7.2.0"`)

| Metric | Verified Count | Source |
|---|---|---|
| Catalog Games (9 Consoles + Ports) | `6,120` | `curator-data/catalog.tsv` |
| Bilingual Deep Dossiers | `6,120` (`100%`) | `curator-data/deep_dossiers.json` |
| Verified Gameplay Screenshots (`.r565`) | `19,211` (`6,071 / 6,097` console games = `99.57%`) | `curator-data/gallery_manifest.json` |
| Structured Community Insights | `5,220` (`1,934` games) | `curator-data/community_insights.json` |
| Discovery Vault Unique Games | `448` (`9` consoles) | `curator-data/hidden_gems_radar.json` |
| — Certified Hidden Gems | `91` (`0` blockbuster leaks) | `v6_discovery.bin` (`cat_mask & 1`) |
| — Community Discoveries | `320` | `v6_discovery.bin` (`cat_mask & 2`) |
| — Forgotten & Curious | `183` | `v6_discovery.bin` (`cat_mask & 4`) |
| — **Forgotten Masterpieces (Guided Session)** | **`90`** (interleaved across all `9` consoles) | `v6_discovery.bin` (`cat_mask & 8`) |
| Brazilian Memory Vault | `74` (`51` high + `23` medium confidence) | `curator-data/brazil_memory_shelf.json` |
| Documented / Algorithmic Relationships | `14,339` / `13,068` (`3,553` games) | `relations_v21.json` / `v6_discovery.bin` |
| Creators & Studios (`90 / 96` baked logos/portraits) | `96` (`48` + `48`) | `curator-data/entities_v6.json` |
| Curator Magazine Essays | `30` bilingual essays | `curator-data/exhibitions.tsv` |
| Voz do Sofá Player Cards | `720` (`4 × 180`) | `curator-data/voices_v6.json` |
| Secrets & Legends (lazy-loaded) | `326` sourced entries (`277` games) | `curator-data/secrets_legends.json` |
| Compliance Guarantees | `0` ROMs · `0` BIOS · `0` API keys · `0` verbatim restricted dumps | `discovery_manifest.json` |

---

## 3. The 5-Stage `FORGOTTEN MASTERPIECE` Guided Discovery Session

Implemented in [`curator-os/curator_v7_session.h`](../curator-os/curator_v7_session.h) as `SCR_FM_SESSION`, launched directly from the Discovery Vault (`START · Masterpiece`) without adding any new top-level navigation tab or second recommendation algorithm:

- **Offline Mood Adapter (`tools/build_discovery_engine.py`, `cat_mask |= 8`):** Reuses the existing Discovery Engine to select **90** locally playable (`available == 1`) Forgotten Masterpieces balanced across all 9 consoles (`32x, SMS, gb, gba, gg, nes, ngpc, sega, snes`), requiring real gameplay artwork, non-boilerplate bilingual editorial hooks, and real community/critical/artistic merit.
- **Stage 1 — Invitation:** Full-bleed spotlight (*"FORGOTTEN MASTERPIECE — Brilliant games that deserved a louder legacy."*), `Start Discovery`, inline `How Curator Chooses` methodology panel, and `Back`.
- **Stage 2 — The Reveal:** Rare-cartridge vitrine with full-bleed gameplay art, concise editorial hook, player praise highlights, transparent evidence strength, `Play`, `Explore Further`, and `Next Gem`.
- **Stage 3 — Why It Matters:** Two-column print-magazine spread separating signature gameplay qualities, historical/artistic merit from real CDB3 dossier blocks, community perspective, and one verified surprising detail (`secrets_pack.bin` or dossier trivia) when available.
- **Stage 4 — Museum Connections:** Dynamically resolved exclusively from verified IDs — Studio Hall, Creator Hall, Historical Timeline year jump, Related Games, Curator Magazine, Version Explorer, and Sound Museum. Because stage (`0..4`) and candidate index live in `g_st.sub_tab` and `g_st.param`, `nav_push()` / `nav_pop()` preserves complete session state at **0 bytes extra `NavState` overhead** — pressing `B` from any Museum wing returns to the exact Stage 4 screen and game.
- **Stage 5 — Play or Continue Exploring:** `Play Now`, `Save to Shelf` (`R2`), `Enter Museum`, `Another Forgotten Masterpiece` (`SELECT`, 32-game anti-repeat ring), and `Finish Session`.
- **Controller Contract:** `D-Pad` navigate · `A` confirm · `B` back · `START` Play Now · `SELECT` another candidate · `L1/R1` previous/next candidate · `R2` Save to Shelf. All transitions are interruptible and respect Reduce Motion.

---

## 4. Build, Automated Test & Visual Acceptance Results

### Native Builds (`./build_curator.sh both`)
- **macOS Studio Library:** `build/frogui_real.dylib` (`914 KB`)
- **R36HD MIPS32r2 Libretro Frontend:** `build/frogui_libretro_mips.so` (`1.7 MB`)
- **R36HD USB Bridge:** `build/curator_usb_bridge_mips` (`32 KB`)
- **R36HD USB Kernel Module:** `build/curator_mac_usb.ko` (`10 KB`, **ABI GATE PASS**: `.text=3404B, $gp/$k0/$k1=0, ext_R_MIPS_26=0`)

### All 5 Automated C99 Suites — 100% PASS
1. `python3 tools/test_v72_final_polish.py` — **12 / 12 PASS**:
   - `0` household blockbuster leaks; `90 / 90` Forgotten Masterpieces across all `9` consoles
   - Full Stage 1 → 2 → 3 → 4 → Studio Hall (`scr=12`) → `[B]` Back (`scr=15, stg=3, gi=329/329`) → Stage 5 → `[R2]` Save to Shelf persisted (`sega_arcus_odyssey`)
   - `12 / 12` anti-repeat unique draws; live PT-BR switch clean; `0` PNG fallbacks
2. `python3 tools/test_v61_discovery_eval.py` — **PASS** (`112` diverse games, `radar=448`, `cats=[91, 320, 183]`, `brazil=74`, Language-Aware ROM selection `CT(EN)=USA`, `CT(PT)=PT-BR`, `Monica(EN)=Brazil`, `0` CJK tofu, `12/12` Mystery unique, `0` PNG fallbacks)
3. `python3 tools/test_v6_vertical_slice.py` — **23 / 23 PASS**
4. `python3 tools/test_v56_features.py` — **21 / 21 PASS** (`own=4.01 MiB`, `csp=36 KB`, `png=0`)
5. `python3 tools/test_console_overhaul.py` — **10 / 10 PASS** (`PEAK=4.06 MiB <= 4.30 MiB` cap, `PEAK Covers=1508 KB <= 1536 KB`, `0` PNG fallbacks)

### Memory & Frame Timing (Measured Honestly on macOS C99 Host — NOT Physical R36HD Hardware)
- **Cold Boot Tracked Memory:** `2.80 MiB` (`2,933,014 B`), `0` PNG fallbacks
- **Forgotten Masterpiece Guided Session Peak:** `3.73 MiB` (`3,911,896 B`), `767 us` (`0.77 ms`) average frame time on macOS host
- **Full 10-Stage Stress Suite Peak (`test_console_overhaul.py`):** `4.06 MiB` (`<= 4.30 MiB` R36HD tracked pool cap), `496–800 us` average frame time on macOS host
- **Offline Pack Sizes:** `curator_store.cdb3` (`55 MB` lazy-loaded), `v6_discovery.bin` (`478 KiB` disk / `452.8 KiB` RAM), `v6_voices.bin` (`247 KiB`), `secrets_pack.bin` (`131 KiB` lazy-loaded), `v6_entities.bin` (`44 KiB`), `journeys_pack.bin` (`15 KiB`), `hardware_pack.bin` (`11 KiB`)

### Real `640×480` Visual Acceptance Captures (`docs/screenshots/v72_final/`)
All 14 native `640×480` captures were generated by the compiled C99 binary and inspected visually:
`01_home.png`, `02_discovery_vault.png`, `03_fm_invitation.png`, `03b_fm_how_curator_chooses.png`, `04_fm_reveal.png`, `04b_fm_reveal_ptbr.png`, `05_fm_why_it_matters.png`, `06_fm_museum_connections.png`, `07_museum_grand_hall.png`, `08_game_details.png`, `09_magazine.png`, `10_voz_do_sofa.png`, `11_passport_milestones.png`, `12_fm_stage5_play_and_shelf.png`.

---

## 5. Honest Remaining Limitations

- **Physical R36HD Hardware Benchmarks:** Frame timings above were measured on the compiled native C99 `frogui_real.dylib` running on macOS. Physical HiChip HC16xx MIPS32r2 frame pacing and SD card latency must be profiled directly on an attached R36HD unit (Settings provides *Reduce Motion* and *Static Backgrounds* for lower-powered playback).
- **Heuristic Ranking Weights:** Discovery weights in `discovery_manifest.json` remain explicitly marked `heuristic_uncalibrated` until calibrated against real multi-user play sessions.
- **Original-Language Community Coverage:** Approximately `68%` of catalog games (`4,186 / 6,120`) still have zero verified community X posts and rely on historical dossiers and curated metadata rather than fabricated player opinions.
- **No Battery RTC on R36HD:** Because the R36HD lacks a battery-backed real-time clock offline, Museum Progression intentionally avoids calendar streaks or daily timers and bases milestones solely on persisted SD activity.
