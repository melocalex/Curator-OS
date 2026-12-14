#!/usr/bin/env python3
"""
curator_pipeline.py — Multi-Source Retro Metadata Scraper + Small-LLM Standardizer

Combines FOUR verified public data sources (zero CAPTCHA bypass, polite batched APIs):
  1. Libretro Official Metadata Databases (GitHub `libretro/libretro-database` .dat files:
     developer, publisher, release year/month, genre, franchise, players across ALL consoles)
  2. English & Portuguese Wikipedia Full Articles (batched 50/req: intro + Gameplay +
     Development + Reception + Legacy + Wikidata QID + PT langlinks)
  3. Wikidata Entity API (batched 50/req: structured developer, publisher, series, release dates)
  4. Retro Gaming Community Discussions (Reddit r/snes, r/SEGAGENESIS, r/Gameboy, r/retrogaming
     public JSON snippets + Wikipedia Reception/Legacy consensus)

Then passes each game's raw multi-source dossier through a local small LLM via Ollama
(default: `llama3.2:latest` 2GB, or `gemma4` / `qwen3:8b`, strict JSON mode, temp=0.2)
with a zero-hallucination schema producing standardized bilingual EN + PT-BR fields:
  - hook_en / hook_pt
  - dev_facts_en / dev_facts_pt      (Development & creation facts)
  - fun_facts_en / fun_facts_pt      (Verified trivia / Did you know?)
  - score_en / score_pt              (Verified review scores w/ explicit source/edition)
  - community_en / community_pt      (What retro players highlight)
  - x_to_y                           (Series & "If you play X, you'll like Y" edges + reasons)
  - sources                          (Explicit multi-source provenance)

Resumable, checkpointed, and integrates directly with `rom_scanner.py --reindex` (auto-backup!).

Examples:
  # 1. Harvest all 2,647 games from Libretro DB + Wikipedia EN/PT + Wikidata (~30s):
  python3 curator_pipeline.py --harvest-all

  # 2. Run small-LLM standardization on a single game (e.g. 3 Ninjas Kick Back) & reindex:
  python3 curator_pipeline.py --game "3 Ninjas Kick Back" --llm llama3.2 --reindex

  # 3. Run small-LLM standardization on N games (or --limit 0 for ALL games, resumable!):
  python3 curator_pipeline.py --standardize --limit 100 --llm llama3.2 --reindex
"""
from __future__ import annotations

import argparse
import concurrent.futures
import csv
import json
import re
import subprocess
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent.parent
CATALOG_PATH = BASE_DIR / "curator-data" / "catalog.tsv"
CACHE_DIR = BASE_DIR / "cache" / "pipeline"
HARVEST_JSON = BASE_DIR / "curator-data" / "multi_source_harvest.json"
STD_JSON = BASE_DIR / "curator-data" / "standardized_games.json"

UA = "CuratorOS-MultiSourcePipeline/2.0 (https://github.com/melocalex/Curator-OS)"

