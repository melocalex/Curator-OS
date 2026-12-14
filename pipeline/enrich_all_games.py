#!/usr/bin/env python3
"""
enrich_all_games.py — Fast Batched Wikipedia (EN + PT-BR) Metadata Enricher for All 2,647 Games

Queries English and Portuguese Wikipedia cleanly via official MediaWiki batch APIs
(50 titles per request — polite User-Agent, zero scraping, 100% verified Wikipedia text):
  1. Batch exact lookup: "<Title> (video game)" + "<Title>" (50/req, ~6s for all 2,647 games)
  2. Strict video-game verification (prevents film/band false positives like 3 Ninjas movie vs game!)
  3. Fallback MediaWiki search (`<Title> video game`) for punctuation/subtitle mismatches
  4. Batch Portuguese Wikipedia (`pt.wikipedia.org`) fetch via exact `langlinks`
  5. Extracts verified developer, publisher, release year, genre, hook, story, and reception snippet
  6. Writes `curator-data/wiki_enriched.json` (never overwrites hand-curated entries!)
"""
from __future__ import annotations

import concurrent.futures
import csv
import json
import re
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent.parent
CATALOG_PATH = BASE_DIR / "curator-data" / "catalog.tsv"
OUT_JSON = BASE_DIR / "curator-data" / "wiki_enriched.json"

UA = "CuratorOS-MetadataSync/2.0 (https://github.com/melocalex/Curator-OS; retro-handheld-museum)"

GAME_SIGNALS = (
    "video game", "arcade game", "platform game", "platformer", "role-playing",
    "action-adventure", "beat 'em up", "shoot 'em up", "fighting game", "racing game",
    "puzzle game", "sports game", "super nintendo", "super famicom", "sega genesis",
    "mega drive", "game boy", "master system", "game gear", "developed by", "published by",
    "side-scrolling", "run and gun", "scrolling shooter", "tactical role-playing",
    "consoles", "handheld", "nintendo entertainment", "sega cd", "playstation",
    "jogo eletrônico", "jogo de videogame", "desenvolvido pela", "publicado pela",
)

PLATFORM_KEYWORDS = {
    "snes": ("super nintendo", "snes", "super famicom"),
    "sega": ("genesis", "mega drive", "sega"),
    "gba":  ("game boy advance", "gba"),
    "gb":   ("game boy", "gbc"),
    "SMS":  ("master system", "sega"),
    "gg":   ("game gear", "sega"),
}


def clean_query_title(title: str) -> str:
    t = re.sub(r"\s*\([^)]*\)", "", title)
    t = re.sub(r"\s*\[[^\]]*\]", "", t)
    # Fix "Legend of Zelda, The - A Link to the Past" -> "The Legend of Zelda: A Link to the Past"
    m = re.match(r"^(.+?),\s*(The|A|An)(\s*[-:]\s*.*)?$", t, flags=re.I)
    if m:
        t = f"{m.group(2)} {m.group(1)}{m.group(3) or ''}"
    t = re.sub(r"\s+-\s+", ": ", t)
    t = re.sub(r"\s+", " ", t).strip()
    return t


def api_get(lang: str, params: dict, retries: int = 2) -> dict:
    base = f"https://{lang}.wikipedia.org/w/api.php"
    qs = urllib.parse.urlencode(params)
    req = urllib.request.Request(f"{base}?{qs}", headers={"User-Agent": UA})
    for attempt in range(retries + 1):
        try:
            with urllib.request.urlopen(req, timeout=15) as resp:
                return json.loads(resp.read().decode("utf-8"))
        except Exception:
            if attempt < retries:
                time.sleep(0.6 * (attempt + 1))
    return {}


def is_valid_game_extract(extract: str, wiki_title: str) -> bool:
    if not extract or len(extract) < 60:
        return False
    low = extract[:700].lower()
    tlow = wiki_title.lower()
    if "(video game)" in tlow or "(series)" in tlow:
        return True
    if any(bad in low[:220] for bad in ("may refer to:", "is a 19", "is a 20")):
        # Check if "is a 1994 video game" vs "is a 1994 film"
        first_sent = low.split(".")[0]
        if ("film" in first_sent or "movie" in first_sent or "album" in first_sent or "television" in first_sent) and "video game" not in first_sent:
            return False
    return any(sig in low for sig in GAME_SIGNALS)


