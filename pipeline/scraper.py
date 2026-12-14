"""Fast, cached Libretro Thumbnails box art scraper for TreeFrogUI (.res/ PNGs)."""
from __future__ import annotations

import difflib
import json
import os
import re
import subprocess
import tempfile
import time
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
from typing import Any, Callable

from pipeline.patcher import find_cover_path, normalize_title
from studio.systems import SystemDef, is_rom_file, resolve_system

CACHE_DIR = Path.home() / ".cache" / "r36hd-studio" / "libretro-index"
CACHE_TTL_SEC = 7 * 24 * 3600
USER_AGENT = "R36HD-Studio/1.0"

ROMAN_MAP = {
    " ii": " 2", " iii": " 3", " iv": " 4", " v": " 5", " vi": " 6",
    " vii": " 7", " viii": " 8", " ix": " 9", " x": " 10",
}


def _http_get_json(url: str, timeout: int = 25) -> Any:
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8"))


def _http_get_bytes(url: str, timeout: int = 25) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return resp.read()


def get_repo_boxarts(repo_name: str, force_refresh: bool = False) -> list[str]:
    """Fetch & cache the list of PNG filenames in Named_Boxarts for a libretro-thumbnails repo."""
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    cache_file = CACHE_DIR / f"{repo_name}.json"
    if not force_refresh and cache_file.is_file():
        age = time.time() - cache_file.stat().st_mtime
        if age < CACHE_TTL_SEC:
            try:
                return json.loads(cache_file.read_text("utf-8"))
            except Exception:
                pass

    root = _http_get_json(f"https://api.github.com/repos/libretro-thumbnails/{repo_name}/git/trees/master")
    box_sha = None
    for item in root.get("tree", []):
        if item.get("path") == "Named_Boxarts":
            box_sha = item.get("sha")
            break
    if not box_sha:
        return []

    sub = _http_get_json(f"https://api.github.com/repos/libretro-thumbnails/{repo_name}/git/trees/{box_sha}")
    names = [item["path"] for item in sub.get("tree", []) if item.get("path", "").lower().endswith(".png")]
    cache_file.write_text(json.dumps(names), "utf-8")
    return names


def _region_score(filename: str) -> int:
    low = filename.lower()
    if "(usa)" in low:
        return 0
    if "(usa, europe)" in low or "(world)" in low:
        return 1
    if "(europe)" in low:
        return 2
    if "(japan, usa)" in low:
        return 3
    if "(brazil)" in low:
        return 4
    if "(japan)" in low:
        return 6
    return 5


def _norm_key(name: str) -> str:
    n = normalize_title(name)
    # Strip trailing pt-br / translation markers if present
    n = re.sub(r"\b(?:pt br|ptbr|br|traduzido)\b", " ", n)
    n = re.sub(r"\s+", " ", n).strip()
    return n


def _norm_roman(n: str) -> str:
    s = f" {n} "
    for k, v in ROMAN_MAP.items():
        s = s.replace(k + " ", v + " ")
    return s.strip()


class ThumbnailIndex:
    """Fast normalized lookup table over one or more libretro-thumbnails repos."""

    def __init__(self, repos: tuple[str, ...]):
        self.repos = repos
        self.exact: dict[str, tuple[str, str]] = {}          # norm -> (repo, png_name)
        self.roman: dict[str, tuple[str, str]] = {}          # roman_norm -> (repo, png_name)
        self.compact: dict[str, tuple[str, str]] = {}        # spaceless -> (repo, png_name)
        self.by_first_word: dict[str, list[tuple[str, str, str]]] = {}  # word -> [(norm, repo, png)]
        self.all_entries: list[tuple[str, str, str]] = []

        for repo in repos:
            try:
                names = get_repo_boxarts(repo)
            except Exception:
                names = []
            # Sort so preferred regions (USA > World > Europe > Japan) win collisions
            names.sort(key=lambda fn: (_region_score(fn), len(fn), fn))
            for fn in names:
                nk = _norm_key(fn)
                if not nk:
                    continue
                if nk not in self.exact:
                    self.exact[nk] = (repo, fn)
                    rk = _norm_roman(nk)
                    self.roman.setdefault(rk, (repo, fn))
                    ck = nk.replace(" ", "")
                    self.compact.setdefault(ck, (repo, fn))
                    fw = nk.split()[0]
                    self.by_first_word.setdefault(fw, []).append((nk, repo, fn))
                    self.all_entries.append((nk, repo, fn))

    def match(self, rom_filename: str, min_ratio: float = 0.78) -> tuple[str, str, float] | None:
        nk = _norm_key(rom_filename)
        if not nk:
            return None

        # 1. Exact normalized match
        if nk in self.exact:
            repo, fn = self.exact[nk]
            return repo, fn, 1.0

        # 2. Roman numeral normalized match (e.g. Final Fantasy II <-> Final Fantasy 2)
        rk = _norm_roman(nk)
        if rk in self.roman:
            repo, fn = self.roman[rk]
            return repo, fn, 0.98

        # 3. Spaceless match (e.g. RidgeRacerR4 <-> Ridge Racer R4)
        ck = nk.replace(" ", "")
        if ck in self.compact:
            repo, fn = self.compact[ck]
            return repo, fn, 0.96

        # 4. Token / fuzzy match restricted to candidates sharing first word or any significant word
        tokens = nk.split()
        candidates: dict[str, tuple[str, str]] = {}
        if tokens and tokens[0] in self.by_first_word:
            for c_nk, repo, fn in self.by_first_word[tokens[0]]:
                candidates[c_nk] = (repo, fn)

        # If small pool or no first-word hit, broaden slightly by longest word
        if len(candidates) < 25 and tokens:
            long_tok = max(tokens, key=len)
            if len(long_tok) >= 4:
                for c_nk, repo, fn in self.all_entries:
                    if long_tok in c_nk:
                        candidates[c_nk] = (repo, fn)
                        if len(candidates) >= 250:
                            break

        best_score = 0.0
        best_hit: tuple[str, str] | None = None
        tset = set(tokens)
        for c_nk, (repo, fn) in candidates.items():
            # Fast sequence match + token overlap
            cset = set(c_nk.split())
            if not (tset & cset):
                continue
            r1 = difflib.SequenceMatcher(None, nk, c_nk).ratio()
            r2 = difflib.SequenceMatcher(None, rk, _norm_roman(c_nk)).ratio()
            tok_jaccard = len(tset & cset) / max(1, len(tset | cset))
            score = max(r1, r2) * 0.72 + tok_jaccard * 0.28
            if score > best_score:
                best_score = score
                best_hit = (repo, fn)

        if best_hit and best_score >= min_ratio:
            return best_hit[0], best_hit[1], round(best_score, 3)
        return None


