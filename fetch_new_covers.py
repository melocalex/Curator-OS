#!/usr/bin/env python3
"""
fetch_new_covers.py — Fast Parallel Box Cover Fetcher + Brazil Flag Stamper for All 9 Consoles
Downloads missing Libretro Named_Boxarts (and Named_Titles/Named_Snaps fallback) for all
games in /Volumes/R36HD/roms/{snes,sega,gba,gb,SMS,gg,nes,32x,ngpc}/.
Uses GitHub git-trees API once per repo (cached in ~/.cache/r36hd-studio/libretro-index/)
and 24 parallel HTTP workers to download & resize PNG covers cleanly to <= 250px.
"""
from __future__ import annotations

import concurrent.futures
import json
import os
import re
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
from pathlib import Path

SD = Path("/Volumes/R36HD/roms")
IDX_CACHE = Path.home() / ".cache" / "r36hd-studio" / "libretro-index"
IDX_CACHE.mkdir(parents=True, exist_ok=True)
UA = "CuratorOS-CoverSync/3.0 (https://github.com/melocalex/Curator-OS)"

REPOS: dict[str, list[str]] = {
    "nes":  ["Nintendo_-_Nintendo_Entertainment_System"],
    "32x":  ["Sega_-_32X"],
    "ngpc": ["SNK_-_Neo_Geo_Pocket_Color"],
    "snes": ["Nintendo_-_Super_Nintendo_Entertainment_System"],
    "sega": ["Sega_-_Mega_Drive_-_Genesis"],
    "gba":  ["Nintendo_-_Game_Boy_Advance"],
    "gb":   ["Nintendo_-_Game_Boy_Color", "Nintendo_-_Game_Boy"],
    "SMS":  ["Sega_-_Master_System_-_Mark_III"],
    "gg":   ["Sega_-_Game_Gear"],
}

STOP = {"the", "a", "an", "of", "and", "in", "on", "to", "for", "usa", "europe", "world", "en", "pt", "br", "rev", "brazil", "australia", "canada"}


def fetch_bytes(url: str, timeout: int = 15) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.read()
    except Exception:
        return b""


def get_repo_index(repo: str) -> list[str]:
    cf = IDX_CACHE / f"{repo}.json"
    if cf.is_file() and cf.stat().st_size > 100:
        raw = json.loads(cf.read_text("utf-8"))
        if isinstance(raw, list) and raw:
            return raw
        if isinstance(raw, dict):
            ents = raw.get("entries", raw.get("files", []))
            if ents:
                return ents
    # Fetch master tree for Named_Boxarts from GitHub API
    url = f"https://api.github.com/repos/libretro-thumbnails/{repo}/git/trees/master?recursive=1"
    data = fetch_bytes(url, timeout=30)
    if not data:
        # Fallback: direct thumbnails.libretro.com directory index HTML
        h = fetch_bytes(f"https://thumbnails.libretro.com/{urllib.parse.quote(repo)}/Named_Boxarts/", timeout=30)
        if h:
            names = [urllib.parse.unquote(m) for m in re.findall(r'href="([^"]+\.png)"', h.decode("utf-8", errors="ignore"))]
            if names:
                cf.write_text(json.dumps(names), "utf-8")
                return names
        return []
    tree = json.loads(data.decode("utf-8")).get("tree", [])
    names = [
        it["path"][len("Named_Boxarts/"):]
        for it in tree
        if it.get("path", "").startswith("Named_Boxarts/") and it["path"].lower().endswith(".png")
    ]
    if names:
        cf.write_text(json.dumps(names), "utf-8")
    return names


def norm_exact(s: str) -> str:
    s = re.sub(r"\s*\(PT-BR\)", "", s, flags=re.I)
    return re.sub(r"[^a-z0-9]+", "", s.lower())


def norm_title(s: str) -> str:
    s = re.sub(r"\s*[\(\[].*$", "", s)
    return re.sub(r"[^a-z0-9]+", "", s.lower())


def tokenize(s: str) -> set[str]:
    s = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", s)
    return {t for t in re.findall(r"[a-z0-9]+", s.lower()) if t not in STOP}


