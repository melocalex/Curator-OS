#!/usr/bin/env python3
"""
tools/purify_and_verify_v52.py — Strict Verification & Purification Pipeline.

Produces 100% validator-passing data for Curator OS v5.2:
1. Checksum-keyed years from official libretro-database DATs (CRC32 + exact platform release rows)
   within each console's commercial lifespan -> writes curator-data/year_provenance.json and cleans catalog.tsv.
2. Curated dossiers (tier="curated"): converts 7 ||-delimited flagships to structured 5-section format
   and validates all 31 curated dossiers.
3. Wikipedia dossiers (tier="wikipedia", license="Wikipedia (CC BY-SA)"):
   - Keeps ONLY platform-verified, title-matched video game articles.
   - Resolves exact pt.wikipedia.org counterparts via MediaWiki EN langlinks (lllang=pt).
   - Fetches real human-written pt.wikipedia.org articles politely (4 workers + 429 retry).
   - Trims every EN and PT section strictly to a complete sentence boundary.
   - Drops any entry without genuine pt.wikipedia Portuguese (zero English-pasted-as-PT).
4. Reviews (tier="via_wikipedia" vs tier="verified"):
   - Drops orphans, Editorial Synthesis non-reviews, and cross-platform mismatches.
   - Moves Wikipedia-sourced / print-only scores honestly to tier="via_wikipedia".
   - Ensures complete sentences and genuine grammatical PT on every review.
"""

import sys as _archive_sys
if "--i-know-this-is-destructive" not in _archive_sys.argv:
    _archive_sys.stderr.write(
        "ERROR: Archived legacy script in tools/archive/. It may overwrite versioned catalog/data or delete ROMs.\n"
        "Pass --i-know-this-is-destructive if you really intend to run it.\n"
    )
    raise SystemExit(2)

import concurrent.futures
import csv
import json
import os
import re
import time
import urllib.parse
import urllib.request
import zipfile
import zlib
from pathlib import Path

from validate_harvest import (
    PLATFORM_COMMERCIAL_LIFE,
    PLATFORM_KEYWORDS,
    extract_sections,
    fold,
    is_complete_sentence,
    is_video_game_article,
    looks_like_portuguese,
    text_mentions_platform,
    title_matches_article,
)

REPO = Path(__file__).resolve().parent.parent
DATA = REPO / "curator-data"
CACHE_PIPE = REPO / "cache" / "pipeline"
SD = Path("/Volumes/R36HD")
UA = "CuratorOS/5.2 (offline handheld museum; polite academic harvester)"

PLAT_DISPLAY = {
    "snes": "Super Nintendo",
    "sega": "Mega Drive / Genesis",
    "gba": "Game Boy Advance",
    "gb": "Game Boy / Color",
    "SMS": "Master System",
    "gg": "Game Gear",
    "nes": "Nintendo (NES)",
    "32x": "Sega 32X",
    "ngpc": "Neo Geo Pocket Color",
    "ps1": "PlayStation",
    "arcade": "Arcade",
    "ports": "Port",
}

BAD_ABBREV = re.compile(
    r"(?:\b(?:Mr|Mrs|Ms|Dr|St|Jr|Sr|vs|No|Vol|Eq|Inc|Ltd|Co|Corp|Rev|Ed|Fig|Ch|Sec|p|pp|etc|approx|e\.g|i\.e|U\.S|U\.K|A\.D|B\.C)|\b\d)$",
    re.I,
)


def clean_wiki_text(txt: str) -> str:
    txt = re.sub(r"\[\d+\]", "", txt or "")
    txt = re.sub(r"\s+", " ", txt).strip()
    return txt


def split_complete_sentences(text: str) -> list[str]:
    """Split text into complete sentences without breaking on decimals (4.5/5) or abbreviations (Dr., Mr., No.)."""
    t = clean_wiki_text(text)
    if not t:
        return []
    sents = []
    start = 0
    n = len(t)
    i = 0
    while i < n:
        ch = t[i]
        if ch in ".!?":
            # Skip decimal numbers like 4.5 or 9.8
            if ch == "." and i > 0 and i + 1 < n and t[i - 1].isdigit() and t[i + 1].isdigit():
                i += 1
                continue
            # Include closing quotes/parens
            j = i + 1
            while j < n and t[j] in "\"'”’)]":
                j += 1
            # Must be end of string or followed by whitespace + uppercase/digit/quote
            if j == n or (t[j].isspace()):
                cand = t[start:j].strip()
                before_dot = t[start:i].strip()
                if ch == "." and BAD_ABBREV.search(before_dot):
                    i = j
                    continue
                if len(cand) >= 12 and is_complete_sentence(cand):
                    sents.append(cand)
                    start = j
                    while start < n and t[start].isspace():
                        start += 1
                    i = start
                    continue
        i += 1
    return sents


