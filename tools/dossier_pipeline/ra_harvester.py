#!/usr/bin/env python3
"""
tools/dossier_pipeline/ra_harvester.py — Rate-Limited RetroAchievements Catalog & Player Review Harvester

Strictly enforces RetroAchievements API limits:
  - Rate limit: 1 request / second (min 1.05s gap), max 60 requests / minute (sliding window)
  - Concurrency: 1 (strictly single-threaded)
  - HTTP 429: honors Retry-After header + exponential fallback
  - Catalog cache TTL: 7 days (10 total requests cover all 9 retro consoles!)
  - Achievements & comments cache: persistent SQLite (`cache/retroachievements.sqlite3`, git-ignored)
  - Security: NEVER logs, prints, or commits the API key (reads `RA_API_KEY` env or `--key-file`).
"""
from __future__ import annotations

import argparse
import csv
import json
import os
import re
import sqlite3
import subprocess
import sys
import time
import urllib.error
import urllib.request
from collections import deque
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO))
from pipeline.curator_store_v3 import norm_ascii

DATA = REPO / "curator-data"
DB_PATH = REPO / "cache" / "retroachievements.sqlite3"
CATALOG_TTL_SEC = 7 * 86400  # 7 days

# Exact RetroAchievements Console IDs for Curator OS's 9 retro consoles
PLAT_TO_RA_CONSOLES: dict[str, list[int]] = {
    "sega": [1],       # Genesis/Mega Drive
    "snes": [3],       # SNES/Super Famicom
    "gb":   [4, 6],    # Game Boy + Game Boy Color
    "gba":  [5],       # Game Boy Advance
    "nes":  [7],       # NES/Famicom
    "32x":  [10],      # Sega 32X
    "SMS":  [11],      # Master System
    "ngpc": [14],      # Neo Geo Pocket / Color
    "gg":   [15],      # Game Gear
}

# Filter out RetroAchievements achievement-set meta chatter so only genuine game impressions survive!
_RA_META_RE = re.compile(
    r"(?i)\b(cheevo|cheevos|achiev|set\b|sets\b|ticket|tickets|mastered|mastery|beaten|"
    r"leaderboard|hash|hashes|subset|badge|dev|developer|maintainer|points\b|pts\b|"
    r"broken|bugged|glitched|missable|hardcore|softcore|retroarch|emulator|core\b|"
    r"patch|romhack|hack|revision|version|trigger|popped|popping|unlock|unlocked|"
    r"thanks|thank you|nice job|great job|good job|awesome set|fun set|great set|"
    r"guide|forum|claim|claimed|approved|promoted|demoted|unwelcome|welcome|"
    r"can't wait for|cant wait for|waiting for|when will|please add|add cheevos|"
    r"this set|the set|first!|second!|bump)\b"
)


def load_ra_key(key_file: str) -> str:
    env_k = (os.environ.get("RA_API_KEY") or "").strip()
    if env_k:
        return env_k
    p = Path(key_file)
    if not p.is_file():
        return ""
    if p.suffix.lower() == ".rtf":
        txt = subprocess.check_output(["textutil", "-convert", "txt", "-stdout", str(p)], text=True)
    else:
        txt = p.read_text("utf-8", errors="ignore")
    lines = [l.strip() for l in txt.splitlines() if l.strip()]
    for i, l in enumerate(lines):
        if any(w in l.lower() for w in ("retroach", "retro_ach", "ra_api_key", "retroachiev")):
            if "=" in l or ":" in l:
                val = re.split(r"[:=]", l, 1)[1].strip()
                if len(val) >= 16:
                    return val
            if i + 1 < len(lines) and len(lines[i + 1].strip()) >= 16:
                return lines[i + 1].strip()
    return ""


