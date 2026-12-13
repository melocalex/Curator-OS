# Curator OS v7.1 — The Living Cartridge Museum

> **Curator OS should make you fall in love with a game before you even press Play.**

**Curator OS** is an offline-first, controller-native (`640×480` RGB565 C99) retro gaming console OS, interactive video game museum, and community-driven discovery engine built for the **R36HD** handheld (`HiChip HC16xx MIPS32r2`) and developed/previewed live on macOS via **R36HD Studio**.

Instead of presenting a plain spreadsheet of ROM filenames, Curator OS turns a handheld library of **6,120 games** into a living cartridge museum — combining **full-bleed gameplay photography**, **dual-font console & print-magazine typography**, **bilingual historical dossiers (English & Português do Brasil)**, **5,220 structured community insights**, **450 ranked discoveries across 3 honest categories (`112` Certified Hidden Gems)**, **14,339 documented + 13,068 algorithmic game relationships**, **96 creators & studios**, **30 Curator Magazine essays**, **hardware & chiptune exhibits**, **74 verified Brazilian gaming memories**, and **100% offline Museum Progression (Curator XP, 7 Archivist Ranks, 24 Handcrafted Milestones, 3 Curatorial Missions & 5 Unlockable Collector Palettes)**.

---

## Visual Tour — Real Native `640×480` Output (Curator OS v7.0)

Every screenshot below was captured directly from the compiled C99 frontend (`640×480` RGB565 — zero desktop mockups):

| First-Run Language Picker | Home — Play Stage & Museum Portals |
|---|---|
| ![First-Run Language Picker](docs/screenshots/v61_00_first_run_language.png) | ![Curator OS v7 Home](docs/screenshots/v7_after/01_home.png) |

| Discovery Vault — Certified Gems (112) | Discovery Vault — Community Picks (321) |
|---|---|
| ![Discovery Vault Certified](docs/screenshots/v7_after/04_hidden_gems_radar.png) | ![Discovery Vault Community](docs/screenshots/v7_after/14_vault_community.png) |

| Discovery Vault — Forgotten & Curious (191) | Game Details — Full-Bleed Stage & Why People Love It |
|---|---|
| ![Discovery Vault Curious](docs/screenshots/v7_after/15_vault_curious.png) | ![Game Details](docs/screenshots/v7_after/03_details_about.png) |

| Living Museum — Grand Hall & Archive | Historical Timeline (1983–2008) |
|---|---|
| ![Living Museum](docs/screenshots/v7_after/05_museum_archive.png) | ![Historical Timeline](docs/screenshots/v7_after/06_timeline.png) |

| Curator Magazine — Cover Stage & Index | Curator Magazine — Editorial Feature Reader |
|---|---|
| ![Magazine Cover Stage](docs/screenshots/v7_after/07_magazine_list.png) | ![Magazine Article](docs/screenshots/v7_after/08_magazine_article.png) |

| Mystery Cartridge — Progressive Clues & Reveal | Brazilian Memory Vault — TecToy & Locadoras |
|---|---|
| ![Mystery Revealed](docs/screenshots/v7_after/16_mystery_revealed.png) | ![Brazilian Memory Vault](docs/screenshots/v7_after/13_brazil_shelf.png) |

| Voz do Sofá — Player Perspectives | Creators & Studios Hall (90/96 Baked Logos & Portraits) |
|---|---|
| ![Voz do Sofa](docs/screenshots/v7_after/09_voz_do_sofa.png) | ![Studios Hall](docs/screenshots/v7_after/11_studio_hall.png) |

| Console Library (99.57% Real Gameplay Art) | Warm Parchment Day Mode |
|---|---|
| ![Console Library](docs/screenshots/v7_after/02_library.png) | ![Day Mode Home](docs/screenshots/v7_after/17_home_day_en.png) |

| Curator Rank, XP & Collector Unlocks | Offline Curatorial Missions & 24 Milestones |
|---|---|
| ![Curator Rank Overview](docs/screenshots/v7_after/18_progression_overview.png) | ![Missions and Milestones](docs/screenshots/v7_after/19_missions_trophies.png) |