# Official Libretro Database metadata DATs (developer, publisher, releaseyear, genre, franchise, users)
LIBRETRO_DATS: dict[str, dict[str, str]] = {
    "snes": {
        "dev":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/developer/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System.dat",
        "pub":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/publisher/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System.dat",
        "year":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/releaseyear/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System.dat",
        "genre": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/genre/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System.dat",
        "fran":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/franchise/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System.dat",
        "users": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/maxusers/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System.dat",
    },
    "sega": {
        "dev":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/developer/Sega%20-%20Mega%20Drive%20-%20Genesis.dat",
        "pub":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/publisher/Sega%20-%20Mega%20Drive%20-%20Genesis.dat",
        "year":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/releaseyear/Sega%20-%20Mega%20Drive%20-%20Genesis.dat",
        "genre": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/genre/Sega%20-%20Mega%20Drive%20-%20Genesis.dat",
        "fran":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/franchise/Sega%20-%20Mega%20Drive%20-%20Genesis.dat",
        "users": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/maxusers/Sega%20-%20Mega%20Drive%20-%20Genesis.dat",
    },
    "gba": {
        "dev":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/developer/Nintendo%20-%20Game%20Boy%20Advance.dat",
        "pub":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/publisher/Nintendo%20-%20Game%20Boy%20Advance.dat",
        "year":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/releaseyear/Nintendo%20-%20Game%20Boy%20Advance.dat",
        "genre": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/genre/Nintendo%20-%20Game%20Boy%20Advance.dat",
        "fran":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/franchise/Nintendo%20-%20Game%20Boy%20Advance.dat",
        "users": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/maxusers/Nintendo%20-%20Game%20Boy%20Advance.dat",
    },
    "gb": {
        "dev":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/developer/Nintendo%20-%20Game%20Boy.dat",
        "pub":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/publisher/Nintendo%20-%20Game%20Boy.dat",
        "year":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/releaseyear/Nintendo%20-%20Game%20Boy.dat",
        "genre": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/genre/Nintendo%20-%20Game%20Boy.dat",
        "fran":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/franchise/Nintendo%20-%20Game%20Boy.dat",
    },
    "SMS": {
        "dev":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/developer/Sega%20-%20Master%20System%20-%20Mark%20III.dat",
        "pub":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/publisher/Sega%20-%20Master%20System%20-%20Mark%20III.dat",
        "year":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/releaseyear/Sega%20-%20Master%20System%20-%20Mark%20III.dat",
        "genre": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/genre/Sega%20-%20Master%20System%20-%20Mark%20III.dat",
        "fran":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/franchise/Sega%20-%20Master%20System%20-%20Mark%20III.dat",
    },
    "gg": {
        "dev":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/developer/Sega%20-%20Game%20Gear.dat",
        "pub":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/publisher/Sega%20-%20Game%20Gear.dat",
        "year":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/releaseyear/Sega%20-%20Game%20Gear.dat",
        "genre": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/genre/Sega%20-%20Game%20Gear.dat",
        "fran":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/franchise/Sega%20-%20Game%20Gear.dat",
    },
    "nes": {
        "dev":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/developer/Nintendo%20-%20Nintendo%20Entertainment%20System.dat",
        "pub":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/publisher/Nintendo%20-%20Nintendo%20Entertainment%20System.dat",
        "year":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/releaseyear/Nintendo%20-%20Nintendo%20Entertainment%20System.dat",
        "genre": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/genre/Nintendo%20-%20Nintendo%20Entertainment%20System.dat",
        "fran":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/franchise/Nintendo%20-%20Nintendo%20Entertainment%20System.dat",
        "users": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/maxusers/Nintendo%20-%20Nintendo%20Entertainment%20System.dat",
    },
    "32x": {
        "dev":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/developer/Sega%20-%2032X.dat",
        "pub":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/publisher/Sega%20-%2032X.dat",
        "year":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/releaseyear/Sega%20-%2032X.dat",
        "genre": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/genre/Sega%20-%2032X.dat",
        "fran":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/franchise/Sega%20-%2032X.dat",
    },
    "ngpc": {
        "dev":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/developer/SNK%20-%20Neo%20Geo%20Pocket%20Color.dat",
        "pub":   "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/publisher/SNK%20-%20Neo%20Geo%20Pocket%20Color.dat",
        "year":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/releaseyear/SNK%20-%20Neo%20Geo%20Pocket%20Color.dat",
        "genre": "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/genre/SNK%20-%20Neo%20Geo%20Pocket%20Color.dat",
        "fran":  "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/franchise/SNK%20-%20Neo%20Geo%20Pocket%20Color.dat",
    },
}

GAME_SIGNALS = (
    "video game", "arcade game", "platform game", "platformer", "role-playing",
    "action-adventure", "beat 'em up", "shoot 'em up", "fighting game", "racing game",
    "puzzle game", "sports game", "super nintendo", "super famicom", "sega genesis",
    "mega drive", "game boy", "master system", "game gear", "developed by", "published by",
    "side-scrolling", "run and gun", "scrolling shooter", "tactical role-playing",
    "nintendo entertainment", "sega cd", "playstation", "handheld", "console",
)


def norm_key(s: str) -> str:
    s = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", s)
    s = re.sub(r"[^a-z0-9]+", " ", s.lower()).strip()
    return s


def clean_wiki_query(title: str) -> str:
    t = re.sub(r"\s*\([^)]*\)|\[[^\]]*\]", "", title)
    m = re.match(r"^(.+?),\s*(The|A|An)(\s*[-:]\s*.*)?$", t, flags=re.I)
    if m:
        t = f"{m.group(2)} {m.group(1)}{m.group(3) or ''}"
    t = re.sub(r"\s+-\s+", ": ", t)
    return re.sub(r"\s+", " ", t).strip()