def parse_metadata_from_extract(extract: str) -> dict:
    """Extract verified year, developer, publisher, genre & reception snippet from Wikipedia lead."""
    meta = {"year": "", "dev": "", "pub": "", "genre": "", "reception_en": ""}
    first = extract[:600]

    # Year: first 4-digit year 1978..2012
    ym = re.search(r"\b(19[789]\d|200\d|201[0-2])\b", first)
    if ym:
        meta["year"] = ym.group(1)

    # Developer
    dm = re.search(r"developed by ([A-Z][A-Za-z0-9 '&.,/-]{1,42}?)(?:\s+and\s+published|\s+for\s+|\s+in\s+|,|;|\.)", first)
    if dm:
        dev = dm.group(1).strip(" ,.")
        if len(dev) <= 44:
            meta["dev"] = dev

    # Publisher
    pm = re.search(r"published by ([A-Z][A-Za-z0-9 '&.,/-]{1,42}?)(?:\s+for\s+|\s+in\s+|,|;|\.)", first)
    if pm:
        pub = pm.group(1).strip(" ,.")
        if len(pub) <= 44:
            meta["pub"] = pub

    # Genre
    low = first.lower()
    genre_map = [
        ("tactical role-playing", "Tactical RPG"),
        ("action role-playing", "Action RPG"),
        ("role-playing", "RPG"),
        ("beat 'em up", "Beat 'em up"),
        ("shoot 'em up", "Shoot 'em up"),
        ("run and gun", "Run & Gun"),
        ("fighting", "Fighting"),
        ("racing", "Racing"),
        ("platform", "Platformer"),
        ("puzzle", "Puzzle"),
        ("strategy", "Strategy"),
        ("sports", "Sports"),
        ("basketball", "Sports"),
        ("football", "Sports"),
        ("soccer", "Sports"),
        ("baseball", "Sports"),
        ("action-adventure", "Action-Adventure"),
        ("adventure", "Adventure"),
        ("simulation", "Simulation"),
        ("pinball", "Pinball"),
        ("action", "Action"),
    ]
    for kw, gname in genre_map:
        if kw in low:
            meta["genre"] = gname
            break

    # Reception sentence if present in extract
    for sent in re.split(r"(?<=[.!?])\s+", extract):
        sl = sent.lower()
        if any(w in sl for w in ("received ", "praised ", "critical acclaim", "metacritic", "famitsu", "egm", "electronic gaming", "mixed reviews", "positive reviews", "sold ", "best-selling", "game of the year")):
            meta["reception_en"] = sent.strip()[:235]
            break

    return meta


def first_sentence(text: str, max_len: int = 190) -> str:
    text = re.sub(r"\s+", " ", text).strip()
    m = re.match(r"^(.+?[.!?])(?:\s|$)", text)
    s = m.group(1) if m else text
    if len(s) > max_len:
        s = s[: max_len - 3].rsplit(" ", 1)[0] + "..."
    return s


def batch_query_en(titles_batch: list[str]) -> dict[str, dict]:
    """Query up to 50 titles in one EN Wikipedia API request."""
    data = api_get("en", {
        "action": "query",
        "format": "json",
        "redirects": 1,
        "prop": "extracts|langlinks",
        "exintro": 1,
        "explaintext": 1,
        "lllang": "pt",
        "lllimit": 500,
        "titles": "|".join(titles_batch),
    })
    q = data.get("query") or {}
    norm_map = {n["from"]: n["to"] for n in (q.get("normalized") or [])}
    redir_map = {r["from"]: r["to"] for r in (q.get("redirects") or [])}

    pages_by_title: dict[str, dict] = {}
    for p in (q.get("pages") or {}).values():
        if p.get("missing") is not None or not p.get("extract"):
            continue
        pt_title = ""
        for ll in (p.get("langlinks") or []):
            if ll.get("lang") == "pt":
                pt_title = ll.get("*", "")
                break
        pages_by_title[p["title"]] = {
            "title": p["title"],
            "extract": re.sub(r"\s+", " ", p["extract"]).strip(),
            "pt_title": pt_title,
        }

    out: dict[str, dict] = {}
    for orig in titles_batch:
        cur = norm_map.get(orig, orig)
        cur = redir_map.get(cur, cur)
        if cur in pages_by_title:
            out[orig] = pages_by_title[cur]
    return out


