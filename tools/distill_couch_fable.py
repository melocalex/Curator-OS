#!/usr/bin/env python3
"""
tools/distill_couch_fable.py — Claude Fable 5.2 Offline Knowledge Distillation
for Curator OS Co-Pilot (8.38M PLE TinyLM & offline pack).

Features:
  - Builds deterministic prompt specs keyed by stable hash(game_id, cat, lang, variant).
  - Supports `--mode probe` (20-item online check) and `--mode batch` (Anthropic Message Batches API).
  - Write-before-submit intent tracking + orphan batch recovery on resume in
    `cache/couch_fable_distill/distill.sqlite3` with cumulative spend cap (`--max-usd`).
"""
from __future__ import annotations

import argparse
import csv
import json
import random
import re
import sqlite3
import sys
import time
import unicodedata
import urllib.error
import urllib.request
import zlib
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from tools.dossier_pipeline.gemini_client import load_provider_api_key  # noqa: E402
from tools.batch_safety import (  # noqa: E402
    make_intent_id,
    reconcile_submitting_intents,
    stable_fable_pid,
    submit_with_intent,
)

CACHE_DIR = ROOT / "cache" / "couch_fable_distill"
CACHE_DIR.mkdir(parents=True, exist_ok=True)
DB_PATH = CACHE_DIR / "distill.sqlite3"
EXPORT_PATH = CACHE_DIR / "fable_distilled_pairs.jsonl"

ANTHROPIC_VERSION = "2023-06-01"
API_BASE = "https://api.anthropic.com/v1"

from studio.env_config import UNIFIED_PRICING_PER_M as _UPM  # noqa: E402

PRICING_STD = {
    m: {"in": v["input"], "out": v["output"], "cache_read": v["cached_input"], "cache_write": v["cache_write"]}
    for m, v in _UPM.items()
    if m.startswith("claude-")
}
PRICING_BATCH = {
    m: {"in": v["in"] * 0.5, "out": v["out"] * 0.5, "cache_read": v["cache_read"] * 0.5, "cache_write": v["cache_write"] * 0.5}
    for m, v in PRICING_STD.items()
}

SYSTEM_PROMPT = """You are writing training data for an offline 8M retro-gaming companion ("Amigo de Sofa" / "Couch Friend") running on a tiny handheld console (640x480 3-line speech bubble).

PERSONA:
- A funny, sharp, authentic gamer friend sitting on the couch right next to the player.
- Informal, witty, occasionally sarcastic, genuinely entertaining, hype when deserved, darkly funny on last-life/boss moments.
- For <PT> lines: real Brazilian gamer Portuguese (locadora, cartucho, zerar, amassar, ferrou, clutch, modo tryhard, apelao, trilha absurda, TecToy nostalgia when fitting). Use mild/medium profanity naturally ONLY when it lands a joke or panic moment (e.g. "caralho", "porra", "puta", "foda", "desgracado") — do NOT spam swearing on every single line! Mix dry wit, insider retro knowledge, hype, and teasing.
- For <EN> lines: natural funny gamer English (banger, cracked, lock in, cheating boss, pure nostalgia, clutch, wrecked, slaps, shadow realm). Mix dry humor, teasing, insider retro knowledge, and hype — not just generic profanity.
- NEVER use corporate/mascot/customer-service clichés: NEVER write "Eita", "Respira fundo", "Joga seguro", "Ajeita a postura", "Aplausos do sofa", "Modo sofa", "Voce consegue", "Take a deep breath", "Play it safe", "Great job!", "Well done!".

GAME-SPECIFIC KNOWLEDGE:
- Use your genuine retro gaming knowledge! If you recognize the game, boss, zone, composer, mechanic, or Brazilian history (Kraid, Ridley, Magus, Lavos, Top Gear Las Vegas music, Battletoads Turbo Tunnel, Sonic 0 rings, Monica/TecToy, Contra Konami code, Chrono Trigger, etc.), weave a quick, specific, punchy insider detail or joke into the line!
- Never invent fake facts about obscure games — for lesser-known titles, lean on the given hook/context, platform charm, genre banter, and punchy couch-friend energy.

HARD FORMAT RULES (STRICTLY ENFORCED):
1. Return ONLY numbered lines in exact format: `N|REACTION` (one line per input item, no intro, no markdown, no code fences, no extra blank lines).
2. Plain ASCII ONLY (no accents like a/e/i/o/u/c with diacritics, no emojis, no curly quotes, no `<` or `>`).
3. Length: 42 to 108 characters per reaction (MUST fit cleanly in 3 lines on a handheld screen!). Always finish as a complete sentence ending in `.`, `!`, or `?`.
4. ENTITY FIDELITY: ALWAYS include the exact game title OR exact boss/achievement/zone/target-game name verbatim (spelled identically to the input!) so the small student model learns exact copying. For `<ACH>` keep the exact achievement name in single quotes `'...'`. For `<NEXT>` mention BOTH the previous game and the recommended game naturally.
5. MAXIMUM VARIETY: Every single line in this batch MUST start with a DIFFERENT opening word/structure! Never start two lines the same way.
6. STRICT LANGUAGE PURITY: `<PT>` = 100% Brazilian Portuguese (only keep English proper game/boss/achievement titles verbatim when given). `<EN>` = 100% English (zero Portuguese words)."""


def to_clean_ascii(s: str, max_len: int = 128) -> str:
    if not s:
        return ""
    s = unicodedata.normalize("NFKD", str(s))
    s = "".join(ch for ch in s if not unicodedata.combining(ch))
    s = s.replace("\u2014", "-").replace("\u2013", "-").replace("\u201c", '"').replace("\u201d", '"')
    s = s.replace("\u2018", "'").replace("\u2019", "'").replace("\u2026", "...")
    s = re.sub(r"[^\x20-\x7e]", " ", s)
    s = re.sub(r"\s+", " ", s).strip()
    if len(s) > max_len:
        cut = s[:max_len].rsplit(" ", 1)[0]
        s = cut if len(cut) > 20 else s[:max_len]
    return s


