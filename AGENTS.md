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
Compiled into both `build/frogui_real.dylib` (macOS live preview) and `build/frogui_libretro_mips.so` (R36HD hardware binary, deployed to `/Volumes/R36HD/cubegm/cores/frogui_libretro.so`, MIPS32r2 ELF `.bss = 3.00 MiB`):

- `curator-os/curator_typo.h` — Centralized semantic typography roles using **Source Sans 3 Regular + Semibold** (`fonts/SourceSans3-{Regular,Semibold}.ttf`, true FreeType/HarfBuzz native pixel rasterization via `font_set_px()`, lazy Unicode fallback, blank-glyph cache hits, LTR fast-path, and 512-entry O(1) ellipsized-text cache): Hero Title `26/29 px` Semibold, Section `19/22 px` Semibold, Body `16/19 px` Regular (`22/26 px` line height), Action `15/18 px` Semibold, Meta `13/15 px` Regular.
- `curator-os/curator_tokens.h` — Authored **Day** (`#F4F1E9`), **Night** (`#101722`), **High Contrast** (`#000000`), and 5 WCAG-verified **Console Accent Themes**.
- `curator-os/curator_cdb3.h` — Zero-dependency binary indexed DB reader (`CDB3` format, endian-safe byte decoding, CRC32 validation, bounds-checked facets, negative-cached bad dossiers). Keeps only the `~0.82 MiB` resident index (`6,120+` games, pre-sorted A–Z) in RAM and streams individual Deep Dossiers & Museum Exhibitions on demand into a `256 KiB` LRU ring (`8` slots).
- `curator-os/curator_res.h` & `curator-os/curator_model.h` — Strictly separated non-blocking `.r565` resource budgets (cover pool capped at `1.5 MiB` + single Hero/Gallery/Lightbox slots), `16.16` fixed-point + `1:1 memcpy` blitter (zero hardware `div` in inner loop), save-state/SRAM + `.state.png` probe (`roms/save/states`, `cubegm/states`, `cubegm/saves`), `playtime.tsv` session tracking, and `user_shelves.tsv` (`Hide` / `My Shelf`).
- `curator-os/curator_layout.h` — Virtualized article line-wrap cache (`O(visible lines)` binary search during scrolling, zero per-frame layout rebuilds).
- `curator-os/curator_log.h`, `curator-os/curator_utils_ui.h`, `curator-os/curator_audio.h` — Filename-ordered 24h rotating SD logger, in-OS Gaming Journal / Offline Clock Set / 24h Health Log Viewer modals, and warm procedural stereo Rhodes lobby music.
- `curator-os/curator_os.c`, `curator_v5_home.h`, `curator_v5_details.h`, `curator_v5_museum.h`, `curator_series.h` — Complete controller-first UI: vertical Discovery Home, **Classics-First** console browsing (`sort_mode = 3`), 4-mode Full-Library Museum (`Acervo` + `L2` Letter Jump, Dynamic `Timeline` + 6×6 Year Picker, `Percursos` / Discover Series, `Exhibitions` with Museum Passport), 60 FPS animated Discover Series worlds, Session-Length Surprise Me, 60s Idle Attract Mode, and frame-time + Linux `VmRSS`/`VmHWM` telemetry.

### Companion Toolchain, CDB3 Builder & Live Studio (Python + C + Web UI)
- `curator_store_v3.py` & `tools/bake_r565.c` — Atomic (`*.tmp` + `fsync` + `rename`) `CDB3` store compiler & native C `.r565` image pre-baker (`thumb`, `card`, `hero`, `gal_t`, crisp up-to-`560×340` `gal_f`, perceptual aHash dedup, and `v5_coverage_report.json` invariant verifier).
- `tools/deep_harvest_full_v52.py` & `tools/curate_flagship_dossiers.py` — Polite multi-source Wikipedia EN/PT deep multi-section dossier harvester, verified magazine review extractor, and Libretro Thumbnails screenshot gallery downloader (strictly zero fabrication — every claim and review carries an exact source URL).
- `tools/zhijack_r36hd.sh` & `tools/collect_logs.py` — Hardware launcher loop with fake-RTC restore-before-prune, atomic `time_save.txt`, real `playtime.tsv` recording, `auto_relaunch` support, 24h rotating crash bundles, and Mac/PC diagnostic log collector.
- `rom_scanner.py` & `ingest_nointro.py` — Binary ROM header sniffer + No-Intro CRC32/SHA1 + strict EN/PT-BR filter + PO.B.R.E. PT-BR patcher (`pobre.py` / `mass_translate.py`) + timestamped DB backups (`backups/`).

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
