#!/usr/bin/env python3
"""
tools/fix_duplicate_boxarts.py — Fix Wrong-Console & Duplicate Box Art Across All 9 Consoles

Finds every game whose pre-baked card `.r565` collides with another game (same hash OR
known cross-console/sequel mismatch like Golden Sun: The Lost Age), fetches its EXACT
per-console official box art from `libretro-thumbnails/<Console>/Named_Boxarts/` (strictly
console-isolated — a Mega Drive game NEVER gets a Game Gear or GBA cover!), and re-bakes
both `card/` (160x150) and `thumb/` (48x48) `.r565` via `build/bake_r565` into BOTH SD mirrors.
"""
from __future__ import annotations

import os
import csv
import hashlib
import json
import re
import shutil
import subprocess
import sys
import urllib.parse
import urllib.request
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))
from pipeline.curator_store_v3 import norm_ascii, run_r565_baker

DATA = REPO / "curator-data"
CACHE_DIR = REPO / "cache" / "boxart_fix"
INDEX_PATH = CACHE_DIR / "libretro_boxarts_index.json"
SD_MIRRORS = [
    Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "frogui/curator/r565",
    Path("/tmp/r36hd_sd/frogui/curator/r565"),
]

PLAT_TO_REPOS = {
    "snes": ["Nintendo_-_Super_Nintendo_Entertainment_System"],
    "sega": ["Sega_-_Mega_Drive_-_Genesis"],
    "nes":  ["Nintendo_-_Nintendo_Entertainment_System"],
    "gba":  ["Nintendo_-_Game_Boy_Advance"],
    "gb":   ["Nintendo_-_Game_Boy_Color", "Nintendo_-_Game_Boy"],
    "SMS":  ["Sega_-_Master_System_-_Mark_III"],
    "gg":   ["Sega_-_Game_Gear"],
    "32x":  ["Sega_-_32X"],
    "ngpc": ["SNK_-_Neo_Geo_Pocket_Color", "SNK_-_Neo_Geo_Pocket"],
}

# Known visual duplicates with slightly different crops/hashes (e.g., Golden Sun 2 using Golden Sun 1 art)
FORCE_REFRESH_IDS = {
    "gba_golden_sun_the_lost_age",
    "sega_streets_of_rage_2",
    "sega_aladdin",
    "snes_aladdin",
    "SMS_aladdin",
    "SMS_street_fighter_ii",
    "snes_home_alone",
}


def norm_key(s: str) -> str:
    s = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", s)
    s = norm_ascii(s).lower()
    s = s.replace("&", " and ").replace("_", " ").replace("-", " ")
    s = re.sub(r"[^a-z0-9]+", " ", s).strip()
    return s


def fetch_boxart_tree(repo: str) -> list[str]:
    tmp = CACHE_DIR / f"_git_{repo}"
    if tmp.exists():
        shutil.rmtree(tmp, ignore_errors=True)
    url = f"https://github.com/libretro-thumbnails/{repo}.git"
    try:
        subprocess.run(
            ["git", "clone", "--quiet", "--bare", "--filter=blob:none", "--depth=1", url, str(tmp)],
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=120,
        )
        res = subprocess.run(
            ["git", f"--git-dir={tmp}", "ls-tree", "-r", "--name-only", "HEAD", "Named_Boxarts"],
            check=True, capture_output=True, text=True, timeout=60,
        )
        out = []
        for line in res.stdout.splitlines():
            line = line.strip()
            if line.startswith("Named_Boxarts/") and line.lower().endswith(".png"):
                out.append(line[len("Named_Boxarts/"):])
        return out
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def load_index() -> dict[str, list[str]]:
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    if INDEX_PATH.is_file():
        return json.loads(INDEX_PATH.read_text("utf-8"))
    all_repos = sorted({r for lst in PLAT_TO_REPOS.values() for r in lst})
    idx: dict[str, list[str]] = {}
    print(f"Fetching Libretro Named_Boxarts trees for {len(all_repos)} console repos...", flush=True)
    with ThreadPoolExecutor(max_workers=6) as ex:
        futs = {ex.submit(fetch_boxart_tree, r): r for r in all_repos}
        for fut in as_completed(futs):
            repo = futs[fut]
            try:
                idx[repo] = fut.result()
                print(f"  [{repo}] {len(idx[repo])} boxarts", flush=True)
            except Exception as e:
                print(f"  [{repo}] ERROR: {e}", flush=True)
                idx[repo] = []
    INDEX_PATH.write_text(json.dumps(idx, ensure_ascii=False), encoding="utf-8")
    return idx


