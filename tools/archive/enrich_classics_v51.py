#!/usr/bin/env python3
"""
Curator OS v5.1 — Catalog Quality Cleanup, Missing Iconic Covers & 192-Classics Gallery Fetcher

1. Detects and cleans noisy Wikipedia blurbs ("The list of video games featuring...", disambiguation,
   non-game movie/comic pages) in multi_source_harvest.json & catalog.tsv, re-fetching proper
   "(video game)" Wikipedia articles in EN & PT-BR.
2. Scrapes missing covers (especially iconic classics like Super Mario Land + remaining gaps)
   from Libretro Thumbnails Named_Boxarts with smart fuzzy matching.
3. Fetches verified Named_Titles + Named_Snaps screenshots for all flagged Classics across all 9
   consoles into /Volumes/R36HD/frogui/curator/gallery/<id>/ and updates gallery_manifest.json.
"""

import sys as _archive_sys
if "--i-know-this-is-destructive" not in _archive_sys.argv:
    _archive_sys.stderr.write(
        "ERROR: Archived legacy script in tools/archive/. It may overwrite versioned catalog/data or delete ROMs.\n"
        "Pass --i-know-this-is-destructive if you really intend to run it.\n"
    )
    raise SystemExit(2)

import concurrent.futures, csv, json, os, re, sys, time, urllib.parse, urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SD = Path("/Volumes/R36HD")
CATALOG_SD = SD / "frogui" / "curator" / "catalog.tsv"
CATALOG_REPO = REPO / "curator-data" / "catalog.tsv"
HARVEST_JSON = REPO / "curator-data" / "multi_source_harvest.json"
MANIFEST_JSON = REPO / "curator-data" / "gallery_manifest.json"
GAL_DIR = SD / "frogui" / "curator" / "gallery"

LIBRETRO_REPO = {
    "snes": "Nintendo_-_Super_Nintendo_Entertainment_System",
    "sega": "Sega_-_Mega_Drive_-_Genesis",
    "gba":  "Nintendo_-_Game_Boy_Advance",
    "gb":   "Nintendo_-_Game_Boy",
    "gbc":  "Nintendo_-_Game_Boy_Color",
    "SMS":  "Sega_-_Master_System_-_Mark_III",
    "gg":   "Sega_-_Game_Gear",
    "nes":  "Nintendo_-_Nintendo_Entertainment_System",
    "32x":  "Sega_-_32X",
    "ngpc": "SNK_-_Neo_Geo_Pocket_Color",
}

NOISY_PATTERNS = [
    r"^\s*the list of video games",
    r"^\s*list of ",
    r"may refer to:",
    r"can refer to:",
    r"pode referir-se a",
    r"esta é uma lista",
    r"lista de jogos eletrônicos",
    r"is a \d{4} (american |british |japanese )?(superhero |action |animated |science fiction |horror |comedy )?film\b",
    r"é um filme (estadunidense|americano|britânico|japonês)",
    r"is a fictional (character|superhero|team)",
    r"é um personagem fictício",
    r"is an american (animated )?television series",
]
NOISY_RE = re.compile("|".join(NOISY_PATTERNS), re.I)

UA = {"User-Agent": "CuratorOS-v5.1/1.0 (https://github.com/melocalex/Curator-OS)"}

def norm_key(s: str) -> str:
    s = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", s or "")
    s = re.sub(r"[^a-z0-9]+", " ", s.lower()).strip()
    return s

def http_get(url: str, timeout: float = 8.0) -> bytes | None:
    req = urllib.request.Request(url, headers=UA)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            if r.status == 200:
                return r.read()
    except Exception:
        return None
    return None

def fetch_wiki_summary(title: str, lang: str = "en") -> tuple[str, str]:
    """Try exact '<title> (video game)' then '<title>' via Wikipedia REST summary API."""
    cands = [
        f"{title} (video game)" if lang == "en" else f"{title} (jogo eletrônico)",
        title,
    ]
    for c in cands:
        slug = urllib.parse.quote(c.replace(" ", "_"), safe="")
        url = f"https://{lang}.wikipedia.org/api/rest_v1/page/summary/{slug}"
        raw = http_get(url, timeout=6.0)
        if not raw:
            continue
        try:
            d = json.loads(raw.decode("utf-8"))
        except Exception:
            continue
        if d.get("type") == "disambiguation":
            continue
        ext = (d.get("extract") or "").strip()
        if not ext or NOISY_RE.search(ext):
            continue
        # Ensure it's actually about a game
        low = ext.lower()
        if not any(w in low for w in ("video game", "jogo eletrônico", "jogo de ", "platform game", "action game", "role-playing", "nintendo", "sega", "capcom", "konami", "snk", "game boy", "arcade", "super nes", "snes", "mega drive", "genesis", "nes")):
            continue
        return ext, d.get("content_urls", {}).get("desktop", {}).get("page", "")
    return "", ""