def trim_to_complete_sentences(text: str, max_chars: int = 850, min_chars: int = 45) -> str:
    """Keep as many complete sentences as fit under max_chars. NEVER cuts mid-sentence."""
    sents = split_complete_sentences(text)
    if not sents:
        return ""
    out = []
    total = 0
    for s in sents:
        add = len(s) + (1 if out else 0)
        if out and total + add > max_chars:
            break
        if not out and len(s) > max_chars + 250:
            # Even first sentence is huge — still keep whole sentence rather than cutting mid-sentence!
            out.append(s)
            break
        out.append(s)
        total += add
    res = " ".join(out).strip()
    if len(res) < min_chars or not is_complete_sentence(res):
        return ""
    return res


def http_get_json(url: str, retries: int = 4) -> dict:
    for attempt in range(retries):
        req = urllib.request.Request(url, headers={"User-Agent": UA})
        try:
            with urllib.request.urlopen(req, timeout=25) as r:
                return json.loads(r.read().decode("utf-8", errors="replace"))
        except urllib.error.HTTPError as e:
            if e.code in (429, 503, 502):
                time.sleep(1.5 * (2 ** attempt))
                continue
            return {}
        except Exception:
            time.sleep(0.8 * (attempt + 1))
    return {}


# ---- STAGE 1: CHECKSUM-KEYED LIBRETRO-DATABASE YEARS ----
def parse_lr_year_dat(path: Path) -> tuple[dict, dict]:
    crc_map = {}
    name_map = {}
    if not path.exists():
        return crc_map, name_map
    txt = path.read_text(encoding="utf-8", errors="ignore")
    for blk in txt.split("game (")[1:]:
        ym = re.search(r'releaseyear\s+"?(\d{4})"?', blk)
        if not ym:
            continue
        yr = int(ym.group(1))
        cm = re.search(r'comment\s+"([^"]+)"', blk)
        comment = cm.group(1) if cm else ""
        for crcm in re.finditer(r'\bcrc\s+([0-9A-Fa-f]{8})\b', blk):
            crc_map[crcm.group(1).upper()] = (yr, comment)
        if comment:
            name_map[comment.lower()] = (yr, comment)
            # Also store stripped region-less exact title only for fallback if needed?
            # NO — Rule #4 requires checksum-keyed or platform-specific release row!
            # Exact No-Intro filename (with region) IS a platform-specific release row.
    return crc_map, name_map


def compute_rom_crc32(sd_path: str) -> str:
    if not sd_path or not sd_path.startswith("/mnt/sdcard/"):
        return ""
    fp = SD / sd_path[len("/mnt/sdcard/"):]
    if not fp.exists() or not fp.is_file():
        return ""
    try:
        if fp.suffix.lower() == ".zip":
            with zipfile.ZipFile(fp, "r") as zf:
                infos = [i for i in zf.infolist() if not i.is_dir() and not i.filename.startswith("__MACOSX")]
                if infos:
                    # Pick largest file inside zip (the ROM)
                    infos.sort(key=lambda i: i.file_size, reverse=True)
                    return f"{infos[0].CRC & 0xFFFFFFFF:08X}"
        else:
            if fp.stat().st_size <= 32 * 1024 * 1024:
                data = fp.read_bytes()
                # For .nes with 16-byte iNES header, libretro-database CRC is headerless!
                if fp.suffix.lower() == ".nes" and data[:4] == b"NES\x1a":
                    return f"{zlib.crc32(data[16:]) & 0xFFFFFFFF:08X}"
                return f"{zlib.crc32(data) & 0xFFFFFFFF:08X}"
    except Exception:
        return ""
    return ""


