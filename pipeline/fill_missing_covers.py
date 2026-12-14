#!/usr/bin/env python3
"""
fill_missing_covers.py — Multi-Source Missing Box Art Recovery (Internal ROM Header + No-Intro CRC32 + Libretro GitHub Index + LaunchBox DB)

1. Loads cached GitHub Libretro Thumbnails indexes (~/.cache/r36hd-studio/libretro-index/*.json)
2. For ROMs with mangled filenames (especially GBA!), sniffs the internal cartridge header &
   No-Intro CRC32 (via rom_scanner.py) to uncover the TRUE official game title!
3. Matches against Libretro Named_Boxarts (raw.githubusercontent.com), then Named_Titles/Named_Snaps,
   then polite 2-worker LaunchBox GamesDB fallback!
4. Resizes every found cover to 250px RGB PNG on BOTH /Volumes/R36HD and repo covers/.
"""
from __future__ import annotations

import concurrent.futures
import csv
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

from pipeline import rom_scanner

BASE_DIR = Path(__file__).resolve().parent.parent
SD_ROOT = Path("/Volumes/R36HD")
COVERS_DIR = BASE_DIR / "covers"
IDX_CACHE = Path.home() / ".cache" / "r36hd-studio" / "libretro-index"
TMP_DIR = BASE_DIR / "cache" / "cover_recovery"
UA = "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0 Safari/537.36"

LIBRETRO_REPOS: dict[str, list[str]] = {
    "snes": ["Nintendo_-_Super_Nintendo_Entertainment_System"],
    "sega": ["Sega_-_Mega_Drive_-_Genesis"],
    "gba":  ["Nintendo_-_Game_Boy_Advance"],
    "gb":   ["Nintendo_-_Game_Boy_Color", "Nintendo_-_Game_Boy"],
    "SMS":  ["Sega_-_Master_System_-_Mark_III"],
    "gg":   ["Sega_-_Game_Gear"],
    "nes":  ["Nintendo_-_Nintendo_Entertainment_System"],
    "32x":  ["Sega_-_32X"],
    "ngpc": ["SNK_-_Neo_Geo_Pocket_Color"],
}

STOP = {"the", "a", "an", "of", "and", "in", "on", "to", "for", "usa", "europe", "japan", "world", "en", "pt", "br", "rev", "v1", "beta", "proto", "fr", "de", "es", "it"}


def tokenize(s: str) -> set[str]:
    s = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", s)
    s = re.sub(r"^(?:0\d{1,3}|\d{1,4})\s*[-._]\s+", "", s)
    return {t for t in re.findall(r"[a-z0-9]+", s.lower()) if t not in STOP}


def fetch_bytes(url: str, timeout: int = 12) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.read()
    except Exception:
        return b""


def load_cached_repo_entries(repo: str) -> list[tuple[set[str], str, str]]:
    cf = IDX_CACHE / f"{repo}.json"
    if not cf.exists():
        return []
    raw = json.loads(cf.read_text("utf-8"))
    names = raw if isinstance(raw, list) else raw.get("entries", raw.get("files", []))
    out = []
    for n in names:
        fn = n if isinstance(n, str) else str(n)
        if not fn.lower().endswith(".png"):
            continue
        url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Boxarts/{urllib.parse.quote(fn, safe='')}"
        out.append((tokenize(Path(fn).stem), fn, url))
    return out


def best_match(q_toks: set[str], index: list[tuple[set[str], str, str]], min_score: float = 0.58) -> str | None:
    if not q_toks:
        return None
    best_s, best_u = 0.0, None
    for itoks, fn, url in index:
        if not itoks:
            continue
        inter = len(q_toks & itoks)
        if inter == 0:
            continue
        score = inter / max(len(q_toks), len(itoks))
        if q_toks <= itoks and len(q_toks) >= 2:
            score = max(score, 0.78)
        if "(USA)" in fn or "(World)" in fn:
            score += 0.02
        if score > best_s:
            best_s = score
            best_u = url
    return best_u if best_s >= min_score else None


def search_launchbox_cover(title: str) -> str | None:
    clean = re.sub(r"\([^)]*\)|\[[^\]]*\]", "", title)
    clean = re.sub(r"\s+-\s+", " ", clean).strip()
    if len(clean) < 3:
        return None
    page = fetch_bytes(f"https://gamesdb.launchbox-app.com/games/results/{urllib.parse.quote(clean)}", timeout=10).decode("utf-8", errors="replace")
    if not page:
        return None
    imgs = re.findall(r'https://images\.launchbox-app\.com/[A-Za-z0-9_./-]+\.(?:jpg|jpeg|png)', page)
    if imgs:
        return imgs[0]
    links = re.findall(r'href="(/games/details/\d+[^"]*)"', page)
    if links:
        det = fetch_bytes(f"https://gamesdb.launchbox-app.com{links[0]}", timeout=10).decode("utf-8", errors="replace")
        imgs = re.findall(r'https://images\.launchbox-app\.com/[A-Za-z0-9_./-]+\.(?:jpg|jpeg|png)', det)
        if imgs:
            return imgs[0]
    return None


