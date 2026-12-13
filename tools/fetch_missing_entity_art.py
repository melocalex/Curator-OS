#!/usr/bin/env python3
"""
tools/fetch_missing_entity_art.py — Targeted Wikimedia Commons & Wikipedia logo/portrait
fetcher for Top 48 Curator OS v6 Studios & Creators missing art.

Uses official Wikipedia REST/MediaWiki `pageimages` + Wikimedia Commons `imageinfo`
(`iiurlwidth=240` so SVG logos are cleanly rasterized to PNG by Wikimedia itself!)
and updates `cache/dossier_pipeline_prod/entities_studios.json` and `entities_creators.json`
with full attribution (commons_file, license, artist, url, thumb_url).
"""
from __future__ import annotations

import json
import re
import time
import urllib.parse
import urllib.request
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parent.parent
PROD_DIR = REPO / "cache" / "dossier_pipeline_prod"
HEADERS = {"User-Agent": "CuratorOS-EntityArt/1.0 (https://github.com/melocalex/Curator-OS)"}

# Exact Wikipedia (lang, page_title) hints for entities whose generic names missed Wikidata P154/P18
WIKI_HINTS_STUDIOS: dict[str, list[tuple[str, str]]] = {
    "tectoy": [("pt", "Tectoy"), ("en", "Tectoy")],
    "treasure": [("en", "Treasure (company)")],
    "rare": [("en", "Rare (company)")],
    "hudson soft": [("en", "Hudson Soft")],
    "virgin interactive": [("en", "Virgin Interactive")],
    "westone": [("en", "Westone Bit Entertainment")],
    "quintet": [("en", "Quintet (company)")],
    "wolf team": [("en", "Wolf Team")],
    "tose": [("en", "Tose (company)")],
    "gametek": [("en", "GameTek")],
    "sculptured software": [("en", "Sculptured Software")],
    "u s gold": [("en", "U.S. Gold")],
    "probe software": [("en", "Probe Entertainment")],
    "software creations": [("en", "Software Creations (video game developer)")],
    "ea sports": [("en", "EA Sports")],
    "digital eclipse": [("en", "Digital Eclipse")],
    "sony imagesoft": [("en", "Sony Imagesoft")],
}

WIKI_HINTS_CREATORS: dict[str, list[tuple[str, str]]] = {
    "shinji mikami": [("en", "Shinji Mikami")],
    "gunpei yokoi": [("en", "Gunpei Yokoi")],
    "hideyuki suganami": [("en", "Hideyuki Suganami")],
    "yasunori mitsuda": [("en", "Yasunori Mitsuda")],
    "shigesato itoi": [("en", "Shigesato Itoi")],
    "tokuro fujiwara": [("en", "Tokuro Fujiwara")],
    "barry leitch": [("en", "Barry Leitch")],
    "naoki kodaka": [("en", "Naoki Kodaka")],
    "mark turmell": [("en", "Mark Turmell")],
    "hiroshi kawaguchi": [("en", "Hiroshi Kawaguchi (composer)")],
    "archer maclean": [("en", "Archer Maclean")],
    "dino dini": [("en", "Dino Dini")],
    "hirokazu tanaka": [("en", "Hirokazu Tanaka")],
    "hiroyuki ito": [("en", "Hiroyuki Ito")],
    "yoshiki okamoto": [("en", "Yoshiki Okamoto")],
    "david crane": [("en", "David Crane (programmer)")],
    "motoi sakuraba": [("en", "Motoi Sakuraba")],
    "tim follin": [("en", "Tim Follin")],
    "yoshihisa kishimoto": [("en", "Yoshihisa Kishimoto")],
    "richard joseph": [("en", "Richard Joseph")],
}