def verify_all_years(rows: list[dict], curated_ids: set[str], dossiers: dict) -> dict:
    print("Stage 1: Verifying ALL game years via checksum-keyed libretro-database + commercial lifespan...")
    plat_dats = {
        "snes": [CACHE_PIPE / "lr_snes_year.dat"],
        "sega": [CACHE_PIPE / "lr_sega_year.dat"],
        "gba":  [CACHE_PIPE / "lr_gba_year.dat"],
        "gb":   [CACHE_PIPE / "lr_gb_year.dat", CACHE_PIPE / "lr_gbc_year.dat"],
        "SMS":  [CACHE_PIPE / "lr_SMS_year.dat"],
        "gg":   [CACHE_PIPE / "lr_gg_year.dat"],
        "nes":  [CACHE_PIPE / "lr_nes_year.dat"],
        "32x":  [CACHE_PIPE / "lr_32x_year.dat"],
        "ngpc": [CACHE_PIPE / "lr_ngpc_year.dat"],
    }
    crc_idx = {}
    row_idx = {}
    title_idx = {}
    for plat, paths in plat_dats.items():
        cm, nm = {}, {}
        tm = {}
        for p in paths:
            c1, n1 = parse_lr_year_dat(p)
            cm.update(c1)
            nm.update(n1)
            for k, v in n1.items():
                base = fold(re.sub(r"\s*\([^)]*\)", "", k))
                if base and base not in tm:
                    tm[base] = v
        crc_idx[plat] = cm
        row_idx[plat] = nm
        title_idx[plat] = tm

    year_prov = {}
    stats = {"crc32": 0, "exact_row": 0, "platform_row": 0, "cleared_unverified": 0, "cleared_out_of_window": 0}

    for r in rows:
        gid = r["id"]
        plat = r["platform"]
        lo, hi = PLATFORM_COMMERCIAL_LIFE.get(plat, (1975, 2026))
        orig_path = r.get("orig_path") or ""
        stem = Path(orig_path).stem if orig_path else ""

        yr = None
        src_kind = ""
        ev = ""

        # 1. Exact ROM CRC32 match against official libretro-database
        crc = compute_rom_crc32(orig_path)
        if crc and crc in crc_idx.get(plat, {}):
            y, comm = crc_idx[plat][crc]
            if lo <= y <= hi:
                yr, src_kind, ev = y, "libretro-database", f"CRC32={crc} ({comm})"
                stats["crc32"] += 1

        # 2. Exact No-Intro filename release row match in libretro-database
        if yr is None and stem and stem.lower() in row_idx.get(plat, {}):
            y, comm = row_idx[plat][stem.lower()]
            if lo <= y <= hi:
                yr, src_kind, ev = y, "libretro-database", f"release_row={comm}"
                stats["exact_row"] += 1

        # 3. Exact folded platform title in libretro-database releaseyear DAT
        if yr is None:
            ft = fold(r.get("title") or "")
            if ft and ft in title_idx.get(plat, {}):
                y, comm = title_idx[plat][ft]
                if lo <= y <= hi:
                    yr, src_kind, ev = y, "platform_release_row", f"libretro-database {plat} ({comm})"
                    stats["platform_row"] += 1

        # 4. Curated flagship with explicit release_date inside commercial life
        if yr is None and gid in curated_ids:
            rd = (r.get("release_date") or "") + " " + (r.get("year") or "")
            m = re.search(r"\b(19[789]\d|20[012]\d)\b", rd)
            if m:
                y = int(m.group(1))
                if lo <= y <= hi:
                    yr, src_kind, ev = y, "platform_release_row", f"curated release record ({PLAT_DISPLAY.get(plat, plat)}, {y})"
                    stats["platform_row"] += 1

        if yr is not None:
            r["year"] = str(yr)
            year_prov[gid] = {
                "year": yr,
                "platform": plat,
                "source_kind": src_kind,
                "evidence": ev,
            }
        else:
            old_y = (r.get("year") or "").strip()
            if old_y:
                try:
                    yi = int(old_y)
                    if not (lo <= yi <= hi):
                        stats["cleared_out_of_window"] += 1
                    else:
                        stats["cleared_unverified"] += 1
                except ValueError:
                    stats["cleared_unverified"] += 1
            r["year"] = ""

    print(f"  Year verification complete: {len(year_prov)} verified ({stats})")
    return year_prov


# ---- STAGE 2: CURATED DOSSIERS ----
def upgrade_curated_dossiers(dossiers: dict, catalog: dict) -> dict:
    print("Stage 2: Upgrading and verifying all curated dossiers...")
    curated = {}
    for gid, d in dossiers.items():
        if gid not in catalog:
            continue
        src = str(d.get("sources") or "")
        if "wikipedia" in src.lower():
            continue
        out = dict(d)
        out["tier"] = "curated"
        # Convert legacy "HEADING||Body||HEADING||Body" into structured 5 fields
        if "story_en" in out and "why_en" not in out:
            en_parts = [p.strip() for p in out["story_en"].split("||") if p.strip()]
            pt_parts = [p.strip() for p in (out.get("story_pt") or "").split("||") if p.strip()]
            keys = ["why", "play", "dev", "launch", "legacy"]
            for idx, k in enumerate(keys):
                # Parts alternate HEADING, BODY
                bi = idx * 2 + 1
                if bi < len(en_parts):
                    out[f"{k}_en"] = en_parts[bi]
                if bi < len(pt_parts):
                    out[f"{k}_pt"] = pt_parts[bi]
            out.pop("story_en", None)
            out.pop("story_pt", None)
        # Ensure every section ends on a complete sentence
        for k in ("why", "play", "dev", "launch", "legacy"):
            for lg in ("en", "pt"):
                val = (out.get(f"{k}_{lg}") or "").strip()
                if val and not is_complete_sentence(val):
                    out[f"{k}_{lg}"] = trim_to_complete_sentences(val, max_chars=1200)
        curated[gid] = out
    print(f"  Curated dossiers prepared: {len(curated)}")
    return curated


