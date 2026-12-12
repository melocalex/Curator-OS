<div align="center">

<img src="docs/screenshots/00_boot_splash.png" alt="Curator OS Atomic R36HD+ Boot Splash" width="520" />

# Curator OS v5.3 & R36HD Studio

**A warm, contemporary, controller-first gaming library, animated franchise showcase & interactive museum — engineered from scratch in C99 for MIPS32r2 retro handhelds (`640×480`) with complete English & Português (Brasil) parity, plus live USB-C mirroring & remote control from macOS.**

![Version](https://img.shields.io/badge/Curator%20OS-v5.3-0b6b62?style=flat-square)
![Platform](https://img.shields.io/badge/Hardware-HiChip%20HC16xx%20MIPS32r2-6366f1?style=flat-square)
![ELF](https://img.shields.io/badge/MIPS32%20.bss-3.00%20MiB%20(Tracked%20Pools%201.75--2.87%20MiB)-246343?style=flat-square)
![Consoles](https://img.shields.io/badge/Consoles-9%20Active%20%2B%20PS1%2FArcade%20Ready-8a3d00?style=flat-square)
![Series](https://img.shields.io/badge/Discover%20Series-56%20Themes%20%2F%2016%20Animated%20Scenes-b3263e?style=flat-square)
![Validator](https://img.shields.io/badge/Harvest%20Gate-validate__harvest.py%200%20Rejections-192332?style=flat-square)

</div>

---

> **Curator OS v5.2** turns an inexpensive MIPS32r2 handheld into a tactile, fast, visually alive gaming collection and museum — combining Switch immediacy, SteamOS library craft, PSP XMB predictability, OnionOS quick-switching, and MinUI speed while keeping tracked frontend pools at **1.75–2.87 MiB** (designed ceiling `~4.3 MiB`, MIPS32 ELF `.bss = 3.00 MiB`) across **6,120 games**.

---

## What's New in Curator OS v5.3 (see full [`CHANGELOG.md`](CHANGELOG.md))

- **Direct USB-C ↔ USB-C Live Screen Mirroring, Remote Control & Shell Bridge (No USB-A Hub Needed!):**
  - Custom 7.8 KB MIPS32r2 Linux `4.4.186` kernel module ([`tools/curator_mac_usb.c`](tools/curator_mac_usb.c)) that binds directly to an Apple Silicon MacBook (`05ac:1905` `AppleUSBDeviceNCM` / `en3`–`en4`) over a plain USB-C cable while keeping `/mnt/sdcard` mounted, verified by an automated `$gp`/`$k0/$k1`/relocation ABI gate in [`build_curator.sh`](build_curator.sh).
  - Fast 16-bit RLE565 framebuffer streaming (`/tmp/curator_fb` SHM + `/dev/fb0` in-game fallback), remote controller + direct `640×480` click injection (`/tmp/curator_virt_joy` SHM), 1-click PNG screenshots, and remote shell diagnostics via the new **R36HD Real USB (Ao Vivo)** tab in R36HD Studio (`server.py` + `usb_bridge.py`).
- **On-Device USB Status UI & Real Hardware Verification:**
  - Top-bar **`USB`** / **`USB LIVE`** pill, dedicated **"Modo USB Ativo · R36HD Live"** settings modal, visible **"Modo USB MTP Ativo"** splash before `usb_mtp.sh`, and verified real-hardware R36HD MIPS32 telemetry (**`0.87–1.78 ms` avg frame time** across `49,416` frames, **`ft_min = 27–32 µs`**, **`0` PNG fallbacks**, **`69–79 MB` free RAM** during gameplay).

## What's New in Curator OS v5.2

- **Strict Data Provenance Gate ([`tools/validate_harvest.py`](tools/validate_harvest.py) — `0` Shipped Rejections):**
  - **Split Dossier Tiers (with On-Screen Licensing):** **`31` Curated Dossiers** (authored EN & PT, 4–5 sections, sources cited, badged `Curated Dossier · Sources Cited`) separated strictly from **`215` Wikipedia (`CC BY-SA`) Dossiers** (platform-verified, title-matched, complete sentences, paired with exact `pt.wikipedia.org` articles, badged **`Wikipedia (CC BY-SA)`** on screen).
  - **Checksum-Keyed Commercial-Life Years:** **`3,974 / 6,120`** years verified against official `libretro-database` (`3,552` exact ROM `CRC32` + `422` platform release rows) and constrained strictly to each console's commercial lifespan (`1983–2008` + Undated = `27` clean Timeline buckets; `81` out-of-window and `1,530` unprovenanced years cleared honestly to Undated).
  - **Honest Review Provenance:** **`0`** false direct-link reviews; **`204`** historical press scores across **`169`** games explicitly attributed as **`via Wikipedia`** in data and on screen.
  - **Crisp Lightbox & Same-Platform Galleries:** Fixed the `bake_r565.c` negative-width Lightbox clamp (`gal_f/` re-baked crisp up to `560×340`, `263.8 KB` RGB565), verified **`1,358`** same-platform Libretro galleries (**`17`** with `3+` distinct same-platform images), plus automatic scanning of **your own handheld screenshots** (`/frogui/screenshots/`, `/roms/save/screenshots/`, `/cubegm/screenshots/`) into Details › Gallery & Lightbox.
- **MIPS32r2 Performance & Hardware Hardening (from v5.0 Audit):**
  - **ELF `.bss` slashed by 96%:** `75.89 MiB` → **`3.00 MiB`** (exact-size dynamic font buffers + lazy `TreeFrogUnicode.ttf` fallback, saving `11.3 MB` SD read on every boot/return-to-menu).
  - **Zero-Div Rendering & Text Fast Paths:** `16.16` fixed-point + `1:1 memcpy` cover blitter, 2px shadow strips, 512-entry `O(1)` ellipsized-text cache, blank-glyph cache hits, LTR SheenBidi bypass, `O(1)` cached console mosaics & counts, Lightbox underlying-render skip, and device frame-time + Linux `/proc/self/status` `VmRSS`/`VmHWM` exit logging.
  - **Hardware Launch & RTC Reliability:** Writes `recent.txt` + `PLAY` log *before* atomic `frogui_launch.txt` rename (prevents `zhijack.sh` `SIGKILL` race), `standalone` contract for `usb_mode.sh` / `shutdown.sh`, clock restored *before* pruning/logging, atomic `time_save.txt`, filename-ordered 24h logger, and lightweight 1s `zhijack.sh` watch loop.
- **Console Magic, Discovery & Accessibility:**
  - **Real Resume & Play Stats:** Probes `roms/save/states`, `cubegm/states`, `cubegm/saves` + `.state.png` screenshots; `auto_relaunch` toggle in Settings; real `playtime.tsv` tracking unlocking **Sort by Playtime**, **Most Played**, **`<5 min` abandoned count**, and a **Weekly Recap (7d)** card inside Gaming Journal.
  - **Museum Passports:** Exhibitions and Console Essentials display **`Played X/Y`** with visual completion stamps.
  - **Cover Grid View, Hide Filler & Custom Shelf:** `List / Cover Grid` (`view_mode` in Settings + `SELECT` toggle in Console Browser), **Classics-First** console default (`sort_mode = 3`), **Hide Game** / **Hide Non-Classics on Console**, and a dedicated **My Shelf (`Prateleira`)** tab in Library.
  - **Session-Length Surprise Me (`Any` / `10 Min` / `Long` via `L/R`)**, **60s Idle Attract Mode (5 FPS HDMI cover + exhibition fact slideshow)**, warm procedural Rhodes lobby music, **56 handcrafted Discover Series themes (`16` animated scenes, `96` dynamic series)** with word-boundary matching, and in-OS **Offline Clock Set / 24h Log Viewer / USB Mode** utilities.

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

### 56 Handcrafted "Discover Series" Themes (`16` Animated Scenes · `96` Dynamic Series + `[R2]` Shuffle)
| Castlevania — Vampire Castle & Flying Bats | Mega Man — Cyber Skyline & Charge Shots | Super Mario — `?` Block, Coin & Warp Pipe |
| :---: | :---: | :---: |
| ![Discover Castlevania](docs/screenshots/v5_09_discover_castlevania.png) | ![Discover Mega Man](docs/screenshots/v5_09b_discover_megaman.png) | ![Discover Mario](docs/screenshots/v5_09c_discover_mario.png) |

### Full-Library 4-Mode Museum (100% of Games, Verified Timeline & 25 Exhibitions with Passports)
| Collection (`Acervo`) — All 6,120 Works | Verified Timeline (1983–2008 + Undated) | 25 Bilingual Exhibitions with Passport Stamps |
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

## Verified Measurements & Harvest Validation (`Curator OS v5.2`)

> **Honest measurement scope:** Live pool telemetry and frame timings below are measured via `curator_qa_mem_report()` on the native macOS C99 preview build (`build/frogui_real.dylib`, `640×480` RGB565) running against the full **6,120-game** SD card store (`curator_store.cdb3`). ELF section sizes are read directly from `build/frogui_libretro_mips.so` (`MIPS32r2`, `machine=8`, `flags=0x70001007`). **Physical R36HD runtime status:** `v5.2` has not yet been booted on the physical handheld; once inserted, `retro_deinit()` automatically logs real device frame timings (`ft_min/avg/max us`) and Linux `/proc/self/status` `VmRSS`/`VmHWM`.

| Metric | Legacy / v5.0 Audit Baseline | Curator OS v5.2 (Measured / Validated) | Notes |
|---|---|---|---|
| **Catalog Size Tested** | 2,424 games (hard cap `3,200`) | **6,120 games** (dynamic, no cap) | `invariant_library_minus_museum = 0` |
| **MIPS32r2 ELF `.bss`** | `75.89 MiB` (`79.58 MB` in v5.0 audit) | **`3.00 MiB`** (`3,147,520 B`) | **-96% static `.bss`** (`.text = 0.80 MiB`, `.rodata = 0.18 MiB`) |
| **Resident `CDB3` Index RAM** | `15.04 MiB` (`33.84 MiB` at 7.2k) | **`0.82 MiB`** (`861,378 B`) | Pre-sorted A–Z for `O(1)` Museum open |
| **Tracked Frontend Pools (Boot → Peak)** | `~20.95 MiB+` | **`1.75 MiB → 2.87 MiB`** (cap `~4.3 MiB`) | Excludes FreeType/HarfBuzz/libc/stack (`host_rss` `34–50 MiB` on macOS) |
| **Lightbox Resolution & Cleanup** | `160px` clamp bug (`44.8 KB`) | **`263.8 KB` crisp (`560×340` cap) → `0 B` on close** | Re-baked across all `17,229` `.r565` variants |
| **Runtime PNG Decodes During QA** | Every cover decoded live | **`0` PNG fallbacks** (`99` `.r565` hits) | `0` layout rebuilds during History scroll |
| **Curated Dossiers (`tier="curated"`)** | `7` (`fewer_than_4` bug on 7) | **`31` passed** (`0` rejected) | Authored EN & PT, 4–5 sections, sources cited |
| **Wikipedia Dossiers (`tier="wikipedia"`)** | Unvalidated / EN-pasted PT | **`215` passed** (`0` rejected) | Platform+title verified, complete sentences, real `pt.wikipedia.org`, labelled **`Wikipedia (CC BY-SA)`** |
| **Verified Commercial-Life Years** | `1,816` undated + out-of-window years | **`3,974` passed** (`0` rejected) · `2,146` Undated | `3,552` exact ROM `CRC32` `libretro-database` + `422` platform rows (`27` buckets: `1983–2008` + Undated) |
| **Reviews (`verified` vs `via Wikipedia`)** | Mixed / truncated / mislabeled | **`0` direct-link · `204` `via Wikipedia` (`169` games)** | `0` rejected; explicitly badged `via Wikipedia` on screen |
| **Galleries (Same-Platform Verified)** | `119` any / `17` with `3+` | **`1,358` any · `17` with `3+` distinct** | Plus live user SD `/screenshots/` ingestion |
| **Compiled Binary Size** | `1.2 MB` MIPS32 `.so` | **`1.3 MB`** MIPS32 `.so` · `514 KB` macOS `.dylib` | `0` compiler warnings |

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
        ZHI --> CUR["Curator OS v5.2 (frogui_libretro.so)\n1.3 MB Native C99 · 3.00 MiB .bss"]
        CUR --> CDB["/frogui/curator/curator_store.cdb3\n0.82 MiB Resident Index + On-Demand Dossiers"]
        CUR --> R565["/frogui/curator/r565/\n17,229 Pre-Baked RGB565 Variants"]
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
