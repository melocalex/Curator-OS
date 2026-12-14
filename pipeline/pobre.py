"""PO.B.R.E. (romhackersbr-db) PT-BR translation catalog parser, ROM matcher, and 1-click CDN patcher."""
from __future__ import annotations

import difflib
import os
import re
import urllib.parse
import urllib.request
from pathlib import Path
from typing import Any

from pipeline.patcher import (
    RomHashInfo,
    apply_patch_to_rom,
    extract_patches_from_upload,
    inspect_patch_bytes,
    normalize_title,
)

POBRE_DB_DIR = Path(__file__).resolve().parent.parent / "pobre-db" / "_traducoes"
CDN_BASE = "https://cdn.romhackers.org/traducoes/"
USER_AGENT = "R36HD-Studio/1.0"

# Map PO.B.R.E. directory slugs -> our systems.py system_id
POBRE_SYS_MAP: dict[str, str] = {
    "console/super-nes": "snes",
    "portatil/game-boy-advance": "gba",
    "console/mega-drive": "sega",
    "console/master-system": "sms",
    "portatil/game-gear": "gg",
    "portatil/game-boy": "gb",
    "portatil/game-boy-color": "gb",
    "console/nes": "nes",
    "console/playstation": "ps1",
    "console/pc-engine": "pce",
    "portatil/neo-geo-pocket": "ngpc",
    "portatil/wonderswan-color": "wswan",
    "console/32x": "32x",
    "console/sega-cd": "segacd",
    "console/atari-2600": "a26",
    "arcade/neo-geo": "arcade",
}

CRC_RE = re.compile(r"CRC(?:-?32)?\s*[:=]?\s*(?:0x)?([0-9A-Fa-f]{8})\b", re.IGNORECASE)
_CATALOG_CACHE: list[dict[str, Any]] | None = None


def _parse_frontmatter(md_text: str) -> tuple[dict[str, Any], str]:
    text = md_text.replace("\r\n", "\n")
    if not text.startswith("---\n"):
        return {}, text
    end = text.find("\n---", 4)
    if end < 0:
        return {}, text
    fm_raw = text[4:end]
    body = text[end + 4 :].strip()
    meta: dict[str, Any] = {}
    for line in fm_raw.splitlines():
        if ":" not in line:
            continue
        k, v = line.split(":", 1)
        k = k.strip()
        v = v.strip()
        if v.startswith('"') and v.endswith('"'):
            v = v[1:-1]
        elif v.startswith("[") and v.endswith("]"):
            imgs = re.findall(r'"([^"]+)"', v)
            meta[k] = imgs
            continue
        meta[k] = v
    return meta, body


def load_pobre_catalog(force: bool = False) -> list[dict[str, Any]]:
    global _CATALOG_CACHE
    if _CATALOG_CACHE is not None and not force:
        return _CATALOG_CACHE

    entries: list[dict[str, Any]] = []
    if not POBRE_DB_DIR.is_dir():
        return entries

    for rel_dir, sys_id in POBRE_SYS_MAP.items():
        d = POBRE_DB_DIR / rel_dir
        if not d.is_dir():
            continue
        for md in sorted(d.glob("*.md")):
            try:
                raw = md.read_text("utf-8", errors="ignore")
            except Exception:
                continue
            meta, body = _parse_frontmatter(raw)
            def _s(key: str, default: str = "") -> str:
                val = meta.get(key, default)
                if isinstance(val, list):
                    return ", ".join(str(x) for x in val).strip()
                return str(val or default).strip()

            patch_file = _s("patch_file")
            if not patch_file:
                continue
            crcs = sorted(set(c.upper() for c in CRC_RE.findall(body)))
            game_title = _s("game_title") or _s("title") or md.stem
            progress_str = _s("patch_progress")
            m_pct = re.search(r"(\d+)", progress_str)
            progress_num = int(m_pct.group(1)) if m_pct else 0
            needs_header = bool(
                re.search(r"(?:com\s+cabe[cç]alho|headered|512\s*bytes)", body, re.I)
                and not re.search(r"(?:sem\s+cabe[cç]alho|good\s+dump|unheadered|sem\s+modific)", body, re.I)
            )
            imgs = meta.get("patch_images") or []
            preview_img = ("https:" + imgs[0]) if (isinstance(imgs, list) and imgs and imgs[0].startswith("//")) else (imgs[0] if isinstance(imgs, list) and imgs else "")

            entries.append({
                "id": f"{sys_id}/{md.stem}",
                "slug": md.stem,
                "system_id": sys_id,
                "system_label": _s("system", sys_id.upper()),
                "title": _s("title") or game_title,
                "game_title": game_title,
                "norm_title": normalize_title(game_title),
                "category": _s("game_category"),
                "author": _s("patch_author"),
                "group": _s("patch_group"),
                "version": _s("patch_version"),
                "progress": progress_str,
                "progress_num": progress_num,
                "patch_type": _s("patch_type"),
                "patch_file": patch_file,
                "download_url": CDN_BASE + urllib.parse.quote(patch_file, safe=""),
                "page_url": f"https://romhackers.org/traducoes/{rel_dir}/{md.stem}/",
                "preview_img": preview_img,
                "crcs": crcs,
                "needs_header_hint": needs_header,
                "notes": body[:420],
            })

    _CATALOG_CACHE = entries
    return entries