class StrictRateLimiter:
    """Strictly enforces concurrency=1, <=1 req/s, <=60 req/min, and HTTP 429 Retry-After."""

    def __init__(self, min_interval: float = 1.05, max_per_min: int = 60) -> None:
        self.min_interval = min_interval
        self.max_per_min = max_per_min
        self.last_ts = 0.0
        self.win: deque[float] = deque()

    def wait_slot(self) -> None:
        now = time.monotonic()
        # 1. Enforce 1 req/s
        gap = now - self.last_ts
        if gap < self.min_interval:
            time.sleep(self.min_interval - gap)
            now = time.monotonic()
        # 2. Enforce <=60 req/min sliding window
        while self.win and (now - self.win[0]) >= 60.0:
            self.win.popleft()
        if len(self.win) >= self.max_per_min:
            sleep_for = 60.05 - (now - self.win[0])
            if sleep_for > 0:
                time.sleep(sleep_for)
            now = time.monotonic()
            while self.win and (now - self.win[0]) >= 60.0:
                self.win.popleft()
        self.last_ts = now
        self.win.append(now)

    def fetch_json(self, url: str, retries: int = 4) -> Any:
        for attempt in range(retries):
            self.wait_slot()
            req = urllib.request.Request(url, headers={"User-Agent": "CuratorOS/7.2"})
            try:
                with urllib.request.urlopen(req, timeout=25) as resp:
                    return json.loads(resp.read().decode("utf-8"))
            except urllib.error.HTTPError as e:
                if e.code == 429:
                    ra_hdr = e.headers.get("Retry-After")
                    wait_s = float(ra_hdr) if (ra_hdr and ra_hdr.isdigit()) else min(60.0, 5.0 * (2 ** attempt))
                    print(f"  [429] Honoring Retry-After={wait_s:.1f}s...", flush=True)
                    time.sleep(wait_s + 0.5)
                    continue
                if e.code in (500, 502, 503, 504) and attempt + 1 < retries:
                    time.sleep(3.0 * (attempt + 1))
                    continue
                raise
        raise RuntimeError(f"Failed after {retries} retries")


def init_db() -> sqlite3.Connection:
    DB_PATH.parent.mkdir(parents=True, exist_ok=True)
    con = sqlite3.connect(str(DB_PATH))
    con.executescript("""
    CREATE TABLE IF NOT EXISTS ra_console_cache (
        console_id INTEGER PRIMARY KEY,
        fetched_at REAL NOT NULL,
        games_json TEXT NOT NULL
    );
    CREATE TABLE IF NOT EXISTS ra_games (
        ra_id INTEGER PRIMARY KEY,
        console_id INTEGER NOT NULL,
        title TEXT NOT NULL,
        norm_title TEXT NOT NULL,
        num_achievements INTEGER DEFAULT 0,
        points INTEGER DEFAULT 0,
        players_total INTEGER DEFAULT -1,
        players_hardcore INTEGER DEFAULT -1,
        developer TEXT DEFAULT '',
        publisher TEXT DEFAULT '',
        genre TEXT DEFAULT '',
        released TEXT DEFAULT '',
        image_boxart TEXT DEFAULT '',
        ext_fetched_at REAL DEFAULT 0,
        comments_fetched_at REAL DEFAULT 0
    );
    CREATE INDEX IF NOT EXISTS idx_ra_norm ON ra_games(console_id, norm_title);
    CREATE TABLE IF NOT EXISTS ra_comments (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        ra_id INTEGER NOT NULL,
        user_name TEXT NOT NULL,
        submitted TEXT DEFAULT '',
        comment_text TEXT NOT NULL,
        is_game_review INTEGER DEFAULT 0,
        UNIQUE(ra_id, user_name, submitted)
    );
    CREATE TABLE IF NOT EXISTS catalog_to_ra (
        game_id TEXT PRIMARY KEY,
        ra_id INTEGER NOT NULL,
        match_type TEXT NOT NULL
    );
    """)
    con.commit()
    return con


def norm_title_key(s: str) -> str:
    s = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", s or "")
    s = norm_ascii(s).lower()
    s = s.replace("&", " and ").replace("'", "").replace("-", " ")
    s = re.sub(r"[^a-z0-9]+", " ", s).strip()
    return s