def resize_to_png250(raw_bytes: bytes, dst_png: Path) -> bool:
    if len(raw_bytes) < 500:
        return False
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    dst_png.parent.mkdir(parents=True, exist_ok=True)
    tmp = TMP_DIR / f"tmp_{os.getpid()}_{abs(hash(str(dst_png))) % 999999}.img"
    tmp.write_bytes(raw_bytes)
    r = subprocess.run(
        ["sips", "-s", "format", "png", "-Z", "400", str(tmp), "--out", str(dst_png)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    tmp.unlink(missing_ok=True)
    return r.returncode == 0 and dst_png.exists() and dst_png.stat().st_size > 400


def main():
    rows = list(csv.DictReader((BASE_DIR / "curator-data" / "catalog.tsv").open("r", encoding="utf-8"), delimiter="\t"))
    missing = []
    for r in rows:
        if r["available"] != "1" or r["orig_cover"] or r["ptbr_cover"]:
            continue
        rom_p = r["orig_path"] or r["ptbr_path"]
        if not rom_p:
            continue
        local_rom = Path(rom_p.replace("/mnt/sdcard/", str(SD_ROOT) + "/"))
        if not local_rom.exists():
            continue
        dst_sd = local_rom.parent / ".res" / f"{local_rom.stem}.png"
        if dst_sd.exists() and dst_sd.stat().st_size > 400:
            continue
        missing.append((r["platform"], r["title"], local_rom))

    print(f"Recovering {len(missing)} missing covers using ROM Header + No-Intro CRC32 + Libretro GitHub Index + LaunchBox DB...")
    indices = {plat: [e for repo in repos for e in load_cached_repo_entries(repo)] for plat, repos in LIBRETRO_REPOS.items()}
    print("Loaded cached Libretro Boxart entries:", {p: len(v) for p, v in indices.items()})

    stats = {"LibretroCRC": 0, "LibretroFuzzy": 0, "LaunchBox": 0, "Miss": 0}
    still_missing: list[tuple[str, str, Path]] = []

    # Pass 1: Fast parallel ROM CRC32 / Header -> Libretro Boxarts (10 workers, no LaunchBox rate limit!)
    def pass1(item):
        plat, title, rom_path = item
        dst_sd = rom_path.parent / ".res" / f"{rom_path.stem}.png"
        dst_repo = COVERS_DIR / plat / f"{rom_path.stem}.png"
        idx = indices.get(plat, [])
        # First try direct title fuzzy match
        url = best_match(tokenize(title) | tokenize(rom_path.stem), idx, min_score=0.58)
        method = "LibretroFuzzy"
        # If no direct match, sniff real ROM header + No-Intro CRC32!
        if not url:
            try:
                info = rom_scanner.analyze_rom(rom_path, fetch_web=False)
                off = info.get("official_name") or ""
                hdr = info.get("header_title") or ""
                q2 = tokenize(off) | tokenize(hdr)
                if q2:
                    url = best_match(q2, idx, min_score=0.55)
                    method = "LibretroCRC"
            except Exception:
                pass
        if url:
            raw = fetch_bytes(url, timeout=12)
            if not raw and "/Named_Boxarts/" in url:
                raw = fetch_bytes(url.replace("/Named_Boxarts/", "/Named_Titles/"), timeout=12)
            if resize_to_png250(raw, dst_sd):
                dst_repo.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(dst_sd, dst_repo)
                return (method, None)
        return ("PendingLB", item)

    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as ex:
        for i, (res, rem) in enumerate(ex.map(pass1, missing), 1):
            if res == "PendingLB":
                still_missing.append(rem)
            else:
                stats[res] += 1
            if i % 80 == 0 or i == len(missing):
                print(f"  Pass 1 (CRC32 + Libretro): {i}/{len(missing)} | {stats} | remaining for LaunchBox: {len(still_missing)}", flush=True)

    # Pass 2: Polite 2-worker LaunchBox GamesDB fallback (0.35s spacing so zero 429!)
    # Prioritize SNES/MD/GB/SMS first (and Taiwan 16 Mahjong II!)
    still_missing.sort(key=lambda x: (0 if x[0] != "gba" else 1, x[1]))
    print(f"Pass 2: Polite LaunchBox GamesDB lookup for {len(still_missing)} remaining games...")
    for i, (plat, title, rom_path) in enumerate(still_missing, 1):
        dst_sd = rom_path.parent / ".res" / f"{rom_path.stem}.png"
        dst_repo = COVERS_DIR / plat / f"{rom_path.stem}.png"
        lb_q = "Taiwan 16 Mahjong II" if "16 zhang mahjong" in title.lower() else title
        try:
            # Try official No-Intro name if title looks mangled
            info = rom_scanner.analyze_rom(rom_path, fetch_web=False)
            if info.get("official_name") and info["official_name"] != rom_path.stem:
                lb_q = info["official_name"]
        except Exception:
            pass
        u = search_launchbox_cover(lb_q)
        if u and resize_to_png250(fetch_bytes(u, timeout=12), dst_sd):
            dst_repo.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(dst_sd, dst_repo)
            stats["LaunchBox"] += 1
        else:
            stats["Miss"] += 1
        time.sleep(0.28)
        if i % 30 == 0 or i == len(still_missing):
            print(f"  Pass 2 (LaunchBox): {i}/{len(still_missing)} | {stats}", flush=True)

    print(f"DONE missing cover recovery: {stats}")


if __name__ == "__main__":
    main()