def first_sentence(s: str, max_len: int = 80) -> str:
    s = to_clean_ascii(s, max_len * 2)
    if not s:
        return ""
    m = re.split(r"(?<=[.!?])\s+", s)
    cand = m[0] if m else s
    if len(cand) > max_len:
        cand = cand[:max_len].rsplit(" ", 1)[0].rstrip(",;:-")
    return cand.strip()


def load_catalog_and_sources():
    dossiers = json.loads((ROOT / "curator-data" / "deep_dossiers.json").read_text(encoding="utf-8", errors="ignore"))
    ra_ids = set()
    ra_compat_path = ROOT / "cache" / "ra_studio_compat.json"
    if ra_compat_path.exists():
        try:
            rc = json.loads(ra_compat_path.read_text(encoding="utf-8", errors="ignore"))
            for gid, info in (rc.get("games") or rc if isinstance(rc, dict) else {}).items():
                if isinstance(info, dict) and info.get("ra_game_id"):
                    ra_ids.add(gid)
        except Exception:
            pass

    secrets_pt, secrets_en = {}, {}
    sraw = json.loads((ROOT / "curator-data" / "secrets_legends.json").read_text(encoding="utf-8", errors="ignore"))
    for it in (sraw if isinstance(sraw, list) else []):
        if isinstance(it, dict) and it.get("game_id"):
            gid = it["game_id"]
            tp = first_sentence(it.get("text_pt") or "", 78)
            te = first_sentence(it.get("text_en") or "", 78)
            if tp:
                secrets_pt.setdefault(gid, []).append(tp)
            if te:
                secrets_en.setdefault(gid, []).append(te)

    voices_pt, voices_en = {}, {}
    vraw = json.loads((ROOT / "curator-data" / "community_insights.json").read_text(encoding="utf-8", errors="ignore"))
    for it in (vraw if isinstance(vraw, list) else vraw.get("insights", [])):
        if isinstance(it, dict) and it.get("game_id"):
            gid = it["game_id"]
            vp = first_sentence(it.get("summary_pt") or "", 78)
            ve = first_sentence(it.get("summary_en") or "", 78)
            if vp and len(vp) >= 20 and not vp.lower().startswith("comentario de jogador"):
                voices_pt.setdefault(gid, []).append(vp)
            if ve and len(ve) >= 20 and not ve.lower().startswith("player comment"):
                voices_en.setdefault(gid, []).append(ve)

    br_ids = set()
    br_path = ROOT / "curator-data" / "brazil_memory_shelf.json"
    if br_path.exists():
        try:
            braw = json.loads(br_path.read_text(encoding="utf-8", errors="ignore"))
            for it in (braw if isinstance(braw, list) else braw.get("items", [])):
                if isinstance(it, dict) and it.get("game_id"):
                    br_ids.add(it["game_id"])
        except Exception:
            pass

    games = []
    with open(ROOT / "curator-data" / "catalog.tsv", "r", encoding="utf-8", errors="ignore") as cf:
        for row in csv.DictReader(cf, delimiter="\t"):
            gid = (row.get("id") or "").strip()
            title = to_clean_ascii(row.get("title") or "", 44)
            plat = to_clean_ascii(row.get("platform") or "", 10).upper()
            if not gid or not title:
                continue
            dd = dossiers.get(gid) or {}
            # Priority score so top 1,500 flagship/classic/RA/BR games get 12 rich reactions!
            prio = 0
            if gid in ra_ids: prio += 30
            if gid in br_ids: prio += 25
            if gid in secrets_pt: prio += 20
            if gid in voices_pt: prio += 15
            if dd.get("why_pt"): prio += 10
            if dd.get("play_pt"): prio += 8
            if dd.get("audio_pt"): prio += 5
            if (row.get("tier") or "").strip() in ("1", "classic", "flagship"): prio += 20
            games.append({
                "id": gid,
                "title": title,
                "plat": plat or "RETRO",
                "year": (row.get("year") or "").strip(),
                "prio": prio,
                "hook_pt": first_sentence(dd.get("hook_pt") or row.get("hook_pt") or "", 78),
                "hook_en": first_sentence(dd.get("hook_en") or row.get("hook_en") or "", 78),
                "play_pt": first_sentence(dd.get("play_pt") or "", 78),
                "play_en": first_sentence(dd.get("play_en") or "", 78),
                "why_pt": first_sentence(dd.get("why_pt") or "", 78),
                "why_en": first_sentence(dd.get("why_en") or "", 78),
                "audio_pt": first_sentence(dd.get("audio_pt") or "", 78),
                "audio_en": first_sentence(dd.get("audio_en") or "", 78),
                "trivia_pt": first_sentence(dd.get("trivia_pt") or row.get("trivia_pt") or "", 78),
                "trivia_en": first_sentence(dd.get("trivia_en") or row.get("trivia_en") or "", 78),
                "secrets_pt": secrets_pt.get(gid) or [],
                "secrets_en": secrets_en.get(gid) or [],
                "voices_pt": voices_pt.get(gid) or [],
                "voices_en": voices_en.get(gid) or [],
            })

    games.sort(key=lambda g: (-g["prio"], g["id"]))

    # Real RetroAchievements unlocks
    ach_samples = []
    pdir = ROOT / "cache" / "ra_offline_cache" / "patches"
    if pdir.is_dir():
        pfiles = sorted(pdir.glob("*.json"))
        rng = random.Random(2026)
        rng.shuffle(pfiles)
        for pf in pfiles:
            try:
                pd = json.loads(pf.read_text(encoding="utf-8")).get("PatchData") or {}
                gt = to_clean_ascii(pd.get("Title") or "", 40)
                achs = [a for a in (pd.get("Achievements") or []) if a.get("Flags") == 3 and int(a.get("Points", 0)) > 0]
                for a in achs[:5]:
                    at = to_clean_ascii(a.get("Title") or "", 36)
                    if gt and at and "Warning" not in at and len(at) >= 3:
                        ach_samples.append((gt, at))
            except Exception:
                continue
            if len(ach_samples) >= 4200:
                break

    # Real graph-linked <NEXT> recommendations
    by_id = {g["id"]: g for g in games}
    rel_map = json.loads((ROOT / "curator-data" / "relations.json").read_text(encoding="utf-8", errors="ignore"))
    rel_pairs = []
    for src_id, edges in rel_map.items():
        g_src = by_id.get(src_id)
        if not g_src:
            continue
        for e in edges[:4]:
            g_dst = by_id.get(e.get("dst_id") or "")
            if g_dst and g_dst["id"] != g_src["id"]:
                rel_pairs.append((g_src, g_dst))
    rng = random.Random(2026)
    rng.shuffle(rel_pairs)
    return games, ach_samples[:4000], rel_pairs[:5500]


