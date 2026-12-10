#!/usr/bin/env python3
"""
tools/validate_harvest.py — Strict Quality Gate for Curator OS Editorial Harvest.

Rules enforced (zero leniency, zero metric inflation):
1. Dossiers are split into TWO distinct tiers, reported separately:
   - curated:   authored text, EN and PT, >= 4 sections, complete sentences, sources cited.
   - wikipedia: copied sections, labelled "Wikipedia (CC BY-SA)", passing ALL of:
                (a) video game article whose title matches the game;
                (b) text or infobox explicitly mentions this game's platform;
                (c) every section ends on a complete sentence (no length-cap cut);
                (d) Portuguese exists (pt.wikipedia OR machine translation explicitly marked).
2. Year passes ONLY if it comes from a checksum-keyed source (libretro-database, OpenVGDB)
   or a verified platform-specific release row, AND falls within the console's commercial life.
3. Reviews are split into TWO distinct tiers:
   - verified:      publication + issue/date + platform + direct URL to the review itself.
   - via_wikipedia: scores sourced from a Wikipedia table/article (labelled "via Wikipedia").
   Every review text must end on a complete sentence and have real PT (not raw EN copy).
4. Gallery "3+" passes ONLY with >= 3 distinct images on disk of THIS platform's version.
5. Every run prints: harvested, passed, rejected by reason, and 30 random passed items in full.
"""
import argparse
import csv
import json
import os
import random
import re
import sys
import unicodedata
from collections import Counter
from pathlib import Path

REPO = Path("/Users/alex/.gemini/antigravity/scratch/r36hd-studio")
DATA = REPO / "curator-data"
SD = Path("/Volumes/R36HD")

# Verified commercial lifespans per console (inclusive, including official licensed regional runs e.g. Tec Toy Brazil)
PLATFORM_COMMERCIAL_LIFE = {
    "nes":    (1983, 1995),
    "SMS":    (1985, 1998),
    "sega":   (1988, 1998),
    "gb":     (1989, 2003),
    "gg":     (1990, 1997),
    "snes":   (1990, 2000),
    "32x":    (1994, 1996),
    "ngpc":   (1998, 2001),
    "gba":    (2001, 2008),
    "ps1":    (1994, 2006),
    "arcade": (1978, 2004),
    "ports":  (1980, 2026),
}

PLATFORM_KEYWORDS = {
    "snes":   ["super nintendo", "super nes", "snes", "super famicom"],
    "sega":   ["mega drive", "sega genesis", "genesis"],
    "gba":    ["game boy advance", "gba"],
    "gb":     ["game boy", "gameboy", "game boy color", "gbc"],
    "SMS":    ["master system", "sega mark iii", "mark iii"],
    "gg":     ["game gear", "gamegear"],
    "nes":    ["nintendo entertainment system", "nes", "famicom"],
    "32x":    ["32x", "sega 32x", "super 32x"],
    "ngpc":   ["neo geo pocket", "ngpc"],
    "ps1":    ["playstation", "ps1", "psx"],
    "arcade": ["arcade", "coin-op", "neo geo", "cps"],
    "ports":  ["port", "pc", "dos", "linux", "arcade", "homebrew"],
}

PLATFORM_LIBRETRO_DIRS = {
    "snes":   ("Nintendo - Super Nintendo Entertainment System", "snes"),
    "sega":   ("Sega - Mega Drive - Genesis", "sega"),
    "gba":    ("Nintendo - Game Boy Advance", "gba"),
    "gb":     ("Nintendo - Game Boy", "Nintendo - Game Boy Color", "gb", "gbc"),
    "SMS":    ("Sega - Master System - Mark III", "SMS", "sms"),
    "gg":     ("Sega - Game Gear", "gg"),
    "nes":    ("Nintendo - Nintendo Entertainment System", "nes"),
    "32x":    ("Sega - 32X", "32x"),
    "ngpc":   ("SNK - Neo Geo Pocket Color", "SNK - Neo Geo Pocket", "ngpc"),
    "ps1":    ("Sony - PlayStation", "ps1"),
    "arcade": ("FBNeo - Arcade Games", "MAME", "arcade"),
    "ports":  ("ports",),
}