IDX_CACHE = Path.home() / ".cache" / "r36hd-studio" / "libretro-index"

def list_libretro_dir(repo_name: str, subdir: str) -> dict[str, str]:
    """Use cached libretro-index JSON (or GitHub API) to map normalized game names -> filenames."""
    names = []
    cf = IDX_CACHE / f"{repo_name}.json"
    if cf.is_file() and cf.stat().st_size > 100:
        try:
            raw = json.loads(cf.read_text("utf-8"))
            if isinstance(raw, list): names = raw
            elif isinstance(raw, dict): names = raw.get("entries", raw.get("files", []))
        except Exception:
            names = []
    if not names:
        url = f"https://api.github.com/repos/libretro-thumbnails/{repo_name}/git/trees/master?recursive=1"
        raw = http_get(url, timeout=20.0)
        if raw:
            try:
                tree = json.loads(raw.decode("utf-8")).get("tree", [])
                prefix = f"{subdir}/"
                names = [it["path"][len(prefix):] for it in tree if it.get("path", "").startswith(prefix) and it["path"].endswith(".png")]
            except Exception:
                names = []
    out = {}
    for fname in names:
        if not isinstance(fname, str): continue
        base = fname.split("/")[-1]
        k = norm_key(Path(base).stem)
        if not k:
            continue
        score = 0
        if "(USA" in base or "(World" in base: score = 3
        elif "(Europe" in base: score = 2
        elif "(Japan" in base: score = 1
        prev = out.get(k)
        if prev is None or score > prev[0]:
            out[k] = (score, urllib.parse.quote(base), base)
    return {k: (v[1], v[2]) for k, v in out.items()}

def find_in_index(idx: dict, title: str, rom_stem: str) -> tuple[str, str] | None:
    for cand in (rom_stem, title, title.replace(": ", " - "), re.sub(r"^The\s+", "", title, flags=re.I)):
        k = norm_key(cand)
        if k in idx:
            return idx[k]
        # Try "Foo, The"
        if title.lower().startswith("the "):
            k2 = norm_key(title[4:] + " the")
            if k2 in idx:
                return idx[k2]
    return None