def load_rich_presence_lookups(patches_dir: Path | None = None) -> dict[str, dict[str, list[str]]]:
    """Extract real per-game Zone/Stage and Boss names from cached RA RichPresencePatch Lookup tables."""
    pdir = patches_dir or (ROOT / "cache" / "ra_offline_cache" / "patches")
    out: dict[str, dict[str, list[str]]] = {}
    if not pdir.is_dir():
        return out
    for fp in sorted(pdir.glob("*.json")):
        try:
            d = json.loads(fp.read_text(encoding="utf-8", errors="ignore"))
        except Exception:
            continue
        pd = d.get("PatchData") if isinstance(d, dict) else None
        if not isinstance(pd, dict):
            continue
        title = str(pd.get("Title") or "").strip()
        rp = str(pd.get("RichPresencePatch") or "")
        if not title or not rp:
            continue
        tkey = re.sub(r"[^a-z0-9]+", "", to_clean_ascii(title).lower())
        if not tkey:
            continue
        cur_kind: str | None = None
        zones: list[str] = []
        bosses: list[str] = []
        for raw_line in rp.splitlines():
            line = raw_line.strip()
            if line.startswith("Lookup:"):
                lname = line[7:].strip().lower()
                if any(k in lname for k in ("boss", "enemy", "foe")):
                    cur_kind = "boss"
                elif any(k in lname for k in ("level", "zone", "stage", "area", "world", "map", "room", "act", "track", "course")):
                    cur_kind = "zone"
                else:
                    cur_kind = None
                continue
            if line.startswith(("Format:", "Display:")):
                cur_kind = None
                continue
            if cur_kind and "=" in line:
                _, val = line.split("=", 1)
                val = to_clean_ascii(val.strip(), 44)
                if 3 <= len(val) <= 44 and val.lower() not in ("unknown", "none", "title", "menu", "demo", "n/a"):
                    if cur_kind == "boss" and val not in bosses:
                        bosses.append(val)
                    elif cur_kind == "zone" and val not in zones:
                        zones.append(val)
        if zones or bosses:
            slot = out.setdefault(tkey, {"zones": [], "bosses": []})
            for z in zones:
                if z not in slot["zones"]:
                    slot["zones"].append(z)
            for b in bosses:
                if b not in slot["bosses"]:
                    slot["bosses"].append(b)
    return out


