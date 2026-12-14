#!/usr/bin/env python3
"""
tools/build_ra_index.py — Official rcheevos (rc_hash) Full-Catalog ROM Hash & RA Compatibility Compiler

Uses the official MIT-licensed `RetroAchievements/rcheevos` `rc_hash_generate_from_buffer()`
compiled into `build/librcheevos_hash.dylib` to compute exact console-specific RetroAchievements
hashes for EVERY locally installed ROM (Original AND PT-BR variants separately, properly
extracting payloads from `.zip` archives — NEVER hashing the `.zip` container!).

Matches exclusively by official RA MD5 hash against `API_GetGameList.php?i=<cid>&f=1&h=1`
(rate-limited 1 req/s, 7-day SQLite cache in `cache/retroachievements.sqlite3`).

Outputs:
  - `cache/ra_rom_hashes.sqlite3` (persistent mtime+size incremental hash cache, git-ignored)
  - `curator-data/ra_index.bin` + `/tmp/r36hd_sd/frogui/curator/ra_index.bin` (CSP1 kind=7, compact offline pack)
  - `curator-data/ra_compatibility_report.json` (open, reproducible coverage metrics — zero ROM paths or secrets!)
"""
from __future__ import annotations

import csv
import ctypes
import json
import os
import sqlite3
import struct
import sys
import time
import zipfile
import zlib
from collections import Counter
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))
from pipeline.curator_store_v3 import norm_ascii
from studio.env_config import atomic_write_bytes, atomic_write_text, compute_catalog_gen
from tools.dossier_pipeline.ra_harvester import (
    CATALOG_TTL_SEC,
    DB_PATH as RA_DB_PATH,
    PLAT_TO_RA_CONSOLES,
    StrictRateLimiter,
    init_db as init_ra_db,
    load_ra_key,
)

DATA = REPO / "curator-data"
SD_ROOT = Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games")))
HASH_DB = REPO / "cache" / "ra_rom_hashes.sqlite3"
HASH_DYLIB = REPO / "build" / "librcheevos_hash.dylib"

# Official RA-compatible core recommendations per platform (verified against RA emulator docs & R36HD/macOS cores)
# Core ID enum shared with curator_v7_ra.h:
#   0=none, 1=fceumm, 2=snes9x, 3=gambatte, 4=mgba, 5=genesis_plus_gx, 6=picodrive, 7=mednafen_ngp
PLAT_RA_CORE_INFO: dict[str, dict[str, Any]] = {
    "nes":  {"core_id": 1, "core_so": "fceumm_libretro.so",          "r36hd_installed": True,  "studio_supported": True,  "default_matches": True},
    "snes": {"core_id": 2, "core_so": "snes9x-Z_libretro.so",        "r36hd_installed": True,  "studio_supported": True,  "default_matches": False},
    "gb":   {"core_id": 3, "core_so": "gambatte_libretro.so",        "r36hd_installed": True,  "studio_supported": True,  "default_matches": True},
    "gba":  {"core_id": 4, "core_so": "mgba_libretro.so",            "r36hd_installed": True,  "studio_supported": True,  "default_matches": False},
    "sega": {"core_id": 5, "core_so": "genesis_plus_gx_libretro.so", "r36hd_installed": True,  "studio_supported": True,  "default_matches": False},
    "SMS":  {"core_id": 5, "core_so": "genesis_plus_gx_libretro.so", "r36hd_installed": True,  "studio_supported": True,  "default_matches": False},
    "gg":   {"core_id": 5, "core_so": "genesis_plus_gx_libretro.so", "r36hd_installed": True,  "studio_supported": True,  "default_matches": False},
    "32x":  {"core_id": 6, "core_so": "picodrive_libretro.so",       "r36hd_installed": True,  "studio_supported": True,  "default_matches": True},
    "ngpc": {"core_id": 7, "core_so": "mednafen_ngp_libretro.so",    "r36hd_installed": False, "studio_supported": True,  "default_matches": False},
}