| Unlockable Collector Theme — Famicom Crimson & Gold | Unlockable Collector Theme — TecToy Brazil Edition |
|---|---|
| ![Famicom Collector Theme](docs/screenshots/v7_after/20_theme_famicom_gold.png) | ![TecToy Brazil Theme](docs/screenshots/v7_after/21_theme_tectoy_brazil.png) |

---

## What's New in v7.1 — Wave 2 Discovery Boost & Offline Museum Progression

- **Targeted X Research Wave 2 (`274` Borderline Games → `+34` New Certified Hidden Gems):**
  - Ran multilingual alias/original-title X queries across all `274` borderline candidates (`134` games enriched, `+482` real gaming posts translated & noise-filtered via Anthropic Haiku 5.5 Batch).
  - **Structured Insights:** `4,747` → **`5,220`** across `1,934` games (`2,207` games with clean X posts).
  - **Certified Hidden Gems:** `78` → **`112`** (`+43.6%`), alongside **`321` Community Picks**, **`191` Forgotten & Curious** (`450` unique discoveries), and **`74` Brazilian Memory Vault** titles (`51` high-confidence).
- **100% Offline Museum Progression & Collector Rewards (`curator-os/curator_v7_progression.h`):**
  - **Curator XP & 7 Archivist Ranks:** Automatically computed from real SD activity (playing games, finishing titles, exploring Discovery Vault & Brazilian Memory Vault, reading Magazine essays, completing Journeys, earning Passport Stamps, writing Journal Notes, launching Mystery Cartridges, and completing Missions) — *Visitor → Cartridge Hunter → Rental Shop Regular → Field Historian → Senior Archivist → Museum Director → Living Legend*.
  - **24 Handcrafted Museum Milestones:** Real retro-gaming achievements (*First Cartridge*, *Vault Diver*, *Certified Taste*, *Friday Rental Night*, *Child of TecToy*, *Time Traveler*, *Console Collector*, *Mystery Gambler*, *Cover to Cover*, *Journey Master*, *The Critic*, etc.) with subtle brass notifications.
  - **3 Active Offline Curatorial Missions:** Rerollable anytime with `SELECT`; pressing `A` jumps straight to that unplayed Certified Gem, Brazilian Classic, Magazine Essay, or Mystery Cartridge. Zero broken calendar/daily streaks (R36HD has no RTC battery).
  - **5 Unlockable Collector Palettes:** Ranks 2–6 unlock full console themes (*Famicom Crimson & Gold*, *Super Famicom 4-Color*, *Mega Drive Midnight Brass*, *TecToy Brazil Edition*, *Museum Emerald & Brass*) — **zero games or Museum wings are ever locked**.
- **Language-Aware Default ROM Selection:** Choosing **English** automatically launches Original (English/World) ROMs across all `295` dual-ROM titles (falling back gracefully on Brazil-only exclusives), while **Português (Brasil)** launches PT-BR translations; per-game overrides stay available in *Version Explorer*.

---

## What's New in v7.0 — "The Living Cartridge Museum"

- **3-Category Discovery Vault (`76 -> 453` unique discoveries across all 9 consoles & 3 decades):**
  - Audited why v6.1 surfaced only 76 games ([`docs/V7_DISCOVERY_FUNNEL_AUDIT.md`](docs/V7_DISCOVERY_FUNNEL_AUDIT.md)) and replaced blanket franchise bans with release-level blockbuster recognition so overlooked handheld/8-bit spin-offs are evaluated fairly on their own merits.
  - **Certified Hidden Gems (`78`)**: High-precision overlooked classics backed by multi-signal community or editorial evidence (`0` household blockbuster leaks).
  - **Community Discoveries (`322`)**: Specific player recommendations with explicit evidence transparency (`MULTIPLE VOICES` vs `1 DETAILED VOICE`).
  - **Forgotten & Curious (`184`)**: Overlooked titles distinguished by unusual mechanics, hardware feats, regional/Brazilian history, standout ports, or verified secrets.
  - Expanded controlled qualities to **16 evidence-backed tags** (`+Tight arcade feel`, `+Standout port`), separated from historical narrative and press reviews.
  - **Tactile Cartridge Vault UI:** Full-width `640×258` gameplay spotlight stage with seamless horizontal readability veil, brass museum vitrine corners, and a 5-cartridge sliding **Cartridge Display Tray** (`LEFT/RIGHT` glide, `-5px` focus lift, `L/R` category tabs, `L2` quality filter, `SELECT` surprise jump).