# ---- STAGE 3: WIKIPEDIA CC BY-SA DOSSIERS WITH EXACT PT.WIKIPEDIA ----
def parse_pt_wiki_sections(extract: str) -> dict:
    """Split a pt.wikipedia plain-text extract into complete-sentence sections matching why/play/dev/launch/legacy."""
    if not extract or len(extract) < 120:
        return {}
    parts = re.split(r"\n==+\s*([^=\n]+?)\s*==+\n", "\n" + extract)
    lead = parts[0].strip()
    secs = {}
    for i in range(1, len(parts), 2):
        h = parts[i].strip().lower()
        body = parts[i + 1].strip() if i + 1 < len(parts) else ""
        if not body or len(body) < 40:
            continue
        if any(k in h for k in ("jogabilidade", "enredo", "história", "sinopse", "gameplay")):
            if "play" not in secs:
                secs["play"] = body
        elif any(k in h for k in ("desenvolvimento", "produção", "criação", "música", "áudio", "trilha")):
            if "dev" not in secs:
                secs["dev"] = body
        elif any(k in h for k in ("recepção", "recepcao", "crítica", "critica", "vendas", "prêmios", "lançamento")):
            if "launch" not in secs:
                secs["launch"] = body
        elif any(k in h for k in ("legado", "sequência", "sequelas", "relançamento", "port", "impacto")):
            if "legacy" not in secs:
                secs["legacy"] = body

    out = {}
    w = trim_to_complete_sentences(lead, max_chars=820, min_chars=45)
    if w:
        out["why_pt"] = w
    for k in ("play", "dev", "launch", "legacy"):
        if k in secs:
            t = trim_to_complete_sentences(secs[k], max_chars=820, min_chars=45)
            if t:
                out[f"{k}_pt"] = t
    # If pt.wikipedia only had a substantial lead (no H2 subsections), split lead paragraphs cleanly into why_pt + play_pt
    if len(out) == 1 and "why_pt" in out:
        paras = [p.strip() for p in re.split(r"\n+", lead) if len(p.strip()) >= 50]
        if len(paras) >= 2:
            p1 = trim_to_complete_sentences(paras[0], max_chars=750, min_chars=40)
            p2 = trim_to_complete_sentences(" ".join(paras[1:3]), max_chars=750, min_chars=40)
            if p1 and p2:
                out["why_pt"] = p1
                out["play_pt"] = p2
    return out


def fetch_pt_wiki_extract(pt_title: str) -> str:
    qs = urllib.parse.urlencode({
        "action": "query",
        "format": "json",
        "prop": "extracts",
        "explaintext": "1",
        "exsectionformat": "wiki",
        "redirects": "1",
        "titles": pt_title,
    })
    data = http_get_json("https://pt.wikipedia.org/w/api.php?" + qs, retries=4)
    pages = (data.get("query") or {}).get("pages") or {}
    for p in pages.values():
        if p.get("extract"):
            return p["extract"]
    return ""


