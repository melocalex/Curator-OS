# AGENTS.md — Curator OS & R36HD Studio Engineering Guide

This repository is engineered to be **fully agentic**: any AI coding agent or contributor can build, verify, extend Curator OS, cross-compile for the physical R36HD MIPS32r2 handheld, run the local 60 FPS simulator, update the offline AI Co-Pilot, and onboard new games end-to-end with zero guesswork.

---

## 1. Verified Target Hardware Profile

Never assume this handheld is a Rockchip RK3326 ARM64 R36S. The verified target is an **R36HD-class HiChip HC16xx**:

| Subsystem | Verified Specification | Constraints for Agents |
|---|---|---|
| **SoC / CPU** | HiChip HC16xx (`Hichip,1600`) · Single-core **32-bit MIPS 74Kc V4.12 (`MIPS32r2`)**, hard-float FPU, legacy NaN, `589.82 BogoMIPS` | Always compile with `-target mipsel-linux-gnueabihf.2.17 -mcpu=mips32r2 -mnan=legacy -mfp32` → ELF `machine=8`, `e_flags=0x70001007`. Reject any C++ stdlib symbols (`_ZNSt3__1` / `_ZSt20__throw`). |
| **RAM** | **169 MB** visible to Linux 4.4.186 (`glibc 2.19`) | Keep Curator OS peak tracked memory `<= 4.30 MiB` (`2.44 MiB` cold / `3.57 MiB` peak); artwork LRU strictly bounded; `FBL1` and `8.38M` weights `mmap`-backed (`0 KB` heap for `FBL1`, `1.72 MiB` fixed scratch for `8.38M`). |
| **GPU / Display** | **No 3D GPU** · `640×480` 4:3 RGB565 LCD + Mini-HDMI | Matte RGB565 software rendering only; zero live blur or shaders. Validate every layout at native `640×480` with Large Text reflow. |
| **Networking** | **100% Offline** (no Wi-Fi/BT, kernel has no TCP/IP socket stack) | Every UI screen, dossier, museum wing, RetroAchievements check, and AI Co-Pilot reaction MUST run 100% offline from `/mnt/sdcard/frogui/curator/`. Live Mac tether uses raw USB-C CDC-NCM (`curator_mac_usb.ko`). |
| **Clock / RTC** | No hardware battery RTC (`zhijack.sh` fake RTC) | Always check `curator_clock_is_valid()`; Home Showcase persists monotonic `boot_seed` in `prefs.cfg` so classics rotate on every cold boot even offline. |
| **Saves & Boot** | Unencrypted U-Boot + stock `picoarch` | Preserve `roms/save/`, `cubegm/frogui_launch.txt`, and `ra_pending_awards.tsv` atomic contracts. |

---

## 2. Repository Map (Organized by Domain)

### Native C99 Frontend (`curator-os/` — Unity Build)
Compiled into `build/frogui_real.dylib` (macOS 60 FPS preview) and `build/frogui_libretro_mips.so` (R36HD MIPS32r2):
- `curator_os.c` — Main Libretro loop, input routing, settings, screensaver attract mode, QA C exports.
- `ui_home.h` — Auto-rotating 3-console Classics Showcase (8 s timer, pauses on input & Reduce Motion), dedicated `Continue Playing` shelf, 96-series registry, and eager pick-thumb preload.
- `ui_details.h` — Game Details dossier reader, galleries, verified opinions, per-game core/filter overrides.
- `ui_museum.h` — 4-mode Full-Library Museum (`Archive`, `Timeline`, `Series`, `Exhibitions`).
- `ui_hub.h` — `Creators (48)`, `Studios (48)`, `Voz do Sofá`, and `Brazilian Gaming Memory` wings.
- `ui_discovery.h` & `ui_session.h` — Discovery Vault / Hidden Gems Radar and 5-stage *Forgotten Masterpiece* guided session.
- `ai_studio.h` — 4-tab Offline AI Studio (`Mood & Style`, `Cartridge Mashup`, `Console Swap`, async `pthread` `Co-Pilot` tab) + Home AI Next-Game card.
- `ra.h` & `ui_ra_panel.h` — Offline RetroAchievements `ra_index.bin` reader, achievements-aware core selector, and per-game Casual trophy panel.
- `progression.h` — Museum Passport, Curator Ranks, milestones, and collector theme unlocks.
- `curator_cdb3.h`, `curator_model.h`, `curator_res.h`, `curator_layout.h`, `curator_tokens.h`, `curator_typo.h`, `curator_draw.h`, `curator_audio.h`, `curator_log.h`, `curator_utils_ui.h`, `curator_series.h`, `curator_search.h`, `curator_emu.h`, `curator_hw_power.h`, `curator_i18n.h`, `curator_ipc.h`.