- **99.57% Real Gameplay Artwork Everywhere (`19,211` Pre-Baked `.r565` Screenshots):**
  - Connected `6,071 / 6,097` console games' pre-baked `.r565` gameplay screenshots directly into full-bleed stage backdrops (`gal_f`) and cover fallbacks (`gal_t`), eliminating blank gray boxes across Archive, Timeline (`8/8` visible in 1983–84), Library, Discovery Vault, Brazil Vault, Voices, Exhibitions, and Game Details.
- **Dual-Font Console + Print Magazine Typography (`0 B` extra RAM):**
  - Pairs **Chakra Petch Bold** (display headlines, titles, actions, badges) with **Source Sans 3 Regular** (editorial prose, hooks, magazine essays, player quotes) using the existing dual-font engine.
- **Living Museum & Editorial Magazine Redesign:**
  - **Home** opens directly onto a full-bleed gameplay hero + 3 first-viewport portals (*Discovery Vault*, *Living Museum*, *Mystery Cartridge*).
  - **Museum Grand Hall** adds a 5-wing entrance bar (*Creators*, *Studios*, *Voices*, *Brazil*, *Sound*).
  - **Curator Magazine** replaces stacked filter pills with a full-bleed Featured Exhibition Cover Stage and print-inspired article mastheads.
  - **Mystery Cartridge** adds `R1` progressive extra-evidence clues and reveals directly onto a full-bleed gameplay stage.
- **Zero Gamification:** No XP, coins, streaks, daily rewards, or fake achievement spam — discovery itself is the reward.

Full BEFORE vs AFTER evaluation, pixel critique, and honest limitations: [`docs/V7_BEFORE_AFTER_EVALUATION.md`](docs/V7_BEFORE_AFTER_EVALUATION.md).

---

## Feature Status Matrix (Honest Implementation Disclosure)

