#!/usr/bin/env python3
"""
ra_sync.py — RetroAchievements Offline Sync & Studio Companion

Fetches real RetroAchievements trophy sets and your personal unlocked progress
from the official RetroAchievements Web API (https://retroachievements.org/API/)
when your Mac is online, caches them in `cache/ra_synced.json` (gitignored),
and recompiles `curator.sqlite3` + `curator_extra.cdb` for 100% offline display
on your R36HD handheld!

Usage:
  python3 ra_sync.py --user YOUR_RA_USER --api-key YOUR_RA_WEB_API_KEY --sync-sd
"""
from __future__ import annotations

import argparse
import json
import sys
import urllib.parse
import urllib.request
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent.parent
CACHE_DIR = BASE_DIR / "cache"
RA_CFG = CACHE_DIR / "ra_config.json"
RA_CACHE = CACHE_DIR / "ra_synced.json"
RA_API = "https://retroachievements.org/API"

# Well-known verified RetroAchievements Game IDs for flagship classics
KNOWN_RA_GAME_IDS: dict[str, int] = {
    "snes_chrono_trigger": 219,
    "snes_super_mario_world": 228,
    "snes_super_metroid": 402,
    "snes_zelda_alttp": 355,
    "snes_donkey_kong_country": 242,
    "snes_donkey_kong_country_2": 243,
    "snes_ff6": 300,
    "snes_street_fighter_2": 329,
    "snes_mega_man_x": 389,
    "snes_yoshis_island": 236,
    "snes_super_mario_kart": 258,
    "snes_top_gear": 1001,
    "sega_sonic_2": 1,
    "sega_sonic_3_knuckles": 2,
    "sega_streets_of_rage_2": 7,
    "sega_gunstar_heroes": 10,
    "sega_shining_force_2": 32,
    "sega_phantasy_star_4": 19,
    "gba_castlevania_aria": 788,
    "gba_metroid_fusion": 603,
    "gba_pokemon_emerald": 668,
    "gba_golden_sun": 514,
}


def ra_get_json(endpoint: str, params: dict) -> dict | list | None:
    qs = urllib.parse.urlencode(params)
    url = f"{RA_API}/{endpoint}?{qs}"
    req = urllib.request.Request(url, headers={"User-Agent": "CuratorOS-R36HD/1.0"})
    try:
        with urllib.request.urlopen(req, timeout=12) as resp:
            return json.loads(resp.read().decode("utf-8"))
    except Exception as e:
        print(f"[ra_sync] API error on {endpoint}: {e}", file=sys.stderr)
        return None


def sync_retroachievements(user: str, api_key: str, sync_sd: bool = False) -> dict:
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    sets: dict[str, list[dict]] = {}
    unlocks: dict[str, bool] = {}
    synced_games = 0

    for curator_id, ra_gid in KNOWN_RA_GAME_IDS.items():
        data = ra_get_json(
            "API_GetGameInfoAndUserProgress.php",
            {"u": user, "y": api_key, "g": ra_gid},
        )
        if not isinstance(data, dict) or not isinstance(data.get("Achievements"), dict):
            continue
        items = []
        for aid_str, ach in data["Achievements"].items():
            unlocked = bool(ach.get("DateEarned") or ach.get("DateEarnedHardcore"))
            if unlocked:
                unlocks[aid_str] = True
            items.append({
                "id": int(ach.get("ID", aid_str)),
                "title": str(ach.get("Title", "")),
                "description": str(ach.get("Description", "")),
                "points": int(ach.get("Points", 5)),
                "unlocked": unlocked,
            })
        items.sort(key=lambda x: (0 if x["unlocked"] else 1, x["points"], x["id"]))
        sets[curator_id] = items[:12]
        synced_games += 1
        print(f"  [RA] {curator_id}: {len(items)} achievements ({sum(1 for i in items if i['unlocked'])} unlocked)")

    payload = {"user": user, "sets": sets, "unlocks": unlocks}
    RA_CACHE.write_text(json.dumps(payload, indent=2, ensure_ascii=False), encoding="utf-8")

    # Rebuild SQLite + binary CDB immediately!
    from pipeline import curator_graph
    sp, cp, stats = curator_graph.build_sqlite_and_cdb(
        curator_graph.DEFAULT_CATALOG,
        curator_graph.DEFAULT_OUT_DIR,
        ra_unlocks={int(k): v for k, v in unlocks.items()},
        extra_ra_sets=sets,
    )
    if sync_sd and curator_graph.SD_CURATOR_DIR.exists():
        import shutil
        shutil.copy2(cp, curator_graph.SD_CURATOR_DIR / "curator_extra.cdb")

    return {"synced_games": synced_games, "unlocks": len(unlocks), "cdb_kb": stats["cdb_kb"]}


def main():
    from studio.env_config import atomic_write_text, load_api_key

    ap = argparse.ArgumentParser(description="Sync real RetroAchievements into Curator OS offline CDB")
    ap.add_argument("--user", help="RetroAchievements username")
    ap.add_argument("--key-file", default=None, help="Optional KEY=VALUE file containing RA_API_KEY=...")
    ap.add_argument("--save-config", action="store_true", help="Save credentials locally (0600) in cache/ra_config.json")
    ap.add_argument("--sync-sd", action="store_true", help="Copy updated curator_extra.cdb to SD root")
    args = ap.parse_args()

    user = args.user
    api_key = load_api_key("RA_API_KEY", key_file=args.key_file, required=False)
    if (not user or not api_key) and RA_CFG.exists():
        cfg = json.loads(RA_CFG.read_text("utf-8"))
        user = user or cfg.get("user")
        api_key = api_key or cfg.get("api_key")

    if not user or not api_key:
        print(
            "ERROR: Provide --user and set RA_API_KEY in environment or .env "
            "(never pass API keys on the command line).",
            file=sys.stderr,
        )
        sys.exit(1)

    if args.save_config:
        CACHE_DIR.mkdir(parents=True, exist_ok=True)
        atomic_write_text(RA_CFG, json.dumps({"user": user, "api_key": api_key}, indent=2), mode=0o600)

    res = sync_retroachievements(user, api_key, sync_sd=args.sync_sd)
    print(json.dumps(res, indent=2))


if __name__ == "__main__":
    main()