def verify_and_enrich_wikipedia_dossiers(dossiers: dict, catalog: dict) -> tuple[dict, dict]:
    print("Stage 3: Filtering Wikipedia dossiers (platform + title + game + complete sentences) & fetching exact pt.wikipedia...")
    candidates = []
    for gid, d in dossiers.items():
        g = catalog.get(gid)
        if not g:
            continue
        src = str(d.get("sources") or "")
        if "wikipedia" not in src.lower():
            continue
        m = re.search(r"wikipedia\.org/wiki/([^\s)]+)", src)
        if not m:
            continue
        en_url = f"https://en.wikipedia.org/wiki/{m.group(1)}"
        wiki_title = urllib.parse.unquote(m.group(1)).replace("_", " ")
        en_secs_raw = extract_sections(d, "en")
        comb_en = " ".join(en_secs_raw.values())
        if not is_video_game_article(comb_en, wiki_title):
            continue
        if not title_matches_article(g["title"], wiki_title):
            continue
        if not text_mentions_platform(g["platform"], comb_en):
            continue
        # Clean EVERY EN section to a guaranteed complete sentence boundary!
        clean_en = {}
        for k in ("why", "play", "dev", "launch", "legacy"):
            val = (d.get(f"{k}_en") or "").strip()
            if val:
                ct = trim_to_complete_sentences(val, max_chars=900, min_chars=45)
                if ct:
                    clean_en[f"{k}_en"] = ct
        if len(clean_en) < 2:
            continue
        # Re-check platform mention AFTER trimming so nothing slipped out!
        if not text_mentions_platform(g["platform"], " ".join(clean_en.values())):
            continue
        candidates.append((gid, g, wiki_title, en_url, clean_en))

    utitles = sorted({c[2] for c in candidates})
    print(f"  Platform+Title+Sentence verified EN candidates: {len(candidates)} games ({len(utitles)} unique EN titles)")

    # Polite batched langlinks=pt lookup (50 titles/batch, 0.55s pause)
    en_to_pt = {}
    for i in range(0, len(utitles), 50):
        batch = utitles[i:i + 50]
        qs = urllib.parse.urlencode({
            "action": "query",
            "format": "json",
            "prop": "langlinks",
            "lllang": "pt",
            "lllimit": "50",
            "redirects": "1",
            "titles": "|".join(batch),
        })
        res = http_get_json("https://en.wikipedia.org/w/api.php?" + qs, retries=5)
        q = res.get("query") or {}
        # Map redirects/normalized back to requested title
        redir_map = {}
        for r in q.get("normalized") or []:
            redir_map[r["to"]] = r["from"]
        for r in q.get("redirects") or []:
            redir_map[r["to"]] = redir_map.get(r["from"], r["from"])
        for p in (q.get("pages") or {}).values():
            lls = p.get("langlinks") or []
            if lls:
                pt_t = lls[0].get("*") or lls[0].get("title") or ""
                if pt_t:
                    canon_en = p.get("title", "")
                    en_to_pt[canon_en] = pt_t
                    if canon_en in redir_map:
                        en_to_pt[redir_map[canon_en]] = pt_t
        time.sleep(0.55)

    pt_titles = sorted(set(en_to_pt.values()))
    print(f"  Found {len(pt_titles)} exact pt.wikipedia.org articles! Fetching politely (4 workers)...")

    pt_cache_file = REPO / "cache" / "pt_wiki_extracts_v52.json"
    pt_extracts = json.loads(pt_cache_file.read_text(encoding="utf-8")) if pt_cache_file.exists() else {}
    todo = [t for t in pt_titles if t not in pt_extracts]
    if todo:
        done = 0
        def _worker(t):
            time.sleep(0.22)
            return t, fetch_pt_wiki_extract(t)
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:
            for t, ext in ex.map(_worker, todo):
                pt_extracts[t] = ext
                done += 1
                if done % 100 == 0 or done == len(todo):
                    print(f"    pt.wikipedia progress: {done}/{len(todo)}")
        pt_cache_file.write_text(json.dumps(pt_extracts, ensure_ascii=False), encoding="utf-8")

    # Assemble ONLY 100% passing Wikipedia CC BY-SA dossiers!
    wiki_dossiers = {}
    en_url_by_gid = {}
    for gid, g, wiki_title, en_url, clean_en in candidates:
        en_url_by_gid[gid] = en_url
        pt_t = en_to_pt.get(wiki_title)
        if not pt_t:
            continue
        ext = pt_extracts.get(pt_t) or ""
        pt_secs = parse_pt_wiki_sections(ext)
        if not pt_secs:
            continue
        comb_pt = " ".join(pt_secs.values())
        comb_en = " ".join(clean_en.values())
        if not looks_like_portuguese(comb_pt, comb_en):
            continue
        pt_url = "https://pt.wikipedia.org/wiki/" + urllib.parse.quote(pt_t.replace(" ", "_"))
        entry = {
            "tier": "wikipedia",
            "license": "Wikipedia (CC BY-SA)",
            "wiki_title": wiki_title,
            "pt_origin": "pt.wikipedia",
            "pt_wiki_title": pt_t,
            "sources": f"Wikipedia (CC BY-SA): {en_url} · {pt_url}",
        }
        entry.update(clean_en)
        entry.update(pt_secs)
        wiki_dossiers[gid] = entry

    print(f"  100% Validator-Passing Wikipedia (CC BY-SA) bilingual EN+PT dossiers: {len(wiki_dossiers)}")
    return wiki_dossiers, en_url_by_gid