| Feature | Status | Details & Evidence |
|---|---|---|
| **Offline-First `640×480` C99 Console OS** | **Implemented** | Native macOS (`frogui_real.dylib`) + R36HD MIPS32r2 (`frogui_libretro_mips.so`), 100% offline from SD card |
| **Supported Systems (9 Consoles + Ports)** | **Implemented** | NES, SNES, Mega Drive/Genesis, Master System, Game Gear, Sega 32X, Game Boy / GBC, GBA, Neo Geo Pocket Color + Ports (`6,120` catalog entries) |
| **First-Run Language Picker (EN / PT-BR)** | **Implemented** | Prompts on first boot when `curator_prefs.cfg` is absent; instant live switching in Settings (`LANG_EN=0`, `LANG_PT=1`) |
| **Discovery Vault (3 Categories · 450 Games)** | **Implemented** | `v6_discovery.bin` v2 (`438.4 KiB` RAM, `3.7 ms` load): **`112` Certified** + **`321` Community** + **`191` Forgotten & Curious** (`16` controlled qualities, anti-viral dominance cap) |
| **Why People Love It & If You Love This, Try...** | **Implemented** | Controlled quality chips on `About` & `Opinions`; `14,339` documented + `13,068` algorithmic local links (`3,553` games) on `Related` |
| **Brazilian Memory Vault (TecToy & Locadoras)** | **Implemented** | **`74` gated titles** (`51` high + `23` medium confidence, `0` isolated single-tweet leaks) with full-bleed stage & Cartridge Display Tray |
| **Offline Museum Progression & Collector Themes** | **Implemented** | Curator XP, `7` Archivist Ranks, `24` Handcrafted Milestones, `3` Rerollable Curatorial Missions, `5` Unlockable Collector Palettes (`user_progression.tsv`, zero locked games) |
| **Language-Aware Default ROM Selection** | **Implemented** | English automatically launches Original (`USA`/World) ROMs on all `295` dual-ROM titles; PT-BR launches PT-BR translations; per-game override in *Version Explorer* |
| **Surprise Me — Mystery Cartridge** | **Implemented** | Connected to Discovery Vault with `32`-game anti-repeat ring (`12/12` unique verified), `R1` progressive extra clue, and full-bleed gameplay reveal |
| **Living Museum & Historical Timeline** | **Implemented** | 5-wing Grand Hall, `6,120`-game Archive, `29`-year Timeline (`1983–2008`) with Play Through History, `96` Series, Passport stamps |
| **Curator Magazine (30 Bilingual Essays)** | **Implemented** | Featured Cover Stage, gameplay photography mastheads, playable cartridge strip, reading bookmarks, Attract Mode |
| **Curator Journeys (Guided Historical Routes)** | **Implemented** | `9` curated bilingual journeys (`51` playable stops) persisted in `#v1 user_journeys.tsv` |
| **Voz do Sofá (720 Community Cards)** | **Implemented** | `4` thematic tabs (`Gems 180`, `Humor 180`, `Brazil 180`, `Dev Stories 180`) preserving original language provenance (`EN/PT/JA/ES/FR`) |
| **Creators & Studios Hall (96 Entities)** | **Implemented** | `48` Creators + `48` Studios with `90 / 96` (`93.8%`) pre-baked official `.r565` logos & portraits and bidirectional Game Details links |
| **Secrets & Legends + Version Explorer** | **Implemented** | `277` games / `326` sourced entries (`VERIFIED_FACT` vs `UNCONFIRMED_DEBUNKED`, lazy-loaded `secrets_pack.bin`); cross-platform edition comparison |
| **Inside the Machine & Sound Museum** | **Implemented** | Hardware exhibits + real-time 16-bit PCM chiptune synthesizer (silent on entry, zero exit leak, Reduce Motion respected) |
| **Accessibility & Themes** | **Implemented** | Night, Warm Day Parchment, High Contrast (`#000000`), Large Text, Reduce Motion, Static Backgrounds, UI Sounds mute |
| **Direct USB-C Live Mirror (`curator_mac_usb.ko`)** | **Experimental** | MIPS32r2 kernel module compiled & ABI-gated (`.text=3404B, $gp/$k0/$k1=0`); physical device streaming depends on host/cable setup |
| **Targeted X Research Wave 2 (`274` borderline games)** | **Implemented** | Completed (`134` games enriched, `+482` translated posts, `78 -> 112` Certified Hidden Gems, `63 -> 74` Brazilian Memories) |

---

## Architecture & Performance Benchmarks

All measurements below are real numbers recorded by our automated C99 telemetry harnesses (`tools/test_v61_discovery_eval.py`, `tools/test_console_overhaul.py`, `tools/test_v56_features.py`, `tools/test_v6_vertical_slice.py`) on the compiled v7.0 binary:

- **Binary Storage:** `curator_store.cdb3` (`CDB3` lazy-loaded dossiers + `CSX1` instant search), `journeys_pack.bin` + `hardware_pack.bin` (`36.0 KiB` resident CSP1), lazy `secrets_pack.bin` (`58.7 KiB` on demand), `v6_voices.bin` (`231.8 KiB`), `v6_entities.bin` (`42.9 KiB`), `v6_discovery.bin` v2 (`453.8 KiB` disk / `428.2 KiB` RAM, `3.5–5.2 ms` load).
- **Memory Footprint:** `2.77 MiB` cold boot → `3.65 MiB` across 17-screen tour → **`4.03 MiB` peak stress** (well within the `4.30 MiB` R36HD tracked pool cap); `0` PNG decode fallbacks (`100%` pre-baked `.r565` assets).
- **Frame Timing (macOS C99 host preview):** **`0.51 ms` (`514 us`) average** across all 17 v7 screens (`0.79 ms` rapid-navigation peak — over `20×` faster than a `16.6 ms` 60 FPS budget). Real HiChip HC16xx MIPS32r2 hardware pacing can optionally use *Static Backgrounds* / *Reduce Motion* in Settings.
- **Automated Regression Verification:**
  - `tools/test_v61_discovery_eval.py`: **PASS** (`113` diverse games across `10` cohorts, `0` blockbuster leaks, `0` CJK tofu, `12/12` Mystery anti-repeat)
  - `tools/test_v6_vertical_slice.py`: **23 / 23 PASS**
  - `tools/test_v56_features.py`: **21 / 21 PASS**
  - `tools/test_console_overhaul.py`: **10 / 10 PASS**