def build_all_prompt_specs(patches_dir: Path | None = None) -> list[dict]:
    """Generate deterministic structured prompt specs using real RichPresence boss/zone names when available."""
    games, achs, rels = load_catalog_and_sources()
    rp_map = load_rich_presence_lookups(patches_dir)
    life_states = [
        "1 Life left", "Lives: 1", "Last Life!", "HP 12/180", "Low Energy",
        "0 Rings - 1 Life", "1UP remaining", "Critical HP", "1 Heart left",
    ]

    specs: list[dict] = []
    seen_pids: set[str] = set()

    def add(entity_key: str, cat: str, lang: str, prompt: str, refs: list[str], variant: int = 0):
        pid = stable_fable_pid(entity_key, cat, lang, variant)
        v = variant
        while pid in seen_pids:
            v += 1
            pid = stable_fable_pid(entity_key, cat, lang, v)
        seen_pids.add(pid)
        specs.append({
            "pid": pid,
            "game_id": entity_key,
            "cat": cat,
            "lang": lang,
            "prompt": prompt,
            "refs": refs,
            "variant": v,
        })

    # Per-game deterministic RNG & intrinsic flagship threshold (independent of catalog list order!)
    FLAGSHIP_SCORE_THRESHOLD = 45
    for g in games:
        gid = g.get("id") or f"{g['plat']}_{g['title']}"
        grng = random.Random(zlib.crc32(gid.encode("utf-8")) & 0xFFFFFFFF)
        title, plat = g["title"], g["plat"]
        tkey = re.sub(r"[^a-z0-9]+", "", to_clean_ascii(title).lower())
        rp_info = rp_map.get(tkey) or {"zones": [], "bosses": []}
        real_zones = rp_info["zones"]
        real_bosses = rp_info["bosses"]

        h_pt = g["hook_pt"] or g["play_pt"]
        h_en = g["hook_en"] or g["play_en"]
        extras_pt = [x for x in g["secrets_pt"] + g["voices_pt"] + [g["trivia_pt"], g["audio_pt"], g["why_pt"]] if x]
        extras_en = [x for x in g["secrets_en"] + g["voices_en"] + [g["trivia_en"], g["audio_en"], g["why_en"]] if x]
        is_flagship = int(g.get("score") or 0) >= FLAGSHIP_SCORE_THRESHOLD

        p_st_pt = f"<PT> {title} | {plat} | <START> | {h_pt} <OUT>" if h_pt else f"<PT> {title} | {plat} | <START> <OUT>"
        p_st_en = f"<EN> {title} | {plat} | <START> | {h_en} <OUT>" if h_en else f"<EN> {title} | {plat} | <START> <OUT>"

        if is_flagship:
            add(gid, "START", "PT", p_st_pt, [title], variant=0)
            add(gid, "START", "EN", p_st_en, [title], variant=0)

            ls1, ls2 = grng.sample(life_states, 2)
            add(gid, "LIFE", "PT", f"<PT> {title} | {plat} | <LIFE> | {ls1} <OUT>", [title, ls1], variant=0)
            add(gid, "LIFE", "EN", f"<EN> {title} | {plat} | <LIFE> | {ls2} <OUT>", [title, ls2], variant=0)

            # Only generate BOSS/ZONE pack entries when REAL game-specific RichPresencePatch strings exist!
            if real_bosses:
                bs1 = grng.choice(real_bosses)
                bs2 = grng.choice(real_bosses)
                add(gid, "BOSS", "PT", f"<PT> {title} | {plat} | <BOSS> | {bs1} <OUT>", [title, bs1], variant=0)
                add(gid, "BOSS", "EN", f"<EN> {title} | {plat} | <BOSS> | {bs2} <OUT>", [title, bs2], variant=0)

            if real_zones:
                z1 = grng.choice(real_zones)
                z2 = grng.choice(real_zones)
                add(gid, "ZONE", "PT", f"<PT> {title} | {plat} | <ZONE> | {z1} <OUT>", [title, z1], variant=0)
                add(gid, "ZONE", "EN", f"<EN> {title} | {plat} | <ZONE> | {z2} <OUT>", [title, z2], variant=0)

            ep = grng.choice(extras_pt) if extras_pt else ""
            ee = grng.choice(extras_en) if extras_en else ""
            add(gid, "QUIET", "PT", f"<PT> {title} | {plat} | <QUIET> | {ep} <OUT>" if ep else f"<PT> {title} | {plat} | <QUIET> <OUT>", [title], variant=0)
            add(gid, "QUIET", "EN", f"<EN> {title} | {plat} | <QUIET> | {ee} <OUT>" if ee else f"<EN> {title} | {plat} | <QUIET> <OUT>", [title], variant=0)
        else:
            mode = grng.randrange(5)
            if mode == 0 or (mode in (1, 2) and not real_bosses) or (mode == 3 and not real_zones):
                add(gid, "START", "PT", p_st_pt, [title], variant=0)
                add(gid, "START", "EN", p_st_en, [title], variant=0)
            elif mode == 1:
                ls = grng.choice(life_states)
                bs = grng.choice(real_bosses)
                add(gid, "LIFE", "PT", f"<PT> {title} | {plat} | <LIFE> | {ls} <OUT>", [title, ls], variant=0)
                add(gid, "BOSS", "EN", f"<EN> {title} | {plat} | <BOSS> | {bs} <OUT>", [title, bs], variant=0)
            elif mode == 2:
                bs = grng.choice(real_bosses)
                ls = grng.choice(life_states)
                add(gid, "BOSS", "PT", f"<PT> {title} | {plat} | <BOSS> | {bs} <OUT>", [title, bs], variant=0)
                add(gid, "LIFE", "EN", f"<EN> {title} | {plat} | <LIFE> | {ls} <OUT>", [title, ls], variant=0)
            elif mode == 3:
                z1 = grng.choice(real_zones)
                z2 = grng.choice(real_zones)
                add(gid, "ZONE", "PT", f"<PT> {title} | {plat} | <ZONE> | {z1} <OUT>", [title, z1], variant=0)
                add(gid, "ZONE", "EN", f"<EN> {title} | {plat} | <ZONE> | {z2} <OUT>", [title, z2], variant=0)
            else:
                ep = grng.choice(extras_pt) if extras_pt else ""
                ee = grng.choice(extras_en) if extras_en else ""
                add(gid, "QUIET", "PT", f"<PT> {title} | {plat} | <QUIET> | {ep} <OUT>" if ep else f"<PT> {title} | {plat} | <QUIET> <OUT>", [title], variant=0)
                add(gid, "QUIET", "EN", f"<EN> {title} | {plat} | <QUIET> | {ee} <OUT>" if ee else f"<EN> {title} | {plat} | <QUIET> <OUT>", [title], variant=0)

    for gt, at in achs[:3200]:
        ach_key = f"ach:{gt}:{at}"
        add(ach_key, "ACH", "PT", f"<PT> {gt} | RETRO | <ACH> | {at} <OUT>", [gt, at], variant=0)
        add(ach_key, "ACH", "EN", f"<EN> {gt} | RETRO | <ACH> | {at} <OUT>", [gt, at], variant=0)

    for g_src, g_dst in rels[:3500]:
        hp = g_dst["play_pt"] or g_dst["hook_pt"] or g_dst["why_pt"] or g_dst["plat"]
        he = g_dst["play_en"] or g_dst["hook_en"] or g_dst["why_en"] or g_dst["plat"]
        rel_key = f"rel:{g_src.get('id') or g_src['title']}:{g_dst.get('id') or g_dst['title']}"
        add(rel_key, "NEXT", "PT", f"<PT> {g_src['title']} -> {g_dst['title']} | {g_dst['plat']} | <NEXT> | {hp} <OUT>", [g_src["title"], g_dst["title"]], variant=0)
        add(rel_key, "NEXT", "EN", f"<EN> {g_src['title']} -> {g_dst['title']} | {g_dst['plat']} | <NEXT> | {he} <OUT>", [g_src["title"], g_dst["title"]], variant=0)

    return specs