PLAT_FOLDER_ALIASES: dict[str, tuple[str, ...]] = {
    "nes":  ("roms/nes", "NES", "FC", "nes", "fc"),
    "snes": ("roms/snes", "SFC", "snes", "sfc", "snes02", "snesz"),
    "gb":   ("roms/gb", "GB", "GBC", "gb", "gbc"),
    "gba":  ("roms/gba", "GBA", "gba"),
    "sega": ("roms/sega", "MD", "sega", "md", "genesis"),
    "SMS":  ("roms/SMS", "SMS", "sms", "ms"),
    "gg":   ("roms/gg", "GG", "gg"),
    "32x":  ("roms/32x", "32X", "32x"),
    "ngpc": ("roms/ngpc", "NGPC", "ngpc"),
}

ROM_EXTS = {
    ".nes", ".fds", ".unf", ".unif",
    ".sfc", ".smc", ".swc", ".fig",
    ".gb", ".gbc", ".sgb",
    ".gba",
    ".md", ".gen", ".smd", ".bin", ".68k",
    ".sms", ".gg", ".32x",
    ".ngp", ".ngc", ".npc",
}


def init_hash_db() -> sqlite3.Connection:
    HASH_DB.parent.mkdir(parents=True, exist_ok=True)
    con = sqlite3.connect(str(HASH_DB))
    con.executescript("""
    CREATE TABLE IF NOT EXISTS rom_hash_cache (
        rom_path TEXT PRIMARY KEY,
        file_size INTEGER NOT NULL,
        file_mtime REAL NOT NULL,
        console_id INTEGER NOT NULL,
        ra_hash TEXT NOT NULL,
        inner_name TEXT DEFAULT '',
        hashed_at REAL NOT NULL
    );
    """)
    con.commit()
    return con


def sync_ra_hashes_catalog(con: sqlite3.Connection, lim: StrictRateLimiter, api_key: str) -> dict[tuple[int, str], dict[str, Any]]:
    """Fetch API_GetGameList with &h=1 (official ROM hashes!) for all 10 console IDs (7-day TTL)."""
    con.execute("""
    CREATE TABLE IF NOT EXISTS ra_hash_catalog_cache (
        console_id INTEGER PRIMARY KEY,
        fetched_at REAL NOT NULL,
        games_json TEXT NOT NULL
    )""")
    con.commit()

    all_cids = sorted({cid for lst in PLAT_TO_RA_CONSOLES.values() for cid in lst})
    now = time.time()
    hash_map: dict[tuple[int, str], dict[str, Any]] = {}
    games_with_sets = 0

    for cid in all_cids:
        row = con.execute("SELECT fetched_at, games_json FROM ra_hash_catalog_cache WHERE console_id=?", (cid,)).fetchone()
        if row and (now - float(row[0])) < CATALOG_TTL_SEC:
            games = json.loads(row[1])
        else:
            url = f"https://retroachievements.org/API/API_GetGameList.php?i={cid}&f=1&h=1&y={api_key}"
            games = lim.fetch_json(url)
            con.execute(
                "INSERT OR REPLACE INTO ra_hash_catalog_cache (console_id, fetched_at, games_json) VALUES (?, ?, ?)",
                (cid, now, json.dumps(games)),
            )
            con.commit()
            print(f"  [RA hashes] console {cid}: {len(games)} games with official hashes cached (7-day TTL)", flush=True)

        for g in games:
            num_ach = int(g.get("NumAchievements") or 0)
            if num_ach > 0:
                games_with_sets += 1
            entry = {
                "ra_id": int(g["ID"]),
                "console_id": cid,
                "title": str(g.get("Title") or ""),
                "num_achievements": num_ach,
                "points": int(g.get("Points") or 0),
                "image_icon": str(g.get("ImageIcon") or ""),
            }
            for h in g.get("Hashes") or []:
                hl = str(h).strip().lower()
                if len(hl) == 32:
                    hash_map[(cid, hl)] = entry

    print(f"Loaded {len(hash_map):,} official RetroAchievements ROM hashes across {len(all_cids)} console IDs ({games_with_sets:,} games with official sets)", flush=True)
    return hash_map


def detect_console_id(plat: str, inner_name: str, payload: bytes) -> int:
    """Resolve exact RetroAchievements console ID (distinguishing GB=4 vs GBC=6 via header 0x143!)."""
    if plat == "sega": return 1
    if plat == "snes": return 3
    if plat == "gba":  return 5
    if plat == "nes":  return 7
    if plat == "32x":  return 10
    if plat == "SMS":  return 11
    if plat == "ngpc": return 14
    if plat == "gg":   return 15
    if plat == "gb":
        low = inner_name.lower()
        if low.endswith(".gbc"):
            return 6
        # Check Game Boy cartridge header CGB flag at offset 0x143 (0x80 = dual GB/GBC, 0xC0 = GBC-only)
        if len(payload) > 0x144:
            cgb = payload[0x143]
            if cgb in (0x80, 0xC0):
                return 6
        return 4
    return 0