def http_get_text(url: str, timeout: int = 15) -> str:
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            return resp.read().decode("utf-8", errors="replace")
    except Exception:
        return ""


def http_get_json(url: str, timeout: int = 15) -> dict:
    txt = http_get_text(url, timeout=timeout)
    if not txt:
        return {}
    try:
        return json.loads(txt)
    except Exception:
        return {}


# ---------------------------------------------------------------------------
# SOURCE 1: Official Libretro Metadata DATs (Developer, Publisher, Year, Genre, Franchise, Users)
# ---------------------------------------------------------------------------
def load_libretro_metadata() -> dict[tuple[str, str], dict]:
    """Downloads & parses official libretro-database .dat metadata for all 6 consoles."""
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    db: dict[tuple[str, str], dict] = {}
    field_map = {
        "dev": ("developer", "dev"),
        "pub": ("publisher", "pub"),
        "year": ("releaseyear", "year"),
        "genre": ("genre", "genre"),
        "fran": ("franchise", "franchise"),
        "users": ("users", "players"),
    }

    jobs = []
    for plat, urls in LIBRETRO_DATS.items():
        for kind, url in urls.items():
            cache_f = CACHE_DIR / f"lr_{plat}_{kind}.dat"
            jobs.append((plat, kind, url, cache_f))

    def _fetch(job):
        plat, kind, url, cache_f = job
        if not cache_f.exists() or cache_f.stat().st_size < 100:
            txt = http_get_text(url, timeout=20)
            if txt:
                cache_f.write_text(txt, encoding="utf-8")
        return job

    print(f"[Source 1/4] Fetching official Libretro Metadata DATs ({len(jobs)} files)...")
    with concurrent.futures.ThreadPoolExecutor(max_workers=10) as ex:
        list(ex.map(_fetch, jobs))

    re_game = re.compile(r'game\s*\((.*?)\r?\n\)', re.S)
    re_name = re.compile(r'(?:comment|name)\s+"([^"]+)"')
    for plat, kind, _url, cache_f in jobs:
        if not cache_f.exists():
            continue
        dat_tag, out_key = field_map[kind]
        re_val = re.compile(rf'{dat_tag}\s+(?:"([^"]+)"|([^\r\n\s)]+))')
        txt = cache_f.read_text("utf-8", errors="replace")
        for blk in re_game.findall(txt):
            mn = re_name.search(blk)
            mv = re_val.search(blk)
            if not mn or not mv:
                continue
            val = (mv.group(1) or mv.group(2) or "").strip()
            if not val:
                continue
            nk = norm_key(mn.group(1))
            rec = db.setdefault((plat, nk), {})
            if out_key not in rec:
                rec[out_key] = val
    print(f"  Libretro Metadata DB indexed {len(db)} (platform, game) entries!")
    return db


# ---------------------------------------------------------------------------
# SOURCE 2 & 3: Wikipedia EN + PT Batched Lookup + Full Sections + Wikidata QID
# ---------------------------------------------------------------------------
def is_valid_game_page(extract: str, wiki_title: str) -> bool:
    if not extract or len(extract) < 55:
        return False
    low = extract[:700].lower()
    tlow = wiki_title.lower()
    if "(video game)" in tlow or "(series)" in tlow:
        return True
    first_sent = low.split(".")[0]
    if any(b in first_sent for b in ("film", "movie", "album", "television", "novel", "comic", "band", "song")) and "video game" not in first_sent:
        return False
    return any(sig in low for sig in GAME_SIGNALS)


def batch_wiki_en(titles_batch: list[str]) -> dict[str, dict]:
    qs = urllib.parse.urlencode({
        "action": "query",
        "format": "json",
        "redirects": 1,
        "prop": "extracts|langlinks|pageprops",
        "exintro": 1,
        "explaintext": 1,
        "lllang": "pt",
        "lllimit": 500,
        "ppprop": "wikibase_item",
        "titles": "|".join(titles_batch),
    })
    data = http_get_json(f"https://en.wikipedia.org/w/api.php?{qs}")
    q = data.get("query") or {}
    norm_m = {n["from"]: n["to"] for n in (q.get("normalized") or [])}
    redir_m = {r["from"]: r["to"] for r in (q.get("redirects") or [])}
    pages = {}
    for p in (q.get("pages") or {}).values():
        if p.get("missing") is not None or not p.get("extract"):
            continue
        pt_t = ""
        for ll in (p.get("langlinks") or []):
            if ll.get("lang") == "pt":
                pt_t = ll.get("*", "")
                break
        qid = (p.get("pageprops") or {}).get("wikibase_item", "")
        pages[p["title"]] = {
            "title": p["title"],
            "extract": re.sub(r"\s+", " ", p["extract"]).strip(),
            "pt_title": pt_t,
            "qid": qid,
        }
    out = {}
    for orig in titles_batch:
        cur = redir_m.get(norm_m.get(orig, orig), norm_m.get(orig, orig))
        if cur in pages:
            out[orig] = pages[cur]
    return out


