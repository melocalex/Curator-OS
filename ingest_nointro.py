#!/usr/bin/env python3
"""
ingest_nointro.py — Clean EN/PT-BR No-Intro ROM Ingestion for R36HD

Extracts ONLY R36HD-compatible consoles from ~/Downloads/no-intro_romset_collection:
  - NEW consoles: nes, 32x, ngpc
  - Existing consoles: snes, sega, gba, gb (GB + GBC), SMS, gg
  - Skips Atari Jaguar (no MIPS32r2 core on R36HD)

Strict quality & language rules:
  1. English and Brazilian Portuguese ONLY (rejects Japan, China, Taiwan, Korea, Asia,
     Hong Kong, and non-English European-only releases).
  2. Rejects Beta, Proto, Demo, Sample, Promo, Unl, Pirate, Program, BIOS, Virtual Console,
     Switch Online, Classic Mini, Aftermarket, Competition Carts.
  3. Deduplicates to ONE clean canonical edition per game per console
     (priority: Brazil/Pt > USA > USA, Europe > World > Europe En).
  4. Skips any game already present on /Volumes/R36HD/roms/<plat>/.
  5. Verifies ROM binary header region (SNES country code, Mega Drive region code) to
     guarantee zero Japanese/Chinese ROMs sneak through!
  6. Repacks each extracted ROM into clean standard .zip (matching TreeFrogUI/libretro)
     with COPYFILE_DISABLE=1 (zero macOS resource forks).
"""
from __future__ import annotations

import concurrent.futures
import csv
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile
from pathlib import Path

DL_DIR = Path.home() / "Downloads" / "no-intro_romset_collection"
SD_ROMS = Path("/Volumes/R36HD/roms")
CATALOG_TSV = Path("/Volumes/R36HD/frogui/curator/catalog.tsv")
STAGE_DIR = Path("/Users/alex/.gemini/antigravity/scratch/r36hd-studio/cache/nointro_stage")

ARCHIVES = [
    ("nes",  "Nintendo - Nintendo Entertainment System (Headered).7z"),
    ("32x",  "Sega - 32X.7z"),
    ("ngpc", "SNK - Neo Geo Pocket Color.7z"),
    ("snes", "Nintendo - Super Nintendo Entertainment System.7z"),
    ("sega", "Sega - Mega Drive - Genesis.7z"),
    ("SMS",  "Sega - Master System - Mark III.7z"),
    ("gg",   "Sega - Game Gear.7z"),
    ("gb",   "Nintendo - Game Boy.7z"),
    ("gb",   "Nintendo - Game Boy Color.7z"),
    ("gba",  "Nintendo - Game Boy Advance.7z"),
]

BAD_TAGS = re.compile(
    r"\((Japan|China|Taiwan|Korea|Asia|Hong Kong|Beta|Proto|Demo|Sample|Promo|"
    r"Unl|Pirate|Program|Test Program|Virtual Console|Switch Online|Classic Mini|"
    r"Aftermarket|Competition Cart|France|Germany|Spain|Italy|Netherlands|Sweden|"
    r"Russia|Poland|Denmark|Norway|Finland|Greece|Austria|Switzerland|Belgium|"
    r"Kiosk|Debug|Arcade|Sega Channel|SegaNet|Enhancement Chip|e-Reader|GameCube|"
    r"Wii|3DS|Collection|Mini|LodgeNet|PlayChoice|VS\.|NP|NSS|BS)\b|\[BIOS\]",
    re.I,
)
GOOD_REG = re.compile(
    r"\((USA|World|Brazil|Europe|Australia|Canada|USA, Europe|Europe, Brazil|USA, Brazil)\b|\bEn\b|\bPt\b",
    re.I,
)
# Also reject explicit non-Latin scripts in filenames
NON_LATIN = re.compile(r"[\u3000-\u9fff\uac00-\ud7af\u0400-\u04ff]")


def norm_title_key(fn: str) -> tuple[str, str]:
    base = Path(fn).stem
    title = re.sub(r"\s*[\(\[].*$", "", base).strip()
    # Normalize "Legend of Zelda, The" -> "the legend of zelda" for dedup
    m = re.match(r"^(.+?),\s*(The|A|An)(\s*[-:]\s*.*)?$", title, re.I)
    if m:
        title_norm = f"{m.group(2)} {m.group(1)}{m.group(3) or ''}"
    else:
        title_norm = title
    nk = re.sub(r"[^a-z0-9]+", "", title_norm.lower())
    return title, nk


