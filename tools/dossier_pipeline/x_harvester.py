"""
Resumable, Cost-Tracked X (Twitter) API v2 Retro Gaming Harvester for Curator OS.

Extracts multi-category real human community content in ONE single API search per game:
  1. `player_opinion`  — Real attributed player takes (PT-BR & EN, @handle, date, likes, permalink)
  2. `brazil_memory`   — Real Brazilian retro memories (TecToy, Playtronic, locadoras, PT-BR)
  3. `dev_trivia`      — Preservationist / historian / developer threads & behind-the-scenes facts
  4. `tip_secret`      — Community-reported tips, secrets, glitches, speedrun tech (tagged REPORTED)
  5. `version_compare` — Cross-platform comparisons (SNES vs Mega Drive, GB vs NES, etc.)

Safety & persistence:
  - Resumable SQLite state (`x_jobs`, `x_posts`): stop anytime, resume from any `--game-id` or `--start-after`.
  - Strict `--max-usd` cap & RPM rate limiting.
  - Auto-detects whether the app has Full-Archive (`search/all`) or Recent (`search/recent`) access.
  - NEVER prints, logs, or commits Bearer Tokens (reads from env `X_BEARER_TOKEN` or local key file).
  - Keeps all harvested X data in gitignored `cache/x_harvester/` (NEVER committed to git).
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
import urllib.parse
import urllib.request
from pathlib import Path
from typing import Any

from .identity import PLAT_DISPLAY, normalize_platform, utc_now_iso

X_API_BASE = "https://api.x.com/2"
# X pay-per-use reference rate: ~$5.00 / 1,000 posts read (~$0.005 / post)
DEFAULT_USD_PER_POST = 0.005

PLAT_SEARCH_TERMS: dict[str, str] = {
    "snes": '(SNES OR "Super Nintendo" OR "Super Famicom")',
    "sega": '("Mega Drive" OR "Sega Genesis" OR Genesis)',
    "gba": '(GBA OR "Game Boy Advance")',
    "gb": '("Game Boy" OR GBC)',
    "SMS": '("Master System" OR TecToy)',
    "gg": '"Game Gear"',
    "nes": '(NES OR Nintendinho OR Famicom)',
    "32x": '("32X" OR "Sega 32X")',
    "ngpc": '"Neo Geo Pocket"',
    "ps1": '(PS1 OR PlayStation OR PSX)',
}

SPAM_PATTERNS = re.compile(
    r"(?i)\b(ebay|buy now|for sale|giveaway|rt to win|follow & rt|promo code|discount|"
    r"check out my stream|live on twitch|affiliate|crypto|nft|airdrop|selling my|cib for sale|"
    r"pricecharting|wata graded|vga graded|shop now|mercari|whatnot|out now|pre-?order|"
    r"picked up in japan|pickup haul|unboxing|visual compendium|message the facebook|dm to buy|"
    r"link in bio|subscribe|gameplay completo|full playthrough|longplay)\b"
)

BRAZIL_PATTERNS = re.compile(
    r"(?i)\b(tectoy|tec toy|playtronic|gradiente|locadora|a[cç][aã]o games|supergamepower|"
    r"super game power|nintendinho|fita|cartucho|traduzido|pt-br|brasil|inf[aâ]ncia)\b"
)
DEV_TRIVIA_PATTERNS = re.compile(
    r"(?i)\b(prototype|prot[oó]tipo|interview|entrevista|development|desenvolvimento|"
    r"composer|compositor|director|diretor|programmer|programador|unused|cut content|"
    r"magazine scan|manual|behind the scenes|fun fact|did you know|sabia que|curiosidade)\b"
)
TIP_SECRET_PATTERNS = re.compile(
    r"(?i)\b(cheat|secret|segredo|easter egg|glitch|speedrun|password|senha|warp|skip|"
    r"konami code|hidden|escondido|dica|truque|bug)\b"
)
VERSION_PATTERNS = re.compile(
    r"(?i)\b(vs\.?|versus|better than|melhor que|port|version|vers[aã]o|remake|remaster|"
    r"snes version|genesis version|mega drive version|arcade version|game boy version)\b"
)
HIDDEN_GEM_PATTERNS = re.compile(
    r"(?i)\b(hidden gem|underrated|subestimado|joia escondida|p[eé]rola|ningu[eé]m fala|"
    r"nobody talks about|sleeper hit|deserve[sd]? more love|merece mais|obra[- ]prima esquecida|"
    r"masterpiece|must play|tem que jogar|recomendo demais|one of the best|melhor jogo)\b"
)
FUNNY_TAKE_PATTERNS = re.compile(
    r"(?i)(😂|🤣|😭|💀|\b(lmao|lmfao|haha|kkk+|rsrs+|absurd[oa]?|bizarro|insane|unhinged|"
    r"fever dream|traumatic|traumatizante|rage quit|quebrei o controle|desafiei|me desafiou|"
    r"my dad|meu pai|hot take|unpopular opinion|opini[aã]o impopular|wildest|wtf|hilarious|engra[cç]ad)\b)"
)


def redact_token(text: str, token: str | None) -> str:
    if not token:
        return text
    return text.replace(token, "[REDACTED_X_TOKEN]")


def load_x_bearer_token(key_file: str | Path | None = None) -> str | None:
    """
    Load X Bearer Token from `X_BEARER_TOKEN` env var or local key file (plain text or macOS .rtf).
    If a file contains multiple keys (e.g., Gemini `AIza...` on line 1 and X Bearer Token below),
    automatically extracts the X Bearer Token line without EVER printing any secret!
    """
    env_tok = (os.environ.get("X_BEARER_TOKEN") or "").strip()
    if env_tok:
        return env_tok

    if not key_file:
        return None
    p = Path(key_file).expanduser()
    if not p.is_file():
        return None

    if p.suffix.lower() == ".rtf":
        txt = subprocess.check_output(["textutil", "-convert", "txt", "-stdout", str(p)], text=True)
    else:
        txt = p.read_text(encoding="utf-8", errors="ignore")

    candidates: list[str] = []
    for raw_line in txt.splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        # Support KEY=VALUE or bare token lines
        if "=" in line and not line.endswith("="):
            k, v = line.split("=", 1)
            k_low = k.strip().lower()
            v = v.strip().strip('"').strip("'")
            if any(w in k_low for w in ("x_", "twitter", "bearer", "researcher")) and len(v) >= 25:
                return v
            if v.startswith("AIza"):
                continue
            if len(v) >= 40:
                candidates.append(v)
            continue
        # Skip Gemini API keys (`AIza...`)
        if line.startswith("AIza"):
            continue
        # Strip optional leading label like "bearer: AAAA..."
        if ":" in line and len(line.split(":", 1)[0]) < 24:
            line = line.split(":", 1)[1].strip()
        if len(line) >= 35 and " " not in line:
            candidates.append(line)

    # Prefer standard X OAuth2 Bearer Token (`AAAA...`) — MUST stay exact (never unquote!)
    for c in candidates:
        if c.startswith("AAAA"):
            return c
    return candidates[0] if candidates else None


def classify_post(text: str, lang: str, game_title: str = "") -> tuple[str, float]:
    """Classify a post into Curator OS categories and assign a 0..100 usefulness quality score."""
    if SPAM_PATTERNS.search(text):
        return "spam", 0.0
    clean = re.sub(r"https?://\S+", "", text).strip()
    if len(clean) < 35:
        return "too_short", 5.0
    # Reject bulk list/collection dump tweets (many newlines or bulleted lists of 6+ games)
    if clean.count("\n") >= 7 or len(re.findall(r"(?m)^\s*[-•*]\s+", clean)) >= 5:
        return "list_dump", 5.0
    # Verify meaningful title overlap (avoid stray mentions where only platform matched)
    if game_title:
        stop = {"the", "of", "and", "in", "a", "an", "to", "for", "part", "edition", "version", "game", "super"}
        g_toks = [t for t in re.findall(r"[a-z0-9]+", game_title.lower()) if len(t) >= 3 and t not in stop]
        t_low = clean.lower()
        if g_toks and not any(tok in t_low for tok in g_toks):
            return "off_topic", 0.0

    if lang == "pt" and BRAZIL_PATTERNS.search(text):
        cat = "brazil_memory"
    elif FUNNY_TAKE_PATTERNS.search(text):
        cat = "funny_hot_take"
    elif HIDDEN_GEM_PATTERNS.search(text):
        cat = "hidden_gem"
    elif DEV_TRIVIA_PATTERNS.search(text):
        cat = "dev_trivia"
    elif TIP_SECRET_PATTERNS.search(text):
        cat = "tip_secret"
    elif VERSION_PATTERNS.search(text):
        cat = "version_compare"
    else:
        cat = "player_opinion"

    score = min(50.0, len(clean) / 4.5)
    if lang == "pt":
        score += 20.0
    elif lang == "en":
        score += 15.0
    if cat in ("brazil_memory", "funny_hot_take", "hidden_gem", "dev_trivia", "version_compare"):
        score += 15.0
    return cat, round(score, 1)


PT_OPINION_ANCHORS = (
    '(zerei OR joguei OR trilha OR chefe OR final OR locadora OR segredo OR dica OR '
    'perfeito OR subestimado OR nostalgia OR favorito OR "melhor jogo" OR dificil OR difícil OR trauma)'
)
EN_INSIGHT_ANCHORS = (
    '(secret OR glitch OR "did you know" OR trivia OR "hot take" OR underrated OR '
    '"hidden gem" OR prototype OR "better than" OR masterpiece OR soundtrack OR boss OR nostalgic)'
)


def _token_set(text: str) -> set[str]:
    clean = re.sub(r"https?://\S+", "", text.lower())
    return {w for w in re.findall(r"[a-z0-9à-ú]{3,}", clean)}


def select_diverse_top_posts(candidates: list[dict[str, Any]], max_keep: int = 10) -> list[dict[str, Any]]:
    """
    Post-fetch quality sieve for high-volume games (e.g. Chrono Trigger):
      1. Deduplicate near-identical news/headline clones (Jaccard >= 0.60), keeping highest-engagement copy.
      2. Rank by combined engagement (`like_count * 2 + retweet_count * 3 + reply_count`) + quality_score.
      3. Enforce category diversity (funny, Brazil memory, hidden gem, tips/secrets, dev trivia, version compare)
         before filling remaining slots with top-engaged player opinions.
    """
    if not candidates:
        return []
    ordered = sorted(
        candidates,
        key=lambda c: (
            int(c.get("like_count", 0)) * 2 + int(c.get("retweet_count", 0)) * 3 + int(c.get("reply_count", 0)),
            float(c.get("quality_score", 0.0)),
        ),
        reverse=True,
    )
    # 1. Deduplicate near-identical texts / repeated news headlines
    deduped: list[dict[str, Any]] = []
    seen_sets: list[set[str]] = []
    for cand in ordered:
        tset = _token_set(str(cand.get("text") or ""))
        is_dup = False
        if len(tset) >= 5:
            for prev in seen_sets:
                inter = len(tset & prev)
                union = len(tset | prev)
                if union and (inter / union) >= 0.60:
                    is_dup = True
                    break
        if is_dup:
            continue
        deduped.append(cand)
        seen_sets.append(tset)

    # 2. If we have plenty of engaged posts, drop shallow 0-like filler
    engaged = [c for c in deduped if (int(c.get("like_count", 0)) + int(c.get("retweet_count", 0))) > 0]
    pool = deduped if len(engaged) < 4 else (engaged + [c for c in deduped if c not in engaged and float(c.get("quality_score", 0)) >= 55.0])

    # 3. Diverse category quotas first, then top remaining
    quotas = {
        "funny_hot_take": 2,
        "brazil_memory": 2,
        "hidden_gem": 2,
        "tip_secret": 2,
        "dev_trivia": 2,
        "version_compare": 2,
        "player_opinion": 2,
    }
    picked: list[dict[str, Any]] = []
    picked_ids: set[str] = set()
    cat_counts: dict[str, int] = {}

    for c in pool:
        cat = str(c.get("category") or "player_opinion")
        if cat_counts.get(cat, 0) < quotas.get(cat, 1):
            picked.append(c)
            picked_ids.add(str(c["tweet_id"]))
            cat_counts[cat] = cat_counts.get(cat, 0) + 1
            if len(picked) >= max_keep:
                return picked

    for c in pool:
        if str(c["tweet_id"]) not in picked_ids:
            picked.append(c)
            picked_ids.add(str(c["tweet_id"]))
            if len(picked) >= max_keep:
                break
    return picked


def build_x_query(
    title: str,
    platform: str,
    lang_mode: str = "both",
    is_unique_title: bool = False,
    use_anchors: bool = False,
) -> str:
    """
    Build a high-precision X API v2 search query:
      - Strips links/replies/retweets (`-has:links -is:reply -is:retweet -is:nullcast`).
      - Smart subtitle rules (fixes both `M&M's - Blast!` false positives and
        `Phantasy Star IV: The End of the Millennium` zero-hit over-specificity):
          * Always search main title when >= 4 chars.
          * Only `OR` a subtitle when it has >= 2 words AND >= 12 chars (distinctive!).
      - Smart uniqueness rule:
          * `is_unique_title=True` (e.g., Chrono Trigger, Super Metroid, Donkey Kong Country):
            omits mandatory console name so organic PT-BR & EN opinions aren't missed!
          * `is_unique_title=False` (e.g., Aladdin, Top Gear, Mortal Kombat II):
            enforces console filter so movies / wrong ports don't leak in.
      - Optional opinion/insight anchors (`use_anchors=True`) for high-volume Tier 1 classics.
    """
    raw_t = re.sub(r"\s*\([^)]*\)", "", title).replace('"', "").strip()

    def _is_distinctive_sub(s: str) -> bool:
        words = [w for w in re.findall(r"[A-Za-z0-9]+", s) if len(w) >= 2]
        return len(words) >= 2 and len(s) >= 12

    if " - " in raw_t:
        main_p, sub_p = [x.strip() for x in raw_t.split(" - ", 1)]
        if is_unique_title:
            # Never broaden a unique subtitled game like "Metal Slug - 1st Mission" into bare "Metal Slug"!
            title_clause = f'("{main_p}" "{sub_p}")' if len(main_p) >= 3 and len(sub_p) >= 3 else f'"{raw_t}"'
        elif len(main_p) >= 4 and _is_distinctive_sub(sub_p):
            title_clause = f'("{main_p}" OR "{sub_p}")'
        elif len(main_p) >= 4:
            title_clause = f'"{main_p}"'
        else:
            title_clause = f'"{raw_t}"'
    elif ": " in raw_t:
        main_p, sub_p = [x.strip() for x in raw_t.split(": ", 1)]
        if is_unique_title:
            title_clause = f'("{main_p}" "{sub_p}")' if len(main_p) >= 3 and len(sub_p) >= 3 else f'"{raw_t}"'
        elif len(main_p) >= 4 and _is_distinctive_sub(sub_p):
            title_clause = f'("{main_p}" OR "{sub_p}")'
        elif len(main_p) >= 4:
            title_clause = f'"{main_p}"'
        else:
            title_clause = f'"{raw_t}"'
    else:
        title_clause = f'"{raw_t}"'

    plat_clause = "" if is_unique_title else PLAT_SEARCH_TERMS.get(platform, "")
    anchor_clause = ""
    if use_anchors:
        if lang_mode == "pt":
            anchor_clause = PT_OPINION_ANCHORS
        elif lang_mode == "en":
            anchor_clause = EN_INSIGHT_ANCHORS

    if lang_mode == "pt":
        lang_clause = "lang:pt"
    elif lang_mode == "en":
        lang_clause = "lang:en"
    else:
        lang_clause = "(lang:pt OR lang:en)"

    parts = [title_clause]
    if plat_clause:
        parts.append(plat_clause)
    if anchor_clause:
        parts.append(anchor_clause)
    parts.append(lang_clause)
    parts.extend(["-is:retweet", "-is:reply", "-is:nullcast", "-has:links"])
    q = " ".join(parts)
    # X API v2 query limit is 512 chars on Basic/Pay-Per-Use (1024 on Pro); drop anchor if ever too long
    if len(q) > 500 and anchor_clause:
        parts.remove(anchor_clause)
        q = " ".join(parts)
    return q[:500]


class XHarvester:
    """SQLite-backed resumable X API v2 retro opinions & trivia harvester."""

    def __init__(
        self,
        db_path: str | Path,
        bearer_token: str,
        usd_per_post: float = DEFAULT_USD_PER_POST,
    ) -> None:
        self.db_path = Path(db_path)
        self.db_path.parent.mkdir(parents=True, exist_ok=True)
        self.token = bearer_token
        self.usd_per_post = usd_per_post
        self.conn = sqlite3.connect(str(self.db_path))
        self.conn.row_factory = sqlite3.Row
        self.conn.execute("PRAGMA journal_mode = WAL;")
        self._init_schema()

    def close(self) -> None:
        self.conn.close()

    def __enter__(self) -> "XHarvester":
        return self

    def __exit__(self, exc_type: Any, exc: Any, tb: Any) -> None:
        self.close()

    def _init_schema(self) -> None:
        with self.conn:
            self.conn.executescript(
                """
                CREATE TABLE IF NOT EXISTS x_jobs (
                    game_id TEXT PRIMARY KEY,
                    title TEXT NOT NULL,
                    platform TEXT NOT NULL,
                    query TEXT,
                    endpoint_used TEXT,
                    status TEXT NOT NULL DEFAULT 'pending', -- pending | done | empty | failed
                    posts_fetched INTEGER NOT NULL DEFAULT 0,
                    useful_posts INTEGER NOT NULL DEFAULT 0,
                    est_cost_usd REAL NOT NULL DEFAULT 0.0,
                    last_error TEXT,
                    updated_at TEXT NOT NULL
                );

                CREATE TABLE IF NOT EXISTS x_posts (
                    tweet_id TEXT NOT NULL,
                    game_id TEXT NOT NULL,
                    author_id TEXT,
                    author_username TEXT,
                    author_name TEXT,
                    created_at TEXT,
                    lang TEXT,
                    text TEXT NOT NULL,
                    like_count INTEGER DEFAULT 0,
                    retweet_count INTEGER DEFAULT 0,
                    reply_count INTEGER DEFAULT 0,
                    permalink TEXT NOT NULL,
                    category TEXT NOT NULL,
                    quality_score REAL NOT NULL,
                    fetched_at TEXT NOT NULL,
                    PRIMARY KEY (tweet_id, game_id)
                );
                CREATE INDEX IF NOT EXISTS idx_xposts_game ON x_posts(game_id, category, quality_score DESC);
                """
            )

    def _api_get(self, path: str, params: dict[str, Any]) -> tuple[int, dict[str, str], dict[str, Any]]:
        qs = urllib.parse.urlencode(params)
        url = f"{X_API_BASE}/{path.lstrip('/')}?{qs}"
        headers = {
            "Authorization": f"Bearer {self.token}",
            "User-Agent": "CuratorOS-ResearcherRetro/1.0",
            "Accept": "application/json",
        }
        req = urllib.request.Request(url, headers=headers)
        try:
            with urllib.request.urlopen(req, timeout=25) as resp:
                hdrs = {k.lower(): v for k, v in resp.headers.items()}
                body = json.loads(resp.read().decode("utf-8", errors="replace"))
                return resp.status, hdrs, body
        except urllib.error.HTTPError as exc:
            hdrs = {k.lower(): v for k, v in (exc.headers.items() if exc.headers else [])}
            raw = exc.read().decode("utf-8", errors="replace") if exc.fp else ""
            try:
                body = json.loads(raw) if raw.strip() else {"raw": raw}
            except json.JSONDecodeError:
                body = {"raw": redact_token(raw[:400], self.token)}
            return exc.code, hdrs, body

    def detect_best_endpoint(self) -> tuple[str, str]:
        """Probe whether `tweets/search/all` (Full Archive) is enabled; otherwise fall back to `tweets/search/recent`."""
        status, _, body = self._api_get(
            "tweets/search/all",
            {"query": '"Chrono Trigger" SNES -is:retweet', "max_results": 10, "tweet.fields": "created_at"},
        )
        if status == 200:
            return "tweets/search/all", "Full Archive (2006–present) ENABLED!"
        if status in (401, 403):
            # Test recent endpoint
            st2, _, body2 = self._api_get(
                "tweets/search/recent",
                {"query": '"Chrono Trigger" SNES -is:retweet', "max_results": 10, "tweet.fields": "created_at"},
            )
            if st2 == 200:
                return "tweets/search/recent", f"Recent Search (7 days) enabled (search/all HTTP {status})"
            raise RuntimeError(f"X API auth/access failed: all={status} {body}; recent={st2} {body2}")
        return "tweets/search/recent", f"Fallback to recent (search/all returned HTTP {status}: {body})"

    def harvest_games(
        self,
        games: list[dict[str, str]],
        endpoint: str = "auto",
        lang_mode: str = "both",
        max_results: int = 10,
        max_keep: int = 10,
        max_usd: float = 0.50,
        force: bool = False,
        progress_printer: Any = None,
    ) -> dict[str, Any]:
        def _emit(msg: str) -> None:
            if progress_printer:
                progress_printer(msg)

        if endpoint == "auto":
            ep, ep_note = self.detect_best_endpoint()
            _emit(f"=== X Harvester (`RESEARCHER_RETRO`) | endpoint={ep} ({ep_note}) | max_usd=${max_usd:.2f} ===")
        else:
            ep = f"tweets/search/{endpoint}" if not endpoint.startswith("tweets/") else endpoint
            _emit(f"=== X Harvester (`RESEARCHER_RETRO`) | endpoint={ep} | max_usd=${max_usd:.2f} ===")

        cum_usd = 0.0
        total_posts = 0
        total_useful = 0
        done_cnt = 0
        skipped_cnt = 0
        failed_cnt = 0
        halted_reason: str | None = None

        for idx, g in enumerate(games, 1):
            gid = g["id"]
            title = g["title"]
            plat = normalize_platform(g["platform"])

            if not force:
                existing = self.conn.execute(
                    "SELECT status, posts_fetched, useful_posts FROM x_jobs WHERE game_id = ?", (gid,)
                ).fetchone()
                if existing and existing["status"] in ("done", "empty"):
                    skipped_cnt += 1
                    _emit(f"[{idx:04d}/{len(games):04d}] SKIP(cached:{existing['status']}) {gid} ({title})")
                    continue

            if cum_usd >= max_usd:
                halted_reason = f"Budget cap reached (${cum_usd:.4f} >= ${max_usd:.2f})"
                _emit(f"[HALT] {halted_reason} — resume cleanly later with same command!")
                break

            is_unique = bool(g.get("is_unique_title", False))
            short_unique = is_unique and len(re.findall(r"[A-Za-z0-9]+", title)) <= 3
            if lang_mode == "split":
                # (primary_query, fallback_query_if_zero_hits) — 0-hit primary costs $0!
                sub_query_pairs = [
                    (
                        build_x_query(title, plat, lang_mode="pt", is_unique_title=is_unique, use_anchors=short_unique),
                        build_x_query(title, plat, lang_mode="pt", is_unique_title=is_unique, use_anchors=False) if short_unique else None,
                    ),
                    (
                        build_x_query(title, plat, lang_mode="en", is_unique_title=is_unique, use_anchors=short_unique),
                        build_x_query(title, plat, lang_mode="en", is_unique_title=is_unique, use_anchors=False) if short_unique else None,
                    ),
                ]
            else:
                sub_query_pairs = [
                    (build_x_query(title, plat, lang_mode=lang_mode, is_unique_title=is_unique, use_anchors=False), None)
                ]

            executed_queries: list[str] = []
            raw_candidates: list[dict[str, Any]] = []
            n_fetched = 0
            fatal_status = None
            last_err = None
            rem_hdr = "?"

            for sq, fallback_sq in sub_query_pairs:
                executed_queries.append(sq)
                params: dict[str, Any] = {
                    "query": sq,
                    "max_results": max(10, min(100, int(max_results))),
                    # NOTE: Intentionally OMIT `expansions=author_id` + `user.fields`!
                    # X Pay-Per-Use bills User reads separately ($0.01/user = 2x the post cost!).
                    # Omitting it cuts X spend by ~60% while keeping full text, metrics, lang, and `x.com/i/status/<id>`.
                    "tweet.fields": "created_at,public_metrics,lang,note_tweet,author_id",
                    "sort_order": "relevancy",
                }
                status, hdrs, body = self._api_get(ep, params)
                if status == 429:
                    reset_ts = int(hdrs.get("x-rate-limit-reset") or 0)
                    wait_s = max(5, min(960, reset_ts - int(time.time()) + 5)) if reset_ts else 65
                    _emit(f"[{idx:04d}/{len(games):04d}] 429 rate-limit (300/15m window) on {gid} — sleeping {wait_s}s until reset...")
                    time.sleep(wait_s)
                    status, hdrs, body = self._api_get(ep, params)
                # Zero-cost fallback: if anchored query got 0 posts, immediately retry clean unanchored query!
                if status == 200 and not (body.get("data") or []) and fallback_sq:
                    executed_queries.append(fallback_sq)
                    params["query"] = fallback_sq
                    time.sleep(0.2)
                    status, hdrs, body = self._api_get(ep, params)
                rem_hdr = hdrs.get("x-rate-limit-remaining", rem_hdr)
                if status != 200:
                    last_err = f"HTTP {status}: {redact_token(json.dumps(body, ensure_ascii=False)[:260], self.token)}"
                    if status in (401, 402, 403):
                        fatal_status = status
                        break
                    continue

                users_by_id = {
                    u["id"]: u
                    for u in ((body.get("includes") or {}).get("users") or [])
                    if isinstance(u, dict) and u.get("id")
                }
                data_posts = body.get("data") or []
                n_fetched += len(data_posts)
                for tw in data_posts:
                    tid = str(tw.get("id") or "")
                    note = (tw.get("note_tweet") or {}).get("text")
                    txt = str(note or tw.get("text") or "").strip()
                    lang = str(tw.get("lang") or "und")
                    cat, qscore = classify_post(txt, lang, game_title=title)
                    if cat in ("spam", "too_short", "list_dump", "off_topic"):
                        continue
                    pm = tw.get("public_metrics") or {}
                    likes = int(pm.get("like_count") or 0)
                    rts = int(pm.get("retweet_count") or 0)
                    reps = int(pm.get("reply_count") or 0)
                    qscore = round(qscore + min(30.0, likes * 0.5 + rts * 1.0), 1)
                    aid = str(tw.get("author_id") or "")
                    uinfo = users_by_id.get(aid, {})
                    uname = str(uinfo.get("username") or (f"id_{aid[-6:]}" if aid else "player"))
                    aname = str(uinfo.get("name") or uname)
                    permalink = f"https://x.com/{uinfo['username']}/status/{tid}" if uinfo.get("username") else f"https://x.com/i/status/{tid}"
                    raw_candidates.append({
                        "tweet_id": tid,
                        "author_id": aid,
                        "author_username": uname,
                        "author_name": aname,
                        "created_at": tw.get("created_at"),
                        "lang": lang,
                        "text": txt,
                        "like_count": likes,
                        "retweet_count": rts,
                        "reply_count": reps,
                        "permalink": permalink,
                        "category": cat,
                        "quality_score": qscore,
                    })
                time.sleep(0.25)
            query = " || ".join(executed_queries)

            now = utc_now_iso()
            if fatal_status is not None or (last_err and n_fetched == 0 and not raw_candidates):
                with self.conn:
                    self.conn.execute(
                        """
                        INSERT OR REPLACE INTO x_jobs
                          (game_id, title, platform, query, endpoint_used, status, posts_fetched, useful_posts, est_cost_usd, last_error, updated_at)
                        VALUES (?, ?, ?, ?, ?, 'failed', 0, 0, 0.0, ?, ?)
                        """,
                        (gid, title, plat, query, ep, last_err or f"HTTP {fatal_status}", now),
                    )
                failed_cnt += 1
                _emit(f"[{idx:04d}/{len(games):04d}] FAIL   {gid} | {(last_err or '')[:140]}")
                if fatal_status in (401, 402, 403):
                    halted_reason = f"Fatal HTTP {fatal_status} from X API"
                    break
                continue

            est_cost = round(n_fetched * self.usd_per_post, 5)
            cum_usd = round(cum_usd + est_cost, 5)
            total_posts += n_fetched

            # Deduplicate headlines & select top diverse/engaged posts
            selected_posts = select_diverse_top_posts(raw_candidates, max_keep=max_keep)
            useful = 0
            cats: dict[str, int] = {}
            langs: dict[str, int] = {}
            top_sample = ""

            with self.conn:
                for p_item in selected_posts:
                    self.conn.execute(
                        """
                        INSERT OR REPLACE INTO x_posts (
                            tweet_id, game_id, author_id, author_username, author_name,
                            created_at, lang, text, like_count, retweet_count, reply_count,
                            permalink, category, quality_score, fetched_at
                        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                        """,
                        (
                            p_item["tweet_id"], gid, p_item["author_id"], p_item["author_username"],
                            p_item["author_name"], p_item["created_at"], p_item["lang"], p_item["text"],
                            p_item["like_count"], p_item["retweet_count"], p_item["reply_count"],
                            p_item["permalink"], p_item["category"], p_item["quality_score"], now,
                        ),
                    )
                    useful += 1
                    cat = p_item["category"]
                    lg = p_item["lang"]
                    cats[cat] = cats.get(cat, 0) + 1
                    langs[lg] = langs.get(lg, 0) + 1
                    if not top_sample:
                        top_sample = f"@{p_item['author_username']} ({lg}, ♥{p_item['like_count']}): {p_item['text'].replace(chr(10), ' ')[:105]}..."

                job_status = "done" if useful > 0 else "empty"
                self.conn.execute(
                    """
                    INSERT OR REPLACE INTO x_jobs
                      (game_id, title, platform, query, endpoint_used, status, posts_fetched, useful_posts, est_cost_usd, last_error, updated_at)
                    VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, NULL, ?)
                    """,
                    (gid, title, plat, query, ep, job_status, n_fetched, useful, est_cost, now),
                )

            total_useful += useful
            done_cnt += 1
            _emit(
                f"[{idx:04d}/{len(games):04d}] {job_status.upper():5s} {gid} | {title} ({plat}) | "
                f"raw={n_fetched} kept={useful} langs={langs} cats={cats} | "
                f"est=${est_cost:.4f} (tot ${cum_usd:.4f}) | rl_rem={rem_hdr}"
            )
            if top_sample:
                _emit(f"             ↳ {top_sample}")
            time.sleep(0.2)

        return {
            "endpoint": ep,
            "processed": done_cnt,
            "skipped_cached": skipped_cnt,
            "failed": failed_cnt,
            "total_posts_fetched": total_posts,
            "total_useful_posts": total_useful,
            "est_cost_usd": cum_usd,
            "halted_reason": halted_reason,
        }


def load_catalog_games(
    catalog_tsv: Path,
    game_ids: list[str] | None = None,
    start_after: str | None = None,
    limit: int = 10,
) -> list[dict[str, str]]:
    with open(catalog_tsv, encoding="utf-8", errors="ignore") as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
    if game_ids:
        by_id = {r["id"]: r for r in rows}
        return [by_id[gid] for gid in game_ids if gid in by_id]
    if start_after:
        found = False
        filtered = []
        for r in rows:
            if found:
                filtered.append(r)
            elif r["id"] == start_after:
                found = True
        rows = filtered
    return rows[:limit]


def main(argv: list[str] | None = None) -> int:
    repo = Path(__file__).resolve().parents[2]
    p = argparse.ArgumentParser(prog="python3 -m tools.dossier_pipeline.x_harvester")
    p.add_argument("--key-file", default=str(Path.home() / "Desktop" / "keys" / "gemini.rtf"))
    p.add_argument("--work-dir", default=str(repo / "cache" / "x_harvester"))
    p.add_argument("--catalog", default=str(repo / "curator-data" / "catalog.tsv"))
    p.add_argument("--tier-file", default=None, help="Optional JSON tier file from tier_planner.py (e.g. cache/tier_plan/top_1000_sonnet.json)")
    p.add_argument("--db-name", default="x_harvester.sqlite3", help="SQLite filename inside --work-dir")
    p.add_argument("--game-ids", nargs="*", default=None, help="Specific game_ids to harvest")
    p.add_argument("--start-after", default=None, help="Resume catalog scan strictly after this game_id")
    p.add_argument("--limit", type=int, default=5)
    p.add_argument("--max-results", type=int, default=10, help="Posts per query (10..100)")
    p.add_argument("--max-usd", type=float, default=0.50, help="Hard estimated USD spend guardrail")
    p.add_argument("--endpoint", default="auto", choices=["auto", "all", "recent"])
    p.add_argument("--lang", default="both", choices=["both", "split", "pt", "en"])
    p.add_argument("--force", action="store_true")
    args = p.parse_args(argv)

    tok = load_x_bearer_token(args.key_file)
    if not tok:
        print("ERROR: Could not find X Bearer Token in X_BEARER_TOKEN env or --key-file.", file=sys.stderr)
        return 2

    if args.tier_file:
        tier_items = json.loads(Path(args.tier_file).read_text(encoding="utf-8"))
        if args.game_ids:
            wanted = set(args.game_ids)
            tier_items = [x for x in tier_items if x["id"] in wanted]
        elif args.start_after:
            found = False
            rest = []
            for x in tier_items:
                if found:
                    rest.append(x)
                elif x["id"] == args.start_after:
                    found = True
            tier_items = rest
        games = tier_items[: args.limit] if args.limit and args.limit > 0 else tier_items
    else:
        games = load_catalog_games(Path(args.catalog), args.game_ids, args.start_after, args.limit)
    work_dir = Path(args.work_dir)
    with XHarvester(work_dir / args.db_name, tok) as harv:
        summary = harv.harvest_games(
            games,
            endpoint=args.endpoint,
            lang_mode=args.lang,
            max_results=args.max_results,
            max_usd=args.max_usd,
            force=args.force,
            progress_printer=lambda line: print(line, flush=True),
        )
    print("\n--- X HARVEST SUMMARY ---", flush=True)
    print(json.dumps(summary, ensure_ascii=False, indent=2), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