# Explicit Wikimedia Commons File: overrides when Wikipedia infobox image is non-free on EN wiki
# but Commons hosts a verified PD-textlogo / CC logo or portrait!
COMMONS_SEARCH_OVERRIDES: dict[str, list[str]] = {
    "tectoy": ["Tectoy logo", "Logo Tectoy"],
    "treasure": ["Treasure video game logo", "Treasure Co logo"],
    "rare": ["Rareware logo", "Rare logo video game"],
    "hudson soft": ["Hudson Soft logo"],
    "virgin interactive": ["Virgin Interactive logo", "Virgin Games logo"],
    "ea sports": ["EA Sports logo"],
    "u s gold": ["U.S. Gold logo", "US Gold logo"],
    "digital eclipse": ["Digital Eclipse logo"],
    "sony imagesoft": ["Sony Imagesoft logo"],
    "gametek": ["GameTek logo"],
    "westone": ["Westone Bit Entertainment logo"],
    "quintet": ["Quintet video game logo"],
    "tose": ["Tose software logo"],
    "shinji mikami": ["Shinji Mikami"],
    "yasunori mitsuda": ["Yasunori Mitsuda"],
    "shigesato itoi": ["Shigesato Itoi"],
    "gunpei yokoi": ["Gunpei Yokoi"],
    "david crane": ["David Crane programmer", "David Crane Atari"],
    "hirokazu tanaka": ["Hirokazu Tanaka"],
    "yoshiki okamoto": ["Yoshiki Okamoto"],
    "motoi sakuraba": ["Motoi Sakuraba"],
    "dino dini": ["Dino Dini"],
    "archer maclean": ["Archer Maclean"],
    "barry leitch": ["Barry Leitch"],
    "mark turmell": ["Mark Turmell"],
    "hiroshi kawaguchi": ["Hiroshi Kawaguchi Sega"],
}


def _norm_key(s: str) -> str:
    return re.sub(r"[^a-z0-9]+", " ", s.lower()).strip()


def _http_json(url: str) -> dict[str, Any] | None:
    try:
        req = urllib.request.Request(url, headers=HEADERS)
        with urllib.request.urlopen(req, timeout=12) as resp:
            return json.loads(resp.read().decode("utf-8", errors="ignore"))
    except Exception:
        return None


def _imageinfo_on_wiki(host: str, file_title: str) -> dict[str, Any] | None:
    if not file_title.lower().startswith("file:"):
        file_title = "File:" + file_title
    q = urllib.parse.urlencode({
        "action": "query",
        "titles": file_title,
        "prop": "imageinfo",
        "iiprop": "url|extmetadata|mime|size",
        "iiurlwidth": "240",
        "format": "json",
    })
    data = _http_json(f"https://{host}/w/api.php?{q}")
    if not data:
        return None
    pages = (data.get("query") or {}).get("pages") or {}
    for pg in pages.values():
        infos = pg.get("imageinfo") or []
        if not infos:
            continue
        ii = infos[0]
        thumb = ii.get("thumburl") or ii.get("url") or ""
        if not thumb or not re.search(r"\.(png|jpe?g)$", thumb.split("?")[0], re.I):
            continue
        meta = ii.get("extmetadata") or {}
        lic = re.sub(r"<[^>]+>", "", (meta.get("LicenseShortName") or {}).get("value", "")).strip()
        artist = re.sub(r"<[^>]+>", "", (meta.get("Artist") or {}).get("value", "")).strip()[:120]
        return {
            "commons_file": file_title.replace("File:", ""),
            "url": ii.get("descriptionurl") or ii.get("url") or "",
            "thumb_url": thumb,
            "license": lic or ("Wikipedia/Wikimedia" if "wikipedia" in host else "Wikimedia Commons"),
            "artist": artist,
            "host": host,
        }
    return None


def fetch_from_wikipedia_page(lang: str, title: str, is_studio: bool) -> dict[str, Any] | None:
    host = f"{lang}.wikipedia.org"
    # 1. Try pageimages (lead infobox image!)
    q = urllib.parse.urlencode({
        "action": "query",
        "titles": title,
        "redirects": "1",
        "prop": "pageimages|images",
        "piprop": "thumbnail|name",
        "pithumbsize": "240",
        "pilicense": "any",
        "imlimit": "20",
        "format": "json",
    })
    data = _http_json(f"https://{host}/w/api.php?{q}")
    if not data:
        return None
    pages = (data.get("query") or {}).get("pages") or {}
    for pid, pg in pages.items():
        if str(pid) == "-1":
            continue
        # First try lead pageimage!
        pimg_name = pg.get("pageimage")
        if pimg_name and not re.search(r"(flag|map|icon|commons-logo|question_book|ambox|padlock)", pimg_name, re.I):
            info = _imageinfo_on_wiki("commons.wikimedia.org", pimg_name) or _imageinfo_on_wiki(host, pimg_name)
            if info:
                return info
        # For studios, scan page images for anything with 'logo' or entity word in filename!
        if is_studio:
            tok = _norm_key(title.split("(")[0]).split()[0]
            for im in (pg.get("images") or []):
                fn = im.get("title") or ""
                fl = fn.lower()
                if any(bad in fl for bad in ("commons-logo", "wikidata", "edit-clear", "ambox", "padlock", "flag_of", "nuvola", "crystal_clear", "portal", "stub", "question_book")):
                    continue
                if ("logo" in fl or (len(tok) >= 4 and tok in fl)) and re.search(r"\.(svg|png|jpe?g)$", fl):
                    info = _imageinfo_on_wiki("commons.wikimedia.org", fn) or _imageinfo_on_wiki(host, fn)
                    if info:
                        return info
    return None