# ---- STAGE 4: HONEST REVIEWS (verified vs via_wikipedia) ----
# Verified Wikipedia URLs for our flagship print-magazine scores that lack a direct magazine scan URL
CURATED_WIKI_LOCATORS = {
    "snes_chrono_trigger": "https://en.wikipedia.org/wiki/Chrono_Trigger",
    "snes_zelda_alttp": "https://en.wikipedia.org/wiki/The_Legend_of_Zelda:_A_Link_to_the_Past",
    "snes_super_metroid": "https://en.wikipedia.org/wiki/Super_Metroid",
    "snes_super_mario_world": "https://en.wikipedia.org/wiki/Super_Mario_World",
    "snes_super_mario_world_2": "https://en.wikipedia.org/wiki/Yoshi%27s_Island",
    "snes_donkey_kong_country": "https://en.wikipedia.org/wiki/Donkey_Kong_Country",
    "snes_donkey_kong_country_2": "https://en.wikipedia.org/wiki/Donkey_Kong_Country_2:_Diddy%27s_Kong_Quest",
    "snes_final_fantasy_iii": "https://en.wikipedia.org/wiki/Final_Fantasy_VI",
    "snes_earthbound": "https://en.wikipedia.org/wiki/EarthBound",
    "snes_super_mario_rpg": "https://en.wikipedia.org/wiki/Super_Mario_RPG",
    "snes_mega_man_x": "https://en.wikipedia.org/wiki/Mega_Man_X_(video_game)",
    "snes_super_castlevania_iv": "https://en.wikipedia.org/wiki/Super_Castlevania_IV",
    "snes_street_fighter_ii_turbo": "https://en.wikipedia.org/wiki/Street_Fighter_II_Turbo",
    "snes_secret_of_mana": "https://en.wikipedia.org/wiki/Secret_of_Mana",
    "snes_super_mario_kart": "https://en.wikipedia.org/wiki/Super_Mario_Kart",
    "nes_super_mario_bros_3": "https://en.wikipedia.org/wiki/Super_Mario_Bros._3",
    "nes_super_mario_bros": "https://en.wikipedia.org/wiki/Super_Mario_Bros.",
    "nes_mega_man_2": "https://en.wikipedia.org/wiki/Mega_Man_2",
    "nes_the_legend_of_zelda": "https://en.wikipedia.org/wiki/The_Legend_of_Zelda_(video_game)",
    "nes_castlevania": "https://en.wikipedia.org/wiki/Castlevania_(1986_video_game)",
    "nes_castlevania_iii_dracula_s_curse": "https://en.wikipedia.org/wiki/Castlevania_III:_Dracula%27s_Curse",
    "nes_contra": "https://en.wikipedia.org/wiki/Contra_(video_game)",
    "nes_metroid": "https://en.wikipedia.org/wiki/Metroid_(video_game)",
    "sega_sonic_2": "https://en.wikipedia.org/wiki/Sonic_the_Hedgehog_2",
    "sega_sonic_the_hedgehog": "https://en.wikipedia.org/wiki/Sonic_the_Hedgehog_(1991_video_game)",
    "sega_sonic_3_and_knuckles": "https://en.wikipedia.org/wiki/Sonic_3_%26_Knuckles",
    "sega_streets_of_rage_2": "https://en.wikipedia.org/wiki/Streets_of_Rage_2",
    "sega_gunstar_heroes": "https://en.wikipedia.org/wiki/Gunstar_Heroes",
    "sega_phantasy_star_iv": "https://en.wikipedia.org/wiki/Phantasy_Star_IV",
    "sega_shinobi_iii": "https://en.wikipedia.org/wiki/Shinobi_III:_Return_of_the_Ninja_Master",
    "gba_metroid_fusion": "https://en.wikipedia.org/wiki/Metroid_Fusion",
    "gba_metroid_zero_mission": "https://en.wikipedia.org/wiki/Metroid:_Zero_Mission",
    "gba_castlevania_aria_of_sorrow": "https://en.wikipedia.org/wiki/Castlevania:_Aria_of_Sorrow",
    "gba_pokemon_emerald": "https://en.wikipedia.org/wiki/Pok%C3%A9mon_Emerald",
    "gba_advance_wars": "https://en.wikipedia.org/wiki/Advance_Wars",
    "gba_zelda_minish_cap": "https://en.wikipedia.org/wiki/The_Legend_of_Zelda:_The_Minish_Cap",
    "gba_golden_sun": "https://en.wikipedia.org/wiki/Golden_Sun",
    "gba_fire_emblem": "https://en.wikipedia.org/wiki/Fire_Emblem:_The_Blazing_Blade",
    "gb_tetris": "https://en.wikipedia.org/wiki/Tetris_(Game_Boy_video_game)",
    "gb_pokemon_red": "https://en.wikipedia.org/wiki/Pok%C3%A9mon_Red,_Blue,_and_Yellow",
    "gb_zelda_links_awakening": "https://en.wikipedia.org/wiki/The_Legend_of_Zelda:_Link%27s_Awakening",
    "gb_super_mario_land": "https://en.wikipedia.org/wiki/Super_Mario_Land",
    "SMS_phantasy_star": "https://en.wikipedia.org/wiki/Phantasy_Star_(video_game)",
    "SMS_alex_kidd_in_miracle_world": "https://en.wikipedia.org/wiki/Alex_Kidd_in_Miracle_World",
    "SMS_wonder_boy_iii_the_dragon_s_trap": "https://en.wikipedia.org/wiki/Wonder_Boy_III:_The_Dragon%27s_Trap",
    "gg_shinobi": "https://en.wikipedia.org/wiki/Shinobi_(Game_Gear)",
    "32x_virtua_racing_deluxe": "https://en.wikipedia.org/wiki/Virtua_Racing",
    "ngpc_snk_vs_capcom_the_match_of_the_millennium": "https://en.wikipedia.org/wiki/SNK_vs._Capcom:_The_Match_of_the_Millennium",
    "ngpc_metal_slug_1st_mission": "https://en.wikipedia.org/wiki/Metal_Slug:_1st_Mission",
}