---

## Knowledge Database Distribution & Offline Verification

The complete redistributable knowledge database is versioned directly in [`curator-data/`](curator-data/) with SHA-256 integrity hashes in [`curator-data/discovery_manifest.json`](curator-data/discovery_manifest.json) — **no AI keys, X API credits, or ROM scraping are needed to use or rebuild Curator OS**:

- **Included (Open / Redistributable):** `catalog.tsv` (`6,120` games), `deep_dossiers.json`, `community_insights.json` (`4,747` structured insights with `source_post_id` attribution and original editorial summaries — zero restricted verbatim third-party posts), `hidden_gems_radar.json` (`453` discoveries across 3 categories), `brazil_memory_shelf.json` (`63` verified titles), `relations_v21.json` (`14,339` edges), `entities_v6.json` (`96` creators & studios), `voices_v6.json` (`720` cards), `secrets_legends.json` (`326` sourced entries), `curator_journeys.json` (`9` journeys), `exhibitions.tsv` (`30` essays), `verified_opinions.json`, `gallery_manifest.json`, and `entity_art_attribution.json`.
- **Never Included in GitHub:** ROMs, BIOS files, API credentials, private caches, `.sqlite3`, pre-baked `.r565` binaries, or raw verbatim social exports.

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

# 2. Rebuild v6_discovery.bin (offline, zero API calls)
python3 tools/build_discovery_engine.py

# 3. Compile Curator OS for macOS + R36HD MIPS32r2 + USB kernel module
./build_curator.sh both

# 4. Run all 4 automated C99 regression & evaluation suites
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

- [`docs/V7_VISUAL_AUDIT.md`](docs/V7_VISUAL_AUDIT.md) — Evidence-based BEFORE visual critique across 13 native screens
- [`docs/V7_ART_DIRECTION_AND_DESIGN_SYSTEM.md`](docs/V7_ART_DIRECTION_AND_DESIGN_SYSTEM.md) — Three art-direction explorations & final Living Cartridge Museum design system
- [`docs/V7_DISCOVERY_FUNNEL_AUDIT.md`](docs/V7_DISCOVERY_FUNNEL_AUDIT.md) — Exact 6,120-game funnel drop-off analysis (`76 -> 453`)
- [`docs/V7_BEFORE_AFTER_EVALUATION.md`](docs/V7_BEFORE_AFTER_EVALUATION.md) — Full BEFORE vs AFTER visual, performance, and regression report
- [`docs/V7_X_RESEARCH_OPPORTUNITIES.md`](docs/V7_X_RESEARCH_OPPORTUNITIES.md) — Ranked borderline candidate research plan & budget estimate
- [`docs/V61_EDITORIAL_PROVENANCE.md`](docs/V61_EDITORIAL_PROVENANCE.md) — Data provenance, licensing, and evidence separation standards
- [`CHANGELOG.md`](CHANGELOG.md) — Version history

---

## Contributing

Contributions to bilingual essays, verified regional/Brazilian gaming histories, creator/studio attributions, or C99 visual polish are welcome. Keep all manually curated dossiers protected, never commit copyrighted ROMs/BIOS/keys/raw social scrapes, and run `./build_curator.sh both` plus all 4 regression suites before opening a pull request.
