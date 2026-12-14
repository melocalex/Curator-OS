#!/usr/bin/env python3
"""
tools/harvest_screenshots.py — Curator OS v6.1 Screenshot Harvester, Deduplicator & R565 Baker.

Resumable, bounded-concurrency pipeline that harvests up to 4 verified, distinct gameplay/title/menu
screenshots per game across all 9 Curator OS console platforms:
  snes, sega, gba, gb, SMS, gg, nes, 32x, ngpc

Sources (strict exact-platform matching — NEVER cross-platform, NEVER box art covers):
  0. Existing verified galleries in curator-data/gallery_manifest.json (all 1,358 preserved!)
  1. Libretro Thumbnails (Named_Snaps + Named_Titles) via cached per-system git tree index
  2. LaunchBox GamesDB (Metadata.zip XML index: Screenshot - Gameplay / Game Title / Game Select /
     Game Over / High Scores) — exact platform filter only
  3. Headless macOS Libretro core emulation fallback for games with 0 online screenshots whose
     ROM exists locally on disk (isolated subprocess per ROM, title + gameplay frame capture)

Outputs:
  - SQLite checkpoint:  cache/screenshot_harvester/progress.sqlite3
  - Raw screenshots:    cache/screenshot_harvester/raw/<platform>/<game_id>_<idx>.<ext>
  - Native .r565 baked: /tmp/r36hd_sd/frogui/curator/r565/gal_t/<gid_safe>_<k>.r565 (160x150)
                        /tmp/r36hd_sd/frogui/curator/r565/gal_f/<gid_safe>_<k>.r565 (560x344)
  - Updated manifest:   cache/screenshot_harvester/gallery_manifest_v61.json
  - Summary report:     cache/screenshot_harvester/report_v61.json
"""
from __future__ import annotations

import argparse
import collections
import concurrent.futures
import csv
import ctypes
import hashlib
import json
import os
import re
import shutil
import sqlite3
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
import zipfile
import zlib
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parent.parent
DATA_DIR = REPO / "curator-data"
CATALOG_TSV = DATA_DIR / "catalog.tsv"
ORIG_MANIFEST = DATA_DIR / "gallery_manifest.json"
LEGACY_GAL_DIR = REPO / "gallery"
BAKE_BIN = REPO / "build" / "bake_r565"

CACHE_ROOT = REPO / "cache" / "screenshot_harvester"
INDEX_DIR = CACHE_ROOT / "indexes"
RAW_DIR = CACHE_ROOT / "raw"
CORES_MACOS_DIR = CACHE_ROOT / "cores_macos"
DB_PATH = CACHE_ROOT / "progress.sqlite3"
OUT_MANIFEST = CACHE_ROOT / "gallery_manifest_v61.json"
OUT_REPORT = CACHE_ROOT / "report_v61.json"

SD_R565_ROOT = Path("/tmp/r36hd_sd/frogui/curator/r565")
GAL_T_DIR = SD_R565_ROOT / "gal_t"
GAL_F_DIR = SD_R565_ROOT / "gal_f"