### On-Device Offline AI Co-Pilot & Proxy Runtime (`tools/`)
- **Two-Tier Hybrid Co-Pilot (`tools/curator_couch_llm.h`, `tools/esp32_ai_llm.h`):**
  - **Tier 1 (`curator_fable_pack.bin`, `FBL1`, `4.16 MB`, `0 KB` heap):** `38,400` validated Claude Fable 5.2 PT-BR & EN reactions (`70,811` sorted FNV-1a keys with runtime `%.40s` title aliasing, **`< 0.05 ms` lookup**), covering **99.90% PT-BR** and **99.79% EN** on `<START>`. Built via `tools/build_fable_pack.py`.
  - **Tier 2 (`curator_couch_llm.bin`, `4.51 MB` 4-bit PLE TinyLM):** Based on MIT-licensed `slvDev/esp32-ai` (`8.38M` params, `d_model=256, 6L, 8H, ffn=640, ple_dim=96, vocab=4096`). Retrained on `74,570` zero-encyclopedia-copy natural pairs (`tools/train_couch_llm_natural.py`, `loss=0.1123`). Runs on a non-blocking background `pthread` (`~27 s` on physical R36HD MIPS 74Kc; `153 ms` on macOS).
  - **Never** report macOS latency as R36HD hardware latency.
  - **128-Dim Vectors (`v8_vectors.bin`, `tools/build_v8_vectors.py`):** Graph + functional embeddings + 24-bit style/mood masks (`< 1.5 ms` query across 6,120 games).
- **In-Game Proxy (`tools/curator_ra_proxy.c`):** Wraps stock Libretro cores with official `rcheevos v12.5` (Casual `h=0` only) + 1 Hz `RichPresencePatch` RAM-Sense (`2,508` games) + 60 FPS RGB565 trophy & Co-Pilot speech-bubble compositor (`0.52 ms/frame`) + silent frame-600 background `<NEXT>` precomputation (`couch_next_rec.tsv`).
- **USB-C Live Mirror Kernel Module (`tools/curator_mac_usb.c`, `tools/curator_usb_bridge.c`):** Freestanding MIPS32r2 Linux 4.4 driver (`curator_mac_usb.ko`) with mandatory ELF ABI gate in `build_curator.sh`.

### R36HD Studio, Data Pipeline & Community Compliance (`cli.py`, `studio/`, `pipeline/`, `curator-data/`)
- **`cli.py`:** Unified CLI entrypoint (`serve`, `scan`, `scrape`, `patch`).
- **`studio/`:** `server.py` (local HTTP/WS server), `emulator.py` (60 FPS `frogui_real.dylib` bridge with `FROGUI_LOCK` preemption), `builder.py`, `ra_service.py`, `ra_sync.py`, `usb_bridge.py`, `systems.py`.
- **`pipeline/`:** `curator_store_v3.py` (atomic `CDB3` compiler), `rom_scanner.py`, `scraper.py`, `patcher.py`, `pobre.py`, `curator_graph.py`, `curator_pipeline.py`, `curator_sync.py`, and media/translation helpers.
- **`curator-data/`:** Open editorial metadata (`catalog.tsv`, `deep_dossiers.json`, `entities.json`, `relations.json`, `voices.json`, `verified_opinions.json`, `community_insights.json`, `hidden_gems_radar.json`, `brazil_memory_shelf.json`, `museum_exhibitions.json`, `secrets_legends.json`, `curator_journeys.json`).
- **X / Community Voices Compliance Rule:** Public GitHub JSONs (`voices.json`, `verified_opinions.json`, `community_insights.json`) MUST store only compliant derived structured insights, original editorial summaries, and real source permalinks/IDs — **never** commit bulk raw verbatim third-party social dumps or fabricated quotes.