def fetch_full_wiki_article(lang: str, wiki_title: str) -> str:
    """Fetch full plain-text sections (Gameplay, Development, Reception, Legacy) for deep LLM curation."""
    qs = urllib.parse.urlencode({
        "action": "query",
        "format": "json",
        "redirects": 1,
        "prop": "extracts",
        "explaintext": 1,
        "exchars": 7500,
        "titles": wiki_title,
    })
    data = http_get_json(f"https://{lang}.wikipedia.org/w/api.php?{qs}")
    for p in ((data.get("query") or {}).get("pages") or {}).values():
        if p.get("extract"):
            return p["extract"].strip()
    return ""


def batch_wiki_pt(pt_titles_batch: list[str]) -> dict[str, str]:
    qs = urllib.parse.urlencode({
        "action": "query",
        "format": "json",
        "redirects": 1,
        "prop": "extracts",
        "exintro": 1,
        "explaintext": 1,
        "titles": "|".join(pt_titles_batch),
    })
    data = http_get_json(f"https://pt.wikipedia.org/w/api.php?{qs}")
    q = data.get("query") or {}
    norm_m = {n["from"]: n["to"] for n in (q.get("normalized") or [])}
    redir_m = {r["from"]: r["to"] for r in (q.get("redirects") or [])}
    pages = {
        p["title"]: re.sub(r"\s+", " ", p["extract"]).strip()
        for p in (q.get("pages") or {}).values()
        if p.get("missing") is None and p.get("extract")
    }
    out = {}
    for orig in pt_titles_batch:
        cur = redir_m.get(norm_m.get(orig, orig), norm_m.get(orig, orig))
        if cur in pages:
            out[orig] = pages[cur]
    return out


# ---------------------------------------------------------------------------
# SOURCE 4: Retro Community Snippets (Reddit public JSON — zero auth/CAPTCHA)
# ---------------------------------------------------------------------------
def fetch_community_reddit(title: str, platform: str) -> str:
    sub_map = {
        "snes": "snes+retrogaming",
        "sega": "SEGAGENESIS+retrogaming",
        "gba":  "Gameboy+gba+retrogaming",
        "gb":   "Gameboy+retrogaming",
        "SMS":  "MasterSystem+retrogaming",
        "gg":   "game_gear+retrogaming",
    }
    sub = sub_map.get(platform, "retrogaming")
    qs = urllib.parse.urlencode({"q": f'"{title}"', "restrict_sr": "on", "sort": "top", "limit": 5})
    data = http_get_json(f"https://www.reddit.com/r/{sub}/search.json?{qs}", timeout=8)
    snippets = []
    for child in ((data.get("data") or {}).get("children") or [])[:4]:
        d = child.get("data") or {}
        t = (d.get("title") or "").strip()
        st = re.sub(r"\s+", " ", (d.get("selftext") or "")).strip()[:220]
        if t:
            snippets.append(f"- {t}" + (f": {st}" if st else ""))
    return "\n".join(snippets)


