# Curator OS — RetroAchievements Integration: Phase 0 Audit & Architecture Decision Record (ADR)

**Date:** 2026-12-13  
**Repository:** `melocalex/Curator-OS`  
**Audited Baseline:** `v7.2.0` (`c35b06b`) + `v7.2.1` editorial/clipping fixes

---

## 1. Phase 0 — Source-Code, Hardware & Runtime Audit (Measured Facts Only)

### 1.1 Launch Pipeline & Process Model
- **Frontend Process:** Curator OS (`curator-os/curator_os.c`, compiled to `build/frogui_libretro_mips.so` on R36HD and `build/frogui_real.dylib` on macOS Studio) runs **as a Libretro core** hosted by `picoarch` on R36HD or `RealFrogUISession` (`emulator.py`) on macOS.
- **Launch Handoff (`attempt_launch_game()` in `curator-os/curator_os.c:673`):**
  1. Resolves active ROM via `gm_active_rom_path(gi, d)` (language-aware Original vs PT-BR ROM selection; per-game overrides in `game_overrides.tsv`).
  2. Resolves Libretro `.so` core via `emu_resolve_core_so(gi)` (`curator-os/curator_emu.h:188`), checking `/mnt/sdcard/cubegm/cores/<core>.so`.
  3. Syncs filter, sharpness, aspect, fast-forward, rewind, autosave, and skin via `emu_sync_before_launch()` (`curator-os/curator_emu.h:446`) to `/mnt/sdcard/picoarch/<sys>/picoarch.cfg` and `<RomStem>.cfg`.
  4. Writes `/mnt/sdcard/cubegm/frogui_launch.txt` (`<core_path>\n<rom_path>\n`) and calls `RETRO_ENVIRONMENT_SHUTDOWN`.
  5. On R36HD, `tools/zhijack_r36hd.sh` (`exec`'d from `/tmp/treefrog-zhijack.sh` in RAM) spawns a **separate `picoarch` process** for the game core, records playtime in `/mnt/sdcard/frogui/curator/playtime.tsv`, and relaunches Curator OS on exit.
  6. On macOS R36HD Studio, `RealFrogUISession.read_launch_request()` (`emulator.py:196`) intercepts `frogui_launch.txt` and launches gameplay in R36HD Studio (`server.py`).

### 1.2 Saves, Hotkeys & Emulator Features (`curator-os/curator_emu.h`)
- **SRAM / Battery Saves:** `/mnt/sdcard/picoarch/<sys>/<RomStem>.sav` (plus legacy `roms/save/`).
- **Save States:** `.st9` (auto-save slot 99) and `.st0..st8` (manual slots) in `/mnt/sdcard/picoarch/<sys>/`. Binary save states are **not portable across different Libretro cores**.
- **Per-Game Settings:** `/mnt/sdcard/frogui/curator/game_overrides.tsv` (`id`, `core_so`, `scale_filter`, `aspect_mode`) and `/mnt/sdcard/picoarch/<sys>/<RomStem>.cfg`.
- **Rewind / Fast-Forward / Auto-Resume:** Controlled via `picoarch.cfg` (`ff_enabled`, `rewind_enabled`) and `/mnt/sdcard/frogui/settings.txt` (`autosave_autoload`, `auto_resume`).

### 1.3 Target Hardware & Networking Reality (Verified on `stock-system/rootfs` & `sd-stage-os`)
| Dimension | Verified R36HD Hardware (`HiChip HC16xx`) | Verified macOS Host (`R36HD Studio`) |
|---|---|---|
| **CPU / ABI** | Single-core 32-bit MIPS 74Kc (`MIPS32r2`), ~900 MHz, `glibc 2.19`, Linux `4.4.186` | Apple Silicon `arm64`, macOS |
| **RAM** | `256 MB` DDR (`175.6–207.6 MB` Linux) | Abundant host RAM |
| **GPU** | None (2D blitter `hc16xx-ge` only) | Full host GPU |
| **Wi-Fi / BT** | **None (absent in hardware & DTB)** | Native host internet |
| **USB Net Drivers** | **None** (`usbnet`, `rndis`, `cdc_ether`, `g_ether`, `cfg80211` all absent in `modules.builtin` & `/lib/modules/4.4.186-release/`) | Native TCP/IP + HTTPS |
| **TLS / HTTP Libs** | **None** (`libssl`, `libcurl`, CA bundle all absent from stock rootfs) | Native `libcurl` / TLS / Python `ssl` |
| **`picoarch` Binary** | `456 KB` MIPS ELF — **zero `rcheevos`, zero HTTP/TLS, zero networking** (`strings` verified) | Native `clang` + official `rcheevos` (`rc_client` + `rc_hash`) |

### 1.4 Installed Cores Inventory (Verified on Disk)
- **R36HD SD (`sd-stage-os/cubegm/cores/`):** `fceumm_libretro.so`, `nestopia_libretro.so`, `quicknes_libretro.so`, `snes9x-Z_libretro.so`, `snes9x2010_libretro.so`, `snes9x2005_plus_libretro.so`, `gambatte_libretro.so`, `gearboy_libretro.so`, `mgba_libretro.so`, `gpsp_libretro.so`, `vba_next_libretro.so`, `genesis_plus_gx_libretro.so`, `picodrive_libretro.so`, `gearsystem_libretro.so`, `race_libretro.so`. *(Note: `mednafen_ngp_libretro.so` / Beetle NeoPop is NOT present in the R36HD MIPS core set.)*
- **macOS Companion (`cache/screenshot_harvester/cores_macos/`):** Currently has `gambatte`, `gearsystem`, `genesis_plus_gx`, `gpsp`, `snes9x2005_plus`; official macOS `arm64` RA-compatible builds (`fceumm`, `snes9x`, `mgba`, `picodrive`, `mednafen_ngp`) are available directly from official Libretro buildbot.

---

## 2. Phase 1 — Strategy Comparison & Architecture Decision

| Strategy | Official RA Unlocks on R36HD Standalone | Official RA Unlocks on Mac Studio Companion | Memory / Performance Risk | Maintenance & Save Safety | Verdict |
|---|---|---|---|---|---|
| **Option A: RetroArch on R36HD** | **Impossible** without hardware Wi-Fi/USB-net + TLS + Linux 4.4 port | N/A (would require external RetroArch.app install) | **High** (no 3D GPU, tight `175 MB` RAM, breaks `hc16xx-ge`/`amprpc` & `picoarch` hotkeys/saves) | **High** (divergent configs & save namespaces) | **Rejected** |
| **Option B: Custom `rcheevos` in R36HD `picoarch` only** | **Blocked on standalone R36HD** due to zero Wi-Fi/USB-net drivers & zero TLS in stock Linux 4.4 rootfs | None | Medium | Medium (also cannot submit Hardcore without RA approval) | **Insufficient alone** |
| **Option C: Hybrid Architecture (Selected)** | Honest offline metadata (`ra_index.bin` CSP1 pack) + exact ROM/core diagnostics; zero broken offline promises | **Real official `rcheevos` (`rc_client` + `rc_hash`) C99 Libretro Runner** inside R36HD Studio with RA-compatible macOS `arm64` cores & live Casual unlocks | **Zero regression on R36HD** (`ra_index.bin` `< 200 KiB` RAM; existing `picoarch` untouched when RA off) | **High** (isolated save-state namespaces, SRAM backup before sharing, MIT `rcheevos` official library) | **SELECTED** |

### Architecture Decision (Option C — Hybrid Backend)
1. **Official `rcheevos` Hashing (`rc_hash`)** compiled natively into `build/librcheevos_hash.dylib` from upstream `RetroAchievements/rcheevos` (MIT license) to hash **every installed ROM** (extracting ROM payloads from `.zip`, distinguishing Original vs PT-BR translations, and detecting GB vs GBC via header byte `0x143`).
2. **Official `rcheevos` Client Runtime (`rc_client`)** compiled natively into `build/libcurator_ra_runner.dylib` and hosted inside R36HD Studio (`emulator.py` / `server.py`) driving **official RA-compatible macOS `arm64` Libretro cores** (`fceumm`, `snes9x`, `gambatte`, `mgba`, `genesis_plus_gx`, `picodrive`, `mednafen_ngp`) with full `RETRO_MEMORY_SYSTEM_RAM` + `RETRO_ENVIRONMENT_SET_MEMORY_MAPS` exposure, **Casual mode strictly enforced** (`rc_client_set_hardcore_enabled(0)` — honest client UA, zero RetroArch impersonation), live in-game achievement unlock/progress toasts, and isolated save-state namespaces.
3. **Offline Binary Pack (`ra_index.bin`, `CSP1 kind=7`)** consumed natively by Curator OS (`curator-os/curator_v7_ra.h`) on **both macOS and R36HD MIPS32r2**:
   - Exposes exact per-variant ROM hash compatibility (Original vs PT-BR), official RA game ID, achievement count, points, distinct player count, recommended RA-compatible core, and synced user progress.
   - Implements the **Achievements-Aware Core Selector** (never silently swaps ROMs or slow cores; explicitly prompts when PT-BR hash is unsupported or when switching e.g. `gpSP -> mGBA`).
   - Preserves 100% offline functionality on standalone R36HD, clearly distinguishing **Cached RA Info** vs **Official Unlocks Available (Connected Studio Session)** and keeping Curator Museum Milestones strictly separate from official RetroAchievements points.

---

## 3. Section 4 — `RAOfflineProxy` Upstream Investigation (All 12 Required Questions)

Audited directly from [`misantronic/RAOfflineProxy`](https://github.com/misantronic/RAOfflineProxy) (`v3.3.0-alpha1`, `docs/introduction.md`, `docs/caching-games.md`, `docs/pending-awards.md`, `linux/README.md`, `LICENSE`):

| # | Question | Verified Upstream Answer |
|---|---|---|
| 1 | **Entirely offline launches after preparation?** | **Yes (Casual only)** — once a game's `/dorequest.php` responses (`gameid`, `patch`, unlock list) are cached online or via ROM scan, the proxy serves them offline to the emulator. |
| 2 | **Which emulator frontends communicate with it?** | Emulators with a configurable custom RetroAchievements host (`cheevos_custom_host`), notably RetroArch, Dolphin, PPSSPP, DuckStation, PCSX2, Flycast, and selected Android emulators. |
| 3 | **Works with Libretro-based runtimes?** | **Only via RetroArch** (which embeds `rcheevos` and supports `cheevos_custom_host`). Stock R36HD `picoarch` (`456 KB`) has **no `rcheevos` and no `cheevos_custom_host`**. |
| 4 | **Can it operate on Linux 4.4 / MIPS32r2 (R36HD)?** | **No, not as-is.** Its Linux implementation (`linux/raofflineproxy`) is **Python-based (alpha)** and targets CFWs with RetroArch + Python + Wi-Fi (`KNULLI`, `Onion`, `muOS`, `ROCKNIX`, `spruce`, `Allium`). R36HD stock Linux `4.4.186` has **no Python, no RetroArch, no Wi-Fi/USB-net, and no `libssl`**. |
| 5 | **Can its caching workflow be prepared by a macOS companion?** | Conceptually yes — a macOS companion can download official `patch` definitions & badges (rate-limited, honoring RA API limits) into a checksummed SD cache (`/mnt/sdcard/frogui/curator/ra_cache/`). |
| 6 | **How are achievement definitions stored?** | Local SQLite/file cache storing cached `/dorequest.php` (`patch`, `gameid`) payloads, badge images, and Casual unlock lists. |
| 7 | **How are offline Casual unlocks recorded?** | Intercepted Casual (`h=0`) `awardachievement` requests are persisted into a durable local pending-awards queue (`game_id`, `achievement_id`, `queued_timestamp`, hash/status). |
| 8 | **How does the synchronization protocol work?** | When back online, queued Casual `awardachievement` (`h=0`) requests are replayed in FIFO order against `retroachievements.org/dorequest.php` using the user's authenticated token (`t`), passing the elapsed seconds as `o` (clamped to `<= 1,209,600s` / 14 days) and recomputing validation hash `v` cleanly via official `rcheevos` rules. |
| 9 | **What server-side restrictions apply?** | Hardcore (`h=1`) is **strictly disallowed**; backdating window `o` is capped at **14 days** (`1,209,600s`); rate limits apply (`1 req/s`, `60 req/min`, honor HTTP `429 Retry-After`); smart caching paces to <=100 new games per 30 min. |
| 10 | **Which components are officially authorized?** | Upstream `RAOfflineProxy` documents that its **Casual-only** local proxy technique was approved by RetroAchievements.org staff; official C evaluation & hashing live in MIT-licensed **`RetroAchievements/rcheevos`** (`rc_client` + `rc_hash`). |
| 11 | **Can Curator integrate without impersonating another emulator?** | **Yes.** Curator OS uses its own honest User-Agent (`CuratorOS-Studio/7.3`) with `rcheevos` in **Casual mode only** (`rc_client_set_hardcore_enabled(0)`), never claiming to be RetroArch or requesting Hardcore without official approval. |
| 12 | **Is the source license compatible with Curator?** | **`RAOfflineProxy` is `GPL-3.0`** (copyleft — cannot be statically linked into non-GPL binaries without relicensing). **`RetroAchievements/rcheevos` is `MIT`** (100% compatible with Curator OS C99 + Python companion!). Therefore Curator OS uses official MIT `rcheevos` directly rather than linking GPL-3.0 code from `RAOfflineProxy`. |

### Resulting Offline-First Architecture Boundary (Honest & Compliant)
- **Catalog & ROM Hash Preparation (Mac Companion + Offline SD `ra_index.bin`):** 100% official `rcheevos` `rc_hash` across all 6,120 games; exact Original vs PT-BR ROM hash separation; checksummed offline cache (`ra_cache/`) for definitions & badges.
- **Live Authenticated Casual Unlocks (Mac R36HD Studio Companion):** Official `rcheevos` `rc_client` + native macOS `arm64` RA-compatible Libretro cores (`fceumm`, `snes9x`, `gambatte`, `mgba`, `genesis_plus_gx`, `picodrive`, `mednafen_ngp`) running at 60 FPS with real memory evaluation and live official Casual unlocks.
- **Standalone Offline R36HD Handheld:** Loads compact `ra_index.bin` (`CSP1 kind=7`) completely offline, displays exact ROM/core compatibility and synced account progress, and **honestly discloses** that stock `picoarch` (`456 KB`) does not evaluate `rcheevos` offline yet — zero fabricated offline unlocks, zero false sync promises! (Adding native `rcheevos` into a custom MIPS32r2 `picoarch` fork is documented cleanly as a follow-up firmware milestone once a MIPS32r2 `picoarch` source tree is integrated.)

