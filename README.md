<div align="center">

<img src="docs/screenshots/00_boot_splash.png" alt="Curator OS Atomic R36HD+ Boot Splash" width="520" />

# Curator OS v5.1 & R36HD Studio

**A warm, contemporary, controller-first gaming library, animated franchise showcase & interactive museum — engineered from scratch in C99 for MIPS32r2 retro handhelds (`640×480`) with complete English & Português (Brasil) parity.**

![Version](https://img.shields.io/badge/Curator%20OS-v5.1-0b6b62?style=flat-square)
![Platform](https://img.shields.io/badge/Hardware-HiChip%20HC16xx%20MIPS32r2-6366f1?style=flat-square)
![RAM](https://img.shields.io/badge/Own%20RAM-1.71%E2%80%932.31%20MiB%20(6%2C120%20Games)-246343?style=flat-square)
![Consoles](https://img.shields.io/badge/Consoles-11%20Systems%20%2B%20Pixel--Art%20Pads-8a3d00?style=flat-square)
![Series](https://img.shields.io/badge/Discover%20Series-96%20Animated%20Themes-b3263e?style=flat-square)
![Logging](https://img.shields.io/badge/Diagnostics-24h%20Rotating%20SD%20Logger-192332?style=flat-square)

</div>

---

> **Curator OS v5.0** turns an inexpensive MIPS32r2 handheld into a tactile, fast, visually alive gaming collection and museum — combining Switch immediacy, SteamOS library craft, PSP XMB predictability, OnionOS quick-switching, and MinUI speed while keeping total frontend RAM under **2.4 MiB** across **6,125+ games**.

---

## What's New in Curator OS v5.1

- **Real Hardware Playtime, True Save Resume & In-OS Utilities:**
  - `zhijack.sh` records real gameplay duration into `/frogui/curator/playtime.tsv`, powering real hours/minutes played and the new **Gaming Journal & Stats** modal.
  - On-demand detection of `/cubegm/states/` and `/cubegm/saves/` flips **Play → Continue** honestly with save timestamps — plus an opt-in **"Boot straight to last game"** OnionOS toggle in Settings.
  - **Never pull the SD card just to tweak basics:** Built-in **Offline Clock Set** (`/cubegm/time_save.txt`), **On-Device 24h Health & Crash Log Viewer**, and **USB Transfer Mode** (`usb_mode.sh`) right inside Settings.
- **Warm Procedural Lobby Music + TV / 2-Player Mini-HDMI Night:** Upgraded the zero-alloc integer-LUT audio engine in `curator_audio.h` with a calm stereo Rhodes/electric-piano ambient lobby theme (3DS/Wii-Shop warmth, `< 1%` MIPS CPU), plus a dedicated **"TV / 2-Player Night (Mini-HDMI)"** shelf prioritizing classic co-op & fighters.
- **Instant `O(1)` Museum Acervo & PS1 / Arcade Readiness:** Eliminated the 6,120-game `qsort` when entering Museum Acervo (pre-sorted in `CDB3` for `0 ms` open on single-core MIPS32), and added **PlayStation 1 (`ps1`)** and **Arcade (`cps1`/`cps2`/`neogeo`)** support with handcrafted pixel-art PS1 & Fight Stick controllers alongside all 9 active consoles.
- **96 Animated "Discover Series" Worlds + `[R2]` Instant Discovery:** Bespoke 60 FPS pixel-art animated scenes (Castlevania's vampire castle & flying bats, Mega Man firing charge shots, Super Mario jumping under `?` blocks, Zelda's Triforce, Sonic loops, and more) reachable anytime from the bottom-right **`[R2] Discover ...`** pill.
- **Expanded Flagship Deep Dossiers, 400+ Verified Classics Galleries & Clean EN/PT-BR Catalog:** Cleaned 85 noisy Wikipedia list/disambiguation blurbs, removed 5 stray `(Ja)`-only ROMs, rescued missing iconic covers (*Super Mario Land 1 & 2*), expanded verified Libretro screenshot galleries across **400+ Classics**, and authored **30+ deep 400–600 word bilingual dossiers** with verified historical magazine reviews (*Famitsu*, *EGM*, *Mean Machines*, *IGN*).
- **24-Hour Rotating Hardware, App & Gameplay Logger:** Continuous USB-safe diagnostics on SD (`curator_log.h` + `zhijack_r36hd.sh` + `tools/collect_logs.py`) capturing boot RAM, every game/app launch, missing cores/ROMs, instant crashes (`dmesg` + stderr), and 30s gameplay heartbeats with automatic **24-hour retention**.

---

## Visual Tour (Native `640×480` RGB565 Captures)

Every screenshot below is captured **1:1 at native `640×480` RGB565** directly from the compiled C99 engine — zero desktop mockups.

### Home — Vertical Discovery Feed, Masterpiece Badges & Accessible Day/Large-Text Reflow
| Vertical Discovery Home (Night · English) | Accessible Day Mode + Large Text Reflow (PT-BR) |
| :---: | :---: |
| ![Home Night v5](docs/screenshots/v5_01_home_pt.png) | ![Home Day Large PT-BR](docs/screenshots/v5_11_home_day_en_large.png) |

### 9 Consoles with Handcrafted Pixel-Art Controllers & Fast Console Classics
| All 9 Consoles + Pixel-Art Controllers & Cover Mosaics | NES Browser with Fast `Classics` & `Essentials` Filter |
| :---: | :---: |
| ![Library 9 Consoles](docs/screenshots/v5_02_library_9consoles.png) | ![NES Classics](docs/screenshots/v5_03_nes_classics.png) |

### 96 Animated "Discover Series" Worlds (60 FPS Pixel-Art Scenes + `[R2]` Shuffle)
| Castlevania — Vampire Castle & Flying Bats | Mega Man — Cyber Skyline & Charge Shots | Super Mario — `?` Block, Coin & Warp Pipe |
| :---: | :---: | :---: |
| ![Discover Castlevania](docs/screenshots/v5_09_discover_castlevania.png) | ![Discover Mega Man](docs/screenshots/v5_09b_discover_megaman.png) | ![Discover Mario](docs/screenshots/v5_09c_discover_mario.png) |

### Full-Library 4-Mode Museum (100% of Games, Dynamic Timeline & 25 Exhibitions)
| Collection (`Acervo`) — All 6,125 Works | Dynamic Timeline (1983–Present · Paginated) | 25 Bilingual Exhibitions with Cover Mosaics |
| :---: | :---: | :---: |
| ![Museum Acervo 6125](docs/screenshots/v5_04_museum_acervo_6125.png) | ![Museum Timeline](docs/screenshots/v5_05_museum_timeline.png) | ![Museum Exhibitions](docs/screenshots/v5_05b_museum_exhibitions.png) |

### Deep Virtualized Dossiers, Verified 4-Image Galleries + Lightbox & Honest Reviews
| Chrono Trigger — Structured Deep Dossier | Verified 4-Image Gallery (aHash Deduped) | Full-Screen Controller Lightbox (`1 / 4`) |
| :---: | :---: | :---: |
| ![Chrono Deep History](docs/screenshots/v5_06_chrono_deep_history.png) | ![Chrono Gallery](docs/screenshots/v5_07a_chrono_gallery.png) | ![Chrono Lightbox](docs/screenshots/v5_07b_chrono_lightbox.png) |

| Attributed Historical Press Reviews (No Fake Quotes) | Live RAM & 24h Diagnostic Log Readout in Settings | Adaptive Cover + Scene & Quick Switcher (`L2`) |
| :---: | :---: | :---: |
| ![Chrono Honest Opinions](docs/screenshots/v5_08_chrono_opinions.png) | ![Settings RAM & Logs](docs/screenshots/v5_10_settings.png) | ![Quick Switcher](docs/screenshots/v2_16_quick_switcher.png) |

### In-OS Hardware Utilities (Gaming Journal, Offline Clock & 24h On-Device Log Viewer)
| Personal Gaming Journal & Playtime Stats | Offline Clock Set (`/cubegm/time_save.txt`) | On-Device 24h Health & Crash Log Viewer |
| :---: | :---: | :---: |
| ![Gaming Journal](docs/screenshots/v5_12_gaming_journal_stats.png) | ![Clock Set](docs/screenshots/v5_13_clock_set_modal.png) | ![Health Logs 24h](docs/screenshots/v5_14_health_logs_24h.png) |

---

## Measured Memory & Performance: Baseline (`489f203`) vs. Curator OS v5.0

> **Honest measurement scope:** Live RAM & frame telemetry below are instrumented directly from `curator_qa_mem_report()` on the native macOS C99 preview build (`build/frogui_real.dylib`, `640×480` RGB565) running against the full **6,125-game** SD card catalog (`curator_store.cdb3`). The stripped `1.2 MB` MIPS32r2 binary (`build/frogui_libretro_mips.so`) compiles with zero warnings and matches the target ELF ABI (`machine=8`, `flags=0x70001007`); physical R36HD runtime measurement occurs upon inserting the flashed SD card.

| Metric | Legacy Baseline (`489f203`) | Curator OS v5.0 (Measured) | Improvement |
|---|---|---|---|
| **Catalog Size Tested** | 2,424 games (hard cap `3,200`) | **6,125 games** (dynamic, no cap) | **2.5× larger library** |
| **Resident Index RAM** | `15.04 MiB` (`33.84 MiB` at 7.2k) | **`0.82 MiB`** (`862 KB`) | **~18× – 41× less RAM** |
| **Total Frontend Own RAM (Boot)** | `~20.95 MiB+` | **`1.71 MiB`** (`1,796 KB`) | **12× smaller** |
| **Total Frontend Own RAM (Peak + Lightbox)** | `> 25 MiB` (OOM risk on large libs) | **`2.31 MiB`** (`2,422 KB`) | **< 25% of 10 MiB budget** |
| **After Leaving Lightbox / Details** | Hero/buffers retained | **`lightbox_bytes = 0 B`** | Immediate reclamation |
| **Runtime PNG Decodes During QA** | Every cover/gallery decoded live | **`0` PNG fallbacks** (`100` `.r565` hits) | Instant blits, zero hitch |
| **Layout Rebuilds While Scrolling History** | Full-article re-measure per frame | **`0` rebuilds** (`before=2, after=2`) | `O(visible lines)` |
| **Museum Reachability Invariant** | 101 exhibition-linked games only | **`6,125 / 6,125`** (`diff = 0`) | **100% library access** |
| **Timeline Year Coverage** | Hardcoded 1985–2006 (max 16/yr) | **34 dynamic years** + Undated | No silent exclusions |
| **Compiled Binary Size** | `1.1 MB` MIPS32 `.so` | **`1.2 MB`** MIPS32 `.so` · `480 KB` macOS `.dylib` | Zero compiler warnings |

---

## 24-Hour Rotating Hardware, App & Gameplay Logger

When running on real handheld hardware, diagnosing why a port, emulator core, or freshly added ROM failed to launch used to be guesswork because stock `zhijack.sh` overwrote its single log on every boot or game launch.

Curator OS v5.0 introduces a **3-layer, USB-mode-safe, 24-hour rotating logging pipeline** directly on your SD card:

1. **Hardware Boot, App & Gameplay Wrapper ([`tools/zhijack_r36hd.sh`](tools/zhijack_r36hd.sh) → `/cubegm/zhijack.sh`):**
   - Appends continuous hourly timelines to `/mnt/sdcard/cubegm/logs/history/session_YYYYMMDD_HH.log` (boot RAM, SD free space, CPU governor, every `frogui` / standalone app / emulator core start, exit code, and play duration).
   - Writes lightweight **30-second gameplay heartbeats** (`PLAY_HEARTBEAT elapsed=... free=...MB`) without holding open SD file descriptors (so USB transfer mode can cleanly unmount `/mnt/sdcard`).
   - **Automatic Crash & Failure Bundles:** If any app, emulator core, or `frogui` exits with `rc != 0`, fails a pre-launch file check (`missing_core` / `missing_rom` / `app_missing`), or dies within `< 5s`, it immediately saves `/mnt/sdcard/cubegm/logs/history/crash_<kind>_YYYYMMDD_HHMMSS.log` containing `ls -la`, `free -m`, the last 32 KB of stdout/stderr, and `dmesg | tail -n 30`.
   - Automatically prunes files older than **24 hours** (`1440 min`, with an RTC-safe 36-file cap fallback).
2. **Native C99 Frontend Logger ([`curator-os/curator_log.h`](curator-os/curator_log.h)):**
   - Writes structured lifecycle logs to `/mnt/sdcard/frogui/curator/logs/curator_YYYYMMDD_HH.log` (auto-pruned at 24h / max 24 files / 256 KiB per file).
   - Records `BOOT` (`CDB3` status, counts, font, index RAM), pre-launch core & ROM `stat()` validation (`[PLAY]` / `[ERR ] LAUNCH_FAIL`), and `EXIT` cache telemetry.
   - Displays live active 24h log count & size right inside **Settings**.
3. **1-Command Mac/PC Diagnostic Collector ([`tools/collect_logs.py`](tools/collect_logs.py)):**
   Plug your SD card into your computer and run:
   ```bash
   # Summarize the last 24h of boots, game runs, errors, and crashes
   python3 tools/collect_logs.py --sd /Volumes/R36HD

   # Export a full shareable diagnostic report
   python3 tools/collect_logs.py --sd /Volumes/R36HD --out r36hd_diagnostics_24h.txt
   ```

---

## System Architecture

```mermaid
flowchart TB
    subgraph HW["R36HD Handheld (MIPS32r2 · 640x480 · 100% Offline SD)"]
        BOOT["U-Boot + Linux 4.4.186\n+ dtb.bin (+32 MB RAM)"] --> ZHI["zhijack.sh\n(Launch Loop + 24h Crash & Play Logger)"]
        ZHI --> CUR["Curator OS v5.0 (frogui_libretro.so)\n1.2 MB Native C99 · < 2.4 MiB RAM"]
        CUR --> CDB["/frogui/curator/curator_store.cdb3\n0.80 MiB Resident Index + On-Demand Dossiers"]
        CUR --> R565["/frogui/curator/r565/\n12,301 Pre-Baked RGB565 Variants"]
        CUR --> CLOG["/frogui/curator/logs/ + /cubegm/logs/history/\n24h Rotating Diagnostic Logs"]
        CUR --> LAUNCH["frogui_launch.txt\n→ picoarch / 9 Console Libretro Cores"]
    end

    subgraph MAC["R36HD Studio (macOS Companion & Live Emulator)"]
        SRV["server.py + emulator.py\n(60 FPS WebSocket + Offline WASM Cores)"]
        SCAN["rom_scanner.py + ingest_nointro.py\n(Header Sniffer + EN/PT-BR Filter + No-Intro)"]
        PTBR["pobre.py + patcher.py + mass_translate.py\n(Exact CRC32 BPS/IPS + Brazil Flag Badge)"]
        PIPE["curator_pipeline.py + curator_store_v3.py + bake_r565\n(Multi-Source Harvest + CDB3 Compiler + aHash Dedup)"]
        ZIG["build_curator.sh\n(clang macOS + zig cc MIPS32r2)"]
        LOGC["tools/collect_logs.py\n(24h SD Log Collector)"]
    end

    SCAN --> PIPE
    PTBR --> PIPE
    PIPE --> CDB
    PIPE --> R565
    ZIG --> CUR
    CLOG -.-> LOGC
```

---

## Target Hardware & Compatibility Matrix

Reverse-engineered directly from the device's unencrypted 271-node Flattened Device Tree (`dtb.bin`):

| Component | Verified Hardware Specification | Notes |
|---|---|---|
| **SoC** | **HiChip HC16xx (`Hichip,1600`)** | Multimedia TV/projector SoC (not a Rockchip RK3326) |
| **Main CPU** | Single-core **32-bit MIPS 74Kc (`MIPS32r2`)**, hard-float FPU, legacy NaN | PLL clocks `900 MHz` / `1188 MHz` · ELF `machine=8`, `flags=0x70001007` |
| **Co-Processor** | **HiChip AVP RTOS** (`avp.uImage`) via `amprpc` | Offloads display engine, Mini-HDMI TX, I2S audio, and video decode |
| **RAM** | **256 MB DDR total** (`175.6 MB` stock Linux → **`207.6 MB`** with `+32 MB` `mmz0` DTB reclaim) | Reclaims 32 MB from unused 1080p MP4 decoder pool (`mmz0`) with instant `dtb.bin.orig` rollback |
| **Graphics** | **No 3D GPU** · Hardware 2D blitter (`hc16xx-ge`) | Runs SNES, MD, GBA, GB/C, SMS, GG, NES, 32X, NGPC, 2D/early-3D PS1, and native MIPS32 ports |
| **Display & Video** | **640×480 4:3 IPS LCD** (PWM backlight) + **Mini-HDMI TX** | Full-speed TV output driven by AVP |
| **USB / OTG** | **2× MUSB controllers** (`dr_mode = "host"` by default) | External USB controllers via OTG + MTP transfer mode |
| **Wireless / RTC** | No Wi-Fi/BT · Software fake-RTC (`zhijack.sh`) | Entire OS, search, classics, Museum, and 24h logs work **100% offline** |

| Device / Platform | CPU / Architecture | Status | Details |
|---|---|---|---|
| **R36HD** (HiChip HC16xx) | `MIPS32r2` 74Kc · 256 MB DDR · `640×480` | **Native (Plug-and-Play)** | Verified drop-in `frogui_libretro.so`, `L2`/`R2` unlock, Mini-HDMI TX, `+32 MB` `dtb.bin` mod, and 24h `zhijack.sh` logging. |
| **GB350 / R36S HiChip Clones** (`cubegm` firmware) | `MIPS32r2` · `glibc 2.19` · `640×480` | **Drop-in Binary** | Works on any board using `/cubegm/cores/frogui_libretro.so` and `/frogui/`. Only apply the `dtb.bin` RAM mod on identical `Hichip,1600` Device Trees. |
| **macOS** (Apple Silicon & Intel) | `arm64` / `x86_64` | **Native Studio + 60 FPS Core** | Runs `./build_curator.sh mac` (`480 KB` `.dylib`) live inside **R36HD Studio** with offline EmulatorJS WASM cores. |
| **Linux / Windows** (Desktop) | `x86_64` / `arm64` | **Companion Tools** | `rom_scanner.py`, `curator_store_v3.py`, `mass_translate.py`, `collect_logs.py`, and Studio run on Python 3. |
| **Genuine Rockchip RK3326 R36S** (ArkOS / AmberELEC) | ARM `aarch64` | **Not Drop-in (Portable)** | Different CPU & OS (`aarch64`). Pure C99 + Libretro core can be cross-compiled for `aarch64`/`armhf` with a thin launcher. |

---

## Authored Semantic Color System (WCAG 2.2 Verified)

Defined centrally in [`curator-os/curator_tokens.h`](curator-os/curator_tokens.h). Focus outlines use a visible **2px theme-surface gap** around filled primary actions plus a contrasting outer border over artwork.

| Semantic Role | Day (Reading Room) | Night (Cinema Lobby) | High Contrast | Verified Min Contrast |
|---|---|---|---|---|
| Canvas | `#F4F1E9` | `#101722` | `#000000` | — |
| Surface / Raised | `#FFFDF8` / `#E8E3DA` | `#192332` / `#263449` | `#0E1116` / `#1C2430` | — |
| Primary / Secondary Text | `#20282B` / `#566267` | `#F1F4F7` / `#B7C4D3` | `#FFFFFF` / `#E2E8F0` | **4.92:1 – 21.00:1** |
| Primary Action / Label | `#0B6B62` / `#FFFFFF` | `#70D7C7` / `#10211E` | `#FFE066` / `#000000` | **6.38:1 – 16.11:1** |
| Focus Outline | `#8A3D00` | `#FFD27A` | `#00F0FF` | **5.98:1 – 14.91:1** |

---

## Quick Start & Companion Tools

### 1. Build Curator OS v5.0 (macOS + MIPS32r2 via Zig)
Requires Homebrew `freetype`, `harfbuzz`, and `zig` (`0.13+`):
```bash
# Compile native .r565 image baker + both macOS (.dylib) and R36HD MIPS32r2 (.so) frontends
clang -O3 -Ifrogui-src tools/bake_r565.c -o build/bake_r565
./build_curator.sh both

# Rebuild on-demand CDB3 store & pre-baked .r565 variants on SD card
python3 curator_store_v3.py

# Flash MIPS32 core + 24h logging zhijack.sh cleanly to SD card (zero macOS ._ dotfiles)
COPYFILE_DISABLE=1 cp build/frogui_libretro_mips.so /Volumes/R36HD/cubegm/cores/frogui_libretro.so
COPYFILE_DISABLE=1 cp tools/zhijack_r36hd.sh /Volumes/R36HD/cubegm/zhijack.sh
dot_clean -m /Volumes/R36HD && sync
```

### 2. Launch R36HD Studio (60 FPS Live Handheld in Browser)
```bash
# Optional: pre-download all 14 offline WASM emulator cores (~99 MB)
python3 scripts/fetch_ejs_cores.py

# Launch R36HD Studio at http://127.0.0.1:8765/
python3 server.py --port 8765
```

### 3. Add New Games via ROM Scanner & Agentic Pipeline
```bash
# Identify unknown ROM (binary header + No-Intro CRC32 + Wikipedia EN/PT)
python3 rom_scanner.py "/path/to/game.zip" --web --apply --sd /Volumes/R36HD

# Apply exact-CRC32 Brazilian Portuguese patches + Brazil flag cover badges
python3 mass_translate.py --sd /Volumes/R36HD

# Rebuild CDB3 store + .r565 cache + coverage report
python3 curator_store_v3.py
```

See **[`AGENTS.md`](AGENTS.md)** for the full agentic architecture, MIPS32 ABI guardrails, editorial attribution rules, and onboarding checklist.

---

## Legal & Data Policy
- **Zero copyrighted ROMs, BIOS dumps, saves, or large binary caches** are included in this repository (enforced via `.gitignore`).
- Included `curator-data/` contains open editorial metadata, bilingual Museum essays, verified press attributions, and coverage telemetry (`v5_coverage_report.json`).
- Box art & screenshot thumbnails are sourced from the community-maintained [Libretro Thumbnails](https://github.com/libretro-thumbnails) project.
- Brazilian Portuguese fan-translation matching uses the open [PO.B.R.E. (`romhackersbr/romhackersbr-db`)](https://github.com/romhackersbr/romhackersbr-db) catalog.