def read_rom_payload(fs_path: Path) -> tuple[str, bytes] | None:
    """Extract raw ROM bytes (never hashes the .zip container!)."""
    if not fs_path.is_file():
        return None
    low = fs_path.name.lower()
    if low.endswith(".zip"):
        try:
            with zipfile.ZipFile(fs_path, "r") as zf:
                infos = [zi for zi in zf.infolist() if not zi.is_dir() and zi.file_size > 0]
                if not infos:
                    return None
                # Prefer known ROM extensions, largest file first
                rom_infos = [zi for zi in infos if Path(zi.filename).suffix.lower() in ROM_EXTS]
                pick = max(rom_infos or infos, key=lambda zi: zi.file_size)
                return pick.filename, zf.read(pick)
        except Exception:
            return None
    try:
        return fs_path.name, fs_path.read_bytes()
    except Exception:
        return None


import re as _re_mod

def _stem_norm(name: str) -> str:
    base = Path(name).stem
    base = _re_mod.sub(r"\([^)]*\)|\[[^\]]*\]", " ", base)
    base = norm_ascii(base).lower()
    base = _re_mod.sub(r"[^a-z0-9]+", " ", base).strip()
    return base

def build_local_folder_index(sd_root: Path) -> dict[str, dict[str, Path]]:
    """Index all actual ROM files in sd_root per platform by normalized base stem (handles (US) vs (USA) in backups)."""
    idx: dict[str, dict[str, Path]] = {}
    for plat, folders in PLAT_FOLDER_ALIASES.items():
        pmap: dict[str, Path] = {}
        for folder in folders:
            d = sd_root / folder
            if not d.is_dir():
                continue
            for f in sorted(d.iterdir()):
                if not f.is_file() or f.name.startswith("."):
                    continue
                if f.suffix.lower() not in ROM_EXTS and f.suffix.lower() != ".zip":
                    continue
                sn = _stem_norm(f.name)
                if sn and sn not in pmap:
                    pmap[sn] = f
        idx[plat] = pmap
    return idx

def resolve_sd_path(
    mnt_path: str,
    plat: str = "",
    sd_root: Path = SD_ROOT,
    folder_idx: dict[str, dict[str, Path]] | None = None,
) -> Path | None:
    if not mnt_path:
        return None
    rel = mnt_path.replace("/mnt/sdcard/", "").replace("/tmp/r36hd_sd/", "").lstrip("/")
    p = sd_root / rel
    if p.is_file():
        return p
    fname = Path(rel).name
    for folder in PLAT_FOLDER_ALIASES.get(plat, ()):
        cand = sd_root / folder / fname
        if cand.is_file():
            return cand
    # Fallback for backup directories where region tag syntax differs e.g. "(US)" vs "(USA)"
    # Only matches exact normalized stem inside the exact platform folder; RA compatibility STILL requires exact rc_hash!
    if folder_idx is not None and plat in folder_idx:
        is_ptbr_req = "(pt-br)" in fname.lower() or "[t-br]" in fname.lower()
        if not is_ptbr_req:
            sn = _stem_norm(fname)
            cand = folder_idx[plat].get(sn)
            if cand and cand.is_file():
                return cand
    return None


def build_csp1_pack(kind: int, flags: int, entries: int, sub: int, body: bytes, str_pool: bytes) -> bytes:
    payload = body + str_pool
    crc = zlib.crc32(payload) & 0xFFFFFFFF
    hdr = struct.pack("<4sHHIIIII", b"CSP1", 1, kind, flags, entries, sub, len(str_pool), crc)
    return hdr + payload