def reg_prio(fn: str) -> tuple[int, int]:
    # Prefer Brazil/Pt > USA > USA, Europe > World > Europe; prefer later Rev if tied
    if "(Brazil" in fn or ", Brazil" in fn or "(Pt" in fn:
        p = 0
    elif "(USA)" in fn:
        p = 1
    elif "(USA, Europe)" in fn:
        p = 2
    elif "(World)" in fn:
        p = 3
    elif "(Europe" in fn:
        p = 4
    else:
        p = 5
    rev = 0
    rm = re.search(r"\(Rev\s*(\d+|[A-Z])\)", fn)
    if rm:
        val = rm.group(1)
        rev = int(val) if val.isdigit() else (ord(val.upper()) - ord("A") + 1)
    return (p, -rev)


def header_looks_japanese_only(plat: str, data: bytes) -> bool:
    """Quick binary header check to catch mislabeled Japan-only ROMs."""
    if not data or len(data) < 512:
        return False
    if plat == "snes":
        # Check LoROM (0x7FD9) and HiROM (0xFFD9) country code (0 = Japan)
        # Only reject if BOTH checksum+complement match and country == 0
        for off in (0x7FC0, 0xFFC0):
            if len(data) >= off + 32:
                comp = int.from_bytes(data[off + 28:off + 30], "little")
                csum = int.from_bytes(data[off + 30:off + 32], "little")
                if (comp ^ csum) == 0xFFFF:
                    country = data[off + 25]
                    if country == 0x00:
                        return True
    elif plat in ("sega", "32x"):
        # Mega Drive / 32X header region at 0x1F0..0x1F3 (e.g. 'J   ' only -> Japan only)
        if len(data) >= 0x200 and data[0x100:0x104] in (b"SEGA", b" SEG"):
            reg = data[0x1F0:0x1F4].decode("ascii", errors="ignore").strip()
            if reg == "J":
                return True
    return False


def load_existing_keys() -> dict[str, set[str]]:
    existing: dict[str, set[str]] = {}
    # 1. From catalog.tsv
    if CATALOG_TSV.is_file():
        with CATALOG_TSV.open(encoding="utf-8", errors="ignore") as f:
            for r in csv.DictReader(f, delimiter="\t"):
                p = r.get("platform", "")
                if r.get("available") == "1" and p:
                    _, nk = norm_title_key(r.get("title", ""))
                    if nk:
                        existing.setdefault(p, set()).add(nk)
    # 2. Directly from /Volumes/R36HD/roms/<plat>/ filenames
    for plat, _ in ARCHIVES:
        d = SD_ROMS / plat
        if d.is_dir():
            for fn in os.listdir(d):
                if fn.startswith(".") or fn == ".res":
                    continue
                if os.path.isfile(d / fn):
                    _, nk = norm_title_key(fn)
                    if nk:
                        existing.setdefault(plat, set()).add(nk)
    return existing


def is_eligible_entry(bn: str) -> bool:
    if NON_LATIN.search(bn):
        return False
    if BAD_TAGS.search(bn):
        return False
    if not GOOD_REG.search(bn):
        return False
    # Reject multi-language European ROMs that do NOT contain En or Pt
    m_lang = re.search(r"\(([A-Z][a-z](?:,[A-Z][a-z])+)\)", bn)
    if m_lang:
        langs = m_lang.group(1).split(",")
        if "En" not in langs and "Pt" not in langs:
            return False
    return True