def build_probe_specs() -> list[dict]:
    """20 iconic diverse prompts (PT-BR + EN across all 6 categories) for ~$0.04 Fable 5.2 taste test."""
    items = [
        ("START", "PT", "<PT> Super Mario World | SNES | <START> | A estreia de Yoshi e saidas secretas <OUT>", ["Super Mario World"]),
        ("START", "PT", "<PT> Top Gear | SNES | <START> | Corrida arcade lendaria das locadoras brasileiras <OUT>", ["Top Gear"]),
        ("START", "EN", "<EN> Streets of Rage 2 | SEGA | <START> | Iconic 16-bit beat em up with Yuzo Koshiro soundtrack <OUT>", ["Streets of Rage 2"]),
        ("START", "EN", "<EN> Super Metroid | SNES | <START> | Atmospheric sci-fi labyrinth that defined Metroidvania <OUT>", ["Super Metroid"]),
        ("LIFE",  "PT", "<PT> Sonic the Hedgehog | SEGA | <LIFE> | 1 Life left <OUT>", ["Sonic the Hedgehog", "1 Life"]),
        ("LIFE",  "PT", "<PT> Battletoads | NES | <LIFE> | Lives: 1 <OUT>", ["Battletoads"]),
        ("LIFE",  "EN", "<EN> Sonic the Hedgehog 2 | SEGA | <LIFE> | 0 Rings - 1 Life <OUT>", ["Sonic the Hedgehog 2"]),
        ("LIFE",  "EN", "<EN> Super Ghouls'n Ghosts | SNES | <LIFE> | Last Life! <OUT>", ["Super Ghouls'n Ghosts"]),
        ("BOSS",  "PT", "<PT> Super Metroid | SNES | <BOSS> | Fighting Kraid <OUT>", ["Kraid", "Super Metroid"]),
        ("BOSS",  "PT", "<PT> Chrono Trigger | SNES | <BOSS> | Fighting Magus <OUT>", ["Magus", "Chrono Trigger"]),
        ("BOSS",  "EN", "<EN> Super Metroid | SNES | <BOSS> | Fighting Ridley <OUT>", ["Ridley", "Super Metroid"]),
        ("BOSS",  "EN", "<EN> Final Fantasy VI | SNES | <BOSS> | Boss: Kefka <OUT>", ["Kefka", "Final Fantasy VI"]),
        ("ACH",   "PT", "<PT> Chrono Trigger | SNES | <ACH> | Meet Croco <OUT>", ["Meet Croco"]),
        ("ACH",   "PT", "<PT> Mega Man X | SNES | <ACH> | Hadouken Master <OUT>", ["Hadouken Master"]),
        ("ACH",   "EN", "<EN> Super Mario Bros. | NES | <ACH> | Shroooooms... <OUT>", ["Shroooooms"]),
        ("ACH",   "EN", "<EN> Castlevania: Aria of Sorrow | GBA | <ACH> | Soul Collector <OUT>", ["Soul Collector"]),
        ("QUIET", "PT", "<PT> Monica no Castelo do Dragao | SMS | <QUIET> | Adaptacao da TecToy de Wonder Boy no Brasil <OUT>", ["Monica"]),
        ("ZONE",  "EN", "<EN> Castlevania: Aria of Sorrow | GBA | <ZONE> | Clock Tower <OUT>", ["Clock Tower"]),
        ("NEXT",  "PT", "<PT> Streets of Rage 2 -> Road Rash II | SEGA | <NEXT> | Corrida de motos com porrada na estrada <OUT>", ["Streets of Rage 2", "Road Rash II"]),
        ("NEXT",  "EN", "<EN> Super Metroid -> Metroid Fusion | GBA | <NEXT> | Tense sci-fi exploration stalked by the deadly SA-X <OUT>", ["Super Metroid", "Metroid Fusion"]),
    ]
    return [
        {"pid": f"PRB{i+1:02d}", "cat": c, "lang": l, "prompt": p, "refs": r, "variant": 0}
        for i, (c, l, p, r) in enumerate(items)
    ]


def format_user_batch_prompt(chunk: list[dict]) -> str:
    lines = ["Write 1 hilarious, authentic, punchy couch-friend reaction (42-108 ASCII chars) for each item below. Format strictly as `N|REACTION`:"]
    for i, sp in enumerate(chunk, 1):
        vnote = " [ALT ANGLE]" if sp.get("variant", 0) > 0 else ""
        lines.append(f"{i}|{sp['prompt']}{vnote}")
    return "\n".join(lines)


def parse_batch_response(text: str, chunk: list[dict]) -> list[tuple[dict, str]]:
    out_map: dict[int, str] = {}
    for raw in text.splitlines():
        raw = raw.strip()
        if not raw or "|" not in raw:
            continue
        left, right = raw.split("|", 1)
        m = re.match(r"^\D*(\d+)\D*$", left.strip())
        if not m:
            continue
        idx = int(m.group(1))
        if 1 <= idx <= len(chunk) and idx not in out_map:
            cleaned = to_clean_ascii(right.strip().strip('"'), 128)
            cleaned = cleaned.replace("<", "").replace(">", "").strip()
            if len(cleaned) >= 24:
                out_map[idx] = cleaned
    return [(chunk[i - 1], out_map[i]) for i in sorted(out_map)]