def fetch_from_commons_search(query: str, is_studio: bool) -> dict[str, Any] | None:
    q = urllib.parse.urlencode({
        "action": "query",
        "list": "search",
        "srnamespace": "6",
        "srsearch": query,
        "srlimit": "8",
        "format": "json",
    })
    data = _http_json(f"https://commons.wikimedia.org/w/api.php?{q}")
    if not data:
        return None
    q_toks = [t for t in _norm_key(query).split() if len(t) >= 3 and t not in ("logo", "video", "game", "software", "company", "programmer")]
    for hit in (data.get("query") or {}).get("search") or []:
        fn = hit.get("title") or ""
        fl = fn.lower()
        if not re.search(r"\.(svg|png|jpe?g)$", fl):
            continue
        if any(bad in fl for bad in ("flag", "map", "grave", "signature", "autograph", "building", "headquarters", "office", "console", "cartridge", "controller")):
            continue
        if q_toks and not all(t in re.sub(r"[^a-z0-9]+", " ", fl) for t in q_toks[:2]):
            continue
        if is_studio and "logo" not in fl and "wordmark" not in fl:
            continue
        info = _imageinfo_on_wiki("commons.wikimedia.org", fn)
        if info:
            return info
    return None


def enrich_list(json_path: Path, is_studio: bool, wiki_hints: dict[str, list[tuple[str, str]]]) -> int:
    items: list[dict[str, Any]] = json.loads(json_path.read_text("utf-8")) if json_path.is_file() else []
    by_norm = {_norm_key(x["name"]): x for x in items}
    added = 0

    for nk, hint_list in wiki_hints.items():
        ent = by_norm.get(nk)
        if ent and ent.get("media") and ent["media"].get("thumb_url"):
            continue
        found = None
        # 1. Try Commons search first (guaranteed free PD/CC!)
        for cq in COMMONS_SEARCH_OVERRIDES.get(nk, []):
            found = fetch_from_commons_search(cq, is_studio)
            if found:
                break
            time.sleep(0.15)
        # 2. Try Wikipedia lead pageimage / logo on EN/PT Wikipedia
        if not found:
            for lang, title in hint_list:
                found = fetch_from_wikipedia_page(lang, title, is_studio)
                if found:
                    break
                time.sleep(0.15)
        if found:
            if not ent:
                disp = hint_list[0][1].split("(")[0].strip()
                if nk == "tectoy":
                    disp = "TecToy"
                ent = {"name": disp, "kind": "studio" if is_studio else "creator"}
                items.append(ent)
                by_norm[nk] = ent
            ent["media"] = found
            added += 1
            print(f"  [OK] {ent['name']:24s} -> {found['commons_file']} ({found['license']})", flush=True)
        else:
            print(f"  [--] {nk:24s} -> no image found", flush=True)
        time.sleep(0.15)

    json_path.write_text(json.dumps(items, ensure_ascii=False, indent=2), encoding="utf-8")
    return added


def main() -> int:
    print("Fetching missing Top-48 Studio logos...", flush=True)
    st_ok = enrich_list(PROD_DIR / "entities_studios.json", True, WIKI_HINTS_STUDIOS)
    print(f"\nFetching missing Top-48 Creator portraits...", flush=True)
    cr_ok = enrich_list(PROD_DIR / "entities_creators.json", False, WIKI_HINTS_CREATORS)
    print(f"\nDONE! Added {st_ok} studio logos + {cr_ok} creator portraits!", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
