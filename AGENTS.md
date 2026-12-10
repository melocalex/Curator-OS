# AGENTS.md — Curator OS & R36HD Studio Agentic Engineering Guide

This repository is designed to be **fully agentic**: any AI coding agent or contributor can build, verify, extend Curator OS, cross-compile for the physical R36HD MIPS32r2 handheld, run the local 60 FPS emulator, and onboard new games end-to-end with zero guesswork.

---

## 1. Target Hardware Profile (Verified from Device Tree `dtb.bin`)

Never assume this handheld is a Rockchip RK3326 ARM64 R36S. The verified target is an **R36HD-class HiChip HC16xx** unit:

| Subsystem | Verified Specification | Constraints for Agents |
|---|---|---|
| **SoC / CPU** | HiChip HC16xx (`Hichip,1600`) · Single-core **32-bit MIPS 74Kc (`MIPS32r2`)**, hard-float FPU, legacy NaN, ~900 MHz | Must compile with `-target mipsel-linux-gnueabihf.2.17 -mcpu=mips32r2 -mnan=legacy -mfp32` → ELF `machine=8`, `e_flags=0x70001007` |
| **Co-Processor** | HiChip AVP RTOS (`avp.uImage`) via `amprpc` | Handles LCD/HDMI display engine, audio (`i2so`), and video decode |
| **RAM** | **256 MB DDR total**: 175.6 MB stock Linux / **207.6 MB** with `+32 MB` `mmz0` DTB reclaim | Keep Curator OS working set `< 10 MB`; artwork LRU cache hard-capped at `24` slots (~0.6–2.4 MB) |
| **GPU** | **No 3D GPU** (2D hardware blitter `hc16xx-ge` only) | Use matte RGB565 software rendering; **never** add live blur, animated shaders, or heavy particles |
| **Display** | **640×480 4:3 RGB565** (~3.5" LCD) + Mini-HDMI TX | Validate every layout at native `640×480`; support Large Text single-column reflow |
| **Connectivity** | **Offline** (no Wi-Fi or Bluetooth hardware) | All UI strings, catalog metadata, collections, and Museum exhibits MUST work 100% offline from `/mnt/sdcard/frogui/curator/` |
| **Clock / RTC** | No hardware battery RTC (`zhijack.sh` fake RTC) | Always check `curator_clock_is_valid()`; never fabricate "last played" dates when clock is unreliable |
| **Saves & Boot** | Unencrypted U-Boot + Linux 4.4.186 (`glibc 2.19`) + `libfreetype.so.6` | Preserve `favorites.txt`, `recent.txt`, `playtime.txt`, `roms/save/`, and `cubegm/frogui_launch.txt` contracts |

---

## 2. Repository Map & Feature Architecture

### Native C Frontend (`curator-os/`)
Compiled into both `build/frogui_real.dylib` (macOS live preview) and `build/frogui_libretro_mips.so` (R36HD hardware binary, deployed to `/Volumes/R36HD/cubegm/cores/frogui_libretro.so`):

- `curator-os/curator_typo.h` — Centralized semantic typography roles using **Source Sans 3 Regular + Semibold** (`fonts/SourceSans3-{Regular,Semibold}.ttf`, true FreeType/HarfBuzz native pixel rasterization via `font_set_px()`, zero synthetic bolding): Hero Title `26/29 px` Semibold, Section `19/22 px` Semibold, Body `16/19 px` Regular (`22/26 px` line height), Action `15/18 px` Semibold, Meta `13/15 px` Regular.
- `curator-os/curator_tokens.h` — Authored **Day** (`#F4F1E9`), **Night** (`#101722`), **High Contrast** (`#000000`), and 5 WCAG-verified **Console Accent Themes** (`Museum Teal`, `Atomic Purple`, `Super Famicom`, `Mega Drive Crimson`, `Game Boy Olive`).
- `curator-os/curator_cdb.h` — Zero-dependency binary indexed DB reader (`CDB1` format, `384 KB` compiled from `curator.sqlite3`) serving `O(log N)` lookups (<0.01 ms on MIPS32r2) for Franchise/Series links, internet-backed "If You Play X, You'll Like Y" recommendations, unlimited-length structured stories, Pocket Move Lists/Cheats, RetroAchievements/Offline Curator Medals, "On This Day" milestones, `2P / TV` tags, and persistent 5-star Gaming Journal (`journal.tsv`).
- `curator-os/curator_art.h` — Strictly separated media budgets: (1) 24-slot `256px` cover LRU cache (~660 KB) + 180 ms settled-selection debounce, AND (2) a single dedicated `640×224` (`280 KiB`) Hero Landscape Art slot (`hero/<game_id>.png`) prepared by `prepare_hero_media.py` — never stretching box covers.
- `curator-os/curator_os.c` — Complete controller-first UI including the v2 **Immersive 224px Hero Game Page**, **Full-Screen Collapsed-Header Story Reader Mode**, `"Because You Played"` Home shelf, `Select` **"Surprise Me"** classic shuffle, `L2`/`L2+R2` **OnionOS-style Quick Game Switcher**, and `2P / TV` Couch filter.

### Companion Toolchain, SQLite Graph & Live Studio (Python + Web UI)
- `curator-data/games/<game_id>.json` — **One clean standardized JSON file per game** (2,647 games standardized with Gemini 3 Flash from Libretro DB + Wikipedia EN/PT): `dev`, `pub`, `year`, `genre`, `hook_en/pt`, `story_en/pt`, `trivia_en/pt`, `reception_en/pt`, `player_en/pt`, `x_to_y`, and `sources`. Automatically ingested by `curator_sync.py` + `curator_graph.py`.
- `curator_pipeline.py` — Multi-source metadata harvester (official `libretro-database` .dat files + batched EN/PT Wikipedia + Reddit community snippets) + local Ollama / Gemini standardizer.
- `fill_missing_covers.py` — Multi-source missing box art recovery (internal ROM header + No-Intro CRC32 + cached GitHub Libretro Thumbnails + polite LaunchBox GamesDB fallback).
- `curator_graph.py` — Builds canonical relational SQLite (`curator-data/curator.sqlite3`) and compiles it to ultra-fast `curator-data/curator_extra.cdb` (`2.0 MB`, zero SQLite runtime overhead on MIPS32r2).
- `prepare_hero_media.py` — Downloads authentic Libretro `Named_Snaps` screenshots and crops crisp nearest-neighbor `640×224` pixel-art hero banners into `hero/` and `/Volumes/R36HD/frogui/curator/hero/`.
- `ra_sync.py` — Syncs real RetroAchievements trophy sets & unlocked progress via the official RA Web API (saved locally in gitignored `cache/ra_config.json` & `cache/ra_synced.json`) into `curator_extra.cdb` for offline handheld viewing, and powers live RA in R36HD Studio (`/api/ra/config`, `/api/ra/sync`).
- `curator-data/custom_games.json` — Clean agent-editable sidecar JSON for onboarding new games (history, fun facts, reception/Metacritic, community/player comments, series, `if_you_like` edges, move lists/codes, achievements) merged automatically by `curator_sync.py` + `curator_graph.py`.
- `rom_scanner.py` — **ROM Scanner & Safe Reindexer**: binary header sniffer + No-Intro CRC32/SHA1 + PO.B.R.E. PT-BR + Wikipedia EN/PT fetcher + **automatic timestamped backups (`backups/db_<timestamp>/`)** + `--apply` / `--reindex` / `--rollback <backup_dir>`.

---

## 3. Mandatory Checklist: What MUST Be Done When Adding a New Game

Whenever a user or agent adds one or more new games to the library, follow this exact pipeline (or run `rom_scanner.py <rom> --web --apply`):

1. **Identify via Binary Header & Hash (Never trust raw filenames):**
   ```bash
   python3 rom_scanner.py "/path/to/mystery_rom.zip" --web
   ```
   Verify detected platform, internal header title, CRC32, and official No-Intro release name.
2. **Place & Name Cleanly on SD:**
   - Copy ROM into `/Volumes/R36HD/roms/<platform>/` (`snes`, `sega`, `gba`, `gb`, `SMS`, `gg`, or `ps1`) using sanitized No-Intro naming.
   - **Never commit copyrighted ROM files or BIOS dumps to Git.**
3. **Scrape & Verify Box Art:**
   ```bash
   python3 cli.py scrape --root /Volumes/R36HD --folders <platform> --workers 12
   ```
   Confirm `.res/<stem>.png` exists (250px max edge, RGB PNG). If unavailable, verify Curator OS's missing-art fallback renders cleanly.
4. **Check & Apply Verified Brazilian Portuguese (PT-BR) Translation (If Compatible):**
   - Match by exact CRC32 against PO.B.R.E. (`pobre.py`) using non-destructive `mode="copy_ptbr"` so both `Original` and `Português (Brasil)` editions stay selectable in Game Details.
   - Stamp the glossy mini Brazil flag onto `.res/<stem> (PT-BR).png` (always stamping from the clean unbadged original cover so re-runs never double-stamp!).
5. **Enrich Verified Editorial Metadata via `curator-data/custom_games.json` (Strict No-Fabrication Rule):**
   - `rom_scanner.py --apply --web` automatically backs up all DBs to `backups/db_<timestamp>/` and seeds `curator-data/custom_games.json`.
   - Enrich the game's JSON entry with **verified** fields only:
     - `dev`, `pub`, `year`, `release_date` (by region), `genre`, `players`, `series`
     - `hook_en` / `hook_pt`, `story_en` / `story_pt`, `long_story_en` / `long_story_pt` (unlimited length!)
     - `trivia_en` / `trivia_pt` ("Did you know? / Você sabia?")
     - `reception_en` / `reception_pt` (explicitly attributing edition scores — e.g. DS Metacritic vs original SNES!)
     - `player_en` / `player_pt` (clearly labeled community perspectives — never fabricate quotes)
     - `if_you_like` (list of `{game, reason_en, reason_pt, source}`), `guides` (move lists/cheats), `achievements`
     - `sources` (explicit provenance string)
6. **Safe 1-Command Reindex (Auto-Backup + SQLite + Binary `CDB1` + SD Sync):**
   ```bash
   python3 rom_scanner.py --reindex
   # Rollback anytime if anything looks wrong:
   # python3 rom_scanner.py --rollback backups/db_<timestamp>
   dot_clean -m /Volumes/R36HD && sync
   ```
7. **Verify Live:**
   - Launch `python3 server.py --port 8765`, verify the game appears under its console, check its cover + Game Details in **both `en` and `pt-BR`** and **both Day and Night**, and launch it once to confirm the offline WASM core runs with zero errors.

---

## 4. Build, Test & Safety Rules for Code Changes

- **Dual-target build (macOS + R36HD MIPS32r2):**
  ```bash
  ./build_curator.sh both
  ```
- **Verify MIPS32r2 ABI before flashing to SD:** Confirm `machine=8` and `flags=0x70001007` (must only link `libc.so.6`, `libfreetype.so.6`, `libm.so.6`, `libpthread.so.0` against target `glibc 2.19`).
- **Deploy to SD (Always clean AppleDouble `._*` dot-files!):**
  ```bash
  COPYFILE_DISABLE=1 cp build/frogui_libretro_mips.so /Volumes/R36HD/cubegm/cores/frogui_libretro.so
  dot_clean -m /Volumes/R36HD && sync
  ```
- **Design & Accessibility Guardrails:**
  - Never scatter literal hex colors; use `CuratorPalette` semantic tokens from `curator_tokens.h`.
  - Keep every text contrast `>= 4.5:1` and focus/UI indicator contrast `>= 3.0:1` across Day, Night, and High Contrast.
  - Keep a visible 2px theme-surface gap between filled primary buttons and focus outlines.
  - Keep `ambient_music` OFF by default and never block scrolling on image decoding.
  - Never give an unavailable/missing classic an active Play button.
  - Always back up original SD binaries before replacing them (`dtb.bin.orig`, `originals-before-mod/frogui_libretro.so`).