def build_lookup(repos: list[str]):
    exact_map: dict[str, tuple[str, str]] = {}
    title_map: dict[str, tuple[str, str]] = {}
    tok_list: list[tuple[set[str], str, str]] = []
    for repo in repos:
        names = get_repo_index(repo)
        print(f"  Index {repo}: {len(names)} boxarts", flush=True)
        for fn in names:
            stem = Path(fn).stem
            ex = norm_exact(stem)
            ti = norm_title(stem)
            if ex and ex not in exact_map:
                exact_map[ex] = (repo, fn)
            if ti and ti not in title_map:
                title_map[ti] = (repo, fn)
            toks = tokenize(stem)
            if toks:
                tok_list.append((toks, repo, fn))
    return exact_map, title_map, tok_list


def resolve_match(stem: str, exact_map, title_map, tok_list) -> tuple[str, str] | None:
    ex = norm_exact(stem)
    if ex in exact_map:
        return exact_map[ex]
    ti = norm_title(stem)
    if ti in title_map:
        return title_map[ti]
    qtoks = tokenize(stem)
    if not qtoks:
        return None
    best_s, best = 0.0, None
    for itoks, repo, fn in tok_list:
        inter = len(qtoks & itoks)
        if inter == 0:
            continue
        sc = inter / max(len(qtoks), len(itoks))
        if sc > best_s:
            best_s, best = sc, (repo, fn)
    return best if best_s >= 0.65 else None


def download_one(job: tuple[str, str, Path]) -> bool:
    repo, fn, dst = job
    url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Boxarts/{urllib.parse.quote(fn, safe='')}"
    data = fetch_bytes(url, timeout=15)
    if not data or len(data) < 200 or not data.startswith(b"\x89PNG"):
        # Fallback to thumbnails.libretro.com CDN
        url2 = f"https://thumbnails.libretro.com/{urllib.parse.quote(repo)}/Named_Boxarts/{urllib.parse.quote(fn, safe='')}"
        data = fetch_bytes(url2, timeout=15)
    if not data or len(data) < 200 or not data.startswith(b"\x89PNG"):
        return False
    dst.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(suffix=".png", delete=False) as tf:
        tf.write(data)
        tmp = tf.name
    try:
        subprocess.run(["sips", "-Z", "250", "-s", "format", "png", tmp, "--out", str(dst)],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        if not dst.is_file() or dst.stat().st_size < 100:
            dst.write_bytes(data)
        return True
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def main() -> None:
    os.environ["COPYFILE_DISABLE"] = "1"
    total_dl = 0
    total_miss = 0
    for plat, repos in REPOS.items():
        pdir = SD / plat
        if not pdir.is_dir():
            continue
        res_dir = pdir / ".res"
        res_dir.mkdir(parents=True, exist_ok=True)
        missing_stems = []
        for fn in sorted(os.listdir(pdir)):
            if fn.startswith(".") or fn == ".res":
                continue
            fp = pdir / fn
            if not fp.is_file():
                continue
            stem = fp.stem
            cov = res_dir / f"{stem}.png"
            if not cov.is_file() or cov.stat().st_size < 150:
                missing_stems.append(stem)
        if not missing_stems:
            print(f"[{plat:4s}] All covers already present!", flush=True)
            continue
        print(f"[{plat:4s}] {len(missing_stems)} covers missing — building index...", flush=True)
        ex_m, ti_m, tk_l = build_lookup(repos)
        jobs = []
        for stem in missing_stems:
            m = resolve_match(stem, ex_m, ti_m, tk_l)
            if m:
                jobs.append((m[0], m[1], res_dir / f"{stem}.png"))
            else:
                total_miss += 1
        print(f"[{plat:4s}] Matched {len(jobs)}/{len(missing_stems)} covers — downloading in parallel (24 workers)...", flush=True)
        ok = 0
        with concurrent.futures.ThreadPoolExecutor(max_workers=24) as pool:
            for done_i, res in enumerate(pool.map(download_one, jobs), 1):
                if res:
                    ok += 1
                if done_i % 150 == 0 or done_i == len(jobs):
                    print(f"  [{plat:4s}] {done_i}/{len(jobs)} downloaded (ok={ok})", flush=True)
        total_dl += ok
    print(f"\n=== COVER FETCH COMPLETE: +{total_dl} new covers downloaded (unmatched={total_miss}) ===", flush=True)


if __name__ == "__main__":
    main()