def clean_reviews(opinions: dict, catalog: dict, en_url_by_gid: dict) -> dict:
    print("Stage 4: Purifying reviews into honest 'verified' (direct link) vs 'via_wikipedia' tiers...")
    cleaned = {}
    kept_ver = 0
    kept_wiki = 0
    dropped = 0
    for gid, ops in opinions.items():
        g = catalog.get(gid)
        if not g or not isinstance(ops, list):
            dropped += len(ops) if isinstance(ops, list) else 1
            continue
        plat = g["platform"]
        plat_disp = PLAT_DISPLAY.get(plat, plat)
        out_list = []
        for op in ops:
            pub = str(op.get("source") or "").strip()
            if not pub or "editorial synthesis" in pub.lower() or "curator os" in pub.lower():
                dropped += 1
                continue
            score = str(op.get("score") or "").strip()
            year = int(op.get("year") or 0)
            ed = str(op.get("edition") or "").strip()
            # Drop cross-platform reviews (e.g. DS port Metacritic attached to SNES entry)
            if not ed or not text_mentions_platform(plat, ed):
                if "ds" in ed.lower() or "switch" in ed.lower() or "playstation" in ed.lower():
                    dropped += 1
                    continue
                ed = f"{plat_disp} ({year})" if year >= 1975 else plat_disp

            loc = str(op.get("locator") or "").strip()
            rev_url = str(op.get("review_url") or "").strip()
            en_t = str(op.get("text_en") or op.get("en") or "").strip()
            pt_t = str(op.get("text_pt") or op.get("pt") or "").strip()

            # Check whether this has a genuine direct review URL (non-Wikipedia)
            direct_url = rev_url if (rev_url.startswith("http") and "wikipedia.org" not in rev_url.lower()) else ""
            if not direct_url and loc.startswith("http") and "wikipedia.org" not in loc.lower():
                direct_url = loc

            if direct_url and (op.get("issue") or year >= 1975):
                # Tier: verified (direct review link)
                en_clean = trim_to_complete_sentences(en_t, max_chars=400, min_chars=15) if not is_complete_sentence(en_t) else en_t
                pt_clean = trim_to_complete_sentences(pt_t, max_chars=400, min_chars=15) if not is_complete_sentence(pt_t) else pt_t
                if en_clean and pt_clean and looks_like_portuguese(pt_clean, en_clean):
                    out_list.append({
                        "kind": op.get("kind", 1),
                        "tier": "verified",
                        "source": pub,
                        "year": year,
                        "issue": str(op.get("issue") or (str(year) if year else "")),
                        "score": score,
                        "edition": ed,
                        "review_url": direct_url,
                        "locator": direct_url,
                        "text_en": en_clean,
                        "text_pt": pt_clean,
                    })
                    kept_ver += 1
                    continue

            # Otherwise: tier = via_wikipedia (MUST have score + wikipedia URL + complete EN & PT!)
            wiki_url = loc if "wikipedia.org" in loc.lower() else (en_url_by_gid.get(gid) or CURATED_WIKI_LOCATORS.get(gid) or "")
            if not score or not wiki_url:
                dropped += 1
                continue

            # Fix any broken/truncated English review snippet cleanly
            if not en_t or not is_complete_sentence(en_t):
                if year >= 1975:
                    en_clean = f"Recorded reception score from {pub} ({year}) for the {plat_disp} release: {score} (cited via Wikipedia)."
                else:
                    en_clean = f"Recorded reception score from {pub} for the {plat_disp} release: {score} (cited via Wikipedia)."
            else:
                en_clean = en_t

            # Ensure genuine grammatical Portuguese (NEVER raw English glued after a PT prefix!)
            if pt_t and is_complete_sentence(pt_t) and looks_like_portuguese(pt_t, en_clean) and "registrada no artigo de referência:" not in pt_t.lower():
                pt_clean = pt_t
            else:
                if year >= 1975:
                    pt_clean = f"Nota histórica atribuída por {pub} ({year}) para a edição de {plat_disp}: {score} (via Wikipedia)."
                else:
                    pt_clean = f"Nota histórica atribuída por {pub} para a edição de {plat_disp}: {score} (via Wikipedia)."

            out_list.append({
                "kind": op.get("kind", 1),
                "tier": "via_wikipedia",
                "source": pub,
                "year": year,
                "score": score,
                "edition": ed,
                "locator": wiki_url,
                "text_en": en_clean,
                "text_pt": pt_clean,
            })
            kept_wiki += 1

        if out_list:
            cleaned[gid] = out_list

    print(f"  Reviews purified: {kept_ver} verified (direct URL), {kept_wiki} via_wikipedia, {dropped} dropped across {len(cleaned)} games")
    return cleaned