def find_translations_for_roms(rom_index: list[RomHashInfo]) -> dict[str, Any]:
    """Cross-reference all SD card ROMs against the entire PO.B.R.E. PT-BR translation database."""
    catalog = load_pobre_catalog()

    # Build fast lookup maps per system
    roms_by_sys_crc: dict[tuple[str, str], list[RomHashInfo]] = {}
    roms_by_sys_norm: dict[tuple[str, str], list[RomHashInfo]] = {}
    roms_by_sys: dict[str, list[RomHashInfo]] = {}
    existing_ptbr: set[tuple[str, str]] = set()

    for r in rom_index:
        if "(pt-br)" in r.filename.lower() or "[t-br]" in r.filename.lower():
            existing_ptbr.add((r.system_id, normalize_title(r.filename.replace("(PT-BR)", ""))))
            continue
        roms_by_sys.setdefault(r.system_id, []).append(r)
        if r.crc32:
            roms_by_sys_crc.setdefault((r.system_id, r.crc32), []).append(r)
        if r.alt_crc32:
            roms_by_sys_crc.setdefault((r.system_id, r.alt_crc32), []).append(r)
        if r.norm_title:
            roms_by_sys_norm.setdefault((r.system_id, r.norm_title), []).append(r)

    matched_games: dict[str, dict[str, Any]] = {}  # rom_path -> {rom, translations: [...]}

    for tr in catalog:
        sys_id = tr["system_id"]
        if sys_id not in roms_by_sys:
            continue

        hit_rom: RomHashInfo | None = None
        match_kind = ""
        confidence = 0.0

        # 1. Exact CRC32 match!
        for c in tr["crcs"]:
            cands = roms_by_sys_crc.get((sys_id, c))
            if cands:
                hit_rom = cands[0]
                match_kind = "exact_crc"
                confidence = 1.0
                break

        # 2. Exact normalized title match
        if hit_rom is None and tr["norm_title"]:
            cands = roms_by_sys_norm.get((sys_id, tr["norm_title"]))
            if cands:
                hit_rom = cands[0]
                match_kind = "exact_title"
                confidence = 0.95

        # 3. High-confidence fuzzy title match (only within same system)
        if hit_rom is None and tr["norm_title"] and len(tr["norm_title"]) >= 4:
            best_r = None
            best_sc = 0.0
            t_toks = set(tr["norm_title"].split())
            for r in roms_by_sys[sys_id]:
                if not r.norm_title:
                    continue
                r_toks = set(r.norm_title.split())
                if not (t_toks & r_toks):
                    continue
                seq = difflib.SequenceMatcher(None, tr["norm_title"], r.norm_title).ratio()
                jac = len(t_toks & r_toks) / max(1, len(t_toks | r_toks))
                sc = 0.65 * seq + 0.35 * jac
                if sc > best_sc:
                    best_sc = sc
                    best_r = r
            if best_r and best_sc >= 0.84:
                hit_rom = best_r
                match_kind = "fuzzy_title"
                confidence = round(best_sc, 3)

        if hit_rom is None:
            continue

        key = hit_rom.rom_path
        if key not in matched_games:
            matched_games[key] = {
                "rom": hit_rom.__dict__,
                "already_translated": (hit_rom.system_id, hit_rom.norm_title) in existing_ptbr,
                "best_match_kind": match_kind,
                "best_confidence": confidence,
                "translations": [],
            }
        else:
            if confidence > matched_games[key]["best_confidence"]:
                matched_games[key]["best_confidence"] = confidence
                matched_games[key]["best_match_kind"] = match_kind

        matched_games[key]["translations"].append({
            **tr,
            "match_kind": match_kind,
            "confidence": confidence,
        })

    # Sort translations per game (exact CRC first, then highest progress %, then newest)
    items = list(matched_games.values())
    for item in items:
        item["translations"].sort(
            key=lambda t: (
                0 if t["match_kind"] == "exact_crc" else (1 if t["match_kind"] == "exact_title" else 2),
                -t["progress_num"],
                t["title"],
            )
        )

    # Sort games: exact_crc first, then by console & title
    items.sort(
        key=lambda x: (
            0 if x["best_match_kind"] == "exact_crc" else (1 if x["best_match_kind"] == "exact_title" else 2),
            x["rom"]["folder"],
            x["rom"]["filename"].lower(),
        )
    )

    by_sys: dict[str, int] = {}
    exact_crc_count = 0
    for it in items:
        f = it["rom"]["folder"]
        by_sys[f] = by_sys.get(f, 0) + 1
        if it["best_match_kind"] == "exact_crc":
            exact_crc_count += 1

    return {
        "catalog_size": len(catalog),
        "matched_games": len(items),
        "exact_crc_games": exact_crc_count,
        "by_folder": by_sys,
        "items": items,
    }