ROM_SEARCH_ROOTS: dict[str, list[Path]] = {
    "snes": [
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "SFC",
        Path("/tmp/r36hd_sd/roms/snes"),
    ],
    "sega": [
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "MD",
        Path("/tmp/r36hd_sd/roms/sega"),
    ],
    "gba": [
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "GBA",
        Path("/tmp/r36hd_sd/roms/gba"),
    ],
    "gb": [
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "GBC",
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "GB",
        Path("/tmp/r36hd_sd/roms/gb"),
    ],
    "SMS": [
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "SMS",
        Path("/tmp/r36hd_sd/roms/SMS"),
    ],
    "gg": [
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "GG",
        Path("/tmp/r36hd_sd/roms/gg"),
    ],
    "nes": [
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "FC",
        Path(os.environ.get("CURATOR_STOCK_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "stock-system"))) / "roms",
        Path("/tmp/r36hd_sd/roms/nes"),
    ],
    "32x": [
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "32X",
        Path("/tmp/r36hd_sd/roms/32x"),
    ],
    "ngpc": [
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "NGPC",
        Path("/tmp/r36hd_sd/roms/ngpc"),
    ],
}

CONSOLES = ("snes", "sega", "gba", "gb", "SMS", "gg", "nes", "32x", "ngpc")

PLAT_TO_LIBRETRO: dict[str, list[str]] = {
    "snes": ["Nintendo_-_Super_Nintendo_Entertainment_System"],
    "sega": ["Sega_-_Mega_Drive_-_Genesis"],
    "gba":  ["Nintendo_-_Game_Boy_Advance"],
    "gb":   ["Nintendo_-_Game_Boy_Color", "Nintendo_-_Game_Boy"],
    "SMS":  ["Sega_-_Master_System_-_Mark_III"],
    "gg":   ["Sega_-_Game_Gear"],
    "nes":  ["Nintendo_-_Nintendo_Entertainment_System"],
    "32x":  ["Sega_-_32X"],
    "ngpc": ["SNK_-_Neo_Geo_Pocket_Color", "SNK_-_Neo_Geo_Pocket"],
}

PLAT_TO_LAUNCHBOX: dict[str, list[str]] = {
    "snes": ["Super Nintendo Entertainment System"],
    "sega": ["Sega Genesis"],
    "gba":  ["Nintendo Game Boy Advance"],
    "gb":   ["Nintendo Game Boy Color", "Nintendo Game Boy"],
    "SMS":  ["Sega Master System"],
    "gg":   ["Sega Game Gear"],
    "nes":  ["Nintendo Entertainment System"],
    "32x":  ["Sega 32X"],
    "ngpc": ["SNK Neo Geo Pocket Color", "SNK Neo Geo Pocket"],
}

PLAT_NAME_EN: dict[str, str] = {
    "snes": "Super Nintendo",
    "sega": "Mega Drive / Genesis",
    "gba":  "Game Boy Advance",
    "gb":   "Game Boy / Color",
    "SMS":  "Master System",
    "gg":   "Game Gear",
    "nes":  "NES",
    "32x":  "Sega 32X",
    "ngpc": "Neo Geo Pocket Color",
}

PLAT_NAME_PT: dict[str, str] = {
    "snes": "Super Nintendo",
    "sega": "Mega Drive",
    "gba":  "Game Boy Advance",
    "gb":   "Game Boy / Color",
    "SMS":  "Master System",
    "gg":   "Game Gear",
    "nes":  "Nintendinho (NES)",
    "32x":  "Sega 32X",
    "ngpc": "Neo Geo Pocket Color",
}

PLAT_TO_CORE_DYLIB: dict[str, str] = {
    "snes": "snes9x2005_plus_libretro.dylib",
    "sega": "genesis_plus_gx_libretro.dylib",
    "gba":  "gpsp_libretro.dylib",
    "gb":   "gambatte_libretro.dylib",
    "SMS":  "gearsystem_libretro.dylib",
    "gg":   "gearsystem_libretro.dylib",
    "nes":  "fceumm_libretro.dylib",
    "32x":  "picodrive_libretro.dylib",
    "ngpc": "race_libretro.dylib",
}

LB_ALLOWED_TYPES: dict[str, tuple[int, str, int]] = {
    # LaunchBox Type -> (curator kind, shot_type, priority)
    "Screenshot - Gameplay":    (1, "gameplay", 0),
    "Screenshot - Game Title":  (2, "title",    1),
    "Screenshot - Game Select": (3, "menu",     2),
    "Screenshot - High Scores": (3, "menu",     3),
    "Screenshot - Game Over":   (3, "menu",     4),
}

UA_HEADERS = {
    "User-Agent": "CuratorOS-ScreenshotHarvester/6.1 (+https://github.com/melocalex/Curator-OS)",
    "Accept": "image/png,image/jpeg,image/*,*/*;q=0.8",
}

ROM_EXTS = {
    ".zip", ".sfc", ".smc", ".md", ".gen", ".bin", ".smd", ".gba",
    ".gb", ".gbc", ".sms", ".gg", ".nes", ".32x", ".ngc", ".ngp",
}

ROMAN_MAP = {
    "ii": "2", "iii": "3", "iv": "4", "vi": "6", "vii": "7",
    "viii": "8", "ix": "9", "xi": "11", "xii": "12",
}


# ---------------------------------------------------------------------------
# Normalization & Matching Utilities
# ---------------------------------------------------------------------------

def safe_gid(gid: str) -> str:
    return re.sub(r"[^A-Za-z0-9_.-]+", "_", gid)[:64]


def libretro_sanitize(name: str) -> str:
    return re.sub(r'[&*/:`<>?\\|"]', "_", name)


def strip_rom_ext(name: str) -> str:
    base = Path(name).name
    # Strip double extensions like .sfc.zip
    for _ in range(2):
        low = base.lower()
        stripped = False
        for ext in (".zip", ".7z", ".png", ".jpg", ".jpeg", ".sfc", ".smc", ".md", ".gen",
                    ".bin", ".smd", ".gba", ".gb", ".gbc", ".sms", ".gg", ".nes", ".32x", ".ngc", ".ngp"):
            if low.endswith(ext):
                base = base[: -len(ext)]
                stripped = True
                break
        if not stripped:
            break
    return base.strip()


def fold_ascii(s: str) -> str:
    s = unicodedata.normalize("NFKD", s or "")
    return "".join(ch for ch in s if not unicodedata.combining(ch))


def reorder_trailing_article(s: str) -> str:
    # Handle "Amazing Spider-Man, The - Web of Fire" -> "The Amazing Spider-Man - Web of Fire"
    # and "7th Saga, The" or "7th Saga- The" -> "The 7th Saga"
    s = re.sub(r"^(.+?),\s*(The|A|An)(\s*[-:]\s*.*)?$", lambda m: f"{m.group(2)} {m.group(1)}{m.group(3) or ''}", s, flags=re.I)
    s = re.sub(r"^(.+?)-\s*(The)$", r"\2 \1", s, flags=re.I)
    return s


def norm_title(s: str, *, strip_parens: bool = True, drop_article: bool = False,
               roman_to_arabic: bool = False, compact: bool = False) -> str:
    s = fold_ascii(s)
    if strip_parens:
        s = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", s)
    s = reorder_trailing_article(s.strip())
    s = s.lower()
    s = s.replace("&", " and ")
    s = re.sub(r"['’`]", "", s)
    s = re.sub(r"[^a-z0-9]+", " ", s).strip()
    if roman_to_arabic and s:
        toks = [ROMAN_MAP.get(t, t) for t in s.split()]
        s = " ".join(toks)
    if drop_article:
        s = re.sub(r"^(the|a|an)\s+", "", s).strip()
    if compact:
        s = s.replace(" ", "")
    return s


def title_keys(s: str) -> list[str]:
    """Generate ordered normalized lookup keys from strictest to softest (supports No-Intro '~' dual titles)."""
    if not s:
        return []
    parts = [s]
    if "~" in s:
        parts.extend(p.strip() for p in s.split("~") if p.strip())
    out = []
    for part in parts:
        k1 = norm_title(part, strip_parens=True, drop_article=False, roman_to_arabic=False)
        k2 = norm_title(part, strip_parens=True, drop_article=True, roman_to_arabic=False)
        k3 = norm_title(part, strip_parens=True, drop_article=True, roman_to_arabic=True)
        k4 = norm_title(part, strip_parens=True, drop_article=True, roman_to_arabic=True, compact=True)
        for k in (k1, k2, k3, k4):
            if k and len(k) >= 2 and k not in out:
                out.append(k)
    return out


def region_score(filename: str, pref_region: str = "") -> int:
    fn = filename.lower()
    pref = (pref_region or "").lower()
    sc = 0
    if pref and f"({pref}" in fn:
        sc -= 20
    if "(usa)" in fn:
        sc += 0
    elif "(usa," in fn or ", usa)" in fn or "(world)" in fn:
        sc += 2
    elif "(europe)" in fn or "(europe," in fn:
        sc += 4
    elif "(brazil)" in fn:
        sc += 6
    elif "(japan)" in fn and "(en" in fn:
        sc += 8
    elif "(japan)" in fn:
        sc += 12
    else:
        sc += 15
    # Penalize betas/protos/demos/samples/pirates/hacks
    for bad in ("(beta", "(proto", "(sample", "(demo", "(pirate", "(unl)", "(virtual console", "(switch online"):
        if bad in fn:
            sc += 30
    return sc


def hamming64(h1: str, h2: str) -> int:
    try:
        return (int(h1, 16) ^ int(h2, 16)).bit_count()
    except Exception:
        return 64


def is_blank_ahash(h: str) -> bool:
    if not h or len(h) != 16:
        return True
    hl = h.lower()
    return hl in ("0000000000000000", "ffffffffffffffff")


def detect_img_ext(data: bytes) -> str | None:
    if len(data) < 24:
        return None
    if data[:8] == b"\x89PNG\r\n\x1a\n":
        return ".png"
    if data[:3] == b"\xff\xd8\xff":
        return ".jpg"
    if data[:6] in (b"GIF87a", b"GIF89a"):
        return ".gif"
    if data[:2] == b"BM":
        return ".bmp"
    return None


def make_captions(kind: int, shot_type: str, plat: str, idx_1based: int) -> tuple[str, str]:
    pen = PLAT_NAME_EN.get(plat, plat.upper())
    ppt = PLAT_NAME_PT.get(plat, plat.upper())
    if kind == 2 or shot_type == "title":
        return (f"Original title screen ({pen})", f"Tela de título original ({ppt})")
    if kind == 3 or shot_type == "menu":
        return (f"Menu or select screen ({pen})", f"Tela de menu ou seleção ({ppt})")
    if idx_1based == 1:
        return (f"In-game action scene ({pen})", f"Cena de jogabilidade ({ppt})")
    return (f"Gameplay scene #{idx_1based} ({pen})", f"Cena de gameplay #{idx_1based} ({ppt})")


# ---------------------------------------------------------------------------
# Phase 1: Index Building (Libretro Git Trees + LaunchBox Metadata.zip + Local ROMs)
# ---------------------------------------------------------------------------

def fetch_libretro_repo_tree(repo: str) -> dict[str, list[str]]:
    tmp_dir = INDEX_DIR / f"_git_{repo}"
    if tmp_dir.exists():
        shutil.rmtree(tmp_dir, ignore_errors=True)
    url = f"https://github.com/libretro-thumbnails/{repo}.git"
    try:
        subprocess.run(
            ["git", "clone", "--quiet", "--bare", "--filter=blob:none", "--depth=1", url, str(tmp_dir)],
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=120,
        )
        res = subprocess.run(
            ["git", f"--git-dir={tmp_dir}", "ls-tree", "-r", "--name-only", "HEAD", "Named_Snaps", "Named_Titles"],
            check=True, capture_output=True, text=True, timeout=60,
        )
        snaps: list[str] = []
        titles: list[str] = []
        for line in res.stdout.splitlines():
            line = line.strip()
            if not line.lower().endswith(".png"):
                continue
            if line.startswith("Named_Snaps/"):
                snaps.append(line[len("Named_Snaps/"):])
            elif line.startswith("Named_Titles/"):
                titles.append(line[len("Named_Titles/"):])
        return {"snaps": snaps, "titles": titles}
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


def build_libretro_index(force: bool = False) -> dict[str, dict[str, list[str]]]:
    idx_path = INDEX_DIR / "libretro_trees.json"
    if idx_path.is_file() and not force:
        return json.loads(idx_path.read_text("utf-8"))
    INDEX_DIR.mkdir(parents=True, exist_ok=True)
    repos = sorted({r for rs in PLAT_TO_LIBRETRO.values() for r in rs})
    print(f"[index] Fetching Libretro Thumbnails trees for {len(repos)} repos (blobless git)...", flush=True)
    out: dict[str, dict[str, list[str]]] = {}
    t0 = time.time()
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:
        futs = {ex.submit(fetch_libretro_repo_tree, r): r for r in repos}
        for fut in concurrent.futures.as_completed(futs):
            repo = futs[fut]
            try:
                tree = fut.result()
                out[repo] = tree
                print(f"  [libretro] {repo}: {len(tree['snaps'])} snaps, {len(tree['titles'])} titles", flush=True)
            except Exception as e:
                print(f"  [libretro] ERROR {repo}: {e}", flush=True)
                out[repo] = {"snaps": [], "titles": []}
    idx_path.write_text(json.dumps(out, ensure_ascii=False), encoding="utf-8")
    print(f"[index] Saved {idx_path} in {time.time() - t0:.1f}s", flush=True)
    return out


def build_launchbox_index(force: bool = False) -> dict[str, Any]:
    idx_path = INDEX_DIR / "launchbox_screens.json"
    if idx_path.is_file() and not force:
        return json.loads(idx_path.read_text("utf-8"))
    INDEX_DIR.mkdir(parents=True, exist_ok=True)
    zip_path = INDEX_DIR / "Metadata.zip"
    if not zip_path.is_file() or zip_path.stat().st_size < 10_000_000:
        print("[index] Downloading LaunchBox Metadata.zip...", flush=True)
        subprocess.run(
            ["curl", "-L", "-sS", "-o", str(zip_path), "https://gamesdb.launchbox-app.com/Metadata.zip"],
            check=True, timeout=300,
        )

    wanted_lb_plats: dict[str, str] = {}
    for plat, lb_names in PLAT_TO_LAUNCHBOX.items():
        for lbn in lb_names:
            wanted_lb_plats[lbn] = plat

    print("[index] Streaming LaunchBox Metadata.xml for our 9 console platforms...", flush=True)
    t0 = time.time()
    dbid_to_game: dict[str, dict[str, Any]] = {}
    alt_names_by_dbid: dict[str, list[str]] = collections.defaultdict(list)
    imgs_by_dbid: dict[str, list[list[Any]]] = collections.defaultdict(list)

    with zipfile.ZipFile(zip_path) as zf:
        with zf.open("Metadata.xml") as f:
            for _ev, elem in ET.iterparse(f, events=("end",)):
                tag = elem.tag
                if tag == "Game":
                    lb_plat = elem.findtext("Platform", "")
                    if lb_plat in wanted_lb_plats:
                        dbid = elem.findtext("DatabaseID", "")
                        name = elem.findtext("Name", "")
                        if dbid and name:
                            dbid_to_game[dbid] = {
                                "plat": wanted_lb_plats[lb_plat],
                                "lb_plat": lb_plat,
                                "name": name,
                            }
                    elem.clear()
                elif tag == "GameAlternateName":
                    dbid = elem.findtext("DatabaseID", "")
                    alt = elem.findtext("AlternateName", "")
                    if dbid and alt and dbid in dbid_to_game:
                        alt_names_by_dbid[dbid].append(alt)
                    elem.clear()
                elif tag == "GameImage":
                    dbid = elem.findtext("DatabaseID", "")
                    if dbid in dbid_to_game:
                        itype = elem.findtext("Type", "")
                        if itype in LB_ALLOWED_TYPES:
                            fn = elem.findtext("FileName", "")
                            reg = elem.findtext("Region", "") or ""
                            if fn:
                                kind, stype, prio = LB_ALLOWED_TYPES[itype]
                                imgs_by_dbid[dbid].append([fn, kind, stype, prio, reg])
                    elem.clear()

    # Pack compact per-platform list of games that actually have >=1 screenshot
    by_plat: dict[str, list[dict[str, Any]]] = {p: [] for p in CONSOLES}
    total_imgs = 0
    for dbid, info in dbid_to_game.items():
        imgs = imgs_by_dbid.get(dbid)
        if not imgs:
            continue
        # Sort images: gameplay first, then title, then menu; USA/World region preference
        imgs.sort(key=lambda x: (
            x[3],
            0 if "north america" in x[4].lower() or "united states" in x[4].lower() or "world" in x[4].lower()
            else (1 if "europe" in x[4].lower() else (2 if not x[4] else 3)),
            x[0],
        ))
        # Cap stored URLs per LaunchBox game to 8 (enough to pick 4 distinct after dedup)
        # Ensure we keep at least 1 title + up to 5 gameplay + up to 2 menu
        gp = [x for x in imgs if x[2] == "gameplay"][:5]
        ti = [x for x in imgs if x[2] == "title"][:2]
        mn = [x for x in imgs if x[2] == "menu"][:2]
        picked = gp + ti + mn
        total_imgs += len(picked)
        by_plat[info["plat"]].append({
            "dbid": dbid,
            "lb_plat": info["lb_plat"],
            "name": info["name"],
            "alts": alt_names_by_dbid.get(dbid, []),
            "imgs": [[x[0], x[1], x[2]] for x in picked],
        })

    out = {"by_plat": by_plat}
    idx_path.write_text(json.dumps(out, ensure_ascii=False), encoding="utf-8")
    total_games = sum(len(v) for v in by_plat.values())
    print(f"[index] Parsed LaunchBox in {time.time() - t0:.1f}s: {total_games} games, {total_imgs} screenshots across 9 platforms", flush=True)
    return out


def build_local_roms_index() -> dict[str, list[str]]:
    idx_path = INDEX_DIR / "local_roms.json"
    INDEX_DIR.mkdir(parents=True, exist_ok=True)
    out: dict[str, list[str]] = {p: [] for p in CONSOLES}
    for plat, dirs in ROM_SEARCH_ROOTS.items():
        seen: set[str] = set()
        for d in dirs:
            if not d.is_dir():
                continue
            for p in sorted(d.iterdir()):
                if p.is_file() and p.suffix.lower() in ROM_EXTS and not p.name.startswith("."):
                    sp = str(p)
                    if sp not in seen:
                        seen.add(sp)
                        out[plat].append(sp)
    idx_path.write_text(json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8")
    return out


# ---------------------------------------------------------------------------
# Fast In-Memory Matchers (Strict Platform Separation!)
# ---------------------------------------------------------------------------

class LibretroMatcher:
    def __init__(self, lr_trees: dict[str, dict[str, list[str]]]):
        # Per catalog platform -> exact sanitized stem map & norm-key map for snaps and titles
        self.exact_snaps: dict[str, dict[str, list[tuple[str, str]]]] = {}
        self.exact_titles: dict[str, dict[str, list[tuple[str, str]]]] = {}
        self.norm_snaps: dict[str, dict[str, list[tuple[str, str]]]] = {}
        self.norm_titles: dict[str, dict[str, list[tuple[str, str]]]] = {}

        for plat, repos in PLAT_TO_LIBRETRO.items():
            es: dict[str, list[tuple[str, str]]] = collections.defaultdict(list)
            et: dict[str, list[tuple[str, str]]] = collections.defaultdict(list)
            ns: dict[str, list[tuple[str, str]]] = collections.defaultdict(list)
            nt: dict[str, list[tuple[str, str]]] = collections.defaultdict(list)
            for repo in repos:
                tree = lr_trees.get(repo, {})
                for fn in tree.get("snaps", []):
                    stem = strip_rom_ext(fn).lower()
                    es[stem].append((repo, fn))
                    for k in title_keys(fn):
                        ns[k].append((repo, fn))
                for fn in tree.get("titles", []):
                    stem = strip_rom_ext(fn).lower()
                    et[stem].append((repo, fn))
                    for k in title_keys(fn):
                        nt[k].append((repo, fn))
            self.exact_snaps[plat] = es
            self.exact_titles[plat] = et
            self.norm_snaps[plat] = ns
            self.norm_titles[plat] = nt

    def _pick(self, cands: list[tuple[str, str]], pref_region: str, prefer_gbc: bool | None) -> tuple[str, str]:
        def score(item: tuple[str, str]) -> tuple[int, int, str]:
            repo, fn = item
            sub_pen = 0
            if prefer_gbc is True and repo == "Nintendo_-_Game_Boy":
                sub_pen = 10
            elif prefer_gbc is False and repo == "Nintendo_-_Game_Boy_Color":
                sub_pen = 10
            return (sub_pen, region_score(fn, pref_region), fn)
        return min(cands, key=score)

    def match(self, g: dict[str, str]) -> dict[str, tuple[str, str]]:
        """Return {'snap': (repo, fn), 'title': (repo, fn)} (either or both may be present)."""
        plat = g["platform"]
        if plat not in PLAT_TO_LIBRETRO:
            return {}
        orig_path = g.get("orig_path") or ""
        ptbr_path = g.get("ptbr_path") or ""
        title = g.get("title") or ""
        aliases = [a.strip() for a in (g.get("aliases") or "").split("|") if a.strip()]
        pref_region = g.get("ed_orig") or ""

        prefer_gbc: bool | None = None
        if plat == "gb":
            lowp = (orig_path + " " + title).lower()
            if ".gbc" in lowp or "color" in lowp or "(gb compatible)" in lowp or " dx" in lowp:
                prefer_gbc = True
            elif ".gb" in lowp:
                prefer_gbc = False

        res: dict[str, tuple[str, str]] = {}
        stems_to_try = []
        if orig_path:
            st = strip_rom_ext(orig_path)
            stems_to_try.append(libretro_sanitize(st).lower())
            stems_to_try.append(st.lower())

        for kind_name, exact_map, norm_map in (
            ("snap", self.exact_snaps[plat], self.norm_snaps[plat]),
            ("title", self.exact_titles[plat], self.norm_titles[plat]),
        ):
            # 1. Exact No-Intro stem match
            found = None
            for st in stems_to_try:
                cands = exact_map.get(st)
                if cands:
                    found = self._pick(cands, pref_region, prefer_gbc)
                    break
            # 2. Normalized key match on orig_path stem, title, ptbr_path stem, aliases
            if not found:
                sources = []
                if orig_path:
                    sources.append(strip_rom_ext(orig_path))
                if title:
                    sources.append(title)
                if ptbr_path:
                    sources.append(strip_rom_ext(ptbr_path))
                sources.extend(aliases)
                for src in sources:
                    for k in title_keys(src):
                        cands = norm_map.get(k)
                        if cands:
                            found = self._pick(cands, pref_region, prefer_gbc)
                            break
                    if found:
                        break
            if found:
                res[kind_name] = found
        return res


class LaunchBoxMatcher:
    def __init__(self, lb_data: dict[str, Any]):
        self.by_plat_key: dict[str, dict[str, list[dict[str, Any]]]] = {}
        for plat, entries in lb_data.get("by_plat", {}).items():
            kmap: dict[str, list[dict[str, Any]]] = collections.defaultdict(list)
            for e in entries:
                seen_k: set[str] = set()
                for nm in [e["name"]] + e.get("alts", []):
                    for k in title_keys(nm):
                        if k not in seen_k:
                            seen_k.add(k)
                            kmap[k].append(e)
            self.by_plat_key[plat] = kmap

    def match(self, g: dict[str, str]) -> list[list[Any]]:
        plat = g["platform"]
        kmap = self.by_plat_key.get(plat)
        if not kmap:
            return []
        orig_path = g.get("orig_path") or ""
        title = g.get("title") or ""
        ptbr_path = g.get("ptbr_path") or ""
        aliases = [a.strip() for a in (g.get("aliases") or "").split("|") if a.strip()]

        prefer_gbc: bool | None = None
        if plat == "gb":
            lowp = (orig_path + " " + title).lower()
            if ".gbc" in lowp or "color" in lowp or " dx" in lowp:
                prefer_gbc = True
            elif ".gb" in lowp:
                prefer_gbc = False

        sources = []
        if title:
            sources.append(title)
        if orig_path:
            sources.append(strip_rom_ext(orig_path))
        if ptbr_path:
            sources.append(strip_rom_ext(ptbr_path))
        sources.extend(aliases)

        for src in sources:
            for k in title_keys(src):
                cands = kmap.get(k)
                if cands:
                    def score(e: dict[str, Any]) -> tuple[int, int, int]:
                        sub_pen = 0
                        if prefer_gbc is True and e["lb_plat"] == "Nintendo Game Boy":
                            sub_pen = 10
                        elif prefer_gbc is False and e["lb_plat"] == "Nintendo Game Boy Color":
                            sub_pen = 10
                        exact_name = 0 if norm_title(e["name"]) == norm_title(src) else 1
                        return (sub_pen, exact_name, -len(e["imgs"]))
                    best = min(cands, key=score)
                    return best["imgs"]
        return []


class LocalRomMatcher:
    def __init__(self, roms_by_plat: dict[str, list[str]]):
        self.exact: dict[str, dict[str, str]] = {}
        self.norm: dict[str, dict[str, list[str]]] = {}
        for plat, paths in roms_by_plat.items():
            em: dict[str, str] = {}
            nm: dict[str, list[str]] = collections.defaultdict(list)
            for p in paths:
                fn = Path(p).name
                em[fn.lower()] = p
                em[strip_rom_ext(fn).lower()] = p
                for k in title_keys(fn):
                    nm[k].append(p)
            self.exact[plat] = em
            self.norm[plat] = nm

    def match(self, g: dict[str, str]) -> str | None:
        plat = g["platform"]
        if plat not in self.exact:
            return None
        for col in ("orig_path", "ptbr_path"):
            rp = g.get(col) or ""
            if not rp:
                continue
            bn = Path(rp).name.lower()
            if bn in self.exact[plat]:
                return self.exact[plat][bn]
            st = strip_rom_ext(rp).lower()
            if st in self.exact[plat]:
                return self.exact[plat][st]
        for src in (strip_rom_ext(g.get("orig_path") or ""), g.get("title") or ""):
            for k in title_keys(src):
                cands = self.norm[plat].get(k)
                if cands:
                    return min(cands, key=lambda p: region_score(Path(p).name, g.get("ed_orig") or ""))
        return None


# ---------------------------------------------------------------------------
# SQLite Checkpoint DB
# ---------------------------------------------------------------------------

def open_db() -> sqlite3.Connection:
    CACHE_ROOT.mkdir(parents=True, exist_ok=True)
    conn = sqlite3.connect(str(DB_PATH), timeout=60.0)
    conn.execute("PRAGMA journal_mode=WAL;")
    conn.execute("PRAGMA synchronous=NORMAL;")
    conn.executescript("""
        CREATE TABLE IF NOT EXISTS downloads (
            url TEXT PRIMARY KEY,
            status TEXT NOT NULL,
            raw_path TEXT,
            size_bytes INTEGER DEFAULT 0,
            ahash TEXT,
            w INTEGER DEFAULT 0,
            h INTEGER DEFAULT 0,
            error TEXT,
            updated_at REAL
        );
        CREATE TABLE IF NOT EXISTS game_shots (
            game_id TEXT NOT NULL,
            slot_idx INTEGER NOT NULL,
            raw_path TEXT NOT NULL,
            source TEXT NOT NULL,
            source_url TEXT,
            kind INTEGER NOT NULL,
            shot_type TEXT NOT NULL,
            cap_en TEXT NOT NULL,
            cap_pt TEXT NOT NULL,
            platform TEXT NOT NULL,
            ahash TEXT NOT NULL,
            gal_t_path TEXT,
            gal_f_path TEXT,
            baked INTEGER DEFAULT 0,
            PRIMARY KEY (game_id, slot_idx)
        );
        CREATE TABLE IF NOT EXISTS game_status (
            game_id TEXT PRIMARY KEY,
            platform TEXT NOT NULL,
            status TEXT NOT NULL,
            shot_count INTEGER DEFAULT 0,
            method TEXT,
            updated_at REAL
        );
    """)
    conn.commit()
    return conn


# ---------------------------------------------------------------------------
# C Baker Wrapper (build/bake_r565) — Fast aHash & Native .r565 Generation
# ---------------------------------------------------------------------------

def run_bake_batch(jobs: list[tuple[str, str, int, int]]) -> dict[str, tuple[str, int, int, str]]:
    """Run build/bake_r565 on a batch of (src, dst, max_w, max_h).
    Pass negative max_w to always compute and return 64-bit aHash.
    Returns {dst: (status, w, h, ahash_hex)}.
    """
    if not jobs:
        return {}
    if not BAKE_BIN.is_file():
        raise RuntimeError(f"Missing baker binary: {BAKE_BIN}")
    results: dict[str, tuple[str, int, int, str]] = {}
    CHUNK = 2500
    for i in range(0, len(jobs), CHUNK):
        sub = jobs[i : i + CHUNK]
        for _, dst, _, _ in sub:
            Path(dst).parent.mkdir(parents=True, exist_ok=True)
        payload = "".join(f"{s}\t{d}\t{w}\t{h}\n" for s, d, w, h in sub)
        proc = subprocess.run(
            [str(BAKE_BIN)],
            input=payload.encode("utf-8"),
            capture_output=True,
            timeout=600,
        )
        for line in proc.stdout.decode("utf-8", errors="replace").splitlines():
            parts = line.split("\t")
            if len(parts) >= 5:
                results[parts[1]] = (parts[0], int(parts[2]), int(parts[3]), parts[4])
    return results


def compute_ahashes_via_baker(src_paths: list[str]) -> dict[str, tuple[bool, int, int, str]]:
    """Compute exact 64-bit aHash and validate decoding for image files via build/bake_r565."""
    if not src_paths:
        return {}
    tmp_dir = CACHE_ROOT / "_hash_tmp"
    tmp_dir.mkdir(parents=True, exist_ok=True)
    jobs = []
    dst_to_src: dict[str, str] = {}
    for idx, sp in enumerate(src_paths):
        dst = str(tmp_dir / f"h_{idx}.r565")
        jobs.append((sp, dst, -16, 16))
        dst_to_src[dst] = sp
    res = run_bake_batch(jobs)
    out: dict[str, tuple[bool, int, int, str]] = {}
    for dst, sp in dst_to_src.items():
        r = res.get(dst)
        if r and r[0] in ("OK", "SKIP"):
            out[sp] = (True, r[1], r[2], r[3])
        else:
            out[sp] = (False, 0, 0, "")
    shutil.rmtree(tmp_dir, ignore_errors=True)
    return out


# ---------------------------------------------------------------------------
# Pure-Python PNG Encoder & Headless Libretro Core Runner
# ---------------------------------------------------------------------------

def write_png_rgb24(path: Path, width: int, height: int, rgb_bytes: bytes) -> None:
    def chunk(ctype: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(ctype + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + ctype + data + struct.pack(">I", crc)

    row_len = width * 3
    raw = bytearray()
    for y in range(height):
        raw.append(0)  # filter type 0
        raw.extend(rgb_bytes[y * row_len : (y + 1) * row_len])
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


def rgb_ahash64_and_stats(rgb: bytes, w: int, h: int) -> tuple[str, float]:
    """Exact same 64-bit aHash algorithm as tools/bake_r565.c + luminance stddev."""
    if w <= 0 or h <= 0 or len(rgb) < w * h * 3:
        return ("0000000000000000", 0.0)
    g = [0] * 64
    s = 0
    for by in range(8):
        sy = min(h - 1, (by * h + h // 16) // 8)
        for bx in range(8):
            sx = min(w - 1, (bx * w + w // 16) // 8)
            off = (sy * w + sx) * 3
            lum = (rgb[off] * 77 + rgb[off + 1] * 150 + rgb[off + 2] * 29) >> 8
            g[by * 8 + bx] = lum
            s += lum
    avg = s // 64
    bits = 0
    var = 0.0
    for i in range(64):
        if g[i] >= avg:
            bits |= (1 << i)
        d = g[i] - (s / 64.0)
        var += d * d
    std = (var / 64.0) ** 0.5
    return (f"{bits:016x}", std)


def emulate_rom_worker(core_path: str, rom_path: str, out_dir: str, gid: str, max_shots: int = 3) -> list[dict[str, Any]]:
    """Run inside a dedicated child process to safely capture title + gameplay PNGs from a ROM."""
    out_p = Path(out_dir)
    out_p.mkdir(parents=True, exist_ok=True)
    tmp_rom_dir = None
    actual_rom = rom_path

    # Extract if ZIP
    if rom_path.lower().endswith(".zip"):
        tmp_rom_dir = tempfile.mkdtemp(prefix="cur_emu_")
        with zipfile.ZipFile(rom_path) as zf:
            members = [m for m in zf.namelist() if not m.endswith("/") and not m.startswith("__MACOSX")]
            if not members:
                shutil.rmtree(tmp_rom_dir, ignore_errors=True)
                return []
            # Pick largest ROM file in archive
            members.sort(key=lambda m: zf.getinfo(m).file_size, reverse=True)
            chosen = members[0]
            extracted = Path(tmp_rom_dir) / Path(chosen).name
            data_bytes = zf.read(chosen)
            # Pad trimmed GBA ROMs to next power-of-2 (min 4 MiB) with 0xFF so vba-next never OOB-reads
            if extracted.suffix.lower() == ".gba" and len(data_bytes) > 0:
                target_sz = 4 * 1024 * 1024
                while target_sz < len(data_bytes) and target_sz < 32 * 1024 * 1024:
                    target_sz *= 2
                if len(data_bytes) < target_sz:
                    data_bytes = data_bytes + b"\xff" * (target_sz - len(data_bytes))
            extracted.write_bytes(data_bytes)
            actual_rom = str(extracted)

    try:
        lib = ctypes.CDLL(core_path)
        pix_fmt = [0]  # 0=0RGB1555, 1=XRGB8888, 2=RGB565
        last_frame: list[Any] = [None, 0, 0]  # [rgb24_bytes, w, h]
        btn_mask = [0]

        sys_dir = (CACHE_ROOT / "emu_system").resolve()
        save_dir = (CACHE_ROOT / "emu_saves").resolve()
        sys_dir.mkdir(parents=True, exist_ok=True)
        save_dir.mkdir(parents=True, exist_ok=True)
        sys_dir_b = ctypes.c_char_p(str(sys_dir).encode("utf-8"))
        save_dir_b = ctypes.c_char_p(str(save_dir).encode("utf-8"))

        class RetroGameInfo(ctypes.Structure):
            _fields_ = [
                ("path", ctypes.c_char_p),
                ("data", ctypes.c_void_p),
                ("size", ctypes.c_size_t),
                ("meta", ctypes.c_char_p),
            ]

        class RetroSystemInfo(ctypes.Structure):
            _fields_ = [
                ("library_name", ctypes.c_char_p),
                ("library_version", ctypes.c_char_p),
                ("valid_extensions", ctypes.c_char_p),
                ("need_fullpath", ctypes.c_bool),
                ("block_extract", ctypes.c_bool),
            ]

        ENV_CB = ctypes.CFUNCTYPE(ctypes.c_bool, ctypes.c_uint, ctypes.c_void_p)
        VID_CB = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint, ctypes.c_size_t)
        AUD_CB = ctypes.CFUNCTYPE(None, ctypes.c_int16, ctypes.c_int16)
        AUDB_CB = ctypes.CFUNCTYPE(ctypes.c_size_t, ctypes.POINTER(ctypes.c_int16), ctypes.c_size_t)
        INP_POLL = ctypes.CFUNCTYPE(None)
        INP_STATE = ctypes.CFUNCTYPE(ctypes.c_int16, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint)

        def _env_cb(cmd: int, data: Any) -> bool:
            if cmd == 10 and data:  # RETRO_ENVIRONMENT_SET_PIXEL_FORMAT
                pix_fmt[0] = ctypes.cast(data, ctypes.POINTER(ctypes.c_uint)).contents.value
                return True
            if cmd == 9 and data:  # GET_SYSTEM_DIRECTORY
                ctypes.cast(data, ctypes.POINTER(ctypes.c_char_p)).contents.value = sys_dir_b.value
                return True
            if cmd == 31 and data:  # GET_SAVE_DIRECTORY
                ctypes.cast(data, ctypes.POINTER(ctypes.c_char_p)).contents.value = save_dir_b.value
                return True
            if cmd == 3 and data:  # GET_CAN_DUPE
                ctypes.cast(data, ctypes.POINTER(ctypes.c_bool)).contents.value = True
                return True
            return False

        capture_flag = [False]

        def _vid_cb(data: Any, width: int, height: int, pitch: int) -> None:
            if not data or not capture_flag[0] or width <= 0 or height <= 0:
                return
            fmt = pix_fmt[0]
            raw = ctypes.string_at(data, height * pitch)
            rgb = bytearray(width * height * 3)
            out_i = 0
            if fmt == 2:  # RGB565
                for y in range(height):
                    row = raw[y * pitch : y * pitch + width * 2]
                    for x in range(0, width * 2, 2):
                        px = row[x] | (row[x + 1] << 8)
                        rgb[out_i]     = ((px >> 11) & 0x1F) * 255 // 31
                        rgb[out_i + 1] = ((px >> 5) & 0x3F) * 255 // 63
                        rgb[out_i + 2] = (px & 0x1F) * 255 // 31
                        out_i += 3
            elif fmt == 1:  # XRGB8888 (BGRA little-endian)
                for y in range(height):
                    row = raw[y * pitch : y * pitch + width * 4]
                    for x in range(0, width * 4, 4):
                        rgb[out_i]     = row[x + 2]
                        rgb[out_i + 1] = row[x + 1]
                        rgb[out_i + 2] = row[x]
                        out_i += 3
            else:  # 0RGB1555
                for y in range(height):
                    row = raw[y * pitch : y * pitch + width * 2]
                    for x in range(0, width * 2, 2):
                        px = row[x] | (row[x + 1] << 8)
                        rgb[out_i]     = ((px >> 10) & 0x1F) * 255 // 31
                        rgb[out_i + 1] = ((px >> 5) & 0x1F) * 255 // 31
                        rgb[out_i + 2] = (px & 0x1F) * 255 // 31
                        out_i += 3
            last_frame[0] = bytes(rgb)
            last_frame[1] = width
            last_frame[2] = height

        def _aud_cb(l: int, r: int) -> None:
            pass

        def _audb_cb(d: Any, f: int) -> int:
            return f

        def _inp_poll() -> None:
            pass

        def _inp_state(port: int, dev: int, idx: int, bid: int) -> int:
            if port != 0 or dev != 1:
                return 0
            return 1 if (btn_mask[0] & (1 << bid)) else 0

        cbs = (
            ENV_CB(_env_cb), VID_CB(_vid_cb), AUD_CB(_aud_cb),
            AUDB_CB(_audb_cb), INP_POLL(_inp_poll), INP_STATE(_inp_state),
        )
        lib.retro_set_environment(cbs[0])
        lib.retro_set_video_refresh(cbs[1])
        lib.retro_set_audio_sample(cbs[2])
        lib.retro_set_audio_sample_batch(cbs[3])
        lib.retro_set_input_poll(cbs[4])
        lib.retro_set_input_state(cbs[5])
        lib.retro_init()

        sys_info = RetroSystemInfo()
        lib.retro_get_system_info(ctypes.byref(sys_info))

        rom_bytes = Path(actual_rom).read_bytes()
        rom_buf = ctypes.create_string_buffer(rom_bytes, len(rom_bytes))
        gi = RetroGameInfo()
        gi.path = actual_rom.encode("utf-8")
        if not sys_info.need_fullpath:
            gi.data = ctypes.cast(rom_buf, ctypes.c_void_p)
            gi.size = len(rom_bytes)
        else:
            gi.data = None
            gi.size = 0
        gi.meta = None

        lib.retro_load_game.argtypes = [ctypes.POINTER(RetroGameInfo)]
        lib.retro_load_game.restype = ctypes.c_bool
        if not lib.retro_load_game(ctypes.byref(gi)):
            lib.retro_deinit()
            return []

        # Button bit IDs in libretro: B=0, Y=1, SELECT=2, START=3, UP=4, DOWN=5, LEFT=6, RIGHT=7, A=8
        BTN_START = 1 << 3
        BTN_A = 1 << 8
        BTN_B = 1 << 0
        BTN_RIGHT = 1 << 7

        def step(n: int, mask: int = 0, capture_last: bool = False) -> tuple[bytes | None, int, int]:
            btn_mask[0] = mask
            for i in range(n):
                capture_flag[0] = capture_last and (i == n - 1)
                lib.retro_run()
            capture_flag[0] = False
            btn_mask[0] = 0
            return (last_frame[0], last_frame[1], last_frame[2])

        captured: list[dict[str, Any]] = []
        seen_hashes: list[str] = []

        def try_save(rgb: bytes | None, w: int, h: int, kind: int, shot_type: str) -> bool:
            if not rgb or w < 32 or h < 32:
                return False
            ah, std = rgb_ahash64_and_stats(rgb, w, h)
            if is_blank_ahash(ah) or std < 18.0:
                return False
            # Reject near-empty frames (e.g. 1-2 bits lit in 8x8 hash on black fade)
            pop = int(ah, 16).bit_count()
            if pop < 4 or pop > 60:
                return False
            if any(hamming64(ah, prev) <= 6 for prev in seen_hashes):
                return False
            seen_hashes.append(ah)
            idx = len(captured)
            png_path = out_p / f"{safe_gid(gid)}_emu_{idx}.png"
            write_png_rgb24(png_path, w, h, rgb)
            if png_path.stat().st_size < 1000:
                png_path.unlink(missing_ok=True)
                seen_hashes.pop()
                return False
            captured.append({
                "raw_path": str(png_path),
                "kind": kind,
                "shot_type": shot_type,
                "ahash": ah,
                "w": w,
                "h": h,
            })
            return True

        # 1. Boot to title screen (try 180, 300, 420 frames)
        for wait_f in (180, 120, 120):
            rgb, w, h = step(wait_f, 0, capture_last=True)
            if try_save(rgb, w, h, 2, "title"):
                break

        # 2. Press Start / A repeatedly to enter gameplay
        if len(captured) < max_shots:
            for _ in range(4):
                step(12, BTN_START)
                step(45, 0)
                step(12, BTN_A)
                step(45, 0)
            rgb, w, h = step(90, 0, capture_last=True)
            try_save(rgb, w, h, 1, "gameplay")

        # 3. Move right + press action buttons for a second distinct gameplay frame
        if len(captured) < max_shots:
            step(15, BTN_START)
            step(30, 0)
            step(60, BTN_RIGHT)
            step(15, BTN_RIGHT | BTN_B)
            step(60, BTN_RIGHT)
            rgb, w, h = step(30, BTN_RIGHT | BTN_A, capture_last=True)
            try_save(rgb, w, h, 1, "gameplay")

        # 4. Extra attempt if still 0 captures (press B/Start/A further)
        if not captured:
            for _ in range(5):
                step(15, BTN_START | BTN_A)
                step(60, 0)
            rgb, w, h = step(60, 0, capture_last=True)
            try_save(rgb, w, h, 1, "gameplay")

        try:
            lib.retro_unload_game()
            lib.retro_deinit()
        except Exception:
            pass
        return captured
    finally:
        if tmp_rom_dir:
            shutil.rmtree(tmp_rom_dir, ignore_errors=True)


# ---------------------------------------------------------------------------
# Catalog & Manifest Loading
# ---------------------------------------------------------------------------

def load_catalog() -> list[dict[str, str]]:
    with CATALOG_TSV.open("r", encoding="utf-8") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def load_orig_manifest() -> dict[str, Any]:
    if not ORIG_MANIFEST.is_file():
        return {}
    return json.loads(ORIG_MANIFEST.read_text("utf-8"))


# ---------------------------------------------------------------------------
# Candidate Planning Per Game
# ---------------------------------------------------------------------------

def build_candidates_for_game(
    g: dict[str, str],
    orig_entry: dict[str, Any] | None,
    lr_matcher: LibretroMatcher,
    lb_matcher: LaunchBoxMatcher,
) -> list[dict[str, Any]]:
    """Build ordered list of candidate screenshots (up to 7 candidates to yield 4 distinct)."""
    gid = g["id"]
    plat = g["platform"]
    pen = PLAT_NAME_EN.get(plat, plat.upper())
    ppt = PLAT_NAME_PT.get(plat, plat.upper())

    cands: list[dict[str, Any]] = []
    seen_urls: set[str] = set()
    seen_locals: set[str] = set()

    # 0. Preserve existing verified gallery_manifest.json items FIRST!
    if orig_entry and isinstance(orig_entry, dict):
        for it in orig_entry.get("items", []):
            if not isinstance(it, dict):
                continue
            src_url = (it.get("source_url") or "").strip()
            src_name = (it.get("source") or it.get("source_name") or "").strip()
            itype = (it.get("type") or "").lower()
            kind = int(it.get("kind", 2 if itype == "title" else (3 if itype in ("menu", "select") else 1)))
            shot_type = itype or ("title" if kind == 2 else ("menu" if kind == 3 else "gameplay"))
            cap_en = (it.get("caption_en") or "").strip()
            cap_pt = (it.get("caption_pt") or "").strip()

            # Check if file exists locally in ./gallery/<gid>/<file>
            fname = it.get("file") or (Path(it["sd_path"]).name if it.get("sd_path") else "")
            local_p = LEGACY_GAL_DIR / gid / fname if fname else None
            if local_p and local_p.is_file() and local_p.stat().st_size > 200:
                lp_s = str(local_p)
                if lp_s not in seen_locals:
                    seen_locals.add(lp_s)
                    cands.append({
                        "origin": "existing_local",
                        "local_src": lp_s,
                        "url": src_url or f"local://{gid}/{fname}",
                        "kind": kind,
                        "shot_type": shot_type,
                        "source": src_name or f"Existing Verified Gallery · {pen}",
                        "cap_en": cap_en,
                        "cap_pt": cap_pt,
                    })
                continue

            if src_url and src_url.startswith("http") and src_url not in seen_urls:
                seen_urls.add(src_url)
                cands.append({
                    "origin": "existing_url",
                    "local_src": None,
                    "url": src_url,
                    "kind": kind,
                    "shot_type": shot_type,
                    "source": src_name or f"Libretro Thumbnails · {pen}",
                    "cap_en": cap_en,
                    "cap_pt": cap_pt,
                })

    # 1. Libretro Thumbnails (Named_Snaps gameplay + Named_Titles title screen)
    lr_m = lr_matcher.match(g)
    if "snap" in lr_m:
        repo, fn = lr_m["snap"]
        url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Snaps/{urllib.parse.quote(fn)}"
        if url not in seen_urls:
            seen_urls.add(url)
            cands.append({
                "origin": "libretro_snap",
                "local_src": None,
                "url": url,
                "kind": 1,
                "shot_type": "gameplay",
                "source": f"Libretro Thumbnails (Named_Snaps) · {pen}",
                "cap_en": f"In-game action scene ({pen})",
                "cap_pt": f"Cena de jogabilidade ({ppt})",
            })
    if "title" in lr_m:
        repo, fn = lr_m["title"]
        url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Titles/{urllib.parse.quote(fn)}"
        if url not in seen_urls:
            seen_urls.add(url)
            cands.append({
                "origin": "libretro_title",
                "local_src": None,
                "url": url,
                "kind": 2,
                "shot_type": "title",
                "source": f"Libretro Thumbnails (Named_Titles) · {pen}",
                "cap_en": f"Original title screen ({pen})",
                "cap_pt": f"Tela de título original ({ppt})",
            })

    # 2. LaunchBox GamesDB exact-platform screenshots (up to 4+ distinct!)
    lb_imgs = lb_matcher.match(g)
    if lb_imgs:
        has_title = any(c["shot_type"] == "title" for c in cands)
        # Reorder LaunchBox so we pick gameplay first, then title (if missing), then more gameplay/menu
        lb_gp = [x for x in lb_imgs if x[2] == "gameplay"]
        lb_ti = [x for x in lb_imgs if x[2] == "title"]
        lb_mn = [x for x in lb_imgs if x[2] == "menu"]
        ordered_lb = []
        if not has_title and lb_ti:
            ordered_lb.append(lb_ti[0])
            ordered_lb.extend(lb_gp)
            ordered_lb.extend(lb_mn)
            ordered_lb.extend(lb_ti[1:])
        else:
            ordered_lb.extend(lb_gp)
            ordered_lb.extend(lb_mn)
            ordered_lb.extend(lb_ti)

        for fn, kind, stype in ordered_lb:
            url = f"https://images.launchbox-app.com/{fn.lstrip('/')}"
            if url not in seen_urls:
                seen_urls.add(url)
                cands.append({
                    "origin": f"launchbox_{stype}",
                    "local_src": None,
                    "url": url,
                    "kind": kind,
                    "shot_type": stype,
                    "source": f"LaunchBox GamesDB · {pen}",
                    "cap_en": "",
                    "cap_pt": "",
                })
            if len(cands) >= 7:
                break

    return cands[:7]


# ---------------------------------------------------------------------------
# Phase 2: Bounded-Concurrency Downloader + aHash Dedup
# ---------------------------------------------------------------------------

def download_one(url: str, dst_stem: Path) -> tuple[str, str, str, int, str]:
    """Download URL with polite retry. Returns (url, status, saved_path, size_bytes, error)."""
    last_err = ""
    for attempt in range(3):
        req = urllib.request.Request(url, headers=UA_HEADERS)
        try:
            with urllib.request.urlopen(req, timeout=18) as resp:
                if resp.status != 200:
                    last_err = f"HTTP {resp.status}"
                    if resp.status in (404, 410):
                        return (url, "404", "", 0, last_err)
                    time.sleep(0.5 * (attempt + 1))
                    continue
                data = resp.read()
                if len(data) < 350:
                    return (url, "small", "", len(data), "too_small")
                ext = detect_img_ext(data)
                if not ext:
                    return (url, "badfmt", "", len(data), "not_image")
                out_path = dst_stem.with_suffix(ext)
                out_path.parent.mkdir(parents=True, exist_ok=True)
                out_path.write_bytes(data)
                return (url, "ok", str(out_path), len(data), "")
        except urllib.error.HTTPError as e:
            last_err = f"HTTP {e.code}"
            if e.code in (404, 410, 403):
                return (url, str(e.code), "", 0, last_err)
            time.sleep(0.8 * (attempt + 1))
        except Exception as e:
            last_err = str(e)[:120]
            time.sleep(0.6 * (attempt + 1))
    return (url, "err", "", 0, last_err)


def get_cover_ahash_map(games: list[dict[str, str]]) -> dict[str, str]:
    """Compute aHash of existing pre-baked covers (from raw covers if present) to avoid cover dupes."""
    # Note: we only need cover ahash if a cover PNG/JPG exists locally; quick check on SD card covers.
    cover_files: dict[str, str] = {}
    sd_root = Path("/tmp/r36hd_sd")
    for g in games:
        for col in ("ptbr_cover", "orig_cover"):
            cp = g.get(col) or ""
            if cp.startswith("/mnt/sdcard/"):
                fp = sd_root / cp[len("/mnt/sdcard/"):]
                if fp.is_file() and fp.stat().st_size > 200:
                    cover_files[g["id"]] = str(fp)
                    break
    if not cover_files:
        return {}
    print(f"[dedup] Computing 64-bit aHash for {len(cover_files)} existing cover arts...", flush=True)
    hashes = compute_ahashes_via_baker(list(cover_files.values()))
    out: dict[str, str] = {}
    for gid, fp in cover_files.items():
        ok, _w, _h, ah = hashes.get(fp, (False, 0, 0, ""))
        if ok and not is_blank_ahash(ah):
            out[gid] = ah
    return out


def run_phase_index(games: list[dict[str, str]], orig_manifest: dict[str, Any], force: bool = False) -> None:
    lr_trees = build_libretro_index(force=force)
    lb_data = build_launchbox_index(force=force)
    local_roms = build_local_roms_index()

    lr_m = LibretroMatcher(lr_trees)
    lb_m = LaunchBoxMatcher(lb_data)
    rom_m = LocalRomMatcher(local_roms)

    print("\n=== PRE-FLIGHT MATCH COVERAGE REPORT (ALL 9 CONSOLES) ===", flush=True)
    tot = collections.Counter()
    by_p: dict[str, collections.Counter] = {p: collections.Counter() for p in CONSOLES}

    for g in games:
        p = g["platform"]
        if p not in CONSOLES:
            continue
        gid = g["id"]
        cands = build_candidates_for_game(g, orig_manifest.get(gid), lr_m, lb_m)
        has_ex = bool(orig_manifest.get(gid, {}).get("items"))
        has_lr = bool(lr_m.match(g))
        has_lb = bool(lb_m.match(g))
        has_rom = rom_m.match(g) is not None

        for d in (tot, by_p[p]):
            d["total"] += 1
            if has_ex: d["existing"] += 1
            if has_lr: d["libretro"] += 1
            if has_lb: d["launchbox"] += 1
            if len(cands) >= 1: d["online_ge1"] += 1
            if len(cands) >= 2: d["online_ge2"] += 1
            if len(cands) >= 3: d["online_ge3"] += 1
            if len(cands) >= 4: d["online_ge4"] += 1
            if len(cands) == 0 and has_rom: d["emu_fallback"] += 1
            if len(cands) == 0 and not has_rom: d["uncovered"] += 1

    hdr = f"{'Plat':6s} {'Total':>5s} {'Exist':>5s} {'LR':>5s} {'LB':>5s} | {'C>=1':>5s} {'C>=2':>5s} {'C>=3':>5s} {'C>=4':>5s} | {'Emu0':>5s} {'None':>5s}"
    print(hdr)
    print("-" * len(hdr))
    for p in CONSOLES:
        d = by_p[p]
        print(f"{p:6s} {d['total']:5d} {d['existing']:5d} {d['libretro']:5d} {d['launchbox']:5d} | "
              f"{d['online_ge1']:5d} {d['online_ge2']:5d} {d['online_ge3']:5d} {d['online_ge4']:5d} | "
              f"{d['emu_fallback']:5d} {d['uncovered']:5d}")
    print("-" * len(hdr))
    d = tot
    print(f"{'ALL9':6s} {d['total']:5d} {d['existing']:5d} {d['libretro']:5d} {d['launchbox']:5d} | "
          f"{d['online_ge1']:5d} {d['online_ge2']:5d} {d['online_ge3']:5d} {d['online_ge4']:5d} | "
          f"{d['emu_fallback']:5d} {d['uncovered']:5d}")


def run_phase_harvest(
    games: list[dict[str, str]],
    orig_manifest: dict[str, Any],
    workers: int = 16,
    platforms: set[str] | None = None,
    limit: int = 0,
) -> None:
    lr_trees = build_libretro_index(force=False)
    lb_data = build_launchbox_index(force=False)
    lr_m = LibretroMatcher(lr_trees)
    lb_m = LaunchBoxMatcher(lb_data)

    conn = open_db()
    target_games = [g for g in games if g["platform"] in CONSOLES and (not platforms or g["platform"] in platforms)]
    if limit > 0:
        target_games = target_games[:limit]

    # Build candidate plan for every target game
    plan: dict[str, list[dict[str, Any]]] = {}
    unique_urls: dict[str, Path] = {}
    dl_cache_dir = CACHE_ROOT / "url_cache"
    dl_cache_dir.mkdir(parents=True, exist_ok=True)

    # Load already-checked URLs from SQLite
    existing_dl: dict[str, tuple[str, str, str]] = {}
    for url, status, raw_path, ahash in conn.execute("SELECT url, status, raw_path, ahash FROM downloads"):
        existing_dl[url] = (status, raw_path or "", ahash or "")

    for g in target_games:
        gid = g["id"]
        cands = build_candidates_for_game(g, orig_manifest.get(gid), lr_m, lb_m)
        plan[gid] = cands
        for c in cands:
            if c["local_src"]:
                continue
            url = c["url"]
            prev = existing_dl.get(url)
            if prev and prev[0] == "ok" and prev[1] and os.path.isfile(prev[1]):
                continue
            if prev and prev[0] in ("404", "410", "403", "small", "badfmt"):
                continue
            if url not in unique_urls:
                uh = hashlib.sha1(url.encode("utf-8")).hexdigest()
                unique_urls[url] = dl_cache_dir / uh[:2] / uh

    print(f"[harvest] Target games: {len(target_games)} | New URLs to download: {len(unique_urls)} (cached: {len(existing_dl)})", flush=True)

    if unique_urls:
        t0 = time.time()
        done = 0
        ok_cnt = 0
        err_cnt = 0
        pending_rows: list[tuple[Any, ...]] = []
        lock = threading.Lock()

        def flush_rows() -> None:
            nonlocal pending_rows
            if not pending_rows:
                return
            conn.executemany(
                "INSERT OR REPLACE INTO downloads(url, status, raw_path, size_bytes, ahash, w, h, error, updated_at) "
                "VALUES (?, ?, ?, ?, '', 0, 0, ?, ?)",
                pending_rows,
            )
            conn.commit()
            pending_rows = []

        items = list(unique_urls.items())
        with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as ex:
            futs = {ex.submit(download_one, url, stem): url for url, stem in items}
            for fut in concurrent.futures.as_completed(futs):
                url, status, saved_path, sz, err = fut.result()
                now = time.time()
                with lock:
                    pending_rows.append((url, status, saved_path, sz, err, now))
                    done += 1
                    if status == "ok":
                        ok_cnt += 1
                    else:
                        err_cnt += 1
                    if len(pending_rows) >= 200:
                        flush_rows()
                    if done % 500 == 0 or done == len(items):
                        rate = done / max(0.1, time.time() - t0)
                        print(f"  [download] {done}/{len(items)} | ok={ok_cnt} err={err_cnt} | {rate:.1f} img/s ({time.time()-t0:.1f}s)", flush=True)
        flush_rows()

    # Compute 64-bit aHashes via compiled C build/bake_r565 for all downloaded files missing aHash!
    need_hash_urls: list[tuple[str, str]] = []
    for url, raw_path in conn.execute("SELECT url, raw_path FROM downloads WHERE status='ok' AND (ahash IS NULL OR ahash='')"):
        if raw_path and os.path.isfile(raw_path):
            need_hash_urls.append((url, raw_path))

    # Also include existing_local files
    local_srcs: set[str] = set()
    for cands in plan.values():
        for c in cands:
            if c["local_src"] and os.path.isfile(c["local_src"]):
                local_srcs.add(c["local_src"])

    all_to_hash = [rp for _, rp in need_hash_urls] + sorted(local_srcs)
    local_hash_map: dict[str, tuple[bool, int, int, str]] = {}
    if all_to_hash:
        print(f"[dedup] Computing exact 64-bit aHash for {len(all_to_hash)} downloaded/local images via build/bake_r565...", flush=True)
        t0 = time.time()
        hres = compute_ahashes_via_baker(all_to_hash)
        upd = []
        now = time.time()
        for url, rp in need_hash_urls:
            ok, w, h, ah = hres.get(rp, (False, 0, 0, ""))
            if ok and ah:
                upd.append(("ok", ah, w, h, "", now, url))
            else:
                upd.append(("decode_err", "", 0, 0, "stbi_fail", now, url))
        if upd:
            conn.executemany(
                "UPDATE downloads SET status=?, ahash=?, w=?, h=?, error=?, updated_at=? WHERE url=?",
                upd,
            )
            conn.commit()
        for lp in local_srcs:
            local_hash_map[lp] = hres.get(lp, (False, 0, 0, ""))
        print(f"  [dedup] Hashed {len(all_to_hash)} images in {time.time() - t0:.1f}s", flush=True)

    # Load full download cache with aHashes
    dl_ok: dict[str, tuple[str, str]] = {}
    for url, raw_path, ahash in conn.execute("SELECT url, raw_path, ahash FROM downloads WHERE status='ok' AND ahash != ''"):
        if raw_path and os.path.isfile(raw_path):
            dl_ok[url] = (raw_path, ahash)

    cover_ahash = get_cover_ahash_map(target_games)

    # Select up to 4 visually distinct screenshots per game (Hamming > 6) and copy to raw/<plat>/<gid>_<idx>.<ext>
    print(f"[select] Selecting up to 4 distinct screenshots per game (64-bit aHash Hamming > 6)...", flush=True)
    t0 = time.time()
    dups_skipped = 0
    cover_dups_skipped = 0
    blank_skipped = 0
    games_with_shots = 0

    for g in target_games:
        gid = g["id"]
        plat = g["platform"]
        sgid = safe_gid(gid)
        cands = plan.get(gid, [])

        # Preserve any emulator captures already saved for this game if online has 0
        existing_emu = list(conn.execute(
            "SELECT raw_path, source, source_url, kind, shot_type, cap_en, cap_pt, ahash "
            "FROM game_shots WHERE game_id=? AND source LIKE 'Headless Emulator%' ORDER BY slot_idx",
            (gid,),
        ))

        seen_hashes: list[str] = []
        cov_h = cover_ahash.get(gid)
        kept: list[dict[str, Any]] = []

        # Order candidates so Gameplay + Title come first cleanly, preserving existing_local first
        for c in cands:
            if len(kept) >= 4:
                break
            if c["local_src"]:
                ok, _w, _h, ah = local_hash_map.get(c["local_src"], (False, 0, 0, ""))
                if not ok or not ah:
                    continue
                src_file = c["local_src"]
            else:
                entry = dl_ok.get(c["url"])
                if not entry:
                    continue
                src_file, ah = entry

            if is_blank_ahash(ah):
                blank_skipped += 1
                continue
            if cov_h and hamming64(ah, cov_h) <= 6:
                cover_dups_skipped += 1
                continue
            if any(hamming64(ah, prev) <= 6 for prev in seen_hashes):
                dups_skipped += 1
                continue
            seen_hashes.append(ah)
            kept.append({**c, "src_file": src_file, "ahash": ah})

        # Keep existing emulator shots if we still have room (< 4) and they are distinct
        for rp, src, surl, kind, stype, cen, cpt, ah in existing_emu:
            if len(kept) >= 4:
                break
            if not os.path.isfile(rp):
                continue
            if any(hamming64(ah, prev) <= 6 for prev in seen_hashes):
                continue
            seen_hashes.append(ah)
            kept.append({
                "src_file": rp,
                "url": surl or "",
                "source": src,
                "kind": kind,
                "shot_type": stype,
                "cap_en": cen,
                "cap_pt": cpt,
                "ahash": ah,
            })

        # Reorder kept gently: if slot 0 is title and slot 1 is gameplay, put gameplay first unless existing_local
        if len(kept) >= 2 and kept[0]["shot_type"] == "title" and kept[1]["shot_type"] == "gameplay" and kept[0].get("origin") != "existing_local":
            kept[0], kept[1] = kept[1], kept[0]

        # Copy/link into cache/screenshot_harvester/raw/<platform>/<game_id>_<idx>.png (or native ext)
        plat_raw_dir = RAW_DIR / plat
        plat_raw_dir.mkdir(parents=True, exist_ok=True)
        conn.execute("DELETE FROM game_shots WHERE game_id=?", (gid,))

        rows_to_insert = []
        for idx, item in enumerate(kept):
            src_p = Path(item["src_file"])
            ext = src_p.suffix.lower() if src_p.suffix else ".png"
            dst_p = plat_raw_dir / f"{sgid}_{idx}{ext}"
            if src_p.resolve() != dst_p.resolve():
                if not dst_p.is_file() or dst_p.stat().st_size != src_p.stat().st_size:
                    shutil.copy2(src_p, dst_p)
            cap_en = item["cap_en"]
            cap_pt = item["cap_pt"]
            if not cap_en or not cap_pt:
                cap_en, cap_pt = make_captions(item["kind"], item["shot_type"], plat, idx + 1)
            rows_to_insert.append((
                gid, idx, str(dst_p), item["source"], item["url"],
                int(item["kind"]), item["shot_type"], cap_en, cap_pt,
                plat, item["ahash"], "", "", 0,
            ))

        if rows_to_insert:
            conn.executemany(
                "INSERT INTO game_shots(game_id, slot_idx, raw_path, source, source_url, kind, shot_type, "
                "cap_en, cap_pt, platform, ahash, gal_t_path, gal_f_path, baked) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                rows_to_insert,
            )
            games_with_shots += 1

        method = "online" if kept else "none"
        conn.execute(
            "INSERT OR REPLACE INTO game_status(game_id, platform, status, shot_count, method, updated_at) "
            "VALUES (?, ?, ?, ?, ?, ?)",
            (gid, plat, "complete_3plus" if len(kept) >= 3 else ("partial" if kept else "none"),
             len(kept), method, time.time()),
        )

    conn.commit()
    conn.close()
    print(f"[select] Done in {time.time() - t0:.1f}s | Games with >=1 shot: {games_with_shots}/{len(target_games)} | "
          f"aHash dupes skipped: {dups_skipped} | cover dupes skipped: {cover_dups_skipped} | blanks skipped: {blank_skipped}", flush=True)


# ---------------------------------------------------------------------------
# Phase 3: Headless macOS Libretro Emulation Fallback
# ---------------------------------------------------------------------------

def run_phase_emulate(
    games: list[dict[str, str]],
    workers: int = 4,
    platforms: set[str] | None = None,
    topup_under: int = 1,
    timeout_sec: int = 14,
) -> None:
    """For games with < topup_under screenshots whose ROM + macOS dylib core exist, capture real frames."""
    local_roms = build_local_roms_index()
    rom_m = LocalRomMatcher(local_roms)
    conn = open_db()

    shot_counts: dict[str, int] = dict(conn.execute("SELECT game_id, COUNT(*) FROM game_shots GROUP BY game_id"))
    tasks: list[tuple[dict[str, str], str, str, int]] = []

    for g in games:
        plat = g["platform"]
        if plat not in CONSOLES or (platforms and plat not in platforms):
            continue
        cur = shot_counts.get(g["id"], 0)
        if cur >= topup_under:
            continue
        core_name = PLAT_TO_CORE_DYLIB.get(plat, "")
        core_path = CORES_MACOS_DIR / core_name
        if not core_name or not core_path.is_file():
            continue
        rom_path = rom_m.match(g)
        if not rom_path or not os.path.isfile(rom_path):
            continue
        tasks.append((g, str(core_path), rom_path, max(1, 3 - cur)))

    print(f"[emulate] Eligible headless emulator fallback tasks (shots < {topup_under}): {len(tasks)}", flush=True)
    if not tasks:
        conn.close()
        return

    emu_tmp = CACHE_ROOT / "emu_raw"
    emu_tmp.mkdir(parents=True, exist_ok=True)
    script_path = str(Path(__file__).resolve())

    def run_one(item: tuple[dict[str, str], str, str, int]) -> tuple[dict[str, str], str, list[dict[str, Any]], str]:
        g, core_p, rom_p, max_s = item
        out_sub = str(emu_tmp / g["platform"])
        try:
            proc = subprocess.run(
                [sys.executable, script_path, "--emulate-one", core_p, rom_p, out_sub, g["id"], str(max_s)],
                capture_output=True, text=True, timeout=timeout_sec,
            )
            if proc.returncode != 0:
                return (g, rom_p, [], f"rc={proc.returncode}")
            lines = [l for l in proc.stdout.splitlines() if l.startswith("EMU_JSON:")]
            if not lines:
                return (g, rom_p, [], "no_output")
            caps = json.loads(lines[-1][len("EMU_JSON:"):])
            return (g, rom_p, caps, "")
        except subprocess.TimeoutExpired:
            return (g, rom_p, [], "timeout")
        except Exception as e:
            return (g, rom_p, [], str(e)[:100])

    t0 = time.time()
    ok_games = 0
    total_caps = 0
    done = 0

    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as ex:
        futs = [ex.submit(run_one, t) for t in tasks]
        for fut in concurrent.futures.as_completed(futs):
            g, rom_p, caps, err = fut.result()
            done += 1
            gid = g["id"]
            plat = g["platform"]
            sgid = safe_gid(gid)
            pen = PLAT_NAME_EN.get(plat, plat.upper())
            if caps:
                existing_rows = list(conn.execute(
                    "SELECT slot_idx, ahash FROM game_shots WHERE game_id=? ORDER BY slot_idx", (gid,)
                ))
                seen_h = [r[1] for r in existing_rows]
                next_slot = len(existing_rows)
                plat_raw_dir = RAW_DIR / plat
                plat_raw_dir.mkdir(parents=True, exist_ok=True)
                added = 0
                for cap in caps:
                    if next_slot >= 4:
                        break
                    ah = cap["ahash"]
                    if any(hamming64(ah, prev) <= 6 for prev in seen_h):
                        continue
                    seen_h.append(ah)
                    src_p = Path(cap["raw_path"])
                    if not src_p.is_file():
                        continue
                    dst_p = plat_raw_dir / f"{sgid}_{next_slot}.png"
                    shutil.copy2(src_p, dst_p)
                    cap_en, cap_pt = make_captions(cap["kind"], cap["shot_type"], plat, next_slot + 1)
                    conn.execute(
                        "INSERT OR REPLACE INTO game_shots(game_id, slot_idx, raw_path, source, source_url, "
                        "kind, shot_type, cap_en, cap_pt, platform, ahash, gal_t_path, gal_f_path, baked) "
                        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, '', '', 0)",
                        (gid, next_slot, str(dst_p), f"Headless Emulator Capture · {pen}",
                         f"rom://{Path(rom_p).name}", int(cap["kind"]), cap["shot_type"],
                         cap_en, cap_pt, plat, ah),
                    )
                    next_slot += 1
                    added += 1
                if added > 0:
                    ok_games += 1
                    total_caps += added
                    conn.execute(
                        "INSERT OR REPLACE INTO game_status(game_id, platform, status, shot_count, method, updated_at) "
                        "VALUES (?, ?, ?, ?, ?, ?)",
                        (gid, plat, "complete_3plus" if next_slot >= 3 else "partial",
                         next_slot, "emulator", time.time()),
                    )
                    conn.commit()
            if done % 20 == 0 or done == len(tasks):
                print(f"  [emulate] {done}/{len(tasks)} | captured_games={ok_games} total_frames={total_caps} ({time.time()-t0:.1f}s)", flush=True)

    conn.close()
    print(f"[emulate] Completed: +{ok_games} games (+{total_caps} frames) via headless emulation in {time.time()-t0:.1f}s", flush=True)


# ---------------------------------------------------------------------------
# Phase 4: Native .r565 Baking (gal_t 160x150 & gal_f 560x344)
# ---------------------------------------------------------------------------

def run_phase_bake(platforms: set[str] | None = None) -> None:
    conn = open_db()
    GAL_T_DIR.mkdir(parents=True, exist_ok=True)
    GAL_F_DIR.mkdir(parents=True, exist_ok=True)

    rows = list(conn.execute(
        "SELECT game_id, slot_idx, raw_path, platform FROM game_shots ORDER BY game_id, slot_idx"
    ))
    if platforms:
        rows = [r for r in rows if r[3] in platforms]

    jobs: list[tuple[str, str, int, int]] = []
    meta: list[tuple[str, int, str, str]] = []
    valid_r565_names: set[str] = set()

    for gid, slot_idx, raw_path, _plat in rows:
        if not os.path.isfile(raw_path):
            continue
        sgid = safe_gid(gid)
        fname = f"{sgid}_{slot_idx}.r565"
        valid_r565_names.add(fname)
        gt = str(GAL_T_DIR / fname)
        gf = str(GAL_F_DIR / fname)
        jobs.append((raw_path, gt, 160, 150))
        jobs.append((raw_path, gf, -560, 344))
        meta.append((gid, slot_idx, gt, gf))

    print(f"[bake] Baking {len(meta)} gallery images ({len(jobs)} .r565 files: gal_t 160x150 + gal_f 560x344)...", flush=True)
    t0 = time.time()
    res = run_bake_batch(jobs)

    ok_pairs = 0
    err_pairs = 0
    upd = []
    for gid, slot_idx, gt, gf in meta:
        rt = res.get(gt)
        rf = res.get(gf)
        if rt and rf and rt[0] in ("OK", "SKIP") and rf[0] in ("OK", "SKIP"):
            ok_pairs += 1
            upd.append((gt, gf, rf[3] or "", 1, gid, slot_idx))
        else:
            err_pairs += 1
            upd.append(("", "", "", 0, gid, slot_idx))

    conn.executemany(
        "UPDATE game_shots SET gal_t_path=?, gal_f_path=?, ahash=CASE WHEN ?!='' THEN ? ELSE ahash END, baked=? "
        "WHERE game_id=? AND slot_idx=?",
        [(gt, gf, ah, ah, b, gid, s) for gt, gf, ah, b, gid, s in upd],
    )
    conn.commit()
    conn.close()

    # Clean up any stale orphan .r565 files when doing full bake
    stale = 0
    if not platforms:
        for d in (GAL_T_DIR, GAL_F_DIR):
            for p in d.iterdir():
                if p.suffix == ".r565" and p.name not in valid_r565_names:
                    p.unlink(missing_ok=True)
                    stale += 1

    print(f"[bake] Done in {time.time() - t0:.1f}s | baked_pairs={ok_pairs} err={err_pairs} stale_removed={stale}", flush=True)


# ---------------------------------------------------------------------------
# Phase 5: Emit gallery_manifest_v61.json & Comprehensive Verification Report
# ---------------------------------------------------------------------------

def run_phase_manifest(games: list[dict[str, str]], orig_manifest: dict[str, Any]) -> None:
    conn = open_db()
    cat_by_id = {g["id"]: g for g in games}

    shots_by_gid: dict[str, list[dict[str, Any]]] = collections.defaultdict(list)
    for (gid, slot_idx, raw_path, source, source_url, kind, shot_type,
         cap_en, cap_pt, plat, ahash, gt_path, gf_path, baked) in conn.execute(
        "SELECT game_id, slot_idx, raw_path, source, source_url, kind, shot_type, "
        "cap_en, cap_pt, platform, ahash, gal_t_path, gal_f_path, baked "
        "FROM game_shots WHERE baked=1 ORDER BY game_id, slot_idx"
    ):
        if not (gt_path and gf_path and os.path.isfile(gt_path) and os.path.isfile(gf_path)):
            continue
        shots_by_gid[gid].append({
            "slot_idx": slot_idx,
            "raw_path": raw_path,
            "source": source,
            "source_url": source_url or "",
            "kind": int(kind),
            "shot_type": shot_type,
            "cap_en": cap_en,
            "cap_pt": cap_pt,
            "platform": plat,
            "ahash": ahash,
            "gal_t_path": gt_path,
            "gal_f_path": gf_path,
        })
    conn.close()

    manifest: dict[str, Any] = {}
    preserved_existing = 0

    for g in games:
        gid = g["id"]
        plat = g["platform"]
        title = g["title"]
        shots = shots_by_gid.get(gid, [])

        if shots:
            items = []
            for k, s in enumerate(shots):
                ext = Path(s["raw_path"]).suffix.lower() or ".png"
                fname = f"{k + 1:02d}{ext}"
                try:
                    rel_raw = str(Path(s["raw_path"]).relative_to(REPO))
                except ValueError:
                    rel_raw = s["raw_path"]
                items.append({
                    "file": fname,
                    "sd_path": f"/mnt/sdcard/frogui/curator/gallery/{gid}/{fname}",
                    "raw_path": rel_raw,
                    "gal_t_r565": f"/mnt/sdcard/frogui/curator/r565/gal_t/{safe_gid(gid)}_{k}.r565",
                    "gal_f_r565": f"/mnt/sdcard/frogui/curator/r565/gal_f/{safe_gid(gid)}_{k}.r565",
                    "kind": s["kind"],
                    "type": s["shot_type"],
                    "caption_en": s["cap_en"],
                    "caption_pt": s["cap_pt"],
                    "source": s["source"],
                    "source_url": s["source_url"],
                    "platform": plat,
                    "ahash": s["ahash"],
                })
            manifest[gid] = {
                "game_id": gid,
                "title": title,
                "platform": plat,
                "count": len(items),
                "status": "complete_3plus" if len(items) >= 3 else "partial",
                "items": items,
            }
            if orig_manifest.get(gid, {}).get("items"):
                preserved_existing += 1
        elif gid in orig_manifest and orig_manifest[gid].get("items"):
            # Never drop any of the 1,358 existing verified galleries even if download failed
            manifest[gid] = orig_manifest[gid]
            preserved_existing += 1
        elif plat in CONSOLES:
            manifest[gid] = {
                "game_id": gid,
                "title": title,
                "platform": plat,
                "count": 0,
                "status": "researched_none",
                "items": [],
            }

    OUT_MANIFEST.parent.mkdir(parents=True, exist_ok=True)
    OUT_MANIFEST.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")

    # Compute honest before vs after coverage stats
    def calc_stats(m: dict[str, Any]) -> dict[str, Any]:
        tot_ge = {1: 0, 2: 0, 3: 0, 4: 0}
        by_plat: dict[str, dict[str, int]] = {}
        src_counts: collections.Counter = collections.Counter()
        game_src_bucket: collections.Counter = collections.Counter()
        total_imgs = 0
        for g in games:
            gid = g["id"]
            p = g["platform"]
            bp = by_plat.setdefault(p, {"total": 0, "ge1": 0, "ge2": 0, "ge3": 0, "eq4": 0, "zero": 0, "imgs": 0})
            bp["total"] += 1
            items = m.get(gid, {}).get("items", []) if isinstance(m.get(gid), dict) else []
            n = len(items)
            total_imgs += n
            bp["imgs"] += n
            if n == 0:
                bp["zero"] += 1
            else:
                if n >= 1: tot_ge[1] += 1; bp["ge1"] += 1
                if n >= 2: tot_ge[2] += 1; bp["ge2"] += 1
                if n >= 3: tot_ge[3] += 1; bp["ge3"] += 1
                if n >= 4: tot_ge[4] += 1; bp["eq4"] += 1
                srcs = set()
                for it in items:
                    s = (it.get("source") or it.get("source_name") or "Unknown").split("·")[0].strip()
                    src_counts[s] += 1
                    srcs.add(s)
                if any("Headless Emulator" in s for s in srcs):
                    game_src_bucket["includes_emulator"] += 1
                if any("LaunchBox" in s for s in srcs):
                    game_src_bucket["includes_launchbox"] += 1
                if any("Libretro" in s for s in srcs):
                    game_src_bucket["includes_libretro"] += 1
        return {
            "total_catalog": len(games),
            "total_console9": sum(1 for g in games if g["platform"] in CONSOLES),
            "ge1": tot_ge[1], "ge2": tot_ge[2], "ge3": tot_ge[3], "eq4": tot_ge[4],
            "total_images": total_imgs,
            "by_platform": by_plat,
            "images_by_source": dict(src_counts.most_common()),
            "games_by_source_bucket": dict(game_src_bucket),
        }

    before = calc_stats(orig_manifest)
    after = calc_stats(manifest)
    gal_t_count = sum(1 for p in GAL_T_DIR.iterdir() if p.suffix == ".r565") if GAL_T_DIR.is_dir() else 0
    gal_f_count = sum(1 for p in GAL_F_DIR.iterdir() if p.suffix == ".r565") if GAL_F_DIR.is_dir() else 0

    report = {
        "before": before,
        "after": after,
        "existing_preserved": preserved_existing,
        "baked_gal_t_files": gal_t_count,
        "baked_gal_f_files": gal_f_count,
        "manifest_path": str(OUT_MANIFEST),
    }
    OUT_REPORT.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")

    print("\n================ CURATOR OS v6.1 SCREENSHOT HARVEST REPORT ================")
    print(f"Manifest written: {OUT_MANIFEST}")
    print(f"Baked .r565:      gal_t={gal_t_count} | gal_f={gal_f_count}")
    print(f"Existing 1,358 preserved: {preserved_existing}")
    print(f"BEFORE -> >=1: {before['ge1']} | >=2: {before['ge2']} | >=3: {before['ge3']} | 4: {before['eq4']} | imgs: {before['total_images']}")
    print(f"AFTER  -> >=1: {after['ge1']} | >=2: {after['ge2']} | >=3: {after['ge3']} | 4: {after['eq4']} | imgs: {after['total_images']}")
    print("\nBy Platform (AFTER):")
    print(f"{'Plat':6s} {'Total':>5s} {'Prev>=1':>7s} {'Now>=1':>7s} {'Cov%':>6s} | {'>=2':>5s} {'>=3':>5s} {'=4':>5s} {'Zero':>5s} {'Imgs':>6s}")
    for p in list(CONSOLES) + ["ports"]:
        b = before["by_platform"].get(p, {})
        a = after["by_platform"].get(p, {})
        tot_p = a.get("total", 0)
        pct = (100.0 * a.get("ge1", 0) / tot_p) if tot_p else 0.0
        print(f"{p:6s} {tot_p:5d} {b.get('ge1',0):7d} {a.get('ge1',0):7d} {pct:5.1f}% | "
              f"{a.get('ge2',0):5d} {a.get('ge3',0):5d} {a.get('eq4',0):5d} {a.get('zero',0):5d} {a.get('imgs',0):6d}")
    print("\nImages by Source (AFTER):")
    for s, c in after["images_by_source"].items():
        print(f"  {c:6d}  {s}")
    print("===========================================================================")


def main() -> None:
    if len(sys.argv) >= 7 and sys.argv[1] == "--emulate-one":
        # Internal isolated child process entrypoint
        caps = emulate_rom_worker(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5], int(sys.argv[6]))
        print("EMU_JSON:" + json.dumps(caps, ensure_ascii=False))
        return

    ap = argparse.ArgumentParser(description="Curator OS v6.1 Screenshot Harvester & R565 Baker")
    ap.add_argument("--phase", choices=["index", "harvest", "emulate", "bake", "manifest", "all"], default="all")
    ap.add_argument("--workers", type=int, default=16)
    ap.add_argument("--emu-workers", type=int, default=4)
    ap.add_argument("--emu-topup-under", type=int, default=1, help="Emulate local ROMs for games with < N screenshots")
    ap.add_argument("--platforms", type=str, default="", help="Comma-separated platforms filter")
    ap.add_argument("--limit", type=int, default=0, help="Optional limit of games for testing")
    ap.add_argument("--force-index", action="store_true")
    args = ap.parse_args()

    plat_filter = {p.strip() for p in args.platforms.split(",") if p.strip()} or None
    games = load_catalog()
    orig_manifest = load_orig_manifest()

    if args.phase in ("index", "all"):
        run_phase_index(games, orig_manifest, force=args.force_index)
    if args.phase in ("harvest", "all"):
        run_phase_harvest(games, orig_manifest, workers=args.workers, platforms=plat_filter, limit=args.limit)
    if args.phase in ("emulate", "all"):
        run_phase_emulate(games, workers=args.emu_workers, platforms=plat_filter, topup_under=args.emu_topup_under)
    if args.phase in ("bake", "all"):
        run_phase_bake(platforms=plat_filter)
    if args.phase in ("manifest", "all"):
        run_phase_manifest(games, orig_manifest)


if __name__ == "__main__":
    main()
