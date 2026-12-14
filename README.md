<p align="center"><img src="docs/assets/banner.svg" alt="Curator OS" width="100%"></p>
<p align="center">
  <b>Turning a $30 single-core MIPS32 handheld (169 MB RAM, zero GPU, zero Wi-Fi) into an interactive video-game museum, offline RetroAchievements engine, and on-device AI Co-Pilot.</b><br>
  Version: <b><code>7.5.0</code></b> (<a href="VERSION"><code>VERSION</code></a>) ·
  <a href="#see-it-in-action-native-640480">Screenshots</a> ·
  <a href="#what-curator-os-actually-does">Features</a> ·
  <a href="#on-device-ai-co-pilot--ai-studio">AI Co-Pilot</a> ·
  <a href="#quick-start-in-3-steps">Quick Start</a> ·
  <a href="#to-do-x-read-y">Docs</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

## Why Curator OS exists

Most retro handheld menus are endless alphabetical lists of thousands of filenames — you scroll for 15 minutes and play nothing.

**Curator OS** replaces the stock **R36HD** (`HiChip HC16xx MIPS 74Kc`, 169 MB RAM, no 3D GPU, no Wi-Fi) interface with a fast, bilingual (**English & PT-BR**) **C99** operating experience that makes a 6,120-game SD card feel like a living console museum, complete with a sarcastic **offline AI Co-Pilot** watching your gameplay in RAM and **offline RetroAchievements** trophy pop-ups inside stock `picoarch`.

---

## See it in action (Native `640×480`)

Every screenshot below is rendered directly by Curator OS's native C99 RGB565 engine (zero webviews, zero GPU shaders):

| Auto-Rotating Classics Home & Continue Playing | Deep Editorial Game Dossier & RetroAchievements |
|---|---|
| <img src="docs/screenshots/v75_en/01_home_classics.png" alt="Auto-Rotating Classics Home" width="100%"> | <img src="docs/screenshots/v75_en/02_game_details.png" alt="Chrono Trigger Dossier" width="100%"> |

| AI Studio · Mood & Style (`21` Combinatorial Tags · `< 1.5 ms`) | AI Studio · Cartridge Mashup (*Super Hang-On + Streets of Rage 2 → Road Rash*) |
|---|---|
| <img src="docs/screenshots/v75_en/03_ai_studio_mood.png" alt="AI Studio Mood and Style" width="100%"> | <img src="docs/screenshots/v75_en/04_ai_studio_mashup.png" alt="AI Studio Cartridge Mashup" width="100%"> |

| AI Studio · Offline Co-Pilot (`Claude Fable 5.2` + `8.38M` TinyLM) | Living Museum · 6,120 Archive, 96 Series, 48 Creators, 48 Studios, Sound Chip Synth |
|---|---|
| <img src="docs/screenshots/v75_en/05_ai_studio_copilot.png" alt="Offline AI Co-Pilot" width="100%"> | <img src="docs/screenshots/v75_en/06_museum_hub.png" alt="Living Museum Grand Hall" width="100%"> |

| Discovery Vault · Curated Hidden Gems | Offline RetroAchievements Library (`rcheevos v12.5`) |
|---|---|
| <img src="docs/screenshots/v75_en/07_discovery_vault.png" alt="Discovery Vault" width="100%"> | <img src="docs/screenshots/v75_en/08_retroachievements.png" alt="Offline RetroAchievements" width="100%"> |

<p align="center">
  <img src="docs/screenshots/v75/02_snes_ingame_fable52_bubble.png" alt="In-game Co-Pilot speech bubble inside Super Mario World" width="430"><br>
  <sub><b>In-game Co-Pilot speech bubble</b> composited directly onto the 60 FPS RGB565 SNES framebuffer (<code>0.52 ms/frame</code>, zero FPS drop).</sub>
</p>

---

## What Curator OS actually does

### 1. Living Cartridge Museum (`curator-os/ui_home.h`, `ui_details.h`, `ui_museum.h`, `ui_hub.h`)
- **Auto-Rotating Classics Home + Dedicated `Continue Playing`:** The hero banner gently cycles through 3 curated classics from different consoles every 8 seconds (with a persisted offline boot seed so every cold boot on a clockless handheld brings fresh picks), while your recently played and favorite games stay cleanly separated in **Continue Playing**.
- **Deep Editorial Dossiers for 6,120+ Games:** Full multi-section history (*Story*, *Gameplay*, *Development*, *Sound & Music*, *Around the World*, *Legacy*), verified magazine reviews, community perspectives, gameplay galleries, and **Secrets & Legends** — streamed on-demand from a single compact **`CDB3`** binary store (`< 3.6 MiB` peak tracked RAM).
- **Connected Knowledge Wings:** Browse **48 Creators** and **48 Studios** with baked portraits/logos, **96 themed Series** with custom animated worlds, **30 Museum Exhibitions**, a dynamic **Timeline + 6×6 Year Picker**, **Brazilian Gaming Memory**, and a **Procedural Sound Museum** that synthesizes classic sound chips live in C99.
- **Forgotten Masterpiece Guided Discovery (`ui_session.h`):** A 5-stage anti-choice-paralysis journey that reveals an unplayed hidden gem, explains why it matters, shows its museum connections, and launches it in one tap.
- **Full Accessibility & Themes:** Authored **Day**, **Night**, and **High Contrast** palettes, 5 unlockable console accent themes, 4 FreeType/HarfBuzz font families, Large Text reflow, Reduce Motion, and instant **English ↔ PT-BR** switching.