BAD_ABBREV_END = re.compile(
    r"(?:\b(?:Mr|Mrs|Ms|Dr|St|Jr|Sr|vs|No|Vol|Eq|Inc|Ltd|Co|Corp|Rev|Ed|Fig|Ch|Sec|p|pp|etc|approx|e\.g|i\.e)|\b\d)\.$",
    re.I,
)
ENGLISH_STOP = {"the", "and", "with", "that", "from", "this", "which", "were", "their", "into", "game", "player", "players", "released", "developed", "published", "features", "levels", "character", "controls"}
PT_STOP = {"que", "para", "com", "uma", "pelo", "pela", "dos", "das", "nos", "nas", "jogo", "jogador", "jogadores", "lançado", "desenvolvido", "publicado", "níveis", "fases", "personagem", "história", "também", "como", "mais", "entre", "sobre", "versão", "sistema"}


def fold(s: str) -> str:
    s = unicodedata.normalize("NFKD", s or "")
    s = "".join(c for c in s if not unicodedata.combining(c))
    s = re.sub(r"\([^)]*\)", " ", s)
    s = re.sub(r"[^a-z0-9]+", " ", s.lower()).strip()
    return s


def is_complete_sentence(text: str) -> bool:
    t = (text or "").strip()
    if not t:
        return True
    if t.endswith("...") or t.endswith("…"):
        return False
    if BAD_ABBREV_END.search(t):
        return False
    if re.search(r"[.!?][\"'”’)\]]*$", t):
        return True
    return False


def looks_like_portuguese(pt_text: str, en_text: str) -> bool:
    pt = (pt_text or "").strip()
    en = (en_text or "").strip()
    if not pt or len(pt) < 20:
        return False
    if en and fold(pt) == fold(en):
        return False
    words = re.findall(r"[a-zà-ú]+", pt.lower())
    if not words:
        return False
    pt_hits = sum(1 for w in words if w in PT_STOP)
    en_hits = sum(1 for w in words if w in ENGLISH_STOP)
    has_accents = bool(re.search(r"[áàâãéêíóôõúç]", pt.lower()))
    if en_hits > pt_hits * 2 + 2 and not has_accents:
        return False
    if pt_hits == 0 and not has_accents:
        return False
    return True


def title_matches_article(game_title: str, wiki_title: str) -> bool:
    gt = fold(re.sub(r"\s*[-:]\s*(the|a|an)\b", " ", game_title, flags=re.I))
    wt = fold(re.sub(r"\s*\([^)]*\)\s*$", "", wiki_title))
    if not gt or not wt:
        return False
    if any(bad in wt for bad in ("list of ", "disambiguation", "characters in ", "soundtrack", "category:")):
        return False
    if gt == wt:
        return True
    g_toks = [t for t in gt.split() if t not in ("the", "a", "an", "of", "and")]
    w_toks = [t for t in wt.split() if t not in ("the", "a", "an", "of", "and")]
    if not g_toks or not w_toks:
        return False
    if g_toks == w_toks:
        return True
    # Allow subtitle match only when all shorter-side tokens match and overlap >= 65%
    inter = set(g_toks) & set(w_toks)
    ratio = len(inter) / max(len(set(g_toks)), len(set(w_toks)))
    return ratio >= 0.65 and (g_toks[0] == w_toks[0] or len(inter) >= 2)


def text_mentions_platform(plat: str, combined_text: str, infobox_platforms=None) -> bool:
    kws = PLATFORM_KEYWORDS.get(plat, [])
    low = (combined_text or "").lower()
    if infobox_platforms:
        ib = " ".join(str(x).lower() for x in infobox_platforms)
        for kw in kws:
            if re.search(rf"\b{re.escape(kw)}\b", ib):
                return True
    for kw in kws:
        if re.search(rf"\b{re.escape(kw)}\b", low):
            return True
    return False