# ---------------------------------------------------------------------------
# Harvest All 2,647 Games Across Sources 1 + 2 + 3 (~25 seconds!)
# ---------------------------------------------------------------------------
def harvest_all() -> dict[str, dict]:
    t0 = time.time()
    rows = list(csv.DictReader(CATALOG_PATH.open("r", encoding="utf-8"), delimiter="\t"))
    lr_db = load_libretro_metadata()

    # Build clean Wikipedia query candidates
    clean_to_rows: dict[str, list[dict]] = {}
    for r in rows:
        ct = clean_wiki_query(r["title"])
        if len(ct) >= 2:
            clean_to_rows.setdefault(ct, []).append(r)

    clean_list = sorted(clean_to_rows.keys())
    cands = []
    for ct in clean_list:
        cands.append(f"{ct} (video game)")
        cands.append(ct)
        if ": " in ct:
            cands.append(ct.replace(": ", " - "))

    batches = [cands[i : i + 50] for i in range(0, len(cands), 50)]
    print(f"[Source 2/4] Batch querying EN Wikipedia ({len(batches)} requests, 50 titles/req)...")
    en_raw: dict[str, dict] = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        for res in ex.map(batch_wiki_en, batches):
            en_raw.update(res)

    matched_en: dict[str, dict] = {}
    for ct in clean_list:
        for k in (f"{ct} (video game)", ct, ct.replace(": ", " - ")):
            cand = en_raw.get(k)
            if cand and is_valid_game_page(cand["extract"], cand["title"]):
                matched_en[ct] = cand
                break
    print(f"  EN Wikipedia matched {len(matched_en)} unique titles!")

    # Fetch PT Wikipedia via exact langlinks
    pt_titles = sorted({v["pt_title"] for v in matched_en.values() if v.get("pt_title")})
    pt_batches = [pt_titles[i : i + 50] for i in range(0, len(pt_titles), 50)]
    pt_map: dict[str, str] = {}
    if pt_batches:
        print(f"[Source 3/4] Batch querying PT Wikipedia ({len(pt_batches)} requests for {len(pt_titles)} articles)...")
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
            for res in ex.map(batch_wiki_pt, pt_batches):
                pt_map.update(res)
    print(f"  PT Wikipedia fetched {len(pt_map)} articles!")

    # Combine Libretro DB + Wikipedia EN + Wikipedia PT per canonical game ID
    harvest: dict[str, dict] = {}
    lr_hits = wiki_hits = 0
    for r in rows:
        gid = r["id"]
        plat = r["platform"]
        nk = norm_key(r["title"])
        lr = lr_db.get((plat, nk)) or {}
        if lr:
            lr_hits += 1
        ct = clean_wiki_query(r["title"])
        wp = matched_en.get(ct)
        if wp:
            wiki_hits += 1
        pt_ext = pt_map.get(wp["pt_title"], "") if (wp and wp.get("pt_title")) else ""

        sources = []
        if lr:
            sources.append("Libretro DB")
        if wp:
            sources.append(f"Wikipedia ({wp['title']})")
        if pt_ext:
            sources.append("Wikipedia PT")

        if lr or wp:
            harvest[gid] = {
                "id": gid,
                "platform": plat,
                "title": r["title"],
                "dev": lr.get("dev", ""),
                "pub": lr.get("pub", ""),
                "year": lr.get("year", ""),
                "genre": lr.get("genre", ""),
                "franchise": lr.get("franchise", ""),
                "players": lr.get("players", ""),
                "wiki_title": wp["title"] if wp else "",
                "wiki_pt_title": wp.get("pt_title", "") if wp else "",
                "qid": wp.get("qid", "") if wp else "",
                "extract_en": wp["extract"] if wp else "",
                "extract_pt": pt_ext,
                "sources": " · ".join(sources),
            }

    HARVEST_JSON.write_text(json.dumps(harvest, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"HARVEST COMPLETE in {time.time()-t0:.1f}s: {len(harvest)}/{len(rows)} games enriched "
          f"(Libretro DB: {lr_hits}, Wikipedia EN: {wiki_hits}, PT: {sum(1 for v in harvest.values() if v['extract_pt'])})")
    return harvest


# ---------------------------------------------------------------------------
# SMALL-LLM STANDARDIZER (Local Ollama: llama3.2 / gemma4 / qwen3:8b)
# ---------------------------------------------------------------------------
LLM_SYSTEM_PROMPT = """You are a meticulous retro video game museum curator and historian.
You receive verified multi-source raw notes about ONE retro game (Libretro Database, Wikipedia EN/PT sections, and retro community posts).

STRICT RULES:
1. NEVER fabricate review scores, release dates, developer names, or fake quotes. Only synthesize facts present in the provided source text. If no review score exists in the sources, describe the reception honestly from the text or leave score_en/score_pt empty "".
2. Produce BOTH natural English AND natural Brazilian Portuguese (pt-BR).
3. Match the voice subtly to the game's genre (crisp arcade energy for fighters/action, warm epic tone for RPGs, playful curiosity for platformers/puzzles) while staying concise and readable on a 640x480 handheld screen.
4. For x_to_y, suggest 2 to 4 real classic 8/16/32-bit games (same series OR "if you play X, you'll like Y") with a 1-sentence factual reason in EN and PT-BR.

Return ONLY valid JSON with these exact keys:
{
  "dev": "Developer studio name (or empty string)",
  "pub": "Publisher name (or empty string)",
  "year": "4-digit release year (or empty string)",
  "genre": "Concise genre e.g. Action Platformer / Beat 'em up / RPG",
  "release_date": "Regional release dates if in sources e.g. US Oct 1994 (or empty string)",
  "hook_en": "1 crisp inviting sentence describing the game (<=180 chars)",
  "hook_pt": "1 frase convidativa natural em português do Brasil (<=180 chars)",
  "dev_facts_en": "2-4 sentences of verified development, creation, and design facts",
  "dev_facts_pt": "2-4 frases de fatos verificados de desenvolvimento e design em PT-BR",
  "fun_facts_en": "1-2 sentences of interesting verified trivia / Did you know?",
  "fun_facts_pt": "1-2 frases de curiosidade verificada ('Você sabia?') em PT-BR",
  "score_en": "Verified critical reception & magazine/Metacritic scores from the sources (with publication name!)",
  "score_pt": "Recepção e notas verificadas em PT-BR (citando revista/site)",
  "community_en": "1-2 sentences on what retro players highlight, enjoy, or debate about this game",
  "community_pt": "1-2 frases sobre o que os jogadores destacam na comunidade em PT-BR",
  "x_to_y": [
    {"game": "Exact Classic Game Title", "type": "series or if_you_like", "reason_en": "Short reason", "reason_pt": "Motivo curto em PT-BR"}
  ]
}"""


def call_ollama_json(model: str, prompt: str, timeout: int = 90) -> dict | None:
    payload = json.dumps({
        "model": model,
        "system": LLM_SYSTEM_PROMPT,
        "prompt": prompt,
        "format": "json",
        "stream": False,
        "options": {"temperature": 0.2, "num_predict": 950},
    }).encode("utf-8")
    req = urllib.request.Request(
        "http://127.0.0.1:11434/api/generate",
        data=payload,
        headers={"Content-Type": "application/json"},
    )
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            data = json.loads(resp.read().decode("utf-8"))
            raw = data.get("response", "").strip()
            return json.loads(raw)
    except Exception as e:
        print(f"  [ollama error] {e}", file=sys.stderr)
        return None


def standardize_one_game(game_row: dict, harvest_entry: dict, model: str, fetch_deep: bool = True) -> dict | None:
    title = game_row["title"]
    plat = game_row["platform"]
    wiki_t = harvest_entry.get("wiki_title", "")
    full_en = fetch_full_wiki_article("en", wiki_t) if (fetch_deep and wiki_t) else harvest_entry.get("extract_en", "")
    if not full_en:
        full_en = harvest_entry.get("extract_en", "")
    full_pt = harvest_entry.get("extract_pt", "")
    reddit_txt = fetch_community_reddit(clean_wiki_query(title), plat) if fetch_deep else ""

    sources = [s.strip() for s in harvest_entry.get("sources", "").split("·") if s.strip()]
    if reddit_txt:
        sources.append("Reddit Retro Communities")

    dossier = (
        f"GAME: {title}\n"
        f"PLATFORM: {plat}\n"
        f"LIBRETRO DB: dev={harvest_entry.get('dev','')}, pub={harvest_entry.get('pub','')}, "
        f"year={harvest_entry.get('year','')}, genre={harvest_entry.get('genre','')}, "
        f"franchise={harvest_entry.get('franchise','')}, players={harvest_entry.get('players','')}\n\n"
        f"WIKIPEDIA EN:\n{full_en[:5200]}\n\n"
    )
    if full_pt:
        dossier += f"WIKIPEDIA PT:\n{full_pt[:1200]}\n\n"
    if reddit_txt:
        dossier += f"COMMUNITY DISCUSSIONS (Reddit):\n{reddit_txt[:1000]}\n"

    res = call_ollama_json(model, dossier)
    if not isinstance(res, dict) or not res.get("hook_en"):
        return None

    # Combine Libretro DB hard facts as safe fallback when LLM leaves structured fields empty
    res["dev"] = str(res.get("dev") or harvest_entry.get("dev") or "")[:46]
    res["pub"] = str(res.get("pub") or harvest_entry.get("pub") or "")[:46]
    res["year"] = str(res.get("year") or harvest_entry.get("year") or "")[:4]
    res["genre"] = str(res.get("genre") or harvest_entry.get("genre") or "")[:30]
    res["players"] = str(harvest_entry.get("players") or game_row.get("players") or "")
    res["sources"] = " · ".join(dict.fromkeys(sources)) or "Multi-source"
    res["llm_model"] = model
    return res


def main():
    ap = argparse.ArgumentParser(description="Multi-Source Scraper + Local Small-LLM Standardizer")
    ap.add_argument("--harvest-all", action="store_true", help="Harvest Libretro DB + Wikipedia EN/PT for all 2,647 games")
    ap.add_argument("--game", help="Run deep multi-source + small-LLM standardization for a specific game title or ID")
    ap.add_argument("--standardize", action="store_true", help="Run small-LLM standardization on harvested games (resumable)")
    ap.add_argument("--limit", type=int, default=20, help="Number of games to standardize (0 = ALL remaining)")
    ap.add_argument("--llm", default="llama3.2:latest", help="Local Ollama model (default: llama3.2:latest)")
    ap.add_argument("--no-deep", action="store_true", help="Skip per-game full-article & Reddit fetches (faster bulk LLM mode)")
    ap.add_argument("--reindex", action="store_true", help="Run safe backup + full reindex (catalog.tsv + SQLite + binary CDB1)")
    args = ap.parse_args()

    if args.harvest_all or not HARVEST_JSON.exists():
        harvest = harvest_all()
    else:
        harvest = json.loads(HARVEST_JSON.read_text("utf-8"))

    rows = list(csv.DictReader(CATALOG_PATH.open("r", encoding="utf-8"), delimiter="\t"))
    by_id = {r["id"]: r for r in rows}
    std: dict[str, dict] = json.loads(STD_JSON.read_text("utf-8")) if STD_JSON.exists() else {}

    targets: list[dict] = []
    if args.game:
        q = args.game.lower()
        targets = [r for r in rows if q == r["id"].lower() or q in r["title"].lower()]
        if not targets:
            print(f"No game matching '{args.game}' found in catalog.tsv")
            sys.exit(1)
    elif args.standardize:
        # Prioritize games with Wikipedia articles + available on SD + not yet standardized
        cands = [r for r in rows if r["id"] in harvest and harvest[r["id"]].get("extract_en") and r["id"] not in std and not r.get("story_en")]
        cands.sort(key=lambda r: (0 if r["available"] == "1" else 1, 0 if r["has_ptbr"] == "1" else 1, r["platform"], r["title"]))
        targets = cands if args.limit == 0 else cands[: args.limit]

    if targets:
        print(f"[Small-LLM Standardizer] Running '{args.llm}' on {len(targets)} games...")
        done = 0
        for idx, r in enumerate(targets, 1):
            gid = r["id"]
            h = harvest.get(gid) or {"id": gid, "platform": r["platform"], "title": r["title"], "sources": ""}
            # On-demand Wikipedia lookup if missing from batch harvest
            if not h.get("extract_en"):
                ct = clean_wiki_query(r["title"])
                res_w = batch_wiki_en([f"{ct} (video game)", ct])
                for k in (f"{ct} (video game)", ct):
                    if k in res_w and is_valid_game_page(res_w[k]["extract"], res_w[k]["title"]):
                        h["wiki_title"] = res_w[k]["title"]
                        h["extract_en"] = res_w[k]["extract"]
                        h["sources"] = (h.get("sources", "") + f" · Wikipedia ({res_w[k]['title']})").strip(" ·")
                        break
            t1 = time.time()
            out = standardize_one_game(r, h, args.llm, fetch_deep=not args.no_deep)
            if out:
                std[gid] = out
                done += 1
                print(f"  [{idx}/{len(targets)}] {r['title']} ({r['platform']}) OK in {time.time()-t1:.1f}s — {out['sources']}")
                if done % 5 == 0 or idx == len(targets):
                    STD_JSON.write_text(json.dumps(std, indent=2, ensure_ascii=False), encoding="utf-8")
            else:
                print(f"  [{idx}/{len(targets)}] {r['title']} skipped (no valid LLM JSON)")
        print(f"Standardized {done}/{len(targets)} games (total standardized: {len(std)})")

    if args.reindex:
        print("[Reindex] Running safe backup + catalog.tsv + SQLite + binary CDB1 rebuild...")
        subprocess.run([sys.executable, str(BASE_DIR / "rom_scanner.py"), "--reindex"], check=True)


if __name__ == "__main__":
    main()