def download_and_resize_cover(repo: str, png_name: str, dest_png: Path, max_dim: int = 250) -> bool:
    """Download PNG from raw.githubusercontent.com and downscale cleanly to <=250px via macOS sips."""
    encoded = urllib.parse.quote(png_name, safe="")
    url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Boxarts/{encoded}"
    raw = _http_get_bytes(url, timeout=25)
    dest_png.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(suffix=".png", delete=False) as tf:
        tf.write(raw)
        tmp = Path(tf.name)
    try:
        # Downscale only if larger than max_dim (250px fits TreeFrogUI's 250x200 preview cleanly)
        res = subprocess.run(
            ["sips", "-Z", str(max_dim), "-s", "format", "png", str(tmp), "--out", str(dest_png)],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            env={**os.environ, "COPYFILE_DISABLE": "1"},
        )
        if res.returncode != 0 or not dest_png.is_file():
            dest_png.write_bytes(raw)
        # Ensure no stray AppleDouble resource fork
        ad = dest_png.with_name(f"._{dest_png.name}")
        if ad.exists():
            ad.unlink(missing_ok=True)
        return True
    finally:
        tmp.unlink(missing_ok=True)


def scrape_folder(
    folder_path: Path,
    system: SystemDef,
    overwrite: bool = False,
    workers: int = 10,
    progress_cb: Callable[[dict[str, Any]], None] | None = None,
) -> dict[str, Any]:
    """Scrape box art for all ROMs in a single TreeFrogUI roms/<system>/ folder."""
    roms = sorted(
        [p for p in folder_path.iterdir() if p.is_file() and is_rom_file(p.name, system)],
        key=lambda p: p.name.lower(),
    )
    res_dir = folder_path / ".res"
    res_dir.mkdir(exist_ok=True)

    index = ThumbnailIndex(system.thumbnail_repos)

    to_fetch: list[tuple[Path, str, str, float]] = []
    skipped = 0
    unmatched: list[str] = []

    for rom in roms:
        if not overwrite and find_cover_path(rom) is not None:
            skipped += 1
            continue
        hit = index.match(rom.name)
        if hit:
            to_fetch.append((rom, hit[0], hit[1], hit[2]))
        else:
            unmatched.append(rom.name)

    downloaded = 0
    failed = 0
    total = len(roms)
    done = skipped + len(unmatched)

    if progress_cb:
        progress_cb({
            "folder": folder_path.name,
            "system": system.name,
            "total": total,
            "done": done,
            "downloaded": downloaded,
            "skipped": skipped,
            "unmatched": len(unmatched),
            "failed": failed,
            "queued": len(to_fetch),
        })

    def _job(item: tuple[Path, str, str, float]) -> tuple[str, bool, str]:
        rom, repo, png_name, score = item
        dest = res_dir / f"{rom.stem}.png"
        try:
            ok = download_and_resize_cover(repo, png_name, dest)
            return rom.name, ok, png_name
        except Exception as exc:
            return rom.name, False, str(exc)

    with ThreadPoolExecutor(max_workers=workers) as pool:
        futs = [pool.submit(_job, item) for item in to_fetch]
        for fut in as_completed(futs):
            rom_name, ok, detail = fut.result()
            done += 1
            if ok:
                downloaded += 1
            else:
                failed += 1
            if progress_cb and (done % 5 == 0 or done == total):
                progress_cb({
                    "folder": folder_path.name,
                    "system": system.name,
                    "total": total,
                    "done": done,
                    "downloaded": downloaded,
                    "skipped": skipped,
                    "unmatched": len(unmatched),
                    "failed": failed,
                    "last": rom_name,
                })

    return {
        "folder": folder_path.name,
        "system": system.name,
        "total": total,
        "downloaded": downloaded,
        "skipped": skipped,
        "unmatched_count": len(unmatched),
        "unmatched_sample": unmatched[:25],
        "failed": failed,
    }