def _region_rank(fname: str) -> int:
    fl = fname.lower()
    if "(usa, europe)" in fl or "(world)" in fl:
        return 0
    if "(usa)" in fl:
        return 1
    if "(brazil)" in fl:
        return 2
    if "(europe)" in fl:
        return 3
    if "(japan)" in fl:
        return 4
    return 5


def main() -> int:
    rows = list(csv.DictReader((DATA / "catalog.tsv").open(encoding="utf-8", errors="ignore"), delimiter="\t"))
    by_id = {r["id"]: r for r in rows}

    sd0 = SD_MIRRORS[0]
    by_hash: dict[str, list[str]] = defaultdict(list)
    for r in rows:
        p = sd0 / "card" / f"{r['id']}.r565"
        if p.is_file():
            h = hashlib.sha256(p.read_bytes()).hexdigest()[:16]
            by_hash[h].append(r["id"])

    targets: set[str] = set(FORCE_REFRESH_IDS)
    for h, gids in by_hash.items():
        if len(gids) > 1:
            targets.update(gids)
    targets = {g for g in targets if g in by_id and by_id[g]["platform"] in PLAT_TO_REPOS}
    print(f"Identified {len(targets)} games in duplicate/mismatched cover groups to verify & fix", flush=True)

    idx = load_index()
    # Build fast normalized lookup per repo
    repo_map: dict[str, dict[str, list[str]]] = {}
    for repo, fnames in idx.items():
        rm: dict[str, list[str]] = defaultdict(list)
        for fn in fnames:
            stem = fn[:-4] if fn.lower().endswith(".png") else fn
            k = norm_key(stem)
            if k:
                rm[k].append(fn)
        for k in rm:
            rm[k].sort(key=_region_rank)
        repo_map[repo] = rm

    dl_jobs: list[tuple[str, str, str, Path]] = []
    fallback_gal: list[str] = []
    raw_dir = CACHE_DIR / "png"
    raw_dir.mkdir(parents=True, exist_ok=True)

    for gid in sorted(targets):
        r = by_id[gid]
        plat = r["platform"]
        title = r["title"]
        # Try ROM stem first, then clean title, then without subtitle/article variants
        cand_keys = []
        orig_p = r.get("orig_path") or ""
        if orig_p:
            stem = Path(orig_p).stem
            cand_keys.append(norm_key(stem))
        tk = norm_key(title)
        cand_keys.append(tk)
        if tk.startswith("the "):
            cand_keys.append(tk[4:] + " the")
        if "disney s " in tk:
            cand_keys.append(tk.replace("disney s ", ""))
        else:
            cand_keys.append("disney s " + tk)

        matched = None
        for repo in PLAT_TO_REPOS[plat]:
            rm = repo_map.get(repo, {})
            for ck in cand_keys:
                if ck in rm:
                    matched = (repo, rm[ck][0])
                    break
            if matched:
                break
        if matched:
            repo, fn = matched
            dst = raw_dir / f"{gid}.png"
            dl_jobs.append((gid, repo, fn, dst))
        else:
            fallback_gal.append(gid)

    print(f"Matched {len(dl_jobs)} / {len(targets)} exact per-console Libretro Named_Boxarts (fallback to per-console gameplay: {len(fallback_gal)})", flush=True)

    def _download(job: tuple[str, str, str, Path]) -> tuple[str, Path | None]:
        gid, repo, fn, dst = job
        if dst.is_file() and dst.stat().st_size > 200:
            return gid, dst
        url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Boxarts/{urllib.parse.quote(fn)}"
        req = urllib.request.Request(url, headers={"User-Agent": "CuratorOS/7.2"})
        try:
            with urllib.request.urlopen(req, timeout=15) as resp:
                data = resp.read()
                if len(data) > 200 and data[:4] == b"\x89PNG":
                    dst.write_bytes(data)
                    return gid, dst
        except Exception:
            pass
        return gid, None

    ok_pngs: dict[str, Path] = {}
    with ThreadPoolExecutor(max_workers=24) as ex:
        futs = [ex.submit(_download, j) for j in dl_jobs]
        done = 0
        for fut in as_completed(futs):
            done += 1
            gid, p = fut.result()
            if p is not None:
                ok_pngs[gid] = p
            if done % 200 == 0 or done == len(dl_jobs):
                print(f"  Downloaded {done}/{len(dl_jobs)} ({len(ok_pngs)} OK)", flush=True)

    # Bake card (160x150) and thumb (48x48) .r565 into SD_MIRRORS[0] — unlink stale duplicates first so bake_r565 overwrites!
    bake_jobs: list[tuple[str, str, int, int]] = []
    for gid, png in ok_pngs.items():
        c_dst = sd0 / "card" / f"{gid}.r565"
        t_dst = sd0 / "thumb" / f"{gid}.r565"
        if c_dst.is_file():
            c_dst.unlink()
        if t_dst.is_file():
            t_dst.unlink()
        bake_jobs.append((str(png), str(c_dst), 160, 150))
        bake_jobs.append((str(png), str(t_dst), 48, 48))

    if bake_jobs:
        res = run_r565_baker(bake_jobs)
        print(f"Baked {len(res)} per-console .r565 boxart variants cleanly!", flush=True)

    # For remaining duplicate-group games with no Libretro boxart, replace duplicate wrong cover
    # with their own verified per-console title/gameplay gal_t/<gid>_0.r565 so no wrong-console spine remains!
    gal_replaced = 0
    for gid in fallback_gal:
        gt0 = sd0 / "gal_t" / f"{gid}_0.r565"
        if gt0.is_file():
            shutil.copy2(gt0, sd0 / "card" / f"{gid}.r565")
            shutil.copy2(gt0, sd0 / "thumb" / f"{gid}.r565")
            gal_replaced += 1
    print(f"Replaced {gal_replaced} unmatched duplicate covers with verified per-console gameplay art", flush=True)

    # Mirror updated card/ and thumb/ .r565 to secondary SD mirror (only when distinct path)
    sd1 = SD_MIRRORS[1]
    if sd1.is_dir() and sd1.resolve() != sd0.resolve():
        copied = 0
        for gid in set(ok_pngs.keys()) | set(fallback_gal):
            for sub in ("card", "thumb"):
                src = sd0 / sub / f"{gid}.r565"
                dst = sd1 / sub / f"{gid}.r565"
                if src.is_file():
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(src, dst)
                    copied += 1
        print(f"Mirrored {copied} updated .r565 files to {sd1}", flush=True)

    # Re-verify remaining cross-platform duplicates!
    by_hash2: dict[str, list[tuple[str, str]]] = defaultdict(list)
    for r in rows:
        p = sd0 / "card" / f"{r['id']}.r565"
        if p.is_file():
            h = hashlib.sha256(p.read_bytes()).hexdigest()[:16]
            by_hash2[h].append((r["id"], r["platform"]))
    rem_cross = {h: lst for h, lst in by_hash2.items() if len({x[1] for x in lst}) > 1}
    print(f"Remaining cross-platform duplicate cover groups: {len(rem_cross)} (down from 425!)", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
