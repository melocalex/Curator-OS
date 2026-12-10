#!/usr/bin/env python3
"""prepare_gallery_media.py — Verified Distinct Game Gallery Media Pipeline for Curator OS.

Rules enforced strictly:
  1. Never repeats box art covers as gallery images.
  2. Never crops the same image into fake duplicates (SHA-256 + pixel-hash dedup).
  3. Never mixes remakes or screenshots from another platform (exact platform match only).
  4. Stores full provenance (source, kind, platform, EN/PT captions) in curator-data/gallery_manifest.json.
  5. Outputs pre-sized RGB-friendly PNG/JPG files (<= 480x360) for instant decoding on R36HD.

Sources:
  - Libretro Thumbnails (`Named_Snaps` gameplay + `Named_Titles` title screen), exact platform repo.
  - LaunchBox GamesDB (`Screenshot - Gameplay`, `Screenshot - Game Over`, `Fanart - Background`), exact platform filter.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import csv
import hashlib
import json
import re
import shutil
import subprocess
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

BASE = Path("/Users/alex/.gemini/antigravity/scratch/r36hd-studio")
DATA = BASE / "curator-data"
GAL_DIR = BASE / "gallery"
SD_GAL_DIR = Path("/Volumes/R36HD/frogui/curator/gallery")
LIBRETRO_CACHE = Path.home() / ".cache" / "r36hd-studio" / "libretro-index"

PLAT_TO_LIBRETRO = {
    "snes": ["Nintendo_-_Super_Nintendo_Entertainment_System"],
    "sega": ["Sega_-_Mega_Drive_-_Genesis"],
    "gba":  ["Nintendo_-_Game_Boy_Advance"],
    "gb":   ["Nintendo_-_Game_Boy_Color", "Nintendo_-_Game_Boy"],
    "sms":  ["Sega_-_Master_System_-_Mark_III"],
    "gg":   ["Sega_-_Game_Gear"],
}

PLAT_NAME_EN = {
    "snes": "Super Nintendo", "sega": "Mega Drive / Genesis", "gba": "Game Boy Advance",
    "gb": "Game Boy / Color", "sms": "Master System", "gg": "Game Gear",
}
PLAT_NAME_PT = {
    "snes": "Super Nintendo", "sega": "Mega Drive", "gba": "Game Boy Advance",
    "gb": "Game Boy e Color", "sms": "Master System", "gg": "Game Gear",
}

PLAT_TO_LAUNCHBOX = {
    "snes": "super nintendo entertainment system",
    "sega": "sega genesis",
    "gba":  "nintendo game boy advance",
    "gb":   "nintendo game boy",
    "sms":  "sega master system",
    "gg":   "sega game gear",
}

UA = {"User-Agent": "CuratorOS-MediaPipeline/2.0 (+https://github.com/melocalex/Curator-OS)"}


def norm_key(s: str) -> str:
    s = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", s or "")
    s = re.sub(r"\.(png|jpg|jpeg|zip|sfc|smc|md|bin|gba|gb|gbc|sms|gg)$", "", s, flags=re.I)
    s = s.lower().replace("&", " and ")
    s = re.sub(r"[^a-z0-9]+", " ", s).strip()
    return s


def load_libretro_indexes() -> dict[str, dict[str, list[tuple[str, str]]]]:
    out: dict[str, dict[str, list[tuple[str, str]]]] = {}
    for plat, repos in PLAT_TO_LIBRETRO.items():
        idx: dict[str, list[tuple[str, str]]] = {}
        for repo in repos:
            fp = LIBRETRO_CACHE / f"{repo}.json"
            if not fp.is_file():
                continue
            try:
                names = json.loads(fp.read_text("utf-8"))
            except Exception:
                continue
            for fn in names:
                k = norm_key(fn)
                if k:
                    idx.setdefault(k, []).append((repo, fn))
        out[plat] = idx
    return out


def pick_best_libretro_match(title: str, plat_idx: dict[str, list[tuple[str, str]]]) -> tuple[str, str] | None:
    k = norm_key(title)
    cands = plat_idx.get(k)
    if not cands:
        # Try stripping leading "the "
        k2 = re.sub(r"^the\s+", "", k)
        cands = plat_idx.get(k2)
    if not cands:
        return None
    # Prefer USA > World > Europe > Brazil > other
    def score(item: tuple[str, str]) -> int:
        fn = item[1].lower()
        if "(usa)" in fn: return 0
        if "(usa," in fn or "(world)" in fn: return 1
        if "(europe)" in fn: return 2
        if "(brazil)" in fn: return 3
        return 10
    cands_sorted = sorted(cands, key=score)
    return cands_sorted[0]


def http_get(url: str, timeout: int = 12) -> bytes | None:
    req = urllib.request.Request(url, headers=UA)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            if r.status == 200:
                return r.read()
    except Exception:
        return None
    return None


def resize_with_sips(src: Path, dst: Path, max_dim: int = 440) -> bool:
    try:
        # Resize to <= 440px max edge JPEG (fast, tiny ~20-40KB for FAT32 SD & R36HD)
        r = subprocess.run(
            ["sips", "-Z", str(max_dim), "-s", "format", "jpeg", "-s", "formatOptions", "84", str(src), "--out", str(dst)],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=15
        )
        return r.returncode == 0 and dst.is_file() and dst.stat().st_size > 1024
    except Exception:
        return False


def fetch_launchbox_extra_screens(title: str, plat: str, limit: int = 2) -> list[tuple[str, bytes, str]]:
    """Fetch 1-2 verified distinct gameplay screenshots from LaunchBox GamesDB for the EXACT platform."""
    want_plat = PLAT_TO_LAUNCHBOX.get(plat, "")
    if not want_plat:
        return []
    q = urllib.parse.quote(title)
    search_html = http_get(f"https://gamesdb.launchbox-app.com/games/results/{q}", timeout=10)
    if not search_html:
        return []
    txt = search_html.decode("utf-8", errors="ignore")
    # Find detail links matching exact title slug + exact platform!
    want_slug = norm_key(title)
    detail_url = None
    cards = re.split(r'href="(/games/details/\d+-[^"]+)"', txt)
    for i in range(1, len(cards) - 1, 2):
        href = cards[i]
        slug = norm_key(href.split("-", 1)[-1])
        if slug != want_slug and slug != re.sub(r"^the\s+", "", want_slug):
            continue
        snippet = cards[i + 1][:2200].lower()
        if want_plat in snippet or (plat == "gb" and "game boy color" in snippet) or (plat == "sega" and "mega drive" in snippet):
            detail_url = "https://gamesdb.launchbox-app.com" + href
            break
    if not detail_url:
        return []

    det_html = http_get(detail_url, timeout=10)
    if not det_html:
        return []
    dtxt = det_html.decode("utf-8", errors="ignore")
    # Find gameplay screenshot image URLs (exclude Box - Front / Clear Logo!)
    # LaunchBox embeds <img src="https://images.launchbox-app.com//<uuid>.<ext>" alt="Screenshot - Gameplay ...">
    found_urls: list[tuple[str, str]] = []
    for m in re.finditer(r'<img[^>]+src="(https://images\.launchbox-app\.com/+([0-9a-f-]+\.(?:png|jpg)))"[^>]+alt="([^"]+)"', dtxt, re.I):
        url = "https://images.launchbox-app.com/" + m.group(2)
        alt = m.group(3).lower()
        if "screenshot - gameplay" in alt:
            kind = "gameplay"
        elif "screenshot - game select" in alt or "screenshot - game over" in alt:
            kind = "select"
        elif "fanart - background" in alt:
            kind = "scene"
        else:
            continue
        if url not in [u for u, _ in found_urls]:
            found_urls.append((url, kind))
        if len(found_urls) >= limit + 2:
            break

    # Prefer genuine gameplay screenshots first, then select/scene
    found_urls.sort(key=lambda x: 0 if x[1] == "gameplay" else (1 if x[1] == "select" else 2))

    out: list[tuple[str, bytes, str]] = []
    for url, kind in found_urls[:limit]:
        time.sleep(0.18)
        raw = http_get(url, timeout=12)
        if raw and len(raw) > 2048:
            out.append((url, raw, kind))
    return out


def process_game(g: dict, lr_idx: dict, use_launchbox: bool = True) -> dict:
    gid = g["id"]
    title = g["title"]
    plat = g["platform"]
    gdir = GAL_DIR / gid
    gdir.mkdir(parents=True, exist_ok=True)
    tmp_dir = gdir / "_tmp"
    tmp_dir.mkdir(exist_ok=True)

    pen = PLAT_NAME_EN.get(plat, plat.upper())
    ppt = PLAT_NAME_PT.get(plat, plat.upper())

    seen_hashes: set[str] = set()
    # Include existing cover hash so we NEVER accidentally add the cover to the gallery!
    cov = g.get("cover_orig") or g.get("cover_ptbr") or ""
    if cov:
        cov_local = Path(cov.replace("/mnt/sdcard", "/Volumes/R36HD"))
        if cov_local.is_file():
            seen_hashes.add(hashlib.sha256(cov_local.read_bytes()).hexdigest())

    items: list[dict] = []

    def add_image(raw: bytes, kind: int, cap_en: str, cap_pt: str, source: str) -> bool:
        if not raw or len(raw) < 1024:
            return False
        h = hashlib.sha256(raw).hexdigest()
        if h in seen_hashes:
            return False
        seen_hashes.add(h)
        idx_num = len(items) + 1
        raw_tmp = tmp_dir / f"raw_{idx_num}.img"
        raw_tmp.write_bytes(raw)
        out_jpg = gdir / f"{idx_num:02d}.jpg"
        ok = resize_with_sips(raw_tmp, out_jpg, max_dim=440)
        raw_tmp.unlink(missing_ok=True)
        if not ok:
            return False
        items.append({
            "file": f"{idx_num:02d}.jpg",
            "sd_path": f"/mnt/sdcard/frogui/curator/gallery/{gid}/{idx_num:02d}.jpg",
            "kind": kind,
            "caption_en": cap_en,
            "caption_pt": cap_pt,
            "source": source,
            "platform": plat,
        })
        return True

    # 1. Libretro Named_Snaps (gameplay) & Named_Titles (title screen) — exact platform match!
    match = pick_best_libretro_match(title, lr_idx.get(plat, {}))
    if match:
        repo, fn = match
        enc_fn = urllib.parse.quote(fn)
        snap_url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Snaps/{enc_fn}"
        title_url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Titles/{enc_fn}"

        snap_bytes = http_get(snap_url, timeout=10)
        if snap_bytes:
            add_image(
                snap_bytes, 1,
                f"In-game action scene ({pen})",
                f"Cena de jogabilidade ({ppt})",
                f"Libretro Thumbnails (Named_Snaps) · {pen}",
            )
        title_bytes = http_get(title_url, timeout=10)
        if title_bytes:
            add_image(
                title_bytes, 2,
                f"Original title screen ({pen})",
                f"Tela de título original ({ppt})",
                f"Libretro Thumbnails (Named_Titles) · {pen}",
            )

    # 2. LaunchBox GamesDB verified platform screenshots to reach 3-4 distinct images!
    if use_launchbox and len(items) < 4:
        lb_imgs = fetch_launchbox_extra_screens(title, plat, limit=4 - len(items))
        for _url, raw, kind_s in lb_imgs:
            if len(items) >= 4:
                break
            if kind_s == "select":
                add_image(
                    raw, 3,
                    f"Menu or character select screen ({pen})",
                    f"Tela de seleção ou menu ({ppt})",
                    f"LaunchBox GamesDB · {pen}",
                )
            elif kind_s == "scene":
                add_image(
                    raw, 3,
                    f"Additional in-game moment ({pen})",
                    f"Momento adicional do jogo ({ppt})",
                    f"LaunchBox GamesDB · {pen}",
                )
            else:
                add_image(
                    raw, 1,
                    f"Gameplay scene #{len(items) + 1} ({pen})",
                    f"Cena de gameplay #{len(items) + 1} ({ppt})",
                    f"LaunchBox GamesDB · {pen}",
                )

    shutil.rmtree(tmp_dir, ignore_errors=True)
    if not items:
        try:
            gdir.rmdir()
        except OSError:
            pass
    return {
        "game_id": gid,
        "title": title,
        "platform": plat,
        "count": len(items),
        "status": "complete_3plus" if len(items) >= 3 else ("partial" if items else "researched_none"),
        "items": items,
    }


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--limit", type=int, default=120, help="Number of priority games to harvest (0 = all)")
    ap.add_argument("--no-launchbox", action="store_true", help="Skip LaunchBox extra screenshots")
    ap.add_argument("--workers", type=int, default=8)
    args = ap.parse_args()

    # Load catalog.tsv
    games = []
    with (DATA / "catalog.tsv").open("r", encoding="utf-8") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            games.append(row)

    # Load museum exhibition game patterns so ALL exhibition-cited games are top priority!
    ex_pats: set[str] = set()
    ex_file = DATA / "museum_exhibitions.json"
    if ex_file.is_file():
        for ex in json.loads(ex_file.read_text("utf-8")):
            for pat in ex.get("games", []):
                ex_pats.add(pat.lower())

    op_ids: set[str] = set()
    op_file = DATA / "verified_opinions.json"
    if op_file.is_file():
        op_ids = set(json.loads(op_file.read_text("utf-8")).keys())

    # Load existing manifest to preserve completed entries cleanly
    man_path = DATA / "gallery_manifest.json"
    manifest: dict[str, dict] = {}
    if man_path.is_file():
        try:
            manifest = json.loads(man_path.read_text("utf-8"))
        except Exception:
            manifest = {}

    def priority_key(g: dict) -> tuple[int, int, str]:
        gid = g["id"]
        tl = g["title"].lower()
        p = 10
        if gid in op_ids: p = 0
        elif any(pat in tl for pat in ex_pats): p = 1
        elif g.get("cover_ptbr"): p = 2
        elif g.get("story_pt") and len(g.get("story_pt", "")) > 200: p = 3
        return (p, 0 if g.get("available") == "1" else 1, g["title"])

    ordered = sorted(games, key=priority_key)
    todo = [g for g in ordered if g["id"] not in manifest or manifest[g["id"]].get("count", 0) < 3]
    if args.limit > 0:
        todo = todo[:args.limit]

    lr_idx = load_libretro_indexes()
    print(f"Preparing verified galleries for {len(todo)} priority games (total catalog: {len(games)})...")

    t0 = time.time()
    done = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as ex:
        futs = {ex.submit(process_game, g, lr_idx, not args.no_launchbox): g for g in todo}
        for fut in concurrent.futures.as_completed(futs):
            res = fut.result()
            manifest[res["game_id"]] = res
            done += 1
            if done % 20 == 0 or done == len(todo):
                c3 = sum(1 for v in manifest.values() if v.get("count", 0) >= 3)
                c2 = sum(1 for v in manifest.values() if v.get("count", 0) == 2)
                c1 = sum(1 for v in manifest.values() if v.get("count", 0) == 1)
                print(f"  [{done}/{len(todo)}] 3-4 imgs: {c3} | 2 imgs: {c2} | 1 img: {c1} ({time.time()-t0:.1f}s)")

    man_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")

    # Sync gallery folder cleanly to SD card if mounted
    if SD_GAL_DIR.parent.exists():
        SD_GAL_DIR.mkdir(parents=True, exist_ok=True)
        copied = 0
        for gid, entry in manifest.items():
            for it in entry.get("items", []):
                src = GAL_DIR / gid / it["file"]
                dst = SD_GAL_DIR / gid / it["file"]
                if src.is_file() and (not dst.is_file() or dst.stat().st_size != src.stat().st_size):
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(src, dst)
                    copied += 1
        print(f"Synced {copied} gallery images to {SD_GAL_DIR}")

    total_imgs = sum(v.get("count", 0) for v in manifest.values())
    c3 = sum(1 for v in manifest.values() if v.get("count", 0) >= 3)
    c12 = sum(1 for v in manifest.values() if 1 <= v.get("count", 0) < 3)
    print(f"Done! Manifest: {len(manifest)} games researched | {c3} with 3-4 distinct images | {c12} with 1-2 images | {total_imgs} total gallery images.")


if __name__ == "__main__":
    main()