---

## 3. Incremental Workflow: Adding New Games (Zero LLM Retraining Needed!)

Because the `8.38M` natural neural net generalizes to unseen titles automatically, adding new ROMs is **100% incremental** (only processes the delta of new games):

1. **Identify & Place ROMs (Never commit ROMs or BIOS to Git):**
   - Run `python3 pipeline/rom_scanner.py "<rom>" --web` to verify binary header, CRC32, and No-Intro name; copy into `$CURATOR_SD_ROOT/roms/<platform>/`.
2. **Scrape Box Art & Optional PT-BR Patch:**
   - `python3 cli.py scrape --root "$CURATOR_SD_ROOT" --folders <platform>`
   - Optional PT-BR copy (`mode="copy_ptbr"` via `pipeline/pobre.py`), preserving both Original and PT-BR editions.
3. **Refresh Offline RetroAchievements Index (If Applicable):**
   - `python3 tools/build_ra_index.py` (hashes new ROM payloads with `rc_hash`, updates `ra_index.bin` and offline patch cache).
4. **Enrich Verified Metadata & Recompile Packs (Seconds, Zero LLM Retrain):**
   - Add verified fields to `curator-data/custom_games.json` (strict no-fabrication rule with explicit sources).
   - Rebuild `CDB3` store (`python3 pipeline/curator_store_v3.py`), discovery packs (`python3 tools/build_v6_packs.py`), and 128-dim vectors (`python3 tools/build_v8_vectors.py`, ~2 s).
   - Optional: run `python3 tools/distill_fable_missing_starts.py --max-usd 1.0` to add instant Claude Fable 5.2 `<START>` reactions for only the missing new titles (~$0.0023/reaction) and repack `curator_fable_pack.bin` (`< 1 s`).
5. **Sync to R36HD SD (Clean AppleDouble files!):**
   ```bash
   COPYFILE_DISABLE=1 cp build/frogui_libretro_mips.so /Volumes/R36HD/cubegm/cores/frogui_libretro.so
   dot_clean -m /Volumes/R36HD && sync
   ```

---

## 4. Mandatory Build, Security & Testing Guardrails

- **Reproducible Dependencies:** Run `./scripts/bootstrap.sh` (pinned `rcheevos` + `esp32-ai` commits). Never hardcode user-specific `/Users/...` paths — always use `Path(__file__).resolve()` and `CURATOR_SD_ROOT`.
- **Dual-Target Build & Zero Warnings:**
  ```bash
  ./build_curator.sh both
  ```
  Keep `-Wunused-function -Wunused-variable` enabled in `build_curator.sh`; `curator-os/` must compile with **0 warnings**.
- **Safety Net Before & After Any C Refactor:**
  ```bash
  python3 -m pytest -q tests
  python3 tools/test_ra_integration.py
  python3 tools/test_v72_final_polish.py
  ```
  - `tests/test_golden_snapshots.py` enforces **pixel-exact `640×480` snapshots** (`tests/golden/*.png`) plus MIPS `.so` size and `.bss` ceilings.
  - `tests/test_server.py` enforces **all 3 `studio/server.py` security invariants**:
    1. All `POST` routes require `Content-Type: application/json` + same-origin `Host`/`Origin`/`Sec-Fetch-Site` (blocks CSRF & DNS rebinding with `403`).
    2. All file-serving routes (`/api/rom`, `/api/bios`, `/api/cover`, `/api/eject`, `/ws/frogui`) enforce `Path.resolve()` + `is_relative_to()` against allowed roots.
    3. `/emu-frame` escapes all injected JSON via `safe_json_for_script()` and never injects `cheevos_password`.
- **UI & Naming Invariants:**
  - User-facing AI companion name is **`Copiloto` (PT-BR) / `Co-Pilot` (EN)** — never reintroduce *"Amigo de Sofá"* or *"Couch Friend"* (keep *"Voz do Sofá"* for the Museum community quotes wing).
  - Never scatter literal hex colors; use `CuratorPalette` semantic tokens in `curator_tokens.h` (`>= 4.5:1` text contrast across Day, Night, High Contrast).
