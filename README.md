<div align="center">

<img src="docs/screenshots/00_boot_splash.png" alt="Curator OS Boot Splash" width="520" />

# Curator OS v6.1 & R36HD Studio

### *"Curator OS should make you fall in love with a game before you even press Play."*

**An offline-first, controller-first retro gaming console OS, community-driven Hidden Gems Discovery Engine, and interactive gaming history museum — written from scratch in C99 for `640×480` RGB565 MIPS32r2 handhelds (`169 MB` RAM, zero Wi-Fi required) with full English and Brazilian Portuguese (`PT-BR`) support, a first-run language picker, 6,120 bilingual game dossiers, 19,211 verified screenshots (`99.57%` coverage), 4,747 structured community insights, 96 studios & creators, `<0.3 ms` offline semantic search, deep `picoarch` emulation integration, and direct USB-C live mirroring/OTA from macOS.**

![Version](https://img.shields.io/badge/Curator%20OS-v6.1-0b6b62?style=flat-square)
![Catalog](https://img.shields.io/badge/Catalog-6%2C120%20Bilingual%20Dossiers%20(EN%2BPT--BR)-246343?style=flat-square)
![Discovery](https://img.shields.io/badge/Discovery%20Engine-76%20Hidden%20Gems%20%2B%2063%20Brazil%20Shelf-8a3d00?style=flat-square)
![Gallery](https://img.shields.io/badge/Screenshots-19%2C211%20Verified%20(99.57%25)-1e40af?style=flat-square)
![Hardware](https://img.shields.io/badge/Hardware-HiChip%20HC16xx%20MIPS32r2%20640x480-6366f1?style=flat-square)
![Compliance](https://img.shields.io/badge/Distribution-Zero%20ROMs%20%C2%B7%20Zero%20BIOS%20%C2%B7%20SHA--256-192332?style=flat-square)

</div>

---

## Why Curator OS Exists

Most retro handhelds hand you an alphabetical list of 6,000 filenames and leave you staring at the same five games you already know.

**Curator OS** turns an inexpensive, offline `640×480` handheld into a curated console and living museum. It does not just tell you a game is "good" — it explains **why real players loved it**, what makes it unusual, where it belongs in gaming history, who built it, and which overlooked treasure in your own library you should try next.

---

## Visual Tour (`640×480` Native RGB565 Captures)

Every screenshot below is captured **1:1 at native `640×480` RGB565** directly from the compiled C99 frontend — zero desktop mockups.

### v6.1 First-Run Language Picker & Community-Driven Discovery Engine

| First-Run Language Picker (`English` / `Português (Brasil)`) | Hidden Gems Radar (`EN · Night Mode` — *"Why Should I Play This?"*) | Hidden Gems Radar (`PT-BR · Day Mode` — Quality Filter) |
| :---: | :---: | :---: |
| ![First-Run Language Picker](docs/screenshots/v61_00_first_run_language.png) | ![Hidden Gems Radar EN](docs/screenshots/v61_01_radar_en.png) | ![Hidden Gems Radar PT Day](docs/screenshots/v61_02_radar_pt_day.png) |

| Why People Love It — Quality Chips & Community Perspective (`About`) | Why People Love It — Quality Synthesis + Attributed Reviews (`Opinions`) | If You Love This, Try... (`Documented` vs. `Algorithmic Match`) |
| :---: | :---: | :---: |
| ![Why People Love It About](docs/screenshots/v61_03_why_love_it_about_en.png) | ![Why People Love It Opinions](docs/screenshots/v61_04_why_love_it_opinions_en.png) | ![If You Love This Try](docs/screenshots/v61_05_if_you_love_this_en.png) |

| The Brazilian Memory Shelf (`PT-BR · TecToy & Rental Era`) | The Brazilian Memory Shelf (`EN · Day Mode · Verified BR History`) | Surprise Me — Hidden Gem Edition (Blind Quality Clues Before Reveal) |
| :---: | :---: | :---: |
| ![Brazilian Memory Shelf PT](docs/screenshots/v61_06_brazil_shelf_pt.png) | ![Brazilian Memory Shelf EN Day](docs/screenshots/v61_07_brazil_shelf_en_day.png) | ![Mystery Cartridge Blind](docs/screenshots/v61_08_mystery_gem_blind_en.png) |

### Connected Museum — Studios, Creators, Couch Voices & Reading Room

| Game Details with Clickable `Studio: TecToy >` Chip | TecToy Studio Dossier (`Founded 1987` · Playable SD Games) | Yuzo Koshiro Creator Dossier (`.r565` Portrait + Playable Games) |
| :---: | :---: | :---: |
| ![Monica TecToy](docs/screenshots/v6_01_monica_tectoy_sobre.png) | ![TecToy Detail](docs/screenshots/v6_02_tectoy_studio_detail.png) | ![Yuzo Koshiro](docs/screenshots/v6_03_yuzo_koshiro_creator.png) |

| Studios & Publishers Hall (`48` Studios · Official `.r565` Logos) | Creators Hall (`48` Creators · Official `.r565` Portraits) | Voz do Sofá — Community Voices (`720` Cards · `4` Tabs) |
| :---: | :---: | :---: |
| ![Studios Hall](docs/screenshots/v6_04_entities_studios_night.png) | ![Creators Hall](docs/screenshots/v6_05_entities_creators_night.png) | ![Voz do Sofa](docs/screenshots/v6_06_voices_perolas_pt.png) |

| Home Hero (Night Mode) | Home Hero (Day Mode · English) | High-Contrast + Large Text Accessibility Reflow |
| :---: | :---: | :---: |
| ![Home Night](docs/screenshots/v56_01_home_hero_night.png) | ![Home Day EN](docs/screenshots/v56_02_home_hero_day_en.png) | ![Home HC Large](docs/screenshots/v56_03_home_hc_large.png) |

| Deep `picoarch` Settings & Hotkeys *(Physical R36HD Capture)* | `<0.3 ms` `CSX1` Semantic Search *(Physical R36HD Capture)* | Franchise Evolution Timeline *(Physical R36HD Capture)* |
| :---: | :---: | :---: |
| ![Emulation Settings](docs/screenshots/v55_04_emu_settings_modal.png) | ![Semantic Search](docs/screenshots/v55_06_search_semantic_mario.png) | ![Mario Evolution](docs/screenshots/v55_08_timeline_mario_evo.png) |

---

## Feature Status Matrix (Implemented vs. Experimental vs. Planned)

Curator OS strictly distinguishes **shipped features** from **experimental** and **planned** work:

| Feature Area | Status | Details & Evidence |
| :--- | :---: | :--- |
| **Offline-First Gaming Library & Supported Systems** | **Implemented** | 6,120 canonical entries across **9 console platforms** (`NES`, `SNES`, `Game Boy / Color`, `GBA`, `Master System`, `Game Gear`, `Mega Drive / Genesis`, `Sega 32X`, `Neo Geo Pocket Color`) + `Ports`. 100% offline FAT32 SD operation. |
| **First-Run Language Picker & Full Bilingual Localization (`EN` / `PT-BR`)** | **Implemented** | Automatic first-boot modal (`English` / `Português (Brasil)`) persisted in `curator_prefs.cfg`, plus instant live language toggle in Settings across UI, 6,120 dossiers, essays, and discovery packs. |
| **Controller-First `640×480` Interface & Accessibility** | **Implemented** | D-Pad / `A` / `B` / `Y` / `L1` / `R1` / `L2` / `R2` / `SELECT` / `START` navigation. WCAG 2.2 Day, Night, Auto-Clock, and High-Contrast (`#000000`) palettes, Large Text live reflow, Reduce Motion toggle, and 4 hot-reloadable fonts (`Chakra Petch` default). |
| **Hidden Gems Discovery Engine & Radar (`SCR_RADAR`)** | **Implemented** | Deterministic, explainable offline engine (`v6_discovery.bin`, `289.9 KiB`, `2.26 ms` load) separating popularity, positive evidence, obscurity, and confidence (`76` qualified gems, anti-viral dominance cap, 14 controlled qualities, 7 filter tabs, direct Play & Dossier). *Heuristic weights are documented as uncalibrated until community calibration.* |
| **Why People Love It (`About` & `Opinions` Tabs)** | **Implemented** | Evidence-backed controlled quality chips (community-evidenced vs. editorial-evidenced visually separated) + bilingual *"Why People Love It"* synthesis cleanly separated from verified historical context and contemporary press reviews. |
| **If You Love This, Try... (`Related` Tab)** | **Implemented** | Combines **14,339 documented relationships** (sequels, ports, TecToy adaptations) with **8,560 algorithmic shared-quality local recommendations** across 2,540 games — explicitly distinguishing `Documented` vs. `If you love this · Algorithmic match` and strictly targeting local library games. |
| **The Brazilian Memory Shelf (`SCR_BRAZIL_SHELF`)** | **Implemented** | **63 verified games** celebrating TecToy, 1990s Brazilian rental shops, Portuguese translations, and authentic multi-voice Brazilian player memories — strictly gated so 1 isolated Portuguese post never fakes Brazilian popularity. |
| **Surprise Me — Hidden Gem Edition (`Mystery Cartridge`)** | **Implemented** | Blind-clue discovery modal connected directly to Hidden Gems Radar with a 32-game anti-repeat ring buffer, revealing console/era, controlled quality clues, and masked editorial hints before flipping the cover. |
| **Voz do Sofá & Bastidores (`SCR_VOICES`)** | **Implemented** | 720 bilingual stories across 4 controller tabs (`Gems`, `Humor & Debates`, `Memories of Brazil`, `Behind the Scenes & Secrets`) with `SELECT` shuffle, `L2/R2` page jump, direct Play, and Dossier links. |
| **Creators & Studios Hall (`SCR_ENTITIES` + `SCR_ENTITY_DETAIL`)** | **Implemented** | 48 studios & publishers (*TecToy, Sega, Nintendo, Capcom, Konami, Treasure, Rare, Square, Sunsoft...*) and 48 creators (*Shigeru Miyamoto, Yuzo Koshiro, Shinji Mikami, Hideyuki Suganami, David Wise, Yasunori Mitsuda...*) with **90 pre-baked `.r565` logos/portraits** and O(1) bidirectional game links (`3,902` games → Studio, `273` → Creator). |
| **Interactive 4-Mode Museum & Curator Journeys** | **Implemented** | Full-library A–Z Archive (`6,120`), Timeline & 96-Series Franchise Evolution (`1983–2008`, Play Through History), Discover Series (22 animated pixel-art scenes) + **9 Guided Curator Journeys** (`51` stops), and **Curator Magazine** (`30` multi-chapter essays with reading bookmarks). |
| **19,211 Verified Screenshots & Lightbox Gallery** | **Implemented** | **6,071 / 6,097 console games (`99.57%`)** have 1–4 perceptually deduplicated (`64-bit aHash`) screenshots (`6,001` with `>=2`, `4,472` with `>=3`, `2,667` with `4`), including 1,291 real gameplay captures from headless emulation, pre-baked as `.r565` thumbnails & fullscreen assets. |
| **Secrets & Legends, Version Explorer, Sound Museum & Journal** | **Implemented** | 326 sourced secrets across 277 games (`secrets_pack.bin`, lazy on-demand disk reads), cross-platform Version Explorer + Original/`PT-BR` ROM switcher, 10 console hardware profiles, 7 fixed-point procedural sound-chip demos, Virtual Game Shelf, Gaming Journal Note Editor, and Curator Passport. |
| **`<0.3 ms` Offline Semantic Search (`CSX1`)** | **Implemented** | Compact `729.5 KiB` binary inverted index (`13,910` terms, `92,632` postings, `20,357` related edges) supporting EN/PT concepts, retro aliases (`smw`, `dk`, `sf2`), and typo recovery. |
| **Deep `picoarch` Integration & 6 Updated MIPS32r2 Cores** | **Implemented** | Global & per-game Core, Video Scale Filter, Sharpness, Aspect Ratio, RPG Fast-Forward (`5x–10x`), Rewind, Auto-Save (`.st9`), manual slots (`.st0–.st8`), SRAM, and single-finger hotkey daemon (`curator_hotkeyd`, `7.6 KB`). |
| **Direct USB-C Live Mirroring, Remote Control & MD5 OTA** | **Experimental** | Custom `10 KB` Linux `4.4.186` MIPS32 kernel module (`curator_mac_usb.ko` with automated zero-`$gp` ABI gate) + `curator_usb_bridge` + R36HD Studio (`http://127.0.0.1:8765/`). Verified on macOS ↔ R36HD USB-C; requires matching kernel `4.4.186` on target device. |
| **PS1 & Arcade Catalog Ingestion** | **Planned** | Platform slots exist in `catalog.tsv` (`0` current entries); full curation, dossiers, and CHD/FBA core validation are planned for a future release. |
| **Community Weight Calibration & User-Driven Preference Profiling** | **Planned** | Hidden Gems Radar weights are currently transparent heuristics (`HEURISTIC_WEIGHTS`); play-history affinity weighting and community calibration tooling are planned for v6.2. |

---

## Community-Driven Discovery Engine (How It Works)

Curator OS v6.1 separates **historical proof** from **community sentiment** at every layer:

1. **Structured Player Insights (`curator-data/community_insights.json`):**
   - **4,747 deduplicated insights** across **1,922 games**, originally collected across `EN`, `PT`, `JA`, `ES`, and `FR` (preserving `original_language`, exact `game_id`, `source_post_id`, and `source_permalink`).
   - Extracted deterministically into sentiment (`positive` / `mixed` / `negative` / `neutral`), topic, recommendation / personal-memory / comparison / unverified-claim flags, and **14 controlled discoverable qualities**:
     `Great soundtrack` · `Beautiful pixel art` · `Underrated platformer` · `Challenging combat` · `Excellent co-op` · `Unique mechanics` · `Strong atmosphere` · `Compelling story` · `Innovative level design` · `Short & memorable` · `Excellent boss fights` · `Cult classic` · `Brazilian nostalgia` · `Hardware achievement`.
   - Qualities are **never inferred solely from genre** — every tag requires community or editorial prose evidence.
2. **Explainable Hidden Gems Ranking (Anti-Viral Dominance):**
   - Separates **popularity**, **positive evidence quality**, **obscurity**, and **confidence tier** (`high` / `medium` / `low` / `none`).
   - Mega-blockbuster franchises (*Mario, Sonic, Zelda, Pokémon, Street Fighter, Final Fantasy, Castlevania, Metroid, Donkey Kong, Mega Man*) are strictly excluded from the Hidden Gems Radar (`0` false positives in evaluation).
   - Engagement is log-dampened and hard-capped (`<=18%` share): **1 viral post with 5,000 likes (`33.70`) scores far below 10 independent detailed recommendations with 5 likes each (`89.72`)**.
3. **Strict Brazilian Memory Gating:**
   - A game enters the **Brazilian Memory Shelf** only with **verified Brazilian historical context** (TecToy localization/adaptation or documented Brazilian cultural milestone) OR **`>=2` independent Brazilian community voices**. A single isolated Portuguese post never qualifies (`0` leaks verified).

---

## Public Knowledge Database Download & Integrity Verification

You can download and compile the complete Curator OS v6.1 knowledge database directly from this GitHub repository **without any AI API keys, accounts, or scraping**:

### What Is Included in `curator-data/` (100% Open & Compliant)

| File in `curator-data/` | Contents | Compliance & Role |
| :--- | :--- | :--- |
| [`discovery_manifest.json`](curator-data/discovery_manifest.json) | Version `6.1.0` manifest with **SHA-256 checksums** for every distributable file | Reproducible integrity verification |
| [`catalog.tsv`](curator-data/catalog.tsv) | 6,120 canonical games across 9 consoles + ports | Master catalog & metadata |
| [`deep_dossiers.json`](curator-data/deep_dossiers.json) | 6,120 bilingual (`EN` + `PT-BR`) game dossiers (`41` curated + `6,079` research) | Historical, dev, gameplay, audio, world, versions, trivia |
| [`community_insights.json`](curator-data/community_insights.json) | 4,747 structured player insights across 1,922 games | Controlled qualities, real post IDs, original editorial summaries |
| [`hidden_gems_radar.json`](curator-data/hidden_gems_radar.json) | 76 qualified hidden gems with scores, confidence & explanations | Powers `SCR_RADAR` & Mystery Cartridge |
| [`brazil_memory_shelf.json`](curator-data/brazil_memory_shelf.json) | 63 gated Brazilian memory titles | Powers `SCR_BRAZIL_SHELF` |
| [`gallery_manifest.json`](curator-data/gallery_manifest.json) | 6,071 verified game galleries (`19,211` deduplicated screenshot entries) | Powers `Gallery` tab & Lightbox |
| [`relations_v21.json`](curator-data/relations_v21.json) | 14,339 documented local relationships across 4,219 games | Ports, sequels, adaptations, TecToy Brazil links |
| [`entities_v6.json`](curator-data/entities_v6.json) | 48 studios + 48 creators + Wikidata QIDs + bilingual bios | Powers `SCR_ENTITIES` & reverse game chips |
| [`entity_art_attribution.json`](curator-data/entity_art_attribution.json) | 90 Wikimedia Commons / Wikipedia licenses & author attributions | Licensing record for studio logos & creator portraits |
| [`verified_opinions.json`](curator-data/verified_opinions.json) | Press reviews (`kind=1`) + compliant community insight summaries (`kind=5`) | Powers `Opinions` tab |
| [`voices_v6.json`](curator-data/voices_v6.json) | 720 curated cards across 4 tabs (original summaries & verified anecdotes) | Powers `SCR_VOICES` |
| [`secrets_legends.json`](curator-data/secrets_legends.json) | 326 sourced secrets & easter eggs across 277 games (`VERIFIED_FACT` / `UNCONFIRMED_DEBUNKED`) | Powers `secrets_pack.bin` |
| [`curator_journeys.json`](curator-data/curator_journeys.json) | 9 guided bilingual journeys (`51` stops) | Powers `journeys_pack.bin` |
| [`museum_exhibitions.json`](curator-data/museum_exhibitions.json) | 30 multi-chapter historical essays (`EN` + `PT-BR`) | Powers *Curator Magazine* |
| [`hardware_profiles.json`](curator-data/hardware_profiles.json) | 10 console architecture & sound-chip profiles | Powers *Inside the Machine* |

> **Strictly Excluded from GitHub:** Zero ROMs, zero BIOS files, zero API credentials (`.env` / `*.rtf`), zero private caches (`cache/`, `*.sqlite3`), and **zero bulk verbatim redistribution of restricted third-party social posts**. See [`docs/V61_EDITORIAL_PROVENANCE.md`](docs/V61_EDITORIAL_PROVENANCE.md) for the full compliance policy.

### Verify SHA-256 Checksums & Build Offline Handheld Packs

```bash
# 1. Clone the repository (includes the complete curator-data/ knowledge base)
git clone https://github.com/melocalex/Curator-OS.git
cd Curator-OS

# 2. Verify SHA-256 integrity of every database file against discovery_manifest.json
python3 - <<'PY'
import hashlib, json, pathlib
m = json.loads(pathlib.Path("curator-data/discovery_manifest.json").read_text())
for fn, info in m["files"].items():
    p = pathlib.Path("curator-data") / fn
    got = hashlib.sha256(p.read_bytes()).hexdigest()
    assert got == info["sha256"], f"Checksum mismatch: {fn}"
print(f"Verified {len(m['files'])} files OK (schema {m['schema_version']})")
PY

# 3. Compile compact offline binary packs (zero AI API keys required!)
python3 tools/build_discovery_engine.py   # -> v6_discovery.bin (289.9 KiB)
python3 curator_store_v3.py               # -> curator_store.cdb3 + secrets/journeys/hardware packs
python3 tools/build_search_index.py       # -> curator_search.idx (729.5 KiB)
```

---

## Verified Benchmarks & Evaluation (`Curator OS v6.1`)

Full measured details live in [`docs/V61_EVALUATION_REPORT.md`](docs/V61_EVALUATION_REPORT.md) and [`docs/V61_DISCOVERY_DATAFLOW_AUDIT.md`](docs/V61_DISCOVERY_DATAFLOW_AUDIT.md):

| Metric | Measured Result | Environment |
| :--- | :--- | :--- |
| **111-Game Diverse Cohort Evaluation** | **0** blockbuster false positives · **0** unsupported explanations · **0** ID/platform errors · **12/12** Mystery anti-repeat | `tools/test_v61_discovery_eval.py` (**PASS**) |
| **Regression Suites** | `test_console_overhaul` (**10/10**) · `test_v56_features` (**21/21**) · `test_v6_vertical_slice` (**23/23**) | Compiled `frogui_real.dylib` |
| **Discovery Index Footprint & Load Time** | **`273.2 KiB` RAM** (`289.9 KiB` disk) · **`2.26 ms` cold load** | `v6_discovery.bin` (CSP1 `kind=6`) |
| **Total Tracked Frontend Memory** | **`2.68–3.72 MiB` peak** (`index=854 KiB`, `csp=36.0 KiB`, **`0` PNG fallbacks**) | macOS Studio QA (`6,120` games) |
| **Physical R36HD Hardware Baseline** | **`0.87–1.78 ms` avg frame** (`60.00 Hz`) · **`8.6–22.3 MiB` `VmRSS`** · **`69–79 MB` free in-game** | HiChip HC16xx MIPS32r2 (`49,416` frames logged) |
| **Screenshot Coverage** | **6,071 / 6,097 console games (`99.57%`)** · **19,211 deduplicated `.r565` images** | `curator-data/gallery_manifest.json` |

---

## Hardware Compatibility

| Target | Architecture / Display | Status | Notes |
| :--- | :--- | :---: | :--- |
| **R36HD / HiChip HC16xx** | MIPS32r2 · Linux `4.4.186` · `169 MB` RAM · `640×480` RGB565 | **Primary Target** | Built via `zig cc` (`glibc 2.20` legacy NaN) + `picoarch` + 6 updated cores + optional USB-C mirror (`curator_mac_usb.ko`) |
| **macOS Studio Live Emulator** | Apple Silicon / x86_64 · `frogui_real.dylib` | **Full Companion** | Native `60 FPS` browser preview (`server.py --port 8765`), automated QA suites, database compiler, and USB-C OTA pusher |

---

## Installation & Build Instructions

### Prerequisites (macOS Companion & Cross-Compiler)
- Python `3.11+`
- Homebrew `freetype`, `harfbuzz`, and `zig` (`0.13+`) for MIPS32r2 cross-compilation

### 1. Build Binaries (macOS + R36HD MIPS32r2 + USB Kernel Module)
```bash
# Build native .r565 image baker
clang -O3 -Ifrogui-src tools/bake_r565.c -o build/bake_r565

# Compile macOS preview (.dylib), R36HD MIPS32r2 core (.so), USB bridge & kernel module (ABI gate)
./build_curator.sh both
```

### 2. Run All Automated Tests
```bash
python3 tools/test_v61_discovery_eval.py  # 111-game diverse evaluation + First-Run Language Picker
python3 tools/test_console_overhaul.py    # 10/10 navigation, visual & memory lifecycle checks
python3 tools/test_v56_features.py        # 21/21 Beyond Emulation, migration & lazy-pack checks
python3 tools/test_v6_vertical_slice.py   # 23/23 Voices, Studios, Creators & vertical slice checks
```

### 3. Launch R36HD Studio (Live Browser Emulator)
```bash
python3 server.py --port 8765
# Open http://127.0.0.1:8765/
```

### 4. Deploy to Physical R36HD (SD Card or USB-C Live OTA)
```bash
# Option A: Direct SD Card Copy (zero macOS ._ dotfiles)
COPYFILE_DISABLE=1 cp build/frogui_libretro_mips.so /Volumes/R36HD/cubegm/cores/frogui_libretro.so
COPYFILE_DISABLE=1 cp curator-data/curator_store.cdb3 curator-data/v6_*.bin curator-data/*_pack.bin curator-data/curator_search.idx /Volumes/R36HD/frogui/curator/
COPYFILE_DISABLE=1 cp -R curator-data/r565_entities /Volumes/R36HD/frogui/curator/
dot_clean -m /Volumes/R36HD && sync

# Option B: Live OTA over USB-C (MD5-verified gzipped transfer)
python3 tools/push_over_usb.py build/frogui_libretro_mips.so /mnt/sdcard/cubegm/cores/frogui_libretro.so
python3 tools/push_over_usb.py curator-data/v6_discovery.bin /mnt/sdcard/frogui/curator/v6_discovery.bin
python3 tools/push_over_usb.py curator-data/v6_entities.bin /mnt/sdcard/frogui/curator/v6_entities.bin
python3 tools/push_over_usb.py curator-data/v6_voices.bin /mnt/sdcard/frogui/curator/v6_voices.bin
```

*On your very first boot with a clean SD card (no `curator_prefs.cfg`), Curator OS automatically opens the **First-Run Language Picker** so you can choose **English** or **Português (Brasil)** with the D-Pad and `A` button.*

---

## Contributing

Contributions are welcome across C99 frontend polish, manually curated game dossiers, bilingual translations, historical essays, verified secrets, and evaluation calibration:

1. **Read [`AGENTS.md`](AGENTS.md)** for MIPS32r2 alignment rules (`c3_rd16`/`c3_rd32`), zero-file-I/O-in-render invariants, and kernel ABI guardrails.
2. **Never commit ROMs, BIOS files, API keys, `.sqlite3`, `.cdb3`, `.r565`, `.bin`, or raw social media dumps.**
3. **Protect manually curated dossiers** (`tier == "curated"` in `curator-data/deep_dossiers.json`) and cite verifiable sources for every historical claim, score, or secret.
4. **Run the full test suite** (`test_v61_discovery_eval.py`, `test_console_overhaul.py`, `test_v56_features.py`, `test_v6_vertical_slice.py`) before opening a Pull Request.

---

## Architecture & Documentation

- [`docs/V61_DISCOVERY_DATAFLOW_AUDIT.md`](docs/V61_DISCOVERY_DATAFLOW_AUDIT.md) — End-to-end data-flow map from raw sources to `640×480` frontend experiences
- [`docs/V61_EVALUATION_REPORT.md`](docs/V61_EVALUATION_REPORT.md) — 111-game diverse evaluation, memory, and performance telemetry
- [`docs/V61_EDITORIAL_PROVENANCE.md`](docs/V61_EDITORIAL_PROVENANCE.md) — Evidence separation, licensing, and third-party compliance policy
- [`CHANGELOG.md`](CHANGELOG.md) — Complete version history
- [`AGENTS.md`](AGENTS.md) — C99 architecture & MIPS32r2 ABI engineering guidelines

---

## Legal & Attribution

- **Zero copyrighted ROMs, BIOS dumps, saves, API keys, or restricted social dumps** are distributed in this repository.
- Studio logos and creator portraits come from Wikimedia Commons / Wikipedia with per-file attribution in [`curator-data/entity_art_attribution.json`](curator-data/entity_art_attribution.json).
- Open game screenshots combine [Libretro Thumbnails](https://github.com/libretro-thumbnails) and [LaunchBox GamesDB](https://gamesdb.launchbox-app.com/) metadata, and Brazilian Portuguese fan-translation matching references [PO.B.R.E. (`romhackersbr/romhackersbr-db`)](https://github.com/romhackersbr/romhackersbr-db).