def calc_cost(model: str, usage: dict, batch: bool) -> float:
    p = (PRICING_BATCH if batch else PRICING_STD).get(model, PRICING_BATCH["claude-fable-5-2"])
    tin = int(usage.get("input_tokens", 0))
    tout = int(usage.get("output_tokens", 0))
    tcr = int(usage.get("cache_read_input_tokens", 0))
    tcw = int(usage.get("cache_creation_input_tokens", 0))
    return (tin * p["in"] + tout * p["out"] + tcr * p["cache_read"] + tcw * p["cache_write"]) / 1e6


def api_request(method: str, path: str, api_key: str, payload: dict | None = None, timeout: int = 120) -> Any:
    url = path if path.startswith("http") else f"{API_BASE}{path}"
    data = json.dumps(payload).encode("utf-8") if payload is not None else None
    headers = {
        "x-api-key": api_key,
        "anthropic-version": ANTHROPIC_VERSION,
        "content-type": "application/json",
    }
    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            raw = resp.read().decode("utf-8", errors="replace")
            if path.endswith("/results") or "results" in url and "\n{" in raw:
                return raw
            try:
                return json.loads(raw)
            except json.JSONDecodeError:
                return raw
    except urllib.error.HTTPError as e:
        body = e.read().decode("utf-8", errors="replace")
        raise RuntimeError(f"HTTP {e.code} on {method} {url}: {body[:600]}") from e


def ensure_db(db_path: Path | None = None) -> sqlite3.Connection:
    conn = sqlite3.connect(db_path or DB_PATH)
    conn.row_factory = sqlite3.Row
    with conn:
        conn.execute("""
            CREATE TABLE IF NOT EXISTS batches (
                batch_id TEXT PRIMARY KEY,
                model TEXT NOT NULL,
                wave INTEGER NOT NULL,
                status TEXT NOT NULL,
                n_reqs INTEGER NOT NULL,
                n_items INTEGER NOT NULL,
                cost_usd REAL DEFAULT 0.0,
                est_cost_usd REAL DEFAULT 0.0,
                results_url TEXT,
                req_map_json TEXT NOT NULL,
                created_at REAL NOT NULL,
                updated_at REAL NOT NULL
            )
        """)
        cols = {r[1] for r in conn.execute("PRAGMA table_info(batches)").fetchall()}
        if "est_cost_usd" not in cols:
            conn.execute("ALTER TABLE batches ADD COLUMN est_cost_usd REAL DEFAULT 0.0")
        conn.execute("""
            CREATE TABLE IF NOT EXISTS distilled_pairs (
                pid TEXT PRIMARY KEY,
                cat TEXT NOT NULL,
                lang TEXT NOT NULL,
                prompt TEXT NOT NULL,
                response TEXT NOT NULL,
                model TEXT NOT NULL,
                batch_id TEXT NOT NULL
            )
        """)
    return conn


def effective_spend_usd(conn: sqlite3.Connection) -> float:
    """Cumulative confirmed spend PLUS in-flight/submitting estimated spend so budget cap is never overshot."""
    row = conn.execute(
        """
        SELECT
            COALESCE(SUM(cost_usd), 0.0) +
            COALESCE(SUM(CASE WHEN status IN ('submitting', 'in_progress') THEN COALESCE(est_cost_usd, 0.0) ELSE 0.0 END), 0.0)
        FROM batches
        """
    ).fetchone()
    return float(row[0] or 0.0) if row else 0.0


def migrate_legacy_pids(conn: sqlite3.Connection, specs: list[dict]) -> int:
    """Map legacy positional P000001 PIDs to stable hash PIDs via exact saved prompt text (zero double billing!)."""
    prompt_to_new_pid = {sp["prompt"]: sp["pid"] for sp in specs}
    rows = conn.execute("SELECT pid, prompt FROM distilled_pairs WHERE pid LIKE 'P%'").fetchall()
    migrated = 0
    with conn:
        for r in rows:
            new_pid = prompt_to_new_pid.get(r["prompt"])
            if new_pid and new_pid != r["pid"]:
                exists = conn.execute("SELECT 1 FROM distilled_pairs WHERE pid=?", (new_pid,)).fetchone()
                if not exists:
                    conn.execute("UPDATE distilled_pairs SET pid=? WHERE pid=?", (new_pid, r["pid"]))
                    migrated += 1
    return migrated


def run_probe(model: str, api_key: str) -> int:
    specs = build_probe_specs()
    payload = {
        "model": model,
        "max_tokens": 4096,
        "thinking": {"type": "adaptive"},
        "output_config": {"effort": "low"},
        "system": [{"type": "text", "text": SYSTEM_PROMPT, "cache_control": {"type": "ephemeral"}}],
        "messages": [{"role": "user", "content": format_user_batch_prompt(specs)}],
    }
    t0 = time.time()
    resp = api_request("POST", "/messages", api_key, payload, timeout=120)
    dt = time.time() - t0
    usage = resp.get("usage") or {}
    cost_std = calc_cost(model, usage, batch=False)
    cost_batch_equiv = calc_cost(model, usage, batch=True)
    text = "".join(b.get("text", "") for b in resp.get("content", []) if b.get("type") == "text")
    parsed = parse_batch_response(text, specs)

    print(f"=== PROBE OK: {model} in {dt:.1f}s | parsed {len(parsed)}/{len(specs)} ===")
    print(f"Usage: {usage} | std_cost=${cost_std:.4f} | batch_equiv=${cost_batch_equiv:.4f}")
    out_per_item = usage.get("output_tokens", 0) / max(1, len(parsed))
    est_65k_out_usd = (65000 * out_per_item / 1e6) * PRICING_BATCH[model]["out"]
    print(f"Avg output tokens/reaction: {out_per_item:.1f} -> Est. 65k Batch output cost: ~${est_65k_out_usd:.2f}\n")
    for sp, react in parsed:
        print(f"  [{sp['cat']:5s} {sp['lang']}] ({len(react):3d}c) {react}")
    (CACHE_DIR / "probe_output.json").write_text(
        json.dumps({"model": model, "usage": usage, "cost_std": cost_std, "pairs": [(s["prompt"], r) for s, r in parsed]}, indent=2),
        encoding="utf-8",
    )
    return 0