### 2. On-Device AI Co-Pilot & AI Studio (`curator-os/ai_studio.h`, `tools/curator_couch_llm.h`)
A **100% offline** companion that knows your library, mixes cartridges by gameplay feel, and reacts to what is happening on screen while you play:

| Layer | Engine & Data | Footprint | Measured Latency |
|---|---|---|---|
| **Tier 1 · Instant Pack (`FBL1`)** | **38,400** validated zero-template reactions (`Claude Fable 5.2`, `70,811` sorted FNV-1a keys, `0 KB` heap RAM) — covers **99.90%** of all 6,120 games in PT-BR and **99.79%** in EN on launch | `4.16 MB` on SD (`mmap`) | **`< 0.05 ms`** on R36HD |
| **Tier 2 · Live Neural Net (`8.38M`)** | 4-bit group-32 **PLE TinyLM** (Gemma-style Per-Layer Embeddings, `slvDev/esp32-ai` C99 runtime) retrained on **74,570** natural non-encyclopedia pairs, running on a non-blocking background `pthread` | `4.51 MB` weights · `1.72 MiB` RAM | **`~27 s`** on R36HD MIPS 74Kc · **`153 ms`** on macOS |
| **128-Dim Vector Engine (`CVEC`)** | Graph + functional gameplay vectors powering **Mood & Style** (21 tags), **Cartridge Mashup** (*Super Hang-On + Streets of Rage 2 → Road Rash*), **Console Swap**, and background **Next-Game** recommendations | `789 KB` on SD (`mmap`) | **`< 1.5 ms`** on R36HD |
| **1 Hz Live RAM-Sense** | Reads `RichPresencePatch` memory state across **2,508 games** to trigger live in-game speech bubbles on **Boss fights**, **Last life**, **Zone changes**, and **Achievement unlocks** | Integrated in proxy core | **`0.52 ms/frame`** overlay composite |

> [!TIP]
> We ran a **blind 2,000-output C99 head-to-head benchmark** comparing `8.38M` against a `15.42M` PLE-Heavy model ([`docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md`](docs/V83_COUCH_LLM_BENCHMARK_8M_VS_16M.md)). **`8.38M` won** on quality, diversity, speed (`1.49×`), and footprint (`1.84×` smaller).

### 3. Offline-First RetroAchievements (`curator-os/ra.h`, `tools/curator_ra_proxy.c`)
- **Transparent Libretro Proxy Core (`curator_ra_proxy_libretro.so`, `515 KB` MIPS32r2):** Wraps stock Libretro cores on unmodified `picoarch` with official MIT-licensed **`rcheevos v12.5`** in **Casual mode (`h=0`)**.
- **Works 100% Offline on the Handheld:** Evaluates achievements in real time, renders crisp 60 FPS RGB565 golden trophy pop-ups inside games, and writes crash-safe SHA-256 checksummed unlocks to `ra_pending_awards.tsv`.
- **Honest Sync in R36HD Studio:** Plug into your Mac to validate and submit pending Casual unlocks via official RetroAchievements APIs (`0600` connect tokens, zero plaintext password storage, zero RetroArch impersonation).

### 4. R36HD Studio & Bare-Metal USB-C Live Mirror (`studio/`, `tools/curator_mac_usb.c`)
- **Local Web Studio (`python3 cli.py serve`):** Live **60 FPS macOS C99 Simulator** in your browser, ROM & cover manager, PT-BR auto-patcher (`.bps`/`.ips`/PO.B.R.E.), RetroAchievements offline cache prep & sync, and one-click SD safe eject.
- **Zero-Wi-Fi USB-C Live Mirror:** Custom freestanding MIPS32r2 Linux 4.4 kernel module (`curator_mac_usb.ko`, `10 KB`, verified zero `$gp/$k0/$k1` touches) streams the physical R36HD framebuffer over raw USB-C CDC-NCM to your Mac with live mouse clicks, virtual D-pad control, and remote shell execution.
- **Security Hardened:** Strict `Content-Type: application/json` + `Origin`/`Host`/`Sec-Fetch-Site` CSRF/DNS-rebinding guards, `resolve() + is_relative_to()` path-traversal checks on all file routes, and XSS-safe JSON script escaping — verified in [`tests/test_server.py`](tests/test_server.py).

---

## Repository architecture

```text
Curator-OS/
├── VERSION                 Single source of truth for release version (7.5.0)
├── cli.py                  Unified CLI entrypoint (serve, scan, scrape, patch)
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
│   └── progression.h       Museum Passport, Curator Ranks & collector unlocks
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