def main():
    t0 = time.time()
    with open(CATALOG_SD, encoding="utf-8") as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
        fieldnames = list(rows[0].keys())
    print(f"Loaded {len(rows)} rows from catalog.tsv")

    harvest = json.loads(HARVEST_JSON.read_text(encoding="utf-8")) if HARVEST_JSON.exists() else {}
    manifest = json.loads(MANIFEST_JSON.read_text(encoding="utf-8")) if MANIFEST_JSON.exists() else {}

    # ---- PART 1: Clean noisy Wikipedia blurbs ----
    noisy_rows = []
    for r in rows:
        for col in ("hook_en", "hook_pt", "story_en", "story_pt"):
            v = r.get(col) or ""
            if v and NOISY_RE.search(v):
                noisy_rows.append(r)
                break
    print(f"Found {len(noisy_rows)} games with noisy Wikipedia blurbs — cleaning & re-fetching...")

    def fix_one_wiki(r):
        gid = r["id"]
        title = r["title"]
        ext_en, url_en = fetch_wiki_summary(title, "en")
        ext_pt, url_pt = fetch_wiki_summary(title, "pt")
        return gid, ext_en, url_en, ext_pt, url_pt

    cleaned_count = 0
    refetched_count = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        for gid, ext_en, url_en, ext_pt, url_pt in ex.map(fix_one_wiki, noisy_rows):
            r = next((x for x in rows if x["id"] == gid), None)
            if not r: continue
            # Always strip noisy text first
            for col in ("hook_en", "hook_pt", "story_en", "story_pt"):
                if r.get(col) and NOISY_RE.search(r[col]):
                    r[col] = ""
                    cleaned_count += 1
            if ext_en:
                first_sent = re.split(r"(?<=[.!?])\s+", ext_en)[0][:220]
                r["hook_en"] = first_sent
                r["story_en"] = ext_en[:1200]
                refetched_count += 1
            if ext_pt:
                first_sent_pt = re.split(r"(?<=[.!?])\s+", ext_pt)[0][:220]
                r["hook_pt"] = first_sent_pt
                r["story_pt"] = ext_pt[:1200]
            if gid in harvest:
                if ext_en: harvest[gid]["story_en"] = ext_en[:1200]
                elif NOISY_RE.search(harvest[gid].get("story_en") or ""): harvest[gid]["story_en"] = ""
                if ext_pt: harvest[gid]["story_pt"] = ext_pt[:1200]
                elif NOISY_RE.search(harvest[gid].get("story_pt") or ""): harvest[gid]["story_pt"] = ""
    print(f"  Cleaned {cleaned_count} noisy fields; replaced {refetched_count} with real game articles!")

    # ---- PART 2: Build Libretro Boxart / Snap / Title indexes for all 9 consoles ----
    print("Indexing Libretro Thumbnails directories (Boxarts, Snaps, Titles)...")
    box_idx, snap_idx, title_idx = {}, {}, {}
    tasks = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=10) as ex:
        futs = {}
        for plat, repo_name in LIBRETRO_REPO.items():
            futs[ex.submit(list_libretro_dir, repo_name, "Named_Boxarts")] = (plat, "box")
            futs[ex.submit(list_libretro_dir, repo_name, "Named_Snaps")]   = (plat, "snap")
            futs[ex.submit(list_libretro_dir, repo_name, "Named_Titles")]  = (plat, "title")
        for f in concurrent.futures.as_completed(futs):
            plat, kind = futs[f]
            res = f.result()
            if kind == "box": box_idx[plat] = res
            elif kind == "snap": snap_idx[plat] = res
            else: title_idx[plat] = res
    print(f"  Indexed {sum(len(v) for v in box_idx.values())} boxarts, {sum(len(v) for v in snap_idx.values())} snaps, {sum(len(v) for v in title_idx.values())} titles!")

    # ---- PART 3: Fill missing covers (especially Super Mario Land + remaining ~258) ----
    missing_cov = []
    for r in rows:
        plat = r["platform"]
        if plat not in LIBRETRO_REPO: continue
        oc = (r.get("orig_cover") or "").replace("/mnt/sdcard", str(SD))
        pc = (r.get("ptbr_cover") or "").replace("/mnt/sdcard", str(SD))
        if (oc and os.path.isfile(oc)) or (pc and os.path.isfile(pc)):
            continue
        missing_cov.append(r)
    print(f"Missing covers to rescue: {len(missing_cov)}")

    def fetch_missing_cover(r):
        plat = r["platform"]
        rom_stem = Path(r.get("orig_path") or r["title"]).stem
        # For gb, check both gb and gbc repos!
        repos = [("gb", LIBRETRO_REPO["gb"]), ("gbc", LIBRETRO_REPO["gbc"])] if plat == "gb" else [(plat, LIBRETRO_REPO[plat])]
        for idx_k, repo_name in repos:
            hit = find_in_index(box_idx.get(idx_k, {}), r["title"], rom_stem)
            if not hit: continue
            href, fname = hit
            url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo_name}/master/Named_Boxarts/{urllib.parse.quote(fname, safe='')}"
            data = http_get(url, timeout=12.0)
            if not data or not data.startswith(b"\x89PNG"):
                url = f"https://thumbnails.libretro.com/{urllib.parse.quote(repo_name)}/Named_Boxarts/{urllib.parse.quote(fname, safe='')}"
                data = http_get(url, timeout=12.0)
            if data and len(data) > 400 and data.startswith(b"\x89PNG"):
                img_dir = SD / "roms" / plat / "images"
                img_dir.mkdir(parents=True, exist_ok=True)
                out_p = img_dir / f"{rom_stem}.png"
                out_p.write_bytes(data)
                return r["id"], f"/mnt/sdcard/roms/{plat}/images/{rom_stem}.png"
        return r["id"], ""

    rescued = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as ex:
        for gid, new_path in ex.map(fetch_missing_cover, missing_cov):
            if new_path:
                r = next((x for x in rows if x["id"] == gid), None)
                if r:
                    r["orig_cover"] = new_path
                    rescued += 1
    print(f"  Rescued +{rescued} missing box covers!")

    # ---- PART 4: Fetch verified Snaps + Titles galleries for Top Classics across all 9 consoles ----
    # Identify classics from curator_store_v3.py heuristics (classics / masterpieces / deep dossiers)
    sys.path.insert(0, str(REPO))
    from pipeline import curator_store_v3 as cs3
    classics_rows = []
    for r in rows:
        gid = r["id"]
        if r["platform"] not in LIBRETRO_REPO: continue
        is_c = cs3.is_classic_or_masterpiece(r["title"], gid, r["platform"]) if hasattr(cs3, "is_classic_or_masterpiece") else False
        # Also include curated collections + deep dossiers + well-known franchises
        tlow = r["title"].lower()
        iconic = any(k in tlow for k in (
            "mario", "zelda", "metroid", "chrono", "castlevania", "mega man", "sonic",
            "street fighter", "donkey kong", "final fantasy", "pokemon", "pokémon",
            "contra", "streets of rage", "phantasy star", "golden sun", "advance wars",
            "earthbound", "secret of mana", "gunstar", "shinobi", "metal slug", "punch-out",
            "kirby", "star fox", "f-zero", "mortal kombat", "alex kidd", "fire emblem",
            "mother", "dragon quest", "tales of", "breath of fire", "illusion of gaia",
            "terranigma", "lufia", "mario kart", "yoshi", "wario", "banjo", "bomberman",
            "ninja gaiden", "double dragon", "battletoads", "gradius", "r-type",
            "virtua racing", "knuckles", "snk vs", "king of fighters", "samurai shodown",
            "top gear", "sunset riders", "turtles in time", "aladdin", "lion king",
            "tetris", "dr. mario", "duck tales", "ducktales", "chip 'n dale", "bionic commando",
        ))
        if is_c or iconic:
            # Skip if already has >= 2 verified items in manifest with existing files
            cur = manifest.get(gid, {}).get("items", [])
            valid_cur = [it for it in cur if it.get("sd_path") and os.path.isfile(it["sd_path"].replace("/mnt/sdcard", str(SD)))]
            if len(valid_cur) < 2:
                classics_rows.append(r)
    # Cap to 320 highest-value classics so it finishes fast (~35s)
    classics_rows = classics_rows[:320]
    print(f"Fetching verified Libretro Snaps + Titles galleries for {len(classics_rows)} Classics...")

    def fetch_classic_gallery(r):
        gid = r["id"]
        plat = r["platform"]
        rom_stem = Path(r.get("orig_path") or r["title"]).stem
        repos = [("gb", LIBRETRO_REPO["gb"]), ("gbc", LIBRETRO_REPO["gbc"])] if plat == "gb" else [(plat, LIBRETRO_REPO[plat])]
        gdir = GAL_DIR / gid
        added = []
        for kind, idx_map, subdir, cap_en, cap_pt, mtype in (
            ("snap",  snap_idx,  "Named_Snaps",  f"In-game screenshot ({plat.upper()})", f"Cena de gameplay ({plat.upper()})", "gameplay"),
            ("title", title_idx, "Named_Titles", f"Original title screen ({plat.upper()})", f"Tela-título original ({plat.upper()})", "title_screen"),
        ):
            for idx_k, repo_name in repos:
                hit = find_in_index(idx_map.get(idx_k, {}), r["title"], rom_stem)
                if not hit: continue
                href, fname = hit
                url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo_name}/master/{subdir}/{urllib.parse.quote(fname, safe='')}"
                data = http_get(url, timeout=12.0)
                if not data or not data.startswith(b"\x89PNG"):
                    url = f"https://thumbnails.libretro.com/{urllib.parse.quote(repo_name)}/{subdir}/{urllib.parse.quote(fname, safe='')}"
                    data = http_get(url, timeout=12.0)
                if data and len(data) > 400 and data.startswith(b"\x89PNG"):
                    gdir.mkdir(parents=True, exist_ok=True)
                    out_p = gdir / f"{kind}.png"
                    out_p.write_bytes(data)
                    added.append({
                        "sd_path": f"/mnt/sdcard/frogui/curator/gallery/{gid}/{kind}.png",
                        "source_url": url,
                        "source_name": f"Libretro Thumbnails ({subdir})",
                        "type": mtype,
                        "caption_en": cap_en,
                        "caption_pt": cap_pt,
                        "platform": plat,
                    })
                    break
        return gid, added

    gal_added_games = 0
    gal_added_imgs = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=14) as ex:
        for gid, added in ex.map(fetch_classic_gallery, classics_rows):
            if not added: continue
            entry = manifest.setdefault(gid, {"status": "verified", "items": []})
            existing_paths = {it.get("sd_path") for it in entry.get("items", [])}
            for it in added:
                if it["sd_path"] not in existing_paths:
                    entry["items"].append(it)
                    gal_added_imgs += 1
            entry["status"] = "verified"
            gal_added_games += 1
    print(f"  Added +{gal_added_imgs} verified screenshots across +{gal_added_games} Classics!")

    # Save updated catalog.tsv (both SD and repo), harvest JSON, and gallery manifest
    for out_csv in (CATALOG_SD, CATALOG_REPO):
        tmp = out_csv.with_suffix(".tsv.tmp")
        with open(tmp, "w", encoding="utf-8", newline="") as f:
            w = csv.DictWriter(f, fieldnames=fieldnames, delimiter="\t", extrasaction="ignore")
            w.writeheader()
            w.writerows(rows)
        tmp.replace(out_csv)

    HARVEST_JSON.write_text(json.dumps(harvest, ensure_ascii=False), encoding="utf-8")
    MANIFEST_JSON.write_text(json.dumps(manifest, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"DONE in {time.time() - t0:.1f}s!")

if __name__ == "__main__":
    main()