def is_video_game_article(combined_text: str, wiki_title: str = "") -> bool:
    low = (combined_text or "").lower()
    wt_low = (wiki_title or "").lower()
    if any(b in wt_low for b in ("(film)", "(movie)", "(tv series)", "(album)", "(novel)", "(comics)", "(character)", "list of ")):
        return False
    # Check lead for game cues
    lead = low[:600]
    if any(b in lead for b in ("is a list of", "may refer to:", "is an american film", "is a studio album", "is a fictional character")):
        return False
    cues = ("video game", "arcade game", "platform game", "action game", "role-playing game",
            "fighting game", "racing game", "puzzle game", "sports game", "shoot 'em up",
            "beat 'em up", "action-adventure", "developed by", "published by", "gameplay",
            "jogo eletrônico", "jogo de")
    return any(c in low for c in cues)


def extract_sections(entry: dict, lang: str) -> dict:
    """Return non-empty sections for either structured (why/play/dev/launch/legacy) or story_<lang> format."""
    secs = {}
    keys = ("why", "play", "dev", "launch", "legacy")
    for k in keys:
        val = (entry.get(f"{k}_{lang}") or "").strip()
        if val:
            secs[k] = val
    if secs:
        return secs
    story = (entry.get(f"story_{lang}") or "").strip()
    if story:
        # Parse "## Heading\nBody" or paragraphs
        parts = re.split(r"(?m)^##\s+(.+)$", story)
        if len(parts) >= 3:
            for i in range(1, len(parts), 2):
                h = parts[i].strip()
                b = parts[i + 1].strip() if i + 1 < len(parts) else ""
                if b:
                    secs[h] = b
        else:
            paras = [p.strip() for p in re.split(r"\n\s*\n", story) if p.strip()]
            for idx, p in enumerate(paras):
                secs[f"part_{idx+1}"] = p
    return secs