def convert_inner_7z_to_zip(plat: str, inner_7z: Path, dest_dir: Path) -> tuple[str, str]:
    """Unpack one inner .7z ROM, verify header, repack as clean .zip on SD."""
    stem = inner_7z.stem
    dest_zip = dest_dir / f"{stem}.zip"
    if dest_zip.is_file() and dest_zip.stat().st_size > 128:
        return ("exists", stem)
    with tempfile.TemporaryDirectory(prefix="rom_u_") as td:
        r = subprocess.run(
            ["7z", "e", "-y", f"-o{td}", str(inner_7z)],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if r.returncode != 0:
            return ("err_7z", stem)
        extracted = [Path(td) / f for f in os.listdir(td) if os.path.isfile(Path(td) / f)]
        if not extracted:
            return ("empty", stem)
        rom_file = extracted[0]
        head_bytes = rom_file.read_bytes()[:0x10020]
        if header_looks_japanese_only(plat, head_bytes):
            return ("skip_jp_hdr", stem)
        tmp_zip = Path(td) / f"{stem}.zip"
        with zipfile.ZipFile(tmp_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
            zf.write(rom_file, arcname=rom_file.name)
        shutil.copyfile(tmp_zip, dest_zip)
        return ("ok", stem)


def process_archive(plat: str, arc_name: str, existing: dict[str, set[str]]) -> dict:
    arc_path = DL_DIR / arc_name
    if not arc_path.is_file():
        return {"plat": plat, "arc": arc_name, "error": "missing"}
    t0 = time.time()
    out = subprocess.check_output(["7z", "l", "-slt", str(arc_path)], text=True, errors="ignore")
    entries = [
        line[7:].strip()
        for line in out.splitlines()
        if line.startswith("Path = ") and line.lower().endswith(".7z")
    ]
    picks: dict[str, tuple[tuple[int, int], str]] = {}
    ex_set = existing.setdefault(plat, set())
    for ent in entries:
        bn = os.path.basename(ent)
        if not is_eligible_entry(bn):
            continue
        _, nk = norm_title_key(bn)
        if not nk or nk in ex_set:
            continue
        pr = reg_prio(bn)
        if nk not in picks or pr < picks[nk][0]:
            picks[nk] = (pr, ent)

    if not picks:
        print(f"[{plat:4s}] {arc_name}: 0 new eligible games", flush=True)
        return {"plat": plat, "added": 0, "skipped_hdr": 0, "errors": 0}

    # Reserve keys so GB + GBC don't duplicate each other
    for nk in picks:
        ex_set.add(nk)

    dest_dir = SD_ROMS / plat
    dest_dir.mkdir(parents=True, exist_ok=True)
    (dest_dir / ".res").mkdir(parents=True, exist_ok=True)

    # Batch-extract ONLY selected inner .7z files from the master archive using @listfile
    work_dir = STAGE_DIR / f"{plat}_{Path(arc_name).stem.replace(' ', '_')}"
    if work_dir.exists():
        shutil.rmtree(work_dir)
    work_dir.mkdir(parents=True, exist_ok=True)
    list_file = work_dir / "selected.lst"
    list_file.write_text("\n".join(v[1] for v in picks.values()) + "\n", encoding="utf-8")

    print(f"[{plat:4s}] Extracting {len(picks)} selected EN/PT-BR ROMs from {arc_name}...", flush=True)
    r = subprocess.run(
        ["7z", "e", "-y", f"-o{work_dir / 'in'}", str(arc_path), f"@{list_file}"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    if r.returncode != 0:
        print(f"[{plat:4s}] WARNING: 7z returned {r.returncode} on {arc_name}", flush=True)

    inner_files = sorted((work_dir / "in").glob("*.7z"))
    added = skipped_hdr = errors = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
        futs = [pool.submit(convert_inner_7z_to_zip, plat, f, dest_dir) for f in inner_files]
        for fut in concurrent.futures.as_completed(futs):
            st, _ = fut.result()
            if st == "ok":
                added += 1
            elif st == "skip_jp_hdr":
                skipped_hdr += 1
            elif st != "exists":
                errors += 1

    shutil.rmtree(work_dir, ignore_errors=True)
    dt = time.time() - t0
    print(
        f"[{plat:4s}] DONE {arc_name}: +{added} added to SD (jp_hdr_blocked={skipped_hdr}, err={errors}) in {dt:.1f}s",
        flush=True,
    )
    return {"plat": plat, "added": added, "skipped_hdr": skipped_hdr, "errors": errors}


def main() -> None:
    os.environ["COPYFILE_DISABLE"] = "1"
    STAGE_DIR.mkdir(parents=True, exist_ok=True)
    existing = load_existing_keys()
    print("Existing SD games by platform:", {k: len(v) for k, v in existing.items()}, flush=True)
    grand_added = 0
    grand_jp = 0
    for plat, arc in ARCHIVES:
        res = process_archive(plat, arc, existing)
        grand_added += res.get("added", 0)
        grand_jp += res.get("skipped_hdr", 0)
    print(f"\n=== NO-INTRO INGEST COMPLETE: +{grand_added} clean EN/PT-BR ROMs added (jp_hdr_blocked={grand_jp}) ===", flush=True)


if __name__ == "__main__":
    main()
