<p align="center"><img src="docs/assets/banner.svg" alt="Curator OS" width="100%"></p>
<p align="center">
  <b>Turning a $30 single-core MIPS32 handheld (169 MB RAM, zero GPU, zero Wi-Fi) into a living video-game museum, curated discovery engine, offline RetroAchievements runtime, and on-device AI Co-Pilot.</b><br>
  Version: <b><code>7.5.0</code></b> (<a href="VERSION"><code>VERSION</code></a>) ·
  <a href="#the-living-cartridge-museum">Museum</a> ·
  <a href="#discovery-engine-built-to-kill-choice-paralysis">Discovery</a> ·
  <a href="#on-device-ai-co-pilot--ai-studio">AI Co-Pilot</a> ·
  <a href="#offline-first-retroachievements-rcheevos-v125">Achievements</a> ·
  <a href="#quick-start-in-3-steps">Quick Start</a> ·
  <a href="#to-do-x-read-y">Docs</a>
</p>

## Why Curator OS exists

Most retro handheld menus are endless alphabetical lists of thousands of filenames — you scroll for 15 minutes and play nothing.

**Curator OS** replaces the stock **R36HD** (`HiChip HC16xx MIPS 74Kc`, 169 MB RAM, no 3D GPU, no Wi-Fi) interface with a fast, bilingual (**English & PT-BR**) **C99** operating experience built around two ideas: **every cartridge has a story worth exploring**, and **finding something unforgettable to play tonight should take seconds, not 20 minutes of scrolling**.

---

## The Living Cartridge Museum

Every game on your SD card is linked into a **100% offline connected knowledge graph** streamed on demand from a single compact `CDB3` binary store (`< 3.6 MiB` peak tracked RAM across `6,120+` games):