def is_genuine_game_review(txt: str) -> bool:
    s = re.sub(r"\s+", " ", (txt or "").strip())
    if len(s) < 65 or len(s.split()) < 12:
        return False
    if "http://" in s or "https://" in s:
        return False
    if _RA_META_RE.search(s):
        return False
    return True


def sync_console_catalogs(con: sqlite3.Connection, lim: StrictRateLimiter, api_key: str) -> None:
    all_cids = sorted({cid for lst in PLAT_TO_RA_CONSOLES.values() for cid in lst})
    now = time.time()
    for cid in all_cids:
        row = con.execute("SELECT fetched_at FROM ra_console_cache WHERE console_id=?", (cid,)).fetchone()
        if row and (now - float(row[0])) < CATALOG_TTL_SEC:
            continue
        url = f"https://retroachievements.org/API/API_GetGameList.php?i={cid}&f=1&y={api_key}"
        games = lim.fetch_json(url)
        con.execute(
            "INSERT OR REPLACE INTO ra_console_cache (console_id, fetched_at, games_json) VALUES (?, ?, ?)",
            (cid, now, json.dumps(games)),
        )
        for g in games:
            ra_id = int(g["ID"])
            ttl = str(g.get("Title") or "")
            con.execute(
                """INSERT INTO ra_games (ra_id, console_id, title, norm_title, num_achievements, points)
                   VALUES (?, ?, ?, ?, ?, ?)
                   ON CONFLICT(ra_id) DO UPDATE SET
                     title=excluded.title, norm_title=excluded.norm_title,
                     num_achievements=excluded.num_achievements, points=excluded.points""",
                (ra_id, cid, ttl, norm_title_key(ttl), int(g.get("NumAchievements") or 0), int(g.get("Points") or 0)),
            )
        con.commit()
        print(f"  [RA catalog] console {cid}: {len(games)} games cached (7-day TTL)", flush=True)


def match_catalog(con: sqlite3.Connection) -> dict[str, int]:
    rows = list(csv.DictReader((DATA / "catalog.tsv").open(encoding="utf-8", errors="ignore"), delimiter="\t"))
    ra_by_cn: dict[tuple[int, str], int] = {}
    for ra_id, cid, nt, nach in con.execute("SELECT ra_id, console_id, norm_title, num_achievements FROM ra_games ORDER BY num_achievements DESC"):
        ra_by_cn.setdefault((cid, nt), ra_id)

    matched: dict[str, int] = {}
    for r in rows:
        plat = r["platform"]
        if plat not in PLAT_TO_RA_CONSOLES:
            continue
        tk = norm_title_key(r["title"])
        cands = [tk]
        if tk.startswith("the "):
            cands.append(tk[4:] + " the")
        found = None
        for cid in PLAT_TO_RA_CONSOLES[plat]:
            for ck in cands:
                if (cid, ck) in ra_by_cn:
                    found = ra_by_cn[(cid, ck)]
                    break
            if found:
                break
        if found:
            matched[r["id"]] = found
            con.execute("INSERT OR REPLACE INTO catalog_to_ra (game_id, ra_id, match_type) VALUES (?, ?, ?)", (r["id"], found, "exact"))
    con.commit()
    print(f"Matched {len(matched)} / {len(rows)} Curator OS games to exact RetroAchievements IDs!", flush=True)
    return matched


