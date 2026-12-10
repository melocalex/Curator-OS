<div align="center">

<img src="docs/screenshots/00_boot_splash.png" alt="Curator OS Atomic R36HD+ Boot Splash" width="540" />

# Curator OS & R36HD Studio

**A warm, contemporary, controller-first gaming library & interactive museum — engineered from scratch in C for MIPS32r2 retro handhelds (`640×480`) with complete English & Português (Brasil) parity.**

![Platform](https://img.shields.io/badge/Hardware-HiChip%20HC16xx%20MIPS32r2-6366f1?style=flat-square)
![Binary](https://img.shields.io/badge/MIPS32%20Core-1.0%20MB%20C-0b6b62?style=flat-square)
![Languages](https://img.shields.io/badge/i18n-English%20%26%20Português%20(Brasil)-246343?style=flat-square)
![Accessibility](https://img.shields.io/badge/Contrast-WCAG%202.2%20Verified%20Day%2FNight%2FHC-8a3d00?style=flat-square)
![Offline](https://img.shields.io/badge/Runtime-100%25%20Offline--First-192332?style=flat-square)
![Agentic](https://img.shields.io/badge/Workflow-AGENTS.md%20%2B%20ROM%20Scanner-70d7c7?style=flat-square)

</div>

---

> **Curator OS** transforms an inexpensive retro handheld from a bare ROM file manager into a tactile, calm, visually rich interactive museum of video game history — combining the immediacy of Nintendo Switch, the library craft of SteamOS, the predictability of PSP XMB, the resume focus of OnionOS, and the lightweight speed of MinUI.

---

## Visual Tour (Native `640×480` Hardware Captures)

Every screenshot below is captured **1:1 at native `640×480` RGB565** directly from the compiled C engine — zero desktop mockups.

### Home — Authored Day (Warm Ivory) & Night (Quiet Cinema Lobby)
| Day Palette (`#F4F1E9`) · English | Night Palette (`#101722`) · Português (Brasil) |
| :---: | :---: |
| ![Home Day EN](docs/screenshots/01_home_day_en.png) | ![Home Night PT-BR](docs/screenshots/02_home_night_pt.png) |

### Console Browser, Controller A–Z Picker & Honest Classics (Present vs. Missing)
| 55/45 Split + Progressive Thumbnails | Controller A–Z Letter Picker | Editorial Classics (`11/12` + Missing *EarthBound*) |
| :---: | :---: | :---: |
| ![SNES Browser](docs/screenshots/03_snes_browser_day_pt.png) | ![Letter Picker](docs/screenshots/04_snes_letter_picker_night_en.png) | ![Classics Missing](docs/screenshots/05_classics_missing_day_pt.png) |

### Immersive Game Pages (v2) — `640×224` Hero Art, Source Sans 3 & Full-Screen Story Reader
| Before (v1 Catalog Card) | After (v2 Night PT-BR · `640×224` Hero) | After (v2 Day EN · `640×224` Hero) |
| :---: | :---: | :---: |
| ![Before v1](docs/screenshots/06b_details_overview_reception_pt.png) | ![After v2 Night](docs/screenshots/v2_01_ct_hero_night_pt.png) | ![After v2 Day](docs/screenshots/v2_02_ct_hero_day_en.png) |

| Full-Screen Story Reader (Collapsed Header) | Series & "If You Play X, You'll Like Y" (`CDB1`) | Pocket Move Lists, Fatalities & Secret Codes |
| :---: | :---: | :---: |
| ![Story Reader](docs/screenshots/v2_03_ct_story_reader_pt.png) | ![Series & Recs](docs/screenshots/v2_05_sf2_related_pt.png) | ![Moves & Codes](docs/screenshots/v2_06_sf2_moves_pt.png) |

| Intentional Portrait Fallback (No Stretched Cover) | Long 2-Line Title + No-Art Fallback | High Contrast + Large Text Reflow |
| :---: | :---: | :---: |
| ![Portrait Fallback](docs/screenshots/v2_07_portrait_fallback_day_en.png) | ![Long Title](docs/screenshots/v2_08_long_title_night_pt.png) | ![HC Large](docs/screenshots/v2_11_details_large_hc.png) |

### Refined Home, Console Browser, Museum (`Brasil`), "Surprise Me" & Quick Game Switcher
| Home: "Because You Played" (3-Card Shelf) | SNES Browser (Reduced Border Noise) | "Surprise Me" Classic Shuffle (Atomic Purple) | OnionOS-Style Quick Switcher (`L2`) |
| :---: | :---: | :---: | :---: |
| ![Home v2](docs/screenshots/v2_12_home_refined_night_pt.png) | ![SNES v2](docs/screenshots/v2_13_snes_browser_refined_day_pt.png) | ![Surprise Me](docs/screenshots/v2_15_surprise_me.png) | ![Quick Switcher](docs/screenshots/v2_16_quick_switcher.png) |

### Interactive Gaming Museum (Featuring Brazilian Gaming History)
| Museum Exhibits (`Brasil · 1989–Atual`) | Tec Toy & Sega in Brazil + Playable Linked Games | Honest English Archival Fallback in PT-BR |
| :---: | :---: | :---: |
| ![Museum Brasil](docs/screenshots/v2_14_museum_brasil_pt.png) | ![Museum Brazil](docs/screenshots/07_museum_brazil_day_pt.png) | ![Museum Fallback](docs/screenshots/08_museum_en_fallback_pt.png) |

### Forgiving Search, Settings, Accessibility Reflow & Storage Recovery
| Forgiving Accent/Alias Search (`1.35 ms`) | Settings & Offline Auto Schedule | High Contrast + Large Text Reflow | Disconnected Storage Recovery |
| :---: | :---: | :---: | :---: |
| ![Search](docs/screenshots/09_search_forgiving_night_pt.png) | ![Settings](docs/screenshots/10_settings_night_en.png) | ![A11y Reflow](docs/screenshots/11_a11y_large_text_hc.png) | ![Storage Error](docs/screenshots/12_error_storage_disconnected.png) |

---

## Target Hardware & Device Tree Teardown

Reverse-engineered directly from the device's unencrypted 271-node Flattened Device Tree (`dtb.bin`):

| Component | Verified Hardware Specification | Notes |
|---|---|---|
| **SoC** | **HiChip HC16xx (`Hichip,1600`)** | Multimedia TV/projector SoC (not a Rockchip RK3326) |
| **Main CPU** | Single-core **32-bit MIPS 74Kc (`MIPS32r2`)**, hard-float FPU, legacy NaN | PLL clocks `900 MHz` / `1188 MHz` · ELF `machine=8`, `flags=0x70001007` |
| **Co-Processor** | **HiChip AVP RTOS** (`avp.uImage`) via `amprpc` | Offloads display engine, Mini-HDMI TX, I2S audio, and video decode |
| **RAM** | **256 MB DDR total** (`175.6 MB` stock Linux → **`207.6 MB`** with `+32 MB` `mmz0` DTB reclaim) | Reclaims 32 MB from the unused 50.4 MB 1080p MP4 hardware decoder pool (`mmz0`) with instant `dtb.bin.orig` rollback |
| **Graphics** | **No 3D GPU** · Hardware 2D blitter (`hc16xx-ge`) | Ideal for SNES, Mega Drive, GBA, GB/GBC, Master System, Game Gear, 2D/early-3D PS1 (`pcsx4all`), and native MIPS32 ports |
| **Display & Video** | **640×480 4:3 IPS LCD** (PWM backlight) + **Mini-HDMI TX** | Full-speed TV output driven by AVP |
| **USB / OTG** | **2× MUSB controllers** (`dr_mode = "host"` by default) | Supports external USB controllers via OTG adapter + MTP transfer mode via `libcomposite.ko` |
| **Wireless / RTC** | No Wi-Fi/BT · Software fake-RTC (`zhijack.sh`) | Entire OS, search, classics, and Museum work **100% offline** |

### Hardware Compatibility Matrix

| Device / Platform | CPU / Architecture | Status | Details |
|---|---|---|---|
| **R36HD** (HiChip HC16xx) | `MIPS32r2` 74Kc · 256 MB DDR · `640×480` | **Native (Plug-and-Play)** | Verified drop-in `frogui_libretro.so`, `L2`/`R2` unlock, Mini-HDMI TX, and `+32 MB` `dtb.bin` RAM mod (`175.6 → 207.6 MB`). |
| **GB350 / R36S HiChip Clones** (`cubegm` firmware) | `MIPS32r2` · `glibc 2.19` · `640×480` | **Drop-in Binary** | Works on any board whose SD card uses `/cubegm/cores/frogui_libretro.so` and `/frogui/`. **Warning:** Only apply the `dtb.bin` RAM mod on identical 256 MB `Hichip,1600` Device Trees. |
| **macOS** (Apple Silicon & Intel) | `arm64` / `x86_64` | **Native Studio + 60 FPS Core** | Runs `./build_curator.sh mac` (`312 KB` `.dylib`) live inside **R36HD Studio** alongside all 56 offline EmulatorJS WASM cores. |
| **Linux / Windows** (Desktop) | `x86_64` / `arm64` | **Companion Tools** | `rom_scanner.py`, `curator_sync.py`, `mass_translate.py`, and the browser Studio run on Python 3 + any modern browser. |
| **Genuine Rockchip RK3326 R36S** (ArkOS / AmberELEC / Rocknix) | ARM `aarch64` | **Not Drop-in (Portable)** | Different CPU & OS (`aarch64` EmulationStation, not MIPS `cubegm`). Do **not** flash the MIPS `.so` or `dtb.bin`. Since `curator-os/` is pure C99 + Libretro API, it can be cross-compiled for `aarch64`/`armhf` with a thin RetroArch/SDL launcher. |
| **Anbernic RG35XX / Miyoo Mini+ / TrimUI / Steam Deck** | ARM / `x86_64` | **Not Drop-in (Portable)** | Same pure-C99 Libretro portability path; not compatible with the stock MIPS binary. |

> **How to check if your handheld is HiChip HC16xx in 5 seconds:** Plug your stock SD card into a computer. If the root folder contains `/cubegm/` and `/frogui/` (or `dtb.bin` + `avp.uImage`), you have a **HiChip HC16xx MIPS32r2** unit and Curator OS runs natively! If you see `BOOT` / `EASYROMS` with `rk3326-*.dtb`, you have a Rockchip ARM64 unit.

### Measured Performance Budgets (v2 — Mac Preview & MIPS32r2 ABI Verified)
> **Note:** Frame timings below were measured on the macOS native C preview build (`frogui_real.dylib`, `640×480` RGB565 software renderer); the stripped `1.1 MB` MIPS32r2 binary (`frogui_libretro_mips.so`) is ABI-verified (`machine=8`, `flags=0x70001007`) and flashed to SD.
- **Cold init + 2,647 games + `curator_extra.cdb` (`384 KB`) + Source Sans 3 dual weights:** **`421.2 ms`**
- **640×224 Hero Art + Scrim + Source Sans 3 Details frame time:** **`1.81 ms / frame`**
- **Forgiving local search** (accents + aliases across 2,647 games): **`1.35 ms` avg**
- **Dedicated single-slot Hero Art budget:** **`280.0 KB` exact** (isolated from the 24-slot 256px cover LRU cache `~660 KB`)
- **Zero-dependency binary relational index (`curator_extra.cdb`):** **`384.3 KB`** compiled from `curator.sqlite3` (`10,162` Series & "If You Like" edges, `67` pocket move lists/cheats, `118` RetroAchievements/Curator Medals, `24` dated milestones, unlimited-length stories — zero SQLite runtime overhead on MIPS!)
- **Compiled binary footprint:** `1.1 MB` stripped MIPS32r2 `.so` · `346 KB` macOS `.dylib`

---

## System Architecture

```mermaid
flowchart TB
    subgraph HW["R36HD Handheld (MIPS32r2 · 640x480 · Offline SD)"]
        BOOT["U-Boot + Linux 4.4.186\n+ dtb.bin (+32 MB RAM)"] --> ZHI["zhijack.sh\n(Fast Launch Loop)"]
        ZHI --> CUR["Curator OS (frogui_libretro.so)\n1.0 MB Native C Frontend"]
        CUR --> DB["/frogui/curator/\ncatalog.tsv · collections.tsv · museum.tsv"]
        CUR --> LAUNCH["frogui_launch.txt\n→ picoarch / Libretro Cores"]
    end

    subgraph MAC["R36HD Studio (macOS Companion & Live Emulator)"]
        SRV["server.py + emulator.py\n(60 FPS WebSocket + Local /ejs-data/ WASM Cores)"]
        SCAN["rom_scanner.py\n(Binary Header Sniffer + No-Intro CRC32 + Wikipedia)"]
        PTBR["pobre.py + patcher.py + mass_translate.py\n(BPS/IPS + ZIP/RAR/7z + Brazil Flag Badge)"]
        SYNC["curator_sync.py\n(Offline Bilingual Database Builder)"]
        ZIG["build_curator.sh\n(clang macOS + zig cc MIPS32r2)"]
    end

    SCAN --> SYNC
    PTBR --> SYNC
    SYNC --> DB
    ZIG --> CUR
```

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

## Core Tools Included

### 1. ROM Scanner (`rom_scanner.py`)
Drop in any unknown or Chinese-mangled cartridge ROM — **ROM Scanner** inspects its real binary header (`SNES LoROM/HiROM`, `GBA`, `Mega Drive SEGA`, `GB/GBC`, `Master System TMR SEGA`), hashes CRC32/SHA1 against No-Intro DATs, finds exact Brazilian Portuguese translations in PO.B.R.E., fetches verified Wikipedia EN/PT historical context, and maps it straight into Curator OS:

```bash
# Inspect an unknown ROM + pull verified Wikipedia EN/PT summary
python3 rom_scanner.py "/path/to/mystery_rom.zip" --web

# Full automated onboarding: identify → copy/rename → scrape box art → patch PT-BR → rebuild catalog
python3 rom_scanner.py "/path/to/mystery_rom.zip" --web --apply --sd /Volumes/R36HD
```

### 2. R36HD Studio — Live 60 FPS Virtual Handheld & App Lab (`server.py`)
Run the **exact compiled C Curator OS** on your Mac at 60 FPS reading/writing live to your SD card, play ROMs with **100% offline pre-downloaded WASM cores**, scrape covers, 1-click patch PT-BR translations, and live-code/cross-compile native C apps (`sdk/r36hd_app.h`):

```bash
# 1. Pre-download all 14 console WASM cores (~99 MB) for 100% offline play
python3 scripts/fetch_ejs_cores.py

# 2. Launch R36HD Studio at http://127.0.0.1:8765/
python3 server.py --port 8765
```

### 3. Build Curator OS From Source (macOS + MIPS32r2 via Zig)
Requires Homebrew `freetype`, `harfbuzz`, and `zig` (`0.13+`):

```bash
# Build both macOS preview (.dylib) and R36HD MIPS32r2 (.so)
./build_curator.sh both

# Deploy cleanly to SD card (without macOS ._ dotfiles)
COPYFILE_DISABLE=1 cp build/frogui_libretro_mips.so /Volumes/R36HD/cubegm/cores/frogui_libretro.so
dot_clean -m /Volumes/R36HD && sync
```

---

## Agentic Development (`AGENTS.md`)

This repository ships with a comprehensive **[`AGENTS.md`](AGENTS.md)** documenting:
- Exact MIPS32r2 ABI flags, hardware limits, and rollback safety rules
- Complete module architecture and WCAG/i18n/no-fabrication editorial rules
- The exact **7-step Agentic New-Game Onboarding Pipeline** so any AI agent can analyze, rename, scrape, translate, enrich, and verify new games cleanly.

---

## Legal & Data Policy
- **Zero copyrighted ROMs or BIOS files** are included in this repository (enforced via `.gitignore`).
- Included `curator-data/` contains open editorial metadata, bilingual Museum essays, and collection definitions.
- Included `covers/` contains resized box art thumbnails sourced from the community-maintained [Libretro Thumbnails](https://github.com/libretro-thumbnails) project for offline convenience.
- Brazilian Portuguese fan-translation matching uses the open [PO.B.R.E. (`romhackersbr/romhackersbr-db`)](https://github.com/romhackersbr/romhackersbr-db) catalog.