| Museum Wing | What you can explore (100% offline on the handheld) |
|---|---|
| **Archive (`6,120` games)** | Virtualized full-library browser with instant `L2` A–Z Letter Jump, Console/Genre/PT-BR/RA filters, and crisp 1:1 pixel-aligned box art |
| **Dynamic Timeline (`1983–2008`)** | Chronological history across consoles with historical year headlines, `6×6` Year Picker, Evolution filters, and **Play Chronologically** milestone tracking |
| **Creators (`48`) & Studios (`48`)** | Dedicated halls for legends like Shigeru Miyamoto, Yuzo Koshiro, Yu Suzuki, Koji Kondo, David Wise, Square, Treasure, Capcom, and TecToy — each with baked portraits/logos, bios, and every playable game they made on your SD card |
| **Sound Museum (Procedural Synth)** | Interactive C99 synthesizer modeling **7 iconic sound chips** live (`Sony SPC700`, `Yamaha YM2612`, `Ricoh 2A03`, `Sharp LR35902`, `TI SN76489`, `GBA Direct Sound`, `Toshiba T6W28`) with real-time 4-channel meters and playable showcase cartridges |
| **Themed Series Worlds (`96`)** | Custom-palette franchise portals (Zelda, Metroid, Sonic, Castlevania, Streets of Rage, Mario, Chrono, Road Rash, etc.) with dedicated backdrops and play order |
| **Curated Exhibitions (`30`)** | Long-form interactive essays (*The 16-Bit Wars*, *Sony SPC700 Audio*, *TecToy's Brazilian Master System Era*, *From 2D to 3D*) linking directly to every cited playable cartridge |
| **Deep Game Dossiers (`6,120+`)** | Multi-section editorial pages (*Story*, *Gameplay*, *Development*, *Sound & Music*, *Around the World*, *Legacy*), verified magazine reviews, gameplay galleries, **Secrets & Legends**, and documented `If you like` graph links |
| **Voices & Brazilian Memory** | **Voz do Sofá** community perspectives and a dedicated **Brazilian Gaming Memory** wing celebrating TecToy adaptations, rental-store classics, and verified PT-BR translations |
| **Museum Passport & Ranks** | Offline Curator progression (`XP`, Curator Ranks, discovery milestones, and 5 unlockable console accent themes) that rewards exploring history, reading dossiers, and trying new consoles |

| Living Museum Grand Hall (`6,120` Archive · `96` Series · `30` Exhibitions) | Creators & Studios Hall (`48` Creators + `48` Studios with Baked Portraits) |
|---|---|
| <img src="docs/screenshots/v75_en/06_museum_hub.png" alt="Living Museum Grand Hall" width="100%"> | <img src="docs/screenshots/v75_en/10_creators_wing.png" alt="Creators and Studios Hall" width="100%"> |

| Dynamic Timeline (`1983–2008` · Play Chronologically Milestones) | Procedural Sound Museum (`7` Live-Synthesized Classic Sound Chips) |
|---|---|
| <img src="docs/screenshots/v75_en/11_timeline_wing.png" alt="Dynamic Timeline" width="100%"> | <img src="docs/screenshots/v75_en/12_sound_museum.png" alt="Procedural Sound Museum" width="100%"> |

| Deep Editorial Game Dossier (`Chrono Trigger` · Creators, Secrets & RA) | |
|---|---|
| <img src="docs/screenshots/v75_en/02_game_details.png" alt="Chrono Trigger Dossier" width="100%"> | Every Game Details page connects straight into the Museum: jump from *Chrono Trigger* to **Studio: Square**, **Creator: Nobuo Uematsu**, **Secrets & Legends (3)**, **4 gameplay screenshots**, **verified reviews**, **related graph picks**, and **76 offline RetroAchievements** — all in 1 click. |

---

## Discovery Engine (Built to Kill Choice Paralysis)

Instead of dumping 6,120 files in front of you, Curator OS gives you **six distinct ways to stumble into your next favorite game**:

1. **Auto-Rotating Classics Home + Dedicated `Continue Playing`:** The Home spotlight calmly rotates through 3 curated classics from different consoles every 8 seconds (with a subtle progress bar and persisted offline `boot_seed` so every cold boot brings fresh picks), while your recently played and favorite titles stay cleanly separated right below in **Continue Playing**.
2. **Forgotten Masterpiece — 5-Stage Guided Session (`ui_session.h`):** A curated anti-blockbuster discovery ritual across **90 forgotten classics on 9 consoles** (*zero* household blockbusters like Mario/Sonic/Zelda allowed!). Walks you through **Invitation → The Reveal → Why It Matters → Verified Museum Connections → Play or Save to Shelf**, with 12/12 anti-repeat diversity.
3. **Discovery Vault (`464` Curated Discoveries):** Filterable hidden-gem radar organized into *Certified Hidden Gems*, *Community Discoveries*, and *Forgotten & Curious* — each tagged with verified quality signals (*Great soundtrack*, *Excellent co-op*, *Challenging combat*, *Unique mechanics*).
4. **One-Tap `R2` Discover Series + Session-Length Surprise Me:** Press `R2` from anywhere to jump into a random themed franchise (avoiding the last 16 shown), or open *Surprise Me* filtered by how much time you have tonight (5-minute arcade blast vs. deep weekend RPG).
5. **AI Studio Discovery (`Mood & Style`, `Cartridge Mashup`, `Console Swap`):** Combine any of 21 Mood/Style/Vibe tags in `< 1.5 ms`, fuse two cartridges by 128-dim functional+graph vectors (*Super Hang-On + Streets of Rage 2 → Road Rash*), or find the exact same gameplay feel on a different console.
6. **60-Second Interactive Museum Attract Mode:** Leave the handheld sitting on your desk and Curator OS turns into a full-screen HD artwork & history showcase — press `A` to jump straight into whatever classic is on screen.

| Auto-Rotating Classics Home & Dedicated `Continue Playing` | Forgotten Masterpiece (`5-Stage` Guided Anti-Blockbuster Discovery) |
|---|---|
| <img src="docs/screenshots/v75_en/01_home_classics.png" alt="Auto-Rotating Classics Home" width="100%"> | <img src="docs/screenshots/v75_en/09_forgotten_masterpiece.png" alt="Forgotten Masterpiece Guided Session" width="100%"> |

| Discovery Vault (`464` Curated Hidden Gems & Quality Tags) | AI Studio · Mood & Style (`21` Combinatorial Tags · `< 1.5 ms`) |
|---|---|
| <img src="docs/screenshots/v75_en/07_discovery_vault.png" alt="Discovery Vault" width="100%"> | <img src="docs/screenshots/v75_en/03_ai_studio_mood.png" alt="AI Studio Mood and Style" width="100%"> |

| AI Studio · Cartridge Mashup (*Super Hang-On + Streets of Rage 2 → Road Rash*) | AI Studio · Offline Co-Pilot (`Claude Fable 5.2` + `8.38M` TinyLM) |
|---|---|
| <img src="docs/screenshots/v75_en/04_ai_studio_mashup.png" alt="AI Studio Cartridge Mashup" width="100%"> | <img src="docs/screenshots/v75_en/05_ai_studio_copilot.png" alt="Offline AI Co-Pilot" width="100%"> |

---

## On-Device AI Co-Pilot & AI Studio

A **100% offline** companion that knows your library, mixes cartridges by gameplay feel, and reacts live to what is happening in RAM while you play:

| Layer | Engine & Data | Footprint | Measured Latency |
|---|---|---|---|
| **Tier 1 · Instant Pack (`FBL1`)** | **38,186** validated zero-template reactions (`Claude Fable 5.2`, `70,385` sorted FNV-1a keys, `0 KB` heap RAM) — covers **99.5%+** of all 6,120 games in PT-BR and EN on launch | `4.14 MB` on SD (`mmap`) | **`< 0.05 ms`** on R36HD |
| **Tier 2 · Live Neural Net (`8.38M`)** | 4-bit group-32 **PLE TinyLM** (Gemma-style Per-Layer Embeddings, `slvDev/esp32-ai` C99 runtime) retrained on **74,570** natural non-encyclopedia pairs, running on a non-blocking background `pthread` | `4.51 MB` weights · `1.72 MiB` RAM | **`~27 s`** on R36HD MIPS 74Kc · **`153 ms`** on macOS |
| **128-Dim Vector Engine (`CVEC`)** | Graph + functional gameplay vectors powering **Mood & Style**, **Cartridge Mashup**, **Console Swap**, and background **Next-Game** recommendations | `789 KB` on SD (`mmap`) | **`< 1.5 ms`** on R36HD |
| **1 Hz Live RAM-Sense** | Reads `RichPresencePatch` memory state across **2,508 games** to trigger live in-game speech bubbles on **Boss fights**, **Last life**, **Zone changes**, and **Achievement unlocks** | Integrated in proxy core | **`0.52 ms/frame`** overlay composite |

<p align="center">
  <img src="docs/screenshots/v75/02_snes_ingame_fable52_bubble.png" alt="In-game Co-Pilot speech bubble inside Super Mario World" width="430"><br>
  <sub><b>In-game Co-Pilot speech bubble</b> composited directly onto the 60 FPS RGB565 SNES framebuffer (<code>0.52 ms/frame</code>, zero FPS drop).</sub>
</p>

> [!TIP]
> We ran a **blind 2,000-output C99 head-to-head benchmark** comparing `8.38M` against a `15.42M` PLE-Heavy model ([`docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md`](docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md)). **`8.38M` won** on quality, diversity, speed (`1.49×`), and footprint (`1.84×` smaller).

---

## Offline-First RetroAchievements (`rcheevos v12.5`)

- **Transparent Libretro Proxy Core (`curator_ra_proxy_libretro.so`, `515 KB` MIPS32r2):** Wraps stock Libretro cores on unmodified `picoarch` with official MIT-licensed **`rcheevos v12.5`** in **Casual mode (`h=0`)**.
- **Works 100% Offline on the Handheld:** Evaluates achievements in real time across **2,776 verified ROM sets**, renders crisp 60 FPS RGB565 golden trophy pop-ups inside games, and writes crash-safe SHA-256 checksummed unlocks to `ra_pending_awards.tsv`.
- **Honest Sync in R36HD Studio:** Plug into your Mac to validate and submit pending Casual unlocks via official RetroAchievements APIs (`0600` connect tokens, zero plaintext password storage, zero RetroArch impersonation).

<p align="center">
  <img src="docs/screenshots/v75_en/08_retroachievements.png" alt="Offline RetroAchievements Library Tab" width="520"><br>
  <sub>Dedicated <b>Achievements</b> library view showing verified offline sets, point totals, and Casual status.</sub>
</p>

---

## R36HD Studio & Bare-Metal USB-C Live Mirror

- **Local Web Studio (`python3 cli.py serve`):** Live **60 FPS macOS C99 Simulator** in your browser, ROM & cover manager, PT-BR auto-patcher (`.bps`/`.ips`/PO.B.R.E.), RetroAchievements offline cache prep & sync, and one-click SD safe eject.
- **Zero-Wi-Fi USB-C Live Mirror:** Custom freestanding MIPS32r2 Linux 4.4 kernel module (`curator_mac_usb.ko`, `10 KB`, verified zero `$gp/$k0/$k1` touches) streams the physical R36HD framebuffer over raw USB-C CDC-NCM to your Mac with live mouse clicks, virtual D-pad control, and remote shell execution.
- **Security Hardened:** Strict `Content-Type: application/json` + `Origin`/`Host`/`Sec-Fetch-Site` CSRF/DNS-rebinding guards, `resolve() + is_relative_to()` path-traversal checks on all file routes, and XSS-safe JSON script escaping — verified in [`tests/test_server.py`](tests/test_server.py).

---

## Curator World (in development)

A small 2D role-playing game inside Curator OS. It is Saturday in Parque Piauí, a neighbourhood of Teresina, in 1996: rental shop, school, market, Grandma's house, and people who talk about the games on your SD card.

- **Places:** 177 streets, shops and homes, by day and by night.
- **Stories:** 20 letters with two endings, 5 missions, 13 side stories and 48 small cases to solve.
- **People:** named residents with a family, a job, a favourite game and a past. They greet you, talk to each other and remember the advice you gave.
- **Travel:** Brazil, Japan and the United States are three separate lands. The only way between them is a plane you fly yourself, seen from the cockpit.

**Where it stands:** it runs on the Mac preview. It is not part of release `7.5.0` and has not been tested on the handheld. The next step is Teresina only: the square, the street that leads from it to the market, and the market, redrawn house by house after the real place. The rest of the neighbourhood follows from there, before anything new abroad.

Player guide in Portuguese: [`curator-world/README.md`](curator-world/README.md). Rules for new content: [`curator-world/AGENTS.md`](curator-world/AGENTS.md).

---

## Repository architecture

```text
Curator-OS/
├── VERSION                 Single source of truth for release version (7.5.0)
├── cli.py                  Unified CLI entrypoint (add, serve, scan, scrape, patch, copilot)
├── build_curator.sh        Dual-target build: macOS (.dylib) + R36HD MIPS32r2 (.so / .ko)
├── scripts/bootstrap.sh    Reproducible pinned checkout of third_party/ (rcheevos, esp32-ai)
├── curator-os/             Native C99 frontend organized by domain:
│   ├── curator_os.c        Main Libretro loop, input routing, settings & attract mode
│   ├── ui_home.h           Auto-rotating Classics Home, Continue Playing & Series registry
│   ├── ui_details.h        Game Details dossier reader, galleries & per-game options
│   ├── ui_museum.h         4-mode Museum (Archive, Timeline, Series, Exhibitions)
│   ├── ui_hub.h            Creators, Studios, Voz do Sofá & Brazil Memory wings
│   ├── ui_discovery.h      Discovery Vault & Hidden Gems Radar
│   ├── ui_session.h        Forgotten Masterpiece 5-stage guided session
│   ├── ai_studio.h         4-tab Offline AI Studio (Mood, Mashup, Console Swap, Co-Pilot)
│   ├── ra.h / ui_ra_panel.h Offline RetroAchievements index, core selector & panel
│   ├── progression.h       Museum Passport, Curator Ranks & collector unlocks
│   └── ui_world.h, world_*.h Curator World engine
├── curator-world/          Curator World art, maps, stories, pack compiler & checks
├── studio/                 R36HD Studio backend (server, 60 FPS emulator bridge, USB-C, RA)
├── pipeline/               ROM scanner, cover scraper, PT-BR patcher & CDB3 store compiler
├── tools/                  C99 RA/Co-Pilot proxy, USB kernel module, LLM & vector builders
├── curator-data/           Open editorial metadata (catalog, entities, relations, voices)
├── tests/                  pytest suite (HTTP security, dossier pipeline, 640×480 golden snapshots)
└── docs/                   Architecture ADRs, 8.38M vs 15.42M benchmark & real screenshots
```

---

## Prerequisites

| What you need | What it's for |
|---|---|
| **Python 3.10+** & `pytest` | Running R36HD Studio, data pipelines, and automated test suites |
| **macOS + Clang** (`freetype`, `harfbuzz` via Homebrew) | Building and running the native 60 FPS macOS simulator (`frogui_real.dylib`) |
| **Zig** (`brew install zig`) | Cross-compiling all MIPS32r2 binaries & kernel module for the physical R36HD |
| **TreeFrogUI SDK** in `frogui-src/` (`libretro.h`, `font.c`, `input.c`) | Compiling the frontend graphics core |

Python tests (`pytest tests`) and Linux C syntax checks run in GitHub Actions CI without needing physical hardware or an SD card.

---

## Quick Start in 3 Steps

```bash
# 1. Clone and fetch pinned third_party dependencies (rcheevos + esp32-ai)
git clone https://github.com/melocalex/Curator-OS.git
cd Curator-OS
./scripts/bootstrap.sh

# 2. Build the native macOS simulator (use "both" to also cross-compile MIPS32r2 for R36HD)
./build_curator.sh mac

# 3. Launch R36HD Studio (point CURATOR_SD_ROOT to your SD card or local backup)
CURATOR_SD_ROOT=/Volumes/R36HD python3 cli.py serve
```

Open `http://127.0.0.1:8765/` in your browser to drive the live `640×480` simulator, explore AI Studio, manage covers/PT-BR patches, sync RetroAchievements, or mirror a physical R36HD over USB-C.

> [!IMPORTANT]
> This repository **never** ships copyrighted ROMs, BIOS dumps, or user credentials. RetroAchievements connect tokens are stored locally with `0600` permissions and ignored by Git.

> [!WARNING]
> Hardware MIPS32r2 builds (`./build_curator.sh mips`) enforce `-mcpu=mips32r2 -mnan=legacy -mfp32`, reject any leaked C++ stdlib symbols in `frogui_libretro_mips.so`, and run a static ELF ABI gate on `curator_mac_usb.ko` verifying zero `$gp/$k0/$k1` touches.

---

## Verified Engineering Metrics

| Check | Result |
|---|---|
| **Cold boot / peak tracked RAM** | **`2.44 MiB`** cold · **`3.57 MiB`** peak (`<= 4.30 MiB` budget, `0` PNG fallbacks) |
| **Average frame render time (C99)** | **`348 µs`** (macOS host) · zero idle CPU spin when screen is static |
| **C99 compiler warnings (`curator-os/`)** | **`0` warnings** with `-Wunused-function -Wunused-variable` enabled |
| **Automated test suites** | **`28/28` `pytest tests`** (HTTP security + dossier pipeline + 640×480 pixel-exact golden snapshots) · **`7/7` RA integration** · **`18/18` acceptance polish** |
| **Hardware verification** | Live-tested on physical **R36HD** (`HiChip HC16xx MIPS 74Kc V4.12`, `589.82 BogoMIPS`, `169 MB` RAM) |

---

## To do X, read Y

| To do | Read |
|---|---|
| Understand the hardware rules, AI architecture & contributor workflow | [`AGENTS.md`](AGENTS.md) |
| Review every release and hardware measurement | [`CHANGELOG.md`](CHANGELOG.md) |
| Read the blind 2,000-output `8.38M` vs `15.42M` Co-Pilot benchmark | [`docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md`](docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md) |
| Read the Offline-First RetroAchievements architecture ADR | [`docs/RA_ARCHITECTURE_ADR.md`](docs/RA_ARCHITECTURE_ADR.md) |
| Fetch pinned third-party C dependencies | [`scripts/bootstrap.sh`](scripts/bootstrap.sh) |
| Run security, golden snapshot & pipeline tests | [`tests/test_server.py`](tests/test_server.py) and [`tests/test_golden_snapshots.py`](tests/test_golden_snapshots.py) |
| Retrain the natural `8.38M` Co-Pilot or pack Fable 5.2 lines | [`tools/train_couch_llm_natural.py`](tools/train_couch_llm_natural.py) and [`tools/build_fable_pack.py`](tools/build_fable_pack.py) |
| Browse historical v5–v7 design & audit reports | [`docs/history/`](docs/history/) |

---

## Testing & Updating

```bash
git pull
cat VERSION                 # 7.5.0
python3 -m pytest -q tests  # HTTP security + dossier pipeline + 640x480 golden snapshots
./build_curator.sh both     # macOS (.dylib) + R36HD MIPS32r2 (.so / .ko)
```

---

<p align="center"><img src="docs/assets/curator-mark.svg" alt="Curator OS" width="48"></p>