def main(sd_root: Path | None = None, data_dir: Path | None = None, offline: bool = False) -> int:
    global DATA
    t0 = time.time()
    if data_dir is not None:
        DATA = Path(data_dir)
    active_sd = sd_root or SD_ROOT
    if not HASH_DYLIB.is_file():
        raise SystemExit(f"Missing {HASH_DYLIB} — compile tools/ra_hash_bridge.c first!")

    lib = ctypes.CDLL(str(HASH_DYLIB))
    lib.curator_ra_hash_buffer.argtypes = [ctypes.c_uint32, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p]
    lib.curator_ra_hash_buffer.restype = ctypes.c_int

    api_key = None if offline else load_ra_key(None)
    ra_con = init_ra_db()
    lim = StrictRateLimiter(min_interval=1.05, max_per_min=60)
    hash_map = sync_ra_hashes_catalog(ra_con, lim, api_key)

    # Build a secondary title-index ONLY for clearly-labeled "unverified catalog hint" when a ROM is not on disk yet.
    # NEVER used to claim ROM compatibility!
    import re as _re
    def _norm_t(s: str) -> str:
        s = norm_ascii(s).lower()
        s = _re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", s)
        s = _re.sub(r"[^a-z0-9]+", " ", s).strip()
        return s
    catalog_title_hint: dict[tuple[int, str], dict[str, Any]] = {}
    for (cid, _h), entry in hash_map.items():
        if entry["num_achievements"] > 0:
            nt = _norm_t(entry["title"])
            if nt and (cid, nt) not in catalog_title_hint:
                catalog_title_hint[(cid, nt)] = entry

    # Load existing RA distinct player counts from ra_games where already fetched
    players_by_ra: dict[int, int] = {}
    for rid, pl in ra_con.execute("SELECT ra_id, players_total FROM ra_games WHERE players_total > 0"):
        players_by_ra[int(rid)] = int(pl)

    hcon = init_hash_db()
    # Load hash cache in memory for O(1) lookup
    hcache: dict[str, tuple[int, float, int, str]] = {}
    for rp, fsz, fmt, cid, rh in hcon.execute("SELECT rom_path, file_size, file_mtime, console_id, ra_hash FROM rom_hash_cache"):
        hcache[rp] = (int(fsz), float(fmt), int(cid), str(rh))

    # Load catalog in exact CDB3 A-Z sorted order!
    cat_rows = list(csv.DictReader((DATA / "catalog.tsv").open(encoding="utf-8", errors="ignore"), delimiter="\t"))
    cat_rows.sort(key=lambda r: (
        norm_ascii((r.get("sort_title") or r.get("title") or r.get("id") or "").strip()).lower(),
        (r.get("title") or "").strip().lower(),
    ))

    folder_idx = None if (active_sd / "roms").is_dir() else build_local_folder_index(active_sd)
    print(f"Scanning ROMs on {active_sd} (fast_direct_roms={folder_idx is None})...", flush=True)

    def hash_rom(plat: str, mnt_path: str) -> tuple[int, str, Path] | None:
        fs = resolve_sd_path(mnt_path, plat, active_sd, folder_idx)
        if not fs:
            # When rebuilding offline without the physical /Volumes/R36HD mounted, reuse previously
            # hashed physical SD entries from rom_hash_cache so verified RA sets are never lost!
            if data_dir is None and mnt_path:
                rel = mnt_path.replace("/mnt/sdcard/", "").replace("/tmp/r36hd_sd/", "").lstrip("/")
                phys_key = f"/Volumes/R36HD/{rel}"
                cached_phys = hcache.get(phys_key)
                if cached_phys and cached_phys[3]:
                    return cached_phys[2], cached_phys[3], Path(phys_key)
            return None
        st = fs.stat()
        key = str(fs)
        cached = hcache.get(key)
        if cached and cached[0] == st.st_size and abs(cached[1] - st.st_mtime) < 0.01 and cached[3]:
            return cached[2], cached[3], fs
        got = read_rom_payload(fs)
        if not got:
            return None
        inner, data = got
        cid = detect_console_id(plat, inner, data)
        if cid == 0:
            return None
        out_buf = ctypes.create_string_buffer(33)
        ok = lib.curator_ra_hash_buffer(cid, data, len(data), out_buf)
        if not ok:
            return None
        h_hex = out_buf.value.decode("ascii").lower()
        hcache[key] = (st.st_size, st.st_mtime, cid, h_hex)
        hcon.execute(
            "INSERT OR REPLACE INTO rom_hash_cache (rom_path, file_size, file_mtime, console_id, ra_hash, inner_name, hashed_at) VALUES (?, ?, ?, ?, ?, ?, ?)",
            (key, st.st_size, st.st_mtime, cid, h_hex, inner, time.time()),
        )
        return cid, h_hex, fs

    # Lookup helper checking both detected console_id and alternate GB/GBC ID (for dual-mode cartridges!)
    def lookup_ra(cid: int, rh: str) -> dict[str, Any] | None:
        hit = hash_map.get((cid, rh))
        if hit:
            return hit
        if cid == 6:
            return hash_map.get((4, rh))
        if cid == 4:
            return hash_map.get((6, rh))
        return None

    stats = Counter()
    by_plat: dict[str, Counter] = {}
    records: list[dict[str, Any]] = []
    # Also keep full per-game compatibility records in local cache (git-ignored) for R36HD Studio!
    studio_compat: dict[str, dict[str, Any]] = {}

    for gi, r in enumerate(cat_rows):
        gid = r["id"]
        plat = r["platform"]
        pc = by_plat.setdefault(plat, Counter())
        pc["catalog_total"] += 1
        stats["catalog_total"] += 1

        if plat not in PLAT_RA_CORE_INFO:
            pc["unsupported_platform"] += 1
            stats["unsupported_platform"] += 1
            continue

        orig_p = (r.get("orig_path") or "").strip()
        ptbr_p = (r.get("ptbr_path") or "").strip()

        orig_h = hash_rom(plat, orig_p) if orig_p else None
        ptbr_h = hash_rom(plat, ptbr_p) if ptbr_p else None

        if orig_h:
            stats["roms_hashed_orig"] += 1
            pc["roms_hashed_orig"] += 1
        if ptbr_h:
            stats["roms_hashed_ptbr"] += 1
            pc["roms_hashed_ptbr"] += 1
        if orig_h or ptbr_h:
            stats["games_with_installed_rom"] += 1
            pc["games_with_installed_rom"] += 1
        else:
            stats["games_missing_rom"] += 1
            pc["games_missing_rom"] += 1
            # Check if RA has a catalog title match (STRICTLY labeled unverified / ROM not hashed yet!)
            nt = _norm_t(r.get("title") or "")
            hint = None
            for cid_cand in PLAT_TO_RA_CONSOLES.get(plat, []):
                hint = catalog_title_hint.get((cid_cand, nt))
                if hint:
                    break
            if hint:
                stats["catalog_hint_unverified_rom_missing"] += 1
                pc["catalog_hint_unverified_rom_missing"] += 1
                cinfo = PLAT_RA_CORE_INFO[plat]
                hflags = 128 | 256  # bit 7: local ROM not scanned yet; bit 8: catalog title hint only (NOT hash verified!)
                if cinfo["r36hd_installed"]: hflags |= 8
                if cinfo["studio_supported"]: hflags |= 16
                if not cinfo["default_matches"]: hflags |= 32
                records.append({
                    "gi": gi,
                    "ra_id": hint["ra_id"],
                    "console_id": hint["console_id"],
                    "num_ach": min(65535, hint["num_achievements"]),
                    "points": min(65535, hint["points"]),
                    "players": min(0xFFFFFFFF, players_by_ra.get(hint["ra_id"], 0)),
                    "core_id": cinfo["core_id"],
                    "flags": hflags,
                })
            continue

        orig_ra = lookup_ra(orig_h[0], orig_h[1]) if orig_h else None
        ptbr_ra = lookup_ra(ptbr_h[0], ptbr_h[1]) if ptbr_h else None

        orig_has_set = bool(orig_ra and orig_ra["num_achievements"] > 0)
        ptbr_has_set = bool(ptbr_ra and ptbr_ra["num_achievements"] > 0)
        best_ra = orig_ra if orig_has_set else (ptbr_ra if ptbr_has_set else (orig_ra or ptbr_ra))

        if orig_ra or ptbr_ra:
            stats["games_hash_recognized"] += 1
            pc["games_hash_recognized"] += 1

        cinfo = PLAT_RA_CORE_INFO[plat]
        flags = 0
        if orig_has_set: flags |= 1   # bit 0: orig ROM hash verified with official set
        if ptbr_has_set: flags |= 2   # bit 1: ptbr ROM hash verified with official set
        if orig_has_set or ptbr_has_set: flags |= 4  # bit 2: installed ROM hash-verified with official set
        if cinfo["r36hd_installed"]:  flags |= 8   # bit 3: compatible core installed on R36HD
        if cinfo["studio_supported"]: flags |= 16  # bit 4: compatible core supported on Mac Studio
        if not cinfo["default_matches"]: flags |= 32  # bit 5: requires core switch from fast default
        if ptbr_h and not ptbr_has_set and orig_has_set: flags |= 64  # bit 6: PT-BR unsupported, Original IS supported!

        if orig_has_set or ptbr_has_set:
            stats["games_with_official_set"] += 1
            pc["games_with_official_set"] += 1
            if cinfo["studio_supported"]:
                stats["studio_runnable_with_ra"] += 1
                pc["studio_runnable_with_ra"] += 1
            if cinfo["r36hd_installed"]:
                stats["r36hd_core_compatible"] += 1
                pc["r36hd_core_compatible"] += 1
            else:
                stats["studio_only_core"] += 1
                pc["studio_only_core"] += 1
            if ptbr_h and not ptbr_has_set and orig_has_set:
                stats["ptbr_needs_orig_for_ra"] += 1
                pc["ptbr_needs_orig_for_ra"] += 1
            if ptbr_has_set:
                stats["ptbr_hash_supported"] += 1
                pc["ptbr_hash_supported"] += 1
        else:
            # Check if RA has a set for a DIFFERENT ROM version of this game (exact hash mismatch!)
            nt = _norm_t(r.get("title") or "")
            diff_ver = None
            for cid_cand in PLAT_TO_RA_CONSOLES.get(plat, []):
                diff_ver = catalog_title_hint.get((cid_cand, nt))
                if diff_ver:
                    break
            if diff_ver:
                flags |= 512  # bit 9: installed ROM hash NOT supported by RA (different ROM version/revision required!)
                stats["games_different_rom_version_needed"] += 1
                pc["games_different_rom_version_needed"] += 1
                best_ra = diff_ver
            else:
                stats["games_no_official_set_on_installed_rom"] += 1
                pc["games_no_official_set_on_installed_rom"] += 1

        if best_ra:
            ra_id = best_ra["ra_id"]
            num_ach = best_ra["num_achievements"]
            pts = best_ra["points"]
            pl_cnt = players_by_ra.get(ra_id, 0)
            if ra_id > 0:
                records.append({
                    "gi": gi,
                    "ra_id": ra_id,
                    "console_id": best_ra["console_id"],
                    "num_ach": min(65535, num_ach),
                    "points": min(65535, pts),
                    "players": min(0xFFFFFFFF, pl_cnt),
                    "core_id": cinfo["core_id"],
                    "flags": flags,
                })
                studio_compat[gid] = {
                    "game_id": gid,
                    "title": r["title"],
                    "platform": plat,
                    "ra_id": ra_id,
                    "ra_console_id": best_ra["console_id"],
                    "ra_title": best_ra["title"],
                    "num_achievements": num_ach,
                    "points": pts,
                    "orig_hash": orig_h[1] if orig_h else "",
                    "orig_rom_path": str(orig_h[2]) if orig_h else "",
                    "orig_supported": orig_has_set,
                    "ptbr_hash": ptbr_h[1] if ptbr_h else "",
                    "ptbr_rom_path": str(ptbr_h[2]) if ptbr_h else "",
                    "ptbr_supported": ptbr_has_set,
                    "different_rom_needed": bool(flags & 512),
                    "core_id": cinfo["core_id"],
                    "recommended_core": cinfo["core_so"],
                    "flags": flags,
                }

        if (gi + 1) % 250 == 0:
            hcon.commit()
            print(f"  Hashed {gi + 1}/{len(cat_rows)} catalog entries... ({stats['games_with_official_set']} official sets matched, {stats['roms_hashed_orig']} orig + {stats['roms_hashed_ptbr']} ptbr hashed)", flush=True)

    hcon.commit()
    hcon.close()

    # Compile compact binary CSP1 kind=7 (`ra_index.bin`)
    # Record layout (20 bytes per game with RA record, sorted by game_idx for O(log N) binary search in C99!):
    #   u16 game_idx, u16 flags, u32 ra_game_id, u16 num_achievements, u16 points,
    #   u8 ra_console_id, u8 core_id, u16 reserved, u32 players_total
    records.sort(key=lambda x: x["gi"])
    body = bytearray()
    for rec in records:
        body.extend(struct.pack(
            "<HHIHHBBHI",
            rec["gi"], rec["flags"], rec["ra_id"],
            rec["num_ach"], rec["points"],
            rec["console_id"], rec["core_id"], 0,
            rec["players"],
        ))
    catalog_gen = compute_catalog_gen([(r.get("id") or "").strip() for r in cat_rows])
    ra_bin = build_csp1_pack(7, len(cat_rows), len(records), catalog_gen, bytes(body), b"\x00")

    for dst in (DATA / "ra_index.bin", active_sd / "frogui" / "curator" / "ra_index.bin"):
        atomic_write_bytes(dst, ra_bin)

    # Save Studio runtime lookup (git-ignored cache/) + compact ra_hashes.tsv on SD for MIPS32r2 proxy launch!
    compat_out = (DATA / "ra_studio_compat.json") if data_dir is not None else (REPO / "cache" / "ra_studio_compat.json")
    atomic_write_text(compat_out, json.dumps(studio_compat, ensure_ascii=False))
    hash_lines = [f"{gid}\t{v['orig_hash']}\t{v['ptbr_hash']}" for gid, v in sorted(studio_compat.items()) if v["orig_supported"] or v["ptbr_supported"]]
    atomic_write_text(active_sd / "frogui" / "curator" / "ra_hashes.tsv", "\n".join(hash_lines) + "\n")

    # Save open reproducible compatibility report (zero ROM paths or credentials!)
    report = {
        "schema_version": "1.0.0",
        "generated_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "hashing_engine": "RetroAchievements/rcheevos rc_hash (official MIT C library)",
        "duration_s": round(time.time() - t0, 2),
        "totals": dict(stats),
        "ra_index_bin_bytes": len(ra_bin),
        "ra_index_records": len(records),
        "by_platform": {p: dict(c) for p, c in sorted(by_plat.items())},
        "core_matrix": PLAT_RA_CORE_INFO,
    }
    atomic_write_text(DATA / "ra_compatibility_report.json", json.dumps(report, ensure_ascii=False, indent=2))

    print(f"\n=== OFFICIAL rcheevos ROM HASH COVERAGE COMPLETE ({time.time() - t0:.1f}s) ===", flush=True)
    print(f"  Catalog entries:                 {stats['catalog_total']:,}")
    print(f"  Installed ROMs hashed (Orig):    {stats['roms_hashed_orig']:,}")
    print(f"  Installed ROMs hashed (PT-BR):   {stats['roms_hashed_ptbr']:,}")
    print(f"  Hash recognized by RA:           {stats['games_hash_recognized']:,}")
    print(f"  Official RA achievement sets:    {stats['games_with_official_set']:,}")
    print(f"    -> Mac Studio RA-runnable:     {stats['studio_runnable_with_ra']:,}")
    print(f"    -> R36HD core-compatible:      {stats['r36hd_core_compatible']:,} (offline; requires offline runtime/sync)")
    print(f"    -> PT-BR hash supported:       {stats['ptbr_hash_supported']:,}")
    print(f"    -> PT-BR unsupported, Orig OK: {stats['ptbr_needs_orig_for_ra']:,}")
    print(f"  Installed ROM hash mismatch (diff ver needed): {stats['games_different_rom_version_needed']:,}")
    print(f"  Catalog title hint (ROM not on local Mac):     {stats['catalog_hint_unverified_rom_missing']:,} (UNVERIFIED until SD scan)")
    print(f"  ra_index.bin:                    {len(ra_bin):,} bytes ({len(ra_bin)/1024:.1f} KiB, {len(records)} records)")
    return 0


if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("--sd", "--sd-root", dest="sd_root", type=str, default="", help="Override SD root directory containing ROMs")
    ap.add_argument("--data-dir", type=str, default="", help="Optional curator-data directory override")
    ap.add_argument("--offline", action="store_true", help="Do not call RetroAchievements API; use cached DB only")
    args = ap.parse_args()
    raise SystemExit(
        main(
            Path(args.sd_root) if args.sd_root else None,
            data_dir=Path(args.data_dir) if args.data_dir else None,
            offline=args.offline,
        )
    )