def ingest_batch_results(conn: sqlite3.Connection, row: sqlite3.Row, api_key: str) -> tuple[int, float]:
    bid = row["batch_id"]
    model = row["model"]
    req_map: dict[str, list[dict]] = json.loads(row["req_map_json"])
    results_url = row["results_url"]
    if not results_url:
        info = api_request("GET", f"/messages/batches/{bid}", api_key)
        results_url = info.get("results_url")
    if not results_url:
        return 0, 0.0

    raw_jsonl = api_request("GET", results_url, api_key, timeout=300)
    added = 0
    batch_cost = 0.0
    to_insert = []
    for line in raw_jsonl.splitlines():
        line = line.strip()
        if not line:
            continue
        obj = json.loads(line)
        cid = obj.get("custom_id")
        res = obj.get("result") or {}
        if res.get("type") != "succeeded":
            err_usage = (res.get("error") or {}).get("usage") or (res.get("message") or {}).get("usage") or {}
            if err_usage:
                batch_cost += calc_cost(model, err_usage, batch=True)
            continue
        msg = res.get("message") or {}
        usage = msg.get("usage") or {}
        batch_cost += calc_cost(model, usage, batch=True)
        text = "".join(b.get("text", "") for b in msg.get("content", []) if b.get("type") == "text")
        chunk = req_map.get(cid) or []
        for sp, react in parse_batch_response(text, chunk):
            to_insert.append((sp["pid"], sp["cat"], sp["lang"], sp["prompt"], react, model, bid))

    with conn:
        conn.executemany(
            "INSERT OR REPLACE INTO distilled_pairs (pid, cat, lang, prompt, response, model, batch_id) VALUES (?, ?, ?, ?, ?, ?, ?)",
            to_insert,
        )
        conn.execute(
            "UPDATE batches SET status='ingested', cost_usd=?, results_url=?, updated_at=? WHERE batch_id=?",
            (batch_cost, results_url, time.time(), bid),
        )
    added = len(to_insert)
    return added, batch_cost


def export_jsonl(conn: sqlite3.Connection) -> int:
    rows = conn.execute("SELECT pid, cat, lang, prompt, response, model FROM distilled_pairs ORDER BY pid").fetchall()
    with open(EXPORT_PATH, "w", encoding="utf-8") as f:
        for r in rows:
            f.write(json.dumps(dict(r), ensure_ascii=False) + "\n")
    return len(rows)