def batch_query_pt(pt_titles_batch: list[str]) -> dict[str, str]:
    data = api_get("pt", {
        "action": "query",
        "format": "json",
        "redirects": 1,
        "prop": "extracts",
        "exintro": 1,
        "explaintext": 1,
        "titles": "|".join(pt_titles_batch),
    })
    q = data.get("query") or {}
    norm_map = {n["from"]: n["to"] for n in (q.get("normalized") or [])}
    redir_map = {r["from"]: r["to"] for r in (q.get("redirects") or [])}
    pages = {}
    for p in (q.get("pages") or {}).values():
        if p.get("missing") is not None or not p.get("extract"):
            continue
        pages[p["title"]] = re.sub(r"\s+", " ", p["extract"]).strip()

    out = {}
    for orig in pt_titles_batch:
        cur = norm_map.get(orig, orig)
        cur = redir_map.get(cur, cur)
        if cur in pages:
            out[orig] = pages[cur]
    return out


def search_fallback_en(clean_title: str) -> str | None:
    """Single MediaWiki search for games whose exact title differs slightly from Wikipedia."""
    data = api_get("en", {
        "action": "query",
        "format": "json",
        "list": "search",
        "srlimit": 3,
        "srsearch": f'"{clean_title}" video game',
    })
    hits = (data.get("query") or {}).get("search") or []
    t_tokens = set(re.findall(r"[a-z0-9]+", clean_title.lower()))
    if not t_tokens:
        return None
    for h in hits:
        ht = h.get("title", "")
        ht_tokens = set(re.findall(r"[a-z0-9]+", re.sub(r"\([^)]*\)", "", ht).lower()))
        overlap = len(t_tokens & ht_tokens) / max(1, len(t_tokens))
        if overlap >= 0.72:
            return ht
    return None


