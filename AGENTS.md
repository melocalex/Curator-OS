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

- `curator-os/curator_tokens.h` — Authored **Day** (`#F4F1E9` warm ivory), **Night** (`#101722` cinema lobby), and **High Contrast** (`#000000`) semantic palettes; offline Automatic schedule (`07:00–19:00`); persisted `prefs.cfg`.
- `curator-os/curator_i18n.h` — Complete externalized **`en`** and **`pt-BR`** string catalogs + locale-aware `0 / 1 / many` plural helpers. **Never hardcode UI strings in C screens; never use national flags in the language selector.**
- `curator-os/curator_draw.h` — Matte tactile RGB565 primitives, seamless rounded strokes, 2px theme-surface focus gaps, unified geometric icon family, restrained platform silhouette motifs, word-wrapped paragraph typography.
- `curator-os/curator_art.h` — Bounded 24-slot LRU artwork cache + 180 ms settled-selection decode debounce + aspect-preserving blitting + intentional missing-art fallback cards.
- `curator-os/curator_db.h` — Fast zero-dependency C loader for `catalog.tsv`, `collections.tsv`, `museum.tsv`, `user_status.tsv` (atomic temp-file + `rename()`), forgiving case- and Portuguese-accent-folding local search, and `frogui_launch.txt` handoff.
- `curator-os/curator_audio.h` — Precomputed 256-entry sine LUT quiet confirm/back/error SFX (no loud held-scroll ticks) + optional ambient music (**OFF by default**).
- `curator-os/curator_os.c` — Complete 4-destination controller-first UI (`Home`, `Library`, `Museum`, `Settings`) + `Console Browser`, `A–Z Letter Picker`, `Editorial Classics (Present vs. Missing)`, `Canonical Game Details`, `Article Reader`, `Global Search`, and `Storage/Save Recovery Modals`.

### Companion Toolchain & Live Studio (Python + Web UI)
- `server.py` + `emulator.py` + `static/index.html` — **R36HD Studio** (`http://127.0.0.1:8765/`): live 60 FPS Virtual Purple R36HD running the real compiled Curator OS, 100% offline pre-downloaded EmulatorJS WASM cores (`/ejs-data/`), Cover Scraper, PT-BR Auto-Patcher, and Native C App Lab (`sdk/r36hd_app.h`, `apps/pocket_synth.c`, `apps/neon_void.c`).
- `rom_scanner.py` — **ROM Scanner**: binary header sniffer (SNES/GBA/Mega Drive/GB/GBC/SMS/GG) + No-Intro CRC32/SHA1 identification + PO.B.R.E. PT-BR match + verified Wikipedia EN/PT summary fetcher + `--apply` one-command SD onboarding.
- `curator_sync.py` — Generates `/Volumes/R36HD/frogui/curator/{catalog,collections,museum}.tsv` (grouping Original + PT-BR editions under one canonical Game ID, preserving verified history/reception/fun facts/player perspectives).
- `patcher.py` & `pobre.py` & `mass_translate.py` — Pure-Python BPS/IPS patcher + `.zip`/`.rar`/`.7z` (`unar`) extractor + PO.B.R.E. (`romhackersbr-db`) matcher + 16-worker Mac NVMe mass translator.
- `scraper.py` & `cli.py` — Parallel Libretro Thumbnails box art scraper + macOS `sips` 250px resize.
- `scripts/fetch_ejs_cores.py` — Pre-downloads all 56 offline EmulatorJS WASM core bundles (~99 MB) into `static/ejs-data/` so browser gameplay works 100% offline.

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
5. **Enrich Verified Editorial Metadata (Strict No-Fabrication Rule):**
   - Add or update the canonical entry in `curator_sync.py` with **verified** fields only:
     - `dev`, `pub`, `year`, `release_date` (by region), `genre`, `players`
     - `hook_en` / `hook_pt` (concise 1-line premise)
     - `story_en` / `story_pt` (verified development history, mechanics, or cultural context)
     - `trivia_en` / `trivia_pt` ("Did you know? / Você sabia?" sourced fact)
     - `reception_en` / `reception_pt` (verified Famitsu / EGM / Metacritic / SuperGamePower / sales notes — **never invent review scores**)
     - `player_en` / `player_pt` (clearly labeled community / player perspectives — **never fabricate direct quotes**)
     - `sources` (explicit provenance string) & `related` (canonical IDs)
   - If verified history is unavailable, leave narrative fields blank — Curator OS will honestly show *"No verified historical notes yet"*.
6. **Rebuild Offline Catalog & Sync:**
   ```bash
   python3 curator_sync.py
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
