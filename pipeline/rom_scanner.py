#!/usr/bin/env python3
"""ROM Scanner — Intelligent ROM Analyzer, Identifier, Enricher & Mapper for Curator OS.

Analyzes any unknown or mangled ROM file (.zip, .sfc, .smc, .gba, .gb, .gbc, .md, .sms, .gg):
  1. Sniffs internal binary ROM headers (SNES LoROM/HiROM, GBA title/gamecode,
     Mega Drive SEGA header, Game Boy/Color header, Master System TMR SEGA).
  2. Computes exact CRC32 + SHA1 (including SNES 512B headered/headerless variants).
  3. Matches against Libretro No-Intro DATs to identify the canonical game & region.
  4. Optionally (--apply) moves/renames the ROM cleanly into /Volumes/R36HD/roms/<sys>/,
     scrapes box art from Libretro Thumbnails, checks & applies PO.B.R.E. PT-BR patches
     (stamping a glossy mini Brazil flag onto the PT-BR cover), fetches a verified
     historical summary from Wikipedia REST API (with explicit attribution), and
     rebuilds Curator OS's offline catalog.tsv!
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import urllib.parse
import urllib.request
import zipfile
import zlib
from pathlib import Path
from typing import Any

STUDIO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(STUDIO))

from pipeline import patcher
from pipeline import pobre
from studio import systems

DAT_DIR = STUDIO / "cache" / "nointro"
EXTRA_META_FILE = STUDIO / "curator-data" / "enriched_meta.json"

DAT_FILES = {
    "snes": ["Nintendo - Super Nintendo Entertainment System.dat"],
    "sega": ["Sega - Mega Drive - Genesis.dat"],
    "32x":  ["Sega - 32X.dat"],
    "gba":  ["Nintendo - Game Boy Advance.dat"],
    "gb":   ["Nintendo - Game Boy.dat", "Nintendo - Game Boy Color.dat"],
    "SMS":  ["Sega - Master System - Mark III.dat"],
    "gg":   ["Sega - Game Gear.dat"],
    "nes":  ["Nintendo - Nintendo Entertainment System (Headered).dat", "Nintendo - Nintendo Entertainment System (Headerless).dat"],
    "ngpc": ["SNK - Neo Geo Pocket Color.dat", "SNK - Neo Geo Pocket.dat"],
}


def read_rom_payload(path: Path) -> tuple[str, bytes]:
    """Read raw ROM bytes from either a standalone ROM or inside a .zip."""
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path, "r") as zf:
            infos = [i for i in zf.infolist() if not i.is_dir() and not i.filename.startswith("__MACOSX")]
            if not infos:
                raise ValueError("Empty zip archive")
            # Pick largest file inside zip
            infos.sort(key=lambda i: i.file_size, reverse=True)
            return infos[0].filename, zf.read(infos[0])
    return path.name, path.read_bytes()


def sniff_rom_header(inner_name: str, data: bytes) -> dict[str, Any]:
    """Inspect real binary cartridge headers to detect console + internal title."""
    ext = Path(inner_name).suffix.lower()
    size = len(data)
    out: dict[str, Any] = {
        "detected_platform": None,
        "header_title": "",
        "game_code": "",
        "has_snes_512_header": False,
        "confidence": "extension",
    }

    # 0. NES iNES / NES 2.0 header ("NES\x1a" at 0x00)
    if size >= 16 and data[:4] == b"NES\x1a":
        out.update({
            "detected_platform": "nes",
            "header_title": "",
            "game_code": "NES2" if (data[7] & 0x0C) == 0x08 else "iNES",
            "confidence": "binary_header",
        })
        return out

    # 0b. Neo Geo Pocket / Color ("COPYRIGHT BY SNK" or " LICENSED BY SNK" at 0x00..0x28)
    if size >= 0x40 and (b"COPYRIGHT BY SNK" in data[:0x28] or b"LICENSED BY SNK" in data[:0x28]):
        title = data[0x24:0x30].decode("ascii", "ignore").strip("\x00 ")
        out.update({
            "detected_platform": "ngpc",
            "header_title": title,
            "game_code": "NGPC" if data[0x23] == 0x10 else "NGP",
            "confidence": "binary_header",
        })
        return out

    # 1. Sega 32X MUST be checked BEFORE Mega Drive ("SEGA 32X" at 0x100..0x110)
    if size >= 0x200 and (b"SEGA 32X" in data[0x100:0x110] or b"SEGA 32x" in data[0x100:0x110]):
        dom = data[0x120:0x150].decode("ascii", "ignore").strip()
        ovr = data[0x150:0x180].decode("ascii", "ignore").strip()
        code = data[0x180:0x18E].decode("ascii", "ignore").strip()
        out.update({
            "detected_platform": "32x",
            "header_title": re.sub(r"\s+", " ", ovr or dom).strip(),
            "game_code": code,
            "confidence": "binary_header",
        })
        return out

    # 1b. Mega Drive / Genesis ("SEGA MEGA DRIVE" or "SEGA GENESIS" at 0x100)
    if size >= 0x200 and (b"SEGA" in data[0x100:0x110]):
        dom = data[0x120:0x150].decode("ascii", "ignore").strip()
        ovr = data[0x150:0x180].decode("ascii", "ignore").strip()
        code = data[0x180:0x18E].decode("ascii", "ignore").strip()
        out.update({
            "detected_platform": "32x" if ext == ".32x" else "sega",
            "header_title": re.sub(r"\s+", " ", ovr or dom).strip(),
            "game_code": code,
            "confidence": "binary_header",
        })
        return out

    # 2. Game Boy Advance (Nintendo logo compressed bytes at 0x04, 0x96 fixed byte at 0xB2)
    if size >= 0xC0 and data[0xB2] == 0x96 and data[0x04:0x08] == b"\x24\xFF\xAE\x51":
        title = data[0xA0:0xAC].decode("ascii", "ignore").strip("\x00 ")
        code = data[0xAC:0xB0].decode("ascii", "ignore").strip("\x00 ")
        out.update({
            "detected_platform": "gba",
            "header_title": title,
            "game_code": code,
            "confidence": "binary_header",
        })
        return out

    # 3. Game Boy / Game Boy Color (Nintendo logo at 0x104: 0xCE 0xED 0x66 0x66)
    if size >= 0x150 and data[0x104:0x108] == b"\xCE\xED\x66\x66":
        cgb_flag = data[0x143]
        raw_t = data[0x134:0x143] if cgb_flag in (0x80, 0xC0) else data[0x134:0x144]
        title = raw_t.decode("ascii", "ignore").strip("\x00 ")
        out.update({
            "detected_platform": "gb",
            "header_title": title,
            "game_code": "GBC" if cgb_flag in (0x80, 0xC0) else "GB",
            "confidence": "binary_header",
        })
        return out

    # 4. Master System / Game Gear ("TMR SEGA" at 0x7FF0, 0x3FF0, or 0x1FF0)
    for off in (0x7FF0, 0x3FF0, 0x1FF0):
        if size >= off + 16 and data[off:off + 8] == b"TMR SEGA":
            region_nibble = (data[off + 15] >> 4) & 0xF
            plat = "gg" if (region_nibble in (5, 6, 7) or ext == ".gg") else "SMS"
            out.update({
                "detected_platform": plat,
                "header_title": "",
                "game_code": f"TMR-R{region_nibble}",
                "confidence": "binary_header",
            })
            return out

    # 5. Super Nintendo (LoROM 0x7FC0 / HiROM 0xFFC0, with optional 512B copier header)
    has_512 = (size % 1024) == 512
    rom = data[512:] if has_512 else data
    for hdr_off in (0x7FC0, 0xFFC0):
        if len(rom) >= hdr_off + 0x20:
            comp, chk = struct.unpack_from("<HH", rom, hdr_off + 0x1C)
            if (comp ^ chk) == 0xFFFF:
                title = rom[hdr_off:hdr_off + 21].decode("ascii", "ignore").strip("\x00 ")
                out.update({
                    "detected_platform": "snes",
                    "header_title": title,
                    "has_snes_512_header": has_512,
                    "confidence": "binary_header",
                })
                return out

    # Fallback by extension
    ext_map = {
        ".sfc": "snes", ".smc": "snes", ".fig": "snes", ".swc": "snes",
        ".gba": "gba",
        ".gb": "gb", ".gbc": "gb",
        ".md": "sega", ".gen": "sega", ".smd": "sega",
        ".32x": "32x",
        ".sms": "SMS", ".gg": "gg",
        ".nes": "nes",
        ".ngp": "ngpc", ".ngc": "ngpc",
    }
    if ext in ext_map:
        out["detected_platform"] = ext_map[ext]
        out["has_snes_512_header"] = (ext_map[ext] == "snes" and has_512)
    return out


def lookup_nointro_crc(crc_list: list[str], preferred_platform: str | None = None) -> tuple[str | None, str | None]:
    """Match CRC32 against cached No-Intro DATs; returns (platform, official_name)."""
    order = list(DAT_FILES.keys())
    if preferred_platform in order:
        order.remove(preferred_platform)
        order.insert(0, preferred_platform)

    crc_set = {c.lower() for c in crc_list}
    for plat in order:
        for dn in DAT_FILES[plat]:
            dat_path = DAT_DIR / dn
            if not dat_path.is_file():
                continue
            cur_name = None
            with open(dat_path, "r", errors="replace") as f:
                for line in f:
                    ls = line.strip()
                    if ls.startswith('name "') and ls.endswith('"'):
                        cur_name = ls[6:-1]
                    elif cur_name and "crc " in ls:
                        m = re.search(r"\bcrc\s+([0-9A-Fa-f]{8})\b", ls)
                        if m and m.group(1).lower() in crc_set:
                            return plat, cur_name
    return None, None


def fetch_wikipedia_summary(game_title: str, lang: str = "en") -> dict[str, str] | None:
    """Fetch a verified concise summary from Wikipedia REST API (never fabricates!)."""
    clean = re.sub(r"\s*(\([^)]*\)|\[[^\]]*\])\s*", " ", game_title).strip()
    clean = re.sub(r"\s+", " ", clean)
    for query in (f"{clean} (video game)", clean):
        slug = urllib.parse.quote(query.replace(" ", "_"))
        url = f"https://{lang}.wikipedia.org/api/rest_v1/page/summary/{slug}"
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "CuratorOS-ROMScanner/1.0"})
            with urllib.request.urlopen(req, timeout=8) as r:
                data = json.loads(r.read())
            ext = (data.get("extract") or "").strip()
            if ext and data.get("type") != "disambiguation" and len(ext) > 40:
                return {
                    "summary": ext[:500],
                    "source": data.get("content_urls", {}).get("desktop", {}).get("page", f"https://{lang}.wikipedia.org/wiki/{slug}"),
                }
        except Exception:
            continue
    return None


def analyze_rom(rom_path: Path, fetch_web: bool = False) -> dict[str, Any]:
    inner_name, raw = read_rom_payload(rom_path)
    hdr = sniff_rom_header(inner_name, raw)

    crc_full = f"{zlib.crc32(raw) & 0xFFFFFFFF:08X}"
    sha1_full = hashlib.sha1(raw).hexdigest().upper()
    crcs = [crc_full]
    if hdr["has_snes_512_header"] and len(raw) > 512:
        crcs.append(f"{zlib.crc32(raw[512:]) & 0xFFFFFFFF:08X}")

    dat_plat, official_name = lookup_nointro_crc(crcs, hdr["detected_platform"])
    final_plat = dat_plat or hdr["detected_platform"] or "unknown"

    # Check PO.B.R.E. PT-BR catalog for exact CRC match
    pobre_matches = []
    try:
        cat = pobre.load_pobre_catalog()
        crc_upper = {c.upper() for c in crcs}
        for tr in cat:
            if any(c.upper() in crc_upper for c in (tr.get("crcs") or [])):
                pobre_matches.append({
                    "id": tr["id"],
                    "title": tr["title"],
                    "progress": tr.get("progress", ""),
                    "download_url": tr.get("download_url", ""),
                })
    except Exception:
        pass

    result: dict[str, Any] = {
        "input_file": str(rom_path),
        "inner_file": inner_name,
        "size_bytes": len(raw),
        "crc32": crc_full,
        "all_crc32": crcs,
        "sha1": sha1_full,
        "platform": final_plat,
        "detection_method": "no_intro_crc32" if official_name else hdr["confidence"],
        "header_title": hdr["header_title"],
        "game_code": hdr["game_code"],
        "official_name": official_name or hdr["header_title"] or rom_path.stem,
        "ptbr_translations": pobre_matches,
    }

    if fetch_web and result["official_name"]:
        en = fetch_wikipedia_summary(result["official_name"], "en")
        pt = fetch_wikipedia_summary(result["official_name"], "pt")
        result["wikipedia_en"] = en
        result["wikipedia_pt"] = pt

    return result


def backup_databases(sd_root: Path) -> Path:
    """Create a timestamped rollback snapshot of all Curator OS databases before any write."""
    from datetime import datetime
    ts = datetime.now().strftime("%Y%m%d_%H%M%S")
    bdir = STUDIO / "backups" / f"db_{ts}"
    bdir.mkdir(parents=True, exist_ok=True)
    for src in (
        STUDIO / "curator-data" / "catalog.tsv",
        STUDIO / "curator-data" / "collections.tsv",
        STUDIO / "curator-data" / "museum.tsv",
        STUDIO / "curator-data" / "curator.sqlite3",
        STUDIO / "curator-data" / "curator_extra.cdb",
        STUDIO / "curator-data" / "custom_games.json",
    ):
        if src.exists():
            shutil.copy2(src, bdir / src.name)
    sd_cur = sd_root / "frogui" / "curator"
    if sd_cur.exists():
        (bdir / "sd").mkdir(exist_ok=True)
        for fn in ("catalog.tsv", "collections.tsv", "museum.tsv", "curator_extra.cdb"):
            p = sd_cur / fn
            if p.exists():
                shutil.copy2(p, bdir / "sd" / fn)
    return bdir


def rollback_databases(backup_dir: Path, sd_root: Path) -> list[str]:
    """Restore Curator OS databases cleanly from a timestamped backup directory."""
    restored = []
    if not backup_dir.exists():
        raise FileNotFoundError(f"Backup directory not found: {backup_dir}")
    for fn in ("catalog.tsv", "collections.tsv", "museum.tsv", "curator.sqlite3", "curator_extra.cdb", "custom_games.json"):
        src = backup_dir / fn
        if src.exists():
            shutil.copy2(src, STUDIO / "curator-data" / fn)
            restored.append(f"Restored curator-data/{fn}")
            sd_dst = sd_root / "frogui" / "curator" / fn
            if fn in ("catalog.tsv", "collections.tsv", "museum.tsv", "curator_extra.cdb") and sd_dst.parent.exists():
                shutil.copy2(src, sd_dst)
                restored.append(f"Restored SD/{fn}")
    return restored


def reindex_all(sd_root: Path) -> dict[str, Any]:
    """Safe 1-command agentic reindex: timestamped backup -> curator_sync -> curator_store_v3 -> search index."""
    bdir = backup_databases(sd_root)
    actions = [f"Created rollback backup -> {bdir}"]
    r1 = subprocess.run(
        [sys.executable, str(STUDIO / "pipeline" / "curator_sync.py"), "--sd", str(sd_root)],
        capture_output=True, text=True,
    )
    if r1.returncode != 0:
        raise RuntimeError(f"curator_sync.py failed (backup safe at {bdir}): {r1.stderr or r1.stdout}")
    actions.append("Rebuilt catalog.tsv + collections.tsv + museum.tsv")
    r2 = subprocess.run(
        [sys.executable, str(STUDIO / "pipeline" / "curator_store_v3.py"), "--sd-root", str(sd_root)],
        capture_output=True, text=True,
    )
    if r2.returncode != 0:
        raise RuntimeError(f"curator_store_v3.py failed (backup safe at {bdir}): {r2.stderr or r2.stdout}")
    actions.append("Rebuilt binary curator_store.cdb3 + CSP1 sidecar packs")
    r3 = subprocess.run(
        [sys.executable, str(STUDIO / "tools" / "build_search_index.py"), "--sd-root", str(sd_root)],
        capture_output=True, text=True,
    )
    if r3.returncode != 0:
        raise RuntimeError(f"build_search_index.py failed (backup safe at {bdir}): {r3.stderr or r3.stdout}")
    actions.append("Rebuilt curator_search.idx + search_index.sqlite")
    return {"backup_dir": str(bdir), "actions": actions}


def map_rom_to_sd(info: dict[str, Any], sd_root: Path, apply_ptbr: bool = True) -> dict[str, Any]:
    """Install identified ROM into sd_root/roms/<platform>/, backup DBs, scrape cover, apply PT-BR, seed sidecar & reindex."""
    plat = info["platform"]
    if plat == "unknown":
        raise ValueError("Could not detect console platform for ROM")

    bdir = backup_databases(sd_root)
    actions = [f"Created rollback backup -> {bdir}"]

    src = Path(info["input_file"])
    clean_stem = re.sub(r'[<>:"/\\|?*]', "_", info["official_name"]).strip().rstrip(".")
    dst_dir = sd_root / "roms" / plat
    dst_dir.mkdir(parents=True, exist_ok=True)
    dst = dst_dir / f"{clean_stem}{src.suffix.lower()}"

    if src.resolve() != dst.resolve():
        shutil.copy2(src, dst)
    actions.append(f"Mapped ROM -> {dst}")

    # 1. Seed curator-data/custom_games.json automatically when --web fetched Wikipedia EN/PT context!
    if info.get("wikipedia_en") or info.get("wikipedia_pt"):
        cpath = STUDIO / "curator-data" / "custom_games.json"
        cdata = json.loads(cpath.read_text("utf-8")) if cpath.exists() else {"games": {}}
        games_dict = cdata.setdefault("games", {})
        base_title = re.sub(r"\s*\([^)]*\)", "", info["official_name"]).strip()
        entry = games_dict.setdefault(base_title, {})
        if info.get("wikipedia_en") and not entry.get("story_en"):
            s_en = info["wikipedia_en"]["summary"]
            entry["hook_en"] = s_en.split(".")[0][:185] + "."
            entry["story_en"] = s_en[:520]
            entry["sources"] = "Wikipedia"
        if info.get("wikipedia_pt") and not entry.get("story_pt"):
            s_pt = info["wikipedia_pt"]["summary"]
            entry["hook_pt"] = s_pt.split(".")[0][:185] + "."
            entry["story_pt"] = s_pt[:520]
            entry["sources"] = "Wikipedia (EN / PT-BR)"
        cpath.write_text(json.dumps(cdata, indent=2, ensure_ascii=False), encoding="utf-8")
        actions.append(f"Seeded sidecar metadata in curator-data/custom_games.json ({base_title})")

    # 2. Scrape box art via cli.py
    sc = subprocess.run(
        [sys.executable, str(STUDIO / "cli.py"), "scrape", "--root", str(sd_root), "--folders", plat, "--workers", "8"],
        capture_output=True, text=True,
    )
    if sc.returncode != 0:
        actions.append(f"Box art scrape warning (rc={sc.returncode}): {(sc.stderr or sc.stdout)[:160]}")
    else:
        actions.append("Checked/scraped Libretro box art")

    # 3. Apply top PT-BR patch if available
    if apply_ptbr and info.get("ptbr_translations"):
        best_tr = info["ptbr_translations"][0]
        try:
            pobre.download_and_apply_pobre_patch(
                best_tr["id"], dst, STUDIO / "backups" / "originals", mode="copy_ptbr"
            )
            actions.append(f"Applied PT-BR translation: {best_tr['title']}")
        except Exception as e:
            actions.append(f"PT-BR skipped: {e}")

    # 4. Reindex catalog.tsv + CDB3 + search index (fail-fast on error!)
    r1 = subprocess.run(
        [sys.executable, str(STUDIO / "pipeline" / "curator_sync.py"), "--sd", str(sd_root)],
        capture_output=True, text=True,
    )
    if r1.returncode != 0:
        raise RuntimeError(f"curator_sync.py failed (rc={r1.returncode}): {r1.stderr or r1.stdout}")
    r2 = subprocess.run(
        [sys.executable, str(STUDIO / "pipeline" / "curator_store_v3.py"), "--sd-root", str(sd_root)],
        capture_output=True, text=True,
    )
    if r2.returncode != 0:
        raise RuntimeError(f"curator_store_v3.py failed (rc={r2.returncode}): {r2.stderr or r2.stdout}")
    r3 = subprocess.run(
        [sys.executable, str(STUDIO / "tools" / "build_search_index.py"), "--sd-root", str(sd_root)],
        capture_output=True, text=True,
    )
    if r3.returncode != 0:
        raise RuntimeError(f"build_search_index.py failed (rc={r3.returncode}): {r3.stderr or r3.stdout}")
    actions.append("Reindexed catalog.tsv + curator_store.cdb3 + curator_search.idx")
    return {"mapped_path": str(dst), "backup_dir": str(bdir), "actions": actions}


def main() -> None:
    ap = argparse.ArgumentParser(description="ROM Scanner — Identify, enrich, backup & reindex ROMs for Curator OS")
    ap.add_argument("target", nargs="?", help="Path to a ROM file (.zip/.sfc/.gba/.md/.gb/.sms/.gg)")
    ap.add_argument("--web", action="store_true", help="Fetch verified Wikipedia EN/PT summary & seed sidecar")
    ap.add_argument("--apply", action="store_true", help="Backup DBs, copy/rename onto SD, scrape cover, patch PT-BR & reindex")
    ap.add_argument("--reindex", action="store_true", help="Backup DBs and reindex catalog.tsv + SQLite + binary CDB")
    ap.add_argument("--rollback", type=Path, help="Restore DBs from a backup directory (e.g. backups/db_20261210_103000)")
    ap.add_argument("--sd", default="/Volumes/R36HD", help="Target SD root (default: /Volumes/R36HD)")
    ap.add_argument("--json", action="store_true", help="Output machine-readable JSON")
    args = ap.parse_args()

    if args.rollback:
        restored = rollback_databases(args.rollback, Path(args.sd))
        print(json.dumps({"restored": restored}, indent=2) if args.json else "\n".join(restored))
        return

    if args.reindex:
        res = reindex_all(Path(args.sd))
        print(json.dumps(res, indent=2) if args.json else "\n".join(res["actions"]))
        return

    if not args.target:
        ap.error("Provide a ROM path, --reindex, or --rollback <backup_dir>")

    info = analyze_rom(Path(args.target), fetch_web=args.web)
    if args.apply:
        info["applied"] = map_rom_to_sd(info, Path(args.sd))

    if args.json:
        print(json.dumps(info, indent=2, ensure_ascii=False))
    else:
        print(f"ROM Scanner Analysis")
        print(f"  File:       {Path(info['input_file']).name} ({info['size_bytes']:,} bytes)")
        print(f"  Platform:   {info['platform']} (via {info['detection_method']})")
        print(f"  Official:   {info['official_name']}")
        if info["header_title"]:
            print(f"  Header:     {info['header_title']} {info['game_code']}")
        print(f"  CRC32/SHA1: {info['crc32']} / {info['sha1'][:16]}...")
        print(f"  PT-BR Hits: {len(info['ptbr_translations'])}")
        for t in info["ptbr_translations"][:3]:
            print(f"              - {t['title']} ({t['progress']})")
        if info.get("wikipedia_en"):
            print(f"  Wiki (EN):  {info['wikipedia_en']['summary'][:140]}...")
        if info.get("wikipedia_pt"):
            print(f"  Wiki (PT):  {info['wikipedia_pt']['summary'][:140]}...")
        if info.get("applied"):
            for a in info["applied"]["actions"]:
                print(f"  [APPLIED]   {a}")


if __name__ == "__main__":
    main()