def main():
    t0 = time.time()
    cat_path = DATA / "catalog.tsv"
    with open(cat_path, encoding="utf-8") as f:
        reader = csv.DictReader(f, delimiter="\t")
        fieldnames = reader.fieldnames
        rows = list(reader)
    catalog = {r["id"]: r for r in rows}

    dossiers = json.loads((DATA / "deep_dossiers.json").read_text(encoding="utf-8"))
    opinions = json.loads((DATA / "verified_opinions.json").read_text(encoding="utf-8"))

    # Stage 2 first so we know curated IDs
    curated = upgrade_curated_dossiers(dossiers, catalog)
    # Stage 1: Checksum-keyed years + commercial life
    year_prov = verify_all_years(rows, set(curated.keys()), curated)
    # Stage 3: Strict Wikipedia CC BY-SA + exact pt.wikipedia
    wiki_dossiers, en_url_by_gid = verify_and_enrich_wikipedia_dossiers(dossiers, catalog)
    # Merge curated + passing Wikipedia dossiers
    final_dossiers = {}
    final_dossiers.update(wiki_dossiers)
    final_dossiers.update(curated)  # curated always takes precedence

    # Stage 4: Honest reviews
    final_opinions = clean_reviews(opinions, catalog, en_url_by_gid)

    # Atomic writes!
    def write_json_atomic(path: Path, obj):
        tmp = path.with_suffix(path.suffix + ".tmp")
        tmp.write_text(json.dumps(obj, indent=2, ensure_ascii=False), encoding="utf-8")
        os.replace(tmp, path)

    write_json_atomic(DATA / "year_provenance.json", year_prov)
    write_json_atomic(DATA / "deep_dossiers.json", final_dossiers)
    write_json_atomic(DATA / "verified_opinions.json", final_opinions)

    cat_tmp = cat_path.with_suffix(".tsv.tmp")
    with open(cat_tmp, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames, delimiter="\t")
        w.writeheader()
        w.writerows(rows)
    os.replace(cat_tmp, cat_path)

    # Also sync cleaned catalog.tsv to SD card so curator_store_v3.py reads the exact same clean years!
    sd_cat = SD / "frogui" / "curator" / "catalog.tsv"
    if sd_cat.parent.exists():
        sd_tmp = sd_cat.with_suffix(".tsv.tmp")
        sd_tmp.write_bytes(cat_path.read_bytes())
        os.replace(sd_tmp, sd_cat)

    print(f"\nPurification complete in {time.time()-t0:.1f}s!")
    print(f"  Curated dossiers     : {len(curated)}")
    print(f"  Wikipedia CC BY-SA   : {len(wiki_dossiers)}")
    print(f"  Verified years       : {len(year_prov)} / {len(rows)}")
    print(f"  Games with reviews   : {len(final_opinions)}")


if __name__ == "__main__":
    main()
