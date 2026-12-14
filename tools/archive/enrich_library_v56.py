#!/usr/bin/env python3
"""
tools/enrich_library_v56.py — Curator OS v5.6 6,120-Game Data Enrichment Pipeline (Track 1)

Stages:
  1. Libretro DAT & existing harvest audit/cleanup (dev, pub, genre, franchise, users, years)
  2. Batched EN Wikipedia resolution + full multi-section extracts + Wikidata wbgetentities (P577/P178/P123/P136/P179/sitelinks)
  3. Batched PT-BR Wikipedia extraction (807 existing wiki_pt_title + newly discovered langlinks/sitelinks)
  4. Strict anti-fabrication validation, dossier promotion, press score extraction, and atomic writes

Checkpointing:
  Atomic checkpoint every 50 items to cache/enrich_v56_checkpoint.json + cache/enrich_v56_status.json.
"""
from __future__ import annotations

import sys as _archive_sys
if "--i-know-this-is-destructive" not in _archive_sys.argv:
    _archive_sys.stderr.write(
        "ERROR: Archived legacy script in tools/archive/. It may overwrite versioned catalog/data or delete ROMs.\n"
        "Pass --i-know-this-is-destructive if you really intend to run it.\n"
    )
    raise SystemExit(2)


import argparse
import concurrent.futures
import csv
import json
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import zipfile
import zlib
from pathlib import Path

TOOLS_DIR = Path(__file__).resolve().parent
REPO = TOOLS_DIR.parent
DATA = REPO / "curator-data"
CACHE_DIR = REPO / "cache"
CACHE_PIPE = CACHE_DIR / "pipeline"
CHECKPOINT_PATH = CACHE_DIR / "enrich_v56_checkpoint.json"
STATUS_JSON_PATH = CACHE_DIR / "enrich_v56_status.json"
PT_CACHE_PATH = CACHE_DIR / "pt_wiki_extracts_v52.json"

sys.path.insert(0, str(TOOLS_DIR))
from validate_harvest import (
    PLATFORM_COMMERCIAL_LIFE,
    PLATFORM_KEYWORDS,
    detect_sd_root,
    extract_sections,
    fold,
    has_non_game_lead,
    is_complete_sentence,
    is_video_game_article,
    looks_like_portuguese,
    text_mentions_platform,
    title_matches_article,
)

UA = "CuratorOS/5.6 (https://github.com/melocalex/Curator-OS; offline handheld museum harvester)"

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

PLAT_WIKI_QUAL = {
    "snes": ["Super Nintendo Entertainment System", "SNES", "Super NES", "Super Famicom"],
    "sega": ["Sega Genesis", "Mega Drive"],
    "gba": ["Game Boy Advance"],
    "gb": ["Game Boy", "Game Boy Color"],
    "SMS": ["Master System", "Sega Master System"],
    "gg": ["Game Gear"],
    "nes": ["Nintendo Entertainment System", "NES"],
    "32x": ["32X", "Sega 32X"],
    "ngpc": ["Neo Geo Pocket Color", "Neo Geo Pocket"],
    "ports": ["video game"],
}

BAD_ABBREV = re.compile(
    r"(?:\b(?:Mr|Mrs|Ms|Dr|St|Jr|Sr|vs|No|Vol|Eq|Inc|Ltd|Co|Corp|Rev|Ed|Fig|Ch|Sec|p|pp|etc|approx|e\.g|i\.e|lit|U\.S|U\.K|A\.D|B\.C)\.|^\s*\d+\.)$",
    re.I,
)

NOISY_RE = re.compile(
    r"^\s*(?:the )?list of |may refer to:|can refer to:|pode referir-se|esta é uma lista|"
    r"lista de jogos|is a \d{4} (?:\w+ )?(?:superhero |action |animated |science fiction |horror |comedy )?film\b|"
    r"é um filme |is a fictional |é um personagem fictício|radio station|"
    r"chronological list of games|related to the .* brand",
    re.I,
)

PRESS_PATTERNS = [
    ("Famitsu", [
        re.compile(r"(?<![\d.])(\d{2}\s*/\s*40)(?![\d.])\s+(?:from|by)\s+Famitsu\b", re.I),
        re.compile(r"Famitsu[^.,;\n]{0,40}?(?<![\d.])(\d{2}\s*/\s*40)(?![\d.])", re.I),
    ]),
    ("Electronic Gaming Monthly", [
        re.compile(r"(?<![\d.])(\d{1,2}(?:\.\d{1,2})?\s*/\s*10|\d{2,3}\s*%)(?![\d.%])\s+(?:from|by)\s+(?:Electronic Gaming Monthly|EGM)\b", re.I),
        re.compile(r"(?:Electronic Gaming Monthly|EGM)[^.,;\n]{0,40}?(?<![\d.])(\d{1,2}(?:\.\d{1,2})?\s*/\s*10|\d{2,3}\s*%)(?![\d.%])", re.I),
    ]),
    ("IGN", [
        re.compile(r"(?<![\d.])(\d{1,2}(?:\.\d)?\s*/\s*10)(?![\d.])\s+(?:from|by)\s+IGN\b", re.I),
        re.compile(r"\bIGN\b[^.,;\n]{0,40}?(?<![\d.])(\d{1,2}(?:\.\d)?\s*/\s*10)(?![\d.])", re.I),
    ]),
    ("GameSpot", [
        re.compile(r"(?<![\d.])(\d{1,2}(?:\.\d)?\s*/\s*10)(?![\d.])\s+(?:from|by)\s+GameSpot\b", re.I),
        re.compile(r"GameSpot[^.,;\n]{0,40}?(?<![\d.])(\d{1,2}(?:\.\d)?\s*/\s*10)(?![\d.])", re.I),
    ]),
    ("Nintendo Power", [
        re.compile(r"(?<![\d.])(\d(?:\.\d)?\s*/\s*5|\d{1,2}(?:\.\d)?\s*/\s*10|\d{2,3}\s*%)(?![\d.%])\s+(?:from|by)\s+Nintendo Power\b", re.I),
        re.compile(r"Nintendo Power[^.,;\n]{0,40}?(?<![\d.])(\d(?:\.\d)?\s*/\s*5|\d{1,2}(?:\.\d)?\s*/\s*10|\d{2,3}\s*%)(?![\d.%])", re.I),
    ]),
    ("Mean Machines", [
        re.compile(r"(?<![\d.])(\d{2,3}\s*%)(?![\d.%])\s+(?:from|by)\s+Mean Machines(?:\s+Sega)?\b", re.I),
        re.compile(r"Mean Machines(?:\s+Sega)?[^.,;\n]{0,40}?(?<![\d.])(\d{2,3}\s*%)(?![\d.%])", re.I),
    ]),
    ("Edge", [
        re.compile(r"(?<![\d.])(\d{1,2}\s*/\s*10)(?![\d.])\s+(?:from|by)\s+Edge\b", re.I),
        re.compile(r"\bEdge\b[^.,;\n]{0,35}?(?<![\d.])(\d{1,2}\s*/\s*10)(?![\d.])", re.I),
    ]),
    ("Eurogamer", [
        re.compile(r"(?<![\d.])(\d{1,2}\s*/\s*10)(?![\d.])\s+(?:from|by)\s+Eurogamer\b", re.I),
        re.compile(r"Eurogamer[^.,;\n]{0,40}?(?<![\d.])(\d{1,2}\s*/\s*10)(?![\d.])", re.I),
    ]),
    ("GamePro", [
        re.compile(r"(?<![\d.])(\d(?:\.\d)?\s*/\s*5)(?![\d.])\s+(?:from|by)\s+GamePro\b", re.I),
        re.compile(r"GamePro[^.,;\n]{0,40}?(?<![\d.])(\d(?:\.\d)?\s*/\s*5)(?![\d.])", re.I),
    ]),
    ("Computer and Video Games", [
        re.compile(r"(?<![\d.])(\d{2,3}\s*%|\d{1,2}\s*/\s*10)(?![\d.%])\s+(?:from|by)\s+(?:Computer and Video Games|CVG)\b", re.I),
        re.compile(r"(?:Computer and Video Games|CVG)[^.,;\n]{0,40}?(?<![\d.])(\d{2,3}\s*%|\d{1,2}\s*/\s*10)(?![\d.%])", re.I),
    ]),
]

ROMAN_SUBS = [
    (re.compile(r"\bII\b"), "2"),
    (re.compile(r"\bIII\b"), "3"),
    (re.compile(r"\bIV\b"), "4"),
    (re.compile(r"\b2\b"), "II"),
    (re.compile(r"\b3\b"), "III"),
]

# Known orphan curated dossier keys -> canonical catalog IDs
CURATED_ID_REMAP = {
    "SMS_wonder_boy_in_monster_land": "sms_wonder_boy",
    "sega_shinobi_iii": "sega_shinobi_iii_return_of_the_ninja_master",
}


def atomic_write_json(path: Path, data) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(json.dumps(data, indent=2, ensure_ascii=False), encoding="utf-8")
    os.replace(tmp, path)