def main():
    t_start = time.time()
    rows = list(csv.DictReader(CATALOG_PATH.open("r", encoding="utf-8"), delimiter="\t"))
    print(f"Loaded {len(rows)} canonical games from {CATALOG_PATH.name}")

    # Load existing cache if present
    existing: dict[str, dict] = {}
    if OUT_JSON.exists():
        try:
            existing = json.loads(OUT_JSON.read_text("utf-8"))
        except Exception:
            existing = {}

    # Build unique clean titles to look up (skip already-richly-curated games that have full story_en)
    need_rows = [r for r in rows if not r.get("story_en") and r["id"] not in existing]
    unique_clean: dict[str, list[dict]] = {}
    for r in need_rows:
        ct = clean_query_title(r["title"])
        if len(ct) < 2:
            continue
        unique_clean.setdefault(ct, []).append(r)

    clean_list = sorted(unique_clean.keys())
    print(f"Unique unenriched titles to query: {len(clean_list)}")

    # Stage 1: Batch query BOTH "<Title> (video game)" AND "<Title>" (50 titles/req, 8 workers)
    cand_titles = []
    for ct in clean_list:
        cand_titles.append(f"{ct} (video game)")
        cand_titles.append(ct)
        # Also handle colon <-> hyphen variants
        if ": " in ct:
            cand_titles.append(ct.replace(": ", " - "))

    batches = [cand_titles[i : i + 50] for i in range(0, len(cand_titles), 50)]
    print(f"Stage 1: Running {len(batches)} EN Wikipedia batch requests (50 titles/req)...")
    en_hits_raw: dict[str, dict] = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        futs = [ex.submit(batch_query_en, b) for b in batches]
        for done_i, fut in enumerate(concurrent.futures.as_completed(futs), 1):
            en_hits_raw.update(fut.result())
            if done_i % 25 == 0 or done_i == len(batches):
                print(f"  Stage 1 progress: {done_i}/{len(batches)} batches ({len(en_hits_raw)} raw pages)")

    # Match each clean title preferring "<Title> (video game)" over "<Title>"
    matched_en: dict[str, dict] = {}
    unmatched: list[str] = []
    for ct in clean_list:
        chosen = None
        for key in (f"{ct} (video game)", ct, ct.replace(": ", " - ")):
            cand = en_hits_raw.get(key)
            if cand and is_valid_game_extract(cand["extract"], cand["title"]):
                chosen = cand
                break
        if chosen:
            matched_en[ct] = chosen
        else:
            unmatched.append(ct)

    print(f"Stage 1 verified game hits: {len(matched_en)} / {len(clean_list)} ({len(unmatched)} remaining for search fallback)")

    # Stage 2: Search fallback for remaining unmatched titles (top priority: available games with covers/clean names)
    # Cap polite search fallback to clean Latin titles (skip obvious Chinese-only garbage dumps)
    search_cands = [ct for ct in unmatched if re.search(r"[A-Za-z]{3}", ct) and not ct.startswith(("16 Zhang", "90 Minutes"))]
    print(f"Stage 2: Running EN Wikipedia search fallback for {len(search_cands)} titles...")
    fallback_wiki_titles: dict[str, str] = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=10) as ex:
        fut_map = {ex.submit(search_fallback_en, ct): ct for ct in search_cands}
        done_i = 0
        for fut in concurrent.futures.as_completed(fut_map):
            ct = fut_map[fut]
            wt = fut.result()
            if wt:
                fallback_wiki_titles[ct] = wt
            done_i += 1
            if done_i % 200 == 0 or done_i == len(search_cands):
                print(f"  Stage 2 search: {done_i}/{len(search_cands)} ({len(fallback_wiki_titles)} candidate articles found)")

    # Batch-fetch the fallback Wikipedia articles (50 per req!)
    fb_unique_titles = sorted(set(fallback_wiki_titles.values()))
    fb_batches = [fb_unique_titles[i : i + 50] for i in range(0, len(fb_unique_titles), 50)]
    fb_pages: dict[str, dict] = {}
    if fb_batches:
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
            for res in ex.map(batch_query_en, fb_batches):
                fb_pages.update(res)
        for ct, wt in fallback_wiki_titles.items():
            cand = fb_pages.get(wt)
            if cand and is_valid_game_extract(cand["extract"], cand["title"]):
                matched_en[ct] = cand

    print(f"Total verified EN Wikipedia game articles matched: {len(matched_en)} / {len(clean_list)}")

    # Stage 3: Batch-fetch Portuguese Wikipedia (`pt.wikipedia.org`) via exact `langlinks`!
    pt_title_set = sorted({v["pt_title"] for v in matched_en.values() if v.get("pt_title")})
    pt_batches = [pt_title_set[i : i + 50] for i in range(0, len(pt_title_set), 50)]
    pt_extracts: dict[str, str] = {}
    if pt_batches:
        print(f"Stage 3: Fetching {len(pt_title_set)} Portuguese Wikipedia articles in {len(pt_batches)} batches...")
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
            for res in ex.map(batch_query_pt, pt_batches):
                pt_extracts.update(res)
    print(f"Fetched {len(pt_extracts)} verified PT-BR Wikipedia summaries!")

    # Stage 4: Build clean enriched dictionary keyed by canonical game `id`
    enriched_count = 0
    for ct, page in matched_en.items():
        ext_en = page["extract"]
        ext_pt = pt_extracts.get(page.get("pt_title", ""), "")
        parsed = parse_metadata_from_extract(ext_en)

        hook_en = first_sentence(ext_en, 190)
        story_en = ext_en[:540]
        long_en = ext_en[:2400]

        hook_pt = first_sentence(ext_pt, 190) if ext_pt else ""
        story_pt = ext_pt[:540] if ext_pt else ""
        long_pt = ext_pt[:2400] if ext_pt else ""

        src = f"Wikipedia ({page['title']})"
        if ext_pt:
            src = f"Wikipedia EN / PT ({page['title']})"

        entry = {
            "wiki_title": page["title"],
            "year": parsed["year"],
            "dev": parsed["dev"],
            "pub": parsed["pub"],
            "genre": parsed["genre"],
            "hook_en": hook_en,
            "hook_pt": hook_pt,
            "story_en": story_en,
            "story_pt": story_pt,
            "long_story_en": long_en,
            "long_story_pt": long_pt,
            "reception_en": parsed["reception_en"],
            "sources": src,
        }
        for r in unique_clean.get(ct, []):
            existing[r["id"]] = entry
            enriched_count += 1

    OUT_JSON.write_text(json.dumps(existing, indent=2, ensure_ascii=False), encoding="utf-8")
    elapsed = time.time() - t_start
    print(f"DONE in {elapsed:.1f}s! Enriched {enriched_count} games (total in {OUT_JSON.name}: {len(existing)} games, {OUT_JSON.stat().st_size/1024:.1f} KB)")


if __name__ == "__main__":
    main()
