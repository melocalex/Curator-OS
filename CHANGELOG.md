# Changelog

All notable changes to **Curator OS** and **R36HD Studio** are documented here. All performance numbers distinguish real HiChip HC16xx MIPS32r2 R36HD hardware telemetry from macOS Studio preview measurements.

## [v5.3] — 2026-12-12

### Direct USB-C Live Screen Mirror, Remote Control & Hardware Bring-Up
- **Custom MIPS32r2 Kernel Module ([`tools/curator_mac_usb.c`](tools/curator_mac_usb.c) → `curator_mac_usb.ko`):**
  - Lightweight 7.8 KB Linux `4.4.186-release` (`preempt MIPS32_R2 32BIT`, `CONFIG_MODVERSIONS=n`) USB host driver with every struct size/offset verified directly against the stock R36HD `vmlinux.uImage` and `usb_f_mtp.ko`.
  - Binds directly to an Apple Silicon MacBook in USB-C Device Mode (`05ac:1905` `AppleUSBDeviceNCM`, `en3`/`en4`) over a plain **USB-C ↔ USB-C cable** — no USB-A hub or adapter required, while keeping `/mnt/sdcard` safely mounted.
  - Exposes `/dev/mac_usb` using Linux MIPS32 `$a2` (`$6`) `__copy_user` ABI and includes an automated build gate in [`build_curator.sh`](build_curator.sh) rejecting any `$gp` (`$28`, `current_thread_info`), `$k0/$k1`, or external `R_MIPS_26` instruction.
- **480 Mbps CDC-NCM Ethernet + Chunked UDP Live Bridge ([`tools/curator_usb_bridge.c`](tools/curator_usb_bridge.c), [`tools/usb_live_bridge.sh`](tools/usb_live_bridge.sh), [`usb_bridge.py`](usb_bridge.py)):**
  - Implements CDC-NCM 1.0 (`NCMH`/`NCM0`, 60-byte minimum Ethernet padding, up to 9 frames packed per 16 KiB NTB), ARP, ICMP echo, and chunked UDP (`COS1`/`COSU` on port `7777` with `169.254.255.255` link-local broadcast support for macOS `IP_BOUND_IF`).
  - Streams `640×480` RGB565 Curator OS frames from `/tmp/curator_fb` SHM (`curator_ipc.h`) with fast 16-bit RLE compression (~40–90 KiB/frame, unchanged-frame skip) and `/dev/fb0` fallback during gameplay.
  - Injects virtual controller buttons and `640×480` screen clicks via `/tmp/curator_virt_joy` SHM (with automatic deadman release timeout; OR'd into `frogui-src/input.c` alongside physical `/tmp/joy_key` SHM), plus live `CMD_EXEC` shell diagnostics.
- **R36HD Studio Live Hardware Viewer ([`server.py`](server.py), [`static/index.html`](static/index.html)):**
  - New **R36HD Real USB (Ao Vivo)** tab in R36HD Studio (`http://127.0.0.1:8765/`) with live `640×480` RLE565 canvas mirroring, direct click-on-screen control, handheld & keyboard remote controls, 1-click pixel-perfect PNG screenshot capture (`/api/device/screenshot.png`), and live remote shell terminal (`/api/device/exec`).
- **On-Device USB Status UI & Safe MTP Launch ([`curator-os/curator_os.c`](curator-os/curator_os.c), [`tools/zhijack_r36hd.sh`](tools/zhijack_r36hd.sh)):**
  - Added subtle top-bar **`USB`** / **`USB LIVE`** status pill and full **"Modo USB Ativo · R36HD Live"** status modal in *Settings › USB Live Mode (Mac)* with live connection readout and toggle (`X` / `A`).
  - Added visible **"Modo USB MTP Ativo"** LCD splash before handing off to `usb_mtp.sh` (with synchronous live-bridge teardown to prevent gadget conflicts) and replaced Mass Storage boot-loop rescue (which triggered `icube` watchdog reboots) with safe live-bridge rescue.
- **Real Physical R36HD Hardware Verification (Stock `169 MB` RAM, `dtb.bin` restored):**
  - Resolved MIPS32 `dlopen` blocker (`_ZNSt3__15mutex4lockEv`) by compiling `harfbuzz.o` with `-DHB_NO_MT` + post-link symbol gate in [`build_curator.sh`](build_curator.sh).
  - Measured on physical R36HD across `49,416` frames: **`ft_min = 27–32 µs`**, **`ft_avg = 0.87–1.78 ms`** (solid 60 FPS), `VmRSS = 8.6–22.3 MiB`, `0` PNG fallbacks, `69–79 MB` free RAM during SNES/32X/GBA gameplay.
  - Fixed `record_playtime()` in [`tools/zhijack_r36hd.sh`](tools/zhijack_r36hd.sh) so the very first played game atomically creates `playtime.tsv`.

## [v5.2] — 2026-12-11

### Crisp Cover Scaling & Strict Data Provenance Gate
- **Packed-RGB565 Bilinear + 4-Tap Supersampled Cover Blitter (`curator-os/curator_model.h`) & Bayer-Dithered Baker (`tools/bake_r565.c`):**
  - Replaced nearest-neighbor cover scaling with exact `8.8` bilinear interpolation on upscaling and 4-tap area supersampling on downscaling, eliminating blocky text and aliased logos on `640×480` covers and idle attract mode.
- **Strict Harvest Validation (`tools/validate_harvest.py --strict`, `0` shipped rejections):**
  - Split dossiers cleanly into `31` authored Curated Dossiers (`Curated Dossier · Sources Cited`) and `215` verified `Wikipedia (CC BY-SA)` dossiers (EN + PT-BR, platform & title matched, complete sentences).
  - Verified `3,974 / 6,120` release years via ROM `CRC32` (`libretro-database`) and platform release rows strictly inside each console's commercial life (`1983–2008` + Undated).
  - Attributed `204` historical press scores across `169` games explicitly as `via Wikipedia` and verified `1,358` same-platform galleries (`17` with `3+` distinct images) + automatic personal SD screenshot scanning.
- **Console Magic Features:**
  - Real Resume from `roms/save/states` + `.state.png` preview + optional `auto_relaunch` boot-to-last-game, real playtime tracking (`playtime.tsv` + Gaming Journal & 7-day recap), Museum Passports (`Played X/Y` stamps), 5 FPS Idle Attract Mode, Cover Grid View (`view_mode`), Hide Game / Hide Non-Classics / My Shelf, Session-Length Surprise Me (`Any`/`10 Min`/`Long`), Classics-First console sort, and 0 FPS idle dirty-redraw.

## [v5.0] — 2026-12-10

### CDB3 On-Demand Engine & Full-Library 4-Mode Museum
- Replaced static RAM-heavy catalog arrays with indexed `curator_store.cdb3` (~`0.8 MiB` resident index for `6,120+` games, `0.50 MiB` byte-budgeted LRU for on-demand dossiers & exhibitions) and non-blocking `.r565` resource manager (`0` SD I/O inside `render_*()`).
- Launched 4-mode Museum (100% library *Acervo*, dynamic *Timeline* + Undated, *Percursos* with 96 animated franchise showcases, and *Exposições*) with `Source Sans 3` Regular/Semibold typography, Day/Night/Auto + High Contrast themes, and full EN/PT-BR parity.