def atomic_write_tsv(path: Path, fieldnames: list[str], rows: list[dict]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    with open(tmp, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames, delimiter="\t", extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)
    os.replace(tmp, path)


def http_get_json(url: str, retries: int = 4, timeout: float = 20.0) -> dict:
    for attempt in range(retries):
        req = urllib.request.Request(url, headers={"User-Agent": UA})
        try:
            with urllib.request.urlopen(req, timeout=timeout) as r:
                return json.loads(r.read().decode("utf-8", errors="replace"))
        except urllib.error.HTTPError as e:
            if e.code in (429, 502, 503, 504):
                wait = min(20.0, 1.5 * (2 ** attempt))
                time.sleep(wait)
                continue
            return {}
        except Exception:
            if attempt + 1 < retries:
                time.sleep(0.8 * (attempt + 1))
                continue
            return {}
    return {}


def clean_wiki_text(txt: str) -> str:
    txt = re.sub(r"\[\d+\]", "", txt or "")
    txt = re.sub(r"\s+", " ", txt).strip()
    return txt


def split_complete_sentences(text: str) -> list[str]:
    t = clean_wiki_text(text)
    if not t:
        return []
    sents = []
    start = 0
    n = len(t)
    i = 0
    paren_depth = 0
    while i < n:
        ch = t[i]
        if ch == "(":
            paren_depth += 1
        elif ch == ")" and paren_depth > 0:
            paren_depth -= 1
        elif ch in ".!?" and paren_depth == 0:
            if ch == "." and i > 0 and i + 1 < n and t[i - 1].isdigit() and t[i + 1].isdigit():
                i += 1
                continue
            j = i + 1
            while j < n and t[j] in "\"'”’)]":
                if t[j] == ")" and paren_depth > 0:
                    paren_depth -= 1
                j += 1
            # Only split at end-of-string OR whitespace followed by uppercase/digit/opening quote (avoids S.O.D.A. / U.N. splits)
            k = j
            while k < n and t[k].isspace():
                k += 1
            if j == n or (k > j and k < n and (t[k].isupper() or t[k].isdigit() or t[k] in "\"'“(")):
                cand = t[start:j].strip()
                before_end = t[start:i + 1].strip()
                if ch == "." and BAD_ABBREV.search(before_end):
                    i = j
                    continue
                if ch == "." and re.search(r"(?:\b[A-Za-z]\.){2,}$", before_end) and k < n and not t[k].isupper():
                    i = j
                    continue
                if len(cand) >= 12 and is_complete_sentence(cand):
                    sents.append(cand)
                    start = k
                    i = start
                    continue
        i += 1
    return sents


def trim_to_complete_sentences(text: str, max_chars: int = 900, min_chars: int = 45) -> str:
    sents = split_complete_sentences(text)
    if not sents:
        return ""
    out = []
    total = 0
    for s in sents:
        add = len(s) + (1 if out else 0)
        if out and total + add > max_chars:
            break
        if not out and len(s) > max_chars + 300:
            out.append(s)
            break
        out.append(s)
        total += add
    res = " ".join(out).strip()
    if len(res) < min_chars or not is_complete_sentence(res):
        return ""
    return res


def clean_first_sentence(text: str, max_chars: int = 230) -> str:
    sents = split_complete_sentences(text)
    if not sents:
        return ""
    s = sents[0]
    if len(s) < 28 and len(sents) >= 2:
        comb = f"{s} {sents[1]}"
        if len(comb) <= max_chars + 60:
            s = comb
    if len(s) > max_chars + 90:
        cut = s[:max_chars].rsplit(" ", 1)[0].rstrip(",;:- ")
        if re.search(r"\([^)]*$", cut):
            cut = re.sub(r"\s*\([^)]*$", "", cut).rstrip(",;:- ")
        s = cut + "."
    return s if is_complete_sentence(s) else ""


def parse_wiki_sections_en(extract: str) -> dict[str, str]:
    if not extract or len(extract) < 80:
        return {}
    parts = re.split(r"\n==+\s*([^=\n]+?)\s*==+\n", "\n" + extract)
    lead = parts[0].strip()
    secs: dict[str, str] = {}
    for i in range(1, len(parts), 2):
        h = parts[i].strip().lower()
        body = parts[i + 1].strip() if i + 1 < len(parts) else ""
        if not body or len(body) < 40:
            continue
        if any(k in h for k in ("gameplay", "mechanics", "plot", "story", "synopsis", "premise", "setting", "characters")):
            if "play" not in secs:
                secs["play"] = body
        elif any(k in h for k in ("development", "production", "music", "audio", "soundtrack", "release", "ports", "versions")):
            if "dev" not in secs:
                secs["dev"] = body
        elif any(k in h for k in ("reception", "critical", "sales", "awards", "accolades")):
            if "launch" not in secs:
                secs["launch"] = body
        elif any(k in h for k in ("legacy", "sequel", "remake", "re-release", "impact", "influence", "aftermath")):
            if "legacy" not in secs:
                secs["legacy"] = body

    out: dict[str, str] = {}
    w = trim_to_complete_sentences(lead, max_chars=900, min_chars=45)
    if w:
        out["why_en"] = w
    for k in ("play", "dev", "launch", "legacy"):
        if k in secs:
            t = trim_to_complete_sentences(secs[k], max_chars=900, min_chars=45)
            if t:
                out[f"{k}_en"] = t
    if len(out) == 1 and "why_en" in out:
        paras = [p.strip() for p in re.split(r"\n+", lead) if len(p.strip()) >= 50]
        if len(paras) >= 2:
            p1 = trim_to_complete_sentences(paras[0], max_chars=800, min_chars=40)
            p2 = trim_to_complete_sentences(" ".join(paras[1:3]), max_chars=800, min_chars=40)
            if p1 and p2:
                out["why_en"] = p1
                out["play_en"] = p2
    return out


def parse_wiki_sections_pt(extract: str) -> dict[str, str]:
    if not extract or len(extract) < 80:
        return {}
    parts = re.split(r"\n==+\s*([^=\n]+?)\s*==+\n", "\n" + extract)
    lead = parts[0].strip()
    secs: dict[str, str] = {}
    for i in range(1, len(parts), 2):
        h = parts[i].strip().lower()
        body = parts[i + 1].strip() if i + 1 < len(parts) else ""
        if not body or len(body) < 40:
            continue
        if any(k in h for k in ("jogabilidade", "enredo", "história", "sinopse", "gameplay", "premissa")):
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

    out: dict[str, str] = {}
    w = trim_to_complete_sentences(lead, max_chars=850, min_chars=45)
    if w:
        out["why_pt"] = w
    for k in ("play", "dev", "launch", "legacy"):
        if k in secs:
            t = trim_to_complete_sentences(secs[k], max_chars=850, min_chars=45)
            if t:
                out[f"{k}_pt"] = t
    if len(out) == 1 and "why_pt" in out:
        paras = [p.strip() for p in re.split(r"\n+", lead) if len(p.strip()) >= 50]
        if len(paras) >= 2:
            p1 = trim_to_complete_sentences(paras[0], max_chars=750, min_chars=40)
            p2 = trim_to_complete_sentences(" ".join(paras[1:3]), max_chars=750, min_chars=40)
            if p1 and p2:
                out["why_pt"] = p1
                out["play_pt"] = p2
    return out


# ---- STAGE 1: LIBRETRO DAT PARSING ----
def parse_lr_dat_field(path: Path, field_rx: re.Pattern) -> tuple[dict, dict, dict]:
    """Return (crc_map, exact_comment_map, folded_title_map) for a Libretro .dat file."""
    crc_map: dict[str, tuple[str, str]] = {}
    comment_map: dict[str, tuple[str, str]] = {}
    title_map: dict[str, list[tuple[str, str]]] = {}
    if not path.is_file():
        return crc_map, comment_map, {}
    txt = path.read_text(encoding="utf-8", errors="ignore")
    for blk in txt.split("game (")[1:]:
        fm = field_rx.search(blk)
        if not fm:
            continue
        val = fm.group(1).strip()
        if not val:
            continue
        cm = re.search(r'comment\s+"([^"]+)"', blk)
        if not cm:
            cm = re.search(r'name\s+"([^"]+)"', blk)
        comment = cm.group(1).strip() if cm else ""
        for crcm in re.finditer(r'\bcrc\s+([0-9A-Fa-f]{8})\b', blk):
            crc_map[crcm.group(1).upper()] = (val, comment)
        if comment:
            comment_map[comment.lower()] = (val, comment)
            base = fold(re.sub(r"\s*\([^)]*\)", "", comment))
            if base:
                title_map.setdefault(base, []).append((val, comment))
    return crc_map, comment_map, title_map


def compute_rom_crc32(sd_root: Path, orig_path: str) -> str:
    if not orig_path or not orig_path.startswith("/mnt/sdcard/"):
        return ""
    fp = sd_root / orig_path[len("/mnt/sdcard/"):]
    if not fp.is_file():
        return ""
    try:
        if fp.suffix.lower() == ".zip":
            with zipfile.ZipFile(fp, "r") as zf:
                infos = [i for i in zf.infolist() if not i.is_dir() and not i.filename.startswith("__MACOSX")]
                if infos:
                    infos.sort(key=lambda i: i.file_size, reverse=True)
                    return f"{infos[0].CRC & 0xFFFFFFFF:08X}"
        elif fp.stat().st_size <= 32 * 1024 * 1024:
            data = fp.read_bytes()
            if fp.suffix.lower() == ".nes" and data[:4] == b"NES\x1a":
                return f"{zlib.crc32(data[16:]) & 0xFFFFFFFF:08X}"
            return f"{zlib.crc32(data) & 0xFFFFFFFF:08X}"
    except Exception:
        return ""
    return ""


def build_libretro_indexes() -> dict[str, dict]:
    plats = ["32x", "SMS", "gb", "gba", "gg", "nes", "ngpc", "sega", "snes"]
    fields = {
        "year":  re.compile(r'releaseyear\s+"?(\d{4})"?'),
        "dev":   re.compile(r'developer\s+"([^"]+)"'),
        "pub":   re.compile(r'publisher\s+"([^"]+)"'),
        "genre": re.compile(r'genre\s+"([^"]+)"'),
        "fran":  re.compile(r'franchise\s+"([^"]+)"'),
        "users": re.compile(r'users\s+"?(\d+)"?'),
    }
    out: dict[str, dict] = {}
    for p in plats:
        out[p] = {}
        for fk, rx in fields.items():
            paths = [CACHE_PIPE / f"lr_{p}_{fk}.dat"]
            if p == "gb" and fk == "year":
                paths.append(CACHE_PIPE / "lr_gbc_year.dat")
            crc_m, com_m, tit_m = {}, {}, {}
            for dp in paths:
                c1, n1, t1 = parse_lr_dat_field(dp, rx)
                crc_m.update(c1)
                com_m.update(n1)
                for tk, tv in t1.items():
                    tit_m.setdefault(tk, []).extend(tv)
            out[p][fk] = (crc_m, com_m, tit_m)
    return out


# ---- TITLE VARIANTS & WIKIPEDIA/WIKIDATA HELPERS ----
def clean_catalog_title(t: str) -> str:
    t = re.sub(r"\s*\([^)]*\)\s*", " ", t or "")
    t = re.sub(r"\s*\[[^\]]*\]\s*", " ", t)
    return re.sub(r"\s+", " ", t).strip()


def generate_title_variants(raw_title: str) -> list[str]:
    base = clean_catalog_title(raw_title)
    if not base:
        return []
    variants: list[str] = []
    seen = set()

    def add(v: str):
        v = re.sub(r"\s+", " ", v).strip()
        if v and v not in seen:
            seen.add(v)
            variants.append(v)

    add(base)
    if " - " in base:
        add(base.replace(" - ", ": "))
        add(base.split(" - ", 1)[0].strip())
    # ", The" / "- The" -> "The ..."
    m = re.match(r"^(.+?),\s*(The|A|An)(.*)$", base, re.I)
    if m:
        reordered = f"{m.group(2).title()} {m.group(1).strip()}{m.group(3)}"
        add(reordered)
        if " - " in reordered:
            add(reordered.replace(" - ", ": "))
    m2 = re.match(r"^(.+?)-\s*(The|A|An)\b(.*)$", base, re.I)
    if m2:
        reordered = f"{m2.group(2).title()} {m2.group(1).strip()}{m2.group(3)}"
        add(reordered)
        if " - " in reordered:
            add(reordered.replace(" - ", ": "))
    # Roman <-> Arabic numeral variants
    for rx, rep in ROMAN_SUBS:
        if rx.search(base):
            v = rx.sub(rep, base)
            add(v)
            if " - " in v:
                add(v.replace(" - ", ": "))
    return variants


def batch_resolve_wiki_meta(titles: list[str], lang: str = "en") -> dict[str, dict]:
    """Resolve up to 50 candidate titles -> {req_title: {title, qid, pt_title, fullurl}}."""
    if not titles:
        return {}
    qs = urllib.parse.urlencode({
        "action": "query",
        "format": "json",
        "redirects": "1",
        "prop": "pageprops|langlinks|info",
        "inprop": "url",
        "ppprop": "wikibase_item",
        "lllang": "pt",
        "lllimit": "500",
        "titles": "|".join(titles),
    })
    data = http_get_json(f"https://{lang}.wikipedia.org/w/api.php?{qs}", retries=4, timeout=20.0)
    q = data.get("query") or {}
    if not q:
        return {}
    norm_map = {n["from"]: n["to"] for n in q.get("normalized", [])}
    redir_map = {r["from"]: r["to"] for r in q.get("redirects", [])}
    pages_by_title = {}
    for p in (q.get("pages") or {}).values():
        if "missing" in p or "title" not in p:
            continue
        t = p["title"]
        qid = (p.get("pageprops") or {}).get("wikibase_item", "")
        lls = p.get("langlinks") or []
        pt_t = (lls[0].get("*") or lls[0].get("title") or "") if lls else ""
        url = p.get("fullurl") or f"https://{lang}.wikipedia.org/wiki/{urllib.parse.quote(t.replace(' ', '_'))}"
        pages_by_title[t] = {"title": t, "qid": qid, "pt_title": pt_t, "url": url}
    out = {}
    for req_t in titles:
        cur = norm_map.get(req_t, req_t)
        cur = redir_map.get(cur, cur)
        if cur in pages_by_title:
            out[req_t] = pages_by_title[cur]
    return out


def fetch_full_wiki_article(page_title: str, lang: str = "en") -> dict:
    """Fetch ONE full plain-text article + pageprops + langlinks(pt) + url."""
    params = {
        "action": "query",
        "format": "json",
        "redirects": "1",
        "prop": "extracts|info|pageprops|langlinks" if lang == "en" else "extracts|info",
        "inprop": "url",
        "explaintext": "1",
        "exsectionformat": "wiki",
        "titles": page_title,
    }
    if lang == "en":
        params["ppprop"] = "wikibase_item"
        params["lllang"] = "pt"
        params["lllimit"] = "50"
    qs = urllib.parse.urlencode(params)
    data = http_get_json(f"https://{lang}.wikipedia.org/w/api.php?{qs}", retries=4, timeout=18.0)
    pages = (data.get("query") or {}).get("pages") or {}
    for p in pages.values():
        if "missing" in p or not p.get("extract"):
            continue
        t = p.get("title", page_title)
        url = p.get("fullurl") or f"https://{lang}.wikipedia.org/wiki/{urllib.parse.quote(t.replace(' ', '_'))}"
        res = {"title": t, "extract": p["extract"], "url": url}
        if lang == "en":
            res["qid"] = (p.get("pageprops") or {}).get("wikibase_item", "")
            lls = p.get("langlinks") or []
            res["pt_title"] = (lls[0].get("*") or lls[0].get("title") or "") if lls else ""
        return res
    return {}


def batch_fetch_wikidata_entities(qids: list[str]) -> dict[str, dict]:
    """Fetch up to 50 QIDs from Wikidata: P577 years, P178/P123/P136/P179 QIDs, enwiki/ptwiki sitelinks."""
    if not qids:
        return {}
    qs = urllib.parse.urlencode({
        "action": "wbgetentities",
        "format": "json",
        "ids": "|".join(qids),
        "props": "claims|sitelinks",
    })
    data = http_get_json(f"https://www.wikidata.org/w/api.php?{qs}", retries=4, timeout=20.0)
    ents = data.get("entities") or {}
    out = {}
    for qid, ent in ents.items():
        if "missing" in ent:
            continue
        claims = ent.get("claims") or {}
        # P577: publication date(s)
        years = []
        for c in claims.get("P577") or []:
            ms = c.get("mainsnak") or {}
            dv = (ms.get("datavalue") or {}).get("value") or {}
            tm = dv.get("time", "") if isinstance(dv, dict) else ""
            m = re.match(r"^[+-]?(\d{4})-", tm)
            if m:
                y = int(m.group(1))
                if 1975 <= y <= 2026:
                    years.append(y)
        def claim_qids(prop: str) -> list[str]:
            res = []
            for c in claims.get(prop) or []:
                dv = ((c.get("mainsnak") or {}).get("datavalue") or {}).get("value") or {}
                if isinstance(dv, dict) and dv.get("id"):
                    res.append(dv["id"])
            return res

        sl = ent.get("sitelinks") or {}
        enw = (sl.get("enwiki") or {}).get("title", "")
        ptw = (sl.get("ptwiki") or {}).get("title", "")
        out[qid] = {
            "years": sorted(set(years)),
            "dev_qids": claim_qids("P178"),
            "pub_qids": claim_qids("P123"),
            "genre_qids": claim_qids("P136"),
            "series_qids": claim_qids("P179"),
            "enwiki": enw,
            "ptwiki": ptw,
        }
    return out


def batch_fetch_wikidata_labels(qids: list[str]) -> dict[str, str]:
    if not qids:
        return {}
    qs = urllib.parse.urlencode({
        "action": "wbgetentities",
        "format": "json",
        "ids": "|".join(qids),
        "props": "labels",
        "languages": "en",
    })
    data = http_get_json(f"https://www.wikidata.org/w/api.php?{qs}", retries=4, timeout=20.0)
    out = {}
    for qid, ent in (data.get("entities") or {}).items():
        lbl = ((ent.get("labels") or {}).get("en") or {}).get("value", "")
        if lbl:
            out[qid] = lbl
    return out


OTHER_PLAT_TERMS = (
    "playstation", "ps1", "ps2", "ps3", "ps4", "psp", "vita", "xbox", "gamecube", "wii", "switch",
    "nintendo ds", "3ds", "nintendo 64", "n64", "dreamcast", "saturn", "sega saturn", "sega cd", "mega-cd",
    "amiga", "atari", "atari vcs", "colecovision", "neo geo", "pc engine", "turbografx", "virtual console",
    "3do", "commodore 64", "c64", "zx spectrum", "amstrad", "msx", "dos", "ms-dos", "windows", "pc version",
    "ios", "android", "arcade", "game boy advance", "gba", "game boy color", "game boy", "super nintendo",
    "super nes", "snes", "mega drive", "genesis", "master system", "game gear", "32x", "neo geo pocket",
)


def _opinion_sentence_ok(sent: str, score: str, pub: str, plat: str, year_hint: int, game_title: str = "") -> bool:
    if not sent or len(sent) < 20 or len(sent) > 290:
        return False
    if not (sent[0].isupper() or sent[0] in "\"'“("):
        return False
    if not is_complete_sentence(sent) or sent.count('"') % 2 != 0:
        return False
    if score and not re.search(rf"(?<![\d.]){re.escape(score)}(?![\d%])", sent):
        return False
    sent_low = sent.lower()
    own_kws = PLATFORM_KEYWORDS.get(plat, [])
    # Reject explicit exclusion ("all console versions except the Game Boy Advance version")
    if any(re.search(rf"\bexcept\b[^.;]*\b{re.escape(k)}\b", sent_low) for k in own_kws):
        return False
    # Reject reviews of a different sequel edition (e.g. "La Russa Baseball '95" on 1993 original)
    gt_low = (game_title or "").lower()
    for m_sq in re.finditer(r"\b(?:baseball|soccer|football|sonic|kombat|fighter|mario|zelda|mana|turrican|fantasy)\s+('9\d|ii|iii|iv|[2-4])\b", sent_low):
        if m_sq.group(1) not in gt_low:
            return False
    # Reject reviews dated strictly before the platform's release year (e.g. 1990 SMS review on 1992 Game Gear port)
    if year_hint >= 1975:
        for ym in re.finditer(r"\b(?:in|from|dated)\s+(19[789]\d|20[012]\d)\b", sent_low):
            if int(ym.group(1)) < year_hint - 1:
                return False

    # Check platform attribution in the specific clause containing the score
    clauses = re.split(r"[,;]|\b(?:but|while|whereas|and)\b", sent_low)
    score_l = score.lower()
    matching_clauses = [c for c in clauses if score_l in c]
    clause = matching_clauses[0] if matching_clauses else sent_low
    clause_has_own = any(re.search(rf"\b{re.escape(k)}\b", clause) for k in own_kws)
    clause_has_other = any(re.search(rf"\b{re.escape(op)}\b", clause) for op in OTHER_PLAT_TERMS if op not in own_kws)
    if clause_has_other and not clause_has_own:
        return False
    sent_has_other = any(re.search(rf"\b{re.escape(op)}\b", sent_low) for op in OTHER_PLAT_TERMS if op not in own_kws)
    if sent_has_other and not clause_has_own:
        return False
    return True


def extract_press_reviews_v56(reception_text: str, page_url: str, plat: str, year_hint: int, game_title: str = "") -> list[dict]:
    if not reception_text or len(reception_text) < 40:
        return []
    plat_disp = PLAT_DISPLAY.get(plat, plat)
    sents = split_complete_sentences(reception_text)
    out = []
    seen_pub = set()
    for sent in sents:
        for pub, rxs in PRESS_PATTERNS:
            if pub in seen_pub:
                continue
            matched = False
            for rx in rxs:
                for m in rx.finditer(sent):
                    score = re.sub(r"\s+", "", m.group(1))
                    if not _opinion_sentence_ok(sent, score, pub, plat, year_hint, game_title):
                        continue
                    seen_pub.add(pub)
                    yr_str = f" ({year_hint})" if year_hint >= 1975 else ""
                    pt_sent = f"Nota histórica atribuída por {pub}{yr_str} para a edição de {plat_disp}: {score} (via Wikipedia)."
                    out.append({
                        "kind": 1,
                        "tier": "via_wikipedia",
                        "source": pub,
                        "year": year_hint if year_hint >= 1975 else 0,
                        "score": score,
                        "edition": f"{plat_disp}{yr_str}",
                        "locator": page_url,
                        "text_en": sent,
                        "text_pt": pt_sent,
                    })
                    matched = True
                    break
                if matched:
                    break
            if len(out) >= 3:
                break
        if len(out) >= 3:
            break
    return out


def extract_lead_year(lead_en: str, plat: str) -> tuple[int, str]:
    lo, hi = PLATFORM_COMMERCIAL_LIFE.get(plat, (1975, 2026))
    snip = clean_wiki_text(lead_en)[:350]
    for pat in (
        re.compile(r"\b(?:is|was)\s+(?:a|an)\s+(\d{4})\b", re.I),
        re.compile(r"\breleased\s+(?:in|on)\s+(?:[A-Za-z]+\s+\d{1,2},\s*)?(\d{4})\b", re.I),
        re.compile(r"\bpublished\s+(?:in|on)\s+(?:[A-Za-z]+\s+\d{1,2},\s*)?(\d{4})\b", re.I),
        re.compile(r"\b(\d{4})\s+(?:video|arcade|platform|action|role-playing|fighting|racing|puzzle|sports|shoot)\b", re.I),
    ):
        m = pat.search(snip)
        if m:
            y = int(m.group(1))
            if lo <= y <= hi:
                return y, m.group(0)
    return 0, ""


def write_status_files(status_md: Path | None, state: dict) -> None:
    atomic_write_json(STATUS_JSON_PATH, state)
    if not status_md:
        return
    lines = [
        "# Track 1 Enrichment Live Status (`ENRICHMENT_STATUS.md`)",
        "",
        f"**Updated**: {time.strftime('%Y-%m-%d %H:%M:%S')}",
        f"**Current Stage**: {state.get('stage', '')}",
        f"**Current Batch**: {state.get('batch', '')}",
        "",
        "## Live Metrics (`6,120` canonical games)",
        f"- **Libretro DAT years recovered**: `+{state.get('years_libretro', 0)}`",
        f"- **Wikidata P577 years recovered**: `+{state.get('years_wikidata', 0)}`",
        f"- **Wikipedia lead years recovered**: `+{state.get('years_wikipedia', 0)}`",
        f"- **Total verified dated games**: `{state.get('dated_total', 0)} / 6,120` (undated remaining: `{state.get('undated_remaining', 0)}`)",
        f"- **EN Wikipedia articles resolved/verified**: `{state.get('hits_en', 0)}`",
        f"- **PT-BR Wikipedia articles verified**: `{state.get('hits_pt', 0)}`",
        f"- **Dossiers promoted (Wikipedia CC BY-SA)**: `{state.get('dossiers_wiki_total', 0)}` (+`{state.get('dossiers_promoted', 0)}` new) | Curated preserved: `{state.get('dossiers_curated', 41)}`",
        f"- **Games with verified press scores (`via_wikipedia`)**: `{state.get('opinions_games', 0)}`",
        f"- **URL-only / empty stubs resolved**: `{state.get('stubs_resolved', 0)}`",
        "",
        "## Spotlight Sample Games",
    ]
    for s in state.get("samples", []):
        lines.append(f"- `{s['id']}` ({s['title']}, `{s['platform']}`): {s['detail']}")
    lines.append("")
    lines.append("## Stage Log")
    for lg in state.get("log", [])[-12:]:
        lines.append(f"- {lg}")
    tmp = status_md.with_name(status_md.name + ".tmp")
    tmp.write_text("\n".join(lines) + "\n", encoding="utf-8")
    os.replace(tmp, status_md)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sd", type=str, default=None, help="SD root path")
    ap.add_argument("--status-md", type=str, default=None, help="Optional ENRICHMENT_STATUS.md path")
    ap.add_argument("--resume", action="store_true", default=True, help="Resume from checkpoint if present")
    ap.add_argument("--skip-resolve", action="store_true", help="Skip Stage 2A EN title resolution if already checkpointed")
    args = ap.parse_args()

    t0 = time.time()
    sd_root = detect_sd_root(args.sd)
    status_md = Path(args.status_md) if args.status_md else None

    # Load canonical datasets
    cat_path = DATA / "catalog.tsv"
    with open(cat_path, encoding="utf-8") as f:
        reader = csv.DictReader(f, delimiter="\t")
        fieldnames = list(reader.fieldnames or [])
        rows = list(reader)
    catalog = {r["id"]: r for r in rows}

    harvest = json.loads((DATA / "multi_source_harvest.json").read_text("utf-8")) if (DATA / "multi_source_harvest.json").is_file() else {}
    dossiers = json.loads((DATA / "deep_dossiers.json").read_text("utf-8")) if (DATA / "deep_dossiers.json").is_file() else {}
    year_prov = json.loads((DATA / "year_provenance.json").read_text("utf-8")) if (DATA / "year_provenance.json").is_file() else {}
    opinions = json.loads((DATA / "verified_opinions.json").read_text("utf-8")) if (DATA / "verified_opinions.json").is_file() else {}
    pt_cache = json.loads(PT_CACHE_PATH.read_text("utf-8")) if PT_CACHE_PATH.is_file() else {}

    ckpt = {}
    if args.resume and CHECKPOINT_PATH.is_file():
        try:
            ckpt = json.loads(CHECKPOINT_PATH.read_text("utf-8"))
        except Exception:
            ckpt = {}
    ckpt.setdefault("title_resolved_en", {})   # orig_title -> {title, qid, pt_title, url}
    ckpt.setdefault("en_articles", {})         # wiki_title -> {title, extract, url, qid, pt_title}
    ckpt.setdefault("pt_articles", {})         # pt_title -> {title, extract, url}
    ckpt.setdefault("wikidata", {})            # qid -> {years, dev_qids, pub_qids, genre_qids, series_qids, enwiki, ptwiki}
    ckpt.setdefault("wd_labels", {})           # qid -> label

    # Seed pt_articles from cache/pt_wiki_extracts_v52.json
    for pt_t, ext in pt_cache.items():
        if pt_t not in ckpt["pt_articles"] and isinstance(ext, str) and ext:
            ckpt["pt_articles"][pt_t] = {
                "title": pt_t,
                "extract": ext,
                "url": f"https://pt.wikipedia.org/wiki/{urllib.parse.quote(pt_t.replace(' ', '_'))}",
            }

    state = {
        "stage": "Stage 1: Libretro DAT & Harvest Cleanup",
        "batch": "Initializing",
        "years_libretro": 0,
        "years_wikidata": 0,
        "years_wikipedia": 0,
        "dated_total": len(year_prov),
        "undated_remaining": len(rows) - len(year_prov),
        "hits_en": 0,
        "hits_pt": 0,
        "dossiers_curated": 0,
        "dossiers_wiki_total": 0,
        "dossiers_promoted": 0,
        "opinions_games": len(opinions),
        "stubs_resolved": 0,
        "samples": [],
        "log": [f"Loaded {len(rows)} catalog games, {len(harvest)} harvest, {len(dossiers)} dossiers, {len(year_prov)} verified years."],
    }

    # Preserve curated dossiers verbatim & remap known orphan curated IDs
    curated_dossiers: dict[str, dict] = {}
    existing_wiki_dossiers: dict[str, dict] = {}
    for gid, d in dossiers.items():
        canon_gid = CURATED_ID_REMAP.get(gid, gid)
        if canon_gid not in catalog:
            continue
        if d.get("tier") == "curated":
            curated_dossiers[canon_gid] = d
        else:
            # Normalize wiki_pt_title / pt_wiki_title alias
            nd = dict(d)
            pt_t = (nd.get("pt_wiki_title") or nd.get("wiki_pt_title") or "").strip()
            if pt_t:
                nd["pt_wiki_title"] = pt_t
                nd["wiki_pt_title"] = pt_t
            existing_wiki_dossiers[canon_gid] = nd
    state["dossiers_curated"] = len(curated_dossiers)

    # Ensure canonical 6,120 entries in harvest & normalize pt_wiki_title/wiki_pt_title
    clean_harvest: dict[str, dict] = {}
    for r in rows:
        gid = r["id"]
        hv = dict(harvest.get(gid) or {})
        hv.setdefault("id", gid)
        hv.setdefault("platform", r["platform"])
        hv.setdefault("title", r["title"])
        for k in ("dev", "pub", "year", "genre", "franchise", "players", "wiki_title", "wiki_pt_title", "qid", "extract_en", "extract_pt", "sources"):
            hv.setdefault(k, "")
        pt_t = (hv.get("wiki_pt_title") or hv.get("pt_wiki_title") or "").strip()
        if pt_t:
            hv["wiki_pt_title"] = pt_t
            hv["pt_wiki_title"] = pt_t
        clean_harvest[gid] = hv
    harvest = clean_harvest

    # ---- STAGE 1: LIBRETRO DAT RECOVERY ----
    print("[Stage 1/4] Parsing Libretro DATs & auditing existing harvest...", flush=True)
    lr_idx = build_libretro_indexes()
    lr_meta_filled = 0
    for r in rows:
        gid = r["id"]
        plat = r["platform"]
        hv = harvest[gid]
        p_dats = lr_idx.get(plat)
        if not p_dats:
            continue
        orig_path = r.get("orig_path") or ""
        stem = Path(orig_path).stem.lower() if orig_path else ""
        ftitle = fold(r["title"])
        crc = ""
        if stem and plat in lr_idx:
            # Compute CRC32 only if needed and ROM exists on sd_root
            pass
        crc_computed = False

        def lookup_lr(fk: str) -> tuple[str, str]:
            nonlocal crc, crc_computed
            crc_m, com_m, tit_m = p_dats[fk]
            if stem and stem in com_m:
                return com_m[stem]
            if not crc_computed and orig_path:
                crc = compute_rom_crc32(sd_root, orig_path)
                crc_computed = True
            if crc and crc in crc_m:
                return crc_m[crc]
            if ftitle and ftitle in tit_m:
                vals = tit_m[ftitle]
                if fk == "year":
                    lo, hi = PLATFORM_COMMERCIAL_LIFE.get(plat, (1975, 2026))
                    valid_ys = sorted({(int(v), c) for v, c in vals if v.isdigit() and lo <= int(v) <= hi})
                    if valid_ys:
                        return str(valid_ys[0][0]), valid_ys[0][1]
                else:
                    return vals[0]
            return "", ""

        lo, hi = PLATFORM_COMMERCIAL_LIFE.get(plat, (1975, 2026))
        if gid not in year_prov:
            y_val, y_comm = lookup_lr("year")
            if y_val and y_val.isdigit() and lo <= int(y_val) <= hi:
                r["year"] = y_val
                hv["year"] = y_val
                year_prov[gid] = {
                    "year": int(y_val),
                    "platform": plat,
                    "source_kind": "libretro_dat",
                    "evidence": f"libretro-dat {plat} ({y_comm})",
                }
                state["years_libretro"] += 1

        for cat_col, lr_fk, hv_key in (
            ("dev", "dev", "dev"),
            ("pub", "pub", "pub"),
            ("genre", "genre", "genre"),
            ("players", "users", "players"),
        ):
            if not (r.get(cat_col) or "").strip():
                val, _ = lookup_lr(lr_fk)
                if val:
                    if cat_col == "players" and val.isdigit():
                        n_u = int(val)
                        val = "1" if n_u <= 1 else f"1-{n_u}"
                    r[cat_col] = val
                    hv[hv_key] = val
                    lr_meta_filled += 1
        if not (hv.get("franchise") or "").strip():
            f_val, _ = lookup_lr("fran")
            if f_val:
                hv["franchise"] = f_val

    # ---- STAGE 1B: PURGE DISAMBIGUATION & NON-GAME WIKIPEDIA LINKS ----
    purged_bad_wiki = 0
    retry_titles: set[str] = set()
    for r in rows:
        gid = r["id"]
        plat = r["platform"]
        title = r["title"].strip()
        hv = harvest[gid]
        wt = (hv.get("wiki_title") or "").strip()
        ext_en = (hv.get("extract_en") or "").strip()
        st_en = (r.get("story_en") or "").strip()

        bad_wt = bool(wt) and (
            any(b in wt.lower() for b in ("disambiguation", "desambiguação", "desambiguacao", "list of ", "characters in ", "(film)", "(tv series)", "(book", "(comic", "(doll", "(word game)", "(board game)"))
            or (gid in existing_wiki_dossiers and not title_matches_article(title, wt))
            or ("maze" in fold(title).split() and "maze" not in fold(wt).split())
        )
        bad_ext = bool(ext_en) and not is_video_game_article(ext_en, wt)
        bad_cat = bool(st_en) and has_non_game_lead(st_en, wt)

        if bad_wt or bad_ext or bad_cat:
            purged_bad_wiki += 1
            if wt:
                retry_titles.add(title)
            if title in ckpt["title_resolved_en"]:
                res_wt = ckpt["title_resolved_en"][title].get("title", "")
                if res_wt == wt or any(b in res_wt.lower() for b in ("disambiguation", "desambiguação", "list of ")):
                    ckpt["title_resolved_en"].pop(title, None)
            if bad_wt or bad_ext:
                for k in ("wiki_title", "wiki_pt_title", "pt_wiki_title", "qid", "extract_en", "extract_pt"):
                    hv[k] = ""
                hv["sources"] = "Libretro DB"
                hv["license"] = "Libretro DB"
                existing_wiki_dossiers.pop(gid, None)
                if gid in year_prov and year_prov[gid].get("source_kind") == "wikipedia_infobox":
                    year_prov.pop(gid, None)
                    r["year"] = ""
                    hv["year"] = ""
            if bad_cat or (bad_wt and "wikipedia" in (r.get("sources") or "").lower()):
                r["story_en"] = ""
                r["hook_en"] = ""
                r["story_pt"] = ""
                r["hook_pt"] = ""
                r["sources"] = "Libretro DB"

    # Also drop any existing wiki dossier that fails strict validators
    for gid in list(existing_wiki_dossiers.keys()):
        d = existing_wiki_dossiers[gid]
        wt = d.get("wiki_title") or ""
        en_s = extract_sections(d, "en")
        comb_en = " ".join(en_s.values())
        if not title_matches_article(catalog[gid]["title"], wt) or not is_video_game_article(comb_en, wt) or not text_mentions_platform(catalog[gid]["platform"], comb_en):
            existing_wiki_dossiers.pop(gid, None)

    print(f"  Stage 1B purge: cleaned {purged_bad_wiki} polluted/disambiguation entries ({len(retry_titles)} queued for clean re-resolution)", flush=True)
    state["dated_total"] = len(year_prov)
    state["undated_remaining"] = len(rows) - len(year_prov)
    state["log"].append(
        f"Stage 1 complete: +{state['years_libretro']} Libretro DAT years, +{lr_meta_filled} metadata fields, purged {purged_bad_wiki} disambig/non-game stubs."
    )
    print(f"  Stage 1: +{state['years_libretro']} Libretro DAT years, +{lr_meta_filled} metadata fields", flush=True)
    write_status_files(status_md, state)

    # ---- STAGE 2A: RESOLVE MISSING / PURGED EN WIKIPEDIA TITLES (50/REQ) ----
    state["stage"] = "Stage 2: EN Wikipedia + Wikidata Harvest"
    if args.skip_resolve:
        titles_needing_en = sorted(retry_titles)
    elif ckpt.get("en_resolve_done"):
        titles_needing_en = sorted(retry_titles)
    else:
        titles_needing_en = sorted({
            r["title"].strip()
            for r in rows
            if not (harvest[r["id"]].get("wiki_title") or "").strip()
            and r["title"].strip() not in ckpt["title_resolved_en"]
        } | retry_titles)
    print(f"[Stage 2/4] Resolving EN Wikipedia titles for {len(titles_needing_en)} unlinked/purged unique titles...", flush=True)

    # Map title -> known years & platform qualifiers for smart disambiguation!
    title_years: dict[str, list[str]] = {}
    title_plats: dict[str, list[str]] = {}
    for r in rows:
        t = r["title"].strip()
        if (r.get("year") or "").isdigit():
            title_years.setdefault(t, []).append(r["year"])
        for pq in PLAT_WIKI_QUAL.get(r["platform"], []):
            title_plats.setdefault(t, []).append(pq)

    # Build candidate queries in priority rounds (never accept (disambiguation)!)
    pending = list(titles_needing_en)
    for round_idx, mode in enumerate(("vg", "year_vg", "plat_vg", "colon_vg", "disney_vg", "exact", "the_vg", "the_exact"), 1):
        if not pending:
            break
        cand_to_orig: dict[str, str] = {}
        for orig in pending:
            vs = generate_title_variants(orig)
            if not vs:
                continue
            if mode == "vg":
                cand_to_orig.setdefault(f"{vs[0]} (video game)", orig)
            elif mode == "year_vg":
                for yr in sorted(set(title_years.get(orig, []))):
                    for v in vs[:2]:
                        cand_to_orig.setdefault(f"{v} ({yr} video game)", orig)
            elif mode == "plat_vg":
                for pq in sorted(set(title_plats.get(orig, [])))[:4]:
                    cand_to_orig.setdefault(f"{vs[0]} ({pq} video game)", orig)
                    cand_to_orig.setdefault(f"{vs[0]} ({pq})", orig)
            elif mode == "colon_vg":
                for v in vs[1:]:
                    cand_to_orig.setdefault(f"{v} (video game)", orig)
            elif mode == "disney_vg":
                if not vs[0].lower().startswith("disney"):
                    cand_to_orig.setdefault(f"Disney's {vs[0]} (video game)", orig)
                    cand_to_orig.setdefault(f"Disney's {vs[0]}", orig)
            elif mode == "exact":
                cand_to_orig.setdefault(vs[0], orig)
            elif mode == "the_vg":
                for v in vs:
                    cand_to_orig.setdefault(f"{v} (video game)", orig)
            else:
                for v in vs:
                    cand_to_orig.setdefault(v, orig)

        cands = list(cand_to_orig.keys())
        batches = [cands[i:i + 50] for i in range(0, len(cands), 50)]
        for bi, b in enumerate(batches, 1):
            res = batch_resolve_wiki_meta(b, "en")
            for req_t, info in res.items():
                orig = cand_to_orig[req_t]
                if orig not in ckpt["title_resolved_en"] and title_matches_article(orig, info["title"]):
                    ckpt["title_resolved_en"][orig] = info
            if bi % 10 == 0 or bi == len(batches):
                state["batch"] = f"EN title resolve round {round_idx}/8: batch {bi}/{len(batches)} (resolved={len(ckpt['title_resolved_en'])})"
                print(f"  [resolve r{round_idx}] {bi}/{len(batches)} batches | total resolved={len(ckpt['title_resolved_en'])}", flush=True)
                atomic_write_json(CHECKPOINT_PATH, ckpt)
                write_status_files(status_md, state)
            time.sleep(0.08)
        pending = [t for t in pending if t not in ckpt["title_resolved_en"]]
    if not args.skip_resolve:
        ckpt["en_resolve_done"] = True
        atomic_write_json(CHECKPOINT_PATH, ckpt)

    # Also resolve pageprops/langlinks for existing wiki_titles missing qid or pt_title
    existing_en_need_meta = sorted({
        hv["wiki_title"]
        for hv in harvest.values()
        if hv.get("wiki_title") and (not hv.get("qid") or not hv.get("wiki_pt_title"))
        and hv["wiki_title"] not in ckpt["en_articles"]
    })
    if existing_en_need_meta:
        batches = [existing_en_need_meta[i:i + 50] for i in range(0, len(existing_en_need_meta), 50)]
        for bi, b in enumerate(batches, 1):
            res = batch_resolve_wiki_meta(b, "en")
            for req_t, info in res.items():
                ckpt.setdefault("en_meta", {})[req_t] = info
            if bi % 10 == 0 or bi == len(batches):
                atomic_write_json(CHECKPOINT_PATH, ckpt)
            time.sleep(0.08)

    # ---- STAGE 2B: WIKIDATA wbgetentities (50 QIDs/REQ) ----
    all_qids = set()
    for hv in harvest.values():
        if hv.get("qid"):
            all_qids.add(hv["qid"])
    for info in ckpt["title_resolved_en"].values():
        if info.get("qid"):
            all_qids.add(info["qid"])
    for info in ckpt.get("en_meta", {}).values():
        if info.get("qid"):
            all_qids.add(info["qid"])

    todo_qids = sorted(q for q in all_qids if q not in ckpt["wikidata"])
    print(f"[Stage 2/4] Fetching Wikidata entities for {len(todo_qids)} QIDs (total QIDs={len(all_qids)})...", flush=True)
    for bi in range(0, len(todo_qids), 50):
        batch = todo_qids[bi:bi + 50]
        res = batch_fetch_wikidata_entities(batch)
        ckpt["wikidata"].update(res)
        if (bi // 50 + 1) % 10 == 0 or bi + 50 >= len(todo_qids):
            done_q = min(bi + 50, len(todo_qids))
            state["batch"] = f"Wikidata entities: {done_q}/{len(todo_qids)}"
            print(f"  [wikidata] {done_q}/{len(todo_qids)} QIDs fetched", flush=True)
            atomic_write_json(CHECKPOINT_PATH, ckpt)
            write_status_files(status_md, state)
        time.sleep(0.10)

    # Fetch English labels for Wikidata dev/pub/genre/series QIDs
    label_qids = set()
    for wd in ckpt["wikidata"].values():
        for k in ("dev_qids", "pub_qids", "genre_qids", "series_qids"):
            for q in wd.get(k) or []:
                if q not in ckpt["wd_labels"]:
                    label_qids.add(q)
    todo_lbls = sorted(label_qids)
    if todo_lbls:
        print(f"  Fetching Wikidata EN labels for {len(todo_lbls)} dev/pub/genre/series QIDs...", flush=True)
        for bi in range(0, len(todo_lbls), 50):
            batch = todo_lbls[bi:bi + 50]
            ckpt["wd_labels"].update(batch_fetch_wikidata_labels(batch))
            if (bi // 50 + 1) % 10 == 0 or bi + 50 >= len(todo_lbls):
                atomic_write_json(CHECKPOINT_PATH, ckpt)
            time.sleep(0.08)

    # ---- STAGE 2C: FETCH FULL MULTI-SECTION EN WIKIPEDIA ARTICLES ----
    # Needed for: (1) all newly resolved titles, AND (2) existing wiki_title games not yet in curated dossiers
    needed_en_pages = set()
    for r in rows:
        gid = r["id"]
        hv = harvest[gid]
        wt = (hv.get("wiki_title") or "").strip()
        if not wt:
            info = ckpt["title_resolved_en"].get(r["title"].strip())
            if info:
                wt = info["title"]
        if not wt:
            continue
        # Fetch full article if missing from checkpoint AND (missing extract_en OR missing dossier OR missing opinions)
        if wt not in ckpt["en_articles"]:
            if not hv.get("extract_en") or gid not in curated_dossiers or gid not in opinions:
                needed_en_pages.add(wt)

    todo_en = sorted(needed_en_pages)
    print(f"[Stage 2/4] Fetching {len(todo_en)} full multi-section EN Wikipedia articles (checkpointed every 50)...", flush=True)
    if todo_en:
        done = 0
        hits_en_new = 0
        def _en_worker(pt: str):
            time.sleep(0.12)
            return fetch_full_wiki_article(pt, "en")

        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:
            futs = {ex.submit(_en_worker, pt): pt for pt in todo_en}
            for fut in concurrent.futures.as_completed(futs):
                req_pt = futs[fut]
                art = fut.result()
                ckpt["en_articles"][req_pt] = art if art else {"missing": True}
                if art and art.get("extract"):
                    hits_en_new += 1
                done += 1
                if done % 50 == 0 or done == len(todo_en):
                    state["hits_en"] = sum(1 for v in ckpt["en_articles"].values() if v.get("extract"))
                    state["batch"] = f"EN full articles: {done}/{len(todo_en)}"
                    print(f"  [{done}/{len(todo_en)}] hits_en={state['hits_en']} (+{hits_en_new} new)", flush=True)
                    atomic_write_json(CHECKPOINT_PATH, ckpt)
                    write_status_files(status_md, state)

    state["hits_en"] = sum(1 for v in ckpt["en_articles"].values() if v.get("extract"))
    state["log"].append(f"Stage 2 complete: {state['hits_en']} full EN Wikipedia articles cached, {len(ckpt['wikidata'])} Wikidata entities fetched.")
    write_status_files(status_md, state)

    # ---- STAGE 3: PT-BR WIKIPEDIA HARVEST ----
    state["stage"] = "Stage 3: PT-BR Wikipedia Harvest"
    pt_titles_needed = set()
    for r in rows:
        gid = r["id"]
        hv = harvest[gid]
        if hv.get("wiki_pt_title"):
            pt_titles_needed.add(hv["wiki_pt_title"])
        wt = hv.get("wiki_title") or (ckpt["title_resolved_en"].get(r["title"].strip()) or {}).get("title", "")
        if wt:
            art = ckpt["en_articles"].get(wt) or {}
            if art.get("pt_title"):
                pt_titles_needed.add(art["pt_title"])
            em = ckpt.get("en_meta", {}).get(wt) or {}
            if em.get("pt_title"):
                pt_titles_needed.add(em["pt_title"])
        info = ckpt["title_resolved_en"].get(r["title"].strip()) or {}
        if info.get("pt_title"):
            pt_titles_needed.add(info["pt_title"])
        qid = hv.get("qid") or info.get("qid") or (ckpt["en_articles"].get(wt) or {}).get("qid", "")
        if qid and qid in ckpt["wikidata"]:
            ptw = ckpt["wikidata"][qid].get("ptwiki")
            if ptw:
                pt_titles_needed.add(ptw)

    todo_pt = sorted(t for t in pt_titles_needed if t and t not in ckpt["pt_articles"])
    print(f"[Stage 3/4] PT-BR Wikipedia: {len(pt_titles_needed)} total PT titles ({len(todo_pt)} to fetch, {len(pt_titles_needed)-len(todo_pt)} cached)...", flush=True)
    if todo_pt:
        done = 0
        def _pt_worker(pt_t: str):
            time.sleep(0.12)
            return fetch_full_wiki_article(pt_t, "pt")

        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:
            futs = {ex.submit(_pt_worker, t): t for t in todo_pt}
            for fut in concurrent.futures.as_completed(futs):
                req_t = futs[fut]
                art = fut.result()
                ckpt["pt_articles"][req_t] = art if art else {"missing": True}
                if art and art.get("extract"):
                    pt_cache[req_t] = art["extract"]
                done += 1
                if done % 50 == 0 or done == len(todo_pt):
                    state["hits_pt"] = sum(1 for v in ckpt["pt_articles"].values() if v.get("extract"))
                    state["batch"] = f"PT-BR full articles: {done}/{len(todo_pt)}"
                    print(f"  [PT {done}/{len(todo_pt)}] hits_pt={state['hits_pt']}", flush=True)
                    atomic_write_json(CHECKPOINT_PATH, ckpt)
                    atomic_write_json(PT_CACHE_PATH, pt_cache)
                    write_status_files(status_md, state)

    state["hits_pt"] = sum(1 for v in ckpt["pt_articles"].values() if v.get("extract"))
    state["log"].append(f"Stage 3 complete: {state['hits_pt']} PT-BR Wikipedia articles cached.")
    write_status_files(status_md, state)

    # ---- STAGE 4: STRICT VALIDATION, MERGE, DOSSIERS & OPINIONS ----
    state["stage"] = "Stage 4: Validation, Dossier/Opinion Promotion & Atomic Save"
    state["batch"] = "Merging & validating 6,120 games"
    print("[Stage 4/4] Validating, merging metadata, promoting dossiers & press scores...", flush=True)

    # Purge & re-validate existing opinions so zero score-boundary or cross-platform leaks survive
    clean_opinions: dict[str, list[dict]] = {}
    for gid_op, op_list in opinions.items():
        g_op = catalog.get(gid_op)
        if not g_op or not isinstance(op_list, list):
            continue
        kept_ops = []
        for op in op_list:
            if op.get("tier") == "verified":
                kept_ops.append(op)
                continue
            en_t = str(op.get("text_en") or "").strip()
            pt_t = str(op.get("text_pt") or "").strip()
            sc = str(op.get("score") or "").strip()
            pub = str(op.get("source") or "").strip()
            yr_op = int(op.get("year") or 0)
            ed = str(op.get("edition") or "").strip()
            if not text_mentions_platform(g_op["platform"], ed):
                continue
            if not _opinion_sentence_ok(en_t, sc, pub, g_op["platform"], yr_op, g_op["title"]):
                continue
            if not is_complete_sentence(pt_t) or not looks_like_portuguese(pt_t, en_t):
                continue
            kept_ops.append(op)
        if kept_ops:
            clean_opinions[gid_op] = kept_ops
    opinions = clean_opinions

    final_dossiers: dict[str, dict] = {}
    # Start with existing valid Wikipedia dossiers (will be upgraded if full article is richer)
    for gid, d in existing_wiki_dossiers.items():
        final_dossiers[gid] = d

    promoted_new = 0
    stubs_resolved = 0
    samples_map: dict[str, dict] = {}

    for idx, r in enumerate(rows, 1):
        gid = r["id"]
        plat = r["platform"]
        title = r["title"].strip()
        hv = harvest[gid]
        lo, hi = PLATFORM_COMMERCIAL_LIFE.get(plat, (1975, 2026))

        had_stub = (not (hv.get("extract_en") or "").strip()) or (not (r.get("story_en") or "").strip())

        # Determine candidate EN Wikipedia article
        wt = (hv.get("wiki_title") or "").strip()
        if not wt:
            info = ckpt["title_resolved_en"].get(title)
            if info:
                wt = info["title"]
        art_en = ckpt["en_articles"].get(wt) or {} if wt else {}
        if art_en.get("missing"):
            art_en = {}
        ext_en_raw = art_en.get("extract") or ""
        url_en = art_en.get("url") or (f"https://en.wikipedia.org/wiki/{urllib.parse.quote(wt.replace(' ', '_'))}" if wt else "")

        # Validate EN article for THIS game's platform & title
        en_valid = False
        sec_en: dict[str, str] = {}
        if wt and ext_en_raw and not NOISY_RE.search(ext_en_raw[:400]):
            if is_video_game_article(ext_en_raw, wt) and title_matches_article(title, wt) and text_mentions_platform(plat, ext_en_raw):
                en_valid = True
                sec_en = parse_wiki_sections_en(ext_en_raw)
                # Ensure trimmed sections still mention platform (or lead/body does)
                if sec_en and not text_mentions_platform(plat, " ".join(sec_en.values())):
                    # Keep lead if full article mentioned platform, or check if platform appears in raw lead
                    pass

        # Fallback validation for pre-existing extract_en when full article wasn't fetched/missing
        if not en_valid and hv.get("extract_en") and wt:
            pre_ext = hv["extract_en"]
            if is_video_game_article(pre_ext, wt) and title_matches_article(title, wt) and text_mentions_platform(plat, pre_ext):
                en_valid = True

        qid = (hv.get("qid") or "").strip()
        if en_valid and not qid:
            qid = art_en.get("qid") or (ckpt["title_resolved_en"].get(title) or {}).get("qid") or (ckpt.get("en_meta", {}).get(wt) or {}).get("qid", "")
        if qid:
            hv["qid"] = qid

        # Wikidata enrichment (only when qid is tied to a valid article or already in harvest!)
        wd = ckpt["wikidata"].get(qid) if qid else None
        if wd:
            # Recover year from Wikidata P577 if still undated
            if gid not in year_prov and wd.get("years"):
                valid_wd_years = [y for y in wd["years"] if lo <= y <= hi]
                if valid_wd_years:
                    y_use = valid_wd_years[0]
                    r["year"] = str(y_use)
                    hv["year"] = str(y_use)
                    year_prov[gid] = {
                        "year": y_use,
                        "platform": plat,
                        "source_kind": "wikidata_p577",
                        "evidence": f"Wikidata {qid} P577 ({y_use})",
                    }
                    state["years_wikidata"] += 1
            # Fill dev/pub/genre/franchise from Wikidata if missing
            for cat_col, wd_k, hv_k in (
                ("dev", "dev_qids", "dev"),
                ("pub", "pub_qids", "pub"),
                ("genre", "genre_qids", "genre"),
            ):
                if not (r.get(cat_col) or "").strip():
                    lbls = [ckpt["wd_labels"].get(q, "") for q in (wd.get(wd_k) or [])]
                    lbls = [x for x in lbls if x]
                    if lbls:
                        val = lbls[0] if cat_col != "genre" else ", ".join(lbls[:2])
                        r[cat_col] = val
                        hv[hv_k] = val
            if not (hv.get("franchise") or "").strip():
                slbls = [ckpt["wd_labels"].get(q, "") for q in (wd.get("series_qids") or [])]
                slbls = [x for x in slbls if x]
                if slbls:
                    hv["franchise"] = slbls[0]

        # Determine PT-BR Wikipedia title & validate extract
        pt_t = (hv.get("wiki_pt_title") or "").strip()
        if not pt_t and en_valid:
            pt_t = (
                art_en.get("pt_title")
                or (ckpt["title_resolved_en"].get(title) or {}).get("pt_title")
                or (ckpt.get("en_meta", {}).get(wt) or {}).get("pt_title")
                or (wd.get("ptwiki") if wd else "")
                or ""
            ).strip()
        elif not pt_t and wd and wd.get("ptwiki"):
            pt_t = wd["ptwiki"].strip()

        art_pt = ckpt["pt_articles"].get(pt_t) or {} if pt_t else {}
        if art_pt.get("missing"):
            art_pt = {}
        ext_pt_raw = art_pt.get("extract") or ""
        url_pt = art_pt.get("url") or (f"https://pt.wikipedia.org/wiki/{urllib.parse.quote(pt_t.replace(' ', '_'))}" if pt_t else "")

        sec_pt: dict[str, str] = {}
        pt_valid = False
        if pt_t and ext_pt_raw and not NOISY_RE.search(ext_pt_raw[:400]):
            sec_pt = parse_wiki_sections_pt(ext_pt_raw)
            comb_pt = " ".join(sec_pt.values())
            comb_en = " ".join(sec_en.values()) if sec_en else (hv.get("extract_en") or r.get("story_en") or "")
            if sec_pt and looks_like_portuguese(comb_pt, comb_en):
                if is_video_game_article(ext_pt_raw, pt_t) or en_valid:
                    pt_valid = True

        # Update harvest + catalog EN fields if validated
        if en_valid:
            hv["wiki_title"] = wt
            lead_clean = sec_en.get("why_en") or trim_to_complete_sentences(hv.get("extract_en") or ext_en_raw, max_chars=900, min_chars=45)
            if lead_clean:
                hv["extract_en"] = lead_clean
                if not (r.get("story_en") or "").strip() or len(r["story_en"].strip()) < 45 or not is_complete_sentence(r["story_en"]) or has_non_game_lead(r["story_en"], wt):
                    r["story_en"] = lead_clean
                if not (r.get("hook_en") or "").strip() or len(r["hook_en"].strip()) < 25 or not is_complete_sentence(r["hook_en"]):
                    hk = clean_first_sentence(lead_clean)
                    if hk:
                        r["hook_en"] = hk
            # Wikipedia lead year recovery if still undated
            if gid not in year_prov and lead_clean:
                wy, wev = extract_lead_year(lead_clean, plat)
                if wy:
                    r["year"] = str(wy)
                    hv["year"] = str(wy)
                    year_prov[gid] = {
                        "year": wy,
                        "platform": plat,
                        "source_kind": "wikipedia_infobox",
                        "evidence": f"Wikipedia ({wt}): {wev}",
                    }
                    state["years_wikipedia"] += 1
        else:
            # Ensure no polluted or truncated extract_en / non-game wiki_title remains in harvest
            if hv.get("extract_en"):
                if not is_video_game_article(hv["extract_en"], wt):
                    hv["extract_en"] = ""
                elif not is_complete_sentence(hv["extract_en"]):
                    hv["extract_en"] = trim_to_complete_sentences(hv["extract_en"], max_chars=900, min_chars=30)
            if hv.get("wiki_title") and any(b in hv["wiki_title"].lower() for b in ("disambiguation", "desambiguação", "list of ")):
                hv["wiki_title"] = ""

        # Sanitize any pre-existing truncated story_en / hook_en in catalog.tsv
        cur_se = (r.get("story_en") or "").strip()
        if cur_se and not is_complete_sentence(cur_se):
            r["story_en"] = trim_to_complete_sentences(cur_se, max_chars=1200, min_chars=25)
        cur_he = (r.get("hook_en") or "").strip()
        if cur_he and not is_complete_sentence(cur_he):
            r["hook_en"] = clean_first_sentence(r.get("story_en") or cur_he)

        # Update harvest + catalog PT fields if validated (STRICT anti-fabrication: NEVER copy EN!)
        if pt_valid:
            hv["wiki_pt_title"] = pt_t
            hv["pt_wiki_title"] = pt_t
            lead_pt = sec_pt.get("why_pt") or ""
            if lead_pt and looks_like_portuguese(lead_pt, hv.get("extract_en") or ""):
                hv["extract_pt"] = lead_pt
                if not (r.get("story_pt") or "").strip() or len(r["story_pt"].strip()) < 45 or not is_complete_sentence(r["story_pt"]):
                    r["story_pt"] = lead_pt
                if not (r.get("hook_pt") or "").strip() or len(r["hook_pt"].strip()) < 25 or not is_complete_sentence(r["hook_pt"]) or not looks_like_portuguese(r["hook_pt"], r.get("hook_en") or ""):
                    hk_pt = clean_first_sentence(lead_pt)
                    if hk_pt and looks_like_portuguese(hk_pt, r.get("hook_en") or ""):
                        r["hook_pt"] = hk_pt
        else:
            if hv.get("extract_pt") and (not is_complete_sentence(hv["extract_pt"]) or not looks_like_portuguese(hv["extract_pt"], hv.get("extract_en") or "")):
                hv["extract_pt"] = trim_to_complete_sentences(hv["extract_pt"], max_chars=900, min_chars=30)
                if hv["extract_pt"] and not looks_like_portuguese(hv["extract_pt"], hv.get("extract_en") or ""):
                    hv["extract_pt"] = ""

        # Sanitize ALL pre-existing catalog.tsv PT fields (e.g. truncated lit., EN-copied hook_pt, truncated story_pt)
        cur_sp = (r.get("story_pt") or "").strip()
        if cur_sp:
            if not is_complete_sentence(cur_sp):
                cur_sp = trim_to_complete_sentences(cur_sp, max_chars=1200, min_chars=25)
            if cur_sp and not looks_like_portuguese(cur_sp, r.get("story_en") or ""):
                cur_sp = ""
            r["story_pt"] = cur_sp
        cur_hp = (r.get("hook_pt") or "").strip()
        if cur_hp:
            if not is_complete_sentence(cur_hp) or not looks_like_portuguese(cur_hp, r.get("hook_en") or ""):
                re_hp = clean_first_sentence(r.get("story_pt") or "")
                r["hook_pt"] = re_hp if (re_hp and looks_like_portuguese(re_hp, r.get("hook_en") or "")) else ""

        # Traceable sources & license
        src_parts = ["Libretro DB"]
        if en_valid and url_en:
            src_parts.append(f"Wikipedia EN ({url_en})")
        if pt_valid and url_pt:
            src_parts.append(f"Wikipedia PT ({url_pt})")
        if qid:
            src_parts.append(f"Wikidata ({qid})")
        if en_valid or pt_valid:
            hv["sources"] = " · ".join(src_parts)
            hv["license"] = "Wikipedia (CC BY-SA)" + (" · Wikidata (CC0)" if qid else "") + " · Libretro DB"
            if gid not in curated_dossiers:
                r["sources"] = hv["sources"]
        else:
            if qid:
                hv["sources"] = "Libretro DB · Wikidata ({qid})".format(qid=qid)
                hv["license"] = "Wikidata (CC0) · Libretro DB"
            else:
                hv["sources"] = hv.get("sources") or "Libretro DB"
                hv["license"] = hv.get("license") or "Libretro DB"
            # Eliminate URL-only stubs in catalog.tsv when no verifiable text exists
            if not (r.get("story_en") or "").strip() and not (r.get("story_pt") or "").strip():
                if "wikipedia" in (r.get("sources") or "").lower() or "http" in (r.get("sources") or "").lower():
                    r["sources"] = "Libretro DB"

        if had_stub and ((hv.get("extract_en") or "").strip() or (r.get("story_en") or "").strip()):
            stubs_resolved += 1

        # Promote to Deep Dossier if >= 2 clean complete-sentence EN sections (never overwrite curated!)
        if gid not in curated_dossiers and en_valid and len(sec_en) >= 2:
            comb_sec_en = " ".join(sec_en.values())
            if text_mentions_platform(plat, comb_sec_en) and is_video_game_article(comb_sec_en, wt) and title_matches_article(title, wt):
                # Validate each PT section individually (drops English-only soundtrack tracklists!)
                clean_sec_pt = {}
                if pt_valid and sec_pt:
                    for psk, psv in sec_pt.items():
                        en_corr = sec_en.get(psk.replace("_pt", "_en"), comb_sec_en)
                        if is_complete_sentence(psv) and looks_like_portuguese(psv, en_corr):
                            clean_sec_pt[psk] = psv
                dos_src = f"Wikipedia (CC BY-SA): {url_en}" + (f" · {url_pt}" if clean_sec_pt and url_pt else "")
                entry = {
                    "tier": "wikipedia",
                    "license": "Wikipedia (CC BY-SA)",
                    "wiki_title": wt,
                    "sources": dos_src,
                }
                entry.update(sec_en)
                if clean_sec_pt:
                    entry["pt_origin"] = "pt.wikipedia"
                    entry["pt_wiki_title"] = pt_t
                    entry["wiki_pt_title"] = pt_t
                    entry.update(clean_sec_pt)
                else:
                    entry["pt_origin"] = ""
                if gid not in final_dossiers:
                    promoted_new += 1
                final_dossiers[gid] = entry

        # Extract verified press scores from Reception section cleanly (overwrite polluted via_wikipedia!)
        if en_valid and sec_en.get("launch_en"):
            yr_use = int(r["year"]) if (r.get("year") or "").isdigit() else 0
            revs = extract_press_reviews_v56(sec_en["launch_en"], url_en, plat, yr_use, title)
            if revs:
                opinions[gid] = revs

        if gid in ("32x_doom", "SMS_aladdin", "snes_chrono_trigger", "gb_tetris", "nes_super_mario_bros_3"):
            samples_map[gid] = {
                "id": gid,
                "title": r["title"],
                "platform": plat,
                "detail": (
                    f"year={r.get('year') or 'undated'}, dev={r.get('dev') or '-'}, "
                    f"wiki_en={wt or '-'}, wiki_pt={pt_t if pt_valid else '-'}, "
                    f"dossier={'curated' if gid in curated_dossiers else ('wiki' if gid in final_dossiers else 'no')}"
                ),
            }

    # Final per-section PT & EN completeness sweep across all Wikipedia dossiers
    for gid in list(final_dossiers.keys()):
        d = final_dossiers[gid]
        if d.get("tier") == "curated":
            continue
        g = catalog[gid]
        wt = d.get("wiki_title") or ""
        en_s = extract_sections(d, "en")
        comb_en = " ".join(en_s.values())
        if (
            len(en_s) < 2
            or any(not is_complete_sentence(v) for v in en_s.values())
            or not title_matches_article(g["title"], wt)
            or not is_video_game_article(comb_en, wt)
            or not text_mentions_platform(g["platform"], comb_en)
        ):
            final_dossiers.pop(gid, None)
            continue
        for sk in ("why", "play", "dev", "launch", "legacy"):
            pv = (d.get(f"{sk}_pt") or "").strip()
            if pv:
                ev = (d.get(f"{sk}_en") or comb_en).strip()
                if not is_complete_sentence(pv):
                    pv = trim_to_complete_sentences(pv, max_chars=850, min_chars=45)
                if not pv or not looks_like_portuguese(pv, ev):
                    d.pop(f"{sk}_pt", None)
                else:
                    d[f"{sk}_pt"] = pv
        if not extract_sections(d, "pt"):
            d["pt_origin"] = ""
            d.pop("pt_wiki_title", None)
            d.pop("wiki_pt_title", None)

    # Overlay all 41 curated dossiers last so they are 100% preserved verbatim
    for gid, d in curated_dossiers.items():
        final_dossiers[gid] = d

    # Atomic writes!
    atomic_write_tsv(cat_path, fieldnames, rows)
    atomic_write_json(DATA / "multi_source_harvest.json", harvest)
    atomic_write_json(DATA / "deep_dossiers.json", final_dossiers)
    atomic_write_json(DATA / "year_provenance.json", year_prov)
    atomic_write_json(DATA / "verified_opinions.json", opinions)
    atomic_write_json(CHECKPOINT_PATH, ckpt)

    wiki_total = sum(1 for d in final_dossiers.values() if d.get("tier") != "curated")
    state.update({
        "stage": "Stage 4 Complete — Harvest & Dossiers Saved",
        "batch": f"Done in {time.time() - t0:.1f}s",
        "dated_total": len(year_prov),
        "undated_remaining": len(rows) - len(year_prov),
        "dossiers_curated": len(curated_dossiers),
        "dossiers_wiki_total": wiki_total,
        "dossiers_promoted": promoted_new,
        "opinions_games": len(opinions),
        "stubs_resolved": stubs_resolved,
        "samples": list(samples_map.values()),
    })
    state["log"].append(
        f"Stage 4 complete in {time.time() - t0:.1f}s: dated={len(year_prov)}/6120, "
        f"dossiers={len(final_dossiers)} ({len(curated_dossiers)} curated + {wiki_total} wiki, +{promoted_new} new), "
        f"opinions={len(opinions)} games, stubs_resolved={stubs_resolved}."
    )
    write_status_files(status_md, state)

    print("\n=== ENRICHMENT v5.6 SUMMARY ===", flush=True)
    print(json.dumps({
        "elapsed_s": round(time.time() - t0, 1),
        "catalog_games": len(rows),
        "dated_games": len(year_prov),
        "undated_games": len(rows) - len(year_prov),
        "years_libretro": state["years_libretro"],
        "years_wikidata": state["years_wikidata"],
        "years_wikipedia": state["years_wikipedia"],
        "dossiers_total": len(final_dossiers),
        "dossiers_curated": len(curated_dossiers),
        "dossiers_wikipedia": wiki_total,
        "dossiers_promoted_new": promoted_new,
        "opinions_games": len(opinions),
        "stubs_resolved": stubs_resolved,
    }, indent=2), flush=True)


if __name__ == "__main__":
    main()