def run_batch(
    model: str,
    api_key: str,
    max_usd: float,
    items_per_req: int,
    reqs_per_wave: int,
    *,
    conn: sqlite3.Connection | None = None,
    specs: list[dict] | None = None,
    poll_sleep_sec: float = 30.0,
) -> int:
    conn = conn or ensure_db()
    specs = specs if specs is not None else build_all_prompt_specs()
    migrated = migrate_legacy_pids(conn, specs)
    if migrated:
        print(f"Migrated {migrated} legacy positional PIDs to deterministic hash PIDs.", flush=True)
    print(f"Total target prompt specs: {len(specs)} (max_usd=${max_usd:.2f}, model={model})", flush=True)

    # 0. Reconcile any 'submitting' intent rows left by a prior crash between POST and DB commit!
    def reconcile_orphans() -> None:
        sub_rows = conn.execute("SELECT batch_id, n_reqs, created_at FROM batches WHERE status='submitting'").fetchall()
        if not sub_rows:
            return
        tracked = {
            r[0]
            for r in conn.execute("SELECT batch_id FROM batches WHERE status != 'submitting'").fetchall()
        }
        intents = [
            {"intent_id": r["batch_id"], "n_reqs": r["n_reqs"], "created_at": r["created_at"]}
            for r in sub_rows
        ]
        res = reconcile_submitting_intents(
            intents,
            list_remote_batches=lambda: (api_request("GET", "/messages/batches?limit=50", api_key) or {}).get("data", []),
            tracked_batch_ids=tracked,
            adopt_intent=lambda iid, rid: conn.execute(
                "UPDATE batches SET batch_id=?, status='in_progress', updated_at=? WHERE batch_id=?",
                (rid, time.time(), iid),
            ),
            abandon_intent=lambda iid: conn.execute(
                "UPDATE batches SET status='failed', updated_at=? WHERE batch_id=?",
                (time.time(), iid),
            ),
        )
        conn.commit()
        if res["adopted"] or res["abandoned"]:
            print(f"[RECOVERY] Reconciled interrupted intents: {res}", flush=True)

    # 1. First recover orphans, then poll & ingest ANY existing open/ended batches (zero duplicate billing!)
    def poll_open_batches() -> float:
        reconcile_orphans()
        while True:
            open_rows = conn.execute("SELECT * FROM batches WHERE status NOT IN ('ingested', 'failed', 'canceled')").fetchall()
            if not open_rows:
                break
            any_in_progress = False
            for r in open_rows:
                bid = r["batch_id"]
                info = api_request("GET", f"/messages/batches/{bid}", api_key)
                st = info.get("processing_status", "in_progress")
                rc = info.get("request_counts") or {}
                if st == "ended":
                    with conn:
                        conn.execute(
                            "UPDATE batches SET status='ended', results_url=?, updated_at=? WHERE batch_id=?",
                            (info.get("results_url"), time.time(), bid),
                        )
                    r_fresh = conn.execute("SELECT * FROM batches WHERE batch_id=?", (bid,)).fetchone()
                    added, bcost = ingest_batch_results(conn, r_fresh, api_key)
                    tot_cost = effective_spend_usd(conn)
                    tot_pairs = conn.execute("SELECT COUNT(*) FROM distilled_pairs").fetchone()[0]
                    print(f"[INGESTED {bid}] +{added} pairs | batch=${bcost:.2f} | total=${tot_cost:.2f} | total_pairs={tot_pairs}", flush=True)
                else:
                    any_in_progress = True
                    print(f"[POLL {bid}] status={st} counts={rc}", flush=True)
            if any_in_progress and poll_sleep_sec > 0:
                time.sleep(poll_sleep_sec)
        return effective_spend_usd(conn)

    spent = poll_open_batches()
    done_pids = {r[0] for r in conn.execute("SELECT pid FROM distilled_pairs").fetchall()}
    done_prompts = {r[0] for r in conn.execute("SELECT prompt FROM distilled_pairs").fetchall()}
    remaining = [sp for sp in specs if sp["pid"] not in done_pids and sp["prompt"] not in done_prompts]
    print(f"Already completed: {len(done_pids)} | Remaining: {len(remaining)} | Spent so far: ${spent:.2f}", flush=True)

    if not remaining:
        n_exp = export_jsonl(conn)
        print(f"ALL DONE! Exported {n_exp} Fable-distilled pairs -> {EXPORT_PATH}", flush=True)
        return 0

    req_chunks = [remaining[i : i + items_per_req] for i in range(0, len(remaining), items_per_req)]
    wave_num = int(conn.execute("SELECT COALESCE(MAX(wave), 0) FROM batches").fetchone()[0])

    for wi in range(0, len(req_chunks), reqs_per_wave):
        spent = effective_spend_usd(conn)
        if spent >= max_usd:
            print(f"BUDGET CAP REACHED (${spent:.2f} >= ${max_usd:.2f}) — stopping cleanly!", flush=True)
            break
        wave_num += 1
        wave_chunks = req_chunks[wi : wi + reqs_per_wave]
        requests_payload = []
        req_map: dict[str, list[dict]] = {}
        for rj, chunk in enumerate(wave_chunks):
            cid = f"w{wave_num:02d}_r{rj:04d}"
            req_map[cid] = chunk
            requests_payload.append({
                "custom_id": cid,
                "params": {
                    "model": model,
                    "max_tokens": max(3400, len(chunk) * 140),
                    "thinking": {"type": "adaptive"},
                    "output_config": {"effort": "low"},
                    "system": [{"type": "text", "text": SYSTEM_PROMPT, "cache_control": {"type": "ephemeral"}}],
                    "messages": [{"role": "user", "content": format_user_batch_prompt(chunk)}],
                },
            })

        n_items_wave = sum(len(c) for c in wave_chunks)
        est_wave_usd = round((n_items_wave / 1000.0) * 2.40, 4)
        print(f"[SUBMIT Wave {wave_num}] {len(requests_payload)} batch reqs ({n_items_wave} reactions, est=${est_wave_usd:.2f}) to {model}...", flush=True)

        intent_id = make_intent_id(f"fable_w{wave_num:02d}")
        now_ts = time.time()

        def _record_intent(iid: str) -> None:
            with conn:
                conn.execute(
                    "INSERT INTO batches (batch_id, model, wave, status, n_reqs, n_items, cost_usd, est_cost_usd, results_url, req_map_json, created_at, updated_at) "
                    "VALUES (?, ?, ?, 'submitting', ?, ?, 0.0, ?, NULL, ?, ?, ?)",
                    (iid, model, wave_num, len(requests_payload), n_items_wave, est_wave_usd, json.dumps(req_map), now_ts, now_ts),
                )

        def _finalize_intent(iid: str, real_bid: str) -> None:
            with conn:
                conn.execute(
                    "UPDATE batches SET batch_id=?, status='in_progress', updated_at=? WHERE batch_id=?",
                    (real_bid, time.time(), iid),
                )

        bid = submit_with_intent(
            intent_id=intent_id,
            record_intent=_record_intent,
            submit_remote=lambda: str(api_request("POST", "/messages/batches", api_key, {"requests": requests_payload}, timeout=180)["id"]),
            finalize_intent=_finalize_intent,
        )
        print(f"[SUBMITTED Wave {wave_num}] batch_id={bid}", flush=True)
        poll_open_batches()

    n_exp = export_jsonl(conn)
    tot_cost = effective_spend_usd(conn)
    print(f"=== DISTILLATION COMPLETE: {n_exp} Fable 5.2 pairs | total_cost=${tot_cost:.2f} | file={EXPORT_PATH} ===", flush=True)
    return 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--mode", choices=["probe", "batch", "export"], default="probe")
    ap.add_argument("--model", default="claude-fable-5-2")
    ap.add_argument("--max-usd", type=float, default=88.0)
    ap.add_argument("--items-per-req", type=int, default=25)
    ap.add_argument("--reqs-per-wave", type=int, default=470)
    args = ap.parse_args()

    api_key = load_provider_api_key("anthropic")
    if not api_key and args.mode != "export":
        print("ERROR: Missing ANTHROPIC_API_KEY", file=sys.stderr)
        return 1

    if args.mode == "probe":
        return run_probe(args.model, api_key)
    elif args.mode == "batch":
        return run_batch(args.model, api_key, args.max_usd, args.items_per_req, args.reqs_per_wave)
    else:
        conn = ensure_db()
        n = export_jsonl(conn)
        print(f"Exported {n} pairs -> {EXPORT_PATH}")
        return 0


if __name__ == "__main__":
    raise SystemExit(main())