def download_and_apply_pobre_patch(
    translation_id: str,
    rom_path: Path,
    backup_root: Path,
    mode: str = "copy_ptbr",
) -> dict[str, Any]:
    """Download the official patch ZIP from cdn.romhackers.org and apply it cleanly to rom_path."""
    catalog = load_pobre_catalog()
    tr = next((t for t in catalog if t["id"] == translation_id), None)
    if not tr:
        raise ValueError(f"Translation not found: {translation_id}")

    req = urllib.request.Request(tr["download_url"], headers={"User-Agent": USER_AGENT})
    raw = urllib.request.urlopen(req, timeout=30).read()
    patches = extract_patches_from_upload(tr["patch_file"], raw)
    if not patches:
        raise ValueError(
            f"Archive {tr['patch_file']} did not contain a .ips or .bps patch "
            f"(may use .xdelta/.7z/.rar — download manually from {tr['page_url']})"
        )

    # Prefer unheadered / "sem cabecalho" / BPS patch when archive has multiple variants!
    def _patch_rank(item: tuple[str, bytes]) -> tuple[int, int, str]:
        name = item[0].lower()
        is_bps = 0 if name.endswith(".bps") else 1
        has_hdr_word = 1 if ("com cabec" in name or "headered" in name or "original" in name) else 0
        prefer_nohdr = 0 if ("sem cabec" in name or "noheader" in name or "unheader" in name or "[!]" in name) else 1
        return (is_bps, has_hdr_word, prefer_nohdr, name)

    patches.sort(key=_patch_rank)

    # Try patches in priority order; if BPS fails CRC on raw ROM, also try SNES 512B header fix!
    last_err = None
    for pname, pbytes in patches:
        try:
            pinfo = inspect_patch_bytes(pname, pbytes)
        except Exception as exc:
            last_err = str(exc)
            continue

        header_attempts: list[str | None] = [None]
        if tr["system_id"] == "snes":
            if tr.get("needs_header_hint") and pinfo["format"] != "bps":
                header_attempts = ["add_512", None, "strip_512"]
            else:
                header_attempts = [None, "strip_512", "add_512"]
        elif tr["system_id"] == "nes":
            header_attempts = [None, "strip_16"]

        for hfix in header_attempts:
            try:
                res = apply_patch_to_rom(
                    rom_path=rom_path,
                    patch_bytes=pbytes,
                    patch_name=pname,
                    backup_root=backup_root,
                    mode=mode,
                    header_fix=hfix,
                )
                res["translation"] = tr["title"]
                res["patch_used"] = pname
                res["header_fix"] = hfix
                return res
            except Exception as exc:
                last_err = str(exc)
                continue

    raise ValueError(f"Could not apply patch automatically: {last_err}")