def validate_all(strict: bool = False, seed: int = None, report_out: str = None) -> int:
    catalog = {}
    with open(DATA / "catalog.tsv", encoding="utf-8") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            catalog[r["id"]] = r

    # 1. Load Year Provenance (if present)
    year_prov_path = DATA / "year_provenance.json"
    year_prov = json.loads(year_prov_path.read_text(encoding="utf-8")) if year_prov_path.exists() else {}

    # 2. Load Dossiers
    dossiers_path = DATA / "deep_dossiers.json"
    dossiers = json.loads(dossiers_path.read_text(encoding="utf-8")) if dossiers_path.exists() else {}

    # 3. Load Reviews / Opinions
    opinions_path = DATA / "verified_opinions.json"
    opinions = json.loads(opinions_path.read_text(encoding="utf-8")) if opinions_path.exists() else {}

    # 4. Load Gallery Manifest
    gal_path = DATA / "gallery_manifest.json"
    gal_raw = json.loads(gal_path.read_text(encoding="utf-8")) if gal_path.exists() else {}
    gal_games = gal_raw.get("games", gal_raw) if isinstance(gal_raw, dict) else {}

    # ---- VALIDATE DOSSIERS (curated vs wikipedia) ----
    cur_harvested = 0
    cur_passed = []
    cur_rej = Counter()

    wiki_harvested = 0
    wiki_passed = []
    wiki_rej = Counter()

    for gid, d in dossiers.items():
        g = catalog.get(gid)
        if not g:
            wiki_harvested += 1
            wiki_rej["orphan_game_id"] += 1
            continue
        plat = g["platform"]
        title = g["title"]
        src = str(d.get("sources") or "")
        tier = d.get("tier")
        if not tier:
            tier = "wikipedia" if "wikipedia" in src.lower() else "curated"

        en_secs = extract_sections(d, "en")
        pt_secs = extract_sections(d, "pt")

        if tier == "curated":
            cur_harvested += 1
            reasons = []
            if "wikipedia" in src.lower():
                reasons.append("curated_cites_wikipedia_as_primary")
            if len(en_secs) < 4:
                reasons.append("fewer_than_4_en_sections")
            if len(pt_secs) < 4:
                reasons.append("fewer_than_4_pt_sections")
            if not src.strip() or src.strip().lower() in ("curator archive", "community"):
                reasons.append("missing_sources")
            for sk, sv in en_secs.items():
                if not is_complete_sentence(sv):
                    reasons.append(f"truncated_en_sentence")
                    break
            for sk, sv in pt_secs.items():
                if not is_complete_sentence(sv):
                    reasons.append(f"truncated_pt_sentence")
                    break
            if pt_secs and not looks_like_portuguese(" ".join(pt_secs.values()), " ".join(en_secs.values())):
                reasons.append("pt_not_real_portuguese")
            if reasons:
                cur_rej[reasons[0]] += 1
            else:
                cur_passed.append({
                    "kind": "curated_dossier",
                    "id": gid,
                    "title": title,
                    "platform": plat,
                    "sections_en": len(en_secs),
                    "sections_pt": len(pt_secs),
                    "sources": src,
                    "sample_en": next(iter(en_secs.values()))[:220],
                    "sample_pt": next(iter(pt_secs.values()))[:220],
                })
        else:
            wiki_harvested += 1
            reasons = []
            wiki_title = d.get("wiki_title") or ""
            if not wiki_title:
                m = re.search(r"wikipedia\.org/wiki/([^\s)]+)", src)
                if m:
                    from urllib.parse import unquote
                    wiki_title = unquote(m.group(1)).replace("_", " ")
            combined_en = " ".join(en_secs.values())
            combined_pt = " ".join(pt_secs.values())
            if not d.get("license") or "cc by-sa" not in str(d.get("license")).lower():
                reasons.append("missing_cc_by_sa_label")
            if not is_video_game_article(combined_en, wiki_title):
                reasons.append("not_video_game_article")
            if not title_matches_article(title, wiki_title):
                reasons.append("wiki_title_mismatch")
            if not text_mentions_platform(plat, combined_en, d.get("infobox_platforms")):
                reasons.append("platform_not_mentioned_in_article")
            if len(en_secs) < 2:
                reasons.append("too_few_sections")
            for sk, sv in en_secs.items():
                if not is_complete_sentence(sv):
                    reasons.append("truncated_en_sentence")
                    break
            for sk, sv in pt_secs.items():
                if not is_complete_sentence(sv):
                    reasons.append("truncated_pt_sentence")
                    break
            if not pt_secs:
                reasons.append("missing_pt_text")
            elif not looks_like_portuguese(combined_pt, combined_en):
                reasons.append("pt_not_real_portuguese")
            else:
                pt_origin = (d.get("pt_origin") or "").lower()
                if pt_origin not in ("pt.wikipedia", "machine_translation"):
                    reasons.append("pt_origin_unmarked")
                elif pt_origin == "machine_translation" and not d.get("pt_translation_notice"):
                    reasons.append("mt_notice_missing")
            if reasons:
                wiki_rej[reasons[0]] += 1
            else:
                wiki_passed.append({
                    "kind": "wikipedia_dossier",
                    "id": gid,
                    "title": title,
                    "platform": plat,
                    "wiki_title": wiki_title,
                    "license": d.get("license"),
                    "pt_origin": d.get("pt_origin"),
                    "pt_notice": d.get("pt_translation_notice", ""),
                    "sections_en": len(en_secs),
                    "sections_pt": len(pt_secs),
                    "sources": src,
                    "sample_en": next(iter(en_secs.values()))[:200],
                    "sample_pt": next(iter(pt_secs.values()))[:200],
                })

    # ---- VALIDATE YEARS ----
    yr_harvested = 0
    yr_passed = []
    yr_rej = Counter()
    ALLOWED_YR_SOURCES = ("libretro-database", "openvgdb", "platform_release_row")
    for gid, g in catalog.items():
        ys = (g.get("year") or "").strip()
        if not ys:
            continue
        yr_harvested += 1
        try:
            y = int(ys)
        except ValueError:
            yr_rej["non_numeric_year"] += 1
            continue
        plat = g["platform"]
        lo, hi = PLATFORM_COMMERCIAL_LIFE.get(plat, (1975, 2026))
        pv = year_prov.get(gid) or {}
        src_kind = (pv.get("source_kind") or "").lower()
        if src_kind not in ALLOWED_YR_SOURCES:
            yr_rej["missing_checksum_or_platform_row_provenance"] += 1
            continue
        if not (lo <= y <= hi):
            yr_rej[f"outside_commercial_life_{plat}"] += 1
            continue
        yr_passed.append({
            "kind": "verified_year",
            "id": gid,
            "title": g["title"],
            "platform": plat,
            "year": y,
            "commercial_window": f"{lo}-{hi}",
            "source_kind": src_kind,
            "evidence": pv.get("evidence", ""),
        })

    # ---- VALIDATE REVIEWS (verified vs via_wikipedia) ----
    rev_ver_harvested = 0
    rev_ver_passed = []
    rev_ver_rej = Counter()

    rev_wiki_harvested = 0
    rev_wiki_passed = []
    rev_wiki_rej = Counter()

    for gid, ops in opinions.items():
        g = catalog.get(gid)
        if not isinstance(ops, list):
            continue
        for op in ops:
            loc = str(op.get("locator") or "")
            rev_url = str(op.get("review_url") or "")
            tier = op.get("tier")
            if not tier:
                tier = "via_wikipedia" if ("wikipedia.org" in loc.lower() or "wikipedia.org" in rev_url.lower()) else "verified"
            pub = str(op.get("source") or "").strip()
            year = op.get("year")
            issue = str(op.get("issue") or "").strip()
            ed = str(op.get("edition") or "").strip()
            en_t = str(op.get("text_en") or op.get("en") or "").strip()
            pt_t = str(op.get("text_pt") or op.get("pt") or "").strip()

            if tier == "verified":
                rev_ver_harvested += 1
                reasons = []
                if not g:
                    reasons.append("orphan_game_id")
                if not pub:
                    reasons.append("missing_publication")
                if not (issue or (year and int(year) >= 1975)):
                    reasons.append("missing_issue_or_date")
                if not ed or (g and not text_mentions_platform(g["platform"], ed)):
                    reasons.append("missing_or_mismatched_platform")
                url = rev_url or (loc if loc.startswith("http") else "")
                if not url.startswith("http"):
                    reasons.append("missing_direct_review_url")
                elif "wikipedia.org" in url.lower():
                    reasons.append("wikipedia_url_mislabeled_as_verified")
                if not is_complete_sentence(en_t):
                    reasons.append("truncated_en_sentence")
                if not is_complete_sentence(pt_t):
                    reasons.append("truncated_pt_sentence")
                if not looks_like_portuguese(pt_t, en_t):
                    reasons.append("pt_not_real_portuguese")
                if reasons:
                    rev_ver_rej[reasons[0]] += 1
                else:
                    rev_ver_passed.append({
                        "kind": "verified_review",
                        "id": gid,
                        "title": g["title"] if g else gid,
                        "platform": g["platform"] if g else "",
                        "publication": pub,
                        "issue_or_date": issue or str(year),
                        "edition": ed,
                        "score": op.get("score", ""),
                        "review_url": url,
                        "text_en": en_t,
                        "text_pt": pt_t,
                    })
            else:
                rev_wiki_harvested += 1
                reasons = []
                if not g:
                    reasons.append("orphan_game_id")
                if op.get("tier") != "via_wikipedia":
                    reasons.append("missing_via_wikipedia_tier_label")
                if not pub:
                    reasons.append("missing_publication")
                if not str(op.get("score") or "").strip():
                    reasons.append("missing_score")
                if not ed or (g and not text_mentions_platform(g["platform"], ed)):
                    reasons.append("missing_or_mismatched_platform")
                if "wikipedia.org" not in loc.lower():
                    reasons.append("missing_wikipedia_locator")
                if not is_complete_sentence(en_t):
                    reasons.append("truncated_en_sentence")
                if not is_complete_sentence(pt_t):
                    reasons.append("truncated_pt_sentence")
                if not looks_like_portuguese(pt_t, en_t):
                    reasons.append("pt_not_real_portuguese")
                if reasons:
                    rev_wiki_rej[reasons[0]] += 1
                else:
                    rev_wiki_passed.append({
                        "kind": "review_via_wikipedia",
                        "id": gid,
                        "title": g["title"] if g else gid,
                        "platform": g["platform"] if g else "",
                        "tier": "via_wikipedia",
                        "publication": pub,
                        "year": year,
                        "edition": ed,
                        "score": op.get("score", ""),
                        "locator": loc,
                        "text_en": en_t,
                        "text_pt": pt_t,
                    })

    # ---- VALIDATE GALLERIES ("3+" metric) ----
    gal_harvested = 0
    gal_3plus_passed = []
    gal_3plus_rej = Counter()
    gal_any_passed = 0

    for gid, gv in gal_games.items():
        if not isinstance(gv, (dict, list)):
            continue
        g = catalog.get(gid)
        imgs = gv.get("items") or gv.get("images") if isinstance(gv, dict) else gv
        if not isinstance(imgs, list) or not imgs:
            continue
        imgs = [im for im in imgs if isinstance(im, dict)]
        if not imgs:
            continue
        gal_harvested += 1
        if not g:
            gal_3plus_rej["orphan_game_id"] += 1
            continue
        plat = g["platform"]
        plat_tokens = [x.lower() for x in PLATFORM_LIBRETRO_DIRS.get(plat, (plat,))]
        plat_name_low = PLATFORM_KEYWORDS.get(plat, [plat.lower()])
        valid_imgs = []
        seen_hashes = []
        reasons = []
        for im in imgs:
            p = im.get("path") or im.get("sd_path") or ""
            fname = im.get("file") or ""
            src = str(im.get("source") or "").lower()
            cap = str(im.get("caption_en") or "").lower()
            im_plat = str(im.get("platform") or gv.get("platform") or "").lower() if isinstance(gv, dict) else ""
            cand_paths = []
            if p.startswith("/mnt/sdcard/"):
                cand_paths.append(SD / p[len("/mnt/sdcard/"):])
            if p:
                fp = Path(p)
                cand_paths.append(fp if fp.is_absolute() else REPO / fp)
            if fname:
                cand_paths.append(SD / "frogui" / "curator" / "gallery" / gid / fname)
                cand_paths.append(REPO / "gallery" / gid / fname)
            full_p = next((cp for cp in cand_paths if cp.exists() and cp.stat().st_size >= 200), None)
            if not full_p:
                reasons.append("file_missing_on_disk")
                continue
            # Platform version check: source/caption/platform MUST match THIS game's platform!
            p_low = f"{src} {cap} {im_plat}"
            plat_ok = any(tok in p_low for tok in plat_tokens) or any(kw in p_low for kw in plat_name_low)
            if not plat_ok:
                reasons.append("wrong_platform_image")
                continue
            # Distinct check (prefer stored aHash, else file size+head+tail signature)
            ah = im.get("ahash")
            if ah is not None:
                try:
                    ah_i = int(ah, 16) if isinstance(ah, str) else int(ah)
                except ValueError:
                    ah_i = None
                if ah_i is not None:
                    is_dup = any(bin(ah_i ^ sh).count("1") <= 4 for sh in seen_hashes if isinstance(sh, int))
                    if is_dup:
                        reasons.append("duplicate_image_ahash")
                        continue
                    seen_hashes.append(ah_i)
                else:
                    sig = (full_p.stat().st_size, full_p.read_bytes()[:256])
                    if sig in seen_hashes:
                        reasons.append("duplicate_image_bytes")
                        continue
                    seen_hashes.append(sig)
            else:
                b = full_p.read_bytes()
                sig = (len(b), b[:256], b[-256:])
                if sig in seen_hashes:
                    reasons.append("duplicate_image_bytes")
                    continue
                seen_hashes.append(sig)
            valid_imgs.append({"path": str(full_p), "kind": im.get("kind"), "source": im.get("source", "")})
        if valid_imgs:
            gal_any_passed += 1
        if len(valid_imgs) >= 3:
            gal_3plus_passed.append({
                "kind": "gallery_3plus",
                "id": gid,
                "title": g["title"],
                "platform": plat,
                "distinct_platform_images": len(valid_imgs),
                "images": valid_imgs[:4],
            })
        else:
            gal_3plus_rej[reasons[0] if reasons else "fewer_than_3_distinct_images"] += 1

    # ---- PRINT SUMMARY ----
    summary = {
        "total_catalog_games": len(catalog),
        "dossiers_curated": {
            "harvested": cur_harvested,
            "passed": len(cur_passed),
            "rejected": sum(cur_rej.values()),
            "rejected_by_reason": dict(cur_rej),
        },
        "dossiers_wikipedia_cc_by_sa": {
            "harvested": wiki_harvested,
            "passed": len(wiki_passed),
            "rejected": sum(wiki_rej.values()),
            "rejected_by_reason": dict(wiki_rej),
        },
        "years_verified_in_commercial_life": {
            "harvested": yr_harvested,
            "passed": len(yr_passed),
            "rejected": sum(yr_rej.values()),
            "rejected_by_reason": dict(yr_rej),
        },
        "reviews_verified_direct_link": {
            "harvested": rev_ver_harvested,
            "passed": len(rev_ver_passed),
            "rejected": sum(rev_ver_rej.values()),
            "rejected_by_reason": dict(rev_ver_rej),
        },
        "reviews_via_wikipedia": {
            "harvested": rev_wiki_harvested,
            "passed": len(rev_wiki_passed),
            "rejected": sum(rev_wiki_rej.values()),
            "rejected_by_reason": dict(rev_wiki_rej),
        },
        "galleries_3plus_same_platform": {
            "harvested_games_with_gallery": gal_harvested,
            "passed_any_valid_image": gal_any_passed,
            "passed_3plus_distinct": len(gal_3plus_passed),
            "not_3plus_by_reason": dict(gal_3plus_rej),
        },
    }

    print("=" * 72)
    print("CURATOR OS — STRICT HARVEST VALIDATION REPORT (tools/validate_harvest.py)")
    print("=" * 72)
    print(json.dumps(summary, indent=2, ensure_ascii=False))

    # Print 30 random passed items IN FULL (balanced across all passed pools)
    all_passed = cur_passed + wiki_passed + yr_passed + rev_ver_passed + rev_wiki_passed + gal_3plus_passed
    rng = random.Random(seed)
    sample_n = min(30, len(all_passed))
    sample = rng.sample(all_passed, sample_n) if sample_n > 0 else []
    print("\n" + "=" * 72)
    print(f"30 RANDOM PASSED ITEMS IN FULL (sampled {sample_n} of {len(all_passed)} passed records)")
    print("=" * 72)
    for i, item in enumerate(sample, 1):
        print(f"\n--- [{i:02d}/{sample_n:02d}] {item['kind']} :: {item['id']} ---")
        print(json.dumps(item, indent=2, ensure_ascii=False))

    if report_out:
        Path(report_out).write_text(json.dumps(summary, indent=2, ensure_ascii=False), encoding="utf-8")

    # Strict gate fails if ANY shipped dossier, year, or review record is rejected!
    total_shipped_rejections = (
        summary["dossiers_curated"]["rejected"]
        + summary["dossiers_wikipedia_cc_by_sa"]["rejected"]
        + summary["years_verified_in_commercial_life"]["rejected"]
        + summary["reviews_verified_direct_link"]["rejected"]
        + summary["reviews_via_wikipedia"]["rejected"]
    )
    print("\n" + "=" * 72)
    print(f"TOTAL SHIPPED REJECTIONS (dossiers + years + reviews): {total_shipped_rejections}")
    print("=" * 72)
    if strict and total_shipped_rejections > 0:
        return 1
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--strict", action="store_true", help="Exit 1 if any shipped dossier/year/review fails validation")
    ap.add_argument("--seed", type=int, default=None, help="Optional RNG seed for reproducible 30-item sample")
    ap.add_argument("--out", type=str, default=None, help="Write JSON summary report")
    args = ap.parse_args()
    sys.exit(validate_all(strict=args.strict, seed=args.seed, report_out=args.out))


if __name__ == "__main__":
    main()