def harvest_games(con: sqlite3.Connection, lim: StrictRateLimiter, api_key: str, game_ids: list[str], max_games: int) -> None:
    done = 0
    reviews_kept = 0
    for gid in game_ids:
        if done >= max_games:
            break
        row = con.execute("SELECT ra_id FROM catalog_to_ra WHERE game_id=?", (gid,)).fetchone()
        if not row:
            continue
        ra_id = int(row[0])
        st = con.execute("SELECT ext_fetched_at, comments_fetched_at FROM ra_games WHERE ra_id=?", (ra_id,)).fetchone()
        if st and float(st[0] or 0) > 0 and float(st[1] or 0) > 0:
            continue

        now = time.time()
        # 1. Fetch extended metadata + real distinct player counts
        if not st or float(st[0] or 0) == 0:
            ext = lim.fetch_json(f"https://retroachievements.org/API/API_GetGameExtended.php?i={ra_id}&y={api_key}")
            con.execute(
                """UPDATE ra_games SET players_total=?, players_hardcore=?, developer=?, publisher=?,
                   genre=?, released=?, image_boxart=?, ext_fetched_at=? WHERE ra_id=?""",
                (
                    int(ext.get("NumDistinctPlayers") or 0),
                    int(ext.get("NumDistinctPlayersHardcore") or 0),
                    str(ext.get("Developer") or ""),
                    str(ext.get("Publisher") or ""),
                    str(ext.get("Genre") or ""),
                    str(ext.get("Released") or ""),
                    str(ext.get("ImageBoxArt") or ""),
                    now,
                    ra_id,
                ),
            )
            con.commit()

        # 2. Fetch game wall comments & filter genuine game reviews
        if not st or float(st[1] or 0) == 0:
            cm = lim.fetch_json(f"https://retroachievements.org/API/API_GetComments.php?t=1&i={ra_id}&y={api_key}")
            kept_here = 0
            for c in cm.get("Results") or []:
                txt = str(c.get("CommentText") or "").strip()
                usr = str(c.get("User") or "")
                sub = str(c.get("Submitted") or "")
                is_rev = 1 if is_genuine_game_review(txt) else 0
                if is_rev:
                    kept_here += 1
                    reviews_kept += 1
                con.execute(
                    """INSERT OR IGNORE INTO ra_comments (ra_id, user_name, submitted, comment_text, is_game_review)
                       VALUES (?, ?, ?, ?, ?)""",
                    (ra_id, usr, sub, txt, is_rev),
                )
            con.execute("UPDATE ra_games SET comments_fetched_at=? WHERE ra_id=?", (now, ra_id))
            con.commit()
            print(f"  [{done + 1}/{max_games}] {gid} (RA#{ra_id}): {len(cm.get('Results') or [])} comments -> {kept_here} genuine game reviews", flush=True)
        done += 1
    print(f"RA harvest batch complete: {done} games fetched, {reviews_kept} genuine game reviews extracted!", flush=True)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--key-file", default=str(Path.home() / "Desktop" / "keys" / "gemini.rtf"))
    ap.add_argument("--catalog-only", action="store_true")
    ap.add_argument("--max-games", type=int, default=30)
    ap.add_argument("--games", nargs="*", default=[])
    args = ap.parse_args()

    api_key = load_ra_key(args.key_file)
    if not api_key:
        print("ERROR: RetroAchievements API key not found in RA_API_KEY or --key-file", file=sys.stderr)
        return 1

    con = init_db()
    lim = StrictRateLimiter(min_interval=1.05, max_per_min=60)
    sync_console_catalogs(con, lim, api_key)
    matched = match_catalog(con)
    if args.catalog_only:
        return 0

    if args.games:
        target_ids = list(args.games)
    else:
        # Prioritize flagship classics + Discovery Vault / Forgotten Masterpieces!
        rad = json.loads((DATA / "hidden_gems_radar.json").read_text("utf-8"))
        priority = [
            "snes_breath_of_fire_ii", "gba_breath_of_fire_ii", "snes_breath_of_fire",
            "snes_chrono_trigger", "nes_metal_storm", "sega_arcus_odyssey",
            "sega_streets_of_rage_2", "sega_alien_soldier", "snes_earthbound",
            "gba_golden_sun", "gba_golden_sun_the_lost_age", "gba_fzero_mv",
            "snes_super_metroid", "snes_zelda_alttp", "snes_top_gear",
        ]
        for it in rad.get("items") or []:
            gid = it.get("game_id")
            if gid and gid not in priority:
                priority.append(gid)
        target_ids = [g for g in priority if g in matched]

    harvest_games(con, lim, api_key, target_ids, args.max_games)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
